//! AI city vtable slots (City::Slot): whether it keeps a defender of a type,
//! whether it has enough defenders, a polluted tile of its own, the tile it
//! gives up first and its citizens' assignment, the tiles without a
//! worker's job, its supported units, the rush of its unit, the wonder it
//! takes over, the capture-the-flag games' flags it holds and a unit it
//! counts; and the value of a tile they weigh (0x0042b670).

use crate::biq::building::Building;
use crate::biq::government::Government;
use crate::biq::unit_type::UnitType;
use crate::city::{Citizen, City, CityOrder, CityRef};
use crate::map::Map;
use crate::map::map::neighbor_offset;
use crate::map::occupancy::count_units_at;
use crate::player::Player;
use crate::state::units::Stack;
use crate::state::{Cx, GameState, find_unit, player, scenario};
use crate::unit::{Unit, UnitRef};

const NONE: u32 = 0xFFFF_FFFF;
const AREA_TILES: i32 = 21;
// The governor's emphases (City::governor's bits [likely]: the tile value
// weighs the yields by them), and its own management of the citizens.
const MANAGES_CITIZENS: u32 = 1;
const EMPHASISES_FOOD: u32 = 2;
const EMPHASISES_SHIELDS: u32 = 4;
const EMPHASISES_COMMERCE: u32 = 8;
// The yields' kinds tile_yield_at takes.
const FOOD: i32 = 0;
const SHIELDS: i32 = 1;
const COMMERCE: i32 = 2;
// The corruption of a government that takes no shields or commerce
// [guess: anarchy's], and the hurrying of one that rushes with citizens.
const CATASTROPHIC: i32 = 4;
// The units count_units_at counts as defenders, of the owner's.
const DEFENDERS_FILTER: u32 = 3;
// The capture-the-flag games (Game::flags); the AI strategies of offence
// and defence.
const FLAG_GAMES: u32 = 0x24000;
const OFFENCE_STRATEGY: u32 = 1;
const DEFENCE_STRATEGY: u32 = 2;
// The small wonder flag of larger armies (Building's builds_larger_armies).
const LARGER_ARMIES: u32 = 1 << 2;
// The most swaps of a worked tile for a better one.
const MOST_SWAPS: i32 = 100;

fn government(gs: &GameState, city: CityRef) -> &Government {
	scenario::government(gs, player(gs, u32::from(gs.cities[city].owner)).government)
}

fn defenders_wanted(gs: &mut GameState, city: CityRef) -> i32 {
	City::defenders_wanted(gs, city)
}

fn place(gs: &GameState, city: CityRef) -> (i32, i32) {
	let c = &gs.cities[city];
	(i32::from(c.x), i32::from(c.y))
}

fn defenders_here(gs: &mut GameState, city: CityRef) -> i32 {
	let (x, y) = place(gs, city);
	count_units_at(gs, x, y, DEFENDERS_FILTER, 1, -1, -1)
}

