//! Checks city screen and governor outputs on committed saves against the
//! readable lines in `city_screen_tests/expected.txt` (with game and CRT RNGs
//! seeded to 1):
//!
//! - `orders`: `CityManagementWindow::production_string` of each unit type the city can build
//!   (City::can_build_unit, leaving out the upgradable) and each improvement
//!   it can build, with its stored and its own figures, the screen's "turn"
//!   and "turns" labels being those words.
//! - `places`: `CityManagementWindow::citizen_place` of each of its citizens.
//! - `centers`: the citizens' box after `CityManagementWindow::center`, the background
//!   1024 by 768.
//! - `rows`: `CityManagementWindow::unit_row_at` across and around a units' box of six
//!   rows.
//! - `reads`: the governor's settings after `Governor::read_city`, with its
//!   hover and its buttons' sprites.
//! - `applied`: every city's governor bits, builds, yields and citizens
//!   after `Governor::apply` of two sets of settings to the first and the
//!   last city of the screen's player, then an apply for another player,
//!   which changes nothing.
//!
//! Each save loads in a child process (`saved_games`), the city screen,
//! the luxuries' list and the governor made by their static constructors
//! before the engine's start; none of what is compared reads their art.
//! Expected lines retain valid UTF-8 and render any other line as escaped
//! ASCII bytes, making arbitrary game text lossless and visible in failures.
//!
//! The draw checks (`city_screen_tests/draws.txt`) use the same start-up and
//! save load plus fonts, scenario art, city screen art, and mirrored unit
//! directions. For each save's first cities, they draw onto a cleared
//! screen-sized surface and check FNV-1a 64 pixel digests for luxuries, food
//! and shield stocks, tile yields for the city tile and its eight neighbors,
//! and production order art. Full-screen paint is omitted because the header
//! date depends on text snippet formatting. Skipped without `CIV3_DIR`.

use std::path::Path;

use civ3_game::city::City;
use civ3_game::state::find_city;

use crate::city::city_form_life::city_form_static_initialize;
use crate::city::city_form_methods::luxury_list_static_initialize;
use crate::city::governor::governor_static_initialize;
use civ3_engine::pcx::BufferOwner;
use civ3_engine::regions::UiRect;
use civ3_engine::sprites::load_civ3_color_tables;
use civ3_game::scenario::Scenario;

use crate::art::interface_art::{
	load_advisor_icons, load_building_icons, load_city_art, load_espionage_icons, load_unit_icons,
};
use crate::art::scenario_art::{CitizenArts, unit_art_load_palettes};
use crate::city::saved_games::{children, load, pixels_digest, report};
use crate::city::tile_yields::draw_tile_yields;
use crate::city_form::CityManagementWindow;
use crate::controls::interface_start_up::fonts_init;
use crate::engine::form::SurfaceAt;
use crate::governor::Governor;
use crate::list_box::ListBoxBase;
use crate::map::map_renderer::load_sprites;
use crate::state::UiCx;

/// Saves compared, in expected-output order.
const SAVES: [&str; 5] = [
	"benchmark_civ3complete.SAV",
	"rome_city_fate.SAV",
	"doomstacked_gog.SAV",
	"huns_fall_of_rome_battles.SAV",
	"iroquois_democracy_war_weary.SAV",
];

/// Output categories per save, in expected-output order.
const TEXTS: [&str; 6] = ["orders", "places", "centers", "rows", "reads", "applied"];

/// A text's output.
#[derive(Default)]
struct Out {
	text: Vec<u8>,
}

impl Out {
	fn line(&mut self, line: impl AsRef<[u8]>) {
		self.text.extend_from_slice(line.as_ref());
		self.text.push(b'\n');
	}

	/// The text's readable lines of results.
	fn results(&self) -> Vec<String> {
		self.text
			.split(|&b| b == b'\n')
			.take(self.text.iter().filter(|&&b| b == b'\n').count())
			.map(|line| match std::str::from_utf8(line) {
				Ok(text) => text.to_owned(),
				Err(_) => line.escape_ascii().to_string(),
			})
			.collect()
	}
}

/// The child's environment variable that names its save.
const CHILD_SAVE: &str = "CIV3R_CITY_SCREEN_CHILD_SAVE";

#[test]
fn city_screen_and_governor() {
	let Some(install) = std::env::var_os("CIV3_DIR") else {
		return;
	};
	if let Ok(save) = std::env::var(CHILD_SAVE) {
		run_save(Path::new(&install), &save);
		return;
	}
	let lines = children(
		"city::city_screen_tests::city_screen_and_governor",
		CHILD_SAVE,
		&SAVES,
	);
	let expected = include_str!("city_screen_tests/expected.txt")
		.lines()
		.filter(|l| !l.starts_with('#') && !l.is_empty());
	civ3_game::testing::assert_lines("city_screen_tests/expected.txt", lines, expected);
}

