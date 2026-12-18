//! The City View's drawing (`crate::aerial_view`): its terrain, its roads
//! and its lots, and the buildings' art by building.

use civ3_base::crt::strings::same_ignoring_case;
use civ3_base::text::cstr;
use civ3_base::x86::ftol;
use civ3_engine::flc::SpriteRef;
use civ3_engine::pcx::BufferOwner;
use civ3_engine::regions::WindowId;
use civ3_game::biq::building::Building;
use civ3_game::city::{City, CityRef};
use civ3_game::random::Civ3Random;
use civ3_game::state::{GameState, scenario};

use crate::aerial_view::CityView;
use crate::aerial_view_parts::{corner_x, corner_y, lot, lot_layer, shape_of_art, view_lot};
use crate::engine::form::GraphicWindow;
use crate::state::{InterfaceState, UiCx};

const STR_BUILDING_FAILED_TO_DRAW: &[u8] = b"building failed to draw\n";

/// aerial_view_art_keys (0x00680840): the Civilopedia keys of the original
/// game's buildings, each padded to a dword, which nothing writes.
const AERIAL_VIEW_ART_KEYS: &[u8; 0x52c] = b"BLDG_Empty\0\0\
BLDG_Commercial_Dock\0\0\0\0\
BLDG_Stock_Exchange\0\
BLDG_Civil_Defense\0\0\
BLDG_Internet\0\0\0\
BLDG_Battlefield_Medicine\0\0\0\
BLDG_Intelligence_Center\0\0\0\0\
BLDG_SDI\0\0\0\0\
BLDG_Apollo_Project\0\
BLDG_Wall_Street\0\0\0\0\
BLDG_Pentagon\0\0\0\
BLDG_Military_Academy\0\0\0\
BLDG_Forbidden_Palace\0\0\0\
BLDG_Great_Ironworks\0\0\0\0\
BLDG_Epic\0\0\0\
BLDG_SETI_Program\0\0\0\
BLDG_Longevity\0\0\
BLDG_Cure_for_Cancer\0\0\0\0\
BLDG_Manhattan_Project\0\0\
BLDG_United_Nations\0\
BLDG_Theory_of_Evolution\0\0\0\0\
BLDG_Hoover_Dam\0\
BLDG_Universal_Suffrage\0\
BLDG_Trading_Company\0\0\0\0\
BLDG_Great_University\0\0\0\
BLDG_Grand_Cathedral\0\0\0\0\
BLDG_Inventor's_Workshop\0\0\0\0\
BLDG_Great_Playhouse\0\0\0\0\
BLDG_Solar_System\0\0\0\
BLDG_Circumnavigation\0\0\0\
BLDG_Cistine_Chapel\0\
BLDG_Art_of_War\0\
BLDG_Great_Wall\0\
BLDG_Oracle\0\
BLDG_Great_Library\0\0\
BLDG_Lighthouse\0\
BLDG_Colossus\0\0\0\
BLDG_Hanging_Gardens\0\0\0\0\
BLDG_Pyramids\0\0\0\
BLDG_Police_Station\0\
BLDG_Airport\0\0\0\0\
BLDG_Offshore_Platform\0\0\
BLDG_Harbor\0\
BLDG_Solar_Plant\0\0\0\0\
BLDG_Coastal_Fortress\0\0\0\
BLDG_SAM_Missile_Battery\0\0\0\0\
BLDG_Mass_Transit_System\0\0\0\0\
BLDG_Research_Lab\0\0\0\
BLDG_Hospital\0\0\0\
BLDG_Nuclear_Plant\0\0\
BLDG_Hydro_Plant\0\0\0\0\
BLDG_Coal_Plant\0\
BLDG_Recycling_Center\0\0\0\
BLDG_Manufacturing_Plant\0\0\0\0\
BLDG_Factory\0\0\0\0\
BLDG_Colosseum\0\0\
BLDG_University\0\
BLDG_Cathedral\0\0\
BLDG_Bank\0\0\0\
BLDG_Aqueduct\0\0\0\
BLDG_Walls\0\0\
BLDG_Courthouse\0\
BLDG_Library\0\0\0\0\
BLDG_Marketplace\0\0\0\0\
BLDG_Temple\0\
BLDG_Granary\0\0\0\0\
BLDG_Barracks\0\0\0\
BLDG_Palace\0";

/// The keys' offsets in the image's run of them (aerial_view_art_keys) by
/// art, 0 to 0x4e, as the original's switch gives them; any other art's is
/// BLDG_Empty's, the run's first.
const ART_KEY_OFFSETS: [u16; 0x4f] = [
	0x520, 0x510, 0x500, 0x4f4, 0x4e0, 0x4d0, 0x4c0, 0x4b4, 0x4a4, 0x498, 0x488, 0x478, 0x468,
	0x458, 0x43c, 0x424, 0x414, 0x400, 0x3ec, 0x3dc, 0x3c8, 0x3ac, 0x390, 0x378, 0x364, 0x358,
	0x340, 0x330, 0x31c, 0x000, 0x30c, 0x2f4, 0x2e4, 0x2d4, 0x2c0, 0x2b4, 0x2a4, 0x294, 0x280,
	0x268, 0x254, 0x23c, 0x220, 0x208, 0x1f0, 0x1d8, 0x1c0, 0x1b0, 0x194, 0x180, 0x168, 0x150,
	0x140, 0x12c, 0x120, 0x108, 0x0f0, 0x0d8, 0x0c8, 0x0b4, 0x0a0, 0x094, 0x078, 0x05c, 0x000,
	0x000, 0x000, 0x000, 0x000, 0x000, 0x000, 0x000, 0x000, 0x000, 0x04c, 0x038, 0x024, 0x00c,
	0x520,
];

/// The Civilopedia key of the original game's building `art` ("BLDG_Palace"
/// for 0 and 0x4e, BLDG_Empty for one it has no name for, unsigned, so a
/// negative one too), the string of the image (0x00407070; `this` is never
/// read).
pub fn aerial_view_art_key(art: i32) -> &'static [u8] {
	let k = art as u32 as usize;
	let at = ART_KEY_OFFSETS.get(k).copied().unwrap_or(0) as usize;
	cstr::view(&AERIAL_VIEW_ART_KEYS[at..])
}

/// The scenario's first building whose Civilopedia key is `key`, case
/// ignored, else 0x4f + art (0x00407460).
pub fn aerial_view_building_of_key(gs: &GameState, key: &[u8], art: i32) -> i32 {
	(0..gs.scenario.building_count)
		.find(|&b| same_ignoring_case(key, scenario::building(gs, b).civilopedia.view()))
		.unwrap_or(art + 0x4f)
}

