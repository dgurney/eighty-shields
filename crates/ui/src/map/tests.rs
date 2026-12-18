//! Checks map rendering and coordinate projection: a synthetically generated
//! world drawn across four passes (tiles and fog) plus two info tiles, hashing
//! each pixel's two bytes row by row, and main-screen tile-to-point projection
//! across three views and both zoom levels against explicit coordinates. Cases
//! that require install assets skip without `CIV3_DIR`.

use std::fmt::Write;
use std::path::PathBuf;

use civ3_engine::flc::Civ3Palette;
use civ3_engine::graphics::shade_tables::load_civ3_color_tables;
use civ3_engine::pcx::{Buffer, BufferOwner, with_surface_pixels};
use civ3_engine::state::EngineState;
use civ3_game::game::Game;
use civ3_game::map::{Civ3World, TheMap};
use civ3_game::state::GameState;

use crate::main_screen::Console;
use crate::map::map_renderer::{
	base_paint_world, delegate_paint, draw_fog_of_war, init_painter, load_sprites, paint_tile,
	with_own_surface,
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
	let mut surface = Buffer::new(cx);
	for k in 0..32u32 {
		let name = format!("Art\\Units\\Palettes\\ntp{k:02}.pcx");
		let palette = cx.es.palettes.insert(Civ3Palette::new());
		cx.es.unit_art.palettes[k as usize] = Some(palette);
		let path =
			civ3_game::scenario::Scenario::resolve(&mut cx.rules(), name.as_bytes(), true).to_vec();
		assert_eq!(
			surface.load_pcx(cx, &path, Some(palette), 0, 0xff, 0),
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
	Civ3World::set_num_tiles_for_dimensions(&mut cx.rules());
	let mut lcg = Lcg(12345);
	for i in 0..i32::from(cx.gs.scenario.map.tile_count) {
		let tile = cx.gs.scenario.map.tile(cx.gs, i);
		let tile_data = &mut cx.gs.tiles[tile];
		let r#type = lcg.next() % 14;
		let base = lcg.next() % 14;
		tile_data.flags[1] = (r#type << 12) | (base << 8);
		let file = lcg.next() % 9;
		tile_data.art_vert = ((file << 8) | (lcg.next() % 81)) as i32;
		tile_data.rivers = (lcg.next() & 0xaa) as u8;
		tile_data.territory = (lcg.next() % 4) as u8;
		tile_data.resource = -1;
		tile_data.stack_index = -1;
		tile_data.city_index = -1;
		tile_data.satellite_index = -1;
		tile_data.ruins = 0;
		tile_data.victory_location = if lcg.next().is_multiple_of(23) { 0 } else { -1 };
		tile_data.barbarian_camp_id = if lcg.next().is_multiple_of(2) {
			-1
		} else {
			0x4b
		};
		let overlays = lcg.next() & (0x1ff | 0xf000_0000);
		tile_data.flags[0] = overlays & lcg.next();
		tile_data.flags[2] = lcg.next() & 0x2f39_0000;
		let low = lcg.next();
		tile_data.explored = low | (lcg.next() << 16);
		let a = lcg.next();
		tile_data.visible[0] = a & lcg.next();
		let (a, b) = (lcg.next(), lcg.next());
		tile_data.visible[1] = a & b & lcg.next();
		tile_data.visible[2] = 0;
		tile_data.visible_by_recon = 0;
		for seen in &mut tile_data.seen_overlays {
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
	cx.gs.tutorial.active = 0;
	let screen = cx.ui.windows.part_mut::<Console>(cx.ui.console.id);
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
		.jgl_buffer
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
fn map_draws_expected_pixels() {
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
	load_civ3_color_tables(cx, &mut tables, &path);
	cx.gs.scenario.explosion_palette = tables;
	let mut surface = std::mem::take(&mut cx.gs.scenario.map.renderer.surface);
	surface.init(cx, 1024, 768, 0x10, 1, 0);
	let renderer = &mut cx.gs.scenario.map.renderer;
	renderer.surface = surface;
	renderer.area_left = 0;
	renderer.area_top = 0;
	renderer.area_right = 1024;
	renderer.area_bottom = 768;
	init_painter(renderer, Some(TheMap));
	renderer.city = None;
	load_sprites(cx);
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
			base_paint_world(cx, player, own, None);
			draw_fog_of_war(cx, player, own, None);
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
		paint_tile(cx, 1, 0x80, 0x37, own, 21, 19);
		paint_tile(cx, 2, 0x200, 0x137, own, 0, 39);
	});
	assert_eq!(digest(cx, 1024, 768), 0x8a08_efb1_3e45_f409);
	civ3_game::testing::assert_expected(
		"points_expected.txt",
		&points(cx),
		include_str!("points_expected.txt"),
	);
}

/// The main screen's points of tiles on and off the map, for three views
/// (left, right, top, bottom, scroll x and y) of each zoom.
fn points(cx: &mut UiCx<'_>) -> String {
	let mut out = String::new();
	let id = cx.ui.console.id;
	for (view, v) in [
		[10, 28, 8, 32, 0x123, 0x45],
		[35, 5, 0, 20, 0x2f1, 0x7],
		[0, 18, 30, 39, 0, 0x30],
	]
	.into_iter()
	.enumerate()
	{
		let screen = cx.ui.windows.part_mut::<Console>(id);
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
					let (sx, sy) = Console::tile_to_point(cx, id, x, y);
					writeln!(
						out,
						"view={view} zoomed={zoomed} tile={x},{y} point={sx},{sy}"
					)
					.unwrap();
				}
			}
		}
	}
	out
}

struct ExpectedUnits {
	visibility: &'static str,
	selection: &'static str,
	collection: &'static str,
	frames: &'static str,
	pixels: u64,
}

/// Draws two views (player, zoomed out, grid, tile bounds, and scroll) of
/// every map layer except cities plus fog on committed saves (with destroyed-
/// city sprites cleared since interface art is not loaded), checking pixel
/// digests and independently readable unit-query outputs.
#[test]
fn saved_maps_draw_expected_pixels() {
	let Some(install) = std::env::var_os("CIV3_DIR") else {
		return;
	};
	let install = std::fs::canonicalize(install).unwrap();
	let saves = std::path::Path::new(env!("CARGO_MANIFEST_DIR")).join("../../saves");
	let views = [
		(1, 0, 1, [20, 38, 20, 44, 0x523, 0x345]),
		(2, 1, 0, [0, 36, 0, 48, 0x40, 0x2]),
	];
	// Each save's view pixel digests and independent unit-query expectations.
	for (file, expected, units) in [
		(
			"benchmark_civ3complete.SAV",
			[0x6526_10b3_0939_e235u64, 0xce2b_9685_0bc6_d4e4],
			ExpectedUnits {
				visibility: include_str!("benchmark_unit_visibility_expected.txt"),
				selection: include_str!("benchmark_unit_selection_expected.txt"),
				collection: include_str!("benchmark_animator_collection_expected.txt"),
				frames: include_str!("benchmark_frame_rectangles_expected.txt"),
				pixels: 0xa272_9697_fbe6_d3a3,
			},
		),
		(
			"huns_fall_of_rome_battles.SAV",
			[0xc3e8_33b5_5ee4_e32e, 0xef43_8bdd_ff69_a698],
			ExpectedUnits {
				visibility: include_str!("huns_unit_visibility_expected.txt"),
				selection: include_str!("huns_unit_selection_expected.txt"),
				collection: include_str!("huns_animator_collection_expected.txt"),
				frames: include_str!("huns_frame_rectangles_expected.txt"),
				pixels: 0x2cd0_3810_a0a4_680e,
			},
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
		init_painter(renderer, Some(TheMap));
		renderer.city = None;
		load_sprites(cx);
		for ((player, zoomed, grid, v), expected) in views.into_iter().zip(expected) {
			cx.gs.scenario.map_zoomed = zoomed;
			cx.gs.game.debug_bits = 0;
			cx.gs.scenario.map.renderer.grid = grid;
			let screen = cx.ui.windows.part_mut::<Console>(cx.ui.console.id);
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
					delegate_paint(cx, player, -1, -1, own, None, -1, -1, layers);
				}
				draw_fog_of_war(cx, player, own, None);
			});
			let got = digest(cx, 1024, 768);
			assert_eq!(got, expected, "{file}, player {player}: {got:#018x}");
		}
		let UnitResults {
			visibility,
			selection,
			collection,
			frames,
			pixels,
		} = unit_results(cx);
		for (category, actual, expected) in [
			("unit visibility", visibility, units.visibility),
			("unit selection", selection, units.selection),
			("animator collection", collection, units.collection),
			("frame rectangles", frames, units.frames),
		] {
			civ3_game::testing::assert_expected(&format!("{file}: {category}"), &actual, expected);
		}
		assert_eq!(pixels, units.pixels, "{file}: unit rendering");
	}
}

