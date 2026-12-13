//! Coordinate conversions and frame extents of engine windows.

use civ3_engine::regions::{UiRect, WindowId};

use crate::dispatch;
use crate::engine::form::Window;
use crate::state::UiCx;

/// A field shifted by a 32-bit delta, as the original adds.
fn shift(field: &mut i32, delta: u32) {
	*field = (*field as u32 + delta) as i32;
}

/// The window's origin on the screen: its frame's corner plus its client
/// area's, and a child drawn over its parent (flag 0x20) its parent's
/// origin too, less the parent's client corner where the child is clipped
/// by the parent's frame (flag 0x8000).
fn origin(cx: &UiCx<'_>, id: WindowId) -> (u32, u32) {
	let window = cx.ui.windows.window(id);
	let mut x = (window.left + window.area_left) as u32;
	let mut y = (window.top + window.area_top) as u32;
	if window.flags & Window::OVER_SIBLINGS != 0
		&& let Some(parent) = window.parent
	{
		let flags = window.flags;
		let (px, py) = origin(cx, parent);
		x += px;
		y += py;
		if flags & 0x8000 != 0 {
			let parent = cx.ui.windows.window(parent);
			x -= parent.area_left as u32;
			y -= parent.area_top as u32;
		}
	}
	(x, y)
}

fn point(cx: &UiCx<'_>, id: WindowId, x: &mut i32, y: &mut i32, to_screen: bool) {
	let window = cx.ui.windows.window(id);
	let dx = (window.left + window.area_left) as u32;
	shift(x, if to_screen { dx } else { dx.wrapping_neg() });
	let dy = (window.top + window.area_top) as u32;
	shift(y, if to_screen { dy } else { dy.wrapping_neg() });
	if window.flags & Window::OVER_SIBLINGS != 0
		&& let Some(parent) = window.parent
	{
		let flags = window.flags;
		point(cx, parent, x, y, to_screen);
		if flags & 0x8000 != 0 {
			let parent = cx.ui.windows.window(parent);
			let px = parent.area_left as u32;
			shift(x, if to_screen { px.wrapping_neg() } else { px });
			let py = parent.area_top as u32;
			shift(y, if to_screen { py.wrapping_neg() } else { py });
		}
	}
}

fn translate_rect(cx: &UiCx<'_>, id: WindowId, rect: &mut UiRect, client: bool) {
	let (mut ox, mut oy) = origin(cx, id);
	if !client {
		let window = cx.ui.windows.window(id);
		ox -= window.area_left as u32;
		oy -= window.area_top as u32;
	}
	shift(&mut rect.left, ox);
	shift(&mut rect.right, ox);
	shift(&mut rect.top, oy);
	shift(&mut rect.bottom, oy);
}

/// The extent that the window that refreshes with this one adds to its
/// frame (slot 0x174), where it has one and the window has no flag
/// 0x20000000.
fn refreshed_extent(cx: &mut UiCx<'_>, id: WindowId) -> Option<u32> {
	let window = cx.ui.windows.window(id);
	match window.refreshed_with {
		Some(with) if window.flags & 0x20000000 == 0 => Some(dispatch::frame_extent(cx, with)),
		_ => None,
	}
}

fn size(cx: &mut UiCx<'_>, id: WindowId, width: &mut i32, height: &mut i32, outer: bool) {
	let direction: u32 = if outer { 1 } else { 1u32.wrapping_neg() };
	let window = cx.ui.windows.window(id);
	let flags = window.flags;
	let bar = cx.es.scroll_bar_width as u32;
	if flags & 4 != 0 {
		shift(height, bar * direction);
	}
	if flags & 8 != 0 {
		shift(width, bar * direction);
	}
	let border = window.frame_top as u32;
	if flags & 0x411 != 0 {
		shift(width, border * 2 * direction);
		shift(height, border * 2 * direction);
		if window.frame_bottom != -1 {
			shift(height, (window.frame_bottom as u32 - border) * direction);
		}
	}
	if flags & 0x10 != 0 {
		shift(height, (window.frame_width as u32 - border) * direction);
	}
	if let Some(extra) = refreshed_extent(cx, id) {
		shift(height, extra * direction);
	}
}

fn rectangle(cx: &mut UiCx<'_>, id: WindowId, rect: &mut UiRect, outer: bool) {
	let direction: u32 = if outer { 1 } else { 1u32.wrapping_neg() };
	let window = cx.ui.windows.window(id);
	let flags = window.flags;
	let border = window.frame_top as u32;
	let bar = cx.es.scroll_bar_width as u32;
	if flags & 4 != 0 {
		shift(&mut rect.bottom, bar * direction);
	}
	if flags & 8 != 0 {
		shift(&mut rect.right, bar * direction);
	}
	if flags & 0x411 != 0 {
		shift(&mut rect.left, border.wrapping_neg() * direction);
		shift(&mut rect.right, border * direction);
		shift(&mut rect.top, border.wrapping_neg() * direction);
		shift(&mut rect.bottom, border * direction);
		if window.frame_bottom != -1 {
			shift(
				&mut rect.bottom,
				(window.frame_bottom as u32 - border) * direction,
			);
		}
	}
	if flags & 0x10 != 0 {
		shift(
			&mut rect.top,
			(window.frame_width as u32 - border).wrapping_neg() * direction,
		);
	}
	if let Some(extra) = refreshed_extent(cx, id) {
		shift(&mut rect.top, extra.wrapping_neg() * direction);
	}
}

