// What the City View's files share (civ3/include/civ3/ui/aerial_view.h): its
// tables of the image, and the lookups of a building's art that its code
// repeats.
#pragma once

#include "civ3/game/biq/building.h"
#include "civ3/game/city.h"
#include "civ3/game/player.h"
#include "civ3/game/scenario.h"
#include "civ3/guest/override.h"
#include "civ3/ui/aerial_view.h"
#include "civ3/game/state.h"

namespace civ3::ui::aerial {

// The scenario's building that has the original game's building `art`'s
// picture (aerial_view_building_of), and whether the city has it
// (aerial_view_city_has), called `depth` below the caller's esp, under the
// locals of its frame.
inline int32_t building_of(AerialView self, int32_t art) {
	return aerial_view_building_of(self, art);
}
inline bool city_has(AerialView self, int32_t b) {
	return aerial_view_city_has(self, b);
}
inline bool has_art(AerialView self, int32_t art) {
	return city_has(self, building_of(self, art));
}

// The city's owner's era.
inline int32_t owner_era(AerialView self) { return player(self.city()->owner()).era(); }

} // namespace civ3::ui::aerial
