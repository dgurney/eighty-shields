//! The edit field's input: its characters, with the clipboard's copy, cut
//! and paste; its keys, which move the caret and delete; the mouse's press,
//! release and moves; and the two helpers they share, whether the caret
//! fits a field of one line and the offset under a point. The clipboard and
//! the keyboard's state come from the platform.
//!
//! The field's text is its buffer of its limit and a byte, a C string in
//! it; offsets into it stand for the original's pointers.

use civ3_engine::pcx::Surface;
use civ3_engine::regions::WindowId;

use crate::dispatch;
use crate::edit_field::{self as ef};
use crate::engine::form::Window;
use crate::engine::text::text_markup::SurfaceTextMarkup;
use crate::scroll_bar::ScrollBar;
use crate::state::UiCx;
use crate::text_field::TextField;

/// The length of the C string at `at` in the buffer.
fn length_at(buffer: &[u8], at: usize) -> usize {
	buffer[at..]
		.iter()
		.position(|&b| b == 0)
		.unwrap_or(buffer.len() - at)
}

/// The C runtime's memmove of the string at `from` and its NUL to `to`,
/// within the buffer.
fn move_string(buffer: &mut [u8], to: usize, from: usize) {
	let n = length_at(buffer, from) + 1;
	buffer.copy_within(from..from + n, to);
}

fn buffer<'a>(cx: &'a UiCx<'_>, id: WindowId) -> &'a Vec<u8> {
	cx.ui
		.windows
		.part::<TextField>(id)
		.text
		.as_ref()
		.expect("a field that takes input has its text's buffer")
}

fn buffer_mut<'a>(cx: &'a mut UiCx<'_>, id: WindowId) -> &'a mut Vec<u8> {
	cx.ui
		.windows
		.part_mut::<TextField>(id)
		.text
		.as_mut()
		.expect("a field that takes input has its text's buffer")
}

fn field<'a>(cx: &'a UiCx<'_>, id: WindowId) -> &'a TextField {
	cx.ui.windows.part::<TextField>(id)
}

fn field_mut<'a>(cx: &'a mut UiCx<'_>, id: WindowId) -> &'a mut TextField {
	cx.ui.windows.part_mut::<TextField>(id)
}

fn redraw(cx: &mut UiCx<'_>, id: WindowId) {
	dispatch::refresh(cx, id);
}

/// A refused edit: the original's MessageBeep(0), a sound the remaster
/// leaves out, then 1.
fn beep() -> i32 {
	1
}

/// The selection deleted, the text from its end moved to its start; the
/// caret where the selection started, plus `lead`.
fn delete_selection(cx: &mut UiCx<'_>, id: WindowId, lead: i32) {
	let (anchor, caret) = (field(cx, id).selection, field(cx, id).caret);
	let text = buffer_mut(cx, id);
	if anchor < caret {
		move_string(text, anchor as usize, caret as usize);
		field_mut(cx, id).caret = anchor + lead;
	} else {
		move_string(text, caret as usize, anchor as usize);
		field_mut(cx, id).caret = caret + lead;
	}
}

/// A field of one line scrolled until its caret fits.
fn scroll_to_caret(cx: &mut UiCx<'_>, id: WindowId) {
	while !TextField::caret_fits(cx, id) {
		field_mut(cx, id).first_shown += 1;
	}
}

/// The characters of the numeric keypad's keys (VK_MULTIPLY to
/// VK_DIVIDE, but VK_SEPARATOR) for a key without a character, and its
/// digits' (VK_NUMPAD0 to VK_NUMPAD9).
fn keypad(key: u32) -> i32 {
	match key {
		0x6a => i32::from(b'*'),
		0x6b => i32::from(b'+'),
		0x6d => i32::from(b'-'),
		0x6e => i32::from(b'.'),
		0x6f => i32::from(b'/'),
		_ => {
			if (0x60..=0x69).contains(&(key as i32)) {
				key as i32 - 0x30
			} else {
				-1
			}
		}
	}
}

/// The keys' flags in the key's word above its virtual key.
const SHIFT_FLAG: u32 = 0x10000;
const CONTROL_FLAG: u32 = 0x20000;

/// The width of the first `n` characters of `text` on the field's
/// surface.
fn width(cx: &mut UiCx<'_>, id: WindowId, text: &[u8], n: i32) -> i32 {
	<Surface as SurfaceTextMarkup>::text_width_n(cx, ef::surface(id), text, n as u32) as i32
}

