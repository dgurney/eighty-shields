//! Checks main-screen queries, scrolling, visibility, targeting, city cycling,
//! message log jumps, and dragged goto path costs on committed saves against
//! seven expected FNV-1a 64 digests (`d1`..`d7`, mixing each value's 4 little-
//! endian bytes): view/tile tests and scroll step (`d1`), scrolling/centering/
//! wheel across two map areas and zoom levels (`d2`), visible units, leader
//! sitting-out, and explored tiles (`d3`), unit mode targets (`d4`), city
//! cycling keys and filters (`d5`), message log entries and jumps (`d6`), and
//! dragged goto costs (`d7`). Skipped without `CIV3_DIR`.

use civ3_game::map::Map;
use civ3_game::state::find_unit;
use civ3_game::unit::UnitRef;

use crate::main::main_screen_mouse::player_has_explored_tile;
use crate::main_screen::{MainGui, MainScreen};
use crate::state::{InterfaceState, UiCx};

struct Fnv(u64);

impl Fnv {
	fn new() -> Self {
		Fnv(0xcbf2_9ce4_8422_2325)
	}

	fn mix(&mut self, v: i32) {
		for b in v.to_le_bytes() {
			self.0 ^= u64::from(b);
			self.0 = self.0.wrapping_mul(0x0000_0100_0000_01b3);
		}
	}
}

/// A view: the screen's tiles (left, right, top, bottom) and its scroll.
const VIEWS: [[i32; 6]; 3] = [
	[20, 38, 20, 44, 0x523, 0x345],
	[0, 36, 0, 48, 0x40, 0x2],
	[90, 8, 70, 4, 0x1700, 0x900],
];

fn set_view(cx: &mut UiCx<'_>, v: [i32; 6]) {
	let s = screen_mut(cx);
	s.screen_tile_left = v[0];
	s.screen_tile_right = v[1];
	s.screen_tile_top = v[2];
	s.screen_tile_bottom = v[3];
	s.scroll_x = v[4];
	s.scroll_y = v[5];
}

fn set_area(cx: &mut UiCx<'_>, area: [i32; 4]) {
	let r = &mut cx.gs.scenario.map.renderer;
	r.area_left = area[0];
	r.area_top = area[1];
	r.area_right = area[2];
	r.area_bottom = area[3];
}

fn screen_mut<'a>(cx: &'a mut UiCx<'_>) -> &'a mut MainScreen {
	cx.ui.windows.part_mut::<MainScreen>(cx.ui.main_screen.id)
}

fn units_of(cx: &UiCx<'_>, player: i32, most: usize) -> Vec<UnitRef> {
	(0..=cx.gs.unit_list.last)
		.filter_map(|id| find_unit(cx.gs, id))
		.filter(|&u| cx.gs.units[u].owner == player)
		.take(most)
		.collect()
}

