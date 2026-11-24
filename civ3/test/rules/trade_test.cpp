#include "civ3/test/rules/harness.h"

#include "civ3/game/attitude.h"
#include "civ3/game/game.h"
#include "civ3/game/player.h"
#include "civ3/game/scenario.h"

#include <string>

namespace {

using namespace civ3;
using namespace civ3::rule_test;

constexpr uint32_t seed = 0x2468ace1;

void test_trade_routes(Harness& h) {
	Context& ctx = h.ctx();
	h.load_save("saves/iroquois_growth_limit.SAV");
	const Player p = player(ctx, 1);
	const Scenario s = the_scenario(ctx);
	// The scenario has live connections and a recently agreed Dyes deal.
	// Query the saved capital network with the two wartime rules in
	// player_trade_route_to. Compare offered resources with and without the
	// spare-only constraint in player_can_import_from.
	for (int32_t other = 2; other < static_cast<int32_t>(Player::count); ++other) {
		if (!(the_game(ctx).player_bits() & (1u << other))) continue;
		const std::string name = "player_" + std::to_string(other);
		h.set_game_rng(seed);
		const bool peace_route = direct<players::trade_route_to>(ctx, p, other, true);
		const bool route = direct<players::trade_route_to>(ctx, p, other, false);
		h.check(name, Record().add("peace_route", peace_route).add("route", route).hex("rng", h.game_rng()));
		if (!peace_route) continue;
		for (int32_t good = 0; good < s.resource_count(); ++good) {
			const biq::Resource resource = s.resources()[static_cast<uint32_t>(good)];
			if (!direct<biq::resource::is_strategic>(ctx, resource) &&
			    !direct<biq::resource::is_luxury>(ctx, resource)) continue;
			const bool available = direct<players::can_import_from>(ctx, p, other, good, false, 1, true);
			const bool spare = direct<players::can_import_from>(ctx, p, other, good, true, 1, true);
			h.check("player_can_import_from", "0x0055ec40", name + "_resource_" + std::to_string(good),
			        Record().add("available", available).add("spare", spare).hex("rng", h.game_rng()));
		}
	}
}

void test_diplomatic_attitude(Harness& h) {
	Context& ctx = h.ctx();
	h.load_save("saves/iroquois_democracy_war_weary.SAV");
	const Player p = player(ctx, 1);
	h.set_game_rng(seed);
	h.check("player_war_weariness", "0x005007b0", "democracy_at_war",
	        Record().add("weariness", direct<players::war_weariness>(ctx, p)).hex("rng", h.game_rng()));
	for (int32_t other = 2; other < static_cast<int32_t>(Player::count); ++other) {
		if (!(the_game(ctx).player_bits() & (1u << other)) ||
		    !(p.contact()[static_cast<uint32_t>(other)] & Player::has_contact)) continue;
		h.set_game_rng(seed);
		const int32_t attitude = direct<players::attitude_toward>(ctx, p, other, false);
		const int32_t alone = direct<players::attitude_toward>(ctx, p, other, true);
		h.check("player_" + std::to_string(other), Record().add("attitude", attitude)
		        .add("relative_attitude", alone).hex("rng", h.game_rng()));
	}
}

void test_research_costs(Harness& h) {
	Context& ctx = h.ctx();
	h.load_save("saves/iroquois_democracy_research.SAV");
	const Player p = player(ctx, 1);
	const int32_t research = p.research();
	h.require(research >= 0, "Saved player is researching Democracy");
	// The active technology distinguishes remaining bulbs from full cost.
	// The tech tree supplies real prerequisites and eras for can_research.
	for (int32_t tech = 0; tech < the_scenario(ctx).tech_count(); ++tech) {
		h.set_game_rng(seed);
		const bool allowed = direct<players::can_research>(ctx, p, tech);
		const int32_t cost = direct<players::tech_cost>(ctx, p, tech, false);
		const int32_t full = direct<players::tech_cost>(ctx, p, tech, true);
		h.check("tech_" + std::to_string(tech), Record().add("allowed", allowed)
		        .add("cost", cost).add("full_cost", full).hex("rng", h.game_rng()));
	}
	const int32_t remaining = direct<players::research_turns>(ctx, p, research, true);
	const int32_t total = direct<players::research_turns>(ctx, p, research, false);
	h.check("player_research_turns", "0x00566140", "current_technology",
	        Record().add("remaining", remaining).add("total", total).hex("rng", h.game_rng()));
}

CIV3_RULE_TEST("trade", "player_trade_route_to", "0x0055e9b0", test_trade_routes);
CIV3_RULE_TEST("trade", "player_attitude_toward", "0x00440100", test_diplomatic_attitude);
CIV3_RULE_TEST("trade", "player_tech_cost", "0x00569c10", test_research_costs);

} // namespace
