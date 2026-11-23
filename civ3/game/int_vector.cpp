// The C++ library's vector of ints (civ3/include/civ3/game/biq/unit_type.h's
// IntVector) and of pairs of ints (the lava's), as MSVC 6 instantiates
// them: their size, checked subscript, insert, resize, assignment and
// erase, the uninitialised copies and fills they use, and the range error
// that every vector's check throws. Their storage comes from operator new
// and goes back to operator delete; a failed allocation leaves a vector
// without storage, whose elements' constructions skip the null places.
#include "civ3/crt/runtime.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/int_vector.h"
#include "civ3/guest/override.h"
#include "platform/process.h"

#include <cstring>

CIV3_HAND_WRITTEN(string_grow);
CIV3_HAND_WRITTEN(string_tidy);
CIV3_HAND_WRITTEN(string_assign);
CIV3_HAND_WRITTEN(vector_out_of_range);

namespace {

using civ3::biq::IntVector;

uint32_t rd(const rc::Cpu& c, uint32_t at) { return rc::rd32(c.mem, at); }
void wr(rc::Cpu& c, uint32_t at, uint32_t v) { rc::wr32(c.mem, at, v); }

// A vector of elements of `Size` bytes: its count from its pointers, and
// the uninitialised copy and fill of its elements, which skip the null
// places of a failed allocation.
template <uint32_t Shift>
struct Elements {
	static constexpr uint32_t Size = 1u << Shift;
	// The elements from `a` to `b`, as the original's arithmetic shift and
	// unsigned compares take them.
	static uint32_t between(uint32_t a, uint32_t b) { return static_cast<uint32_t>(static_cast<int32_t>(b - a) >> Shift); }
	static uint32_t count(const rc::Cpu&, IntVector v) {
		const uint32_t first = v.first().get();
		return first ? between(first, v.last().get()) : 0;
	}
	static void put(rc::Cpu& c, uint32_t to, uint32_t from) {
		for (uint32_t k = 0; k < Size; k += 4) wr(c, to + k, rd(c, from + k));
	}
	// [first, last) copied to `to`: the end of the copy.
	static uint32_t copy(rc::Cpu& c, uint32_t first, uint32_t last, uint32_t to) {
		for (; first != last; first += Size, to += Size)
			if (to) put(c, to, first);
		return to;
	}
	// `n` copies of `*value` at `to`: the end of the fill, or 0 for none.
	static uint32_t fill(rc::Cpu& c, uint32_t to, uint32_t n, uint32_t value) {
		if (!n) return 0;
		for (; n; --n, to += Size)
			if (to) put(c, to, value);
		return to;
	}

	// resize(n, value): elements of `*value` added up to `n`, in new storage
	// where it has no room (twice its size, or what it needs if that is
	// more), or the vector cut to `n`. Its calls go `depth` below c.esp, under
	// a caller's frame that holds `value`.
	static void resize(rc::Cpu& c, IntVector v, uint32_t n, uint32_t value, uint32_t depth = 0) {
		const uint32_t first = v.first().get();
		const uint32_t size = count(c, v);
		if (size >= n) {
			if (first && n < size) v.last().set(first + n * Size);
			return;
		}
		const uint32_t last = v.last().get();
		const uint32_t more = n - size;
		if (between(last, v.end().get()) < more) {
			const uint32_t grow = first && between(first, last) > more ? between(first, last) : more;
			const int32_t capacity = static_cast<int32_t>(count(c, v) + grow);
			const uint32_t block =
				civ3::direct_at<civ3::crt::operator_new>(c, depth, static_cast<uint32_t>(capacity < 0 ? 0 : capacity) * Size).addr;
			const uint32_t at = copy(c, first, last, block);
			fill(c, at, more, value);
			copy(c, last, v.last().get(), at + more * Size);
			civ3::direct_at<civ3::crt::operator_delete>(c, depth, civ3::gaddr<void>(v.first().get()));
			v.end().set(block + static_cast<uint32_t>(capacity) * Size);
			const uint32_t kept = count(c, v);
			v.first().set(block);
			v.last().set(block + (kept + more) * Size);
			return;
		}
		if (!more) return;
		fill(c, v.last().get(), more - between(last, v.last().get()), value);
		for (uint32_t p = last; p != v.last().get(); p += Size) put(c, p, value);
		v.last().set(v.last().get() + more * Size);
	}

