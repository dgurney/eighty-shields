//! AI city vtable slots (City::Slot): whether it keeps a defender of a type,
//! whether it has enough defenders, a polluted tile of its own, the tile it
//! gives up first and its citizens' assignment, the tiles without a
//! worker's job, its supported units, the rush of its unit, the wonder it
//! takes over, the capture-the-flag games' flags it holds and a unit it
//! counts; and the value of a tile they weigh (0x0042b670).

use civ3_base::x86::bit;

use crate::ai::ai_movement::strategy;
use crate::biq::building::Building;
use crate::biq::government::GovernmentType;
use crate::biq::unit_type::UnitPrototype;
use crate::city::{Citizen, City, CityOrder, CityRef};
use crate::map::Civ3World;
use crate::map::map::neighbor_offset;
use crate::map::occupancy::count_units_at;
use crate::player::Leader;
use crate::state::units::Stack;
use crate::state::{Cx, GameState, find_unit, player, scenario};
use crate::unit::{Unit, UnitRef};

const AREA_TILES: i32 = 21;
// The first four governor options control citizen management and the
// weights assigned to food, shields, and commerce.
const MANAGES_CITIZENS: u32 = 1;
const EMPHASISES_FOOD: u32 = 2;
const EMPHASISES_SHIELDS: u32 = 4;
const EMPHASISES_COMMERCE: u32 = 8;
// The yields' kinds square_yield takes.
const FOOD: i32 = 0;
const SHIELDS: i32 = 1;
const COMMERCE: i32 = 2;
// The corruption of a government that takes no shields or commerce
// [guess: anarchy's], and the hurrying of one that rushes with citizens.
const CATASTROPHIC: i32 = 4;
// The units count_units_at counts as defenders, of the owner's.
const DEFENDERS_FILTER: u32 = 3;
// The capture-the-flag games (Game::flags); the AI strategies (bits) of
// offence and defence.
const FLAG_GAMES: u32 = 0x24000;
const OFFENCE_STRATEGY: i32 = 0;
const DEFENCE_STRATEGY: i32 = 1;
// The small wonder flag of larger armies (Building's builds_larger_armies).
const LARGER_ARMIES: u32 = 1 << 2;
// The most swaps of a worked tile for a better one.
const MOST_SWAPS: i32 = 100;

fn government(gs: &GameState, city: CityRef) -> &GovernmentType {
	scenario::government(gs, player(gs, u32::from(gs.cities[city].owner)).government)
}

fn min_defenders(gs: &mut GameState, city: CityRef) -> i32 {
	City::ai_min_defenders(gs, city)
}

fn place(gs: &GameState, city: CityRef) -> (i32, i32) {
	let city_data = &gs.cities[city];
	(i32::from(city_data.x), i32::from(city_data.y))
}

fn defenders_here(gs: &mut GameState, city: CityRef) -> i32 {
	let (x, y) = place(gs, city);
	count_units_at(gs, x, y, DEFENDERS_FILTER, 1, -1, -1)
}

/// The `k`th tile around the city (neighbor_offset into the frame's dx and
/// dy), wrapped where the map wraps that way; inlined or by the map's
/// wrap_x and wrap_y, which give the same.
fn around(gs: &GameState, city: CityRef, k: i32) -> (i32, i32) {
	let map = &gs.scenario.map;
	let (cx_, cy_) = place(gs, city);
	let (dx, dy) = neighbor_offset(k);
	(map.wrap_x(cx_ + dx), map.wrap_y(cy_ + dy))
}

