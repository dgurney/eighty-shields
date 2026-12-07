//! The city site's border of the selected unit, once since the map was
//! last drawn anew.

use civ3_base::literals::source as literals;
use civ3_engine::regions::WindowId;
use civ3_game::map::Map;
use civ3_game::map::map::{neighbor_index_of_offset, neighbor_offset};
use civ3_game::player::Player;
use civ3_game::unit::Unit;

use crate::engine::form::SurfaceAt;
use crate::main_screen::MainScreen;
use crate::state::UiCx;

const BUILD_CITY: u32 = 0x20000002;

// Center tile + 8 inner ring + 12 outer ring.
const SITE_TILES: i32 = 21;
const NEAR_TILES: i32 = 9;

/// Negated sign of a non-zero offset (-v / |v|). The site's offsets past
/// the eight neighbours (9 to 20) lie off the diamond's corners, so neither
/// of theirs is 0.
fn away(v: i32) -> i32 {
	-(v / if v < 0 { -v } else { v })
}

/// The line object made ready to draw on the main screen's own surface
/// (LineRenderer::init).
pub(crate) fn lines_on(cx: &mut UiCx<'_>, surface: SurfaceAt) {
	cx.with_surface(surface, |calls, s| {
		let es = civ3_engine::pcx::SurfaceOwner::es(calls);
		let mut lines = std::mem::take(&mut es.opengl_renderer);
		lines.init(es, Some(s));
		es.opengl_renderer = lines;
	});
}

