//! Behavior-level tests for headless player rules on a deterministic
//! pseudo-random world of records, players, map, cities, citizens, and units.
//! Labeled expected outputs cover queries, builds and costs, economy, research,
//! choices, governments, names, score, improvement tables, palace and text
//! helpers, and turn income with palace levels. Static players, palaces, and map
//! wrapping are initialized to match normal game start-up.

use std::fmt::Write;

use civ3_base::FixedString;
use civ3_engine::state::EngineState;

use crate::city::{Citizen, City};
use crate::game::Game;
use crate::map::{Civ3World, Tile};
use crate::palace::Palace;
use crate::player::player_economy::unit_support;
use crate::player::player_government::anarchy_length;
use crate::player::player_queries::viewer_has_tech;
use crate::player::score::compute_score;
use crate::player::{CustomText, Leader};
use crate::score::{Histograph, HistographItem};
use crate::state::{Cx, GameState, find_city, find_unit};
use crate::testing::{Headless, Lcg, assert_expected};
use crate::unit::Unit;

const T: i32 = 24;
const B: i32 = 24;
const U: i32 = 12;
const G: i32 = 5;
const D: i32 = 4;
const W: i32 = 3;
const C: i32 = 8;
const NP: i32 = 8;
const NC: i32 = 10;
const NU: i32 = 24;
const MW: i32 = 12;
const MH: i32 = 8;
const L: i32 = 3;
const R: i32 = 6;

fn text<const N: usize>(field: &mut FixedString<N>, s: &str) {
	field.assign(s.as_bytes());
}

