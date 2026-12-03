#include "civ3/test/rules/harness.h"

#include "civ3/game/ai.h"
#include "civ3/game/ai_diplomacy.h"
#include "civ3/game/attitude.h"
#include "civ3/game/biq/building.h"
#include "civ3/game/biq/government.h"
#include "civ3/game/biq/resource.h"
#include "civ3/game/biq/terrain.h"
#include "civ3/game/biq/worker_job.h"
#include "civ3/game/city.h"
#include "civ3/game/game.h"
#include "civ3/game/map.h"
#include "civ3/game/map_generation.h"
#include "civ3/game/map_placement.h"
#include "civ3/game/map_queries.h"
#include "civ3/game/new_game.h"
#include "civ3/game/player.h"
#include "civ3/game/scenario.h"
#include "civ3/game/trade_net.h"
#include "civ3/game/unit.h"
#include "civ3/ui/city_citizens.h"
#include "civ3/ui/main_screen.h"
#include "civ3/game/state.h"
#include "civ3/ui/state.h"

#include <cstdio>
#include <cstdlib>
#include <random>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

using namespace civ3;
using namespace civ3::rule_test;

constexpr uint32_t seed = 0x7fedcba9;

void test_garrison(Harness& h) {
h.load_save("saves/rome_city_wonders.SAV");
	City* washington = map::city_at(civ3::game_state, 48, 56);
	h.require(washington && washington->name.view() == "Washington" && washington->owner == 5,
	          "Washington belongs to the saved AI");
	Player* america = player(civ3::game_state, washington->owner), *rome = player(civ3::game_state, 1);
	h.require(!america->at_war[1], "The two capitals' rulers are at peace");
	const auto count = [&] {
		return map::count_units_at(civ3::game_state, washington->x, washington->y, 3, 1, -1, -1);
	};
	int32_t defender_type = -1;
	for (int32_t i = 0; i < the_scenario().unit_type_count; ++i) {
		biq::UnitType* type = &the_scenario().unit_types[static_cast<uint32_t>(i)];
		if (type->name.view() == "Infantry" && (type->ai_strategies & 2u)) {
			defender_type = i;
			break;
		}
	}
	h.require(defender_type >= 0, "The saved rules contain defensive Infantry");
	const int32_t wanted = washington->defenders_wanted(civ3::game_state);
	h.require(wanted > 2 && count() < wanted - 1,
	          "Washington has room to build to the peacetime garrison threshold");

	// City production reads the shortfall at 0x0042bd50. The fleet
	// uses 0x00435260 to decide whether to leave its harbour guarded.
	const auto check = [&](const char* name) {
		h.set_game_rng(seed);
		h.set_crt_rng(seed);
		const int32_t any = washington->defenders_short(civ3::game_state, -1);
		const int32_t strong = washington->defenders_short(civ3::game_state, defender_type);
		const bool enough = static_cast<bool>(washington->enough_defenders(civ3::game_state));
		h.check(name, Record().add("at_war", america->at_war[1]).add("present", count())
		        .add("wanted", washington->defenders_wanted(civ3::game_state)).add("short_any", any)
		        .add("short_inf", strong).add("enough", enough)
		        .hex("rng", h.game_rng()).hex("crt_rng", h.crt_rng()));
	};
	const auto add = [&](Player* owner, int32_t x, int32_t y) {
		Unit* unit = owner->spawn_unit(civ3::game_state, defender_type, x, y, -1, -1, 1, 0, -1);
		h.require(static_cast<bool>(unit), "The debug creator at 0x004e6cb0 can add Infantry in the saved world");
	};
	check("peacetime_short");
	for (int32_t i = count(); i < wanted - 1; ++i) add(america, washington->x, washington->y);
	h.require(count() == wanted - 1, "The garrison has one less than the requested wartime number");
	check("peacetime_one_fewer");
	rome->declare_war(civ3::game_state, 5, 0);
	add(rome, 46, 54);
	h.require(america->at_war[1] && america->find_enemy_near(civ3::game_state, washington->x, washington->y, true, true, false, false, false, 0x31, static_cast<int32_t*>(nullptr)),
	          "A visible enemy is in range of the wartime garrison check");
	check("war_with_same_garrison");
	add(america, washington->x, washington->y);
	h.require(count() == wanted, "The added Infantry brings the garrison to its threshold");
	check("war_at_threshold");
}

void test_air_risk(Harness& h) {
h.load_save("saves/rome_sam_interception.SAV");
	City* washington = map::city_at(civ3::game_state, 48, 56);
	h.require(washington && washington->name.view() == "Washington" && washington->air_defence(civ3::game_state) > 0,
	          "Washington has a SAM battery");
	IdList* units = &the_unit_list();
	const auto first_aircraft = [&](int32_t owner, const char* name) {
		for (int32_t id = 0; id <= units->last; ++id) {
			Unit* aircraft = find_unit(units, id);
			if (!aircraft || aircraft->owner != owner) continue;
			biq::UnitType* type = &the_scenario().unit_types[static_cast<uint32_t>(aircraft->type)];
			if (type->name.view() == name) return aircraft;
		}
		return static_cast<Unit*>(nullptr);
	};
	Unit* bomber = first_aircraft(1, "Bomber");
	Unit* fighter = first_aircraft(1, "Fighter");
	Unit* interceptor = first_aircraft(washington->owner, "Jet Fighter");
	h.require(bomber && fighter && interceptor, "The saved Roman and American aircraft exist");
	const auto threat = [&](const char* name) {
		h.set_game_rng(seed);
		// AI air defence (0x004579e0) weighs threats at its own airbases.
		const int32_t value = fighter->ai_air_threat_at(civ3::game_state, fighter->x, fighter->y);
		h.check("unit_ai_air_threat_at", "0x0044b100", name, Record().add("threat", value).hex("rng", h.game_rng()));
	};
	const auto danger = [&](const char* name, int32_t x, int32_t y) {
		h.set_game_rng(seed);
		// AI bombardment (0x00456840) weighs the SAM and active
		// interceptors at targets within the bomber's range.
		const int32_t value = bomber->ai_air_danger_at(civ3::game_state, x, y);
		h.check(name, Record().add("danger", value).hex("rng", h.game_rng()));
	};
	threat("airfield_at_peace");
	danger("peace", washington->x, washington->y);
	player(civ3::game_state, 1)->declare_war(civ3::game_state, int32_t{washington->owner}, 0);
	threat("airfield_at_war");
	danger("sam_in_war", washington->x, washington->y);
	// main_screen_orders.cpp uses this state for the Air Superiority order.
	interceptor->set_state(civ3::game_state, 0xf);
	danger("sam_and_interceptor", washington->x, washington->y);
	danger("interceptor_without_sam", 46, 56);
	danger("beyond_interceptor_range", 38, 54);
}

void test_telepad_positions(Harness& h) {
struct Case {
		const char* name;
		int32_t y;
		bool shares_tile;
	};
	constexpr Case cases[] = {
		{"scout_seeks_better_tile", 25, false},
		{"another_telepad_reduces_value", 25, true},
		{"no_better_reachable_tile", 33, false},
	};
	for (const Case& sample : cases) {
		h.load_save("saves/aztecs_telepads.SAV");
		constexpr int32_t scout_type = 2, x = 27, owner = 3;
		Player* rival = player(civ3::game_state, owner);
		biq::UnitType* type = &the_scenario().unit_types[scout_type];
		h.require(type->name.view() == "Scout" && (type->actions[biq::UnitType::special_actions] & 0x4000u),
		          "This scenario's Scout is a telepad");
		// The explorer checks for a better tile when it carries the telepad
		// action (0x004556e6). The debug unit creator can put two of the
		// same player's Scouts on one tile (0x004e6cb0).
		const auto spawn_scout = [&] {
			return rival->spawn_unit(civ3::game_state, scout_type, x, sample.y, -1, -1, 0, 0, -1);
		};
		if (sample.shares_tile) h.require(static_cast<bool>(spawn_scout()), "An existing telepad shares the tile");
		Unit* scout = spawn_scout();
		h.require(static_cast<bool>(scout), "The rival Scout exists");
		h.set_game_rng(seed);
		h.set_crt_rng(seed);
		const int32_t current = scout->ai_tile_value(civ3::game_state, scout->x, scout->y);
		const bool chosen = scout->ai_seek_best_tile(civ3::game_state);
		const int32_t value = chosen ? scout->ai_tile_value(civ3::game_state, scout->goto_x, scout->goto_y) : -1;
		h.check(sample.name, Record().add("current_value", current).add("chosen", chosen).add("state", scout->state)
		        .add("target_x", scout->goto_x).add("target_y", scout->goto_y).add("target_value", value)
		        .hex("rng", h.game_rng()).hex("crt_rng", h.crt_rng()));
	}
}

void test_budget_rates(Harness& h) {
struct Case {
		const char* name;
		const char* save;
		uint32_t ruler;
		bool depleted;
	};
	for (const Case& example : {
	         Case{"peaceful_research", "saves/benchmark_civ3complete.SAV", 2, false},
	         Case{"empty_treasury", "saves/benchmark_civ3complete.SAV", 2, true},
	         Case{"wartime_research", "saves/iroquois_democracy_war_weary.SAV", 4, false},
	         Case{"technologies_gifted", "saves/rome_borders_buildings.SAV", 5, false}}) {
		h.load_save(example.save);
		Player* ruler = player(civ3::game_state, example.ruler);
		h.require(ruler->city_count > 0, "The AI ruler has at least one city");
		// A lump-sum trade can spend the last gold (diplomacy_deals.cpp,
		// apply_deal_item's item_gold). Keep the save's rates and cities.
		if (example.depleted) ruler->set_treasury(0);
		h.set_game_rng(seed);
		const int32_t wars = ruler->war_count(civ3::game_state, true);
		const int32_t expenses = ruler->expenses(civ3::game_state);
		const auto rates = [&] {
			return std::to_string(ruler->tax_rate) + "," + std::to_string(ruler->science_rate)
			       + "," + std::to_string(ruler->luxury_rate);
		};
		const std::string before = rates();
		const int32_t income_before = ruler->compute_income(civ3::game_state);
		// player_balance_rates at 0x00444cc0 transfers tenths between
		// the three rates, recomputing the AI city's yields after each move.
		ruler->balance_rates(civ3::game_state);
		h.check(example.name, Record().add("wars", wars).add("expenses", expenses)
		        .add("research_complete", ruler->research == the_scenario().tech_count).add("rates_before", before)
		        .add("rates_after", rates()).add("income_before", income_before)
		        .add("income_after", ruler->compute_income(civ3::game_state)).hex("rng", h.game_rng()));
	}
}

void test_unit_maintenance(Harness& h) {
struct Fixture {
		const char* name;
		const char* file;
		uint32_t rival;
	};
	for (const Fixture& fixture : {Fixture{"late", "saves/benchmark_civ3complete.SAV", 2},
	                               Fixture{"war", "saves/doomstacked_gog.SAV", 2},
	                               Fixture{"workers", "saves/idle_workers_gog.SAV", 4}}) {
		for (const bool funded : {true, false}) {
			h.load_save(fixture.file);
			Game* game = &the_game();
			Player* ai = player(civ3::game_state, fixture.rival);
			const int32_t owed = ai->units_maintenance(civ3::game_state, ai->government);
			h.require((game->player_bits & (1u << fixture.rival)) && !(game->human_players & (1u << fixture.rival)) &&
			          owed > 0 && ai->difficulty > 0, "The saved AI rival pays unit maintenance");
			// A lump-sum payment can leave exactly the maintenance
			// cost, or one less. 0x0055dfd0 uses that boundary.
			ai->set_treasury(owed - (funded ? 0 : 1));
			const int32_t before = ai->unit_count;
			int32_t chosen = -1;
			h.set_game_rng(seed);
			h.set_crt_rng(seed);
			if (!funded) {
				Unit* unit = ai->unit_to_disband(civ3::game_state);
				h.require(unit && unit->owner == static_cast<int32_t>(fixture.rival), "The AI chooses one of its own units");
				chosen = unit->id;
				h.check("player_unit_to_disband", "0x00445730", fixture.name, Record()
				        .add("player", fixture.rival).add("unit", chosen).add("type", unit->type)
				        .add("x", unit->x).add("y", unit->y).hex("rng", h.game_rng()));
			}
			ai->pay_unit_maintenance(civ3::game_state);
			h.check(std::string(fixture.name) + (funded ? "_funded" : "_short"), Record()
			        .add("player", fixture.rival).add("cost", owed).add("gold", ai->gold_key + ai->gold_rest)
			        .add("units_lost", before - ai->unit_count)
			        .add("chosen_removed", chosen >= 0 && !find_unit(&the_unit_list(), chosen))
			        .hex("rng", h.game_rng()).hex("crt_rng", h.crt_rng()));
		}
	}
}

class OfferList {
public:
	OfferList() : storage_{} {}

	TripleList* list() const { return storage_.get(); }
	std::string terms() const { return terms(list()); }

	static std::string terms(TripleList* offer) {
		std::string result;
		for (TripleNode* item = offer->head; item; item = item->next) {
			if (!result.empty()) result += '/';
			for (uint32_t word = 0; word < 3; ++word) {
				if (word) result += ',';
				result += std::to_string(item->item[word]);
			}
		}
		return result.empty() ? "none" : result;
	}

private:
	ScratchObject<TripleList> storage_;
};

void test_pact_offer(Harness& h) {
const auto attempt = [&](const char* name, Player* from, int32_t to) {
		const OfferList theirs{}, ours{};
		h.set_game_rng(seed);
		// 0x0043d8c0 adds pact terms to both lists after the eligibility
		// and price checks, then may add passage or gold per turn.
		const bool offered = from->ai_offer_pact(civ3::game_state, theirs.list(), ours.list(), to, 1u, 0u);
		h.check(name, Record().add("offered", offered).add("ours", ours.terms())
		        .add("theirs", theirs.terms()).hex("rng", h.game_rng()));
	};
	h.load_save("saves/benchmark_civ3complete.SAV");
	attempt("peaceful_rival", player(civ3::game_state, 2), 1);
	h.load_save("saves/iroquois_democracy_war_weary.SAV");
	attempt("wartime_rival", player(civ3::game_state, 4), 1);
}

void test_passage_offer(Harness& h) {
struct Offer {
		const char* name;
		const char* save;
		uint32_t rival;
	};
	for (const Offer& sample : {
	         Offer{"accepts_passage", "saves/benchmark_civ3complete.SAV", 3},
	         Offer{"third_party_withholds_passage", "saves/doomstacked_gog.SAV", 3},
	         Offer{"terms_value_too_low", "saves/persia_cultures_industrial.SAV", 5},
	     }) {
		h.load_save(sample.save);
		Player* human = player(civ3::game_state, 1), *rival = player(civ3::game_state, sample.rival);
		h.require((human->contact[static_cast<int32_t>(sample.rival)] & Player::has_contact) && !rival->at_war[1] &&
		          rival->would_meet_with(civ3::game_state, 1) &&
		          rival->can_sign_passage(civ3::game_state, 1, 0), "The known rival can discuss passage");
		const OfferList ours{}, theirs{};
		h.set_game_rng(seed);
		h.set_crt_rng(seed);
		const int32_t withholding = human->third_of_relation_3(civ3::game_state, sample.rival);
		// The original diplomacy choice asks the rival with these flags at 0x00508357.
		const bool offered = rival->propose_passage(civ3::game_state, ours.list(), theirs.list(), 1, false, true);
		h.check(sample.name, Record().add("withholding", withholding).add("offered", offered)
		        .add("ours", ours.terms()).add("theirs", theirs.terms()).hex("rng", h.game_rng()).hex("crt_rng", h.crt_rng()));
	}
}

void test_peace_offer(Harness& h) {
const auto offer = [&](const char* name, Player* from) {
		const OfferList ask{}, give{};
		h.set_game_rng(seed);
		h.set_crt_rng(seed);
		// The single-player AI turn (0x00446840) asks the wartime offer
		// to insist, so compensation can be added to the peace treaty.
		const bool offered = from->ai_offer_peace(civ3::game_state, ask.list(), give.list(), 1, true);
		h.check(name, Record().add("proposer", from->id).add("war", from->at_war[1] != 0)
		        .add("offered", offered).add("ask", ask.terms()).add("give", give.terms())
		        .hex("rng", h.game_rng()).hex("crt_rng", h.crt_rng()));
	};
	h.load_save("saves/benchmark_civ3complete.SAV");
	offer("already_at_peace", player(civ3::game_state, 2));
	h.load_save("saves/doomstacked_gog.SAV");
	offer("advancing_rival", player(civ3::game_state, 4));
	h.load_save("saves/trade_freeze.SAV");
	IdList* cities = &the_city_list();
	for (int32_t id = 0; id <= cities->last; ++id) {
		City* city = find_city(cities, id);
		if (!city || city->name.view() != "Vitoria") continue;
		offer("rival_down_to_one_city", player(civ3::game_state, city->owner));
		return;
	}
	h.require(false, "The rival's last city, Vitoria, is present");
}

void test_tribute_demands(Harness& h) {
constexpr uint32_t human_id = 1;
	struct Case {
		const char* name;
		const char* save;
		uint32_t ruler;
	};
	// The peaceful meeting branch at 0x00446840 asks 0x0043b880
	// for terms before deciding whether to present the demand.
	constexpr Case cases[] = {
		{"map_with_capped_gold", "saves/rome_multiplayer.SAV", 5},
		{"technology", "saves/persia_cultures_ancient.SAV", 4},
		{"strategic_resource", "saves/benchmark_civ3complete.SAV", 2},
		{"luxury", "saves/iroquois_growth_limit.SAV", 6},
		{"map_with_empty_treasury", "saves/rome_golden_ages.SAV", 5},
	};
	for (const Case& sample : cases) {
		h.load_save(sample.save);
		Player* ruler = player(civ3::game_state, sample.ruler), *human = player(civ3::game_state, human_id);
		const uint32_t humans = the_game().human_players;
		h.require((humans & (1u << human_id)) && !(humans & (1u << sample.ruler)) &&
		          (ruler->contact[static_cast<int32_t>(human_id)] & Player::has_contact) && !ruler->at_war[static_cast<int32_t>(human_id)] &&
		          ruler->would_meet_with(civ3::game_state, human_id), "The saved AI will meet its human partner in peace");
		const OfferList ask{}, give{};
		h.set_game_rng(seed);
		h.set_crt_rng(seed);
		const bool made = ruler->demand_tribute(civ3::game_state, ask.list(), give.list(), human_id);
		h.check(sample.name, Record().add("ruler", sample.ruler).add("partner_gold", human->gold_key + human->gold_rest)
		        .add("made", made).add("ask", ask.terms()).add("give", give.terms())
		        .hex("rng", h.game_rng()).hex("crt_rng", h.crt_rng()));
	}
}

void test_proposals(Harness& h) {
struct Fixture {
		const char* name;
		const char* file;
		uint32_t rivals[3];
	};
	// The two saves have different map knowledge, spare luxuries and
	// advances. Some offers need gold per turn, cash or a technology.
	for (const Fixture& fixture : {Fixture{"persia", "saves/benchmark_civ3complete.SAV", {2, 5, 8}},
	                               Fixture{"iroquois", "saves/iroquois_growth_limit.SAV", {2, 6, 7}}}) {
		h.load_save(fixture.file);
		Game* game = &the_game();
		for (const uint32_t id : fixture.rivals) {
			Player* ai = player(civ3::game_state, id);
			h.require((game->player_bits & (1u << id)) && (ai->contact[1] & Player::has_contact) && !ai->at_war[1],
			          "The saved rival knows the human and is at peace");
			const auto proposal = [&]<auto Propose>(const char* function, const char* entry) {
				// The single-player negotiation caller (0x00439a10)
				// enables attitude and haggles for unprompted offers.
				for (const bool haggle : {true, false}) {
					const OfferList ask{}, give{};
					h.set_game_rng(seed);
					h.set_crt_rng(seed);
					const bool made = (ai->*Propose)(civ3::game_state, ask.list(), give.list(), 1, haggle, true);
					const std::string name = std::string(fixture.name) + "_" + std::to_string(id)
					                       + (haggle ? "_unprompted" : "_prompted");
					h.check(function, entry, name, Record().add("made", made).add("ask", ask.terms())
					        .add("give", give.terms()).hex("rng", h.game_rng()).hex("crt_rng", h.crt_rng()));
				}
			};
			proposal.operator()<&Player::propose_luxury>("player_ai_propose_luxury", "0x0043c700");
			proposal.operator()<&Player::propose_tech>("player_ai_propose_tech", "0x0043c480");
			proposal.operator()<&Player::propose_map_0>("player_ai_propose_map_0", "0x0043cb50");
			proposal.operator()<&Player::propose_map_1>("player_ai_propose_map_1", "0x0043cd00");
		}
	}
}

void test_loan_offers(Harness& h) {
constexpr const char* fixture = "saves/iroquois_growth_limit.SAV";
	h.load_save(fixture);
	Player* partner = player(civ3::game_state, 1), *lender = player(civ3::game_state, 8);
	h.require((lender->contact[1] & Player::has_contact) && !lender->at_war[1] &&
	          lender->city_count == 2 && partner->compute_income(civ3::game_state) >= 4 &&
	          lender->count_wonders_with_small_flag(civ3::game_state, 8u, nullptr) == 0 &&
	          partner->third_of_relation_1(civ3::game_state, lender->id) == -1,
	          "The saved lender can take repayments and has a reserve of 32");
	struct Case {
		const char* name;
		int32_t gold;
	};
	for (const Case& sample : {Case{"below_city_reserve", 31}, Case{"one_short_of_quarter", 99}, Case{"minimum_loan", 100},
	                            Case{"round_payment_up", 108}, Case{"cannot_pay", 100000}}) {
		// The diplomacy screen asks 0x0043c9b0 for a requested
		// offer's terms with the flags at 0x005080e1 and 0x005080e3.
		// The game's treasury setter is 0x004c2350.
		lender->set_treasury(sample.gold);
		const OfferList ask{}, give{};
		h.set_game_rng(seed);
		h.set_crt_rng(seed);
		const bool made = lender->propose_loan(civ3::game_state, ask.list(), give.list(), partner->id, false, true);
		h.check(sample.name, Record().add("fixture", fixture).add("lender", lender->id).add("lender_cities", lender->city_count)
		        .add("made", made).add("ask", ask.terms()).add("give", give.terms())
		        .hex("rng", h.game_rng()).hex("crt_rng", h.crt_rng()));
	}
}

