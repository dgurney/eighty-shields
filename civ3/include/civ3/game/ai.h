// The AI's choices (#211): the value of a city's site, its settlers, its
// workers, its production and the rest of the units' and cities' AI as they
// are hand-written. The player's evaluations are in player.h.
#pragma once

#include "civ3/game/city.h"
#include "civ3/game/game.h"
#include "civ3/game/player.h"
#include "civ3/game/tile.h"
#include "civ3/game/unit.h"
#include "civ3/guest/native.h"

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
// best attackers, defenders and ships of strategy 8 it can build, or -1.
// The defender query limits its candidates to draftable units when that
// argument's low byte is set (0x00434d80) and includes offensive units
// when `offence`'s low byte is set. Slot 0x50 sets production to the
// costliest it can build. Slot 0x5c gives the defenders it wants.
void choose_production(rc::Cpu& c, City city, gaddr<CityOrder> out);
// The cheapest defender it can build (else attacker) as an order into
// `out`, which takes no order without one; and the faces its luxuries make
// happy, as with a marketplace where it has one or by `marketplace`.
void cheapest_defender_order(rc::Cpu& c, City city, CityOrder out);
int32_t luxury_faces(rc::Cpu& c, City city, bool marketplace);
void ai_set_production(rc::Cpu& c, City city, uint32_t ask);
int32_t defenders_short(rc::Cpu& c, City city, int32_t type);
int32_t unit_value(rc::Cpu& c, City city, int32_t type);
int32_t best_attacker(rc::Cpu& c, City city);
int32_t best_defender(rc::Cpu& c, City city, uint32_t draftable, uint32_t offence);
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
// The AI's units (civ3/game/ai_units.cpp): the dispatcher of the unit's
// turn (whether it has no hit points left after), an escort's turn
// (whether it had it), whether a wounded unit of a foreign race may be
// given up (only in a city by `in_city`'s low byte), whether a tile no
// longer needs an escort; and the unit's slots 0x14 (the escorters it
// wants), 0x18 and 0x1c (its worth and strength to escort), 0x20 (whether
// enough escort it), 0x24 (whether one is with it, and one may move), 0x28
// (a pillage of a tile at war) and 0x38 (whether a transport takes a unit).
bool ai_dispatch(rc::Cpu& c, Unit u);
// It lets go of its escortee and takes the state: whether it had its turn,
// by carrying out its orders or keeping them.
bool take_order(rc::Cpu& c, Unit u, int32_t state);
// The searches of an airbase and of a radar tower of its owner on its
// landmass that no defender holds (nor an attacker, but for a defender's
// search), reached within `turns`: the direction of the first step toward
// the nearest, or 0.
int32_t ai_seek_airbase(rc::Cpu& c, Unit u, int32_t turns);
int32_t ai_seek_radar_tower(rc::Cpu& c, Unit u, int32_t turns);
// Its owner's unhurt air transport (strategy bit 9) on (x, y) that can load
// it and carries the most, or none; and its boarding of the army on its tile
// that takes it aboard and carries the most: whether it boarded one.
Unit ai_find_carrier(rc::Cpu& c, Unit u, int32_t x, int32_t y);
bool ai_board_here(rc::Cpu& c, Unit u);
// Whether it waits, fortified: for its escorters with no moves left or
// elsewhere (or, of ability 0x1e, for none at all); and, by pillaging its
// tile where that pays, for its wounded escorters there that can heal, as
// many as the unhurt.
bool ai_wait_for_ready_escorts(rc::Cpu& c, Unit u);
bool ai_wait_for_escorts(rc::Cpu& c, Unit u);
// Its go-to to the tile within 4 that it reaches and its slot 0x30 values
// most, more than its own: whether it set one.
bool ai_seek_best_tile(rc::Cpu& c, Unit u);
// Whether a great leader may form an army (a military one, or one of no
// kind, in a city of an owner with cities enough), and whether a scientific
// one may start a scientific age (in a city, its owner in none).
bool ai_can_form_army(rc::Cpu& c, Unit u);
bool ai_can_start_science_age(rc::Cpu& c, Unit u);
// The units it carries on its tile, given no orders.
void wake_passengers(rc::Cpu& c, Unit u);
bool ai_escort(rc::Cpu& c, Unit u);
bool ai_can_sacrifice(rc::Cpu& c, Unit u, uint32_t in_city);
bool escort_released(rc::Cpu& c, Unit u, int32_t x, int32_t y);
int32_t escorts_needed(rc::Cpu& c, Unit u);
int32_t escort_worth(rc::Cpu& c, Unit u);
int32_t escort_strength(rc::Cpu& c, Unit u);
bool has_enough_escorts(rc::Cpu& c, Unit u);
void escorts_with_it(rc::Cpu& c, Unit u, gaddr<uint8_t> any, gaddr<uint8_t> moving);
void ai_pillage_at(rc::Cpu& c, Unit u, int32_t x, int32_t y);
bool takes_aboard(rc::Cpu& c, Unit transport, Unit u);
// The transport on (x, y) it should board, or none (C3X's Unit_find_transport).
Unit find_transport(rc::Cpu& c, Unit u, int32_t x, int32_t y);
// What pillaging (x, y) is worth to the unit (C3X's Unit_ai_eval_pillage_target).
int32_t ai_pillage_value(rc::Cpu& c, Unit u, int32_t x, int32_t y);
// What bombarding (x, y) is worth to it (C3X's Unit_ai_eval_bombard_target);
// the third argument is unread.
int32_t ai_bombard_value(rc::Cpu& c, Unit u, int32_t x, int32_t y, uint32_t unread);
// Its searches of a city and of a victory location of its landmass within
// `turns` (its owner's empty ones too by `own`'s low byte): the direction
// toward the nearest, its owner's first, or 0.
int32_t ai_seek_city(rc::Cpu& c, Unit u, uint32_t own, int32_t turns);
int32_t ai_seek_victory_location(rc::Cpu& c, Unit u, uint32_t own, int32_t turns);
// Its search of a colony of its landmass (C3X's Unit_seek_colony), as the
// others.
int32_t seek_colony(rc::Cpu& c, Unit u, uint32_t own, int32_t turns);
// Its way to its owner's capital (C3X's Unit_ai_go_to_capital): whether it
// had its turn.
bool ai_go_to_capital(rc::Cpu& c, Unit u);
// A captive's way home in a game of Reverse Capture the Flag, as the way to
// the capital.
bool ai_take_captive_home(rc::Cpu& c, Unit u);
// A defender's choice of a unit of strategy `s` to escort (not one faster
// than it by `slower`'s low byte, not a city's garrison by `away`'s, only a
// loaded one by `loaded`'s): whether it joined one.
bool seek_escortee(rc::Cpu& c, Unit u, int32_t s, uint32_t slower, uint32_t away, uint32_t loaded);
// The worker jobs a unit of another strategy takes on: whether it took one
// (the argument is unread).
bool ai_work(rc::Cpu& c, Unit u, uint32_t unread);
// The searches of that work for a job's state (ai_work_order): the city it
// works for, found once into `shared`; the city's tile to work, a road to
// connect a resource to the city, and a fortress on a chokepoint its
// defenders hold. Whether it took a job (the fortress's: whether it began
// it where it stands).
bool ai_work_order(rc::Cpu& c, Unit u, int32_t state, gaddr<gaddr<City>> shared);
bool ai_work_city_tile(rc::Cpu& c, Unit u, gaddr<gaddr<City>> shared);
bool ai_work_resource_route(rc::Cpu& c, Unit u, gaddr<gaddr<City>> shared);
bool ai_work_fortress(rc::Cpu& c, Unit u, gaddr<gaddr<City>> shared);
// The barbarians' move function, and those of the AI's strategies: the
// attackers' (bit 0), the defenders' (bit 1), the artillery's (bit 2), the
// explorers' (bit 3), the armies' (bit 4), the leaders' (bit 14) and the
// kings' (bit 19).
void ai_barbarian(rc::Cpu& c, Unit u);
void ai_offence(rc::Cpu& c, Unit u);
void ai_defence(rc::Cpu& c, Unit u);
void ai_army(rc::Cpu& c, Unit u);
void ai_move_artillery(rc::Cpu& c, Unit u);
void ai_explore(rc::Cpu& c, Unit u);
void ai_move_leader(rc::Cpu& c, Unit u);
void ai_king(rc::Cpu& c, Unit u);
// A city's worth to the unit as a nuclear target ([guess]), the attitude
// and relations not asked without `checked`'s low byte.
int32_t ai_nuke_value(rc::Cpu& c, Unit u, City city, uint32_t checked);
// The move functions of the cruise missiles (bit 5), the tactical nukes
// (bit 15) and the ICBMs (bit 16).
void ai_cruise_missile(rc::Cpu& c, Unit u);
void ai_nuke(rc::Cpu& c, Unit u);
void ai_icbm(rc::Cpu& c, Unit u);
// What an airdrop on (x, y) is worth to it (C3X's Unit_ai_eval_airdrop_target).
int32_t ai_airdrop_value(rc::Cpu& c, Unit u, int32_t x, int32_t y);
// The ships', aircraft's and missiles' evaluations (civ3/game/ai_fleet.cpp):
// the enemies' bombers whose range reaches (x, y), 16 for an enemy's and 1
// for a hostile one's; the danger of an aircraft there, its enemies' city of
// an air defence and their aircraft on air superiority within half their
// range; whether its owner holds a tile within 3 of `city` on its landmass;
// whether it, or with `passengers` what it carries, can land on (x, y); and
// what a strike there is worth to it, by the cost and experience of the
// defender it would bombard.
int32_t ai_air_threat_at(rc::Cpu& c, Unit u, int32_t x, int32_t y);
int32_t ai_air_danger_at(rc::Cpu& c, Unit u, int32_t x, int32_t y);
bool ai_holds_near_city(rc::Cpu& c, Unit u, City city);
bool ai_can_drop_at(rc::Cpu& c, Unit u, int32_t x, int32_t y, bool passengers);
int32_t ai_strike_value(rc::Cpu& c, Unit u, int32_t x, int32_t y);
// The air transports' move function (bit 9).
void ai_air_transport(rc::Cpu& c, Unit u);
// The victory location a captive takes home in a game of Reverse Capture
// the Flag, or none.
civ3::MapBuilding ai_captive_home(rc::Cpu& c, Unit u);
// The air defence units' move function (bit 7).
void ai_air_defence(rc::Cpu& c, Unit u);
// The bombers' move function (bit 6).
void ai_air_bombard(rc::Cpu& c, Unit u);
// The carriers' move function (bit 11).
void ai_carrier(rc::Cpu& c, Unit u);
// The naval missile transports' move function (bit 17).
void ai_naval_missile(rc::Cpu& c, Unit u);
// The naval power units' move function (bit 8).
void ai_naval_power(rc::Cpu& c, Unit u);
// The naval transports' move function (bit 10).
void ai_naval_transport(rc::Cpu& c, Unit u);

