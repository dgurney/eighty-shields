//! Checks City View layout, art selection, and rendering on committed saves
//! against `expected.txt`. For each save's first cities, opens the view as
//! `CityView::goto_city` does and paints onto a screen-sized form surface
//! (skipping window creation, close button, and modal loop), comparing the
//! layout metadata (layout, terrain, water, culture, and era), labeled road
//! grid and building-art arrays, and FNV-1a 64 digests of the rendered pixels
//! and hit map. Skipped without `CIV3_DIR`.

use std::path::Path;

use civ3_engine::pcx::BufferOwner;
use civ3_engine::regions::WindowId;
use civ3_engine::sprites::load_civ3_color_tables;
use civ3_game::scenario::Scenario;
use civ3_game::state::player;

use crate::aerial_view::CityView;
use crate::city::saved_games::{children, load, pixels_digest, report};
use crate::engine::form::{GraphicWindow, SurfaceAt};
use crate::state::UiCx;

/// The saves, and how many of each one's first cities to draw.
const SAVES: [(&str, i32); 9] = [
	("iroquois_wonders.SAV", 4),
	("celts_space_race.SAV", 4),
	("middle_ages_flags.SAV", 4),
	("huns_plague_resources.SAV", 3),
	("pacific_kamikaze.SAV", 3),
	("hotseat_vikings_3400bc.SAV", 2),
	("benchmark_civ3complete.SAV", 3),
	("diplo_win_soon.SAV", 3),
	("aztecs_telepads.SAV", 3),
];

/// Appends an array in indexed chunks so expected-output diffs identify values.
fn append_words(lines: &mut Vec<String>, prefix: &str, name: &str, words: &[i32]) {
	for (index, chunk) in words.chunks(16).enumerate() {
		let start = index * 16;
		let end = start + chunk.len();
		lines.push(format!("{prefix} {name}[{start}..{end}]={chunk:?}"));
	}
}

/// The view opened on the city of the city list's slot `slot` and painted,
/// but for the window's own steps: its lines of results.
fn draw(cx: &mut UiCx<'_>, id: WindowId, save: &str, slot: i32) -> Option<Vec<String>> {
	let city = cx.gs.city_list.object(slot)?;
	// CityView::goto_city, from the era to the tables.
	let era = player(cx.gs, u32::from(cx.gs.cities[city].owner)).era;
	let v = cx.ui.windows.part_mut::<CityView>(id);
	v.cursor_set = 0;
	v.era = era;
	v.river_mouth = 0;
	CityView::set_city(cx, id, Some(city));
	CityView::load_water_art(cx, id);
	let hit_map = cx.ui.windows.part::<CityView>(id).hit_map.0;
	cx.with_surface(SurfaceAt::Engine(hit_map), |calls, s| {
		s.init(calls, 0x400, 0x300, 8, 1, 0)
	});
	let (width, height) = (cx.gs.scenario.screen_width, cx.gs.scenario.screen_height);
	cx.with_surface(SurfaceAt::Engine(hit_map), |calls, s| {
		s.fill(calls.es(), 0, 0, width as u32, height as u32, 0xff)
	});
	let v = cx.ui.windows.part_mut::<CityView>(id);
	v.hovered = -1;
	v.last_hovered = -1;
	v.lot_override = [CityView::EMPTY; 13 * 17];
	v.landmark_twice = [-1; 0xff];
	// The form's surface, of the screen's size and bits, in the window's
	// making's place.
	cx.with_surface(SurfaceAt::Form(id), |calls, s| {
		s.init(calls, 0x400, 0x300, 16, 1, 0)
	});
	// CityView::on_redraw, but for its close button.
	CityView::determine_city_size(cx, id);
	GraphicWindow::fill(cx, id, 0x80000000);
	CityView::set_background_art(cx, id, false);
	let background = cx.ui.windows.part::<CityView>(id).background.0;
	cx.engine(|calls, ui| {
		calls.with_sprite(background, |calls, s| {
			let dest = &ui.windows.part::<GraphicWindow>(id).surface;
			s.draw_254(calls.es(), Some(dest), 0, 0, None);
		});
	});
	let (terrain, water) = {
		let v = cx.ui.windows.part::<CityView>(id);
		(v.terrain, v.water)
	};
	CityView::draw_water_art(cx, id, terrain, water);
	CityView::plan_roads(cx, id);
	CityView::draw_roads(cx, id);
	CityView::draw_main_road(cx, id);
	CityView::draw_city(cx, id);
	let form = pixels_digest(cx, SurfaceAt::Form(id));
	let hit = pixels_digest(cx, SurfaceAt::Engine(hit_map));
	let v = cx.ui.windows.part::<CityView>(id);
	let prefix = format!("{save} {}", cx.gs.cities[city].id);
	let mut lines = vec![format!(
		"{prefix} layout={} terrain={} water={} culture={} era={} river={} mouth={} form={form:016x} hit={hit:016x}",
		v.layout, v.terrain, v.water, v.culture, v.era, v.near_river, v.river_mouth,
	)];
	append_words(&mut lines, &prefix, "roads", &v.roads);
	append_words(&mut lines, &prefix, "arts", &v.art_of);
	CityView::clean_memory(cx, id);
	Some(lines)
}

/// The child's environment variable that names its save.
const CHILD_SAVE: &str = "CIV3R_AERIAL_VIEW_CHILD_SAVE";

/// The cities of `save` drawn in this process: their lines of results.
fn draw_save(install: &Path, save: &str, count: i32) -> Vec<String> {
	let mut loaded = load(
		install,
		save,
		// The global view's static constructor runs before the engine's
		// start, its screens' start-up after it.
		|cx| {
			let id = cx.ui.city_view.id;
			CityView::construct(cx, id);
		},
		|cx| {
			let id = cx.ui.city_view.id;
			CityView::init(cx, id);
		},
	);
	let mut cx = loaded.cx();
	// The explosions' shade tables, as the interface's start-up makes them.
	let path = Scenario::resolve(&mut cx.rules(), b"Art\\ExplosionPalette.pcx", true).to_vec();
	let mut tables = cx.gs.scenario.explosion_palette.take();
	load_civ3_color_tables(&mut cx, &mut tables, &path);
	cx.gs.scenario.explosion_palette = tables;
	let id = cx.ui.city_view.id;
	(0..count)
		.filter_map(|slot| draw(&mut cx, id, save, slot))
		.flatten()
		.collect()
}

#[test]
fn aerial_city_view_draws_saves() {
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
		"city::aerial_view::tests::aerial_city_view_draws_saves",
		CHILD_SAVE,
		&names,
	);
	civ3_game::testing::assert_lines("aerial_view", lines, include_str!("expected.txt").lines());
}
