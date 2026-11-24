// The text reader's fields, the key indexes and the string pool.
//
// A field is the text of the line from where the reader is up to a comma
// or the line's end, copied into the reader's field buffer and trimmed; the
// reader then goes on after the comma. The string pool is an arena that
// keeps copies of the label file's lines; text_buffer is the game's one.
#include "civ3/crt/runtime.h"
#include "civ3/engine/arena.h"
#include "civ3/engine/native/text_fields.h"
#include "civ3/engine/files.h"
#include "civ3/crt/strings.h"
#include "civ3/guest/override.h"

#include <cstring>
#include <string>

CIV3_HAND_WRITTEN(text_reader_close);
CIV3_HAND_WRITTEN(text_reader_read_line);
CIV3_HAND_WRITTEN(text_reader_base_destruct);
CIV3_HAND_WRITTEN(text_reader_init);
CIV3_HAND_WRITTEN(text_reader_construct_sized);
CIV3_HAND_WRITTEN(text_reader_read_field);
CIV3_HAND_WRITTEN(text_reader_read_line_pooled);
CIV3_HAND_WRITTEN(text_reader_read_field_pooled);
CIV3_HAND_WRITTEN(text_reader_read_number);
CIV3_HAND_WRITTEN(text_reader_read_bits);
CIV3_HAND_WRITTEN(text_reader_global_construct);
CIV3_HAND_WRITTEN(text_reader_global_register);
CIV3_HAND_WRITTEN(text_indexes_construct);
CIV3_HAND_WRITTEN(text_indexes_register);
CIV3_HAND_WRITTEN(text_index_destruct);
CIV3_HAND_WRITTEN(text_index_lookup);
CIV3_HAND_WRITTEN(string_pool_construct);
CIV3_HAND_WRITTEN(string_pool_destruct);
CIV3_HAND_WRITTEN(string_pool_clear);
CIV3_HAND_WRITTEN(string_pool_add);
CIV3_HAND_WRITTEN(text_buffer_construct);
CIV3_HAND_WRITTEN(text_buffer_register);
CIV3_HAND_WRITTEN(string_trim);
CIV3_HAND_WRITTEN(parse_engine_number);
CIV3_HAND_WRITTEN(parse_binary);
CIV3_HAND_WRITTEN(arena_construct);
CIV3_HAND_WRITTEN(arena_destruct);
CIV3_HAND_WRITTEN(arena_reset);
CIV3_HAND_WRITTEN(arena_resize);
CIV3_HAND_WRITTEN(arena_alloc);
CIV3_HAND_WRITTEN(atexit);
CIV3_HAND_WRITTEN(scenario_resolve);
CIV3_HAND_WRITTEN(text_open);
CIV3_HAND_WRITTEN(text_close);

namespace {

using civ3::StringPool;
using civ3::TextIndex;
using civ3::TextReader;
namespace crt = civ3::crt;

uint8_t rd8(const rc::Cpu& c, uint32_t a) { return rc::rd8(c.mem, a); }
void wr8(rc::Cpu& c, uint32_t a, uint8_t v) { rc::wr8(c.mem, a, v); }
uint32_t length(const rc::Cpu& c, uint32_t s) { return static_cast<uint32_t>(std::strlen(civ3::ptr(c, s))); }

// ASCII case folding, the C locale's, as _stricmp and _strnicmp compare.
uint8_t lower(uint8_t ch) { return ch >= 'A' && ch <= 'Z' ? static_cast<uint8_t>(ch + 0x20) : ch; }

bool same_ignoring_case(std::string_view a, const rc::Cpu& c, uint32_t b) {
	for (uint32_t k = 0;; ++k) {
		const uint8_t x = k < a.size() ? static_cast<uint8_t>(a[k]) : 0, y = rd8(c, b + k);
		if (lower(x) != lower(y)) return false;
		if (!x) return true;
	}
}

// _strnicmp(a, b, n) == 0.
bool prefix_ignoring_case(const rc::Cpu& c, uint32_t a, uint32_t b, uint32_t n) {
	for (uint32_t k = 0; k < n; ++k) {
		const uint8_t x = rd8(c, a + k), y = rd8(c, b + k);
		if (lower(x) != lower(y)) return false;
		if (!x) return true;
	}
	return true;
}

std::string guest_string(const rc::Cpu& c, uint32_t s) { return civ3::ptr(c, s); }

} // namespace

