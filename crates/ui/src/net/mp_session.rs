//! The network game's staging screen (`crate::mp_setup_screen::MpSession`,
//! the global mp_session) as far as the setup's messages and transfers read
//! and write it (`net::setup`), and its results.

pub use crate::mp_setup_screen::MpSession;

// The screen's results (`MpSession::result`), which MpSession::run_session
// returns as the screen's modal loop ends (Window::end_modal_slot): the
// game started, this machine dropped, the host gone, the session full,
// another version.
pub const STARTED: i32 = 1;
pub const KICKED: i32 = 2;
pub const HOST_LEFT: i32 = 3;
pub const FULL: i32 = 4;
pub const BAD_VERSION: i32 = 5;
