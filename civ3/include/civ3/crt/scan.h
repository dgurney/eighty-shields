// MSVC 6 scanf primitives (_input, 0x00650627) preserving 32-bit %d wrapping.
// Sources yield a byte (0..255) or `end`, and unget any non-`end` byte.
#pragma once

#include "civ3/crt/runtime.h"
#include "civ3/crt/strings.h"
#include "civ3/guest/frame.h"

namespace civ3::crt::scan {

constexpr int32_t end = -1;

struct Stream {
	uint32_t depth;
	gaddr<CrtFile> file;
	int32_t get();
	void unget(int32_t byte);
};

struct Text {
	gaddr<const uint8_t> at;
	int32_t get() {
		const uint8_t b = deref(at);
		if (!b) return end;
		at += 1;
		return b;
	}
	void unget(int32_t ch) {
		if (ch != end) at -= 1;
	}
};

// _whiteout (0x006510b4): returns the first non-whitespace byte.
template <class Source> int32_t skip_space(Source& s) {
	int32_t ch;
	while (is_space(ch = s.get())) {}
	return ch;
}

template <class Source> void white(Source& s) { s.unget(skip_space(s)); }

// Trailing whitespace in the format peeks and ungets one extra byte (_input, 0x00650f9d).
template <class Source> void white_at_end(Source& s) {
	white(s);
	s.unget(s.get());
}

template <class Source> bool literal(Source& s, uint8_t want) {
	const int32_t ch = s.get();
	if (ch == want) return true;
	s.unget(ch);
	return false;
}

// Conversion result; once `ended` is true, _input stops converting (0x00650fdb).
struct Read {
	bool converted;
	bool ended;
};

// %d without width: wraps in 32 bits (0x00650d6f); a sign with no digits stays consumed.
template <class Source> Read decimal(Source& s, int32_t& out) {
	int32_t ch = skip_space(s);
	const bool negative = ch == '-';
	if (ch == '-' || ch == '+') ch = s.get();
	uint32_t total = 0;
	bool digits = false;
	for (; is_decimal_digit(ch); ch = s.get(), digits = true) total = total * 10 + static_cast<uint32_t>(ch - '0');
	s.unget(ch);
	if (digits) out = static_cast<int32_t>(negative ? 0 - total : total);
	return {digits, ch == end};
}

// %s without width: reads non-whitespace bytes into `put`.
template <class Source, class Put> Read word(Source& s, Put put) {
	s.unget(skip_space(s));
	int32_t ch;
	bool any = false;
	while ((ch = s.get()) != end && !is_space(ch)) {
		put(static_cast<uint8_t>(ch));
		any = true;
	}
	s.unget(ch);
	return {any, ch == end};
}

} // namespace civ3::crt::scan
