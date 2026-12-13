//! The text field (the edit field, constructor 0x00623700, 0x19a4 bytes):
//! a form with a vertical scroll bar for its lines, its text in a buffer
//! of the heap that its limit's setter makes (its limit and a byte), its
//! colours and frame, and its caret and selection as offsets into its
//! text.

use civ3_base::Fields;
use civ3_engine::regions::WindowId;
use civ3_engine::state::EngineState;
use civ3_engine::timer::EngineTimer;

use crate::engine::form::GraphicWindow;
use crate::scroll_bar::ScrollBar;
use crate::windows::{ClassId, Embedded, WindowClass, Windows};

/// `EditBox` (vtable edit_box_vtable, 0x00667188; its surface's
/// edit_box_surface_vtable, 0x00667170).
#[derive(Fields, Clone, Debug)]
#[save(none)]
pub struct EditBox {
	#[hash(skip)]
	pub form: GraphicWindow,
	/// 0x0574
	#[hash(skip)]
	pub scroll_bar: Embedded<ScrollBar>,
	/// 0x1934, the buffer of the heap of its limit and a byte, whose text
	/// ends at its first NUL, or null for a field without one
	#[hash(skip)]
	pub text: Option<Vec<u8>>,
	/// 0x1938, whether its text or caret changed since it was painted,
	/// which its paint clears: it scrolls the caret's line into view only
	/// then
	pub changed: i32,
	/// 0x193c, the most characters it takes
	pub length: u32,
	/// 0x1940, a field of one line's first character shown
	pub first_shown: i32,
	/// 0x1944
	pub background: i32,
	/// 0x1948, the colours of the selection's text and of its background,
	/// -1 for the background's and the text's
	pub selected_text: i32,
	/// 0x194c
	pub selected_background: i32,
	/// 0x1950
	pub frame_light: i32,
	/// 0x1954
	pub frame_dark: i32,
	/// 0x1958
	pub frame_width: i32,
	/// 0x195c, between its frame and its text
	pub padding: i32,
	/// 0x1960, the last key's modifiers: 1 Shift, 2 Ctrl
	pub modifiers: u32,
	/// 0x1964, EditBox's flags
	pub flags: u32,
	/// 0x1968, where the selection starts, the caret where there is none
	pub selection: i32,
	/// 0x196c, the text's length as its text is set
	pub caret: i32,
	/// 0x1970, whether the blinking caret is shown
	pub blink: i32,
	/// 0x1974, which blinks the caret
	pub blink_timer: EngineTimer,
}

impl EditBox {
	pub const SIZE: u32 = 0x19a4;
	/// Its slot of its refresh.
	pub const REDRAW: u32 = 0x124;

	// EditBox::Flag
	/// Tab from its parent's last control goes on in the parent's own
	/// parent (the text field group's fields).
	pub const TAB_OUT: u32 = 0x1;
	/// Its text is shown as asterisks.
	pub const MASKED: u32 = 0x2;

	// EditBox::Modifier
	pub const SHIFT: u32 = 0x1;
	pub const CONTROL: u32 = 0x2;

	/// The offset of the blink timer in the window, by which the event sink
	/// finds it.
	pub const BLINK_TIMER_AT: u32 = 0x1974;

	/// Its text up to its NUL, empty for a field without a buffer.
	pub fn text_bytes(&self) -> &[u8] {
		match &self.text {
			Some(buffer) => {
				let end = buffer.iter().position(|&b| b == 0).unwrap_or(buffer.len());
				&buffer[..end]
			}
			None => &[],
		}
	}

	/// The length of its text (strlen).
	pub fn text_len(&self) -> usize {
		self.text_bytes().len()
	}
}

impl WindowClass for EditBox {
	const CLASS: ClassId = ClassId::EditBox;
	fn zeroed(windows: &mut Windows, es: &mut EngineState) -> Self {
		let scroll_bar = windows.make::<ScrollBar>(es);
		Self {
			form: GraphicWindow::zeroed(windows, es),
			scroll_bar,
			text: None,
			changed: 0,
			length: 0,
			first_shown: 0,
			background: 0,
			selected_text: 0,
			selected_background: 0,
			frame_light: 0,
			frame_dark: 0,
			frame_width: 0,
			padding: 0,
			modifiers: 0,
			flags: 0,
			selection: 0,
			caret: 0,
			blink: 0,
			blink_timer: EngineTimer::default(),
		}
	}
	fn embedded(&self, out: &mut Vec<WindowId>) {
		self.form.embedded(out);
		out.push(self.scroll_bar.id);
	}
	fn dropped(&self, es: &mut EngineState) {
		self.form.dropped(es);
	}
}
