//! The world's turn: the plague and each city's turn of it, the volcanoes
//! and global warming, and the resources that run out every fifth turn,
//! which perform_interturn runs after the players' production phases; and
//! the barbarians' new camps.
//!
//! The calls keep the original depths below any locals whose addresses are
//! passed.

use civ3_base::x86::{bit, checked_div, checked_rem};
use civ3_engine::graphics::snippets::text_param_string;
use civ3_engine::unit_art::UnitArt;

use crate::biq::resource::Resource;
use crate::biq::unit_type::UnitType;
use crate::city::{City, CityRef};
use crate::engine::dataio::BlockOwner;
use crate::game::Date;
use crate::interface::{Popup, PopupEnd, PopupKind};
use crate::map::map::{city_at, neighbor_offset};
use crate::map::map_queries::nearest_city;
use crate::map::occupancy::combat_occupier_at;
use crate::map::{Map, Tile, TileRef};
use crate::net::multiplayer::is_multiplayer;
use crate::player::Player;
use crate::player::player_names::leader_title;
use crate::state::{Cx, GameState, TilePlace, find_city, map, scenario, units};
use crate::tile::MapBuilding;
use crate::unit::Unit;

mod source_literals {
	civ3_base::string!(pub str_global_warming = b"GLOBALWARMING");
	civ3_base::string!(pub str_global_warming_forest_jungle = b"GLOBALWARMING_FOREST_JUNGLE");
	civ3_base::string!(pub str_good_appeared = b"GOODAPPEARED");
	civ3_base::string!(pub str_good_disappeared = b"GOODDISAPPEARED");
	civ3_base::string!(pub str_plague_kill = b"PLAGUE_KILL");
	civ3_base::string!(pub str_resource_upkeep = b"performing resource upkeep...\n");
	civ3_base::string!(pub str_summary_plague = b"SUMMARY_PLAGUE");
	civ3_base::string!(pub str_verbose_plague = b"VERBOSE_PLAGUE");
	civ3_base::string!(pub str_vlc_active = b"VLC_ACTIVE");
	civ3_base::string!(pub str_vlc_erupts = b"VLC_ERUPTS");
	civ3_base::string!(pub str_vlc_kills_city = b"VLC_KILLS_CITY");
	civ3_base::string!(pub str_vlc_kills_unit = b"VLC_KILLS_UNIT");
}
use source_literals::*;

const none: u32 = 0xFFFF_FFFF;

// The plague's draws: of its start around the earliest, of a city's
// catching it, of each unit's death and of a citizen's; the most of a
// city's losses that add to the last two, and the largest city size that
// counts.
const start_draw: u32 = 100;
const catch_draw: u32 = 0x400;
const unit_draw: u32 = 0x800;
const citizen_draw: u32 = 0x6e8;
const most_losses: i32 = 20;
const most_size: i32 = 12;
// The tech that cuts a city's chance of the plague to an eighth [guess:
// Medicine].
const plague_tech: i32 = 8;
// A city's animation of the plague.
const plague_animation: i32 = 0xb;
const animation_random_start: bool = true;
const animation_unread: u32 = 5;
// The resources' upkeep's turns, and the GOOD types that can run out
// (luxuries and strategic ones) and that move elsewhere (strategic ones).
const upkeep_turns: i32 = 5;
const good_luxury: i32 = Resource::luxury;
const good_strategic: i32 = Resource::strategic;
// A volcano's terrain, its stages (Tile's unknown_34: 1 to 3 smoking, 4
// erupting), the effects of smoke and lava, the most years that count
// toward an eruption, the eruption's lava tiles and the chances of a lava
// flow to a neighbour, more beside another; the neighbours. The effects
// start at a random frame, and their last argument (5), unread.
const volcano: i32 = 10;
const erupting: i32 = 4;
const smoke_effect: i32 = 9;
const lava_effect: i32 = 0xa;
const most_years: i32 = 50;
const effect_random_start: u8 = 1;
const effect_unread: i32 = 5;
const lava_tiles: u32 = 3;
const stage_draw: u32 = 4;
const lava_draw: u32 = 100;
const lava_chance: i32 = 15;
const lava_beside_lava: i32 = 25;
const neighbours: i32 = 9;
// Global warming: the terrains it changes (below the count's 0xb), those
// below 4 told as a change of terrain [guess: the terrain kinds], and the
// tile flags it clears [guess: irrigation and mines].
const terrain_count: i32 = 0xb;
const told_as_change: i32 = 4;
const warming_flags: u32 = 0xc;
// A barbarian camp: the tiles around it that must hold no unit, its
// overlay, the tribes of a culture group, the tribe of none, and the units
// it starts with.
const camp_tiles_around: u32 = 0x19;
const camp_overlay: u32 = 0x80;
const tribes_per_group: u32 = 15;
const no_tribe: i32 = 0x4b;
const camp_units: i32 = 2;

fn draw(gs: &mut GameState, limit: u32) -> i32 {
	gs.game.random.draw(limit) & 0xFFFF
}

/// A year, as the plague counts them: 0 is 1.
fn year_of(y: i32) -> i32 {
	if y != 0 { y } else { 1 }
}

