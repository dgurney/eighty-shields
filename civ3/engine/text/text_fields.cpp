// The text reader's fields, the key indexes and the string pool.
//
// A field is the text of the line from where the reader is up to a comma
// or the line's end, copied into the reader's field buffer and trimmed; the
// reader then goes on after the comma. The string pool is an arena that
// keeps copies of the label file's lines; text_buffer is the game's one.
#include "platform/lifetime.h"
#include "civ3/engine/state.h"
#include "civ3/crt/host.h"
#include "civ3/crt/strings.h"
#include "civ3/engine/image_strings.h"
#include "civ3/engine/drawing.h"
#include "civ3/engine/files.h"
#include "civ3/engine/text.h"
#include "civ3/engine/source_literals.h"
#include "civ3/game/labels.h"
#include "civ3/game/paths.h"
#include "civ3/guest/frame.h"
#include "civ3/raw.h"
#include "civ3/text.h"
#include "civ3/source_literals.h"
#include "civ3/game/state.h"

#include <algorithm>
#include <cstring>
#include <iterator>
#include <string>

namespace {

namespace source_literals {

CIV3_STRING(str_labels, "labels");
CIV3_STRING(str_nil, "-Nil-");

} // namespace source_literals

CIV3_GLOBAL(prefs_value2, prefs_value2, civ3::gaddr<char>);
CIV3_GLOBAL(text_label_count, text_label_count, uint32_t);
CIV3_GLOBAL(loaded_labels_path, loaded_labels_path, civ3::FixedString<0x104>);

using civ3::StringPool;
using civ3::TextIndex;
using civ3::TextReader;
using civ3::gaddr;
namespace crt = civ3::crt;

CIV3_GLOBAL(the_text_indexes, text_indexes, civ3::embed<TextIndex>[TextIndex::count_of]);

bool same_ignoring_case(std::string_view a, std::string_view b) {
	return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(), [](uint8_t first, uint8_t second) {
		return crt::lower_ascii(first) == crt::lower_ascii(second);
	});
}

} // namespace

// ------------------------------------------------------------ the reader

// init(size): the line and field buffers, of `size` bytes each, after the
// reader's earlier ones are freed: 0, or 4 if the heap has no room for one.
uint32_t civ3::engine::text_reader_init(TextReader reader, uint32_t size) {
	text_reader_base_destruct(reader);
	reader.line().set(crt::malloc(size).as<char>());
	if (!reader.line().get()) return 4;
	reader.field().set(crt::malloc(size).as<char>());
	return reader.field().get() ? 0 : 4;
}
// The reader's release of its file and buffers, which its destructors call.
uint32_t civ3::engine::text_reader_base_destruct(const civ3::TextReader reader) {
	text_reader_close(reader);
	if (reader.line().get()) {
		crt::free(civ3::gaddr<void>(reader.line().get()));
		reader.line() = nullptr;
	}
	if (reader.field().get()) {
		crt::free(civ3::gaddr<void>(reader.field().get()));
		reader.field() = nullptr;
	}
	return 0;
}
// The deleting destructor (slot 0): the reader's vtable put back, its
// release, then the block freed where the flags' bit 0 asks.
TextReader civ3::engine::text_reader_delete(TextReader reader, uint32_t flags) {
	reader.vtable() = CIV3_VTABLE(text_reader_vtable);
	text_reader_base_destruct(reader);
	if (flags & 1) crt::operator_delete(reader.ptr());
	return reader;
}
// The global reader's constructor allocates its line and field buffers.
TextReader civ3::engine::text_reader_construct_sized(TextReader reader, uint32_t size) {
	reader.name()[0] = 0;
	reader.next() = nullptr;
	reader.stream() = nullptr;
	reader.line() = nullptr;
	reader.field() = nullptr;
	reader.vtable() = CIV3_VTABLE(text_reader_vtable);
	text_reader_init(reader, size);
	return reader;
}
// read_field(): the line from `next` up to a comma or its end, trimmed, in
// the field buffer, which it returns; `next` goes on past the comma.
gaddr<char> civ3::engine::text_reader_read_field(TextReader reader) {
	const gaddr<char> next = reader.next().get();
	const gaddr<char> field = reader.field().get();
	const char* const from = chars(next);
	char* const to = chars(field);
	int32_t offset = 0;
	char character = from[offset];
	while (character && character != ',') {
		to[offset++] = character;
		character = from[offset];
	}
	to[offset] = 0;
	if (from[offset]) ++offset;
	reader.next().set(next + offset);
	string_trim(field);
	return field;
}
// The labels keep their text as copies in the global string pool.
gaddr<char> civ3::engine::text_reader_read_line_pooled(TextReader reader) {
	const gaddr<const char> line = text_reader_read_line(reader);
	return string_pool_add(the_text_buffer(), line);
}
gaddr<char> civ3::engine::text_reader_read_field_pooled(TextReader reader) {
	const gaddr<char> field = text_reader_read_field(reader);
	return string_pool_add(the_text_buffer(), field.as<const char>());
}
uint32_t civ3::engine::text_reader_read_number(TextReader reader) {
	const gaddr<char> field = text_reader_read_field(reader);
	return parse_engine_number(field);
}
uint32_t civ3::engine::text_reader_read_bits(TextReader reader) {
	const gaddr<char> field = text_reader_read_field(reader);
	return parse_binary(field);
}
int32_t civ3::engine::text_close() {
	return text_reader_close(the_text_reader());
}
gaddr<char> civ3::engine::text_read_line_pooled() {
	return text_reader_read_line_pooled(the_text_reader());
}
gaddr<char> civ3::engine::text_read_field() {
	return text_reader_read_field(the_text_reader());
}
gaddr<char> civ3::engine::text_read_field_pooled() {
	return text_reader_read_field_pooled(the_text_reader());
}
uint32_t civ3::engine::text_read_number() {
	return text_reader_read_number(the_text_reader());
}
uint32_t civ3::engine::text_read_bits() {
	return text_reader_read_bits(the_text_reader());
}
// The global reader's static constructor, with buffers of 0x200 bytes, and
// its destructor at exit.
int32_t civ3::engine::text_reader_global_init() {
	text_reader_global_construct();
	return text_reader_global_register();
}
TextReader civ3::engine::text_reader_global_construct() {
	return text_reader_construct_sized(the_text_reader(), 0x200);
}
int32_t civ3::engine::text_reader_global_register() {
	return platform::lifetime::on_exit(&text_reader_global_destruct);
}
void civ3::engine::text_reader_global_destruct() {
	const TextReader reader = the_text_reader();
	reader.vtable() = CIV3_VTABLE(text_reader_vtable);
	text_reader_base_destruct(reader);
}
// The preferences' static initialization at 0x0060e600 and 0x0060e620
// captures the buffers allocated by the global reader's constructor.
gaddr<char> civ3::engine::prefs_value_init() {
	const gaddr<char> line = the_text_reader().line().get();
	civ3::prefs_value().set(line);
	return line;
}
gaddr<char> civ3::engine::prefs_value2_init() {
	const gaddr<char> field = the_text_reader().field().get();
	prefs_value2().set(field);
	return field;
}
// ------------------------------------------------------------ the key indexes

