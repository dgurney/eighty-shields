//! Runs translated code: its entry, its exit and its signals.

use std::arch::{asm, global_asm};
use std::collections::HashMap;

use super::context::{Context, Event, LOG_FLOAT, LOG_WRITE, Mode, Stop};
use super::translate::{BlockInfo, Translator};

/// The address a run returns to, which stops it.
pub const MAGIC: u32 = 0x3FFF_F000;

const HOST_CODE: usize = 1 << 30;
const COVER_MAP: usize = 1 << 26;
const TABLE: usize = (1 << 32) * 8;
const LOG_BYTES: usize = 1 << 22;
const PROBE: usize = 1 << 40;
const HELPER_STACK: usize = 1 << 16;

unsafe extern "C" {
    fn dbt_enter(ctx: *mut Context, target: u64);
    fn dbt_exit();
}

global_asm!(
    ".text",
    ".globl dbt_enter",
    "dbt_enter:",
    "push rbx",
    "push rbp",
    "push r12",
    "push r13",
    "push r14",
    "push r15",
    "mov [rdi + 0x30], rsp",
    "mov r15, rdi",
    "mov r10, rsi",
    "mov r11, [r15 + 0x58]",
    "mov r12, [r15 + 0x60]",
    "mov r13, [r15 + 0x68]",
    "mov r14, [r15 + 0x70]",
    "push qword ptr [r15 + 0x20]",
    "popfq",
    "mov eax, [r15 + 0x00]",
    "mov ecx, [r15 + 0x04]",
    "mov edx, [r15 + 0x08]",
    "mov ebx, [r15 + 0x0c]",
    "mov esp, [r15 + 0x10]",
    "mov ebp, [r15 + 0x14]",
    "mov esi, [r15 + 0x18]",
    "mov edi, [r15 + 0x1c]",
    "jmp r10",
    ".globl dbt_exit",
    "dbt_exit:",
    "mov [r15 + 0x00], eax",
    "mov [r15 + 0x04], ecx",
    "mov [r15 + 0x08], edx",
    "mov [r15 + 0x0c], ebx",
    "mov [r15 + 0x10], esp",
    "mov [r15 + 0x14], ebp",
    "mov [r15 + 0x18], esi",
    "mov [r15 + 0x1c], edi",
    "mov [r15 + 0x58], r11",
    "mov [r15 + 0x60], r12",
    "mov [r15 + 0x68], r13",
    "mov [r15 + 0x88], r8d",
    "mov [r15 + 0x8c], r9d",
    "mov rsp, [r15 + 0x30]",
    "pushfq",
    "pop rax",
    "mov [r15 + 0x20], rax",
    "cld",
    "pop r15",
    "pop r14",
    "pop r13",
    "pop r12",
    "pop rbp",
    "pop rbx",
    "ret",
);

fn map(size: usize, prot: i32) -> *mut u8 {
    let p = unsafe {
        libc::mmap(
            std::ptr::null_mut(),
            size,
            prot,
            libc::MAP_PRIVATE | libc::MAP_ANONYMOUS | libc::MAP_NORESERVE,
            -1,
            0,
        )
    };
    assert!(p != libc::MAP_FAILED, "cannot map {size:#x} bytes");
    p.cast()
}

/// One instrumentation's translations.
struct Translations {
    table: *mut u64,
    out: *mut u8,
    used: usize,
    starts: HashMap<u32, u32>,
    blocks: Vec<BlockInfo>,
    cover: *mut u8,
    /// Instructions that nothing rewrites, by address and code, for reports.
    unsupported: HashMap<(u32, iced_x86::Code), u64>,
}

/// What ends a run early, per state.
#[derive(Clone, Copy)]
pub struct RunLimits {
    pub max_blocks: u64,
}

/// The x87 state a run starts and ends with, physical registers as 80-bit
/// values, as `fnsave` lays them out by the stack.
#[derive(Clone, Copy, Default)]
pub struct X87 {
    pub cw: u16,
    pub sw: u16,
    pub tag: u16,
    pub st: [(u64, u16); 8],
}

