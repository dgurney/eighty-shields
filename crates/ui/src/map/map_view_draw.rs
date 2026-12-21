//! The map views' drawing: the terrain shaded, the territory over it and
//! the tiles' pixels copied to the screen's.
//!
//! The colours are RGB555's: the originals ask `JGLSys::screen_mask` (slot 0xb4)
//! for each, even for black, which answers 0 (jgl's BufferFormat).

use civ3_engine::graphics::drawing_helpers::color_from_rgb;
use civ3_engine::graphics::pixel_bytes::{color_green_byte, color_red_byte};
use civ3_engine::pcx::{BufferOwner, Clip, with_surface_pixels};
use civ3_engine::regions::UiRect;
use civ3_engine::state::EngineState;
use civ3_game::map::map::{city_at, minimap_pixel_to_tile};
use civ3_game::net::multiplayer::is_multiplayer;
use civ3_jgl::surface::JglBufferRef;

use crate::advisors::advisors_map_view::minimap_draw;
use crate::engine::form::SurfaceAt;
use crate::engine::window::window_helpers::{reset_clip, surface_clip};
use crate::main_screen::{Console, GameInterface};
use crate::map::map_renderer::set_clip;
use crate::map_view::{
	MINIMAP_DRAW_WHOLE, MINIMAP_NO_VIEW_BOX, MiniMap, MiniMapHolder, MiniMapTile, Point16,
};
use crate::state::UiCx;
use crate::windows::Held;

/// The debug bits (Game::debug_bits) that a network game clears, and the
/// one that shows everything.
const NETWORK_CLEARED: u32 = 0x0c;
const REVEAL_ALL: u32 = 0x08;

/// The grey the shaded terrain goes halfway to.
const GREY: u32 = 0x8000_1ce7;

/// A surface's jgl surface (Surface's 4).
fn jgl_of(cx: &UiCx<'_>, surface: Held<civ3_engine::pcx::Buffer>) -> Option<JglBufferRef> {
	cx.es.surfaces[surface.0].jgl_buffer
}

/// The index of the view's record of the tile (x, y).
fn record(cx: &UiCx<'_>, x: i32, y: i32) -> usize {
	(cx.gs.scenario.map.width as u32 * y as u32 + x as u32) as usize
}

/// A point inserted at the front of the tile's (MiniMap::init_buffers and
/// MiniMap::map_update insert each point there); its storage doubled where it
/// is full.
fn prepend_point(tile: &mut MiniMapTile, point: u32) {
	tile.points.items.insert(0, point);
}

/// The 16-bit pixel at (x, y) of a jgl surface (slot 0x0c's), read.
fn read_pixel(es: &mut EngineState, jgl: JglBufferRef, x: u32, y: u32) -> u16 {
	let at = es.jgl_state.surfaces[jgl]
		.get_data_16_at(x as i32, y as i32)
		.expect("a map view's pixel is on its surfaces")
		.0 as usize;
	with_surface_pixels(&mut es.jgl_state, jgl, |pixels| {
		u16::from_le_bytes([pixels[at], pixels[at + 1]])
	})
	.expect("a map view's surface has its pixels")
}

/// The 16-bit pixel at (x, y) of a jgl surface written.
fn write_pixel(es: &mut EngineState, jgl: JglBufferRef, x: u32, y: u32, value: u16) {
	let at = es.jgl_state.surfaces[jgl]
		.get_data_16_at(x as i32, y as i32)
		.expect("a map view's pixel is on its surfaces")
		.0 as usize;
	with_surface_pixels(&mut es.jgl_state, jgl, |pixels| {
		pixels[at..at + 2].copy_from_slice(&value.to_le_bytes());
	})
	.expect("a map view's surface has its pixels");
}

/// The tile's pixels copied from one surface to another, each read of the
/// jgl surfaces they have.
fn copy_pixels(
	cx: &mut UiCx<'_>,
	view: MiniMapHolder,
	tile: usize,
	from: Held<civ3_engine::pcx::Buffer>,
	to: Held<civ3_engine::pcx::Buffer>,
) {
	let (from, to) = (
		jgl_of(cx, from).expect("a map view's surfaces have their jgl surfaces"),
		jgl_of(cx, to).expect("a map view's surfaces have their jgl surfaces"),
	);
	let v = MiniMap::of(cx.ui, view);
	let tiles = v.tiles.as_ref().expect("a laid out view's records");
	let points = v.points.as_ref().expect("a laid out view's points");
	let places: Vec<Point16> = tiles[tile]
		.points
		.items
		.iter()
		.map(|&p| points[p as usize])
		.collect();
	for point in places {
		let (x, y) = (u32::from(point.x), u32::from(point.y));
		let value = read_pixel(cx.es, from, x, y);
		write_pixel(cx.es, to, x, y, value);
	}
}

