//! Whether a unit can carry out a command, and the queries under it: its
//! upgrade and the upgrade's cost, a captive's rescue, a great leader's
//! hurry, the airlift and the airdrop, the targets of the air missions and
//! of a rebase, the telepads and a stealth attack.
//!
//! Where the original passes the address of a local or of an argument slot
//! (the walks' next slots, a city's order, the telepad's number and its
//! result), it is a local here.

use civ3_base::crt::strings::write_decimal;
use civ3_base::literals::source::{str_close_paren, str_open_paren, str_space};
use civ3_base::text::cstr;
use civ3_base::x86::{bit, wrapping_abs};
use civ3_engine::graphics::snippets::text_param_string;

use crate::biq::building::Building;
use crate::biq::unit_type::{IntList, UnitType};
use crate::city::{City, CityRef};
use crate::game::clamp_int;
use crate::interface::{Popup, PopupKind};
use crate::labels;
use crate::map::Map;
use crate::map::map::{city_at, first_unit_at};
use crate::net::multiplayer::is_multiplayer;
use crate::path_finder::PathFinder;
use crate::player::Player;
use crate::replay::Replay;
use crate::state::map::tile_at;
use crate::state::units::Stack;
use crate::state::{Cx, GameState, find_city, find_unit, player, scenario};
use crate::unit::{Unit, UnitRef, units};

civ3_base::string!(str_select_assassin = b"SELECT_ASSASSIN");
civ3_base::string!(str_select_telepad = b"SELECT_TELEPAD");
civ3_base::string!(str_they_took_flag = b"THEY_TOOK_FLAG");

const no_type: i32 = -1;
const M32: u32 = 0xFFFF_FFFF;
/// A stealth attack (UnitType::actions' id), and the room its candidates'
/// vector grows by.
const stealth_attack: u32 = 0x1001_0000;
const candidates_room: u32 = 10;
/// The replay's kind of a captive freed.
const replay_rescue: u8 = 9;
/// The popup's flag of a network game.
const network_popup: u32 = 0x4000;
/// The status bit of a unit that has attacked this turn.
const has_attacked: u32 = 4;
/// The game's flag of the scenario's civilizations in alliances (Game::flags).
const civs_allied: u32 = 0x20000;
/// Moves and hit points left are clamped to this.
const most_points: i32 = 9999;
/// The flags of improvements a city needs for an aircraft's airlift and
/// airdrop (an airport), and for each class's upgrade (a barracks, a harbour
/// and the airport).
const airport: u32 = 0x40000;
const barracks: u32 = 2;
const harbour: u32 = 0x20000;
/// A building's characteristics (Building::Characteristic).
const wonder: u32 = Building::wonder;
const small_wonder: u32 = Building::small_wonder;
/// The city's status bit of an airlift out of it this turn.
const airlifted: u32 = 4;
/// The wonder flag that halves the upgrade's cost (a Leonardo's Workshop),
/// and the tech flags of a great leader's sacrifice and of a precision
/// strike.
const halves_upgrades: u32 = 0x40;
const sacrifice_tech: u32 = 0x10_0000;
const precision_strike_tech: u32 = 0x80;
/// The tech flag that lets cities irrigate without fresh water.
const irrigates_anywhere: u32 = 2;
/// The improvement's costs below which a strict hurry fails: a military
/// leader's and a scientific one's.
const military_hurry_least: i32 = 100;
const scientific_hurry_least: i32 = 200;
/// The tile search's kinds (path_finder_find) of an airdrop's, an
/// airlift's, a precision strike's and a rebase's target, and the argument
/// the first three pass for any player [what: not known].
const airdrop_search: u32 = 1;
const precision_search: u32 = 2;
const rebase_search: u32 = 0x403;
const airlift_search: u32 = 0x1002;
const any_player: u32 = 0xfffe;
/// A rebase's reach in tiles per operational range, and the range of a
/// type without one.
const rebase_reach: i32 = 6;
const unlimited_range: i32 = 500;

/// The worker jobs (TFRM records) the commands ask about.
mod job {
	pub const mine: i32 = 0;
	pub const irrigation: i32 = 1;
	pub const fortress: i32 = 2;
	pub const road: i32 = 3;
	pub const railroad: i32 = 4;
	pub const plant_forest: i32 = 5;
	pub const clear_forest: i32 = 6;
	pub const clear_jungle: i32 = 7;
	pub const clear_pollution: i32 = 8;
	pub const airfield: i32 = 9;
	pub const radar_tower: i32 = 0x0a;
	pub const outpost: i32 = 0x0b;
	pub const barricade: i32 = 0x0c;
}

