//! The window's methods that the controls and the forms that hold them run
//! through their vtables: its open and close, its leaving the modal windows'
//! stack, a form's refresh and the focus moved to a control. The original
//! inlines the getters of the hover, the style's child bit and the control
//! list's count, the copies and offsets of its rectangles and the telling of
//! the hooks.

use civ3_engine::audio::{SoundProxy, SoundRef};
use civ3_engine::regions::{UiRect, WindowId};
use civ3_jgl::graphsy::JglSystem;

use crate::dispatch;
use crate::engine::form::{ControlList, GraphicWindow, Window};
use crate::engine::window::{window_manager, window_tooltip};
use crate::state::UiCx;

/// A window's sound of its opening or closing, played.
fn tell(cx: &mut UiCx<'_>, hook: Option<SoundRef>) {
	if let Some(hook) = hook {
		SoundProxy::play(cx.es, hook);
	}
}

/// The control with the focus: the one the list's cursor is on.
fn focused(cx: &UiCx<'_>, list: &ControlList) -> Option<WindowId> {
	list.first?;
	let cursor = list
		.cursor
		.expect("a list with nodes has its cursor on one");
	cx.ui.control_nodes[cursor].control
}

/// (slot 0x04's) The window opened, unless it is open or not made: told
/// it opens, registered unless `how` says not, the windows updated, fitted
/// and painted unless `how` says not, its refreshed window refreshed, its
/// focused control given the focus, its rectangle invalidated, its sound of
/// opening played, and the capture taken again where it holds it.
pub fn window_show(cx: &mut UiCx<'_>, id: WindowId, how: u32) {
	let window = &cx.ui.windows[id].window;
	if window.style & Window::OPEN_STYLE != 0 {
		return;
	}
	if window.style & Window::MADE == 0 {
		return;
	}
	dispatch::on_show(cx, id);
	let window = &mut cx.ui.windows[id].window;
	window.state |= Window::OPENED;
	let keeps_hover = window.flags & Window::KEEPS_HOVER != 0;
	window.style |= Window::OPEN_STYLE;
	if !keeps_hover {
		cx.ui.window_system.internal_capture = None;
		cx.ui.window_system.nc_internal_capture = None;
	}
	if how & Window::NO_REGISTER == 0 {
		Window::register_window(cx, id);
	}
	window_manager::windows_update(cx);
	if how & Window::NO_FIT == 0 {
		let window = &cx.ui.windows[id].window;
		let (width, height) = (
			(window.area_right - window.area_left) as u32,
			(window.area_bottom - window.area_top) as u32,
		);
		Window::fit(cx, id, width, height);
	}
	if how & Window::NO_PAINT == 0 {
		dispatch::on_redraw(cx, id);
	}
	if let Some(refreshed) = cx.ui.windows[id].window.refreshed_with {
		dispatch::redraw(cx, refreshed);
	}
	let controls = cx.ui.windows[id].window.controls.clone();
	if controls.count != 0
		&& let Some(control) = focused(cx, &controls)
	{
		dispatch::on_dialog_focus(cx, control, 1);
	}
	// The rectangle it covers, from its own corner: on the screen for a
	// child, else the one it is made with.
	let window = &cx.ui.windows[id].window;
	let child = window.style & Window::CHILD != 0;
	let (l, t, r, b) = if child {
		(window.left, window.top, window.right, window.bottom)
	} else {
		(
			window.area_left,
			window.area_top,
			window.area_right,
			window.area_bottom,
		)
	};
	let mut rect = UiRect {
		left: 0,
		top: 0,
		right: r - l,
		bottom: b - t,
	};
	if child {
		Window::invalidate_child(cx, id, &mut rect);
	} else {
		Window::invalidate(cx, id, &mut rect);
	}
	if cx.es.window_graphics().is_some() {
		JglSystem::invalidate_rect(Some(&rect));
	}
	let opened = cx.ui.windows[id].window.show_hook;
	tell(cx, opened);
	if cx.ui.mouse_confines_window == Some(id) {
		let mut bounds = cx.ui.mouse_confines_rect;
		Window::set_mouse_confines(cx, id, Some(&mut bounds));
		cx.ui.mouse_confines_rect = bounds;
	}
}

/// (slot 0x114's) The window taken off the modal windows' stack: from its
/// top, the one below it becoming the modal window, or from under it, the
/// ones above moving down; nothing where it is not on it.
pub fn window_release_modal(cx: &mut UiCx<'_>, id: WindowId) {
	let count = cx.ui.window_system.modal_count as u32;
	if count == 0 {
		return;
	}
	let top = count - 1;
	cx.ui.window_system.modal_count = top as i32;
	let ui = &mut *cx.ui;
	if ui.modal_stack[top as usize] != Some(id) {
		// Taken out from under the top, where it is on the stack at all.
		let mut k = 0;
		while k < top && ui.modal_stack[k as usize] != Some(id) {
			k += 1;
		}
		if k == top {
			ui.window_system.modal_count = count as i32;
			return;
		}
		while k < top {
			ui.modal_stack[k as usize] = ui.modal_stack[k as usize + 1];
			ui.co_modal_stack[k as usize] = ui.co_modal_stack[k as usize + 1];
			k += 1;
		}
		return;
	}
	ui.co_modal_stack[top as usize] = None;
	ui.modal_stack[top as usize] = None;
	if top != 0 {
		ui.window_system.co_modal = ui.co_modal_stack[top as usize - 1];
		ui.window_system.modal_window = ui.modal_stack[top as usize - 1];
	} else {
		ui.window_system.modal_window = None;
	}
}

