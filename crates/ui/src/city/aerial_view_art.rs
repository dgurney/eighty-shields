//! The City View's art (`crate::aerial_view`): the pictures of the
//! terrain, the roads and the buildings, each cut from a sheet of the
//! art's folder (art\city view\) into the view's sprites.

use civ3_engine::flc::{Sprite, SpriteRef};
use civ3_engine::pcx::Buffer;
use civ3_engine::regions::WindowId;
use civ3_game::scenario::Scenario;
use civ3_game::state::{GameState, player};

use crate::aerial_view::CityView;
use crate::aerial_view_parts::{owner_era, view_lot};
use crate::main_screen::Console;
use crate::state::UiCx;

pub mod source_literals {
	pub const STR_CITY_VIEW_IMP_AGES1: &[u8] = b"art\\city view\\Buildings\\IMP-Ages1.pcx";
	pub const STR_CITY_VIEW_IMP_AGES1_SH: &[u8] = b"art\\city view\\Buildings\\IMP-Ages1_Sh.pcx";
	pub const STR_CITY_VIEW_IMP_AGES2_UP: &[u8] = b"art\\city view\\Buildings\\IMP-Ages2-UP.pcx";
	pub const STR_CITY_VIEW_IMP_AGES2_UP_SH: &[u8] =
		b"art\\city view\\Buildings\\IMP-Ages2-UP_Sh.pcx";
	pub const STR_CITY_VIEW_IMP_AGES4: &[u8] = b"art\\city view\\Buildings\\IMP-Ages4.pcx";
	pub const STR_CITY_VIEW_IMP_AGES4_SH: &[u8] = b"art\\city view\\Buildings\\IMP-Ages4_Sh.pcx";
	pub const STR_CITY_VIEW_IMP_AQUEDUCT_ANC_SH: &[u8] =
		b"art\\city view\\Buildings\\IMP-Aqueduct-ANC_Sh.pcx";
	pub const STR_CITY_VIEW_IMP_AQUEDUCT_MOD_SH: &[u8] =
		b"art\\city view\\Buildings\\IMP-Aqueduct-MOD_Sh.pcx";
	pub const STR_CITY_VIEW_IMP_CULTURES1: &[u8] = b"art\\city view\\Buildings\\IMP-Cultures1.pcx";
	pub const STR_CITY_VIEW_IMP_CULTURES1_SH: &[u8] =
		b"art\\city view\\Buildings\\IMP-Cultures1_Sh.pcx";
	pub const STR_CITY_VIEW_IMP_OFFSHORE: &[u8] = b"art\\city view\\Buildings\\IMP-Offshore.pcx";
	pub const STR_CITY_VIEW_IMP_OFFSHORE_SH: &[u8] =
		b"art\\city view\\Buildings\\IMP-Offshore_Sh.pcx";
	pub const STR_CITY_VIEW_IMP_PALACE_CAVE: &[u8] =
		b"art\\city view\\Buildings\\Imp-Palace-CAVE.pcx";
	pub const STR_CITY_VIEW_IMP_PALACE_CAVE_SH: &[u8] =
		b"art\\city view\\Buildings\\Imp-Palace-CAVE_Sh.pcx";
	pub const STR_CITY_VIEW_IMP_PLANTHYDRO_SH: &[u8] =
		b"art\\city view\\Buildings\\IMP-PlantHydro_Sh.pcx";
	pub const STR_CITY_VIEW_IMP_PLANTNUKE_SH: &[u8] =
		b"art\\city view\\Buildings\\IMP-PlantNuke_Sh.pcx";
	pub const STR_CITY_VIEW_IMP_PLANTSOLAR_SH: &[u8] =
		b"art\\city view\\Buildings\\IMP-PlantSolar_Sh.pcx";
	pub const STR_CITY_VIEW_ROADS_ANC: &[u8] = b"Art\\City View\\Miscellaneous\\ROADS-ANC.pcx";
	pub const STR_CITY_VIEW_ROADS_IND: &[u8] = b"Art\\City View\\Miscellaneous\\ROADS-IND.pcx";
	pub const STR_CITY_VIEW_ROADS_MOD: &[u8] = b"Art\\City View\\Miscellaneous\\ROADS-MOD.pcx";
	pub const STR_CITY_VIEW_ROADS_REN: &[u8] = b"Art\\City View\\Miscellaneous\\ROADS-REN.pcx";
	pub const STR_CITY_VIEW_RUINS: &[u8] = b"art\\city view\\Miscellaneous\\Ruins.pcx";
	pub const STR_CITY_VIEW_RUINS_SH: &[u8] = b"art\\city view\\Miscellaneous\\Ruins_sh.pcx";
	pub const STR_CITY_VIEW_SWON_AGES2_DOWN: &[u8] =
		b"art\\city view\\Buildings\\SWON-Ages2-DOWN.pcx";
	pub const STR_CITY_VIEW_SWON_AGES2_DOWN_SH: &[u8] =
		b"art\\city view\\Buildings\\SWON-Ages2-DOWN_Sh.pcx";
	pub const STR_CITY_VIEW_SWON_AGES2_UP: &[u8] = b"art\\city view\\Buildings\\SWON-Ages2-UP.pcx";
	pub const STR_CITY_VIEW_SWON_AGES2_UP_SH: &[u8] =
		b"art\\city view\\Buildings\\SWON-Ages2-UP_Sh.pcx";
	pub const STR_CITY_VIEW_SWON_CULTURES4: &[u8] =
		b"art\\city view\\Buildings\\SWON-Cultures4.pcx";
	pub const STR_CITY_VIEW_SWON_CULTURES4_SH: &[u8] =
		b"art\\city view\\Buildings\\SWON-Cultures4_Sh.pcx";
	pub const STR_CITY_VIEW_SWON_MONUMENTS1: &[u8] =
		b"art\\city view\\Buildings\\SWON-Monuments1.pcx";
	pub const STR_CITY_VIEW_SWON_MONUMENTS1_SH: &[u8] =
		b"art\\city view\\Buildings\\SWON-Monuments1_Sh.pcx";
	pub const STR_CITY_VIEW_SWON_PENTAGON_SH: &[u8] =
		b"art\\city view\\Buildings\\SWON-Pentagon_Sh.pcx";
	pub const STR_CITY_VIEW_SWON_SDI: &[u8] = b"art\\city view\\Buildings\\SWON-SDI.pcx";
	pub const STR_CITY_VIEW_SWON_SDI_SH: &[u8] = b"art\\city view\\Buildings\\SWON-SDI_Sh.pcx";
	pub const STR_CITY_VIEW_WALL0_FORT_SH: &[u8] = b"art\\city view\\City Walls\\Wall0-Fort_Sh.pcx";
	pub const STR_CITY_VIEW_WALL0_NOFORT_SH: &[u8] =
		b"art\\city view\\City Walls\\Wall0-NOFort_Sh.pcx";
	pub const STR_CITY_VIEW_WALL0_NOHARB_SH: &[u8] =
		b"art\\city view\\City Walls\\Wall0-NOHarb_Sh.pcx";
	pub const STR_CITY_VIEW_WALL0SML_SH: &[u8] = b"art\\city view\\City Walls\\Wall0SML_Sh.pcx";
	pub const STR_CITY_VIEW_WALL0SMLOLD_SH: &[u8] =
		b"art\\city view\\City Walls\\Wall0SMLold_Sh.pcx";
	pub const STR_CITY_VIEW_WON_AGES3: &[u8] = b"art\\city view\\Buildings\\WON-Ages3.pcx";
	pub const STR_CITY_VIEW_WON_AGES3_SH: &[u8] = b"art\\city view\\Buildings\\WON-Ages3_Sh.pcx";
	pub const STR_CITY_VIEW_WON_AGES4: &[u8] = b"art\\city view\\Buildings\\WON-Ages4.pcx";
	pub const STR_CITY_VIEW_WON_AGES4_SH: &[u8] = b"art\\city view\\Buildings\\WON-Ages4_Sh.pcx";
	pub const STR_CITY_VIEW_WON_APOLLO_SH: &[u8] = b"art\\city view\\Buildings\\WON-Apollo_Sh.pcx";
	pub const STR_CITY_VIEW_WON_COLOSSUS_SH: &[u8] =
		b"art\\city view\\Buildings\\WON-Colossus_Sh.pcx";
	pub const STR_CITY_VIEW_WON_CULTURES1: &[u8] = b"art\\city view\\Buildings\\WON-Cultures1.pcx";
	pub const STR_CITY_VIEW_WON_CULTURES1_SH: &[u8] =
		b"art\\city view\\Buildings\\WON-Cultures1_sh.pcx";
	pub const STR_CITY_VIEW_WON_CULTURES2_DOWN: &[u8] =
		b"art\\city view\\Buildings\\WON-Cultures2-DOWN.pcx";
	pub const STR_CITY_VIEW_WON_CULTURES2_DOWN_SH: &[u8] =
		b"art\\city view\\Buildings\\WON-Cultures2-DOWN_Sh.pcx";
	pub const STR_CITY_VIEW_WON_CULTURES2_UP: &[u8] =
		b"art\\city view\\Buildings\\WON-Cultures2-UP.pcx";
	pub const STR_CITY_VIEW_WON_CULTURES2_UP_SH: &[u8] =
		b"art\\city view\\Buildings\\WON-Cultures2-UP_Sh.pcx";
	pub const STR_CITY_VIEW_WON_CULTURES4: &[u8] = b"art\\city view\\Buildings\\WON-Cultures4.pcx";
	pub const STR_CITY_VIEW_WON_CULTURES4_SH: &[u8] =
		b"art\\city view\\Buildings\\WON-Cultures4_Sh.pcx";
	pub const STR_CITY_VIEW_WON_DAM_SH: &[u8] = b"art\\city view\\Buildings\\WON-Dam_Sh.pcx";
	pub const STR_CITY_VIEW_WON_GARDENS_SH: &[u8] =
		b"art\\city view\\Buildings\\WON-Gardens_Sh.pcx";
	pub const STR_CITY_VIEW_WON_LHALEX: &[u8] = b"art\\city view\\Buildings\\WON-LHAlex.pcx";
	pub const STR_CITY_VIEW_WON_LHALEX_SH: &[u8] = b"art\\city view\\Buildings\\WON-LHAlex_Sh.pcx";
	pub const STR_CITY_VIEW_WON_MONUMENTS1: &[u8] =
		b"art\\city view\\Buildings\\WON-Monuments1.pcx";
	pub const STR_CITY_VIEW_WON_MONUMENTS1_SH: &[u8] =
		b"art\\city view\\Buildings\\WON-Monuments1_Sh.pcx";
	pub const STR_CITY_VIEW_WON_ORACLE_SH: &[u8] = b"art\\city view\\Buildings\\WON-Oracle_Sh.pcx";
	pub const STR_CITY_VIEW_WON_PYRAMID_SH: &[u8] =
		b"art\\city view\\Buildings\\WON-Pyramid_Sh.pcx";
	pub const STR_CITY_VIEW_WON_SOLARSYS_SH: &[u8] =
		b"art\\city view\\Buildings\\WON-SolarSys_Sh.pcx";
	pub const STR_CITY_VIEW_WON_TRADINGCO_SH: &[u8] =
		b"art\\city view\\Buildings\\WON-TradingCo_Sh.pcx";
	pub const STR_CITY_VIEW_X_CIVILDEFENCE: &[u8] =
		b"art\\city view\\Buildings\\x_civildefence.pcx";
	pub const STR_CITY_VIEW_X_CIVILDEFENCE_SHADOW: &[u8] =
		b"art\\city view\\Buildings\\x_civildefence_shadow.pcx";
	pub const STR_CITY_VIEW_X_COMMDOCK: &[u8] = b"art\\city view\\Buildings\\x_commdock.pcx";
	pub const STR_CITY_VIEW_X_COMMDOCK_SHADOW: &[u8] =
		b"art\\city view\\Buildings\\x_commdock_shadow.pcx";
	pub const STR_CITY_VIEW_X_INTERNET: &[u8] = b"art\\city view\\Buildings\\x_internet.pcx";
	pub const STR_CITY_VIEW_X_INTERNET_SHADOW: &[u8] =
		b"art\\city view\\Buildings\\x_internet_shadow.pcx";
	pub const STR_CITY_VIEW_X_STOCKEXCHANGE: &[u8] =
		b"art\\city view\\Buildings\\x_stockexchange.pcx";
	pub const STR_CITY_VIEW_X_STOCKEXCHANGE_SHADOW: &[u8] =
		b"art\\city view\\Buildings\\x_stockexchange_shadow.pcx";
}

