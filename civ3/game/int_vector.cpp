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
uint32_t rd(Place at) { return civ3::Bytes(at).at<uint32_t>(0).get(); }
void wr(Place at, uint32_t v) { civ3::Bytes(at).at<uint32_t>(0) = v; }

// A vector of elements of `Size` bytes: its count from its pointers, and
// the uninitialised copy and fill of its elements, which skip the null
// places of a failed allocation.
template <uint32_t Shift>
struct Elements {
	static constexpr uint32_t Size = 1u << Shift;
	// The elements from `a` to `b`, as the original's arithmetic shift and
	// unsigned compares take them.
	static uint32_t between(Place a, Place b) { return static_cast<uint32_t>((b - a) >> Shift); }
	static uint32_t count(IntVector v) {
		const Place first = place(v.first().get());
		return first ? between(first, place(v.last().get())) : 0;
	}
	static void put(Place to, Place from) {
		for (uint32_t k = 0; k < Size; k += 4) wr(step(to, k), rd(step(from, k)));
	}
	// [first, last) copied to `to`: the end of the copy.
	static Place copy(Place first, Place last, Place to) {
		for (; first != last; first = step(first, Size), to = step(to, Size))
			if (to) put(to, first);
		return to;
	}
	// `n` copies of `*value` at `to`: the end of the fill, or 0 for none.
	static Place fill(Place to, uint32_t n, Place value) {
		if (!n) return nullptr;
		for (; n; --n, to = step(to, Size))
			if (to) put(to, value);
		return to;
	}

	// resize(n, value): elements of `*value` added up to `n`, in new storage
	// where it has no room (twice its size, or what it needs if that is
	// more), or the vector cut to `n`. Its calls go `depth` below c.esp, under
	// a caller's frame that holds `value`.
	static void resize(IntVector v, uint32_t n, Place value) {
		const Place first = place(v.first().get());
		const uint32_t size = count(v);
		if (size >= n) {
			if (first && n < size) v.last().set(element(step(first, n * Size)));
			return;
		}
		const Place last = place(v.last().get());
		const uint32_t more = n - size;
		if (between(last, place(v.end().get())) < more) {
			const uint32_t grow = first && between(first, last) > more ? between(first, last) : more;
			const int32_t capacity = static_cast<int32_t>(count(v) + grow);
			const Place block = civ3::crt::operator_new(static_cast<uint32_t>(capacity < 0 ? 0 : capacity) * Size).as<uint8_t>();
			const Place at = copy(first, last, block);
			fill(at, more, value);
			copy(last, place(v.last().get()), step(at, more * Size));
			civ3::crt::operator_delete(v.first().get());
			v.end().set(element(step(block, static_cast<uint32_t>(capacity) * Size)));
			const uint32_t kept = count(v);
			v.first().set(element(block));
			v.last().set(element(step(block, (kept + more) * Size)));
			return;
		}
		if (!more) return;
		fill(place(v.last().get()), more - between(last, place(v.last().get())), value);
		for (Place p = last; p != place(v.last().get()); p = step(p, Size)) put(p, value);
		v.last().set(element(step(place(v.last().get()), more * Size)));
	}

	// insert(at, n, value): `n` copies of `*value` at `at`, the elements
	// after it moved up, in new storage where it has no room (twice its
	// size, or what it needs if that is more). Its calls go `depth` below
	// c.esp, under a caller's frame that holds `value`.
	static void insert(IntVector v, Place at, uint32_t n, Place value) {
		const Place last = place(v.last().get());
		if (n <= between(last, place(v.end().get()))) {
			if (between(at, last) < n) {
				// The elements from `at` go past the old end, into raw places.
				copy(at, last, step(at, n * Size));
				fill(place(v.last().get()), n - between(at, place(v.last().get())), value);
				for (; at != place(v.last().get()); at = step(at, Size)) put(at, value);
			} else if (n) {
				copy(back(last, n * Size), last, last);
				for (Place p = back(place(v.last().get()), n * Size), to = place(v.last().get()); p != at; p = back(p, Size)) {
					to = back(to, Size);
					put(to, back(p, Size));
				}
				for (const Place end = step(at, n * Size); at != end; at = step(at, Size)) put(at, value);
			} else {
				return;
			}
			v.last().set(element(step(place(v.last().get()), n * Size)));
			return;
		}
		const Place first = place(v.first().get());
		const uint32_t grow = first && between(first, last) > n ? between(first, last) : n;
		const int32_t capacity = static_cast<int32_t>((first ? between(first, last) : 0) + grow);
		const Place block = civ3::crt::operator_new(static_cast<uint32_t>(capacity < 0 ? 0 : capacity) * Size).as<uint8_t>();
		const Place to = copy(first, at, block);
		fill(to, n, value);
		copy(at, place(v.last().get()), step(to, n * Size));
		civ3::crt::operator_delete(v.first().get());
		v.end().set(element(step(block, static_cast<uint32_t>(capacity) * Size)));
		const Place old_first = place(v.first().get());
		v.first().set(element(block));
		v.last().set(element(old_first ? step(block, between(old_first, place(v.last().get())) * Size + n * Size)
		                               : step(block, n * Size)));
	}

