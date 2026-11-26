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
using civ3::gaddr;
// A place in a vector's block, in bytes, as the original's arithmetic takes it.
using Place = gaddr<uint8_t>;
// A vector's element pointer, as its fields and callers hold it.
using Element = gaddr<int32_t>;

Place place(Element p) { return p.as<uint8_t>(); }
Element element(Place p) { return p.as<int32_t>(); }
Place step(Place p, uint32_t bytes) { return p + static_cast<int32_t>(bytes); }
Place back(Place p, uint32_t bytes) { return p - static_cast<int32_t>(bytes); }
uint32_t rd(const rc::Cpu& c, Place at) { return civ3::Bytes(c, at).at<uint32_t>(0).get(); }
void wr(rc::Cpu& c, Place at, uint32_t v) { civ3::Bytes(c, at).at<uint32_t>(0) = v; }

// A vector of elements of `Size` bytes: its count from its pointers, and
// the uninitialised copy and fill of its elements, which skip the null
// places of a failed allocation.
template <uint32_t Shift>
struct Elements {
	static constexpr uint32_t Size = 1u << Shift;
	// The elements from `a` to `b`, as the original's arithmetic shift and
	// unsigned compares take them.
	static uint32_t between(Place a, Place b) { return static_cast<uint32_t>((b - a) >> Shift); }
	static uint32_t count(const rc::Cpu&, IntVector v) {
		const Place first = place(v.first().get());
		return first ? between(first, place(v.last().get())) : 0;
	}
	static void put(rc::Cpu& c, Place to, Place from) {
		for (uint32_t k = 0; k < Size; k += 4) wr(c, step(to, k), rd(c, step(from, k)));
	}
	// [first, last) copied to `to`: the end of the copy.
	static Place copy(rc::Cpu& c, Place first, Place last, Place to) {
		for (; first != last; first = step(first, Size), to = step(to, Size))
			if (to) put(c, to, first);
		return to;
	}
	// `n` copies of `*value` at `to`: the end of the fill, or 0 for none.
	static Place fill(rc::Cpu& c, Place to, uint32_t n, Place value) {
		if (!n) return nullptr;
		for (; n; --n, to = step(to, Size))
			if (to) put(c, to, value);
		return to;
	}

	// resize(n, value): elements of `*value` added up to `n`, in new storage
	// where it has no room (twice its size, or what it needs if that is
	// more), or the vector cut to `n`. Its calls go `depth` below c.esp, under
	// a caller's frame that holds `value`.
	static void resize(rc::Cpu& c, IntVector v, uint32_t n, Place value, uint32_t depth = 0) {
		const Place first = place(v.first().get());
		const uint32_t size = count(c, v);
		if (size >= n) {
			if (first && n < size) v.last().set(element(step(first, n * Size)));
			return;
		}
		const Place last = place(v.last().get());
		const uint32_t more = n - size;
		if (between(last, place(v.end().get())) < more) {
			const uint32_t grow = first && between(first, last) > more ? between(first, last) : more;
			const int32_t capacity = static_cast<int32_t>(count(c, v) + grow);
			const Place block = civ3::direct_at<civ3::crt::operator_new>(
				c, depth, static_cast<uint32_t>(capacity < 0 ? 0 : capacity) * Size).as<uint8_t>();
			const Place at = copy(c, first, last, block);
			fill(c, at, more, value);
			copy(c, last, place(v.last().get()), step(at, more * Size));
			civ3::direct_at<civ3::crt::operator_delete>(c, depth, v.first().get());
			v.end().set(element(step(block, static_cast<uint32_t>(capacity) * Size)));
			const uint32_t kept = count(c, v);
			v.first().set(element(block));
			v.last().set(element(step(block, (kept + more) * Size)));
			return;
		}
		if (!more) return;
		fill(c, place(v.last().get()), more - between(last, place(v.last().get())), value);
		for (Place p = last; p != place(v.last().get()); p = step(p, Size)) put(c, p, value);
		v.last().set(element(step(place(v.last().get()), more * Size)));
	}