/// The pieces of the walls (`CityView::pieces`) by the pictures the
/// loaders put there: the walls' (Wall*SMLold) and the palisade's (Wall*SML)
/// in their three parts, the trees by the walls (`load_wonders`), the
/// shadows by the harbour, and the pieces with and without the coastal
/// fortress and the harbour.
pub mod piece {
	/// Wall0SMLold_Sh
	pub const WALLS_LEFT_SHADOW: usize = 0;
	/// Wall0SML_Sh
	pub const PALISADE_LEFT_SHADOW: usize = 1;
	/// Wall5SML-?Tree
	pub const TREES: usize = 2;
	/// Wall5SML-?Tree_Sh
	pub const TREES_SHADOW: usize = 3;
	/// Wall0_NOHarb_Sh
	pub const NO_HARBOR_SHADOW: usize = 4;
	/// Wall<culture>0-Harb_Sh
	pub const HARBOR_SHADOW: usize = 5;
	/// 1-SML
	pub const PALISADE_BACK: usize = 6;
	/// 1-SMLold
	pub const WALLS_BACK: usize = 7;
	/// 2-Fort
	pub const FORTRESS: usize = 8;
	/// 2-NOFort
	pub const NO_FORTRESS: usize = 9;
	/// 3-Harb
	pub const FRONT_HARBOR: usize = 10;
	/// 3-NOHarb
	pub const FRONT_NO_HARBOR: usize = 11;
	/// 4-SML
	pub const PALISADE_FRONT: usize = 12;
	/// 4-SMLold
	pub const WALLS_FRONT: usize = 13;
}

const ART_HARBOR: i32 = 0x19;
const ART_COASTAL_FORTRESS: i32 = 0x17;

/// The view's art and plan, as its code reads them.
fn view(ui: &InterfaceState, id: WindowId) -> &CityView {
	ui.windows.part::<CityView>(id)
}

fn view_mut(ui: &mut InterfaceState, id: WindowId) -> &mut CityView {
	ui.windows.part_mut::<CityView>(id)
}

fn city_of(view: &CityView) -> CityRef {
	view.city.expect("the City View's city")
}

/// The scenario's building `building_id` stands where it may: the city is by water,
/// or it needs no river.
fn sited(gs: &GameState, view: &CityView, building_id: i32) -> bool {
	scenario::building(gs, building_id).flags & Building::MUST_BE_NEAR_RIVER == 0
		|| view.water != CityView::INLAND
}

/// The city has the scenario's building `building_id` (`City::has_improvement`, of
/// one the scenario has and that may stand here).
fn has_sited(gs: &GameState, view: &CityView, building_id: i32) -> bool {
	gs.scenario.building_count > building_id
		&& sited(gs, view, building_id)
		&& City::has_improvement(gs, city_of(view), building_id, true)
}

/// Whether the city has the palace's art (the building that took art 0),
/// which the second palace's art (0x4e) goes with. A palace of no building
/// (a scenario without the palace's key, whose building of art 0 is 0x4f,
/// past its buildings) is not had, where the original reads past the
/// scenario's buildings.
fn has_palace(gs: &GameState, view: &CityView) -> bool {
	let palace = view.building_of(gs, 0);
	palace < gs.scenario.building_count && City::has_improvement(gs, city_of(view), palace, true)
}

/// A town (the first city level) whose walls are its palisade: one that
/// defends itself against bombardment (`City::bombard_defence`).
fn palisaded(gs: &mut GameState, city: CityRef) -> bool {
	let size = gs.cities[city].population.size;
	let max_size = |gs: &GameState, level: usize| gs.scenario.rules.city_level_max_size[level];
	size <= max_size(gs, 1) && size <= max_size(gs, 0) && City::bombard_defence(gs, city) > 0
}

/// The city's walls (building 7) standing and giving a bombard defence
/// and a defence bonus.
fn walled(gs: &GameState, city: CityRef) -> bool {
	const WALLS: i32 = 7;
	if !City::has_improvement(gs, city, WALLS, true) {
		return false;
	}
	let rec = scenario::building(gs, WALLS);
	rec.bombard_defence > 0 && rec.defence_bonus > 0
}

impl CityView {
	/// The scenario's building that has the original game's building
	/// `art`'s picture (0x00407000): the one that took the art (`art_of`)
	/// first, else the first of its key (`aerial_view_building_of_key`).
	pub fn building_of(&self, gs: &GameState, art: i32) -> i32 {
		match self.art_of.iter().position(|&taken| taken == art) {
			Some(b) => b as i32,
			None => aerial_view_building_of_key(gs, aerial_view_art_key(art), art),
		}
	}

	/// Whether the city has the art slot `building_id` (0x004075c0): a building of the scenario's
	/// that may stand here (one that must be near a river only by water),
	/// or for the second palace's 0x4e the palace.
	pub fn city_has(&self, gs: &GameState, building_id: i32) -> bool {
		if building_id < 0 {
			return false;
		}
		// The second palace's art goes with the palace, the building of art
		// 0.
		if building_id == 0x4e {
			return has_palace(gs, self);
		}
		has_sited(gs, self, building_id)
	}

	/// The view's art of the scenario's building `building_id` (0x004073e0): its own index where
	/// its Civilopedia key is the one the index names among the original
	/// game's, else the first art of its key from -0xb, else none (-6).
	pub fn building_art(gs: &GameState, building_id: i32) -> i32 {
		if building_id >= gs.scenario.building_count {
			return CityView::NO_ART;
		}
		let key = scenario::building(gs, building_id).civilopedia.view();
		if same_ignoring_case(aerial_view_art_key(building_id), key) {
			return building_id;
		}
		(-0xb..=0x4e)
			.find(|&art| same_ignoring_case(aerial_view_art_key(art), key))
			.unwrap_or(CityView::NO_ART)
	}

	/// Building `building_id` takes `art` (0x004074b0), where it took no other and
	/// the city has it: whether it did. A building past the view's art
	/// slots (a scenario's past 0x9e) takes none, where the original reads
	/// and writes past `art_taken` and `art_of`.
	pub fn claim_art(&mut self, gs: &GameState, building_id: i32, art: i32) -> bool {
		let Some(&taken) = self.art_taken.get(building_id as u32 as usize) else {
			return false;
		};
		if taken != 0 && building_id != art && self.art_of[building_id as usize] != art {
			return false;
		}
		if building_id < 0 {
			return false;
		}
		// The second palace's art goes with the palace (the building that
		// took art 0).
		let has = if building_id == 0x4e {
			has_palace(gs, self)
		} else {
			has_sited(gs, self, building_id)
		};
		if !has {
			return false;
		}
		self.art_of[building_id as usize] = art;
		self.art_taken[building_id as usize] = 1;
		true
	}

	/// Whether the city has the building of `art` (0x004076b0).
	pub fn has_art(&self, gs: &GameState, art: i32) -> bool {
		self.city_has(gs, self.building_of(gs, art))
	}
}

/// A sprite drawn onto the view (`Sprite::draw`). A missing one ends the
/// game, as the original's call through its null pointer faults: the art's
/// load makes every one the plan draws.
fn draw(cx: &mut UiCx<'_>, id: WindowId, sprite: Option<SpriteRef>, x: i32, y: i32) {
	let sprite = sprite.expect("a sprite of the City View's art");
	cx.engine(|calls, ui| {
		calls.with_sprite(sprite, |calls, s| {
			let dest = &ui.windows.part::<GraphicWindow>(id).surface;
			s.draw(calls, Some(dest), x as u32, y as u32, None);
		});
	});
}

fn draw_direct(cx: &mut UiCx<'_>, id: WindowId, sprite: Option<SpriteRef>, x: i32, y: i32) {
	let sprite = sprite.expect("a sprite of the City View's art");
	cx.engine(|calls, ui| {
		calls.with_sprite(sprite, |calls, s| {
			let dest = &ui.windows.part::<GraphicWindow>(id).surface;
			s.draw_254(calls.es(), Some(dest), x as u32, y as u32, None);
		});
	});
}

