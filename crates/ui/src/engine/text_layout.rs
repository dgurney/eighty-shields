//! Where flowing text has got to on its line.

use civ3_base::Fields;

/// Where flowing text has got to on its line (the interface's `text_flow`).
#[derive(Fields, Clone, Copy, Debug, Default)]
#[save(none)]
pub struct TextFlow {
	pub x: i32,
	/// 0x04
	pub y: i32,
	/// 0x08
	pub width: i32,
	pub used: i32,
}

#[cfg(test)]
mod tests {
	use super::*;
	use civ3_base::original_offset;

	#[test]
	fn layout() {
		assert_eq!(original_offset!(TextFlow, "y"), 4);
		assert_eq!(original_offset!(TextFlow, "width"), 8);
	}
}
