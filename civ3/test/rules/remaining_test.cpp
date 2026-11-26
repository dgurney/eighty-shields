#include "civ3/test/rules/harness.h"

#include "civ3/engine/native/window_input.h"
#include "civ3/engine/window_state.h"
#include "civ3/game/biq/resource.h"
#include "civ3/game/city.h"
#include "civ3/game/game.h"
#include "civ3/game/native/city.h"
#include "civ3/game/player.h"
#include "civ3/game/scenario.h"
#include "civ3/game/unit.h"
#include "civ3/ui/choice_grid.h"
#include "civ3/ui/city_form.h"
#include "civ3/ui/main_screen.h"
#include "civ3/ui/map_renderer.h"
#include "civ3/ui/native/choice_grid.h"
#include "civ3/ui/native/popup_setters.h"
#include "civ3/ui/popup.h"

#include <string>

namespace {

using namespace civ3;
using namespace civ3::rule_test;

// The City screen's strategic resources (city_form_button, 0x0041b6c0) as
// the ui_screens group's grid case shows them: a picture per strategic
// resource of the player's city with the most, in a grid popup. Two clicks
// of a button at one point within 500 ms make a double click (the
// platform's on_button pairs presses of one button, the window class
// having CS_DBLCLKS, jgl/graphsy.cpp's 0x2b): the popup's choices get it
// (slot 0x98 or 0x9c, popup_choices_chosen 0x0061960f and 0x0061974c),
// which hands it to the grid's own (choice_grid_press_98/9c), each only
// its callback (+0xd4, +0xd8), which this popup leaves unset. Each run's
// first click follows no click of the same button, so only the second
// pairs.
void test_resource_grid_double_click(Harness& h) {
	Context& ctx = h.ctx();
	h.load_save("saves/benchmark_civ3complete.SAV");
	const int32_t me = the_main_screen(ctx).screen_player().get();
	const Scenario scenario = the_scenario(ctx);
	City city(ctx, 0);
	int32_t most = 0;
	const auto strategic = [&](City at) {
		int32_t n = 0;
		for (int32_t g = 0; g < scenario.resource_count().get(); ++g)
			if (direct<cities::has_resource>(ctx, at, g) &&
			    direct<biq::resource::is_strategic>(ctx, scenario.resources()[static_cast<uint32_t>(g)]))
				++n;
		return n;
	};
	for (int32_t id = 0; id <= the_city_list(ctx).last().get(); ++id) {
		const City at(ctx, the_city_list(ctx).object(id).as<City>());
		if (!at || at.owner().get() != static_cast<uint32_t>(me)) continue;
		if (const int32_t n = strategic(at); n > most) {
			most = n;
			city = at;
		}
	}
	h.require(most >= 2, "A city of the player's has two strategic resources or more");
	const Popup popup(ctx, direct<ui::get_popup_form>(ctx));
	const ChoiceGrid grid = popup.picture_grid();
	const RegionMap regions = grid.regions();
	const auto run = [&](const std::string& steps) {
		direct<ui::popup_clear_choices>(ctx, popup, 0u, 0);
		direct<ui::popup_set_position>(ctx, popup, Popup::keep, 0x28);
		direct<ui::popup_set_title>(ctx, popup,
		                            gaddr<const char>(the_city_form(ctx).section_labels()[CityForm::resources_label].get()));
		popup.choices_part().most_column_rows() = 10;
		for (int32_t g = scenario.resource_count().get() - 1; g >= 0; --g) {
			const biq::Resource good = scenario.resources()[static_cast<uint32_t>(g)];
			if (!direct<cities::has_resource>(ctx, city, g) || !direct<biq::resource::is_strategic>(ctx, good)) continue;
			const std::string caption = std::string(good.name().get()) + ": " +
			                            std::to_string(player(ctx, static_cast<uint32_t>(me)).spare_resources()[static_cast<uint32_t>(g)] + 1);
			const ScratchString text(ctx, caption);
			const civ3::Sprite sprite = direct<ui::map_renderer_resource_sprite>(ctx, the_map_renderer(ctx), good.icon().get(), false);
			popup.unknown_13d8() = popup.picture_grid().pictures().count() ? gaddr<Sprite>(nullptr) : sprite.ptr();
			direct<ui::popup_picture_set>(ctx, popup.picture_grid(), sprite.ptr(), text.ptr(), g);
		}
		h.queue_input(steps);
		const int32_t result = direct<ui::popup_show>(ctx, popup, 0, 0);
		return Record().add("result", result).add("selected", grid.part().selected().get())
		       .add("shown", direct<engine::window_shown>(ctx, popup.form().window()) != 0);
	};
	h.check("choice_grid_layout", "0x00614e20", "opened", run("key RETURN"));
	const UiRect second = regions.entries()[1].rect();
	const Scratch<int32_t> sx(ctx, (second.left().get() + second.right().get()) / 2),
	    sy(ctx, (second.top().get() + second.bottom().get()) / 2);
	direct<engine::window_to_screen>(ctx, popup.choices_window(), sx.ptr(), sy.ptr());
	const std::string at = std::to_string(sx.get()) + " " + std::to_string(sy.get());
	h.check("left_double_click_second", run("click " + at + "; click " + at + "; key RETURN").add("at", at));
	h.check("choice_grid_press_9c", "0x00615780", "right_double_click_second",
	        run("click " + at + " right; click " + at + " right; key RETURN"));
	direct<ui::popup_reset>(ctx, popup);
}

CIV3_RULE_TEST("remaining", "choice_grid_press_98", "0x00615740", test_resource_grid_double_click);

// A city's disease (city_disease, 0x004b45a0) where the screen's player
// has not been told of one (the player's flag 0x10, which the popup
// sets): the popup of the disease (city_disease_popup, 0x004b40d0). The original writes the disease's kind only as 3
// with the disease (0x004b48d4) and 0 (recovery and founding), so a
// diseased city's is 3. The player's largest city, diseased, loses a
// citizen and shows it with no terrain (call 0x004b463b, the label
// "Terrain"), then draws its recovery.
void test_disease_popup(Harness& h) {
	Context& ctx = h.ctx();
	const auto record = [&](City city, int32_t size, uint32_t seed) {
		const int32_t me = the_main_screen(ctx).screen_player();
		return Record().add("city", city.id().get()).add("seed", seed).add("size_before", size)
		       .add("size", city.population().size().get()).add("diseased", city.diseased().get())
		       .add("kind", city.disease_kind().get()).hex("flags", player(ctx, static_cast<uint32_t>(me)).flags().get())
		       .add("zoom", zoom_to_city(ctx).get()).hex("rng", h.game_rng()).hex("crt_rng", h.crt_rng());
	};
	const auto largest = [&](int32_t me) {
		City city(ctx, 0);
		for (int32_t id = 0; id <= the_city_list(ctx).last().get(); ++id) {
			const City at(ctx, the_city_list(ctx).object(id).as<City>());
			if (!at || at.owner().get() != static_cast<uint32_t>(me)) continue;
			if (!city || at.population().size() > city.population().size()) city = at;
		}
		return city;
	};
	const auto diseased = [&](const char* name, const char* steps) {
		h.load_save("saves/benchmark_civ3complete.SAV");
		const City city = largest(the_main_screen(ctx).screen_player().get());
		h.require(city && city.population().size() > 1, "The player has a city of more than one citizen");
		city.diseased() = 1;
		city.disease_kind() = 3;
		Field<uint32_t> flags = player(ctx, static_cast<uint32_t>(the_main_screen(ctx).screen_player().get())).flags();
		flags = flags & ~0x10u;
		zoom_to_city(ctx) = 0;
		h.set_game_rng(0x2468);
		h.set_crt_rng(0x2468);
		const int32_t size = city.population().size();
		h.queue_input(steps);
		direct<cities::disease>(ctx, city);
		h.check(name, record(city, size, 0x2468));
	};
	diseased("diseased_ok", "key RETURN");
}

CIV3_RULE_TEST("remaining", "city_disease_popup", "0x004b40d0", test_disease_popup);

// The main screen's mode ended (main_screen_end_mode, 0x004df5d0), as a
// network game's Space does (mp_key_down 0x0046b5eb): without a mode it
// does nothing; from the rebase's mode (0xa, main_screen_rebase 0x004d93f0
// enters it through main_screen_set_mode 0x004d8790) it clears the mode
// and its target; from the bombardment's (0xf, main_screen_auto_bombard
// 0x004d9620, of a unit that bombards within a range) it also hides the
// range and refreshes the map.
void test_end_mode(Harness& h) {
	Context& ctx = h.ctx();
	h.load_save("saves/benchmark_civ3complete.SAV");
	const MainScreen screen = the_main_screen(ctx);
	const auto record = [&](int32_t result) {
		return Record().add("result", result).add("mode", screen.mode().get()).add("mode_5", screen.mode_5().get())
		       .add("target", screen.unknown_4ed4().get()).add("range_shown", map_range_shown(ctx).get());
	};
	h.check("no_mode", record(direct<ui::main_screen_end_mode>(ctx, screen)));
	direct<ui::main_screen_set_mode>(ctx, screen, 0xa, -1);
	h.check("rebase_mode_entered", record(0));
	h.check("rebase_mode", record(direct<ui::main_screen_end_mode>(ctx, screen)));
	const IdList units = the_unit_list(ctx);
	const int32_t me = screen.screen_player();
	for (int32_t id = 0; id <= units.last() && screen.mode() != 0xf; ++id) {
		const Unit u = find_unit(units, id);
		if (u && u.owner() == me && the_scenario(ctx).unit_types()[static_cast<uint32_t>(u.type().get())].bombard_range() > 0)
			direct<ui::main_screen_auto_bombard>(ctx, screen, u);
	}
	h.require(screen.mode() == 0xf, "A unit of the player's can bombard");
	h.check("bombard_mode_entered", record(0));
	h.check("bombard_mode", record(direct<ui::main_screen_end_mode>(ctx, screen)));
}

CIV3_RULE_TEST("remaining", "main_screen_end_mode", "0x004df5d0", test_end_mode);

} // namespace
