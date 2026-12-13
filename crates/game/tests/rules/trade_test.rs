//! Trade routes and imports, attitudes, research costs, deals, embargoes,
//! the hotseat trade table, peace, embassies, treaty values and
//! espionage.

use civ3_game::espionage::mission;
use civ3_game::interface::Interface;
use civ3_game::map::map::city_at;
use civ3_game::player::Espionage;
use civ3_game::player::{Leader, OfferList, OfferNodeRef};
use civ3_game::state::map::tile_at;
use civ3_game::state::{GameState, find_city, scenario};

use crate::harness::{Harness, Record, RuleEdits, TestEntry, rule_test};

const SEED: u32 = 0x2468_ace1;

fn in_game(gs: &GameState, i: i32) -> bool {
	gs.game.active_players & (1u32 << i) != 0
}

fn knows(gs: &GameState, p: i32, other: i32) -> bool {
	gs.players[p as usize].contact[other as usize] & Leader::HAS_CONTACT != 0
}

fn test_trade_routes(h: &mut Harness) {
	h.load_save("saves/iroquois_growth_limit.SAV");
	// The scenario has live connections and a recently agreed Dyes deal.
	// Query the saved capital network with the two wartime rules in
	// player_trade_route_to. Compare offered resources with and without the
	// spare-only constraint in player_can_import_from.
	for other in 2..Leader::COUNT as i32 {
		if !in_game(&h.gs, other) {
			continue;
		}
		let name = format!("player_{other}");
		h.set_game_rng(SEED);
		let peace_route = Leader::can_trade_with(&mut h.gs, 1, other, true);
		let route = Leader::can_trade_with(&mut h.gs, 1, other, false);
		let rec = Record::new()
			.add("peace_route", peace_route)
			.add("route", route)
			.hex("rng", h.game_rng());
		h.check(&name, rec);
		if !peace_route {
			continue;
		}
		for good in 0..h.gs.scenario.resource_count {
			let resource = scenario::resource(&h.gs, good);
			if !resource.is_strategic() && !resource.is_luxury() {
				continue;
			}
			let available =
				Leader::can_import_resource_from(&h.gs, 1, other, good, false, true, true);
			let spare = Leader::can_import_resource_from(&h.gs, 1, other, good, true, true, true);
			let rec = Record::new()
				.add("available", available)
				.add("spare", spare)
				.hex("rng", h.game_rng());
			h.check_in(
				"player_can_import_from",
				"0x0055ec40",
				format!("{name}_resource_{good}"),
				rec,
			);
		}
	}
}

fn test_diplomatic_attitude(h: &mut Harness) {
	h.load_save("saves/iroquois_democracy_war_weary.SAV");
	h.set_game_rng(SEED);
	let weariness = Leader::average_at_war_counter(&mut h.gs, 1);
	let rec = Record::new()
		.add("weariness", weariness)
		.hex("rng", h.game_rng());
	h.check_in(
		"player_war_weariness",
		"0x005007b0",
		"democracy_at_war",
		rec,
	);
	for other in 2..Leader::COUNT as i32 {
		if !in_game(&h.gs, other) || !knows(&h.gs, 1, other) {
			continue;
		}
		h.set_game_rng(SEED);
		let attitude = Leader::ai_anger_at(&mut h.gs, 1, other, false);
		let alone = Leader::ai_anger_at(&mut h.gs, 1, other, true);
		let rec = Record::new()
			.add("attitude", attitude)
			.add("relative_attitude", alone)
			.hex("rng", h.game_rng());
		h.check(format!("player_{other}"), rec);
	}
}

