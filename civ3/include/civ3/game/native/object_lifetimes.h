#pragma once

#include "civ3/game/unit.h"
#include "civ3/game/city.h"
#include "civ3/game/game.h"
#include "civ3/game/hall_of_fame.h"
#include "civ3/ui/scenario_art.h"
#include "civ3/game/player.h"
#include "civ3/guest/native.h"
#include "civ3/guest/word.h"

namespace civ3::game {

void list_item_destruct(rc::Cpu& c, IdItem self);
IdItem list_item_delete(rc::Cpu& c, IdItem self, uint32_t flags);
void citizens_list_destruct(rc::Cpu& c, IdList self);
IdList citizens_list_delete(rc::Cpu& c, IdList self, uint32_t flags);
IdList city_id_list_delete(rc::Cpu& c, IdList self, uint32_t flags);
IdList colony_list_delete(rc::Cpu& c, IdList self, uint32_t flags);
IdList airbase_list_delete(rc::Cpu& c, IdList self, uint32_t flags);
IdList outpost_list_delete(rc::Cpu& c, IdList self, uint32_t flags);
IdList radar_tower_list_delete(rc::Cpu& c, IdList self, uint32_t flags);
IdList victory_location_list_delete(rc::Cpu& c, IdList self, uint32_t flags);
IdList unit_list_delete(rc::Cpu& c, IdList self, uint32_t flags);
TileUnits tile_units_delete(rc::Cpu& c, TileUnits self, uint32_t flags);
TripleNode triple_node_delete(rc::Cpu& c, TripleNode self, uint32_t flags);
TripleList triple_list_delete(rc::Cpu& c, TripleList self, uint32_t flags);

Date date_construct_turn(rc::Cpu& c, Date self, int32_t turn);
civ3::Word game_base_destruct(rc::Cpu& c, Game self);
civ3::Word game_destruct(rc::Cpu& c, Game self);
Game game_base_delete(rc::Cpu& c, Game self, uint32_t flags);
Game game_delete(rc::Cpu& c, Game self, uint32_t flags);
Espionage espionage_construct(rc::Cpu& c, Espionage self, int32_t kind);


uint32_t citizen_destruct(rc::Cpu& c, Citizen self);
civ3::Word city_buildings_destruct(rc::Cpu& c, CityBuildings self);
uint32_t city_population_record_size(rc::Cpu& c, civ3::CityPopulation p);
uint32_t city_population_write(rc::Cpu& c, civ3::CityPopulation p, gaddr<void> bytes);
void city_list_destroy(rc::Cpu& c);
void colony_list_destroy(rc::Cpu& c);
void airbase_list_destroy(rc::Cpu& c);
void radar_tower_list_destroy(rc::Cpu& c);
void outpost_list_destroy(rc::Cpu& c);
void victory_location_list_destroy(rc::Cpu& c);
void unit_list_destroy(rc::Cpu& c);
void tile_units_destroy(rc::Cpu& c);
void players_destroy(rc::Cpu& c);
void cursor_sprites_destroy(rc::Cpu& c);
civ3::Word game_destroy(rc::Cpu& c);
uint32_t opengl_renderer_destroy(rc::Cpu& c);
civ3::Word player_hash_destruct(rc::Cpu& c, PlayerHash self);
CitizenArt citizen_art_construct(rc::Cpu& c, CitizenArt self);
void citizen_art_destruct(rc::Cpu& c, CitizenArt self);
uint32_t citizen_art_destroy(rc::Cpu& c);
civ3::Word city_base_destruct(rc::Cpu& c, civ3::City city);
civ3::Word city_destruct(rc::Cpu& c, civ3::City city);

Citizen citizen_delete(rc::Cpu& c, Citizen self, uint32_t flags);
CityBuildings city_buildings_delete(rc::Cpu& c, CityBuildings self, uint32_t flags);
CityPopulation city_population_delete(rc::Cpu& c, CityPopulation self, uint32_t flags);
Culture culture_delete(rc::Cpu& c, Culture self, uint32_t flags);
DataIO dataio_delete(rc::Cpu& c, DataIO self, uint32_t flags);
PlayerHash player_hash_delete(rc::Cpu& c, PlayerHash self, uint32_t flags);
Espionage espionage_delete(rc::Cpu& c, Espionage self, uint32_t flags);
CampaignScreen campaign_screen_delete(rc::Cpu& c, CampaignScreen self, uint32_t flags);
CitizenArt citizen_art_delete(rc::Cpu& c, CitizenArt self, uint32_t flags);
City city_base_delete(rc::Cpu& c, City self, uint32_t flags);
City city_delete(rc::Cpu& c, City self, uint32_t flags);
uint32_t city_population_destruct(rc::Cpu& c, CityPopulation self);
uint32_t culture_destruct(rc::Cpu& c, Culture self);
uint32_t espionage_destruct(rc::Cpu& c, Espionage self);
Citizen citizen_item_delete(rc::Cpu& c, IdItem part, uint32_t flags);
City city_item_delete(rc::Cpu& c, IdItem part, uint32_t flags);
CampaignScreen campaign_screen_part_delete(rc::Cpu& c, Surface part, uint32_t flags);
Unit unit_item_delete(rc::Cpu& c, IdItem part, int32_t flags);
PlayerHash player_hash_base_delete(rc::Cpu& c, PlayerHash self, uint32_t flags);
uint32_t player_hash_too_full(rc::Cpu&, PlayerHash self);
uint32_t player_hash_too_sparse(rc::Cpu&, PlayerHash self);
uint32_t player_hash_key_index(rc::Cpu&, PlayerHash self, uint32_t key);
} // namespace civ3::game

