//! The military advisor's screen (F3).

use civ3_base::layout::{Layout, OriginalLayout, Shape};
use civ3_base::{Fields, FixedString};
use civ3_engine::drawing::DrawingFontRef;
use civ3_engine::flc::Sprite;
use civ3_engine::regions::{RegionMap, UiRect, WindowId};
use civ3_engine::state::EngineState;
use civ3_game::city::CityRef;
use civ3_game::unit::UnitRef;

use crate::advisor_base::Advisor;
use crate::controls::Button;
use crate::map_view::MapViewHolder;
use crate::scroll_bar::ScrollBar;
use crate::windows::{ClassId, Embedded, Held, WindowClass, Windows};

/// A unit type's row: its units by their ids, how many it lists (which a
/// list's start leaves as it is), its type and whether it is listed. A
/// blank row lists none of no type.
#[derive(Clone, Debug)]
pub struct UnitRow {
	pub units: Vec<i32>,
	pub count: i32,
	pub r#type: i32,
	pub listed: u8,
}

impl Default for UnitRow {
	fn default() -> Self {
		Self {
			units: Vec::new(),
			count: 0,
			r#type: -1,
			listed: 0,
		}
	}
}

/// A list's rows and its state: the rows an MSVC 6 vector (its allocator's
/// byte, first, last and end), then the list's flag, its count and its
/// player, 0x1c bytes.
#[derive(Clone, Debug, Default)]
pub struct UnitRows {
	pub rows: Vec<UnitRow>,
	pub listed: u8,
	pub row_count: i32,
	/// -1 for none
	pub player: i32,
}

impl OriginalLayout for UnitRows {
	const LAYOUT: Layout = Layout {
		name: "UnitRows",
		size: 0x1c,
		align: 4,
		shape: Shape::Bytes,
	};
}