fn test_research_costs(h: &mut Harness) {
	h.load_save("saves/iroquois_democracy_research.SAV");
	let research = h.gs.players[1].research;
	h.require(research >= 0, "Saved player is researching Democracy");
	// The active technology distinguishes remaining bulbs from full cost.
	// The tech tree supplies real prerequisites and eras for can_research.
	for tech in 0..h.gs.scenario.tech_count {
		h.set_game_rng(SEED);
		let allowed = Leader::tech_available(&h.gs, 1, tech);
		let cost = Leader::tech_cost(&mut h.gs, 1, tech, false);
		let full = Leader::tech_cost(&mut h.gs, 1, tech, true);
		let rec = Record::new()
			.add("allowed", allowed)
			.add("cost", cost)
			.add("full_cost", full)
			.hex("rng", h.game_rng());
		h.check(format!("tech_{tech}"), rec);
	}
	let remaining = Leader::tech_turns_left(&mut h.gs, 1, research, true);
	let total = Leader::tech_turns_left(&mut h.gs, 1, research, false);
	let rec = Record::new()
		.add("remaining", remaining)
		.add("total", total)
		.hex("rng", h.game_rng());
	h.check_in(
		"player_research_turns",
		"0x00566140",
		"current_technology",
		rec,
	);
}

fn test_gold_deals(h: &mut Harness) {
	h.load_save("saves/xerxes_rich_rivals_tribute.SAV");
	let mut giver = -1;
	for i in 2..Leader::COUNT as i32 {
		let gs = &*h.gs;
		if !in_game(gs, i)
			|| !knows(gs, 1, i)
			|| gs.players[1].at_war[i as usize] != 0
			|| gs.players[i as usize].treasury() < 10
		{
			continue;
		}
		giver = i;
		break;
	}
	h.require(giver >= 0, "A known, solvent rival is at peace");
	let mine = h.gs.players[1].treasury();
	let theirs = h.gs.players[giver as usize].treasury();
	let tribute = Leader::payment_to_other_civs(&mut h.gs, giver);
	h.set_game_rng(SEED);
	// Trade's item_gold value is 7, with 1 for a lump sum and 0 for gold
	// per turn (`civ3_game::diplomacy::diplomacy_deals`,
	// leader_start_deal).
	Leader::start_deal(&mut h.cx(), 1, giver, 7, 1, 10);
	let rec = Record::new()
		.add("received", h.gs.players[1].treasury() - mine)
		.add("paid", theirs - h.gs.players[giver as usize].treasury())
		.hex("rng", h.game_rng());
	h.check("lump_sum", rec);
	h.set_game_rng(SEED);
	Leader::start_deal(&mut h.cx(), 1, giver, 7, 0, 2);
	let scheduled = Leader::payment_to_other_civs(&mut h.gs, giver) - tribute;
	let rec = Record::new()
		.add("treasury", h.gs.players[1].treasury() - mine)
		.add("scheduled", scheduled)
		.hex("rng", h.game_rng());
	h.check("gold_per_turn", rec);
	Leader::stop_deal(&mut h.cx(), 1, giver, 7, 0, 2);
	let scheduled = Leader::payment_to_other_civs(&mut h.gs, giver) - tribute;
	let rec = Record::new()
		.add("treasury", h.gs.players[1].treasury() - mine)
		.add("scheduled", scheduled)
		.hex("rng", h.game_rng());
	h.check_in(
		"leader_stop_deal",
		"0x005035b0",
		"gold_per_turn_expired",
		rec,
	);
}

