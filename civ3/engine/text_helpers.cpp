// The game's small helpers of texts (0x005cda00 to 0x005cdcd0), which the
// game's screens and messages call.

#include "civ3/crt/strings.h"
#include "civ3/override.h"

CIV3_RECOMPILED(vsprintf);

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

// text_spread(s, unread, fill, k): s spread in place, `k` fill characters
// after each of its characters, which go from its end backwards (as the
// original's, k of them before its first too, and for an empty text its
// NUL k before it). The original walks it in its arguments' slots, which
// no caller reads. Returns s.
CIV3_CDECL(text_spread) {
	const uint32_t s = A(0), k = A(3);
	const auto fill = static_cast<uint8_t>(A(2));
	uint32_t n = 0;
	while (rc::rd8(c.mem, s + n)) ++n;
	const uint32_t length = (n - 1) * k + n;
	uint32_t at = length - 1;
	for (uint32_t j = n; static_cast<int32_t>(n) > 0 && j-- > 0;) {
		rc::wr8(c.mem, s + at, rc::rd8(c.mem, s + j));
		for (uint32_t f = 1; static_cast<int32_t>(k) > 0 && f <= k; ++f) rc::wr8(c.mem, s + at - f, fill);
		at -= k + 1;
	}
	rc::wr8(c.mem, s + length, 0);
	return s;
}

// format_text(out, format, ...): vsprintf of its arguments.
CIV3_CDECL(format_text) { return civ3::call_at(c, 0, civ3_vsprintf, {A(0), A(1), c.esp + 0xc}); }

// sort_by_values(count, indices, values, descending): both arrays put in
// the order of the values, in place: for each value from the greatest down
// (with `descending`, from the least up), its entries swapped (as the
// original's xors) to the end of the part not yet sorted, which a value's
// span of passes walk. The original keeps the walk's index in count's
// slot, which no caller reads.
CIV3_CDECL(sort_by_values) {
	const auto count = static_cast<int32_t>(A(0));
	const uint32_t indices = A(1), values = A(2);
	const bool descending = static_cast<uint8_t>(A(3)) != 0;
	const auto value = [&](int32_t i) { return rc::rd32(c.mem, values + 4 * static_cast<uint32_t>(i)); };
	uint32_t least = 0x7fffffff, most = 0x80000000;
	for (int32_t i = 0; i < count; ++i)
		if (static_cast<int32_t>(value(i)) < static_cast<int32_t>(least)) least = value(i);
	for (int32_t i = 0; i < count; ++i)
		if (static_cast<int32_t>(value(i)) > static_cast<int32_t>(most)) most = value(i);
	int32_t last = count - 1;
	const auto span = static_cast<int32_t>(most - least);
	const auto swap = [&](uint32_t a, uint32_t b) {
		rc::wr32(c.mem, a, rc::rd32(c.mem, b) ^ rc::rd32(c.mem, a));
		rc::wr32(c.mem, b, rc::rd32(c.mem, b) ^ rc::rd32(c.mem, a));
		rc::wr32(c.mem, a, rc::rd32(c.mem, a) ^ rc::rd32(c.mem, b));
	};
	uint32_t down = most;
	for (int32_t k = 0; span >= 0 && k <= span; ++k, --down) {
		const uint32_t target = descending ? static_cast<uint32_t>(k) + least : down;
		if (last < 0) continue;
		int32_t i = 0;
		do {
			if (value(i) == target) {
				if (i != last) {
					swap(values + 4 * static_cast<uint32_t>(i), values + 4 * static_cast<uint32_t>(last));
					swap(indices + 4 * static_cast<uint32_t>(i), indices + 4 * static_cast<uint32_t>(last));
				}
				--last;
			} else {
				++i;
			}
		} while (i <= last);
	}
	return down;
}
