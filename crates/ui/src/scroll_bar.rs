//! The engine's scroll bar, with its two arrow buttons, and its defaults.

use civ3_base::Fields;
use civ3_engine::flc::SpriteRef;
use civ3_engine::regions::{UiRect, WindowId};
use civ3_engine::state::EngineState;

use crate::controls::Button;
use crate::engine::form::Form;
use crate::windows::{ClassId, Embedded, WindowClass, Windows};

/// A scroll bar's callback of its value (0x13b8 and 0x13bc, cdecl (id,
/// value)): nothing sets one, so no callback can be one.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum ScrollBarCallback {}
civ3_base::pointer_layout!(ScrollBarCallback);

/// `civ3::ScrollBar` (vtable scroll_bar_vtable, 0x006660a8; its surface's
/// scroll_bar_part_vtable, 0x00666094), 0x13c0 bytes.
#[derive(Fields, Clone, Debug)]
#[save(none)]
pub struct ScrollBar {
	#[hash(skip)]
	pub form: Form,
	/// 0x574, the style's bits (1 a child window's background, 2 no
	/// arrows) over its background
	pub background: u32,
	/// 0x578
	pub id: i32,
	/// 0x57c, -1 without the inset
	pub border: i32,
	/// 0x580, sorted bounds
	pub minimum: i32,
	/// 0x584
	pub maximum: i32,
	/// 0x588, the caller gave descending bounds
	pub reversed: i32,
	/// 0x58c, the internal increasing position
	pub position: i32,
	/// 0x590
	pub arrow_repeat_interval: u32,
	/// 0x594
	pub arrow_repeats_per_second: u32,
	/// 0x598
	pub repeating: i32,
	/// 0x59c, -1 when no drag is pending
	pub drag: i32,
	/// 0x5a0, the Page Up/Down step, which the window's `scroll_v_page`
	/// and `scroll_h_page` set
	pub page: i32,
	/// 0x5a4
	pub repeat_direction: i32,
	/// 0x5a8
	pub initial_delay: i32,
	/// 0x5ac
	pub thumb: UiRect,
	/// 0x5bc
	pub repeat_delay: i32,
	/// 0x5c0
	pub button_size: i32,
	/// 0x5c4
	pub settings: [u32; 4],
	/// 0x5d4
	pub pointer_entered: u8,
	/// 0x5d8, the thumb's and the track's pictures, then the arrows' in
	/// threes
	#[hash(skip)]
	pub colors: [Option<SpriteRef>; 14],
	/// 0x610
	#[hash(skip)]
	pub first: Embedded<Button>,
	/// 0xce4
	#[hash(skip)]
	pub last: Embedded<Button>,
	/// 0x13b8, cdecl (id, value), or null
	#[hash(skip)]
	pub on_change: Option<ScrollBarCallback>,
	/// 0x13bc
	#[hash(skip)]
	pub on_drag: Option<ScrollBarCallback>,
}

impl ScrollBar {
	pub const size: u32 = 0x13c0;
}

impl WindowClass for ScrollBar {
	const CLASS: ClassId = ClassId::ScrollBar;
	fn zeroed(windows: &mut Windows, es: &mut EngineState) -> Self {
		let first = windows.make::<Button>(es);
		let last = windows.make::<Button>(es);
		Self {
			form: Form::zeroed(windows, es),
			background: 0,
			id: 0,
			border: 0,
			minimum: 0,
			maximum: 0,
			reversed: 0,
			position: 0,
			arrow_repeat_interval: 0,
			arrow_repeats_per_second: 0,
			repeating: 0,
			drag: 0,
			page: 0,
			repeat_direction: 0,
			initial_delay: 0,
			thumb: UiRect::default(),
			repeat_delay: 0,
			button_size: 0,
			settings: [0; 4],
			pointer_entered: 0,
			colors: [None; 14],
			first,
			last,
			on_change: None,
			on_drag: None,
		}
	}
	fn embedded(&self, out: &mut Vec<WindowId>) {
		self.form.embedded(out);
		out.push(self.first.id);
		out.push(self.last.id);
	}
	fn dropped(&self, es: &mut EngineState) {
		self.form.dropped(es);
	}
}

/// `civ3::ScrollBarImageDefaults` (the_scroll_bar_image_defaults), 0x2c
/// bytes of the image's data.
#[derive(Fields, Clone, Debug)]
#[save(none)]
pub struct ScrollBarImageDefaults {
	pub page: i32,
	pub arrow_repeats_per_second: u32,
	pub arrow_repeat_interval: u32,
	pub border: i32,
	pub maximum: i32,
	pub initial_delay: i32,
	pub repeat_delay: i32,
	/// 0x1c
	pub settings: [u32; 4],
}

impl Default for ScrollBarImageDefaults {
	/// The image's initial values.
	fn default() -> Self {
		Self {
			page: 2,
			arrow_repeats_per_second: 0xffffffff,
			arrow_repeat_interval: 250,
			border: -1,
			maximum: 100,
			initial_delay: 247,
			repeat_delay: 247,
			settings: [7, 2, 255, 248],
		}
	}
}

/// `civ3::ScrollBarLiveDefaults` (the_scroll_bar_live_defaults), of the
/// uninitialised data: the arrows', the thumb's and the track's pictures,
/// which `scroll_bar_defaults_large` and `_small` set.
#[derive(Fields, Clone, Debug, Default)]
#[save(none)]
pub struct ScrollBarLiveDefaults {
	pub background: u32,
	pub minimum: i32,
	#[hash(skip)]
	pub arrows: [Option<SpriteRef>; 12],
	#[hash(skip)]
	pub reserved: u32,
	#[hash(skip)]
	pub thumb: Option<SpriteRef>,
	#[hash(skip)]
	pub track: Option<SpriteRef>,
}

#[cfg(test)]
mod tests {
	use super::*;
	use civ3_base::layout::OriginalLayout;
	use civ3_base::original_offset;

	#[test]
	fn layouts() {
		assert_eq!(ScrollBar::LAYOUT.size, ScrollBar::size);
		for (path, at) in [
			("background", 0x574),
			("position", 0x58c),
			("page", 0x5a0),
			("thumb", 0x5ac),
			("repeat_delay", 0x5bc),
			("button_size", 0x5c0),
			("settings", 0x5c4),
			("pointer_entered", 0x5d4),
			("colors", 0x5d8),
			("first", 0x610),
			("last", 0xce4),
			("on_change", 0x13b8),
			("on_drag", 0x13bc),
		] {
			assert_eq!(
				civ3_base::layout::offset_of(&ScrollBar::LAYOUT, path),
				at,
				"{path}"
			);
		}
		assert_eq!(ScrollBarImageDefaults::LAYOUT.size, 0x2c);
		assert_eq!(original_offset!(ScrollBarImageDefaults, "settings"), 0x1c);
		assert_eq!(ScrollBarLiveDefaults::LAYOUT.size, 0x44);
	}
}
