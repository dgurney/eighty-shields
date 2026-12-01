#pragma once

#include "civ3/game/biq/unit_type.h"
#include "civ3/game/game.h"
#include "civ3/game/palace.h"
#include "civ3/game/score.h"
#include "civ3/by_value.h"
#include "civ3/game/id_list.h"

namespace civ3 { struct GameState; }

namespace civ3::game {


void save_guid_initialize(GameState&);
uint32_t city_list_initialize(GameState&);
uint32_t colony_list_initialize(GameState&);
uint32_t airbase_list_initialize(GameState&);
uint32_t radar_tower_list_initialize(GameState&);
uint32_t outpost_list_initialize(GameState&);
uint32_t victory_location_list_initialize(GameState&);
uint32_t unit_list_initialize(GameState&);
uint32_t deferred_deletions_initialize(GameState&);
void deferred_deletions_destroy();
uint32_t tile_units_initialize(GameState&);
uint32_t trivial_static_initialize();
void trivial_static_destroy();
uint32_t path_finder_initialize(GameState&);
void path_finder_destroy();
uint32_t trade_net_initialize(GameState&);
uint32_t stealth_target_candidates_initialize(GameState&);
uint32_t players_initialize(GameState&);
uint32_t palaces_initialize(GameState&);
void palaces_destroy();
uint32_t remark_groups_initialize(GameState&);
uint32_t unit_art_initialize();
uint32_t input_timer_initialize(GameState&);
uint32_t lava_initialize(GameState&);
uint32_t game_initialize(GameState&);
uint32_t opengl_renderer_initialize();
uint32_t history_initialize(GameState&);
uint32_t static_palette_initialize();
uint32_t replay_city_tiles_initialize(GameState&);
uint32_t flak_units_initialize(GameState&);
uint32_t dummy_tile_initialize(GameState&);
uint32_t campaign_record_initialize(GameState&);
uint32_t replay_initialize(GameState&);
void input_timer_destroy();
uint32_t lava_destroy();
void campaign_record_destroy();
void history_destroy();
void static_palette_destroy();
uint32_t replay_city_tiles_destroy();
void replay_destroy();
void dummy_tile_destroy();
void trade_net_destroy();

} // namespace civ3::game