fn build(cx: &mut Cx<'_>, rng: &mut Lcg) {
	// Initialize static players and palaces as at game start-up.
	crate::game_statics::players_initialize(cx.gs);
	crate::game_statics::palaces_initialize(cx.gs);
	let scenario = &mut cx.gs.scenario;
	scenario.resize_techs(T);
	for t in 0..T {
		let x = &mut scenario.techs.as_mut().unwrap()[t as usize];
		x.era = rng.below(5) - 1;
		x.cost = 10 + rng.below(90);
		x.flags = rng.next() & 0x62_7fff;
		for prerequisite in &mut x.prerequisites {
			*prerequisite = if t > 0 && rng.below(3) == 0 {
				rng.below(t)
			} else {
				-1
			};
		}
		text(&mut x.name, &format!("Tech{t}"));
		text(&mut x.civilopedia, &format!("TECH_{t}"));
	}
	scenario.resize_governments(G);
	for g in 0..G {
		let x = &mut scenario.governments.as_mut().unwrap()[g as usize];
		x.free_units = rng.below(5) - 1;
		x.unit_cost = rng.below(3);
		x.free_units_per_town = rng.below(3);
		x.free_units_per_city = rng.below(3);
		x.free_units_per_metropolis = rng.below(3);
		x.requires_maintenance = rng.below(2);
		x.rate_cap = 4 + rng.below(7);
		x.war_weariness = rng.below(3);
		x.required_tech = rng.below(T + 1) - 1;
		x.corruption = rng.below(5);
		x.ruler_title_pairs = rng.below(5);
		for (a, titles) in x.ruler_titles.iter_mut().enumerate() {
			for (b, title) in titles.iter_mut().enumerate() {
				if rng.below(3) != 0 {
					text(title, &format!("Ruler{g}{a}{b}"));
				}
			}
		}
	}
	scenario.resize_buildings(B);
	for b in 0..B {
		let x = &mut scenario.buildings.as_mut().unwrap()[b as usize];
		x.flags = rng.next();
		x.characteristics = rng.next() & 0xfff;
		x.wonder_flags = rng.next() & 0x3fff;
		x.small_wonder_flags = rng.next() & 0xfff;
		x.required_tech = rng.below(T + 1) - 1;
		x.obsolete_by = if rng.below(3) == 0 { rng.below(T) } else { -1 };
		x.required_government = if rng.below(4) == 0 { rng.below(G) } else { -1 };
		x.required_building = if rng.below(5) == 0 { rng.below(B) } else { -1 };
		x.required_building_count = rng.below(4);
		x.spaceship_part = if rng.below(5) == 0 { rng.below(3) } else { -1 };
		x.cost = 1 + rng.below(200);
		x.maintenance = rng.below(4);
		x.gain_in_every_city = if rng.below(6) == 0 { rng.below(B) } else { -1 };
		x.gain_on_continent = if rng.below(6) == 0 { rng.below(B) } else { -1 };
		x.armies_required = rng.below(2);
		x.doubles_happiness_of = if rng.below(4) == 0 { rng.below(B) } else { -1 };
		text(&mut x.name, &format!("Bldg{b}"));
	}
	scenario.unit_types_resize(U);
	for t in 0..U {
		let x = &mut scenario.unit_types.as_mut().unwrap()[t as usize];
		x.unit_class = rng.below(3);
		x.attack = rng.below(8);
		x.defence = rng.below(8);
		x.bombard_strength = rng.below(4);
		x.movement = 1 + rng.below(3);
		x.shield_cost = 10 + rng.below(60);
		x.available_to = rng.next();
		x.required_tech = rng.below(T + 1) - 1;
		x.abilities = rng.next();
		x.more_abilities = 0;
		x.ai_strategies = rng.next() & 0x7ffff;
		x.base_type = if rng.below(4) == 0 { rng.below(U) } else { -1 };
		x.requires_support = rng.below(2);
		x.upgrade_to = if rng.below(3) == 0 && t + 1 < U {
			t + 1 + rng.below(U - t - 1)
		} else {
			-1
		};
		text(&mut x.name, &format!("Unit{t}"));
	}
	scenario.resize_difficulties(D);
	for d in 0..D {
		let x = &mut scenario.difficulties.as_mut().unwrap()[d as usize];
		x.cost_factor = 6 + rng.below(8);
		x.bonus_per_city = rng.below(3);
		x.additional_free_support = rng.below(4);
		x.max_government_transition = rng.below(4);
		x.optimal_cities_percent = 80 + rng.below(40);
	}
	scenario.resize_world_sizes(W);
	for w in 0..W {
		let x = &mut scenario.world_sizes.as_mut().unwrap()[w as usize];
		x.optimal_cities = 8 + rng.below(10);
		x.tech_rate = 100 + rng.below(300);
	}
	scenario.resize_civilizations(C);
	for c in 0..C {
		let x = &mut scenario.civilizations.as_mut().unwrap()[c as usize];
		x.id = c;
		x.traits = rng.next();
		x.leader_gender = rng.below(2);
		x.aggression = rng.below(5) - 2;
		for tech in &mut x.free_techs {
			*tech = if rng.below(2) != 0 { rng.below(T) } else { -1 };
		}
		text(&mut x.noun, &format!("Noun{c}"));
		text(&mut x.adjective, &format!("Adj{c}"));
	}
	scenario.resources_resize(R);
	for g in scenario.resources.as_mut().unwrap() {
		g.r#type = rng.below(3);
	}
	let ru = &mut scenario.rules;
	ru.spaceship_part_count = 3;
	ru.spaceship_parts = Some((0..3).map(|_| 1 + rng.below(3)).collect());
	ru.city_level_max_size[0] = 6 + rng.below(3);
	ru.city_level_max_size[1] = 12 + rng.below(3);
	ru.battle_created_unit = rng.below(U);
	ru.cities_per_army = 1 + rng.below(4);
	ru.future_tech_cost = 50 + rng.below(100);
	ru.max_research_turns = 40 + rng.below(20);
	ru.min_research_turns = 4 + rng.below(5);
	ru.golden_age_turns = 20;

	let game = &mut cx.gs.game;
	game.players_with_tech = Some((0..T).map(|_| (rng.next() & 0xff) as i32).collect());
	let mut cities = Vec::new();
	let mut built = Vec::new();
	for _ in 0..B {
		cities.push(if rng.below(3) == 0 {
			rng.below(NC + 2) - 1
		} else {
			-1
		});
		built.push(rng.below(2) as u8);
	}
	game.wonder_cities = Some(cities);
	game.wonders_built = Some(built);
	game.active_players = 0xff & !(1u32 << (2 + rng.below(5)));
	game.human_players = 1 << 1;
	game.difficulty = rng.below(D);
	game.flags = rng.next() & (0x200 | 0x2 | 0x4 | 0x26000 | 0x80 | 0x1800);
	game.turn = 40 + rng.below(40);
	game.last_player = NP - 1;
	game.active_races = rng.next();
	for condition in &mut game.victory_conditions {
		*condition = rng.below(300000);
	}
	cx.gs.scenario.game_setup.is_scenario = 0;

	// The start-up's: a lookup outside the slots gives no unit.
	cx.gs.tile_units.no_unit = -1;
	let map = &mut cx.gs.scenario.map;
	map.width = MW;
	map.height = MH;
	map.wrap_flags = Civ3World::WRAPS_X;
	map.world.world_size = rng.below(W);
	map.world.barbarian_activity = rng.below(3);
	assert!(Civ3World::set_num_tiles(cx, (MW / 2 * MH) as u32));
	for i in 0..i32::from(cx.gs.scenario.map.tile_count) {
		let t = cx.gs.scenario.map.tile(cx.gs, i);
		let tile = &mut cx.gs.tiles[t];
		tile.continent = rng.below(L) as i16;
		tile.territory = rng.below(NP + 1) as u8;
		for visible in &mut tile.visible {
			*visible = rng.next();
		}
		tile.visible_by_recon = rng.next();
		tile.flags[Tile::TERRAIN] = (rng.below(14) as u32) << 12;
		if rng.below(5) == 0 {
			tile.flags[Tile::OVERLAYS] |= Tile::CAMP;
		}
		tile.barbarian_camp_id = rng.below(10) as i16;
	}

	let turn = cx.gs.game.turn;
	for i in 0..32 {
		let gs = &mut *cx.gs;
		let leader = &mut gs.players[i as usize];
		leader.id = i;
		if i >= NP {
			continue;
		}
		leader.race = i % C;
		leader.government = rng.below(G);
		leader.era = rng.below(4);
		for other in 0..32 {
			leader.contact[other] = rng.next() & 0x7f;
			leader.at_war[other] = rng.below(2) as u8;
			leader.treaties[other] = rng.next() & 7;
			leader.alliances[other] = u32::from(rng.below(4) == 0);
			leader.gold_per_turn_paid[other] = rng.below(5);
			leader.war_weariness_by_player[other] = rng.below(100);
			leader.relations[other][13] = rng.below(6);
			leader.relations[other][14] = rng.below(5);
		}
		leader.gold_key = rng.below(500);
		leader.gold_rest = rng.below(500);
		leader.luxury_rate = rng.below(4);
		leader.science_rate = rng.below(6);
		leader.tax_rate = rng.below(6);
		leader.research = rng.below(T + 1) - 1;
		leader.research_bulbs = rng.below(300);
		leader.research_turns = rng.below(20);
		leader.age_flags = rng.next() & 1;
		leader.science_age_end = turn + rng.below(10) - 5;
		leader.power_rank = rng.below(32);
		leader.power = rng.below(100);
		leader.mobilized = rng.below(2);
		leader.difficulty = rng.below(D);
		leader.flags = rng.next();
		leader.army_count = rng.below(3) as i16;
		for count in &mut leader.units_by_strategy {
			*count = rng.below(10) as i16;
		}
		leader.culture.total = rng.below(20000);
		leader.tiles_discovered = rng.below(60);
		leader.score = civ3_base::F32::new(rng.below(1000) as f32 / 3.0);
		leader.victory_points[0] = rng.below(500);
		leader.capital = rng.below(NC + 1) - 1;
		Leader::allocate_arrays(gs, i);
		Leader::clear_arrays(gs, i);
		let leader = &mut gs.players[i as usize];
		for b in 0..B as usize {
			leader.building_counts.as_mut().unwrap()[b] = rng.below(3) as i16;
			leader.small_wonder_cities.as_mut().unwrap()[b] =
				if rng.below(4) == 0 { rng.below(NC) } else { -1 };
			leader.improvement_weights.as_mut().unwrap()[b] = (rng.below(5) - 2) as i16;
		}
		for k in 0..3 {
			leader.spaceship_parts.as_mut().unwrap()[k] = rng.below(3) as i16;
		}
		for t in 0..U as usize {
			leader.unit_type_counts.as_mut().unwrap()[t] = rng.below(4) as i16;
			leader.unit_weights.as_mut().unwrap()[t] = (rng.below(5) - 2) as i16;
		}
		for g in 0..R as usize {
			leader.spare_resources.as_mut().unwrap()[g] = rng.below(3) as u8;
			for other in 0..32 {
				for k in 0..3 {
					leader.resource_trades.as_mut().unwrap()[(g * 32 + other) * 3 + k] =
						u8::from(rng.below(3) == 0);
				}
			}
		}
		leader.allocate_landmass_arrays(L);
		for l in 0..L as usize {
			leader.cities_on_landmass.as_mut().unwrap()[l] = rng.below(3);
		}
	}

	cx.gs.scenario.map.resource_counts = Some((0..R).map(|_| rng.below(4)).collect());
	let tiles = MW / 2 * MH;
	for n in 0..NC {
		let mut id = -1;
		let gs = &mut *cx.gs;
		let made = gs.cities.insert(City::default());
		gs.cities[made] = City::new(gs, cx.es, made);
		let city = gs
			.city_list
			.insert(&mut gs.deferred_deletions, &mut id, || Some(made))
			.unwrap();
		let city_data = &mut gs.cities[city];
		city_data.id = id;
		city_data.owner = rng.below(NP) as u8;
		// Each on a tile of its own.
		let mut at = rng.below(tiles);
		while gs.tiles[gs.scenario.map.tile(gs, at)].city_index != -1 {
			at = (at + 1) % tiles;
		}
		let y = at / (MW / 2);
		let city_data = &mut gs.cities[city];
		city_data.y = y as i16;
		city_data.x = ((y & 1) + 2 * (at % (MW / 2))) as i16;
		let t = gs.scenario.map.tile(gs, at);
		gs.tiles[t].city_index = id as i16;
		let city_data = &mut gs.cities[city];
		city_data.population.size = 1 + rng.below(20);
		city_data.culture_level = rng.below(6);
		city_data.status = rng.next() & 3;
		city_data.resources = rng.next();
		for amount in &mut city_data.yields {
			*amount = rng.below(20);
		}
		city_data.upkeep = rng.below(10);
		city_data.order.r#type = 1 + rng.below(2);
		city_data.order.id = if city_data.order.r#type == 1 {
			rng.below(B)
		} else {
			rng.below(U)
		};
		city_data.queue_count = rng.below(4);
		for k in 0..city_data.queue_count as usize {
			city_data.queue[k].r#type = 1 + rng.below(2);
			city_data.queue[k].id = rng.below(B);
		}
		city_data.shields = rng.below(200);
		for culture in &mut city_data.culture {
			*culture = rng.below(5000);
		}
		for b in 0..B {
			if rng.below(3) == 0 {
				city_data.improvements.set(b, true);
			}
		}
		let citizens = city_data.population.size.min(5);
		let (cid, race) = (city_data.id, i32::from(city_data.owner) % C);
		for _ in 0..citizens {
			let (z, zid) = gs.cities[city].citizens.add(&mut gs.citizens);
			Citizen::init(gs, z, zid, cid, race);
			gs.citizens[z].mood = rng.below(4);
		}
		text(&mut gs.cities[city].name, &format!("City{n}"));
	}
	for _ in 0..NU {
		let mut id = -1;
		let gs = &mut *cx.gs;
		let units = &mut gs.units;
		let es = &mut *cx.es;
		let u = gs
			.unit_list
			.insert(&mut gs.deferred_deletions, &mut id, || {
				let unit = units.insert(Unit::default());
				units[unit] = Unit::new(es, unit);
				Some(unit)
			})
			.unwrap();
		let unit = &mut gs.units[u];
		unit.id = id;
		unit.owner = rng.below(NP);
		unit.race = if rng.below(4) == 0 {
			rng.below(C)
		} else {
			unit.owner % C
		};
		unit.r#type = rng.below(U);
		let y = rng.below(MH);
		unit.y = y;
		unit.x = (y & 1) + 2 * rng.below(MW / 2);
		unit.orders = rng.below(20);
		unit.status = rng.next() & 0x1ff;
		unit.damage = rng.below(3);
	}
	let gs = &mut *cx.gs;
	for i in 0..NP {
		let mut cities = 0;
		let mut units = 0;
		for c in 0..=gs.city_list.last {
			if let Some(city) = find_city(gs, c)
				&& i32::from(gs.cities[city].owner) == i
			{
				cities += 1;
			}
		}
		for c in 0..=gs.unit_list.last {
			if let Some(unit_ref) = find_unit(gs, c)
				&& gs.units[unit_ref].owner == i
			{
				units += 1;
			}
		}
		gs.players[i as usize].city_count = cities;
		gs.players[i as usize].unit_count = units;
	}
}

