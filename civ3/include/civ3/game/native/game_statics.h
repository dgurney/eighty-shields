#pragma once

#include "civ3/game/biq/unit_type.h"
#include "civ3/game/game.h"
#include "civ3/game/palace.h"
#include "civ3/game/score.h"
#include "civ3/guest/native.h"
#include "civ3/game/id_list.h"
#include "civ3/ui/advisors.h"

namespace civ3::game {

void dataio_only_destruct(rc::Cpu& c, DataIO self);
DataIO dataio_only_delete(rc::Cpu& c, DataIO self, uint32_t flags);

void spaceship_colors_initialize(rc::Cpu& c);
void spaceship_ready_colors_initialize(rc::Cpu& c);
void unread_spaceship_colors_initialize(rc::Cpu& c);
void unread_spaceship_ready_colors_initialize(rc::Cpu& c);
void save_guid_initialize(rc::Cpu& c);
uint32_t city_list_initialize(rc::Cpu& c);
uint32_t colony_list_initialize(rc::Cpu& c);
uint32_t airbase_list_initialize(rc::Cpu& c);
uint32_t radar_tower_list_initialize(rc::Cpu& c);
uint32_t outpost_list_initialize(rc::Cpu& c);
uint32_t victory_location_list_initialize(rc::Cpu& c);
uint32_t unit_list_initialize(rc::Cpu& c);
uint32_t deferred_deletions_initialize(rc::Cpu& c);
void deferred_deletions_destroy(rc::Cpu& c);
uint32_t tile_units_initialize(rc::Cpu& c);
uint32_t trivial_static_initialize(rc::Cpu& c);
void trivial_static_destroy(rc::Cpu& c);
uint32_t advisor_words_initialize(rc::Cpu& c);
uint32_t path_finder_initialize(rc::Cpu& c);
void advisor_words_destroy(rc::Cpu& c);
void path_finder_destroy(rc::Cpu& c);
uint32_t trade_net_initialize(rc::Cpu& c);
uint32_t stealth_target_candidates_initialize(rc::Cpu& c);
uint32_t players_initialize(rc::Cpu& c);
uint32_t cursor_sprites_initialize(rc::Cpu& c);
uint32_t palaces_initialize(rc::Cpu& c);
void palaces_destroy(rc::Cpu& c);
uint32_t remark_groups_initialize(rc::Cpu& c);
civ3::Game game_base_construct(rc::Cpu& c, civ3::Game g);
History history_construct(rc::Cpu& c, History self);
void history_clear(rc::Cpu& c, History self);
void history_destruct(rc::Cpu& c, civ3::History h);
civ3::Palace palace_construct(rc::Cpu& c, civ3::Palace p);
Game game_construct(rc::Cpu& c, Game self);
civ3::biq::IntVector int_vector_construct_empty(rc::Cpu& c, civ3::biq::IntVector v);
uint32_t unit_art_initialize(rc::Cpu& c);
uint32_t citizen_art_initialize(rc::Cpu& c);
uint32_t input_timer_initialize(rc::Cpu& c);
uint32_t lava_initialize(rc::Cpu& c);
uint32_t game_initialize(rc::Cpu& c);
uint32_t opengl_renderer_initialize(rc::Cpu& c);
uint32_t history_initialize(rc::Cpu& c);
uint32_t victory_status_initialize(rc::Cpu& c);
uint32_t static_palette_initialize(rc::Cpu& c);
uint32_t preferences_initialize(rc::Cpu& c);
uint32_t replay_city_tiles_initialize(rc::Cpu& c);
uint32_t flak_units_initialize(rc::Cpu& c);
uint32_t dummy_tile_initialize(rc::Cpu& c);
uint32_t campaign_record_initialize(rc::Cpu& c);
uint32_t replay_initialize(rc::Cpu& c);
uint32_t input_timer_destroy(rc::Cpu& c);
uint32_t lava_destroy(rc::Cpu& c);
void campaign_record_destroy(rc::Cpu& c);
void history_destroy(rc::Cpu& c);
void victory_status_destroy(rc::Cpu& c);
void static_palette_destroy(rc::Cpu& c);
uint32_t preferences_destroy(rc::Cpu& c);
uint32_t replay_city_tiles_destroy(rc::Cpu& c);
void replay_destroy(rc::Cpu& c);
void dummy_tile_destroy(rc::Cpu& c);
void trade_net_destroy(rc::Cpu& c);
void mp_join_initialize(rc::Cpu& c);

History history_delete(rc::Cpu& c, History self, uint32_t flags);

HistoryTurn history_turn_delete(rc::Cpu& c, HistoryTurn self, uint32_t flags);

AdvisorWords advisor_words_delete(rc::Cpu& c, AdvisorWords self, uint32_t flags);

IdList deferred_deletions_delete(rc::Cpu& c, IdList self, uint32_t flags);

} // namespace civ3::game

