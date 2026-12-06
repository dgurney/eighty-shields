//! The victory status screen (F8, the global victory_status): its first
//! page, the victory conditions the game allows and how far the screen's
//! player and its leading rival have come towards each
//! (`screens::victory_status_draw`), and its other four, the histograph of
//! each civilization's power, score, culture or victory points over the
//! history's turns (`screens::histograph`); its slots, its set-up and its
//! show (`screens::victory_status`). The replay's screen draws its graph
//! with the same object (VictoryStatus::draw_graph, 0x0058e2c4).

use civ3_base::{F32, Fields};
use civ3_engine::drawing::DrawingFontRef;
use civ3_engine::flc::Sprite;
use civ3_engine::regions::WindowId;
use civ3_engine::state::EngineState;

use crate::controls::Button;
use crate::engine::form::Form;
use crate::picker::{HeldPicker, PickerClass};
use crate::scroll_bar::ScrollBar;
use crate::windows::{ClassId, Embedded, Held, WindowClass, Windows};

/// `civ3::VictoryStatusPicker` (vtable victory_status_picker_vtable,
/// 0x0066d4f0), 0x34c4 bytes: a picker with the screen it is in and which
/// of the two it is. Only the first, the pages', is ever made (the
/// set-up's Picker::create); the second's fields keep the static object's
/// zeros.
#[derive(Fields, Clone, Debug, Default)]
#[save(none)]
pub struct VictoryStatusPicker {
	/// 0x34bc, the screen, which the set-up gives the first
	#[layout(offset = 0x34bc)]
	#[hash(skip)]
	pub screen: Option<WindowId>,
	/// 0x34c0, 0 for the pages' (the set-up's), 1 for the axis's
	pub which: i32,
}

impl VictoryStatusPicker {
	pub const size: u32 = 0x34c4;
}

/// `civ3::VictoryStatus` (vtable victory_status_vtable, 0x0066d380; its
/// surface's victory_status_part_vtable, 0x0066d36c), 0x8a18 bytes. Its
/// constructor and destructor are its members'.
#[derive(Fields, Clone, Debug)]
#[save(none)]
pub struct VictoryStatus {
	#[hash(skip)]
	pub form: Form,
	/// 0x0574, its fonts (the set-up's font_get): of 24 points, of 14 bold
	/// [guess: style 1], of 14 of style 5, of 12, and the graph's, of 10 (8
	/// for the replay's screen, whose set-up asks for the small one)
	#[hash(skip)]
	pub title_font: Option<DrawingFontRef>,
	/// 0x0578
	#[hash(skip)]
	pub label_font: Option<DrawingFontRef>,
	/// 0x057c
	#[hash(skip)]
	pub heading_font: Option<DrawingFontRef>,
	/// 0x0580
	#[hash(skip)]
	pub text_font: Option<DrawingFontRef>,
	/// 0x0584
	#[hash(skip)]
	pub graph_font: Option<DrawingFontRef>,
	/// 0x0588, the first page's background (art\histograph-win5_final.pcx)
	#[hash(skip)]
	pub status_art: Held<Sprite>,
	/// 0x05b4, the histograph's (art\histograph-top5_final.pcx)
	#[hash(skip)]
	pub histograph_art: Held<Sprite>,
	/// 0x05e0, VictoryStatus's axes, of range_from and range_to
	pub axis: i32,
	/// 0x05e4, VictoryStatus's pages
	pub page: i32,
	/// 0x05e8, what the graph spans, the history's first turn to its last
	/// as the show sets them, as turns or years by the axis
	pub range_from: i32,
	/// 0x05ec
	pub range_to: i32,
	/// 0x05f0, a function key that closed it, which the show posts again,
	/// or 0
	pub key_after: u32,
	/// 0x05f4, the first civilization of the histograph's ranking shown
	pub scroll: i32,
	/// 0x05f8, of the ranking, made where it lists more than 16
	#[hash(skip)]
	pub scroll_bar: Embedded<ScrollBar>,
	/// 0x19b8, id 0x1f
	#[hash(skip)]
	pub close_button: Embedded<Button>,
	/// 0x208c, the score page's real scores (game_turn_score's, braced) in
	/// place of the averaged ones, while Shift is held: the key T turns it
	/// on and off
	pub turn_scores: u8,
	/// 0x208d, every civilization shown, not only those the screen's player
	/// has met: set by the show once the game has ended
	pub game_over: u8,
	pub pad0: [u8; 2],
	/// 0x2090
	#[hash(skip)]
	pub pickers: [HeldPicker<VictoryStatusPicker>; 2],
}

