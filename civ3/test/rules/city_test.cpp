#include "civ3/test/rules/harness.h"

#include "civ3/game/biq/building.h"
#include "civ3/game/biq/government.h"
#include "civ3/game/biq/terrain.h"
#include "civ3/game/city.h"
#include "civ3/game/game.h"
#include "civ3/game/map.h"
#include "civ3/game/map_queries.h"
#include "civ3/game/native/city_governor_settings.h"
#include "civ3/game/player.h"
#include "civ3/game/replay.h"
#include "civ3/game/scenario.h"
#include "civ3/game/territory.h"
#include "civ3/game/tile.h"
#include "civ3/game/unit.h"
#include "civ3/ui/city_citizens.h"
#include "civ3/ui/main_screen.h"

#include <bit>
#include <string>
#include <string_view>
#include <vector>

namespace {

using namespace civ3;
using namespace civ3::rule_test;

constexpr uint32_t seed = 0x13579bdf;

void test_celebration(Harness& h) {
	Context& ctx = h.ctx();
	h.load_save("saves/benchmark_civ3complete.SAV");
	const IdList cities = the_city_list(ctx);
	const City niagara = find_city(cities, 9), chondote = find_city(cities, 171);
	h.require(niagara && niagara.name().get() == "Niagara Falls" && chondote && chondote.name().get() == "New Chondote",
	          "Both saved Iroquois cities exist");
	const auto celebrate = [&](const char* name, City city) {
		const bool before = city.status().get() & City::celebrating;
		const int32_t unhappy = direct<cities::citizens_in_mood>(ctx, city, int32_t{Citizen::unhappy});
		h.set_game_rng(seed);
		h.set_crt_rng(seed);
		direct<cities::celebration>(ctx, city);
		h.check(name, Record().add("population", city.population().size().get()).add("unhappy", unhappy)
		        .add("before", before).add("after", (city.status().get() & City::celebrating) != 0)
		        .hex("rng", h.game_rng()).hex("crt_rng", h.crt_rng()));
	};
	celebrate("starts", chondote);
	celebrate("continues", niagara);
	// Negative happiness can turn a content citizen unhappy before the
	// celebration check (city_yields.cpp, recompute_happiness, spread).
	h.require(direct<cities::change_moods>(ctx, niagara, 1, int32_t{Citizen::content}, int32_t{Citizen::unhappy}) == 1,
	          "One content citizen becomes unhappy");
	celebrate("ends_with_an_unhappy_citizen", niagara);
}

void test_civil_disorder(Harness& h) {
	Context& ctx = h.ctx();
	h.load_save("saves/iroquois_democracy_war_weary.SAV");
	const City city = find_city(the_city_list(ctx), 3);
	h.require(city && city.name().get() == "Tenochtitlan", "The unrest fixture has Tenochtitlan");
	const int32_t unhappy = direct<cities::citizens_in_mood>(ctx, city, int32_t{Citizen::unhappy});
	const auto disorder = [&](const char* name, uint32_t draw_seed) {
		const bool before = city.status().get() & City::civil_disorder;
		h.set_game_rng(draw_seed);
		h.set_crt_rng(seed);
		direct<cities::disorder>(ctx, city);
		h.check(name, Record().add("before", before).add("after", (city.status().get() & City::civil_disorder) != 0)
		        .hex("rng", h.game_rng()).hex("crt_rng", h.crt_rng()));
	};
	disorder("unhappy_outnumber_happy", seed);
	// 0x004bdff0 draws for damage only in ongoing disorder. This seed's
	// first draw in 100 is 61 (random_int), above this scenario's chance.
	h.require(the_scenario(ctx).rules().riot_chance() <= 61, "The ongoing disorder roll spares buildings");
	disorder("ongoing_disorder", 0x10000);
	// Positive content faces move unhappy citizens to content before the
	// upkeep checks disorder again (city_yields.cpp, recompute_happiness).
	h.require(direct<cities::change_moods>(ctx, city, unhappy, int32_t{Citizen::unhappy}, int32_t{Citizen::content}) == unhappy,
	          "The unhappy citizens become content");
	disorder("moods_recover", seed);
}

void test_disorder_damage(Harness& h) {
	Context& ctx = h.ctx();
	h.load_save("saves/benchmark_civ3complete.SAV");
	const IdList cities = the_city_list(ctx);
	const City niagara = find_city(cities, 9);
	h.require(niagara && niagara.name().get() == "Niagara Falls", "The rival's Niagara Falls exists");
	const City capital = find_city(cities, player(ctx, niagara.owner()).capital());
	h.require(capital && capital.id() != niagara.id(), "The rival has a separate capital");
	const Scenario scenario = the_scenario(ctx);
	// A custom RULE record can set a 100 percent riot chance, the upper
	// bound set by biq_rules_reset (0x005e7020).
	RuleEdits<int32_t> rules;
	rules.set(scenario.rules().riot_chance(), 100);
	for (const City city : {niagara, capital}) {
		// Unhappiness can move happy citizens straight to unhappy
		// (city_yields.cpp, recompute_happiness, spread).
		const int32_t changed = direct<cities::change_moods>(ctx, city, city.population().size().get(),
		                                                   int32_t{Citizen::happy}, int32_t{Citizen::unhappy});
		h.require(changed > 0, "The riot fixture's residents become unhappy");
		h.set_game_rng(seed);
		direct<cities::disorder>(ctx, city);
		direct<cities::celebration>(ctx, city);
		h.require(city.status().get() & City::civil_disorder, "The city is in ongoing disorder");
		std::vector<int32_t> before;
		for (int32_t id = 0; id < scenario.building_count(); ++id) {
			if (direct<cities::has_improvement>(ctx, city, id, false)) before.push_back(id);
		}
		// 0x004bdff0 rolls for damage before excluding the capital. Only
		// non-capitals then draw building IDs and can lose an improvement.
		h.set_game_rng(0);
		h.set_crt_rng(seed);
		direct<cities::disorder>(ctx, city);
		std::string lost;
		for (const int32_t id : before) {
			if (direct<cities::has_improvement>(ctx, city, id, false)) continue;
			if (!lost.empty()) lost += ',';
			lost += std::to_string(id);
		}
		h.check(city.id() == capital.id() ? "capital_spared" : "ordinary_city_damage",
		        Record().add("city", city.name().get()).add("improvements_before", before.size())
		        .add("lost", lost.empty() ? "none" : lost).hex("rng", h.game_rng()).hex("crt_rng", h.crt_rng()));
	}
}

void test_city_disease(Harness& h) {
	Context& ctx = h.ctx();
	h.load_save("saves/benchmark_civ3complete.SAV");
	const City city = find_city(the_city_list(ctx), 9);
	h.require(city && city.name().get() == "Niagara Falls" && city.owner() != 1 &&
	          city.population().size() >= 4 && !city.diseased(), "The saved rival city can lose three citizens");
	city.assign_citizens(ctx, 0);
	const Map map = the_map(ctx);
	const Scenario scenario = the_scenario(ctx);
	Scratch<int32_t> dx(ctx), dy(ctx);
	int32_t exposed = -1;
	for (int32_t index = 0; index <= 20 && exposed == -1; ++index) {
		direct<map::neighbor_offset>(ctx, index, dx.ptr(), dy.ptr());
		const int32_t x = direct<map::wrap_x>(ctx, map, city.x() + dx.get());
		const int32_t y = direct<map::wrap_y>(ctx, map, city.y() + dy.get());
		if (!direct<map::in_bounds>(ctx, map, x, y)) continue;
		const Tile tile = direct<map::tile_at>(ctx, x, y);
		if (!tile.is_water(ctx) && tile.city_area() == city.id()) exposed = tile.terrain_type(ctx);
	}
	h.require(exposed >= 0 && exposed < scenario.terrain_count(), "The city is working a land tile with a terrain record");
	// A scenario's TERR record supplies the flag and strength
	// (0x005e9300). Start with disease disabled on the whole map.
	RuleEdits<uint32_t> flags;
	for (int32_t id = 0; id < scenario.terrain_count(); ++id) {
		const biq::Terrain terrain = scenario.terrains()[id];
		flags.set(terrain.flags(), terrain.flags() & ~(biq::Terrain::causes_disease | biq::Terrain::disease_cured));
	}
	const biq::Terrain terrain = scenario.terrains()[exposed];
	const auto turn = [&](const char* name, uint32_t rng) {
		const int32_t before = city.population().size();
		h.set_game_rng(rng);
		h.set_crt_rng(seed);
		direct<cities::disease>(ctx, city);
		h.check(name, Record().add("population_lost", before - city.population().size())
		        .add("diseased", city.diseased().get()).add("kind", city.disease_kind().get())
		        .hex("rng", h.game_rng()).hex("crt_rng", h.crt_rng()));
	};
	turn("no_disease_terrain", 0);
	terrain.flags() |= biq::Terrain::causes_disease | biq::Terrain::disease_cured;
	RuleEdits<int32_t> strengths;
	strengths.set(terrain.disease_strength(), biq::Terrain::default_disease_strength);
	h.require(direct<players::has_tech>(ctx, player(ctx, city.owner()), 8), "The city has the cure read by 0x004b45a0");
	turn("technology_cures_terrain", 0);
	terrain.flags() &= ~biq::Terrain::disease_cured;
	terrain.disease_strength() = 0;
	turn("zero_strength", 0);
	terrain.disease_strength() = biq::Terrain::default_disease_strength;
	turn("exposed_roll_misses", 0x10000);
	// Zero hits the first exposure. On later turns population removal
	// takes the first draw (0x004ba230). The next draw in 128 is 1
	// from seed 66 and 83 from zero (0x0060bab0).
	turn("onset_loses_citizen", 0);
	turn("outbreak_persists", 66);
	turn("outbreak_clears", 0);
}

void test_city_meltdown(Harness& h) {
	Context& ctx = h.ctx();
	const auto attempt = [&](const char* name, bool disorder, bool has_plant, uint32_t rng) {
		h.load_save("saves/benchmark_civ3complete.SAV");
		const City city = find_city(the_city_list(ctx), 9);
		h.require(city && city.name().get() == "Niagara Falls" && city.owner() != 1 &&
		          city.population().size() > 3 && !(city.status() & City::civil_disorder),
		          "The rival city starts out of disorder");
		const Game game = the_game(ctx);
		const Scenario scenario = the_scenario(ctx);
		const Map map = the_map(ctx);
		int32_t plant = -1;
		for (int32_t index = 0; index < scenario.building_count(); ++index) {
			const biq::Building building = scenario.buildings()[index];
			if (building.name().get() == "Nuclear Plant") plant = index;
		}
		h.require(plant >= 0, "The stock nuclear plant is available");
		// The City Form's debug B command adds improvements via
		// 0x0041f6d0. A negative happiness effect can change happy
		// citizens to unhappy before the civil disorder check.
		if (has_plant) direct<cities::add_or_remove_improvement>(ctx, city, plant, 1u, 1u);
		if (disorder) {
			direct<cities::change_moods>(ctx, city, city.population().size().get(),
			                             int32_t{Citizen::happy}, int32_t{Citizen::unhappy});
			direct<cities::disorder>(ctx, city);
			h.require((city.status() & City::civil_disorder) != 0, "The rival city enters civil disorder");
		}
		const auto pollution = [&] {
			uint32_t mask = 0;
			Scratch<int32_t> dx(ctx), dy(ctx);
			for (int32_t index = 1; index <= 8; ++index) {
				direct<map::neighbor_offset>(ctx, index, dx.ptr(), dy.ptr());
				const int32_t x = direct<map::wrap_x>(ctx, map, city.x() + dx.get());
				const int32_t y = direct<map::wrap_y>(ctx, map, city.y() + dy.get());
				if (!direct<map::in_bounds>(ctx, map, x, y)) continue;
				const Tile tile = direct<map::tile_at>(ctx, x, y);
				if (direct<tile::has_pollution>(ctx, tile, 0u)) mask |= 1u << index;
			}
			return mask;
		};
		const int32_t population = city.population().size(), events = game.nuclear_events();
		const uint32_t polluted = pollution();
		h.set_game_rng(rng);
		h.set_crt_rng(seed);
		// The city upkeep routine reaches 0x004b4970 after considering
		// civil disorder. Its roll of 0 melts a plant and 61 spares it.
		direct<cities::meltdown>(ctx, city);
		h.check(name, Record().add("population_lost", population - city.population().size())
		        .add("events", game.nuclear_events() - events).hex("new_pollution", pollution() & ~polluted)
		        .hex("rng", h.game_rng()).hex("crt_rng", h.crt_rng()));
	};
	attempt("in_order", false, true, 0);
	attempt("no_plant", true, false, 0);
	attempt("roll_misses", true, true, 0x10000);
	attempt("meltdown", true, true, 0);
}

void test_unit_buildings(Harness& h) {
	Context& ctx = h.ctx();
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
		const City city = direct<map::city_at>(ctx, 29, 55);
		h.require(city && city.name().get() == "Madrid" && city.owner() != 1, "Madrid is controlled by a rival");
		const Player owner = player(ctx, city.owner());
		const Scenario scenario = the_scenario(ctx);
		int32_t factory = -1, barracks = -1, rifle = -1;
		for (int32_t id = 0; id < scenario.building_count(); ++id) {
			const biq::Building building = scenario.buildings()[id];
			if (building.name().get() == "Factory") factory = id;
			if (building.name().get() == "Barracks") barracks = id;
		}
		for (int32_t id = 0; id < scenario.unit_type_count(); ++id) {
			if (scenario.unit_types()[id].name().get() == "Rifleman") rifle = id;
		}
		h.require(factory >= 0 && barracks >= 0 && rifle >= 0, "The stock buildings and unit exist");
		// The BIQ's BLDG record (0x005dff40) accepts a unit type,
		// production frequency, required resources, and obsolete advance.
		const biq::Building maker = scenario.buildings()[factory];
		int32_t needed_resource = -1;
		if (sample.blocked) {
			for (int32_t id = 0; id < scenario.resource_count(); ++id) {
				if (direct<cities::has_resource>(ctx, city, id)) continue;
				needed_resource = id;
				break;
			}
			h.require(needed_resource >= 0, "Madrid lacks one of the scenario's resources");
		}
		int32_t obsolete_by = -1;
		if (sample.obsolete) {
			for (int32_t id = 0; id < scenario.tech_count(); ++id) {
				if (!direct<players::has_tech>(ctx, owner, id)) continue;
				obsolete_by = id;
				break;
			}
			h.require(obsolete_by >= 0, "Madrid's owner has the obsoleting advance");
		}
		RuleEdits<uint32_t> flags;
		flags.set(maker.flags(), maker.flags() | biq::Building::produces_unit);
		RuleEdits<int32_t> rules;
		rules.set(maker.unit_produced(), rifle);
		rules.set(maker.unit_frequency(), 2);
		rules.set(maker.required_resources()[0], needed_resource);
		rules.set(maker.required_resources()[1], -1);
		rules.set(maker.obsolete_by(), obsolete_by);
		// The City Form's original B command calls 0x0041f6d0 so a
		// scenario can start with these improvements already present.
		direct<cities::add_or_remove_improvement>(ctx, city, factory, 1u, 1u);
		direct<cities::add_or_remove_improvement>(ctx, city, barracks, uint32_t{sample.veteran}, 1u);
		h.require(city.timers()[factory] == 0, "The new improving building's timer is zero");
		const gaddr<biq::UnitType> type(scenario.unit_types()[rifle].addr);
		const int32_t training = direct<cities::unit_experience>(ctx, city, type);
		const IdList units = the_unit_list(ctx);
		std::vector<bool> existing(static_cast<size_t>(units.last() + 1));
		for (int32_t id = 0; id <= units.last(); ++id) existing[id] = units.object(id) != 0;
		h.set_game_rng(seed);
		h.set_crt_rng(seed);
		// Upkeep produces a unit on the second call only when the
		// building is current and Madrid has any needed resources.
		direct<cities::produce_units>(ctx, city);
		const int32_t first_timer = city.timers()[factory];
		const uint32_t first_rng = h.game_rng();
		direct<cities::produce_units>(ctx, city);
		int32_t produced = 0, experience = -1;
		for (int32_t id = 0; id <= units.last(); ++id) {
			if (static_cast<size_t>(id) < existing.size() && existing[id]) continue;
			const Unit unit = find_unit(units, id);
			if (!unit || unit.owner() != owner.id() || unit.type() != rifle ||
			    unit.x() != city.x() || unit.y() != city.y()) continue;
			++produced;
			experience = unit.experience();
		}
		h.check(sample.name, Record().add("training", training).add("first_timer", first_timer)
		        .add("last_timer", city.timers()[factory].get()).add("produced", produced)
		        .add("experience", experience).hex("first_rng", first_rng)
		        .hex("rng", h.game_rng()).hex("crt_rng", h.crt_rng()));
	}
}

