#pragma once

#include "civ3/globals.h"
#include "civ3/crt/runtime.h"
#include "civ3/engine/arena.h"
#include "civ3/exe_names.h"
#include "civ3/by_value.h"
#include "civ3/classes.h"
#include "civ3/text.h"

// How the engine finds and reads its files: the reader of the `#KEY`
// sections of the text files, through the C runtime's stream, and the file
// mapped into memory whole.
namespace civ3 {

// The text reader, 0x21c bytes: a text file open on a stream, read a line at a
// time into a buffer of its own. The game has one global reader
// (`text_reader`), which the thunks use, and makes others on the stack.
struct TextReader {
	// Its vtable: TextReader's virtual methods
	virtual Vtable class_vtable() const;
	Vtable vtable() const { return class_vtable(); }
	FixedString<0x104> name;           // 0x004, the file's name as open was given it, ".txt" added
	FixedString<0x104> path;           // 0x108, where the search path found it
	char* next;                  // 0x20c, where the field reader goes on in the line
	CrtFile* stream;             // 0x210, null while no file is open
	char* line;                  // 0x214, the line read, of the size init gave
	char* field;                 // 0x218, the field reader's copy of a field, as large
	CIV3_FIELDS(vtable, name, path, next, stream, line, field)

	// What fgets is asked for: a line of up to 0x1fe bytes and its NUL.
	static constexpr uint32_t line_max = 0x1ff;

	char* read_line();
	bool open(const char* name, const char* key);
	int32_t close();

	// No file, its name empty; with a size, its buffers made (the global
	// reader's).
	TextReader();
	explicit TextReader(uint32_t size);
	virtual ~TextReader();
	uint32_t init(uint32_t size);
	uint32_t release();
	TextReader* scalar_deleting_destructor(uint32_t flags);
	char* read_field();
	char* read_line_pooled();
	char* read_field_pooled();
	uint32_t read_number();
	uint32_t read_bits();
};

// One of the text files' key indexes (text_indexes, four of them), 0x124
// bytes: a file's name and the offsets of its keys, each an offset and the
// key after it in the arena's buffer. Nothing in the game fills them, so
// their counts stay 0.
struct TextIndex {
	// Its vtable: TextIndex's virtual methods
	virtual Vtable class_vtable() const;
	Vtable vtable() const { return class_vtable(); }
	FixedString<0x104> name;           // 0x004
	int32_t count;                     // 0x108, the keys
	Arena arena;                // 0x10c, its buffer at 0x114
	CIV3_FIELDS(vtable, name, count, arena)

	static const uint32_t size;
	static constexpr uint32_t count_of = 4;

	TextIndex();
	virtual ~TextIndex();
	TextIndex* scalar_deleting_destructor(uint32_t flags);
	int32_t lookup(const char* name, const char* key);
};
inline constexpr uint32_t TextIndex::size = sizeof(TextIndex);

// The string pool, an arena that keeps copies of strings, 0x1c bytes; the
// game's one is text_buffer, which holds the labels.
struct StringPool : Arena {
	// The arena base: 0x00, a string pool extends the arena
	const Arena& arena() const { return *this; }
	Vtable class_vtable() const override;
	uint32_t filled;                   // 0x18, 1 once reset has given it a buffer
	CIV3_FIELDS(arena, filled)

	StringPool();
	StringPool* scalar_deleting_destructor(uint32_t flags);
	uint32_t clear();
	bool reset(uint32_t size);
	char* add(const char* text);
	char* check_ptr(const char* text);
};
// Original StringPool.arena = 0.

// The engine's mapped file (0x0062ae90), 0x14 bytes: a file mapped
// into memory whole, read-only. Its methods are platform::file's: open maps
// read-only, create a zero-filled writable view flushed on close.
struct MappedFile {
	// Its vtable: its slot 0 the scalar deleting destructor
	virtual Vtable class_vtable() const;
	Vtable vtable() const { return class_vtable(); }
	uint8_t* view;               // 0x04, the file's bytes, or null
	uint32_t handle;                   // 0x08, the file's, INVALID_HANDLE_VALUE (-1) while none is open
	uint32_t file_size;                // 0x10, the file's when it was opened
	CIV3_FIELDS(vtable, view, handle, file_size)
	virtual uint32_t delete_file(uint32_t);

	// open(path, sequential): non-zero for a file read from start to end,
	// FILE_FLAG_SEQUENTIAL_SCAN, rather than FILE_FLAG_RANDOM_ACCESS, a hint
	// that the platform has no use for.
	static constexpr uint32_t sequential = 1;
	static const uint32_t size;

	MappedFile();
	virtual ~MappedFile();
	MappedFile* scalar_deleting_destructor(uint32_t flags);
	uint8_t* open(const char* path, uint32_t sequential);
	uint8_t* create(const char* path, uint32_t size, uint32_t sequential);
	void close();
};
inline constexpr uint32_t MappedFile::size = sizeof(MappedFile);

} // namespace civ3

namespace civ3::engine {

void search_path_set_folder(const char* folder);
char* search_path_find(const char* name);
CrtFile* search_path_fopen(const char* name, const char* mode);
bool text_open(const char* name, const char* key);
char* text_read_line();
int32_t text_close();
char* string_strip_newline(char* text);
char* string_trim_start(char* text);
uint32_t string_trim_end(char* text);
char* string_trim(char* text);

} // namespace civ3::engine