pub struct Engine {
    pub ctx: Box<Context>,
    code: *const u8,
    code_len: usize,
    code_base: u32,
    fs_base: u32,
    base: *mut u8,
    translations: [Option<Translations>; 8],
    current: usize,
    log: *mut u8,
    probe_end: u64,
    /// The log so far, for the writers (a guard page flushes it into here).
    pub events: Vec<Event>,
    pub stop: Stop,
    pub faults: FaultHandler,
    /// Where the last run stopped: the guest's address of the instruction.
    pub last_trap_eip: u32,
    running: bool,
}

/// Fills a page of guest memory the first time it is touched; false leaves
/// the access to fault.
pub type FaultHandler = fn(guest_page: u32) -> bool;

static mut ENGINE: *mut Engine = std::ptr::null_mut();

impl Engine {
    /// `code` is the guest's code at `code_base`; `base` is its 4 GiB
    /// reservation, which GS's base will hold from here on.
    pub fn new(code: &'static [u8], code_base: u32, fs_base: u32, base: *mut u8, faults: FaultHandler) -> Box<Self> {
        let helper = map(HELPER_STACK, libc::PROT_READ | libc::PROT_WRITE);
        let log = map(LOG_BYTES + 4096, libc::PROT_READ | libc::PROT_WRITE);
        unsafe { libc::mprotect(log.add(LOG_BYTES).cast(), 4096, libc::PROT_NONE) };
        let probe = map(PROBE + 4096, libc::PROT_READ);
        unsafe { libc::mprotect(probe.add(PROBE).cast(), 4096, libc::PROT_NONE) };
        let ctx = Box::new(Context {
            helper_rsp: helper as u64 + HELPER_STACK as u64 - 64,
            exit: dbt_exit as *const () as u64,
            base: base as u64,
            unbase: (base as u64).wrapping_neg(),
            fs_base,
            ..Default::default()
        });
        let mut e = Box::new(Self {
            ctx,
            code: code.as_ptr(),
            code_len: code.len(),
            code_base,
            fs_base,
            base,
            translations: Default::default(),
            current: 0,
            log,
            probe_end: probe as u64 + PROBE as u64,
            events: Vec::new(),
            stop: Stop::Returned,
            faults,
            last_trap_eip: 0,
            running: false,
        });
        unsafe {
            ENGINE = &mut *e;
            asm!("wrgsbase {}", in(reg) base as u64);
        }
        e
    }

    fn translations(&mut self, mode: Mode) -> &mut Translations {
        let k = mode.index();
        self.current = k;
        self.translations[k].get_or_insert_with(|| {
            let table = map(TABLE, libc::PROT_READ | libc::PROT_WRITE).cast::<u64>();
            unsafe { *table.add(MAGIC as usize) = dbt_exit as *const () as u64 };
            Translations {
                table,
                out: map(HOST_CODE, libc::PROT_READ | libc::PROT_WRITE | libc::PROT_EXEC),
                used: 0,
                starts: HashMap::new(),
                blocks: Vec::new(),
                cover: if mode.cover { map(COVER_MAP, libc::PROT_READ | libc::PROT_WRITE) } else { std::ptr::null_mut() },
                unsupported: HashMap::new(),
            }
        })
    }

    fn translate(&mut self, mode_index: usize, guest: u32) -> u64 {
        let code = unsafe { std::slice::from_raw_parts(self.code, self.code_len) };
        let (code_base, fs_base) = (self.code_base, self.fs_base);
        let t = self.translations[mode_index].as_mut().expect("translations of the mode");
        let mode = Mode { cover: mode_index & 1 != 0, log_blocks: mode_index & 2 != 0, log_writes: mode_index & 4 != 0 };
        let out = unsafe { std::slice::from_raw_parts_mut(t.out, HOST_CODE) };
        let mut tr = Translator::new(code, code_base, fs_base, mode, out, t.table);
        tr.used = t.used;
        tr.starts = std::mem::take(&mut t.starts);
        tr.blocks = std::mem::take(&mut t.blocks);
        let host = tr.translate(guest);
        for (k, n) in tr.unsupported.seen.drain() {
            *t.unsupported.entry(k).or_default() += n;
        }
        t.used = tr.used;
        t.starts = std::mem::take(&mut tr.starts);
        t.blocks = std::mem::take(&mut tr.blocks);
        host
    }

