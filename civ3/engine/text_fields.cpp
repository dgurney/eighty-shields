// The text reader's fields, the key indexes and the string pool.
//
// A field is the text of the line from where the reader is up to a comma
// or the line's end, copied into the reader's field buffer and trimmed; the
// reader then goes on after the comma. The string pool is an arena that
// keeps copies of the label file's lines; text_buffer is the game's one.
#include "civ3/crt/host.h"
#include "civ3/crt/strings.h"
#include "civ3/engine/image_strings.h"
#include "civ3/engine/native/drawing_helpers.h"
#include "civ3/engine/native/files.h"
#include "civ3/engine/native/text_fields.h"
#include "civ3/engine/source_literals.h"
#include "civ3/game/labels.h"
#include "civ3/game/paths.h"
#include "civ3/guest/bytes.h"
#include "civ3/source_literals.h"

#include <algorithm>
#include <iterator>
#include <string>

namespace {

namespace source_literals {

CIV3_STRING(str_labels, "labels");
CIV3_STRING(str_nil, "-Nil-");

} // namespace source_literals

CIV3_GLOBAL(prefs_value, prefs_value, civ3::gaddr<char>);
CIV3_GLOBAL(prefs_value2, prefs_value2, civ3::gaddr<char>);
CIV3_GLOBAL(text_label_count, text_label_count, uint32_t);
CIV3_GLOBAL(loaded_labels_path, loaded_labels_path, char[0x104]);

using civ3::Bytes;
using civ3::StringPool;
using civ3::TextIndex;
using civ3::TextReader;
using civ3::gaddr;
namespace crt = civ3::crt;

bool same_ignoring_case(std::string_view a, std::string_view b) {
	return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(), [](uint8_t first, uint8_t second) {
		return crt::lower_ascii(first) == crt::lower_ascii(second);
	});
}

} // namespace

// ------------------------------------------------------------ the reader

// init(size): the line and field buffers, of `size` bytes each, after the
// reader's earlier ones are freed: 0, or 4 if the heap has no room for one.
uint32_t civ3::engine::text_reader_init(rc::Cpu& c, TextReader reader, uint32_t size) {
	civ3::direct<text_reader_base_destruct>(c, reader);
	reader.line().set(civ3::direct<crt::malloc>(c, size).addr);
	if (!reader.line().get()) return 4;
	reader.field().set(civ3::direct<crt::malloc>(c, size).addr);
	return reader.field().get() ? 0 : 4;
}
CIV3_ADAPTER(text_reader_init, civ3::engine::text_reader_init);

