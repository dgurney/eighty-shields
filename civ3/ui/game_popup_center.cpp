// A game popup's "map_center" directive (game_popup_read_directive,
// civ3/ui/game_popup_slots.cpp): the map centred on a city named in the
// popup's entered texts. Its own file, so that its caller's tests reach its
// stub.

#include "civ3/guest/override.h"
#include "civ3/game/city.h"
#include "civ3/game/id_list.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/ui/main_screen.h"

#include <cstdio>

namespace {
namespace g = civ3::globals;
uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
uint32_t rd(const rc::Cpu& c, uint32_t at) { return rc::rd32(c.mem, at); }
} // namespace

// "map_center <n>": the map centred on the screen player's city of the
// name entered at n (entered_text, 0x1000 bytes each), where the player
// has explored its tile. A line without a number centres nothing
// (docs/re/departures.md, "A map_center directive without a number").
CIV3_THISCALL(game_popup_center_on_city, 1) {
	int32_t n;
	if (std::sscanf(civ3::ptr(c, A(0)), "%d", &n) != 1) return c.eax;
	const char* wanted = civ3::ptr(c, g::entered_text + (u32(n) << 12));
	const civ3::IdList cities(c, g::city_list);
	for (int32_t id = 0; id <= cities.last(); ++id) {
		const civ3::City city(c, cities.object(id));
		if (!city || city.name().get() != wanted) continue;
		const civ3::Map map = civ3::the_map(c);
		const uint32_t index = (u32(map.width().get() >> 1) * static_cast<uint16_t>(city.y().get()) +
		                        (static_cast<uint16_t>(city.x().get()) >> 1)) & 0xffff;
		const civ3::Tile tile = civ3::direct<civ3::map::tile>(c, map, static_cast<int32_t>(index));
		const uint32_t player = rd(c, g::players_id + static_cast<uint32_t>(sizeof(civ3::PlayerLayout)) * rd(c, g::screen_player));
		if (tile.explored() & (1u << (player & 31)))
			civ3::direct<civ3::ui::main_screen_center_on>(c, civ3::the_main_screen(c), city.x().get(), city.y().get(), 0, 0, 0);
	}
	return c.eax;
}
