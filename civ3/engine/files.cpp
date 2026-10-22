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
// GOG's compiler inlined strlen, strcpy and strcat as string instructions,
// whose results some of its functions return.

#include "civ3/crt/runtime.h"
#include "civ3/engine/files.h"
#include "civ3/override.h"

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

using civ3::CrtFile;
using civ3::call_import;
using civ3::import_at;
using civ3::MappedFile;
using civ3::TextReader;

// INVALID_HANDLE_VALUE.
constexpr uint32_t invalid_handle = 0xffffffff;
// CreateFileA's flags: FILE_ATTRIBUTE_NORMAL, and FILE_FLAG_SEQUENTIAL_SCAN or
// FILE_FLAG_RANDOM_ACCESS.
constexpr uint32_t attribute_normal = 0x80, sequential_scan = 0x08000000, random_access = 0x10000000;
// CreateFileA(GENERIC_READ, FILE_SHARE_READ, OPEN_EXISTING), the mapping's
// PAGE_READONLY and the view's FILE_MAP_READ.
constexpr uint32_t generic_read = 0x80000000, share_read = 1, open_existing = 3, page_readonly = 2,
                   file_map_read = 4;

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
CIV3_RECOMPILED(text_index_find);
CIV3_RECOMPILED(debug_trace);
CIV3_HAND_WRITTEN(search_path_find);
CIV3_HAND_WRITTEN(search_path_fopen);
CIV3_HAND_WRITTEN(mapped_file_close);
CIV3_HAND_WRITTEN(text_reader_close);
CIV3_HAND_WRITTEN(text_reader_open);
CIV3_HAND_WRITTEN(text_reader_read_line);
CIV3_HAND_WRITTEN(string_strip_newline);
CIV3_HAND_WRITTEN(string_trim);
CIV3_HAND_WRITTEN(string_trim_end);
CIV3_HAND_WRITTEN(string_trim_start);

// open(path, sequential): what it had closed, the file found along the
// search path (or `path` itself) opened and mapped whole; returns the view,
// or 0, with nothing open.
CIV3_THISCALL(mapped_file_open, 2) {
	const MappedFile file(c, c.ecx);
	const uint32_t path = A(0);
	const uint32_t flags = attribute_normal | (A(1) ? sequential_scan : random_access);
	const auto close = [&] { civ3::call_method(c, civ3_mapped_file_close, file.addr); };
	close();
	uint32_t found = civ3::call(c, civ3_search_path_find, {path});
	if (!found) found = path;
	file.handle() =
		call_import(c, civ3::imports::CreateFileA, {found, generic_read, share_read, 0, open_existing, flags, 0});
	if (file.handle() == invalid_handle) {
		// GetLastError's result is compared with ERROR_FILE_NOT_FOUND, but
		// both ways return 0.
		call_import(c, civ3::imports::GetLastError);
		return 0;
	}
	file.mapping() = call_import(c, civ3::imports::CreateFileMappingA, {file.handle(), 0, page_readonly, 0, 0, 0});
	if (!file.mapping()) {
		close();
		return 0;
	}
	file.view().set(call_import(c, civ3::imports::MapViewOfFile, {file.mapping(), file_map_read, 0, 0, 0}));
	if (!file.view().get()) {
		close();
		return 0;
	}
	file.file_size() = call_import(c, civ3::imports::GetFileSize, {file.handle(), 0});
	return file.view().get();
}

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

#ifdef CIV3_RELEASE_STEAM

CIV3_HAND_WRITTEN(string_clear);
CIV3_HAND_WRITTEN(string_append);

// trim_start(s): the white space at s's start cut off, the rest moved to the
// start as strcpy moves it; returns s, or 0 if there was none.
CIV3_CDECL(string_trim_start) {
	const uint32_t s = A(0);
	uint32_t p = s;
	while (space(c, p)) ++p;
	if (p == s) return 0;
	std::memmove(civ3::ptr(c, s), civ3::ptr(c, p), length(c, p) + 1);
	return s;
}

// ------------------------------------------------------------ the search path