use source_literals::*;

/// aerial_view_background_paths (0x00680e10): the backgrounds by terrain,
/// from plains' back to grassland's, each of the three sizes, every path
/// 0x24 bytes with its NUL; nothing writes it.
const AERIAL_VIEW_BACKGROUND_PATHS: [&[u8]; 12] = [
	b"art\\city view\\Backgrounds\\P-SML.pcx",
	b"art\\city view\\Backgrounds\\P-MED.pcx",
	b"art\\city view\\Backgrounds\\P-LRG.pcx",
	b"art\\city view\\Backgrounds\\T-SML.pcx",
	b"art\\city view\\Backgrounds\\T-MED.pcx",
	b"art\\city view\\Backgrounds\\T-LRG.pcx",
	b"art\\city view\\Backgrounds\\D-SML.pcx",
	b"art\\city view\\Backgrounds\\D-MED.pcx",
	b"art\\city view\\Backgrounds\\D-LRG.pcx",
	b"art\\city view\\Backgrounds\\G-SML.pcx",
	b"art\\city view\\Backgrounds\\G-MED.pcx",
	b"art\\city view\\Backgrounds\\G-LRG.pcx",
];

/// The PCX reader's flags of the view's reads: the surface's own palette.
const OWN_PALETTE: u32 = Buffer::OWN_PALETTE_MODE;

/// The work of one loader: the surface of its frame, constructed as the
/// loader starts and destroyed as it ends (`end`), on the view `id`.
struct Loader {
	id: WindowId,
	surface: Buffer,
}

impl Loader {
	fn new(cx: &mut UiCx<'_>, id: WindowId) -> Self {
		Self {
			id,
			surface: Buffer::new(cx),
		}
	}

	/// The surface released, at its loader's end, before its destructor.
	fn finish(&mut self, cx: &mut UiCx<'_>) {
		self.surface.close(cx.es);
	}

	/// The surface's destructor, where the loader's frame ends.
	fn end(mut self, cx: &mut UiCx<'_>) {
		self.surface.destruct(cx);
	}

	/// A picture read where the scenario resolves `name` (`fatal`: a
	/// missing file ends the game): whether it was read. The later sheets'
	/// reads go through the original's forwarders of the resolve
	/// (0x004160b0, not fatal) and the read (0x00412c00), which add nothing.
	fn read(&mut self, cx: &mut UiCx<'_>, name: &[u8], fatal: bool) -> bool {
		let file = Scenario::resolve(&mut cx.rules(), name, fatal).to_vec();
		self.surface
			.load_pcx(cx, &file, None, 0, 0x100, OWN_PALETTE)
			== 0
	}

	fn copy(
		&mut self,
		cx: &mut UiCx<'_>,
		sprite: Option<SpriteRef>,
		x: i32,
		y: i32,
		w: i32,
		h: i32,
	) {
		let sprite = sprite.expect("a sprite of the City View's art");
		let mut s = std::mem::take(&mut cx.es.sprites[sprite]);
		s.extract_private_palette(cx.es, Some(&mut self.surface), x, y, w, h, 1, 1);
		cx.es.sprites[sprite] = s;
	}

	fn cut(
		&mut self,
		cx: &mut UiCx<'_>,
		sprite: Option<SpriteRef>,
		x: i32,
		y: i32,
		w: i32,
		h: i32,
	) {
		let sprite = sprite.expect("a sprite of the City View's art");
		let mut s = std::mem::take(&mut cx.es.sprites[sprite]);
		s.extract(cx.es, Some(&self.surface), x, y, w, h, 1, 1);
		cx.es.sprites[sprite] = s;
	}

