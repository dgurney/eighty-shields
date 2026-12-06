//! Checks the palace view, Historical Ranking, replay map and events, and
//! player setup screen on committed saves against `save_tests/expected.txt`
//! (each part and save's line count and FNV-1a 64 digest, with game and CRT
//! RNGs seeded to 1):
//!
//! - `palace`: the screen player's palace given two levels to build and its
//! view loaded in the player's culture group's style (its result, its
//! counts of parts), its parts to choose drawn (PalaceView::command of the
//! style) and painted, the instructions' popup taken as shown; the first
//! part to choose from the top left hovered, painted, clicked (the palace's
//! levels, built mask and parts) and painted again; each style's parts to
//! choose; and Escape's unload.
//! - `rank`: the Historical Ranking set up, then with the screen player's
//! score and five others, each phase's draw at several times on its surface
//! cleared (its pixels, and the bulb sounded, the phase's end and the
//! sounds' flags); its whole paint past the last phase, the close box plain
//! and lit; and its mouse and keys.
//! - `replay`: the replay screen's map view laid out at 426 by 202, then
//! each turn of the log drawn on it (replay_draw_turn, the screen not
//! shown, so that no entry is listed): the territory's and the drawn
//! surfaces' pixels after each, folded, the last ones and the founded
//! cities' tiles kept; then the last three turns undone quietly; then the
//! screen set up (ReplayScreen::set_up) and from the first turn on each
//! turn's date (add_date) and each of its entries' rows (list_entry): the
//! text buffer after each, folded, the rows listed and the screen's place;
//! then, back on the last turn, its paint as listed, with play under the
//! mouse and playing, and with the culture's histograph chosen. Each save
//! runs in its own child process because the screen's rows persist across
//! listings.
//! - `setup`: a player setup screen (made as the game's setup makes it)
//! given what its art's load gives it but the art: its fonts, a surface of
//! the screen's size, its hit map, its choices from the new game's
//! settings, its lists (PlayerSetup::list_civs, and with a human leader
//! make_civ_list and count_civs) and rules (read_rules); its paint (its
//! surface's and hit map's pixels); a move and a left click on the first
//! place of each spot of its hit map but the custom leader's (its choices
//! after each); its paint again; and its players placed.
//!
//! Each part and save runs in a child process (`saved_games`). The
//! interface's start-up (`interface_start_up`, which the game's start-up's
//! Scenario::start_up runs) runs after the engine's start, and the
//! screens' static constructors that the game's start-up runs before it, the
//! palace view's, the replay screen's and the victory status's, and the
//! screens' start-up's reset of the palace view (`PalaceView::init`). The
//! replay screen's per-turn digests and its listed texts go to the
//! standard error where CIV3R_SCREEN_SAVE_TESTS_TURNS is set. Without
//! CIV3_DIR the test does nothing.

use std::path::Path;

use civ3_base::F32;
use civ3_base::crt::format::{Arg, sprintf};
use civ3_core::hash::{FNV_BASIS, fnv1a64};
use civ3_engine::pcx::SurfaceOwner;
use civ3_engine::regions::{UiRect, WindowId};
use civ3_game::replay::Replay;
use civ3_game::state::scenario;

use crate::art::scenario_art::unit_art_load_palettes;
use crate::city::saved_games::{children, load, pixels_digest, report, words_digest};
use crate::controls::interface_start_up::interface_start_up;
use crate::controls::ui_styles::font_get;
use crate::end_screens::RankView;
use crate::engine::form::{Form, SurfaceAt};
use crate::map_view::MapView;
use crate::palace_view::{PalaceIndex, PalaceView};
use crate::player_setup::PlayerSetup;
use crate::replay_screen::ReplayScreen;
use crate::screens::replay_draw::{replay_draw_turn, replay_undraw_turn};
use crate::state::UiCx;
use crate::victory_status::VictoryStatus;