/// `civ3::ui::MilitaryAdvisor` (vtable military_advisor_vtable, 0x0066df50;
/// its surface's military_advisor_part_vtable, 0x0066df38), 0x28d3c bytes:
/// the screen's two type lists and the state shared by input and drawing.
///
/// Its buttons and scroll bars, held by value, are windows of their own;
/// the sprites of its navigation, which the advisors' showing cuts, are
/// entries of the engine's sprites; the two before them, which only its
/// constructor and destructor touch, are values.
#[derive(Fields, Clone, Debug)]
#[save(none)]
pub struct MilitaryAdvisor {
	#[hash(skip)]
	pub advisor: Advisor,
	/// 0x05b8
	#[hash(skip)]
	pub our_rows: UnitRows,
	/// 0x05d4
	#[hash(skip)]
	pub shown_rows: UnitRows,
	/// 0x05f0
	#[hash(skip)]
	pub first_leader: Option<UnitRef>,
	/// 0x05f4
	pub leader_count: i32,
	/// 0x05f8, #MILITARY_ADVISOR
	pub section_labels: [FixedString<0x104>; 38],
	/// 0x2c90, #MILITARY_ADVISOR_BUTTONS
	pub button_text: [FixedString<0x104>; 8],
	/// 0x34b0
	pub unknown_34b0: u8,
	#[hash(skip)]
	pub before_hovered_unit: [u8; 0x35b4 - 0x34b1],
	/// 0x35b4
	#[hash(skip)]
	pub hovered_unit: Option<UnitRef>,
	/// 0x35b8
	#[hash(skip)]
	pub sounded_unit: Option<UnitRef>,
	/// 0x35bc
	#[hash(skip)]
	pub hovered_city: Option<CityRef>,
	/// 0x35c0
	#[hash(skip)]
	pub sounded_city: Option<CityRef>,
	/// 0x35c4, -1 before choosing another
	pub shown_player: i32,
	/// 0x35c8
	pub first_type_row: [i32; 2],
	/// 0x35d0
	pub type_row_count: [i32; 2],
	/// 0x35d8
	pub first_city_row: [i32; 2],
	/// 0x35e0
	pub city_row_count: [i32; 2],
	/// 0x35e8
	pub screen_left: i32,
	/// 0x35ec
	pub screen_top: i32,
	/// 0x35f0
	pub chooser_pointed_at: u8,
	/// 0x35f1
	pub chooser_highlighted: u8,
	/// 0x35f2, list by city
	pub our_cities: u8,
	/// 0x35f3
	pub shown_cities: u8,
	/// 0x35f4
	pub pointed_tab: i32,
	/// 0x35f8
	pub highlighted_tab: i32,
	/// 0x35fc
	#[hash(skip)]
	pub caption_font: Option<DrawingFontRef>,
	/// 0x3600, the advisors' map, by its holder
	#[hash(skip)]
	pub map_view: Option<MapViewHolder>,
	/// 0x3604
	#[hash(skip)]
	pub close_button: Embedded<Button>,
	/// 0x3cd8, scroll position for each of the four six-row lists
	pub row_columns: [[i32; 6]; 4],
	/// 0x3d38, ours taken/lost, then shown taken/lost
	pub panel_columns: [i32; 4],
	/// 0x3d48
	#[hash(skip)]
	pub our_city_buttons: [Embedded<Button>; 6],
	/// 0x6640, each row's x and y
	pub our_city_scrolls: [[i32; 2]; 6],
	/// 0x6670
	#[hash(skip)]
	pub shown_city_buttons: [Embedded<Button>; 6],
	/// 0x8f68
	pub shown_city_scrolls: [[i32; 2]; 6],
	/// 0x8f98
	#[hash(skip)]
	pub our_type_buttons: [Embedded<Button>; 6],
	/// 0xb890
	pub our_type_scrolls: [[i32; 2]; 6],
	/// 0xb8c0
	#[hash(skip)]
	pub shown_type_buttons: [Embedded<Button>; 6],
	/// 0xe1b8
	pub shown_type_scrolls: [[i32; 2]; 6],
	/// 0xe1e8
	#[hash(skip)]
	pub our_list_buttons: [Embedded<Button>; 2],
	/// 0xef90
	pub left_list_edge: UiRect,
	/// 0xefa0
	#[hash(skip)]
	pub shown_list_buttons: [Embedded<Button>; 2],
	/// 0xfd48
	pub right_list_edge: UiRect,
	/// 0xfd58
	pub our_hit_rows: [UiRect; 6],
	/// 0xfdb8
	pub our_city_names: [UiRect; 6],
	/// 0xfe18
	pub our_unit_rows: [UiRect; 6],
	/// 0xfe78
	pub shown_hit_rows: [UiRect; 6],
	/// 0xfed8
	pub shown_city_names: [UiRect; 6],
	/// 0xff38
	pub shown_unit_rows: [UiRect; 6],
	/// 0xff98, each side's two list tabs
	pub tabs: [UiRect; 4],
	/// 0xffd8
	pub our_heading: UiRect,
	/// 0xffe8
	pub shown_heading: UiRect,
	/// 0xfff8
	pub chooser_box: UiRect,
	/// 0x10008
	pub unknown_10008: UiRect,
	/// 0x10018
	pub leaders_panel: UiRect,
	/// 0x10028, in panel_columns order
	pub capture_panels: [UiRect; 4],
	/// 0x10068
	pub leader_controls: [UiRect; 4],
	/// 0x100a8
	#[hash(skip)]
	pub hit_regions: RegionMap,
	/// 0x10108, constructed with navigation
	#[hash(skip)]
	pub sprites_before_navigation: [Sprite; 2],
	/// 0x10160, the arrows cut from militaryNAV.pcx
	#[hash(skip)]
	pub navigation: [Held<Sprite>; 3],
	/// 0x101e4, the vertical page controls
	#[hash(skip)]
	pub page_bars: [Embedded<ScrollBar>; 4],
	/// 0x150e4
	#[hash(skip)]
	pub row_bars: [[Embedded<ScrollBar>; 6]; 2],
	/// 0x23de4, in panel_columns order
	#[hash(skip)]
	pub capture_bars: [Embedded<ScrollBar>; 4],
	/// 0x28ce4, corresponding to page_bars
	pub panel_row_limits: [i32; 4],
	/// 0x28cf4
	pub row_ranges: [[i32; 6]; 2],
	/// 0x28d24
	pub capture_ranges: [i32; 4],
	/// 0x28d34
	pub map_cursor: u8,
	/// 0x28d35, returned by frame_extent
	pub closing: u8,
	#[hash(skip)]
	pub pad4: [u8; 2],
	/// 0x28d38, set to 4 while the player menu is open
	pub unknown_28d38: i32,
}

impl MilitaryAdvisor {
	pub const size: u32 = 0x28d3c;

	/// Its labels past the first (`labels()`): `section_labels` from 1.
	pub fn label(&self, k: usize) -> &FixedString<0x104> {
		&self.section_labels[1 + k]
	}