	// insert(at, n, value): `n` copies of `*value` at `at`, the elements
	// after it moved up, in new storage where it has no room (twice its
	// size, or what it needs if that is more). Its calls go `depth` below
	// c.esp, under a caller's frame that holds `value`.
	static void insert(rc::Cpu& c, IntVector v, uint32_t at, uint32_t n, uint32_t value, uint32_t depth = 0) {
		const uint32_t last = v.last().get();
		if (n <= between(last, v.end().get())) {
			if (between(at, last) < n) {
				// The elements from `at` go past the old end, into raw places.
				copy(c, at, last, at + n * Size);
				fill(c, v.last().get(), n - between(at, v.last().get()), value);
				for (; at != v.last().get(); at += Size) put(c, at, value);
			} else if (n) {
				copy(c, last - n * Size, last, last);
				for (uint32_t p = v.last().get() - n * Size, to = v.last().get(); p != at; p -= Size) {
					to -= Size;
					put(c, to, p - Size);
				}
				for (const uint32_t end = at + n * Size; at != end; at += Size) put(c, at, value);
			} else {
				return;
			}
			v.last().set(v.last().get() + n * Size);
			return;
		}
		const uint32_t first = v.first().get();
		const uint32_t grow = first && between(first, last) > n ? between(first, last) : n;
		const int32_t capacity = static_cast<int32_t>((first ? between(first, last) : 0) + grow);
		const uint32_t block = civ3::direct_at<civ3::crt::operator_new>(c, depth, static_cast<uint32_t>(capacity < 0 ? 0 : capacity) * Size).addr;
		const uint32_t to = copy(c, first, at, block);
		fill(c, to, n, value);
		copy(c, at, v.last().get(), to + n * Size);
		civ3::direct_at<civ3::crt::operator_delete>(c, depth, civ3::gaddr<void>(v.first().get()));
		v.end().set(block + static_cast<uint32_t>(capacity) * Size);
		const uint32_t old_first = v.first().get();
		v.first().set(block);
		v.last().set(old_first ? block + between(old_first, v.last().get()) * Size + n * Size : block + n * Size);
	}

	// erase(from, to): [to, last) moved down to `from`, the end with it.
	static void erase(rc::Cpu& c, IntVector v, uint32_t from, uint32_t to) {
		for (; to != v.last().get(); to += Size, from += Size) put(c, from, to);
		v.last().set(from);
	}
};

using Ints = Elements<2>;
using Pairs = Elements<3>;

} // namespace

void civ3::int_vector::resize(rc::Cpu& c, IntVector v, uint32_t n, uint32_t value, uint32_t depth) {
	Ints::resize(c, v, n, value, depth);
}
uint32_t civ3::int_vector::pairs_count(rc::Cpu& c, IntVector v) { return Pairs::count(c, v); }
void civ3::int_vector::pairs_insert(rc::Cpu& c, IntVector v, uint32_t at, uint32_t n, uint32_t value, uint32_t depth) {
	Pairs::insert(c, v, at, n, value, depth);
}
void civ3::int_vector::pairs_erase(rc::Cpu& c, IntVector v, uint32_t from, uint32_t to) { Pairs::erase(c, v, from, to); }

CIV3_THISCALL(int_vector_size, 0) { return Ints::count(c, IntVector(c, c.ecx)); }
CIV3_THISCALL(lava_size, 0) { return Pairs::count(c, IntVector(c, c.ecx)); }