/// A shadow, through the shade tables.
fn draw_shadow(cx: &mut UiCx<'_>, id: WindowId, sprite: Option<SpriteRef>, x: i32, y: i32) {
	let sprite = sprite.expect("a sprite of the City View's art");
	let shades = cx.gs.scenario.explosion_palette.take();
	cx.engine(|calls, ui| {
		calls.with_sprite(sprite, |calls, s| {
			let dest = &ui.windows.part::<GraphicWindow>(id).surface;
			let filter = shades.as_deref().unwrap_or_default();
			s.draw_16_shadows(calls.es(), Some(dest), x as u32, y as u32, filter, None);
		});
	});
	cx.gs.scenario.explosion_palette = shades;
}

/// The building's index in the hit map's pixels.
fn draw_hit(
	cx: &mut UiCx<'_>,
	id: WindowId,
	sprite: Option<SpriteRef>,
	x: i32,
	y: i32,
	building_id: i32,
) {
	let sprite = sprite.expect("a sprite of the City View's art");
	let hit_map = view(cx.ui, id).hit_map.0;
	cx.engine(|calls, _| {
		calls.with_sprite(sprite, |calls, s| {
			calls.with_surface(hit_map, |calls, map| {
				s.draw_mono(
					calls,
					Some(map),
					x as u32,
					y as u32,
					building_id as u32,
					None,
				);
			});
		});
	});
}

impl CityView {
	/// The terrain's pieces (0x00408400): the river in front, the river
	/// behind and the island by a river; the flood plain's rivers and its
	/// mouth; the coast, its back and its island, and the harbour.
	pub fn draw_water_art(cx: &mut UiCx<'_>, id: WindowId, terrain: i32, water: i32) {
		if water < 1 {
			return;
		}
		let parts = view(cx.ui, id).terrain_sprites[terrain as usize];
		let part = |k: usize| Some(parts[k].0);
		const RIVER_FRONT: usize = 0;
		const RIVER_BACK: usize = 1;
		const NO_RIVER: usize = 2;
		const COAST_RIGHT: usize = 3;
		const COAST_BACK: usize = 4;
		const ISLAND_LEFT: usize = 5;
		const HARBOR: usize = 6;
		draw_direct(cx, id, part(RIVER_FRONT), 0xcf, 0x1c8);
		if water == CityView::BY_RIVER || water == CityView::RIVER_AND_SEA {
			draw_direct(cx, id, part(RIVER_BACK), 0x35f, 0x8d);
			if water == CityView::RIVER_AND_SEA {
				draw_direct(cx, id, part(ISLAND_LEFT), 0, 0x1f8);
			}
			return;
		}
		if water == CityView::FLOOD_PLAIN || water == CityView::FLOOD_PLAIN + CityView::WATER_TRADE
		{
			draw_direct(cx, id, part(RIVER_BACK), 0x35f, 0x8d);
			draw_direct(cx, id, part(RIVER_FRONT), 0xcf, 0x1c8);
			if view(cx.ui, id).river_mouth != 0 {
				draw_direct(cx, id, part(COAST_RIGHT), 0x25b, 0);
			}
		} else {
			draw_direct(cx, id, part(COAST_RIGHT), 0x25b, 0);
			if view(cx.ui, id).near_river == 0 {
				draw_direct(cx, id, part(NO_RIVER), 0xcf, 0x23e);
			}
		}
		if (CityView::COAST..CityView::FLOOD_PLAIN).contains(&water) {
			draw_direct(cx, id, part(COAST_BACK), 0, 0);
		}
		if (CityView::WIDE_COAST..CityView::FLOOD_PLAIN).contains(&water) {
			draw_direct(cx, id, part(ISLAND_LEFT), 0, 0x1f8);
		}
		// A city that trades over water, by the coast or the flood plain.
		if water == 3 || water == 5 || water == 7 || water == 10 {
			draw_direct(cx, id, part(HARBOR), 0x286, 0x1c9);
		}
	}

	/// Draw the main road and its ends from right to left in each row (0x00411720).
	pub fn draw_main_road(cx: &mut UiCx<'_>, id: WindowId) {
		for row in 0..CityView::ROWS {
			for column in (0..CityView::COLUMNS).rev() {
				let what = view_lot(cx.ui, view(cx.ui, id), row, column);
				let k = match what {
					CityView::ROAD_END => 16,
					CityView::ROAD_PIECE => 17,
					CityView::ROAD_MAIN => 15,
					_ => continue,
				};
				let sprite = view(cx.ui, id).road_sprites[k];
				let (x, y) = (corner_x(cx.ui, row, column), corner_y(cx.ui, row, column));
				draw(cx, id, sprite, x, y);
			}
		}
	}

	/// Whether the city is a town that its palisade walls: one of the first
	/// plan, as `check_and_draw_back_wall` and `check_and_draw_front_wall` test it.
	fn town(cx: &mut UiCx<'_>, id: WindowId) -> bool {
		let city = city_of(view(cx.ui, id));
		let layout = view(cx.ui, id).layout;
		palisaded(cx.gs, city) && layout <= 0
	}

	/// The walls behind the city (0x004123d0): their shadows and the back
	/// piece, of the palisade for a town.
	pub fn check_and_draw_back_wall(cx: &mut UiCx<'_>, id: WindowId) {
		let town = CityView::town(cx, id);
		let city = city_of(view(cx.ui, id));
		if !town && !walled(cx.gs, city) {
			return;
		}
		let view_data = view(cx.ui, id);
		let walls_shadow = view_data.building_shadows[7];
		let harbor = if has_sited(cx.gs, view_data, ART_HARBOR) {
			piece::HARBOR_SHADOW
		} else {
			piece::NO_HARBOR_SHADOW
		};
		let harbor = view_data.pieces[harbor];
		let left = view_data.pieces[if town {
			piece::PALISADE_LEFT_SHADOW
		} else {
			piece::WALLS_LEFT_SHADOW
		}];
		let back = view_data.pieces[if town {
			piece::PALISADE_BACK
		} else {
			piece::WALLS_BACK
		}];
		draw_shadow(cx, id, walls_shadow, 0x31f, 0x16d);
		draw_shadow(cx, id, harbor, 0x2ba, 0x1bb);
		draw_shadow(cx, id, left, 0x9a, 0x150);
		draw_direct(cx, id, back, 0xc2, 0x13f);
	}

