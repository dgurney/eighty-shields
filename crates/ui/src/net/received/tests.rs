//! Checks received-message handlers, network-object resets, and non-host setup
//! message handling on a committed save against the labeled fields and arrays
//! in `tests/expected.txt`. Skipped without `CIV3_DIR`.

use std::fmt::Debug;
use std::path::Path;

use civ3_game::net::mp_player::{self, PlayerData};
use civ3_game::net::multiplayer::LayerState;
use civ3_game::state::find_city;

use crate::city::saved_games::{children, load, report};
use crate::mp_setup_screen::NetSetupWindow;
use crate::net::messages::*;
use crate::net::mp_setup::SessionData;
use crate::net::received::*;
use crate::net::setup_messages::{SetupPlayerMessage, SetupReadyMessage, SetupRecordsMessage};
use crate::state::UiCx;

const SAVE: &str = "iroquois_culture.SAV";
const CHILD_SAVE: &str = "CIV3R_HANDLERS_CHILD_SAVE";

/// An array in chunks, with its range on every line so a mismatch names both
/// its case and its elements.
fn array<T: Debug>(
	lines: &mut Vec<String>,
	case: &str,
	name: &str,
	values: impl IntoIterator<Item = T>,
) {
	let values = values.into_iter().collect::<Vec<_>>();
	for (row, chunk) in values.chunks(16).enumerate() {
		let start = row * 16;
		lines.push(format!(
			"{case} {name}[{start}..{}]={chunk:?}",
			start + chunk.len()
		));
	}
}

fn record_lines(lines: &mut Vec<String>, case: &str, index: u32, player: &PlayerData) {
	lines.push(format!(
		"{case} record[{index}] id={} gender={} slot={} ready={} reserved={} civ={} player={} kind={} repeat_unit_production={}",
		player.id,
		player.gender,
		player.slot,
		player.ready,
		player.reserved,
		player.civ,
		player.player,
		player.kind,
		player.repeat_unit_production
	));
	array(
		lines,
		case,
		&format!("record[{index}].name"),
		player.name.chars.iter().copied(),
	);
	array(
		lines,
		case,
		&format!("record[{index}].formal_name"),
		player.formal_name.chars.iter().copied(),
	);
}

fn setup_lines(lines: &mut Vec<String>, case: &str, s: &SessionData) {
	lines.push(format!(
		"{case} game_type={} game_kind={} game_rules={} aridity={} barbarians={} landmass={} ocean_coverage={} temperature={} age={} world_size={} seed={}",
		s.game_type,
		s.game_kind,
		s.game_rules,
		s.aridity,
		s.barbarians,
		s.landmass,
		s.ocean_coverage,
		s.temperature,
		s.age,
		s.world_size,
		s.seed
	));
	array(
		lines,
		case,
		"rules_file",
		s.rules_file.chars.iter().copied(),
	);
	array(lines, case, "load_path", s.load_path.chars.iter().copied());
	lines.push(format!(
		"{case} rules={:#x} turn_timer={} machine_count={}",
		s.rules, s.turn_timer, s.machine_count
	));
	array(
		lines,
		case,
		"session_address",
		s.session_address.chars.iter().copied(),
	);
	lines.push(format!(
		"{case} difficulty={} turn_limit={} victory_points={} time_limit={} ai_patrol={:#x} version_major={} version_minor={} version_letter={}",
		s.difficulty,
		s.turn_limit,
		s.victory_points,
		s.time_limit,
		s.ai_patrol,
		s.version_major,
		s.version_minor,
		s.version_letter
	));
	array(lines, case, "pad1", s.pad1);
	array(lines, case, "victory", s.victory);
	lines.push(format!(
		"{case} gold_for_capture={} aggression={}",
		s.gold_for_capture, s.aggression
	));
	// Field values alone cannot catch a change to the packet layout.
	let mut wire = [0; SessionData::SIZE as usize];
	civ3_base::layout::save_range(s, 0, SessionData::SIZE, &mut wire);
	for (row, chunk) in wire.chunks(16).enumerate() {
		lines.push(format!("{case} wire +{:#05x} {chunk:02x?}", row * 16));
	}
}

