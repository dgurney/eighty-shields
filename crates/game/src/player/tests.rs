//! Digest tests (FNV-1a of each result's four bytes) for headless player rules
//! on a deterministic pseudo-random world of records, players, map, cities,
//! citizens, and units: queries, builds and costs, economy, research, choices,
//! governments, names, score, improvement tables, palace and text helpers, and
//! turn income with palace levels. Static players, palaces, and map wrapping
//! are initialized to match normal game start-up.

use civ3_base::FixedString;
use civ3_engine::state::EngineState;

use crate::city::{Citizen, City};
use crate::game::Game;
use crate::map::{Map, Tile};
use crate::palace::Palace;
use crate::player::player_economy::unit_support;
use crate::player::player_government::anarchy_length;
use crate::player::player_queries::viewer_has_tech;
use crate::player::score::turn_score;
use crate::player::{CustomText, Player};
use crate::score::{History, HistoryTurn};
use crate::state::{Cx, GameState, find_city, find_unit};
use crate::testing::Headless;
use crate::unit::Unit;

const queries_digest: u64 = 0x7700_ed94_28c3_8b89;
const builds_digest: u64 = 0xaef1_9a6a_5453_c9e6;
const economy_digest: u64 = 0x14bd_ac5a_ce98_83a9;
const research_digest: u64 = 0xd099_51a8_f984_b8ce;
const choices_digest: u64 = 0x8a0a_7ef6_a55f_c7d7;
const texts_digest: u64 = 0x442c_cb8f_23e0_4538;
const turn_digest: u64 = 0x2867_7e96_6f09_03a0;
const lcg_end: u32 = 0x9ad1_de31;

const basis: u64 = 0xcbf2_9ce4_8422_2325;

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

/// Deterministic LCG for generating test fields.
struct Lcg(u32);

impl Lcg {
	fn next(&mut self) -> u32 {
		self.0 = self.0.wrapping_mul(1_103_515_245).wrapping_add(12345);
		self.0 >> 8
	}
	fn below(&mut self, n: i32) -> i32 {
		(self.next() % n as u32) as i32
	}
}

fn mix(h: u64, v: i32) -> u64 {
	let mut h = h;
	for b in (v as u32).to_le_bytes() {
		h ^= u64::from(b);
		h = h.wrapping_mul(0x0000_0100_0000_01b3);
	}
	h
}

/// Mixes bytes as signed 8-bit `char` values into the digest.
fn mix_text(h: u64, text: &[u8]) -> u64 {
	text.iter().fold(h, |h, &c| mix(h, i32::from(c as i8)))
}

fn text<const N: usize>(field: &mut FixedString<N>, s: &str) {
	field.assign(s.as_bytes());
}

