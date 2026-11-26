// The serialisation base class: the game calls
// it DataIO in its error messages. Every object that a saved game or a
// scenario's record holds derives from it: the game, the scenario, the
// dates, units and cities. It works on one block of the object's fields at a
// time, which set_block picks: its vtable writes the block as one record,
// `fourcc, size, bytes`, and reads it back.
//
// The blocks are saved ranges (SavedRange, below): each names the view's
// fields it starts and ends at, and its bytes are those fields and the ones
// between them, in the layout's order, with the gaps between fields that the
// layout leaves as padding. A record holds them as the original's 32-bit
// layout has them, little-endian, so a saved range is checked at compile
// time to hold no pointer and no vtable word, whose value would not mean the
// same in another process: no field typed as a pointer (gaddr) or a vfptr
// (vptr), none named for a vtable, and none inside a structure in place. Two of the original's
// ranges do hold addresses, in a field typed as an integer (RPLE's) and in an
// object in place (CNSL's); each names that field (CIV3_SAVED_ADDRESSES) and
// says at its range what the record holds there and what reads it back.
//
// Here, in guest memory, the layout is the original's, so DataIO's write and
// read copy a range's bytes as they lie from its first field on, which are
// those fields and gaps in order; a backing with another layout writes and
// reads them field by field instead (#443).
#pragma once

#include "civ3/guest/bytes.h"
#include "civ3/guest/virtual.h"
#include "civ3/guest/override.h"
#include "civ3/guest/view.h"

#include <string_view>
#include <type_traits>

namespace civ3 {
struct DataIO;
namespace engine {
uint32_t dataio_set_block(rc::Cpu& c, DataIO io, gaddr<void> begin, gaddr<void> last, uint32_t last_size);
}
}
CIV3_NATIVE(thiscall, civ3::engine::dataio_set_block, dataio_set_block);

namespace civ3 {

// The bytes of an object that one of its records holds: from the field at
// `first` to the end of the `last_size` bytes at `last`, by their offsets in
// the layout of V, the object's view, as set_block takes them. Made only by
// saved<V>, which checks the range against the view's fields.
template <class V> struct SavedRange {
	uint32_t first, last, last_size;

	// The record's bytes after its header.
	constexpr uint32_t size() const { return last - first + last_size; }
};

namespace detail {

// What a saved range may not hold, as the compile errors name them.
void saved_range_holds_a_pointer();
void saved_range_holds_a_vtable_word();
void saved_range_is_empty_or_reversed();
void saved_range_runs_past_its_layout();
void saved_range_names_no_field_of_its_own_for_addresses();

template <class T> struct saved_kind {
	static constexpr bool pointer = false, embedded = false;
};
template <class V> struct saved_kind<gaddr<V>> {
	static constexpr bool pointer = true, embedded = false;
};
template <class V> struct saved_kind<embed<V>> {
	static constexpr bool pointer = false, embedded = true;
	using view = V;
};

template <class V> constexpr void check_saved(uint32_t begin, uint32_t end, std::string_view addresses = {});

// The bytes [from, to) of a field of layout type T: an integer, an enum, a
// float or a double, a structure in place (checked by its own fields) or an
// array of them, never a pointer.
template <class T> constexpr void check_saved_bytes(uint32_t from, uint32_t to) {
	if constexpr (std::is_array_v<T>) {
		using E = std::remove_extent_t<T>;
		constexpr uint32_t size = sizeof(E);
		for (uint32_t k = from / size; k * size < to; ++k) {
			const uint32_t at = k * size;
			check_saved_bytes<E>(from > at ? from - at : 0, (to < at + size ? to : at + size) - at);
		}
	} else if constexpr (saved_kind<T>::pointer) {
		saved_range_holds_a_pointer();
	} else if constexpr (std::is_same_v<T, vptr>) {
		saved_range_holds_a_vtable_word();
	} else if constexpr (saved_kind<T>::embedded) {
		check_saved<typename saved_kind<T>::view>(from, to);
	}
}

// The bytes [begin, end) of a V: each view field they reach but `addresses`,
// which must be one of them where it is named. Bytes that no field covers
// are the layout's padding, saved as they are.
template <class V> constexpr void check_saved(uint32_t begin, uint32_t end, std::string_view addresses) {
	if (end > sizeof(typename V::Layout)) saved_range_runs_past_its_layout();
	bool named = addresses.empty();
	V::for_each_layout_field([&]<class T>(std::type_identity<T>, std::string_view name, uint32_t at) {
		const uint32_t field_end = at + static_cast<uint32_t>(sizeof(T));
		if (field_end <= begin || at >= end) return;
		if (name == addresses) {
			named = true;
			return;
		}
		if (name.ends_with("vtable")) saved_range_holds_a_vtable_word();
		check_saved_bytes<T>(begin > at ? begin - at : 0, (end < field_end ? end : field_end) - at);
	});
	if (!named) saved_range_names_no_field_of_its_own_for_addresses();
}

} // namespace detail

// The saved range of a V from its field at offset `first` to the end of the
// `last_size` bytes at `last` (CIV3_SAVED gives them by the fields' names),
// with `addresses` the name of its one field that holds addresses, if any.
template <class V>
consteval SavedRange<V> saved(uint32_t first, uint32_t last, uint32_t last_size, std::string_view addresses = {}) {
	if (!last_size || first > last) detail::saved_range_is_empty_or_reversed();
	detail::check_saved<V>(first, last + last_size, addresses);
	return {first, last, last_size};
}

} // namespace civ3

