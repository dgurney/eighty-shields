// Text as the game keeps it: NUL-terminated bytes in fixed-size fields,
// and C strings in buffers whose size only their caller knows.
#pragma once

#include "civ3/classes.h"
#include "platform/log.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string_view>

namespace civ3 {

// A char[N] field. The copies reproduce the C calls the original makes; a
// source that does not fit ends the game instead of writing past the field,
// so a site whose original really overruns writes the spill itself.
template <size_t N> struct FixedString {
	static_assert(N > 0);
	static constexpr size_t capacity = N;

	char chars[N];

	char* data() { return chars; }
	const char* data() const { return chars; }
	char* ptr() { return chars; }
	const char* ptr() const { return chars; }

	// To the first NUL, or the whole field when it has none.
	std::string_view view() const {
		const void* end = std::memchr(chars, 0, N);
		return {chars, end ? static_cast<size_t>(static_cast<const char*>(end) - chars) : N};
	}
	operator std::string_view() const { return view(); }
	size_t size() const { return view().size(); }
	bool empty() const { return chars[0] == 0; }
	char& operator[](size_t i) { return chars[i]; }
	const char& operator[](size_t i) const { return chars[i]; }
	friend bool operator==(const FixedString& a, std::string_view b) { return a.view() == b; }

	// strcpy: the text to its first NUL, and a NUL.
	void assign(std::string_view s) { place(0, s); }
	// strcat.
	void append(std::string_view s) { place(size(), s); }
	// strcpy and strcat cut to the field: as much of the text as fits before
	// the last byte, and a NUL. For the copies where the original's runs past
	// the field only on hand-edited input, and the rewrite keeps the start of
	// the text instead of ending the game.
	void assign_truncated(std::string_view s) { place_truncated(0, s); }
	void append_truncated(std::string_view s) { place_truncated(size(), s); }
	// strncpy: at most n bytes, the rest of the n NUL; no NUL when s fills them.
	void assign_n(std::string_view s, size_t n) {
		fits(n);
		s = s.substr(0, std::min(s.find('\0'), n));
		if (!s.empty()) std::memmove(chars, s.data(), s.size());
		std::memset(chars + s.size(), 0, n - s.size());
	}
	// strncpy(field, s, N - 1) and a NUL in the last byte: the text cut to the
	// field, the rest of it NUL.
	void assign_padded(std::string_view s) {
		assign_n(s, N - 1);
		chars[N - 1] = 0;
	}
	// lstrcpynA: at most n - 1 bytes a byte at a time, then a NUL, the rest
	// left as it was.
	void assign_capped(const char* s, size_t n) {
		fits(n);
		if (!n) return;
		size_t k = 0;
		for (; k + 1 < n && s[k]; ++k) chars[k] = s[k];
		chars[k] = 0;
	}

private:
	static void fits(size_t bytes) {
		if (bytes > N) platform::fatal("%zu bytes of text for a field of %zu", bytes, N);
	}
	void place(size_t at, std::string_view s) {
		s = s.substr(0, s.find('\0'));
		fits(at + s.size() + 1);
		if (!s.empty()) std::memmove(chars + at, s.data(), s.size());
		chars[at + s.size()] = 0;
	}
	void place_truncated(size_t at, std::string_view s) {
		at = std::min(at, N - 1);
		s = s.substr(0, std::min(s.find('\0'), N - 1 - at));
		if (!s.empty()) std::memmove(chars + at, s.data(), s.size());
		chars[at + s.size()] = 0;
	}
};

// C strings in buffers of a size the callee is not told, as the original
// passes them: nothing here can check a size.
namespace cstr {

inline std::string_view view(const char* s) { return s; }
// strcpy, with memmove so that a source inside the destination copies as the original's did.
inline void copy(char* dst, std::string_view s) {
	s = s.substr(0, s.find('\0'));
	if (!s.empty()) std::memmove(dst, s.data(), s.size());
	dst[s.size()] = 0;
}
// strcat.
inline void append(char* dst, std::string_view s) { copy(dst + std::strlen(dst), s); }

} // namespace cstr

} // namespace civ3