void test_contact_offers(Harness& h) {
h.load_save("saves/persia_before_first_city.SAV");
	Game* game = &the_game();
	Player* partner = player(civ3::game_state, 1), *proposer = player(civ3::game_state, 2);
	h.require((game->player_bits & (1u << proposer->id)) &&
	          !(game->human_players & (1u << proposer->id)), "The rival is present and AI controlled");
	const uint32_t players = game->player_bits;
	int32_t offered = -1, requested = -1;
	for (int32_t id = 3; id < static_cast<int32_t>(Player::count); ++id) {
		if (!(players & (1u << id)) || (proposer->contact[id] & Player::has_contact) ||
		    (partner->contact[id] & Player::has_contact)) continue;
		if (offered == -1) offered = id;
		else {
			requested = id;
			break;
		}
	}
	h.require(offered >= 3 && requested > offered, "Two other civilizations have yet to be met by either side");
	// The explorer's first meeting uses player_make_contact (0x00501cd0)
	// for both sides. Set up the contact graph before checking any deal.
	proposer->make_contact(civ3::game_state, partner->id, false);
	const auto offer = [&](const char* name) {
		const OfferList ask{}, give{};
		Scratch<int32_t> third(-1);
		h.set_game_rng(seed);
		h.set_crt_rng(seed);
		// Negotiation calls this proposal at 0x0043a215. The same deal
		// lists carry either traded contact and any additional gold.
		const bool made = proposer->propose_communications(civ3::game_state, ask.list(), give.list(), partner->id, false, true, third.ptr());
		h.check(name, Record().add("made", made).add("third", third.get())
		        .add("ask", ask.terms()).add("give", give.terms())
		        .hex("rng", h.game_rng()).hex("crt_rng", h.crt_rng()));
	};
	h.require(!proposer->can_trade_communications(civ3::game_state, partner->id), "The stock early advances cannot trade contacts");
	offer("technology_required");
	// TECH loads the communications flag from a scenario (0x005e85b0).
	// Let an advance already known by Persia permit contact trades.
	Scenario* scenario = &the_scenario();
	constexpr uint32_t trade_communications = 0x10000;
	RuleEdits<uint32_t> rules;
	bool enabled = false;
	for (int32_t id = 0; id < scenario->tech_count; ++id) {
		if (!partner->has_tech(civ3::game_state, id)) continue;
		biq::Tech* tech = &scenario->techs[id];
		rules.set(tech->flags, tech->flags | trade_communications);
		enabled = true;
		break;
	}
	h.require(enabled && proposer->can_trade_communications(civ3::game_state, partner->id),
	          "The variant's advance allows the trade");
	offer("no_new_contacts");
	// The rival has a new contact to offer. Once both sides meet a
	// third civilization, they can exchange the two contacts.
	proposer->make_contact(civ3::game_state, offered, false);
	offer("contact_for_technology");
	partner->make_contact(civ3::game_state, requested, false);
	offer("reciprocal_contacts");
}

void test_trade_markup(Harness& h) {
h.load_save("saves/benchmark_civ3complete.SAV");
	Player* rival = player(civ3::game_state, 2);
	Player* partner = player(civ3::game_state, 1);
	h.require(rival->city_count > 0 && (rival->contact[partner->id] & Player::has_contact),
	          "The saved rival knows the partner");
	struct Case {
		const char* name;
		bool haggle;
		bool attitude;
	};
	// A lump-sum gold trade contributes its amount to the deal. The
	// original markup (0x00438470) may draw before applying attitude.
	for (const Case& example : {Case{"base", false, false}, Case{"haggle", true, false},
	                            Case{"attitude", false, true}, Case{"both", true, true}}) {
		h.set_game_rng(seed);
		const int32_t asked = rival->ai_adjust_value(civ3::game_state, partner->id, 137, example.haggle, example.attitude);
		h.check(example.name, Record().add("asked", asked).hex("rng", h.game_rng()));
	}
}

void test_trade_gold_balance(Harness& h) {
h.load_save("saves/benchmark_civ3complete.SAV");
	Player* rival = player(civ3::game_state, 2);
	Player* partner = player(civ3::game_state, 1);
	h.require(partner->gold_key + partner->gold_rest >= 40 && partner->compute_income(civ3::game_state) >= 3,
	          "The partner can offer enough gold in cash or per turn");
	struct Case {
		const char* name;
		int32_t have;
		bool round_up;
		bool per_turn;
	};
	// This original routine (0x0043a5d0) makes up a deal's gap from
	// available gold. With round-up, it counts stream payments at 90%.
	for (const Case& example : {Case{"cash_round_down", 100, false, false}, Case{"cash_round_up", 100, true, false},
	                            Case{"rounded_payments", 100, true, true}, Case{"already_balanced", 137, true, false}}) {
		Scratch<int32_t> offered, have(example.have), need(137);
		h.set_game_rng(seed);
		rival->ai_add_gold(civ3::game_state, partner->id, offered.ptr(), have.ptr(), need.ptr(), example.round_up, example.per_turn);
		h.check(example.name, Record().add("offered", offered.get()).add("have", have.get()).hex("rng", h.game_rng()));
	}
}

void test_technology_choices(Harness& h) {
h.load_save("saves/idle_workers_war_plan.SAV");
	Game* game = &the_game();
	Player* rival = nullptr;
	for (int32_t i = 2; i < static_cast<int32_t>(Player::count); ++i) {
		if (!(game->player_bits & (1u << i)) || (game->human_players & (1u << i))) continue;
		Player* p = player(civ3::game_state, i);
		if (p->city_count > 0) {
			rival = p;
			break;
		}
	}
	h.require(static_cast<bool>(rival), "An AI rival has cities");
	const int32_t techs = the_scenario().tech_count;
	int32_t candidates = 0;
	for (int32_t tech = 0; tech < techs; ++tech) {
		if (!rival->can_research(civ3::game_state, tech)) continue;
		++candidates;
		// The original converts the weighted tech value at 0x00448bf0
		// (player_ai.cpp). The AI reads it with and without noise. The noisy
		// call advances the game RNG twice for a positive value.
		h.set_game_rng(seed);
		h.set_crt_rng(seed);
		const int32_t research = rival->tech_value(civ3::game_state, tech, true, false);
		const int32_t trade = rival->tech_value(civ3::game_state, tech, false, false);
		const int32_t noisy = rival->tech_value(civ3::game_state, tech, true, true);
		h.check("tech_" + std::to_string(tech), Record().add("research", research)
		        .add("trade", trade).add("noisy", noisy).hex("rng", h.game_rng()).hex("crt_rng", h.crt_rng()));
	}
	h.require(candidates > 0, "The AI rival can research");
}

void test_untradeable_technology(Harness& h) {
h.load_save("saves/rome_borders_buildings.SAV");
	Scenario* s = &the_scenario();
	int32_t philosophy = -1;
	for (int32_t i = 0; i < s->tech_count; ++i) {
		if (s->techs[static_cast<uint32_t>(i)].name.view() == "Philosophy") {
			philosophy = i;
			break;
		}
	}
	h.require(philosophy >= 0, "The standard rules include Philosophy");
	biq::Tech* tech = &s->techs[static_cast<uint32_t>(philosophy)];
	// The BIQ editor can disable trading of an advance. The original
	// multiplies the final value by 1.5 and converts it for this TECH flag
	// (player_ai.cpp, player_ai_tech_value).
	tech->flags |= 0x80000;
	Player* rival = player(civ3::game_state, 2);
	h.require(rival->city_count > 0 && !rival->has_tech(civ3::game_state, philosophy),
	          "A rival with cities can still learn Philosophy");
	for (uint32_t i = 0; i < 4; ++i) {
		const int32_t prerequisite = tech->prerequisites[i];
		if (prerequisite >= 0 && !rival->has_tech(civ3::game_state, prerequisite))
			rival->unlock_technology(civ3::game_state, prerequisite, 0u, 1u, 0u);
	}
	h.require(rival->can_research(civ3::game_state, philosophy), "The rival can research Philosophy");
	h.set_game_rng(seed);
	h.set_crt_rng(seed);
	const int32_t value = rival->tech_value(civ3::game_state, philosophy, true, true);
	h.check("untradeable_philosophy", Record().add("value", value).hex("rng", h.game_rng()).hex("crt_rng", h.crt_rng()));
}

void test_worker_choices(Harness& h) {
h.load_save("saves/rome_worker_jobs.SAV");
	IdList* units = &the_unit_list();
	Unit* worker = nullptr;
	for (int32_t id = 0; id <= units->last; ++id) {
		Unit* unit = find_unit(units, id);
		if (unit && unit->owner == 1 &&
		    the_scenario().unit_types[static_cast<uint32_t>(unit->type)].name.view() == "Worker") {
			worker = unit;
			break;
		}
	}
	h.require(static_cast<bool>(worker), "Roman worker in the worker jobs save");
	IdList* cities = &the_city_list();
	int32_t choices = 0;
	for (int32_t id = 0; id <= cities->last; ++id) {
		City* city = find_city(cities, id);
		if (!city || city->owner != worker->owner) continue;
		for (const uint32_t exact : {0u, 1u}) {
			// Both passes compare weighted food, shields, and commerce via
			// ftol at city_best_worker_tile (0x004362d0, ai_workers.cpp).
			h.set_game_rng(seed);
			h.set_crt_rng(seed);
			const int32_t slot = city->best_worker_tile(civ3::game_state, worker, exact);
			if (slot > 0) ++choices;
			h.check("city_" + std::to_string(id) + "_exact_" + std::to_string(exact),
			        Record().add("slot", slot).hex("rng", h.game_rng()).hex("crt_rng", h.crt_rng()));
		}
	}
	h.require(choices > 0, "Worker can improve at least one city tile");
}

void test_worker_pollution(Harness& h) {
h.load_save("saves/benchmark_civ3complete.SAV");
	Map* map = &the_map();
	Scenario* scenario = &the_scenario();
	constexpr int32_t x = 25, y = 123;
	Tile* target = map::tile_at(civ3::game_state, x, y);
	City* city = map::city_at(civ3::game_state, 26, 120);
	h.require(city && city->name.view() == "Washington" && city->owner > 1,
	          "The pollution fixture contains Washington");
	// City upkeep assigns workers before its pollution roll (0x004b2f80).
	// Washington's roll at seed zero picks the worked tile at (25,123).
	city->assign_citizens(civ3::game_state, 0u);
	h.require(target->city_area == city->id && city->total_pollution(civ3::game_state) == 7,
	          "Washington works the pollution target and can pollute");
	h.require(!target->has_pollution(0u), "The target starts clean");
	h.set_game_rng(0);
	city->spawn_pollution(civ3::game_state);
	h.require(static_cast<bool>(target->has_pollution(0u)), "The normal pollution roll hits the worked tile");

	Player* ruler = player(civ3::game_state, city->owner);
	int32_t worker_type = 0;
	while (worker_type < scenario->unit_type_count &&
	       scenario->unit_types[worker_type].name.view() != "Worker")
		++worker_type;
	h.require(worker_type < scenario->unit_type_count, "The stock rules include Worker");
	// The debug creator (0x004e6cb0) can stack workers in friendly territory.
	const auto spawn = [&](int32_t at_x, int32_t at_y) {
		return ruler->spawn_unit(civ3::game_state, worker_type, at_x, at_y, -1, -1, 1, 0, -1);
	};
	Unit* worker = spawn(city->x, city->y);
	h.require(static_cast<bool>(worker), "The debug creator can place a worker in Washington");
	h.require(ruler->workers_at(civ3::game_state, x, y) == 0, "No worker starts on the affected tile");
	const int32_t pollution_slot = map->neighbor_index(city->x, city->y, x, y, 21);
	h.require(city->instruct_worker(civ3::game_state, x, y, 1u, worker) == biq::WorkerJob::clear_damage + 2,
	          "The tile's original worker order is Clean Up Pollution");
	const auto check = [&](const char* name, Unit* candidate, int32_t expected_here) {
		const int32_t present = ruler->workers_at(civ3::game_state, x, y);
		h.require(present == expected_here, "The original worker count includes those on the tile");
		h.set_game_rng(seed);
		h.set_crt_rng(seed);
		const int32_t selected = city->best_worker_tile(civ3::game_state, candidate, 1u);
		h.check(name, Record().add("city", city->name.view()).add("x", city->x).add("y", city->y)
		        .add("workers_here", present).add("pollution_slot", pollution_slot).add("selected", selected)
		        .hex("rng", h.game_rng()).hex("crt_rng", h.crt_rng()));
	};
	// The original skips a tile claimed by two workers unless the calling
	// worker is already there or bound for it (0x004362d0, 0x0044a1c0).
	check("pollution_unclaimed", worker, 0);
	Unit* already_here = spawn(x, y);
	h.require(static_cast<bool>(already_here), "A worker can move to the polluted tile");
	check("pollution_one_worker", worker, 1);
	h.require(static_cast<bool>(spawn(x, y)), "Two workers can share the same tile");
	check("pollution_two_workers", worker, 2);
	check("pollution_worker_already_there", already_here, 2);
}

void test_resource_roads(Harness& h) {
constexpr const char* save = "saves/rome_multiplayer.SAV";
	h.load_save(save);
	City* city = map::city_at(civ3::game_state, 48, 56);
	h.require(city && city->name.view() == "Washington", "The saved map contains Washington");
	Player* owner = player(civ3::game_state, city->owner);
	constexpr int32_t x = 47, y = 57;
	Tile* target = map::tile_at(civ3::game_state, x, y);
	const int32_t resource = target->resource_visible_to(civ3::game_state, owner->id);
	Scenario* rules = &the_scenario();
	h.require(resource >= 0 && rules->resources[resource].is_tradable() &&
	          !city->has_resource(civ3::game_state, resource) &&
	          !the_trade_net().tile_connected(civ3::game_state, city, x, y),
	          "The American resource is visible, tradable and unconnected");
	int32_t worker_type = 0;
	while (worker_type < rules->unit_type_count && rules->unit_types[worker_type].name.view() != "Worker")
		++worker_type;
	h.require(worker_type < rules->unit_type_count, "The scenario has a Worker type");
	// The debug unit creator (0x004e6cb0) can place a Worker in
	// friendly territory. The worker-order caller supplies the city
	// (0x00454270) and the route picker excludes resources with an
	// assigned worker (0x00454700).
	const auto spawn = [&](int32_t at_x, int32_t at_y) {
		Unit* worker = owner->spawn_unit(civ3::game_state, worker_type, at_x, at_y, -1, -1, 1, 0, -1);
		h.require(static_cast<bool>(worker), "A Worker can be placed on American territory");
		return worker;
	};
	Unit* worker = spawn(city->x, city->y);
	const Scratch<City*> work(city);
	h.set_game_rng(seed);
	h.set_crt_rng(seed);
	h.require(worker->ai_work_resource_route(civ3::game_state, work.ptr()), "The city worker finds the road job");
	h.require(worker->goto_x == x && worker->goto_y == y, "The road order leads to the unconnected resource");
	h.check("roads_from_the_city", Record().add("save", save).add("city", city->name.view())
	        .add("cx", city->x).add("cy", city->y).add("resource", resource)
	        .add("x", worker->goto_x).add("y", worker->goto_y).add("state", worker->state)
	        .hex("rng", h.game_rng()).hex("crt_rng", h.crt_rng()));

	Unit* at_resource = spawn(x, y);
	h.set_game_rng(seed);
	h.set_crt_rng(seed);
	const bool duplicate = at_resource->ai_work_resource_route(civ3::game_state, work.ptr());
	h.check("worker_already_assigned", Record().add("ordered", duplicate)
	        .add("x", at_resource->goto_x).add("y", at_resource->goto_y)
	        .add("state", at_resource->state).hex("rng", h.game_rng()).hex("crt_rng", h.crt_rng()));
}

void test_automated_route_fallback(Harness& h) {
constexpr const char* save = "saves/rome_multiplayer.SAV";
	h.load_save(save);
	MainScreen* screen = &the_main_screen();
	Player* ruler = player(civ3::game_state, 1);
	City* capital = find_city(&the_city_list(), ruler->capital);
	h.require(capital && capital->name.view() == "Rome" && (the_game().human_players & 2),
	          "The saved player controls Rome and its workers");
	Scenario* scenario = &the_scenario();
	int32_t type = 0;
	while (type < scenario->unit_type_count && scenario->unit_types[type].name.view() != "Worker") ++type;
	h.require(type < scenario->unit_type_count, "The scenario has a Worker type");

	// The original debug unit creator can place a Worker in a city
	// (0x004e6cb0). Issue the original trade route order (0x004d9810)
	// and let the worker choose a destination as in its turn (0x00462670).
	const auto assign_worker = [&] {
		Unit* worker = ruler->spawn_unit(civ3::game_state, type, capital->x, capital->y, -1, -1, 1, 0, -1);
		h.require(static_cast<bool>(worker), "The capital can hold a worker");
		screen->auto_trade_routes(worker);
		h.require(worker->state == Unit::trade_routes, "The Worker accepted the trade route order");
		h.set_game_rng(seed);
		h.set_crt_rng(seed);
		worker->auto_trade_routes(civ3::game_state);
		return worker;
	};
	constexpr int32_t first_worker = 1, new_worker = 5;
	Unit* first = assign_worker();
	for (int32_t ordinal = first_worker + 1; ordinal < new_worker; ++ordinal) assign_worker();
	Unit* last = assign_worker();
	const int32_t x = last->goto_x, y = last->goto_y;
	// With the four routes assigned, the original searches again without
	// rejecting assigned targets (0x00462e5f and 0x004630a6).
	h.require(the_map().in_bounds(x, y) && x == first->goto_x && y == first->goto_y,
	          "The fifth worker follows the first worker's assigned route");
	const int32_t workers = ruler->route_workers_to(civ3::game_state, x, y);
	h.check("falls_back_to_assigned_route", Record().add("save", save).add("capital", capital->name.view())
	        .add("first_worker", first_worker).add("new_worker", new_worker).add("workers", workers)
	        .add("x", last->x).add("y", last->y).add("target_x", x).add("target_y", y)
	        .add("state", last->state).hex("rng", h.game_rng()).hex("crt_rng", h.crt_rng()));
}

void test_worker_terrain(Harness& h) {
h.load_save("saves/rome_worker_jobs.SAV");
	IdList* cities = &the_city_list();
	City* rome = find_city(cities, 0), *veii = find_city(cities, 7), *nearby = find_city(cities, 8);
	h.require(rome && veii && nearby, "The worker jobs save contains the three Roman cities");
	struct Site {
		const char* name;
		City* city;
		int32_t x, y;
	};
	for (const Site& site : {Site{"irrigation_preferred", nearby, 53, 43}, Site{"mining_preferred", nearby, 52, 42},
	                        Site{"irrigate_plains", rome, 46, 34}}) {
		Tile* tile = map::tile_at(civ3::game_state, site.x, site.y);
		const int32_t kind = tile->terrain_type();
		// The two passes of city_best_worker_tile use this comparison
		// to choose between irrigation and mining (0x004362d0).
		h.set_game_rng(seed);
		const bool fast = site.city->prefers_irrigation(civ3::game_state, site.x, site.y, kind, 0u);
		const bool exact = site.city->prefers_irrigation(civ3::game_state, site.x, site.y, kind, 1u);
		h.check(site.name, Record().add("terrain", kind).add("fast", fast).add("exact", exact).hex("rng", h.game_rng()));
	}
	for (const Site& site : {Site{"forest_to_grassland", rome, 50, 36}, Site{"marsh_to_grassland", veii, 50, 56},
	                        Site{"grassland_to_forest", rome, 49, 37}}) {
		Tile* tile = map::tile_at(civ3::game_state, site.x, site.y);
		const int32_t kind = tile->terrain_type(), to = tile->terrain_rule_70(civ3::game_state);
		h.require(to >= 0, "The tile's TFRM rule supplies a terrain change");
		// city_instruct_worker (0x00435ba0) tests this comparison
		// before choosing a job that changes the terrain.
		h.set_game_rng(seed);
		const bool fast = site.city->terraform_pays(civ3::game_state, site.x, site.y, kind, to, false);
		const bool exact = site.city->terraform_pays(civ3::game_state, site.x, site.y, kind, to, true);
		h.check("city_ai_terraform_pays", "0x0042bbb0", site.name, Record().add("from", kind).add("to", to)
		        .add("fast", fast).add("exact", exact).hex("rng", h.game_rng()));
	}
}

void test_production_choice(Harness& h) {
h.load_save("saves/rome_city_wonders.SAV");
	IdList* cities = &the_city_list();
	int32_t choices = 0;
	for (int32_t id = 0; id <= cities->last; ++id) {
		City* city = find_city(cities, id);
		if (!city || city->owner <= 1) continue;
		// Each rival uses the city's actual improvements, strategic resources,
		// and buildable types (ai_production.cpp, city_ai_choose_production).
		h.set_game_rng(seed);
		h.set_crt_rng(seed);
		ScratchObject<CityOrder> order;
		city->choose_production(civ3::game_state, order.ptr());
		const int32_t type = order->type;
		const int32_t choice = type == City::nothing ? -1 : order->id;
		h.check("rival_city_" + std::to_string(id), Record().add("owner", city->owner)
		        .add("type", type).add("choice", choice).hex("rng", h.game_rng()).hex("crt_rng", h.crt_rng()));

		h.set_game_rng(seed);
		const int32_t attacker = city->best_attacker(civ3::game_state);
		const int32_t defender = city->best_defender(civ3::game_state, 0u, 0u);
		const int32_t ship = city->best_warship(civ3::game_state);
		const int32_t shortfall = city->defenders_short(civ3::game_state, -1);
		h.check("city_best_defender", "0x00434d50", "rival_city_" + std::to_string(id),
		        Record().add("attacker", attacker).add("defender", defender).add("warship", ship)
		        .add("defenders_short", shortfall).hex("rng", h.game_rng()));
		++choices;
	}
	h.require(choices > 0, "Saved rival cities present");
}

