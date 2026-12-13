//! The map's renderer (C3X's Map_Renderer): the object that draws the map a
//! tile at a time, a layer of the tile at a time, through its virtual table
//! of 73 slots. The game's map holds it in place (`Civ3World::renderer`), so the
//! type is the rules'; its methods are the interface's (`civ3-ui`'s
//! `map::map_renderer`), as are its vtable's slots.

use civ3_base::hash::{Hasher, Visit};
use civ3_base::{Fields, FixedString};
use civ3_engine::flc::Sprite;
use civ3_engine::pcx::{Buffer, Clip};

use crate::city::CityRef;
use crate::map::TheMap;

/// The renderer: its surface (the base, 0x000 to 0x2b7) and its own fields.
#[derive(Fields, Clone)]
#[hash(custom)]
pub struct Civ3Painter {
	pub surface: Buffer,
	/// 0x2b8, the map's grid shown (C3X's MapGrid_Flag)
	pub grid: i32,
	/// 0x2bc, a mode's range around a tile shown (C3X's b_Action_Mode)
	pub range_shown: i32,
	/// 0x2c0
	pub grid_color: u32,
	/// 0x2c4, the editor's drawGrid passes this as the pen width. The game
	/// always draws a single pixel regardless of the stored width.
	pub grid_line_width: i32,
	/// 0x2c8
	pub highlight_color: u32,
	/// 0x2cc, the corresponding pen width for drawHighlight in the editor.
	pub highlight_line_width: i32,
	/// 0x2d0, the mode's range (C3X's Action_Mode_Range)
	pub highlight_range: i32,
	/// 0x2d4, the tile it is around
	pub highlight_x: i32,
	/// 0x2d8
	pub highlight_y: i32,
	/// 0x2dc, layers removed by WorldPainter::realPaint in clean map mode.
	pub clean_map_layers: u32,
	/// 0x2e0, the map it draws
	#[hash(skip)]
	pub map_at: Option<TheMap>,
	#[layout(offset = 0x3ac)]
	pub cached_art_paths: [FixedString<0x104>; 47],
	pub cached_river_paths: [FixedString<0x104>; 2],
	pub cached_terrain_paths: [FixedString<0x104>; 9],
	/// 0x3e94, the city of the open city screen (CityManagementWindow::button sets the
	/// map's renderer's, 0x0041b7a4; CityManagementWindow::close_city_management clears it,
	/// 0x00421bfd), or none: the fog leaves only the tiles it works lit.
	#[hash(skip)]
	pub city: Option<CityRef>,
	/// 0x3e98, cleared beside the city in Civ3Painter::Civ3Painter and never read.
	pub unused_painter_word: i32,
	// Its place on the screen, right and bottom exclusive, which its
	// Civ3Painter::initPainter sets.
	/// 0x3e9c
	pub area_left: i32,
	/// 0x3ea0
	pub area_top: i32,
	/// 0x3ea4
	pub area_right: i32,
	/// 0x3ea8
	pub area_bottom: i32,
	/// 0x3eac, the resources' pictures (Art\resources.pcx) by a GOOD
	/// record's icon, or none (Civ3Painter::loadSprites).
	#[hash(skip)]
	pub resource_sprites: Option<Box<[Sprite]>>,
	/// 0x3eb0, their shadows (Art\resources_shadows.pcx)
	#[hash(skip)]
	pub resource_shadow_sprites: Option<Box<[Sprite]>>,
	/// 0x3eb4
	pub camp_sprite: Sprite,
	/// 0x3ee0
	pub mine_sprite: Sprite,
	/// 0x3f0c
	pub victory_sprite: Sprite,
	/// 0x3f38
	pub flood_plain_tiles: [Sprite; 16],
	/// 0x41f8
	pub fog_tiles: [Sprite; 81],
	/// 0x4fe4
	pub polar_icecap_tiles: [Sprite; 32],
	/// 0x5564
	pub railroad_tiles: [Sprite; 272],
	/// 0x8424
	pub road_tiles: [Sprite; 256],
	/// 0xb024
	pub airfields: [Sprite; 2],
	/// 0xb07c
	pub airfield_shadows: [Sprite; 2],
	/// 0xb0d4
	pub colonies: [Sprite; 4],
	/// 0xb184
	pub fortresses: [Sprite; 4],
	/// 0xb234
	pub barricades: [Sprite; 4],
	/// 0xb2e4
	pub goody_huts: [Sprite; 8],
	/// 0xb444
	pub outpost_sprites: [Sprite; 3],
	/// 0xb4c8
	pub outpost_shadows: [Sprite; 3],
	/// 0xb54c
	pub pollution_tiles: [Sprite; 25],
	/// 0xb998
	pub crater_tiles: [Sprite; 25],
	/// 0xbde4
	pub radar_sprites: [Sprite; 1],
	/// 0xbe10
	pub radar_shadows: [Sprite; 1],
	/// 0xbe3c
	pub desert_yields: [Sprite; 3],
	/// 0xbec0
	pub flood_plain_yields: [Sprite; 3],
	/// 0xbf44
	pub grassland_yields: [Sprite; 3],
	/// 0xbfc8
	pub shield_grassland_yields: [Sprite; 3],
	/// 0xc04c
	pub plains_yields: [Sprite; 3],
	/// 0xc0d0
	pub tundra_yields: [Sprite; 3],
	/// 0xc154
	pub waterfall_tiles: [Sprite; 4],
	/// 0xc204
	pub landmark_markers: [Sprite; 7],
	/// 0xc338
	pub large_marsh: [Sprite; 8],
	/// 0xc498
	pub small_marsh: [Sprite; 12],
	/// 0xc6a8
	pub volcano_tiles: [Sprite; 64],
	/// 0xd1a8
	pub large_forests: [Sprite; 24],
	/// 0xd5c8
	pub small_forests: [Sprite; 30],
	/// 0xdaf0
	pub pine_forests: [Sprite; 36],
	/// 0xe120
	pub irrigation_tiles: [Sprite; 64],
	/// 0xec20
	pub large_jungles: [Sprite; 8],
	/// 0xed80
	pub small_jungles: [Sprite; 12],
	/// 0xef90
	pub mountain_tiles: [Sprite; 64],
	/// 0xfa90
	pub hill_sprites: [Sprite; 48],
	/// 0x102d0
	pub terrain_sprites: [Sprite; 729],
	/// 0x1801c
	pub river_sprites: [Sprite; 32],
	/// 0x1859c
	pub border_sprites: [Sprite; 8],
	/// 0x186fc
	pub landmark_mountains: [Sprite; 16],
	/// 0x189bc
	pub landmark_large_forests: [Sprite; 8],
	/// 0x18b1c
	pub landmark_small_forests: [Sprite; 10],
	/// 0x18cd4
	pub landmark_pines: [Sprite; 12],
	/// 0x18ee4
	pub landmark_hills: [Sprite; 16],
	/// 0x191a4
	pub landmark_terrain_sprites: [Sprite; 729],
}

