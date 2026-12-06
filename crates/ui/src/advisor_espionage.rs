//! The espionage screen, which finds the control under the pointer by a
//! pixel of a surface of its own, drawn with each control's index for its
//! colour.

use civ3_base::Fields;
use civ3_engine::flc::Sprite;
use civ3_engine::pcx::Surface;
use civ3_engine::regions::WindowId;
use civ3_engine::state::EngineState;

use crate::controls::Button;
use crate::engine::form::Form;
use crate::scroll_bar::ScrollBar;
use crate::windows::{ClassId, Embedded, Held, WindowClass, Windows};

/// `civ3::ui::EspionageState` (vtable espionage_screen_vtable, 0x0066c5e0;
/// its surface's espionage_screen_part_vtable, 0x0066c5cc), 0x40a4 bytes.
#[derive(Fields, Clone, Debug)]
#[save(none)]
pub struct EspionageState {
	#[hash(skip)]
	pub form: Form,
	/// 0x0574
	#[hash(skip)]
	pub background: Held<Sprite>,
	/// 0x05a0
	#[hash(skip)]
	pub ok_button: Embedded<Button>,
	/// 0x0c74
	#[hash(skip)]
	pub close_button: Embedded<Button>,
	/// 0x1348
	#[hash(skip)]
	pub row_sprites: [Held<Sprite>; 3],
	/// 0x13cc
	#[hash(skip)]
	pub city_sprites: [Held<Sprite>; 4],
	/// 0x147c, off, hovered, on and plain
	#[hash(skip)]
	pub button_sprites: [Held<Sprite>; 4],
	/// 0x152c, the embassy's and the spy's
	#[hash(skip)]
	pub intelligence_icons: [Held<Sprite>; 2],
	/// 0x1584
	pub first_shown: [i32; 2],
	/// 0x158c
	#[hash(skip)]
	pub bars: [Embedded<ScrollBar>; 2],
	/// 0x3d0c
	pub civ_count: i32,
	/// 0x3d10
	pub civs: [i32; 32],
	/// 0x3d90
	pub row_cities: [i32; 13],
	/// 0x3dc4
	pub city_count: i32,
	/// 0x3dc8, its controls by their indexes as pixels
	#[hash(skip)]
	pub hit_surface: Held<Surface>,
	/// 0x4080
	pub hover: i32,
	/// 0x4084
	pub selected: i32,
	/// 0x4088
	pub target: i32,
	/// 0x408c
	pub mission: i32,
	/// 0x4090
	pub level: i32,
	/// 0x4094
	pub agent: i32,
	/// 0x4098
	pub cursor_set: u8,
	/// 0x4099
	pub restart: u8,
	pub before_chosen: [u8; 2],
	/// 0x409c
	pub chosen: i32,
	/// 0x40a0 (mp_espionage_pending)
	pub open: u8,
}

impl EspionageState {
	pub const size: u32 = 0x40a4;

	pub fn plain_button(&self) -> Held<Sprite> {
		self.button_sprites[3]
	}
	pub fn embassy_icon(&self) -> Held<Sprite> {
		self.intelligence_icons[0]
	}
	pub fn spy_icon(&self) -> Held<Sprite> {
		self.intelligence_icons[1]
	}

	/// Its sprites held by value, in their order in it.
	pub fn sprites(&self) -> impl Iterator<Item = Held<Sprite>> + '_ {
		std::iter::once(self.background)
			.chain(self.row_sprites)
			.chain(self.city_sprites)
			.chain(self.button_sprites)
			.chain(self.intelligence_icons)
	}
}

impl WindowClass for EspionageState {
	const CLASS: ClassId = ClassId::EspionageState;
	fn zeroed(windows: &mut Windows, es: &mut EngineState) -> Self {
		let ok_button = windows.make::<Button>(es);
		let close_button = windows.make::<Button>(es);
		let bars = std::array::from_fn(|_| windows.make::<ScrollBar>(es));
		let mut sprite = || Held(es.sprites.insert(Sprite::default()));
		let background = sprite();
		let row_sprites = std::array::from_fn(|_| sprite());
		let city_sprites = std::array::from_fn(|_| sprite());
		let button_sprites = std::array::from_fn(|_| sprite());
		let intelligence_icons = std::array::from_fn(|_| sprite());
		Self {
			form: Form::zeroed(windows, es),
			background,
			ok_button,
			close_button,
			row_sprites,
			city_sprites,
			button_sprites,
			intelligence_icons,
			first_shown: [0; 2],
			bars,
			civ_count: 0,
			civs: [0; 32],
			row_cities: [0; 13],
			city_count: 0,
			hit_surface: Held(es.surfaces.insert(Surface::default())),
			hover: 0,
			selected: 0,
			target: 0,
			mission: 0,
			level: 0,
			agent: 0,
			cursor_set: 0,
			restart: 0,
			before_chosen: [0; 2],
			chosen: 0,
			open: 0,
		}
	}
	fn embedded(&self, out: &mut Vec<WindowId>) {
		self.form.embedded(out);
		out.push(self.ok_button.id);
		out.push(self.close_button.id);
		out.extend(self.bars.iter().map(|bar| bar.id));
	}
	fn dropped(&self, es: &mut EngineState) {
		self.form.dropped(es);
		for sprite in self.sprites() {
			es.sprites.remove(sprite.0);
		}
		es.surfaces.remove(self.hit_surface.0);
	}
}

#[cfg(test)]
mod tests {
	use super::*;
	use civ3_base::layout::OriginalLayout;

	#[test]
	fn layouts() {
		assert_eq!(EspionageState::LAYOUT.size, EspionageState::size);
		for (path, at) in [
			("background", 0x574),
			("ok_button", 0x5a0),
			("close_button", 0xc74),
			("row_sprites", 0x1348),
			("city_sprites", 0x13cc),
			("button_sprites", 0x147c),
			("intelligence_icons", 0x152c),
			("first_shown", 0x1584),
			("bars", 0x158c),
			("civ_count", 0x3d0c),
			("civs", 0x3d10),
			("row_cities", 0x3d90),
			("city_count", 0x3dc4),
			("hit_surface", 0x3dc8),
			("hover", 0x4080),
			("selected", 0x4084),
			("target", 0x4088),
			("mission", 0x408c),
			("level", 0x4090),
			("agent", 0x4094),
			("cursor_set", 0x4098),
			("restart", 0x4099),
			("chosen", 0x409c),
			("open", 0x40a0),
		] {
			assert_eq!(
				civ3_base::layout::offset_of(&EspionageState::LAYOUT, path),
				at,
				"{path}"
			);
		}
	}
}
