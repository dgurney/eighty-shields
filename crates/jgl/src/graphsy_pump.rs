//! jgl.dll's message pumps, graphsy slots 0x124..0x13c and 0x148..0x150
//! (0x1003d430..0x1003d8ff). Each peek is one of the original's
//! PeekMessageA calls, in its order, for the events' delivery and the
//! virtual clock's advance. The pumps that handle events dispatch them to
//! `sink`, the exe's event sink, through the window procedure
//! (`graphsy_window::handle`, which the game's window handler calls).

use civ3_autotest::WaitSite;
use civ3_window::{Event, EventKind, Filter};

use crate::graphsy::{EventSink, Graphsy};

/// The event handled as Windows' loops handle a message: its character
/// posted for a key down, then it dispatched.
fn handle(sink: &mut dyn EventSink, m: &Event) {
	civ3_window::translate(m);
	civ3_window::dispatch(sink, m);
}

/// One event of the kinds `filter` takes off the queue and handled: whether
/// there was one.
fn pump_one(sink: &mut dyn EventSink, filter: Filter) -> bool {
	let Some(m) = civ3_window::peek(sink, filter, true) else {
		return false;
	};
	handle(sink, &m);
	true
}

/// Every event of those kinds taken off the queue, unhandled.
fn discard(sink: &mut dyn EventSink, filter: Filter) {
	while civ3_window::peek(sink, filter, true).is_some() {}
}

impl Graphsy {
	/// Slot 0x124 (0x1003d430): an event handled (slot 0x128), or, where
	/// there is none, a wait for one: 1.
	pub fn pump_frame(sink: &mut dyn EventSink) -> u32 {
		let _site = WaitSite::enter(0x1003_d430 /* graphsy_pump_frame */);
		let pumped = Self::pump_message(sink);
		if pumped != 0 {
			return pumped;
		}
		u32::from(civ3_window::wait(sink))
	}

	/// Slot 0x128 (0x1003d450): any event taken off the queue and handled:
	/// 1, or 0 where there is none. The original gives the old network
	/// layer's message (0x402) to the event sink's slot 0x34 instead, but
	/// nothing posts it.
	pub fn pump_message(sink: &mut dyn EventSink) -> u32 {
		let _site = WaitSite::enter(0x1003_d450 /* graphsy_pump_message */);
		// 0, 0: every message
		let Some(m) = civ3_window::peek(sink, Filter::ANY, true) else {
			return 0;
		};
		handle(sink, &m);
		1
	}

	/// Slot 0x12c (0x1003d4c0): the first event that is neither a key's nor
	/// the mouse's handled, looked for in the original's message ranges in
	/// their order: 0x00..0xff (a display change, painting), 0x109..0x1ff (a
	/// close, a queued timer's tick), and 0x20b..0xffff (an engine timer's
	/// tick).
	pub fn pump_other(sink: &mut dyn EventSink) -> u32 {
		let _site = WaitSite::enter(0x1003_d4c0 /* graphsy_pump_other */);
		let found = civ3_window::peek(
			sink,
			Filter::only(EventKind::DisplayChange).or(Filter::PAINT),
			false,
		) // 0x00..0xff
		.or_else(|| {
			civ3_window::peek(
				sink,
				Filter::only(EventKind::Close).or(Filter::only(EventKind::Scheduled)),
				false,
			) // 0x109..0x1ff
		})
		.or_else(|| civ3_window::peek(sink, Filter::TIMER_TICK, false)); // 0x20b..0xffff
		let Some(found) = found else {
			return 0;
		};
		// What it found is still first of its kind: no peek takes an event
		// off the queue between, and the host's events that this one takes
		// in add events after it.
		let m = civ3_window::peek(sink, Filter::only(found.kind), true).unwrap_or(found); // its own number, both ends
		handle(sink, &m);
		1
	}

	/// Slot 0x130 (0x1003d5a0): a paint handled: 1, or 0 where there is
	/// none.
	pub fn pump_paint(sink: &mut dyn EventSink) -> u32 {
		let _site = WaitSite::enter(0x1003_d5a0 /* graphsy_pump_paint */);
		u32::from(pump_one(sink, Filter::PAINT)) // 0x0f..0x0f
	}

	/// Slot 0x134 (0x1003d5e0): a key's event (a system key's character
	/// among them) handled: 1, or 0 where there is none.
	pub fn pump_key(sink: &mut dyn EventSink) -> u32 {
		let _site = WaitSite::enter(0x1003_d5e0 /* graphsy_pump_key */);
		u32::from(pump_one(sink, Filter::KEY)) // 0x100..0x108
	}

	/// Slot 0x138 (0x1003d750): a character's event (the window procedure's
	/// key handler's, until none is left) handled: whether there was one.
	pub fn pump_char(sink: &mut dyn EventSink) -> bool {
		let _site = WaitSite::enter(0x1003_d750 /* graphsy_pump_char */);
		pump_one(sink, Filter::CHARACTER) // 0x102..0x102
	}

	/// Slot 0x13c (0x1003d7a0): the mouse's event handled: 1, or 0 where
	/// there is none.
	pub fn pump_mouse(sink: &mut dyn EventSink) -> u32 {
		let _site = WaitSite::enter(0x1003_d7a0 /* graphsy_pump_mouse */);
		u32::from(pump_one(sink, Filter::MOUSE)) // 0x200..0x20a
	}

	/// Slot 0x148 (0x1003d7f0): the keys' events discarded.
	pub fn do_discard_keys(sink: &mut dyn EventSink) -> u32 {
		let _site = WaitSite::enter(0x1003_d7f0 /* graphsy_discard_keys */);
		discard(sink, Filter::KEY); // 0x100..0x108
		0
	}

	/// Slot 0x14c (0x1003d820): the mouse's events discarded.
	pub fn do_discard_mouse(sink: &mut dyn EventSink) -> u32 {
		let _site = WaitSite::enter(0x1003_d820 /* graphsy_discard_mouse */);
		discard(sink, Filter::MOUSE); // 0x200..0x20a
		0
	}

	/// Slot 0x150 (0x1003d8a0): every engine timer's tick handled: 0.
	pub fn pump_timers(sink: &mut dyn EventSink) -> u32 {
		let _site = WaitSite::enter(0x1003_d8a0 /* graphsy_pump_timers */);
		// 0x401..0x401
		while let Some(m) = civ3_window::peek(sink, Filter::TIMER_TICK, true) {
			handle(sink, &m);
		}
		0
	}
}
