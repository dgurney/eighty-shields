//! The go-to the mouse drags, its path drawn on the map from the unit to
//! the drag's tile, the tile's marker and the turns the go-to takes.

use civ3_base::FixedString;
use civ3_base::crt::strings::write_decimal;
use civ3_base::x86::divide_error;
use civ3_engine::animation::Animation;
use civ3_engine::pcx::{Buffer, BufferOwner};
use civ3_engine::regions::WindowId;
use civ3_game::biq::unit_type::UnitPrototype;
use civ3_game::map::map::neighbor_offset;
use civ3_game::path_manager::PathManager;
use civ3_game::unit::Unit;

use crate::controls::ui_styles::font_get;
use crate::engine::form::SurfaceAt;
use crate::engine::graphics::animation::AnimationPalette;
use crate::engine::graphics::animation_step::AnimationStep;
use crate::engine::text::text_alignment::SurfaceTextAlignment;
use crate::main_screen::Console;
use crate::map::animator::with_marker;
use crate::map::map_renderer::with_explosion_palette;
use crate::state::UiCx;

mod source_literals {
	pub const STR_PLUS: &[u8] = b"+";
}

/// The path's colour: red, RGB555's. The original asks `JGLSys::screen_mask`
/// (slot 0xb4) for it, which answers 0.
const PATH_COLOR: u32 = 0x8000_7c00;
/// Search flags for the path preview while dragging.
const PATH_FLAGS: u32 = 0x2001;
const LIKE_GO_TO: i32 = 0x12;

/// Half a tile's width and height on the screen, each asking the map
/// whether it is zoomed out.
fn half_width(cx: &UiCx<'_>) -> i32 {
	(if cx.gs.scenario.map.is_zoomed(cx.gs) {
		0x40
	} else {
		0x80
	}) / 2
}

fn half_height(cx: &UiCx<'_>) -> i32 {
	(if cx.gs.scenario.map.is_zoomed(cx.gs) {
		0x20
	} else {
		0x40
	}) / 2
}

fn screen<'a>(cx: &'a UiCx<'_>, id: WindowId) -> &'a Console {
	cx.ui.windows.part::<Console>(id)
}

/// A line on the turn window's surface from (x1, y1) to (x2, y2).
fn draw_line(cx: &mut UiCx<'_>, id: WindowId, x1: i32, y1: i32, x2: i32, y2: i32) {
	let turn = SurfaceAt::Form(screen(cx, id).turn_window.id);
	cx.with_surface(turn, |calls, s| {
		s.line(
			BufferOwner::es(calls),
			x1 as u32,
			y1 as u32,
			x2 as u32,
			y2 as u32,
			PATH_COLOR,
		);
	});
}

/// A line on the turn window's surface between the middles of two points'
/// tiles, (x1, y1)'s and (x2, y2)'s.
fn draw_step(cx: &mut UiCx<'_>, id: WindowId, x1: i32, y1: i32, x2: i32, y2: i32) {
	let (hw, hh) = (half_width(cx), half_height(cx));
	draw_line(cx, id, x1 + hw, y1 + hh, x2 + hw, y2 + hh);
}

impl Console {
	/// Its path from the selected unit's tile to (to_x, to_y) drawn on the
	/// turn window's surface, returning its cost, or -1 for none
	/// (0x004e4290). Back from the drag's tile, a step's line where either
	/// tile is on the screen, until the unit's tile. At a tile without a
	/// step back, which a search that found the path never leaves (the
	/// path search's walk back), a line from the unit's tile to it ends the
	/// path.
	pub fn draw_goto_path(cx: &mut UiCx<'_>, id: WindowId, to_x: i32, to_y: i32) -> i32 {
		let mut cost = -1;
		let screen_data = screen(cx, id);
		if to_x == screen_data.drag[0] && to_y == screen_data.drag[1] {
			return -1;
		}
		let Some(current) = screen_data.current_unit_holder.current_unit else {
			return -1;
		};
		let (from_x, from_y, player) = (
			screen_data.drag[0],
			screen_data.drag[1],
			screen_data.screen_player,
		);
		let first = PathManager::compute_path(
			&mut cx.rules(),
			from_x,
			from_y,
			to_x,
			to_y,
			Some(current),
			player,
			PATH_FLAGS,
			Some(&mut cost),
		);
		if first <= 0 {
			return cost;
		}
		let (mut x, mut y) = (to_x, to_y);
		loop {
			let step = cx.gs.path_manager.next_direction(x, y, 1);
			if step <= 0 {
				let (from_x, from_y) = (screen(cx, id).drag[0], screen(cx, id).drag[1]);
				let (px1, py1) = Console::tile_to_point(cx, id, from_x, from_y);
				let (px2, py2) = Console::tile_to_point(cx, id, x, y);
				draw_step(cx, id, px1, py1, px2, py2);
				return cost;
			}
			let (dx, dy) = neighbor_offset(step);
			let map = &cx.gs.scenario.map;
			let (nx, ny) = (map.wrap_x(x + dx), map.wrap_y(y + dy));
			let screen_data = screen(cx, id);
			if screen_data.tile_on_screen(cx.gs, x, y, 0, 0)
				|| screen_data.tile_on_screen(cx.gs, nx, ny, 0, 0)
			{
				let (px1, py1) = Console::tile_to_point(cx, id, x, y);
				let (px2, py2) = Console::tile_to_point(cx, id, nx, ny);
				draw_step(cx, id, px1, py1, px2, py2);
			}
			(x, y) = (nx, ny);
			let screen_data = screen(cx, id);
			if nx == screen_data.drag[0] && ny == screen_data.drag[1] {
				return cost;
			}
		}
	}

