#pragma once

#include "civ3/game/unit.h"
#include "civ3/game/city.h"
#include "civ3/game/game.h"
#include "civ3/game/hall_of_fame.h"
#include "civ3/game/player.h"
#include "civ3/guest/native.h"
#include "civ3/guest/word.h"

namespace civ3::game {


Date* date_construct_turn(Date* self, int32_t turn);
Espionage* espionage_construct(Espionage* self, int32_t kind);

void city_list_destroy();
void colony_list_destroy();
void airbase_list_destroy();
void radar_tower_list_destroy();
void outpost_list_destroy();
void victory_location_list_destroy();
void unit_list_destroy();
void tile_units_destroy();
void players_destroy();
civ3::Word game_destroy();
uint32_t opengl_renderer_destroy();

DataIO* dataio_delete(DataIO* self, uint32_t flags);
uint32_t player_hash_too_full(PlayerHash* self);
} // namespace civ3::game