	// insert(at, n, value): `n` copies of `*value` at `at`, the elements
	// after it moved up, in new storage where it has no room (twice its
	// size, or what it needs if that is more). Its calls go `depth` below
	// c.esp, under a caller's frame that holds `value`.
	static void insert(rc::Cpu& c, IntVector v, Place at, uint32_t n, Place value, uint32_t depth = 0) {
		const Place last = place(v.last().get());
		if (n <= between(last, place(v.end().get()))) {
			if (between(at, last) < n) {
				// The elements from `at` go past the old end, into raw places.
				copy(c, at, last, step(at, n * Size));
				fill(c, place(v.last().get()), n - between(at, place(v.last().get())), value);
				for (; at != place(v.last().get()); at = step(at, Size)) put(c, at, value);
			} else if (n) {
				copy(c, back(last, n * Size), last, last);
				for (Place p = back(place(v.last().get()), n * Size), to = place(v.last().get()); p != at; p = back(p, Size)) {
					to = back(to, Size);
					put(c, to, back(p, Size));
				}
				for (const Place end = step(at, n * Size); at != end; at = step(at, Size)) put(c, at, value);
			} else {
				return;
			}
			v.last().set(element(step(place(v.last().get()), n * Size)));
			return;
		}
		const Place first = place(v.first().get());
		const uint32_t grow = first && between(first, last) > n ? between(first, last) : n;
		const int32_t capacity = static_cast<int32_t>((first ? between(first, last) : 0) + grow);
		const Place block = civ3::direct_at<civ3::crt::operator_new>(
			c, depth, static_cast<uint32_t>(capacity < 0 ? 0 : capacity) * Size).as<uint8_t>();
		const Place to = copy(c, first, at, block);
		fill(c, to, n, value);
		copy(c, at, place(v.last().get()), step(to, n * Size));
		civ3::direct_at<civ3::crt::operator_delete>(c, depth, v.first().get());
		v.end().set(element(step(block, static_cast<uint32_t>(capacity) * Size)));
		const Place old_first = place(v.first().get());
		v.first().set(element(block));
		v.last().set(element(old_first ? step(block, between(old_first, place(v.last().get())) * Size + n * Size)
		                               : step(block, n * Size)));
	}

	// erase(from, to): [to, last) moved down to `from`, the end with it.
	static void erase(rc::Cpu& c, IntVector v, Place from, Place to) {
		for (; to != place(v.last().get()); to = step(to, Size), from = step(from, Size)) put(c, from, to);
		v.last().set(element(from));
	}
};

using Ints = Elements<2>;
using Pairs = Elements<3>;

Place value_place(gaddr<const void> value) { return value.as<const uint8_t>().as<uint8_t>(); }

} // namespace

void civ3::int_vector::resize(rc::Cpu& c, IntVector v, uint32_t n, gaddr<const void> value, uint32_t depth) {
	Ints::resize(c, v, n, value_place(value), depth);
}
uint32_t civ3::int_vector::pairs_count(rc::Cpu& c, IntVector v) { return Pairs::count(c, v); }
void civ3::int_vector::pairs_insert(rc::Cpu& c, IntVector v, gaddr<int32_t> at, uint32_t n, gaddr<const void> value,
                                    uint32_t depth) {
	Pairs::insert(c, v, place(at), n, value_place(value), depth);
}
void civ3::int_vector::pairs_erase(rc::Cpu& c, IntVector v, gaddr<int32_t> from, gaddr<int32_t> to) {
	Pairs::erase(c, v, place(from), place(to));
}

uint32_t civ3::int_vector::size(rc::Cpu& c, biq::IntVector v) {
	return Ints::count(c, v);
}

CIV3_ADAPTER(int_vector_size, civ3::int_vector::size);
uint32_t civ3::int_vector::lava_size(rc::Cpu& c, biq::IntVector v) {
	return Pairs::count(c, v);
}

CIV3_ADAPTER(lava_size, civ3::int_vector::lava_size);

civ3::gaddr<int32_t> civ3::int_vector::uninitialized_copy(rc::Cpu& c, gaddr<int32_t> first, gaddr<int32_t> last,
                                                          gaddr<int32_t> to) {
	return element(Ints::copy(c, place(first), place(last), place(to)));
}

