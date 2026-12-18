//! Checks main-screen tile projection, scrolling, visibility, targeting, city
//! cycling, message log jumps, and dragged goto path costs on committed saves
//! against labeled expected output. Large boolean sweeps use one row per line,
//! with one character per tile. Cases require install assets and skip without
//! `CIV3_DIR`.

use std::fmt::Write as _;

use civ3_game::map::Civ3World;
use civ3_game::state::find_unit;
use civ3_game::unit::UnitRef;

use crate::main::main_screen_mouse::player_has_explored_tile;
use crate::main_screen::{Console, GameInterface};
use crate::state::{InterfaceState, UiCx};

/// A view: the screen's tiles (left, right, top, bottom) and its scroll.
const VIEWS: [[i32; 6]; 3] = [
	[20, 38, 20, 44, 0x523, 0x345],
	[0, 36, 0, 48, 0x40, 0x2],
	[90, 8, 70, 4, 0x1700, 0x900],
];

fn set_view(cx: &mut UiCx<'_>, v: [i32; 6]) {
	let screen = screen_mut(cx);
	screen.screen_tile_left = v[0];
	screen.screen_tile_right = v[1];
	screen.screen_tile_top = v[2];
	screen.screen_tile_bottom = v[3];
	screen.scroll_x = v[4];
	screen.scroll_y = v[5];
}

fn set_area(cx: &mut UiCx<'_>, area: [i32; 4]) {
	let renderer = &mut cx.gs.scenario.map.renderer;
	renderer.area_left = area[0];
	renderer.area_top = area[1];
	renderer.area_right = area[2];
	renderer.area_bottom = area[3];
}

fn screen_mut<'a>(cx: &'a mut UiCx<'_>) -> &'a mut Console {
	cx.ui.windows.part_mut::<Console>(cx.ui.console.id)
}

fn units_of(cx: &UiCx<'_>, player: i32, most: usize) -> Vec<UnitRef> {
	(0..=cx.gs.unit_list.last)
		.filter_map(|id| find_unit(cx.gs, id))
		.filter(|&u| cx.gs.units[u].owner == player)
		.take(most)
		.collect()
}

fn bit(value: bool) -> char {
	if value { '1' } else { '0' }
}

/// Tile visibility at three margins, point-to-tile projection, and tile sizes
/// at every scroll speed, for three views and both zoom levels.
fn tile_projection(cx: &mut UiCx<'_>) -> String {
	let mut out = String::new();
	let id = cx.ui.console.id;
	let (width, height) = {
		let map = &cx.gs.scenario.map;
		(map.width, map.height)
	};
	cx.gs.game.debug_bits = 0;
	let screen = screen_mut(cx);
	screen.current_unit_holder.current_unit = None;
	screen.mode = 0;
	screen.invalid_target_cursor = 0;
	set_area(cx, [0, 0, 1024, 768]);

	for (view, v) in VIEWS.into_iter().enumerate() {
		set_view(cx, v);
		for zoomed in 0..2 {
			cx.gs.scenario.map_zoomed = zoomed;
			let console = cx.ui.windows.part::<Console>(id);
			for y in -3..height + 3 {
				let mut rows = [
					String::with_capacity((width + 6) as usize),
					String::with_capacity((width + 6) as usize),
					String::with_capacity((width + 6) as usize),
				];
				for x in -3..width + 3 {
					let values = [
						console.tile_on_screen(cx.gs, x, y, 0, 0),
						console.tile_on_screen(cx.gs, x, y, 4, 6),
						console.tile_on_screen(cx.gs, x, y, 5, 7),
					];
					for (row, value) in rows.iter_mut().zip(values) {
						row.push(bit(value));
					}
				}
				for ((margin_x, margin_y), row) in [(0, 0), (4, 6), (5, 7)].into_iter().zip(rows) {
					writeln!(
						out,
						"view={view} zoomed={zoomed} margin={margin_x},{margin_y} y={y} x=-3..={} on_screen={row}",
						width + 2
					)
					.unwrap();
				}
			}
			for sy in (-64..800).step_by(29) {
				for sx in (-64..1100).step_by(37) {
					let (tx, ty, on_map) = Console::pixel_to_tile(cx, id, sx, sy);
					writeln!(
						out,
						"view={view} zoomed={zoomed} point={sx},{sy} tile={tx},{ty} on_map={on_map}"
					)
					.unwrap();
				}
			}
			for speed in -1..4 {
				screen_mut(cx).scroll_speed = speed;
				let (w, h) = Console::tile_size(cx, id);
				let scroll_speed = screen_mut(cx).scroll_speed;
				writeln!(
					out,
					"view={view} zoomed={zoomed} speed={speed} tile_size={w},{h} scroll_speed={scroll_speed}"
				)
				.unwrap();
			}
		}
	}
	out
}

