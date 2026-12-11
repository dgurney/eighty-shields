//! Behaviour tests for diplomacy rules on deterministic pseudo-random state:
//! affinity blending, attitudes, moods, and AI rolls among eight players,
//! treaty and trade queries, deal values, deal list traversal, allowed
//! espionage missions, start-up colours and alliances, and (with cities and
//! units) war targets, values of peace, passage, and alliances, and espionage
//! mission costs.

use std::fmt::Write as _;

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

fn with_state(run: impl FnOnce(&mut Cx<'_>, &mut Lcg)) {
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
	cx.gs.flavor_relation_portion = F32::from_stored(0x3f66_6666);
	run(cx, r);
}

#[test]
fn affinity_blending_matches_expected() {
	with_state(|cx, _| {
		let gs = &mut *cx.gs;
		let mut actual = String::from("# Results are input_value:blended_value.\n");
		for (way, name) in ["linear", "square", "cubic", "steps", "unscaled"]
			.into_iter()
			.enumerate()
		{
			gs.flavor_relation_type = way as i32;
			for (portion_name, portion) in [
				("0.9", 0x3f66_6666),
				("0.5", 0x3f00_0000),
				("0", 0),
				("1", 0x3f80_0000),
			] {
				gs.flavor_relation_portion = F32::from_stored(portion);
				for affinity in [0, 10, 29, 30, 31, 45, 50, 59, 60, 61, 80, 100, 101] {
					for toward in [false, true] {
						write!(
							actual,
							"way={name} portion={portion_name} affinity={affinity} toward={toward} results="
						)
						.unwrap();
						for value in [-100, -7, -1, 0, 1, 3, 50, 1000] {
							write!(
								actual,
								" {value}:{}",
								by_affinity(gs, affinity, value, toward)
							)
							.unwrap();
						}
						writeln!(actual).unwrap();
					}
				}
			}
		}
		assert_eq!(actual, include_str!("expected/affinity_blending.txt"));
	});
}

#[test]
fn lasting_deal_items_match_their_kinds() {
	for kind in -1..12 {
		let expected = match kind {
			0 | 1 | 2 | 5 | 6 => [true; 4],
			7 => [false, true, false, false],
			_ => [false; 4],
		};
		let actual: Vec<bool> = (-1..3).map(|sub_kind| item_lasts(kind, sub_kind)).collect();
		assert_eq!(actual, expected, "kind {kind}, sub-kinds -1 through 2");
	}
}

#[test]
fn player_pair_rules_match_expected() {
	with_state(|cx, _| {
		let gs = &mut *cx.gs;
		let mut actual = String::new();
		for p in 0..PLAYERS {
			for q in 0..PLAYERS {
				if q == p {
					continue;
				}
				writeln!(actual, "player={p} other={q}").unwrap();
				writeln!(
					actual,
					"  attitude_with_others={} attitude_alone={} mood={} race_comparison={}",
					Player::attitude_toward(gs, p, q, false),
					Player::attitude_toward(gs, p, q, true),
					Player::mood_toward(gs, p, q, false),
					Player::compare_races(gs, p, q),
				)
				.unwrap();
				writeln!(
					actual,
					"  relation_score={} would_meet={} embassy_or_spy={} shares_landmass={}",
					Player::relation_score(gs, p, q),
					Player::would_meet_with(gs, p, q),
					gs.players[p as usize].embassy_or_spy(q),
					Player::shares_landmass(gs, p, q),
				)
				.unwrap();
				let treaties =
					[1, 2, 4, 7].map(|kinds| gs.players[p as usize].has_treaty(q, kinds));
				writeln!(
					actual,
					"  treaty_bits_for_masks_1_2_4_7={treaties:?} trades_resource={} exchanges_resource={}",
					Player::trades_resource_with(gs, p, q),
					Player::exchanges_resource_with(gs, p, q),
				)
				.unwrap();
				writeln!(
					actual,
					"  alliances_with={} allies_against={} pact_value={} passage_value={}",
					Player::alliances_with_count(gs, p, q),
					Player::allies_against_count(gs, p, q),
					Player::pact_value(gs, p, q),
					Player::passage_value(gs, p, q),
				)
				.unwrap();
				writeln!(
					actual,
					"  communications_value={} relation_thirds=[{}, {}, {}] peace_value={}",
					Player::communications_value(gs, p, q),
					Player::third_of_relation_1(gs, p, q),
					Player::third_of_relation_2(gs, p, q),
					Player::third_of_relation_3(gs, p, q),
					Player::peace_value(gs, p, q),
				)
				.unwrap();
				let amount = q * 3 - 7;
				writeln!(
					actual,
					"  cannot_plot_war={} roll_to_declare_war={} war_target_value={} would_yield_to_{amount}={}",
					Player::cannot_plot_war_against(gs, p, q),
					Player::roll_to_declare_war(gs, p, q),
					Player::war_target_value(gs, p, q),
					Player::would_yield_to_demand(gs, p, q, amount),
				)
				.unwrap();
				writeln!(
					actual,
					"  grudge_after_demand={}",
					gs.players[p as usize].unknown_c30[q as usize],
				)
				.unwrap();
				let alliances: Vec<String> = (1..PLAYERS)
					.filter(|&e| e != p && e != q)
					.map(|e| format!("{e}:{}", Player::alliance_value(gs, p, q, e)))
					.collect();
				writeln!(actual, "  alliance_values_by_enemy={}", alliances.join(" ")).unwrap();
				let tradable_techs: Vec<i32> = (0..TECHS)
					.filter(|&tech| Player::would_trade_tech(gs, p, tech, q))
					.collect();
				writeln!(actual, "  tradable_techs={tradable_techs:?}").unwrap();
			}
		}
		assert_eq!(actual, include_str!("expected/player_pairs.txt"));
	});
}

#[test]
fn player_resource_counts_and_values_match_expected() {
	with_state(|cx, _| {
		let gs = &mut *cx.gs;
		let mut actual = String::new();
		for p in 0..PLAYERS {
			writeln!(
				actual,
				"player={p} contacts={} wars={} current_wars={} pacts={}",
				Player::contact_count(gs, p),
				Player::war_count(gs, p, false),
				Player::war_count(gs, p, true),
				Player::pact_count(gs, p),
			)
			.unwrap();
			for good in 0..GOODS {
				writeln!(
					actual,
					"  good={good} imports={} spare_sources={} export_offers={} uses_received={}",
					Player::imports_resource(gs, p, good),
					Player::count_resource_spare(gs, p, good),
					Player::count_resource_offers(gs, p, good),
					gs.players[p as usize].uses_received_resource(good),
				)
				.unwrap();
				writeln!(
					actual,
					"    luxury_value_base={} luxury_value_offered={} luxury_value_offered_and_received={}",
					Player::luxury_value(gs, p, good, false, false),
					Player::luxury_value(gs, p, good, true, false),
					Player::luxury_value(gs, p, good, true, true),
				)
				.unwrap();
			}
		}
		assert_eq!(actual, include_str!("expected/player_resources.txt"));
	});
}

#[test]
fn resource_export_rules_match_expected() {
	with_state(|cx, r| {
		let gs = &mut *cx.gs;
		let mut actual = String::new();
		for p in 0..PLAYERS {
			for q in 0..PLAYERS {
				if q == p {
					continue;
				}
				for good in -1..GOODS {
					writeln!(
						actual,
						"player={p} other={q} good={good} export_any_forbid_war={} export_spare_allow_war={} import_any_allow_war={}",
						Player::can_export(gs, p, q, good, false, true, false),
						Player::can_export(gs, p, q, good, true, false, false),
						Player::can_import_from(gs, p, q, good, false, false, false),
					)
					.unwrap();
				}
			}
		}
		for attempt in 0..40 {
			let p = r.below(PLAYERS as u32);
			let q = r.below(PLAYERS as u32);
			let good = r.below(GOODS as u32);
			if p == q {
				writeln!(
					actual,
					"record_attempt={attempt} player={p} other={q} good={good} skipped=self_trade"
				)
				.unwrap();
				continue;
			}
			let recorded = Player::record_export(gs, p, q, good);
			writeln!(
				actual,
				"record_attempt={attempt} player={p} other={q} good={good} recorded={recorded}",
			)
			.unwrap();
			for who in [p, q] {
				let trades = gs.players[who as usize].unknown_1614.as_ref().unwrap();
				let states: Vec<String> = (0..PLAYERS)
					.map(|other| {
						let at = good as usize * 96 + other as usize * 3;
						format!(
							"{other}:{}/{}/{}",
							trades[at],
							trades[at + 1],
							trades[at + 2]
						)
					})
					.collect();
				let spare = gs.players[who as usize].spare_resources.as_ref().unwrap();
				writeln!(
					actual,
					"  player={who} trade_states_by_other={} spare={}",
					states.join(" "),
					spare[good as usize],
				)
				.unwrap();
			}
		}
		assert_eq!(actual, include_str!("expected/resource_exports.txt"));
	});
}

#[test]
fn deal_list_traversal_matches_expected() {
	with_state(|cx, r| {
		let gs = &mut *cx.gs;
		let mut actual = String::new();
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
			writeln!(actual, "player={p} other={q}").unwrap();
			for kind in 0..11 {
				let holds: Vec<bool> = (0..4)
					.map(|sub_kind| Player::deal_holds(gs, p, q, kind, sub_kind))
					.collect();
				writeln!(actual, "  kind={kind} holds_for_subkinds_0_to_3={holds:?}").unwrap();
			}
			let player = &mut gs.players[p as usize];
			let mut node = player.first_deal_node(q);
			let mut visit = 0;
			while let Some(n) = node {
				let item = player.lists[q as usize].nodes[n].item;
				let remove = visit % 3 == 1;
				node = if remove {
					player.remove_deal_node(q, n)
				} else {
					player.next_deal_node(q, Some(n))
				};
				writeln!(
					actual,
					"  visit={visit} item={item:?} action={}",
					if remove { "remove" } else { "keep" },
				)
				.unwrap();
				visit += 1;
			}
			writeln!(
				actual,
				"  count_after_visits={}",
				player.lists[q as usize].count()
			)
			.unwrap();
			player.toggle_hotseat_accepted(q);
			writeln!(
				actual,
				"  hotseat_accepted_after_toggle={}",
				player.is_hotseat_accepted(q) != 0,
			)
			.unwrap();
			let list = &mut player.lists[q as usize];
			let mut drain = 0;
			while let Some(head) = list.head {
				let removed = list.nodes[head].item;
				let next = list.remove(head);
				let next_item = next.map(|n| list.nodes[n].item);
				writeln!(
					actual,
					"  drain={drain} removed={removed:?} next={next_item:?}"
				)
				.unwrap();
				drain += 1;
			}
			writeln!(actual, "  count_after_drain={}", list.count()).unwrap();
		}
		assert_eq!(actual, include_str!("expected/deal_lists.txt"));
	});
}

