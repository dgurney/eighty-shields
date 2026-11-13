// The game's small helpers of texts (0x005cda00 to 0x005cdcd0), which the
// game's screens and messages call.

#include "civ3/crt/strings.h"
#include "civ3/override.h"

// text_change_case(s, how): for 1 its first character raised (toupper of
// it as a signed char), for 2 all of it (CharUpperA); otherwise unchanged.
// Returns s.
CIV3_CDECL(text_change_case) {
	const uint32_t s = A(0);
	switch (static_cast<int32_t>(A(1))) {
	case 1: {
		const auto first = static_cast<uint32_t>(static_cast<int32_t>(static_cast<int8_t>(rc::rd8(c.mem, s))));
		rc::wr8(c.mem, s, static_cast<uint8_t>(civ3::crt::to_upper(first)));
		break;
	}
	case 2: civ3::import_at(c, 4, civ3::imports::CharUpperA, {s}); break;
	default: break;
	}
	return s;
}
