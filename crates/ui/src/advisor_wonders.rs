//! The wonders screen (F7, the global wonders_screen), a form with a page
//! of six rows of wonders built or being built, by a scroll bar.

use civ3_base::{Fields, FixedString};
use civ3_engine::flc::Sprite;
use civ3_engine::regions::{UiRect, WindowId};
use civ3_engine::state::EngineState;

use crate::controls::Button;
use crate::engine::form::Form;
use crate::scroll_bar::ScrollBar;
use crate::windows::{ClassId, Embedded, Held, WindowClass, Windows};

/// `civ3::ui::WondersScreen` (vtable wonders_screen_vtable, 0x0066ff98; its
/// surface's wonders_screen_part_vtable, 0x0066ff80), 0x2628 bytes.
#[derive(Fields, Clone, Debug)]
#[save(none)]
pub struct WondersScreen {
	#[hash(skip)]
	pub form: Form,
	/// 0x0574
	#[hash(skip)]
	pub background: Held<Sprite>,
	/// 0x05a0, a row's box
	#[hash(skip)]
	pub row_back: Held<Sprite>,
	/// 0x05cc, the box's overlay
	#[hash(skip)]
	pub row_front: Held<Sprite>,
	/// 0x05f8
	#[hash(skip)]
	pub scroll: Embedded<ScrollBar>,
	/// 0x19b8, the page's rows, two across and three down
	pub boxes: [UiRect; 6],
	/// 0x1a18, #WONDER_WIN
	pub labels: [FixedString<0x104>; 5],
	/// 0x1f2c, the first row of two shown
	pub top: i32,
	/// 0x1f30, the rows counted
	pub count: i32,
	/// 0x1f34, the wonder of each row shown, or -1
	pub shown: [i32; 6],
	/// 0x1f4c, a key to post once it closes
	pub kept_key: u32,
	/// 0x1f50, whether it shows the hand cursor
	pub hand: u8,
	/// 0x1f54
	#[hash(skip)]
	pub close_button: Embedded<Button>,
}

impl WondersScreen {
	pub const size: u32 = 0x2628;
}

impl WindowClass for WondersScreen {
	const CLASS: ClassId = ClassId::WondersScreen;
	fn zeroed(windows: &mut Windows, es: &mut EngineState) -> Self {
		let scroll = windows.make::<ScrollBar>(es);
		let close_button = windows.make::<Button>(es);
		let mut sprite = || Held(es.sprites.insert(Sprite::default()));
		let (background, row_back, row_front) = (sprite(), sprite(), sprite());
		Self {
			form: Form::zeroed(windows, es),
			background,
			row_back,
			row_front,
			scroll,
			boxes: [UiRect::default(); 6],
			labels: [FixedString::new(); 5],
			top: 0,
			count: 0,
			shown: [0; 6],
			kept_key: 0,
			hand: 0,
			close_button,
		}
	}
	fn embedded(&self, out: &mut Vec<WindowId>) {
		self.form.embedded(out);
		out.push(self.scroll.id);
		out.push(self.close_button.id);
	}
	fn dropped(&self, es: &mut EngineState) {
		self.form.dropped(es);
		for sprite in [self.background, self.row_back, self.row_front] {
			es.sprites.remove(sprite.0);
		}
	}
}

#[cfg(test)]
mod tests {
	use super::*;
	use civ3_base::layout::OriginalLayout;

	#[test]
	fn layout() {
		assert_eq!(WondersScreen::LAYOUT.size, WondersScreen::size);
		for (path, at) in [
			("background", 0x574),
			("row_back", 0x5a0),
			("row_front", 0x5cc),
			("scroll", 0x5f8),
			("boxes", 0x19b8),
			("labels", 0x1a18),
			("top", 0x1f2c),
			("count", 0x1f30),
			("shown", 0x1f34),
			("kept_key", 0x1f4c),
			("hand", 0x1f50),
			("close_button", 0x1f54),
		] {
			assert_eq!(
				civ3_base::layout::offset_of(&WondersScreen::LAYOUT, path),
				at,
				"{path}"
			);
		}
	}
}