#[test]
fn espionage_mission_permissions_match_expected() {
	with_state(|cx, _| {
		let gs = &mut *cx.gs;
		let mut actual = String::new();
		for p in 0..PLAYERS {
			let player = &mut gs.players[p as usize];
			player.diplomat_espionage.owner = p;
			player.diplomat_espionage.kind = 1;
			player.spy_espionage.owner = p;
			player.spy_espionage.kind = 2;
			for slot in 0..2 {
				for mission in 0..9 {
					let targets: Vec<i32> = (0..PLAYERS)
						.filter(|&q| Espionage::can_run(gs, p, slot, mission, q))
						.collect();
					writeln!(
						actual,
						"player={p} slot={slot} mission={mission} allowed_targets={targets:?}",
					)
					.unwrap();
				}
			}
		}
		assert_eq!(actual, include_str!("expected/espionage_missions.txt"));
	});
}

#[test]
fn start_colours_and_alliances_match_expected() {
	with_state(|cx, r| {
		let gs = &mut *cx.gs;
		{
			let s = &mut gs.scenario;
			s.resize_leaders(5);
			for leader in s.leaders.as_mut().unwrap() {
				leader.custom_civ_data = r.below(2);
				leader.color = r.below(12);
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
		let colours: Vec<i32> = (0..PLAYERS as usize)
			.map(|p| gs.players[p].colour)
			.collect();
		game_start::tests::set_alliances(gs, PLAYERS - 1);
		let mut actual = format!("colours={colours:?}\n");
		for p in 0..PLAYERS as usize {
			let player = &gs.players[p];
			let treaties: Vec<u32> = player.treaties[..PLAYERS as usize].to_vec();
			let contacts: Vec<u32> = player.contact[..PLAYERS as usize].to_vec();
			let relations: Vec<i32> = player.relations[..PLAYERS as usize]
				.iter()
				.map(|relation| relation[0])
				.collect();
			let at_war: Vec<u8> = player.at_war[..PLAYERS as usize].to_vec();
			let waits: Vec<i32> = player.unknown_bb0[..PLAYERS as usize].to_vec();
			let weariness: Vec<i32> = player.unknown_cb0[..PLAYERS as usize].to_vec();
			let deal_counts: Vec<i32> = player.lists[..PLAYERS as usize]
				.iter()
				.map(|list| list.count)
				.collect();
			writeln!(
				actual,
				"player={p} treaties={treaties:?} contacts={contacts:?} initial_relations={relations:?}",
			)
			.unwrap();
			writeln!(
				actual,
				"  at_war={at_war:?} diplomatic_waits={waits:?} war_weariness={weariness:?} deal_counts={deal_counts:?}",
			)
			.unwrap();
		}
		assert_eq!(actual, include_str!("expected/start.txt"));
	});
}

#[test]
fn city_and_unit_rules_match_expected() {
	with_state(|cx, r| {
		let actual = with_cities(cx, r);
		assert_eq!(actual, include_str!("expected/cities_and_units.txt"));
	});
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
fn with_cities(cx: &mut Cx<'_>, r: &mut Lcg) -> String {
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
		player.diplomat_espionage.owner = p;
		player.diplomat_espionage.kind = 1;
		player.spy_espionage.owner = p;
		player.spy_espionage.kind = 2;
		player.gold_rest = 100 + r.below(500);
		player.culture.total = 1 + r.below(400);
		player.unit_count = r.below(30);
		for k in 0..LANDMASSES as usize {
			player.unknown_1608.as_mut().unwrap()[k] = r.below(13) - 1;
		}
	}
	let mut actual = String::new();
	for p in 1..PLAYERS {
		for q in 1..PLAYERS {
			if q == p {
				continue;
			}
			writeln!(
				actual,
				"player={p} other={q} attitude={} war_target_value={} peace_value={} passage_value={}",
				Player::attitude_toward(gs, p, q, false),
				Player::war_target_value(gs, p, q),
				Player::peace_value(gs, p, q),
				Player::passage_value(gs, p, q),
			)
			.unwrap();
			let alliances: Vec<String> = (1..PLAYERS)
				.filter(|&e| e != p && e != q)
				.map(|e| format!("{e}:{}", Player::alliance_value(gs, p, q, e)))
				.collect();
			writeln!(actual, "  alliance_values_by_enemy={}", alliances.join(" ")).unwrap();
		}
		for slot in 0..2 {
			for mission in 0..9 {
				write!(
					actual,
					"player={p} slot={slot} mission={mission} costs_by_city="
				)
				.unwrap();
				for city in -1..12 {
					write!(
						actual,
						" {city}:{}",
						Espionage::mission_cost(gs, p, slot, mission, city),
					)
					.unwrap();
				}
				writeln!(actual).unwrap();
			}
		}
	}
	actual
}