/// Whether the screen's player has explored the tile (x, y).
fn explored(cx: &UiCx<'_>, x: i32, y: i32) -> bool {
	let viewer = cx
		.ui
		.windows
		.part::<Console>(cx.ui.console.id)
		.screen_player;
	let gs = &*cx.gs;
	let t = gs.scenario.map.tile_at(gs, x, y);
	gs.tiles[t].explored & (1u32 << (civ3_game::state::player(gs, viewer as u32).id & 31)) != 0
}

/// The tile's pixels copied from the shown surface to the drawn one, the
/// record no longer dirty, and a city on it drawn over them.
fn present(cx: &mut UiCx<'_>, view: MiniMapHolder, tile: usize) {
	let (shown, drawn) = {
		let v = MiniMap::of(cx.ui, view);
		(
			Held(v.shown.expect("a laid out view shows a surface")),
			v.drawn,
		)
	};
	copy_pixels(cx, view, tile, shown, drawn);
	let t = &mut MiniMap::of_mut(cx.ui, view)
		.tiles
		.as_mut()
		.expect("a laid out view's records")[tile];
	t.dirty = 0;
	let (x, y) = (i32::from(t.x), i32::from(t.y));
	if city_at(cx.gs, x, y).is_some() {
		MiniMap::draw_city(cx, view, Some(tile));
	}
}

/// Each pixel of the shaded surface halfway to grey by its red, green and
/// blue apart: the parts as the original pushes them, the blue first,
/// below the green's and the red's asking.
fn shade(cx: &mut UiCx<'_>, shaded: Held<civ3_engine::pcx::Buffer>) {
	let jgl = jgl_of(cx, shaded);
	let (w, h) = match jgl {
		Some(jgl) => {
			let s = &cx.es.jgl_state.surfaces[jgl];
			(s.width() as i32, s.height() as i32)
		}
		None => (0, 0),
	};
	let count = h * w;
	let Some(pixels) = jgl.and_then(|jgl| cx.es.jgl_state.surfaces[jgl].get_data_16()) else {
		return;
	};
	let jgl = jgl.expect("a surface with bits has its jgl surface");
	let grey_blue = (GREY << 3) & 0xff;
	let grey_green = color_green_byte(GREY as i32) & 0xff;
	let grey_red = color_red_byte(GREY as i32) & 0xff;
	with_surface_pixels(&mut cx.es.jgl_state, jgl, |bytes| {
		for i in 0..count {
			let at = pixels.0 as usize + 2 * i as usize;
			let pixel = u32::from(u16::from_le_bytes([bytes[at], bytes[at + 1]]));
			let blue = ((((pixel & 0xff) << 3) & 0xff) + grey_blue) >> 1;
			let g1 = color_green_byte(pixel as i32) & 0xff;
			let green = (g1 + grey_green) >> 1;
			let r1 = color_red_byte(pixel as i32) & 0xff;
			let red = (r1 + grey_red) >> 1;
			let value = color_from_rgb(red, green, blue) as u16;
			bytes[at..at + 2].copy_from_slice(&value.to_le_bytes());
		}
	});
}

/// The surface `from`'s pixels copied to `to` within `to`'s bounds
/// (Buffer::copy_same_rect of the bounds' rectangle, none without a jgl
/// surface).
fn copy_bounds(
	cx: &mut UiCx<'_>,
	from: Held<civ3_engine::pcx::Buffer>,
	to: Held<civ3_engine::pcx::Buffer>,
) {
	let bounds = jgl_of(cx, to).map(|jgl| *cx.es.jgl_state.surfaces[jgl].bounds_rect());
	cx.with_surfaces(
		SurfaceAt::Engine(from.0),
		SurfaceAt::Engine(to.0),
		|calls, f, t| {
			f.copy_same_rect(calls.es(), Some(t), bounds.as_ref());
		},
	);
}

