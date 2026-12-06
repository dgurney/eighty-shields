//! The engine's input routing: the bridges from the platform's events to
//! a window's key and pointer methods, which keep which window holds the
//! pressed button, and the window that takes the input.

use civ3_engine::audio::SoundProxy;
use civ3_engine::regions::{UiRect, WindowId};
use civ3_engine::timer::Word;
use civ3_engine::ui::map::regions::{
	rect_contains, region_map_at, region_map_at_rect, region_map_hover,
};

use crate::dispatch;
use crate::engine::form::{Form, Window};
use crate::engine::window::event_sink::{TimerAt, reset_timer};
use crate::map::regions::region_map_hide_tip;
use crate::state::UiCx;

mod source_literals {
	civ3_base::string!(pub str_mdebug = b"mdebug");
}

/// A window of flag 0x200 takes no double clicks.
const no_double_click: u32 = 0x200;

/// The window of a press: put at the top, given its parent's focus, and
/// kept as the one that holds the pointer (the alternate's if
/// `alternate`).
fn press(cx: &mut UiCx<'_>, window: WindowId, alternate: u32) {
	Window::register_window(cx, window);
	if let Some(parent) = cx.ui.windows.window(window).parent {
		dispatch::focus(cx, parent, Some(window));
	}
	let state = &mut cx.ui.ui_defaults;
	if alternate != 0 {
		state.secondary_hovered_window = Some(window);
		state.hovered_window = None;
	} else {
		state.hovered_window = Some(window);
		state.secondary_hovered_window = None;
	}
}

/// The window that held the pointer, which a release forgets; whether the
/// release at (x, y) is inside the client area of `window`, which held it.
fn released_inside(cx: &mut UiCx<'_>, window: WindowId, x: i32, y: i32) -> bool {
	let state = &mut cx.ui.ui_defaults;
	let holder = state.hovered_window.or(state.secondary_hovered_window);
	state.secondary_hovered_window = None;
	state.hovered_window = None;
	if holder != Some(window) {
		return false;
	}
	let w = cx.ui.windows.window(window);
	let r = UiRect {
		left: 0,
		top: 0,
		right: (w.area_right as u32 - w.area_left as u32) as i32,
		bottom: (w.area_bottom as u32 - w.area_top as u32) as i32,
	};
	rect_contains(x, y, &r)
}

/// A window's sound of an event, played where it has one.
pub(crate) fn notify(cx: &mut UiCx<'_>, id: WindowId, hook: usize) {
	if let Some(hook) = cx.ui.windows.window(id).event_hooks[hook] {
		SoundProxy::play(cx.es, hook);
	}
}

impl Window {
	/// A key's press or release, by `down`; a press is kept as the last
	/// key. The original first offers it to the older network layer's
	/// manager, which is never made.
	pub fn route_key(cx: &mut UiCx<'_>, id: WindowId, key: u32, down: u32) -> u32 {
		if down == 0 {
			return Window::key_up(cx, id, key);
		}
		cx.ui.window_last_key = key;
		Window::raw_key_down(cx, id, key)
	}
}

/// Whether the last `n` characters typed differ from `text`'s, read back
/// from the ring of the last ten.
pub fn key_sequence_differs(cx: &mut UiCx<'_>, text: &[u8], n: i32) -> u32 {
	let mut typed = cx.ui.typed_keys_cursor as i32;
	let mut n = n;
	while n > 0 {
		if cx.ui.typed_keys[typed as usize] != text[n as usize - 1] {
			return 1;
		}
		typed -= 1;
		if typed < 0 {
			typed = 9;
		}
		n -= 1;
	}
	0
}

impl Window {
	/// A character typed: kept in the ring of the last ten, where "mdebug"
	/// shows or hides the debug window; then offered to the scroll bars
	/// (their slot 0x8c, with the last key) and to the window's key
	/// dispatch.
	pub fn character(cx: &mut UiCx<'_>, id: WindowId, ch: u8) {
		let cursor = cx.ui.typed_keys_cursor as usize;
		cx.ui.typed_keys[cursor] = ch;
		if key_sequence_differs(cx, source_literals::str_mdebug.get(), 6) == 0 {
			let debug = cx.ui.debug_window.id;
			if Window::shown(cx, debug) != 0 {
				crate::controls::window::window_close(cx, debug);
			} else {
				crate::controls::window::window_open(cx, debug, 0);
			}
		}
		let next = cx.ui.typed_keys_cursor + 1;
		cx.ui.typed_keys_cursor = if next >= 10 { 0 } else { next };
		let signed_ch = ch as i8 as i32 as u32;
		let window = cx.ui.windows.window(id);
		for bar in [window.scroll_v, window.scroll_h] {
			if let Some(bar) = bar {
				let last = cx.ui.window_last_key as i32;
				if dispatch::key_down(cx, bar, signed_ch, last) != 0 {
					return;
				}
			}
		}
		let last = cx.ui.window_last_key;
		Window::dispatch_key_down(cx, id, signed_ch, last);
	}

