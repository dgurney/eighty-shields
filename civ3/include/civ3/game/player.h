// The players (docs/re/players.md): 32 static objects, as far as the enemy
// scan needs them.
#pragma once

#include "civ3/view.h"

namespace civ3 {

struct PlayerLayout {
	static constexpr bool partial = true;

	uint32_t vtable;                   // 0x000
	uint8_t pad0[0x01c - 0x004];
	int32_t id;                        // 0x01c, its index among the players
	uint8_t pad1[0xd30 - 0x020];
	uint8_t at_war[32];                // 0xd30, by player
};
static_assert(offsetof(PlayerLayout, id) == 0x01c);
static_assert(offsetof(PlayerLayout, at_war) == 0xd30);

struct Player : View<Player, PlayerLayout> {
	using View::View;
	CIV3_FIELD(vtable) CIV3_FIELD(id) CIV3_FIELD(at_war)
};

} // namespace civ3
