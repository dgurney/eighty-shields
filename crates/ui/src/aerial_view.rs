//! The City View (the global aerial view, the window of class 0x00665538): a
//! city drawn from above, which the city screen's button, the tile's menu,
//! the cultural advisor and the domestic advisor open
//! (`CityView::goto_city`). Its art is loaded as it opens
//! (`city::aerial_view_art`) and drawn as it paints
//! (`city::aerial_view_draw`); its window's methods are in
//! `city::aerial_view`.
//!
//! The city is drawn on a grid of 13 rows of 17 lots, read from the layouts'
//! table (aerial_view_lots) by the city's size: a building's index of the
//! scenario's, or a `Lot` code. Lots are drawn back to front in three passes
//! (aerial_view_lot_layers), each from the top right's diagonal to the
//! bottom left's. A building is drawn with its art: which of the art files'
//! pictures it takes is its "art", an index of the original game's buildings
//! (-6 for none), which `aerial_view_art_key` names by its Civilopedia key.

use civ3_base::Fields;
use civ3_engine::flc::{Sprite, SpriteRef};
use civ3_engine::pcx::Buffer;
use civ3_engine::regions::WindowId;
use civ3_engine::state::EngineState;
use civ3_game::city::CityRef;

use crate::controls::FlatButton;
use crate::engine::form::GraphicWindow;
use crate::windows::{ClassId, Embedded, Held, WindowClass, Windows};

