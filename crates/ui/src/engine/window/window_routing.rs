//! The engine's input routing: the bridges from the platform's events to
//! a window's key and pointer methods, which keep which window holds the
//! pressed button, and the window that takes the input.

use crate::engine::auto_sound::event;
use civ3_engine::audio::SoundProxy;
use civ3_engine::regions::{UiRect, WindowId};
use civ3_engine::timer::Word;
use civ3_engine::ui::map::regions::{rect_contains, spot_check, spot_on_move};

use crate::dispatch;
use crate::engine::form::{GraphicWindow, Window};
use crate::engine::window::event_sink::{TimerAt, reset_timer};
use crate::map::regions::spot_hide_tip;
use crate::state::UiCx;

mod source_literals {
	pub const STR_MDEBUG: &[u8] = b"mdebug";
}

/// A window of flag 0x200 takes no double clicks.
const NO_DOUBLE_CLICK: u32 = 0x200;

/// The window of a press: put at the top, given its parent's focus, and
/// kept as the one that holds the pointer (the nonclient's if
/// `nonclient`).
fn press(cx: &mut UiCx<'_>, window: WindowId, nonclient: bool) {
	Window::register_window(cx, window);
	if let Some(parent) = cx.ui.windows.window(window).parent {
		dispatch::set_dialog_focus(cx, parent, Some(window));
	}
	let state = &mut cx.ui.window_system;
	if nonclient {
		state.nc_internal_capture = Some(window);
		state.internal_capture = None;
	} else {
		state.internal_capture = Some(window);
		state.nc_internal_capture = None;
	}
}

/// The window that held the pointer, which a release forgets; whether the
/// release at (x, y) is inside the client area of `window`, which held it.
fn released_inside(cx: &mut UiCx<'_>, window: WindowId, x: i32, y: i32) -> bool {
	let state = &mut cx.ui.window_system;
	let holder = state.internal_capture.or(state.nc_internal_capture);
	state.nc_internal_capture = None;
	state.internal_capture = None;
	if holder != Some(window) {
		return false;
	}
	let window_data = cx.ui.windows.window(window);
	let rect = UiRect {
		left: 0,
		top: 0,
		right: (window_data.area_right as u32 - window_data.area_left as u32) as i32,
		bottom: (window_data.area_bottom as u32 - window_data.area_top as u32) as i32,
	};
	rect_contains(x, y, &rect)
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
			return Window::key_up_event(cx, id, key);
		}
		cx.ui.window_last_key = key;
		Window::key_down_event(cx, id, key)
	}
}

/// Whether the last characters typed, as many as `text` has, differ from
/// it, read back from the ring of the last ten.
pub fn key_sequence_differs(cx: &UiCx<'_>, text: &[u8]) -> bool {
	let mut typed = cx.ui.typed_keys_cursor as usize;
	for &want in text.iter().rev() {
		if cx.ui.typed_keys[typed] != want {
			return true;
		}
		typed = typed.checked_sub(1).unwrap_or(9);
	}
	false
}

impl Window {
	/// A character typed: kept in the ring of the last ten, where "mdebug"
	/// shows or hides the debug window; then offered to the scroll bars
	/// (their slot 0x8c, with the last key) and to the window's key
	/// dispatch.
	pub fn character(cx: &mut UiCx<'_>, id: WindowId, ch: u8) {
		let cursor = cx.ui.typed_keys_cursor as usize;
		cx.ui.typed_keys[cursor] = ch;
		if !key_sequence_differs(cx, source_literals::STR_MDEBUG) {
			let debug = cx.ui.multi_debug.id;
			if Window::shown(cx, debug) != 0 {
				crate::controls::window::window_hide(cx, debug);
			} else {
				crate::controls::window::window_show(cx, debug, 0);
			}
		}
		let next = cx.ui.typed_keys_cursor + 1;
		cx.ui.typed_keys_cursor = if next >= 10 { 0 } else { next };
		let signed_ch = i32::from(ch as i8) as u32;
		let window = cx.ui.windows.window(id);
		for bar in [window.scroll_v, window.scroll_h].into_iter().flatten() {
			let last = cx.ui.window_last_key as i32;
			if dispatch::on_key_click(cx, bar, signed_ch, last) != 0 {
				return;
			}
		}
		let last = cx.ui.window_last_key;
		Window::key_click_event(cx, id, signed_ch, last);
	}

