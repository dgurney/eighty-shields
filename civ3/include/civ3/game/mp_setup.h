// The network game's setup as the main menu resets it (civ3/ui/front_end.cpp,
// docs/re/interface.md, "The front end"): its eight slots, each a name
// (globals::mp_slot_names, 0x104 bytes each) and two words.
#pragma once

#include "civ3/view.h"

#include <cstdint>

namespace civ3::mp_setup {

inline constexpr uint32_t slots = 8;

// The slots emptied: the name and the two words.
inline void clear_slots(rc::Cpu& c) {
	for (uint32_t k = 0; k < slots; ++k) {
		rc::wr8(c.mem, globals::mp_slot_names + 0x104 * k, 0);
		rc::wr32(c.mem, globals::mp_slot_words + 4 * k, 0);
		rc::wr32(c.mem, globals::mp_slot_words + 0x20 + 4 * k, 0);
	}
}

} // namespace civ3::mp_setup
