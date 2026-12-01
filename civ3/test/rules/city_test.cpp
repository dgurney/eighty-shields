#include "civ3/test/rules/harness.h"

#include "civ3/game/biq/building.h"
#include "civ3/game/biq/government.h"
#include "civ3/game/biq/terrain.h"
#include "civ3/game/city.h"
#include "civ3/game/game.h"
#include "civ3/game/map.h"
#include "civ3/game/map_queries.h"
#include "civ3/game/player.h"
#include "civ3/game/replay.h"
#include "civ3/game/scenario.h"
#include "civ3/game/territory.h"
#include "civ3/game/tile.h"
#include "civ3/game/unit.h"
#include "civ3/ui/city_citizens.h"
#include "civ3/ui/main_screen.h"
#include "civ3/game/state.h"
#include "civ3/ui/state.h"

#include <bit>
#include <string>
#include <string_view>
#include <vector>

namespace {

using namespace civ3;
using namespace civ3::rule_test;

constexpr uint32_t seed = 0x13579bdf;

void test_celebration(Harness& h) {
h.load_save("saves/benchmark_civ3complete.SAV");
	IdList* cities = &the_city_list();
	City* niagara = find_city(cities, 9), *chondote = find_city(cities, 171);
	h.require(niagara && niagara->name.view() == "Niagara Falls" && chondote && chondote->name.view() == "New Chondote",
	          "Both saved Iroquois cities exist");
	const auto celebrate = [&](const char* name, City* city) {
		const bool before = city->status & City::celebrating;
		const int32_t unhappy = city->citizens_in_mood(int32_t{Citizen::unhappy});
		h.set_game_rng(seed);
		h.set_crt_rng(seed);
		city->celebration(civ3::game_state);
		h.check(name, Record().add("population", city->population.size).add("unhappy", unhappy)
		        .add("before", before).add("after", (city->status & City::celebrating) != 0)
		        .hex("rng", h.game_rng()).hex("crt_rng", h.crt_rng()));
	};
	celebrate("starts", chondote);
	celebrate("continues", niagara);
	// Negative happiness can turn a content citizen unhappy before the
	// celebration check (city_yields.cpp, recompute_happiness, spread).
	h.require(niagara->change_moods(civ3::game_state, 1, int32_t{Citizen::content}, int32_t{Citizen::unhappy}) == 1,
	          "One content citizen becomes unhappy");
	celebrate("ends_with_an_unhappy_citizen", niagara);
}

void test_civil_disorder(Harness& h) {
h.load_save("saves/iroquois_democracy_war_weary.SAV");
	City* city = find_city(&the_city_list(), 3);
	h.require(city && city->name.view() == "Tenochtitlan", "The unrest fixture has Tenochtitlan");
	const int32_t unhappy = city->citizens_in_mood(int32_t{Citizen::unhappy});
	const auto disorder = [&](const char* name, uint32_t draw_seed) {
		const bool before = city->status & City::civil_disorder;
		h.set_game_rng(draw_seed);
		h.set_crt_rng(seed);
		city->disorder(civ3::game_state);
		h.check(name, Record().add("before", before).add("after", (city->status & City::civil_disorder) != 0)
		        .hex("rng", h.game_rng()).hex("crt_rng", h.crt_rng()));
	};
	disorder("unhappy_outnumber_happy", seed);
	// 0x004bdff0 draws for damage only in ongoing disorder. This seed's
	// first draw in 100 is 61 (random_int), above this scenario's chance.
	h.require(the_scenario().rules.riot_chance <= 61, "The ongoing disorder roll spares buildings");
	disorder("ongoing_disorder", 0x10000);
	// Positive content faces move unhappy citizens to content before the
	// upkeep checks disorder again (city_yields.cpp, recompute_happiness).
	h.require(city->change_moods(civ3::game_state, unhappy, int32_t{Citizen::unhappy}, int32_t{Citizen::content}) == unhappy,
	          "The unhappy citizens become content");
	disorder("moods_recover", seed);
}

void test_disorder_damage(Harness& h) {
h.load_save("saves/benchmark_civ3complete.SAV");
	IdList* cities = &the_city_list();
	City* niagara = find_city(cities, 9);
	h.require(niagara && niagara->name.view() == "Niagara Falls", "The rival's Niagara Falls exists");
	City* capital = find_city(cities, player(civ3::game_state, niagara->owner)->capital);
	h.require(capital && capital->id != niagara->id, "The rival has a separate capital");
	Scenario* scenario = &the_scenario();
	// A custom RULE record can set a 100 percent riot chance, the upper
	// bound set by biq::Rules::reset (0x005e7020).
	RuleEdits<int32_t> rules;
	rules.set(scenario->rules.riot_chance, 100);
	for (City* city : {niagara, capital}) {
		// Unhappiness can move happy citizens straight to unhappy
		// (city_yields.cpp, recompute_happiness, spread).
		const int32_t changed = city->change_moods(civ3::game_state, city->population.size, int32_t{Citizen::happy}, int32_t{Citizen::unhappy});
		h.require(changed > 0, "The riot fixture's residents become unhappy");
		h.set_game_rng(seed);
		city->disorder(civ3::game_state);
		city->celebration(civ3::game_state);
		h.require(city->status & City::civil_disorder, "The city is in ongoing disorder");
		std::vector<int32_t> before;
		for (int32_t id = 0; id < scenario->building_count; ++id) {
			if (city->has_improvement(civ3::game_state, id, false)) before.push_back(id);
		}
		// 0x004bdff0 rolls for damage before excluding the capital. Only
		// non-capitals then draw building IDs and can lose an improvement.
		h.set_game_rng(0);
		h.set_crt_rng(seed);
		city->disorder(civ3::game_state);
		std::string lost;
		for (const int32_t id : before) {
			if (city->has_improvement(civ3::game_state, id, false)) continue;
			if (!lost.empty()) lost += ',';
			lost += std::to_string(id);
		}
		h.check(city->id == capital->id ? "capital_spared" : "ordinary_city_damage",
		        Record().add("city", city->name.view()).add("improvements_before", static_cast<uint64_t>(before.size()))
		        .add("lost", lost.empty() ? "none" : lost).hex("rng", h.game_rng()).hex("crt_rng", h.crt_rng()));
	}
}

void test_city_disease(Harness& h) {
h.load_save("saves/benchmark_civ3complete.SAV");
	City* city = find_city(&the_city_list(), 9);
	h.require(city && city->name.view() == "Niagara Falls" && city->owner != 1 &&
	          city->population.size >= 4 && !city->diseased, "The saved rival city can lose three citizens");
	city->assign_citizens(civ3::game_state, 0);
	Map* map = &the_map();
	Scenario* scenario = &the_scenario();
	Scratch<int32_t> dx, dy;
	int32_t exposed = -1;
	for (int32_t index = 0; index <= 20 && exposed == -1; ++index) {
		map::neighbor_offset(index, dx.ptr(), dy.ptr());
		const int32_t x = map->wrap_x(city->x + dx.get());
		const int32_t y = map->wrap_y(city->y + dy.get());
		if (!map->in_bounds(x, y)) continue;
		Tile* tile = map::tile_at(civ3::game_state, x, y);
		if (!tile->is_water() && tile->city_area == city->id) exposed = tile->terrain_type();
	}
	h.require(exposed >= 0 && exposed < scenario->terrain_count, "The city is working a land tile with a terrain record");
	// A scenario's TERR record supplies the flag and strength
	// (0x005e9300). Start with disease disabled on the whole map.
	RuleEdits<uint32_t> flags;
	for (int32_t id = 0; id < scenario->terrain_count; ++id) {
		biq::Terrain* terrain = &scenario->terrains[id];
		flags.set(terrain->flags, terrain->flags & ~(biq::Terrain::causes_disease | biq::Terrain::disease_cured));
	}
	biq::Terrain* terrain = &scenario->terrains[exposed];
	const auto turn = [&](const char* name, uint32_t rng) {
		const int32_t before = city->population.size;
		h.set_game_rng(rng);
		h.set_crt_rng(seed);
		city->disease(civ3::game_state);
		h.check(name, Record().add("population_lost", before - city->population.size)
		        .add("diseased", city->diseased).add("kind", city->disease_kind)
		        .hex("rng", h.game_rng()).hex("crt_rng", h.crt_rng()));
	};
	turn("no_disease_terrain", 0);
	terrain->flags |= biq::Terrain::causes_disease | biq::Terrain::disease_cured;
	RuleEdits<int32_t> strengths;
	strengths.set(terrain->disease_strength, biq::Terrain::default_disease_strength);
	h.require(player(civ3::game_state, city->owner)->has_tech(civ3::game_state, 8), "The city has the cure read by 0x004b45a0");
	turn("technology_cures_terrain", 0);
	terrain->flags &= ~biq::Terrain::disease_cured;
	terrain->disease_strength = 0;
	turn("zero_strength", 0);
	terrain->disease_strength = biq::Terrain::default_disease_strength;
	turn("exposed_roll_misses", 0x10000);
	// Zero hits the first exposure. On later turns population removal
	// takes the first draw (0x004ba230). The next draw in 128 is 1
	// from seed 66 and 83 from zero (0x0060bab0).
	turn("onset_loses_citizen", 0);
	turn("outbreak_persists", 66);
	turn("outbreak_clears", 0);
}

void test_city_meltdown(Harness& h) {
const auto attempt = [&](const char* name, bool disorder, bool has_plant, uint32_t rng) {
		h.load_save("saves/benchmark_civ3complete.SAV");
		City* city = find_city(&the_city_list(), 9);
		h.require(city && city->name.view() == "Niagara Falls" && city->owner != 1 &&
		          city->population.size > 3 && !(city->status & City::civil_disorder),
		          "The rival city starts out of disorder");
		Game* game = &the_game();
		Scenario* scenario = &the_scenario();
		Map* map = &the_map();
		int32_t plant = -1;
		for (int32_t index = 0; index < scenario->building_count; ++index) {
			biq::Building* building = &scenario->buildings[index];
			if (building->name.view() == "Nuclear Plant") plant = index;
		}
		h.require(plant >= 0, "The stock nuclear plant is available");
		// The City Form's debug B command adds improvements via
		// 0x0041f6d0. A negative happiness effect can change happy
		// citizens to unhappy before the civil disorder check.
		if (has_plant) city->add_or_remove_improvement(civ3::game_state, plant, 1u, 1u);
		if (disorder) {
			city->change_moods(civ3::game_state, city->population.size, int32_t{Citizen::happy}, int32_t{Citizen::unhappy});
			city->disorder(civ3::game_state);
			h.require((city->status & City::civil_disorder) != 0, "The rival city enters civil disorder");
		}
		const auto pollution = [&] {
			uint32_t mask = 0;
			Scratch<int32_t> dx, dy;
			for (int32_t index = 1; index <= 8; ++index) {
				map::neighbor_offset(index, dx.ptr(), dy.ptr());
				const int32_t x = map->wrap_x(city->x + dx.get());
				const int32_t y = map->wrap_y(city->y + dy.get());
				if (!map->in_bounds(x, y)) continue;
				Tile* tile = map::tile_at(civ3::game_state, x, y);
				if (tile->has_pollution(0u)) mask |= 1u << index;
			}
			return mask;
		};
		const int32_t population = city->population.size, events = game->nuclear_events;
		const uint32_t polluted = pollution();
		h.set_game_rng(rng);
		h.set_crt_rng(seed);
		// The city upkeep routine reaches 0x004b4970 after considering
		// civil disorder. Its roll of 0 melts a plant and 61 spares it.
		city->meltdown(civ3::game_state);
		h.check(name, Record().add("population_lost", population - city->population.size)
		        .add("events", game->nuclear_events - events).hex("new_pollution", pollution() & ~polluted)
		        .hex("rng", h.game_rng()).hex("crt_rng", h.crt_rng()));
	};
	attempt("in_order", false, true, 0);
	attempt("no_plant", true, false, 0);
	attempt("roll_misses", true, true, 0x10000);
	attempt("meltdown", true, true, 0);
}

void test_unit_buildings(Harness& h) {
struct Case {
		const char* name;
		bool blocked;
		bool veteran;
		bool obsolete;
	};
	constexpr Case cases[] = {
		{"waiting_then_regular", false, false, false},
		{"waiting_then_veteran", false, true, false},
		{"ready_without_resource", true, true, false},
		{"obsolete_manufacturer", false, true, true},
	};
	for (const Case& sample : cases) {
		h.load_save("saves/rome_multiplayer.SAV");
		City* city = map::city_at(civ3::game_state, 29, 55);
		h.require(city && city->name.view() == "Madrid" && city->owner != 1, "Madrid is controlled by a rival");
		Player* owner = player(civ3::game_state, city->owner);
		Scenario* scenario = &the_scenario();
		int32_t factory = -1, barracks = -1, rifle = -1;
		for (int32_t id = 0; id < scenario->building_count; ++id) {
			biq::Building* building = &scenario->buildings[id];
			if (building->name.view() == "Factory") factory = id;
			if (building->name.view() == "Barracks") barracks = id;
		}
		for (int32_t id = 0; id < scenario->unit_type_count; ++id) {
			if (scenario->unit_types[id].name.view() == "Rifleman") rifle = id;
		}
		h.require(factory >= 0 && barracks >= 0 && rifle >= 0, "The stock buildings and unit exist");
		// The BIQ's BLDG record (0x005dff40) accepts a unit type,
		// production frequency, required resources, and obsolete advance.
		biq::Building* maker = &scenario->buildings[factory];
		int32_t needed_resource = -1;
		if (sample.blocked) {
			for (int32_t id = 0; id < scenario->resource_count; ++id) {
				if (city->has_resource(civ3::game_state, id)) continue;
				needed_resource = id;
				break;
			}
			h.require(needed_resource >= 0, "Madrid lacks one of the scenario's resources");
		}
		int32_t obsolete_by = -1;
		if (sample.obsolete) {
			for (int32_t id = 0; id < scenario->tech_count; ++id) {
				if (!owner->has_tech(civ3::game_state, id)) continue;
				obsolete_by = id;
				break;
			}
			h.require(obsolete_by >= 0, "Madrid's owner has the obsoleting advance");
		}
		RuleEdits<uint32_t> flags;
		flags.set(maker->flags, maker->flags | biq::Building::produces_unit);
		RuleEdits<int32_t> rules;
		rules.set(maker->unit_produced, rifle);
		rules.set(maker->unit_frequency, 2);
		rules.set(maker->required_resources[0], needed_resource);
		rules.set(maker->required_resources[1], -1);
		rules.set(maker->obsolete_by, obsolete_by);
		// The City Form's original B command calls 0x0041f6d0 so a
		// scenario can start with these improvements already present.
		city->add_or_remove_improvement(civ3::game_state, factory, 1u, 1u);
		city->add_or_remove_improvement(civ3::game_state, barracks, uint32_t{sample.veteran}, 1u);
		h.require(city->timers()[factory] == 0, "The new improving building's timer is zero");
		biq::UnitType* type = &scenario->unit_types[rifle];
		const int32_t training = city->unit_experience(civ3::game_state, type);
		IdList* units = &the_unit_list();
		std::vector<bool> existing(static_cast<size_t>(units->last + 1));
		for (int32_t id = 0; id <= units->last; ++id) existing[id] = units->object(id) != 0;
		h.set_game_rng(seed);
		h.set_crt_rng(seed);
		// Upkeep produces a unit on the second call only when the
		// building is current and Madrid has any needed resources.
		city->produce_units(civ3::game_state);
		const int32_t first_timer = city->timers()[factory];
		const uint32_t first_rng = h.game_rng();
		city->produce_units(civ3::game_state);
		int32_t produced = 0, experience = -1;
		for (int32_t id = 0; id <= units->last; ++id) {
			if (static_cast<size_t>(id) < existing.size() && existing[id]) continue;
			Unit* unit = find_unit(units, id);
			if (!unit || unit->owner != owner->id || unit->type != rifle ||
			    unit->x != city->x || unit->y != city->y) continue;
			++produced;
			experience = unit->experience;
		}
		h.check(sample.name, Record().add("training", training).add("first_timer", first_timer)
		        .add("last_timer", city->timers()[factory]).add("produced", produced)
		        .add("experience", experience).hex("first_rng", first_rng)
		        .hex("rng", h.game_rng()).hex("crt_rng", h.crt_rng()));
	}
}

void test_border_claims(Harness& h) {
h.load_save("saves/rome_borders_buildings.SAV");
	Map* map = &the_map();
	City* veii = map::city_at(civ3::game_state, 50, 58);
	City* washington = map::city_at(civ3::game_state, 48, 56);
	h.require(veii && washington && veii->name.view() == "Veii" && washington->name.view() == "Washington",
	          "The saved Veii and Washington occupy their original tiles");

	// territory_stronger_claim compares the cities' own culture before
	// consulting their founding dates and their owners' total culture.
	h.set_game_rng(seed);
	City* first = map->stronger_claim(civ3::game_state, veii, washington);
	City* reversed = map->stronger_claim(civ3::game_state, washington, veii);
	h.check("rival_cities", Record().add("veii_culture", veii->culture[veii->owner])
	        .add("washington_culture", washington->culture[washington->owner])
	        .add("winner", first->name.view()).add("reversed", reversed->name.view()).hex("rng", h.game_rng()));

	const auto claimant = [&](const char* name, int32_t x, int32_t y) {
		h.set_game_rng(seed);
		h.check("territory_claimant_at", "0x005d4290", name, Record().add("x", x).add("y", y)
		        .add("owner", map->claimant_at(civ3::game_state, x, y)).hex("rng", h.game_rng()));
	};
	claimant("veii_center", veii->x, veii->y);
	claimant("washington_center", washington->x, washington->y);

	// The fallback at 0x005d4290 scans the first nine offsets around
	// the queried tile. (48,58) borders both cities and holds neither.
	h.require(!map::city_at(civ3::game_state, 48, 58), "The shared neighbor has no city");
	claimant("shared_neighbor", 48, 58);
	claimant("no_nearby_city", 0, 0);
}

void test_culture_opinion(Harness& h) {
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
		const int32_t result = culture::opinion(civ3::game_state, &civ3::culture::opinion_receiver(), c.mine, c.theirs);
		h.check(c.name, Record().add("opinion", result).hex("rng", h.game_rng()));
	}
}

