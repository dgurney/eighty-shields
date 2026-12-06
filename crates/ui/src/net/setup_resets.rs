//! The network game's resets as a new game's setup begins, which the main
//! menu's network and hotseat games and 0x00484dc0 reset before they fill
//! them (`net::setup`).

pub use crate::net::setup::setup_resets::game_type_reset;
