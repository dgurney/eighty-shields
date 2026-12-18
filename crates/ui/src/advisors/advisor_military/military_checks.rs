//! Checks military advisor and spaceship screen outputs on committed saves
//! against `military_checks.txt`. Each save loads in a child process
//! (`saved_games`) with RNG seeds fixed to 1, the screens constructed as at
//! start-up, and the scenario art and Civilopedia entries loaded.
//!
//! For each save, the test builds a 1024x768 16-bit military advisor surface,
//! fills the advisors form background with stripes, populates labels `"L0"` to
//! `"L37"`, and selects the first met rival player. It checks FNV-1a 64 pixel
//! digests and layout state (rows, counts, bar ranges) for each draw pass and
//! the full draw, bar arrangement, hit testing by city and unit type, mouse
//! moves, wheel, bar and button scrolling, plus the spaceship screen's load,
//! fill, hot spots, paint, and mouse moves. Skipped without `CIV3_DIR`.

use std::fmt::Write as _;
use std::path::Path;

use civ3_base::F32;
use civ3_core::hash::{FNV_BASIS, fnv1a64};
use civ3_engine::pcx::BufferOwner;
use civ3_engine::regions::{UiRect, WindowId};
use civ3_game::city::CityRef;
use civ3_game::state::player;
use civ3_game::unit::UnitRef;

use crate::advisor_military::{MilitaryAdvisor, UnitRows};
use crate::advisor_spaceship::SpaceShipView;
use crate::advisors::advisor_base::screen_player;
use crate::advisors::{AdvisorAi, AdvisorMessageAt};
use crate::advisors_form::AdvisorWindow;
use crate::art::interface_art::load_unit_icons;
use crate::art::scenario_art::unit_art_load_palettes;
use crate::city::city_form_life::city_form_static_initialize;
use crate::city::saved_games::{children, load, pixels_digest, report};
use crate::city_form::CityManagementWindow;
use crate::civilopedia::Civilopedia;
use crate::controls::interface_start_up::fonts_init;
use crate::engine::form::{GraphicWindow, SurfaceAt};
use crate::state::UiCx;

const SAVES: [&str; 4] = [
	"benchmark_civ3complete.SAV",
	"xerxes_war_few_turns_from_score_win.SAV",
	"doomstack_almost_dead.sav",
	"celts_space_race.SAV",
];

const CHILD_SAVE: &str = "CIV3R_MILITARY_ADVISOR_CHILD_SAVE";

#[test]
fn military_advisor_and_spaceship_checks() {
	let Some(install) = std::env::var_os("CIV3_DIR") else {
		return;
	};
	if let Ok(save) = std::env::var(CHILD_SAVE) {
		for line in run_save(Path::new(&install), &save) {
			report(&line);
		}
		return;
	}
	let lines = children(
		"advisors::advisor_military::military_checks::military_advisor_and_spaceship_checks",
		CHILD_SAVE,
		&SAVES,
	);
	let expected = include_str!("military_checks.txt")
		.lines()
		.filter(|l| !l.starts_with('#') && !l.is_empty());
	civ3_game::testing::assert_lines("military_checks.txt", lines, expected);
}

fn screen<'a>(cx: &'a mut UiCx<'_>, id: WindowId) -> &'a mut MilitaryAdvisor {
	cx.ui.windows.part_mut::<MilitaryAdvisor>(id)
}

/// The surface at `at` made `w` by `h` of 16 bits.
fn make_surface(cx: &mut UiCx<'_>, at: SurfaceAt, w: u32, h: u32) {
	cx.with_surface(at, |calls, s| s.init(calls, w, h, 16, 1, 0));
}

fn fill(cx: &mut UiCx<'_>, at: SurfaceAt, x: u32, y: u32, w: u32, h: u32, colour: u32) {
	cx.with_surface(at, |calls, s| s.fill(calls.es(), x, y, w, h, colour));
}