/// The room a ship or aircraft has left: its type's capacity, one more for
/// an army of a player with a larger armies' small wonder, less what it
/// carries.
fn room(gs: &GameState, unit: UnitRef) -> i32 {
	let mut capacity = scenario::unit_type(gs, gs.units[unit].r#type).capacity;
	if Unit::has_ability(gs, unit, UnitPrototype::ARMY as i32)
		&& Leader::count_wonders_with_small_flag(gs, gs.units[unit].owner, LARGER_ARMIES, None) > 0
	{
		capacity += 1;
	}
	capacity - Unit::current_cargo(gs, unit)
}

/// Moving workers during one assignment changes the food balance,
/// but leaves each tile's yields and the city's growth limit fixed.
#[derive(Clone, Copy)]
struct TileValue {
	food: i32,
	shields: i32,
	commerce: i32,
	grows: bool,
}

impl TileValue {
	fn new(gs: &mut GameState, city: CityRef, x: i32, y: i32) -> Self {
		let productive = government(gs, city).corruption != CATASTROPHIC;
		let shields = if productive && City::order_cost(gs, city) > gs.cities[city].shields {
			City::square_yield(gs, city, SHIELDS, x, y)
		} else {
			0
		};
		let commerce = if productive {
			City::square_yield(gs, city, COMMERCE, x, y)
		} else {
			0
		};
		Self {
			food: City::square_yield(gs, city, FOOD, x, y),
			shields,
			commerce,
			grows: City::requires_improvement_to_grow(gs, city) == -1,
		}
	}

	fn score(&self, gs: &GameState, city: CityRef, food_needed: i32) -> i32 {
		let mut left = gs.cities[city].yields[City::FOOD_SURPLUS as usize] - food_needed;
		if self.grows {
			left -= 2;
		}
		let governor = gs.cities[city].governor;
		let emphasis = if governor & EMPHASISES_FOOD != 0 {
			4
		} else {
			1
		};
		let growth = if self.grows { 4 * emphasis } else { 0 };
		if left < 0 {
			let covering = self.food - (left + self.food).max(0);
			return growth * (self.food - covering)
				+ covering * 16
				+ self.shields * 4
				+ self.commerce;
		}
		let shields = if governor & EMPHASISES_SHIELDS != 0 {
			0x40
		} else {
			0x10
		};
		let commerce = if governor & EMPHASISES_COMMERCE != 0 {
			4
		} else {
			1
		};
		self.shields * shields + self.commerce * commerce + growth * self.food
	}
}

#[derive(Default)]
struct WorkerTiles {
	values: [Option<TileValue>; AREA_TILES as usize],
}

impl WorkerTiles {
	fn value(&mut self, gs: &mut GameState, city: CityRef, k: i32, x: i32, y: i32) -> TileValue {
		*self.values[k as usize].get_or_insert_with(|| TileValue::new(gs, city, x, y))
	}

	fn best_free(&mut self, gs: &mut GameState, city: CityRef) -> Option<(i32, TileValue)> {
		let (mut most, mut chosen) = (0, None);
		for k in 1..AREA_TILES {
			let (x, y) = around(gs, city, k);
			if !gs.scenario.map.in_bounds(x, y)
				|| gs.tiles[gs.scenario.map.tile_at(gs, x, y)].city_area != -1
			{
				continue;
			}
			if !City::controls_tile(gs, city, k, true) {
				continue;
			}
			let value = self.value(gs, city, k, x, y);
			let v = value.score(gs, city, 0);
			if v > most {
				most = v;
				chosen = Some((k, value));
			}
		}
		chosen
	}

	fn worst_worked(&mut self, gs: &mut GameState, city: CityRef) -> Option<(i32, TileValue)> {
		let (mut least, mut chosen) = (9999, None);
		let id = gs.cities[city].id;
		for k in 1..AREA_TILES {
			let (x, y) = around(gs, city, k);
			if !gs.scenario.map.in_bounds(x, y) {
				continue;
			}
			if i32::from(gs.tiles[gs.scenario.map.tile_at(gs, x, y)].city_area) != id {
				continue;
			}
			let value = self.value(gs, city, k, x, y);
			let v = value.score(gs, city, value.food);
			if v < least {
				least = v;
				chosen = Some((k, value));
			}
		}
		chosen
	}
}

impl City {
	/// The value of a tile (x, y) the city could work, the city short of
	/// `food_needed` food: its food weighed only where growth needs no
	/// improvement (four times as much with the governor's food emphasis), its
	/// shields toward an order that still costs more and its commerce by the
	/// governor's emphases (none under a catastrophic corruption's
	/// government); a starving city weighs the food that covers its shortfall
	/// above all.
	pub fn ai_tile_value(
		gs: &mut GameState,
		city: CityRef,
		x: i32,
		y: i32,
		food_needed: i32,
	) -> i32 {
		TileValue::new(gs, city, x, y).score(gs, city, food_needed)
	}

	/// Slot ai_guard: whether a defender of `type` stays in it: where it has
	/// no more defenders than it wants, or nothing better to build, yes; for a
	/// type of less defence than its best, no; else whether its defensive
	/// units on its tile not escorting and as strong as the best are no more
	/// than it wants.
	pub fn ai_guard(gs: &mut GameState, city: CityRef, r#type: i32) -> bool {
		if defenders_here(gs, city) <= min_defenders(gs, city) {
			return true;
		}
		let best = City::ai_best_defensive_land_unit(gs, city, false, false);
		if best == -1 {
			return true;
		}
		if scenario::unit_type(gs, r#type).defence < scenario::unit_type(gs, best).defence {
			return false;
		}
		let mut strong = 0;
		let (x, y) = place(gs, city);
		if gs.scenario.map.in_bounds(x, y) {
			let mut next = 0;
			let mut walk = Stack { next: &mut next };
			let tile = gs.scenario.map.tile_at(gs, x, y);
			let mut id = walk.first(gs, tile);
			while id != -1 {
				if let Some(unit) = find_unit(gs, id)
					&& strategy(gs, gs.units[unit].r#type, DEFENCE_STRATEGY)
					&& gs.units[unit].protected_unit() == -1
					&& Unit::defence_strength(gs, unit) >= scenario::unit_type(gs, best).defence
				{
					strong += 1;
				}
				id = walk.after(gs);
			}
		}
		strong <= min_defenders(gs, city)
	}

	/// Slot ai_is_polluted: whether a tile of its area that it controls has
	/// pollution or craters (none for player 0, the slot's argument).
	pub fn ai_is_polluted(gs: &mut GameState, city: CityRef) -> bool {
		for k in 1..AREA_TILES {
			let (x, y) = around(gs, city, k);
			if !gs.scenario.map.in_bounds(x, y) {
				continue;
			}
			if !City::controls_tile(gs, city, k, true) {
				continue;
			}
			if gs.tiles[gs.scenario.map.tile_at(gs, x, y)].can_be_cleaned_up(0) {
				return true;
			}
		}
		false
	}

	/// Slot ai_employ_citizens (`keep`): its citizens put to work anew. Unless a
	/// person's city not under the governor's management keeps them, its
	/// specialists go back and every tile it works is given up, else those it
	/// no longer controls; its idle citizens work the best free tiles it
	/// controls (ai_tile_value). A managed city then makes entertainers while
	/// it has more unhappy citizens than happy, and swaps its worst worked
	/// tile for a better free one, up to 100 times. Idle citizens left are
	/// made specialists of the most luxury, science and tax that its owner's
	/// techs allow, science or tax first by what its research wants, or of
	/// none.
	pub fn ai_employ_citizens(gs: &mut GameState, city: CityRef, keep: bool) {
		let own = i32::from(gs.cities[city].owner);
		let human = gs.game.human_players & bit(player(gs, own as u32).id) != 0;
		let managed =
			!human || keep || gs.cities[city].governor & MANAGES_CITIZENS == MANAGES_CITIZENS;
		// Whether its specialists should bring science before tax.
		let leader = player(gs, own as u32);
		let research = leader.research;
		let mut science = research != gs.scenario.tech_count
			&& leader.tax_rate > leader.science_rate
			&& Leader::tech_turns_left(gs, own, research, false)
				> gs.scenario.rules.min_research_turns;
		if human {
			if science {
				if player(gs, own as u32).science_rate == 0 {
					science = false;
				}
			} else if player(gs, own as u32).tax_rate == 0 {
				science = true;
			}
		}
		if managed {
			let specialists = gs.cities[city].population.specialists;
			City::decrement_specialists(gs, city, specialists, -1);
		}
		let id = gs.cities[city].id;
		let mut changed = false;
		for k in 1..AREA_TILES {
			if !managed && City::controls_tile(gs, city, k, true) {
				continue;
			}
			let (x, y) = around(gs, city, k);
			if !gs.scenario.map.in_bounds(x, y) {
				continue;
			}
			if i32::from(gs.tiles[gs.scenario.map.tile_at(gs, x, y)].city_area) == id {
				changed |= City::release_worker(gs, city, k);
			}
		}
		if changed {
			City::update_food_consumption(gs, city);
		}
		let mut tiles = WorkerTiles::default();
		while City::idle_workers(gs, city) > 0
			&& let Some((k, _)) = tiles.best_free(gs, city)
		{
			City::assign_worker(gs, city, k);
			changed = true;
			City::update_food_consumption(gs, city);
		}
		// The first choice that depends on the new moods is whether
		// the city needs an entertainer.
		if changed {
			City::base_compute(gs, city);
		}
		if managed {
			let entertainer = City::best_specialist_for(gs, city, 0);
			loop {
				let unhappy = City::citizens_in_mood(gs, city, Citizen::UNHAPPY);
				if City::citizens_in_mood(gs, city, Citizen::HAPPY) >= unhappy
					|| City::make_specialists(gs, city, 1, false, entertainer, |gs| {
						tiles.worst_worked(gs, city).map_or(0, |(k, _)| k)
					}) == 0
				{
					break;
				}
			}
			for _ in 0..MOST_SWAPS {
				let Some((worst, current)) = tiles.worst_worked(gs, city) else {
					break;
				};
				let Some((better, candidate)) = tiles.best_free(gs, city) else {
					break;
				};
				let gain = candidate.score(gs, city, current.food);
				let kept = current.score(gs, city, current.food);
				if gain <= kept {
					break;
				}
				City::remove_working_tile(gs, city, worst);
				City::add_working_tile(gs, city, better);
			}
		}
		// The specialist ranking depends only on the owner's techs
		// and the research preference chosen above.
		let idle = City::idle_workers(gs, city);
		if idle > 0 {
			let (mut most, mut chosen) = (0, None);
			for k in 0..gs.scenario.citizen_count {
				let z = scenario::record(gs.scenario.citizens.as_deref(), k);
				let (required_tech, research, tax, luxury) =
					(z.required_tech, z.research, z.tax, z.luxury);
				if !Leader::has_tech(gs, own, required_tech) {
					continue;
				}
				let (first, second) = if science {
					(research, tax)
				} else {
					(tax, research)
				};
				let v = luxury + (second + first * 2) * 2;
				if v > most {
					most = v;
					chosen = Some(k);
				}
			}
			City::increment_specialists(gs, city, idle, true, chosen.unwrap_or(-1));
		}
	}

	/// Slot ai_good_for_treasure_watch (`unit`, or none for `type`'s): whether the AI counts
	/// it: a land unit that captures no one, can rescue none and can defend,
	/// of offence or defence (for a type, one of defence above 0); a ship or
	/// an aircraft with room left (for a type, of a capacity above 0).
	pub fn ai_good_for_treasure_watch(
		gs: &mut GameState,
		unit: Option<UnitRef>,
		r#type: i32,
	) -> bool {
		let prototype = scenario::unit_type(gs, unit.map_or(r#type, |u| gs.units[u].r#type));
		let (class, capacity, defence) =
			(prototype.unit_class, prototype.capacity, prototype.defence);
		if class == UnitPrototype::SEA || class == UnitPrototype::AIR {
			let Some(unit) = unit else {
				return capacity > 0;
			};
			if room(gs, unit) < 0 {
				return false;
			}
			return Unit::cargo_capacity(gs, unit) - Unit::current_cargo(gs, unit) > 0;
		}
		if class != UnitPrototype::LAND {
			return false;
		}
		if let Some(unit) = unit {
			if gs.units[unit].princess_race != -1 {
				return false;
			}
			if Unit::can_capture_flag(gs, unit) {
				return false;
			}
			if Unit::defence_strength(gs, unit) <= 0 {
				return false;
			}
			let own_type = gs.units[unit].r#type;
			return strategy(gs, own_type, OFFENCE_STRATEGY)
				|| strategy(gs, own_type, DEFENCE_STRATEGY);
		}
		if defence <= 0 {
			return false;
		}
		strategy(gs, r#type, OFFENCE_STRATEGY) || strategy(gs, r#type, DEFENCE_STRATEGY)
	}

	/// Slot ai_safe_for_aircraft: whether its defenders reach what it wants (with an
	/// enemy near, at least 2), else one fewer (at least 2).
	pub fn ai_safe_for_aircraft(gs: &mut GameState, city: CityRef) -> bool {
		let owner = i32::from(gs.cities[city].owner);
		let (x, y) = place(gs, city);
		let mut found = 0;
		let enemy = Leader::ai_check_for_enemy(
			gs, owner, x as u32, y as u32, true, true, false, false, false, 0x31, &mut found,
		) as u8
			!= 0;
		let wanted = min_defenders(gs, city);
		let need = (if enemy { wanted } else { wanted - 1 }).max(2);
		defenders_here(gs, city) >= need
	}

	/// Slot ai_needs_treasure_guards (`flags`, `holds`, `ships`): in a capture-the-flag game,
	/// a city other than its owner's capital counts its flag units into
	/// `flags`; off the capital's landmass, whether its land units with
	/// captives outnumber the room on its ships and aircraft and on its
	/// owner's ships of room within 169 tiles of it (`ships`); whether it has
	/// flag units and no fewer than its land units the AI counts, the ships
	/// enough (`holds`). Whether either is so.
	pub fn ai_needs_treasure_guards(
		gs: &mut GameState,
		city: CityRef,
		flags: &mut i32,
		holds: &mut u8,
		ships: &mut u8,
	) -> bool {
		const TILES_AROUND: i32 = 0xa9;
		*ships = 0;
		*holds = 0;
		*flags = 0;
		if gs.game.flags & FLAG_GAMES == 0 {
			return false;
		}
		let owner = i32::from(gs.cities[city].owner);
		if gs.cities[city].id == player(gs, owner as u32).capital {
			return false;
		}
		let (cx_, cy_) = place(gs, city);
		let (mut carried, mut captors, mut counted) = (0, 0, 0);
		let land = gs.tiles[gs.scenario.map.tile_at(gs, cx_, cy_)].continent();
		let away = Leader::capital_landmass(gs, owner) != i32::from(land);
		let counts = |gs: &mut GameState, unit: UnitRef| {
			City::ai_good_for_treasure_watch(gs, Some(unit), -1)
		};
		let mut next = 0;
		if gs.scenario.map.in_bounds(cx_, cy_) {
			let mut walk = Stack { next: &mut next };
			let tile = gs.scenario.map.tile_at(gs, cx_, cy_);
			let mut id = walk.first(gs, tile);
			while id != -1 {
				if let Some(unit) = find_unit(gs, id) {
					let class = scenario::unit_type(gs, gs.units[unit].r#type).unit_class;
					if Unit::has_ability(gs, unit, UnitPrototype::FLAG_UNIT as i32) {
						*flags += 1;
					} else if class == UnitPrototype::SEA || class == UnitPrototype::AIR {
						if away && counts(gs, unit) {
							carried += 1;
						}
					} else {
						if gs.units[unit].princess_race != -1 {
							captors += 1;
						}
						if counts(gs, unit) {
							counted += 1;
						}
					}
				}
				id = walk.after(gs);
			}
		}
		let short_of_ships = away && captors > carried && {
			for k in 0..TILES_AROUND {
				if carried >= captors {
					break;
				}
				let (dx, dy) = neighbor_offset(k);
				let map = &gs.scenario.map;
				let x = map.wrap_x(cx_ + dx);
				let y = crate::map::wrap_coord(
					cy_ + dy,
					map.height,
					map.wrap_flags & Civ3World::WRAPS_Y != 0,
				);
				if !map.in_bounds(x, y) {
					continue;
				}
				let mut walk = Stack { next: &mut next };
				let tile = map.tile_at(gs, x, y);
				let mut id = walk.first(gs, tile);
				while id != -1 {
					if let Some(unit) = find_unit(gs, id)
						&& scenario::unit_type(gs, gs.units[unit].r#type).unit_class
							!= UnitPrototype::LAND
						&& gs.units[unit].owner == owner
						&& room(gs, unit) > 0
					{
						carried += 1;
						if carried >= captors {
							break;
						}
					}
					id = walk.after(gs);
				}
			}
			carried < captors
		};
		*ships = u8::from(short_of_ships);
		let held = *flags;
		let holding = counted <= held && held > 0 && !short_of_ships;
		*holds = u8::from(holding);
		short_of_ships || holding
	}

	/// Slot ai_prepare_for_war: an improvement order of no wonder, small wonder or
	/// spaceship part, or another kind's, chosen anew (slot
	/// ai_base_reset); then a unit of offence or defence with shields
	/// toward it rushed (reason 8) where it takes more than 2 turns, if its
	/// government hurries with citizens that half its size covers or with gold
	/// above sixteen per city and a thousand over its treasury-interest
	/// wonders.
	pub fn ai_prepare_for_war(cx: &mut Cx<'_>, city: CityRef) {
		let order = cx.gs.cities[city].order;
		// An improvement of no wonder, small wonder or spaceship part.
		let plain = |gs: &GameState, b: i32| {
			let building = scenario::building(gs, b);
			let kinds = building.characteristics;
			kinds & Building::WONDER != Building::WONDER
				&& kinds & Building::SMALL_WONDER != Building::SMALL_WONDER
				&& building.spaceship_part == -1
		};
		if order.r#type != City::IMPROVEMENT || plain(cx.gs, order.id) {
			City::ai_base_reset(cx, city, false);
		}
		if cx.gs.cities[city].shields_toward_order() <= 0 {
			return;
		}
		if cx.gs.cities[city].order.r#type != City::UNIT {
			return;
		}
		let id = cx.gs.cities[city].order.id;
		if !strategy(cx.gs, id, OFFENCE_STRATEGY) && !strategy(cx.gs, id, DEFENCE_STRATEGY) {
			return;
		}
		let hurrying = government(cx.gs, city).hurrying;
		if hurrying == GovernmentType::FORCED_LABOR
			&& City::hurry_cost_in_people(cx.gs, city, 0) > cx.gs.cities[city].population.size / 2
		{
			return;
		}
		if government(cx.gs, city).hurrying == GovernmentType::PAID {
			let owner = i32::from(cx.gs.cities[city].owner);
			let mut reserve = player(cx.gs, owner as u32).city_count << 4;
			let wonders = Leader::count_wonders_with_small_flag(
				cx.gs,
				owner,
				Building::TREASURY_INTEREST,
				None,
			);
			if wonders > 0 {
				reserve += 1000 / wonders;
			}
			let leader = player(cx.gs, owner as u32);
			if leader.gold_rest + leader.gold_key <= reserve {
				return;
			}
		}
		let mut stored = cx.gs.cities[city].order;
		if City::order_turns(cx.gs, city, &mut stored, true) > 2 {
			City::hurry_production(cx, city, 8);
		}
	}

	/// Slot ai_num_workers: its owner's units of its id's worker_city_id.
	pub fn ai_num_workers(gs: &mut GameState, city: CityRef) -> i32 {
		let (owner, id) = (i32::from(gs.cities[city].owner), gs.cities[city].id);
		(0..=gs.unit_list.last)
			.filter_map(|i| find_unit(gs, i))
			.filter(|&u| gs.units[u].owner == owner && gs.units[u].worker_city_id == id)
			.count() as i32
	}

	/// Slot ai_base_switch_longest: the wonder order of another city of its owner's with
	/// fewer shields toward it than this city has, that this city can build,
	/// of the greatest cost, taken over (that city then chooses anew through
	/// its slot ai_base_switch_longest); a reducer of corruption only where this city is
	/// no nearer the capital than that one [likely: the forbidden palace's
	/// spread]. Without a capital or such an order, the costliest it can build
	/// where it has eight turns' shields toward its order, else the AI's
	/// choice.
	pub fn ai_base_switch_longest(cx: &mut Cx<'_>, city: CityRef) {
		let owner = cx.gs.cities[city].owner;
		let capital = cx
			.gs
			.city_list
			.object(player(cx.gs, u32::from(owner)).capital);
		let mut chosen: Option<CityRef> = None;
		let mut most = 0;
		if let Some(capital) = capital {
			let gs = &mut *cx.gs;
			for i in 0..=gs.city_list.last {
				let Some(other) = gs.city_list.object(i) else {
					continue;
				};
				if gs.cities[other].owner != owner {
					continue;
				}
				if gs.cities[other].shields_toward_order() >= gs.cities[city].shields_toward_order()
				{
					continue;
				}
				let CityOrder { r#type, id } = gs.cities[other].order;
				if r#type != City::IMPROVEMENT {
					continue;
				}
				let b = id;
				let bldg = scenario::building(gs, b);
				let (kinds, small_flags, cost) =
					(bldg.characteristics, bldg.small_wonder_flags, bldg.cost);
				if kinds & Building::WONDER != Building::WONDER
					&& kinds & Building::SMALL_WONDER != Building::SMALL_WONDER
				{
					continue;
				}
				if small_flags & Building::REDUCES_CORRUPTION != 0 {
					let map = &gs.scenario.map;
					let (ox, oy) = place(gs, other);
					let (kx, ky) = place(gs, capital);
					let mut dx = (ox - kx).abs();
					if map.wrap_flags & Civ3World::WRAPS_X != 0 && dx > map.width / 2 {
						dx = map.width - dx;
					}
					dx = dx.abs();
					let dy = map.distance_y(oy, ky).abs();
					let (longer, shorter) = (dx.max(dy), dx.min(dy));
					let (tx, ty) = place(gs, city);
					let to_city = map.distance(tx, ty, kx, ky);
					let to_other = longer - ((dx + dy) / 2 - shorter + 1) / 2;
					if to_city < to_other {
						continue;
					}
				}
				if !City::can_build_improvement(gs, city, b, false) {
					continue;
				}
				if cost > most {
					most = cost;
					chosen = Some(other);
				}
			}
		}
		if let Some(chosen) = chosen {
			let order = cx.gs.cities[chosen].order;
			City::set_production(cx, city, order.r#type, order.id, 0);
			City::ai_base_switch_longest(cx, chosen);
			return;
		}
		let net = cx.gs.cities[city].yields[City::SHIELDS_NET as usize].max(1);
		if cx.gs.cities[city].shields_toward_order() >= net * 8 {
			City::ai_base_change_longest(cx, city);
		} else {
			City::ai_base_reset(cx, city, false);
		}
	}

	/// Slot ai_terraformed_squares (`exact`): the tiles of its area on its landmass and in
	/// its owner's territory where its slot ai_terraform_mission finds no job.
	pub fn ai_terraformed_squares(cx: &mut Cx<'_>, city: CityRef, exact: u32) -> i32 {
		let (cx_, cy_) = place(cx.gs, city);
		let land = cx.gs.tiles[cx.gs.scenario.map.tile_at(cx.gs, cx_, cy_)].continent();
		let mut count = 0;
		for k in 1..AREA_TILES {
			let (x, y) = around(cx.gs, city, k);
			let map = &cx.gs.scenario.map;
			if !map.in_bounds(x, y) {
				continue;
			}
			let tile = map.tile_at(cx.gs, x, y);
			if cx.gs.tiles[tile].continent() != land {
				continue;
			}
			let territory = cx.gs.tiles[tile].territory();
			if territory != cx.gs.cities[city].owner {
				continue;
			}
			if City::ai_terraform_mission(cx, city, x, y, exact, None) == 0 {
				count += 1;
			}
		}
		count
	}

	/// Slot ai_worst_working_tile: of the tiles in its area, the one of the least
	/// value for its own food (ai_tile_value), or 0.
	pub fn ai_worst_working_tile(gs: &mut GameState, city: CityRef) -> i32 {
		WorkerTiles::default()
			.worst_worked(gs, city)
			.map_or(0, |(k, _)| k)
	}
}
