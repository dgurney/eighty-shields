// The main screen's message of what a goody hut gave
// (civ3/include/civ3/ui/main_screen.h).

#include "civ3/game/scenario.h"
#include "civ3/net/multiplayer.h"
#include "civ3/guest/frame.h"
#include "civ3/guest/override.h"

namespace {
namespace source_literals {

CIV3_STRING(str_goody_barbarians, "GOODY_BARBARIANS");
CIV3_STRING(str_goody_city, "GOODY_CITY");
CIV3_STRING(str_goody_maps, "GOODY_MAPS");
CIV3_STRING(str_goody_mercenaries, "GOODY_MERCENARIES");
CIV3_STRING(str_goody_money, "GOODY_MONEY");
CIV3_STRING(str_goody_nothing, "GOODY_NOTHING");
CIV3_STRING(str_goody_settlers, "GOODY_SETTLERS");
CIV3_STRING(str_goody_tech, "GOODY_TECH");

} // namespace source_literals
} // namespace

#include "civ3/game/biq/civilization.h"
#include "civ3/game/biq/government.h"
#include "civ3/game/player.h"
#include "civ3/ui/civilopedia.h"
#include "civ3/ui/main_screen.h"
#include "civ3/ui/popup.h"

#include "civ3/engine/native/snippets.h"
#include "civ3/ui/civilopedia_records.h"
#include "civ3/ui/native/choice_grid.h"

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
constexpr int32_t none = -1;
// The popup text's flag of a network game [guess: not modal].
constexpr uint32_t network_text = 0x4000;
// The kinds of hut_outcome's messages, and the Civilopedia's kind of a tech.
enum Hut : int32_t { gold = 0, maps = 1, city = 2, nothing = 3, settlers = 4, mercenaries = 5, tech = 6, barbarians = 7 };
constexpr int32_t pedia_tech = 6;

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
                             Word, int32_t extra) {
	constexpr uint32_t depth = 0x0c;
	// `value` is a count or a text by `kind`, read from its argument slot
	// (the seventh) as the kind takes it, as the original reads it; the
	// callers leave it off where the kind reads none.
	const Frame frame(c);
	const auto count = [&] { return frame.arg<int32_t>(6).get(); };
	const auto text = [&] { return frame.arg<gaddr<char>>(6).get(); };
	const auto mine = [&] { return player == self.screen_player(); };
	if (!mine() || u32(kind) > barbarians) return;
	const auto param = [&](uint32_t index, gaddr<char> text) {
		direct_at<engine::text_param_string>(c, depth, index, gaddr<const char>(text), none, none);
	};
	const auto tribe_name = [&] {
		const biq::Civilization barbarians_civ = civ3::the_scenario(c).civilizations()[0];
		param(0, barbarians_civ.city_names()[u32(tribe)].text().ptr());
	};
	const auto tell = [&](gaddr<const char> key) {
		if (mine()) direct_at<main_screen_map_message>(c, depth, self, x, y, gaddr<const char>(key), 1);
	};
	switch (kind) {
	case gold:
		direct_at<engine::text_param_int>(c, depth, 0, count());
		tribe_name();
		return tell(::source_literals::str_goody_money.ptr());
	case maps: tribe_name(); return tell(::source_literals::str_goody_maps.ptr());
	case city: tribe_name(); return tell(::source_literals::str_goody_city.ptr());
	case nothing: tribe_name(); return tell(::source_literals::str_goody_nothing.ptr());
	case settlers: {
		tribe_name();
		param(1, text());
		const biq::Government government = civ3::the_scenario(c).governments()[u32(civ3::player(c, u32(player)).government())];
		param(2, government.name().ptr());
		return tell(::source_literals::str_goody_settlers.ptr());
	}
	case mercenaries:
		tribe_name();
		param(1, text());
		return tell(::source_literals::str_goody_mercenaries.ptr());
	case tech: {
		tribe_name();
		const int32_t link = direct_at<civilopedia_find>(c, depth, civ3::the_civilopedia(c), text(), pedia_tech);
		direct_at<engine::text_param_link>(c, depth, 0, text(), link);
		const Popup form = Popup(c, direct_at<get_popup_form>(c, depth));
		const uint32_t flags = static_cast<uint8_t>(civ3::direct_at<civ3::net::is_multiplayer>(c, depth)) ? network_text : 0;
		form.set_script_text_at(c, depth, script_path(c).ptr().as<const char>(),
		                        ::source_literals::str_goody_tech.ptr(), none, 0, flags, 0);
		const Sprite icon = tech_icons(c)[u32(extra)];
		form.unknown_13d8() = form.picture_grid().pictures().count() == 0 ? icon.ptr() : gaddr<Sprite>(nullptr);
		direct_at<popup_picture_set>(c, depth, form.picture_grid(), icon.ptr().as<Sprite>(), gaddr<const char>(nullptr), extra);
		if (mine()) direct_at<popup_show>(c, depth, form, 0, 0);
		return;
	}
	case barbarians:
		tribe_name();
		param(1, text());
		return tell(::source_literals::str_goody_barbarians.ptr());
	}
}

} // namespace civ3::ui

CIV3_ADAPTER(main_screen_hut_message, civ3::ui::main_screen_hut_message);
