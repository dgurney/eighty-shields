//! Runs translated code: its entry, its exit, its helpers and its signals.

use std::arch::{asm, global_asm};
use std::collections::HashMap;

use iced_x86::{Decoder, DecoderOptions, InstructionInfoFactory, OpAccess, OpKind, Register};

use super::instruction_trace::{Instructions, dbt_record};
use super::context::{Context, Mode, Stop, Watch, Zone};
use super::translate::{
    COVER_PAGES, HELP_CPUID, HELP_FLDENV, HELP_FRSTOR, HELP_KIND, HELP_LDMXCSR, HELP_STRING, HELP_TRAP,
    HELP_UNSUPPORTED, HELP_WATCH, StringKind, StringOp, Translations, Translator,
};
use crate::folds::Folds;
use crate::memory::{Fill, MAGIC, PAGE, Side};

const HOST_CODE: usize = 1 << 30;
const TABLE: usize = (1 << 32) * 8;
/// An entry is 8 bytes. A run's folding keeps up every so often; the cache
/// keeps what is between them.
const LOG_BYTES: usize = 1 << 16;
const PROBE: usize = 1 << 40;
/// Past the probe's end: a rep's iterations all at once stay in it.
const PROBE_GUARD: usize = 1 << 33;
const HELPER_STACK: usize = 1 << 16;

unsafe extern "C" {
    fn dbt_enter(ctx: *mut Context, target: u64);
    fn dbt_exit();
    fn dbt_helper();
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
    "pxor xmm0, xmm0",
    "pxor xmm1, xmm1",
    "pxor xmm2, xmm2",
    "pxor xmm3, xmm3",
    "pxor xmm4, xmm4",
    "pxor xmm5, xmm5",
    "pxor xmm6, xmm6",
    "pxor xmm7, xmm7",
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
    //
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
    "mov rsp, [r15 + 0x30]",
    "pushfq",
    "pop rax",
    "mov [r15 + 0x20], rax",
    "2:",
    "cld",
    "pop r15",
    "pop r14",
    "pop r13",
    "pop r12",
    "pop rbp",
    "pop rbx",
    "ret",
    //
    // r8d what is asked, r9d the guest's address, r10 where to go on.
    ".globl dbt_helper",
    "dbt_helper:",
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
    "mov [r15 + 0x80], r10",
    "mov rsp, [r15 + 0x30]",
    "pushfq",
    "pop rax",
    "mov [r15 + 0x20], rax",
    "cld",
    "mov rdi, r15",
    "mov esi, r8d",
    "mov edx, r9d",
    // dbt_enter's six pushes leave it 8 bytes off.
    "sub rsp, 8",
    "call {helper}",
    "add rsp, 8",
    "test eax, eax",
    "jnz 2b",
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
    "jmp qword ptr [r15 + 0x80]",
    helper = sym dbt_helper_rs,
);

fn map(size: usize, prot: i32) -> *mut u8 {
    let p = unsafe {
        libc::mmap(std::ptr::null_mut(), size, prot, libc::MAP_PRIVATE | libc::MAP_ANONYMOUS | libc::MAP_NORESERVE, -1, 0)
    };
    assert!(p != libc::MAP_FAILED, "cannot map {size:#x} bytes");
    p.cast()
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
    ctx: Box<Context>,
    instructions: Instructions,
    code: &'static [u8],
    code_base: u32,
    fs_base: u32,
    side: *mut Side,
    fill: *mut Fill,
    translations: Vec<Option<Box<Translations>>>,
    current: usize,
    log: *mut u8,
    probe_end: u64,
    folds: *mut Folds,
    pub stop: Stop,
    /// Where the run stopped: the guest's address of its instruction.
    pub eip: u32,
    /// The blocks the run ran, the way in included.
    pub blocks: u64,
    pub watch: Watch,
    /// The copies of game functions of all the process's tests, by base.
    pub zones: Vec<Zone>,
    /// EFLAGS at a run's start.
    pub entry_flags: u64,
    running: bool,
    profiled: bool,
    /// Entry lookup hits/misses and requests to translate a previously unseen target.
    pub cache_counts: [u64; 3],
}

static mut ENGINE: *mut Engine = std::ptr::null_mut();

fn engine() -> &'static mut Engine {
    unsafe { &mut *ENGINE }
}

pub(super) extern "C" fn flush_instructions() {
    let e = engine();
    e.instructions.flush(&mut e.ctx);
}

