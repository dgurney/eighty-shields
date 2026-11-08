//! Runs Unicorn beside the native reference on every state, exactly as the old
//! C++ driver did, and writes where they disagree: the proof that the native
//! reference may replace it. It goes away with Unicorn.
//!
//! Each state's disagreement is a line of the file DIFFTEST_ORACLE_OUT (else
//! standard error):
//!
//!   O <id> <state> <opts> [N] <field>=<native>/<unicorn> ...
//!
//! with N where the test takes its x87 results from the host CPU whatever
//! Unicorn says. Fields: status, eip, fault, read; a register's name (with ~
//! where the test does not compare it); fcw, fsw (fsw~ for bits not compared),
//! tag, st<k>; [addr] for memory, with words= their number; blocks (those of one
//! side only, `a:size`), nblocks; kept= a dead byte's writer, keptn= their
//! number; fp, bad_return; ran<variant> of a c line's verdict; trace-* of the
//! second fill's traces.

use std::borrow::Cow;
use std::collections::BTreeMap;
use std::fs::OpenOptions;
use std::io::Write;
use std::os::raw::{c_char, c_int, c_void};

use crate::compare::Final;
use crate::driver::{Globals, SEL_DATA, SEL_FS, SEL_SS0, driver_pages, g, ran_matches};
use crate::fillcheck::{FillDiff, FillRun, FillTrace, traced_copies, traced_masked};
use crate::folds::Folds;
use crate::memory::{GDT, MAGIC, OPT_NATIVE, OPT_X87, PAGE, Side, USER_ENTRY, USER_FRAME};
use crate::spec::{REG_NAMES, State, Test};

const UC_ARCH_X86: c_int = 4;
const UC_MODE_32: c_int = 4;
const UC_X86_REG_EIP: c_int = 26;
const UC_X86_REG_EFLAGS: c_int = 25;
const UC_X86_REG_ESP: c_int = 30;
const UC_X86_REG_FP0: c_int = 82;
const UC_X86_REG_FPSW: c_int = 31;
const UC_X86_REG_FPCW: c_int = 246;
const UC_X86_REG_FPTAG: c_int = 247;
const UC_X86_REG_GDTR: c_int = 243;
const UC_X86_REG_SS: c_int = 49;
const UC_X86_REG_DS: c_int = 17;
const UC_X86_REG_ES: c_int = 28;
const UC_X86_REG_FS: c_int = 32;
const UC_X86_REG_GS: c_int = 33;
const UC_HOOK_INTR: c_int = 1;
const UC_HOOK_CODE: c_int = 4;
const UC_HOOK_BLOCK: c_int = 8;
const UC_HOOK_MEM_WRITE: c_int = 2048;
const UC_HOOK_MEM_READ: c_int = 1024;
const UC_HOOK_MEM_INVALID: c_int = 1008;
const UC_MEM_READ_UNMAPPED: c_int = 19;
const UC_MEM_WRITE_UNMAPPED: c_int = 20;
const UC_MEM_FETCH_UNMAPPED: c_int = 21;
const UC_MEM_FETCH_PROT: c_int = 24;
const UC_MEM_READ_PROT: c_int = 23;
const UC_PROT_READ: u32 = 1;
const UC_PROT_WRITE: u32 = 2;
const UC_PROT_EXEC: u32 = 4;
const UC_PROT_ALL: u32 = 7;

const UC_REGS: [c_int; 8] = [19, 22, 24, 21, 30, 20, 29, 23]; // eax, ecx, edx, ebx, esp, ebp, esi, edi

#[repr(C)]
struct Mmr {
    selector: u16,
    base: u64,
    limit: u32,
    flags: u32,
}

#[repr(C)]
#[derive(Default, Clone, Copy)]
struct UcF80 {
    mant: u64,
    se: u16,
    pad: [u8; 6],
}

unsafe extern "C" {
    fn uc_open(arch: c_int, mode: c_int, uc: *mut *mut c_void) -> c_int;
    fn uc_close(uc: *mut c_void) -> c_int;
    fn uc_mem_map_ptr(uc: *mut c_void, address: u64, size: usize, perms: u32, ptr: *mut c_void) -> c_int;
    fn uc_mem_unmap(uc: *mut c_void, address: u64, size: usize) -> c_int;
    fn uc_reg_write(uc: *mut c_void, reg: c_int, value: *const c_void) -> c_int;
    fn uc_reg_read(uc: *mut c_void, reg: c_int, value: *mut c_void) -> c_int;
    fn uc_emu_start(uc: *mut c_void, begin: u64, until: u64, timeout: u64, count: usize) -> c_int;
    fn uc_emu_stop(uc: *mut c_void) -> c_int;
    fn uc_hook_add(uc: *mut c_void, hh: *mut usize, kind: c_int, callback: *mut c_void, user: *mut c_void, begin: u64, end: u64, ...) -> c_int;
    fn uc_hook_del(uc: *mut c_void, hh: usize) -> c_int;
    fn uc_context_alloc(uc: *mut c_void, context: *mut *mut c_void) -> c_int;
    fn uc_context_save(uc: *mut c_void, context: *mut c_void) -> c_int;
    fn uc_context_restore(uc: *mut c_void, context: *mut c_void) -> c_int;
    fn uc_strerror(code: c_int) -> *const c_char;
    fn civ3_catching(f: extern "C" fn(*mut c_void), arg: *mut c_void) -> c_int;
    fn civ3_catch_abort() -> !;
}