/// Computes the seven verification digests (`d1`..`d7`) for the loaded save.
fn digests(cx: &mut UiCx<'_>) -> [u64; 7] {
	let id = cx.ui.main_screen.id;
	let map = |cx: &UiCx<'_>| {
		let m = &cx.gs.scenario.map;
		(m.width, m.height)
	};
	let (width, height) = map(cx);
	cx.gs.game.debug_bits = 0;
	let s = screen_mut(cx);
	s.current_unit_holder.current_unit = None;
	s.mode = 0;
	s.mode_5 = 0;
	set_area(cx, [0, 0, 1024, 768]);

	let mut d1 = Fnv::new();
	for v in VIEWS {
		set_view(cx, v);
		for zoomed in 0..2 {
			cx.gs.scenario.map_zoomed = zoomed;
			let s = cx.ui.windows.part::<MainScreen>(id);
			for y in -3..height + 3 {
				for x in -3..width + 3 {
					d1.mix(i32::from(s.tile_on_screen(cx.gs, x, y, 0, 0)));
					d1.mix(i32::from(s.tile_on_screen(cx.gs, x, y, 4, 6)));
					d1.mix(i32::from(s.tile_on_screen(cx.gs, x, y, 5, 7)));
				}
			}
			for sy in (-64..800).step_by(29) {
				for sx in (-64..1100).step_by(37) {
					let (mut tx, mut ty) = (0, 0);
					let off = MainScreen::tile_from_point(cx, id, sx, sy, &mut tx, &mut ty);
					d1.mix(tx);
					d1.mix(ty);
					d1.mix(i32::from(off));
				}
			}
			for speed in -1..4 {
				screen_mut(cx).scroll_speed = speed;
				let (mut w, mut h) = (0, 0);
				MainScreen::tile_size(cx, id, &mut w, &mut h);
				d1.mix(w);
				d1.mix(h);
				d1.mix(screen_mut(cx).scroll_speed);
			}
		}
	}

	let mut d2 = Fnv::new();
	for area in [[0, 0, 1024, 768], [16, 40, 800, 560]] {
		set_area(cx, area);
		for zoomed in 0..2 {
			cx.gs.scenario.map_zoomed = zoomed;
			set_view(cx, VIEWS[0]);
			for p in [
				[0, 0, 0],
				[-500, 30, 0],
				[0x523, 0x345, 0],
				[0x523, 0x345, 1],
				[99999, 99999, 0],
				[-99999, -5, 1],
				[700, 9000, 0],
			] {
				screen_mut(cx).animator.map_redraw = 0;
				MainScreen::scroll_to(cx, id, p[0], p[1], 0, p[2] as u8);
				let s = screen_mut(cx);
				for v in [
					s.scroll_x,
					s.scroll_y,
					s.screen_tile_left,
					s.screen_tile_right,
					s.screen_tile_top,
					s.screen_tile_bottom,
					i32::from(s.animator.map_redraw),
				] {
					d2.mix(v);
				}
			}
			for y in (-2..height + 2).step_by(7) {
				for x in (-3..width + 3).step_by(5) {
					MainScreen::center_on(cx, id, x, y, 0, (x + y) & 1, 0);
					let s = screen_mut(cx);
					for v in [
						s.scroll_x,
						s.scroll_y,
						s.screen_tile_left,
						s.screen_tile_bottom,
					] {
						d2.mix(v);
					}
				}
			}
			for delta in [-360, -120, 120, 240] {
				screen_mut(cx).scroll_speed = 1;
				MainScreen::wheel(cx, id, delta, 0, 0);
				let s = screen_mut(cx);
				d2.mix(s.scroll_x);
				d2.mix(s.scroll_y);
			}
		}
	}
	set_area(cx, [0, 0, 1024, 768]);
	cx.gs.scenario.map_zoomed = 0;

	let mut d3 = Fnv::new();
	for p in 1..9 {
		screen_mut(cx).screen_player = p;
		for unit_id in 0..=cx.gs.unit_list.last {
			let Some(u) = find_unit(cx.gs, unit_id) else {
				continue;
			};
			d3.mix(i32::from(MainScreen::hides_unit(cx, id, u)));
			let (x, y) = (cx.gs.units[u].x, cx.gs.units[u].y);
			let s = cx.ui.windows.part::<MainScreen>(id);
			d3.mix(i32::from(s.watches_unit_at(cx.gs, x, y, u)));
			d3.mix(i32::from(s.watches_unit_at(cx.gs, x + 2, y, u)));
		}
	}
	for p in 0..32 {
		d3.mix(i32::from(MainScreen::player_sits_out(cx, id, p)));
	}
	for p in 1..9 {
		for y in 0..height {
			for x in 0..width {
				d3.mix(player_has_explored_tile(cx.gs, p as u32, x as u32, y) as i32);
			}
		}
	}

	let mut d4 = Fnv::new();
	screen_mut(cx).screen_player = 1;
	set_view(cx, VIEWS[0]);
	for u in units_of(cx, 1, 24) {
		screen_mut(cx).current_unit_holder.current_unit = Some(u);
		for mode in [0, 4, 6, 7, 8, 0xa, 0xb, 0xc, 0xf, 0x10, 0x11, 0x13, 0x14] {
			screen_mut(cx).mode = mode;
			for range in [-1, 3] {
				screen_mut(cx).unknown_4ed4 = range;
				for dy in -4..=4 {
					for dx in -4..=4 {
						let m = &cx.gs.scenario.map;
						let (x, y) = (
							m.wrap_x(cx.gs.units[u].x + dx),
							m.wrap_y(cx.gs.units[u].y + dy),
						);
						d4.mix(i32::from(MainScreen::mode_target(cx, id, x, y)));
						d4.mix(i32::from(screen_mut(cx).goto_shown));
					}
				}
			}
		}
	}
	let s = screen_mut(cx);
	s.current_unit_holder.current_unit = None;
	s.mode = 0;
	s.unknown_4ed4 = -1;

	let mut d5 = Fnv::new();
	for p in 1..5 {
		screen_mut(cx).screen_player = p;
		for way in 0..4 {
			cx.ui.zoom_city = -1;
			set_view(cx, VIEWS[way % 3]);
			for _ in 0..9 {
				MainScreen::zoom_key(cx, id, (way & 1) as u32, (way >> 1) as i32);
				d5.mix(cx.ui.zoom_city);
				let s = screen_mut(cx);
				d5.mix(s.scroll_x);
				d5.mix(s.scroll_y);
			}
		}
	}

	let mut d6 = Fnv::new();
	let gui = cx.ui.main_gui();
	{
		let g = cx.ui.windows.part_mut::<MainGui>(gui);
		for k in 0..13 {
			g.messages[k].data_mut()[0] = 0;
		}
		g.message_x = [0; 12];
		g.message_y = [0; 12];
		g.message_from = [-1; 12];
		g.next_message = 0;
		g.jump_at = 0;
	}
	screen_mut(cx).screen_player = 1;
	set_view(cx, VIEWS[0]);
	let texts: [&[u8]; 16] = [
		b"A",
		b"B",
		b"B",
		b"Rome founded",
		b"",
		b"",
		b"x",
		b"y",
		b"z",
		b"A",
		b"A",
		b"q",
		b"r",
		b"s",
		b"t",
		b"u",
	];
	for (n, text) in texts.into_iter().enumerate() {
		let n = n as i32;
		let (x, y) = ((n * 7) % (width + 6) - 3, (n * 5) % (height + 4) - 2);
		MainGui::log_add(cx, gui, text, x, y);
	}
	let g = cx.ui.windows.part::<MainGui>(gui);
	for k in 0..13 {
		for &b in g.messages[k].data() {
			d6.mix(i32::from(b));
		}
	}
	for k in 0..12 {
		d6.mix(g.message_x[k]);
		d6.mix(g.message_y[k]);
		d6.mix(g.message_from[k]);
	}
	d6.mix(g.next_message);
	d6.mix(g.jump_at);
	for _ in 0..15 {
		MainGui::log_jump(cx, gui);
		d6.mix(cx.ui.windows.part::<MainGui>(gui).jump_at);
		let s = screen_mut(cx);
		d6.mix(s.scroll_x);
		d6.mix(s.scroll_y);
	}

	let mut d7 = Fnv::new();
	screen_mut(cx).screen_player = 1;
	set_view(cx, VIEWS[0]);
	for u in units_of(cx, 1, 12) {
		let (ux, uy) = (cx.gs.units[u].x, cx.gs.units[u].y);
		let s = screen_mut(cx);
		s.current_unit_holder.current_unit = Some(u);
		s.drag[0] = ux;
		s.drag[1] = uy;
		for dy in (-6..=6).step_by(2) {
			for dx in (-8..=8).step_by(4) {
				let m: &Map = &cx.gs.scenario.map;
				let (tx, ty) = (m.wrap_x(ux + dx), m.wrap_y(uy + dy));
				d7.mix(MainScreen::draw_goto_path(cx, id, tx, ty));
			}
		}
	}
	screen_mut(cx).current_unit_holder.current_unit = None;
	[d1.0, d2.0, d3.0, d4.0, d5.0, d6.0, d7.0]
}

