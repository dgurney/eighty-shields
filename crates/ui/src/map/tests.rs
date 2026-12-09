//! Checks map rendering and coordinate projection against expected FNV-1a 64
//! digests: a synthetically generated world drawn across four passes (tiles
//! and fog) plus two info tiles, hashing each pixel's two bytes row by row,
//! and main-screen tile-to-point projection across three views and both zoom
//! levels. Cases that require install assets skip without `CIV3_DIR`.

use std::path::PathBuf;

use civ3_engine::flc::Palette;
use civ3_engine::graphics::shade_tables::shade_tables_make;
use civ3_engine::pcx::{Surface, SurfaceOwner, with_surface_pixels};
use civ3_engine::state::EngineState;
use civ3_game::game::Game;
use civ3_game::map::{Map, TheMap};
use civ3_game::state::GameState;

use crate::main_screen::MainScreen;
use crate::map::map_renderer::{
	base_forward, draw_info_tile, draw_screen_fog, load_images, set_map, tiles, with_own_surface,
};
use crate::state::{InterfaceState, UiCx};

/// Deterministic LCG used to populate synthetic tile fields.
struct Lcg(u32);

impl Lcg {
	fn next(&mut self) -> u32 {
		self.0 = self.0.wrapping_mul(1_103_515_245).wrapping_add(12345);
		self.0 >> 8
	}
}

/// The scheme's palettes read (Art\Units\Palettes\ntp00 to 31), as the
/// scenario's art reads them.
fn load_palettes(cx: &mut UiCx<'_>) {
	let mut surface = Surface::new(cx);
	for k in 0..32u32 {
		let name = format!("Art\\Units\\Palettes\\ntp{k:02}.pcx");
		let palette = cx.es.palettes.insert(Palette::new());
		cx.es.unit_art.palettes[k as usize] = Some(palette);
		let path =
			civ3_game::scenario::Scenario::resolve(&mut cx.rules(), name.as_bytes(), true).to_vec();
		assert_eq!(
			surface.read_pcx(cx, &path, Some(palette), 0, 0xff, 0),
			0,
			"{name}"
		);
	}
	surface.destruct(cx);
}