/// Unicorn's side of the comparison.
pub struct Oracle {
    pub side: Box<Side>,
    uc: *mut c_void,
    clean: *mut c_void,
    regs: *const u64,
    code_base: u32,
    code_size: u32,
    gdt: Vec<u64>,
    mapped: usize,
    folds: Box<Folds>,
    blocks: BTreeMap<u32, u32>,
    nblocks: u64,
    max_blocks: u64,
    limit: bool,
    intno: i64,
    fault: u64,
    faulted: bool,
    fetch: bool,
    read: bool,
    in_unicorn: bool,
    print: bool,
    out: Option<std::fs::File>,
    lines: Vec<u8>,
}

impl Oracle {
    pub fn new(code: &'static [u8], code_base: u32, code_size: u32, gdt: &[u64], words: u64) -> Self {
        let side = Box::new(Side::new(false, words));
        side.commit(code_base, code_size);
        unsafe { std::ptr::copy_nonoverlapping(code.as_ptr(), side.at(code_base), code.len()) };
        side.commit(MAGIC, PAGE);
        side.commit(GDT, PAGE);
        let out = std::env::var("DIFFTEST_ORACLE_OUT").ok().map(|p| OpenOptions::new().create(true).append(true).open(p).expect("cannot open the oracle's file"));
        Self {
            side,
            uc: std::ptr::null_mut(),
            clean: std::ptr::null_mut(),
            regs: std::ptr::null(),
            code_base,
            code_size,
            gdt: gdt.to_vec(),
            mapped: 0,
            folds: Box::new(Folds::new(Vec::new())),
            blocks: BTreeMap::new(),
            nblocks: 0,
            max_blocks: 0,
            limit: false,
            intno: -1,
            fault: 0,
            faulted: false,
            fetch: false,
            read: false,
            in_unicorn: false,
            print: std::env::var_os("DIFFTEST_TRACE").is_some(),
            out,
            lines: Vec::new(),
        }
    }
}

fn o() -> &'static mut Oracle {
    &mut g().oracle
}

fn die(msg: &str) -> ! {
    eprintln!("driver: {msg}");
    std::process::exit(2)
}

pub fn in_space(addr: u64) -> Option<u32> {
    let base = g().oracle.side.mem as u64;
    (addr.wrapping_sub(base) < 1 << 32).then(|| (addr - base) as u32)
}

pub fn on_signal(sig: c_int) -> bool {
    if sig == libc::SIGFPE && o().in_unicorn {
        // On x86-64 hosts QEMU's idiv helpers divide on the host, so
        // INT64_MIN / -1 raises SIGFPE inside Unicorn instead of #DE in the guest.
        unsafe { civ3_catch_abort() };
    }
    false
}

/// Unmaps what the last state mapped of the demand pages.
pub fn release(gl: &mut Globals) {
    let a = &mut gl.oracle;
    for k in 0..a.mapped {
        if unsafe { uc_mem_unmap(a.uc, a.side.demand_pages[k] as u64, PAGE as usize) } != 0 {
            die("uc_mem_unmap failed");
        }
    }
    a.mapped = 0;
    a.side.release();
}

pub fn copy_page(gl: &mut Globals, page: u32, size: usize) {
    let a = &mut gl.oracle;
    a.side.fill_range(&gl.fill, page, size, true);
    unsafe { std::ptr::copy_nonoverlapping(gl.lifted.at(page), a.side.at(page), size) };
}