fn mp_lines(lines: &mut Vec<String>, case: &str, cx: &UiCx<'_>) {
	let peer = &cx.gs.mp_peer;
	lines.push(format!(
		"{case} turn_slice={} turn_slice_ms={} turn_slices_between_faction_upkeep={} end_turn_slice={} elimination_slice={}",
		peer.turn_slice, peer.turn_slice_ms, peer.turn_slices_between_faction_upkeep, peer.end_turn_slice, peer.elimination_slice
	));
	lines.push(format!(
		"{case} use_network_player_id={} game_type={} turn_timer={} we_have_not_accepted={} they_have_not_accepted={} pending_deal.message={} pending_deal.civ={}",
		peer.use_network_player_id,
		peer.game_type,
		peer.turn_timer,
		peer.we_have_not_accepted,
		peer.they_have_not_accepted,
		peer.pending_deal.message,
		peer.pending_deal.civ
	));
	array(lines, case, "pauses", peer.pauses);
	array(lines, case, "checked_in", peer.checked_in.iter().copied());
	array(lines, case, "draws", peer.draws.iter().copied());
	array(
		lines,
		case,
		"checked_in_at",
		peer.checked_in_at.iter().copied(),
	);
	array(lines, case, "draw_kept", peer.draw_kept.iter().copied());
	array(lines, case, "meetings.kinds", peer.meetings.kinds);
	array(
		lines,
		case,
		"meetings.asked",
		peer.meetings.asked.iter().copied(),
	);
	array(lines, case, "turn_done", peer.turn_done);
	array(lines, case, "player_marks", peer.player_marks);
	array(lines, case, "audience_wait", peer.audience_wait);
	array(lines, case, "un_votes", peer.un_votes);
	array(lines, case, "run_sent", peer.run_sent);
	array(
		lines,
		case,
		"mp_tech_flags",
		cx.ui.net.mp_tech_flags.iter().copied(),
	);
	array(lines, case, "city_flags", peer.city_flags.iter().copied());
	array(
		lines,
		case,
		"animation_queues.unit",
		peer.animation_queues.unit.iter().take(16).copied(),
	);
	array(
		lines,
		case,
		"mp_abandons.city",
		cx.ui.net.mp_abandons.city.iter().take(16).copied(),
	);
	array(
		lines,
		case,
		"mp_abandons.steps",
		cx.ui.net.mp_abandons.steps.iter().take(16).copied(),
	);
}