fn build(cx: &mut Cx<'_>, r: &mut Lcg) {
	// Initialize static players and palaces as at game start-up.
	crate::game_statics::players_initialize(cx.gs);
	crate::game_statics::palaces_initialize(cx.gs);
	let s = &mut cx.gs.scenario;
	s.resize_techs(T);
	for t in 0..T {
		let x = &mut s.techs.as_mut().unwrap()[t as usize];
		x.era = r.below(5) - 1;
		x.cost = 10 + r.below(90);
		x.flags = r.next() & 0x62_7fff;
		for k in 0..4 {
			x.prerequisites[k] = if t > 0 && r.below(3) == 0 {
				r.below(t)
			} else {
				-1
			};
		}
		text(&mut x.name, &format!("Tech{t}"));
		text(&mut x.civilopedia, &format!("TECH_{t}"));
	}
	s.resize_governments(G);
	for g in 0..G {
		let x = &mut s.governments.as_mut().unwrap()[g as usize];
		x.free_units = r.below(5) - 1;
		x.unit_cost = r.below(3);
		x.free_units_per_town = r.below(3);
		x.free_units_per_city = r.below(3);
		x.free_units_per_metropolis = r.below(3);
		x.requires_maintenance = r.below(2);
		x.rate_cap = 4 + r.below(7);
		x.war_weariness = r.below(3);
		x.required_tech = r.below(T + 1) - 1;
		x.corruption = r.below(5);
		x.ruler_title_pairs = r.below(5);
		for a in 0..4 {
			for b in 0..2 {
				if r.below(3) != 0 {
					text(&mut x.ruler_titles[a][b], &format!("Ruler{g}{a}{b}"));
				}
			}
		}
	}
	s.resize_buildings(B);
	for b in 0..B {
		let x = &mut s.buildings.as_mut().unwrap()[b as usize];
		x.flags = r.next();
		x.characteristics = r.next() & 0xfff;
		x.wonder_flags = r.next() & 0x3fff;
		x.small_wonder_flags = r.next() & 0xfff;
		x.required_tech = r.below(T + 1) - 1;
		x.obsolete_by = if r.below(3) == 0 { r.below(T) } else { -1 };
		x.required_government = if r.below(4) == 0 { r.below(G) } else { -1 };
		x.required_building = if r.below(5) == 0 { r.below(B) } else { -1 };
		x.required_building_count = r.below(4);
		x.spaceship_part = if r.below(5) == 0 { r.below(3) } else { -1 };
		x.cost = 1 + r.below(200);
		x.maintenance = r.below(4);
		x.gain_in_every_city = if r.below(6) == 0 { r.below(B) } else { -1 };
		x.gain_on_continent = if r.below(6) == 0 { r.below(B) } else { -1 };
		x.armies_required = r.below(2);
		x.doubles_happiness_of = if r.below(4) == 0 { r.below(B) } else { -1 };
		text(&mut x.name, &format!("Bldg{b}"));
	}
	s.unit_types_resize(U);
	for t in 0..U {
		let x = &mut s.unit_types.as_mut().unwrap()[t as usize];
		x.unit_class = r.below(3);
		x.attack = r.below(8);
		x.defence = r.below(8);
		x.bombard_strength = r.below(4);
		x.movement = 1 + r.below(3);
		x.shield_cost = 10 + r.below(60);
		x.available_to = r.next();
		x.required_tech = r.below(T + 1) - 1;
		x.abilities = r.next();
		x.more_abilities = 0;
		x.ai_strategies = r.next() & 0x7ffff;
		x.base_type = if r.below(4) == 0 { r.below(U) } else { -1 };
		x.requires_support = r.below(2);
		x.upgrade_to = if r.below(3) == 0 && t + 1 < U {
			t + 1 + r.below(U - t - 1)
		} else {
			-1
		};
		text(&mut x.name, &format!("Unit{t}"));
	}
	s.resize_difficulties(D);
	for d in 0..D {
		let x = &mut s.difficulties.as_mut().unwrap()[d as usize];
		x.cost_factor = 6 + r.below(8);
		x.bonus_per_city = r.below(3);
		x.additional_free_support = r.below(4);
		x.max_government_transition = r.below(4);
		x.optimal_cities_percent = 80 + r.below(40);
	}
	s.resize_world_sizes(W);
	for w in 0..W {
		let x = &mut s.world_sizes.as_mut().unwrap()[w as usize];
		x.optimal_cities = 8 + r.below(10);
		x.tech_rate = 100 + r.below(300);
	}
	s.resize_civilizations(C);
	for c in 0..C {
		let x = &mut s.civilizations.as_mut().unwrap()[c as usize];
		x.id = c;
		x.traits = r.next();
		x.leader_gender = r.below(2);
		x.aggression = r.below(5) - 2;
		for k in 0..4 {
			x.free_techs[k] = if r.below(2) != 0 { r.below(T) } else { -1 };
		}
		text(&mut x.noun, &format!("Noun{c}"));
		text(&mut x.adjective, &format!("Adj{c}"));
	}
	s.resources_resize(R);
	for g in s.resources.as_mut().unwrap() {
		g.r#type = r.below(3);
	}
	let ru = &mut s.rules;
	ru.spaceship_part_count = 3;
	ru.spaceship_parts = Some((0..3).map(|_| 1 + r.below(3)).collect());
	ru.city_level_max_size[0] = 6 + r.below(3);
	ru.city_level_max_size[1] = 12 + r.below(3);
	ru.battle_created_unit = r.below(U);
	ru.cities_per_army = 1 + r.below(4);
	ru.future_tech_cost = 50 + r.below(100);
	ru.max_research_turns = 40 + r.below(20);
	ru.min_research_turns = 4 + r.below(5);
	ru.golden_age_turns = 20;

	let game = &mut cx.gs.game;
	game.per_tech_1 = Some((0..T).map(|_| (r.next() & 0xff) as i32).collect());
	let mut cities = Vec::new();
	let mut built = Vec::new();
	for _ in 0..B {
		cities.push(if r.below(3) == 0 {
			r.below(NC + 2) - 1
		} else {
			-1
		});
		built.push(r.below(2) as u8);
	}
	game.wonder_cities = Some(cities);
	game.wonders_built = Some(built);
	game.player_bits = 0xff & !(1u32 << (2 + r.below(5)));
	game.human_players = 1 << 1;
	game.difficulty = r.below(D);
	game.flags = r.next() & (0x200 | 0x2 | 0x4 | 0x26000 | 0x80 | 0x1800);
	game.turn = 40 + r.below(40);
	game.last_player = NP - 1;
	game.races = r.next();
	for k in 0..11 {
		game.unknown_340[k] = r.below(300000);
	}
	cx.gs.scenario.game_setup.unknown_1a72 = 0;

	// The start-up's: a lookup outside the slots gives no unit.
	cx.gs.tile_units.no_unit = -1;
	let map = &mut cx.gs.scenario.map;
	map.width = MW;
	map.height = MH;
	map.wrap_flags = Map::wraps_x;
	map.world.world_size = r.below(W);
	map.world.barbarian_activity = r.below(3);
	assert_eq!(Map::allocate_tiles(cx, (MW / 2 * MH) as u32), 1);
	for i in 0..i32::from(cx.gs.scenario.map.tile_count) {
		let t = cx.gs.scenario.map.tile(cx.gs, i);
		let t = &mut cx.gs.tiles[t];
		t.landmass = r.below(L) as i16;
		t.territory = r.below(NP + 1) as u8;
		for k in 0..3 {
			t.visible[k] = r.next();
		}
		t.visible_by_recon = r.next();
		t.flags[Tile::terrain] = (r.below(14) as u32) << 12;
		if r.below(5) == 0 {
			t.flags[Tile::overlays] |= Tile::camp;
		}
		t.barbarian_tribe = r.below(10) as i16;
	}

	let turn = cx.gs.game.turn;
	for i in 0..32 {
		let gs = &mut *cx.gs;
		let p = &mut gs.players[i as usize];
		p.id = i;
		if i >= NP {
			continue;
		}
		p.race = i % C;
		p.government = r.below(G);
		p.era = r.below(4);
		for q in 0..32 {
			p.contact[q] = r.next() & 0x7f;
			p.at_war[q] = r.below(2) as u8;
			p.treaties[q] = r.next() & 7;
			p.alliances[q] = u32::from(r.below(4) == 0);
			p.unknown_e30[q] = r.below(5);
			p.unknown_cb0[q] = r.below(100);
			p.relations[q][13] = r.below(6);
			p.relations[q][14] = r.below(5);
		}
		p.gold_key = r.below(500);
		p.gold_rest = r.below(500);
		p.luxury_rate = r.below(4);
		p.science_rate = r.below(6);
		p.tax_rate = r.below(6);
		p.research = r.below(T + 1) - 1;
		p.research_bulbs = r.below(300);
		p.research_turns = r.below(20);
		p.age_flags = r.next() & 1;
		p.science_age_end = turn + r.below(10) - 5;
		p.unknown_24 = r.below(32);
		p.unknown_28 = r.below(100);
		p.mobilized = r.below(2);
		p.difficulty = r.below(D);
		p.flags = r.next();
		p.army_count = r.below(3) as i16;
		for k in 0..32 {
			p.units_by_strategy[k] = r.below(10) as i16;
		}
		p.culture.total = r.below(20000);
		p.tiles_discovered = r.below(60);
		p.score = civ3_base::F32::new(r.below(1000) as f32 / 3.0);
		p.victory_points[0] = r.below(500);
		p.capital = r.below(NC + 1) - 1;
		Player::allocate_arrays(gs, i);
		Player::clear_arrays(gs, i);
		let p = &mut gs.players[i as usize];
		for b in 0..B as usize {
			p.building_counts.as_mut().unwrap()[b] = r.below(3) as i16;
			p.small_wonder_cities.as_mut().unwrap()[b] =
				if r.below(4) == 0 { r.below(NC) } else { -1 };
			p.improvement_weights.as_mut().unwrap()[b] = (r.below(5) - 2) as i16;
		}
		for k in 0..3 {
			p.spaceship_parts.as_mut().unwrap()[k] = r.below(3) as i16;
		}
		for t in 0..U as usize {
			p.unit_type_counts.as_mut().unwrap()[t] = r.below(4) as i16;
			p.unit_weights.as_mut().unwrap()[t] = (r.below(5) - 2) as i16;
		}
		for g in 0..R as usize {
			p.spare_resources.as_mut().unwrap()[g] = r.below(3) as u8;
			for q in 0..32 {
				for k in 0..3 {
					p.unknown_1614.as_mut().unwrap()[(g * 32 + q) * 3 + k] =
						u8::from(r.below(3) == 0);
				}
			}
		}
		p.allocate_landmass_arrays(L);
		for l in 0..L as usize {
			p.cities_on_landmass.as_mut().unwrap()[l] = r.below(3);
		}
	}

	cx.gs.scenario.map.resource_counts = Some((0..R).map(|_| r.below(4)).collect());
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
		let c = &mut gs.cities[city];
		c.id = id;
		c.owner = r.below(NP) as u8;
		// Each on a tile of its own.
		let mut at = r.below(tiles);
		while gs.tiles[gs.scenario.map.tile(gs, at)].city != -1 {
			at = (at + 1) % tiles;
		}
		let y = at / (MW / 2);
		let c = &mut gs.cities[city];
		c.y = y as i16;
		c.x = ((y & 1) + 2 * (at % (MW / 2))) as i16;
		let t = gs.scenario.map.tile(gs, at);
		gs.tiles[t].city = id as i16;
		let c = &mut gs.cities[city];
		c.population.size = 1 + r.below(20);
		c.culture_level = r.below(6);
		c.status = r.next() & 3;
		c.resources = r.next();
		for k in 0..12 {
			c.yields[k] = r.below(20);
		}
		c.upkeep = r.below(10);
		c.order.r#type = 1 + r.below(2);
		c.order.id = if c.order.r#type == 1 {
			r.below(B)
		} else {
			r.below(U)
		};
		c.queue_count = r.below(4);
		for k in 0..c.queue_count as usize {
			c.queue[k].r#type = 1 + r.below(2);
			c.queue[k].id = r.below(B);
		}
		c.shields = r.below(200);
		for k in 0..32 {
			c.culture[k] = r.below(5000);
		}
		for b in 0..B {
			if r.below(3) == 0 {
				c.improvements.set(b, true);
			}
		}
		let citizens = c.population.size.min(5);
		let (cid, race) = (c.id, i32::from(c.owner) % C);
		for _ in 0..citizens {
			let mut zid = -5;
			let z = gs.cities[city]
				.citizens
				.add(&mut gs.citizens, Some(&mut zid))
				.unwrap();
			Citizen::init(gs, z, zid, cid, race);
			gs.citizens[z].mood = r.below(4);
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
		unit.owner = r.below(NP);
		unit.race = if r.below(4) == 0 {
			r.below(C)
		} else {
			unit.owner % C
		};
		unit.r#type = r.below(U);
		let y = r.below(MH);
		unit.y = y;
		unit.x = (y & 1) + 2 * r.below(MW / 2);
		unit.state = r.below(20);
		unit.status = r.next() & 0x1ff;
		unit.damage = r.below(3);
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
			if let Some(u) = find_unit(gs, c)
				&& gs.units[u].owner == i
			{
				units += 1;
			}
		}
		gs.players[i as usize].city_count = cities;
		gs.players[i as usize].unit_count = units;
	}
}