pub fn open() {
    let gl = g();
    let a = &mut gl.oracle;
    unsafe {
        if uc_open(UC_ARCH_X86, UC_MODE_32, &mut a.uc) != 0 {
            die("uc_open failed");
        }
        let map = |uc, base: u32, size: u32, perms: u32, side: &Side| {
            if uc_mem_map_ptr(uc, base as u64, size as usize, perms, side.at(base).cast()) != 0 {
                die("uc_mem_map_ptr failed");
            }
        };
        for r in &gl.fill.regions {
            map(a.uc, r.base, r.size, if r.code { UC_PROT_READ | UC_PROT_EXEC } else { UC_PROT_READ | UC_PROT_WRITE }, &a.side);
        }
        map(a.uc, MAGIC, PAGE, UC_PROT_ALL, &a.side);
        std::ptr::copy_nonoverlapping(a.gdt.as_ptr().cast::<u8>(), a.side.at(GDT), a.gdt.len() * 8);
        map(a.uc, GDT, PAGE, UC_PROT_ALL, &a.side);
        let gdtr = Mmr { selector: 0, base: GDT as u64, limit: (a.gdt.len() * 8 - 1) as u32, flags: 0 };
        uc_reg_write(a.uc, UC_X86_REG_GDTR, (&raw const gdtr).cast());
        // Data segments must be user-mode ones before the iretd, which would
        // clear them otherwise.
        for (reg, sel) in [
            (UC_X86_REG_SS, SEL_SS0),
            (UC_X86_REG_DS, SEL_DATA),
            (UC_X86_REG_ES, SEL_DATA),
            (UC_X86_REG_GS, SEL_DATA),
            (UC_X86_REG_FS, SEL_FS),
        ] {
            if uc_reg_write(a.uc, reg, (&raw const sel).cast()) != 0 {
                die("cannot load a segment register");
            }
        }
        // An exception that stops emulation is never delivered, so QEMU would
        // treat the next one as a double fault; every run starts from this state.
        uc_context_alloc(a.uc, &mut a.clean);
        uc_context_save(a.uc, a.clean);
        find_regs(a, gl.lifted.mem, gl.reference.mem);
        let mut h = 0usize;
        uc_hook_add(a.uc, &mut h, UC_HOOK_INTR, on_intr as *mut c_void, std::ptr::null_mut(), 1, 0);
        uc_hook_add(a.uc, &mut h, UC_HOOK_BLOCK, on_block as *mut c_void, std::ptr::null_mut(), 1, 0);
        if a.print {
            uc_hook_add(a.uc, &mut h, UC_HOOK_CODE, on_code as *mut c_void, std::ptr::null_mut(), 1, 0);
        }
        uc_hook_add(a.uc, &mut h, UC_HOOK_MEM_INVALID, on_invalid as *mut c_void, std::ptr::null_mut(), 1, 0);
    }
}

/// Where Unicorn keeps the general registers (QEMU's CPUX86State regs, 64 bits
/// each, in the order of UC_REGS): on_block reads ESP for every block, through
/// uc_reg_read in about as long as most blocks take to run. uc_reg_read reads
/// the same place, which the hook's helper call has brought up to date. It is
/// the one place in the process' writable memory that holds the registers'
/// values, given distinct random ones.
fn find_regs(a: &mut Oracle, lifted: *mut u8, reference: *mut u8) {
    let mut vals = [0u32; 8];
    let mut rng = 0x7F4A_7C15_9E37_79B9u64;
    for (k, v) in vals.iter_mut().enumerate() {
        *v = crate::memory::next(&mut rng) as u32;
        if unsafe { uc_reg_write(a.uc, UC_REGS[k], (v as *const u32).cast()) } != 0 {
            die("cannot write a register");
        }
    }
    let maps = std::fs::read_to_string("/proc/self/maps").unwrap();
    let mut found = 0;
    a.regs = std::ptr::null();
    for line in maps.lines() {
        let mut f = line.split_ascii_whitespace();
        let (Some(range), Some(perms)) = (f.next(), f.next()) else { continue };
        let Some((lo, hi)) = range.split_once('-') else { continue };
        let (lo, hi) = (u64::from_str_radix(lo, 16).unwrap(), u64::from_str_radix(hi, 16).unwrap());
        let p = perms.as_bytes();
        if p[0] != b'r' || p[1] != b'w' || p[2] == b'x' {
            continue;
        }
        // Guest memory holds what the tests put there; the translator's
        // tables are vast and empty. QEMU's state is in the C heap.
        if hi - lo > 1 << 28 {
            continue;
        }
        let guest = |m: *mut u8| lo < m as u64 + crate::memory::SPACE as u64 && (m as u64) < hi;
        if guest(lifted) || guest(reference) || guest(a.side.mem) {
            continue;
        }
        let mut q = lo as *const u64;
        let end = (hi as *const u64).wrapping_sub(8);
        while q <= end {
            unsafe {
                if *q as u32 == vals[0] && (1..8).all(|k| *q.add(k) as u32 == vals[k]) {
                    a.regs = q;
                    found += 1;
                }
                q = q.add(1);
            }
        }
    }
    if found != 1 {
        die("cannot find Unicorn's registers");
    }
}

unsafe extern "C" fn on_block(uc: *mut c_void, address: u64, size: u32, _user: *mut c_void) {
    let a = o();
    let address32 = address as u32;
    if address32.wrapping_sub(a.code_base) < a.code_size {
        let m = a.blocks.entry(address32).or_insert(0);
        *m = (*m).max(size);
    }
    let esp = unsafe { *a.regs.add(4) } as u32;
    a.folds.on_block(address32, esp);
    a.nblocks += 1;
    if a.nblocks > a.max_blocks {
        a.limit = true;
        unsafe { uc_emu_stop(uc) };
    }
}

unsafe extern "C" fn on_intr(uc: *mut c_void, intno: u32, _user: *mut c_void) {
    let a = o();
    a.intno = intno as i64;
    if a.print {
        eprintln!("  uc interrupt {intno}");
    }
    unsafe { uc_emu_stop(uc) };
}

