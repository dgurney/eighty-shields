//! A tile's yields drawn as the city screen draws them: the icons of its
//! food, shields and commerce for a player, side by side or squeezed into
//! the tile.

use civ3_engine::flc::SpriteRef;
use civ3_game::map::Civ3World;
use civ3_game::state::find_city;

use crate::city::city_form_methods::{city_form, draw_sprite, form, sprite};
use crate::engine::form::SurfaceAt;
use crate::state::UiCx;

// The yields' icons, among the domestic advisor's: none, shields, commerce
// and food, and the three highlighted.
const NO_YIELD_ICON: u32 = 4;
const SHIELD_ICON: u32 = 12;
const COMMERCE_ICON: u32 = 13;
const FOOD_ICON: u32 = 14;
const HIGHLIGHTED: u32 = 7;

/// A domestic advisor's icon: the city screen's icons from its second
/// (`domestic_icons`).
fn yield_icon(cx: &UiCx<'_>, k: u32) -> SpriteRef {
	let screen = city_form(cx);
	form(cx, screen).icons[1 + k as usize].0
}

/// A tile's yields for `player` drawn at (sx, sy) of `surface`,
/// highlighted or not (0x005d7ff0). The map is the game's, which every
/// caller passes.
#[allow(clippy::too_many_arguments)]
pub fn draw_tile_yields(
	cx: &mut UiCx<'_>,
	surface: Option<SurfaceAt>,
	x: i32,
	y: i32,
	sx: i32,
	sy: i32,
	player: i32,
	highlight: bool,
) {
	// The city whose area the tile is in, of the game's map.
	let worker = |cx: &UiCx<'_>| {
		let map = &cx.gs.scenario.map;
		let index = (((map.width >> 1) as u32)
			.wrapping_mul(y as u32)
			.wrapping_add((x as u32 & 0xffff) >> 1)
			& 0xffff) as i32;
		let tile = map.tile(cx.gs, index);
		find_city(cx.gs, i32::from(cx.gs.tiles[tile].city_area))
	};
	// Each yield of the tile for the player, as the city that works it gets
	// it.
	let terrain = |cx: &UiCx<'_>| {
		let t = cx.gs.scenario.map.tile_xy(x, y);
		cx.gs.tiles[t].terrain_type()
	};
	let food = {
		let city = worker(cx);
		Civ3World::food_yield_at(cx.gs, x, y, player, 0, city)
	};
	let shields = {
		let city = worker(cx);
		Civ3World::shield_yield_at(cx.gs, x, y, terrain(cx), player, 0, city)
	};
	let commerce = {
		let city = worker(cx);
		Civ3World::commerce_yield_at(cx.gs, x, y, player, 0, city)
	};
	let total = food + shields + commerce;
	let (food_sprite, shield_sprite, commerce_sprite) = (
		yield_icon(cx, FOOD_ICON),
		yield_icon(cx, SHIELD_ICON),
		yield_icon(cx, COMMERCE_ICON),
	);
	let mut width = sprite(cx, yield_icon(cx, NO_YIELD_ICON)).width;
	if total != 0 {
		width = 0;
		// The icons' trimmed widths (the no-yield icon's is its cut one).
		if food > 0 {
			width = sprite(cx, food_sprite).trimmed_width * food;
		}
		if shields > 0 {
			width += sprite(cx, shield_sprite).trimmed_width * shields;
		}
		if commerce > 0 {
			width += sprite(cx, commerce_sprite).trimmed_width * commerce;
		}
	}
	let half = width >> 1;
	// Half a tile on the screen, zoomed out or not.
	let half_tile = |cx: &UiCx<'_>| {
		(if cx.gs.scenario.map.is_zoomed(cx.gs) {
			0x40
		} else {
			0x80
		}) >> 1
	};
	let mut at = sx
		- if half < half_tile(cx) - 5 {
			half
		} else {
			half_tile(cx) - 5
		};
	let top = sy - (sprite(cx, food_sprite).height >> 1);
	let draw = |cx: &mut UiCx<'_>, k: u32, px: i32| {
		let icon = yield_icon(cx, if highlight { k + HIGHLIGHTED } else { k });
		draw_sprite(cx, icon, surface, px as u32, top as u32);
	};
	let rows = [
		(FOOD_ICON, food),
		(SHIELD_ICON, shields),
		(COMMERCE_ICON, commerce),
	];
	if half_tile(cx) >= half {
		// Each icon at its origin, next to the last.
		for (k, n) in rows {
			let icon = yield_icon(cx, k);
			for _ in 0..n {
				at -= sprite(cx, icon).origin_x;
				draw(cx, k, at);
				let sprite_data = sprite(cx, icon);
				at += sprite_data.origin_x + sprite_data.trimmed_width;
			}
		}
	} else {
		// Squeezed into the tile less 10, overlapping by up to 16 a step.
		let room = (if cx.gs.scenario.map.is_zoomed(cx.gs) {
			0x40
		} else {
			0x80
		}) - 10;
		let mut step = 0x10;
		if total > 1 && total * 0x10 > room {
			step = (room - 0x10) / (total - 1);
			step = step.clamp(1, 0x10);
		}
		for (k, n) in rows {
			for _ in 0..n {
				draw(cx, k, at);
				at += step;
			}
		}
	}
	if total == 0 {
		let icon = yield_icon(cx, NO_YIELD_ICON);
		draw_sprite(cx, icon, surface, at as u32, top as u32);
	}
}
