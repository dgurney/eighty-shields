//! A player's start at a new game: its arrays and fields reset, its
//! units, cities and colonies removed, its relations with every other
//! player started anew, and where it is in the game its arrays allocated,
//! its techs given and its first units placed at its start location. The
//! original calls the arrays' clear a second time without setting ecx
//! again, which the first call leaves as it was.
//!
//! The treasury's split draws on timeGetTime, as every change of it does
//! (players::split_treasury). The original reads its LEAD record, the
//! scenario's arrays and its own fields again after each call, and so does
//! this. The start units' count and type are read inline where the original
//! calls the LEAD record's two accessors (0x005e4a80 and 0x005e4a90), which
//! only read them.

use crate::biq::civilization::GameRace;
use civ3_base::F32;
use civ3_base::x86::{bit, divide_error};

use crate::biq::leader::LeaderInfo;
use crate::city::City;
use crate::map::Civ3World;
use crate::player::Leader;
use crate::player::player_economy::split_treasury;
use crate::player::player_queries::{array_at_mut, tech_mask};
use crate::player::player_techs::{leader_at, leader_tech};
use crate::state::{Cx, GameState, scenario};
use crate::tile::MapBuilding;
use crate::unit::Unit;

const NONE: u32 = 0xFFFF_FFFF;

// The game's flags of regicide and mass regicide (seven kings), of the
// flag games (a flag unit to keep) and of the victory point games (a
// victory location at the start).
const REGICIDE_GAMES: u32 = 0x1800;
const MASS_REGICIDE: u32 = 0x1000;
const FLAG_GAMES: u32 = 0x24000;
const VICTORY_POINT_GAMES: u32 = 0x22000;
const MASS_KINGS: i32 = 7;
const ONE_KING: i32 = 1;
// A LEAD record's difficulty that stands for the game's (a person's) or the
// RULE's default (an AI's).
const GAME_DIFFICULTY: i32 = -2;
// The rates a player starts with, in tenths: no luxury, half science and
// half tax.
const START_RATE: i32 = 5;
// The player's flags as it starts [guess: which bit].
const START_FLAGS: u32 = 4;
// The units by AI strategy that the start clears: the first 18 of saves
// before minor 1 and two more, not all 32.
const STRATEGIES_CLEARED: usize = 20;
// The record version that its record's write writes.
const RECORD_VERSION: i32 = Leader::CURRENT_RECORD_VERSION;
// The free techs of a civilization (GameRace::free_tech's slots).
const FREE_TECH_COUNT: i32 = 4;
// The deal every player starts with toward each other: its header for no
// more turns than the present, then one item of kind 0 [guess: peace].
const DEAL_HEADER_KIND: i32 = -1;
const DEAL_HEADER_TURNS: i32 = 0;
// The kept queue's orders, whose types the start clears.
const KEPT_ORDERS: usize = 9;

/// Whether the scenario has LEAD records that set up the players, as the
/// original tests it before each use of them.
fn has_leaders(gs: &GameState) -> bool {
	gs.scenario.leader_count > 0 && gs.scenario.first_human_player > -1
}

/// Its LEAD record by its id less one; a record the scenario lacks reads as
/// one of zeros: no civilization of its own, no start techs or units and
/// the first era.
fn leader(gs: &GameState, index: i32) -> Option<&LeaderInfo> {
	leader_at(gs, index)
}

fn id_of(gs: &GameState, player: i32) -> i32 {
	gs.players[player as usize].id
}

/// Whether it knows a tech, by the game's mask of those who know it; the
/// tech count, no tech, it does not, as the original's tests go.
fn knows(gs: &GameState, player: i32, tech: i32) -> bool {
	tech != gs.scenario.tech_count && tech_mask(gs, tech) & bit(id_of(gs, player)) != 0
}

fn give(cx: &mut Cx<'_>, player: i32, tech: i32) {
	Leader::tech_achieved(cx, player, tech, false, 1, false);
}

