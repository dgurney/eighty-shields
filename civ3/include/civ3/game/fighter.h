// The battle (C3X's Fighter): a static object of 0x24
// bytes without a vtable (0x009c7348), just before the map. Fighter_begin
// (0x004a47c0) sets it up for a battle: the
// attacker, the direction of its attack and the opposite one, the two
// units' places, and the defender it chooses for the tile. Its methods
// include the choice of the defender of a tile, which the AI's evaluation
// of a move asks for far more often than units fight.
#pragma once

#include "civ3/game/city.h"
#include "civ3/game/unit.h"
#include "civ3/guest/override.h"
#include "civ3/guest/native.h"
#include "civ3/guest/view.h"

namespace civ3 {

struct FighterLayout {
	gaddr<Unit> attacker;              // 0x00
	gaddr<Unit> defender;              // 0x04
	uint8_t defender_may_retreat;      // 0x08 [C3X's name, not checked]
	uint8_t attacker_may_retreat;      // 0x09 [C3X's name, not checked]
	uint8_t play_animations;           // 0x0a [C3X's name, not checked]
	uint8_t unknown_0b;                // 0x0b
	int32_t attack_direction;          // 0x0c, neighbor_offset's 1 to 8, from the attacker to the defender
	int32_t defence_direction;         // 0x10, the opposite one, from a table of the image
	int32_t attacker_x;                // 0x14
	int32_t attacker_y;                // 0x18
	int32_t defender_x;                // 0x1c
	int32_t defender_y;                // 0x20
};
static_assert(offsetof(FighterLayout, defender) == 0x04);
static_assert(offsetof(FighterLayout, defender_may_retreat) == 0x08);
static_assert(offsetof(FighterLayout, unknown_0b) == 0x0b);
static_assert(offsetof(FighterLayout, attack_direction) == 0x0c);
static_assert(offsetof(FighterLayout, defence_direction) == 0x10);
static_assert(offsetof(FighterLayout, attacker_x) == 0x14);
static_assert(offsetof(FighterLayout, defender_x) == 0x1c);
static_assert(offsetof(FighterLayout, defender_y) == 0x20);
static_assert(sizeof(FighterLayout) == 0x24);

struct Fighter : View<Fighter, FighterLayout> {
	using View::View;
	CIV3_FIELDS(attacker, defender, defender_may_retreat, attacker_may_retreat, play_animations, unknown_0b,
	            attack_direction, defence_direction, attacker_x, attacker_y, defender_x, defender_y)
};

inline Fighter the_fighter(const rc::Cpu& c) { return {c, globals::fighter}; }

namespace fighter {

// Whether a unit of a defending strength takes the place of the best
// defender so far (none, or one of best_strength), as the choice of a
// tile's defender walks its units: a king only after the others, then the
// stronger, and of equal strengths, which must be above 0 (`positive`) or
// not negative, the one that carries fewer, attacks, bombards and has fewer
// hit points. The battle itself is not read.
bool prefer_defender(rc::Cpu& c, Fighter f, Unit u, int32_t strength, Unit best, int32_t best_strength,
                     bool positive);
// Whether a unit of an attacking strength takes the place of the best
// attacker so far (none, or one of best_strength), as an army's choice of
// its next fighter walks its units: the stronger, and of equal strengths,
// above 0 (`positive`) or not negative, the one that defends, bombards and
// has fewer hit points less.
bool prefer_attacker(rc::Cpu& c, Fighter f, Unit u, int32_t strength, Unit best, int32_t best_strength, bool positive);
// Whether a unit of a defending strength takes the place of the weakest
// defender so far, as a stealth attack's choice of a target walks a tile's
// units: a king only after the others, then the weaker, and of equal
// strengths, as prefer_defender's, the one that carries more, attacks,
// bombards and has more hit points.
bool prefer_weaker_defender(rc::Cpu& c, Fighter f, Unit u, int32_t strength, Unit best, int32_t best_strength,
                            bool positive);
// The defender's chance of winning a round against the attacker, out of
// 1024 and from 1 to 1023: their strengths
// (the attacker's bombard strength when it bombards), each with its army's
// bonus, the defender's with the defensive bonuses of its place unless
// they are ignored (for a bombard, with neither the attacker's place for a
// river crossing nor an owner for the buildings), and either with the
// bonuses against barbarians. The battle itself is not read.
int32_t odds(rc::Cpu& c, Fighter f, Unit attacker, Unit defender, bool bombarding, bool ignore_bonuses);
// Whether a unit can defend (x, y): not in an army, a sea unit on water and
// the others on land, no aircraft, and with hit points left if it has a
// defence; one without is despawned for the other players of a network game.
bool can_defend(rc::Cpu& c, Fighter f, Unit u, int32_t x, int32_t y);
// The unit on the defender's tile that bombards the attacker before the
// battle, or none: of the attacker's unit class, the strongest bombarder,
// but not the defender, a unit of its army, a cruise missile or a unit with
// status bit 0x40; none against an attacker without a defence, or on land or
// at sea with at most a hit point left.
Unit defensive_bombarder(rc::Cpu& c, Fighter f, Unit attacker, Unit defender);
// Whether the screen shows the battle of two units, either of them none: the
// screen player's own, or one it sees by the game's preferences, unless the
// preferences show no battles of a unit's class. The debug bits that reveal
// the map are cleared first in a network game.
bool shows_battle(rc::Cpu& c, Fighter f, Unit attacker, Unit defender, bool always);
// A battle's animations (civ3/game/fight_animations.cpp): two units' turn
// toward a direction, one of them none; the two facing each other; the
// attacker's advance toward the defender; the battle's start of either; and
// the attacker's return to its tile.
void animate_turn(rc::Cpu& c, Fighter f, Unit first, Unit second, int32_t direction);
void animate_face(rc::Cpu& c, Fighter f, Unit attacker, Unit defender, int32_t direction);
void animate_advance(rc::Cpu& c, Fighter f, Unit attacker, Unit defender);
void animate_start(rc::Cpu& c, Fighter f, Unit attacker, Unit defender);
void animate_end(rc::Cpu& c, Fighter f, Unit u);
// The zone of control's free attack on a unit that moves from one tile to a
// neighbouring one (civ3/game/zone_of_control.cpp): of the enemy units it
// sees next to both tiles, of its own class, the strongest that exerts a
// zone of control (or for a sea unit, a coastal city's defences), which
// takes a hit point from it if it wins one round against the unit's defence.
// A land or sea unit with at most a hit point left, an aircraft and a unit
// without a defence are let through.
void apply_zone_of_control(rc::Cpu& c, Fighter f, Unit u, int32_t from_x, int32_t from_y, int32_t to_x,
                           int32_t to_y);

// The defender of (x, y) a battle meets: of the units there that can defend,
// the one prefer_defender takes, by a strength of their hit points, defence
// and fortification; none off the map or without one.
Unit choose_defender(rc::Cpu& c, Fighter f, int32_t x, int32_t y);
Unit bombard_defender(rc::Cpu& c, Fighter f, Unit attacker, int32_t x, int32_t y, int32_t observer,
                      bool lethal_land, bool lethal_sea);
// The units of (x, y) an aircraft's bombard of its city counts: those of
// the classes bombard_defender walks, with more than a hit point left (a
// land unit or a ship), that the attacker's owner sees, a ship on water or
// in a city, an aircraft in a city.
int32_t air_bombard_targets(rc::Cpu& c, Fighter f, Unit attacker, int32_t x, int32_t y);
// The same for a stealth attack in a network game: the weakest, not of
// strength 0.
Unit choose_weakest_defender(rc::Cpu& c, Fighter f, int32_t x, int32_t y);
// Sets up the battle of an attacker against the neighbour of its tile in a
// direction (C3X's Fighter_begin): its places and directions, the candidate
// for its defender if it can defend there, else the tile's choice, whether
// each may retreat, and the screen's start where it shows the battle. A
// network game's battle of a player's own units is left without the rest.
void begin(rc::Cpu& c, Fighter f, Unit attacker, int32_t direction, Unit candidate);
// The same against a given defender, or none, which the screen does not
// turn to and a network game does not refuse.
void begin_against(rc::Cpu& c, Fighter f, Unit attacker, Unit defender, int32_t direction);
// The battle of an attacker against the neighbour of its tile in a direction
// (C3X's Fighter_fight; civ3/game/fight.cpp): begin's set-up (or
// begin_against's, of a network game's opponent), the defensive bombard,
// then rounds of the odds between the members of the two armies, or the
// units, each won costing the loser a hit point, until one dies or, at its
// last hit point, retreats or breaks off. Whether the attacker won; true
// without a defender, false for a network game's battle that is not fought
// here.
bool fight(rc::Cpu& c, Fighter f, Unit attacker, int32_t direction, Unit candidate);

// The attacker's chance of winning against the defender of (x, y), out
// of 1024. The original scales the larger hit-point count to at most 16
// and truncates each term of its integer probability calculation.
int32_t eval_tile_vulnerability(rc::Cpu& c, Fighter f, Unit attacker, int32_t x, int32_t y);

// An interception: rounds without terrain bonuses until either aircraft
// dies, followed by its animation, message, kill credit and removal.
void air_combat(rc::Cpu& c, Fighter f, Unit interceptor, Unit bomber, int32_t x, int32_t y);
void finish_air_combat(rc::Cpu& c, Fighter f, Unit interceptor, Unit bomber, int32_t x, int32_t y,
                      bool interceptor_won);

// Bombardment (civ3/game/bombard.cpp). Whether a unit's bombard of (x, y)
// wins one of its rate of fire's rounds against the tile's defence (16, with
// its river's and buildings' bonuses): what a bombard of its improvements
// asks. Never for none, or for a unit without a bombard strength.
bool bombard_roll(rc::Cpu& c, Fighter f, Unit u, int32_t x, int32_t y);
// The collateral damage of an attacker's win over a defender: to the
// buildings of a city on the defender's tile, else to the tile's
// improvements, which the attacker may pillage, by a round against the
// tile's defence. Whether it did any.
bool collateral_damage(rc::Cpu& c, Fighter f, Unit attacker, Unit defender);
// A unit's bombard of a city's population (kind 0) or buildings (1), in at
// least `min_rate` rounds and its rate of fire, each against the RULE's
// defence of citizens or buildings with the tile's bonuses; a hit kills a
// citizen or destroys a building, and the players at the screen are told.
// Whether the kind was one of the two.
bool bombard_city(rc::Cpu& c, Fighter f, Unit u, City city, int32_t kind, int32_t min_rate);
// A unit's bombard of a tile: the neighbour `direction` of it where x and
// y are both -500, else (x, y). A city's buildings first (or for an aircraft
// its population or buildings, by a roll), then the defender of the tile
// against bombardment, which loses a hit point a round it loses, as far as
// one for a defender the bombarder is not lethal against, or a city's
// population where the tile has none. In a network game, a tile whose
// battle is still being shown instead tells the player to wait.
void bombard_tile(rc::Cpu& c, Fighter f, Unit u, int32_t direction, int32_t x, int32_t y);
void missile_bombard(rc::Cpu& c, Fighter f, Unit u, int32_t direction);
void special_bombard(rc::Cpu& c, Fighter f, Unit u, int32_t direction);
// The defensive bombard of an attacker before its battle
// (civ3/game/combat_units.cpp): one round of the bombarder's odds without
// the defensive bonuses, a hit costing the attacker a hit point (and
// counting the attack at one left); the bombarder is marked as having
// bombarded (status bit 0x40) either way.
void defensive_bombard_damage(rc::Cpu& c, Fighter f, Unit bombarder, Unit attacker);

} // namespace fighter

} // namespace civ3

