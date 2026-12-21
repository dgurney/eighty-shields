//! Checks city drawing routines on committed saves against `expected.txt`. For
//! each save's first cities, draws onto a screen-sized surface: citizen heads
//! (without city-screen mood icons) with grid hit testing, HUD icons with grid
//! hit testing, and framed city sprites at both map scales, then compares
//! labeled state and hit-result vectors and an FNV-1a 64 digest of the pixels.
//! Skipped without `CIV3_DIR`.

use std::path::Path;

use civ3_engine::pcx::{Buffer, BufferOwner};
use civ3_engine::regions::UiRect;

use crate::art::interface_art::{load_city_art, load_espionage_icons};
use crate::art::scenario_art::{CitizenArts, unit_art_load_palettes};
use crate::city::city_draw::{
	city_citizen_id, city_draw_population, clicked_on_espionage_icon, draw_espionage_icons,
	draw_framed,
};
use crate::city::saved_games::{children, load, pixels_digest, report};
use crate::engine::form::SurfaceAt;
use crate::state::UiCx;

/// The saves, and how many of each one's first cities to draw.
const SAVES: [(&str, i32); 6] = [
	("iroquois_wonders.SAV", 4),
	("celts_space_race.SAV", 4),
	("pacific_kamikaze.SAV", 3),
	("hotseat_vikings_3400bc.SAV", 2),
	("diplo_win_soon.SAV", 3),
	("aztecs_telepads.SAV", 3),
];

/// The child's environment variable that names its save.
const CHILD_SAVE: &str = "CIV3R_CITY_DRAW_CHILD_SAVE";

/// Appends a vector in indexed chunks so expected-output diffs identify values.
fn append_words(lines: &mut Vec<String>, prefix: &str, name: &str, words: &[i32]) {
	for (index, chunk) in words.chunks(16).enumerate() {
		let start = index * 16;
		let end = start + chunk.len();
		lines.push(format!("{prefix} {name}[{start}..{end}]={chunk:?}"));
	}
}

/// The city of the city list's slot `slot` drawn on `at`: its lines of results.
fn draw(cx: &mut UiCx<'_>, at: SurfaceAt, save: &str, slot: i32) -> Option<Vec<String>> {
	let city = cx.gs.city_list.object(slot)?;
	cx.with_surface(at, |calls, s| s.fill(calls.es(), 0, 0, 0x400, 0x300, 0));
	let mut rect = UiRect {
		left: 100,
		top: 100,
		right: 700,
		bottom: 150,
	};
	city_draw_population(cx, city, Some(at), &mut rect, 1);
	let mut heads = Vec::new();
	for x in (95..=705).step_by(5) {
		for y in [99, 100, 125, 150, 151] {
			heads.push(city_citizen_id(cx, city, x, y, &mut rect));
		}
	}
	draw_espionage_icons(cx, city, Some(at), 50, 300);
	let mut hud = cx.gs.cities[city].hud_icons.to_vec();
	hud.push(i32::from(cx.gs.cities[city].hud_drawn));
	let mut hits = Vec::new();
	for x in (45..=80).step_by(5) {
		for y in (295..=330).step_by(5) {
			hits.push(clicked_on_espionage_icon(cx.gs, city, x, y));
		}
	}
	draw_framed(cx, city, at, 400, 400, 1, 1, 1);
	draw_framed(cx, city, at, 600, 400, 1, 1, 2);
	let pixels = pixels_digest(cx, at);
	let prefix = format!("{save} {}", cx.gs.cities[city].id);
	let mut lines = vec![format!("{prefix} pixels={pixels:016x}")];
	append_words(&mut lines, &prefix, "heads", &heads);
	append_words(&mut lines, &prefix, "hud", &hud);
	append_words(&mut lines, &prefix, "hits", &hits);
	Some(lines)
}

/// The cities of `save` drawn in this process: their lines of results.
fn draw_save(install: &Path, save: &str, count: i32) -> Vec<String> {
	let mut loaded = load(install, save, |_| {}, |_| {});
	let mut cx = loaded.cx();
	// The scenario's art that these draws take, which the game's load loads
	// (GameInterface::load_scenario_art) and the headless interface does
	// not.
	unit_art_load_palettes(&mut cx);
	load_city_art(&mut cx);
	load_espionage_icons(&mut cx);
	CitizenArts::load_resources(&mut cx);
	let surface = Buffer::new(&mut cx);
	let surface = cx.es.surfaces.insert(surface);
	let at = SurfaceAt::Engine(surface);
	cx.with_surface(at, |calls, s| s.init(calls, 0x400, 0x300, 16, 1, 0));
	(0..count)
		.filter_map(|slot| draw(&mut cx, at, save, slot))
		.flatten()
		.collect()
}

#[test]
fn city_parts_draw_saves() {
	let Some(install) = std::env::var_os("CIV3_DIR") else {
		return;
	};
	if let Ok(name) = std::env::var(CHILD_SAVE) {
		let (save, count) = SAVES.into_iter().find(|(save, _)| *save == name).unwrap();
		for line in draw_save(Path::new(&install), save, count) {
			report(&line);
		}
		return;
	}
	let names: Vec<&str> = SAVES.iter().map(|(save, _)| *save).collect();
	let lines = children(
		"city::city_draw::tests::city_parts_draw_saves",
		CHILD_SAVE,
		&names,
	);
	civ3_game::testing::assert_lines("city_draw", lines, include_str!("expected.txt").lines());
}