fn test_trade_embargo(h: &mut Harness) {
	h.load_save("saves/benchmark_civ3complete.SAV");
	const FIRST: i32 = 5;
	const PARTNER: i32 = 7;
	const ENEMY: i32 = 2;
	const PLAYERS: u32 = (1 << FIRST) | (1 << PARTNER) | (1 << ENEMY);
	let game = &h.gs.game;
	h.require(
		game.active_players & PLAYERS == PLAYERS && game.human_players & PLAYERS == 0,
		"The three saved civilizations are AI players",
	);
	let gs = &*h.gs;
	let (importer, ally) = (&gs.players[FIRST as usize], &gs.players[PARTNER as usize]);
	h.require(
		importer.at_war[PARTNER as usize] == 0
			&& ally.contact[ENEMY as usize] & Leader::HAS_CONTACT != 0
			&& ally.embargoes[ENEMY as usize] == 0
			&& Leader::can_sign_trade_embargo(gs, FIRST, PARTNER, ENEMY, false),
		"The original permits the two partners to agree an embargo",
	);
	let out = Leader::can_trade_with(&mut h.gs, FIRST, ENEMY, true);
	let back = Leader::can_trade_with(&mut h.gs, ENEMY, FIRST, true);
	h.require(out && back, "The saved route is open in both directions");
	// The original applies one Trade Embargo item for each partner
	// (0x00502d90) and clears it at expiry (0x005035b0).
	const EMBARGO: i32 = 2;
	let record = |h: &mut Harness, name: &str| {
		let gs = &*h.gs;
		let importer_signed =
			gs.players[FIRST as usize].embargoes[ENEMY as usize] & (1 << PARTNER) != 0;
		let partner_signed =
			gs.players[PARTNER as usize].embargoes[ENEMY as usize] & (1 << FIRST) != 0;
		let route_out = Leader::can_trade_with(&mut h.gs, FIRST, ENEMY, true);
		let route_in = Leader::can_trade_with(&mut h.gs, ENEMY, FIRST, true);
		let rec = Record::new()
			.add("importer", FIRST)
			.add("partner", PARTNER)
			.add("target", ENEMY)
			.add("importer_signed", importer_signed)
			.add("partner_signed", partner_signed)
			.add("route_out", route_out)
			.add("route_in", route_in)
			.hex("rng", h.game_rng())
			.hex("crt_rng", h.crt_rng());
		h.check(name, rec);
	};
	h.set_game_rng(SEED);
	h.set_crt_rng(SEED);
	record(h, "open_trade_route");
	Leader::start_deal(&mut h.cx(), FIRST, PARTNER, EMBARGO, ENEMY, 0);
	Leader::start_deal(&mut h.cx(), PARTNER, FIRST, EMBARGO, ENEMY, 0);
	record(h, "embargo_closes_both_routes");
	Leader::stop_deal(&mut h.cx(), FIRST, PARTNER, EMBARGO, ENEMY, 0);
	Leader::stop_deal(&mut h.cx(), PARTNER, FIRST, EMBARGO, ENEMY, 0);
	record(h, "expiry_restores_both_routes");
}

fn item_is(list: &OfferList, node: Option<OfferNodeRef>, kind: i32, sub: i32, amount: i32) -> bool {
	node.is_some_and(|n| list.nodes[n].item == [kind, sub, amount])
}

