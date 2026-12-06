//! The city's yields, corruption and happiness: the yields of the tiles it
//! works, its production and commerce after corruption and waste, the
//! corruption itself, the number of cities a player's corruption rules
//! allow for, and its citizens' moods.
//!
//! Where the original passes the address of a local (neighbor_offset's
//! offsets, the happiness's two counts), it stays a local here. Its
//! arithmetic wraps, and its divisions by the rules' values trap on a zero
//! divisor as `idiv` does.

use civ3_base::literals::source::{float_100, marketplace_luxury_faces};
use civ3_base::x86::{checked_div, ftol};

use crate::biq::building::Building;
use crate::city::{Citizen, City, CityRef, citizen_kind};
use crate::game::Order;
use crate::map::Map;
use crate::map::map::neighbor_offset;
use crate::map::occupancy::count_units_at;
use crate::player::Player;
use crate::state::{GameState, find_city, map, player, scenario};

// The tiles a city works, neighbor_offset's first 21.
const city_tiles: i32 = 21;
// The corruption a government of each kind has (GOVT corruption, C3X's
// names): all of a yield is corrupted with catastrophic, and the distance
// to the capital counts for nothing with communal.
const minimal: i32 = 0;
const nuisance: i32 = 1;
const problematic: i32 = 2;
const rampant: i32 = 3;
const catastrophic: i32 = 4;
const communal: i32 = 5;
// What a building with the flag of reducing corruption, the city's being
// the capital and a wonder in it that reduces corruption count, and the
// most they halve the cap by (of nine tenths of the yield).
const capital_reducers: i32 = 10;
const wonder_reducers: i32 = 7;
const cap_tenths: i32 = 9;
// The yields of a city's tiles (calc_tile_yield_at's kinds).
const food: i32 = 0;
const shields: i32 = 1;
const commerce: i32 = 2;
// What the commerce's rates are in, and the factor a building's 50% gives.
const rate_tenths: i32 = 10;
const base_factor: i32 = 2;
// The most luxury resources that count for the happiness.
const max_luxuries: i32 = 11;
// count_units_at's filter of the units that keep order in a city [guess:
// military police], and its other arguments, none.
const police_filter: u32 = 4;
const any: u32 = 0xFFFF_FFFF;
// The flags of the wonders that double science (count_wonders_with_flag's).
const doubles_research: u32 = 0x10;
// The small wonders' flag that reduces corruption (the Forbidden Palace's).
const reduces_corruption: u32 = Building::reduces_corruption;
// The trait of a civilization that its optimal number of cities counts.
const optimal_cities_trait: i32 = 1;

/// The world size's optimal number of cities.
fn optimal_cities(gs: &GameState) -> i32 {
	let size = gs.scenario.map.world.world_size;
	scenario::record(&gs.scenario.world_sizes, size).optimal_cities
}

/// Whether the owner knows the tech that makes a building obsolete, which
/// none below 0 does.
fn obsolete(gs: &GameState, city: CityRef, b: i32) -> bool {
	let tech = scenario::building(gs, b).obsolete_by;
	tech >= 0 && Player::has_tech(gs, i32::from(gs.cities[city].owner), tech)
}

fn owner_of(gs: &GameState, city: CityRef) -> i32 {
	i32::from(gs.cities[city].owner)
}

/// The original's comparison of two cities' distances to the capital,
/// inlined in corrupted_yield's loop over the owner's cities: `other` is
/// nearer by the map's own measure (the larger of the axes' distances less
/// a quarter of the smaller's share), or as near and founded earlier
/// (Date::compare_founding) or with a lower id.
fn nearer_capital(
	gs: &GameState,
	other: CityRef,
	city: CityRef,
	capital: CityRef,
	distance: i32,
) -> bool {
	let m = &gs.scenario.map;
	let (o, c, k) = (&gs.cities[other], &gs.cities[city], &gs.cities[capital]);
	let dx = m.distance_x(i32::from(k.x), i32::from(o.x));
	let ax = if dx < 0 { -dx } else { dx };
	let dy = m.distance_y(i32::from(k.y), i32::from(o.y));
	let ay = if dy < 0 { -dy } else { dy };
	let larger = if ax > ay { ax } else { ay };
	let smaller = if ax < ay { ax } else { ay };
	let d = larger - ((ay + ax) / 2 - smaller + 1) / 2;
	if d < distance {
		return true;
	}
	if d != distance {
		return false;
	}
	match o.founded.compare_founding(&c.founded) {
		Order::earlier => true,
		Order::same => o.id < c.id,
		Order::later => false,
	}
}

