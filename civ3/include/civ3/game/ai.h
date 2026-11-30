// AI evaluations and decision routines for cities, workers, production, and units.
#pragma once

#include "civ3/game/city.h"
#include "civ3/game/game.h"
#include "civ3/game/player.h"
#include "civ3/game/tile.h"
#include "civ3/game/unit.h"
#include "civ3/guest/native.h"

namespace civ3::ai {

// Value of (x, y) as a city site for `player` (-1 if invalid, >0 if valid).
// `details`, when non-null, receives the 11 dwords of last-tile yields and counts.
int32_t city_site_value(Game* game, int32_t x, int32_t y, int32_t player, bool fussy, gaddr<int32_t> details);

} // namespace civ3::ai

namespace civ3::cities {

// Worker automation: terrain-change payoff, irrigation vs. mining preference,
// job selection for a tile, and best city-radius tile (1..20, or 0 for none).
bool terraform_pays(City* city, int32_t x, int32_t y, int32_t kind, int32_t to, bool exact);
bool prefers_irrigation(City* city, int32_t x, int32_t y, int32_t kind, uint32_t exact);
int32_t instruct_worker(City* city, int32_t x, int32_t y, uint32_t exact, Unit* unit);
int32_t best_worker_tile(City* city, Unit* unit, uint32_t exact);

// Production selection and unit-type evaluations.
void choose_production(City* city, CityOrder* out);
void cheapest_defender_order(City* city, CityOrder* out);
int32_t luxury_faces(City* city, bool marketplace);
void ai_set_production(City* city, uint32_t ask);
int32_t defenders_short(City* city, int32_t type);
int32_t unit_value(City* city, int32_t type);
int32_t best_attacker(City* city);
int32_t best_defender(City* city, uint32_t draftable, uint32_t offence);
int32_t best_warship(City* city);
void build_costliest(City* city);
int32_t defenders_wanted(City* city);

// Per-turn AI city management: selling obsoleted buildings and managing defence/drafts/rushes/upgrades.
void sell_replaced(City* city);
void ai_manage(City* city);

} // namespace civ3::cities

namespace civ3::players {

bool landmass_has_site(Player* p, int32_t landmass);
int32_t workers_at(Player* p, int32_t x, int32_t y);
int32_t route_workers_to(Player* p, int32_t x, int32_t y);
int32_t route_workers_to_city_on(Player* p, uint32_t owner, int32_t landmass);
// Visible enemy bombers whose range reaches this player's nearest city.
int32_t raiders_in_range(Player* p);
int32_t units_of_strategy_on(Player* p, int32_t strategy, int32_t landmass);
// Highest naval ship count (ability 0x10; armed = ability 0x14) among human rivals.
int32_t rivals_navy(Player* p, uint32_t armed);

} // namespace civ3::players

namespace civ3::units {

// Whether no other friendly settler or settler-carrying transport targets within 5 tiles of (x, y).
bool site_unclaimed(Unit* u, int32_t x, int32_t y);
void ai_move_settler(Unit* u);
void ai_move_terraformer(Unit* u);

// Unit turn dispatch (returns true if the unit died) and order execution.
bool ai_dispatch(Unit* u);
bool take_order(Unit* u, int32_t state);

// Nearest undefended friendly airbase / radar tower on the landmass within `turns` (first-step direction or 0).
int32_t ai_seek_airbase(Unit* u, int32_t turns);
int32_t ai_seek_radar_tower(Unit* u, int32_t turns);

// Friendly unhurt air transport on (x, y) carrying the most, and boarding the fullest army on the tile.
Unit* ai_find_carrier(Unit* u, int32_t x, int32_t y);
bool ai_board_here(Unit* u);

// Fortifying to wait for ready/healing escorts, and moving to the highest-valued reachable tile within 4.
bool ai_wait_for_ready_escorts(Unit* u);
bool ai_wait_for_escorts(Unit* u);
bool ai_seek_best_tile(Unit* u);

bool ai_can_form_army(Unit* u);
bool ai_can_start_science_age(Unit* u);
void wake_passengers(Unit* u);

// Escort logic, sacrifice check, pillaging, and transport boarding.
bool ai_escort(Unit* u);
bool ai_can_sacrifice(Unit* u, uint32_t in_city);
bool escort_released(Unit* u, int32_t x, int32_t y);
int32_t escorts_needed(Unit* u);
int32_t escort_worth(Unit* u);
int32_t escort_strength(Unit* u);
bool has_enough_escorts(Unit* u);
void escorts_with_it(Unit* u, gaddr<uint8_t> any, gaddr<uint8_t> moving);
void ai_pillage_at(Unit* u, int32_t x, int32_t y);
bool takes_aboard(Unit* transport, Unit* u);
Unit* find_transport(Unit* u, int32_t x, int32_t y);

int32_t ai_pillage_value(Unit* u, int32_t x, int32_t y);
int32_t ai_bombard_value(Unit* u, int32_t x, int32_t y, uint32_t unread);

// Landmass searches within `turns` for a city, victory location, or colony (direction or 0).
int32_t ai_seek_city(Unit* u, uint32_t own, int32_t turns);
int32_t ai_seek_victory_location(Unit* u, uint32_t own, int32_t turns);
int32_t seek_colony(Unit* u, uint32_t own, int32_t turns);
bool ai_go_to_capital(Unit* u);
bool ai_take_captive_home(Unit* u);
bool seek_escortee(Unit* u, int32_t s, uint32_t slower, uint32_t away, uint32_t loaded);

// Worker jobs taken on by non-worker units.
bool ai_work(Unit* u, uint32_t unread);
bool ai_work_order(Unit* u, int32_t state, gaddr<City*> shared);
bool ai_work_city_tile(Unit* u, gaddr<City*> shared);
bool ai_work_resource_route(Unit* u, gaddr<City*> shared);
bool ai_work_fortress(Unit* u, gaddr<City*> shared);

// Land unit strategy move functions.
void ai_barbarian(Unit* u);
void ai_offence(Unit* u);
void ai_defence(Unit* u);
void ai_army(Unit* u);
void ai_move_artillery(Unit* u);
void ai_explore(Unit* u);
void ai_move_leader(Unit* u);
void ai_king(Unit* u);

// Missile, nuclear, and airdrop evaluations and move functions.
int32_t ai_nuke_value(Unit* u, City* city, uint32_t checked);
void ai_cruise_missile(Unit* u);
void ai_nuke(Unit* u);
void ai_icbm(Unit* u);
int32_t ai_airdrop_value(Unit* u, int32_t x, int32_t y);

// Naval and air evaluations and move functions.
int32_t ai_air_threat_at(Unit* u, int32_t x, int32_t y);
int32_t ai_air_danger_at(Unit* u, int32_t x, int32_t y);
bool ai_holds_near_city(Unit* u, City* city);
bool ai_can_drop_at(Unit* u, int32_t x, int32_t y, bool passengers);
int32_t ai_strike_value(Unit* u, int32_t x, int32_t y);
void ai_air_transport(Unit* u);
civ3::MapBuilding* ai_captive_home(Unit* u);
void ai_air_defence(Unit* u);
void ai_air_bombard(Unit* u);
void ai_carrier(Unit* u);
void ai_naval_missile(Unit* u);
void ai_naval_power(Unit* u);
void ai_naval_transport(Unit* u);

// Defender strength as weighed by the AI (HP, fortification, and defence).
int32_t defender_strength(Unit* u);

} // namespace civ3::units
