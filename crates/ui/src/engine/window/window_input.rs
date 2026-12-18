//! Input propagates to the selected control before the window that holds
//! it.

use crate::engine::auto_sound::event;
use civ3_engine::regions::WindowId;
use civ3_engine::ui::map::regions::spot_check;
use civ3_window::input::key_to_char;

use crate::dispatch;
use crate::engine::form::Window;
use crate::engine::window::window_geometry::selected_control;
use crate::engine::window::window_routing::notify;
use crate::state::UiCx;

/// A disabled window (flag 0x200000) or one paused by a modal loop (style
/// 8) takes no input.
fn disabled(cx: &UiCx<'_>, id: WindowId) -> bool {
	let window = cx.ui.windows.window(id);
	window.flags & 0x200000 != 0 || window.style & 8 != 0
}

impl Window {
	/// A key pressed: Enter (or the keypad's) invokes the default button
	/// (slot 0xd4 with -1), Escape the cancel one (-2); the selected
	/// control has it first (Tab moves the focus), then the window's slot
	/// 0x8c, which notifies its hook. The window's input callbacks (+0x23c),
	/// which would come before its slots, are never set.
	pub fn key_click_event(cx: &mut UiCx<'_>, id: WindowId, character: u32, key: u32) -> u32 {
		if disabled(cx, id) {
			return 0;
		}
		if key == 13 || key == 0x1000d {
			dispatch::on_button_clicked(cx, id, -1);
		} else if key == 27 {
			dispatch::on_button_clicked(cx, id, -2);
		}
		if cx.ui.windows.window(id).controls.count != 0 {
			let control = selected_control(cx, id).expect("a counted list has a control");
			if key == 9 {
				dispatch::pass_dialog_focus(cx, control);
			} else if Window::key_click_event(cx, control, character, key) != 0 {
				return 1;
			}
		}
		cx.ui.window_system.event_window = Some(id);
		let result = dispatch::on_key_click(cx, id, character, key as i32);
		notify(cx, id, event::KEY_CLICK);
		result
	}

	/// A key released: the selected control has it first, then the
	/// window's slot 0x94, which notifies its hook.
	pub fn key_up_event(cx: &mut UiCx<'_>, id: WindowId, character: u32) -> u32 {
		if disabled(cx, id) {
			return 0;
		}
		if cx.ui.windows.window(id).controls.count != 0 {
			let control = selected_control(cx, id).expect("a counted list has a control");
			if Window::key_up_event(cx, control, character) != 0 {
				return 1;
			}
		}
		cx.ui.window_system.event_window = Some(id);
		let result = dispatch::on_key_up(cx, id, character);
		notify(cx, id, event::KEY_UP);
		result
	}
}

/// The window's slots for a pointer event: a region's under the pointer,
/// the window's, and the nonclient area's.
#[derive(Clone, Copy)]
enum Pointer {
	LeftDoubleClick,
	RightDoubleClick,
	LeftClick,
	LeftDown,
	LeftUp,
	RightClick,
	RightDown,
	RightUp,
}

impl Pointer {
	/// The event's normal hook and its nonclient counterpart.
	fn hooks(self) -> (usize, usize) {
		match self {
			Pointer::LeftDoubleClick => (event::LEFT_DOUBLE_CLICK, event::NC_LEFT_DOUBLE_CLICK),
			Pointer::RightDoubleClick => (event::RIGHT_DOUBLE_CLICK, event::NC_RIGHT_DOUBLE_CLICK),
			Pointer::LeftClick => (event::LEFT_CLICK, event::NC_LEFT_CLICK),
			Pointer::LeftDown => (event::LEFT_DOWN, event::NC_LEFT_DOWN),
			Pointer::LeftUp => (event::LEFT_UP, event::NC_LEFT_UP),
			Pointer::RightClick => (event::RIGHT_CLICK, event::NC_RIGHT_CLICK),
			Pointer::RightDown => (event::RIGHT_DOWN, event::NC_RIGHT_DOWN),
			Pointer::RightUp => (event::RIGHT_UP, event::NC_RIGHT_UP),
		}
	}