fn queries(gs: &mut GameState) -> u64 {
	let mut h = basis;
	for p in 0..NP {
		for t in -1..=T {
			h = mix(h, i32::from(Player::has_tech(gs, p, t)));
		}
		for f in [0, 1, 0x20000, 0x40_0000, 0x2001] {
			h = mix(h, i32::from(Player::knows_tech_with_flags(gs, p, f)));
		}
		for f in [1, 2, 8, 0x10, 0x100, 0x2000] {
			let own = find_city(gs, p);
			h = mix(h, Player::count_wonders_with_flag(gs, p, f, None));
			h = mix(h, Player::count_wonders_with_small_flag(gs, p, f, None));
			h = mix(h, Player::count_wonders_with_flag(gs, p, f, own));
			h = mix(h, Player::count_wonders_with_small_flag(gs, p, f, own));
		}
		for b in -1..B {
			h = mix(
				h,
				i32::from(Player::has_wonder_doubling_happiness_of(gs, p, b)),
			);
			if b >= 0 {
				h = mix(h, i32::from(Player::has_wonder(gs, p, b)));
			}
		}
		for i in 0..MW / 2 * MH {
			let (x, y) = ((i % (MW / 2)) * 2 + ((i / (MW / 2)) & 1), i / (MW / 2));
			h = mix(h, i32::from(Player::sees_tile(gs, p, x, y)));
		}
		h = mix(h, Player::happiness(gs, p));
		for st in (0..20).step_by(3) {
			for i in 0..6 {
				h = mix(h, Player::units_in_state_at(gs, p, st, i * 2, i));
			}
			for l in -1..=L {
				h = mix(h, Player::units_in_state_on(gs, p, st, l));
			}
		}
		h = mix(h, Player::capital_landmass(gs, p));
		for l in 0..L {
			h = mix(h, Player::rivals_on_landmass(gs, p, l));
			h = mix(h, Player::foreign_cities_on(gs, p, l));
		}
		for i in 0..=gs.unit_list.last {
			if let Some(u) = find_unit(gs, i) {
				h = mix(h, i32::from(Player::is_hostile_unit(gs, p, u)));
			}
		}
		for t in -1..=T {
			h = mix(h, i32::from(viewer_has_tech(gs, p - 1, t)));
		}
	}
	for p in 0..NP {
		for o in 0..NP {
			Player::count_aggression(gs, p, o, 1 + p);
		}
	}
	for p in 0..NP {
		Player::unit_type_lost(gs, p, p % U, 3);
		for o in 0..NP as usize {
			h = mix(h, gs.players[p as usize].relations[o][13]);
			h = mix(h, gs.players[p as usize].relations[o][14]);
		}
		for k in 0..32 {
			h = mix(h, i32::from(gs.players[p as usize].units_by_strategy[k]));
		}
	}
	h
}

