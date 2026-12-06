//! jgl.dll's start-up (0x10050260), which initializes the display-mode
//! list's growth factor.

use crate::state::JglState;

/// The display's modes listed with a growth of 1, before the engine obtains
/// its graphics interface (`graphsy::open_graphics`). The original's runs
/// once a process; nothing else writes the growth, so setting it again
/// changes nothing.
pub fn initialize_display_lists(jgl: &mut JglState) {
	jgl.display_modes.growth = 1;
}

/// DllMain's attach: the display lists initialized: 1.
pub fn attach(jgl: &mut JglState, _instance: u32, _reason: u32, _reserved: u32) -> u32 {
	initialize_display_lists(jgl);
	1
}