/// The view's terrain drawn (minimap_draw) and copied to the shaded
/// surface, shaded halfway to grey, and that copied to the territory's
/// surface; the drawn surface cleared; and each of the view's pixels listed
/// first among its tile's (map_minimap_tile), the tile dirty where `dirty`.
fn draw_surfaces(cx: &mut UiCx<'_>, view: MiniMapHolder, dirty: bool) {
	let (terrain, territory, shaded, drawn, width, height) = {
		let v = MiniMap::of(cx.ui, view);
		(v.terrain, v.territory, v.shaded, v.drawn, v.width, v.height)
	};
	minimap_draw(cx, SurfaceAt::Engine(terrain.0), width, height);
	copy_bounds(cx, terrain, shaded);
	shade(cx, shaded);
	copy_bounds(cx, shaded, territory);
	cx.with_surface(SurfaceAt::Engine(drawn.0), |calls, s| {
		s.clear(calls.es(), 0x8000_0000)
	});
	for y in 0..height {
		for x in 0..width {
			let (mut tx, mut ty) = (0, 0);
			minimap_pixel_to_tile(cx.gs, x, y, &mut tx, &mut ty, width, height, None, None);
			let point = width as u32 * y as u32 + x as u32;
			let tile = record(cx, tx, ty);
			let t = &mut MiniMap::of_mut(cx.ui, view)
				.tiles
				.as_mut()
				.expect("a laid out view's records")[tile];
			prepend_point(t, point);
			if dirty {
				t.dirty = 1;
			}
		}
	}
}

impl MiniMap {
	/// The margin its map's shape leaves in its box, halved: across or down.
	pub(crate) fn margin(&self) -> (i32, i32) {
		if self.aspect > 1 {
			(0, (self.box_height - self.height) / 2)
		} else if self.aspect < 1 {
			((self.box_width - self.width) / 2, 0)
		} else {
			(0, 0)
		}
	}

	/// (0x00578780) Its terrain drawn (minimap_draw) and copied to the
	/// shaded surface, each of whose pixels goes halfway to a grey (0x1ce7)
	/// by its red, green and blue apart; that copied to the territory's
	/// surface; the drawn surface cleared, each of the view's pixels listed
	/// first among its tile's (map_minimap_tile), the tile dirty; the
	/// territory drawn over, and the tiles drawn.
	pub fn map_update(cx: &mut UiCx<'_>, view: MiniMapHolder) {
		draw_surfaces(cx, view, true);
		MiniMap::update_all_territory(cx, view);
		MiniMap::update_all_fog(cx, view, 0);
	}