fn has(gs: &GameState, u: UnitRef, ability: u32) -> bool {
	Unit::has_ability(gs, u, ability as i32)
}
fn type_has(gs: &GameState, r#type: i32, ability: u32) -> bool {
	scenario::unit_type(gs, r#type).has_ability(ability as i32)
}
/// What the original inlines of has_ability for every ability: the unit's
/// type's, or the type of its army's units.
fn type_or_army_has(gs: &mut GameState, u: UnitRef, ability: u32) -> bool {
	let of_army = Unit::army_type(gs, u);
	if type_has(gs, gs.units[u].r#type, ability) {
		return true;
	}
	of_army != no_type && type_has(gs, of_army, ability)
}

fn improvements_with_flag(gs: &GameState, city: CityRef, flag: u32) -> i32 {
	City::count_improvements_with_flag(gs, city, flag)
}

/// The airbase of a tile with an airfield, by the tile's building id, as the
/// original looks it up in the airbases' list; none for none.
fn airbase_at(gs: &GameState, x: i32, y: i32) -> Option<crate::tile::MapBuildingRef> {
	let id = gs.tiles[tile_at(gs, x, y)].get_building();
	gs.airbase_list.object(i32::from(id))
}

/// Whether the player has the tech of a worker job, and the resources it
/// needs at (x, y); and whether the unit's owner can do the job where the
/// unit stands.
fn job_tech(gs: &GameState, p: i32, j: i32) -> bool {
	let tech = scenario::record(&gs.scenario.worker_jobs, j).required_tech;
	Player::has_tech(gs, p, tech)
}
fn job_resources(gs: &mut GameState, p: i32, j: i32, x: i32, y: i32) -> bool {
	Player::has_resources_for_job(gs, p, j, x, y)
}
fn can_do_job(cx: &mut Cx<'_>, u: UnitRef, j: i32) -> bool {
	let unit = &cx.gs.units[u];
	let (owner, x, y) = (unit.owner, unit.x, unit.y);
	Player::can_do_worker_job(cx, owner, j, x, y, false)
}

/// The city nearest a unit on its landmass, of its owner (find_nearest_city).
fn nearest_city(gs: &mut GameState, u: UnitRef) -> Option<CityRef> {
	let (x, y, owner) = (gs.units[u].x, gs.units[u].y, gs.units[u].owner);
	let landmass = gs.tiles[tile_at(gs, x, y)].get_landmass();
	crate::map::map_queries::nearest_city(
		gs,
		x,
		y,
		owner,
		i32::from(landmass),
		M32 as i32,
		M32 as i32,
		None,
	)
}

/// The text of a choice of a popup, as select_transport writes a
/// transport's: strcat's onto temp_str.
fn append(cx: &mut Cx<'_>, s: &[u8]) {
	cx.es.temp_str.append(cstr::view(s));
}

/// Its owner's name of the unit: its own, or its type's.
fn name_of(gs: &GameState, u: UnitRef) -> Vec<u8> {
	let unit = &gs.units[u];
	if unit.name[0] != 0 {
		unit.name.view().to_vec()
	} else {
		scenario::unit_type(gs, unit.r#type).name.view().to_vec()
	}
}

/// The tile search for a target (path_finder_find): whether it finds one.
fn search(gs: &mut GameState, kind: u32, x: i32, y: i32, u: UnitRef, a6: u32, a7: u32) -> bool {
	let (owner, id) = (gs.units[u].owner, gs.units[u].id);
	PathFinder::find(gs, kind, x, y, owner, id, a6 as i32, a7, 0, false) >= 0
}

/// Whether the player owns the airbase or other building on (x, y).
fn owns_building_at(gs: &GameState, u: UnitRef, x: i32, y: i32) -> bool {
	let t = &gs.tiles[tile_at(gs, x, y)];
	if t.has_airfield(0) == 0 {
		return false;
	}
	t.building_owner(gs) == gs.units[u].owner
}

/// The action word of an action's id (its top 4 bits) in a type's actions:
/// a word past the type's five, which only another machine's forged command
/// asks, has no action.
fn action_word(t: &UnitType, action: u32) -> u32 {
	t.actions.get((action >> 28) as usize).copied().unwrap_or(0)
}

impl UnitType {
	/// Whether it has an action: its bit in the word of `actions` that the top
	/// 4 bits give.
	pub fn has_action(&self, action: u32) -> bool {
		action_word(self, action) & action & UnitType::action_bits != 0
	}
}

impl IntList {
	/// Whether one of the list's ints is `v`.
	pub fn contains(&self, v: i32) -> bool {
		let items = self.items.items();
		(0..self.count).any(|i| items.get(i as usize) == Some(&v))
	}
}

impl Unit {
	/// Whether it can carry out a command now (UnitType::Actions: the word in
	/// the top 4 bits, the action's bit below): moves left, its type's bit of
	/// the action, its place on the map first, and the action's own test.
	pub fn can_perform_command(cx: &mut Cx<'_>, unit: UnitRef, command: u32) -> bool {
		let u = unit;
		let mut slot = command as i32;
		let used = cx.gs.units[u].moves_used;
		if clamp_int(Unit::max_move_points(cx.gs, u) - used, 0, most_points) <= 0 {
			return false;
		}
		let t_type = cx.gs.units[u].r#type;
		let word = command >> 28;
		if action_word(scenario::unit_type(cx.gs, t_type), command)
			& command
			& UnitType::action_bits
			== 0
		{
			return false;
		}
		let (x, y, owner) = (cx.gs.units[u].x, cx.gs.units[u].y, cx.gs.units[u].owner);
		if !cx.gs.scenario.map.in_bounds(x, y) {
			return false;
		}
		let again = |cx: &mut Cx<'_>, other: u32| Unit::can_perform_command(cx, u, other);
		let blitzed_out =
			|gs: &GameState| gs.units[u].status & has_attacked != 0 && !has(gs, u, UnitType::blitz);

		match word {
			UnitType::orders => matches!(command, 1 | 2 | 4 | 8 | 0x10 | 0x20 | 0x40),
			UnitType::special_actions => match command {
				0x1000_0001 => Unit::select_transport(cx, u, x, y, false).is_some(),
				0x1000_0002 => {
					// Unload: what it carries, and not at sea or an army's.
					let u_id = cx.gs.units[u].id;
					let mut n = 0;
					let mut id = first_unit_at(cx.gs, x, y, &mut slot);
					while id != -1 {
						if let Some(v) = find_unit(cx.gs, id)
							&& cx.gs.units[v].container == u_id
						{
							n = n + Unit::carried_count(cx.gs, v) + 1;
						}
						let at = slot;
						id = cx.gs.tile_units.get(at, &mut slot);
					}
					if n < 1 {
						return false;
					}
					if cx.gs.tiles[tile_at(cx.gs, x, y)].is_water() != 0 {
						return false;
					}
					!has(cx.gs, u, UnitType::army)
				}
				0x1000_0004 => Unit::can_airlift(cx.gs, u),
				0x1000_0008 => {
					// Pillage: of what is built on a tile without a city or colony.
					if blitzed_out(cx.gs) {
						return false;
					}
					let here = &cx.gs.tiles[tile_at(cx.gs, x, y)];
					if here.has_city() || here.has_colony() {
						return false;
					}
					here.get_overlays(0) & 0x1000_001f != 0
				}
				0x1000_0010 => {
					// Bombard: from land, or a ship, or a tactical missile.
					if blitzed_out(cx.gs) {
						return false;
					}
					if cx.gs.tiles[tile_at(cx.gs, x, y)].is_water() == 0 {
						return true;
					}
					if scenario::unit_type(cx.gs, t_type).unit_class == UnitType::sea {
						return true;
					}
					type_or_army_has(cx.gs, u, UnitType::tactical_missile)
				}
				0x1000_0020 => Unit::can_airdrop(cx.gs, u),
				0x1000_0040 => {
					// Build an army: a great leader of no kind or a military one, in a
					// city, with cities enough for one more army.
					let kind = cx.gs.units[u].leader_kind;
					if !(has(cx.gs, u, UnitType::great_leader) && kind & 3 == 0) {
						if !has(cx.gs, u, UnitType::great_leader) {
							return false;
						}
						if kind & Unit::military_leader == 0 {
							return false;
						}
					}
					if !cx.gs.tiles[tile_at(cx.gs, x, y)].has_city() {
						return false;
					}
					let p = player(cx.gs, owner as u32);
					let armies = i32::from(p.army_count);
					let needed = ((armies + 1) as u32)
						.wrapping_mul(cx.gs.scenario.rules.cities_per_army as u32)
						as i32;
					needed <= p.city_count
				}
				0x1000_0080 => Unit::can_hurry_production(cx.gs, u, None, false),
				0x1000_0100 => Unit::can_upgrade(cx.gs, u),
				0x1000_0200 => Unit::can_rescue_captive(cx.gs, u),
				0x1000_8000 => {
					// Teleport: from its tile's telepads, else to the best one's.
					if cx.gs.units[u].container != -1 {
						return false;
					}
					if !scenario::unit_type(cx.gs, t_type).has_action(command) {
						return false;
					}
					let mut telepad = None;
					let (tx, ty) = (cx.gs.teleport_x, cx.gs.teleport_y);
					if Unit::find_telepad(cx, u, tx, ty, false, &mut telepad) {
						return true;
					}
					let (mut tx, mut ty) = (cx.gs.teleport_x, cx.gs.teleport_y);
					let found = Unit::find_teleport_target(cx, u, &mut tx, &mut ty);
					cx.gs.teleport_x = tx;
					cx.gs.teleport_y = ty;
					found
				}
				0x1010_0000 => {
					// Sacrifice: a hurt unit of a player, not of its own race, in a city.
					if owner == 0 {
						return false;
					}
					if has(cx.gs, u, UnitType::flag_unit) {
						return false;
					}
					if units::hit_points_left(cx.gs, u) == 0 {
						return false;
					}
					if !Player::knows_tech_with_flags(cx.gs, owner, sacrifice_tech) {
						return false;
					}
					if player(cx.gs, owner as u32).race == cx.gs.units[u].race {
						return false;
					}
					city_at(cx.gs, x, y).is_some()
				}
				0x1020_0000 => {
					// A scientific leader's age, in a city, outside one.
					if city_at(cx.gs, x, y).is_none() {
						return false;
					}
					if !has(cx.gs, u, UnitType::great_leader) {
						return false;
					}
					if cx.gs.units[u].leader_kind & Unit::scientific_leader == 0 {
						return false;
					}
					!Player::in_science_age(cx.gs, owner)
				}
				_ => false,
			},
			UnitType::worker_actions => match command {
				0x2000_0001 => Map::colony_blocked(cx.gs, x, y, owner) as u32 == 0,
				0x2000_0002 => Map::city_site_blocked(cx.gs, x, y, owner, true) == 0,
				0x2000_0004 => can_do_job(cx, u, job::road),
				0x2000_0008 => can_do_job(cx, u, job::railroad),
				0x2000_0010 => can_do_job(cx, u, job::fortress),
				0x2000_0020 => can_do_job(cx, u, job::mine),
				0x2000_0040 => {
					if !job_tech(cx.gs, owner, job::irrigation) {
						return false;
					}
					can_do_job(cx, u, job::irrigation)
				}
				0x2000_0080 => can_do_job(cx, u, job::clear_forest),
				0x2000_0100 => can_do_job(cx, u, job::clear_jungle),
				0x2000_0200 => can_do_job(cx, u, job::plant_forest),
				0x2000_0400 => can_do_job(cx, u, job::clear_pollution),
				0x2000_0800 => player(cx.gs, owner as u32).city_count > 0,
				0x2000_1000 => {
					// Join a city that can grow without an improvement; its
					// yields[3] not below 0 [what: not known].
					let Some(city) = city_at(cx.gs, x, y) else {
						return false;
					};
					if City::requires_improvement_to_grow(cx.gs, city) != -1 {
						return false;
					}
					cx.gs.cities[city].yields[3] >= 0
				}
				0x2000_2000 => can_do_job(cx, u, job::airfield),
				0x2000_4000 => can_do_job(cx, u, job::radar_tower),
				0x2000_8000 => can_do_job(cx, u, job::outpost),
				0x2001_0000 => can_do_job(cx, u, job::barricade),
				_ => false,
			},
			UnitType::air_missions => match command {
				0x3000_0001 => {
					cx.gs.units[u].status & has_attacked == 0 || has(cx.gs, u, UnitType::blitz)
				}
				0x3000_0002 | 0x3000_0004 | 0x3000_0008 => true,
				0x3000_0010 => {
					if blitzed_out(cx.gs) {
						return false;
					}
					Player::knows_tech_with_flags(cx.gs, owner, precision_strike_tech)
				}
				_ => false,
			},
			UnitType::actions_mix => match command {
				0x4000_0001 => again(cx, 0x40),
				0x4000_0002 => {
					if type_or_army_has(cx.gs, u, UnitType::nuclear) {
						return false;
					}
					if type_or_army_has(cx.gs, u, UnitType::cruise_missile) {
						return false;
					}
					again(cx, 0x1000_0010)
				}
				0x4000_0004 => {
					if job_tech(cx.gs, owner, job::road)
						&& job_resources(cx.gs, owner, job::road, x, y)
					{
						return true;
					}
					Unit::can_build_railroad_at(cx.gs, u, x, y)
				}
				0x4000_0008 => {
					job_tech(cx.gs, owner, job::road)
						&& job_resources(cx.gs, owner, job::road, x, y)
				}
				0x4000_0010 => {
					job_tech(cx.gs, owner, job::railroad)
						&& job_resources(cx.gs, owner, job::railroad, x, y)
				}
				0x4000_0020 => {
					if player(cx.gs, owner as u32).city_count <= 0 {
						return false;
					}
					if job_tech(cx.gs, owner, job::road)
						&& job_resources(cx.gs, owner, job::road, x, y)
					{
						return true;
					}
					job_tech(cx.gs, owner, job::railroad)
						&& job_resources(cx.gs, owner, job::railroad, x, y)
				}
				0x4000_0040 => {
					// Irrigate the nearest city's tiles: one that can grow without an
					// improvement, with fresh water near it or its owner's tech.
					let Some(city) = nearest_city(cx.gs, u) else {
						return false;
					};
					if City::requires_improvement_to_grow(cx.gs, city) != -1 {
						return false;
					}
					let (cx_, cy_) = (
						i32::from(cx.gs.cities[city].x),
						i32::from(cx.gs.cities[city].y),
					);
					if !Player::knows_tech_with_flags(cx.gs, owner, irrigates_anywhere)
						&& !Map::near_fresh_water(cx.gs, cx_, cy_, true)
					{
						return false;
					}
					job_tech(cx.gs, owner, job::irrigation)
				}
				0x4000_0080 => {
					if !again(cx, 0x2000_0800) {
						return false;
					}
					job_tech(cx.gs, owner, job::clear_forest)
				}
				0x4000_0100 => {
					if !again(cx, 0x2000_0800) {
						return false;
					}
					job_tech(cx.gs, owner, job::clear_jungle)
				}
				0x4000_0200 => {
					if !again(cx, 0x2000_0800) {
						return false;
					}
					job_tech(cx.gs, owner, job::clear_pollution)
				}
				0x4000_0400 | 0x4000_4000 => {
					if !again(cx, 0x2000_0800) {
						return false;
					}
					nearest_city(cx.gs, u).is_some()
				}
				0x4000_0800 => again(cx, 0x2000_0800),
				0x4000_1000 | 0x4000_2000 => {
					if type_or_army_has(cx.gs, u, UnitType::nuclear) {
						return false;
					}
					if type_or_army_has(cx.gs, u, UnitType::cruise_missile) {
						return false;
					}
					again(
						cx,
						if command == 0x4000_1000 {
							0x3000_0001
						} else {
							0x3000_0010
						},
					)
				}
				0x4000_8000 => {
					if player(cx.gs, owner as u32).city_count <= 0 {
						return false;
					}
					if again(cx, 0x10) {
						return true;
					}
					again(cx, 0x3000_0008)
				}
				0x4001_0000 => true,
				_ => false,
			},
			_ => false,
		}
	}

	/// Not in an army; in a city that builds what it upgrades to, of the
	/// improvement its class needs, with gold enough.
	pub fn can_upgrade(gs: &mut GameState, unit: UnitRef) -> bool {
		let u = unit;
		if let Some(container) = find_unit(gs, gs.units[u].container)
			&& has(gs, container, UnitType::army)
		{
			return false;
		}
		let (x, y) = (gs.units[u].x, gs.units[u].y);
		let Some(city) = city_at(gs, x, y) else {
			return false;
		};
		let r#type = gs.units[u].r#type;
		if City::upgrade_type(gs, city, r#type) == -1 {
			return false;
		}
		let p = player(gs, gs.units[u].owner as u32);
		let gold = p.gold_rest + p.gold_key;
		if Unit::upgrade_cost(gs, u) > gold {
			return false;
		}
		let Some(again) = city_at(gs, x, y) else {
			return false;
		};
		match scenario::unit_type(gs, r#type).unit_class {
			UnitType::land => improvements_with_flag(gs, again, barracks) > 0,
			UnitType::sea => improvements_with_flag(gs, again, harbour) > 0,
			UnitType::air => improvements_with_flag(gs, again, airport) > 0,
			_ => false,
		}
	}

	/// The difference of the two types' costs times RULE's upgrade cost, halved
	/// by a wonder, and for a player no person plays divided by the difficulty
	/// above the third; none below 0.
	pub fn upgrade_cost(gs: &mut GameState, unit: UnitRef) -> i32 {
		let u = unit;
		let (x, y) = (gs.units[u].x, gs.units[u].y);
		let Some(city) = city_at(gs, x, y) else {
			return 0;
		};
		let (owner, r#type) = (gs.units[u].owner, gs.units[u].r#type);
		let to = City::upgrade_type(gs, city, r#type);
		if to == -1 {
			return 0;
		}
		let from_cost = Player::unit_cost(gs, owner, r#type, false);
		let to_cost = Player::unit_cost(gs, owner, to, false);
		let mut cost = (gs.scenario.rules.upgrade_cost as u32)
			.wrapping_mul((to_cost - from_cost) as u32) as i32;
		if Player::count_wonders_with_flag(gs, owner, halves_upgrades, None) > 0 {
			cost /= 2;
		}
		if gs.game.human_players & bit(player(gs, owner as u32).id) == 0 {
			let difficulty = gs.game.difficulty;
			if difficulty > 4 {
				cost /= 8;
			} else if difficulty > 3 {
				cost /= 6;
			} else if difficulty > 2 {
				cost /= 4;
			}
		}
		cost.max(0)
	}

	/// One without a captive of its own, on a tile with a captive (a unit of
	/// ability 0xd) that its race may free: any where the scenario lets any be
	/// captured, else one of another race, or where civilizations are allied,
	/// one of the same alliance (or of its own race outside any). The walk's
	/// next slot is a local.
	pub fn can_rescue_captive(gs: &GameState, unit: UnitRef) -> bool {
		let u = unit;
		if gs.units[u].captive_race != -1 {
			return false;
		}
		let (x, y) = (gs.units[u].x, gs.units[u].y);
		if !gs.scenario.map.in_bounds(x, y) {
			return false;
		}
		let mut next = 0;
		let race = |p: i32| player(gs, p as u32).race;
		let alliance = |r: i32| gs.scenario.game_setup.civ_alliance(r);
		let u_owner = gs.units[u].owner;
		let mut id = Stack { next: &mut next }.first(gs, tile_at(gs, x, y));
		while id != -1 {
			if let Some(v) = find_unit(gs, id)
				&& has(gs, v, UnitType::flag_unit)
			{
				if gs.scenario.game_setup.capture_any_flag != 0 {
					return true;
				}
				let v_owner = gs.units[v].owner;
				if gs.game.flags & civs_allied != 0 {
					if alliance(race(v_owner)) == 0 {
						return race(v_owner) == race(u_owner);
					}
					let theirs = race(v_owner);
					let ours = alliance(race(u_owner));
					return alliance(theirs) == ours;
				}
				if race(v_owner) != race(u_owner) {
					return true;
				}
			}
			id = Stack { next: &mut next }.after(gs);
		}
		false
	}

	/// Its rescue of the first captive on its tile it can free, as
	/// can_rescue_captive asks, in the unit list's order: the replay's, the
	/// captive's race and type carried, the screen player of the captive's
	/// race told THEY_TOOK_FLAG outside the alliances' games and those that let
	/// any flag be taken; then the captive goes.
	pub fn rescue_captive(cx: &mut Cx<'_>, unit: UnitRef) {
		let u = unit;
		let mut id = 0;
		while id <= cx.gs.unit_list.last {
			let at = id;
			id += 1;
			let Some(v) = find_unit(cx.gs, at) else {
				continue;
			};
			let gs = &*cx.gs;
			let (uu, vv) = (&gs.units[u], &gs.units[v]);
			if vv.x != uu.x || vv.y != uu.y || !has(gs, v, UnitType::flag_unit) {
				continue;
			}
			let race = |p: i32| player(gs, p as u32).race;
			let alliance = |r: i32| gs.scenario.game_setup.civ_alliance(r);
			let frees = if gs.scenario.game_setup.capture_any_flag == 1 {
				true
			} else if gs.game.flags & civs_allied != 0 {
				if alliance(race(vv.owner)) == 0 {
					race(vv.owner) == race(uu.owner)
				} else {
					let theirs = race(vv.owner);
					let ours = alliance(race(uu.owner));
					alliance(theirs) == ours
				}
			} else {
				race(vv.owner) != race(uu.owner)
			};
			if !frees {
				continue;
			}
			// 0x005c0d2a pushes the rescuer's owner and coordinates as dwords.
			let (owner, ux, uy) = (uu.owner, uu.x, uu.y);
			let (v_race, v_type, v_owner) = (vv.race, vv.r#type, vv.owner);
			Replay::add(cx.gs, replay_rescue, owner, ux, uy, None, 0);
			cx.gs.units[u].captive_race = v_race as i8;
			cx.gs.units[u].captive_type = v_type as i16;
			let screen = cx.ui.screen_player();
			let any_flag = cx.gs.scenario.game_setup.capture_any_flag != 0;
			if player(cx.gs, v_owner as u32).race == player(cx.gs, screen as u32).race
				&& cx.gs.game.flags & civs_allied == 0
				&& !any_flag
			{
				let mut form = Popup::new(cx, PopupKind::shared);
				let leader = Player::leader_name(cx, owner);
				text_param_string(cx.es, 0, &leader, -1, -1);
				let flag = if is_multiplayer(cx.gs) {
					network_popup
				} else {
					0
				};
				form.text(cx, str_they_took_flag.get(), M32 as i32, None, flag);
				form.show(cx);
				form.release(cx);
			}
			Unit::despawn(cx, v, 0, false, false, false, false, false, false);
			return;
		}
	}

	/// The great leader's hurry of an improvement (the city's order, read
	/// into locals): a leader of no kind hurries a wonder or a spaceship
	/// part, a military one anything but a great wonder, a scientific one
	/// anything; a strict hurry not an ordinary improvement cheaper than the
	/// leader's least. `city` none for the one it is in.
	pub fn can_hurry_production(
		gs: &mut GameState,
		unit: UnitRef,
		city: Option<CityRef>,
		strict: bool,
	) -> bool {
		let u = unit;
		let city = match city {
			Some(city) => Some(city),
			None => city_at(gs, gs.units[u].x, gs.units[u].y),
		};
		let Some(city) = city else {
			return false;
		};
		let mut r#type = 0;
		let mut id = 0;
		gs.cities[city].get_order(Some(&mut r#type), Some(&mut id));
		if r#type != City::improvement {
			return false;
		}
		let building = id;
		let b = scenario::building(gs, building);
		let (characteristics, spaceship_part) = (b.characteristics, b.spaceship_part);
		let wonderish = characteristics & (wonder | small_wonder) != 0;
		let owner = gs.units[u].owner;
		let kind = gs.units[u].leader_kind;
		if has(gs, u, UnitType::great_leader) && kind & 3 == 0 {
			return wonderish || spaceship_part != -1;
		}
		if has(gs, u, UnitType::great_leader) && kind & Unit::military_leader != 0 {
			if characteristics & small_wonder == 0 && wonderish {
				return false;
			}
			return !(strict
				&& !wonderish
				&& Player::improvement_cost(gs, owner, building, false) < military_hurry_least);
		}
		if !type_or_army_has(gs, u, UnitType::great_leader) {
			return false;
		}
		if kind & Unit::scientific_leader == 0 {
			return false;
		}
		!(strict
			&& !wonderish
			&& Player::improvement_cost(gs, owner, building, false) < scientific_hurry_least)
	}

	/// From a city with an airport that has not airlifted this turn, or an
	/// airfield whose airbase has not.
	pub fn can_airlift(gs: &GameState, unit: UnitRef) -> bool {
		let (x, y) = (gs.units[unit].x, gs.units[unit].y);
		if let Some(city) = city_at(gs, x, y)
			&& improvements_with_flag(gs, city, airport) > 0
			&& gs.cities[city].status & airlifted == 0
		{
			return true;
		}
		if gs.tiles[tile_at(gs, x, y)].has_airfield(0) == 0 {
			return false;
		}
		airbase_at(gs, x, y).is_some_and(|base| gs.map_buildings[base].airlifted == 0)
	}

	/// An aircraft that carries something, or a unit that has not moved, in a
	/// city with an airport or on an airfield. The walk's next slot is a
	/// local.
	pub fn can_airdrop(gs: &mut GameState, unit: UnitRef) -> bool {
		let u = unit;
		let (x, y, u_id) = (gs.units[u].x, gs.units[u].y, gs.units[u].id);
		if scenario::unit_type(gs, gs.units[u].r#type).unit_class == UnitType::air {
			let mut next = 0;
			let mut n = 0;
			let mut id = first_unit_at(gs, x, y, &mut next);
			while id != -1 {
				if let Some(v) = find_unit(gs, id)
					&& gs.units[v].container == u_id
				{
					n = n + Unit::carried_count(gs, v) + 1;
				}
				let at = next;
				id = gs.tile_units.get(at, &mut next);
			}
			return n > 0;
		}
		if let Some(city) = city_at(gs, x, y)
			&& gs.units[u].moves_used == 0
			&& improvements_with_flag(gs, city, airport) > 0
		{
			return true;
		}
		if gs.tiles[tile_at(gs, x, y)].has_airfield(0) == 0 {
			return false;
		}
		airbase_at(gs, x, y).is_some() && gs.units[u].moves_used == 0
	}

	/// Not water its owner has explored, nor a tile the search finds a holder
	/// of.
	pub fn check_airdrop_target(gs: &mut GameState, unit: UnitRef, x: i32, y: i32) -> bool {
		let u = unit;
		let t = &gs.tiles[tile_at(gs, x, y)];
		if t.is_water() != 0 && t.explored & bit(player(gs, gs.units[u].owner as u32).id) != 0 {
			return false;
		}
		!search(gs, airdrop_search, x, y, u, 0, any_player)
	}

	/// An airfield of its owner's, or a tile the search finds: a city with an
	/// airport (the search's building flags).
	pub fn check_airlift_target(gs: &mut GameState, unit: UnitRef, x: i32, y: i32) -> bool {
		if owns_building_at(gs, unit, x, y) {
			return true;
		}
		gs.path_finder.improvement_flags = airport;
		search(gs, airlift_search, x, y, unit, 0, 1)
	}

	/// The search's argument is the same whether the unit has ability 3 or
	/// not.
	pub fn check_precision_strike_target(
		gs: &mut GameState,
		unit: UnitRef,
		x: i32,
		y: i32,
	) -> bool {
		search(gs, precision_search, x, y, unit, 0, any_player)
	}

	/// Within six times its type's operational range (500 for none), by the sum
	/// of the distances in x and y halved, the short way round where the map
	/// wraps.
	pub fn in_rebase_range(gs: &mut GameState, unit: UnitRef, x: i32, y: i32) -> bool {
		let u = &gs.units[unit];
		let map = &gs.scenario.map;
		let mut dx = wrapping_abs(x - u.x);
		let mut dy = wrapping_abs(y - u.y);
		if map.wrap_flags & Map::wraps_x != 0 && dx > map.width / 2 {
			dx = map.width - dx;
		}
		if map.wrap_flags & Map::wraps_y != 0 && dy > map.height / 2 {
			dy = map.height - dy;
		}
		let mut range = scenario::unit_type(gs, u.r#type).operational_range;
		if range < 1 {
			range = unlimited_range;
		}
		(dx + dy) / 2 <= (range as u32).wrapping_mul(rebase_reach as u32) as i32
	}

	/// In range by the map's distances, then an airfield of its owner's or a
	/// tile the search finds.
	pub fn check_rebase_target(gs: &mut GameState, unit: UnitRef, x: i32, y: i32) -> bool {
		let (ux, uy) = (gs.units[unit].x, gs.units[unit].y);
		let map = &gs.scenario.map;
		let dx = map.distance_x(x, ux);
		let dy = map.distance_y(y, uy);
		let mut range = scenario::unit_type(gs, gs.units[unit].r#type).operational_range;
		if range < 1 {
			range = unlimited_range;
		}
		if (dy + dx) / 2 > (range as u32).wrapping_mul(rebase_reach as u32) as i32 {
			return false;
		}
		if owns_building_at(gs, unit, x, y) {
			return true;
		}
		search(gs, rebase_search, x, y, unit, 0, 1)
	}

	/// A telepad on (x, y) for the unit: a city's that it may use, else a
	/// unit's of its owner (can_carry_by_telepad), the first or, with `ask`
	/// for the player at the screen, the one picked of several, whose
	/// choices name each with its hit points less one. The result in `out`
	/// (none for a city's). The walk's next slot starts at y, as the
	/// original's argument slot it takes; the number's text is a local of
	/// the frame, whose original 4 bytes a number of four digits or more
	/// runs past.
	pub fn find_telepad(
		cx: &mut Cx<'_>,
		unit: UnitRef,
		x: i32,
		y: i32,
		ask: bool,
		out: &mut Option<UnitRef>,
	) -> bool {
		let u = unit;
		let mut popup = Popup::new(cx, PopupKind::telepad);
		let mut next = y;
		let mut number = [0u8; 12];
		*out = None;
		let done = |cx: &mut Cx<'_>, popup: Popup, result: bool| {
			popup.release(cx);
			result
		};
		if !cx.gs.scenario.map.in_bounds(x, y) {
			return done(cx, popup, false);
		}
		let owner = cx.gs.units[u].owner;
		let at_screen = |cx: &Cx<'_>| cx.ui.screen_player() == owner;
		if ask && at_screen(cx) {
			popup.text(
				cx,
				str_select_telepad.get(),
				M32 as i32,
				None,
				Popup::cancel,
			);
		}
		if let Some(city) = city_at(cx.gs, x, y)
			&& City::can_teleport(cx.gs, city, u)
		{
			return done(cx, popup, true);
		}
		if !cx.gs.scenario.map.in_bounds(x, y) {
			return done(cx, popup, false);
		}
		let mut found = 0;
		let mut first = None;
		let tile = tile_at(cx.gs, x, y);
		let mut id = Stack { next: &mut next }.first(cx.gs, tile);
		while id != -1 {
			let v = find_unit(cx.gs, id);
			if let Some(v) = v
				&& cx.gs.units[v].owner == owner
				&& Unit::can_carry_by_telepad(cx.gs, v, u)
			{
				found += 1;
				if !ask {
					*out = Some(v);
					return done(cx, popup, true);
				}
				if found == 1 {
					first = Some(v);
				}
				if at_screen(cx) {
					cx.es.temp_str[0] = 0;
					let name = name_of(cx.gs, v);
					append(cx, &name);
					append(cx, str_space.get());
					append(cx, str_open_paren.get());
					let label = crate::state::labels::get(cx.gs, cx.es, labels::space_available)
						.map(<[u8]>::to_vec)
						.unwrap_or_default();
					append(cx, &label);
					append(cx, str_space.get());
					let left = (units::hit_points_left(cx.gs, v) - 1).max(0);
					write_decimal(&mut number, left);
					append(cx, &number);
					append(cx, str_close_paren.get());
					let text = cx.es.temp_str.view().to_vec();
					let v_id = cx.gs.units[v].id;
					popup.add_choice(cx, &text, v_id);
				}
			}
			id = Stack { next: &mut next }.after(cx.gs);
		}
		if found == 0 {
			return done(cx, popup, false);
		}
		if found == 1 || !at_screen(cx) {
			*out = first;
			return done(cx, popup, first.is_some());
		}
		let choice = popup.show(cx);
		let picked = find_unit(cx.gs, choice);
		*out = picked;
		done(cx, popup, picked.is_some())
	}

	/// Whether the teleport's mode may pick (x, y): land the unit's owner has
	/// explored, with a telepad of its owner's to carry it there
	/// (find_telepad, unasked).
	pub fn check_teleport_target(cx: &mut Cx<'_>, unit: UnitRef, x: i32, y: i32) -> bool {
		let mut result = None;
		let t = &cx.gs.tiles[tile_at(cx.gs, x, y)];
		if t.is_water() != 0 {
			return false;
		}
		let owner = cx.gs.units[unit].owner;
		if t.explored & bit(player(cx.gs, owner as u32).id) == 0 {
			return false;
		}
		Unit::find_telepad(cx, unit, x, y, false, &mut result)
	}

	/// The telepad its AI likes best (its vtable's unknown_2c) of its owner's
	/// units and cities, in `out_x` and `out_y` (-1 for none), and whether it
	/// can teleport there.
	pub fn find_teleport_target(
		cx: &mut Cx<'_>,
		unit: UnitRef,
		out_x: &mut i32,
		out_y: &mut i32,
	) -> bool {
		let u = unit;
		let mut telepad = None;
		*out_x = M32 as i32;
		let mut best = 0;
		*out_y = M32 as i32;
		let owner = cx.gs.units[u].owner;
		let mut id = 0;
		while id <= cx.gs.unit_list.last {
			let at = id;
			id += 1;
			let Some(v) = find_unit(cx.gs, at) else {
				continue;
			};
			if cx.gs.units[v].owner != owner || !Unit::can_carry_by_telepad(cx.gs, v, u) {
				continue;
			}
			let (vx, vy) = (cx.gs.units[v].x, cx.gs.units[v].y);
			let score = Unit::ai_site_value(cx.gs, u, vx, vy, None);
			if score <= best {
				continue;
			}
			best = score;
			*out_x = vx;
			*out_y = vy;
		}
		let mut id = 0;
		while id <= cx.gs.city_list.last {
			let at = id;
			id += 1;
			let Some(city) = find_city(cx.gs, at) else {
				continue;
			};
			if i32::from(cx.gs.cities[city].owner) != owner || !City::can_teleport(cx.gs, city, u) {
				continue;
			}
			let (cx_, cy_) = (
				i32::from(cx.gs.cities[city].x),
				i32::from(cx.gs.cities[city].y),
			);
			let score = Unit::ai_site_value(cx.gs, u, cx_, cy_, Some(city));
			if score <= best {
				continue;
			}
			best = score;
			*out_x = cx_;
			*out_y = cy_;
		}
		let (x, y) = (*out_x, *out_y);
		let map = &cx.gs.scenario.map;
		if x < 0 || x >= map.width || y < 0 || y >= map.height {
			return false;
		}
		Unit::find_telepad(cx, u, x, y, false, &mut telepad)
	}

	/// The original asks the target's tile before the unit's; a land unit may
	/// attack a land tile from the sea only as an amphibious unit with an
	/// attack that has not attacked (or has blitz). Then the target's type, or
	/// the type it is a strategy of, among the unit's type's stealth targets.
	pub fn can_stealth_attack(gs: &mut GameState, unit: UnitRef, target: UnitRef) -> bool {
		let u = unit;
		let t = scenario::unit_type(gs, gs.units[u].r#type);
		if t.unit_class == UnitType::land {
			let there =
				gs.tiles[tile_at(gs, gs.units[target].x, gs.units[target].y)].is_water() != 0;
			let here = gs.tiles[tile_at(gs, gs.units[u].x, gs.units[u].y)].is_water() != 0;
			if there {
				return false;
			}
			if here && !there {
				if !has(gs, u, UnitType::amphibious) || Unit::attack_strength(gs, u) <= 0 {
					return false;
				}
				if gs.units[u].status & has_attacked != 0 && !has(gs, u, UnitType::blitz) {
					return false;
				}
			}
		}
		let base = scenario::unit_type(gs, gs.units[target].r#type).base_type;
		let targets = &scenario::unit_type(gs, gs.units[u].r#type).stealth_targets;
		if base != -1 && targets.contains(base) {
			return true;
		}
		targets.contains(gs.units[target].r#type)
	}

	/// The target of its stealth attack on (x, y), of the player's units there
	/// that it may attack so, in `out`: none for a type without the stealth
	/// attack, a city there that stops one, or fewer than two to choose from
	/// (without `ask`, whether there are two); else the one the screen player
	/// picks by name outside a network game, or the one its AI values most
	/// (slot ai_target_value), a king at once. Whether it chose one.
	///
	/// The candidates are in a vector kept for them
	/// (stealth_target_candidates), grown to ten more than it holds when it is
	/// full. The walk's next slot starts at x, as the original's argument slot
	/// it takes.
	pub fn choose_stealth_target(
		cx: &mut Cx<'_>,
		unit: UnitRef,
		player_: i32,
		x: i32,
		y: i32,
		ask: bool,
		out: &mut Option<UnitRef>,
	) -> bool {
		let u = unit;
		let mut chooser = Popup::new(cx, PopupKind::stealth_target);
		let mut next = x;
		let fill = 0;
		let done = |cx: &mut Cx<'_>, chooser: Popup, result: bool| {
			chooser.release(cx);
			result
		};
		*out = None;
		let r#type = cx.gs.units[u].r#type;
		if scenario::unit_type(cx.gs, r#type).actions[UnitType::special_actions as usize]
			& stealth_attack
			== 0
		{
			return done(cx, chooser, false);
		}
		if let Some(city) = city_at(cx.gs, x, y)
			&& City::stops_stealth_attack(cx.gs, city)
		{
			return done(cx, chooser, false);
		}
		let popup = !is_multiplayer(cx.gs) && ask && cx.ui.screen_player() == cx.gs.units[u].owner;
		if popup {
			chooser.text(cx, str_select_assassin.get(), M32 as i32, None, 0);
		}
		if !cx.gs.scenario.map.in_bounds(x, y) {
			return done(cx, chooser, false);
		}
		let mut count = 0;
		let tile = tile_at(cx.gs, x, y);
		let mut id = Stack { next: &mut next }.first(cx.gs, tile);
		while id != -1 {
			if let Some(v) = find_unit(cx.gs, id)
				&& cx.gs.units[v].owner == player_
				&& Unit::can_stealth_attack(cx.gs, u, v)
			{
				count += 1;
				if !ask {
					if count > 1 {
						return done(cx, chooser, true);
					}
				} else {
					if popup {
						cx.es.temp_str[0] = 0;
						let name = name_of(cx.gs, v);
						append(cx, &name);
						let text = cx.es.temp_str.view().to_vec();
						let v_id = cx.gs.units[v].id;
						chooser.add_choice(cx, &text, v_id);
					}
					let candidates = &mut cx.gs.stealth_target_candidates;
					if count as u32 > candidates.len() as u32 {
						candidates.resize((count as u32 + candidates_room) as usize, fill);
					}
					candidates[(count - 1) as usize] = cx.gs.units[v].id;
				}
			}
			id = Stack { next: &mut next }.after(cx.gs);
		}
		if count <= 1 {
			return done(cx, chooser, false);
		}
		if popup {
			let choice = chooser.show(cx);
			let picked = find_unit(cx.gs, choice);
			*out = picked;
			return done(cx, chooser, picked.is_some());
		}
		// Its AI's choice: the one it values most, a king at once.
		let mut best = -1;
		for i in 0..count {
			let candidate = cx.gs.stealth_target_candidates[i as usize];
			let v = find_unit(cx.gs, candidate).expect("a candidate the walk just found");
			let value = Unit::ai_target_value(cx.gs, u, v);
			if value <= best && !type_or_army_has(cx.gs, v, UnitType::king) {
				continue;
			}
			best = value;
			*out = Some(v);
			if type_or_army_has(cx.gs, v, UnitType::king) {
				break;
			}
		}
		done(cx, chooser, out.is_some())
	}

	/// A telepad of a type with the telepad action (or bit 28 of the word) for
	/// a traveller with the teleport action whose type lists the telepad's,
	/// with more than a hit point left, within its type's range by the
	/// distances in x and y.
	pub fn can_carry_by_telepad(gs: &mut GameState, unit: UnitRef, traveller: UnitRef) -> bool {
		let telepad = unit;
		let t = scenario::unit_type(gs, gs.units[telepad].r#type);
		if t.actions[UnitType::special_actions as usize] & 0x1000_4000 == 0 {
			return false;
		}
		let range = t.telepad_range;
		let tt = scenario::unit_type(gs, gs.units[traveller].r#type);
		if tt.actions[UnitType::special_actions as usize] & 0x1000_8000 == 0 {
			return false;
		}
		if !tt.unit_telepads.contains(gs.units[telepad].r#type) {
			return false;
		}
		if units::hit_points_left(gs, telepad) - 1 <= 0 {
			return false;
		}
		if units::hit_points_left(gs, telepad) - 1 == 0 {
			return false;
		}
		let (p, q) = (&gs.units[telepad], &gs.units[traveller]);
		let d = wrapping_abs(p.y - q.y) + wrapping_abs(p.x - q.x);
		d <= range
	}

	/// Whether its owner can build a railroad at (x, y): the job's tech and its
	/// resources there.
	pub fn can_build_railroad_at(gs: &mut GameState, unit: UnitRef, x: i32, y: i32) -> bool {
		let owner = gs.units[unit].owner;
		job_tech(gs, owner, job::railroad) && job_resources(gs, owner, job::railroad, x, y)
	}

	/// Its teleport (the vtable's), onto the map only, and by a telepad within
	/// the telepad's type's range by the distances in x and y.
	pub fn teleport_by(cx: &mut Cx<'_>, unit: UnitRef, telepad: Option<UnitRef>, x: i32, y: i32) {
		let map = &cx.gs.scenario.map;
		if x < 0 || x >= map.width || y < 0 || y >= map.height {
			return;
		}
		if let Some(telepad) = telepad {
			let (u, t) = (&cx.gs.units[unit], &cx.gs.units[telepad]);
			let d = wrapping_abs(u.y - t.y) + wrapping_abs(u.x - t.x);
			if d > scenario::unit_type(cx.gs, t.r#type).telepad_range {
				return;
			}
		}
		Unit::teleport(cx, unit, x, y, telepad);
	}
}

#[cfg(test)]
mod tests {
	use super::*;

	/// Expected action flag bit lookups across action words and ids.
	#[test]
	fn actions_as_the_cpp() {
		let mut t = UnitType::default();
		t.actions = [0x7f, 0x8020, 0x1, 0x10, 0x4000];
		let answers: Vec<bool> = [
			0x1,
			0x80,
			0x1000_0020,
			0x1000_0040,
			0x2000_0001,
			0x3000_0010,
			0x4000_4000,
			0x4000_8000,
		]
		.into_iter()
		.map(|a| t.has_action(a))
		.collect();
		assert_eq!(answers, [true, false, true, false, true, true, true, false]);
	}

	#[test]
	fn action_words() {
		let mut t = UnitType::default();
		t.actions = [0x7f, 0x8020, 0, 0x10, 0x4000];
		assert!(t.has_action(0x1000_0020));
		assert!(!t.has_action(0x1000_0040));
		assert!(t.has_action(0x3000_0010));
		assert!(t.has_action(0x4000_4000));
		// A word past the five has no action.
		assert!(!t.has_action(0x5000_0010));
		assert!(!t.has_action(0xf000_0001));
	}

	#[test]
	fn int_lists() {
		let mut l = IntList::default();
		l.items.insert(0, 3, 7);
		l.count = 3;
		assert!(l.contains(7));
		assert!(!l.contains(8));
		l.count = 0;
		assert!(!l.contains(7));
	}
}
