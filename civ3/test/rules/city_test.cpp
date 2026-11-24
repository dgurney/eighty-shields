#include "civ3/test/rules/harness.h"

#include "civ3/game/city.h"
#include "civ3/game/game.h"
#include "civ3/game/player.h"

#include <string>

namespace {

using namespace civ3;
using namespace civ3::rule_test;

constexpr uint32_t seed = 0x13579bdf;

void test_culture_opinion(Harness& h) {
	Context& ctx = h.ctx();
	h.load_save("saves/rome_city_wonders.SAV");
	// City's citizens compare their owner's and their original nation's
	// culture (citizens.cpp, citizen_update_resistance). Both can be zero
	// before generating culture. In particular the 100:0 case reaches the
	// original conversion of infinity at 0x004f8c50.
	struct Case {
		const char* name;
		int32_t mine, theirs;
	};
	for (const Case& c : {Case{"both_zero", 0, 0}, Case{"no_rival_culture", 100, 0},
	                     Case{"no_own_culture", 0, 100}, Case{"equal", 100, 100},
	                     Case{"less", 20, 100}, Case{"more", 200, 100},
	                     Case{"fraction", 199, 200}}) {
		h.set_game_rng(seed);
		const int32_t result = direct<culture::opinion>(ctx, gaddr<void>(culture::opinion_receiver(ctx).addr),
		                                                c.mine, c.theirs);
		h.check(c.name, Record().add("opinion", result).hex("rng", h.game_rng()));
	}
}

void test_growth_limit(Harness& h) {
	Context& ctx = h.ctx();
	h.load_save("saves/iroquois_growth_limit.SAV");
	const IdList list = the_city_list(ctx);
	City city = City::none(ctx);
	for (int32_t i = 0; i <= list.last(); ++i) {
		const City c = find_city(list, i);
		if (c && c.name().get() == "Pamplona") {
			city = c;
			break;
		}
	}
	h.require(static_cast<bool>(city), "Saved Pamplona exists");
	const int32_t required = direct<cities::requires_improvement_to_grow>(ctx, city);
	h.require(required >= 0, "Pamplona has reached its Aqueduct limit");
	// City growth checks the report preference before showing the dialog
	// (city_growth.cpp, city_grow). This is the same setting its dialog offers.
	the_game(ctx).preferences() |= 0x400000;
	h.set_game_rng(seed);
	const int32_t initial_size = city.population().size();
	const int32_t initial_food = city.food();
	direct<cities::grow>(ctx, city);
	h.check("aqueduct_required", Record().add("initial_size", initial_size)
	        .add("initial_food", initial_food).add("needed", required)
	        .add("size", city.population().size().get()).add("food", city.food().get())
	        .hex("rng", h.game_rng()));

	direct<cities::add_or_remove_improvement>(ctx, city, required, 1u, 1u);
	h.require(direct<cities::requires_improvement_to_grow>(ctx, city) == -1, "Aqueduct lifts the growth limit");
	h.set_game_rng(seed);
	direct<cities::grow>(ctx, city);
	h.check("aqueduct_built", Record().add("size", city.population().size().get())
	        .add("food", city.food().get()).hex("rng", h.game_rng()));
}

void test_city_costs(Harness& h) {
	Context& ctx = h.ctx();
	h.load_save("saves/rome_city_wonders.SAV");
	const IdList list = the_city_list(ctx);
	int32_t count = 0;
	for (int32_t i = 0; i <= list.last(); ++i) {
		const City city = find_city(list, i);
		if (!city) continue;
		const std::string name = "city_" + std::to_string(i);
		h.set_game_rng(seed);
		const int32_t population = direct<cities::pollution_from_population>(ctx, city);
		const int32_t buildings = direct<cities::pollution_from_buildings>(ctx, city);
		h.check("city_pollution_from_population", "0x004b1a50", name,
		        Record().add("size", city.population().size().get()).add("population_pollution", population)
		        .add("building_pollution", buildings).hex("rng", h.game_rng()));
		// This is the AI city-turn caller's reason (ai_city_slots.cpp).
		h.set_game_rng(seed);
		const int32_t citizens = direct<cities::hurry_citizens>(ctx, city, 0);
		h.check("city_hurry_citizens", "0x004b5190", name,
		        Record().add("owner", city.owner().get()).add("order_type", city.order().type().get())
		        .add("order_id", city.order().id().get()).add("citizens", citizens).hex("rng", h.game_rng()));
		// The result for other cities is decided without a confirmation
		// dialog (city_hurry.cpp, city_can_hurry).
		if (city.owner() != 1) {
			h.set_game_rng(seed);
			const bool can_hurry = direct<cities::can_hurry>(ctx, city, 0);
			h.check("city_can_hurry", "0x004b5290", name,
			        Record().add("can_hurry", can_hurry).hex("rng", h.game_rng()));
		}
		// This recalculates the per-turn contribution of the saved
		// city's wonders and other buildings (city_culture.cpp).
		h.set_game_rng(seed);
		direct<cities::recompute_culture_income>(ctx, city);
		h.check("city_recompute_culture_income", "0x004b0b70", name,
		        Record().add("culture_income", city.culture_income().get()).hex("rng", h.game_rng()));
		++count;
	}
	h.require(count > 0, "Saved cities present");
}

void test_yields_and_moods(Harness& h) {
	Context& ctx = h.ctx();
	h.load_save("saves/iroquois_growth_limit.SAV");
	const IdList cities = the_city_list(ctx);
	int32_t checked = 0;
	for (int32_t id = 0; id <= cities.last(); ++id) {
		const City city = find_city(cities, id);
		if (!city || city.owner() != 1) continue;
		h.set_game_rng(seed);
		direct<cities::recompute_yields_and_happiness>(ctx, city);
		// Both yields and citizen moods decide the city's next turn
		// (city_yields.cpp, city_recompute_yields_and_happiness).
		const int32_t happy = direct<cities::citizens_in_mood>(ctx, city, int32_t{Citizen::happy});
		const int32_t content = direct<cities::citizens_in_mood>(ctx, city, int32_t{Citizen::content});
		const int32_t unhappy = direct<cities::citizens_in_mood>(ctx, city, int32_t{Citizen::unhappy});
		const std::string name = "city_" + std::to_string(id);
		h.check(name, Record().add("food", city.yields()[City::food_surplus].get())
		        .add("shields", city.yields()[City::shields_net].get())
		        .add("tax", city.yields()[City::tax].get()).add("science", city.yields()[City::science].get())
		        .add("luxury", city.yields()[City::luxury].get())
		        .add("happy", happy).add("content", content).add("unhappy", unhappy).hex("rng", h.game_rng()));
		// The shield and commerce routines hand the gross tile yield
		// to city_compute_corrupted_yield with their own reduction flags.
		h.set_game_rng(seed);
		const int32_t commerce = city.tile_yields()[2];
		const int32_t normal = direct<cities::corrupted_yield>(ctx, city, commerce, false);
		const int32_t reduced = direct<cities::corrupted_yield>(ctx, city, commerce, true);
		h.check("city_compute_corrupted_yield", "0x004b1190", name, Record()
		        .add("gross", commerce).add("normal", normal).add("reduced", reduced).hex("rng", h.game_rng()));
		++checked;
	}
	h.require(checked > 1, "The fixture contains several Iroquois cities");
}

CIV3_RULE_TEST("city", "city_recompute_yields_and_happiness", "0x004b0e80", test_yields_and_moods);
CIV3_RULE_TEST("city", "culture_opinion", "0x004f8c50", test_culture_opinion);
CIV3_RULE_TEST("city", "city_grow", "0x004b2030", test_growth_limit);
CIV3_RULE_TEST("city", "city_pollution_from_population", "0x004b1a50", test_city_costs);

} // namespace