	/// The pointer's move over the window (the body at 0x00605790 that this
	/// entry jumps to): a disabled window (flag 0x200000) or one in a modal
	/// loop's pause (style 8) ignores it. The nonclient move goes to slot
	/// 0xa0; the primary one to the hit region's handler (slot 0x50, which
	/// the region's hover follows) or, where none takes it, slot 0x6c (the
	/// window's callback at +0x238, which would come first, is never set).
	/// Each notifies its hook.
	pub fn mouse_move_event(cx: &mut UiCx<'_>, id: WindowId, x: u32, y: u32, nonclient: u32) {
		let window = cx.ui.windows.window(id);
		if window.flags & 0x200000 != 0 || window.style & 8 != 0 {
			return;
		}
		if nonclient != 0 {
			dispatch::on_nc_mouse_move(cx, id);
			notify(cx, id, event::NC_MOUSE_MOVE);
			return;
		}
		cx.ui.window_system.event_window = Some(id);
		let hit = spot_check(&cx.ui.windows.window(id).regions, x as i32, y as i32);
		let handled = if let Some(hit) = hit {
			let handled = dispatch::on_spot_move(cx, id) != 0;
			let tick_object = TimerAt::Regions(id).tick_object(cx);
			spot_on_move(
				cx,
				|cx| &mut cx.ui.windows.window_mut(id).regions,
				|cx| {
					reset_timer(cx, TimerAt::Regions(id));
				},
				tick_object,
				Word::Window(id),
				hit.id as i32,
				hit.detail as i32,
				Some(id),
			);
			handled
		} else {
			spot_hide_tip(cx, id);
			false
		};
		if !handled {
			dispatch::on_mouse_move(cx, id, x, y);
		}
		notify(cx, id, event::MOUSE_MOVE);
	}

	pub(crate) fn follow_link(cx: &mut UiCx<'_>, id: WindowId, index: u32) -> u32 {
		let surface = &cx.ui.windows.part::<GraphicWindow>(id).surface;
		let target = surface.link_targets[index as usize];
		if target == -1 {
			let name = surface.link_names[index as usize].clone();
			dispatch::on_name_link_clicked(cx, id, index, name.as_deref().unwrap_or_default())
		} else {
			dispatch::on_number_link_clicked(cx, id, index, target)
		}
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
		nonclient: u32,
	) {
		let nonclient = nonclient != 0;
		press(cx, id, nonclient);
		cx.ui.window_system.internal_capture_which = 1;
		if twice != 0 && cx.ui.windows.window(id).flags & NO_DOUBLE_CLICK == 0 {
			Window::left_double_click_event(cx, id, x, y, nonclient);
		}
		if dispatch::is_graphic_window(cx, id) {
			let surface = &cx.ui.windows.part::<GraphicWindow>(id).surface;
			if let Some(hit) = spot_check(&surface.link_spots, x as i32, y as i32) {
				let continue_click = Window::follow_link(cx, id, hit.id);
				if continue_click == 0 {
					return;
				}
			}
		}
		Window::left_down_event(cx, id, x, y, nonclient);
	}

	/// The left button released: the window that held the pointer gets its
	/// release where it is inside its client area, and a shown window its
	/// slot's other release.
	pub fn route_left_up(cx: &mut UiCx<'_>, id: WindowId, x: u32, y: u32, nonclient: u32) {
		let nonclient = nonclient != 0;
		if released_inside(cx, id, x as i32, y as i32) {
			Window::left_click_event(cx, id, x, y, nonclient);
		}
		if Window::shown(cx, id) != 0 {
			Window::left_up_event(cx, id, x, y, nonclient);
		}
	}

	/// The right button pressed, as the left's without the hit regions.
	pub fn route_right_down(
		cx: &mut UiCx<'_>,
		id: WindowId,
		twice: u32,
		x: u32,
		y: u32,
		nonclient: u32,
	) {
		let nonclient = nonclient != 0;
		press(cx, id, nonclient);
		cx.ui.window_system.internal_capture_which = 0;
		if twice != 0 && cx.ui.windows.window(id).flags & NO_DOUBLE_CLICK == 0 {
			Window::right_double_click_event(cx, id, x, y, nonclient);
		}
		Window::right_down_event(cx, id, x, y, nonclient);
	}

	/// The right button released: as the left's, with the other release
	/// always.
	pub fn route_right_up(cx: &mut UiCx<'_>, id: WindowId, x: u32, y: u32, nonclient: u32) {
		let nonclient = nonclient != 0;
		if released_inside(cx, id, x as i32, y as i32) {
			Window::right_click_event(cx, id, x, y, nonclient);
		}
		Window::right_up_event(cx, id, x, y, nonclient);
	}
}

/// The window that takes the input: the modal window's (the running
/// popup's while one runs), else the one that holds it or the shown one;
/// kept at window_system+0x74, and given as its drawing owner where that is
/// shown.
pub fn engine_input_target(cx: &mut UiCx<'_>) -> Option<WindowId> {
	let state = &cx.ui.window_system;
	let target = if state.modal_window.is_some() {
		cx.ui.popup_running.or(state.modal_window)
	} else {
		state.key_capture.or(state.default_focus_window)
	};
	cx.ui.window_system.original_input = target;
	let target = target?;
	let owner = cx.ui.windows.window(target).routing_root?;
	(Window::shown(cx, owner) != 0).then_some(owner)
}