	fn on_spot(self, cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		match self {
			Pointer::LeftDoubleClick => dispatch::on_spot_left_double_click(cx, id),
			Pointer::RightDoubleClick => dispatch::on_spot_right_double_click(cx, id),
			Pointer::LeftClick => dispatch::on_spot_left_click(cx, id),
			Pointer::LeftDown => dispatch::on_spot_left_down(cx, id),
			Pointer::LeftUp => dispatch::on_spot_left_up(cx, id),
			Pointer::RightClick => dispatch::on_spot_right_click(cx, id),
			Pointer::RightDown => dispatch::on_spot_right_down(cx, id),
			Pointer::RightUp => dispatch::on_spot_right_up(cx, id),
		}
	}

	fn on_window(self, cx: &mut UiCx<'_>, id: WindowId, x: u32, y: u32) {
		match self {
			Pointer::LeftDoubleClick => {
				dispatch::on_left_double_click(cx, id, x as i32, y as i32);
			}
			Pointer::RightDoubleClick => dispatch::on_right_double_click(cx, id, x, y),
			Pointer::LeftClick => {
				dispatch::on_left_click(cx, id, x as i32, y as i32);
			}
			Pointer::LeftDown => {
				dispatch::on_left_down(cx, id, x as i32, y as i32);
			}
			Pointer::LeftUp => {
				dispatch::on_left_up(cx, id, x as i32, y as i32);
			}
			Pointer::RightClick => dispatch::on_right_click(cx, id, x, y),
			Pointer::RightDown => dispatch::on_right_down(cx, id, x, y),
			Pointer::RightUp => dispatch::on_right_up(cx, id, x, y),
		}
	}

	fn on_nonclient(self, cx: &mut UiCx<'_>, id: WindowId) {
		match self {
			Pointer::LeftDoubleClick => dispatch::on_nc_left_double_click(cx, id),
			Pointer::RightDoubleClick => dispatch::on_nc_right_double_click(cx, id),
			Pointer::LeftClick => dispatch::on_nc_left_click(cx, id),
			Pointer::LeftDown => dispatch::on_nc_left_down(cx, id),
			Pointer::LeftUp => dispatch::on_nc_left_up(cx, id),
			Pointer::RightClick => dispatch::on_nc_right_click(cx, id),
			Pointer::RightDown => dispatch::on_nc_right_down(cx, id),
			Pointer::RightUp => dispatch::on_nc_right_up(cx, id),
		}
	}
}

/// A pointer event of the window: its nonclient slot, or (after the
/// window's input callback and the left press's, which nothing sets) the
/// slot of the hit region under the pointer and, where none takes it, the
/// window's; each notifies its hook.
fn pointer_event(cx: &mut UiCx<'_>, id: WindowId, x: u32, y: u32, nonclient: bool, event: Pointer) {
	if disabled(cx, id) {
		return;
	}
	let (normal_hook, nonclient_hook) = event.hooks();
	if nonclient {
		event.on_nonclient(cx, id);
		notify(cx, id, nonclient_hook);
		return;
	}
	cx.ui.window_system.event_window = Some(id);
	let hit = spot_check(&cx.ui.windows.window(id).regions, x as i32, y as i32);
	let handled = hit.is_some() && event.on_spot(cx, id) != 0;
	if !handled {
		event.on_window(cx, id, x, y);
	}
	notify(cx, id, normal_hook);
}

impl Window {
	pub fn left_double_click_event(
		cx: &mut UiCx<'_>,
		id: WindowId,
		x: u32,
		y: u32,
		nonclient: bool,
	) {
		pointer_event(cx, id, x, y, nonclient, Pointer::LeftDoubleClick);
	}

	pub fn right_double_click_event(
		cx: &mut UiCx<'_>,
		id: WindowId,
		x: u32,
		y: u32,
		nonclient: bool,
	) {
		pointer_event(cx, id, x, y, nonclient, Pointer::RightDoubleClick);
	}

	pub fn left_click_event(cx: &mut UiCx<'_>, id: WindowId, x: u32, y: u32, nonclient: bool) {
		pointer_event(cx, id, x, y, nonclient, Pointer::LeftClick);
	}

	pub fn left_down_event(cx: &mut UiCx<'_>, id: WindowId, x: u32, y: u32, nonclient: bool) {
		pointer_event(cx, id, x, y, nonclient, Pointer::LeftDown);
	}