	/// The captured and lost panels' texts (`capture_text()`):
	/// `section_labels` from 33.
	pub fn capture_text(&self, k: usize) -> &FixedString<0x104> {
		&self.section_labels[33 + k]
	}

	/// Its buttons held by value, in their order.
	fn buttons(&self) -> impl Iterator<Item = WindowId> + '_ {
		std::iter::once(self.close_button.id)
			.chain(self.our_city_buttons.iter().map(|b| b.id))
			.chain(self.shown_city_buttons.iter().map(|b| b.id))
			.chain(self.our_type_buttons.iter().map(|b| b.id))
			.chain(self.shown_type_buttons.iter().map(|b| b.id))
			.chain(self.our_list_buttons.iter().map(|b| b.id))
			.chain(self.shown_list_buttons.iter().map(|b| b.id))
	}

	/// Its scroll bars held by value, in their order.
	pub fn bars(&self) -> impl Iterator<Item = WindowId> + '_ {
		self.page_bars
			.iter()
			.chain(self.row_bars.iter().flatten())
			.chain(self.capture_bars.iter())
			.map(|b| b.id)
	}

	/// Its buttons and its scroll bars, in their order.
	pub fn held_windows(&self) -> (Vec<WindowId>, Vec<WindowId>) {
		(self.buttons().collect(), self.bars().collect())
	}
}