CIV3_NATIVE(thiscall, civ3::game::citizen_destruct, citizen_destruct);
CIV3_NATIVE(thiscall, civ3::game::city_buildings_destruct, city_buildings_destruct);
CIV3_NATIVE(thiscall, civ3::game::city_population_record_size, city_population_record_size);
CIV3_NATIVE(thiscall, civ3::game::city_population_write, city_population_write);
CIV3_NATIVE(cdecl, civ3::game::city_list_destroy, city_list_destroy);
CIV3_NATIVE(cdecl, civ3::game::colony_list_destroy, colony_list_destroy);
CIV3_NATIVE(cdecl, civ3::game::airbase_list_destroy, airbase_list_destroy);
CIV3_NATIVE(cdecl, civ3::game::radar_tower_list_destroy, radar_tower_list_destroy);
CIV3_NATIVE(cdecl, civ3::game::outpost_list_destroy, outpost_list_destroy);
CIV3_NATIVE(cdecl, civ3::game::victory_location_list_destroy, victory_location_list_destroy);
CIV3_NATIVE(cdecl, civ3::game::unit_list_destroy, unit_list_destroy);
CIV3_NATIVE(cdecl, civ3::game::tile_units_destroy, tile_units_destroy);
CIV3_NATIVE(cdecl, civ3::game::players_destroy, players_destroy);
CIV3_NATIVE(cdecl, civ3::game::cursor_sprites_destroy, cursor_sprites_destroy);
CIV3_NATIVE(cdecl, civ3::game::game_destroy, game_destroy);
CIV3_NATIVE(cdecl, civ3::game::opengl_renderer_destroy, opengl_renderer_destroy);
CIV3_NATIVE(thiscall, civ3::game::player_hash_destruct, player_hash_destruct);
CIV3_NATIVE(thiscall, civ3::game::citizen_art_construct, citizen_art_construct);
CIV3_NATIVE(thiscall, civ3::game::citizen_art_destruct, citizen_art_destruct);
CIV3_NATIVE(cdecl, civ3::game::citizen_art_destroy, citizen_art_destroy);
CIV3_NATIVE(thiscall, civ3::game::city_base_destruct, city_base_destruct);
CIV3_NATIVE(thiscall, civ3::game::city_destruct, city_destruct);
CIV3_NATIVE(thiscall, civ3::game::list_item_destruct, list_item_destruct);
CIV3_NATIVE(thiscall, civ3::game::list_item_delete, list_item_delete);
CIV3_NATIVE(thiscall, civ3::game::citizens_list_destruct, citizens_list_destruct);
CIV3_NATIVE(thiscall, civ3::game::citizens_list_delete, citizens_list_delete);
CIV3_NATIVE(thiscall, civ3::game::city_id_list_delete, city_id_list_delete);
CIV3_NATIVE(thiscall, civ3::game::colony_list_delete, colony_list_delete);
CIV3_NATIVE(thiscall, civ3::game::airbase_list_delete, airbase_list_delete);
CIV3_NATIVE(thiscall, civ3::game::outpost_list_delete, outpost_list_delete);
CIV3_NATIVE(thiscall, civ3::game::radar_tower_list_delete, radar_tower_list_delete);
CIV3_NATIVE(thiscall, civ3::game::victory_location_list_delete, victory_location_list_delete);
CIV3_NATIVE(thiscall, civ3::game::unit_list_delete, unit_list_delete);
CIV3_NATIVE(thiscall, civ3::game::tile_units_delete, tile_units_delete);
CIV3_NATIVE(thiscall, civ3::game::triple_node_delete, triple_node_delete);
CIV3_NATIVE(thiscall, civ3::game::triple_list_delete, triple_list_delete);
CIV3_NATIVE(thiscall, civ3::game::espionage_construct, espionage_construct);
CIV3_NATIVE(thiscall, civ3::game::date_construct_turn, date_construct_turn);
CIV3_NATIVE(thiscall, civ3::game::game_base_destruct, game_base_destruct);
CIV3_NATIVE(thiscall, civ3::game::game_destruct, game_destruct);
CIV3_NATIVE(thiscall, civ3::game::game_base_delete, game_base_delete);
CIV3_NATIVE(thiscall, civ3::game::game_delete, game_delete);
CIV3_NATIVE(thiscall, civ3::game::citizen_delete, citizen_delete);
CIV3_NATIVE(thiscall, civ3::game::city_buildings_delete, city_buildings_delete);
CIV3_NATIVE(thiscall, civ3::game::city_population_delete, city_population_delete);
CIV3_NATIVE(thiscall, civ3::game::culture_delete, culture_delete);
CIV3_NATIVE(thiscall, civ3::game::dataio_delete, dataio_delete);
CIV3_NATIVE(thiscall, civ3::game::player_hash_delete, player_hash_delete);
CIV3_NATIVE(thiscall, civ3::game::espionage_delete, espionage_delete);
CIV3_NATIVE(thiscall, civ3::game::campaign_screen_delete, campaign_screen_delete);
CIV3_NATIVE(thiscall, civ3::game::citizen_art_delete, citizen_art_delete);
CIV3_NATIVE(thiscall, civ3::game::city_base_delete, city_base_delete);
CIV3_NATIVE(thiscall, civ3::game::city_delete, city_delete);
CIV3_NATIVE(thiscall, civ3::game::city_population_destruct, city_population_destruct);
CIV3_NATIVE(thiscall, civ3::game::culture_destruct, culture_destruct);
CIV3_NATIVE(thiscall, civ3::game::espionage_destruct, espionage_destruct);
CIV3_NATIVE(thiscall, civ3::game::citizen_item_delete, citizen_item_delete);
CIV3_NATIVE(thiscall, civ3::game::city_item_delete, city_item_delete);
CIV3_NATIVE(thiscall, civ3::game::campaign_screen_part_delete, campaign_screen_part_delete);
CIV3_NATIVE(thiscall, civ3::game::unit_item_delete, unit_item_delete);
CIV3_NATIVE(thiscall, civ3::game::player_hash_base_delete, player_hash_base_delete);
CIV3_NATIVE(thiscall, civ3::game::player_hash_too_full, player_hash_too_full);
CIV3_NATIVE(thiscall, civ3::game::player_hash_too_sparse, player_hash_too_sparse);
CIV3_NATIVE(thiscall, civ3::game::player_hash_key_index, player_hash_key_index);