void test_border_claims(Harness& h) {
	Context& ctx = h.ctx();
	h.load_save("saves/rome_borders_buildings.SAV");
	const Map map = the_map(ctx);
	const City veii = direct<map::city_at>(ctx, 50, 58);
	const City washington = direct<map::city_at>(ctx, 48, 56);
	h.require(veii && washington && veii.name().get() == "Veii" && washington.name().get() == "Washington",
	          "The saved Veii and Washington occupy their original tiles");

	// territory_stronger_claim compares the cities' own culture before
	// consulting their founding dates and their owners' total culture.
	h.set_game_rng(seed);
	const City first = direct<territory::stronger_claim>(ctx, map, veii, washington);
	const City reversed = direct<territory::stronger_claim>(ctx, map, washington, veii);
	h.check("rival_cities", Record().add("veii_culture", veii.culture()[veii.owner().get()].get())
	        .add("washington_culture", washington.culture()[washington.owner().get()].get())
	        .add("winner", first.name().get()).add("reversed", reversed.name().get()).hex("rng", h.game_rng()));

	const auto claimant = [&](const char* name, int32_t x, int32_t y) {
		h.set_game_rng(seed);
		h.check("territory_claimant_at", "0x005d4290", name, Record().add("x", x).add("y", y)
		        .add("owner", direct<territory::claimant_at>(ctx, map, x, y)).hex("rng", h.game_rng()));
	};
	claimant("veii_center", veii.x(), veii.y());
	claimant("washington_center", washington.x(), washington.y());

	// The fallback at 0x005d4290 scans the first nine offsets around
	// the queried tile. (48,58) borders both cities and holds neither.
	h.require(!direct<map::city_at>(ctx, 48, 58), "The shared neighbor has no city");
	claimant("shared_neighbor", 48, 58);
	claimant("no_nearby_city", 0, 0);
}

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

