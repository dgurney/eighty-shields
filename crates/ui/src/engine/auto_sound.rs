//! The `AutoSound` base is the first part of every window. Construction and
//! reset copy the per-event sounds from the engine defaults.

use civ3_base::Fields;
use civ3_engine::audio::SoundRef;

/// Indices into `Window::event_hooks` in the order of the original
/// `AutoSound::def_wave_on_*` assignments, starting at window offset 0x14.
pub mod event {
	pub const RESIZE: usize = 0;
	pub const SYS_CLOSE: usize = 1;
	pub const MOUSE_MOVE: usize = 2;
	pub const LEFT_CLICK: usize = 3;
	pub const LEFT_DOWN: usize = 4;
	pub const LEFT_UP: usize = 5;
	pub const RIGHT_CLICK: usize = 6;
	pub const RIGHT_DOWN: usize = 7;
	pub const RIGHT_UP: usize = 8;
	pub const KEY_CLICK: usize = 9;
	pub const KEY_DOWN: usize = 10;
	pub const KEY_UP: usize = 11;
	pub const LEFT_DOUBLE_CLICK: usize = 12;
	pub const RIGHT_DOUBLE_CLICK: usize = 13;
	pub const MOUSE_OVER: usize = 14;
	pub const NC_MOUSE_MOVE: usize = 15;
	pub const NC_LEFT_CLICK: usize = 16;
	pub const NC_LEFT_DOWN: usize = 17;
	pub const NC_LEFT_UP: usize = 18;
	pub const NC_RIGHT_CLICK: usize = 19;
	pub const NC_RIGHT_DOWN: usize = 20;
	pub const NC_RIGHT_UP: usize = 21;
	pub const NC_LEFT_DOUBLE_CLICK: usize = 22;
	pub const NC_RIGHT_DOUBLE_CLICK: usize = 23;
	pub const BUTTON_PRESSED: usize = 24;
	pub const BUTTON_UP: usize = 25;
	pub const BUTTON_DOWN: usize = 26;
	pub const BUTTON_CLICKED: usize = 27;
	pub const SCROLLED: usize = 28;
	pub const SCROLLING: usize = 29;
	pub const MENU: usize = 30;
	pub const CLOSEBOX: usize = 31;
	pub const SELECTED: usize = 32;
	pub const DOUBLE_CLICKED: usize = 33;
}

#[derive(Fields, Clone, Debug)]
#[save(none)]
pub struct AutoSoundDefaults {
	pub move_hook: u32,
	#[hash(skip)]
	pub show_hook: Option<SoundRef>,
	#[hash(skip)]
	pub hide_hook: Option<SoundRef>,
	pub moving_hook: u32,
	#[hash(skip)]
	pub event_hooks: [Option<SoundRef>; 34],
}

impl Default for AutoSoundDefaults {
	fn default() -> Self {
		Self {
			move_hook: 0,
			show_hook: None,
			hide_hook: None,
			moving_hook: 0,
			event_hooks: [None; 34],
		}
	}
}