	/// The walls in front of the city (0x00412600): without the coastal
	/// fortress, with or without the harbour, the front piece and the trees.
	pub fn check_and_draw_front_wall(cx: &mut UiCx<'_>, id: WindowId) {
		let town = CityView::town(cx, id);
		if town {
			let view_data = view(cx.ui, id);
			if !view_data.has_art(cx.gs, ART_COASTAL_FORTRESS) {
				let sprite = view_data.pieces[piece::NO_FORTRESS];
				draw_direct(cx, id, sprite, 0x31f, 0x16d);
			}
			let view_data = view(cx.ui, id);
			let front = if view_data.has_art(cx.gs, ART_HARBOR) {
				piece::FRONT_HARBOR
			} else {
				piece::FRONT_NO_HARBOR
			};
			let sprite = view_data.pieces[front];
			draw_direct(cx, id, sprite, 0x2ba, 0x1bb);
		} else {
			let city = city_of(view(cx.ui, id));
			if !walled(cx.gs, city) {
				return;
			}
			let view_data = view(cx.ui, id);
			if !has_sited(cx.gs, view_data, ART_COASTAL_FORTRESS) {
				let sprite = view_data.pieces[piece::NO_FORTRESS];
				draw_direct(cx, id, sprite, 0x31f, 0x16d);
			}
			let view_data = view(cx.ui, id);
			let front = if has_sited(cx.gs, view_data, ART_HARBOR) {
				piece::FRONT_HARBOR
			} else {
				piece::FRONT_NO_HARBOR
			};
			let sprite = view_data.pieces[front];
			draw_direct(cx, id, sprite, 0x2ba, 0x1bb);
		}
		let view_data = view(cx.ui, id);
		let front = view_data.pieces[if town {
			piece::PALISADE_FRONT
		} else {
			piece::WALLS_FRONT
		}];
		let trees_shadow = view_data.pieces[piece::TREES_SHADOW];
		let trees = view_data.pieces[piece::TREES];
		draw_direct(cx, id, front, 0xb0, 0x1d1);
		draw_shadow(cx, id, trees_shadow, 0xbf, 0x1eb);
		draw_direct(cx, id, trees, 0xbf, 0x1eb);
	}

	/// A landmark by its art (0x00412860): the building that took it, at
	/// the original game's landmark's place, drawn with its shadow and into
	/// the hit map where the city has it; none draws nothing.
	pub fn check_and_draw_full_page(cx: &mut UiCx<'_>, id: WindowId, art: i32) {
		// The building that took the art; none draws nothing.
		let Some(view_data) = view(cx.ui, id)
			.art_of
			.iter()
			.position(|&taken| taken == art)
		else {
			return;
		};
		// Where the original game's landmark stands.
		let (x, y) = match art {
			0x08 => (0, 0x124),
			0x11 => (0x25a, 0x233),
			0x12 => (0x26d, 0xd1),
			0x18 => (0x175, 0x82),
			0x19 => (0x281, 0x1b1),
			0x1a => (0x389, 0x1c5),
			0x1b => (0, 0xb7),
			0x1e => (0x6a, 0x24),
			0x1f => (0x1f5, 0x204),
			0x20 => (0x255, 0x10d),
			0x21 => (0x328, 0xcc),
			0x23 => (0xbe, 0x247),
			0x28 => (0xc0, 0xd7),
			0x2d => (0x2a1, 0x245),
			0x2f => (0x21f, 0x2b8),
			0x35 => (0x24c, 0x46),
			0x3a => (0x14c, 0xd4),
			0x3c => (0x185, 0x64),
			0x3d => (0x269, 0x26),
			0x4d => (0x32f, 0x131),
			_ => (0, 0),
		};
		let draw_it = |cx: &mut UiCx<'_>| {
			let v = view(cx.ui, id);
			let (shadow, sprite) = (v.building_shadows[view_data], v.building_sprites[view_data]);
			draw_shadow(cx, id, shadow, x, y);
			draw_direct(cx, id, sprite, x, y);
			draw_hit(cx, id, sprite, x, y, view_data as i32);
		};
		if view(cx.ui, id).landmark_twice[view_data] > 0 {
			draw_it(cx);
		}
		if view(cx.ui, id).city_has(cx.gs, view_data as i32) {
			draw_it(cx);
		}
	}

	/// The roads (0x00413410): each corner's picture by the ways a road
	/// leaves it, but the ways the main road's lots take.
	pub fn draw_roads(cx: &mut UiCx<'_>, id: WindowId) {
		// A corner's road and its neighbours' (read by address: the bottom
		// row's below runs on past the grid, into the view's fields after it
		// and beyond it, as the original's does).
		let road = |ui: &InterfaceState, i: i32| -> i32 {
			let view_data = view(ui, id);
			let count = view_data.roads.len() as i32;
			if i < count {
				return view_data.roads[i as usize];
			}
			// Below the last row the neighbour test compares the next 18
			// words with one. Addresses of allocated objects and vtables
			// cannot equal one. The other live words are these fields.
			match i - count {
				0 => view_data.word_after_roads,
				1 => view_data.terrain,
				2 => view_data.water,
				// The luxury list's first word, its allocator's byte, which the
				// original copies from an unset byte of its constructor's frame
				// (0x0041c868), taken as 0.
				4 => 0,
				8 => i32::from(
					ui.city_form_shift_held != 0
						&& ui.city_form_kept_military_advisor == 0
						&& ui.city_form_kept_domestic_advisor == 0
						&& ui.city_form_kept_zoom == 0,
				),
				9 => i32::from(ui.city_form_kept_log),
				_ => 0,
			}
		};
		for row in 0..14 {
			for column in 0..18 {
				let i = row * 18 + column;
				// The ways it leaves: right, down, left and up.
				let mut ways = u32::from(road(cx.ui, i + 1) == 1);
				if road(cx.ui, i + 18) == 1 {
					ways |= 2;
				}
				if column > 0 && road(cx.ui, i - 1) == 1 {
					ways |= 4;
				}
				if row > 0 && road(cx.ui, i - 18) == 1 {
					ways |= 8;
				}
				if matches!(road(cx.ui, i), -1 | 0) {
					ways = 0;
				}
				// The main road's lots, to its right and left, take the roads
				// that would run on down or up.
				let keep_off = |ways: &mut u32, what: i32| {
					if what == CityView::ROAD_MAIN || what == CityView::ROAD_PIECE {
						*ways &= !0xa;
					} else if what == CityView::ROAD_END {
						*ways &= !2;
					}
				};
				keep_off(&mut ways, view_lot(cx.ui, view(cx.ui, id), row, column));
				if column > 0 {
					keep_off(&mut ways, view_lot(cx.ui, view(cx.ui, id), row, column - 1));
				}
				if column == 0x11 {
					ways &= !0xa;
				}
				if ways != 0 {
					let sprite = view(cx.ui, id).road_sprites[(ways - 1) as usize];
					let (x, y) = (corner_x(cx.ui, row, column), corner_y(cx.ui, row, column));
					draw(cx, id, sprite, x, y - 0xf);
				}
			}
		}
	}

	/// The road's corner nearest to the lot at (row, column) (0x00415040),
	/// as its row and column: of the main road's lots' two upper corners (an
	/// odd row's only the even ones), the first of the least squared
	/// distance under 0xfffffff, or none.
	pub fn nearest_road(
		ui: &InterfaceState,
		view: &CityView,
		row: i32,
		column: i32,
	) -> Option<(i32, i32)> {
		let mut best = 0xfffffff;
		let mut nearest = None;
		let mut take = |r: i32, k: i32, distance: i32| {
			if distance >= best {
				return;
			}
			best = distance;
			nearest = Some((r, k));
		};
		for r in 0..CityView::ROWS {
			for k in 0..CityView::COLUMNS {
				let what = view_lot(ui, view, r, k);
				if what != CityView::ROAD_MAIN && what != CityView::ROAD_END {
					continue;
				}
				// The lot's two upper corners, on an odd row only the even
				// ones.
				let (dr, dk) = (row - r, column - k);
				if r & 1 == 0 || (k - 1) & 1 == 0 {
					take(r, k + 1, dr * dr + (dk - 1) * (dk - 1));
				}
				if r & 1 == 0 || k & 1 == 0 {
					take(r, k, dr * dr + dk * dk);
				}
			}
		}
		nearest
	}

	/// A road from the corner at (row, column) to (to_row, to_column)
	/// (0x00415120), not back to (from_row, from_column), along the longer
	/// way first: each corner it takes made a road's. Whether it got there.
	#[allow(clippy::too_many_arguments)]
	pub fn route(
		&mut self,
		row: i32,
		column: i32,
		to_row: i32,
		to_column: i32,
		from_row: i32,
		from_column: i32,
		mut row_done: bool,
		mut column_done: bool,
	) -> bool {
		if row == -1 || row == 14 || column == -1 || column == 18 {
			return false;
		}
		// A corner past the grid's last row (from a building's footprint
		// below it) is no road's, where the original reads past the grid.
		let at = (row * 18 + column) as u32 as usize;
		let Some(&corner) = self.roads.get(at) else {
			return false;
		};
		if corner == -1 || corner == CityView::EMPTY {
			return false;
		}
		if row == to_row && column == to_column {
			self.roads[at] = 1;
			return true;
		}
		let row_step = if row > to_row { -1 } else { 1 };
		let column_step = if column > to_column { -1 } else { 1 };
		if to_row == from_row {
			row_done = true;
		}
		if to_column == from_column {
			column_done = true;
		}
		let (rows_left, columns_left) = (to_row - row, to_column - column);
		// The four ways to try in order, and whether each is still open:
		// along the longer way first, toward the target, then back from it.
		let row_open = !(row_done && column != to_column);
		let column_open = !(column_done && row != to_row);
		let ways: [(i32, i32, bool); 4] = if (rows_left * row_step < columns_left * column_step
			&& rows_left != 0)
			|| columns_left == 0
		{
			[
				(row_step, 0, row_open),
				(0, column_step, column_open),
				(-row_step, 0, row_open),
				(0, -column_step, column_open),
			]
		} else {
			[
				(0, column_step, column_open),
				(row_step, 0, row_open),
				(0, -column_step, column_open),
				(-row_step, 0, row_open),
			]
		};
		for (dr, dk, open) in ways {
			let (r, k) = (row + dr, column + dk);
			if !open || (r == from_row && k == from_column) {
				continue;
			}
			if self.route(r, k, to_row, to_column, row, column, row_done, column_done) {
				self.roads[at] = 1;
				return true;
			}
		}
		false
	}
}