// ------------------------------------------------------------ the reader

// init(size): the line and field buffers, of `size` bytes each, after the
// reader's earlier ones are freed: 0, or 4 if the heap has no room for one.
CIV3_THISCALL(text_reader_init, 1) {
	const TextReader reader(c, c.ecx);
	civ3::call_method(c, civ3_text_reader_base_destruct, reader.addr);
	reader.line().set(civ3::direct<crt::malloc>(c, A(0)).addr);
	if (!reader.line().get()) return 4;
	reader.field().set(civ3::direct<crt::malloc>(c, A(0)).addr);
	return reader.field().get() ? 0 : 4;
}

// The reader's release of its file and buffers, which its destructors call.
CIV3_THISCALL(text_reader_base_destruct, 0) {
	const TextReader reader(c, c.ecx);
	civ3::call_method(c, civ3_text_reader_close, reader.addr);
	if (reader.line().get()) {
		civ3::direct<crt::free>(c, civ3::gaddr<void>(reader.line().get()));
		reader.line() = nullptr;
	}
	if (reader.field().get()) {
		civ3::direct<crt::free>(c, civ3::gaddr<void>(reader.field().get()));
		reader.field() = nullptr;
	}
	return 0;
}

// The deleting destructor (slot 0): the reader's vtable put back, its
// release, then the block freed where the flags' bit 0 asks.
CIV3_THISCALL(text_reader_delete, 1) {
	const uint32_t self = c.ecx;
	rc::wr32(c.mem, self, civ3::globals::text_reader_vtable);
	civ3::call_method(c, civ3_text_reader_base_destruct, self);
	if (A(0) & 1) civ3::direct<crt::operator_delete>(c, civ3::gaddr<void>(self));
	return self;
}

// The constructor of a reader with buffers of `size` bytes: the global
// reader's, which its static constructor makes.
CIV3_THISCALL(text_reader_construct_sized, 1) {
	const TextReader reader(c, c.ecx);
	wr8(c, reader.addr + offsetof(civ3::TextReaderLayout, name), 0);
	reader.next() = nullptr;
	reader.stream() = nullptr;
	reader.line() = nullptr;
	reader.field() = nullptr;
	reader.vtable() = civ3::globals::text_reader_vtable;
	civ3::call_method(c, civ3_text_reader_init, reader.addr, {A(0)});
	return reader.addr;
}

// read_field(): the line from `next` up to a comma or its end, trimmed, in
// the field buffer, which it returns; `next` goes on past the comma.
CIV3_THISCALL(text_reader_read_field, 0) {
	const TextReader reader(c, c.ecx);
	uint32_t from = reader.next().get();
	uint32_t to = reader.field().get();
	for (uint8_t ch; (ch = rd8(c, from)) != 0 && ch != ','; ++from) wr8(c, to++, ch);
	wr8(c, to, 0);
	if (rd8(c, from)) ++from;
	reader.next().set(from);
	civ3::call(c, civ3_string_trim, {reader.field().get()});
	return reader.field().get();
}

// The next line, or field, copied into the string pool (text_buffer): the
// copy, where the label file's reader keeps it.
CIV3_THISCALL(text_reader_read_line_pooled, 0) {
	const uint32_t line = civ3::call_method(c, civ3_text_reader_read_line, c.ecx);
	return civ3::call_method(c, civ3_string_pool_add, civ3::globals::text_buffer, {line});
}

CIV3_THISCALL(text_reader_read_field_pooled, 0) {
	const uint32_t field = civ3::call_method(c, civ3_text_reader_read_field, c.ecx);
	return civ3::call_method(c, civ3_string_pool_add, civ3::globals::text_buffer, {field});
}

// The next field as a number, decimal or with the engine's prefixes, or as
// a string of binary digits.
CIV3_THISCALL(text_reader_read_number, 0) {
	const uint32_t field = civ3::call_method(c, civ3_text_reader_read_field, c.ecx);
	return civ3::call(c, civ3_parse_engine_number, {field});
}

CIV3_THISCALL(text_reader_read_bits, 0) {
	const uint32_t field = civ3::call_method(c, civ3_text_reader_read_field, c.ecx);
	return civ3::call(c, civ3_parse_binary, {field});
}