CIV3_STDCALL(int_uninitialized_copy, 3) { return Ints::copy(c, A(0), A(1), A(2)); }
CIV3_STDCALL(int_uninitialized_fill, 3) { return Ints::fill(c, A(0), A(1), A(2)); }
CIV3_STDCALL(lava_uninitialized_copy, 3) { return Pairs::copy(c, A(0), A(1), A(2)); }
CIV3_STDCALL(lava_uninitialized_fill, 3) { return Pairs::fill(c, A(0), A(1), A(2)); }

// The plain copy (std::copy), which writes every place: the end of the copy.
CIV3_CDECL(int_copy) {
	uint32_t first = A(0), to = A(2);
	for (; first != A(1); first += 4, to += 4) wr(c, to, rd(c, first));
	return to;
}

// An element made at a place, unless it is null: the place.
CIV3_CDECL(int_construct) {
	const uint32_t at = A(0);
	if (at) wr(c, at, rd(c, A(1)));
	return at;
}

// erase(from, to): [to, last) moved down to `from`, the end with it.
// `from`.
CIV3_THISCALL(int_vector_erase, 2) {
	Ints::erase(c, IntVector(c, c.ecx), A(0), A(1));
	return A(0);
}

CIV3_THISCALL(int_vector_resize, 2) {
	Ints::resize(c, IntVector(c, c.ecx), A(0), A(1));
	return c.eax;
}
CIV3_THISCALL(lava_resize, 2) {
	Pairs::resize(c, IntVector(c, c.ecx), A(0), A(1));
	return c.eax;
}

// The checked subscript: the place of element `i`, after the range error
// for one past the end.
CIV3_THISCALL(int_vector_at, 1) {
	const IntVector v(c, c.ecx);
	const uint32_t i = A(0);
	if (!v.first() || Ints::count(c, v) <= i) civ3::call_method(c, civ3_vector_out_of_range, v.addr);
	return v.first().get() + i * 4;
}

// insert(at, n, value): `n` copies of `*value` at `at`, the elements after
// it moved up, in new storage where it has no room (twice its size, or
// what it needs if that is more).
CIV3_THISCALL(int_vector_insert, 3) {
	Ints::insert(c, IntVector(c, c.ecx), A(0), A(1), A(2));
	return c.eax;
}

// operator=: the other vector's elements, over this one's where it has as
// many or room for them, else in new storage of their count. `this`.
CIV3_THISCALL(int_vector_assign, 1) {
	const IntVector v(c, c.ecx), other(c, A(0));
	if (v.addr == other.addr) return v.addr;
	const uint32_t from = other.first().get();
	const uint32_t want = Ints::count(c, other);
	uint32_t to = v.first().get();
	const auto set_end = [&] {
		v.last().set(other.first() ? v.first().get() + Ints::count(c, other) * 4 : v.first().get());
	};
	if (want <= Ints::count(c, v)) {
		for (uint32_t p = from; p != other.last().get(); p += 4, to += 4) wr(c, to, rd(c, p));
		set_end();
		return v.addr;
	}
	if (want <= (to ? Ints::between(to, v.end().get()) : 0)) {
		const uint32_t mid = from + Ints::count(c, v) * 4;
		for (uint32_t p = from; p != mid; p += 4, to += 4) wr(c, to, rd(c, p));
		Ints::copy(c, mid, other.last().get(), v.last().get());
		set_end();
		return v.addr;
	}
	civ3::direct<civ3::crt::operator_delete>(c, civ3::gaddr<void>(to));
	const int32_t n = static_cast<int32_t>(Ints::count(c, other));
	const uint32_t block = civ3::direct<civ3::crt::operator_new>(c, static_cast<uint32_t>(n < 0 ? 0 : n) * 4).addr;
	v.first().set(block);
	const uint32_t end = Ints::copy(c, other.first().get(), other.last().get(), block);
	v.end().set(end);
	v.last().set(end);
	return v.addr;
}