void test_governor_assignment(Harness& h) {
constexpr uint32_t manages_citizens = 1u, emphasises_food = 2u, emphasises_shields = 4u;
	struct Setting {
		const char* name;
		uint32_t governor;
		uint32_t reassign;
	};
	for (const Setting& setting : {Setting{"keep_manual", 0u, 0u}, Setting{"reassign_from_city_centre", 0u, 1u},
	                              Setting{"manage_food", manages_citizens | emphasises_food, 0u},
	                              Setting{"manage_shields", manages_citizens | emphasises_shields, 0u}}) {
		h.load_save("saves/iroquois_growth_limit.SAV");
		City* city = find_city(&the_city_list(), player(civ3::game_state, 1)->capital);
		h.require(city && city->name.view() == "Salamanca", "The saved capital is Salamanca");
		Map* map = &the_map();
		const auto location = [&](int32_t index) {
			Scratch<int32_t> dx, dy;
			map::neighbor_offset(index, dx.ptr(), dy.ptr());
			return std::pair{map->wrap_x(city->x + dx.get()),
			                 map->wrap_y(city->y + dy.get())};
		};
		city->set_governor(0u);
		const int32_t worst = city->worst_worked_tile(civ3::game_state);
		h.require(worst > 0, "The saved city is already working tiles");
		const int32_t specialists = city->population.specialists;
		// Clicking a worked tile (city_toggle_tile, 0x004bb950) turns
		// its worker into a specialist when the governor is disabled.
		ui::city_toggle_tile(city, worst);
		h.require(city->population.specialists == specialists + 1, "The click adds a specialist");
		// The governor's settings (Governor::apply) use the same bits
		// the assignment reads. The city-centre click passes 1.
		city->set_governor(setting.governor);
		h.set_game_rng(seed);
		h.set_crt_rng(seed);
		const auto [candidate_x, candidate_y] = location(worst);
		const int32_t free_value = city->ai_tile_value(civ3::game_state, candidate_x, candidate_y, 0);
		h.check("city_ai_tile_value", "0x0042b670", setting.name,
		        Record().add("tile", worst).add("free_value", free_value).hex("rng", h.game_rng()));
		city->assign_citizens(civ3::game_state, setting.reassign);
		uint32_t worked = 0;
		for (int32_t index = 1; index < 21; ++index) {
			const auto [x, y] = location(index);
			if (!map->in_bounds(x, y)) continue;
			if (map::tile_at(civ3::game_state, x, y)->city_area == city->id)
				worked |= 1u << index;
		}
		h.check(setting.name, Record().add("specialists", city->population.specialists)
		        .hex("worked", worked).add("food", city->yields[City::food_surplus])
		        .add("shields", city->yields[City::shields_net]).hex("rng", h.game_rng()).hex("crt_rng", h.crt_rng()));
	}
}

void test_power_plant_replacement(Harness& h) {
for (const bool grant_hydro : {false, true}) {
		h.load_save("saves/rome_multiplayer.SAV");
		City* city = map::city_at(civ3::game_state, 29, 55);
		Game* game = &the_game();
		h.require(city && city->name.view() == "Madrid" && !(game->human_players & (1u << city->owner)),
		          "Madrid is an AI city");
		Player* owner = player(civ3::game_state, city->owner);
		Scenario* scenario = &the_scenario();
		const auto building = [&](std::string_view name) {
			for (int32_t i = 0; i < scenario->building_count; ++i)
				if (scenario->buildings[static_cast<uint32_t>(i)].name.view() == name) return i;
			return -1;
		};
		const int32_t factory = building("Factory"), coal = building("Coal Plant");
		const int32_t hydro = building("Hydro Plant"), hoover = building("Hoover Dam");
		h.require(factory >= 0 && coal >= 0 && hydro >= 0 && hoover >= 0 &&
		          game->wonder_city(hoover) == -1,
		          "The game has the stock power plants and the dam is unbuilt");
		// City Form's debug B command adds these buildings through the same
		// quiet call (0x0041f6d0). Hoover Dam grants Hydro Plants in its area.
		city->add_or_remove_improvement(civ3::game_state, factory, 1u, 1u);
		city->add_or_remove_improvement(civ3::game_state, coal, 1u, 1u);
		if (grant_hydro) city->add_or_remove_improvement(civ3::game_state, hoover, 1u, 1u);
		const bool free_hydro = city->has_improvement(civ3::game_state, hydro, true);
		h.require(free_hydro == grant_hydro &&
		          !city->has_improvement(civ3::game_state, hydro, false) &&
		          city->has_improvement(civ3::game_state, coal, false), "Coal is owned and the grant supplies Hydro");
		const auto treasury = [&] { return int64_t{owner->gold_key} + owner->gold_rest; };
		const int64_t before = treasury();
		h.set_game_rng(seed);
		h.set_crt_rng(seed);
		// The AI's city upkeep calls the replacement-sale slot (0x00433d40).
		city->sell_replaced(civ3::game_state);
		h.check(grant_hydro ? "wonder_replaces_owned_plant" : "keeps_plant_without_wonder", Record()
		        .add("paid", treasury() - before).add("owns_coal", city->has_improvement(civ3::game_state, coal, false))
		        .add("has_hydro", city->has_improvement(civ3::game_state, hydro, true))
		        .add("net_shields", city->yields[City::shields_net])
		        .hex("rng", h.game_rng()).hex("crt_rng", h.crt_rng()));
	}
}

void test_unit_treasury_value(Harness& h) {
h.load_save("saves/benchmark_civ3complete.SAV");
	City* city = find_city(&the_city_list(), 2);
	h.require(static_cast<bool>(city), "Saved rival city present");
	Player* owner = player(civ3::game_state, city->owner);
	ScratchObject<CityOrder> order;
	city->cheapest_defender_order(civ3::game_state, order.get());
	h.require(order->type == City::unit, "Saved city can build a defender");
	const int32_t choice = order->id;
	biq::UnitType* type = &the_scenario().unit_types[static_cast<uint32_t>(choice)];
	const int32_t cost = type->shield_cost / 10;
	h.require(cost > 0, "Chosen unit has a positive shield cost");
	h.check("city_cheapest_defender_order", "0x0042bee0", "rival_city", Record()
	        .add("city", city->id).add("unit", choice).add("cost", cost));
	// city_ai_unit_value (0x0042c030) changes its weighting at cost
	// divided by treasury of 1.0 and 0.3. Set treasury by the game's
	// setter to the three reachable bands using the same buildable unit.
	for (const int32_t gold : {cost, 2 * cost, 4 * cost}) {
		owner->set_treasury(gold);
		h.set_game_rng(seed);
		const int32_t value = city->unit_value(civ3::game_state, choice);
		h.check("gold_" + std::to_string(gold), Record().add("unit", choice).add("gold", gold)
		        .add("value", value).hex("rng", h.game_rng()));
	}
}

void test_ai_rush_unit(Harness& h) {
constexpr const char* save = "saves/xerxes_espionage.SAV";
	h.load_save(save);
	constexpr int32_t id = 39;
	City* city = find_city(&the_city_list(), id);
	h.require(city && city->name.view() == "Tsingtao" &&
	          !(the_game().human_players & (1u << city->owner)), "The saved AI controls Tsingtao");
	Player* ruler = player(civ3::game_state, city->owner);
	const int32_t government = ruler->government;
	h.require(the_scenario().governments[government].hurrying == biq::Government::paid,
	          "The government hurries with gold");
	const int32_t before = city->shields;
	h.require(before > 0 && city->order.type == City::unit, "Tsingtao already has shields toward a unit");
	// The trade transfer (0x004c2350) can fund the AI's treasury.
	// When an AI declares war (0x00448790), its cities use the
	// production-and-hurry slot (0x00436a10).
	constexpr int32_t standing_gold = 3000;
	ruler->set_treasury(standing_gold);
	h.set_game_rng(seed);
	h.set_crt_rng(seed);
	city->rush_unit(civ3::game_state);
	const int32_t spent = standing_gold - (ruler->gold_key + ruler->gold_rest);
	h.check("paid_rush_unit", Record().add("save", save).add("city", city->name.view())
	        .add("id", id).add("owner", ruler->id).add("cities", ruler->city_count)
	        .add("unit_type", city->order.id).add("before", before)
	        .add("shields", city->shields).add("gold_spent", spent)
	        .hex("rng", h.game_rng()).hex("crt_rng", h.crt_rng()));
}

void test_rush_interest_reserve(Harness& h) {
for (const int32_t extra_gold : {0, 1}) {
		h.load_save("saves/xerxes_espionage.SAV");
		IdList* cities = &the_city_list();
		City* city = find_city(cities, 39);
		h.require(city && city->name.view() == "Tsingtao" && city->shields > 0 && city->order.type == City::unit,
		          "Tsingtao starts producing a unit");
		Player* ruler = player(civ3::game_state, city->owner);
		City* capital = find_city(cities, ruler->capital);
		Scenario* scenario = &the_scenario();
		const int32_t government = ruler->government;
		h.require(capital && scenario->governments[government].hurrying == biq::Government::paid,
		          "The ruler has a capital and pays gold to hurry");
		int32_t building = 0;
		while (building < scenario->building_count && scenario->buildings[building].name.view() != "Wall Street")
			++building;
		h.require(building < scenario->building_count, "The standard rules contain Wall Street");
		const auto interest_wonders = [&] {
			return ruler->count_wonders_with_small_flag(civ3::game_state, biq::Building::treasury_interest, nullptr);
		};
		// The debug City Form's B command adds the improvement at 0x0041fd06.
		if (!interest_wonders()) capital->add_or_remove_improvement(civ3::game_state, building, 1u, 1u);
		h.require(interest_wonders() == 1, "Wall Street is the ruler's only interest wonder");

		// For one interest wonder, 0x00436b86 requires more than 16 gold per city plus 1000.
		const int32_t reserve = ruler->city_count * 16 + 1000;
		const int32_t balance = reserve + extra_gold;
		ruler->set_treasury(balance);
		h.set_game_rng(seed);
		h.set_crt_rng(seed);
		city->rush_unit(civ3::game_state);
		const int32_t spent = balance - (ruler->gold_key + ruler->gold_rest);
		h.check(extra_gold ? "one_gold_above_interest_reserve" : "exact_interest_reserve",
		        Record().add("reserve", reserve).add("balance", balance).add("gold_spent", spent)
		        .add("shields", city->shields).add("unit_type", city->order.id)
		        .hex("rng", h.game_rng()).hex("crt_rng", h.crt_rng()));
	}
}

void test_production_wonder(Harness& h) {
struct Case {
		const char* name;
		const char* save;
		int32_t city;
		int32_t other;
	};
	// The benchmark save has rival cities already building wonders.
	// 0x00436d10 can transfer an eligible wonder to a city with more
	// shields. With no transfer it uses the eight-turn shield threshold.
	constexpr Case cases[] = {
		{"takes_wonder_and_reassigns_donor", "saves/benchmark_civ3complete.SAV", 11, 6},
		{"takes_wonder_and_draws_for_donor", "saves/benchmark_civ3complete.SAV", 40, 3},
		{"keeps_wonder_in_other_city", "saves/benchmark_civ3complete.SAV", 20, 6},
		{"at_eight_turns", "saves/rome_multiplayer.SAV", 3, -1},
		{"below_eight_turns", "saves/rome_multiplayer.SAV", 2, -1},
	};
	for (const Case& sample : cases) {
		h.load_save(sample.save);
		IdList* cities = &the_city_list();
		City* city = find_city(cities, sample.city);
		h.require(city && !(the_game().human_players & (1u << city->owner)), "The saved city belongs to an AI player");
		City* other = sample.other < 0 ? nullptr : find_city(cities, sample.other);
		h.require(sample.other < 0 || (other && other->owner == city->owner), "Both cities have the same owner");
		Record result;
		result.add("city", sample.city).add("shields", city->shields_toward_order())
		      .add("shields_per_turn", city->yields[City::shields_net])
		      .add("before_type", city->order.type).add("before_order", city->order.id);
		if (other) {
			result.add("other_city", sample.other).add("other_shields", other->shields_toward_order())
			      .add("other_before", other->order.id);
		}
		h.set_game_rng(seed);
		h.set_crt_rng(seed);
		city->take_wonder(civ3::game_state);
		result.add("after_type", city->order.type).add("after_order", city->order.id);
		if (other) result.add("other_after_type", other->order.type).add("other_after", other->order.id);
		h.check(sample.name, result.hex("rng", h.game_rng()).hex("crt_rng", h.crt_rng()));
	}
}

void test_city_sites(Harness& h) {
h.load_save("saves/rome_borders_buildings.SAV");
	Map* map = &the_map();
	Game* game = &the_game();
	bool own_city = false, foreign = false, open = false;
	for (int32_t y = 0; y < map->height && !(own_city && foreign && open); ++y) {
		for (int32_t x = y & 1; x < map->width && !(own_city && foreign && open); x += 2) {
			Tile* tile = map::tile_at(civ3::game_state, x, y);
			if (tile->is_water()) continue;
			const int32_t owner = tile->get_territory();
			const bool has_city = tile->has_city();
			const char* name;
			if (!own_city && owner == 1 && has_city) {
				name = "occupied_city";
				own_city = true;
			} else if (!foreign && owner > 1 && !has_city) {
				name = "foreign_territory";
				foreign = true;
			} else if (!open && owner == 0 && !has_city && tile->unit == -1 &&
			           !map->city_site_blocked(civ3::game_state, x, y, 1, true)) {
				name = "open_land";
				open = true;
			} else {
				continue;
			}
			// Settlers score a site for their owner. The separate map
			// slot scores starting sites without a player (0x005d3830).
			h.set_game_rng(seed);
			const int32_t value = game->city_site_value(civ3::game_state, x, y, 1, false, static_cast<int32_t*>(nullptr));
			h.check(name, Record().add("x", x).add("y", y).add("value", value)
			        .hex("rng", h.game_rng()));
		}
	}
	h.require(own_city && foreign && open, "Saved map has all three site types");
}

void test_site_radius(Harness& h) {
const auto score = [&](const char* name, int32_t x, int32_t y, int32_t owner) {
		h.set_game_rng(seed);
		const int32_t value = the_game().city_site_value(civ3::game_state, x, y, owner, false, static_cast<int32_t*>(nullptr));
		h.check(name, Record().add("x", x).add("y", y).add("owner", owner).add("value", value)
		        .hex("rng", h.game_rng()));
	};
	// 0x0044258c excludes sites with a city in the first 25 tiles.
	// 0x0044262d excludes four foreign tiles outside the first ring.
	h.load_save("saves/rome_borders_buildings.SAV");
	score("city_in_radius", 48, 52, 5);
	score("three_foreign_tiles", 46, 60, 5);
	score("four_foreign_tiles", 48, 62, 5);
	// 0x00442640 excludes sites that overlap ten or more tiles of
	// other cities' workable areas, even without a city in the radius.
	h.load_save("saves/benchmark_civ3complete.SAV");
	score("nine_city_area_tiles", 98, 36, 1);
	score("ten_city_area_tiles", 117, 29, 1);
}

struct SiteDetails {
	int32_t values[11];
	CIV3_FIELDS(values)
};
static_assert(sizeof(SiteDetails) == 44);

void test_site_advice_details(Harness& h) {
h.load_save("saves/persia_before_first_city.SAV");
	IdList* units = &the_unit_list();
	for (int32_t id = 0; id <= units->last; ++id) {
		Unit* settler = find_unit(units, id);
		if (!settler || settler->owner != 1) continue;
		biq::UnitType* type = &the_scenario().unit_types[settler->type];
		if (type->name.view() != "Settler") continue;
		// The tutorial asks for the score and details at the settler's
		// own position using a zeroed eleven-word buffer (0x005b1050).
		const ScratchObject<SiteDetails> details{};
		h.set_game_rng(seed);
		const int32_t value = the_game().city_site_value(civ3::game_state, settler->x, settler->y, settler->owner, false, reinterpret_cast<int32_t*>(details.ptr()));
		h.require(value > 0, "The settler's starting tile is a valid city site");
		auto& values = details->values;
		h.check("tutorial_settler_details", Record().add("x", settler->x).add("y", settler->y)
		        .add("value", value).add("food", values[0]).add("shields", values[1])
		        .add("commerce", values[2]).add("fresh_water", values[3]).add("sea", values[4])
		        .add("luxuries", values[5]).add("food_shields", values[6]).add("food_commerce", values[7])
		        .add("rich", values[8]).add("some", values[9]).add("barren", values[10])
		        .hex("rng", h.game_rng()));
		return;
	}
	h.require(false, "Persia has a settler before its first city");
}

void test_start_sites(Harness& h) {
h.load_save("saves/rome_borders_buildings.SAV");
	Map* map = &the_map();
	struct Site {
		const char* name;
		int32_t x;
		int32_t y;
	};
	// The original map slot uses the stricter rating, without a player.
	// Water on the tile skips the reductions at 0x004431c3/0x004431d3.
	// Desert adds a second reduction at 0x0044324c.
	constexpr Site sites[] = {
		{"fresh_water", 24, 80},
		{"near_water", 26, 68},
		{"distant_water", 38, 62},
		{"fresh_water_desert", 80, 56},
	};
	for (const Site& site : sites) {
		h.set_game_rng(seed);
		const int32_t value = map->city_site_value(civ3::game_state, site.x, site.y);
		h.check(site.name, Record().add("x", site.x).add("y", site.y).add("value", value).hex("rng", h.game_rng()));
	}
	// These tiles are from a freshly generated world, before any city
	// occupies the land. The low score is still a valid site.
	h.load_save("saves/persia_before_first_city.SAV");
	Map* first_map = &the_map();
	// 0x00442c7c rejects unimprovable terrain. The original divides for
	// adjacent water (0x00442d51), missing luxury (0x00442e21), and
	// surrounding jungle (0x00442ef2), then checks food and shield
	// thresholds at 0x00443152 and 0x00443168.
	constexpr Site starting_sites[] = {
		{"unsettled_grassland", 27, 17},
		{"unsettled_ocean", 4, 4},
		{"jungle_cannot_irrigate", 20, 42},
		{"coast_with_luxury", 26, 24},
		{"inland_with_luxury", 27, 73},
		{"inland_without_luxury", 70, 80},
		{"surrounding_jungle", 19, 43},
		{"no_good_food_tiles", 85, 69},
		{"one_good_food_tile", 49, 37},
		{"one_good_shield_tile", 78, 74},
		{"two_good_shield_tiles", 84, 70},
	};
	for (const Site& site : starting_sites) {
		Tile* tile = map::tile_at(civ3::game_state, site.x, site.y);
		h.set_game_rng(seed);
		const int32_t value = first_map->city_site_value(civ3::game_state, site.x, site.y);
		h.check(site.name, Record().add("x", site.x).add("y", site.y).add("value", value)
		        .add("terrain", tile->terrain_type()).hex("rng", h.game_rng()));
	}
}

void test_irrigable_starting_terrain(Harness& h) {
h.load_save("saves/persia_before_first_city.SAV");
	Map* map = &the_map();
	struct Site {
		const char* name;
		uint32_t terrain;
		int32_t x;
		int32_t y;
	};
	constexpr Site sites[] = {
		{"irrigable_jungle", biq::Terrain::jungle, 20, 42},
		{"irrigable_tundra", biq::Terrain::tundra, 75, 85},
	};
	for (const Site& site : sites) {
		Tile* tile = map::tile_at(civ3::game_state, site.x, site.y);
		biq::Terrain* terrain = &the_scenario().terrains[site.terrain];
		h.require(static_cast<uint32_t>(tile->terrain_type()) == site.terrain, "The saved tile has the expected terrain");
		// The TERR reader accepts these yields at 0x00596490. Irrigation
		// passes 0x00442c7c, so the original scores Jungle and Tundra
		// with their reductions at 0x00443212 and 0x00443287.
		RuleEdits<int32_t> rules;
		rules.set(terrain->irrigation_bonus, 1);
		rules.set(terrain->food, 2);
		rules.set(terrain->shields, 1);
		h.require(tile->irrigation_bonus(civ3::game_state) == 1, "The scenario permits irrigation here");
		h.set_game_rng(seed);
		h.set_crt_rng(seed);
		const int32_t score = map->city_site_value(civ3::game_state, site.x, site.y);
		h.require(score > 1, "The site reaches the terrain reductions above the score floor");
		h.check(site.name, Record().add("x", site.x).add("y", site.y).add("terrain", site.terrain)
		        .add("score", score).hex("rng", h.game_rng()).hex("crt_rng", h.crt_rng()));
	}
}

void test_island_without_site(Harness& h) {
h.load_save("saves/pacific_stealth_attack.SAV");
	// City production passes its own landmass (0x0042c8a0). The
	// island holding city 19 has no eligible second site for its owner.
	City* city = find_city(&the_city_list(), 19);
	h.require(static_cast<bool>(city), "Saved island city is present");
	const int32_t landmass = map::tile_at(civ3::game_state, city->x, city->y)->get_landmass();
	Player* owner = player(civ3::game_state, city->owner);
	h.set_game_rng(seed);
	const bool available = owner->landmass_has_site(civ3::game_state, landmass);
	h.check("occupied_island", Record().add("owner", owner->id).add("landmass", landmass)
	        .add("available", available).hex("rng", h.game_rng()));
}

void test_chokepoint_score(Harness& h) {
h.load_save("saves/persia_before_first_city.SAV");
	Map* map = &the_map();
	constexpr int32_t cx = 62, cy = 8, x_radius = 14, y_radius = 8;
	for (int32_t y = cy - y_radius; y <= cy + y_radius; ++y) {
		for (int32_t x = cx - x_radius + (y & 1); x <= cx + x_radius; x += 2) {
			Tile* tile = map::tile_at(civ3::game_state, x, y);
			h.require(tile->is_water() && tile->get_resource() == -1 &&
			          map::count_units_at(civ3::game_state, x, y, 0, -1, -1, -1) == 0,
			          "The saved water around the custom island is clear");
		}
	}
	// The tile's terrain slot (0x128) also paints the custom world's
	// terrain, then the original finds and marks its landmasses.
	for (int32_t y = cy - 5; y <= cy + 5; ++y) {
		for (int32_t x = cx - 12 + (y & 1); x <= cx + 12; x += 2) {
			if (x > cx - 2 && x < cx + 2 && (x != cx || y != cy)) continue;
			map::tile_at(civ3::game_state, x, y)->set_terrain_at(civ3::game_state, Tile::grassland, x, y);
		}
	}
	map->find_landmasses(civ3::game_state);
	map->mark_chokepoints(civ3::game_state);
	Tile* bridge = map::tile_at(civ3::game_state, cx, cy);
	h.require(!bridge->is_water() && bridge->is_chokepoint(), "The original marks the one-tile land bridge");
	h.set_game_rng(seed);
	h.set_crt_rng(seed);
	// The settler's site scorer adds four for this path (0x004426c0).
	const int32_t value = the_game().city_site_value(civ3::game_state, cx, cy, 1, false, static_cast<int32_t*>(nullptr));
	h.require(value > 0, "The bridge remains a legal city site");
	h.check("land_chokepoint", Record().add("x", cx).add("y", cy).add("value", value)
	        .hex("rng", h.game_rng()).hex("crt_rng", h.crt_rng()));
}

