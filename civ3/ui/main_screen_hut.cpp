// The main screen's message of what a goody hut gave
// (civ3/include/civ3/ui/main_screen.h).

#include "civ3/game/biq/civilization.h"
#include "civ3/game/biq/government.h"
#include "civ3/game/player.h"
#include "civ3/guest/override.h"
#include "civ3/ui/civilopedia.h"
#include "civ3/ui/main_screen.h"
#include "civ3/ui/popup.h"

CIV3_HAND_WRITTEN(text_param_int);
CIV3_HAND_WRITTEN(text_param_string);
CIV3_HAND_WRITTEN(text_param_link);
CIV3_HAND_WRITTEN(get_popup_form);
CIV3_HAND_WRITTEN(popup_show);
CIV3_HAND_WRITTEN(popup_picture_set);
CIV3_HAND_WRITTEN(is_multiplayer);

namespace {

using civ3::Field;
using civ3::Ptr;
using civ3::globals::script_path;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
constexpr uint32_t none = 0xFFFFFFFFu;
// The popup text's flag of a network game [guess: not modal].
constexpr uint32_t network_text = 0x4000;
// The kinds of hut_outcome's messages, and the Civilopedia's kind of a tech.
enum Hut : int32_t { gold = 0, maps = 1, city = 2, nothing = 3, settlers = 4, mercenaries = 5, tech = 6, barbarians = 7 };
constexpr int32_t pedia_tech = 6;
// A tech's icon (globals::tech_icons, 0x2c bytes each).
constexpr uint32_t tech_icon_size = 0x2c;

} // namespace

namespace civ3::ui {

// For the screen's player alone (asked again before it is shown), the
// message of a hut's outcome at (x, y): its barbarian tribe's name (the
// barbarians' city names, by `tribe`) first, then by `kind` the gold
// (`value`), a mercenary's or barbarians' unit type name (`value`), the
// settlers with the player's government, or the tech (`value` its name,
// `extra` its index) with its Civilopedia link and icon on the game's
// popup form.
void main_screen_hut_message(rc::Cpu& c, MainScreen self, int32_t player, int32_t x, int32_t y, int32_t tribe, int32_t kind,
                             uint32_t value, int32_t extra) {
	constexpr uint32_t depth = 0x0c;
	const auto mine = [&] { return player == self.screen_player(); };
	if (!mine() || u32(kind) > barbarians) return;
	const auto param = [&](uint32_t index, uint32_t text) { call_at(c, depth, civ3_text_param_string, {index, text, none, none}); };
	const auto tribe_name = [&] {
		const auto barbarians_civ = Ptr<biq::Civilization>(c.mem, globals::scenario_civilizations)[0];
		param(0, barbarians_civ.city_names().get() + u32(tribe) * sizeof(biq::CityName::Layout));
	};
	const auto tell = [&](uint32_t key) {
		if (mine()) direct_at<main_screen_map_message>(c, depth, self, x, y, gaddr<const char>(key), 1);
	};
	switch (kind) {
	case gold:
		call_at(c, depth, civ3_text_param_int, {0, value});
		tribe_name();
		return tell(globals::str_goody_money);
	case maps: tribe_name(); return tell(globals::str_goody_maps);
	case city: tribe_name(); return tell(globals::str_goody_city);
	case nothing: tribe_name(); return tell(globals::str_goody_nothing);
	case settlers: {
		tribe_name();
		param(1, value);
		const auto government = Ptr<biq::Government>(c.mem, globals::scenario_governments)[u32(civ3::player(c, u32(player)).government())];
		param(2, government.name().addr);
		return tell(globals::str_goody_settlers);
	}
	case mercenaries:
		tribe_name();
		param(1, value);
		return tell(globals::str_goody_mercenaries);
	case tech: {
		tribe_name();
		const int32_t link = direct_at<civilopedia_find>(c, depth, Civilopedia(c, globals::civilopedia), value, pedia_tech);
		call_at(c, depth, civ3_text_param_link, {0, value, u32(link)});
		const uint32_t form = call_at(c, depth, civ3_get_popup_form);
		const uint32_t flags = static_cast<uint8_t>(call_at(c, depth, civ3_is_multiplayer)) ? network_text : 0;
		virtual_at(c, depth, form, Popup::text_slot, {civ3::script_path(c).addr, globals::str_goody_tech, none, 0, flags, 0});
		const uint32_t icon = rc::rd32(c.mem, globals::tech_icons) + u32(extra) * tech_icon_size;
		Popup(c, form).unknown_13d8() = static_cast<int32_t>(Field<uint32_t>(c.mem, form + Popup::no_image_at) == 0 ? icon : 0);
		method_at(c, depth, civ3_popup_picture_set, form + Popup::image_at, {icon, 0, u32(extra)});
		if (mine()) method_at(c, depth, civ3_popup_show, form, {0, 0});
		return;
	}
	case barbarians:
		tribe_name();
		param(1, value);
		return tell(globals::str_goody_barbarians);
	}
}

} // namespace civ3::ui

CIV3_ADAPTER(main_screen_hut_message, civ3::ui::main_screen_hut_message);
