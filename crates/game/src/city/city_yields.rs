//! The city's yields, corruption and happiness: the yields of the tiles it
//! works, its production and commerce after corruption and waste, the
//! corruption itself, the number of cities a player's corruption rules
//! allow for, and its citizens' moods.
//!
//! Its arithmetic wraps, and its divisions by the rules' values trap on a
//! zero divisor as `idiv` does.

use crate::biq::civilization::GameRace;
use civ3_base::literals::source::{FLOAT_100, MARKETPLACE_LUXURY_FACES};
use civ3_base::x86::{bit, checked_div, ftol, wrapping_abs};

use crate::biq::building::Building;
use crate::city::{Citizen, City, CityRef, TradeBenefit, citizen_kind};
use crate::game::Order;
use crate::map::Civ3World;
use crate::map::map::neighbor_offset;
use crate::map::occupancy::count_units_at;
use crate::player::Leader;
use crate::state::{GameState, find_city, map, player, scenario};

// The tiles a city works, neighbor_offset's first 21.
const CITY_TILES: i32 = 21;
// The corruption a government of each kind has (GOVT corruption, C3X's
// names): all of a yield is corrupted with catastrophic, and the distance
// to the capital counts for nothing with communal.
const MINIMAL: i32 = 0;
const NUISANCE: i32 = 1;
const PROBLEMATIC: i32 = 2;
const RAMPANT: i32 = 3;
const CATASTROPHIC: i32 = 4;
const COMMUNAL: i32 = 5;
// What a building with the flag of reducing corruption, the city's being
// the capital and a wonder in it that reduces corruption count, and the
// most they halve the cap by (of nine tenths of the yield).
const CAPITAL_REDUCERS: i32 = 10;
const WONDER_REDUCERS: i32 = 7;
const CAP_TENTHS: i32 = 9;
// The yields of a city's tiles (calc_tile_yield_at's kinds).
const FOOD: i32 = 0;
const SHIELDS: i32 = 1;
const COMMERCE: i32 = 2;
// What the commerce's rates are in, and the factor a building's 50% gives.
const RATE_TENTHS: i32 = 10;
const BASE_FACTOR: i32 = 2;
// The most luxury resources that count for the happiness.
const MAX_LUXURIES: i32 = 11;
// count_units_at's filter of the units that keep order in a city [guess:
// military police].
const POLICE_FILTER: u32 = 4;
// The flags of the wonders that double science (count_wonders_with_flag's).
const DOUBLES_RESEARCH: u32 = 0x10;
// The small wonders' flag that reduces corruption (the Forbidden Palace's).
const REDUCES_CORRUPTION: u32 = Building::REDUCES_CORRUPTION;

/// The world size's optimal number of cities.
fn optimal_cities(gs: &GameState) -> i32 {
	let size = gs.scenario.map.world.world_size;
	scenario::record(gs.scenario.world_sizes.as_deref(), size).optimal_cities
}

/// Whether the owner knows the tech that makes a building obsolete, which
/// none below 0 does.
fn obsolete(gs: &GameState, city: CityRef, building_id: i32) -> bool {
	let tech = scenario::building(gs, building_id).obsolete_by;
	tech >= 0 && Leader::has_tech(gs, i32::from(gs.cities[city].owner), tech)
}

fn owner_of(gs: &GameState, city: CityRef) -> i32 {
	i32::from(gs.cities[city].owner)
}

/// The original's comparison of two cities' distances to the capital,
/// inlined in calculate_corruption_and_waste's loop over the owner's cities: `other` is
/// nearer by the map's own measure (the larger of the axes' distances less
/// a quarter of the smaller's share), or as near and founded earlier
/// (GameDate::compare_founding) or with a lower id.
fn nearer_capital(
	gs: &GameState,
	other: CityRef,
	city: CityRef,
	capital: CityRef,
	distance: i32,
) -> bool {
	let map = &gs.scenario.map;
	let (other_city, city_data, k) = (&gs.cities[other], &gs.cities[city], &gs.cities[capital]);
	let ax = wrapping_abs(map.distance_x(i32::from(k.x), i32::from(other_city.x)));
	let ay = wrapping_abs(map.distance_y(i32::from(k.y), i32::from(other_city.y)));
	let d = ax.max(ay) - ((ay + ax) / 2 - ax.min(ay) + 1) / 2;
	if d < distance {
		return true;
	}
	if d != distance {
		return false;
	}
	match other_city.founded.compare_founding(&city_data.founded) {
		Order::Earlier => true,
		Order::Same => other_city.id < city_data.id,
		Order::Later => false,
	}
}