civ3::TextIndex civ3::engine::text_index_construct(const civ3::TextIndex index) {
	civ3::engine::arena_construct(index.arena());
	index.vtable() = CIV3_VTABLE(text_index_vtable);
	index.count() = 0;
	index.name()[0] = 0;
	return index;
}
void civ3::engine::text_index_destruct(const civ3::TextIndex index) {
	index.vtable() = CIV3_VTABLE(text_index_vtable);
	index.count() = 0;
	index.name()[0] = 0;
	arena_destruct(index.arena());
}
TextIndex civ3::engine::text_index_delete(TextIndex index, uint32_t flags) {
	text_index_destruct(index);
	if (flags & 1) crt::operator_delete(index.ptr());
	return index;
}
// lookup(name, key): the offset that the index has for `key` (its `#`
// left off), if it is the index of the file `name` (".txt" added to a name
// without a dot), compared without case; -1 otherwise. The index has keys:
// its caller looks only in those whose count is not 0.
int32_t civ3::engine::text_index_lookup(TextIndex index, gaddr<const char> filename, gaddr<const char> key) {
	std::string name(chars(filename));
	if (name.find('.') == std::string::npos) name += ::civ3::source_literals::str_txt.get();
	if (!same_ignoring_case(name, index.name().view())) return -1;
	const char* const key_text = chars(key);
	const std::string_view wanted = key_text + (key_text[0] == '#');
	// Each entry: the key's offset in the file, then the key and its NUL.
	const uint8_t* entry = raw_bytes(index.arena().buffer().get());
	int32_t left = index.count();
	do {
		const char* const text = reinterpret_cast<const char*>(entry + sizeof(int32_t));
		if (same_ignoring_case(wanted, text)) return load<int32_t>(entry);
		entry = reinterpret_cast<const uint8_t*>(text + std::strlen(text) + 1);
	} while (--left != 0);
	return -1;
}
// The offset from the first nonempty index that has the key, or -1.
int32_t civ3::engine::text_index_find(gaddr<const char> name, gaddr<const char> key) {
	for (uint32_t k = 0; k < TextIndex::count_of; ++k) {
		const TextIndex index = the_text_indexes()[k];
		if (!index.count()) continue;
		const int32_t offset = text_index_lookup(index, name, key);
		if (offset >= 0) return offset;
	}
	return -1;
}
// The indexes' static constructor and their destructor at exit.
int32_t civ3::engine::text_indexes_init() {
	text_indexes_construct();
	return text_indexes_register();
}
uint32_t civ3::engine::text_indexes_construct() {
	return crt::eh_vector_constructor_iterator(the_text_indexes().ptr(), TextIndex::size, TextIndex::count_of, civ3::code_of<&text_index_construct>(), civ3::code_of<&text_index_destruct>());
}
int32_t civ3::engine::text_indexes_register() {
	return platform::lifetime::on_exit(&text_indexes_destruct);
}
void civ3::engine::text_indexes_destruct() {
	crt::eh_vector_destructor_iterator(the_text_indexes().ptr(), TextIndex::size, TextIndex::count_of, civ3::code_of<&text_index_destruct>());
}
// ------------------------------------------------------------ the string pool

