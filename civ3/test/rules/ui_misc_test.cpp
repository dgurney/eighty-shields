#include "civ3/test/rules/harness.h"

#include "civ3/engine/native/drawing.h"
#include "civ3/engine/native/surface_drawing.h"
#include "civ3/engine/window_state.h"
#include "civ3/game/biq/leader.h"
#include "civ3/game/city.h"
#include "civ3/game/game.h"
#include "civ3/game/native/city.h"
#include "civ3/game/player.h"
#include "civ3/game/scenario.h"
#include "civ3/game/unit.h"
#include "civ3/net/screen_views.h"
#include "civ3/ui/civilopedia.h"
#include "civ3/ui/civilopedia_section.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/list_box.h"
#include "civ3/ui/main_screen.h"
#include "civ3/ui/map_renderer.h"
#include "civ3/ui/native/drop_list.h"
#include "civ3/ui/native/picker.h"
#include "civ3/ui/replay_screen.h"
#include "civ3/ui/victory_status.h"

#include <string>
#include <utility>

namespace {

using namespace civ3;
using namespace civ3::rule_test;

// A checksum of a surface's pixels in a box, every second pixel each way.
uint32_t pixels(Context& ctx, Surface surface, int32_t left, int32_t top, int32_t right, int32_t bottom) {
	uint32_t hash = 2166136261u;
	for (int32_t y = top; y < bottom; y += 2)
		for (int32_t x = left; x < right; x += 2) {
			hash ^= direct<engine::surface_get_pixel>(ctx, surface, static_cast<uint32_t>(x), static_cast<uint32_t>(y));
			hash *= 16777619u;
		}
	return hash;
}

// Where the main screen draws the tile, centred on it first.
std::pair<int32_t, int32_t> tile_point(Context& ctx, int32_t x, int32_t y) {
	const MainScreen screen = the_main_screen(ctx);
	const Scratch<int32_t> sx(ctx), sy(ctx);
	direct<ui::main_screen_tile_to_point>(ctx, screen, x, y, sx.ptr(), sy.ptr());
	return {sx.get(), sy.get()};
}

void test_debug_mode(Harness& h) {
	Context& ctx = h.ctx();
	h.load_save("saves/benchmark_civ3complete.SAV");
	const MainScreen screen = the_main_screen(ctx);
	const Game game = the_game(ctx);
	const int32_t me = screen.screen_player();
	const auto civ = [&] { return the_scenario(ctx).civilizations()[static_cast<uint32_t>(player(ctx, static_cast<uint32_t>(me)).race().get())]; };
	direct<ui::main_screen_debug_start>(ctx, screen);
	h.check("main_screen_debug_start", "0x004e3210", "single_player", Record().hex("debug_bits", game.debug_bits().get())
	        .add("score", static_cast<int32_t>(player(ctx, static_cast<uint32_t>(me)).score().get()))
	        .add("name", std::string(civ().name().get())).add("noun", std::string(civ().noun().get())));
	const auto record = [&] {
		return Record().add("mode", screen.mode().get()).add("type", screen.debug_type().get())
		       .add("player", screen.debug_player().get()).add("experience", screen.debug_experience().get());
	};
	h.queue_input("key ESCAPE");
	direct<ui::main_screen_debug_key>(ctx, screen);
	h.check("escape", record());

	// The Player button (button 2) asks for the player (EDITORWHO), the
	// next one taken; back in the unit list, Return takes its unit.
	h.queue_input("click 373 627; wait idle; key DOWN; key RETURN; wait idle; key RETURN");
	direct<ui::main_screen_debug_key>(ctx, screen);
	h.check("main_screen_choose_player", "0x004e3370", "next_player", record());
	// The Experience button (button 3) lists the levels, the second taken.
	h.queue_input("click 508 627; wait idle; key DOWN; key RETURN; wait idle; key RETURN");
	direct<ui::main_screen_debug_key>(ctx, screen);
	h.check("experience_button", record());
	// The list's down arrow clicked twice, then held: a press and the
	// press again (the button's repeat), the list moved before the
	// first row shown is clicked and taken.
	h.queue_input("click 842 599; click 842 599; mouse down 842 599; mouse down 842 599; mouse up 842 599; wait idle; "
	        "click 300 170; key RETURN");
	direct<ui::main_screen_debug_key>(ctx, screen);
	h.check("popup_choices_slot_e4", "0x00426e30", "unit_list_scrolled", record());
	// The pointer over the caption (the frame's hit test, the popup's slot
	// 0x144), then the caption dragged 20 pixels right and down: the
	// second row is clicked where it moved to, at y 215 (the third row
	// before the drag).
	h.queue_input("move 500 115; wait idle; mouse down 500 115; move 520 135; mouse up 520 135; wait idle; "
	        "click 320 215; key RETURN");
	direct<ui::main_screen_debug_key>(ctx, screen);
	h.check("popup_hit_test", "0x00613860", "caption_dragged", record());

	// The mode's click on a tile makes the unit (perform_action's mode 12).
	const City capital(ctx, the_city_list(ctx).object(player(ctx, static_cast<uint32_t>(me)).capital()).as<City>());
	h.require(static_cast<bool>(capital), "The player has a capital");
	const IdList units = the_unit_list(ctx);
	const int32_t last = units.last();
	direct<ui::main_screen_perform_action>(ctx, screen, screen.mode().get(), capital.x().get(), capital.y().get());
	std::string made;
	for (int32_t id = 0; id <= units.last(); ++id) {
		const Unit u = find_unit(units, id);
		if (!u || u.x() != capital.x() || u.y() != capital.y()) continue;
		if (id > last || u.type() == screen.debug_type())
			made += std::to_string(id) + ":" + std::to_string(u.owner().get()) + "/" + std::to_string(u.type().get()) + "/" +
			        std::to_string(u.experience().get()) + ";";
	}
	h.check("main_screen_create_unit", "0x004e6cb0", "at_capital", record().add("last", units.last().get()).add("made", made)
	        .hex("player_bits", game.player_bits().get()).add("selected", screen.current_unit() != 0));
}

CIV3_RULE_TEST("ui_misc", "main_screen_debug_key", "0x004e3680", test_debug_mode);

// A size-1 city of the player's without a food surplus finishing a Settler
// (city_spawn_unit_if_done): the city cannot give its population, so the
// player is asked (ABANDONBASE) whether to wait, zoom to the city or
// abandon it.
void test_population_unit(Harness& h) {
	Context& ctx = h.ctx();
	const auto run = [&](const char* name, const char* steps) {
		h.load_save("saves/benchmark_civ3complete.SAV");
		const City city(ctx, the_city_list(ctx).object(268).as<City>());
		const int32_t me = the_main_screen(ctx).screen_player();
		h.require(city && city.owner() == me && city.population().size() == 1 && city.yields()[City::food_surplus] == 0,
		          "City 268 is the player's, of size 1 and no food surplus");
		const Scenario scenario = the_scenario(ctx);
		int32_t settler = -1;
		for (int32_t t = 0; t < scenario.unit_type_count() && settler == -1; ++t)
			if (scenario.unit_types()[static_cast<uint32_t>(t)].population_cost() > 0) settler = t;
		city.order().type() = City::unit;
		city.order().id() = settler;
		city.shields() = direct<cities::order_cost>(ctx, city);
		zoom_to_city(ctx) = 0;
		h.set_game_rng(0x1234);
		h.set_crt_rng(0x1234);
		const IdList units = the_unit_list(ctx);
		const int32_t x = city.x(), y = city.y();
		const auto settlers = [&] {
			int32_t n = 0;
			for (int32_t id = 0; id <= units.last(); ++id) {
				const Unit u = find_unit(units, id);
				if (u && u.x() == x && u.y() == y && u.owner() == me && u.type() == settler) ++n;
			}
			return n;
		};
		const int32_t before = settlers();
		h.queue_input(steps);
		direct<cities::spawn_unit_if_done>(ctx, city);
		const City after(ctx, the_city_list(ctx).object(268).as<City>());
		h.check("main_screen_confirm_population_unit", "0x004da120", name,
		        Record().add("settler", settler).add("cost", scenario.unit_types()[static_cast<uint32_t>(settler)].population_cost().get())
		        .add("city_kept", static_cast<bool>(after)).add("size", after ? after.population().size().get() : -1)
		        .add("shields", after ? after.shields().get() : -1).add("zoom", zoom_to_city(ctx).get())
		        .add("settlers_made", settlers() - before).hex("rng", h.game_rng()).hex("crt_rng", h.crt_rng()));
	};
	run("delay", "key RETURN");
	run("zoom", "key DOWN; key RETURN");
	run("abandon", "key DOWN; key DOWN; key RETURN");
}

CIV3_RULE_TEST("ui_misc", "main_screen_confirm_population_unit", "0x004da120", test_population_unit);

// Hotseat in a scenario whose leaders sit out first turns: perform_interturn
// (0x004f5fe1, 0x004f6004) skips the units of a human player whose LEAD
// record's skip-first-turn count is above the turn. The WWII in the Pacific
// scenario gives its second leader (player 2's) one turn; the game is a
// hotseat one with player 2 played by a person too.
void test_skip_first_turn(Harness& h) {
	Context& ctx = h.ctx();
	h.load_save("saves/pacific_kamikaze.SAV");
	const Game game = the_game(ctx);
	const MainScreen screen = the_main_screen(ctx);
	h.require(game.turn() == 0 && the_scenario(ctx).leaders()[1].skip_first_turn() == 1 && player(ctx, 2).id() == 2,
	          "Player 2's leader sits out the first turn");
	game.is_offline_mp() = 1;
	game.human_players() |= 1u << 2;
	const IdList units = the_unit_list(ctx);
	// A damaged unit that has not moved rests (status bit 1, unit_skip_turn).
	const auto record = [&](int32_t who) {
		int32_t count = 0, moved = 0, resting = 0;
		for (int32_t id = 0; id <= units.last(); ++id) {
			const Unit u = find_unit(units, id);
			if (!u || u.owner() != who) continue;
			++count;
			moved += u.moves_used();
			resting += (u.status() & 1) != 0;
		}
		return Record().add("units", count).add("moves_used", moved).add("resting", resting);
	};
	Record sits;
	for (int32_t p = 1; p <= 3; ++p)
		sits.add("sits_out" + std::to_string(p), direct<ui::main_screen_player_sits_out>(ctx, screen, p) != 0);
	h.check("main_screen_player_sits_out", "0x004dfb10", "hotseat_first_turn", sits);
	h.check("player_2_before", record(2));
	direct<ui::main_screen_skip_units>(ctx, screen, 2);
	h.check("player_2_skipped", record(2));
	h.check("player_1_untouched", record(1));
}

CIV3_RULE_TEST("ui_misc", "main_screen_skip_units", "0x004dfab0", test_skip_first_turn);

// Craters: a bombardment by a unit whose type creates them
// (unit_destroy_tile_improvements, 0x005b4dc0) marks the tile, which the
// map then draws (map_renderer_draw_pollution's craters layer, renderer
// slot 0xc4).
void test_craters(Harness& h) {
	Context& ctx = h.ctx();
	h.load_save("saves/benchmark_civ3complete.SAV");
	const MainScreen screen = the_main_screen(ctx);
	const int32_t me = screen.screen_player();
	const Scenario scenario = the_scenario(ctx);
	const IdList units = the_unit_list(ctx);
	const auto type_of = [&](Unit u) { return scenario.unit_types()[static_cast<uint32_t>(u.type().get())]; };
	// The first of the player's bombarding units beside a land tile in no
	// one's territory and without a city, which it bombards.
	Unit gun(ctx, 0);
	int32_t x = -1, y = -1;
	constexpr int32_t steps[8][2] = {{1, 1}, {2, 0}, {1, -1}, {0, -2}, {-1, -1}, {-2, 0}, {-1, 1}, {0, 2}};
	for (int32_t id = 0; id <= units.last() && !gun; ++id) {
		const Unit u = find_unit(units, id);
		if (!u || u.owner() != me || type_of(u).bombard_strength() <= 0) continue;
		for (const auto& step : steps) {
			const int32_t tx = u.x() + step[0], ty = u.y() + step[1];
			if (!direct<map::in_bounds>(ctx, the_map(ctx), tx, ty)) continue;
			const Tile t = direct<map::tile_at>(ctx, tx, ty);
			if (t.is_water(ctx) || t.get_territory(ctx) != 0 || direct<map::city_at>(ctx, tx, ty)) continue;
			gun = u, x = tx, y = ty;
			break;
		}
	}
	h.require(static_cast<bool>(gun), "A bombarding unit of the player's is beside a land tile outside any territory");
	// Where its type makes no craters in these rules, the editor's flag set.
	RuleEdits<uint8_t> edits;
	const bool edited = !type_of(gun).creates_craters();
	if (edited) edits.set(type_of(gun).creates_craters(), uint8_t{1});
	direct<ui::main_screen_center_on>(ctx, screen, x, y, 0, 1, uint8_t{1});
	const auto [sx, sy] = tile_point(ctx, x, y);
	const Surface surface = screen.as<Form>().surface();
	// The tile's pollution layer (0x8000 of map_renderer_draw_tile's
	// layers, whose craters come first) drawn where the screen shows it.
	// The box is cleared first: what earlier cases drew there would
	// otherwise show around the layer.
	const auto drawn = [&] {
		direct<engine::surface_fill>(ctx, surface, static_cast<uint32_t>(sx - 64), static_cast<uint32_t>(sy - 32), 128u, 64u, 0u);
		direct<ui::map_renderer_draw_tile>(ctx, the_map_renderer(ctx), me, sx - 64, sy - 32, surface, 0u, x, y, 0x8000u);
		return pixels(ctx, surface, sx - 64, sy - 32, sx + 64, sy + 32);
	};
	const uint32_t before = drawn();
	// The bombardment as unit_attack_tile makes it (its call at 0x005b55f0),
	// of the tile's territory's owner (none); the first seed whose roll hits.
	const int32_t territory = 0;
	for (uint32_t seed = 1; seed < 40; ++seed) {
		h.set_game_rng(seed);
		h.set_crt_rng(seed);
		direct<units::destroy_tile_improvements>(ctx, gun, true, x, y, territory);
		if ((direct<map::tile_at>(ctx, x, y).has_craters(ctx, 0u) != 0)) {
			h.check("bombarded", Record().add("seed", seed).add("territory", territory).add("edited", edited).hex("rng", h.game_rng()).hex("crt_rng", h.crt_rng()));
			break;
		}
	}
	h.require((direct<map::tile_at>(ctx, x, y).has_craters(ctx, 0u) != 0), "The tile has craters");
	h.check("map_renderer_draw_craters", "0x004c4500", "bombarded_tile",
	        Record().add("x", x).add("y", y).add("sx", sx).add("sy", sy).hex("before", before).hex("after", drawn()));
}

CIV3_RULE_TEST("ui_misc", "map_renderer_draw_craters", "0x004c4500", test_craters);

// The replay screen's measure picker (replay_screen_set_up's picker, its
// drop list opened by its field's button): a row clicked is chosen, which
// tells the picker's slot 8.
void test_replay_picker(Harness& h) {
	Context& ctx = h.ctx();
	h.load_save("saves/middle_ages_histograph.SAV");
	const ReplayScreen replay = the_replay_screen(ctx);
	const Picker picker = replay.the_picker();
	const VictoryStatus status = net::screens::victory_status(ctx);
	h.queue_input("click 436 446; wait idle; click 420 491; wait idle; key ESCAPE");
	direct<ui::replay_screen_show>(ctx, replay);
	h.check("score_clicked", Record().add("chosen", picker.chosen().get()).add("page", status.page().get()));
}

CIV3_RULE_TEST("ui_misc", "replay_picker_choose", "0x0058e530", test_replay_picker);

// A right-click on a tile without a city of the player's or a unit it sees
// opens the tile's info box (main_screen_right_click_tile, 0x004ea399),
// which a click inside it, of either button, closes.
void test_tile_info(Harness& h) {
	Context& ctx = h.ctx();
	h.load_save("saves/benchmark_civ3complete.SAV");
	const MainScreen screen = the_main_screen(ctx);
	const int32_t me = screen.screen_player();
	const City capital(ctx, the_city_list(ctx).object(player(ctx, static_cast<uint32_t>(me)).capital()).as<City>());
	int32_t x = -1, y = -1;
	for (int32_t d = 2; d < 12 && x < 0; d += 2) {
		const int32_t tx = capital.x() + d, ty = capital.y();
		if (!direct<map::city_at>(ctx, tx, ty) && !direct<ui::main_screen_unit_at>(ctx, screen, tx, ty, Unit::none(ctx))) x = tx, y = ty;
	}
	h.require(x >= 0, "A tile east of the capital has no city and no unit");
	direct<ui::main_screen_center_on>(ctx, screen, x, y, 0, 1, uint8_t{1});
	const auto [sx, sy] = tile_point(ctx, x, y);
	const auto run = [&](const char* name, const char* button) {
		// The box's place as open_tile_info gives it: half a tile left of
		// the tile's point and 9 pixels below its top.
		const int32_t left = sx - 64, top = sy + 9 - 32;
		h.queue_input("click " + std::to_string(left + 100) + " " + std::to_string(top + 120) + button);
		direct<ui::main_screen_right_click_tile>(ctx, screen, x, y, sx, sy);
		// The click ended the box's modal run, so the right-click returned.
		h.check("tile_info_click", "0x005ab2a0", name, Record().add("x", x).add("y", y).add("sx", sx).add("sy", sy)
		        .add("modal_count", engine::window_system(ctx).modal_count().get()));
	};
	run("left_click", "");
	run("right_click", " right");
}

CIV3_RULE_TEST("ui_misc", "tile_info_click", "0x005ab2a0", test_tile_info);

// The Civilopedia's Units section lists its entries in a tagged list whose
// form keeps the base table (0x006665d8, installed at 0x00423578; the
// section's constructor at 0x004d5c63 installs no other), so a right press
// on a row reaches its slot 0x84. Then the list's down arrow pressed and
// pressed again (the arrow button's repeat, the scroll bar's slot 0xc8).
void test_pedia_list(Harness& h) {
	Context& ctx = h.ctx();
	h.load_save("saves/benchmark_civ3complete.SAV");
	const Civilopedia pedia = the_civilopedia(ctx);
	const int32_t at = pedia.section(Civilopedia::units);
	const CivilopediaSection head = pedia.entry(at).as<CivilopediaSection>();
	h.queue_input("click 633 690; mouse down 633 690; mouse down 633 690; mouse up 633 690; wait idle; "
	        "click 300 263 right; wait idle; key ESCAPE");
	direct<ui::civilopedia_show_entry>(ctx, pedia, at, uint8_t{1});
	const ListBox box = head.list().box();
	// The click and the repeated press each moved the list a row.
	h.check("list_scrolled", Record().add("top", box.top().get()));
	// The press selected the row under it, whose entry the release opened.
	h.check("tagged_list_box_slot_84", "0x004272b0", "units_row_3", Record().add("chosen", head.chosen().get())
	        .add("selected", box.base().selected().get()).add("notice", list_box_notice(ctx).get())
	        .add("current", pedia.current().get()));
}

CIV3_RULE_TEST("ui_misc", "scroll_bar_arrow_repeat", "0x0060de20", test_pedia_list);

} // namespace