/// Pixel scrolling, tile centering, and mouse-wheel scrolling across two map
/// areas and both zoom levels.
fn scrolling(cx: &mut UiCx<'_>) -> String {
	let mut out = String::new();
	let id = cx.ui.console.id;
	let (width, height) = {
		let map = &cx.gs.scenario.map;
		(map.width, map.height)
	};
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
				screen_mut(cx).render.map_redraw = 0;
				Console::set_scroll_position(cx, id, p[0], p[1], p[2] as u8);
				let screen = screen_mut(cx);
				writeln!(
					out,
					"area={},{},{},{} zoomed={} scroll_to={},{} force={} scroll={},{} tiles={},{},{},{} redraw={}",
					area[0],
					area[1],
					area[2],
					area[3],
					zoomed,
					p[0],
					p[1],
					p[2],
					screen.scroll_x,
					screen.scroll_y,
					screen.screen_tile_left,
					screen.screen_tile_right,
					screen.screen_tile_top,
					screen.screen_tile_bottom,
					screen.render.map_redraw
				)
				.unwrap();
			}
			for y in (-2..height + 2).step_by(7) {
				for x in (-3..width + 3).step_by(5) {
					let force = (x + y) & 1;
					Console::center_on(cx, id, x, y, force, 0);
					let screen = screen_mut(cx);
					writeln!(
						out,
						"area={},{},{},{} zoomed={} center={x},{y} force={force} scroll={},{} left={} bottom={}",
						area[0],
						area[1],
						area[2],
						area[3],
						zoomed,
						screen.scroll_x,
						screen.scroll_y,
						screen.screen_tile_left,
						screen.screen_tile_bottom
					)
					.unwrap();
				}
			}
			for delta in [-360, -120, 120, 240] {
				screen_mut(cx).scroll_speed = 1;
				Console::wheel(cx, id, delta);
				let screen = screen_mut(cx);
				writeln!(
					out,
					"area={},{},{},{} zoomed={} wheel={delta} scroll={},{}",
					area[0], area[1], area[2], area[3], zoomed, screen.scroll_x, screen.scroll_y
				)
				.unwrap();
			}
		}
	}
	set_area(cx, [0, 0, 1024, 768]);
	cx.gs.scenario.map_zoomed = 0;
	out
}

/// Unit hiding and watching for players 1 through 8, leaders sitting out, and
/// every map tile's explored state for those players.
fn visibility(cx: &mut UiCx<'_>) -> String {
	let mut out = String::new();
	let id = cx.ui.console.id;
	let (width, height) = {
		let map = &cx.gs.scenario.map;
		(map.width, map.height)
	};
	for p in 1..9 {
		screen_mut(cx).screen_player = p;
		for unit_id in 0..=cx.gs.unit_list.last {
			let Some(unit) = find_unit(cx.gs, unit_id) else {
				continue;
			};
			let hidden = Console::hides_unit(cx, id, unit);
			let (x, y) = (cx.gs.units[unit].x, cx.gs.units[unit].y);
			let console = cx.ui.windows.part::<Console>(id);
			let watched_here = console.watches_unit_at(cx.gs, x, y, unit);
			let watched_x_plus_2 = console.watches_unit_at(cx.gs, x + 2, y, unit);
			writeln!(
				out,
				"player={p} unit={unit_id} at={x},{y} hidden={hidden} watched_here={watched_here} watched_x_plus_2={watched_x_plus_2}"
			)
			.unwrap();
		}
	}
	for p in 0..32 {
		writeln!(
			out,
			"player={p} sits_out={}",
			Console::player_sits_out(cx, p)
		)
		.unwrap();
	}
	for p in 1..9 {
		for y in 0..height {
			let mut row = String::with_capacity(width as usize);
			for x in 0..width {
				row.push(bit(player_has_explored_tile(cx.gs, p as u32, x as u32, y)));
			}
			writeln!(out, "player={p} y={y} x=0..={} explored={row}", width - 1).unwrap();
		}
	}
	out
}

