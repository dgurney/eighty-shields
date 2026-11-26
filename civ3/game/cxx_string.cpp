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
#include "civ3/guest/bytes.h"
#include "civ3/guest/frame.h"
#include "civ3/guest/override.h"
#include "civ3/guest/diagnostics.h"

#include <algorithm>

namespace {

using civ3::Bytes;
using civ3::gaddr;
using civ3::CxxString;
using civ3::Local;

CIV3_GLOBAL(int_throw_info, throw_info_int, uint32_t);

constexpr uint32_t max_size = 0xfffffffd;
// The count of a block that is shared no more.
constexpr uint8_t frozen = 0xff;

Local<uint8_t> sharers(rc::Cpu& c, gaddr<char> text) {
	return Bytes(c, text - 1).at<uint8_t>(0);
}

bool shared(rc::Cpu& c, const CxxString s) {
	const gaddr<char> text = s.text().get();
	return text && sharers(c, text) != 0 && sharers(c, text) != frozen;
}

// The string's hold on its block let go: one sharer fewer, or the block
// freed where no other string shares it.
void release(rc::Cpu& c, const CxxString s) {
	const gaddr<char> text = s.text().get();
	if (!text) return;
	Local<uint8_t> n = sharers(c, text);
	if (n == 0 || n == frozen) civ3::direct<civ3::crt::operator_delete>(c, text - 1);
	else --n;
}

void clear(const CxxString s) {
	s.text() = nullptr;
	s.size() = 0;
	s.capacity() = 0;
}

// _Copy(n): a block of its own for n characters, rounded up to 31 past a
// multiple of 32, with as much of the old text as it holds.
void copy(rc::Cpu& c, const CxxString s, uint32_t n) {
	uint32_t room = n | 0x1f;
	if (room > max_size) room = n;
	const int32_t bytes = static_cast<int32_t>(room + 2);
	const civ3::gaddr<void> block = civ3::direct<civ3::crt::operator_new>(c, static_cast<uint32_t>(std::max(bytes, 0)));
	const uint32_t kept = std::min(s.size().get(), room);
	if (kept) Bytes(c, block + 1).copy(Bytes(s.text()), kept);
	release(c, s);
	Bytes(c, block).at<uint8_t>(0) = 0;
	s.text().set((block + 1).as<char>());
	s.capacity() = room;
	s.size() = kept;
	Bytes(s.text()).at<uint8_t>(kept) = 0;
}

// _Grow(n, trim): room for n characters, whether there is some. An empty
// string lets go of its block where `trim`, else keeps it, empty; a
// shared one takes a block of its own; `trim` takes a new block for one
// past 31 characters.
bool grow(rc::Cpu& c, const CxxString s, uint32_t n, bool trim) {
	// The original's debug trace of a length past max_size does nothing.
	if (shared(c, s)) {
		if (n) {
			copy(c, s, n);
			return true;
		}
		--sharers(c, s.text().get());
		clear(s);
		return false;
	}
	if (!n) {
		if (trim) {
			release(c, s);
			clear(s);
		} else if (s.text()) {
			s.size() = 0;
			Bytes(s.text()).at<uint8_t>(0) = 0;
		}
		return false;
	}
	const uint32_t capacity = s.capacity().get();
	if (trim && (capacity > 0x1f || capacity < n)) {
		release(c, s);
		clear(s);
		copy(c, s, n);
	} else if (!trim && capacity < n) {
		copy(c, s, n);
	}
	return true;
}

void set_size(const CxxString s, uint32_t n) {
	s.size() = n;
	Bytes(s.text()).at<uint8_t>(n) = 0;
}

// _Split: a shared text copied into a block of the string's own, up to
// its first NUL.
void split(rc::Cpu& c, const CxxString s) {
	if (!shared(c, s)) return;
	const gaddr<char> old = s.text().get();
	--sharers(c, old);
	clear(s);
	const uint32_t n = static_cast<uint32_t>(Bytes(c, old).str().size());
	if (!n) return;
	copy(c, s, n);
	Bytes(s.text()).copy(Bytes(c, old), n);
	set_size(s, n);
}

// _Xlen: a throw of the int -1 from a local below the entry esp, the
// platform's end of the process (docs/ARCHITECTURE.md, "Exceptions";
// platform::process::uncaught_throw), where _Xlen calls _CxxThrowException
// (0x00499803).
[[noreturn]] void throw_length(rc::Cpu& c) {
	constexpr uint32_t depth = 4;
	constexpr civ3::DiagnosticSite thrown = civ3::DiagnosticSite::string_length_throw;
	Local<int32_t> value = civ3::Frame(c).local<int32_t>(depth);
	value = -1;
	civ3::uncaught_throw_at(c, depth, thrown, value.ptr(), int_throw_info(c).ptr(), "-1");
	civ3::trap_at(c, thrown, "the platform's uncaught throw returned");
}

// erase(at, n) of a string of its own, n within it: the rest moved down
// and the length cut, where it has room for it.
void erase(rc::Cpu& c, const CxxString s, uint32_t at, uint32_t n) {
	if (!n) return;
	const Bytes text(s.text());
	const uint32_t size = s.size();
	(text + at).copy(text + at + n, size - at - n);
	if (grow(c, s, size - n, false)) set_size(s, size - n);
}

} // namespace

// assign(from, at, n): the string made the n characters of `from` at `at`
// (as many as it has). Where they are all of `from`'s and its block can
// take another sharer, the string shares it; from itself, it is cut to
// them.
CxxString civ3::cxx_string::assign(rc::Cpu& c, CxxString s, CxxString from, uint32_t at, uint32_t size) {
	if (from.size() < at) throw_length(c);
	const uint32_t n = std::min(size, from.size().get() - at);
	if (s == from) {
		if (s.size() < at + n) throw_length(c);
		split(c, s);
		erase(c, s, at + n, s.size().get() - (at + n));
		split(c, s);
		erase(c, s, 0, std::min(at, s.size().get()));
		return s;
	}
	if (n && n == from.size() && sharers(c, from.text().get()) < frozen - 1) {
		release(c, s);
		s.text() = from.text();
		s.size() = from.size();
		s.capacity() = from.capacity();
		++sharers(c, from.text().get());
		return s;
	}
	if (grow(c, s, n, true)) {
		Bytes(s.text()).copy(Bytes(from.text()) + at, n);
		set_size(s, n);
	}
	return s;
}

// _Tidy(built): the string emptied, letting go of its block where `built`
// (else its fields are taken for unset).
void civ3::cxx_string::tidy(rc::Cpu& c, CxxString s, uint32_t built) {
	if (built & 0xff) release(c, s);
	clear(s);
}

uint32_t civ3::cxx_string::grow(rc::Cpu& c, CxxString s, uint32_t size, uint32_t trim) {
	return ::grow(c, s, size, trim & 0xff);
}

CIV3_ADAPTER(string_assign, civ3::cxx_string::assign);
CIV3_ADAPTER(string_tidy, civ3::cxx_string::tidy);
CIV3_ADAPTER(string_grow, civ3::cxx_string::grow);
