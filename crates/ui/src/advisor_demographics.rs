//! The demographics screen (F11).

use civ3_base::{F32, Fields, FixedString};
use civ3_engine::flc::SpriteRef;
use civ3_engine::regions::WindowId;
use civ3_engine::state::EngineState;

use crate::controls::FlatButton;
use crate::engine::form::GraphicWindow;
use crate::windows::{ClassId, Embedded, WindowClass, Windows};

/// `civ3::Demographics` (vtable demographics_vtable, 0x0066bf10; its
/// surface's demographics_part_vtable, 0x0066bef8), 0x2630 bytes.
#[derive(Fields, Clone, Debug)]
#[save(none)]
pub struct Demographics {
	#[hash(skip)]
	pub form: GraphicWindow,
	/// 0x0574, of the heap
	#[hash(skip)]
	pub background: Option<SpriteRef>,
	/// 0x0578, Text\labels.txt #DEMO_WIN
	pub labels: [FixedString<0x104>; 25],
	/// 0x1edc, the top five cities' ids, or -1
	pub best_cities: [i32; 5],
	/// 0x1ef0
	pub values: [F32; 13],
	/// 0x1f24, or -1 where unranked
	pub ranks: [i32; 13],
	/// 0x1f58, the closing key to send on
	pub key_after: i32,
	/// 0x1f5c
	#[hash(skip)]
	pub exit: Embedded<FlatButton>,
}

impl Demographics {
	pub const SIZE: u32 = 0x2630;

	// Demographics::Label, the lines of #DEMO_WIN
	pub const TOP_CITIES: u32 = 0;
	pub const TITLE: u32 = 1;
	pub const STATISTICS: u32 = 2;
	pub const PERCENT: u32 = 15;
	pub const DOLLARS: u32 = 16;
	pub const MILLION: u32 = 17;
	pub const MEGATONS: u32 = 18;
	pub const SQUARE_MILES: u32 = 19;
	pub const TONS: u32 = 20;
	pub const YEARS: u32 = 21;
	pub const CHILDREN: u32 = 22;
	pub const PER_CAPITA: u32 = 23;
	pub const RANK: u32 = 24;

	pub const STATISTIC_COUNT: u32 = 13;
}

impl WindowClass for Demographics {
	const CLASS: ClassId = ClassId::Demographics;
	fn zeroed(windows: &mut Windows, es: &mut EngineState) -> Self {
		let exit = windows.make::<FlatButton>(es);
		Self {
			form: GraphicWindow::zeroed(windows, es),
			background: None,
			labels: [FixedString::new(); 25],
			best_cities: [0; 5],
			values: [F32::default(); 13],
			ranks: [0; 13],
			key_after: 0,
			exit,
		}
	}
	fn embedded(&self, out: &mut Vec<WindowId>) {
		self.form.embedded(out);
		out.push(self.exit.id);
	}
	fn dropped(&self, es: &mut EngineState) {
		self.form.dropped(es);
	}
}
