//! The Soren advisor pages through the other players in the game.

use civ3_base::{Fields, FixedString};
use civ3_engine::drawing::FontRef;
use civ3_engine::regions::WindowId;
use civ3_engine::state::EngineState;

use crate::advisor_base::AdvisorChild;
use crate::controls::FlatButton;
use crate::windows::{ClassId, Embedded, WindowClass, Windows};

/// `SorenWin` (vtable soren_advisor_vtable, 0x0066ec40; its
/// surface's soren_advisor_part_vtable, 0x0066ec28), 0x2620 bytes: its
/// texts, its two arrows, which page through the other players, its fonts
/// and colours, and the players listed.
#[derive(Fields, Clone, Debug)]
#[save(none)]
pub struct SorenAdvisor {
	#[hash(skip)]
	pub advisor: AdvisorChild,
	/// 0x05b8, #SOREN_ADVISOR
	pub player_texts: [FixedString<0x104>; 14],
	/// 0x13f0, #SOREN_ADVISOR_BUTTONS: each arrow's text and tooltip
	pub arrow_texts: [FixedString<0x104>; 4],
	/// 0x1800, next and back
	#[hash(skip)]
	pub arrows: [Embedded<FlatButton>; 2],
	/// 0x25a8
	#[hash(skip)]
	pub font: Option<FontRef>,
	/// 0x25ac
	#[hash(skip)]
	pub small_font: Option<FontRef>,
	/// 0x25b0
	#[hash(skip)]
	pub bold_font: Option<FontRef>,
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

impl SorenAdvisor {
	pub const SIZE: u32 = 0x2620;

	pub fn next_arrow(&self) -> Embedded<FlatButton> {
		self.arrows[0]
	}
	pub fn back_arrow(&self) -> Embedded<FlatButton> {
		self.arrows[1]
	}
}

impl WindowClass for SorenAdvisor {
	const CLASS: ClassId = ClassId::SorenAdvisor;
	fn zeroed(windows: &mut Windows, es: &mut EngineState) -> Self {
		let arrows = std::array::from_fn(|_| windows.make::<FlatButton>(es));
		Self {
			advisor: AdvisorChild::zeroed(windows, es),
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
