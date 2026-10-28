// The AI's choices (docs/re/players.md, "The AI's city sites"; #211): the
// value of a city's site, its settlers, its workers, its production and the
// rest of the units' and cities' AI as they are hand-written. The player's
// evaluations are in player.h.
#pragma once

#include "civ3/game/city.h"
#include "civ3/game/game.h"
#include "civ3/game/player.h"
#include "civ3/game/unit.h"
#include "civ3/native.h"

namespace civ3::ai {

// A tile's value as a site for the player's city (-1 for none), above 0
// for a site; `fussy` for a new game's and a start's sites [guess].
// `details`, where not null, takes the eleven dwords of the last tile's
// yields and the counts (civ3/game/ai_city_sites.cpp).
int32_t city_site_value(rc::Cpu& c, Game game, int32_t x, int32_t y, int32_t player, bool fussy, gaddr<int32_t> details);

} // namespace civ3::ai

namespace civ3::cities {

// The workers' automation (civ3/game/ai_workers.cpp): whether changing
// (x, y)'s terrain from `kind` to `to` pays (`exact`: beats or matches what
// it yields, else doubles it), whether irrigating it pays more than mining
// it (`kind` unread; `exact` as the terrain's, its low byte), the job a
// worker should do there as its state (the city's slot 0x3c) and the tile
// of the city's area it should go to, 1 to 20, or 0 (slot 0x40).
bool terraform_pays(rc::Cpu& c, City city, int32_t x, int32_t y, int32_t kind, int32_t to, bool exact);
bool prefers_irrigation(rc::Cpu& c, City city, int32_t x, int32_t y, int32_t kind, uint32_t exact);
int32_t instruct_worker(rc::Cpu& c, City city, int32_t x, int32_t y, uint32_t exact, Unit unit);
int32_t best_worker_tile(rc::Cpu& c, City city, Unit unit, uint32_t exact);

// The production choice (civ3/game/ai_production.cpp): what it should
// build, into `out` (C3X's City_ai_choose_production); its slot 0x58, which
// sets it (the cheapest defender first where `ask`'s low byte is set and it
// has none); the defenders of a unit type's kind it lacks (-1 for any); a
// unit type's worth; its slots 0x1c, 0x20 and 0x24, the cheapest of the
// best attackers, defenders (aircraft of ability 9 by `aircraft`'s low
// byte, attackers too by `offence`'s) and ships of strategy 8 it can build,
// or -1; slot 0x50, which sets its production to the costliest it can
// build; and slot 0x5c, the defenders it wants.
void choose_production(rc::Cpu& c, City city, gaddr<CityOrder> out);
void ai_set_production(rc::Cpu& c, City city, uint32_t ask);
int32_t defenders_short(rc::Cpu& c, City city, int32_t type);
int32_t unit_value(rc::Cpu& c, City city, int32_t type);
int32_t best_attacker(rc::Cpu& c, City city);
int32_t best_defender(rc::Cpu& c, City city, uint32_t aircraft, uint32_t offence);
int32_t best_warship(rc::Cpu& c, City city);
void build_costliest(rc::Cpu& c, City city);
int32_t defenders_wanted(rc::Cpu& c, City city);
// An AI city's turn (civ3/game/ai_city_turn.cpp): its slot 0x14, which
// sells the improvements a better one replaces, and slot 0x18, its
// defence, drafts, rushes and upgrades.
void sell_replaced(rc::Cpu& c, City city);
void ai_manage(rc::Cpu& c, City city);

} // namespace civ3::cities

