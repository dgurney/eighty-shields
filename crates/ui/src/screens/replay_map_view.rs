//! The replay's marks on its map view (`crate::map_view`), which its
//! drawing of a turn and its undoing of one call: a tile's territory
//! painted in a player's colour or cleared to grey, and a razed city's
//! mark. Each blends the view's terrain pixels with a colour into its
//! territory's surface, a channel at a time in RGB555: the originals ask
//! jgl's IsRGB565 (slot 0xb4) before each channel and the colour, which
//! answers 0 (jgl's SurfaceFormat), as MapView::tint_land does.

use civ3_engine::pcx::{SurfaceOwner, with_surface_pixels};
use civ3_engine::state::EngineState;
use civ3_jgl::surface::SurfaceRef as JglSurfaceRef;

use crate::engine::form::SurfaceAt;
use crate::map_view::{MapView, MapViewHolder};
use crate::state::UiCx;
use crate::windows::Held;

/// The grey a tile of no one's goes halfway to: RGB555's, as the originals
/// pick it for IsRGB565's 0 (0x800039e7 for RGB565).
const GREY: u32 = 0x8000_1ce7;

fn jgl_of(cx: &UiCx<'_>, surface: Held<civ3_engine::pcx::Surface>) -> Option<JglSurfaceRef> {
	cx.es.surfaces[surface.0].jgl_surface
}

/// The index of the view's record of the tile (tx, ty), as the originals
/// index the records: by the map's width, unchecked.
fn record(cx: &UiCx<'_>, tx: i32, ty: i32) -> usize {
	(cx.gs.scenario.map.width as u32)
		.wrapping_mul(ty as u32)
		.wrapping_add(tx as u32) as usize
}

/// The offset of the pixel at (x, y) of a jgl surface.
fn pixel_at(es: &mut EngineState, jgl: JglSurfaceRef, x: u32, y: u32) -> usize {
	es.jgl_state.surfaces[jgl]
		.pixel16(x as i32, y as i32)
		.expect("a map view's pixel is on its surfaces")
		.0 as usize
}

fn read16(es: &mut EngineState, jgl: JglSurfaceRef, at: usize) -> u32 {
	with_surface_pixels(&mut es.jgl_state, jgl, |pixels| {
		u32::from(u16::from_le_bytes([pixels[at], pixels[at + 1]]))
	})
	.expect("a map view's surface has its pixels")
}

fn write16(es: &mut EngineState, jgl: JglSurfaceRef, at: usize, value: u16) {
	with_surface_pixels(&mut es.jgl_state, jgl, |pixels| {
		pixels[at..at + 2].copy_from_slice(&value.to_le_bytes());
	})
	.expect("a map view's surface has its pixels");
}

/// A pixel's channels as the originals take them apart, each the top bits
/// of a byte.
struct Channels {
	red: u32,
	green: u32,
	blue: u32,
}

fn channels(pixel: u32) -> Channels {
	Channels {
		red: (pixel >> 7) & 0xf8,
		green: (pixel >> 2) & 0xf8,
		blue: (pixel << 3) & 0xff,
	}
}

fn pixel_of(red: u32, green: u32, blue: u32) -> u16 {
	(((((red & 0xff) >> 3) << 5 | (green & 0xff) >> 3) << 5) | (blue & 0xff) >> 3) as u16
}

/// The terrain's pixel blended toward `colour` into the territory's
/// pixel: three parts the colour to one the terrain's, or half each.
fn blend(
	es: &mut EngineState,
	from: (JglSurfaceRef, usize),
	to: (JglSurfaceRef, usize),
	colour: u32,
	three_to_one: bool,
) {
	let s = channels(read16(es, from.0, from.1));
	let k = channels(colour & 0xffff);
	let mix = |a: u32, b: u32| {
		if three_to_one {
			(a * 3 + b) >> 2
		} else {
			(a + b) >> 1
		}
	};
	let value = pixel_of(
		mix(k.red, s.red),
		mix(k.green, s.green),
		mix(k.blue, s.blue),
	);
	write16(es, to.0, to.1, value);
}