/// The game's cities in id order, each as the walk reaches it.
fn each_city(cx: &mut Cx<'_>, mut f: impl FnMut(&mut Cx<'_>, CityRef)) {
	let mut i = 0;
	while i <= cx.gs.city_list.last {
		if let Some(city) = find_city(cx.gs, i) {
			f(cx, city);
		}
		i += 1;
	}
}

/// The tile at a place, as the original inlines map::tile and tile_at's
/// index: the dummy tile off the array.
fn tile_inline(gs: &GameState, x: i32, y: i32) -> TileRef {
	let map = &gs.scenario.map;
	let index = map.tile_index(x, y) as u32;
	map.tile(gs, index as i32)
}

/// A map index's place, as the original inlines the map's index_to_xy.
fn place_of(map: &Map, t: i32, function: &str) -> (i32, i32) {
	let half = map.width >> 1;
	let y = checked_div(t, half, function);
	let x = (y & 1) + checked_rem(t, half, function) * 2;
	(x, y)
}

fn text_param(cx: &mut Cx<'_>, i: u32, text: &[u8]) {
	text_param_string(cx.es, i, text, none as i32, none as i32);
}

fn map_message(cx: &mut Cx<'_>, x: i32, y: i32, key: &[u8]) {
	cx.ui.map_message(cx.gs, cx.es, x, y, key, 1);
}

fn screen_id(cx: &Cx<'_>) -> i32 {
	cx.gs.players[cx.ui.screen_player() as usize].id
}

fn release_animation(cx: &mut Cx<'_>, city: CityRef) {
	UnitArt::release_animation(cx.es, &mut cx.gs.cities[city].animation);
	cx.gs.cities[city].animation_id = 0;
}