struct UnitResults {
	visibility: String,
	selection: String,
	collection: String,
	frames: String,
	pixels: u64,
}

/// Records unit visibility (`unit_seen_by`), tile unit selection for player 1
/// with no unit selected (`Console::unit_at`), animator unit collection
/// (`ConsoleRender::update_visible_units`), and frame rectangles (`unit_dirty_rect`) as
/// independent labeled outputs. Unit rendering (`unit_draw`) keeps its pixel
/// digest.
fn unit_results(cx: &mut UiCx<'_>) -> UnitResults {
	use civ3_engine::animation::Animation;
	use civ3_game::biq::unit_type::UnitPrototype;
	use civ3_game::engine::graphics::unit_art::AnimationAt;
	use civ3_game::unit::Unit;

	use crate::animator_state::ConsoleRender;
	use crate::engine::form::{GraphicWindow, SurfaceAt};
	use crate::engine::graphics::animation_step::AnimationStep;
	use crate::map::animator::{animator, unit_seen_by};
	use crate::map::unit_draw::{unit_dirty_rect, unit_draw};

	let mut visibility = String::new();
	for id in 0..=cx.gs.unit_list.last {
		let Some(unit_ref) = civ3_game::state::find_unit(cx.gs, id) else {
			continue;
		};
		for p in 0..8 {
			let seen = unit_seen_by(cx.gs, unit_ref, p, -1, -1);
			writeln!(visibility, "unit={id} player={p} seen={seen}").unwrap();
		}
	}
	let id = cx.ui.console.id;
	cx.ui.windows.part_mut::<Console>(id).screen_player = 1;
	let (width, height) = (cx.gs.scenario.map.width, cx.gs.scenario.map.height);
	let mut selection = String::from("player=1\n");
	for y in 0..height {
		for x in 0..width {
			if (x + y) & 1 != 0 {
				continue;
			}
			let unit_ref = Console::unit_at(cx, id, x, y, None);
			let selected = unit_ref.map_or(-1, |u| cx.gs.units[u].id);
			writeln!(selection, "tile={x},{y} unit={selected}").unwrap();
		}
	}

	let screen = cx.ui.windows.part_mut::<Console>(id);
	screen.screen_tile_left = 0;
	screen.screen_tile_right = width;
	screen.screen_tile_top = 0;
	screen.screen_tile_bottom = height - 1;
	ConsoleRender::update_visible_units(cx);
	let a = animator(cx.ui);
	let mut collection = String::new();
	writeln!(collection, "timer_count={}", a.timer_count).unwrap();
	for (timer, timer_unit) in a.timers[..a.timer_count as usize].iter().enumerate() {
		let u = timer_unit.expect("a gathered unit");
		writeln!(collection, "timer={timer} unit={}", cx.gs.units[u].id).unwrap();
	}

	// Draw gathered units zoomed in, then zoomed out, on a 7x5 grid over a
	// black surface without selection ovals (whose sprites are not loaded).
	// Every second unit is framed only when alone on its tile, avoiding
	// `Console::hides_unit` stack counts.
	cx.gs.game.preferences &= !0x800;
	let screen = SurfaceAt::Form(id);
	if cx
		.ui
		.windows
		.part::<GraphicWindow>(id)
		.surface
		.jgl_buffer
		.is_none()
	{
		cx.engine(|calls, ui| {
			let surface = &mut ui.windows.part_mut::<GraphicWindow>(id).surface;
			surface.init(calls, 1024, 768, 0x10, 1, 0)
		});
	}
	cx.with_surface(screen, |calls, s| s.clear(calls.es(), 0x8000_0000));
	let mut frames = String::new();
	with_own_surface(cx, |cx, own| {
		cx.with_surface(own, |calls, s| s.clear(calls.es(), 0x8000_0000));
		for zoomed in 0..2u8 {
			cx.gs.scenario.map_zoomed = zoomed;
			for k in 0..animator(cx.ui).timer_count {
				let u = animator(cx.ui).timers[k as usize].expect("a gathered unit");
				let unit = cx.gs.units[u].id;
				Animation::draw_init(cx, AnimationAt::Unit(u), 0, -1);
				if Unit::has_ability(cx.gs, u, UnitPrototype::ARMY as i32) {
					let top = cx.gs.units[u].army_top_defender;
					if let Some(top) = civ3_game::state::find_unit(cx.gs, top) {
						Animation::draw_init(cx, AnimationAt::Unit(top), 0, -1);
					}
				}
				let animation = &cx.gs.units[u].animation;
				if animation.holds_art == 0 {
					writeln!(frames, "zoomed={zoomed} timer={k} unit={unit} rect=none").unwrap();
					continue;
				}
				let (ax, ay) = if zoomed != 0 {
					(
						animation.status.current_x / 2,
						animation.status.current_y / 2,
					)
				} else {
					(animation.status.current_x, animation.status.current_y)
				};
				let vx = ax - (128 + 128 * (k % 7));
				let vy = ay - (96 + 128 * (k / 7 % 5));
				let r = unit_dirty_rect(cx, u, vx, vy);
				writeln!(
					frames,
					"zoomed={zoomed} timer={k} unit={unit} left={} top={} right={} bottom={}",
					r.left, r.top, r.right, r.bottom
				)
				.unwrap();
				let (x, y) = (cx.gs.units[u].x, cx.gs.units[u].y);
				let alone = !(0..=cx.gs.unit_list.last).any(|id| {
					civ3_game::state::find_unit(cx.gs, id)
						.is_some_and(|o| o != u && cx.gs.units[o].x == x && cx.gs.units[o].y == y)
				});
				unit_draw(cx, u, own, vx, vy, k & 1 == 1 && alone);
			}
		}
	});
	UnitResults {
		visibility,
		selection,
		collection,
		frames,
		pixels: digest(cx, 1024, 768),
	}
}

