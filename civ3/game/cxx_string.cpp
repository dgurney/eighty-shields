// The C++ library's string as MSVC 6 instantiates it (cxx_string.h): the
// methods that the vectors' range errors build their messages with, its
// assignment from part of another (0x00426380), its release (_Tidy,
// 0x00426580) and its making room (_Grow, 0x004265f0). Its new block
// (_Copy, 0x004269e0), its unsharing (_Split, 0x00426af0), its end
// (_Eos, 0x004265d0), max_size (0x004269d0) and its throw of a length
// past it (_Xlen, 0x004997f0), whose callers are these, are inlined. A
// block comes from operator new and goes back to operator delete.
#include "civ3/crt/runtime.h"
#include "civ3/game/cxx_string.h"
#include "civ3/guest/frame.h"
#include "civ3/guest/override.h"
#include "civ3/guest/diagnostics.h"
#include "civ3/raw.h"
#include "civ3/text.h"

#include <algorithm>
#include <cstring>

namespace {

using civ3::gaddr;
using civ3::CxxString;
using civ3::Local;

CIV3_LITERAL(throw_info_int, uint32_t, 0);

constexpr uint32_t max_size = 0xfffffffd;
// The count of a block that is shared no more.
constexpr uint8_t frozen = 0xff;

civ3::Field<uint8_t> sharers(gaddr<char> text) { return civ3::deref((text - 1).as<uint8_t>()); }

bool shared(const CxxString s) {
	const gaddr<char> text = s.text().get();
	return text && sharers(text) != 0 && sharers(text) != frozen;
}

// The string's hold on its block let go: one sharer fewer, or the block
// freed where no other string shares it.
void release(const CxxString s) {
	const gaddr<char> text = s.text().get();
	if (!text) return;
	civ3::Field<uint8_t> n = sharers(text);
	if (n == 0 || n == frozen) civ3::crt::operator_delete(text - 1);
	else --n;
}

void clear(const CxxString s) {
	s.text() = nullptr;
	s.size() = 0;
	s.capacity() = 0;
}

// _Copy(n): a block of its own for n characters, rounded up to 31 past a
// multiple of 32, with as much of the old text as it holds.
void copy(const CxxString s, uint32_t n) {
	uint32_t room = n | 0x1f;
	if (room > max_size) room = n;
	const int32_t bytes = static_cast<int32_t>(room + 2);
	const civ3::gaddr<void> block = civ3::crt::operator_new(static_cast<uint32_t>(std::max(bytes, 0)));
	const uint32_t kept = std::min(s.size().get(), room);
	if (kept) std::memmove(civ3::raw_bytes(block + 1), civ3::chars(s.text().get()), kept);
	release(s);
	civ3::raw_bytes(block)[0] = 0;
	s.text().set((block + 1).as<char>());
	s.capacity() = room;
	s.size() = kept;
	civ3::chars(s.text().get())[kept] = 0;
}

// _Grow(n, trim): room for n characters, whether there is some. An empty
// string lets go of its block where `trim`, else keeps it, empty; a
// shared one takes a block of its own; `trim` takes a new block for one
// past 31 characters.
bool grow(const CxxString s, uint32_t n, bool trim) {
	// The original's debug trace of a length past max_size does nothing.
	if (shared(s)) {
		if (n) {
			copy(s, n);
			return true;
		}
		--sharers(s.text().get());
		clear(s);
		return false;
	}
	if (!n) {
		if (trim) {
			release(s);
			clear(s);
		} else if (s.text()) {
			s.size() = 0;
			civ3::chars(s.text().get())[0] = 0;
		}
		return false;
	}
	const uint32_t capacity = s.capacity().get();
	if (trim && (capacity > 0x1f || capacity < n)) {
		release(s);
		clear(s);
		copy(s, n);
	} else if (!trim && capacity < n) {
		copy(s, n);
	}
	return true;
}

void set_size(const CxxString s, uint32_t n) {
	s.size() = n;
	civ3::chars(s.text().get())[n] = 0;
}

// _Split: a shared text copied into a block of the string's own, up to
// its first NUL.
void split(const CxxString s) {
	if (!shared(s)) return;
	const gaddr<char> old = s.text().get();
	--sharers(old);
	clear(s);
	const uint32_t n = static_cast<uint32_t>(civ3::cstr::view(civ3::chars(old)).size());
	if (!n) return;
	copy(s, n);
	std::memmove(civ3::chars(s.text().get()), civ3::chars(old), n);
	set_size(s, n);
}

// _Xlen: throws int -1 in the original (0x00499803). The game never catches
// C++ exceptions, so terminate via platform::process::uncaught_throw.
[[noreturn]] void throw_length() {
	civ3::uncaught_throw_at(civ3::DiagnosticSite::string_length_throw, "int", "-1");
}

// erase(at, n) of a string of its own, n within it: the rest moved down
// and the length cut, where it has room for it.
void erase(const CxxString s, uint32_t at, uint32_t n) {
	if (!n) return;
	char* const text = civ3::chars(s.text().get());
	const uint32_t size = s.size();
	std::memmove(text + at, text + at + n, size - at - n);
	if (grow(s, size - n, false)) set_size(s, size - n);
}

} // namespace

// assign(from, at, n): the string made the n characters of `from` at `at`
// (as many as it has). Where they are all of `from`'s and its block can
// take another sharer, the string shares it; from itself, it is cut to
// them.
CxxString civ3::cxx_string::assign(CxxString s, CxxString from, uint32_t at, uint32_t size) {
	if (from.size() < at) throw_length();
	const uint32_t n = std::min(size, from.size().get() - at);
	if (s == from) {
		if (s.size() < at + n) throw_length();
		split(s);
		erase(s, at + n, s.size().get() - (at + n));
		split(s);
		erase(s, 0, std::min(at, s.size().get()));
		return s;
	}
	if (n && n == from.size() && sharers(from.text().get()) < frozen - 1) {
		release(s);
		s.text() = from.text();
		s.size() = from.size();
		s.capacity() = from.capacity();
		++sharers(from.text().get());
		return s;
	}
	if (grow(s, n, true)) {
		std::memmove(civ3::chars(s.text().get()), civ3::chars(from.text().get()) + at, n);
		set_size(s, n);
	}
	return s;
}

// _Tidy(built): the string emptied, letting go of its block where `built`
// (else its fields are taken for unset).
void civ3::cxx_string::tidy(CxxString s, uint32_t built) {
	if (built & 0xff) release(s);
	clear(s);
}

uint32_t civ3::cxx_string::grow(CxxString s, uint32_t size, uint32_t trim) {
	return ::grow(s, size, trim & 0xff);
}

