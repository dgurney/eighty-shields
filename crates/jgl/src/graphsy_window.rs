//! jgl.dll's window procedure (0x1003c730) and its handlers
//! (0x1003cc10..0x1003cec0): the window's events to the event sink's
//! slots, and painting. The game's window handler
//! (`civ3_window::Game::window_event`) gives each event here.

use civ3_window::input::{button, key};
use civ3_window::{Event, EventKind, Filter};

use crate::graphsy::{EventSink, Graphsy};
use crate::rect::Rect;

/// The numeric keypad's keys (VK_NUMPAD0 to VK_DIVIDE), whose characters a
/// key down discards.
const first_pad_key: u32 = key::NUMPAD0;
const last_pad_key: u32 = key::DIVIDE;

/// The window's handler: jgl.dll's window procedure (0x1003c730), which
/// gives `e` to the exe's event sink.
pub fn handle(sink: &mut dyn EventSink, e: &Event) {
	match e.kind {
		EventKind::Size => {
			sink.size(e.width as u32, e.height as u32);
		}
		// The original passes WM_ACTIVATE's low word as the state and its
		// high word as minimized; the window is only ever activated (1) or
		// not (0), never by a click (2) nor minimized.
		EventKind::Activate => on_activate(sink, u32::from(e.active), 0),
		EventKind::Paint => on_paint(sink, e.area),
		EventKind::KeyDown => on_key(sink, e.key, 1),
		EventKind::KeyUp => on_key(sink, e.key, 0),
		EventKind::Character => {
			sink.character(e.character);
		}
		EventKind::MouseMove => {
			sink.mouse_move(e.x, e.y);
		}
		EventKind::ButtonDown | EventKind::DoubleClick => {
			let twice = u32::from(e.kind == EventKind::DoubleClick);
			if e.button == button::LEFT {
				sink.left_down(twice, e.x, e.y);
			} else if e.button == button::RIGHT {
				sink.right_down(twice, e.x, e.y);
			}
		}
		EventKind::ButtonUp => {
			if e.button == button::LEFT {
				sink.left_up(e.x, e.y);
			} else if e.button == button::RIGHT {
				sink.right_up(e.x, e.y);
			}
		}
		EventKind::Wheel => {
			sink.wheel(e.wheel, e.x, e.y);
		}
		EventKind::TimerTick => {
			EventSink::timer(sink, e.tick_object);
		}
		_ => {}
	}
}

/// The global palette realized in the window: 1. Windows palettes change
/// no pixel of the game's 16-bit display, so there is nothing to realize.
pub fn realize_palette() -> u32 {
	1
}

/// The area to be painted, to the event sink.
pub fn on_paint(sink: &mut dyn EventSink, area: civ3_window::Rect) {
	let mut rect = Rect {
		left: area.left,
		top: area.top,
		right: area.right,
		bottom: area.bottom,
	};
	sink.paint(&mut rect);
}

/// The window to be painted whole; the palette realized where it is
/// activated and not minimized; the sink told.
pub fn on_activate(sink: &mut dyn EventSink, state: u32, minimized: u32) {
	civ3_window::invalidate(None);
	if state != 0 && minimized == 0 {
		realize_palette();
	}
	sink.activate(state, minimized);
}

/// A key's event, to the sink; then, for a key down, the characters it
/// made: those of the numeric keypad's keys discarded, the others handled
/// at once (graphsy slot 0x138, each one until none is left).
pub fn on_key(sink: &mut dyn EventSink, key: u32, down: u32) {
	sink.key(key, down);
	if down == 0 {
		return;
	}
	if (first_pad_key..=last_pad_key).contains(&key) {
		while civ3_window::peek(sink, Filter::CHARACTER, true).is_some() {} // 0x102..0x102
		return;
	}
	while Graphsy::pump_char(sink) != 0 {}
}