CIV3_ADAPTER(int_uninitialized_copy, civ3::int_vector::uninitialized_copy);
civ3::gaddr<int32_t> civ3::int_vector::uninitialized_fill(rc::Cpu& c, gaddr<int32_t> to, uint32_t n,
                                                          gaddr<const void> value) {
	return element(Ints::fill(c, place(to), n, value_place(value)));
}

CIV3_ADAPTER(int_uninitialized_fill, civ3::int_vector::uninitialized_fill);
civ3::gaddr<int32_t> civ3::int_vector::lava_uninitialized_copy(rc::Cpu& c, gaddr<int32_t> first, gaddr<int32_t> last,
                                                               gaddr<int32_t> to) {
	return element(Pairs::copy(c, place(first), place(last), place(to)));
}

CIV3_ADAPTER(lava_uninitialized_copy, civ3::int_vector::lava_uninitialized_copy);
civ3::gaddr<int32_t> civ3::int_vector::lava_uninitialized_fill(rc::Cpu& c, gaddr<int32_t> to, uint32_t n,
                                                               gaddr<const void> value) {
	return element(Pairs::fill(c, place(to), n, value_place(value)));
}

CIV3_ADAPTER(lava_uninitialized_fill, civ3::int_vector::lava_uninitialized_fill);

// The plain copy (std::copy), which writes every place: the end of the copy.
civ3::gaddr<int32_t> civ3::int_vector::copy(rc::Cpu& c, gaddr<int32_t> first, gaddr<int32_t> last, gaddr<int32_t> to) {
	Place from = place(first), at = place(to);
	for (; from != place(last); from = step(from, 4), at = step(at, 4)) wr(c, at, rd(c, from));
	return element(at);
}

CIV3_ADAPTER(int_copy, civ3::int_vector::copy);

// An element made at a place, unless it is null: the place.
civ3::gaddr<int32_t> civ3::int_vector::construct(rc::Cpu& c, gaddr<int32_t> at, gaddr<const void> value) {
	if (at) wr(c, place(at), rd(c, value_place(value)));
	return at;
}

CIV3_ADAPTER(int_construct, civ3::int_vector::construct);

// erase(from, to): [to, last) moved down to `from`, the end with it.
// `from`.
civ3::gaddr<int32_t> civ3::int_vector::erase(rc::Cpu& c, biq::IntVector v, gaddr<int32_t> from, gaddr<int32_t> to) {
	Ints::erase(c, v, place(from), place(to));
	return from;
}

CIV3_ADAPTER(int_vector_erase, civ3::int_vector::erase);

void civ3::int_vector::resize_entry(rc::Cpu& c, biq::IntVector v, uint32_t n, gaddr<const void> value) {
	Ints::resize(c, v, n, value_place(value));
}

CIV3_ADAPTER(int_vector_resize, civ3::int_vector::resize_entry);
void civ3::int_vector::lava_resize(rc::Cpu& c, biq::IntVector v, uint32_t n, gaddr<const void> value) {
	Pairs::resize(c, v, n, value_place(value));
}

CIV3_ADAPTER(lava_resize, civ3::int_vector::lava_resize);

// The checked subscript: the place of element `i`, after the range error
// for one past the end.
civ3::gaddr<int32_t> civ3::game::int_vector_at(rc::Cpu& c, biq::IntVector v, uint32_t i) {
	if (!v.first() || Ints::count(c, v) <= i) direct<vector_out_of_range>(c, v.ptr());
	return element(step(place(v.first().get()), i * 4));
}
CIV3_ADAPTER(int_vector_at, civ3::game::int_vector_at);


// insert(at, n, value): `n` copies of `*value` at `at`, the elements after
// it moved up, in new storage where it has no room (twice its size, or
// what it needs if that is more).
void civ3::int_vector::insert(rc::Cpu& c, biq::IntVector v, gaddr<int32_t> at, uint32_t n, gaddr<const void> value) {
	Ints::insert(c, v, place(at), n, value_place(value));
}

CIV3_ADAPTER(int_vector_insert, civ3::int_vector::insert);