// The global reader's thunks.
CIV3_CDECL(text_close) { return civ3::call_method(c, civ3_text_reader_close, civ3::globals::text_reader); }
CIV3_CDECL(text_read_line_pooled) {
	return civ3::call_method(c, civ3_text_reader_read_line_pooled, civ3::globals::text_reader);
}
CIV3_CDECL(text_read_field) { return civ3::call_method(c, civ3_text_reader_read_field, civ3::globals::text_reader); }
CIV3_CDECL(text_read_field_pooled) {
	return civ3::call_method(c, civ3_text_reader_read_field_pooled, civ3::globals::text_reader);
}
CIV3_CDECL(text_read_number) {
	return civ3::call_method(c, civ3_text_reader_read_number, civ3::globals::text_reader);
}
CIV3_CDECL(text_read_bits) { return civ3::call_method(c, civ3_text_reader_read_bits, civ3::globals::text_reader); }

// The global reader's static constructor, with buffers of 0x200 bytes, and
// its destructor at exit.
CIV3_CDECL(text_reader_global_init) {
	civ3::call(c, civ3_text_reader_global_construct);
	return civ3::call(c, civ3_text_reader_global_register);
}
CIV3_CDECL(text_reader_global_construct) {
	return civ3::call_method(c, civ3_text_reader_construct_sized, civ3::globals::text_reader, {0x200});
}
CIV3_CDECL(text_reader_global_register) {
	return civ3::call(c, civ3_atexit, {civ3::entries::text_reader_global_destruct});
}
CIV3_CDECL(text_reader_global_destruct) {
	TextReader(c, civ3::globals::text_reader).vtable() = civ3::globals::text_reader_vtable;
	return civ3::call_method(c, civ3_text_reader_base_destruct, civ3::globals::text_reader);
}

// The preferences' two values' static initializers: copies of the global
// reader's buffers (text_reader+0x214, +0x218), which its static
// constructor allocated before.
CIV3_CDECL(prefs_value_init) {
	const uint32_t v = rc::rd32(c.mem, civ3::globals::text_reader_line);
	rc::wr32(c.mem, civ3::globals::prefs_value, v);
	return v;
}
CIV3_CDECL(prefs_value2_init) {
	const uint32_t v = rc::rd32(c.mem, civ3::globals::text_reader_field);
	rc::wr32(c.mem, civ3::globals::prefs_value2, v);
	return v;
}

// ------------------------------------------------------------ the key indexes

CIV3_THISCALL(text_index_construct, 0) {
	const TextIndex index(c, c.ecx);
	civ3::call_method(c, civ3_arena_construct, index.arena().addr);
	index.vtable() = civ3::globals::text_index_vtable;
	index.count() = 0;
	wr8(c, index.addr + offsetof(civ3::TextIndexLayout, name), 0);
	return index.addr;
}

CIV3_THISCALL(text_index_destruct, 0) {
	const TextIndex index(c, c.ecx);
	index.vtable() = civ3::globals::text_index_vtable;
	index.count() = 0;
	wr8(c, index.addr + offsetof(civ3::TextIndexLayout, name), 0);
	return civ3::call_method(c, civ3_arena_destruct, index.arena().addr);
}

CIV3_THISCALL(text_index_delete, 1) {
	const uint32_t self = c.ecx;
	civ3::call_method(c, civ3_text_index_destruct, self);
	if (A(0) & 1) civ3::direct<crt::operator_delete>(c, civ3::gaddr<void>(self));
	return self;
}

// lookup(name, key): the offset that the index has for `key` (its `#`
// left off), if it is the index of the file `name` (".txt" added to a name
// without a dot), compared without case; -1 otherwise. The index has keys:
// its caller looks only in those whose count is not 0.
CIV3_THISCALL(text_index_lookup, 2) {
	const TextIndex index(c, c.ecx);
	std::string name = guest_string(c, A(0));
	if (name.find('.') == std::string::npos) name += civ3::ptr(c, civ3::globals::str_txt);
	if (!same_ignoring_case(name, c, index.addr + offsetof(civ3::TextIndexLayout, name))) return 0xffffffff;
	uint32_t key = A(1);
	if (rd8(c, key) == '#') ++key;
	const std::string wanted = guest_string(c, key);
	uint32_t entry = index.arena().buffer().get();
	int32_t left = index.count();
	do {
		const uint32_t text = entry + 4;
		if (same_ignoring_case(wanted, c, text)) return rc::rd32(c.mem, entry);
		entry = text + length(c, text) + 1;
	} while (--left != 0);
	return 0xffffffff;
}