// A unit's strength as a defender, as the AI weighs it inline: its hit
// points left (0 to 9999) by its fortification and defence, the calls
// `depth` below the entry esp (civ3/game/ai_units.cpp).
int32_t defender_strength(rc::Cpu& c, Unit u, uint32_t depth);

} // namespace civ3::units

CIV3_NATIVE(thiscall, civ3::ai::city_site_value, game_city_site_value);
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
CIV3_NATIVE(thiscall, civ3::cities::cheapest_defender_order, city_cheapest_defender_order);
CIV3_NATIVE(thiscall, civ3::cities::luxury_faces, city_luxury_faces);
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
CIV3_NATIVE(thiscall, civ3::units::ai_dispatch, unit_ai_dispatch);
CIV3_NATIVE(thiscall, civ3::units::take_order, unit_take_order);
CIV3_NATIVE(thiscall, civ3::units::ai_seek_airbase, unit_ai_seek_airbase);
CIV3_NATIVE(thiscall, civ3::units::ai_seek_radar_tower, unit_ai_seek_radar_tower);
CIV3_NATIVE(thiscall, civ3::units::ai_find_carrier, unit_ai_find_carrier);
CIV3_NATIVE(thiscall, civ3::units::ai_board_here, unit_ai_board_here);
CIV3_NATIVE(thiscall, civ3::units::ai_wait_for_ready_escorts, unit_ai_wait_for_ready_escorts);
CIV3_NATIVE(thiscall, civ3::units::ai_wait_for_escorts, unit_ai_wait_for_escorts);
CIV3_NATIVE(thiscall, civ3::units::ai_seek_best_tile, unit_ai_seek_best_tile);
CIV3_NATIVE(thiscall, civ3::units::ai_can_form_army, unit_ai_can_form_army);
CIV3_NATIVE(thiscall, civ3::units::ai_can_start_science_age, unit_ai_can_start_science_age);
CIV3_NATIVE(thiscall, civ3::units::wake_passengers, unit_wake_passengers);
CIV3_NATIVE(thiscall, civ3::units::ai_escort, unit_ai_escort);
CIV3_NATIVE(thiscall, civ3::units::ai_can_sacrifice, unit_ai_can_sacrifice);
CIV3_NATIVE(thiscall, civ3::units::escort_released, unit_escort_released);
CIV3_NATIVE(thiscall, civ3::units::escorts_needed, unit_escorts_needed);
CIV3_NATIVE(thiscall, civ3::units::escort_worth, unit_escort_worth);
CIV3_NATIVE(thiscall, civ3::units::escort_strength, unit_escort_strength);
CIV3_NATIVE(thiscall, civ3::units::has_enough_escorts, unit_has_enough_escorts);
CIV3_NATIVE(thiscall, civ3::units::escorts_with_it, unit_escorts_with_it);
CIV3_NATIVE(thiscall, civ3::units::ai_pillage_at, unit_ai_pillage_at);
CIV3_NATIVE(thiscall, civ3::units::takes_aboard, unit_takes_aboard);
CIV3_NATIVE(thiscall, civ3::units::find_transport, unit_find_transport);
CIV3_NATIVE(thiscall, civ3::units::ai_pillage_value, unit_ai_pillage_value);
CIV3_NATIVE(thiscall, civ3::units::ai_bombard_value, unit_ai_bombard_value);
CIV3_NATIVE(thiscall, civ3::units::ai_seek_city, unit_ai_seek_city);
CIV3_NATIVE(thiscall, civ3::units::ai_seek_victory_location, unit_ai_seek_victory_location);
CIV3_NATIVE(thiscall, civ3::units::seek_colony, unit_seek_colony);
CIV3_NATIVE(thiscall, civ3::units::ai_go_to_capital, unit_ai_go_to_capital);
CIV3_NATIVE(thiscall, civ3::units::ai_take_captive_home, unit_ai_take_captive_home);
CIV3_NATIVE(thiscall, civ3::units::seek_escortee, unit_ai_seek_escortee);
CIV3_NATIVE(thiscall, civ3::units::ai_work, unit_ai_work);
CIV3_NATIVE(thiscall, civ3::units::ai_work_order, unit_ai_work_order);
CIV3_NATIVE(thiscall, civ3::units::ai_work_city_tile, unit_ai_work_city_tile);
CIV3_NATIVE(thiscall, civ3::units::ai_work_resource_route, unit_ai_work_resource_route);
CIV3_NATIVE(thiscall, civ3::units::ai_work_fortress, unit_ai_work_fortress);
CIV3_NATIVE(thiscall, civ3::units::ai_barbarian, unit_ai_barbarian);
CIV3_NATIVE(thiscall, civ3::units::ai_army, unit_ai_army);
CIV3_NATIVE(thiscall, civ3::units::ai_defence, unit_ai_defence);
CIV3_NATIVE(thiscall, civ3::units::ai_offence, unit_ai_offence);
CIV3_NATIVE(thiscall, civ3::units::ai_move_artillery, unit_ai_move_artillery);
CIV3_NATIVE(thiscall, civ3::units::ai_explore, unit_ai_explore);
CIV3_NATIVE(thiscall, civ3::units::ai_king, unit_ai_king);
CIV3_NATIVE(thiscall, civ3::units::ai_move_leader, unit_ai_move_leader);
CIV3_NATIVE(thiscall, civ3::units::ai_nuke_value, unit_ai_nuke_value);
CIV3_NATIVE(thiscall, civ3::units::ai_cruise_missile, unit_ai_cruise_missile);
CIV3_NATIVE(thiscall, civ3::units::ai_nuke, unit_ai_nuke);
CIV3_NATIVE(thiscall, civ3::units::ai_icbm, unit_ai_icbm);
CIV3_NATIVE(thiscall, civ3::units::ai_airdrop_value, unit_ai_airdrop_value);
CIV3_NATIVE(thiscall, civ3::units::ai_air_transport, unit_ai_air_transport);
CIV3_NATIVE(thiscall, civ3::units::ai_air_threat_at, unit_ai_air_threat_at);
CIV3_NATIVE(thiscall, civ3::units::ai_air_danger_at, unit_ai_air_danger_at);
CIV3_NATIVE(thiscall, civ3::units::ai_holds_near_city, unit_ai_holds_near_city);
CIV3_NATIVE(thiscall, civ3::units::ai_can_drop_at, unit_ai_can_drop_at);
CIV3_NATIVE(thiscall, civ3::units::ai_strike_value, unit_ai_strike_value);
CIV3_NATIVE(thiscall, civ3::units::ai_captive_home, unit_ai_captive_home);
CIV3_NATIVE(thiscall, civ3::units::ai_air_defence, unit_ai_air_defence);
CIV3_NATIVE(thiscall, civ3::units::ai_air_bombard, unit_ai_air_bombard);
CIV3_NATIVE(thiscall, civ3::units::ai_carrier, unit_ai_carrier);
CIV3_NATIVE(thiscall, civ3::units::ai_naval_missile, unit_ai_naval_missile);
CIV3_NATIVE(thiscall, civ3::units::ai_naval_power, unit_ai_naval_power);
CIV3_NATIVE(thiscall, civ3::units::ai_naval_transport, unit_ai_naval_transport);