CIV3_NATIVE(cdecl, civ3::game::spaceship_colors_initialize, spaceship_colors_initialize);
CIV3_NATIVE(cdecl, civ3::game::spaceship_ready_colors_initialize, spaceship_ready_colors_initialize);
CIV3_NATIVE(cdecl, civ3::game::unread_spaceship_colors_initialize, unread_spaceship_colors_initialize);
CIV3_NATIVE(cdecl, civ3::game::unread_spaceship_ready_colors_initialize, unread_spaceship_ready_colors_initialize);
CIV3_NATIVE(cdecl, civ3::game::save_guid_initialize, save_guid_initialize);
CIV3_NATIVE(cdecl, civ3::game::city_list_initialize, city_list_initialize);
CIV3_NATIVE(cdecl, civ3::game::colony_list_initialize, colony_list_initialize);
CIV3_NATIVE(cdecl, civ3::game::airbase_list_initialize, airbase_list_initialize);
CIV3_NATIVE(cdecl, civ3::game::radar_tower_list_initialize, radar_tower_list_initialize);
CIV3_NATIVE(cdecl, civ3::game::outpost_list_initialize, outpost_list_initialize);
CIV3_NATIVE(cdecl, civ3::game::victory_location_list_initialize, victory_location_list_initialize);
CIV3_NATIVE(cdecl, civ3::game::unit_list_initialize, unit_list_initialize);
CIV3_NATIVE(cdecl, civ3::game::deferred_deletions_initialize, deferred_deletions_initialize);
CIV3_NATIVE(cdecl, civ3::game::deferred_deletions_destroy, deferred_deletions_destroy);
CIV3_NATIVE(cdecl, civ3::game::tile_units_initialize, tile_units_initialize);
CIV3_NATIVE(cdecl, civ3::game::trivial_static_initialize, trivial_static_initialize);
CIV3_NATIVE(cdecl, civ3::game::trivial_static_destroy, trivial_static_destroy);
CIV3_NATIVE(cdecl, civ3::game::advisor_words_initialize, advisor_words_initialize);
CIV3_NATIVE(cdecl, civ3::game::path_finder_initialize, path_finder_initialize);
CIV3_NATIVE(cdecl, civ3::game::advisor_words_destroy, advisor_words_destroy);
CIV3_NATIVE(cdecl, civ3::game::path_finder_destroy, path_finder_destroy);
CIV3_NATIVE(cdecl, civ3::game::trade_net_initialize, trade_net_initialize);
CIV3_NATIVE(cdecl, civ3::game::stealth_target_candidates_initialize, stealth_target_candidates_initialize);
CIV3_NATIVE(cdecl, civ3::game::players_initialize, players_initialize);
CIV3_NATIVE(cdecl, civ3::game::cursor_sprites_initialize, cursor_sprites_initialize);
CIV3_NATIVE(cdecl, civ3::game::palaces_initialize, palaces_initialize);
CIV3_NATIVE(cdecl, civ3::game::palaces_destroy, palaces_destroy);
CIV3_NATIVE(cdecl, civ3::game::remark_groups_initialize, remark_groups_initialize);
CIV3_NATIVE(thiscall, civ3::game::game_base_construct, game_base_construct);
CIV3_NATIVE(thiscall, civ3::game::history_construct, history_construct);
CIV3_NATIVE(thiscall, civ3::game::history_clear, history_clear);
CIV3_NATIVE(thiscall, civ3::game::history_destruct, history_destruct);
CIV3_NATIVE(thiscall, civ3::game::palace_construct, palace_construct);
CIV3_NATIVE(thiscall, civ3::game::game_construct, game_construct);
CIV3_NATIVE(thiscall, civ3::game::int_vector_construct_empty, int_vector_construct_empty);
CIV3_NATIVE(cdecl, civ3::game::unit_art_initialize, unit_art_initialize);
CIV3_NATIVE(cdecl, civ3::game::citizen_art_initialize, citizen_art_initialize);
CIV3_NATIVE(cdecl, civ3::game::input_timer_initialize, input_timer_initialize);
CIV3_NATIVE(cdecl, civ3::game::lava_initialize, lava_initialize);
CIV3_NATIVE(cdecl, civ3::game::game_initialize, game_initialize);
CIV3_NATIVE(cdecl, civ3::game::opengl_renderer_initialize, opengl_renderer_initialize);
CIV3_NATIVE(cdecl, civ3::game::history_initialize, history_initialize);
CIV3_NATIVE(cdecl, civ3::game::victory_status_initialize, victory_status_initialize);
CIV3_NATIVE(cdecl, civ3::game::static_palette_initialize, static_palette_initialize);
CIV3_NATIVE(cdecl, civ3::game::preferences_initialize, preferences_initialize);
CIV3_NATIVE(cdecl, civ3::game::replay_city_tiles_initialize, replay_city_tiles_initialize);
CIV3_NATIVE(cdecl, civ3::game::flak_units_initialize, flak_units_initialize);
CIV3_NATIVE(cdecl, civ3::game::dummy_tile_initialize, dummy_tile_initialize);
CIV3_NATIVE(cdecl, civ3::game::campaign_record_initialize, campaign_record_initialize);
CIV3_NATIVE(cdecl, civ3::game::replay_initialize, replay_initialize);
CIV3_NATIVE(cdecl, civ3::game::input_timer_destroy, input_timer_destroy);
CIV3_NATIVE(cdecl, civ3::game::lava_destroy, lava_destroy);
CIV3_NATIVE(cdecl, civ3::game::campaign_record_destroy, campaign_record_destroy);
CIV3_NATIVE(cdecl, civ3::game::history_destroy, history_destroy);
CIV3_NATIVE(cdecl, civ3::game::victory_status_destroy, victory_status_destroy);
CIV3_NATIVE(cdecl, civ3::game::static_palette_destroy, static_palette_destroy);
CIV3_NATIVE(cdecl, civ3::game::preferences_destroy, preferences_destroy);
CIV3_NATIVE(cdecl, civ3::game::replay_city_tiles_destroy, replay_city_tiles_destroy);
CIV3_NATIVE(cdecl, civ3::game::replay_destroy, replay_destroy);
CIV3_NATIVE(cdecl, civ3::game::dummy_tile_destroy, dummy_tile_destroy);
CIV3_NATIVE(cdecl, civ3::game::trade_net_destroy, trade_net_destroy);
CIV3_NATIVE(cdecl, civ3::game::mp_join_initialize, mp_join_initialize);
CIV3_NATIVE(thiscall, civ3::game::dataio_only_destruct, dataio_only_destruct);
CIV3_NATIVE(thiscall, civ3::game::dataio_only_delete, dataio_only_delete);
CIV3_NATIVE(thiscall, civ3::game::history_delete, history_delete);
CIV3_NATIVE(thiscall, civ3::game::history_turn_delete, history_turn_delete);
CIV3_NATIVE(thiscall, civ3::game::advisor_words_delete, advisor_words_delete);
CIV3_NATIVE(thiscall, civ3::game::deferred_deletions_delete, deferred_deletions_delete);
