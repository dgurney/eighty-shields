//! The C++ shim (cpp/lifted.cpp) that runs the code under test.

use std::os::raw::{c_char, c_int};
use std::sync::atomic::{AtomicI32, Ordering};

pub const STOP_TRAP: i32 = 1000;

#[repr(C)]
pub struct LiftedIn {
    pub regs: [u32; 8],
    pub st: [u64; 8],
    pub mem: *mut u8,
    pub fs_base: u32,
    pub rflags: u32,
    /// The bottom of the stack's regions, below which the hand-written side's call
    /// guard writes nothing.
    pub stack_floor: u32,
    /// The state's regions but the code's, as (base, size) pairs, and the bits of
    /// the pages of them that this side has touched (memory::Side's region bits):
    /// what the tester's frame_wait compares of a round without touching more
    /// (tools/tester/platform/frame_wait.cpp).
    pub regions: *const u32,
    pub region_count: u32,
    pub touched: *const u64,
    pub cw: u16,
    pub sw: u16,
    pub tag: u16,
    pub x87: u8,
}

#[repr(C)]
pub struct LiftedOut {
    pub regs: [u32; 8],
    pub st: [u64; 8],
    pub cw: u16,
    pub sw: u16,
    pub stop: i32,
    pub trap: [u8; 256],
}

/// What the C++ side exports. A table, so that the code under test can be a
/// shared object the tester opens, with cargo's build knowing nothing of it.
#[repr(C)]
pub struct Api {
    in_lifted: *const AtomicI32,
    find_fn: unsafe extern "C" fn(addr: u32) -> *mut libc::c_void,
    set_redirects: unsafe extern "C" fn(pairs: *const u32, n: usize),
    lifted_abort: unsafe extern "C" fn(stop: c_int, trap: *const c_char) -> !,
    run_lifted: unsafe extern "C" fn(input: *const LiftedIn, out: *mut LiftedOut, fn_: *mut libc::c_void, micros: i64),
    within: unsafe extern "C" fn(mode: u32, n: u32, l_mant: u64, l_se: u16, r_mant: u64, r_se: u16, x0: f64) -> bool,
    mem_within: unsafe extern "C" fn(n: u32, lv: u32, rv: u32) -> bool,
    f80_str: unsafe extern "C" fn(mant: u64, se: u16, buf: *mut c_char, size: usize) -> usize,
}

static mut API: *const Api = std::ptr::null();

/// # Safety
/// `api` is the C++ side's table, which stays for the rest of the process.
pub unsafe fn set_api(api: *const Api) {
    unsafe { API = api };
}

#[inline]
fn api() -> &'static Api {
    unsafe { &*API }
}

pub fn in_lifted() -> bool {
    unsafe { (*api().in_lifted).load(Ordering::Relaxed) != 0 }
}

pub fn find_fn(addr: u32) -> *mut libc::c_void {
    unsafe { (api().find_fn)(addr) }
}

pub fn set_redirects(pairs: &[u32]) {
    unsafe { (api().set_redirects)(pairs.as_ptr(), pairs.len() / 2) }
}

/// # Safety
/// In a signal handler, while lifted code runs.
pub unsafe fn civ3_lifted_abort(stop: c_int, trap: *const c_char) -> ! {
    unsafe { (api().lifted_abort)(stop, trap) }
}

pub fn run(input: &LiftedIn, fn_: *mut libc::c_void, micros: i64) -> LiftedOut {
    let mut out = LiftedOut { regs: [0; 8], st: [0; 8], cw: 0, sw: 0, stop: 0, trap: [0; 256] };
    unsafe { (api().run_lifted)(input, &mut out, fn_, micros) };
    out
}

/// A tolerance on an x87 value (`Tol`): the modes' numbers are the spec's.
pub fn within(mode: u32, n: u32, l: (u64, u16), r: (u64, u16), x0: f64) -> bool {
    unsafe { (api().within)(mode, n, l.0, l.1, r.0, r.1, x0) }
}

pub fn mem_within(n: u32, lv: u32, rv: u32) -> bool {
    unsafe { (api().mem_within)(n, lv, rv) }
}

pub fn f80_str(mant: u64, se: u16) -> String {
    let mut buf = [0u8; 96];
    let n = unsafe { (api().f80_str)(mant, se, buf.as_mut_ptr().cast(), buf.len()) };
    String::from_utf8_lossy(&buf[..n.min(buf.len() - 1)]).into_owned()
}