/// The game's walk reads only its surface's class (its sprites and paths
/// are the interface's art).
impl Visit for Civ3Painter {
	fn visit(&self, h: &mut Hasher<'_>) {
		self.surface.buffer_vtable.visit(h);
	}
}

impl Default for Civ3Painter {
	fn default() -> Self {
		fn sprites<const N: usize>() -> [Sprite; N] {
			std::array::from_fn(|_| Sprite::default())
		}
		Civ3Painter {
			surface: Buffer::default(),
			grid: 0,
			range_shown: 0,
			grid_color: 0,
			grid_line_width: 0,
			highlight_color: 0,
			highlight_line_width: 0,
			highlight_range: 0,
			highlight_x: 0,
			highlight_y: 0,
			clean_map_layers: 0,
			map_at: None,
			cached_art_paths: [FixedString::new(); 47],
			cached_river_paths: [FixedString::new(); 2],
			cached_terrain_paths: [FixedString::new(); 9],
			city: None,
			unused_painter_word: 0,
			area_left: 0,
			area_top: 0,
			area_right: 0,
			area_bottom: 0,
			resource_sprites: None,
			resource_shadow_sprites: None,
			camp_sprite: Sprite::default(),
			mine_sprite: Sprite::default(),
			victory_sprite: Sprite::default(),
			flood_plain_tiles: sprites(),
			fog_tiles: sprites(),
			polar_icecap_tiles: sprites(),
			railroad_tiles: sprites(),
			road_tiles: sprites(),
			airfields: sprites(),
			airfield_shadows: sprites(),
			colonies: sprites(),
			fortresses: sprites(),
			barricades: sprites(),
			goody_huts: sprites(),
			outpost_sprites: sprites(),
			outpost_shadows: sprites(),
			pollution_tiles: sprites(),
			crater_tiles: sprites(),
			radar_sprites: sprites(),
			radar_shadows: sprites(),
			desert_yields: sprites(),
			flood_plain_yields: sprites(),
			grassland_yields: sprites(),
			shield_grassland_yields: sprites(),
			plains_yields: sprites(),
			tundra_yields: sprites(),
			waterfall_tiles: sprites(),
			landmark_markers: sprites(),
			large_marsh: sprites(),
			small_marsh: sprites(),
			volcano_tiles: sprites(),
			large_forests: sprites(),
			small_forests: sprites(),
			pine_forests: sprites(),
			irrigation_tiles: sprites(),
			large_jungles: sprites(),
			small_jungles: sprites(),
			mountain_tiles: sprites(),
			hill_sprites: sprites(),
			terrain_sprites: sprites(),
			river_sprites: sprites(),
			border_sprites: sprites(),
			landmark_mountains: sprites(),
			landmark_large_forests: sprites(),
			landmark_small_forests: sprites(),
			landmark_pines: sprites(),
			landmark_hills: sprites(),
			landmark_terrain_sprites: sprites(),
		}
	}
}

