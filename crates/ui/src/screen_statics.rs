//! The screens' static windows' classes: the finances advisor, a
//! tile's info box and the main map's context menu.

use civ3_engine::regions::WindowId;
use civ3_engine::state::EngineState;

use civ3_engine::flc::Sprite;

use crate::context_menu::PullDown;
use crate::controls::FlatButton;
use crate::engine::form::GraphicWindow;
use crate::windows::{ClassId, Embedded, Held, WindowClass, Windows};

/// `FinancesWin` (vtable finances_advisor_vtable, 0x0066c768; its
/// surface's finances_advisor_part_vtable, 0x0066c754), 0x5ac bytes: a form of
/// the advisors' slots that the start-up makes and the exit ends, never
/// shown. Its destructor (0x0052bcf0) is its sprite's and its form's.
#[derive(Clone, Debug)]
pub struct FinancesAdvisor {
	pub form: GraphicWindow,
	/// 0x574
	pub pad0: [u8; 0xc],
	/// 0x580
	pub sprite: Held<Sprite>,
}

/// `TileStatsWin` (vtable tile_stats_window_vtable, 0x0066f5c8): the info box
/// of a tile (open_tile_info), its picture and its close button. Its
/// destructor (0x005aa780) is its members' and its form's.
#[derive(Clone, Debug)]
pub struct TileStatsWindow {
	pub form: GraphicWindow,
	/// 0x574, art\TileStatsWindow.pcx's picture
	pub background: Held<Sprite>,
	/// 0x5a0
	pub close_button: Embedded<FlatButton>,
}

/// `Civ3PullDown` (vtable civ3_pull_down_vtable, 0x0066b240;
/// its surface's civ3_pull_down_part_vtable): the main map's context
/// menu, which pages its items. Its destructor (0x004d7a70) is the menu's.
#[derive(Clone, Debug, Default)]
pub struct Civ3PullDown {
	pub context_menu: PullDown,
	/// The menu's paging state (right_click_menu_scroll)
	pub scroll: crate::context_menu::RightClickScroll,
}

impl WindowClass for Civ3PullDown {
	const CLASS: ClassId = ClassId::Civ3PullDown;
	fn zeroed(windows: &mut Windows, es: &mut EngineState) -> Self {
		Self {
			context_menu: PullDown::zeroed(windows, es),
			..Self::default()
		}
	}
	fn embedded(&self, out: &mut Vec<WindowId>) {
		self.context_menu.embedded(out);
	}
	fn dropped(&self, es: &mut EngineState) {
		self.context_menu.dropped(es);
	}
}

impl WindowClass for TileStatsWindow {
	const CLASS: ClassId = ClassId::TileStatsWindow;
	fn zeroed(windows: &mut Windows, es: &mut EngineState) -> Self {
		let form = GraphicWindow::zeroed(windows, es);
		let background = Held(es.sprites.insert(Sprite::default()));
		let close_button = windows.make::<FlatButton>(es);
		Self {
			form,
			background,
			close_button,
		}
	}
	fn embedded(&self, out: &mut Vec<WindowId>) {
		self.form.embedded(out);
		out.push(self.close_button.id);
	}
	fn dropped(&self, es: &mut EngineState) {
		self.form.dropped(es);
		es.sprites.remove(self.background.0);
	}
}

impl WindowClass for FinancesAdvisor {
	const CLASS: ClassId = ClassId::FinancesAdvisor;
	fn zeroed(windows: &mut Windows, es: &mut EngineState) -> Self {
		Self {
			form: GraphicWindow::zeroed(windows, es),
			pad0: [0; 0xc],
			sprite: Held(es.sprites.insert(Sprite::default())),
		}
	}
	fn embedded(&self, out: &mut Vec<WindowId>) {
		self.form.embedded(out);
	}
	fn dropped(&self, es: &mut EngineState) {
		self.form.dropped(es);
		es.sprites.remove(self.sprite.0);
	}
}