/// The world: 40 by 40, wrapping east to west, every tile's fields drawn.
fn make_world(cx: &mut UiCx<'_>) {
	let map = &mut cx.gs.scenario.map;
	map.width = 40;
	map.height = 40;
	map.wrap_flags = 1 | 4;
	map.seed = 0x1234;
	Map::allocate_tiles_for_size(&mut cx.rules());
	let mut lcg = Lcg(12345);
	for i in 0..i32::from(cx.gs.scenario.map.tile_count) {
		let tile = cx.gs.scenario.map.tile(cx.gs, i);
		let t = &mut cx.gs.tiles[tile];
		let r#type = lcg.next() % 14;
		let base = lcg.next() % 14;
		t.flags[1] = (r#type << 12) | (base << 8);
		let file = lcg.next() % 9;
		t.art = ((file << 8) | (lcg.next() % 81)) as i32;
		t.rivers = (lcg.next() & 0xaa) as u8;
		t.territory = (lcg.next() % 4) as u8;
		t.resource = -1;
		t.unit = -1;
		t.city = -1;
		t.building = -1;
		t.unknown_24 = 0;
		t.victory_location = if lcg.next().is_multiple_of(23) { 0 } else { -1 };
		t.barbarian_tribe = if lcg.next().is_multiple_of(2) {
			-1
		} else {
			0x4b
		};
		let overlays = lcg.next() & (0x1ff | 0xf000_0000);
		t.flags[0] = overlays & lcg.next();
		t.flags[2] = lcg.next() & 0x2f39_0000;
		let low = lcg.next();
		t.explored = low | (lcg.next() << 16);
		let a = lcg.next();
		t.visible[0] = a & lcg.next();
		let (a, b) = (lcg.next(), lcg.next());
		t.visible[1] = a & b & lcg.next();
		t.visible[2] = 0;
		t.visible_by_recon = 0;
		for seen in &mut t.seen_overlays {
			*seen = lcg.next() as u8;
		}
	}
	for p in 0..4 {
		let player = &mut cx.gs.players[p];
		player.id = p as i32;
		player.era = p as i32 % 4;
		player.colour = p as i32 * 3;
	}
	cx.gs.game.preferences = Game::YIELDS_SHOWN;
	cx.gs.game.debug_bits = 0;
	cx.gs.tutorial.on = 0;
	let screen = cx.ui.windows.part_mut::<MainScreen>(cx.ui.main_screen.id);
	screen.scroll_x = 0x123;
	screen.scroll_y = 0x45;
	screen.screen_tile_left = 10;
	screen.screen_tile_right = 28;
	screen.screen_tile_top = 8;
	screen.screen_tile_bottom = 32;
}

/// FNV-1a 64 of the renderer's pixels, each its two bytes, row by row.
fn digest(cx: &mut UiCx<'_>, width: usize, height: usize) -> u64 {
	let jgl = cx
		.gs
		.scenario
		.map
		.renderer
		.surface
		.jgl_surface
		.expect("the renderer's surface");
	let pitch = 2 * cx.es.jgl_state.surfaces[jgl].pitch() as usize;
	with_surface_pixels(&mut cx.es.jgl_state, jgl, |pixels| {
		let mut hash = 0xcbf2_9ce4_8422_2325u64;
		for y in 0..height {
			for x in 0..width {
				for b in &pixels[y * pitch + 2 * x..y * pitch + 2 * x + 2] {
					hash ^= u64::from(*b);
					hash = hash.wrapping_mul(0x0000_0100_0000_01b3);
				}
			}
		}
		hash
	})
	.expect("the renderer's surface has its pixels")
}

#[test]
fn the_map_is_drawn_as_the_cpp_port_draws_it() {
	let Some(install) = std::env::var_os("CIV3_DIR") else {
		return;
	};
	let _files = crate::testing::files(PathBuf::from(install), civ3_io::vfs::GAME_FOLDER, None);
	let mut es = Box::new(EngineState::new());
	let mut gs = GameState::new(&mut es);
	let mut ui = Box::new(InterfaceState::new(&mut es));
	let cx = &mut UiCx::new(&mut gs, &mut es, &mut ui);
	civ3_engine::startup::engine_load_jgl(cx.es, Some(b"jgl.dll")).expect("the graphics object");
	cx.es.color_key = 0x8000_7c1f;
	civ3_engine::game::win_main::unit_art::build_dim_tables(cx.es);
	civ3_game::save::scenario_life::static_init(&mut cx.rules());
	cx.gs.scenario.screen_width = 1024;
	cx.gs.scenario.screen_height = 768;
	make_world(cx);
	load_palettes(cx);
	let path =
		civ3_game::scenario::Scenario::resolve(&mut cx.rules(), b"Art\\ExplosionPalette.pcx", true)
			.to_vec();
	let mut tables = None;
	shade_tables_make(cx, &mut tables, &path);
	cx.gs.scenario.explosion_palette = tables;
	let mut surface = std::mem::take(&mut cx.gs.scenario.map.renderer.surface);
	surface.init(cx, 1024, 768, 0x10, 1, 0);
	let renderer = &mut cx.gs.scenario.map.renderer;
	renderer.surface = surface;
	renderer.area_left = 0;
	renderer.area_top = 0;
	renderer.area_right = 1024;
	renderer.area_bottom = 768;
	set_map(renderer, Some(TheMap));
	renderer.city = None;
	load_images(cx);
	// (player, zoomed out, debug bits, grid shown, expected pixel digest)
	let passes = [
		(1, 0, 0, 1, 0xc434_c393_8ce9_22f2u64),
		(1, 1, 0, 0, 0x678f_cbd8_b851_831f),
		(2, 0, 1, 0, 0x91b8_676f_12e3_ad0c),
		(0, 0, 0, 1, 0x6178_79f4_4c26_fa57),
	];
	for (player, zoomed, debug, grid, expected) in passes {
		cx.gs.scenario.map_zoomed = zoomed;
		cx.gs.game.debug_bits = debug;
		cx.gs.scenario.map.renderer.grid = grid;
		with_own_surface(cx, |cx, own| {
			cx.with_surface(own, |calls, s| s.clear(calls.es(), 0x8000_0000));
			base_forward(cx, player, own, None);
			draw_screen_fog(cx, player, own, None);
		});
		let got = digest(cx, 1024, 768);
		assert_eq!(
			got, expected,
			"pass ({player}, {zoomed}, {debug}, {grid}): {got:#018x}"
		);
	}
	cx.gs.scenario.map_zoomed = 0;
	cx.gs.game.debug_bits = 0;
	cx.gs.scenario.map.renderer.grid = 1;
	with_own_surface(cx, |cx, own| {
		cx.with_surface(own, |calls, s| s.clear(calls.es(), 0x8000_0000));
		draw_info_tile(cx, 1, 0x80, 0x37, own, 21, 19);
		draw_info_tile(cx, 2, 0x200, 0x137, own, 0, 39);
	});
	assert_eq!(digest(cx, 1024, 768), 0x8a08_efb1_3e45_f409);
	assert_eq!(points_digest(cx), 0x7b0d_c938_ae51_a8d9);
}

/// The main screen's points of tiles on and off the map, for three views
/// (left, right, top, bottom, scroll x and y) of each zoom.
fn points_digest(cx: &mut UiCx<'_>) -> u64 {
	let mut hash = 0xcbf2_9ce4_8422_2325u64;
	let mut mix = |v: i32| {
		for b in v.to_le_bytes() {
			hash ^= u64::from(b);
			hash = hash.wrapping_mul(0x0000_0100_0000_01b3);
		}
	};
	let id = cx.ui.main_screen.id;
	for v in [
		[10, 28, 8, 32, 0x123, 0x45],
		[35, 5, 0, 20, 0x2f1, 0x7],
		[0, 18, 30, 39, 0, 0x30],
	] {
		let screen = cx.ui.windows.part_mut::<MainScreen>(id);
		screen.screen_tile_left = v[0];
		screen.screen_tile_right = v[1];
		screen.screen_tile_top = v[2];
		screen.screen_tile_bottom = v[3];
		screen.scroll_x = v[4];
		screen.scroll_y = v[5];
		for zoomed in 0..2 {
			cx.gs.scenario.map_zoomed = zoomed;
			for y in (-2..42).step_by(3) {
				for x in (-3..43).step_by(2) {
					let (sx, sy) = MainScreen::tile_to_point(cx, id, x, y);
					mix(sx);
					mix(sy);
				}
			}
		}
	}
	hash
}

/// Draws two views (player, zoomed out, grid, tile bounds, and scroll) of
/// every map layer except cities plus fog on committed saves (with destroyed-
/// city sprites cleared since interface art is not loaded), checking pixel
/// digests.
#[test]
fn saved_maps_are_drawn_as_the_cpp_port_draws_them() {
	let Some(install) = std::env::var_os("CIV3_DIR") else {
		return;
	};
	let install = std::fs::canonicalize(install).unwrap();
	let saves = std::path::Path::new(env!("CARGO_MANIFEST_DIR")).join("../../saves");
	let views = [
		(1, 0, 1, [20, 38, 20, 44, 0x523, 0x345]),
		(2, 1, 0, [0, 36, 0, 48, 0x40, 0x2]),
	];
	// Each save's views' digests, then its units' (units_digests).
	for (file, expected, units) in [
		(
			"benchmark_civ3complete.SAV",
			[0x6526_10b3_0939_e235u64, 0xce2b_9685_0bc6_d4e4],
			[
				0x7c32_7e80_d0cc_1444u64,
				0x21df_655b_941a_2701,
				0x0a3c_5c1b_03fc_14b3,
				0x249c_d7d5_93b5_97df,
				0xa272_9697_fbe6_d3a3,
			],
		),
		(
			"huns_fall_of_rome_battles.SAV",
			[0xc3e8_33b5_5ee4_e32e, 0xef43_8bdd_ff69_a698],
			[
				0x02db_54bf_989e_e174,
				0x0f7d_c8bf_3cdc_09a3,
				0x7395_d93b_d317_6b92,
				0x79a0_b0d3_4b66_f563,
				0x2cd0_3810_a0a4_680e,
			],
		),
	] {
		let scratch = civ3_game::testing::load::Scratch::new(&format!("map-view-{file}"));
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
		civ3_engine::startup::engine_load_jgl(cx.es, Some(b"jgl.dll"))
			.expect("the graphics object");
		cx.es.color_key = 0x8000_7c1f;
		crate::map::map_renderer::construct(cx.es, &mut cx.gs.scenario.map.renderer);
		load_palettes(cx);
		let mut surface = std::mem::take(&mut cx.gs.scenario.map.renderer.surface);
		surface.init(cx, 1024, 768, 0x10, 1, 0);
		let renderer = &mut cx.gs.scenario.map.renderer;
		renderer.surface = surface;
		renderer.area_left = 0;
		renderer.area_top = 0;
		renderer.area_right = 1024;
		renderer.area_bottom = 768;
		set_map(renderer, Some(TheMap));
		renderer.city = None;
		load_images(cx);
		for ((player, zoomed, grid, v), expected) in views.into_iter().zip(expected) {
			cx.gs.scenario.map_zoomed = zoomed;
			cx.gs.game.debug_bits = 0;
			cx.gs.scenario.map.renderer.grid = grid;
			let screen = cx.ui.windows.part_mut::<MainScreen>(cx.ui.main_screen.id);
			screen.screen_player = player;
			screen.screen_tile_left = v[0];
			screen.screen_tile_right = v[1];
			screen.screen_tile_top = v[2];
			screen.screen_tile_bottom = v[3];
			screen.scroll_x = v[4];
			screen.scroll_y = v[5];
			with_own_surface(cx, |cx, own| {
				cx.with_surface(own, |calls, s| s.clear(calls.es(), 0x8000_0000));
				for layers in [0x9, 0x4, 0x1fef0 & !0x2000, 0x2, 0x100] {
					tiles(cx, player, -1, -1, own, None, -1, -1, layers);
				}
				draw_screen_fog(cx, player, own, None);
			});
			let got = digest(cx, 1024, 768);
			assert_eq!(got, expected, "{file}, player {player}: {got:#018x}");
		}
		assert_eq!(units_digests(cx), units, "{file}");
	}
}

/// Computes cumulative digests of unit visibility (`unit_seen_by`), tile unit
/// selection for player 1 with no unit selected (`MainScreen::unit_at`),
/// animator unit collection (`Animator::collect_units`), frame rectangles
/// (`unit_frame_rect`), and unit rendering (`unit_draw`).
fn units_digests(cx: &mut UiCx<'_>) -> [u64; 5] {
	use civ3_engine::animation::Animation;
	use civ3_game::biq::unit_type::UnitType;
	use civ3_game::engine::graphics::unit_art::AnimationAt;
	use civ3_game::unit::Unit;

	use crate::animator_state::Animator;
	use crate::engine::form::{Form, SurfaceAt};
	use crate::engine::graphics::animation_step::AnimationStep;
	use crate::map::animator::{animator, unit_seen_by};
	use crate::map::unit_draw::{unit_draw, unit_frame_rect};
	struct Fnv(u64);
	impl Fnv {
		fn mix(&mut self, v: i32) {
			for b in v.to_le_bytes() {
				self.0 ^= u64::from(b);
				self.0 = self.0.wrapping_mul(0x0000_0100_0000_01b3);
			}
		}
	}
	let mut h = Fnv(0xcbf2_9ce4_8422_2325);
	for id in 0..=cx.gs.unit_list.last {
		let Some(u) = civ3_game::state::find_unit(cx.gs, id) else {
			continue;
		};
		for p in 0..8 {
			h.mix(i32::from(unit_seen_by(cx.gs, u, p, -1, -1)));
		}
	}
	let seen = h.0;
	let id = cx.ui.main_screen.id;
	cx.ui.windows.part_mut::<MainScreen>(id).screen_player = 1;
	let (width, height) = (cx.gs.scenario.map.width, cx.gs.scenario.map.height);
	for y in 0..height {
		for x in 0..width {
			if (x + y) & 1 != 0 {
				continue;
			}
			let u = MainScreen::unit_at(cx, id, x, y, None);
			h.mix(u.map_or(-1, |u| cx.gs.units[u].id));
		}
	}
	let shown = h.0;

	let screen = cx.ui.windows.part_mut::<MainScreen>(id);
	screen.screen_tile_left = 0;
	screen.screen_tile_right = width;
	screen.screen_tile_top = 0;
	screen.screen_tile_bottom = height - 1;
	Animator::collect_units(cx);
	let a = animator(cx.ui);
	h.mix(a.timer_count);
	for timer in &a.timers[..a.timer_count as usize] {
		let u = timer.expect("a gathered unit");
		h.mix(cx.gs.units[u].id);
	}
	let collected = h.0;

	// Draw gathered units zoomed in, then zoomed out, on a 7x5 grid over a
	// black surface without selection ovals (whose sprites are not loaded).
	// Every second unit is framed only when alone on its tile, avoiding
	// `MainScreen::hides_unit` stack counts.
	cx.gs.game.preferences &= !0x800;
	let screen = SurfaceAt::Form(id);
	if cx.ui.windows.part::<Form>(id).surface.jgl_surface.is_none() {
		cx.engine(|calls, ui| {
			let surface = &mut ui.windows.part_mut::<Form>(id).surface;
			surface.init(calls, 1024, 768, 0x10, 1, 0)
		});
	}
	cx.with_surface(screen, |calls, s| s.clear(calls.es(), 0x8000_0000));
	let mut rects = Fnv(0xcbf2_9ce4_8422_2325);
	with_own_surface(cx, |cx, own| {
		cx.with_surface(own, |calls, s| s.clear(calls.es(), 0x8000_0000));
		for zoomed in 0..2u8 {
			cx.gs.scenario.map_zoomed = zoomed;
			for k in 0..animator(cx.ui).timer_count {
				let u = animator(cx.ui).timers[k as usize].expect("a gathered unit");
				Animation::decode_frame(cx, AnimationAt::Unit(u), 0, -1);
				if Unit::has_ability(cx.gs, u, UnitType::ARMY as i32) {
					let top = cx.gs.units[u].army_top_defender;
					if let Some(top) = civ3_game::state::find_unit(cx.gs, top) {
						Animation::decode_frame(cx, AnimationAt::Unit(top), 0, -1);
					}
				}
				let a = &cx.gs.units[u].animation;
				if a.holds_art == 0 {
					rects.mix(-1);
					continue;
				}
				let (ax, ay) = if zoomed != 0 {
					(a.x / 2, a.y / 2)
				} else {
					(a.x, a.y)
				};
				let vx = ax - (128 + 128 * (k % 7));
				let vy = ay - (96 + 128 * (k / 7 % 5));
				let r = unit_frame_rect(cx, u, vx, vy);
				for v in [r.left, r.top, r.right, r.bottom] {
					rects.mix(v);
				}
				let (x, y) = (cx.gs.units[u].x, cx.gs.units[u].y);
				let alone = !(0..=cx.gs.unit_list.last).any(|id| {
					civ3_game::state::find_unit(cx.gs, id)
						.is_some_and(|o| o != u && cx.gs.units[o].x == x && cx.gs.units[o].y == y)
				});
				unit_draw(cx, u, own, vx, vy, k & 1 == 1 && alone);
			}
		}
	});
	[seen, shown, collected, rects.0, digest(cx, 1024, 768)]
}

#[test]
fn unit_at_prefers_fighting_unit_over_selected_and_group_move_hiding() {
	use civ3_game::biq::experience::Experience;
	use civ3_game::biq::unit_type::UnitType;
	use civ3_game::interface::Interface;
	use civ3_game::testing::headless::Headless;
	use civ3_game::unit::{TileUnitSlot, Unit};

	let mut es = Box::new(EngineState::new());
	let mut gs = GameState::new(&mut es);
	let mut ui = Box::new(InterfaceState::new(&mut es));
	let cx = &mut UiCx::new(&mut gs, &mut es, &mut ui);
	make_world(cx);

	let mut ut = UnitType::default();
	ut.unit_class = UnitType::LAND;
	ut.attack = 4;
	ut.defence = 3;
	cx.gs.scenario.unit_types = Some(vec![ut]);
	let mut exp = Experience::default();
	exp.base_hit_points = 4;
	cx.gs.scenario.experience = Some(vec![exp]);

	let list = &mut cx.gs.tile_units;
	list.capacity = 8;
	list.slots = Some(vec![TileUnitSlot { next: -1, unit: 0 }; 8]);
	list.free_head = -1;
	list.free_count = 0;
	list.last = -1;
	list.no_unit = -1;

	let (tx, ty) = (10, 10);
	let tile = cx.gs.scenario.map.tile_at(cx.gs, tx, ty);
	cx.gs.tiles[tile].visible[0] = u32::MAX;

	let add_unit = |cx: &mut UiCx<'_>, id: i32| {
		let u = cx.gs.units.insert(Unit::default());
		cx.gs.units[u] = Unit::new(cx.es, u);
		let unit = &mut cx.gs.units[u];
		unit.id = id;
		unit.r#type = 0;
		unit.owner = 1;
		unit.x = tx;
		unit.y = ty;
		unit.container = -1;
		unit.escortee = -1;
		cx.gs.unit_list.put(&mut cx.gs.deferred_deletions, id, u);
		Unit::enter(cx.gs, u, tile);
		u
	};
	// `Unit::enter` prepends onto the tile chain, so `first` sits ahead of `second`.
	let second = add_unit(cx, 0);
	let first = add_unit(cx, 1);

	let main = cx.ui.main_screen.id;
	let s = cx.ui.windows.part_mut::<MainScreen>(main);
	s.screen_player = 1;
	s.current_unit_holder.current_unit = Some(first);

	let mut headless = Headless::default();
	headless.set_screen_player(1);
	headless.current_unit = Some(first);

	// Idle stack: the selected unit is shown.
	assert_eq!(MainScreen::unit_at(cx, main, tx, ty, None), Some(first));
	assert_eq!(headless.unit_at(cx.gs, tx, ty, None), Some(first));

	// Outside a shown battle, original selection order is preserved.
	cx.gs.units[second].unknown_1dc = 1;
	assert_eq!(MainScreen::unit_at(cx, main, tx, ty, None), Some(first));
	assert_eq!(headless.unit_at(cx.gs, tx, ty, None), Some(first));

	// During a shown battle, a later unit in the stack fighting must override the idle selected unit.
	cx.ui
		.windows
		.part_mut::<MainScreen>(main)
		.animator
		.battle_shown = 1;
	headless.animator.battle_shown = 1;
	assert_eq!(MainScreen::unit_at(cx, main, tx, ty, None), Some(second));
	assert_eq!(headless.unit_at(cx.gs, tx, ty, None), Some(second));
	// Excluding the fighting unit still yields the idle selected unit underneath.
	assert_eq!(
		MainScreen::unit_at(cx, main, tx, ty, Some(second)),
		Some(first)
	);
	assert_eq!(headless.unit_at(cx.gs, tx, ty, Some(second)), Some(first));

	// Attack animation kind alone also overrides the idle selected unit during a battle.
	cx.gs.units[second].unknown_1dc = 0;
	cx.gs.units[second].animation.kind = 3;
	assert_eq!(MainScreen::unit_at(cx, main, tx, ty, None), Some(second));
	assert_eq!(headless.unit_at(cx.gs, tx, ty, None), Some(second));
	cx.gs.units[second].animation.kind = 1;

	// Multi-tile group_move chain: idle leader with escorters is hidden behind the tail,
	// but shown once it enters combat during a shown battle.
	cx.gs.units[first].group_move = 1;
	cx.gs.units[second].group_move = 1;
	let first_id = cx.gs.units[first].id;
	Unit::set_escortee(&mut cx.rules(), second, first_id);
	assert!(cx.gs.units[first].has_escorters());
	assert_eq!(MainScreen::unit_at(cx, main, tx, ty, None), Some(second));
	assert_eq!(headless.unit_at(cx.gs, tx, ty, None), Some(second));

	cx.gs.units[first].unknown_1dc = 1;
	assert_eq!(MainScreen::unit_at(cx, main, tx, ty, None), Some(first));
	assert_eq!(headless.unit_at(cx.gs, tx, ty, None), Some(first));
}