/// Its tile's yields of each kind added to its tiles' yields.
fn add_tile_yields(gs: &mut GameState, city: CityRef, x: i32, y: i32) {
	for k in food..=commerce {
		let v = City::tile_yield_at(gs, city, k, x, y);
		gs.cities[city].tile_yields[k as usize] += v;
	}
}

impl City {
	/// A tile's food, shields or commerce (kinds 0 to 2, else 0) for the
	/// city's owner, as the map's yields give them for the tile's terrain.
	/// The kind's slot holds the owner's byte meanwhile, which nothing
	/// reads.
	pub fn tile_yield_at(gs: &mut GameState, city: CityRef, kind: i32, x: i32, y: i32) -> i32 {
		if !(food..=commerce).contains(&kind) {
			return 0;
		}
		let player = owner_of(gs, city);
		let terrain = gs.tiles[map::tile_at(gs, x, y)].terrain_type();
		match kind {
			food => Map::food_yield_at(gs, x, y, terrain, player, 0, Some(city)),
			shields => Map::shield_yield_at(gs, x, y, terrain, player, 0, Some(city)),
			_ => Map::commerce_yield_at(gs, x, y, terrain, player, 0, Some(city)),
		}
	}

	/// The yields of its tiles (its own and those of its area it works), the
	/// food its citizens eat, then its production, commerce and happiness.
	/// neighbor_offset's offsets are locals of the frame.
	pub fn recompute_yields_and_happiness(gs: &mut GameState, city: CityRef) {
		let (mut dx, mut dy) = (0, 0);
		gs.cities[city].tile_yields = [0; 3];
		let place = |gs: &GameState, n: i32, dx: &mut i32, dy: &mut i32| {
			neighbor_offset(n, dx, dy);
			let m = &gs.scenario.map;
			let c = &gs.cities[city];
			let x = m.wrap_x(i32::from(c.x) + *dx);
			let y = m.wrap_y(i32::from(c.y) + *dy);
			(x, y, m.in_bounds(x, y))
		};
		let (x, y, on) = place(gs, 0, &mut dx, &mut dy);
		if on {
			add_tile_yields(gs, city, x, y);
		}
		for n in 1..city_tiles {
			let (x, y, on) = place(gs, n, &mut dx, &mut dy);
			if !on || i32::from(gs.tiles[map::tile_at(gs, x, y)].city_area) != gs.cities[city].id {
				continue;
			}
			let (x, y, on) = place(gs, n, &mut dx, &mut dy);
			if on {
				add_tile_yields(gs, city, x, y);
			}
		}

		let per = gs.scenario.rules.food_per_citizen;
		let c = &gs.cities[city];
		let eaten = if c.status & City::civil_disorder == City::civil_disorder {
			c.tile_yields[food as usize]
		} else {
			let size = c.population.size;
			let mut resisting = 0;
			let mut i = 0;
			while i <= c.citizens.last {
				if let Some(z) = crate::id_list::object(&c.citizens, i)
					&& gs.citizens[z].status != 0
				{
					resisting += 1;
				}
				i += 1;
			}
			(size - resisting) * per
		};
		let c = &mut gs.cities[city];
		c.yields[City::food_eaten as usize] = eaten;
		c.yields[City::food_surplus as usize] = c.tile_yields[food as usize] - eaten;
		City::recompute_production(gs, city);
		City::recompute_commerce(gs, city);
		City::recompute_happiness(gs, city);
	}

