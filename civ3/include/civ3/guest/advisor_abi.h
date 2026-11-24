// Register effects of translated advisor code.
#pragma once

#include "civ3/guest/override.h"

#include <cstdint>

namespace civ3::advisor_abi {

// tools/tester/data/kept.toml records that the callers of advisor_click
// read dh and the upper half of edx.
inline void clicked_vtable(rc::Cpu& c, uint32_t vtable) {
	c.edx = vtable;
}

// The foreign advice paths pass this address in ECX to 0x004f8dc0.
// The comparison does not read its receiver, so there is no object to view.
inline uint32_t culture_comparison_receiver() {
	return globals::unknown_00a2a7e8;
}

} // namespace civ3::advisor_abi