fn builds(gs: &mut GameState) -> u64 {
	let mut h = basis;
	for p in 0..NP {
		for full in [false, true] {
			h = mix(h, Player::food_cost_factor(gs, p, full));
		}
		for b in 0..B {
			h = mix(h, i32::from(Player::improvement_is_plain(gs, p, b)));
			h = mix(h, Player::improvement_cost(gs, p, b, false));
			h = mix(h, Player::improvement_cost(gs, p, b, true));
			h = mix(h, i32::from(Player::can_build_improvement(gs, p, b, false)));
			h = mix(h, i32::from(Player::can_build_improvement(gs, p, b, true)));
		}
		for t in 0..U {
			h = mix(h, Player::unit_cost(gs, p, t, p & 1 != 0));
			h = mix(h, Player::may_build_unit_type(gs, p, t, 0));
			h = mix(h, i32::from(Player::can_build_unit(gs, p, t, 0, false)));
			h = mix(h, i32::from(Player::can_build_unit(gs, p, t, 0, true)));
		}
	}
	h
}

fn economy(gs: &mut GameState) -> u64 {
	let mut h = basis;
	for p in 0..NP {
		h = mix(h, Player::cities_gold(gs, p));
		h = mix(h, Player::cities_corruption(gs, p));
		h = mix(h, Player::gold_paid(gs, p));
		h = mix(h, Player::compute_income(gs, p));
		h = mix(h, Player::gnp(gs, p));
		h = mix(h, Player::total_income(gs, p));
		h = mix(h, Player::expenses(gs, p));
		h = mix(h, Player::maintenance_free_units(gs, p));
		for g in 0..G {
			h = mix(h, Player::free_unit_count(gs, p, g));
			h = mix(h, Player::spare_unit_support(gs, p, g));
			h = mix(h, Player::units_maintenance(gs, p, g));
			h = mix(h, Player::improvements_maintenance(gs, p, g));
			let (mut cost, mut free) = (0, 0);
			unit_support(gs, p, g, &mut cost, &mut free);
			h = mix(h, cost);
			h = mix(h, free);
		}
		Player::recompute_maintenance(gs, p);
		for c in 0..=gs.city_list.last {
			if let Some(city) = find_city(gs, c) {
				h = mix(h, gs.cities[city].upkeep);
			}
		}
	}
	h
}

