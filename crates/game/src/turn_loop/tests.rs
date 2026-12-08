//! Digest tests (FNV-1a of each result's four bytes) for turn, tutorial, and
//! preferences rules on deterministic pseudo-random records: turn dates, city
//! site lessons and resource-requiring unit types, most cultured cities and
//! power ranking, victory checks (`victory::tests`), and `conquests.ini`
//! new-game setup read and written through every preferences reader and writer.

use std::path::Path;

use civ3_engine::state::EngineState;
use civ3_engine::text::text_fields::{prefs_value_init, text_reader_global_construct};

use crate::city::City;
use crate::engine::dataio::BlockOwner;
use crate::game::{Date, Game, NewGame};
use crate::id_list::{IdList, ListItem};
use crate::prefs;
use crate::state::{Cx, GameState, find_city};
use crate::testing::{Headless, files};
use crate::turn_loop::mark_culture_leaders;
use crate::tutorial::Tutorial;
use crate::unit::Unit;

const SET_TURN_DIGEST: u64 = 0xa648_7505_50dd_ec3f;
const TUTORIAL_DIGEST: u64 = 0x3e58_0d9c_6728_9daa;
const RANKING_DIGEST: u64 = 0xe554_cfc7_9206_68fc;
const VICTORY_DIGEST: u64 = 0xce6f_866f_d90e_7d46;
const PREFS_DIGEST: u64 = 0x3fef_ee80_71ea_5edf;

const BASIS: u64 = 0xcbf2_9ce4_8422_2325;

/// Deterministic LCG for generating test fields.
struct Lcg(u32);

impl Lcg {
	fn next(&mut self) -> u32 {
		self.0 = self.0.wrapping_mul(1_103_515_245).wrapping_add(12345);
		self.0 >> 8
	}
}

fn mix(h: u64, v: i32) -> u64 {
	let mut h = h;
	for b in (v as u32).to_le_bytes() {
		h ^= u64::from(b);
		h = h.wrapping_mul(0x0000_0100_0000_01b3);
	}
	h
}

fn mix_text(h: u64, s: &[u8]) -> u64 {
	let mut h = h;
	for &b in civ3_base::text::cstr::view(s) {
		h = mix(h, i32::from(b));
	}
	mix(h, -1)
}

fn new_game_digest(gs: &GameState, h: u64) -> u64 {
	let n: &NewGame = &gs.new_game;
	let mut h = h;
	for v in [
		n.top_menu,
		n.preferences as i32,
		n.difficulty,
		n.rules as i32,
	] {
		h = mix(h, v);
	}
	for v in n.factions {
		h = mix(h, v);
	}
	for v in [
		n.turn_limit,
		n.victory_point_limit,
		n.cities_to_eliminate,
		n.one_city_culture,
		n.all_cities_culture,
		n.domination_terrain,
		n.domination_population,
		n.points_wonders,
		n.points_kills,
		n.points_advances,
		n.points_cities,
		n.points_locations,
		n.points_princess,
		n.gold_for_capture,
		n.aggression,
		n.main_volume,
		n.sound_volume,
		n.music_volume,
		n.clean_map as i32,
		n.governor as i32,
		n.governor_never as i32,
		n.governor_often as i32,
	] {
		h = mix(h, v);
	}
	for s in [
		n.leader_name.view(),
		n.leader_title.view(),
		n.formal_name.view(),
		n.noun.view(),
		n.adjective.view(),
	] {
		h = mix_text(h, s);
	}
	for v in [
		n.gender,
		n.unknown_198,
		n.aridity,
		n.barbarian_activity,
		n.landmass,
		n.ocean_coverage,
		n.temperature,
		n.age,
		n.world_size,
		n.seed,
	] {
		h = mix(h, v);
	}
	for &b in n.seed_name.data() {
		h = mix(h, i32::from(b));
	}
	for v in [
		n.final_aridity,
		n.final_barbarian_activity,
		n.final_landmass,
		n.final_ocean_coverage,
		n.final_temperature,
		n.final_age,
		n.final_world_size,
	] {
		h = mix(h, v);
	}
	for v in n.final_civs {
		h = mix(h, v);
	}
	h = mix(h, n.seafaring);
	mix(h, gs.game.preferences as i32)
}

