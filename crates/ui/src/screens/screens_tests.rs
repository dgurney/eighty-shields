//! Checks `screens::{scenario_*, victory_*, world_setup, screen_fit,
//! screens_start_up}` on committed saves against `screens_tests/expected.txt`:
//!
//! - `fit`: the city screen's boxes, its buttons' boxes and its window's,
//! its units' scroll bar's and its queue window's places, the 1024 by 768
//! block's corner and its background's, as the start-up leaves them and
//! after the screen's fit to each of five sizes and back (`fit_city_form`);
//! then the citizens' box of each of the save's first cities
//! (`CityManagementWindow::place_boxes`).
//! - `scenario<n>`: the scenario screen of the Scenarios folders (1) and of
//! Conquests!' (0): its three lists' ids, names and tags, and its labels;
//! its list box's rows, selection, preview and path after
//! `init_list` (which chooses the first file and loads it for its
//! description); and its paint's pixels.
//! - `status`: the victory status's first page painted on each save, with
//! and without the game's end, and whether its ranking scrolls.
//! - `victory`: the victory screen of five ends on one save and a
//! diplomatic one on another (a child of its own here): its leaders, and
//! its paint with a new remark, the remark shown, fading and gone, from
//! rand seeded with 1: the pixels, the speaker, the bubble and the remark.
//! - `world`: the world setup screen painted with four sets of choices,
//! without its art: its pixels and its hit map's.
//!
//! Every pixel digest is of each pixel as pixel reads it, four bytes
//! little-endian, row by row. Each case runs in a child process of its
//! own; without CIV3_DIR the test does nothing.

use civ3_engine::flc::Sprite;
use civ3_engine::pcx::BufferOwner;
use civ3_engine::regions::WindowId;
use std::fmt::Write as _;
use std::path::Path;

use crate::city::city_form_life::city_form_static_initialize;
use crate::city::city_form_methods::luxury_list_static_initialize;
use crate::city::governor::governor_static_initialize;
use crate::city::saved_games::{children, load, pixels_digest, report};
use crate::city_form::CityManagementWindow;
use crate::controls::button_input::set_class;
use crate::controls::control_art::load_icons;
use crate::controls::interface_start_up::fonts_init;
use crate::controls::ui_styles::font_get;
use crate::end_screens::VictoryScreen;
use crate::engine::form::{GraphicWindow, SurfaceAt, Window};
use crate::front_end::WorldSetup;
use crate::list_box::ListBoxBase;
use crate::main_screen::Console;
use crate::scenario_list::ScenarioScreen;
use crate::screens::scenario_list::{ScenarioList, list_mut};
use crate::screens::screen_fit::fit_city_form;
use crate::screens::screen_statics as statics;
use crate::screens::screens_start_up::centred_block_corner;
use crate::state::UiCx;
use crate::victory_status::HistographView;

const CHILD_CASE: &str = "CIV3R_SCREENS_TEST_CASE";

/// The cases, each a child's: the saves of the victory status's.
const CASES: [&str; 12] = [
	"fit",
	"scenario",
	"status middle_ages_histograph.SAV",
	"status benchmark_civ3complete.SAV",
	"status celts_space_race.SAV",
	"status diplo_win_soon.SAV",
	"status huns_fall_of_rome_battles.SAV",
	"status rome_multiplayer.SAV",
	"status iroquois_wonders.SAV",
	"victory",
	"victory diplo_win_soon.SAV",
	"world",
];

#[test]
fn screens_compute_and_draw() {
	let Some(install) = std::env::var_os("CIV3_DIR") else {
		return;
	};
	if let Ok(case) = std::env::var(CHILD_CASE) {
		run_case(Path::new(&install), &case);
		return;
	}
	let lines = children(
		"screens::screens_tests::screens_compute_and_draw",
		CHILD_CASE,
		&CASES,
	);
	let expected = include_str!("screens_tests/expected.txt")
		.lines()
		.filter(|l| !l.is_empty());
	civ3_game::testing::assert_lines("screens_tests/expected.txt", lines, expected);
}

fn hex(v: u64) -> String {
	format!("{v:016x}")
}