void test_growth_limit(Harness& h) {
h.load_save("saves/iroquois_growth_limit.SAV");
	IdList* list = &the_city_list();
	City* city = nullptr;
	for (int32_t i = 0; i <= list->last; ++i) {
		City* c = find_city(list, i);
		if (c && c->name.view() == "Pamplona") {
			city = c;
			break;
		}
	}
	h.require(static_cast<bool>(city), "Saved Pamplona exists");
	const int32_t required = city->requires_improvement_to_grow(civ3::game_state);
	h.require(required >= 0, "Pamplona has reached its Aqueduct limit");
	// City growth checks the report preference before showing the dialog
	// (city_growth.cpp, city_grow). This is the same setting its dialog offers.
	the_game().preferences |= 0x400000;
	h.set_game_rng(seed);
	const int32_t initial_size = city->population.size;
	const int32_t initial_food = city->food;
	city->grow(civ3::game_state);
	h.check("aqueduct_required", Record().add("initial_size", initial_size)
	        .add("initial_food", initial_food).add("needed", required)
	        .add("size", city->population.size).add("food", city->food)
	        .hex("rng", h.game_rng()));

	city->add_or_remove_improvement(civ3::game_state, required, 1u, 1u);
	h.require(city->requires_improvement_to_grow(civ3::game_state) == -1, "Aqueduct lifts the growth limit");
	h.set_game_rng(seed);
	city->grow(civ3::game_state);
	h.check("aqueduct_built", Record().add("size", city->population.size)
	        .add("food", city->food).hex("rng", h.game_rng()));
}

