//! jgl.dll's window procedure (0x1003c730) and its handlers
//! (0x1003cc10..0x1003cec0): the window's events to the event sink's
//! slots, and painting. The game's window handler
//! (`civ3_window::Game::window_event`) gives each event here.

use civ3_window::input::{button, key};
use civ3_window::{Event, EventKind, Filter};

use crate::graphsy::{EventSink, JglSystem};
use crate::rect::Rect;

/// The numeric keypad's keys (VK_NUMPAD0 to VK_DIVIDE), whose characters a
/// key down discards.
const FIRST_PAD_KEY: u32 = key::NUMPAD0;
const LAST_PAD_KEY: u32 = key::DIVIDE;

/// The window's handler: jgl.dll's window procedure (0x1003c730), which
/// gives `e` to the exe's event sink.
pub fn window_proc(sink: &mut dyn EventSink, e: &Event) {
	match e.kind {
		EventKind::Size => {
			sink.size(e.width as u32, e.height as u32);
		}
		// The original passes WM_ACTIVATE's low word as the state; the
		// window is only ever activated (1) or not (0), never by a click (2).
		EventKind::Activate => on_activate(sink, u32::from(e.active)),
		EventKind::Paint => on_paint(sink, e.area),
		EventKind::KeyDown => {
			// Only keys that reach the game produce a character. A phone
			// panel can consume the press before this window sees it.
			civ3_window::translate(e);
			on_key(sink, e.key, true);
		}
		EventKind::KeyUp => on_key(sink, e.key, false),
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
			} else if e.button == button::MIDDLE {
				sink.middle_down(e.x, e.y);
			}
		}
		EventKind::ButtonUp => {
			if e.button == button::LEFT {
				sink.left_up(e.x, e.y);
			} else if e.button == button::RIGHT {
				sink.right_up(e.x, e.y);
			} else if e.button == button::MIDDLE {
				sink.middle_up(e.x, e.y);
			}
		}
		EventKind::Wheel => {
			sink.wheel(e.wheel, e.x, e.y);
		}
		EventKind::MapPan => {
			sink.map_pan(e.x, e.y);
		}
		EventKind::MapZoom => {
			sink.map_zoom(e.wheel > 0);
		}
		EventKind::TimerTick => {
			EventSink::timer(sink, e.tick_object);
		}
		_ => {}
	}
}

/// The area to be painted, to the event sink.
pub fn on_paint(sink: &mut dyn EventSink, area: civ3_window::Rect) {
	sink.paint(&mut Rect::from(area));
}

/// The window to be painted whole, and the sink told of its activation
/// `state`, the window never being minimized. The original also realizes
/// the global palette in the window where it is activated, but Windows
/// palettes change no pixel of the game's 16-bit display.
pub fn on_activate(sink: &mut dyn EventSink, state: u32) {
	civ3_window::invalidate(None);
	sink.activate(state, 0);
}

/// A key's event, to the sink; then, for a key down, the characters it
/// made: those of the numeric keypad's keys discarded, the others handled
/// at once (graphsy slot 0x138, each one until none is left).
pub fn on_key(sink: &mut dyn EventSink, key: u32, down: bool) {
	sink.key(key, u32::from(down));
	if !down {
		return;
	}
	if (FIRST_PAD_KEY..=LAST_PAD_KEY).contains(&key) {
		while civ3_window::peek(sink, Filter::CHARACTER, true).is_some() {} // 0x102..0x102
		return;
	}
	while JglSystem::do_char(sink) {}
}