// find(name, key): the offset of `key` in the file `name` from the first of
// the four indexes that has keys and knows it, or -1.
CIV3_CDECL(text_index_find) {
	for (uint32_t k = 0; k < TextIndex::count_of; ++k) {
		const TextIndex index(c, civ3::globals::text_indexes + k * TextIndex::size);
		if (!index.count()) continue;
		const uint32_t offset = civ3::call_method(c, civ3_text_index_lookup, index.addr, {A(0), A(1)});
		if (static_cast<int32_t>(offset) >= 0) return offset;
	}
	return 0xffffffff;
}

// The indexes' static constructor and their destructor at exit.
CIV3_CDECL(text_indexes_init) {
	civ3::call(c, civ3_text_indexes_construct);
	return civ3::call(c, civ3_text_indexes_register);
}
CIV3_CDECL(text_indexes_construct) {
	return civ3::direct<crt::eh_vector_constructor_iterator>(c, civ3::gaddr<void>(civ3::globals::text_indexes), TextIndex::size,
	                                           TextIndex::count_of, civ3::entries::text_index_construct,
	                                           civ3::entries::text_index_destruct);
}
CIV3_CDECL(text_indexes_register) {
	return civ3::call(c, civ3_atexit, {civ3::entries::text_indexes_destruct});
}
CIV3_CDECL(text_indexes_destruct) {
	civ3::direct<crt::eh_vector_destructor_iterator>(c, civ3::gaddr<void>(civ3::globals::text_indexes), TextIndex::size,
	                                   TextIndex::count_of, civ3::entries::text_index_destruct);
	return c.eax;
}

// ------------------------------------------------------------ the string pool

CIV3_THISCALL(string_pool_construct, 0) {
	const StringPool pool(c, c.ecx);
	civ3::call_method(c, civ3_arena_construct, pool.addr);
	pool.vtable() = civ3::globals::string_pool_vtable;
	pool.filled() = 0;
	return pool.addr;
}

CIV3_THISCALL(string_pool_destruct, 0) { return civ3::call_method(c, civ3_arena_destruct, c.ecx); }

CIV3_THISCALL(string_pool_delete, 1) {
	const uint32_t self = c.ecx;
	civ3::call_method(c, civ3_string_pool_destruct, self);
	if (A(0) & 1) civ3::direct<crt::operator_delete>(c, civ3::gaddr<void>(self));
	return self;
}

// clear(): the arena emptied.
CIV3_THISCALL(string_pool_clear, 0) {
	civ3::call_method(c, civ3_arena_reset, c.ecx);
	StringPool(c, c.ecx).filled() = 0;
	return 0;
}

// reset(size): the pool emptied and its arena given `size` bytes, then the
// string "-Nil-" as its first: 0, or 1 if the arena cannot have them.
CIV3_THISCALL(string_pool_reset, 1) {
	const StringPool pool(c, c.ecx);
	if (pool.filled()) civ3::call_method(c, civ3_string_pool_clear, pool.addr);
	if (civ3::call_method(c, civ3_arena_resize, pool.addr, {A(0)})) return 1;
	civ3::call_method(c, civ3_string_pool_add, pool.addr, {civ3::globals::str_nil});
	pool.filled() = 1;
	return 0;
}

// add(s): a copy of s in the arena, which it returns.
CIV3_THISCALL(string_pool_add, 1) {
	const uint32_t s = A(0);
	const uint32_t size = length(c, s) + 1;
	const uint32_t copy = civ3::call_method(c, civ3_arena_alloc, c.ecx, {size});
	civ3::guest_copy(c, copy, s, size);
	return copy;
}