	/// (0x00578a00) Of each tile the screen's player has explored, all or
	/// the dirty ones: its pixels presented (present); after one of all, a
	/// dirty record (which a city's drawing may set) is cleared.
	pub fn update_all_fog(cx: &mut UiCx<'_>, view: MiniMapHolder, all: u8) {
		if MiniMap::of(cx.ui, view).tiles.is_none() {
			return;
		}
		let (width, height) = (cx.gs.scenario.map.width, cx.gs.scenario.map.height);
		for y in 0..height {
			for x in 0..width {
				if (x + y) & 1 != 0 {
					continue;
				}
				if !explored(cx, x, y) {
					continue;
				}
				let tile = record(cx, x, y);
				let dirty = |cx: &UiCx<'_>| {
					MiniMap::of(cx.ui, view)
						.tiles
						.as_ref()
						.expect("its records")[tile]
						.dirty
						!= 0
				};
				if all != 0 {
					present(cx, view, tile);
					if dirty(cx) {
						MiniMap::of_mut(cx.ui, view)
							.tiles
							.as_mut()
							.expect("its records")[tile]
							.dirty = 0;
					}
				} else if dirty(cx) {
					present(cx, view, tile);
				}
			}
		}
	}

	/// (0x00578e90) Of the tiles within 2 * `level` rows and columns of
	/// (x, y) (wrapped across where the map wraps, none past its bottom
	/// row): the territory's surface given the owner's colour where a player
	/// owns it, else the shaded terrain's pixels; and where the territory's
	/// surface is shown, a tile not dirty presented.
	pub fn update_territory(cx: &mut UiCx<'_>, view: MiniMapHolder, x: i32, y: i32, level: i32) {
		let reach = level + level;
		for r in y - reach..=y + reach {
			for c in x - reach..=x + reach {
				if (r + c) & 1 != 0 {
					continue;
				}
				if r < 0 {
					continue;
				}
				let map = &cx.gs.scenario.map;
				if r >= map.height {
					break;
				}
				let w = map.width;
				let tx = if map.wrap_flags & civ3_game::map::Civ3World::WRAPS_X == 0 {
					c
				} else if c < 0 {
					w + c
				} else if c >= w {
					c - w
				} else {
					c
				};
				if !(0..w).contains(&tx) {
					continue;
				}
				let tile = map.tile_at(cx.gs, tx, r);
				let owner = cx.gs.tiles[tile].territory();
				let t = record(cx, tx, r);
				let (territory, shaded) = {
					let v = MiniMap::of(cx.ui, view);
					(v.territory, v.shaded)
				};
				if (1..0x20).contains(&owner) {
					let colour =
						civ3_game::player::Leader::color(&mut cx.rules(), i32::from(owner));
					MiniMap::tint_land(cx, view, SurfaceAt::Engine(territory.0), t, colour as i32);
				} else {
					copy_pixels(cx, view, t, shaded, territory);
				}
				let v = MiniMap::of(cx.ui, view);
				let dirty = v.tiles.as_ref().expect("its records")[t].dirty != 0;
				if !dirty && v.shown == Some(v.territory.0) {
					present(cx, view, t);
				}
			}
		}
	}

	/// (0x0057af90) Centre the main screen on the tile under the pointer.
	/// A continuous touch drag needn't play a click at every sample.
	pub(crate) fn navigate(cx: &mut UiCx<'_>, view: MiniMapHolder, x: i32, y: i32, sound: bool) {
		let (width, height) = {
			let v = MiniMap::of(cx.ui, view);
			(v.width, v.height)
		};
		let (mut tx, mut ty) = (0, 0);
		if minimap_pixel_to_tile(cx.gs, x, y, &mut tx, &mut ty, width, height, None, None) {
			return;
		}
		if sound {
			civ3_game::audio_policy::play_civ_sound(&mut cx.rules(), 2);
		}
		let id = cx.ui.console.id;
		Console::center_on(cx, id, tx, ty, 0, 0);
	}

	/// (0x005780e0) Laid out at (width, height), or, where either is
	/// negative, at the navigator's box's size: the main interface's
	/// navigator rectangle its second box less 0x1a across and 0xc down
	/// (rect_deflate), the bottom one lower for the height. The size cut to
	/// the map's shape (its height over the aspect, a whole width over
	/// height, where that is 2 or more; its width over the height over width
	/// where that is 0) and made even; its place the navigator's box, which
	/// it sets less 0x1a, 0xc, 0x1a and 0xb, moved by half what the shape
	/// leaves. Its target the interface's surface, the territory shown; its
	/// points made anew and set; its tile records destroyed and made anew
	/// (new[]'s), each its tile's place and dirty; its pixels a tile; its
	/// surfaces made (MiniMap::init_buffers), and with `draw` its territory
	/// and tiles drawn.
	pub fn init(cx: &mut UiCx<'_>, view: MiniMapHolder, width: i32, height: i32, draw: u8) {
		let gui = cx
			.ui
			.windows
			.part::<Console>(cx.ui.console.id)
			.game_interface
			.id;
		let r#box = cx.ui.windows.part::<GameInterface>(gui).boxes[0];
		let from_box = |cx: &mut UiCx<'_>| {
			let nav = &mut cx.ui.windows.part_mut::<GameInterface>(gui).navigator_rect;
			*nav = r#box;
			let mut rect = UiRect {
				left: nav[0],
				top: nav[1],
				right: nav[2],
				bottom: nav[3],
			};
			rect_deflate(&mut rect, 0x1a, 0xc);
			*nav = [rect.left, rect.top, rect.right, rect.bottom];
		};
		MiniMap::of_mut(cx.ui, view).laid_out = 1;
		if width < 0 || height < 0 {
			from_box(cx);
			let nav = cx.ui.windows.part::<GameInterface>(gui).navigator_rect;
			let v = MiniMap::of_mut(cx.ui, view);
			v.width = nav[2] - nav[0];
			v.box_width = v.width;
			from_box(cx);
			let nav = &mut cx.ui.windows.part_mut::<GameInterface>(gui).navigator_rect;
			nav[3] += 1;
			let nav = *nav;
			let v = MiniMap::of_mut(cx.ui, view);
			v.height = nav[3] - nav[1];
			v.box_height = v.height;
		} else {
			let v = MiniMap::of_mut(cx.ui, view);
			v.width = width;
			v.box_width = width;
			v.height = height;
			v.box_height = height;
		}
		let (map_width, map_height) = (cx.gs.scenario.map.width, cx.gs.scenario.map.height);
		let aspect = map_width / map_height;
		let v = MiniMap::of_mut(cx.ui, view);
		v.aspect = aspect;
		if aspect > 1 {
			v.height /= aspect;
		} else if aspect < 1 {
			v.width /= map_height / map_width;
		}
		if v.width & 1 != 0 {
			v.width += 1;
		}
		let (dx, dy) = v.margin();
		let nav = [
			r#box[0] + 0x1a,
			r#box[1] + 0xc,
			r#box[2] - 0x1a,
			r#box[3] - 0xb,
		];
		cx.ui.windows.part_mut::<GameInterface>(gui).navigator_rect = nav;
		let v = MiniMap::of_mut(cx.ui, view);
		v.place = [nav[0] + dx, nav[1] + dy, nav[2], nav[3]];
		v.target = Some(SurfaceAt::Form(gui));
		v.shown = Some(v.territory.0);
		let (w, h) = (v.width, v.height);
		// Its points made anew, by pixel.
		v.points = None;
		let mut points = vec![Point16::default(); (h as u32 * w as u32) as usize];
		for y in 0..h {
			for x in 0..w {
				points[(w * y + x) as usize] = Point16 {
					x: x as u16,
					y: y as u16,
				};
			}
		}
		v.points = Some(points);
		// The records' array, new[]'s, made anew.
		v.tiles = None;
		let mut tiles = vec![MiniMapTile::default(); (map_height * map_width) as u32 as usize];
		for y in 0..map_height {
			for x in 0..map_width {
				let tile = &mut tiles[(map_width as u32 * y as u32 + x as u32) as usize];
				tile.x = x as u16;
				tile.y = y as u16;
				tile.dirty = 1;
			}
		}
		v.tiles = Some(tiles);
		v.tile_pixels = v.width / map_width;
		MiniMap::init_buffers(cx, view);
		if draw == 0 {
			return;
		}
		MiniMap::update_all_territory(cx, view);
		MiniMap::update_all_fog(cx, view, 0);
	}

	/// (0x005784c0) Its four surfaces made at its size (Buffer::init, 16
	/// bits), its terrain drawn (minimap_draw) and copied to the shaded
	/// surface, each of whose pixels goes halfway to a grey (0x1ce7), that
	/// copied to the territory's, the drawn surface cleared, and each of its
	/// pixels listed first among its tile's (map_minimap_tile).
	pub fn init_buffers(cx: &mut UiCx<'_>, view: MiniMapHolder) {
		let (surfaces, width, height) = {
			let v = MiniMap::of(cx.ui, view);
			(
				[v.terrain, v.territory, v.shaded, v.drawn],
				v.width,
				v.height,
			)
		};
		for surface in surfaces {
			cx.with_surface(SurfaceAt::Engine(surface.0), |calls, s| {
				s.init(calls, width as u32, height as u32, 0x10, 1, 0);
			});
		}
		draw_surfaces(cx, view, false);
	}

	/// (0x00579120) The city's mark on the tile of `tile` (a record of the
	/// view, or none): the tile's place, wrapped (map_wrap_x, map_wrap_y),
	/// at its pixel in the view; a square of 2 * r + 1 pixels around it, r a
	/// quarter of the tile's pixels from 1 to 4, at a quarter of them across
	/// and a sixteenth down from it, white (0xffff, 0x7fff in RGB555) on the
	/// territory's surface where inside it; and where the territory is
	/// shown, the square copied from it to the drawn surface.
	pub fn draw_city(cx: &mut UiCx<'_>, view: MiniMapHolder, tile: Option<usize>) {
		let r = (MiniMap::of(cx.ui, view).tile_pixels >> 2).clamp(1, 4);
		let Some(tile) = tile else {
			return;
		};
		let (tx, ty) = {
			let t = &MiniMap::of(cx.ui, view)
				.tiles
				.as_ref()
				.expect("its records")[tile];
			(i32::from(t.x), i32::from(t.y))
		};
		let map = &cx.gs.scenario.map;
		let (x, y) = (map.wrap_x(tx), map.wrap_y(ty));
		// A record's place is on the map, which its wrap keeps, so the
		// original's path for one off it (0x00579191 on) is left out: its
		// four callers (0x00578b46, 0x00578bef, 0x005790d5, 0x0057aed0) call
		// it only after city_at of the record's place gave a city, which
		// city_at gives none for off the map (map::city_at's bounds).
		mark(cx, view, x, y, r, false);
	}

	/// (0x00579840) The city's mark on the replay's map view at tile
	/// (tx, ty): the view's tile record for (tx, ty), its place wrapped
	/// (map_wrap_x, map_wrap_y) and scaled to the view, and a square of
	/// 2 * r + 1 white pixels (RGB555 0x7fff) around it on the territory's
	/// surface, copied to the drawn one where the territory shows. Unlike
	/// MiniMap::draw_city, the loops do not stop at the view's width and
	/// height and instead test each pixel against the territory surface's
	/// size.
	pub fn mark_city(cx: &mut UiCx<'_>, view: MiniMapHolder, tx: i32, ty: i32) {
		let r = (MiniMap::of(cx.ui, view).tile_pixels >> 2).clamp(1, 4);
		let tile = record(cx, tx, ty);
		let (rx, ry) = {
			let t = &MiniMap::of(cx.ui, view)
				.tiles
				.as_ref()
				.expect("its records")[tile];
			(i32::from(t.x), i32::from(t.y))
		};
		let map = &cx.gs.scenario.map;
		let (x, y) = (map.wrap_x(rx), map.wrap_y(ry));
		// A record's place is on the map, which its wrap keeps, so the
		// original's path for one off it (0x005798c7 to 0x005798df, which
		// leaves tx and ty as the pixel) is left out: the lay-out gives every
		// record its own x below the map's width and y below its height
		// (0x00578411, 0x00578428).
		mark(cx, view, x, y, r, true);
	}

	/// (0x00579e20) Of each tile of the map (those of an even x + y), owned
	/// by a player (its territory 1 to 31): its pixels on the territory's
	/// surface in the owner's colour (MiniMap::tint_land).
	pub fn update_all_territory(cx: &mut UiCx<'_>, view: MiniMapHolder) {
		let (width, height) = (cx.gs.scenario.map.width, cx.gs.scenario.map.height);
		for y in 0..height {
			for x in 0..width {
				if (x + y) & 1 != 0 {
					continue;
				}
				let tile = cx.gs.scenario.map.tile_at(cx.gs, x, y);
				let owner = cx.gs.tiles[tile].territory();
				if owner == 0 || owner >= 0x20 {
					continue;
				}
				let colour = civ3_game::player::Leader::color(&mut cx.rules(), i32::from(owner));
				let territory = MiniMap::of(cx.ui, view).territory;
				let t = record(cx, x, y);
				MiniMap::tint_land(cx, view, SurfaceAt::Engine(territory.0), t, colour as i32);
			}
		}
	}

	/// (0x0057ad70) The view put on `target` in `box`, its left or top moved
	/// in by half the margin its map's shape leaves (its place): where it
	/// was laid out since it was last drawn, the tiles of the main screen's
	/// list to redraw (map_list) that are dirty presented as
	/// MiniMap::update_all_fog presents them; its explored tiles (the drawn
	/// surface) copied there, or with map_view_draw_whole or the debug bit
	/// that shows everything its shown surface whole; and but with
	/// map_view_no_view_box, the box of the main screen's view drawn over
	/// it. Whether it had been laid out, which the draw clears.
	pub fn redraw(
		cx: &mut UiCx<'_>,
		view: MiniMapHolder,
		target: SurfaceAt,
		r#box: &UiRect,
		flags: u32,
	) -> bool {
		let v = MiniMap::of_mut(cx.ui, view);
		let laid_out = v.laid_out & 1 != 0;
		let (dx, dy) = v.margin();
		v.place = [r#box.left + dx, r#box.top + dy, r#box.right, r#box.bottom];
		if laid_out && v.tiles.is_some() {
			// The main screen's list of tiles to redraw (Console's
			// map_list, a vector of places), its last read anew for each
			// tile, as the original's loop reads it.
			let mut k = 0;
			while let Some(&place) = cx
				.ui
				.windows
				.part::<Console>(cx.ui.console.id)
				.map_list
				.places
				.get(k)
			{
				k += 1;
				let t = record(cx, i32::from(place.x), i32::from(place.y));
				if MiniMap::of(cx.ui, view)
					.tiles
					.as_ref()
					.expect("its records")[t]
					.dirty
					!= 0
				{
					present(cx, view, t);
				}
			}
		}
		if is_multiplayer(cx.gs) {
			cx.gs.game.debug_bits &= !NETWORK_CLEARED;
		}
		let whole =
			cx.gs.game.debug_bits & REVEAL_ALL == REVEAL_ALL || flags & MINIMAP_DRAW_WHOLE != 0;
		let v = MiniMap::of(cx.ui, view);
		let from = if whole {
			v.shown.expect("a laid out view shows a surface")
		} else {
			v.drawn.0
		};
		let (x, y, w, h) = (v.place[0], v.place[1], v.width, v.height);
		cx.with_surfaces(SurfaceAt::Engine(from), target, |calls, f, t| {
			f.copy_area(
				calls.es(),
				Some(t),
				0,
				0,
				x as u32,
				y as u32,
				w as u32,
				h as u32,
			);
		});
		// Phone zoom and safe-area cropping can show a smaller portion
		// than the console's tiles. Mark that portion after scaling.
		if flags & MINIMAP_NO_VIEW_BOX == 0
			&& !(cx.ui.phone.is_some() && view == cx.ui.game_interface())
		{
			MiniMap::draw_box(cx, view);
		}
		MiniMap::of_mut(cx.ui, view).laid_out = 0;
		laid_out
	}

	/// (0x00579fb0) The box of the main screen's view (its tiles from
	/// screen_tile_left to screen_tile_bottom) drawn in white on the view's
	/// target, its corners' tiles wrapped onto the map, in two or four parts
	/// where the view runs across the map's edge; nothing where a corner is
	/// off the map.
	pub fn draw_box(cx: &mut UiCx<'_>, view: MiniMapHolder) {
		let map = &cx.gs.scenario.map;
		let wraps = map.wrap_flags;
		// A corner's tile: the screen's, kept on the map where it does not
		// wrap.
		let corner = |v: i32, size: i32, wrap: u32| {
			if wraps & wrap != 0 {
				return v;
			}
			let last = size - 1;
			if last < 0 || v < 0 {
				return 0;
			}
			if v > last { last } else { v }
		};
		// Its tile wrapped onto the map twice, as the original wraps it, and
		// its pixel in the view; none where it is off the map.
		let pixel = |x: i32, y: i32, w: i32, h: i32| -> Option<(i32, i32)> {
			let wy = map.wrap_y(y);
			let wx = map.wrap_x(x);
			let tx = map.wrap_x(wx);
			let ty = map.wrap_y(wy);
			if !map.in_bounds(tx, ty) {
				return None;
			}
			let px = ((tx as u32 * w as u32) as i32) / map.width;
			Some((px, ((ty as u32 * h as u32) as i32) / (map.height - 1)))
		};
		let console = cx.ui.windows.part::<Console>(cx.ui.console.id);
		let (left, top) = (
			corner(
				console.screen_tile_left,
				map.width,
				civ3_game::map::Civ3World::WRAPS_X,
			),
			corner(
				console.screen_tile_top,
				map.height,
				civ3_game::map::Civ3World::WRAPS_Y,
			),
		);
		let v = MiniMap::of(cx.ui, view);
		let Some(from) = pixel(left, top, v.width, v.height) else {
			return;
		};
		let (right, bottom) = (
			corner(
				console.screen_tile_right,
				map.width,
				civ3_game::map::Civ3World::WRAPS_X,
			),
			corner(
				console.screen_tile_bottom,
				map.height,
				civ3_game::map::Civ3World::WRAPS_Y,
			),
		);
		let Some(to) = pixel(right, bottom, v.width, v.height) else {
			return;
		};
		let target = v.target.expect("a laid out view's target");
		let (view_left, view_top, width, height) = (v.place[0], v.place[1], v.width, v.height);
		let clip = surface_clip(cx, target).unwrap_or_default();
		reset_clip(cx, target);
		let (x1, y1, x2, y2) = (
			from.0 + view_left,
			from.1 + view_top,
			to.0 + view_left,
			to.1 + view_top,
		);
		let (view_right, view_bottom) = (width + view_left - 1, height + view_top - 1);
		// White, in RGB555.
		const WHITE: u32 = 0x8000_7fff;
		let hline = |cx: &mut UiCx<'_>, xa: i32, xb: i32, y: i32| {
			cx.with_surface(target, |calls, s| {
				s.hline(calls.es(), xa as u32, xb as u32, y as u32, WHITE)
			});
		};
		let vline = |cx: &mut UiCx<'_>, x: i32, ya: i32, yb: i32| {
			cx.with_surface(target, |calls, s| {
				s.vline(calls.es(), x as u32, ya as u32, yb as u32, WHITE)
			});
		};
		if x1 > x2 && y1 > y2 {
			// Across both edges: the four corners' parts.
			hline(cx, view_left, x2 - 1, y1);
			hline(cx, view_left, x2 - 1, y2 - 1);
			hline(cx, x1, view_right, y1);
			hline(cx, x1, view_right, y2 - 1);
			vline(cx, x1, view_top, y2 - 1);
			vline(cx, x2 - 1, view_top, y2 - 1);
			vline(cx, x1, y1, view_bottom);
			vline(cx, x2 - 1, y1, view_bottom);
		} else if y1 > y2 {
			// Across the top and bottom edges.
			hline(cx, x1, x2 - 1, y2 - 1);
			vline(cx, x1, view_top, y2 - 1);
			vline(cx, x2 - 1, view_top, y2 - 1);
			hline(cx, x1, x2 - 1, y1);
			vline(cx, x1, y1, view_bottom);
			vline(cx, x2 - 1, y1, view_bottom);
		} else if x1 > x2 {
			// Across the sides.
			vline(cx, x2 - 1, y1, y2 - 1);
			hline(cx, view_left, x2 - 1, y1);
			hline(cx, view_left, x2 - 1, y2 - 1);
			vline(cx, x1, y1, y2 - 1);
			hline(cx, x1, view_right, y1);
			hline(cx, x1, view_right, y2 - 1);
		} else {
			let colour = color_from_rgb(0xff, 0xff, 0xff);
			let r#box = Clip {
				left: x1,
				top: y1,
				right: x2,
				bottom: y2,
			};
			cx.with_surface(target, |calls, s| {
				s.draw_box_rect(calls.es(), Some(&r#box), colour, colour);
			});
		}
		set_clip(cx, target, Some(&clip));
	}

	/// (0x00579f00) The other of its terrain and its territory shown, and
	/// the drawn surface's lit pixels (those not 0) taken from it anew. The
	/// original counts down from w * h before it tests the count, as a
	/// do-while: its surfaces are the view's, which its lay-out made at its
	/// size (MiniMap::init_buffers), so the count is never 0.
	pub fn switch_mode(cx: &mut UiCx<'_>, view: MiniMapHolder) {
		let v = MiniMap::of_mut(cx.ui, view);
		v.shown = Some(if v.shown == Some(v.territory.0) {
			v.terrain.0
		} else {
			v.territory.0
		});
		let (drawn, shown) = (v.drawn, v.shown.expect("a surface shown"));
		let drawn_jgl = jgl_of(cx, drawn);
		let to = drawn_jgl.and_then(|jgl| cx.es.jgl_state.surfaces[jgl].get_data_16());
		let shown_jgl = cx.es.surfaces[shown].jgl_buffer;
		let from = shown_jgl.and_then(|jgl| cx.es.jgl_state.surfaces[jgl].get_data_16());
		let (w, h) = match drawn_jgl {
			Some(jgl) => {
				let s = &cx.es.jgl_state.surfaces[jgl];
				(s.width(), s.height())
			}
			None => (0, 0),
		};
		let (Some(to), Some(from), Some(drawn_jgl), Some(shown_jgl)) =
			(to, from, drawn_jgl, shown_jgl)
		else {
			civ3_core::log::fatal(format_args!("a map view's surfaces without their pixels"));
		};
		let n = (h * w) as usize;
		let source: Vec<u8> = with_surface_pixels(&mut cx.es.jgl_state, shown_jgl, |pixels| {
			pixels[from.0 as usize..from.0 as usize + 2 * n].to_vec()
		})
		.expect("the shown surface's pixels");
		with_surface_pixels(&mut cx.es.jgl_state, drawn_jgl, |pixels| {
			for at in 0..n {
				let i = to.0 as usize + 2 * at;
				if pixels[i] != 0 || pixels[i + 1] != 0 {
					pixels[i..i + 2].copy_from_slice(&source[2 * at..2 * at + 2]);
				}
			}
		});
	}
}