namespace {

uint32_t rd32(const rc::Cpu& c, uint32_t a) { return rc::rd32(c.mem, a); }

// Calls are below the find data, which FindFirstFileA fills.
constexpr uint32_t find_data_at = 0x144;

// One of the search path's tries: `dir` and the name in the search buffer,
// and whether FindFirstFileA finds it, into the find data at `data`.
bool search_try(rc::Cpu& c, uint32_t dir, uint32_t name, uint32_t data) {
	civ3::call_at(c, find_data_at, civ3_string_clear, {search_buffer});
	civ3::call_at(c, find_data_at, civ3_string_append, {search_buffer, dir});
	civ3::call_at(c, find_data_at, civ3_string_append, {search_buffer, name});
	const uint32_t handle = import_at(c, find_data_at, civ3::imports::FindFirstFileA, {search_buffer, data});
	if (handle == invalid_handle) return false;
	import_at(c, find_data_at, civ3::imports::FindClose, {handle});
	return true;
}

} // namespace

// find(name): where the file `name` is, in the search buffer, or 0: a name
// with a drive is taken as it is, if it exists; others are looked for in the
// search folder (if set), the base folder and the last folder (if set), in
// turn. The buffer itself is taken as found. The find data is in the frame.
CIV3_CDECL(search_path_find) {
	const uint32_t name = A(0);
	if (!name) return 0;
	if (name == search_buffer) return search_buffer;
	const uint32_t data = c.esp - find_data_at;
	if (rd8(c, name + 1) == ':') {
		civ3::call_at(c, find_data_at, civ3_string_clear, {search_buffer});
		civ3::call_at(c, find_data_at, civ3_string_append, {search_buffer, name});
		const uint32_t handle = import_at(c, find_data_at, civ3::imports::FindFirstFileA, {search_buffer, data});
		import_at(c, find_data_at, civ3::imports::FindClose, {handle});
		return handle != invalid_handle ? search_buffer : 0;
	}
	if (rd8(c, civ3::globals::search_path_folder) && search_try(c, civ3::globals::search_path_folder, name, data))
		return search_buffer;
	if (search_try(c, civ3::globals::search_path_base, name, data)) return search_buffer;
	return rd8(c, civ3::globals::search_path_last) && search_try(c, civ3::globals::search_path_last, name, data)
	           ? search_buffer
	           : 0;
}

// fopen(name, mode) of where the search path finds the file, or of the name
// itself.
CIV3_CDECL(search_path_fopen) {
	const uint32_t name = A(0), mode = A(1);
	uint32_t path = civ3::call(c, civ3_search_path_find, {name});
	if (!path) path = name;
	return civ3::direct<civ3::crt::fopen>(c, path, mode).addr;
}

// ------------------------------------------------------------ mapped files

// close(): the view unmapped, and the mapping and the file closed. Returns
// what the last CloseHandle returns, or `this` without one.
CIV3_THISCALL(mapped_file_close, 0) {
	const MappedFile file(c, c.ecx);
	uint32_t r = file.addr;
	if (const uint32_t view = file.view().get()) {
		call_import(c, civ3::imports::UnmapViewOfFile, {view});
		file.view() = nullptr;
	}
	if (const uint32_t mapping = file.mapping()) {
		r = call_import(c, civ3::imports::CloseHandle, {mapping});
		file.mapping() = 0;
	}
	if (const uint32_t handle = file.handle(); handle != invalid_handle) {
		r = call_import(c, civ3::imports::CloseHandle, {handle});
		file.handle() = invalid_handle;
	}
	return r;
}

// ------------------------------------------------------------ the text reader

// close(): the file closed, if one is open; returns `this`.
CIV3_THISCALL(text_reader_close, 0) {
	const TextReader reader(c, c.ecx);
	if (const uint32_t stream = reader.stream().get()) {
		civ3::direct<civ3::crt::fclose>(c, stream);
		reader.stream() = nullptr;
	}
	return reader.addr;
}

