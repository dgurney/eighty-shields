//! Behaviour tests for diplomacy rules on deterministic pseudo-random state:
//! affinity blending, attitudes, moods, and AI rolls among eight players,
//! treaty and trade queries, deal values, deal list traversal, allowed
//! espionage missions, start-up colours and alliances, and (with cities and
//! units) war targets, values of peace, passage, and alliances, and espionage
//! mission costs.

use std::fmt::Write as _;

use civ3_base::F32;
use civ3_engine::state::EngineState;

use crate::biq::flavor::GameFlavor;
use crate::city::City;
use crate::diplomacy::attitude::apply_relation_to_value;
use crate::diplomacy::diplomacy::is_annual_offer;
use crate::game_start;
use crate::game_statics;
use crate::player::{Espionage, Leader};
use crate::state::{Cx, GameState};
use crate::testing::{Headless, Lcg};
use crate::unit::Unit;

const PLAYERS: i32 = 8;
const CIVS: i32 = 6;
const GOVERNMENTS: i32 = 4;
const TECHS: i32 = 20;
const GOODS: i32 = 6;
const LANDMASSES: i32 = 3;
const FLAVORS: i32 = 7;

/// The scenario's records and the game's fields.
fn records(cx: &mut Cx<'_>, rng: &mut Lcg) {
	let scenario = &mut cx.gs.scenario;
	scenario.resize_civilizations(CIVS);
	for c in scenario.civilizations.as_mut().unwrap() {
		c.aggression = rng.below(5) - 2;
		c.flavours = rng.next() & 0x7f;
		c.culture_group = rng.below(5);
		c.shunned_government = rng.below(GOVERNMENTS + 1) - 1;
		c.favourite_government = rng.below(GOVERNMENTS + 1) - 1;
		c.default_colour = rng.below(10);
		c.unique_colour = rng.below(12);
	}
	scenario.difficulty_count = 4;
	scenario.resize_governments(GOVERNMENTS);
	for g in scenario.governments.as_mut().unwrap() {
		g.war_weariness = rng.below(3);
		g.immune_to = rng.below(10) - 1;
	}
	scenario.resize_techs(TECHS);
	for t in scenario.techs.as_mut().unwrap() {
		t.flags = rng.next() & 0x000f_ff00;
		t.flavours = rng.next() & 0x7f;
	}
	scenario.resources_resize(GOODS);
	for g in scenario.resources.as_mut().unwrap() {
		g.required_tech = rng.below(TECHS + 2) - 1;
		g.r#type = rng.below(3);
	}
	scenario.resize_espionage(9);
	for e in scenario.espionage.as_mut().unwrap() {
		e.performed_by = rng.below(4);
		e.base_cost = rng.below(50);
	}
	scenario.transition_government = rng.below(GOVERNMENTS);
	scenario.map.width = 60;
	scenario.map.height = 40;
	scenario.map.stored_continent_count = LANDMASSES as u16;
	let mut f = GameFlavor::new(cx);
	f.count = FLAVORS;
	for flavor in &mut f.flavors.first[..FLAVORS as usize] {
		let relations = flavor.relations.first.as_mut().unwrap();
		for relation in &mut relations[..FLAVORS as usize] {
			*relation = rng.below(121);
		}
	}
	cx.gs.scenario.flavors = Some(f);
	let game = &mut cx.gs.game;
	game.active_players = 0xbf;
	game.human_players = 0x12;
	game.last_player = PLAYERS - 1;
	game.difficulty = rng.below(6);
	game.aggression = rng.below(5);
	game.random.state = 0x0123_4567;
	game.turn = 50;
	game.players_with_tech = Some((0..TECHS).map(|_| (rng.next() & 0xff) as i32).collect());
	cx.gs.flavor_relation_type = rng.below(5);
	cx.gs.scenario.map.resource_counts = Some((0..GOODS).map(|_| rng.below(4)).collect());
	for (k, rank) in cx.gs.game.players_by_rank.iter_mut().enumerate() {
		*rank = k as i32 % PLAYERS;
	}
}