    /// Sets a run's registers and runs from `entry`.
    pub fn run(&mut self, mode: Mode, entry: u32, regs: [u32; 8], x87: &X87, limits: RunLimits) -> X87 {
        let index = mode.index();
        let t = self.translations(mode);
        let (table, cover) = (t.table, t.cover);
        if !cover.is_null() {
            let n = t.blocks.len();
            unsafe { std::ptr::write_bytes(cover, 0, n) };
        }
        let target = match unsafe { *table.add(entry as usize) } {
            0 => self.translate(index, entry),
            h => h,
        };
        self.events.clear();
        self.stop = Stop::Returned;
        let c = &mut self.ctx;
        c.regs = regs;
        c.flags = 0x202;
        c.virtual_flags = 0;
        c.temp = 0;
        c.saved_r11 = self.probe_end - limits.max_blocks.min(PROBE as u64);
        c.saved_r12 = cover as u64;
        c.saved_r13 = self.log as u64;
        c.saved_r14 = table as u64;
        let mut image = [0u8; 108];
        write_fsave(&mut image, x87);
        unsafe {
            asm!("frstor [{}]", in(reg) image.as_ptr(), options(nostack));
            self.running = true;
            dbt_enter(&mut *self.ctx, target);
            self.running = false;
            asm!("fnsave [{}]", "fninit", in(reg) image.as_mut_ptr(), options(nostack));
        }
        self.flush_log();
        if self.ctx.temp == 1 {
            let (vector, eip) = (self.ctx.exit_r8, self.ctx.exit_r9);
            self.stop = if vector == u32::MAX { Stop::Unsupported { eip } } else { Stop::Interrupt(vector) };
            self.last_trap_eip = eip;
        }
        read_fsave(&image)
    }

    /// The blocks the last run ran: (guest address, size in bytes).
    pub fn covered(&self, mode: Mode) -> Vec<(u32, u32)> {
        let Some(t) = &self.translations[mode.index()] else { return Vec::new() };
        if t.cover.is_null() {
            return Vec::new();
        }
        let map = unsafe { std::slice::from_raw_parts(t.cover, t.blocks.len()) };
        map.iter().enumerate().filter(|(_, b)| **b != 0).map(|(k, _)| (t.blocks[k].guest, t.blocks[k].guest_size)).collect()
    }

    pub fn unsupported(&self) -> Vec<((u32, iced_x86::Code), u64)> {
        self.translations.iter().flatten().flat_map(|t| t.unsupported.iter().map(|(k, n)| (*k, *n))).collect()
    }

    pub fn translated_blocks(&self) -> usize {
        self.translations.iter().flatten().map(|t| t.blocks.len()).sum()
    }

    /// Moves the log's entries to `events`.
    fn flush_log(&mut self) {
        let end = self.ctx.saved_r13 as *const u32;
        let mut p = self.log as *const u32;
        unsafe {
            while p < end {
                let (a, b, c) = (*p, *p.add(1), *p.add(2));
                self.events.push(if a & LOG_WRITE != 0 {
                    Event::Write { address: b, size: a & 0x3FFF_FFFF, float_store: a & LOG_FLOAT != 0, ip: c }
                } else {
                    Event::Block { ip: a, esp: b }
                });
                p = p.add(4);
            }
        }
        self.ctx.saved_r13 = self.log as u64;
    }

    /// Where in the guest's code a host address is.
    pub fn guest_ip_at(&self, host: u64) -> Option<u32> {
        let t = self.translations[self.current].as_ref()?;
        let off = host.checked_sub(t.out as u64)?;
        if off >= t.used as u64 {
            return None;
        }
        let off = off as u32;
        let k = t.blocks.partition_point(|b| b.host <= off).checked_sub(1)?;
        let b = &t.blocks[k];
        let within = off - b.host;
        let n = b.insns.partition_point(|&(h, _)| h <= within).checked_sub(1)?;
        Some(b.insns[n].1)
    }

