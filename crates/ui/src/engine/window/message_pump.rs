//! The engine's message pumps, which take events off jgl's host queue and
//! dispatch them through the event sink, the interface's context.
//! `timer_flush_messages` is the engine's.

use civ3_jgl::graphsy::JglSystem;

use crate::state::UiCx;

fn trace(count: u32) {
	for _ in 0..count {}
}

/// `step` run with the pump mask set to `mask` until it finds nothing.
fn drain(cx: &mut UiCx<'_>, step: fn(&mut UiCx<'_>) -> u32, mask: u32, traces: u32) {
	loop {
		cx.ui.engine_pump_mask = mask;
		if step(cx) == 0 {
			break;
		}
	}
	cx.ui.engine_pump_mask = 0;
	trace(traces);
}

pub fn pump_frame(cx: &mut UiCx<'_>) -> u32 {
	JglSystem::wait_task(cx)
}

pub fn pump_messages_step(cx: &mut UiCx<'_>) -> u32 {
	trace(2);
	JglSystem::do_task(cx)
}

/// (0x00626860)
pub fn do_all_tasks(cx: &mut UiCx<'_>) {
	drain(cx, pump_messages_step, 0x3f, 1);
}

pub fn cursor_update(cx: &mut UiCx<'_>) -> u32 {
	trace(2);
	JglSystem::do_non_input(cx)
}

pub fn pump_messages(cx: &mut UiCx<'_>) {
	drain(cx, cursor_update, 0x20, 2);
}

pub fn pump_paint_step(cx: &mut UiCx<'_>) -> u32 {
	trace(2);
	JglSystem::do_draw(cx)
}

pub fn flush_paint_messages(cx: &mut UiCx<'_>) {
	drain(cx, pump_paint_step, 1, 0);
}

pub fn pump_keyboard_step(cx: &mut UiCx<'_>) -> u32 {
	trace(1);
	JglSystem::do_key(cx)
}

pub fn pump_keyboard(cx: &mut UiCx<'_>) {
	drain(cx, pump_keyboard_step, 2, 1);
}

pub fn pump_mouse_step(cx: &mut UiCx<'_>) -> u32 {
	trace(1);
	JglSystem::do_mouse(cx)
}

pub fn pump_mouse(cx: &mut UiCx<'_>) {
	drain(cx, pump_mouse_step, 8, 1);
}

pub fn game_prepare_screens(cx: &mut UiCx<'_>) {
	pump_discard_keys(cx);
	pump_discard_mouse(cx);
}

pub fn pump_discard_keys(cx: &mut UiCx<'_>) {
	if cx.es.window_graphics().is_some() {
		JglSystem::do_flush_keyboard(cx);
	}
}

pub fn pump_discard_mouse(cx: &mut UiCx<'_>) {
	if cx.es.window_graphics().is_some() {
		JglSystem::do_flush_mouse(cx);
	}
	cx.ui.window_system.internal_capture = None;
	cx.ui.window_system.nc_internal_capture = None;
}