namespace {

// open(name, key): 0 once the reader is at the line `#key`, which `next`
// then points to (or at once without a key), else 1. A name that is not the
// one open (compared without case as far as the name goes, so that a prefix
// of it is the same) is opened, with ".txt" added if it has no dot. The search
// starts where the reader is, or at the key's offset in the key indexes; it
// goes round from the start once if the file was open already or the offset
// was known, and else stops at the end, which closes the file only if a read
// fails short of it. The key's line is compared as it is when it ends the
// file without a newline.
//
// "#" and a key of 0x4f bytes or more run past their buffer in the frame into
// the locals above it: the key's offset, whose write then overwrites the
// key's end, and whether the search may go round, `this`, the ebp it saves,
// which its epilogue gives back, and, past the return address, the key's
// argument, which the original reads back from the frame. So those stay in
// the frame, and the calls are below the buffer.
uint32_t reader_open(rc::Cpu& c) {
	constexpr uint32_t depth = 0x60;
	const TextReader reader(c, c.ecx);
	const uint32_t name = A(0);
	const uint32_t key_buffer = c.esp - depth, offset_slot = c.esp - 0x10, found = c.esp - 0xc, this_slot = c.esp - 8;
	const uint32_t key_slot = c.esp + 8;
	wr32(c, this_slot, reader.addr);
	wr32(c, found, 0);
	const uint32_t own_name = reader.addr + name_field;
	const bool other_name =
		name && strncasecmp(civ3::ptr(c, name), civ3::ptr(c, own_name), length(c, name)) != 0;
	if (other_name || !reader.stream().get()) {
		if (other_name) {
			civ3::copy_str(c, own_name, name);
			if (!std::strchr(civ3::ptr(c, own_name), '.'))
				civ3::copy_str(c, own_name + length(c, own_name), civ3::globals::str_txt);
			c.ecx = reader.addr;
			civ3::call_at(c, depth, civ3_text_reader_close);
		}
		const uint32_t stream = civ3::call_at(c, depth, civ3_search_path_fopen, {own_name, civ3::globals::str_rt});
		reader.stream().set(stream);
		if (!stream) return 1;
		civ3::copy_str(c, reader.addr + path_field, search_buffer);
	} else {
		wr32(c, found, 1);
	}
	if (!rd32(c, key_slot)) return 0;
	civ3::copy_str(c, key_buffer, civ3::globals::str_hash);
	civ3::copy_str(c, key_buffer + length(c, key_buffer), rd32(c, key_slot));
	const TextReader self(c, rd32(c, this_slot));
	const auto stream = [&] { return self.stream().get(); };
	const uint32_t offset = civ3::call_at(c, depth, civ3_text_index_find, {self.addr + name_field, rd32(c, key_slot)});
	wr32(c, offset_slot, offset);
	if (static_cast<int32_t>(offset) >= 0) {
		civ3::call_at(c, depth, civ3_debug_trace, {civ3::globals::str_seeking_to, rd32(c, key_slot), offset, 0, 0});
		civ3::direct_at<crt::fseek>(c, depth, stream(), static_cast<int32_t>(offset), 0);
		wr32(c, found, 1);
	}
	for (;;) {
		if (at_eof(c, stream())) {
			if (!rd32(c, found)) return 1;
			wr32(c, found, 0);
			civ3::direct_at<crt::rewind>(c, depth, stream());
		}
		if (!civ3::direct_at<crt::fgets>(c, depth, self.line().get(), TextReader::line_max, stream()).addr &&
		    !at_eof(c, stream())) {
			c.ecx = self.addr;
			civ3::call_at(c, depth, civ3_text_reader_close);
			return 1;
		}
		if (!at_eof(c, stream())) {
			civ3::call_at(c, depth, civ3_string_strip_newline, {self.line().get()});
			civ3::call_at(c, depth, civ3_string_trim, {self.line().get()});
		}
		if (!strcasecmp(civ3::ptr(c, key_buffer), civ3::ptr(c, self.line().get()))) break;
	}
	self.next().set(self.line().get());
	return 0;
}

} // namespace