impl Engine {
    /// `code` is the guest's code at `code_base`, in whole pages; `side` is
    /// its memory, whose base GS will hold from here on.
    pub fn new(code: &'static [u8], code_base: u32, fs_base: u32, side: *mut Side, fill: *mut Fill) -> Box<Self> {
        let helper = map(HELPER_STACK, libc::PROT_READ | libc::PROT_WRITE);
        let log = map(LOG_BYTES + 4096, libc::PROT_READ | libc::PROT_WRITE);
        unsafe { libc::mprotect(log.add(LOG_BYTES).cast(), 4096, libc::PROT_NONE) };
        let probe = map(PROBE + PROBE_GUARD, libc::PROT_READ);
        unsafe { libc::mprotect(probe.add(PROBE).cast(), PROBE_GUARD, libc::PROT_NONE) };
        let base = unsafe { (*side).mem } as u64;
        let ctx = Box::new(Context {
            helper_rsp: helper as u64 + HELPER_STACK as u64 - 64,
            record_instruction: dbt_record as *const () as u64,
            exit: dbt_exit as *const () as u64,
            helper: dbt_helper as *const () as u64,
            base,
            unbase: base.wrapping_neg(),
            limit_end: probe as u64 + PROBE as u64,
            ..Default::default()
        });
        let mut e = Box::new(Self {
            ctx,
            instructions: Instructions::default(),
            code,
            code_base,
            fs_base,
            side,
            fill,
            translations: (0..Mode::COUNT).map(|_| None).collect(),
            current: 0,
            log,
            probe_end: probe as u64 + PROBE as u64,
            folds: std::ptr::null_mut(),
            stop: Stop::Returned,
            eip: 0,
            blocks: 0,
            watch: Watch::default(),
            zones: Vec::new(),
            entry_flags: 0x202,
            running: false,
            profiled: std::env::var_os("CIV3R_PROFILE").is_some(),
            cache_counts: [0; 3],
        });
        unsafe {
            ENGINE = &mut *e;
            asm!("wrgsbase {}", in(reg) base);
        }
        e
    }

    /// Forked suite workers share stderr. Keep each write of complete lines
    /// within the atomic write size of a pipe.
    pub fn share_trace_output(&mut self) {
        self.instructions.shared_output = true;
    }

    fn translations(&mut self, mode: Mode) -> &mut Translations {
        let k = mode.index();
        self.current = k;
        self.translations[k].get_or_insert_with(|| {
            let table = map(TABLE, libc::PROT_READ | libc::PROT_WRITE).cast::<u64>();
            unsafe { *table.add(MAGIC as usize) = dbt_exit as *const () as u64 };
            let cover = if mode.cover {
                map(COVER_PAGES + 2 * self.code.len(), libc::PROT_READ | libc::PROT_WRITE)
            } else {
                std::ptr::null_mut()
            };
            Box::new(Translations {
                mode,
                table,
                out: map(HOST_CODE, libc::PROT_READ | libc::PROT_WRITE | libc::PROT_EXEC),
                out_size: HOST_CODE,
                used: 0,
                starts: HashMap::new(),
                bodies: HashMap::new(),
                tbs: Vec::new(),
                sites: Vec::new(),
                ops: Vec::new(),
                cover,
                unsupported: HashMap::new(),
            })
        })
    }

    fn translate(&mut self, guest: u32) -> u64 {
        if self.profiled { self.cache_counts[2] += 1; }
        let t = self.translations[self.current].as_mut().expect("translations of the mode");
        Translator::new(t, self.code, self.code_base, self.fs_base, &self.watch, &self.zones).translate(guest)
    }

    fn in_code(&self, a: u32) -> bool {
        a.wrapping_sub(self.code_base) < self.code.len() as u32
    }

