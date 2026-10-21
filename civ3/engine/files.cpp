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
// Their callers' and callees' code runs on the same stack, so they leave
// there what later code reads of the original's frames
// (tools/recomp/data/kept.json), and call at the original's depths, imports
// too, with the registers the original holds where the callees save them.
// Steam's are compiled without optimisation, each in a frame of its own
// whose pointer, in ebp, the callees save; GOG's keep their variables in
// registers, and its compiler inlined strlen, strcpy and strcat as string
// instructions, which leave their registers to the callees after them.

#include "civ3/engine/files.h"
#include "civ3/override.h"

#include <cstring>

namespace {

uint8_t rd8(const rc::Cpu& c, uint32_t a) { return rc::rd8(c.mem, a); }
uint32_t rd32(const rc::Cpu& c, uint32_t a) { return rc::rd32(c.mem, a); }
void wr8(rc::Cpu& c, uint32_t a, uint32_t v) { rc::wr8(c.mem, a, static_cast<uint8_t>(v)); }
void wr32(rc::Cpu& c, uint32_t a, uint32_t v) { rc::wr32(c.mem, a, v); }
uint32_t length(const rc::Cpu& c, uint32_t s) { return static_cast<uint32_t>(std::strlen(civ3::ptr(c, s))); }

using civ3::CrtFile;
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

// An import called `depth` bytes below the entry esp, where the original's
// call writes its arguments.
uint32_t import_at(rc::Cpu& c, uint32_t depth, uint32_t slot, std::initializer_list<uint32_t> args = {},
                   uint32_t ret = rc::return_to_host) {
	return civ3::call_indirect_at(c, depth, rd32(c, slot), args, ret);
}

} // namespace

