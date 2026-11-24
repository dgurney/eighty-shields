#include "civ3/test/rules/harness.h"

#include "civ3/game/ai.h"
#include "civ3/game/city.h"
#include "civ3/game/game.h"
#include "civ3/game/map.h"
#include "civ3/game/map_placement.h"
#include "civ3/game/map_queries.h"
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

void test_production_choice(Harness& h) {
	Context& ctx = h.ctx();
	h.load_save("saves/rome_city_wonders.SAV");
	const IdList cities = the_city_list(ctx);
	int32_t choices = 0;
	for (int32_t id = 0; id <= cities.last(); ++id) {
		const City city = find_city(cities, id);
		if (!city || city.owner() <= 1) continue;
		// Each rival uses the city's actual improvements, strategic resources,
		// and buildable types (ai_production.cpp, city_ai_choose_production).
		h.set_game_rng(seed);
		h.set_crt_rng(seed);
		ScratchView<CityOrder> order(ctx);
		direct<cities::choose_production>(ctx, city, order.ptr());
		const int32_t type = order->type();
		const int32_t choice = type == City::nothing ? -1 : order->id().get();
		h.check("rival_city_" + std::to_string(id), Record().add("owner", city.owner().get())
		        .add("type", type).add("choice", choice).hex("rng", h.game_rng()).hex("crt_rng", h.crt_rng()));

		h.set_game_rng(seed);
		const int32_t attacker = direct<cities::best_attacker>(ctx, city);
		const int32_t defender = direct<cities::best_defender>(ctx, city, 0u, 0u);
		const int32_t ship = direct<cities::best_warship>(ctx, city);
		const int32_t shortfall = direct<cities::defenders_short>(ctx, city, -1);
		h.check("city_best_defender", "0x00434d50", "rival_city_" + std::to_string(id),
		        Record().add("attacker", attacker).add("defender", defender).add("warship", ship)
		        .add("defenders_short", shortfall).hex("rng", h.game_rng()));
		++choices;
	}
	h.require(choices > 0, "Saved rival cities present");
}

void test_city_sites(Harness& h) {
	Context& ctx = h.ctx();
	h.load_save("saves/rome_borders_buildings.SAV");
	const Map map = the_map(ctx);
	const Game game = the_game(ctx);
	bool own_city = false, foreign = false, open = false;
	for (int32_t y = 0; y < map.height() && !(own_city && foreign && open); ++y) {
		for (int32_t x = y & 1; x < map.width() && !(own_city && foreign && open); x += 2) {
			const Tile tile = direct<map::tile_at>(ctx, x, y);
			if (tile.is_water(ctx)) continue;
			const int32_t owner = tile.get_territory(ctx);
			const bool has_city = direct<tile::has_city>(ctx, tile);
			const char* name;
			if (!own_city && owner == 1 && has_city) {
				name = "occupied_city";
				own_city = true;
			} else if (!foreign && owner > 1 && !has_city) {
				name = "foreign_territory";
				foreign = true;
			} else if (!open && owner == 0 && !has_city && tile.unit() == -1 &&
			           !direct<map::city_site_blocked>(ctx, map, x, y, 1, true)) {
				name = "open_land";
				open = true;
			} else {
				continue;
			}
			// The caller may ask for an ordinary value or the stricter
			// start-site value (ai_city_sites.cpp, game_city_site_value).
			h.set_game_rng(seed);
			const int32_t value = direct<ai::city_site_value>(ctx, game, x, y, 1, false, gaddr<int32_t>{});
			const int32_t fussy = direct<ai::city_site_value>(ctx, game, x, y, 1, true, gaddr<int32_t>{});
			h.check(name, Record().add("x", x).add("y", y).add("value", value)
			        .add("fussy", fussy).hex("rng", h.game_rng()));
		}
	}
	h.require(own_city && foreign && open, "Saved map has all three site types");
}

void test_leader_choices(Harness& h) {
	Context& ctx = h.ctx();
	h.load_save("saves/rome_unit_actions.SAV");
	const IdList list = the_unit_list(ctx);
	int32_t leaders = 0;
	for (int32_t id = 0; id <= list.last(); ++id) {
		const Unit unit = find_unit(list, id);
		if (!unit || unit.owner() != 1 || !direct<units::has_ability>(ctx, unit, biq::UnitType::great_leader)) continue;
		// This fixture has a leader of each original kind, in a city
		// with enough cities in its empire to support an army.
		h.set_game_rng(seed);
		const bool army = direct<units::ai_can_form_army>(ctx, unit);
		const bool science = direct<units::ai_can_start_science_age>(ctx, unit);
		h.check("leader_" + std::to_string(id), Record().add("kind", unit.leader_kind().get())
		        .add("form_army", army).add("start_science_age", science).hex("rng", h.game_rng()));
		++leaders;
	}
	h.require(leaders == 3, "Saved military, scientific, and kindless leaders present");
}

void test_government_choices(Harness& h) {
	Context& ctx = h.ctx();
	h.load_save("saves/benchmark_civ3complete.SAV");
	const Scenario scenario = the_scenario(ctx);
	const Game game = the_game(ctx);
	int32_t rivals = 0;
	for (uint32_t id = 1; id < Player::count; ++id) {
		if (!(game.player_bits() & (1u << id)) || (game.human_players() & (1u << id))) continue;
		const Player rival = player(ctx, id);
		if (rival.city_count() == 0) continue;
		// player_best_government skips anarchy and types the rival has
		// yet to research. Compare each eligible type's score as well as
		// the final choice (player_ai.cpp).
		h.set_game_rng(seed);
		const std::string name = "rival_" + std::to_string(id);
		for (int32_t i = 0; i < scenario.government_count(); ++i) {
			const biq::Government type = scenario.governments()[static_cast<uint32_t>(i)];
			if (i == scenario.transition_government() ||
			    !direct<players::has_tech>(ctx, rival, type.required_tech())) continue;
			const int32_t value = direct<players::government_value>(ctx, rival, i);
			h.check("player_ai_government_value", "0x004446c0", name + "_gov_" + std::to_string(i),
			        Record().add("value", value).hex("rng", h.game_rng()));
		}
		const int32_t selected = direct<players::best_government>(ctx, rival);
		h.check(name, Record().add("government", rival.government().get()).add("selected", selected)
		        .hex("rng", h.game_rng()));
		++rivals;
	}
	h.require(rivals > 1, "Several AI rivals have cities");
}

CIV3_RULE_TEST("ai", "player_best_government", "0x004448f0", test_government_choices);
CIV3_RULE_TEST("ai", "city_ai_choose_production", "0x0042c8a0", test_production_choice);
CIV3_RULE_TEST("ai", "game_city_site_value", "0x00442480", test_city_sites);
CIV3_RULE_TEST("ai", "unit_ai_can_form_army", "0x005bc980", test_leader_choices);
CIV3_RULE_TEST("ai", "player_ai_tech_value", "0x00448bf0", test_technology_choices);
CIV3_RULE_TEST("ai", "player_ai_tech_value_untradeable", "0x00448bf0", test_untradeable_technology);
CIV3_RULE_TEST("ai", "city_best_worker_tile", "0x004362d0", test_worker_choices);

} // namespace