fn queries(gs: &mut GameState) -> String {
	let mut out = String::new();
	for player in 0..NP {
		for t in -1..=T {
			writeln!(
				out,
				"has_tech player={player} tech={t} known={}",
				Leader::has_tech(gs, player, t)
			)
			.unwrap();
		}
		for f in [0, 1, 0x20000, 0x40_0000, 0x2001] {
			writeln!(
				out,
				"has_tech_flag player={player} flags=0x{f:x} known={}",
				Leader::has_tech_flag(gs, player, f)
			)
			.unwrap();
		}
		for f in [1, 2, 8, 0x10, 0x100, 0x2000] {
			let own = find_city(gs, player);
			writeln!(
				out,
				"wonder_count player={player} flags=0x{f:x} wonder_flag_count={} small_wonder_flag_count={} only_city={player} wonder_flag_count_in_only_city={} small_wonder_flag_count_in_only_city={}",
				Leader::count_wonders_with_flag(gs, player, f, None),
				Leader::count_wonders_with_small_flag(gs, player, f, None),
				Leader::count_wonders_with_flag(gs, player, f, own),
				Leader::count_wonders_with_small_flag(gs, player, f, own)
			)
			.unwrap();
		}
		for b in -1..B {
			let doubles = Leader::has_wonder_doubling_happiness_of(gs, player, b);
			if b >= 0 {
				writeln!(
					out,
					"wonder player={player} building={b} doubles_happiness={doubles} present={}",
					Leader::has_wonder(gs, player, b)
				)
				.unwrap();
			} else {
				writeln!(
					out,
					"wonder player={player} building={b} doubles_happiness={doubles}"
				)
				.unwrap();
			}
		}
		for i in 0..MW / 2 * MH {
			let (x, y) = ((i % (MW / 2)) * 2 + ((i / (MW / 2)) & 1), i / (MW / 2));
			writeln!(
				out,
				"tile_visibility player={player} x={x} y={y} visible={}",
				Leader::sees_tile(gs, player, x, y)
			)
			.unwrap();
		}
		writeln!(
			out,
			"happiness player={player} value={}",
			Leader::happiness(gs, player)
		)
		.unwrap();
		for st in (0..20).step_by(3) {
			for i in 0..6 {
				writeln!(
					out,
					"units_at player={player} state={st} x={} y={i} count={}",
					i * 2,
					Leader::ai_num_units_with_orders_at(gs, player, st, i * 2, i)
				)
				.unwrap();
			}
			for l in -1..=L {
				writeln!(
					out,
					"units_on_landmass player={player} state={st} landmass={l} count={}",
					Leader::ai_num_units_with_orders_on_continent(gs, player, st, l)
				)
				.unwrap();
			}
		}
		writeln!(
			out,
			"capital_landmass player={player} landmass={}",
			Leader::capital_landmass(gs, player)
		)
		.unwrap();
		for l in 0..L {
			writeln!(
				out,
				"landmass_occupancy player={player} landmass={l} rivals={} foreign_cities={}",
				Leader::rivals_on_landmass(gs, player, l),
				Leader::foreign_cities_on(gs, player, l)
			)
			.unwrap();
		}
		for i in 0..=gs.unit_list.last {
			if let Some(unit) = find_unit(gs, i) {
				writeln!(
					out,
					"hostile_unit player={player} unit={i} hostile={}",
					Leader::at_war_or_surprise_attack_unit(gs, player, unit)
				)
				.unwrap();
			}
		}
		for t in -1..=T {
			writeln!(
				out,
				"viewer_has_tech viewer={} tech={t} known={}",
				player - 1,
				viewer_has_tech(gs, player - 1, t)
			)
			.unwrap();
		}
	}
	for player in 0..NP {
		for o in 0..NP {
			Leader::count_aggression(gs, player, o, 1 + player);
		}
	}
	for player in 0..NP {
		Leader::unit_type_lost(gs, player, player % U, 3);
		for (o, relation) in gs.players[player as usize].relations[..NP as usize]
			.iter()
			.enumerate()
		{
			writeln!(
				out,
				"relations_after_aggression player={player} other={o} aggression={} aggression_now={}",
				relation[13], relation[14]
			)
			.unwrap();
		}
		for (k, count) in gs.players[player as usize]
			.units_by_strategy
			.iter()
			.enumerate()
		{
			writeln!(
				out,
				"strategy_after_unit_loss player={player} unit_type={} strategy={k} count={}",
				player % U,
				count
			)
			.unwrap();
		}
	}
	out
}