    /// Runs from `entry`, with the block limit counted from the way in.
    /// `folds` takes the events of the log as they come. Not
    /// a method: signals change the engine while this waits for the code.
    pub fn run(mode: Mode, entry: u32, regs: [u32; 8], x87: &X87, mxcsr: u32, max_blocks: u64, folds: *mut Folds) -> ([u32; 8], X87) {
        if mode.print {
            let e = engine();
            e.instructions.prepare(&mut e.ctx);
        }
        engine().translations(mode);
        engine().folds = folds;
        engine().stop = Stop::Returned;
        engine().eip = MAGIC;
        if !engine().in_code(entry) {
            engine().stop = Stop::Wild { address: entry };
            engine().eip = entry;
            engine().blocks = 1;
            return (regs, *x87);
        }
        let current = engine().current;
        let target = match unsafe { *engine().translations[current].as_ref().unwrap().table.add(entry as usize) } {
            0 => {
                if engine().profiled { engine().cache_counts[1] += 1; }
                engine().translate(entry)
            }
            h => {
                if engine().profiled { engine().cache_counts[0] += 1; }
                h
            }
        };
        let t = engine().translations[current].as_ref().unwrap();
        let (table, cover) = (t.table, t.cover);
        let probe_end = engine().probe_end;
        let log = engine().log;
        let c: *mut Context = &mut *engine().ctx;
        let start_r11 = probe_end.wrapping_sub(max_blocks.min(PROBE as u64));
        unsafe {
            (*c).regs = regs;
            (*c).flags = engine().entry_flags;
            (*c).virtual_flags = 0;
            (*c).guest_cw = x87.cw;
            (*c).guest_mxcsr = mxcsr;
            (*c).saved_r11 = start_r11;
            (*c).saved_r12 = cover as u64;
            (*c).saved_r13 = log as u64;
            (*c).saved_r14 = table as u64;
        }
        let mut image = [0u8; 108];
        let real = X87 { cw: x87.cw | 0x3F, ..*x87 };
        write_fsave(&mut image, &real);
        if mode.print {
            super::instruction_trace::begin(c);
        }
        unsafe {
            asm!("frstor [{}]", in(reg) image.as_ptr(), options(nostack));
            engine().running = true;
            dbt_enter(c, target);
            engine().running = false;
            asm!("fnsave [{}]", in(reg) image.as_mut_ptr(), options(nostack));
            let host_mxcsr: u32 = 0x1F80;
            asm!("ldmxcsr [{}]", in(reg) &host_mxcsr, options(nostack, readonly));
        }
        if mode.print {
            flush_instructions();
            super::instruction_trace::end();
        }
        engine().flush_log();
        engine().blocks = unsafe { (*c).saved_r11 }.wrapping_sub(start_r11) + 1;
        let mut out = read_fsave(&image);
        out.cw = unsafe { (*c).guest_cw };
        (unsafe { (*c).regs }, out)
    }

    /// The blocks that ran since the last time this was asked: (guest
    /// address, size in bytes), by address.
    pub fn take_cover(&mut self, mode: Mode, out: &mut Vec<(u32, u32)>) {
        let Some(t) = &self.translations[mode.index()] else { return };
        if t.cover.is_null() {
            return;
        }
        let pages = self.code.len().div_ceil(PAGE as usize);
        for p in 0..pages {
            unsafe {
                if *t.cover.add(p) == 0 {
                    continue;
                }
                *t.cover.add(p) = 0;
                let fine = t.cover.add(COVER_PAGES + 2 * p * PAGE as usize).cast::<u16>();
                for k in 0..PAGE as usize {
                    let size = *fine.add(k);
                    if size != 0 {
                        out.push((self.code_base + (p * PAGE as usize + k) as u32, size as u32));
                        *fine.add(k) = 0;
                    }
                }
            }
        }
    }

    pub fn unsupported(&self) -> Vec<((u32, iced_x86::Code), u64)> {
        self.translations.iter().flatten().flat_map(|t| t.unsupported.iter().map(|(k, n)| (*k, *n))).collect()
    }

    /// Folds the log's entries so far.
    fn flush_log(&mut self) {
        let end = self.ctx.saved_r13 as *const u32;
        unsafe { (*self.folds).drain(self.log as *const u32, end) };
        self.ctx.saved_r13 = self.log as u64;
    }

    /// Where in the guest's code a host address is.
    fn guest_ip_at(&self, host: u64) -> u32 {
        let t = self.translations[self.current].as_ref().unwrap();
        let off = host.wrapping_sub(t.out as u64);
        if off >= t.used as u64 {
            return 0;
        }
        let off = off as u32;
        let Some(k) = t.tbs.partition_point(|b| b.host <= off).checked_sub(1) else { return 0 };
        let b = &t.tbs[k];
        let within = off - b.host;
        let Some(n) = b.insns.partition_point(|&(h, _)| h <= within).checked_sub(1) else { return 0 };
        b.insns[n].1
    }