/// Saves tested for each part, in expected-output order.
const parts: [(&str, &[&str]); 4] = [
	(
		"palace",
		&[
			"benchmark_civ3complete.SAV",
			"rome_golden_ages.SAV",
			"persia_cultures_modern.SAV",
			"xerxes_after_score_win_america_peace.SAV",
		],
	),
	(
		"rank",
		&[
			"benchmark_civ3complete.SAV",
			"hiewatha_after_score_win.SAV",
			"space_win.SAV",
		],
	),
	(
		"replay",
		&[
			"middle_ages_histograph.SAV",
			"rome_city_fate.SAV",
			"huns_fall_of_rome_battles.SAV",
			"benchmark_civ3complete.SAV",
			"rome_golden_ages.SAV",
		],
	),
	(
		"setup",
		&[
			"huns_fall_of_rome_battles.SAV",
			"pacific_victory_points.SAV",
			"benchmark_civ3complete.SAV",
			"rome_regicide.SAV",
		],
	),
];

/// The child's environment variable that names its part and save.
const child_case: &str = "CIV3R_SCREEN_SAVE_TESTS_CHILD";

fn hex(v: u64) -> String {
	format!("{v:016x}")
}

fn digest(cx: &mut UiCx<'_>, at: SurfaceAt) -> String {
	hex(pixels_digest(cx, at))
}

fn get_pixel(cx: &mut UiCx<'_>, at: SurfaceAt, x: u32, y: u32) -> u32 {
	cx.with_surface(at, |calls, s| s.get_pixel(calls.es(), x, y))
}

/// The palace part of a save.
fn palace(cx: &mut UiCx<'_>, save: &str, out: &mut Vec<String>) {
	let id = cx.ui.palace_view.id;
	let p = cx.ui.screen_player();
	cx.gs.players[p as usize].flags |= 0x80;
	cx.gs.palaces[p as usize].levels_to_build = 2;
	let race = cx.gs.players[p as usize].race;
	let group = scenario::civilization(cx.gs, race).culture_group;
	let v = cx.ui.windows.part_mut::<PalaceView>(id);
	v.pending_key = 0;
	v.palace = Some(PalaceIndex(p));
	v.reset_style();
	v.style = group;
	let r = PalaceView::load(cx, id);
	let v = cx.ui.windows.part::<PalaceView>(id);
	let mut line = format!(
		"{save} load={r} most={} style={} counts",
		v.most_parts, v.style
	);
	for c in v.part_counts {
		line += &format!(" {c}");
	}
	out.push(line);
	if r != 0 {
		return;
	}
	let style = cx.ui.windows.part::<PalaceView>(id).style;
	PalaceView::command(cx, id, style);
	let surface = SurfaceAt::Engine(cx.ui.windows.part::<PalaceView>(id).surface.0);
	out.push(format!("{save} choices={}", digest(cx, surface)));
	PalaceView::paint(cx, id);
	out.push(format!("{save} paint={}", digest(cx, SurfaceAt::Form(id))));
	// The first part to choose, from the top left.
	let mut first = None;
	'rows: for y in 0..768 {
		for x in 0..1024 {
			if get_pixel(cx, surface, x, y) != 0xff {
				first = Some((x as i32, y as i32));
				break 'rows;
			}
		}
	}
	if let Some((px, py)) = first {
		PalaceView::hover_at(cx, id, px, py);
		let hover = cx.ui.windows.part::<PalaceView>(id).hover;
		out.push(format!("{save} at {px},{py} hover={hover}"));
		PalaceView::paint(cx, id);
		out.push(format!(
			"{save} hovered={}",
			digest(cx, SurfaceAt::Form(id))
		));
		PalaceView::click(cx, id, px, py);
		let palace = cx.gs.palaces[p as usize].clone();
		let hover = cx.ui.windows.part::<PalaceView>(id).hover;
		let choices = digest(cx, surface);
		out.push(format!(
			"{save} clicked levels={}/{} built={} parts={} hover={hover} choices={choices}",
			palace.levels_to_build,
			palace.levels_built,
			palace.built,
			hex(words_digest(&palace.parts))
		));
		PalaceView::paint(cx, id);
		out.push(format!(
			"{save} repaint={}",
			digest(cx, SurfaceAt::Form(id))
		));
	}
	for k in 0..5 {
		PalaceView::command(cx, id, k);
		out.push(format!("{save} style {k}={}", digest(cx, surface)));
	}
	PalaceView::on_key(cx, id, 0, 0x1b);
	let v = cx.ui.windows.part::<PalaceView>(id);
	let mut line = format!("{save} closed loaded={} counts", v.loaded);
	for c in v.part_counts {
		line += &format!(" {c}");
	}
	out.push(line);
}