fn builds(gs: &mut GameState) -> String {
	let mut out = String::new();
	for player in 0..NP {
		for full in [false, true] {
			writeln!(
				out,
				"food_cost_factor player={player} full={full} factor={}",
				Leader::food_cost_factor(gs, player, full)
			)
			.unwrap();
		}
		for b in 0..B {
			writeln!(
				out,
				"improvement_build player={player} building={b} can_add_shields={} cost={} full_cost={} can_build={} can_build_full={}",
				Leader::can_add_shields(gs, b),
				Leader::improvement_cost(gs, player, b, false),
				Leader::improvement_cost(gs, player, b, true),
				Leader::can_build_improvement(gs, player, b, false),
				Leader::can_build_improvement(gs, player, b, true)
			)
			.unwrap();
		}
		for t in 0..U {
			let full = player & 1 != 0;
			writeln!(
				out,
				"unit_build player={player} unit_type={t} full={full} cost={} may_build={} can_build={} can_build_full={}",
				Leader::unit_cost(gs, player, t, full),
				Leader::may_build_unit_type(gs, player, t),
				Leader::can_build_unit(gs, player, t, false),
				Leader::can_build_unit(gs, player, t, true)
			)
			.unwrap();
		}
	}
	out
}

fn economy(gs: &mut GameState) -> String {
	let mut out = String::new();
	for player in 0..NP {
		writeln!(
			out,
			"economy player={player} cities_gold={} corruption={} gold_paid={} computed_income={} gnp={} total_income={} expenses={} maintenance_free_units={}",
			Leader::gold_from_tax_collectors(gs, player),
			Leader::total_corruption(gs, player),
			Leader::payment_to_other_civs(gs, player),
			Leader::net_gold_per_turn(gs, player),
			Leader::total_map_commerce(gs, player),
			Leader::total_income_per_turn(gs, player),
			Leader::treasury_expenses_per_turn(gs, player),
			Leader::maintenance_free_units(gs, player)
		)
		.unwrap();
		for g in 0..G {
			let support = unit_support(gs, player, g);
			writeln!(
				out,
				"government_support player={player} government={g} free_units={} spare_support={} units_maintenance={} improvements_maintenance={} support_cost={} support_free={}",
				Leader::units_supported_for_free(gs, player, g),
				Leader::extra_free_units(gs, player, g),
				Leader::unit_support_cost(gs, player, g),
				Leader::city_maintenance_cost(gs, player, g),
				support.cost,
				support.free
			)
			.unwrap();
		}
		Leader::recompute_all_maintenance(gs, player);
		for c in 0..=gs.city_list.last {
			if let Some(city) = find_city(gs, c) {
				writeln!(
					out,
					"recomputed_maintenance player={player} city={c} upkeep={}",
					gs.cities[city].upkeep
				)
				.unwrap();
			}
		}
	}
	out
}

