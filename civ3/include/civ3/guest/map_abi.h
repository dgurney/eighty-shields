// Map call results used by the remaining recompiled callers.
#pragma once

#include "civ3/guest/native.h"

namespace civ3::legacy {

// map_wrap_y (0x00426c40), whose ecx and edx high words are live across
// the call (civ3/overrides.toml, map_wrap_y's keeps.registers).
inline void wrapped_y(rc::Cpu& c, int32_t y, int32_t height) {
	c.edx = static_cast<uint32_t>(y);
	if (y >= 0) c.ecx = static_cast<uint32_t>(height);
}

} // namespace civ3::legacy
