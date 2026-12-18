//! The map views' tint of their land (0x00578c30), which their refresh
//! (MiniMap::update_territory) asks for each tile of a colour, and the
//! minimap's drawing of the map.

use civ3_engine::graphics::drawing_helpers::color_from_rgb;
use civ3_engine::graphics::pixel_bytes::{color_green_byte, color_red_byte};
use civ3_engine::pcx::with_surface_pixels;
use civ3_engine::state::EngineState;
use civ3_jgl::surface::JglBufferRef;

use crate::engine::form::SurfaceAt;
use crate::map_view::{MiniMap, MiniMapHolder};
use crate::state::UiCx;

/// The address of the 16-bit pixel at (x, y) of a jgl surface (slot
/// 0x0c's): its offset in the surface's pixels.
fn pixel_at(es: &mut EngineState, jgl: JglBufferRef, x: u16, y: u16) -> usize {
	es.jgl_state.surfaces[jgl]
		.get_data_16_at(i32::from(x), i32::from(y))
		.expect("a map view's pixel is on its surfaces")
		.0 as usize
}

fn read16(es: &mut EngineState, jgl: JglBufferRef, at: usize) -> u16 {
	with_surface_pixels(&mut es.jgl_state, jgl, |pixels| {
		u16::from_le_bytes([pixels[at], pixels[at + 1]])
	})
	.expect("a map view's surface has its pixels")
}

fn write16(es: &mut EngineState, jgl: JglBufferRef, at: usize, value: u16) {
	with_surface_pixels(&mut es.jgl_state, jgl, |pixels| {
		pixels[at..at + 2].copy_from_slice(&value.to_le_bytes());
	})
	.expect("a map view's surface has its pixels");
}

impl MiniMap {
	/// target.tint_land(tile, colour): where the tile of the view's record
	/// `tile` is land, each of its points' pixels on the target three parts
	/// `colour` and one part the view's terrain's pixel there, a channel at
	/// a time in RGB555: the original asks `JGLSys::screen_mask` (slot 0xb4) for
	/// each, five times a point, which answers 0 (jgl's surface format). 0.
	pub fn tint_land(
		cx: &mut UiCx<'_>,
		view: MiniMapHolder,
		target: SurfaceAt,
		tile: usize,
		colour: i32,
	) {
		let (source, points, place) = {
			let v = MiniMap::of(cx.ui, view);
			let record = &v.tiles.as_ref().expect("a laid out view's records")[tile];
			let all = v.points.as_ref().expect("a laid out view's points");
			let points: Vec<_> = record
				.points
				.items
				.iter()
				.map(|&p| all[p as usize])
				.collect();
			(v.terrain, points, (record.x, record.y))
		};
		let from_image = cx.es.surfaces[source.0]
			.jgl_buffer
			.expect("a map view's surfaces have their jgl surfaces");
		let to_image = target
			.get(cx)
			.jgl_buffer
			.expect("a map view's target has its jgl surface");
		for point in points {
			let from = pixel_at(cx.es, from_image, point.x, point.y);
			let to = pixel_at(cx.es, to_image, point.x, point.y);
			let map = &cx.gs.scenario.map;
			let index = ((map.width >> 1) as u32)
				.wrapping_mul(u32::from(place.1))
				.wrapping_add(u32::from(place.0) >> 1)
				& 0xffff;
			let t = map.tile(cx.gs, index as i32);
			if cx.gs.tiles[t].is_water() {
				continue;
			}
			let src = i32::from(read16(cx.es, from_image, from));
			let green_src = (src >> 2) & 0xf8;
			let green = (colour >> 2) & 0xf8;
			let red_src = (src >> 7) as u8;
			let red_colour = (colour >> 7) as u8;
			let red = ((u32::from(red_colour & 0xf8) * 3) + u32::from(red_src & 0xf8)) >> 2;
			let g = ((((green * 3 + green_src) >> 2) as u32) & 0xff) >> 3;
			let r = ((red & 0xff) >> 3) << 5;
			let blue_colour = u32::from((colour << 3) as u8);
			let blue_src = u32::from((src << 3) as u8);
			let blue = (((blue_colour * 3 + blue_src) >> 2) & 0xff) >> 3;
			write16(cx.es, to_image, to, (((r | g) << 5) | blue) as u16);
		}
	}
}