/// `CityView` (vtable city_view_vtable, 0x00665538; its surface's
/// city_view_surface_vtable, 0x00665520), 0x2954 bytes as far as its code
/// reads it: a form, its close button, the surface its buildings are drawn
/// on by index for the mouse (`hit_map`), its art and its city's plan.
///
/// The sprites it holds by value (its background, its spare sprite and the
/// terrain's) and its hit map are entries of the engine's arenas, made with
/// it; the sprites of the heap that its art makes are entries of the
/// engine's sprites, made and deleted where the original news and deletes
/// them.
#[derive(Fields, Clone, Debug)]
#[save(none)]
pub struct CityView {
	#[hash(skip)]
	pub form: GraphicWindow,
	/// 0x0574
	#[hash(skip)]
	pub close_button: Embedded<FlatButton>,
	/// 0x0c48, the towers' storeys drawn so far (`CityView::draw_building`),
	/// each the next of its pictures: the lower's and the upper's.
	pub low_towers_drawn: i32,
	/// 0x0c4c
	pub high_towers_drawn: i32,
	/// 0x0c50, 1 where a tile in the city's radius has a river
	/// (`CityView::compute_city_terrain_and_water`).
	pub near_river: i32,
	/// 0x0c54, each building's index drawn in its pixels' colour, 255
	/// elsewhere.
	#[hash(skip)]
	pub hit_map: Held<Buffer>,
	/// 0x0f0c, the building under the mouse, -1 for none
	pub hovered: i32,
	/// 0x0f10, the one the mouse was last told of
	pub last_hovered: i32,
	/// 0x0f14, left, top, right, bottom
	pub close_box: [i32; 4],
	/// 0x0f24, the backgrounds (`CityView::set_background_art`) loaded, by
	/// terrain and layout: never read.
	pub backgrounds_loaded: [u8; 12],
	/// 0x0f30, the flood plain's river (`Water::flood_plain`) meets water
	/// next to the city (`CityView::compute_city_terrain_and_water`).
	pub river_mouth: u8,
	/// 0x0f31, the city cursor shown over a building
	pub cursor_set: u8,
	/// 0x0f34
	#[hash(skip)]
	pub background: Held<Sprite>,
	/// 0x0f60, by the scenario's building index (or 0x4f + art for an art
	/// no building's key names): whether a building took an art, and which.
	pub art_taken: [u8; 0x9e],
	/// 0x1000, -6 for none
	pub art_of: [i32; 0x9e],
	/// 0x1278, the buildings' pictures and their shadows, each a sprite of
	/// the heap that its vtable's slot 0 deletes, or null.
	#[hash(skip)]
	pub building_sprites: [Option<SpriteRef>; 0x9e],
	/// 0x14f0
	#[hash(skip)]
	pub building_shadows: [Option<SpriteRef>; 0x9e],
	/// 0x1768, the houses (`Lot::houses`' and the lots no building of the
	/// city stands on), by their 12 kinds, and their shadows.
	#[hash(skip)]
	pub house_sprites: [Option<SpriteRef>; 12],
	/// 0x1798
	#[hash(skip)]
	pub house_shadows: [Option<SpriteRef>; 12],
	/// 0x17c8, the roads, by the mask of the four ways they leave a corner
	/// (1 to 15) less one, then the pictures of the lots of the main road:
	/// its lots (`Lot::ROAD_MAIN`), its ends' (`ROAD_END`) and the third
	/// kind (`ROAD_PIECE`).
	#[hash(skip)]
	pub road_sprites: [Option<SpriteRef>; 18],
	/// 0x1810, the walls', palisade's, trees' and harbour's pieces, each a
	/// sprite of the heap or null (`CityView::load_walls`, `load_wonders`,
	/// `load_buildings_by_culture`; their order in `city::aerial_view_draw`). The
	/// original's constructor makes a sprite in place at 0x1820, the fifth's
	/// place, and its destructor releases what is left there as a sprite
	/// (`CityView::destruct`).
	#[hash(skip)]
	pub pieces: [Option<SpriteRef>; 14],
	/// The sprite at 0x1820 overlaps `pieces[4..14]`. Only its flags
	/// at 0x1820 + 0x28 lie beyond the array.
	pub overlaid_sprite_flags: u32,
	/// 0x184c, a sprite that the constructor makes and the destructor
	/// releases, which nothing else uses.
	#[hash(skip)]
	pub spare_sprite: Held<Sprite>,
	/// 0x1878, by the terrain: the river in front of the city, the river
	/// behind it, no river, the coast to the right, the coast behind, the
	/// island to the left and the harbour (`CityView::load_water_art`).
	#[hash(skip)]
	pub terrain_sprites: [[Held<Sprite>; 7]; 4],
	/// 0x1d48, the towers' storeys of the industrial and modern eras
	/// (`Lot::TOWER_LOW` and `TOWER_HIGH`), each drawn in turn, and their
	/// shadows.
	#[hash(skip)]
	pub low_tower_sprites: [Option<SpriteRef>; 6],
	/// 0x1d60
	#[hash(skip)]
	pub high_tower_sprites: [Option<SpriteRef>; 4],
	/// 0x1d70
	#[hash(skip)]
	pub low_tower_shadows: [Option<SpriteRef>; 6],
	/// 0x1d88
	#[hash(skip)]
	pub high_tower_shadows: [Option<SpriteRef>; 4],
	/// 0x1d98, the empty plots of a building that the city built and lacks,
	/// by the shape of its art (aerial_view_art_shapes, 0 to 5), then the
	/// ruins of a landmark (`small_ruins`, `large_ruins`); and their
	/// shadows.
	#[hash(skip)]
	pub plot_sprites: [Option<SpriteRef>; 8],
	/// 0x1db8
	#[hash(skip)]
	pub plot_shadows: [Option<SpriteRef>; 8],
	/// 0x1dd8, by lot: what to draw it as instead of choosing (a house's
	/// kind, negated, or the lot's building), which is always -8, none: the
	/// start-up, the open and the keys that close it fill it, and nothing
	/// else writes it.
	pub lot_override: [i32; 13 * 17],
	/// 0x214c, by building index: `CityView::check_and_draw_full_page` draws a
	/// building twice where it is positive, which it never is: the start-up
	/// and the open fill it with -1, and nothing else writes it.
	pub landmark_twice: [i32; 0xff],
	/// 0x2548
	#[hash(skip)]
	pub city: Option<CityRef>,
	/// 0x254c, the city's owner's
	pub era: i32,
	/// 0x2550, its civilization's culture group
	pub culture: i32,
	/// 0x2554, the size of the plan: 0 to 2
	pub layout: i32,
	/// 0x2558, the roads' grid, 14 rows of 18 corners around the lots: -1
	/// where no road may run, 0 where none does, 1 where one does.
	pub roads: [i32; 14 * 18],
	/// 0x2948, 0 from `CityView::set_city`
	pub word_after_roads: i32,
	/// 0x294c, `Terrain`: the background's
	pub terrain: i32,
	/// 0x2950, `Water`: the river and the coast
	pub water: i32,
}

impl CityView {
	pub const SIZE: u32 = 0x2954;

	pub const ROWS: i32 = 13;
	pub const COLUMNS: i32 = 17;
	/// The pictures by building index: the scenario's first 0x4f, then
	/// 0x4f + art.
	pub const ART_SLOTS: i32 = 0x9e;
	/// What `art_of` holds for a building that took none.
	pub const NO_ART: i32 = -6;
	/// The ruins' places among `plot_sprites`.
	pub const SMALL_RUINS: u32 = 6;
	pub const LARGE_RUINS: u32 = 7;

