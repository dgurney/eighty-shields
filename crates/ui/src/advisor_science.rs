//! The science advisor's screen and its paging slots.

use civ3_base::{Fields, FixedString};
use civ3_engine::drawing::DrawingFontRef;
use civ3_engine::regions::WindowId;
use civ3_engine::state::EngineState;

use crate::advisor_base::Advisor;
use crate::controls::Button;
use crate::windows::{ClassId, Embedded, WindowClass, Windows};

/// `civ3::ScienceAdvisor` (vtable science_advisor_vtable, 0x0066ec40; its
/// surface's science_advisor_part_vtable, 0x0066ec28), 0x2620 bytes: its
/// texts, its two arrows, which page through the other players, its fonts
/// and colours, and the players listed.
#[derive(Fields, Clone, Debug)]
#[save(none)]
pub struct ScienceAdvisor {
	#[hash(skip)]
	pub advisor: Advisor,
	/// 0x05b8, #SOREN_ADVISOR
	pub player_texts: [FixedString<0x104>; 14],
	/// 0x13f0, #SOREN_ADVISOR_BUTTONS: each arrow's text and tooltip
	pub arrow_texts: [FixedString<0x104>; 4],
	/// 0x1800, next and back
	#[hash(skip)]
	pub arrows: [Embedded<Button>; 2],
	/// 0x25a8
	#[hash(skip)]
	pub font: Option<DrawingFontRef>,
	/// 0x25ac
	#[hash(skip)]
	pub small_font: Option<DrawingFontRef>,
	/// 0x25b0
	#[hash(skip)]
	pub bold_font: Option<DrawingFontRef>,
	/// 0x25b4
	pub colors: [u32; 6],
	/// 0x25cc, x and y per arrow
	pub arrow_places: [i32; 4],
	/// 0x25dc, the first player shown
	pub first: i16,
	/// 0x25de
	pub count: i16,
	/// 0x25e0, -1 where empty: 16 dwords that its constructor fills, which
	/// its showing lists as 32 halfwords
	pub players: [i32; 16],
}

impl ScienceAdvisor {
	pub const size: u32 = 0x2620;

	pub fn next_arrow(&self) -> Embedded<Button> {
		self.arrows[0]
	}
	pub fn back_arrow(&self) -> Embedded<Button> {
		self.arrows[1]
	}
}

impl WindowClass for ScienceAdvisor {
	const CLASS: ClassId = ClassId::ScienceAdvisor;
	fn zeroed(windows: &mut Windows, es: &mut EngineState) -> Self {
		let arrows = std::array::from_fn(|_| windows.make::<Button>(es));
		Self {
			advisor: Advisor::zeroed(windows, es),
			player_texts: [FixedString::new(); 14],
			arrow_texts: [FixedString::new(); 4],
			arrows,
			font: None,
			small_font: None,
			bold_font: None,
			colors: [0; 6],
			arrow_places: [0; 4],
			first: 0,
			count: 0,
			players: [0; 16],
		}
	}
	fn embedded(&self, out: &mut Vec<WindowId>) {
		self.advisor.embedded(out);
		out.extend(self.arrows.iter().map(|button| button.id));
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
		assert_eq!(ScienceAdvisor::LAYOUT.size, ScienceAdvisor::size);
		for (path, at) in [
			("player_texts", 0x05b8),
			("arrow_texts", 0x13f0),
			("arrows", 0x1800),
			("font", 0x25a8),
			("small_font", 0x25ac),
			("bold_font", 0x25b0),
			("colors", 0x25b4),
			("arrow_places", 0x25cc),
			("first", 0x25dc),
			("count", 0x25de),
			("players", 0x25e0),
		] {
			assert_eq!(
				civ3_base::layout::offset_of(&ScienceAdvisor::LAYOUT, path),
				at,
				"{path}"
			);
		}
	}
}