	/// The animated marker of the screen's player's colours, centred on
	/// (x, y), shaded onto the screen from the turn window's surface; half
	/// as large zoomed out (0x004e45e0).
	pub fn draw_goto_cursor(cx: &mut UiCx<'_>, x: i32, y: i32) {
		let main = cx.ui.console.id;
		let player = screen(cx, main).screen_player;
		let palette = {
			let marker = &cx.ui.windows.part::<Console>(main).render.marker;
			Animation::player_palette(cx.gs, cx.es, marker, player)
		};
		with_marker(cx, |cx, marker| {
			Animation::draw_init(cx, marker, 5, 1);
		});
		let under = SurfaceAt::Form(main);
		let onto = SurfaceAt::Form(screen(cx, main).turn_window.id);
		let zoomed = cx.gs.scenario.map_zoomed != 0;
		let mut marker = std::mem::take(&mut cx.ui.windows.part_mut::<Console>(main).render.marker);
		with_explosion_palette(cx, |cx, shades| {
			let sprite = marker
				.player
				.current_sprite()
				.expect("the marker's player has its FLC");
			let (height, width) = (sprite.height, sprite.width);
			cx.with_surfaces(under, onto, |calls, under, onto| {
				let es = calls.es();
				if !zoomed {
					sprite.draw_civ3_units(
						es,
						Some(under),
						Some(onto),
						(x - (width >> 1)) as u32,
						(y - (height >> 1)) as u32,
						shades,
						Some(palette),
					);
				} else {
					sprite.draw_civ3_units_scaled(
						es,
						Some(under),
						Some(onto),
						(x - (width >> 2)) as u32,
						(y - (height >> 2)) as u32,
						1,
						1,
						2,
						shades,
						Some(palette),
					);
				}
			});
		});
		cx.ui.windows.part_mut::<Console>(main).render.marker = marker;
	}

	/// The drag's path, the marker on its tile and the go-to's turns there
	/// (0x004e46c0): the map drawn anew where the drag reached another
	/// tile; the turns the cost less the moves left this turn, in whole
	/// turns of the unit's moves, and one, with "+" for the like units'
	/// go-to. The number's text is held in a buffer of its own.
	pub fn draw_goto(cx: &mut UiCx<'_>, id: WindowId) {
		let (to_x, to_y) = (screen(cx, id).drag[2], screen(cx, id).drag[3]);
		let cost = Console::draw_goto_path(cx, id, to_x, to_y);
		let (px, py) = Console::tile_to_point(cx, id, to_x, to_y);
		let (hw, hh) = (half_width(cx), half_height(cx));
		Console::draw_goto_cursor(cx, px + hw, py + hh);
		if cost < 0 {
			if let Some(phone) = &mut cx.ui.phone {
				phone.route_drawn(to_x, to_y, None);
			}
			return;
		}
		let screen_data = screen(cx, id);
		let (drag_x, drag_y) = (screen_data.drag[2], screen_data.drag[3]);
		let u = screen_data
			.current_unit_holder
			.current_unit
			.expect("the selected unit, whose path was drawn");
		if (cx.ui.goto_redrawn_x != drag_x || cx.ui.goto_redrawn_y != drag_y)
			&& Unit::can_perform_action(&mut cx.rules(), u, UnitPrototype::BUILD_CITY_ACTION)
		{
			cx.ui.goto_redrawn_x = drag_x;
			cx.ui.goto_redrawn_y = drag_y;
			cx.ui.windows.part_mut::<Console>(id).render.map_redraw = 1;
		}
		cx.es.temp_str.data_mut()[0] = 0;
		let turns = if cost > 0 {
			let used = cx.gs.units[u].moves_used;
			let left = Unit::max_move_points(cx.gs, u) - used;
			let now = left.clamp(0, 9999);
			let cost = Unit::max_move_points(cx.gs, u) + (cost - now) - 1;
			let moves = Unit::max_move_points(cx.gs, u);
			// An army without units under a road rate of 1 has none
			// (units::max_move_points), which the original divides by.
			if moves == 0 || (cost == i32::MIN && moves == -1) {
				divide_error("Console::draw_goto");
			}
			cost / moves + 1
		} else {
			0
		};
		if let Some(phone) = &mut cx.ui.phone {
			phone.route_drawn(to_x, to_y, Some(turns));
		}
		let mut digits = FixedString::<12>::new();
		write_decimal(digits.data_mut(), turns);
		cx.es.temp_str.append(digits.view());
		if screen(cx, id).mode == LIKE_GO_TO {
			cx.es.temp_str.append(source_literals::STR_PLUS);
		}
		let zoomed = cx.gs.scenario.map.is_zoomed(cx.gs);
		let (width, height) = if zoomed { (0x40, 0x20) } else { (0x80, 0x40) };
		let font = font_get(cx, 0x10, 1);
		let text = cx.es.temp_str.view().to_vec();
		let turn = SurfaceAt::Form(screen(cx, id).turn_window.id);
		Buffer::draw_text_area_with_font(
			cx,
			turn,
			font,
			&text,
			px as u32,
			py as u32,
			width,
			height,
			text.len() as i32,
		);
	}
}