	/// The whole picture (its jgl surface's height asked first, then its
	/// width; none without one).
	fn copy_whole(&mut self, cx: &mut UiCx<'_>, sprite: Option<SpriteRef>) {
		let (w, h) = match self.surface.jgl_buffer {
			Some(jgl) => {
				let s = &cx.es.jgl_state.surfaces[jgl];
				(s.width() as i32, s.height() as i32)
			}
			None => (0, 0),
		};
		self.copy(cx, sprite, 0, 0, w, h);
	}
}

/// A path of the folder and the name.
fn build(folder: &[u8], name: &[u8]) -> Vec<u8> {
	[folder, name].concat()
}

fn view<'a>(cx: &'a UiCx<'_>, id: WindowId) -> &'a CityView {
	cx.ui.windows.part::<CityView>(id)
}

fn view_mut<'a>(cx: &'a mut UiCx<'_>, id: WindowId) -> &'a mut CityView {
	cx.ui.windows.part_mut::<CityView>(id)
}

/// A sprite made in a block of the heap: an entry of the engine's sprites.
pub fn new_sprite(cx: &mut UiCx<'_>) -> Option<SpriteRef> {
	Some(cx.es.sprites.insert(Sprite::new()))
}

/// The sprite of a slot of the view, made where it is none.
macro_rules! ensure {
	($cx:expr, $id:expr, $($slot:tt)+) => {{
		if view($cx, $id).$($slot)+.is_none() {
			let sprite = new_sprite($cx);
			view_mut($cx, $id).$($slot)+ = sprite;
		}
	}};
}

/// A cell of a sheet: the art it is of, and its place and size.
#[derive(Clone, Copy)]
struct Cell {
	art: i32,
	x: i32,
	y: i32,
	w: i32,
	h: i32,
}

const fn cell(art: i32, x: i32, y: i32, w: i32, h: i32) -> Cell {
	Cell { art, x, y, w, h }
}

/// How a sheet's cells are cut: the first one claimed copied and the
/// others cut from it (the sheet's own sprite), or each copied.
#[derive(Clone, Copy, PartialEq, Eq)]
enum Cut {
	FirstCopied,
	EachCopied,
}

/// Of the buildings' pictures or their shadows.
#[derive(Clone, Copy, PartialEq, Eq)]
enum Into {
	Pictures,
	Shadows,
}

fn building_slot(view: &CityView, into: Into, building_id: i32) -> Option<SpriteRef> {
	match into {
		Into::Pictures => view.building_sprites[building_id as usize],
		Into::Shadows => view.building_shadows[building_id as usize],
	}
}

/// Building `building_id` claims `art` (`CityView::claim_art`, as the original
/// inlines it here).
fn claim(cx: &mut UiCx<'_>, id: WindowId, building_id: i32, art: i32) -> bool {
	let gs: &GameState = cx.gs;
	cx.ui
		.windows
		.part_mut::<CityView>(id)
		.claim_art(gs, building_id, art)
}

/// Each cell's art claimed by its building, and its picture cut into the
/// building's.
fn cut_cells(cx: &mut UiCx<'_>, loader: &mut Loader, cells: &[Cell], into: Into, how: Cut) {
	let mut first = true;
	for c in cells {
		let view_data = view(cx, loader.id).building_of(cx.gs, c.art);
		if !claim(cx, loader.id, view_data, c.art) {
			continue;
		}
		let sprite = building_slot(view(cx, loader.id), into, view_data);
		if first || how == Cut::EachCopied {
			loader.copy(cx, sprite, c.x, c.y, c.w, c.h);
		} else {
			loader.cut(cx, sprite, c.x, c.y, c.w, c.h);
		}
		first = false;
	}
}

/// Whether the city has any of the arts.
fn any_art(cx: &UiCx<'_>, id: WindowId, cells: &[Cell]) -> bool {
	cells.iter().any(|c| view(cx, id).has_art(cx.gs, c.art))
}

/// A sheet and its shadow's, where the city has one of its arts.
fn sheet(
	cx: &mut UiCx<'_>,
	loader: &mut Loader,
	name: &[u8],
	shadow: &[u8],
	cells: &[Cell],
	how: Cut,
) {
	if !any_art(cx, loader.id, cells) {
		return;
	}
	if loader.read(cx, name, false) {
		cut_cells(cx, loader, cells, Into::Pictures, how);
	}
	if loader.read(cx, shadow, false) {
		cut_cells(cx, loader, cells, Into::Shadows, Cut::FirstCopied);
	}
}

/// A building of a sheet of its own, claimed: its picture and its shadow,
/// of the size given, into the building's slots (or, for the stock
/// exchange's, its art's: the original's constant). A building past the
/// view's art slots takes none, where the original reads and writes past
/// them.
#[allow(clippy::too_many_arguments)]
fn single(
	cx: &mut UiCx<'_>,
	loader: &mut Loader,
	art: i32,
	name: &[u8],
	shadow: &[u8],
	w: i32,
	h: i32,
	slot: i32,
) {
	let view_data = view(cx, loader.id).building_of(cx.gs, art);
	let v = view(cx, loader.id);
	let Some(&taken) = v.art_taken.get(view_data as u32 as usize) else {
		return;
	};
	if taken != 0 && view_data != art && v.art_of[view_data as usize] != art {
		return;
	}
	if !v.city_has(cx.gs, view_data) {
		return;
	}
	let v = view_mut(cx, loader.id);
	v.art_of[view_data as usize] = art;
	v.art_taken[view_data as usize] = 1;
	let at = if slot < 0 { view_data } else { slot } as usize;
	if loader.read(cx, name, false) {
		let sprite = view(cx, loader.id).building_sprites[at];
		loader.copy(cx, sprite, 0, 0, w, h);
	}
	if loader.read(cx, shadow, false) {
		let sprite = view(cx, loader.id).building_shadows[at];
		loader.copy(cx, sprite, 0, 0, w, h);
	}
}

/// The cultures' folder suffixes (`GameRace::culture_group`: American,
/// European, Roman, Middle Eastern, Far Eastern).
const CULTURE_NAMES: [&[u8]; 5] = [b"AMR", b"EUR", b"ROM", b"MEA", b"FEA"];

/// The towers' storeys of the industrial and modern eras, by the plan's
/// size (counted again for each, as the original does).
fn low_towers(view: &CityView) -> i32 {
	let (era, layout) = (view.era, view.layout);
	if era == 2 {
		return match layout {
			0 => 1,
			1 => 2,
			_ => 4,
		};
	}
	if era == 3 {
		return match layout {
			0 => 2,
			1 => 3,
			_ => 6,
		};
	}
	0
}

fn high_towers(view: &CityView) -> i32 {
	if view.era < 3 {
		return 0;
	}
	match view.layout {
		0 => 1,
		1 => 2,
		_ => 4,
	}
}

