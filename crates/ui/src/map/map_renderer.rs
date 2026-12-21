//! The map's renderer's slots that draw a tile's layers and the tiles, its
//! art's read, its constructor and destructor, and the clean map's
//! question.
//!
//! The renderer is the game's (the scenario's map holds it,
//! `Civ3World::renderer`), and the original has one, so its methods are this
//! module's functions, which find it there. A slot that draws takes the
//! surface it draws on as the window code passes one (`SurfaceAt`); a draw
//! on the renderer's own surface lends that surface into the engine's arena
//! for its length (`with_own_surface`), so that the interface's drawing on
//! it (the cities, their boxes and names) reaches it as any engine
//! surface's. A sprite of the renderer's is taken out of its place while
//! it draws, as nothing the draw calls reads it.

use civ3_base::crt::strings::same_ignoring_case;
use civ3_base::{FixedString, vtable};
use civ3_engine::flc::{Civ3PaletteRef, Sprite};
use civ3_engine::pcx::{Buffer, BufferClass, BufferOwner, BufferRef, Clip};
use civ3_engine::state::EngineState;
use civ3_engine::timer::Statics;
use civ3_game::engine::map_renderer::Civ3Painter;
use civ3_game::game::Game;
use civ3_game::map::{Civ3World, TheMap, Tile, TileRef};
use civ3_game::net::multiplayer::is_multiplayer;
use civ3_game::random::Civ3Random;
use civ3_game::state::GameState;

use crate::city::city_draw::draw_framed;
use crate::city_form::CityManagementWindow;
use crate::engine::form::{GraphicWindow, SurfaceAt};
use crate::engine::window::window_helpers::{jgl_surface_of, reset_clip, surface_clip};
use crate::main_screen::Console;
use crate::state::UiCx;

mod source_literals {
	civ3_base::literal!(pub ART_LOW_TERRAIN_FILES: [&[u8]; 9] = [
		b"Art\\Terrain\\lxtgc.pcx",
		b"Art\\Terrain\\lxpgc.pcx",
		b"Art\\Terrain\\lxdgc.pcx",
		b"Art\\Terrain\\lxdpc.pcx",
		b"Art\\Terrain\\lxdgp.pcx",
		b"Art\\Terrain\\lxggc.pcx",
		b"Art\\Terrain\\lwCSO.pcx",
		b"Art\\Terrain\\lwSSS.pcx",
		b"Art\\Terrain\\lwOOO.pcx",
	]);
	civ3_base::literal!(pub ART_RIVER_FILES: [&[u8]; 2] = [
		b"Art\\Terrain\\deltaRivers.pcx",
		b"Art\\Terrain\\mtnRivers.pcx",
	]);
	civ3_base::literal!(pub ART_TERRAIN_FILES: [&[u8]; 9] = [
		b"Art\\Terrain\\xtgc.pcx",
		b"Art\\Terrain\\xpgc.pcx",
		b"Art\\Terrain\\xdgc.pcx",
		b"Art\\Terrain\\xdpc.pcx",
		b"Art\\Terrain\\xdgp.pcx",
		b"Art\\Terrain\\xggc.pcx",
		b"Art\\Terrain\\wCSO.pcx",
		b"Art\\Terrain\\wSSS.pcx",
		b"Art\\Terrain\\wOOO.pcx",
	]);
}

/// The names of the map's art (0x00728470), an original writable global
/// that only its initial value fills.
struct MapArtNames {
	resource_shadows: &'static [u8],
	resources: &'static [u8],
	victory: &'static [u8],
	airfields_shadows: &'static [u8],
	airfields: &'static [u8],
	craters: &'static [u8],
	pollution: &'static [u8],
	buildings: &'static [u8],
	huts: &'static [u8],
	yields: &'static [u8],
	landmarks: &'static [u8],
	tundra_forests: &'static [u8],
	plains_forests: &'static [u8],
	grassland_forests: &'static [u8],
	landmark_forests: &'static [u8],
	territory: &'static [u8],
	railroads: &'static [u8],
	roads: &'static [u8],
	snow_mountains: &'static [u8],
	jungle_mountains: &'static [u8],
	forest_mountains: &'static [u8],
	mountains: &'static [u8],
	landmark_mountains: &'static [u8],
	marsh: &'static [u8],
	snow_volcanoes: &'static [u8],
	jungle_volcanoes: &'static [u8],
	forest_volcanoes: &'static [u8],
	volcanoes: &'static [u8],
	tundra_irrigation: &'static [u8],
	grass_irrigation: &'static [u8],
	plains_irrigation: &'static [u8],
	desert_irrigation: &'static [u8],
	waterfalls: &'static [u8],
	flood_plains: &'static [u8],
	fog: &'static [u8],
	landmark_hills: &'static [u8],
	jungle_hills: &'static [u8],
	forest_hills: &'static [u8],
	hills: &'static [u8],
	polar_icecaps: &'static [u8],
}

const ART_NAMES: MapArtNames = MapArtNames {
	resource_shadows: b"Art\\resources_shadows.pcx",
	resources: b"Art\\resources.pcx",
	victory: b"Art\\Terrain\\x_victory.pcx",
	airfields_shadows: b"Art\\Terrain\\X_AIRfields and detect_shadow.PCX",
	airfields: b"Art\\Terrain\\x_airfields and detect.PCX",
	craters: b"Art\\Terrain\\craters.pcx",
	pollution: b"Art\\Terrain\\pollution.pcx",
	buildings: b"Art\\Terrain\\TerrainBuildings.PCX",
	huts: b"Art\\Terrain\\goodyhuts.pcx",
	yields: b"Art\\Terrain\\tnt.pcx",
	landmarks: b"Art\\Terrain\\landmark_terrain.pcx",
	tundra_forests: b"Art\\Terrain\\tundra forests.pcx",
	plains_forests: b"Art\\Terrain\\plains forests.pcx",
	grassland_forests: b"Art\\Terrain\\grassland forests.pcx",
	landmark_forests: b"Art\\Terrain\\LMForests.pcx",
	territory: b"Art\\Terrain\\Territory.pcx",
	railroads: b"Art\\Terrain\\railroads.pcx",
	roads: b"Art\\Terrain\\roads.pcx",
	snow_mountains: b"Art\\Terrain\\Mountains-snow.pcx",
	jungle_mountains: b"Art\\Terrain\\mountain jungles.pcx",
	forest_mountains: b"Art\\Terrain\\mountain forests.pcx",
	mountains: b"Art\\Terrain\\Mountains.pcx",
	landmark_mountains: b"Art\\Terrain\\LMMountains.pcx",
	marsh: b"Art\\Terrain\\marsh.pcx",
	snow_volcanoes: b"Art\\Terrain\\Volcanos-snow.pcx",
	jungle_volcanoes: b"Art\\Terrain\\Volcanos jungles.pcx",
	forest_volcanoes: b"Art\\Terrain\\Volcanos forests.pcx",
	volcanoes: b"Art\\Terrain\\Volcanos.pcx",
	tundra_irrigation: b"Art\\Terrain\\irrigation TUNDRA.pcx",
	grass_irrigation: b"Art\\Terrain\\irrigation.pcx",
	plains_irrigation: b"Art\\Terrain\\irrigation PLAINS.pcx",
	desert_irrigation: b"Art\\Terrain\\irrigation DESETT.pcx",
	waterfalls: b"Art\\Terrain\\waterfalls.pcx",
	flood_plains: b"Art\\Terrain\\floodplains.pcx",
	fog: b"Art\\Terrain\\FogOfWar.pcx",
	landmark_hills: b"Art\\Terrain\\LMHills.pcx",
	jungle_hills: b"Art\\Terrain\\hill jungle.pcx",
	forest_hills: b"Art\\Terrain\\hill forests.pcx",
	hills: b"Art\\Terrain\\xhills.pcx",
	polar_icecaps: b"Art\\Terrain\\polarICEcaps-final.pcx",
};

// ------------------------------------------------------ the renderer's sprites

/// A field that is a sprite or an array of them.
trait SpriteSlice {
	fn sprites(&mut self) -> &mut [Sprite];
}
impl SpriteSlice for Sprite {
	fn sprites(&mut self) -> &mut [Sprite] {
		std::slice::from_mut(self)
	}
}
impl<const N: usize> SpriteSlice for [Sprite; N] {
	fn sprites(&mut self) -> &mut [Sprite] {
		self
	}
}

macro_rules! renderer_sprites {
	($($variant:ident = $field:ident: $count:expr,)*) => {
		/// The renderer's sprites and arrays of sprites, by their fields, in
		/// their order: a picture's index past an array's end reaches the
		/// arrays after it, as the original's runs cut and its slots draw
		/// on into the arrays that follow (large_marsh's into small_marsh,
		/// for one).
		#[derive(Clone, Copy, Debug, PartialEq, Eq)]
		pub(crate) enum SpriteSet {
			$($variant,)*
		}

		const SPRITE_COUNTS: &[usize] = &[$($count,)*];
		const SPRITE_ARRAYS: &[SpriteSet] = &[$(SpriteSet::$variant,)*];

		fn sprite_array(r: &mut Civ3Painter, sprites: SpriteSet) -> &mut [Sprite] {
			match sprites {
				$(SpriteSet::$variant => r.$field.sprites(),)*
			}
		}
	};
}

renderer_sprites! {
	CampSprite = camp_sprite: 1,
	MineSprite = mine_sprite: 1,
	VictorySprite = victory_sprite: 1,
	FloodPlainTiles = flood_plain_tiles: 16,
	FogTiles = fog_tiles: 81,
	PolarIcecapTiles = polar_icecap_tiles: 32,
	RailroadTiles = railroad_tiles: 272,
	RoadTiles = road_tiles: 256,
	Airfields = airfields: 2,
	AirfieldShadows = airfield_shadows: 2,
	Colonies = colonies: 4,
	Fortresses = fortresses: 4,
	Barricades = barricades: 4,
	GoodyHuts = goody_huts: 8,
	OutpostSprites = outpost_sprites: 3,
	OutpostShadows = outpost_shadows: 3,
	PollutionTiles = pollution_tiles: 25,
	CraterTiles = crater_tiles: 25,
	RadarSprites = radar_sprites: 1,
	RadarShadows = radar_shadows: 1,
	DesertYields = desert_yields: 3,
	FloodPlainYields = flood_plain_yields: 3,
	GrasslandYields = grassland_yields: 3,
	ShieldGrasslandYields = shield_grassland_yields: 3,
	PlainsYields = plains_yields: 3,
	TundraYields = tundra_yields: 3,
	WaterfallTiles = waterfall_tiles: 4,
	LandmarkMarkers = landmark_markers: 7,
	LargeMarsh = large_marsh: 8,
	SmallMarsh = small_marsh: 12,
	VolcanoTiles = volcano_tiles: 64,
	LargeForests = large_forests: 24,
	SmallForests = small_forests: 30,
	PineForests = pine_forests: 36,
	IrrigationTiles = irrigation_tiles: 64,
	LargeJungles = large_jungles: 8,
	SmallJungles = small_jungles: 12,
	MountainTiles = mountain_tiles: 64,
	HillSprites = hill_sprites: 48,
	TerrainSprites = terrain_sprites: 729,
	RiverSprites = river_sprites: 32,
	BorderSprites = border_sprites: 8,
	LandmarkMountains = landmark_mountains: 16,
	LandmarkLargeForests = landmark_large_forests: 8,
	LandmarkSmallForests = landmark_small_forests: 10,
	LandmarkPines = landmark_pines: 12,
	LandmarkHills = landmark_hills: 16,
	LandmarkTerrainSprites = landmark_terrain_sprites: 729,
}

/// The sprite `index` places from the first of `sprites`, which can be in
/// an array after it. None before the renderer's first sprite or past its
/// last, where the original reads the renderer's other fields or the memory
/// after it as a sprite.
pub(crate) fn sprite_at(
	painter: &mut Civ3Painter,
	sprites: SpriteSet,
	index: i32,
) -> Option<&mut Sprite> {
	let first: usize = SPRITE_COUNTS[..sprites as usize].iter().sum();
	let mut at = first as i64 + i64::from(index);
	if at < 0 {
		return None;
	}
	for (k, &count) in SPRITE_COUNTS.iter().enumerate() {
		if at < count as i64 {
			return Some(&mut sprite_array(painter, SPRITE_ARRAYS[k])[at as usize]);
		}
		at -= count as i64;
	}
	None
}

