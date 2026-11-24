// Register outcomes of city comparisons while the translated callers remain.
#pragma once

#include "rc/guest.h"

#include <cstdint>

namespace civ3::city_abi {

// 0x004abe70 leaves the two citizen kinds in ecx and edx. city_idle_workers
// (0x004bb230) keeps edx's upper half in the differential check.
inline void citizen_kinds(rc::Cpu& c, int32_t worker, int32_t default_worker) {
	c.ecx = static_cast<uint32_t>(worker);
	c.edx = static_cast<uint32_t>(default_worker);
}

// The two returns of city_size_level (0x00427540). civ3_registers.bin
// identifies readers of edx above dl. The metropolis branch leaves edx
// alone, while the second comparison leaves the town limit in it.
inline void metropolis_limit(rc::Cpu& c, int32_t city_limit) {
	c.ecx = static_cast<uint32_t>(city_limit);
}

inline void town_limit(rc::Cpu& c, int32_t town_limit, int32_t level) {
	c.edx = static_cast<uint32_t>(town_limit);
	c.ecx = static_cast<uint32_t>(level);
}

} // namespace civ3::city_abi