fn research(gs: &mut GameState) -> u64 {
	let mut h = basis;
	for p in 0..NP {
		h = mix(h, Player::cities_science(gs, p));
		h = mix(h, i32::from(Player::in_science_age(gs, p)));
		h = mix(h, Player::research_income(gs, p));
		for t in -1..=T {
			if t >= 0 {
				h = mix(h, Player::tech_cost(gs, p, t, false));
				h = mix(h, Player::tech_cost(gs, p, t, true));
			}
			h = mix(h, Player::research_cost(gs, p, t, false));
			h = mix(h, Player::turns_to_research(gs, p, t, true));
			h = mix(h, Player::turns_to_research(gs, p, t, false));
			if t < T {
				h = mix(h, i32::from(Player::can_research(gs, p, t)));
			}
			if (0..T).contains(&t) {
				h = mix(h, i32::from(Player::tech_reachable(gs, p, t)));
			}
		}
	}
	h
}

fn choices(gs: &mut GameState) -> u64 {
	let mut h = basis;
	for p in 0..NP {
		h = mix(h, Player::best_unit(gs, p));
		for st in (0..20).step_by(4) {
			for l in -1..=L {
				h = mix(h, Player::strategy_units_on(gs, p, st, l));
			}
		}
		for o in 0..NP {
			h = mix(h, Player::ai_sabotage_target(gs, p, o));
			if o != p {
				h = mix(h, Player::ai_propaganda_target(gs, p, o));
			}
		}
		for l in -1..L {
			let mut tribe = 7;
			let city = Player::city_for_message(gs, p, l, &mut tribe);
			h = mix(h, city.map_or(-2, |c| gs.cities[c].id));
			h = mix(h, tribe);
		}
		for i in 0..=gs.unit_list.last {
			if let Some(u) = find_unit(gs, i) {
				h = mix(h, i32::from(Player::is_enemy_unit(gs, p, u)));
				h = mix(h, i32::from(Unit::has_military_ability(gs, u)));
			}
		}
		h = mix(h, Player::war_weariness(gs, p));
		h = mix(h, Player::leader_gender(gs, p));
		let civ = &gs.scenario.civilizations.as_ref().unwrap()[p as usize];
		h = mix(h, civ.player(gs));
		h = mix(h, civ.in_play(gs) as i32);
		let adjective = Player::civ_adjective(gs, p);
		h = mix_text(h, &adjective);
		let mut parts = [0i32; 4];
		let [a, b, c, d] = &mut parts;
		h = mix(h, turn_score(gs, p, a, b, c, d));
		for v in parts {
			h = mix(h, v);
		}
		h = mix(h, gs.players[p as usize].set_research(p * 3 - 1));
		h = mix(h, gs.players[p as usize].research);
	}
	gs.game.random.state = 0x2468_ace0;
	for p in 0..NP {
		h = mix(h, anarchy_length(gs, p));
		h = mix(h, Player::era_free_tech(gs, p, false));
		h = mix(h, Player::era_free_tech(gs, p, true));
	}
	h = mix(h, gs.game.random.state as i32);
	h = mix(h, Game::culture_to_win(gs));
	History::rank_cities(gs);
	for v in gs.history.top_cities {
		h = mix(h, v);
	}
	let count = (gs.game.player_bits & !1).count_ones() as i32;
	let turn = HistoryTurn::new_turn(gs, 3, 1940, count);
	for k in 0..turn.count as usize {
		h = mix(h, turn.players.as_ref().unwrap()[k]);
		h = mix(h, turn.power.as_ref().unwrap()[k]);
		h = mix(h, turn.scores.as_ref().unwrap()[k]);
		h = mix(h, turn.cultures.as_ref().unwrap()[k]);
		if let Some(points) = &turn.victory_points {
			h = mix(h, points[k]);
		}
	}
	Game::update_averages(gs);
	for p in 0..NP as usize {
		let pl = &gs.players[p];
		h = mix(h, pl.score.stored() as i32);
		for v in pl.score_parts {
			h = mix(h, v.stored() as i32);
		}
	}
	h
}