/// `f` of the renderer's sprite `index` of `sprites`, taken out of its place
/// meanwhile; nothing where there is none.
fn with_sprite(
	cx: &mut UiCx<'_>,
	sprites: SpriteSet,
	index: i32,
	f: impl FnOnce(&mut UiCx<'_>, &mut Sprite),
) {
	let renderer = &mut cx.gs.scenario.map.renderer;
	let Some(place) = sprite_at(renderer, sprites, index) else {
		return;
	};
	let mut sprite = std::mem::take(place);
	f(cx, &mut sprite);
	if let Some(place) = sprite_at(&mut cx.gs.scenario.map.renderer, sprites, index) {
		*place = sprite;
	}
}

/// `f` of a resource's sprite (its shadow's with `shadow`), taken out of
/// its array meanwhile; nothing where the array has no sprite of the icon.
pub(crate) fn with_resource_sprite(
	cx: &mut UiCx<'_>,
	icon: i32,
	shadow: bool,
	f: impl FnOnce(&mut UiCx<'_>, &mut Sprite),
) {
	let Some(place) = good_icon(cx.gs, icon, shadow) else {
		return;
	};
	let mut sprite = std::mem::take(place);
	f(cx, &mut sprite);
	if let Some(place) = good_icon(cx.gs, icon, shadow) {
		*place = sprite;
	}
}

// ------------------------------------------------------------- the helpers

/// The map's zoom (Civ3World::zoomed_slot) and a tile's width and height on the
/// screen by it, halved where it is zoomed out.
pub(crate) fn tile_width(gs: &GameState) -> i32 {
	if gs.scenario.map.is_zoomed(gs) {
		0x40
	} else {
		0x80
	}
}
pub(crate) fn tile_height(gs: &GameState) -> i32 {
	if gs.scenario.map.is_zoomed(gs) {
		0x20
	} else {
		0x40
	}
}

/// A coordinate wrapped where the map wraps that way, once.
fn wrap_x(gs: &GameState, x: i32) -> i32 {
	gs.scenario.map.wrap_x(x)
}
fn wrap_y(gs: &GameState, y: i32) -> i32 {
	gs.scenario.map.wrap_y(y)
}

/// A tile's index on the game's map as the original inlines tile_at's, and
/// the tile.
fn tile_index(gs: &GameState, x: i32, y: i32) -> i32 {
	(((gs.scenario.map.width >> 1) as u32 * y as u32 + ((x as u32 & 0xffff) >> 1)) & 0xffff) as i32
}
fn tile_of(gs: &GameState, x: i32, y: i32) -> TileRef {
	gs.scenario.map.tile(gs, tile_index(gs, x, y))
}
/// The tile at (x, y) by the map's slot, unchecked.
fn tile_xy(gs: &GameState, x: i32, y: i32) -> &Tile {
	&gs.tiles[gs.scenario.map.tile_xy(x, y)]
}

/// The bit of a player's id (its 0x1c) among the tiles' masks.
fn player_bit(gs: &GameState, player: i32) -> u32 {
	1u32 << (civ3_game::state::player(gs, player as u32).id & 31)
}

/// Whether `player` has seen the tile at (x, y) of the game's map, by its
/// index as the original inlines tile_at's: the bit of the player's id of
/// the tile's `explored`; any tile for no player (0 and below).
fn seen(gs: &GameState, player: i32, x: i32, y: i32) -> bool {
	if player <= 0 {
		return true;
	}
	let t = tile_of(gs, x, y);
	gs.tiles[t].explored & player_bit(gs, player) != 0
}

/// The debug bits, which a network game clears its 4 and 8 of first; 8
/// shows everything.
const NETWORK_CLEARED: u32 = 0x0c;
const REVEAL_ALL: u32 = 0x08;
pub(crate) fn debug_bits(gs: &mut GameState) -> u32 {
	if is_multiplayer(gs) {
		gs.game.debug_bits &= !NETWORK_CLEARED;
	}
	gs.game.debug_bits
}

fn yields_shown(gs: &GameState) -> bool {
	gs.game.preferences & Game::YIELDS_SHOWN != 0
}

fn era(gs: &GameState, player: i32) -> i32 {
	civ3_game::state::player(gs, player as u32).era
}

/// The pictures' scale: halved where the map is zoomed out.
pub(crate) fn scale(gs: &GameState) -> u32 {
	if gs.scenario.map_zoomed != 0 { 2 } else { 1 }
}

/// The main screen.
pub(crate) fn screen<'a>(cx: &'a UiCx<'_>) -> &'a Console {
	cx.ui.windows.part::<Console>(cx.ui.console.id)
}

/// The surface's clip set to `rect` (Buffer::set_clip).
pub(crate) fn set_clip(cx: &mut UiCx<'_>, surface: SurfaceAt, rect: Option<&Clip>) {
	cx.with_surface(surface, |calls, s| {
		s.set_clip(calls.es(), rect);
	});
}

/// `f` of the engine's sprite `sprite` and the surface at `surface`, each
/// lent out of its place, with the engine's calls.
pub(crate) fn with_engine_sprite<T>(
	cx: &mut UiCx<'_>,
	sprite: civ3_engine::flc::SpriteRef,
	surface: SurfaceAt,
	f: impl FnOnce(&mut crate::state::EngineCalls<'_>, &mut Sprite, &Buffer) -> T,
) -> T {
	cx.engine(|calls, ui| {
		calls.with_sprite(sprite, |calls, sprite| match surface {
			SurfaceAt::Engine(s) => calls.with_surface(s, |calls, s| f(calls, sprite, s)),
			SurfaceAt::Form(form) => f(
				calls,
				sprite,
				&ui.windows.part::<GraphicWindow>(form).surface,
			),
		})
	})
}

/// `sprite` drawn on `surface` at (px, py) scaled by the map's zoom
/// (Sprite::draw_scaled).
pub(crate) fn draw_scaled(
	cx: &mut UiCx<'_>,
	sprite: &mut Sprite,
	surface: SurfaceAt,
	px: i32,
	py: i32,
) {
	let scale = scale(cx.gs);
	cx.with_surface(surface, |calls, s| {
		sprite.draw_scaled(calls, Some(s), px as u32, py as u32, 1, 1, scale, None);
	});
}

/// `sprite` drawn shaded with the resources' shade tables on `surface` at
/// (px, py), scaled by the map's zoom.
fn draw_shaded_scaled(
	cx: &mut UiCx<'_>,
	sprite: &mut Sprite,
	surface: SurfaceAt,
	px: i32,
	py: i32,
) {
	let scale = scale(cx.gs);
	cx.with_surface(surface, |calls, s| {
		let es = calls.es();
		let shade = es.resource_shade.take();
		sprite.draw_multi_table_dest_scaled(
			es,
			Some(s),
			px as u32,
			py as u32,
			shade.as_deref().unwrap_or_default(),
			1,
			1,
			scale,
			None,
		);
		calls.es().resource_shade = shade;
	});
}

/// The renderer's picture `index` of `sprites` drawn scaled by the map's
/// zoom (the original's `draw`).
fn draw(cx: &mut UiCx<'_>, sprites: SpriteSet, index: i32, surface: SurfaceAt, px: i32, py: i32) {
	with_sprite(cx, sprites, index, |cx, sprite| {
		draw_scaled(cx, sprite, surface, px, py)
	});
}

/// It drawn shaded (the original's `draw_shaded`).
fn draw_shaded(
	cx: &mut UiCx<'_>,
	sprites: SpriteSet,
	index: i32,
	surface: SurfaceAt,
	px: i32,
	py: i32,
) {
	with_sprite(cx, sprites, index, |cx, sprite| {
		draw_shaded_scaled(cx, sprite, surface, px, py)
	});
}

/// `f` of the engine's calls with the scenario's explosions' shade tables,
/// taken out of the scenario meanwhile (none where they are not made).
pub(crate) fn with_explosion_palette<T>(
	cx: &mut UiCx<'_>,
	f: impl FnOnce(&mut UiCx<'_>, &[u16]) -> T,
) -> T {
	let shades = cx.gs.scenario.explosion_palette.take();
	let result = f(cx, shades.as_deref().unwrap_or_default());
	cx.gs.scenario.explosion_palette = shades;
	result
}

/// `f` drawing on the renderer's own surface, lent into the engine's arena
/// for its length, by the engine surface's place it has meanwhile.
pub(crate) fn with_own_surface<T>(
	cx: &mut UiCx<'_>,
	f: impl FnOnce(&mut UiCx<'_>, SurfaceAt) -> T,
) -> T {
	let own = std::mem::take(&mut cx.gs.scenario.map.renderer.surface);
	let lent: BufferRef = cx.es.surfaces.insert(own);
	let result = f(cx, SurfaceAt::Engine(lent));
	cx.gs.scenario.map.renderer.surface = cx
		.es
		.surfaces
		.remove(lent)
		.expect("the renderer's surface lent");
	result
}

/// The renderer's area on the screen, right and bottom exclusive.
fn area(gs: &GameState) -> Clip {
	gs.scenario.map.renderer.area()
}

/// A diamond's four lines around the tile drawn at (px, py), as the
/// originals compute them: the zoom asked anew for each of the line's
/// sizes, of the game's map for the upper two and of the renderer's for
/// the lower two (the one map).
fn outline(cx: &mut UiCx<'_>, surface: SurfaceAt, px: i32, py: i32, color: u32) {
	let line = |cx: &mut UiCx<'_>, x0: i32, y0: i32, x1: i32, y1: i32| {
		cx.with_surface(surface, |calls, s| {
			s.line(
				calls.es(),
				x0 as u32,
				y0 as u32,
				x1 as u32,
				y1 as u32,
				color,
			);
		});
	};
	let (w, h) = (tile_width(cx.gs), tile_height(cx.gs));
	line(cx, px, py + h / 2, px + w / 2, py);
	line(cx, px + w / 2, py, px + w, py + h / 2);
	line(cx, px + w / 2, py + h, px + w, py + h / 2);
	line(cx, px, py + h / 2, px + w / 2, py + h);
}

/// The midpoints' pattern that leaves some diagonal neighbours unjoined:
/// the k-th neighbour's midpoint with the tile, by k.
fn unjoined(k: i32, mx: i32, my: i32) -> bool {
	if k == 1 || k == 2 {
		return (3 * mx - my) % 7 == 0 || (mx + 2 * my) % 5 == 0 || (7 * mx + my) % 11 == 0;
	}
	(3 * mx - my) % 5 == 0 || (mx - 2 * my) % 5 == 0
}

/// The game's generator seeded from the tile at (x, y) by `factor`, as the
/// pictures' draws seed it, and stepped `steps` times.
fn seeded(gs: &GameState, x: i32, y: i32, factor: u32, steps: u32) -> Civ3Random {
	let map = &gs.scenario.map;
	let index = ((map.width >> 1) as u32 * y as u32 + ((x as u32 & 0xffff) >> 1)) & 0xffff;
	let mut rng = Civ3Random {
		state: index * factor + map.seed as u32,
	};
	for _ in 0..steps {
		rng.step();
	}
	rng
}

// ------------------------------------------------------------- the tiles

/// A tile's layers drawn by `layers` (0x005f46e0, slot 19): the renderer's
/// slots of each layer the tile's parity leaves, in their order.
#[expect(clippy::too_many_arguments)]
pub fn draw_vert_tile(
	cx: &mut UiCx<'_>,
	player: i32,
	px: i32,
	py: i32,
	surface: SurfaceAt,
	neighbours: u32,
	x: i32,
	y: i32,
	mut layers: u32,
) {
	layers &= if (x as u32 + y as u32) & 1 != 0 {
		Civ3Painter::ODD_LAYERS
	} else {
		Civ3Painter::EVEN_LAYERS
	};
	if layers & 0x1 != 0 {
		draw_base_terrain(cx, x, y, surface, px, py, neighbours);
	}
	if layers & 0x4010 != 0 {
		draw_hills_and_mountains(cx, x, y, surface, px, py, layers);
	}
	if layers & 0x800 != 0 {
		draw_irrigation(cx, player, x, y, surface, px, py);
	}
	if layers & 0xe != 0 {
		draw_rivers(cx, x, y, surface, px, py, layers);
	}
	if layers & 0x40 != 0 {
		draw_tufts_and_rocks(cx, x, y, surface, px, py);
	}
	if layers & 0x20 != 0 {
		draw_forests_and_jungles(cx, x, y, surface, px, py);
	}
	if layers & 0x60 != 0 {
		let t = tile_xy(cx.gs, x, y);
		if t.is_landmark() != 0 {
			let terrain = t.terrain_type();
			draw_landmark_overlay_graphic(cx, terrain, surface, px, py);
		}
	}
	if layers & 0x200 != 0 {
		draw_territory_boundaries(cx, x, y, surface, px, py);
	}
	if layers & 0x400 != 0 {
		draw_roads(cx, player, x, y, surface, px, py);
		draw_railroads(cx, player, x, y, surface, px, py);
	}
	if layers & 0x80 != 0 {
		draw_misc_sprites(cx, player, x, y, surface, px, py);
	}
	if layers & 0x8000 != 0 {
		draw_pollution(cx, player, x, y, surface, px, py);
	}
	if layers & 0x1000 != 0 {
		draw_goods(cx, player, x, y, surface, px, py);
	}
	if layers & 0x2000 != 0 {
		draw_city_sprites(cx, player, x, y, surface, px, py);
	}
	// Civ3Painter leaves drawUnit (0x10000), drawStartLoc, and drawText
	// (0x100) empty. The console renders the units separately.
	if layers & 0x100 != 0 {
		draw_grid(cx, surface, px, py);
		draw_highlight(cx, surface, x, y, px, py);
	}
}

/// The tiles drawn (0x004c3210, slot 21): with (x, y) on the map, it and
/// its neighbours, each with the neighbour it faces of the tile (px, py)
/// is drawn at; else those under `rect` on the main screen, clipped to it,
/// or with none the tiles the screen shows, each with the neighbours
/// `player` sees (all for none). Wrapped, slot 19 of each.
#[expect(clippy::too_many_arguments)]
pub fn delegate_paint(
	cx: &mut UiCx<'_>,
	player: i32,
	px: i32,
	py: i32,
	surface: SurfaceAt,
	rect: Option<&Clip>,
	x: i32,
	y: i32,
	layers: u32,
) {
	reset_clip(cx, surface);
	let around = cx.gs.scenario.map.in_bounds(x, y);
	// The corners that the screen's tiles under the rectangle go into: the
	// first's x and y, the last's.
	let (x0, y0, x1, y1) = if around {
		let x1 = if y == cx.gs.scenario.map.height - 1 {
			x + 2
		} else {
			x + 1
		};
		(x - 1, y - 1, x1, y + 1)
	} else if let Some(clip) = rect {
		let id = cx.ui.console.id;
		let (x0, y0, _) = Console::pixel_to_tile(cx, id, clip.left, clip.top);
		let (x1, y1, _) = Console::pixel_to_tile(cx, id, clip.right, clip.bottom);
		set_clip(cx, surface, Some(clip));
		(x0, y0, x1, y1)
	} else {
		let screen = screen(cx);
		(
			screen.screen_tile_left,
			screen.screen_tile_top,
			screen.screen_tile_right,
			screen.screen_tile_bottom,
		)
	};
	for ty in y0..=y1 {
		for tx in x0..=x1 {
			let gs = &*cx.gs;
			if !gs.scenario.map.in_bounds(wrap_x(gs, tx), wrap_y(gs, ty)) {
				continue;
			}
			let (neighbours, sx, sy) = if around {
				// Which neighbour of (x, y) the tile is, as the bits of a
				// tile's sides [guess].
				let mut n = if tx < x { 4 } else { 0xf };
				if tx > x {
					n &= 2;
				}
				if ty < y {
					n &= 8;
				}
				if ty > y {
					n &= 1;
				}
				let w = tile_width(gs);
				let sx = (px as u32 + (w / 2) as u32 * (tx as u32 - x as u32 - 1)) as i32;
				let h = tile_height(gs);
				let sy = (py as u32 + (h / 2) as u32 * (ty as u32 - y as u32 - 1)) as i32;
				(n, sx, sy)
			} else {
				let (wx, wy) = (wrap_x(gs, tx), wrap_y(gs, ty));
				let neighbours = if (wx + wy) as u32 & 1 != 0 {
					// The four neighbours on the tile's sides, each that the
					// player has seen.
					let mut n = 0;
					for k in 0..4 {
						let nx = wrap_x(gs, tx + k / 2 - (k & 1));
						let ny = wrap_y(gs, ty + (k + 1) / 2 - 1);
						if gs.scenario.map.in_bounds(nx, ny) {
							n |= u32::from(seen(gs, player, nx, ny)) << k;
						}
					}
					n
				} else {
					u32::from(seen(gs, player, wx, wy))
				};
				let screen = screen(cx);
				let (w, h) = (tile_width(gs), tile_height(gs));
				let (scroll_x, scroll_y) = (screen.scroll_x, screen.scroll_y);
				let sx = ((tx as u32 - screen.screen_tile_left as u32 - 1) * (w / 2) as u32
					- (scroll_x % (w / 2)) as u32) as i32;
				let sy = ((ty as u32 - screen.screen_tile_top as u32 - 1) * (h / 2) as u32
					- (scroll_y % (h / 2)) as u32) as i32;
				(neighbours, sx, sy)
			};
			let (tile_x, tile_y) = (wrap_x(gs, tx), wrap_y(gs, ty));
			draw_vert_tile(
				cx, player, sx, sy, surface, neighbours, tile_x, tile_y, layers,
			);
		}
	}
}

/// The terrain (0x005f4990, slot 6): the art of the tile below (x, y)
/// where it is on the map, by slot 24, with the neighbours and whether
/// (x, y) is a landmark; then on a map that does not wrap north to south
/// and has its flag 4, the polar caps on the two rows at each end, by the
/// game's generator seeded from the tile (8 pictures a row).
pub fn draw_base_terrain(
	cx: &mut UiCx<'_>,
	x: i32,
	y: i32,
	surface: SurfaceAt,
	px: i32,
	py: i32,
	neighbours: u32,
) {
	let gs = &*cx.gs;
	let map = &gs.scenario.map;
	let below = wrap_y(gs, y + 1);
	if (0..map.width).contains(&x) && (0..map.height).contains(&below) {
		let art = tile_xy(gs, x, below).art_vert() as u32;
		let landmark = tile_xy(gs, x, y).is_landmark() != 0;
		draw_base_terrain_sprite(
			cx,
			art as i32 >> 8,
			(art & 0xff) as i32,
			surface,
			px,
			py,
			neighbours,
			landmark,
		);
	}
	// Each tile chooses one of eight icecap pictures deterministically
	// from its index and the map seed.
	let gs = &*cx.gs;
	let map = &gs.scenario.map;
	let flags = map.wrap_flags;
	if flags & Civ3World::WRAPS_Y != 0 || flags & Civ3World::POLAR_ICECAPS == 0 {
		return;
	}
	let mut rng = seeded(gs, x, y, 21031, 0);
	let r = rng.draw(8) & 0xffff;
	let (w, h) = (tile_width(gs), tile_height(gs));
	if (0..2).contains(&y) {
		let picture = r + if y == 1 { 8 } else { 0 };
		draw_polar_ice_sprite(cx, picture, surface, px - w / 2, py - h / 2);
		return;
	}
	let height = map.height;
	if y < height - 2 || y >= height {
		return;
	}
	let picture = r + 0x10 + if y == height - 2 { 8 } else { 0 };
	draw_polar_ice_sprite(cx, picture, surface, px - w / 2, py + h / 2);
}

/// The forests, jungles and marshes (0x005f6370, slot 8): of a tile of one
/// of them, a picture drawn by the game's generator seeded from the tile,
/// small where a diagonal neighbour is coast or hills and the like, of a
/// kind by the base terrain, by slots 28 to 30 (forests, with whether it is
/// a landmark), 39 and 40 (jungles) and 43 and 44 (marshes).
pub fn draw_forests_and_jungles(
	cx: &mut UiCx<'_>,
	x: i32,
	y: i32,
	surface: SurfaceAt,
	px: i32,
	py: i32,
) {
	let gs = &*cx.gs;
	let t = tile_xy(gs, x, y);
	let terrain = t.terrain_type();
	if terrain != Tile::FOREST && terrain != Tile::JUNGLE && terrain != Tile::MARSH {
		return;
	}
	let mut rng = seeded(gs, x, y, 1313, 4);
	// The small pictures where a diagonal neighbour is coast, or one of the
	// two to the east and the north is hills, a volcano or mountains.
	let small = (0..4).any(|k| {
		let nx = wrap_x(gs, x + 1 - 2 * (k / 2));
		let ny = wrap_y(gs, y - 1 + ((k + 1) & 2));
		if !gs.scenario.map.in_bounds(nx, ny) {
			return false;
		}
		let n = tile_xy(gs, nx, ny).terrain_type();
		n == Tile::COAST
			|| ((k == 0 || k == 3)
				&& (n == Tile::HILLS || n == Tile::VOLCANO || n == Tile::MOUNTAINS))
	});
	// The pictures' kind by the base terrain: plains 1, tundra 2, grassland,
	// marsh and volcano 0; desert and the rest the original's py, which its
	// frame holds where the variable would be.
	let kind = match t.base_terrain() {
		Tile::PLAINS => 1,
		Tile::TUNDRA => 2,
		Tile::GRASSLAND | Tile::VOLCANO | Tile::MARSH => 0,
		_ => py,
	};
	let landmark = t.is_landmark() != 0;
	type Vegetation = fn(&mut UiCx<'_>, i32, i32, SurfaceAt, i32, i32);
	let pine = t.is_evergreen_forest();
	if terrain == Tile::FOREST {
		type Forests = fn(&mut UiCx<'_>, i32, i32, SurfaceAt, i32, i32, bool);
		let (slot, pictures): (Forests, u32) = if pine {
			(draw_forest_pine_sprite, 12)
		} else if small {
			(draw_forest_small_sprite, 10)
		} else {
			(draw_forest_large_sprite, 8)
		};
		let picture = rng.draw(pictures) & 0xffff;
		slot(cx, kind, picture, surface, px, py - 12, landmark);
	} else if terrain == Tile::JUNGLE {
		let (slot, pictures): (Vegetation, u32) = if small {
			(draw_jungle_small_sprite, 12)
		} else {
			(draw_jungle_large_sprite, 8)
		};
		let picture = rng.draw(pictures) & 0xffff;
		slot(cx, kind, picture, surface, px, py - 12);
	} else if terrain == Tile::MARSH {
		let (slot, pictures): (Vegetation, u32) = if small {
			(draw_marsh_small_sprite, 10)
		} else {
			(draw_marsh_large_sprite, 8)
		};
		let picture = rng.draw(pictures) & 0xffff;
		slot(cx, kind, picture, surface, px, py - 12);
	}
}

/// The mountains, hills and volcanoes (0x005f4be0, slot 10): of a tile of
/// one of them, its corners joined to its high diagonal neighbours (but for
/// the midpoints' pattern, as irrigation's), its pictures' kind
/// (snow-capped 3, else by the forests and jungles around it, a draw of the
/// game's generator on a tie), and by `layers` slot 42, 37 or 45, raised.
pub fn draw_hills_and_mountains(
	cx: &mut UiCx<'_>,
	x: i32,
	y: i32,
	surface: SurfaceAt,
	px: i32,
	py: i32,
	layers: u32,
) {
	let gs = &*cx.gs;
	let terrain = |tx: i32, ty: i32| tile_xy(gs, tx, ty).terrain_type();
	let high = |tx: i32, ty: i32| {
		let t = terrain(tx, ty);
		t == Tile::MOUNTAINS || t == Tile::HILLS || t == Tile::VOLCANO
	};
	if !high(x, y) {
		return;
	}
	// The corners joined to its high diagonal neighbours.
	let mut corners = 0u32;
	for k in 0..4 {
		let nx = wrap_x(gs, x + 2 * (k & 1) - 1);
		let ny = wrap_y(gs, y + 2 * (k / 2) - 1);
		if !gs.scenario.map.in_bounds(nx, ny)
			|| !high(nx, ny)
			|| unjoined(k, (x + nx) / 2, (ny + y) / 2)
		{
			continue;
		}
		corners |= 1 << k;
	}
	// The pictures' kind: snow-capped mountains 3; else by the diagonal
	// neighbours, 0 where one is other than forest, jungle or high, or none
	// is forest or jungle, 1 for more forests, 2 for more jungles, and a
	// draw of the generator seeded from the tile on a tie.
	let kind = if terrain(x, y) == Tile::MOUNTAINS && tile_xy(gs, x, y).is_snowy_mountain() {
		3
	} else {
		let mut rng = seeded(gs, x, y, 121472, 4);
		let mut other = false;
		let (mut forests, mut jungles) = (0, 0);
		for k in 0..4 {
			let nx = wrap_x(gs, x + 1 - 2 * (k / 2));
			let ny = wrap_y(gs, y - 1 + ((k + 1) & 2));
			if !gs.scenario.map.in_bounds(nx, ny) {
				continue;
			}
			let t = terrain(nx, ny);
			if t == Tile::FOREST {
				forests += 1;
			} else if t == Tile::JUNGLE {
				jungles += 1;
			} else if t != Tile::HILLS && t != Tile::VOLCANO && t != Tile::MOUNTAINS {
				other = true;
			}
		}
		if other || (forests == 0 && jungles == 0) {
			0
		} else if forests > jungles {
			1
		} else if forests < jungles || rng.draw(2) & 0xffff != 0 {
			2
		} else {
			1
		}
	};
	let t = terrain(x, y);
	let zoomed = gs.scenario.map.is_zoomed(gs);
	let landmark = tile_xy(gs, x, y).is_landmark() != 0;
	if layers & 0x10 != 0 && t == Tile::MOUNTAINS {
		let up = if zoomed { 12 } else { 24 };
		draw_mountain_sprite(cx, kind, corners as i32, surface, px, py - up, landmark);
	} else if layers & 0x4000 != 0 && t == Tile::HILLS {
		let up = if zoomed { 4 } else { 8 };
		draw_hill_sprite(cx, kind, corners as i32, surface, px, py - up, landmark);
	} else if layers & 0x10 != 0 && t == Tile::VOLCANO {
		// The volcano keeps its corners in the tile [guess: for its smoke].
		let tile = cx.gs.scenario.map.tile_xy(x, y);
		cx.gs.tiles[tile].shake = corners as i32;
		let up = if zoomed { 12 } else { 24 };
		draw_volcano_sprite(cx, kind, corners as i32, surface, px, py - up);
	}
}

/// The rivers and flood plains (0x005f53d0, slot 15): the rivers of the
/// four neighbours on its sides that run into the tile, the flood plains'
/// among them by slot 27, then by `layers` (2 where nothing on the
/// neighbours blocks them, 4 where something does) slot 51 of the rivers,
/// picture by a draw of the game's generator seeded from the tile above,
/// or the mouth where one river ends by the sea.
pub fn draw_rivers(
	cx: &mut UiCx<'_>,
	x: i32,
	y: i32,
	surface: SurfaceAt,
	px: i32,
	py: i32,
	layers: u32,
) {
	let gs = &*cx.gs;
	let mut rng = seeded(gs, x, y - 1, 0x845fed, 4);
	let mut variant = rng.draw(2) & 0xffff;
	let at = |tx: i32, ty: i32| tile_xy(gs, tx, ty);
	// The rivers of the four neighbours on its sides that run into the
	// tile, and of those the flood plains'; whether one has what a river
	// runs under (`blocked` [guess]: a city, a building, an improvement of
	// the tile's, a camp, a hut, or by some rivers mountains); whether one
	// is coast; and the features' bits 24 to 27 of their sides.
	let (mut rivers, mut floods) = (0u32, 0u32);
	let (mut blocked, mut coast, mut features) = (false, false, false);
	// What a river runs under on the neighbour (tx, ty).
	let under = |tx: i32, ty: i32, second_barricade: bool| {
		let t = at(tx, ty);
		let mut b = t.has_airfield(0);
		b |= t.has_radar(0);
		b |= t.has_outpost(0);
		b |= t.has_fortress(0);
		b |= t.has_barricade(0);
		b |= t.has_goody_hut(0);
		b |= t.has_barbarian_camp(0);
		if second_barricade {
			b |= t.has_barricade(0);
		}
		b |= t.ruins() != 0;
		b
	};
	let city_or_colony = |tx: i32, ty: i32| {
		let city = at(tx, ty).has_city();
		at(tx, ty).has_colony() || city
	};
	let high = |tx: i32, ty: i32| {
		let t = at(tx, ty).terrain_type();
		t == Tile::MOUNTAINS || t == Tile::VOLCANO
	};
	let river_bits = |tx: i32, ty: i32| at(tx, ty).rivers();
	let flood = |tx: i32, ty: i32| at(tx, ty).terrain_type() == Tile::FLOOD_PLAIN;
	let coastal = |tx: i32, ty: i32| at(tx, ty).base_terrain() == Tile::COAST;
	let feature = |tx: i32, ty: i32, bit: u32| (at(tx, ty).features() >> bit) & 1 != 0;
	let map = &gs.scenario.map;
	// North (x, y - 1).
	let (tx, ty) = (wrap_x(gs, x), wrap_y(gs, y - 1));
	if map.in_bounds(tx, ty) {
		let f = flood(tx, ty);
		if river_bits(tx, ty) & 0x08 != 0 {
			rivers = 2;
			if f {
				floods = 2;
			}
		}
		if river_bits(tx, ty) & 0x20 != 0 {
			rivers |= 1;
			if f {
				floods |= 1;
			}
		}
		blocked = city_or_colony(tx, ty);
		blocked |= under(tx, ty, true);
		features = feature(tx, ty, 27);
	}
	// West (x - 1, y): its flood plain's bit 1 lost [the original sets its
	// flag instead of the mask's bit].
	let (tx, ty) = (wrap_x(gs, x - 1), wrap_y(gs, y));
	if map.in_bounds(tx, ty) {
		let f = flood(tx, ty);
		if river_bits(tx, ty) & 0x02 != 0 {
			rivers |= 1;
			blocked |= high(tx, ty);
		}
		if river_bits(tx, ty) & 0x08 != 0 {
			rivers |= 4;
			if f {
				floods |= 4;
			}
		}
		blocked |= city_or_colony(tx, ty);
		blocked |= under(tx, ty, false);
		coast |= coastal(tx, ty);
		features |= feature(tx, ty, 26);
	}
	// East (x + 1, y).
	let (tx, ty) = (wrap_x(gs, x + 1), wrap_y(gs, y));
	if map.in_bounds(tx, ty) {
		let f = flood(tx, ty);
		if river_bits(tx, ty) & 0x20 != 0 {
			rivers |= 8;
			if f {
				floods |= 8;
			}
		}
		if river_bits(tx, ty) & 0x80 != 0 {
			rivers |= 2;
			if f {
				floods |= 2;
			}
			blocked |= high(tx, ty);
		}
		blocked |= city_or_colony(tx, ty);
		blocked |= under(tx, ty, false);
		coast |= coastal(tx, ty);
		features |= feature(tx, ty, 25);
	}
	// South (x, y + 1).
	let (tx, ty) = (wrap_x(gs, x), wrap_y(gs, y + 1));
	if map.in_bounds(tx, ty) {
		let f = flood(tx, ty);
		if river_bits(tx, ty) & 0x02 != 0 {
			rivers |= 8;
			if f {
				floods |= 8;
			}
		}
		if river_bits(tx, ty) & 0x80 != 0 {
			rivers |= 4;
			if f {
				floods |= 4;
			}
		}
		// Mountains, a volcano (asked apart) or a city.
		let here = at(tx, ty).terrain_type() == Tile::MOUNTAINS
			|| at(tx, ty).terrain_type() == Tile::VOLCANO
			|| at(tx, ty).has_city();
		blocked |= at(tx, ty).has_colony() || here;
		blocked |= under(tx, ty, false);
		coast |= coastal(tx, ty);
		features |= feature(tx, ty, 24);
	}
	if floods != 0 {
		if layers & 0x8 != 0 {
			draw_flood_plain_sprite(cx, floods as i32, surface, px, py);
		}
		variant = 0;
	}
	// A river's end (one side only) is its mouth where no neighbour is coast.
	let picture = if rivers.is_power_of_two() {
		i32::from(!coast)
	} else {
		variant
	};
	if rivers == 0 && !features {
		return;
	}
	if (layers & 0x2 != 0 && !blocked) || (layers & 0x4 != 0 && blocked) {
		draw_river_sprite(cx, rivers as i32, picture, surface, px, py);
	}
}

// ---------------------------------------------------------------- the art

/// What more a file of the art needs: the fog's pixels the exe's own, the
/// territory's two colours transparent.
#[derive(Clone, Copy, PartialEq, Eq)]
enum Special {
	None,
	Fog,
	Territory,
}

/// Where the renderer keeps the name of a file it read last.
#[derive(Clone, Copy)]
enum Cached {
	Art(usize),
	River(usize),
	Terrain(usize),
}

fn cached_path(painter: &mut Civ3Painter, at: Cached) -> &mut FixedString<0x104> {
	match at {
		Cached::Art(k) => &mut painter.cached_art_paths[k],
		Cached::River(k) => &mut painter.cached_river_paths[k],
		Cached::Terrain(k) => &mut painter.cached_terrain_paths[k],
	}
}

/// A file of the terrain's art: its name (in one of the exe's three tables
/// of names, or among art_names), the renderer's copy of the name it last
/// read, what more the file needs, and its runs of sprites. Where the name
/// read is kept, where not at `loaded`: the original keeps one file's at
/// another's, so that both are read every time.
struct Art {
	file: &'static [u8],
	loaded: Cached,
	special: Special,
	runs: usize,
	kept: Option<Cached>,
}

const fn art(file: &'static [u8], loaded: Cached, special: Special, count: usize) -> Art {
	Art {
		file,
		loaded,
		special,
		runs: count,
		kept: None,
	}
}

/// A run of sprites cut from the picture, row by row: the first's place in
/// the renderer, its corner in the picture, their size, how many across and
/// down, and the step in the renderer from one to the next across and
/// down.
struct Run {
	sprites: SpriteSet,
	first: u32,
	x: i32,
	y: i32,
	w: i32,
	h: i32,
	cols: i32,
	rows: i32,
	col_step: u32,
	row_step: u32,
}

#[expect(
	clippy::too_many_arguments,
	reason = "The sprite table lists each field of a Run in order."
)]
const fn run(
	sprites: SpriteSet,
	first: u32,
	x: i32,
	y: i32,
	w: i32,
	h: i32,
	cols: i32,
	rows: i32,
	col_step: u32,
	row_step: u32,
) -> Run {
	Run {
		sprites,
		first,
		x,
		y,
		w,
		h,
		cols,
		rows,
		col_step,
		row_step,
	}
}

use source_literals::{ART_LOW_TERRAIN_FILES, ART_RIVER_FILES, ART_TERRAIN_FILES};

const ARTS: [Art; 57] = [
	art(
		ART_TERRAIN_FILES.value[0],
		Cached::Terrain(0),
		Special::None,
		1,
	),
	art(
		ART_TERRAIN_FILES.value[1],
		Cached::Terrain(1),
		Special::None,
		1,
	),
	art(
		ART_TERRAIN_FILES.value[2],
		Cached::Terrain(2),
		Special::None,
		1,
	),
	art(
		ART_TERRAIN_FILES.value[3],
		Cached::Terrain(3),
		Special::None,
		1,
	),
	art(
		ART_TERRAIN_FILES.value[4],
		Cached::Terrain(4),
		Special::None,
		1,
	),
	art(
		ART_TERRAIN_FILES.value[5],
		Cached::Terrain(5),
		Special::None,
		1,
	),
	art(
		ART_TERRAIN_FILES.value[6],
		Cached::Terrain(6),
		Special::None,
		1,
	),
	art(
		ART_TERRAIN_FILES.value[7],
		Cached::Terrain(7),
		Special::None,
		1,
	),
	art(
		ART_TERRAIN_FILES.value[8],
		Cached::Terrain(8),
		Special::None,
		1,
	),
	art(
		ART_LOW_TERRAIN_FILES.value[0],
		Cached::Art(22),
		Special::None,
		1,
	),
	art(
		ART_LOW_TERRAIN_FILES.value[1],
		Cached::Art(23),
		Special::None,
		1,
	),
	art(
		ART_LOW_TERRAIN_FILES.value[2],
		Cached::Art(24),
		Special::None,
		1,
	),
	art(
		ART_LOW_TERRAIN_FILES.value[3],
		Cached::Art(25),
		Special::None,
		1,
	),
	art(
		ART_LOW_TERRAIN_FILES.value[4],
		Cached::Art(26),
		Special::None,
		1,
	),
	art(
		ART_LOW_TERRAIN_FILES.value[5],
		Cached::Art(27),
		Special::None,
		1,
	),
	art(
		ART_LOW_TERRAIN_FILES.value[6],
		Cached::Art(28),
		Special::None,
		1,
	),
	art(
		ART_LOW_TERRAIN_FILES.value[7],
		Cached::Art(29),
		Special::None,
		1,
	),
	art(
		ART_LOW_TERRAIN_FILES.value[8],
		Cached::Art(30),
		Special::None,
		1,
	),
	art(ART_NAMES.polar_icecaps, Cached::Art(36), Special::None, 1),
	art(ART_NAMES.hills, Cached::Art(8), Special::None, 1),
	art(ART_NAMES.forest_hills, Cached::Art(9), Special::None, 1),
	art(ART_NAMES.jungle_hills, Cached::Art(10), Special::None, 1),
	art(ART_NAMES.landmark_hills, Cached::Art(19), Special::None, 1),
	art(ART_NAMES.fog, Cached::Art(3), Special::Fog, 1),
	art(ART_NAMES.flood_plains, Cached::Art(2), Special::None, 1),
	art(ART_RIVER_FILES.value[0], Cached::River(0), Special::None, 1),
	art(ART_RIVER_FILES.value[1], Cached::River(1), Special::None, 1),
	art(ART_NAMES.waterfalls, Cached::Art(45), Special::None, 1),
	art(
		ART_NAMES.desert_irrigation,
		Cached::Art(11),
		Special::None,
		1,
	),
	art(
		ART_NAMES.plains_irrigation,
		Cached::Art(13),
		Special::None,
		1,
	),
	art(
		ART_NAMES.grass_irrigation,
		Cached::Art(12),
		Special::None,
		1,
	),
	art(
		ART_NAMES.tundra_irrigation,
		Cached::Art(14),
		Special::None,
		1,
	),
	art(ART_NAMES.volcanoes, Cached::Art(32), Special::None, 1),
	art(
		ART_NAMES.forest_volcanoes,
		Cached::Art(33),
		Special::None,
		1,
	),
	art(
		ART_NAMES.jungle_volcanoes,
		Cached::Art(34),
		Special::None,
		1,
	),
	art(ART_NAMES.snow_volcanoes, Cached::Art(35), Special::None, 1),
	Art {
		file: ART_NAMES.marsh,
		loaded: Cached::Art(31),
		special: Special::None,
		runs: 3,
		kept: Some(Cached::Art(4)),
	},
	art(
		ART_NAMES.landmark_mountains,
		Cached::Art(20),
		Special::None,
		1,
	),
	art(ART_NAMES.mountains, Cached::Art(15), Special::None, 1),
	art(
		ART_NAMES.forest_mountains,
		Cached::Art(16),
		Special::None,
		1,
	),
	art(
		ART_NAMES.jungle_mountains,
		Cached::Art(17),
		Special::None,
		1,
	),
	art(ART_NAMES.snow_mountains, Cached::Art(18), Special::None, 1),
	art(ART_NAMES.roads, Cached::Art(40), Special::None, 1),
	art(ART_NAMES.railroads, Cached::Art(39), Special::None, 1),
	art(ART_NAMES.territory, Cached::Art(42), Special::Territory, 1),
	art(
		ART_NAMES.landmark_forests,
		Cached::Art(21),
		Special::None,
		4,
	),
	art(
		ART_NAMES.grassland_forests,
		Cached::Art(4),
		Special::None,
		6,
	),
	art(ART_NAMES.plains_forests, Cached::Art(5), Special::None, 3),
	art(ART_NAMES.tundra_forests, Cached::Art(6), Special::None, 3),
	art(ART_NAMES.landmarks, Cached::Art(46), Special::None, 1),
	art(ART_NAMES.yields, Cached::Art(43), Special::None, 3),
	art(ART_NAMES.huts, Cached::Art(7), Special::None, 2),
	art(ART_NAMES.buildings, Cached::Art(41), Special::None, 5),
	art(ART_NAMES.pollution, Cached::Art(37), Special::None, 1),
	art(ART_NAMES.craters, Cached::Art(38), Special::None, 1),
	art(ART_NAMES.airfields, Cached::Art(0), Special::None, 3),
	art(
		ART_NAMES.airfields_shadows,
		Cached::Art(1),
		Special::None,
		3,
	),
];

const VICTORY_ART: Art = art(ART_NAMES.victory, Cached::Art(44), Special::None, 1);

use SpriteSet as S;

const RUNS: [Run; 83] = [
	run(S::TerrainSprites, 0, 0, 0, 128, 64, 9, 9, 1, 9),
	run(S::TerrainSprites, 81, 0, 0, 128, 64, 9, 9, 1, 9),
	run(S::TerrainSprites, 162, 0, 0, 128, 64, 9, 9, 1, 9),
	run(S::TerrainSprites, 243, 0, 0, 128, 64, 9, 9, 1, 9),
	run(S::TerrainSprites, 324, 0, 0, 128, 64, 9, 9, 1, 9),
	run(S::TerrainSprites, 405, 0, 0, 128, 64, 9, 9, 1, 9),
	run(S::TerrainSprites, 486, 0, 0, 128, 64, 9, 9, 1, 9),
	run(S::TerrainSprites, 567, 0, 0, 128, 64, 9, 9, 1, 9),
	run(S::TerrainSprites, 648, 0, 0, 128, 64, 9, 9, 1, 9),
	run(S::LandmarkTerrainSprites, 0, 0, 0, 128, 64, 9, 9, 1, 9),
	run(S::LandmarkTerrainSprites, 81, 0, 0, 128, 64, 9, 9, 1, 9),
	run(S::LandmarkTerrainSprites, 162, 0, 0, 128, 64, 9, 9, 1, 9),
	run(S::LandmarkTerrainSprites, 243, 0, 0, 128, 64, 9, 9, 1, 9),
	run(S::LandmarkTerrainSprites, 324, 0, 0, 128, 64, 9, 9, 1, 9),
	run(S::LandmarkTerrainSprites, 405, 0, 0, 128, 64, 9, 9, 1, 9),
	run(S::LandmarkTerrainSprites, 486, 0, 0, 128, 64, 9, 9, 1, 9),
	run(S::LandmarkTerrainSprites, 567, 0, 0, 128, 64, 9, 9, 1, 9),
	run(S::LandmarkTerrainSprites, 648, 0, 0, 128, 64, 9, 9, 1, 9),
	run(S::PolarIcecapTiles, 0, 0, 0, 128, 64, 8, 4, 1, 8),
	run(S::HillSprites, 0, 0, 0, 128, 72, 4, 4, 1, 4),
	run(S::HillSprites, 16, 0, 0, 128, 72, 4, 4, 1, 4),
	run(S::HillSprites, 32, 0, 0, 128, 72, 4, 4, 1, 4),
	run(S::LandmarkHills, 0, 0, 0, 128, 72, 4, 4, 1, 4),
	run(S::FogTiles, 0, 0, 0, 128, 64, 9, 9, 1, 9),
	run(S::FloodPlainTiles, 0, 0, 0, 128, 64, 4, 4, 1, 4),
	run(S::RiverSprites, 0, 0, 0, 128, 64, 4, 4, 2, 8),
	run(S::RiverSprites, 1, 0, 0, 128, 64, 4, 4, 2, 8),
	run(S::WaterfallTiles, 0, 0, 0, 128, 64, 4, 1, 1, 0),
	run(S::IrrigationTiles, 0, 0, 0, 128, 64, 4, 4, 1, 4),
	run(S::IrrigationTiles, 16, 0, 0, 128, 64, 4, 4, 1, 4),
	run(S::IrrigationTiles, 32, 0, 0, 128, 64, 4, 4, 1, 4),
	run(S::IrrigationTiles, 48, 0, 0, 128, 64, 4, 4, 1, 4),
	run(S::VolcanoTiles, 0, 0, 0, 128, 88, 4, 4, 1, 4),
	run(S::VolcanoTiles, 16, 0, 0, 128, 88, 4, 4, 1, 4),
	run(S::VolcanoTiles, 32, 0, 0, 128, 88, 4, 4, 1, 4),
	run(S::VolcanoTiles, 48, 0, 0, 128, 88, 4, 4, 1, 4),
	run(S::LargeMarsh, 0, 0, 0, 128, 88, 4, 3, 1, 4),
	run(S::SmallMarsh, 4, 512, 176, 128, 88, 1, 1, 0, 0),
	run(S::SmallMarsh, 5, 0, 264, 128, 88, 5, 1, 1, 0),
	run(S::LandmarkMountains, 0, 0, 0, 128, 88, 4, 4, 1, 4),
	run(S::MountainTiles, 0, 0, 0, 128, 88, 4, 4, 1, 4),
	run(S::MountainTiles, 16, 0, 0, 128, 88, 4, 4, 1, 4),
	run(S::MountainTiles, 32, 0, 0, 128, 88, 4, 4, 1, 4),
	run(S::MountainTiles, 48, 0, 0, 128, 88, 4, 4, 1, 4),
	run(S::RoadTiles, 0, 0, 0, 128, 64, 16, 16, 1, 16),
	run(S::RailroadTiles, 0, 0, 0, 128, 64, 16, 17, 1, 16),
	run(S::BorderSprites, 0, 0, 0, 128, 72, 2, 4, 1, 2),
	run(S::LandmarkLargeForests, 0, 0, 0, 128, 88, 4, 3, 1, 4),
	run(S::LandmarkSmallForests, 4, 512, 176, 128, 88, 2, 1, 1, 0),
	run(S::LandmarkSmallForests, 6, 0, 264, 128, 88, 6, 2, 1, 4),
	run(S::LandmarkPines, 6, 0, 440, 128, 88, 6, 1, 1, 0),
	run(S::LargeJungles, 0, 0, 0, 128, 88, 4, 3, 1, 4),
	run(S::SmallJungles, 4, 512, 176, 128, 88, 2, 1, 1, 0),
	run(S::SmallJungles, 6, 0, 264, 128, 88, 6, 1, 1, 0),
	run(S::LargeForests, 0, 0, 352, 128, 88, 4, 2, 1, 4),
	run(S::SmallForests, 0, 0, 528, 128, 88, 5, 2, 1, 5),
	run(S::PineForests, 0, 0, 704, 128, 88, 6, 2, 1, 6),
	run(S::LargeForests, 8, 0, 352, 128, 88, 4, 2, 1, 4),
	run(S::SmallForests, 10, 0, 528, 128, 88, 5, 2, 1, 5),
	run(S::PineForests, 12, 0, 704, 128, 88, 6, 2, 1, 6),
	run(S::LargeForests, 16, 0, 352, 128, 88, 4, 2, 1, 4),
	run(S::SmallForests, 20, 0, 528, 128, 88, 5, 2, 1, 5),
	run(S::PineForests, 24, 0, 704, 128, 88, 6, 2, 1, 6),
	run(S::LandmarkMarkers, 0, 0, 0, 128, 64, 1, 7, 0, 1),
	run(S::GrasslandYields, 0, 0, 0, 128, 64, 3, 3, 1, 3),
	run(S::DesertYields, 0, 0, 192, 128, 64, 3, 2, 1, 15),
	run(S::FloodPlainYields, 0, 0, 320, 128, 64, 3, 1, 1, 0),
	run(S::GoodyHuts, 0, 0, 0, 128, 64, 3, 2, 1, 3),
	run(S::GoodyHuts, 6, 0, 128, 128, 64, 2, 1, 1, 0),
	run(S::Fortresses, 0, 0, 0, 128, 64, 1, 4, 0, 1),
	run(S::Colonies, 0, 128, 0, 128, 64, 1, 4, 0, 1),
	run(S::CampSprite, 0, 256, 0, 128, 64, 1, 1, 0, 0),
	run(S::MineSprite, 0, 256, 64, 128, 64, 1, 1, 0, 0),
	run(S::Barricades, 0, 384, 0, 128, 64, 1, 4, 0, 1),
	run(S::PollutionTiles, 0, 0, 0, 128, 64, 5, 5, 1, 5),
	run(S::CraterTiles, 0, 0, 0, 128, 64, 5, 5, 1, 5),
	run(S::Airfields, 0, 0, 0, 128, 64, 2, 1, 1, 0),
	run(S::OutpostSprites, 0, 0, 64, 128, 128, 3, 1, 1, 0),
	run(S::RadarSprites, 0, 0, 192, 128, 128, 1, 1, 0, 0),
	run(S::AirfieldShadows, 0, 0, 0, 128, 64, 2, 1, 1, 0),
	run(S::OutpostShadows, 0, 0, 64, 128, 128, 3, 1, 1, 0),
	run(S::RadarShadows, 0, 0, 192, 128, 128, 1, 1, 0, 0),
	run(S::VictorySprite, 0, 0, 0, 128, 64, 1, 1, 0, 0),
];

/// The map's art read (0x004c5a10, slot 72, C3X's
/// Map_Renderer_load_images): of each of the terrain's files that the
/// scenario resolves to another than it read last, the picture read and
/// cut into the renderer's sprites (the fog's pixels the exe's own, the
/// territory's two colours transparent); then the resources' and their
/// shadows' cells anew, where the scenario has goods.
pub fn load_sprites(cx: &mut UiCx<'_>) {
	// The picture's surface, a frame's, zero-filled and constructed, and
	// destroyed at the end.
	let mut surface = Buffer::new(cx);
	let mut run_at = 0usize;
	let all = ARTS.iter().chain(std::iter::once(&VICTORY_ART));
	for art in all {
		let path = civ3_game::scenario::Scenario::resolve(&mut cx.rules(), art.file, true).to_vec();
		let loaded = cached_path(&mut cx.gs.scenario.map.renderer, art.loaded);
		// A file the renderer has read last keeps its sprites.
		if same_ignoring_case(&path, loaded.view()) {
			run_at += art.runs;
			continue;
		}
		let kept = art.kept.unwrap_or(art.loaded);
		cached_path(&mut cx.gs.scenario.map.renderer, kept).assign(&path);
		surface.load_pcx(cx, &path, None, 0, 0x100, 2);
		if art.special == Special::Fog {
			// The original keeps the scenario file's palette and dimensions
			// and replaces only its pixel indices (0xa2000 bytes at
			// 0x00686468, identical to the decoded base install's
			// FogOfWar.pcx). Without a jgl surface it writes at the read's
			// result, taken as an address, where nothing here is: that ends
			// the game.
			let Some(jgl) = surface.jgl_buffer else {
				civ3_core::log::fatal(format_args!("offset into a null byte buffer"))
			};
			let at = cx.es.jgl_state.surfaces[jgl]
				.get_data()
				.map_or(0, |p| p.0 as usize);
			let indices = civ3_render2d::terrain_art::fog_indices();
			civ3_engine::pcx::with_surface_pixels(&mut cx.es.jgl_state, jgl, |pixels| {
				// A scenario's own picture smaller than the base's takes
				// what fits.
				let room = pixels.len().saturating_sub(at).min(indices.len());
				pixels[at..at + room].copy_from_slice(&indices[..room]);
			});
		} else if art.special == Special::Territory {
			// Its first two colours transparent [guess].
			surface.change_color(cx.es, 0, 0xff);
			surface.change_color(cx.es, 1, 0xff);
		}
		for _ in 0..art.runs {
			let r = &RUNS[run_at];
			for row in 0..r.rows {
				for col in 0..r.cols {
					let index = r.first + row as u32 * r.row_step + col as u32 * r.col_step;
					let renderer = &mut cx.gs.scenario.map.renderer;
					if let Some(sprite) = sprite_at(renderer, r.sprites, index as i32) {
						sprite.extract(
							cx.es,
							Some(&surface),
							r.x + col * r.w,
							r.y + row * r.h,
							r.w,
							r.h,
							1,
							1,
						);
					}
				}
			}
			run_at += 1;
		}
	}
	// The resources' sprites anew, where the scenario has goods: cells of 49
	// pixels a 50 apart, as many as the pictures hold, in arrays of the
	// heap, the old ones deleted.
	unload_good_icons_in(cx.es, &mut cx.gs.scenario.map.renderer);
	if cx.gs.scenario.resource_count != 0 {
		// The shadows take the pictures' count of cells.
		let path =
			civ3_game::scenario::Scenario::resolve(&mut cx.rules(), ART_NAMES.resources, true)
				.to_vec();
		surface.load_pcx(cx, &path, None, 0, 0x100, 2);
		let size = |es: &EngineState, surface: &Buffer| match surface.jgl_buffer {
			Some(jgl) => {
				let s = &es.jgl_state.surfaces[jgl];
				(s.width() as i32, s.height() as i32)
			}
			None => (0, 0),
		};
		let (width, height) = size(cx.es, &surface);
		let (cols, rows) = (width / 50, height / 50);
		let cells = |es: &mut EngineState, surface: &Buffer| -> Option<Box<[Sprite]>> {
			if cols == 0 || rows == 0 {
				return None;
			}
			// new[]'s array.
			let mut at: Box<[Sprite]> = (0..(cols as u32 * rows as u32))
				.map(|_| Sprite::new())
				.collect();
			for row in 0..rows {
				for col in 0..cols {
					let k = (row as u32 * cols as u32 + col as u32) as usize;
					at[k].extract(
						es,
						Some(surface),
						1 + 50 * col,
						1 + 50 * row,
						0x31,
						0x31,
						1,
						1,
					);
				}
			}
			Some(at)
		};
		let sprites = cells(cx.es, &surface);
		cx.gs.scenario.map.renderer.resource_sprites = sprites;
		let path = civ3_game::scenario::Scenario::resolve(
			&mut cx.rules(),
			ART_NAMES.resource_shadows,
			true,
		)
		.to_vec();
		surface.load_pcx(cx, &path, None, 0, 0x100, 2);
		let shadows = cells(cx.es, &surface);
		cx.gs.scenario.map.renderer.resource_shadow_sprites = shadows;
	}
	surface.close(cx.es);
	surface.destruct(cx);
}

/// An array of the heap's sprites' engine objects let go before the array
/// goes: each sprite destroyed, from the last.
fn delete_array(es: &mut EngineState, sprites: &mut [Sprite]) {
	for sprite in sprites.iter_mut().rev() {
		sprite.destruct(es);
	}
}

fn unload_good_icons_in(es: &mut EngineState, painter: &mut Civ3Painter) {
	if let Some(mut array) = painter.resource_sprites.take() {
		delete_array(es, &mut array);
	}
	if let Some(mut array) = painter.resource_shadow_sprites.take() {
		delete_array(es, &mut array);
	}
}

/// The sprite of a resource's icon, or of its shadow where `shadow` is set;
/// none where the scenario has no goods' pictures or the pictures have no
/// cell of the icon, where the original reads past the heap's array.
pub fn good_icon(gs: &mut GameState, icon: i32, shadow: bool) -> Option<&mut Sprite> {
	let renderer = &mut gs.scenario.map.renderer;
	let sprites = if shadow {
		renderer.resource_shadow_sprites.as_deref_mut()
	} else {
		renderer.resource_sprites.as_deref_mut()
	};
	sprites?.get_mut(usize::try_from(icon).ok()?)
}

/// The arrays of the resources' sprites deleted (the map's destructor), each
/// through its first sprite's vector deleting destructor.
pub fn unload_good_icons(cx: &mut UiCx<'_>) {
	unload_good_icons_in(cx.es, &mut cx.gs.scenario.map.renderer);
}

/// Irrigation (0x005f61a0, slot 11, C3X's
/// Map_Renderer_m11_Draw_Tile_Irrigation): where `player` sees irrigation
/// on (x, y), slot 38 of its base terrain with the corners joined to its
/// irrigated diagonal neighbours, but for some of them by their middles'
/// coordinates [guess: to break the pattern up].
pub fn draw_irrigation(
	cx: &mut UiCx<'_>,
	player: i32,
	x: i32,
	y: i32,
	surface: SurfaceAt,
	px: i32,
	py: i32,
) {
	let gs = &*cx.gs;
	let irrigated = |tx: i32, ty: i32| tile_xy(gs, tx, ty).has_irrigation(player as u32);
	if !irrigated(x, y) {
		return;
	}
	let mut corners = 0u32;
	for k in 0..4 {
		let nx = wrap_x(gs, x + 2 * (k & 1) - 1);
		let ny = wrap_y(gs, y + 2 * (k / 2) - 1);
		if !gs.scenario.map.in_bounds(nx, ny) || !irrigated(nx, ny) {
			continue;
		}
		if unjoined(k, (nx + x) / 2, (ny + y) / 2) {
			continue;
		}
		corners |= 1 << k;
	}
	let base = tile_xy(gs, x, y).base_terrain();
	draw_irrigation_sprite(cx, base, corners as i32, surface, px, py);
}

/// The tile's outline, of the grid (0x004c5570, slot 35) where it is shown
/// (or when the tutorial is active in single-player), and of a
/// mode's range (0x004c57a0, slot 36) where it is shown and the tile is
/// within it: four lines of a diamond of the zoom's size.
pub fn draw_grid(cx: &mut UiCx<'_>, surface: SurfaceAt, px: i32, py: i32) {
	let renderer = &cx.gs.scenario.map.renderer;
	if renderer.grid == 0 && (is_multiplayer(cx.gs) || cx.gs.tutorial.active == 0) {
		return;
	}
	let color = renderer.grid_color;
	outline(cx, surface, px, py, color);
}

pub fn draw_highlight(cx: &mut UiCx<'_>, surface: SurfaceAt, x: i32, y: i32, px: i32, py: i32) {
	let renderer = &cx.gs.scenario.map.renderer;
	if renderer.range_shown == 0 {
		return;
	}
	let range = renderer.highlight_range;
	if cx
		.gs
		.scenario
		.map
		.distance_sum(renderer.highlight_x, renderer.highlight_y, x, y)
		> range
	{
		return;
	}
	let color = renderer.highlight_color;
	outline(cx, surface, px, py, color);
}

/// Slot 5: whether the clean map (Game::debug_bits' 1) is shown, after a
/// network game clears its debug bits 4 and 8.
pub fn should_draw_clean(cx: &mut UiCx<'_>) -> bool {
	debug_bits(cx.gs) & 1 != 0
}

// The phone can bring the outermost tiles into view. Their transition
// diamonds refer to neighbours beyond a non-wrapping map, leaving holes
// in the southern two rows and the other outer edges. Lay the matching
// solid terrain under those diamonds before the regular layers and fog.
// A terrain info window draws one tile on its own surface.
fn underpaint_edges(
	cx: &mut UiCx<'_>,
	player: i32,
	surface: SurfaceAt,
	(x, y): (i32, i32),
	(px, py): (i32, i32),
) {
	let map = &cx.gs.scenario.map;
	let (w, h) = (map.width, map.height);
	let horizontal = map.wrap_flags & Civ3World::WRAPS_X == 0;
	let vertical = map.wrap_flags & Civ3World::WRAPS_Y == 0;
	let hw = tile_width(cx.gs) / 2;
	let hh = tile_height(cx.gs) / 2;
	let s = screen(cx);
	let (left, top, right, bottom, dx, dy) = if map.in_bounds(x, y) {
		(x, y, x, y, px - hw, py - hh)
	} else {
		(
			s.screen_tile_left,
			s.screen_tile_top,
			s.screen_tile_right,
			s.screen_tile_bottom,
			-hw - s.scroll_x % hw,
			-hh - s.scroll_y % hh,
		)
	};
	if !(horizontal && (left <= 0 || right >= w - 1) || vertical && (top <= 0 || bottom >= h - 2)) {
		return;
	}
	for ty in top..=bottom {
		let row = wrap_y(cx.gs, ty);
		for tx in left..=right {
			let col = wrap_x(cx.gs, tx);
			if (col + row) & 1 != 0
				|| !(horizontal && (col == 0 || col == w - 1)
					|| vertical && (row == 0 || row >= h - 2))
				|| !cx.gs.scenario.map.in_bounds(col, row)
				|| !seen(cx.gs, player, col, row)
			{
				continue;
			}
			let tile = tile_xy(cx.gs, col, row);
			let file = match tile.base_terrain() {
				Tile::TUNDRA => 0,
				Tile::PLAINS => 1,
				Tile::DESERT => 2,
				Tile::GRASSLAND => 5,
				Tile::COAST => 6,
				Tile::SEA => 7,
				Tile::OCEAN => 8,
				_ => continue,
			};
			let landmark = tile.is_landmark() != 0;
			draw_base_terrain_sprite(
				cx,
				file,
				0,
				surface,
				dx + (tx - left) * hw,
				dy + (ty - top) * hh,
				1,
				landmark,
			);
		}
	}
}

/// Slot 20: the tiles' layers in their passes (base_real_paint) for
/// `player`, for none where the debug bits show everything, then the
/// surface's clip reset through slot 0xc4.
#[expect(clippy::too_many_arguments)]
pub fn real_paint(
	cx: &mut UiCx<'_>,
	player: i32,
	px: i32,
	py: i32,
	surface: SurfaceAt,
	rect: Option<&Clip>,
	x: i32,
	y: i32,
) {
	let who = if debug_bits(cx.gs) & REVEAL_ALL == REVEAL_ALL {
		0
	} else {
		player
	};
	if cx.ui.phone.is_some() && rect.is_none() {
		reset_clip(cx, surface);
		underpaint_edges(cx, who, surface, (x, y), (px, py));
	}
	base_real_paint(cx, who, px, py, surface, rect, x, y);
	reset_clip(cx, surface);
}

/// Slot 22: the airfield, its shadow shaded first: the second picture in
/// the player's fourth era, else the first.
pub fn draw_airfield_sprite(cx: &mut UiCx<'_>, player: i32, surface: SurfaceAt, px: i32, py: i32) {
	let index = (era(cx.gs, player) - 1) / 2;
	draw_shaded(cx, S::AirfieldShadows, index, surface, px, py);
	draw(cx, S::Airfields, index, surface, px, py);
}

/// Slot 23: the barbarian camp, the same for every tribe.
pub fn draw_barbarian_camp_sprite(cx: &mut UiCx<'_>, surface: SurfaceAt, px: i32, py: i32) {
	draw(cx, S::CampSprite, 0, surface, px, py);
}

/// Slot 24: the terrain's art: of the landmark's file or the plain one, of
/// the file `file` the picture `picture` (81 a file); clipped to the tile
/// unless `neighbours`' bit 0.
#[expect(clippy::too_many_arguments)]
pub fn draw_base_terrain_sprite(
	cx: &mut UiCx<'_>,
	file: i32,
	picture: i32,
	surface: SurfaceAt,
	px: i32,
	py: i32,
	neighbours: u32,
	landmark: bool,
) {
	// Clipped to the tile's rectangle, the surface's clip as it was kept.
	let old = (neighbours & 1 == 0).then(|| {
		let old = surface_clip(cx, surface).unwrap_or_default();
		let (w, h) = (tile_width(cx.gs), tile_height(cx.gs));
		let rect = Clip {
			left: px,
			top: py,
			right: px + w,
			bottom: py + h,
		}
		.intersect(old);
		set_clip(cx, surface, Some(&rect));
		old
	});
	let sprites = if landmark {
		S::LandmarkTerrainSprites
	} else {
		S::TerrainSprites
	};
	draw(cx, sprites, file * 81 + picture, surface, px, py);
	if let Some(old) = old {
		set_clip(cx, surface, Some(&old));
	}
}

/// Slot 25: the city at (x, y), framed, where `player` has explored its
/// tile or the debug bits show everything.
pub fn draw_city(
	cx: &mut UiCx<'_>,
	player: i32,
	x: i32,
	y: i32,
	surface: SurfaceAt,
	px: i32,
	py: i32,
) {
	let Some(city) = civ3_game::map::map::city_at(cx.gs, x, y) else {
		return;
	};
	if debug_bits(cx.gs) & REVEAL_ALL != REVEAL_ALL {
		// The city's tile by its coordinates' words, unsigned.
		let gs = &*cx.gs;
		let city_data = &gs.cities[city];
		let (cx_, cy_) = (i32::from(city_data.x as u16), i32::from(city_data.y as u16));
		let t = tile_of(gs, cx_, cy_);
		let viewer = civ3_game::state::player(gs, player as u32 & 0xff);
		if gs.tiles[t].explored & (1u32 << (viewer.id & 31)) == 0 {
			return;
		}
	}
	let (h, w) = (tile_height(cx.gs) / 2, tile_width(cx.gs) / 2);
	let scale = scale(cx.gs) as i32;
	draw_framed(cx, city, surface, px + w, py + h, 1, 1, scale);
}

/// Slots 26, 31 and 32: the colony, fortress and barricade of the
/// player's era.
pub fn draw_colony_sprite(cx: &mut UiCx<'_>, player: i32, surface: SurfaceAt, px: i32, py: i32) {
	let era = era(cx.gs, player);
	draw(cx, S::Colonies, era, surface, px, py);
}

pub fn draw_fortress_sprite(cx: &mut UiCx<'_>, player: i32, surface: SurfaceAt, px: i32, py: i32) {
	let era = era(cx.gs, player);
	draw(cx, S::Fortresses, era, surface, px, py);
}

pub fn draw_barricade_sprite(cx: &mut UiCx<'_>, player: i32, surface: SurfaceAt, px: i32, py: i32) {
	let era = era(cx.gs, player);
	draw(cx, S::Barricades, era, surface, px, py);
}

/// Slots 27, 34, 47 to 50, 52 and 67: a picture of the flood plains, the
/// goody huts, the polar caps, pollution, craters, railroads, roads and
/// waterfalls.
pub fn draw_flood_plain_sprite(
	cx: &mut UiCx<'_>,
	picture: i32,
	surface: SurfaceAt,
	px: i32,
	py: i32,
) {
	draw(cx, S::FloodPlainTiles, picture, surface, px, py);
}

pub fn draw_goody_hut_sprite(
	cx: &mut UiCx<'_>,
	picture: i32,
	surface: SurfaceAt,
	px: i32,
	py: i32,
) {
	draw(cx, S::GoodyHuts, picture, surface, px, py);
}

pub fn draw_polar_ice_sprite(
	cx: &mut UiCx<'_>,
	picture: i32,
	surface: SurfaceAt,
	px: i32,
	py: i32,
) {
	draw(cx, S::PolarIcecapTiles, picture, surface, px, py);
}

pub fn draw_pollution_sprite(
	cx: &mut UiCx<'_>,
	picture: i32,
	surface: SurfaceAt,
	px: i32,
	py: i32,
) {
	draw(cx, S::PollutionTiles, picture, surface, px, py);
}

pub fn draw_crater_sprite(cx: &mut UiCx<'_>, picture: i32, surface: SurfaceAt, px: i32, py: i32) {
	draw(cx, S::CraterTiles, picture, surface, px, py);
}

pub fn draw_railroad_sprite(cx: &mut UiCx<'_>, picture: i32, surface: SurfaceAt, px: i32, py: i32) {
	draw(cx, S::RailroadTiles, picture, surface, px, py);
}

pub fn draw_road_sprite(cx: &mut UiCx<'_>, picture: i32, surface: SurfaceAt, px: i32, py: i32) {
	draw(cx, S::RoadTiles, picture, surface, px, py);
}

pub fn draw_waterfall_sprite(
	cx: &mut UiCx<'_>,
	picture: i32,
	surface: SurfaceAt,
	px: i32,
	py: i32,
) {
	draw(cx, S::WaterfallTiles, picture, surface, px, py);
}

/// Slots 28 to 30: the forests' pictures of a kind (grassland, plains,
/// tundra), or the landmark's.
pub fn draw_forest_large_sprite(
	cx: &mut UiCx<'_>,
	kind: i32,
	picture: i32,
	surface: SurfaceAt,
	px: i32,
	py: i32,
	landmark: bool,
) {
	if landmark {
		draw(cx, S::LandmarkLargeForests, picture, surface, px, py);
	} else {
		draw(cx, S::LargeForests, kind * 8 + picture, surface, px, py);
	}
}

pub fn draw_forest_pine_sprite(
	cx: &mut UiCx<'_>,
	kind: i32,
	picture: i32,
	surface: SurfaceAt,
	px: i32,
	py: i32,
	landmark: bool,
) {
	if landmark {
		draw(cx, S::LandmarkPines, picture, surface, px, py);
	} else {
		draw(cx, S::PineForests, kind * 12 + picture, surface, px, py);
	}
}

pub fn draw_forest_small_sprite(
	cx: &mut UiCx<'_>,
	kind: i32,
	picture: i32,
	surface: SurfaceAt,
	px: i32,
	py: i32,
	landmark: bool,
) {
	if landmark {
		draw(cx, S::LandmarkSmallForests, picture, surface, px, py);
	} else {
		draw(cx, S::SmallForests, kind * 10 + picture, surface, px, py);
	}
}

/// Slot 33: the resource's icon `icon`, its shadow shaded first, centred on
/// the tile, where `player` sees the tile's resource or the debug bits
/// show everything.
#[expect(clippy::too_many_arguments)]
pub fn draw_good_sprite(
	cx: &mut UiCx<'_>,
	icon: i32,
	player: i32,
	x: i32,
	y: i32,
	surface: SurfaceAt,
	px: i32,
	py: i32,
) {
	if debug_bits(cx.gs) & REVEAL_ALL != REVEAL_ALL {
		let t = tile_of(cx.gs, x, y);
		if cx.gs.tiles[t].resource_visible_to(cx.gs, player) == -1 {
			return;
		}
	}
	let place = |cx: &UiCx<'_>| {
		let (h, w) = (tile_height(cx.gs) / 2, tile_width(cx.gs) / 2);
		// The icons are 49 pixels square, halved zoomed out.
		let half = 0x31 / if cx.gs.scenario.map_zoomed != 0 { 4 } else { 2 };
		(px + w - half, py + h - half)
	};
	with_resource_sprite(cx, icon, true, |cx, sprite| {
		let (x, y) = place(cx);
		draw_shaded_scaled(cx, sprite, surface, x, y);
	});
	with_resource_sprite(cx, icon, false, |cx, sprite| {
		let (x, y) = place(cx);
		draw_scaled(cx, sprite, surface, x, y);
	});
}

pub fn draw_hill_sprite(
	cx: &mut UiCx<'_>,
	kind: i32,
	corners: i32,
	surface: SurfaceAt,
	px: i32,
	py: i32,
	landmark: bool,
) {
	if landmark {
		draw(cx, S::LandmarkHills, corners, surface, px, py);
	} else {
		draw(cx, S::HillSprites, kind * 16 + corners, surface, px, py);
	}
}

pub fn draw_mountain_sprite(
	cx: &mut UiCx<'_>,
	kind: i32,
	corners: i32,
	surface: SurfaceAt,
	px: i32,
	py: i32,
	landmark: bool,
) {
	if landmark {
		draw(cx, S::LandmarkMountains, corners, surface, px, py);
	} else {
		draw(cx, S::MountainTiles, kind * 16 + corners, surface, px, py);
	}
}

/// Slot 45: the volcano's picture of a kind by the corners joined.
pub fn draw_volcano_sprite(
	cx: &mut UiCx<'_>,
	kind: i32,
	corners: i32,
	surface: SurfaceAt,
	px: i32,
	py: i32,
) {
	draw(cx, S::VolcanoTiles, kind * 16 + corners, surface, px, py);
}

/// Slot 38: irrigation of a base terrain (above 3 the third's) by the
/// corners joined.
pub fn draw_irrigation_sprite(
	cx: &mut UiCx<'_>,
	terrain: i32,
	corners: i32,
	surface: SurfaceAt,
	px: i32,
	py: i32,
) {
	let kind = if terrain >= 4 { 2 } else { terrain };
	draw(cx, S::IrrigationTiles, kind * 16 + corners, surface, px, py);
}

/// Slots 39, 40, 43 and 44: the jungles' and marshes' pictures of a kind.
pub fn draw_jungle_large_sprite(
	cx: &mut UiCx<'_>,
	kind: i32,
	picture: i32,
	surface: SurfaceAt,
	px: i32,
	py: i32,
) {
	draw(cx, S::LargeJungles, kind * 8 + picture, surface, px, py);
}

pub fn draw_jungle_small_sprite(
	cx: &mut UiCx<'_>,
	kind: i32,
	picture: i32,
	surface: SurfaceAt,
	px: i32,
	py: i32,
) {
	draw(cx, S::SmallJungles, kind * 12 + picture, surface, px, py);
}

pub fn draw_marsh_large_sprite(
	cx: &mut UiCx<'_>,
	kind: i32,
	picture: i32,
	surface: SurfaceAt,
	px: i32,
	py: i32,
) {
	draw(cx, S::LargeMarsh, kind * 8 + picture, surface, px, py);
}

pub fn draw_marsh_small_sprite(
	cx: &mut UiCx<'_>,
	kind: i32,
	picture: i32,
	surface: SurfaceAt,
	px: i32,
	py: i32,
) {
	draw(cx, S::SmallMarsh, kind * 12 + picture, surface, px, py);
}

/// Slot 41: the mine.
pub fn draw_mine_sprite(cx: &mut UiCx<'_>, surface: SurfaceAt, px: i32, py: i32) {
	draw(cx, S::MineSprite, 0, surface, px, py);
}

/// The owner of the building of the list on (x, y), by the tile's
/// `building`, else `player`.
fn building_owner(cx: &UiCx<'_>, radar: bool, player: i32, x: i32, y: i32) -> i32 {
	let gs = &*cx.gs;
	let t = tile_of(gs, x, y);
	let id = i32::from(gs.tiles[t].satellite_index());
	let list = if radar {
		&*gs.radar_tower_list
	} else {
		&*gs.outpost_list
	};
	match list.object(id) {
		Some(building) => i32::from(gs.map_buildings[building].owner()),
		None => player,
	}
}

/// A building raised by half a tile, its shadow shaded first.
fn draw_raised(
	cx: &mut UiCx<'_>,
	shadow: SpriteSet,
	picture: SpriteSet,
	index: i32,
	surface: SurfaceAt,
	px: i32,
	py: i32,
) {
	let y = py - 0x40 / scale(cx.gs) as i32;
	draw_shaded(cx, shadow, index, surface, px, y);
	draw(cx, picture, index, surface, px, y);
}

/// Slots 46 and 57: the outpost (of the owner's era, at most the third)
/// and the radar tower (the first picture, for an owner of any era) on
/// (x, y), their shadows shaded first, raised by half a tile; the owner is
/// the building's in its list by the tile's `building`, else `player`.
pub fn draw_outpost_sprite(
	cx: &mut UiCx<'_>,
	player: i32,
	x: i32,
	y: i32,
	surface: SurfaceAt,
	px: i32,
	py: i32,
) {
	let owner = building_owner(cx, false, player, x, y);
	let index = era(cx.gs, owner).min(2);
	draw_raised(
		cx,
		S::OutpostShadows,
		S::OutpostSprites,
		index,
		surface,
		px,
		py,
	);
}

pub fn draw_tower_sprite(
	cx: &mut UiCx<'_>,
	player: i32,
	x: i32,
	y: i32,
	surface: SurfaceAt,
	px: i32,
	py: i32,
) {
	let owner = building_owner(cx, true, player, x, y);
	let owner_era = era(cx.gs, owner);
	let index = if owner_era > 0 { 0 } else { owner_era };
	draw_raised(cx, S::RadarShadows, S::RadarSprites, index, surface, px, py);
}

/// Slot 51: the rivers' picture by the sides they run on (none for 0) and
/// the picture (the delta's or the mountains').
pub fn draw_river_sprite(
	cx: &mut UiCx<'_>,
	sides: i32,
	picture: i32,
	surface: SurfaceAt,
	px: i32,
	py: i32,
) {
	if sides != 0 {
		draw(cx, S::RiverSprites, sides * 2 + picture, surface, px, py);
	}
}

/// Slot 53: the ruins' sprite `index` of the destroyed cities' (their
/// global array), centred on the tile.
pub fn draw_ruin_sprite(cx: &mut UiCx<'_>, index: i32, surface: SurfaceAt, px: i32, py: i32) {
	let sprite = cx.ui.destroyed_city_sprites[index as usize];
	let (h, w) = (tile_height(cx.gs) / 2, tile_width(cx.gs) / 2);
	let div = if cx.gs.scenario.map_zoomed != 0 { 4 } else { 2 };
	let s = &cx.es.sprites[sprite];
	let (x, y) = (px + w - s.width / div, py + h - s.height / div);
	let scale = scale(cx.gs);
	with_engine_sprite(cx, sprite, surface, |calls, sprite, s| {
		sprite.draw_scaled(calls, Some(s), x as u32, y as u32, 1, 1, scale, None);
	});
}

/// Slot 55: the border of the territory of `player` on the side `side`
/// (`outer` its other half), blended in the player's colours: the
/// player's palette's entries 0x40 and 0x41 copied into a palette of its
/// own.
pub fn draw_territory_boundary_sprite(
	cx: &mut UiCx<'_>,
	player: i32,
	side: i32,
	outer: bool,
	surface: SurfaceAt,
	px: i32,
	py: i32,
) {
	// The two colours, and the palette of the frame's, zero-filled and
	// constructed, and destroyed at the end.
	let mut colours = [0u8; 8];
	let palette: Civ3PaletteRef = cx.es.palettes.insert(civ3_engine::flc::Civ3Palette::new());
	let scheme = civ3_game::state::player(cx.gs, player as u32).colour;
	if let Some(own) = cx.es.unit_art.palettes[scheme as u32 as usize]
		&& let Some(jgl) = cx.es.palettes[own].jgl_palette
	{
		cx.es.jgl_state.palettes[jgl].get_entries(&mut colours, 0x40, 2);
	}
	if cx.es.palettes[palette].jgl_palette.is_none() {
		civ3_engine::flc::Civ3Palette::init(cx.es, palette);
	}
	let jgl = cx.es.palettes[palette]
		.jgl_palette
		.expect("a palette made has its jgl palette");
	cx.es.jgl_state.palettes[jgl].set_entries(&colours, 0x40, 2);
	let zoomed = cx.gs.scenario.map_zoomed != 0;
	let index = side * 2 + i32::from(outer);
	with_explosion_palette(cx, |cx, shades| {
		with_sprite(cx, S::BorderSprites, index, |cx, sprite| {
			cx.with_surface(surface, |calls, s| {
				let es = calls.es();
				let copy = s.clone();
				if !zoomed {
					sprite.draw_civ3_units(
						es,
						Some(&copy),
						Some(s),
						px as u32,
						py as u32,
						shades,
						Some(palette),
					);
				} else {
					sprite.draw_civ3_units_scaled(
						es,
						Some(&copy),
						Some(s),
						px as u32,
						py as u32,
						1,
						1,
						2,
						shades,
						Some(palette),
					);
				}
			});
		});
	});
	civ3_engine::flc::Civ3Palette::destruct(cx.es, palette);
	cx.es.palettes.remove(palette);
}

/// Slot 58: landmark terrain's marker by the terrain type, where the map
/// shows the yields (Game::yields_shown); none for floodplains, marsh,
/// volcanoes, coast and ocean.
pub fn draw_landmark_overlay_graphic(
	cx: &mut UiCx<'_>,
	terrain: i32,
	surface: SurfaceAt,
	px: i32,
	py: i32,
) {
	// The marker of each land terrain but tundra, floodplains, marsh and
	// volcanoes, and of the sea (not the coast or the ocean): the
	// original's table at 0x004c3e04.
	let marker = match terrain {
		Tile::DESERT => 3,
		Tile::PLAINS => 4,
		Tile::GRASSLAND => 5,
		Tile::HILLS => 1,
		Tile::MOUNTAINS => 2,
		Tile::FOREST | Tile::JUNGLE => 0,
		Tile::SEA => 6,
		_ => return,
	};
	if yields_shown(cx.gs) {
		draw(cx, S::LandmarkMarkers, marker, surface, px, py);
	}
}

/// Slots 59 to 64: a picture of the yields (tnt.pcx's) of a terrain, by
/// the yields' layer (0x005f5f80): desert's, flood plains', grassland's,
/// with its shield, plains' and tundra's, where the map shows them
/// (Game::yields_shown); with the shield's slot drawing desert's where it
/// does not.
pub fn draw_tufts_and_rocks_desert_sprite(
	cx: &mut UiCx<'_>,
	picture: i32,
	surface: SurfaceAt,
	px: i32,
	py: i32,
) {
	if yields_shown(cx.gs) {
		draw(cx, S::DesertYields, picture, surface, px, py);
	}
}

pub fn draw_tufts_and_rocks_flood_plain_sprite(
	cx: &mut UiCx<'_>,
	picture: i32,
	surface: SurfaceAt,
	px: i32,
	py: i32,
) {
	if yields_shown(cx.gs) {
		draw(cx, S::FloodPlainYields, picture, surface, px, py);
	}
}

pub fn draw_tufts_and_rocks_grassland_sprite(
	cx: &mut UiCx<'_>,
	picture: i32,
	surface: SurfaceAt,
	px: i32,
	py: i32,
) {
	if yields_shown(cx.gs) {
		draw(cx, S::GrasslandYields, picture, surface, px, py);
	}
}

pub fn draw_tufts_and_rocks_grassland_shield_sprite(
	cx: &mut UiCx<'_>,
	picture: i32,
	surface: SurfaceAt,
	px: i32,
	py: i32,
) {
	let sprites = if yields_shown(cx.gs) {
		S::ShieldGrasslandYields
	} else {
		S::DesertYields
	};
	draw(cx, sprites, picture, surface, px, py);
}

pub fn draw_tufts_and_rocks_plains_sprite(
	cx: &mut UiCx<'_>,
	picture: i32,
	surface: SurfaceAt,
	px: i32,
	py: i32,
) {
	if yields_shown(cx.gs) {
		draw(cx, S::PlainsYields, picture, surface, px, py);
	}
}

pub fn draw_tufts_and_rocks_tundra_sprite(
	cx: &mut UiCx<'_>,
	picture: i32,
	surface: SurfaceAt,
	px: i32,
	py: i32,
) {
	if yields_shown(cx.gs) {
		draw(cx, S::TundraYields, picture, surface, px, py);
	}
}

/// Slot 66: the victory point's marker.
pub fn draw_victory_point_sprite(cx: &mut UiCx<'_>, surface: SurfaceAt, px: i32, py: i32) {
	draw(cx, S::VictorySprite, 0, surface, px, py);
}

/// Slot 68: the grid flipped and its preference ("GridOn") written.
pub fn toggle_grid(cx: &mut UiCx<'_>) {
	let renderer = &mut cx.gs.scenario.map.renderer;
	renderer.grid ^= 1;
	let on = u32::from(renderer.grid != 0);
	civ3_game::prefs::write_int(
		&mut cx.rules(),
		civ3_base::literals::source::STR_GRID_ON,
		on,
		0,
	);
}

/// Slot 71: the screen's tiles drawn on the renderer, its area cleared first
/// where a city's screen is open, then the city's display and the colonies'
/// labels on it where the clean map is not shown, and the changed
/// rectangles copied to `surface` within the area.
pub fn paint_world(cx: &mut UiCx<'_>, player: i32, surface: SurfaceAt, rect: Option<&Clip>) {
	with_own_surface(cx, |cx, own| {
		let area = area(cx.gs);
		// Black: the original asks `JGLSys::screen_mask` (slot 0xb4) first and
		// doesn't use the answer.
		if (cx.ui.phone.is_some() && rect.is_none())
			|| cx
				.ui
				.windows
				.part::<CityManagementWindow>(cx.ui.city_management.id)
				.is_open
				!= 0
		{
			cx.with_surface(own, |calls, s| {
				s.fill_rect(calls.es(), Some(&area), 0x8000_0000);
			});
		}
		base_paint_world(cx, player, own, rect);
		if let Some(phone) = &mut cx.ui.phone {
			phone.city_labels.clear();
		}
		if !should_draw_clean(cx) {
			let id = cx.ui.console.id;
			Console::draw_city_hud(cx, id, Some(own));
			Console::draw_colony_info(cx, id, own);
		}
		let changed =
			jgl_surface_of(cx, own).map(|jgl| *cx.es.jgl_state.surfaces[jgl].bounds_rect());
		cx.with_surfaces(own, surface, |calls, from, to| {
			from.copy_rects(calls.es(), Some(to), changed.as_ref(), Some(&area));
		});
	});
}

/// The animator's redraw of the tiles on the main screen's list to redraw
/// (0x004c4c50): with the debug bits showing everything, the whole of the
/// renderer copied to `surface`; else, where the list holds a tile, the
/// bounding rectangle of its tiles (starting from an empty rectangle
/// instead of an unset frame's), within the renderer's surface, copied and
/// fogged.
pub fn update_fog_of_war(cx: &mut UiCx<'_>, player: i32, surface: SurfaceAt) {
	if debug_bits(cx.gs) & REVEAL_ALL == REVEAL_ALL {
		let (w, h) = (cx.gs.scenario.screen_width, cx.gs.scenario.screen_height);
		with_own_surface(cx, |cx, own| {
			cx.with_surfaces(own, surface, |calls, from, to| {
				from.copy_same_area(calls.es(), Some(to), 0, 0, w as u32, h as u32);
			});
		});
		return;
	}
	let places = screen(cx).map_list.places.clone();
	if places.is_empty() {
		return;
	}
	let mut joined = Clip::default();
	let id = cx.ui.console.id;
	for tile in &places {
		let (px, py) = Console::tile_to_point(cx, id, i32::from(tile.x), i32::from(tile.y));
		let gs = &*cx.gs;
		let (w, h) = (tile_width(gs), tile_height(gs) / 2);
		let (hw, th) = (tile_width(gs) / 2, tile_height(gs));
		let (left, top) = (px - hw, py - h);
		let rect = Clip {
			left,
			top,
			right: left + w,
			bottom: top + th,
		};
		joined = joined.united(rect);
	}
	joined.right = (joined.right as u32 + tile_width(cx.gs) as u32) as i32;
	joined.bottom = (joined.bottom as u32 + tile_height(cx.gs) as u32) as i32;
	let bounds = jgl_surface_of(cx, surface)
		.map(|jgl| *cx.es.jgl_state.surfaces[jgl].clip_rect())
		.expect("the screen's surface has its jgl surface");
	joined = joined.intersect(bounds);
	with_own_surface(cx, |cx, own| {
		cx.with_surfaces(own, surface, |calls, from, to| {
			from.copy_same_rect(calls.es(), Some(to), Some(&joined));
		});
	});
	draw_fog_of_war(cx, player, surface, Some(&joined));
}

/// The fog over the tiles under `rect` on the main screen, or the screen's
/// tiles for none (0x004c4ef0), unless the debug bits show everything:
/// each tile of an odd x + y by its four neighbours' corners, explored and
/// lit (seen now, or explored under the clean map; with a city screen
/// open, the city's worked tiles alone lit); then the surface's jgl
/// surface's slot 0xc4.
pub fn draw_fog_of_war(cx: &mut UiCx<'_>, player: i32, surface: SurfaceAt, rect: Option<&Clip>) {
	if debug_bits(cx.gs) & REVEAL_ALL == REVEAL_ALL {
		return;
	}
	let (left, right, top, bottom) = {
		let screen_data = screen(cx);
		(
			screen_data.screen_tile_left,
			screen_data.screen_tile_right,
			screen_data.screen_tile_top,
			screen_data.screen_tile_bottom,
		)
	};
	let (x0, x1, y0, y1) = if let Some(clip) = rect {
		let id = cx.ui.console.id;
		let (x0_at, y0_at, _) = Console::pixel_to_tile(cx, id, clip.left, clip.top);
		let (x1_at, y1_at, _) = Console::pixel_to_tile(cx, id, clip.right, clip.bottom);
		let gs = &*cx.gs;
		let mut x0 = wrap_x(gs, x0_at - 1);
		let mut y0 = wrap_y(gs, y0_at - 1);
		let mut x1 = wrap_x(gs, x1_at + 1);
		let mut y1 = wrap_y(gs, y1_at + 1);
		set_clip(cx, surface, Some(clip));
		// A range that wraps is taken on the side the screen is.
		let (width, height) = (cx.gs.scenario.map.width, cx.gs.scenario.map.height);
		if x0 > x1 {
			if ((left + right) & !1) > (width & !1) {
				x1 += width;
			} else {
				x0 -= width;
			}
		} else if left > x1 {
			x0 += width;
			x1 += width;
		}
		if y0 > y1 {
			if ((top + bottom) & !1) > (height & !1) {
				y1 += height;
			} else {
				y0 -= height;
			}
		} else if top > y1 {
			y0 += height;
			y1 += height;
		}
		(x0, x1, y0, y1)
	} else {
		(left, right, top, bottom)
	};
	for y in y0..=y1 {
		for x in x0..=x1 {
			let gs = &*cx.gs;
			let map = &gs.scenario.map;
			let wx = map.wrap_x(x);
			if (wx + map.wrap_y(y)) & 1 == 0 {
				continue;
			}
			let (mut explored, mut lit) = (0u32, 0u32);
			// The neighbours on the tile's corners: above, left, right and
			// below.
			for k in 0..4 {
				let gs = &*cx.gs;
				let map = &gs.scenario.map;
				let nx = map.wrap_x(x + (k >> 1) - (k & 1));
				let ny = map.wrap_y((k + 1) / 2 + y - 1);
				if !(0..map.width).contains(&nx) || !(0..map.height).contains(&ny) {
					continue;
				}
				let corner = 1u32 << k;
				let index = tile_index(gs, nx, ny);
				if player <= 0
					|| gs.tiles[map.tile(gs, index)].explored & player_bit(gs, player) != 0
				{
					explored |= corner;
				}
				if let Some(city) = gs.scenario.map.renderer.city {
					let (cxx, cyy) = (i32::from(gs.cities[city].x), i32::from(gs.cities[city].y));
					let n = map.neighbor_index(cxx, cyy, nx, ny, 0x15);
					if n != -1 && civ3_game::city::City::controls_tile(cx.gs, city, n, false) {
						lit |= corner;
						explored |= corner;
					}
				} else if player <= 0 {
					lit |= corner;
				} else {
					// Seen now by any of the tile's ways, or explored under
					// the clean map.
					let bit = player_bit(gs, player);
					let by_index = map.tile(gs, index);
					let at = civ3_game::state::map::tile_at(gs, nx, ny);
					let seen = gs.tiles[by_index].visible[0]
						| gs.tiles[at].visible[1]
						| gs.tiles[at].visible[2]
						| gs.tiles[at].visible_by_recon;
					let on = seen & bit != 0
						|| (debug_bits(cx.gs) & 1 == 1 && {
							let gs = &*cx.gs;
							let t = gs.scenario.map.tile(gs, index);
							gs.tiles[t].explored & player_bit(gs, player) != 0
						});
					if on {
						lit |= corner;
					}
				}
			}
			// Where the tile is on the renderer: by the main screen's
			// scroll, a half tile at a time.
			let (scroll_x, scroll_y) = {
				let screen_data = screen(cx);
				(screen_data.scroll_x, screen_data.scroll_y)
			};
			let gs = &*cx.gs;
			let hw = tile_width(gs) / 2;
			let px = (x - left - 1) * hw - scroll_x % hw;
			let hh = tile_height(gs) / 2;
			let py = (y - top - 1) * hh - scroll_y % hh;
			draw_fog_tile(cx, px, py, surface, explored, lit);
		}
	}
	reset_clip(cx, surface);
}

/// A tile's fog (0x004c4e40) by its corners (top, left, right and bottom,
/// bits 0 to 3): a picture of FogOfWar.pcx's 81 by each corner's 0
/// (unexplored), 1 (explored) or 2 (lit), none for all lit.
pub fn draw_fog_tile(
	cx: &mut UiCx<'_>,
	px: i32,
	py: i32,
	surface: SurfaceAt,
	explored: u32,
	lit: u32,
) {
	// Each corner a digit of base 3, the top's the lowest.
	let mut picture: u8 = 0;
	let mut weight: u8 = 1;
	for k in 0..4 {
		if lit & (1 << k) != 0 {
			picture += 2 * weight;
		} else if explored & (1 << k) != 0 {
			picture += weight;
		}
		weight *= 3;
	}
	if picture >= 80 {
		return;
	}
	let scale = scale(cx.gs);
	with_explosion_palette(cx, |cx, shades| {
		with_sprite(cx, S::FogTiles, i32::from(picture), |cx, sprite| {
			cx.with_surface(surface, |calls, s| {
				sprite.draw_16_shadows_scaled(
					calls.es(),
					Some(s),
					px as u32,
					py as u32,
					shades,
					1,
					1,
					scale,
					None,
				);
			});
		});
	});
}

/// Slot 20 for all the tiles the screen shows (0x005f4550): no place, no
/// tile, -1s.
pub fn base_paint_world(cx: &mut UiCx<'_>, player: i32, surface: SurfaceAt, rect: Option<&Clip>) {
	real_paint(cx, player, -1, -1, surface, rect, -1, -1);
}

/// The renderer base's slot 20's body (0x005f4570): where the map has its
/// tiles, slot 21 for the layers 9, 4, 0x1fef0 and 2 in turn, each less the
/// renderer's flags where the clean map is shown, then 0x100 for the grid and highlight.
#[expect(clippy::too_many_arguments)]
pub fn base_real_paint(
	cx: &mut UiCx<'_>,
	player: i32,
	px: i32,
	py: i32,
	surface: SurfaceAt,
	rect: Option<&Clip>,
	x: i32,
	y: i32,
) {
	if cx.gs.scenario.map.tiles.is_none() {
		return;
	}
	// Each pass's layers, less those the clean map hides (the renderer's
	// flags) where it is shown; the grid and highlight pass runs unconditionally.
	for layers in [0x9u32, 0x4, 0x1fef0, 0x2] {
		let shown = if should_draw_clean(cx) {
			!cx.gs.scenario.map.renderer.clean_map_layers & layers
		} else {
			layers
		};
		delegate_paint(cx, player, px, py, surface, rect, x, y, shown);
	}
	delegate_paint(cx, player, px, py, surface, rect, x, y, 0x100);
}

/// Slot 69 (0x005f44b0): the grid's and the range's colours as RGB555
/// pixels, with a one-pixel pen for each, and the map. The original asks jgl's
/// `JGLSys::screen_mask` (slot 0xb4) for each, which answers 0 (jgl's BufferFormat).
pub fn init_painter(renderer: &mut Civ3Painter, map: Option<TheMap>) {
	renderer.grid_line_width = 1;
	renderer.grid_color = 0x8000_318c;
	renderer.highlight_line_width = 1;
	renderer.highlight_color = 0x8000_7c00;
	renderer.map_at = map;
}

/// Slot 70 (0x005f4520, WorldPainter::paintTile): slot 20 with no
/// rectangle.
pub fn paint_tile(
	cx: &mut UiCx<'_>,
	player: i32,
	px: i32,
	py: i32,
	surface: SurfaceAt,
	x: i32,
	y: i32,
) {
	real_paint(cx, player, px, py, surface, None, x, y);
}

/// The renderer's layers of a tile (the `layers` of slots 19 and 21), its
/// slots 9, 7, 13, 12, 16, 14, 18 and 17: the resource's icon of the
/// tile's GOOD record, where it has one (a resource of none taken off the
/// tile); the city and the victory point on a city's tile; craters and
/// pollution, each by its diagonal neighbours' or one of ten drawn; the
/// buildings and such (ruins, airfield, mine, barricade or fortress, goody
/// hut, camp, colony, radar, outpost and a victory point off a city); the
/// roads and the railroads by their eight neighbours'; the yields by the
/// terrain; and the territory's borders with the diagonal neighbours of
/// other owners. Their pictures' draws are of a generator seeded from the
/// tile's index and the map's seed.
pub fn draw_goods(
	cx: &mut UiCx<'_>,
	player: i32,
	x: i32,
	y: i32,
	surface: SurfaceAt,
	px: i32,
	py: i32,
) {
	let tile = cx.gs.scenario.map.tile_xy(x, y);
	let resource = cx.gs.tiles[tile].resource();
	if resource == -1 {
		return;
	}
	// The GOOD record.
	let mut record_at = None;
	Civ3World::query_scenario_data(cx.gs, 0x444f_4f47, resource, Some(&mut record_at));
	let Some(record) = record_at else {
		// A resource of no record is taken off the tile.
		Tile::set_resource(cx.gs, tile, -1);
		return;
	};
	let icon = civ3_game::state::scenario::resource(cx.gs, record).icon;
	draw_good_sprite(cx, icon, player, x, y, surface, px, py);
}

pub fn draw_city_sprites(
	cx: &mut UiCx<'_>,
	player: i32,
	x: i32,
	y: i32,
	surface: SurfaceAt,
	px: i32,
	py: i32,
) {
	if !tile_xy(cx.gs, x, y).has_city() {
		return;
	}
	draw_city(cx, player, x, y, surface, px, py);
	if tile_xy(cx.gs, x, y).has_victory_location() {
		draw_victory_point_sprite(cx, surface, px, py);
	}
}

pub fn draw_pollution(
	cx: &mut UiCx<'_>,
	player: i32,
	x: i32,
	y: i32,
	surface: SurfaceAt,
	px: i32,
	py: i32,
) {
	let mut rng = seeded(cx.gs, x, y, 21030, 4);
	// Craters and then pollution: a picture by the diagonal neighbours
	// that have them too, or of a lone one, one of ten drawn.
	for craters in [true, false] {
		let gs = &*cx.gs;
		let has = |tx: i32, ty: i32| {
			let t = tile_xy(gs, tx, ty);
			if craters {
				t.has_craters(player as u32)
			} else {
				t.has_pollution(player as u32)
			}
		};
		if !has(x, y) {
			continue;
		}
		let mut joined = 0u32;
		for k in 0..4 {
			let nx = wrap_x(gs, x + ((k + 1) & 2) - 1);
			let ny = wrap_y(gs, y + (k / 2) * 2 - 1);
			if !gs.scenario.map.in_bounds(nx, ny) {
				continue;
			}
			if has(nx, ny) {
				joined |= 1 << k;
			}
		}
		let picture = if joined != 0 {
			joined as i32 + 9
		} else {
			rng.draw(10) & 0xffff
		};
		if craters {
			draw_crater_sprite(cx, picture, surface, px, py);
		} else {
			draw_pollution_sprite(cx, picture, surface, px, py);
		}
	}
}

pub fn draw_misc_sprites(
	cx: &mut UiCx<'_>,
	player: i32,
	x: i32,
	y: i32,
	surface: SurfaceAt,
	px: i32,
	py: i32,
) {
	let mut rng = seeded(cx.gs, x, y, 0x20c7d, 4);
	let tile = |cx: &UiCx<'_>| tile_xy(cx.gs, x, y).clone();
	let p = player as u32;
	if tile(cx).ruins() != 0 {
		let picture = rng.draw(3) & 0xffff;
		draw_ruin_sprite(cx, picture, surface, px, py);
	}
	if tile(cx).has_airfield(0) {
		draw_airfield_sprite(cx, player, surface, px, py);
	}
	if tile(cx).has_mine(p) {
		draw_mine_sprite(cx, surface, px, py);
	}
	if tile(cx).has_barricade(p) {
		draw_barricade_sprite(cx, player, surface, px, py);
	} else if tile(cx).has_fortress(p) {
		draw_fortress_sprite(cx, player, surface, px, py);
	}
	if tile(cx).has_goody_hut(p) {
		let picture = rng.draw(8) & 0xffff;
		draw_goody_hut_sprite(cx, picture, surface, px, py);
	}
	if tile(cx).has_barbarian_camp(0) && tile(cx).has_barbarian_camp(p) {
		draw_barbarian_camp_sprite(cx, surface, px, py);
	}
	if tile(cx).has_colony() {
		draw_colony_sprite(cx, player, surface, px, py);
	}
	if tile(cx).has_radar(0) {
		draw_tower_sprite(cx, player, x, y, surface, px, py);
	}
	if tile(cx).has_outpost(0) {
		draw_outpost_sprite(cx, player, x, y, surface, px, py);
	}
	if tile(cx).has_victory_location() && !tile(cx).has_city() {
		draw_victory_point_sprite(cx, surface, px, py);
	}
}

pub fn draw_roads(
	cx: &mut UiCx<'_>,
	player: i32,
	x: i32,
	y: i32,
	surface: SurfaceAt,
	px: i32,
	py: i32,
) {
	let gs = &*cx.gs;
	let at = |tx: i32, ty: i32| tile_xy(gs, tx, ty);
	let p = player as u32;
	if !at(x, y).has_road(gs, p) {
		return;
	}
	// The roads to the eight neighbours, but where both tiles have
	// railroads.
	let mut joined = 0u32;
	for k in 1..9 {
		let (dx, dy) = civ3_game::map::map::neighbor_offset(k);
		let nx = wrap_x(gs, dx + x);
		let ny = wrap_y(gs, dy + y);
		if !gs.scenario.map.in_bounds(nx, ny) {
			continue;
		}
		if !at(nx, ny).has_road(gs, p) {
			continue;
		}
		if at(nx, ny).has_railroad(gs, p) && at(x, y).has_railroad(gs, p) {
			continue;
		}
		joined |= 1 << (k - 1);
	}
	// A lone road shows but on a city's tile or under a railroad.
	if joined == 0 && (at(x, y).has_city() || at(x, y).has_railroad(gs, 0)) {
		return;
	}
	draw_road_sprite(cx, joined as i32, surface, px, py);
}

pub fn draw_railroads(
	cx: &mut UiCx<'_>,
	player: i32,
	x: i32,
	y: i32,
	surface: SurfaceAt,
	px: i32,
	py: i32,
) {
	let gs = &*cx.gs;
	let at = |tx: i32, ty: i32| tile_xy(gs, tx, ty);
	let p = player as u32;
	if !at(x, y).has_railroad(gs, p) {
		return;
	}
	let mut joined = 0u32;
	for k in 1..9 {
		let (dx, dy) = civ3_game::map::map::neighbor_offset(k);
		let nx = wrap_x(gs, dx + x);
		let ny = wrap_y(gs, dy + y);
		if !gs.scenario.map.in_bounds(nx, ny) {
			continue;
		}
		if at(nx, ny).has_railroad(gs, p) {
			joined |= 1 << (k - 1);
		}
	}
	// A lone railroad shows but on a city's tile.
	if joined == 0 && at(x, y).has_city() {
		return;
	}
	let mut rng = seeded(gs, x, y, 15221, 3);
	// All eight joined: one of 17 pictures from there.
	let picture = if joined == 0xff {
		joined as i32 + (rng.draw(0x11) & 0xffff)
	} else {
		joined as i32
	};
	draw_railroad_sprite(cx, picture, surface, px, py);
}

pub fn draw_tufts_and_rocks(
	cx: &mut UiCx<'_>,
	x: i32,
	y: i32,
	surface: SurfaceAt,
	px: i32,
	py: i32,
) {
	let gs = &*cx.gs;
	let mut rng = seeded(gs, x, y, 64536, 4);
	let t = tile_xy(gs, x, y);
	// One of three pictures of the terrain's, by a generator of its own; with
	// whether the tile is a landmark, but tundra's and flood plains'.
	let (terrain, shield) = (t.terrain_type(), t.has_bonus_shield());
	let picture = rng.draw(3) & 0xffff;
	match terrain {
		Tile::DESERT => draw_tufts_and_rocks_desert_sprite(cx, picture, surface, px, py),
		Tile::PLAINS => draw_tufts_and_rocks_plains_sprite(cx, picture, surface, px, py),
		Tile::GRASSLAND if shield => {
			draw_tufts_and_rocks_grassland_shield_sprite(cx, picture, surface, px, py);
		}
		Tile::GRASSLAND => draw_tufts_and_rocks_grassland_sprite(cx, picture, surface, px, py),
		Tile::TUNDRA => draw_tufts_and_rocks_tundra_sprite(cx, picture, surface, px, py),
		Tile::FLOOD_PLAIN => draw_tufts_and_rocks_flood_plain_sprite(cx, picture, surface, px, py),
		_ => {}
	}
}

pub fn draw_territory_boundaries(
	cx: &mut UiCx<'_>,
	x: i32,
	y: i32,
	surface: SurfaceAt,
	px: i32,
	py: i32,
) {
	let gs = &*cx.gs;
	let owner_of = |tx: i32, ty: i32| u32::from(tile_xy(gs, tx, ty).territory());
	let terrain = |tx: i32, ty: i32| tile_xy(gs, tx, ty).terrain_type();
	let owner = owner_of(x, y);
	// Hills, volcanoes and mountains, each asked anew in that order.
	let high = terrain(x, y) == Tile::HILLS
		|| terrain(x, y) == Tile::VOLCANO
		|| terrain(x, y) == Tile::MOUNTAINS;
	if owner == 0 {
		return;
	}
	// Each diagonal neighbour of another owner (none counts): the border
	// on its side, raised a little; between two high tiles, outer or not by
	// a pattern of their middle's coordinates [guess: to break up the line].
	for k in 0..4 {
		let gs = &*cx.gs;
		let nx = wrap_x(gs, x + (k & 1) * 2 - 1);
		let ny = wrap_y(gs, y + (k / 2) * 2 - 1);
		if !gs.scenario.map.in_bounds(nx, ny) {
			continue;
		}
		let owner_of = |tx: i32, ty: i32| u32::from(tile_xy(gs, tx, ty).territory());
		if owner_of(nx, ny) == owner {
			continue;
		}
		let terrain = |tx: i32, ty: i32| tile_xy(gs, tx, ty).terrain_type();
		let outer = high
			&& (terrain(nx, ny) == Tile::MOUNTAINS
				|| terrain(nx, ny) == Tile::VOLCANO
				|| terrain(nx, ny) == Tile::HILLS)
			&& {
				let (mx, my) = ((x + nx) / 2, (y + ny) / 2);
				if k == 1 || k == 2 {
					(3 * mx - my) % 7 != 0 && (mx + 2 * my) % 5 != 0 && (7 * mx + my) % 11 != 0
				} else {
					(3 * mx - my) % 5 != 0 && (mx - 2 * my) % 5 != 0
				}
			};
		let raised = py - if gs.scenario.map.is_zoomed(gs) { 4 } else { 8 };
		draw_territory_boundary_sprite(cx, owner as i32, k, outer, surface, px, raised);
	}
}

// ------------------------------------------------ its making and its end

/// The names of the art files it read last, emptied: each one's first byte.
const LOADED_NAMES: [usize; 32] = [
	0, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 36, 37, 39, 40, 41, 42, 43, 44,
	45, 31, 32, 33, 34, 35,
];

/// The renderer made (0x004c2980): its surface and its sprites and arrays of
/// sprites, in their order, by their own constructors (the surface first,
/// with the base's fields below, as the base's constructor makes them);
/// then no city, its area empty, no resources' arrays and the names of the
/// art it read last emptied. The renderer is the scenario's map's, which
/// the scenario's static constructor makes, with no graphics yet.
pub fn construct(es: &mut EngineState, renderer: &mut Civ3Painter) {
	renderer.surface = Buffer::new(&mut Statics(es));
	// The base's: no grid nor range shown, both colours none (-1), no tile
	// to show the range around and no map.
	renderer.grid = 0;
	renderer.range_shown = 0;
	renderer.grid_color = 0xffff_ffff;
	renderer.grid_line_width = 1;
	renderer.highlight_color = 0xffff_ffff;
	renderer.highlight_line_width = 1;
	renderer.highlight_range = 0;
	renderer.highlight_x = -1;
	renderer.highlight_y = -1;
	renderer.clean_map_layers = 0x1ae80;
	renderer.map_at = None;
	for &sprites in SPRITE_ARRAYS {
		for sprite in sprite_array(renderer, sprites) {
			*sprite = Sprite::new();
		}
	}
	renderer.surface.buffer_vtable = BufferClass {
		vtable: vtable!(CIV3_PAINTER_VTABLE),
		owner_window: None,
	};
	renderer.city = None;
	renderer.unused_painter_word = 0;
	renderer.area_left = 0;
	renderer.area_top = 0;
	renderer.area_right = 0;
	renderer.area_bottom = 0;
	renderer.resource_sprites = None;
	renderer.resource_shadow_sprites = None;
	for at in LOADED_NAMES {
		renderer.cached_art_paths[at].data_mut()[0] = 0;
	}
	// The rivers' two names, and the terrain's nine.
	for name in &mut renderer.cached_river_paths {
		name.data_mut()[0] = 0;
	}
	for name in &mut renderer.cached_terrain_paths {
		name.data_mut()[0] = 0;
	}
	// The original empties 81 terrain names 0x104 bytes apart from 0x3570,
	// past the nine into the fields after them: a byte each 0x104 bytes
	// from the city's (0x3e94) on, into the sprites made above. Of the
	// fields it meets, the city and the sprites' pointers and sizes are 0
	// already; the low byte of seven sprites' flags, which their
	// constructor leaves, is cleared here; and the low byte of seven
	// others' vtable words (sprites 14 of flood plains, 63 of fog, 15, 80,
	// 145, and 210 of railroads, and 3 of roads) is never dispatched through
	// and has no counterpart field on `Sprite`.
	for (sprites, index) in [
		(S::FogTiles, 3),
		(S::FogTiles, 68),
		(S::RailroadTiles, 20),
		(S::RailroadTiles, 85),
		(S::RailroadTiles, 150),
		(S::RailroadTiles, 215),
		(S::RoadTiles, 8),
	] {
		if let Some(sprite) = sprite_at(renderer, sprites, index) {
			sprite.flags &= !0xff;
		}
	}
}

/// The renderer destroyed (0x004c7ae0, as the map's destructor ends its
/// members): the resources' arrays deleted, through their first sprite's
/// vector deleting destructor (unload_good_icons); its sprites
/// destroyed in reverse; then its surface, which takes the standalone
/// surface's class again.
pub fn destruct(cx: &mut UiCx<'_>) {
	unload_good_icons(cx);
	let renderer = &mut cx.gs.scenario.map.renderer;
	for &sprites in SPRITE_ARRAYS.iter().rev() {
		for sprite in sprite_array(renderer, sprites).iter_mut().rev() {
			sprite.destruct(cx.es);
		}
	}
	let mut surface = std::mem::take(&mut cx.gs.scenario.map.renderer.surface);
	surface.destruct(cx);
	cx.gs.scenario.map.renderer.surface = surface;
}

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn the_runs_cut_into_the_arrays_after_theirs() {
		let mut r = Civ3Painter::default();
		// large_marsh's 3 rows of 4 run 4 into small_marsh.
		r.small_marsh[3].flags = 7;
		assert_eq!(
			sprite_at(&mut r, S::LargeMarsh, 11).map(|s| s.flags),
			Some(7)
		);
		assert!(sprite_at(&mut r, S::CampSprite, -1).is_none());
		assert!(sprite_at(&mut r, S::LandmarkTerrainSprites, 729).is_none());
		r.landmark_terrain_sprites[728].flags = 9;
		assert_eq!(
			sprite_at(
				&mut r,
				S::TerrainSprites,
				729 * 2 - 1 + 32 + 8 + 16 + 8 + 10 + 12 + 16
			)
			.map(|s| s.flags),
			Some(9)
		);
		let total: usize = SPRITE_COUNTS.iter().sum();
		assert_eq!(total * Sprite::SIZE as usize, 0x20ef0 - 0x3eb4);
		// Each art's runs, and the table's end.
		let used: usize = ARTS.iter().map(|a| a.runs).sum::<usize>() + VICTORY_ART.runs;
		assert_eq!(used, RUNS.len());
	}
}