unsafe extern "C" fn on_code(uc: *mut c_void, address: u64, size: u32, _user: *mut c_void) {
    let mut r = [0u32; 8];
    let mut efl = 0u32;
    unsafe {
        for k in 0..8 {
            uc_reg_read(uc, UC_REGS[k], (&raw mut r[k]).cast());
        }
        uc_reg_read(uc, UC_X86_REG_EFLAGS, (&raw mut efl).cast());
    }
    eprintln!(
        "  uc {address:08x} ({size}) eax={:08x} ecx={:08x} edx={:08x} ebx={:08x} esp={:08x} ebp={:08x} esi={:08x} edi={:08x} efl={efl:08x}",
        r[0], r[1], r[2], r[3], r[4], r[5], r[6], r[7]
    );
}

fn eip(uc: *mut c_void) -> u32 {
    let mut e = 0u32;
    unsafe { uc_reg_read(uc, UC_X86_REG_EIP, (&raw mut e).cast()) };
    e
}

/// With float stores asked after: decodes the instruction at EIP, which
/// Unicorn keeps exact in memory hooks. The folds forget the ones a later
/// write overlaps.
unsafe extern "C" fn on_write(uc: *mut c_void, _kind: c_int, address: u64, size: c_int, _value: i64, _user: *mut c_void) {
    let a = o();
    let at = eip(uc);
    a.folds.eip = at;
    let mut p = a.side.at(at) as *const u8;
    unsafe {
        while [0x26u8, 0x2E, 0x36, 0x3E, 0x64, 0x65, 0x66, 0x67, 0xF0, 0xF2, 0xF3].contains(&*p) {
            p = p.add(1);
        }
        let reg = (*p.add(1) >> 3) & 7;
        let fsize = if *p == 0xD9 {
            4
        } else if *p == 0xDD {
            8
        } else {
            0
        };
        a.folds.on_write(address as u32, size as u32, (reg == 2 || reg == 3) && fsize == size);
    }
}

unsafe extern "C" fn on_read(uc: *mut c_void, _kind: c_int, address: u64, size: c_int, _value: i64, _user: *mut c_void) {
    let a = o();
    a.folds.eip = eip(uc);
    a.folds.on_read(address as u32, size as u32);
}

unsafe extern "C" fn on_invalid(uc: *mut c_void, kind: c_int, address: u64, size: c_int, _value: i64, _user: *mut c_void) -> bool {
    let gl = g();
    let a = &mut gl.oracle;
    if kind == UC_MEM_READ_UNMAPPED || kind == UC_MEM_WRITE_UNMAPPED {
        // The access may start in a mapped page and end in an unmapped one,
        // or wrap around 4 GiB.
        let end = address + size as u64 - 1;
        let mut mapped = true;
        let mut page = address & !(PAGE as u64 - 1);
        while mapped && page <= end {
            let p = page as u32;
            if !(gl.fill.fixed_page(p) || a.side.has_demand(p)) {
                mapped = a.side.demand(&gl.fill, p, crate::memory::MAX_DEMAND_PAGES);
                if mapped {
                    if unsafe { uc_mem_map_ptr(uc, p as u64, PAGE as usize, UC_PROT_READ | UC_PROT_WRITE, a.side.at(p).cast()) } != 0 {
                        die("uc_mem_map_ptr failed");
                    }
                    a.mapped += 1;
                }
            }
            page += PAGE as u64;
        }
        if mapped {
            return true; // retries the access
        }
    }
    a.faulted = true;
    a.fault = address;
    a.fetch = kind == UC_MEM_FETCH_UNMAPPED || kind == UC_MEM_FETCH_PROT;
    a.read = kind == UC_MEM_READ_UNMAPPED || kind == UC_MEM_READ_PROT;
    false
}

extern "C" fn emulate(arg: *mut c_void) {
    let err = arg.cast::<c_int>();
    let a = o();
    a.in_unicorn = true;
    unsafe { *err = uc_emu_start(a.uc, USER_ENTRY as u64, MAGIC as u64, 0, 0) };
    a.in_unicorn = false;
}