fn texts(cx: &mut Cx<'_>) -> u64 {
	let mut h = basis;
	for p in 0..NP {
		Player::recompute_auto_improvements(cx.gs, p);
		let ph = &cx.gs.players[p as usize].hash;
		h = mix(h, ph.count);
		h = mix(h, ph.bucket_count);
		h = mix(h, ph.mask as i32);
		if let Some(buckets) = &ph.buckets {
			for i in 0..ph.bucket_count as usize {
				h = mix(h, buckets[i].key);
				h = mix(h, buckets[i].value as i32);
			}
		}
	}
	// The growth and shrinking of a table that has buckets, as only an
	// insert's grows one.
	let mut grown = 0;
	while grown < NP && cx.gs.players[grown as usize].hash.buckets.is_none() {
		grown += 1;
	}
	h = mix(h, grown);
	if grown < NP {
		let ph = &mut cx.gs.players[grown as usize].hash;
		for _ in 0..3 {
			ph.grow_buckets();
		}
		h = mix(h, ph.bucket_count);
		for _ in 0..4 {
			ph.shrink();
			h = mix(h, ph.bucket_count);
		}
		if let Some(buckets) = &ph.buckets {
			for i in 0..ph.bucket_count as usize {
				h = mix(h, buckets[i].key);
			}
		}
	}
	for k in 0..8 {
		let pal = &mut cx.gs.palaces[k];
		pal.reset();
		let mut bit = 1u32;
		while bit != 0 {
			pal.earn_upgrade(bit);
			h = mix(h, pal.stage());
			if bit & 0x111 != 0 {
				pal.built |= bit.wrapping_mul(3);
			}
			bit <<= 1;
		}
		pal.upgrade();
		h = mix(h, pal.levels_offered);
		h = mix(h, pal.levels_to_build);
		h = mix(h, pal.achievements as i32);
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
		CustomText::leader_name,
		CustomText::leader_name,
		CustomText::leader_title,
		CustomText::leader_title,
		CustomText::formal_name,
		CustomText::noun,
		CustomText::noun,
		CustomText::adjective,
	];
	for k in 0..8 {
		cx.gs.players[3].copy_custom_text(fields[k], texts[k].as_bytes());
		let got = [
			Player::civ_adjective(cx.gs, 3),
			Player::civ_noun(cx, 3),
			Player::civ_formal_name(cx, 3),
			Player::leader_name_text(cx, 3),
			Player::leader_title_text(cx, 3),
		];
		for t in got {
			h = mix_text(h, &t);
		}
		let p = &cx.gs.players[3];
		h = mix(h, p.custom_gender);
		h = mix(h, p.custom_198);
		h = mix(h, i32::from(p.arrays_allocated));
		h = mix(h, i32::from(p.destroyed_by));
		for v in p.victory_points {
			h = mix(h, v);
		}
	}
	let nouns = [
		"Ab",
		"A noun of thirty-three characters",
		"Twelve chars",
		"A noun of thirty-nine characters, sir",
	];
	for (k, noun) in nouns.iter().enumerate() {
		let p = &mut cx.gs.players[3];
		p.copy_tech_source(k & 1 != 0, noun.as_bytes());
		h = mix_text(h, p.tech_acquired_first_source.view());
		h = mix_text(h, p.tech_acquired_second_source.view());
		h = mix(h, p.acquired_tech);
		h = mix(h, p.era);
	}
	h
}