/// Game text quoted for a one-line expected result, without losing non-UTF-8 bytes.
fn quoted(text: &[u8]) -> String {
	match std::str::from_utf8(text) {
		Ok(text) => format!("{text:?}"),
		Err(_) => format!("\"{}\"", text.escape_ascii()),
	}
}

/// The interface's static objects that the cases take, constructed before
/// the engine starts, as the start-up constructs them.
fn statics(cx: &mut UiCx<'_>) {
	statics::main_screen_initialize(cx);
	city_form_static_initialize(cx);
	luxury_list_static_initialize(cx);
	governor_static_initialize(cx);
	statics::scenario_pane_middle_initialize(cx);
	statics::scenario_background_initialize(cx);
	statics::scenario_pane_bottom_initialize(cx);
	statics::scenario_pane_bottom_left_initialize(cx);
	statics::scenario_pane_bottom_right_initialize(cx);
	statics::scenario_pane_left_initialize(cx);
	statics::scenario_pane_right_initialize(cx);
	statics::scenario_pane_top_initialize(cx);
	statics::scenario_pane_top_left_initialize(cx);
	statics::scenario_pane_top_right_initialize(cx);
	statics::scenario_icon_bic_initialize(cx);
	statics::scenario_icon_bix_initialize(cx);
	statics::scenario_icon_file_initialize(cx);
	statics::scenario_list_bic_initialize(cx);
	statics::scenario_list_bix_initialize(cx);
	statics::scenario_list_biq_initialize(cx);
	let status = cx.ui.histograph_view.id;
	HistographView::construct(cx, status);
}

/// What the game's start-up has made of the screens that the cases take by
/// the time a save loads (the screens' start-up and the scenario's art
/// that they read): the main screen's window, the city screen's, the fonts
/// and the controls' art.
fn start_up(cx: &mut UiCx<'_>) {
	let main = cx.ui.console.id;
	Console::init(cx, main);
	let city = cx.ui.city_management.id;
	CityManagementWindow::init(cx, city);
	fonts_init(cx);
	load_icons(cx);
	CityManagementWindow::load_resources(cx, city);
}

fn run_case(install: &Path, case: &str) {
	let save = match case.split_once(' ') {
		Some((_, save)) => save,
		None => match case {
			"scenario" => "rome_multiplayer.SAV",
			_ => "benchmark_civ3complete.SAV",
		},
	};
	let mut loaded = load(install, save, statics, start_up);
	let mut cx = loaded.cx();
	cx.gs.game.random.state = 1;
	cx.es.rand.srand(1);
	match case.split(' ').next() {
		Some("fit") => fit(&mut cx),
		Some("scenario") => scenario(&mut cx),
		Some("status") => status(&mut cx, save),
		Some("victory") if save == "diplo_win_soon.SAV" => {
			let me = cx.ui.screen_player();
			victory_case(&mut cx, "diplomatic", VictoryScreen::DIPLOMATIC, me);
		}
		Some("victory") => victory(&mut cx),
		Some("world") => world(&mut cx),
		_ => unreachable!("{case}"),
	}
}

fn fill(cx: &mut UiCx<'_>, at: SurfaceAt, width: u32, height: u32, colour: u32) {
	cx.with_surface(at, |calls, s| {
		s.fill(calls.es(), 0, 0, width, height, colour)
	});
}

fn list_entries(cx: &mut UiCx<'_>, which: ScenarioList) -> Vec<String> {
	list_mut(cx.ui, which).list.rewind();
	let count = list_mut(cx.ui, which).list.count;
	let mut entries = Vec::new();
	for index in 0..count {
		let node = list_mut(cx.ui, which).list.cursor.expect("a cursor");
		let id = cx.es.name_nodes[node].id;
		let item = cx.es.name_nodes[node].item.expect("an item");
		let item = &cx.es.name_items[item];
		entries.push(format!(
			"entry={index} id={id} name={} tag={}",
			quoted(item.name.as_deref().unwrap_or_default()),
			item.tag
		));
		list_mut(cx.ui, which).list.advance(&cx.es.name_nodes);
	}
	entries
}