/// The minimap's colours of the 14 terrains (Tile::terrain_type_slot), in
/// RGB555, the top bit set. The original asks `JGLSys::screen_mask` (slot 0xb4)
/// for each pixel's, and for the edge's white and black, which answers 0
/// (jgl's surface format).
const TERRAIN_COLORS: [u32; 14] = [
	0x80007bd7, 0x80006aaa, 0x80004646, 0x80006fbd, 0x800030c2, 0x80001986, 0x80006739, 0x800025e6,
	0x80000d60, 0x800031eb, 0x80003401, 0x80001295, 0x80000e11, 0x8000012b,
];

/// minimap_draw(image, width, height): the map drawn on `surface`, `width`
/// by `height`: each point the map's tile there (map_minimap_tile) and,
/// where it is on the map, a pixel of the four tiles about it (each the
/// terrain's colour, or off the map black where the map does not wrap,
/// else white) blended by the point's remainders, a channel at a time,
/// clamped to a byte. The pixels go one after another from the image's
/// first; a point off the map writes none. 0.
pub fn minimap_draw(cx: &mut UiCx<'_>, surface: SurfaceAt, width: i32, height: i32) {
	let denominator = (width as u32).wrapping_mul(height as u32).wrapping_mul(2);
	let image = surface.get(cx).jgl_buffer;
	let mut pixel = image.map(|jgl| {
		cx.es.jgl_state.surfaces[jgl]
			.get_data_16_at(0, 0)
			.expect("the minimap's first pixel is on its surface")
			.0 as usize
	});
	for y in 0..height {
		for x in 0..width {
			let (mut tx, mut ty, mut rem_x, mut rem_y) = (0i32, 0i32, 0i32, 0i32);
			if civ3_game::map::map::minimap_pixel_to_tile(
				cx.gs,
				x,
				y,
				&mut tx,
				&mut ty,
				width,
				height,
				Some(&mut rem_x),
				Some(&mut rem_y),
			) {
				continue;
			}
			let (mut tx, mut ty, mut rem_x, mut rem_y) =
				(tx as u32, ty as u32, rem_x as u32, rem_y as u32);
			let half = denominator >> 1;
			if rem_x < half {
				tx = tx.wrapping_sub(1);
				ty = ty.wrapping_add(1);
				rem_x = rem_x.wrapping_add(half);
			} else {
				rem_x = rem_x.wrapping_sub(half);
			}
			if rem_y < half {
				tx = tx.wrapping_sub(1);
				ty = ty.wrapping_sub(1);
				rem_y = rem_y.wrapping_add(half);
			} else {
				rem_y = rem_y.wrapping_sub(half);
			}
			let (mut red, mut green, mut blue) = (0u32, 0u32, 0u32);
			let map = &cx.gs.scenario.map;
			for k in 0..4u32 {
				let mx = map.wrap_x((((k + 1) >> 1).wrapping_add(tx)) as i32);
				let (right, below) = (k & 1, k >> 1);
				let my = map.wrap_y(below.wrapping_sub(right).wrapping_add(ty) as i32);
				let color = if mx < 0 || mx >= map.width || my < 0 || my >= map.height {
					if map.wrap_flags & 3 == 0 {
						0x80000000
					} else {
						0x80007fff
					}
				} else {
					let index = ((map.width >> 1) as u32)
						.wrapping_mul(my as u32)
						.wrapping_add((mx as u32 >> 1) & 0x7fff)
						& 0xffff;
					let t = map.tile(cx.gs, index as i32);
					let terrain = cx.gs.tiles[t].terrain_type() as u32;
					if terrain < 14 {
						TERRAIN_COLORS[terrain as usize]
					} else {
						color_from_rgb(0, 0, 0)
					}
				};
				let share = |v: u32| {
					let wx = if right != 0 {
						rem_x
					} else {
						denominator.wrapping_sub(rem_x)
					};
					let wy = if below != 0 {
						rem_y
					} else {
						denominator.wrapping_sub(rem_y)
					};
					v.wrapping_mul(wx) / denominator * wy / denominator
				};
				red = red.wrapping_add(share(color_red_byte(color as i32) & 0xff));
				green = green.wrapping_add(share(color_green_byte(color as i32) & 0xff));
				blue = blue.wrapping_add(share(u32::from((color << 3) as u8)));
			}
			let clamp = |v: u32| v.min(0xff);
			let packed = color_from_rgb(clamp(red), clamp(green), clamp(blue));
			let (jgl, at) = (
				image.expect("the minimap's surface has its jgl surface"),
				pixel.expect("the minimap's surface has its pixels"),
			);
			write16(cx.es, jgl, at, packed as u16);
			pixel = Some(at + 2);
		}
	}
}
