//! The engine's part of the message pump, whose pumps are the interface's:
//! the posted timer ticks handled, which `EngineTimer::stop` calls.

use civ3_jgl::graphsy::{EventSink, Graphsy, GraphsyRef};

/// Every engine timer's tick already posted handled through `sink` (graphsy
/// slot 0x150), where the graphics object, `graphics`, is there.
pub fn timer_flush_messages(graphics: Option<GraphsyRef>, sink: &mut dyn EventSink) -> u32 {
	match graphics {
		Some(_) => Graphsy::pump_timers(sink),
		None => 0,
	}
}