/// The ranking's phases and times drawn.
const rank_steps: [(i32, i32); 14] = [
	(0, 0),
	(0, 700),
	(0, 1600),
	(0, 3100),
	(1, 100),
	(1, 500),
	(1, 900),
	(1, 1300),
	(1, 2000),
	(2, 100),
	(2, 600),
	(2, 1100),
	(2, 1300),
	(2, 1500),
];

/// The rank part of a save.
fn rank(cx: &mut UiCx<'_>, save: &str, out: &mut Vec<String>) {
	let id = cx.ui.windows.make::<RankView>(cx.es).id;
	RankView::construct(cx, id);
	RankView::set_up(cx, id);
	let (w, h) = {
		let v = cx.ui.windows.part::<RankView>(id);
		let b = &cx.es.sprites[v.background.0];
		(b.width, b.height)
	};
	let closed = cx.ui.windows.part::<RankView>(id).closed;
	out.push(format!("{save} set_up {w}x{h} closed={closed}"));
	let p = cx.ui.screen_player() as usize;
	let scores = [
		cx.gs.players[p].score.get(),
		0.0,
		1000.0,
		1600.0,
		2600.0,
		3300.0,
	];
	for score in scores {
		cx.gs.players[p].score = F32::new(score);
		let v = cx.ui.windows.part_mut::<RankView>(id);
		v.bulb_sounded = -1;
		v.smash_sounded = 0;
		v.result_sounded = 0;
		v.victory_sounded = 0;
		for (phase, elapsed) in rank_steps {
			cx.ui.windows.part_mut::<RankView>(id).phase_done = 0;
			cx.with_surface(SurfaceAt::Form(id), |calls, s| {
				s.fill(calls.es(), 0, 0, 1024, 768, 0);
			});
			cx.ui.windows.part_mut::<RankView>(id).phase = phase;
			match phase {
				0 => RankView::draw_wait(cx, id, elapsed),
				1 => RankView::draw_smash(cx, id, elapsed),
				_ => RankView::draw_result(cx, id, elapsed),
			}
			let pixels = digest(cx, SurfaceAt::Form(id));
			let v = cx.ui.windows.part::<RankView>(id);
			let score_text = sprintf(b"%g", &[Arg::Double(f64::from(score))]);
			out.push(format!(
				"{save} {} {phase} {elapsed} {pixels} bulb={} done={} sounded={}{}{}",
				String::from_utf8_lossy(&score_text),
				v.bulb_sounded,
				v.phase_done,
				v.smash_sounded,
				v.result_sounded,
				v.victory_sounded
			));
		}
	}
	// The whole paint past the last phase: its background, title, exit box
	// and close box, plain and lit.
	cx.ui.windows.part_mut::<RankView>(id).phase = 3;
	let mut painted = format!("{save} paint");
	for hovered in [-1, RankView::close_box] {
		cx.ui.windows.part_mut::<RankView>(id).hovered = hovered;
		cx.with_surface(SurfaceAt::Form(id), |calls, s| {
			s.fill(calls.es(), 0, 0, 1024, 768, 0);
		});
		RankView::paint(cx, id);
		painted += &format!(" {}", digest(cx, SurfaceAt::Form(id)));
	}
	out.push(painted);
	RankView::r#move(cx, id, 0x3c0, 0x2d0);
	let over = cx.ui.windows.part::<RankView>(id).hovered;
	RankView::r#move(cx, id, 10, 10);
	let off = cx.ui.windows.part::<RankView>(id).hovered;
	RankView::click(cx, id, 0x3c0, 0x2d0);
	let done = cx.ui.windows.part::<RankView>(id).phase_done;
	let ret = RankView::on_key(cx, id, 0, 0xd);
	let esc = RankView::on_key(cx, id, 0, 0x1b);
	let closed = cx.ui.windows.part::<RankView>(id).closed;
	out.push(format!(
		"{save} input {over} {off} {done} {ret} {esc} closed={closed}"
	));
	RankView::destruct(cx, id);
	cx.ui.windows.free(cx.es, id);
}

