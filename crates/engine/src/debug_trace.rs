//! The debug trace, defined in `audio_helpers`.

pub use crate::audio_helpers::debug_trace;

/// The same as a list's on_select, which passes a row's id that it ignores.
pub fn debug_trace_id(_id: i32) {
	debug_trace();
}