void test_starvation(Harness& h) {
h.load_save("saves/iroquois_growth_limit.SAV");
	IdList* cities = &the_city_list();
	for (const char* name : {"Carthage", "Oea"}) {
		City* city = nullptr;
		for (int32_t id = 0; id <= cities->last; ++id) {
			City* candidate = find_city(cities, id);
			if (candidate && candidate->name.view() == name) {
				city = candidate;
				break;
			}
		}
		h.require(city && city->owner == 1 && city->population.size > 1, "The saved Iroquois city can lose a citizen");
		IdList* citizens = &city->citizens;
		// Clicking a worked tile while the governor is disabled creates a
		// specialist and recomputes food (city_toggle_tile, 0x004bb950).
		city->set_governor(city->governor & ~1u);
		const int32_t stored = city->food;
		for (int32_t index = 0; index <= citizens->last; ++index) {
			Citizen* citizen = find_citizen(citizens, index);
			if (!citizen || citizen->tile <= 0) continue;
			ui::city_toggle_tile(city, citizen->tile);
			const int32_t surplus = city->yields[City::food_surplus];
			if (surplus < 0 && stored + surplus <= 0) break;
		}
		const int32_t surplus = city->yields[City::food_surplus];
		const bool loses_citizen = stored + surplus < 0;
		h.require(surplus < 0 && stored + surplus <= 0, "Working fewer tiles depletes the stored food");
		const int32_t size = city->population.size;
		h.set_game_rng(seed);
		h.set_crt_rng(seed);
		// Growth adds this turn's surplus before testing for starvation
		// (city_grow, 0x004b2030).
		city->grow(civ3::game_state);
		h.check(loses_citizen ? "loses_citizen" : "uses_last_stored_food",
		        Record().add("city", city->name.view()).add("before", size).add("stored", stored)
		        .add("surplus", surplus).add("after", city->population.size).add("food", city->food)
		        .hex("rng", h.game_rng()).hex("crt_rng", h.crt_rng()));
	}
}