// The reader's release of its file and buffers, which its destructors call.
uint32_t civ3::engine::text_reader_base_destruct(rc::Cpu& c, const civ3::TextReader reader) {
	civ3::direct<text_reader_close>(c, reader);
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
CIV3_ADAPTER(text_reader_base_destruct, civ3::engine::text_reader_base_destruct);

// The deleting destructor (slot 0): the reader's vtable put back, its
// release, then the block freed where the flags' bit 0 asks.
TextReader civ3::engine::text_reader_delete(rc::Cpu& c, TextReader reader, uint32_t flags) {
	reader.vtable() = CIV3_VTABLE(text_reader_vtable);
	civ3::direct<text_reader_base_destruct>(c, reader);
	if (flags & 1) civ3::direct<crt::operator_delete>(c, gaddr<void>(reader.addr));
	return reader;
}
CIV3_ADAPTER(text_reader_delete, civ3::engine::text_reader_delete);

// The global reader's constructor allocates its line and field buffers.
TextReader civ3::engine::text_reader_construct_sized(rc::Cpu& c, TextReader reader, uint32_t size) {
	reader.name().bytes()[0] = 0;
	reader.next() = nullptr;
	reader.stream() = nullptr;
	reader.line() = nullptr;
	reader.field() = nullptr;
	reader.vtable() = CIV3_VTABLE(text_reader_vtable);
	civ3::direct<text_reader_init>(c, reader, size);
	return reader;
}
CIV3_ADAPTER(text_reader_construct_sized, civ3::engine::text_reader_construct_sized);

// read_field(): the line from `next` up to a comma or its end, trimmed, in
// the field buffer, which it returns; `next` goes on past the comma.
gaddr<char> civ3::engine::text_reader_read_field(rc::Cpu& c, TextReader reader) {
	const Bytes next(reader.next());
	const Bytes field(reader.field());
	uint32_t offset = 0;
	uint8_t character = next.at<uint8_t>(offset);
	while (character && character != ',') {
		field.at<uint8_t>(offset++) = character;
		character = next.at<uint8_t>(offset);
	}
	field.at<uint8_t>(offset) = 0;
	if (next.at<uint8_t>(offset)) ++offset;
	reader.next().set((next + offset).ptr<char>().addr);
	civ3::direct<string_trim>(c, field.ptr<char>());
	return field.ptr<char>();
}
CIV3_ADAPTER(text_reader_read_field, civ3::engine::text_reader_read_field);

// The labels keep their text as copies in the global string pool.
gaddr<char> civ3::engine::text_reader_read_line_pooled(rc::Cpu& c, TextReader reader) {
	const gaddr<const char> line = civ3::direct<text_reader_read_line>(c, reader);
	return civ3::direct<string_pool_add>(c, the_text_buffer(c), line);
}
CIV3_ADAPTER(text_reader_read_line_pooled, civ3::engine::text_reader_read_line_pooled);

gaddr<char> civ3::engine::text_reader_read_field_pooled(rc::Cpu& c, TextReader reader) {
	const gaddr<char> field = civ3::direct<text_reader_read_field>(c, reader);
	return civ3::direct<string_pool_add>(c, the_text_buffer(c), field.as<const char>());
}
CIV3_ADAPTER(text_reader_read_field_pooled, civ3::engine::text_reader_read_field_pooled);

uint32_t civ3::engine::text_reader_read_number(rc::Cpu& c, TextReader reader) {
	const gaddr<char> field = civ3::direct<text_reader_read_field>(c, reader);
	return civ3::direct<parse_engine_number>(c, field.addr);
}
CIV3_ADAPTER(text_reader_read_number, civ3::engine::text_reader_read_number);

uint32_t civ3::engine::text_reader_read_bits(rc::Cpu& c, TextReader reader) {
	const gaddr<char> field = civ3::direct<text_reader_read_field>(c, reader);
	return civ3::direct<parse_binary>(c, field.addr);
}
CIV3_ADAPTER(text_reader_read_bits, civ3::engine::text_reader_read_bits);

int32_t civ3::engine::text_close(rc::Cpu& c) {
	return civ3::direct<text_reader_close>(c, the_text_reader(c));
}
CIV3_ADAPTER(text_close, civ3::engine::text_close);

gaddr<char> civ3::engine::text_read_line_pooled(rc::Cpu& c) {
	return civ3::direct<text_reader_read_line_pooled>(c, the_text_reader(c));
}
CIV3_ADAPTER(text_read_line_pooled, civ3::engine::text_read_line_pooled);

gaddr<char> civ3::engine::text_read_field(rc::Cpu& c) {
	return civ3::direct<text_reader_read_field>(c, the_text_reader(c));
}
CIV3_ADAPTER(text_read_field, civ3::engine::text_read_field);

gaddr<char> civ3::engine::text_read_field_pooled(rc::Cpu& c) {
	return civ3::direct<text_reader_read_field_pooled>(c, the_text_reader(c));
}
CIV3_ADAPTER(text_read_field_pooled, civ3::engine::text_read_field_pooled);

uint32_t civ3::engine::text_read_number(rc::Cpu& c) {
	return civ3::direct<text_reader_read_number>(c, the_text_reader(c));
}
CIV3_ADAPTER(text_read_number, civ3::engine::text_read_number);

uint32_t civ3::engine::text_read_bits(rc::Cpu& c) {
	return civ3::direct<text_reader_read_bits>(c, the_text_reader(c));
}
CIV3_ADAPTER(text_read_bits, civ3::engine::text_read_bits);

// The global reader's static constructor, with buffers of 0x200 bytes, and
// its destructor at exit.
int32_t civ3::engine::text_reader_global_init(rc::Cpu& c) {
	civ3::direct<text_reader_global_construct>(c);
	return civ3::direct<text_reader_global_register>(c);
}
CIV3_ADAPTER(text_reader_global_init, civ3::engine::text_reader_global_init);

TextReader civ3::engine::text_reader_global_construct(rc::Cpu& c) {
	return civ3::direct<text_reader_construct_sized>(c, the_text_reader(c), 0x200);
}
CIV3_ADAPTER(text_reader_global_construct, civ3::engine::text_reader_global_construct);

int32_t civ3::engine::text_reader_global_register(rc::Cpu& c) {
	return civ3::direct<crt::atexit>(c, civ3::code_of<&text_reader_global_destruct>());
}
CIV3_ADAPTER(text_reader_global_register, civ3::engine::text_reader_global_register);

void civ3::engine::text_reader_global_destruct(rc::Cpu& c) {
	const TextReader reader = the_text_reader(c);
	reader.vtable() = CIV3_VTABLE(text_reader_vtable);
	civ3::direct<text_reader_base_destruct>(c, reader);
}
CIV3_ADAPTER(text_reader_global_destruct, civ3::engine::text_reader_global_destruct);

// The preferences' static initialization at 0x0060e600 and 0x0060e620
// captures the buffers allocated by the global reader's constructor.
gaddr<char> civ3::engine::prefs_value_init(rc::Cpu& c) {
	const gaddr<char> line = the_text_reader(c).line().get();
	prefs_value(c).set(line.addr);
	return line;
}
CIV3_ADAPTER(prefs_value_init, civ3::engine::prefs_value_init);

gaddr<char> civ3::engine::prefs_value2_init(rc::Cpu& c) {
	const gaddr<char> field = the_text_reader(c).field().get();
	prefs_value2(c).set(field.addr);
	return field;
}
CIV3_ADAPTER(prefs_value2_init, civ3::engine::prefs_value2_init);

// ------------------------------------------------------------ the key indexes

civ3::TextIndex civ3::engine::text_index_construct(rc::Cpu& c, const civ3::TextIndex index) {
	civ3::direct<civ3::engine::arena_construct>(c, index.arena());
	index.vtable() = CIV3_VTABLE(text_index_vtable);
	index.count() = 0;
	index.name().bytes()[0] = 0;
	return index;
}
CIV3_ADAPTER(text_index_construct, civ3::engine::text_index_construct);

void civ3::engine::text_index_destruct(rc::Cpu& c, const civ3::TextIndex index) {
	index.vtable() = CIV3_VTABLE(text_index_vtable);
	index.count() = 0;
	index.name().bytes()[0] = 0;
	civ3::direct<arena_destruct>(c, index.arena());
}
CIV3_ADAPTER(text_index_destruct, civ3::engine::text_index_destruct);

TextIndex civ3::engine::text_index_delete(rc::Cpu& c, TextIndex index, uint32_t flags) {
	civ3::direct<text_index_destruct>(c, index);
	if (flags & 1) civ3::direct<crt::operator_delete>(c, gaddr<void>(index.addr));
	return index;
}
CIV3_ADAPTER(text_index_delete, civ3::engine::text_index_delete);

// lookup(name, key): the offset that the index has for `key` (its `#`
// left off), if it is the index of the file `name` (".txt" added to a name
// without a dot), compared without case; -1 otherwise. The index has keys:
// its caller looks only in those whose count is not 0.
int32_t civ3::engine::text_index_lookup(rc::Cpu& c, TextIndex index, gaddr<const char> filename,
                                      gaddr<const char> key) {
	std::string name(Bytes(c, filename).str());
	if (name.find('.') == std::string::npos) name += ::civ3::source_literals::str_txt.get();
	if (!same_ignoring_case(name, Bytes(c, index.name().addr).str())) return -1;
	const Bytes key_text(c, key);
	const std::string_view wanted = (key_text + (key_text.at<uint8_t>(0) == '#')).str();
	Bytes entry(index.arena().buffer());
	int32_t left = index.count();
	do {
		const Bytes text = entry + sizeof(int32_t);
		if (same_ignoring_case(wanted, text.str())) return entry.at<int32_t>(0);
		entry = text + static_cast<uint32_t>(text.str().size()) + 1;
	} while (--left != 0);
	return -1;
}
CIV3_ADAPTER(text_index_lookup, civ3::engine::text_index_lookup);

// The offset from the first nonempty index that has the key, or -1.
int32_t civ3::engine::text_index_find(rc::Cpu& c, gaddr<const char> name, gaddr<const char> key) {
	for (uint32_t k = 0; k < TextIndex::count_of; ++k) {
		const TextIndex index = the_text_indexes(c)[k];
		if (!index.count()) continue;
		const int32_t offset = civ3::direct<text_index_lookup>(c, index, name, key);
		if (offset >= 0) return offset;
	}
	return -1;
}
CIV3_ADAPTER(text_index_find, civ3::engine::text_index_find);

// The indexes' static constructor and their destructor at exit.
int32_t civ3::engine::text_indexes_init(rc::Cpu& c) {
	civ3::direct<text_indexes_construct>(c);
	return civ3::direct<text_indexes_register>(c);
}
CIV3_ADAPTER(text_indexes_init, civ3::engine::text_indexes_init);

uint32_t civ3::engine::text_indexes_construct(rc::Cpu& c) {
	return civ3::direct<crt::eh_vector_constructor_iterator>(
		c, gaddr<void>(the_text_indexes(c).addr), TextIndex::size, TextIndex::count_of,
		civ3::code_of<&text_index_construct>().addr, civ3::code_of<&text_index_destruct>().addr);
}
CIV3_ADAPTER(text_indexes_construct, civ3::engine::text_indexes_construct);

int32_t civ3::engine::text_indexes_register(rc::Cpu& c) {
	return civ3::direct<crt::atexit>(c, civ3::code_of<&text_indexes_destruct>());
}
CIV3_ADAPTER(text_indexes_register, civ3::engine::text_indexes_register);

void civ3::engine::text_indexes_destruct(rc::Cpu& c) {
	civ3::direct<crt::eh_vector_destructor_iterator>(
		c, gaddr<void>(the_text_indexes(c).addr), TextIndex::size, TextIndex::count_of,
		civ3::code_of<&text_index_destruct>().addr);
}
CIV3_ADAPTER(text_indexes_destruct, civ3::engine::text_indexes_destruct);

// ------------------------------------------------------------ the string pool

civ3::StringPool civ3::engine::string_pool_construct(rc::Cpu& c, const civ3::StringPool pool) {
	civ3::direct<civ3::engine::arena_construct>(c, pool.arena());
	pool.arena().vtable() = CIV3_VTABLE(string_pool_vtable);
	pool.filled() = 0;
	return pool;
}
CIV3_ADAPTER(string_pool_construct, civ3::engine::string_pool_construct);

void civ3::engine::string_pool_destruct(rc::Cpu& c, StringPool pool) {
	civ3::direct<arena_destruct>(c, pool.arena());
}
CIV3_ADAPTER(string_pool_destruct, civ3::engine::string_pool_destruct);

StringPool civ3::engine::string_pool_delete(rc::Cpu& c, StringPool pool, uint32_t flags) {
	civ3::direct<string_pool_destruct>(c, pool);
	if (flags & 1) civ3::direct<crt::operator_delete>(c, gaddr<void>(pool.addr));
	return pool;
}
CIV3_ADAPTER(string_pool_delete, civ3::engine::string_pool_delete);

uint32_t civ3::engine::string_pool_clear(rc::Cpu& c, StringPool pool) {
	civ3::direct<arena_reset>(c, pool.arena());
	pool.filled() = 0;
	return 0;
}
CIV3_ADAPTER(string_pool_clear, civ3::engine::string_pool_clear);

// 0x0060f5f0 reserves "-Nil-" at the start of each newly reset pool.
bool civ3::engine::string_pool_reset(rc::Cpu& c, StringPool pool, uint32_t size) {
	if (pool.filled()) civ3::direct<string_pool_clear>(c, pool);
	if (civ3::direct<arena_resize>(c, pool.arena(), size)) return true;
	civ3::direct<string_pool_add>(c, pool, ::source_literals::str_nil.ptr());
	pool.filled() = 1;
	return false;
}
CIV3_ADAPTER(string_pool_reset, civ3::engine::string_pool_reset);

gaddr<char> civ3::engine::string_pool_add(rc::Cpu& c, StringPool pool, gaddr<const char> text) {
	const Bytes source(c, text);
	const uint32_t size = static_cast<uint32_t>(source.str().size()) + 1;
	const gaddr<uint8_t> copy = civ3::direct<arena_alloc>(c, pool.arena(), static_cast<int32_t>(size));
	Bytes(c, copy).copy(source, size);
	return copy.as<char>();
}
CIV3_ADAPTER(string_pool_add, civ3::engine::string_pool_add);

// check_ptr(p): p if it is in the pool's buffer, past its start, the start
// for an address up to it, and 0 past its end.
civ3::gaddr<char> civ3::engine::text_buffer_check_ptr(rc::Cpu&, StringPool pool, gaddr<const char> text) {
	const Arena arena = pool.arena();
	const gaddr<char> start = arena.buffer().get();
	if (text.addr <= start.addr) return start;
	const uint32_t end = start.addr + static_cast<uint32_t>(arena.size());
	return text.addr <= end ? text.as<char>() : gaddr<char>(0u);
}
CIV3_ADAPTER(text_buffer_check_ptr, civ3::engine::text_buffer_check_ptr);

// The labels' array, which the label file's load allocates, freed.
void civ3::engine::text_labels_free(rc::Cpu& c) {
	const gaddr<void> labels = civ3::text_labels(c).get();
	if (labels.addr) {
		civ3::direct<crt::operator_delete>(c, labels);
		civ3::text_labels(c) = nullptr;
	}
	text_label_count(c) = 0;
}
CIV3_ADAPTER(text_labels_free, civ3::engine::text_labels_free);

// 0x005506a0 caches the resolved path before it opens #LABELS, then
// allocates a pointer table for the file's pooled lines.
bool civ3::engine::labels_load(rc::Cpu& c) {
	constexpr uint32_t depth = 4, count = 0x362;
	const gaddr<char> path = civ3::direct_at<civ3::paths::scenario_resolve>(
		c, depth, the_scenario(c), ::civ3::source_literals::str_labels_txt.ptr(), true);
	const Bytes loaded_path(c, loaded_labels_path(c).addr);
	if (crt::same_ignoring_case(c, path.addr, loaded_path.ptr<const char>().addr)) return false;
	loaded_path.strcpy(Bytes(c, path));
	civ3::direct_at<string_pool_reset>(c, depth, the_text_buffer(c), 0xc320);
	civ3::direct_at<text_labels_free>(c, depth);
	if (civ3::direct_at<text_open>(c, depth, path.as<const char>(), ::source_literals::str_labels.ptr())) return true;
	text_label_count(c) = count;
	const gaddr<void> labels = civ3::direct_at<crt::operator_new>(c, depth, sizeof(gaddr<const char>) * count);
	civ3::text_labels(c).set(labels.addr);
	if (!labels.addr) return true;
	for (uint32_t k = 0; k < text_label_count(c); ++k) {
		const gaddr<char> line = civ3::direct_at<text_read_line_pooled>(c, depth);
		civ3::text_labels(c)[k].set(line.addr);
	}
	civ3::direct_at<text_close>(c, depth);
	return false;
}
CIV3_ADAPTER(labels_load, civ3::engine::labels_load);

// The text buffer's static constructor and its destructor at exit.
int32_t civ3::engine::text_buffer_init(rc::Cpu& c) {
	civ3::direct<text_buffer_construct>(c);
	return civ3::direct<text_buffer_register>(c);
}
CIV3_ADAPTER(text_buffer_init, civ3::engine::text_buffer_init);

StringPool civ3::engine::text_buffer_construct(rc::Cpu& c) {
	return civ3::direct<string_pool_construct>(c, the_text_buffer(c));
}
CIV3_ADAPTER(text_buffer_construct, civ3::engine::text_buffer_construct);

int32_t civ3::engine::text_buffer_register(rc::Cpu& c) {
	return civ3::direct<crt::atexit>(c, civ3::code_of<&text_buffer_destruct>());
}
CIV3_ADAPTER(text_buffer_register, civ3::engine::text_buffer_register);

void civ3::engine::text_buffer_destruct(rc::Cpu& c) {
	civ3::direct<string_pool_destruct>(c, the_text_buffer(c));
}
CIV3_ADAPTER(text_buffer_destruct, civ3::engine::text_buffer_destruct);

// Match the first keyword prefix in the image table's order (0x0060f6f0).
int32_t civ3::engine::script_keyword(rc::Cpu& c, gaddr<gaddr<char>> cursor) {
	if (!cursor.addr) return -1;
	const Ptr<Field<char>> next = deref(c, cursor);
	const Bytes script(next);
	const auto words = image_strings::script_keywords(c);
	for (uint32_t k = 0; k < words.count; ++k) {
		const gaddr<const char> word = words[k].get();
		const uint32_t size = static_cast<uint32_t>(Bytes(c, word).str().size());
		if (!crt::starts_ignoring_case(c, script.ptr<const char>().addr, word.addr, size)) continue;
		const gaddr<char> rest = (script + size).ptr<char>();
		next.set(rest.addr);
		civ3::direct<string_trim>(c, rest);
		return static_cast<int32_t>(k);
	}
	return -1;
}
CIV3_ADAPTER(script_keyword, civ3::engine::script_keyword);
