// Stands in for the recompiler's civ3_names.h, which civ3/guest/override.h
// includes: the test of the views needs the names of the game's objects that
// the headers it includes use, but not their addresses, except where the
// headers check them (the battle, the screen's size, the map's zoom and the
// map are the scenario's).
#pragma once

#include <cstdint>

namespace civ3::globals {
inline constexpr uint32_t city_list = 0x00300000u;
inline constexpr uint32_t dummy_tile = 0x00100000u;
inline constexpr uint32_t fighter = 0x00503e40u;
inline constexpr uint32_t game = 0x00200000u;
inline constexpr uint32_t map = 0x00503e64u;
inline constexpr uint32_t map_zoomed = 0x00503e38u;
inline constexpr uint32_t new_game = 0x00200518u;
inline constexpr uint32_t players = 0x00600000u;
inline constexpr uint32_t save_guid = 0x00400000u;
inline constexpr uint32_t save_major = 0x00400010u;
inline constexpr uint32_t save_minor = 0x00400014u;
inline constexpr uint32_t scenario = 0x00500000u;
inline constexpr uint32_t screen_width = 0x00503e30u;
inline constexpr uint32_t tile_units = 0x00700000u;
inline constexpr uint32_t unit_list = 0x00600000u;
} // namespace civ3::globals
