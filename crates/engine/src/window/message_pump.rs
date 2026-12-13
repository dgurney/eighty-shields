//! The engine's part of the message pump, whose pumps are the interface's:
//! the posted timer ticks handled, which `EngineTimer::stop` calls.

use civ3_jgl::graphsy::{EventSink, JglSystem, JglSystemRef};

/// Every engine timer's tick already posted handled through `sink` (graphsy
/// slot 0x150), where the graphics object, `graphics`, is there.
pub fn timer_flush_messages(graphics: Option<JglSystemRef>, sink: &mut dyn EventSink) {
	if graphics.is_some() {
		JglSystem::flush_timer(sink);
	}
}