fn research(gs: &mut GameState) -> String {
	let mut out = String::new();
	for player in 0..NP {
		writeln!(
			out,
			"research_income player={player} cities_science={} in_science_age={} research_income={}",
			Leader::total_money_for_science(gs, player),
			Leader::is_age_of_science_active(gs, player),
			Leader::total_science(gs, player)
		)
		.unwrap();
		for t in -1..=T {
			write!(out, "research player={player} tech={t}").unwrap();
			if t >= 0 {
				write!(
					out,
					" tech_cost={} full_tech_cost={}",
					Leader::tech_cost(gs, player, t, false),
					Leader::tech_cost(gs, player, t, true)
				)
				.unwrap();
			}
			write!(
				out,
				" research_cost={} turns_left={} turns_total={}",
				Leader::adjusted_tech_cost(gs, player, t, false),
				Leader::tech_turns_left(gs, player, t, true),
				Leader::tech_turns_left(gs, player, t, false)
			)
			.unwrap();
			if t < T {
				write!(
					out,
					" can_research={}",
					Leader::tech_available(gs, player, t)
				)
				.unwrap();
			}
			if (0..T).contains(&t) {
				write!(out, " reachable={}", Leader::can_get_tech(gs, player, t)).unwrap();
			}
			writeln!(out).unwrap();
		}
	}
	out
}