/// The city's square at the view's pixel of the tile (x, y): white on the
/// territory's surface where inside it (`replay`'s loops run to the
/// square's end, the main ones stop at the view's size), and copied to the
/// drawn one where the territory shows.
fn mark(cx: &mut UiCx<'_>, view: MiniMapHolder, x: i32, y: i32, r: i32, replay: bool) {
	let map = &cx.gs.scenario.map;
	let (map_width, map_height) = (map.width, map.height);
	let v = MiniMap::of(cx.ui, view);
	let (width, height, tile_pixels, territory, drawn, shown) = (
		v.width,
		v.height,
		v.tile_pixels,
		v.territory,
		v.drawn,
		v.shown,
	);
	let px = x * width / map_width;
	let py = y * height / (map_height - 1);
	let jgl = jgl_of(cx, territory);
	let (surface_width, surface_height) = match jgl {
		Some(jgl) => {
			let s = &cx.es.jgl_state.surfaces[jgl];
			(s.width() as i32, s.height() as i32)
		}
		None => (0, 0),
	};
	const WHITE: u32 = 0x8000_7fff;
	let (centre_x, centre_y) = ((tile_pixels >> 2) + px, (tile_pixels >> 4) + py);
	for row in centre_y - r..=centre_y + r {
		if !replay && row >= height {
			break;
		}
		for col in centre_x - r..=centre_x + r {
			if !replay && col >= width {
				break;
			}
			if col <= 0 || row <= 0 || col >= surface_width || row >= surface_height {
				continue;
			}
			let jgl = jgl.expect("a surface of a size has its jgl surface");
			write_pixel(cx.es, jgl, col as u32, row as u32, WHITE as u16);
		}
	}
	if shown != Some(territory.0) {
		return;
	}
	let side = 2 * r + 1;
	cx.with_surfaces(
		SurfaceAt::Engine(territory.0),
		SurfaceAt::Engine(drawn.0),
		|calls, from, to| {
			from.copy_same_area(
				calls.es(),
				Some(to),
				(centre_x - r) as u32,
				(centre_y - r) as u32,
				side as u32,
				side as u32,
			);
		},
	);
}

/// (0x00553780) The rectangle made smaller by dx at its sides and dy above
/// and below.
pub fn rect_deflate(rect: &mut UiRect, dx: i32, dy: i32) {
	rect.left += dx;
	rect.right -= dx;
	rect.top += dy;
	rect.bottom -= dy;
}