fn scenario(cx: &mut UiCx<'_>) {
	civ3_game::testing::hide_optional_scenarios();
	for scenarios in [1, 0] {
		let id = cx.ui.windows.make::<ScenarioScreen>(cx.es).id;
		ScenarioScreen::construct(cx, id, scenarios);
		ScenarioScreen::load_text(cx, id);
		ScenarioScreen::load_art(cx);
		ScenarioScreen::load_scenarios(cx, id);
		let tag = format!("scenario{scenarios}");
		for (which, name) in [
			(ScenarioList::Biq, "biq"),
			(ScenarioList::Bix, "bix"),
			(ScenarioList::Bic, "bic"),
		] {
			let entries = list_entries(cx, which);
			report(&format!("{tag} {name} count={}", entries.len()));
			for entry in entries {
				report(&format!("{tag} {name} {entry}"));
			}
		}
		let labels = &cx.ui.windows.part::<ScenarioScreen>(id).labels;
		report(&format!("{tag} labels count={}", labels.len()));
		for (index, label) in labels.iter().enumerate() {
			report(&format!(
				"{tag} label={index} text={}",
				quoted(label.view())
			));
		}
		let (w, h) = (cx.gs.scenario.screen_width, cx.gs.scenario.screen_height);
		GraphicWindow::init(cx, id, 0, 0, w, h, None, 0, None, None, None);
		ScenarioScreen::init_buttons(cx, id);
		ScenarioScreen::init_list(cx, id);
		let s = cx.ui.windows.part::<ScenarioScreen>(id);
		let base = cx.ui.windows.part::<ListBoxBase>(s.list.id);
		report(&format!(
			"{tag} shown rows {} selected {} previewed {} path {}",
			base.rows.list.count,
			base.selected,
			s.previewed,
			String::from_utf8_lossy(s.path.view())
		));
		fill(cx, SurfaceAt::Form(id), w as u32, h as u32, 0);
		ScenarioScreen::on_redraw(cx, id);
		let d = pixels_digest(cx, SurfaceAt::Form(id));
		report(&format!("{tag} paint {}", hex(d)));
		ScenarioScreen::close(cx, id);
		ScenarioScreen::destruct(cx, id);
		cx.ui.windows.free(cx.es, id);
	}
}

fn status(cx: &mut UiCx<'_>, save: &str) {
	let id = cx.ui.histograph_view.id;
	for over in [0u8, 1] {
		cx.ui.windows.part_mut::<HistographView>(id).game_over = over;
		HistographView::init(cx, id, false);
		let s = cx.ui.windows.part_mut::<HistographView>(id);
		s.game_over = over;
		s.page = HistographView::STATUS;
		fill(cx, SurfaceAt::Form(id), 1024, 768, 0);
		HistographView::on_redraw(cx, id);
		let d = pixels_digest(cx, SurfaceAt::Form(id));
		report(&format!(
			"status {save} {over} {} scrolls {}",
			hex(d),
			cx.ui.victory_status_scrolls
		));
		HistographView::close(cx, id);
	}
}

/// A victory screen of the frame, made and constructed as its storage's
/// constructor makes it: its form and its sprites.
fn victory_screen(cx: &mut UiCx<'_>) -> WindowId {
	let id = cx.ui.windows.make::<VictoryScreen>(cx.es).id;
	GraphicWindow::construct(cx, id);
	set_class(
		cx,
		id,
		civ3_base::vtable!(VICTORY_SCREEN_VTABLE),
		civ3_base::vtable!(VICTORY_SCREEN_PART_VTABLE),
	);
	let sprites: Vec<_> = cx.ui.windows.part::<VictoryScreen>(id).sprites().collect();
	for sprite in sprites {
		cx.es.sprites[sprite.0] = Sprite::new();
	}
	id
}