/// Unicorn's run of the state, as the old driver's.
fn run_unicorn(t: &Test, s: &State, trace: *mut FillTrace) -> Final {
    let gl = g();
    let a = &mut gl.oracle;
    let mut f = Final::default();
    let uc = a.uc;
    unsafe {
        uc_context_restore(uc, a.clean);
        for k in 0..8 {
            let v = s.regs[k] as u32;
            uc_reg_write(uc, UC_REGS[k], (&raw const v).cast());
        }
        // Snippets run in user mode, as the game does: popfd there cannot
        // change IF or IOPL. Unicorn starts in ring 0, and QEMU takes the
        // privilege level from SS, which a register write cannot load with a
        // user-mode selector, so an iretd enters the snippet from USER_FRAME.
        let (frame_esp, eflags) = (USER_FRAME, 2u32);
        uc_reg_write(uc, UC_X86_REG_ESP, (&raw const frame_esp).cast());
        uc_reg_write(uc, UC_X86_REG_EFLAGS, (&raw const eflags).cast());
        if let Some(x) = &s.x87 {
            let (cw, sw, tag) = (x.cw as u16, x.sw as u16, x.tag as u16);
            uc_reg_write(uc, UC_X86_REG_FPCW, (&raw const cw).cast());
            uc_reg_write(uc, UC_X86_REG_FPSW, (&raw const sw).cast());
            for k in 0..8 {
                let v = crate::compare::to_f80(x.regs[k]);
                let u = UcF80 { mant: v.0, se: v.1, pad: [0; 6] };
                uc_reg_write(uc, UC_X86_REG_FP0 + k as c_int, (&raw const u).cast());
            }
            uc_reg_write(uc, UC_X86_REG_FPTAG, (&raw const tag).cast());
        }
    }
    a.folds.reset(t);
    a.folds.trace = trace;
    a.blocks.clear();
    a.nblocks = 0;
    a.max_blocks = t.max_blocks;
    a.limit = false;
    a.intno = -1;
    a.faulted = false;
    a.fault = 0;
    a.fetch = false;
    a.read = false;
    // A write hook slows every run down, so only the runs that compare float
    // stores or dead bytes have one.
    let mut handles: Vec<usize> = Vec::new();
    unsafe {
        let mut h = 0usize;
        if t.float_stores() || t.writers() || !trace.is_null() {
            uc_hook_add(uc, &mut h, UC_HOOK_MEM_WRITE, on_write as *mut c_void, std::ptr::null_mut(), 1, 0);
            handles.push(h);
        }
        if !trace.is_null() {
            uc_hook_add(uc, &mut h, UC_HOOK_MEM_READ, on_read as *mut c_void, std::ptr::null_mut(), 1, 0);
            handles.push(h);
        }
    }
    let mut err: c_int = 0;
    let caught = unsafe { civ3_catching(emulate, (&raw mut err).cast()) } != 0;
    if caught {
        // The engine was abandoned in the middle of a helper: replace it.
        a.in_unicorn = false;
        a.mapped = 0;
        unsafe { uc_close(uc) };
        open();
        f.status = Cow::Borrowed("de");
        return f;
    }
    unsafe {
        for h in handles {
            uc_hook_del(uc, h);
        }
    }
    f.eip = eip(uc);
    if a.intno >= 0 {
        f.status = if a.intno == 0 { Cow::Borrowed("de") } else { Cow::Owned(format!("int{}", a.intno)) };
    } else if a.faulted {
        f.status = Cow::Borrowed(if a.fetch { "wild" } else { "fault" });
        f.fault = a.fault;
        f.fault_read = a.read;
    } else if err != 0 {
        let e = unsafe { std::ffi::CStr::from_ptr(uc_strerror(err)) }.to_string_lossy();
        f.status = Cow::Owned(format!("uc:{e}"));
    } else if a.limit {
        f.status = Cow::Borrowed("timeout");
    } else if f.eip != MAGIC {
        f.status = Cow::Owned(format!("eip:{:x}", f.eip));
    } else {
        f.status = Cow::Borrowed("ok");
    }
    unsafe {
        for k in 0..8 {
            uc_reg_read(uc, UC_REGS[k], (&raw mut f.regs[k]).cast());
            if *a.regs.add(k) as u32 != f.regs[k] {
                die("Unicorn's registers moved");
            }
        }
        // EFLAGS (and DF) are not read back: Unicorn's lazily computed flags
        // are not reliable after uc_emu_start returns. Snippets observe flags
        // with pushfd instead.
        uc_reg_read(uc, UC_X86_REG_FPCW, (&raw mut f.cw).cast());
        uc_reg_read(uc, UC_X86_REG_FPSW, (&raw mut f.sw).cast());
        uc_reg_read(uc, UC_X86_REG_FPTAG, (&raw mut f.tag).cast());
        for k in 0..8 {
            let mut u = UcF80::default();
            uc_reg_read(uc, UC_X86_REG_FP0 + k as c_int, (&raw mut u).cast());
            f.st[k] = (u.mant, u.se);
        }
    }
    f.bad_return = a.folds.bad_return;
    f.fp_stores = std::mem::take(&mut a.folds.fp_stores);
    f
}

fn field(out: &mut String, name: &str, n: impl std::fmt::LowerHex, u: impl std::fmt::LowerHex) {
    out.push_str(&format!(" {name}={n:x}/{u:x}"));
}

fn report(a: &mut Oracle, t: &Test, number: usize, fields: &str) {
    if fields.is_empty() {
        return;
    }
    let native = if t.opts & OPT_NATIVE != 0 { " N" } else { "" };
    let _ = writeln!(a.lines, "O {:x} {:x} {:x}{}{}", t.variants[0].id, number, t.opts, native, fields);
    if a.lines.len() > 1 << 16 {
        flush_lines(a);
    }
}

