// How the engine finds and reads its files (docs/re/engine.md, "Text files,
// search paths and mapped files"): the search path that a file's name is
// looked for along, the reader of the `#KEY` sections of the text files, and
// the file mapped into memory whole.
//
// The reader keeps the original's text handling, which players' mods depend
// on: a section starts at the line that is `#` and the key once trimmed,
// compared without case; lines are read with fgets into a buffer of 0x1ff
// bytes, so that a longer line goes on as the next one, then lose their last
// newline and the white space at both ends (isspace's: space, tab, LF, VT, FF
// and CR); and a search goes from where the reader is, round to the start
// only if the file was open already or the key's offset was known.
//
// The compiler inlined strlen, strcpy and strcat as string instructions,
// whose results some of its functions return.

#include "civ3/crt/runtime.h"
#include "civ3/engine/files.h"
#include "civ3/override.h"
#include "platform/file.h"

#include <cctype>
#include <cstring>
#ifdef _WIN32
// The UCRT's names for them; both fold ASCII only in the C locale.
#define strcasecmp _stricmp
#define strncasecmp _strnicmp
#else
#include <strings.h>
#endif

namespace {

uint8_t rd8(const rc::Cpu& c, uint32_t a) { return rc::rd8(c.mem, a); }
void wr8(rc::Cpu& c, uint32_t a, uint32_t v) { rc::wr8(c.mem, a, static_cast<uint8_t>(v)); }
void wr32(rc::Cpu& c, uint32_t a, uint32_t v) { rc::wr32(c.mem, a, v); }
uint32_t length(const rc::Cpu& c, uint32_t s) { return static_cast<uint32_t>(std::strlen(civ3::ptr(c, s))); }
// isspace's set in the C locale: space, tab, LF, VT, FF and CR.
bool space(const rc::Cpu& c, uint32_t at) { return std::isspace(rd8(c, at)); }
// Where the last LF in s is, or 0.
uint32_t last_newline(const rc::Cpu& c, uint32_t s) {
	const char* lf = std::strrchr(civ3::ptr(c, s), '\n');
	return lf ? civ3::addr(c, lf) : 0;
}

namespace crt = civ3::crt;
namespace file = platform::file;

using civ3::CrtFile;
using civ3::MappedFile;
using civ3::TextReader;

// The mapped file's handle while it has none (INVALID_HANDLE_VALUE).
constexpr uint32_t invalid_handle = 0xffffffff;

// Whether the file at `path` is there: the search path's test, which the
// original makes with FindFirstFileA, whose wildcards the game's names never
// have.
bool exists(rc::Cpu& c, uint32_t path) { return file::attributes(c, path).error == file::Error::none; }

constexpr uint32_t search_buffer = civ3::globals::search_path_buffer;
// The reader's name and path, whose addresses its open passes on.
constexpr uint32_t name_field = offsetof(civ3::TextReaderLayout, name);
constexpr uint32_t path_field = offsetof(civ3::TextReaderLayout, path);

bool at_eof(const rc::Cpu& c, uint32_t stream) { return CrtFile(c, stream).flag() & CrtFile::eof; }

} // namespace

CIV3_HAND_WRITTEN(fopen);
CIV3_HAND_WRITTEN(fseek);
CIV3_HAND_WRITTEN(rewind);
CIV3_HAND_WRITTEN(fgets);
CIV3_HAND_WRITTEN(text_index_find);
CIV3_RECOMPILED(debug_trace);
CIV3_HAND_WRITTEN(search_path_find);
CIV3_HAND_WRITTEN(search_path_fopen);
CIV3_HAND_WRITTEN(text_reader_close);
CIV3_HAND_WRITTEN(text_reader_open);
CIV3_HAND_WRITTEN(text_reader_read_line);
CIV3_HAND_WRITTEN(string_strip_newline);
CIV3_HAND_WRITTEN(string_trim);
CIV3_HAND_WRITTEN(string_trim_end);
CIV3_HAND_WRITTEN(string_trim_start);

// ------------------------------------------------------------ mapped files

civ3::MappedFile civ3::engine::mapped_file_construct(rc::Cpu&, MappedFile file) {
	file.vtable() = civ3::globals::mapped_file_vtable;
	file.view() = nullptr;
	file.handle() = invalid_handle;
	file.mapping() = 0;
	return file;
}

void civ3::engine::mapped_file_destruct(rc::Cpu& c, MappedFile file) {
	file.vtable() = civ3::globals::mapped_file_vtable;
	civ3::direct<mapped_file_close>(c, file);
}