    /// Handles a signal in translated code. False if it isn't this run's.
    ///
    /// # Safety
    /// `info` and `uctx` are what the kernel gave a handler on the alternate
    /// stack, and nothing else may be using the engine: the signal interrupts
    /// the translated code, which holds nothing.
    pub unsafe fn signal(sig: i32, info: *const libc::siginfo_t, uctx: *mut libc::c_void) -> bool {
        let e = engine();
        if !e.running {
            return false;
        }
        let gr = unsafe { &mut (*uctx.cast::<libc::ucontext_t>()).uc_mcontext.gregs };
        let rip = gr[libc::REG_RIP as usize] as u64;
        let t = e.translations[e.current].as_ref().unwrap();
        if rip != 0 && rip.wrapping_sub(t.out as u64) >= t.used as u64 {
            return false;
        }
        let addr = unsafe { (*info).si_addr() } as u64;
        let code = unsafe { (*info).si_code };
        match sig {
            libc::SIGSEGV => {
                if rip == 0 {
                    // The jump table has no entry for r8d.
                    let target = gr[libc::REG_R8 as usize] as u32;
                    if e.in_code(target) {
                        gr[libc::REG_RIP as usize] = e.translate(target) as i64;
                        return true;
                    }
                    e.stop = Stop::Wild { address: target };
                    e.eip = target;
                    gr[libc::REG_RIP as usize] = dbt_exit as *const () as i64;
                    return true;
                }
                if addr >= e.probe_end && addr < e.probe_end + PROBE_GUARD as u64 {
                    e.stop = Stop::Limit;
                    e.eip = e.guest_ip_at(rip);
                    gr[libc::REG_RIP as usize] = dbt_exit as *const () as i64;
                    return true;
                }
                if addr >= e.log as u64 + LOG_BYTES as u64 && addr < e.log as u64 + LOG_BYTES as u64 + 4096 {
                    e.ctx.saved_r13 = gr[libc::REG_R13 as usize] as u64;
                    e.flush_log();
                    gr[libc::REG_R13 as usize] = e.ctx.saved_r13 as i64;
                    return true;
                }
                let side = unsafe { &mut *e.side };
                let fill = unsafe { &*e.fill };
                if let Some(guest) = side.guest_of(addr) {
                    // Past the top only page 0 shows; below or further, only
                    // a string instruction gets there.
                    if guest < (1 << 32) + PAGE as u64 {
                        if side.demand(fill, guest as u32 & !(PAGE - 1), crate::memory::MAX_DEMAND_PAGES) {
                            return true;
                        }
                        if !e.string_stop(gr) {
                            e.fault_stop(rip, guest as u32, gr);
                        }
                    } else {
                        e.string_wraps(rip, gr);
                        return true;
                    }
                } else if code == libc::SI_KERNEL {
                    e.stop = Stop::Interrupt(13);
                    e.eip = e.guest_ip_at(rip);
                } else {
                    e.stop = Stop::Unsupported { eip: e.guest_ip_at(rip) };
                    e.eip = e.guest_ip_at(rip);
                }
            }
            libc::SIGFPE => {
                // A division: x87 and SSE exceptions are masked.
                e.stop = if code == 1 || code == 2 {
                    Stop::Interrupt(0)
                } else {
                    Stop::Unsupported { eip: e.guest_ip_at(rip) }
                };
                e.eip = e.guest_ip_at(rip);
            }
            libc::SIGILL => {
                e.stop = Stop::Interrupt(6);
                e.eip = e.guest_ip_at(rip);
            }
            libc::SIGBUS | libc::SIGTRAP => {
                e.stop = Stop::Unsupported { eip: e.guest_ip_at(rip) };
                e.eip = e.guest_ip_at(rip);
            }
            _ => return false,
        }
        e.unbase_string(rip, gr);
        gr[libc::REG_RIP as usize] = dbt_exit as *const () as i64;
        true
    }

    /// The string instruction at a host address.
    fn site_at(&self, rip: u64) -> Option<(u32, StringOp)> {
        let t = self.translations[self.current].as_ref().unwrap();
        let off = rip.wrapping_sub(t.out as u64) as u32;
        let k = t.sites.partition_point(|s| s.host <= off).checked_sub(1)?;
        let s = &t.sites[k];
        (s.host == off).then_some((s.end, s.op))
    }

    /// A run that ends in a string instruction: its rsi and rdi hold host
    /// addresses, and the blocks of its iterations so far are not counted yet.
    fn unbase_string(&mut self, rip: u64, gr: &mut [i64; 23]) {
        if let Some((_, op)) = self.site_at(rip) {
            let base = self.ctx.base;
            if op.rep {
                let used = (gr[libc::REG_R9 as usize] as u64).wrapping_sub(gr[libc::REG_RCX as usize] as u64);
                gr[libc::REG_R11 as usize] = (gr[libc::REG_R11 as usize] as u64).wrapping_add(used) as i64;
                if used != 0 {
                    self.rep_block(&op, self.eip, gr[libc::REG_RSP as usize] as u32);
                }
            }
            if matches!(op.kind, StringKind::Movs | StringKind::Cmps | StringKind::Lods) {
                gr[libc::REG_RSI as usize] = (gr[libc::REG_RSI as usize] as u64).wrapping_sub(base) as u32 as i64;
            }
            if op.kind != StringKind::Lods {
                gr[libc::REG_RDI as usize] = (gr[libc::REG_RDI as usize] as u64).wrapping_sub(base) as u32 as i64;
            }
        }
    }

