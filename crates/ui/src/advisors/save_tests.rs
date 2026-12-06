//! Checks advisor screen state and rendering on committed saves against
//! expected FNV-1a 64 digests (4 bytes per integer value, bytes plus NUL for
//! strings):
//!
//! - the tech tree's rows for the screen's player, each era's counted and
//! charted (TechTree::count_rows, sync_rows);
//! - the goals queued of the last two techs of the player's era that it
//! does not know (tech_row_queue), and the first taken out
//! (ring_remove_at);
//! - the tech under every fifth pixel of each era's chart, by its boxes'
//! art (TechTree::hit);
//! - the main interface's map view laid out at 160 by 120 and drawn anew
//! (MapView::update, whose terrain is minimap_draw's and whose territory is
//! MapView::tint_land's): its terrain's, shaded and territory's pixels;
//! - the minimap drawn on a surface of 97 by 61 (minimap_draw);
//! - the trade advisor's counts of the civilizations with and without a
//! route, the goods the first eight players have to spare for each other
//! (net_resource_amount), and its words' tests with three seeds of rand
//! (more_advice, route_advice, embargo_advice, has_nothing): their answers,
//! the two texts they set and rand's state;
//! - the advisors' tabs' and moods' names, and seven script lines'
//! conditions read (AdvisorsForm::evaluate);
//! - the advisors' form's paint of each tab with three moods, its screens
//! not shown (AdvisorsForm::paint).
//!
//! The cases skip without CIV3_DIR.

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
	fn text(&mut self, s: &[u8]) {
		for &b in civ3_base::text::cstr::view(s) {
			self.byte(b);
		}
		self.byte(0);
	}
}