void test_starvation(Harness& h) {
	Context& ctx = h.ctx();
	h.load_save("saves/iroquois_growth_limit.SAV");
	const IdList cities = the_city_list(ctx);
	for (const char* name : {"Carthage", "Oea"}) {
		City city = City::none(ctx);
		for (int32_t id = 0; id <= cities.last(); ++id) {
			const City candidate = find_city(cities, id);
			if (candidate && candidate.name().get() == name) {
				city = candidate;
				break;
			}
		}
		h.require(city && city.owner() == 1 && city.population().size() > 1, "The saved Iroquois city can lose a citizen");
		const IdList citizens = city.citizens();
		// Clicking a worked tile while the governor is disabled creates a
		// specialist and recomputes food (city_toggle_tile, 0x004bb950).
		direct<game::city_set_governor>(ctx, city, city.governor().get() & ~1u);
		const int32_t stored = city.food();
		for (int32_t index = 0; index <= citizens.last(); ++index) {
			const Citizen citizen = find_citizen(citizens, index);
			if (!citizen || citizen.tile() <= 0) continue;
			direct<ui::city_toggle_tile>(ctx, city, citizen.tile());
			const int32_t surplus = city.yields()[City::food_surplus];
			if (surplus < 0 && stored + surplus <= 0) break;
		}
		const int32_t surplus = city.yields()[City::food_surplus];
		const bool loses_citizen = stored + surplus < 0;
		h.require(surplus < 0 && stored + surplus <= 0, "Working fewer tiles depletes the stored food");
		const int32_t size = city.population().size();
		h.set_game_rng(seed);
		h.set_crt_rng(seed);
		// Growth adds this turn's surplus before testing for starvation
		// (city_grow, 0x004b2030).
		direct<cities::grow>(ctx, city);
		h.check(loses_citizen ? "loses_citizen" : "uses_last_stored_food",
		        Record().add("city", city.name().get()).add("before", size).add("stored", stored)
		        .add("surplus", surplus).add("after", city.population().size().get()).add("food", city.food().get())
		        .hex("rng", h.game_rng()).hex("crt_rng", h.crt_rng()));
	}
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

void test_pollution_placement(Harness& h) {
	Context& ctx = h.ctx();
	h.load_save("saves/benchmark_civ3complete.SAV");
	const IdList cities = the_city_list(ctx);
	const Map map = the_map(ctx);
	struct Area {
		int32_t land = 0, polluted = 0;
		int32_t polluted_x = -1, polluted_y = -1;
	};
	const auto worked_area = [&](City city) {
		Area result;
		Scratch<int32_t> dx(ctx), dy(ctx);
		for (int32_t n = 1; n <= 20; ++n) {
			direct<map::neighbor_offset>(ctx, n, dx.ptr(), dy.ptr());
			const int32_t x = direct<map::wrap_x>(ctx, map, city.x() + dx.get());
			const int32_t y = direct<map::wrap_y>(ctx, map, city.y() + dy.get());
			if (!direct<map::in_bounds>(ctx, map, x, y)) continue;
			const Tile tile = direct<map::tile_at>(ctx, x, y);
			if (tile.is_water(ctx)) continue;
			if (tile.city_area() == city.id()) ++result.land;
			// Setting pollution stops the citizen from working this tile
			// and reassigns citizens (tile_methods.cpp, tile_set_flags).
			if (direct<tile::has_pollution>(ctx, tile, 0u)) {
				++result.polluted;
				result.polluted_x = x;
				result.polluted_y = y;
			}
		}
		return result;
	};
	for (int32_t id = 0; id <= cities.last(); ++id) {
		const City city = find_city(cities, id);
		if (!city || city.owner() <= 1) continue;
		const int32_t chance = direct<cities::total_pollution>(ctx, city);
		// city_spawn_pollution uses one draw in 100 and only draws a tile
		// on a hit. random_int gives 61 from 0x10000 and 0 from zero.
		if (chance <= 0 || chance > 61) continue;
		// City upkeep assigns citizens before rolling pollution. This
		// gives its worked tiles the city ID that the original checks.
		city.assign_citizens(ctx, 0);
		const Area before = worked_area(city);
		if (before.land == 0 || before.polluted != 0) continue;
		struct Attempt {
			const char* name;
			uint32_t seed;
		};
		for (const Attempt& attempt : {Attempt{"roll_misses", 0x10000}, Attempt{"roll_hits", 0}}) {
			h.set_game_rng(attempt.seed);
			direct<cities::spawn_pollution>(ctx, city);
			const Area after = worked_area(city);
			h.check(attempt.name, Record().add("population", city.population().size().get())
			        .add("chance", chance).add("polluted_tiles", after.polluted)
			        .add("x", after.polluted_x).add("y", after.polluted_y).hex("rng", h.game_rng()));
			// The automated worker checks this city slot before looking
			// for a tile to clean (city_ai_has_polluted_tile, 0x00435340).
			const bool needs_cleanup = city.has_polluted_tile(ctx) != 0;
			h.check("city_ai_has_polluted_tile", "0x00435340", attempt.name,
			        Record().add("needs_cleanup", needs_cleanup).hex("rng", h.game_rng()));
		}
		return;
	}
	h.require(false, "A saved rival city can spawn its first pollution tile");
}

void test_citizen_nationality(Harness& h) {
	Context& ctx = h.ctx();
	h.load_save("saves/rome_city_fate.SAV");
	const IdList cities = the_city_list(ctx);
	bool all_nationals = false, all_foreign = false;
	for (int32_t id = 0; id <= cities.last(); ++id) {
		const City city = find_city(cities, id);
		if (!city) continue;
		const int32_t race = player(ctx, city.owner()).race();
		const int32_t nationals = direct<cities::count_citizens_of_race>(ctx, city, race);
		const int32_t population = city.population().size();
		const bool only_nationals = nationals == population && !all_nationals;
		const bool only_foreign = nationals == 0 && !all_foreign;
		if (population < 1 || (!only_nationals && !only_foreign)) continue;
		h.set_game_rng(seed);
		// The original uses the actual citizen list and compares its
		// citizens' races to the current owner's race (citizens.cpp).
		const double share = direct<cities::nationals_share>(ctx, city);
		h.check(only_nationals ? "all_nationals" : "all_foreign", Record()
		        .add("population", population).add("share_bits", std::bit_cast<uint64_t>(share))
		        .hex("rng", h.game_rng()));
		if (only_foreign) {
			// A captured city's next natural growth adds a citizen of
			// its current owner (city_growth.cpp, city_grow).
			direct<cities::add_population>(ctx, city, 1, -1);
			h.set_game_rng(seed);
			const double mixed = direct<cities::nationals_share>(ctx, city);
			h.check("grow_one_national", Record().add("population", city.population().size().get())
			        .add("share_bits", std::bit_cast<uint64_t>(mixed)).hex("rng", h.game_rng()));
		}
		all_nationals |= only_nationals;
		all_foreign |= only_foreign;
		if (all_nationals && all_foreign) break;
	}
	h.require(all_nationals && all_foreign, "The save contains both native and transferred cities");
}

void test_production_estimates(Harness& h) {
	Context& ctx = h.ctx();
	h.load_save("saves/rome_city_fate.SAV");
	const IdList cities = the_city_list(ctx);
	bool improvement = false, unit = false, no_output = false;
	for (int32_t id = 0; id <= cities.last(); ++id) {
		const City city = find_city(cities, id);
		if (!city) continue;
		const int32_t type = city.order().type(), order = city.order().id();
		if (type != City::improvement && type != City::unit) continue;
		const int32_t shields = city.yields()[City::shields_net];
		const char* name;
		if (shields <= 0 && !no_output) {
			name = "no_shield_income";
			no_output = true;
		} else if (shields > 0 && city.shields() > 0 && type == City::improvement && !improvement) {
			name = "improvement_with_stored_shields";
			improvement = true;
		} else if (shields > 0 && city.shields() > 0 && type == City::unit && !unit) {
			name = "unit_with_stored_shields";
			unit = true;
		} else {
			continue;
		}
		// The production picker asks for dates out of the same order
		// both with and without saved progress (city_production.cpp).
		h.set_game_rng(seed);
		const int32_t full = direct<cities::turns_to_build>(ctx, city, type, order, false);
		const int32_t remaining = direct<cities::turns_to_build>(ctx, city, type, order, true);
		h.check(name, Record().add("rate", shields).add("stored", city.shields().get())
		        .add("full", full).add("remaining", remaining).hex("rng", h.game_rng()));
	}
	h.require(improvement && unit, "Saved cities have started improvements and units");
}

void test_draft(Harness& h) {
	Context& ctx = h.ctx();
	h.load_save("saves/xerxes_espionage.SAV");
	const IdList cities = the_city_list(ctx);
	const IdList units = the_unit_list(ctx);
	const Citizen any = Citizen::none(ctx);
	City eligible = City::none(ctx), ineligible = City::none(ctx);
	for (int32_t id = 0; id <= cities.last(); ++id) {
		const City city = find_city(cities, id);
		if (!city || city.owner() != 1) continue;
		h.set_game_rng(seed);
		if (direct<cities::can_draft>(ctx, city, any)) {
			if (!eligible) eligible = city;
		} else if (!ineligible) {
			ineligible = city;
		}
		if (eligible && ineligible) break;
	}
	h.require(eligible && ineligible, "The save has cities on both sides of draft eligibility");
	h.set_game_rng(seed);
	const bool rejected = direct<cities::draft>(ctx, ineligible);
	h.check("city_draft", "0x004b4f70", "ineligible_city",
	        Record().add("drafted", rejected).add("size", ineligible.population().size().get())
	            .add("draft_count", ineligible.draft_count().get()).hex("rng", h.game_rng()));

	// The cityscreen replay drafts from this save. city_draft creates
	// an experience-zero unit before consuming a citizen of the city
	// owner's race and adding draft unhappiness (0x004b4f70).
	h.set_game_rng(seed);
	const int32_t next_id = units.free_count() > 0 ? units.free_head().get() : units.last().get() + 1;
	const int32_t before_size = eligible.population().size();
	const int32_t before_drafts = eligible.draft_count(), before_unhappy = eligible.draft_unhappy_turns();
	const bool drafted = direct<cities::draft>(ctx, eligible);
	const Unit conscript = find_unit(units, next_id);
	h.require(drafted && conscript, "The eligible city creates a conscript");
	h.check("city_draft", "0x004b4f70", "eligible_city",
	        Record().add("unit_type", conscript.type().get()).add("experience", conscript.experience().get())
	            .add("in_city", conscript.x() == eligible.x() && conscript.y() == eligible.y())
	            .add("population_change", eligible.population().size().get() - before_size)
	            .add("draft_change", eligible.draft_count().get() - before_drafts)
	            .add("unhappy_change", eligible.draft_unhappy_turns().get() - before_unhappy).hex("rng", h.game_rng()));
	h.check("after_draft", Record().add("eligible", direct<cities::can_draft>(ctx, eligible, any))
	        .add("draft_count", eligible.draft_count().get()).hex("rng", h.game_rng()));
}

void test_hurry_price(Harness& h) {
	Context& ctx = h.ctx();
	h.load_save("saves/xerxes_espionage.SAV");
	const IdList cities = the_city_list(ctx);
	bool human = false, rival = false;
	for (int32_t id = 0; id <= cities.last(); ++id) {
		const City city = find_city(cities, id);
		if (!city || city.owner() <= 0) continue;
		const bool person = (the_game(ctx).human_players() & (1u << city.owner())) != 0;
		if (person ? human : rival) continue;
		// City pay-hurry computes four gold per remaining shield. The AI
		// discounts that cost by the rush reason (0x004b50a0, 0x004b5ca0).
		h.set_game_rng(seed);
		const int32_t early = direct<cities::hurry_price>(ctx, city, 24, 0, 1);
		const int32_t cheap = direct<cities::hurry_price>(ctx, city, 24, 0, 2);
		const int32_t high = direct<cities::hurry_price>(ctx, city, 24, 0, 5);
		const int32_t one = direct<cities::hurry_price>(ctx, city, 1, 1, 2);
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
	Context& ctx = h.ctx();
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
		const City city = find_city(the_city_list(ctx), 9);
		h.require(city && city.name().get() == "Niagara Falls" && city.population().size() >= 4 &&
		          !(the_game(ctx).human_players() & (1u << city.owner())) && !(city.status() & City::civil_disorder),
		          "The saved AI city is large enough and starts out of disorder");
		const Player owner = player(ctx, city.owner());
		const Scenario scenario = the_scenario(ctx);
		const Government government = scenario.governments()[static_cast<uint32_t>(owner.government().get())];
		// The GOVT record allows all three settings (0x005e3e80).
		RuleEdits<int32_t> rules;
		rules.set(government.hurrying(), sample.method);
		int32_t order = -1;
		for (int32_t id = 0; id < scenario.unit_type_count(); ++id) {
			const biq::UnitType type = scenario.unit_types()[static_cast<uint32_t>(id)];
			if (type.population_cost() || type.defence() < 1 || type.unit_class() != biq::UnitType::land) continue;
			if (!direct<cities::can_build_unit>(ctx, city, id, true, 0, false)) continue;
			if (direct<players::unit_cost>(ctx, owner, id, false) < 2) continue;
			order = id;
			break;
		}
		h.require(order >= 0, "The city has a buildable ordinary defender");
		direct<cities::set_production>(ctx, city, City::unit, order, 0u);
		const int32_t cost = direct<cities::order_cost>(ctx, city);
		// A city's stored production can reach one shield short of the
		// order. A deal can spend the owner's last gold (0x004c2350).
		direct<cities::set_shields>(ctx, city, cost - 1);
		direct<players::set_treasury>(ctx, owner, sample.treasury);
		if (sample.disorder) {
			direct<cities::change_moods>(ctx, city, city.population().size().get(),
			                             int32_t{Citizen::happy}, int32_t{Citizen::unhappy});
			direct<cities::disorder>(ctx, city);
			h.require((city.status() & City::civil_disorder) != 0, "The city enters civil disorder");
		}
		const int32_t population = city.population().size(), penalty = city.rush_unhappy_turns();
		h.set_game_rng(0x7fedcba9);
		h.set_crt_rng(0x7fedcba9);
		// The AI city-turn path uses the same check and payment as
		// city_hurry (0x004b6010), with no screen-player confirmation.
		const bool allowed = direct<cities::can_hurry>(ctx, city, 0);
		direct<cities::hurry>(ctx, city, 0);
		h.check(sample.name, Record().add("eligible", allowed).add("shields_left", cost - city.shields())
		        .add("gold_spent", sample.treasury - (owner.gold_key() + owner.gold_rest()))
		        .add("citizens_spent", population - city.population().size())
		        .add("unhappy_turns", city.rush_unhappy_turns() - penalty)
		        .hex("rng", h.game_rng()).hex("crt_rng", h.crt_rng()));
	}
}

void test_culture_flip(Harness& h) {
	Context& ctx = h.ctx();
	struct Attempt {
		const char* name;
		uint32_t seed;
		int32_t grace;
	};
	for (const Attempt& attempt : {Attempt{"protected_after_capture", 0, 1},
	                               Attempt{"roll_misses", 0x10000, 0}, Attempt{"roll_transfers", 0, 0}}) {
		h.load_save("saves/rome_city_fate.SAV");
		const IdList cities = the_city_list(ctx);
		City city = City::none(ctx);
		for (int32_t id = 0; id <= cities.last(); ++id) {
			const City candidate = find_city(cities, id);
			if (candidate && candidate.name().get() == "Antium") {
				city = candidate;
				break;
			}
		}
		h.require(city && city.owner() > 1 && city.flip_grace() == 0,
		          "The saved Antium has lost its conversion grace");
		const int32_t owner = city.owner();
		for (uint32_t id = 2; id < Player::count; ++id) {
			if (id != static_cast<uint32_t>(owner) && (the_game(ctx).player_bits() & (1u << id))) {
				the_main_screen(ctx).screen_player() = static_cast<int32_t>(id);
				break;
			}
		}
		h.require(the_main_screen(ctx).screen_player() != 1 && the_main_screen(ctx).screen_player() != owner,
		          "The visible player is neither party to Antium's conversion");
		// A city taken by force receives one protected turn (0x00563410).
		// Antium's Roman citizens give Rome a claim after grace expires.
		direct<cities::set_flip_grace>(ctx, city, attempt.grace);
		h.set_game_rng(attempt.seed);
		const bool converted = direct<cities::culture_flip>(ctx, city);
		h.check(attempt.name, Record().add("converted", converted).add("owner", city.owner().get())
		        .add("grace", city.flip_grace().get()).hex("rng", h.game_rng()));
	}
}

void test_production_completion(Harness& h) {
	Context& ctx = h.ctx();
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
		const City city = find_city(the_city_list(ctx), 2);
		h.require(static_cast<bool>(city), "The saved rival city is present");
		const Player owner = player(ctx, city.owner());
		const Scenario scenario = the_scenario(ctx);
		const int32_t rate = city.yields()[City::shields_net];
		int32_t order = -1;
		if (example.kind == City::unit) {
			for (int32_t id = 0; id < scenario.unit_type_count(); ++id) {
				const biq::UnitType type = scenario.unit_types()[static_cast<uint32_t>(id)];
				if (type.population_cost() || type.defence() < 1 || type.unit_class() != biq::UnitType::land) continue;
				if (!direct<cities::can_build_unit>(ctx, city, id, true, 0, false)) continue;
				if (direct<players::unit_cost>(ctx, owner, id, false) <= rate) continue;
				order = id;
				break;
			}
		} else {
			for (int32_t id = 0; id < scenario.building_count(); ++id) {
				const biq::Building building = scenario.buildings()[static_cast<uint32_t>(id)];
				if (building.characteristics() & (biq::Building::wonder | biq::Building::small_wonder)) continue;
				if (building.spaceship_part() >= 0 || direct<cities::has_improvement>(ctx, city, id, true)) continue;
				if (!direct<cities::can_build_improvement>(ctx, city, id, 1u)) continue;
				order = id;
				break;
			}
		}
		h.require(order >= 0, std::string("Buildable order for ") + example.name);
		direct<cities::set_production>(ctx, city, example.kind, order, 0u);
		const int32_t cost = direct<cities::order_cost>(ctx, city);
		h.require(rate > 0 && cost > rate, "A single turn's shields leave the order in progress");
		// city_do_production adds net shields before attempting to finish
		// the current order (0x004b9950). Start one turn short or empty.
		direct<cities::set_shields>(ctx, city, example.finish ? cost - rate : 0);
		const bool unit = example.kind == City::unit;
		const int32_t before = unit ? owner.unit_type_counts()[static_cast<uint32_t>(order)].get() : 0;
		h.set_game_rng(seed);
		h.set_crt_rng(seed);
		direct<cities::do_production>(ctx, city);
		const int32_t completed = unit ? owner.unit_type_counts()[static_cast<uint32_t>(order)].get() - before
		                               : direct<cities::has_improvement>(ctx, city, order, true);
		h.check(example.name, Record().add("order", order).add("rate", rate).add("cost", cost).add("completed", completed)
		        .add("shields", city.shields().get()).add("next_type", city.order().type().get())
		        .add("next_order", city.order().id().get()).hex("rng", h.game_rng()).hex("crt_rng", h.crt_rng()));
	}
}

