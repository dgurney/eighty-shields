//! The City View's art (`crate::aerial_view`): the pictures of the
//! terrain, the roads and the buildings, each cut from a sheet of the
//! art's folder (art\city view\) into the view's sprites.

use civ3_engine::flc::{Sprite, SpriteRef};
use civ3_engine::pcx::Surface;
use civ3_engine::regions::WindowId;
use civ3_game::scenario::Scenario;
use civ3_game::state::{GameState, player};

use crate::aerial_view::AerialView;
use crate::aerial_view_parts::{has_art, owner_era, view_lot};
use crate::main_screen::MainScreen;
use crate::state::UiCx;

pub mod source_literals {
	civ3_base::string!(pub str_city_view_imp_ages1 = b"art\\city view\\Buildings\\IMP-Ages1.pcx");
	civ3_base::string!(pub str_city_view_imp_ages1_sh = b"art\\city view\\Buildings\\IMP-Ages1_Sh.pcx");
	civ3_base::string!(pub str_city_view_imp_ages2_up = b"art\\city view\\Buildings\\IMP-Ages2-UP.pcx");
	civ3_base::string!(pub str_city_view_imp_ages2_up_sh = b"art\\city view\\Buildings\\IMP-Ages2-UP_Sh.pcx");
	civ3_base::string!(pub str_city_view_imp_ages4 = b"art\\city view\\Buildings\\IMP-Ages4.pcx");
	civ3_base::string!(pub str_city_view_imp_ages4_sh = b"art\\city view\\Buildings\\IMP-Ages4_Sh.pcx");
	civ3_base::string!(pub str_city_view_imp_aqueduct_anc_sh = b"art\\city view\\Buildings\\IMP-Aqueduct-ANC_Sh.pcx");
	civ3_base::string!(pub str_city_view_imp_aqueduct_mod_sh = b"art\\city view\\Buildings\\IMP-Aqueduct-MOD_Sh.pcx");
	civ3_base::string!(pub str_city_view_imp_cultures1 = b"art\\city view\\Buildings\\IMP-Cultures1.pcx");
	civ3_base::string!(pub str_city_view_imp_cultures1_sh = b"art\\city view\\Buildings\\IMP-Cultures1_Sh.pcx");
	civ3_base::string!(pub str_city_view_imp_offshore = b"art\\city view\\Buildings\\IMP-Offshore.pcx");
	civ3_base::string!(pub str_city_view_imp_offshore_sh = b"art\\city view\\Buildings\\IMP-Offshore_Sh.pcx");
	civ3_base::string!(pub str_city_view_imp_palace_cave = b"art\\city view\\Buildings\\Imp-Palace-CAVE.pcx");
	civ3_base::string!(pub str_city_view_imp_palace_cave_sh = b"art\\city view\\Buildings\\Imp-Palace-CAVE_Sh.pcx");
	civ3_base::string!(pub str_city_view_imp_planthydro_sh = b"art\\city view\\Buildings\\IMP-PlantHydro_Sh.pcx");
	civ3_base::string!(pub str_city_view_imp_plantnuke_sh = b"art\\city view\\Buildings\\IMP-PlantNuke_Sh.pcx");
	civ3_base::string!(pub str_city_view_imp_plantsolar_sh = b"art\\city view\\Buildings\\IMP-PlantSolar_Sh.pcx");
	civ3_base::string!(pub str_city_view_roads_anc = b"Art\\City View\\Miscellaneous\\ROADS-ANC.pcx");
	civ3_base::string!(pub str_city_view_roads_ind = b"Art\\City View\\Miscellaneous\\ROADS-IND.pcx");
	civ3_base::string!(pub str_city_view_roads_mod = b"Art\\City View\\Miscellaneous\\ROADS-MOD.pcx");
	civ3_base::string!(pub str_city_view_roads_ren = b"Art\\City View\\Miscellaneous\\ROADS-REN.pcx");
	civ3_base::string!(pub str_city_view_ruins = b"art\\city view\\Miscellaneous\\Ruins.pcx");
	civ3_base::string!(pub str_city_view_ruins_sh = b"art\\city view\\Miscellaneous\\Ruins_sh.pcx");
	civ3_base::string!(pub str_city_view_swon_ages2_down = b"art\\city view\\Buildings\\SWON-Ages2-DOWN.pcx");
	civ3_base::string!(pub str_city_view_swon_ages2_down_sh = b"art\\city view\\Buildings\\SWON-Ages2-DOWN_Sh.pcx");
	civ3_base::string!(pub str_city_view_swon_ages2_up = b"art\\city view\\Buildings\\SWON-Ages2-UP.pcx");
	civ3_base::string!(pub str_city_view_swon_ages2_up_sh = b"art\\city view\\Buildings\\SWON-Ages2-UP_Sh.pcx");
	civ3_base::string!(pub str_city_view_swon_cultures4 = b"art\\city view\\Buildings\\SWON-Cultures4.pcx");
	civ3_base::string!(pub str_city_view_swon_cultures4_sh = b"art\\city view\\Buildings\\SWON-Cultures4_Sh.pcx");
	civ3_base::string!(pub str_city_view_swon_monuments1 = b"art\\city view\\Buildings\\SWON-Monuments1.pcx");
	civ3_base::string!(pub str_city_view_swon_monuments1_sh = b"art\\city view\\Buildings\\SWON-Monuments1_Sh.pcx");
	civ3_base::string!(pub str_city_view_swon_pentagon_sh = b"art\\city view\\Buildings\\SWON-Pentagon_Sh.pcx");
	civ3_base::string!(pub str_city_view_swon_sdi = b"art\\city view\\Buildings\\SWON-SDI.pcx");
	civ3_base::string!(pub str_city_view_swon_sdi_sh = b"art\\city view\\Buildings\\SWON-SDI_Sh.pcx");
	civ3_base::string!(pub str_city_view_wall0_fort_sh = b"art\\city view\\City Walls\\Wall0-Fort_Sh.pcx");
	civ3_base::string!(pub str_city_view_wall0_nofort_sh = b"art\\city view\\City Walls\\Wall0-NOFort_Sh.pcx");
	civ3_base::string!(pub str_city_view_wall0_noharb_sh = b"art\\city view\\City Walls\\Wall0-NOHarb_Sh.pcx");
	civ3_base::string!(pub str_city_view_wall0sml_sh = b"art\\city view\\City Walls\\Wall0SML_Sh.pcx");
	civ3_base::string!(pub str_city_view_wall0smlold_sh = b"art\\city view\\City Walls\\Wall0SMLold_Sh.pcx");
	civ3_base::string!(pub str_city_view_won_ages3 = b"art\\city view\\Buildings\\WON-Ages3.pcx");
	civ3_base::string!(pub str_city_view_won_ages3_sh = b"art\\city view\\Buildings\\WON-Ages3_Sh.pcx");
	civ3_base::string!(pub str_city_view_won_ages4 = b"art\\city view\\Buildings\\WON-Ages4.pcx");
	civ3_base::string!(pub str_city_view_won_ages4_sh = b"art\\city view\\Buildings\\WON-Ages4_Sh.pcx");
	civ3_base::string!(pub str_city_view_won_apollo_sh = b"art\\city view\\Buildings\\WON-Apollo_Sh.pcx");
	civ3_base::string!(pub str_city_view_won_colossus_sh = b"art\\city view\\Buildings\\WON-Colossus_Sh.pcx");
	civ3_base::string!(pub str_city_view_won_cultures1 = b"art\\city view\\Buildings\\WON-Cultures1.pcx");
	civ3_base::string!(pub str_city_view_won_cultures1_sh = b"art\\city view\\Buildings\\WON-Cultures1_sh.pcx");
	civ3_base::string!(pub str_city_view_won_cultures2_down = b"art\\city view\\Buildings\\WON-Cultures2-DOWN.pcx");
	civ3_base::string!(pub str_city_view_won_cultures2_down_sh = b"art\\city view\\Buildings\\WON-Cultures2-DOWN_Sh.pcx");
	civ3_base::string!(pub str_city_view_won_cultures2_up = b"art\\city view\\Buildings\\WON-Cultures2-UP.pcx");
	civ3_base::string!(pub str_city_view_won_cultures2_up_sh = b"art\\city view\\Buildings\\WON-Cultures2-UP_Sh.pcx");
	civ3_base::string!(pub str_city_view_won_cultures4 = b"art\\city view\\Buildings\\WON-Cultures4.pcx");
	civ3_base::string!(pub str_city_view_won_cultures4_sh = b"art\\city view\\Buildings\\WON-Cultures4_Sh.pcx");
	civ3_base::string!(pub str_city_view_won_dam_sh = b"art\\city view\\Buildings\\WON-Dam_Sh.pcx");
	civ3_base::string!(pub str_city_view_won_gardens_sh = b"art\\city view\\Buildings\\WON-Gardens_Sh.pcx");
	civ3_base::string!(pub str_city_view_won_lhalex = b"art\\city view\\Buildings\\WON-LHAlex.pcx");
	civ3_base::string!(pub str_city_view_won_lhalex_sh = b"art\\city view\\Buildings\\WON-LHAlex_Sh.pcx");
	civ3_base::string!(pub str_city_view_won_monuments1 = b"art\\city view\\Buildings\\WON-Monuments1.pcx");
	civ3_base::string!(pub str_city_view_won_monuments1_sh = b"art\\city view\\Buildings\\WON-Monuments1_Sh.pcx");
	civ3_base::string!(pub str_city_view_won_oracle_sh = b"art\\city view\\Buildings\\WON-Oracle_Sh.pcx");
	civ3_base::string!(pub str_city_view_won_pyramid_sh = b"art\\city view\\Buildings\\WON-Pyramid_Sh.pcx");
	civ3_base::string!(pub str_city_view_won_solarsys_sh = b"art\\city view\\Buildings\\WON-SolarSys_Sh.pcx");
	civ3_base::string!(pub str_city_view_won_tradingco_sh = b"art\\city view\\Buildings\\WON-TradingCo_Sh.pcx");
	civ3_base::string!(pub str_city_view_x_civildefence = b"art\\city view\\Buildings\\x_civildefence.pcx");
	civ3_base::string!(pub str_city_view_x_civildefence_shadow = b"art\\city view\\Buildings\\x_civildefence_shadow.pcx");
	civ3_base::string!(pub str_city_view_x_commdock = b"art\\city view\\Buildings\\x_commdock.pcx");
	civ3_base::string!(pub str_city_view_x_commdock_shadow = b"art\\city view\\Buildings\\x_commdock_shadow.pcx");
	civ3_base::string!(pub str_city_view_x_internet = b"art\\city view\\Buildings\\x_internet.pcx");
	civ3_base::string!(pub str_city_view_x_internet_shadow = b"art\\city view\\Buildings\\x_internet_shadow.pcx");
	civ3_base::string!(pub str_city_view_x_stockexchange = b"art\\city view\\Buildings\\x_stockexchange.pcx");
	civ3_base::string!(pub str_city_view_x_stockexchange_shadow = b"art\\city view\\Buildings\\x_stockexchange_shadow.pcx");
}

