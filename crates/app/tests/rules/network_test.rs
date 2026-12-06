//! The network layer's queries of its phase.

use civ3_game::net::multiplayer::{
	LayerState, is_multiplayer, is_multiplayer_host, is_single_player,
};
use civ3_game::state::GameState;
use civ3_ui::net::layer_state::layer_is_multiplayer;

use crate::harness::{Harness, Record, TestEntry, rule_test};

fn test_network_phases(h: &mut Harness, query: fn(&GameState) -> bool) {
	h.load_save("saves/rome_multiplayer.SAV");
	let previous = h.gs.multiplayer_state;
	// Original layer startup, host, join and close write these phases
	// (0x00499f89, 0x0049aa15/0x0049aa3d, 0x0049ac44/0x0049ac9f,
	// 0x004999d1/0x00499c3a). The queries read only this field.
	for (name, value) in [
		("none", LayerState::layer_none),
		("started", LayerState::layer_started),
		("hosting", LayerState::layer_hosting),
		("joining", LayerState::layer_joining),
		("host", LayerState::layer_host),
		("joined", LayerState::layer_joined),
		("closing", LayerState::layer_closing),
	] {
		h.gs.multiplayer_state = value;
		let answer = query(&h.gs);
		h.gs.multiplayer_state = previous;
		h.check(name, Record::new().add("answer", answer));
	}
}

fn test_is_multiplayer(h: &mut Harness) {
	test_network_phases(h, is_multiplayer);
}

fn test_is_multiplayer_host(h: &mut Harness) {
	test_network_phases(h, is_multiplayer_host);
}

fn test_is_single_player(h: &mut Harness) {
	test_network_phases(h, is_single_player);
}

fn test_layer_is_multiplayer(h: &mut Harness) {
	test_network_phases(h, |gs| layer_is_multiplayer(gs) != 0);
}

pub const TESTS: &[TestEntry] = &[
	rule_test!(
		"network",
		"is_multiplayer",
		"0x00499fe0",
		test_is_multiplayer
	),
	rule_test!(
		"network",
		"is_multiplayer_host",
		"0x00499fc0",
		test_is_multiplayer_host
	),
	rule_test!(
		"network",
		"is_single_player",
		"0x0047b540",
		test_is_single_player
	),
	rule_test!(
		"network",
		"mp_layer_is_multiplayer",
		"0x0047b530",
		test_layer_is_multiplayer
	),
];