    /// Handles a signal in translated code. False if it isn't this run's.
    ///
    /// # Safety
    /// `info` and `uctx` are what the kernel gave a handler on the alternate
    /// stack.
    pub unsafe fn signal(sig: i32, info: *const libc::siginfo_t, uctx: *mut libc::c_void) -> bool {
        let e = unsafe { &mut *ENGINE };
        if !e.running {
            return false;
        }
        let m = unsafe { &mut (*uctx.cast::<libc::ucontext_t>()).uc_mcontext };
        let gr = &mut m.gregs;
        let rip = gr[libc::REG_RIP as usize] as u64;
        let index = e.current;
        let t = e.translations[index].as_ref().expect("the run's translations");
        let in_code = rip == 0 || (rip >= t.out as u64 && rip < t.out as u64 + t.used as u64);
        if !in_code {
            return false;
        }
        let addr = unsafe { (*info).si_addr() } as u64;
        let code = unsafe { (*info).si_code };
        match sig {
            libc::SIGSEGV => {
                if rip == 0 {
                    // The jump table has no entry for r8d.
                    let target = gr[libc::REG_R8 as usize] as u32;
                    if target.wrapping_sub(e.code_base) < e.code_len as u32 {
                        gr[libc::REG_RIP as usize] = e.translate(index, target) as i64;
                        return true;
                    }
                    e.stop = Stop::Wild { address: target };
                    e.last_trap_eip = target;
                    gr[libc::REG_RIP as usize] = dbt_exit as *const () as i64;
                    return true;
                }
                if addr >= e.probe_end && addr < e.probe_end + 4096 {
                    e.stop = Stop::Limit;
                    gr[libc::REG_RIP as usize] = dbt_exit as *const () as i64;
                    return true;
                }
                if addr >= e.log as u64 + LOG_BYTES as u64 && addr < e.log as u64 + LOG_BYTES as u64 + 4096 {
                    e.ctx.saved_r13 = gr[libc::REG_R13 as usize] as u64;
                    e.flush_log();
                    gr[libc::REG_R13 as usize] = e.ctx.saved_r13 as i64;
                    return true;
                }
                let base = e.base as u64;
                if code == 1 || code == 2 {
                    if addr >= base && addr < base + (1u64 << 32) + 0x10000 {
                        let guest = (addr - base) as u32;
                        if (e.faults)(guest & !0xFFF) {
                            return true;
                        }
                        let write = gr[libc::REG_ERR as usize] & 2 != 0;
                        e.stop = Stop::Fault { address: guest, read: !write };
                    } else {
                        e.stop = Stop::Interrupt(13);
                    }
                } else {
                    e.stop = Stop::Interrupt(13);
                }
            }
            libc::SIGFPE => e.stop = Stop::Interrupt(0),
            libc::SIGILL => e.stop = Stop::Interrupt(6),
            libc::SIGTRAP => e.stop = Stop::Interrupt(3),
            libc::SIGBUS => e.stop = Stop::Interrupt(17),
            _ => return false,
        }
        e.last_trap_eip = e.guest_ip_at(rip).unwrap_or(0);
        gr[libc::REG_RIP as usize] = dbt_exit as *const () as i64;
        true
    }
}

fn write_fsave(image: &mut [u8; 108], x: &X87) {
    let top = (x.sw >> 11) & 7;
    image[0..2].copy_from_slice(&x.cw.to_le_bytes());
    image[4..6].copy_from_slice(&x.sw.to_le_bytes());
    image[8..10].copy_from_slice(&x.tag.to_le_bytes());
    for k in 0..8 {
        let (mant, se) = x.st[(k + top as usize) & 7];
        let at = 28 + 10 * k;
        image[at..at + 8].copy_from_slice(&mant.to_le_bytes());
        image[at + 8..at + 10].copy_from_slice(&se.to_le_bytes());
    }
}

fn read_fsave(image: &[u8; 108]) -> X87 {
    let word = |at: usize| u16::from_le_bytes([image[at], image[at + 1]]);
    let sw = word(4);
    let top = (sw >> 11) & 7;
    let mut st = [(0u64, 0u16); 8];
    for k in 0..8 {
        let at = 28 + 10 * k;
        st[(k + top as usize) & 7] =
            (u64::from_le_bytes(image[at..at + 8].try_into().unwrap()), word(at + 8));
    }
    X87 { cw: word(0), sw, tag: word(8), st }
}
