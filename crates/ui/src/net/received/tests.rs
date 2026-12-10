//! Checks received-message handlers, network-object resets, and non-host setup
//! message handling on a committed save against `tests/expected.txt`. Each
//! line compares an FNV-1a 64 digest of the fields modified by that step
//! (little-endian dwords plus string bytes). Skipped without `CIV3_DIR`.

use std::path::Path;

use civ3_core::hash::{FNV_BASIS, fnv1a64};
use civ3_game::net::mp_player::{self, Record};
use civ3_game::net::multiplayer::LayerState;
use civ3_game::state::find_city;

use crate::city::saved_games::{children, load, report};
use crate::mp_setup_screen::MpSession;
use crate::net::messages::*;
use crate::net::received::*;
use crate::net::setup_messages::{SetupPlayerMessage, SetupReadyMessage, SetupRecordsMessage};
use crate::state::UiCx;

const SAVE: &str = "iroquois_culture.SAV";
const CHILD_SAVE: &str = "CIV3R_HANDLERS_CHILD_SAVE";

fn digest(words: impl IntoIterator<Item = i32>) -> String {
	let bytes: Vec<u8> = words.into_iter().flat_map(|w| w.to_le_bytes()).collect();
	format!("{:016x}", fnv1a64(&bytes, FNV_BASIS))
}

fn record_words(r: &Record) -> Vec<i32> {
	let mut words = vec![
		r.id as i32,
		r.gender,
		r.slot,
		i32::from(r.ready),
		r.unknown_628,
		r.civ,
		r.player,
		r.kind,
	];
	words.push(i32::from(r.repeat_unit_production));
	words.extend(r.name.chars.iter().map(|&b| i32::from(b)));
	words.extend(r.formal_name.chars.iter().map(|&b| i32::from(b)));
	words
}