void test_colony_orders(Harness& h) {
	Context& ctx = h.ctx();
	constexpr int32_t from_x = 51, from_y = 51, to_x = 50, to_y = 50;
	for (const bool blocked : {false, true}) {
		h.load_save("saves/rome_worker_jobs.SAV");
		const Map map = the_map(ctx);
		const Player rome = player(ctx, 1);
		const Tile target = direct<map::tile_at>(ctx, to_x, to_y);
		const IdList units = the_unit_list(ctx);
		Unit builder = Unit::none(ctx);
		for (int32_t id = 0; id <= units.last(); ++id) {
			const Unit unit = find_unit(units, id);
			if (!unit || unit.owner() != rome.id() || unit.x() != to_x || unit.y() != to_y) continue;
			if (the_scenario(ctx).unit_types()[unit.type().get()].name().get() != "Worker") continue;
			builder = unit;
			break;
		}
		h.require(builder && direct<map::colony_blocked>(ctx, map, to_x, to_y, rome.id()) == 0,
		          "Rome has a worker on a legal colony site");
		// The debug unit creator uses this spawn (0x004e6cb0).
		const Unit worker = direct<players::spawn_unit>(ctx, rome, builder.type(), from_x, from_y, -1, -1, 0, 0, -1);
		h.require(static_cast<bool>(worker), "Another worker starts next to the resource");
		// The main screen sets a colony route to another tile (0x004e3100).
		direct<ui::main_screen_unit_target>(ctx, the_main_screen(ctx), worker, to_x, to_y, int32_t{Unit::colony});
		h.require(worker.state() == Unit::colony, "The second worker has the colony route order");
		if (blocked) direct<units::build_colony>(ctx, builder);
		h.set_game_rng(seed);
		h.set_crt_rng(seed);
		direct<units::colony_turn>(ctx, worker);
		h.check(blocked ? "target_colonized_first" : "route_to_open_site", Record()
		        .add("from_x", from_x).add("from_y", from_y).add("to_x", to_x).add("to_y", to_y)
		        .add("x", worker.x().get()).add("y", worker.y().get()).add("state", worker.state().get())
		        .add("job", worker.job().get()).add("colony", direct<tile::has_colony>(ctx, target))
		        .hex("rng", h.game_rng()).hex("crt_rng", h.crt_rng()));
	}
}

