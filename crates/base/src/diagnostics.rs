//! Where the game ends with a report: the original instruction sites that
//! the diagnostics name, an exception nothing catches, and the traps for
//! unimplemented vtable slots.

use civ3_core::log::fatal;

/// Original instruction sites reported by the diagnostics. The exception
/// sites identify the calls of _CxxThrowException, not the entries of the
/// functions that make the exception objects.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
#[repr(u32)]
#[allow(non_camel_case_types)]
pub enum DiagnosticSite {
	vector_subscript_throw = 0x0057_6da0,
	lava_subscript_throw = 0x004f_73b0,
	unit_row_subscript_throw = 0x0057_72a0,
	string_length_throw = 0x0049_9803,
	flavor_version_throw = 0x0052_cd79,
	flavors_version_throw = 0x0052_d31d,
	network_remark = 0x0049_9900,
	jgl_debug_heap_retry = 0x1004_e2f5,
	jgl_debug_heap_wrapped_fill = 0x1004_e4be,
}

impl DiagnosticSite {
	pub const fn address(self) -> u32 {
		self as u32
	}
}

/// The original executable catches no exception it throws: a throw ends
/// the game with the exception's type and what it says.
pub fn uncaught_throw_at(site: DiagnosticSite, kind: &str, what: &[u8]) -> ! {
	let what = crate::text::until_nul(what);
	fatal(format_args!(
		"Uncaught C++ exception at {:08x}: {kind} ({})",
		site.address(),
		what.escape_ascii()
	))
}

/// Where the original faults at a reported site.
pub fn trap_at(site: DiagnosticSite, reason: &str) -> ! {
	crate::x86::trap_at_address(site.address(), reason)
}

/// A pure virtual call: `table`'s slot at byte `slot`, whose original
/// target is `target`.
pub fn vtable_purecall_trap(table: &str, slot: u32, target: &str) -> ! {
	fatal(format_args!(
		"pure virtual call: {table} slot {slot:#x} ({target})"
	))
}

/// A call of a vtable slot whose function is unimplemented.
pub fn vtable_dropped_trap(table: &str, slot: u32, target: &str) -> ! {
	fatal(format_args!(
		"dropped virtual slot called: {table} slot {slot:#x} ({target})"
	))
}

/// A slot whose function takes more words than the slot's callers pass,
/// which would read past them.
pub fn vtable_short_call_trap(target: &str, passed: u32, needed: u32) -> ! {
	fatal(format_args!(
		"{target} called with {passed} words, needs {needed}"
	))
}

#[cfg(test)]
mod tests {
	use super::*;
	use crate::testing::fatal_test;

	fatal_test!(
		throws_end_the_game,
		"fatal: Uncaught C++ exception at 0052cd79: class std::runtime_error (bad version)",
		{
			uncaught_throw_at(
				DiagnosticSite::flavor_version_throw,
				"class std::runtime_error",
				b"bad version\0x",
			);
		}
	);

	fatal_test!(
		purecall_names_its_slot,
		"pure virtual call: dataio_vtable slot 0x10 (_purecall)",
		{
			vtable_purecall_trap("dataio_vtable", 0x10, "_purecall");
		}
	);

	fatal_test!(sites_trap_at_their_address, "lava at 0x4f73b0", {
		trap_at(DiagnosticSite::lava_subscript_throw, "lava");
	});
}
