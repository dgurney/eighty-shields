// Map placement rules (sites for cities, camps, huts, resources, start locations).
#pragma once

#include "civ3/game/map.h"
#include "civ3/guest/native.h"
#include "civ3/guest/view.h"

namespace civ3::map {

enum PlacementSlot : uint32_t {
	evaluate_site_slot = 0x008,     // 0x005d3830
	progress_slot = 0x00c,          // 0x005d16e0
	camp_site_ok_slot = 0x040,
	resource_site_ok_slot = 0x044,
	hut_site_ok_slot = 0x048,
	city_site_blocked_slot = 0x064,
};

enum SiteBlocked : int32_t {
	site_open = 0,
	site_taken = 2,       // city, other's building, or barbarian camp
	site_water = 3,       // water terrain disallowing cities
	site_terrain = 4,     // land terrain disallowing cities
	site_next_to_city = 5 // adjacent to an existing city
};

} // namespace civ3::map