impl Window {
	/// `rect`, of the window's own coordinates, to be painted.
	pub fn invalidate(cx: &mut UiCx<'_>, id: WindowId, rect: &mut UiRect) {
		translate_rect(cx, id, rect, true);
	}

	/// `rect`, of a child's coordinates, to be painted.
	pub fn invalidate_child(cx: &mut UiCx<'_>, id: WindowId, rect: &mut UiRect) {
		translate_rect(cx, id, rect, false);
	}
}

impl Window {
	/// Whether the window and every window it is a control of are open.
	pub fn shown(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		Window::is_shown(cx, id)
	}

	/// `shown` of what reads the windows only.
	pub fn is_shown(cx: &UiCx<'_>, id: WindowId) -> u32 {
		Window::shown_in(&cx.ui.windows, id)
	}

	/// `shown` of the windows alone, for the rules' queries.
	pub fn shown_in(windows: &crate::windows::Windows, id: WindowId) -> u32 {
		let window = windows.window(id);
		if window.style & Window::OPEN_STYLE == 0 {
			return 0;
		}
		match window.parent {
			Some(parent) => Window::shown_in(windows, parent),
			None => 1,
		}
	}

	pub fn to_screen(cx: &mut UiCx<'_>, id: WindowId, x: &mut i32, y: &mut i32) {
		point(cx, id, x, y, true);
	}

	pub fn set_border(cx: &mut UiCx<'_>, id: WindowId, border: i32) {
		let window = cx.ui.windows.window_mut(id);
		if window.style & Window::CHILD != 0 {
			window.frame_top = border;
			let width = (window.right as u32 - window.left as u32) as i32;
			let height = (window.bottom as u32 - window.top as u32) as i32;
			dispatch::resize(cx, id, width, height, 0, 0);
		}
	}

	pub fn from_screen(cx: &mut UiCx<'_>, id: WindowId, x: &mut i32, y: &mut i32) {
		point(cx, id, x, y, false);
	}

	pub fn origin_from_screen(cx: &mut UiCx<'_>, id: WindowId, x: &mut i32, y: &mut i32) {
		point(cx, id, x, y, false);
		let window = cx.ui.windows.window(id);
		shift(x, window.area_left as u32);
		shift(y, window.area_top as u32);
	}

	pub fn outer_rect(cx: &mut UiCx<'_>, id: WindowId, rect: &mut UiRect) {
		rectangle(cx, id, rect, true);
	}

	/// Whether `child` is among the window's descendants, at any depth.
	pub fn contains(cx: &mut UiCx<'_>, id: WindowId, child: Option<WindowId>) -> u32 {
		Window::holds(cx, id, child)
	}

	/// `contains` of what reads the windows only.
	pub fn holds(cx: &UiCx<'_>, id: WindowId, child: Option<WindowId>) -> u32 {
		let Some(child) = child else {
			return 0;
		};
		let window = cx.ui.windows.window(id);
		for i in 0..window.descendant_count {
			let descendant = descendant(window, i);
			if descendant == child || Window::holds(cx, descendant, Some(child)) != 0 {
				return 1;
			}
		}
		0
	}

	pub fn inner_rect(cx: &mut UiCx<'_>, id: WindowId, rect: &mut UiRect) {
		rectangle(cx, id, rect, false);
	}

	pub fn outer_size(cx: &mut UiCx<'_>, id: WindowId, width: &mut i32, height: &mut i32) {
		size(cx, id, width, height, true);
	}

	pub fn inner_size(cx: &mut UiCx<'_>, id: WindowId, width: &mut i32, height: &mut i32) {
		size(cx, id, width, height, false);
	}

	pub fn origin_to_screen(cx: &mut UiCx<'_>, id: WindowId, x: &mut i32, y: &mut i32) {
		point(cx, id, x, y, true);
		let window = cx.ui.windows.window(id);
		shift(x, (window.area_left as u32).wrapping_neg());
		shift(y, (window.area_top as u32).wrapping_neg());
	}

	/// Whether the window has the focus: one of flag 0x1000 always, else
	/// where it is its parent's selected control.
	pub fn is_focused(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		let window = cx.ui.windows.window(id);
		if window.flags & 0x1000 != 0 {
			return 1;
		}
		if let Some(parent) = window.parent
			&& selected_control(cx, parent) == Some(id)
		{
			return 1;
		}
		0
	}

	pub fn set_margin(cx: &mut UiCx<'_>, id: WindowId, value: i32) {
		cx.ui.windows.window_mut(id).frame_margin = value;
	}

	pub fn set_bottom_border(cx: &mut UiCx<'_>, id: WindowId, value: i32) {
		let window = cx.ui.windows.window_mut(id);
		if window.style & Window::CHILD != 0 {
			window.frame_bottom = value;
			let width = (window.right as u32 - window.left as u32) as i32;
			let height = (window.bottom as u32 - window.top as u32) as i32;
			dispatch::resize(cx, id, width, height, 0, 0);
		}
	}
}

/// The window's `i`th descendant, which the array holds for every index
/// below its count.
pub(crate) fn descendant(window: &Window, i: i32) -> WindowId {
	window
		.descendants
		.as_ref()
		.and_then(|children| children[i as usize])
		.expect("a window's descendants below its count are set")
}

/// The control that the window's list has its cursor on, where the list
/// has controls.
pub(crate) fn selected_control(cx: &UiCx<'_>, id: WindowId) -> Option<WindowId> {
	let controls = &cx.ui.windows.window(id).controls;
	controls.first?;
	let cursor = controls
		.cursor
		.expect("a list with controls has its cursor");
	cx.ui.control_nodes[cursor].control
}
