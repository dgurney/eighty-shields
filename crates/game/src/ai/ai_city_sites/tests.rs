//! Behavioral tests for AI city site values on the generated test maps after
//! marking simulated city areas and player territories. Fixed cross-sections
//! check concrete tile fields, plain and fussy values, and their detail arrays;
//! focused checks cover the rejection thresholds. Without `CIV3_DIR` the
//! generated-map test does nothing.

use std::fmt::Write as _;

use civ3_base::vtable;
use civ3_engine::state::EngineState;

use crate::biq::game_rules::{GameSetup, Rules};
use crate::biq::tests::{exploded, without_flavors};
use crate::game::Game;
use crate::id_list::LandmassList;
use crate::map::map::neighbor_offset;
use crate::map::map_generate::tests::{CASES, Scratch, run, set_up};
use crate::map::{Map, Tile};
use crate::scenario::Scenario;
use crate::state::{Cx, GameState};
use crate::testing::{Headless, files, game_path};

const CITY_AREA: u32 = 1 << 17;
const UNTOUCHED_DETAILS: [i32; 11] = [0x7777; 11];
const OUTPUT_HEADER: &str = "# Details are food, shields, commerce, fresh water, sea, luxuries,\n\
# food+shields, food+commerce, rich, some, and barren, in that order.\n\
# 30583 is the 0x7777 sentinel: an early return left that array untouched.\n\n";

/// A small fixed cross-section of every generated map: each combination of the
/// two marks, an unmarked site, and a fussy early return. The extra samples
/// cover a map boundary and natural foreign-count rejection on either side of
/// its limit. Indices are map tile indices, and labels explain each sample's
/// purpose in the expected output.
const SAMPLES: [(&str, &[(i32, &str)]); 7] = [
	(
		"standard_random",
		&[
			(3086, "ordinary"),
			(3937, "city-area"),
			(2986, "territory"),
			(1424, "city-area+territory"),
			(1092, "fussy-early-return"),
			(0, "water-at-origin"),
		],
	),
	(
		"tiny_archipelago",
		&[
			(961, "ordinary"),
			(563, "city-area"),
			(720, "territory"),
			(962, "city-area+territory"),
			(630, "fussy-early-return"),
			(1590, "foreign-below-limit-3"),
			(839, "foreign-limit-4"),
		],
	),
	(
		"large_continents",
		&[
			(2119, "ordinary"),
			(1669, "city-area"),
			(2183, "territory"),
			(7430, "city-area+territory"),
			(2247, "fussy-early-return"),
		],
	),
	(
		"small_pangaea_tiles",
		&[
			(2186, "ordinary"),
			(1067, "city-area"),
			(918, "territory"),
			(1116, "city-area+territory"),
			(1024, "fussy-early-return"),
		],
	),
	(
		"standard_random_tiles",
		&[
			(1471, "ordinary"),
			(1522, "city-area"),
			(3019, "territory"),
			(3118, "city-area+territory"),
			(1520, "fussy-early-return"),
		],
	),
	(
		"narrow_wet",
		&[
			(1110, "ordinary"),
			(430, "city-area"),
			(467, "territory"),
			(577, "city-area+territory"),
			(184, "fussy-early-return"),
		],
	),
	(
		"wide_continents_tiles",
		&[
			(1936, "ordinary"),
			(2418, "city-area"),
			(1941, "territory"),
			(2656, "city-area+territory"),
			(1218, "fussy-early-return"),
		],
	),
];

/// Tiles marked as in cities' areas and claimed, as a city would leave
/// them: every 7th tile's area bit, every 11th tile's territory.
fn mark(gs: &mut GameState) {
	for i in 0..i32::from(gs.scenario.map.tile_count) {
		let t = gs.scenario.map.tile_unchecked(i);
		let tile = &mut gs.tiles[t];
		if i % 7 == 3 {
			tile.flags[Tile::FEATURES] |= CITY_AREA;
		}
		if i % 11 == 5 {
			tile.territory = (1 + i % 5) as u8;
		}
	}
}

fn tile_xy(gs: &GameState, i: i32) -> (i32, i32) {
	let half = gs.scenario.map.width >> 1;
	let y = i / half;
	((y & 1) + (i % half) * 2, y)
}

