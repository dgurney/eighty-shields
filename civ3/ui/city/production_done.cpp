// The popup of a city's build done and its picker of the next build
// (civ3/include/civ3/ui/city_form.h).

#include "civ3/engine/snippets.h"
#include "civ3/engine/text.h"
#include "civ3/game/biq/building.h"
#include "civ3/game/biq/government.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/city.h"
#include "civ3/game/interface.h"
#include "civ3/game/player.h"
#include "civ3/game/scenario.h"
#include "civ3/game/unit.h"
#include "civ3/guest/frame.h"
#include "civ3/guest/override.h"
#include "civ3/net/screen_views.h"
#include "civ3/source_literals.h"
#include "civ3/ui/choice_grid.h"
#include "civ3/ui/city_citizens.h"
#include "civ3/ui/city_form.h"
#include "civ3/ui/civilopedia.h"
#include "civ3/ui/game_popup.h"
#include "civ3/ui/interface_art.h"
#include "civ3/ui/main_screen.h"
#include "civ3/ui/picker.h"
#include "civ3/ui/popup.h"
#include "civ3/ui/scroll_bar.h"
#include "civ3/ui/state.h"
#include "civ3/game/state.h"
#include "civ3/engine/state.h"

#include <memory>

namespace {
namespace source_literals {

CIV3_STRING(str_improvement_complete, "IMPROVEMENT_COMPLETE");

} // namespace source_literals
} // namespace

namespace civ3::ui {

namespace {

constexpr uint32_t none = 0xFFFFFFFFu;

// The popup and the picker, at their places in the original's frame until
// the city has taken the choice.
std::unique_ptr<storage_t<Picker>> picker_storage;
std::unique_ptr<storage_t<GamePopup>> popup_storage;

} // namespace

// The popup of the city's (type, id) done (IMPROVEMENT_COMPLETE, with the
// owner's leader's title, the city's name and a link to what it built) and
// its picture, a unit's icon or an improvement's small one, over the map
// centred on the city; its picker of the city's next production
// (city_production_picker), whose choice the city takes as the person
// leaves it.
game::BuildChoice production_done_popup(City city, int32_t type, int32_t id) {
	constexpr int32_t unit_link = 9;

	picker_storage = std::make_unique<storage_t<Picker>>();
	popup_storage = std::make_unique<storage_t<GamePopup>>();
	const Picker picker = local_view<Picker>(*picker_storage);
	const GamePopup popup = local_view<GamePopup>(*popup_storage);
	civ3::ui::picker_construct(picker);
	picker.vtable() = CIV3_VTABLE(picker_vtable);
	ui::construct_game_popup(popup);
	ui::picker_set_parent(picker, the_main_screen().ptr().as<Window>());
	ui::city_production_picker(city, picker);
	const uint8_t own = city.owner();
	const int32_t government = civ3::player(own).government();
	const int32_t gender = civ3::players::leader_gender(player(own));
	const gaddr<char> title = civ3::biq::government::leader_title(leader_titles().ptr(), government, static_cast<int32_t>(gender));
	civ3::engine::text_param_string(0, title, static_cast<int32_t>(none), static_cast<int32_t>(none));
	civ3::engine::text_param_string(1, city.name().ptr(), static_cast<int32_t>(none), static_cast<int32_t>(none));
	const Civilopedia pedia = the_civilopedia();
	const auto link = [&](int32_t t, int32_t k) { return ui::civilopedia_link(pedia, t, k); };
	const auto improvement_link = [&](int32_t b) { return link(b, static_cast<int32_t>(civ3::biq::building::civilopedia_kind(static_cast<uint32_t>(b)))); };
	const gaddr<char> unit_name = type == City::unit ? civ3::the_scenario().unit_types()[id].name().ptr() : 0;
	if (type == City::improvement) {
		const gaddr<char> name = civ3::scenario::building(id).name().ptr();
		civ3::engine::text_param_link(0, name, improvement_link(id));
	} else if (type == City::unit) {
		civ3::engine::text_param_link(0, unit_name, link(id, unit_link));
	}
	const int32_t next_type = city.order().type(), next = city.order().id();
	if (next_type == City::improvement) civ3::engine::text_param_list(0, picker.ptr(), improvement_link(next));
	else if (next_type == City::unit) civ3::engine::text_param_list(0, picker.ptr(), link(next, unit_link));
	civ3::ui::scroll_bar_defaults_large();
	popup.popup().set_script_text(civ3::script_path().ptr().as<const char>(), ::source_literals::str_improvement_complete.ptr(), -1, 0, 0, 0);
	const auto picture = [&](Sprite icon) {
		const ChoiceGrid grid = popup.popup().picture_grid();
		popup.popup().unknown_13d8() = grid.pictures().count() == 0 ? icon.ptr() : nullptr;
		ui::popup_picture_set(grid, icon.ptr(), gaddr<const char>(nullptr), 0);
	};
	if (type == City::improvement) {
		const ImprovementArt art = the_improvement_art()[id];
		picture(ui::improvement_art_load_icon(art, int32_t{own}, false));
	} else if (type == City::unit) {
		const uint32_t index = static_cast<uint32_t>(civ3::units::icon_index(id, static_cast<int32_t>(own), 0));
		picture(the_unit_icons()[index]);
	}
	civ3::ui::main_screen_show_tile(civ3::the_main_screen(), int32_t{city.x()}, int32_t{city.y()});
	const uint32_t shown = static_cast<uint32_t>(civ3::ui::popup_show(popup.popup(), 0, 0));
	const int32_t chosen = picker.chosen();
	const int32_t record = ui::civilopedia_link_record(pedia, chosen);
	const int32_t kind = ui::civilopedia_link_kind(pedia, chosen);
	return {static_cast<int32_t>(shown), kind == unit_link ? int32_t{City::unit} : int32_t{City::improvement}, record};
}

void production_done_end() {
	// The first text parameter's list, the picker, dropped.
	text_param_lists()[0].picker().set(0);
	game_popup_destruct(local_view<GamePopup>(*popup_storage));
	picker_destruct(local_view<Picker>(*picker_storage));
	popup_storage.reset();
	picker_storage.reset();
}

} // namespace civ3::ui