/// The unit type it starts with for `type`: the last of the types that
/// `type` upgrades to in turn that it can build, or `type` itself.
fn best_upgrade(gs: &GameState, player: i32, r#type: i32) -> i32 {
	let mut best = r#type;
	let mut next = scenario::unit_type(gs, r#type).upgrade_to;
	while next != -1 {
		if Leader::can_build_unit(gs, player, next, false) {
			best = next;
		}
		next = scenario::unit_type(gs, next).upgrade_to;
	}
	best
}

fn spawn(cx: &mut Cx<'_>, player: i32, r#type: i32, x: u32, y: u32) {
	Leader::spawn_unit(
		cx,
		player,
		r#type,
		x as i32,
		y as i32,
		NONE as i32,
		NONE as i32,
		0,
		0,
		NONE as i32,
	);
}

fn enter_eras(cx: &mut Cx<'_>, player: i32) {
	while Leader::tech_check_for_era_advancement(cx, player) {
		Leader::advance_era(cx, player, 1, 1);
	}
}

/// Its difficulty: a person's the game's, an AI's the RULE's default.
fn default_difficulty(gs: &GameState, player: i32) -> i32 {
	if gs.game.human_players & bit(id_of(gs, player)) != 0 {
		gs.game.difficulty
	} else {
		gs.scenario.rules.default_difficulty
	}
}

/// Its units, cities and colonies, each the list's object owned by it,
/// looked up again after each removal, which can change the list.
fn remove_holdings(cx: &mut Cx<'_>, player: i32) {
	let mut i = 0;
	while i <= cx.gs.unit_list.last {
		if let Some(u) = cx.gs.unit_list.object(i)
			&& cx.gs.units[u].owner == id_of(cx.gs, player)
		{
			Unit::kill(cx, u, 0, false, false, false, false, false, false);
		}
		i += 1;
	}
	let mut i = 0;
	while i <= cx.gs.city_list.last {
		if let Some(city) = cx.gs.city_list.object(i)
			&& i32::from(cx.gs.cities[city].owner) == id_of(cx.gs, player)
		{
			City::raze(cx, city, 0, false);
		}
		i += 1;
	}
	let mut i = 0;
	while i <= cx.gs.colony_list.last {
		if let Some(colony) = cx.gs.colony_list.object(i)
			&& i32::from(cx.gs.map_buildings[colony].owner()) == id_of(cx.gs, player)
		{
			MapBuilding::remove_colony(cx, colony, true);
		}
		i += 1;
	}
}

/// Its relations with player k: cleared, at war only between the
/// barbarians and the others, its deals with k (the list emptied as the
/// original inlines triple_list_clear) given the start's deal unless one of
/// the two is the barbarians or k is itself.
fn reset_relations(gs: &mut GameState, player: i32, k: i32) {
	let turn = gs.game.turn;
	let leader = &mut gs.players[player as usize];
	let q = k as u32 as usize;
	for r in 0..19 {
		leader.relations[q][r] = 0;
	}
	leader.contact_cooldown[q] = 0;
	leader.war_peace_cooldown[q] = 0;
	leader.demand_budget[q] = 0;
	leader.war_weariness_by_player[q] = 0;
	let id = leader.id;
	leader.at_war[q] = u8::from((id == 0 || k == 0) && k != id);
	leader.embassy[q] = 0;
	leader.spy[q] = 0;
	leader.spy_planting_failed[q] = 0;
	leader.intruder_threat[q] = 0;
	leader.gold_per_turn_paid[q] = 0;
	leader.contact[q] = 0;
	leader.treaties[q] = 0;
	leader.alliances[q] = 0;
	leader.embargoes[q] = 0;
	leader.active_deals[q].clear();
	leader.contact_waiting[q] = 0;
	leader.contact_kind[q] = -1;
	leader.deal_waiting[q] = 0;
	leader.deal_message[q] = -1;
	leader.deal_arg[q] = -1;
	leader.deal_from[q] = -1;
	leader.deal_no_audience[q] = 0;
	leader.deal_meeting[q] = 0;
	leader.deal_their_proposal[q] = 0;
	leader.hotseat_their_offers[q].clear();
	leader.hotseat_our_offers[q].clear();
	leader.hotseat_accepted[q] = 0;
	if leader.id != 0 && k != 0 && k != leader.id {
		// The header that 0x00500ec0 appends (a deal ending
		// deal_header_turns from now), as diplomacy's deals have it, counting
		// its one item.
		let list = &mut leader.active_deals[q];
		list.insert_at_end(
			DEAL_HEADER_KIND,
			0,
			(turn as u32).wrapping_add(DEAL_HEADER_TURNS as u32) as i32,
		);
		let tail = list.tail.expect("the deal's header just appended");
		list.nodes[tail].item[1] = 1;
		list.insert_at_end(0, 0, 0);
	}
}

impl Leader {
	/// A player's start (0x00567c80): its arrays freed, its fields reset,
	/// its units, cities and colonies removed, then, for a civilization
	/// (`race` not -1), its government, techs, treasury and first units.
	pub fn setup_player(cx: &mut Cx<'_>, player: i32, race: i32) {
		let player_index = player as usize;
		let player_data = &mut cx.gs.players[player_index];
		player_data.free_arrays();
		player_data.free_landmass_arrays();
		player_data.allocate_landmass_arrays(0);
		player_data.race = race;
		player_data.power_rank = 0;
		player_data.power = 0;
		for k in 0..4 {
			player_data.victory_points[k] = 0;
		}
		for k in 0..4 {
			player_data.victory_points_by_source[k] = 0;
		}
		player_data.capital_loss_turns = 0;
		player_data.capital_taker = -1;
		// Only the low word, as the original writes it.
		player_data.army_count = 0;
		Leader::move_capital_city(cx, player, None);
		let player_data = &mut cx.gs.players[player_index];
		player_data.culture.level = 0;
		player_data.culture.total = 0;
		player_data.culture.per_turn = 0;
		player_data.culture.owner = player_data.id;
		let id = player_data.id;
		player_data.espionage_record(0).owner = id;
		player_data.espionage_record(1).owner = id;
		player_data.mobilized = 0;
		player_data.tiles_discovered = 0;
		player_data.tech_acquired_pending = 0;
		player_data.tech_acquired_first_source.data_mut()[0] = 0;
		player_data.tech_acquired_second_source.data_mut()[0] = 0;
		player_data.acquired_tech = -1;
		player_data.research_goals.start = 0;
		player_data.research_goals.count = 0;
		player_data.research_goals.changed = 1;
		player_data.anarchy_turns = 0;

		// Its treasury, government and difficulty: its LEAD record's (by its
		// id less one, the barbarians aside), else the RULE's.
		let id = player_data.id;
		let lead = if id >= 0 { id - 1 } else { id };
		if id != 0 && has_leaders(cx.gs) && lead < cx.gs.scenario.leader_count {
			let cash = scenario::record(cx.gs.scenario.leaders.as_deref(), lead).start_cash;
			let player_data = &mut cx.gs.players[player_index];
			(player_data.gold_key, player_data.gold_rest) = split_treasury(cash);
			let government = scenario::record(cx.gs.scenario.leaders.as_deref(), lead).government;
			Leader::set_government_type(cx, player, government);
			let difficulty = scenario::record(cx.gs.scenario.leaders.as_deref(), lead).difficulty;
			cx.gs.players[player_index].difficulty = if difficulty == GAME_DIFFICULTY {
				default_difficulty(cx.gs, player)
			} else {
				difficulty
			};
		} else {
			let cash = cx.gs.scenario.rules.starting_treasury;
			let player_data = &mut cx.gs.players[player_index];
			(player_data.gold_key, player_data.gold_rest) = split_treasury(cash);
			let government = cx.gs.scenario.default_government;
			Leader::set_government_type(cx, player, government);
			cx.gs.players[player_index].difficulty = default_difficulty(cx.gs, player);
		}

		let player_data = &mut cx.gs.players[player_index];
		player_data.era = 0;
		if player_data.research != -1 {
			player_data.research = -1;
			player_data.research_bulbs = 0;
			player_data.research_turns = 0;
		}
		player_data.research_turns = 0;
		player_data.future_techs = 0;
		player_data.luxury_rate = 0;
		Leader::all_base_compute(cx.gs, player);
		cx.gs.players[player_index].science_rate = START_RATE;
		Leader::all_base_compute(cx.gs, player);
		cx.gs.players[player_index].tax_rate = START_RATE;
		Leader::all_base_compute(cx.gs, player);

		remove_holdings(cx, player);

		let player_data = &mut cx.gs.players[player_index];
		player_data.government_timer = 0;
		player_data.next_scientific_leader = 0;
		player_data.next_military_leader = 0;
		player_data.next_city_name = 0;
		player_data.golden_age_end = -1;
		player_data.flags = START_FLAGS;
		player_data.score = F32::new(0.0);
		player_data.barbarian_attack_reported.fill(0);
		for k in 0..STRATEGIES_CLEARED {
			player_data.units_by_strategy[k] = 0;
			player_data.units_in_production[k] = 0;
		}
		player_data.record_version = RECORD_VERSION;
		player_data.unit_count = 0;
		player_data.military_unit_count = 0;
		player_data.city_count = 0;
		player_data.cities_lost = 0;
		player_data.colony_count = 0;
		player_data.airbase_count = 0;
		player_data.radar_tower_count = 0;
		player_data.outpost_count = 0;
		player_data.tech_count = 0;
		player_data.password.data_mut()[0] = 0;
		for k in 0..Leader::COUNT as i32 {
			reset_relations(cx.gs, player, k);
		}
		let player_data = &mut cx.gs.players[player_index];
		for k in 0..KEPT_ORDERS {
			player_data.kept_queue[k].r#type = 0;
		}
		player_data.colour = 0;
		if race == -1 {
			player_data.custom_leader_name.data_mut()[0] = 0;
			player_data.custom_formal_name.data_mut()[0] = 0;
			player_data.custom_noun.data_mut()[0] = 0;
			player_data.custom_adjective.data_mut()[0] = 0;
			player_data.custom_leader_title.data_mut()[0] = 0;
			player_data.custom_gender = 0;
			player_data.custom_leader_marker = 1;
		}
		// The hash of its automatic improvements emptied: each bucket's value
		// 0 and its key -1.
		let hash = &mut player_data.hash;
		if let Some(buckets) = hash.buckets.as_mut() {
			hash.count = 0;
			for i in 0..hash.bucket_count {
				let bucket = &mut buckets[i as usize];
				bucket.value = 0;
				bucket.key = -1;
			}
		}

		// The rest is for a player in the game.
		if cx.gs.game.active_players & bit(id_of(cx.gs, player)) == 0 {
			return;
		}
		cx.gs.players[player_index].free_arrays();
		Leader::allocate_arrays(cx.gs, player);
		Leader::clear_arrays(cx.gs, player);
		Leader::clear_arrays(cx.gs, player);
		let landmasses = cx.gs.scenario.map.continent_count();
		let player_data = &mut cx.gs.players[player_index];
		player_data.free_landmass_arrays();
		player_data.allocate_landmass_arrays(landmasses);
		// The arrays are as many as the landmasses, or none where the heap
		// refused them.
		for i in 0..landmasses {
			let set = |array: &mut Option<Vec<i32>>, v: i32| {
				if let Some(at) = array_at_mut(array.as_deref_mut(), i) {
					*at = v;
				}
			};
			set(&mut player_data.landmass_flags, 0);
			set(&mut player_data.target_city_by_landmass, -1);
			set(&mut player_data.weakest_target_by_landmass, -1);
			set(&mut player_data.cities_on_landmass, 0);
			set(&mut player_data.exploration_flags, 0);
		}
		if player_data.id == 0 {
			return;
		}

		// Its techs: its LEAD record's where the record has a civilization of
		// its own, else its civilization's free techs; each it lacks of no
		// era (or era 0).
		let li = if player_data.id >= 0 {
			player_data.id - 1
		} else {
			player_data.id
		};
		let era_tech = |cx: &mut Cx<'_>, tech_id: i32| {
			if knows(cx.gs, player, tech_id) {
				return;
			}
			let era = scenario::tech(cx.gs, tech_id).era;
			if era == 0 || era == -1 {
				give(cx, player, tech_id);
			}
		};
		if has_leaders(cx.gs) && leader(cx.gs, li).is_some_and(|l| l.custom_civ_data != 0) {
			let mut j = 0;
			while let Some(l) = leader(cx.gs, li)
				&& j < l.start_tech_count
			{
				if let Some(t) = leader_tech(l, j)
					&& t != -1
				{
					era_tech(cx, t);
				}
				j += 1;
			}
		} else {
			for k in 0..FREE_TECH_COUNT {
				let race = cx.gs.players[player_index].race;
				let t = scenario::civilization(cx.gs, race).free_tech(k);
				if t > -1 {
					era_tech(cx, t);
				}
			}
		}

		// Its start location, by the tile's index (its low word), as the
		// original divides it.
		let map = &cx.gs.scenario.map;
		let id = id_of(cx.gs, player);
		let index = (map.start_locations[id as usize] as u32 & 0xffff) as i32;
		let half = map.width >> 1;
		if half == 0 {
			divide_error("Leader::setup_player");
		}
		let y_row = index / half;
		let x = ((y_row & 1) as u32).wrapping_add(((index % half) as u32).wrapping_mul(2)) & 0xffff;
		let y = y_row as u32 & 0xffff;

		// Its first units: the LEAD record's, each type the best it can build
		// of those it upgrades to, else the RULE's two.
		if has_leaders(cx.gs) {
			let mut j = 0;
			while let Some(l) = leader(cx.gs, li)
				&& j < l.start_unit_count
			{
				let mut n = 0;
				while let Some(l) = leader(cx.gs, li)
					&& let Some(unit) = l.start_units.as_deref().and_then(|u| u.get(j as usize))
					&& n < unit.count
				{
					let r#type = unit.unit_type;
					let best = best_upgrade(cx.gs, player, r#type);
					spawn(cx, player, best, x, y);
					n += 1;
				}
				j += 1;
			}
		} else {
			let first = cx.gs.scenario.rules.start_unit_1;
			spawn(cx, player, first, x, y);
			let second = cx.gs.scenario.rules.start_unit_2;
			spawn(cx, player, second, x, y);
		}
		let flags = cx.gs.game.flags;
		if flags & REGICIDE_GAMES != 0 && cx.gs.scenario.game_setup.auto_place_kings != 0 {
			let kings = if flags & MASS_REGICIDE != 0 {
				MASS_KINGS
			} else {
				ONE_KING
			};
			for _ in 0..kings {
				let race = cx.gs.players[player_index].race;
				let king = scenario::civilization(cx.gs, race).king_unit;
				spawn(cx, player, king, x, y);
			}
		}
		if flags & FLAG_GAMES != 0 && cx.gs.scenario.game_setup.place_captured_units != 0 {
			let flag = cx.gs.scenario.rules.flag_unit;
			spawn(cx, player, flag, x, y);
		}
		if flags & VICTORY_POINT_GAMES != 0
			&& cx.gs.scenario.game_setup.auto_place_victory_locations != 0
		{
			Civ3World::init_victory_location(cx.gs, x as i32, y as i32, NONE as i32);
		}
		let race = cx.gs.players[player_index].race;
		if scenario::civilization(cx.gs, race).has_civ_bonus(GameRace::EXPANSIONIST) {
			let scout = cx.gs.scenario.rules.scout_unit;
			if scout >= 0 {
				let best = best_upgrade(cx.gs, player, scout);
				spawn(cx, player, best, x, y);
			}
		}
		if id_of(cx.gs, player) == cx.ui.screen_player() {
			cx.ui.center_on(cx.gs, cx.es, x as i32, y as i32, 0, false);
		}
		enter_eras(cx, player);

		// The techs of the eras before its LEAD record's initial era, then the
		// eras they open.
		if has_leaders(cx.gs) {
			for tech_id in 0..cx.gs.scenario.tech_count {
				let era = scenario::tech(cx.gs, tech_id).era;
				if era == -1 || knows(cx.gs, player, tech_id) {
					continue;
				}
				if era < leader(cx.gs, li).map_or(0, |l| l.initial_era) {
					give(cx, player, tech_id);
				}
			}
			enter_eras(cx, player);
		}
		let id = id_of(cx.gs, player);
		if id != 0 && has_leaders(cx.gs) && li < cx.gs.scenario.leader_count {
			cx.gs.players[player_index].anarchy_turns = 0;
			let government = scenario::record(cx.gs.scenario.leaders.as_deref(), li).government;
			Leader::set_government_type(cx, player, government);
		}
	}
}
