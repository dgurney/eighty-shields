//! Music, interface sounds, and the sound settings. Their functions are
//! `crate::audio_policy`'s.

use civ3_base::{Fields, FixedString};

#[derive(Clone, Default, Fields)]
pub struct MusicTrack {
	pub name: FixedString<24>,
	/// 0x18
	pub introduction_count: i32,
}

/// The part of an audio event the popups' sound hook reads.
#[derive(Clone, Default, Fields)]
pub struct AudioEvent {
	/// 0x104
	#[layout(offset = 0x104)]
	pub sound: i32,
	/// 0x108
	pub enabled: i32,
}
