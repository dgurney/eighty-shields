//! Both scoring modes and their detail arrays on every tile of seven
//! generated maps, plus exact rejection boundaries on a known viable site.
//! Requires the game's default rules from CIV3_DIR.

use std::fmt::Write as _;

use civ3_base::vtable;
use civ3_engine::state::EngineState;

use crate::biq::game_rules::{Rules, ScenarioGameInfo};
use crate::biq::tests::{exploded, without_flavors};
use crate::game::Game;
use crate::map::map::neighbor_offset;
use crate::map::map_generate::tests::{CASES, Scratch, run, set_up};
use crate::map::{Civ3World, Tile};
use crate::scenario::Scenario;
use crate::state::{Cx, GameState};
use crate::testing::{Headless, files, game_path};
use crate::trash_array::LandmassList;

const CITY_AREA: u32 = 1 << 17;
const UNTOUCHED_DETAILS: [i32; 11] = [0x7777; 11];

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

/// Most tiles are blocked before either call writes its details. Spell out
/// that result once, preserving any partial writes on a rejected site.
fn site_values(gs: &mut GameState, name: &str, out: &mut String) {
	writeln!(
		out,
		"[{name}] tile x,y rivers territory resource landmass overlays terrain features | plain fussy"
	)
	.unwrap();
	for i in 0..i32::from(gs.scenario.map.tile_count) {
		let coords = gs.scenario.map.tile_coords(i, "city site test");
		let tile = &gs.tiles[gs.scenario.map.tile_unchecked(i)];
		write!(
			out,
			"{i} {},{} {} {} {} {} {} {} {} |",
			coords.x,
			coords.y,
			tile.rivers,
			tile.territory,
			tile.resource,
			tile.continent,
			tile.flags[Tile::OVERLAYS],
			tile.flags[Tile::TERRAIN],
			tile.flags[Tile::FEATURES]
		)
		.unwrap();
		let mut plain = UNTOUCHED_DETAILS;
		let mut fussy = UNTOUCHED_DETAILS;
		let a = Game::ai_site_value(gs, coords.x, coords.y, -1, false, Some(&mut plain));
		let b = Game::ai_site_value(gs, coords.x, coords.y, -1, true, Some(&mut fussy));
		if (a, b) == (0, 0) && plain == UNTOUCHED_DETAILS && fussy == UNTOUCHED_DETAILS {
			out.push_str(" blocked\n");
			continue;
		}
		write!(out, " {a} {b} plain={plain:?}").unwrap();
		if fussy == UNTOUCHED_DETAILS {
			out.push_str(" fussy=untouched\n");
		} else if fussy == plain {
			out.push_str(" fussy=same\n");
		} else {
			writeln!(out, " fussy={fussy:?}").unwrap();
		}
	}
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
	Game::ai_site_value(gs, x, y, -1, false, Some(details))
}

/// Nine city-area tiles and three foreign tiles are accepted; ten and four are
/// rejected. Rejection leaves the caller's details untouched.
fn assert_rejection_thresholds(gs: &mut GameState, i: i32) {
	let site = gs.scenario.map.tile_coords(i, "city site test");
	for (areas, foreign, accepted) in [(9, 0, true), (10, 0, false), (0, 3, true), (0, 4, false)] {
		let mut details = UNTOUCHED_DETAILS;
		let value = value_with_marks(gs, site.x, site.y, areas, foreign, &mut details);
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
	gs.scenario.game_setup = ScenarioGameInfo::new();
	gs.scenario.rules = Rules::new();
	Civ3World::construct_base(&mut gs);
	gs.scenario.map.vtable = vtable!(CIV3_WORLD_VTABLE);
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
	let loaded = Scenario::load(&mut cx, &game_path(&input), &[0xffff, 0, 0, 0, 0]);
	assert_eq!(loaded, 0, "the default rules' load");

	let mut actual = String::from(
		"Details: food, shields, commerce, fresh water, sea, luxuries, food+shields, food+commerce, rich, some, barren\n\
		blocked = both scores zero and both detail arrays untouched\n",
	);
	for case in &CASES {
		set_up(&mut cx, case);
		run(&mut cx, case);
		mark(cx.gs);
		site_values(cx.gs, case.name, &mut actual);
		if case.name == "standard_random" {
			assert_rejection_thresholds(cx.gs, 3086);
		}
	}
	crate::testing::assert_expected(
		"expected_site_values.txt",
		&actual,
		include_str!("expected_site_values.txt"),
	);
}
