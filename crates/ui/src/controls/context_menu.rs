//! A menu's items added, and the menu laid out and run at a place.

use civ3_engine::drawing::DrawingFont;
use civ3_engine::flc::SpriteRef;
use civ3_engine::regions::WindowId;

use crate::context_menu::{ContextMenu, KeyAt, MenuItem};
use crate::controls::window::{screen_height, screen_width, window_close};
use crate::dispatch;
use crate::engine::form::{Form, ModalPoll, SurfaceAt, Window};
use crate::engine::window::window_helpers::{surface_height, surface_width};
use crate::state::UiCx;

/// A font's line height: its baseline height and extra height, or its
/// line height where it has no extra.
pub(crate) fn line_height(font: &DrawingFont) -> i32 {
	if font.extra_height >= 0 {
		font.baseline_height + font.extra_height
	} else {
		font.line_height
	}
}

fn form_width(cx: &mut UiCx<'_>, id: WindowId) -> i32 {
	surface_width(cx, SurfaceAt::Form(id)) as i32
}

fn form_height(cx: &mut UiCx<'_>, id: WindowId) -> i32 {
	surface_height(cx, SurfaceAt::Form(id)) as i32
}

impl ContextMenu {
	/// An item of `id` and `text` ("text|shortcut", with '&' before its
	/// mnemonic letter) added, checked and with its icon where given:
	/// ContextMenu's error.
	pub fn add_item(
		cx: &mut UiCx<'_>,
		id: WindowId,
		item_id: i32,
		text: Option<&[u8]>,
		checked: bool,
		icon: Option<SpriteRef>,
	) -> i32 {
		let count = cx.ui.windows.part::<ContextMenu>(id).count;
		if count >= ContextMenu::CAPACITY {
			return ContextMenu::FULL;
		}
		let Some(text) = text else {
			return ContextMenu::BAD_ARGUMENT;
		};
		if item_id == -1 {
			return ContextMenu::BAD_ARGUMENT;
		}
		if ContextMenu::find(cx, id, item_id) != -1 {
			return ContextMenu::FULL;
		}
		let text = civ3_base::text::cstr::view(text);
		let menu = cx.ui.windows.part_mut::<ContextMenu>(id);
		let item = &mut menu.items[count as usize];
		item.id = item_id;
		item.marked = 0;
		if item.text.is_some() {
			return ContextMenu::SLOT_TAKEN;
		}
		// The text before '|' copied, then what follows it.
		let bar = text.iter().position(|&b| b == b'|');
		let source = &text[..bar.unwrap_or(text.len())];
		let mut output = Vec::with_capacity(source.len());
		item.key = None;
		// The '&' of the mnemonic taken out ("&&" stands for '&'; "& " is
		// kept as it is).
		let amp = source.iter().position(|&b| b == b'&');
		let after_amp = amp
			.and_then(|amp| source.get(amp + 1).copied())
			.unwrap_or(0);
		match amp {
			Some(amp) if after_amp != b' ' => {
				output.extend_from_slice(&source[..amp]);
				if after_amp != b'&' {
					item.key = Some(KeyAt(output.len() as u32));
				}
				output.extend_from_slice(&source[amp + 1..]);
			}
			_ => output.extend_from_slice(source),
		}
		item.text = Some(output);
		if let Some(bar) = bar {
			item.after_bar = Some(text[bar + 1..].to_vec());
		}
		item.flags = MenuItem::USED;
		menu.dirty = 1;
		ContextMenu::measure(cx, id, Some(text));
		let menu = cx.ui.windows.part_mut::<ContextMenu>(id);
		menu.rows += 1;
		menu.count += 1;
		let result = if checked {
			ContextMenu::check(cx, id, item_id)
		} else {
			ContextMenu::OK
		};
		if result == ContextMenu::OK && icon.is_some() {
			ContextMenu::set_state(cx, id, item_id, icon)
		} else {
			result
		}
	}

