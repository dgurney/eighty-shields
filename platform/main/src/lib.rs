#![deny(unsafe_code)]
//! The game's process entry: the C runtime's main, which takes the build's
//! stamps, runs the launcher and the game (civ3-app) and ends the process
//! with a failed start's status through the platform's exit, so that the
//! platform's cleanup runs; the game's own end exits from within. On iOS
//! SDL's UIKit start runs it, on the main thread, whose stack is too small
//! for the game, so the game runs on a larger stack of its own.

#[cfg(not(target_os = "ios"))]
#[allow(unsafe_code)]
#[unsafe(no_mangle)]
extern "C" fn main(
	_argc: std::ffi::c_int,
	_argv: *const *const std::ffi::c_char,
) -> std::ffi::c_int {
	stamp::register();
	civ3_core::process::exit(u32::from(civ3_app::run(std::env::args_os())))
}

// The build's commit and inputs key, from the build's stamp library
// (platform/stamp), which the executable links beside this archive: they
// change with almost every commit, and only that library holds them, so
// that this archive stays the same across commits that change nothing else.
#[allow(unsafe_code)]
mod stamp {
	use std::ffi::{CStr, c_char};

	use civ3_core::version::{Stamp, set_stamp};

	unsafe extern "C" {
		fn civ3_build_commit() -> *const c_char;
		fn civ3_inputs_key() -> *const c_char;
	}

	fn text(stamp: *const c_char) -> &'static str {
		// SAFETY: the library's stamps are NUL-terminated strings of the
		// program's constant data.
		unsafe { CStr::from_ptr(stamp) }
			.to_str()
			.unwrap_or("unknown")
	}

	pub(crate) fn register() {
		// SAFETY: neither function takes arguments; each returns its stamp.
		let (commit, inputs_key) = unsafe { (civ3_build_commit(), civ3_inputs_key()) };
		set_stamp(Stamp {
			commit: text(commit),
			inputs_key: text(inputs_key),
		});
	}
}

#[cfg(target_os = "ios")]
#[allow(unsafe_code)]
mod ios {
	use std::ffi::{c_char, c_int, c_void};

	// Calls f(arg) with the stack pointer at top, returning to the caller's
	// stack. The frame pointer chain and the unwind information lead back
	// to the caller, for backtraces and debuggers.
	std::arch::global_asm!(
		".text",
		".p2align 2",
		".globl _civ3r_call_on_stack",
		"_civ3r_call_on_stack:",
		".cfi_startproc",
		"stp x29, x30, [sp, #-16]!",
		".cfi_def_cfa_offset 16",
		".cfi_offset w30, -8",
		".cfi_offset w29, -16",
		"mov x29, sp",
		".cfi_def_cfa w29, 16",
		"mov sp, x2",
		"blr x1",
		"mov sp, x29",
		".cfi_def_cfa wsp, 16",
		"ldp x29, x30, [sp], #16",
		".cfi_def_cfa_offset 0",
		".cfi_restore w30",
		".cfi_restore w29",
		"ret",
		".cfi_endproc",
	);

	unsafe extern "C" {
		fn civ3r_call_on_stack(arg: *mut c_void, f: extern "C" fn(*mut c_void), top: *mut u8);
	}

	// The game's run on the stack: the launcher's, which ends the process
	// itself unless its start failed, whose status it hands back.
	extern "C" fn run_game(status: *mut c_void) {
		let status = status.cast::<u8>();
		let result = civ3_app::run(std::env::args_os());
		// SAFETY: `status` is the caller's u8, which outlives this call.
		unsafe { status.write(result) };
	}

	unsafe extern "C" fn sdl_main(_argc: c_int, _argv: *mut *mut c_char) -> c_int {
		// iOS caps the main thread's stack at 1 MiB, and UIKit requires the
		// main thread: the game runs on a larger mapped stack with a guard
		// page below it.
		// SAFETY: sysconf, mmap and mprotect are called with valid
		// arguments; the mapping is the process's for its life.
		let page = unsafe { libc::sysconf(libc::_SC_PAGESIZE) } as usize;
		let size = 16usize << 20;
		let stack = unsafe {
			libc::mmap(
				std::ptr::null_mut(),
				size + page,
				libc::PROT_READ | libc::PROT_WRITE,
				libc::MAP_PRIVATE | libc::MAP_ANON,
				-1,
				0,
			)
		};
		if stack == libc::MAP_FAILED || unsafe { libc::mprotect(stack, page, libc::PROT_NONE) } != 0
		{
			eprintln!("cannot make a {size}-byte stack for the game");
			return 1;
		}
		let mut status = 0u8;
		// SAFETY: the stack's top is the end of the mapping, 16-byte
		// aligned as a page is; run_game returns on it, and the assembly
		// gives the caller's stack back.
		unsafe {
			let top = stack.cast::<u8>().add(page + size);
			civ3r_call_on_stack((&raw mut status).cast(), run_game, top);
		}
		civ3_core::process::exit(u32::from(status))
	}

	#[unsafe(no_mangle)]
	extern "C" fn main(argc: c_int, argv: *mut *mut c_char) -> c_int {
		super::stamp::register();
		// SAFETY: SDL starts UIKit and calls sdl_main with the arguments
		// given, which the C runtime keeps for the process.
		unsafe { sdl3_sys::main::SDL_RunApp(argc, argv, Some(sdl_main), std::ptr::null_mut()) }
	}
}
