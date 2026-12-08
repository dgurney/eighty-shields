//! Digest tests (FNV-1a of each result's four bytes) for diplomacy rules on
//! deterministic pseudo-random state: affinity blending, attitudes, moods, and
//! AI rolls among eight players, treaty and trade queries, deal values, deal
//! list traversal, allowed espionage missions, start-up colours and alliances,
//! and (with cities and units) war targets, values of peace, passage, and
//! alliances, and espionage mission costs.

use civ3_base::F32;
use civ3_engine::state::EngineState;

use crate::biq::flavor::Flavors;
use crate::city::City;
use crate::diplomacy::attitude::by_affinity;
use crate::diplomacy::diplomacy::item_lasts;
use crate::game_start;
use crate::game_statics;
use crate::player::{Espionage, Player};
use crate::state::{Cx, GameState};
use crate::testing::Headless;
use crate::unit::Unit;

const AFFINITY_DIGEST: u64 = 0xfa1e_a4c4_e438_de34;
const PAIRS_DIGEST: u64 = 0x0b8e_4e70_2eac_7ce0;
const PLAYERS_DIGEST: u64 = 0x1e17_e085_6254_cce9;
const EXPORTS_DIGEST: u64 = 0x3fc6_00f5_2652_dce6;
const DEALS_DIGEST: u64 = 0x3adc_de09_ab22_5c1b;
const ESPIONAGE_DIGEST: u64 = 0x784d_7c86_b4ca_35a5;
const START_DIGEST: u64 = 0x2612_5579_3741_2d12;
const CITIES_DIGEST: u64 = 0xaaea_7213_a07f_72fd;
const LCG_END: u32 = 0x26a4_7fc2;

const BASIS: u64 = 0xcbf2_9ce4_8422_2325;

/// Deterministic LCG for generating test fields.
struct Lcg(u32);