	// The background's terrain (Terrain): grassland, desert, tundra, plains.
	pub const GRASSLAND: i32 = 0;
	pub const DESERT: i32 = 1;
	pub const TUNDRA: i32 = 2;
	pub const PLAINS: i32 = 3;

	// The water around the city (Water, CityView::compute_city_terrain_and_water): none; a
	// river in its 21 tiles; water tiles next to it, 1 or 2, 3 or 4, or
	// more; a river, and sea within the 21 but none next to it; a river
	// through a flood plain that the city stands in or by. One more where
	// the city trades over water (water_trade).
	pub const INLAND: i32 = 0;
	pub const BY_RIVER: i32 = 1;
	pub const NARROW_COAST: i32 = 2;
	pub const COAST: i32 = 4;
	pub const WIDE_COAST: i32 = 6;
	pub const RIVER_AND_SEA: i32 = 8;
	pub const FLOOD_PLAIN: i32 = 9;
	pub const WATER_TRADE: i32 = 1;

	// What a lot of the layouts' table holds that is no building's index
	// (Lot).
	/// The main road's lots, of its own pictures (`road_sprites` 15 to
	/// 17). The city's roads lead to its ends and to its other lots
	/// (`CityView::nearest_road`); no road joins those from above or
	/// below, nor the third kind, and none an end from below
	/// (`CityView::draw_roads`).
	pub const ROAD_PIECE: i32 = -3;
	pub const ROAD_END: i32 = -4;
	pub const ROAD_MAIN: i32 = -5;
	/// Houses, drawn on lots of the fill.
	pub const HOUSES: i32 = -6;
	/// A park, or the Wall Street's place.
	pub const PARK: i32 = -7;
	/// Nothing.
	pub const EMPTY: i32 = -8;
	/// A tall block's upper part.
	pub const TOWER_HIGH: i32 = -9;
	/// Its lower part.
	pub const TOWER_LOW: i32 = -10;
	/// What `CityView::draw_building` draws besides these and buildings: a
	/// house, and a building's empty plot.
	pub const HOUSE: i32 = -1;
	pub const EMPTY_PLOT: i32 = -11;
}

impl WindowClass for CityView {
	const CLASS: ClassId = ClassId::CityView;
	fn zeroed(windows: &mut Windows, es: &mut EngineState) -> Self {
		let close_button = windows.make::<FlatButton>(es);
		let mut sprite = || Held(es.sprites.insert(Sprite::default()));
		let background = sprite();
		let spare_sprite = sprite();
		let terrain_sprites = std::array::from_fn(|_| std::array::from_fn(|_| sprite()));
		let hit_map = Held(es.surfaces.insert(Buffer::default()));
		Self {
			form: GraphicWindow::zeroed(windows, es),
			close_button,
			low_towers_drawn: 0,
			high_towers_drawn: 0,
			near_river: 0,
			hit_map,
			hovered: 0,
			last_hovered: 0,
			close_box: [0; 4],
			backgrounds_loaded: [0; 12],
			river_mouth: 0,
			cursor_set: 0,
			background,
			art_taken: [0; 0x9e],
			art_of: [0; 0x9e],
			building_sprites: [None; 0x9e],
			building_shadows: [None; 0x9e],
			house_sprites: [None; 12],
			house_shadows: [None; 12],
			road_sprites: [None; 18],
			pieces: [None; 14],
			overlaid_sprite_flags: 0,
			spare_sprite,
			terrain_sprites,
			low_tower_sprites: [None; 6],
			high_tower_sprites: [None; 4],
			low_tower_shadows: [None; 6],
			high_tower_shadows: [None; 4],
			plot_sprites: [None; 8],
			plot_shadows: [None; 8],
			lot_override: [0; 13 * 17],
			landmark_twice: [0; 0xff],
			city: None,
			era: 0,
			culture: 0,
			layout: 0,
			roads: [0; 14 * 18],
			word_after_roads: 0,
			terrain: 0,
			water: 0,
		}
	}
	fn embedded(&self, out: &mut Vec<WindowId>) {
		self.form.embedded(out);
		out.push(self.close_button.id);
	}
	fn dropped(&self, es: &mut EngineState) {
		self.form.dropped(es);
		es.surfaces.remove(self.hit_map.0);
		es.sprites.remove(self.background.0);
		es.sprites.remove(self.spare_sprite.0);
		for row in &self.terrain_sprites {
			for sprite in row {
				es.sprites.remove(sprite.0);
			}
		}
	}
}