use source_literals::*;

/// aerial_view_background_paths (0x00680e10): the backgrounds by terrain,
/// from plains' back to grassland's, each of the three sizes, every path
/// 0x24 bytes with its NUL; nothing writes it.
#[allow(non_upper_case_globals)]
const aerial_view_background_paths: [&[u8]; 12] = [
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
const own_palette: u32 = Surface::own_palette_mode;

/// The surface's PCX read (0x00412c00), a forwarder that the later sheets
/// read through: the reader's result.
pub fn aerial_view_pcx_read(
	cx: &mut UiCx<'_>,
	surface: &mut Surface,
	path: &[u8],
	first: i32,
	count: i32,
	flags: i32,
) -> i32 {
	surface.read_pcx(cx, path, None, first as u32, count as u32, flags as u32) as i32
}

/// The scenario's resolve of `name` (0x004160b0), the other forwarder: a
/// copy of the path found.
pub fn aerial_view_resolve(cx: &mut UiCx<'_>, name: &[u8], fatal: u32) -> Vec<u8> {
	Scenario::resolve(&mut cx.rules(), name, fatal as u8 != 0).to_vec()
}

/// The work of one loader: the surface of its frame, constructed as the
/// loader starts and destroyed as it ends (`end`), on the view `id`.
struct Loader {
	id: WindowId,
	surface: Surface,
}

impl Loader {
	fn new(cx: &mut UiCx<'_>, id: WindowId) -> Self {
		Self {
			id,
			surface: Surface::new(cx),
		}
	}

	/// The surface released, at its loader's end, before its destructor.
	fn finish(&mut self, cx: &mut UiCx<'_>) {
		self.surface.release_surface(cx.es);
	}

	/// The surface's destructor, where the loader's frame ends.
	fn end(mut self, cx: &mut UiCx<'_>) {
		self.surface.destruct(cx);
	}

	/// A picture read where the scenario resolves `name` (`fatal`: a
	/// missing file ends the game): whether it was read.
	fn read(&mut self, cx: &mut UiCx<'_>, name: &[u8], fatal: bool) -> bool {
		let file = Scenario::resolve(&mut cx.rules(), name, fatal).to_vec();
		self.surface
			.read_pcx(cx, &file, None, 0, 0x100, own_palette)
			== 0
	}

	/// The same through the view's forwarders, as the later sheets read.
	fn read_forwarded(&mut self, cx: &mut UiCx<'_>, name: &[u8]) -> bool {
		let file = aerial_view_resolve(cx, name, 0);
		aerial_view_pcx_read(cx, &mut self.surface, &file, 0, 0x100, own_palette as i32) == 0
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
		s.copy_surface(cx.es, Some(&mut self.surface), x, y, w, h, 1, 1);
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
		s.from_surface(cx.es, Some(&self.surface), x, y, w, h, 1, 1);
		cx.es.sprites[sprite] = s;
	}

	/// The whole picture (its jgl surface's height asked first, then its
	/// width; none without one).
	fn copy_whole(&mut self, cx: &mut UiCx<'_>, sprite: Option<SpriteRef>) {
		let (mut w, mut h) = (0, 0);
		if let Some(jgl) = self.surface.jgl_surface {
			h = cx.es.jgl_state.surfaces[jgl].get_height() as i32;
			w = cx.es.jgl_state.surfaces[jgl].get_width() as i32;
		}
		self.copy(cx, sprite, 0, 0, w, h);
	}
}

/// A path of the folder and the name.
fn build(folder: &[u8], name: &[u8]) -> Vec<u8> {
	[folder, name].concat()
}

fn view<'a>(cx: &'a UiCx<'_>, id: WindowId) -> &'a AerialView {
	cx.ui.windows.part::<AerialView>(id)
}

fn view_mut<'a>(cx: &'a mut UiCx<'_>, id: WindowId) -> &'a mut AerialView {
	cx.ui.windows.part_mut::<AerialView>(id)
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
	first_copied,
	each_copied,
}

/// Of the buildings' pictures or their shadows.
#[derive(Clone, Copy, PartialEq, Eq)]
enum Into {
	pictures,
	shadows,
}

fn building_slot(view: &AerialView, into: Into, b: i32) -> Option<SpriteRef> {
	match into {
		Into::pictures => view.building_sprites[b as usize],
		Into::shadows => view.building_shadows[b as usize],
	}
}

/// Building `b` claims `art` (`AerialView::claim_art`, as the original
/// inlines it here).
fn claim(cx: &mut UiCx<'_>, id: WindowId, b: i32, art: i32) -> bool {
	let gs: &GameState = cx.gs;
	cx.ui
		.windows
		.part_mut::<AerialView>(id)
		.claim_art(gs, b, art)
}

/// Each cell's art claimed by its building, and its picture cut into the
/// building's.
fn cut_cells(cx: &mut UiCx<'_>, l: &mut Loader, cells: &[Cell], into: Into, how: Cut) {
	let mut first = true;
	for c in cells {
		let b = view(cx, l.id).building_of(cx.gs, c.art);
		if !claim(cx, l.id, b, c.art) {
			continue;
		}
		let sprite = building_slot(view(cx, l.id), into, b);
		if first || how == Cut::each_copied {
			l.copy(cx, sprite, c.x, c.y, c.w, c.h);
		} else {
			l.cut(cx, sprite, c.x, c.y, c.w, c.h);
		}
		first = false;
	}
}

/// Whether the city has any of the arts.
fn any_art(cx: &UiCx<'_>, id: WindowId, cells: &[Cell]) -> bool {
	cells.iter().any(|c| has_art(cx.gs, view(cx, id), c.art))
}

/// A sheet and its shadow's, where the city has one of its arts.
fn sheet(cx: &mut UiCx<'_>, l: &mut Loader, name: &[u8], shadow: &[u8], cells: &[Cell], how: Cut) {
	if !any_art(cx, l.id, cells) {
		return;
	}
	if l.read(cx, name, false) {
		cut_cells(cx, l, cells, Into::pictures, how);
	}
	if l.read(cx, shadow, false) {
		cut_cells(cx, l, cells, Into::shadows, Cut::first_copied);
	}
}

/// The same of the later sheets, read through the forwarders.
fn forwarded_sheet(cx: &mut UiCx<'_>, l: &mut Loader, name: &[u8], shadow: &[u8], cells: &[Cell]) {
	if !any_art(cx, l.id, cells) {
		return;
	}
	if l.read_forwarded(cx, name) {
		cut_cells(cx, l, cells, Into::pictures, Cut::first_copied);
	}
	if l.read_forwarded(cx, shadow) {
		cut_cells(cx, l, cells, Into::shadows, Cut::first_copied);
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
	l: &mut Loader,
	art: i32,
	name: &[u8],
	shadow: &[u8],
	w: i32,
	h: i32,
	slot: i32,
) {
	let b = view(cx, l.id).building_of(cx.gs, art);
	let v = view(cx, l.id);
	let Some(&taken) = v.art_taken.get(b as u32 as usize) else {
		return;
	};
	if taken != 0 && b != art && v.art_of[b as usize] != art {
		return;
	}
	if !v.city_has(cx.gs, b) {
		return;
	}
	let v = view_mut(cx, l.id);
	v.art_of[b as usize] = art;
	v.art_taken[b as usize] = 1;
	let at = if slot < 0 { b } else { slot } as usize;
	if l.read(cx, name, false) {
		let sprite = view(cx, l.id).building_sprites[at];
		l.copy(cx, sprite, 0, 0, w, h);
	}
	if l.read(cx, shadow, false) {
		let sprite = view(cx, l.id).building_shadows[at];
		l.copy(cx, sprite, 0, 0, w, h);
	}
}

/// The cultures' folder suffixes (`Civilization::culture_group`: American,
/// European, Roman, Middle Eastern, Far Eastern).
const culture_names: [&[u8]; 5] = [b"AMR", b"EUR", b"ROM", b"MEA", b"FEA"];

/// The towers' storeys of the industrial and modern eras, by the plan's
/// size (counted again for each, as the original does).
fn low_towers(view: &AerialView) -> i32 {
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

fn high_towers(view: &AerialView) -> i32 {
	if view.era < 3 {
		return 0;
	}
	match view.layout {
		0 => 1,
		1 => 2,
		_ => 4,
	}
}

impl AerialView {
	/// The terrain's river, coast and harbour by its water (0x00407c30):
	/// none inland; each of the terrain's folder's pictures that its water
	/// takes read (where the scenario resolves it, or the game ends) and
	/// copied whole into the terrain's sprite.
	pub fn load_terrain(cx: &mut UiCx<'_>, id: WindowId) {
		let mut l = Loader::new(cx, id);
		let water = view(cx, id).water;
		if water <= AerialView::inland {
			l.end(cx);
			return;
		}
		// The terrain's folder of its pictures by water (the terrain is one
		// of the four: the site's reading set it).
		let terrain = view(cx, id).terrain;
		const letters: &[u8] = b"GDTP";
		let mut folder = b"art\\city view\\Backgrounds\\".to_vec();
		folder.push(letters[terrain as usize]);
		folder.extend_from_slice(b"-H2O-");
		const river_front: usize = 0;
		const river_back: usize = 1;
		const no_river: usize = 2;
		const coast_right: usize = 3;
		const coast_back: usize = 4;
		const island_left: usize = 5;
		const harbor: usize = 6;
		let load = |cx: &mut UiCx<'_>, l: &mut Loader, name: &[u8], k: usize| {
			let file = build(&folder, name);
			let resolved = Scenario::resolve(&mut cx.rules(), &file, true).to_vec();
			l.surface
				.read_pcx(cx, &resolved, None, 0, 0x100, own_palette);
			let part = view(cx, id).terrain_sprites[terrain as usize][k].0;
			l.copy_whole(cx, Some(part));
		};
		let flood_plain = water == AerialView::flood_plain
			|| water == AerialView::flood_plain + AerialView::water_trade;
		load(
			cx,
			&mut l,
			if flood_plain {
				b"RiverFore-FP.pcx"
			} else {
				b"RiverFore.pcx"
			},
			river_front,
		);
		if water == AerialView::by_river || water == AerialView::river_and_sea {
			load(cx, &mut l, b"RiverBack.pcx", river_back);
			if water == AerialView::river_and_sea {
				load(cx, &mut l, b"IslandLeft.pcx", island_left);
			}
		} else {
			load(cx, &mut l, b"NOTtheRiver.pcx", no_river);
			load(cx, &mut l, b"CoastRight.pcx", coast_right);
			if water > 3 {
				load(cx, &mut l, b"CoastBack.pcx", coast_back);
			}
			if water > 5 {
				load(cx, &mut l, b"IslandLeft.pcx", island_left);
			}
			if water == 3 || water == 5 || water == 7 || water == 10 {
				load(cx, &mut l, b"Harbor.pcx", harbor);
			}
		}
		l.finish(cx);
		l.end(cx);
	}

	/// The background of the terrain and the plan's size read into its
	/// sprite (0x00408600; none for a terrain other than the four), and the
	/// roads' grid made anew from the plan unless `keep_roads`: the plan's
	/// size it read first. The era is never read.
	pub fn load_background(cx: &mut UiCx<'_>, id: WindowId, _era: i32, keep_roads: u8) -> i32 {
		// Two surfaces of its frame; the second is only made and released.
		let mut l = Loader::new(cx, id);
		let mut unused = Surface::new(cx);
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
			let path = aerial_view_background_paths[(3 * (3 - terrain) + size) as usize];
			l.read(cx, path, true);
			view_mut(cx, id).backgrounds_loaded[(3 * terrain + size) as usize] = 1;
		}
		let background = view(cx, id).background.0;
		l.copy_whole(cx, Some(background));
		if keep_roads == 0 {
			// No road but around the houses', parks' and towers' lots, then
			// the main road's corners: both where it may turn (an even row,
			// or an odd corner), else the left one open and the right one
			// closed.
			view_mut(cx, id).roads = [-1; 14 * 18];
			let corner = |row: i32, column: i32| (row * 18 + column) as usize;
			for row in 0..AerialView::rows {
				for column in 0..AerialView::columns {
					let what = view_lot(cx.ui, view(cx, id), row, column);
					if what != AerialView::houses
						&& what != AerialView::park
						&& what != AerialView::tower_low
						&& what != AerialView::tower_high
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
			for row in 0..AerialView::rows {
				for column in 0..AerialView::columns {
					let what = view_lot(cx.ui, view(cx, id), row, column);
					if what != AerialView::road_main && what != AerialView::road_end {
						continue;
					}
					let turns = row & 1 == 0 || (column - 1) & 1 == 0;
					let roads = &mut view_mut(cx, id).roads;
					roads[corner(row, column)] = if turns { 1 } else { 0 };
					roads[corner(row, column + 1)] = if turns { 1 } else { -1 };
				}
			}
		}
		l.surface.release_surface(cx.es);
		unused.release_surface(cx.es);
		unused.destruct(cx);
		l.end(cx);
		layout
	}

	/// The roads of the city's era (0x00408a70; the ancient era's without a
	/// city), in the terrain's row of the sheet: its 18 cells cut into the
	/// roads' sprites, each made where it is none.
	pub fn load_roads(cx: &mut UiCx<'_>, id: WindowId) {
		let mut l = Loader::new(cx, id);
		for k in 0..18 {
			ensure!(cx, id, road_sprites[k]);
		}
		// The sheet of the city's era (the ancient era's without a city), and
		// its row of the terrain.
		let mut y = 1;
		if view(cx, id).city.is_none() {
			l.read(cx, str_city_view_roads_anc.get(), true);
		} else {
			let sheets = [
				str_city_view_roads_anc.get(),
				str_city_view_roads_ren.get(),
				str_city_view_roads_ind.get(),
				str_city_view_roads_mod.get(),
			];
			let era = owner_era(cx.gs, view(cx, id));
			if (0..4).contains(&era) {
				l.read(cx, sheets[era as usize], true);
			}
			const rows: [i32; 4] = [1, 0xdb, 0x1b5, 0x28f];
			let terrain = view(cx, id).terrain;
			y = if (0..4).contains(&terrain) {
				rows[terrain as usize]
			} else {
				1
			};
		}
		// The cells in the sheet's order: the roads by their ways less one,
		// then the main road's lots (15 to 17).
		const order: [usize; 18] = [14, 9, 4, 7, 3, 1, 0, 8, 11, 5, 2, 12, 13, 6, 10, 15, 16, 17];
		for k in 0..18 {
			let x = 1 + 0x4c * (k % 9) as i32;
			let at_y = if k < 9 { y } else { y + 0x6d };
			let sprite = view(cx, id).road_sprites[order[k]];
			if k == 0 {
				l.copy(cx, sprite, x, at_y, 0x4b, 0x6c);
			} else {
				l.cut(cx, sprite, x, at_y, 0x4b, 0x6c);
			}
		}
		l.finish(cx);
		l.end(cx);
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
		for k in 0..AerialView::art_slots as usize {
			let sprite = new_sprite(cx);
			let shadow = new_sprite(cx);
			let v = view_mut(cx, id);
			v.building_sprites[k] = sprite;
			v.building_shadows[k] = shadow;
			v.art_taken[k] = 0;
			v.art_of[k] = AerialView::no_art;
		}
		for k in 0..12 {
			ensure!(cx, id, house_sprites[k]);
			ensure!(cx, id, house_shadows[k]);
		}
		for k in 0..14 {
			ensure!(cx, id, pieces[k]);
		}

		let mut l = Loader::new(cx, id);
		// The houses of the culture, in the era's row.
		{
			let y = view(cx, id).era * 0x6d + 1;
			let culture = view(cx, id).culture;
			let folder: &[u8] = b"art\\city view\\Miscellaneous\\FILLER-";
			let houses = |cx: &mut UiCx<'_>, l: &mut Loader, suffix: &[u8], shadows: bool| {
				let name = if (0..5).contains(&culture) {
					[culture_names[culture as usize], suffix].concat()
				} else {
					Vec::new()
				};
				if !l.read(cx, &build(folder, &name), false) {
					return;
				}
				for k in 0..12 {
					let v = view(cx, id);
					let sprite = if shadows {
						v.house_shadows[k]
					} else {
						v.house_sprites[k]
					};
					l.copy(cx, sprite, 1 + 0x4c * k as i32, y, 0x4b, 0x6c);
				}
			};
			houses(cx, &mut l, b".pcx", false);
			houses(cx, &mut l, b"_sh.pcx", true);
		}
		// The Conquests' buildings, each of a sheet of its own.
		single(
			cx,
			&mut l,
			0x4a,
			str_city_view_x_internet.get(),
			str_city_view_x_internet_shadow.get(),
			0x4b,
			0x6c,
			-1,
		);
		single(
			cx,
			&mut l,
			0x4d,
			str_city_view_x_commdock.get(),
			str_city_view_x_commdock_shadow.get(),
			0x99,
			0x7c,
			-1,
		);
		single(
			cx,
			&mut l,
			0x4c,
			str_city_view_x_stockexchange.get(),
			str_city_view_x_stockexchange_shadow.get(),
			0x4b,
			0x6c,
			0x4c,
		);
		single(
			cx,
			&mut l,
			0x4b,
			str_city_view_x_civildefence.get(),
			str_city_view_x_civildefence_shadow.get(),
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
				&mut l,
				str_city_view_imp_ages1.get(),
				str_city_view_imp_ages1_sh.get(),
				&cells,
				Cut::first_copied,
			);
		}
		// The monuments, small wonders and wonders.
		{
			const small: [Cell; 3] = [
				cell(0x36, 1, 1, 0x4b, 0x6c),
				cell(0x32, 0x4d, 1, 0x4b, 0x6c),
				cell(0x3f, 0x99, 1, 0x4b, 0x6c),
			];
			sheet(
				cx,
				&mut l,
				str_city_view_swon_monuments1.get(),
				str_city_view_swon_monuments1_sh.get(),
				&small,
				Cut::first_copied,
			);
			const great: [Cell; 5] = [
				cell(0x25, 1, 1, 0x4b, 0x6c),
				cell(0x34, 0x4d, 1, 0x4b, 0x6c),
				cell(0x30, 0x99, 1, 0x4b, 0x6c),
				cell(0x2e, 0xe5, 1, 0x4b, 0x6c),
				cell(0x33, 0x131, 1, 0x4b, 0x6c),
			];
			// (The original asks of these in another order than it cuts them.)
			let has_any = [0x25, 0x2e, 0x33, 0x34, 0x30]
				.into_iter()
				.any(|art| has_art(cx.gs, view(cx, id), art));
			if has_any {
				if l.read(cx, str_city_view_won_monuments1.get(), false) {
					cut_cells(cx, &mut l, &great, Into::pictures, Cut::first_copied);
				}
				if l.read(cx, str_city_view_won_monuments1_sh.get(), false) {
					cut_cells(cx, &mut l, &great, Into::shadows, Cut::first_copied);
				}
			}
		}
		// The second age's: two columns, wider, in the era's.
		{
			let x = view(cx, id).era * 0x73 + 1;
			let up = [cell(1, x, 1, 0x70, 0x6c), cell(4, x, 0x6e, 0x70, 0x6c)];
			sheet(
				cx,
				&mut l,
				str_city_view_imp_ages2_up.get(),
				str_city_view_imp_ages2_up_sh.get(),
				&up,
				Cut::first_copied,
			);
			let down = [
				cell(0x37, x, 1, 0x70, 0x7c),
				cell(0x3b, x, 0x7e, 0x70, 0x7c),
			];
			sheet(
				cx,
				&mut l,
				str_city_view_swon_ages2_down.get(),
				str_city_view_swon_ages2_down_sh.get(),
				&down,
				Cut::first_copied,
			);
			let small_up = [
				cell(0x3e, x, 1, 0x70, 0x6c),
				cell(0x39, x, 0x6e, 0x70, 0x6c),
			];
			sheet(
				cx,
				&mut l,
				str_city_view_swon_ages2_up.get(),
				str_city_view_swon_ages2_up_sh.get(),
				&small_up,
				Cut::each_copied,
			);
		}
		// The Great Library, of the third age, where it is claimed.
		{
			let b = view(cx, id).building_of(cx.gs, 0x22);
			if claim(cx, id, b, 0x22) {
				if l.read_forwarded(cx, str_city_view_won_ages3.get()) {
					let sprite = view(cx, id).building_sprites[b as usize];
					l.copy(cx, sprite, 1, 1, 0x96, 0x8c);
				}
				if l.read_forwarded(cx, str_city_view_won_ages3_sh.get()) {
					let sprite = view(cx, id).building_shadows[b as usize];
					l.copy(cx, sprite, 1, 1, 0x96, 0x8c);
				}
			}
		}
		// The fourth age's, wider again, in the era's column.
		{
			let x = view(cx, id).era * 0x9a + 1;
			let improvements = [cell(0xc, x, 1, 0x96, 0x7c), cell(0xb, x, 0x7e, 0x96, 0x7c)];
			forwarded_sheet(
				cx,
				&mut l,
				str_city_view_imp_ages4.get(),
				str_city_view_imp_ages4_sh.get(),
				&improvements,
			);
			let wonders = [
				cell(0x2c, x, 1, 0x96, 0x7c),
				cell(0x2a, x, 0x7e, 0x96, 0x7c),
			];
			forwarded_sheet(
				cx,
				&mut l,
				str_city_view_won_ages4.get(),
				str_city_view_won_ages4_sh.get(),
				&wonders,
			);
		}
		// The empty plots by shape and the ruins.
		{
			const plots: [Cell; 8] = [
				cell(0, 1, 1, 0x4b, 0x6c),
				cell(0, 0x4d, 1, 0x72, 0x6c),
				cell(0, 0xc0, 1, 0x96, 0x6c),
				cell(0, 1, 0x6e, 0x72, 0x7c),
				cell(0, 0x74, 0x6e, 0x96, 0x7c),
				cell(0, 1, 0xeb, 0x96, 0x8c),
				cell(0, 1, 0x178, 0x7c, 0x36),
				cell(0, 0x7d, 0x178, 0x7c, 0x36),
			];
			let cut_plots = |cx: &mut UiCx<'_>, l: &mut Loader, shadows: bool| {
				for (k, p) in plots.iter().enumerate() {
					let v = view(cx, id);
					let sprite = if shadows {
						v.plot_shadows[k]
					} else {
						v.plot_sprites[k]
					};
					if k == 0 {
						l.copy(cx, sprite, p.x, p.y, p.w, p.h);
					} else {
						l.cut(cx, sprite, p.x, p.y, p.w, p.h);
					}
				}
			};
			if l.read_forwarded(cx, str_city_view_ruins.get()) {
				cut_plots(cx, &mut l, false);
			}
			if l.read_forwarded(cx, str_city_view_ruins_sh.get()) {
				cut_plots(cx, &mut l, true);
			}
		}
		AerialView::load_harbor_towers(cx, id);
		AerialView::load_walls(cx, id);
		AerialView::load_wonders(cx, id);
		if view(cx, id).culture > -1 {
			AerialView::load_cultures(cx, id);
		}
		l.finish(cx);
		l.end(cx);
	}
}

