// What a player knows and sees of the map:
// the player's bits in the tiles, native functions (civ3/guest/native.h) in
// civ3/game/sight.cpp. Thiscall on the player, at a place (x, y) on the map;
// the original looks the tile up by tile_at's index, unchecked.
//
// Each of the four words of what a player sees now (map.h's Tile) has a
// setter, which goes on to reveal the tile, and a clearer, which keeps what
// the player was last shown of its overlays. For the main screen's player
// both redraw the tile.
#pragma once

#include "civ3/game/player.h"
#include "civ3/guest/native.h"

namespace civ3::players {

// The player has explored the tile (its bit of `explored`, counted in
// tiles_discovered) and is shown its overlays as they are now.
void reveal_tile(Player p, int32_t x, int32_t y);
// The player sees the tile through its units (visible[0]), its colonies,
// airfields, radar towers and outposts (visible[1]), its territory
// (visible[2]) or air reconnaissance (visible_by_recon), or no longer does.
void see_by_units(Player p, int32_t x, int32_t y);
void unsee_by_units(Player p, int32_t x, int32_t y);
void see_by_buildings(Player p, int32_t x, int32_t y);
void unsee_by_buildings(Player p, int32_t x, int32_t y);
void see_by_territory(Player p, int32_t x, int32_t y);
void unsee_by_territory(Player p, int32_t x, int32_t y);
void see_by_air_recon(Player p, int32_t x, int32_t y);
void unsee_by_air_recon(Player p, int32_t x, int32_t y);
// The player's bit of the tile's radar_cover, which only its radar towers
// set and clear: the defence bonus of the buildings at a place adds 25 for
// it.
void set_radar_cover(Player p, int32_t x, int32_t y);
void clear_radar_cover(Player p, int32_t x, int32_t y);
// Whether one of the player's buildings sees (x, y): a radar tower within
// the 25 tiles around it (neighbor_offset's first 25), and unless
// `radar_only` a colony or an airfield within the 9, or an outpost within
// the 25, or the 49 on mountains.
bool building_sees_tile(Player p, int32_t x, int32_t y, bool radar_only);
// Each of the player's units sees again, and the main screen's player's
// view is redrawn where the player is in the game.
void refresh_unit_sight(Player p);

} // namespace civ3::players

