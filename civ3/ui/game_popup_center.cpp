// A game popup's "map_center" directive (game_popup_read_directive,
// civ3/ui/game_popup_slots.cpp): the map centred on a city named in the
// popup's entered texts. Its own file, so that its caller's tests reach its
// stub.

#include "civ3/guest/bytes.h"
#include "civ3/ui/popup.h"
#include "civ3/game/city.h"
#include "civ3/game/id_list.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/ui/main_screen.h"

#include <cstdio>

// "map_center <n>": the map centred on the screen player's city of the
// name entered at n (entered_text, 0x1000 bytes each), where the player
// has explored its tile. A line without a number centres nothing
// (docs/re/departures.md, "A map_center directive without a number").
void civ3::ui::game_popup_center_on_city(rc::Cpu& c, GamePopup, gaddr<const char> number) {
	int32_t n;
	if (std::sscanf(Bytes(c, number).str().data(), "%d", &n) != 1) return;
	const Bytes wanted = civ3::bytes_of(entered_text(c)) + (static_cast<uint32_t>(n) << 12);
	const IdList cities = the_city_list(c);
	const MainScreen screen = the_main_screen(c);
	for (int32_t id = 0; id <= cities.last(); ++id) {
		const City city(c, cities.object(id).as<City>());
		if (!city || city.name().get() != wanted.str()) continue;
		const Map map = the_map(c);
		const uint32_t index = (static_cast<uint32_t>(map.width().get() >> 1) * static_cast<uint16_t>(city.y().get()) +
		                        (static_cast<uint16_t>(city.x().get()) >> 1)) & 0xffff;
		const Tile tile = direct<map::tile>(c, map, static_cast<int32_t>(index));
		const int32_t player_id = player(c, static_cast<uint32_t>(screen.screen_player().get())).id();
		if (tile.explored() & (1u << (static_cast<uint32_t>(player_id) & 31)))
			direct<main_screen_center_on>(c, screen, city.x().get(), city.y().get(), 0, 0, 0);
	}
}

CIV3_ADAPTER(game_popup_center_on_city, civ3::ui::game_popup_center_on_city);