CIV3_NATIVE(thiscall, civ3::fighter::prefer_defender, fighter_prefer_defender);
CIV3_NATIVE(thiscall, civ3::fighter::prefer_attacker, fighter_prefer_attacker);
CIV3_NATIVE(thiscall, civ3::fighter::prefer_weaker_defender, fighter_prefer_weaker_defender);
CIV3_NATIVE(thiscall, civ3::fighter::odds, fighter_odds);
CIV3_NATIVE(thiscall, civ3::fighter::can_defend, fighter_can_defend);
CIV3_NATIVE(thiscall, civ3::fighter::defensive_bombarder, fighter_defensive_bombarder);
CIV3_NATIVE(thiscall, civ3::fighter::shows_battle, fighter_shows_battle);
CIV3_NATIVE(thiscall, civ3::fighter::animate_turn, fighter_animate_turn);
CIV3_NATIVE(thiscall, civ3::fighter::animate_face, fighter_animate_face);
CIV3_NATIVE(thiscall, civ3::fighter::animate_advance, fighter_animate_advance);
CIV3_NATIVE(thiscall, civ3::fighter::animate_start, fighter_animate_start);
CIV3_NATIVE(thiscall, civ3::fighter::animate_end, fighter_animate_end);
CIV3_NATIVE(thiscall, civ3::fighter::choose_defender, fighter_choose_defender);
CIV3_NATIVE(thiscall, civ3::fighter::bombard_defender, fighter_bombard_defender);
CIV3_NATIVE(thiscall, civ3::fighter::air_bombard_targets, fighter_air_bombard_targets);
CIV3_NATIVE(thiscall, civ3::fighter::choose_weakest_defender, fighter_choose_weakest_defender);
CIV3_NATIVE(thiscall, civ3::fighter::begin, fighter_begin);
CIV3_NATIVE(thiscall, civ3::fighter::begin_against, fighter_begin_against);
CIV3_NATIVE(thiscall, civ3::fighter::fight, fighter_fight);
CIV3_NATIVE(thiscall, civ3::fighter::eval_tile_vulnerability, fighter_eval_tile_vulnerability);
CIV3_NATIVE(thiscall, civ3::fighter::air_combat, fighter_air_combat);
CIV3_NATIVE(thiscall, civ3::fighter::finish_air_combat, fighter_finish_air_combat);
CIV3_NATIVE(thiscall, civ3::fighter::bombard_roll, fighter_bombard_roll);
CIV3_NATIVE(thiscall, civ3::fighter::collateral_damage, fighter_collateral_damage);
CIV3_NATIVE(thiscall, civ3::fighter::bombard_city, fighter_bombard_city);
CIV3_NATIVE(thiscall, civ3::fighter::bombard_tile, fighter_bombard_tile);
CIV3_NATIVE(thiscall, civ3::fighter::missile_bombard, fighter_missile_bombard);
CIV3_NATIVE(thiscall, civ3::fighter::special_bombard, fighter_special_bombard);
CIV3_NATIVE(thiscall, civ3::fighter::defensive_bombard_damage, fighter_defensive_bombard_damage);
CIV3_NATIVE(thiscall, civ3::fighter::apply_zone_of_control, fighter_apply_zone_of_control);
