//! Checks multiplayer message senders on a committed save against the labeled
//! byte dumps in `tests/expected.txt`.
//!
//! Loads the save as session host with a started network game (type 2, step
//! 10, records 1 and 2 mapped to the local loopback player), invokes each
//! sender, and compares each emitted message's destination, kind, size, and
//! bytes. It zeroes `sequence`, `sent_at`, `peer_id`, `receive_buffer_handle`,
//! and `sender_context`, plus `turn_slice_elapsed_ms` for untimed messages.
//! Skipped without `CIV3_DIR`.

use std::path::Path;

use civ3_game::net::message::MessageKind;
use civ3_game::net::multiplayer::LayerState;
use civ3_game::state::find_city;

use crate::city::saved_games::{children, load, report};
use crate::mp_setup_screen::NetSetupWindow;
use crate::net::message::read_head;
use crate::net::mp_setup;
use crate::net::senders::*;
use crate::state::UiCx;

/// The save the senders run on.
const SAVE: &str = "iroquois_culture.SAV";
const CHILD_SAVE: &str = "CIV3R_SENDERS_CHILD_SAVE";

/// The messages the session hands back.
#[derive(Default)]
struct Capture {
	messages: Vec<Vec<u8>>,
}

impl civ3_net::Listener for Capture {
	fn event(&mut self, event: civ3_net::Event) {
		if let civ3_net::Event::Received(_, data) = event {
			self.messages.push(data);
		}
	}
	fn join_query(&mut self, _: &[u8]) -> civ3_net::Answer {
		civ3_net::Answer::default()
	}
	fn find_query(&mut self, _: &[u8]) -> civ3_net::Answer {
		civ3_net::Answer::default()
	}
}

/// A sent message's summary and normalized bytes, sixteen per labeled line.
fn message_lines(name: &str, index: usize, message: &[u8]) -> Vec<String> {
	let head = read_head(message);
	let label = format!("{name}[{index}]");
	let mut lines = vec![format!(
		"{label} to={} kind={:#x} size={:#x}",
		head.to, head.kind, head.size
	)];
	let mut bytes = message.to_vec();
	bytes[0x14..0x28].fill(0);
	let timed = [
		MessageKind::UnitUpkeep,
		MessageKind::AiAction,
		MessageKind::CityUpkeep,
		MessageKind::FactionUpkeep,
		MessageKind::SaveGame,
	];
	if !timed.iter().any(|&k| k as u32 == head.kind) {
		bytes[0x2c..0x30].fill(0);
	}
	for (row, chunk) in bytes.chunks(16).enumerate() {
		let hex = chunk
			.iter()
			.map(|byte| format!("{byte:02x}"))
			.collect::<Vec<_>>()
			.join(" ");
		lines.push(format!("{label} {:04x}: {hex}", row * 16));
	}
	lines
}

/// The session's state as both programs make it.
fn prepare(cx: &mut UiCx<'_>, id: u32, other: i32) {
	cx.gs.multiplayer_state = LayerState::LayerHost;
	let peer = &mut cx.gs.mp_peer;
	peer.turn_slices_since_reset = 3;
	peer.turn_slice = 10;
	peer.turn_slices_between_faction_upkeep = 4;
	peer.turn_begun = 1;
	peer.turn_slice_started_at = 0;
	let net = &mut cx.ui.net;
	net.mp_setup.game_type = mp_setup::TURNLESS;
	net.mp_setup.turn_timer = 1;
	net.mp_local_id = id;
	net.mp_host_id = id;
	let screen = cx.ui.screen_player();
	let net = &mut cx.ui.net;
	net.record_mut(1).id = id;
	net.record_mut(1).player = screen;
	net.record_mut(2).id = id;
	net.record_mut(2).player = other;
}

