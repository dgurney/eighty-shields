//! The C++ shim (cpp/lifted.cpp) that runs the code under test.

use std::os::raw::{c_char, c_int};
use std::sync::atomic::Ordering;

pub const STOP_TRAP: i32 = 1000;

#[repr(C)]
pub struct LiftedIn {
    pub regs: [u32; 8],
    pub st: [u64; 8],
    pub mem: *mut u8,
    pub fs_base: u32,
    pub rflags: u32,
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

unsafe extern "C" {
    pub safe static civ3_in_lifted: std::sync::atomic::AtomicI32;
    fn civ3_find_fn(addr: u32) -> *mut libc::c_void;
    fn civ3_set_redirects(pairs: *const u32, n: usize);
    pub fn civ3_lifted_abort(stop: c_int, trap: *const c_char) -> !;
    fn civ3_run_lifted(input: *const LiftedIn, out: *mut LiftedOut, fn_: *mut libc::c_void, seconds: i64);
    fn civ3_within(mode: u32, n: u32, l_mant: u64, l_se: u16, r_mant: u64, r_se: u16, x0: f64) -> bool;
    fn civ3_mem_within(n: u32, lv: u32, uv: u32) -> bool;
    fn civ3_f80_str(mant: u64, se: u16, buf: *mut c_char, size: usize) -> usize;
}

pub fn in_lifted() -> bool {
    civ3_in_lifted.load(Ordering::Relaxed) != 0
}

pub fn find_fn(addr: u32) -> *mut libc::c_void {
    unsafe { civ3_find_fn(addr) }
}

pub fn set_redirects(pairs: &[u32]) {
    unsafe { civ3_set_redirects(pairs.as_ptr(), pairs.len() / 2) }
}

pub fn run(input: &LiftedIn, fn_: *mut libc::c_void, seconds: i64) -> LiftedOut {
    let mut out = LiftedOut { regs: [0; 8], st: [0; 8], cw: 0, sw: 0, stop: 0, trap: [0; 256] };
    unsafe { civ3_run_lifted(input, &mut out, fn_, seconds) };
    out
}

/// A tolerance on an x87 value (`Tol`): the modes' numbers are the spec's.
pub fn within(mode: u32, n: u32, l: (u64, u16), r: (u64, u16), x0: f64) -> bool {
    unsafe { civ3_within(mode, n, l.0, l.1, r.0, r.1, x0) }
}

pub fn mem_within(n: u32, lv: u32, uv: u32) -> bool {
    unsafe { civ3_mem_within(n, lv, uv) }
}

pub fn f80_str(mant: u64, se: u16) -> String {
    let mut buf = [0u8; 96];
    let n = unsafe { civ3_f80_str(mant, se, buf.as_mut_ptr().cast(), buf.len()) };
    String::from_utf8_lossy(&buf[..n.min(buf.len() - 1)]).into_owned()
}