fn choices(gs: &mut GameState) -> String {
	let mut out = String::new();
	for player in 0..NP {
		writeln!(
			out,
			"best_unit player={player} unit_type={}",
			Leader::ai_best_military_land_unit(gs, player)
		)
		.unwrap();
		for st in (0..20).step_by(4) {
			for l in -1..=L {
				writeln!(
					out,
					"strategy_units player={player} state={st} landmass={l} count={}",
					Leader::ai_num_units_with_plan_on_continent(gs, player, st, l)
				)
				.unwrap();
			}
		}
		for o in 0..NP {
			write!(
				out,
				"espionage_target player={player} other={o} sabotage_city={}",
				Leader::ai_pick_city_to_sabotage_production(gs, o)
			)
			.unwrap();
			if o != player {
				write!(
					out,
					" propaganda_city={}",
					Leader::ai_pick_city_to_initiate_propaganda(gs, player, o)
				)
				.unwrap();
			}
			writeln!(out).unwrap();
		}
		for l in -1..L {
			match Leader::city_for_message(gs, player, l) {
				Some((city, tribe)) => writeln!(
					out,
					"city_for_message player={player} landmass={l} city={} tribe={tribe}",
					gs.cities[city].id
				)
				.unwrap(),
				None => writeln!(
					out,
					"city_for_message player={player} landmass={l} city=none tribe=none"
				)
				.unwrap(),
			}
		}
		for i in 0..=gs.unit_list.last {
			if let Some(unit) = find_unit(gs, i) {
				writeln!(
					out,
					"unit_choice player={player} unit={i} enemy={} military={}",
					Leader::at_war_with_unit(gs, player, unit),
					Unit::has_military_ability(gs, unit)
				)
				.unwrap();
			}
		}
		let war_weariness = Leader::average_at_war_counter(gs, player);
		let leader_gender = Leader::leader_gender(gs, player);
		let civ = &gs.scenario.civilizations.as_ref().unwrap()[player as usize];
		let (civ_player, civ_in_play) = (civ.player(gs), civ.is_active_race(gs));
		let adjective = Leader::civ_adjective(gs, player);
		writeln!(
			out,
			"civilization player={player} war_weariness={war_weariness} leader_gender={leader_gender} civilization_player={civ_player} in_play={civ_in_play} adjective={:?}",
			std::str::from_utf8(&adjective).unwrap()
		)
		.unwrap();
		let (score, parts) = compute_score(gs, player);
		writeln!(
			out,
			"turn_score player={player} score={score} happy_citizens={} content_citizens={} territory={} future_techs={}",
			parts[0], parts[1], parts[2], parts[3]
		)
		.unwrap();
		let requested = player * 3 - 1;
		let result = gs.players[player as usize].set_researching(requested);
		writeln!(
			out,
			"set_research player={player} requested={requested} result={result} selected={}",
			gs.players[player as usize].research
		)
		.unwrap();
	}
	gs.game.random.state = 0x2468_ace0;
	for player in 0..NP {
		let anarchy = anarchy_length(gs, player);
		let other_era = Leader::pick_random_tech(gs, player, false);
		let this_era = Leader::pick_random_tech(gs, player, true);
		writeln!(
			out,
			"government_and_free_tech player={player} anarchy_length={anarchy} other_era_free_tech={other_era} this_era_free_tech={this_era}"
		)
		.unwrap();
	}
	writeln!(
		out,
		"random_after_free_techs state=0x{:08x}",
		gs.game.random.state
	)
	.unwrap();
	writeln!(
		out,
		"culture_to_win value={}",
		Game::civ_culture_limit_for_map(gs)
	)
	.unwrap();
	Histograph::update_cities(gs);
	for (rank, city) in gs.history.top_cities.into_iter().enumerate() {
		writeln!(out, "city_rank rank={rank} city={city}").unwrap();
	}
	let count = (gs.game.active_players & !1).count_ones() as i32;
	let turn = HistographItem::new_turn(gs, 3, 1940, count);
	writeln!(
		out,
		"history_turn turn=3 year=1940 requested_players={count} recorded_players={}",
		turn.count
	)
	.unwrap();
	for k in 0..turn.count as usize {
		write!(
			out,
			"history_entry index={k} player={} power={} score={} culture={}",
			turn.players.as_ref().unwrap()[k],
			turn.power.as_ref().unwrap()[k],
			turn.scores.as_ref().unwrap()[k],
			turn.cultures.as_ref().unwrap()[k]
		)
		.unwrap();
		if let Some(points) = &turn.victory_points {
			write!(out, " victory_points={}", points[k]).unwrap();
		} else {
			write!(out, " victory_points=none").unwrap();
		}
		writeln!(out).unwrap();
	}
	Game::compute_scores(gs);
	for player in 0..NP as usize {
		let pl = &gs.players[player];
		writeln!(
			out,
			"average_score player={player} value={} bits=0x{:08x}",
			pl.score.get(),
			pl.score.stored()
		)
		.unwrap();
		for (part, value) in pl.score_parts.into_iter().enumerate() {
			let name = [
				"happy_citizens",
				"content_citizens",
				"territory",
				"future_techs",
			][part];
			writeln!(
				out,
				"average_score_part player={player} part={name} value={} bits=0x{:08x}",
				value.get(),
				value.stored()
			)
			.unwrap();
		}
	}
	out
}