/// Mode targets and the resulting goto indicator around the first 24 units of
/// player 1, for every selected mode and target range.
fn targets(cx: &mut UiCx<'_>) -> String {
	let mut out = String::new();
	let id = cx.ui.console.id;
	screen_mut(cx).screen_player = 1;
	set_view(cx, VIEWS[0]);
	for unit in units_of(cx, 1, 24) {
		screen_mut(cx).current_unit_holder.current_unit = Some(unit);
		let (ux, uy) = (cx.gs.units[unit].x, cx.gs.units[unit].y);
		for mode in [0, 4, 6, 7, 8, 0xa, 0xb, 0xc, 0xf, 0x10, 0x11, 0x13, 0x14] {
			screen_mut(cx).mode = mode;
			for range in [-1, 3] {
				screen_mut(cx).mode_range = range;
				for dy in -4..=4 {
					let mut target_row = String::with_capacity(9);
					let mut goto_row = String::with_capacity(9);
					let mut target_y = 0;
					for dx in -4..=4 {
						let map = &cx.gs.scenario.map;
						let (x, y) = (
							map.wrap_x(cx.gs.units[unit].x + dx),
							map.wrap_y(cx.gs.units[unit].y + dy),
						);
						target_y = y;
						target_row.push(bit(Console::mode_target(cx, id, x, y)));
						write!(goto_row, "{}", screen_mut(cx).goto_shown).unwrap();
					}
					writeln!(
						out,
						"unit={} origin={ux},{uy} mode={mode:#x} range={range} dy={dy} target_y={target_y} dx=-4..=4 targets={target_row} goto_shown={goto_row}",
						unit.index()
					)
					.unwrap();
				}
			}
		}
	}
	let screen = screen_mut(cx);
	screen.current_unit_holder.current_unit = None;
	screen.mode = 0;
	screen.mode_range = -1;
	out
}

/// Forward and backward city cycling, with and without the city filter.
fn city_cycling(cx: &mut UiCx<'_>) -> String {
	let mut out = String::new();
	let id = cx.ui.console.id;
	for p in 1..5 {
		screen_mut(cx).screen_player = p;
		for way in 0..4 {
			cx.ui.zoom_city = -1;
			set_view(cx, VIEWS[way % 3]);
			for step in 0..9 {
				let (back, filter) = ((way & 1) as u32, (way >> 1) as i32);
				Console::zoom_key(cx, id, back, filter);
				let city = cx.ui.zoom_city;
				let screen = screen_mut(cx);
				writeln!(
					out,
					"player={p} way={way} back={back} filter={filter} step={step} city={city} scroll={},{}",
					screen.scroll_x, screen.scroll_y
				)
				.unwrap();
			}
		}
	}
	out
}

/// Message ring-buffer contents and positions after sixteen additions, then
/// fifteen jumps through those positions.
fn message_logs(cx: &mut UiCx<'_>) -> String {
	let mut out = String::new();
	let (width, height) = {
		let map = &cx.gs.scenario.map;
		(map.width, map.height)
	};
	let gui = cx.ui.game_interface();
	{
		let interface = cx.ui.windows.part_mut::<GameInterface>(gui);
		for message in &mut interface.messages {
			message.data_mut()[0] = 0;
		}
		interface.message_x = [0; 12];
		interface.message_y = [0; 12];
		interface.message_from = [-1; 12];
		interface.next_message = 0;
		interface.jump_at = 0;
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
		GameInterface::add_message(cx, gui, text, x, y);
	}
	let interface = cx.ui.windows.part::<GameInterface>(gui);
	for k in 0..13 {
		let message = &interface.messages[k];
		let trailing_nonzero: Vec<_> = message.data()[message.size()..]
			.iter()
			.enumerate()
			.filter(|(_, b)| **b != 0)
			.map(|(i, &b)| (i + message.size(), b))
			.collect();
		write!(
			out,
			"slot={k} text={message:?} trailing_nonzero={trailing_nonzero:?}"
		)
		.unwrap();
		if k < 12 {
			write!(
				out,
				" x={} y={} from={}",
				interface.message_x[k], interface.message_y[k], interface.message_from[k]
			)
			.unwrap();
		}
		out.push('\n');
	}
	writeln!(
		out,
		"next_message={} jump_at={}",
		interface.next_message, interface.jump_at
	)
	.unwrap();
	for jump in 0..15 {
		GameInterface::goto_next_event(cx, gui);
		let jump_at = cx.ui.windows.part::<GameInterface>(gui).jump_at;
		let screen = screen_mut(cx);
		writeln!(
			out,
			"jump={jump} jump_at={jump_at} scroll={},{}",
			screen.scroll_x, screen.scroll_y
		)
		.unwrap();
	}
	out
}