impl City {
	/// Its turn of the plague (`depth` 0xc, and 0x10 where a register more
	/// is saved; the original's frame is 0x14 there): its catching it at the
	/// chance's draw; then where it has it, each unit on its tile at a draw
	/// of 0x800 below the strength and five of each of its losses (at most
	/// 20) dies, a land unit only and not of the immune ability [guess], and
	/// a citizen at a draw of 0x6e8 below the same; the city screen that the
	/// plague asked for, and its animation. The stack walk's next slot is a
	/// local 4 below the entry esp.
	pub fn plague_turn(cx: &mut Cx<'_>, city: CityRef) {
		let mut stack_storage = 0i32;
		let mut stack = units::Stack {
			next: &mut stack_storage,
		};
		let c = &cx.gs.cities[city];
		let n = c.population.size.min(most_size);
		let owner = i32::from(c.owner);
		let capital = cx.gs.players[owner as usize].capital;
		let mut connected = false;
		if capital != -1 {
			let cap = cx.gs.city_list.object(capital);
			connected = cx.gs.trade_net.connected(cx.gs, Some(city), cap, owner);
		}
		let k = if connected { n * 10 } else { n * 5 };
		let v = cx.gs.cities[city].tile_yields[2];
		let mut chance = v + k + v * 4;
		if City::size_level(cx.gs, city) <= 0 && City::bombard_defence(cx.gs, city) > 0 {
			chance += n * 4;
		}
		let r = draw(cx.gs, catch_draw);
		let power = cx.gs.scenario.game_setup.plague_strength;
		chance = (power * chance) / 100 + chance / 2;
		if Player::has_tech(cx.gs, owner, plague_tech) {
			chance /= 8;
		}
		if cx.gs.cities[city].ctpg.infected == 0 && r < chance {
			City::catch_plague(cx, city);
		}
		if cx.gs.cities[city].ctpg.infected != 0 {
			let (x, y) = (
				i32::from(cx.gs.cities[city].x),
				i32::from(cx.gs.cities[city].y),
			);
			let deadly = |gs: &GameState| {
				let losses = gs.cities[city].ctpg.losses.min(most_losses);
				power + losses * 5
			};
			if cx.gs.scenario.map.in_bounds(x, y) {
				let mut slot = stack.first(cx.gs, map::tile_at(cx.gs, x, y));
				while slot != -1 {
					let deadly_now = deadly(cx.gs);
					if draw(cx.gs, unit_draw) < deadly_now
						&& let Some(u) = cx.gs.unit_list.object(slot)
					{
						let r#type = cx.gs.units[u].r#type;
						if scenario::unit_type(cx.gs, r#type).unit_class == UnitType::land
							&& !Unit::has_ability(cx.gs, u, UnitType::king as i32)
						{
							if cx.gs.units[u].owner == cx.ui.screen_player() {
								let name = if cx.gs.units[u].name[0] != 0 {
									cx.gs.units[u].name.view().to_vec()
								} else {
									scenario::unit_type(cx.gs, r#type).name.view().to_vec()
								};
								text_param(cx, 0, &name);
								let plague = cx.gs.scenario.game_setup.plague_name.view().to_vec();
								text_param(cx, 1, &plague);
								map_message(cx, x, y, str_plague_kill.get());
							}
							Unit::despawn(cx, u, 0, false, false, false, false, false, false);
							cx.gs.cities[city].ctpg.losses += 1;
						}
					}
					slot = stack.after(cx.gs);
				}
			}
			let r2 = draw(cx.gs, citizen_draw);
			if cx.gs.cities[city].population.size > 1 && r2 < deadly(cx.gs) {
				City::remove_population(cx, city, 1, -1, false);
				if i32::from(cx.gs.cities[city].owner) == cx.ui.screen_player() {
					let name = cx.gs.cities[city].name.view().to_vec();
					text_param(cx, 0, &name);
					let plague = cx.gs.scenario.game_setup.plague_name.view().to_vec();
					text_param(cx, 1, &plague);
					let (cx_x, cx_y) = (
						i32::from(cx.gs.cities[city].x),
						i32::from(cx.gs.cities[city].y),
					);
					map_message(cx, cx_x, cx_y, str_summary_plague.get());
				}
			}
		}
		if cx.gs.zoom_to_city != 0 {
			cx.ui.open_city(cx.gs, cx.es, city, 0);
			cx.gs.zoom_to_city = 0;
		}
		if cx.gs.cities[city].ctpg.infected != 0 {
			if cx.gs.cities[city].animation_id != 0 {
				release_animation(cx, city);
			}
			let (x, y) = (
				i32::from(cx.gs.cities[city].x),
				i32::from(cx.gs.cities[city].y),
			);
			let t = map::tile_at(cx.gs, x, y);
			let id = screen_id(cx);
			if cx.gs.tiles[t].explored & bit(id) != 0 {
				City::animation_setup(
					cx,
					city,
					plague_animation,
					animation_random_start,
					animation_unread,
				);
			}
		} else if cx.gs.cities[city].animation_id == plague_animation {
			release_animation(cx, city);
		}
	}

	/// The plague's end in it: its infection and losses cleared, and its
	/// animation of the plague released.
	pub fn plague_end(cx: &mut Cx<'_>, city: CityRef) {
		let plague = &mut cx.gs.cities[city].ctpg;
		plague.infected = 0;
		plague.losses = 0;
		if cx.gs.cities[city].animation_id == plague_animation {
			release_animation(cx, city);
		}
	}

	/// The plague caught: a city free of it takes the year of a new date of
	/// the turn (1 for the year 0) and becomes infected, its losses one
	/// more, and a citizen lost where it has more than one; the screen
	/// player's city told: by a summary where the player has seen the
	/// plague's popup, else (not in a network game) by the popup
	/// VERBOSE_PLAGUE, after which the player has. The date and the popup are
	/// the original's locals, 0x2730 and 0x26c0 below the entry esp.
	pub fn catch_plague(cx: &mut Cx<'_>, city: CityRef) {
		if cx.gs.cities[city].ctpg.infected == 0 {
			let turn = cx.gs.game.turn;
			let mut d = Date::new(cx.gs, BlockOwner::Frame, 0);
			d.set_turn(cx.gs, turn);
			cx.gs.cities[city].ctpg.year = if d.year == 0 { 1 } else { d.year };
		}
		let plague = &mut cx.gs.cities[city].ctpg;
		plague.infected = 1;
		plague.losses += 1;
		if cx.gs.cities[city].population.size > 1 {
			City::remove_population(cx, city, 1, -1, false);
		}
		let owner = i32::from(cx.gs.cities[city].owner);
		if owner != cx.ui.screen_player() {
			return;
		}
		let name = cx.gs.cities[city].name.view().to_vec();
		let plague_name = cx.gs.scenario.game_setup.plague_name.view().to_vec();
		if cx.gs.players[owner as usize].flags & Player::plague_popup_shown != 0 {
			text_param(cx, 0, &name);
			text_param(cx, 1, &plague_name);
			let (x, y) = (
				i32::from(cx.gs.cities[city].x),
				i32::from(cx.gs.cities[city].y),
			);
			map_message(cx, x, y, str_summary_plague.get());
			return;
		}
		if is_multiplayer(cx.gs) {
			cx.gs.players[owner as usize].flags |= Player::plague_popup_shown;
			return;
		}
		text_param(cx, 0, &name);
		let gender = Player::leader_gender(cx.gs, owner);
		let government = cx.gs.players[owner as usize].government;
		// Below the text's parameters' two -1s, which the original pushes first.
		let title = leader_title(cx, government, gender).to_vec();
		text_param(cx, 1, &title);
		text_param(cx, 2, &plague_name);
		cx.es.temp_str[0] = 0;
		cx.es.temp_str.assign(str_verbose_plague.get());
		let mut popup = Popup::new(cx, PopupKind::own);
		let key = cx.es.temp_str.view().to_vec();
		popup.text(cx, &key, -1, None, 0);
		if popup.show(cx) != 0 {
			cx.gs.zoom_to_city = 1;
		}
		cx.gs.players[owner as usize].flags |= Player::plague_popup_shown;
		popup.end(cx, PopupEnd::destruct);
		popup.release(cx);
	}
}

/// The plague, outside a network game where the scenario permits it and
/// fewer than its most have come and gone. Its start is drawn once around
/// the earliest, by the variation × the grace period [sic] in hundredths;
/// it comes in the year of it, or later where the last turn's year was
/// before it (a turn of several years), for its duration, each city having
/// its turn of it; then its end in each, and the next start drawn as much
/// around the grace period after this year. The years are its dates' (0 is
/// 1). Its date of now is a local below the entry esp.
pub fn plague(cx: &mut Cx<'_>) {
	let setup = &cx.gs.scenario.game_setup;
	if is_multiplayer(cx.gs) || setup.permit_plagues == 0 {
		return;
	}
	if cx.gs.game.plague.occurrences >= setup.plague_max_occurrences {
		return;
	}
	let turn = cx.gs.game.turn;
	let mut now = Date::new(cx.gs, BlockOwner::Frame, 0);
	now.set_turn(cx.gs, turn);
	let spread = |gs: &mut GameState| {
		let setup = &gs.scenario.game_setup;
		let s = (setup.plague_variation * setup.plague_grace_period) / 100;
		let d = draw(gs, start_draw);
		(s * d) / 100 - s / 2
	};
	if cx.gs.scenario.game_setup.unknown_1b90 == -1 {
		let variation = cx.gs.scenario.game_setup.plague_variation as u32;
		cx.gs.scenario.game_setup.unknown_1b90 = draw(cx.gs, variation);
		let start = cx.gs.scenario.game_setup.plague_earliest_start + spread(cx.gs);
		if start > year_of(now.year) {
			cx.gs.scenario.game_setup.plague_earliest_start = start;
		}
	}
	let last = year_of(cx.gs.game.plague.checked.year);
	let mut checked = cx.gs.game.plague.checked.clone();
	checked.set_turn(cx.gs, cx.gs.game.turn);
	cx.gs.game.plague.checked = checked;
	let year = year_of(now.year);
	let start = cx.gs.scenario.game_setup.plague_earliest_start;
	let turns = |cx: &mut Cx<'_>| each_city(cx, City::plague_turn);
	if year < start {
		// Not yet.
	} else if year == start || last < start {
		let mut began = cx.gs.game.plague.start.clone();
		began.set_turn(cx.gs, cx.gs.game.turn);
		cx.gs.game.plague.start = began;
		turns(cx);
	} else if year_of(cx.gs.game.plague.start.year) + cx.gs.scenario.game_setup.plague_duration
		> year
	{
		turns(cx);
	} else {
		each_city(cx, City::plague_end);
		cx.gs.game.plague.occurrences += 1;
		if cx.gs.game.plague.occurrences < cx.gs.scenario.game_setup.plague_max_occurrences {
			let grace = cx.gs.scenario.game_setup.plague_grace_period;
			cx.gs.scenario.game_setup.plague_earliest_start =
				spread(cx.gs) + year_of(now.year) + grace;
		}
	}
}

/// Every fifth turn, a luxury or strategic resource on a tile that its
/// owner (a colony's, else the territory's) works [guess: the 0x6e words]
/// and whose tech it knows runs out at a draw of 1 in the GOOD's chance. A
/// resource past the GOOD records, or an owner past the 32 players (an
/// edited save's tile, territory or colony), runs out nowhere, where the
/// original reads past the records or the players.
pub fn resource_upkeep(cx: &mut Cx<'_>) {
	if checked_rem(cx.gs.game.turn, upkeep_turns, "world_resource_upkeep") != 0 {
		return;
	}
	civ3_core::process::debug_output(str_resource_upkeep.get());
	let mut t = 0;
	while t < i32::from(cx.gs.scenario.map.tile_count) {
		let at = t;
		t += 1;
		let (x, y) = place_of(&cx.gs.scenario.map, at, "world_resource_upkeep");
		let tile = map::tile_at(cx.gs, x, y);
		let g = cx.gs.tiles[tile].get_resource();
		if g == -1 {
			continue;
		}
		if g < 0 || g >= cx.gs.scenario.resource_count {
			continue;
		}
		let r = scenario::resource(cx.gs, g);
		if r.r#type != good_luxury && r.r#type != good_strategic {
			continue;
		}
		let required_tech = r.required_tech;
		let owner;
		if cx.gs.tiles[tile].has_colony() {
			owner = cx.gs.tiles[tile].building_owner(cx.gs);
			if owner == -1 {
				continue;
			}
		} else {
			owner = i32::from(cx.gs.tiles[tile].get_territory());
			if owner == 0 {
				continue;
			}
		}
		if owner as u32 >= Player::count {
			continue;
		}
		if !Player::has_tech(cx.gs, owner, required_tech) {
			continue;
		}
		if cx.gs.tiles[tile].connected_city[owner as usize] as u16 == 0xFFFF {
			continue;
		}
		let chance = scenario::resource(cx.gs, g).disappearance_probability;
		if chance == 0 || draw(cx.gs, chance as u32) != 0 {
			continue;
		}
		let tell = owner == cx.ui.screen_player();
		Map::resource_runs_out(
			cx,
			(x as u32 & 0xFFFF) as i32,
			(y as u32 & 0xFFFF) as i32,
			tell,
		);
	}
}

/// Lava over (x, y): its roads, railroads, mines, irrigation, fortress,
/// barricade and airbase, outpost and radar tower gone, pollution on land,
/// a city on it razed and the units on it lost, each told to the screen
/// player where it is theirs or they see the city, the units once.
pub fn volcano_lava(cx: &mut Cx<'_>, x: i32, y: i32) {
	let mut next = 0i32;
	let tile = |cx: &Cx<'_>| map::tile_at(cx.gs, x, y);
	let clear = |cx: &mut Cx<'_>, bits: u32| {
		let t = tile(cx);
		Tile::clear_flags(cx, t, Tile::overlays as i32, bits, x, y);
	};
	let t = tile(cx);
	if cx.gs.tiles[t].has_railroad(cx.gs, 0) != 0 {
		clear(cx, Tile::railroad);
	}
	let t = tile(cx);
	let tracks = Tile::road | Tile::railroad | Tile::mine | Tile::irrigation;
	if cx.gs.tiles[t].get_overlays(0) & tracks != 0 {
		clear(cx, tracks);
	}
	let t = tile(cx);
	if cx.gs.tiles[t].has_airfield(0) != 0 {
		let id = cx.gs.tiles[t].get_building();
		if let Some(b) = cx.gs.airbase_list.object(i32::from(id)) {
			MapBuilding::remove_airbase(cx, b, true);
		}
	}
	let t = tile(cx);
	if cx.gs.tiles[t].has_outpost(0) != 0 {
		Map::remove_outpost(cx, x, y);
	}
	let t = tile(cx);
	if cx.gs.tiles[t].has_radar(0) != 0 {
		Map::remove_radar_tower(cx, x, y);
	}
	clear(
		cx,
		Tile::road
			| Tile::railroad
			| Tile::mine
			| Tile::irrigation
			| Tile::fortress
			| Tile::barricade
			| Tile::airfield
			| Tile::radar
			| Tile::outpost,
	);
	let t = tile(cx);
	if cx.gs.tiles[t].is_water() != 0 {
		return;
	}
	Tile::set_flags(cx, t, Tile::overlays as i32, Tile::pollution, x, y);
	if let Some(city) = city_at(cx.gs, x, y) {
		let id = screen_id(cx);
		let t = tile(cx);
		if cx.gs.tiles[t].explored & bit(id) != 0 {
			let name = cx.gs.cities[city].name.view().to_vec();
			text_param(cx, 0, &name);
			map_message(cx, x, y, str_vlc_kills_city.get());
		}
		let owner = i32::from(cx.gs.cities[city].owner);
		City::raze(cx, city, owner, false);
	}
	// Whether the screen player was told of a unit lost, a byte the
	// original keeps in the `y` argument's slot, which its caller's frame
	// holds.
	let mut told = false;
	let m = &cx.gs.scenario.map;
	if !(x >= 0 && x < m.width && y >= 0 && y < m.height) {
		return;
	}
	// The units on it, by tile_units_get, then the walk inlined.
	let t = tile(cx);
	let first = cx.gs.tiles[t].get_unit();
	let mut id = cx.gs.tile_units.get(first, &mut next);
	while id != -1 {
		if let Some(u) = cx.gs.unit_list.object(id) {
			if !told && cx.gs.units[u].owner == cx.ui.screen_player() {
				map_message(cx, x, y, str_vlc_kills_unit.get());
				told = true;
			}
			Unit::despawn(cx, u, 0, false, false, false, false, false, true);
		}
		let slot = next;
		let list = &cx.gs.tile_units;
		match list.slots.as_ref() {
			Some(slots) if slot >= 0 && slot <= list.last => {
				let s = slots[slot as usize];
				next = s.next;
				id = s.unit;
			}
			_ => {
				next = -1;
				id = list.no_unit;
			}
		}
	}
}