impl TextField {
	/// Whether its caret fits a field of one line (0x00625aa0): the width
	/// of its text (or its asterisks, from their start) from its first
	/// character shown to its caret is less than its jgl surface's less its
	/// padding each side.
	pub fn caret_fits(cx: &mut UiCx<'_>, id: WindowId) -> bool {
		let masked = ef::masked(cx, id);
		let room = ef::surface_width(cx, ef::surface(id));
		let f = field(cx, id);
		let (first_shown, caret, padding) = (f.first_shown, f.caret, f.padding);
		let from = if masked {
			ef::mask(cx, id)
		} else {
			ef::rest(buffer(cx, id), first_shown as usize).to_vec()
		};
		let width = width(cx, id, &from, caret - first_shown);
		width < room - 2 * padding
	}

	/// The offset of its text under (x, y) (0x00625bc0), the point kept
	/// inside its jgl surface, from the starts of its lines (or, given
	/// none, its own wrap's) and their count: in a field of one line, past
	/// its padding, the first character at least as wide as the point is,
	/// one less before the caret, or (left of the padding) one character
	/// less shown and the first; in one of several lines, the same along
	/// the line under the point (the line's start left of the padding), -1
	/// for none.
	pub fn hit(
		cx: &mut UiCx<'_>,
		id: WindowId,
		input_x: i32,
		input_y: i32,
		lines: Option<&[usize]>,
		input_count: i32,
	) -> i32 {
		let surface = ef::surface(id);
		let mut x = if input_x > 0 { input_x } else { 0 };
		if x >= ef::surface_width(cx, surface) - 1 {
			x = ef::surface_width(cx, surface) - 1;
		}
		let mut y = if input_y > 0 { input_y } else { 0 };
		if y >= ef::surface_height(cx, surface) - 1 {
			y = ef::surface_height(cx, surface) - 1;
		}
		let lines_shown = |cx: &mut UiCx<'_>| {
			let height = ef::surface_height(cx, surface);
			civ3_base::x86::checked_div(height, ef::line_height(cx, id), "TextField::hit")
		};
		// The first character at least as wide as the point is.
		let along = |cx: &mut UiCx<'_>, from: &[u8], x: i32| {
			let n = length_at(from, 0) as i32;
			let mut k = 0;
			while k < n {
				if width(cx, id, from, k) >= x {
					break;
				}
				k += 1;
			}
			k
		};
		if lines_shown(cx) < 1 || lines_shown(cx) <= 1 {
			let padding = field(cx, id).padding;
			if x < padding {
				let f = field_mut(cx, id);
				if f.first_shown != 0 {
					f.first_shown -= 1;
				}
				return f.first_shown;
			}
			x -= padding;
			let first_shown = field(cx, id).first_shown;
			let from = if ef::masked(cx, id) {
				ef::mask(cx, id)
			} else {
				ef::rest(buffer(cx, id), first_shown as usize).to_vec()
			};
			if from.first().copied().unwrap_or(0) == 0 {
				return 0;
			}
			let k = along(cx, &from, x);
			return if k < field(cx, id).caret {
				first_shown + k - 1
			} else {
				first_shown + k
			};
		}
		let mut count = input_count;
		let own;
		let lines = match lines {
			Some(lines) => lines,
			None => {
				let mut starts = Vec::new();
				TextField::wrap(cx, id, &mut starts, &mut count);
				own = starts;
				&own[..]
			}
		};
		let position = cx
			.ui
			.windows
			.part::<ScrollBar>(field(cx, id).scroll_bar.id)
			.position;
		let row =
			civ3_base::x86::checked_div(y, ef::line_height(cx, id), "TextField::hit") + position;
		if row >= count {
			return -1;
		}
		let start = lines[row as usize];
		let padding = field(cx, id).padding;
		if x < padding {
			return start as i32;
		}
		x -= padding;
		// A masked field's lines are its asterisks', one for each of its
		// text's characters, so their offsets are its text's.
		let from = if ef::masked(cx, id) {
			ef::mask(cx, id)
		} else {
			buffer(cx, id).clone()
		};
		along(cx, ef::rest(&from, start), x) + start as i32
	}

	/// `int32_t on_char(int32_t, uint32_t)`: a character (slot 0x8c,
	/// 0x00624b50; `ch`, or 0 for a key without one, and its key): in a
	/// field of one line, Ctrl+C and Ctrl+X copy the selection to the
	/// clipboard (X then deletes it) and Ctrl+V pastes the clipboard's text
	/// over it, up to the field's limit; else the character, or a key of
	/// the numeric keypad's, replaces the selection or goes in at the caret,
	/// below 255 characters and the limit. 1 for a key it takes, 0 for the
	/// control characters and the others.
	pub fn on_char(cx: &mut UiCx<'_>, id: WindowId, ch: i32, key: u32) -> i32 {
		let rows = ef::rows(cx, id, "edit_field_character");
		let mut key = key;
		let mut ch = ch;
		if rows <= 1 && key & CONTROL_FLAG != 0 {
			key &= !CONTROL_FLAG;
			if key == u32::from(b'C') || key == u32::from(b'X') {
				let (caret, selection) = (field(cx, id).caret, field(cx, id).selection);
				if caret == selection {
					return 1;
				}
				let first = caret.min(selection) as usize;
				let last = caret.max(selection) as usize;
				let selected = buffer(cx, id)[first..last].to_vec();
				if !civ3_window::clipboard::set(&selected) || key != u32::from(b'X') {
					return 1;
				}
				let text = buffer_mut(cx, id);
				if selection < caret {
					move_string(text, selection as usize, caret as usize);
					field_mut(cx, id).caret = selection;
				} else {
					move_string(text, caret as usize, selection as usize);
					field_mut(cx, id).selection = caret;
				}
				field_mut(cx, id).changed = 1;
				redraw(cx, id);
				return 1;
			}
			if key == u32::from(b'V') {
				// The clipboard always opens; its text is pasted where it
				// has some.
				if let Some(pasted) = civ3_window::clipboard::read() {
					let pasted = civ3_base::text::cstr::view(&pasted).to_vec();
					let (anchor, caret, limit) = (
						field(cx, id).selection,
						field(cx, id).caret,
						field(cx, id).length,
					);
					let text = buffer_mut(cx, id);
					// What follows the selection (or the caret), which the
					// paste goes before.
					let mut tail = Vec::new();
					let mut full = false;
					if anchor != caret {
						let from = anchor.max(caret) as usize;
						tail = text[from..from + length_at(text, from)].to_vec();
						text[anchor.min(caret) as usize] = 0;
					} else if length_at(text, 0) == limit as usize {
						// The original beeps here too (MessageBeep).
						full = true;
					} else {
						let from = caret as usize;
						tail = text[from..from + length_at(text, from)].to_vec();
						text[from] = 0;
					}
					if !full {
						// The runtime's strncat of each, up to the limit.
						let append = |text: &mut Vec<u8>, from: &[u8]| {
							let end = length_at(text, 0);
							let room = (limit as i32 - end as i32) as u32 as usize;
							let n = from.len().min(room);
							text[end..end + n].copy_from_slice(&from[..n]);
							text[end + n] = 0;
						};
						append(text, &pasted);
						append(text, &tail);
						let length = length_at(text, 0) as i32;
						let f = field_mut(cx, id);
						f.changed = 1;
						f.caret = length - tail.len() as i32;
						f.selection = f.caret;
					}
				}
				if field(cx, id).changed != 0 {
					redraw(cx, id);
				}
				return 1;
			}
		}
		if ch == 0 {
			ch = keypad(key);
			if ch < 0 {
				return 0;
			}
		} else if (0..0x20).contains(&ch) {
			return 0;
		}
		let f = field(cx, id);
		let (anchor, caret, limit) = (f.selection, f.caret, f.length);
		let length = length_at(buffer(cx, id), 0);
		if length == limit as usize && anchor == caret {
			return beep();
		}
		let text = buffer_mut(cx, id);
		if anchor != caret {
			let (from, to) = (anchor.min(caret) as usize, anchor.max(caret) as usize);
			text[from] = ch as u8;
			if to - from > 1 {
				move_string(text, from + 1, to);
			}
			let f = field_mut(cx, id);
			f.caret = from as i32 + 1;
			f.selection = from as i32 + 1;
		} else {
			if length == 0xff {
				return beep();
			}
			let at = caret as usize;
			if text[at] != 0 {
				move_string(text, at + 1, at);
			} else {
				text[at + 1] = 0;
			}
			text[at] = ch as u8;
			let f = field_mut(cx, id);
			f.caret += 1;
			f.selection += 1;
			if rows <= 1 {
				scroll_to_caret(cx, id);
			}
		}
		field_mut(cx, id).changed = 1;
		redraw(cx, id);
		1
	}

	/// `int32_t on_key(uint32_t)`: a key (slot 0x90, 0x006250f0; its
	/// virtual key, 0x10000 with Shift and 0x20000 with Ctrl, which it
	/// keeps as its modifiers): Backspace and Delete (without modifiers),
	/// Home and End, and the arrows (Ctrl+Left and Ctrl+Right by words,
	/// Shift keeping the selection's start; Up and Down in a field of
	/// several lines). 1 for a key it takes, 0 for the others, Tab and the
	/// numeric keypad's among them.
	pub fn on_key(cx: &mut UiCx<'_>, id: WindowId, key: u32) -> i32 {
		match key {
			9 | 0x6a | 0x6b | 0x6d | 0x6e | 0x6f => return 0,
			_ => {}
		}
		if (0x60..=0x69).contains(&(key as i32)) {
			return 0;
		}
		let rows = ef::rows(cx, id, "edit_field_key");
		let f = field_mut(cx, id);
		f.modifiers = 0;
		if key & SHIFT_FLAG != 0 {
			f.modifiers = TextField::SHIFT;
		}
		if key & CONTROL_FLAG != 0 {
			f.modifiers |= TextField::CONTROL;
		}
		let shift = f.modifiers & TextField::SHIFT != 0;
		let done = |cx: &mut UiCx<'_>, changed: bool| {
			if changed {
				field_mut(cx, id).changed = 1;
			}
			redraw(cx, id);
			1
		};
		let follow = |cx: &mut UiCx<'_>| {
			let f = field_mut(cx, id);
			if f.modifiers & TextField::SHIFT == 0 {
				f.selection = f.caret;
			}
		};
		let keep_shown = |cx: &mut UiCx<'_>| {
			let f = field_mut(cx, id);
			if rows <= 1 && f.caret < f.first_shown {
				f.first_shown = f.caret;
			}
		};
		match key & 0xffff {
			// Backspace
			8 => {
				if field(cx, id).modifiers != 0 {
					return beep();
				}
				if field(cx, id).selection != field(cx, id).caret {
					delete_selection(cx, id, 1);
				} else {
					let caret = field(cx, id).caret;
					if caret == 0 {
						return beep();
					}
					let text = buffer_mut(cx, id);
					let at = caret as usize;
					if text[at] != 0 {
						move_string(text, at - 1, at);
					} else {
						text[at - 1] = 0;
					}
				}
				let f = field_mut(cx, id);
				f.caret -= 1;
				f.selection = f.caret;
				keep_shown(cx);
				done(cx, true)
			}
			// End: a field of one line shows as much before it as fits.
			0x23 => {
				let n = length_at(buffer(cx, id), 0);
				let f = field_mut(cx, id);
				f.caret = n as i32;
				if !shift {
					f.selection = n as i32;
				}
				let mut from = n;
				while from > 0 {
					let room = ef::surface_width(cx, ef::surface(id));
					let rest = ef::c_string(buffer(cx, id), from).to_vec();
					let width = <Surface as SurfaceTextMarkup>::text_width(
						cx,
						ef::surface(id),
						Some(&rest),
					) as i32;
					if width >= room - 2 * field(cx, id).padding {
						break;
					}
					from -= 1;
				}
				if from != 0 {
					from += 1;
				}
				let maximum = cx
					.ui
					.windows
					.part::<ScrollBar>(field(cx, id).scroll_bar.id)
					.maximum;
				field_mut(cx, id).first_shown = if rows <= 1 { from as i32 } else { maximum };
				done(cx, true)
			}
			// Home
			0x24 => {
				let f = field_mut(cx, id);
				f.caret = 0;
				if !shift {
					f.selection = 0;
				}
				f.first_shown = 0;
				done(cx, false)
			}
			// Left, by a word with Ctrl
			0x25 => {
				let caret = field(cx, id).caret;
				if caret == 0 {
					if shift {
						return 1;
					}
					field_mut(cx, id).selection = 0;
					return done(cx, true);
				}
				let mut step = 1;
				if field(cx, id).modifiers & TextField::CONTROL != 0 {
					let text = buffer(cx, id);
					let at = caret as usize;
					if text[at - 1] != b' ' {
						let mut back = at - 1;
						while back > 0 && text[back] != b' ' {
							back -= 1;
						}
						step = (at - back) as i32;
					}
				}
				field_mut(cx, id).caret = caret - step;
				keep_shown(cx);
				follow(cx);
				done(cx, true)
			}
			// Right, by a word with Ctrl; past the end it adds a space.
			0x27 => {
				let mut step = 1;
				let caret = field(cx, id).caret as usize;
				let text = buffer(cx, id);
				if field(cx, id).modifiers & TextField::CONTROL != 0 && text[caret] != b' ' {
					let suffix = &text[caret..caret + length_at(text, caret)];
					step = match suffix.iter().position(|&b| b == b' ') {
						Some(space) => space as i32 + 1,
						None => suffix.len() as i32,
					};
				}
				let f = field_mut(cx, id);
				f.caret += step;
				if f.caret > f.length as i32 {
					f.caret = f.length as i32;
				}
				let (caret, limit) = (f.caret, f.length);
				// The character before the caret: with Ctrl at the start of
				// an empty text the caret stays at 0, where the original
				// reads the byte before the text's buffer; it takes none
				// here, so nothing is added.
				if caret > 0 {
					let length = length_at(buffer(cx, id), 0);
					let text = buffer_mut(cx, id);
					let before = caret as usize - 1;
					if text[before] == 0 {
						if length == limit as usize {
							return beep();
						}
						text[before] = b' ';
						text[caret as usize] = 0;
					}
				}
				if rows <= 1 {
					scroll_to_caret(cx, id);
				}
				follow(cx);
				done(cx, true)
			}
			// Up and Down: the offset a line above or below.
			0x26 | 0x28 => {
				if rows <= 1 {
					return 0;
				}
				let mut count = 0;
				let mut lines = Vec::new();
				TextField::wrap(cx, id, &mut lines, &mut count);
				let caret = field(cx, id).caret;
				let (mut x_at, mut y_at) = (0, 0);
				TextField::caret_point(cx, id, &lines, count, caret, &mut x_at, &mut y_at);
				let line_height = ef::line_height(cx, id);
				let y = y_at
					+ if key & 0xffff == 0x26 {
						-line_height
					} else {
						line_height
					};
				if y < 0 {
					return 1;
				}
				let at = TextField::hit(cx, id, x_at, y, Some(&lines), count);
				if at < 0 {
					return 1;
				}
				field_mut(cx, id).caret = at;
				follow(cx);
				done(cx, true)
			}
			// Delete
			0x2e => {
				if field(cx, id).modifiers != 0 {
					return beep();
				}
				if field(cx, id).selection != field(cx, id).caret {
					delete_selection(cx, id, 0);
				} else {
					let at = field(cx, id).caret as usize;
					let text = buffer_mut(cx, id);
					if text[at] == 0 {
						return beep();
					}
					move_string(text, at, at + 1);
				}
				let f = field_mut(cx, id);
				f.selection = f.caret;
				keep_shown(cx);
				done(cx, false)
			}
			_ => 0,
		}
	}

	/// The mouse's press (slot 0x78, 0x00625900; at x, y): the field holds
	/// the input where nothing does, and the caret goes to the point, the
	/// selection with it but with Shift held.
	pub fn press_at(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) {
		if cx.ui.ui_defaults.input_holder.is_none() {
			cx.ui.ui_defaults.input_holder = Some(id);
			cx.ui.ui_defaults.secondary_input_holder = None;
		}
		caret_to(cx, id, x, y);
		if !civ3_window::input::is_key_down(cx, civ3_window::input::key::SHIFT) {
			let f = field_mut(cx, id);
			f.selection = f.caret;
		}
		redraw(cx, id);
	}

	/// Its release (slot 0x7c, 0x00625970): the input let go where the
	/// field holds it (told with its slot 0x10), and the caret to the
	/// point.
	pub fn release_at(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) {
		if cx.ui.ui_defaults.input_holder == Some(id) {
			cx.ui.ui_defaults.input_holder = None;
			dispatch::released(cx, id);
		}
		if cx.ui.ui_defaults.secondary_input_holder == Some(id) {
			cx.ui.ui_defaults.secondary_input_holder = None;
		}
		caret_to(cx, id, x, y);
		redraw(cx, id);
	}

	/// The mouse's move while the field holds it (slot 0x6c, 0x006259e0):
	/// the caret to the point, and above or below the field its scroll bar
	/// (where shown) a line on.
	pub fn r#move(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) {
		let (input, input2) = (
			cx.ui.ui_defaults.input_holder,
			cx.ui.ui_defaults.secondary_input_holder,
		);
		if input != Some(id) && (input2 != Some(id) || input.is_none() || input2.is_none()) {
			return;
		}
		caret_to(cx, id, x, y);
		let scroll = field(cx, id).scroll_bar.id;
		if Window::shown(cx, scroll) != 0 {
			let first = cx.ui.windows.part::<ScrollBar>(scroll).position;
			if y < 0 && first != 0 {
				ScrollBar::set_position(cx, scroll, first - 1);
			} else if y > ef::surface_height(cx, ef::surface(id)) {
				let position = cx.ui.windows.part::<ScrollBar>(scroll).position;
				ScrollBar::set_position(cx, scroll, position + 1);
			}
		}
		redraw(cx, id);
	}
}

/// The caret to the offset under (x, y), where there is one.
fn caret_to(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) {
	let old = field(cx, id).caret;
	let caret = TextField::hit(cx, id, x, y, None, 1);
	field_mut(cx, id).caret = if caret < 0 { old } else { caret };
}