impl MainScreen {
	/// 0x004dd800: the site of a city that the selected unit (which can
	/// found one) would found, at the tile its drag ends on where the screen
	/// player has explored that tile, else at its own, its border's sides
	/// worked out anew where the unit or the tile changed, and drawn in the
	/// owner's colour at half opacity along the tiles' boundaries.
	pub fn draw_city_site(cx: &mut UiCx<'_>, id: WindowId) {
		let s = cx.ui.windows.part::<MainScreen>(id);
		if s.city_site_drawn != 0 {
			return;
		}
		let unit = s
			.current_unit_holder
			.current_unit
			.expect("the city site is of the selected unit");
		let (mut dx, mut dy) = (0, 0);
		let (mut point_x, mut point_y) = (0, 0);
		let (mut x, mut y) = (-1, -1);
		if Unit::can_perform_command(&mut cx.rules(), unit, BUILD_CITY) {
			let s = cx.ui.windows.part::<MainScreen>(id);
			let (tx, ty) = (s.drag[2], s.drag[3]);
			if !cx.gs.scenario.map.in_bounds(tx, ty) {
				y = cx.gs.units[unit].y;
				x = cx.gs.units[unit].x;
			} else {
				let viewer = s.screen_player;
				let t = cx.gs.scenario.map.tile_at(cx.gs, tx, ty);
				let seer = cx.gs.players[viewer as usize].id as u32;
				if cx.gs.tiles[t].explored & (1u32 << (seer & 31)) != 0 {
					y = s.drag[3];
					x = s.drag[2];
				}
			}
		}
		lines_on(cx, SurfaceAt::Form(id));
		let owner = cx.gs.units[unit].owner;
		let colour = Player::civ_color(&mut cx.rules(), owner);
		let lines = &mut cx.es.opengl_renderer;
		lines.set_color(colour);
		lines.set_line_width(2);
		lines.set_opacity(0x80);
		let (width, height) = (cx.gs.scenario.map.width, cx.gs.scenario.map.height);
		if x >= 0 && x < width && y >= 0 && y < height {
			let unit_id = cx.gs.units[unit].id;
			let s = cx.ui.windows.part::<MainScreen>(id);
			if s.site_unit != unit_id || s.site_x != x || s.site_y != y {
				let screen_player = s.screen_player;
				let s = cx.ui.windows.part_mut::<MainScreen>(id);
				s.site_unit = unit_id;
				s.site_x = x;
				s.site_y = y;
				s.site_sides = [[0; 4]; 21];
				if Map::city_site_blocked(cx.gs, x, y, screen_player, true) == 0 {
					let mut sides = [[0u8; 4]; 21];
					// True if the tile at neighbor index n would belong to the
					// founded city.
					let would_be = |cx: &UiCx<'_>,
					                n: i32,
					                tx: i32,
					                ty: i32,
					                claimant: i32,
					                dx: i32,
					                dy: i32| {
						if n < NEAR_TILES {
							return claimant == owner || claimant == 0;
						}
						if n >= SITE_TILES {
							return false;
						}
						let t = cx.gs.scenario.map.tile_at(cx.gs, tx, ty);
						if u32::from(cx.gs.tiles[t].get_territory()) & 0xff == owner as u32 {
							return true;
						}
						let hole = neighbor_index_of_offset(away(dx), away(dy), 9);
						Map::hole_owner(cx.gs, tx, ty, hole, owner) == owner
					};
					for k in 0..SITE_TILES {
						neighbor_offset(k, &mut dx, &mut dy);
						let map = &cx.gs.scenario.map;
						let nx = map.wrap_x(dx + x);
						let ny = map.wrap_y(dy + y);
						if !map.in_bounds(nx, ny) {
							continue;
						}
						if !would_be(cx, k, nx, ny, Map::claimant_at(cx.gs, nx, ny), dx, dy) {
							continue;
						}
						for j in 0..4 {
							let map = &cx.gs.scenario.map;
							let mx = map.wrap_x(literals::DIAGONAL_DX.get()[j] + nx);
							let my = map.wrap_y(literals::DIAGONAL_DY.get()[j] + ny);
							if !map.in_bounds(mx, my) {
								continue;
							}
							let claimant = Map::claimant_at(cx.gs, mx, my);
							let n = cx.gs.scenario.map.neighbor_index(x, y, mx, my, 0x31);
							neighbor_offset(n, &mut dx, &mut dy);
							if !would_be(cx, n, mx, my, claimant, dx, dy) {
								sides[k as usize][j] = 1;
							}
						}
					}
					cx.ui.windows.part_mut::<MainScreen>(id).site_sides = sides;
				}
			}
			// Draw border edges along tile boundaries (the original's unused
			// bounds tracking omitted).
			let wrap = |map: &Map, v: i32, size: i32, flag: u32| {
				if map.wrap_flags & flag == 0 {
					return v;
				}
				if v < 0 {
					v + size
				} else if v >= size {
					v - size
				} else {
					v
				}
			};
			for k in 0..SITE_TILES {
				neighbor_offset(k, &mut dx, &mut dy);
				let map = &cx.gs.scenario.map;
				let sx = wrap(map, dx + x, map.width, Map::WRAPS_X);
				let sy = wrap(map, dy + y, map.height, Map::WRAPS_Y);
				if !map.in_bounds(sx, sy) {
					continue;
				}
				for j in 0..4 {
					let (ox, oy) = (
						literals::DIAGONAL_DX.get()[j],
						literals::DIAGONAL_DY.get()[j],
					);
					let map = &cx.gs.scenario.map;
					if !map.in_bounds(
						wrap(map, ox + sx, map.width, Map::WRAPS_X),
						wrap(map, oy + sy, map.height, Map::WRAPS_Y),
					) {
						continue;
					}
					if cx.ui.windows.part::<MainScreen>(id).site_sides[k as usize][j] == 0 {
						continue;
					}
					let screen = cx.ui.main_screen.id;
					MainScreen::tile_to_point(cx, screen, sx, sy, &mut point_x, &mut point_y);
					let zoom = cx.gs.scenario.map.zoomed(cx.gs);
					let across = (if zoom { 0x40 } else { 0x80 }) >> 1;
					let down = (if zoom { 0x20 } else { 0x40 }) >> 1;
					let (px, py) = (point_x + across, point_y + down);
					cx.es
						.opengl_renderer
						.draw_line(ox * across + px, py, px, down * oy + py);
				}
			}
		}
		let s = cx.ui.windows.part_mut::<MainScreen>(id);
		s.city_site_drawn = 1;
		s.animator.present_all = 1;
	}
}
