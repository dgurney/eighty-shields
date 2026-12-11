//! Checks advisor screen state and rendering on committed saves. State and
//! query results have labeled text expectations under `save_tests/`:
//!
//! - the tech tree's rows for the screen's player, each era's counted and
//! charted (TechTree::count_rows, sync_rows);
//! - the goals queued of the last two techs of the player's era that it
//! does not know (tech_row_queue), and the first taken out
//! (ring_remove_at);
//! - the tech under every fifth pixel of each era's chart, by its boxes'
//! art (TechTree::hit), with consecutive equal hits compacted into runs;
//! - the trade advisor's route counts, spare goods for each of the first
//! eight players' pairs (net_resource_amount), and advice answers, text and
//! final random state for three seeds;
//! - the advisors' tabs' and moods' names, and seven script lines'
//! conditions read (AdvisorsForm::evaluate).
//!
//! Rendering keeps FNV-1a 64 pixel digests: the main interface's map view
//! laid out at 160 by 120 and drawn anew (MapView::update), the minimap drawn
//! on a surface of 97 by 61 (minimap_draw), and the advisors' form's paint of
//! each tab with three moods (AdvisorsForm::paint).
//!
//! The cases skip without CIV3_DIR.

use std::fmt::Write as _;
use std::path::{Path, PathBuf};

use civ3_engine::flc::Sprite;
use civ3_engine::pcx::{Surface, SurfaceRef, with_surface_pixels};
use civ3_game::interface::Interface;
use civ3_game::player::Player;

use crate::advisor_trade::TradeAdvisor;
use crate::advisor_tree::{PlayerRing, TechTree};
use crate::advisors::advisor_tree::{ring_remove_at, tech_row_queue};
use crate::advisors::advisors_map_view::minimap_draw;
use crate::advisors_form::AdvisorsForm;
use crate::engine::form::SurfaceAt;
use crate::main_screen::MainScreen;
use crate::map_view::MapView;
use crate::state::{InterfaceState, UiCx};

struct Fnv(u64);

impl Fnv {
	fn new() -> Self {
		Self(0xcbf2_9ce4_8422_2325)
	}
	fn byte(&mut self, b: u8) {
		self.0 ^= u64::from(b);
		self.0 = self.0.wrapping_mul(0x0000_0100_0000_01b3);
	}
	fn mix(&mut self, v: i32) {
		for b in v.to_le_bytes() {
			self.byte(b);
		}
	}
}

/// FNV-1a 64 of a surface's pixels, each its two bytes, row by row.
fn surface_digest(cx: &mut UiCx<'_>, surface: SurfaceRef) -> u64 {
	let Some(jgl) = cx.es.surfaces[surface].jgl_surface else {
		return 0;
	};
	let s = &cx.es.jgl_state.surfaces[jgl];
	let (w, h, pitch) = (s.width() as usize, s.height() as usize, s.pitch() as usize);
	with_surface_pixels(&mut cx.es.jgl_state, jgl, |pixels| {
		let mut f = Fnv::new();
		for y in 0..h {
			for x in 0..w {
				let at = 2 * (y * pitch + x);
				f.byte(pixels[at]);
				f.byte(pixels[at + 1]);
			}
		}
		f.0
	})
	.expect("the surface has its pixels")
}

/// Expected pixel digests for a save's map-view surfaces, minimap, and advisor
/// form paint.
struct Expected {
	view: [u64; 3],
	minimap: u64,
	paint: u64,
}

#[derive(Default)]
struct Readable {
	rows: String,
	queue: String,
	hits: String,
	trade: String,
	evaluate: String,
}

/// Quotes text as ASCII without losing the exact bytes of non-UTF-8 names.
fn quoted(text: &[u8]) -> String {
	let mut out = String::from("\"");
	for &b in civ3_base::text::cstr::view(text) {
		match b {
			b'\\' => out.push_str("\\\\"),
			b'\"' => out.push_str("\\\""),
			b'\n' => out.push_str("\\n"),
			b'\r' => out.push_str("\\r"),
			b'\t' => out.push_str("\\t"),
			0x20..=0x7e => out.push(char::from(b)),
			_ => write!(out, "\\x{b:02x}").unwrap(),
		}
	}
	out.push('\"');
	out
}

fn ring_text(ring: &civ3_game::player::Ring) -> String {
	let items = (0..ring.count)
		.map(|k| ring.items[((ring.start + k) % 256) as usize].to_string())
		.collect::<Vec<_>>()
		.join(", ");
	format!("start={} count={} items=[{items}]", ring.start, ring.count)
}

