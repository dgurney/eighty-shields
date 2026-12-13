//! The AI's offers, proposals, valuations, budget and the hotseat AI's
//! queued meetings.

use civ3_game::interface::Interface;
use civ3_game::player::{Leader, OfferList};
use civ3_game::state::{GameState, find_unit, scenario};

use super::{SEED, city_list, gold, named, offer, owner, terms};
use crate::harness::{Harness, Record, RuleEdits};

pub fn test_budget_rates(h: &mut Harness) {
	for (name, save, ruler, depleted) in [
		(
			"peaceful_research",
			"saves/benchmark_civ3complete.SAV",
			2,
			false,
		),
		(
			"empty_treasury",
			"saves/benchmark_civ3complete.SAV",
			2,
			true,
		),
		(
			"wartime_research",
			"saves/iroquois_democracy_war_weary.SAV",
			4,
			false,
		),
		(
			"technologies_gifted",
			"saves/rome_borders_buildings.SAV",
			5,
			false,
		),
	] {
		h.load_save(save);
		h.require(
			h.gs.players[ruler as usize].city_count > 0,
			"The AI ruler has at least one city",
		);
		// A lump-sum trade can spend the last gold
		// (`civ3_game::diplomacy::diplomacy_deals`, start_deal's
		// item_gold). Keep the save's rates and cities.
		if depleted {
			h.gs.players[ruler as usize].set_treasury(0);
		}
		h.set_game_rng(SEED);
		let wars = Leader::num_civs_at_war_with(&mut h.gs, ruler, true);
		let expenses = Leader::treasury_expenses_per_turn(&mut h.gs, ruler);
		let rates = |gs: &GameState| {
			let p = &gs.players[ruler as usize];
			format!("{},{},{}", p.tax_rate, p.science_rate, p.luxury_rate)
		};
		let before = rates(&h.gs);
		let income_before = Leader::net_gold_per_turn(&mut h.gs, ruler);
		// player_balance_rates at 0x00444cc0 transfers tenths between
		// the three rates, recomputing the AI city's yields after each move.
		Leader::ai_rate_upkeep(&mut h.gs, ruler);
		let complete = h.gs.players[ruler as usize].research == h.gs.scenario.tech_count;
		let after = rates(&h.gs);
		let income_after = Leader::net_gold_per_turn(&mut h.gs, ruler);
		let r = Record::new()
			.add("wars", wars)
			.add("expenses", expenses)
			.add("research_complete", complete)
			.add("rates_before", before)
			.add("rates_after", after)
			.add("income_before", income_before)
			.add("income_after", income_after)
			.hex("rng", h.game_rng());
		h.check(name, r);
	}
}

