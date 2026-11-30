// Battle state (C3X's Fighter, 0x009c7348) and combat resolution routines.
#pragma once

#include "civ3/game/city.h"
#include "civ3/game/unit.h"
#include "civ3/guest/override.h"
#include "civ3/guest/native.h"
#include "civ3/guest/view.h"

namespace civ3 {

struct Fighter {
	Fighter();
	Unit* attacker;              // 0x00
	Unit* defender;              // 0x04
	uint8_t defender_may_retreat;      // 0x08
	uint8_t attacker_may_retreat;      // 0x09
	uint8_t play_animations;           // 0x0a
	uint8_t unknown_0b;                // 0x0b
	int32_t attack_direction;          // 0x0c, neighbor_offset 1..8 from attacker to defender
	int32_t defence_direction;         // 0x10, opposite direction
	int32_t attacker_x;                // 0x14
	int32_t attacker_y;                // 0x18
	int32_t defender_x;                // 0x1c
	int32_t defender_y;                // 0x20
	CIV3_FIELDS(attacker, defender, defender_may_retreat, attacker_may_retreat, play_animations, unknown_0b,
	            attack_direction, defence_direction, attacker_x, attacker_y, defender_x, defender_y)

	// Unit comparison helpers for defender/attacker/stealth-target selection.
	bool prefer_defender(Unit* u, int32_t strength, Unit* best, int32_t best_strength, bool positive);
	bool prefer_attacker(Unit* u, int32_t strength, Unit* best, int32_t best_strength, bool positive);
	bool prefer_weaker_defender(Unit* u, int32_t strength, Unit* best, int32_t best_strength, bool positive);
	// Defender's per-round win chance out of 1024 (clamped to 1..1023).
	int32_t odds(Unit* attacker, Unit* defender, bool bombarding, bool ignore_bonuses);
	bool can_defend(Unit* u, int32_t x, int32_t y);
	Unit* defensive_bombarder(Unit* attacker, Unit* defender);
	bool shows_battle(Unit* attacker, Unit* defender, bool always);
	// Battle animations.
	void animate_turn(Unit* first, Unit* second, int32_t direction);
	void animate_face(Unit* attacker, Unit* defender, int32_t direction);
	void animate_advance(Unit* attacker, Unit* defender);
	void animate_start(Unit* attacker, Unit* defender);
	void animate_end(Unit* u);
	void apply_zone_of_control(Unit* u, int32_t from_x, int32_t from_y, int32_t to_x, int32_t to_y);
	// Defender selection and battle execution.
	Unit* choose_defender(int32_t x, int32_t y);
	Unit* bombard_defender(Unit* attacker, int32_t x, int32_t y, int32_t observer, bool lethal_land, bool lethal_sea);
	int32_t air_bombard_targets(Unit* attacker, int32_t x, int32_t y);
	Unit* choose_weakest_defender(int32_t x, int32_t y);
	void begin(Unit* attacker, int32_t direction, Unit* candidate);
	void begin_against(Unit* attacker, Unit* defender, int32_t direction);
	bool fight(Unit* attacker, int32_t direction, Unit* candidate);
	// Attacker's win probability against (x, y)'s defender out of 1024.
	int32_t eval_tile_vulnerability(Unit* attacker, int32_t x, int32_t y);
	// Air interception combat and aftermath.
	void air_combat(Unit* interceptor, Unit* bomber, int32_t x, int32_t y);
	void finish_air_combat(Unit* interceptor, Unit* bomber, int32_t x, int32_t y, bool interceptor_won);
	// Bombardment and collateral damage.
	bool bombard_roll(Unit* u, int32_t x, int32_t y);
	bool collateral_damage(Unit* attacker, Unit* defender);
	bool bombard_city(Unit* u, City* city, int32_t kind, int32_t min_rate);
	void bombard_tile(Unit* u, int32_t direction, int32_t x, int32_t y);
	void missile_bombard(Unit* u, int32_t direction);
	void special_bombard(Unit* u, int32_t direction);
	void defensive_bombard_damage(Unit* bombarder, Unit* attacker);
};

} // namespace civ3