	/// The shields its tiles yield less waste, with its buildings' bonuses.
	/// The bonus is in quarters: 4 is the shields as they are. Of the
	/// buildings that replace others, only the one of the largest bonus
	/// counts, where the city has the one it replaces.
	pub fn recompute_production(gs: &mut GameState, city: CityRef) {
		let tiles = gs.cities[city].tile_yields[shields as usize];
		let waste = City::corrupted_yield(gs, city, tiles, true);
		let c = &mut gs.cities[city];
		c.yields[City::shield_waste as usize] = waste;
		c.yields[City::shields_net as usize] = c.tile_yields[shields as usize] - waste;
		let mut quarters = 4;
		let mut replacing = 0;
		let mut b = 0;
		while b < gs.scenario.building_count {
			if City::has_improvement(gs, city, b, true) && !obsolete(gs, city, b) {
				let bldg = scenario::building(gs, b);
				if bldg.flags & Building::replaces_other_buildings != 0 {
					if City::has_improvement(gs, city, bldg.required_building, true) {
						let production = scenario::building(gs, b).production;
						if replacing <= production {
							replacing = production;
						}
					}
				} else {
					quarters += bldg.production;
				}
			}
			b += 1;
		}
		let c = &mut gs.cities[city];
		c.yields[City::shields_net as usize] =
			((quarters + replacing) * c.yields[City::shields_net as usize]) / 4;
	}

	/// The commerce of its tiles and tourism less corruption, shared out by
	/// its owner's rates, with its buildings' bonuses; and its specialists'
	/// commerce. The rates are the owner's in tenths, rounded, the luxury's
	/// given way to the science's where the two would take more than there
	/// is; a building of a 50% bonus adds one half to its kind, and a wonder
	/// that doubles science in the city two.
	pub fn recompute_commerce(gs: &mut GameState, city: CityRef) {
		let mut tourism = 0;
		let tiles = gs.cities[city].tile_yields[commerce as usize];
		let mut b = 0;
		while b < gs.scenario.building_count {
			if City::has_improvement(gs, city, b, true) {
				tourism += City::tourism(gs, city, b);
			}
			b += 1;
		}
		let total = tourism + tiles;
		let corruption = City::corrupted_yield(gs, city, total, false);
		let owner = owner_of(gs, city);
		let (luxury_rate, science_rate) = {
			let p = player(gs, owner as u32);
			(p.luxury_rate, p.science_rate)
		};
		let c = &mut gs.cities[city];
		c.yields[City::corruption as usize] = corruption;
		let net = total - corruption;
		c.yields[City::commerce_net as usize] = net;
		c.yields[City::luxury as usize] = (luxury_rate * net + 5) / rate_tenths;
		let science = (science_rate * net + 5) / rate_tenths;
		c.yields[City::science as usize] = science;
		if science + c.yields[City::luxury as usize] > net {
			c.yields[City::luxury as usize] = net - science;
		}

		let (mut luxury_factor, mut science_factor, mut tax_factor) =
			(base_factor, base_factor, base_factor);
		let mut b = 0;
		while b < gs.scenario.building_count {
			if City::has_improvement(gs, city, b, true) && !obsolete(gs, city, b) {
				let flags = scenario::building(gs, b).flags;
				if flags & Building::luxury_50 != 0 {
					luxury_factor += 1;
				}
				if flags & Building::research_50 != 0 {
					science_factor += 1;
				}
				if flags & Building::tax_50 != 0 {
					tax_factor += 1;
				}
			}
			b += 1;
		}
		let c = &mut gs.cities[city];
		c.yields[City::tax as usize] = c.yields[City::commerce_net as usize]
			- c.yields[City::science as usize]
			- c.yields[City::luxury as usize];
		let wonders = Player::count_wonders_with_flag(gs, owner, doubles_research, Some(city));
		science_factor += wonders * 2;
		let c = &mut gs.cities[city];
		c.yields[City::luxury as usize] = (luxury_factor * c.yields[City::luxury as usize]) / 2;
		c.yields[City::science as usize] = (science_factor * c.yields[City::science as usize]) / 2;
		c.yields[City::tax as usize] = (tax_factor * c.yields[City::tax as usize]) / 2;
		let wealth = City::wealth_income(gs, city);
		let c = &mut gs.cities[city];
		c.yields[City::tax as usize] += wealth;
		for k in City::luxury..=City::tax {
			if c.yields[k as usize] < 0 {
				c.yields[k as usize] = 0;
			}
		}
		c.yields[City::commerce_net as usize] = c.yields[City::tax as usize]
			+ c.yields[City::science as usize]
			+ c.yields[City::luxury as usize];

		for k in City::specialist_luxury..=City::specialist_tax {
			c.yields[k as usize] = 0;
		}
		let mut i = 0;
		while i <= gs.cities[city].citizens.last {
			if let Some(z) = gs.cities[city].citizens.object(i)
				&& gs.citizens[z].status == 0
			{
				let (luxury, research, tax) = citizen_kind(gs, z)
					.map_or((0, 0, 0), |kind| (kind.luxury, kind.research, kind.tax));
				let c = &mut gs.cities[city];
				c.yields[City::specialist_luxury as usize] += luxury;
				c.yields[City::specialist_science as usize] += research;
				c.yields[City::specialist_tax as usize] += tax;
			}
			i += 1;
		}
	}

