// How the engine finds and reads its files (docs/re/engine.md, "Text files,
// search paths and mapped files"): the reader of the `#KEY` sections of the
// text files, the C runtime's stream it reads through, and the file mapped
// into memory whole.
#pragma once

#include "civ3/native.h"
#include "civ3/view.h"

namespace civ3 {

// The C runtime's FILE, as far as the reader looks at it.
struct CrtFileLayout {
	static constexpr bool partial = true;

	gaddr<char> ptr;                   // 0x00
	int32_t cnt;                       // 0x04
	gaddr<char> base;                  // 0x08
	uint32_t flag;                     // 0x0c, CrtFile::eof among others
};
static_assert(offsetof(CrtFileLayout, flag) == 0x0c);
static_assert(sizeof(CrtFileLayout) <= 0x20);

struct CrtFile : View<CrtFile, CrtFileLayout> {
	using View::View;
	CIV3_FIELDS(flag)

	// _IOEOF: a read has reached the end of the file.
	static constexpr uint32_t eof = 0x10;
};

// The text reader, 0x21c bytes: a text file open on a stream, read a line at a
// time into a buffer of its own. The game has one global reader
// (`text_reader`), which the thunks use, and makes others on the stack.
struct TextReaderLayout {
	uint32_t vtable;                   // 0x000, globals::text_reader_vtable
	char name[0x104];                  // 0x004, the file's name as open was given it, ".txt" added
	char path[0x104];                  // 0x108, where the search path found it
	gaddr<char> next;                  // 0x20c, where the field reader goes on in the line
	gaddr<CrtFile> stream;             // 0x210, null while no file is open
	gaddr<char> line;                  // 0x214, the line read, of the size init gave
	gaddr<char> field;                 // 0x218, the field reader's copy of a field, as large
};
static_assert(offsetof(TextReaderLayout, name) == 0x004);
static_assert(offsetof(TextReaderLayout, path) == 0x108);
static_assert(offsetof(TextReaderLayout, next) == 0x20c);
static_assert(offsetof(TextReaderLayout, stream) == 0x210);
static_assert(offsetof(TextReaderLayout, line) == 0x214);
static_assert(offsetof(TextReaderLayout, field) == 0x218);
static_assert(sizeof(TextReaderLayout) == 0x21c);

struct TextReader : View<TextReader, TextReaderLayout> {
	using View::View;
	CIV3_FIELDS(vtable, name, path, next, stream, line, field)

	// What fgets is asked for: a line of up to 0x1fe bytes and its NUL.
	static constexpr uint32_t line_max = 0x1ff;
};

// The engine's mapped file (Steam 0x0064dd70), 0x14 bytes: a file mapped
// into memory whole, read-only.
struct MappedFileLayout {
	uint32_t vtable;                   // 0x00, its slot 0 the scalar deleting destructor
	gaddr<uint8_t> view;               // 0x04, the file's bytes, or null
	uint32_t handle;                   // 0x08, the file's, INVALID_HANDLE_VALUE (-1) while none is open
	uint32_t mapping;                  // 0x0c, the file mapping's (the platform's view), or 0
	uint32_t file_size;                // 0x10, the file's when it was opened
};
static_assert(offsetof(MappedFileLayout, view) == 0x04);
static_assert(offsetof(MappedFileLayout, handle) == 0x08);
static_assert(offsetof(MappedFileLayout, mapping) == 0x0c);
static_assert(offsetof(MappedFileLayout, file_size) == 0x10);
static_assert(sizeof(MappedFileLayout) == 0x14);

struct MappedFile : View<MappedFile, MappedFileLayout> {
	using View::View;
	CIV3_FIELDS(vtable, view, handle, mapping, file_size)

	// open(path, sequential): non-zero for a file read from start to end,
	// FILE_FLAG_SEQUENTIAL_SCAN, rather than FILE_FLAG_RANDOM_ACCESS, a hint
	// that the platform has no use for.
	static constexpr uint32_t sequential = 1;
	static constexpr uint32_t size = 0x14;
};

// The mapped file's methods (civ3/engine/files.cpp), on the platform's files
// and views (platform/file.h), which have no file mapping of their own: the
// mapping field holds the view too, which nothing reads. open maps the file that the search path finds (or
// `path`) whole, read-only; create makes the file, `size` bytes of zeros,
// whose view close writes back. Each returns the view, or null with nothing
// open; size is the file's, or -1. Close and the destructor return nothing:
// the originals' eax (1 or 0 for a file closed, and without one Steam's
// `this` and GOG's -1) is read by none of their callers in either release.
namespace engine {
MappedFile mapped_file_construct(rc::Cpu& c, MappedFile file);
void mapped_file_destruct(rc::Cpu& c, MappedFile file);
gaddr<uint8_t> mapped_file_open(rc::Cpu& c, MappedFile file, gaddr<const char> path, uint32_t sequential);
gaddr<uint8_t> mapped_file_create(rc::Cpu& c, MappedFile file, gaddr<const char> path, uint32_t size,
                                  uint32_t sequential);
void mapped_file_close(rc::Cpu& c, MappedFile file);
uint32_t mapped_file_size(rc::Cpu& c, MappedFile file);
gaddr<uint8_t> mapped_file_view(rc::Cpu& c, MappedFile file);
} // namespace engine

} // namespace civ3

CIV3_NATIVE(thiscall, civ3::engine::mapped_file_construct, mapped_file_construct);
CIV3_NATIVE(thiscall, civ3::engine::mapped_file_destruct, mapped_file_destruct);
CIV3_NATIVE(thiscall, civ3::engine::mapped_file_open, mapped_file_open);
CIV3_NATIVE(thiscall, civ3::engine::mapped_file_create, mapped_file_create);
CIV3_NATIVE(thiscall, civ3::engine::mapped_file_close, mapped_file_close);
CIV3_NATIVE(thiscall, civ3::engine::mapped_file_size, mapped_file_size);
CIV3_NATIVE(thiscall, civ3::engine::mapped_file_view, mapped_file_view);
