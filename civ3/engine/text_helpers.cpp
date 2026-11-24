// The game's small helpers of texts (0x005cda00 to 0x005cdcd0), which the
// game's screens and messages call.

#include "platform/cp1252.h"
#include "civ3/crt/strings.h"
#include "civ3/guest/override.h"
#include "civ3/guest/bytes.h"
#include "civ3/engine/native/text_helpers.h"

namespace civ3::engine {

// text_change_case(s, how): for 1 its first character raised (toupper of
// it as a signed char), for 2 all of it (CharUpperA); otherwise unchanged.
// Returns s.
gaddr<char> text_change_case(rc::Cpu& c, gaddr<char> text, int32_t how) {
	const Bytes bytes(c, text);
	switch (how) {
	case 1: {
		const int8_t first = bytes.at<int8_t>(0);
		bytes.at<uint8_t>(0) = static_cast<uint8_t>(crt::to_upper(static_cast<uint32_t>(static_cast<int32_t>(first))));
		break;
	}
	case 2: civ3::platform_at<platform::cp1252::uppercase>(c, 4, text.addr); break;
	default: break;
	}
	return text;
}

// text_spread(s, unread, fill, k): s spread in place, `k` fill characters
// after each of its characters, which go from its end backwards (as the
// original's, k of them before its first too, and for an empty text its
// NUL k before it). The original walks it in its arguments' slots, which
// no caller reads. Returns s.
gaddr<char> text_spread(rc::Cpu& c, gaddr<char> text, uint32_t, uint8_t fill, uint32_t k) {
	const Bytes bytes(c, text);
	uint32_t n = 0;
	while (bytes.at<uint8_t>(n)) ++n;
	const uint32_t length = (n - 1) * k + n;
	uint32_t at = length - 1;
	for (uint32_t j = n; static_cast<int32_t>(n) > 0 && j-- > 0;) {
		bytes.at<uint8_t>(at) = bytes.at<uint8_t>(j).get();
		for (uint32_t f = 1; static_cast<int32_t>(k) > 0 && f <= k; ++f) bytes.at<uint8_t>(at - f) = fill;
		at -= k + 1;
	}
	bytes.at<uint8_t>(length) = 0;
	return text;
}

// sort_by_values(count, indices, values, descending): both arrays put in
// the order of the values, in place: for each value from the greatest down
// (with `descending`, from the least up), its entries swapped (as the
// original's xors) to the end of the part not yet sorted, which a value's
// span of passes walk. The original keeps the walk's index in count's
// slot, which no caller reads.
uint32_t sort_by_values(rc::Cpu& c, int32_t count, gaddr<uint32_t> indices, gaddr<int32_t> values, bool descending) {
	const Bytes index_data(c, indices), value_data(c, values);
	const auto offset = [](int32_t i) { return 4 * static_cast<uint32_t>(i); };
	const auto value = [&](int32_t i) { return value_data.at<uint32_t>(offset(i)).get(); };
	uint32_t least = 0x7fffffff, most = 0x80000000;
	for (int32_t i = 0; i < count; ++i)
		if (static_cast<int32_t>(value(i)) < static_cast<int32_t>(least)) least = value(i);
	for (int32_t i = 0; i < count; ++i)
		if (static_cast<int32_t>(value(i)) > static_cast<int32_t>(most)) most = value(i);
	int32_t last = count - 1;
	const auto span = static_cast<int32_t>(most - least);
	const auto swap = [](Field<uint32_t> a, Field<uint32_t> b) {
		a = b.get() ^ a.get();
		b = b.get() ^ a.get();
		a = a.get() ^ b.get();
	};
	uint32_t down = most;
	for (int32_t k = 0; span >= 0 && k <= span; ++k, --down) {
		const uint32_t target = descending ? static_cast<uint32_t>(k) + least : down;
		if (last < 0) continue;
		int32_t i = 0;
		do {
			if (value(i) == target) {
				if (i != last) {
					swap(value_data.at<uint32_t>(offset(i)), value_data.at<uint32_t>(offset(last)));
					swap(index_data.at<uint32_t>(offset(i)), index_data.at<uint32_t>(offset(last)));
				}
				--last;
			} else {
				++i;
			}
		} while (i <= last);
	}
	return down;
}

} // namespace civ3::engine

CIV3_ADAPTER(text_change_case, civ3::engine::text_change_case);
CIV3_ADAPTER(text_spread, civ3::engine::text_spread);
CIV3_ADAPTER(sort_by_values, civ3::engine::sort_by_values);