fn mp_words(cx: &UiCx<'_>) -> Vec<i32> {
	let m = &cx.gs.mp_object;
	let mut words = vec![
		m.step,
		m.latency,
		m.interval,
		m.end_turn_step,
		m.elimination_step,
		i32::from(m.unknown_1c),
		m.game_type,
		m.turn_timer,
		m.we_have_not_accepted,
		m.they_have_not_accepted,
		m.pending_deal.message,
		m.pending_deal.civ,
	];
	words.extend(m.pauses);
	words.extend(m.go_replied.iter().map(|&b| i32::from(b)));
	words.extend(m.draws.iter().copied());
	words.extend(m.go_replied_at.iter().map(|&w| w as i32));
	words.extend(m.draw_kept.iter().map(|&b| i32::from(b)));
	words.extend(m.meetings.kinds);
	words.extend(m.meetings.asked.iter().map(|&b| i32::from(b)));
	words.extend(m.turn_done.iter().map(|&b| i32::from(b)));
	words.extend(m.player_marks.iter().map(|&b| i32::from(b)));
	words.extend(m.audience_wait);
	words.extend(m.un_votes);
	words.extend(m.run_sent.iter().map(|&b| i32::from(b)));
	words.extend(cx.ui.net.mp_tech_flags.iter().map(|&b| i32::from(b)));
	words.extend(m.city_flags.iter().map(|&b| i32::from(b)));
	words.extend(m.animation_queues.unit.iter().take(16).copied());
	words.extend(cx.ui.net.mp_abandons.city.iter().take(16).copied());
	words.extend(cx.ui.net.mp_abandons.steps.iter().take(16).copied());
	words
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
	let mut words = vec![
		p.gos,
		p.unknown_04,
		p.unknown_08,
		p.unknown_0c,
		p.started_at as i32,
		p.turn_player,
		p.turn_begun,
	];
	words.extend(p.turn_ended.iter().map(|&b| i32::from(b)));
	lines.push(format!("mp_players_reset {}", digest(words)));

	crate::net::setup_resets::game_type_reset(cx, true);
	let mut setup = cx.ui.net.mp_setup.clone();
	setup.seed = 0;
	let mut bytes = vec![0u8; crate::net::mp_setup::MpSetup::SIZE as usize];
	civ3_base::layout::save_range(&setup, 0, crate::net::mp_setup::MpSetup::SIZE, &mut bytes);
	lines.push(format!(
		"game_type_reset {:016x}",
		fnv1a64(&bytes, FNV_BASIS)
	));

	cx.ui.net.mp_setup.game_kind = 0;
	crate::net::mp_object::reset(cx);
	lines.push(format!("mp_reset {}", digest(mp_words(cx))));

	let mut m = ContactsMessage::default();
	for p in 0..32 {
		for k in 0..32 {
			m.contact[p][k] = (p * 100 + k) as u32;
		}
	}
	received_players::receive_contacts(cx, &m);
	let words = (0..32)
		.flat_map(|p| cx.gs.players[p].contact.map(|c| c as i32))
		.collect::<Vec<_>>();
	lines.push(format!("receive_contacts {}", digest(words)));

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
	let mut words = vec![
		palace.achievements as i32,
		palace.levels_offered,
		palace.levels_built,
		palace.built as i32,
		palace.levels_to_build,
	];
	words.extend(palace.parts);
	lines.push(format!("receive_palace {}", digest(words)));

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
		"receive_research {}",
		cx.gs.players[screen as usize].research_bulbs
	));

	let m = PreferencesMessage {
		player: screen,
		set: 1,
		..Default::default()
	};
	received_players::receive_preferences(cx, &m);
	lines.push(format!(
		"receive_preferences {}",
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
	let mut words = vec![
		p.research,
		p.research_bulbs,
		p.research_goals.start,
		p.research_goals.count,
		i32::from(p.research_goals.changed),
	];
	words.extend(p.research_goals.items.iter().copied());
	lines.push(format!("receive_goals {}", digest(words)));

	let m = UnitStatusMessage {
		unit: unit_id,
		bits: 0x40,
		..Default::default()
	};
	received_players::receive_unit_status(cx, &m);
	let u = civ3_game::state::find_unit(cx.gs, unit_id).expect("the unit");
	lines.push(format!("receive_unit_status {:#x}", cx.gs.units[u].status));

	let m = AbandonCityMessage {
		city: city_id,
		player: screen,
		..Default::default()
	};
	received_players::receive_abandon_city(cx, &m);
	received_players::receive_abandon_city(cx, &m);
	let a = &cx.ui.net.mp_abandons;
	lines.push(format!(
		"receive_abandon_city {}",
		digest(
			a.city[..4]
				.iter()
				.chain(&a.steps[..4])
				.chain(&a.player[..4])
				.copied()
		)
	));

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
	lines.push(format!("mp_restart {}", digest(mp_words(cx))));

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
	let words = (0..mp_player::RECORDS)
		.flat_map(|k| record_words(cx.ui.net.record(k)))
		.collect::<Vec<_>>();
	let owes = cx.ui.windows.part::<MpSession>(session).owes_record;
	lines.push(format!(
		"handle_setup_records {} owes={}",
		digest(words),
		digest(owes.map(i32::from))
	));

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
	let s = cx.ui.windows.part::<MpSession>(session);
	lines.push(format!(
		"handle_setup_player {} joined={} owes={} redraw={}",
		digest(record_words(cx.ui.net.record(2))),
		digest(s.joined.map(i32::from)),
		digest(s.owes_record.map(i32::from)),
		s.redraw
	));

	let mut m = SetupReadyMessage {
		slot: 3,
		..Default::default()
	};
	m.head.kind = SetupReadyMessage::KIND as u32;
	m.head.size = SetupReadyMessage::size();
	MpSession::handle(cx, session, &m.to_bytes());
	let s = cx.ui.windows.part::<MpSession>(session);
	lines.push(format!(
		"handle_setup_ready {}",
		digest(s.ready.map(i32::from))
	));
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
	let expected: Vec<&str> = include_str!("tests/expected.txt").lines().collect();
	for (k, (got, want)) in lines.iter().zip(&expected).enumerate() {
		assert_eq!(got, want, "line {k}");
	}
	assert_eq!(lines.len(), expected.len());
}