void test_first_settler(Harness& h) {
h.load_save("saves/persia_before_first_city.SAV");
	Map* map = &the_map();
	Game* game = &the_game();
	Scenario* scenario = &the_scenario();
	IdList* units = &the_unit_list();
	for (int32_t id = 0; id <= units->last; ++id) {
		Unit* settler = find_unit(units, id);
		if (!settler) continue;
		const uint32_t owner_id = settler->owner;
		if (owner_id == 0 || (game->human_players & (1u << owner_id))) continue;
		Player* owner = player(civ3::game_state, owner_id);
		biq::UnitType* type = &scenario->unit_types[static_cast<uint32_t>(settler->type)];
		if (owner->city_count != 0 || type->name.view() != "Settler") continue;
		const int32_t x = settler->x, y = settler->y, settler_type = settler->type;
		// The AI's first-city branch at 0x0045f630 checks that its
		// starting tile permits founding before the site search.
		h.require(!map->city_site_blocked(civ3::game_state, x, y, owner_id, true),
		          "Rival's first settler can found on its starting tile");
		h.set_game_rng(seed);
		h.set_crt_rng(seed);
		settler->ai_move_settler(civ3::game_state);
		City* city = map::city_at(civ3::game_state, x, y);
		h.check("first_city", Record().add("owner", owner_id).add("x", x).add("y", y)
		        .add("cities", owner->city_count).add("capital", city && owner->capital == city->id)
		        .add("settler_survives", static_cast<bool>(find_unit(units, id)))
		        .hex("rng", h.game_rng()).hex("crt_rng", h.crt_rng()));
		h.require(city && (owner->flags & 4u), "The rival founds its capital and can expand");
		// A built settler starts at its own city. The debug unit creator
		// can supply it without taking more turns in the saved world.
		Unit* second = owner->spawn_unit(civ3::game_state, settler_type, x, y, -1, -1, 1, 0, -1);
		h.require(static_cast<bool>(second), "The next settler starts in the capital");
		const int32_t second_id = second->id;
		h.set_game_rng(seed);
		h.set_crt_rng(seed);
		// 0x0045f630 scores nearby land that a path reaches in time,
		// then takes one step towards the chosen site.
		second->ai_move_settler(civ3::game_state);
		Unit* after = find_unit(units, second_id);
		h.require(after && (after->x != x || after->y != y), "The second settler leaves the capital");
		h.check("leaves_for_next_city", Record().add("owner", owner_id).add("capital_x", x).add("capital_y", y)
		        .add("step_x", after->x).add("step_y", after->y)
		        .add("target_x", after->target_x).add("target_y", after->target_y)
		        .add("cities", owner->city_count).hex("rng", h.game_rng()).hex("crt_rng", h.crt_rng()));
		return;
	}
	h.require(false, "Save has a rival's first settler before the first AI turn");
}

void test_settler_in_full_empire(Harness& h) {
for (const bool can_grow : {false, true}) {
		h.load_save("saves/benchmark_civ3complete.SAV");
		Scenario* scenario = &the_scenario();
		int32_t settler_type = -1;
		for (int32_t type = 0; type < scenario->unit_type_count; ++type) {
			if (scenario->unit_types[static_cast<uint32_t>(type)].name.view() == "Settler") {
				settler_type = type;
				break;
			}
		}
		h.require(settler_type >= 0, "The default rules include a settler");
		IdList* cities = &the_city_list();
		bool checked = false;
		for (int32_t id = 0; id <= cities->last; ++id) {
			City* city = find_city(cities, id);
			if (!city) continue;
			Player* owner = player(civ3::game_state, city->owner);
			if (the_game().human_players & (1u << owner->id)) continue;
			const int32_t optimal = owner->optimal_city_count(civ3::game_state);
			if (owner->city_count < 2 * optimal && (owner->flags & 4u)) continue;
			if (city->not_capped_or_starving(civ3::game_state) != can_grow) continue;
			// A built settler starts in its owner's city. The city-count
			// and expansion checks at 0x0045f6ca/0x0045f6e4 send it to
			// the city's growth check instead of the site search.
			Unit* settler = owner->spawn_unit(civ3::game_state, settler_type, city->x, city->y, -1, -1, 1, 0, -1);
			h.require(static_cast<bool>(settler), "Settler is in an established rival city");
			const int32_t settler_id = settler->id, before = city->population.size;
			h.set_game_rng(seed);
			h.set_crt_rng(seed);
			settler->ai_move_settler(civ3::game_state);
			h.check(can_grow ? "join_city" : "disband_in_city", Record().add("city", id)
			        .add("population_added", city->population.size - before)
			        .add("settler_survives", static_cast<bool>(find_unit(&the_unit_list(), settler_id)))
			        .hex("rng", h.game_rng()).hex("crt_rng", h.crt_rng()));
			checked = true;
			break;
		}
		h.require(checked, "Saved rival city exercises the expected growth branch");
	}
}

void test_city_targets(Harness& h) {
struct Case {
		const char* name;
		const char* save;
		bool wartime;
	};
	for (const Case& example : {Case{"peace", "saves/benchmark_civ3complete.SAV", false},
	                            Case{"war", "saves/doomstacked_gog.SAV", true}}) {
		h.load_save(example.save);
		Player* human = player(civ3::game_state, 1);
		City* capital = find_city(&the_city_list(), human->capital);
		h.require(static_cast<bool>(capital), "The human ruler's capital is present");
		const int32_t landmass = map::tile_at(civ3::game_state, capital->x, capital->y)->get_landmass();
		Player* rival = nullptr;
		for (uint32_t id = 2; id < Player::count; ++id) {
			if (!(the_game().player_bits & (1u << id)) || (the_game().human_players & (1u << id))) continue;
			Player* candidate = player(civ3::game_state, id);
			if (candidate->city_count <= 0 || static_cast<bool>(candidate->at_war[human->id]) != example.wartime) continue;
			rival = candidate;
			break;
		}
		h.require(static_cast<bool>(rival), "A saved AI has the expected war relation");
		// Both selectors consider rivals at war or under a war plan.
		// 0x004487f0 ranks by defence, 0x00443f80 also weighs the attack.
		h.set_game_rng(seed);
		const int32_t weakest = rival->weakest_target_city(civ3::game_state, landmass);
		const int32_t best = rival->best_target_city(civ3::game_state, landmass);
		h.check(example.name, Record().add("rival", rival->id).add("landmass", landmass)
		        .add("weakest", weakest).add("best", best).hex("rng", h.game_rng()));
	}
}

void test_leader_choices(Harness& h) {
h.load_save("saves/rome_unit_actions.SAV");
	IdList* list = &the_unit_list();
	int32_t leaders = 0;
	for (int32_t id = 0; id <= list->last; ++id) {
		Unit* unit = find_unit(list, id);
		if (!unit || unit->owner != 1 || !unit->has_ability(civ3::game_state, biq::UnitType::great_leader)) continue;
		// This fixture has a leader of each original kind, in a city
		// with enough cities in its empire to support an army.
		h.set_game_rng(seed);
		const bool army = unit->ai_can_form_army(civ3::game_state);
		const bool science = unit->ai_can_start_science_age(civ3::game_state);
		h.check("leader_" + std::to_string(id), Record().add("kind", unit->leader_kind)
		        .add("form_army", army).add("start_science_age", science).hex("rng", h.game_rng()));
		++leaders;
	}
	h.require(leaders == 3, "Saved military, scientific, and kindless leaders present");
}

void test_government_choices(Harness& h) {
h.load_save("saves/benchmark_civ3complete.SAV");
	Scenario* scenario = &the_scenario();
	Game* game = &the_game();
	int32_t rivals = 0;
	for (uint32_t id = 1; id < Player::count; ++id) {
		if (!(game->player_bits & (1u << id)) || (game->human_players & (1u << id))) continue;
		Player* rival = player(civ3::game_state, id);
		if (rival->city_count == 0) continue;
		// player_best_government skips anarchy and types the rival has
		// yet to research. Compare each eligible type's score as well as
		// the final choice (player_ai.cpp).
		h.set_game_rng(seed);
		const std::string name = "rival_" + std::to_string(id);
		for (int32_t i = 0; i < scenario->government_count; ++i) {
			biq::Government* type = &scenario->governments[static_cast<uint32_t>(i)];
			if (i == scenario->transition_government ||
			    !rival->has_tech(civ3::game_state, type->required_tech)) continue;
			const int32_t value = rival->government_value(civ3::game_state, i);
			h.check("player_ai_government_value", "0x004446c0", name + "_gov_" + std::to_string(i),
			        Record().add("value", value).hex("rng", h.game_rng()));
		}
		const int32_t selected = rival->best_government(civ3::game_state);
		h.check(name, Record().add("government", rival->government).add("selected", selected)
		        .hex("rng", h.game_rng()));
		++rivals;
	}
	h.require(rivals > 1, "Several AI rivals have cities");
}

void test_revolution_choices(Harness& h) {
struct Case {
		const char* name;
		const char* save;
		uint32_t ruler;
		uint32_t game_seed;
	};
	// 0x00444a10 decrements an active timer before the random gate.
	// A successful roll reaches the government's original update slot.
	// The espionage save supplies both peaceful and wartime rulers.
	constexpr Case cases[] = {
		{"cooldown", "saves/rome_multiplayer.SAV", 5, 0},
		{"keeps_preferred_government", "saves/benchmark_civ3complete.SAV", 2, 0},
		{"missed_roll_in_peace", "saves/xerxes_espionage.SAV", 7, seed},
		{"revolution_in_peace", "saves/xerxes_espionage.SAV", 7, 0},
		{"revolution_in_war", "saves/xerxes_espionage.SAV", 4, 0},
	};
	for (const Case& sample : cases) {
		h.load_save(sample.save);
		Player* ruler = player(civ3::game_state, sample.ruler);
		h.require(ruler->city_count > 0 && !(the_game().human_players & (1u << sample.ruler)),
		          "The saved ruler is an AI with cities");
		const int32_t before = ruler->government, timer = ruler->government_timer;
		const int32_t best = ruler->best_government(civ3::game_state);
		const int32_t wars = ruler->war_count(civ3::game_state, true);
		h.set_game_rng(sample.game_seed);
		h.set_crt_rng(seed);
		ruler->consider_revolution(civ3::game_state);
		h.check(sample.name, Record().add("ruler", sample.ruler).add("wars", wars)
		        .add("government_before", before).add("preferred", best)
		        .add("government_after", ruler->government).add("anarchy_turns", ruler->anarchy_turns)
		        .add("timer_before", timer).add("timer_after", ruler->government_timer)
		        .hex("rng", h.game_rng()).hex("crt_rng", h.crt_rng()));
	}
}

void test_mobilization_choices(Harness& h) {
struct Case {
		const char* name;
		const char* save;
		uint32_t ruler;
		uint32_t rival;
		int32_t bombardments;
		bool revolution = false;
	};
	// 0x00444b80 counts aggression by wartime rivals with cities on
	// the capital's landmass. In the Pacific save the relevant lead
	// is 11, so another 21 or 22 points straddle the threshold.
	constexpr Case cases[] = {
		{"no_enabling_technology", "saves/iroquois_democracy_war_weary.SAV", 4, 1, 0},
		{"aggression_across_sea", "saves/pacific_stealth_attack.SAV", 3, 5, 0},
		{"at_aggression_threshold", "saves/pacific_stealth_attack.SAV", 4, 5, 21},
		{"over_aggression_threshold", "saves/pacific_stealth_attack.SAV", 4, 5, 22},
		{"over_threshold_during_anarchy", "saves/pacific_stealth_attack.SAV", 4, 5, 22, true},
	};
	for (const Case& sample : cases) {
		h.load_save(sample.save);
		Player* ruler = player(civ3::game_state, sample.ruler), *rival = player(civ3::game_state, sample.rival);
		City* capital = find_city(&the_city_list(), ruler->capital);
		h.require(capital && ruler->at_war[static_cast<int32_t>(sample.rival)] && ruler->mobilized == 0,
		          "The saved ruler has a capital and is still unmobilized at war");
		// Record the history the rule reads through the same one-point
		// aggression updates that city bombardments use (0x004a278c).
		for (int32_t i = 0; i < sample.bombardments; ++i)
			rival->count_aggression(civ3::game_state, sample.ruler, 1);
		const uint32_t land = map::tile_at(civ3::game_state, capital->x, capital->y)->get_landmass();
		const int32_t aggression = ruler->relations[static_cast<int32_t>(sample.rival)][Player::aggression] -
		                           rival->relations[static_cast<int32_t>(sample.ruler)][Player::aggression];
		const bool knows_mobilization = ruler->knows_tech_with_flags(civ3::game_state, 0x20u);
		h.set_game_rng(sample.revolution ? 0u : seed);
		h.set_crt_rng(seed);
		if (sample.revolution) {
			// The original AI enters its transition government at
			// 0x0055ce50 before the mobilization check excludes it.
			ruler->start_revolution(civ3::game_state);
			h.require(ruler->government == the_scenario().transition_government && ruler->anarchy_turns > 1,
			          "The original starts a lasting AI revolution");
		}
		ruler->consider_mobilization(civ3::game_state);
		h.check(sample.name, Record().add("ruler", sample.ruler).add("rival", sample.rival)
		        .add("enabled", knows_mobilization).add("aggression", aggression)
		        .add("rival_cities_on_landmass", rival->cities_on_landmass[static_cast<int32_t>(land)])
		        .add("mobilized", ruler->mobilized).hex("rng", h.game_rng()).hex("crt_rng", h.crt_rng()));
	}
}

void test_espionage_targets(Harness& h) {
h.load_save("saves/xerxes_rich_rivals_spies_propaganda.SAV");
	constexpr uint32_t greece = 7, persia = 1, rival = 4;
	Player* actor = player(civ3::game_state, greece);
	Game* game = &the_game();
	h.require(actor->city_count > 0 && !(game->human_players & (1u << greece)),
	          "Greece is a surviving rival AI");

	for (const uint32_t id : {persia, rival}) {
		Player* target = player(civ3::game_state, id);
		h.require(target->city_count > 1 && (actor->contact[id] & Player::has_contact),
		          "The known target has several cities");
		const std::string name = "rival_" + std::to_string(id);
		h.set_game_rng(seed);
		h.set_crt_rng(seed);

		// The AI mission picks the city without asking for a choice
		// (espionage_start_sabotage, 0x00525ea0). Store the choice with
		// the current order, which controls the value of saved shields.
		const int32_t sabotage = actor->ai_sabotage_target(civ3::game_state, id);
		City* factory = find_city(&the_city_list(), sabotage);
		h.require(factory && factory->owner == id, "A rival city has production to sabotage");
		h.check("player_ai_sabotage_target", "0x0044a800", name,
		        Record().add("city", sabotage).add("shields", factory->shields)
		            .add("order_type", factory->order.type).add("order", factory->order.id)
		            .hex("rng", h.game_rng()).hex("crt_rng", h.crt_rng()));

		// The other choice uses population, distance and garrison
		// (player_ai_propaganda_target, 0x0044a630).
		const int32_t propaganda = actor->ai_propaganda_target(civ3::game_state, id);
		City* audience = find_city(&the_city_list(), propaganda);
		h.require(audience && audience->owner == id, "Propaganda targets a rival city");
		h.check(name, Record().add("city", propaganda).add("population", audience->population.size)
		        .add("capital", target->capital == propaganda).hex("rng", h.game_rng()).hex("crt_rng", h.crt_rng()));
	}
}

void test_settler_claims(Harness& h) {
h.load_save("saves/rome_multiplayer.SAV");
	Player* america = player(civ3::game_state, 5);
	Map* map = &the_map();
	IdList* units = &the_unit_list();
	Unit* settler = nullptr;
	for (int32_t id = 0; id <= units->last; ++id) {
		Unit* unit = find_unit(units, id);
		if (!unit || unit->owner != america->id) continue;
		biq::UnitType* type = &the_scenario().unit_types[static_cast<uint32_t>(unit->type)];
		if (type->name.view() != "Settler") continue;
		settler = unit;
		break;
	}
	h.require(static_cast<bool>(settler), "America has a settler near Washington");
	const int32_t home = map::tile_at(civ3::game_state, settler->x, settler->y)->get_landmass();
	h.set_game_rng(seed);
	const bool home_available = america->landmass_has_site(civ3::game_state, home);
	h.check("player_landmass_has_site", "0x00449cf0", "settler_home", Record()
	        .add("landmass", home).add("available", home_available).hex("rng", h.game_rng()));
	h.require(home_available, "The settler's landmass has a buildable site");
	// The settler searches within three tiles outside its territory. This
	// site's claim therefore also lies inside the second settler's search.
	Scratch<int32_t> dx, dy;
	for (int32_t n = 1; n < 49; ++n) {
		map::neighbor_offset(n, dx.ptr(), dy.ptr());
		const int32_t x = map->wrap_x(settler->x + dx.get());
		const int32_t y = map->wrap_y(settler->y + dy.get());
		if (!map->in_bounds(x, y)) continue;
		Tile* tile = map::tile_at(civ3::game_state, x, y);
		if (tile->get_landmass() != home || tile->unit != -1 ||
		    the_game().city_site_value(civ3::game_state, x, y, america->id, false, static_cast<int32_t*>(nullptr)) <= 0 ||
		    !settler->site_unclaimed(civ3::game_state, x, y)) continue;
		// The normal setter checks that the site is free before marking
		// the target (unit_slots.cpp, unit_set_target).
		settler->set_target(civ3::game_state, x, y);
		h.require(settler->target_x == x && settler->target_y == y, "The first settler takes the site");
		Unit* second = america->spawn_unit(civ3::game_state, settler->type, settler->x, settler->y, -1, -1, 1, 0, -1);
		h.require(static_cast<bool>(second), "Another settler shares its tile");
		h.set_game_rng(seed);
		const bool own_claim = settler->site_unclaimed(civ3::game_state, x, y);
		const bool other_claim = second->site_unclaimed(civ3::game_state, x, y);
		second->set_target(civ3::game_state, x, y);
		h.check("claimed_by_another_settler", Record().add("own_claim_is_ignored", own_claim)
		        .add("other_claim_is_ignored", other_claim).add("second_x", second->target_x)
		        .add("second_y", second->target_y).hex("rng", h.game_rng()));

		// Dispatch the second settler from the same position. The
		// move's search must account for the first settler's claim.
		const int32_t second_id = second->id, old_city_count = america->city_count;
		the_game().preferences = 0u;
		h.set_game_rng(seed);
		h.set_crt_rng(seed);
		second->ai_move_settler(civ3::game_state);
		Unit* after = find_unit(&the_unit_list(), second_id);
		h.check("unit_ai_move_settler", "0x0045f630", "move_with_claimed_site", Record()
		        .add("still_a_unit", static_cast<bool>(after)).add("state", after ? after->state : -1)
		        .add("x", after ? after->x : -1).add("y", after ? after->y : -1)
		        .add("target_x", after ? after->target_x : -1)
		        .add("target_y", after ? after->target_y : -1)
		        .add("cities_changed", america->city_count - old_city_count)
		        .hex("rng", h.game_rng()).hex("crt_rng", h.crt_rng()));
		return;
	}
	h.require(false, "A vacant, unclaimed city site exists");
}

void test_wrapped_site_claim(Harness& h) {
for (const bool wraps : {true, false}) {
		h.load_save("saves/persia_before_first_city.SAV");
		Map* map = &the_map();
		Player* persia = player(civ3::game_state, 1);
		Unit* saved = find_unit(&the_unit_list(), 0);
		h.require(saved && saved->owner == persia->id, "The saved start has Persia's settler");
		// The WMAP reader accepts the scenario's wrap flags (0x005d9580).
		if (wraps) map->wrap_flags |= Map::wraps_x;
		else map->wrap_flags &= ~Map::wraps_x;
		const int32_t y = map->height / 2;
		const int32_t west = y & 1, east = map->width - 2 + west;
		// A custom map can have grassland on its east and west edges.
		// Use the generator's terrain setter before numbering the
		// landmasses (0x005eb7d0), keeping the saved units and starts.
		for (int32_t row = y - 4; row <= y + 4; ++row) {
			for (int32_t x = row & 1; x < map->width; x += 2) {
				if (x >= 8 && x < map->width - 8) continue;
				Tile* tile = map::tile_at(civ3::game_state, x, row);
				if (!tile->is_water()) continue;
				h.require(tile->unit == -1, "The scenario's new grassland has no ship");
				tile->set_resource(civ3::game_state, -1);
				tile->set_terrain_at(civ3::game_state, Tile::grassland, -1, -1);
			}
		}
		map->find_landmasses(civ3::game_state);
		if (wraps)
			h.require(map::tile_at(civ3::game_state, west, y)->get_landmass() ==
			          map::tile_at(civ3::game_state, east, y)->get_landmass(), "The west and east sites share land when wrapped");
		for (const int32_t x : {west, east}) {
			h.require(map::tile_at(civ3::game_state, x, y)->unit == -1 &&
			          the_game().city_site_value(civ3::game_state, x, y, persia->id, false, static_cast<int32_t*>(nullptr)) > 0,
			          "Both ends of the map offer a legal site");
		}
		// The original debug creator (0x004e6cb0) supplies both
		// settlers. The normal target setter records the west claim.
		Unit* claimant = persia->spawn_unit(civ3::game_state, saved->type, west, y, -1, -1, 1, 0, -1);
		Unit* other = persia->spawn_unit(civ3::game_state, saved->type, east, y, -1, -1, 1, 0, -1);
		h.require(claimant && other, "Both settlers are on their city sites");
		h.set_game_rng(0x7fedcba9);
		h.set_crt_rng(0x7fedcba9);
		const bool before = other->site_unclaimed(civ3::game_state, east, y);
		claimant->set_target(civ3::game_state, west, y);
		h.require(claimant->target_x == west && claimant->target_y == y, "The west settler claimed the site");
		const bool east_free = other->site_unclaimed(civ3::game_state, east, y);
		h.check(wraps ? "across_wrapped_edge" : "across_flat_map", Record().add("west", west).add("east", east)
		        .add("y", y).add("free_before", before).add("free_after", east_free)
		        .hex("rng", h.game_rng()).hex("crt_rng", h.crt_rng()));
	}
}

CIV3_RULE_TEST("ai", "unit_site_unclaimed", "0x0044d450", test_wrapped_site_claim);

void test_site_occupancy(Harness& h) {
constexpr int32_t x = 46, y = 60, america = 5, rome = 1, rifleman = 124;
	struct Sample {
		const char* name;
		int32_t occupant;
	};
	for (const Sample& sample : {Sample{"unoccupied_neighbour", -1}, Sample{"friendly_neighbour", america},
	                            Sample{"foreign_neighbour", rome}}) {
		h.load_save("saves/rome_borders_buildings.SAV");
		Map* map = &the_map();
		biq::UnitType* type = &the_scenario().unit_types[rifleman];
		h.require(type->name.view() == "Rifleman", "Rome and America have the stock Rifleman type");
		// This is the existing American city-site case with three
		// foreign-owned tiles. Choose an empty neutral adjacent land
		// tile whose occupant can change without adding foreign land.
		Scratch<int32_t> dx, dy;
		int32_t nx = -1, ny = -1;
		for (int32_t i = 1; i < 9; ++i) {
			map::neighbor_offset(i, dx.ptr(), dy.ptr());
			const int32_t tx = x + dx.get(), ty = y + dy.get();
			h.require(map->in_bounds(tx, ty), "The site is away from the map edge");
			Tile* tile = map::tile_at(civ3::game_state, tx, ty);
			if (tile->is_water() || tile->get_territory() != 0 || tile->unit != -1 || tile->city_area != -1) continue;
			nx = tx;
			ny = ty;
			break;
		}
		h.require(nx >= 0, "An unoccupied neutral land tile adjoins the site");
		if (sample.occupant >= 0) {
			// The game's debug creator can place a Rifleman on neutral
			// land for either owner (0x004e6cb0).
			Unit* unit = player(civ3::game_state, sample.occupant)->spawn_unit(civ3::game_state, rifleman, nx, ny, -1, -1, 0, 0, -1);
			h.require(static_cast<bool>(unit), "The Rifleman occupies the neutral tile");
		}
		h.set_game_rng(seed);
		h.set_crt_rng(seed);
		// The original site scorer asks 0x0056d340 for visible combat
		// occupants in the city area and subtracts foreign occupiers.
		const int32_t occupant = map::combat_occupier_at(civ3::game_state, nx, ny, america, true);
		const int32_t value = the_game().city_site_value(civ3::game_state, x, y, america, false, static_cast<int32_t*>(nullptr));
		h.check(sample.name, Record().add("neighbor_x", nx).add("neighbor_y", ny).add("occupant", occupant)
		        .add("value", value).hex("rng", h.game_rng()).hex("crt_rng", h.crt_rng()));
	}
}

