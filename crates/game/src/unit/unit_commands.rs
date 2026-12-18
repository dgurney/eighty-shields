//! Whether a unit can carry out a command, and the queries under it: its
//! upgrade and the upgrade's cost, a captive's rescue, a great leader's
//! hurry, the airlift and the airdrop, the targets of the air missions and
//! of a rebase, the telepads and a stealth attack.
//!
//! Where the original passes the address of a local or of an argument slot
//! (the walks' next slots, a city's order, the telepad's number and its
//! result), it is a local here.

use civ3_base::crt::strings::write_decimal;
use civ3_base::literals::source::{STR_CLOSE_PAREN, STR_OPEN_PAREN, STR_SPACE};
use civ3_base::text::cstr;
use civ3_base::x86::{bit, wrapping_abs};
use civ3_engine::graphics::snippets::text_param_string;

use crate::biq::building::Building;
use crate::biq::unit_type::{IntList, UnitPrototype};
use crate::biq::worker_job::TerraformImprovement;
use crate::city::{City, CityRef};
use crate::game::clamp_int;
use crate::interface::{Popup, PopupKind};
use crate::labels;
use crate::map::Civ3World;
use crate::map::map::{city_at, first_unit_at};
use crate::net::multiplayer::is_multiplayer;
use crate::player::Leader;
use crate::replay::ReplaySystem;
use crate::state::map::tile_at;
use crate::state::units::Stack;
use crate::state::{Cx, GameState, find_city, find_unit, player, scenario};
use crate::target_finder::TargetFinder;
use crate::unit::{Unit, UnitRef, units};

const STR_SELECT_ASSASSIN: &[u8] = b"SELECT_ASSASSIN";
const STR_SELECT_TELEPAD: &[u8] = b"SELECT_TELEPAD";
const STR_THEY_TOOK_FLAG: &[u8] = b"THEY_TOOK_FLAG";

const NO_TYPE: i32 = -1;
const M32: u32 = 0xFFFF_FFFF;
/// Growth increment for the stealth attack candidate list.
const CANDIDATES_ROOM: u32 = 10;
/// The replay's kind of a captive freed.
const REPLAY_RESCUE: u8 = 9;
/// The popup's flag of a network game.
const NETWORK_POPUP: u32 = 0x4000;
/// The status bit of a unit that has attacked this turn.
const HAS_ATTACKED: u32 = 4;
/// In reverse capture the flag, a unit can pick up its own alliance's flag.
const RETURN_THE_FLAG: u32 = 0x20000;
/// Moves and hit points left are clamped to this.
const MOST_POINTS: i32 = 9999;
/// The flags of improvements a city needs for an aircraft's airlift and
/// airdrop (an airport), and for each class's upgrade (a barracks, a harbour
/// and the airport).
const AIRPORT: u32 = 0x40000;
const BARRACKS: u32 = 2;
const HARBOUR: u32 = 0x20000;
/// A building's characteristics (Building::Characteristic).
const WONDER: u32 = Building::WONDER;
const SMALL_WONDER: u32 = Building::SMALL_WONDER;
/// The wonder flag that halves the upgrade's cost (a Leonardo's Workshop),
/// and the tech flags of a great leader's sacrifice and of a precision
/// strike.
const HALVES_UPGRADES: u32 = 0x40;
const SACRIFICE_TECH: u32 = 0x10_0000;
const PRECISION_STRIKE_TECH: u32 = 0x80;
/// The tech flag that lets cities irrigate without fresh water.
const IRRIGATES_ANYWHERE: u32 = 2;
/// The improvement's costs below which a strict hurry fails: a military
/// leader's and a scientific one's.
const MILITARY_HURRY_LEAST: i32 = 100;
const SCIENTIFIC_HURRY_LEAST: i32 = 200;
const REBASE_SEARCH: u32 = TargetFinder::UNITS | TargetFinder::CITIES | TargetFinder::CARRIERS;
const AIRLIFT_SEARCH: u32 = TargetFinder::CITIES | TargetFinder::WITH_IMPROVEMENT;
/// Exclude the owner and include other players both at war and at peace.
const OTHER_PLAYERS: u32 = 0xfffe;
/// A rebase's reach in tiles per operational range, and the range of a
/// type without one.
const REBASE_REACH: i32 = 6;
const UNLIMITED_RANGE: i32 = 500;