/// The replay part of a save.
fn replay(cx: &mut UiCx<'_>, save: &str, out: &mut Vec<String>) {
	let id = cx.ui.replay_screen.id;
	MapView::lay_out(cx, id, 0x1aa, 0xca, 0);
	Replay::first_turn_caught_up(cx.gs, 0);
	let surfaces = |cx: &UiCx<'_>| {
		let v = MapView::of(cx.ui, id);
		(
			SurfaceAt::Engine(v.territory.0),
			SurfaceAt::Engine(v.drawn.0),
		)
	};
	let verbose = std::env::var_os("CIV3R_SCREEN_SAVE_TESTS_TURNS").is_some();
	let mut seq = FNV_BASIS;
	let mut turns = 0;
	loop {
		let n = Replay::cursor_turn_number(cx.gs);
		replay_draw_turn(cx, id);
		let (territory, drawn) = surfaces(cx);
		let (t, d) = (pixels_digest(cx, territory), pixels_digest(cx, drawn));
		if verbose {
			eprintln!("{save} turn {n} {} {}", hex(t), hex(d));
		}
		seq = fnv1a64(&t.to_le_bytes(), seq);
		seq = fnv1a64(&d.to_le_bytes(), seq);
		turns += 1;
		if n >= Replay::last_turn_number(cx.gs) {
			break;
		}
		if Replay::next_turn(cx.gs).is_none() {
			break;
		}
	}
	let tiles: Vec<i32> = cx
		.gs
		.replay_city_tiles
		.iter()
		.flat_map(|t| [t.x, t.y])
		.collect();
	let (territory, drawn) = surfaces(cx);
	let last = format!("{}/{}", digest(cx, territory), digest(cx, drawn));
	out.push(format!(
		"{save} drawn turns={turns} seq={} last={last} tiles={}:{}",
		hex(seq),
		tiles.len() / 2,
		hex(words_digest(&tiles))
	));
	for _ in 0..3 {
		let n = Replay::cursor_turn_number(cx.gs);
		replay_undraw_turn(cx, id, 1);
		let (territory, drawn) = surfaces(cx);
		let both = format!("{}/{}", digest(cx, territory), digest(cx, drawn));
		out.push(format!("{save} undrawn {n} {both}"));
		if Replay::previous_turn(cx.gs).is_none() {
			break;
		}
	}
	replay_listed(cx, save, out);
}