CIV3_HAND_WRITTEN(strlen);
CIV3_HAND_WRITTEN(strcpy);
CIV3_HAND_WRITTEN(strcat);
CIV3_HAND_WRITTEN(strchr);
CIV3_HAND_WRITTEN(strrchr);
CIV3_HAND_WRITTEN(isspace);
CIV3_HAND_WRITTEN(_stricmp);
CIV3_HAND_WRITTEN(_strnicmp);
CIV3_HAND_WRITTEN(fopen);
CIV3_HAND_WRITTEN(fclose);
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
// or 0, with nothing open. The callees keep nothing of the registers.
CIV3_THISCALL(mapped_file_open, 2) {
	constexpr uint32_t depth = civ3::release_is_gog ? 0xc : 0x60;
	const MappedFile file(c, c.ecx);
	const uint32_t path = A(0);
	const uint32_t flags = attribute_normal | (A(1) ? sequential_scan : random_access);
	const auto close = [&] {
		c.ecx = file.addr;
		civ3::call_at(c, depth, civ3_mapped_file_close);
	};
	close();
	uint32_t found = civ3::call_at(c, depth, civ3_search_path_find, {path});
	if (!found) found = path;
	file.handle() =
		import_at(c, depth, civ3::imports::CreateFileA, {found, generic_read, share_read, 0, open_existing, flags, 0});
	if (file.handle() == invalid_handle) {
		// GetLastError's result is compared with ERROR_FILE_NOT_FOUND, but
		// both ways return 0.
		import_at(c, depth, civ3::imports::GetLastError);
		return 0;
	}
	file.mapping() = import_at(c, depth, civ3::imports::CreateFileMappingA, {file.handle(), 0, page_readonly, 0, 0, 0});
	if (!file.mapping()) {
		close();
		return 0;
	}
	file.view().set(import_at(c, depth, civ3::imports::MapViewOfFile, {file.mapping(), file_map_read, 0, 0, 0}));
	if (!file.view().get()) {
		close();
		return 0;
	}
	file.file_size() = import_at(c, depth, civ3::imports::GetFileSize, {file.handle(), 0});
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

#ifdef CIV3_RELEASE_STEAM

CIV3_HAND_WRITTEN(string_clear);
CIV3_HAND_WRITTEN(string_append);

namespace {

// Steam's frame pointer, `push ebp; mov ebp, esp`, which the callees save,
// for the scope of the variable that holds it.
civ3::Holding frame_pointer(rc::Cpu& c) { return {c, &rc::Cpu::ebp, c.esp - 4}; }

} // namespace

// ------------------------------------------------------------ strings

// strip_newline(s): the last LF in s cut off, with what follows it. Later
// code reads where it was, which the original keeps in its frame.
CIV3_CDECL(string_strip_newline) {
	const civ3::Holding ebp = frame_pointer(c);
	const uint32_t lf = civ3::call_at(c, 0x54, civ3_strrchr, {A(0), '\n'});
	civ3::leave(c, -8, lf);
	if (lf) wr8(c, lf, 0);
	return lf;
}

// trim_end(s): white space cut off s's end, from its last byte back while it
// is a space. Of an empty string that is the byte before it, and the bytes
// before that while they are. Later code reads the length, which the
// original keeps in its frame, and the return address of its last call.
CIV3_CDECL(string_trim_end) {
	constexpr uint32_t self = civ3::entries::string_trim_end, depth = 0x58;
	const uint32_t s = A(0);
	const uint32_t n = civ3::call_at(c, depth, civ3_strlen, {s}, self + 0x12);
	civ3::leave(c, -0xc, n);
	uint32_t p = s + n - 1;
	while (civ3::call_at(c, depth, civ3_isspace, {rd8(c, p)}, self + 0x3d)) wr8(c, p--, 0);
	return 0;
}

// trim_start(s): the white space at s's start cut off, the rest moved to the
// start with strcpy; returns strcpy's result, or 0 if there was none. Later
// code reads the ebp, ebx and edi the original saves, where the white space
// ended, which it keeps in its frame, and its last call's return address or
// argument.
CIV3_CDECL(string_trim_start) {
	constexpr uint32_t self = civ3::entries::string_trim_start, depth = 0x54;
	const uint32_t s = A(0);
	civ3::leave(c, -4, c.ebp);
	civ3::leave(c, -0x4c, c.ebx);
	civ3::leave(c, -0x54, c.edi);
	uint32_t p = s;
	while (civ3::call_at(c, depth, civ3_isspace, {rd8(c, p)}, self + 0x1c)) ++p;
	civ3::leave(c, -8, p);
	return p != s ? civ3::call_at(c, depth, civ3_strcpy, {s, p}) : 0;
}

// trim(s): both ends. Later code reads the ebp, ebx and edi the original
// saves.
CIV3_CDECL(string_trim) {
	constexpr uint32_t depth = 0x50;
	const uint32_t s = A(0);
	civ3::leave(c, -4, c.ebp);
	civ3::leave(c, -0x48, c.ebx);
	civ3::leave(c, -0x50, c.edi);
	const civ3::Holding ebp = frame_pointer(c);
	civ3::call_at(c, depth, civ3_string_trim_end, {s});
	return civ3::call_at(c, depth, civ3_string_trim_start, {s});
}

// ------------------------------------------------------------ the search path

namespace {

constexpr uint32_t search_depth = 0x194;

// One of the search path's tries: `dir` and the name in the search buffer,
// and whether FindFirstFileA finds it, into the find data at `data`. Later
// code reads the return addresses of the calls with two arguments, which
// follow from the first append's, `at`.
bool search_try(rc::Cpu& c, uint32_t dir, uint32_t name, uint32_t data, uint32_t at) {
	constexpr uint32_t self = civ3::entries::search_path_find;
	civ3::call_at(c, search_depth, civ3_string_clear, {search_buffer});
	civ3::call_at(c, search_depth, civ3_string_append, {search_buffer, dir}, self + at);
	civ3::call_at(c, search_depth, civ3_string_append, {search_buffer, name}, self + at + 0x11);
	const uint32_t handle =
		import_at(c, search_depth, civ3::imports::FindFirstFileA, {search_buffer, data}, self + at + 0x26);
	if (handle == invalid_handle) return false;
	import_at(c, search_depth, civ3::imports::FindClose, {handle});
	return true;
}

} // namespace

// find(name): where the file `name` is, in the search buffer, or 0: a name
// with a drive is taken as it is, if it exists; others are looked for in the
// search folder (if set), the base folder and the last folder (if set), in
// turn. The buffer itself is taken as found. The find data is in the frame.
CIV3_CDECL(search_path_find) {
	constexpr uint32_t self = civ3::entries::search_path_find;
	const uint32_t name = A(0);
	if (!name) return 0;
	if (name == search_buffer) return search_buffer;
	const uint32_t data = c.esp - 0x144;
	if (rd8(c, name + 1) == ':') {
		civ3::call_at(c, search_depth, civ3_string_clear, {search_buffer});
		civ3::call_at(c, search_depth, civ3_string_append, {search_buffer, name}, self + 0x53);
		const uint32_t handle =
			import_at(c, search_depth, civ3::imports::FindFirstFileA, {search_buffer, data}, self + 0x68);
		import_at(c, search_depth, civ3::imports::FindClose, {handle});
		return handle != invalid_handle ? search_buffer : 0;
	}
	if (rd8(c, civ3::globals::search_path_folder) && search_try(c, civ3::globals::search_path_folder, name, data, 0xb9))
		return search_buffer;
	if (search_try(c, civ3::globals::search_path_base, name, data, 0x121)) return search_buffer;
	return rd8(c, civ3::globals::search_path_last) && search_try(c, civ3::globals::search_path_last, name, data, 0x195)
	           ? search_buffer
	           : 0;
}

// fopen(name, mode) of where the search path finds the file, or of the name
// itself.
CIV3_CDECL(search_path_fopen) {
	constexpr uint32_t depth = 0x54;
	const uint32_t name = A(0), mode = A(1);
	const civ3::Holding ebp = frame_pointer(c);
	uint32_t path = civ3::call_at(c, depth, civ3_search_path_find, {name});
	if (!path) path = name;
	return civ3::call_at(c, depth, civ3_fopen, {path, mode});
}

// ------------------------------------------------------------ mapped files

// close(): the view unmapped, and the mapping and the file closed. Returns
// what the last CloseHandle returns, or `this` without one.
CIV3_THISCALL(mapped_file_close, 0) {
	constexpr uint32_t depth = 0x54;
	const MappedFile file(c, c.ecx);
	uint32_t r = file.addr;
	if (const uint32_t view = file.view().get()) {
		import_at(c, depth, civ3::imports::UnmapViewOfFile, {view});
		file.view() = nullptr;
	}
	if (const uint32_t mapping = file.mapping()) {
		r = import_at(c, depth, civ3::imports::CloseHandle, {mapping});
		file.mapping() = 0;
	}
	if (const uint32_t handle = file.handle(); handle != invalid_handle) {
		r = import_at(c, depth, civ3::imports::CloseHandle, {handle});
		file.handle() = invalid_handle;
	}
	return r;
}

// ------------------------------------------------------------ the text reader

// close(): the file closed, if one is open; returns `this`. Later code reads
// `this`, which the original keeps in its frame.
CIV3_THISCALL(text_reader_close, 0) {
	const TextReader reader(c, c.ecx);
	civ3::leave(c, -8, reader.addr);
	if (const uint32_t stream = reader.stream().get()) {
		const civ3::Holding ebp = frame_pointer(c);
		civ3::call_at(c, 0x54, civ3_fclose, {stream});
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
// file without a newline. Later code reads the esi the original saves, and
// its calls' arguments and return addresses.
//
// "#" and a key of 0x4f bytes or more run past their buffer in the frame into
// the locals above it: the key's offset, whose write then overwrites the
// key's end, and whether the search may go round, `this`, the ebp it saves,
// which its epilogue gives back, and, past the return address, the key's
// argument, which the original reads back from the frame.
uint32_t reader_open(rc::Cpu& c) {
	constexpr uint32_t at = civ3::entries::text_reader_open, depth = 0xac;
	const TextReader reader(c, c.ecx);
	const uint32_t name = A(0);
	const uint32_t key_buffer = c.esp - 0x60, offset_slot = c.esp - 0x10, found = c.esp - 0xc, this_slot = c.esp - 8;
	const uint32_t key_slot = c.esp + 8;
	const auto call = [&](rc::HostFn fn, std::initializer_list<uint32_t> args, uint32_t ret) {
		return civ3::call_at(c, depth, fn, args, at + ret);
	};
	civ3::leave(c, -0xa8, c.esi);
	wr32(c, this_slot, reader.addr);
	wr32(c, found, 0);
	const civ3::Holding ebp = frame_pointer(c);
	const uint32_t own_name = reader.addr + name_field;
	const bool other_name =
		name && call(civ3__strnicmp, {name, own_name, call(civ3_strlen, {name}, 0x29)}, 0x3d) != 0;
	if (other_name || !reader.stream().get()) {
		if (other_name) {
			call(civ3_strcpy, {own_name, name}, 0x58);
			if (!call(civ3_strchr, {own_name, '.'}, 0x69)) call(civ3_strcat, {own_name, civ3::globals::str_txt}, 0x81);
			c.ecx = reader.addr;
			call(civ3_text_reader_close, {}, 0x8c);
		}
		const uint32_t stream = call(civ3_search_path_fopen, {own_name, civ3::globals::str_rt}, other_name ? 0x9d : 0xfe);
		reader.stream().set(stream);
		if (!stream) return 1;
		call(civ3_strcpy, {reader.addr + path_field, search_buffer}, other_name ? 0xd3 : 0x133);
	} else {
		wr32(c, found, 1);
	}
	if (!rd32(c, key_slot)) return 0;
	call(civ3_strcpy, {key_buffer, civ3::globals::str_hash}, 0x14a);
	call(civ3_strcat, {key_buffer, rd32(c, key_slot)}, 0x15a);
	const TextReader self(c, rd32(c, this_slot));
	const auto stream = [&] { return self.stream().get(); };
	const uint32_t offset = call(civ3_text_index_find, {self.addr + name_field, rd32(c, key_slot)}, 0x176);
	wr32(c, offset_slot, offset);
	if (static_cast<int32_t>(offset) >= 0) {
		call(civ3_debug_trace, {civ3::globals::str_seeking_to, rd32(c, key_slot), offset, 0, 0}, 0x198);
		call(civ3_fseek, {stream(), offset, 0}, 0x1b0);
		wr32(c, found, 1);
	}
	for (;;) {
		if (at_eof(c, stream())) {
			if (!rd32(c, found)) return 1;
			wr32(c, found, 0);
			call(civ3_rewind, {stream()}, 0x1e9);
		}
		if (!call(civ3_fgets, {self.line().get(), TextReader::line_max, stream()}, 0x216) && !at_eof(c, stream())) {
			c.ecx = self.addr;
			call(civ3_text_reader_close, {}, 0x238);
			return 1;
		}
		if (!at_eof(c, stream())) {
			call(civ3_string_strip_newline, {self.line().get()}, 0x261);
			call(civ3_string_trim, {self.line().get()}, 0x273);
		}
		if (!call(civ3__stricmp, {key_buffer, self.line().get()}, 0x289)) break;
	}
	self.next().set(self.line().get());
	return 0;
}

} // namespace

CIV3_THISCALL(text_reader_open, 2) {
	civ3::leave(c, -4, c.ebp);
	const uint32_t r = reader_open(c);
	c.ebp = rd32(c, c.esp - 4);
	return r;
}

// read_line(): the next line, trimmed, which `next` then points to; an
// empty line once a read fails, and null once the reader is at the end. A
// line of more than 0x1fe bytes goes on as the next one. Later code reads
// the esi and edi the original saves, and its calls' arguments and the
// return address of fgets's.
CIV3_THISCALL(text_reader_read_line, 0) {
	constexpr uint32_t depth = 0x54;
	const TextReader reader(c, c.ecx);
	civ3::leave(c, -0x50, c.esi);
	civ3::leave(c, -0x54, c.edi);
	if (at_eof(c, reader.stream().get())) {
		wr8(c, reader.line().get(), 0);
		return 0;
	}
	const civ3::Holding ebp = frame_pointer(c);
	if (!civ3::call_at(c, depth, civ3_fgets, {reader.line().get(), TextReader::line_max, reader.stream().get()},
	                   civ3::entries::text_reader_read_line + 0x4d)) {
		wr8(c, reader.line().get(), 0);
		return reader.line().get();
	}
	civ3::call_at(c, depth, civ3_string_strip_newline, {reader.line().get()});
	civ3::call_at(c, depth, civ3_string_trim, {reader.line().get()});
	reader.next().set(reader.line().get());
	return reader.line().get();
}

// The global reader's open(name, key).
CIV3_CDECL(text_open) {
	c.ecx = civ3::globals::text_reader;
	return civ3::call_at(c, 0x50, civ3_text_reader_open, {A(0), A(1)});
}

// The global reader's read_line().
CIV3_CDECL(text_read_line) {
	c.ecx = civ3::globals::text_reader;
	return civ3::call_at(c, 0x50, civ3_text_reader_read_line);
}

#else

namespace {

// A register with its low byte replaced, as `mov bl, ...` leaves it.
uint32_t low8(uint32_t r, uint32_t v) { return (r & ~0xFFu) | (v & 0xFF); }

// Where an inlined copy stopped reading and writing, which `rep movsd` and
// `rep movsb` leave in esi and edi.
struct Copied {
	uint32_t from, to;
};

// strcat(dst, src) as GOG inlines it: src's bytes counted, with the NUL, then
// copied to dst's end forwards, a dword at a time and then the bytes left.
Copied inline_strcat(rc::Cpu& c, uint32_t dst, uint32_t src) {
	const uint32_t n = length(c, src) + 1;
	uint32_t eax = 0, from = src, to = dst + length(c, dst), count = n >> 2;
	rc::rep_movs<uint32_t>(c, c.mem, eax, count, from, to);
	count = n & 3;
	rc::rep_movs<uint8_t>(c, c.mem, eax, count, from, to);
	return {from, to};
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

CIV3_CDECL(string_strip_newline) {
	const uint32_t lf = civ3::call(c, civ3_strrchr, {A(0), '\n'});
	if (lf) wr8(c, lf, 0);
	return lf;
}

CIV3_CDECL(string_trim_end) {
	const uint32_t s = A(0);
	uint32_t p = s + length(c, s) - 1;
	while (civ3::call_at(c, 8, civ3_isspace, {rd8(c, p)})) wr8(c, p--, 0);
	return 0;
}

// trim_start(s), as Steam's (above), but strcpy inlined: it returns where
// that stopped reading, or 0 without white space. Later code reads the
// return addresses of the calls.
CIV3_CDECL(string_trim_start) {
	constexpr uint32_t self = civ3::entries::string_trim_start;
	const uint32_t s = A(0);
	if (!civ3::call_at(c, 8, civ3_isspace, {rd8(c, s)}, self + 0x12)) return 0;
	uint32_t p = s + 1;
	while (civ3::call_at(c, 8, civ3_isspace, {rd8(c, p)}, self + 0x24)) ++p;
	return inline_strcpy(c, s, p);
}

CIV3_CDECL(string_trim) {
	const uint32_t s = A(0);
	civ3::call_at(c, 4, civ3_string_trim_end, {s});
	return civ3::call_at(c, 8, civ3_string_trim_start, {s});
}

// ------------------------------------------------------------ the search path

// find(name), as Steam's (above), with the string functions inlined. The
// find data is in the frame. The strcat of the name leaves its bytes, with
// the NUL, in edx, which the faithful callers of the mapped file's open (the
// FLC's and the PCX reader's) pass on.
CIV3_CDECL(search_path_find) {
	constexpr uint32_t depth = 0x150;
	const uint32_t name = A(0);
	if (!name) return 0;
	if (name == search_buffer) return search_buffer;
	const uint32_t data = c.esp - 0x140, name_bytes = length(c, name) + 1;
	if (rd8(c, name + 1) == ':') {
		wr8(c, search_buffer, 0);
		inline_strcat(c, search_buffer, name);
		c.edx = name_bytes;
		const uint32_t handle = import_at(c, depth, civ3::imports::FindFirstFileA, {search_buffer, data});
		import_at(c, depth, civ3::imports::FindClose, {handle});
		return handle != invalid_handle ? search_buffer : 0;
	}
	const auto found_in = [&](uint32_t dir) {
		wr8(c, search_buffer, 0);
		inline_strcat(c, search_buffer, dir);
		inline_strcat(c, search_buffer, name);
		c.edx = name_bytes;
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
// itself: the name in its argument's slot replaced, and a jump to fopen.
CIV3_CDECL(search_path_fopen) {
	const uint32_t name = A(0);
	const uint32_t path = civ3::call_at(c, 4, civ3_search_path_find, {name});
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
	constexpr uint32_t depth = 8;
	const MappedFile file(c, c.ecx);
	if (const uint32_t view = file.view().get()) {
		import_at(c, depth, civ3::imports::UnmapViewOfFile, {view});
		file.view() = nullptr;
	}
	if (const uint32_t mapping = file.mapping()) {
		import_at(c, depth, civ3::imports::CloseHandle, {mapping});
		file.mapping() = 0;
	}
	const uint32_t handle = file.handle();
	if (handle == invalid_handle) return handle;
	const uint32_t r = import_at(c, depth, civ3::imports::CloseHandle, {handle});
	file.handle() = invalid_handle;
	return r;
}

// ------------------------------------------------------------ the text reader

// close(), as Steam's (above), but it returns what fclose returns, or 0
// without a file. Later code reads the esi the original saves; fclose's
// callees save the esi it holds `this` in.
CIV3_THISCALL(text_reader_close, 0) {
	const TextReader reader(c, c.ecx);
	civ3::leave(c, -4, c.esi);
	const uint32_t stream = reader.stream().get();
	if (!stream) return 0;
	const civ3::Holding esi(c, &rc::Cpu::esi, reader.addr);
	const uint32_t r = civ3::call_at(c, 4, civ3_fclose, {stream});
	reader.stream() = nullptr;
	return r;
}

// open(name, key), as Steam's (above). Later code reads the registers the
// original saves, whether the search may go round, which it keeps in its
// frame, and the key in its buffer there, which a long key runs past into
// the return address and the arguments. The callees save the registers the
// original holds: `this` in ebp and the name in esi, then the key in ebx and
// the key's offset in esi, and what its inlined string functions leave.
CIV3_THISCALL(text_reader_open, 2) {
	constexpr uint32_t depth = 0x64;
	const TextReader reader(c, c.ecx);
	const uint32_t name = A(0), key = A(1);
	const uint32_t key_buffer = c.esp - 0x50;
	uint32_t found = 0;
	civ3::leave(c, -0x58, c.ebx);
	civ3::leave(c, -0x5c, c.ebp);
	civ3::leave(c, -0x60, c.esi);
	civ3::leave(c, -0x64, c.edi);
	const auto done = [&](uint32_t result) {
		civ3::leave(c, -0x54, found);
		return result;
	};
	const civ3::Holding ebx(c, &rc::Cpu::ebx, c.ebx), ebp(c, &rc::Cpu::ebp, reader.addr),
		esi(c, &rc::Cpu::esi, name), edi(c, &rc::Cpu::edi, c.edi);
	const uint32_t own_name = reader.addr + name_field;
	bool other_name = false;
	if (name) {
		// strlen inlined as `repne scasb`, which leaves edi past the NUL.
		const uint32_t n = length(c, name);
		c.edi = name + n + 1;
		c.ebx = own_name;
		other_name = civ3::call_at(c, depth, civ3__strnicmp, {name, own_name, n}) != 0;
	}
	if (other_name || !reader.stream().get()) {
		if (other_name) {
			inline_strcpy(c, own_name, name);
			if (!civ3::call_at(c, depth, civ3_strchr, {own_name, '.'})) {
				const Copied txt = inline_strcat(c, own_name, civ3::globals::str_txt);
				c.esi = txt.from;
				c.edi = txt.to;
			}
			c.ecx = reader.addr;
			civ3::call_at(c, depth, civ3_text_reader_close);
		}
		const uint32_t stream = civ3::call_at(c, depth, civ3_search_path_fopen, {own_name, civ3::globals::str_rt});
		reader.stream().set(stream);
		if (!stream) return done(1);
		inline_strcpy(c, reader.addr + path_field, search_buffer);
	} else {
		found = 1;
	}
	c.ebx = key;
	if (!key) return done(0);
	inline_strcpy(c, key_buffer, civ3::globals::str_hash);
	const Copied copied = inline_strcat(c, key_buffer, key);
	c.esi = copied.from;
	c.edi = copied.to;
	const uint32_t offset = civ3::call_at(c, depth, civ3_text_index_find, {own_name, key});
	c.esi = offset;
	c.edi = 0;
	if (static_cast<int32_t>(offset) >= 0) {
		civ3::call_at(c, depth, civ3_debug_trace, {civ3::globals::str_seeking_to, key, offset, 0, 0});
		// Below debug_trace's arguments, which stay on the stack.
		civ3::call_at(c, depth + 0x14, civ3_fseek, {reader.stream().get(), offset, 0});
		found = 1;
	}
	c.ebx = low8(c.ebx, CrtFile::eof);
	const auto stream = [&] { return reader.stream().get(); };
	for (;;) {
		if (at_eof(c, stream())) {
			if (!found) return done(1);
			found = 0;
			civ3::call_at(c, depth, civ3_rewind, {stream()});
		}
		if (!civ3::call_at(c, depth, civ3_fgets, {reader.line().get(), TextReader::line_max, stream()}) &&
		    !at_eof(c, stream())) {
			c.ecx = reader.addr;
			civ3::call_at(c, depth, civ3_text_reader_close);
			return done(1);
		}
		if (!at_eof(c, stream())) {
			civ3::call_at(c, depth, civ3_string_strip_newline, {reader.line().get()});
			// Below strip_newline's argument, which stays on the stack.
			civ3::call_at(c, depth + 4, civ3_string_trim, {reader.line().get()});
		}
		if (!civ3::call_at(c, depth, civ3__stricmp, {key_buffer, reader.line().get()})) break;
	}
	reader.next().set(reader.line().get());
	return done(0);
}

// read_line(), as Steam's (above). The callees save the esi it holds `this`
// in.
CIV3_THISCALL(text_reader_read_line, 0) {
	const TextReader reader(c, c.ecx);
	if (at_eof(c, reader.stream().get())) {
		wr8(c, reader.line().get(), 0);
		return 0;
	}
	const civ3::Holding esi(c, &rc::Cpu::esi, reader.addr);
	if (!civ3::call_at(c, 4, civ3_fgets, {reader.line().get(), TextReader::line_max, reader.stream().get()})) {
		wr8(c, reader.line().get(), 0);
		return reader.line().get();
	}
	civ3::call_at(c, 4, civ3_string_strip_newline, {reader.line().get()});
	// Below strip_newline's argument, which stays on the stack.
	civ3::call_at(c, 8, civ3_string_trim, {reader.line().get()});
	reader.next().set(reader.line().get());
	return reader.line().get();
}

CIV3_CDECL(text_open) {
	c.ecx = civ3::globals::text_reader;
	return civ3::call(c, civ3_text_reader_open, {A(0), A(1)});
}

// A jump to the global reader's read_line().
CIV3_CDECL(text_read_line) {
	c.ecx = civ3::globals::text_reader;
	const uint32_t esp = c.esp;
	civ3_text_reader_read_line(c);
	c.esp = esp;
	return c.eax;
}

#endif
