// Register effects of translated advisor code.
#pragma once

#include "civ3/guest/override.h"

#include <cstdint>

namespace civ3::advisor_abi {

// tools/tester/data/kept.toml records that the callers of advisor_click
// read dh and the upper half of edx.
inline void clicked_vtable(rc::Cpu& c, Vtable vtable) {
	c.edx = detail::Backing::addr(vtable);
}

// The foreign advice paths pass this address in ECX to 0x004f8dc0.
// The comparison does not read its receiver, so there is no object to view.
inline gaddr<void> culture_comparison_receiver() {
	return detail::Backing::word<gaddr<void>>(globals::unknown_00a2a7e8);
}

} // namespace civ3::advisor_abi
