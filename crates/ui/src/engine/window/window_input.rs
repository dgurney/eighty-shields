//! Input propagates to the selected control before the window that holds
//! it.

use civ3_engine::regions::{UiRect, WindowId};
use civ3_engine::ui::map::regions::region_map_at_rect;
use civ3_window::input::key_to_char;

use crate::dispatch;
use crate::engine::form::Window;
use crate::engine::window::window_geometry::selected_control;
use crate::engine::window::window_routing::notify;
use crate::state::UiCx;

/// A disabled window (flag 0x200000) or one paused by a modal loop (style
/// 8) takes no input.
fn disabled(cx: &UiCx<'_>, id: WindowId) -> bool {
	let w = cx.ui.windows.window(id);
	w.flags & 0x200000 != 0 || w.style & 8 != 0
}

/// The window's input callback for event `event` (+0x23c), called first:
/// none can be set.
fn input_callback(cx: &UiCx<'_>, id: WindowId, event: usize) -> u32 {
	match cx.ui.windows.window(id).input_callbacks[event] {
		Some(callback) => match callback {},
		None => 0,
	}
}

impl Window {
	/// A key pressed: Enter (or the keypad's) invokes the default button
	/// (slot 0x10c with -1), Escape the cancel one (-2); the selected
	/// control has it first (Tab moves the focus), then the window's
	/// callback and its slot 0x8c, which notify its hook.
	pub fn dispatch_key_down(cx: &mut UiCx<'_>, id: WindowId, character: u32, key: u32) -> u32 {
		if disabled(cx, id) {
			return 0;
		}
		if key == 13 || key == 0x1000d {
			dispatch::invoke_button(cx, id, -1);
		} else if key == 27 {
			dispatch::invoke_button(cx, id, -2);
		}
		if cx.ui.windows.window(id).controls.count != 0 {
			let control = selected_control(cx, id).expect("a counted list has a control");
			if key == 9 {
				dispatch::advance_focus(cx, control);
			} else if Window::dispatch_key_down(cx, control, character, key) != 0 {
				return 1;
			}
		}
		cx.ui.ui_defaults.handling = Some(id);
		let handled = input_callback(cx, id, 8);
		let result = dispatch::key_down(cx, id, character, key as i32);
		notify(cx, id, 9);
		handled + result
	}

	/// A key released: the selected control has it first, then the
	/// window's callback and its slot 0x9c, which notify its hook.
	pub fn key_up(cx: &mut UiCx<'_>, id: WindowId, character: u32) -> u32 {
		if disabled(cx, id) {
			return 0;
		}
		if cx.ui.windows.window(id).controls.count != 0 {
			let control = selected_control(cx, id).expect("a counted list has a control");
			if Window::key_up(cx, control, character) != 0 {
				return 1;
			}
		}
		cx.ui.ui_defaults.handling = Some(id);
		let handled = input_callback(cx, id, 10);
		let result = dispatch::release_key(cx, id, character);
		notify(cx, id, 11);
		handled + result
	}
}

/// The window's slots for a pointer event: a region's under the pointer,
/// the window's, and its alternate's.
#[derive(Clone, Copy)]
enum Pointer {
	LeftDoubleClick,
	RightDoubleClick,
	LeftUp,
	LeftDown,
	LeftReleased,
	RightUp,
	RightDown,
	RightReleased,
}

impl Pointer {
	/// The event's callback index, its normal hook and its alternate's.
	fn hooks(self) -> (usize, usize, usize) {
		match self {
			Pointer::LeftDoubleClick => (0, 12, 22),
			Pointer::RightDoubleClick => (1, 13, 23),
			Pointer::LeftUp => (2, 3, 16),
			Pointer::LeftDown => (3, 4, 17),
			Pointer::LeftReleased => (4, 5, 18),
			Pointer::RightUp => (5, 6, 19),
			Pointer::RightDown => (6, 7, 20),
			Pointer::RightReleased => (7, 8, 21),
		}
	}