/// Its tile's yields of each kind added to its tiles' yields.
fn add_tile_yields(gs: &mut GameState, city: CityRef, x: i32, y: i32) {
	for k in FOOD..=COMMERCE {
		let v = City::square_yield(gs, city, k, x, y);
		gs.cities[city].tile_yields[k as usize] += v;
	}
}

impl City {
	/// A tile's food, shields or commerce (kinds 0 to 2, else 0) for the
	/// city's owner, as the map's yields give them for the tile's terrain.
	pub fn square_yield(gs: &mut GameState, city: CityRef, kind: i32, x: i32, y: i32) -> i32 {
		if !(FOOD..=COMMERCE).contains(&kind) {
			return 0;
		}
		let player = owner_of(gs, city);
		let terrain = gs.tiles[map::tile_at(gs, x, y)].terrain_type();
		match kind {
			FOOD => Civ3World::food_yield_at(gs, x, y, player, 0, Some(city)),
			SHIELDS => Civ3World::shield_yield_at(gs, x, y, terrain, player, 0, Some(city)),
			_ => Civ3World::commerce_yield_at(gs, x, y, player, 0, Some(city)),
		}
	}

	/// The yields of its tiles (its own and those of its area it works), the
	/// food its citizens eat, then its production, commerce and happiness.
	pub fn city_yield(gs: &mut GameState, city: CityRef) {
		gs.cities[city].tile_yields = [0; 3];
		let place = |gs: &GameState, n: i32| {
			let (dx, dy) = neighbor_offset(n);
			let map = &gs.scenario.map;
			let city_data = &gs.cities[city];
			let x = map.wrap_x(i32::from(city_data.x) + dx);
			let y = map.wrap_y(i32::from(city_data.y) + dy);
			map.in_bounds(x, y).then_some((x, y))
		};
		if let Some((x, y)) = place(gs, 0) {
			add_tile_yields(gs, city, x, y);
		}
		for n in 1..CITY_TILES {
			if let Some((x, y)) = place(gs, n)
				&& i32::from(gs.tiles[map::tile_at(gs, x, y)].city_area) == gs.cities[city].id
			{
				add_tile_yields(gs, city, x, y);
			}
		}
		City::base_compute(gs, city);
	}

	/// The shields its tiles yield less waste, with its buildings' bonuses.
	/// The bonus is in quarters: 4 is the shields as they are. Of the
	/// buildings that replace others, only the one of the largest bonus
	/// counts, where the city has the one it replaces.
	pub fn recompute_production(gs: &mut GameState, city: CityRef) {
		let tiles = gs.cities[city].tile_yields[SHIELDS as usize];
		let waste = City::calculate_corruption_and_waste(gs, city, tiles, true);
		let city_data = &mut gs.cities[city];
		city_data.yields[City::SHIELD_WASTE as usize] = waste;
		city_data.yields[City::SHIELDS_NET as usize] =
			city_data.tile_yields[SHIELDS as usize] - waste;
		let mut quarters = 4;
		let mut replacing = 0;
		for building_id in 0..gs.scenario.building_count {
			if scenario::building(gs, building_id).production != 0
				&& City::has_improvement(gs, city, building_id, true)
				&& !obsolete(gs, city, building_id)
			{
				let bldg = scenario::building(gs, building_id);
				if bldg.flags & Building::REPLACES_OTHER_BUILDINGS == 0 {
					quarters += bldg.production;
				} else if City::has_improvement(gs, city, bldg.required_building, true) {
					replacing = replacing.max(bldg.production);
				}
			}
		}
		let city_data = &mut gs.cities[city];
		city_data.yields[City::SHIELDS_NET as usize] =
			((quarters + replacing) * city_data.yields[City::SHIELDS_NET as usize]) / 4;
	}

	pub fn overall_tourism_bonus(gs: &mut GameState, city: CityRef) -> i32 {
		let mut tourism = 0;
		for building_id in 0..gs.scenario.building_count {
			if scenario::building(gs, building_id).wonder_flags & Building::DRAWS_TOURISTS != 0
				&& City::has_improvement(gs, city, building_id, true)
			{
				tourism += City::tourism_bonus(gs, city, building_id);
			}
		}
		tourism
	}

