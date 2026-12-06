//! The runtime's error exits that the game can reach.

use civ3_core::log::{Level, log};

/// The runtime's fatal error: its number and text logged, and the process
/// ended with status 255.
pub fn runtime_error(number: u32, text: &[u8]) -> ! {
	log(
		Level::Error,
		format_args!(
			"C runtime error {number}: {}",
			crate::text::until_nul(text).escape_ascii()
		),
	);
	std::process::exit(255)
}

/// _purecall (0x0064a3e7): R6025.
pub fn pure_virtual_call_error() -> ! {
	const PURE_VIRTUAL_CALL: u32 = 25;
	runtime_error(PURE_VIRTUAL_CALL, b"R6025, pure virtual function call")
}

#[cfg(test)]
mod tests {
	use crate::testing::{child_stderr, is_child};

	#[test]
	fn purecall_exits_with_255() {
		let path = "crt::helpers::tests::purecall_exits_with_255";
		if is_child(path) {
			super::pure_virtual_call_error();
		}
		let stderr = child_stderr(path);
		assert!(
			stderr.contains("C runtime error 25: R6025, pure virtual function call"),
			"{stderr}"
		);
	}
}