/// (slot 0x08's) The window closed: told it closes, the capture, the
/// tooltip, the hover and the input let go where they are its, then, where
/// it is open, taken off the screen (and off the modal windows' stack where
/// it is the modal window), the windows updated and its sound of closing
/// played.
pub fn window_hide(cx: &mut UiCx<'_>, id: WindowId) {
	dispatch::on_hide(cx, id);
	if cx.ui.mouse_confines_window == Some(id) {
		Window::clear_mouse_confines(cx, id);
	}
	if cx.ui.bubble_window == Some(id) {
		window_tooltip::tooltip_hide(cx);
	}
	// The hover is forgotten where it is on this window or one it holds.
	let state = &cx.ui.window_system;
	let hovered = state.internal_capture.or(state.nc_internal_capture);
	if hovered == Some(id) || Window::contains(cx, id, hovered) != 0 {
		cx.ui.window_system.internal_capture = None;
		cx.ui.window_system.nc_internal_capture = None;
	}
	if cx.ui.window_system.mouse_capture == Some(id) {
		cx.ui.window_system.mouse_capture = None;
		dispatch::on_lose_mouse_capture(cx, id);
	}
	if cx.ui.window_system.nc_mouse_capture == Some(id) {
		cx.ui.window_system.nc_mouse_capture = None;
	}
	let w = cx.ui.windows.window_mut(id);
	if w.style & Window::OPEN_STYLE == 0 {
		return;
	}
	w.style &= !Window::OPEN_STYLE;
	if let Some(phone) = &mut cx.ui.phone {
		phone.window_hidden(id);
	}
	if cx.ui.window_system.modal_window == Some(id) {
		dispatch::release_modal(cx, id);
	}
	window_manager::windows_update(cx);
	if cx.es.window_graphics().is_some() {
		JglSystem::invalidate_rect(None);
	}
	let closed = cx.ui.windows.window(id).hide_hook;
	tell(cx, closed);
}

/// (slot 0x124's) The form drawn again and shown: where it is shown and not
/// painting already, the handling window, its draw hook, its paint, then
/// its blit.
pub fn window_redraw(cx: &mut UiCx<'_>, id: WindowId) {
	if cx.ui.windows.window(id).state & Window::PAINTING != 0 {
		return;
	}
	if Window::shown(cx, id) == 0 {
		return;
	}
	cx.ui.windows.window_mut(id).state |= Window::PAINTING;
	cx.ui.window_system.event_window = Some(id);
	if let Some(hook) = cx.ui.windows.part::<GraphicWindow>(id).draw_hook {
		match hook {}
	}
	dispatch::on_redraw(cx, id);
	cx.ui.windows.window_mut(id).state &= !Window::PAINTING;
	GraphicWindow::blit(cx, id);
}

/// The screen's width: the graphics object's, or 0 without one.
pub fn screen_width(cx: &UiCx<'_>) -> i32 {
	match cx.es.window_graphics() {
		Some(graphics) => cx.es.jgl_state.graphsy_objects[graphics].screen_width() as i32,
		None => 0,
	}
}

/// The screen's height: the graphics object's, or 0 without one.
pub fn screen_height(cx: &UiCx<'_>) -> i32 {
	match cx.es.window_graphics() {
		Some(graphics) => cx.es.jgl_state.graphsy_objects[graphics].screen_height() as i32,
		None => 0,
	}
}

/// The control that lost the focus noted (`focus_lost`), and the notes
/// counted, by which the file browser tells a newly lost focus.
pub fn set_focus_lost(cx: &mut UiCx<'_>, control: Option<WindowId>) {
	cx.ui.focus_lost = control;
	cx.ui.focus_lost_writes += 1;
}

/// How often the focus-lost control has been noted.
pub fn focus_lost_writes(cx: &UiCx<'_>) -> u64 {
	cx.ui.focus_lost_writes
}

/// (slot 0x130's) The focus moved to `control`, where it is one of the
/// window's controls: the control that had it noted as having lost it and
/// told so (where there is another), and the list's control, now
/// `control`, told it has it.
pub fn window_set_dialog_focus(cx: &mut UiCx<'_>, id: WindowId, control: Option<WindowId>) {
	let Some(control) = control else {
		return;
	};
	let controls = cx.ui.windows.window(id).controls.clone();
	if controls.count == 0 {
		return;
	}
	let old = focused(cx, &controls);
	if Some(control) == old {
		return;
	}
	set_focus_lost(cx, old);
	if !crate::controls::text_field::control_list_has(cx, id, Some(control)) {
		return;
	}
	let count = cx.ui.windows.window(id).controls.count;
	if let Some(old) = old
		&& count > 1
	{
		dispatch::on_dialog_focus(cx, old, 0);
	}
	let controls = cx.ui.windows.window(id).controls.clone();
	if let Some(now) = focused(cx, &controls) {
		dispatch::on_dialog_focus(cx, now, 1);
	}
}