void test_city_costs(Harness& h) {
h.load_save("saves/rome_city_wonders.SAV");
	IdList* list = &the_city_list();
	int32_t count = 0;
	for (int32_t i = 0; i <= list->last; ++i) {
		City* city = find_city(list, i);
		if (!city) continue;
		const std::string name = "city_" + std::to_string(i);
		h.set_game_rng(seed);
		const int32_t population = city->pollution_from_population(civ3::game_state);
		const int32_t buildings = city->pollution_from_buildings(civ3::game_state);
		h.check("city_pollution_from_population", "0x004b1a50", name,
		        Record().add("size", city->population.size).add("population_pollution", population)
		        .add("building_pollution", buildings).hex("rng", h.game_rng()));
		// This is the AI city-turn caller's reason (ai_city_slots.cpp).
		h.set_game_rng(seed);
		const int32_t citizens = city->hurry_citizens(civ3::game_state, 0);
		h.check("city_hurry_citizens", "0x004b5190", name,
		        Record().add("owner", city->owner).add("order_type", city->order.type)
		        .add("order_id", city->order.id).add("citizens", citizens).hex("rng", h.game_rng()));
		// The result for other cities is decided without a confirmation
		// dialog (city_hurry.cpp, city_can_hurry).
		if (city->owner != 1) {
			h.set_game_rng(seed);
			const bool can_hurry = city->can_hurry(civ3::game_state, 0);
			h.check("city_can_hurry", "0x004b5290", name,
			        Record().add("can_hurry", can_hurry).hex("rng", h.game_rng()));
		}
		// This recalculates the per-turn contribution of the saved
		// city's wonders and other buildings (city_culture.cpp).
		h.set_game_rng(seed);
		city->recompute_culture_income(civ3::game_state);
		h.check("city_recompute_culture_income", "0x004b0b70", name,
		        Record().add("culture_income", city->culture_income).hex("rng", h.game_rng()));
		++count;
	}
	h.require(count > 0, "Saved cities present");
}

void test_yields_and_moods(Harness& h) {
h.load_save("saves/iroquois_growth_limit.SAV");
	IdList* cities = &the_city_list();
	int32_t checked = 0;
	for (int32_t id = 0; id <= cities->last; ++id) {
		City* city = find_city(cities, id);
		if (!city || city->owner != 1) continue;
		h.set_game_rng(seed);
		city->recompute_yields_and_happiness(civ3::game_state);
		// Both yields and citizen moods decide the city's next turn
		// (city_yields.cpp, city_recompute_yields_and_happiness).
		const int32_t happy = city->citizens_in_mood(int32_t{Citizen::happy});
		const int32_t content = city->citizens_in_mood(int32_t{Citizen::content});
		const int32_t unhappy = city->citizens_in_mood(int32_t{Citizen::unhappy});
		const std::string name = "city_" + std::to_string(id);
		h.check(name, Record().add("food", city->yields[City::food_surplus])
		        .add("shields", city->yields[City::shields_net])
		        .add("tax", city->yields[City::tax]).add("science", city->yields[City::science])
		        .add("luxury", city->yields[City::luxury])
		        .add("happy", happy).add("content", content).add("unhappy", unhappy).hex("rng", h.game_rng()));
		// The shield and commerce routines hand the gross tile yield
		// to city_compute_corrupted_yield with their own reduction flags.
		h.set_game_rng(seed);
		const int32_t commerce = city->tile_yields[2];
		const int32_t normal = city->corrupted_yield(civ3::game_state, commerce, false);
		const int32_t reduced = city->corrupted_yield(civ3::game_state, commerce, true);
		h.check("city_compute_corrupted_yield", "0x004b1190", name, Record()
		        .add("gross", commerce).add("normal", normal).add("reduced", reduced).hex("rng", h.game_rng()));
		++checked;
	}
	h.require(checked > 1, "The fixture contains several Iroquois cities");
}