impl CityView {
	/// The terrain's river, coast and harbour by its water (0x00407c30):
	/// none inland; each of the terrain's folder's pictures that its water
	/// takes read (where the scenario resolves it, or the game ends) and
	/// copied whole into the terrain's sprite.
	pub fn load_water_art(cx: &mut UiCx<'_>, id: WindowId) {
		let mut loader = Loader::new(cx, id);
		let water = view(cx, id).water;
		if water <= CityView::INLAND {
			loader.end(cx);
			return;
		}
		// The terrain's folder of its pictures by water (the terrain is one
		// of the four: the site's reading set it).
		let terrain = view(cx, id).terrain;
		const LETTERS: &[u8] = b"GDTP";
		let mut folder = b"art\\city view\\Backgrounds\\".to_vec();
		folder.push(LETTERS[terrain as usize]);
		folder.extend_from_slice(b"-H2O-");
		const RIVER_FRONT: usize = 0;
		const RIVER_BACK: usize = 1;
		const NO_RIVER: usize = 2;
		const COAST_RIGHT: usize = 3;
		const COAST_BACK: usize = 4;
		const ISLAND_LEFT: usize = 5;
		const HARBOR: usize = 6;
		let load = |cx: &mut UiCx<'_>, loader: &mut Loader, name: &[u8], k: usize| {
			let file = build(&folder, name);
			let resolved = Scenario::resolve(&mut cx.rules(), &file, true).to_vec();
			loader
				.surface
				.load_pcx(cx, &resolved, None, 0, 0x100, OWN_PALETTE);
			let part = view(cx, id).terrain_sprites[terrain as usize][k].0;
			loader.copy_whole(cx, Some(part));
		};
		let flood_plain = water == CityView::FLOOD_PLAIN
			|| water == CityView::FLOOD_PLAIN + CityView::WATER_TRADE;
		load(
			cx,
			&mut loader,
			if flood_plain {
				b"RiverFore-FP.pcx"
			} else {
				b"RiverFore.pcx"
			},
			RIVER_FRONT,
		);
		if water == CityView::BY_RIVER || water == CityView::RIVER_AND_SEA {
			load(cx, &mut loader, b"RiverBack.pcx", RIVER_BACK);
			if water == CityView::RIVER_AND_SEA {
				load(cx, &mut loader, b"IslandLeft.pcx", ISLAND_LEFT);
			}
		} else {
			load(cx, &mut loader, b"NOTtheRiver.pcx", NO_RIVER);
			load(cx, &mut loader, b"CoastRight.pcx", COAST_RIGHT);
			if water > 3 {
				load(cx, &mut loader, b"CoastBack.pcx", COAST_BACK);
			}
			if water > 5 {
				load(cx, &mut loader, b"IslandLeft.pcx", ISLAND_LEFT);
			}
			if water == 3 || water == 5 || water == 7 || water == 10 {
				load(cx, &mut loader, b"Harbor.pcx", HARBOR);
			}
		}
		loader.finish(cx);
		loader.end(cx);
	}

	/// The background of the terrain and the plan's size read into its
	/// sprite (0x00408600; none for a terrain other than the four), and the
	/// roads' grid made anew from the plan unless `keep_roads`.
	pub fn set_background_art(cx: &mut UiCx<'_>, id: WindowId, keep_roads: bool) {
		// Two surfaces of its frame; the second is only made and released.
		let mut loader = Loader::new(cx, id);
		let mut unused = Buffer::new(cx);
		let layout = view(cx, id).layout;
		// The pictures by terrain, from plains' back to grassland's, each of
		// the three sizes, and their loaded flags by terrain and size.
		let terrain = view(cx, id).terrain;
		if (0..4).contains(&terrain) {
			let size = match layout {
				0 => 0,
				1 => 1,
				_ => 2,
			};
			let path = AERIAL_VIEW_BACKGROUND_PATHS[(3 * (3 - terrain) + size) as usize];
			loader.read(cx, path, true);
			view_mut(cx, id).backgrounds_loaded[(3 * terrain + size) as usize] = 1;
		}
		let background = view(cx, id).background.0;
		loader.copy_whole(cx, Some(background));
		if !keep_roads {
			// No road but around the houses', parks' and towers' lots, then
			// the main road's corners: both where it may turn (an even row,
			// or an odd corner), else the left one open and the right one
			// closed.
			view_mut(cx, id).roads = [-1; 14 * 18];
			let corner = |row: i32, column: i32| (row * 18 + column) as usize;
			for row in 0..CityView::ROWS {
				for column in 0..CityView::COLUMNS {
					let what = view_lot(cx.ui, view(cx, id), row, column);
					if what != CityView::HOUSES
						&& what != CityView::PARK
						&& what != CityView::TOWER_LOW
						&& what != CityView::TOWER_HIGH
					{
						continue;
					}
					let (even_row, odd_row) = (row & 1 == 0, (row - 1) & 1 == 0);
					let (even_column, odd_column) = (column & 1 == 0, (column - 1) & 1 == 0);
					let roads = &mut view_mut(cx, id).roads;
					if even_row || even_column {
						roads[corner(row, column)] = 0;
					}
					if odd_row || even_column {
						roads[corner(row + 1, column)] = 0;
					}
					if even_row || odd_column {
						roads[corner(row, column + 1)] = 0;
					}
					if odd_row || odd_column {
						roads[corner(row + 1, column + 1)] = 0;
					}
				}
			}
			for row in 0..CityView::ROWS {
				for column in 0..CityView::COLUMNS {
					let what = view_lot(cx.ui, view(cx, id), row, column);
					if what != CityView::ROAD_MAIN && what != CityView::ROAD_END {
						continue;
					}
					let turns = row & 1 == 0 || (column - 1) & 1 == 0;
					let roads = &mut view_mut(cx, id).roads;
					roads[corner(row, column)] = i32::from(turns);
					roads[corner(row, column + 1)] = if turns { 1 } else { -1 };
				}
			}
		}
		loader.surface.close(cx.es);
		unused.close(cx.es);
		unused.destruct(cx);
		loader.end(cx);
	}

	/// The roads of the city's era (0x00408a70; the ancient era's without a
	/// city), in the terrain's row of the sheet: its 18 cells cut into the
	/// roads' sprites, each made where it is none.
	pub fn load_roads(cx: &mut UiCx<'_>, id: WindowId) {
		let mut loader = Loader::new(cx, id);
		for k in 0..18 {
			ensure!(cx, id, road_sprites[k]);
		}
		// The sheet of the city's era (the ancient era's without a city), and
		// its row of the terrain.
		let y = if view(cx, id).city.is_none() {
			loader.read(cx, STR_CITY_VIEW_ROADS_ANC, true);
			1
		} else {
			let sheets = [
				STR_CITY_VIEW_ROADS_ANC,
				STR_CITY_VIEW_ROADS_REN,
				STR_CITY_VIEW_ROADS_IND,
				STR_CITY_VIEW_ROADS_MOD,
			];
			let era = owner_era(cx.gs, view(cx, id));
			if (0..4).contains(&era) {
				loader.read(cx, sheets[era as usize], true);
			}
			const ROWS: [i32; 4] = [1, 0xdb, 0x1b5, 0x28f];
			let terrain = view(cx, id).terrain;
			if (0..4).contains(&terrain) {
				ROWS[terrain as usize]
			} else {
				1
			}
		};
		// The cells in the sheet's order: the roads by their ways less one,
		// then the main road's lots (15 to 17).
		const ORDER: [usize; 18] = [14, 9, 4, 7, 3, 1, 0, 8, 11, 5, 2, 12, 13, 6, 10, 15, 16, 17];
		for (k, slot) in ORDER.into_iter().enumerate() {
			let x = 1 + 0x4c * (k % 9) as i32;
			let at_y = if k < 9 { y } else { y + 0x6d };
			let sprite = view(cx, id).road_sprites[slot];
			if k == 0 {
				loader.copy(cx, sprite, x, at_y, 0x4b, 0x6c);
			} else {
				loader.cut(cx, sprite, x, at_y, 0x4b, 0x6c);
			}
		}
		loader.finish(cx);
		loader.end(cx);
	}

	/// The buildings' art (0x00408ee0): the towers', plots', buildings',
	/// houses' and pieces' sprites made (every building's anew), the
	/// culture's houses, the Conquests' buildings, the ages', monuments'
	/// and wonders' sheets, the plots and ruins; then the harbour's and
	/// towers', the walls', the wonders' and the culture's.
	pub fn load_buildings(cx: &mut UiCx<'_>, id: WindowId) {
		for k in 0..low_towers(view(cx, id)) as usize {
			ensure!(cx, id, low_tower_sprites[k]);
			ensure!(cx, id, low_tower_shadows[k]);
		}
		for k in 0..high_towers(view(cx, id)) as usize {
			ensure!(cx, id, high_tower_sprites[k]);
			ensure!(cx, id, high_tower_shadows[k]);
		}
		for k in 0..8 {
			ensure!(cx, id, plot_sprites[k]);
			ensure!(cx, id, plot_shadows[k]);
		}
		// Every building's picture made anew (the old ones are kept nowhere),
		// and no art taken.
		for k in 0..CityView::ART_SLOTS as usize {
			let sprite = new_sprite(cx);
			let shadow = new_sprite(cx);
			let v = view_mut(cx, id);
			v.building_sprites[k] = sprite;
			v.building_shadows[k] = shadow;
			v.art_taken[k] = 0;
			v.art_of[k] = CityView::NO_ART;
		}
		for k in 0..12 {
			ensure!(cx, id, house_sprites[k]);
			ensure!(cx, id, house_shadows[k]);
		}
		for k in 0..14 {
			ensure!(cx, id, pieces[k]);
		}

		let mut loader = Loader::new(cx, id);
		// The houses of the culture, in the era's row.
		{
			let y = view(cx, id).era * 0x6d + 1;
			let culture = view(cx, id).culture;
			let folder: &[u8] = b"art\\city view\\Miscellaneous\\FILLER-";
			let houses = |cx: &mut UiCx<'_>, loader: &mut Loader, suffix: &[u8], shadows: bool| {
				let name = if (0..5).contains(&culture) {
					[CULTURE_NAMES[culture as usize], suffix].concat()
				} else {
					Vec::new()
				};
				if !loader.read(cx, &build(folder, &name), false) {
					return;
				}
				for k in 0..12 {
					let view_data = view(cx, id);
					let sprite = if shadows {
						view_data.house_shadows[k]
					} else {
						view_data.house_sprites[k]
					};
					loader.copy(cx, sprite, 1 + 0x4c * k as i32, y, 0x4b, 0x6c);
				}
			};
			houses(cx, &mut loader, b".pcx", false);
			houses(cx, &mut loader, b"_sh.pcx", true);
		}
		// The Conquests' buildings, each of a sheet of its own.
		single(
			cx,
			&mut loader,
			0x4a,
			STR_CITY_VIEW_X_INTERNET,
			STR_CITY_VIEW_X_INTERNET_SHADOW,
			0x4b,
			0x6c,
			-1,
		);
		single(
			cx,
			&mut loader,
			0x4d,
			STR_CITY_VIEW_X_COMMDOCK,
			STR_CITY_VIEW_X_COMMDOCK_SHADOW,
			0x99,
			0x7c,
			-1,
		);
		single(
			cx,
			&mut loader,
			0x4c,
			STR_CITY_VIEW_X_STOCKEXCHANGE,
			STR_CITY_VIEW_X_STOCKEXCHANGE_SHADOW,
			0x4b,
			0x6c,
			0x4c,
		);
		single(
			cx,
			&mut loader,
			0x4b,
			STR_CITY_VIEW_X_CIVILDEFENCE,
			STR_CITY_VIEW_X_CIVILDEFENCE_SHADOW,
			0x99,
			0x7c,
			-1,
		);

		// The improvements of the ages, in the era's column.
		{
			let x = view(cx, id).era * 0x4c + 1;
			let cells = [
				cell(0xf, x, 1, 0x4b, 0x6c),
				cell(0xd, x, 0x6e, 0x4b, 0x6c),
				cell(2, x, 0xdb, 0x4b, 0x6c),
				cell(6, x, 0x148, 0x4b, 0x6c),
				cell(5, x, 0x1b5, 0x4b, 0x6c),
				cell(9, x, 0x222, 0x4b, 0x6c),
				cell(0x13, x, 0x28f, 0x4b, 0x6c),
				cell(0x1c, x, 0x2fc, 0x4b, 0x6c),
				cell(0x10, x, 0x369, 0x4b, 0x6c),
				cell(0xe, x, 0x3d6, 0x4b, 0x6c),
				cell(0x15, x, 0x443, 0x4b, 0x6c),
				cell(0x14, x, 0x4b0, 0x4b, 0x6c),
				cell(0x16, x, 0x51d, 0x4b, 0x6c),
			];
			sheet(
				cx,
				&mut loader,
				STR_CITY_VIEW_IMP_AGES1,
				STR_CITY_VIEW_IMP_AGES1_SH,
				&cells,
				Cut::FirstCopied,
			);
		}
		// The monuments, small wonders and wonders.
		{
			const SMALL: [Cell; 3] = [
				cell(0x36, 1, 1, 0x4b, 0x6c),
				cell(0x32, 0x4d, 1, 0x4b, 0x6c),
				cell(0x3f, 0x99, 1, 0x4b, 0x6c),
			];
			sheet(
				cx,
				&mut loader,
				STR_CITY_VIEW_SWON_MONUMENTS1,
				STR_CITY_VIEW_SWON_MONUMENTS1_SH,
				&SMALL,
				Cut::FirstCopied,
			);
			const GREAT: [Cell; 5] = [
				cell(0x25, 1, 1, 0x4b, 0x6c),
				cell(0x34, 0x4d, 1, 0x4b, 0x6c),
				cell(0x30, 0x99, 1, 0x4b, 0x6c),
				cell(0x2e, 0xe5, 1, 0x4b, 0x6c),
				cell(0x33, 0x131, 1, 0x4b, 0x6c),
			];
			// (The original asks of these in another order than it cuts them.)
			let has_any = [0x25, 0x2e, 0x33, 0x34, 0x30]
				.into_iter()
				.any(|art| view(cx, id).has_art(cx.gs, art));
			if has_any {
				if loader.read(cx, STR_CITY_VIEW_WON_MONUMENTS1, false) {
					cut_cells(cx, &mut loader, &GREAT, Into::Pictures, Cut::FirstCopied);
				}
				if loader.read(cx, STR_CITY_VIEW_WON_MONUMENTS1_SH, false) {
					cut_cells(cx, &mut loader, &GREAT, Into::Shadows, Cut::FirstCopied);
				}
			}
		}
		// The second age's: two columns, wider, in the era's.
		{
			let x = view(cx, id).era * 0x73 + 1;
			let up = [cell(1, x, 1, 0x70, 0x6c), cell(4, x, 0x6e, 0x70, 0x6c)];
			sheet(
				cx,
				&mut loader,
				STR_CITY_VIEW_IMP_AGES2_UP,
				STR_CITY_VIEW_IMP_AGES2_UP_SH,
				&up,
				Cut::FirstCopied,
			);
			let down = [
				cell(0x37, x, 1, 0x70, 0x7c),
				cell(0x3b, x, 0x7e, 0x70, 0x7c),
			];
			sheet(
				cx,
				&mut loader,
				STR_CITY_VIEW_SWON_AGES2_DOWN,
				STR_CITY_VIEW_SWON_AGES2_DOWN_SH,
				&down,
				Cut::FirstCopied,
			);
			let small_up = [
				cell(0x3e, x, 1, 0x70, 0x6c),
				cell(0x39, x, 0x6e, 0x70, 0x6c),
			];
			sheet(
				cx,
				&mut loader,
				STR_CITY_VIEW_SWON_AGES2_UP,
				STR_CITY_VIEW_SWON_AGES2_UP_SH,
				&small_up,
				Cut::EachCopied,
			);
		}
		// The Great Library, of the third age, where it is claimed.
		{
			let b = view(cx, id).building_of(cx.gs, 0x22);
			if claim(cx, id, b, 0x22) {
				if loader.read(cx, STR_CITY_VIEW_WON_AGES3, false) {
					let sprite = view(cx, id).building_sprites[b as usize];
					loader.copy(cx, sprite, 1, 1, 0x96, 0x8c);
				}
				if loader.read(cx, STR_CITY_VIEW_WON_AGES3_SH, false) {
					let sprite = view(cx, id).building_shadows[b as usize];
					loader.copy(cx, sprite, 1, 1, 0x96, 0x8c);
				}
			}
		}
		// The fourth age's, wider again, in the era's column.
		{
			let x = view(cx, id).era * 0x9a + 1;
			let improvements = [cell(0xc, x, 1, 0x96, 0x7c), cell(0xb, x, 0x7e, 0x96, 0x7c)];
			sheet(
				cx,
				&mut loader,
				STR_CITY_VIEW_IMP_AGES4,
				STR_CITY_VIEW_IMP_AGES4_SH,
				&improvements,
				Cut::FirstCopied,
			);
			let wonders = [
				cell(0x2c, x, 1, 0x96, 0x7c),
				cell(0x2a, x, 0x7e, 0x96, 0x7c),
			];
			sheet(
				cx,
				&mut loader,
				STR_CITY_VIEW_WON_AGES4,
				STR_CITY_VIEW_WON_AGES4_SH,
				&wonders,
				Cut::FirstCopied,
			);
		}
		// The empty plots by shape and the ruins.
		{
			const PLOTS: [Cell; 8] = [
				cell(0, 1, 1, 0x4b, 0x6c),
				cell(0, 0x4d, 1, 0x72, 0x6c),
				cell(0, 0xc0, 1, 0x96, 0x6c),
				cell(0, 1, 0x6e, 0x72, 0x7c),
				cell(0, 0x74, 0x6e, 0x96, 0x7c),
				cell(0, 1, 0xeb, 0x96, 0x8c),
				cell(0, 1, 0x178, 0x7c, 0x36),
				cell(0, 0x7d, 0x178, 0x7c, 0x36),
			];
			let cut_plots = |cx: &mut UiCx<'_>, loader: &mut Loader, shadows: bool| {
				for (k, p) in PLOTS.iter().enumerate() {
					let view_data = view(cx, id);
					let sprite = if shadows {
						view_data.plot_shadows[k]
					} else {
						view_data.plot_sprites[k]
					};
					if k == 0 {
						loader.copy(cx, sprite, p.x, p.y, p.w, p.h);
					} else {
						loader.cut(cx, sprite, p.x, p.y, p.w, p.h);
					}
				}
			};
			if loader.read(cx, STR_CITY_VIEW_RUINS, false) {
				cut_plots(cx, &mut loader, false);
			}
			if loader.read(cx, STR_CITY_VIEW_RUINS_SH, false) {
				cut_plots(cx, &mut loader, true);
			}
		}
		CityView::load_buildings_based_on_terrain(cx, id);
		CityView::load_walls(cx, id);
		CityView::load_wonders(cx, id);
		if view(cx, id).culture > -1 {
			CityView::load_buildings_by_culture(cx, id);
		}
		loader.finish(cx);
		loader.end(cx);
	}
}

