// How many bytes below a call's esp the call guard fills (civ3/guest/hand_written.h,
// detail::scribble). The tester fills 0x8000 bytes, below the deepest kept
// local (0x62e4), as its callees are stubs that push little; the game 0x200
// where CIV3R_CALL_SCRIBBLE=1 (golden check sets it), and none otherwise, as
// do the host's calls into guest code. The shadow check's copy, which runs
// the original, sets both to 0 (civ3/state/shadow.cpp).
#pragma once

#include "rc/runtime.h"

#include <cstdint>
#include <cstdlib>
#include <cstring>

namespace civ3::detail {

#ifdef CIV3_TESTER
inline constexpr uint32_t scribble_width = 0x8000;
#else
// Calls from the host into guest code fill as many (rc::guest_call).
inline uint32_t scribble_width = [] {
	const char* v = std::getenv("CIV3R_CALL_SCRIBBLE");
	const uint32_t width = v && std::strcmp(v, "1") == 0 ? 0x200u : 0u;
	rc::guest_call_scribble = width;
	return width;
}();
#endif

} // namespace civ3::detail