	/// The commerce of its tiles and tourism less corruption, shared out by
	/// its owner's rates, with its buildings' bonuses; and its specialists'
	/// commerce. The rates are the owner's in tenths, rounded, the luxury's
	/// given way to the science's where the two would take more than there
	/// is; a building of a 50% bonus adds one half to its kind, and a wonder
	/// that doubles science in the city two.
	pub fn recompute_commerce(gs: &mut GameState, city: CityRef) {
		let tiles = gs.cities[city].tile_yields[COMMERCE as usize];
		let tourism = City::overall_tourism_bonus(gs, city);
		let total = tourism + tiles;
		let corruption = City::calculate_corruption_and_waste(gs, city, total, false);
		let owner = owner_of(gs, city);
		let (luxury_rate, science_rate) = {
			let leader = player(gs, owner as u32);
			(leader.luxury_rate, leader.science_rate)
		};
		let city_data = &mut gs.cities[city];
		city_data.yields[City::CORRUPTION as usize] = corruption;
		let net = total - corruption;
		city_data.yields[City::COMMERCE_NET as usize] = net;
		city_data.yields[City::LUXURY as usize] = (luxury_rate * net + 5) / RATE_TENTHS;
		let science = (science_rate * net + 5) / RATE_TENTHS;
		city_data.yields[City::SCIENCE as usize] = science;
		if science + city_data.yields[City::LUXURY as usize] > net {
			city_data.yields[City::LUXURY as usize] = net - science;
		}

		let (mut luxury_factor, mut science_factor, mut tax_factor) =
			(BASE_FACTOR, BASE_FACTOR, BASE_FACTOR);
		for building_id in 0..gs.scenario.building_count {
			let flags = scenario::building(gs, building_id).flags;
			if flags & (Building::LUXURY_50 | Building::RESEARCH_50 | Building::TAX_50) != 0
				&& City::has_improvement(gs, city, building_id, true)
				&& !obsolete(gs, city, building_id)
			{
				if flags & Building::LUXURY_50 != 0 {
					luxury_factor += 1;
				}
				if flags & Building::RESEARCH_50 != 0 {
					science_factor += 1;
				}
				if flags & Building::TAX_50 != 0 {
					tax_factor += 1;
				}
			}
		}
		let city_data = &mut gs.cities[city];
		city_data.yields[City::TAX as usize] = city_data.yields[City::COMMERCE_NET as usize]
			- city_data.yields[City::SCIENCE as usize]
			- city_data.yields[City::LUXURY as usize];
		let wonders = Leader::count_wonders_with_flag(gs, owner, DOUBLES_RESEARCH, Some(city));
		science_factor += wonders * 2;
		let city_data = &mut gs.cities[city];
		city_data.yields[City::LUXURY as usize] =
			(luxury_factor * city_data.yields[City::LUXURY as usize]) / 2;
		city_data.yields[City::SCIENCE as usize] =
			(science_factor * city_data.yields[City::SCIENCE as usize]) / 2;
		city_data.yields[City::TAX as usize] =
			(tax_factor * city_data.yields[City::TAX as usize]) / 2;
		let wealth = City::wealth_income(gs, city);
		let city_data = &mut gs.cities[city];
		city_data.yields[City::TAX as usize] += wealth;
		for v in &mut city_data.yields[City::LUXURY as usize..=City::TAX as usize] {
			*v = (*v).max(0);
		}
		city_data.yields[City::COMMERCE_NET as usize] = city_data.yields[City::TAX as usize]
			+ city_data.yields[City::SCIENCE as usize]
			+ city_data.yields[City::LUXURY as usize];

		city_data.yields[City::SPECIALIST_LUXURY as usize..=City::SPECIALIST_TAX as usize].fill(0);
		for i in 0..=gs.cities[city].citizens.last {
			if let Some(z) = gs.cities[city].citizens.object(i)
				&& gs.citizens[z].status == 0
			{
				let (luxury, research, tax) = citizen_kind(gs, z)
					.map_or((0, 0, 0), |kind| (kind.luxury, kind.research, kind.tax));
				let city_data = &mut gs.cities[city];
				city_data.yields[City::SPECIALIST_LUXURY as usize] += luxury;
				city_data.yields[City::SPECIALIST_SCIENCE as usize] += research;
				city_data.yields[City::SPECIALIST_TAX as usize] += tax;
			}
		}
	}