	// erase(from, to): [to, last) moved down to `from`, the end with it.
	static void erase(IntVector v, Place from, Place to) {
		for (; to != place(v.last().get()); to = step(to, Size), from = step(from, Size)) put(from, to);
		v.last().set(element(from));
	}
};

using Ints = Elements<2>;
using Pairs = Elements<3>;

Place value_place(gaddr<const void> value) { return value.as<const uint8_t>().as<uint8_t>(); }

} // namespace

void civ3::int_vector::resize(IntVector v, uint32_t n, gaddr<const void> value) {
	Ints::resize(v, n, value_place(value));
}
uint32_t civ3::int_vector::pairs_count(IntVector v) { return Pairs::count(v); }
void civ3::int_vector::pairs_insert(IntVector v, gaddr<int32_t> at, uint32_t n, gaddr<const void> value) {
	Pairs::insert(v, place(at), n, value_place(value));
}
void civ3::int_vector::pairs_erase(IntVector v, gaddr<int32_t> from, gaddr<int32_t> to) {
	Pairs::erase(v, place(from), place(to));
}

uint32_t civ3::int_vector::size(biq::IntVector v) {
	return Ints::count(v);
}

uint32_t civ3::int_vector::lava_size(biq::IntVector v) {
	return Pairs::count(v);
}

civ3::gaddr<int32_t> civ3::int_vector::uninitialized_copy(gaddr<int32_t> first, gaddr<int32_t> last, gaddr<int32_t> to) {
	return element(Ints::copy(place(first), place(last), place(to)));
}

civ3::gaddr<int32_t> civ3::int_vector::uninitialized_fill(gaddr<int32_t> to, uint32_t n, gaddr<const void> value) {
	return element(Ints::fill(place(to), n, value_place(value)));
}

civ3::gaddr<int32_t> civ3::int_vector::lava_uninitialized_copy(gaddr<int32_t> first, gaddr<int32_t> last, gaddr<int32_t> to) {
	return element(Pairs::copy(place(first), place(last), place(to)));
}

civ3::gaddr<int32_t> civ3::int_vector::lava_uninitialized_fill(gaddr<int32_t> to, uint32_t n, gaddr<const void> value) {
	return element(Pairs::fill(place(to), n, value_place(value)));
}

// The plain copy (std::copy), which writes every place: the end of the copy.
civ3::gaddr<int32_t> civ3::int_vector::copy(gaddr<int32_t> first, gaddr<int32_t> last, gaddr<int32_t> to) {
	Place from = place(first), at = place(to);
	for (; from != place(last); from = step(from, 4), at = step(at, 4)) wr(at, rd(from));
	return element(at);
}

// An element made at a place, unless it is null: the place.
civ3::gaddr<int32_t> civ3::int_vector::construct(gaddr<int32_t> at, gaddr<const void> value) {
	if (at) wr(place(at), rd(value_place(value)));
	return at;
}

// erase(from, to): [to, last) moved down to `from`, the end with it.
// `from`.
civ3::gaddr<int32_t> civ3::int_vector::erase(biq::IntVector v, gaddr<int32_t> from, gaddr<int32_t> to) {
	Ints::erase(v, place(from), place(to));
	return from;
}

void civ3::int_vector::resize_entry(biq::IntVector v, uint32_t n, gaddr<const void> value) {
	Ints::resize(v, n, value_place(value));
}

void civ3::int_vector::lava_resize(biq::IntVector v, uint32_t n, gaddr<const void> value) {
	Pairs::resize(v, n, value_place(value));
}

// The checked subscript: the place of element `i`, after the range error
// for one past the end.
civ3::gaddr<int32_t> civ3::game::int_vector_at(biq::IntVector v, uint32_t i) {
	if (!v.first() || Ints::count(v) <= i) vector_out_of_range(v.ptr());
	return element(step(place(v.first().get()), i * 4));
}
// insert(at, n, value): `n` copies of `*value` at `at`, the elements after
// it moved up, in new storage where it has no room (twice its size, or
// what it needs if that is more).
void civ3::int_vector::insert(biq::IntVector v, gaddr<int32_t> at, uint32_t n, gaddr<const void> value) {
	Ints::insert(v, place(at), n, value_place(value));
}

