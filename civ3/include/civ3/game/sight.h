#pragma once

#include "civ3/game/player.h"
#include "civ3/guest/native.h"

namespace civ3::players {

void reveal_tile(Player* p, int32_t x, int32_t y);
void see_by_units(Player* p, int32_t x, int32_t y);
void unsee_by_units(Player* p, int32_t x, int32_t y);
void see_by_buildings(Player* p, int32_t x, int32_t y);
void unsee_by_buildings(Player* p, int32_t x, int32_t y);
void see_by_territory(Player* p, int32_t x, int32_t y);
void unsee_by_territory(Player* p, int32_t x, int32_t y);
void see_by_air_recon(Player* p, int32_t x, int32_t y);
void unsee_by_air_recon(Player* p, int32_t x, int32_t y);
void set_radar_cover(Player* p, int32_t x, int32_t y);
void clear_radar_cover(Player* p, int32_t x, int32_t y);
bool building_sees_tile(Player* p, int32_t x, int32_t y, bool radar_only);
void refresh_unit_sight(Player* p);

} // namespace civ3::players