fn flush_lines(a: &mut Oracle) {
    match &mut a.out {
        Some(f) => {
            let _ = f.write_all(&a.lines);
        }
        None => {
            let _ = std::io::stderr().write_all(&a.lines);
        }
    }
    a.lines.clear();
}

pub fn finish_test(_t: &Test) {
    flush_lines(o());
}

fn page_of(side: &Side, gl_fill: &crate::memory::Fill, page: u32, buf: &mut [u8; PAGE as usize]) {
    if side.has_region(page) || side.has_demand(page) || page == MAGIC || page == GDT {
        buf.copy_from_slice(side.bytes(page, PAGE as usize));
    } else {
        gl_fill.initial_words(buf.as_mut_ptr(), page, gl_fill.seed);
    }
}

/// Unicorn's run of the state, against the native reference's that just ended.
/// Returns Unicorn's result, for what the old driver did with it.
pub fn check(t: &Test, s: &State, number: usize, n: &Final, ran: &[(u32, u32)]) -> Final {
    let gl = g();
    driver_pages(gl.oracle.side.mem, &gl.oracle.gdt, t, s);
    let native_kept: Vec<u8> = gl.folds.kept.clone();
    let native_blocks = gl.engine.blocks;
    let u = run_unicorn(t, s, std::ptr::null_mut());
    let gl = g();
    let a = &mut gl.oracle;

    let mut d = String::new();
    if n.status != u.status {
        d.push_str(&format!(" status={}/{}", n.status, u.status));
        if n.status == "fault" || u.status == "fault" {
            field(&mut d, "fault", n.fault, u.fault);
        }
    } else if n.status != "ok" {
        d.push_str(&format!(" at={}", n.status.replace(' ', "_")));
        if n.eip != u.eip {
            field(&mut d, "eip", n.eip, u.eip);
        }
        if n.fault != u.fault {
            field(&mut d, "fault", n.fault, u.fault);
        }
        if n.fault_read != u.fault_read {
            field(&mut d, "read", n.fault_read as u32, u.fault_read as u32);
        }
    }
    if n.bad_return != u.bad_return {
        field(&mut d, "bad_return", n.bad_return as u32, u.bad_return as u32);
    }
    let timed_out = u.status == "timeout" || n.status == "timeout";
    if n.status == u.status && !timed_out {
        for k in 0..8 {
            if n.regs[k] != u.regs[k] {
                let mark = if t.gpr_mask[k] != !0 { "~" } else { "" };
                field(&mut d, &format!("{}{mark}", REG_NAMES[k]), n.regs[k], u.regs[k]);
            }
        }
        let x87 = t.opts & OPT_X87 != 0;
        if n.cw != u.cw {
            field(&mut d, if x87 { "fcw" } else { "fcw~" }, n.cw, u.cw);
        }
        let differ = n.sw ^ u.sw;
        if differ & t.sw_mask != 0 {
            field(&mut d, "fsw", n.sw, u.sw);
        } else if differ & 0x3800 != 0 {
            field(&mut d, if x87 { "top" } else { "top~" }, n.sw, u.sw);
        } else if differ != 0 {
            field(&mut d, "fsw~", n.sw, u.sw);
        }
        // What either says is there.
        let empties = |tag: u16| (0..8).map(|k| (tag >> (2 * k)) & 3 == 3).collect::<Vec<_>>();
        let (ne, ue) = (empties(n.tag), empties(u.tag));
        // A reset Unicorn calls all valid what the hardware starts empty, for
        // room to push.
        if ne != ue && (s.x87.is_some() || n.tag != 0xFFFF || u.tag != 0x5555) {
            field(&mut d, if x87 { "tag" } else { "tag~" }, n.tag, u.tag);
        }
        for k in 0..8 {
            if !ne[k] && !ue[k] && n.st[k] != u.st[k] {
                d.push_str(&format!(" {}{k}={:04x}:{:016x}/{:04x}:{:016x}", if x87 { "st" } else { "st~" }, n.st[k].1, n.st[k].0, u.st[k].1, u.st[k].0));
            }
        }
        if n.fp_stores != u.fp_stores {
            let mut x = n.fp_stores.clone();
            let mut y = u.fp_stores.clone();
            let key = |f: &crate::folds::FpStore| (f.addr, f.size);
            x.sort_by_key(key);
            y.sort_by_key(key);
            if x != y {
                d.push_str(&format!(" fp={}/{}", x.len(), y.len()));
            }
        }
        // All the memory either touched.
        let mut pages: Vec<u32> = Vec::new();
        for side in [&*gl.reference, &*a.side] {
            pages.extend_from_slice(&side.region_pages);
            pages.extend_from_slice(&side.demand_pages);
        }
        pages.push(MAGIC);
        pages.push(GDT);
        pages.sort_unstable();
        pages.dedup();
        let (mut x, mut y) = ([0u8; PAGE as usize], [0u8; PAGE as usize]);
        let mut words = 0;
        for &page in &pages {
            page_of(&gl.reference, &gl.fill, page, &mut x);
            page_of(&a.side, &gl.fill, page, &mut y);
            if x == y {
                continue;
            }
            for k in (0..PAGE as usize).step_by(4) {
                let (nv, uv) = (&x[k..k + 4], &y[k..k + 4]);
                if nv != uv {
                    let v = |b: &[u8]| u32::from_le_bytes(b.try_into().unwrap());
                    let w = page + k as u32;
                    // ~ for what the test does not compare: bits a K line
                    // masks, the dead frame's unkept bytes.
                    let mut kept = t.masks.iter().find(|m| m.0 == w).map_or(!0, |m| m.1);
                    if w >= t.dead_lo && w < t.dead_hi {
                        for b in 0..4 {
                            let byte = w + b;
                            if !t.dead_writers || (byte < t.dead_hi && native_kept.get((byte - t.dead_lo) as usize).is_some_and(|k| *k != 1)) {
                                kept &= !(0xFF << (8 * b));
                            }
                        }
                    }
                    let name = if (v(nv) ^ v(uv)) & kept == 0 { format!("[{w:x}]~") } else { format!("[{w:x}]") };
                    if words < 8 {
                        field(&mut d, &name, v(nv), v(uv));
                    }
                    words += 1;
                }
            }
        }
        if words != 0 {
            d.push_str(&format!(" words={words}"));
        }
        // Which dead bytes their last writers keep.
        if t.writers() {
            let uk = &a.folds.kept;
            let mut differ = 0usize;
            let mut first = true;
            for k in 0..uk.len().min(native_kept.len()) {
                if native_kept[k] != uk[k] {
                    if first {
                        d.push_str(&format!(" kept={:x}:{}/{}", t.dead_lo + k as u32, native_kept[k], uk[k]));
                        first = false;
                    }
                    differ += 1;
                }
            }
            if differ != 0 {
                d.push_str(&format!(" keptn={differ}"));
            }
        }
    }
    if !timed_out || n.status == u.status {
        // The blocks each ran, of the code.
        let ub: Vec<(u32, u32)> = a.blocks.iter().map(|(k, v)| (*k, *v)).collect();
        let mut sorted = ran.to_vec();
        sorted.sort_unstable();
        if sorted != ub {
            let only_n: Vec<_> = sorted.iter().filter(|b| !ub.contains(b)).take(4).collect();
            let only_u: Vec<_> = ub.iter().filter(|b| !sorted.contains(b)).take(4).collect();
            d.push_str(" blocks=");
            for b in only_n {
                d.push_str(&format!("{:x}:{:x},", b.0, b.1));
            }
            d.push('/');
            for b in only_u {
                d.push_str(&format!("{:x}:{:x},", b.0, b.1));
            }
        }
        // At the limit the native run counts a rep's blocks all at once.
        if a.nblocks != native_blocks && n.status == u.status && !timed_out {
            field(&mut d, "nblocks", native_blocks, a.nblocks);
        }
        for (v, var) in t.variants.iter().enumerate() {
            for r in &var.allow.when {
                let (x, y) = (ran_matches(r, &sorted), ran_matches(r, &ub));
                if x != y {
                    field(&mut d, &format!("ran{v}"), x as u32, y as u32);
                }
            }
        }
    }
    // That they stopped alike is no disagreement.
    if d.split_ascii_whitespace().all(|f| f.starts_with("at=")) {
        d.clear();
    }
    report(a, t, number, &d);
    u
}