fn test_hotseat_trade_table(h: &mut Harness) {
	h.load_save("saves/hotseat_vikings_3400bc.SAV");
	let me = h.ui.screen_player();
	let game = &h.gs.game;
	h.require(
		game.is_offline_mp != 0 && (me == 1 || me == 2) && game.human_players & 6 == 6,
		"India and the Vikings are the two hotseat players",
	);
	let other = 3 - me;
	let mine = &h.gs.players[me as usize];
	h.require(
		mine.contact[other as usize] & Leader::HAS_CONTACT != 0
			&& mine.gold_key + mine.gold_rest > 0,
		"The current player knows the other and can offer a gold piece",
	);
	if h.gs.players[me as usize].at_war[other as usize] != 0 {
		Leader::make_peace(&mut h.cx(), me, other);
	}
	// The science advisor's debug command can grant the advance
	// (0x00561860). The embassy operation establishes both sides (0x00526870).
	const PASSAGE_FLAG: u32 = 0x200;
	let gs = &*h.gs;
	let technology = (0..gs.scenario.tech_count)
		.find(|&t| scenario::tech(gs, t).flags & PASSAGE_FLAG != 0)
		.unwrap_or(gs.scenario.tech_count);
	h.require(
		technology < h.gs.scenario.tech_count,
		"The stock rules include a technology for passage",
	);
	if !Leader::has_tech(&h.gs, me, technology) {
		Leader::tech_achieved(&mut h.cx(), me, technology, false, 1, true);
	}
	if h.gs.players[me as usize].embassy[other as usize] == 0 {
		let made = Leader::establish_embassy(&mut h.cx(), me, other);
		h.require(made, "The rival capital exists");
	}
	if h.gs.players[other as usize].embassy[me as usize] == 0 {
		let made = Leader::establish_embassy(&mut h.cx(), other, me);
		h.require(made, "The active capital exists");
	}
	h.require(
		Leader::can_sign_right_of_passage_treaty(&h.gs, me, other),
		"Right of passage is available at the table",
	);

	let accepted =
		|gs: &GameState, a: i32, b: i32| gs.players[a as usize].hotseat_accepted[b as usize] != 0;
	let gs = &*h.gs;
	h.require(
		gs.players[me as usize].hotseat_their_offers[other as usize].count == 0
			&& gs.players[other as usize].hotseat_their_offers[me as usize].count == 0
			&& !accepted(gs, me, other)
			&& !accepted(gs, other, me),
		"The previously accepted deal has cleared both tables",
	);
	const GOLD: i32 = 7;
	const LUMP_SUM: i32 = 1;
	const TREATY: i32 = 0;
	const PASSAGE: i32 = 2;
	// 0x005098ff appends the gold. At 0x0050901a and 0x0050904f
	// the right of passage goes first on both sides and clears acceptance.
	Leader::add_offer_to_end(&mut h.cx(), me, GOLD, LUMP_SUM, 1, other);
	h.gs.players[me as usize].toggle_hotseat_accepted(other);
	h.require(
		accepted(&h.gs, me, other) && !accepted(&h.gs, other, me),
		"Only the active player has accepted",
	);
	Leader::add_offer_to_beginning(&mut h.cx(), me, TREATY, PASSAGE, 0, other);
	Leader::add_offer_to_beginning(&mut h.cx(), other, TREATY, PASSAGE, 0, me);
	let gs = &*h.gs;
	let ours = &gs.players[me as usize].hotseat_their_offers[other as usize];
	let opponent = &gs.players[other as usize].hotseat_their_offers[me as usize];
	let rec = Record::new()
		.add("mine", ours.count)
		.add("theirs", opponent.count)
		.add(
			"starts_with_passage",
			item_is(ours, ours.head, TREATY, PASSAGE, 0),
		)
		.add(
			"ends_with_cash",
			item_is(ours, ours.tail, GOLD, LUMP_SUM, 1),
		)
		.add(
			"reciprocal_passage",
			item_is(opponent, opponent.head, TREATY, PASSAGE, 0),
		)
		.add(
			"acceptance_cleared",
			!accepted(gs, me, other) && !accepted(gs, other, me),
		);
	h.check("passage_precedes_cash_on_the_table", rec);

	// The original click withdraws both treaty items at 0x0050a95c
	// and 0x0050a999. The gold stays in the offer.
	h.gs.players[me as usize].toggle_hotseat_accepted(other);
	Leader::hotseat_withdraw(&mut h.cx(), me, TREATY, PASSAGE, 0, other);
	Leader::hotseat_withdraw(&mut h.cx(), other, TREATY, PASSAGE, 0, me);
	let gs = &*h.gs;
	let ours = &gs.players[me as usize].hotseat_their_offers[other as usize];
	let opponent = &gs.players[other as usize].hotseat_their_offers[me as usize];
	let remaining = ours.head;
	let cash_only = item_is(ours, remaining, GOLD, LUMP_SUM, 1)
		&& remaining == ours.tail
		&& remaining.is_some_and(|n| ours.nodes[n].next.is_none() && ours.nodes[n].prev.is_none());
	let rec = Record::new()
		.add("mine", ours.count)
		.add("theirs", opponent.count)
		.add("cash_only", cash_only)
		.add(
			"other_empty",
			opponent.head.is_none() && opponent.tail.is_none(),
		)
		.add(
			"acceptance_cleared",
			!accepted(gs, me, other) && !accepted(gs, other, me),
		);
	h.check_in(
		"player_hotseat_withdraw",
		"0x0056b390",
		"withdrawing_passage_keeps_cash",
		rec,
	);
}

fn test_peace(h: &mut Harness) {
	h.load_save("saves/iroquois_democracy_war_weary.SAV");
	h.require(
		h.gs.players[1].at_war[4] != 0 && h.gs.players[4].at_war[1] != 0,
		"Egypt and the Iroquois are at war",
	);
	h.set_game_rng(SEED);
	let price = Leader::ai_peace_treaty_value(&mut h.gs, 1, 4);
	Leader::make_peace(&mut h.cx(), 1, 4);
	// Peace clears the war in both directions and adjusts aggression
	// (`civ3_game::diplomacy::diplomacy_war`, player_make_peace).
	let rec = Record::new()
		.add("price", price)
		.add("our_war", h.gs.players[1].at_war[4])
		.add("their_war", h.gs.players[4].at_war[1])
		.add(
			"aggression",
			h.gs.players[1].relations[4][Leader::AGGRESSION as usize],
		)
		.hex("rng", h.game_rng());
	h.check("war_to_peace", rec);
}