/// The screen player's first unit and city, and the first other player in
/// the game.
fn pick(cx: &UiCx<'_>) -> (civ3_game::unit::UnitRef, civ3_game::city::CityRef, i32) {
	let screen = cx.ui.screen_player();
	let gs = &*cx.gs;
	let unit = (0..=gs.unit_list.last)
		.filter_map(|k| gs.unit_list.object(k))
		.find(|&u| gs.units[u].owner == screen)
		.expect("a unit of the screen player's");
	let city = (0..=gs.city_list.last)
		.filter_map(|k| find_city(gs, k))
		.find(|&c| i32::from(gs.cities[c].owner) == screen)
		.expect("a city of the screen player's");
	let other = (1..32)
		.find(|&p| {
			p != screen
				&& gs.game.active_players & civ3_base::x86::bit(gs.players[p as usize].id) != 0
		})
		.expect("another player in the game");
	(unit, city, other)
}

/// Each sender of the list called, and the lines of the messages it sent.
fn run(cx: &mut UiCx<'_>) -> Vec<String> {
	let mut capture = Capture::default();
	assert_eq!(civ3_net::start(), civ3_net::Status::Ok);
	let description = civ3_net::Description {
		name: b"u20".to_vec(),
		..Default::default()
	};
	let local = civ3_net::PlayerInfo {
		name: b"host".to_vec(),
		..Default::default()
	};
	assert_eq!(
		civ3_net::host(&mut capture, description, local),
		civ3_net::Status::Ok
	);
	civ3_net::dispatch(&mut capture);
	capture.messages.clear();
	cx.ui.net.session.started = true;
	let (unit, city, other) = pick(cx);
	prepare(cx, 1, other);
	let screen = cx.ui.screen_player();
	let unit_id = cx.gs.units[unit].id;
	let (ux, uy) = (cx.gs.units[unit].x, cx.gs.units[unit].y);
	let city_id = cx.gs.cities[city].id;
	let mut lines = Vec::new();
	let mut step = |cx: &mut UiCx<'_>, name: &str, f: &dyn Fn(&mut UiCx<'_>)| {
		f(cx);
		let mut index = 0;
		// What a pump of the window's events handed the layer's queue while
		// the sender ran came back first.
		while let Some(message) = crate::net::layer_state::message_next(cx, 0) {
			lines.extend(message_lines(name, index, &message));
			index += 1;
		}
		civ3_net::dispatch(&mut capture);
		for message in capture.messages.drain(..) {
			lines.extend(message_lines(name, index, &message));
			index += 1;
		}
	};
	step(cx, "send_end_of_game", &|cx| send_end_of_game(cx));
	step(cx, "send_hurry_production", &|cx| {
		send_hurry_production(cx, city_id, 2)
	});
	step(cx, "send_rename_unit", &|cx| {
		send_rename_unit(cx, unit_id, b"Rex")
	});
	step(cx, "send_end_deals", &|cx| send_end_deals(cx, other));
	step(cx, "send_unit_activate", &|cx| send_unit_activate(cx, unit));
	step(cx, "send_goto", &|cx| send_goto(cx, unit, ux + 1, uy));
	step(cx, "send_teleport", &|cx| {
		send_teleport(cx, unit, None, 3, 4)
	});
	step(cx, "send_tax_change", &|cx| send_tax_change(cx, -2, 1));
	step(cx, "send_city_queue_change", &|cx| {
		send_city_queue_change(cx, city, 2, 5, 1, 1, 0)
	});
	step(cx, "send_city_rename", &|cx| {
		send_city_rename(cx, city, b"Newname")
	});
	step(cx, "send_change_order", &|cx| {
		send_change_order(cx, unit_id, 3)
	});
	step(cx, "send_citizen_click", &|cx| {
		send_citizen_click(cx, 1, city_id, 2)
	});
	step(cx, "send_diplo_exit", &|cx| {
		send_diplo_exit(cx, other, true)
	});
	step(cx, "send_espionage_mission", &|cx| {
		send_espionage_mission(cx, 30, city_id, -1, 100, 4, 2)
	});
	step(cx, "send_construct_to", &|cx| {
		send_construct_to(cx, unit_id, 5, 6, 0x13)
	});
	step(cx, "send_revolution", &|cx| send_revolution(cx, screen));
	step(cx, "send_right_click_citizen", &|cx| {
		send_right_click_citizen(cx, city_id, -1, 2, -1, 1)
	});
	step(cx, "send_upgrade_all", &|cx| {
		send_upgrade_all(cx, screen, 3)
	});
	step(cx, "send_mobilization_level", &|cx| {
		send_mobilization_level(cx, screen, 1)
	});
	step(cx, "send_stack_remove", &|cx| {
		send_stack_remove(cx, unit_id)
	});
	step(cx, "send_change_governor", &|cx| {
		let general: Vec<i32> = (1..=14).collect();
		let production: Vec<i32> = (1..=30).map(|k| k * 3).collect();
		send_change_governor(cx, city_id, screen, &general, &production)
	});
	step(cx, "send_set_memory", &|cx| {
		send_set_memory(cx, screen, other, 2, 7)
	});
	step(cx, "send_cancel_peace", &|cx| {
		send_cancel_peace(cx, screen, other)
	});
	step(cx, "send_declare_war", &|cx| {
		send_declare_war(cx, screen, other)
	});
	step(cx, "send_create_unit", &|cx| {
		send_create_unit(cx, screen, 4, 2, 7, 8)
	});
	step(cx, "send_animation", &|cx| {
		send_animation(cx, unit_id, 3, -1, 1, 4, 9, 10, 1, -1)
	});
	step(cx, "send_whose_turn", &|cx| send_whose_turn(cx, other));
	step(cx, "send_fortify_all", &|cx| send_fortify_all(cx, unit_id));
	step(cx, "send_wake_all", &|cx| send_wake_all(cx, unit_id));
	step(cx, "send_set_rally_point", &|cx| {
		send_set_rally_point(cx, city_id, 11, 12)
	});
	step(cx, "send_bombard_defend", &|cx| {
		send_bombard_defend(cx, unit_id, unit_id + 1)
	});
	step(cx, "send_nuke_detonate", &|cx| {
		send_nuke_detonate(cx, unit_id, 5, 6, -1, &[1, 2, 3, 4, 5, 6, 7, 8], 0)
	});
	step(cx, "send_cruise_cleanup", &|cx| {
		send_cruise_cleanup(cx, unit_id, 5, 6)
	});
	step(cx, "send_cruise_detonate", &|cx| {
		send_cruise_detonate(cx, unit_id, 3)
	});
	step(cx, "send_interception", &|cx| {
		send_interception(cx, unit_id, 7, 5, 6)
	});
	step(cx, "send_bombing_run", &|cx| {
		send_bombing_run(cx, unit_id, 5, 6, 2)
	});
	step(cx, "send_diplo_adjust_mood", &|cx| {
		send_diplo_adjust_mood(cx, screen, other, 1)
	});
	step(cx, "send_build_last_unit", &|cx| {
		send_build_last_unit(cx, screen, 1)
	});
	step(cx, "send_wake_transported", &|cx| {
		send_wake_transported(cx, unit_id)
	});
	step(cx, "send_set_researching", &|cx| {
		send_set_researching(cx, 55)
	});
	step(cx, "send_eliminate_player", &|cx| {
		send_eliminate_player(cx, other)
	});
	step(cx, "send_set_history", &|cx| {
		send_set_history(cx, screen, other, 0x13, 1)
	});
	step(cx, "send_complete_bombard", &|cx| {
		send_complete_bombard(cx, unit_id, 1, 5, 6, other)
	});
	step(cx, "send_promote", &|cx| send_promote(cx, unit_id, 2));
	step(cx, "send_set_flags", &|cx| {
		send_set_flags(cx, unit_id, 0x40)
	});
	step(cx, "send_add_unit_battle", &|cx| {
		send_add_unit_battle(cx, unit_id, 5, 6, 3)
	});
	step(cx, "send_stop_deal", &|cx| {
		send_stop_deal(cx, screen, other, 2, 3, 4)
	});
	step(cx, "send_drop_player", &|cx| send_drop_player(cx, 2));
	step(cx, "send_set_continent_rally_point", &|cx| {
		send_set_continent_rally_point(cx, city_id, 5, 6)
	});
	step(cx, "send_load_transport", &|cx| {
		send_load_transport(cx, unit_id, 9)
	});
	step(cx, "send_kill_unit", &|cx| {
		send_kill_unit(cx, unit_id, other, 1, 0, 1, 0)
	});
	step(cx, "send_tech_achieved", &|cx| {
		send_tech_achieved(cx, screen, 3, 1, 0, 1)
	});
	step(cx, "send_abandon_city", &|cx| {
		send_abandon_city(cx, city_id, screen, 3)
	});
	step(cx, "send_pause", &|cx| send_pause(cx, screen));
	step(cx, "send_governor_settings", &|cx| {
		send_governor_settings(cx, city_id, screen)
	});
	step(cx, "send_unit_upkeep", &|cx| send_unit_upkeep(cx, unit, 7));
	step(cx, "send_ai_action", &|cx| send_ai_action(cx, unit, 7));
	step(cx, "send_city_upkeep", &|cx| send_city_upkeep(cx, city_id));
	step(cx, "send_faction_upkeep", &|cx| send_faction_upkeep(cx, 5));
	step(cx, "send_new_deal", &|cx| {
		let theirs: Vec<[i32; 3]> = (0..0x264)
			.map(|k| if k < 3 { [k, k + 1, k + 2] } else { [-1; 3] })
			.collect();
		let ours: Vec<[i32; 3]> = (0..0x264)
			.map(|k| if k < 2 { [k + 5, 0, 9] } else { [-1; 3] })
			.collect();
		send_new_deal(cx, screen, other, &theirs, &ours)
	});
	step(cx, "send_contact_civ", &|cx| {
		send_contact_civ(cx, screen, other)
	});
	step(cx, "send_call_diplo_vote", &|cx| send_call_diplo_vote(cx));
	step(cx, "send_bombard", &|cx| {
		send_bombard(cx, unit_id, ux, uy, 0)
	});
	step(cx, "send_cursor_action", &|cx| {
		send_cursor_action(cx, unit_id, 5, 6, 2)
	});
	step(cx, "send_unit_action", &|cx| {
		send_unit_action(cx, unit_id, 4)
	});
	step(cx, "send_end_turn", &|cx| {
		cx.ui.net.mp_setup.game_type = mp_setup::SIMULTANEOUS_MOVES;
		send_end_turn(cx);
		cx.ui.net.mp_setup.game_type = mp_setup::TURNLESS;
	});
	step(cx, "send_player", &|cx| {
		let session = cx.ui.windows.make::<NetSetupWindow>(cx.es).id;
		NetSetupWindow::send_player(cx, 1);
		cx.ui.windows.free(cx.es, session);
	});
	step(cx, "send_rules_file", &|cx| {
		crate::net::transfers::send_rules_file(cx, 2)
	});
	cx.ui.net.session.started = false;
	civ3_net::leave(&mut capture);
	civ3_net::stop();
	lines
}

fn run_save(install: &Path, name: &str) {
	// The players' records as the start-up's static initialiser constructs
	// them (mp_player_records_static_initialize), which the game's start-up
	// runs.
	let records = |cx: &mut UiCx<'_>| {
		for k in 0..civ3_game::net::mp_player::COUNT {
			*cx.ui.net.record_mut(k) = civ3_game::net::mp_player::PlayerData::new();
		}
	};
	let mut loaded = load(install, name, records, |_| {});
	let mut cx = loaded.cx();
	for line in run(&mut cx) {
		report(&line);
	}
}

#[test]
fn senders_match_expected() {
	let Some(install) = std::env::var_os("CIV3_DIR") else {
		return;
	};
	if let Ok(name) = std::env::var(CHILD_SAVE) {
		run_save(Path::new(&install), &name);
		return;
	}
	let lines = children(
		"net::senders::tests::senders_match_expected",
		CHILD_SAVE,
		&[SAVE],
	);
	civ3_game::testing::assert_lines("senders", lines, include_str!("tests/expected.txt").lines());
}