fn rows_text(rows: &UnitRows) -> String {
	let mut text = format!(
		"listed={} row_count={} allocated_rows={} player={}",
		i32::from(rows.listed),
		rows.row_count,
		rows.rows.len(),
		rows.player.unwrap_or(-1)
	);
	for (index, row) in rows.rows.iter().enumerate() {
		if !row.listed {
			assert_eq!(
				(row.r#type, row.count, row.units.len()),
				(-1, 0, 0),
				"unlisted row {index}"
			);
			continue;
		}
		// The list reserves ten slots at a time, keeping one spare.
		let used = row.count as usize;
		let slots = if used == 0 {
			0
		} else {
			used.div_ceil(9) * 9 + 1
		};
		assert_eq!(row.units.len(), slots, "allocated slots for row {index}");
		let (units, unused) = row.units.split_at(used);
		assert!(
			unused.iter().all(|&id| id == 0),
			"unused slots for row {index}: {unused:?}"
		);
		write!(
			text,
			" row={index} type={} count={} units={units:?}",
			row.r#type, row.count,
		)
		.unwrap();
	}
	text
}

fn list(values: &[i32]) -> String {
	values
		.iter()
		.map(|v| v.to_string())
		.collect::<Vec<_>>()
		.join(",")
}

fn run_save(install: &Path, save: &str) -> Vec<String> {
	let mut loaded = load(
		install,
		save,
		|cx| {
			let military = cx.ui.military_advisor.id;
			MilitaryAdvisor::construct(cx, military);
			let spaceship = cx.ui.spaceship_screen.id;
			SpaceShipView::construct(cx, spaceship);
			let advisors = cx.ui.advisors.id;
			AdvisorWindow::construct(cx, advisors);
			city_form_static_initialize(cx);
			let civilopedia = cx.ui.civilopedia.id;
			Civilopedia::construct(cx, civilopedia);
		},
		|cx| {
			// The interface's start-up's fonts, then the screens' start-up's
			// part for the military advisor (AdvisorWindow::init): the
			// advisors' form, then its screen in the form's area, made.
			fonts_init(cx);
			let advisors = cx.ui.advisors.id;
			GraphicWindow::init(
				cx, advisors, 0, 0, 0x400, 0x300, None, 0x20, None, None, None,
			);
			let military = cx.ui.military_advisor.id;
			let mut area = UiRect {
				left: 0,
				top: 0,
				right: 0x400,
				bottom: 0x300,
			};
			GraphicWindow::set_rect(
				cx,
				military,
				Some(&mut area),
				None,
				0x1000000,
				Some(advisors),
				None,
				None,
			);
			MilitaryAdvisor::on_advisor_init(cx, military);
		},
	);
	let mut cx = loaded.cx();
	cx.gs.game.random.state = 1;
	cx.es.rand.srand(1);
	// The scenario's art that these draws take, which the game's load loads
	// (GameInterface::load_scenario_art) and the headless one does not:
	// the units' palettes and their icons, the city screen's (whose icons
	// the cities' rows draw) and the advisors' form's (whose word box the
	// advisor's paint draws).
	unit_art_load_palettes(&mut cx);
	load_unit_icons(&mut cx);
	let form = cx.ui.city_management.id;
	CityManagementWindow::load_resources(&mut cx, form);
	let advisors = cx.ui.advisors.id;
	AdvisorWindow::load(&mut cx, advisors);
	// And the Civilopedia's entries, which the spaceship's rows link to.
	let civilopedia = cx.ui.civilopedia.id;
	Civilopedia::init(
		&mut cx,
		civilopedia,
		civ3_base::literals::source::STR_CIVILOPEDIA_FILE,
		civ3_base::literals::source::STR_PEDIA_ICONS,
		false,
	);
	// The spaceship screen's two colours, which their static constructors
	// set in the game's start-up.
	cx.ui.spaceship_colors = [[-0x44, 0x73, 0x34], [0x17, 0x5d, 0x40]];
	let mut out = Vec::new();
	military(&mut cx, save, &mut out);
	spaceship(&mut cx, save, &mut out);
	out
}

fn military(cx: &mut UiCx<'_>, save: &str, out: &mut Vec<String>) {
	let id = cx.ui.military_advisor.id;
	let at = SurfaceAt::Form(id);
	make_surface(cx, at, 0x400, 0x300);
	let back = SurfaceAt::Form(cx.ui.advisors.id);
	make_surface(cx, back, 0x400, 0x300);
	for y in 0..0x300 {
		fill(cx, back, 0, y, 0x400, 1, 0x8000_0000 | ((y * 37) & 0x7fff));
	}
	for k in 0..38 {
		screen(cx, id).section_labels[k].assign(format!("L{k}").as_bytes());
	}
	let me = screen_player(cx);
	let mut shown = -1;
	for player_slot in 1..32 {
		let in_game =
			cx.gs.game.active_players & (1u32 << (player(cx.gs, player_slot as u32).id & 31)) != 0;
		if in_game
			&& player_slot != me
			&& player(cx.gs, me as u32).contact[player_slot as usize] & 1 != 0
		{
			shown = player_slot;
			break;
		}
	}
	screen(cx, id).shown_player = shown;
	out.push(format!("{save} military me={me} shown={shown}"));
	let clear = |cx: &mut UiCx<'_>| fill(cx, at, 0, 0, 0x400, 0x300, 0x8000_4210);
	let mut step = |cx: &mut UiCx<'_>,
	                name: &str,
	                draw: &dyn Fn(&mut UiCx<'_>),
	                what: &dyn Fn(&mut UiCx<'_>) -> String| {
		clear(cx);
		draw(cx);
		let digest = pixels_digest(cx, at);
		let what = what(cx);
		out.push(format!("{save} {name} {digest:016x}{what}"));
	};
	let none = |_: &mut UiCx<'_>| String::new();
	step(
		cx,
		"titles",
		&|cx| MilitaryAdvisor::draw_titles(cx, id),
		&none,
	);
	screen(cx, id).chooser_pointed_at = 1;
	step(
		cx,
		"titles_lit",
		&|cx| MilitaryAdvisor::draw_titles(cx, id),
		&none,
	);
	screen(cx, id).chooser_pointed_at = 0;
	step(
		cx,
		"maintenance",
		&|cx| MilitaryAdvisor::draw_money_stats(cx, id),
		&none,
	);
	screen(cx, id).pointed_tab = 1;
	step(
		cx,
		"tabs",
		&|cx| MilitaryAdvisor::draw_view_select(cx, id),
		&none,
	);
	screen(cx, id).pointed_tab = -1;
	step(
		cx,
		"leaders",
		&|cx| MilitaryAdvisor::draw_leader_info(cx, id),
		&|cx| {
			let (leader, count) = {
				let screen_data = screen(cx, id);
				(screen_data.first_leader, screen_data.leader_count)
			};
			let first = leader.map_or(-1, |u| cx.gs.units[u].id);
			format!(" count={count} first={first}")
		},
	);
	step(
		cx,
		"headings",
		&|cx| MilitaryAdvisor::draw_panel_headings(cx, id),
		&none,
	);
	let ranges = |cx: &mut UiCx<'_>| {
		let screen_data = screen(cx, id);
		format!(
			" capture={} rows={}|{} limits={} counts={}/{}/{}/{}",
			list(&screen_data.capture_ranges),
			list(&screen_data.row_ranges[0]),
			list(&screen_data.row_ranges[1]),
			list(&screen_data.panel_row_limits),
			screen_data.city_row_count[0],
			screen_data.city_row_count[1],
			screen_data.type_row_count[0],
			screen_data.type_row_count[1]
		)
	};
	step(
		cx,
		"taken",
		&|cx| MilitaryAdvisor::draw_captured_units(cx, id),
		&ranges,
	);
	screen(cx, id).panel_columns = [1, 1, 1, 1];
	step(
		cx,
		"taken_paged",
		&|cx| MilitaryAdvisor::draw_captured_units(cx, id),
		&ranges,
	);
	screen(cx, id).panel_columns = [0; 4];
	let rows = |cx: &mut UiCx<'_>| {
		let screen_data = screen(cx, id);
		format!(
			" ours=[{}] shown=[{}]",
			rows_text(&screen_data.our_rows),
			rows_text(&screen_data.shown_rows)
		)
	};
	step(
		cx,
		"our_cities",
		&|cx| MilitaryAdvisor::draw_units_by_city(cx, id, me),
		&ranges,
	);
	screen(cx, id).row_columns[0][0] = 1;
	screen(cx, id).first_city_row[0] = 1;
	step(
		cx,
		"our_cities_paged",
		&|cx| MilitaryAdvisor::draw_units_by_city(cx, id, me),
		&ranges,
	);
	screen(cx, id).row_columns = [[0; 6]; 4];
	screen(cx, id).first_city_row[0] = 0;
	step(
		cx,
		"our_types",
		&|cx| MilitaryAdvisor::draw_units_by_unit_type(cx, id, me),
		&|cx| ranges(cx) + &rows(cx),
	);
	screen(cx, id).row_columns[2][0] = 1;
	screen(cx, id).first_type_row[0] = 1;
	step(
		cx,
		"our_types_paged",
		&|cx| MilitaryAdvisor::draw_units_by_unit_type(cx, id, me),
		&|cx| ranges(cx) + &rows(cx),
	);
	screen(cx, id).row_columns = [[0; 6]; 4];
	screen(cx, id).first_type_row[0] = 0;
	if shown > 0 {
		step(
			cx,
			"shown_cities",
			&|cx| MilitaryAdvisor::draw_units_by_city(cx, id, shown),
			&ranges,
		);
		step(
			cx,
			"shown_types",
			&|cx| MilitaryAdvisor::draw_units_by_unit_type(cx, id, shown),
			&|cx| ranges(cx) + &rows(cx),
		);
	}
	// The whole draw: with nothing under the mouse, with the screen's
	// player's first unit (the map's lines across it), and with the first
	// unit of another whose military map it lacks (refused, the advisor's
	// word said).
	let first_unit = |cx: &UiCx<'_>, mine: bool| {
		let mut unit_id = 0;
		while unit_id <= cx.gs.unit_list.last {
			if let Some(unit_ref) = cx.gs.unit_list.object(unit_id) {
				let owner = cx.gs.units[unit_ref].owner;
				let ok = if mine {
					owner == me
				} else {
					owner != me
						&& player(cx.gs, me as u32).contact[owner as usize]
							& civ3_game::player::Leader::MILITARY_MAP
							== 0
				};
				if ok {
					return Some(unit_ref);
				}
			}
			unit_id += 1;
		}
		None
	};
	for (name, unit) in [
		("draw", None),
		("draw_mine", first_unit(cx, true)),
		("draw_refused", first_unit(cx, false)),
	] {
		screen(cx, id).hovered_unit = unit;
		let words = |cx: &mut UiCx<'_>| {
			let word = cx.ui.advisor_ai.messages[2].view().to_vec();
			let sounded = screen(cx, id).sounded_unit;
			format!(
				" unit={} sounded={} word={}",
				unit.map_or(-1, |u| cx.gs.units[u].id),
				sounded.map_or(-1, |u| cx.gs.units[u].id),
				String::from_utf8_lossy(&word)
			)
		};
		step(cx, name, &|cx| MilitaryAdvisor::draw(cx, id), &words);
	}
	screen(cx, id).hovered_unit = None;
	for (our, theirs) in [(1, 1), (0, 0)] {
		{
			let screen_data = screen(cx, id);
			screen_data.our_cities = our;
			screen_data.shown_cities = theirs;
		}
		MilitaryAdvisor::arrange(cx, id);
		let s = screen(cx, id);
		out.push(format!(
			"{save} arrange {our}{theirs} limits={}",
			list(&s.panel_row_limits)
		));
	}
	// The hit test over the screen, both sides by city: the unit's or the
	// city's id under each point of a grid, or -1.
	{
		let screen_data = screen(cx, id);
		screen_data.our_cities = 1;
		screen_data.shown_cities = 1;
	}
	MilitaryAdvisor::draw_units_by_city(cx, id, me);
	if shown > 0 {
		MilitaryAdvisor::draw_units_by_city(cx, id, shown);
	}
	hits(cx, id, save, "hits", out);
	// Both sides by type: the lists as made, then made anew.
	{
		let screen_data = screen(cx, id);
		screen_data.our_cities = 0;
		screen_data.shown_cities = 0;
	}
	MilitaryAdvisor::draw_units_by_unit_type(cx, id, me);
	if shown > 0 {
		MilitaryAdvisor::draw_units_by_unit_type(cx, id, shown);
	}
	hits(cx, id, save, "type_hits", out);
	crate::advisors::advisor_military::rows_reset(cx, id, false);
	crate::advisors::advisor_military::rows_reset(cx, id, true);
	hits(cx, id, save, "type_hits_anew", out);
	// The mouse's moves over the screen, by city then by type: what each
	// leaves of the tabs, the chooser, the unit or city under it, the
	// cursor and the word box.
	for by_city in [1, 0] {
		{
			let screen_data = screen(cx, id);
			screen_data.our_cities = by_city;
			screen_data.shown_cities = by_city;
		}
		let mut previous_row = None;
		for y in (0..0x300).step_by(7) {
			let mut previous = None;
			let mut row = Vec::new();
			for x in (0..0x400).step_by(7) {
				MilitaryAdvisor::on_mouse_move(cx, id, x as u32, y as u32);
				let (pointed, lit, at, high, unit, city, cursor) = {
					let screen_data = screen(cx, id);
					(
						screen_data.pointed_tab,
						screen_data.highlighted_tab,
						screen_data.chooser_pointed_at,
						screen_data.chooser_highlighted,
						screen_data.hovered_unit,
						screen_data.hovered_city,
						screen_data.map_cursor,
					)
				};
				let away = cx
					.ui
					.windows
					.part::<crate::advisor_base::AdvisorChild>(id)
					.mouse_away;
				let state = [
					pointed,
					lit,
					i32::from(at),
					i32::from(high),
					unit.map_or(-1, |u| cx.gs.units[u].id),
					city.map_or(-1, |c| cx.gs.cities[c].id),
					i32::from(cursor),
					away,
				];
				if previous != Some(state) {
					row.push((x, state));
					previous = Some(state);
				}
			}
			if previous_row.as_ref() != Some(&row) {
				for (x, state) in &row {
					out.push(format!(
						"{save} moves {by_city} x={x} y={y} state={}",
						list(state)
					));
				}
				previous_row = Some(row);
			}
		}
	}
	// The wheel over the lists, their rows and the panels, both ways, by
	// city then by type.
	for by_city in [1, 0] {
		{
			let screen_data = screen(cx, id);
			screen_data.our_cities = by_city;
			screen_data.shown_cities = by_city;
		}
		MilitaryAdvisor::arrange(cx, id);
		for (x, y) in [
			(0x100, 0x150),
			(0x300, 0x150),
			(0x80, 0x170),
			(0x100, 0x1a0),
			(0x250, 0x1c0),
			(0x300, 0x200),
			(0x90, 0x2a0),
			(0x150, 0x2a0),
			(0x260, 0x2a0),
			(0x320, 0x2a0),
		] {
			for delta in [-120, -120, 120, -120] {
				MilitaryAdvisor::wheel(cx, id, delta, x, y);
				let screen_data = screen(cx, id);
				let mut state = Vec::new();
				state.extend(screen_data.row_columns.iter().flatten());
				state.extend(screen_data.panel_columns);
				state.extend(screen_data.first_city_row);
				state.extend(screen_data.first_type_row);
				out.push(format!(
					"{save} wheel {by_city} x={x} y={y} delta={delta} state={}",
					list(&state)
				));
			}
		}
	}
	// The bars' positions and the buttons' scrolls.
	for bar in [0, 1, 2, 3, 4, 7, 11, 12, 15, 19, 20, 23, 24, -1] {
		MilitaryAdvisor::set_scroll(cx, id, bar, 2);
		MilitaryAdvisor::track_scroll(cx, id, bar, 3);
		let screen_data = screen(cx, id);
		let mut state = Vec::new();
		state.extend(screen_data.row_columns.iter().flatten());
		state.extend(screen_data.panel_columns);
		state.extend(screen_data.first_city_row);
		state.extend(screen_data.first_type_row);
		out.push(format!("{save} scrolls bar={bar} state={}", list(&state)));
	}
	for button in [0, 1, 2, 3, 5, 6, 0x13, 0x16, 0x18, 0x19, 0x1a, 0x1b, 0x1c] {
		MilitaryAdvisor::scrolled(cx, id, button);
		let screen_data = screen(cx, id);
		let mut state = Vec::new();
		state.extend(screen_data.row_columns.iter().flatten());
		state.extend(screen_data.first_city_row);
		state.extend(screen_data.first_type_row);
		out.push(format!(
			"{save} scrolls button={button} state={}",
			list(&state)
		));
	}

	// More cycles through the strength comparison even before first contact.
	cx.ui.advisor_ai.message_index[2] = 0;
	assert!(AdvisorAi::parse_military_message(
		cx,
		AdvisorMessageAt::Advisor(2)
	));
	screen(cx, id).shown_player = -1;
	assert!(!AdvisorAi::parse_military_message(
		cx,
		AdvisorMessageAt::Advisor(2)
	));
}

