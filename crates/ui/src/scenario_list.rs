//! The scenario list, the screen that Civ-Content's "Load Scenario" and
//! Conquests! open, which lists the scenario files that the folders hold,
//! and the search of Conquests!' folder for a campaign's file that the
//! Campaigns screen's Next button plays.
//!
//! The files are kept in three static name lists (`scenario_list_biq`,
//! `_bix` and `_bic`), whose items are a file's name, a dword and a tag:
//! "BICQ" for the current folder, "BICX" for Play the World's and "BIC "
//! for Civilization III's, the magic of each game's own scenarios. Each
//! node has an id, the place of its file in the order the folders were
//! listed in, which the screen's list box shows them by.

use civ3_base::{Fields, FixedString};
use civ3_engine::frame::SurfaceFrame;
use civ3_engine::pcx::Buffer;
use civ3_engine::regions::WindowId;
use civ3_engine::state::EngineState;

use crate::controls::FlatButton;
use crate::engine::form::GraphicWindow;
use crate::list_box::ListBox;
use crate::windows::{ClassId, Embedded, Held, WindowClass, Windows};

/// The tags of the items: the magic of the game whose folder had the file.
/// "BICQ"
pub const TAG_CONQUESTS: u32 = 0x51434942;
/// "BICX"
pub const TAG_PTW: u32 = 0x58434942;
/// "BIC "
pub const TAG_CIV3: u32 = 0x20434942;

/// `FScenarioWin` (vtable scenario_screen_vtable, 0x0066eab0; its
/// surface's scenario_screen_part_vtable, 0x0066ea98), 0x290c bytes, which
/// 0x0059cc90 constructs on the stack of whoever opens it, with
/// `scenarios`.
#[derive(Fields, Clone, Debug)]
#[save(none)]
pub struct ScenarioScreen {
	#[hash(skip)]
	pub form: GraphicWindow,
	/// 0x0574, the list box's frame: the corners, the edges, the middle and
	/// its key 7
	#[hash(skip)]
	pub frame: Held<SurfaceFrame>,
	/// 0x059c, the chosen scenario's map's picture
	#[hash(skip)]
	pub preview: Held<Buffer>,
	/// 0x0854, the chosen scenario's file
	pub path: FixedString<0x104>,
	/// 0x0958, SCENARIO_WINDOW_LABELS
	pub labels: [FixedString<0x104>; 11],
	/// 0x1484, 1 once the chosen file has loaded for its description, 2 with
	/// its map's picture
	pub previewed: i32,
	/// 0x1488
	#[hash(skip)]
	pub close_button: Embedded<FlatButton>,
	/// 0x1b5c
	#[hash(skip)]
	pub ok_button: Embedded<FlatButton>,
	/// 0x2230
	#[hash(skip)]
	pub list: Embedded<ListBox>,
	/// 0x2908, 0 for Conquests!' folder, else the Scenarios folders
	pub scenarios: i32,
}

impl ScenarioScreen {
	pub const SIZE: u32 = 0x290c;
	/// Its window's notices.
	pub const REDRAW: u32 = 0x124;
	pub const SHOW: u32 = 0x128;
}

impl WindowClass for ScenarioScreen {
	const CLASS: ClassId = ClassId::ScenarioScreen;
	fn zeroed(windows: &mut Windows, es: &mut EngineState) -> Self {
		let close_button = windows.make::<FlatButton>(es);
		let ok_button = windows.make::<FlatButton>(es);
		let list = windows.make::<ListBox>(es);
		Self {
			form: GraphicWindow::zeroed(windows, es),
			frame: Held(es.surface_frames.insert(SurfaceFrame::default())),
			preview: Held(es.surfaces.insert(Buffer::default())),
			path: FixedString::new(),
			labels: [FixedString::new(); 11],
			previewed: 0,
			close_button,
			ok_button,
			list,
			scenarios: 0,
		}
	}
	fn embedded(&self, out: &mut Vec<WindowId>) {
		self.form.embedded(out);
		out.push(self.close_button.id);
		out.push(self.ok_button.id);
		out.push(self.list.id);
	}
	fn dropped(&self, es: &mut EngineState) {
		self.form.dropped(es);
		es.surface_frames.remove(self.frame.0);
		es.surfaces.remove(self.preview.0);
	}
}