fn test_embassy(h: &mut Harness) {
	h.load_save("saves/xerxes_espionage.SAV");
	for i in 2..Leader::COUNT as i32 {
		let gs = &*h.gs;
		let p = &gs.players[1];
		if !in_game(gs, i)
			|| !knows(gs, 1, i)
			|| p.embassy[i as usize] != 0
			|| p.at_war[i as usize] != 0
		{
			continue;
		}
		let Some(capital) = find_city(gs, gs.players[i as usize].capital) else {
			continue;
		};
		let c = &gs.cities[capital];
		let tile = tile_at(gs, i32::from(c.x), i32::from(c.y));
		h.set_game_rng(SEED);
		let established = Leader::establish_embassy(&mut h.cx(), 1, i);
		// The embassy reveals the rival capital
		// (`civ3_game::diplomacy::espionage_outcomes`).
		let rec = Record::new()
			.add("rival", i)
			.add("established", established)
			.add("embassy", h.gs.players[1].embassy[i as usize])
			.add(
				"explored_capital",
				h.gs.tiles[tile].explored & (1 << 1) != 0,
			)
			.hex("rng", h.game_rng());
		h.check("known_rival", rec);
		return;
	}
	h.require(false, "A known rival is eligible for an embassy");
}

fn test_treaty_values(h: &mut Harness) {
	h.load_save("saves/benchmark_civ3complete.SAV");
	let mut rivals = 0;
	for id in 2..Leader::COUNT as i32 {
		let gs = &*h.gs;
		if !in_game(gs, id) || !knows(gs, 1, id) || gs.players[1].at_war[id as usize] != 0 {
			continue;
		}
		let (persia, rival) = (gs.players[1].id, gs.players[id as usize].id);
		// The original pact and passage valuations use a third party's
		// regard for a human and attitude toward the partner for an AI
		// (`civ3_game::diplomacy::diplomacy_value`, leader_ai_mutual_protection_pact_value and
		// leader_ai_right_of_passage_value).
		h.set_game_rng(SEED);
		let human_pact = Leader::ai_mutual_protection_pact_value(&mut h.gs, 1, rival);
		let ai_pact = Leader::ai_mutual_protection_pact_value(&mut h.gs, id, persia);
		let human_passage = Leader::ai_right_of_passage_value(&mut h.gs, 1, rival);
		let ai_passage = Leader::ai_right_of_passage_value(&mut h.gs, id, persia);
		let rec = Record::new()
			.add("human_pact", human_pact)
			.add("ai_pact", ai_pact)
			.add("human_passage", human_passage)
			.add("ai_passage", ai_passage)
			.hex("rng", h.game_rng());
		h.check(format!("rival_{id}"), rec);
		rivals += 1;
	}
	h.require(rivals > 1, "Several known rivals are at peace with Persia");
}

fn test_espionage_prices(h: &mut Harness) {
	h.load_save("saves/xerxes_espionage.SAV");
	let gs = &*h.gs;
	let target = find_city(gs, gs.players[8].capital);
	let persia = &gs.players[1];
	h.require(
		target.is_some()
			&& persia.city_count > 0
			&& persia.culture.total > 0
			&& persia.treasury() > 0,
		"Both countries can take part in espionage",
	);
	let target_id = h.gs.cities[target.unwrap()].id;
	let japan = h.gs.players[8].id;
	// Each ESPN mission has a separate base price and uses the target
	// city's distance, size, and nationality discounts (00523e40).
	for m in mission::ESTABLISH_EMBASSY..=mission::EXPOSE_SPY {
		h.set_game_rng(SEED);
		let cost = Espionage::mission_cost(&mut h.gs, 1, 0, m, target_id);
		let diplomat_can = Espionage::can_perform_mission(&h.gs, 1, 0, m, japan);
		let spy_can = Espionage::can_perform_mission(&h.gs, 1, 1, m, japan);
		let rec = Record::new()
			.add("cost", cost)
			.add("diplomat_can", diplomat_can)
			.add("spy_can", spy_can)
			.hex("rng", h.game_rng());
		h.check(format!("japan_mission_{m}"), rec);
	}
}