void test_pollution_placement(Harness& h) {
h.load_save("saves/benchmark_civ3complete.SAV");
	IdList* cities = &the_city_list();
	Map* map = &the_map();
	struct Area {
		int32_t land = 0, polluted = 0;
		int32_t polluted_x = -1, polluted_y = -1;
	};
	const auto worked_area = [&](City* city) {
		Area result;
		Scratch<int32_t> dx, dy;
		for (int32_t n = 1; n <= 20; ++n) {
			map::neighbor_offset(n, dx.ptr(), dy.ptr());
			const int32_t x = map->wrap_x(city->x + dx.get());
			const int32_t y = map->wrap_y(city->y + dy.get());
			if (!map->in_bounds(x, y)) continue;
			Tile* tile = map::tile_at(civ3::game_state, x, y);
			if (tile->is_water()) continue;
			if (tile->city_area == city->id) ++result.land;
			// Setting pollution stops the citizen from working this tile
			// and reassigns citizens (tile_methods.cpp, tile_set_flags).
			if (tile->has_pollution(0u)) {
				++result.polluted;
				result.polluted_x = x;
				result.polluted_y = y;
			}
		}
		return result;
	};
	for (int32_t id = 0; id <= cities->last; ++id) {
		City* city = find_city(cities, id);
		if (!city || city->owner <= 1) continue;
		const int32_t chance = city->total_pollution(civ3::game_state);
		// city_spawn_pollution uses one draw in 100 and only draws a tile
		// on a hit. random_int gives 61 from 0x10000 and 0 from zero.
		if (chance <= 0 || chance > 61) continue;
		// City upkeep assigns citizens before rolling pollution. This
		// gives its worked tiles the city ID that the original checks.
		city->assign_citizens(civ3::game_state, 0);
		const Area before = worked_area(city);
		if (before.land == 0 || before.polluted != 0) continue;
		struct Attempt {
			const char* name;
			uint32_t seed;
		};
		for (const Attempt& attempt : {Attempt{"roll_misses", 0x10000}, Attempt{"roll_hits", 0}}) {
			h.set_game_rng(attempt.seed);
			city->spawn_pollution(civ3::game_state);
			const Area after = worked_area(city);
			h.check(attempt.name, Record().add("population", city->population.size)
			        .add("chance", chance).add("polluted_tiles", after.polluted)
			        .add("x", after.polluted_x).add("y", after.polluted_y).hex("rng", h.game_rng()));
			// The automated worker checks this city slot before looking
			// for a tile to clean (city_ai_has_polluted_tile, 0x00435340).
			const bool needs_cleanup = city->has_polluted_tile(civ3::game_state) != 0;
			h.check("city_ai_has_polluted_tile", "0x00435340", attempt.name,
			        Record().add("needs_cleanup", needs_cleanup).hex("rng", h.game_rng()));
		}
		return;
	}
	h.require(false, "A saved rival city can spawn its first pollution tile");
}

void test_citizen_nationality(Harness& h) {
h.load_save("saves/rome_city_fate.SAV");
	IdList* cities = &the_city_list();
	bool all_nationals = false, all_foreign = false;
	for (int32_t id = 0; id <= cities->last; ++id) {
		City* city = find_city(cities, id);
		if (!city) continue;
		const int32_t race = player(civ3::game_state, city->owner)->race;
		const int32_t nationals = city->count_citizens_of_race(race);
		const int32_t population = city->population.size;
		const bool only_nationals = nationals == population && !all_nationals;
		const bool only_foreign = nationals == 0 && !all_foreign;
		if (population < 1 || (!only_nationals && !only_foreign)) continue;
		h.set_game_rng(seed);
		// The original uses the actual citizen list and compares its
		// citizens' races to the current owner's race (citizens.cpp).
		const double share = city->nationals_share(civ3::game_state);
		h.check(only_nationals ? "all_nationals" : "all_foreign", Record()
		        .add("population", population).add("share_bits", std::bit_cast<uint64_t>(share))
		        .hex("rng", h.game_rng()));
		if (only_foreign) {
			// A captured city's next natural growth adds a citizen of
			// its current owner (city_growth.cpp, city_grow).
			city->add_population(civ3::game_state, 1, -1);
			h.set_game_rng(seed);
			const double mixed = city->nationals_share(civ3::game_state);
			h.check("grow_one_national", Record().add("population", city->population.size)
			        .add("share_bits", std::bit_cast<uint64_t>(mixed)).hex("rng", h.game_rng()));
		}
		all_nationals |= only_nationals;
		all_foreign |= only_foreign;
		if (all_nationals && all_foreign) break;
	}
	h.require(all_nationals && all_foreign, "The save contains both native and transferred cities");
}

void test_production_estimates(Harness& h) {
h.load_save("saves/rome_city_fate.SAV");
	IdList* cities = &the_city_list();
	bool improvement = false, unit = false, no_output = false;
	for (int32_t id = 0; id <= cities->last; ++id) {
		City* city = find_city(cities, id);
		if (!city) continue;
		const int32_t type = city->order.type, order = city->order.id;
		if (type != City::improvement && type != City::unit) continue;
		const int32_t shields = city->yields[City::shields_net];
		const char* name;
		if (shields <= 0 && !no_output) {
			name = "no_shield_income";
			no_output = true;
		} else if (shields > 0 && city->shields > 0 && type == City::improvement && !improvement) {
			name = "improvement_with_stored_shields";
			improvement = true;
		} else if (shields > 0 && city->shields > 0 && type == City::unit && !unit) {
			name = "unit_with_stored_shields";
			unit = true;
		} else {
			continue;
		}
		// The production picker asks for dates out of the same order
		// both with and without saved progress (city_production.cpp).
		h.set_game_rng(seed);
		const int32_t full = city->turns_to_build(civ3::game_state, type, order, false);
		const int32_t remaining = city->turns_to_build(civ3::game_state, type, order, true);
		h.check(name, Record().add("rate", shields).add("stored", city->shields)
		        .add("full", full).add("remaining", remaining).hex("rng", h.game_rng()));
	}
	h.require(improvement && unit, "Saved cities have started improvements and units");
}

void test_draft(Harness& h) {
h.load_save("saves/xerxes_espionage.SAV");
	IdList* cities = &the_city_list();
	IdList* units = &the_unit_list();
	Citizen* any = nullptr;
	City* eligible = nullptr, *ineligible = nullptr;
	for (int32_t id = 0; id <= cities->last; ++id) {
		City* city = find_city(cities, id);
		if (!city || city->owner != 1) continue;
		h.set_game_rng(seed);
		if (city->can_draft(civ3::game_state, any)) {
			if (!eligible) eligible = city;
		} else if (!ineligible) {
			ineligible = city;
		}
		if (eligible && ineligible) break;
	}
	h.require(eligible && ineligible, "The save has cities on both sides of draft eligibility");
	h.set_game_rng(seed);
	const bool rejected = ineligible->draft(civ3::game_state);
	h.check("city_draft", "0x004b4f70", "ineligible_city",
	        Record().add("drafted", rejected).add("size", ineligible->population.size)
	            .add("draft_count", ineligible->draft_count).hex("rng", h.game_rng()));

	// The cityscreen replay drafts from this save. city_draft creates
	// an experience-zero unit before consuming a citizen of the city
	// owner's race and adding draft unhappiness (0x004b4f70).
	h.set_game_rng(seed);
	const int32_t next_id = units->free_count > 0 ? units->free_head : units->last + 1;
	const int32_t before_size = eligible->population.size;
	const int32_t before_drafts = eligible->draft_count, before_unhappy = eligible->draft_unhappy_turns;
	const bool drafted = eligible->draft(civ3::game_state);
	Unit* conscript = find_unit(units, next_id);
	h.require(drafted && conscript, "The eligible city creates a conscript");
	h.check("city_draft", "0x004b4f70", "eligible_city",
	        Record().add("unit_type", conscript->type).add("experience", conscript->experience)
	            .add("in_city", conscript->x == eligible->x && conscript->y == eligible->y)
	            .add("population_change", eligible->population.size - before_size)
	            .add("draft_change", eligible->draft_count - before_drafts)
	            .add("unhappy_change", eligible->draft_unhappy_turns - before_unhappy).hex("rng", h.game_rng()));
	h.check("after_draft", Record().add("eligible", eligible->can_draft(civ3::game_state, any))
	        .add("draft_count", eligible->draft_count).hex("rng", h.game_rng()));
}