#[test]
fn the_screen_works_on_saves_as_the_cpp_port_does() {
	let Some(install) = std::env::var_os("CIV3_DIR") else {
		return;
	};
	let install = std::fs::canonicalize(install).unwrap();
	let saves = std::path::Path::new(env!("CARGO_MANIFEST_DIR")).join("../../saves");
	for (file, expected) in [
		(
			"benchmark_civ3complete.SAV",
			[
				0x19c0_d9b8_df37_2e6fu64,
				0xa196_bb41_faf7_21fe,
				0x1bfd_f550_a78f_d6d5,
				0x651e_4835_374c_8865,
				0x8320_a7c8_216c_54c0,
				0x58be_323c_5610_f13a,
				0xc65c_edf8_966d_b9d6,
			],
		),
		(
			"huns_fall_of_rome_battles.SAV",
			[
				0xb0de_81fc_a0ac_296e,
				0x7e23_09c1_8fb1_a957,
				0xa7fb_79b1_638c_a574,
				0x5786_b4e2_2db8_4b25,
				0x29e1_d717_e11e_862c,
				0x89f2_a9b0_71ac_7a1b,
				0xc0f6_9db7_0371_9fb7,
			],
		),
		(
			"hotseat_vikings_3400bc.SAV",
			[
				0x2198_08d8_a39f_bc4f,
				0x9d31_217c_247c_2f6b,
				0x153c_6e24_bbf5_a644,
				0x4aba_fcf6_d433_6de5,
				0x52d2_7c9a_9010_056d,
				0xa335_5ecf_b098_abab,
				0x887c_966d_8b7f_07b5,
			],
		),
	] {
		let scratch = civ3_game::testing::load::Scratch::new(&format!("main-screen-{file}"));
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
			Some(scratch.path().to_path_buf()),
		);
		let mut session = civ3_game::testing::load::Session::start();
		assert_eq!(
			session.load(b"Saves\\RuleTest\\test.SAV"),
			civ3_game::save::load::LOADED,
			"{file}"
		);
		let (mut gs, mut es) = (session.gs, session.es);
		let mut ui = Box::new(InterfaceState::new(&mut es));
		let cx = &mut UiCx::new(&mut gs, &mut es, &mut ui);
		let got = digests(cx);
		assert_eq!(got, expected, "{file}: {got:#018x?}");
	}
}