	/// A button's release that a shown window gets wherever it is let go,
	/// after the window that held the pointer had its release inside it
	/// (`Window::route_left_up` and `Window::route_right_up`): the left's
	/// (slot 0x7c) and the right's (0x88). Nothing routes the middle
	/// button.
	pub fn left_up_event(cx: &mut UiCx<'_>, id: WindowId, x: u32, y: u32, nonclient: bool) {
		pointer_event(cx, id, x, y, nonclient, Pointer::LeftUp);
	}

	pub fn right_click_event(cx: &mut UiCx<'_>, id: WindowId, x: u32, y: u32, nonclient: bool) {
		pointer_event(cx, id, x, y, nonclient, Pointer::RightClick);
	}

	pub fn right_down_event(cx: &mut UiCx<'_>, id: WindowId, x: u32, y: u32, nonclient: bool) {
		pointer_event(cx, id, x, y, nonclient, Pointer::RightDown);
	}

	pub fn right_up_event(cx: &mut UiCx<'_>, id: WindowId, x: u32, y: u32, nonclient: bool) {
		pointer_event(cx, id, x, y, nonclient, Pointer::RightUp);
	}
}

/// A key that types no character: the keypad's (but its separator), or one
/// the keyboard gives no character for.
fn non_character_key(key: u32) -> bool {
	if (0x60..=0x6f).contains(&key) && key != 0x6c {
		return true;
	}
	key_to_char(key & 0xfff8ffff) & 0xffff == 0
}

/// A key offered to a scroll bar (slot 0x8c): whether it took it; where it
/// did not and nothing has, a key that types no character is dispatched to
/// the window, `handled` its answer.
fn scroll_key(
	cx: &mut UiCx<'_>,
	window: WindowId,
	key: u32,
	bar: Option<WindowId>,
	handled: &mut u32,
) -> bool {
	let Some(bar) = bar else {
		return false;
	};
	if dispatch::on_key_click(cx, bar, 0, key as i32) != 0 {
		return true;
	}
	if *handled == 0 && non_character_key(key) {
		*handled = Window::key_click_event(cx, window, 0, key);
	}
	false
}

impl Window {
	/// A key's press as the platform gives it: the selected control has it
	/// first (its scroll bars, then its key dispatch for a key that types
	/// no character, then its own raw press), then the window's scroll bars
	/// and key dispatch, then its slot 0x98, which notifies its hook.
	pub fn key_down_event(cx: &mut UiCx<'_>, id: WindowId, key: u32) -> u32 {
		if disabled(cx, id) {
			return 0;
		}
		let mut handled = 0;
		if cx.ui.windows.window(id).controls.count != 0 {
			let control = selected_control(cx, id).expect("a counted list has a control");
			let bar = cx.ui.windows.window(control).scroll_v;
			if scroll_key(cx, control, key, bar, &mut handled) {
				return 1;
			}
			let bar = cx.ui.windows.window(control).scroll_h;
			if scroll_key(cx, control, key, bar, &mut handled) {
				return 1;
			}
			let window = cx.ui.windows.window(control);
			if window.scroll_v.is_none()
				&& window.scroll_h.is_none()
				&& handled == 0
				&& non_character_key(key)
				&& Window::key_click_event(cx, control, 0, key) != 0
			{
				return 1;
			}
			if Window::key_down_event(cx, control, key) != 0 {
				return 1;
			}
		}
		let bar = cx.ui.windows.window(id).scroll_v;
		if scroll_key(cx, id, key, bar, &mut handled) {
			return 1;
		}
		let bar = cx.ui.windows.window(id).scroll_h;
		if scroll_key(cx, id, key, bar, &mut handled) {
			return 1;
		}
		let window_data = cx.ui.windows.window(id);
		if window_data.scroll_v.is_none()
			&& window_data.scroll_h.is_none()
			&& handled == 0
			&& non_character_key(key)
			&& Window::key_click_event(cx, id, 0, key) != 0
		{
			return 1;
		}
		cx.ui.window_system.event_window = Some(id);
		let answer = dispatch::on_key_down(cx, id, key);
		notify(cx, id, event::KEY_DOWN);
		answer
	}
}
