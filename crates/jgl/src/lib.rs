//! jgl.dll rewritten: graphics, windows, fonts, sprites, surfaces and palettes.
#![forbid(unsafe_code)]
// Slots take the original's arguments.
#![allow(clippy::module_inception, clippy::too_many_arguments)]

pub mod blit;
pub mod font;
pub mod graphsy;
pub mod graphsy_pump;
pub mod graphsy_window;
pub mod jgl_classes;
pub mod keyed;
pub mod object;
pub mod palette;
pub mod rect;
pub mod sprite;
pub mod sprite_blit_effects;
pub mod sprite_blit_more;
pub mod sprite_draw;
pub mod start;
pub mod state;
pub mod surface;
pub mod surface_draw;
pub mod symbols;

#[cfg(test)]
mod tests {
	use super::{graphsy::JglSystem, object::ObjectList, sprite::JglSprite, surface::JglBuffer};
	use civ3_base::{layout::OriginalLayout, original_offset};

	#[test]
	fn original_object_layouts() {
		assert_eq!(ObjectList::LAYOUT.size, 0x1c);
		assert_eq!(original_offset!(JglSystem, "instance"), 0x140);
		assert_eq!(original_offset!(JglSprite, "holder"), 0xc);
		assert_eq!(JglSprite::LAYOUT.size, 0x50);
		assert_eq!(original_offset!(JglBuffer, "lock"), 0xc);
		assert_eq!(original_offset!(JglBuffer, "colours_serial"), 0x78);
		assert_eq!(JglBuffer::LAYOUT.size, 0x4d4);
	}
}