    /// A string instruction that faults after more iterations than the limit
    /// leaves stops at the limit first. Whether that is so.
    fn string_stop(&mut self, gr: &mut [i64; 23]) -> bool {
        let rip = gr[libc::REG_RIP as usize] as u64;
        let Some((_, op)) = self.site_at(rip) else { return false };
        if !op.rep {
            return false;
        }
        let used = (gr[libc::REG_R9 as usize] as u64).wrapping_sub(gr[libc::REG_RCX as usize] as u64);
        if (gr[libc::REG_R11 as usize] as u64).wrapping_add(used) >= self.probe_end {
            self.stop = Stop::Limit;
            self.eip = self.guest_ip_at(rip);
            return true;
        }
        false
    }

    /// An access that faults for good: where, and whether a read, which is
    /// what an instruction that reads and writes does first.
    fn fault_stop(&mut self, rip: u64, guest: u32, gr: &[i64; 23]) {
        let err = gr[libc::REG_ERR as usize];
        self.eip = self.guest_ip_at(rip);
        let off = self.eip.wrapping_sub(self.code_base) as usize;
        let i = Decoder::with_ip(32, &self.code[off..], self.eip as u64, DecoderOptions::NONE).decode();
        let write = err & 2 != 0;
        let present = err & 1 != 0;
        let mut factory = InstructionInfoFactory::new();
        let info = factory.info(&i);
        let rmw = info.used_memory().iter().any(|m| matches!(m.access(), OpAccess::ReadWrite | OpAccess::ReadCondWrite));
        // The hardware tells of the page that faults; a state's result names the access.
        let mut address = guest;
        if guest & (PAGE - 1) == 0 && (0..i.op_count()).any(|k| i.op_kind(k) == OpKind::Memory) {
            let at = |r: Register| -> u32 {
                let v = match r.full_register32() {
                    Register::EAX => gr[libc::REG_RAX as usize],
                    Register::ECX => gr[libc::REG_RCX as usize],
                    Register::EDX => gr[libc::REG_RDX as usize],
                    Register::EBX => gr[libc::REG_RBX as usize],
                    Register::ESP => gr[libc::REG_RSP as usize],
                    Register::EBP => gr[libc::REG_RBP as usize],
                    Register::ESI => gr[libc::REG_RSI as usize],
                    Register::EDI => gr[libc::REG_RDI as usize],
                    _ => 0,
                };
                v as u32
            };
            let ea = at(i.memory_base())
                .wrapping_add(at(i.memory_index()).wrapping_mul(i.memory_index_scale()))
                .wrapping_add(i.memory_displacement32());
            if guest.wrapping_sub(ea) < i.memory_size().size() as u32 {
                address = ea;
            }
        }
        self.stop = Stop::Fault { address, read: !write || (!present && rmw) };
    }

    /// A string instruction that reached the end of the address space: it
    /// wraps, which its 64-bit addresses do not, so the rest of its iterations
    /// run here.
    fn string_wraps(&mut self, rip: u64, gr: &mut [i64; 23]) {
        let Some((end, op)) = self.site_at(rip) else {
            self.stop = Stop::Unsupported { eip: self.guest_ip_at(rip) };
            self.eip = self.guest_ip_at(rip);
            gr[libc::REG_RIP as usize] = dbt_exit as *const () as i64;
            return;
        };
        let base = self.ctx.base;
        self.eip = self.guest_ip_at(rip);
        let mut r = StringRegs {
            eax: gr[libc::REG_RAX as usize] as u32,
            ecx: gr[libc::REG_RCX as usize] as u32,
            esi: (gr[libc::REG_RSI as usize] as u64).wrapping_sub(base) as u32,
            edi: (gr[libc::REG_RDI as usize] as u64).wrapping_sub(base) as u32,
            flags: gr[libc::REG_EFL as usize] as u64,
        };
        let eip = self.eip;
        let done = self.run_string(&op, &mut r, eip, false);
        let uses_esi = matches!(op.kind, StringKind::Movs | StringKind::Cmps | StringKind::Lods);
        let uses_edi = op.kind != StringKind::Lods;
        gr[libc::REG_RAX as usize] = r.eax as i64;
        gr[libc::REG_RCX as usize] = r.ecx as i64;
        gr[libc::REG_EFL as usize] = r.flags as i64;
        match done {
            Ok(()) => {
                if uses_esi {
                    gr[libc::REG_RSI as usize] = base.wrapping_add(r.esi as u64) as i64;
                }
                if uses_edi {
                    gr[libc::REG_RDI as usize] = base.wrapping_add(r.edi as u64) as i64;
                }
                let t = self.translations[self.current].as_ref().unwrap();
                gr[libc::REG_RIP as usize] = (t.out as u64 + end as u64) as i64;
            }
            Err(stop) => {
                self.stop = stop;
                let used = (gr[libc::REG_R9 as usize] as u64).wrapping_sub(r.ecx as u64);
                gr[libc::REG_R11 as usize] = (gr[libc::REG_R11 as usize] as u64).wrapping_add(used) as i64;
                if used != 0 {
                    self.rep_block(&op, eip, gr[libc::REG_RSP as usize] as u32);
                }
                if uses_esi {
                    gr[libc::REG_RSI as usize] = r.esi as i64;
                }
                if uses_edi {
                    gr[libc::REG_RDI as usize] = r.edi as i64;
                }
                gr[libc::REG_RIP as usize] = dbt_exit as *const () as i64;
            }
        }
    }