void test_hurry_price(Harness& h) {
h.load_save("saves/xerxes_espionage.SAV");
	IdList* cities = &the_city_list();
	bool human = false, rival = false;
	for (int32_t id = 0; id <= cities->last; ++id) {
		City* city = find_city(cities, id);
		if (!city || city->owner <= 0) continue;
		const bool person = (the_game().human_players & (1u << city->owner)) != 0;
		if (person ? human : rival) continue;
		// City pay-hurry computes four gold per remaining shield. The AI
		// discounts that cost by the rush reason (0x004b50a0, 0x004b5ca0).
		h.set_game_rng(seed);
		const int32_t early = city->hurry_price(civ3::game_state, 24, 0, 1);
		const int32_t cheap = city->hurry_price(civ3::game_state, 24, 0, 2);
		const int32_t high = city->hurry_price(civ3::game_state, 24, 0, 5);
		const int32_t one = city->hurry_price(civ3::game_state, 1, 1, 2);
		h.check(person ? "human" : "ai", Record().add("reason_1_gold", early)
		        .add("reason_2_gold", cheap).add("reason_5_gold", high)
		        .add("single_citizen", one).hex("rng", h.game_rng()));
		human |= person;
		rival |= !person;
		if (human && rival) break;
	}
	h.require(human && rival, "Saved cities have both human and AI owners");
}

void test_hurry_payments(Harness& h) {
using biq::Government;
	struct Case {
		const char* name;
		Government::Hurrying method;
		int32_t treasury;
		bool disorder;
	};
	constexpr Case cases[] = {
		{"government_forbids_hurry", Government::no_hurrying, 1000, false},
		{"paid_hurry_treasury_empty", Government::paid, 0, false},
		{"paid_hurry_spends_gold", Government::paid, 1000, false},
		{"forced_labor_spends_population", Government::forced_labor, 1000, false},
		{"disordered_city_cannot_hurry", Government::forced_labor, 1000, true},
	};
	for (const Case& sample : cases) {
		h.load_save("saves/benchmark_civ3complete.SAV");
		City* city = find_city(&the_city_list(), 9);
		h.require(city && city->name.view() == "Niagara Falls" && city->population.size >= 4 &&
		          !(the_game().human_players & (1u << city->owner)) && !(city->status & City::civil_disorder),
		          "The saved AI city is large enough and starts out of disorder");
		Player* owner = player(civ3::game_state, city->owner);
		Scenario* scenario = &the_scenario();
		Government* government = &scenario->governments[static_cast<uint32_t>(owner->government)];
		// The GOVT record allows all three settings (0x005e3e80).
		RuleEdits<int32_t> rules;
		rules.set(government->hurrying, sample.method);
		int32_t order = -1;
		for (int32_t id = 0; id < scenario->unit_type_count; ++id) {
			biq::UnitType* type = &scenario->unit_types[static_cast<uint32_t>(id)];
			if (type->population_cost || type->defence < 1 || type->unit_class != biq::UnitType::land) continue;
			if (!city->can_build_unit(civ3::game_state, id, true, 0, false)) continue;
			if (owner->unit_cost(civ3::game_state, id, false) < 2) continue;
			order = id;
			break;
		}
		h.require(order >= 0, "The city has a buildable ordinary defender");
		city->set_production(civ3::game_state, City::unit, order, 0u);
		const int32_t cost = city->order_cost(civ3::game_state);
		// A city's stored production can reach one shield short of the
		// order. A deal can spend the owner's last gold (0x004c2350).
		city->set_shields(civ3::game_state, cost - 1);
		owner->set_treasury(sample.treasury);
		if (sample.disorder) {
			city->change_moods(civ3::game_state, city->population.size, int32_t{Citizen::happy}, int32_t{Citizen::unhappy});
			city->disorder(civ3::game_state);
			h.require((city->status & City::civil_disorder) != 0, "The city enters civil disorder");
		}
		const int32_t population = city->population.size, penalty = city->rush_unhappy_turns;
		h.set_game_rng(0x7fedcba9);
		h.set_crt_rng(0x7fedcba9);
		// The AI city-turn path uses the same check and payment as
		// city_hurry (0x004b6010), with no screen-player confirmation.
		const bool allowed = city->can_hurry(civ3::game_state, 0);
		city->hurry(civ3::game_state, 0);
		h.check(sample.name, Record().add("eligible", allowed).add("shields_left", cost - city->shields)
		        .add("gold_spent", sample.treasury - (owner->gold_key + owner->gold_rest))
		        .add("citizens_spent", population - city->population.size)
		        .add("unhappy_turns", city->rush_unhappy_turns - penalty)
		        .hex("rng", h.game_rng()).hex("crt_rng", h.crt_rng()));
	}
}