/// The replay screen set up, then each turn's date and each of its
/// entries' rows listed from the first turn on: a digest of the texts
/// (the text buffer after each), and the rows and the screen's place.
fn replay_listed(cx: &mut UiCx<'_>, save: &str, out: &mut Vec<String>) {
	let id = cx.ui.replay_screen.id;
	ReplayScreen::set_up(cx, id);
	let verbose = std::env::var_os("CIV3R_SCREEN_SAVE_TESTS_TURNS").is_some();
	let mut texts = FNV_BASIS;
	let mut text = |cx: &UiCx<'_>| {
		let t = cx.es.temp_str.view();
		if verbose {
			eprintln!("{save} text {}", String::from_utf8_lossy(t));
		}
		texts = fnv1a64(t, texts);
	};
	let mut entries = 0;
	loop {
		ReplayScreen::add_date(cx, id);
		text(cx);
		let (head, turn) = {
			let node = cx
				.gs
				.replay
				.cursor
				.expect("the replay's cursor is on a turn");
			let t = cx.gs.replay_turn_nodes[node].value.expect("a turn");
			let t = &cx.gs.replay_turns[t];
			(t.entries.expect("a turn has its entries' list"), t.turn)
		};
		let mut node = cx.gs.replay_entry_nodes[head].next;
		while node != Some(head) {
			let at = node.expect("a list's nodes link round to its head");
			let entry = cx.gs.replay_entry_nodes[at].value.expect("an entry");
			ReplayScreen::list_entry(cx, id, entry, turn, 0);
			text(cx);
			entries += 1;
			node = cx.gs.replay_entry_nodes[at].next;
		}
		if Replay::next_turn(cx.gs).is_none() {
			break;
		}
		screen_turn_to_cursor(cx, id);
	}
	let texts = hex(texts);
	let s = cx.ui.windows.part::<ReplayScreen>(id);
	out.push(format!(
		"{save} listed entries={entries} rows={} texts={texts} at {},{}",
		s.rows, s.left, s.top
	));
	// Back on the last turn, where the screen's steps stop, then painted
	// as listed, with play under the mouse and playing, and with the
	// culture's histograph chosen.
	Replay::previous_turn(cx.gs);
	screen_turn_to_cursor(cx, id);
	let picker = cx.ui.windows.part::<ReplayScreen>(id).picker.picker;
	let mut painted = format!("{save} paint");
	for (hovered, playing, chosen) in [
		(ReplayScreen::none, 0, None),
		(ReplayScreen::play, 1, None),
		(ReplayScreen::none, 0, Some(3)),
	] {
		let s = cx.ui.windows.part_mut::<ReplayScreen>(id);
		s.hovered = hovered;
		s.playing = playing;
		if let Some(chosen) = chosen {
			cx.ui.windows.pickers[picker].picker.chosen = chosen;
		}
		cx.with_surface(SurfaceAt::Form(id), |calls, s| {
			s.fill(calls.es(), 0, 0, 1024, 768, 0);
		});
		ReplayScreen::paint(cx, id);
		painted += &format!(" {}", digest(cx, SurfaceAt::Form(id)));
	}
	out.push(painted);
}

/// The screen's turn put on the replay's cursor, as its steps keep it.
fn screen_turn_to_cursor(cx: &mut UiCx<'_>, id: WindowId) {
	let node = cx
		.gs
		.replay
		.cursor
		.expect("the replay's cursor is on a turn");
	let turn = cx.gs.replay_turn_nodes[node].value;
	cx.ui.windows.part_mut::<ReplayScreen>(id).turn = turn;
}

/// The player setup screen `id`.
fn setup_of<'a>(cx: &'a mut UiCx<'_>, id: WindowId) -> &'a mut PlayerSetup {
	cx.ui.windows.part_mut::<PlayerSetup>(id)
}