fn tables_and_texts(cx: &mut Cx<'_>) -> String {
	let mut out = String::new();
	for player in 0..NP {
		Leader::update_free_buildings(cx.gs, player);
		let ph = &cx.gs.players[player as usize].hash;
		writeln!(
			out,
			"auto_improvements player={player} entries={} bucket_count={} mask=0x{:x}",
			ph.count, ph.bucket_count, ph.mask
		)
		.unwrap();
		if let Some(buckets) = &ph.buckets {
			for (i, bucket) in buckets[..ph.bucket_count as usize].iter().enumerate() {
				writeln!(
					out,
					"auto_improvement_bucket player={player} bucket={i} key={} value={}",
					bucket.key, bucket.value
				)
				.unwrap();
			}
		}
	}
	// Only insertion grows a table, so exercise explicit growth and shrinking
	// on a table that already has buckets.
	let mut grown = 0;
	while grown < NP && cx.gs.players[grown as usize].hash.buckets.is_none() {
		grown += 1;
	}
	if grown < NP {
		writeln!(out, "hash_resize player={grown}").unwrap();
		let ph = &mut cx.gs.players[grown as usize].hash;
		for step in 1..=3 {
			ph.grow_buckets();
			writeln!(
				out,
				"hash_grow player={grown} step={step} bucket_count={}",
				ph.bucket_count
			)
			.unwrap();
		}
		for step in 1..=4 {
			ph.shrink();
			writeln!(
				out,
				"hash_shrink player={grown} step={step} bucket_count={}",
				ph.bucket_count
			)
			.unwrap();
		}
		if let Some(buckets) = &ph.buckets {
			for (i, bucket) in buckets[..ph.bucket_count as usize].iter().enumerate() {
				writeln!(
					out,
					"resized_hash_bucket player={grown} bucket={i} key={} value={}",
					bucket.key, bucket.value
				)
				.unwrap();
			}
		}
	} else {
		writeln!(out, "hash_resize player=none").unwrap();
	}
	for (k, pal) in cx.gs.palaces[..8].iter_mut().enumerate() {
		pal.reset();
		let mut bit = 1u32;
		while bit != 0 {
			pal.earn_upgrade(bit);
			writeln!(
				out,
				"palace_earn_upgrade palace={k} bit=0x{bit:08x} stage={}",
				pal.stage()
			)
			.unwrap();
			if bit & 0x111 != 0 {
				pal.built |= bit.wrapping_mul(3);
			}
			bit <<= 1;
		}
		pal.upgrade();
		writeln!(
			out,
			"palace_upgrade palace={k} levels_offered={} levels_to_build={} achievements=0x{:08x}",
			pal.levels_offered, pal.levels_to_build, pal.achievements
		)
		.unwrap();
	}
	let texts = [
		"Short",
		"A leader of a name of more than thirty-two bytes",
		"Ttl",
		"A title that runs on for well past its field's bytes and more and more",
		"Formal",
		"Nn",
		"A noun of the people of forty or more characters, which runs on",
		"Adjective",
	];
	let fields = [
		CustomText::LeaderName,
		CustomText::LeaderName,
		CustomText::LeaderTitle,
		CustomText::LeaderTitle,
		CustomText::FormalName,
		CustomText::Noun,
		CustomText::Noun,
		CustomText::Adjective,
	];
	for k in 0..8 {
		cx.gs.players[3].copy_custom_text(fields[k], texts[k].as_bytes());
		let [adjective, noun, formal_name, leader_name, leader_title] = [
			Leader::civ_adjective(cx.gs, 3),
			Leader::civ_noun(cx, 3),
			Leader::civ_formal_name(cx, 3),
			Leader::leader_name_text(cx, 3),
			Leader::leader_title_text(cx, 3),
		];
		let leader = &cx.gs.players[3];
		writeln!(
			out,
			"custom_text step={k} field={:?} input={:?} adjective={:?} noun={:?} formal_name={:?} leader_name={:?} leader_title={:?} custom_gender={} custom_leader_marker={} arrays_allocated={} destroyed_by={} victory_points={:?}",
			fields[k],
			texts[k],
			std::str::from_utf8(&adjective).unwrap(),
			std::str::from_utf8(&noun).unwrap(),
			std::str::from_utf8(&formal_name).unwrap(),
			std::str::from_utf8(&leader_name).unwrap(),
			std::str::from_utf8(&leader_title).unwrap(),
			leader.custom_gender,
			leader.custom_leader_marker,
			leader.arrays_allocated,
			leader.destroyed_by,
			leader.victory_points
		)
		.unwrap();
	}
	let nouns = [
		"Ab",
		"A noun of thirty-three characters",
		"Twelve chars",
		"A noun of thirty-nine characters, sir",
	];
	for (k, noun) in nouns.iter().enumerate() {
		let leader = &mut cx.gs.players[3];
		leader.copy_tech_source(k & 1 != 0, noun.as_bytes());
		writeln!(
			out,
			"tech_source step={k} second={} input={noun:?} first={:?} second_text={:?} acquired_tech={} era={}",
			k & 1 != 0,
			std::str::from_utf8(leader.tech_acquired_first_source.view()).unwrap(),
			std::str::from_utf8(leader.tech_acquired_second_source.view()).unwrap(),
			leader.acquired_tech,
			leader.era
		)
		.unwrap();
	}
	out
}

/// A turn's money: the income collected, and the rates under the caps of
/// players without cities, whose recomputes reach none.
fn turn(gs: &mut GameState) -> String {
	let mut out = String::new();
	for player in 0..NP {
		Leader::city_gold_and_science(gs, player);
		writeln!(
			out,
			"collect_income player={player} research_bulbs={} treasury={}",
			gs.players[player as usize].research_bulbs,
			gs.players[player as usize].treasury()
		)
		.unwrap();
		for c in 0..=gs.city_list.last {
			if let Some(city) = find_city(gs, c) {
				writeln!(
					out,
					"income_city_status collector={player} city={c} status={}",
					gs.cities[city].status
				)
				.unwrap();
			}
		}
	}
	for p in 8..24 {
		let pl = &mut gs.players[p as usize];
		pl.government = (p * 7) % G;
		pl.luxury_rate = (p * 5) % 11;
		pl.science_rate = (p * 3) % 9;
		pl.tax_rate = p % 7;
		let before = (pl.luxury_rate, pl.science_rate, pl.tax_rate);
		Leader::rate_upkeep(gs, p);
		let pl = &gs.players[p as usize];
		writeln!(
			out,
			"limit_rates player={p} government={} before_luxury={} before_science={} before_tax={} luxury={} science={} tax={}",
			pl.government,
			before.0,
			before.1,
			before.2,
			pl.luxury_rate,
			pl.science_rate,
			pl.tax_rate
		)
		.unwrap();
	}
	for player in 0..NP {
		let pal = &mut gs.palaces[player as usize];
		pal.reset();
		pal.levels_built = player;
		Palace::check_for_upgrades(gs, player, player);
		let pal = &gs.palaces[player as usize];
		writeln!(
			out,
			"palace_add_levels palace={player} levels_built={player} player={player} achievements=0x{:08x} levels_to_build={}",
			pal.achievements, pal.levels_to_build
		)
		.unwrap();
	}
	out
}