// The saved range of view V's fields from `first` to `last`, all of it; with
// CIV3_SAVED_TO, to the end of `last_size` bytes at the field `last`, which
// is the original's block where it saves part of a field or runs past it.
// `last` can name an element (`yields[9]`).
#define CIV3_SAVED(V, first, last)                                                                      \
	::civ3::saved<V>(static_cast<uint32_t>(offsetof(V::Layout, first)),                                \
	                 static_cast<uint32_t>(offsetof(V::Layout, last)), static_cast<uint32_t>(sizeof(V::Layout::last)))
#define CIV3_SAVED_TO(V, first, last, last_size)                                                        \
	::civ3::saved<V>(static_cast<uint32_t>(offsetof(V::Layout, first)),                                \
	                 static_cast<uint32_t>(offsetof(V::Layout, last)), static_cast<uint32_t>(last_size))
// CIV3_SAVED_TO of a range whose field `addresses` holds addresses or a
// vtable word, which the original saves as their 32-bit values.
#define CIV3_SAVED_ADDRESSES(V, first, last, last_size, addresses)                                     \
	::civ3::saved<V>(static_cast<uint32_t>(offsetof(V::Layout, first)),                                \
	                 static_cast<uint32_t>(offsetof(V::Layout, last)), static_cast<uint32_t>(last_size), #addresses)

namespace civ3 {

struct DataIOLayout {
	vptr vtable;                       // 0x00
	int32_t last_error;                // 0x04, DataIO::Error; the constructor leaves it
	uint32_t fourcc;                   // 0x08, the record's
	int32_t size;                      // 0x0c, the block's bytes, without fourcc and size
	int32_t reserved;                  // 0x10, zeroed by the constructor; no function of the base uses it
	gaddr<uint8_t> block_begin;        // 0x14, the block's first field
	gaddr<uint8_t> block_end;          // 0x18, its last field (not past it)
};
static_assert(offsetof(DataIOLayout, last_error) == 0x04);
static_assert(offsetof(DataIOLayout, fourcc) == 0x08);
static_assert(offsetof(DataIOLayout, size) == 0x0c);
static_assert(offsetof(DataIOLayout, reserved) == 0x10);
static_assert(offsetof(DataIOLayout, block_begin) == 0x14);
static_assert(offsetof(DataIOLayout, block_end) == 0x18);
static_assert(sizeof(DataIOLayout) == 0x1c);

struct DataIO : View<DataIO, DataIOLayout> {
	using View::View;
	CIV3_FIELDS(vtable, last_error, fourcc, size, reserved, block_begin, block_end)

	// What last_error says went wrong, as the "DataIO Error" message box
	// names it.
	enum Error : int32_t { past_end = 2, out_of_sync = 3, system = 4 };

	// The vtable's slots. The methods return the bytes they wrote or read,
	// and 0 if they failed.
	enum Slot : uint32_t {
		scalar_deleting_destructor = 0x00,
		serialize = 0x04, // (write, bytes): write ? write(bytes) : read(bytes)
		write_slot = 0x08,     // (bytes)
		read_slot = 0x0c,      // (bytes)
		record_size_slot = 0x10,
	};

	// The bytes of a record's FOURCC and size, before its block's.
	static constexpr int32_t header = 8;
	// MMIO_TOUPPER, which the FOURCCs are made with.
	static constexpr uint32_t mmio_toupper = 0x10;

	// set_block(first, last, last_size): the block of the saved range `r` of
	// `object`, which the DataIO is part of (or the DataIO's call from
	// `depth` below the caller's entry).
	template <class V> void set_block(rc::Cpu& c, const V& object, const SavedRange<V>& r) const {
		set_block_at(c, 0, object, r);
	}
	template <class V> void set_block_at(rc::Cpu& c, uint32_t depth, const V& object, const SavedRange<V>& r) const {
		const Bytes range = civ3::bytes_of(object);
		direct_at<engine::dataio_set_block>(c, depth, *this, (range + r.first).ptr(), (range + r.last).ptr(), r.last_size);
	}
	// The block of `count` values of `width` bytes each in a local of the
	// caller's frame at `local`, which the original saves and loads through
	// it: a record of those values, little-endian (from `depth` below the
	// caller's entry).
	void set_local_block_at(rc::Cpu& c, uint32_t depth, gaddr<void> local, uint32_t count, uint32_t width) const {
		const Bytes start(c, local);
		direct_at<engine::dataio_set_block>(c, depth, *this, local, (start + (count - 1) * width).ptr(), width);
	}

	CIV3_VIRTUAL(serialize_record, serialize, uint32_t(bool, gaddr<void>))
	// Writes the object's record at `bytes`, or reads it from there.
	uint32_t serialize_at(rc::Cpu& c, bool to_bytes, gaddr<void> bytes) const {
		return serialize_record(c, to_bytes, bytes);
	}
	CIV3_VIRTUAL(read, read_slot, uint32_t(gaddr<void>))
	CIV3_VIRTUAL(record_size, record_size_slot, uint32_t())
	CIV3_VIRTUAL(write, write_slot, uint32_t(gaddr<void>))
};

// The bytes of the saved range `r` of `object` read from `from`, without a
// header: the first `n` of them, which the original copies by the size of
// the block it has just set to `r`, as the oldest saves hold some ranges
// after a record.
template <class V> void copy_saved(rc::Cpu& c, const V& object, const SavedRange<V>& r, gaddr<void> from, uint32_t n) {
	(civ3::bytes_of(object) + r.first).copy_forward(c, Bytes(c, from), n);
}

} // namespace civ3
