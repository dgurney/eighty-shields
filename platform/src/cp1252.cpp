#include "platform/cp1252.h"

#include <SDL3/SDL.h>

namespace platform::cp1252 {

namespace {

// 0x80-0x9F; every other byte is the code point of the same value.
constexpr char16_t kHigh[32] = {
	0x20AC, 0x0081, 0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021, 0x02C6, 0x2030, 0x0160, 0x2039, 0x0152, 0x008D, 0x017D, 0x008F,
	0x0090, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014, 0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0x009D, 0x017E, 0x0178,
};

} // namespace

char32_t to_unicode(uint8_t b) { return b >= 0x80 && b < 0xA0 ? kHigh[b - 0x80] : b; }

std::optional<uint8_t> from_unicode(char32_t u) {
	if (u < 0x80 || (u >= 0xA0 && u < 0x100)) return static_cast<uint8_t>(u);
	for (uint8_t i = 0; i < 32; ++i)
		if (char32_t{kHigh[i]} == u) return static_cast<uint8_t>(0x80 + i);
	return std::nullopt;
}

std::string to_utf8(std::string_view s) {
	std::string out;
	out.reserve(s.size());
	char buf[4];
	for (const char ch : s) out.append(buf, SDL_UCS4ToUTF8(to_unicode(static_cast<uint8_t>(ch)), buf));
	return out;
}

std::string from_utf8(std::string_view s) {
	std::string out;
	out.reserve(s.size());
	const char* p = s.data();
	size_t left = s.size();
	while (left) {
		const Uint32 u = SDL_StepUTF8(&p, &left);
		if (!u) { // SDL_StepUTF8 does not step over a NUL
			++p;
			--left;
		}
		out.push_back(static_cast<char>(from_unicode(u).value_or('?')));
	}
	return out;
}

uint8_t to_upper(uint8_t b) {
	if (b >= 'a' && b <= 'z') return static_cast<uint8_t>(b - 32);
	if (b >= 0xE0 && b <= 0xFE && b != 0xF7) return static_cast<uint8_t>(b - 32);
	if (b == 0x9A || b == 0x9C || b == 0x9E) return static_cast<uint8_t>(b - 16); // š œ ž
	if (b == 0xFF) return 0x9F;                                                   // ÿ
	return b;
}

uint8_t to_lower(uint8_t b) {
	if (b >= 'A' && b <= 'Z') return static_cast<uint8_t>(b + 32);
	if (b >= 0xC0 && b <= 0xDE && b != 0xD7) return static_cast<uint8_t>(b + 32);
	if (b == 0x8A || b == 0x8C || b == 0x8E) return static_cast<uint8_t>(b + 16); // Š Œ Ž
	if (b == 0x9F) return 0xFF;                                                   // Ÿ
	return b;
}

std::string to_lower(std::string_view s) {
	std::string out(s);
	for (char& ch : out) ch = static_cast<char>(to_lower(static_cast<uint8_t>(ch)));
	return out;
}

} // namespace platform::cp1252