fn file_digest(path: &Path, h: u64) -> u64 {
	let mut h = h;
	for b in std::fs::read(path).unwrap() {
		h = mix(h, i32::from(b));
	}
	h
}

/// The list's objects left out of it, as though it never held them.
fn forget<H: ListItem>(list: &mut IdList<H>) {
	let capacity = list.capacity as usize;
	if let Some(slots) = list.slots.as_mut() {
		for slot in slots.iter_mut().take(capacity) {
			slot.item = None;
			slot.next_free = -1;
		}
	}
	list.last = -1;
	list.free_head = -1;
	list.free_count = 0;
}

fn set_turn(gs: &mut GameState, r: &mut Lcg) -> u64 {
	let mut h = BASIS;
	for _ in 0..300 {
		let setup = &mut gs.scenario.game_setup;
		setup.start_year = (r.next() % 8000) as i32 - 4000;
		setup.start_month = (r.next() % 14) as i32;
		setup.start_week = (r.next() % 54) as i32;
		setup.base_time_unit = (r.next() % 4) as i32;
		for (turns, units) in setup
			.turns_per_timescale_part
			.iter_mut()
			.zip(&mut setup.time_units_per_turn)
		{
			*turns = (r.next() % 120) as i32;
			*units = (r.next() % 60) as i32;
		}
		let mut d = Date::new(gs, BlockOwner::Frame, 0);
		d.unit = (r.next() % 4) as i32;
		let turn = (r.next() % 1200) as i32 - 100;
		d.set_turn(gs, turn);
		h = mix(h, d.year);
		h = mix(h, d.month);
		h = mix(h, d.week);
	}
	h
}

fn tutorial(gs: &mut GameState, r: &mut Lcg) -> u64 {
	let mut h = BASIS;
	for _ in 0..400 {
		for given in &mut gs.tutorial.given {
			*given = i32::from(r.next().is_multiple_of(5));
		}
		let mut site = [0i32; 11];
		for v in &mut site {
			*v = (r.next() % 7) as i32;
		}
		let (lesson, other) = gs.tutorial.city_site_kind(&site);
		h = mix(h, lesson);
		h = mix(h, other.unwrap_or(-9));
	}
	gs.scenario.unit_types_resize(25);
	for t in gs.scenario.unit_types.as_mut().unwrap() {
		for required in &mut t.required_resources {
			*required = (r.next() % 12) as i32 - 1;
		}
	}
	for g in -2..13 {
		h = mix(h, Tutorial::unit_type_needing(gs, g).unwrap_or(-1));
	}
	h
}