	/// Its citizens' moods, from its buildings, luxuries, police, the draft
	/// and war, and the causes of their unhappiness, by two counts: `happy`
	/// is the faces that make citizens happy (content ones, then unhappy
	/// ones) or, below 0, unhappy, `content` those that make unhappy citizens
	/// content or, below 0, happy ones content.
	/// City::comeOnGetHappy applies the mood changes in this order before
	/// City::alterCitizenMoods moves individual citizens between groups.
	pub fn recompute_happiness(gs: &mut GameState, city: CityRef) {
		// Before borders are assigned an entire city can be specialists.
		// With no changeable moods or unhappy citizens, the causes just
		// cleared by set_base_moods stay clear.
		if !City::set_base_moods(gs, city) {
			return;
		}
		let mut happy = 0;
		let mut content = City::add_happiness_from_buildings(gs, city);
		let draft_turns = gs.cities[city].draft_unhappy_turns;
		if draft_turns > 0 {
			let faces = checked_div(
				draft_turns - 1,
				gs.scenario.rules.draft_turn_penalty,
				"City::recompute_happiness",
			) + 1;
			happy -= faces;
			let causes = &mut gs.cities[city].unhappiness;
			causes[City::UNHAPPY_DRAFT as usize] =
				causes[City::UNHAPPY_DRAFT as usize].wrapping_add(faces as u8);
		}
		if City::num_resisters(gs, city, -1) <= 0 {
			let city_data = &gs.cities[city];
			let (x, y) = (i32::from(city_data.x), i32::from(city_data.y));
			let police = count_units_at(gs, x, y, POLICE_FILTER, -1, 0, -1);
			let owner = u32::from(gs.cities[city].owner);
			let limit =
				scenario::government(gs, player(gs, owner).government).military_police_limit;
			if limit >= 0 && police >= 0 {
				content += police.min(limit);
			}
		}
		let specialists = City::specialist_benefit(gs, city, TradeBenefit::Luxury, false);
		let luxury = specialists + City::rate_commerce(gs, city, TradeBenefit::Luxury, false);
		happy += checked_div(
			luxury,
			gs.scenario.rules.citizens_per_happy_face,
			"City::recompute_happiness",
		);
		let mut luxuries = 0;
		for g in 0..gs.scenario.resource_count {
			if scenario::resource(gs, g).is_luxury() && City::has_resource(gs, city, g) {
				luxuries += 1;
			}
		}
		let luxuries = luxuries.min(MAX_LUXURIES);
		let market = MARKETPLACE_LUXURY_FACES[luxuries as usize];
		let faces = if market != luxuries
			&& City::count_improvements_with_flag(gs, city, Building::INCREASES_LUXURY_TRADE) > 0
		{
			market
		} else {
			luxuries
		};
		let city_data = &mut gs.cities[city];
		let propaganda = city_data.propaganda_unhappy;
		let cause = &mut city_data.unhappiness[City::UNHAPPY_PROPAGANDA as usize];
		*cause = cause.wrapping_add(propaganda as u8);
		happy += faces - propaganda;
		let rush_turns = city_data.rush_unhappy_turns;
		if rush_turns > 0 {
			let rushed = checked_div(
				rush_turns - 1,
				gs.scenario.rules.hurry_turn_penalty,
				"City::recompute_happiness",
			) + 1;
			happy -= rushed;
			let cause = &mut gs.cities[city].unhappiness[City::UNHAPPY_OPPRESSION as usize];
			*cause = cause.wrapping_add(rushed as u8);
		}
		happy += City::war_happiness(gs, city);
		happy -= City::add_war_weariness(gs, city);
		happy -= City::add_nationality_unhappiness(gs, city);

		let moods = |gs: &mut GameState, n: i32, from: i32, to: i32| {
			City::alter_citizen_moods(gs, city, n, from, to)
		};
		// The faces that make citizens happier go to the content first, half
		// as many again to the unhappy, and one unhappy citizen is made
		// content where that leaves one face over; those that make them
		// unhappier the same way round.
		let spread = |gs: &mut GameState, n: i32, towards: i32, away: i32| {
			let first = moods(gs, n, Citizen::CONTENT, towards);
			let second = moods(gs, (n - first) / 2, away, towards);
			if n > first + second * 2 {
				moods(gs, 1, away, Citizen::CONTENT);
			}
		};
		let (mut a, mut b) = (happy, content);
		if a >= 0 && b <= 0 {
			if a > -b {
				a += b;
				b = 0;
			} else {
				b += a;
				a = 0;
			}
			spread(gs, a, Citizen::HAPPY, Citizen::UNHAPPY);
			City::alter_citizen_moods(gs, city, -b, Citizen::HAPPY, Citizen::CONTENT);
		} else if a <= 0 && b >= 0 {
			if b > -a {
				b += a;
				a = 0;
			} else {
				a += b;
				b = 0;
			}
			spread(gs, -a, Citizen::UNHAPPY, Citizen::HAPPY);
			City::alter_citizen_moods(gs, city, b, Citizen::UNHAPPY, Citizen::CONTENT);
		} else if a > 0 {
			City::alter_citizen_moods(gs, city, b, Citizen::UNHAPPY, Citizen::CONTENT);
			spread(gs, a, Citizen::HAPPY, Citizen::UNHAPPY);
		} else {
			City::alter_citizen_moods(gs, city, -b, Citizen::HAPPY, Citizen::CONTENT);
			spread(gs, -a, Citizen::UNHAPPY, Citizen::HAPPY);
		}

		// The causes of unhappiness as percentages of their sum, once a
		// citizen is unhappy, through doubles as the original's float
		// arithmetic.
		let unhappy_citizens = City::citizens_in_mood(gs, city, Citizen::UNHAPPY);
		let causes = &mut gs.cities[city].unhappiness;
		if unhappy_citizens == 0 {
			*causes = [0; City::UNHAPPY_CAUSES as usize];
			return;
		}
		let sum: i32 = causes.iter().map(|&cause| i32::from(cause)).sum();
		if sum == 0 {
			return;
		}
		let total = f64::from(sum);
		let hundred = f64::from(FLOAT_100);
		for cause in causes.iter_mut() {
			*cause = ftol(f64::from(*cause) / total * hundred) as u8;
		}
	}

