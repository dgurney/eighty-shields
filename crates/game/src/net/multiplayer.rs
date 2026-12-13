//! What game code asks of the network layer, whether a multiplayer game is on
//! and whether this machine hosts it, from the layer's state
//! (`multiplayer_state`, 0x009afd74, which the game's state holds and the
//! network layer writes). Hot seat and PBEM games host a session only from
//! their setup to Launch, where game_start closes it (mp_host_end, 0x0047b520,
//! whose mp_close, 0x00499940, sets the state to none at 0x00499c3a): while
//! they are played these are false, as in a single-player game.

use crate::state::GameState;

// The lobby's game types, in the order of the game type labels. Hotseat
// and play by email use the last two values during setup.
pub const SIMULTANEOUS_MOVES: i32 = 0;
pub const TURN_BASED: i32 = 1;
pub const TURNLESS: i32 = 2;
pub const HOTSEAT: i32 = 3;
pub const EMAIL: i32 = 4;

/// The session's states (`multiplayer_state`): none, the layer started,
/// hosting under way, joining under way, hosting, joined, and closing
/// (0x00499d00, 0x0049a920, 0x0049ab90, 0x00499940). The layer's header
/// (`civ3_ui::net::layer`) keeps the rest of the layer.
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
#[repr(i32)]
pub enum LayerState {
	#[default]
	LayerNone = 0,
	LayerStarted = 1,
	LayerHosting = 2,
	LayerJoining = 3,
	LayerHost = 4,
	LayerJoined = 5,
	LayerClosing = 6,
}

pub fn is_multiplayer(gs: &GameState) -> bool {
	let state = gs.multiplayer_state;
	state == LayerState::LayerHost || state == LayerState::LayerJoined
}

/// The host counts from the call to Host on, while is_multiplayer counts a
/// session only once Host or Connect has returned.
pub fn is_multiplayer_host(gs: &GameState) -> bool {
	let state = gs.multiplayer_state;
	state == LayerState::LayerHost || state == LayerState::LayerHosting
}

/// The original calls is_multiplayer and inverts al.
pub fn is_single_player(gs: &GameState) -> bool {
	!is_multiplayer(gs)
}