	fn on_region(
		self,
		cx: &mut UiCx<'_>,
		id: WindowId,
		region: u32,
		detail: u32,
		r: &mut UiRect,
	) -> u32 {
		match self {
			Pointer::LeftDoubleClick => {
				dispatch::region_left_double_click(cx, id, region, detail, r)
			}
			Pointer::RightDoubleClick => {
				dispatch::region_right_double_click(cx, id, region, detail, r)
			}
			Pointer::LeftUp => dispatch::region_left_up(cx, id, region, detail, r),
			Pointer::LeftDown => dispatch::region_left_down(cx, id, region, detail, r),
			Pointer::LeftReleased => dispatch::region_left_released(cx, id, region, detail, r),
			Pointer::RightUp => dispatch::region_right_up(cx, id, region, detail, r),
			Pointer::RightDown => dispatch::region_right_down(cx, id, region, detail, r),
			Pointer::RightReleased => dispatch::region_right_released(cx, id, region, detail, r),
		}
	}

	fn on_window(self, cx: &mut UiCx<'_>, id: WindowId, x: u32, y: u32) {
		match self {
			Pointer::LeftDoubleClick => {
				dispatch::left_double_click(cx, id, x as i32, y as i32);
			}
			Pointer::RightDoubleClick => dispatch::right_double_click(cx, id, x, y),
			Pointer::LeftUp => {
				dispatch::left_button_up(cx, id, x as i32, y as i32);
			}
			Pointer::LeftDown => {
				dispatch::left_button_down(cx, id, x as i32, y as i32);
			}
			Pointer::LeftReleased => {
				dispatch::left_released(cx, id, x as i32, y as i32);
			}
			Pointer::RightUp => dispatch::right_up(cx, id, x, y),
			Pointer::RightDown => dispatch::right_down(cx, id, x, y),
			Pointer::RightReleased => dispatch::right_released(cx, id, x, y),
		}
	}

	fn on_alternate(self, cx: &mut UiCx<'_>, id: WindowId, x: u32, y: u32) {
		match self {
			Pointer::LeftDoubleClick => dispatch::alternate_left_double_click(cx, id, x, y),
			Pointer::RightDoubleClick => dispatch::alternate_right_double_click(cx, id, x, y),
			Pointer::LeftUp => dispatch::alternate_left_up(cx, id, x, y),
			Pointer::LeftDown => dispatch::alternate_left_down(cx, id, x, y),
			Pointer::LeftReleased => dispatch::alternate_left_released(cx, id, x, y),
			Pointer::RightUp => dispatch::alternate_right_up(cx, id, x, y),
			Pointer::RightDown => dispatch::alternate_right_down(cx, id, x, y),
			Pointer::RightReleased => dispatch::alternate_right_released(cx, id, x, y),
		}
	}
}

fn pointer_event(cx: &mut UiCx<'_>, id: WindowId, x: u32, y: u32, alternate: u32, event: Pointer) {
	if disabled(cx, id) {
		return;
	}
	let (callback, normal_hook, alternate_hook) = event.hooks();
	if alternate == 0 {
		cx.ui.ui_defaults.handling = Some(id);
		input_callback(cx, id, callback);
	}
	if callback == 3
		&& let Some(press) = cx.ui.ui_defaults.left_press_callback
	{
		match press {}
	}
	if alternate != 0 {
		event.on_alternate(cx, id, x, y);
		notify(cx, id, alternate_hook);
		return;
	}
	let mut rectangle = UiRect::default();
	let (mut region, mut detail) = (0, 0);
	let hit = region_map_at_rect(
		&cx.ui.windows.window(id).regions,
		x as i32,
		y as i32,
		&mut region,
		&mut detail,
		&mut rectangle,
	);
	let mut handled = false;
	if hit >= 0 {
		handled = event.on_region(cx, id, region, detail, &mut rectangle) != 0;
	}
	if !handled {
		event.on_window(cx, id, x, y);
	}
	notify(cx, id, normal_hook);
}

