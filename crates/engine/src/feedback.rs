//! The optional force-feedback wrappers. The original asks Immersion's IFC
//! library for a device of the window's; the remaster has none, so the
//! device stays null, and the project's construction, its file's parsing
//! and its effects' creation are never reached.

use crate::state::EngineState;

pub fn feedback_initialize(es: &mut EngineState, _instance: u32, _window: u32) -> u32 {
	if es.feedback_project != 0 {
		return 0;
	}
	es.feedback_device = 0;
	0
}

pub fn feedback_shutdown() {}

pub fn feedback_play(_name: &[u8]) -> u32 {
	0
}

pub fn feedback_stop(_name: &[u8]) -> u32 {
	0
}

/// Whether a feedback project is open.
pub fn feedback_on(es: &EngineState) -> u32 {
	u32::from(es.feedback_project != 0)
}