const SPIES_CAUGHT: usize = 4;

fn test_planting_spies(h: &mut Harness) {
	// Planting uses a single chance draw at 0x00527870. Seeds 0 and 72
	// give 0 and 99 for the first draw with limit 100 (random_int).
	for (name, random_state, funded) in [
		("unaffordable", 0u32, false),
		("planted", 0, true),
		("caught", 72, true),
	] {
		h.load_save("saves/xerxes_rich_rivals_spies.SAV");
		let gs = &*h.gs;
		let game = &gs.game;
		let mut found = None;
		'actors: for i in 2..Leader::COUNT as i32 {
			if game.active_players & (1 << i) == 0 || game.human_players & (1 << i) != 0 {
				continue;
			}
			if Espionage::is_available(gs, i, 1) == 0 {
				continue;
			}
			let candidate = &gs.players[i as usize];
			for j in 2..Leader::COUNT as i32 {
				if j == i
					|| game.active_players & (1 << j) == 0
					|| game.human_players & (1 << j) != 0
				{
					continue;
				}
				if candidate.contact[j as usize] & Leader::HAS_CONTACT == 0
					|| candidate.spy[j as usize] != 0
					|| candidate.spy_planting_failed[j as usize] != 0
				{
					continue;
				}
				let target = &gs.players[j as usize];
				if target.capital == -1
					|| scenario::government(gs, target.government).immune_to == mission::PLANT_SPY
				{
					continue;
				}
				found = Some((i, j));
				break 'actors;
			}
		}
		h.require(
			found.is_some(),
			"An AI spy can plant in a known rival's capital",
		);
		let (actor, victim) = found.unwrap();
		let victim_capital = h.gs.players[victim as usize].capital;
		let cost = Espionage::mission_cost(&mut h.gs, actor, 1, mission::PLANT_SPY, victim_capital);
		h.require(cost > 0, "The mission has a positive price");
		let (actor_id, victim_id) = (
			h.gs.players[actor as usize].id,
			h.gs.players[victim as usize].id,
		);
		// start_mission_plant_mole (0x005252f0) prepares the capital's mission;
		// continue_mission pays its cost before the chance roll (0x005266a0).
		let attempt = |h: &mut Harness, name: &str, state: u32, gold: i32| {
			h.gs.players[actor as usize].set_treasury(gold);
			let caught_before =
				h.gs.players[victim as usize].relations[actor_id as usize][SPIES_CAUGHT];
			h.set_game_rng(state);
			h.set_crt_rng(state);
			let started = Espionage::start_mission_plant_mole(&mut h.cx(), actor, 1, victim_id);
			let chance = h.gs.players[actor as usize].espionage_record(1).chance;
			let rec = Record::new()
				.add("actor", actor_id as u32)
				.add("victim", victim_id as u32)
				.add("chance", chance)
				.add("started", started)
				.add("spent", gold - h.gs.players[actor as usize].treasury())
				.add("spy", h.gs.players[actor as usize].spy[victim_id as usize])
				.add(
					"caught",
					h.gs.players[victim as usize].relations[actor_id as usize][SPIES_CAUGHT]
						- caught_before,
				)
				.hex("rng", h.game_rng())
				.hex("crt_rng", h.crt_rng());
			h.check(name, rec);
		};
		attempt(h, name, random_state, if funded { cost } else { cost - 1 });
		if random_state == 72 {
			attempt(h, "retry_after_capture", 0, cost);
		}
	}
}