/// The save loaded in this process, then all its texts' readable lines.
fn run_save(install: &Path, save: &str) {
	let mut loaded = load(
		install,
		save,
		// The interface's static constructors run before the engine's start.
		|cx| {
			city_form_static_initialize(cx);
			luxury_list_static_initialize(cx);
			governor_static_initialize(cx);
		},
		|_| {},
	);
	let mut cx = loaded.cx();
	let outs = run(&mut cx);
	for (what, out) in TEXTS.iter().zip(&outs) {
		report(&format!("== {save} {what} =="));
		for line in out.results() {
			report(&line);
		}
	}
}

/// Generates all output categories for the loaded save with RNG seeds fixed to 1.
fn run(cx: &mut UiCx<'_>) -> Vec<Out> {
	cx.gs.game.random.state = 1;
	cx.es.rand.srand(1);
	let me = crate::city::city_form_methods::screen_player(cx);
	let mut cx = cx.reborrow();
	let form = cx.ui.city_management.id;
	let governor = cx.ui.governor.id;
	{
		let city_form = cx.ui.windows.part_mut::<CityManagementWindow>(form);
		city_form.section_labels[CityManagementWindow::TURN_LABEL] = Some(b"turn".to_vec());
		city_form.section_labels[CityManagementWindow::TURNS_LABEL] = Some(b"turns".to_vec());
	}
	let background = cx
		.ui
		.windows
		.part::<CityManagementWindow>(form)
		.background
		.0;
	cx.es.sprites[background].width = 1024;
	cx.es.sprites[background].height = 768;

	let mut outs: Vec<Out> = TEXTS.iter().map(|_| Out::default()).collect();
	let [orders, places, centers, rows, reads, applied] = &mut outs[..] else {
		unreachable!()
	};
	let mut id = 0;
	while id <= cx.gs.city_list.last {
		if let Some(city) = find_city(cx.gs, id) {
			cx.ui.windows.part_mut::<CityManagementWindow>(form).city = Some(city);
			let cid = format!("c{id}");
			let mut order = |cx: &mut UiCx<'_>, what: String, order: i32, r#type: i32| {
				for stored in [true, false] {
					let text =
						CityManagementWindow::production_string(cx, form, order, stored, r#type);
					let mut line = format!("{cid} {what} s{} ", u8::from(stored)).into_bytes();
					line.extend_from_slice(text.as_deref().unwrap_or(b"--"));
					orders.line(line);
				}
			};
			for unit_type in 0..cx.gs.scenario.unit_type_count {
				if City::can_build_unit(cx.gs, city, unit_type, true, false) {
					order(&mut cx, format!("u{unit_type}"), unit_type, City::UNIT);
				}
			}
			for building_id in 0..cx.gs.scenario.building_count {
				if City::can_build_improvement(cx.gs, city, building_id, false) {
					order(
						&mut cx,
						format!("b{building_id}"),
						building_id,
						City::IMPROVEMENT,
					);
				}
			}
			for k in 0..=cx.gs.cities[city].citizens.last {
				if let Some(z) = cx.gs.cities[city].citizens.object(k) {
					let place = CityManagementWindow::citizen_place(&cx, form, z).unwrap_or(-1);
					places.line(format!("{cid} z{k} {place}"));
				}
			}
			CityManagementWindow::center(&mut cx, form);
			let b = cx
				.ui
				.windows
				.part::<CityManagementWindow>(form)
				.citizens_box;
			centers.line(format!("{cid} {} {} {} {}", b[0], b[1], b[2], b[3]));
			cx.ui
				.windows
				.part_mut::<CityManagementWindow>(form)
				.units_box = [100, 600, 100 + 0x20 * 6, 640];
			let mut line = cid.clone();
			for y in [599, 600, 620, 639, 640] {
				for x in (96..=100 + 0x20 * 7).step_by(3) {
					let row = CityManagementWindow::unit_row_at(&mut cx, form, x, y).unwrap_or(-1);
					line += &format!(" {row}");
				}
			}
			rows.line(line);
			cx.ui.windows.part_mut::<Governor>(governor).city = id;
			Governor::read_city(&mut cx, governor);
			let g = cx.ui.windows.part::<Governor>(governor);
			let mut line = cid;
			for v in g.general {
				line += &format!(" {v}");
			}
			line += " |";
			for v in g.production {
				line += &format!(" {v}");
			}
			line += &format!(" | {} {} {}", g.ok_sprite, g.close_sprite, g.hover_button);
			reads.line(line);
		}
		id += 1;
	}

	// The governor's settings applied to the first and the last of the
	// screen's player's cities, with every scope.
	let mut first = -1;
	let mut last = -1;
	for id in 0..=cx.gs.city_list.last {
		if let Some(city) = find_city(cx.gs, id)
			&& i32::from(cx.gs.cities[city].owner) == me
		{
			if first < 0 {
				first = id;
			}
			last = id;
		}
	}
	let check = cx.ui.windows.part::<Governor>(governor).defaults_box.id;
	cx.ui.windows.part_mut::<ListBoxBase>(check).selected = 0;
	applied.line(format!("me {me} first {first} last {last}"));
	if first >= 0 {
		let mut general = [0; 14];
		let mut production = [0; 30];
		for k in 0..7 {
			general[k] = k as i32 % 2;
			general[7 + k] = k as i32 % 3;
		}
		for k in 0..15 {
			production[k] = k as i32 % 3;
			production[15 + k] = (k as i32 + 1) % 3;
		}
		Governor::apply(&mut cx, governor, first, me, &general, &production);
		cities_state(&cx, applied);
		for k in 0..7 {
			general[k] = (k as i32 + 1) % 2;
			general[7 + k] = 2;
		}
		for k in 0..15 {
			production[k] = (k as i32 + 2) % 3;
			production[15 + k] = if k % 2 == 1 { 2 } else { 0 };
		}
		Governor::apply(&mut cx, governor, last, me, &general, &production);
		cities_state(&cx, applied);
		let mut before = Out::default();
		cities_state(&cx, &mut before);
		Governor::apply(&mut cx, governor, first, me + 1, &general, &production);
		let mut after = Out::default();
		cities_state(&cx, &mut after);
		assert_eq!(
			after.text, before.text,
			"another player's governor changes nothing"
		);
	}
	outs
}