fn has(gs: &GameState, unit: UnitRef, ability: u32) -> bool {
	Unit::has_ability(gs, unit, ability as i32)
}
fn type_has(gs: &GameState, r#type: i32, ability: u32) -> bool {
	scenario::unit_type(gs, r#type).has_ability(ability as i32)
}
/// What the original inlines of has_ability for every ability: the unit's
/// type's, or the type of its army's units.
fn type_or_army_has(gs: &GameState, unit: UnitRef, ability: u32) -> bool {
	let of_army = Unit::army_type(gs, unit);
	if type_has(gs, gs.units[unit].r#type, ability) {
		return true;
	}
	of_army != NO_TYPE && type_has(gs, of_army, ability)
}

fn improvements_with_flag(gs: &GameState, city: CityRef, flag: u32) -> i32 {
	City::count_improvements_with_flag(gs, city, flag)
}

/// The airbase of a tile with an airfield, by the tile's building id, as the
/// original looks it up in the airbases' list; none for none.
fn airbase_at(gs: &GameState, x: i32, y: i32) -> Option<crate::tile::MapBuildingRef> {
	let id = gs.tiles[tile_at(gs, x, y)].satellite_index();
	gs.airbase_list.object(i32::from(id))
}

/// Whether the player has the tech of a worker job, and the resources it
/// needs at (x, y); and whether the unit's owner can do the job where the
/// unit stands.
fn job_tech(gs: &GameState, player: i32, j: i32) -> bool {
	let tech = scenario::record(gs.scenario.worker_jobs.as_deref(), j).required_tech;
	Leader::has_tech(gs, player, tech)
}
fn job_resources(gs: &mut GameState, player: i32, j: i32, x: i32, y: i32) -> bool {
	Leader::has_terraforming_resources_at(gs, player, j, x, y)
}
fn can_do_job(cx: &mut Cx<'_>, unit_ref: UnitRef, j: i32) -> bool {
	let unit = &cx.gs.units[unit_ref];
	let (owner, x, y) = (unit.owner, unit.x, unit.y);
	Leader::can_terraform(cx, owner, j, x, y, false)
}

/// The city nearest a unit on its landmass, of its owner (find_nearest_city).
fn nearest_city(gs: &mut GameState, unit: UnitRef) -> Option<CityRef> {
	let (x, y, owner) = (gs.units[unit].x, gs.units[unit].y, gs.units[unit].owner);
	let landmass = gs.tiles[tile_at(gs, x, y)].continent();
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

/// The text of a choice of a popup, as transport_available writes a
/// transport's: strcat's onto temp_str.
fn append(cx: &mut Cx<'_>, s: &[u8]) {
	cx.es.temp_str.append(cstr::view(s));
}

/// Its owner's name of the unit: its own, or its type's.
fn name_of(gs: &GameState, unit_ref: UnitRef) -> Vec<u8> {
	let unit = &gs.units[unit_ref];
	if unit.name[0] != 0 {
		unit.name.view().to_vec()
	} else {
		scenario::unit_type(gs, unit.r#type).name.view().to_vec()
	}
}

/// The tile search for a target (path_finder_find): whether it finds one.
fn search(
	gs: &mut GameState,
	kind: u32,
	x: i32,
	y: i32,
	unit: UnitRef,
	range: u32,
	relations: u32,
) -> bool {
	let (owner, id) = (gs.units[unit].owner, gs.units[unit].id);
	TargetFinder::find(gs, kind, x, y, owner, id, range as i32, relations, 0, false) >= 0
}

/// Whether the player owns the airbase or other building on (x, y).
fn owns_building_at(gs: &GameState, unit: UnitRef, x: i32, y: i32) -> bool {
	let tile = &gs.tiles[tile_at(gs, x, y)];
	if !tile.has_airfield(0) {
		return false;
	}
	tile.satellite_owner(gs) == gs.units[unit].owner
}

/// A rebase's reach: six times its type's operational range, 500 for none.
fn rebase_reach(gs: &GameState, unit: UnitRef) -> i32 {
	let range = scenario::unit_type(gs, gs.units[unit].r#type).operational_range;
	let range = if range < 1 { UNLIMITED_RANGE } else { range };
	(range as u32).wrapping_mul(REBASE_REACH as u32) as i32
}

/// The action word of an action's id (its top 4 bits) in a type's actions:
/// a word past the type's five, which only another machine's forged command
/// asks, has no action.
fn action_word(prototype: &UnitPrototype, action: u32) -> u32 {
	prototype
		.actions
		.get((action >> 28) as usize)
		.copied()
		.unwrap_or(0)
}

impl UnitPrototype {
	/// Whether it has an action: its bit in the word of `actions` that the top
	/// 4 bits give.
	pub fn has_action(&self, action: u32) -> bool {
		action_word(self, action) & action & UnitPrototype::ACTION_BITS != 0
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
	/// Whether it can carry out a command now (UnitPrototype::Actions: the word in
	/// the top 4 bits, the action's bit below): moves left, its type's bit of
	/// the action, its place on the map first, and the action's own test.
	pub fn can_perform_action(cx: &mut Cx<'_>, unit: UnitRef, command: u32) -> bool {
		let mut slot = command as i32;
		let used = cx.gs.units[unit].moves_used;
		if clamp_int(Unit::max_move_points(cx.gs, unit) - used, 0, MOST_POINTS) <= 0 {
			return false;
		}
		let t_type = cx.gs.units[unit].r#type;
		let word = command >> 28;
		if action_word(scenario::unit_type(cx.gs, t_type), command)
			& command
			& UnitPrototype::ACTION_BITS
			== 0
		{
			return false;
		}
		let (x, y, owner) = (
			cx.gs.units[unit].x,
			cx.gs.units[unit].y,
			cx.gs.units[unit].owner,
		);
		if !cx.gs.scenario.map.in_bounds(x, y) {
			return false;
		}
		let again = |cx: &mut Cx<'_>, other: u32| Unit::can_perform_action(cx, unit, other);
		let blitzed_out = |gs: &GameState| {
			gs.units[unit].status & HAS_ATTACKED != 0 && !has(gs, unit, UnitPrototype::BLITZ)
		};

		match word {
			UnitPrototype::ORDERS => matches!(command, 1 | 2 | 4 | 8 | 0x10 | 0x20 | 0x40),
			UnitPrototype::SPECIAL_ACTIONS => match command {
				UnitPrototype::LOAD_ACTION => {
					Unit::transport_available(cx, unit, x, y, false).is_some()
				}
				UnitPrototype::UNLOAD_ACTION => {
					// Unload: what it carries, and not at sea or an army's.
					let u_id = cx.gs.units[unit].id;
					let mut n = 0;
					let mut id = first_unit_at(cx.gs, x, y, &mut slot);
					while id != -1 {
						if let Some(other_unit) = find_unit(cx.gs, id)
							&& cx.gs.units[other_unit].container == u_id
						{
							n += Unit::current_cargo(cx.gs, other_unit) + 1;
						}
						let at = slot;
						id = cx.gs.tile_units.get(at, &mut slot);
					}
					if n < 1 {
						return false;
					}
					if cx.gs.tiles[tile_at(cx.gs, x, y)].is_water() {
						return false;
					}
					!has(cx.gs, unit, UnitPrototype::ARMY)
				}
				UnitPrototype::AIRLIFT_ACTION => Unit::can_airlift(cx.gs, unit),
				UnitPrototype::PILLAGE_ACTION => {
					// Pillage: of what is built on a tile without a city or colony.
					if blitzed_out(cx.gs) {
						return false;
					}
					let here = &cx.gs.tiles[tile_at(cx.gs, x, y)];
					if here.has_city() || here.has_colony() {
						return false;
					}
					here.overlays(0) & 0x1000_001f != 0
				}
				UnitPrototype::BOMBARD_ACTION => {
					// Bombard: from land, or a ship, or a tactical missile.
					if blitzed_out(cx.gs) {
						return false;
					}
					if !cx.gs.tiles[tile_at(cx.gs, x, y)].is_water() {
						return true;
					}
					if scenario::unit_type(cx.gs, t_type).unit_class == UnitPrototype::SEA {
						return true;
					}
					type_or_army_has(cx.gs, unit, UnitPrototype::TACTICAL_MISSILE)
				}
				UnitPrototype::AIRDROP_ACTION => Unit::can_airdrop(cx.gs, unit),
				UnitPrototype::BUILD_ARMY_ACTION => {
					// Build an army: a great leader of no kind or a military one, in a
					// city, with cities enough for one more army.
					let kind = cx.gs.units[unit].leader_kind;
					let leaders = Unit::MILITARY_LEADER | Unit::SCIENTIFIC_LEADER;
					if !has(cx.gs, unit, UnitPrototype::GREAT_LEADER)
						|| (kind & leaders != 0 && kind & Unit::MILITARY_LEADER == 0)
					{
						return false;
					}
					if !cx.gs.tiles[tile_at(cx.gs, x, y)].has_city() {
						return false;
					}
					let leader = player(cx.gs, owner as u32);
					let armies = i32::from(leader.army_count);
					let needed = ((armies + 1) as u32)
						.wrapping_mul(cx.gs.scenario.rules.cities_per_army as u32)
						as i32;
					needed <= leader.city_count
				}
				UnitPrototype::HURRY_PRODUCTION_ACTION => {
					Unit::can_hurry_production(cx.gs, unit, None, false)
				}
				UnitPrototype::UPGRADE_ACTION => Unit::can_upgrade(cx.gs, unit),
				UnitPrototype::RESCUE_CAPTIVE_ACTION => Unit::can_capture_flag(cx.gs, unit),
				UnitPrototype::TELEPORT_ACTION => {
					// Teleport: from its tile's telepads, else to the best one's.
					if cx.gs.units[unit].container != -1 {
						return false;
					}
					if !scenario::unit_type(cx.gs, t_type).has_action(command) {
						return false;
					}
					let (tx, ty) = (cx.gs.teleport_x, cx.gs.teleport_y);
					if Unit::telepad_available(cx, unit, tx, ty, false).is_some() {
						return true;
					}
					let (mut tx, mut ty) = (cx.gs.teleport_x, cx.gs.teleport_y);
					let found = Unit::can_find_telepad(cx, unit, &mut tx, &mut ty);
					cx.gs.teleport_x = tx;
					cx.gs.teleport_y = ty;
					found
				}
				UnitPrototype::SACRIFICE_ACTION => {
					// Sacrifice: a hurt unit of a player, not of its own race, in a city.
					if owner == 0 {
						return false;
					}
					if has(cx.gs, unit, UnitPrototype::FLAG_UNIT) {
						return false;
					}
					if units::hit_points_left(cx.gs, unit) == 0 {
						return false;
					}
					if !Leader::has_tech_flag(cx.gs, owner, SACRIFICE_TECH) {
						return false;
					}
					if player(cx.gs, owner as u32).race == cx.gs.units[unit].race {
						return false;
					}
					city_at(cx.gs, x, y).is_some()
				}
				UnitPrototype::SCIENTIFIC_GOLDEN_AGE_ACTION => {
					// A scientific leader's age, in a city, outside one.
					if city_at(cx.gs, x, y).is_none() {
						return false;
					}
					if !has(cx.gs, unit, UnitPrototype::GREAT_LEADER) {
						return false;
					}
					if cx.gs.units[unit].leader_kind & Unit::SCIENTIFIC_LEADER == 0 {
						return false;
					}
					!Leader::is_age_of_science_active(cx.gs, owner)
				}
				_ => false,
			},
			UnitPrototype::WORKER_ACTIONS => match command {
				UnitPrototype::BUILD_COLONY_ACTION => {
					Civ3World::colony_blocked(cx.gs, x, y, owner) == 0
				}
				UnitPrototype::BUILD_CITY_ACTION => {
					Civ3World::city_site_blocked(cx.gs, x, y, owner, true) == 0
				}
				0x2000_0004 => can_do_job(cx, unit, TerraformImprovement::ROAD),
				0x2000_0008 => can_do_job(cx, unit, TerraformImprovement::RAILROAD),
				0x2000_0010 => can_do_job(cx, unit, TerraformImprovement::FORTRESS),
				0x2000_0020 => can_do_job(cx, unit, TerraformImprovement::MINE),
				0x2000_0040 => {
					if !job_tech(cx.gs, owner, TerraformImprovement::IRRIGATION) {
						return false;
					}
					can_do_job(cx, unit, TerraformImprovement::IRRIGATION)
				}
				0x2000_0080 => can_do_job(cx, unit, TerraformImprovement::CLEAR_FOREST),
				0x2000_0100 => can_do_job(cx, unit, TerraformImprovement::CLEAR_WETLANDS),
				0x2000_0200 => can_do_job(cx, unit, TerraformImprovement::PLANT_FOREST),
				0x2000_0400 => can_do_job(cx, unit, TerraformImprovement::CLEAR_DAMAGE),
				0x2000_0800 => player(cx.gs, owner as u32).city_count > 0,
				UnitPrototype::JOIN_CITY_ACTION => {
					// A city must be able to grow and have no food deficit.
					let Some(city) = city_at(cx.gs, x, y) else {
						return false;
					};
					if City::requires_improvement_to_grow(cx.gs, city) != -1 {
						return false;
					}
					cx.gs.cities[city].yields[City::FOOD_SURPLUS as usize] >= 0
				}
				0x2000_2000 => can_do_job(cx, unit, TerraformImprovement::AIRFIELD),
				0x2000_4000 => can_do_job(cx, unit, TerraformImprovement::RADAR_TOWER),
				0x2000_8000 => can_do_job(cx, unit, TerraformImprovement::OUTPOST),
				0x2001_0000 => can_do_job(cx, unit, TerraformImprovement::BARRICADE),
				_ => false,
			},
			UnitPrototype::AIR_MISSIONS => match command {
				UnitPrototype::BOMBING_MISSION => {
					cx.gs.units[unit].status & HAS_ATTACKED == 0
						|| has(cx.gs, unit, UnitPrototype::BLITZ)
				}
				UnitPrototype::RECON_MISSION
				| UnitPrototype::AIR_SUPERIORITY_MISSION
				| UnitPrototype::REBASE_MISSION => true,
				UnitPrototype::PRECISION_STRIKE_MISSION => {
					if blitzed_out(cx.gs) {
						return false;
					}
					Leader::has_tech_flag(cx.gs, owner, PRECISION_STRIKE_TECH)
				}
				_ => false,
			},
			UnitPrototype::ACTIONS_MIX => match command {
				UnitPrototype::SENTRY_ENEMY_ONLY_ACTION => again(cx, 0x40),
				0x4000_0002 => {
					if type_or_army_has(cx.gs, unit, UnitPrototype::NUCLEAR) {
						return false;
					}
					if type_or_army_has(cx.gs, unit, UnitPrototype::CRUISE_MISSILE) {
						return false;
					}
					again(cx, UnitPrototype::BOMBARD_ACTION)
				}
				0x4000_0004 => {
					if job_tech(cx.gs, owner, TerraformImprovement::ROAD)
						&& job_resources(cx.gs, owner, TerraformImprovement::ROAD, x, y)
					{
						return true;
					}
					Unit::can_build_railroad_at(cx.gs, unit, x, y)
				}
				0x4000_0008 => {
					job_tech(cx.gs, owner, TerraformImprovement::ROAD)
						&& job_resources(cx.gs, owner, TerraformImprovement::ROAD, x, y)
				}
				0x4000_0010 => {
					job_tech(cx.gs, owner, TerraformImprovement::RAILROAD)
						&& job_resources(cx.gs, owner, TerraformImprovement::RAILROAD, x, y)
				}
				0x4000_0020 => {
					if player(cx.gs, owner as u32).city_count <= 0 {
						return false;
					}
					if job_tech(cx.gs, owner, TerraformImprovement::ROAD)
						&& job_resources(cx.gs, owner, TerraformImprovement::ROAD, x, y)
					{
						return true;
					}
					job_tech(cx.gs, owner, TerraformImprovement::RAILROAD)
						&& job_resources(cx.gs, owner, TerraformImprovement::RAILROAD, x, y)
				}
				0x4000_0040 => {
					// Irrigate the nearest city's tiles: one that can grow without an
					// improvement, with fresh water near it or its owner's tech.
					let Some(city) = nearest_city(cx.gs, unit) else {
						return false;
					};
					if City::requires_improvement_to_grow(cx.gs, city) != -1 {
						return false;
					}
					let (cx_, cy_) = (
						i32::from(cx.gs.cities[city].x),
						i32::from(cx.gs.cities[city].y),
					);
					if !Leader::has_tech_flag(cx.gs, owner, IRRIGATES_ANYWHERE)
						&& !Civ3World::adjacent_to_fresh_water(cx.gs, cx_, cy_, true)
					{
						return false;
					}
					job_tech(cx.gs, owner, TerraformImprovement::IRRIGATION)
				}
				0x4000_0080 => {
					if !again(cx, 0x2000_0800) {
						return false;
					}
					job_tech(cx.gs, owner, TerraformImprovement::CLEAR_FOREST)
				}
				0x4000_0100 => {
					if !again(cx, 0x2000_0800) {
						return false;
					}
					job_tech(cx.gs, owner, TerraformImprovement::CLEAR_WETLANDS)
				}
				0x4000_0200 => {
					if !again(cx, 0x2000_0800) {
						return false;
					}
					job_tech(cx.gs, owner, TerraformImprovement::CLEAR_DAMAGE)
				}
				0x4000_0400 | 0x4000_4000 => {
					if !again(cx, 0x2000_0800) {
						return false;
					}
					nearest_city(cx.gs, unit).is_some()
				}
				0x4000_0800 => again(cx, 0x2000_0800),
				0x4000_1000 | 0x4000_2000 => {
					if type_or_army_has(cx.gs, unit, UnitPrototype::NUCLEAR) {
						return false;
					}
					if type_or_army_has(cx.gs, unit, UnitPrototype::CRUISE_MISSILE) {
						return false;
					}
					again(
						cx,
						if command == 0x4000_1000 {
							UnitPrototype::BOMBING_MISSION
						} else {
							UnitPrototype::PRECISION_STRIKE_MISSION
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
					again(cx, UnitPrototype::REBASE_MISSION)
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
		if let Some(container) = find_unit(gs, gs.units[unit].container)
			&& has(gs, container, UnitPrototype::ARMY)
		{
			return false;
		}
		let (x, y) = (gs.units[unit].x, gs.units[unit].y);
		let Some(city) = city_at(gs, x, y) else {
			return false;
		};
		let r#type = gs.units[unit].r#type;
		if City::upgrade_type(gs, city, r#type) == -1 {
			return false;
		}
		let leader = player(gs, gs.units[unit].owner as u32);
		let gold = leader.gold_rest + leader.gold_key;
		if Unit::upgrade_cost(gs, unit) > gold {
			return false;
		}
		let Some(again) = city_at(gs, x, y) else {
			return false;
		};
		match scenario::unit_type(gs, r#type).unit_class {
			UnitPrototype::LAND => improvements_with_flag(gs, again, BARRACKS) > 0,
			UnitPrototype::SEA => improvements_with_flag(gs, again, HARBOUR) > 0,
			UnitPrototype::AIR => improvements_with_flag(gs, again, AIRPORT) > 0,
			_ => false,
		}
	}

	/// The difference of the two types' costs times RULE's upgrade cost, halved
	/// by a wonder, and for a player no person plays divided by the difficulty
	/// above the third; none below 0.
	pub fn upgrade_cost(gs: &mut GameState, unit: UnitRef) -> i32 {
		let (x, y) = (gs.units[unit].x, gs.units[unit].y);
		let Some(city) = city_at(gs, x, y) else {
			return 0;
		};
		let (owner, r#type) = (gs.units[unit].owner, gs.units[unit].r#type);
		let to = City::upgrade_type(gs, city, r#type);
		if to == -1 {
			return 0;
		}
		let from_cost = Leader::unit_cost(gs, owner, r#type, false);
		let to_cost = Leader::unit_cost(gs, owner, to, false);
		let mut cost = (gs.scenario.rules.upgrade_cost as u32)
			.wrapping_mul((to_cost - from_cost) as u32) as i32;
		if Leader::count_wonders_with_flag(gs, owner, HALVES_UPGRADES, None) > 0 {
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
	pub fn can_capture_flag(gs: &GameState, unit: UnitRef) -> bool {
		if gs.units[unit].princess_race != -1 {
			return false;
		}
		let (x, y) = (gs.units[unit].x, gs.units[unit].y);
		if !gs.scenario.map.in_bounds(x, y) {
			return false;
		}
		let mut next = 0;
		let race = |player_slot: i32| player(gs, player_slot as u32).race;
		let alliance = |r: i32| gs.scenario.game_setup.civ_alliance(r);
		let u_owner = gs.units[unit].owner;
		let mut id = Stack { next: &mut next }.first(gs, tile_at(gs, x, y));
		while id != -1 {
			if let Some(other_unit) = find_unit(gs, id)
				&& has(gs, other_unit, UnitPrototype::FLAG_UNIT)
			{
				if gs.scenario.game_setup.capture_any_flag != 0 {
					return true;
				}
				let v_owner = gs.units[other_unit].owner;
				if gs.game.flags & RETURN_THE_FLAG != 0 {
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
	/// can_capture_flag asks, in the unit list's order: the replay's, the
	/// captive's race and type carried, the screen player of the captive's
	/// race told THEY_TOOK_FLAG outside the alliances' games and those that let
	/// any flag be taken; then the captive goes.
	pub fn capture_flag(cx: &mut Cx<'_>, unit: UnitRef) {
		for at in 0..=cx.gs.unit_list.last {
			let Some(other_unit) = find_unit(cx.gs, at) else {
				continue;
			};
			let gs = &*cx.gs;
			let (uu, vv) = (&gs.units[unit], &gs.units[other_unit]);
			if vv.x != uu.x || vv.y != uu.y || !has(gs, other_unit, UnitPrototype::FLAG_UNIT) {
				continue;
			}
			let race = |player_slot: i32| player(gs, player_slot as u32).race;
			let alliance = |r: i32| gs.scenario.game_setup.civ_alliance(r);
			let frees = if gs.scenario.game_setup.capture_any_flag == 1 {
				true
			} else if gs.game.flags & RETURN_THE_FLAG != 0 {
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
			ReplaySystem::log_replay_event(cx.gs, REPLAY_RESCUE, owner, ux, uy, None, 0);
			cx.gs.units[unit].princess_race = v_race as i8;
			cx.gs.units[unit].princess_type = v_type as i16;
			let screen = cx.ui.screen_player();
			let any_flag = cx.gs.scenario.game_setup.capture_any_flag != 0;
			if player(cx.gs, v_owner as u32).race == player(cx.gs, screen as u32).race
				&& cx.gs.game.flags & RETURN_THE_FLAG == 0
				&& !any_flag
			{
				let mut form = Popup::new(cx, PopupKind::Shared);
				let leader = Leader::leader_name(cx, owner);
				text_param_string(cx.es, 0, &leader, -1, -1);
				let flag = if is_multiplayer(cx.gs) {
					NETWORK_POPUP
				} else {
					0
				};
				form.text(cx, STR_THEY_TOOK_FLAG, M32 as i32, None, flag);
				form.show(cx);
				form.release(cx);
			}
			Unit::kill(cx, other_unit, 0, false, false, false, false, false, false);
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
		let Some(city) = city.or_else(|| city_at(gs, gs.units[unit].x, gs.units[unit].y)) else {
			return false;
		};
		let order = gs.cities[city].order;
		if order.r#type != City::IMPROVEMENT {
			return false;
		}
		let building = order.id;
		let improvement = scenario::building(gs, building);
		let (characteristics, spaceship_part) =
			(improvement.characteristics, improvement.spaceship_part);
		let wonderish = characteristics & (WONDER | SMALL_WONDER) != 0;
		let owner = gs.units[unit].owner;
		let kind = gs.units[unit].leader_kind;
		if has(gs, unit, UnitPrototype::GREAT_LEADER)
			&& kind & (Unit::MILITARY_LEADER | Unit::SCIENTIFIC_LEADER) == 0
		{
			return wonderish || spaceship_part != -1;
		}
		if has(gs, unit, UnitPrototype::GREAT_LEADER) && kind & Unit::MILITARY_LEADER != 0 {
			if characteristics & SMALL_WONDER == 0 && wonderish {
				return false;
			}
			return !(strict
				&& !wonderish
				&& Leader::improvement_cost(gs, owner, building, false) < MILITARY_HURRY_LEAST);
		}
		if !type_or_army_has(gs, unit, UnitPrototype::GREAT_LEADER) {
			return false;
		}
		if kind & Unit::SCIENTIFIC_LEADER == 0 {
			return false;
		}
		!(strict
			&& !wonderish
			&& Leader::improvement_cost(gs, owner, building, false) < SCIENTIFIC_HURRY_LEAST)
	}

	/// From a city with an airport that has not airlifted this turn, or an
	/// airfield whose airbase has not.
	pub fn can_airlift(gs: &GameState, unit: UnitRef) -> bool {
		let (x, y) = (gs.units[unit].x, gs.units[unit].y);
		if let Some(city) = city_at(gs, x, y)
			&& improvements_with_flag(gs, city, AIRPORT) > 0
			&& gs.cities[city].status & City::AIRLIFTED == 0
		{
			return true;
		}
		if !gs.tiles[tile_at(gs, x, y)].has_airfield(0) {
			return false;
		}
		airbase_at(gs, x, y).is_some_and(|base| gs.map_buildings[base].airlifted == 0)
	}

	/// An aircraft that carries something, or a unit that has not moved, in a
	/// city with an airport or on an airfield. The walk's next slot is a
	/// local.
	pub fn can_airdrop(gs: &mut GameState, unit: UnitRef) -> bool {
		let (x, y, u_id) = (gs.units[unit].x, gs.units[unit].y, gs.units[unit].id);
		if scenario::unit_type(gs, gs.units[unit].r#type).unit_class == UnitPrototype::AIR {
			let mut next = 0;
			let mut n = 0;
			let mut id = first_unit_at(gs, x, y, &mut next);
			while id != -1 {
				if let Some(other_unit) = find_unit(gs, id)
					&& gs.units[other_unit].container == u_id
				{
					n += Unit::current_cargo(gs, other_unit) + 1;
				}
				let at = next;
				id = gs.tile_units.get(at, &mut next);
			}
			return n > 0;
		}
		if let Some(city) = city_at(gs, x, y)
			&& gs.units[unit].moves_used == 0
			&& improvements_with_flag(gs, city, AIRPORT) > 0
		{
			return true;
		}
		if !gs.tiles[tile_at(gs, x, y)].has_airfield(0) {
			return false;
		}
		airbase_at(gs, x, y).is_some() && gs.units[unit].moves_used == 0
	}

	/// Not water its owner has explored, nor a tile the search finds a holder
	/// of.
	pub fn valid_airdrop_target(gs: &mut GameState, unit: UnitRef, x: i32, y: i32) -> bool {
		let tile = &gs.tiles[tile_at(gs, x, y)];
		if tile.is_water() && tile.explored & bit(player(gs, gs.units[unit].owner as u32).id) != 0 {
			return false;
		}
		!search(gs, TargetFinder::UNITS, x, y, unit, 0, OTHER_PLAYERS)
	}

	/// An airfield of its owner's, or a tile the search finds: a city with an
	/// airport (the search's building flags).
	pub fn valid_airlift_target(gs: &mut GameState, unit: UnitRef, x: i32, y: i32) -> bool {
		if owns_building_at(gs, unit, x, y) {
			return true;
		}
		gs.target_finder.improvement_flags = AIRPORT;
		search(gs, AIRLIFT_SEARCH, x, y, unit, 0, TargetFinder::OWN)
	}

	/// The search's argument is the same whether the unit has ability 3 or
	/// not.
	pub fn valid_precision_bombing_target(
		gs: &mut GameState,
		unit: UnitRef,
		x: i32,
		y: i32,
	) -> bool {
		search(gs, TargetFinder::CITIES, x, y, unit, 0, OTHER_PLAYERS)
	}

	/// Within six times its type's operational range (500 for none), by the sum
	/// of the distances in x and y halved, the short way round where the map
	/// wraps.
	pub fn within_rebase_range(gs: &mut GameState, unit: UnitRef, x: i32, y: i32) -> bool {
		let unit_data = &gs.units[unit];
		let map = &gs.scenario.map;
		let mut dx = wrapping_abs(x - unit_data.x);
		let mut dy = wrapping_abs(y - unit_data.y);
		if map.wrap_flags & Civ3World::WRAPS_X != 0 && dx > map.width / 2 {
			dx = map.width - dx;
		}
		if map.wrap_flags & Civ3World::WRAPS_Y != 0 && dy > map.height / 2 {
			dy = map.height - dy;
		}
		(dx + dy) / 2 <= rebase_reach(gs, unit)
	}

	/// In range by the map's distances, then an airfield of its owner's or a
	/// tile the search finds.
	pub fn valid_rebase_target(gs: &mut GameState, unit: UnitRef, x: i32, y: i32) -> bool {
		let (ux, uy) = (gs.units[unit].x, gs.units[unit].y);
		let map = &gs.scenario.map;
		let dx = map.distance_x(x, ux);
		let dy = map.distance_y(y, uy);
		if (dy + dx) / 2 > rebase_reach(gs, unit) {
			return false;
		}
		if owns_building_at(gs, unit, x, y) {
			return true;
		}
		search(gs, REBASE_SEARCH, x, y, unit, 0, TargetFinder::OWN)
	}

	/// A telepad on (x, y) for the unit: a city's that it may use, else a
	/// unit's of its owner (can_teleport_this), the first or, with `ask`
	/// for the player at the screen, the one picked of several, whose
	/// choices name each with its hit points less one: the telepad's unit
	/// (none for a city's), or none where there is no telepad. The walk's
	/// next slot starts at y, as the original's argument slot it takes; the
	/// number's text is a local of the frame, whose original 4 bytes a
	/// number of four digits or more runs past.
	pub fn telepad_available(
		cx: &mut Cx<'_>,
		unit: UnitRef,
		x: i32,
		y: i32,
		ask: bool,
	) -> Option<Option<UnitRef>> {
		let mut popup = Popup::new(cx, PopupKind::Telepad);
		let mut next = y;
		let mut number = [0u8; 12];
		let done = |cx: &mut Cx<'_>, popup: Popup, result: Option<Option<UnitRef>>| {
			popup.release(cx);
			result
		};
		if !cx.gs.scenario.map.in_bounds(x, y) {
			return done(cx, popup, None);
		}
		let owner = cx.gs.units[unit].owner;
		let at_screen = |cx: &Cx<'_>| cx.ui.screen_player() == owner;
		if ask && at_screen(cx) {
			popup.text(cx, STR_SELECT_TELEPAD, M32 as i32, None, Popup::CANCEL);
		}
		if let Some(city) = city_at(cx.gs, x, y)
			&& City::can_teleport(cx.gs, city, unit)
		{
			return done(cx, popup, Some(None));
		}
		if !cx.gs.scenario.map.in_bounds(x, y) {
			return done(cx, popup, None);
		}
		let mut found = 0;
		let mut first = None;
		let tile = tile_at(cx.gs, x, y);
		let mut id = Stack { next: &mut next }.first(cx.gs, tile);
		while id != -1 {
			let v = find_unit(cx.gs, id);
			if let Some(v) = v
				&& cx.gs.units[v].owner == owner
				&& Unit::can_teleport_this(cx.gs, v, unit)
			{
				found += 1;
				if !ask {
					return done(cx, popup, Some(Some(v)));
				}
				if found == 1 {
					first = Some(v);
				}
				if at_screen(cx) {
					cx.es.temp_str[0] = 0;
					let name = name_of(cx.gs, v);
					append(cx, &name);
					append(cx, STR_SPACE.get());
					append(cx, STR_OPEN_PAREN.get());
					let label = crate::state::labels::get(cx.gs, cx.es, labels::SPACE_AVAILABLE)
						.map(<[u8]>::to_vec)
						.unwrap_or_default();
					append(cx, &label);
					append(cx, STR_SPACE.get());
					let left = (units::hit_points_left(cx.gs, v) - 1).max(0);
					write_decimal(&mut number, left);
					append(cx, &number);
					append(cx, STR_CLOSE_PAREN.get());
					let text = cx.es.temp_str.view().to_vec();
					let v_id = cx.gs.units[v].id;
					popup.add_choice(cx, &text, v_id);
				}
			}
			id = Stack { next: &mut next }.after(cx.gs);
		}
		if found == 0 {
			return done(cx, popup, None);
		}
		if found == 1 || !at_screen(cx) {
			return done(cx, popup, first.map(Some));
		}
		let choice = popup.show(cx);
		let picked = find_unit(cx.gs, choice);
		done(cx, popup, picked.map(Some))
	}

	/// Whether the teleport's mode may pick (x, y): land the unit's owner has
	/// explored, with a telepad of its owner's to carry it there
	/// (telepad_available, unasked).
	pub fn valid_teleport_target(cx: &mut Cx<'_>, unit: UnitRef, x: i32, y: i32) -> bool {
		let tile = &cx.gs.tiles[tile_at(cx.gs, x, y)];
		if tile.is_water() {
			return false;
		}
		let owner = cx.gs.units[unit].owner;
		if tile.explored & bit(player(cx.gs, owner as u32).id) == 0 {
			return false;
		}
		Unit::telepad_available(cx, unit, x, y, false).is_some()
	}

	/// The telepad the AI rates highest by site value among its owner's
	/// units and cities, in `out_x` and `out_y` (-1 for none), and whether it
	/// can teleport there.
	pub fn can_find_telepad(
		cx: &mut Cx<'_>,
		unit: UnitRef,
		out_x: &mut i32,
		out_y: &mut i32,
	) -> bool {
		*out_x = M32 as i32;
		let mut best = 0;
		*out_y = M32 as i32;
		let owner = cx.gs.units[unit].owner;
		for at in 0..=cx.gs.unit_list.last {
			let Some(other_unit) = find_unit(cx.gs, at) else {
				continue;
			};
			if cx.gs.units[other_unit].owner != owner
				|| !Unit::can_teleport_this(cx.gs, other_unit, unit)
			{
				continue;
			}
			let (vx, vy) = (cx.gs.units[other_unit].x, cx.gs.units[other_unit].y);
			let score = Unit::ai_teleport_value(cx.gs, unit, vx, vy);
			if score <= best {
				continue;
			}
			best = score;
			*out_x = vx;
			*out_y = vy;
		}
		for at in 0..=cx.gs.city_list.last {
			let Some(city) = find_city(cx.gs, at) else {
				continue;
			};
			if i32::from(cx.gs.cities[city].owner) != owner
				|| !City::can_teleport(cx.gs, city, unit)
			{
				continue;
			}
			let (cx_, cy_) = (
				i32::from(cx.gs.cities[city].x),
				i32::from(cx.gs.cities[city].y),
			);
			let score = Unit::ai_teleport_value(cx.gs, unit, cx_, cy_);
			if score <= best {
				continue;
			}
			best = score;
			*out_x = cx_;
			*out_y = cy_;
		}
		let (x, y) = (*out_x, *out_y);
		if !cx.gs.scenario.map.in_bounds(x, y) {
			return false;
		}
		Unit::telepad_available(cx, unit, x, y, false).is_some()
	}

	/// The original asks the target's tile before the unit's; a land unit may
	/// attack a land tile from the sea only as an amphibious unit with an
	/// attack that has not attacked (or has blitz). Then the target's type, or
	/// the type it is a strategy of, among the unit's type's stealth targets.
	pub fn can_stealth_attack(gs: &mut GameState, unit: UnitRef, target: UnitRef) -> bool {
		let t = scenario::unit_type(gs, gs.units[unit].r#type);
		if t.unit_class == UnitPrototype::LAND {
			let there = gs.tiles[tile_at(gs, gs.units[target].x, gs.units[target].y)].is_water();
			let here = gs.tiles[tile_at(gs, gs.units[unit].x, gs.units[unit].y)].is_water();
			if there {
				return false;
			}
			if here && !there {
				if !has(gs, unit, UnitPrototype::AMPHIBIOUS) || Unit::attack_strength(gs, unit) <= 0
				{
					return false;
				}
				if gs.units[unit].status & HAS_ATTACKED != 0 && !has(gs, unit, UnitPrototype::BLITZ)
				{
					return false;
				}
			}
		}
		let base = scenario::unit_type(gs, gs.units[target].r#type).base_type;
		let targets = &scenario::unit_type(gs, gs.units[unit].r#type).stealth_targets;
		if base != -1 && targets.contains(base) {
			return true;
		}
		targets.contains(gs.units[target].r#type)
	}

	/// The target of its stealth attack on (x, y), of the player's units there
	/// that it may attack so: none for a type without the stealth attack, a
	/// city there that stops one, or fewer than two to choose from; else the
	/// one the screen player picks by name outside a network game, or the one
	/// its AI values most (slot ai_assassin_target_value), a king at once.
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
	) -> Option<UnitRef> {
		let mut chooser = Popup::new(cx, PopupKind::StealthTarget);
		let target = stealth_target(cx, &mut chooser, unit, player_, x, y);
		chooser.release(cx);
		target
	}

	/// A telepad of a type with the telepad action (or bit 28 of the word) for
	/// a traveller with the teleport action whose type lists the telepad's,
	/// with more than a hit point left, within its type's range by the
	/// distances in x and y.
	pub fn can_teleport_this(gs: &mut GameState, unit: UnitRef, traveller: UnitRef) -> bool {
		let telepad = unit;
		let prototype = scenario::unit_type(gs, gs.units[telepad].r#type);
		if prototype.actions[UnitPrototype::SPECIAL_ACTIONS as usize]
			& UnitPrototype::TELEPAD_ACTION
			== 0
		{
			return false;
		}
		let range = prototype.telepad_range;
		let tt = scenario::unit_type(gs, gs.units[traveller].r#type);
		if tt.actions[UnitPrototype::SPECIAL_ACTIONS as usize] & UnitPrototype::TELEPORT_ACTION == 0
		{
			return false;
		}
		if !tt.unit_telepads.contains(gs.units[telepad].r#type) {
			return false;
		}
		if units::hit_points_left(gs, telepad) - 1 <= 0 {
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
		job_tech(gs, owner, TerraformImprovement::RAILROAD)
			&& job_resources(gs, owner, TerraformImprovement::RAILROAD, x, y)
	}

	/// Its teleport (the vtable's), onto the map only, and by a telepad within
	/// the telepad's type's range by the distances in x and y.
	pub fn teleport_to_telepad(
		cx: &mut Cx<'_>,
		unit: UnitRef,
		telepad: Option<UnitRef>,
		x: i32,
		y: i32,
	) {
		if !cx.gs.scenario.map.in_bounds(x, y) {
			return;
		}
		if let Some(telepad) = telepad {
			let (unit_data, t) = (&cx.gs.units[unit], &cx.gs.units[telepad]);
			let d = wrapping_abs(unit_data.y - t.y) + wrapping_abs(unit_data.x - t.x);
			if d > scenario::unit_type(cx.gs, t.r#type).telepad_range {
				return;
			}
		}
		Unit::ai_teleport_unit(cx, unit, x, y, telepad);
	}
}

/// choose_stealth_target's choice, with its popup.
fn stealth_target(
	cx: &mut Cx<'_>,
	chooser: &mut Popup,
	unit: UnitRef,
	player_: i32,
	x: i32,
	y: i32,
) -> Option<UnitRef> {
	let mut next = x;
	let r#type = cx.gs.units[unit].r#type;
	if scenario::unit_type(cx.gs, r#type).actions[UnitPrototype::SPECIAL_ACTIONS as usize]
		& UnitPrototype::STEALTH_ATTACK_ACTION
		== 0
	{
		return None;
	}
	if let Some(city) = city_at(cx.gs, x, y)
		&& City::stops_stealth_attack(cx.gs, city)
	{
		return None;
	}
	let popup = !is_multiplayer(cx.gs) && cx.ui.screen_player() == cx.gs.units[unit].owner;
	if popup {
		chooser.text(cx, STR_SELECT_ASSASSIN, M32 as i32, None, 0);
	}
	if !cx.gs.scenario.map.in_bounds(x, y) {
		return None;
	}
	let mut count = 0;
	let tile = tile_at(cx.gs, x, y);
	let mut id = Stack { next: &mut next }.first(cx.gs, tile);
	while id != -1 {
		if let Some(other_unit) = find_unit(cx.gs, id)
			&& cx.gs.units[other_unit].owner == player_
			&& Unit::can_stealth_attack(cx.gs, unit, other_unit)
		{
			count += 1;
			if popup {
				cx.es.temp_str[0] = 0;
				let name = name_of(cx.gs, other_unit);
				append(cx, &name);
				let text = cx.es.temp_str.view().to_vec();
				let v_id = cx.gs.units[other_unit].id;
				chooser.add_choice(cx, &text, v_id);
			}
			let candidates = &mut cx.gs.stealth_target_candidates;
			if count > candidates.len() {
				candidates.resize(count + CANDIDATES_ROOM as usize, 0);
			}
			candidates[count - 1] = cx.gs.units[other_unit].id;
		}
		id = Stack { next: &mut next }.after(cx.gs);
	}
	if count <= 1 {
		return None;
	}
	if popup {
		let choice = chooser.show(cx);
		return find_unit(cx.gs, choice);
	}
	// Its AI's choice: the one it values most, a king at once.
	let mut best = -1;
	let mut target = None;
	for i in 0..count {
		let candidate = cx.gs.stealth_target_candidates[i];
		let other_unit = find_unit(cx.gs, candidate).expect("a candidate the walk just found");
		let value = Unit::ai_assassin_target_value(cx.gs, unit, other_unit);
		if value <= best && !type_or_army_has(cx.gs, other_unit, UnitPrototype::KING) {
			continue;
		}
		best = value;
		target = Some(other_unit);
		if type_or_army_has(cx.gs, other_unit, UnitPrototype::KING) {
			break;
		}
	}
	target
}

#[cfg(test)]
mod tests {
	use super::*;

	/// Expected action flag bit lookups across action words and ids.
	#[test]
	fn unit_actions_match_expected() {
		let t = UnitPrototype {
			actions: [0x7f, 0x8020, 0x1, 0x10, 0x4000],
			..UnitPrototype::default()
		};
		let answers: Vec<bool> = [
			0x1,
			0x80,
			UnitPrototype::AIRDROP_ACTION,
			UnitPrototype::BUILD_ARMY_ACTION,
			UnitPrototype::BUILD_COLONY_ACTION,
			UnitPrototype::PRECISION_STRIKE_MISSION,
			0x4000_4000,
			0x4000_8000,
			// A word past the five has no action.
			0x5000_0010,
			0xf000_0001,
		]
		.into_iter()
		.map(|a| t.has_action(a))
		.collect();
		assert_eq!(
			answers,
			[
				true, false, true, false, true, true, true, false, false, false
			]
		);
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