impl VictoryStatus {
	pub const size: u32 = 0x8a18;

	// The pages, the picker's ids of its choices (VictoryStatus::Page): the
	// victory conditions, then the histograph of the history's arrays
	// (HistoryTurn's unknown_28, scores, cultures and victory_points).
	pub const status: i32 = 0;
	pub const power: i32 = 1;
	pub const score: i32 = 2;
	pub const culture: i32 = 3;
	pub const victory_points: i32 = 4;
	// The graph's axes (VictoryStatus::Axis).
	pub const turns: i32 = 0;
	pub const years: i32 = 1;
	pub const close_id: i32 = 0x1f;
	/// The rows of the ranking shown at once, past which the scroll bar is
	/// made.
	pub const ranking_rows: i32 = 16;
}

impl WindowClass for VictoryStatus {
	const CLASS: ClassId = ClassId::VictoryStatus;
	fn zeroed(windows: &mut Windows, es: &mut EngineState) -> Self {
		let scroll_bar = windows.make::<ScrollBar>(es);
		let close_button = windows.make::<Button>(es);
		let pickers = std::array::from_fn(|_| {
			HeldPicker::new(
				windows.make_picker(es, PickerClass::VictoryStatusPicker(Box::default())),
			)
		});
		Self {
			form: Form::zeroed(windows, es),
			title_font: None,
			label_font: None,
			heading_font: None,
			text_font: None,
			graph_font: None,
			status_art: Held(es.sprites.insert(Sprite::default())),
			histograph_art: Held(es.sprites.insert(Sprite::default())),
			axis: 0,
			page: 0,
			range_from: 0,
			range_to: 0,
			key_after: 0,
			scroll: 0,
			scroll_bar,
			close_button,
			turn_scores: 0,
			game_over: 0,
			pad0: [0; 2],
			pickers,
		}
	}
	fn embedded(&self, out: &mut Vec<WindowId>) {
		self.form.embedded(out);
		out.extend([self.scroll_bar.id, self.close_button.id]);
	}
	fn dropped(&self, es: &mut EngineState) {
		self.form.dropped(es);
		es.sprites.remove(self.status_art.0);
		es.sprites.remove(self.histograph_art.0);
	}
}

/// `civ3::HistographRank`: an entry of the histograph's ranking, in the
/// drawings' frames, which qsort sorts there: a civilization's index and
/// its value, -1 (its value a NaN's bits) until it is set.
#[derive(Fields, Clone, Copy, Debug, Default)]
#[save(none)]
pub struct HistographRank {
	pub player: i32,
	pub value: F32,
}

#[cfg(test)]
mod tests {
	use super::*;
	use civ3_base::layout::OriginalLayout;

	#[test]
	fn layouts() {
		assert_eq!(VictoryStatus::LAYOUT.size, VictoryStatus::size);
		assert_eq!(VictoryStatusPicker::LAYOUT.size, VictoryStatusPicker::size);
		assert_eq!(HistographRank::LAYOUT.size, 8);
		for (path, at) in [
			("title_font", 0x574),
			("graph_font", 0x584),
			("status_art", 0x588),
			("histograph_art", 0x5b4),
			("axis", 0x5e0),
			("page", 0x5e4),
			("range_from", 0x5e8),
			("range_to", 0x5ec),
			("key_after", 0x5f0),
			("scroll", 0x5f4),
			("scroll_bar", 0x5f8),
			("close_button", 0x19b8),
			("turn_scores", 0x208c),
			("game_over", 0x208d),
			("pickers", 0x2090),
		] {
			assert_eq!(
				civ3_base::layout::offset_of(&VictoryStatus::LAYOUT, path),
				at,
				"{path}"
			);
		}
	}
}
