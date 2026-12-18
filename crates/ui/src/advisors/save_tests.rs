//! Checks advisor screen state and rendering on committed saves. State and
//! query results have labeled text expectations under `save_tests/`:
//!
//! - the tech tree's rows for the screen's player, each era's counted and
//!   charted (TechChooser::count_rows, init_techs);
//! - the goals queued of the last two techs of the player's era that it
//!   does not know (tech_display_select), and the first taken out
//!   (tech_queue_remove_cell);
//! - the tech under every fifth pixel of each era's chart, by its boxes'
//!   art (TechChooser::hit), with consecutive equal hits compacted into runs;
//! - the trade advisor's route counts, spare goods for each of the first
//!   eight players' pairs (total_goods), and advice answers, text and
//!   final random state for three seeds;
//! - the advisors' tabs' and moods' names, and seven script lines'
//!   conditions read (AdvisorWindow::evaluate).
//!
//! Rendering keeps FNV-1a 64 pixel digests: the main interface's map view
//! laid out at 160 by 120 and drawn anew (MiniMap::map_update), the minimap drawn
//! on a surface of 97 by 61 (minimap_draw), and the advisors' form's paint of
//! each tab with three moods (AdvisorWindow::on_redraw).
//!
//! The cases skip without CIV3_DIR.

use std::fmt::Write as _;
use std::path::{Path, PathBuf};

use civ3_engine::flc::Sprite;
use civ3_engine::pcx::{Buffer, BufferRef, with_surface_pixels};
use civ3_game::interface::Interface;
use civ3_game::player::Leader;

