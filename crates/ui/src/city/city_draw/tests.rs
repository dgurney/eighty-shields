//! Checks city drawing routines on committed saves against `expected.txt`. For
//! each save's first cities, draws onto a screen-sized surface: citizen heads
//! (without city-screen mood icons) with grid hit testing, HUD icons with grid
//! hit testing, and framed city sprites at both map scales, then compares
//! FNV-1a 64 digests of the pixel output and hit lists. Skipped without
//! `CIV3_DIR`.

use std::path::Path;

use civ3_engine::pcx::{Surface, SurfaceOwner};
use civ3_engine::regions::UiRect;

use crate::art::interface_art::{cities_load_art, cities_load_icons};
use crate::art::scenario_art::{CitizenArts, unit_art_load_palettes};
use crate::city::city_draw::{
	city_citizen_at, city_draw_citizens, draw_framed, draw_hud_icon, hud_icon_at,
};
use crate::city::saved_games::{children, load, pixels_digest, report, words_digest};
use crate::engine::form::SurfaceAt;
use crate::state::UiCx;

/// The saves, and how many of each one's first cities to draw.
const saves: [(&str, i32); 6] = [
	("iroquois_wonders.SAV", 4),
	("celts_space_race.SAV", 4),
	("pacific_kamikaze.SAV", 3),
	("hotseat_vikings_3400bc.SAV", 2),
	("diplo_win_soon.SAV", 3),
	("aztecs_telepads.SAV", 3),
];

/// The child's environment variable that names its save.
const child_save: &str = "CIV3R_CITY_DRAW_CHILD_SAVE";

/// The city of the city list's slot `slot` drawn on `at`: its line of
/// results.
fn draw(cx: &mut UiCx<'_>, at: SurfaceAt, save: &str, slot: i32) -> Option<String> {
	let city = cx.gs.city_list.object(slot)?;
	cx.with_surface(at, |calls, s| s.fill(calls.es(), 0, 0, 0x400, 0x300, 0));
	let mut rect = UiRect {
		left: 100,
		top: 100,
		right: 700,
		bottom: 150,
	};
	city_draw_citizens(cx, city, Some(at), &mut rect, 1);
	let mut heads = Vec::new();
	for x in (95..=705).step_by(5) {
		for y in [99, 100, 125, 150, 151] {
			heads.push(city_citizen_at(cx, city, x, y, &mut rect));
		}
	}
	draw_hud_icon(cx, city, at, 50, 300);
	let mut hud = cx.gs.cities[city].hud_icons.to_vec();
	hud.push(i32::from(cx.gs.cities[city].hud_drawn));
	let mut hits = Vec::new();
	for x in (45..=80).step_by(5) {
		for y in (295..=330).step_by(5) {
			hits.push(hud_icon_at(cx.gs, city, x, y, 0));
		}
	}
	draw_framed(cx, city, at, 400, 400, 0, 1, 1, 1);
	draw_framed(cx, city, at, 600, 400, 0, 1, 1, 2);
	let pixels = pixels_digest(cx, at);
	Some(format!(
		"{save} {} heads={:016x} hud={:016x} hits={:016x} pixels={pixels:016x}",
		cx.gs.cities[city].id,
		words_digest(&heads),
		words_digest(&hud),
		words_digest(&hits),
	))
}

/// The cities of `save` drawn in this process: their lines of results.
fn draw_save(install: &Path, save: &str, count: i32) -> Vec<String> {
	let mut loaded = load(install, save, |_| {}, |_| {});
	let mut cx = loaded.cx();
	// The scenario's art that these draws take, which the game's load loads
	// (GameInterface::load_scenario_art) and the headless interface does
	// not.
	unit_art_load_palettes(&mut cx);
	cities_load_art(&mut cx);
	cities_load_icons(&mut cx);
	CitizenArts::load(&mut cx);
	let surface = Surface::new(&mut cx);
	let surface = cx.es.surfaces.insert(surface);
	let at = SurfaceAt::Engine(surface);
	cx.with_surface(at, |calls, s| s.init(calls, 0x400, 0x300, 16, 1, 0, 0));
	(0..count)
		.filter_map(|slot| draw(&mut cx, at, save, slot))
		.collect()
}

#[test]
fn the_citys_parts_draw_as_the_cpp_port() {
	let Some(install) = std::env::var_os("CIV3_DIR") else {
		return;
	};
	if let Ok(name) = std::env::var(child_save) {
		let (save, count) = saves.into_iter().find(|(save, _)| *save == name).unwrap();
		for line in draw_save(Path::new(&install), save, count) {
			report(&line);
		}
		return;
	}
	let names: Vec<&str> = saves.iter().map(|(save, _)| *save).collect();
	let lines = children(
		"city::city_draw::tests::the_citys_parts_draw_as_the_cpp_port",
		child_save,
		&names,
	);
	let actual = lines.join("\n");
	let expected = include_str!("expected.txt").trim_end();
	assert_eq!(actual, expected);
}
