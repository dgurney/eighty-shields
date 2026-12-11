//! Checks received-message handlers, network-object resets, and non-host setup
//! message handling on a committed save against the labeled fields and arrays
//! in `tests/readable.txt`. Skipped without `CIV3_DIR`.

use std::fmt::Debug;
use std::path::Path;

use civ3_game::net::mp_player::{self, Record};
use civ3_game::net::multiplayer::LayerState;
use civ3_game::state::find_city;

use crate::city::saved_games::{children, load, report};
use crate::mp_setup_screen::MpSession;
use crate::net::messages::*;
use crate::net::mp_setup::MpSetup;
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

fn record_lines(lines: &mut Vec<String>, case: &str, index: u32, r: &Record) {
	lines.push(format!(
		"{case} record[{index}] id={} gender={} slot={} ready={} unknown_628={} civ={} player={} kind={} repeat_unit_production={}",
		r.id,
		r.gender,
		r.slot,
		r.ready,
		r.unknown_628,
		r.civ,
		r.player,
		r.kind,
		r.repeat_unit_production
	));
	array(
		lines,
		case,
		&format!("record[{index}].name"),
		r.name.chars.iter().copied(),
	);
	array(
		lines,
		case,
		&format!("record[{index}].formal_name"),
		r.formal_name.chars.iter().copied(),
	);
}

fn setup_lines(lines: &mut Vec<String>, case: &str, s: &MpSetup) {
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
}