/// The hit test over a grid of the screen: the unit's or the city's id
/// under each point, or -1.
fn hits(cx: &mut UiCx<'_>, id: WindowId, save: &str, name: &str, out: &mut Vec<String>) {
	let mut found = 0;
	let mut previous_row = None;
	for y in (0..0x300).step_by(5) {
		let mut previous = None;
		let mut row = Vec::new();
		for x in (0..0x400).step_by(5) {
			let mut unit: Option<UnitRef> = None;
			let mut city: Option<CityRef> = None;
			MilitaryAdvisor::hit(cx, id, x, y, &mut unit, &mut city);
			let state = (
				unit.map_or(-1, |u| cx.gs.units[u].id),
				city.map_or(-1, |c| cx.gs.cities[c].id),
			);
			if state.0 != -1 || state.1 != -1 {
				found += 1;
			}
			if previous != Some(state) {
				row.push((x, state.0, state.1));
				previous = Some(state);
			}
		}
		if previous_row.as_ref() != Some(&row) {
			for (x, unit, city) in &row {
				out.push(format!("{save} {name} x={x} y={y} unit={unit} city={city}"));
			}
			previous_row = Some(row);
		}
	}
	out.push(format!("{save} {name} found={found}"));
}

fn spaceship(cx: &mut UiCx<'_>, save: &str, out: &mut Vec<String>) {
	let id = cx.ui.spaceship_screen.id;
	SpaceShipView::init(cx, id);
	SpaceShipView::fill(cx, id);
	SpaceShipView::refresh_mouse_buffer(cx, id);
	let view = cx.ui.windows.part::<SpaceShipView>(id);
	let progress: Vec<i32> = view
		.progress
		.iter()
		.map(|p| F32::stored(*p) as i32)
		.collect();
	let mut line = format!(
		"{save} spaceship loaded={} built={:x} hover={} building={} city={} slot={} progress={}",
		view.loaded,
		view.built,
		view.hover,
		list(&view.building),
		list(&view.city),
		list(&view.slot),
		list(&progress)
	);
	if view.loaded == 0 {
		out.push(line);
		return;
	}
	let spots = digest_surface_value(cx, id);
	write!(line, " spots={spots:016x}").unwrap();
	out.push(line);
	// The paint with a part fading in under the mouse and another out.
	{
		let view = cx.ui.windows.part_mut::<SpaceShipView>(id);
		view.tick = 10;
		view.hover = 3;
		view.state[3] = 1;
		view.started[3] = 6;
		view.state[5] = -1;
		view.started[5] = 2;
	}
	let at = SurfaceAt::Form(id);
	fill(cx, at, 0, 0, 0x400, 0x300, 0x8000_4210);
	SpaceShipView::on_redraw(cx, id);
	let digest = pixels_digest(cx, at);
	let s = cx.ui.windows.part::<SpaceShipView>(id);
	let alpha: Vec<i32> = s.alpha.iter().map(|a| F32::stored(*a) as i32).collect();
	let spots = digest_surface_value(cx, id);
	let view = cx.ui.windows.part::<SpaceShipView>(id);
	out.push(format!(
		"{save} spaceship_paint {digest:016x} spots={spots:016x} state={} color={} alpha={} animating={}",
		list(&view.state),
		view.color
			.iter()
			.map(|c| format!("{c:x}"))
			.collect::<Vec<_>>()
			.join(","),
		list(&alpha),
		view.animating
	));
	// The mouse's moves over the screen: the hot spot under it and the
	// parts' fades.
	let mut previous: Option<Vec<i32>> = None;
	for y in (0..0x300).step_by(9) {
		for x in (0..0x400).step_by(9) {
			SpaceShipView::r#move(cx, id, x, y);
			let view = cx.ui.windows.part::<SpaceShipView>(id);
			let mut state = vec![view.hover];
			state.extend(view.state);
			state.extend(view.started.map(|v| v as i32));
			if previous.as_deref() != Some(&state) {
				out.push(format!(
					"{save} spaceship_moves x={x} y={y} state={}",
					list(&state)
				));
				previous = Some(state);
			}
		}
	}
	SpaceShipView::close_screen(cx, id);
}

/// The digest of the spaceship screen's hot spots, as `pixels_digest`'s.
fn digest_surface_value(cx: &mut UiCx<'_>, id: WindowId) -> u64 {
	let mut hash = FNV_BASIS;
	cx.engine(|calls, ui| {
		let es = calls.es();
		let view = &mut ui.windows.part_mut::<SpaceShipView>(id).hot_spots;
		let Some(jgl) = view.jgl_buffer else {
			return;
		};
		let (w, h) = {
			let j = &es.jgl_state.surfaces[jgl];
			(j.width(), j.height())
		};
		let mut row = Vec::with_capacity(w as usize * 4);
		for y in 0..h {
			row.clear();
			for x in 0..w {
				row.extend_from_slice(&view.get_pixel(es, x, y).to_le_bytes());
			}
			hash = fnv1a64(&row, hash);
		}
	});
	hash
}