	/// A separator of `id` added: ContextMenu's error. The count stays one
	/// more where the id is -1 or no slot is free, as the original's.
	pub fn add_separator(cx: &mut UiCx<'_>, id: WindowId, item_id: i32) -> i32 {
		let menu = cx.ui.windows.part_mut::<ContextMenu>(id);
		menu.count += 1;
		if menu.count > ContextMenu::CAPACITY {
			menu.count -= 1;
			return ContextMenu::FULL;
		}
		if item_id == -1 {
			return ContextMenu::BAD_ARGUMENT;
		}
		if !menu.items.iter().any(|item| item.id == -1) {
			return ContextMenu::FULL;
		}
		let at = (menu.count - 1) as usize;
		let item = &mut menu.items[at];
		if item.text.is_some() {
			return ContextMenu::SLOT_TAKEN;
		}
		item.id = item_id;
		item.flags = MenuItem::USED;
		item.flags |= MenuItem::SEPARATOR;
		menu.dirty = 1;
		menu.rows += 1;
		ContextMenu::OK
	}

	/// The menu laid out where its items changed, placed at (x, y) (its
	/// right edge there for `FROM_RIGHT`) and kept on the screen, then run
	/// modally with `poll` (holding the input where it has no parent), then
	/// closed: its chosen item, or -1.
	pub fn run_at(
		cx: &mut UiCx<'_>,
		id: WindowId,
		mut x: i32,
		mut y: i32,
		poll: Option<ModalPoll>,
	) -> i32 {
		cx.ui.windows.part_mut::<ContextMenu>(id).poll = poll;
		if cx.ui.windows.part::<ContextMenu>(id).dirty != 0 {
			let margin = cx.ui.menu_margin;
			let border = cx.ui.menu_border;
			let menu = cx.ui.windows.part::<ContextMenu>(id);
			let mut width = menu.text_width + 2 * margin + 2 * border;
			let font = cx
				.ui
				.font_14
				.expect("the menus' font, which making a menu sets");
			let row = line_height(&cx.es.fonts[font]).max(menu.row_height);
			let height = menu.rows * row + 2 * border;
			if width != form_width(cx, id) || height != form_height(cx, id) {
				if width > 1 && width & 1 != 0 {
					width -= 1;
				}
				Form::resize(cx, id, width, height, 0, 0);
			}
			cx.ui.windows.part_mut::<ContextMenu>(id).dirty = 0;
		}
		cx.ui.windows.part_mut::<ContextMenu>(id).chosen = -1;
		if cx.ui.windows.part::<ContextMenu>(id).style & ContextMenu::FROM_RIGHT != 0 {
			x -= form_width(cx, id);
		}
		// The getters are called in the original's order, the form's
		// first.
		let too_wide = |cx: &mut UiCx<'_>, x: i32| {
			let w = form_width(cx, id);
			screen_width(cx) < x + w
		};
		let too_high = |cx: &mut UiCx<'_>, y: i32| {
			let h = form_height(cx, id);
			screen_height(cx) < y + h
		};
		if cx.ui.windows.window(id).parent.is_none() {
			x += 1;
			y += 1;
			if too_wide(cx, x) {
				x -= form_width(cx, id);
			}
			if too_high(cx, y) {
				y -= form_height(cx, id);
			}
			x = x.max(0);
			y = y.max(0);
		} else {
			x = x.max(0);
			y = y.max(0);
			if too_wide(cx, x) {
				let screen = screen_width(cx);
				x = screen - form_width(cx, id);
			}
			if too_high(cx, y) {
				let screen = screen_height(cx);
				y = screen - form_height(cx, id);
			}
		}
		cx.ui.menu_hover = [0, 0];
		Window::r#move(cx, id, x as u32, y as u32);
		let own = cx.ui.windows.window(id).parent.is_none();
		if own && cx.ui.ui_defaults.input_holder.is_none() {
			cx.ui.ui_defaults.input_holder = Some(id);
			cx.ui.ui_defaults.secondary_input_holder = None;
		}
		cx.ui.menu_open = Some(id);
		dispatch::run(cx, id, 1, poll, None);
		cx.ui.menu_open = None;
		if own {
			if cx.ui.ui_defaults.input_holder == Some(id) {
				cx.ui.ui_defaults.input_holder = None;
				dispatch::released(cx, id);
			}
			if cx.ui.ui_defaults.secondary_input_holder == Some(id) {
				cx.ui.ui_defaults.secondary_input_holder = None;
			}
		}
		window_close(cx, id);
		cx.ui.windows.part::<ContextMenu>(id).chosen
	}
}