	/// Its citizens' moods, from its buildings, luxuries, police, the draft
	/// and war, and the causes of their unhappiness. The two counts are
	/// locals whose addresses the callees that add to them get: `happy` is
	/// the faces that make citizens happy (content ones, then unhappy ones)
	/// or, below 0, unhappy, `content` those that make unhappy citizens
	/// content or, below 0, happy ones content.
	pub fn recompute_happiness(gs: &mut GameState, city: CityRef) {
		let mut content = 0;
		let mut happy = 0;
		City::set_base_moods(gs, city);
		City::add_happiness_from_buildings(gs, city, &mut content, &mut happy);
		let draft_turns = gs.cities[city].draft_unhappy_turns;
		if draft_turns > 0 {
			let faces = checked_div(
				draft_turns - 1,
				gs.scenario.rules.draft_turn_penalty,
				"City::recompute_happiness",
			) + 1;
			happy -= faces;
			let causes = &mut gs.cities[city].unhappiness;
			causes[City::unhappy_draft as usize] =
				causes[City::unhappy_draft as usize].wrapping_add(faces as u8);
		}
		if City::resisting_citizens(gs, city, any as i32) <= 0 {
			let c = &gs.cities[city];
			let (x, y) = (i32::from(c.x), i32::from(c.y));
			let police = count_units_at(gs, x, y, police_filter, any as i32, 0, any as i32);
			let owner = u32::from(gs.cities[city].owner);
			let limit =
				scenario::government(gs, player(gs, owner).government).military_police_limit;
			content += if limit < 0 || police < 0 {
				0
			} else if police > limit {
				limit
			} else {
				police
			};
		}
		let specialists = City::specialist_commerce(gs, city, 0, false);
		let luxury = specialists + City::rate_commerce(gs, city, 0, false);
		happy += checked_div(
			luxury,
			gs.scenario.rules.citizens_per_happy_face,
			"City::recompute_happiness",
		);
		let mut luxuries = 0;
		let mut g = 0;
		while g < gs.scenario.resource_count {
			if City::has_resource(gs, city, g) {
				let good = scenario::resource(gs, g);
				if good.is_luxury() && luxuries < max_luxuries {
					luxuries += 1;
				}
			}
			g += 1;
		}
		let mut faces = luxuries;
		if City::count_improvements_with_flag(gs, city, Building::increases_luxury_trade) > 0 {
			faces = marketplace_luxury_faces.get()[luxuries as usize];
		}
		let c = &mut gs.cities[city];
		let propaganda = c.propaganda_unhappy;
		let cause = &mut c.unhappiness[City::unhappy_propaganda as usize];
		*cause = cause.wrapping_add(propaganda as u8);
		happy += faces - propaganda;
		let rush_turns = c.rush_unhappy_turns;
		if rush_turns > 0 {
			let rushed = checked_div(
				rush_turns - 1,
				gs.scenario.rules.hurry_turn_penalty,
				"City::recompute_happiness",
			) + 1;
			happy -= rushed;
			let cause = &mut gs.cities[city].unhappiness[City::unhappy_oppression as usize];
			*cause = cause.wrapping_add(rushed as u8);
		}
		City::add_war_happiness(gs, city, &mut content, &mut happy);
		City::add_war_weariness(gs, city, &mut content, &mut happy);
		City::add_nationality_unhappiness(gs, city, &mut content, &mut happy);

		let moods = |gs: &mut GameState, n: i32, from: i32, to: i32| {
			City::change_moods(gs, city, n, from, to)
		};
		// The faces that make citizens happier go to the content first, half
		// as many again to the unhappy, and one unhappy citizen is made
		// content where that leaves one face over; those that make them
		// unhappier the same way round.
		let spread = |gs: &mut GameState, n: i32, towards: i32, away: i32| {
			let first = moods(gs, n, Citizen::content, towards);
			let second = moods(gs, (n - first) / 2, away, towards);
			if n > first + second * 2 {
				moods(gs, 1, away, Citizen::content);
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
			spread(gs, a, Citizen::happy, Citizen::unhappy);
			City::change_moods(gs, city, -b, Citizen::happy, Citizen::content);
		} else if a <= 0 && b >= 0 {
			if b > -a {
				b += a;
				a = 0;
			} else {
				a += b;
				b = 0;
			}
			spread(gs, -a, Citizen::unhappy, Citizen::happy);
			City::change_moods(gs, city, b, Citizen::unhappy, Citizen::content);
		} else if a > 0 {
			City::change_moods(gs, city, b, Citizen::unhappy, Citizen::content);
			spread(gs, a, Citizen::happy, Citizen::unhappy);
		} else {
			City::change_moods(gs, city, -b, Citizen::happy, Citizen::content);
			spread(gs, -a, Citizen::unhappy, Citizen::happy);
		}

		// The causes of unhappiness as percentages of their sum, once a
		// citizen is unhappy, through doubles as the original's float
		// arithmetic.
		let unhappy_citizens = City::citizens_in_mood(gs, city, Citizen::unhappy);
		let causes = &mut gs.cities[city].unhappiness;
		if unhappy_citizens == 0 {
			*causes = [0; City::unhappy_causes as usize];
			return;
		}
		let mut sum = 0i32;
		for k in 0..City::unhappy_causes as usize {
			sum += i32::from(causes[k]);
		}
		if sum == 0 {
			return;
		}
		let total = f64::from(sum);
		let hundred = f64::from(*float_100.get());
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
	pub fn corrupted_yield(gs: &mut GameState, city: CityRef, r#yield: i32, reduced: bool) -> i32 {
		let function = "city_compute_corrupted_yield";
		if r#yield <= 0 {
			return 0;
		}
		let status = gs.cities[city].status;
		if reduced && status & City::civil_disorder == City::civil_disorder {
			return r#yield;
		}
		let owner = owner_of(gs, city);
		let Some(capital) = find_city(gs, player(gs, owner as u32).capital) else {
			return 0;
		};
		let gov = player(gs, owner as u32).government;
		let kind = scenario::government(gs, gov).corruption;
		if kind == catastrophic {
			return r#yield;
		}

		let mut reducers = 0;
		let mut b = 0;
		while b < gs.scenario.building_count {
			if City::has_improvement(gs, city, b, true)
				&& !City::improvement_obsolete(gs, city, b)
				&& scenario::building(gs, b).flags & Building::reduces_city_corruption != 0
			{
				reducers += 1;
			}
			b += 1;
		}
		if gs.cities[city].id == player(gs, owner as u32).capital {
			reducers += capital_reducers;
		}
		let world = optimal_cities(gs);
		let mut optimal = Player::optimal_city_count(gs, owner);
		optimal += (world * reducers) / 4;
		if reduced && status & City::celebrating != 0 {
			optimal += world / 4;
		}

		let m = &gs.scenario.map;
		let (c, k) = (&gs.cities[city], &gs.cities[capital]);
		let (cx, cy) = (i32::from(c.x), i32::from(c.y));
		let capital_distance = m.distance(i32::from(k.x), i32::from(k.y), cx, cy);
		let mut distance = capital_distance;
		let mut b = 0;
		while b < gs.scenario.building_count {
			let bldg = scenario::building(gs, b);
			let required = bldg.required_government;
			let kinds = bldg.characteristics;
			if !((required != gov && required != -1)
				|| bldg.small_wonder_flags & reduces_corruption == 0)
			{
				let mut wonder = None;
				if kinds & Building::small_wonder != 0 {
					// A player without the array has the wonder in no city.
					let at = player(gs, owner as u32)
						.small_wonder_cities
						.as_deref()
						.and_then(|cities| cities.get(b as usize))
						.map_or(-1, |&at| at);
					wonder = find_city(gs, at);
				} else if kinds & Building::wonder != 0 {
					wonder = find_city(gs, gs.game.wonder_city(b));
					if let Some(w) = wonder
						&& i32::from(gs.cities[w].owner) != owner
					{
						wonder = None;
					}
				}
				if let Some(w) = wonder {
					if w == city {
						reducers += wonder_reducers;
					}
					let wc = &gs.cities[w];
					let d = gs
						.scenario
						.map
						.distance(i32::from(wc.x), i32::from(wc.y), cx, cy);
					if d < distance {
						distance = d;
					}
				}
			}
			b += 1;
		}

		let m = &gs.scenario.map;
		let quarter = (m.height + m.width) / 4;
		let mut share = match kind {
			minimal => (distance * 3) / 4,
			nuisance | problematic => distance,
			rampant => (distance * 3) / 2,
			communal => quarter / 4,
			_ => quarter,
		};
		let capital_id = player(gs, owner as u32).capital;
		if capital_id == -1
			|| !gs.trade_net.connected(
				gs,
				Some(city),
				crate::id_list::object(&gs.city_list, capital_id),
				owner,
			) {
			share = (share * 5) / 4;
		}
		let most = (m.height + m.width) / 4;
		if most < 2 || share < 2 {
			share = 2;
		} else if share > most {
			share = most;
		}
		if reduced && status & City::celebrating != 0 {
			share = (share + 1) / 2;
		}
		let mut r = reducers;
		while r > 0 {
			share = (share + 1) / 2;
			r -= 1;
		}
		let scaled = share * r#yield;

		let mut nearer = 0;
		if kind == communal {
			nearer = player(gs, owner as u32).city_count / 2;
		} else {
			let mut id = 0;
			while id <= gs.city_list.last {
				if let Some(other) = find_city(gs, id)
					&& i32::from(gs.cities[other].owner) == owner
					&& other != city
					&& nearer_capital(gs, other, city, capital, capital_distance)
				{
					nearer += 1;
				}
				id += 1;
			}
		}
		if nearer >= optimal {
			nearer = nearer * 2 - optimal;
		}
		let divisor = quarter * optimal;
		let numerator = quarter * ((nearer * r#yield + 1) / 2) + scaled * optimal + divisor / 2;
		let mut corruption = checked_div(numerator, divisor, function);

		let mut specialists = 0;
		let mut i = 0;
		while i <= gs.cities[city].citizens.last {
			if let Some(z) = gs.cities[city].citizens.object(i)
				&& gs.citizens[z].status == 0
			{
				specialists += citizen_kind(gs, z).map_or(0, |kind| kind.corruption);
			}
			i += 1;
		}
		corruption = if specialists < corruption {
			corruption - specialists
		} else {
			0
		};
		let level = player(gs, owner as u32).difficulty;
		corruption = (scenario::difficulty(gs, level).corruption_percent * corruption) / 100;
		let left = cap_tenths - reducers;
		let left = if left < 0 { 0 } else { left };
		let cap = (left * r#yield) / 10;
		if cap < 0 || corruption < 0 {
			return 0;
		}
		if corruption > cap { cap } else { corruption }
	}

	/// Adds the contentment of its buildings and of those of its owner's
	/// other cities to `content`; the second count is passed and not read. A
	/// wonder counts where its government allows it and it is not obsolete
	/// for the owner, and a building that its owner's other cities have adds
	/// the effect it has on all cities, once per other city (or per city of
	/// the continent, for a building of continental effects). A wonder that
	/// doubles a building's happiness doubles each.
	pub fn add_happiness_from_buildings(
		gs: &mut GameState,
		city: CityRef,
		content: &mut i32,
		unused: &mut i32,
	) {
		let owner = owner_of(gs, city);
		let mut b = 0;
		while b < gs.scenario.building_count {
			let doubled = |gs: &GameState, v: i32| {
				if Player::has_wonder_doubling_happiness_of(gs, owner, b) {
					v * 2
				} else {
					v
				}
			};
			let p = player(gs, owner as u32);
			let bldg = scenario::building(gs, b);
			if bldg.characteristics & Building::wonder != 0 {
				let required = bldg.required_government;
				if required != -1 && required != p.government {
					b += 1;
					continue;
				}
				let tech = bldg.obsolete_by;
				if tech != -1 && Player::has_tech(gs, owner, tech) {
					b += 1;
					continue;
				}
			}
			// A player without the array counts none.
			let mut others = i32::from(
				player(gs, owner as u32)
					.building_counts
					.as_deref()
					.and_then(|counts| counts.get(b as usize))
					.map_or(0, |&n| n),
			);
			if City::has_improvement(gs, city, b, true) && !obsolete(gs, city, b) {
				others -= 1;
				let h = scenario::building(gs, b).happy;
				if h > 0 {
					*content += doubled(gs, h);
				}
				let u = scenario::building(gs, b).unhappy;
				if u > 0 {
					let v = doubled(gs, u);
					*content -= v;
					let cause = &mut gs.cities[city].unhappiness
						[City::unhappy_this_city_improvements as usize];
					*cause = cause.wrapping_add(v as u8);
				}
			}
			if others != 0 {
				if scenario::building(gs, b).characteristics & Building::continental_mood_effects
					!= 0
				{
					others = City::count_on_continent(gs, city, b);
				}
				let h = scenario::building(gs, b).happy_all_cities * others;
				if h > 0 {
					*content += doubled(gs, h);
				}
				let u = scenario::building(gs, b).unhappy_all_cities * others;
				if u > 0 {
					let v = doubled(gs, u);
					*content -= v;
					let cause = &mut gs.cities[city].unhappiness
						[City::unhappy_other_city_improvements as usize];
					*cause = cause.wrapping_add(v as u8);
				}
			}
			b += 1;
		}
	}
}

impl Player {
	/// The number of cities its corruption counts from (C3X's
	/// Leader_get_optimal_city_number): of the world size's optimal number,
	/// an eighth more for each small wonder that reduces corruption (all of it
	/// under communal corruption), a quarter more for a civilization of the
	/// trait, more for the government's kind of corruption and for an AI at
	/// the higher difficulties, scaled by the player's difficulty, and at
	/// least 1.
	pub fn optimal_city_count(gs: &mut GameState, player: i32) -> i32 {
		let world = optimal_cities(gs);
		let p = crate::state::player(gs, player as u32);
		let kind = scenario::government(gs, p.government).corruption;
		let wonders = Player::count_wonders_with_small_flag(gs, player, reduces_corruption, None);
		let mut n = world + (wonders * world * 3) / if kind != communal { 8 } else { 1 };
		let p = crate::state::player(gs, player as u32);
		if scenario::civilization(gs, p.race).has_trait(optimal_cities_trait) as u8 != 0 {
			n += world / 4;
		}
		match scenario::government(gs, p.government).corruption {
			minimal | nuisance => n += world / 8,
			problematic => n += world / 16,
			communal => n += world * 2,
			_ => {}
		}
		let game = &gs.game;
		if game.human_players & (1u32 << (p.id as u32 & 31)) == 0 {
			let level = game.difficulty;
			if level > 4 {
				n += world / 2;
			} else if level > 3 {
				n += world / 4;
			} else if level > 2 {
				n += world / 8;
			}
		}
		n = (scenario::difficulty(gs, p.difficulty).optimal_cities_percent * n) / 100;
		if n < 1 { 1 } else { n }
	}
}