CIV3_RULE_TEST("ai", "game_city_site_value", "0x00442480", test_site_occupancy);

void test_vertical_site_claim(Harness& h) {
for (const bool wraps : {true, false}) {
		h.load_save("saves/persia_before_first_city.SAV");
		Map* map = &the_map();
		Player* persia = player(civ3::game_state, 1);
		Unit* saved = find_unit(&the_unit_list(), 0);
		h.require(saved && saved->owner == persia->id, "The saved start has Persia's settler");
		// WMAP allows north-south wrapping independently of east-west
		// wrapping (0x005d9580). Add legal grassland at both ends via
		// the terrain setter and then renumber the landmasses (0x005eb7d0).
		const uint32_t flat = map->wrap_flags & ~Map::wraps_y;
		RuleEdits<uint32_t> flags;
		flags.set(map->wrap_flags, wraps ? flat | Map::wraps_y : flat);
		const int32_t center = (map->width / 2) & ~1;
		const int32_t south = map->height - 1, south_x = center + (south & 1);
		for (int32_t y = 0; y <= south; ++y) {
			if (y > 5 && y < south - 5) continue;
			for (int32_t x = center - 8 + (y & 1); x <= center + 8; x += 2) {
				Tile* tile = map::tile_at(civ3::game_state, x, y);
				h.require(tile->unit == -1, "The custom terrain alters no saved unit's tile");
				tile->set_resource(civ3::game_state, -1);
				tile->set_terrain_at(civ3::game_state, Tile::grassland, -1, -1);
			}
		}
		map->find_landmasses(civ3::game_state);
		for (const int32_t y : {0, south}) {
			const int32_t x = center + (y & 1);
			h.require(the_game().city_site_value(civ3::game_state, x, y, persia->id, false, static_cast<int32_t*>(nullptr)) > 0,
			          "Both ends of the map offer a legal site");
		}
		// The original debug creator at 0x004e6cb0 puts each settler on
		// its site. The target setter gives the northern one its claim.
		const int32_t type = saved->type;
		Unit* north = persia->spawn_unit(civ3::game_state, type, center, 0, -1, -1, 1, 0, -1);
		Unit* other = persia->spawn_unit(civ3::game_state, type, south_x, south, -1, -1, 1, 0, -1);
		h.require(north && other, "Both settlers start on their city sites");
		h.set_game_rng(seed);
		h.set_crt_rng(seed);
		const bool before = other->site_unclaimed(civ3::game_state, south_x, south);
		north->set_target(civ3::game_state, center, 0);
		h.require(north->target_x == center && north->target_y == 0, "The northern settler claims its site");
		const bool after = other->site_unclaimed(civ3::game_state, south_x, south);
		// The original's diagonal distance at 0x0044d450 puts these
		// two nearby sites on opposite sides of the five-tile cutoff.
		const bool four = other->site_unclaimed(civ3::game_state, center + 6, 0);
		const bool five = other->site_unclaimed(civ3::game_state, center + 7, 1);
		h.check(wraps ? "across_wrapped_poles" : "across_flat_poles", Record().add("north_x", center)
		        .add("south_x", south_x).add("south_y", south).add("free_before", before).add("free_after", after)
		        .add("four_away_free", four).add("five_away_free", five)
		        .hex("rng", h.game_rng()).hex("crt_rng", h.crt_rng()));
	}
}

CIV3_RULE_TEST("ai", "unit_site_unclaimed", "0x0044d450", test_vertical_site_claim);

void test_nearby_opponents(Harness& h) {
h.load_save("saves/rome_borders_buildings.SAV");
	City* veii = nullptr;
	IdList* cities = &the_city_list();
	for (int32_t id = 0; id <= cities->last; ++id) {
		City* city = find_city(cities, id);
		if (city && city->name.view() == "Veii") {
			veii = city;
			break;
		}
	}
	h.require(static_cast<bool>(veii), "Veii is present next to Washington");
	const auto check = [&](City* city, bool wartime, const char* name) {
		// The city passes a 0x31 scan bound (city_ai_enough_defenders,
		// 0x00435260). The path search also requests the matched offset.
		Scratch<int32_t> offset;
		h.set_game_rng(seed);
		const bool found = static_cast<uint8_t>(player(civ3::game_state, city->owner)->find_enemy_near(civ3::game_state, city->x, city->y, true, wartime, false, false, false, 0x31, offset.ptr())) != 0;
		h.check(name, Record().add("city", city->id).add("found", found)
		        .add("offset", offset.get()).hex("rng", h.game_rng()));
	};
	check(veii, false, "peaceful_neighbor");
	check(veii, true, "peaceful_neighbor_excluded");
}

Unit* spawn_port_unit(City* port, std::string_view name) {
	Scenario* scenario = &the_scenario();
	Player* owner = player(civ3::game_state, port->owner);
	for (int32_t id = 0; id < scenario->unit_type_count; ++id) {
		biq::UnitType* type = &scenario->unit_types[static_cast<uint32_t>(id)];
		if (type->name.view() != name) continue;
		return owner->spawn_unit(civ3::game_state, id, port->x, port->y, -1, -1, 1, 0, -1);
	}
	return nullptr;
}

void test_army_boarding(Harness& h) {
h.load_save("saves/rome_multiplayer.SAV");
	City* port = map::city_at(civ3::game_state, 29, 55);
	h.require(port && port->name.view() == "Madrid", "Madrid is the saved Spanish port");
	// The debug creator can place an Army and stock units in the same city
	// (0x004e6cb0). The ground AI tries to board an army before it looks
	// for a ship (0x00450af1, 0x00452941).
	const auto spawn = [&](std::string_view type) {
		Unit* unit = spawn_port_unit(port, type);
		h.require(static_cast<bool>(unit), "The port has the requested stock unit");
		return int32_t{unit->id};
	};
	const auto current = [&](int32_t id) { return find_unit(&the_unit_list(), id); };
	const int32_t attacker = spawn("Modern Armor");
	spawn("Carrier");
	h.set_game_rng(seed);
	h.set_crt_rng(seed);
	// The original ground AI can ask for a carrier at its port
	// (0x00450e20, 0x00452b41). The stock aircraft-only ship has room but
	// cannot accept land units under the original Load rules (0x005c5bd0).
	Unit* carrier = current(attacker)->ai_find_carrier(civ3::game_state, port->x, port->y);
	h.check("unit_ai_find_carrier", "0x0044d1d0", "aircraft_carrier_refuses_ground_unit",
	        Record().add("found", static_cast<bool>(carrier)).hex("rng", h.game_rng()).hex("crt_rng", h.crt_rng()));
	const auto board = [&](const char* name, int32_t unit_id, int32_t first, int32_t second) {
		h.set_game_rng(seed);
		h.set_crt_rng(seed);
		Unit* unit = current(unit_id);
		const bool boarded = unit->ai_board_here(civ3::game_state);
		const int32_t transport = unit->container;
		h.check(name, Record().add("boarded", boarded)
		        .add("first", transport >= 0 && transport == first).add("second", transport >= 0 && transport == second)
		        .add("cargo", boarded ? current(transport)->carried_count(civ3::game_state) : 0)
		        .hex("rng", h.game_rng()).hex("crt_rng", h.crt_rng()));
	};
	board("no_army_in_city", attacker, -1, -1);
	const int32_t first = spawn("Army"), second = spawn("Army");
	const int32_t capacity = current(second)->capacity(civ3::game_state);
	h.require(capacity > 2, "The stock Army can take at least three units");
	const auto load_member = [&](std::string_view name) {
		const int32_t id = spawn(name);
		Unit* army = current(second), *member = current(id);
		h.require(army->can_load(civ3::game_state, member), "The army has room for the member");
		member->load(civ3::game_state, army);
	};
	// An army's movement is its slowest member's plus a move
	// (0x005be470). The AI rejects a unit slower than the loaded army
	// (0x00466b30), so a Rifleman must join before the faster tanks.
	load_member("Rifleman");
	h.require(current(attacker)->max_move_points(civ3::game_state) >= current(second)->max_move_points(civ3::game_state),
	          "The tank can keep pace with the loaded army");
	board("prefers_army_with_one_member", attacker, first, second);
	for (int32_t count = current(second)->carried_count(civ3::game_state); count < capacity; ++count) load_member("Modern Armor");
	h.require(current(second)->carried_count(civ3::game_state) == capacity, "The second army is full");
	board("full_army_is_skipped", spawn("Modern Armor"), first, second);
}

void test_army_routes(Harness& h) {
for (const bool fill_army : {false, true}) {
		h.load_save("saves/rome_multiplayer.SAV");
		City* port = map::city_at(civ3::game_state, 29, 55);
		h.require(port && port->name.view() == "Madrid" && !(the_game().human_players & (1u << port->owner)),
		          "Madrid belongs to a saved AI rival");
		// The scenario's stock army and riflemen can be placed in the
		// port using the debug creator. Load each member through 0x005c5110.
		Unit* army = spawn_port_unit(port, "Army");
		h.require(static_cast<bool>(army), "The allowed Army type exists");
		const int32_t capacity = army->capacity(civ3::game_state);
		h.require(capacity > 1, "An army has room for multiple land units");
		for (int32_t k = 0, count = fill_army ? capacity : capacity - 1; k < count; ++k) {
			Unit* member = spawn_port_unit(port, "Rifleman");
			h.require(member && army->can_load(civ3::game_state, member), "A Rifleman can join the army");
			member->load(civ3::game_state, army);
		}
		int32_t goal_x = -1, goal_y = -1;
		if (fill_army) {
			Map* map = &the_map();
			TradeNet* network = &the_trade_net();
			Scratch<int32_t> dx, dy;
			int32_t step = 0;
			for (int32_t i = 9; i < 25; ++i) {
				map::neighbor_offset(i, dx.ptr(), dy.ptr());
				const int32_t x = map->wrap_x(army->x + dx.get());
				const int32_t y = map->wrap_y(army->y + dy.get());
				if (!map->in_bounds(x, y)) continue;
				constexpr uint32_t flags = trade_net::keep_arrays | trade_net::may_attack | trade_net::new_path;
				step = network->set_unit_path(civ3::game_state, army->x, army->y, x, y, army, army->owner, flags, static_cast<int32_t*>(nullptr));
				if (step <= 0 || army->path_length == 0) continue;
				goal_x = x;
				goal_y = y;
				break;
			}
			h.require(goal_x >= 0, "The original path search (0x00580540) found a multi-step route");
			// The search returns the first step and stores the rest. The
			// army takes that step before it can resume the stored route.
			army->step(civ3::game_state, step, false);
			h.require((army->x != port->x || army->y != port->y) && army->path_length > 0,
			          "The full army took a step and has a route to resume");
			army->start_turn(civ3::game_state);
		}
		const int32_t x_before = army->x, y_before = army->y, path_before = army->path_length;
		h.set_game_rng(seed);
		h.set_crt_rng(seed);
		// The original army move (0x004557d0) waits for a spare slot
		// to fill. A full army can consume the stored step.
		army->ai_army(civ3::game_state);
		h.check(fill_army ? "full_army_follows_its_path" : "army_waits_for_one_more_unit",
		        Record().add("capacity", capacity).add("carried", army->carried_count(civ3::game_state))
		        .add("x_before", x_before).add("y_before", y_before).add("path_before", path_before)
		        .add("x", army->x).add("y", army->y).add("at_goal", army->x == goal_x && army->y == goal_y)
		        .add("state", army->state).add("path_left", army->path_length)
		        .hex("rng", h.game_rng()).hex("crt_rng", h.crt_rng()));
	}
}

void test_captive_capital(Harness& h) {
h.load_save("saves/rome_princess_captured.SAV");
	IdList* units = &the_unit_list();
	Unit* horse = find_unit(units, 0);
	Unit* flag = find_unit(units, 14);
	h.require(horse && flag && horse->owner == 3 && flag->owner == 3 &&
	          horse->x == flag->x && horse->y == flag->y &&
	          flag->has_ability(civ3::game_state, biq::UnitType::flag_unit),
	          "The Chinese Horseman shares the tile with the captured Roman Princess");
	h.require(horse->captive_race == -1, "The Horseman is not already carrying a captive");
	City* capital = find_city(&the_city_list(), player(civ3::game_state, horse->owner)->capital);
	h.require(capital && capital->name.view() == "Beijing", "The Chinese capital is available");

	biq::GameSetup* setup = &the_scenario().game_setup;
	h.require(setup->capture_any_flag == 0, "The original saved rules forbid carrying any flag");
	// The game's BIQ reader accepts capture_any_flag (0x005e26e0).
	// The original capture at 0x005b6ce0 creates the same separate
	// Princess for China with either setting, since its race is Roman.
	const bool default_allows = horse->can_rescue_captive(civ3::game_state);
	RuleEdits<uint8_t> rules;
	rules.set(setup->capture_any_flag, 1);
	const bool custom_allows = horse->can_rescue_captive(civ3::game_state);
	h.require(custom_allows, "The custom BIQ setting allows the Horseman to carry this flag");
	const int32_t race = flag->race, type = flag->type;

	horse->start_turn(civ3::game_state);
	h.set_game_rng(seed);
	h.set_crt_rng(seed);
	horse->rescue_captive(civ3::game_state);
	h.check("take_captured_princess_in_custom_rules", Record()
	        .add("default_allows", default_allows).add("custom_allows", custom_allows)
	        .add("flag_removed", !find_unit(units, 14))
	        .add("carrying_original", horse->captive_race == race && horse->captive_type == type)
	        .hex("rng", h.game_rng()).hex("crt_rng", h.crt_rng()));
	// The original Capture the Princess path (0x0044f040) seeks the
	// captor's capital. Reverse Capture the Flag dispatches elsewhere.
	const bool routed = horse->ai_go_to_capital(civ3::game_state);
	h.check("unit_ai_go_to_capital", "0x0044f040", "head_for_beijing_with_the_princess",
	        Record().add("routed", routed).add("x", horse->x).add("y", horse->y)
	        .add("moves_used", horse->moves_used)
	        .add("state", horse->state).hex("rng", h.game_rng()).hex("crt_rng", h.crt_rng()));
}

void test_settler_boarding(Harness& h) {
struct Case {
		const char* name;
		bool with_ship;
		bool outside_port;
		bool follow_path = false;
	};
	constexpr Case samples[] = {
		{"boards_after_local_claims", true, false},
		{"searches_landmass_without_transport", false, false},
		{"walks_to_transport_in_madrid", true, true},
		{"walks_to_site_without_transport", false, true},
		{"follows_stored_site_path", false, true, true},
	};
	for (const Case& sample : samples) {
		h.load_save("saves/rome_multiplayer.SAV");
		RuleEdits<int32_t> edits;
		if (sample.follow_path) {
			biq::UnitType* settler = &the_scenario().unit_types[0];
			h.require(settler->name.view() == "Settler", "The rules have the stock Settler");
			// BIQ PRTO records can give both units four moves (0x005e54b0).
			// The settler can use its stored path while its escort keeps pace.
			edits.set(settler->movement, 4);
			biq::UnitType* rifleman = &the_scenario().unit_types[124];
			h.require(rifleman->name.view() == "Rifleman", "The rules have the stock Rifleman");
			edits.set(rifleman->movement, 4);
		}
		City* port = map::city_at(civ3::game_state, 29, 55);
		h.require(port && port->name.view() == "Madrid" && !(the_game().human_players & (1u << port->owner)),
		          "Madrid belongs to a saved AI rival");
		// The debug creator can place the stock units in Madrid. The first
		// three escorted settlers claim the sites within reach. The next
		// searches for a ship before looking over the whole landmass (0x0045f630).
		Unit* ship = sample.with_ship ? spawn_port_unit(port, "Transport") : nullptr;
		h.require(!sample.with_ship || static_cast<bool>(ship), "Madrid has an empty transport");
		const char* cases[] = {"first_claim", "second_claim", "third_claim", sample.name};
		for (uint32_t i = 0; i < 4; ++i) {
			const bool starts_outside = sample.outside_port && i == 3;
			const int32_t x = starts_outside ? 30 : port->x, y = starts_outside ? 54 : port->y;
			const auto spawn = [&](const char* name, int32_t type) -> Unit* {
				if (!starts_outside) return spawn_port_unit(port, name);
				Scenario* rules = &the_scenario();
				h.require(rules->unit_types[type].name.view() == name, "The scenario has the stock settler and rifleman");
				return player(civ3::game_state, port->owner)->spawn_unit(civ3::game_state, type, x, y, -1, -1, 1, 0, -1);
			};
			if (starts_outside) {
				// The adjacent empty land can hold the last pair. The ship
				// search can then find Madrid as another tile (0x0045fbc0).
				Tile* here = map::tile_at(civ3::game_state, x, y);
				Tile* harbour = map::tile_at(civ3::game_state, port->x, port->y);
				h.require(!here->is_water() && here->unit == -1 && here->get_landmass() == harbour->get_landmass(),
				          "The settler starts on open land beside Madrid");
			}
			Unit* settler = spawn("Settler", 0);
			Unit* guard = spawn("Rifleman", 124);
			h.require(settler && guard && guard->seek_escortee(civ3::game_state, 13, 0u, 0u, 0u) &&
			          guard->escortee == settler->id, "A rifleman joins the settler as escort");
			const int32_t id = settler->id;
			h.set_game_rng(seed);
			h.set_crt_rng(seed);
			settler->ai_move_settler(civ3::game_state);
			Unit* after = find_unit(&the_unit_list(), id);
			h.require(static_cast<bool>(after), "The settler survives choosing where to go");
			if (i < 3 && (!sample.with_ship || sample.outside_port)) continue;
			if (sample.follow_path) {
				// Between dispatches the unit turn runs each escort (0x00467130).
				guard->take_turn(civ3::game_state);
				h.require(guard->x == after->x && guard->y == after->y,
				          "The assigned rifleman follows the settler's first step");
				h.require(guard->moves_left(civ3::game_state) > 0,
				          "The escort can still move after following the first step");
				const int32_t from_x = after->x, from_y = after->y;
				const int32_t goal_x = after->target_x, goal_y = after->target_y;
				const int32_t path = after->path_length;
				h.require(path > 0 && after->moves_left(civ3::game_state) > 0,
				          "The first step leaves a stored route and movement");
				// 0x0045f630 uses the direction from 0x005b3290 before
				// choosing any new route. A normal turn dispatches again.
				after->ai_move_settler(civ3::game_state);
				h.require(after->path_length == path - 1 && (after->x != from_x || after->y != from_y),
				          "The next original pass uses one stored step");
				h.check(sample.name, Record().add("from_x", from_x).add("from_y", from_y)
				        .add("goal_x", goal_x).add("goal_y", goal_y).add("x", after->x).add("y", after->y)
				        .add("same_target", after->target_x == goal_x && after->target_y == goal_y)
				        .add("path_before", path).add("path_after", after->path_length)
				        .hex("rng", h.game_rng()).hex("crt_rng", h.crt_rng()));
				continue;
			}
			Record record;
			if (starts_outside) {
				record.add("start_x", x).add("start_y", y)
				      .add("at_port", after->x == port->x && after->y == port->y);
			}
			h.check(cases[i], record.add("x", after->x).add("y", after->y)
			        .add("target_x", after->target_x).add("target_y", after->target_y)
			        .add("aboard", ship && after->container == ship->id).add("state", after->state)
			        .hex("rng", h.game_rng()).hex("crt_rng", h.crt_rng()));
		}
	}
}

void test_settler_on_site(Harness& h) {
struct Case {
		const char* name;
		int32_t x;
		int32_t y;
		bool escorted;
	};
	constexpr Case cases[] = {
		{"founds_at_best_local_site", 23, 57, true},
		{"seeks_escort_at_best_site", 23, 57, false},
		{"fortifies_without_escort", 30, 48, false},
	};
	for (const Case& sample : cases) {
		h.load_save("saves/rome_multiplayer.SAV");
		City* madrid = map::city_at(civ3::game_state, 29, 55);
		h.require(madrid && madrid->name.view() == "Madrid", "Madrid is Spain's city in the fixture");
		Player* spain = player(civ3::game_state, madrid->owner);
		constexpr int32_t settler_type = 0, rifleman_type = 124;
		Scenario* scenario = &the_scenario();
		h.require(scenario->unit_types[settler_type].name.view() == "Settler" &&
		          scenario->unit_types[rifleman_type].name.view() == "Rifleman", "The scenario has both stock unit types");
		// Each tile is a reachable claim of the Madrid settlers above.
		// The debug creator can place these stock units there (0x004e6cb0).
		Unit* settler = spain->spawn_unit(civ3::game_state, settler_type, sample.x, sample.y, -1, -1, 0, 0, -1);
		Unit* guard = spain->spawn_unit(civ3::game_state, rifleman_type, sample.x, sample.y, -1, -1, 0, 0, -1);
		h.require(settler && guard, "The settler and rifleman start on the tile");
		if (sample.escorted) {
			h.require(guard->seek_escortee(civ3::game_state, 13, 0u, 0u, 0u) && guard->escortee == settler->id,
			          "The rifleman joins as the settler's escort");
		}
		settler->set_target(civ3::game_state, sample.x, sample.y);
		const int32_t id = settler->id, old_city_count = spain->city_count;
		h.set_game_rng(seed);
		h.set_crt_rng(seed);
		// The original scans for danger before founding at its best tile
		// (0x0045f93c), and can wait for an escort or fortify (0x0045f9d5).
		settler->ai_move_settler(civ3::game_state);
		Unit* after = find_unit(&the_unit_list(), id);
		City* founded = map::city_at(civ3::game_state, sample.x, sample.y);
		h.check(sample.name, Record().add("cities_added", spain->city_count - old_city_count)
		        .add("founds_here", founded && founded->owner == spain->id).add("settler_survives", static_cast<bool>(after))
		        .add("x", after ? after->x : -1).add("y", after ? after->y : -1)
		        .add("state", after ? after->state : -1).hex("rng", h.game_rng()).hex("crt_rng", h.crt_rng()));
	}
}