// The deleting destructor (its vtable's slot 0): destroyed, and freed for
// flag 1.
CIV3_THISCALL(mapped_file_delete, 1) {
	const civ3::MappedFile file(c, c.ecx);
	civ3::direct<civ3::engine::mapped_file_destruct>(c, file);
	if (A(0) & 1) civ3::direct<civ3::crt::operator_delete>(c, civ3::gaddr<void>(file.addr));
	return file.addr;
}

// open(path, sequential): what it had closed, the file found along the
// search path (or `path` itself) opened and mapped.
civ3::gaddr<uint8_t> civ3::engine::mapped_file_open(rc::Cpu& c, MappedFile file, gaddr<const char> path, uint32_t) {
	civ3::direct<mapped_file_close>(c, file);
	uint32_t found = civ3::call(c, civ3_search_path_find, {path.addr});
	if (!found) found = path.addr;
	const file::Opened f = file::open(c, found, file::reading, file::Disposition::open_existing);
	if (f.error != file::Error::none) return 0u;
	file.handle() = f.handle;
	const file::View v = file::map(c, f.handle, false);
	if (v.error != file::Error::none) {
		civ3::direct<mapped_file_close>(c, file);
		return 0u;
	}
	file.view().set(v.address);
	file.mapping() = v.address;
	// The original asks GetFileSize: -1 where it fails.
	const file::Position p = file::size(c, f.handle);
	file.file_size() = p.error == file::Error::none ? static_cast<uint32_t>(p.offset) : 0xffffffff;
	return v.address;
}

// create(path, size, sequential): the file made, `size` bytes long, and
// mapped for writing, its view zeroed.
// The size is kept before the file is made.
civ3::gaddr<uint8_t> civ3::engine::mapped_file_create(rc::Cpu& c, MappedFile file, gaddr<const char> path,
                                                      uint32_t size, uint32_t) {
	civ3::direct<mapped_file_close>(c, file);
	file.file_size() = size;
	const file::Opened f =
		file::open(c, path.addr, file::reading | file::writing, file::Disposition::create_always);
	if (f.error != file::Error::none) return 0u;
	file.handle() = f.handle;
	// The original sets the end of the file at the size, whether that works
	// or not, and maps what the file then holds.
	const auto fail = [&] {
		civ3::direct<mapped_file_close>(c, file);
		return gaddr<uint8_t>(0u);
	};
	// SetFilePointer's offset without its high dword is signed.
	if (file::seek(c, f.handle, static_cast<int32_t>(size), file::Origin::begin).error != file::Error::none)
		return fail();
	file::truncate(c, f.handle);
	if (file::seek(c, f.handle, 0, file::Origin::begin).error != file::Error::none) return fail();
	const file::View v = file::map(c, f.handle, true);
	if (v.error != file::Error::none) return fail();
	file.view().set(v.address);
	file.mapping() = v.address;
	std::memset(civ3::ptr(c, v.address), 0, size);
	RC_AUDIT_WRITE(v.address, size);
	return v.address;
}

// The view unmapped (and written back, if it was made by create), and the
// file closed.
void civ3::engine::mapped_file_close(rc::Cpu& c, MappedFile file) {
	if (const uint32_t view = file.view().get()) {
		file::unmap(c, view);
		file.view() = nullptr;
	}
	file.mapping() = 0;
	if (file.handle() == invalid_handle) return;
	file::close(c, file.handle());
	file.handle() = invalid_handle;
}

CIV3_ADAPTER(mapped_file_construct, civ3::engine::mapped_file_construct);
CIV3_ADAPTER(mapped_file_destruct, civ3::engine::mapped_file_destruct);
CIV3_ADAPTER(mapped_file_open, civ3::engine::mapped_file_open);
CIV3_ADAPTER(mapped_file_create, civ3::engine::mapped_file_create);
CIV3_ADAPTER(mapped_file_close, civ3::engine::mapped_file_close);

// The reader's constructor: no file, its name empty.
CIV3_THISCALL(text_reader_construct, 0) {
	const TextReader reader(c, c.ecx);
	reader.vtable() = civ3::globals::text_reader_vtable;
	wr8(c, reader.addr + name_field, 0);
	reader.next() = nullptr;
	reader.stream() = nullptr;
	reader.line() = nullptr;
	reader.field() = nullptr;
	return reader.addr;
}

// ------------------------------------------------------------ strings

// strip_newline(s): the last LF in s cut off, with what follows it.
CIV3_CDECL(string_strip_newline) {
	const uint32_t lf = last_newline(c, A(0));
	if (lf) wr8(c, lf, 0);
	return lf;
}