fn player_fields(gs: &mut GameState, rng: &mut Lcg) {
	for i in 0..PLAYERS {
		let leader = &mut gs.players[i as usize];
		leader.id = i;
		leader.race = if i == 0 { 0 } else { 1 + rng.below(CIVS - 1) };
		leader.government = rng.below(GOVERNMENTS);
		leader.power_rank = rng.below(32);
		leader.power = rng.below(1000);
		leader.city_count = rng.below(8);
		leader.culture.total = rng.below(400);
		leader.tech_count = rng.below(30);
		leader.units_by_strategy[0] = rng.below(10) as i16;
		leader.units_by_strategy[1] = rng.below(10) as i16;
		leader.capital = -1;
		leader.research = rng.below(TECHS);
		for other in 0..PLAYERS as usize {
			for relation in &mut leader.relations[other] {
				*relation = rng.below(6);
			}
			leader.at_war[other] = u8::from(rng.below(3) == 0);
			leader.embassy[other] = rng.below(2) as u8;
			leader.spy[other] = u8::from(rng.below(4) == 0);
			leader.contact[other] = rng.next() & 0x7f;
			leader.treaties[other] = rng.next() & 7;
			leader.alliances[other] = if rng.below(3) == 0 {
				rng.next() & 0xff
			} else {
				0
			};
			leader.embargoes[other] = if rng.below(3) == 0 {
				rng.next() & 0xff
			} else {
				0
			};
			leader.war_peace_cooldown[other] = rng.below(7);
			leader.demand_budget[other] = rng.below(30) - 5;
			leader.war_weariness_by_player[other] = rng.below(100);
		}
		leader.resource_trades = Some(
			(0..GOODS * 32 * 3)
				.map(|_| u8::from(rng.below(3) == 0))
				.collect(),
		);
		leader.spare_resources = Some((0..GOODS).map(|_| rng.below(3) as u8).collect());
		leader.landmass_count = LANDMASSES;
		leader.cities_on_landmass = Some((0..LANDMASSES).map(|_| rng.below(3)).collect());
		leader.target_city_by_landmass = Some(vec![-1; LANDMASSES as usize]);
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
	let r = &mut Lcg::new(0x1357_9bdf);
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
								apply_relation_to_value(gs, affinity, value, toward)
							)
							.unwrap();
						}
						writeln!(actual).unwrap();
					}
				}
			}
		}
		crate::testing::assert_expected(
			"affinity_blending.txt",
			&actual,
			include_str!("expected/affinity_blending.txt"),
		);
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
		let actual: Vec<bool> = (-1..3)
			.map(|sub_kind| is_annual_offer(kind, sub_kind))
			.collect();
		assert_eq!(actual, expected, "kind {kind}, sub-kinds -1 through 2");
	}
}

/// The later valuations depend on earlier rolls, trades, and alliances.
/// Keep the sequence intact and compare each stage before advancing.
#[test]
fn diplomacy_from_first_contacts_to_alliances() {
	with_state(|cx, r| {
		check_player_pairs(cx.gs);
		check_player_resources(cx.gs);
		check_resource_exports(cx.gs, r);
		check_deal_lists(cx.gs, r);
		check_espionage_missions(cx.gs);
		check_start(cx.gs, r);
		let actual = with_cities(cx, r);
		assert_eq!(r.draws, 7339, "diplomacy scenario draws");
		crate::testing::assert_expected(
			"cities_and_units.txt",
			&actual,
			include_str!("expected/cities_and_units.txt"),
		);
	});
}