/// A turn's money: the income collected, and the rates under the caps of
/// players without cities, whose recomputes reach none.
fn turn(gs: &mut GameState) -> u64 {
	let mut h = basis;
	for p in 0..NP {
		Player::collect_income(gs, p);
		h = mix(h, gs.players[p as usize].research_bulbs);
		h = mix(h, gs.players[p as usize].treasury());
		for c in 0..=gs.city_list.last {
			if let Some(city) = find_city(gs, c) {
				h = mix(h, gs.cities[city].status as i32);
			}
		}
	}
	for p in 8..24 {
		let pl = &mut gs.players[p as usize];
		pl.government = (p * 7) % G;
		pl.luxury_rate = (p * 5) % 11;
		pl.science_rate = (p * 3) % 9;
		pl.tax_rate = p % 7;
		Player::limit_rates(gs, p);
		let pl = &gs.players[p as usize];
		h = mix(h, pl.luxury_rate);
		h = mix(h, pl.science_rate);
		h = mix(h, pl.tax_rate);
	}
	for p in 0..NP {
		let pal = &mut gs.palaces[p as usize];
		pal.reset();
		pal.levels_built = p;
		Palace::add_levels(gs, p, p);
		let pal = &gs.palaces[p as usize];
		h = mix(h, pal.achievements as i32);
		h = mix(h, pal.levels_to_build);
	}
	h
}