// trim_end(s): white space cut off s's end, from its last byte back while it
// is a space. Of an empty string that is the byte before it, and the bytes
// before that while they are.
CIV3_CDECL(string_trim_end) {
	const uint32_t s = A(0);
	uint32_t p = s + length(c, s) - 1;
	while (space(c, p)) wr8(c, p--, 0);
	return 0;
}

// trim(s): both ends.
CIV3_CDECL(string_trim) {
	const uint32_t s = A(0);
	civ3::call(c, civ3_string_trim_end, {s});
	return civ3::call(c, civ3_string_trim_start, {s});
}

// ------------------------------------------------------------ the text reader

// read_line(): the next line, trimmed, which `next` then points to; an
// empty line once a read fails, and null once the reader is at the end. A
// line of more than 0x1fe bytes goes on as the next one.
CIV3_THISCALL(text_reader_read_line, 0) {
	const TextReader reader(c, c.ecx);
	if (at_eof(c, reader.stream().get())) {
		wr8(c, reader.line().get(), 0);
		return 0;
	}
	if (!civ3::direct<civ3::crt::fgets>(c, reader.line().get(), TextReader::line_max, reader.stream().get()).addr) {
		wr8(c, reader.line().get(), 0);
		return reader.line().get();
	}
	civ3::call(c, civ3_string_strip_newline, {reader.line().get()});
	civ3::call(c, civ3_string_trim, {reader.line().get()});
	reader.next().set(reader.line().get());
	return reader.line().get();
}

// The global reader's open(name, key).
CIV3_CDECL(text_open) { return civ3::call_method(c, civ3_text_reader_open, civ3::globals::text_reader, {A(0), A(1)}); }

// The global reader's read_line().
CIV3_CDECL(text_read_line) { return civ3::call_method(c, civ3_text_reader_read_line, civ3::globals::text_reader); }


namespace {

// strcat(dst, src) as the compiler inlines it: src's bytes counted, with the NUL, then
// copied to dst's end forwards, a dword at a time and then the bytes left.
void inline_strcat(rc::Cpu& c, uint32_t dst, uint32_t src) {
	civ3::copy_forward(c, dst + length(c, dst), src, length(c, src) + 1);
}

// strcpy(dst, src) as the compiler inlines it: a byte at a time, forwards. Returns
// where it stopped reading, one past the NUL.
uint32_t inline_strcpy(rc::Cpu& c, uint32_t dst, uint32_t src) {
	uint8_t b;
	do {
		b = rd8(c, src++);
		wr8(c, dst++, b);
	} while (b);
	return src;
}

} // namespace

// ------------------------------------------------------------ strings

// trim_start(s): the white space at s's start cut off, the rest moved to the
// start by an inlined strcpy; returns where that stopped reading, or 0
// without white space.
CIV3_CDECL(string_trim_start) {
	const uint32_t s = A(0);
	if (!space(c, s)) return 0;
	uint32_t p = s + 1;
	while (space(c, p)) ++p;
	return inline_strcpy(c, s, p);
}

// ------------------------------------------------------------ the search path

// find(name): where the file `name` is, in the search buffer, or 0: a name
// with a drive is taken as it is, if it exists; others are looked for in the
// search folder (if set), the base folder and the last folder (if set), in
// turn. The buffer itself is taken as found. The string functions are
// inlined.
CIV3_CDECL(search_path_find) {
	const uint32_t name = A(0);
	if (!name) return 0;
	if (name == search_buffer) return search_buffer;
	if (rd8(c, name + 1) == ':') {
		wr8(c, search_buffer, 0);
		inline_strcat(c, search_buffer, name);
		return exists(c, search_buffer) ? search_buffer : 0;
	}
	const auto found_in = [&](uint32_t dir) {
		wr8(c, search_buffer, 0);
		inline_strcat(c, search_buffer, dir);
		inline_strcat(c, search_buffer, name);
		return exists(c, search_buffer);
	};
	if (rd8(c, civ3::globals::search_path_folder) && found_in(civ3::globals::search_path_folder)) return search_buffer;
	if (found_in(civ3::globals::search_path_base)) return search_buffer;
	return rd8(c, civ3::globals::search_path_last) && found_in(civ3::globals::search_path_last) ? search_buffer : 0;
}