/// The volcanoes and global warming. Outside a network game, the years
/// since the game's date of the last volcanoes' turn (at most 50) give each
/// volcano its chance: a dormant one starts smoking at a draw of the GAME's
/// eruption period below them (1 to 4 stages), a smoking one goes on, the
/// fourth erupts, its lava flowing to up to three neighbours (likelier
/// beside a flow already), and the game's date becomes now's. Then the
/// world's pollution (its cities' and the game's 0x40 squared) sets the
/// warming level against its tiles, and as many times as a tenth of it
/// (and one), at a draw of the tiles below it, a random land tile turns to
/// the terrain it warms to, told where the person sees it. Now's date, the
/// lava's neighbours' offsets and a value for the lava's vector are locals
/// below the entry esp, at the original's places.
pub fn climate(cx: &mut Cx<'_>) {
	let (mut dx, mut dy) = (0i32, 0i32);
	let (mut dx2, mut dy2) = (0i32, 0i32);
	let fill = TilePlace::default();
	if !is_multiplayer(cx.gs) {
		let turn = cx.gs.game.turn;
		let mut now = Date::new(cx.gs, BlockOwner::Frame, 0);
		now.set_turn(cx.gs, turn);
		if cx.gs.game.date.unit != now.unit {
			let (owner, at) = crate::game::DateAt::game.place();
			let mut last = cx.gs.game.date.clone();
			last.reset_to_start(cx.gs, owner, at);
			cx.gs.game.date = last;
		}
		let mut years = year_of(now.year) - year_of(cx.gs.game.date.year);
		if years > 1 {
			if years > most_years {
				years = most_years;
			}
			let wrapped = |gs: &GameState, x: i32, y: i32, ox: i32, oy: i32| {
				let m = &gs.scenario.map;
				(m.wrap_x(ox + x), m.wrap_y(oy + y))
			};
			let seen = |cx: &Cx<'_>, x: i32, y: i32| {
				let id = screen_id(cx);
				cx.gs.tiles[map::tile_at(cx.gs, x, y)].explored & bit(id) != 0
			};
			let mut t = 0;
			while t < i32::from(cx.gs.scenario.map.tile_count) {
				let at = t;
				t += 1;
				let (x, y) = place_of(&cx.gs.scenario.map, at, "world_climate");
				let x = (x as u32 & 0xFFFF) as i32;
				let y = (y as u32 & 0xFFFF) as i32;
				let tile = map::tile_at(cx.gs, x, y);
				if cx.gs.tiles[tile].terrain_type() != volcano {
					continue;
				}
				let stage = cx.gs.tiles[tile].get_unknown_34();
				if stage <= 0 || stage > erupting {
					let period = cx.gs.scenario.game_setup.eruption_period as u32;
					let r = draw(cx.gs, period);
					if r >= years {
						cx.gs.tiles[tile].set_unknown_34(0);
						Tile::stop_effect(cx, tile);
						continue;
					}
					let s = draw(cx.gs, stage_draw);
					cx.gs.tiles[tile].set_unknown_34(s + 1);
					if s >= 3 {
						continue;
					}
					Tile::start_effect(
						cx,
						tile,
						smoke_effect,
						x,
						y,
						effect_random_start,
						effect_unread,
					);
					if seen(cx, x, y) {
						map_message(cx, x, y, str_vlc_active.get());
					}
				} else if stage < erupting {
					if cx.gs.tiles[tile].effect.is_none() {
						Tile::start_effect(
							cx,
							tile,
							smoke_effect,
							x,
							y,
							effect_random_start,
							effect_unread,
						);
					}
					cx.gs.tiles[tile].set_unknown_34(stage + 1);
				} else {
					let lava = &mut cx.gs.lava;
					lava.resize(lava_tiles as usize, fill);
					// Each flow cleared through the vector's checked
					// subscript, its y then its x.
					for flow in lava.iter_mut().take(lava_tiles as usize) {
						flow.y = -1;
						flow.x = -1;
					}
					if seen(cx, x, y) {
						map_message(cx, x, y, str_vlc_erupts.get());
					}
					cx.gs.tiles[tile].set_unknown_34(0);
					Tile::start_effect(
						cx,
						tile,
						lava_effect,
						x,
						y,
						effect_random_start,
						effect_unread,
					);
					let mut flows: u32 = 0;
					let mut k = 1;
					while k < neighbours && flows < lava_tiles {
						let n = k;
						k += 1;
						neighbor_offset(n, &mut dx, &mut dy);
						let (nx, ny) = wrapped(cx.gs, x, y, dx, dy);
						let m = &cx.gs.scenario.map;
						if nx < 0 || nx >= m.width || ny < 0 || ny >= m.height {
							continue;
						}
						let mut chance = lava_chance;
						for j in 1..neighbours {
							neighbor_offset(j, &mut dx2, &mut dy2);
							let (ax, ay) = wrapped(cx.gs, nx, ny, dx2, dy2);
							if !cx.gs.scenario.map.in_bounds(ax, ay) {
								continue;
							}
							let beside = cx.gs.lava.iter().any(|flow| ax == flow.x && ay == flow.y);
							if beside {
								chance = lava_beside_lava;
								break;
							}
						}
						if draw(cx.gs, lava_draw) >= chance {
							continue;
						}
						cx.gs.lava[flows as usize] = TilePlace { x: nx, y: ny };
						volcano_lava(cx, nx, ny);
						flows += 1;
					}
					volcano_lava(cx, x, y);
				}
			}
		}
		if years > 1 || years < 0 {
			let last = &mut cx.gs.game.date;
			last.io.assign(&now.io);
			last.text = now.text;
			last.unit = now.unit;
			last.month = now.month;
			last.week = now.week;
			last.year = now.year;
			last.unknown_6c = now.unknown_6c;
		}
	}
	let mut pollution = 0;
	each_city(cx, |cx, city| {
		pollution += City::total_pollution(cx.gs, city)
	});
	pollution += cx.gs.game.nuclear_events * cx.gs.game.nuclear_events;
	let tiles = i32::from(cx.gs.scenario.map.tile_count);
	cx.gs.game.warming_level = if pollution > tiles >> 1 {
		3
	} else if pollution > tiles >> 2 {
		2
	} else if pollution > 0 {
		1
	} else {
		0
	};
	let times_left = pollution / 10 + 1;
	let mut n = times_left;
	while n > 0 {
		n -= 1;
		// The draws' limits are the tile count, which the original reads as
		// a dword with the padding word after it.
		let all_tiles = u32::from(cx.gs.scenario.map.tile_count);
		if draw(cx.gs, all_tiles) >= pollution {
			continue;
		}
		let at = draw(cx.gs, all_tiles);
		let (x, y) = place_of(&cx.gs.scenario.map, at, "world_climate");
		let x = (x as u32 & 0xFFFF) as i32;
		let y = (y as u32 & 0xFFFF) as i32;
		let tile = |cx: &Cx<'_>| map::tile_at(cx.gs, x, y);
		if cx.gs.tiles[tile(cx)].is_water() != 0 {
			continue;
		}
		let to = cx.gs.tiles[tile(cx)].terrain_rule_74(cx.gs);
		if to == -1 {
			continue;
		}
		let from = cx.gs.tiles[tile(cx)].terrain_type();
		if to >= terrain_count {
			continue;
		}
		Map::change_tile_terrain(cx, to, x, y);
		if cx.gs.tiles[tile(cx)].terrain_type() != to {
			continue;
		}
		let t = tile(cx);
		Tile::clear_flags(cx, t, 0, warming_flags, none as i32, none as i32);
		let t = &cx.gs.tiles[tile(cx)];
		let sees = t.visible_by_recon | t.visible[0] | t.visible[1] | t.visible[2];
		if sees & bit(screen_id(cx)) == 0 {
			continue;
		}
		// Below the text's parameters' two -1s, which the original pushes
		// first.
		let name =
			|cx: &Cx<'_>, terrain: i32| scenario::terrain(cx.gs, terrain).get_name().to_vec();
		let from_name = name(cx, from);
		text_param(cx, 0, &from_name);
		if to < told_as_change {
			let to_name = name(cx, to);
			text_param(cx, 1, &to_name);
			map_message(cx, x, y, str_global_warming.get());
		} else {
			map_message(cx, x, y, str_global_warming_forest_jungle.get());
		}
	}
}