CIV3_THISCALL(text_reader_open, 2) {
	wr32(c, c.esp - 4, c.ebp);
	const uint32_t r = reader_open(c);
	c.ebp = rd32(c, c.esp - 4);
	return r;
}

#else

namespace {

// strcat(dst, src) as GOG inlines it: src's bytes counted, with the NUL, then
// copied to dst's end forwards, a dword at a time and then the bytes left.
void inline_strcat(rc::Cpu& c, uint32_t dst, uint32_t src) {
	civ3::copy_forward(c, dst + length(c, dst), src, length(c, src) + 1);
}

// strcpy(dst, src) as GOG inlines it: a byte at a time, forwards. Returns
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

// trim_start(s), as Steam's (above), but strcpy inlined: it returns where
// that stopped reading, or 0 without white space.
CIV3_CDECL(string_trim_start) {
	const uint32_t s = A(0);
	if (!space(c, s)) return 0;
	uint32_t p = s + 1;
	while (space(c, p)) ++p;
	return inline_strcpy(c, s, p);
}

// ------------------------------------------------------------ the search path

// find(name), as Steam's (above), with the string functions inlined. The
// find data is in the frame, and the calls below it.
CIV3_CDECL(search_path_find) {
	constexpr uint32_t depth = 0x140;
	const uint32_t name = A(0);
	if (!name) return 0;
	if (name == search_buffer) return search_buffer;
	const uint32_t data = c.esp - depth;
	if (rd8(c, name + 1) == ':') {
		wr8(c, search_buffer, 0);
		inline_strcat(c, search_buffer, name);
		const uint32_t handle = import_at(c, depth, civ3::imports::FindFirstFileA, {search_buffer, data});
		import_at(c, depth, civ3::imports::FindClose, {handle});
		return handle != invalid_handle ? search_buffer : 0;
	}
	const auto found_in = [&](uint32_t dir) {
		wr8(c, search_buffer, 0);
		inline_strcat(c, search_buffer, dir);
		inline_strcat(c, search_buffer, name);
		const uint32_t handle = import_at(c, depth, civ3::imports::FindFirstFileA, {search_buffer, data});
		if (handle == invalid_handle) return false;
		import_at(c, depth, civ3::imports::FindClose, {handle});
		return true;
	};
	if (rd8(c, civ3::globals::search_path_folder) && found_in(civ3::globals::search_path_folder)) return search_buffer;
	if (found_in(civ3::globals::search_path_base)) return search_buffer;
	return rd8(c, civ3::globals::search_path_last) && found_in(civ3::globals::search_path_last) ? search_buffer : 0;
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

// ------------------------------------------------------------ mapped files

// close(), as Steam's (above). Returns what the file's CloseHandle returns,
// or its handle without one.
CIV3_THISCALL(mapped_file_close, 0) {
	const MappedFile file(c, c.ecx);
	if (const uint32_t view = file.view().get()) {
		call_import(c, civ3::imports::UnmapViewOfFile, {view});
		file.view() = nullptr;
	}
	if (const uint32_t mapping = file.mapping()) {
		call_import(c, civ3::imports::CloseHandle, {mapping});
		file.mapping() = 0;
	}
	const uint32_t handle = file.handle();
	if (handle == invalid_handle) return handle;
	const uint32_t r = call_import(c, civ3::imports::CloseHandle, {handle});
	file.handle() = invalid_handle;
	return r;
}

// ------------------------------------------------------------ the text reader

// close(), as Steam's (above), but it returns what fclose returns, or 0
// without a file.
CIV3_THISCALL(text_reader_close, 0) {
	const TextReader reader(c, c.ecx);
	const uint32_t stream = reader.stream().get();
	if (!stream) return 0;
	const uint32_t r = civ3::direct<civ3::crt::fclose>(c, stream);
	reader.stream() = nullptr;
	return r;
}

// open(name, key), as Steam's (above). The key's buffer is in the frame,
// where a long key runs past it into the return address and the arguments,
// and the calls are below it.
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

#endif