	/// The share of a yield that corruption (or waste) takes; `reduced` is
	/// the shields' (status bits 0 and 1 reduce it). The capital, its
	/// distance and the reducers decide the share: the corruption of a
	/// government of each kind goes by the distance to the capital or the
	/// nearest wonder that reduces corruption (in quarters of the distance,
	/// or a quarter of the map's size), more without a trade route to the
	/// capital, at least 2 and at most a quarter of the map's size, halved
	/// for each reducer; and by how many of the owner's cities are nearer the
	/// capital than this one (half the owner's cities for communal), beyond
	/// the optimal number. The citizens' corruption takes from it, the
	/// difficulty scales it, and it is at most the share of nine tenths the
	/// reducers leave.
	pub fn calculate_corruption_and_waste(
		gs: &mut GameState,
		city: CityRef,
		r#yield: i32,
		reduced: bool,
	) -> i32 {
		let function = "city_calculate_corruption_and_waste";
		if r#yield <= 0 {
			return 0;
		}
		let status = gs.cities[city].status;
		if reduced && status & City::CIVIL_DISORDER == City::CIVIL_DISORDER {
			return r#yield;
		}
		let owner = owner_of(gs, city);
		let Some(capital) = find_city(gs, player(gs, owner as u32).capital) else {
			return 0;
		};
		let gov = player(gs, owner as u32).government;
		let kind = scenario::government(gs, gov).corruption;
		if kind == CATASTROPHIC {
			return r#yield;
		}

		let mut reducers =
			City::count_improvements_with_flag(gs, city, Building::REDUCES_CITY_CORRUPTION);
		if gs.cities[city].id == player(gs, owner as u32).capital {
			reducers += CAPITAL_REDUCERS;
		}
		let world = optimal_cities(gs);
		let mut optimal = Leader::optimal_city_count(gs, owner);
		optimal += (world * reducers) / 4;
		if reduced && status & City::CELEBRATING != 0 {
			optimal += world / 4;
		}