impl Map {
	/// The resource at (x, y) running out: off its tile and the map's count,
	/// a colony there removed, told where `tell`. A strategic one comes back
	/// elsewhere: in a shuffled order of the tiles, the first in the
	/// territory of a player in the game drawn at random that is in a city's
	/// area where the map's site check allows it, else the first of that
	/// territory, else the first tile of all that map_resource_site_ok
	/// allows; the person of that territory is told where it knows the GOOD's
	/// tech. The shuffle is a block from operator new, which the original
	/// never checks.
	pub fn resource_runs_out(cx: &mut Cx<'_>, x: i32, y: i32, tell: bool) {
		let slots = i32::from(cx.gs.scenario.map.tile_count);
		let mut order = vec![0i32; slots as usize];
		let here = |gs: &GameState| gs.scenario.map.tile_xy(x, y);
		let g = cx.gs.tiles[here(cx.gs)].get_resource();
		if g == -1 {
			return;
		}
		let t = here(cx.gs);
		Tile::set_resource(cx.gs, t, none as i32);
		let count = |gs: &mut GameState, k: i32| {
			let n = gs.scenario.map.resource_count(g);
			gs.scenario.map.set_resource_count(g, n + k);
		};
		count(cx.gs, -1);
		if cx.gs.tiles[here(cx.gs)].has_colony() {
			let id = cx.gs.tiles[here(cx.gs)].get_building();
			if let Some(colony) = cx.gs.colony_list.object(i32::from(id)) {
				MapBuilding::remove_colony(cx, colony, true);
			}
		}
		if tell {
			let name = scenario::resource(cx.gs, g).name.view().to_vec();
			text_param_string(cx.es, 0, &name, none as i32, none as i32);
			cx.ui
				.map_message(cx.gs, cx.es, x, y, str_good_disappeared.get(), 1);
		}
		if scenario::resource(cx.gs, g).r#type == good_strategic {
			for (i, place) in order.iter_mut().enumerate() {
				*place = i as i32;
			}
			for i in 0..slots {
				let j = draw(cx.gs, (slots - i) as u32) + i;
				if j == i {
					continue;
				}
				order.swap(i as usize, j as usize);
			}
			let mut drawn;
			loop {
				drawn = draw(cx.gs, 32);
				if cx.gs.game.player_bits & bit(cx.gs.players[drawn as usize].id) != 0 {
					break;
				}
			}
			let mut found = false;
			let tell_found = |cx: &mut Cx<'_>, owner: i32, tx: i32, ty: i32| {
				if owner != cx.ui.screen_player() {
					return;
				}
				let required = scenario::resource(cx.gs, g).required_tech;
				if !Player::has_tech(cx.gs, owner, required) {
					return;
				}
				let name = scenario::resource(cx.gs, g).name.view().to_vec();
				text_param_string(cx.es, 0, &name, none as i32, none as i32);
				cx.ui
					.map_message(cx.gs, cx.es, tx, ty, str_good_appeared.get(), 1);
			};
			let put = |gs: &mut GameState, tx: i32, ty: i32| {
				let t = gs.scenario.map.tile_xy(tx, ty);
				Tile::set_resource(gs, t, g);
				count(gs, 1);
			};
			for pass in 0..2 {
				let mut k = 0;
				while k < slots && !found {
					let at = order[k as usize] as u16 as i32;
					k += 1;
					let (tx, ty) = place_of(&cx.gs.scenario.map, at, "map_resource_runs_out");
					let on = cx.gs.scenario.map.tile_xy(tx, ty);
					if i32::from(cx.gs.tiles[on].get_territory()) != drawn {
						continue;
					}
					if pass == 0
						&& cx.gs.tiles[tile_inline(cx.gs, tx, ty)].city_area as u16 == 0xFFFF
					{
						continue;
					}
					let sx = (tx as u32 & 0xFFFF) as i32;
					let sy = (ty as u32 & 0xFFFF) as i32;
					if Map::resource_site_ok(cx.gs, sx, sy, g, 1) == 0 {
						continue;
					}
					put(cx.gs, tx, ty);
					found = true;
					tell_found(cx, drawn, sx, sy);
				}
			}
			let mut k = 0;
			while k < slots && !found {
				let at = order[k as usize] as u16 as i32;
				k += 1;
				let (tx, ty) = place_of(&cx.gs.scenario.map, at, "map_resource_runs_out");
				let sx = (tx as u32 & 0xFFFF) as i32;
				let sy = (ty as u32 & 0xFFFF) as i32;
				if Map::resource_site_ok(cx.gs, sx, sy, g, 1) == 0 {
					continue;
				}
				put(cx.gs, tx, ty);
				found = true;
				let on = cx.gs.scenario.map.tile_xy(tx, ty);
				let owner = i32::from(cx.gs.tiles[on].get_territory());
				tell_found(cx, owner, sx, sy);
			}
		}
		crate::trade_net::TradeNet::recompute_resources(cx, false);
	}
}

