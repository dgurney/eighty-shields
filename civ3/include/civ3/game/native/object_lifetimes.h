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

void list_item_destruct(IdItem self);
IdItem list_item_delete(IdItem self, uint32_t flags);
void citizens_list_destruct(IdList self);
IdList citizens_list_delete(IdList self, uint32_t flags);
IdList city_id_list_delete(IdList self, uint32_t flags);
IdList colony_list_delete(IdList self, uint32_t flags);
IdList airbase_list_delete(IdList self, uint32_t flags);
IdList outpost_list_delete(IdList self, uint32_t flags);
IdList radar_tower_list_delete(IdList self, uint32_t flags);
IdList victory_location_list_delete(IdList self, uint32_t flags);
IdList unit_list_delete(IdList self, uint32_t flags);
TileUnits tile_units_delete(TileUnits self, uint32_t flags);
TripleNode triple_node_delete(TripleNode self, uint32_t flags);
TripleList triple_list_delete(TripleList self, uint32_t flags);

Date date_construct_turn(Date self, int32_t turn);
civ3::Word game_base_destruct(Game self);
civ3::Word game_destruct(Game self);
Game game_base_delete(Game self, uint32_t flags);
Game game_delete(Game self, uint32_t flags);
Espionage espionage_construct(Espionage self, int32_t kind);

uint32_t citizen_destruct(Citizen self);
civ3::Word city_buildings_destruct(CityBuildings self);
uint32_t city_population_record_size(civ3::CityPopulation p);
uint32_t city_population_write(civ3::CityPopulation p, gaddr<void> bytes);
void city_list_destroy();
void colony_list_destroy();
void airbase_list_destroy();
void radar_tower_list_destroy();
void outpost_list_destroy();
void victory_location_list_destroy();
void unit_list_destroy();
void tile_units_destroy();
void players_destroy();
void cursor_sprites_destroy();
civ3::Word game_destroy();
uint32_t opengl_renderer_destroy();
civ3::Word player_hash_destruct(PlayerHash self);
CitizenArt citizen_art_construct(CitizenArt self);
void citizen_art_destruct(CitizenArt self);
uint32_t citizen_art_destroy();
civ3::Word city_base_destruct(civ3::City city);
civ3::Word city_destruct(civ3::City city);

Citizen citizen_delete(Citizen self, uint32_t flags);
CityBuildings city_buildings_delete(CityBuildings self, uint32_t flags);
CityPopulation city_population_delete(CityPopulation self, uint32_t flags);
Culture culture_delete(Culture self, uint32_t flags);
DataIO dataio_delete(DataIO self, uint32_t flags);
PlayerHash player_hash_delete(PlayerHash self, uint32_t flags);
Espionage espionage_delete(Espionage self, uint32_t flags);
CampaignScreen campaign_screen_delete(CampaignScreen self, uint32_t flags);
CitizenArt citizen_art_delete(CitizenArt self, uint32_t flags);
City city_base_delete(City self, uint32_t flags);
City city_delete(City self, uint32_t flags);
uint32_t city_population_destruct(CityPopulation self);
uint32_t culture_destruct(Culture self);
uint32_t espionage_destruct(Espionage self);
Citizen citizen_item_delete(IdItem part, uint32_t flags);
City city_item_delete(IdItem part, uint32_t flags);
CampaignScreen campaign_screen_part_delete(Surface part, uint32_t flags);
Unit unit_item_delete(IdItem part, int32_t flags);
PlayerHash player_hash_base_delete(PlayerHash self, uint32_t flags);
uint32_t player_hash_too_full(PlayerHash self);
uint32_t player_hash_too_sparse(PlayerHash self);
uint32_t player_hash_key_index(PlayerHash self, uint32_t key);
} // namespace civ3::game