// check_ptr(p): p if it is in the pool's buffer, past its start, the start
// for an address up to it, and 0 past its end.
civ3::gaddr<char> civ3::engine::text_buffer_check_ptr(rc::Cpu& c, StringPool pool, gaddr<const char> text) {
	const Arena arena(c, pool.addr);
	const uint32_t start = arena.buffer().get();
	if (text.addr <= start) return gaddr<char>(start);
	return start + static_cast<uint32_t>(arena.size()) >= text.addr ? text.as<char>() : gaddr<char>{};
}
CIV3_ADAPTER(text_buffer_check_ptr, civ3::engine::text_buffer_check_ptr);

// The labels' array, which the label file's load allocates, freed.
CIV3_CDECL(text_labels_free) {
	const uint32_t labels = rc::rd32(c.mem, civ3::globals::text_labels);
	if (labels) {
		civ3::direct<crt::operator_delete>(c, civ3::gaddr<void>(labels));
		rc::wr32(c.mem, civ3::globals::text_labels, 0);
	}
	rc::wr32(c.mem, civ3::globals::text_label_count, 0);
	return c.eax;
}

// labels_load(): Text\labels.txt's #LABELS (by the scenario's search), unless
// it is the file loaded last (its path, case aside): the text buffer's
// pool emptied, the old labels freed, and its 0x362 lines read into a new
// array of them. 1 where the file or the array fails, else 0 (al).
CIV3_CDECL(labels_load) {
	constexpr uint32_t depth = 4, count = 0x362;
	const uint32_t path = civ3::method_at(c, depth, civ3_scenario_resolve, civ3::globals::scenario, {civ3::globals::str_labels_txt, 1});
	if (civ3::crt::same_ignoring_case(c, path, civ3::globals::loaded_labels_path)) return 0;
	civ3::copy_str(c, civ3::globals::loaded_labels_path, path);
	civ3::method_at(c, depth, civ3_string_pool_reset, civ3::globals::text_buffer, {0xc320});
	civ3::call_at(c, depth, civ3_text_labels_free);
	if (civ3::call_at(c, depth, civ3_text_open, {path, civ3::globals::str_labels})) return 1;
	rc::wr32(c.mem, civ3::globals::text_label_count, count);
	const uint32_t labels = civ3::direct_at<crt::operator_new>(c, depth, 4 * count).addr;
	rc::wr32(c.mem, civ3::globals::text_labels, labels);
	if (!labels) return 1;
	for (uint32_t k = 0; k < rc::rd32(c.mem, civ3::globals::text_label_count); ++k) {
		const uint32_t line = civ3::call_at(c, depth, civ3_text_read_line_pooled);
		rc::wr32(c.mem, rc::rd32(c.mem, civ3::globals::text_labels) + 4 * k, line);
	}
	civ3::call_at(c, depth, civ3_text_close);
	return 0;
}

// The text buffer's static constructor and its destructor at exit.
CIV3_CDECL(text_buffer_init) {
	civ3::call(c, civ3_text_buffer_construct);
	return civ3::call(c, civ3_text_buffer_register);
}
CIV3_CDECL(text_buffer_construct) {
	return civ3::call_method(c, civ3_string_pool_construct, civ3::globals::text_buffer);
}
CIV3_CDECL(text_buffer_register) { return civ3::call(c, civ3_atexit, {civ3::entries::text_buffer_destruct}); }
CIV3_CDECL(text_buffer_destruct) {
	return civ3::call_method(c, civ3_string_pool_destruct, civ3::globals::text_buffer);
}

// keyword(&s): the index of the popup script's keyword that s starts with
// (compared without case, in the table's order, of 24), with s moved past
// it and trimmed; -1 for none, s as it was.
CIV3_CDECL(script_keyword) {
	const uint32_t cursor = A(0);
	int32_t found = -1;
	if (!cursor) return 0xffffffff;
	for (uint32_t k = 0; k < 24 && found == -1; ++k) {
		const uint32_t word = rc::rd32(c.mem, civ3::globals::script_keywords + 4 * k);
		const uint32_t n = length(c, word);
		if (!prefix_ignoring_case(c, rc::rd32(c.mem, cursor), word, n)) continue;
		found = static_cast<int32_t>(k);
		const uint32_t rest = rc::rd32(c.mem, cursor) + n;
		rc::wr32(c.mem, cursor, rest);
		civ3::call(c, civ3_string_trim, {rest});
	}
	return static_cast<uint32_t>(found);
}
