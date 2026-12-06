//! The trade advisor's screen (F2).

use civ3_base::{Fields, FixedString};
use civ3_engine::drawing::DrawingFontRef;
use civ3_engine::regions::{RegionMap, UiRect, WindowId};
use civ3_engine::state::EngineState;

use crate::advisor_base::Advisor;
use crate::controls::Button;
use crate::scroll_bar::ScrollBar;
use crate::windows::{ClassId, Embedded, WindowClass, Windows};

/// `civ3::TradeAdvisor` (vtable trade_advisor_vtable, 0x0066f750; its
/// surface's trade_advisor_part_vtable, 0x0066f73c), 0x66cc bytes.
#[derive(Fields, Clone, Debug)]
#[save(none)]
pub struct TradeAdvisor {
	#[hash(skip)]
	pub advisor: Advisor,
	/// 0x05b8, #TRADE_ADVISOR
	pub labels: [FixedString<0x104>; 23],
	/// 0x1d14, #TRADE_ADVISOR_BUTTONS
	pub button_text: [FixedString<0x104>; 4],
	/// 0x2124
	pub tip_text: FixedString<0x104>,
	/// 0x2228
	#[hash(skip)]
	pub label_font: Option<DrawingFontRef>,
	/// 0x222c, the list of cities off the network scrolled by
	pub offset_unconnected: i32,
	/// 0x2230, the list of cities on it
	pub offset_connected: i32,
	/// 0x2234, the civilizations' list
	pub offset_civs: i32,
	/// 0x2238, the civilizations in the boxes, -1 for none
	pub civ_ids: [i32; 35],
	/// 0x22c4, the rows and boxes last explained
	pub hover: [i32; 7],
	/// 0x22e0, cleared by TradeAdvisor::advisor_screen_made
	pub unknown_22e0: i32,
	/// 0x22e4
	pub cursor_set: u8,
	/// 0x22e5, opening diplomacy
	pub busy: u8,
	/// 0x22e8
	#[hash(skip)]
	pub close: Embedded<Button>,
	/// 0x29ec
	#[layout(offset = 0x29ec)]
	pub received_box: UiRect,
	/// 0x29fc
	pub spare_box: UiRect,
	/// 0x2a0c
	pub unused_box: UiRect,
	/// 0x2a1c
	pub city_boxes: [UiRect; 8],
	/// 0x2a9c
	pub civ_boxes: [UiRect; 8],
	/// 0x2b1c
	pub tip_rect: UiRect,
	/// 0x2b2c
	#[hash(skip)]
	pub regions: RegionMap,
	/// 0x2b8c
	#[hash(skip)]
	pub scroll_connected: Embedded<ScrollBar>,
	/// 0x3f4c
	#[hash(skip)]
	pub scroll_civs: Embedded<ScrollBar>,
	/// 0x530c
	#[hash(skip)]
	pub scroll_cities: Embedded<ScrollBar>,
}

impl TradeAdvisor {
	pub const size: u32 = 0x66cc;
}

impl WindowClass for TradeAdvisor {
	const CLASS: ClassId = ClassId::TradeAdvisor;
	fn zeroed(windows: &mut Windows, es: &mut EngineState) -> Self {
		let close = windows.make::<Button>(es);
		let scroll_connected = windows.make::<ScrollBar>(es);
		let scroll_civs = windows.make::<ScrollBar>(es);
		let scroll_cities = windows.make::<ScrollBar>(es);
		Self {
			advisor: Advisor::zeroed(windows, es),
			labels: [FixedString::new(); 23],
			button_text: [FixedString::new(); 4],
			tip_text: FixedString::new(),
			label_font: None,
			offset_unconnected: 0,
			offset_connected: 0,
			offset_civs: 0,
			civ_ids: [0; 35],
			hover: [0; 7],
			unknown_22e0: 0,
			cursor_set: 0,
			busy: 0,
			close,
			received_box: UiRect::default(),
			spare_box: UiRect::default(),
			unused_box: UiRect::default(),
			city_boxes: [UiRect::default(); 8],
			civ_boxes: [UiRect::default(); 8],
			tip_rect: UiRect::default(),
			regions: RegionMap::default(),
			scroll_connected,
			scroll_civs,
			scroll_cities,
		}
	}
	fn embedded(&self, out: &mut Vec<WindowId>) {
		self.advisor.embedded(out);
		out.push(self.close.id);
		out.push(self.scroll_connected.id);
		out.push(self.scroll_civs.id);
		out.push(self.scroll_cities.id);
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
	fn layout() {
		assert_eq!(TradeAdvisor::LAYOUT.size, TradeAdvisor::size);
		for (path, at) in [
			("labels", 0x05b8),
			("button_text", 0x1d14),
			("tip_text", 0x2124),
			("label_font", 0x2228),
			("offset_unconnected", 0x222c),
			("offset_connected", 0x2230),
			("offset_civs", 0x2234),
			("civ_ids", 0x2238),
			("hover", 0x22c4),
			("unknown_22e0", 0x22e0),
			("cursor_set", 0x22e4),
			("busy", 0x22e5),
			("close", 0x22e8),
			("received_box", 0x29ec),
			("spare_box", 0x29fc),
			("unused_box", 0x2a0c),
			("city_boxes", 0x2a1c),
			("civ_boxes", 0x2a9c),
			("tip_rect", 0x2b1c),
			("regions", 0x2b2c),
			("scroll_connected", 0x2b8c),
			("scroll_civs", 0x3f4c),
			("scroll_cities", 0x530c),
		] {
			assert_eq!(
				civ3_base::layout::offset_of(&TradeAdvisor::LAYOUT, path),
				at,
				"{path}"
			);
		}
	}
}