fn ranking(gs: &mut GameState, r: &mut Lcg) -> u64 {
	let mut h = BASIS;
	gs.scenario.resource_count = 0;
	gs.scenario.building_count = 0;
	let types = 18;
	gs.scenario.unit_types_resize(types);
	for u in gs.scenario.unit_types.as_mut().unwrap() {
		u.unit_class = (r.next() % 5) as i32 - 1;
		u.attack = (r.next() % 30) as i32;
		u.defence = (r.next() % 30) as i32;
		u.bombard_strength = (r.next() % 20) as i32;
		u.abilities = r.next() & 0x10;
	}
	for _ in 0..6 {
		gs.game.player_bits = (r.next() << 8 ^ r.next()) | 1;
		for (p, pl) in gs.players.iter_mut().enumerate() {
			pl.id = p as i32;
			pl.city_count = (r.next() % 12) as i32;
			pl.gold_key = (r.next() % 2000) as i32 - 100;
			pl.gold_rest = (r.next() % 50) as i32;
			pl.culture.per_turn = (r.next() % 200) as i32 - 20;
			pl.tech_count = (r.next() % 60) as i32;
			pl.unknown_24 = r.next() as i32;
			pl.unknown_28 = r.next() as i32;
			let counts = pl
				.unit_type_counts
				.get_or_insert_with(|| vec![0; types as usize]);
			for c in counts.iter_mut() {
				*c = (r.next() % 4) as i16;
			}
		}
		let cities = (r.next() % 40) as i32;
		for i in 0..cities {
			if r.next().is_multiple_of(5) {
				continue;
			}
			let city = gs.cities.insert(City::default());
			let c = &mut gs.cities[city];
			c.owner = (r.next() % 32) as u8;
			c.status = r.next();
			c.culture_income = (r.next() % 6) as i32;
			for culture in &mut c.culture {
				*culture = (r.next() % 50) as i32;
			}
			gs.city_list.put(&mut gs.deferred_deletions, i, city);
		}
		let units = (r.next() % 60) as i32;
		for i in 0..units {
			if r.next().is_multiple_of(6) {
				continue;
			}
			let unit = gs.units.insert(Unit::default());
			let u = &mut gs.units[unit];
			u.owner = (r.next() % 32) as i32;
			u.r#type = (r.next() % types as u32) as i32;
			u.x = -1;
			u.y = -1;
			gs.unit_list.put(&mut gs.deferred_deletions, i, unit);
		}
		mark_culture_leaders(gs);
		for i in 0..=gs.city_list.last {
			h = mix(
				h,
				find_city(gs, i).map_or(-7, |c| gs.cities[c].status as i32),
			);
		}
		Game::power_ranking(gs);
		for (p, &rank) in gs.players.iter().zip(&gs.game.players_by_rank) {
			h = mix(h, p.unknown_24);
			h = mix(h, p.unknown_28);
			h = mix(h, rank);
		}
		forget(&mut gs.city_list);
		forget(&mut gs.unit_list);
	}
	h
}

