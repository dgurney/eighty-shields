//! The cultural advisor's screen (F5).

use civ3_base::{Fields, FixedString};
use civ3_engine::drawing::DrawingFontRef;
use civ3_engine::flc::SpriteRef;
use civ3_engine::regions::{RegionMap, UiRect, WindowId};
use civ3_engine::state::EngineState;

use crate::advisor_base::Advisor;
use crate::controls::Button;
use crate::map_view::MapViewHolder;
use crate::scroll_bar::ScrollBar;
use crate::windows::{ClassId, Embedded, WindowClass, Windows};

/// `civ3::ui::CultureAdvisor` (vtable culture_advisor_vtable, 0x0066bbc0;
/// its surface's culture_advisor_part_vtable, 0x0066bbac), 0x83c4 bytes.
#[derive(Fields, Clone, Debug)]
#[save(none)]
pub struct CultureAdvisor {
	#[hash(skip)]
	pub advisor: Advisor,
	/// 0x05b8, #CULTURE_ADVISOR
	pub labels: [FixedString<0x104>; 30],
	/// 0x2430, #CULTURE_ADVISOR_BUTTONS
	pub button_text: [FixedString<0x104>; 4],
	/// 0x2840, cleared on initialization
	pub unknown_2840: u8,
	pub pad1: [u8; 0x2944 - 0x2841],
	/// 0x2944
	#[hash(skip)]
	pub row_font: Option<DrawingFontRef>,
	/// 0x2948, the first row shown
	pub first_city: i32,
	/// 0x294c
	pub city_count: i32,
	/// 0x2950, in the selected sort order
	pub city_ids: [i32; 512],
	/// 0x3150
	pub selected_row: i32,
	/// 0x3154
	pub building_count: i32,
	/// 0x3158
	pub first_building: i32,
	/// 0x315c
	pub shown_buildings: [i32; 7],
	/// 0x3178
	pub previous_first_city: i32,
	/// 0x317c
	pub previous_first_building: i32,
	/// 0x3180
	pub hovered_row: i32,
	/// 0x3184
	pub sounded_row: i32,
	/// 0x3188
	pub ascending: [i32; 7],
	/// 0x31a4
	pub sorted_ascending: [i32; 7],
	/// 0x31c0
	pub column: i32,
	/// 0x31c4
	pub sorted_column: i32,
	/// 0x31c8
	pub cursor_set: u8,
	/// 0x31c9
	pub keeps_art: u8,
	/// 0x31cc
	#[hash(skip)]
	pub unused_buttons: [Embedded<Button>; 4],
	/// 0x4d1c
	#[hash(skip)]
	pub view_button: Embedded<Button>,
	/// 0x53f0
	#[hash(skip)]
	pub close_button: Embedded<Button>,
	/// 0x5ac4, the map's frame (left, top, right, bottom, twice)
	pub map_frame: [i32; 8],
	/// 0x5ae4
	pub row_boxes: [UiRect; 8],
	/// 0x5b64
	pub building_boxes: [UiRect; 7],
	/// 0x5bd4
	#[hash(skip)]
	pub regions: RegionMap,
	/// 0x5c34, the arrow's dot, of the heap
	#[hash(skip)]
	pub arrow: Option<SpriteRef>,
	/// 0x5c38, the culture meter, of the heap
	#[hash(skip)]
	pub meter: Option<SpriteRef>,
	/// 0x5c3c, the city view's button's three pictures, an array of the
	/// heap
	#[hash(skip)]
	pub view_icons: Option<Vec<SpriteRef>>,
	/// 0x5c40, the advisors' map, by the window that holds it
	#[hash(skip)]
	pub map: Option<MapViewHolder>,
	/// 0x5c44
	#[hash(skip)]
	pub rows_bar: Embedded<ScrollBar>,
	/// 0x7004
	#[hash(skip)]
	pub buildings_bar: Embedded<ScrollBar>,
}

impl CultureAdvisor {
	pub const size: u32 = 0x83c4;
}

impl WindowClass for CultureAdvisor {
	const CLASS: ClassId = ClassId::CultureAdvisor;
	fn zeroed(windows: &mut Windows, es: &mut EngineState) -> Self {
		let unused_buttons = std::array::from_fn(|_| windows.make::<Button>(es));
		let view_button = windows.make::<Button>(es);
		let close_button = windows.make::<Button>(es);
		let rows_bar = windows.make::<ScrollBar>(es);
		let buildings_bar = windows.make::<ScrollBar>(es);
		Self {
			advisor: Advisor::zeroed(windows, es),
			labels: [FixedString::new(); 30],
			button_text: [FixedString::new(); 4],
			unknown_2840: 0,
			pad1: [0; 0x2944 - 0x2841],
			row_font: None,
			first_city: 0,
			city_count: 0,
			city_ids: [0; 512],
			selected_row: 0,
			building_count: 0,
			first_building: 0,
			shown_buildings: [0; 7],
			previous_first_city: 0,
			previous_first_building: 0,
			hovered_row: 0,
			sounded_row: 0,
			ascending: [0; 7],
			sorted_ascending: [0; 7],
			column: 0,
			sorted_column: 0,
			cursor_set: 0,
			keeps_art: 0,
			unused_buttons,
			view_button,
			close_button,
			map_frame: [0; 8],
			row_boxes: [UiRect::default(); 8],
			building_boxes: [UiRect::default(); 7],
			regions: RegionMap::default(),
			arrow: None,
			meter: None,
			view_icons: None,
			map: None,
			rows_bar,
			buildings_bar,
		}
	}
	fn embedded(&self, out: &mut Vec<WindowId>) {
		self.advisor.embedded(out);
		out.extend(self.unused_buttons.iter().map(|button| button.id));
		out.push(self.view_button.id);
		out.push(self.close_button.id);
		out.push(self.rows_bar.id);
		out.push(self.buildings_bar.id);
	}
	fn dropped(&self, es: &mut EngineState) {
		self.advisor.dropped(es);
	}
}

#[cfg(test)]
mod tests {
	use super::*;
	use civ3_base::layout::OriginalLayout;

	#[test]
	fn layouts() {
		assert_eq!(CultureAdvisor::LAYOUT.size, CultureAdvisor::size);
		for (path, at) in [
			("labels", 0x5b8),
			("button_text", 0x2430),
			("unknown_2840", 0x2840),
			("row_font", 0x2944),
			("first_city", 0x2948),
			("city_count", 0x294c),
			("city_ids", 0x2950),
			("selected_row", 0x3150),
			("building_count", 0x3154),
			("first_building", 0x3158),
			("shown_buildings", 0x315c),
			("previous_first_city", 0x3178),
			("previous_first_building", 0x317c),
			("hovered_row", 0x3180),
			("sounded_row", 0x3184),
			("ascending", 0x3188),
			("sorted_ascending", 0x31a4),
			("column", 0x31c0),
			("sorted_column", 0x31c4),
			("cursor_set", 0x31c8),
			("keeps_art", 0x31c9),
			("unused_buttons", 0x31cc),
			("view_button", 0x4d1c),
			("close_button", 0x53f0),
			("map_frame", 0x5ac4),
			("row_boxes", 0x5ae4),
			("building_boxes", 0x5b64),
			("regions", 0x5bd4),
			("arrow", 0x5c34),
			("meter", 0x5c38),
			("view_icons", 0x5c3c),
			("map", 0x5c40),
			("rows_bar", 0x5c44),
			("buildings_bar", 0x7004),
		] {
			assert_eq!(
				civ3_base::layout::offset_of(&CultureAdvisor::LAYOUT, path),
				at,
				"{path}"
			);
		}
	}
}