civ3::StringPool civ3::engine::string_pool_construct(const civ3::StringPool pool) {
	civ3::engine::arena_construct(pool.arena());
	pool.arena().vtable() = CIV3_VTABLE(string_pool_vtable);
	pool.filled() = 0;
	return pool;
}
void civ3::engine::string_pool_destruct(StringPool pool) {
	arena_destruct(pool.arena());
}
StringPool civ3::engine::string_pool_delete(StringPool pool, uint32_t flags) {
	string_pool_destruct(pool);
	if (flags & 1) crt::operator_delete(pool.ptr());
	return pool;
}
uint32_t civ3::engine::string_pool_clear(StringPool pool) {
	arena_reset(pool.arena());
	pool.filled() = 0;
	return 0;
}
// 0x0060f5f0 reserves "-Nil-" at the start of each newly reset pool.
bool civ3::engine::string_pool_reset(StringPool pool, uint32_t size) {
	if (pool.filled()) string_pool_clear(pool);
	if (arena_resize(pool.arena(), size)) return true;
	string_pool_add(pool, ::source_literals::str_nil.ptr());
	pool.filled() = 1;
	return false;
}
gaddr<char> civ3::engine::string_pool_add(StringPool pool, gaddr<const char> text) {
	const uint32_t size = static_cast<uint32_t>(std::strlen(chars(text))) + 1;
	const gaddr<uint8_t> copy = arena_alloc(pool.arena(), static_cast<int32_t>(size));
	std::memmove(raw_bytes(copy), chars(text), size);
	return copy.as<char>();
}
// check_ptr(p): p if it is in the pool's buffer, past its start, the start
// for an address up to it, and 0 past its end.
civ3::gaddr<char> civ3::engine::text_buffer_check_ptr(StringPool pool, gaddr<const char> text) {
	const Arena arena = pool.arena();
	const gaddr<char> start = arena.buffer().get().as<char>();
	if (text <= start) return start;
	const gaddr<char> end = start + static_cast<uint32_t>(arena.size());
	return text <= end ? text.as<char>() : gaddr<char>(nullptr);
}
// The labels' array, which the label file's load allocates, freed.
void civ3::engine::text_labels_free() {
	const gaddr<void> labels = civ3::text_labels().get();
	if (labels) {
		crt::operator_delete(labels);
		civ3::text_labels() = nullptr;
	}
	text_label_count() = 0;
}
// 0x005506a0 caches the resolved path before it opens #LABELS, then
// allocates a pointer table for the file's pooled lines.
bool civ3::engine::labels_load() {
	constexpr uint32_t count = 0x362;
	const gaddr<char> path = civ3::paths::scenario_resolve(the_scenario(), ::civ3::source_literals::str_labels_txt.ptr(), true);
	FixedString<0x104>& loaded_path = loaded_labels_path();
	if (crt::same_ignoring_case(path, loaded_path.ptr())) return false;
	loaded_path.assign(chars(path));
	string_pool_reset(the_text_buffer(), 0xc320);
	text_labels_free();
	if (text_open(path.as<const char>(), ::source_literals::str_labels.ptr())) return true;
	text_label_count() = count;
	const gaddr<void> labels = crt::operator_new(sizeof(gaddr<const char>) * count);
	civ3::text_labels().set(labels.as<gaddr<const char>>());
	if (!labels) return true;
	for (uint32_t k = 0; k < text_label_count(); ++k) {
		const gaddr<char> line = text_read_line_pooled();
		civ3::text_labels()[k].set(line);
	}
	text_close();
	return false;
}
// The text buffer's static constructor and its destructor at exit.
int32_t civ3::engine::text_buffer_init() {
	text_buffer_construct();
	return text_buffer_register();
}
StringPool civ3::engine::text_buffer_construct() {
	return string_pool_construct(the_text_buffer());
}
int32_t civ3::engine::text_buffer_register() {
	return platform::lifetime::on_exit(&text_buffer_destruct);
}
void civ3::engine::text_buffer_destruct() {
	string_pool_destruct(the_text_buffer());
}
// Match the first keyword prefix in the image table's order (0x0060f6f0).
int32_t civ3::engine::script_keyword(gaddr<gaddr<char>> cursor) {
	if (!cursor) return -1;
	const proxy_t<gaddr<char>> next = deref(cursor);
	const gaddr<char> script = next.get();
	const auto words = image_strings::script_keywords();
	for (uint32_t k = 0; k < words.count; ++k) {
		const gaddr<const char> word = words[k].get();
		const uint32_t size = static_cast<uint32_t>(std::strlen(civ3::chars(word)));
		if (!crt::starts_ignoring_case(script, word, size)) continue;
		const gaddr<char> rest = script + static_cast<int32_t>(size);
		next.set(rest);
		string_trim(rest);
		return static_cast<int32_t>(k);
	}
	return -1;
}