/// The seed of a lot's own generator: of its place among the lots, from 1,
/// and of the city's.
fn lot_seed(gs: &GameState, city: CityRef, row: i32, column: i32) -> u32 {
	let place = (row * CityView::COLUMNS + column + 1) as u32;
	let city_data = &gs.cities[city];
	place * (i32::from(city_data.y) as u32) * (i32::from(city_data.x) as u32) * 0x130d907a
}

/// The seed of the city's generator, which draws the chances of its lots.
fn city_seed(gs: &GameState, city: CityRef) -> u32 {
	let city_data = &gs.cities[city];
	(i32::from(city_data.y) as u32) * (i32::from(city_data.x) as u32) * 0x16062
}

/// A generator seeded and stepped twice.
fn seeded(seed: u32) -> Civ3Random {
	let mut rng = Civ3Random { state: seed };
	rng.step();
	rng.step();
	rng
}

/// One chance in 12 of 8 (random_int's low word).
fn likely(rng: &mut Civ3Random) -> bool {
	(rng.draw(0xc) as u32 & 0xffff) <= 7
}

/// The lots of a diagonal of the plan (0 the top right's, 28 the bottom
/// left's), from its top to its bottom, as their rows and columns.
fn diagonal_lots(diagonal: i32) -> impl Iterator<Item = (i32, i32)> {
	let left = diagonal.min(16);
	let (row, column) = (diagonal - left, 16 - left);
	(0..(left + 1).min(CityView::ROWS - row)).map(move |k| (row + k, column + k))
}

/// A lot of a road shape (`CityView::road_to`): the lot, from the shape's
/// top left, and the lot whose layout it checks.
#[derive(Clone, Copy)]
struct ShapeLot {
	dr: i32,
	dk: i32,
	lot_dr: i32,
	lot_dk: i32,
}

const fn shape_lot(dr: i32, dk: i32, lot_dr: i32, lot_dk: i32) -> ShapeLot {
	ShapeLot {
		dr,
		dk,
		lot_dr,
		lot_dk,
	}
}

// The shapes' lots, as the original checks them: shape 2's last lot checks
// the layout of the lot above it.
const SHAPE0: [ShapeLot; 4] = [
	shape_lot(0, 0, 0, 0),
	shape_lot(1, 0, 1, 0),
	shape_lot(0, 1, 0, 1),
	shape_lot(1, 1, 1, 1),
];
const SHAPE1: [ShapeLot; 6] = [
	shape_lot(0, 0, 0, 0),
	shape_lot(1, 0, 1, 0),
	shape_lot(0, 1, 0, 1),
	shape_lot(1, 1, 1, 1),
	shape_lot(0, 2, 0, 2),
	shape_lot(1, 2, 1, 2),
];
const SHAPE2: [ShapeLot; 8] = [
	shape_lot(0, 0, 0, 0),
	shape_lot(0, 1, 0, 1),
	shape_lot(1, 0, 1, 0),
	shape_lot(1, 1, 1, 1),
	shape_lot(0, 2, 0, 2),
	shape_lot(1, 2, 1, 2),
	shape_lot(0, 3, 0, 3),
	shape_lot(1, 3, 0, 3),
];
const SHAPE3: [ShapeLot; 6] = [
	shape_lot(0, 0, 0, 0),
	shape_lot(1, 0, 1, 0),
	shape_lot(0, 1, 0, 1),
	shape_lot(1, 1, 1, 1),
	shape_lot(2, 0, 2, 0),
	shape_lot(2, 1, 2, 1),
];
const SHAPE4: [ShapeLot; 8] = [
	shape_lot(0, 0, 0, 0),
	shape_lot(1, 0, 1, 0),
	shape_lot(2, 0, 2, 0),
	shape_lot(0, 1, 0, 1),
	shape_lot(0, 2, 0, 2),
	shape_lot(1, 2, 1, 2),
	shape_lot(2, 2, 2, 2),
	shape_lot(2, 1, 2, 1),
];
const SHAPE5: [ShapeLot; 8] = [
	shape_lot(0, 0, 0, 0),
	shape_lot(0, 1, 0, 1),
	shape_lot(1, 0, 1, 0),
	shape_lot(1, 1, 1, 1),
	shape_lot(2, 0, 2, 0),
	shape_lot(2, 1, 2, 1),
	shape_lot(3, 0, 3, 0),
	shape_lot(3, 1, 3, 1),
];

/// An empty plot's picture (or its shadow's) by the shape of its art. A
/// shape below 0 (an art of none, or a negative art's, which the layouts'
/// last lots give) reads the pictures before the plots, as the original's
/// subscript of its array of pointers does: the towers' storeys and
/// shadows, then the plots' pictures before their shadows.
fn plot(view: &CityView, shape: i32, shadows: bool) -> Option<SpriteRef> {
	let before = [
		view.low_tower_sprites.as_slice(),
		&view.high_tower_sprites,
		&view.low_tower_shadows,
		&view.high_tower_shadows,
		&view.plot_sprites,
		&view.plot_shadows,
	]
	.concat();
	let base = if shadows { 28 } else { 20 };
	before[(base + shape) as usize]
}