void test_settler_transport(Harness& h) {
enum class Escort { absent, ready, spent };
	struct Case {
		std::string_view name;
		Escort escort;
	};
	constexpr Case cases[] = {
		{"without_naval_escort", Escort::absent},
		{"with_naval_escort", Escort::ready},
		{"waits_for_spent_naval_escort", Escort::spent},
	};
	for (const Case& sample : cases) {
		h.load_save("saves/rome_multiplayer.SAV");
		Map* map = &the_map();
		City* port = map::city_at(civ3::game_state, 29, 55);
		h.require(port && port->name.view() == "Madrid" && !(the_game().human_players & (1u << port->owner)),
		          "Madrid belongs to a saved AI rival");
		Scratch<int32_t> direction, sea;
		h.require(map->sea_direction(civ3::game_state, port->x, port->y, port->owner, direction.ptr(), sea.ptr()) &&
		          direction.get() > 0, "Madrid is a port");
		// Shift+F1 can place the stock transport and passengers in a
		// coastal city. The game's load order keeps them on the ship.
		Unit* ship = spawn_port_unit(port, "Transport"), *settler = spawn_port_unit(port, "Settler");
		h.require(ship && settler && ship->can_load(civ3::game_state, settler), "The transport can take its settler");
		settler->load(civ3::game_state, ship);
		Unit* rifleman = spawn_port_unit(port, "Rifleman");
		h.require(rifleman && ship->can_load(civ3::game_state, rifleman), "The transport has room for a defender");
		rifleman->load(civ3::game_state, ship);
		if (sample.escort != Escort::absent) {
			Unit* destroyer = spawn_port_unit(port, "Destroyer");
			// The naval combat AI's last escort search allows a
			// transport that is still at its port (ai_naval_power).
			h.require(destroyer && destroyer->seek_escortee(civ3::game_state, 10, 0u, 0u, 0u) &&
			          destroyer->escortee == ship->id, "A destroyer joins the transport as escort");
			if (sample.escort == Escort::spent) {
				// Skip Turn uses the escort's movement (0x005beae0).
				// The transport checks that allowance at 0x0044e520.
				destroyer->skip_turn(civ3::game_state);
				h.require(destroyer->moves_left(civ3::game_state) == 0 && destroyer->escortee == ship->id,
				          "The destroyer remains assigned after using its movement");
			}
		}
		const int32_t ship_id = ship->id, settler_id = settler->id;
		h.set_game_rng(seed);
		h.set_crt_rng(seed);
		// The fleet AI at 0x0045a170 chooses a landing coast only
		// after checking the settler and its military passengers.
		ship->ai_naval_transport(civ3::game_state);
		IdList* units = &the_unit_list();
		Unit* after = find_unit(units, ship_id), *passenger = find_unit(units, settler_id);
		h.require(after && passenger, "The transport and settler survive the port move");
		h.check(sample.name, Record()
		        .add("port", port->name.view()).add("x", after->x).add("y", after->y)
		        .add("target_x", after->target_x).add("target_y", after->target_y).add("state", after->state)
		        .add("carried", after->carried_count(civ3::game_state)).add("settler_aboard", passenger->container == ship_id)
		        .add("requires_escort", after->has_ability(civ3::game_state, 0x1e))
		        .hex("rng", h.game_rng()).hex("crt_rng", h.crt_rng()));
		if (sample.escort == Escort::ready) {
			const int32_t x = after->target_x, y = after->target_y;
			h.require(map->in_bounds(x, y), "The escorted ship sets a landing target");
			Unit* next = spawn_port_unit(port, "Settler");
			h.require(static_cast<bool>(next), "The next settler can start at the port");
			// 0x0044d450 counts founding passengers when another
			// unit checks the claimed coast.
			const bool own = after->site_unclaimed(civ3::game_state, x, y);
			const bool other = next->site_unclaimed(civ3::game_state, x, y);
			h.check("unit_site_unclaimed", "0x0044d450", "coast_claimed_by_transport", Record()
			        .add("x", x).add("y", y).add("own_claim_ignored", own).add("other_claim_ignored", other)
			        .hex("rng", h.game_rng()));
		}
	}
}

void test_escort_scores(Harness& h) {
h.load_save("saves/rome_unit_actions.SAV");
	IdList* list = &the_unit_list();
	Scenario* scenario = &the_scenario();
	const auto check = [&](Unit* unit, biq::UnitType* type, std::string_view name) {
		// Both methods floor weak defences. Worth also counts transport
		// capacity and passengers (ai_units.cpp, slots 0x18 and 0x1c).
		h.set_game_rng(seed);
		const int32_t worth = unit->escort_worth(civ3::game_state);
		const int32_t strength = unit->escort_strength(civ3::game_state);
		h.check(name, Record().add("defence", type->defence)
		        .add("air_defence", type->air_defence).add("capacity", type->capacity)
		        .add("worth", worth).add("strength", strength).hex("rng", h.game_rng()));
	};
	uint32_t recorded = 0;
	for (int32_t id = 0; id <= list->last; ++id) {
		Unit* unit = find_unit(list, id);
		if (!unit) continue;
		biq::UnitType* type = &scenario->unit_types[static_cast<uint32_t>(unit->type)];
		const uint32_t kind = type->capacity > 0 ? 0u : type->defence == 0 ? 1u : type->air_defence >= 2 ? 2u : 3u;
		if (recorded & (1u << kind)) continue;
		recorded |= 1u << kind;
		check(unit, type, "unit_" + std::to_string(id));
	}
	if (!(recorded & (1u << 2))) {
		Player* rome = player(civ3::game_state, 1);
		City* capital = find_city(&the_city_list(), rome->capital);
		h.require(static_cast<bool>(capital), "Rome has a capital");
		for (int32_t id = 0; id < scenario->unit_type_count; ++id) {
			biq::UnitType* type = &scenario->unit_types[static_cast<uint32_t>(id)];
			if (type->name.view() != "Flak") continue;
			// Rome knows Flight in the save. The debug unit creator
			// (Shift+F1) can place the stock Flak at its capital.
			Unit* flak = rome->spawn_unit(civ3::game_state, id, capital->x, capital->y, -1, -1, 1, 0, -1);
			h.require(flak && type->air_defence >= 2, "The standard Flak has air defence");
			check(flak, type, "flak");
			recorded |= 1u << 2;
			break;
		}
	}
	h.require(recorded == 0xf, "The cases exercise transports, unarmed units, ordinary defenders and air defence");
}

CIV3_RULE_TEST("ai", "city_sell_replaced", "0x00433d40", test_power_plant_replacement);
CIV3_RULE_TEST("ai", "unit_ai_board_here", "0x0044d310", test_army_boarding);
CIV3_RULE_TEST("ai", "unit_ai_army", "0x004557d0", test_army_routes);
CIV3_RULE_TEST("ai", "unit_rescue_captive", "0x005c0b70", test_captive_capital);
CIV3_RULE_TEST("ai", "player_ai_propaganda_target", "0x0044a630", test_espionage_targets);
CIV3_RULE_TEST("ai", "unit_site_unclaimed", "0x0044d450", test_settler_claims);
CIV3_RULE_TEST("ai", "unit_escort_worth", "0x0044ad50", test_escort_scores);
CIV3_RULE_TEST("ai", "player_find_enemy_near", "0x00449810", test_nearby_opponents);
CIV3_RULE_TEST("ai", "player_best_government", "0x004448f0", test_government_choices);
CIV3_RULE_TEST("ai", "player_consider_revolution", "0x00444a10", test_revolution_choices);
CIV3_RULE_TEST("ai", "player_consider_mobilization", "0x00444b80", test_mobilization_choices);
CIV3_RULE_TEST("ai", "player_best_target_city", "0x00443f80", test_city_targets);
CIV3_RULE_TEST("ai", "city_ai_enough_defenders", "0x00435260", test_garrison);
CIV3_RULE_TEST("ai", "city_ai_choose_production", "0x0042c8a0", test_production_choice);
CIV3_RULE_TEST("ai", "city_ai_unit_value", "0x0042c030", test_unit_treasury_value);
CIV3_RULE_TEST("ai", "city_ai_rush_unit", "0x00436a10", test_ai_rush_unit);
CIV3_RULE_TEST("ai", "city_ai_rush_unit", "0x00436a10", test_rush_interest_reserve);
CIV3_RULE_TEST("ai", "city_ai_take_wonder", "0x00436d10", test_production_wonder);
CIV3_RULE_TEST("ai", "game_city_site_value", "0x00442480", test_city_sites);
CIV3_RULE_TEST("ai", "game_city_site_value", "0x00442480", test_site_radius);
CIV3_RULE_TEST("ai", "game_city_site_value", "0x00442480", test_site_advice_details);
CIV3_RULE_TEST("ai", "game_city_site_value", "0x00442480", test_chokepoint_score);
CIV3_RULE_TEST("ai", "unit_ai_seek_best_tile", "0x0044eb10", test_telepad_positions);
CIV3_RULE_TEST("ai", "map_city_site_value", "0x005d3830", test_start_sites);
CIV3_RULE_TEST("ai", "map_city_site_value", "0x005d3830", test_irrigable_starting_terrain);
CIV3_RULE_TEST("ai", "player_landmass_has_site", "0x00449cf0", test_island_without_site);
CIV3_RULE_TEST("ai", "unit_ai_move_settler", "0x0045f630", test_first_settler);
CIV3_RULE_TEST("ai", "unit_ai_move_settler", "0x0045f630", test_settler_in_full_empire);
CIV3_RULE_TEST("ai", "unit_ai_move_settler", "0x0045f630", test_settler_boarding);
CIV3_RULE_TEST("ai", "unit_ai_move_settler", "0x0045f630", test_settler_on_site);
CIV3_RULE_TEST("ai", "unit_ai_naval_transport", "0x0045a170", test_settler_transport);
CIV3_RULE_TEST("ai", "unit_ai_can_form_army", "0x005bc980", test_leader_choices);
CIV3_RULE_TEST("ai", "player_ai_tech_value", "0x00448bf0", test_technology_choices);
CIV3_RULE_TEST("ai", "player_ai_adjust_value", "0x00438470", test_trade_markup);
CIV3_RULE_TEST("ai", "player_ai_add_gold", "0x0043a5d0", test_trade_gold_balance);
CIV3_RULE_TEST("ai", "player_ai_offer_pact", "0x0043d8c0", test_pact_offer);
CIV3_RULE_TEST("ai", "player_ai_propose_passage", "0x0043dab0", test_passage_offer);
CIV3_RULE_TEST("ai", "player_ai_offer_peace", "0x0043d160", test_peace_offer);
CIV3_RULE_TEST("ai", "player_ai_demand_tribute", "0x0043b880", test_tribute_demands);
CIV3_RULE_TEST("ai", "player_ai_propose_loan", "0x0043c9b0", test_loan_offers);
CIV3_RULE_TEST("ai", "player_ai_propose_communications", "0x0043ceb0", test_contact_offers);
CIV3_RULE_TEST("ai", "player_ai_propose_luxury", "0x0043c700", test_proposals);
CIV3_RULE_TEST("ai", "player_balance_rates", "0x00444cc0", test_budget_rates);
CIV3_RULE_TEST("ai", "player_pay_unit_maintenance", "0x0055dfd0", test_unit_maintenance);
CIV3_RULE_TEST("ai", "unit_ai_air_danger_at", "0x0044b2a0", test_air_risk);
CIV3_RULE_TEST("ai", "player_ai_tech_value_untradeable", "0x00448bf0", test_untradeable_technology);
CIV3_RULE_TEST("ai", "city_best_worker_tile", "0x004362d0", test_worker_choices);
CIV3_RULE_TEST("ai", "city_best_worker_tile", "0x004362d0", test_worker_pollution);
CIV3_RULE_TEST("ai", "unit_ai_work_resource_route", "0x00454700", test_resource_roads);
CIV3_RULE_TEST("ai", "unit_auto_trade_routes", "0x00462670", test_automated_route_fallback);
CIV3_RULE_TEST("ai", "city_ai_prefers_irrigation", "0x0042b820", test_worker_terrain);
CIV3_RULE_TEST("ai", "city_assign_citizens", "0x00435520", test_governor_assignment);

void test_hotseat_ai_first_meeting(Harness& h) {
h.load_save("saves/hotseat_ai_meeting.SAV");
	Game* game = &the_game();
	const int32_t human_id = the_main_screen().screen_player;
	Player* human = player(civ3::game_state, human_id), *rival = player(civ3::game_state, 3);
	h.require(game->is_offline_mp && (game->human_players & 6u) == 6u &&
	          (game->player_bits & 8u) && !(game->human_players & 8u) &&
	          rival->city_count > 0 && human->city_count > 0,
	          "Two hotseat players and the AI have founded capitals");
	h.require(!rival->at_war[human_id] && !human->contact_waiting[3],
	          "The AI can queue its first greeting at peace");

	// 0x00501cd0 makes contact and sets the AI's meeting bit.
	// The offline AI turn queues this kind at 0x004470e7.
	rival->make_contact(civ3::game_state, human_id, false);
	h.require(rival->contact[human_id] & 2u, "The AI wants to meet the person it knows");
	h.set_game_rng(0x7fedcba9);
	h.set_crt_rng(0x7fedcba9);
	human->queue_ai_contact(civ3::game_state, 3, 0);
	h.check("ai_first_meeting_queued", Record()
	        .add("waiting", human->contact_waiting[3]).add("kind", human->contact_kind[3])
	        .hex("rng", h.game_rng()).hex("crt_rng", h.crt_rng()));

	// The original hotseat turn handles the live greeting at 0x004f5b7b.
	human->ai_greet(civ3::game_state, 3);
	TripleList* their_terms = &human->hotseat_offers[3], *our_terms = &human->lists_1ed0[3];
	h.check("player_ai_greet", "0x0056b5e0", "queued_contact_consumed", Record()
	        .add("waiting", human->contact_waiting[3]).add("kind", human->contact_kind[3])
	        .add("offer_pending", human->deal_waiting[3]).add("message", human->deal_message[3])
	        .add("their_terms", their_terms->count).add("our_terms", our_terms->count)
	        .hex("rng", h.game_rng()).hex("crt_rng", h.crt_rng()));
}

CIV3_RULE_TEST("ai", "player_queue_ai_contact", "0x0056b450", test_hotseat_ai_first_meeting);

void test_hotseat_ai_offer(Harness& h) {
constexpr uint32_t rival_id = 3;
	h.load_save("saves/hotseat_ai_meeting.SAV");
	Game* game = &the_game();
	const int32_t human_id = the_main_screen().screen_player;
	Player* human = player(civ3::game_state, human_id), *rival = player(civ3::game_state, rival_id);
	h.require(game->is_offline_mp && (game->human_players & 6u) == 6u &&
	          (game->player_bits & 8u) && !(game->human_players & 8u) &&
	          rival->city_count > 0 && human->city_count > 0 && !human->deal_waiting[static_cast<int32_t>(rival_id)],
	          "Two hotseat players and the AI have capitals and no pending trade");
	// In the offline turn, a first meeting queued at 0x004470e7
	// calls 0x0043dfd0 using 0x0056b5e0. Spain can learn Pottery
	// without a prerequisite (0x0056160c) and the debug treasury
	// command can give India enough cash to buy it.
	rival->make_contact(civ3::game_state, human_id, false);
	Scenario* scenario = &the_scenario();
	int32_t pottery = 0;
	while (pottery < scenario->tech_count && scenario->techs[pottery].name.view() != "Pottery") ++pottery;
	h.require(pottery < scenario->tech_count && human->can_research(civ3::game_state, pottery),
	          "India can learn Pottery");
	if (!rival->has_tech(civ3::game_state, pottery)) {
		h.require(rival->can_research(civ3::game_state, pottery), "Spain can learn Pottery first");
		rival->unlock_technology(civ3::game_state, pottery, 0u, 1u, 1u);
	}
	const int32_t money = human->gold_key + human->gold_rest;
	human->set_treasury(money + 1000);
	h.require(!rival->at_war[human_id] && (rival->contact[human_id] & 2u),
	          "The AI wants to meet and is at peace with the funded player");
	h.set_game_rng(seed);
	h.set_crt_rng(seed);

	// A prompted meeting calls the proposal chooser at 0x0043e056.
	// 0x00439cc9 delivers the proposal to the offline receiver's queue.
	rival->hold_meeting(civ3::game_state, human_id, true);
	TripleList* ours = &human->lists_1ed0[static_cast<int32_t>(rival_id)], *theirs = &human->hotseat_offers[static_cast<int32_t>(rival_id)];
	h.require(human->deal_waiting[static_cast<int32_t>(rival_id)] && ours->count && theirs->count,
	          "The AI queues a trade with terms on both sides");
	h.check("technology_purchase_queued", Record()
	        .add("waiting", human->deal_waiting[static_cast<int32_t>(rival_id)]).add("message", human->deal_message[static_cast<int32_t>(rival_id)])
	        .add("argument", human->deal_arg[static_cast<int32_t>(rival_id)]).add("from", human->deal_from[static_cast<int32_t>(rival_id)])
	        .add("no_audience", human->deal_no_audience[static_cast<int32_t>(rival_id)]).add("meeting", human->deal_meeting[static_cast<int32_t>(rival_id)])
	        .add("their_proposal", human->deal_their_proposal[static_cast<int32_t>(rival_id)])
	        .add("ours", OfferList::terms(ours)).add("theirs", OfferList::terms(theirs))
	        .hex("rng", h.game_rng()).hex("crt_rng", h.crt_rng()));
}

CIV3_RULE_TEST("ai", "player_queue_ai_deal", "0x0056b4a0", test_hotseat_ai_offer);

// A digest of what the AI's turns change: every unit's place, orders and
// health, every city's order and stores, and every player's treasury and
// research. The sweeps below record it after each choice.
uint32_t world_digest() {
	uint32_t hash = 2166136261u;
	const auto mix = [&](int32_t value) {
		for (uint32_t i = 0; i < 4; ++i) {
			hash ^= (static_cast<uint32_t>(value) >> (i * 8)) & 0xffu;
			hash *= 16777619u;
		}
	};
	IdList* units = &the_unit_list();
	for (int32_t id = 0; id <= units->last; ++id) {
		Unit* u = find_unit(units, id);
		if (!u) continue;
		mix(id);
		mix(u->owner);
		mix(u->type);
		mix(u->x);
		mix(u->y);
		mix(u->state);
		mix(u->damage);
		mix(u->moves_used);
		mix(u->container);
		mix(u->goto_x);
		mix(u->goto_y);
		mix(u->target_x);
		mix(u->target_y);
		mix(u->escortee);
		mix(u->job);
	}
	IdList* cities = &the_city_list();
	for (int32_t id = 0; id <= cities->last; ++id) {
		City* city = find_city(cities, id);
		if (!city) continue;
		mix(id);
		mix(city->owner);
		mix(city->order.type);
		mix(city->order.id);
		mix(city->shields);
		mix(city->food);
		mix(city->population.size);
		mix(city->population.specialists);
	}
	Game* game = &the_game();
	for (uint32_t id = 0; id < Player::count; ++id) {
		if (!(game->player_bits & (1u << id))) continue;
		Player* p = player(civ3::game_state, id);
		mix(p->gold_key + p->gold_rest);
		mix(p->research);
		mix(p->government);
		mix(p->tax_rate);
		mix(p->science_rate);
		mix(p->luxury_rate);
		for (uint32_t q = 0; q < Player::count; ++q) {
			mix(p->at_war[q]);
			mix(p->treaties[q]);
		}
	}
	return hash;
}

bool is_ai(int32_t id) {
	Game* game = &the_game();
	return id > 0 && (game->player_bits & (1u << id)) && !(game->human_players & (1u << id));
}

// The first strategy bit of a unit's type, which the dispatcher follows
// (0x004611f0), or 20 for none.
int32_t first_strategy(Unit* u) {
	const uint32_t s = the_scenario().unit_types[static_cast<uint32_t>(u->type)].ai_strategies;
	int32_t k = 0;
	while (k < 20 && !(s & (1u << k))) ++k;
	return k;
}

// Each AI strategy's first free-standing unit in a real game takes its
// turn: the AI's start of turn gives the moves (0x005b8f40's caller), and
// the unit's turn (0x00467130) asks the dispatcher at 0x004611f0 for every
// move. One unit of each strategy per save, and the barbarians' first unit.
void test_unit_turns(Harness& h) {
struct Fixture {
		const char* name;
		const char* save;
	};
	for (const Fixture& fixture : {
	         Fixture{"late", "saves/benchmark_civ3complete.SAV"},
	         Fixture{"war", "saves/doomstacked_gog.SAV"},
	         Fixture{"pacific", "saves/pacific_stealth_attack.SAV"},
	         Fixture{"kamikaze", "saves/pacific_kamikaze.SAV"},
	         Fixture{"nuclear", "saves/rome_nuclear_strikes.SAV"},
	         Fixture{"missiles", "saves/rome_air_missile_strikes.SAV"},
	         Fixture{"marauder", "saves/huns_amphibious_marauder.SAV"},
	         Fixture{"war_plan", "saves/idle_workers_war_plan.SAV"},
	         Fixture{"ancient", "saves/persia_cultures_ancient.SAV"},
	         Fixture{"middle_ages", "saves/middle_ages_flags.SAV"},
	         Fixture{"regicide", "saves/rome_regicide.SAV"},
	     }) {
		h.load_save(fixture.save);
		IdList* units = &the_unit_list();
		uint32_t seen = 0;
		bool barbarian = false;
		int32_t turns = 0;
		for (int32_t id = 0; id <= units->last; ++id) {
			Unit* u = find_unit(units, id);
			if (!u || u->container != -1) continue;
			const int32_t owner = u->owner;
			int32_t k;
			if (owner == 0) {
				if (barbarian) continue;
				barbarian = true;
				k = -1;
			} else {
				if (!is_ai(owner)) continue;
				k = first_strategy(u);
				if (seen & (1u << k)) continue;
				seen |= 1u << k;
			}
			const int32_t type = u->type, x = u->x, y = u->y, state = u->state;
			u->start_turn(civ3::game_state);
			h.set_game_rng(seed);
			h.set_crt_rng(seed);
			u->take_turn(civ3::game_state);
			Unit* after = find_unit(units, id);
			const std::string name = std::string(fixture.name) + (k < 0 ? std::string("_barbarian") : "_strategy_" + std::to_string(k));
			h.check(name, Record().add("unit", id).add("owner", owner).add("type", type).add("x", x).add("y", y)
			        .add("state", state).add("alive", static_cast<bool>(after))
			        .add("x_after", after ? after->x : -1).add("y_after", after ? after->y : -1)
			        .add("state_after", after ? after->state : -1)
			        .add("container_after", after ? after->container : -1)
			        .add("escortee_after", after ? after->escortee : -1)
			        .add("goto", after ? std::to_string(after->goto_x) + "," + std::to_string(after->goto_y) : "-")
			        .hex("world", world_digest()).hex("rng", h.game_rng()).hex("crt_rng", h.crt_rng()));
			++turns;
		}
		h.require(turns > 0, "The save has AI units");
	}
}