use crate::advisor_trade::TradeAdvisor;
use crate::advisor_tree::{PlayerTechQueue, TechChooser};
use crate::advisors::advisor_tree::{tech_display_select, tech_queue_remove_cell};
use crate::advisors::advisors_map_view::minimap_draw;
use crate::advisors_form::AdvisorWindow;
use crate::engine::form::SurfaceAt;
use crate::main_screen::Console;
use crate::map_view::MiniMap;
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
fn surface_digest(cx: &mut UiCx<'_>, surface: BufferRef) -> u64 {
	let Some(jgl) = cx.es.surfaces[surface].jgl_buffer else {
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
	for &view in civ3_base::text::cstr::view(text) {
		match view {
			b'\\' => out.push_str("\\\\"),
			b'\"' => out.push_str("\\\""),
			b'\n' => out.push_str("\\n"),
			b'\r' => out.push_str("\\r"),
			b'\t' => out.push_str("\\t"),
			0x20..=0x7e => out.push(char::from(view)),
			_ => write!(out, "\\x{view:02x}").unwrap(),
		}
	}
	out.push('\"');
	out
}

fn ring_text(ring: &civ3_game::player::TechQueue) -> String {
	let items = (0..ring.count)
		.map(|k| ring.items[((ring.start + k) % 256) as usize].to_string())
		.collect::<Vec<_>>()
		.join(", ");
	format!("start={} count={} items=[{items}]", ring.start, ring.count)
}

fn probe(cx: &mut UiCx<'_>, file: &str, expected: &Expected, out: &mut Readable) {
	let me = cx.ui.screen_player();
	let tree = cx.ui.tech_chooser.id;
	// The tree's art, as the scenario's load builds it (its load_art).
	let sprites: Vec<_> = {
		let chooser = cx.ui.windows.part::<TechChooser>(tree);
		chooser
			.nav_sprites
			.iter()
			.chain(&chooser.boxes)
			.map(|s| s.0)
			.collect()
	};
	for sprite in sprites {
		cx.es.sprites[sprite] = Sprite::new();
	}
	{
		let chooser = cx.ui.windows.part_mut::<TechChooser>(tree);
		chooser.shown_player = !0;
		chooser.player = !0;
	}
	TechChooser::build(cx, tree);
	{
		let chooser = cx.ui.windows.part_mut::<TechChooser>(tree);
		chooser.player = me as u32;
		chooser.thief = -1;
		chooser.tech_queue = Some(PlayerTechQueue(me));
	}
	let techs = cx.gs.scenario.tech_count;
	writeln!(out.rows, "[{file}]").unwrap();
	for era in 0..4 {
		cx.ui.windows.part_mut::<TechChooser>(tree).era = era;
		TechChooser::count_rows(cx, tree);
		TechChooser::init_techs(cx, tree);
		let chooser = cx.ui.windows.part::<TechChooser>(tree);
		let rows = chooser.rows.as_deref().unwrap();
		writeln!(
			out.rows,
			"era={era} rows={} queued={}",
			rows.len(),
			chooser.queued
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
	cx.ui.windows.part_mut::<TechChooser>(tree).era = cx.gs.players[me as usize].era as u32;
	TechChooser::init_techs(cx, tree);
	let mut queued = 0;
	let mut selected = Vec::new();
	let mut t = techs - 1;
	while t >= 0 && queued < 2 {
		let off = cx
			.ui
			.windows
			.part::<TechChooser>(tree)
			.rows
			.as_deref()
			.unwrap()[t as usize]
			.off_chart;
		if off != 0 || Leader::has_tech(cx.gs, me, t) {
			t -= 1;
			continue;
		}
		selected.push(t);
		let mut rows = cx
			.ui
			.windows
			.part_mut::<TechChooser>(tree)
			.rows
			.take()
			.unwrap();
		let mut count = cx.ui.windows.part::<TechChooser>(tree).queued;
		tech_display_select(
			cx.gs,
			&mut rows,
			t as usize,
			&mut count,
			PlayerTechQueue(me),
		);
		let tt = cx.ui.windows.part_mut::<TechChooser>(tree);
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
	let chooser = cx.ui.windows.part::<TechChooser>(tree);
	writeln!(out.queue, "queued={}", chooser.queued).unwrap();
	for (index, row) in chooser.rows.as_deref().unwrap().iter().enumerate() {
		writeln!(
			out.queue,
			"row={index} goal={} order={}",
			row.goal, row.order
		)
		.unwrap();
	}
	let r = &mut cx.gs.players[me as usize].research_goals;
	if r.count > 1 {
		tech_queue_remove_cell(r, 0);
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
		cx.ui.windows.part_mut::<TechChooser>(tree).era = era;
		TechChooser::init_techs(cx, tree);
		let mut era_hits = String::new();
		let mut sampled = 0;
		let mut hit_count = 0;
		for y in (0..768).step_by(5) {
			let row = (0..1024)
				.step_by(5)
				.map(|x| TechChooser::hit(cx, tree, x, y))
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
	let gui = cx.ui.game_interface();
	MiniMap::construct(cx, gui);
	MiniMap::init(cx, gui, 160, 120, 0);
	MiniMap::map_update(cx, gui);
	let v = MiniMap::of(cx.ui, gui);
	let surfaces = [v.terrain.0, v.shaded.0, v.territory.0];
	let view = surfaces.map(|s| surface_digest(cx, s));
	assert_eq!(view, expected.view, "{file}: view {view:#018x?}");

	// The minimap on a surface whose rows are wider than the map drawn.
	let minimap = cx.es.surfaces.insert(Buffer::default());
	cx.engine(|calls, _| {
		let mut s = Buffer::new(calls);
		s.init(calls, 97, 61, 16, 1, 0);
		civ3_engine::pcx::BufferOwner::es(calls).surfaces[minimap] = s;
	});
	minimap_draw(cx, SurfaceAt::Engine(minimap), 97, 61);
	let got = surface_digest(cx, minimap);
	assert_eq!(got, expected.minimap, "{file}: minimap {got:#018x}");
	cx.with_surface(SurfaceAt::Engine(minimap), |calls, s| s.destruct(calls));

	let _trade = cx.ui.trade_advisor.id;
	let routed = TradeAdvisor::count_can_trade_with(cx);
	let no_route = TradeAdvisor::count_cannot_trade_with(cx);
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
				let amount = TradeAdvisor::total_goods(cx, good, from, to);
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
		let answer = TradeAdvisor::more_resource(cx);
		writeln!(
			out.trade,
			"seed={seed} more_advice={answer} text0={} text1={}",
			quoted(cx.es.entered_text[0].data()),
			quoted(cx.es.entered_text[1].data())
		)
		.unwrap();
		let answer = TradeAdvisor::establish_route(cx);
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
	AdvisorWindow::load_texts(cx, advisors);
	let (tabs, moods) = {
		let form = cx.ui.windows.part::<AdvisorWindow>(advisors);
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
		let (advisor, mood) = AdvisorWindow::evaluate(cx, advisors, line);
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
	AdvisorWindow::construct(cx, advisors);
	cx.with_surface(SurfaceAt::Form(advisors), |calls, s| {
		assert_eq!(s.init(calls, 0x400, 0x300, 16, 1, 0), 0);
	});
	AdvisorWindow::load(cx, advisors);
	cx.ui.windows.part_mut::<TechChooser>(tree).era = 2;
	let form = cx
		.ui
		.windows
		.part::<crate::engine::form::GraphicWindow>(advisors);
	let jgl = form.surface.jgl_buffer.expect("the form's surface");
	let mut f = Fnv::new();
	f.mix(cx.es.jgl_state.surfaces[jgl].width() as i32);
	f.mix(cx.es.jgl_state.surfaces[jgl].height() as i32);
	for current in 0..6 {
		for mood in [0, 2, 3] {
			let form = cx.ui.windows.part_mut::<AdvisorWindow>(advisors);
			form.current = current;
			form.mood = mood;
			cx.with_surface(SurfaceAt::Form(advisors), |calls, s| {
				s.fill(
					civ3_engine::pcx::BufferOwner::es(calls),
					0,
					0,
					0x400,
					0x300,
					0,
				)
			});
			AdvisorWindow::on_redraw(cx, advisors);
			let d = form_digest(cx, advisors);
			f.mix(d as i32);
			f.mix((d >> 32) as i32);
		}
	}
	assert_eq!(f.0, expected.paint, "{file}: paint {:#018x}", f.0);
}

/// FNV-1a 64 of a form's surface's pixels.
fn form_digest(cx: &mut UiCx<'_>, form: civ3_engine::regions::WindowId) -> u64 {
	let jgl = cx
		.ui
		.windows
		.part::<crate::engine::form::GraphicWindow>(form)
		.surface
		.jgl_buffer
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
			.part_mut::<Console>(cx.ui.console.id)
			.screen_player = me;
		assert_eq!(me, 1, "{file}: expected screen player 1");
		probe(cx, file, &expected, &mut actual);
	}
	civ3_game::testing::assert_expected(
		"tech_rows.txt",
		&actual.rows,
		include_str!("save_tests/tech_rows.txt"),
	);
	civ3_game::testing::assert_expected(
		"research_queues.txt",
		&actual.queue,
		include_str!("save_tests/research_queues.txt"),
	);
	civ3_game::testing::assert_expected(
		"hit_tests.txt",
		&actual.hits,
		include_str!("save_tests/hit_tests.txt"),
	);
	civ3_game::testing::assert_expected(
		"trade.txt",
		&actual.trade,
		include_str!("save_tests/trade.txt"),
	);
	civ3_game::testing::assert_expected(
		"conditions.txt",
		&actual.evaluate,
		include_str!("save_tests/conditions.txt"),
	);
}