impl WindowClass for MilitaryAdvisor {
	const CLASS: ClassId = ClassId::MilitaryAdvisor;
	fn zeroed(windows: &mut Windows, es: &mut EngineState) -> Self {
		let close_button = windows.make::<Button>(es);
		let mut buttons = |n: usize| -> Vec<Embedded<Button>> {
			(0..n).map(|_| windows.make::<Button>(es)).collect()
		};
		let our_city_buttons: [Embedded<Button>; 6] = buttons(6).try_into().unwrap();
		let shown_city_buttons: [Embedded<Button>; 6] = buttons(6).try_into().unwrap();
		let our_type_buttons: [Embedded<Button>; 6] = buttons(6).try_into().unwrap();
		let shown_type_buttons: [Embedded<Button>; 6] = buttons(6).try_into().unwrap();
		let our_list_buttons: [Embedded<Button>; 2] = buttons(2).try_into().unwrap();
		let shown_list_buttons: [Embedded<Button>; 2] = buttons(2).try_into().unwrap();
		let page_bars = std::array::from_fn(|_| windows.make::<ScrollBar>(es));
		let row_bars =
			std::array::from_fn(|_| std::array::from_fn(|_| windows.make::<ScrollBar>(es)));
		let capture_bars = std::array::from_fn(|_| windows.make::<ScrollBar>(es));
		let navigation = std::array::from_fn(|_| Held(es.sprites.insert(Sprite::default())));
		Self {
			advisor: Advisor::zeroed(windows, es),
			our_rows: UnitRows::default(),
			shown_rows: UnitRows::default(),
			first_leader: None,
			leader_count: 0,
			section_labels: [FixedString::new(); 38],
			button_text: [FixedString::new(); 8],
			unknown_34b0: 0,
			before_hovered_unit: [0; 0x35b4 - 0x34b1],
			hovered_unit: None,
			sounded_unit: None,
			hovered_city: None,
			sounded_city: None,
			shown_player: 0,
			first_type_row: [0; 2],
			type_row_count: [0; 2],
			first_city_row: [0; 2],
			city_row_count: [0; 2],
			screen_left: 0,
			screen_top: 0,
			chooser_pointed_at: 0,
			chooser_highlighted: 0,
			our_cities: 0,
			shown_cities: 0,
			pointed_tab: 0,
			highlighted_tab: 0,
			caption_font: None,
			map_view: None,
			close_button,
			row_columns: [[0; 6]; 4],
			panel_columns: [0; 4],
			our_city_buttons,
			our_city_scrolls: [[0; 2]; 6],
			shown_city_buttons,
			shown_city_scrolls: [[0; 2]; 6],
			our_type_buttons,
			our_type_scrolls: [[0; 2]; 6],
			shown_type_buttons,
			shown_type_scrolls: [[0; 2]; 6],
			our_list_buttons,
			left_list_edge: UiRect::default(),
			shown_list_buttons,
			right_list_edge: UiRect::default(),
			our_hit_rows: [UiRect::default(); 6],
			our_city_names: [UiRect::default(); 6],
			our_unit_rows: [UiRect::default(); 6],
			shown_hit_rows: [UiRect::default(); 6],
			shown_city_names: [UiRect::default(); 6],
			shown_unit_rows: [UiRect::default(); 6],
			tabs: [UiRect::default(); 4],
			our_heading: UiRect::default(),
			shown_heading: UiRect::default(),
			chooser_box: UiRect::default(),
			unknown_10008: UiRect::default(),
			leaders_panel: UiRect::default(),
			capture_panels: [UiRect::default(); 4],
			leader_controls: [UiRect::default(); 4],
			hit_regions: RegionMap::default(),
			sprites_before_navigation: [Sprite::default(), Sprite::default()],
			navigation,
			page_bars,
			row_bars,
			capture_bars,
			panel_row_limits: [0; 4],
			row_ranges: [[0; 6]; 2],
			capture_ranges: [0; 4],
			map_cursor: 0,
			closing: 0,
			pad4: [0; 2],
			unknown_28d38: 0,
		}
	}
	fn embedded(&self, out: &mut Vec<WindowId>) {
		self.advisor.embedded(out);
		out.extend(self.buttons());
		out.extend(self.bars());
	}
	fn dropped(&self, es: &mut EngineState) {
		self.advisor.dropped(es);
		for sprite in &self.navigation {
			es.sprites.remove(sprite.0);
		}
	}
}

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn layouts() {
		assert_eq!(MilitaryAdvisor::LAYOUT.size, MilitaryAdvisor::size);
		for (path, at) in [
			("our_rows", 0x05b8),
			("shown_rows", 0x05d4),
			("first_leader", 0x05f0),
			("leader_count", 0x05f4),
			("section_labels", 0x05f8),
			("button_text", 0x2c90),
			("unknown_34b0", 0x34b0),
			("hovered_unit", 0x35b4),
			("sounded_unit", 0x35b8),
			("hovered_city", 0x35bc),
			("sounded_city", 0x35c0),
			("shown_player", 0x35c4),
			("first_type_row", 0x35c8),
			("type_row_count", 0x35d0),
			("first_city_row", 0x35d8),
			("city_row_count", 0x35e0),
			("screen_left", 0x35e8),
			("screen_top", 0x35ec),
			("chooser_pointed_at", 0x35f0),
			("chooser_highlighted", 0x35f1),
			("our_cities", 0x35f2),
			("shown_cities", 0x35f3),
			("pointed_tab", 0x35f4),
			("highlighted_tab", 0x35f8),
			("caption_font", 0x35fc),
			("map_view", 0x3600),
			("close_button", 0x3604),
			("row_columns", 0x3cd8),
			("panel_columns", 0x3d38),
			("our_city_buttons", 0x3d48),
			("our_city_scrolls", 0x6640),
			("shown_city_buttons", 0x6670),
			("shown_city_scrolls", 0x8f68),
			("our_type_buttons", 0x8f98),
			("our_type_scrolls", 0xb890),
			("shown_type_buttons", 0xb8c0),
			("shown_type_scrolls", 0xe1b8),
			("our_list_buttons", 0xe1e8),
			("left_list_edge", 0xef90),
			("shown_list_buttons", 0xefa0),
			("right_list_edge", 0xfd48),
			("our_hit_rows", 0xfd58),
			("our_city_names", 0xfdb8),
			("our_unit_rows", 0xfe18),
			("shown_hit_rows", 0xfe78),
			("shown_city_names", 0xfed8),
			("shown_unit_rows", 0xff38),
			("tabs", 0xff98),
			("our_heading", 0xffd8),
			("shown_heading", 0xffe8),
			("chooser_box", 0xfff8),
			("unknown_10008", 0x10008),
			("leaders_panel", 0x10018),
			("capture_panels", 0x10028),
			("leader_controls", 0x10068),
			("hit_regions", 0x100a8),
			("sprites_before_navigation", 0x10108),
			("navigation", 0x10160),
			("page_bars", 0x101e4),
			("row_bars", 0x150e4),
			("capture_bars", 0x23de4),
			("panel_row_limits", 0x28ce4),
			("row_ranges", 0x28cf4),
			("capture_ranges", 0x28d24),
			("map_cursor", 0x28d34),
			("closing", 0x28d35),
			("unknown_28d38", 0x28d38),
		] {
			assert_eq!(
				civ3_base::layout::offset_of(&MilitaryAdvisor::LAYOUT, path),
				at,
				"{path}"
			);
		}
	}
}
