// The battle (C3X's Fighter, docs/re/combat.md): a static object of 0x24
// bytes without a vtable (Steam 0x009e9b48, GOG 0x009c7348), just before
// the map. Fighter_begin (Steam 0x004ab470) sets it up for a battle: the
// attacker, the direction of its attack and the opposite one, the two
// units' places, and the defender it chooses for the tile. Its methods
// include the choice of the defender of a tile, which the AI's evaluation
// of a move asks for far more often than units fight.
#pragma once

#include "civ3/game/unit.h"
#include "civ3/native.h"
#include "civ3/view.h"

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
// tile's defender walks its units (docs/re/combat.md, "The choice of
// defender"): a king only after the others, then the stronger, and of
// equal strengths, which must be above 0 (`positive`) or not negative,
// the one that carries fewer, attacks, bombards and has fewer hit points.
// The battle itself is not read.
bool prefer_defender(rc::Cpu& c, Fighter f, Unit u, int32_t strength, Unit best, int32_t best_strength,
                     bool positive);

} // namespace fighter

} // namespace civ3

CIV3_NATIVE(thiscall, civ3::fighter::prefer_defender, fighter_prefer_defender);
