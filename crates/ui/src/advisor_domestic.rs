//! The domestic advisor's screen (F1).

use civ3_base::{Fields, FixedString};
use civ3_engine::drawing::{Font, FontRef};
use civ3_engine::flc::{Sprite, SpriteRef};
use civ3_engine::regions::{Spot, UiRect, WindowId};
use civ3_engine::state::EngineState;

use crate::advisor_base::AdvisorChild;
use crate::controls::FlatButton;
use crate::scroll_bar::ScrollBar;
use crate::windows::{ClassId, Embedded, Held, WindowClass, Windows};

/// The places of its list's fields, as the original names them.
pub mod domestic {
	pub const TOP_AT: u32 = 0x401c;
	pub const COUNT_AT: u32 = 0x401e;
	pub const IDS_AT: u32 = 0x4080;
}

/// `DomesticWin` (vtable domestic_advisor_vtable,
/// 0x0066c270; its surface's domestic_advisor_part_vtable, 0x0066c258),
/// 0x7c08 bytes.
#[derive(Fields, Clone, Debug)]
#[save(none)]
pub struct DomesticAdvisor {
	#[hash(skip)]
	pub advisor: AdvisorChild,
	/// 0x05b8, #DOMESTIC_ADVISOR
	pub labels: [FixedString<0x104>; 55],
	/// 0x3d94
	pub row_boxes: [UiRect; 9],
	/// 0x3e24
	pub order_boxes: [UiRect; 9],
	/// 0x3eb4
	#[hash(skip)]
	pub row_font: Option<FontRef>,
	/// 0x3eb8
	#[hash(skip)]
	pub fonts: [Held<Font>; 2],
	/// 0x3ef8
	pub tip_row: i32,
	/// 0x3efc
	pub tip_box: UiRect,
	/// 0x3f0c
	pub tip_citizen: i32,
	/// 0x3f10, cleared with the other advisors' tooltip buffers
	pub unused_tip_text: FixedString<0x104>,
	pub before_city_list: [u8; 0x401c - 0x4014],
	/// 0x401c
	pub first_city: i16,
	/// 0x401e
	pub city_count: i16,
	/// 0x4020
	#[hash(skip)]
	pub regions: Spot,
	/// 0x4080
	pub city_ids: [i16; 512],
	/// 0x4480
	pub science_box: UiRect,
	/// 0x4490
	pub luxury_box: UiRect,
	/// 0x44a0
	pub government_box: UiRect,
	/// 0x44b0
	pub mobilize_box: UiRect,
	pub before_dragging: [u8; 0x44d8 - 0x44c0],
	/// 0x44d8, the science's and the luxuries' sliders
	pub dragging: [u8; 2],
	/// 0x44da
	pub tips_shown: [u8; 8],
	pub before_sort: [u8; 2],
	/// 0x44e4
	pub ascending: [i32; 15],
	/// 0x4520
	pub sorted_ascending: [i32; 15],
	/// 0x455c
	pub column: i32,
	/// 0x4560
	pub sorted_column: i32,
	/// 0x4564
	pub cursor_set: u8,
	pub cursor_padding: [u8; 3],
	/// 0x4568
	pub hovered_column: i32,
	/// 0x456c
	pub hovered_order: i32,
	/// 0x4570
	#[hash(skip)]
	pub panel_sprite: Held<Sprite>,
	/// 0x459c, the government's and mobilization's buttons' pictures, of
	/// the heap
	#[hash(skip)]
	pub button_art: [Option<SpriteRef>; 3],
	/// 0x45a8
	#[hash(skip)]
	pub scroll_bar: Embedded<ScrollBar>,
	/// 0x5968
	pub arrow_boxes: [UiRect; 4],
	/// 0x59a8
	pub science_track: UiRect,
	/// 0x59b8
	pub luxury_track: UiRect,
	/// 0x59c8, the minus's three pictures, an array of the heap
	#[hash(skip)]
	pub minus_art: Option<Vec<SpriteRef>>,
	/// 0x59cc, the plus's three pictures, an array of the heap
	#[hash(skip)]
	pub plus_art: Option<Vec<SpriteRef>>,
	/// 0x59d0
	#[hash(skip)]
	pub arrows: [Embedded<FlatButton>; 4],
	/// 0x7520
	#[hash(skip)]
	pub close_button: Embedded<FlatButton>,
	/// 0x7bf4
	pub panel_highlighted: [u8; 2],
	pub panel_padding: [u8; 2],
	/// 0x7bf8
	pub hovered_panel: i32,
	/// 0x7bfc
	pub hovered_row: i32,
	/// 0x7c00
	pub sounded_row: i32,
	/// 0x7c04
	pub keeps_art: u8,
}

impl DomesticAdvisor {
	pub const SIZE: u32 = 0x7c08;
}

impl WindowClass for DomesticAdvisor {
	const CLASS: ClassId = ClassId::DomesticAdvisor;
	fn zeroed(windows: &mut Windows, es: &mut EngineState) -> Self {
		let scroll_bar = windows.make::<ScrollBar>(es);
		let arrows = std::array::from_fn(|_| windows.make::<FlatButton>(es));
		let close_button = windows.make::<FlatButton>(es);
		Self {
			advisor: AdvisorChild::zeroed(windows, es),
			labels: [FixedString::new(); 55],
			row_boxes: [UiRect::default(); 9],
			order_boxes: [UiRect::default(); 9],
			row_font: None,
			fonts: std::array::from_fn(|_| Held(es.fonts.insert(Font::default()))),
			tip_row: 0,
			tip_box: UiRect::default(),
			tip_citizen: 0,
			unused_tip_text: FixedString::new(),
			before_city_list: [0; 0x401c - 0x4014],
			first_city: 0,
			city_count: 0,
			regions: Spot::default(),
			city_ids: [0; 512],
			science_box: UiRect::default(),
			luxury_box: UiRect::default(),
			government_box: UiRect::default(),
			mobilize_box: UiRect::default(),
			before_dragging: [0; 0x44d8 - 0x44c0],
			dragging: [0; 2],
			tips_shown: [0; 8],
			before_sort: [0; 2],
			ascending: [0; 15],
			sorted_ascending: [0; 15],
			column: 0,
			sorted_column: 0,
			cursor_set: 0,
			cursor_padding: [0; 3],
			hovered_column: 0,
			hovered_order: 0,
			panel_sprite: Held(es.sprites.insert(Sprite::default())),
			button_art: [None; 3],
			scroll_bar,
			arrow_boxes: [UiRect::default(); 4],
			science_track: UiRect::default(),
			luxury_track: UiRect::default(),
			minus_art: None,
			plus_art: None,
			arrows,
			close_button,
			panel_highlighted: [0; 2],
			panel_padding: [0; 2],
			hovered_panel: 0,
			hovered_row: 0,
			sounded_row: 0,
			keeps_art: 0,
		}
	}
	fn embedded(&self, out: &mut Vec<WindowId>) {
		self.advisor.embedded(out);
		out.push(self.scroll_bar.id);
		out.extend(self.arrows.iter().map(|button| button.id));
		out.push(self.close_button.id);
	}
	fn dropped(&self, es: &mut EngineState) {
		self.advisor.dropped(es);
		for font in self.fonts {
			es.fonts.remove(font.0);
		}
		es.sprites.remove(self.panel_sprite.0);
	}
}
