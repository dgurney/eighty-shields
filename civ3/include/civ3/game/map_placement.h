// What map generation places on the finished map, and the map's checks of a
// site ("What is placed"): the resources, the
// goody huts and the start locations, which Map_impl_generate calls after
// the terrain and the rivers, and the map's own rules of where a city, a
// barbarian camp and a goody hut may be, which the rest of the game asks
// too. Hand-written in civ3/game/map_placement.cpp.
#pragma once

#include "civ3/game/map.h"
#include "civ3/native.h"
#include "civ3/view.h"

namespace civ3::map {

// The map's vtable's slots (thiscall) that these call or are.
enum PlacementSlot : uint32_t {
	// (x, y) -> the AI's value of a city site there for no player
	// (Match_ai_eval_city_location(-1, 1, 0), 0x005d3830).
	evaluate_site_slot = 0x008,
	// (): a step of the progress dialog (0x005d16e0).
	progress_slot = 0x00c,
	// camp_site_ok, resource_site_ok, hut_site_ok and city_site_blocked
	// below; the resources' check is recompiled (map_resource_site_ok).
	camp_site_ok_slot = 0x040,
	resource_site_ok_slot = 0x044,
	hut_site_ok_slot = 0x048,
	city_site_blocked_slot = 0x064,
};

// What city_site_blocked answers: 0 where a city may stand.
enum SiteBlocked : int32_t {
	site_open = 0,
	site_taken = 2,       // a city there (where asked), another's building, a barbarian camp
	site_water = 3,       // a terrain whose TERR record allows no city, and water
	site_terrain = 4,     // the same, of land
	site_next_to_city = 5 // a city on one of the eight tiles around
};

// Slot 0x64: whether a city of `player` may stand at (x, y), as a code
// (SiteBlocked). With `check_city` a city on the tile itself rules it out;
// one on a neighbour always does.
int32_t city_site_blocked(rc::Cpu& c, Map map, int32_t x, int32_t y, int32_t player, bool check_city);
// Slot 0x40: whether a barbarian camp may be placed at (x, y): land without
// a hut, a start location, a city, a colony or units, on a landmass of 75
// tiles or more, with no territory within (2a + 3)^2 tiles and no camp
// within (2b + 5)^2, a and b the map's size (width + height) / 2 by 100 and
// by 25, at most 4.
bool camp_site_ok(rc::Cpu& c, Map map, int32_t x, int32_t y);
// Slot 0x48: whether a goody hut may be placed at (x, y): land without a
// start location, a camp, a city, a colony, units or a resource, and no
// hut within the 49 tiles around.
bool hut_site_ok(rc::Cpu& c, Map map, int32_t x, int32_t y);
// Slot 0x44: whether the resource `good` may be placed at (x, y): for a
// luxury, a landmass of 75 tiles (37 not `early`); a terrain whose bits allow
// it, no resource and no feature 16 on the tile; no other resource
// (nor the same strategic one) on the eight tiles around of the same
// landmass, and further, to (2a + 5)^2 tiles for a tradable one (a the map's
// size (width + height) / 2 by 50, at most 4), no other luxury (nor, for a
// strategic one, the same) on that landmass; and on water, land among the
// 20 tiles around. In al.
bool resource_site_ok(rc::Cpu& c, Map map, int32_t x, int32_t y, int32_t good, uint8_t early);

// The resources (0x005f22a0): the luxuries, each luxury's on
// one landmass in clusters, then the strategic resources, then bonus ones
// until a round places none or there is one per 32 tiles; each at tiles in
// an order shuffled by a generator seeded (seed + 0x180e3) × multiplier,
// that the TERR records allow and the map's slot 0x44 accepts. They are
// counted per GOOD record in the map's resource_counts.
void place_resources(rc::Cpu& c, Map map, int32_t multiplier);
// The goody huts (0x005f21b0): none without barbarians, else a
// tile drawn tile_count / 32 times by a generator seeded (seed + 0x8ace) ×
// multiplier, each that slot 0x48 accepts given a hut.
void place_huts(rc::Cpu& c, Map map, int32_t multiplier);
// The start locations (0x005eeee0), the map's 32 at 0x16c:
// the tiles in an order shuffled by a generator seeded seed + 0x16062 +
// `seed_offset`, sorted by their value as a site (slot 0x8), and given out
// in up to eight passes that ask less and less of a site. With `reset` all
// 32 are made anew (a new map's), else the scenario's are kept and only the
// missing ones made; then, with `reset`, the players' order among them is
// shuffled, but that `middle_slot` (-1 for none) gets the one two thirds of
// the way down the order of placing, and with `group_landmasses` too the
// players on one landmass are brought together. The first `coastal` placed
// in the first four passes need a sea of more than 20 tiles beside them.
void place_start_locations(rc::Cpu& c, Map map, bool reset, int32_t seed_offset, int32_t middle_slot,
                           bool group_landmasses, int32_t coastal);

} // namespace civ3::map

CIV3_NATIVE(thiscall, civ3::map::city_site_blocked, map_city_site_blocked);
CIV3_NATIVE(thiscall, civ3::map::camp_site_ok, map_camp_site_ok);
CIV3_NATIVE(thiscall, civ3::map::hut_site_ok, map_hut_site_ok);
CIV3_NATIVE(thiscall, civ3::map::resource_site_ok, map_resource_site_ok);
CIV3_NATIVE(thiscall, civ3::map::place_resources, map_place_resources);
CIV3_NATIVE(thiscall, civ3::map::place_huts, map_place_huts);
CIV3_NATIVE(thiscall, civ3::map::place_start_locations, map_place_start_locations);
