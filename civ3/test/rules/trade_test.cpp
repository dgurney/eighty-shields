#include "civ3/test/rules/harness.h"

#include "civ3/game/attitude.h"
#include "civ3/game/biq/culture.h"
#include "civ3/game/biq/tech.h"
#include "civ3/game/city.h"
#include "civ3/game/espionage.h"
#include "civ3/game/map.h"
#include "civ3/game/game.h"
#include "civ3/game/player.h"
#include "civ3/game/scenario.h"
#include "civ3/ui/diplomacy_click.h"
#include "civ3/ui/main_screen.h"
#include "civ3/game/state.h"
#include "civ3/ui/state.h"

#include <string>

namespace {

using namespace civ3;
using namespace civ3::rule_test;

constexpr uint32_t seed = 0x2468ace1;

void test_trade_routes(Harness& h) {
h.load_save("saves/iroquois_growth_limit.SAV");
	const Player p = player(1);
	const Scenario s = the_scenario();
	// The scenario has live connections and a recently agreed Dyes deal.
	// Query the saved capital network with the two wartime rules in
	// player_trade_route_to. Compare offered resources with and without the
	// spare-only constraint in player_can_import_from.
	for (int32_t other = 2; other < static_cast<int32_t>(Player::count); ++other) {
		if (!(the_game().player_bits() & (1u << other))) continue;
		const std::string name = "player_" + std::to_string(other);
		h.set_game_rng(seed);
		const bool peace_route = players::trade_route_to(p, other, true);
		const bool route = players::trade_route_to(p, other, false);
		h.check(name, Record().add("peace_route", peace_route).add("route", route).hex("rng", h.game_rng()));
		if (!peace_route) continue;
		for (int32_t good = 0; good < s.resource_count(); ++good) {
			const biq::Resource resource = s.resources()[static_cast<uint32_t>(good)];
			if (!biq::resource::is_strategic(resource) &&
			    !biq::resource::is_luxury(resource)) continue;
			const bool available = players::can_import_from(p, other, good, false, 1, true);
			const bool spare = players::can_import_from(p, other, good, true, 1, true);
			h.check("player_can_import_from", "0x0055ec40", name + "_resource_" + std::to_string(good),
			        Record().add("available", available).add("spare", spare).hex("rng", h.game_rng()));
		}
	}
}

void test_diplomatic_attitude(Harness& h) {
h.load_save("saves/iroquois_democracy_war_weary.SAV");
	const Player p = player(1);
	h.set_game_rng(seed);
	h.check("player_war_weariness", "0x005007b0", "democracy_at_war",
	        Record().add("weariness", players::war_weariness(p)).hex("rng", h.game_rng()));
	for (int32_t other = 2; other < static_cast<int32_t>(Player::count); ++other) {
		if (!(the_game().player_bits() & (1u << other)) ||
		    !(p.contact()[static_cast<uint32_t>(other)] & Player::has_contact)) continue;
		h.set_game_rng(seed);
		const int32_t attitude = players::attitude_toward(p, other, false);
		const int32_t alone = players::attitude_toward(p, other, true);
		h.check("player_" + std::to_string(other), Record().add("attitude", attitude)
		        .add("relative_attitude", alone).hex("rng", h.game_rng()));
	}
}

void test_research_costs(Harness& h) {
h.load_save("saves/iroquois_democracy_research.SAV");
	const Player p = player(1);
	const int32_t research = p.research();
	h.require(research >= 0, "Saved player is researching Democracy");
	// The active technology distinguishes remaining bulbs from full cost.
	// The tech tree supplies real prerequisites and eras for can_research.
	for (int32_t tech = 0; tech < the_scenario().tech_count(); ++tech) {
		h.set_game_rng(seed);
		const bool allowed = players::can_research(p, tech);
		const int32_t cost = players::tech_cost(p, tech, false);
		const int32_t full = players::tech_cost(p, tech, true);
		h.check("tech_" + std::to_string(tech), Record().add("allowed", allowed)
		        .add("cost", cost).add("full_cost", full).hex("rng", h.game_rng()));
	}
	const int32_t remaining = players::research_turns(p, research, true);
	const int32_t total = players::research_turns(p, research, false);
	h.check("player_research_turns", "0x00566140", "current_technology",
	        Record().add("remaining", remaining).add("total", total).hex("rng", h.game_rng()));
}

void test_gold_deals(Harness& h) {
h.load_save("saves/xerxes_rich_rivals_tribute.SAV");
	const Player p = player(1);
	int32_t giver = -1;
	for (int32_t i = 2; i < static_cast<int32_t>(Player::count); ++i) {
		if (!(the_game().player_bits() & (1u << i)) ||
		    !(p.contact()[static_cast<uint32_t>(i)] & Player::has_contact) ||
		    p.at_war()[static_cast<uint32_t>(i)] || civ3::players::treasury(player(i)) < 10) continue;
		giver = i;
		break;
	}
	h.require(giver >= 0, "A known, solvent rival is at peace");
	const Player rival = player(giver);
	const int32_t mine = civ3::players::treasury(p), theirs = civ3::players::treasury(rival);
	const int32_t tribute = players::gold_paid(rival);
	h.set_game_rng(seed);
	// Trade's item_gold value is 7, with 1 for a lump sum and 0 for
	// gold per turn (diplomacy_deals.cpp, player_apply_deal_item).
	players::apply_deal_item(p, giver, 7, 1, 10);
	h.check("lump_sum", Record().add("received", civ3::players::treasury(p) - mine)
	        .add("paid", theirs - civ3::players::treasury(rival)).hex("rng", h.game_rng()));
	h.set_game_rng(seed);
	players::apply_deal_item(p, giver, 7, 0, 2);
	h.check("gold_per_turn", Record().add("treasury", civ3::players::treasury(p) - mine)
	        .add("scheduled", players::gold_paid(rival) - tribute).hex("rng", h.game_rng()));
	players::end_deal_item(p, giver, 7, 0, 2);
	h.check("player_end_deal_item", "0x005035b0", "gold_per_turn_expired",
	        Record().add("treasury", civ3::players::treasury(p) - mine)
	        .add("scheduled", players::gold_paid(rival) - tribute).hex("rng", h.game_rng()));
}

void test_trade_embargo(Harness& h) {
h.load_save("saves/benchmark_civ3complete.SAV");
	constexpr int32_t first = 5, partner = 7, enemy = 2;
	const Player importer = player(first), ally = player(partner), target = player(enemy);
	const Game game = the_game();
	constexpr uint32_t players = (1u << first) | (1u << partner) | (1u << enemy);
	h.require((game.player_bits() & players) == players && !(game.human_players() & players),
	          "The three saved civilizations are AI players");
	h.require(!importer.at_war()[partner] && (ally.contact()[enemy] & Player::has_contact) &&
	          !ally.embargoes()[enemy] && players::can_sign_embargo(importer, partner, enemy, false),
	          "The original permits the two partners to agree an embargo");
	h.require(players::trade_route_to(importer, enemy, true) &&
	          players::trade_route_to(target, first, true), "The saved route is open in both directions");
	// The original applies one Trade Embargo item for each partner
	// (0x00502d90) and clears it at expiry (0x005035b0).
	constexpr int32_t embargo = 2;
	const auto record = [&](const char* name) {
		h.check(name, Record().add("importer", first).add("partner", partner).add("target", enemy)
		        .add("importer_signed", (importer.embargoes()[enemy] & (1u << partner)) != 0)
		        .add("partner_signed", (ally.embargoes()[enemy] & (1u << first)) != 0)
		        .add("route_out", players::trade_route_to(importer, enemy, true))
		        .add("route_in", players::trade_route_to(target, first, true))
		        .hex("rng", h.game_rng()).hex("crt_rng", h.crt_rng()));
	};
	h.set_game_rng(seed);
	h.set_crt_rng(seed);
	record("open_trade_route");
	players::apply_deal_item(importer, partner, embargo, enemy, 0);
	players::apply_deal_item(ally, first, embargo, enemy, 0);
	record("embargo_closes_both_routes");
	players::end_deal_item(importer, partner, embargo, enemy, 0);
	players::end_deal_item(ally, first, embargo, enemy, 0);
	record("expiry_restores_both_routes");
}

void test_hotseat_trade_table(Harness& h) {
h.load_save("saves/hotseat_vikings_3400bc.SAV");
	const Game game = the_game();
	const int32_t me = the_main_screen().screen_player();
	h.require(game.is_offline_mp() && (me == 1 || me == 2) && (game.human_players() & 6u) == 6u,
	          "India and the Vikings are the two hotseat players");
	const int32_t other = 3 - me;
	const Player mine = player(me), theirs = player(other);
	h.require((mine.contact()[other] & Player::has_contact) && mine.gold_key() + mine.gold_rest() > 0,
	          "The current player knows the other and can offer a gold piece");
	if (mine.at_war()[other]) players::make_peace(mine, other);
	// The science advisor's debug command can grant the advance
	// (0x00561860). The embassy operation establishes both sides (0x00526870).
	const Scenario scenario = the_scenario();
	constexpr uint32_t passage_flag = 0x200;
	int32_t technology = 0;
	while (technology < scenario.tech_count() && !(scenario.techs()[technology].flags() & passage_flag)) ++technology;
	h.require(technology < scenario.tech_count(), "The stock rules include a technology for passage");
	if (!players::has_tech(mine, technology))
		players::unlock_technology(mine, technology, 0u, 1u, 1u);
	if (!mine.embassy()[other])
		h.require(players::establish_embassy(mine, other), "The rival capital exists");
	if (!theirs.embassy()[me])
		h.require(players::establish_embassy(theirs, me), "The active capital exists");
	h.require(players::can_sign_passage(mine, other, 0), "Right of passage is available at the table");

	const TripleList ours = mine.hotseat_offers()[other], opponent = theirs.hotseat_offers()[me];
	h.require(ours.count() == 0 && opponent.count() == 0 && !mine.hotseat_accepted()[other] &&
	          !theirs.hotseat_accepted()[me], "The previously accepted deal has cleared both tables");
	constexpr int32_t gold = 7, lump_sum = 1, treaty = 0, passage = 2;
	// 0x005098ff appends the gold. At 0x0050901a and 0x0050904f
	// the right of passage goes first on both sides and clears acceptance.
	players::hotseat_offer(mine, gold, lump_sum, 1, other);
	players::toggle_hotseat_accepted(mine, other);
	h.require(mine.hotseat_accepted()[other] && !theirs.hotseat_accepted()[me], "Only the active player has accepted");
	players::hotseat_offer_first(mine, treaty, passage, 0, other);
	players::hotseat_offer_first(theirs, treaty, passage, 0, me);
	const auto item_is = [](TripleNode node, int32_t kind, int32_t sub, int32_t amount) {
		return node && node.item()[0] == kind && node.item()[1] == sub && node.item()[2] == amount;
	};
	h.check("passage_precedes_cash_on_the_table", Record().add("mine", ours.count().get())
	        .add("theirs", opponent.count().get()).add("starts_with_passage", item_is(*ours.head(), treaty, passage, 0))
	        .add("ends_with_cash", item_is(*ours.tail(), gold, lump_sum, 1))
	        .add("reciprocal_passage", item_is(*opponent.head(), treaty, passage, 0))
	        .add("acceptance_cleared", !mine.hotseat_accepted()[other] && !theirs.hotseat_accepted()[me]));

	// The original click withdraws both treaty items at 0x0050a95c
	// and 0x0050a999. The gold stays in the offer.
	players::toggle_hotseat_accepted(mine, other);
	players::hotseat_withdraw(mine, treaty, passage, 0, other);
	players::hotseat_withdraw(theirs, treaty, passage, 0, me);
	const TripleNode remaining = *ours.head();
	h.check("player_hotseat_withdraw", "0x0056b390", "withdrawing_passage_keeps_cash", Record()
	        .add("mine", ours.count().get()).add("theirs", opponent.count().get())
	        .add("cash_only", item_is(remaining, gold, lump_sum, 1) && remaining == ours.tail().get() &&
	             !remaining.next().get() && !remaining.prev().get())
	        .add("other_empty", !opponent.head().get() && !opponent.tail().get())
	        .add("acceptance_cleared", !mine.hotseat_accepted()[other] && !theirs.hotseat_accepted()[me]));
}

void test_peace(Harness& h) {
h.load_save("saves/iroquois_democracy_war_weary.SAV");
	const Player p = player(1), egypt = player(4);
	h.require(p.at_war()[4] && egypt.at_war()[1], "Egypt and the Iroquois are at war");
	h.set_game_rng(seed);
	const int32_t price = players::peace_value(p, 4);
	players::make_peace(p, 4);
	// Peace clears the war in both directions and adjusts aggression
	// (diplomacy_war.cpp, player_make_peace).
	h.check("war_to_peace", Record().add("price", price)
	        .add("our_war", p.at_war()[4].get()).add("their_war", egypt.at_war()[1].get())
	        .add("aggression", p.relations()[4][Player::aggression].get()).hex("rng", h.game_rng()));
}

void test_embassy(Harness& h) {
h.load_save("saves/xerxes_espionage.SAV");
	const Player p = player(1);
	const IdList cities = the_city_list();
	for (int32_t i = 2; i < static_cast<int32_t>(Player::count); ++i) {
		if (!(the_game().player_bits() & (1u << i)) ||
		    !(p.contact()[static_cast<uint32_t>(i)] & Player::has_contact) ||
		    p.embassy()[static_cast<uint32_t>(i)] || p.at_war()[static_cast<uint32_t>(i)]) continue;
		const City capital = find_city(cities, player(i).capital());
		if (!capital) continue;
		const Tile tile = map::tile_at(capital.x(), capital.y());
		h.set_game_rng(seed);
		const bool established = players::establish_embassy(p, i);
		// The embassy reveals the rival capital (espionage_outcomes.cpp).
		h.check("known_rival", Record().add("rival", i).add("established", established)
		        .add("embassy", p.embassy()[static_cast<uint32_t>(i)].get())
		        .add("explored_capital", (tile.explored() & (1u << 1)) != 0).hex("rng", h.game_rng()));
		return;
	}
	h.require(false, "A known rival is eligible for an embassy");
}

void test_treaty_values(Harness& h) {
h.load_save("saves/benchmark_civ3complete.SAV");
	const Player persia = player(1);
	int32_t rivals = 0;
	for (uint32_t id = 2; id < Player::count; ++id) {
		if (!(the_game().player_bits() & (1u << id)) ||
		    !(persia.contact()[id] & Player::has_contact) || persia.at_war()[id]) continue;
		const Player rival = player(id);
		// The original pact and passage valuations use a third party's
		// regard for a human and attitude toward the partner for an AI
		// (diplomacy_value.cpp, player_pact_value and player_passage_value).
		h.set_game_rng(seed);
		const int32_t human_pact = players::pact_value(persia, rival.id());
		const int32_t ai_pact = players::pact_value(rival, persia.id());
		const int32_t human_passage = players::passage_value(persia, rival.id());
		const int32_t ai_passage = players::passage_value(rival, persia.id());
		h.check("rival_" + std::to_string(id), Record()
		        .add("human_pact", human_pact).add("ai_pact", ai_pact)
		        .add("human_passage", human_passage).add("ai_passage", ai_passage)
		        .hex("rng", h.game_rng()));
		++rivals;
	}
	h.require(rivals > 1, "Several known rivals are at peace with Persia");
}

void test_espionage_prices(Harness& h) {
h.load_save("saves/xerxes_espionage.SAV");
	const Player persia = player(1), japan = player(8);
	const City target = find_city(the_city_list(), japan.capital());
	h.require(target && persia.city_count() > 0 && persia.culture().total() > 0 && civ3::players::treasury(persia) > 0,
	          "Both countries can take part in espionage");
	const Espionage diplomat = persia.espionage()[0], spy = persia.espionage()[1];
	// Each ESPN mission has a separate base price and uses the target
	// city's distance, size, and nationality discounts (00523e40).
	for (int32_t mission = espionage::mission::establish_embassy;
	     mission <= espionage::mission::expose_spy; ++mission) {
		h.set_game_rng(seed);
		const int32_t cost = espionage::cost(diplomat, mission, target.id());
		const bool diplomat_can = espionage::can_run(diplomat, mission, japan.id());
		const bool spy_can = espionage::can_run(spy, mission, japan.id());
		h.check("japan_mission_" + std::to_string(mission), Record().add("cost", cost)
		        .add("diplomat_can", diplomat_can).add("spy_can", spy_can).hex("rng", h.game_rng()));
	}
}

void test_planting_spies(Harness& h) {
struct Case {
		const char* name;
		uint32_t random_state;
		bool funded;
	};
	// Planting uses a single chance draw at 0x00527870. Seeds 0 and 72
	// give 0 and 99 for the first draw with limit 100 (random_int).
	for (const Case& scenario : {Case{"unaffordable", 0, false}, Case{"planted", 0, true}, Case{"caught", 72, true}}) {
		h.load_save("saves/xerxes_rich_rivals_spies.SAV");
		const Game game = the_game();
		Player actor = Player::none(), victim = Player::none();
		for (uint32_t i = 2; i < Player::count && !actor; ++i) {
			if (!(game.player_bits() & (1u << i)) || (game.human_players() & (1u << i))) continue;
			const Player candidate = player(i);
			if (!espionage::spy_can_act(candidate.espionage()[1])) continue;
			for (uint32_t j = 2; j < Player::count; ++j) {
				if (j == i || !(game.player_bits() & (1u << j)) || (game.human_players() & (1u << j))) continue;
				if (!(candidate.contact()[j] & Player::has_contact) || candidate.spy()[j] || candidate.unknown_d90()[j]) continue;
				const Player target = player(j);
				if (target.capital() == -1 || the_scenario().governments()[target.government()].immune_to() == espionage::mission::plant_spy)
					continue;
				actor = candidate;
				victim = target;
				break;
			}
		}
		h.require(actor && victim, "An AI spy can plant in a known rival's capital");
		const Espionage spy = actor.espionage()[1];
		const int32_t cost = espionage::cost(spy, espionage::mission::plant_spy, victim.capital());
		h.require(cost > 0, "The mission has a positive price");
		const uint32_t actor_id = actor.id(), victim_id = victim.id();
		constexpr uint32_t spies_caught = 4;
		// start_planting (0x005252f0) prepares the capital's mission;
		// carry_out pays its cost before the chance roll (0x005266a0).
		const auto attempt = [&](const char* name, uint32_t state, int32_t gold) {
			players::set_treasury(actor, gold);
			const int32_t caught_before = victim.relations()[actor_id][spies_caught];
			h.set_game_rng(state);
			h.set_crt_rng(state);
			const bool started = espionage::start_planting(spy, victim_id, gaddr<EspionageChoice>{});
			h.check(name, Record().add("actor", actor_id).add("victim", victim_id).add("chance", spy.chance().get())
			        .add("started", started).add("spent", gold - civ3::players::treasury(actor)).add("spy", actor.spy()[victim_id].get())
			        .add("caught", victim.relations()[actor_id][spies_caught] - caught_before)
			        .hex("rng", h.game_rng()).hex("crt_rng", h.crt_rng()));
		};
		attempt(scenario.name, scenario.random_state, scenario.funded ? cost : cost - 1);
		if (scenario.random_state == 72) attempt("retry_after_capture", 0, cost);
	}
}

void test_sabotage_production(Harness& h) {
constexpr int32_t mission = espionage::mission::sabotage_production;
	constexpr uint32_t spies_caught = 4;
	struct Case {
		const char* name;
		uint32_t random_state;
	};
	// random_int's first two draws in 100 are (0, 65), (9, 4)
	// and (99, 13). Sabotage's exposure threshold is 20, and only
	// succeeding at the mission uses the second draw (0x005283e0).
	for (const Case& scenario : {Case{"undetected", 0}, Case{"caught_after_success", 43}, Case{"caught_on_failure", 72}}) {
		h.load_save("saves/xerxes_rich_rivals_spies.SAV");
		constexpr uint32_t actor_id = 7, victim_id = 4;
		const Player actor = player(actor_id), victim = player(victim_id);
		const Game game = the_game();
		h.require(!(game.human_players() & ((1u << actor_id) | (1u << victim_id))) &&
		          (actor.contact()[victim_id] & Player::has_contact), "Greece knows the AI rival");
		const Espionage spy = actor.espionage()[1];
		h.require(espionage::spy_can_act(spy), "Greece has an Intelligence Agency");
		const int32_t immunity = the_scenario().governments()[victim.government()].immune_to();
		h.require(immunity != mission, "The rival is susceptible to sabotage");
		if (!actor.spy()[victim_id]) {
			h.require(!actor.unknown_d90()[victim_id] && immunity != espionage::mission::plant_spy,
			          "Greece can plant a spy in the rival's capital");
			h.set_game_rng(0);
			espionage::start_planting(spy, victim_id, gaddr<EspionageChoice>{});
		}
		h.require(espionage::can_run(spy, mission, victim_id), "The planted spy can sabotage production");
		// The normal AI mission selects the city itself (0x0044a800).
		const City city = find_city(the_city_list(), players::ai_sabotage_target(actor, victim_id));
		h.require(city && city.shields() > 1, "The chosen city has stored production");
		const int32_t gold = civ3::players::treasury(actor), shields = city.shields();
		const int32_t caught = victim.relations()[actor_id][spies_caught];
		h.set_game_rng(scenario.random_state);
		h.set_crt_rng(scenario.random_state);
		const bool started = espionage::start_sabotage(spy, victim_id, gaddr<EspionageChoice>{});
		h.require(started && civ3::players::treasury(actor) < gold, "The AI spy starts and pays for sabotage");
		h.check(scenario.name, Record().add("actor", actor_id).add("victim", victim_id).add("city", city.id().get())
		        .add("chance", spy.chance().get()).add("spent", gold - civ3::players::treasury(actor)).add("lost_shields", shields - city.shields())
		        .add("caught", victim.relations()[actor_id][spies_caught] - caught).add("spy", actor.spy()[victim_id].get())
		        .hex("rng", h.game_rng()).hex("crt_rng", h.crt_rng()));
	}
}

void test_propaganda_outcomes(Harness& h) {
constexpr int32_t mission = espionage::mission::propaganda;
	constexpr uint32_t greece = 7, rival = 4;
	for (const int32_t advertised_chance : {0, 100}) {
		h.load_save("saves/xerxes_rich_rivals_spies.SAV");
		const Player actor = player(greece), victim = player(rival);
		const Game game = the_game();
		const Scenario scenario = the_scenario();
		const Espionage spy = actor.espionage()[1];
		// This variant leaves the rival's government vulnerable to spies.
		// GOVT reads the selected immune mission at 0x005e3e80, including
		// the default -1 that disables immunity.
		RuleEdits<int32_t> rules;
		rules.set(scenario.governments()[victim.government()].immune_to(), -1);
		h.require(!(game.human_players() & ((1u << greece) | (1u << rival))) &&
		          espionage::spy_can_act(spy),
		          "The AI spy can use propaganda against this rival");
		if (!actor.spy()[rival]) {
			h.require(!actor.unknown_d90()[rival],
			          "Greece can plant a spy in the rival's capital");
			h.set_game_rng(0);
			espionage::start_planting(spy, rival, gaddr<EspionageChoice>{});
		}
		h.require(espionage::can_run(spy, mission, rival), "Greece has planted its spy");
		const int32_t selected = players::ai_propaganda_target(actor, rival);
		const City city = find_city(the_city_list(), selected);
		h.require(city && city.owner() == rival, "The original target scorer chooses a rival city");
		// BIQ CULT loads a propaganda percentage for each culture opinion
		// (0x005e1180), which the original mission reads at 0x00525920.
		for (int32_t i = 0; i < scenario.culture_count(); ++i)
			rules.set(scenario.cultures()[static_cast<uint32_t>(i)].propaganda_chance(), advertised_chance);

		const auto gold = [&] { return int64_t{actor.gold_key().get()} + actor.gold_rest().get(); };
		const int64_t before = gold();
		const int32_t x = city.x(), y = city.y();
		const int32_t population = city.population().size();
		const int32_t unhappiness = city.propaganda_unhappy();
		h.set_game_rng(0);
		h.set_crt_rng(0x7fedcba9);
		const bool started = espionage::start_propaganda(spy, rival, gaddr<EspionageChoice>{});
		h.require(started && gold() < before, "The original mission started and charged the treasury");
		const City result = map::city_at(x, y);
		h.require(static_cast<bool>(result), "The mission leaves a city at the chosen site");
		h.check(advertised_chance == 0 ? "low_chance" : "high_chance", Record()
		        .add("city", selected).add("before_population", population).add("paid", before - gold())
		        .add("chance", spy.chance().get()).add("owner", result.owner().get())
		        .add("unhappiness_added", result.propaganda_unhappy() - unhappiness)
		        .add("has_spy", actor.spy()[rival].get()).hex("rng", h.game_rng()).hex("crt_rng", h.crt_rng()));
	}
}

CIV3_RULE_TEST("trade", "espionage_spread_propaganda", "0x00527fc0", test_propaganda_outcomes);

CIV3_RULE_TEST("trade", "espionage_sabotage_production", "0x005283e0", test_sabotage_production);
CIV3_RULE_TEST("trade", "espionage_plant_spy", "0x00527870", test_planting_spies);
CIV3_RULE_TEST("trade", "espionage_cost", "0x00523e40", test_espionage_prices);
CIV3_RULE_TEST("trade", "player_pact_value", "0x00438650", test_treaty_values);
CIV3_RULE_TEST("trade", "player_apply_deal_item", "0x00502d90", test_gold_deals);
CIV3_RULE_TEST("trade", "player_make_peace", "0x005025b0", test_peace);
CIV3_RULE_TEST("trade", "player_establish_embassy", "0x0056b7d0", test_embassy);
CIV3_RULE_TEST("trade", "player_trade_route_to", "0x0055e9b0", test_trade_routes);
CIV3_RULE_TEST("trade", "player_trade_route_to", "0x0055e9b0", test_trade_embargo);
CIV3_RULE_TEST("trade", "player_hotseat_offer_first", "0x0056b2b0", test_hotseat_trade_table);
CIV3_RULE_TEST("trade", "player_attitude_toward", "0x00440100", test_diplomatic_attitude);
CIV3_RULE_TEST("trade", "player_tech_cost", "0x00569c10", test_research_costs);

} // namespace