/// A building of a picture of its own (claimed as `AerialView::claim_art`,
/// which the original inlines here): its picture and its shadow, whole,
/// into the building's slots.
fn whole_single(cx: &mut UiCx<'_>, l: &mut Loader, art: i32, name: &[u8], shadow: &[u8]) {
	let b = view(cx, l.id).building_of(cx.gs, art);
	if !claim(cx, l.id, b, art) {
		return;
	}
	if l.read(cx, name, false) {
		let sprite = view(cx, l.id).building_sprites[b as usize];
		l.copy_whole(cx, sprite);
	}
	if l.read(cx, shadow, false) {
		let sprite = view(cx, l.id).building_shadows[b as usize];
		l.copy_whole(cx, sprite);
	}
}

/// The walls' pieces, whole, by their place among `AerialView::pieces`.
fn whole_piece(cx: &mut UiCx<'_>, l: &mut Loader, name: &[u8], k: usize) {
	if l.read(cx, name, false) {
		let sprite = view(cx, l.id).pieces[k];
		l.copy_whole(cx, sprite);
	}
}

/// The city's owner's palace's stage (0 to 3): `Palace::stage`, called
/// directly.
fn owner_palace_stage(cx: &mut UiCx<'_>, id: WindowId) -> i32 {
	let city = view(cx, id).city.expect("the City View's city");
	let owner = cx.gs.cities[city].owner as usize;
	cx.gs.palaces[owner].stage()
}