namespace civ3::players {

// Whether a tile of the landmass is a site for the player's city.
bool landmass_has_site(rc::Cpu& c, Player p, int32_t landmass);
// Its terraformers on (x, y) or bound for it; its workers building a route
// to (x, y); and its terraformers building a road or railroad to a city of
// `owner` on the landmass.
int32_t workers_at(rc::Cpu& c, Player p, int32_t x, int32_t y);
int32_t route_workers_to(rc::Cpu& c, Player p, int32_t x, int32_t y);
int32_t route_workers_to_city_on(rc::Cpu& c, Player p, uint32_t owner, int32_t landmass);
// The enemies' bombers it sees whose range reaches its nearest city; its
// units of a strategy on a landmass (in a network game a person's in their
// own way); and the most ships of ability 0x10 a rival played by a person
// has, of ability 0x14 or not by `armed`'s low byte.
int32_t raiders_in_range(rc::Cpu& c, Player p);
int32_t units_of_strategy_on(rc::Cpu& c, Player p, int32_t strategy, int32_t landmass);
int32_t rivals_navy(rc::Cpu& c, Player p, uint32_t armed);

} // namespace civ3::players

namespace civ3::units {

// Whether no other unit of its owner that founds cities, or carries one,
// has a target within 5 tiles of (x, y); and the settlers' move function
// (strategy bit 13).
bool site_unclaimed(rc::Cpu& c, Unit u, int32_t x, int32_t y);
void ai_move_settler(rc::Cpu& c, Unit u);
// The terraformers' move function (strategy bit 12).
void ai_move_terraformer(rc::Cpu& c, Unit u);

} // namespace civ3::units

CIV3_NATIVE(thiscall, civ3::ai::city_site_value, game_city_site_ok);
CIV3_NATIVE(thiscall, civ3::players::landmass_has_site, player_landmass_has_site);
CIV3_NATIVE(thiscall, civ3::units::site_unclaimed, unit_site_unclaimed);
CIV3_NATIVE(thiscall, civ3::units::ai_move_settler, unit_ai_move_settler);
CIV3_NATIVE(thiscall, civ3::cities::terraform_pays, city_ai_terraform_pays);
CIV3_NATIVE(thiscall, civ3::cities::prefers_irrigation, city_ai_prefers_irrigation);
CIV3_NATIVE(thiscall, civ3::cities::instruct_worker, city_instruct_worker);
CIV3_NATIVE(thiscall, civ3::cities::best_worker_tile, city_best_worker_tile);
CIV3_NATIVE(thiscall, civ3::players::workers_at, player_workers_at);
CIV3_NATIVE(thiscall, civ3::players::route_workers_to, player_route_workers_to);
CIV3_NATIVE(thiscall, civ3::players::route_workers_to_city_on, player_route_workers_to_city_on);
CIV3_NATIVE(thiscall, civ3::units::ai_move_terraformer, unit_ai_move_terraformer);
CIV3_NATIVE(thiscall, civ3::cities::choose_production, city_ai_choose_production);
CIV3_NATIVE(thiscall, civ3::cities::ai_set_production, city_ai_set_production);
CIV3_NATIVE(thiscall, civ3::cities::defenders_short, city_ai_defenders_short);
CIV3_NATIVE(thiscall, civ3::cities::unit_value, city_ai_unit_value);
CIV3_NATIVE(thiscall, civ3::cities::best_attacker, city_best_attacker);
CIV3_NATIVE(thiscall, civ3::cities::best_defender, city_best_defender);
CIV3_NATIVE(thiscall, civ3::cities::best_warship, city_best_warship);
CIV3_NATIVE(thiscall, civ3::cities::build_costliest, city_build_costliest);
CIV3_NATIVE(thiscall, civ3::cities::defenders_wanted, city_defenders_wanted);
CIV3_NATIVE(thiscall, civ3::cities::sell_replaced, city_sell_replaced);
CIV3_NATIVE(thiscall, civ3::cities::ai_manage, city_ai_manage);
CIV3_NATIVE(thiscall, civ3::players::raiders_in_range, player_ai_raiders_in_range);
CIV3_NATIVE(thiscall, civ3::players::units_of_strategy_on, player_ai_units_of_strategy_on);
CIV3_NATIVE(thiscall, civ3::players::rivals_navy, player_ai_rivals_navy);
