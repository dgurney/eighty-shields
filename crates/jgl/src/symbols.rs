//! The original addresses of jgl.dll's globals, literals and vtables, which
//! `civ3_base::symbols::jgl` holds.

pub use civ3_base::symbols::jgl::*;

#[cfg(test)]
mod tests {
	#[test]
	fn addresses() {
		assert_eq!(super::graphsy, 0x1007_0d30);
		assert_eq!(super::sprite_scale_unit, 0x1006_c104);
		assert_eq!(super::system_colours_last, 0x1006_8910);
	}
}