impl CityView {
	/// The roads to one road shape's lots from (row, column) (0x004139a0):
	/// from each lot that may have a road and stands on a lot of the plan,
	/// a route to the main road's nearest corner.
	pub fn road_to(cx: &mut UiCx<'_>, id: WindowId, shape: i32, row: i32, column: i32) {
		let lots: &[ShapeLot] = match shape {
			0 => &SHAPE0,
			1 => &SHAPE1,
			2 => &SHAPE2,
			3 => &SHAPE3,
			4 => &SHAPE4,
			5 => &SHAPE5,
			_ => return,
		};
		// The nearest road's corner, which the original writes into its
		// arguments' slots: the row into the column's, the column into the
		// row's.
		let mut road_row = column;
		let mut road_column = row;
		for l in lots {
			let (row_data, k) = (row + l.dr, column + l.dk);
			let ui = &mut *cx.ui;
			let v = ui.windows.part::<CityView>(id);
			// A corner past the grid's last is no road's (as in `route`).
			let at = (row * 18 + column + l.dr * 18 + l.dk) as u32 as usize;
			if v.roads.get(at).copied().unwrap_or(-1) == -1 {
				continue;
			}
			if lot(ui, v.layout, row + l.lot_dr, column + l.lot_dk) == CityView::EMPTY {
				continue;
			}
			if let Some((nearest_row, nearest_column)) = CityView::nearest_road(ui, v, row_data, k)
			{
				road_row = nearest_row;
				road_column = nearest_column;
			}
			view_mut(ui, id).route(row_data, k, road_row, road_column, -1, -1, false, false);
		}
	}