void test_culture_flip(Harness& h) {
struct Attempt {
		const char* name;
		uint32_t seed;
		int32_t grace;
	};
	for (const Attempt& attempt : {Attempt{"protected_after_capture", 0, 1},
	                               Attempt{"roll_misses", 0x10000, 0}, Attempt{"roll_transfers", 0, 0}}) {
		h.load_save("saves/rome_city_fate.SAV");
		IdList* cities = &the_city_list();
		City* city = nullptr;
		for (int32_t id = 0; id <= cities->last; ++id) {
			City* candidate = find_city(cities, id);
			if (candidate && candidate->name.view() == "Antium") {
				city = candidate;
				break;
			}
		}
		h.require(city && city->owner > 1 && city->flip_grace == 0,
		          "The saved Antium has lost its conversion grace");
		const int32_t owner = city->owner;
		for (uint32_t id = 2; id < Player::count; ++id) {
			if (id != static_cast<uint32_t>(owner) && (the_game().player_bits & (1u << id))) {
				the_main_screen().screen_player = static_cast<int32_t>(id);
				break;
			}
		}
		h.require(the_main_screen().screen_player != 1 && the_main_screen().screen_player != owner,
		          "The visible player is neither party to Antium's conversion");
		// A city taken by force receives one protected turn (0x00563410).
		// Antium's Roman citizens give Rome a claim after grace expires.
		city->set_flip_grace(civ3::game_state, attempt.grace);
		h.set_game_rng(attempt.seed);
		const bool converted = city->culture_flip(civ3::game_state);
		h.check(attempt.name, Record().add("converted", converted).add("owner", city->owner)
		        .add("grace", city->flip_grace).hex("rng", h.game_rng()));
	}
}

void test_production_completion(Harness& h) {
struct Case {
		const char* name;
		int32_t kind;
		bool finish;
	};
	for (const Case& example : {Case{"unit_in_progress", City::unit, false},
	                            Case{"unit_completed", City::unit, true},
	                            Case{"improvement_completed", City::improvement, true}}) {
		h.load_save(example.kind == City::unit ? "saves/benchmark_civ3complete.SAV"
		                                      : "saves/rome_borders_buildings.SAV");
		City* city = find_city(&the_city_list(), 2);
		h.require(static_cast<bool>(city), "The saved rival city is present");
		Player* owner = player(civ3::game_state, city->owner);
		Scenario* scenario = &the_scenario();
		const int32_t rate = city->yields[City::shields_net];
		int32_t order = -1;
		if (example.kind == City::unit) {
			for (int32_t id = 0; id < scenario->unit_type_count; ++id) {
				biq::UnitType* type = &scenario->unit_types[static_cast<uint32_t>(id)];
				if (type->population_cost || type->defence < 1 || type->unit_class != biq::UnitType::land) continue;
				if (!city->can_build_unit(civ3::game_state, id, true, 0, false)) continue;
				if (owner->unit_cost(civ3::game_state, id, false) <= rate) continue;
				order = id;
				break;
			}
		} else {
			for (int32_t id = 0; id < scenario->building_count; ++id) {
				biq::Building* building = &scenario->buildings[static_cast<uint32_t>(id)];
				if (building->characteristics & (biq::Building::wonder | biq::Building::small_wonder)) continue;
				if (building->spaceship_part >= 0 || city->has_improvement(civ3::game_state, id, true)) continue;
				if (!city->can_build_improvement(civ3::game_state, id, 1u)) continue;
				order = id;
				break;
			}
		}
		h.require(order >= 0, std::string("Buildable order for ") + example.name);
		city->set_production(civ3::game_state, example.kind, order, 0u);
		const int32_t cost = city->order_cost(civ3::game_state);
		h.require(rate > 0 && cost > rate, "A single turn's shields leave the order in progress");
		// city_do_production adds net shields before attempting to finish
		// the current order (0x004b9950). Start one turn short or empty.
		city->set_shields(civ3::game_state, example.finish ? cost - rate : 0);
		const bool unit = example.kind == City::unit;
		const int32_t before = unit ? owner->unit_type_counts[order] : 0;
		h.set_game_rng(seed);
		h.set_crt_rng(seed);
		city->do_production(civ3::game_state);
		const int32_t completed = unit ? owner->unit_type_counts[order] - before
		                               : city->has_improvement(civ3::game_state, order, true);
		h.check(example.name, Record().add("order", order).add("rate", rate).add("cost", cost).add("completed", completed)
		        .add("shields", city->shields).add("next_type", city->order.type)
		        .add("next_order", city->order.id).hex("rng", h.game_rng()).hex("crt_rng", h.crt_rng()));
	}
}

void test_colony_orders(Harness& h) {
constexpr int32_t from_x = 51, from_y = 51, to_x = 50, to_y = 50;
	for (const bool blocked : {false, true}) {
		h.load_save("saves/rome_worker_jobs.SAV");
		Map* map = &the_map();
		Player* rome = player(civ3::game_state, 1);
		Tile* target = map::tile_at(civ3::game_state, to_x, to_y);
		IdList* units = &the_unit_list();
		Unit* builder = nullptr;
		for (int32_t id = 0; id <= units->last; ++id) {
			Unit* unit = find_unit(units, id);
			if (!unit || unit->owner != rome->id || unit->x != to_x || unit->y != to_y) continue;
			if (the_scenario().unit_types[unit->type].name.view() != "Worker") continue;
			builder = unit;
			break;
		}
		h.require(builder && map->colony_blocked(civ3::game_state, to_x, to_y, rome->id) == 0,
		          "Rome has a worker on a legal colony site");
		// The debug unit creator uses this spawn (0x004e6cb0).
		Unit* worker = rome->spawn_unit(civ3::game_state, builder->type, from_x, from_y, -1, -1, 0, 0, -1);
		h.require(static_cast<bool>(worker), "Another worker starts next to the resource");
		// The main screen sets a colony route to another tile (0x004e3100).
		the_main_screen().unit_target(worker, to_x, to_y, int32_t{Unit::colony});
		h.require(worker->state == Unit::colony, "The second worker has the colony route order");
		if (blocked) builder->build_colony(civ3::game_state);
		h.set_game_rng(seed);
		h.set_crt_rng(seed);
		worker->colony_turn(civ3::game_state);
		h.check(blocked ? "target_colonized_first" : "route_to_open_site", Record()
		        .add("from_x", from_x).add("from_y", from_y).add("to_x", to_x).add("to_y", to_y)
		        .add("x", worker->x).add("y", worker->y).add("state", worker->state)
		        .add("job", worker->job).add("colony", target->has_colony())
		        .hex("rng", h.game_rng()).hex("crt_rng", h.crt_rng()));
	}
}