/// A building of a picture of its own (claimed as `CityView::claim_art`,
/// which the original inlines here): its picture and its shadow, whole,
/// into the building's slots.
fn whole_single(cx: &mut UiCx<'_>, loader: &mut Loader, art: i32, name: &[u8], shadow: &[u8]) {
	let view_data = view(cx, loader.id).building_of(cx.gs, art);
	if !claim(cx, loader.id, view_data, art) {
		return;
	}
	if loader.read(cx, name, false) {
		let sprite = view(cx, loader.id).building_sprites[view_data as usize];
		loader.copy_whole(cx, sprite);
	}
	if loader.read(cx, shadow, false) {
		let sprite = view(cx, loader.id).building_shadows[view_data as usize];
		loader.copy_whole(cx, sprite);
	}
}

/// The walls' pieces, whole, by their place among `CityView::pieces`.
fn whole_piece(cx: &mut UiCx<'_>, loader: &mut Loader, name: &[u8], k: usize) {
	if loader.read(cx, name, false) {
		let sprite = view(cx, loader.id).pieces[k];
		loader.copy_whole(cx, sprite);
	}
}

/// The city's owner's palace's stage (0 to 3): `Palace::stage`, called
/// directly.
fn owner_palace_stage(cx: &mut UiCx<'_>, id: WindowId) -> i32 {
	let city = view(cx, id).city.expect("the City View's city");
	let owner = cx.gs.cities[city].owner as usize;
	cx.gs.palaces[owner].stage()
}