/// The setup part of a save.
fn setup(cx: &mut UiCx<'_>, save: &str, out: &mut Vec<String>) {
	let id = cx.ui.windows.make::<PlayerSetup>(cx.es).id;
	PlayerSetup::construct(cx, id);
	setup_of(cx, id).civs = Some(vec![-1; 32]);
	let (title, heading, text) = (
		font_get(cx, 0x18, 0),
		font_get(cx, 0x10, 0),
		font_get(cx, 0xe, 0),
	);
	let v = setup_of(cx, id);
	v.title_font = title;
	v.heading_font = heading;
	v.text_font = text;
	let mut rect = UiRect {
		left: 0,
		top: 0,
		right: 1024,
		bottom: 768,
	};
	Form::set_rect(cx, id, Some(&mut rect), None, 0, None, None, None);
	let map = SurfaceAt::Engine(setup_of(cx, id).hit_map.0);
	cx.with_surface(map, |calls, m| {
		m.init(calls, 1024, 768, 8, 1, 0, 0);
		m.fill(calls.es(), 0, 0, 1024, 768, 0xff);
	});
	let settings = cx.gs.new_game.clone();
	let count = cx.gs.scenario.civilization_count;
	let mut civilization = settings.final_civs[0];
	if civilization <= 0
		|| civilization > count
		|| !cx.gs.scenario.game_setup.is_playable(civilization)
	{
		civilization = count;
	}
	let v = setup_of(cx, id);
	v.difficulty = settings.difficulty;
	v.civilization = civilization;
	v.aggression = settings.aggression;
	v.rules = settings.rules & !0x20000;
	v.turn_limit = settings.turn_limit;
	v.victory = [
		settings.victory_point_limit,
		settings.cities_to_eliminate,
		settings.one_city_culture,
		settings.all_cities_culture,
		settings.domination_terrain,
		settings.domination_population,
		settings.points_wonders,
		settings.points_kills,
		settings.points_advances,
		settings.points_cities,
		settings.points_locations,
		settings.points_princess,
		settings.gold_for_capture,
	];
	v.open_picker = -1;
	PlayerSetup::list_civs(cx, id, 1);
	if cx.gs.scenario.leader_count > 0 && cx.gs.scenario.first_human_player > -1 {
		PlayerSetup::make_civ_list(cx, id);
		PlayerSetup::count_civs(cx, id);
	}
	PlayerSetup::read_rules(cx, id);
	let civs = |cx: &mut UiCx<'_>| hex(words_digest(setup_of(cx, id).civs.as_ref().unwrap()));
	let v = setup_of(cx, id);
	let (civilization, rules, victory, fixed) =
		(v.civilization, v.rules, v.victory, v.fixed_players);
	let free: String = v
		.free_civs
		.as_ref()
		.map(|list| list.iter().map(|f| f.to_string()).collect())
		.unwrap_or_default();
	let all = civs(cx);
	out.push(format!(
		"{save} lists civ={civilization} rules={rules} victory={} civs={all} fixed={fixed} free{free}",
		hex(words_digest(&victory))
	));
	PlayerSetup::paint(cx, id);
	let (form, hits) = (digest(cx, SurfaceAt::Form(id)), digest(cx, map));
	out.push(format!("{save} paint={form} map={hits}"));
	// Each of its draws on its surface cleared.
	let mut line = format!("{save} draws");
	for k in 0..5 {
		cx.with_surface(SurfaceAt::Form(id), |calls, s| {
			s.fill(calls.es(), 0, 0, 1024, 768, 0);
		});
		match k {
			0 => PlayerSetup::draw_civilizations(cx, id),
			1 => PlayerSetup::draw_all_random(cx, id),
			2 => PlayerSetup::draw_difficulty(cx, id),
			3 => PlayerSetup::draw_rules(cx, id),
			_ => PlayerSetup::draw_aggression(cx, id),
		}
		line += &format!(" {}", digest(cx, SurfaceAt::Form(id)));
	}
	out.push(line);
	// The first place of each spot of the hit map.
	let mut spots = vec![None; 256];
	for y in 0..768 {
		for x in 0..1024 {
			let v = (get_pixel(cx, map, x, y) & 0xff) as usize;
			if spots[v].is_none() {
				spots[v] = Some((x as i32, y as i32));
			}
		}
	}
	for (v, spot) in spots.iter().enumerate().take(0xff) {
		let Some((x, y)) = *spot else {
			continue;
		};
		if v as i32 == count + 1 {
			continue;
		}
		PlayerSetup::r#move(cx, id, x, y);
		let hovered = setup_of(cx, id).hovered;
		PlayerSetup::left_up(cx, id, x, y);
		let all = civs(cx);
		let p = setup_of(cx, id);
		out.push(format!(
			"{save} spot {v} at {x},{y} hover={hovered} civ={} diff={} rules={} aggr={} hovered={} civs={all}",
			p.civilization, p.difficulty, p.rules, p.aggression, p.hovered
		));
	}
	PlayerSetup::paint(cx, id);
	let (form, hits) = (digest(cx, SurfaceAt::Form(id)), digest(cx, map));
	out.push(format!("{save} repaint={form} map={hits}"));
	PlayerSetup::place_players(cx, id);
	let all = civs(cx);
	let mut line = format!(
		"{save} placed civ={} civs={all} leaders",
		setup_of(cx, id).civilization
	);
	for k in 0..cx.gs.scenario.leader_count {
		line += &format!(
			" {}",
			cx.gs.scenario.leaders.as_ref().unwrap()[k as usize].civ
		);
	}
	out.push(line);
	PlayerSetup::destruct(cx, id);
	cx.ui.windows.free(cx.es, id);
}

