// The C++ library's vector of ints (civ3/include/civ3/game/biq/unit_type.h's
// IntVector) and of pairs of ints (the lava's), as MSVC 6 instantiates
// them: their size, checked subscript, insert, resize, assignment and
// erase, the uninitialised copies and fills they use, and the range error
// that every vector's check throws. Their storage comes from operator new
// and goes back to operator delete; a failed allocation leaves a vector
// without storage, whose elements' constructions skip the null places.
#include "civ3/game/native/int_vector.h"
#include "civ3/guest/override.h"
#include "civ3/crt/runtime.h"
#include "civ3/engine/animation.h"
#include "civ3/guest/bytes.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/int_vector.h"
#include "civ3/game/cxx_string.h"
#include "civ3/guest/override.h"
#include "civ3/guest/diagnostics.h"

#include <exception>


namespace {

using civ3::biq::IntVector;

uint32_t rd(const rc::Cpu& c, uint32_t at) { return civ3::Bytes(c, at).at<uint32_t>(0).get(); }
void wr(rc::Cpu& c, uint32_t at, uint32_t v) { civ3::Bytes(c, at).at<uint32_t>(0) = v; }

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

uint32_t civ3::int_vector::size(rc::Cpu& c, biq::IntVector v) {
	return Ints::count(c, v);
}

CIV3_ADAPTER(int_vector_size, civ3::int_vector::size);
uint32_t civ3::int_vector::lava_size(rc::Cpu& c, biq::IntVector v) {
	return Pairs::count(c, v);
}

CIV3_ADAPTER(lava_size, civ3::int_vector::lava_size);

uint32_t civ3::int_vector::uninitialized_copy(rc::Cpu& c, uint32_t first, uint32_t last, uint32_t to) {
	return Ints::copy(c, first, last, to);
}

CIV3_ADAPTER(int_uninitialized_copy, civ3::int_vector::uninitialized_copy);
uint32_t civ3::int_vector::uninitialized_fill(rc::Cpu& c, uint32_t to, uint32_t n, uint32_t value) {
	return Ints::fill(c, to, n, value);
}

CIV3_ADAPTER(int_uninitialized_fill, civ3::int_vector::uninitialized_fill);
uint32_t civ3::int_vector::lava_uninitialized_copy(rc::Cpu& c, uint32_t first, uint32_t last, uint32_t to) {
	return Pairs::copy(c, first, last, to);
}

CIV3_ADAPTER(lava_uninitialized_copy, civ3::int_vector::lava_uninitialized_copy);
uint32_t civ3::int_vector::lava_uninitialized_fill(rc::Cpu& c, uint32_t to, uint32_t n, uint32_t value) {
	return Pairs::fill(c, to, n, value);
}

CIV3_ADAPTER(lava_uninitialized_fill, civ3::int_vector::lava_uninitialized_fill);

// The plain copy (std::copy), which writes every place: the end of the copy.
uint32_t civ3::int_vector::copy(rc::Cpu& c, uint32_t first, uint32_t last, uint32_t to) {
	for (; first != last; first += 4, to += 4) wr(c, to, rd(c, first));
	return to;
}

CIV3_ADAPTER(int_copy, civ3::int_vector::copy);

// An element made at a place, unless it is null: the place.
uint32_t civ3::int_vector::construct(rc::Cpu& c, uint32_t at, uint32_t value) {
	if (at) wr(c, at, rd(c, value));
	return at;
}

CIV3_ADAPTER(int_construct, civ3::int_vector::construct);

// erase(from, to): [to, last) moved down to `from`, the end with it.
// `from`.
uint32_t civ3::int_vector::erase(rc::Cpu& c, biq::IntVector v, uint32_t from, uint32_t to) {
	Ints::erase(c, v, from, to);
	return from;
}

CIV3_ADAPTER(int_vector_erase, civ3::int_vector::erase);

void civ3::int_vector::resize_entry(rc::Cpu& c, biq::IntVector v, uint32_t n, uint32_t value) {
	Ints::resize(c, v, n, value);
}

CIV3_ADAPTER(int_vector_resize, civ3::int_vector::resize_entry);
void civ3::int_vector::lava_resize(rc::Cpu& c, biq::IntVector v, uint32_t n, uint32_t value) {
	Pairs::resize(c, v, n, value);
}

CIV3_ADAPTER(lava_resize, civ3::int_vector::lava_resize);

// The checked subscript: the place of element `i`, after the range error
// for one past the end.
uint32_t civ3::game::int_vector_at(rc::Cpu& c, biq::IntVector v, uint32_t i) {
	if (!v.first() || Ints::count(c, v) <= i) direct<vector_out_of_range>(c, v.addr);
	return v.first().get() + i * 4;
}
CIV3_ADAPTER(int_vector_at, civ3::game::int_vector_at);


// insert(at, n, value): `n` copies of `*value` at `at`, the elements after
// it moved up, in new storage where it has no room (twice its size, or
// what it needs if that is more).
void civ3::int_vector::insert(rc::Cpu& c, biq::IntVector v, uint32_t at, uint32_t n, uint32_t value) {
	Ints::insert(c, v, at, n, value);
}

CIV3_ADAPTER(int_vector_insert, civ3::int_vector::insert);

// operator=: the other vector's elements, over this one's where it has as
// many or room for them, else in new storage of their count. `this`.
uint32_t civ3::int_vector::assign(rc::Cpu& c, biq::IntVector v, biq::IntVector other) {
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

CIV3_ADAPTER(int_vector_assign, civ3::int_vector::assign);

// The unit art's lists' push (unit_art_sheets' and the others of
// civ3/game/win_main.cpp): a dword at the end of the array at +4, of +8's
// room and +0xc's count, grown first where it is full (to 20, else twice
// its room), the old array copied and given back. 0.
uint32_t civ3::int_vector::push_dword(rc::Cpu& c, DwordList list, uint32_t value) {
	const uint32_t room = list.capacity(), count = list.count();
	if (room > count) {
		list.array()[count] = value;
		list.count() = count + 1;
		return 0;
	}
	list.capacity() = room ? room * 2 : 20;
	const uint32_t block = direct<crt::operator_new>(c, list.capacity().get() * 4).addr;
	if (const uint32_t old = list.array().get())
		for (uint32_t k = 0; k < (count & 0x3fffffff); ++k) wr(c, block + 4 * k, rd(c, old + 4 * k));
	wr(c, block + count * 4, value);
	list.count() = count + 1;
	direct<crt::operator_delete>(c, list.array().get());
	list.array().set(block);
	return 0;
}

CIV3_ADAPTER(dword_list_push, civ3::int_vector::push_dword);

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
CIV3_STRING(str_invalid_vector_subscript, "invalid vector<T> subscript");
CIV3_GLOBAL(out_of_range_throw_info, out_of_range_throw_info, uint8_t);

struct VectorRangeErrorLayout {
	civ3::vptr vtable;
	uint8_t exception_base[8];
	civ3::embed<civ3::CxxString> message;
};
static_assert(offsetof(VectorRangeErrorLayout, message) == 0xc);

struct VectorRangeError : civ3::View<VectorRangeError, VectorRangeErrorLayout> {
	using View::View;
	CIV3_FIELDS(vtable, message)
};

[[noreturn]] void throw_out_of_range(rc::Cpu& c, civ3::DiagnosticSite thrown) {
	constexpr uint32_t depth = 0x4c;
	const civ3::Frame frame(c);
	const civ3::CxxString text = frame.local<civ3::CxxString>(0x38);
	const VectorRangeError error = frame.local<VectorRangeError>(0x28);
	const civ3::CxxString message = error.message();
	civ3::Local<uint32_t> record = frame.local<uint32_t>(0xc);
	record = civ3::exception_chain_head(c).get();
	civ3::exception_chain_head(c) = record.addr;
	constexpr uint32_t size = sizeof("invalid vector<T> subscript") - 1;
	text.allocator() = 0;
	text.text() = nullptr;
	text.size() = 0;
	text.capacity() = 0;
	if (civ3::direct_at<civ3::cxx_string::grow>(c, depth, text, size, 1u) & 0xff) {
		const civ3::Bytes dst(text.text());
		dst.copy(civ3::Bytes(c, str_invalid_vector_subscript.ptr()), size);
		text.size() = size;
		dst.at<uint8_t>(size) = 0;
	}
	message.allocator() = text.allocator().get();
	civ3::direct_at<civ3::cxx_string::tidy>(c, depth, message, 0u);
	civ3::direct_at<civ3::cxx_string::assign>(c, depth, message, text, 0u, 0xffffffffu);
	error.vtable() = CIV3_VTABLE(out_of_range_vtable);
	civ3::uncaught_throw_at(c, depth, thrown, error.addr,
		out_of_range_throw_info(c).addr, str_invalid_vector_subscript.get());
	std::terminate();
}

} // namespace

uint32_t civ3::game::vector_out_of_range(rc::Cpu& c, uint32_t) { throw_out_of_range(c, DiagnosticSite::vector_subscript_throw); }
CIV3_ADAPTER(vector_out_of_range, civ3::game::vector_out_of_range);
uint32_t civ3::game::lava_out_of_range(rc::Cpu& c, uint32_t) { throw_out_of_range(c, DiagnosticSite::lava_subscript_throw); }
CIV3_ADAPTER(lava_out_of_range, civ3::game::lava_out_of_range);
uint32_t civ3::game::unit_rows_out_of_range(rc::Cpu& c, uint32_t) { throw_out_of_range(c, DiagnosticSite::unit_row_subscript_throw); }
CIV3_ADAPTER(unit_rows_out_of_range, civ3::game::unit_rows_out_of_range);
