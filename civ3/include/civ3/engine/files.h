#pragma once

#include "civ3/guest/bytes.h"

#include "civ3/guest/virtual.h"
#include "civ3/crt/runtime.h"
#include "civ3/engine/arena.h"
#include "civ3/guest/override.h"
#include "civ3/guest/native.h"
#include "civ3/guest/view.h"

// How the engine finds and reads its files: the reader of the `#KEY`
// sections of the text files, through the C runtime's stream, and the file
// mapped into memory whole.
namespace civ3 {

// The text reader, 0x21c bytes: a text file open on a stream, read a line at a
// time into a buffer of its own. The game has one global reader
// (`text_reader`), which the thunks use, and makes others on the stack.
struct TextReaderLayout {
	vptr vtable;                       // 0x000, TextReader's virtual methods
	char name[0x104];                  // 0x004, the file's name as open was given it, ".txt" added
	char path[0x104];                  // 0x108, where the search path found it
	gaddr<char> next;                  // 0x20c, where the field reader goes on in the line
	gaddr<CrtFile> stream;             // 0x210, null while no file is open
	gaddr<char> line;                  // 0x214, the line read, of the size init gave
	gaddr<char> field;                 // 0x218, the field reader's copy of a field, as large
};
struct TextReader : View<TextReader, TextReaderLayout> {
	using View::View;
	CIV3_FIELDS(vtable, name, path, next, stream, line, field)

	// What fgets is asked for: a line of up to 0x1fe bytes and its NUL.
	static constexpr uint32_t line_max = 0x1ff;
};

CIV3_GLOBAL(the_text_reader, text_reader, TextReader);

// One of the text files' key indexes (text_indexes, four of them), 0x124
// bytes: a file's name and the offsets of its keys, each an offset and the
// key after it in the arena's buffer. Nothing in the game fills them, so
// their counts stay 0.
struct TextIndexLayout {
	vptr vtable;                       // 0x000, TextIndex's virtual methods
	char name[0x104];                  // 0x004
	int32_t count;                     // 0x108, the keys
	embed<Arena> arena;                // 0x10c, its buffer at 0x114
};
struct TextIndex : View<TextIndex, TextIndexLayout> {
	using View::View;
	CIV3_FIELDS(vtable, name, count, arena)

	static constexpr uint32_t size = sizeof(TextIndexLayout);
	static constexpr uint32_t count_of = 4;
};

CIV3_GLOBAL(the_text_indexes, text_indexes, embed<TextIndex>[TextIndex::count_of]);

// The string pool, an arena that keeps copies of strings, 0x1c bytes; the
// game's one is text_buffer, which holds the labels.
struct StringPoolLayout {
	embed<Arena> arena;                // 0x00, a string pool extends the arena
	uint32_t filled;                   // 0x18, 1 once reset has given it a buffer
};
// Original StringPoolLayout.arena = 0.
struct StringPool : View<StringPool, StringPoolLayout> {
	using View::View;
	CIV3_FIELDS(arena, filled)
};

CIV3_GLOBAL(the_text_buffer, text_buffer, StringPool);
CIV3_GLOBAL(temp_str, temp_str, char[0x1000]);
inline void temp_append(gaddr<const char> text) { bytes_of(temp_str()).strcat(Bytes(text)); }
inline void temp_append(const char* text) { bytes_of(temp_str()).strcat(text); }

// The engine's mapped file (0x0062ae90), 0x14 bytes: a file mapped
// into memory whole, read-only.
struct MappedFileLayout {
	vptr vtable;                       // 0x00, its slot 0 the scalar deleting destructor
	gaddr<uint8_t> view;               // 0x04, the file's bytes, or null
	uint32_t handle;                   // 0x08, the file's, INVALID_HANDLE_VALUE (-1) while none is open
	uint32_t file_size;                // 0x10, the file's when it was opened
};

struct MappedFile : View<MappedFile, MappedFileLayout> {
	using View::View;
	CIV3_FIELDS(vtable, view, handle, file_size)
	CIV3_VIRTUAL(delete_file, 0, uint32_t(uint32_t))

	// open(path, sequential): non-zero for a file read from start to end,
	// FILE_FLAG_SEQUENTIAL_SCAN, rather than FILE_FLAG_RANDOM_ACCESS, a hint
	// that the platform has no use for.
	static constexpr uint32_t sequential = 1;
	static constexpr uint32_t size = sizeof(MappedFileLayout);
};

// MappedFile methods backed by platform::file: open maps read-only, create allocates a
// zero-filled writable view flushed on close.
namespace engine {
MappedFile mapped_file_construct(MappedFile file);
void mapped_file_destruct(MappedFile file);
MappedFile mapped_file_delete(MappedFile file, uint32_t flags);
gaddr<uint8_t> mapped_file_open(MappedFile file, gaddr<const char> path, uint32_t sequential);
gaddr<uint8_t> mapped_file_create(MappedFile file, gaddr<const char> path, uint32_t size, uint32_t sequential);
void mapped_file_close(MappedFile file);
} // namespace engine

} // namespace civ3

namespace civ3::engine {

civ3::TextReader text_reader_construct(civ3::TextReader reader);
gaddr<char> text_reader_read_line(civ3::TextReader reader);
void search_path_set_folder(gaddr<const char> folder);
gaddr<char> search_path_find(gaddr<const char> name);
gaddr<CrtFile> search_path_fopen(gaddr<const char> name, gaddr<const char> mode);
bool text_reader_open(TextReader reader, gaddr<const char> name, gaddr<const char> key);
bool text_open(gaddr<const char> name, gaddr<const char> key);
gaddr<char> text_read_line();
int32_t text_close();
gaddr<char> string_strip_newline(gaddr<char> text);
gaddr<char> string_trim_start(gaddr<char> text);
uint32_t string_trim_end(gaddr<char> text);
gaddr<char> string_trim(gaddr<char> text);
int32_t text_reader_close(civ3::TextReader reader);

} // namespace civ3::engine
