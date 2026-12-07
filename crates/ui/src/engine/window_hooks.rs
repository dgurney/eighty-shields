//! The notification hooks that engine windows inherit. The `WindowHooks`
//! base's fields are the first of `Window`'s
//! (`crate::engine::form::Window`); the defaults a new window copies them
//! from are here.

use civ3_base::Fields;
use civ3_engine::audio::SoundRef;

/// What `WindowHooks::reset_hooks` copies into a window: its sounds of its
/// opening, its closing and its events.
#[derive(Fields, Clone, Debug)]
#[save(none)]
pub struct WindowHookDefaults {
	pub hook4: u32,
	#[hash(skip)]
	pub opened_hook: Option<SoundRef>,
	#[hash(skip)]
	pub closed_hook: Option<SoundRef>,
	pub hook8: u32,
	#[hash(skip)]
	pub event_hooks: [Option<SoundRef>; 34],
}

impl Default for WindowHookDefaults {
	fn default() -> Self {
		Self {
			hook4: 0,
			opened_hook: None,
			closed_hook: None,
			hook8: 0,
			event_hooks: [None; 34],
		}
	}
}