fn check_player_pairs(gs: &mut GameState) {
	let mut actual = String::new();
	for player in 0..PLAYERS {
		for other in 0..PLAYERS {
			if other == player {
				continue;
			}
			writeln!(actual, "player={player} other={other}").unwrap();
			writeln!(
				actual,
				"  attitude_with_others={} attitude_alone={} mood={} race_comparison={}",
				Leader::ai_anger_at(gs, player, other, false),
				Leader::ai_anger_at(gs, player, other, true),
				Leader::ai_anger_at_level(gs, player, other, false),
				Leader::ai_racial_relationship(gs, player, other),
			)
			.unwrap();
			writeln!(
				actual,
				"  min_turns_before_peace={} would_meet={} embassy_or_spy={} shares_landmass={}",
				Leader::ai_min_turns_before_peace(gs, player, other),
				Leader::ai_is_willing_to_talk(gs, player, other),
				gs.players[player as usize].has_diplomatic_connection_with(other),
				Leader::shares_landmass(gs, player, other),
			)
			.unwrap();
			let treaties =
				[1, 2, 4, 7].map(|kinds| gs.players[player as usize].has_treaty(other, kinds));
			writeln!(
				actual,
				"  treaty_bits_for_masks_1_2_4_7={treaties:?} trades_resource={} imports_from={}",
				Leader::trades_resource_with(gs, player, other),
				Leader::is_importing_from(gs, player, other),
			)
			.unwrap();
			writeln!(
				actual,
				"  alliances_with={} allies_against={} pact_value={} passage_value={}",
				Leader::num_alliances_with(gs, player, other),
				Leader::num_alliances_against(gs, player, other),
				Leader::ai_mutual_protection_pact_value(gs, player, other),
				Leader::ai_right_of_passage_value(gs, player, other),
			)
			.unwrap();
			writeln!(
				actual,
				"  communications_value={} relation_thirds=[{}, {}, {}] peace_value={}",
				Leader::ai_communications_value(gs, player, other),
				Leader::most_broken_deals_known_by(gs, player, other),
				Leader::most_military_retractions_known_by(gs, player, other),
				Leader::most_passage_violations_known_by(gs, player, other),
				Leader::ai_peace_treaty_value(gs, player, other),
			)
			.unwrap();
			let amount = other * 3 - 7;
			writeln!(
				actual,
				"  cannot_plot_war={} roll_to_declare_war={} war_target_value={} would_yield_to_{amount}={}",
				Leader::ai_ignore_declare_war(gs, player, other),
				Leader::ai_is_pissed_off_at(gs, player, other),
				Leader::ai_declare_war_value(gs, player, other),
				Leader::ai_give_tribute(gs, player, other, amount),
			)
			.unwrap();
			writeln!(
				actual,
				"  budget_after_demand={}",
				gs.players[player as usize].demand_budget[other as usize],
			)
			.unwrap();
			let alliances: Vec<String> = (1..PLAYERS)
				.filter(|&e| e != player && e != other)
				.map(|e| {
					format!(
						"{e}:{}",
						Leader::ai_military_alliance_against_value(gs, player, other, e)
					)
				})
				.collect();
			writeln!(actual, "  alliance_values_by_enemy={}", alliances.join(" ")).unwrap();
			let tradable_techs: Vec<i32> = (0..TECHS)
				.filter(|&tech| Leader::tech_permissible(gs, player, tech, other))
				.collect();
			writeln!(
				actual,
				"  tradable_techs={tradable_techs:?} rng={:#010x}",
				gs.game.random.state
			)
			.unwrap();
		}
	}
	crate::testing::assert_expected(
		"player_pairs.txt",
		&actual,
		include_str!("expected/player_pairs.txt"),
	);
}

fn check_player_resources(gs: &mut GameState) {
	let mut actual = String::new();
	for player in 0..PLAYERS {
		writeln!(
			actual,
			"player={player} contacts={} wars={} current_wars={} pacts={}",
			Leader::num_known_civs(gs, player),
			Leader::num_civs_at_war_with(gs, player, false),
			Leader::num_civs_at_war_with(gs, player, true),
			Leader::num_mutual_protection_pacts(gs, player),
		)
		.unwrap();
		for good in 0..GOODS {
			writeln!(
				actual,
				"  good={good} has_resource={} imports={} exports={} local={}",
				Leader::has_resource(gs, player, good),
				Leader::count_resource_imports(gs, player, good),
				Leader::count_resource_exports(gs, player, good),
				gs.players[player as usize].has_local_resource(good),
			)
			.unwrap();
			writeln!(
				actual,
				"    luxury_value_base={} luxury_value_offered={} luxury_value_offered_and_received={}",
				Leader::ai_luxury_value(gs, player, good, false, false),
				Leader::ai_luxury_value(gs, player, good, true, false),
				Leader::ai_luxury_value(gs, player, good, true, true),
			)
			.unwrap();
		}
	}
	crate::testing::assert_expected(
		"player_resources.txt",
		&actual,
		include_str!("expected/player_resources.txt"),
	);
}