pub fn test_unit_maintenance(h: &mut Harness) {
	for (name, file, rival) in [
		("late", "saves/benchmark_civ3complete.SAV", 2u32),
		("war", "saves/doomstacked_gog.SAV", 2),
		("workers", "saves/idle_workers_gog.SAV", 4),
	] {
		for funded in [true, false] {
			h.load_save(file);
			let ai = rival as i32;
			let government = h.gs.players[ai as usize].government;
			let owed = Leader::unit_support_cost(&mut h.gs, ai, government);
			let game = &h.gs.game;
			h.require(
				game.active_players & (1 << rival) != 0
					&& game.human_players & (1 << rival) == 0
					&& owed > 0
					&& h.gs.players[ai as usize].difficulty > 0,
				"The saved AI rival pays unit maintenance",
			);
			// A lump-sum payment can leave exactly the maintenance
			// cost, or one less. 0x0055dfd0 uses that boundary.
			h.gs.players[ai as usize].set_treasury(owed - i32::from(!funded));
			let before = h.gs.players[ai as usize].unit_count;
			h.set_game_rng(SEED);
			h.set_crt_rng(SEED);
			let chosen = if funded {
				None
			} else {
				let unit = Leader::ai_pick_unit_to_disband(&mut h.gs, ai);
				h.require(
					unit.is_some_and(|u| h.gs.units[u].owner == ai),
					"The AI chooses one of its own units",
				);
				let u = &h.gs.units[unit.unwrap()];
				let chosen = u.id;
				let r = Record::new()
					.add("player", rival)
					.add("unit", chosen)
					.add("type", u.r#type)
					.add("x", u.x)
					.add("y", u.y)
					.hex("rng", h.game_rng());
				h.check_in("player_unit_to_disband", "0x00445730", name, r);
				Some(chosen)
			};
			Leader::check_support(&mut h.cx(), ai);
			let r = Record::new()
				.add("player", rival)
				.add("cost", owed)
				.add("gold", gold(&h.gs, ai))
				.add("units_lost", before - h.gs.players[ai as usize].unit_count)
				.add(
					"chosen_removed",
					chosen.is_some_and(|id| find_unit(&h.gs, id).is_none()),
				)
				.hex("rng", h.game_rng())
				.hex("crt_rng", h.crt_rng());
			h.check(
				format!("{name}{}", if funded { "_funded" } else { "_short" }),
				r,
			);
		}
	}
}

pub fn test_pact_offer(h: &mut Harness) {
	let attempt = |h: &mut Harness, name: &str, from: i32, to: i32| {
		let (mut theirs, mut ours) = (offer(), offer());
		h.set_game_rng(SEED);
		// 0x0043d8c0 adds pact terms to both lists after the eligibility
		// and price checks, then may add passage or gold per turn.
		let offered = Leader::ai_create_mutual_protection_offer(
			&mut h.gs,
			from,
			&mut theirs,
			&mut ours,
			to,
			1,
			0,
		);
		let r = Record::new()
			.add("offered", offered)
			.add("ours", terms(&ours))
			.add("theirs", terms(&theirs))
			.hex("rng", h.game_rng());
		h.check(name, r);
	};
	h.load_save("saves/benchmark_civ3complete.SAV");
	attempt(h, "peaceful_rival", 2, 1);
	h.load_save("saves/iroquois_democracy_war_weary.SAV");
	attempt(h, "wartime_rival", 4, 1);
}

pub fn test_passage_offer(h: &mut Harness) {
	for (name, save, rival) in [
		("accepts_passage", "saves/benchmark_civ3complete.SAV", 3),
		(
			"third_party_withholds_passage",
			"saves/doomstacked_gog.SAV",
			3,
		),
		(
			"terms_value_too_low",
			"saves/persia_cultures_industrial.SAV",
			5,
		),
	] {
		h.load_save(save);
		let knows = h.gs.players[1].contact[rival as usize] & Leader::HAS_CONTACT != 0
			&& h.gs.players[rival as usize].at_war[1] == 0
			&& Leader::ai_is_willing_to_talk(&mut h.gs, rival, 1)
			&& Leader::can_sign_right_of_passage_treaty(&h.gs, rival, 1);
		h.require(knows, "The known rival can discuss passage");
		let (mut ours, mut theirs) = (offer(), offer());
		h.set_game_rng(SEED);
		h.set_crt_rng(SEED);
		let withholding = Leader::most_passage_violations_known_by(&mut h.gs, 1, rival);
		// The original diplomacy choice asks the rival with these flags at 0x00508357.
		let offered = Leader::ai_create_right_of_passage_offer(
			&mut h.gs,
			rival,
			&mut ours,
			&mut theirs,
			1,
			false,
			true,
		);
		let r = Record::new()
			.add("withholding", withholding)
			.add("offered", offered)
			.add("ours", terms(&ours))
			.add("theirs", terms(&theirs))
			.hex("rng", h.game_rng())
			.hex("crt_rng", h.crt_rng());
		h.check(name, r);
	}
}

pub fn test_peace_offer(h: &mut Harness) {
	let make = |h: &mut Harness, name: &str, from: i32| {
		let (mut ask, mut give) = (offer(), offer());
		h.set_game_rng(SEED);
		h.set_crt_rng(SEED);
		// The single-player AI turn (0x00446840) asks the wartime offer
		// to insist, so compensation can be added to the peace treaty.
		let offered =
			Leader::ai_create_peace_treaty_offer(&mut h.gs, from, &mut ask, &mut give, 1, true);
		let p = &h.gs.players[from as usize];
		let r = Record::new()
			.add("proposer", p.id)
			.add("war", p.at_war[1] != 0)
			.add("offered", offered)
			.add("ask", terms(&ask))
			.add("give", terms(&give))
			.hex("rng", h.game_rng())
			.hex("crt_rng", h.crt_rng());
		h.check(name, r);
	};
	h.load_save("saves/benchmark_civ3complete.SAV");
	make(h, "already_at_peace", 2);
	h.load_save("saves/doomstacked_gog.SAV");
	make(h, "advancing_rival", 4);
	h.load_save("saves/trade_freeze.SAV");
	let vitoria = city_list(&h.gs)
		.into_iter()
		.find(|&city| named(&h.gs, city, "Vitoria"));
	h.require(
		vitoria.is_some(),
		"The rival's last city, Vitoria, is present",
	);
	let o = owner(&h.gs, vitoria.unwrap());
	make(h, "rival_down_to_one_city", o);
}

pub fn test_tribute_demands(h: &mut Harness) {
	const HUMAN_ID: u32 = 1;
	// The peaceful meeting branch at 0x00446840 asks 0x0043b880
	// for terms before deciding whether to present the demand.
	let cases = [
		("map_with_capped_gold", "saves/rome_multiplayer.SAV", 5u32),
		("technology", "saves/persia_cultures_ancient.SAV", 4),
		("strategic_resource", "saves/benchmark_civ3complete.SAV", 2),
		("luxury", "saves/iroquois_growth_limit.SAV", 6),
		("map_with_empty_treasury", "saves/rome_golden_ages.SAV", 5),
	];
	for (name, save, ruler) in cases {
		h.load_save(save);
		let humans = h.gs.game.human_players;
		let r = &h.gs.players[ruler as usize];
		let ok = humans & (1 << HUMAN_ID) != 0
			&& humans & (1 << ruler) == 0
			&& r.contact[HUMAN_ID as usize] & Leader::HAS_CONTACT != 0
			&& r.at_war[HUMAN_ID as usize] == 0
			&& Leader::ai_is_willing_to_talk(&mut h.gs, ruler as i32, HUMAN_ID as i32);
		h.require(ok, "The saved AI will meet its human partner in peace");
		let (mut ask, mut give) = (offer(), offer());
		h.set_game_rng(SEED);
		h.set_crt_rng(SEED);
		let made = Leader::ai_create_tribute_demand(
			&mut h.gs,
			ruler as i32,
			&mut ask,
			&mut give,
			HUMAN_ID as i32,
		);
		let r = Record::new()
			.add("ruler", ruler)
			.add("partner_gold", gold(&h.gs, HUMAN_ID as i32))
			.add("made", made)
			.add("ask", terms(&ask))
			.add("give", terms(&give))
			.hex("rng", h.game_rng())
			.hex("crt_rng", h.crt_rng());
		h.check(name, r);
	}
}

type Propose = fn(&mut GameState, i32, &mut OfferList, &mut OfferList, i32, bool, bool) -> bool;

pub fn test_proposals(h: &mut Harness) {
	// The two saves have different map knowledge, spare luxuries and
	// advances. Some offers need gold per turn, cash or a technology.
	for (fixture, file, rivals) in [
		("persia", "saves/benchmark_civ3complete.SAV", [2u32, 5, 8]),
		("iroquois", "saves/iroquois_growth_limit.SAV", [2, 6, 7]),
	] {
		h.load_save(file);
		for id in rivals {
			let ai = &h.gs.players[id as usize];
			h.require(
				h.gs.game.active_players & (1 << id) != 0
					&& ai.contact[1] & Leader::HAS_CONTACT != 0
					&& ai.at_war[1] == 0,
				"The saved rival knows the human and is at peace",
			);
			let proposal = |h: &mut Harness, propose: Propose, function: &str, entry: &str| {
				// The single-player negotiation caller (0x00439a10)
				// enables attitude and haggles for unprompted offers.
				for haggle in [true, false] {
					let (mut ask, mut give) = (offer(), offer());
					h.set_game_rng(SEED);
					h.set_crt_rng(SEED);
					let made = propose(&mut h.gs, id as i32, &mut ask, &mut give, 1, haggle, true);
					let name = format!(
						"{fixture}_{id}{}",
						if haggle { "_unprompted" } else { "_prompted" }
					);
					let r = Record::new()
						.add("made", made)
						.add("ask", terms(&ask))
						.add("give", terms(&give))
						.hex("rng", h.game_rng())
						.hex("crt_rng", h.crt_rng());
					h.check_in(function, entry, name, r);
				}
			};
			proposal(
				h,
				Leader::ai_create_luxury_trade_offer,
				"leader_ai_create_luxury_trade_offer",
				"0x0043c700",
			);
			proposal(
				h,
				Leader::ai_create_tech_trade_offer,
				"leader_ai_create_tech_trade_offer",
				"0x0043c480",
			);
			proposal(
				h,
				Leader::ai_create_world_map_trade_offer,
				"leader_ai_create_world_map_trade_offer",
				"0x0043cb50",
			);
			proposal(
				h,
				Leader::ai_create_territory_map_trade_offer,
				"leader_ai_create_territory_map_trade_offer",
				"0x0043cd00",
			);
		}
	}
}

pub fn test_loan_offers(h: &mut Harness) {
	const FIXTURE: &str = "saves/iroquois_growth_limit.SAV";
	h.load_save(FIXTURE);
	let (partner, lender) = (1, 8);
	let lender_id = h.gs.players[lender as usize].id;
	let ok = h.gs.players[lender as usize].contact[1] & Leader::HAS_CONTACT != 0
		&& h.gs.players[lender as usize].at_war[1] == 0
		&& h.gs.players[lender as usize].city_count == 2
		&& Leader::net_gold_per_turn(&mut h.gs, partner) >= 4
		&& Leader::count_wonders_with_small_flag(&h.gs, lender, 8, None) == 0
		&& Leader::most_broken_deals_known_by(&mut h.gs, partner, lender_id) == -1;
	h.require(
		ok,
		"The saved lender can take repayments and has a reserve of 32",
	);
	for (name, g) in [
		("below_city_reserve", 31),
		("one_short_of_quarter", 99),
		("minimum_loan", 100),
		("round_payment_up", 108),
		("cannot_pay", 100_000),
	] {
		// The diplomacy screen asks 0x0043c9b0 for a requested
		// offer's terms with the flags at 0x005080e1 and 0x005080e3.
		// The game's treasury setter is 0x004c2350.
		h.gs.players[lender as usize].set_treasury(g);
		let (mut ask, mut give) = (offer(), offer());
		h.set_game_rng(SEED);
		h.set_crt_rng(SEED);
		let partner_id = h.gs.players[partner as usize].id;
		let made = Leader::ai_create_loan_offer(
			&mut h.gs, lender, &mut ask, &mut give, partner_id, false, true,
		);
		let r = Record::new()
			.add("fixture", FIXTURE)
			.add("lender", lender_id)
			.add("lender_cities", h.gs.players[lender as usize].city_count)
			.add("made", made)
			.add("ask", terms(&ask))
			.add("give", terms(&give))
			.hex("rng", h.game_rng())
			.hex("crt_rng", h.crt_rng());
		h.check(name, r);
	}
}

pub fn test_contact_offers(h: &mut Harness) {
	h.load_save("saves/persia_before_first_city.SAV");
	let (partner, proposer) = (1, 2);
	let proposer_id = h.gs.players[proposer as usize].id;
	let partner_id = h.gs.players[partner as usize].id;
	let game = &h.gs.game;
	h.require(
		game.active_players & (1u32 << proposer_id) != 0
			&& game.human_players & (1u32 << proposer_id) == 0,
		"The rival is present and AI controlled",
	);
	let players = game.active_players;
	let mut unmet = (3..Leader::COUNT as i32).filter(|&id| {
		players & (1 << id) != 0
			&& h.gs.players[proposer as usize].contact[id as usize] & Leader::HAS_CONTACT == 0
			&& h.gs.players[partner as usize].contact[id as usize] & Leader::HAS_CONTACT == 0
	});
	let (offered, requested) = (unmet.next(), unmet.next());
	h.require(
		offered.is_some() && requested.is_some(),
		"Two other civilizations have yet to be met by either side",
	);
	let (offered, requested) = (offered.unwrap(), requested.unwrap());
	// The explorer's first meeting uses player_make_contact (0x00501cd0)
	// for both sides. Set up the contact graph before checking any deal.
	Leader::meet_civ(&mut h.cx(), proposer, partner_id, false);
	let make = |h: &mut Harness, name: &str| {
		let (mut ask, mut give) = (offer(), offer());
		let mut third = -1;
		h.set_game_rng(SEED);
		h.set_crt_rng(SEED);
		// Negotiation calls this proposal at 0x0043a215. The same deal
		// lists carry either traded contact and any additional gold.
		let made = Leader::ai_create_communications_offer(
			&mut h.gs, proposer, &mut ask, &mut give, partner_id, false, true, &mut third,
		);
		let r = Record::new()
			.add("made", made)
			.add("third", third)
			.add("ask", terms(&ask))
			.add("give", terms(&give))
			.hex("rng", h.game_rng())
			.hex("crt_rng", h.crt_rng());
		h.check(name, r);
	};
	h.require(
		!Leader::can_trade_communications(&h.gs, proposer, partner_id),
		"The stock early advances cannot trade contacts",
	);
	make(h, "technology_required");
	// TECH loads the communications flag from a scenario (0x005e85b0).
	// Let an advance already known by Persia permit contact trades.
	const TRADE_COMMUNICATIONS: u32 = 0x10000;
	let rules = RuleEdits::new(h);
	let known = (0..h.gs.scenario.tech_count).find(|&id| Leader::has_tech(&h.gs, partner, id));
	if let Some(id) = known {
		let value = scenario::tech(&h.gs, id).flags | TRADE_COMMUNICATIONS;
		let at = id as u32 as usize;
		rules.set(
			h,
			move |gs| &mut gs.scenario.techs.as_mut().unwrap()[at].flags,
			value,
		);
	}
	h.require(
		known.is_some() && Leader::can_trade_communications(&h.gs, proposer, partner_id),
		"The variant's advance allows the trade",
	);
	make(h, "no_new_contacts");
	// The rival has a new contact to offer. Once both sides meet a
	// third civilization, they can exchange the two contacts.
	Leader::meet_civ(&mut h.cx(), proposer, offered, false);
	make(h, "contact_for_technology");
	Leader::meet_civ(&mut h.cx(), partner, requested, false);
	make(h, "reciprocal_contacts");
	rules.restore(h);
}

pub fn test_trade_markup(h: &mut Harness) {
	h.load_save("saves/benchmark_civ3complete.SAV");
	let (rival, partner) = (2, 1);
	let partner_id = h.gs.players[partner as usize].id;
	h.require(
		h.gs.players[rival as usize].city_count > 0
			&& h.gs.players[rival as usize].contact[partner_id as usize] & Leader::HAS_CONTACT != 0,
		"The saved rival knows the partner",
	);
	// A lump-sum gold trade contributes its amount to the deal. The
	// original markup (0x00438470) may draw before applying attitude.
	for (name, haggle, attitude) in [
		("base", false, false),
		("haggle", true, false),
		("attitude", false, true),
		("both", true, true),
	] {
		h.set_game_rng(SEED);
		let asked = Leader::ai_diplo_factor(&mut h.gs, rival, partner_id, 137, haggle, attitude);
		let r = Record::new().add("asked", asked).hex("rng", h.game_rng());
		h.check(name, r);
	}
}

pub fn test_trade_gold_balance(h: &mut Harness) {
	h.load_save("saves/benchmark_civ3complete.SAV");
	let (_rival, partner) = (2, 1);
	let partner_id = h.gs.players[partner as usize].id;
	let ok = gold(&h.gs, partner) >= 40 && Leader::net_gold_per_turn(&mut h.gs, partner) >= 3;
	h.require(ok, "The partner can offer enough gold in cash or per turn");
	// This original routine (0x0043a5d0) makes up a deal's gap from
	// available gold. With round-up, it counts stream payments at 90%.
	for (name, have, round_up, per_turn) in [
		("cash_round_down", 100, false, false),
		("cash_round_up", 100, true, false),
		("rounded_payments", 100, true, true),
		("already_balanced", 137, true, false),
	] {
		let (mut offered, mut have, mut need) = (0, have, 137);
		h.set_game_rng(SEED);
		Leader::ai_sweeten_deal_with_gold(
			&mut h.gs,
			partner_id,
			&mut offered,
			&mut have,
			&mut need,
			round_up,
			per_turn,
		);
		let r = Record::new()
			.add("offered", offered)
			.add("have", have)
			.hex("rng", h.game_rng());
		h.check(name, r);
	}
}

pub fn test_technology_choices(h: &mut Harness) {
	h.load_save("saves/idle_workers_war_plan.SAV");
	let game = &h.gs.game;
	let rival = (2..Leader::COUNT as i32).find(|&i| {
		game.active_players & (1 << i) != 0
			&& game.human_players & (1 << i) == 0
			&& h.gs.players[i as usize].city_count > 0
	});
	h.require(rival.is_some(), "An AI rival has cities");
	let rival = rival.unwrap();
	let mut candidates = 0;
	for tech in 0..h.gs.scenario.tech_count {
		if !Leader::tech_available(&h.gs, rival, tech) {
			continue;
		}
		candidates += 1;
		// The original converts the weighted tech value at 0x00448bf0
		// (`civ3_game::ai::player_ai`). The AI reads it with and without
		// noise. The noisy call advances the game RNG twice for a positive
		// value.
		h.set_game_rng(SEED);
		h.set_crt_rng(SEED);
		let research = Leader::ai_tech_value(&mut h.gs, rival, tech, true, false);
		let trade = Leader::ai_tech_value(&mut h.gs, rival, tech, false, false);
		let noisy = Leader::ai_tech_value(&mut h.gs, rival, tech, true, true);
		let r = Record::new()
			.add("research", research)
			.add("trade", trade)
			.add("noisy", noisy)
			.hex("rng", h.game_rng())
			.hex("crt_rng", h.crt_rng());
		h.check(format!("tech_{tech}"), r);
	}
	h.require(candidates > 0, "The AI rival can research");
}

pub fn test_untradeable_technology(h: &mut Harness) {
	h.load_save("saves/rome_borders_buildings.SAV");
	let philosophy = (0..h.gs.scenario.tech_count)
		.find(|&i| scenario::tech(&h.gs, i).name.view() == b"Philosophy");
	h.require(
		philosophy.is_some(),
		"The standard rules include Philosophy",
	);
	let philosophy = philosophy.unwrap();
	// The BIQ editor can disable trading of an advance. The original
	// multiplies the final value by 1.5 and converts it for this TECH flag
	// (`civ3_game::ai::player_ai`, player_ai_tech_value). The edit stays,
	// for the loads after it, as it did when the expected outputs were
	// recorded.
	h.gs.scenario.techs.as_mut().unwrap()[philosophy as usize].flags |= 0x8_0000;
	let rival = 2;
	h.require(
		h.gs.players[rival as usize].city_count > 0 && !Leader::has_tech(&h.gs, rival, philosophy),
		"A rival with cities can still learn Philosophy",
	);
	for prerequisite in scenario::tech(&h.gs, philosophy).prerequisites {
		if prerequisite >= 0 && !Leader::has_tech(&h.gs, rival, prerequisite) {
			Leader::tech_achieved(&mut h.cx(), rival, prerequisite, false, 1, false);
		}
	}
	h.require(
		Leader::tech_available(&h.gs, rival, philosophy),
		"The rival can research Philosophy",
	);
	h.set_game_rng(SEED);
	h.set_crt_rng(SEED);
	let value = Leader::ai_tech_value(&mut h.gs, rival, philosophy, true, true);
	let r = Record::new()
		.add("value", value)
		.hex("rng", h.game_rng())
		.hex("crt_rng", h.crt_rng());
	h.check("untradeable_philosophy", r);
}

pub fn test_hotseat_ai_first_meeting(h: &mut Harness) {
	h.load_save("saves/hotseat_ai_meeting.SAV");
	let human_id = h.ui.screen_player();
	let game = &h.gs.game;
	let ok = game.is_offline_mp != 0
		&& game.human_players & 6 == 6
		&& game.active_players & 8 != 0
		&& game.human_players & 8 == 0
		&& h.gs.players[3].city_count > 0
		&& h.gs.players[human_id as usize].city_count > 0;
	h.require(ok, "Two hotseat players and the AI have founded capitals");
	h.require(
		h.gs.players[3].at_war[human_id as usize] == 0
			&& h.gs.players[human_id as usize].contact_waiting[3] == 0,
		"The AI can queue its first greeting at peace",
	);

	// 0x00501cd0 makes contact and sets the AI's meeting bit.
	// The offline AI turn queues this kind at 0x004470e7.
	Leader::meet_civ(&mut h.cx(), 3, human_id, false);
	h.require(
		h.gs.players[3].contact[human_id as usize] & 2 != 0,
		"The AI wants to meet the person it knows",
	);
	h.set_game_rng(0x7fed_cba9);
	h.set_crt_rng(0x7fed_cba9);
	Leader::queue_hotseat_contact(&mut h.gs, human_id, 3, 0);
	let human = &h.gs.players[human_id as usize];
	let r = Record::new()
		.add("waiting", human.contact_waiting[3])
		.add("kind", human.contact_kind[3])
		.hex("rng", h.game_rng())
		.hex("crt_rng", h.crt_rng());
	h.check("ai_first_meeting_queued", r);

	// The original hotseat turn handles the live greeting at 0x004f5b7b.
	Leader::handle_queued_ai_contact(&mut h.cx(), human_id, 3);
	let human = &h.gs.players[human_id as usize];
	let r = Record::new()
		.add("waiting", human.contact_waiting[3])
		.add("kind", human.contact_kind[3])
		.add("offer_pending", human.deal_waiting[3])
		.add("message", human.deal_message[3])
		.add("their_terms", human.hotseat_their_offers[3].count)
		.add("our_terms", human.hotseat_our_offers[3].count)
		.hex("rng", h.game_rng())
		.hex("crt_rng", h.crt_rng());
	h.check_in(
		"player_ai_greet",
		"0x0056b5e0",
		"queued_contact_consumed",
		r,
	);
}

pub fn test_hotseat_ai_offer(h: &mut Harness) {
	const RIVAL_ID: usize = 3;
	h.load_save("saves/hotseat_ai_meeting.SAV");
	let human_id = h.ui.screen_player();
	let game = &h.gs.game;
	let ok = game.is_offline_mp != 0
		&& game.human_players & 6 == 6
		&& game.active_players & 8 != 0
		&& game.human_players & 8 == 0
		&& h.gs.players[RIVAL_ID].city_count > 0
		&& h.gs.players[human_id as usize].city_count > 0
		&& h.gs.players[human_id as usize].deal_waiting[RIVAL_ID] == 0;
	h.require(
		ok,
		"Two hotseat players and the AI have capitals and no pending trade",
	);
	// In the offline turn, a first meeting queued at 0x004470e7
	// calls 0x0043dfd0 using 0x0056b5e0. Spain can learn Pottery
	// without a prerequisite (0x0056160c) and the debug treasury
	// command can give India enough cash to buy it.
	Leader::meet_civ(&mut h.cx(), RIVAL_ID as i32, human_id, false);
	let pottery =
		(0..h.gs.scenario.tech_count).find(|&t| scenario::tech(&h.gs, t).name.view() == b"Pottery");
	h.require(
		pottery.is_some_and(|pottery| Leader::tech_available(&h.gs, human_id, pottery)),
		"India can learn Pottery",
	);
	let pottery = pottery.unwrap();
	if !Leader::has_tech(&h.gs, RIVAL_ID as i32, pottery) {
		h.require(
			Leader::tech_available(&h.gs, RIVAL_ID as i32, pottery),
			"Spain can learn Pottery first",
		);
		Leader::tech_achieved(&mut h.cx(), RIVAL_ID as i32, pottery, false, 1, true);
	}
	let money = gold(&h.gs, human_id);
	h.gs.players[human_id as usize].set_treasury(money + 1000);
	h.require(
		h.gs.players[RIVAL_ID].at_war[human_id as usize] == 0
			&& h.gs.players[RIVAL_ID].contact[human_id as usize] & 2 != 0,
		"The AI wants to meet and is at peace with the funded player",
	);
	h.set_game_rng(SEED);
	h.set_crt_rng(SEED);

	// A prompted meeting calls the proposal chooser at 0x0043e056.
	// 0x00439cc9 delivers the proposal to the offline receiver's queue.
	Leader::ai_first_contact(&mut h.cx(), RIVAL_ID as i32, human_id, true);
	let human = &h.gs.players[human_id as usize];
	let (ours, theirs) = (
		&human.hotseat_our_offers[RIVAL_ID],
		&human.hotseat_their_offers[RIVAL_ID],
	);
	h.require(
		human.deal_waiting[RIVAL_ID] != 0 && ours.count != 0 && theirs.count != 0,
		"The AI queues a trade with terms on both sides",
	);
	let r = Record::new()
		.add("waiting", human.deal_waiting[RIVAL_ID])
		.add("message", human.deal_message[RIVAL_ID])
		.add("argument", human.deal_arg[RIVAL_ID])
		.add("from", human.deal_from[RIVAL_ID])
		.add("no_audience", human.deal_no_audience[RIVAL_ID])
		.add("meeting", human.deal_meeting[RIVAL_ID])
		.add("their_proposal", human.deal_their_proposal[RIVAL_ID])
		.add("ours", terms(ours))
		.add("theirs", terms(theirs))
		.hex("rng", h.game_rng())
		.hex("crt_rng", h.crt_rng());
	h.check("technology_purchase_queued", r);
}