/// A line per city: its owner, its governor's bits, its builds never and
/// often made, its yields and its citizens' work, tiles and moods.
fn cities_state(cx: &UiCx<'_>, out: &mut Out) {
	for id in 0..=cx.gs.city_list.last {
		let Some(city) = find_city(cx.gs, id) else {
			continue;
		};
		let city_data = &cx.gs.cities[city];
		let mut line = format!(
			"c{id} o{} g{} n{} f{} y",
			city_data.owner, city_data.governor, city_data.build_never, city_data.build_often
		);
		for y in city_data.yields {
			line += &format!(" {y}");
		}
		line += " z";
		for k in 0..=city_data.citizens.last {
			if let Some(z) = city_data.citizens.object(k) {
				let z = &cx.gs.citizens[z];
				line += &format!(" {k}:{}/{}/{}", z.worker_type, z.tile, z.mood);
			}
		}
		out.line(line);
	}
}

/// The saves of the draws' comparison, and how many of each one's first
/// cities to draw.
const DRAW_SAVES: [(&str, i32); 5] = [
	("benchmark_civ3complete.SAV", 4),
	("rome_city_fate.SAV", 4),
	("iroquois_democracy_war_weary.SAV", 4),
	("celts_space_race.SAV", 4),
	("huns_plague_resources.SAV", 3),
];

/// The draws' child's environment variable that names its save.
const DRAW_CHILD_SAVE: &str = "CIV3R_CITY_SCREEN_DRAW_CHILD_SAVE";

/// The tiles whose yields a city's line draws: its own and the eight
/// nearest, as offsets on the map.
const YIELD_TILES: [(i32, i32); 9] = [
	(0, 0),
	(2, 0),
	(-2, 0),
	(1, 1),
	(1, -1),
	(-1, 1),
	(-1, -1),
	(0, 2),
	(0, -2),
];