// set_folder(folder): the search folder set to `folder`, after the base
// folder where `folder` has no drive and does not start at the root, or
// cleared where there is none. The string functions are inlined; the result
// is what eax held, which no caller reads.
CIV3_CDECL(search_path_set_folder) {
	const uint32_t folder = A(0);
	wr8(c, civ3::globals::search_path_folder, 0);
	if (!folder) return c.eax;
	if (!std::strchr(civ3::ptr(c, folder), ':') && rd8(c, folder) != '\\')
		inline_strcat(c, civ3::globals::search_path_folder, civ3::globals::search_path_base);
	inline_strcat(c, civ3::globals::search_path_folder, folder);
	return c.eax;
}

// fopen(name, mode) of where the search path finds the file, or of the name
// itself: the name in its argument's slot replaced, and a jump to fopen,
// which takes its arguments from there.
CIV3_CDECL(search_path_fopen) {
	const uint32_t name = A(0);
	const uint32_t path = civ3::call(c, civ3_search_path_find, {name});
	wr32(c, c.esp + 4, path ? path : name);
	const uint32_t esp = c.esp;
	civ3_fopen(c);
	c.esp = esp;
	return c.eax;
}

// ------------------------------------------------------------ the text reader

// close(): the file closed, if one is open; returns what fclose returns, or
// 0 without a file.
CIV3_THISCALL(text_reader_close, 0) {
	const TextReader reader(c, c.ecx);
	const uint32_t stream = reader.stream().get();
	if (!stream) return 0;
	const uint32_t r = civ3::direct<civ3::crt::fclose>(c, stream);
	reader.stream() = nullptr;
	return r;
}

// open(name, key): 0 once the reader is at the line `#key`, which `next`
// then points to (or at once without a key), else 1. A name that is not the
// one open (compared without case as far as the name goes, so that a prefix
// of it is the same) is opened, with ".txt" added if it has no dot. The search
// starts where the reader is, or at the key's offset in the key indexes; it
// goes round from the start once if the file was open already or the offset
// was known, and else stops at the end, which closes the file only if a read
// fails short of it. The key's line is compared as it is when it ends the
// file without a newline. The key's buffer is in the frame, where a long key
// runs past it into the return address and the arguments, and the calls are
// below it.
CIV3_THISCALL(text_reader_open, 2) {
	constexpr uint32_t depth = 0x50;
	const TextReader reader(c, c.ecx);
	const uint32_t name = A(0), key = A(1);
	const uint32_t key_buffer = c.esp - depth;
	bool found = false;
	const uint32_t own_name = reader.addr + name_field;
	const bool other_name =
		name && strncasecmp(civ3::ptr(c, name), civ3::ptr(c, own_name), length(c, name)) != 0;
	if (other_name || !reader.stream().get()) {
		if (other_name) {
			inline_strcpy(c, own_name, name);
			if (!std::strchr(civ3::ptr(c, own_name), '.')) inline_strcat(c, own_name, civ3::globals::str_txt);
			c.ecx = reader.addr;
			civ3::call_at(c, depth, civ3_text_reader_close);
		}
		const uint32_t stream = civ3::call_at(c, depth, civ3_search_path_fopen, {own_name, civ3::globals::str_rt});
		reader.stream().set(stream);
		if (!stream) return 1;
		inline_strcpy(c, reader.addr + path_field, search_buffer);
	} else {
		found = true;
	}
	if (!key) return 0;
	inline_strcpy(c, key_buffer, civ3::globals::str_hash);
	inline_strcat(c, key_buffer, key);
	const uint32_t offset = civ3::call_at(c, depth, civ3_text_index_find, {own_name, key});
	if (static_cast<int32_t>(offset) >= 0) {
		civ3::call_at(c, depth, civ3_debug_trace, {civ3::globals::str_seeking_to, key, offset, 0, 0});
		civ3::direct_at<civ3::crt::fseek>(c, depth, reader.stream().get(), offset, 0);
		found = true;
	}
	const auto stream = [&] { return reader.stream().get(); };
	for (;;) {
		if (at_eof(c, stream())) {
			if (!found) return 1;
			found = false;
			civ3::direct_at<civ3::crt::rewind>(c, depth, stream());
		}
		if (!civ3::direct_at<civ3::crt::fgets>(c, depth, reader.line().get(), TextReader::line_max, stream()).addr &&
		    !at_eof(c, stream())) {
			c.ecx = reader.addr;
			civ3::call_at(c, depth, civ3_text_reader_close);
			return 1;
		}
		if (!at_eof(c, stream())) {
			civ3::call_at(c, depth, civ3_string_strip_newline, {reader.line().get()});
			civ3::call_at(c, depth, civ3_string_trim, {reader.line().get()});
		}
		if (!strcasecmp(civ3::ptr(c, key_buffer), civ3::ptr(c, reader.line().get()))) break;
	}
	reader.next().set(reader.line().get());
	return 0;
}

