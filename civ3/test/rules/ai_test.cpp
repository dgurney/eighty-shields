#include "civ3/test/rules/harness.h"

#include "civ3/game/ai.h"
#include "civ3/game/city.h"
#include "civ3/game/game.h"
#include "civ3/game/player.h"
#include "civ3/game/scenario.h"
#include "civ3/game/unit.h"

#include <string>

namespace {

using namespace civ3;
using namespace civ3::rule_test;

constexpr uint32_t seed = 0x7fedcba9;

void test_technology_choices(Harness& h) {
	Context& ctx = h.ctx();
	h.load_save("saves/idle_workers_war_plan.SAV");
	const Game game = the_game(ctx);
	Player rival = Player::none(ctx);
	for (int32_t i = 2; i < static_cast<int32_t>(Player::count); ++i) {
		if (!(game.player_bits() & (1u << i)) || (game.human_players() & (1u << i))) continue;
		const Player p = player(ctx, i);
		if (p.city_count() > 0) {
			rival = p;
			break;
		}
	}
	h.require(static_cast<bool>(rival), "An AI rival has cities");
	const int32_t techs = the_scenario(ctx).tech_count();
	int32_t candidates = 0;
	for (int32_t tech = 0; tech < techs; ++tech) {
		if (!direct<players::can_research>(ctx, rival, tech)) continue;
		++candidates;
		// The original converts the weighted tech value at 0x00448bf0
		// (player_ai.cpp). The AI reads it with and without noise. The noisy
		// call advances the game RNG twice for a positive value.
		h.set_game_rng(seed);
		h.set_crt_rng(seed);
		const int32_t research = direct<players::tech_value>(ctx, rival, tech, true, false);
		const int32_t trade = direct<players::tech_value>(ctx, rival, tech, false, false);
		const int32_t noisy = direct<players::tech_value>(ctx, rival, tech, true, true);
		h.check("tech_" + std::to_string(tech), Record().add("research", research)
		        .add("trade", trade).add("noisy", noisy).hex("rng", h.game_rng()).hex("crt_rng", h.crt_rng()));
	}
	h.require(candidates > 0, "The AI rival can research");
}

void test_untradeable_technology(Harness& h) {
	Context& ctx = h.ctx();
	h.load_save("saves/rome_borders_buildings.SAV");
	const Scenario s = the_scenario(ctx);
	int32_t philosophy = -1;
	for (int32_t i = 0; i < s.tech_count(); ++i) {
		if (s.techs()[static_cast<uint32_t>(i)].name().get() == "Philosophy") {
			philosophy = i;
			break;
		}
	}
	h.require(philosophy >= 0, "The standard rules include Philosophy");
	const biq::Tech tech = s.techs()[static_cast<uint32_t>(philosophy)];
	// The BIQ editor can disable trading of an advance. The original
	// multiplies the final value by 1.5 and converts it for this TECH flag
	// (player_ai.cpp, player_ai_tech_value).
	tech.flags() |= 0x80000;
	const Player rival = player(ctx, 2);
	h.require(rival.city_count() > 0 && !direct<players::has_tech>(ctx, rival, philosophy),
	          "A rival with cities can still learn Philosophy");
	for (uint32_t i = 0; i < 4; ++i) {
		const int32_t prerequisite = tech.prerequisites()[i];
		if (prerequisite >= 0 && !direct<players::has_tech>(ctx, rival, prerequisite))
			direct<players::unlock_technology>(ctx, rival, prerequisite, 0u, 1u, 0u);
	}
	h.require(direct<players::can_research>(ctx, rival, philosophy), "The rival can research Philosophy");
	h.set_game_rng(seed);
	h.set_crt_rng(seed);
	const int32_t value = direct<players::tech_value>(ctx, rival, philosophy, true, true);
	h.check("untradeable_philosophy", Record().add("value", value).hex("rng", h.game_rng()).hex("crt_rng", h.crt_rng()));
}

void test_worker_choices(Harness& h) {
	Context& ctx = h.ctx();
	h.load_save("saves/rome_worker_jobs.SAV");
	const IdList units = the_unit_list(ctx);
	Unit worker = Unit::none(ctx);
	for (int32_t id = 0; id <= units.last(); ++id) {
		const Unit unit = find_unit(units, id);
		if (unit && unit.owner() == 1 &&
		    the_scenario(ctx).unit_types()[static_cast<uint32_t>(unit.type().get())].name().get() == "Worker") {
			worker = unit;
			break;
		}
	}
	h.require(static_cast<bool>(worker), "Roman worker in the worker jobs save");
	const IdList cities = the_city_list(ctx);
	int32_t choices = 0;
	for (int32_t id = 0; id <= cities.last(); ++id) {
		const City city = find_city(cities, id);
		if (!city || city.owner() != worker.owner()) continue;
		for (const uint32_t exact : {0u, 1u}) {
			// Both passes compare weighted food, shields, and commerce via
			// ftol at city_best_worker_tile (0x004362d0, ai_workers.cpp).
			h.set_game_rng(seed);
			h.set_crt_rng(seed);
			const int32_t slot = direct<cities::best_worker_tile>(ctx, city, worker, exact);
			if (slot > 0) ++choices;
			h.check("city_" + std::to_string(id) + "_exact_" + std::to_string(exact),
			        Record().add("slot", slot).hex("rng", h.game_rng()).hex("crt_rng", h.crt_rng()));
		}
	}
	h.require(choices > 0, "Worker can improve at least one city tile");
}

CIV3_RULE_TEST("ai", "player_ai_tech_value", "0x00448bf0", test_technology_choices);
CIV3_RULE_TEST("ai", "player_ai_tech_value_untradeable", "0x00448bf0", test_untradeable_technology);
CIV3_RULE_TEST("ai", "city_best_worker_tile", "0x004362d0", test_worker_choices);

} // namespace
