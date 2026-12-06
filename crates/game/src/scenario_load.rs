//! The scenario's load and what goes with it (`save::scenario_load`).

use civ3_base::{Fields, FixedString};

/// The rules' kind, their default kind, whether they loaded, and their
/// file, as the scenario's fields from 0x1c hold them.
#[derive(Fields, Clone, Copy, Default, PartialEq)]
pub struct RulesHeader {
	pub kind: u8,
	pub default_kind: u8,
	pub loaded: u8,
	pub file: FixedString<0x104>,
}

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn layout() {
		crate::engine::check_layout::<RulesHeader>(
			0x107,
			&[("kind", 0), ("default_kind", 1), ("loaded", 2), ("file", 3)],
		);
	}
}