// The AI's own units' standing orders, both passes (0x00449b20): the
// workers' jobs first, then every other unit's orders by strategy pass.
void test_player_unit_orders(Harness& h) {
struct Fixture {
		const char* name;
		const char* save;
		uint32_t ruler;
	};
	for (const Fixture& fixture : {
	         Fixture{"late_rival", "saves/benchmark_civ3complete.SAV", 2},
	         Fixture{"war_rival", "saves/doomstacked_gog.SAV", 4},
	         Fixture{"workers_rival", "saves/idle_workers_gog.SAV", 4},
	         Fixture{"pacific_rival", "saves/pacific_stealth_attack.SAV", 5},
	     }) {
		h.load_save(fixture.save);
		Player* ruler = player(civ3::game_state, fixture.ruler);
		h.require(is_ai(fixture.ruler) && ruler->unit_count > 0, "The saved AI has units");
		IdList* units = &the_unit_list();
		for (int32_t id = 0; id <= units->last; ++id) {
			Unit* u = find_unit(units, id);
			if (u && u->owner == static_cast<int32_t>(fixture.ruler)) u->start_turn(civ3::game_state);
		}
		for (const bool first : {true, false}) {
			h.set_game_rng(seed);
			h.set_crt_rng(seed);
			const int32_t before = ruler->unit_count;
			ruler->run_unit_orders(civ3::game_state, first);
			h.check(std::string(fixture.name) + (first ? "_jobs" : "_orders"), Record().add("ruler", fixture.ruler)
			        .add("units_before", before).add("units_after", ruler->unit_count)
			        .hex("world", world_digest()).hex("rng", h.game_rng()).hex("crt_rng", h.crt_rng()));
		}
	}
}

// The first turn between the players (perform_interturn, 0x004f5ef0) of a
// new Quick Start game on a random world: each AI's start of turn and both
// unit-order passes (0x00449b20) take its Settler to 0x0045f630, which
// founds the first city where it starts unless the site is blocked; no
// city can block it before the first turn, so every AI ends the turn with
// a capital whatever the world. The world's seed is new each run;
// CIV3R_RULE_SEED repeats one. The person's turn is not played.
void test_first_turn_capitals(Harness& h) {
	uint32_t world = 0;
	if (const char* fixed = std::getenv("CIV3R_RULE_SEED")) world = static_cast<uint32_t>(std::strtoul(fixed, nullptr, 0));
	while (world == 0) world = std::random_device()();
	char seed_text[16];
	std::snprintf(seed_text, sizeof(seed_text), "0x%08x", world);
	const auto require = [&](bool condition, std::string_view detail) {
		h.require(condition, std::string(detail) + " (CIV3R_RULE_SEED=" + seed_text + ")");
	};
	h.new_game(world);
	Game* game = &the_game();
	std::vector<int32_t> ais;
	for (int32_t id = 1; id < int32_t{Player::count}; ++id) {
		if (!is_ai(id)) continue;
		require(player(civ3::game_state, id)->city_count == 0, "No AI has a city before the first turn");
		ais.push_back(id);
	}
	require(!ais.empty(), "The new game has AI players");
	const int32_t turn = game->turn;
	h.set_game_rng(world);
	civ3::world::interturn(civ3::game_state);
	require(game->turn == turn + 1, "The interturn ends the first turn");
	int32_t without = 0;
	for (const int32_t id : ais) {
		Player* owner = player(civ3::game_state, id);
		City* capital = find_city(&the_city_list(), owner->capital);
		if (capital && capital->owner == id) continue;
		++without;
		std::fprintf(stderr, "AI %d has no capital after the first turn (CIV3R_RULE_SEED=%s)\n", id, seed_text);
	}
	require(without == 0, "Every AI founds its capital on the first turn");
	h.check("every_ai_founds_capital", Record().add("ais_without_capital", without));
}

std::string order_text(City* city) {
	return std::to_string(city->order.type) + ":" + std::to_string(city->order.id);
}

// Up to six cities of each AI in a real game: what its slots tell the
// production, worker and defence choices (ai_city_slots.cpp), then what its
// production choice (0x0042c8a0) picks, then its AI turn (0x00433ee0: the
// threat's drafts and defenders, flag rushes, upgrades and the reasons it
// hurries), then the set-production slot (0x00436fe0) with the defender
// request and the costliest build (0x00436bb0).
void test_city_turns(Harness& h) {
struct Fixture {
		const char* name;
		const char* save;
		int32_t gold;
	};
	for (const Fixture& fixture : {
	         Fixture{"late", "saves/benchmark_civ3complete.SAV", -1},
	         Fixture{"late_rich", "saves/benchmark_civ3complete.SAV", 5000},
	         Fixture{"war", "saves/doomstacked_gog.SAV", -1},
	         Fixture{"war_rich", "saves/doomstacked_gog.SAV", 5000},
	         Fixture{"espionage", "saves/xerxes_espionage.SAV", 3000},
	         Fixture{"ancient", "saves/persia_cultures_ancient.SAV", 400},
	         Fixture{"pacific", "saves/pacific_stealth_attack.SAV", 3000},
	         Fixture{"flags", "saves/middle_ages_flags.SAV", 1000},
	         Fixture{"weary", "saves/iroquois_democracy_war_weary.SAV", 2000},
	     }) {
		h.load_save(fixture.save);
		IdList* cities = &the_city_list();
		int32_t taken[Player::count] = {};
		int32_t checked = 0;
		if (fixture.gold >= 0) {
			// A lump-sum trade can leave the AI this much (0x004c2350).
			for (uint32_t id = 1; id < Player::count; ++id)
				if (is_ai(static_cast<int32_t>(id))) player(civ3::game_state, id)->set_treasury(fixture.gold);
		}
		for (int32_t id = 0; id <= cities->last; ++id) {
			City* city = find_city(cities, id);
			if (!city || !is_ai(city->owner) || taken[city->owner] >= 6) continue;
			++taken[city->owner];
			Player* owner = player(civ3::game_state, city->owner);
			const std::string name = std::string(fixture.name) + "_city_" + std::to_string(id);
			h.set_game_rng(seed);
			h.set_crt_rng(seed);
			if (fixture.gold < 0) {
				Scratch<int32_t> flags;
				Scratch<uint8_t> holds, ships;
				const bool flagged = static_cast<bool>(city->flag_needs(civ3::game_state, flags.ptr(), holds.ptr(), ships.ptr()));
				const int32_t defender = city->best_defender(civ3::game_state, 0u, 0u);
				const int32_t draftable = city->best_defender(civ3::game_state, 1u, 0u);
				const int32_t with_offence = city->best_defender(civ3::game_state, 0u, 1u);
				const bool order_counts = city->order.type == City::unit &&
				                          static_cast<bool>(city->counts_unit(civ3::game_state, nullptr, city->order.id));
				h.check("city_ai_flags", "0x0042c3a0", name, Record().add("owner", city->owner)
				        .add("wanted", city->defenders_wanted(civ3::game_state))
				        .add("supported", city->supported_units(civ3::game_state))
				        .add("faces", city->luxury_faces(civ3::game_state, false))
				        .add("faces_market", city->luxury_faces(civ3::game_state, true))
				        .add("polluted", static_cast<bool>(city->has_polluted_tile(civ3::game_state)))
				        .add("idle_tiles", city->tiles_without_jobs(civ3::game_state, 0u))
				        .add("idle_tiles_exact", city->tiles_without_jobs(civ3::game_state, 1u))
				        .add("worst_tile", city->worst_worked_tile(civ3::game_state))
				        .add("defender", defender).add("draftable", draftable).add("with_offence", with_offence)
				        .add("keeps_defender", defender >= 0 && city->keeps_defender(civ3::game_state, defender))
				        .add("enough", static_cast<bool>(city->enough_defenders(civ3::game_state)))
				        .add("order_counts", order_counts).add("flagged", flagged).add("flags", flags.get())
				        .add("holds", holds.get()).add("ships", ships.get())
				        .hex("rng", h.game_rng()).hex("crt_rng", h.crt_rng()));
			}
			const std::string before = order_text(city);
			ScratchObject<CityOrder> choice;
			h.set_game_rng(seed);
			h.set_crt_rng(seed);
			city->choose_production(civ3::game_state, choice.ptr());
			const std::string chosen = std::to_string(choice->type) + ":" + std::to_string(choice->id);
			const int32_t gold = owner->gold_key + owner->gold_rest, shields = city->shields, units = owner->unit_count;
			city->ai_manage(civ3::game_state);
			const std::string managed = order_text(city);
			const int32_t spent = gold - (owner->gold_key + owner->gold_rest);
			const int32_t shields_after = city->shields, drafted = owner->unit_count - units;
			city->ai_set_production(civ3::game_state, 1u);
			const std::string asked = order_text(city);
			city->build_costliest(civ3::game_state);
			h.check(name, Record().add("owner", city->owner).add("before", before).add("chosen", chosen)
			        .add("managed", managed).add("gold_spent", spent).add("shields", shields).add("shields_after", shields_after)
			        .add("drafted", drafted).add("defender_asked", asked).add("costliest", order_text(city))
			        .hex("rng", h.game_rng()).hex("crt_rng", h.crt_rng()));
			++checked;
		}
		h.require(checked > 0, "The save has AI cities");
	}
}

// The player-level choices of each AI with cities: its research and the
// noise of it (0x00449530), the techs it would get from the human and the
// maps' values (0x0044a5b0, 0x00449590), its best unit (0x00448b00), its
// units by strategy where its capital stands (0x00449ea0, 0x00449f60), the
// raiders and rival navies it fears (0x00449db0, 0x0044a0c0), whether it
// keeps each other player's city that would go over to it or razes it once
// captured (0x00443a60, 0x00443b60), the other players' units it sees as
// enemies (0x00558f70) and as military (0x0044a950), and whether its research target is reachable
// (0x005614e0).
void test_player_choices(Harness& h) {
for (const char* save : {"saves/benchmark_civ3complete.SAV", "saves/doomstacked_gog.SAV",
	                         "saves/persia_cultures_ancient.SAV", "saves/pacific_stealth_attack.SAV",
	                         "saves/xerxes_rich_rivals_war_plan.SAV"}) {
		h.load_save(save);
		const std::string fixture = std::string(save).substr(6, std::string(save).size() - 10);
		IdList* units = &the_unit_list();
		for (uint32_t id = 2; id < Player::count; ++id) {
			if (!is_ai(static_cast<int32_t>(id))) continue;
			Player* ai = player(civ3::game_state, id);
			City* capital = find_city(&the_city_list(), ai->capital);
			if (!capital) continue;
			const int32_t land = map::tile_at(civ3::game_state, capital->x, capital->y)->get_landmass();
			h.set_game_rng(seed);
			h.set_crt_rng(seed);
			const int32_t research = ai->choose_research(civ3::game_state, 0u);
			const int32_t noisy = ai->choose_research(civ3::game_state, 1u);
			const int32_t from_human = ai->best_tech_from(civ3::game_state, 1);
			const int32_t map_all = ai->map_value(civ3::game_state, 1, false);
			const int32_t map_territory = ai->map_value(civ3::game_state, 1, true);
			const int32_t best = ai->best_unit(civ3::game_state);
			std::string strategies;
			for (const int32_t s : {0, 1, 2, 8, 10, 12, 13}) {
				if (!strategies.empty()) strategies += ',';
				strategies += std::to_string(ai->strategy_units_on(civ3::game_state, s, land)) + "/" +
				              std::to_string(ai->units_of_strategy_on(civ3::game_state, s, land));
			}
			// Each other player's city as one that would go over to it, and
			// as one it captured: a digit each, by city id.
			std::string keeps, razes;
			IdList* cities = &the_city_list();
			for (int32_t c = 0; c <= cities->last; ++c) {
				City* city = find_city(cities, c);
				if (!city || city->owner == static_cast<int32_t>(id)) continue;
				keeps += ai->accepts_converted_city(civ3::game_state, city) ? '1' : '0';
				razes += ai->razes_captured_city(civ3::game_state, city) ? '1' : '0';
			}
			// The other players' units it counts as enemies and as military.
			int32_t enemies = 0, military = 0;
			for (int32_t u = 0; u <= units->last; ++u) {
				Unit* unit = find_unit(units, u);
				if (!unit || unit->owner == static_cast<int32_t>(id)) continue;
				if (ai->is_enemy_unit(civ3::game_state, unit) != 0) ++enemies;
				if (unit->has_military_ability(civ3::game_state)) ++military;
			}
			const bool reachable = research >= 0 && ai->tech_reachable(civ3::game_state, research);
			h.check(fixture + "_" + std::to_string(id), Record().add("research", research).add("noisy", noisy)
			        .add("current", ai->research).add("reachable", reachable)
			        .add("tech_from_human", from_human).add("map_all", map_all).add("map_territory", map_territory)
			        .add("best_unit", best).add("landmass", land).add("strategies", strategies)
			        .add("raiders", ai->raiders_in_range(civ3::game_state))
			        .add("navy", ai->rivals_navy(civ3::game_state, 0u)).add("armed_navy", ai->rivals_navy(civ3::game_state, 1u))
			        .add("keeps_converted", keeps).add("razes_captured", razes)
			        .add("enemy_units", enemies).add("military_units", military)
			        .hex("rng", h.game_rng()).hex("crt_rng", h.crt_rng()));
		}
	}
}

// The player turn's choices that change the game, one AI at a time in the
// order the turn makes them: its landmasses' bits and targets (0x004484c0),
// its government (0x00444970), its spies' plans (0x00445490), its research
// (0x00561830, as the turn sets the suggestion) and the rushes of its cities
// when it goes to war (0x00448790).
void test_player_turn_choices(Harness& h) {
for (const char* save : {"saves/benchmark_civ3complete.SAV", "saves/doomstacked_gog.SAV",
	                         "saves/xerxes_espionage.SAV", "saves/xerxes_rich_rivals_war_plan.SAV"}) {
		h.load_save(save);
		const std::string fixture = std::string(save).substr(6, std::string(save).size() - 10);
		for (uint32_t id = 2; id < Player::count; ++id) {
			if (!is_ai(static_cast<int32_t>(id))) continue;
			Player* ai = player(civ3::game_state, id);
			if (ai->city_count == 0) continue;
			// The AI gains this much from a lump-sum trade (0x004c2350), so
			// the rushes can spend.
			ai->set_treasury(2500);
			h.set_game_rng(seed);
			h.set_crt_rng(seed);
			const int32_t landmasses = ai->landmass_count;
			ai->recompute_landmasses(civ3::game_state, true);
			const int32_t government = ai->government;
			ai->update_government(civ3::game_state);
			const int32_t government_after = ai->government;
			ai->plan_espionage(civ3::game_state);
			const int32_t suggestion = ai->choose_research(civ3::game_state, 1u);
			const int32_t set = suggestion >= 0 ? ai->set_research(suggestion) : -2;
			const int32_t gold = ai->gold_key + ai->gold_rest;
			ai->cities_rush_unit(civ3::game_state);
			h.check(fixture + "_" + std::to_string(id), Record().add("landmasses", landmasses)
			        .add("landmasses_after", ai->landmass_count).add("government", government)
			        .add("government_after", government_after).add("anarchy", ai->anarchy_turns)
			        .add("suggestion", suggestion).add("set", set).add("research", ai->research)
			        .add("rush_spent", gold - (ai->gold_key + ai->gold_rest))
			        .hex("world", world_digest()).hex("rng", h.game_rng()).hex("crt_rng", h.crt_rng()));
		}
	}
}

// The trades between two AIs (0x0043f3f0 for each pair through
// 0x0043f370, at the turn's start) and their treaties (0x0043e470), which
// need no person; then the expiry of each AI's deals (0x0043a790).
void test_ai_trades(Harness& h) {
for (const char* save : {"saves/benchmark_civ3complete.SAV", "saves/doomstacked_gog.SAV",
	                         "saves/persia_cultures_ancient.SAV", "saves/persia_cultures_industrial.SAV",
	                         "saves/xerxes_rich_rivals_war_plan.SAV", "saves/iroquois_growth_limit.SAV"}) {
		h.load_save(save);
		const std::string fixture = std::string(save).substr(6, std::string(save).size() - 10);
		for (uint32_t id = 2; id < Player::count; ++id) {
			if (!is_ai(static_cast<int32_t>(id))) continue;
			Player* ai = player(civ3::game_state, id);
			for (uint32_t q = 2; q < Player::count; ++q) {
				if (q == id || !is_ai(static_cast<int32_t>(q)) || !(ai->contact[q] & Player::has_contact)) continue;
				h.set_game_rng(seed);
				h.set_crt_rng(seed);
				ai->propose_treaties(civ3::game_state, static_cast<int32_t>(q));
				h.check("player_propose_treaties", "0x0043e470", fixture + "_" + std::to_string(id) + "_" + std::to_string(q),
				        Record().add("war", ai->at_war[q] != 0).add("treaties", ai->treaties[q])
				        .add("alliances", ai->alliances[q]).add("embargoes", ai->embargoes[q])
				        .hex("world", world_digest()).hex("rng", h.game_rng()).hex("crt_rng", h.crt_rng()));
			}
			h.set_game_rng(seed);
			h.set_crt_rng(seed);
			ai->negotiate_all(civ3::game_state);
			h.check(fixture + "_" + std::to_string(id), Record().add("techs", ai->tech_count)
			        .hex("world", world_digest()).hex("rng", h.game_rng()).hex("crt_rng", h.crt_rng()));
			h.set_game_rng(seed);
			h.set_crt_rng(seed);
			ai->expire_deals(civ3::game_state);
			h.check("player_expire_deals", "0x0043a790", fixture + "_" + std::to_string(id),
			        Record().hex("world", world_digest()).hex("rng", h.game_rng()).hex("crt_rng", h.crt_rng()));
		}
	}
}

// Each AI that knows the human and the offers its turn's meeting makes
// (player_begin_turn, 0x00446840): an alliance or embargo against a third
// player (0x0043dbc0, 0x0043de10) with the meeting's flags, its terms for
// peace at war (0x0043d610, as the diplomacy screen asks), whether the
// human's units crowd it (0x00440cc0), and the counter-offers the
// diplomacy screen asks for (0x0043bcd0): what the human must add for a
// tech of the AI's, and what the AI would give for one of the human's.
void test_offers_to_human(Harness& h) {
for (const char* save : {"saves/benchmark_civ3complete.SAV", "saves/doomstacked_gog.SAV",
	                         "saves/iroquois_democracy_war_weary.SAV", "saves/persia_cultures_industrial.SAV",
	                         "saves/xerxes_rich_rivals_tribute.SAV", "saves/xerxes_rich_rivals_war_plan.SAV",
	                         "saves/persia_cultures_ancient.SAV"}) {
		h.load_save(save);
		const std::string fixture = std::string(save).substr(6, std::string(save).size() - 10);
		Player* human = player(civ3::game_state, 1);
		Scenario* scenario = &the_scenario();
		for (uint32_t id = 2; id < Player::count; ++id) {
			if (!is_ai(static_cast<int32_t>(id))) continue;
			Player* ai = player(civ3::game_state, id);
			if (!(ai->contact[1] & Player::has_contact) || ai->city_count == 0) continue;
			const std::string name = fixture + "_" + std::to_string(id);
			Record result;
			result.add("war", ai->at_war[1] != 0);
			h.set_game_rng(seed);
			h.set_crt_rng(seed);
			{
				const OfferList theirs{}, ours{};
				Scratch<int32_t> third(-1);
				const bool made = ai->ai_offer_alliance(civ3::game_state, theirs.list(), ours.list(), 1, 1u, 1u, third.ptr());
				result.add("alliance", made).add("alliance_against", third.get()).add("alliance_terms", theirs.terms() + "|" + ours.terms());
			}
			{
				const OfferList theirs{}, ours{};
				Scratch<int32_t> third(-1);
				const bool made = ai->ai_offer_embargo(civ3::game_state, theirs.list(), ours.list(), 1, 1u, 1u, third.ptr());
				result.add("embargo", made).add("embargo_against", third.get()).add("embargo_terms", theirs.terms() + "|" + ours.terms());
			}
			{
				const OfferList first{}, second{};
				const bool made = ai->peace_terms(civ3::game_state, first.list(), second.list(), 1);
				result.add("peace_terms", made).add("peace_asks", first.terms()).add("peace_gives", second.terms());
			}
			result.add("crowded", ai->crowded_by(civ3::game_state, 1));
			h.check("player_ai_offer_alliance", "0x0043dbc0", name, result.hex("rng", h.game_rng()).hex("crt_rng", h.crt_rng()));

			int32_t theirs_tech = -1, ours_tech = -1;
			for (int32_t t = 0; t < scenario->tech_count; ++t) {
				if (theirs_tech < 0 && ai->has_tech(civ3::game_state, t) && human->can_research(civ3::game_state, t)) theirs_tech = t;
				if (ours_tech < 0 && human->has_tech(civ3::game_state, t) && ai->can_research(civ3::game_state, t)) ours_tech = t;
			}
			constexpr int32_t item_tech = 8;
			Record counter;
			counter.add("ai_tech", theirs_tech).add("human_tech", ours_tech);
			h.set_game_rng(seed);
			h.set_crt_rng(seed);
			if (theirs_tech >= 0) {
				// The human asks for the AI's tech and asks what it wants
				// for it (diplomacy_click.cpp, say_ask_for_counter).
				const OfferList offered{}, asked{};
				asked.list()->append(item_tech, theirs_tech, 0);
				const bool made = ai->make_up_deal(civ3::game_state, offered.list(), asked.list(), 1, 0u, 1u, true);
				counter.add("wants", made).add("wanted", offered.terms());
			}
			if (ours_tech >= 0) {
				// The human offers its tech and asks what the AI gives for it
				// (say_ask_for_exchange).
				const OfferList given{}, offered{};
				offered.list()->append(item_tech, ours_tech, 0);
				const bool made = human->make_up_deal(civ3::game_state, given.list(), offered.list(), static_cast<int32_t>(id), 0u, 1u, false);
				counter.add("gives", made).add("given", given.terms());
			}
			h.check("player_ai_make_up_deal", "0x0043bcd0", name, counter.hex("rng", h.game_rng()).hex("crt_rng", h.crt_rng()));
		}
	}
}