fn mp_lines(lines: &mut Vec<String>, case: &str, cx: &UiCx<'_>) {
	let m = &cx.gs.mp_object;
	lines.push(format!(
		"{case} step={} latency={} interval={} end_turn_step={} elimination_step={}",
		m.step, m.latency, m.interval, m.end_turn_step, m.elimination_step
	));
	lines.push(format!(
		"{case} unknown_1c={} game_type={} turn_timer={} we_have_not_accepted={} they_have_not_accepted={} pending_deal.message={} pending_deal.civ={}",
		m.unknown_1c,
		m.game_type,
		m.turn_timer,
		m.we_have_not_accepted,
		m.they_have_not_accepted,
		m.pending_deal.message,
		m.pending_deal.civ
	));
	array(lines, case, "pauses", m.pauses);
	array(lines, case, "go_replied", m.go_replied.iter().copied());
	array(lines, case, "draws", m.draws.iter().copied());
	array(
		lines,
		case,
		"go_replied_at",
		m.go_replied_at.iter().copied(),
	);
	array(lines, case, "draw_kept", m.draw_kept.iter().copied());
	array(lines, case, "meetings.kinds", m.meetings.kinds);
	array(
		lines,
		case,
		"meetings.asked",
		m.meetings.asked.iter().copied(),
	);
	array(lines, case, "turn_done", m.turn_done);
	array(lines, case, "player_marks", m.player_marks);
	array(lines, case, "audience_wait", m.audience_wait);
	array(lines, case, "un_votes", m.un_votes);
	array(lines, case, "run_sent", m.run_sent);
	array(
		lines,
		case,
		"mp_tech_flags",
		cx.ui.net.mp_tech_flags.iter().copied(),
	);
	array(lines, case, "city_flags", m.city_flags.iter().copied());
	array(
		lines,
		case,
		"animation_queues.unit",
		m.animation_queues.unit.iter().take(16).copied(),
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
			p != screen && gs.game.player_bits & civ3_base::x86::bit(gs.players[p as usize].id) != 0
		})
		.expect("another player in the game");
	let unit_id = gs.units[unit].id;
	let city_id = gs.cities[city].id;
	cx.gs.multiplayer_state = LayerState::LayerHost;

	cx.ui.net.mp_players_state.reset();
	let p = &cx.ui.net.mp_players_state;
	lines.push(format!(
		"mp_players_reset gos={} unknown_04={} unknown_08={} unknown_0c={} started_at={} turn_player={} turn_begun={}",
		p.gos,
		p.unknown_04,
		p.unknown_08,
		p.unknown_0c,
		p.started_at,
		p.turn_player,
		p.turn_begun
	));
	array(&mut lines, "mp_players_reset", "turn_ended", p.turn_ended);

	crate::net::setup_resets::game_type_reset(cx, true);
	let mut setup = cx.ui.net.mp_setup.clone();
	setup.seed = 0;
	setup_lines(&mut lines, "game_type_reset", &setup);

	cx.ui.net.mp_setup.game_kind = 0;
	crate::net::mp_object::reset(cx);
	mp_lines(&mut lines, "mp_reset", cx);

	let mut m = ContactsMessage::default();
	for p in 0..32 {
		for k in 0..32 {
			m.contact[p][k] = (p * 100 + k) as u32;
		}
	}
	received_players::receive_contacts(cx, &m);
	for p in 0..32 {
		array(
			&mut lines,
			"receive_contacts",
			&format!("players[{p}].contact"),
			cx.gs.players[p].contact,
		);
	}

	let mut m = PalaceMessage {
		player: screen,
		achievements: 0x55,
		levels_offered: 3,
		levels_built: 2,
		built: 0x77,
		..Default::default()
	};
	for k in 0..32 {
		m.parts[k] = (k * 2) as i32;
	}
	received_players::receive_palace(cx, &m);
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

	let m = DiplomacyMessage {
		player: screen,
		other,
		bits: 0x13,
		clear: 0,
		..Default::default()
	};
	received_players::receive_diplomacy(cx, &m);
	let set = cx.gs.players[screen as usize].contact[other as usize];
	let m = DiplomacyMessage {
		player: screen,
		other,
		bits: 0x3,
		clear: 1,
		..Default::default()
	};
	received_players::receive_diplomacy(cx, &m);
	let cleared = cx.gs.players[screen as usize].contact[other as usize];
	lines.push(format!(
		"receive_diplomacy set={set:#x} cleared={cleared:#x}"
	));

	let m = ResearchMessage {
		player: screen,
		bulbs: 77,
		..Default::default()
	};
	received_players::receive_research(cx, &m);
	lines.push(format!(
		"receive_research research_bulbs={}",
		cx.gs.players[screen as usize].research_bulbs
	));

	let m = PreferencesMessage {
		player: screen,
		set: 1,
		..Default::default()
	};
	received_players::receive_preferences(cx, &m);
	lines.push(format!(
		"receive_preferences repeat_unit_production={}",
		cx.gs.players[screen as usize].repeat_unit_production
	));

	let mut m = GoalsMessage {
		player: screen,
		changed: 0,
		start: 250,
		count: 10,
		..Default::default()
	};
	for i in 0..10 {
		m.items[(250 + i) % 256] = i as i32 + 1;
	}
	received_deals::receive_goals(cx, &m);
	let p = &cx.gs.players[screen as usize];
	lines.push(format!(
		"receive_goals research={} research_bulbs={} start={} count={} changed={}",
		p.research,
		p.research_bulbs,
		p.research_goals.start,
		p.research_goals.count,
		p.research_goals.changed
	));
	array(
		&mut lines,
		"receive_goals",
		"research_goals.items",
		p.research_goals.items.iter().copied(),
	);

	let m = UnitStatusMessage {
		unit: unit_id,
		bits: 0x40,
		..Default::default()
	};
	received_players::receive_unit_status(cx, &m);
	let u = civ3_game::state::find_unit(cx.gs, unit_id).expect("the unit");
	lines.push(format!(
		"receive_unit_status status={:#x}",
		cx.gs.units[u].status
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
		let m = &mut cx.gs.mp_object;
		m.step = 77;
		m.latency = 300;
		m.go_replied[5] = 1;
		m.draws[7] = 3;
		m.audience_wait[3] = 9;
		m.meetings.kinds[9] = 0x1234;
	}
	cx.ui.net.mp_tech_flags[4] = 1;
	crate::net::resynch::mp_restart(cx);
	mp_lines(&mut lines, "mp_restart", cx);

	// The setup's handler, on a machine that does not host.
	cx.gs.multiplayer_state = LayerState::LayerJoined;
	let session = cx.ui.windows.make::<MpSession>(cx.es).id;
	{
		let s = cx.ui.windows.part_mut::<MpSession>(session);
		s.ready = [0; 9];
		s.joined = [0; 9];
		s.owes_record = [0; 9];
		s.joined_at = [0; 9];
	}
	let mut m = SetupRecordsMessage::default();
	for k in 0..mp_player::RECORDS as usize {
		let r = &mut m.records[k];
		*r = Record::new();
		r.id = (k * 3) as u32;
		r.slot = k as i32;
		r.player = k as i32 + 1;
		r.kind = mp_player::REMOTE;
		r.name.assign(format!("P{k}").as_bytes());
	}
	m.head.kind = SetupRecordsMessage::KIND as u32;
	m.head.size = SetupRecordsMessage::size();
	MpSession::handle(cx, session, &m.to_bytes());
	for k in 0..mp_player::RECORDS {
		record_lines(&mut lines, "handle_setup_records", k, cx.ui.net.record(k));
	}
	let owes = cx.ui.windows.part::<MpSession>(session).owes_record;
	array(&mut lines, "handle_setup_records", "owes", owes);

	let mut m = SetupPlayerMessage {
		record: Record::new(),
		..Default::default()
	};
	m.record.slot = 2;
	m.record.id = 0x77;
	m.record.civ = 5;
	m.record.name.assign(b"Joiner");
	m.head.kind = SetupPlayerMessage::KIND as u32;
	m.head.size = SetupPlayerMessage::size();
	m.head.from = 2;
	MpSession::handle(cx, session, &m.to_bytes());
	record_lines(&mut lines, "handle_setup_player", 2, cx.ui.net.record(2));
	let s = cx.ui.windows.part::<MpSession>(session);
	array(&mut lines, "handle_setup_player", "joined", s.joined);
	array(&mut lines, "handle_setup_player", "owes", s.owes_record);
	lines.push(format!("handle_setup_player redraw={}", s.redraw));

	let mut m = SetupReadyMessage {
		slot: 3,
		..Default::default()
	};
	m.head.kind = SetupReadyMessage::KIND as u32;
	m.head.size = SetupReadyMessage::size();
	MpSession::handle(cx, session, &m.to_bytes());
	let s = cx.ui.windows.part::<MpSession>(session);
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
			*cx.ui.net.record_mut(k) = Record::new();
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
	let expected: Vec<&str> = include_str!("tests/readable.txt").lines().collect();
	for (k, (got, want)) in lines.iter().zip(&expected).enumerate() {
		let case = got.split_whitespace().next().unwrap_or("unknown");
		let expected_case = want.split_whitespace().next().unwrap_or("unknown");
		assert_eq!(
			got,
			want,
			"case {case} (expected {expected_case}), output line {}",
			k + 1
		);
	}
	assert_eq!(lines.len(), expected.len(), "state dump line count");
}