fn preferences(cx: &mut Cx<'_>, ini: &Path) -> u64 {
	let mut h = BASIS;
	let w = &mut cx.gs.scenario.map.world;
	w.aridity = 2;
	w.chosen_barbarian_activity = 3;
	w.landmass = 1;
	w.ocean_coverage = 4;
	w.temperature = 0;
	w.age = 2;
	w.world_size = 3;
	w.final_aridity = 7;
	w.barbarian_activity = 6;
	w.final_landmass = 5;
	w.final_ocean_coverage = 9;
	w.final_temperature = 8;
	w.final_age = 11;
	cx.gs.game.preferences = 0x4000_0001;
	std::fs::write(
		ini,
		b"[Conquests]\r\nDifficulty=3\r\nAggression=  4  \r\nPrefs Format=1\r\nFaction0=5\r\nFaction3=0x10\r\n\
Faction7=0b101\r\nFaction30=-3\r\nPreferences=1010\r\nRules=0d77\r\n\
CustomLeaderName=Some Very Long Leader Name That Exceeds Thirty Two Bytes\r\n\
CustomLeaderTitle=Title, with comma\r\nWorldSeedName=ABCDEFGHIJKLMNOP\r\nSeafaring=-7\r\n\
WorldSize=  -2\r\nTurn Limit=abc\r\nActualCiv4=12,13\r\nCleanMap=   \r\n",
	)
	.unwrap();
	prefs::read_setup(cx, 0);
	h = new_game_digest(cx.gs, h);
	h = mix_text(h, cx.es.temp_str.data());
	std::fs::write(
		ini,
		b"[Conquests]\r\nPrefs Format=2\r\nTop Menu=7\r\nGovernor=0x7\r\n\
CustomLeaderName=Some Very Long Leader Name That Exceeds Thirty Two Bytes   \r\n\
CustomLeaderTitle=Title, with comma\r\nCustomFormalName=  Formal  \r\nCustomNoun=Noun\r\n\
CustomAdjective=Adj,ective\r\nWorldSeedName=ABCDEFGHIJKLMNOP\r\nWorldSeed=-123456\r\n\
Gov Prod Often=11110000111100001111000011110000111\r\nCustomGender=1\r\n",
	)
	.unwrap();
	prefs::read_setup(cx, 0);
	h = new_game_digest(cx.gs, h);
	prefs::read_setup(cx, 1);
	h = new_game_digest(cx.gs, h);
	h = mix_text(h, cx.es.temp_str.data());
	prefs::read_setup(cx, 0);
	cx.gs.game.preferences = 0x00f0_f00f;
	cx.gs.new_game.seed_name.assign_n(b"0123456789", 10);
	prefs::write_setup(cx);
	h = file_digest(ini, h);
	h = mix_text(h, cx.es.temp_str.data());
	h = mix(h, prefs::read_int(cx, b"Missing Key", 42, 0));
	h = mix_text(h, cx.es.temp_str.data());
	h = mix(h, prefs::read_int(cx, b"Faction5", 9, 1));
	h = mix_text(h, &prefs::read_string(cx, b"CustomNoun", b"Fallback  ", 0));
	h = mix_text(h, &prefs::read_string(cx, b"Not There", b"Fallback  ", 0));
	h = mix_text(h, &prefs::read_string(cx, b"CustomNoun", b"Flagged", 1));
	h = mix(h, prefs::write_int(cx, b"Bits Key", 0xdead_beef, 1) as i32);
	h = mix_text(h, cx.es.temp_str.data());
	h = mix(
		h,
		prefs::write_int(cx, b"Number Key", 0xffff_fff6, 0) as i32,
	);
	h = mix(
		h,
		prefs::write_string(cx.gs, b"Text Key", b"hello world") as i32,
	);
	h = mix(h, prefs::read_and_write_int(cx, b"Number Key", 5));
	h = mix(h, prefs::read_and_write_int(cx, b"Fresh Key", -77));
	h = mix(h, prefs::peek_int(cx.gs, b"Bits Key", 3));
	h = mix(h, prefs::peek_int(cx.gs, b"Peek Missing", 3));
	h = mix(h, i32::from(prefs::put_int(cx.gs, b"Put Key", i32::MIN)));
	h = mix(h, prefs::peek_int(cx.gs, b"Put Key", 3));
	h = file_digest(ini, h);
	mix_text(h, cx.es.text_reader.line.as_deref().unwrap())
}

#[test]
fn the_turns_rules_give_the_cpp_ports_results() {
	let mut es = Box::new(EngineState::new());
	text_reader_global_construct(&mut es);
	prefs_value_init(&mut es);
	let mut gs = GameState::new(&mut es);
	let mut ui = Headless::default();
	let r = &mut Lcg(0x1357_9bdf);
	assert_eq!(set_turn(&mut gs, r), SET_TURN_DIGEST, "a turn's dates");
	assert_eq!(
		tutorial(&mut gs, r),
		TUTORIAL_DIGEST,
		"the tutorial's lessons"
	);
	assert_eq!(
		ranking(&mut gs, r),
		RANKING_DIGEST,
		"the culture leaders and the ranking"
	);
	let victory = {
		let mut cx = Cx {
			gs: &mut gs,
			es: &mut es,
			ui: &mut ui,
		};
		crate::victory::tests::digest(&mut cx, &mut r.0)
	};
	assert_eq!(victory, VICTORY_DIGEST, "the victory's checks");

	let root = std::env::temp_dir().join(format!("civ3-prefs-{}", std::process::id()));
	let install = root.join("install");
	let overlay = root.join("overlay");
	std::fs::create_dir_all(install.join("Conquests")).unwrap();
	std::fs::create_dir_all(overlay.join("Conquests")).unwrap();
	let digest = {
		let _files = files(&install, Some(&overlay));
		let mut cx = Cx {
			gs: &mut gs,
			es: &mut es,
			ui: &mut ui,
		};
		preferences(&mut cx, &overlay.join("Conquests").join("conquests.ini"))
	};
	std::fs::remove_dir_all(&root).unwrap();
	assert_eq!(digest, PREFS_DIGEST, "the preferences");
}
