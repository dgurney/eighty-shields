// The network game's setup as the main menu resets it (civ3/ui/front_end.cpp,
// docs/re/interface.md, "The front end"): its eight slots, each a name
// (globals::mp_slot_names, 0x104 bytes each) and two words. Steam's build
// keeps a 64-bit id per slot too [guess: a Steam user's], which a game
// joined through Steam (globals::mp_steam_join, Steam's alone) clears
// instead of the slot's first word, and asks no game type of a game Steam
// started (globals::mp_steam_location [guess]); GOG's has neither, as if
// both were false.
#pragma once

#include "civ3/view.h"

#include <cstdint>

namespace civ3::mp_setup {

inline constexpr uint32_t slots = 8;

// The slots emptied: the name, the id or first word, and the second word.
inline void clear_slots(rc::Cpu& c) {
	for (uint32_t k = 0; k < slots; ++k) {
		rc::wr8(c.mem, globals::mp_slot_names + 0x104 * k, 0);
#ifdef CIV3_RELEASE_STEAM
		if (rc::rd8(c.mem, globals::mp_steam_join)) {
			rc::wr32(c.mem, globals::mp_steam_ids + 8 * k, 0);
			rc::wr32(c.mem, globals::mp_steam_ids + 8 * k + 4, 0);
		} else
#endif
			rc::wr32(c.mem, globals::mp_slot_words + 4 * k, 0);
		rc::wr32(c.mem, globals::mp_slot_words + 0x20 + 4 * k, 0);
	}
}

// Whether the game type is the one Steam started the game with [guess].
inline bool steam_location(rc::Cpu& c) {
#ifdef CIV3_RELEASE_STEAM
	return rc::rd8(c.mem, globals::mp_steam_location) != 0;
#else
	(void)c;
	return false;
#endif
}

} // namespace civ3::mp_setup