		let m = &gs.scenario.map;
		let (city_data, k) = (&gs.cities[city], &gs.cities[capital]);
		let (cx, cy) = (i32::from(city_data.x), i32::from(city_data.y));
		let capital_distance = m.distance(i32::from(k.x), i32::from(k.y), cx, cy);
		let mut distance = capital_distance;
		for building_id in 0..gs.scenario.building_count {
			let bldg = scenario::building(gs, building_id);
			let required = bldg.required_government;
			let kinds = bldg.characteristics;
			if (required != gov && required != -1)
				|| bldg.small_wonder_flags & REDUCES_CORRUPTION == 0
			{
				continue;
			}
			let wonder = if kinds & Building::SMALL_WONDER != 0 {
				// A player without the array has the wonder in no city.
				let at = player(gs, owner as u32)
					.small_wonder_cities
					.as_deref()
					.and_then(|cities| cities.get(building_id as usize))
					.copied()
					.unwrap_or(-1);
				find_city(gs, at)
			} else if kinds & Building::WONDER != 0 {
				find_city(gs, gs.game.wonder_location(building_id))
					.filter(|&w| i32::from(gs.cities[w].owner) == owner)
			} else {
				None
			};
			if let Some(w) = wonder {
				if w == city {
					reducers += WONDER_REDUCERS;
				}
				let wc = &gs.cities[w];
				let d = gs
					.scenario
					.map
					.distance(i32::from(wc.x), i32::from(wc.y), cx, cy);
				distance = distance.min(d);
			}
		}

		let map = &gs.scenario.map;
		let quarter = (map.height + map.width) / 4;
		let mut share = match kind {
			MINIMAL => (distance * 3) / 4,
			NUISANCE | PROBLEMATIC => distance,
			RAMPANT => (distance * 3) / 2,
			COMMUNAL => quarter / 4,
			_ => quarter,
		};
		let capital_id = player(gs, owner as u32).capital;
		if capital_id == -1
			|| !gs.path_manager.are_cities_connected(
				gs,
				Some(city),
				crate::trash_array::object(&gs.city_list, capital_id),
				owner,
			) {
			share = (share * 5) / 4;
		}
		let most = (map.height + map.width) / 4;
		if most < 2 || share < 2 {
			share = 2;
		} else if share > most {
			share = most;
		}
		if reduced && status & City::CELEBRATING != 0 {
			share = (share + 1) / 2;
		}
		for _ in 0..reducers {
			share = (share + 1) / 2;
		}
		let scaled = share * r#yield;