fn samples(gs: &mut GameState, samples: &[(i32, &str)]) -> String {
	let mut out = String::new();
	for &(i, label) in samples {
		let (x, y) = tile_xy(gs, i);
		let (mut plain_details, mut fussy_details) = (UNTOUCHED_DETAILS, UNTOUCHED_DETAILS);
		let plain = Game::city_site_value(gs, x, y, -1, false, Some(&mut plain_details));
		let fussy = Game::city_site_value(gs, x, y, -1, true, Some(&mut fussy_details));
		let t = &gs.tiles[gs.scenario.map.tile_unchecked(i)];
		writeln!(out, "{label} tile={i} xy={x},{y}").unwrap();
		writeln!(
			out,
			"  tile rivers={} territory={} resource={} landmass={} overlays={} terrain_flags={} features={}",
			t.rivers,
			t.territory,
			t.resource,
			t.landmass,
			t.flags[Tile::OVERLAYS],
			t.flags[Tile::TERRAIN],
			t.flags[Tile::FEATURES]
		)
		.unwrap();
		writeln!(out, "  values plain={plain} fussy={fussy}").unwrap();
		writeln!(out, "  plain_details={plain_details:?}").unwrap();
		writeln!(out, "  fussy_details={fussy_details:?}").unwrap();
	}
	out
}

/// Evaluates a site with exact city-area and foreign counts in its 21-tile
/// area. Other marks in that area are cleared so each count tests its own
/// rejection branch.
fn value_with_marks(
	gs: &mut GameState,
	x: i32,
	y: i32,
	areas: usize,
	foreign: usize,
	details: &mut [i32; 11],
) -> i32 {
	let mut ring = [-1; 21];
	for (n, slot) in ring.iter_mut().enumerate() {
		let (dx, dy) = neighbor_offset(n as i32);
		let tx = gs.scenario.map.wrap_x(x + dx);
		let ty = gs.scenario.map.wrap_y(y + dy);
		if gs.scenario.map.in_bounds(tx, ty) {
			*slot = ty * (gs.scenario.map.width >> 1) + tx / 2;
		}
	}
	let indices = || ring.iter().copied().filter(|&i| i >= 0);
	for i in indices() {
		let t = gs.scenario.map.tile_unchecked(i);
		let tile = &mut gs.tiles[t];
		tile.flags[Tile::FEATURES] &= !CITY_AREA;
		tile.territory = 0;
	}
	for i in indices().take(areas) {
		let t = gs.scenario.map.tile_unchecked(i);
		gs.tiles[t].flags[Tile::FEATURES] |= CITY_AREA;
	}
	for i in indices().skip(9).take(foreign) {
		let t = gs.scenario.map.tile_unchecked(i);
		gs.tiles[t].territory = 1;
	}
	Game::city_site_value(gs, x, y, -1, false, Some(details))
}

/// Nine city-area tiles and three foreign tiles are accepted; ten and four are
/// rejected. Rejection leaves the caller's details untouched.
fn assert_rejection_thresholds(gs: &mut GameState, i: i32) {
	let (x, y) = tile_xy(gs, i);
	for (areas, foreign, accepted) in [(9, 0, true), (10, 0, false), (0, 3, true), (0, 4, false)] {
		let mut details = UNTOUCHED_DETAILS;
		let value = value_with_marks(gs, x, y, areas, foreign, &mut details);
		let context = format!("{areas} city-area tiles and {foreign} foreign tiles");
		if accepted {
			assert!(value > 0, "{context}");
			assert_ne!(details, UNTOUCHED_DETAILS, "{context}");
		} else {
			assert_eq!(value, 0, "{context}");
			assert_eq!(details, UNTOUCHED_DETAILS, "{context}");
		}
	}
}

#[test]
fn site_values_match_expected() {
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

	let mut actual = String::from(OUTPUT_HEADER);
	for (case_number, (c, (name, selected))) in CASES.iter().zip(SAMPLES).enumerate() {
		assert_eq!(c.name, name);
		set_up(&mut cx, c);
		run(&mut cx, c);
		mark(cx.gs);
		if case_number != 0 {
			actual.push('\n');
		}
		writeln!(actual, "[{name}]").unwrap();
		actual.push_str(&samples(cx.gs, selected));
		if name == "standard_random" {
			assert_rejection_thresholds(cx.gs, 3086);
		}
	}
	assert_eq!(actual, include_str!("expected_site_values.txt"));
}
