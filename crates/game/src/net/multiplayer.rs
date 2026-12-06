//! What game code asks of the network layer, whether a multiplayer game is on
//! and whether this machine hosts it, from the layer's state
//! (`multiplayer_state`, 0x009afd74, which the game's state holds and the
//! network layer writes). Hot seat and PBEM games host a session only from
//! their setup to Launch, where game_start closes it (mp_host_end, 0x0047b520,
//! whose mp_close, 0x00499940, sets the state to none at 0x00499c3a): while
//! they are played these are false, as in a single-player game.

use crate::state::GameState;

/// The session's states (`multiplayer_state`): none, the layer started,
/// hosting under way, joining under way, hosting, joined, and closing
/// (0x00499d00, 0x0049a920, 0x0049ab90, 0x00499940). The layer's header
/// (`civ3_ui::net::layer`) keeps the rest of the layer.
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
#[repr(i32)]
pub enum LayerState {
	#[default]
	layer_none = 0,
	layer_started = 1,
	layer_hosting = 2,
	layer_joining = 3,
	layer_host = 4,
	layer_joined = 5,
	layer_closing = 6,
}

pub fn is_multiplayer(gs: &GameState) -> bool {
	let state = gs.multiplayer_state;
	state == LayerState::layer_host || state == LayerState::layer_joined
}

/// The host counts from the call to Host on, while is_multiplayer counts a
/// session only once Host or Connect has returned.
pub fn is_multiplayer_host(gs: &GameState) -> bool {
	let state = gs.multiplayer_state;
	state == LayerState::layer_host || state == LayerState::layer_hosting
}

/// The original calls is_multiplayer and inverts al.
pub fn is_single_player(gs: &GameState) -> bool {
	!is_multiplayer(gs)
}