fn assert_readable(behavior: &str, actual: &str, expected: &str) {
	for (line, (actual, expected)) in actual.lines().zip(expected.lines()).enumerate() {
		assert_eq!(actual, expected, "{behavior}, line {}", line + 1);
	}
	assert_eq!(
		actual.lines().count(),
		expected.lines().count(),
		"{behavior}: line count"
	);
}

fn probe(cx: &mut UiCx<'_>, file: &str, e: &Expected, out: &mut Readable) {
	let me = cx.ui.screen_player();
	let tree = cx.ui.tech_tree.id;
	// The tree's art, as the scenario's load builds it (its load_art).
	let sprites: Vec<_> = {
		let t = cx.ui.windows.part::<TechTree>(tree);
		t.nav_sprites.iter().chain(&t.boxes).map(|s| s.0).collect()
	};
	for sprite in sprites {
		cx.es.sprites[sprite] = Sprite::new();
	}
	{
		let t = cx.ui.windows.part_mut::<TechTree>(tree);
		t.shown_player = !0;
		t.player = !0;
	}
	TechTree::build(cx, tree);
	{
		let t = cx.ui.windows.part_mut::<TechTree>(tree);
		t.player = me as u32;
		t.thief = -1;
		t.ring = Some(PlayerRing(me));
	}
	let techs = cx.gs.scenario.tech_count;
	writeln!(out.rows, "[{file}]").unwrap();
	for era in 0..4 {
		cx.ui.windows.part_mut::<TechTree>(tree).era = era;
		TechTree::count_rows(cx, tree);
		TechTree::sync_rows(cx, tree);
		let t = cx.ui.windows.part::<TechTree>(tree);
		let rows = t.rows.as_deref().unwrap();
		writeln!(
			out.rows,
			"era={era} rows={} queued={}",
			rows.len(),
			t.queued
		)
		.unwrap();
		for (index, r) in rows.iter().enumerate() {
			writeln!(
				out.rows,
				"row={index} tech={} off_chart={} hovered={} goal={} units={} order={} player={}",
				r.tech, r.off_chart, r.hovered, r.goal, r.units, r.order, r.player
			)
			.unwrap();
		}
	}

	// Goals queued: of the player's era, the last two techs on the chart it
	// does not know.
	let kept = cx.gs.players[me as usize].research_goals.clone();
	cx.ui.windows.part_mut::<TechTree>(tree).era = cx.gs.players[me as usize].era as u32;
	TechTree::sync_rows(cx, tree);
	let mut queued = 0;
	let mut selected = Vec::new();
	let mut t = techs - 1;
	while t >= 0 && queued < 2 {
		let off = cx
			.ui
			.windows
			.part::<TechTree>(tree)
			.rows
			.as_deref()
			.unwrap()[t as usize]
			.off_chart;
		if off != 0 || Player::has_tech(cx.gs, me, t) {
			t -= 1;
			continue;
		}
		selected.push(t);
		let mut rows = cx
			.ui
			.windows
			.part_mut::<TechTree>(tree)
			.rows
			.take()
			.unwrap();
		let mut count = cx.ui.windows.part::<TechTree>(tree).queued;
		tech_row_queue(cx.gs, &mut rows, t as usize, &mut count, PlayerRing(me));
		let tt = cx.ui.windows.part_mut::<TechTree>(tree);
		tt.rows = Some(rows);
		tt.queued = count;
		queued += 1;
		t -= 1;
	}
	writeln!(out.queue, "[{file}] selected={selected:?}").unwrap();
	let r = &cx.gs.players[me as usize].research_goals;
	writeln!(
		out.queue,
		"after_queue changed={} {}",
		r.changed,
		ring_text(r)
	)
	.unwrap();
	let t = cx.ui.windows.part::<TechTree>(tree);
	writeln!(out.queue, "queued={}", t.queued).unwrap();
	for (index, row) in t.rows.as_deref().unwrap().iter().enumerate() {
		writeln!(
			out.queue,
			"row={index} goal={} order={}",
			row.goal, row.order
		)
		.unwrap();
	}
	let r = &mut cx.gs.players[me as usize].research_goals;
	if r.count > 1 {
		ring_remove_at(r, 0);
	}
	writeln!(
		out.queue,
		"after_remove {}",
		ring_text(&cx.gs.players[me as usize].research_goals)
	)
	.unwrap();
	cx.gs.players[me as usize].research_goals = kept;

	writeln!(out.hits, "[{file}]").unwrap();
	for era in 0..4 {
		cx.ui.windows.part_mut::<TechTree>(tree).era = era;
		TechTree::sync_rows(cx, tree);
		let mut era_hits = String::new();
		let mut sampled = 0;
		let mut hit_count = 0;
		for y in (0..768).step_by(5) {
			let row = (0..1024)
				.step_by(5)
				.map(|x| TechTree::hit(cx, tree, x, y))
				.collect::<Vec<_>>();
			sampled += row.len();
			hit_count += row.iter().filter(|&&tech| tech != -1).count();
			let mut start = 0;
			while start < row.len() {
				let tech = row[start];
				let mut end = start + 1;
				while end < row.len() && row[end] == tech {
					end += 1;
				}
				if tech != -1 {
					let x = start * 5;
					if end == start + 1 {
						writeln!(era_hits, "y={y} x={x} tech={tech}").unwrap();
					} else {
						writeln!(
							era_hits,
							"y={y} x={x}..={} step=5 tech={tech}",
							(end - 1) * 5
						)
						.unwrap();
					}
				}
				start = end;
			}
		}
		writeln!(
			out.hits,
			"era={era} sampled={sampled} hits={hit_count} misses={}",
			sampled - hit_count
		)
		.unwrap();
		out.hits.push_str(&era_hits);
	}

	// The main interface's map view, laid out and drawn anew.
	let gui = cx.ui.main_gui();
	MapView::construct(cx, gui);
	MapView::lay_out(cx, gui, 160, 120, 0);
	MapView::update(cx, gui);
	let v = MapView::of(cx.ui, gui);
	let surfaces = [v.terrain.0, v.shaded.0, v.territory.0];
	let view = surfaces.map(|s| surface_digest(cx, s));
	assert_eq!(view, e.view, "{file}: view {view:#018x?}");

	// The minimap on a surface whose rows are wider than the map drawn.
	let minimap = cx.es.surfaces.insert(Surface::default());
	cx.engine(|calls, _| {
		let mut s = Surface::new(calls);
		s.init(calls, 97, 61, 16, 1, 0);
		civ3_engine::pcx::SurfaceOwner::es(calls).surfaces[minimap] = s;
	});
	minimap_draw(cx, SurfaceAt::Engine(minimap), 97, 61);
	let got = surface_digest(cx, minimap);
	assert_eq!(got, e.minimap, "{file}: minimap {got:#018x}");
	cx.with_surface(SurfaceAt::Engine(minimap), |calls, s| s.destruct(calls));

	let _trade = cx.ui.trade_advisor.id;
	let routed = TradeAdvisor::count_routed(cx);
	let no_route = TradeAdvisor::count_no_route(cx);
	let goods = cx.gs.scenario.resource_count;
	writeln!(
		out.trade,
		"[{file}] routed={routed} no_route={no_route} players=8 goods={goods}"
	)
	.unwrap();
	for from in 0..8 {
		for to in 0..8 {
			let mut amounts = Vec::new();
			for good in 0..goods {
				let amount = TradeAdvisor::net_resource_amount(cx, good, from, to);
				if amount != 0 {
					amounts.push(format!("{good}:{amount}"));
				}
			}
			let amounts = if amounts.is_empty() {
				"-".to_string()
			} else {
				amounts.join(",")
			};
			writeln!(out.trade, "from={from} to={to} spare=[{amounts}]").unwrap();
		}
	}
	for seed in [1u32, 77, 12345] {
		cx.es.rand.srand(seed);
		cx.es.entered_text[0].data_mut()[0] = 0;
		cx.es.entered_text[1].data_mut()[0] = 0;
		let answer = TradeAdvisor::more_advice(cx);
		writeln!(
			out.trade,
			"seed={seed} more_advice={answer} text0={} text1={}",
			quoted(cx.es.entered_text[0].data()),
			quoted(cx.es.entered_text[1].data())
		)
		.unwrap();
		let answer = TradeAdvisor::route_advice(cx);
		writeln!(
			out.trade,
			"seed={seed} route_advice={answer} text0={} text1={}",
			quoted(cx.es.entered_text[0].data()),
			quoted(cx.es.entered_text[1].data())
		)
		.unwrap();
		let answer = TradeAdvisor::embargo_advice(cx);
		writeln!(
			out.trade,
			"seed={seed} embargo_advice={answer} text0={} text1={}",
			quoted(cx.es.entered_text[0].data()),
			quoted(cx.es.entered_text[1].data())
		)
		.unwrap();
		let answer = TradeAdvisor::has_nothing(cx);
		writeln!(
			out.trade,
			"seed={seed} has_nothing={answer} rand={}",
			cx.es.rand.state()
		)
		.unwrap();
	}

	let advisors = cx.ui.advisors.id;
	AdvisorsForm::load_texts(cx, advisors);
	let (tabs, moods) = {
		let form = cx.ui.windows.part::<AdvisorsForm>(advisors);
		(form.tab_names, form.mood_names)
	};
	writeln!(out.evaluate, "[{file}]").unwrap();
	for (index, name) in tabs.iter().enumerate() {
		writeln!(out.evaluate, "tab={index} name={}", quoted(name.data())).unwrap();
	}
	for (index, name) in moods.iter().enumerate() {
		writeln!(out.evaluate, "mood={index} name={}", quoted(name.data())).unwrap();
	}
	let join = |parts: &[&[u8]]| parts.concat();
	let (t0, t3, t5) = (tabs[0].view(), tabs[3].view(), tabs[5].view());
	let (m1, m3) = (moods[1].view(), moods[3].view());
	let mut first = join(&[t0, b" ", m1]);
	first.make_ascii_uppercase();
	let lines: [Vec<u8>; 7] = [
		first,
		join(&[b"  ", t3]),
		join(&[m3, b"   ", t5]),
		b"nothing here".to_vec(),
		join(&[t5, t3]),
		Vec::new(),
		join(&[t3, b" ", t0, b" ", m1]),
	];
	for (index, line) in lines.iter().enumerate() {
		let (advisor, mood) = AdvisorsForm::evaluate(cx, advisors, line);
		writeln!(
			out.evaluate,
			"line={index} script={} advisor={advisor} mood={mood}",
			quoted(line)
		)
		.unwrap();
	}

	// The advisors' form's paint of each tab, with three moods, its screens
	// not shown; the science advisor's background of era 2. Its art read as
	// the scenario's load reads it, on its surface of the screen's size.
	AdvisorsForm::construct(cx, advisors);
	cx.with_surface(SurfaceAt::Form(advisors), |calls, s| {
		assert_eq!(s.init(calls, 0x400, 0x300, 16, 1, 0), 0);
	});
	AdvisorsForm::load(cx, advisors);
	cx.ui.windows.part_mut::<TechTree>(tree).era = 2;
	let form = cx.ui.windows.part::<crate::engine::form::Form>(advisors);
	let jgl = form.surface.jgl_surface.expect("the form's surface");
	let mut f = Fnv::new();
	f.mix(cx.es.jgl_state.surfaces[jgl].width() as i32);
	f.mix(cx.es.jgl_state.surfaces[jgl].height() as i32);
	for current in 0..6 {
		for mood in [0, 2, 3] {
			let form = cx.ui.windows.part_mut::<AdvisorsForm>(advisors);
			form.current = current;
			form.mood = mood;
			cx.with_surface(SurfaceAt::Form(advisors), |calls, s| {
				s.fill(
					civ3_engine::pcx::SurfaceOwner::es(calls),
					0,
					0,
					0x400,
					0x300,
					0,
				)
			});
			AdvisorsForm::paint(cx, advisors);
			let d = form_digest(cx, advisors);
			f.mix(d as i32);
			f.mix((d >> 32) as i32);
		}
	}
	assert_eq!(f.0, e.paint, "{file}: paint {:#018x}", f.0);
}