impl Civ3Painter {
	// The WorldPainter and Civ3Painter slots (thiscall). The
	// tile's layers take the player who looks, the tile, the surface and the
	// tile's place on it; the pictures' slots the surface, the place and
	// what to draw.
	/// 5 () -> bool in al: the clean map is shown (Civ3Painter::shouldDrawClean)
	pub const SHOULD_DRAW_CLEAN: u32 = 0x014;
	/// 6 (x, y, surface, px, py, neighbours)
	pub const DRAW_BASE_TERRAIN: u32 = 0x018;
	/// 7 (player, x, y, surface, px, py)
	pub const DRAW_CITY_SPRITES: u32 = 0x01c;
	/// 8 (x, y, surface, px, py)
	pub const DRAW_FORESTS_AND_JUNGLES: u32 = 0x020;
	/// 9 (player, x, y, surface, px, py)
	pub const DRAW_GOODS: u32 = 0x024;
	/// 10 (x, y, surface, px, py, layers)
	pub const DRAW_HILLS_AND_MOUNTAINS: u32 = 0x028;
	/// 11 (player, x, y, surface, px, py)
	pub const DRAW_IRRIGATION: u32 = 0x02c;
	/// 12 (player, x, y, surface, px, py)
	pub const DRAW_MISC_SPRITES: u32 = 0x030;
	/// 13 (player, x, y, surface, px, py)
	pub const DRAW_POLLUTION: u32 = 0x034;
	/// 14 (player, x, y, surface, px, py)
	pub const DRAW_RAILROADS: u32 = 0x038;
	/// 15 (x, y, surface, px, py, layers)
	pub const DRAW_RIVERS: u32 = 0x03c;
	/// 16 (player, x, y, surface, px, py)
	pub const DRAW_ROADS: u32 = 0x040;
	/// 17 (x, y, surface, px, py)
	pub const DRAW_TERRITORY_BOUNDARIES: u32 = 0x044;
	/// 18 (x, y, surface, px, py)
	pub const DRAW_TUFTS_AND_ROCKS: u32 = 0x048;
	/// 19 (player, px, py, surface, neighbours, x, y, layers)
	pub const DRAW_VERT_TILE: u32 = 0x04c;
	/// 20 (player, px, py, surface, rect, x, y): the layers' passes, the
	/// player cleared where the debug bits show everything
	pub const REAL_PAINT: u32 = 0x050;
	/// 21 (player, px, py, surface, rect, x, y, layers)
	pub const DELEGATE_PAINT: u32 = 0x054;
	/// 22 (player, x, y, surface, px, py)
	pub const DRAW_AIRFIELD_SPRITE: u32 = 0x058;
	/// 23 (tribe, surface, px, py)
	pub const DRAW_BARBARIAN_CAMP_SPRITE: u32 = 0x05c;
	/// 24 (art's high bits, art's low byte, surface, px, py, neighbours, landmark)
	pub const DRAW_BASE_TERRAIN_SPRITE: u32 = 0x060;
	/// 25 (player, x, y, surface, px, py)
	pub const DRAW_CITY: u32 = 0x064;
	/// 26 (player, x, y, surface, px, py)
	pub const DRAW_COLONY_SPRITE: u32 = 0x068;
	/// 27 (sides, surface, px, py)
	pub const DRAW_FLOOD_PLAIN_SPRITE: u32 = 0x06c;
	/// 28 (kind, picture, surface, px, py, landmark)
	pub const DRAW_FOREST_LARGE_SPRITE: u32 = 0x070;
	/// 29
	pub const DRAW_FOREST_PINE_SPRITE: u32 = 0x074;
	/// 30
	pub const DRAW_FOREST_SMALL_SPRITE: u32 = 0x078;
	/// 31 (player, x, y, surface, px, py)
	pub const DRAW_FORTRESS_SPRITE: u32 = 0x07c;
	/// 32 (player, x, y, surface, px, py)
	pub const DRAW_BARRICADE_SPRITE: u32 = 0x080;
	/// 33 (icon, player, x, y, surface, px, py)
	pub const DRAW_GOOD_SPRITE: u32 = 0x084;
	/// 34 (picture, surface, px, py)
	pub const DRAW_GOODY_HUT_SPRITE: u32 = 0x088;
	/// 35 (surface, x, y, px, py)
	pub const DRAW_GRID: u32 = 0x08c;
	/// 36 (surface, x, y, px, py)
	pub const DRAW_HIGHLIGHT: u32 = 0x090;
	/// 37 (kind, corners, surface, px, py, landmark)
	pub const DRAW_HILL_SPRITE: u32 = 0x094;
	/// 38 (base terrain, corners, surface, px, py)
	pub const DRAW_IRRIGATION_SPRITE: u32 = 0x098;
	/// 39 (kind, picture, surface, px, py)
	pub const DRAW_JUNGLE_LARGE_SPRITE: u32 = 0x09c;
	/// 40
	pub const DRAW_JUNGLE_SMALL_SPRITE: u32 = 0x0a0;
	/// 41 (surface, px, py)
	pub const DRAW_MINE_SPRITE: u32 = 0x0a4;
	/// 42 (kind, corners, surface, px, py, landmark)
	pub const DRAW_MOUNTAIN_SPRITE: u32 = 0x0a8;
	/// 43 (kind, picture, surface, px, py)
	pub const DRAW_MARSH_LARGE_SPRITE: u32 = 0x0ac;
	/// 44
	pub const DRAW_MARSH_SMALL_SPRITE: u32 = 0x0b0;
	/// 45 (kind, corners, surface, px, py)
	pub const DRAW_VOLCANO_SPRITE: u32 = 0x0b4;
	/// 46 (player, x, y, surface, px, py)
	pub const DRAW_OUTPOST_SPRITE: u32 = 0x0b8;
	/// 47 (picture, surface, px, py)
	pub const DRAW_POLAR_ICE_SPRITE: u32 = 0x0bc;
	/// 48 (picture, surface, px, py)
	pub const DRAW_POLLUTION_SPRITE: u32 = 0x0c0;
	/// 49 (picture, surface, px, py)
	pub const DRAW_CRATER_SPRITE: u32 = 0x0c4;
	/// 50 (picture, surface, px, py)
	pub const DRAW_RAILROAD_SPRITE: u32 = 0x0c8;
	/// 51 (sides, picture, surface, px, py)
	pub const DRAW_RIVER_SPRITE: u32 = 0x0cc;
	/// 52 (picture, surface, px, py)
	pub const DRAW_ROAD_SPRITE: u32 = 0x0d0;
	/// 53 (picture, surface, px, py)
	pub const DRAW_RUIN_SPRITE: u32 = 0x0d4;
	/// 54 (player, surface, x, y, px, py), a no-op in the game.
	pub const DRAW_START_LOCATION: u32 = 0x0d8;
	/// 55 (player, side, outer, x, y, surface, px, py)
	pub const DRAW_TERRITORY_BOUNDARY_SPRITE: u32 = 0x0dc;
	/// 56 (player, surface, x, y, px, py), a no-op in the game.
	pub const DRAW_TEXT: u32 = 0x0e0;
	/// 57 (player, x, y, surface, px, py)
	pub const DRAW_TOWER_SPRITE: u32 = 0x0e4;
	/// 58 (terrain, surface, px, py)
	pub const DRAW_LANDMARK_OVERLAY_GRAPHIC: u32 = 0x0e8;
	/// 59 (picture, surface, px, py, landmark)
	pub const DRAW_TUFTS_AND_ROCKS_DESERT_SPRITE: u32 = 0x0ec;
	/// 60 (picture, surface, px, py)
	pub const DRAW_TUFTS_AND_ROCKS_FLOOD_PLAIN_SPRITE: u32 = 0x0f0;
	/// 61 (picture, surface, px, py, landmark)
	pub const DRAW_TUFTS_AND_ROCKS_GRASSLAND_SPRITE: u32 = 0x0f4;
	/// 62
	pub const DRAW_TUFTS_AND_ROCKS_GRASSLAND_SHIELD_SPRITE: u32 = 0x0f8;
	/// 63
	pub const DRAW_TUFTS_AND_ROCKS_PLAINS_SPRITE: u32 = 0x0fc;
	/// 64 (picture, surface, px, py)
	pub const DRAW_TUFTS_AND_ROCKS_TUNDRA_SPRITE: u32 = 0x100;
	/// 65 (player, x, y, surface, px, py), a no-op in the game.
	pub const DRAW_UNIT: u32 = 0x104;
	/// 66 (player, x, y, surface, px, py)
	pub const DRAW_VICTORY_POINT_SPRITE: u32 = 0x108;
	/// 67 (picture, surface, px, py)
	pub const DRAW_WATERFALL_SPRITE: u32 = 0x10c;
	/// 68 (): the grid flipped (0x004c39a0) and its preference written
	pub const TOGGLE_GRID: u32 = 0x110;
	/// 69 (map): the grid's and the range's colours by jgl's pixels, and the map
	pub const INIT_PAINTER: u32 = 0x114;
	/// 70 (player, px, py, surface, x, y)
	pub const PAINT_TILE: u32 = 0x118;
	/// 71 (player, surface, 0): the tiles the screen shows (C3X's Draw_Tiles)
	pub const PAINT_WORLD: u32 = 0x11c;
	/// 72 (): Civ3Painter::loadSprites
	pub const LOAD_SPRITES: u32 = 0x120;

	// The tile's layers (the `layers` of slots 19 and 21), of which tiles of
	// an odd x + y take the first four and those of an even one the rest
	// [guess: the two halves of a tile's diamond].
	pub const ODD_LAYERS: u32 = 0xfffe000f;
	pub const EVEN_LAYERS: u32 = 0xfffffff0;

	pub fn surface(&mut self) -> &mut Buffer {
		&mut self.surface
	}
	/// Its place on the screen, as a rectangle.
	pub fn area(&self) -> Clip {
		Clip {
			left: self.area_left,
			top: self.area_top,
			right: self.area_right,
			bottom: self.area_bottom,
		}
	}
	pub fn map(&self) -> Option<TheMap> {
		self.map_at
	}
}
