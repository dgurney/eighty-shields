//! The staging screen's setup: its poll and the handler of the setup's
//! messages (`net::session_poll`, `net::setup::setup_handle`), what they
//! send (`net::setup_messages`), the files a game transfers
//! (`net::transfers`), the records' and the setup's changes that the
//! handler and the setup screen share (`net::setup::setup_records`), the
//! game's start from the setup (`net::setup::setup_start`) and the
//! resynchronisation (`net::resynch`). The staging screen's methods are
//! `NetSetupWindow`'s; the free functions are these.

pub use crate::net::setup::setup_records::{
	setup_scenario_difficulty, setup_scenario_game_rules, setup_scenario_leader_info,
};
pub use crate::net::transfers::{
	has_valid_tournament_checksum, scenario_load_temp, scenario_write_temp, send_rules_file,
};