fn victory_case(cx: &mut UiCx<'_>, name: &str, kind: i32, winner: i32) {
	let id = victory_screen(cx);
	let v = cx.ui.windows.part_mut::<VictoryScreen>(id);
	v.winner = winner;
	v.kind = kind;
	VictoryScreen::init(cx, id);
	let v = cx.ui.windows.part::<VictoryScreen>(id);
	let leaders: String = v.leaders.iter().map(|p| format!("{p},")).collect();
	report(&format!(
		"victory {name} leaders {leaders} count {}",
		v.leader_count
	));
	let paint = |cx: &mut UiCx<'_>, what: &str, last_less: u32, next_more: u32| {
		cx.es.rand.srand(1);
		let t0 = civ3_core::timer::milliseconds();
		let v = cx.ui.windows.part_mut::<VictoryScreen>(id);
		v.last_change = t0.wrapping_sub(last_less);
		v.next_change = t0.wrapping_add(next_more);
		fill(cx, SurfaceAt::Form(id), 1024, 768, 0);
		VictoryScreen::on_redraw(cx, id);
		let d = pixels_digest(cx, SurfaceAt::Form(id));
		let v = cx.ui.windows.part::<VictoryScreen>(id);
		report(&format!(
			"victory {name} {what} {} speaker {} lines {} at {},{} remark {} rand {}",
			hex(d),
			v.speaker,
			v.remark_lines,
			v.bubble_x,
			v.bubble_y,
			quoted(v.remark.view()),
			cx.es.rand.state()
		));
	};
	paint(cx, "new", 0, 0);
	paint(cx, "shown", 0x100, 0x1000);
	paint(cx, "fading", 0x1500, 0x1000);
	cx.ui.windows.part_mut::<VictoryScreen>(id).hovered = VictoryScreen::CLOSE_BOX;
	paint(cx, "gone", 0x1900, 0x1000);
}

fn victory(cx: &mut UiCx<'_>) {
	let me = cx.ui.screen_player();
	victory_case(cx, "domination", VictoryScreen::DOMINATION, me);
	victory_case(cx, "culture", VictoryScreen::CULTURE, me);
	victory_case(cx, "space", VictoryScreen::SPACE_RACE, me);
	victory_case(cx, "defeat", VictoryScreen::DEFEAT, 3);
	victory_case(cx, "retirement", VictoryScreen::RETIREMENT, me);
}

fn world(cx: &mut UiCx<'_>) {
	let id = cx.ui.windows.make::<WorldSetup>(cx.es).id;
	WorldSetup::construct(cx, id);
	GraphicWindow::init(cx, id, 0, 0, 0x400, 0x300, None, 0, None, None, None);
	let title = font_get(cx, 0x18, 0);
	let heading = font_get(cx, 0xe, 0);
	let choice = font_get(cx, 0xe, 0);
	let w = cx.ui.windows.part_mut::<WorldSetup>(id);
	w.title_font = title;
	w.heading_font = heading;
	w.choice_font = choice;
	let hit = w.hit_map;
	cx.with_surface(SurfaceAt::Engine(hit.0), |calls, s| {
		s.init(calls, 0x400, 0x300, 8, 1, 0)
	});
	let choices: [[i32; 8]; 4] = [
		[2, 3, 1, 1, 0, 2, 1, WorldSetup::SPOT_LANDMASS + 4],
		[5, 0, 2, 3, 3, 3, 3, WorldSetup::SPOT_CLIMATE + 3],
		[0, 5, 0, 0, 2, 0, 0, 3],
		[1, 1, 2, 2, 1, 1, 2, WorldSetup::SPOT_AGE + 1],
	];
	for (k, c) in choices.iter().enumerate() {
		let w = cx.ui.windows.part_mut::<WorldSetup>(id);
		w.world_size = c[0];
		w.barbarian_activity = c[1];
		w.ocean_coverage = c[2];
		w.landmass = c[3];
		w.aridity = c[4];
		w.temperature = c[5];
		w.age = c[6];
		w.hovered = c[7];
		fill(cx, SurfaceAt::Engine(hit.0), 0x400, 0x300, 0xff);
		fill(cx, SurfaceAt::Form(id), 0x400, 0x300, 0);
		WorldSetup::on_redraw(cx, id);
		let d = pixels_digest(cx, SurfaceAt::Form(id));
		let h = pixels_digest(cx, SurfaceAt::Engine(hit.0));
		report(&format!("world {k} {} {}", hex(d), hex(h)));
	}
}

fn box_text(b: &[i32; 4]) -> String {
	format!("{},{},{},{}", b[0], b[1], b[2], b[3])
}

