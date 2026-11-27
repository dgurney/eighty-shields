#include "civ3/test/rules/harness.h"

#include "civ3/crt/runtime.h"
#include "civ3/engine/file_dialog.h"
#include "civ3/game/biq/scenario_file.h"
#include "civ3/game/biq/terrain.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/biq/worker_job.h"
#include "civ3/game/game.h"
#include "civ3/game/map.h"
#include "civ3/game/map_generation.h"
#include "civ3/game/map_queries.h"
#include "civ3/game/player.h"
#include "civ3/game/random.h"
#include "civ3/game/save.h"
#include "civ3/game/scenario.h"
#include "civ3/game/scenario_load.h"
#include "civ3/game/score.h"
#include "civ3/game/tile.h"
#include "civ3/game/unit.h"
#include "civ3/net/screen_views.h"
#include "civ3/ui/civilopedia_records.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/scroll_bar.h"
#include "civ3/ui/victory_status.h"

#include <bit>
#include <string>
#include <string_view>
#include <vector>

namespace {

using namespace civ3;
using namespace civ3::rule_test;

template <size_t N>
uint32_t nonzero_bytes(const Text<N>& text) {
	uint32_t result = 0;
	for (uint32_t i = 0; i < N; ++i) {
		if (text.bytes()[i].get()) ++result;
	}
	return result;
}

void test_write_reset_version(Harness& h) {
	Context& ctx = h.ctx();
	h.load_save("saves/rome_multiplayer.SAV");
	const Scenario scenario = the_scenario(ctx);
	const BiqVersion previous = scenario.version();
	// The VER# reader (0x005e8180) accepts the full fixed-width fields.
	// Reset a ruleset that used the last character of each C string before
	// writing a new VER#. The original writer (0x005e8080) copies both
	// complete fields, including the bytes cleared by setup (0x005940f0).
	previous.title() = std::string(previous.title().count - 1, 'T');
	previous.description() = std::string(previous.description().count - 1, 'D');
	direct<scenario::set_up>(ctx, scenario);

	const ScratchString path(ctx, R"(C:\Civ3\Conquests\rule-version.biq)");
	const ScratchString mode(ctx, "w+b");
	const gaddr<CrtFile> file = direct<crt::fopen>(ctx, path.ptr(), mode.ptr());
	h.require(file != 0, "The test overlay accepts a scenario version file");
	const int32_t written = direct<biq::write_version>(ctx, scenario.version(), file);
	const int32_t rewound = direct<crt::fseek>(ctx, file, 0, 0);
	const ScratchView<BiqVersion> saved(ctx);
	direct<biq::read_version>(ctx, saved.view(), file);
	const int32_t closed = direct<crt::fclose>(ctx, file);
	h.require(written == 0 && rewound == 0 && closed == 0, "The version record was written and read");
	h.check("writes-cleared-title-and-description", Record()
		.add("major", saved->major().get()).add("minor", saved->minor().get())
		.add("title_nonzero", nonzero_bytes(saved->title()))
		.add("description_nonzero", nonzero_bytes(saved->description())));
}

CIV3_RULE_TEST("scenario", "scenario_set_up", "0x005940f0", test_write_reset_version);

void test_legacy_terrains(Harness& h) {
	Context& ctx = h.ctx();
	h.load_save("saves/rome_multiplayer.SAV");
	const Scenario scenario = the_scenario(ctx);
	// Both files ship with Civ3 Complete and have twelve TERR records.
	// Request just the rules, as the default rules loader (0x0059b200)
	// does. The TERR reader (0x00596490) supplies the later fields.
	const ScratchString mask(ctx, sizeof(ScenarioLayout::sections_loaded));
	deref(ctx, mask.mut_ptr().as<uint32_t>()) = UINT32_MAX;
	struct RulesFile {
		const char* name;
		const char* path;
	};
	constexpr RulesFile files[] = {
		{"civ3", R"(C:\Civ3\civ3mod.bic)"},
		{"ptw", R"(C:\Civ3\civ3PTW\civ3X.bix)"},
	};
	using biq::Terrain;
	constexpr uint32_t indices[] = {
		Terrain::desert, Terrain::flood_plain, Terrain::jungle,
		Terrain::marsh, Terrain::volcano, Terrain::coast, Terrain::ocean,
	};
	for (const RulesFile& file : files) {
		const ScratchString path(ctx, file.path);
		h.require(direct<scenario::reload>(ctx, scenario, path.ptr(), mask.ptr().as<const uint32_t>()) == 0,
		          "The original rules file can be read");
		const BiqVersion version = scenario.version();
		h.require(scenario.terrain_count() == Terrain::count && scenario.old_format(),
		          "Twelve legacy records expand to fourteen");
		for (const uint32_t index : indices) {
			const Terrain terrain = scenario.terrains()[index];
			h.check(std::string(file.name) + "_" + std::to_string(index), Record()
			        .add("major", version.major().get()).add("minor", version.minor().get())
			        .add("resources", terrain.resource_count().get())
			        .add("has_resource_mask", direct<biq::terrain::has_resource_bits>(ctx, terrain))
			        .add("causes_disease", direct<biq::terrain::causes_disease>(ctx, terrain))
			        .add("disease_strength", direct<biq::terrain::disease_strength>(ctx, terrain))
			        .add("disease_cured", direct<biq::terrain::disease_cured>(ctx, terrain))
			        .add("impassable", terrain.impassable().get())
			        .add("wheeled_impassable", terrain.impassable_by_wheeled().get())
			        .add("landmark", terrain.landmark_enabled().get())
			        .add("landmark_matches_name", terrain.landmark_name().get() == terrain.name().get())
			        .add("landmark_food", terrain.landmark_food().get())
			        .add("landmark_movement", terrain.landmark_movement_cost().get())
			        .add("landmark_defence", terrain.landmark_defence_bonus().get()));
		}
	}
}

CIV3_RULE_TEST("scenario", "terrains_read", "0x00596490", test_legacy_terrains);

void test_legacy_unit_actions(Harness& h) {
	Context& ctx = h.ctx();
	h.load_save("saves/rome_multiplayer.SAV");
	const Scenario scenario = the_scenario(ctx);
	// load_sequence passes this five-word mask when it reloads just the rules.
	const decltype(ScenarioLayout::sections_loaded) sections = {UINT32_MAX};
	const ScratchString file(ctx, R"(C:\Civ3\civ3mod.bic)");
	// The PRTO reader calls the original action translation at
	// 0x00595d2b for the orders and air missions of formats before 10.0.
	h.require(direct<scenario::reload>(ctx, scenario, file.ptr(), pointer_from_host<const uint32_t>(ctx, sections)) == 0,
	          "The installed Civ3 rules load");
	h.require(scenario.version().major() < 10, "The rules use the old action words");
	for (const std::string_view name : {"Settler", "Worker", "Fighter"}) {
		int32_t index = 0;
		while (index < scenario.unit_type_count() && scenario.unit_types()[index].name().get() != name) ++index;
		h.require(index < scenario.unit_type_count(), "The original rule table has the required unit");
		const biq::UnitType type = scenario.unit_types()[index];
		h.check(name, Record().hex("orders", type.actions()[biq::UnitType::orders])
		        .hex("special", type.actions()[biq::UnitType::special_actions])
		        .hex("worker", type.actions()[biq::UnitType::worker_actions])
		        .hex("air", type.actions()[biq::UnitType::air_missions])
		        .hex("mixed", type.actions()[biq::UnitType::actions_mix])
		        .hex("old_orders", type.old_orders()).hex("old_air", type.old_air_missions()));
	}
}

CIV3_RULE_TEST("scenario", "unit_type_upgrade_actions", "0x005e5ab0", test_legacy_unit_actions);

void test_weekly_calendar(Harness& h) {
	Context& ctx = h.ctx();
	h.load_save("saves/rome_multiplayer.SAV");
	const biq::GameSetup setup = the_scenario(ctx).game_setup();
	// The original GAME reader accepts a time unit, starting date and
	// seven pairs of turn counts and intervals (0x005e26e0). Use the
	// Weeks unit and start in the last week of 1939.
	RuleEdits<int32_t> rules;
	rules.set(setup.base_time_unit(), Date::weeks);
	rules.set(setup.start_year(), 1939);
	rules.set(setup.start_week(), 52);
	constexpr int32_t turns[] = {1, 2, 1, 1, 1, 1, 1};
	constexpr int32_t weeks[] = {1, 3, 2, 2, 2, 2, 2};
	for (uint32_t part = 0; part < setup.turns_per_timescale_part().count; ++part) {
		rules.set(setup.turns_per_timescale_part()[part], turns[part]);
		rules.set(setup.time_units_per_turn()[part], weeks[part]);
	}
	struct Sample {
		const char* name;
		uint32_t turn;
	};
	// The current-date formatter calls 0x005df080 at 0x005df67b.
	// At the end of the seventh interval, 0x005df030 continues at
	// one week per turn.
	for (const Sample& sample : {Sample{"last_week_of_year", 0}, Sample{"rollover", 1},
	                             Sample{"within_second_interval", 2}, Sample{"end_of_schedule", 8},
	                             Sample{"after_schedule", 9}}) {
		const ScratchView<Date> date(ctx);
		direct<civ3::date::construct>(ctx, date.view());
		const uint32_t week_number = direct<civ3::date::set_turn_weeks>(ctx, date.view(), sample.turn);
		h.check(sample.name, Record().add("turn", sample.turn).add("year", date->year().get())
		        .add("week", date->week().get()).add("week_number", week_number));
	}
}

CIV3_RULE_TEST("scenario", "date_set_turn_weeks", "0x005df080", test_weekly_calendar);

void test_failed_load(Harness& h) {
	Context& ctx = h.ctx();
	struct Sample {
		const char* name;
		const char* path;
		save::Load outcome;
	};
	for (const Sample& sample : {
	         Sample{"missing_file", R"(Saves\RuleTest\rule-test-missing.SAV)", save::cannot_open},
	         Sample{"wrong_magic", R"(Saves\RuleTest\rule-test-bad-magic.SAV)", save::bad_magic},
	     }) {
		h.load_save("saves/rome_multiplayer.SAV");
		const Scenario scenario = the_scenario(ctx);
		const int32_t tiles = the_map(ctx).tile_count();
		h.require(scenario.loaded() && tiles > 0, "Rome begins with its loaded scenario and map");
		const ScratchString path(ctx, sample.path);
		if (sample.outcome == save::bad_magic) {
			// A non-save selected with a .SAV extension reaches
			// the original magic check at 0x005921b9.
			constexpr std::string_view contents = "This file has a save extension and contains no game data.\n";
			const ScratchString body(ctx, contents), mode(ctx, "wb");
			const gaddr<CrtFile> file = direct<crt::fopen>(ctx, path.ptr(), mode.ptr());
			h.require(file != 0, "The test overlay accepts the non-save fixture");
			const uint32_t written = direct<crt::fwrite>(ctx, body.ptr(), 1u,
			                                           static_cast<uint32_t>(contents.size()), file);
			const int32_t closed = direct<crt::fclose>(ctx, file);
			h.require(written == contents.size() && closed == 0, "The non-save fixture was written");
		}
		const int32_t result = direct<save::load_game>(ctx, path.ptr());
		h.require(result == sample.outcome, "The original loader reaches the intended failure");
		const bool loaded_after_read = scenario.loaded() != 0;
		// The original dialog clears the loaded flag at 0x005932d9
		// when the read fails, before showing the error.
		direct<save::scenario_clear_loaded>(ctx, scenario);
		h.check(sample.name, Record().add("load_result", result)
		        .add("loaded_before_recovery", loaded_after_read).add("loaded_after_recovery", scenario.loaded() != 0)
		        .add("map_unchanged", the_map(ctx).tile_count() == tiles));
	}
}

CIV3_RULE_TEST("scenario", "scenario_clear_loaded", "0x0059a260", test_failed_load);

void test_ranking_scroll(Harness& h) {
	Context& ctx = h.ctx();
	h.load_save("saves/middle_ages_histograph.SAV");
	const VictoryStatus screen = net::screens::victory_status(ctx);
	const History history = the_history(ctx);
	const int32_t listed = std::popcount(history.players().get() & ~1u);
	h.require(listed == 18, "The saved game has eighteen ranked civilizations");
	// The original show sets this on retirement before it lays out all
	// ranked civilizations (0x00545eb0 and 0x005426c0).
	screen.game_over() = 1;
	direct<ui::victory_status_set_up>(ctx, screen, false);
	h.require(history.first() && history.last(), "The saved game has a history range");
	screen.range_from() = history.first()->turn();
	screen.range_to() = history.last()->turn();
	direct<ui::window_open>(ctx, screen.form().window(), 0u);
	const ScrollBar bar = screen.scroll_bar();
	const Window window = bar.as<Window>();
	h.require(bar.minimum() == 0 && bar.maximum() == listed - VictoryStatus::ranking_rows,
	          "The scroll range fits the rows beyond the first screen");
	const auto wheel = [&](int32_t ticks) {
		direct<ui::victory_status_wheel>(ctx, screen, ticks, 700, 250);
	};
	const auto record = [&] {
		return Record().add("rows", listed).add("top", screen.scroll().get())
		       .add("thumb", bar.position().get()).add("maximum", bar.maximum().get());
	};
	h.require(!direct<engine::window_shown>(ctx, window), "The default status page hides the scrollbar");
	wheel(-120);
	h.check("victory_status_wheel", "0x005432d0", "hidden_bar_ignores_wheel", record());

	// On the ranking page the original draw opens the bar (0x00545950).
	direct<ui::victory_status_key_down>(ctx, screen, 's', 0x53);
	direct<ui::victory_status_draw>(ctx, screen);
	h.require(direct<engine::window_shown>(ctx, window), "The ranking scrollbar is shown");
	// The original mouse drag moves the thumb before notifying the screen.
	direct<ui::scroll_bar_set_position>(ctx, bar, 1);
	direct<ui::victory_status_scroll_dragged>(ctx, screen, 0, 1);
	h.check("drag_sets_first_visible_row", record());
	wheel(-120);
	h.check("victory_status_wheel", "0x005432d0", "wheel_down_one_row", record());
	wheel(-120);
	h.check("victory_status_wheel", "0x005432d0", "wheel_stops_at_bottom", record());
	wheel(120);
	h.check("victory_status_wheel", "0x005432d0", "wheel_up_one_row", record());
	wheel(0);
	h.check("victory_status_wheel", "0x005432d0", "zero_delta_keeps_position", record());
	wheel(120);
	wheel(120);
	h.check("victory_status_wheel", "0x005432d0", "wheel_stops_at_top", record());
	screen.form().window().close(ctx);
}

CIV3_RULE_TEST("scenario", "victory_status_scroll_dragged", "0x005432b0", test_ranking_scroll);

void test_file_dialog_cancel(Harness& h) {
	Context& ctx = h.ctx();
	h.load_save("saves/xerxes_espionage.SAV");
	const ScratchString path(ctx, R"(saves\Rule Dialog.SAV)");
	const ScratchString pattern(ctx, "*.SAV");
	const ScratchString extension(ctx, "SAV");
	const ScratchString description(ctx, "Save Files");
	// The original save and load callers construct a local before
	// setting the name, extension and filter (0x005923a9, 0x00592dba).
	// Both callers leave their output unchanged on cancellation.
	const auto check = [&](const char* function, const char* address, auto choose) {
		const ScratchView<FileDialog> storage(ctx);
		const FileDialog dialog = direct<file_dialog::construct>(ctx, storage.view());
		h.require(direct<file_dialog::set_title>(ctx, dialog, path.ptr()) == 0 &&
		          direct<file_dialog::set_extension>(ctx, dialog, extension.ptr()) == 0 &&
		          direct<file_dialog::add_filter>(ctx, dialog, pattern.ptr(), description.ptr()) == 0,
		          "The game prepares the SAV file filter and starting name");
		const gaddr<char> result = choose(dialog);
		h.check(function, address, "cancelled", Record().add("cancelled", result == 0)
		        .add("same_title", dialog.title().get() == path.str())
		        .add("same_extension", dialog.extension().get() == "SAV")
		        .add("same_filter", dialog.filter().get() == "Save Files"));
		direct<file_dialog::destruct>(ctx, dialog);
	};
	check("file_dialog_save", "0x0062e250", [&](FileDialog dialog) {
		return direct<file_dialog::save>(ctx, dialog, false, 1u);
	});
	check("file_dialog_open", "0x0062e360", [&](FileDialog dialog) {
		return direct<file_dialog::open>(ctx, dialog, false, 1u);
	});
}

CIV3_RULE_TEST("scenario", "file_dialog_save", "0x0062e250", test_file_dialog_cancel);

void test_continent_order(Harness& h) {
	Context& ctx = h.ctx();
	struct Fixture {
		const char* name;
		const char* file;
	};
	for (const Fixture& fixture : {
		Fixture{"iroquois", "saves/iroquois_growth_limit.SAV"},
		Fixture{"pacific", "saves/pacific_victory_points.SAV"},
	}) {
		h.load_save(fixture.file);
		const Map map = the_map(ctx);
		// The original map generator (0x005eb7d0) discovers landmasses
		// from terrain, then 0x005d8ea0 and 0x005ebc40 sort their IDs.
		// Each landmass's first tile identifies it even when two records
		// have the same kind and size and compare equal at 0x005ebd20.
		h.set_game_rng(0x13579bdf);
		h.set_crt_rng(0x13579bdf);
		direct<map::find_landmasses>(ctx, map);
		const int32_t count = map.continent_count(ctx);
		h.require(count > 0 && count <= map.tile_count(), "The discovered landmasses have valid IDs");
		std::vector<int32_t> first_tile(static_cast<size_t>(count), -1);
		for (int32_t index = 0; index < map.tile_count(); ++index) {
			const Tile tile = map.tile_unchecked(ctx, index);
			const int32_t number = tile.get_landmass(ctx);
			h.require(number >= 0 && number < count, "The tile belongs to a discovered landmass");
			if (first_tile[number] == -1) first_tile[number] = index;
		}
		std::string first;
		for (const int32_t index : first_tile) {
			if (!first.empty()) first += ',';
			first += std::to_string(index);
		}
		h.check(fixture.name, Record().add("count", count).add("largest_sea", map.largest_sea().get())
		        .add("first_tiles", first).hex("rng", h.game_rng()).hex("crt_rng", h.crt_rng()));
	}
}

CIV3_RULE_TEST("scenario", "map_find_landmasses", "0x005eb7d0", test_continent_order);

void test_civilopedia_terrain_defence(Harness& h) {
	Context& ctx = h.ctx();
	h.load_save("saves/rome_multiplayer.SAV");
	const Scenario scenario = the_scenario(ctx);
	const biq::Terrain grassland = scenario.terrains()[biq::Terrain::grassland];
	RuleEdits<int32_t> rules;
	struct Case {
		const char* name;
		int32_t defence;
	};
	constexpr Case cases[] = {
		{"below_minus_one_hundred", -101},
		{"negative_defence", -25},
		{"ordinary_defence", 10},
		{"above_one_thousand", 1001},
	};
	for (const Case& sample : cases) {
		// TERR's reader (0x005e9300) accepts the signed defence
		// bonus. The original shield-grassland Civilopedia entry
		// clamps it to -100..1000 at 0x004d2b31.
		rules.set(grassland.defence_bonus(), sample.defence);
		const ScratchView<CivilopediaMadeEntry> storage(ctx);
		const CivilopediaMadeEntry entry = direct<ui::civilopedia_terrain_construct>(
		    ctx, storage.view(), scenario.terrain_count() + 1, 1);
		const biq::Terrain shown(ctx, entry.record_at().get().as<biq::Terrain>());
		h.require(shown && entry.entry().key().get() == "TERR_Grassland_with_Shield",
		          "The original constructed the shield-grassland description");
		h.check(sample.name, Record().add("defence", shown.defence_bonus().get())
		        .add("shields", shown.shields().get()).add("movement", shown.movement_cost().get()));
		direct<ui::civilopedia_terrain_destruct>(ctx, entry);
	}
}

CIV3_RULE_TEST("scenario", "civilopedia_terrain_construct", "0x004d2800", test_civilopedia_terrain_defence);

void test_random_draw(Harness& h) {
	Context& ctx = h.ctx();
	h.load_save("saves/persia_before_first_city.SAV");
	const uint32_t tiles = the_map(ctx).tile_count();
	h.require(tiles == 5000, "Persia's map has 5000 tiles");
	// Grassland placement seeds its local generator from the map seed
	// (0x005f2095) and draws against the tile count on the first shuffle
	// step (0x005f20e8). The map seed 0x7fadadd5 gives a product just
	// below 4431, which a float would round up before truncation.
	const ScratchView<Random> map_rng(ctx);
	map_rng->state() = 0x7fadadd5u + 0x8cf78;
	const int32_t shuffle = direct<random::draw>(ctx, map_rng.view(), tiles);
	h.check("map_shuffle_precision", Record().add("limit", tiles).add("draw", shuffle)
	        .hex("rng", map_rng->state().get()));

	// The GOOD reader (0x005e3860) accepts a four-byte disappearance
	// probability. Resource upkeep passes the whole field when nonzero
	// (0x004f4e31), but the draw masks it to one word (0x0060bab9).
	constexpr uint32_t limit = 0x10001;
	// WinMain starts the game generator from an unrestricted tick count
	// (0x0056c1f2). This state advances to one with nonzero draw bits.
	h.set_game_rng(0x55f4a683);
	const int32_t upkeep = direct<random::draw>(ctx, the_game(ctx).random(), limit);
	h.check("resource_upkeep_low_word", Record().add("limit", limit).add("draw", upkeep)
	        .hex("rng", h.game_rng()));
}

CIV3_RULE_TEST("scenario", "random_int", "0x0060bab0", test_random_draw);

void test_map_coordinates(Harness& h) {
	Context& ctx = h.ctx();
	h.load_save("saves/persia_before_first_city.SAV");
	const Map map = the_map(ctx);
	const int32_t width = map.width(), height = map.height(), count = map.tile_count();
	h.require(width == 100 && height == 100 && count == 5000, "The saved map has a hundred rows of fifty tiles");
	const Tile first = *map.tiles()[0], last = *map.tiles()[count - 1];
	h.require(first && last && first != last, "The saved first and last tiles are distinct");
	// A legal tile index starts at zero. The original accessor
	// (0x005d16a0) returns the shared dummy for an out-of-range index.
	const Tile dummy = dummy_tile(ctx);
	h.check("first_and_last_indices", Record()
	        .add("first_matches", direct<map::tile>(ctx, map, 0) == first)
	        .add("last_matches", direct<map::tile>(ctx, map, count - 1) == last)
	        .add("next_is_dummy", direct<map::tile>(ctx, map, count) == dummy));
	// The original steps by half the screen x and half the map's
	// width for each row (0x00437a70). Choose coordinates whose
	// corresponding array slots differ if either halving is skipped.
	h.check("tile_at", "0x00437a70", "adjacent_tiles_and_next_row", Record()
	        .add("second_tile", direct<map::tile_at>(ctx, 2, 0) == *map.tiles()[1])
	        .add("next_row", direct<map::tile_at>(ctx, 1, 1) == *map.tiles()[width / 2])
	        .add("last_tile", direct<map::tile_at>(ctx, width - 1, height - 1) == last));
	// Neighbour searches such as 0x00442480 check the first off-map
	// coordinate when a regular search crosses a flat edge.
	h.check("map_in_bounds", "0x00426bd0", "near_each_edge", Record()
	        .add("first", direct<map::in_bounds>(ctx, map, 0, 0))
	        .add("last", direct<map::in_bounds>(ctx, map, width - 1, height - 1))
	        .add("past_east", direct<map::in_bounds>(ctx, map, width, 0))
	        .add("past_south", direct<map::in_bounds>(ctx, map, 0, height))
	        .add("past_west", direct<map::in_bounds>(ctx, map, -2, 0))
	        .add("past_north", direct<map::in_bounds>(ctx, map, 0, -2)));
	// The WMAP reader (0x005d9580) accepts independent east-west and
	// north-south wrap flags. Rule searches wrap a coordinate one
	// tile beyond either end before checking bounds (0x00442480).
	const uint32_t flags_without_wrap = map.wrap_flags() & ~(Map::wraps_x | Map::wraps_y);
	RuleEdits<uint32_t> wrap;
	wrap.set(map.wrap_flags(), flags_without_wrap | Map::wraps_x);
	h.check("map_wrap_x", "0x00426c00", "east_west_seam", Record()
	        .add("west", direct<map::wrap_x>(ctx, map, -2))
	        .add("east", direct<map::wrap_x>(ctx, map, width))
	        .add("south_stays", direct<map::wrap_y>(ctx, map, height)));
	map.wrap_flags() = flags_without_wrap | Map::wraps_y;
	h.check("map_wrap_y", "0x00426c40", "north_south_seam", Record()
	        .add("north", direct<map::wrap_y>(ctx, map, -2))
	        .add("south", direct<map::wrap_y>(ctx, map, height))
	        .add("east_stays", direct<map::wrap_x>(ctx, map, width)));
}

CIV3_RULE_TEST("scenario", "map_tile", "0x005d16a0", test_map_coordinates);

void test_legacy_date_wrong_record(Harness& h) {
	Context& ctx = h.ctx();
	h.load_save("saves/benchmark_civ3complete.SAV");
	const Date date = the_game(ctx).date();
	h.require(date.io().size() > 0, "The loaded game has a date with a saved block");
	const int32_t year = date.year();
	// The version-one GAME reader calls the DATE slot at 0x00538cb4.
	// A corrupt save can put another record
	// there. The original passes this failure to DataIO at 0x005df7cf.
	constexpr char wrong_record[] = {'T', 'U', 'R', 'N', 4, 0, 0, 0, 0, 0, 0, 0};
	const ScratchString record(ctx, std::string_view(wrong_record, sizeof(wrong_record)));
	const uint32_t consumed = date.read_old_record(ctx, record.ptr());
	h.check("wrong_tag_keeps_date", Record().add("consumed", consumed)
	        .add("error", date.io().last_error().get()).add("year_unchanged", date.year() == year));
}

CIV3_RULE_TEST("scenario", "date_copy_record", "0x005df7a0", test_legacy_date_wrong_record);

void test_plant_forest_clears_landmark(Harness& h) {
	Context& ctx = h.ctx();
	h.load_save("saves/rome_borders_buildings.SAV");
	const Scenario scenario = the_scenario(ctx);
	const IdList units = the_unit_list(ctx);
	const Player romans = player(ctx, 1);
	constexpr uint32_t plant_forest_command = 0x20000200;
	constexpr int32_t job = biq::WorkerJob::plant_forest;
	Unit worker = Unit::none(ctx);
	for (int32_t id = 0; id <= units.last(); ++id) {
		const Unit unit = find_unit(units, id);
		if (!unit || unit.owner() != romans.id() ||
		    scenario.unit_types()[unit.type()].name().get() != "Worker") continue;
		const Tile ground = direct<map::tile_at>(ctx, unit.x(), unit.y());
		if (ground.terrain_type(ctx) == Tile::grassland &&
		    direct<units::can_perform_command>(ctx, unit, plant_forest_command) &&
		    direct<players::can_do_worker_job>(ctx, romans, job, unit.x(), unit.y(), false)) {
			worker = unit;
			break;
		}
	}
	h.require(static_cast<bool>(worker), "A saved Roman Worker can plant forest on its tile");
	const Tile tile = direct<map::tile_at>(ctx, worker.x(), worker.y());
	h.require(tile.terrain_type(ctx) == Tile::grassland && !tile.is_landmark(ctx),
	          "The Worker starts on ordinary grassland");
	// The current TILE record reads the feature word at 0x005ea1f0,
	// so a scenario can mark this same grassland as landmark terrain.
	tile.flags()[Tile::features] |= 1u << 29;
	h.require(tile.is_landmark(ctx), "The scenario's tile is landmark grassland");
	h.set_game_rng(0x13579bdf);
	h.set_crt_rng(0x13579bdf);
	// The Plant Forest command sets the job state. The state's turn
	// dispatch at 0x004677e0 calls unit_work_simple_job (0x00461470).
	direct<units::set_state>(ctx, worker, Unit::first_job + job);
	int32_t worked = 0;
	while (worker.state() != Unit::no_orders && worked < 12) {
		direct<units::start_turn>(ctx, worker);
		direct<units::carry_out_orders>(ctx, worker);
		++worked;
	}
	// The finished job clears the landmark at the original 0x00461907.
	h.require(worker.state() == Unit::no_orders && tile.terrain_type(ctx) == Tile::forest,
	          "The legal worker order finishes and creates a forest");
	h.require(!tile.is_landmark(ctx), "The completed order clears the landmark");
	h.check("planting_forest_clears_landmark", Record().add("turns", worked)
	        .add("job_complete", worker.job() == -1 && worker.state() == Unit::no_orders)
	        .add("forest", tile.terrain_type(ctx) == Tile::forest).add("landmark", tile.is_landmark(ctx) != 0)
	        .hex("rng", h.game_rng()).hex("crt_rng", h.crt_rng()));
}

CIV3_RULE_TEST("scenario", "tile_set_landmark", "0x005ea990", test_plant_forest_clears_landmark);

} // namespace