/// Each of the tile record's pixels whose map tile is land, blended from
/// the terrain's surface into the territory's.
fn blend_tile(
	cx: &mut UiCx<'_>,
	view: MapViewHolder,
	tx: i32,
	ty: i32,
	colour: u32,
	three_to_one: bool,
) {
	let t = record(cx, tx, ty);
	let (points, place, terrain, territory) = {
		let v = MapView::of(cx.ui, view);
		let tiles = v.tiles.as_ref().expect("a laid out view's records");
		let all = v.points.as_ref().expect("a laid out view's points");
		let record = &tiles[t];
		let points: Vec<_> = record
			.points
			.items
			.iter()
			.map(|&p| all[p as usize])
			.collect();
		(points, (record.x, record.y), v.terrain, v.territory)
	};
	let terrain = jgl_of(cx, terrain).expect("a map view's surfaces have their jgl surfaces");
	let territory = jgl_of(cx, territory).expect("a map view's surfaces have their jgl surfaces");
	for point in points {
		// A point is its pixel's x and y, a word each.
		let (x, y) = (u32::from(point.x), u32::from(point.y));
		let from = pixel_at(cx.es, terrain, x, y);
		let to = pixel_at(cx.es, territory, x, y);
		let map = &cx.gs.scenario.map;
		let index = ((map.width >> 1) as u32)
			.wrapping_mul(u32::from(place.1))
			.wrapping_add(u32::from(place.0) >> 1)
			& 0xffff;
		let tile = map.tile(cx.gs, index as i32);
		if cx.gs.tiles[tile].is_water() != 0 {
			continue;
		}
		blend(
			cx.es,
			(terrain, from),
			(territory, to),
			colour,
			three_to_one,
		);
	}
}

impl MapView {
	/// A tile's territory painted in `colour` over its land: three parts
	/// the colour to one the terrain's.
	pub fn paint_tile_territory(
		cx: &mut UiCx<'_>,
		view: MapViewHolder,
		tx: i32,
		ty: i32,
		colour: u32,
	) {
		blend_tile(cx, view, tx, ty, colour, true);
	}

	/// A tile's territory cleared over its land: halfway to grey.
	pub fn clear_tile_territory(cx: &mut UiCx<'_>, view: MapViewHolder, tx: i32, ty: i32) {
		blend_tile(cx, view, tx, ty, GREY, false);
	}

	/// A razed city's mark at the view's pixel of tile (tx, ty): its
	/// square's top left pixel blended halfway to grey on the territory's
	/// surface, as often as the original's loops count, and the square
	/// copied to the drawn surface where the territory shows. The colour is
	/// not read.
	pub fn mark_razed_city(cx: &mut UiCx<'_>, view: MapViewHolder, tx: i32, ty: i32, colour: u32) {
		let (mut tx, mut ty) = (tx, ty);
		let _ = colour;
		let v = MapView::of(cx.ui, view);
		let tile_pixels = v.tile_pixels;
		let r = (tile_pixels >> 2).clamp(1, 4);
		let t = record(cx, tx, ty);
		let (rx, ry) = {
			let record = &v.tiles.as_ref().expect("a laid out view's records")[t];
			(i32::from(record.x), i32::from(record.y))
		};
		let (width, height) = (v.width, v.height);
		let (terrain, territory, drawn, shown) = (v.terrain, v.territory, v.drawn, v.shown);
		let map = &cx.gs.scenario.map;
		let x = map.wrap_x(rx);
		let y = map.wrap_y(ry);
		// The record's place is on the map, which its wrap keeps, so the
		// original's test of it (map_in_bounds, 0x00579af7) always passes
		// and its path past the scaling, which would leave the place unset,
		// is left out: the lay-out gives every record its own x below the
		// map's width and y below its height (0x00578411, 0x00578428), as
		// for MapView::mark_city.
		let px = x * width / map.width;
		let py = y * height / (map.height - 1);
		let left = (tile_pixels >> 2) - r + px;
		let top = (tile_pixels >> 4) - r + py;
		let territory_jgl = jgl_of(cx, territory);
		let (surface_width, surface_height) = match territory_jgl {
			Some(jgl) => {
				let s = &cx.es.jgl_state.surfaces[jgl];
				(s.get_width() as i32, s.get_height() as i32)
			}
			None => (0, 0),
		};
		// The original's loops count up its arguments, the tile's place, to
		// the square's right and bottom, and blend only the square's top
		// left pixel, as often as the first row's count (0x00579b31 to
		// 0x00579dc7): the column's count is not reset for the next rows.
		while ty <= (tile_pixels >> 4) + py + r {
			while tx <= (tile_pixels >> 2) + px + r {
				tx += 1;
				if left <= 0 || top <= 0 {
					continue;
				}
				if left >= surface_width || top >= surface_height {
					continue;
				}
				let terrain_jgl =
					jgl_of(cx, terrain).expect("a map view's surfaces have their jgl surfaces");
				let territory_jgl = territory_jgl.expect("a surface of a size has its jgl surface");
				let from = pixel_at(cx.es, terrain_jgl, left as u32, top as u32);
				let to = pixel_at(cx.es, territory_jgl, left as u32, top as u32);
				blend(cx.es, (terrain_jgl, from), (territory_jgl, to), GREY, false);
			}
			ty += 1;
		}
		if shown != Some(territory.0) {
			return;
		}
		let side = (2 * r + 1) as u32;
		cx.with_surfaces(
			SurfaceAt::Engine(territory.0),
			SurfaceAt::Engine(drawn.0),
			|calls, from, to| {
				from.copy_same_area(calls.es(), Some(to), left as u32, top as u32, side, side);
			},
		);
	}
}