// operator=: the other vector's elements, over this one's where it has as
// many or room for them, else in new storage of their count. `this`.
civ3::biq::IntVector civ3::int_vector::assign(biq::IntVector v, biq::IntVector other) {
	if (v == other) return v;
	const Place from = place(other.first().get());
	const uint32_t want = Ints::count(other);
	Place to = place(v.first().get());
	const auto set_end = [&] {
		v.last().set(other.first() ? element(step(place(v.first().get()), Ints::count(other) * 4)) : v.first().get());
	};
	if (want <= Ints::count(v)) {
		for (Place p = from; p != place(other.last().get()); p = step(p, 4), to = step(to, 4)) wr(to, rd(p));
		set_end();
		return v;
	}
	if (want <= (to ? Ints::between(to, place(v.end().get())) : 0)) {
		const Place mid = step(from, Ints::count(v) * 4);
		for (Place p = from; p != mid; p = step(p, 4), to = step(to, 4)) wr(to, rd(p));
		Ints::copy(mid, place(other.last().get()), place(v.last().get()));
		set_end();
		return v;
	}
	civ3::crt::operator_delete(to);
	const int32_t n = static_cast<int32_t>(Ints::count(other));
	const Place block = civ3::crt::operator_new(static_cast<uint32_t>(n < 0 ? 0 : n) * 4).as<uint8_t>();
	v.first().set(element(block));
	const Place end = Ints::copy(place(other.first().get()), place(other.last().get()), block);
	v.end().set(element(end));
	v.last().set(element(end));
	return v;
}

// The unit art's lists' push (unit_art_sheets' and the others of
// civ3/game/win_main.cpp): a dword at the end of the array at +4, of +8's
// room and +0xc's count, grown first where it is full (to 20, else twice
// its room), the old array copied and given back. 0.
uint32_t civ3::int_vector::push_dword(DwordList list, Word value) {
	const uint32_t room = list.capacity(), count = list.count();
	if (room <= count) {
		const uint32_t capacity = room ? room * 2 : 20;
		const gaddr<Word> block = crt::operator_new(capacity * sizeof(Word)).as<Word>();
		if (list.array()) Bytes(block).copy(Bytes(list.array()), size_t{count} * sizeof(Word));
		crt::operator_delete(list.array().get());
		list.array() = block;
		list.capacity() = capacity;
	}
	list.array()[count] = value;
	list.count() = count + 1;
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
CIV3_STRING(str_invalid_vector_subscript, "invalid vector<T> subscript");
CIV3_LITERAL(out_of_range_throw_info, uint32_t[4], {0, 0x00426170u, 0, 0x0067413cu});

struct VectorRangeErrorLayout {
	civ3::vptr vtable;
	uint8_t exception_base[8];
	civ3::embed<civ3::CxxString> message;
};
// Original VectorRangeErrorLayout.message = 0xc.
struct VectorRangeError : civ3::View<VectorRangeError, VectorRangeErrorLayout> {
	using View::View;
	CIV3_FIELDS(vtable, message)
};

[[noreturn]] void throw_out_of_range(civ3::DiagnosticSite thrown) {

	civ3::storage_t<civ3::CxxString> text_storage{};
	const civ3::CxxString text = civ3::local_view<civ3::CxxString>(text_storage);
	civ3::storage_t<VectorRangeError> error_storage{};
	const VectorRangeError error = civ3::local_view<VectorRangeError>(error_storage);
	const civ3::CxxString message = error.message();
	constexpr uint32_t size = sizeof("invalid vector<T> subscript") - 1;
	text.allocator() = 0;
	text.text() = nullptr;
	text.size() = 0;
	text.capacity() = 0;
	if (civ3::cxx_string::grow(text, size, 1u) & 0xff) {
		const civ3::Bytes dst(text.text());
		dst.copy(civ3::Bytes(str_invalid_vector_subscript.ptr()), size);
		text.size() = size;
		dst.at<uint8_t>(size) = 0;
	}
	message.allocator() = text.allocator().get();
	civ3::cxx_string::tidy(message, 0u);
	civ3::cxx_string::assign(message, text, 0u, 0xffffffffu);
	error.vtable() = CIV3_VTABLE(out_of_range_vtable);
	civ3::uncaught_throw_at(thrown, "std::out_of_range",
		str_invalid_vector_subscript.get());
}

} // namespace

uint32_t civ3::game::vector_out_of_range(gaddr<const void>) { throw_out_of_range(DiagnosticSite::vector_subscript_throw); }
uint32_t civ3::game::lava_out_of_range(gaddr<const void>) { throw_out_of_range(DiagnosticSite::lava_subscript_throw); }
uint32_t civ3::game::unit_rows_out_of_range(gaddr<const void>) { throw_out_of_range(DiagnosticSite::unit_row_subscript_throw); }
