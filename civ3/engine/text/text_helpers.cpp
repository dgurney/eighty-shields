// The game's small helpers of texts (0x005cda00 to 0x005cdcd0), which the
// game's screens and messages call.

#include "platform/cp1252.h"
#include "civ3/crt/strings.h"
#include "civ3/guest/override.h"
#include "civ3/guest/frame.h"
#include "civ3/engine/text.h"
#include "civ3/text.h"

#include <cstring>

namespace civ3::engine {

// text_change_case(s, how): for 1 its first character raised (toupper of
// it as a signed char), for 2 all of it (CharUpperA); otherwise unchanged.
// Returns s.
gaddr<char> text_change_case(gaddr<char> text, int32_t how) {
	char* const bytes = chars(text);
	switch (how) {
	case 1: {
		const auto first = static_cast<int8_t>(bytes[0]);
		bytes[0] = static_cast<char>(crt::to_upper(static_cast<uint32_t>(static_cast<int32_t>(first))));
		break;
	}
	case 2: platform::cp1252::uppercase(civ3::host_buffer(text)); break;
	default: break;
	}
	return text;
}

// text_spread inserts k fill characters between
// adjacent letters. Its callers display the string starting at text[0].
// The backward loop also wrote before the buffer after the first letter.
gaddr<char> text_spread(gaddr<char> text, uint32_t, uint8_t fill, uint32_t k) {
	char* const bytes = chars(text);
	const size_t n = std::strlen(bytes);
	if (n < 2) return text;
	size_t end = n + (n - 1) * k;
	bytes[end] = 0;
	for (size_t i = n - 1; i > 0; --i) {
		bytes[--end] = bytes[i];
		for (uint32_t f = 0; f < k; ++f) bytes[--end] = static_cast<char>(fill);
	}
	return text;
}

// sort_by_values(count, indices, values, descending): both arrays put in
// the order of the values, in place: for each value from the greatest down
// (with `descending`, from the least up), its entries swapped (as the
// original's xors) to the end of the part not yet sorted, which a value's
// span of passes walk. The original keeps the walk's index in count's
// slot, which no caller reads.
uint32_t sort_by_values(int32_t count, gaddr<uint32_t> indices, gaddr<int32_t> values, bool descending) {
	const auto index_data = elements(indices);
	const auto value_data = elements(values);
	const auto value = [&](int32_t i) { return static_cast<uint32_t>(value_data[static_cast<uint32_t>(i)].get()); };
	uint32_t least = 0x7fffffff, most = 0x80000000;
	for (int32_t i = 0; i < count; ++i)
		if (static_cast<int32_t>(value(i)) < static_cast<int32_t>(least)) least = value(i);
	for (int32_t i = 0; i < count; ++i)
		if (static_cast<int32_t>(value(i)) > static_cast<int32_t>(most)) most = value(i);
	int32_t last = count - 1;
	const auto span = static_cast<int32_t>(most - least);
	const auto swap = [](auto a, auto b) {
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
					swap(value_data[static_cast<uint32_t>(i)], value_data[static_cast<uint32_t>(last)]);
					swap(index_data[static_cast<uint32_t>(i)], index_data[static_cast<uint32_t>(last)]);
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