#[test]
fn the_player_rules_give_the_cpp_ports_results() {
	let mut es = Box::new(EngineState::new());
	let mut gs = GameState::new(&mut es);
	let mut ui = Headless::default();
	let cx = &mut Cx {
		gs: &mut gs,
		es: &mut es,
		ui: &mut ui,
	};
	let r = &mut Lcg(0x5eed_1234);
	build(cx, r);
	assert_eq!(queries(cx.gs), queries_digest, "the queries");
	assert_eq!(builds(cx.gs), builds_digest, "the builds");
	assert_eq!(economy(cx.gs), economy_digest, "the economy");
	assert_eq!(research(cx.gs), research_digest, "the research");
	assert_eq!(choices(cx.gs), choices_digest, "the choices");
	assert_eq!(texts(cx), texts_digest, "the texts");
	assert_eq!(turn(cx.gs), turn_digest, "a turn's money");
	assert_eq!(r.0, lcg_end, "the generator's draws");
}

/// A tech past the game's masks is known by no one, and a player's arrays
/// absent read as none.
#[test]
fn a_tech_and_arrays_past_their_records_are_none() {
	let mut es = Box::new(EngineState::new());
	let mut gs = GameState::new(&mut es);
	gs.scenario.resize_techs(4);
	gs.game.per_tech_1 = Some(vec![-1; 4]);
	assert!(Player::has_tech(&gs, 1, 3));
	assert!(!Player::has_tech(&gs, 1, 4));
	assert!(!Player::has_tech(&gs, 1, 9));
	assert!(!Player::has_tech(&gs, 1, -7));
	for i in 0..3 {
		gs.players[i].id = i as i32;
	}
	gs.game.player_bits = 0b111;
	gs.players[1].free_landmass_arrays();
	assert_eq!(Player::rivals_on_landmass(&mut gs, 2, 1), 0);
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
