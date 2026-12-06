//! The foreign advisor: its class, its FAXX save record and its window class.

use civ3_base::layout::SavedRange;
use civ3_base::{Fields, FixedString, saved};
use civ3_engine::drawing::DrawingFontRef;
use civ3_engine::flc::SpriteRef;
use civ3_engine::regions::{UiRect, WindowId};
use civ3_engine::state::EngineState;
use civ3_game::engine::dataio::DataIOBase;

use crate::advisor_base::Advisor;
use crate::check_box::CheckBox;
use crate::controls::Button;
use crate::scroll_bar::ScrollBar;
use crate::windows::{ClassId, Embedded, WindowClass, Windows};

/// The foreign advisor's FAXX record (vtable foreign_advisor_dataio_vtable),
/// its second base, at the advisor's 0x5b8.
#[derive(Fields, Clone, Debug, Default)]
pub struct ForeignRecord {
	/// 0x00, "FAXX"
	pub io: DataIOBase,
	/// 0x1c, the active checkbox group (0 or 1)
	#[save(at = 0x1c)]
	pub mode: i32,
	/// 0x20, the compared players' ids, -1 for none
	#[save(at = 0x20)]
	pub compared: [i32; 8],
	/// 0x40
	#[save(at = 0x40)]
	pub compared_flags: [u8; 8],
	/// 0x48
	#[save(at = 0x48)]
	pub mode_0_boxes: [u8; 6],
	/// 0x4e
	#[save(at = 0x4e)]
	pub mode_1_boxes: [u8; 3],
	pub pad0: [u8; 0x54 - 0x51],
	/// 0x54, the human players' slots
	#[save(at = 0x54)]
	pub people: [i32; 8],
}

/// The record's block, from `mode` to `people`.
pub const foreign_block: SavedRange = saved!(ForeignRecord, "mode", "people");

/// `civ3::ui::ForeignAdvisor` (vtable foreign_advisor_vtable, 0x0066c930;
/// its surface's foreign_advisor_part_vtable, 0x0066c91c; its record's
/// foreign_advisor_dataio_vtable, 0x0066c908), 0x9590 bytes: its advisor,
/// its FAXX record as its second base, then its own fields.
#[derive(Fields, Clone, Debug)]
#[save(none)]
pub struct ForeignAdvisor {
	#[hash(skip)]
	pub advisor: Advisor,
	/// 0x05b8
	#[hash(skip)]
	pub record: ForeignRecord,
	/// 0x062c, #FOREIGN_ADVISOR
	pub labels: [FixedString<0x104>; 46],
	/// 0x34e4
	pub first_input: u8,
	pub before_fonts: [u8; 0x35e8 - 0x34e5],
	/// 0x35e8
	#[hash(skip)]
	pub fonts: [Option<DrawingFontRef>; 3],
	/// 0x35f4, of the heap
	#[hash(skip)]
	pub highlight: Option<SpriteRef>,
	/// 0x35f8, of the heap
	#[hash(skip)]
	pub highlight_hover: Option<SpriteRef>,
	/// 0x35fc
	pub relation_colors: [u32; 6],
	/// 0x3614
	pub leader_xs: [i32; 8],
	/// 0x3634
	pub leader_ys: [i32; 8],
	/// 0x3654, the lines drawn between two places, by their places
	pub line_counts: [i32; 64],
	/// 0x3754
	pub said: i32,
	/// 0x3758, by player
	pub best_unit: [i32; 32],
	/// 0x37d8
	pub hover_leader: i32,
	/// 0x37dc
	pub shown_leader: i32,
	/// 0x37e0
	pub hover_tab: i32,
	/// 0x37e4
	pub shown_tab: i32,
	/// 0x37e8
	pub cursor_set: u8,
	pub before_deals_scroll: [u8; 3],
	/// 0x37ec
	pub deals_scroll: i32,
	/// 0x37f0
	pub in_diplomacy: u8,
	/// 0x37f1
	pub spoken: [u8; 8],
	/// 0x37f9
	pub hover_all: u8,
	/// 0x37fa
	pub hover_none: u8,
	/// 0x37fb
	pub was_all: u8,
	/// 0x37fc
	pub was_none: u8,
	/// 0x37fd
	pub sounded: u8,
	pub before_tab_boxes: [u8; 2],
	/// 0x3800
	pub tab_boxes: [UiRect; 3],
	/// 0x3830
	pub leader_boxes: [UiRect; 8],
	pub before_box_all: [u8; 0x10],
	/// 0x38c0
	pub box_all: UiRect,
	/// 0x38d0
	pub box_none: UiRect,
	/// 0x38e0
	pub more_civs_box: UiRect,
	/// 0x38f0
	#[hash(skip)]
	pub more_civs_button: Embedded<Button>,
	/// 0x3fc4
	#[hash(skip)]
	pub close_button: Embedded<Button>,
	/// 0x4698, the six relations' and the three trades'
	#[hash(skip)]
	pub check_boxes: [Embedded<CheckBox>; 9],
	/// 0x81cc
	#[hash(skip)]
	pub deals_bar: Embedded<ScrollBar>,
	/// 0x958c, the place of the leader whose deals are shown, or -1
	pub deals_of: i16,
}