fn test_sabotage_production(h: &mut Harness) {
	let m = mission::SABOTAGE_PRODUCTION;
	// random_int's first two draws in 100 are (0, 65), (9, 4)
	// and (99, 13). Sabotage's exposure threshold is 20, and only
	// succeeding at the mission uses the second draw (0x005283e0).
	for (name, random_state) in [
		("undetected", 0u32),
		("caught_after_success", 43),
		("caught_on_failure", 72),
	] {
		h.load_save("saves/xerxes_rich_rivals_spies.SAV");
		const ACTOR_ID: u32 = 7;
		const VICTIM_ID: u32 = 4;
		let (actor, victim) = (ACTOR_ID as i32, VICTIM_ID as i32);
		let gs = &*h.gs;
		h.require(
			gs.game.human_players & ((1 << ACTOR_ID) | (1 << VICTIM_ID)) == 0
				&& knows(gs, actor, victim),
			"Greece knows the AI rival",
		);
		h.require(
			Espionage::is_available(&h.gs, actor, 1) != 0,
			"Greece has an Intelligence Agency",
		);
		let immunity =
			scenario::government(&h.gs, h.gs.players[victim as usize].government).immune_to;
		h.require(immunity != m, "The rival is susceptible to sabotage");
		if h.gs.players[actor as usize].spy[victim as usize] == 0 {
			h.require(
				h.gs.players[actor as usize].spy_planting_failed[victim as usize] == 0
					&& immunity != mission::PLANT_SPY,
				"Greece can plant a spy in the rival's capital",
			);
			h.set_game_rng(0);
			Espionage::start_mission_plant_mole(&mut h.cx(), actor, 1, victim);
		}
		h.require(
			Espionage::can_perform_mission(&h.gs, actor, 1, m, victim),
			"The planted spy can sabotage production",
		);
		// The normal AI mission selects the city itself (0x0044a800).
		let target = Leader::ai_pick_city_to_sabotage_production(&mut h.gs, victim);
		let city = find_city(&h.gs, target);
		h.require(
			city.is_some_and(|c| h.gs.cities[c].shields > 1),
			"The chosen city has stored production",
		);
		let city = city.unwrap();
		let gold = h.gs.players[actor as usize].treasury();
		let shields = h.gs.cities[city].shields;
		let caught = h.gs.players[victim as usize].relations[actor as usize][SPIES_CAUGHT];
		h.set_game_rng(random_state);
		h.set_crt_rng(random_state);
		let started =
			Espionage::start_mission_sabotage_production(&mut h.cx(), actor, 1, victim, None);
		h.require(
			started && h.gs.players[actor as usize].treasury() < gold,
			"The AI spy starts and pays for sabotage",
		);
		let chance = h.gs.players[actor as usize].espionage_record(1).chance;
		let gs = &*h.gs;
		let rec = Record::new()
			.add("actor", ACTOR_ID)
			.add("victim", VICTIM_ID)
			.add("city", gs.cities[city].id)
			.add("chance", chance)
			.add("spent", gold - gs.players[actor as usize].treasury())
			.add("lost_shields", shields - gs.cities[city].shields)
			.add(
				"caught",
				gs.players[victim as usize].relations[actor as usize][SPIES_CAUGHT] - caught,
			)
			.add("spy", gs.players[actor as usize].spy[victim as usize])
			.hex("rng", h.game_rng())
			.hex("crt_rng", h.crt_rng());
		h.check(name, rec);
	}
}

