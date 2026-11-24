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
inline constexpr uint32_t faxx = 0x00a46f38u;
inline constexpr uint32_t fighter = 0x00503e40u;
inline constexpr uint32_t game = 0x00200000u;
inline constexpr uint32_t leader_titles = 0x00a9590cu;
inline constexpr uint32_t map = 0x00503e64u;
inline constexpr uint32_t map_zoomed = 0x00503e38u;
inline constexpr uint32_t new_game = 0x00200518u;
inline constexpr uint32_t players = 0x00600000u;
inline constexpr uint32_t save_guid = 0x00400000u;
inline constexpr uint32_t save_major = 0x00400010u;
inline constexpr uint32_t save_minor = 0x00400014u;
inline constexpr uint32_t scenario = 0x00500000u;
inline constexpr uint32_t screen_width = 0x00503e30u;
inline constexpr uint32_t region_tip_font = 0x00cadbe8u;
inline constexpr uint32_t temp_str = 0x00800000u;
inline constexpr uint32_t text_buffer = 0x00801000u;
inline constexpr uint32_t unknown_00a2a7e8 = 0x00a2a7e8u;
inline constexpr uint32_t tile_units = 0x00700000u;
inline constexpr uint32_t unit_list = 0x00600000u;
inline constexpr uint32_t default_font = 0x00cc3f20u;
inline constexpr uint32_t default_palette = 0x00caae68u;
inline constexpr uint32_t flc_list_palette = 0x00cab2d0u;
inline constexpr uint32_t jgl = 0x00cab2ccu;
inline constexpr uint32_t object_arena = 0x00caa838u;
inline constexpr uint32_t palette_list = 0x00caade8u;
inline constexpr uint32_t pcx_list_palette = 0x00cab2b0u;
inline constexpr uint32_t surface_creating = 0x00cab2c8u;
inline constexpr uint32_t surface_markup = 0x0072fe68u;
inline constexpr uint32_t text_indexes = 0x00cad758u;
inline constexpr uint32_t text_reader = 0x00cad530u;
inline constexpr uint32_t tile_map = 0x00caa830u;
} // namespace civ3::globals
