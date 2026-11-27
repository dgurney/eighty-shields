#pragma once

#include "civ3/game/biq/unit_type.h"
#include "civ3/game/game.h"
#include "civ3/game/palace.h"
#include "civ3/game/score.h"
#include "civ3/guest/native.h"
#include "civ3/game/id_list.h"
#include "civ3/ui/advisors.h"

namespace civ3::game {

void dataio_only_destruct(DataIO self);
DataIO dataio_only_delete(DataIO self, uint32_t flags);

void spaceship_colors_initialize();
void spaceship_ready_colors_initialize();
void unread_spaceship_colors_initialize();
void unread_spaceship_ready_colors_initialize();
void save_guid_initialize();
uint32_t city_list_initialize();
uint32_t colony_list_initialize();
uint32_t airbase_list_initialize();
uint32_t radar_tower_list_initialize();
uint32_t outpost_list_initialize();
uint32_t victory_location_list_initialize();
uint32_t unit_list_initialize();
uint32_t deferred_deletions_initialize();
void deferred_deletions_destroy();
uint32_t tile_units_initialize();
uint32_t trivial_static_initialize();
void trivial_static_destroy();
uint32_t advisor_words_initialize();
uint32_t path_finder_initialize();
void advisor_words_destroy();
void path_finder_destroy();
uint32_t trade_net_initialize();
uint32_t stealth_target_candidates_initialize();
uint32_t players_initialize();
uint32_t cursor_sprites_initialize();
uint32_t palaces_initialize();
void palaces_destroy();
uint32_t remark_groups_initialize();
civ3::Game game_base_construct(civ3::Game g);
History history_construct(History self);
void history_clear(History self);
void history_destruct(civ3::History h);
civ3::Palace palace_construct(civ3::Palace p);
Game game_construct(Game self);
civ3::biq::IntVector int_vector_construct_empty(civ3::biq::IntVector v);
uint32_t unit_art_initialize();
uint32_t citizen_art_initialize();
uint32_t input_timer_initialize();
uint32_t lava_initialize();
uint32_t game_initialize();
uint32_t opengl_renderer_initialize();
uint32_t history_initialize();
uint32_t victory_status_initialize();
uint32_t static_palette_initialize();
uint32_t preferences_initialize();
uint32_t replay_city_tiles_initialize();
uint32_t flak_units_initialize();
uint32_t dummy_tile_initialize();
uint32_t campaign_record_initialize();
uint32_t replay_initialize();
uint32_t input_timer_destroy();
uint32_t lava_destroy();
void campaign_record_destroy();
void history_destroy();
void victory_status_destroy();
void static_palette_destroy();
uint32_t preferences_destroy();
uint32_t replay_city_tiles_destroy();
void replay_destroy();
void dummy_tile_destroy();
void trade_net_destroy();
void mp_join_initialize();

History history_delete(History self, uint32_t flags);

HistoryTurn history_turn_delete(HistoryTurn self, uint32_t flags);

AdvisorWords advisor_words_delete(AdvisorWords self, uint32_t flags);

IdList deferred_deletions_delete(IdList self, uint32_t flags);

} // namespace civ3::game