fn run(cx: &mut UiCx<'_>) -> Vec<String> {
	let mut lines = Vec::new();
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
	let unit_id = gs.units[unit].id;
	let city_id = gs.cities[city].id;
	cx.gs.multiplayer_state = LayerState::LayerHost;

	cx.ui.net.host.initialize();
	let p = &cx.ui.net.host;
	lines.push(format!(
		"host_initialize go_count={} reserved={:?} started_at={} turn_player={} turn_begun={}",
		p.go_count, p.reserved, p.started_at, p.turn_player, p.turn_begun
	));
	array(&mut lines, "host_initialize", "turn_ended", p.turn_ended);

	crate::net::setup_resets::game_type_reset(cx, true);
	let mut setup = cx.ui.net.mp_setup.clone();
	setup.seed = 0;
	setup_lines(&mut lines, "game_type_reset", &setup);

	cx.ui.net.mp_setup.game_kind = 0;
	crate::net::civ3_peer::initialize(cx);
	mp_lines(&mut lines, "mp_reset", cx);

	let mut m = UpdateFlagsMessage::default();
	for (p, row) in m.contact.iter_mut().enumerate() {
		for (k, contact) in row.iter_mut().enumerate() {
			*contact = (p * 100 + k) as u32;
		}
	}
	received_players::receive_update_flags(cx, &m);
	for p in 0..32 {
		array(
			&mut lines,
			"receive_contacts",
			&format!("players[{p}].contact"),
			cx.gs.players[p].contact,
		);
	}

	let mut m = PalaceUpgradeMessage {
		player: screen,
		achievements: 0x55,
		levels_offered: 3,
		levels_built: 2,
		built: 0x77,
		..Default::default()
	};
	for (k, part) in m.parts.iter_mut().enumerate() {
		*part = (k * 2) as i32;
	}
	received_players::receive_palace_upgrade(cx, &m);
	let palace = &cx.gs.palaces[screen as usize];
	lines.push(format!(
		"receive_palace achievements={:#x} levels_offered={} levels_built={} built={:#x} levels_to_build={}",
		palace.achievements,
		palace.levels_offered,
		palace.levels_built,
		palace.built,
		palace.levels_to_build
	));
	array(&mut lines, "receive_palace", "parts", palace.parts);

	let m = SetHistoryMessage {
		player: screen,
		other,
		bits: 0x13,
		clear: 0,
		..Default::default()
	};
	received_players::receive_set_history(cx, &m);
	let set = cx.gs.players[screen as usize].contact[other as usize];
	let m = SetHistoryMessage {
		player: screen,
		other,
		bits: 0x3,
		clear: 1,
		..Default::default()
	};
	received_players::receive_set_history(cx, &m);
	let cleared = cx.gs.players[screen as usize].contact[other as usize];
	lines.push(format!(
		"receive_diplomacy set={set:#x} cleared={cleared:#x}"
	));

	let m = SetResearchingMessage {
		player: screen,
		bulbs: 77,
		..Default::default()
	};
	received_players::receive_set_researching(cx, &m);
	lines.push(format!(
		"receive_research research_bulbs={}",
		cx.gs.players[screen as usize].research_bulbs
	));

	let m = BuildLastUnitMessage {
		player: screen,
		set: 1,
		..Default::default()
	};
	received_players::receive_build_last_unit(cx, &m);
	lines.push(format!(
		"receive_preferences repeat_unit_production={}",
		cx.gs.players[screen as usize].repeat_unit_production
	));

	let mut m = TechQueueChangeMessage {
		player: screen,
		changed: 0,
		start: 250,
		count: 10,
		..Default::default()
	};
	for i in 0..10 {
		m.items[(250 + i) % 256] = i as i32 + 1;
	}
	received_deals::receive_tech_queue_change(cx, &m);
	let leader = &cx.gs.players[screen as usize];
	lines.push(format!(
		"receive_goals research={} research_bulbs={} start={} count={} changed={}",
		leader.research,
		leader.research_bulbs,
		leader.research_goals.start,
		leader.research_goals.count,
		leader.research_goals.changed
	));
	array(
		&mut lines,
		"receive_goals",
		"research_goals.items",
		leader.research_goals.items.iter().copied(),
	);

	let m = SetFlagsMessage {
		unit: unit_id,
		bits: 0x40,
		..Default::default()
	};
	received_players::receive_set_flags(cx, &m);
	let unit_ref = civ3_game::state::find_unit(cx.gs, unit_id).expect("the unit");
	lines.push(format!(
		"receive_unit_status status={:#x}",
		cx.gs.units[unit_ref].status
	));

	let m = AbandonCityMessage {
		city: city_id,
		player: screen,
		..Default::default()
	};
	received_players::receive_abandon_city(cx, &m);
	received_players::receive_abandon_city(cx, &m);
	let a = &cx.ui.net.mp_abandons;
	array(
		&mut lines,
		"receive_abandon_city",
		"city",
		a.city[..4].iter().copied(),
	);
	array(
		&mut lines,
		"receive_abandon_city",
		"steps",
		a.steps[..4].iter().copied(),
	);
	array(
		&mut lines,
		"receive_abandon_city",
		"player",
		a.player[..4].iter().copied(),
	);

	{
		let peer = &mut cx.gs.mp_peer;
		peer.turn_slice = 77;
		peer.turn_slice_ms = 300;
		peer.checked_in[5] = 1;
		peer.draws[7] = 3;
		peer.audience_wait[3] = 9;
		peer.meetings.kinds[9] = 0x1234;
	}
	cx.ui.net.mp_tech_flags[4] = 1;
	crate::net::resynch::mp_restart(cx);
	mp_lines(&mut lines, "mp_restart", cx);

	// The setup's handler, on a machine that does not host.
	cx.gs.multiplayer_state = LayerState::LayerJoined;
	let session = cx.ui.windows.make::<NetSetupWindow>(cx.es).id;
	{
		let s = cx.ui.windows.part_mut::<NetSetupWindow>(session);
		s.ready = [0; 9];
		s.joined = [0; 9];
		s.owes_record = [0; 9];
		s.joined_at = [0; 9];
	}
	let mut m = SetupRecordsMessage::default();
	for (k, r) in m.records.iter_mut().enumerate() {
		*r = PlayerData::new();
		r.id = (k * 3) as u32;
		r.slot = k as i32;
		r.player = k as i32 + 1;
		r.kind = mp_player::REMOTE;
		r.name.assign(format!("P{k}").as_bytes());
	}
	m.head.kind = SetupRecordsMessage::KIND as u32;
	m.head.size = SetupRecordsMessage::size();
	NetSetupWindow::receive_message(cx, session, &m.to_bytes());
	for k in 0..mp_player::RECORDS {
		record_lines(&mut lines, "handle_setup_records", k, cx.ui.net.record(k));
	}
	let owes = cx.ui.windows.part::<NetSetupWindow>(session).owes_record;
	array(&mut lines, "handle_setup_records", "owes", owes);

	let mut m = SetupPlayerMessage {
		record: PlayerData::new(),
		..Default::default()
	};
	m.record.slot = 2;
	m.record.id = 0x77;
	m.record.civ = 5;
	m.record.name.assign(b"Joiner");
	m.head.kind = SetupPlayerMessage::KIND as u32;
	m.head.size = SetupPlayerMessage::size();
	m.head.from = 2;
	NetSetupWindow::receive_message(cx, session, &m.to_bytes());
	record_lines(&mut lines, "handle_setup_player", 2, cx.ui.net.record(2));
	let s = cx.ui.windows.part::<NetSetupWindow>(session);
	array(&mut lines, "handle_setup_player", "joined", s.joined);
	array(&mut lines, "handle_setup_player", "owes", s.owes_record);
	lines.push(format!("handle_setup_player redraw={}", s.redraw));

	let mut m = SetupReadyMessage {
		slot: 3,
		..Default::default()
	};
	m.head.kind = SetupReadyMessage::KIND as u32;
	m.head.size = SetupReadyMessage::size();
	NetSetupWindow::receive_message(cx, session, &m.to_bytes());
	let s = cx.ui.windows.part::<NetSetupWindow>(session);
	array(&mut lines, "handle_setup_ready", "ready", s.ready);
	cx.ui.windows.free(cx.es, session);
	lines
}

fn run_save(install: &Path, name: &str) {
	// The players' records as the start-up's static initialiser constructs
	// them (mp_player_records_static_initialize), which the game's start-up
	// runs.
	let records = |cx: &mut UiCx<'_>| {
		for k in 0..mp_player::COUNT {
			*cx.ui.net.record_mut(k) = PlayerData::new();
		}
	};
	let mut loaded = load(install, name, records, |_| {});
	let mut cx = loaded.cx();
	for line in run(&mut cx) {
		report(&line);
	}
}

#[test]
fn received_handlers_match_expected() {
	let Some(install) = std::env::var_os("CIV3_DIR") else {
		return;
	};
	if let Ok(name) = std::env::var(CHILD_SAVE) {
		run_save(Path::new(&install), &name);
		return;
	}
	let lines = children(
		"net::received::tests::received_handlers_match_expected",
		CHILD_SAVE,
		&[SAVE],
	);
	civ3_game::testing::assert_lines(
		"received",
		lines,
		include_str!("tests/expected.txt").lines(),
	);
}