		let mut nearer = if kind == COMMUNAL {
			player(gs, owner as u32).city_count / 2
		} else {
			(0..=gs.city_list.last)
				.filter_map(|id| find_city(gs, id))
				.filter(|&other| {
					i32::from(gs.cities[other].owner) == owner
						&& other != city
						&& nearer_capital(gs, other, city, capital, capital_distance)
				})
				.count() as i32
		};
		if nearer >= optimal {
			nearer = nearer * 2 - optimal;
		}
		let divisor = quarter * optimal;
		let numerator = quarter * ((nearer * r#yield + 1) / 2) + scaled * optimal + divisor / 2;
		let mut corruption = checked_div(numerator, divisor, function);

		let mut specialists = 0;
		for i in 0..=gs.cities[city].citizens.last {
			if let Some(z) = gs.cities[city].citizens.object(i)
				&& gs.citizens[z].status == 0
			{
				specialists += citizen_kind(gs, z).map_or(0, |kind| kind.corruption);
			}
		}
		corruption = if specialists < corruption {
			corruption - specialists
		} else {
			0
		};
		let level = player(gs, owner as u32).difficulty;
		corruption = (scenario::difficulty(gs, level).corruption_percent * corruption) / 100;
		let cap = ((CAP_TENTHS - reducers).max(0) * r#yield) / 10;
		if cap < 0 || corruption < 0 {
			return 0;
		}
		corruption.min(cap)
	}

	/// The contentment of its buildings and of those of its owner's other
	/// cities. A wonder counts where its government allows it and it is not
	/// obsolete for the owner, and a building that its owner's other cities
	/// have adds the effect it has on all cities, once per other city (or
	/// per city of the continent, for a building of continental effects). A
	/// wonder that doubles a building's happiness doubles each.
	pub fn add_happiness_from_buildings(gs: &mut GameState, city: CityRef) -> i32 {
		let owner = owner_of(gs, city);
		let mut content = 0;
		for building_id in 0..gs.scenario.building_count {
			let doubled = |gs: &GameState, v: i32| {
				if Leader::has_wonder_doubling_happiness_of(gs, owner, building_id) {
					v * 2
				} else {
					v
				}
			};
			let leader = player(gs, owner as u32);
			let bldg = scenario::building(gs, building_id);
			if bldg.happy <= 0
				&& bldg.unhappy <= 0
				&& bldg.happy_all_cities == 0
				&& bldg.unhappy_all_cities == 0
			{
				continue;
			}
			if bldg.characteristics & Building::WONDER != 0 {
				let required = bldg.required_government;
				if required != -1 && required != leader.government {
					continue;
				}
				let tech = bldg.obsolete_by;
				if tech != -1 && Leader::has_tech(gs, owner, tech) {
					continue;
				}
			}
			// A player without the array counts none.
			let mut others = i32::from(
				player(gs, owner as u32)
					.building_counts
					.as_deref()
					.and_then(|counts| counts.get(building_id as usize))
					.map_or(0, |&n| n),
			);
			if City::has_improvement(gs, city, building_id, true)
				&& !obsolete(gs, city, building_id)
			{
				others -= 1;
				let building = scenario::building(gs, building_id).happy;
				if building > 0 {
					content += doubled(gs, building);
				}
				let improvement = scenario::building(gs, building_id).unhappy;
				if improvement > 0 {
					let v = doubled(gs, improvement);
					content -= v;
					let cause = &mut gs.cities[city].unhappiness
						[City::UNHAPPY_THIS_CITY_IMPROVEMENTS as usize];
					*cause = cause.wrapping_add(v as u8);
				}
			}
			if others != 0 {
				if scenario::building(gs, building_id).characteristics
					& Building::CONTINENTAL_MOOD_EFFECTS
					!= 0
				{
					others = City::count_on_continent(gs, city, building_id);
				}
				let building = scenario::building(gs, building_id).happy_all_cities * others;
				if building > 0 {
					content += doubled(gs, building);
				}
				let improvement = scenario::building(gs, building_id).unhappy_all_cities * others;
				if improvement > 0 {
					let v = doubled(gs, improvement);
					content -= v;
					let cause = &mut gs.cities[city].unhappiness
						[City::UNHAPPY_OTHER_CITY_IMPROVEMENTS as usize];
					*cause = cause.wrapping_add(v as u8);
				}
			}
		}
		content
	}
}

impl Leader {
	/// The number of cities its corruption counts from (C3X's
	/// Leader_get_optimal_city_number): of the world size's optimal number,
	/// an eighth more for each small wonder that reduces corruption (all of it
	/// under communal corruption), a quarter more for a civilization of the
	/// trait, more for the government's kind of corruption and for an AI at
	/// the higher difficulties, scaled by the player's difficulty, and at
	/// least 1.
	pub fn optimal_city_count(gs: &mut GameState, player: i32) -> i32 {
		let world = optimal_cities(gs);
		let leader = crate::state::player(gs, player as u32);
		let kind = scenario::government(gs, leader.government).corruption;
		let wonders = Leader::count_wonders_with_small_flag(gs, player, REDUCES_CORRUPTION, None);
		let mut n = world + (wonders * world * 3) / if kind != COMMUNAL { 8 } else { 1 };
		let leader = crate::state::player(gs, player as u32);
		if scenario::civilization(gs, leader.race).has_civ_bonus(GameRace::COMMERCIAL) {
			n += world / 4;
		}
		match scenario::government(gs, leader.government).corruption {
			MINIMAL | NUISANCE => n += world / 8,
			PROBLEMATIC => n += world / 16,
			COMMUNAL => n += world * 2,
			_ => {}
		}
		let game = &gs.game;
		if game.human_players & bit(leader.id) == 0 {
			let level = game.difficulty;
			if level > 4 {
				n += world / 2;
			} else if level > 3 {
				n += world / 4;
			} else if level > 2 {
				n += world / 8;
			}
		}
		n = (scenario::difficulty(gs, leader.difficulty).optimal_cities_percent * n) / 100;
		n.max(1)
	}
}
