//! The engine's message pumps, which take events off jgl's host queue and
//! dispatch them through the event sink, the interface's context.
//! `timer_flush_messages` is the engine's.

use civ3_engine::debug_trace::debug_trace;
use civ3_jgl::graphsy::Graphsy;

use crate::state::UiCx;

fn trace(count: u32) {
	for _ in 0..count {
		debug_trace();
	}
}

fn before_step(traces: u32) {
	engine_poll_movies();
	trace(traces);
}

/// `step` run with the pump mask set to `mask` until it finds nothing.
fn drain(cx: &mut UiCx<'_>, step: fn(&mut UiCx<'_>) -> u32, mask: u32, traces: u32) -> u32 {
	loop {
		cx.ui.engine_pump_mask = mask;
		if step(cx) == 0 {
			break;
		}
	}
	cx.ui.engine_pump_mask = 0;
	trace(traces);
	0
}

/// The AVI player list is never populated.
pub fn engine_poll_movies() -> u32 {
	0
}

pub fn pump_frame(cx: &mut UiCx<'_>) -> u32 {
	Graphsy::pump_frame(cx)
}

pub fn pump_messages_step(cx: &mut UiCx<'_>) -> u32 {
	before_step(2);
	Graphsy::pump_message(cx)
}

/// (0x00626860)
pub fn pump_messages_idle(cx: &mut UiCx<'_>) -> u32 {
	drain(cx, pump_messages_step, 0x3f, 1)
}

pub fn cursor_update(cx: &mut UiCx<'_>) -> u32 {
	before_step(2);
	Graphsy::pump_other(cx)
}

pub fn pump_messages(cx: &mut UiCx<'_>) -> u32 {
	drain(cx, cursor_update, 0x20, 2)
}

pub fn pump_paint_step(cx: &mut UiCx<'_>) -> u32 {
	before_step(2);
	Graphsy::pump_paint(cx)
}

pub fn flush_paint_messages(cx: &mut UiCx<'_>) -> u32 {
	drain(cx, pump_paint_step, 1, 0)
}

pub fn pump_keyboard_step(cx: &mut UiCx<'_>) -> u32 {
	before_step(1);
	Graphsy::pump_key(cx)
}

pub fn pump_keyboard(cx: &mut UiCx<'_>) -> u32 {
	drain(cx, pump_keyboard_step, 2, 1)
}

pub fn pump_mouse_step(cx: &mut UiCx<'_>) -> u32 {
	before_step(1);
	Graphsy::pump_mouse(cx)
}

pub fn pump_mouse(cx: &mut UiCx<'_>) -> u32 {
	drain(cx, pump_mouse_step, 8, 1)
}

pub fn game_prepare_screens(cx: &mut UiCx<'_>) -> u32 {
	pump_discard_keys(cx);
	pump_discard_mouse(cx);
	debug_trace()
}

pub fn pump_discard_keys(cx: &mut UiCx<'_>) -> u32 {
	if cx.es.window_graphics().is_some() {
		Graphsy::do_discard_keys(cx);
	}
	debug_trace()
}

pub fn pump_discard_mouse(cx: &mut UiCx<'_>) -> u32 {
	if cx.es.window_graphics().is_some() {
		Graphsy::do_discard_mouse(cx);
	}
	cx.ui.ui_defaults.hovered_window = None;
	cx.ui.ui_defaults.secondary_hovered_window = None;
	debug_trace()
}