fn strategy(gs: &GameState, r#type: i32, s: u32) -> bool {
	scenario::unit_type(gs, r#type).ai_strategies & s != 0
}

/// The `k`th tile around the city (neighbor_offset into the frame's dx and
/// dy), wrapped where the map wraps that way; inlined or by the map's
/// wrap_x and wrap_y, which give the same.
fn around(gs: &GameState, city: CityRef, k: i32) -> (i32, i32) {
	let map = &gs.scenario.map;
	let (cx_, cy_) = place(gs, city);
	let (mut dx, mut dy) = (0, 0);
	neighbor_offset(k, &mut dx, &mut dy);
	(map.wrap_x(cx_ + dx), map.wrap_y(cy_ + dy))
}

/// The room a ship or aircraft has left: its type's capacity, one more for
/// an army of a player with a larger armies' small wonder, less what it
/// carries.
fn room(gs: &mut GameState, u: UnitRef) -> i32 {
	let mut capacity = scenario::unit_type(gs, gs.units[u].r#type).capacity;
	if Unit::has_ability(gs, u, UnitType::ARMY as i32)
		&& Player::count_wonders_with_small_flag(gs, gs.units[u].owner, LARGER_ARMIES, None) > 0
	{
		capacity += 1;
	}
	(capacity as u32).wrapping_sub(Unit::carried_count(gs, u) as u32) as i32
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
		let mut left = (gs.cities[city].yields[City::FOOD_SURPLUS as usize] as u32)
			.wrapping_sub(food_needed as u32) as i32;
		if City::requires_improvement_to_grow(gs, city) == -1 {
			left = (left as u32).wrapping_sub(2) as i32;
		}
		let starving = left < 0;
		let mut value = 0;
		if government(gs, city).corruption != CATASTROPHIC {
			if City::order_cost(gs, city) > gs.cities[city].shields {
				let w = if starving {
					4
				} else if gs.cities[city].governor & EMPHASISES_SHIELDS != 0 {
					0x40
				} else {
					0x10
				};
				value = City::tile_yield_at(gs, city, SHIELDS, x, y) * w;
			}
			let w = if starving {
				1
			} else if gs.cities[city].governor & EMPHASISES_COMMERCE != 0 {
				4
			} else {
				1
			};
			value += City::tile_yield_at(gs, city, COMMERCE, x, y) * w;
		}
		let food_here = City::tile_yield_at(gs, city, FOOD, x, y);
		if starving {
			let over = left + food_here;
			let covering =
				(food_here as u32).wrapping_sub((if over < 0 { 0 } else { over }) as u32) as i32;
			let emphasis = if gs.cities[city].governor & EMPHASISES_FOOD == EMPHASISES_FOOD {
				4
			} else {
				1
			};
			let growth = if City::requires_improvement_to_grow(gs, city) == -1 {
				4
			} else {
				0
			};
			return growth * ((food_here as u32).wrapping_sub(covering as u32) as i32) * emphasis
				+ covering * 16
				+ value;
		}
		let emphasis = if gs.cities[city].governor & EMPHASISES_FOOD == EMPHASISES_FOOD {
			4
		} else {
			1
		};
		let growth = if City::requires_improvement_to_grow(gs, city) == -1 {
			4
		} else {
			0
		};
		value + growth * emphasis * food_here
	}

	/// Slot ai_keeps: whether a defender of `type` stays in it: where it has
	/// no more defenders than it wants, or nothing better to build, yes; for a
	/// type of less defence than its best, no; else whether its defensive
	/// units on its tile not escorting and as strong as the best are no more
	/// than it wants.
	pub fn keeps_defender(gs: &mut GameState, city: CityRef, r#type: i32) -> u8 {
		let mut walk_storage: i32 = 0;
		if defenders_here(gs, city) <= defenders_wanted(gs, city) {
			return 1;
		}
		let best = City::best_defender(gs, city, 0, 0);
		if best == -1 {
			return 1;
		}
		if scenario::unit_type(gs, r#type).defence < scenario::unit_type(gs, best).defence {
			return 0;
		}
		let mut strong = 0;
		let (x, y) = place(gs, city);
		if gs.scenario.map.in_bounds(x, y) {
			let mut walk = Stack {
				next: &mut walk_storage,
			};
			let tile = gs.scenario.map.tile_at(gs, x, y);
			let mut id = walk.first(gs, tile);
			while id != -1 {
				if let Some(u) = find_unit(gs, id)
					&& strategy(gs, gs.units[u].r#type, DEFENCE_STRATEGY)
					&& gs.units[u].escorted_unit() == -1
					&& Unit::defence_strength(gs, u) >= scenario::unit_type(gs, best).defence
				{
					strong += 1;
				}
				id = walk.after(gs);
			}
		}
		u8::from(strong <= defenders_wanted(gs, city))
	}

	/// Slot method_30: whether a tile of its area that it controls has
	/// pollution or craters (none for player 0, the slot's argument).
	pub fn has_polluted_tile(gs: &mut GameState, city: CityRef) -> u8 {
		for k in 1..AREA_TILES {
			let (x, y) = around(gs, city, k);
			if !gs.scenario.map.in_bounds(x, y) {
				continue;
			}
			if !City::controls_tile(gs, city, k, true) {
				continue;
			}
			if gs.tiles[gs.scenario.map.tile_at(gs, x, y)].has_pollution_or_craters(0) != 0 {
				return 1;
			}
		}
		0
	}

	/// Slot assign_citizens (`keep`): its citizens put to work anew. Unless a
	/// person's city not under the governor's management keeps them, its
	/// specialists go back and every tile it works is given up, else those it
	/// no longer controls; its idle citizens work the best free tiles it
	/// controls (ai_tile_value). A managed city then makes entertainers while
	/// it has more unhappy citizens than happy, and swaps its worst worked
	/// tile for a better free one, up to 100 times. Idle citizens left are
	/// made specialists of the most luxury, science and tax that its owner's
	/// techs allow, science or tax first by what its research wants, or of
	/// none.
	pub fn assign_citizens(gs: &mut GameState, city: CityRef, keep: u32) {
		let own = i32::from(gs.cities[city].owner);
		let human = gs.game.human_players & (1u32 << (player(gs, own as u32).id as u32 & 31)) != 0;
		let managed = !human
			|| keep as u8 != 0
			|| gs.cities[city].governor & MANAGES_CITIZENS == MANAGES_CITIZENS;
		// Whether its specialists should bring science before tax.
		let mut science = false;
		let research = player(gs, own as u32).research;
		let p = player(gs, own as u32);
		if research != gs.scenario.tech_count && p.tax_rate > p.science_rate {
			let least = gs.scenario.rules.min_research_turns;
			science = Player::turns_to_research(gs, own, research, false) > least;
		}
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
			City::reset_specialists(gs, city, specialists, -1);
		}
		let id = gs.cities[city].id;
		for k in 1..AREA_TILES {
			if !managed && City::controls_tile(gs, city, k, true) {
				continue;
			}
			let (x, y) = around(gs, city, k);
			if !gs.scenario.map.in_bounds(x, y) {
				continue;
			}
			if i32::from(gs.tiles[gs.scenario.map.tile_at(gs, x, y)].city_area) == id {
				City::stop_working_tile(gs, city, k);
			}
		}
		// The free tile it controls of the most value, or 0.
		let best_free = |gs: &mut GameState| {
			let (mut most, mut chosen) = (0, 0);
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
				let v = City::ai_tile_value(gs, city, x, y, 0);
				if v > most {
					most = v;
					chosen = k;
				}
			}
			chosen
		};
		while City::idle_workers(gs, city) > 0 {
			let k = best_free(gs);
			if k == 0 {
				break;
			}
			City::start_working_tile(gs, city, k);
		}
		if managed {
			let entertainer = City::best_specialist(gs, city, 0) as u32;
			loop {
				let unhappy = City::citizens_in_mood(gs, city, Citizen::UNHAPPY);
				if City::citizens_in_mood(gs, city, Citizen::HAPPY) >= unhappy {
					break;
				}
				if City::add_specialists(gs, city, 1, false, entertainer as i32) as u32 == 0 {
					break;
				}
			}
			let mut swaps = 0;
			loop {
				swaps += 1;
				let worst = City::worst_worked_tile(gs, city);
				if worst == 0 {
					break;
				}
				let better = best_free(gs);
				if better == 0 {
					break;
				}
				let (bx, by) = around(gs, city, better);
				let (wx, wy) = around(gs, city, worst);
				let food_there = City::tile_yield_at(gs, city, FOOD, wx, wy);
				let gain = City::ai_tile_value(gs, city, bx, by, food_there);
				let food_there = City::tile_yield_at(gs, city, FOOD, wx, wy);
				let kept = City::ai_tile_value(gs, city, wx, wy, food_there);
				if gain <= kept {
					break;
				}
				City::stop_working_tile(gs, city, worst);
				City::start_working_tile(gs, city, better);
				if swaps >= MOST_SWAPS {
					break;
				}
			}
		}
		while City::idle_workers(gs, city) > 0 {
			let (mut most, mut chosen) = (0, -1);
			for k in 0..gs.scenario.citizen_count {
				let z = scenario::record(&gs.scenario.citizens, k);
				let (required_tech, research, tax, luxury) =
					(z.required_tech, z.research, z.tax, z.luxury);
				if !Player::has_tech(gs, own, required_tech) {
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
					chosen = k;
				}
			}
			if chosen < 0 {
				let idle = City::idle_workers(gs, city);
				City::add_specialists(gs, city, idle, true, -1);
				return;
			}
			City::add_specialists(gs, city, 1, true, chosen);
		}
	}

	/// Slot method_6c (`unit`, or none for `type`'s): whether the AI counts
	/// it: a land unit that captures no one, can rescue none and can defend,
	/// of offence or defence (for a type, one of defence above 0); a ship or
	/// an aircraft with room left (for a type, of a capacity above 0).
	pub fn counts_unit(gs: &mut GameState, city: CityRef, u: Option<UnitRef>, r#type: i32) -> u32 {
		let t = scenario::unit_type(gs, u.map_or(r#type, |u| gs.units[u].r#type));
		let (class, capacity, defence) = (t.unit_class, t.capacity, t.defence);
		if class == UnitType::SEA || class == UnitType::AIR {
			let Some(u) = u else {
				return u32::from(capacity > 0);
			};
			if room(gs, u) < 0 {
				return 0;
			}
			let left =
				(Unit::capacity(gs, u) as u32).wrapping_sub(Unit::carried_count(gs, u) as u32);
			return u32::from(left as i32 > 0);
		}
		if class != UnitType::LAND {
			return 0;
		}
		if let Some(u) = u {
			if gs.units[u].captive_race != -1 {
				return 0;
			}
			if Unit::can_rescue_captive(gs, u) {
				return 0;
			}
			if Unit::defence_strength(gs, u) <= 0 {
				return 0;
			}
			let own_type = gs.units[u].r#type;
			return u32::from(
				strategy(gs, own_type, OFFENCE_STRATEGY)
					|| strategy(gs, own_type, DEFENCE_STRATEGY),
			);
		}
		if defence <= 0 {
			return 0;
		}
		u32::from(strategy(gs, r#type, OFFENCE_STRATEGY) || strategy(gs, r#type, DEFENCE_STRATEGY))
	}

	/// Slot method_2c: whether its defenders reach what it wants (with an
	/// enemy near, at least 2), else one fewer (at least 2).
	pub fn enough_defenders(gs: &mut GameState, city: CityRef) -> u8 {
		let owner = i32::from(gs.cities[city].owner);
		let (x, y) = place(gs, city);
		let mut found = 0;
		let enemy = Player::find_enemy_near(
			gs, owner, x as u32, y as u32, true, true, false, false, false, 0x31, &mut found,
		) as u8
			!= 0;
		let need = if enemy {
			if defenders_wanted(gs, city) < 2 {
				2
			} else {
				defenders_wanted(gs, city)
			}
		} else if defenders_wanted(gs, city) - 1 < 2 {
			2
		} else {
			defenders_wanted(gs, city) - 1
		};
		u8::from(defenders_here(gs, city) >= need)
	}

	/// Slot method_68 (`flags`, `holds`, `ships`): in a capture-the-flag game,
	/// a city other than its owner's capital counts its flag units into
	/// `flags`; off the capital's landmass, whether its land units with
	/// captives outnumber the room on its ships and aircraft and on its
	/// owner's ships of room within 169 tiles of it (`ships`); whether it has
	/// flag units and no fewer than its land units the AI counts, the ships
	/// enough (`holds`). Whether either is so.
	pub fn flag_needs(
		gs: &mut GameState,
		city: CityRef,
		flags: &mut i32,
		holds: &mut u8,
		ships: &mut u8,
	) -> u8 {
		const TILES_AROUND: i32 = 0xa9;
		let mut walk_storage: i32 = 0;
		*ships = 0;
		*holds = 0;
		*flags = 0;
		if gs.game.flags & FLAG_GAMES == 0 {
			return 0;
		}
		let owner = i32::from(gs.cities[city].owner);
		if gs.cities[city].id == player(gs, owner as u32).capital {
			return 0;
		}
		let (cx_, cy_) = place(gs, city);
		let (mut carried, mut captors, mut counted) = (0, 0, 0);
		let land = gs.tiles[gs.scenario.map.tile_at(gs, cx_, cy_)].get_landmass();
		let away = Player::capital_landmass(gs, owner) != i32::from(land);
		let counts =
			|gs: &mut GameState, u: UnitRef| City::counts_unit(gs, city, Some(u), NONE as i32) != 0;
		if gs.scenario.map.in_bounds(cx_, cy_) {
			let mut walk = Stack {
				next: &mut walk_storage,
			};
			let tile = gs.scenario.map.tile_at(gs, cx_, cy_);
			let mut id = walk.first(gs, tile);
			while id != -1 {
				if let Some(u) = find_unit(gs, id) {
					let class = scenario::unit_type(gs, gs.units[u].r#type).unit_class;
					if Unit::has_ability(gs, u, UnitType::FLAG_UNIT as i32) {
						*flags += 1;
					} else if class == UnitType::SEA || class == UnitType::AIR {
						if away && counts(gs, u) {
							carried += 1;
						}
					} else {
						if gs.units[u].captive_race != -1 {
							captors += 1;
						}
						if counts(gs, u) {
							counted += 1;
						}
					}
				}
				id = walk.after(gs);
			}
		}
		let mut short_of_ships = false;
		if away && captors > carried {
			let (mut dx, mut dy) = (0, 0);
			let mut k = 0;
			while k < TILES_AROUND && carried < captors {
				neighbor_offset(k, &mut dx, &mut dy);
				k += 1;
				let map = &gs.scenario.map;
				let x = map.wrap_x(cx_ + dx);
				let y = crate::map::wrap_coord(
					cy_ + dy,
					map.height,
					map.wrap_flags & Map::WRAPS_Y != 0,
				);
				if !map.in_bounds(x, y) {
					continue;
				}
				let mut walk = Stack {
					next: &mut walk_storage,
				};
				let tile = map.tile_at(gs, x, y);
				let mut id = walk.first(gs, tile);
				while id != -1 {
					if let Some(u) = find_unit(gs, id)
						&& scenario::unit_type(gs, gs.units[u].r#type).unit_class != UnitType::LAND
						&& gs.units[u].owner == owner
						&& room(gs, u) >= 0
						&& room(gs, u) > 0
					{
						carried += 1;
						if carried >= captors {
							break;
						}
					}
					id = walk.after(gs);
				}
			}
			short_of_ships = carried < captors;
		}
		*ships = u8::from(short_of_ships);
		let held = *flags;
		let holding = counted <= held && held > 0 && !(short_of_ships && carried < captors);
		*holds = u8::from(holding);
		u8::from(short_of_ships || holding)
	}

	/// Slot method_4c: an improvement order of no wonder, small wonder or
	/// spaceship part, or another kind's, chosen anew (slot
	/// ai_set_production); then a unit of offence or defence with shields
	/// toward it rushed (reason 8) where it takes more than 2 turns, if its
	/// government hurries with citizens that half its size covers or with gold
	/// above sixteen per city and a thousand over its treasury-interest
	/// wonders.
	pub fn rush_unit(cx: &mut Cx<'_>, city: CityRef) {
		let mut order = CityOrder::default();
		cx.gs.cities[city].get_order(Some(&mut order.r#type), Some(&mut order.id));
		if order.r#type != City::IMPROVEMENT || {
			let b = scenario::building(cx.gs, order.id);
			let kinds = b.characteristics;
			kinds & Building::WONDER != Building::WONDER
				&& kinds & Building::SMALL_WONDER != Building::SMALL_WONDER
				&& b.spaceship_part == -1
		} {
			City::ai_set_production(cx, city, 0);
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
		if hurrying == Government::FORCED_LABOR
			&& City::hurry_citizens(cx.gs, city, 0) > cx.gs.cities[city].population.size / 2
		{
			return;
		}
		if government(cx.gs, city).hurrying == Government::PAID {
			let owner = i32::from(cx.gs.cities[city].owner);
			let mut reserve = ((player(cx.gs, owner as u32).city_count as u32) << 4) as i32;
			let wonders = Player::count_wonders_with_small_flag(
				cx.gs,
				owner,
				Building::TREASURY_INTEREST,
				None,
			);
			if wonders > 0 {
				reserve += 1000 / wonders;
			}
			let p = player(cx.gs, owner as u32);
			if p.gold_rest + p.gold_key <= reserve {
				return;
			}
		}
		let mut stored = cx.gs.cities[city].order;
		if City::order_turns(cx.gs, city, &mut stored, true) > 2 {
			City::hurry(cx, city, 8);
		}
	}

	/// Slot supported_units: its owner's units of its id's ai_city.
	pub fn supported_units(gs: &mut GameState, city: CityRef) -> i32 {
		let (owner, id) = (i32::from(gs.cities[city].owner), gs.cities[city].id);
		let mut n = 0;
		for i in 0..=gs.unit_list.last {
			if let Some(u) = find_unit(gs, i)
				&& gs.units[u].owner == owner
				&& gs.units[u].ai_city == id
			{
				n += 1;
			}
		}
		n
	}

	/// Slot method_54: the wonder order of another city of its owner's with
	/// fewer shields toward it than this city has, that this city can build,
	/// of the greatest cost, taken over (that city then chooses anew through
	/// its slot method_54); a reducer of corruption only where this city is
	/// no nearer the capital than that one [likely: the forbidden palace's
	/// spread]. Without a capital or such an order, the costliest it can build
	/// where it has eight turns' shields toward its order, else the AI's
	/// choice.
	pub fn take_wonder(cx: &mut Cx<'_>, city: CityRef) {
		let mut r#type: i32 = 0;
		let mut id: i32 = 0;
		let owner = cx.gs.cities[city].owner;
		let capital = cx
			.gs
			.city_list
			.object(player(cx.gs, u32::from(owner)).capital);
		let mut chosen: Option<CityRef> = None;
		let mut most = 0;
		if let Some(capital) = capital
			&& cx.gs.city_list.last >= 0
		{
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
				gs.cities[other].get_order(Some(&mut r#type), Some(&mut id));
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
					let absolute = |v: i32| if v < 0 { -v } else { v };
					let (ox, oy) = place(gs, other);
					let (kx, ky) = place(gs, capital);
					let mut dx = absolute((ox as u32).wrapping_sub(kx as u32) as i32);
					if map.wrap_flags & Map::WRAPS_X != 0 && dx > map.width / 2 {
						dx = (map.width as u32).wrapping_sub(dx as u32) as i32;
					}
					dx = absolute(dx);
					let dy = absolute(map.distance_y(oy, ky));
					let (longer, shorter) = if dx > dy { (dx, dy) } else { (dy, dx) };
					let (tx, ty) = place(gs, city);
					let to_city = map.distance(tx, ty, kx, ky);
					let to_other = longer - ((dx + dy) / 2 - shorter + 1) / 2;
					if to_city < to_other {
						continue;
					}
				}
				if !City::can_build_improvement(gs, city, b, 0) {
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
			City::take_wonder(cx, chosen);
			return;
		}
		let net = cx.gs.cities[city].yields[City::SHIELDS_NET as usize];
		let turns_of = if net < 1 { 1 } else { net };
		if cx.gs.cities[city].shields_toward_order() >= turns_of * 8 {
			City::build_costliest(cx, city);
		} else {
			City::ai_set_production(cx, city, 0);
		}
	}

	/// Slot method_44 (`exact`): the tiles of its area on its landmass and in
	/// its owner's territory where its slot instruct_worker finds no job.
	pub fn tiles_without_jobs(cx: &mut Cx<'_>, city: CityRef, exact: u32) -> i32 {
		let (cx_, cy_) = place(cx.gs, city);
		let land = cx.gs.tiles[cx.gs.scenario.map.tile_at(cx.gs, cx_, cy_)].get_landmass();
		let mut count = 0;
		for k in 1..AREA_TILES {
			let (x, y) = around(cx.gs, city, k);
			let map = &cx.gs.scenario.map;
			if !map.in_bounds(x, y) {
				continue;
			}
			let tile = map.tile_at(cx.gs, x, y);
			if cx.gs.tiles[tile].get_landmass() != land {
				continue;
			}
			let territory = cx.gs.tiles[tile].get_territory();
			if territory != cx.gs.cities[city].owner {
				continue;
			}
			if City::instruct_worker(cx, city, x, y, exact, None) as u32 == 0 {
				count += 1;
			}
		}
		count
	}

	/// Slot worst_worked_tile: of the tiles in its area, the one of the least
	/// value for its own food (ai_tile_value), or 0.
	pub fn worst_worked_tile(gs: &mut GameState, city: CityRef) -> i32 {
		let (mut least, mut chosen) = (9999, 0);
		let id = gs.cities[city].id;
		for k in 1..AREA_TILES {
			let (x, y) = around(gs, city, k);
			if !gs.scenario.map.in_bounds(x, y) {
				continue;
			}
			if i32::from(gs.tiles[gs.scenario.map.tile_at(gs, x, y)].city_area) != id {
				continue;
			}
			let food_here = City::tile_yield_at(gs, city, FOOD, x, y);
			let v = City::ai_tile_value(gs, city, x, y, food_here);
			if v < least {
				least = v;
				chosen = k;
			}
		}
		chosen
	}
}