impl ForeignAdvisor {
	pub const size: u32 = 0x9590;
}

impl WindowClass for ForeignAdvisor {
	const CLASS: ClassId = ClassId::ForeignAdvisor;
	fn zeroed(windows: &mut Windows, es: &mut EngineState) -> Self {
		let more_civs_button = windows.make::<Button>(es);
		let close_button = windows.make::<Button>(es);
		let check_boxes = std::array::from_fn(|_| windows.make::<CheckBox>(es));
		let deals_bar = windows.make::<ScrollBar>(es);
		Self {
			advisor: Advisor::zeroed(windows, es),
			record: ForeignRecord::default(),
			labels: [FixedString::new(); 46],
			first_input: 0,
			before_fonts: [0; 0x35e8 - 0x34e5],
			fonts: [None; 3],
			highlight: None,
			highlight_hover: None,
			relation_colors: [0; 6],
			leader_xs: [0; 8],
			leader_ys: [0; 8],
			line_counts: [0; 64],
			said: 0,
			best_unit: [0; 32],
			hover_leader: 0,
			shown_leader: 0,
			hover_tab: 0,
			shown_tab: 0,
			cursor_set: 0,
			before_deals_scroll: [0; 3],
			deals_scroll: 0,
			in_diplomacy: 0,
			spoken: [0; 8],
			hover_all: 0,
			hover_none: 0,
			was_all: 0,
			was_none: 0,
			sounded: 0,
			before_tab_boxes: [0; 2],
			tab_boxes: [UiRect::default(); 3],
			leader_boxes: [UiRect::default(); 8],
			before_box_all: [0; 0x10],
			box_all: UiRect::default(),
			box_none: UiRect::default(),
			more_civs_box: UiRect::default(),
			more_civs_button,
			close_button,
			check_boxes,
			deals_bar,
			deals_of: 0,
		}
	}
	fn embedded(&self, out: &mut Vec<WindowId>) {
		self.advisor.embedded(out);
		out.push(self.more_civs_button.id);
		out.push(self.close_button.id);
		out.extend(self.check_boxes.iter().map(|check_box| check_box.id));
		out.push(self.deals_bar.id);
	}
	fn dropped(&self, es: &mut EngineState) {
		self.advisor.dropped(es);
	}
}

#[cfg(test)]
mod tests {
	use super::*;
	use civ3_base::layout::OriginalLayout;
	use civ3_base::original_offset;

	#[test]
	fn record_layout() {
		for (path, at) in [
			("io", 0x00),
			("mode", 0x1c),
			("compared", 0x20),
			("compared_flags", 0x40),
			("mode_0_boxes", 0x48),
			("mode_1_boxes", 0x4e),
			("people", 0x54),
		] {
			assert_eq!(
				civ3_base::layout::offset_of(&ForeignRecord::LAYOUT, path),
				at,
				"{path}"
			);
		}
		assert_eq!(ForeignRecord::LAYOUT.size, 0x74);
		assert_eq!(original_offset!(ForeignRecord, "people"), 0x54);
		assert_eq!((foreign_block.first, foreign_block.last), (0x1c, 0x54));
		assert_eq!(foreign_block.size(), 0x58);
	}

	#[test]
	fn advisor_layout() {
		assert_eq!(ForeignAdvisor::LAYOUT.size, ForeignAdvisor::size);
		for (path, at) in [
			("record", 0x5b8),
			("labels", 0x62c),
			("first_input", 0x34e4),
			("fonts", 0x35e8),
			("highlight", 0x35f4),
			("highlight_hover", 0x35f8),
			("relation_colors", 0x35fc),
			("leader_xs", 0x3614),
			("leader_ys", 0x3634),
			("line_counts", 0x3654),
			("said", 0x3754),
			("best_unit", 0x3758),
			("hover_leader", 0x37d8),
			("shown_leader", 0x37dc),
			("hover_tab", 0x37e0),
			("shown_tab", 0x37e4),
			("cursor_set", 0x37e8),
			("deals_scroll", 0x37ec),
			("in_diplomacy", 0x37f0),
			("spoken", 0x37f1),
			("hover_all", 0x37f9),
			("hover_none", 0x37fa),
			("was_all", 0x37fb),
			("was_none", 0x37fc),
			("sounded", 0x37fd),
			("tab_boxes", 0x3800),
			("leader_boxes", 0x3830),
			("box_all", 0x38c0),
			("box_none", 0x38d0),
			("more_civs_box", 0x38e0),
			("more_civs_button", 0x38f0),
			("close_button", 0x3fc4),
			("check_boxes", 0x4698),
			("deals_bar", 0x81cc),
			("deals_of", 0x958c),
		] {
			assert_eq!(
				civ3_base::layout::offset_of(&ForeignAdvisor::LAYOUT, path),
				at,
				"{path}"
			);
		}
		assert_eq!(
			original_offset!(ForeignAdvisor, "record.people"),
			0x5b8 + 0x54
		);
	}
}