/// x87 instructions without memory operands encode and behave the same in
/// 64-bit mode, so the host CPU can run them: frstor the state, run the
/// instruction, fnsave the result. The old driver used it where QEMU's x87
/// emulation is known to be inexact (partial remainders, transcendentals), and
/// took the result as its reference.
fn run_native_bytes(t: &Test, s: &State, f: &mut Final) {
    static mut JIT: *mut u8 = std::ptr::null_mut();
    unsafe {
        if JIT.is_null() {
            let p = libc::mmap(std::ptr::null_mut(), 4096, libc::PROT_READ | libc::PROT_WRITE | libc::PROT_EXEC, libc::MAP_PRIVATE | libc::MAP_ANONYMOUS, -1, 0);
            assert!(p != libc::MAP_FAILED);
            JIT = p.cast();
        }
        let code = JIT;
        let mut n = 0;
        let mut put = |bytes: &[u8]| {
            std::ptr::copy_nonoverlapping(bytes.as_ptr(), code.add(n), bytes.len());
            n += bytes.len();
        };
        put(&[0xDD, 0x27]); // frstor [rdi]
        put(&t.native);
        put(&[0xDD, 0x37]); // fnsave [rdi]
        put(&[0xC3]);
        #[repr(align(16))]
        struct Area([u8; 108]);
        let mut area = Area([0; 108]);
        let x = s.x87_or_empty();
        let top = ((x.sw >> 11) & 7) as usize;
        area.0[0..2].copy_from_slice(&(x.cw as u16).to_le_bytes());
        area.0[4..6].copy_from_slice(&(x.sw as u16).to_le_bytes());
        area.0[8..10].copy_from_slice(&(x.tag as u16).to_le_bytes());
        for k in 0..8 {
            let v = crate::compare::to_f80(x.regs[(top + k) & 7]);
            area.0[28 + 10 * k..36 + 10 * k].copy_from_slice(&v.0.to_le_bytes());
            area.0[36 + 10 * k..38 + 10 * k].copy_from_slice(&v.1.to_le_bytes());
        }
        let fp: extern "C" fn(*mut u8) = std::mem::transmute(code);
        fp(area.0.as_mut_ptr());
        let word = |at: usize| u16::from_le_bytes([area.0[at], area.0[at + 1]]);
        f.cw = word(0);
        f.sw = word(4);
        f.tag = word(8);
        let ntop = ((f.sw >> 11) & 7) as usize;
        for k in 0..8 {
            let mant = u64::from_le_bytes(area.0[28 + 10 * k..36 + 10 * k].try_into().unwrap());
            f.st[(ntop + k) & 7] = (mant, word(36 + 10 * k));
        }
    }
}