    /// Makes the bytes of an access there, or says why not.
    fn ensure(&mut self, addr: u32, size: u32, write: bool) -> Result<(), Stop> {
        let side = unsafe { &mut *self.side };
        let fill = unsafe { &*self.fill };
        let mut page = addr & !(PAGE - 1);
        let last = addr.wrapping_add(size - 1) & !(PAGE - 1);
        loop {
            let code = page.wrapping_sub(self.code_base) < self.code.len() as u32;
            let fault = Stop::Fault { address: addr, read: !write };
            if code {
                if write {
                    return Err(fault);
                }
            } else if !(page == MAGIC
                || page == crate::memory::GDT
                || side.has_region(page)
                || side.has_demand(page)
                || side.fill_on_fault(fill, page)
                || side.demand(fill, page, crate::memory::MAX_DEMAND_PAGES))
            {
                return Err(fault);
            }
            if page == last {
                return Ok(());
            }
            page = page.wrapping_add(PAGE);
        }
    }

    fn read(&mut self, addr: u32, size: u32) -> Result<u32, Stop> {
        self.ensure(addr, size, false)?;
        let side = unsafe { &*self.side };
        let mut v = 0u32;
        for k in 0..size {
            v |= (unsafe { *side.at(addr.wrapping_add(k)) } as u32) << (8 * k);
        }
        Ok(v)
    }

    fn write(&mut self, addr: u32, size: u32, v: u32) -> Result<(), Stop> {
        self.ensure(addr, size, true)?;
        let side = unsafe { &*self.side };
        for k in 0..size {
            unsafe { *side.at(addr.wrapping_add(k)) = (v >> (8 * k)) as u8 };
        }
        Ok(())
    }

    /// A string instruction's iterations, one at a time, each a block; with
    /// `hits`, here is where the blocks count. Registers stay precise for a
    /// fault.
    fn run_string(&mut self, op: &StringOp, r: &mut StringRegs, eip: u32, hits: bool) -> Result<(), Stop> {
        let width: u32 = if op.addr16 { 0xFFFF } else { u32::MAX };
        let down = r.flags & 0x400 != 0;
        let delta = if down { op.step.wrapping_neg() } else { op.step };
        let count = |c: u32| c & width;
        let mode = self.translations[self.current].as_ref().unwrap().mode;
        if op.rep && count(r.ecx) == 0 {
            return Ok(());
        }
        let step_reg = |reg: u32| (reg & !width) | (reg.wrapping_add(delta) & width);
        loop {
            if mode.trace {
                unsafe { (*self.folds).eip = eip };
            }
            let src = op.seg_base.wrapping_add(r.esi & width);
            let dst = r.edi & width;
            match op.kind {
                StringKind::Movs => {
                    let v = self.read(src, op.step)?;
                    self.note_read(src, op.step);
                    self.write(dst, op.step, v)?;
                    self.note_write(dst, op.step);
                    r.esi = step_reg(r.esi);
                    r.edi = step_reg(r.edi);
                }
                StringKind::Stos => {
                    self.write(dst, op.step, r.eax)?;
                    self.note_write(dst, op.step);
                    r.edi = step_reg(r.edi);
                }
                StringKind::Lods => {
                    let v = self.read(src, op.step)?;
                    self.note_read(src, op.step);
                    let mask = if op.step == 4 { u32::MAX } else { (1u32 << (8 * op.step)) - 1 };
                    r.eax = (r.eax & !mask) | (v & mask);
                    r.esi = step_reg(r.esi);
                }
                StringKind::Scas => {
                    let v = self.read(dst, op.step)?;
                    self.note_read(dst, op.step);
                    r.flags = cmp_flags(r.flags, r.eax, v, op.step);
                    r.edi = step_reg(r.edi);
                }
                StringKind::Cmps => {
                    let d = self.read(dst, op.step)?;
                    self.note_read(dst, op.step);
                    let s = self.read(src, op.step)?;
                    self.note_read(src, op.step);
                    r.flags = cmp_flags(r.flags, s, d, op.step);
                    r.esi = step_reg(r.esi);
                    r.edi = step_reg(r.edi);
                }
            }
            if !op.rep {
                return Ok(());
            }
            r.ecx = (r.ecx & !width) | (r.ecx.wrapping_sub(1) & width);
            if matches!(op.kind, StringKind::Cmps | StringKind::Scas) && (r.flags & 0x40 != 0) != op.rep_zf {
                return Ok(());
            }
            if hits {
                self.ctx.saved_r11 = self.ctx.saved_r11.wrapping_add(1);
                if self.ctx.saved_r11 >= self.probe_end {
                    return Err(Stop::Limit);
                }
                self.rep_block(op, eip, self.ctx.regs[4]);
            }
            if count(r.ecx) == 0 {
                return Ok(());
            }
        }
    }