	/// A building or house on a lot (0x00414950): a tower's next storey, a
	/// house of its kind (1 to 12, or one at random), a building's empty
	/// plot by its art's shape, or the lot's building (the Longevity's on a
	/// road's end) with its shadow and, for the buildings the mouse finds,
	/// in the hit map.
	pub fn draw_building(
		cx: &mut UiCx<'_>,
		id: WindowId,
		row: i32,
		column: i32,
		what: i32,
		kind: u32,
	) {
		let city = city_of(view(cx.ui, id));
		// The lot's generator.
		let mut rng = seeded(lot_seed(cx.gs, city, row, column));
		let mut kind = kind;
		// The shape of the building's art, for an empty plot.
		let mut shape = 0;
		if what == CityView::EMPTY_PLOT {
			let at = view_lot(cx.ui, view(cx.ui, id), row, column);
			shape = shape_of_art(cx.ui, CityView::building_art(cx.gs, at));
		} else if what == CityView::HOUSE {
			// A kind of house from 1 to 12, or one at random.
			kind = if kind != 0 {
				kind - 1
			} else {
				rng.draw(0xc) as u32
			};
		} else if what != CityView::TOWER_LOW && what != CityView::TOWER_HIGH {
			// The Longevity's art stands where its lot is (a road's end); any
			// other building where its lot's layout has it.
			let longevity = view(cx.ui, id).building_of(cx.gs, 0x34);
			kind = if what == longevity {
				longevity
			} else {
				view_lot(cx.ui, view(cx.ui, id), row, column)
			} as u32;
		}
		// A lot past the grid's last row (a house that a building's
		// footprint spills onto below it) is not drawn, where the original
		// reads its place past the corners' tables.
		let at = (row * 18 + column) as u32 as usize;
		let (Some(&x), Some(&y)) = (
			cx.ui.aerial_view_corner_x.get(at),
			cx.ui.aerial_view_corner_y.get(at),
		) else {
			return;
		};
		let picture =
			|cx: &mut UiCx<'_>, shadow: Option<SpriteRef>, sprite: Option<SpriteRef>, at_y: i32| {
				if shadow.is_some() {
					draw_shadow(cx, id, shadow, x, at_y);
				}
				if sprite.is_some() {
					draw(cx, id, sprite, x, at_y);
				}
			};
		let era = view(cx.ui, id).era;
		match what {
			CityView::TOWER_LOW => {
				// The towers' storeys, the lower in the industrial and modern
				// eras, the upper in the modern, each picture in turn.
				if era == 3 {
					CityView::low_storey(cx, id, x, y - 0x6d);
				}
				return;
			}
			CityView::TOWER_HIGH => {
				if era == 2 {
					CityView::low_storey(cx, id, x, y - 0x6d);
				} else if era == 3 {
					let view_data = view(cx.ui, id);
					let next = view_data.high_towers_drawn as usize;
					let (shadow, sprite) = (
						view_data.high_tower_shadows[next],
						view_data.high_tower_sprites[next],
					);
					draw_shadow(cx, id, shadow, x, y - 0xda);
					draw(cx, id, sprite, x, y - 0xda);
					view_mut(cx.ui, id).high_towers_drawn += 1;
				}
				return;
			}
			CityView::HOUSE => {
				let k = (kind & 0xffff) as usize;
				let view_data = view(cx.ui, id);
				let (shadow, sprite) = (view_data.house_shadows[k], view_data.house_sprites[k]);
				picture(cx, shadow, sprite, y);
				return;
			}
			CityView::EMPTY_PLOT => {
				let view_data = view(cx.ui, id);
				let (shadow, sprite) =
					(plot(view_data, shape, true), plot(view_data, shape, false));
				picture(cx, shadow, sprite, y);
				return;
			}
			_ => {}
		}
		let b = kind as i32;
		// A building past the view's art slots has no picture, where the
		// original reads past them.
		let view_data = view(cx.ui, id);
		let shadow = view_data
			.building_shadows
			.get(kind as usize)
			.copied()
			.flatten();
		let sprite = view_data
			.building_sprites
			.get(kind as usize)
			.copied()
			.flatten();
		if shadow.is_some() {
			draw_shadow(cx, id, shadow, x, y);
		}
		if sprite.is_none() {
			civ3_core::process::debug_output(STR_BUILDING_FAILED_TO_DRAW);
			return;
		}
		draw(cx, id, sprite, x, y);
		// The mouse finds the buildings up to Battlefield Medicine's and from
		// the Internet's to the Commercial Dock's.
		let view_data = view(cx.ui, id);
		if b > view_data.building_of(cx.gs, 0x3f)
			&& (b < view_data.building_of(cx.gs, 0x4a) || b > view_data.building_of(cx.gs, 0x4d))
		{
			return;
		}
		draw_hit(cx, id, sprite, x, y, what);
	}

	/// The lower towers' next storey at (x, y), with its shadow.
	fn low_storey(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) {
		let view_data = view(cx.ui, id);
		let next = view_data.low_towers_drawn as usize;
		let (shadow, sprite) = (
			view_data.low_tower_shadows[next],
			view_data.low_tower_sprites[next],
		);
		draw_shadow(cx, id, shadow, x, y);
		draw(cx, id, sprite, x, y);
		view_mut(cx.ui, id).low_towers_drawn += 1;
	}

	/// A lot of houses (0x00412c20), at (row, column) by its chance and, by
	/// `spread` (1 to 5), on the lots around it that the houses spill onto,
	/// each by its own; where `roads`, the roads to those lots instead.
	/// Next to a tower's lots in the industrial and modern eras the houses
	/// always stand, and a tower's lot gets its roads.
	pub fn draw_houses(
		cx: &mut UiCx<'_>,
		id: WindowId,
		row: i32,
		column: i32,
		spread: i32,
		mut chance: f32,
		roads: bool,
	) {
		let city = city_of(view(cx.ui, id));
		let what = view_lot(cx.ui, view(cx.ui, id), row, column);
		if what == CityView::ROAD_MAIN || what == CityView::ROAD_END || what == CityView::ROAD_PIECE
		{
			return;
		}
		let modern = view(cx.ui, id).era >= 2;
		let tower = what == CityView::TOWER_LOW || what == CityView::TOWER_HIGH;
		if modern && roads && tower {
			CityView::road_to(cx, id, 0, row, column);
		}
		// Houses next to a tower's lots (below and to the right) always stand.
		if modern && !tower {
			const AROUND: [[i32; 2]; 8] = [
				[1, 0],
				[0, 1],
				[1, 1],
				[2, 0],
				[0, 2],
				[2, 1],
				[1, 2],
				[2, 2],
			];
			for d in AROUND {
				let next = view_lot(cx.ui, view(cx.ui, id), row + d[0], column + d[1]);
				if next == CityView::TOWER_LOW || next == CityView::TOWER_HIGH {
					chance = 2.0;
				}
			}
		}
		// A lot drawn: its road where the roads are planned, else its house.
		let house = |cx: &mut UiCx<'_>, r: i32, k: i32| {
			if roads {
				let mut rng = seeded(lot_seed(cx.gs, city, r, k));
				if likely(&mut rng) {
					CityView::road_to(cx, id, 0, r, k);
				}
			} else {
				CityView::draw_building(cx, id, r, k, CityView::HOUSE, 0);
			}
		};
		if view(cx.ui, id).lot_drawn(row, column, chance) {
			house(cx, row, column);
		}
		if spread < 1 {
			return;
		}
		// The lots it spills onto, each by its chance.
		let mut spread_rng = seeded(lot_seed(cx.gs, city, row, column));
		let spills: &[(i32, i32)] = match spread {
			1 => &[(0, 1)],
			2 => &[(0, 1), (0, 2)],
			3 => &[(1, 0)],
			4 => &[(0, 1), (1, 0), (1, 1)],
			5 => {
				if column <= 1 {
					return;
				}
				&[(1, 0), (2, 0)]
			}
			_ => return,
		};
		for &(dr, dk) in spills {
			let (r, k) = (row + dr, column + dk);
			let next = spread_rng.step() as f32;
			if view(cx.ui, id).lot_drawn(r, k, next) {
				house(cx, r, k);
			}
		}
	}

	/// The roads planned (0x00413620), from the top right's diagonal to the
	/// bottom left's, each from its top to its bottom, by the city's
	/// generator's chances: the houses' and towers' lots' roads, and those
	/// of the buildings the city has (by their art's shape), or of the
	/// houses in the footprint of one it lacks; but the aqueduct's and the
	/// harbour's.
	pub fn plan_roads(cx: &mut UiCx<'_>, id: WindowId) {
		let city = city_of(view(cx.ui, id));
		// The city's generator.
		let mut rng = seeded(city_seed(cx.gs, city));
		// From the top right's diagonal to the bottom left's: each from its
		// top to its bottom.
		for (row, column) in (0..29).flat_map(diagonal_lots) {
			let chance = rng.step() as f32;
			let what = view_lot(cx.ui, view(cx.ui, id), row, column);
			if what < 0 {
				if what == CityView::HOUSES
					|| what == CityView::TOWER_LOW
					|| what == CityView::TOWER_HIGH
				{
					CityView::draw_houses(cx, id, row, column, 0, chance, true);
				}
			} else if what != view(cx.ui, id).building_of(cx.gs, 8)
				&& what != view(cx.ui, id).building_of(cx.gs, 0x19)
			{
				// A building the city has gets its roads; one it lacks, its
				// footprint's houses.
				let shape = shape_of_art(cx.ui, CityView::building_art(cx.gs, what));
				let view_data = view(cx.ui, id);
				let has = if what == 0x4e {
					has_palace(cx.gs, view_data)
				} else {
					what < cx.gs.scenario.building_count
						&& sited(cx.gs, view_data, what)
						&& City::has_improvement(cx.gs, city, what, true)
				};
				if has {
					CityView::road_to(cx, id, shape, row, column);
				} else {
					CityView::draw_houses(cx, id, row, column, shape, chance, true);
				}
			}
		}
	}

	/// Whether the lot at (row, column) is drawn by `chance` (0x00415c10):
	/// always at 2; else where the chance over what is left of 1 after its
	/// distance from the plan's middle (row 9, column 7) by the plan's
	/// falloff, times 10, is over 9.
	pub fn lot_drawn(&self, row: i32, column: i32, chance: f32) -> bool {
		// Column rounded to float as the original stores it in its row's
		// slot.
		let left = f64::from(column as f32);
		if chance == 2.0 {
			return true;
		}
		// How fast the chance falls off away from the plan's middle (row 9,
		// column 7), by its size.
		let falloff = match self.layout {
			0 => f64::from(0.33f32),
			1 | 2 => f64::from(0.12f32),
			_ => f64::from(chance),
		};
		// The original's absolute value, which leaves INT_MIN as it is.
		let distance = |place: f64, middle: f64| ftol(place - middle).wrapping_abs();
		let across = distance(left, 7.0);
		let down = distance(f64::from(row), 9.0);
		let steps = f64::from(across) + f64::from(down);
		let weight = 1.0 - steps * falloff;
		let boost = if weight > 0.0 || weight.is_nan() {
			1.0 / weight
		} else {
			0.0
		};
		let value = (f64::from(chance) * boost) * 10.0;
		value > 9.0
	}

	/// The city drawn (0x004117d0): its landmarks and the ruins of those it
	/// built and lacks, then its lots in three passes from the back, the
	/// walls behind before the middle pass and the coastal fortress and the
	/// walls in front before the last, then the landmarks in front.
	/// The original calls this pass `CityView::doBigNastyFunkyDraw`.
	pub fn draw_city(cx: &mut UiCx<'_>, id: WindowId) {
		let city = city_of(view(cx.ui, id));
		// The city's generator.
		let mut rng = seeded(city_seed(cx.gs, city));
		// The original asks some things of the global view rather than of
		// this one (which is it, in the game): whether the city has a
		// building, and the city and its water for a building it lacks.
		let global = cx.ui.city_view.id;
		// The ruins of a landmark the city built but no longer has.
		let ruins = |cx: &mut UiCx<'_>, art: i32, x: i32, y: i32, which: usize| {
			let Some(view_data) = view(cx.ui, id)
				.art_of
				.iter()
				.position(|&taken| taken == art)
			else {
				return;
			};
			let b = view_data as i32;
			if cx.gs.cities[city].improvements_too.contains(b)
				&& !view(cx.ui, global).city_has(cx.gs, b)
			{
				let v = view(cx.ui, id);
				let (shadow, sprite) = (v.plot_shadows[which], v.plot_sprites[which]);
				draw_shadow(cx, id, shadow, x, y);
				draw(cx, id, sprite, x, y);
			}
		};
		let landmarks = |cx: &mut UiCx<'_>, arts: &[i32]| {
			for &art in arts {
				CityView::check_and_draw_full_page(cx, id, art);
			}
		};
		let small_ruins = CityView::SMALL_RUINS as usize;
		let large_ruins = CityView::LARGE_RUINS as usize;
		landmarks(cx, &[0x24, 0x35, 0x1e, 0x1b]);
		ruins(cx, 0x1b, 0, 0xdf, small_ruins);
		landmarks(cx, &[0x28, 0x3a, 0x3c, 0x18]);
		ruins(cx, 0x18, 0x2d5, 0xd8, small_ruins);
		landmarks(cx, &[0x21, 0x12]);
		ruins(cx, 0x12, 0x2c1, 0x119, small_ruins);
		landmarks(cx, &[0x4d]);
		let v = view_mut(cx.ui, id);
		v.low_towers_drawn = 0;
		v.high_towers_drawn = 0;
		for pass in 0..3 {
			if pass == 1 {
				CityView::check_and_draw_back_wall(cx, id);
			} else if pass == 2 {
				if view(cx.ui, id).has_art(cx.gs, ART_COASTAL_FORTRESS) {
					let v = view(cx.ui, id);
					let b = v.building_of(cx.gs, ART_COASTAL_FORTRESS);
					let (shadow, fortress) = (v.building_shadows[7], v.pieces[piece::FORTRESS]);
					draw_shadow(cx, id, shadow, 0x31f, 0x16d);
					draw_direct(cx, id, fortress, 0x31f, 0x16d);
					draw_hit(cx, id, fortress, 0x31f, 0x16d, b);
				}
				CityView::check_and_draw_front_wall(cx, id);
			}
			for diagonal in 0..29 {
				for (row, column) in diagonal_lots(diagonal) {
					let layer = lot_layer(cx.ui, row, column);
					let at = (row * CityView::COLUMNS + column) as usize;
					// A lot of the pass, or a building of the back layer that
					// the city has, in the middle pass.
					if layer != pass {
						let what = view_lot(cx.ui, view(cx.ui, id), row, column);
						if what < 0 {
							continue;
						}
						if what == 0x4e {
							if !has_palace(cx.gs, view(cx.ui, id)) {
								continue;
							}
						} else if what >= cx.gs.scenario.building_count
							|| !sited(cx.gs, view(cx.ui, id), what)
							|| !City::has_improvement(cx.gs, city, what, true)
						{
							continue;
						}
						if layer != 3 || pass != 1 {
							continue;
						}
					}
					// A lot whose picture was chosen before (never: nothing
					// sets one): a house of its kind, or its own building.
					let chosen = view(cx.ui, id).lot_override[at];
					if chosen != CityView::EMPTY {
						if chosen < 0 {
							CityView::draw_building(
								cx,
								id,
								row,
								column,
								CityView::HOUSE,
								(-chosen) as u32,
							);
						} else {
							let what = view_lot(cx.ui, view(cx.ui, id), row, column);
							CityView::draw_building(cx, id, row, column, what, 0);
						}
						continue;
					}
					let chance = rng.step() as f32;
					let what = view_lot(cx.ui, view(cx.ui, id), row, column);
					let listed = what < cx.gs.scenario.building_count;
					if what == CityView::ROAD_END {
						// The Longevity's art stands on the main road's end.
						if view(cx.ui, id).has_art(cx.gs, 0x34) {
							let longevity = view(cx.ui, id).building_of(cx.gs, 0x34);
							CityView::draw_building(cx, id, row, column, longevity, 0);
						}
					} else if what < 0 {
						if what == CityView::HOUSES {
							CityView::draw_houses(cx, id, row, column, 0, chance, false);
						} else if what == CityView::TOWER_LOW || what == CityView::TOWER_HIGH {
							CityView::draw_building(cx, id, row, column, what, 0);
						} else if what == CityView::PARK && row >= 2 {
							// Wall Street, where the lot above the park has it.
							let above = view_lot(cx.ui, view(cx.ui, id), row - 1, column);
							if above == view(cx.ui, id).building_of(cx.gs, 0x3b) {
								CityView::draw_building(cx, id, row - 1, column, above, 0);
							}
						}
					} else {
						if what == view(cx.ui, id).building_of(cx.gs, 8) {
							CityView::check_and_draw_full_page(cx, id, 8);
							ruins(cx, 8, -0x3e, 0x1ab, small_ruins);
						} else if what == view(cx.ui, id).building_of(cx.gs, ART_HARBOR) {
							CityView::check_and_draw_full_page(cx, id, ART_HARBOR);
						} else if listed {
							let v = view(cx.ui, id);
							let has = if what == 0x4e {
								has_palace(cx.gs, v)
							} else {
								what < cx.gs.scenario.building_count
									&& sited(cx.gs, v, what)
									&& City::has_improvement(cx.gs, city, what, true)
							};
							if has {
								CityView::draw_building(cx, id, row, column, what, 0);
							} else {
								// Built but lacking (obsolete): an empty plot,
								// unless the global view's city has it after
								// all; never built: its footprint's houses.
								let houses = if what != -1
									&& cx.gs.cities[city].improvements_too.contains(what)
								{
									let g = view(cx.ui, global);
									let global_city = city_of(g);
									if what == 0x4e {
										has_palace(cx.gs, g)
									} else {
										what < cx.gs.scenario.building_count
											&& (scenario::building(cx.gs, what).flags
												& Building::MUST_BE_NEAR_RIVER
												== 0
												|| g.water != CityView::INLAND)
											&& City::has_improvement(cx.gs, global_city, what, true)
									}
								} else {
									true
								};
								if houses {
									let shape =
										shape_of_art(cx.ui, CityView::building_art(cx.gs, what));
									CityView::draw_houses(
										cx, id, row, column, shape, chance, false,
									);
								} else {
									CityView::draw_building(
										cx,
										id,
										row,
										column,
										CityView::EMPTY_PLOT,
										0,
									);
								}
							}
						}
						// The United Nations' lot draws the harbour too, where
						// the city has both arts.
						let v = view(cx.ui, id);
						if what == v.building_of(cx.gs, 0x31)
							&& v.has_art(cx.gs, 0x31)
							&& v.has_art(cx.gs, ART_HARBOR)
						{
							CityView::check_and_draw_full_page(cx, id, ART_HARBOR);
						}
					}
				}
			}
		}
		landmarks(cx, &[0x1a]);
		ruins(cx, 0x1a, 0x3b1, 0x216, large_ruins);
		landmarks(cx, &[0x20, 0x1f, 0x2d, 0x11]);
		ruins(cx, 0x11, 0x293, 0x2a7, small_ruins);
		landmarks(cx, &[0x2f, 0x23, 0x3d]);
	}
}

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn art_keys() {
		assert_eq!(aerial_view_art_key(0), b"BLDG_Palace");
		assert_eq!(aerial_view_art_key(0x4e), b"BLDG_Palace");
		assert_eq!(aerial_view_art_key(1), b"BLDG_Barracks");
		assert_eq!(aerial_view_art_key(0x1d), b"BLDG_Empty");
		assert_eq!(aerial_view_art_key(0x4d), b"BLDG_Commercial_Dock");
		assert_eq!(aerial_view_art_key(-1), b"BLDG_Empty");
		assert_eq!(aerial_view_art_key(0x4f), b"BLDG_Empty");
	}
}