impl Lcg {
	fn next(&mut self) -> u32 {
		self.0 = self.0.wrapping_mul(1_103_515_245).wrapping_add(12345);
		self.0 >> 8
	}
	fn below(&mut self, n: u32) -> i32 {
		(self.next() % n) as i32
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

const PLAYERS: i32 = 8;
const CIVS: i32 = 6;
const GOVERNMENTS: i32 = 4;
const TECHS: i32 = 20;
const GOODS: i32 = 6;
const LANDMASSES: i32 = 3;
const FLAVORS: i32 = 7;

/// The scenario's records and the game's fields.
fn records(cx: &mut Cx<'_>, r: &mut Lcg) {
	let s = &mut cx.gs.scenario;
	s.resize_civilizations(CIVS);
	for c in s.civilizations.as_mut().unwrap() {
		c.aggression = r.below(5) - 2;
		c.flavours = r.next() & 0x7f;
		c.culture_group = r.below(5);
		c.shunned_government = r.below(GOVERNMENTS as u32 + 1) - 1;
		c.favourite_government = r.below(GOVERNMENTS as u32 + 1) - 1;
		c.default_colour = r.below(10);
		c.unique_colour = r.below(12);
	}
	s.difficulty_count = 4;
	s.resize_governments(GOVERNMENTS);
	for g in s.governments.as_mut().unwrap() {
		g.war_weariness = r.below(3);
		g.immune_to = r.below(10) - 1;
	}
	s.resize_techs(TECHS);
	for t in s.techs.as_mut().unwrap() {
		t.flags = r.next() & 0x000f_ff00;
		t.flavours = r.next() & 0x7f;
	}
	s.resources_resize(GOODS);
	for g in s.resources.as_mut().unwrap() {
		g.required_tech = r.below(TECHS as u32 + 2) - 1;
		g.r#type = r.below(3);
	}
	s.resize_espionage(9);
	for e in s.espionage.as_mut().unwrap() {
		e.performed_by = r.below(4);
		e.base_cost = r.below(50);
	}
	s.transition_government = r.below(GOVERNMENTS as u32);
	s.map.width = 60;
	s.map.height = 40;
	s.map.stored_continent_count = LANDMASSES as u16;
	let mut f = Flavors::new(cx);
	f.count = FLAVORS;
	for flavor in &mut f.flavors.first[..FLAVORS as usize] {
		let relations = flavor.relations.first.as_mut().unwrap();
		for relation in &mut relations[..FLAVORS as usize] {
			*relation = r.below(121);
		}
	}
	cx.gs.scenario.flavors = Some(f);
	let g = &mut cx.gs.game;
	g.player_bits = 0xbf;
	g.human_players = 0x12;
	g.last_player = PLAYERS - 1;
	g.difficulty = r.below(6);
	g.aggression = r.below(5);
	g.random.state = 0x0123_4567;
	g.turn = 50;
	g.per_tech_1 = Some((0..TECHS).map(|_| (r.next() & 0xff) as i32).collect());
	cx.gs.flavor_relation_type = r.below(5);
	cx.gs.scenario.map.resource_counts = Some((0..GOODS).map(|_| r.below(4)).collect());
	for (k, rank) in cx.gs.game.players_by_rank.iter_mut().enumerate() {
		*rank = k as i32 % PLAYERS;
	}
}

fn player_fields(gs: &mut GameState, r: &mut Lcg) {
	for i in 0..PLAYERS {
		let p = &mut gs.players[i as usize];
		p.id = i;
		p.race = if i == 0 {
			0
		} else {
			1 + r.below(CIVS as u32 - 1)
		};
		p.government = r.below(GOVERNMENTS as u32);
		p.unknown_24 = r.below(32);
		p.unknown_28 = r.below(1000);
		p.city_count = r.below(8);
		p.culture.total = r.below(400);
		p.tech_count = r.below(30);
		p.units_by_strategy[0] = r.below(10) as i16;
		p.units_by_strategy[1] = r.below(10) as i16;
		p.capital = -1;
		p.research = r.below(TECHS as u32);
		for q in 0..PLAYERS as usize {
			for relation in &mut p.relations[q] {
				*relation = r.below(6);
			}
			p.at_war[q] = u8::from(r.below(3) == 0);
			p.embassy[q] = r.below(2) as u8;
			p.spy[q] = u8::from(r.below(4) == 0);
			p.contact[q] = r.next() & 0x7f;
			p.treaties[q] = r.next() & 7;
			p.alliances[q] = if r.below(3) == 0 { r.next() & 0xff } else { 0 };
			p.embargoes[q] = if r.below(3) == 0 { r.next() & 0xff } else { 0 };
			p.unknown_bb0[q] = r.below(7);
			p.unknown_c30[q] = r.below(30) - 5;
			p.unknown_cb0[q] = r.below(100);
		}
		p.unknown_1614 = Some(
			(0..GOODS * 32 * 3)
				.map(|_| u8::from(r.below(3) == 0))
				.collect(),
		);
		p.spare_resources = Some((0..GOODS).map(|_| r.below(3) as u8).collect());
		p.landmass_count = LANDMASSES;
		p.cities_on_landmass = Some((0..LANDMASSES).map(|_| r.below(3)).collect());
		p.unknown_1608 = Some(vec![-1; LANDMASSES as usize]);
	}
}

#[test]
fn the_diplomacy_rules_give_the_cpp_ports_results() {
	let mut es = Box::new(EngineState::new());
	let mut gs = GameState::new(&mut es);
	let mut ui = Headless::default();
	let cx = &mut Cx {
		gs: &mut gs,
		es: &mut es,
		ui: &mut ui,
	};
	// The lists and the dummy tile as the static constructors make them.
	game_statics::city_list_initialize(cx.gs);
	game_statics::unit_list_initialize(cx.gs);
	game_statics::dummy_tile_initialize(cx.gs);
	let r = &mut Lcg(0x1357_9bdf);
	records(cx, r);
	player_fields(cx.gs, r);
	let gs = &mut *cx.gs;

	let mut affinity = BASIS;
	let way = gs.flavor_relation_type;
	for w in 0..5 {
		gs.flavor_relation_type = w;
		for portion in [0x3f66_6666, 0x3f00_0000, 0, 0x3f80_0000] {
			gs.flavor_relation_portion = F32::from_stored(portion);
			for a in [0, 10, 29, 30, 31, 45, 50, 59, 60, 61, 80, 100, 101] {
				for v in [-100, -7, -1, 0, 1, 3, 50, 1000] {
					for toward in [false, true] {
						affinity = mix(affinity, by_affinity(gs, a, v, toward));
					}
				}
			}
		}
	}
	gs.flavor_relation_type = way;
	gs.flavor_relation_portion = F32::from_stored(0x3f66_6666);
	for kind in -1..12 {
		for sub in -1..3 {
			affinity = mix(affinity, i32::from(item_lasts(kind, sub)));
		}
	}
	assert_eq!(affinity, AFFINITY_DIGEST, "the affinity's blend");

	let mut pairs = BASIS;
	for p in 0..PLAYERS {
		for q in 0..PLAYERS {
			if q == p {
				continue;
			}
			let mut add = |v: i32| pairs = mix(pairs, v);
			add(Player::attitude_toward(gs, p, q, false));
			add(Player::attitude_toward(gs, p, q, true));
			add(Player::mood_toward(gs, p, q, false));
			add(Player::compare_races(gs, p, q));
			add(Player::relation_score(gs, p, q));
			add(i32::from(Player::would_meet_with(gs, p, q)));
			add(i32::from(gs.players[p as usize].embassy_or_spy(q)));
			add(i32::from(Player::shares_landmass(gs, p, q)));
			for kinds in [1, 2, 4, 7] {
				add(gs.players[p as usize].has_treaty(q, kinds) as i32);
			}
			add(i32::from(Player::trades_resource_with(gs, p, q)));
			add(i32::from(Player::exchanges_resource_with(gs, p, q)));
			add(Player::alliances_with_count(gs, p, q));
			add(Player::allies_against_count(gs, p, q));
			add(Player::pact_value(gs, p, q));
			add(Player::passage_value(gs, p, q));
			add(Player::communications_value(gs, p, q));
			add(Player::third_of_relation_1(gs, p, q));
			add(Player::third_of_relation_2(gs, p, q));
			add(Player::third_of_relation_3(gs, p, q));
			add(Player::peace_value(gs, p, q));
			add(i32::from(Player::cannot_plot_war_against(gs, p, q)));
			add(i32::from(Player::roll_to_declare_war(gs, p, q)));
			add(Player::war_target_value(gs, p, q));
			add(i32::from(Player::would_yield_to_demand(
				gs,
				p,
				q,
				q * 3 - 7,
			)));
			add(gs.players[p as usize].unknown_c30[q as usize]);
			for e in 1..PLAYERS {
				if e != p && e != q {
					add(Player::alliance_value(gs, p, q, e));
				}
			}
			for t in 0..TECHS {
				add(i32::from(Player::would_trade_tech(gs, p, t, q)));
			}
			add(gs.game.random.state as i32);
		}
	}
	assert_eq!(pairs, PAIRS_DIGEST, "the players' pairs");

	let mut each = BASIS;
	for p in 0..PLAYERS {
		each = mix(each, Player::contact_count(gs, p));
		each = mix(each, Player::war_count(gs, p, false));
		each = mix(each, Player::war_count(gs, p, true));
		each = mix(each, Player::pact_count(gs, p));
		for g in 0..GOODS {
			each = mix(each, i32::from(Player::imports_resource(gs, p, g)));
			each = mix(each, Player::count_resource_spare(gs, p, g));
			each = mix(each, Player::count_resource_offers(gs, p, g));
			each = mix(
				each,
				i32::from(gs.players[p as usize].uses_received_resource(g)),
			);
			each = mix(each, Player::luxury_value(gs, p, g, false, false));
			each = mix(each, Player::luxury_value(gs, p, g, true, false));
			each = mix(each, Player::luxury_value(gs, p, g, true, true));
		}
	}
	assert_eq!(each, PLAYERS_DIGEST, "each player's counts");

	let mut exports = BASIS;
	for p in 0..PLAYERS {
		for q in 0..PLAYERS {
			if q == p {
				continue;
			}
			for g in -1..GOODS {
				let mut add = |v: bool| exports = mix(exports, i32::from(v));
				add(Player::can_export(gs, p, q, g, false, true, false));
				add(Player::can_export(gs, p, q, g, true, false, false));
				add(Player::can_import_from(gs, p, q, g, false, false, false));
			}
		}
	}
	for _ in 0..40 {
		let p = r.below(PLAYERS as u32);
		let q = r.below(PLAYERS as u32);
		let g = r.below(GOODS as u32);
		if p == q {
			continue;
		}
		exports = mix(exports, i32::from(Player::record_export(gs, p, q, g)));
		for who in [p, q] {
			let trades = gs.players[who as usize].unknown_1614.as_ref().unwrap();
			for k in 0..PLAYERS as usize * 3 {
				exports = mix(exports, i32::from(trades[g as usize * 96 + k]));
			}
			let spare = gs.players[who as usize].spare_resources.as_ref().unwrap();
			exports = mix(exports, i32::from(spare[g as usize]));
		}
	}
	assert_eq!(exports, EXPORTS_DIGEST, "the resources' exports");

	let mut deals = BASIS;
	for (p, q) in [(1, 2), (2, 1), (3, 5)] {
		for _ in 0..5 {
			let n = r.below(4);
			let ends = 45 + r.below(10);
			let list = &mut gs.players[p as usize].lists[q as usize];
			list.append(-1, n, ends);
			for _ in 0..n {
				let (a, b, c) = (r.below(11), r.below(4), r.below(50));
				gs.players[p as usize].lists[q as usize].append(a, b, c);
			}
			if r.below(3) == 0 {
				let (a, b, c) = (r.below(11), r.below(4), r.below(50));
				gs.players[p as usize].lists[q as usize].prepend(-1, 0, 30 + a + b + c);
			}
		}
		for kind in 0..11 {
			for sub in 0..4 {
				deals = mix(deals, i32::from(Player::deal_holds(gs, p, q, kind, sub)));
			}
		}
		let player = &mut gs.players[p as usize];
		let mut node = player.first_deal_node(q);
		let mut k = 0;
		while let Some(n) = node {
			for v in player.lists[q as usize].nodes[n].item {
				deals = mix(deals, v);
			}
			node = if k % 3 == 1 {
				player.remove_deal_node(q, n)
			} else {
				player.next_deal_node(q, Some(n))
			};
			k += 1;
		}
		deals = mix(deals, player.lists[q as usize].count());
		player.toggle_hotseat_accepted(q);
		deals = mix(deals, i32::from(player.is_hotseat_accepted(q)));
		let list = &mut player.lists[q as usize];
		while let Some(head) = list.head {
			let next = list.remove(head);
			deals = mix(deals, next.map_or(-1, |n| list.nodes[n].item[2]));
		}
		deals = mix(deals, list.count());
	}
	assert_eq!(deals, DEALS_DIGEST, "the deals' lists");

	let mut missions = BASIS;
	for p in 0..PLAYERS {
		let player = &mut gs.players[p as usize];
		player.diplomat_espionage.owner = p;
		player.diplomat_espionage.kind = 1;
		player.spy_espionage.owner = p;
		player.spy_espionage.kind = 2;
		for slot in 0..2 {
			for m in 0..9 {
				for q in 0..PLAYERS {
					missions = mix(missions, i32::from(Espionage::can_run(gs, p, slot, m, q)));
				}
			}
		}
	}
	assert_eq!(missions, ESPIONAGE_DIGEST, "the espionage's missions");

	let mut start = BASIS;
	{
		let s = &mut gs.scenario;
		s.resize_leaders(5);
		for l in s.leaders.as_mut().unwrap() {
			l.custom_civ_data = r.below(2);
			l.color = r.below(12);
		}
		s.first_human_player = 0;
		let setup = &mut s.game_setup;
		setup.playable_civ_count = CIVS - 1;
		setup.playable_civs = Some((1..CIVS).collect());
		setup.civ_alliances = Some((1..CIVS).map(|_| r.below(5)).collect());
		for wars in &mut setup.alliance_wars {
			for war in wars {
				*war = r.below(2);
			}
		}
	}
	game_start::tests::choose_colours(gs, PLAYERS - 1);
	for p in 0..PLAYERS as usize {
		start = mix(start, gs.players[p].colour);
	}
	game_start::tests::set_alliances(gs, PLAYERS - 1);
	for o in 0..PLAYERS as usize {
		for k in 0..PLAYERS as usize {
			let p = &gs.players[o];
			for v in [
				p.treaties[k] as i32,
				p.contact[k] as i32,
				p.relations[k][0],
				i32::from(p.at_war[k]),
				p.unknown_bb0[k],
				p.unknown_cb0[k],
				p.lists[k].count,
			] {
				start = mix(start, v);
			}
		}
	}
	assert_eq!(start, START_DIGEST, "the start's colours and alliances");

	let cities = with_cities(cx, r);
	assert_eq!(cities, CITIES_DIGEST, "the values with cities and units");
	assert_eq!(r.0, LCG_END, "the generator's draws");
}

/// A deal whose header counts more items than follow it, which only an
/// edited save gives: the missing items match nothing.
#[test]
fn a_deal_run_short_holds_only_its_items() {
	let mut es = Box::new(EngineState::new());
	let mut gs = GameState::new(&mut es);
	gs.game.turn = 10;
	let list = &mut gs.players[1].lists[2];
	list.append(-1, 3, 30);
	list.append(5, 1, 0);
	assert!(Player::deal_holds(&gs, 1, 2, 5, 1));
	assert!(!Player::deal_holds(&gs, 1, 2, 7, 0));
}

/// A player without arrays by landmass, as one out of the game has, has no
/// city on any.
#[test]
fn a_player_without_landmass_arrays_shares_none() {
	let mut es = Box::new(EngineState::new());
	let mut gs = GameState::new(&mut es);
	gs.scenario.map.stored_continent_count = 2;
	gs.players[1].cities_on_landmass = Some(vec![1, 1]);
	gs.players[2].cities_on_landmass = None;
	gs.players[3].cities_on_landmass = Some(vec![1]);
	assert!(!Player::shares_landmass(&gs, 1, 2));
	assert!(Player::shares_landmass(&gs, 1, 3));
	gs.players[3].cities_on_landmass = Some(vec![0]);
	assert!(!Player::shares_landmass(&gs, 1, 3));
}

/// A government's espionage level past the table takes the nearest level's
/// chance, and a mission against no city has no owner.
#[test]
fn an_espionage_level_past_the_table_takes_the_nearest() {
	let mut es = Box::new(EngineState::new());
	let mut gs = GameState::new(&mut es);
	gs.scenario.resize_governments(1);
	let g = &mut gs.scenario.governments.as_mut().unwrap()[0];
	g.diplomat_level = 7;
	g.spy_level = -2;
	let p = &mut gs.players[1];
	p.government = 0;
	p.diplomat_espionage.owner = 1;
	p.diplomat_espionage.kind = 1;
	p.spy_espionage.owner = 1;
	p.spy_espionage.kind = 2;
	Espionage::set_up(&mut gs, 1, 0, 40, 3, -1, 9, 2);
	let e = &gs.players[1].diplomat_espionage;
	assert_eq!(
		(e.chance, e.city, e.city_owner, e.cost, e.mission),
		(65, 3, -1, 9, 2)
	);
	Espionage::set_up(&mut gs, 1, 1, 40, 3, -1, 9, 2);
	assert_eq!(gs.players[1].spy_espionage.chance, 10);
}

/// A player left without a civilization takes no colour, and an alliance
/// past the table's five is at war with none.
#[test]
fn the_start_passes_over_what_has_no_record() {
	let mut es = Box::new(EngineState::new());
	let mut gs = GameState::new(&mut es);
	gs.scenario.resize_civilizations(3);
	for (i, c) in gs
		.scenario
		.civilizations
		.as_mut()
		.unwrap()
		.iter_mut()
		.enumerate()
	{
		c.default_colour = 1;
		c.unique_colour = 2 + i as i32;
	}
	for (i, race) in [0, 1, -1, 2].into_iter().enumerate() {
		gs.players[i].race = race;
		gs.players[i].colour = 30;
	}
	game_start::tests::choose_colours(&mut gs, 3);
	let colours: Vec<i32> = (0..4).map(|i| gs.players[i].colour).collect();
	assert_eq!(colours, [1, 3, 30, 4]);

	let setup = &mut gs.scenario.game_setup;
	setup.playable_civ_count = 2;
	setup.playable_civs = Some(vec![1, 2]);
	setup.civ_alliances = Some(vec![7, 1]);
	setup.alliance_wars = [[1; 5]; 5];
	game_start::tests::set_alliances(&mut gs, 3);
	assert_eq!(gs.players[1].at_war[3], 0);
	assert_eq!(gs.players[3].at_war[1], 0);
}

/// Cities and units on the map without its tiles (the dummy tile for every
/// place): the attitudes that count units, the war targets and alliances
/// by the capitals' nearest cities, the peace by the targeted cities, the
/// passage by the capitals' distance, and the missions' costs.
fn with_cities(cx: &mut Cx<'_>, r: &mut Lcg) -> u64 {
	let gs = &mut *cx.gs;
	// The map's wrapping as its constructor leaves it (both ways and bit 2).
	gs.scenario.map.wrap_flags = 5;
	gs.scenario.rules.city_level_max_size[0] = 6;
	gs.scenario.rules.city_level_max_size[1] = 12;
	gs.scenario.resize_world_sizes(1);
	gs.scenario.world_sizes.as_mut().unwrap()[0].tech_rate = 150;
	gs.scenario.map.world.world_size = 0;
	for id in 0..12 {
		let c = cx.gs.cities.insert(City::default());
		let made = City::new(cx.gs, cx.es, c);
		cx.gs.cities[c] = made;
		let gs = &mut *cx.gs;
		gs.city_list.put(&mut gs.deferred_deletions, id, c);
		let city = &mut gs.cities[c];
		city.id = id;
		city.owner = (1 + r.below(7)) as u8;
		city.x = r.below(60) as i16;
		city.y = r.below(40) as i16;
		city.population.size = 1 + r.below(15);
		city.shields = r.below(100);
	}
	for id in 0..20 {
		let u = cx.gs.units.insert(Unit::default());
		let made = Unit::new(cx.es, u);
		cx.gs.units[u] = made;
		let gs = &mut *cx.gs;
		gs.unit_list.put(&mut gs.deferred_deletions, id, u);
		let unit = &mut gs.units[u];
		unit.id = id;
		unit.owner = r.below(PLAYERS as u32);
		unit.race = r.below(CIVS as u32);
		unit.x = r.below(60);
		unit.y = r.below(40);
	}
	let gs = &mut *cx.gs;
	for p in 1..PLAYERS {
		let first = (0..12).find(|&id| {
			let c = gs.city_list.object(id).unwrap();
			i32::from(gs.cities[c].owner) == p
		});
		let player = &mut gs.players[p as usize];
		player.capital = first.unwrap_or(-1);
		player.gold_rest = 100 + r.below(500);
		player.culture.total = 1 + r.below(400);
		player.unit_count = r.below(30);
		for k in 0..LANDMASSES as usize {
			player.unknown_1608.as_mut().unwrap()[k] = r.below(13) - 1;
		}
	}
	let mut digest = BASIS;
	for p in 1..PLAYERS {
		for q in 1..PLAYERS {
			if q == p {
				continue;
			}
			digest = mix(digest, Player::attitude_toward(gs, p, q, false));
			digest = mix(digest, Player::war_target_value(gs, p, q));
			digest = mix(digest, Player::peace_value(gs, p, q));
			digest = mix(digest, Player::passage_value(gs, p, q));
			for e in 1..PLAYERS {
				if e != p && e != q {
					digest = mix(digest, Player::alliance_value(gs, p, q, e));
				}
			}
		}
		for slot in 0..2 {
			for m in 0..9 {
				for city in -1..12 {
					digest = mix(digest, Espionage::mission_cost(gs, p, slot, m, city));
				}
			}
		}
		digest = mix(digest, gs.game.random.state as i32);
	}
	digest
}