/// The city of the city list's slot `slot` drawn by the screen's draws,
/// each on the screen's surface cleared: its line of results, the
/// surface's pixels after each.
fn draw(cx: &mut UiCx<'_>, save: &str, slot: i32) -> Option<String> {
	let city = cx.gs.city_list.object(slot)?;
	let form = cx.ui.city_management.id;
	let at = SurfaceAt::Form(form);
	cx.ui.windows.part_mut::<CityManagementWindow>(form).city = Some(city);
	CityManagementWindow::center(cx, form);
	let clear = |cx: &mut UiCx<'_>| {
		cx.with_surface(at, |calls, s| s.fill(calls.es(), 0, 0, 0x400, 0x300, 0));
	};
	clear(cx);
	CityManagementWindow::draw_luxuries(cx, form);
	let luxuries = pixels_digest(cx, at);
	clear(cx);
	let food = UiRect {
		left: 100,
		top: 100,
		right: 400,
		bottom: 160,
	};
	CityManagementWindow::draw_box(cx, form, 6, &food, 10, 2, 7 + 5 * slot, -1);
	let shields = UiRect {
		left: 100,
		top: 300,
		right: 400,
		bottom: 380,
	};
	CityManagementWindow::draw_box(cx, form, 4, &shields, 12, 3, 20 + 3 * slot, 30);
	let stocks = pixels_digest(cx, at);
	clear(cx);
	let (x, y, owner) = {
		let city_data = &cx.gs.cities[city];
		(
			i32::from(city_data.x),
			i32::from(city_data.y),
			i32::from(city_data.owner),
		)
	};
	for (k, (dx, dy)) in YIELD_TILES.into_iter().enumerate() {
		let (tx, ty) = (x + dx, y + dy);
		let map = &cx.gs.scenario.map;
		if tx < 0 || ty < 0 || tx >= map.width || ty >= map.height {
			continue;
		}
		let k = k as i32;
		draw_tile_yields(cx, Some(at), tx, ty, 60 + 100 * k, 600, owner, k % 2 == 1);
	}
	let yields = pixels_digest(cx, at);
	clear(cx);
	let (r#type, id) = {
		let order = &cx.gs.cities[city].order;
		(order.r#type, order.id)
	};
	if r#type == City::UNIT {
		CityManagementWindow::load_unit_animation(cx, form);
		CityManagementWindow::draw_production_unit(cx, r#type, id, Some(form));
	} else if r#type == City::IMPROVEMENT {
		CityManagementWindow::draw_production_unit(cx, r#type, id, Some(form));
	}
	let art = pixels_digest(cx, at);
	Some(format!(
		"{save} {} luxuries={luxuries:016x} stocks={stocks:016x} yields={yields:016x} order={}/{id} art={art:016x}",
		cx.gs.cities[city].id, r#type
	))
}

/// The cities of `save` drawn in this process: their lines of results.
fn draw_save(install: &Path, save: &str, count: i32) -> Vec<String> {
	let mut loaded = load(
		install,
		save,
		|cx| {
			city_form_static_initialize(cx);
			luxury_list_static_initialize(cx);
			governor_static_initialize(cx);
		},
		|_| {},
	);
	let mut cx = loaded.cx();
	cx.gs.game.random.state = 1;
	cx.es.rand.srand(1);
	fonts_init(&mut cx);
	// The scenario's art that these draws take, which the game's load loads
	// (GameInterface::load_scenario_art) and the headless interface does
	// not, in its order: the units' palettes, the interface's art (the
	// explosions' shade tables, the cities', the domestic advisor's
	// icons, the improvements', the map's and the units'), the citizens'
	// and the city screen's.
	unit_art_load_palettes(&mut cx);
	let path = Scenario::resolve(&mut cx.rules(), b"Art\\ExplosionPalette.pcx", true).to_vec();
	let mut tables = cx.gs.scenario.explosion_palette.take();
	load_civ3_color_tables(&mut cx, &mut tables, &path);
	cx.gs.scenario.explosion_palette = tables;
	load_city_art(&mut cx);
	load_advisor_icons(&mut cx);
	load_espionage_icons(&mut cx);
	load_building_icons(&mut cx, None);
	load_sprites(&mut cx);
	load_unit_icons(&mut cx);
	CitizenArts::load_resources(&mut cx);
	let form = cx.ui.city_management.id;
	CityManagementWindow::load_resources(&mut cx, form);
	// The form's surface, of the screen's size and bits, in the window's
	// making's place.
	cx.with_surface(SurfaceAt::Form(form), |calls, s| {
		s.init(calls, 0x400, 0x300, 16, 1, 0)
	});
	(0..count)
		.filter_map(|slot| draw(&mut cx, save, slot))
		.collect()
}

#[test]
fn city_screen_draws_saves() {
	let Some(install) = std::env::var_os("CIV3_DIR") else {
		return;
	};
	if let Ok(name) = std::env::var(DRAW_CHILD_SAVE) {
		let (save, count) = DRAW_SAVES
			.into_iter()
			.find(|(save, _)| *save == name)
			.unwrap();
		for line in draw_save(Path::new(&install), save, count) {
			report(&line);
		}
		return;
	}
	let names: Vec<&str> = DRAW_SAVES.iter().map(|(save, _)| *save).collect();
	let lines = children(
		"city::city_screen_tests::city_screen_draws_saves",
		DRAW_CHILD_SAVE,
		&names,
	);
	let expected = include_str!("city_screen_tests/draws.txt")
		.lines()
		.filter(|l| !l.starts_with('#') && !l.is_empty());
	civ3_game::testing::assert_lines("city_screen_tests/draws.txt", lines, expected);
}
