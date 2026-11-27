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
// (vptr), none named for a vtable, and none inside a structure in place.
// RPLE and CNSL have file-specific readers and writers for their address slots.
//
// The save schema stores the file offset and width separately from the
// native offset. A prefix can end partway through a scalar in an older save.
#pragma once

#include "civ3/guest/bytes.h"
#include "civ3/guest/virtual.h"
#include "civ3/guest/override.h"
#include "civ3/guest/view.h"

#include <algorithm>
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
	uint32_t native_first, native_last, last_size;
	uint32_t first, last;

	// The record's bytes after its header.
	constexpr uint32_t size() const { return last - first + last_size; }
};

namespace detail {

// What a saved range may not hold, as the compile errors name them.
void saved_range_holds_a_pointer();
void saved_range_holds_a_vtable_word();
void saved_range_is_empty_or_reversed();
void saved_range_runs_past_its_layout();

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

template <class V> constexpr void check_saved(uint32_t begin, uint32_t end);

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

// Check every named field that intersects the stored block.
template <class V> constexpr void check_saved(uint32_t begin, uint32_t end) {
	if (end > sizeof(typename V::Layout)) saved_range_runs_past_its_layout();
	V::for_each_layout_field([&]<class T>(std::type_identity<T>, std::string_view name, uint32_t at) {
		const uint32_t field_end = at + static_cast<uint32_t>(sizeof(T));
		if (field_end <= begin || at >= end) return;
		if (name.ends_with("vtable")) saved_range_holds_a_vtable_word();
		check_saved_bytes<T>(begin > at ? begin - at : 0, (end < field_end ? end : field_end) - at);
	});
}

} // namespace detail

template <class V> consteval uint32_t saved_offset(uint32_t native) {
	uint32_t file = UINT32_MAX;
	V::for_each_save_field([&](auto, uint32_t member, uint32_t offset, uint32_t size) {
		if (native >= member && native - member < size) file = offset + (native - member);
	});
	if (file == UINT32_MAX) detail::saved_range_runs_past_its_layout();
	return file;
}

// The saved range of a V from its field at offset `first` to the end of the
// `last_size` bytes at `last` (CIV3_SAVED gives them by the fields' names).
template <class V>
consteval SavedRange<V> saved(uint32_t first, uint32_t last, uint32_t last_size) {
	if (!last_size || first > last) detail::saved_range_is_empty_or_reversed();
	detail::check_saved<V>(first, last + last_size);
	return {first, last, last_size, saved_offset<V>(first), saved_offset<V>(last)};
}

} // namespace civ3

// Each record names its fields' offsets and widths in the original file.
// The native offset is computed from the member. Embedded fixed-layout
// records are visited recursively so their alignment gaps are never copied.
#define CIV3_SAVE_FIELDS(...)                                                        \
	template <class F> static constexpr void for_each_save_field(F&& f) {             \
		CIV3_FOR_EACH(CIV3_VISIT_SAVE_FIELD, __VA_ARGS__)                              \
	}
#define CIV3_VISIT_SAVE_FIELD(spec) CIV3_VISIT_SAVE_MEMBER spec
#define CIV3_VISIT_SAVE_MEMBER(member, at, width)                                     \
	static_assert(sizeof(Layout::member) == (width));                                 \
	f(std::type_identity<decltype(Layout::member)>{},                                 \
	  static_cast<uint32_t>(offsetof(Layout, member)), uint32_t{at}, uint32_t{width});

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
// Original DataIOLayout.last_error = 0x04.
// Original DataIOLayout.fourcc = 0x08.
// Original DataIOLayout.size = 0x0c.
// Original DataIOLayout.reserved = 0x10.
// Original DataIOLayout.block_begin = 0x14.
// Original DataIOLayout.block_end = 0x18.
// Original DataIOLayout size = 0x1c.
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
		direct_at<engine::dataio_set_block>(c, depth, *this, (range + r.native_first).ptr(), (range + r.native_last).ptr(), r.last_size);
		size() = static_cast<int32_t>(r.size());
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

namespace detail {

// A transfer visits the overlapping parts of declared fields in file order.
// An array of embedded objects has the same unnamed gaps as each element.
template <class V, class Transfer>
void visit_saved_fields(const V& object, uint32_t first, uint32_t end, const Bytes& payload, Transfer transfer);

template <class T, class Transfer>
void visit_saved_field(const Bytes& field, uint32_t first, uint32_t end, const Bytes& payload, Transfer transfer) {
	if constexpr (std::is_array_v<T> && saved_kind<std::remove_all_extents_t<T>>::embedded) {
		using E = std::remove_extent_t<T>;
		constexpr uint32_t stride = sizeof(E);
		for (uint32_t i = first / stride; i * stride < end; ++i) {
			const uint32_t at = i * stride;
			const uint32_t begin = std::max(at, first);
			visit_saved_field<E>(field + at, begin - at, std::min(end - at, stride), payload + (begin - first), transfer);
		}
	} else if constexpr (saved_kind<T>::embedded) {
		using V = typename saved_kind<T>::view;
		visit_saved_fields(cast<V>(field), first, end, payload, transfer);
	} else {
		transfer(field + first, payload, end - first);
	}
}

template <class V, class Transfer>
void visit_saved_fields(const V& object, uint32_t first, uint32_t end, const Bytes& payload, Transfer transfer) {
	const auto visit = [&]<class T>(std::type_identity<T>, uint32_t member, uint32_t at, uint32_t width) {
		const uint32_t begin = std::max(first, at);
		const uint32_t stop = std::min(end, at + width);
		if (begin < stop)
			visit_saved_field<T>(bytes_of(object) + member, begin - at, stop - at, payload + (begin - first), transfer);
	};
	if constexpr (requires { V::for_each_save_field(visit); }) {
		V::for_each_save_field(visit);
	} else {
		V::for_each_layout_field([&]<class T>(std::type_identity<T> type, std::string_view, uint32_t at) {
			visit(type, at, at, sizeof(T));
		});
	}
}

} // namespace detail

// UNIT and LEAD saves before their single-block formats carry additional
// headerless ranges after the record. Only their declared fields are read.
template <class V> void copy_saved(rc::Cpu& c, const V& object, const SavedRange<V>& r, gaddr<void> from, uint32_t n) {
	detail::visit_saved_fields(object, r.first, r.first + n, Bytes(c, from),
		[](Bytes field, Bytes payload, uint32_t count) { field.copy(payload, count); });
}

} // namespace civ3