// operator=: the other vector's elements, over this one's where it has as
// many or room for them, else in new storage of their count. `this`.
civ3::biq::IntVector civ3::int_vector::assign(rc::Cpu& c, biq::IntVector v, biq::IntVector other) {
	if (v == other) return v;
	const Place from = place(other.first().get());
	const uint32_t want = Ints::count(c, other);
	Place to = place(v.first().get());
	const auto set_end = [&] {
		v.last().set(other.first() ? element(step(place(v.first().get()), Ints::count(c, other) * 4)) : v.first().get());
	};
	if (want <= Ints::count(c, v)) {
		for (Place p = from; p != place(other.last().get()); p = step(p, 4), to = step(to, 4)) wr(c, to, rd(c, p));
		set_end();
		return v;
	}
	if (want <= (to ? Ints::between(to, place(v.end().get())) : 0)) {
		const Place mid = step(from, Ints::count(c, v) * 4);
		for (Place p = from; p != mid; p = step(p, 4), to = step(to, 4)) wr(c, to, rd(c, p));
		Ints::copy(c, mid, place(other.last().get()), place(v.last().get()));
		set_end();
		return v;
	}
	civ3::direct<civ3::crt::operator_delete>(c, to);
	const int32_t n = static_cast<int32_t>(Ints::count(c, other));
	const Place block = civ3::direct<civ3::crt::operator_new>(c, static_cast<uint32_t>(n < 0 ? 0 : n) * 4).as<uint8_t>();
	v.first().set(element(block));
	const Place end = Ints::copy(c, place(other.first().get()), place(other.last().get()), block);
	v.end().set(element(end));
	v.last().set(element(end));
	return v;
}

CIV3_ADAPTER(int_vector_assign, civ3::int_vector::assign);

// The unit art's lists' push (unit_art_sheets' and the others of
// civ3/game/win_main.cpp): a dword at the end of the array at +4, of +8's
// room and +0xc's count, grown first where it is full (to 20, else twice
// its room), the old array copied and given back. 0.
uint32_t civ3::int_vector::push_dword(rc::Cpu& c, DwordList list, Word value) {
	const uint32_t room = list.capacity(), count = list.count();
	if (room > count) {
		deref(c, list.array().get().plus(static_cast<int32_t>(count)).as<Word>()) = value;
		list.count() = count + 1;
		return 0;
	}
	list.capacity() = room ? room * 2 : 20;
	const Place block = direct<crt::operator_new>(c, list.capacity().get() * 4).as<uint8_t>();
	if (const Place old = list.array().get().as<uint8_t>())
		for (uint32_t k = 0; k < (count & 0x3fffffff); ++k) wr(c, step(block, 4 * k), rd(c, step(old, 4 * k)));
	deref(c, step(block, count * 4).as<Word>()) = value;
	list.count() = count + 1;
	direct<crt::operator_delete>(c, list.array().get());
	list.array().set(block.as<uint32_t>());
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
CIV3_LITERAL(out_of_range_throw_info, uint32_t[4], {0, 0x00426170u, 0, 0x0067413cu});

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
	const civ3::proxy_t<civ3::gaddr<void>> record = frame.local<civ3::gaddr<void>>(0xc);
	record.set(civ3::exception_chain_head(c).get());
	civ3::exception_chain_head(c) = record.ptr();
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
	civ3::uncaught_throw_at(c, depth, thrown, error.ptr(), out_of_range_throw_info.ptr(),
		str_invalid_vector_subscript.get());
	std::terminate();
}

} // namespace

uint32_t civ3::game::vector_out_of_range(rc::Cpu& c, gaddr<const void>) { throw_out_of_range(c, DiagnosticSite::vector_subscript_throw); }
CIV3_ADAPTER(vector_out_of_range, civ3::game::vector_out_of_range);
uint32_t civ3::game::lava_out_of_range(rc::Cpu& c, gaddr<const void>) { throw_out_of_range(c, DiagnosticSite::lava_subscript_throw); }
CIV3_ADAPTER(lava_out_of_range, civ3::game::lava_out_of_range);
uint32_t civ3::game::unit_rows_out_of_range(rc::Cpu& c, gaddr<const void>) { throw_out_of_range(c, DiagnosticSite::unit_row_subscript_throw); }
CIV3_ADAPTER(unit_rows_out_of_range, civ3::game::unit_rows_out_of_range);