/// Dragged goto path costs around the first twelve units of player 1.
fn goto_costs(cx: &mut UiCx<'_>) -> String {
	let mut out = String::new();
	let id = cx.ui.console.id;
	screen_mut(cx).screen_player = 1;
	set_view(cx, VIEWS[0]);
	for unit in units_of(cx, 1, 12) {
		let (ux, uy) = (cx.gs.units[unit].x, cx.gs.units[unit].y);
		let screen = screen_mut(cx);
		screen.current_unit_holder.current_unit = Some(unit);
		screen.drag[0] = ux;
		screen.drag[1] = uy;
		for dy in (-6..=6).step_by(2) {
			for dx in (-8..=8).step_by(4) {
				let world: &Civ3World = &cx.gs.scenario.map;
				let (tx, ty) = (world.wrap_x(ux + dx), world.wrap_y(uy + dy));
				let cost = Console::draw_goto_path(cx, id, tx, ty);
				writeln!(
					out,
					"unit={} origin={ux},{uy} delta={dx},{dy} target={tx},{ty} cost={cost}",
					unit.index()
				)
				.unwrap();
			}
		}
	}
	screen_mut(cx).current_unit_holder.current_unit = None;
	out
}

struct Expected {
	tile_projection: &'static str,
	scrolling: &'static str,
	visibility: &'static str,
	targets: &'static str,
	city_cycling: &'static str,
	message_logs: &'static str,
	goto_costs: &'static str,
}

fn check_expected(file: &str, category: &str, got: String, expected: &str) {
	civ3_game::testing::assert_expected(&format!("{file}: {category}"), &got, expected);
}

#[test]
fn main_screen_on_saves() {
	let Some(install) = std::env::var_os("CIV3_DIR") else {
		return;
	};
	let install = std::fs::canonicalize(install).unwrap();
	let saves = std::path::Path::new(env!("CARGO_MANIFEST_DIR")).join("../../saves");
	for (file, expected) in [
		(
			"benchmark_civ3complete.SAV",
			Expected {
				tile_projection: include_str!(
					"expected/main_screen/benchmark_civ3complete/tile_projection.txt"
				),
				scrolling: include_str!(
					"expected/main_screen/benchmark_civ3complete/scrolling.txt"
				),
				visibility: include_str!(
					"expected/main_screen/benchmark_civ3complete/visibility.txt"
				),
				targets: include_str!("expected/main_screen/benchmark_civ3complete/targets.txt"),
				city_cycling: include_str!(
					"expected/main_screen/benchmark_civ3complete/city_cycling.txt"
				),
				message_logs: include_str!(
					"expected/main_screen/benchmark_civ3complete/message_logs.txt"
				),
				goto_costs: include_str!(
					"expected/main_screen/benchmark_civ3complete/goto_costs.txt"
				),
			},
		),
		(
			"huns_fall_of_rome_battles.SAV",
			Expected {
				tile_projection: include_str!(
					"expected/main_screen/huns_fall_of_rome_battles/tile_projection.txt"
				),
				scrolling: include_str!(
					"expected/main_screen/huns_fall_of_rome_battles/scrolling.txt"
				),
				visibility: include_str!(
					"expected/main_screen/huns_fall_of_rome_battles/visibility.txt"
				),
				targets: include_str!("expected/main_screen/huns_fall_of_rome_battles/targets.txt"),
				city_cycling: include_str!(
					"expected/main_screen/huns_fall_of_rome_battles/city_cycling.txt"
				),
				message_logs: include_str!(
					"expected/main_screen/huns_fall_of_rome_battles/message_logs.txt"
				),
				goto_costs: include_str!(
					"expected/main_screen/huns_fall_of_rome_battles/goto_costs.txt"
				),
			},
		),
		(
			"hotseat_vikings_3400bc.SAV",
			Expected {
				tile_projection: include_str!(
					"expected/main_screen/hotseat_vikings_3400bc/tile_projection.txt"
				),
				scrolling: include_str!(
					"expected/main_screen/hotseat_vikings_3400bc/scrolling.txt"
				),
				visibility: include_str!(
					"expected/main_screen/hotseat_vikings_3400bc/visibility.txt"
				),
				targets: include_str!("expected/main_screen/hotseat_vikings_3400bc/targets.txt"),
				city_cycling: include_str!(
					"expected/main_screen/hotseat_vikings_3400bc/city_cycling.txt"
				),
				message_logs: include_str!(
					"expected/main_screen/hotseat_vikings_3400bc/message_logs.txt"
				),
				goto_costs: include_str!(
					"expected/main_screen/hotseat_vikings_3400bc/goto_costs.txt"
				),
			},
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
		check_expected(
			file,
			"tile_projection",
			tile_projection(cx),
			expected.tile_projection,
		);
		check_expected(file, "scrolling", scrolling(cx), expected.scrolling);
		check_expected(file, "visibility", visibility(cx), expected.visibility);
		check_expected(file, "targets", targets(cx), expected.targets);
		check_expected(
			file,
			"city_cycling",
			city_cycling(cx),
			expected.city_cycling,
		);
		check_expected(
			file,
			"message_logs",
			message_logs(cx),
			expected.message_logs,
		);
		check_expected(file, "goto_costs", goto_costs(cx), expected.goto_costs);
	}
}