fn world() -> (Box<EngineState>, Box<GameState>, Headless) {
	let mut es = Box::new(EngineState::new());
	let mut gs = GameState::new(&mut es);
	let mut ui = Headless::default();
	let cx = &mut Cx {
		gs: &mut gs,
		es: &mut es,
		ui: &mut ui,
	};
	let mut r = Lcg::new(0x5eed_1234);
	build(cx, &mut r);
	assert_eq!(r.draws, 10605, "player scenario draws");
	(es, gs, ui)
}

#[derive(Clone, Copy, PartialEq, Eq)]
enum RuleGroup {
	Queries,
	Builds,
	Economy,
	Research,
	Choices,
	TablesAndTexts,
	Turn,
}

/// Later groups exercise state left by earlier ones. Replay those groups from
/// a fresh world so each test is independent without losing those transitions.
fn rule_output(selected: RuleGroup) -> String {
	let (mut es, mut gs, mut ui) = world();
	let cx = &mut Cx {
		gs: &mut gs,
		es: &mut es,
		ui: &mut ui,
	};
	for group in [
		RuleGroup::Queries,
		RuleGroup::Builds,
		RuleGroup::Economy,
		RuleGroup::Research,
		RuleGroup::Choices,
		RuleGroup::TablesAndTexts,
		RuleGroup::Turn,
	] {
		let output = match group {
			RuleGroup::Queries => queries(cx.gs),
			RuleGroup::Builds => builds(cx.gs),
			RuleGroup::Economy => economy(cx.gs),
			RuleGroup::Research => research(cx.gs),
			RuleGroup::Choices => choices(cx.gs),
			RuleGroup::TablesAndTexts => tables_and_texts(cx),
			RuleGroup::Turn => turn(cx.gs),
		};
		if group == selected {
			return output;
		}
	}
	unreachable!()
}

#[test]
fn player_queries_match_expected() {
	assert_expected(
		"queries.txt",
		&rule_output(RuleGroup::Queries),
		include_str!("tests/queries.txt"),
	);
}

#[test]
fn player_build_rules_match_expected() {
	assert_expected(
		"builds.txt",
		&rule_output(RuleGroup::Builds),
		include_str!("tests/builds.txt"),
	);
}

#[test]
fn player_economy_matches_expected() {
	assert_expected(
		"economy.txt",
		&rule_output(RuleGroup::Economy),
		include_str!("tests/economy.txt"),
	);
}

#[test]
fn player_research_matches_expected() {
	assert_expected(
		"research.txt",
		&rule_output(RuleGroup::Research),
		include_str!("tests/research.txt"),
	);
}

#[test]
fn player_choices_and_scores_match_expected() {
	assert_expected(
		"choices.txt",
		&rule_output(RuleGroup::Choices),
		include_str!("tests/choices.txt"),
	);
}

#[test]
fn player_tables_palaces_and_text_match_expected() {
	assert_expected(
		"tables_and_texts.txt",
		&rule_output(RuleGroup::TablesAndTexts),
		include_str!("tests/tables_and_texts.txt"),
	);
}

#[test]
fn player_turn_updates_match_expected() {
	assert_expected(
		"turn.txt",
		&rule_output(RuleGroup::Turn),
		include_str!("tests/turn.txt"),
	);
}

/// A tech past the game's masks is known by no one, and a player's arrays
/// absent read as none.
#[test]
fn a_tech_and_arrays_past_their_records_are_none() {
	let mut es = Box::new(EngineState::new());
	let mut gs = GameState::new(&mut es);
	gs.scenario.resize_techs(4);
	gs.game.players_with_tech = Some(vec![-1; 4]);
	assert!(Leader::has_tech(&gs, 1, 3));
	assert!(!Leader::has_tech(&gs, 1, 4));
	assert!(!Leader::has_tech(&gs, 1, 9));
	assert!(!Leader::has_tech(&gs, 1, -7));
	for i in 0..3 {
		gs.players[i].id = i as i32;
	}
	gs.game.active_players = 0b111;
	gs.players[1].free_landmass_arrays();
	assert_eq!(Leader::rivals_on_landmass(&gs, 2, 1), 0);
}

/// A ruler's title is read among the eight as the original reads it, and
/// past them is none.
#[test]
fn a_ruler_title_past_the_four_pairs_is_none() {
	let mut es = Box::new(EngineState::new());
	let mut gs = GameState::new(&mut es);
	let mut ui = Headless::default();
	gs.scenario.resize_governments(1);
	let g = &mut gs.scenario.governments.as_mut().unwrap()[0];
	g.ruler_title_pairs = 1;
	g.ruler_titles[0][0].assign(b"King");
	g.ruler_titles[0][1].assign(b"Queen");
	g.ruler_titles[1][0].assign(b"Prince");
	let cx = &mut Cx {
		gs: &mut gs,
		es: &mut es,
		ui: &mut ui,
	};
	assert_eq!(
		crate::player::player_names::leader_title(cx, 0, 1),
		b"Queen"
	);
	// A gender of 2 reaches the next pair's first title, as the original's.
	assert_eq!(
		crate::player::player_names::leader_title(cx, 0, 2),
		b"Prince"
	);
	// One past the eight titles is none, and so is its fall-back.
	cx.gs.scenario.governments.as_mut().unwrap()[0].ruler_title_pairs = 9;
	cx.es.rand.srand(0);
	let mut seen_none = false;
	for _ in 0..64 {
		if crate::player::player_names::leader_title(cx, 0, 0).is_empty() {
			seen_none = true;
		}
	}
	assert!(seen_none);
}