	/// The pointer's move over the window (the body at 0x00605790 that this
	/// entry jumps to): a disabled window (flag 0x200000) or one in a modal
	/// loop's pause (style 8) ignores it. The alternate move goes to slot
	/// 0xa0; the primary one to the window's callback at +0x238, then the
	/// hit region's handler (slot 0x50, which the region's hover follows)
	/// or, where none takes it, slot 0x6c. Each notifies its hook.
	pub fn route_move(cx: &mut UiCx<'_>, id: WindowId, x: u32, y: u32, alternate: u32) {
		let w = cx.ui.windows.window(id);
		if w.flags & 0x200000 != 0 || w.style & 8 != 0 {
			return;
		}
		if alternate != 0 {
			dispatch::alternate_mouse_move(cx, id, x, y);
			notify(cx, id, 15);
			return;
		}
		cx.ui.ui_defaults.handling = Some(id);
		if let Some(callback) = cx.ui.windows.window(id).unknown_238 {
			match callback {}
		}
		let (mut detail_id, mut detail) = (x, y);
		let mut rect = UiRect::default();
		let mut handled = false;
		let hit = region_map_at_rect(
			&cx.ui.windows.window(id).regions,
			x as i32,
			y as i32,
			&mut detail_id,
			&mut detail,
			&mut rect,
		);
		if hit >= 0 {
			handled = dispatch::region_mouse_move(cx, id, detail_id, detail, &mut rect) != 0;
			let tick_object = TimerAt::Regions(id).tick_object(cx);
			region_map_hover(
				cx,
				|cx| &mut cx.ui.windows.window_mut(id).regions,
				|cx| {
					reset_timer(cx, TimerAt::Regions(id));
				},
				tick_object,
				Word::Window(id),
				detail_id as i32,
				detail as i32,
				Some(id),
			);
		} else {
			region_map_hide_tip(cx, id);
		}
		if !handled {
			dispatch::mouse_move(cx, id, x, y);
		}
		notify(cx, id, 2);
	}

	/// The left button pressed on the window (a double click first where
	/// `twice` and the window takes them). A form (slot 0x120, which the
	/// plain window's answers 0) gives a press on a hypertext link of the
	/// text drawn last on its surface to its handler of a link to a name
	/// (slot 0x164) or a number (0x160). A zero response consumes the press
	/// (0x00608b07).
	pub fn route_left_down(
		cx: &mut UiCx<'_>,
		id: WindowId,
		twice: u32,
		x: u32,
		y: u32,
		alternate: u32,
	) {
		press(cx, id, alternate);
		cx.ui.ui_defaults.left_pressed = 1;
		if twice != 0 && cx.ui.windows.window(id).flags & no_double_click == 0 {
			Window::dispatch_left_double_click(cx, id, x, y, alternate);
		}
		if dispatch::has_drawing_surface(cx, id) {
			let surface = &cx.ui.windows.part::<Form>(id).surface;
			let (mut index, mut unused) = (0, 0);
			if region_map_at(
				&surface.link_spots,
				x as i32,
				y as i32,
				&mut index,
				&mut unused,
			) >= 0
			{
				let i = index;
				let target = surface.link_targets[i as i32 as usize];
				let continue_click = if target == -1 {
					let name = surface.link_names[i as i32 as usize].clone();
					dispatch::follow_name_link(cx, id, i, name.as_deref().unwrap_or_default())
				} else {
					dispatch::follow_number_link(cx, id, i, target)
				};
				if continue_click == 0 {
					return;
				}
			}
		}
		Window::dispatch_left_down(cx, id, x, y, alternate);
	}

	/// The left button released: the window that held the pointer gets its
	/// release where it is inside its client area, and a shown window its
	/// slot's other release.
	pub fn route_left_up(cx: &mut UiCx<'_>, id: WindowId, x: u32, y: u32, alternate: u32) {
		if released_inside(cx, id, x as i32, y as i32) {
			Window::dispatch_left_up(cx, id, x, y, alternate);
		}
		if Window::shown(cx, id) != 0 {
			Window::dispatch_left_released(cx, id, x, y, alternate);
		}
	}

	/// The right button pressed, as the left's without the hit regions.
	pub fn route_right_down(
		cx: &mut UiCx<'_>,
		id: WindowId,
		twice: u32,
		x: u32,
		y: u32,
		alternate: u32,
	) {
		press(cx, id, alternate);
		cx.ui.ui_defaults.left_pressed = 0;
		if twice != 0 && cx.ui.windows.window(id).flags & no_double_click == 0 {
			Window::dispatch_right_double_click(cx, id, x, y, alternate);
		}
		Window::dispatch_right_down(cx, id, x, y, alternate);
	}

	/// The right button released: as the left's, with the other release
	/// always.
	pub fn route_right_up(cx: &mut UiCx<'_>, id: WindowId, x: u32, y: u32, alternate: u32) {
		if released_inside(cx, id, x as i32, y as i32) {
			Window::dispatch_right_up(cx, id, x, y, alternate);
		}
		Window::dispatch_right_released(cx, id, x, y, alternate);
	}
}

/// The window that takes the input: the modal window's (the running
/// popup's while one runs), else the one that holds it or the shown one;
/// kept at ui_defaults+0x74, and given as its drawing owner where that is
/// shown.
pub fn engine_input_target(cx: &mut UiCx<'_>) -> Option<WindowId> {
	let state = &cx.ui.ui_defaults;
	let mut target = state.modal_window;
	if target.is_some() {
		if let Some(running) = cx.ui.popup_running {
			target = Some(running);
		}
	} else {
		target = state.keyboard_focus.or(state.fallback_input);
	}
	cx.ui.ui_defaults.current_input_target = target;
	let target = target?;
	let owner = cx.ui.windows.window(target).routing_root?;
	(Window::shown(cx, owner) != 0).then_some(owner)
}
