//! The advisors' form (the global advisors), the window that holds the six
//! advisors' screens and the tabs that choose among them.

use civ3_base::{Fields, FixedString};
use civ3_engine::drawing::DrawingFontRef;
use civ3_engine::flc::Sprite;
use civ3_engine::regions::WindowId;
use civ3_engine::state::EngineState;

use crate::controls::Button;
use crate::engine::form::Form;
use crate::map_view::MapView;
use crate::windows::{ClassId, Embedded, Held, WindowClass, Windows};

/// `civ3::AdvisorsForm` (vtable advisors_vtable, 0x006688b8; its surface's
/// advisors_part_vtable, 0x006688a0), 0x4cfc bytes.
#[derive(Fields, Clone, Debug)]
#[save(none)]
pub struct AdvisorsForm {
	#[hash(skip)]
	pub form: Form,
	/// 0x0574, by index, six and two empty places
	#[hash(skip)]
	pub screens: [Option<WindowId>; 8],
	/// 0x0594, the tabs' names, and the word after them
	pub tab_names: [FixedString<0x104>; 7],
	/// 0x0cb0, the advisors' moods (#ADVISOR_MOODS), which a script line's
	/// condition may name
	pub mood_names: [FixedString<0x104>; 4],
	/// 0x10c0, the hovered tab's tooltip
	pub tip: FixedString<0x104>,
	/// 0x11c4, the ten backgrounds' last-loaded paths
	pub loaded_backgrounds: [FixedString<0x104>; 10],
	/// 0x1bec, the six advisors' pictures' last-loaded paths
	pub loaded_pictures: [FixedString<0x104>; 6],
	/// 0x2204, the tabs' last-loaded path
	pub loaded_tabs: FixedString<0x104>,
	/// 0x2308, the close button's last-loaded path
	pub loaded_close: FixedString<0x104>,
	/// 0x240c, the labels' last-loaded path
	pub loaded_labels: FixedString<0x104>,
	/// 0x2510, the screen shown
	pub current: i32,
	/// 0x2514, the tab under the mouse, or -1
	pub hovered: i32,
	/// 0x2518, of the advisor's picture [guess] (advice_value)
	pub mood: i32,
	/// 0x251c, a key to send on after it closes
	pub key_after: i32,
	/// 0x2520, of size 10, from its start-up
	#[hash(skip)]
	pub plain_font: Option<DrawingFontRef>,
	/// 0x2524
	#[hash(skip)]
	pub bold_font: Option<DrawingFontRef>,
	// Its place on the screen, 1024 by 768 in the screen's middle, which its
	// screens take as theirs.
	/// 0x2528
	pub area_left: i32,
	/// 0x252c
	pub area_top: i32,
	/// 0x2530
	pub area_right: i32,
	/// 0x2534
	pub area_bottom: i32,
	/// 0x2538, the last the word box's
	#[hash(skip)]
	pub background_sprites: [Held<Sprite>; 10],
	/// 0x26f0, plain, hovered and selected
	#[hash(skip)]
	pub tab_sprites: [[Held<Sprite>; 3]; 6],
	/// 0x2a08
	#[hash(skip)]
	pub close_pictures: [Held<Sprite>; 3],
	/// 0x2a8c
	#[hash(skip)]
	pub dismiss_button: Embedded<Button>,
	/// 0x3160, by advisor, era and mood (advisor_sprites)
	#[hash(skip)]
	pub advisor_pictures: [Held<Sprite>; 96],
	/// 0x41e0, the advisors' map (globals::advisor_map_view)
	#[hash(skip)]
	pub advisor_map: MapView,
}

impl AdvisorsForm {
	pub const size: u32 = 0x4cfc;
	/// The tabs' count, and the place of the tabs' names' word after them.
	pub const tab_count: usize = 6;
}

impl WindowClass for AdvisorsForm {
	const CLASS: ClassId = ClassId::AdvisorsForm;
	fn zeroed(windows: &mut Windows, es: &mut EngineState) -> Self {
		let dismiss_button = windows.make::<Button>(es);
		let mut sprite = || Held(es.sprites.insert(Sprite::default()));
		let background_sprites = std::array::from_fn(|_| sprite());
		let tab_sprites = std::array::from_fn(|_| std::array::from_fn(|_| sprite()));
		let close_pictures = std::array::from_fn(|_| sprite());
		let advisor_pictures = std::array::from_fn(|_| sprite());
		Self {
			form: Form::zeroed(windows, es),
			screens: [None; 8],
			tab_names: [FixedString::new(); 7],
			mood_names: [FixedString::new(); 4],
			tip: FixedString::new(),
			loaded_backgrounds: [FixedString::new(); 10],
			loaded_pictures: [FixedString::new(); 6],
			loaded_tabs: FixedString::new(),
			loaded_close: FixedString::new(),
			loaded_labels: FixedString::new(),
			current: 0,
			hovered: 0,
			mood: 0,
			key_after: 0,
			plain_font: None,
			bold_font: None,
			area_left: 0,
			area_top: 0,
			area_right: 0,
			area_bottom: 0,
			background_sprites,
			tab_sprites,
			close_pictures,
			dismiss_button,
			advisor_pictures,
			advisor_map: MapView::zeroed(es),
		}
	}
	fn embedded(&self, out: &mut Vec<WindowId>) {
		self.form.embedded(out);
		out.push(self.dismiss_button.id);
	}
	fn dropped(&self, es: &mut EngineState) {
		self.form.dropped(es);
		let sprites = self
			.background_sprites
			.iter()
			.chain(self.tab_sprites.iter().flatten());
		for sprite in sprites
			.chain(&self.close_pictures)
			.chain(&self.advisor_pictures)
		{
			es.sprites.remove(sprite.0);
		}
		self.advisor_map.dropped(es);
	}
}

#[cfg(test)]
mod tests {
	use super::*;
	use civ3_base::layout::OriginalLayout;

	#[test]
	fn layout() {
		assert_eq!(AdvisorsForm::LAYOUT.size, AdvisorsForm::size);
		for (path, at) in [
			("screens", 0x574),
			("tab_names", 0x594),
			("mood_names", 0xcb0),
			("tip", 0x10c0),
			("loaded_backgrounds", 0x11c4),
			("loaded_pictures", 0x1bec),
			("loaded_tabs", 0x2204),
			("loaded_close", 0x2308),
			("loaded_labels", 0x240c),
			("current", 0x2510),
			("hovered", 0x2514),
			("mood", 0x2518),
			("key_after", 0x251c),
			("plain_font", 0x2520),
			("bold_font", 0x2524),
			("area_left", 0x2528),
			("area_top", 0x252c),
			("area_right", 0x2530),
			("area_bottom", 0x2534),
			("background_sprites", 0x2538),
			("tab_sprites", 0x26f0),
			("close_pictures", 0x2a08),
			("dismiss_button", 0x2a8c),
			("advisor_pictures", 0x3160),
			("advisor_map", 0x41e0),
		] {
			assert_eq!(
				civ3_base::layout::offset_of(&AdvisorsForm::LAYOUT, path),
				at,
				"{path}"
			);
		}
	}
}