void test_recycling_sale(Harness& h) {
for (const bool nearly_complete : {false, true}) {
		h.load_save("saves/rome_multiplayer.SAV");
		City* city = map::city_at(civ3::game_state, 50, 58);
		h.require(city && city->name.view() == "Veii" && city->order.type == City::unit,
		          "Veii is producing a unit");
		Scenario* scenario = &the_scenario();
		int32_t temple = -1;
		for (int32_t id = 0; id < scenario->building_count; ++id) {
			if (scenario->buildings[id].name.view() == "Temple") {
				temple = id;
				break;
			}
		}
		h.require(temple >= 0 && city->has_unprotected_improvement(civ3::game_state, temple),
		          "Veii's Temple can be sold");
		const int32_t order_cost = city->order_cost(civ3::game_state);
		const int32_t sale_shields = city->improvement_shields(civ3::game_state, temple);
		h.require(sale_shields > 1 && order_cost > sale_shields, "The sale adds shields to this order");
		Player* owner = player(civ3::game_state, city->owner);
		const int32_t before_gold = owner->gold_key + owner->gold_rest;
		const uint32_t before_status = city->status;
		// The original sale adds production up to the current order's
		// cost and marks the sale when it adds shields (0x004b3400).
		const int32_t before_shields = nearly_complete ? order_cost - 1 : 0;
		city->set_shields(civ3::game_state, before_shields);
		h.set_game_rng(seed);
		city->sell_improvement(civ3::game_state, temple, 1u);
		h.check(nearly_complete ? "caps_sale_at_order_cost" : "recycles_into_current_order", Record()
		        .add("order_cost", order_cost).add("sale_shields", sale_shields)
		        .add("before_shields", before_shields).add("after_shields", city->shields)
		        .add("gold_gain", owner->gold_key + owner->gold_rest - before_gold)
		        .hex("before_status", before_status).hex("after_status", city->status)
		        .add("temple_remaining", city->has_improvement(civ3::game_state, temple, false)).hex("rng", h.game_rng()));
	}
}

CIV3_RULE_TEST("city", "unit_colony_turn", "0x004620d0", test_colony_orders);
CIV3_RULE_TEST("city", "city_sell_improvement", "0x004b3400", test_recycling_sale);
CIV3_RULE_TEST("city", "city_do_production", "0x004b9950", test_production_completion);
CIV3_RULE_TEST("city", "territory_stronger_claim", "0x005d3850", test_border_claims);
CIV3_RULE_TEST("city", "city_celebration", "0x004be440", test_celebration);
CIV3_RULE_TEST("city", "city_disorder", "0x004bdff0", test_civil_disorder);
CIV3_RULE_TEST("city", "city_disorder", "0x004bdff0", test_disorder_damage);
CIV3_RULE_TEST("city", "city_culture_flip", "0x004b28d0", test_culture_flip);
CIV3_RULE_TEST("city", "city_can_draft", "0x004b4dd0", test_draft);
CIV3_RULE_TEST("city", "city_hurry_price", "0x004b50a0", test_hurry_price);
CIV3_RULE_TEST("city", "city_hurry", "0x004b6010", test_hurry_payments);
CIV3_RULE_TEST("city", "city_nationals_share", "0x004bb340", test_citizen_nationality);
CIV3_RULE_TEST("city", "city_turns_to_build", "0x004bfd40", test_production_estimates);
CIV3_RULE_TEST("city", "city_spawn_pollution", "0x004b2f80", test_pollution_placement);
CIV3_RULE_TEST("city", "city_recompute_yields_and_happiness", "0x004b0e80", test_yields_and_moods);
CIV3_RULE_TEST("city", "culture_opinion", "0x004f8c50", test_culture_opinion);
CIV3_RULE_TEST("city", "city_grow", "0x004b2030", test_growth_limit);
CIV3_RULE_TEST("city", "city_grow", "0x004b2030", test_starvation);
CIV3_RULE_TEST("city", "city_pollution_from_population", "0x004b1a50", test_city_costs);

CIV3_RULE_TEST("city", "city_disease", "0x004b45a0", test_city_disease);
CIV3_RULE_TEST("city", "city_meltdown", "0x004b4970", test_city_meltdown);
CIV3_RULE_TEST("city", "city_produce_units", "0x004be730", test_unit_buildings);

void test_wonder_golden_age(Harness& h) {
h.load_save("saves/rome_golden_ages.SAV");
	Game* game = &the_game();
	Scenario* scenario = &the_scenario();
	IdList* cities = &the_city_list();
	Player* romans = player(civ3::game_state, the_main_screen().screen_player);
	City* rome = find_city(cities, romans->capital);
	Player* americans = player(civ3::game_state, 5);
	City* washington = find_city(cities, americans->capital);
	h.require(rome && rome->name.view() == "Rome" &&
	          washington && washington->name.view() == "Washington" && americans->golden_age_end == -1,
	          "The saved Americans have never had a golden age");

	const auto wonder_id = [&](std::string_view name) {
		for (int32_t b = 0; b < scenario->building_count; ++b) {
			biq::Building* building = &scenario->buildings[b];
			if ((building->characteristics & biq::Building::wonder) && building->name.view() == name) return b;
		}
		return -1;
	};
	const int32_t colossus = wonder_id("The Colossus");
	const int32_t pyramids = wonder_id("The Pyramids");
	const int32_t lighthouse = wonder_id("The Great Lighthouse");
	h.require(colossus >= 0 && pyramids >= 0 && lighthouse >= 0 &&
	          game->wonder_city(colossus) == rome->id &&
	          game->wonder_city(pyramids) == -1 &&
	          game->wonder_city(lighthouse) == -1,
	          "Rome owns the Colossus, and both American wonders are unbuilt");

	h.set_game_rng(0x13579bdf);
	h.set_crt_rng(0x13579bdf);
	// The debug city screen adds a wonder quietly at 0x0041fd06.
	// The add checks the builder's age at 0x004ad607.
	// 0x0055c9a0 checks ownership before counting a wonder's traits.
	washington->add_or_remove_improvement(civ3::game_state, pyramids, 1u, 1u);
	h.check("rival_wonder_does_not_complete_traits", Record()
	        .add("american_wonder", scenario->buildings[pyramids].name.view())
	        .add("age_ends", americans->golden_age_end).hex("rng", h.game_rng()).hex("crt_rng", h.crt_rng()));

	washington->add_or_remove_improvement(civ3::game_state, lighthouse, 1u, 1u);
	h.check("owned_wonders_complete_traits", Record()
	        .add("american_wonder", scenario->buildings[lighthouse].name.view())
	        .add("turn", game->turn).add("age_ends", americans->golden_age_end)
	        .hex("rng", h.game_rng()).hex("crt_rng", h.crt_rng()));

	// 0x0055c9a0 returns before appending another golden-age replay event
	// if the player has already begun an age.
	Replay* replay = &the_replay();
	const int32_t replay_size = static_cast<int32_t>(replay->record_size(civ3::game_state));
	americans->wonder_golden_age(civ3::game_state);
	h.check("active_age_keeps_its_end", Record()
	        .add("age_ends", americans->golden_age_end)
	        .add("replay_unchanged", static_cast<int32_t>(replay->record_size(civ3::game_state)) == replay_size)
	        .hex("rng", h.game_rng()).hex("crt_rng", h.crt_rng()));
}

CIV3_RULE_TEST("city", "player_wonder_golden_age", "0x0055c9a0", test_wonder_golden_age);

} // namespace