impl AerialView {
	/// The walls' art (0x0040e830): the offshore platform's, the
	/// lighthouse's and the SDI's pictures, the walls' and palisade's left
	/// shadows, the walls' shadow without the coastal fortress or with it,
	/// and the shadow by no harbour.
	pub fn load_walls(cx: &mut UiCx<'_>, id: WindowId) {
		let mut l = Loader::new(cx, id);
		whole_single(
			cx,
			&mut l,
			0x1a,
			str_city_view_imp_offshore.get(),
			str_city_view_imp_offshore_sh.get(),
		);
		whole_single(
			cx,
			&mut l,
			0x21,
			str_city_view_won_lhalex.get(),
			str_city_view_won_lhalex_sh.get(),
		);
		whole_single(
			cx,
			&mut l,
			0x3d,
			str_city_view_swon_sdi.get(),
			str_city_view_swon_sdi_sh.get(),
		);
		whole_piece(cx, &mut l, str_city_view_wall0smlold_sh.get(), 0);
		whole_piece(cx, &mut l, str_city_view_wall0sml_sh.get(), 1);
		// The walls' shadow without the coastal fortress, where the city lacks
		// its art, into the walls' shadow (building 7's), made where it is
		// none.
		let walls_shadow = |cx: &mut UiCx<'_>, l: &mut Loader| {
			ensure!(cx, id, building_shadows[7]);
			let sprite = view(cx, id).building_shadows[7];
			l.copy_whole(cx, sprite);
		};
		if l.read(cx, str_city_view_wall0_nofort_sh.get(), false)
			&& !has_art(cx.gs, view(cx, id), 0x17)
		{
			walls_shadow(cx, &mut l);
		}
		whole_piece(cx, &mut l, str_city_view_wall0_noharb_sh.get(), 4);
		// With it, where the city has its art (claimed).
		let fortress = view(cx, id).building_of(cx.gs, 0x17);
		if claim(cx, id, fortress, 0x17) && l.read(cx, str_city_view_wall0_fort_sh.get(), false) {
			walls_shadow(cx, &mut l);
		}
		l.finish(cx);
		l.end(cx);
	}

	/// The harbour's and the towers' art (0x0040efb0): the harbour of the
	/// era where it is claimed, and the towers' storeys of the city's
	/// variants in the industrial and modern eras.
	pub fn load_harbor_towers(cx: &mut UiCx<'_>, id: WindowId) {
		let mut l = Loader::new(cx, id);
		// The era's tag of the pictures' names.
		const tags: [&[u8]; 4] = [b"ANC", b"REN", b"IND", b"MOD"];
		let era = view(cx, id).era;
		let mut tag: Vec<u8> = (if era == -1 {
			tags[0]
		} else {
			tags[era as usize]
		})
		.to_vec();
		// The harbour, where it is claimed.
		{
			let b = view(cx, id).building_of(cx.gs, 0x19);
			if claim(cx, id, b, 0x19) {
				let name = [b"art\\city view\\Buildings\\IMP-Harbor-".as_slice(), &tag].concat();
				if l.read(cx, &build(&name, b".pcx"), false) {
					let sprite = view(cx, id).building_sprites[b as usize];
					l.copy_whole(cx, sprite);
				}
				if l.read(cx, &build(&name, b"_Sh.pcx"), false) {
					let sprite = view(cx, id).building_shadows[b as usize];
					l.copy_whole(cx, sprite);
				}
			}
		}
		// The towers, the city's variants of them (`City::variants` for the
		// lower storeys, `variants_too` for the upper) in the sheet's
		// columns, as many as the plan has (counted again for each). The
		// upper storeys' pictures count their columns in the tag's own four
		// bytes (0x0040f5b5 to 0x0040f64d), so that their shadows' name after
		// it has the count (1, 2 or 4) for its tag, of no file: the original
		// never loads those shadows.
		#[derive(Clone, Copy)]
		enum Storeys {
			low_pictures,
			low_shadows,
			high_pictures,
			high_shadows,
		}
		let towers = |cx: &mut UiCx<'_>,
		              l: &mut Loader,
		              tag: &mut Vec<u8>,
		              folder: &[u8],
		              suffix: &[u8],
		              storeys: Storeys,
		              h: i32,
		              counts_in_tag: bool| {
			if !l.read(
				cx,
				&build(&[folder, tag.as_slice()].concat(), suffix),
				false,
			) {
				return;
			}
			let city = view(cx, id).city.expect("the City View's city");
			let mut k = 0usize;
			loop {
				let v = view(cx, id);
				let count = match storeys {
					Storeys::low_pictures | Storeys::low_shadows => low_towers(v),
					Storeys::high_pictures | Storeys::high_shadows => high_towers(v),
				};
				if k as i32 >= count {
					break;
				}
				let c = &cx.gs.cities[city];
				let (variant, sprite) = match storeys {
					Storeys::low_pictures => (c.variants[k], v.low_tower_sprites[k]),
					Storeys::low_shadows => (c.variants[k], v.low_tower_shadows[k]),
					Storeys::high_pictures => (c.variants_too[k], v.high_tower_sprites[k]),
					Storeys::high_shadows => (c.variants_too[k], v.high_tower_shadows[k]),
				};
				let x = variant * 0x4c + 1;
				if k == 0 {
					l.copy(cx, sprite, x, 1, 0x4b, h);
				} else {
					l.cut(cx, sprite, x, 1, 0x4b, h);
				}
				k += 1;
			}
			if counts_in_tag {
				let bytes = (k as u32).to_le_bytes();
				let end = bytes.iter().position(|&b| b == 0).unwrap_or(4);
				*tag = bytes[..end].to_vec();
			}
		};
		let high: &[u8] = b"art\\city view\\Miscellaneous\\Filler-HIGH-";
		let sky: &[u8] = b"art\\city view\\Miscellaneous\\Filler-SKY-";
		if view(cx, id).era > 1 {
			towers(
				cx,
				&mut l,
				&mut tag,
				high,
				b".pcx",
				Storeys::low_pictures,
				0xd8,
				false,
			);
			towers(
				cx,
				&mut l,
				&mut tag,
				high,
				b"_Sh.pcx",
				Storeys::low_shadows,
				0xd8,
				false,
			);
		}
		if view(cx, id).era > 2 {
			towers(
				cx,
				&mut l,
				&mut tag,
				sky,
				b".pcx",
				Storeys::high_pictures,
				0x144,
				true,
			);
			towers(
				cx,
				&mut l,
				&mut tag,
				sky,
				b"_Sh.pcx",
				Storeys::high_shadows,
				0x144,
				false,
			);
		}
		l.finish(cx);
		l.end(cx);
	}

	/// The wonders' art by the terrain (0x0040f7e0): each wonder claimed,
	/// its picture of the terrain and its shadow; the airport by the screen
	/// player's era; and the trees by the walls.
	pub fn load_wonders(cx: &mut UiCx<'_>, id: WindowId) {
		let mut l = Loader::new(cx, id);
		// The terrain's tag of the pictures' names (grassland's for one of
		// none).
		const tags: [&[u8]; 4] = [b"G.pcx", b"D.pcx", b"T.pcx", b"P.pcx"];
		let terrain = view(cx, id).terrain;
		let tag = if (0..4).contains(&terrain) {
			tags[terrain as usize]
		} else {
			tags[0]
		};
		let buildings: &[u8] = b"art\\city view\\Buildings\\";
		// A wonder claimed: its picture of the terrain, then its shadow's
		// (none for the SETI program's); the aqueduct's shadow first.
		let wonder = |cx: &mut UiCx<'_>,
		              l: &mut Loader,
		              art: i32,
		              name: &[u8],
		              shadow: Option<&[u8]>,
		              shadow_first: bool| {
			let b = view(cx, id).building_of(cx.gs, art);
			if !claim(cx, id, b, art) {
				return;
			}
			let picture = |cx: &mut UiCx<'_>, l: &mut Loader| {
				if l.read(cx, &build(&[buildings, name].concat(), tag), false) {
					let sprite = view(cx, id).building_sprites[b as usize];
					l.copy_whole(cx, sprite);
				}
			};
			let shade = |cx: &mut UiCx<'_>, l: &mut Loader| {
				if let Some(shadow) = shadow
					&& l.read(cx, shadow, false)
				{
					let sprite = view(cx, id).building_shadows[b as usize];
					l.copy_whole(cx, sprite);
				}
			};
			if shadow_first {
				shade(cx, l);
			}
			picture(cx, l);
			if !shadow_first {
				shade(cx, l);
			}
		};
		wonder(cx, &mut l, 0x35, b"WON-SETI-", None, false);
		if view(cx, id).era < 3 {
			wonder(
				cx,
				&mut l,
				8,
				b"IMP-Aqueduct-ANC-",
				Some(str_city_view_imp_aqueduct_anc_sh.get()),
				true,
			);
		} else {
			wonder(
				cx,
				&mut l,
				8,
				b"IMP-Aqueduct-MOD-",
				Some(str_city_view_imp_aqueduct_mod_sh.get()),
				true,
			);
		}
		wonder(
			cx,
			&mut l,
			0x18,
			b"IMP-PlantSolar-",
			Some(str_city_view_imp_plantsolar_sh.get()),
			false,
		);
		wonder(
			cx,
			&mut l,
			0x11,
			b"IMP-PlantHydro-",
			Some(str_city_view_imp_planthydro_sh.get()),
			false,
		);
		wonder(
			cx,
			&mut l,
			0x12,
			b"IMP-PlantNuke-",
			Some(str_city_view_imp_plantnuke_sh.get()),
			false,
		);
		// The airport, by the screen player's era (not the city's owner's).
		{
			let b = view(cx, id).building_of(cx.gs, 0x1b);
			if claim(cx, id, b, 0x1b) {
				let screen = cx
					.ui
					.windows
					.part::<MainScreen>(cx.ui.main_screen.id)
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
				if l.read(cx, &build(&[name.as_slice(), b"-"].concat(), tag), false) {
					let sprite = view(cx, id).building_sprites[b as usize];
					l.copy_whole(cx, sprite);
				}
				if l.read(cx, &build(&name, b"_Sh.pcx"), false) {
					let sprite = view(cx, id).building_shadows[b as usize];
					l.copy_whole(cx, sprite);
				}
			}
		}
		let wonders: [(i32, &[u8], &[u8]); 9] = [
			(
				0x3a,
				b"SWON-Pentagon-",
				str_city_view_swon_pentagon_sh.get(),
			),
			(0x3c, b"WON-Apollo-", str_city_view_won_apollo_sh.get()),
			(0x2f, b"WON-Dam-", str_city_view_won_dam_sh.get()),
			(0x23, b"WON-Oracle-", str_city_view_won_oracle_sh.get()),
			(0x1e, b"WON-Pyramid-", str_city_view_won_pyramid_sh.get()),
			(0x1f, b"WON-Gardens-", str_city_view_won_gardens_sh.get()),
			(0x20, b"WON-Colossus-", str_city_view_won_colossus_sh.get()),
			(
				0x2d,
				b"WON-TradingCo-",
				str_city_view_won_tradingco_sh.get(),
			),
			(0x28, b"WON-SolarSys-", str_city_view_won_solarsys_sh.get()),
		];
		for (art, name, shadow) in wonders {
			wonder(cx, &mut l, art, name, Some(shadow), false);
		}
		wonder(cx, &mut l, 0x24, b"WON-GreatWall-", None, false);
		// The trees by the walls, of the terrain, made where they are none.
		ensure!(cx, id, pieces[2]);
		ensure!(cx, id, pieces[3]);
		const letters: [&[u8]; 4] = [b"G", b"D", b"T", b"P"];
		let trees = [
			b"art\\city view\\City Walls\\Wall5SML-".as_slice(),
			if (0..4).contains(&terrain) {
				letters[terrain as usize]
			} else {
				letters[0]
			},
		]
		.concat();
		if l.read(cx, &build(&trees, b"Tree_Sh.pcx"), false) {
			let sprite = view(cx, id).pieces[3];
			l.copy_whole(cx, sprite);
		}
		if l.read(cx, &build(&trees, b"Tree.pcx"), false) {
			let sprite = view(cx, id).pieces[2];
			l.copy_whole(cx, sprite);
		}
		l.finish(cx);
		l.end(cx);
	}

	/// The culture's art (0x0040cfd0): its column of the cultures' sheets,
	/// the palace's by its owner's palace's stage, the fourth sheets', and
	/// its walls' pieces 5 to 13.
	pub fn load_cultures(cx: &mut UiCx<'_>, id: WindowId) {
		let mut l = Loader::new(cx, id);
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
				&mut l,
				str_city_view_imp_cultures1.get(),
				str_city_view_imp_cultures1_sh.get(),
				&cells,
				Cut::first_copied,
			);
			let b = view(cx, id).building_of(cx.gs, 0x27);
			if claim(cx, id, b, 0x27) {
				if l.read(cx, str_city_view_won_cultures1.get(), false) {
					let sprite = view(cx, id).building_sprites[b as usize];
					l.copy(cx, sprite, x, 1, 0x4b, 0x6c);
				}
				if l.read(cx, str_city_view_won_cultures1_sh.get(), false) {
					let sprite = view(cx, id).building_shadows[b as usize];
					l.copy(cx, sprite, x, 1, 0x4b, 0x6c);
				}
			}
		}
		{
			let x = culture * 0x73 + 1;
			let one = |cx: &mut UiCx<'_>,
			           l: &mut Loader,
			           art: i32,
			           name: &[u8],
			           shadow: &[u8],
			           h: i32| {
				let b = view(cx, id).building_of(cx.gs, art);
				if !claim(cx, id, b, art) {
					return;
				}
				if l.read(cx, name, false) {
					let sprite = view(cx, id).building_sprites[b as usize];
					l.copy(cx, sprite, x, 1, 0x70, h);
				}
				if l.read(cx, shadow, false) {
					let sprite = view(cx, id).building_shadows[b as usize];
					l.copy(cx, sprite, x, 1, 0x70, h);
				}
			};
			one(
				cx,
				&mut l,
				0x26,
				str_city_view_won_cultures2_up.get(),
				str_city_view_won_cultures2_up_sh.get(),
				0x6c,
			);
			one(
				cx,
				&mut l,
				0x31,
				str_city_view_won_cultures2_down.get(),
				str_city_view_won_cultures2_down_sh.get(),
				0x7c,
			);
		}
		// The palace and the second palace's art (building 0x4e's), by the
		// stage of the owner's palace: the cave before it has one.
		if has_art(cx.gs, view(cx, id), 0) {
			let palace = |cx: &UiCx<'_>, into: Into| {
				let v = view(cx, id);
				(building_slot(v, into, 0), building_slot(v, into, 0x4e))
			};
			if owner_palace_stage(cx, id) < 1 {
				let v = view(cx, id);
				if v.building_sprites[0].is_some() && v.building_sprites[0x4e].is_some() {
					if l.read(cx, str_city_view_imp_palace_cave.get(), false) {
						let (first, second) = palace(cx, Into::pictures);
						l.copy(cx, first, 1, 1, 0x96, 0x6c);
						l.cut(cx, second, 1, 0x6e, 0x4b, 0x6c);
					}
					if l.read(cx, str_city_view_imp_palace_cave_sh.get(), false) {
						let (first, second) = palace(cx, Into::shadows);
						l.copy(cx, first, 1, 1, 0x96, 0x6c);
						l.cut(cx, second, 1, 0x6e, 0x4b, 0x6c);
					}
				}
			} else {
				let staged = |cx: &mut UiCx<'_>, l: &mut Loader, suffix: &[u8], into: Into| {
					let name = [culture_names[culture as usize], suffix].concat();
					if !l.read(
						cx,
						&build(b".\\art\\city view\\Buildings\\Imp-Palace-", &name),
						false,
					) {
						return;
					}
					let (first, second) = palace(cx, into);
					let at = owner_palace_stage(cx, id) * 0x9a - 0x99;
					l.copy(cx, first, at, 1, 0x96, 0x6c);
					let x = owner_palace_stage(cx, id) * 0x4c - 0x4b;
					if second.is_some() {
						l.cut(cx, second, x, 0x6e, 0x4b, 0x6c);
					}
				};
				if named {
					staged(cx, &mut l, b".pcx", Into::pictures);
					staged(cx, &mut l, b"_sh.pcx", Into::shadows);
				}
			}
		}
		{
			let x = culture * 0x9a + 1;
			let b = view(cx, id).building_of(cx.gs, 0x38);
			if claim(cx, id, b, 0x38) {
				if l.read(cx, str_city_view_swon_cultures4.get(), false) {
					let sprite = view(cx, id).building_sprites[b as usize];
					l.copy(cx, sprite, x, 1, 0x96, 0x7c);
				}
				if l.read(cx, str_city_view_swon_cultures4_sh.get(), false) {
					let sprite = view(cx, id).building_shadows[b as usize];
					l.copy(cx, sprite, x, 1, 0x96, 0x7c);
				}
			}
			let cells = [
				cell(0x2b, x, 1, 0x96, 0x7c),
				cell(0x29, x, 0x7e, 0x96, 0x7c),
			];
			sheet(
				cx,
				&mut l,
				str_city_view_won_cultures4.get(),
				str_city_view_won_cultures4_sh.get(),
				&cells,
				Cut::first_copied,
			);
		}
		// The culture's walls: their pieces 5 to 13 (`AerialView::pieces`).
		if named {
			let folder = [
				b"art\\city view\\City Walls\\Wall".as_slice(),
				culture_names[culture as usize],
			]
			.concat();
			const parts: [&[u8]; 9] = [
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
			for (k, part) in parts.iter().enumerate() {
				if l.read(cx, &build(&folder, part), false) {
					let sprite = view(cx, id).pieces[5 + k];
					l.copy_whole(cx, sprite);
				}
			}
		}
		l.finish(cx);
		l.end(cx);
	}
}

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn background_paths_fill_their_slots() {
		for path in aerial_view_background_paths {
			assert_eq!(path.len() + 1, 0x24);
		}
	}
}