    /// A block that is the rep alone ran, of a string instruction here.
    fn rep_block(&mut self, op: &StringOp, eip: u32, esp: u32) {
        let t = self.translations[self.current].as_ref().unwrap();
        if t.mode.cover {
            let off = (eip - self.code_base) as usize;
            unsafe {
                *t.cover.add(off >> 12) = 1;
                *t.cover.add(COVER_PAGES + 2 * off).cast::<u16>() = op.len as u16;
            }
        }
        if t.mode.log_blocks {
            unsafe { (*self.folds).on_block(eip, esp) };
        }
    }

    fn note_read(&mut self, addr: u32, size: u32) {
        let mode = self.translations[self.current].as_ref().unwrap().mode;
        if mode.trace {
            unsafe { (*self.folds).on_read(addr, size) };
        }
    }

    fn note_write(&mut self, addr: u32, size: u32) {
        let mode = self.translations[self.current].as_ref().unwrap().mode;
        if mode.log_writes {
            unsafe { (*self.folds).on_write(addr, size, false) };
        }
    }

    /// `frstor` or `fldenv` with the guest's control word kept aside.
    fn restore_env(&mut self, size: usize, eip: u32) -> u32 {
        let addr = self.ctx.arg;
        let mut image = [0u8; 108];
        for k in 0..size {
            match self.read(addr.wrapping_add(k as u32), 1) {
                Ok(v) => image[k] = v as u8,
                Err(stop) => {
                    self.stop = stop;
                    self.eip = eip;
                    return 1;
                }
            }
        }
        self.note_read(addr, 2);
        self.ctx.guest_cw = u16::from_le_bytes([image[0], image[1]]);
        image[0] |= 0x3F;
        unsafe {
            if size == 108 {
                asm!("frstor [{}]", in(reg) image.as_ptr(), options(nostack));
            } else {
                asm!("fldenv [{}]", in(reg) image.as_ptr(), options(nostack));
            }
        }
        0
    }
}

pub struct StringRegs {
    pub eax: u32,
    pub ecx: u32,
    pub esi: u32,
    pub edi: u32,
    pub flags: u64,
}

/// The flags a `cmp a, b` of `size` bytes leaves, in those it changes.
fn cmp_flags(flags: u64, a: u32, b: u32, size: u32) -> u64 {
    let out: u64;
    unsafe {
        match size {
            1 => asm!("cmp {a:l}, {b:l}", "pushfq", "pop {out}", a = in(reg_abcd) a, b = in(reg_abcd) b, out = lateout(reg) out),
            2 => asm!("cmp {a:x}, {b:x}", "pushfq", "pop {out}", a = in(reg) a, b = in(reg) b, out = lateout(reg) out),
            _ => asm!("cmp {a:e}, {b:e}", "pushfq", "pop {out}", a = in(reg) a, b = in(reg) b, out = lateout(reg) out),
        }
    }
    const ARITHMETIC: u64 = 0x8D5;
    (flags & !ARITHMETIC) | (out & ARITHMETIC)
}