// The unit art's lists' push (unit_art_sheets' and the others of
// civ3/game/win_main.cpp): a dword at the end of the array at +4, of +8's
// room and +0xc's count, grown first where it is full (to 20, else twice
// its room), the old array copied and given back. 0.
CIV3_THISCALL(dword_list_push, 1) {
	const uint32_t list = c.ecx, value = A(0);
	const uint32_t room = rd(c, list + 8), count = rd(c, list + 0xc);
	if (room > count) {
		wr(c, rd(c, list + 4) + count * 4, value);
		wr(c, list + 0xc, count + 1);
		return 0;
	}
	wr(c, list + 8, room ? room * 2 : 20);
	const uint32_t block = civ3::direct<civ3::crt::operator_new>(c, rd(c, list + 8) * 4).addr;
	if (const uint32_t old = rd(c, list + 4))
		for (uint32_t k = 0; k < (count & 0x3fffffff); ++k) wr(c, block + 4 * k, rd(c, old + 4 * k));
	wr(c, block + count * 4, value);
	wr(c, list + 0xc, count + 1);
	civ3::direct<civ3::crt::operator_delete>(c, civ3::gaddr<void>(rd(c, list + 4)));
	wr(c, list + 4, block);
	return 0;
}

namespace {

// The vectors' range error (MSVC 6's _Xran): an out_of_range of "invalid
// vector<T> subscript" built in the frame and thrown, which the game never
// catches (docs/ARCHITECTURE.md, "Exceptions"): the throw is the platform's
// end of the process (platform::process::uncaught_throw), and the
// exception's base, which only a catch would read, is not made, as its
// constructor is the C++ runtime's (exception::exception, 0x0064a918). Its
// strings' allocators, empty classes, take 0. `thrown` is the original's
// call of _CxxThrowException (0x0064aa07): the vectors' (0x00576da0), the
// lava's (0x004f73b0) and the military advisor's unit rows' (0x005772a0),
// whose copies of it differ only in their unwind tables.
[[noreturn]] void throw_out_of_range(rc::Cpu& c, uint32_t thrown) {
	// The frame's objects, from the entry esp: the message's string, and the
	// out_of_range with its string at 0xc.
	const uint32_t text = c.esp - 0x38, error = c.esp - 0x28, message = error + 0xc;
	constexpr uint32_t depth = 0x4c;
	// Its exception registration, which the throw leaves in place: the
	// thread's chain (fs:0) at the record 0xc below the entry esp, linked to
	// the one before.
	const uint32_t record = c.esp - 0xc;
	wr(c, record, rd(c, c.fs_base));
	wr(c, c.fs_base, record);
	const uint32_t literal = civ3::globals::str_invalid_vector_subscript;
	const uint32_t n = static_cast<uint32_t>(std::strlen(civ3::ptr(c, literal)));
	rc::wr8(c.mem, text, 0);
	wr(c, text + 4, 0);
	wr(c, text + 8, 0);
	wr(c, text + 0xc, 0);
	if (civ3::method_at(c, depth, civ3_string_grow, text, {n, 1}) & 0xff) {
		civ3::guest_copy(c, rd(c, text + 4), literal, n);
		wr(c, text + 8, n);
		rc::wr8(c.mem, rd(c, text + 4) + n, 0);
	}
	rc::wr8(c.mem, message, rc::rd8(c.mem, text));
	civ3::method_at(c, depth, civ3_string_tidy, message, {0});
	civ3::method_at(c, depth, civ3_string_assign, message, {text, 0, 0xffffffff});
	wr(c, error, civ3::globals::out_of_range_vtable);
	civ3::platform_at<platform::process::uncaught_throw>(c, depth, thrown, error,
		civ3::globals::out_of_range_throw_info, civ3::ptr(c, literal));
	rc::trap(c, thrown, "the platform's uncaught throw returned");
}

} // namespace

CIV3_THISCALL(vector_out_of_range, 0) { throw_out_of_range(c, 0x00576da0); }
CIV3_THISCALL(lava_out_of_range, 0) { throw_out_of_range(c, 0x004f73b0); }
CIV3_THISCALL(unit_rows_out_of_range, 0) { throw_out_of_range(c, 0x005772a0); }
