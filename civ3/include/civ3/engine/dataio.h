#pragma once

#include "civ3/raw.h"
#include "civ3/exe_names.h"
#include "civ3/classes.h"
#include <algorithm>
#include <cstring>
#include <string_view>
#include <type_traits>
#include "civ3/by_value.h"
#include <optional>

// Serialization base class (DataIO) for save and scenario records (`fourcc, size, bytes`).
// SavedRange enforces at compile time that serialized blocks contain no pointers or vtables;
// file offsets and widths are tracked independently from native struct offsets.
namespace civ3 {

struct GameState;
struct DataIO;
namespace engine {
}
}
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
template <class T> struct saved_kind<T*> {
	static constexpr bool pointer = true, embedded = false;
};
template <plain_class T> struct saved_kind<T> {
	static constexpr bool pointer = false, embedded = true;
	using view = T;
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
	} else if constexpr (std::is_same_v<T, Vtable>) {
		saved_range_holds_a_vtable_word();
	} else if constexpr (saved_kind<T>::embedded) {
		check_saved<typename saved_kind<T>::view>(from, to);
	}
}

// Check every named field that intersects the stored block.
template <class V> constexpr void check_saved(uint32_t begin, uint32_t end) {
	if (end > sizeof(V)) saved_range_runs_past_its_layout();
	V::template for_each_layout_field<V>([&]<class T>(std::type_identity<T>, std::string_view name, uint32_t at) {
		const uint32_t field_end = at + static_cast<uint32_t>(sizeof(T));
		if (field_end <= begin || at >= end) return;
		if (name.ends_with("vtable")) saved_range_holds_a_vtable_word();
		check_saved_bytes<T>(begin > at ? begin - at : 0, (end < field_end ? end : field_end) - at);
	});
}

} // namespace detail

