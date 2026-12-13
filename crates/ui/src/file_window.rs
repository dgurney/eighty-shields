//! The Save and Load dialogs' form, which hosts the file browser
//! (constructor 0x004a0110).

use civ3_base::{Fields, FixedString};
use civ3_engine::regions::WindowId;
use civ3_engine::state::EngineState;

use crate::engine::form::GraphicWindow;
use crate::file_browser::FileWindow;
use crate::scroll_bar::ScrollBar;
use crate::windows::{ClassId, Embedded, WindowClass, Windows};

/// `AlphaSave` (vtable alpha_save_vtable, 0x00668c08; its
/// surface's alpha_save_surface_vtable, 0x00668bf4), 0x4ef0 bytes: its
/// title, its browser and its scroll bar.
#[derive(Fields, Clone, Debug)]
#[save(none)]
pub struct AlphaSave {
	#[hash(skip)]
	pub form: GraphicWindow,
	/// 0x0574
	pub title: FixedString<0x100>,
	/// 0x0674
	pub browser: FileWindow,
	/// 0x3b30
	#[hash(skip)]
	pub scroll_bar: Embedded<ScrollBar>,
}

impl AlphaSave {
	pub const SIZE: u32 = 0x4ef0;
}

impl WindowClass for AlphaSave {
	const CLASS: ClassId = ClassId::AlphaSave;
	fn zeroed(windows: &mut Windows, es: &mut EngineState) -> Self {
		let browser = FileWindow::zeroed(windows, es);
		let scroll_bar = windows.make::<ScrollBar>(es);
		Self {
			form: GraphicWindow::zeroed(windows, es),
			title: FixedString::new(),
			browser,
			scroll_bar,
		}
	}
	fn embedded(&self, out: &mut Vec<WindowId>) {
		self.form.embedded(out);
		self.browser.embedded(out);
		out.push(self.scroll_bar.id);
	}
	fn dropped(&self, es: &mut EngineState) {
		self.form.dropped(es);
	}
}