impl CityView {
	/// The walls' art (0x0040e830): the offshore platform's, the
	/// lighthouse's and the SDI's pictures, the walls' and palisade's left
	/// shadows, the walls' shadow without the coastal fortress or with it,
	/// and the shadow by no harbour.
	pub fn load_walls(cx: &mut UiCx<'_>, id: WindowId) {
		let mut loader = Loader::new(cx, id);
		whole_single(
			cx,
			&mut loader,
			0x1a,
			STR_CITY_VIEW_IMP_OFFSHORE,
			STR_CITY_VIEW_IMP_OFFSHORE_SH,
		);
		whole_single(
			cx,
			&mut loader,
			0x21,
			STR_CITY_VIEW_WON_LHALEX,
			STR_CITY_VIEW_WON_LHALEX_SH,
		);
		whole_single(
			cx,
			&mut loader,
			0x3d,
			STR_CITY_VIEW_SWON_SDI,
			STR_CITY_VIEW_SWON_SDI_SH,
		);
		whole_piece(cx, &mut loader, STR_CITY_VIEW_WALL0SMLOLD_SH, 0);
		whole_piece(cx, &mut loader, STR_CITY_VIEW_WALL0SML_SH, 1);
		// The walls' shadow without the coastal fortress, where the city lacks
		// its art, into the walls' shadow (building 7's), made where it is
		// none.
		let walls_shadow = |cx: &mut UiCx<'_>, loader: &mut Loader| {
			ensure!(cx, id, building_shadows[7]);
			let sprite = view(cx, id).building_shadows[7];
			loader.copy_whole(cx, sprite);
		};
		if loader.read(cx, STR_CITY_VIEW_WALL0_NOFORT_SH, false)
			&& !view(cx, id).has_art(cx.gs, 0x17)
		{
			walls_shadow(cx, &mut loader);
		}
		whole_piece(cx, &mut loader, STR_CITY_VIEW_WALL0_NOHARB_SH, 4);
		// With it, where the city has its art (claimed).
		let fortress = view(cx, id).building_of(cx.gs, 0x17);
		if claim(cx, id, fortress, 0x17) && loader.read(cx, STR_CITY_VIEW_WALL0_FORT_SH, false) {
			walls_shadow(cx, &mut loader);
		}
		loader.finish(cx);
		loader.end(cx);
	}

	/// The harbour's and the towers' art (0x0040efb0): the harbour of the
	/// era where it is claimed, and the towers' storeys of the city's
	/// variants in the industrial and modern eras.
	pub fn load_buildings_based_on_terrain(cx: &mut UiCx<'_>, id: WindowId) {
		let mut loader = Loader::new(cx, id);
		// The era's tag of the pictures' names.
		const TAGS: [&[u8]; 4] = [b"ANC", b"REN", b"IND", b"MOD"];
		let era = view(cx, id).era;
		let mut tag: Vec<u8> = (if era == -1 {
			TAGS[0]
		} else {
			TAGS[era as usize]
		})
		.to_vec();
		// The harbour, where it is claimed.
		{
			let view_data = view(cx, id).building_of(cx.gs, 0x19);
			if claim(cx, id, view_data, 0x19) {
				let name = [b"art\\city view\\Buildings\\IMP-Harbor-".as_slice(), &tag].concat();
				if loader.read(cx, &build(&name, b".pcx"), false) {
					let sprite = view(cx, id).building_sprites[view_data as usize];
					loader.copy_whole(cx, sprite);
				}
				if loader.read(cx, &build(&name, b"_Sh.pcx"), false) {
					let sprite = view(cx, id).building_shadows[view_data as usize];
					loader.copy_whole(cx, sprite);
				}
			}
		}
		// The towers, the city's variants of them (`City::low_tower_variants` for the
		// lower storeys, `high_tower_variants` for the upper) in the sheet's
		// columns, as many as the plan has. The
		// upper storeys' pictures count their columns in the tag's own four
		// bytes (0x0040f5b5 to 0x0040f64d), so that their shadows' name after
		// it has the count (1, 2 or 4) for its tag, of no file: the original
		// never loads those shadows.
		#[derive(Clone, Copy)]
		enum Storeys {
			LowPictures,
			LowShadows,
			HighPictures,
			HighShadows,
		}
		let towers = |cx: &mut UiCx<'_>,
		              loader: &mut Loader,
		              tag: &mut Vec<u8>,
		              folder: &[u8],
		              suffix: &[u8],
		              storeys: Storeys,
		              h: i32,
		              counts_in_tag: bool| {
			if !loader.read(
				cx,
				&build(&[folder, tag.as_slice()].concat(), suffix),
				false,
			) {
				return;
			}
			let city = view(cx, id).city.expect("the City View's city");
			let count = match storeys {
				Storeys::LowPictures | Storeys::LowShadows => low_towers(view(cx, id)),
				Storeys::HighPictures | Storeys::HighShadows => high_towers(view(cx, id)),
			} as usize;
			for k in 0..count {
				let v = view(cx, id);
				let city_data = &cx.gs.cities[city];
				let (variant, sprite) = match storeys {
					Storeys::LowPictures => {
						(city_data.low_tower_variants[k], v.low_tower_sprites[k])
					}
					Storeys::LowShadows => {
						(city_data.low_tower_variants[k], v.low_tower_shadows[k])
					}
					Storeys::HighPictures => {
						(city_data.high_tower_variants[k], v.high_tower_sprites[k])
					}
					Storeys::HighShadows => {
						(city_data.high_tower_variants[k], v.high_tower_shadows[k])
					}
				};
				let x = variant * 0x4c + 1;
				if k == 0 {
					loader.copy(cx, sprite, x, 1, 0x4b, h);
				} else {
					loader.cut(cx, sprite, x, 1, 0x4b, h);
				}
			}
			if counts_in_tag {
				let bytes = (count as u32).to_le_bytes();
				let end = bytes.iter().position(|&b| b == 0).unwrap_or(4);
				*tag = bytes[..end].to_vec();
			}
		};
		let high: &[u8] = b"art\\city view\\Miscellaneous\\Filler-HIGH-";
		let sky: &[u8] = b"art\\city view\\Miscellaneous\\Filler-SKY-";
		if view(cx, id).era > 1 {
			towers(
				cx,
				&mut loader,
				&mut tag,
				high,
				b".pcx",
				Storeys::LowPictures,
				0xd8,
				false,
			);
			towers(
				cx,
				&mut loader,
				&mut tag,
				high,
				b"_Sh.pcx",
				Storeys::LowShadows,
				0xd8,
				false,
			);
		}
		if view(cx, id).era > 2 {
			towers(
				cx,
				&mut loader,
				&mut tag,
				sky,
				b".pcx",
				Storeys::HighPictures,
				0x144,
				true,
			);
			towers(
				cx,
				&mut loader,
				&mut tag,
				sky,
				b"_Sh.pcx",
				Storeys::HighShadows,
				0x144,
				false,
			);
		}
		loader.finish(cx);
		loader.end(cx);
	}

	/// The wonders' art by the terrain (0x0040f7e0): each wonder claimed,
	/// its picture of the terrain and its shadow; the airport by the screen
	/// player's era; and the trees by the walls.
	pub fn load_wonders(cx: &mut UiCx<'_>, id: WindowId) {
		let mut loader = Loader::new(cx, id);
		// The terrain's tag of the pictures' names (grassland's for one of
		// none).
		const TAGS: [&[u8]; 4] = [b"G.pcx", b"D.pcx", b"T.pcx", b"P.pcx"];
		let terrain = view(cx, id).terrain;
		let tag = if (0..4).contains(&terrain) {
			TAGS[terrain as usize]
		} else {
			TAGS[0]
		};
		let buildings: &[u8] = b"art\\city view\\Buildings\\";
		// A wonder claimed: its picture of the terrain, then its shadow's
		// (none for the SETI program's); the aqueduct's shadow first.
		let wonder = |cx: &mut UiCx<'_>,
		              loader: &mut Loader,
		              art: i32,
		              name: &[u8],
		              shadow: Option<&[u8]>,
		              shadow_first: bool| {
			let view_data = view(cx, id).building_of(cx.gs, art);
			if !claim(cx, id, view_data, art) {
				return;
			}
			let picture = |cx: &mut UiCx<'_>, loader: &mut Loader| {
				if loader.read(cx, &build(&[buildings, name].concat(), tag), false) {
					let sprite = view(cx, id).building_sprites[view_data as usize];
					loader.copy_whole(cx, sprite);
				}
			};
			let shade = |cx: &mut UiCx<'_>, loader: &mut Loader| {
				if let Some(shadow) = shadow
					&& loader.read(cx, shadow, false)
				{
					let sprite = view(cx, id).building_shadows[view_data as usize];
					loader.copy_whole(cx, sprite);
				}
			};
			if shadow_first {
				shade(cx, loader);
			}
			picture(cx, loader);
			if !shadow_first {
				shade(cx, loader);
			}
		};
		wonder(cx, &mut loader, 0x35, b"WON-SETI-", None, false);
		if view(cx, id).era < 3 {
			wonder(
				cx,
				&mut loader,
				8,
				b"IMP-Aqueduct-ANC-",
				Some(STR_CITY_VIEW_IMP_AQUEDUCT_ANC_SH),
				true,
			);
		} else {
			wonder(
				cx,
				&mut loader,
				8,
				b"IMP-Aqueduct-MOD-",
				Some(STR_CITY_VIEW_IMP_AQUEDUCT_MOD_SH),
				true,
			);
		}
		wonder(
			cx,
			&mut loader,
			0x18,
			b"IMP-PlantSolar-",
			Some(STR_CITY_VIEW_IMP_PLANTSOLAR_SH),
			false,
		);
		wonder(
			cx,
			&mut loader,
			0x11,
			b"IMP-PlantHydro-",
			Some(STR_CITY_VIEW_IMP_PLANTHYDRO_SH),
			false,
		);
		wonder(
			cx,
			&mut loader,
			0x12,
			b"IMP-PlantNuke-",
			Some(STR_CITY_VIEW_IMP_PLANTNUKE_SH),
			false,
		);
		// The airport, by the screen player's era (not the city's owner's).
		{
			let view_data = view(cx, id).building_of(cx.gs, 0x1b);
			if claim(cx, id, view_data, 0x1b) {
				let screen = cx
					.ui
					.windows
					.part::<Console>(cx.ui.console.id)
					.screen_player;
				let industrial = player(cx.gs, screen as u32).era < 3;
				let name = [
					buildings,
					if industrial {
						b"IMP-Airport-IND".as_slice()
					} else {
						b"IMP-Airport-MOD"
					},
				]
				.concat();
				if loader.read(cx, &build(&[name.as_slice(), b"-"].concat(), tag), false) {
					let sprite = view(cx, id).building_sprites[view_data as usize];
					loader.copy_whole(cx, sprite);
				}
				if loader.read(cx, &build(&name, b"_Sh.pcx"), false) {
					let sprite = view(cx, id).building_shadows[view_data as usize];
					loader.copy_whole(cx, sprite);
				}
			}
		}
		let wonders: [(i32, &[u8], &[u8]); 9] = [
			(0x3a, b"SWON-Pentagon-", STR_CITY_VIEW_SWON_PENTAGON_SH),
			(0x3c, b"WON-Apollo-", STR_CITY_VIEW_WON_APOLLO_SH),
			(0x2f, b"WON-Dam-", STR_CITY_VIEW_WON_DAM_SH),
			(0x23, b"WON-Oracle-", STR_CITY_VIEW_WON_ORACLE_SH),
			(0x1e, b"WON-Pyramid-", STR_CITY_VIEW_WON_PYRAMID_SH),
			(0x1f, b"WON-Gardens-", STR_CITY_VIEW_WON_GARDENS_SH),
			(0x20, b"WON-Colossus-", STR_CITY_VIEW_WON_COLOSSUS_SH),
			(0x2d, b"WON-TradingCo-", STR_CITY_VIEW_WON_TRADINGCO_SH),
			(0x28, b"WON-SolarSys-", STR_CITY_VIEW_WON_SOLARSYS_SH),
		];
		for (art, name, shadow) in wonders {
			wonder(cx, &mut loader, art, name, Some(shadow), false);
		}
		wonder(cx, &mut loader, 0x24, b"WON-GreatWall-", None, false);
		// The trees by the walls, of the terrain, made where they are none.
		ensure!(cx, id, pieces[2]);
		ensure!(cx, id, pieces[3]);
		const LETTERS: [&[u8]; 4] = [b"G", b"D", b"T", b"P"];
		let trees = [
			b"art\\city view\\City Walls\\Wall5SML-".as_slice(),
			if (0..4).contains(&terrain) {
				LETTERS[terrain as usize]
			} else {
				LETTERS[0]
			},
		]
		.concat();
		if loader.read(cx, &build(&trees, b"Tree_Sh.pcx"), false) {
			let sprite = view(cx, id).pieces[3];
			loader.copy_whole(cx, sprite);
		}
		if loader.read(cx, &build(&trees, b"Tree.pcx"), false) {
			let sprite = view(cx, id).pieces[2];
			loader.copy_whole(cx, sprite);
		}
		loader.finish(cx);
		loader.end(cx);
	}

	/// The culture's art (0x0040cfd0): its column of the cultures' sheets,
	/// the palace's by its owner's palace's stage, the fourth sheets', and
	/// its walls' pieces 5 to 13.
	pub fn load_buildings_by_culture(cx: &mut UiCx<'_>, id: WindowId) {
		let mut loader = Loader::new(cx, id);
		let culture = view(cx, id).culture;
		// Whether it is one of the five that have names. Its caller passes any
		// culture above -1 (0x0040cf53), and a scenario's RACE record may give
		// another, unchecked: the original then names the palace's and the
		// walls' files from an unset buffer; load none here.
		let named = (culture as u32) < 5;
		// The culture's column of each sheet.
		{
			let x = culture * 0x4c + 1;
			let cells = [cell(3, x, 1, 0x4b, 0x6c), cell(0xa, x, 0x6e, 0x4b, 0x6c)];
			sheet(
				cx,
				&mut loader,
				STR_CITY_VIEW_IMP_CULTURES1,
				STR_CITY_VIEW_IMP_CULTURES1_SH,
				&cells,
				Cut::FirstCopied,
			);
			let view_data = view(cx, id).building_of(cx.gs, 0x27);
			if claim(cx, id, view_data, 0x27) {
				if loader.read(cx, STR_CITY_VIEW_WON_CULTURES1, false) {
					let sprite = view(cx, id).building_sprites[view_data as usize];
					loader.copy(cx, sprite, x, 1, 0x4b, 0x6c);
				}
				if loader.read(cx, STR_CITY_VIEW_WON_CULTURES1_SH, false) {
					let sprite = view(cx, id).building_shadows[view_data as usize];
					loader.copy(cx, sprite, x, 1, 0x4b, 0x6c);
				}
			}
		}
		{
			let x = culture * 0x73 + 1;
			let one = |cx: &mut UiCx<'_>,
			           loader: &mut Loader,
			           art: i32,
			           name: &[u8],
			           shadow: &[u8],
			           h: i32| {
				let view_data = view(cx, id).building_of(cx.gs, art);
				if !claim(cx, id, view_data, art) {
					return;
				}
				if loader.read(cx, name, false) {
					let sprite = view(cx, id).building_sprites[view_data as usize];
					loader.copy(cx, sprite, x, 1, 0x70, h);
				}
				if loader.read(cx, shadow, false) {
					let sprite = view(cx, id).building_shadows[view_data as usize];
					loader.copy(cx, sprite, x, 1, 0x70, h);
				}
			};
			one(
				cx,
				&mut loader,
				0x26,
				STR_CITY_VIEW_WON_CULTURES2_UP,
				STR_CITY_VIEW_WON_CULTURES2_UP_SH,
				0x6c,
			);
			one(
				cx,
				&mut loader,
				0x31,
				STR_CITY_VIEW_WON_CULTURES2_DOWN,
				STR_CITY_VIEW_WON_CULTURES2_DOWN_SH,
				0x7c,
			);
		}
		// The palace and the second palace's art (building 0x4e's), by the
		// stage of the owner's palace: the cave before it has one.
		if view(cx, id).has_art(cx.gs, 0) {
			let palace = |cx: &UiCx<'_>, into: Into| {
				let v = view(cx, id);
				(building_slot(v, into, 0), building_slot(v, into, 0x4e))
			};
			if owner_palace_stage(cx, id) < 1 {
				let v = view(cx, id);
				if v.building_sprites[0].is_some() && v.building_sprites[0x4e].is_some() {
					if loader.read(cx, STR_CITY_VIEW_IMP_PALACE_CAVE, false) {
						let (first, second) = palace(cx, Into::Pictures);
						loader.copy(cx, first, 1, 1, 0x96, 0x6c);
						loader.cut(cx, second, 1, 0x6e, 0x4b, 0x6c);
					}
					if loader.read(cx, STR_CITY_VIEW_IMP_PALACE_CAVE_SH, false) {
						let (first, second) = palace(cx, Into::Shadows);
						loader.copy(cx, first, 1, 1, 0x96, 0x6c);
						loader.cut(cx, second, 1, 0x6e, 0x4b, 0x6c);
					}
				}
			} else {
				let staged = |cx: &mut UiCx<'_>, loader: &mut Loader, suffix: &[u8], into: Into| {
					let name = [CULTURE_NAMES[culture as usize], suffix].concat();
					if !loader.read(
						cx,
						&build(b".\\art\\city view\\Buildings\\Imp-Palace-", &name),
						false,
					) {
						return;
					}
					let (first, second) = palace(cx, into);
					let at = owner_palace_stage(cx, id) * 0x9a - 0x99;
					loader.copy(cx, first, at, 1, 0x96, 0x6c);
					let x = owner_palace_stage(cx, id) * 0x4c - 0x4b;
					if second.is_some() {
						loader.cut(cx, second, x, 0x6e, 0x4b, 0x6c);
					}
				};
				if named {
					staged(cx, &mut loader, b".pcx", Into::Pictures);
					staged(cx, &mut loader, b"_sh.pcx", Into::Shadows);
				}
			}
		}
		{
			let x = culture * 0x9a + 1;
			let view_data = view(cx, id).building_of(cx.gs, 0x38);
			if claim(cx, id, view_data, 0x38) {
				if loader.read(cx, STR_CITY_VIEW_SWON_CULTURES4, false) {
					let sprite = view(cx, id).building_sprites[view_data as usize];
					loader.copy(cx, sprite, x, 1, 0x96, 0x7c);
				}
				if loader.read(cx, STR_CITY_VIEW_SWON_CULTURES4_SH, false) {
					let sprite = view(cx, id).building_shadows[view_data as usize];
					loader.copy(cx, sprite, x, 1, 0x96, 0x7c);
				}
			}
			let cells = [
				cell(0x2b, x, 1, 0x96, 0x7c),
				cell(0x29, x, 0x7e, 0x96, 0x7c),
			];
			sheet(
				cx,
				&mut loader,
				STR_CITY_VIEW_WON_CULTURES4,
				STR_CITY_VIEW_WON_CULTURES4_SH,
				&cells,
				Cut::FirstCopied,
			);
		}
		// The culture's walls: their pieces 5 to 13 (`CityView::pieces`).
		if named {
			let folder = [
				b"art\\city view\\City Walls\\Wall".as_slice(),
				CULTURE_NAMES[culture as usize],
			]
			.concat();
			const PARTS: [&[u8]; 9] = [
				b"0-Harb_Sh.pcx",
				b"1-SML.pcx",
				b"1-SMLold.pcx",
				b"2-Fort.pcx",
				b"2-NOFort.pcx",
				b"3-Harb.pcx",
				b"3-NOHarb.pcx",
				b"4-SML.pcx",
				b"4-SMLold.pcx",
			];
			for (k, part) in PARTS.iter().enumerate() {
				if loader.read(cx, &build(&folder, part), false) {
					let sprite = view(cx, id).pieces[5 + k];
					loader.copy_whole(cx, sprite);
				}
			}
		}
		loader.finish(cx);
		loader.end(cx);
	}
}
