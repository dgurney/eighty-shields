//! jgl.dll's own C runtime's heap and exit. jgl's debug runtime reports
//! oversized requests and returns zero-filled blocks. The heap has no
//! counterpart in Rust, where jgl's objects are arena values and their
//! buffers vectors; the allocators survive as the original's results the
//! game sees.

use civ3_base::crt::format::{Arg, sprintf};
use civ3_base::diagnostics::{DiagnosticSite, trap_at};
use civ3_window::dialog::{self, Buttons, Icon, Response};

// _heap_alloc_dbg (0x1004e2c6): reject sizes (or size + header/guards) above
// `most`, unless the sum wraps around 0.
const overhead: u32 = 0x24;
const most: u32 = 0xffff_ffe0;

const longest_name: usize = 0x40;

// _CrtDbgReport / CrtMessageWindow (0x1004e2e8, 0x10051790): show the debug
// CRT error dialog; Abort terminates with 3, Retry traps, Ignore returns
// null.
fn invalid_size(size: u32) -> Option<Vec<u8>> {
	// GetModuleFileNameA's: the exe's path in the game's install.
	let mut program = civ3_io::vfs::INSTALL.to_vec();
	program.extend_from_slice(b"\\Conquests\\Civ3Conquests.exe");
	if program.len() > longest_name {
		let mut shortened = b"...".to_vec();
		shortened.extend_from_slice(&program[program.len() - longest_name + 3..]);
		program = shortened;
	}
	let message = sprintf(b"Invalid allocation size: %u bytes.\n", &[Arg::Int(size)]);
	let mut text = b"Debug Error!\n\nProgram: ".to_vec();
	text.extend_from_slice(&program);
	text.extend_from_slice(b"\n\n");
	text.extend_from_slice(&message);
	text.extend_from_slice(b"\n\n(Press Retry to debug the application)");
	let caption = b"Microsoft Visual C++ Debug Library";
	// Abort, Retry and Ignore, with the error icon (the original's is also
	// task-modal and brought to the foreground).
	let answer = dialog::message(&text, caption, Buttons::AbortRetryIgnore, Icon::Error);
	if answer == Response::Abort {
		civ3_core::lifetime::terminate(3);
	}
	if answer == Response::Retry {
		trap_at(
			DiagnosticSite::jgl_debug_heap_retry,
			"int3 of jgl.dll's debug heap's report of an allocation's size",
		);
	}
	None
}

// _nh_malloc_dbg (0x1004e120): no new-handler is ever installed. A block
// the host has no memory for is none.
fn allocate(size: u32) -> Option<Vec<u8>> {
	let whole = size + overhead;
	if size > most || whole > most {
		return invalid_size(size);
	}
	if whole < overhead {
		trap_at(
			DiagnosticSite::jgl_debug_heap_wrapped_fill,
			"jgl.dll's debug heap fills a block past the end of guest memory",
		);
	}
	let mut block = Vec::new();
	block.try_reserve_exact(size as usize).ok()?;
	block.resize(size as usize, 0);
	Some(block)
}

/// jgl's malloc: a zero-filled block of `size` bytes, or none.
pub fn malloc(size: u32) -> Option<Vec<u8>> {
	allocate(size)
}

/// jgl's operator new: a zero-filled block of `size` bytes, or none.
pub fn operator_new(size: u32) -> Option<Vec<u8>> {
	allocate(size)
}

/// jgl's free: _free_dbg returns 0 (used by sprite slot 0x08).
pub fn free<T>(block: Option<T>) -> u32 {
	drop(block);
	0
}

/// jgl's operator delete.
pub fn operator_delete<T>(block: Option<T>) -> u32 {
	drop(block);
	0
}

/// jgl's exit, doexit (0x1004df60): terminate immediately without running
/// the exe's static destructors.
pub fn exit(status: u32) -> ! {
	civ3_core::lifetime::terminate(status)
}

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn blocks_are_zero_filled() {
		assert_eq!(malloc(5), Some(vec![0; 5]));
		assert_eq!(operator_new(0), Some(Vec::new()));
	}
}
