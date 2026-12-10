//! Digest tests (FNV-1a 64) for AI city site values: every tile's plain and
//! fussy value with details on the generated test maps after marking simulated
//! city areas and player territories. Without `CIV3_DIR` they do nothing.

use civ3_base::hash::{FNV_BASIS, fnv1a64};
use civ3_base::vtable;
use civ3_engine::state::EngineState;

use crate::biq::game_rules::{GameSetup, Rules};
use crate::biq::tests::{exploded, without_flavors};
use crate::game::Game;
use crate::id_list::LandmassList;
use crate::map::map_generate::tests::{CASES, Scratch, run, set_up};
use crate::map::{Map, Tile};
use crate::scenario::Scenario;
use crate::state::{Cx, GameState};
use crate::testing::{Headless, files, game_path};

/// Expected digests for each case's marked tiles and their city site values.
const EXPECTED: [(&str, u64, u64); 7] = [
	(
		"standard_random",
		0xa1f8_82ba_fac8_254c,
		0x706a_36a6_61bf_a47a,
	),
	(
		"tiny_archipelago",
		0xf5fa_e9cf_099b_f8dc,
		0x2ede_2ec9_163c_5aff,
	),
	(
		"large_continents",
		0xe7bd_ef54_e7c0_f180,
		0x9850_c85a_d747_4b22,
	),
	(
		"small_pangaea_tiles",
		0x565c_5459_732d_d78d,
		0xad12_93b1_4721_c7e1,
	),
	(
		"standard_random_tiles",
		0x1f4e_a0be_7997_712a,
		0xb6c7_e023_88d8_fb1e,
	),
	("narrow_wet", 0xa868_d7c9_409b_60f5, 0x349f_b11f_f611_4b90),
	(
		"wide_continents_tiles",
		0xefb9_18fc_a766_d20b,
		0xdea6_085e_f754_0e18,
	),
];

fn put(s: &mut String, text: std::fmt::Arguments<'_>) {
	use std::fmt::Write;
	s.write_fmt(text).unwrap();
}

/// Tiles marked as in cities' areas and claimed, as a city would leave
/// them: every 7th tile's area bit, every 11th tile's territory.
fn mark(gs: &mut GameState) {
	for i in 0..i32::from(gs.scenario.map.tile_count) {
		let t = gs.scenario.map.tile_unchecked(i);
		let tile = &mut gs.tiles[t];
		if i % 7 == 3 {
			tile.flags[Tile::FEATURES] |= 1 << 17;
		}
		if i % 11 == 5 {
			tile.territory = (1 + i % 5) as u8;
		}
	}
}

fn tiles(gs: &GameState) -> String {
	let mut s = String::new();
	for i in 0..i32::from(gs.scenario.map.tile_count) {
		let t = &gs.tiles[gs.scenario.map.tile_unchecked(i)];
		put(
			&mut s,
			format_args!(
				"t{i} {} {} {} {} {} {} {}\n",
				t.rivers, t.territory, t.resource, t.landmass, t.flags[0], t.flags[1], t.flags[2]
			),
		);
	}
	s
}

fn sites(gs: &mut GameState) -> String {
	let mut s = String::new();
	for i in 0..i32::from(gs.scenario.map.tile_count) {
		let half = gs.scenario.map.width >> 1;
		let y = i / half;
		let x = (y & 1) + (i % half) * 2;
		let (mut a, mut b) = ([0x7777; 11], [0x7777; 11]);
		let plain = Game::city_site_value(gs, x, y, -1, false, Some(&mut a));
		let fussy = Game::city_site_value(gs, x, y, -1, true, Some(&mut b));
		put(&mut s, format_args!("s{i} {plain} {fussy}"));
		for v in a.iter().chain(&b) {
			put(&mut s, format_args!(" {v}"));
		}
		s.push('\n');
	}
	s
}

#[test]
fn site_values_match_the_cpp_build() {
	let Some(install) = std::env::var_os("CIV3_DIR") else {
		return;
	};
	let install = std::fs::canonicalize(install).unwrap();
	let scratch = Scratch(std::env::temp_dir().join(format!("civ3-sites-{}", std::process::id())));
	let overlay = scratch.0.join("overlay");
	std::fs::create_dir_all(&overlay).unwrap();
	let _files = files(&install, Some(&overlay));

	let mut es = EngineState::new();
	let mut gs = GameState::new(&mut es);
	let mut ui = Headless::default();
	gs.scenario.io.fourcc = civ3_base::fourcc(b"BIC ");
	gs.scenario.game_setup = GameSetup::new();
	gs.scenario.rules = Rules::new();
	Map::construct_base(&mut gs);
	gs.scenario.map.vtable = vtable!(MAP_VTABLE);
	gs.scenario.map.landmasses = LandmassList::new();

	let rules = exploded(&std::fs::read(install.join("Conquests/conquests.biq")).unwrap());
	let rules = without_flavors(rules, false);
	let input = scratch.0.join("rules.biq");
	std::fs::write(&input, &rules).unwrap();
	let mut cx = Cx {
		gs: &mut gs,
		es: &mut es,
		ui: &mut ui,
	};
	let loaded = Scenario::load_file(&mut cx, &game_path(&input), &[0xffff, 0, 0, 0, 0]);
	assert_eq!(loaded, 0, "the default rules' load");

	let mut failures = Vec::new();
	for (c, (name, tiles_digest, sites_digest)) in CASES.iter().zip(EXPECTED) {
		assert_eq!(c.name, name);
		set_up(&mut cx, c);
		run(&mut cx, c);
		mark(cx.gs);
		let got = fnv1a64(tiles(cx.gs).as_bytes(), FNV_BASIS);
		if got != tiles_digest {
			failures.push(format!(
				"{name}'s tiles: {got:016x}, expected {tiles_digest:016x}"
			));
			continue;
		}
		let got = fnv1a64(sites(cx.gs).as_bytes(), FNV_BASIS);
		if got != sites_digest {
			failures.push(format!(
				"{name}'s sites: {got:016x}, expected {sites_digest:016x}"
			));
		}
	}
	assert!(failures.is_empty(), "{}", failures.join("\n"));
}