template <class V> consteval uint32_t saved_offset(uint32_t native) {
	uint32_t file = UINT32_MAX;
	V::template for_each_save_field<V>([&](auto, uint32_t member, uint32_t offset, uint32_t size) {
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
	template <class Self, class F> static constexpr void for_each_save_field(F&& f) { \
		CIV3_FOR_EACH(CIV3_VISIT_SAVE_FIELD, __VA_ARGS__)                              \
	}
#define CIV3_VISIT_SAVE_FIELD(spec) CIV3_VISIT_SAVE_MEMBER spec
#define CIV3_VISIT_SAVE_MEMBER(member, at, width)                                     \
	static_assert(sizeof(Self::member) == (width));                                   \
	f(std::type_identity<decltype(Self::member)>{},                                   \
	  static_cast<uint32_t>(offsetof(Self, member)), uint32_t{at}, uint32_t{width});

// The saved range of view V's fields from `first` to `last`, all of it; with
// CIV3_SAVED_TO, to the end of `last_size` bytes at the field `last`, which
// is the original's block where it saves part of a field or runs past it.
// `last` can name an element (`yields[9]`).
#define CIV3_SAVED(V, first, last)                                                                      \
	::civ3::saved<V>(static_cast<uint32_t>(offsetof(V, first)),                     \
	                 static_cast<uint32_t>(offsetof(V, last)),                      \
	                 static_cast<uint32_t>(sizeof(V::last)))
#define CIV3_SAVED_TO(V, first, last, last_size)                                                        \
	::civ3::saved<V>(static_cast<uint32_t>(offsetof(V, first)),                     \
	                 static_cast<uint32_t>(offsetof(V, last)), static_cast<uint32_t>(last_size))

namespace civ3 {

// The header of each record in a saved game or a scenario, before its block.
struct RecordHeader {
	uint32_t fourcc;                   // 0x0
	int32_t size;                      // 0x4, the block's bytes after the header
};
static_assert(sizeof(RecordHeader) == 8);

struct DataIO {
	// The constructor: no block, and the FOURCC "XXXX", which
	// the derived classes' constructors replace. It leaves last_error alone.
	DataIO();
	// The destructor only puts the base's vtable back. Virtual, so that a
	// deleting destructor inherited from a base ends the whole object.
	virtual ~DataIO();

	// The original's vtable of the object's class, its identity.
	virtual Vtable dataio_class() const;
	Vtable vtable() const { return dataio_class(); }
	// Slot 0, the scalar deleting destructor: the class's destructor, and
	// with `flags` bit 0 the free.
	virtual DataIO* delete_this(uint32_t flags);
	// Writes the object's record at `bytes` (`write`'s low byte not 0), or
	// reads it from there.
	virtual uint32_t serialize_record(GameState&, bool write, void* bytes);
	virtual uint32_t write(GameState&, void* bytes);
	virtual uint32_t read(GameState&, void* bytes);
	// The record's size with its header: pure in the base.
	virtual uint32_t record_size(GameState&);

	int32_t last_error;                // 0x04, DataIO::Error; the constructor leaves it
	uint32_t fourcc;                   // 0x08, the record's
	int32_t size;                      // 0x0c, the block's bytes, without fourcc and size
	int32_t reserved;                  // 0x10, zeroed by the constructor; no function of the base uses it
	uint8_t* block_begin;        // 0x14, the block's first field
	uint8_t* block_end;          // 0x18, its last field (not past it)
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
	static constexpr int32_t header = sizeof(RecordHeader);
	// MMIO_TOUPPER, which the FOURCCs are made with.
	static constexpr uint32_t mmio_toupper = 0x10;

	template <class V> void set_block(const std::type_identity_t<V>* object, const SavedRange<V>& r) {
		uint8_t* const range = reinterpret_cast<uint8_t*>(const_cast<V*>(object));
		this->DataIO::set_block(range + static_cast<int32_t>(r.native_first), range + static_cast<int32_t>(r.native_last), r.last_size);
		size = static_cast<int32_t>(r.size());
	}
	uint32_t serialize_at(GameState& rules_state, bool to_bytes, void* bytes) { return serialize_record(rules_state, to_bytes, bytes); }

	uint32_t set_block(void* begin, void* last, uint32_t last_size);
	std::optional<uint32_t> payload_size(const uint8_t* record);
	DataIO* assign(DataIO* other);
	uint32_t fail(uint32_t has_code, uint32_t code);
	uint32_t block_record_size();
	uint32_t block_size();

	// The scalar deleting destructor of the classes whose slot 0 is no more
	// than their destructor and, for `flags` bit 0, the free (the original's
	// linker folded those of several into one function, e.g. 0x004ac3d0 for
	// the palace's and three other classes'): the object's own destructor,
	// the most derived class's, then the free. `this`.
	DataIO* delete_object(uint32_t flags);

};

namespace detail {

// A transfer visits the overlapping parts of declared fields in file order.
// An array of embedded objects has the same unnamed gaps as each element.
// The payload is the record's bytes after its header: uint8_t* written,
// const uint8_t* read.
template <class V, class P, class Transfer>
void visit_saved_fields(const V& object, uint32_t first, uint32_t end, P payload, Transfer transfer);

template <class T, class P, class Transfer>
void visit_saved_field(uint8_t* field, uint32_t first, uint32_t end, P payload, Transfer transfer) {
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
		visit_saved_fields(*reinterpret_cast<V*>(field), first, end, payload, transfer);
	} else {
		transfer(field + first, payload, end - first);
	}
}

template <class V, class P, class Transfer>
void visit_saved_fields(const V& object, uint32_t first, uint32_t end, P payload, Transfer transfer) {
	const auto visit = [&]<class T>(std::type_identity<T>, uint32_t member, uint32_t at, uint32_t width) {
		const uint32_t begin = std::max(first, at);
		const uint32_t stop = std::min(end, at + width);
		if (begin < stop)
			visit_saved_field<T>(reinterpret_cast<uint8_t*>(const_cast<V*>(&object)) + member, begin - at, stop - at, payload + (begin - first), transfer);
	};
	if constexpr (requires { V::template for_each_save_field<V>(visit); }) {
		V::template for_each_save_field<V>(visit);
	} else {
		V::template for_each_layout_field<V>([&]<class T>(std::type_identity<T> type, std::string_view, uint32_t at) {
			visit(type, at, at, sizeof(T));
		});
	}
}

} // namespace detail

// UNIT and LEAD saves before their single-block formats carry additional
// headerless ranges after the record. Only their declared fields are read.
template <class V> void copy_saved(const std::type_identity_t<V>* object, const SavedRange<V>& r, const uint8_t* from, uint32_t n) {
	detail::visit_saved_fields(*object, r.first, r.first + n, from,
		[](uint8_t* field, const uint8_t* payload, uint32_t count) { std::memmove(field, payload, count); });
}

} // namespace civ3

namespace civ3::engine {


} // namespace civ3::engine