/// FNV-1a 64 of a surface's pixels, each its two bytes, row by row.
fn surface_digest(cx: &mut UiCx<'_>, surface: SurfaceRef) -> u64 {
	let Some(jgl) = cx.es.surfaces[surface].jgl_surface else {
		return 0;
	};
	let s = &cx.es.jgl_state.surfaces[jgl];
	let (w, h, pitch) = (
		s.get_width() as usize,
		s.get_height() as usize,
		s.get_pitch() as usize,
	);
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

/// Expected digests for a save: tech-tree rows, queued goals, hit tests, the
/// three map-view surfaces, minimap, trade advisor, condition evaluation, and
/// advisor form paint.
struct Expected {
	rows: u64,
	queue: u64,
	hits: u64,
	view: [u64; 3],
	minimap: u64,
	trade: u64,
	evaluate: u64,
	paint: u64,
}

fn probe(cx: &mut UiCx<'_>, file: &str, e: &Expected) {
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
	let mut f = Fnv::new();
	for era in 0..4 {
		cx.ui.windows.part_mut::<TechTree>(tree).era = era;
		TechTree::count_rows(cx, tree);
		TechTree::sync_rows(cx, tree);
		let t = cx.ui.windows.part::<TechTree>(tree);
		for r in t.rows.as_deref().unwrap() {
			f.mix(i32::from(r.off_chart));
			f.mix(i32::from(r.hovered));
			f.mix(i32::from(r.goal));
			f.mix(r.units);
			f.mix(r.order);
			f.mix(r.player as i32);
			f.mix(r.tech as i32);
		}
		f.mix(t.queued as i32);
	}
	assert_eq!(f.0, e.rows, "{file}: rows {:#018x}", f.0);

	// Goals queued: of the player's era, the last two techs on the chart it
	// does not know.
	let kept = cx.gs.players[me as usize].research_goals.clone();
	cx.ui.windows.part_mut::<TechTree>(tree).era = cx.gs.players[me as usize].era as u32;
	TechTree::sync_rows(cx, tree);
	let mut f = Fnv::new();
	let mut queued = 0;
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
	let ring_digest = |f: &mut Fnv, r: &civ3_game::player::Ring| {
		f.mix(r.start);
		f.mix(r.count);
		for k in 0..r.count {
			f.mix(r.items[((r.start + k) % 256) as usize]);
		}
	};
	let r = &cx.gs.players[me as usize].research_goals;
	f.mix(i32::from(r.changed));
	ring_digest(&mut f, r);
	let t = cx.ui.windows.part::<TechTree>(tree);
	for row in t.rows.as_deref().unwrap() {
		f.mix(i32::from(row.goal));
		f.mix(row.order);
	}
	f.mix(t.queued as i32);
	let r = &mut cx.gs.players[me as usize].research_goals;
	if r.count > 1 {
		ring_remove_at(r, 0);
	}
	ring_digest(&mut f, &cx.gs.players[me as usize].research_goals);
	assert_eq!(f.0, e.queue, "{file}: queue {:#018x}", f.0);
	cx.gs.players[me as usize].research_goals = kept;

	let mut f = Fnv::new();
	for era in 0..4 {
		cx.ui.windows.part_mut::<TechTree>(tree).era = era;
		TechTree::sync_rows(cx, tree);
		for y in (0..768).step_by(5) {
			for x in (0..1024).step_by(5) {
				f.mix(TechTree::hit(cx, tree, x, y));
			}
		}
	}
	assert_eq!(f.0, e.hits, "{file}: hits {:#018x}", f.0);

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
		s.init(calls, 97, 61, 16, 1, 0, 0);
		civ3_engine::pcx::SurfaceOwner::es(calls).surfaces[minimap] = s;
	});
	minimap_draw(cx, SurfaceAt::Engine(minimap), 97, 61);
	let got = surface_digest(cx, minimap);
	assert_eq!(got, e.minimap, "{file}: minimap {got:#018x}");
	cx.with_surface(SurfaceAt::Engine(minimap), |calls, s| s.destruct(calls));

	let trade = cx.ui.trade_advisor.id;
	let mut f = Fnv::new();
	f.mix(TradeAdvisor::count_routed(cx, trade));
	f.mix(TradeAdvisor::count_no_route(cx, trade));
	let goods = cx.gs.scenario.resource_count;
	for a in 0..8 {
		for b in 0..8 {
			for g in 0..goods {
				f.mix(TradeAdvisor::net_resource_amount(cx, trade, g, a, b) as i32);
			}
		}
	}
	for seed in [1u32, 77, 12345] {
		let params = |cx: &UiCx<'_>, f: &mut Fnv| {
			f.text(cx.es.entered_text[0].data());
			f.text(cx.es.entered_text[1].data());
		};
		cx.es.rand.srand(seed);
		cx.es.entered_text[0].data_mut()[0] = 0;
		cx.es.entered_text[1].data_mut()[0] = 0;
		f.mix(i32::from(TradeAdvisor::more_advice(cx, trade)));
		params(cx, &mut f);
		f.mix(i32::from(TradeAdvisor::route_advice(cx, trade)));
		params(cx, &mut f);
		f.mix(i32::from(TradeAdvisor::embargo_advice(cx, trade)));
		params(cx, &mut f);
		f.mix(i32::from(TradeAdvisor::has_nothing(cx, trade)));
		f.mix(cx.es.rand.state() as i32);
	}
	assert_eq!(f.0, e.trade, "{file}: trade {:#018x}", f.0);

	let advisors = cx.ui.advisors.id;
	AdvisorsForm::load_texts(cx, advisors);
	let (tabs, moods) = {
		let form = cx.ui.windows.part::<AdvisorsForm>(advisors);
		(form.tab_names, form.mood_names)
	};
	let mut f = Fnv::new();
	for name in &tabs {
		f.text(name.data());
	}
	for name in &moods {
		f.text(name.data());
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
	for line in &lines {
		let (mut a, mut m) = (-7, -7);
		AdvisorsForm::evaluate(cx, advisors, line, &mut a, &mut m);
		f.mix(a);
		f.mix(m);
	}
	assert_eq!(f.0, e.evaluate, "{file}: evaluate {:#018x}", f.0);

	// The advisors' form's paint of each tab, with three moods, its screens
	// not shown; the science advisor's background of era 2. Its art read as
	// the scenario's load reads it, on its surface of the screen's size.
	AdvisorsForm::construct(cx, advisors);
	cx.with_surface(SurfaceAt::Form(advisors), |calls, s| {
		assert_eq!(s.init(calls, 0x400, 0x300, 16, 1, 0, 0), 0);
	});
	AdvisorsForm::load(cx, advisors);
	cx.ui.windows.part_mut::<TechTree>(tree).era = 2;
	let form = cx.ui.windows.part::<crate::engine::form::Form>(advisors);
	let jgl = form.surface.jgl_surface.expect("the form's surface");
	let mut f = Fnv::new();
	f.mix(cx.es.jgl_state.surfaces[jgl].get_width() as i32);
	f.mix(cx.es.jgl_state.surfaces[jgl].get_height() as i32);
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
	let (w, h, pitch) = (
		s.get_width() as usize,
		s.get_height() as usize,
		s.get_pitch() as usize,
	);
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
fn the_advisors_compute_and_draw_as_the_cpp_port_does() {
	let Some(install) = std::env::var_os("CIV3_DIR") else {
		return;
	};
	let install = std::fs::canonicalize(install).unwrap();
	let saves = Path::new(env!("CARGO_MANIFEST_DIR")).join("../../saves");
	let hits_1 = 0x8c11_2db7_94a2_e8fa;
	for (file, expected) in [
		(
			"benchmark_civ3complete.SAV",
			Expected {
				rows: 0x5252_07cf_ad25_33f4,
				queue: 0xf7d8_ad3a_326d_32b6,
				hits: hits_1,
				view: [
					0x0fbd_ef14_8ed2_3118,
					0xdbd7_7f49_bf80_8750,
					0x3eba_16af_6998_b44c,
				],
				minimap: 0x5ada_f84d_add9_c605,
				trade: 0x159a_929e_98b3_6205,
				evaluate: 0xaa32_9eaf_4578_f215,
				paint: 0xbdbe_ca2f_6e3e_fc26,
			},
		),
		(
			"huns_fall_of_rome_battles.SAV",
			Expected {
				rows: 0xd482_e822_a921_9764,
				queue: 0x4d55_2f3b_47d1_865a,
				hits: 0xad79_5566_6609_de19,
				view: [
					0x86bd_3c40_d70b_29c3,
					0xf4d3_a144_f6b4_c740,
					0x8b60_ab3b_9556_7591,
				],
				minimap: 0x355c_1bc6_29b0_1c92,
				trade: 0xbe3e_741c_da93_bc00,
				evaluate: 0xaa32_9eaf_4578_f215,
				paint: 0x24bb_aa8c_d623_8ba4,
			},
		),
		(
			"iroquois_democracy_research.SAV",
			Expected {
				rows: 0xa62b_ee6b_d5b8_1bf4,
				queue: 0x3ec8_a40d_659f_609f,
				hits: hits_1,
				view: [
					0xc54b_71a0_ec1c_fa76,
					0xb8d7_6486_edd4_799b,
					0x0626_7873_1c44_1772,
				],
				minimap: 0xc9a2_77a0_cceb_91e8,
				trade: 0xbe3c_6f3c_d5ff_5dd5,
				evaluate: 0xaa32_9eaf_4578_f215,
				paint: 0x9c58_a941_a6ad_cdcf,
			},
		),
		(
			"celts_space_race.SAV",
			Expected {
				rows: 0xcc3a_73fe_d815_8414,
				queue: 0x0943_575d_5677_8ae8,
				hits: hits_1,
				view: [
					0xe2f6_8c9a_2580_6425,
					0x93d1_36cf_bb0d_2355,
					0x730f_b238_bc29_88cb,
				],
				minimap: 0x9bab_3838_4598_659f,
				trade: 0x93f0_f358_44e8_5202,
				evaluate: 0xaa32_9eaf_4578_f215,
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
			civ3_game::save::load::loaded,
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
		probe(cx, file, &expected);
	}
}