// Whether the AI's forced proposal (0x00439a10's `forced`) finds one, by
// the makers it tries in order. Without haggling they draw nothing.
bool has_forced_proposal(Player* ai, int32_t q) {
	const auto made = [&]<auto Propose>() {
		const OfferList first{}, second{};
		return (ai->*Propose)(civ3::game_state, first.list(), second.list(), q, false, true);
	};
	if (made.operator()<&Player::propose_luxury>() || made.operator()<&Player::propose_tech>() ||
	    made.operator()<&Player::propose_map_1>() || made.operator()<&Player::propose_map_0>())
		return true;
	const OfferList first{}, second{};
	Scratch<int32_t> third(-1);
	return ai->propose_communications(civ3::game_state, first.list(), second.list(), q, false, true, third.ptr());
}

// The human's units the AI sees in its territory, which its warning names
// the nearest city for (0x004380f0's search).
int32_t visible_intruders(Player* ai) {
	IdList* units = &the_unit_list();
	int32_t count = 0;
	for (int32_t id = 0; id <= units->last; ++id) {
		Unit* u = find_unit(units, id);
		if (!u || u->owner != 1 || !u->is_visible_to(civ3::game_state, ai->id, 0u)) continue;
		if ((map::tile_at(civ3::game_state, u->x, u->y)->get_territory() & 0xff) == ai->id) ++count;
	}
	return count;
}

// The AI's meetings with the human of a single-player game, which open the
// diplomacy screen; the human leaves each with Escape (the threat after its first answer). The turn's start
// holds the meeting its contact asks for (0x0043dfd0): the greeting, or
// with `propose` a forced proposal (0x00439a10) else the warning; it warns
// (0x004380f0) and threatens (0x00438370) intruders.
void test_human_meetings(Harness& h) {
constexpr uint32_t contact_new = 0x40;
	struct Fixture {
		const char* save;
		uint32_t ai;
	};
	for (const Fixture& fixture : {Fixture{"saves/persia_cultures_industrial.SAV", 2},
	                               Fixture{"saves/benchmark_civ3complete.SAV", 3},
	                               Fixture{"saves/iroquois_growth_limit.SAV", 6}}) {
		const std::string name = std::string(fixture.save).substr(6, std::string(fixture.save).size() - 10) + "_" +
		                         std::to_string(fixture.ai);
		const auto record = [&](Player* ai) {
			Player* human = player(civ3::game_state, 1);
			return Record().add("contact", ai->contact[1]).add("wait", ai->unknown_b30[1])
			    .add("threats", human->relations[static_cast<int32_t>(fixture.ai)][Player::threats])
			    .add("war", ai->at_war[1] != 0).add("treaties", ai->treaties[1])
			    .add("ai_gold", ai->gold_key + ai->gold_rest).add("human_gold", human->gold_key + human->gold_rest)
			    .hex("world", world_digest()).hex("rng", h.game_rng()).hex("crt_rng", h.crt_rng());
		};
		const auto fresh = [&] {
			h.load_save(fixture.save);
			Player* ai = player(civ3::game_state, fixture.ai);
			h.require(is_ai(static_cast<int32_t>(fixture.ai)) && (ai->contact[1] & Player::has_contact) &&
			          the_main_screen().screen_player == 1 && !the_game().is_offline_mp,
			          "The AI knows the single player");
			h.set_game_rng(seed);
			h.set_crt_rng(seed);
			return ai;
		};
		{
			Player* ai = fresh();
			h.queue_input("key ESCAPE");
			ai->hold_meeting(civ3::game_state, 1, false);
			h.check("player_hold_meeting", "0x0043dfd0", name + "_greeting", record(ai));
		}
		{
			Player* ai = fresh();
			// The start of the turn's intruder count sets the contact's
			// new-units bit (0x00446840) before it warns.
			ai->contact[1] |= contact_new;
			const bool proposal = has_forced_proposal(ai, 1);
			const int32_t intruders = visible_intruders(ai);
			if (proposal || intruders > 0) h.queue_input("key ESCAPE");
			ai->hold_meeting(civ3::game_state, 1, true);
			h.check("player_hold_meeting", "0x0043dfd0", name + "_proposal_or_warning",
			        record(ai).add("proposal", proposal).add("intruders", intruders));
		}
		{
			Player* ai = fresh();
			const int32_t intruders = visible_intruders(ai);
			if (intruders > 0) h.queue_input("key ESCAPE");
			ai->warn_intruder(civ3::game_state, 1);
			h.check("player_ai_warn_intruder", "0x004380f0", name, record(ai).add("intruders", intruders));
		}
		{
			Player* ai = fresh();
			// The threat's first answer, "Our mistake", sends the troops
			// home; Escape then leaves.
			h.queue_input("click 480 492; wait idle; key ESCAPE");
			ai->threaten_intruder(civ3::game_state, 1);
			h.check("player_ai_threaten_intruder", "0x00438370", name, record(ai));
		}
	}
}

// The hotseat AI's unforced proposals (0x00439a10, its turn's meeting
// at 0x0044740f): the makers it tries and the draws that let each one go
// to the receiver's queue (0x0056b4a0); then the receiver's turn opens the
// screen with the queued deal (0x0056b680), which the person leaves.
void test_hotseat_proposals(Harness& h) {
constexpr uint32_t rival_id = 3;
	// The chances of each proposal come from rand() (0x0043a00c on).
	for (const uint32_t crt_seed : {0u, 1u, 2u, 3u, 4u, 5u, seed}) {
		h.load_save("saves/hotseat_ai_meeting.SAV");
		const int32_t human_id = the_main_screen().screen_player;
		Player* human = player(civ3::game_state, human_id), *rival = player(civ3::game_state, rival_id);
		h.require(the_game().is_offline_mp && !rival->at_war[human_id] && !human->deal_waiting[static_cast<int32_t>(rival_id)],
		          "The hotseat AI is at peace with no pending trade");
		// First contact (0x00501cd0), the debug treasury and Spain's
		// Pottery give the two something to trade, as in
		// test_hotseat_ai_offer.
		rival->make_contact(civ3::game_state, human_id, false);
		human->set_treasury(human->gold_key + human->gold_rest + 1000);
		Scenario* scenario = &the_scenario();
		int32_t pottery = 0;
		while (pottery < scenario->tech_count && scenario->techs[pottery].name.view() != "Pottery") ++pottery;
		h.require(pottery < scenario->tech_count && human->can_research(civ3::game_state, pottery),
		          "India can learn Pottery");
		if (!rival->has_tech(civ3::game_state, pottery)) rival->unlock_technology(civ3::game_state, pottery, 0u, 1u, 1u);
		h.set_game_rng(seed);
		h.set_crt_rng(crt_seed);
		const bool made = rival->propose(civ3::game_state, human_id, 0u);
		TripleList* ours = &human->lists_1ed0[static_cast<int32_t>(rival_id)], *theirs = &human->hotseat_offers[static_cast<int32_t>(rival_id)];
		const bool waiting = human->deal_waiting[static_cast<int32_t>(rival_id)] != 0;
		const std::string name = "crt_seed_" + std::to_string(crt_seed);
		h.check(name, Record().add("made", made).add("waiting", waiting)
		        .add("message", human->deal_message[static_cast<int32_t>(rival_id)]).add("argument", human->deal_arg[static_cast<int32_t>(rival_id)])
		        .add("ours", OfferList::terms(ours)).add("theirs", OfferList::terms(theirs))
		        .add("wait", rival->unknown_b30[human_id])
		        .hex("rng", h.game_rng()).hex("crt_rng", h.crt_rng()));
		if (!waiting) continue;
		// The audience the receiver is asked for; the person declines.
		h.queue_input("click 730 252");
		human->ai_propose(civ3::game_state, rival_id);
		h.check("player_ai_propose", "0x0056b680", name, Record()
		        .add("waiting", human->deal_waiting[static_cast<int32_t>(rival_id)]).add("message", human->deal_message[static_cast<int32_t>(rival_id)])
		        .add("ours", OfferList::terms(&human->lists_1ed0[static_cast<int32_t>(rival_id)]))
		        .add("theirs", OfferList::terms(&human->hotseat_offers[static_cast<int32_t>(rival_id)]))
		        .add("treaties", rival->treaties[human_id])
		        .add("human_gold", human->gold_key + human->gold_rest)
		        .hex("rng", h.game_rng()).hex("crt_rng", h.crt_rng()));
	}
}

int32_t type_named(std::string_view name) {
	Scenario* scenario = &the_scenario();
	for (int32_t id = 0; id < scenario->unit_type_count; ++id)
		if (scenario->unit_types[static_cast<uint32_t>(id)].name.view() == name) return id;
	return -1;
}

// The strategies no saved AI unit stands for: the explorers (3), cruise
// missiles (5), air transports (9), leaders (14), naval missile carriers
// (17) and flag units (18). The game's debug unit creator (0x004e6cb0, the
// main screen's Shift+F1) puts each in a coastal city of the AI at war,
// where its turn (0x00467130) dispatches it (0x004611f0).
void test_spawned_unit_turns(Harness& h) {
struct Fixture {
		const char* name;
		const char* save;
		uint32_t ai;
	};
	for (const Fixture& fixture : {Fixture{"war", "saves/doomstacked_gog.SAV", 4},
	                               Fixture{"peace", "saves/benchmark_civ3complete.SAV", 2}}) {
		for (const char* type_name : {"Explorer", "Cruise Missile", "Helicopter", "Leader", "Nuclear Submarine", "Princess"}) {
			h.load_save(fixture.save);
			Player* ai = player(civ3::game_state, fixture.ai);
			h.require(is_ai(static_cast<int32_t>(fixture.ai)), "The saved rival is an AI");
			Map* map = &the_map();
			IdList* cities = &the_city_list();
			City* port = nullptr;
			for (int32_t id = 0; id <= cities->last && !port; ++id) {
				City* city = find_city(cities, id);
				Scratch<int32_t> direction, sea;
				if (city && city->owner == static_cast<int32_t>(fixture.ai) &&
				    map->sea_direction(civ3::game_state, city->x, city->y, city->owner, direction.ptr(), sea.ptr()) &&
				    direction.get() > 0)
					port = city;
			}
			h.require(static_cast<bool>(port), "The AI has a port");
			// The scenario has two Nuclear Submarines; the second is the
			// missile carrier (strategy 17).
			int32_t type = type_named(type_name);
			if (std::string_view(type_name) == "Nuclear Submarine") {
				Scenario* scenario = &the_scenario();
				for (int32_t id = type + 1; id < scenario->unit_type_count; ++id)
					if (scenario->unit_types[static_cast<uint32_t>(id)].name.view() == type_name) type = id;
			}
			h.require(type >= 0, "The stock rules have the unit");
			Unit* u = ai->spawn_unit(civ3::game_state, type, port->x, port->y, -1, -1, 1, 0, -1);
			h.require(static_cast<bool>(u), "The debug creator places the unit in the port");
			const int32_t id = u->id;
			u->start_turn(civ3::game_state);
			h.set_game_rng(seed);
			h.set_crt_rng(seed);
			u->take_turn(civ3::game_state);
			Unit* after = find_unit(&the_unit_list(), id);
			h.check(std::string(fixture.name) + "_strategy_" + std::to_string(first_strategy(u)),
			        Record().add("type", type).add("port", port->id).add("x", port->x).add("y", port->y)
			        .add("alive", static_cast<bool>(after))
			        .add("x_after", after ? after->x : -1).add("y_after", after ? after->y : -1)
			        .add("state_after", after ? after->state : -1)
			        .add("container_after", after ? after->container : -1)
			        .hex("world", world_digest()).hex("rng", h.game_rng()).hex("crt_rng", h.crt_rng()));
		}
	}
}

// A settler's escort list in Madrid: riflemen join it by the defender's
// escort search (0x0044ec70, unit_set_escortee 0x005b2f10 and
// unit_add_escorter 0x005b2cd0), the settler's wants and checks (slots
// 0x14, 0x20, 0x24), the list's walk (0x005b21e0) and membership
// (0x005b21b0, 0x005b2ed0), the escorts' release where the settler's tile
// is a city (0x0044e730), the escort's own turn (0x0044e8e0), and the
// settler's release of all of them (0x005b2bc0).
void test_escort_lists(Harness& h) {
h.load_save("saves/rome_multiplayer.SAV");
	City* port = map::city_at(civ3::game_state, 29, 55);
	h.require(port && port->name.view() == "Madrid" && is_ai(port->owner), "Madrid belongs to a saved AI");
	Unit* settler = spawn_port_unit(port, "Settler");
	h.require(static_cast<bool>(settler), "The settler starts in Madrid");
	const auto list = [&] {
		std::string ids;
		Scratch<int32_t> cursor;
		for (int32_t id = settler->escorters.next(cursor.ptr(), true); id != -1;
		     id = settler->escorters.next(cursor.ptr(), false))
			ids += (ids.empty() ? "" : ",") + std::to_string(id);
		return ids.empty() ? std::string("none") : ids;
	};
	const auto state = [&](const char* name) {
		Scratch<uint8_t> any, moving;
		settler->escorts_with_it(civ3::game_state, any.ptr(), moving.ptr());
		h.check("unit_escorters_next", "0x005b21e0", name, Record().add("escorters", list())
		        .add("any", settler->escorters.any())
		        .add("has", settler->has_escorters()).add("needed", settler->escorts_needed(civ3::game_state))
		        .add("enough", static_cast<bool>(settler->has_enough_escorts(civ3::game_state))).add("with_it", any.get()).add("moving", moving.get())
		        .add("released_in_city", settler->escort_released(civ3::game_state, settler->x, settler->y))
		        .hex("rng", h.game_rng()).hex("crt_rng", h.crt_rng()));
	};
	h.set_game_rng(seed);
	h.set_crt_rng(seed);
	state("unescorted");
	Unit* guards[4] = {nullptr, nullptr, nullptr, nullptr};
	for (int32_t i = 0; i < 4; ++i) {
		guards[i] = spawn_port_unit(port, "Rifleman");
		h.require(static_cast<bool>(guards[i]), "A rifleman starts in Madrid");
		const bool joined = guards[i]->seek_escortee(civ3::game_state, 13, 0u, 0u, 0u);
		h.check("unit_ai_seek_escortee", "0x0044ec70", "rifleman_" + std::to_string(i + 1),
		        Record().add("joined", joined).add("escortee", guards[i]->escortee).add("escorters", list())
		        .hex("rng", h.game_rng()).hex("crt_rng", h.crt_rng()));
	}
	state("escorted");
	// The escort's turn in the city where its settler stands.
	const bool escorted = guards[0]->ai_escort(civ3::game_state);
	h.check("unit_ai_escort", "0x0044e8e0", "in_city", Record().add("had_turn", escorted)
	        .add("escortee", guards[0]->escortee).add("state", guards[0]->state).add("escorters", list())
	        .hex("rng", h.game_rng()).hex("crt_rng", h.crt_rng()));
	guards[1]->set_escortee(civ3::game_state, -1);
	state("one_left");
	settler->release_escorters(civ3::game_state);
	state("released");
	h.check("unit_release_escorters", "0x005b2bc0", "guards_after_release", Record()
	        .add("escortees", std::to_string(guards[0]->escortee) + "," + std::to_string(guards[1]->escortee) + "," +
	                          std::to_string(guards[2]->escortee) + "," + std::to_string(guards[3]->escortee))
	        .add("states", std::to_string(guards[0]->state) + "," + std::to_string(guards[2]->state))
	        .hex("rng", h.game_rng()).hex("crt_rng", h.crt_rng()));
}

// The searches the AI's move functions choose targets and routes by, for
// the first units of each strategy of every AI in two real games: a city
// and a colony to go to (0x0044d610, 0x0044d980), an airbase and a radar
// tower (0x0044e0a0, 0x0044e2e0), a transport on its tile (0x0044ce50), the
// values of pillaging, bombarding, striking and dropping on the tiles
// around it (0x0044c130, 0x0044c340, 0x0044cd40, 0x0044b870), and whether
// its owner holds land near its nearest city (0x0044b570).
void test_unit_searches(Harness& h) {
for (const char* save : {"saves/doomstacked_gog.SAV", "saves/pacific_stealth_attack.SAV"}) {
		h.load_save(save);
		const std::string fixture = std::string(save).substr(6, std::string(save).size() - 10);
		Map* map = &the_map();
		IdList* units = &the_unit_list();
		uint32_t seen[Player::count] = {};
		for (int32_t id = 0; id <= units->last; ++id) {
			Unit* u = find_unit(units, id);
			if (!u || !is_ai(u->owner) || u->container != -1) continue;
			const int32_t k = first_strategy(u);
			if (seen[u->owner] & (1u << k)) continue;
			seen[u->owner] |= 1u << k;
			h.set_game_rng(seed);
			h.set_crt_rng(seed);
			Record r;
			r.add("owner", u->owner).add("type", u->type).add("strategy", k)
			 .add("city", u->ai_seek_city(civ3::game_state, 0u, 3)).add("own_city", u->ai_seek_city(civ3::game_state, 1u, 3))
			 .add("colony", u->seek_colony(civ3::game_state, 0u, 3))
			 .add("airbase", u->ai_seek_airbase(civ3::game_state, 3)).add("radar", u->ai_seek_radar_tower(civ3::game_state, 3))
			 .add("transport", u->find_transport(civ3::game_state, u->x, u->y) ? 1 : 0);
			City* nearest = map::city_at(civ3::game_state, u->x, u->y);
			if (nearest) r.add("holds_near_city", u->ai_holds_near_city(civ3::game_state, nearest));
			std::string values;
			Scratch<int32_t> dx, dy;
			for (int32_t n = 1; n < 9; ++n) {
				map::neighbor_offset(n, dx.ptr(), dy.ptr());
				const int32_t x = map->wrap_x(u->x + dx.get());
				const int32_t y = map->wrap_y(u->y + dy.get());
				if (!map->in_bounds(x, y)) continue;
				values += std::to_string(u->ai_pillage_value(civ3::game_state, x, y)) + "/" +
				          std::to_string(u->ai_bombard_value(civ3::game_state, x, y, 0u)) + "/" +
				          std::to_string(u->ai_strike_value(civ3::game_state, x, y)) + "/" +
				          std::to_string(u->ai_airdrop_value(civ3::game_state, x, y)) + ";";
			}
			h.check("unit_ai_seek_city", "0x0044d610", fixture + "_unit_" + std::to_string(id),
			        r.add("around", values).hex("rng", h.game_rng()).hex("crt_rng", h.crt_rng()));
		}
	}
}

// Whether each lasting deal between two AIs ends once its turn has
// passed (0x004398b0, which the expiry at 0x0043a790 asks of every deal
// record pair whose turn is not after the game's), and an AI's capital set
// to its largest other city (0x0055cb20), as a Palace built there sets it.
void test_deals_and_capital(Harness& h) {
for (const char* save : {"saves/benchmark_civ3complete.SAV", "saves/doomstacked_gog.SAV",
	                         "saves/xerxes_rich_rivals_war_plan.SAV", "saves/persia_cultures_industrial.SAV"}) {
		h.load_save(save);
		const std::string fixture = std::string(save).substr(6, std::string(save).size() - 10);
		h.set_game_rng(seed);
		h.set_crt_rng(seed);
		std::string ends;
		int32_t deals = 0;
		for (uint32_t id = 2; id < Player::count; ++id) {
			if (!is_ai(static_cast<int32_t>(id))) continue;
			Player* ai = player(civ3::game_state, id);
			for (uint32_t k = 2; k < Player::count; ++k) {
				if (k == id || !is_ai(static_cast<int32_t>(k))) continue;
				TripleNode* theirs = player(civ3::game_state, k)->lists[id].head, *mine = ai->lists[k].head;
				while (theirs && mine) {
					const int32_t their_count = theirs->item[1], mine_count = mine->item[1];
					if (mine->item[2] <= the_game().turn) {
						ends += std::to_string(id) + ">" + std::to_string(k) + ":" +
						        (ai->deal_ends(civ3::game_state, theirs, mine, static_cast<int32_t>(k)) ? "1" : "0") + " ";
						++deals;
					}
					for (int32_t n = 0; n <= their_count && theirs; ++n) theirs = theirs->next;
					for (int32_t n = 0; n <= mine_count && mine; ++n) mine = mine->next;
				}
			}
		}
		h.check("player_deal_ends", "0x004398b0", fixture, Record().add("deals", deals).add("ends", ends.empty() ? "none" : ends)
		        .hex("rng", h.game_rng()).hex("crt_rng", h.crt_rng()));

		for (uint32_t id = 2; id < Player::count; ++id) {
			if (!is_ai(static_cast<int32_t>(id))) continue;
			Player* ai = player(civ3::game_state, id);
			IdList* cities = &the_city_list();
			City* largest = nullptr;
			for (int32_t c = 0; c <= cities->last; ++c) {
				City* city = find_city(cities, c);
				if (!city || city->owner != static_cast<int32_t>(id) || city->id == ai->capital) continue;
				if (!largest || city->population.size > largest->population.size) largest = city;
			}
			if (!largest) continue;
			const int32_t before = ai->capital;
			h.set_game_rng(seed);
			h.set_crt_rng(seed);
			ai->set_capital(civ3::game_state, largest);
			h.check("player_set_capital", "0x0055cb20", fixture + "_" + std::to_string(id), Record()
			        .add("before", before).add("capital", ai->capital)
			        .hex("world", world_digest()).hex("rng", h.game_rng()).hex("crt_rng", h.crt_rng()));
			break;
		}
	}
}

CIV3_RULE_TEST("ai_units", "unit_ai_dispatch", "0x004611f0", test_unit_turns);
CIV3_RULE_TEST("ai_units", "player_run_unit_orders", "0x00449b20", test_player_unit_orders);
CIV3_RULE_TEST("ai_players", "perform_interturn", "0x004f5ef0", test_first_turn_capitals);
CIV3_RULE_TEST("ai_players", "city_ai_manage", "0x00433ee0", test_city_turns);
CIV3_RULE_TEST("ai_players", "player_suggest_research", "0x00449530", test_player_choices);
CIV3_RULE_TEST("ai_players", "player_update_government", "0x00444970", test_player_turn_choices);
CIV3_RULE_TEST("ai_players", "player_negotiate_all", "0x0043f370", test_ai_trades);
CIV3_RULE_TEST("ai_players", "player_ai_offer_embargo", "0x0043de10", test_offers_to_human);
CIV3_RULE_TEST("ai_players", "player_ai_propose_trade", "0x00439a10", test_human_meetings);
CIV3_RULE_TEST("ai_players", "player_ai_propose_trade", "0x00439a10", test_hotseat_proposals);
CIV3_RULE_TEST("ai_units", "unit_ai_dispatch", "0x004611f0", test_spawned_unit_turns);
CIV3_RULE_TEST("ai_units", "unit_add_escorter", "0x005b2cd0", test_escort_lists);
CIV3_RULE_TEST("ai_units", "unit_ai_seek_city", "0x0044d610", test_unit_searches);
CIV3_RULE_TEST("ai_players", "player_deal_ends", "0x004398b0", test_deals_and_capital);

} // namespace