/// What the old driver's reference was, where the N line says: the U line, its
/// count, and whether the native reference agrees with the host CPU running
/// the N bytes alone.
pub fn after(t: &Test, s: &State, n: &Final, u: Final, number: usize, max_print: u32, wrong: &mut u32) -> Final {
    if t.opts & OPT_NATIVE == 0 || u.status != "ok" {
        return u;
    }
    let mut nat = Final { status: u.status.clone(), regs: u.regs, ..Default::default() };
    run_native_bytes(t, s, &mut nat);
    let gl = g();
    let a = &mut gl.oracle;
    let mut line = String::new();
    let (ntop, utop) = ((nat.sw >> 11) & 7, (u.sw >> 11) & 7);
    if ntop != utop {
        line.push_str(&format!(" top={ntop:x}/{utop:x}"));
    }
    if (nat.sw ^ u.sw) & t.sw_mask != 0 {
        line.push_str(&format!(" fsw={:x}/{:x}", nat.sw, u.sw));
    }
    if nat.cw != u.cw {
        line.push_str(&format!(" fcw={:x}/{:x}", nat.cw, u.cw));
    }
    for k in 0..8u32 {
        if (u.tag >> (2 * k)) & 3 == 3 || nat.st[k as usize] == u.st[k as usize] {
            continue;
        }
        if t.opts & crate::memory::OPT_NAN_ANY != 0 && crate::compare::is_nan(nat.st[k as usize]) && crate::compare::is_nan(u.st[k as usize]) {
            continue;
        }
        let (x, y) = (nat.st[k as usize], u.st[k as usize]);
        line.push_str(&format!(" st{}(p{k})={}/{}", k.wrapping_sub(utop as u32) & 7, crate::lifted::f80_str(x.0, x.1), crate::lifted::f80_str(y.0, y.1)));
    }
    if !line.is_empty() {
        *wrong += 1;
        if *wrong <= max_print {
            gl.sink.text(&format!("U {:x} {:x}{}", t.variants[0].id, number, line));
        }
    }
    // The old reference was the N bytes' result: the new one must be the same.
    let mut d = String::new();
    if n.status == "ok" {
        if n.cw != nat.cw {
            field(&mut d, "n-fcw", n.cw, nat.cw);
        }
        if (n.sw ^ nat.sw) & t.sw_mask != 0 {
            field(&mut d, "n-fsw", n.sw, nat.sw);
        }
        for k in 0..8 {
            if (nat.tag >> (2 * k)) & 3 != 3 && n.st[k] != nat.st[k] {
                d.push_str(&format!(" n-st{k}={:04x}:{:016x}/{:04x}:{:016x}", n.st[k].1, n.st[k].0, nat.st[k].1, nat.st[k].0));
            }
        }
    }
    report(a, t, number, &d);
    nat
}

/// A trace's verdict with Unicorn's run of the same fill, against the
/// native's.
pub fn check_traced(t: &Test, s: &State, f: &FillRun, b: &FillRun, d: &FillDiff, native: bool, masked: bool, native_blocks: &[u32], number: usize) {
    let gl = g();
    let mut tr = FillTrace::new(f, b, &gl.fill, gl.code_base);
    // `fill_regions` of the native's trace just made the state's memory.
    driver_pages(gl.oracle.side.mem, &gl.oracle.gdt, t, s);
    run_unicorn(t, s, &mut tr);
    let gl = g();
    let a = &mut gl.oracle;
    let verdict = if masked { traced_masked(&tr, t, d) } else { traced_copies(&tr, &gl.fill, f, b, d) };
    let mut line = String::new();
    if verdict != native {
        field(&mut line, if masked { "trace-masked" } else { "trace-copies" }, native as u32, verdict as u32);
    }
    if tr.blocks != native_blocks {
        field(&mut line, "trace-blocks", native_blocks.len(), tr.blocks.len());
    }
    report(a, t, number, &line);
}
