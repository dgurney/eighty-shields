//! The spaceship screen (F10): ten ship parts plus a hot spot surface at
//! +0x574 (a part's index, or 0xfc to 0xfe for buttons).

use civ3_base::{F32, Fields};
use civ3_engine::drawing::DrawingFontRef;
use civ3_engine::flc::Sprite;
use civ3_engine::pcx::Surface;
use civ3_engine::regions::WindowId;
use civ3_engine::state::EngineState;

use crate::engine::form::Form;
use crate::windows::{ClassId, WindowClass, Windows};

/// `civ3::ui::Spaceship` (vtable spaceship_screen_vtable, 0x0066ee48; its
/// surface's spaceship_screen_part_vtable, 0x0066ee34), 0xe58 bytes: its
/// hot spots' surface, its fonts, its art, and each part's fade, colour,
/// building, city, queue slot and progress.
///
/// Its surface and sprites, which only its own code draws and reads, are
/// values.
#[derive(Fields, Clone, Debug)]
#[save(none)]
pub struct Spaceship {
	#[hash(skip)]
	pub form: Form,
	/// 0x574, 8 bits a pixel: a part's index, or 0xfc to 0xfe for its
	/// buttons, 0xff for none
	#[hash(skip)]
	pub hot_spots: Surface,
	/// 0x82c
	#[hash(skip)]
	pub font: Option<DrawingFontRef>,
	/// 0x830
	#[hash(skip)]
	pub underlined_font: Option<DrawingFontRef>,
	/// 0x834
	#[hash(skip)]
	pub background: Sprite,
	/// 0x860, the art's 17 parts
	#[hash(skip)]
	pub parts: [Sprite; 17],
	/// 0xb4c
	#[hash(skip)]
	pub bar: Sprite,
	/// 0xb78
	#[hash(skip)]
	pub launch_sprites: [Sprite; 3],
	/// 0xbfc
	#[hash(skip)]
	pub launched_sprites: [Sprite; 3],
	/// 0xc80
	#[hash(skip)]
	pub info_sprites: [Sprite; 3],
	/// 0xd04, the time in units of 32 milliseconds
	pub tick: u32,
	/// 0xd08, each part's fade's start
	pub started: [u32; 10],
	/// 0xd30, each part's fade: 1 in, -1 out, 0 none
	pub state: [i32; 10],
	/// 0xd58
	pub alpha: [F32; 10],
	/// 0xd80
	pub color: [u32; 10],
	/// 0xda8, the key that closed it, for the main screen
	pub kept_key: u32,
	/// 0xdac, the hot spot under the mouse, -1 for none
	pub hover: i32,
	/// 0xdb0, the parts built, a bit each
	pub built: u32,
	/// 0xdb4, the building that builds each part, -1 for none
	pub building: [i32; 10],
	/// 0xddc, the city that builds each part, -1 for none
	pub city: [i32; 10],
	/// 0xe04, its place in that city's queue (0 its order), -1 for none
	pub slot: [i32; 10],
	/// 0xe2c
	pub progress: [F32; 10],
	/// 0xe54
	pub loaded: u8,
	/// 0xe55
	pub closing: u8,
	/// 0xe56
	pub animating: u8,
	/// 0xe57
	pub locked: u8,
}

impl Spaceship {
	pub const size: u32 = 0xe58;
}

impl WindowClass for Spaceship {
	const CLASS: ClassId = ClassId::Spaceship;
	fn zeroed(windows: &mut Windows, es: &mut EngineState) -> Self {
		Self {
			form: Form::zeroed(windows, es),
			hot_spots: Surface::default(),
			font: None,
			underlined_font: None,
			background: Sprite::default(),
			parts: std::array::from_fn(|_| Sprite::default()),
			bar: Sprite::default(),
			launch_sprites: std::array::from_fn(|_| Sprite::default()),
			launched_sprites: std::array::from_fn(|_| Sprite::default()),
			info_sprites: std::array::from_fn(|_| Sprite::default()),
			tick: 0,
			started: [0; 10],
			state: [0; 10],
			alpha: [F32::new(0.0); 10],
			color: [0; 10],
			kept_key: 0,
			hover: 0,
			built: 0,
			building: [0; 10],
			city: [0; 10],
			slot: [0; 10],
			progress: [F32::new(0.0); 10],
			loaded: 0,
			closing: 0,
			animating: 0,
			locked: 0,
		}
	}
	fn embedded(&self, out: &mut Vec<WindowId>) {
		self.form.embedded(out);
	}
	fn dropped(&self, es: &mut EngineState) {
		self.form.dropped(es);
	}
}

#[cfg(test)]
mod tests {
	use super::*;
	use civ3_base::layout::OriginalLayout;

	#[test]
	fn layouts() {
		assert_eq!(Spaceship::LAYOUT.size, Spaceship::size);
		for (path, at) in [
			("hot_spots", 0x574),
			("font", 0x82c),
			("underlined_font", 0x830),
			("background", 0x834),
			("parts", 0x860),
			("bar", 0xb4c),
			("launch_sprites", 0xb78),
			("launched_sprites", 0xbfc),
			("info_sprites", 0xc80),
			("tick", 0xd04),
			("started", 0xd08),
			("state", 0xd30),
			("alpha", 0xd58),
			("color", 0xd80),
			("kept_key", 0xda8),
			("hover", 0xdac),
			("built", 0xdb0),
			("building", 0xdb4),
			("city", 0xddc),
			("slot", 0xe04),
			("progress", 0xe2c),
			("loaded", 0xe54),
			("closing", 0xe55),
			("animating", 0xe56),
			("locked", 0xe57),
		] {
			assert_eq!(
				civ3_base::layout::offset_of(&Spaceship::LAYOUT, path),
				at,
				"{path}"
			);
		}
	}
}