impl Window {
	pub fn dispatch_left_double_click(
		cx: &mut UiCx<'_>,
		id: WindowId,
		x: u32,
		y: u32,
		alternate: u32,
	) -> u32 {
		pointer_event(cx, id, x, y, alternate, Pointer::LeftDoubleClick);
		0
	}

	pub fn dispatch_right_double_click(
		cx: &mut UiCx<'_>,
		id: WindowId,
		x: u32,
		y: u32,
		alternate: u32,
	) -> u32 {
		pointer_event(cx, id, x, y, alternate, Pointer::RightDoubleClick);
		0
	}

	pub fn dispatch_left_up(
		cx: &mut UiCx<'_>,
		id: WindowId,
		x: u32,
		y: u32,
		alternate: u32,
	) -> u32 {
		pointer_event(cx, id, x, y, alternate, Pointer::LeftUp);
		0
	}

	pub fn dispatch_left_down(
		cx: &mut UiCx<'_>,
		id: WindowId,
		x: u32,
		y: u32,
		alternate: u32,
	) -> u32 {
		pointer_event(cx, id, x, y, alternate, Pointer::LeftDown);
		0
	}

	/// A button's release that a shown window gets wherever it is let go,
	/// after the window that held the pointer had its release inside it
	/// (`Window::route_left_up` and `Window::route_right_up`): the left's
	/// (slot 0x7c) and the right's (0x88). Nothing routes the middle
	/// button.
	pub fn dispatch_left_released(
		cx: &mut UiCx<'_>,
		id: WindowId,
		x: u32,
		y: u32,
		alternate: u32,
	) -> u32 {
		pointer_event(cx, id, x, y, alternate, Pointer::LeftReleased);
		0
	}

	pub fn dispatch_right_up(
		cx: &mut UiCx<'_>,
		id: WindowId,
		x: u32,
		y: u32,
		alternate: u32,
	) -> u32 {
		pointer_event(cx, id, x, y, alternate, Pointer::RightUp);
		0
	}

	pub fn dispatch_right_down(
		cx: &mut UiCx<'_>,
		id: WindowId,
		x: u32,
		y: u32,
		alternate: u32,
	) -> u32 {
		pointer_event(cx, id, x, y, alternate, Pointer::RightDown);
		0
	}

	pub fn dispatch_right_released(
		cx: &mut UiCx<'_>,
		id: WindowId,
		x: u32,
		y: u32,
		alternate: u32,
	) -> u32 {
		pointer_event(cx, id, x, y, alternate, Pointer::RightReleased);
		0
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
	if dispatch::key_down(cx, bar, 0, key as i32) != 0 {
		return true;
	}
	if *handled == 0 && non_character_key(key) {
		*handled = Window::dispatch_key_down(cx, window, 0, key);
	}
	false
}

impl Window {
	/// A key's press as the platform gives it: the selected control has it
	/// first (its scroll bars, then its key dispatch for a key that types
	/// no character, then its own raw press), then the window's scroll bars
	/// and key dispatch, then its callback and its slot 0x98, which notify
	/// its hook.
	pub fn raw_key_down(cx: &mut UiCx<'_>, id: WindowId, key: u32) -> u32 {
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
			let c = cx.ui.windows.window(control);
			if c.scroll_v.is_none()
				&& c.scroll_h.is_none()
				&& handled == 0
				&& non_character_key(key)
				&& Window::dispatch_key_down(cx, control, 0, key) != 0
			{
				return 1;
			}
			if Window::raw_key_down(cx, control, key) != 0 {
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
		let w = cx.ui.windows.window(id);
		if w.scroll_v.is_none()
			&& w.scroll_h.is_none()
			&& handled == 0
			&& non_character_key(key)
			&& Window::dispatch_key_down(cx, id, 0, key) != 0
		{
			return 1;
		}
		cx.ui.ui_defaults.handling = Some(id);
		let result = input_callback(cx, id, 9);
		let answer = dispatch::press_key(cx, id, key);
		notify(cx, id, 10);
		result + answer
	}
}