/// What a guest's `cpuid` finds: a fixed answer, so that no state depends on
/// the host's CPU. By leaf, then the last basic leaf's answer for all that it
/// does not know.
fn cpuid(leaf: u32, sub: u32) -> [u32; 4] {
    const LAST: [u32; 4] = [0x7, 0x240, 0x340, 0];
    match leaf {
        0 => [0xD, 0x756E_6547, 0x6C65_746E, 0x4965_6E69],
        1 => [0x306C4, 0x800, 0xCED8_2203, 0x078B_FBFD],
        2 => [1, 0, 0, 0x2C307D],
        4 => match sub {
            0 => [0x121, 0x01C0_003F, 0x3F, 1],
            1 => [0x122, 0x01C0_003F, 0x3F, 1],
            2 => [0x143, 0x03C0_003F, 0xFFF, 1],
            _ => [0, 0, 0, 0],
        },
        5 => [0, 0, 3, 0],
        6 => [4, 0, 0, 0],
        7 => {
            if sub == 0 {
                [0, 0x389, 0, 0]
            } else {
                [0, 0, 0, 0]
            }
        }
        3 | 8..=0xC | 0x8000_0004 | 0x8000_0007 | 0x4000_0000 | 0x4000_0001 => [0, 0, 0, 0],
        0xD => match sub {
            0 => LAST,
            1 => [1, 0, 0, 0],
            2 => [0x100, 0x240, 0, 0],
            _ => [0, 0, 0, 0],
        },
        0x8000_0000 => [0x8000_0008, 0x756E_6547, 0x6C65_746E, 0x4965_6E69],
        0x8000_0001 => [0x306C4, 0, 0x21, 0x2810_0800],
        0x8000_0002 => [0x6574_6E49, 0x6F43_206C, 0x5020_6572, 0x6563_6F72],
        0x8000_0003 => [0x726F_7373, 0x6148_2820, 0x6C65_7773, 0x296C],
        0x8000_0005 => [0x01FF_01FF, 0x01FF_01FF, 0x4002_0140, 0x4002_0140],
        0x8000_0006 => [0, 0x4200_4200, 0x0200_8140, 0],
        0x8000_0008 => [0x3028, 0, 0, 0],
        _ => LAST,
    }
}

/// What translated code asks of Rust. Returns non-zero to end the run.
unsafe extern "C" fn dbt_helper_rs(ctx: *mut Context, what: u32, eip: u32) -> u32 {
    let e = engine();
    let c = unsafe { &mut *ctx };
    let arg = what & !HELP_KIND;
    match what & HELP_KIND {
        HELP_TRAP => {
            e.stop = Stop::Interrupt(arg);
            e.eip = eip;
            1
        }
        HELP_UNSUPPORTED => {
            e.stop = Stop::Unsupported { eip };
            e.eip = eip;
            1
        }
        HELP_CPUID => {
            let [a, b, d, f] = cpuid(c.regs[0], c.regs[1]);
            c.regs[0] = a;
            c.regs[3] = b;
            c.regs[1] = d;
            c.regs[2] = f;
            0
        }
        HELP_LDMXCSR => match e.read(c.arg, 4) {
            Ok(v) => {
                c.guest_mxcsr = v;
                // What it rounds with, but every exception masked.
                let real = v | 0x1F80;
                // A guest's value in the host's reserved bits would raise #GP.
                let real = real & 0xFFFF;
                unsafe { asm!("ldmxcsr [{}]", in(reg) &real, options(nostack, readonly)) };
                0
            }
            Err(stop) => {
                e.stop = stop;
                e.eip = eip;
                1
            }
        },
        HELP_FRSTOR => e.restore_env(108, eip),
        HELP_FLDENV => e.restore_env(28, eip),
        HELP_WATCH => {
            // The guest's xmm registers are the host's, which Rust may use.
            #[repr(align(16))]
            struct Saved([u8; 512]);
            let mut saved = Saved([0; 512]);
            unsafe { asm!("fxsave64 [{}]", in(reg) saved.0.as_mut_ptr(), options(nostack)) };
            (e.watch.hook)(eip, &c.regs);
            unsafe { asm!("fxrstor64 [{}]", in(reg) saved.0.as_ptr(), options(nostack)) };
            0
        }
        HELP_STRING => {
            let op = e.translations[e.current].as_ref().unwrap().ops[arg as usize];
            e.ctx.saved_r13 = c.saved_r13;
            e.flush_log();
            let mut r = StringRegs { eax: c.regs[0], ecx: c.regs[1], esi: c.regs[6], edi: c.regs[7], flags: c.flags };
            let done = e.run_string(&op, &mut r, eip, true);
            c.regs[0] = r.eax;
            c.regs[1] = r.ecx;
            c.regs[6] = r.esi;
            c.regs[7] = r.edi;
            c.flags = r.flags;
            match done {
                Ok(()) => 0,
                Err(stop) => {
                    e.stop = stop;
                    e.eip = eip;
                    1
                }
            }
        }
        other => panic!("no helper {other:#x}"),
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
        st[(k + top as usize) & 7] = (u64::from_le_bytes(image[at..at + 8].try_into().unwrap()), word(at + 8));
    }
    X87 { cw: word(0), sw, tag: word(8), st }
}