impl Player {
	/// The barbarians' new camp: up to a sixteenth of the tiles drawn at
	/// random, the first that is neither on the first nor the last row, that
	/// map_camp_site_ok allows, with no unit on it or the 24 around, and that
	/// has a nearest city on its landmass; the tribe the first not in use of
	/// that city's owner's culture group from one drawn, and two of the
	/// RULE's basic barbarians there. The neighbours' offsets are locals 0xc
	/// and 8 below the entry esp.
	///
	/// A tribe outside the game's marks (a culture group of none, the
	/// barbarians', or past the five) is in use, where the original reads
	/// and writes the game's fields beside the marks.
	pub fn place_barbarian_camp(cx: &mut Cx<'_>, player: i32) {
		let (mut dx, mut dy) = (0i32, 0i32);
		if cx.gs.players[player as usize].id != 0 {
			return;
		}
		if cx.gs.scenario.map.tile_count & 0xFFF0 == 0 {
			return;
		}
		let mut tries = 0;
		while tries < i32::from(cx.gs.scenario.map.tile_count) >> 4 {
			tries += 1;
			let tile_count = u32::from(cx.gs.scenario.map.tile_count);
			let at = draw(cx.gs, tile_count);
			let (x, y) = place_of(&cx.gs.scenario.map, at, "player_place_barbarian_camp");
			let x = (x as u32 & 0xFFFF) as i32;
			let y = (y as u32 & 0xFFFF) as i32;
			if y == 0 || y >= cx.gs.scenario.map.height - 1 {
				continue;
			}
			if !Map::camp_site_ok(cx.gs, x, y) {
				continue;
			}
			let mut clear = true;
			for k in 0..camp_tiles_around {
				neighbor_offset(k as i32, &mut dx, &mut dy);
				let m = &cx.gs.scenario.map;
				let mut nx = dx + x;
				let mut ny = dy + y;
				let wrap = m.wrap_flags;
				if wrap & Map::wraps_x != 0 {
					nx = if nx < 0 {
						nx + m.width
					} else if nx >= m.width {
						nx - m.width
					} else {
						nx
					};
				}
				if wrap & Map::wraps_y != 0 {
					ny = if ny < 0 {
						ny + m.height
					} else if ny >= m.height {
						ny - m.height
					} else {
						ny
					};
				}
				if nx < 0 || nx >= m.width || ny < 0 || ny >= m.height {
					continue;
				}
				if combat_occupier_at(cx.gs, nx, ny, -1, true) > 0 {
					clear = false;
				}
			}
			if !clear {
				continue;
			}
			let t = map::tile_at(cx.gs, x, y);
			let landmass = i32::from(cx.gs.tiles[t].get_landmass());
			let Some(city) = nearest_city(
				cx.gs,
				x,
				y,
				none as i32,
				landmass,
				none as i32,
				none as i32,
				None,
			) else {
				continue;
			};
			let t = map::tile_at(cx.gs, x, y);
			Tile::set_flags(cx, t, 0, camp_overlay, none as i32, none as i32);
			let owner = i32::from(cx.gs.cities[city].owner);
			let from = draw(cx.gs, tribes_per_group);
			let race = cx.gs.players[owner as usize].race;
			let base = scenario::civilization(cx.gs, race).culture_group * tribes_per_group as i32;
			let mut tribe = no_tribe;
			let marks = &cx.gs.game.barbarian_tribes_in_use;
			for k in 0..tribes_per_group as i32 {
				let t = (k + from) % tribes_per_group as i32 + base;
				let free = marks.get(t as u32 as usize).is_some_and(|&mark| mark == 0);
				if free {
					tribe = if t == -1 { no_tribe } else { t };
					break;
				}
			}
			let t = map::tile_at(cx.gs, x, y);
			cx.gs.tiles[t].set_barbarian_tribe(tribe as i16);
			cx.gs.game.barbarian_tribes_in_use[tribe as usize] = 1;
			for _ in 0..camp_units {
				let basic = cx.gs.scenario.rules.basic_barbarian;
				if let Some(u) = Player::spawn_unit(
					cx,
					player,
					basic,
					x,
					y,
					tribe,
					none as i32,
					0,
					0,
					none as i32,
				) {
					cx.gs.units[u].experience = 0;
				}
			}
			return;
		}
	}
}