fn test_propaganda_outcomes(h: &mut Harness) {
	let m = mission::PROPAGANDA;
	const GREECE: i32 = 7;
	const RIVAL: i32 = 4;
	for advertised_chance in [0, 100] {
		h.load_save("saves/xerxes_rich_rivals_spies.SAV");
		// This variant leaves the rival's government vulnerable to spies.
		// GOVT reads the selected immune mission at 0x005e3e80, including
		// the default -1 that disables immunity.
		let rules = RuleEdits::new(h);
		let government = h.gs.players[RIVAL as usize].government;
		rules.set(
			h,
			move |gs| {
				&mut gs.scenario.governments.as_mut().unwrap()[government as u32 as usize].immune_to
			},
			-1,
		);
		h.require(
			h.gs.game.human_players & ((1 << GREECE) | (1 << RIVAL)) == 0
				&& Espionage::is_available(&h.gs, GREECE, 1) != 0,
			"The AI spy can use propaganda against this rival",
		);
		if h.gs.players[GREECE as usize].spy[RIVAL as usize] == 0 {
			h.require(
				h.gs.players[GREECE as usize].spy_planting_failed[RIVAL as usize] == 0,
				"Greece can plant a spy in the rival's capital",
			);
			h.set_game_rng(0);
			Espionage::start_mission_plant_mole(&mut h.cx(), GREECE, 1, RIVAL);
		}
		h.require(
			Espionage::can_perform_mission(&h.gs, GREECE, 1, m, RIVAL),
			"Greece has planted its spy",
		);
		let selected = Leader::ai_pick_city_to_initiate_propaganda(&mut h.gs, GREECE, RIVAL);
		let city = find_city(&h.gs, selected);
		h.require(
			city.is_some_and(|c| i32::from(h.gs.cities[c].owner) == RIVAL),
			"The original target scorer chooses a rival city",
		);
		let city = city.unwrap();
		// BIQ CULT loads a propaganda percentage for each culture opinion
		// (0x005e1180), which the original mission reads at 0x00525920.
		for i in 0..h.gs.scenario.culture_count {
			rules.set(
				h,
				move |gs| {
					&mut gs.scenario.cultures.as_mut().unwrap()[i as u32 as usize].propaganda_chance
				},
				advertised_chance,
			);
		}

		let gold = |gs: &GameState| {
			i64::from(gs.players[GREECE as usize].gold_key)
				+ i64::from(gs.players[GREECE as usize].gold_rest)
		};
		let before = gold(&h.gs);
		let c = &h.gs.cities[city];
		let (x, y) = (i32::from(c.x), i32::from(c.y));
		let population = c.population.size;
		let unhappiness = c.propaganda_unhappy;
		h.set_game_rng(0);
		h.set_crt_rng(0x7fed_cba9);
		let started =
			Espionage::start_mission_initiate_propaganda(&mut h.cx(), GREECE, 1, RIVAL, None);
		h.require(
			started && gold(&h.gs) < before,
			"The original mission started and charged the treasury",
		);
		let result = city_at(&h.gs, x, y);
		h.require(
			result.is_some(),
			"The mission leaves a city at the chosen site",
		);
		let result = result.unwrap();
		let chance = h.gs.players[GREECE as usize].espionage_record(1).chance;
		let gs = &*h.gs;
		let rec = Record::new()
			.add("city", selected)
			.add("before_population", population)
			.add("paid", before - gold(gs))
			.add("chance", chance)
			.add("owner", gs.cities[result].owner)
			.add(
				"unhappiness_added",
				gs.cities[result].propaganda_unhappy - unhappiness,
			)
			.add("has_spy", gs.players[GREECE as usize].spy[RIVAL as usize])
			.hex("rng", h.game_rng())
			.hex("crt_rng", h.crt_rng());
		h.check(
			if advertised_chance == 0 {
				"low_chance"
			} else {
				"high_chance"
			},
			rec,
		);
		rules.restore(h);
	}
}

pub const TESTS: &[TestEntry] = &[
	rule_test!(
		"trade",
		"espionage_spread_propaganda",
		"0x00527fc0",
		test_propaganda_outcomes
	),
	rule_test!(
		"trade",
		"espionage_sabotage_production",
		"0x005283e0",
		test_sabotage_production
	),
	rule_test!(
		"trade",
		"espionage_plant_spy",
		"0x00527870",
		test_planting_spies
	),
	rule_test!(
		"trade",
		"espionage_cost",
		"0x00523e40",
		test_espionage_prices
	),
	rule_test!(
		"trade",
		"leader_ai_mutual_protection_pact_value",
		"0x00438650",
		test_treaty_values
	),
	rule_test!("trade", "leader_start_deal", "0x00502d90", test_gold_deals),
	rule_test!("trade", "player_make_peace", "0x005025b0", test_peace),
	rule_test!(
		"trade",
		"player_establish_embassy",
		"0x0056b7d0",
		test_embassy
	),
	rule_test!(
		"trade",
		"player_trade_route_to",
		"0x0055e9b0",
		test_trade_routes
	),
	rule_test!(
		"trade",
		"player_trade_route_to",
		"0x0055e9b0",
		test_trade_embargo
	),
	rule_test!(
		"trade",
		"leader_add_offer_to_beginning",
		"0x0056b2b0",
		test_hotseat_trade_table
	),
	rule_test!(
		"trade",
		"player_attitude_toward",
		"0x00440100",
		test_diplomatic_attitude
	),
	rule_test!(
		"trade",
		"player_tech_cost",
		"0x00569c10",
		test_research_costs
	),
];