/// A part of a save run in this process: its lines of results.
fn run(install: &Path, part: &str, save: &str) -> Vec<String> {
	let mut loaded = load(
		install,
		save,
		|cx| {
			let palace = cx.ui.palace_view.id;
			PalaceView::construct(cx, palace);
			PalaceView::init(cx, palace);
			let replay = cx.ui.replay_screen.id;
			ReplayScreen::construct(cx, replay);
			let status = cx.ui.victory_status.id;
			VictoryStatus::construct(cx, status);
		},
		interface_start_up,
	);
	let mut cx = loaded.cx();
	// The scenario's palettes, the first of the scenario's art that the
	// game's load loads (GameInterface::load_scenario_art) and the headless
	// interface does not, of which the players' colours are read.
	unit_art_load_palettes(&mut cx);
	cx.gs.game.random.state = 1;
	cx.es.rand.srand(1);
	let mut out = Vec::new();
	match part {
		"palace" => palace(&mut cx, save, &mut out),
		"rank" => rank(&mut cx, save, &mut out),
		"replay" => replay(&mut cx, save, &mut out),
		"setup" => setup(&mut cx, save, &mut out),
		_ => unreachable!("no part {part}"),
	}
	out.into_iter()
		.map(|line| format!("{part} {line}"))
		.collect()
}

/// A part's and save's lines as the expected file keeps them: their count
/// and the FNV-1a 64 digest of their text, each line ended by a newline.
fn summary(part: &str, save: &str, lines: &[String]) -> String {
	let mut text = Vec::new();
	for line in lines {
		text.extend_from_slice(line.as_bytes());
		text.push(b'\n');
	}
	format!(
		"{part} {save} {} {}",
		lines.len(),
		hex(fnv1a64(&text, FNV_BASIS))
	)
}

#[test]
fn screens_as_the_cpp() {
	let Some(install) = std::env::var_os("CIV3_DIR") else {
		return;
	};
	if let Ok(case) = std::env::var(child_case) {
		let (part, save) = case.split_once(':').unwrap();
		let lines = run(Path::new(&install), part, save);
		// The lines themselves, for a comparison by hand where the digest
		// differs, then the summary.
		for line in &lines {
			eprintln!("line: {line}");
		}
		report(&summary(part, save, &lines));
		return;
	}
	let cases: Vec<String> = parts
		.iter()
		.flat_map(|(part, saves)| saves.iter().map(move |save| format!("{part}:{save}")))
		.collect();
	let names: Vec<&str> = cases.iter().map(String::as_str).collect();
	let lines = children(
		"screens::save_tests::screens_as_the_cpp",
		child_case,
		&names,
	);
	let actual = lines.join("\n");
	let expected: Vec<&str> = include_str!("save_tests/expected.txt")
		.lines()
		.filter(|l| !l.starts_with('#') && !l.is_empty())
		.collect();
	assert_eq!(actual, expected.join("\n"));
}