/// FNV-1a 64 of a form's surface's pixels.
fn form_digest(cx: &mut UiCx<'_>, form: civ3_engine::regions::WindowId) -> u64 {
	let jgl = cx
		.ui
		.windows
		.part::<crate::engine::form::Form>(form)
		.surface
		.jgl_surface
		.expect("the form's surface");
	let s = &cx.es.jgl_state.surfaces[jgl];
	let (w, h, pitch) = (s.width() as usize, s.height() as usize, s.pitch() as usize);
	with_surface_pixels(&mut cx.es.jgl_state, jgl, |pixels| {
		let mut f = Fnv::new();
		for y in 0..h {
			for x in 0..w {
				let at = 2 * (y * pitch + x);
				f.byte(pixels[at]);
				f.byte(pixels[at + 1]);
			}
		}
		f.0
	})
	.expect("the surface has its pixels")
}

#[test]
fn advisors_compute_and_draw_saves() {
	let Some(install) = std::env::var_os("CIV3_DIR") else {
		return;
	};
	let install = std::fs::canonicalize(install).unwrap();
	let saves = Path::new(env!("CARGO_MANIFEST_DIR")).join("../../saves");
	let mut actual = Readable::default();
	for (file, expected) in [
		(
			"benchmark_civ3complete.SAV",
			Expected {
				view: [
					0x0fbd_ef14_8ed2_3118,
					0xdbd7_7f49_bf80_8750,
					0x3eba_16af_6998_b44c,
				],
				minimap: 0x5ada_f84d_add9_c605,
				paint: 0xbdbe_ca2f_6e3e_fc26,
			},
		),
		(
			"huns_fall_of_rome_battles.SAV",
			Expected {
				view: [
					0x86bd_3c40_d70b_29c3,
					0xf4d3_a144_f6b4_c740,
					0x8b60_ab3b_9556_7591,
				],
				minimap: 0x355c_1bc6_29b0_1c92,
				paint: 0x24bb_aa8c_d623_8ba4,
			},
		),
		(
			"iroquois_democracy_research.SAV",
			Expected {
				view: [
					0xc54b_71a0_ec1c_fa76,
					0xb8d7_6486_edd4_799b,
					0x0626_7873_1c44_1772,
				],
				minimap: 0xc9a2_77a0_cceb_91e8,
				paint: 0x9c58_a941_a6ad_cdcf,
			},
		),
		(
			"celts_space_race.SAV",
			Expected {
				view: [
					0xe2f6_8c9a_2580_6425,
					0x93d1_36cf_bb0d_2355,
					0x730f_b238_bc29_88cb,
				],
				minimap: 0x9bab_3838_4598_659f,
				paint: 0x62a7_3734_be4f_c9d4,
			},
		),
	] {
		let scratch = civ3_game::testing::load::Scratch::new(&format!("advisors-{file}"));
		let conquests = scratch.path().join("Conquests");
		let folder = conquests.join("Saves").join("RuleTest");
		std::fs::create_dir_all(&folder).unwrap();
		std::fs::write(
			conquests.join("conquests.ini"),
			b"[Conquests]\r\nNoSound=1\r\nNoForceFeedback=1\r\nNoAIPatrol=1\r\n",
		)
		.unwrap();
		std::fs::copy(saves.join(file), folder.join("test.SAV")).unwrap();
		let _files = crate::testing::files(
			install.clone(),
			civ3_io::vfs::GAME_FOLDER,
			Some(PathBuf::from(scratch.path())),
		);
		let mut session = civ3_game::testing::load::Session::start();
		assert_eq!(
			session.load(b"Saves\\RuleTest\\test.SAV"),
			civ3_game::save::load::LOADED,
			"{file}"
		);
		let me = session.ui.screen_player();
		let (mut gs, mut es) = (session.gs, session.es);
		let mut ui = Box::new(InterfaceState::new(&mut es));
		let cx = &mut UiCx::new(&mut gs, &mut es, &mut ui);
		civ3_engine::startup::engine_load_jgl(cx.es, Some(b"jgl.dll"))
			.expect("the graphics object");
		cx.es.color_key = 0x8000_7c1f;
		// The players' colours' palettes, as the scenario's art reads them.
		assert_eq!(crate::art::scenario_art::unit_art_load_palettes(cx), 0);
		cx.ui
			.windows
			.part_mut::<MainScreen>(cx.ui.main_screen.id)
			.screen_player = me;
		assert_eq!(me, 1, "{file}: expected screen player 1");
		probe(cx, file, &expected, &mut actual);
	}
	let expectations = [
		(
			"tech rows",
			"tech_rows.txt",
			actual.rows.as_str(),
			include_str!("save_tests/tech_rows.txt"),
		),
		(
			"research queues",
			"research_queues.txt",
			actual.queue.as_str(),
			include_str!("save_tests/research_queues.txt"),
		),
		(
			"hit tests",
			"hit_tests.txt",
			actual.hits.as_str(),
			include_str!("save_tests/hit_tests.txt"),
		),
		(
			"trade results and advice",
			"trade.txt",
			actual.trade.as_str(),
			include_str!("save_tests/trade.txt"),
		),
		(
			"condition evaluation",
			"conditions.txt",
			actual.evaluate.as_str(),
			include_str!("save_tests/conditions.txt"),
		),
	];
	// Opt-in regeneration keeps ordinary test runs read-only.
	if std::env::var_os("CIV3R_WRITE_ADVISOR_EXPECTED").is_some() {
		let directory = Path::new(env!("CARGO_MANIFEST_DIR")).join("src/advisors/save_tests");
		for (_, name, contents, _) in &expectations {
			std::fs::write(directory.join(name), contents).unwrap();
		}
		return;
	}
	for (behavior, _, actual, expected) in expectations {
		assert_readable(behavior, actual, expected);
	}
}
