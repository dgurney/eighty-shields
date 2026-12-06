//! The screens' static windows' classes: the advisors' unused form, a
//! tile's info box and the main map's context menu.

use civ3_engine::regions::WindowId;
use civ3_engine::state::EngineState;

use civ3_engine::flc::Sprite;

use crate::context_menu::ContextMenu;
use crate::controls::Button;
use crate::engine::form::Form;
use crate::windows::{ClassId, Embedded, Held, WindowClass, Windows};

/// `civ3::ui::UnusedForm` (vtable unused_form_vtable, 0x0066c768; its
/// surface's unused_form_part_vtable, 0x0066c754), 0x5ac bytes: a form of
/// the advisors' slots that the start-up makes and the exit ends, never
/// shown. Its destructor (0x0052bcf0) is its sprite's and its form's.
#[derive(Clone, Debug)]
pub struct UnusedForm {
	pub form: Form,
	/// 0x574
	pub pad0: [u8; 0xc],
	/// 0x580
	pub sprite: Held<Sprite>,
}

/// `civ3::ui::TileInfo` (vtable tile_info_vtable, 0x0066f5c8): the info box
/// of a tile (open_tile_info), its picture and its close button. Its
/// destructor (0x005aa780) is its members' and its form's.
#[derive(Clone, Debug)]
pub struct TileInfo {
	pub form: Form,
	/// 0x574, art\TileInfo.pcx's picture
	pub background: Held<Sprite>,
	/// 0x5a0
	pub close_button: Embedded<Button>,
}

/// `civ3::ui::RightClickMenu` (vtable right_click_menu_vtable, 0x0066b240;
/// its surface's right_click_menu_part_vtable): the main map's context
/// menu, which pages its items. Its destructor (0x004d7a70) is the menu's.
#[derive(Clone, Debug, Default)]
pub struct RightClickMenu {
	pub context_menu: ContextMenu,
	/// The menu's paging state (right_click_menu_scroll)
	pub scroll: crate::context_menu::RightClickScroll,
}

impl WindowClass for RightClickMenu {
	const CLASS: ClassId = ClassId::RightClickMenu;
	fn zeroed(windows: &mut Windows, es: &mut EngineState) -> Self {
		Self {
			context_menu: ContextMenu::zeroed(windows, es),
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

impl WindowClass for TileInfo {
	const CLASS: ClassId = ClassId::TileInfo;
	fn zeroed(windows: &mut Windows, es: &mut EngineState) -> Self {
		let form = Form::zeroed(windows, es);
		let background = Held(es.sprites.insert(Sprite::default()));
		let close_button = windows.make::<Button>(es);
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

impl WindowClass for UnusedForm {
	const CLASS: ClassId = ClassId::UnusedForm;
	fn zeroed(windows: &mut Windows, es: &mut EngineState) -> Self {
		Self {
			form: Form::zeroed(windows, es),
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