fn fit(cx: &mut UiCx<'_>) {
	let city = cx.ui.city_management.id;
	let record = |cx: &mut UiCx<'_>, what: &str| {
		let f = cx.ui.windows.part::<CityManagementWindow>(city);
		let boxes = [
			("map_box", &f.map_box),
			("citizens_box", &f.citizens_box),
			("bottom_fade_bar_box", &f.bottom_fade_bar_box),
			("top_fade_bar_box", &f.top_fade_bar_box),
			("improvements_box", &f.improvements_box),
			("luxuries_column_box", &f.luxuries_column_box),
			("culture_box", &f.culture_box),
			("shields_box", &f.shields_box),
			("zero_height_box", &f.zero_height_box),
			("surplus_box", &f.surplus_box),
			("eaten_box", &f.eaten_box),
			("commerce_box", &f.commerce_box),
			("tax_box", &f.tax_box),
			("science_box", &f.science_box),
			("luxury_box", &f.luxury_box),
			("corruption_box", &f.corruption_box),
			("food_box", &f.food_box),
			("shields_stock_box", &f.shields_stock_box),
			("units_box", &f.units_box),
			("pollution_box", &f.pollution_box),
			("lower_panel_box", &f.lower_panel_box),
			("queue_window_box", &f.queue_window_box),
			("previous_box", &f.previous_box),
			("next_box", &f.next_box),
			("city_view_box", &f.city_view_box),
			("close_box", &f.close_box),
			("hurry_box", &f.hurry_box),
			("resources_box", &f.resources_box),
			("governor_box", &f.governor_box),
			("draft_box", &f.draft_box),
			("production_box", &f.production_box),
		];
		for group in boxes.chunks(8) {
			let mut line = format!("fit {what} boxes");
			for (name, b) in group {
				write!(line, " {name}={}", box_text(b)).unwrap();
			}
			report(&line);
		}
		let (units, queue) = (f.units_scroll_bar.id, f.queue_window.id);
		for (name, window) in [
			("city", city),
			("units_scroll_bar", units),
			("queue_window", queue),
		] {
			let w: &Window = cx.ui.windows.window(window);
			report(&format!(
				"fit {what} window {name} left={} top={} area_left={} area_top={} area_right={} area_bottom={}",
				w.left, w.top, w.area_left, w.area_top, w.area_right, w.area_bottom
			));
		}
		let (bx, by) = centred_block_corner(cx);
		let (x, y) = CityManagementWindow::background_corner(cx, city);
		report(&format!(
			"fit {what} corners centred_block={bx},{by} background={x},{y}"
		));
	};
	record(cx, "start");
	// Its places over sizes, as the screen's fit moves them.
	for (w, h) in [
		(1280u32, 800u32),
		(1920, 1080),
		(1366, 768),
		(1024, 768),
		(2560, 1440),
	] {
		let block_before = centred_block_corner(cx);
		let city_before = CityManagementWindow::background_corner(cx, city);
		cx.gs.scenario.screen_width = w as i32;
		cx.gs.scenario.screen_height = h as i32;
		fit_city_form(cx, city, block_before, city_before, w, h);
		record(cx, &format!("{w}x{h}"));
	}
	// The boxes of a city of each size.
	for id in 0..=cx.gs.city_list.last {
		let Some(c) = civ3_game::state::find_city(cx.gs, id) else {
			continue;
		};
		cx.ui.windows.part_mut::<CityManagementWindow>(city).city = Some(c);
		CityManagementWindow::place_boxes(cx, city);
		let b = cx
			.ui
			.windows
			.part::<CityManagementWindow>(city)
			.citizens_box;
		report(&format!("fit city {id} {}", box_text(&b)));
		if id > 40 {
			break;
		}
	}
	cx.ui.windows.part_mut::<CityManagementWindow>(city).city = None;
	// The screen as the other cases take it.
	let block_before = centred_block_corner(cx);
	let city_before = CityManagementWindow::background_corner(cx, city);
	cx.gs.scenario.screen_width = 1024;
	cx.gs.scenario.screen_height = 768;
	fit_city_form(cx, city, block_before, city_before, 1024, 768);
	record(cx, "back");
}
