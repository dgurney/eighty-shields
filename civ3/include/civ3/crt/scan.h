// The parts of the C runtime's scanf (MSVC 6's _input, 0x00650627) that
// the game's formats use, over a source of bytes: a guest string as sscanf
// reads it, or a stream as fscanf does. The formats are constants of their
// calls: " = %d" (0x0068421c, ini_file_profile_int at 0x00427b00), "%d\n"
// (0x00685f24, map_message_show at 0x004d7810) and "%s %d %d %d %d %d\n"
// (0x0072bde8, high_scores_read at 0x00540820). They read files the player
// can edit, so their quirks are kept: %d's value wraps at 32 bits where the
// host's scanf saturates or leaves it undefined.
//
// A source gives a byte (0 to 255) or `end`, and takes back the byte read
// last, as _input's INC and UN_INC do; `end` is never given back.
#pragma once

#include "civ3/crt/runtime.h"
#include "civ3/crt/strings.h"

namespace civ3::crt::scan {

constexpr int32_t end = -1;

// The stream as _input reads it: the buffer's next byte, then _filbuf
// (0x00651083), and a byte but EOF given back with _ungetc_lk (0x0065109d).
struct Stream {
	rc::Cpu& c;
	uint32_t depth;
	gaddr<CrtFile> file;
	int32_t get();
	void unget(int32_t byte);
};

// A guest string, which ends at its terminator: sscanf's string FILE, whose
// count is the string's length (0x0064addc), gives EOF there however often
// it is read.
struct Text {
	const rc::Cpu& c;
	gaddr<const uint8_t> at;
	int32_t get() {
		const uint8_t b = deref(c, at);
		if (!b) return end;
		at += 1;
		return b;
	}
	void unget(int32_t ch) {
		if (ch != end) at -= 1;
	}
};

// White space skipped (_whiteout, 0x006510b4): the first byte that is not.
template <class Source> int32_t skip_space(Source& s) {
	int32_t ch;
	while (is_space(ch = s.get())) {}
	return ch;
}

// A run of white space in the format: the input's white space skipped.
template <class Source> void white(Source& s) { s.unget(skip_space(s)); }

// A run of white space that ends the format: _input goes on from it to the
// format's terminator as to a character to match (0x00650f9d), so it reads
// one more byte, which the terminator never matches, and gives it back.
template <class Source> void white_at_end(Source& s) {
	white(s);
	s.unget(s.get());
}

// A character of the format other than '%' and white space: the next byte
// read, given back where it is not the character.
template <class Source> bool literal(Source& s, uint8_t want) {
	const int32_t ch = s.get();
	if (ch == want) return true;
	s.unget(ch);
	return false;
}

// What a conversion read: whether it converted, and whether its last byte
// read was the input's end, after which _input converts nothing more
// (0x00650fdb).
struct Read {
	bool converted;
	bool ended;
};

// %d without a width: white space, a sign, then decimal digits, the value
// times 10 plus each digit in 32 bits (0x00650d6f); the byte after them given
// back. No digit after the sign converts nothing, and the sign stays read.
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

// %s without a width: white space, then the bytes up to the next white space
// (sbrackset " \t-\r]", 0x0073cdc0, which is isspace's set) or the end, each
// given to `put` as it is read; the byte after them given back.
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