void test_recycling_sale(Harness& h) {
	Context& ctx = h.ctx();
	for (const bool nearly_complete : {false, true}) {
		h.load_save("saves/rome_multiplayer.SAV");
		const City city = direct<map::city_at>(ctx, 50, 58);
		h.require(city && city.name().get() == "Veii" && city.order().type() == City::unit,
		          "Veii is producing a unit");
		const Scenario scenario = the_scenario(ctx);
		int32_t temple = -1;
		for (int32_t id = 0; id < scenario.building_count(); ++id) {
			if (scenario.buildings()[id].name().get() == "Temple") {
				temple = id;
				break;
			}
		}
		h.require(temple >= 0 && direct<cities::has_unprotected_improvement>(ctx, city, temple),
		          "Veii's Temple can be sold");
		const int32_t order_cost = direct<cities::order_cost>(ctx, city);
		const int32_t sale_shields = direct<cities::improvement_shields>(ctx, city, temple);
		h.require(sale_shields > 1 && order_cost > sale_shields, "The sale adds shields to this order");
		const Player owner = player(ctx, city.owner());
		const int32_t before_gold = owner.gold_key() + owner.gold_rest();
		const uint32_t before_status = city.status();
		// The original sale adds production up to the current order's
		// cost and marks the sale when it adds shields (0x004b3400).
		const int32_t before_shields = nearly_complete ? order_cost - 1 : 0;
		direct<cities::set_shields>(ctx, city, before_shields);
		h.set_game_rng(seed);
		direct<cities::sell_improvement>(ctx, city, temple, 1u);
		h.check(nearly_complete ? "caps_sale_at_order_cost" : "recycles_into_current_order", Record()
		        .add("order_cost", order_cost).add("sale_shields", sale_shields)
		        .add("before_shields", before_shields).add("after_shields", city.shields().get())
		        .add("gold_gain", owner.gold_key() + owner.gold_rest() - before_gold)
		        .hex("before_status", before_status).hex("after_status", city.status().get())
		        .add("temple_remaining", direct<cities::has_improvement>(ctx, city, temple, false)).hex("rng", h.game_rng()));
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
	Context& ctx = h.ctx();
	h.load_save("saves/rome_golden_ages.SAV");
	const Game game = the_game(ctx);
	const Scenario scenario = the_scenario(ctx);
	const IdList cities = the_city_list(ctx);
	const Player romans = player(ctx, the_main_screen(ctx).screen_player());
	const City rome = find_city(cities, romans.capital());
	const Player americans = player(ctx, 5);
	const City washington = find_city(cities, americans.capital());
	h.require(rome && rome.name().get() == "Rome" &&
	          washington && washington.name().get() == "Washington" && americans.golden_age_end() == -1,
	          "The saved Americans have never had a golden age");

	const auto wonder_id = [&](std::string_view name) {
		for (int32_t b = 0; b < scenario.building_count(); ++b) {
			const biq::Building building = scenario.buildings()[b];
			if ((building.characteristics() & biq::Building::wonder) && building.name().get() == name) return b;
		}
		return -1;
	};
	const int32_t colossus = wonder_id("The Colossus");
	const int32_t pyramids = wonder_id("The Pyramids");
	const int32_t lighthouse = wonder_id("The Great Lighthouse");
	h.require(colossus >= 0 && pyramids >= 0 && lighthouse >= 0 &&
	          direct<game::wonder_city>(ctx, game, colossus) == rome.id() &&
	          direct<game::wonder_city>(ctx, game, pyramids) == -1 &&
	          direct<game::wonder_city>(ctx, game, lighthouse) == -1,
	          "Rome owns the Colossus, and both American wonders are unbuilt");

	h.set_game_rng(0x13579bdf);
	h.set_crt_rng(0x13579bdf);
	// The debug city screen adds a wonder quietly at 0x0041fd06.
	// The add checks the builder's age at 0x004ad607.
	// 0x0055c9a0 checks ownership before counting a wonder's traits.
	direct<cities::add_or_remove_improvement>(ctx, washington, pyramids, 1u, 1u);
	h.check("rival_wonder_does_not_complete_traits", Record()
	        .add("american_wonder", scenario.buildings()[pyramids].name().get())
	        .add("age_ends", americans.golden_age_end().get()).hex("rng", h.game_rng()).hex("crt_rng", h.crt_rng()));

	direct<cities::add_or_remove_improvement>(ctx, washington, lighthouse, 1u, 1u);
	h.check("owned_wonders_complete_traits", Record()
	        .add("american_wonder", scenario.buildings()[lighthouse].name().get())
	        .add("turn", game.turn().get()).add("age_ends", americans.golden_age_end().get())
	        .hex("rng", h.game_rng()).hex("crt_rng", h.crt_rng()));

	// 0x0055c9a0 returns before appending another golden-age replay event
	// if the player has already begun an age.
	const Replay replay = the_replay(ctx);
	const int32_t replay_size = direct<replay::size>(ctx, replay);
	direct<players::wonder_golden_age>(ctx, americans);
	h.check("active_age_keeps_its_end", Record()
	        .add("age_ends", americans.golden_age_end().get())
	        .add("replay_unchanged", direct<replay::size>(ctx, replay) == replay_size)
	        .hex("rng", h.game_rng()).hex("crt_rng", h.crt_rng()));
}

CIV3_RULE_TEST("city", "player_wonder_golden_age", "0x0055c9a0", test_wonder_golden_age);

} // namespace