fn check_resource_exports(gs: &mut GameState, rng: &mut Lcg) {
	let mut actual = String::new();
	for player in 0..PLAYERS {
		for other_player in 0..PLAYERS {
			if other_player == player {
				continue;
			}
			for good in -1..GOODS {
				writeln!(
						actual,
						"player={player} other={other_player} good={good} export_any_forbid_war={} export_spare_allow_war={} import_any_allow_war={}",
						Leader::can_export_resource_to(gs, player, other_player, good, false, true, false),
						Leader::can_export_resource_to(gs, player, other_player, good, true, false, false),
						Leader::can_import_resource_from(gs, player, other_player, good, false, false, false),
					)
					.unwrap();
			}
		}
	}
	for attempt in 0..40 {
		let p = rng.below(PLAYERS);
		let q = rng.below(PLAYERS);
		let good = rng.below(GOODS);
		if p == q {
			writeln!(
				actual,
				"record_attempt={attempt} player={p} other={q} good={good} skipped=self_trade"
			)
			.unwrap();
			continue;
		}
		let recorded = Leader::send_resource_to(gs, p, q, good);
		writeln!(
			actual,
			"record_attempt={attempt} player={p} other={q} good={good} recorded={recorded}",
		)
		.unwrap();
		for who in [p, q] {
			let trades = gs.players[who as usize].resource_trades.as_ref().unwrap();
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
	crate::testing::assert_expected(
		"resource_exports.txt",
		&actual,
		include_str!("expected/resource_exports.txt"),
	);
}

fn check_deal_lists(gs: &mut GameState, rng: &mut Lcg) {
	let mut actual = String::new();
	for (p, q) in [(1, 2), (2, 1), (3, 5)] {
		for _ in 0..5 {
			let n = rng.below(4);
			let ends = 45 + rng.below(10);
			let list = &mut gs.players[p as usize].active_deals[q as usize];
			list.insert_at_end(-1, n, ends);
			for _ in 0..n {
				let (a, b, c) = (rng.below(11), rng.below(4), rng.below(50));
				gs.players[p as usize].active_deals[q as usize].insert_at_end(a, b, c);
			}
			if rng.below(3) == 0 {
				let (a, b, c) = (rng.below(11), rng.below(4), rng.below(50));
				gs.players[p as usize].active_deals[q as usize].insert_at_beginning(
					-1,
					0,
					30 + a + b + c,
				);
			}
		}
		writeln!(actual, "player={p} other={q}").unwrap();
		for kind in 0..11 {
			let holds: Vec<bool> = (0..4)
				.map(|sub_kind| Leader::deal_giving_to_still_locked(gs, p, q, kind, sub_kind))
				.collect();
			writeln!(actual, "  kind={kind} holds_for_subkinds_0_to_3={holds:?}").unwrap();
		}
		let player = &mut gs.players[p as usize];
		let mut node = player.first_deal_node(q);
		let mut visit = 0;
		while let Some(n) = node {
			let item = player.active_deals[q as usize].nodes[n].item;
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
			player.active_deals[q as usize].count()
		)
		.unwrap();
		player.toggle_hotseat_accepted(q);
		writeln!(
			actual,
			"  hotseat_accepted_after_toggle={}",
			player.is_hotseat_accepted(q),
		)
		.unwrap();
		let list = &mut player.active_deals[q as usize];
		let mut drain = 0;
		while let Some(head) = list.head {
			let removed = list.nodes[head].item;
			let next = list.delete(head);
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
	crate::testing::assert_expected(
		"deal_lists.txt",
		&actual,
		include_str!("expected/deal_lists.txt"),
	);
}

fn check_espionage_missions(gs: &mut GameState) {
	let mut actual = String::new();
	for player_slot in 0..PLAYERS {
		let player = &mut gs.players[player_slot as usize];
		player.diplomat_espionage.owner = player_slot;
		player.diplomat_espionage.kind = 1;
		player.spy_espionage.owner = player_slot;
		player.spy_espionage.kind = 2;
		for slot in 0..2 {
			for mission in 0..9 {
				let targets: Vec<i32> = (0..PLAYERS)
					.filter(|&q| Espionage::can_perform_mission(gs, player_slot, slot, mission, q))
					.collect();
				writeln!(
					actual,
					"player={player_slot} slot={slot} mission={mission} allowed_targets={targets:?}",
				)
				.unwrap();
			}
		}
	}
	crate::testing::assert_expected(
		"espionage_missions.txt",
		&actual,
		include_str!("expected/espionage_missions.txt"),
	);
}

fn check_start(gs: &mut GameState, rng: &mut Lcg) {
	{
		let scenario = &mut gs.scenario;
		scenario.resize_leaders(5);
		for leader in scenario.leaders.as_mut().unwrap() {
			leader.custom_civ_data = rng.below(2);
			leader.color = rng.below(12);
		}
		scenario.first_human_player = 0;
		let setup = &mut scenario.game_setup;
		setup.playable_civ_count = CIVS - 1;
		setup.playable_civs = Some((1..CIVS).collect());
		setup.civ_alliances = Some((1..CIVS).map(|_| rng.below(5)).collect());
		for wars in &mut setup.alliance_wars {
			for war in wars {
				*war = rng.below(2);
			}
		}
	}
	game_start::tests::choose_colours(gs, PLAYERS - 1);
	let colours: Vec<i32> = (0..PLAYERS as usize)
		.map(|p| gs.players[p].colour)
		.collect();
	game_start::tests::set_alliances(gs, PLAYERS - 1);
	let mut actual = format!("colours={colours:?}\n");
	for player_slot in 0..PLAYERS as usize {
		let player = &gs.players[player_slot];
		let treaties: Vec<u32> = player.treaties[..PLAYERS as usize].to_vec();
		let contacts: Vec<u32> = player.contact[..PLAYERS as usize].to_vec();
		let relations: Vec<i32> = player.relations[..PLAYERS as usize]
			.iter()
			.map(|relation| relation[0])
			.collect();
		let at_war: Vec<u8> = player.at_war[..PLAYERS as usize].to_vec();
		let waits: Vec<i32> = player.war_peace_cooldown[..PLAYERS as usize].to_vec();
		let weariness: Vec<i32> = player.war_weariness_by_player[..PLAYERS as usize].to_vec();
		let deal_counts: Vec<i32> = player.active_deals[..PLAYERS as usize]
			.iter()
			.map(|list| list.count)
			.collect();
		writeln!(
			actual,
			"player={player_slot} treaties={treaties:?} contacts={contacts:?} initial_relations={relations:?}",
		)
		.unwrap();
		writeln!(
				actual,
				"  at_war={at_war:?} diplomatic_waits={waits:?} war_weariness={weariness:?} deal_counts={deal_counts:?}",
			)
			.unwrap();
	}
	crate::testing::assert_expected("start.txt", &actual, include_str!("expected/start.txt"));
}

/// A deal whose header counts more items than follow it, which only an
/// edited save gives: the missing items match nothing.
#[test]
fn a_deal_run_short_holds_only_its_items() {
	let mut es = Box::new(EngineState::new());
	let mut gs = GameState::new(&mut es);
	gs.game.turn = 10;
	let list = &mut gs.players[1].active_deals[2];
	list.insert_at_end(-1, 3, 30);
	list.insert_at_end(5, 1, 0);
	assert!(Leader::deal_giving_to_still_locked(&gs, 1, 2, 5, 1));
	assert!(!Leader::deal_giving_to_still_locked(&gs, 1, 2, 7, 0));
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
	assert!(!Leader::shares_landmass(&gs, 1, 2));
	assert!(Leader::shares_landmass(&gs, 1, 3));
	gs.players[3].cities_on_landmass = Some(vec![0]);
	assert!(!Leader::shares_landmass(&gs, 1, 3));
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
	let leader = &mut gs.players[1];
	leader.government = 0;
	leader.diplomat_espionage.owner = 1;
	leader.diplomat_espionage.kind = 1;
	leader.spy_espionage.owner = 1;
	leader.spy_espionage.kind = 2;
	Espionage::set_mission_parameters(&mut gs, 1, 0, 40, 3, -1, 9, 2);
	let e = &gs.players[1].diplomat_espionage;
	assert_eq!(
		(e.chance, e.city, e.city_owner, e.cost, e.mission),
		(65, 3, -1, 9, 2)
	);
	Espionage::set_mission_parameters(&mut gs, 1, 1, 40, 3, -1, 9, 2);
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
fn with_cities(cx: &mut Cx<'_>, rng: &mut Lcg) -> String {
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
		city.owner = (1 + rng.below(7)) as u8;
		city.x = rng.below(60) as i16;
		city.y = rng.below(40) as i16;
		city.population.size = 1 + rng.below(15);
		city.shields = rng.below(100);
	}
	for id in 0..20 {
		let unit_ref = cx.gs.units.insert(Unit::default());
		let made = Unit::new(cx.es, unit_ref);
		cx.gs.units[unit_ref] = made;
		let gs = &mut *cx.gs;
		gs.unit_list.put(&mut gs.deferred_deletions, id, unit_ref);
		let unit = &mut gs.units[unit_ref];
		unit.id = id;
		unit.owner = rng.below(PLAYERS);
		unit.race = rng.below(CIVS);
		unit.x = rng.below(60);
		unit.y = rng.below(40);
	}
	let gs = &mut *cx.gs;
	for player_slot in 1..PLAYERS {
		let first = (0..12).find(|&id| {
			let c = gs.city_list.object(id).unwrap();
			i32::from(gs.cities[c].owner) == player_slot
		});
		let player = &mut gs.players[player_slot as usize];
		player.capital = first.unwrap_or(-1);
		player.gold_rest = 100 + rng.below(500);
		player.culture.total = 1 + rng.below(400);
		player.unit_count = rng.below(30);
		for k in 0..LANDMASSES as usize {
			player.target_city_by_landmass.as_mut().unwrap()[k] = rng.below(13) - 1;
		}
	}
	let mut actual = String::new();
	for player_slot in 1..PLAYERS {
		for other in 1..PLAYERS {
			if other == player_slot {
				continue;
			}
			writeln!(
				actual,
				"player={player_slot} other={other} attitude={} war_target_value={} peace_value={} passage_value={}",
				Leader::ai_anger_at(gs, player_slot, other, false),
				Leader::ai_declare_war_value(gs, player_slot, other),
				Leader::ai_peace_treaty_value(gs, player_slot, other),
				Leader::ai_right_of_passage_value(gs, player_slot, other),
			)
			.unwrap();
			let alliances: Vec<String> = (1..PLAYERS)
				.filter(|&e| e != player_slot && e != other)
				.map(|e| {
					format!(
						"{e}:{}",
						Leader::ai_military_alliance_against_value(gs, player_slot, other, e)
					)
				})
				.collect();
			writeln!(actual, "  alliance_values_by_enemy={}", alliances.join(" ")).unwrap();
		}
		for slot in 0..2 {
			for mission in 0..9 {
				write!(
					actual,
					"player={player_slot} slot={slot} mission={mission} costs_by_city="
				)
				.unwrap();
				for city in -1..12 {
					write!(
						actual,
						" {city}:{}",
						Espionage::mission_cost(gs, player_slot, slot, mission, city),
					)
					.unwrap();
				}
				writeln!(actual).unwrap();
			}
		}
		writeln!(
			actual,
			"player={player_slot} rng={:#010x}",
			gs.game.random.state
		)
		.unwrap();
	}
	actual
}