#[test]
fn unit_at_prefers_fighting_unit_over_selected_and_group_move_hiding() {
	use civ3_game::biq::experience::ExperienceLevel;
	use civ3_game::biq::unit_type::UnitPrototype;
	use civ3_game::interface::Interface;
	use civ3_game::testing::headless::Headless;
	use civ3_game::unit::{TileUnitSlot, Unit};

	let mut es = Box::new(EngineState::new());
	let mut gs = GameState::new(&mut es);
	let mut ui = Box::new(InterfaceState::new(&mut es));
	let cx = &mut UiCx::new(&mut gs, &mut es, &mut ui);
	make_world(cx);

	let ut = UnitPrototype {
		unit_class: UnitPrototype::LAND,
		attack: 4,
		defence: 3,
		..UnitPrototype::default()
	};
	cx.gs.scenario.unit_types = Some(vec![ut]);
	let exp = ExperienceLevel {
		base_hit_points: 4,
		..ExperienceLevel::default()
	};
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
		let unit_ref = cx.gs.units.insert(Unit::default());
		cx.gs.units[unit_ref] = Unit::new(cx.es, unit_ref);
		let unit = &mut cx.gs.units[unit_ref];
		unit.id = id;
		unit.r#type = 0;
		unit.owner = 1;
		unit.x = tx;
		unit.y = ty;
		unit.container = -1;
		unit.protected_unit_id = -1;
		cx.gs
			.unit_list
			.put(&mut cx.gs.deferred_deletions, id, unit_ref);
		Unit::enter(cx.gs, unit_ref, tile);
		unit_ref
	};
	// `Unit::enter` prepends onto the tile chain, so `first` sits ahead of `second`.
	let second = add_unit(cx, 0);
	let first = add_unit(cx, 1);

	let main = cx.ui.console.id;
	let console = cx.ui.windows.part_mut::<Console>(main);
	console.screen_player = 1;
	console.current_unit_holder.current_unit = Some(first);

	let mut headless = Headless::default();
	headless.set_screen_player(1);
	headless.current_unit = Some(first);

	// Idle stack: the selected unit is shown.
	assert_eq!(Console::unit_at(cx, main, tx, ty, None), Some(first));
	assert_eq!(headless.unit_at(cx.gs, tx, ty, None), Some(first));

	// Outside a shown battle, original selection order is preserved.
	cx.gs.units[second].animating_action = 1;
	assert_eq!(Console::unit_at(cx, main, tx, ty, None), Some(first));
	assert_eq!(headless.unit_at(cx.gs, tx, ty, None), Some(first));

	// During a shown battle, a later unit in the stack fighting must override the idle selected unit.
	cx.ui.windows.part_mut::<Console>(main).render.battle_shown = 1;
	headless.animator.battle_shown = 1;
	assert_eq!(Console::unit_at(cx, main, tx, ty, None), Some(second));
	assert_eq!(headless.unit_at(cx.gs, tx, ty, None), Some(second));
	// Excluding the fighting unit still yields the idle selected unit underneath.
	assert_eq!(
		Console::unit_at(cx, main, tx, ty, Some(second)),
		Some(first)
	);
	assert_eq!(headless.unit_at(cx.gs, tx, ty, Some(second)), Some(first));

	// Attack animation kind alone also overrides the idle selected unit during a battle.
	cx.gs.units[second].animating_action = 0;
	cx.gs.units[second].animation.status.current_animation = 3;
	assert_eq!(Console::unit_at(cx, main, tx, ty, None), Some(second));
	assert_eq!(headless.unit_at(cx.gs, tx, ty, None), Some(second));
	cx.gs.units[second].animation.status.current_animation = 1;

	// Multi-tile stack_move chain: idle leader with protectors is hidden behind the tail,
	// but shown once it enters combat during a shown battle.
	cx.gs.units[first].stack_move = 1;
	cx.gs.units[second].stack_move = 1;
	let first_id = cx.gs.units[first].id;
	Unit::set_protected_unit(&mut cx.rules(), second, first_id);
	assert!(cx.gs.units[first].has_protectors());
	assert_eq!(Console::unit_at(cx, main, tx, ty, None), Some(second));
	assert_eq!(headless.unit_at(cx.gs, tx, ty, None), Some(second));

	cx.gs.units[first].animating_action = 1;
	assert_eq!(Console::unit_at(cx, main, tx, ty, None), Some(first));
	assert_eq!(headless.unit_at(cx.gs, tx, ty, None), Some(first));
}
