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
// Their callers' and callees' code runs on the same stack, so every function
// keeps the original's frame and the registers its callees see (override.h,
// civ3::push). Steam's are compiled without optimisation, each in a frame of
// its own that holds its locals and `this`, which they read back from it
// every time; GOG's keep them in registers, and its compiler inlined strlen,
// strcpy and strcat as string instructions, which leave their registers too.

#include "civ3/engine/files.h"
#include "civ3/override.h"

#include <cstring>

namespace {

using civ3::pop;
using civ3::push;

uint8_t rd8(const rc::Cpu& c, uint32_t a) { return rc::rd8(c.mem, a); }
uint32_t rd32(const rc::Cpu& c, uint32_t a) { return rc::rd32(c.mem, a); }
void wr8(rc::Cpu& c, uint32_t a, uint32_t v) { rc::wr8(c.mem, a, static_cast<uint8_t>(v)); }
void wr32(rc::Cpu& c, uint32_t a, uint32_t v) { rc::wr32(c.mem, a, v); }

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

#ifdef CIV3_RELEASE_STEAM

CIV3_HAND_WRITTEN(string_clear);
CIV3_HAND_WRITTEN(string_append);

namespace {

// Steam's methods start alike: the frame, and `this` in its first local.
uint32_t enter_method(rc::Cpu& c, uint32_t locals) {
	const uint32_t self = c.ecx;
	const uint32_t frame = civ3::enter_frame(c, locals);
	wr32(c, frame - 4, self);
	return frame;
}

} // namespace

// ------------------------------------------------------------ strings

// strip_newline(s): the last LF in s cut off, with what follows it.
CIV3_CDECL(string_strip_newline) {
	const uint32_t frame = civ3::enter_frame(c, 0x44);
	c.eax = rd32(c, frame + 8);
	const uint32_t lf = civ3::call(c, civ3_strrchr, {c.eax, '\n'}, civ3::entries::string_strip_newline + 0x14);
	wr32(c, frame - 4, lf);
	if (rd32(c, frame - 4)) {
		c.ecx = rd32(c, frame - 4);
		wr8(c, c.ecx, 0);
	}
	civ3::leave_frame(c);
	return c.eax;
}

// trim_end(s): white space cut off s's end, from its last byte back while it
// is a space. Of an empty string that is the byte before it, and the bytes
// before that while they are.
CIV3_CDECL(string_trim_end) {
	constexpr uint32_t self = civ3::entries::string_trim_end;
	const uint32_t frame = civ3::enter_frame(c, 0x48);
	c.eax = rd32(c, frame + 8);
	wr32(c, frame - 8, civ3::call(c, civ3_strlen, {c.eax}, self + 0x12));
	c.ecx = rd32(c, frame - 8);
	c.edx = rd32(c, frame + 8);
	c.eax = c.edx + c.ecx - 1;
	wr32(c, frame - 4, c.eax);
	for (;;) {
		c.edx = rd32(c, frame - 4);
		c.eax = rd8(c, c.edx);
		if (!civ3::call(c, civ3_isspace, {c.eax}, self + 0x3d))
			break;
		c.ecx = rd32(c, frame - 4);
		wr8(c, c.ecx, 0);
		c.ecx = rd32(c, frame - 4) - 1;
		wr32(c, frame - 4, c.ecx);
	}
	civ3::leave_frame(c);
	return c.eax;
}

// trim_start(s): the white space at s's start cut off, the rest moved to the
// start with strcpy.
CIV3_CDECL(string_trim_start) {
	constexpr uint32_t self = civ3::entries::string_trim_start;
	const uint32_t frame = civ3::enter_frame(c, 0x44);
	c.eax = rd32(c, frame + 8);
	wr32(c, frame - 4, c.eax);
	for (;;) {
		c.ecx = rd32(c, frame - 4);
		c.edx = rd8(c, c.ecx);
		if (!civ3::call(c, civ3_isspace, {c.edx}, self + 0x1c))
			break;
		c.eax = rd32(c, frame - 4) + 1;
		wr32(c, frame - 4, c.eax);
	}
	c.ecx = rd32(c, frame - 4);
	if (c.ecx != rd32(c, frame + 8)) {
		c.edx = rd32(c, frame - 4);
		c.eax = rd32(c, frame + 8);
		civ3::call(c, civ3_strcpy, {c.eax, c.edx}, self + 0x43);
	}
	civ3::leave_frame(c);
	return c.eax;
}

// trim(s): both ends.
CIV3_CDECL(string_trim) {
	constexpr uint32_t self = civ3::entries::string_trim;
	const uint32_t frame = civ3::enter_frame(c, 0x40);
	c.eax = rd32(c, frame + 8);
	civ3::call(c, civ3_string_trim_end, {c.eax}, self + 0x12);
	c.ecx = rd32(c, frame + 8);
	civ3::call(c, civ3_string_trim_start, {c.ecx}, self + 0x1e);
	civ3::leave_frame(c);
	return c.eax;
}

// ------------------------------------------------------------ the search path

namespace {

// One of the search path's tries: `dir` and the name in the search buffer,
// and whether FindFirstFileA finds it; the offset of each call's return
// address follows from the try's first. The last folder's loads the name,
// the find data's address and the handle into other registers.
bool search_try(rc::Cpu& c, uint32_t frame, uint32_t dir, uint32_t at, bool last) {
	constexpr uint32_t self = civ3::entries::search_path_find;
	constexpr uint32_t buffer = civ3::globals::search_path_buffer;
	civ3::call(c, civ3_string_clear, {buffer}, self + at);
	civ3::call(c, civ3_string_append, {buffer, dir}, self + at + 0x12);
	uint32_t& name = last ? c.ecx : c.eax;
	name = rd32(c, frame + 8);
	civ3::call(c, civ3_string_append, {buffer, name}, self + at + 0x23);
	uint32_t& data = last ? c.edx : c.ecx;
	data = frame - 0x140;
	wr32(c, frame - 0x144, civ3::call_import(c, civ3::imports::FindFirstFileA, {buffer, data}, self + at + 0x38));
	if (rd32(c, frame - 0x144) == invalid_handle)
		return false;
	uint32_t& handle = last ? c.eax : c.edx;
	handle = rd32(c, frame - 0x144);
	civ3::call_import(c, civ3::imports::FindClose, {handle}, self + at + 0x54);
	c.eax = buffer;
	return true;
}

} // namespace

// find(name): where the file `name` is, in the search buffer, or 0: a name
// with a drive is taken as it is, if it exists; others are looked for in the
// search folder (if set), the base folder and the last folder (if set), in
// turn. The buffer itself is taken as found.
CIV3_CDECL(search_path_find) {
	constexpr uint32_t self = civ3::entries::search_path_find;
	constexpr uint32_t buffer = civ3::globals::search_path_buffer;
	const uint32_t frame = civ3::enter_frame(c, 0x184);
	const auto done = [&](uint32_t result) {
		c.eax = result;
		civ3::leave_frame(c);
		return result;
	};
	if (!rd32(c, frame + 8))
		return done(0);
	if (rd32(c, frame + 8) == buffer)
		return done(buffer);
	c.eax = rd32(c, frame + 8);
	c.ecx = static_cast<uint32_t>(static_cast<int8_t>(rd8(c, c.eax + 1)));
	if (c.ecx == ':') {
		civ3::call(c, civ3_string_clear, {buffer}, self + 0x42);
		c.edx = rd32(c, frame + 8);
		civ3::call(c, civ3_string_append, {buffer, c.edx}, self + 0x53);
		c.eax = frame - 0x140;
		wr32(c, frame - 0x144, civ3::call_import(c, civ3::imports::FindFirstFileA, {buffer, c.eax}, self + 0x68));
		c.ecx = rd32(c, frame - 0x144);
		civ3::call_import(c, civ3::imports::FindClose, {c.ecx}, self + 0x7b);
		return done(rd32(c, frame - 0x144) != invalid_handle ? buffer : 0);
	}
	c.edx = static_cast<uint32_t>(static_cast<int8_t>(rd8(c, civ3::globals::search_path_folder)));
	if (c.edx && search_try(c, frame, civ3::globals::search_path_folder, 0xa7, false))
		return done(buffer);
	if (search_try(c, frame, civ3::globals::search_path_base, 0x10f, false))
		return done(buffer);
	c.eax = static_cast<uint32_t>(static_cast<int8_t>(rd8(c, civ3::globals::search_path_last)));
	if (!c.eax)
		return done(0);
	return done(search_try(c, frame, civ3::globals::search_path_last, 0x183, true) ? buffer : 0);
}

// fopen(name, mode) of where the search path finds the file, or of the name
// itself.
CIV3_CDECL(search_path_fopen) {
	constexpr uint32_t self = civ3::entries::search_path_fopen;
	const uint32_t frame = civ3::enter_frame(c, 0x44);
	c.eax = rd32(c, frame + 8);
	wr32(c, frame - 4, civ3::call(c, civ3_search_path_find, {c.eax}, self + 0x12));
	if (!rd32(c, frame - 4)) {
		c.ecx = rd32(c, frame + 8);
		wr32(c, frame - 4, c.ecx);
	}
	c.edx = rd32(c, frame + 0xc);
	c.eax = rd32(c, frame - 4);
	civ3::call(c, civ3_fopen, {c.eax, c.edx}, self + 0x31);
	civ3::leave_frame(c);
	return c.eax;
}

// ------------------------------------------------------------ mapped files

// close(): the view unmapped, and the mapping and the file closed.
CIV3_THISCALL(mapped_file_close, 0) {
	constexpr uint32_t self = civ3::entries::mapped_file_close;
	const MappedFile file(c, c.ecx);
	enter_method(c, 0x44);
	c.eax = file.addr;
	if (file.view().get()) {
		c.ecx = file.addr;
		c.edx = file.view().get();
		civ3::call_import(c, civ3::imports::UnmapViewOfFile, {c.edx}, self + 0x22);
		c.eax = file.addr;
		file.view() = nullptr;
	}
	c.ecx = file.addr;
	if (file.mapping()) {
		c.edx = file.addr;
		c.eax = file.mapping();
		civ3::call_import(c, civ3::imports::CloseHandle, {c.eax}, self + 0x42);
		c.ecx = file.addr;
		file.mapping() = 0;
	}
	c.edx = file.addr;
	if (file.handle() != invalid_handle) {
		c.eax = file.addr;
		c.ecx = file.handle();
		civ3::call_import(c, civ3::imports::CloseHandle, {c.ecx}, self + 0x62);
		c.edx = file.addr;
		file.handle() = invalid_handle;
	}
	civ3::leave_frame(c);
	return c.eax;
}

// open(path, sequential): what it had closed, the file found along the
// search path (or `path` itself) opened and mapped whole; returns the view,
// or 0, with nothing open.
CIV3_THISCALL(mapped_file_open, 2) {
	constexpr uint32_t self = civ3::entries::mapped_file_open;
	const MappedFile file(c, c.ecx);
	const uint32_t frame = enter_method(c, 0x50);
	const uint32_t flags = frame - 8, found = frame - 0xc;
	const auto done = [&](uint32_t result) {
		c.eax = result;
		civ3::leave_frame(c);
		return result;
	};
	wr32(c, flags, attribute_normal);
	if (rd32(c, frame + 0xc)) {
		c.eax = rd32(c, flags) | sequential_scan;
		wr32(c, flags, c.eax);
	} else {
		c.ecx = rd32(c, flags) | random_access;
		wr32(c, flags, c.ecx);
	}
	c.ecx = file.addr;
	civ3::call(c, civ3_mapped_file_close, {}, self + 0x3a);
	c.edx = rd32(c, frame + 8);
	wr32(c, found, civ3::call(c, civ3_search_path_find, {c.edx}, self + 0x43));
	if (!rd32(c, found)) {
		c.eax = rd32(c, frame + 8);
		wr32(c, found, c.eax);
	}
	c.ecx = rd32(c, flags);
	c.edx = rd32(c, found);
	c.eax = civ3::call_import(c, civ3::imports::CreateFileA,
	                          {c.edx, generic_read, share_read, 0, open_existing, c.ecx, 0}, self + 0x70);
	c.ecx = file.addr;
	file.handle() = c.eax;
	c.edx = file.addr;
	if (file.handle() == invalid_handle) {
		// GetLastError's result is compared with ERROR_FILE_NOT_FOUND, but
		// both ways return 0.
		wr32(c, frame - 0x10, civ3::call_import(c, civ3::imports::GetLastError, {}, self + 0x85));
		return done(0);
	}
	c.eax = file.addr;
	c.ecx = file.handle();
	c.eax = civ3::call_import(c, civ3::imports::CreateFileMappingA, {c.ecx, 0, page_readonly, 0, 0, 0}, self + 0xb0);
	c.edx = file.addr;
	file.mapping() = c.eax;
	c.eax = file.addr;
	if (!file.mapping()) {
		c.ecx = file.addr;
		civ3::call(c, civ3_mapped_file_close, {}, self + 0xc7);
		return done(0);
	}
	c.ecx = file.addr;
	c.edx = file.mapping();
	c.eax = civ3::call_import(c, civ3::imports::MapViewOfFile, {c.edx, file_map_read, 0, 0, 0}, self + 0xe0);
	c.ecx = file.addr;
	file.view().set(c.eax);
	c.edx = file.addr;
	if (!file.view().get()) {
		c.ecx = file.addr;
		civ3::call(c, civ3_mapped_file_close, {}, self + 0xf7);
		return done(0);
	}
	c.eax = file.addr;
	c.ecx = file.handle();
	c.eax = civ3::call_import(c, civ3::imports::GetFileSize, {c.ecx, 0}, self + 0x10a);
	c.edx = file.addr;
	file.file_size() = c.eax;
	c.eax = file.addr;
	return done(file.view().get());
}

// ------------------------------------------------------------ the text reader

// The constructor: no file, its name empty.
CIV3_THISCALL(text_reader_construct, 0) {
	const TextReader reader(c, c.ecx);
	enter_method(c, 0x44);
	reader.vtable() = civ3::globals::text_reader_vtable;
	wr8(c, reader.addr + offsetof(civ3::TextReaderLayout, name), 0);
	reader.next() = nullptr;
	reader.stream() = nullptr;
	reader.line() = nullptr;
	reader.field() = nullptr;
	c.eax = c.ecx = c.edx = reader.addr;
	civ3::leave_frame(c);
	return reader.addr;
}

// close(): the file closed, if one is open.
CIV3_THISCALL(text_reader_close, 0) {
	const TextReader reader(c, c.ecx);
	enter_method(c, 0x44);
	c.eax = reader.addr;
	if (const uint32_t stream = reader.stream().get()) {
		c.ecx = reader.addr;
		c.edx = stream;
		civ3::call(c, civ3_fclose, {stream}, civ3::entries::text_reader_close + 0x27);
		c.eax = reader.addr;
		reader.stream() = nullptr;
	}
	civ3::leave_frame(c);
	return c.eax;
}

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
// Every local is in the frame and read back from it, `this` too: "#" and a
// key of 0x4f bytes or more run past their buffer into them, as in the
// original.
CIV3_THISCALL(text_reader_open, 2) {
	constexpr uint32_t at = civ3::entries::text_reader_open;
	constexpr uint32_t line_field = offsetof(civ3::TextReaderLayout, line);
	const uint32_t frame = enter_method(c, 0x9c);
	const uint32_t found = frame - 8, offset = frame - 0xc, key_buffer = frame - 0x5c;
	const uint32_t name_arg = frame + 8, key_arg = frame + 0xc;
	const auto self = [&] { return rd32(c, frame - 4); };
	const auto reader = [&] { return TextReader(c, self()); };
	const auto done = [&](uint32_t result) {
		c.eax = result;
		civ3::leave_frame(c);
		return result;
	};
	wr32(c, found, 0);
	bool open_named = false;
	if (rd32(c, name_arg)) {
		c.eax = rd32(c, name_arg);
		c.eax = civ3::call(c, civ3_strlen, {c.eax}, at + 0x29);
		c.ecx = self() + 4;
		c.edx = rd32(c, name_arg);
		open_named = civ3::call(c, civ3__strnicmp, {c.edx, c.ecx, c.eax}, at + 0x3d) != 0;
	}
	if (open_named) {
		c.eax = rd32(c, name_arg);
		c.ecx = self() + 4;
		civ3::call(c, civ3_strcpy, {c.ecx, c.eax}, at + 0x58);
		c.edx = self() + 4;
		if (!civ3::call(c, civ3_strchr, {c.edx, '.'}, at + 0x69)) {
			c.eax = self() + 4;
			civ3::call(c, civ3_strcat, {c.eax, civ3::globals::str_txt}, at + 0x81);
		}
		c.ecx = self();
		civ3::call(c, civ3_text_reader_close, {}, at + 0x8c);
		c.ecx = self() + 4;
		c.eax = civ3::call(c, civ3_search_path_fopen, {c.ecx, civ3::globals::str_rt}, at + 0x9d);
		c.edx = self();
		reader().stream().set(c.eax);
		c.eax = self();
		if (!reader().stream().get())
			return done(1);
		c.ecx = self() + 0x108;
		civ3::call(c, civ3_strcpy, {c.ecx, civ3::globals::search_path_buffer}, at + 0xd3);
	} else {
		c.edx = self();
		if (reader().stream().get()) {
			wr32(c, found, 1);
		} else {
			c.eax = self() + 4;
			c.eax = civ3::call(c, civ3_search_path_fopen, {c.eax, civ3::globals::str_rt}, at + 0xfe);
			c.ecx = self();
			reader().stream().set(c.eax);
			c.edx = self();
			if (!reader().stream().get())
				return done(1);
			c.eax = self() + 0x108;
			civ3::call(c, civ3_strcpy, {c.eax, civ3::globals::search_path_buffer}, at + 0x133);
		}
	}
	if (!rd32(c, key_arg))
		return done(0);
	c.ecx = key_buffer;
	civ3::call(c, civ3_strcpy, {c.ecx, civ3::globals::str_hash}, at + 0x14a);
	c.edx = rd32(c, key_arg);
	c.eax = key_buffer;
	civ3::call(c, civ3_strcat, {c.eax, c.edx}, at + 0x15a);
	c.ecx = rd32(c, key_arg);
	c.edx = self() + 4;
	wr32(c, offset, civ3::call(c, civ3_text_index_find, {c.edx, c.ecx}, at + 0x176));
	if (static_cast<int32_t>(rd32(c, offset)) >= 0) {
		c.eax = rd32(c, offset);
		c.ecx = rd32(c, key_arg);
		civ3::call(c, civ3_debug_trace, {civ3::globals::str_seeking_to, c.ecx, c.eax, 0, 0}, at + 0x198);
		c.edx = rd32(c, offset);
		c.eax = self();
		c.ecx = reader().stream().get();
		civ3::call(c, civ3_fseek, {c.ecx, c.edx, 0}, at + 0x1b0);
		wr32(c, found, 1);
	}
	for (;;) {
		c.edx = self();
		c.eax = reader().stream().get();
		c.ecx = CrtFile(c, c.eax).flag() & CrtFile::eof;
		if (c.ecx) {
			if (!rd32(c, found))
				return done(1);
			wr32(c, found, 0);
			c.edx = self();
			c.eax = reader().stream().get();
			civ3::call(c, civ3_rewind, {c.eax}, at + 0x1e9);
		}
		c.ecx = self();
		c.edx = reader().stream().get();
		c.eax = self();
		c.ecx = rd32(c, c.eax + line_field);
		if (!civ3::call(c, civ3_fgets, {c.ecx, TextReader::line_max, c.edx}, at + 0x216)) {
			c.edx = self();
			c.eax = reader().stream().get();
			c.ecx = CrtFile(c, c.eax).flag() & CrtFile::eof;
			if (!c.ecx) {
				c.ecx = self();
				civ3::call(c, civ3_text_reader_close, {}, at + 0x238);
				return done(1);
			}
		}
		c.edx = self();
		c.eax = reader().stream().get();
		c.ecx = CrtFile(c, c.eax).flag() & CrtFile::eof;
		if (!c.ecx) {
			c.edx = self();
			c.eax = rd32(c, c.edx + line_field);
			civ3::call(c, civ3_string_strip_newline, {c.eax}, at + 0x261);
			c.ecx = self();
			c.edx = rd32(c, c.ecx + line_field);
			civ3::call(c, civ3_string_trim, {c.edx}, at + 0x273);
		}
		c.eax = self();
		c.ecx = rd32(c, c.eax + line_field);
		c.edx = key_buffer;
		if (!civ3::call(c, civ3__stricmp, {c.edx, c.ecx}, at + 0x289))
			break;
	}
	c.eax = self();
	c.ecx = self();
	c.edx = reader().line().get();
	TextReader(c, c.eax).next().set(c.edx);
	return done(0);
}

// read_line(): the next line, trimmed, which `next` then points to; an
// empty line once a read fails, and null once the reader is at the end. A
// line of more than 0x1fe bytes goes on as the next one.
CIV3_THISCALL(text_reader_read_line, 0) {
	constexpr uint32_t at = civ3::entries::text_reader_read_line;
	const TextReader reader(c, c.ecx);
	enter_method(c, 0x44);
	const auto done = [&](uint32_t result) {
		c.eax = result;
		civ3::leave_frame(c);
		return result;
	};
	c.eax = reader.addr;
	c.ecx = reader.stream().get();
	c.edx = CrtFile(c, c.ecx).flag() & CrtFile::eof;
	if (c.edx) {
		c.eax = reader.addr;
		c.ecx = reader.line().get();
		wr8(c, c.ecx, 0);
		return done(0);
	}
	c.edx = reader.addr;
	c.eax = reader.stream().get();
	c.ecx = reader.addr;
	c.edx = reader.line().get();
	if (!civ3::call(c, civ3_fgets, {c.edx, TextReader::line_max, c.eax}, at + 0x4d)) {
		c.eax = reader.addr;
		c.ecx = reader.line().get();
		wr8(c, c.ecx, 0);
		c.edx = reader.addr;
		return done(reader.line().get());
	}
	c.eax = reader.addr;
	c.ecx = reader.line().get();
	civ3::call(c, civ3_string_strip_newline, {c.ecx}, at + 0x7a);
	c.edx = reader.addr;
	c.eax = reader.line().get();
	civ3::call(c, civ3_string_trim, {c.eax}, at + 0x8c);
	c.ecx = reader.addr;
	c.edx = reader.addr;
	c.eax = reader.line().get();
	reader.next().set(c.eax);
	c.ecx = reader.addr;
	return done(reader.line().get());
}

// The global reader's open(name, key).
CIV3_CDECL(text_open) {
	const uint32_t frame = civ3::enter_frame(c, 0x40);
	c.eax = rd32(c, frame + 0xc);
	c.ecx = rd32(c, frame + 8);
	const uint32_t name = c.ecx;
	c.ecx = civ3::globals::text_reader;
	civ3::call(c, civ3_text_reader_open, {name, c.eax}, civ3::entries::text_open + 0x1b);
	civ3::leave_frame(c);
	return c.eax;
}

// The global reader's read_line().
CIV3_CDECL(text_read_line) {
	civ3::enter_frame(c, 0x40);
	c.ecx = civ3::globals::text_reader;
	civ3::call(c, civ3_text_reader_read_line, {}, civ3::entries::text_read_line + 0x13);
	civ3::leave_frame(c);
	return c.eax;
}

#else

namespace {

// A register with its low byte replaced, as `mov cl, ...` leaves it.
uint32_t low8(uint32_t r, uint32_t v) { return (r & ~0xFFu) | (v & 0xFF); }

bool at_eof(const rc::Cpu& c, uint32_t stream) { return CrtFile(c, stream).flag() & CrtFile::eof; }

// GOG's inlined string functions, as their instructions leave the registers.

// `or ecx, -1; repne scasb` from s, with al 0: edi one past its NUL, ecx the
// complement of the bytes scanned. Returns the string's length.
uint32_t scan(rc::Cpu& c, uint32_t s) {
	const auto n = static_cast<uint32_t>(std::strlen(civ3::ptr(c, s)));
	c.edi = s + n + 1;
	c.ecx = ~(n + 1);
	return n;
}

// `rep movsd` then `rep movsb`: n bytes copied forwards, a dword at a time,
// which leaves esi and edi past them and ecx 0.
void movs(rc::Cpu& c, uint32_t dst, uint32_t src, uint32_t n) {
	for (uint32_t k = n >> 2; k; --k, src += 4, dst += 4) wr32(c, dst, rd32(c, src));
	for (uint32_t k = n & 3; k; --k) wr8(c, dst++, rd8(c, src++));
	c.esi = src;
	c.edi = dst;
	c.ecx = 0;
}

// strcat(dst, src) as GOG inlines it, eax 0 (al the byte scanned for): src's
// bytes counted into edx, with the NUL, then copied to dst's end. `between`
// runs between the dwords' copy and the bytes', where the original pushes.
template <class F> void inline_strcat(rc::Cpu& c, uint32_t dst, uint32_t src, F between) {
	const uint32_t n = scan(c, src) + 1;
	c.esi = src;
	c.edx = n;
	const uint32_t end = dst + scan(c, dst);
	c.ecx = n;
	c.edi = end;
	movs(c, end, src, n & ~3u);
	between();
	movs(c, c.edi, c.esi, n & 3);
}
void inline_strcat(rc::Cpu& c, uint32_t dst, uint32_t src) {
	inline_strcat(c, dst, src, [] {});
}

// strcpy(dst, src) as GOG inlines it: a byte at a time through cl, from eax,
// with edx the distance to dst.
void inline_strcpy(rc::Cpu& c, uint32_t dst, uint32_t src) {
	c.edx = dst - src;
	c.eax = src;
	uint8_t b;
	do {
		b = rd8(c, c.eax);
		wr8(c, c.edx + c.eax, b);
		++c.eax;
	} while (b);
	c.ecx = low8(c.ecx, 0);
}

// The search buffer copied to the reader's path, as open does after it has
// opened the file: `this` is in ebp.
void copy_path(rc::Cpu& c) {
	constexpr uint32_t buffer = civ3::globals::search_path_buffer;
	c.ecx = c.ebp - buffer;
	inline_strcpy(c, c.ebp + offsetof(civ3::TextReaderLayout, path), buffer);
}

} // namespace

// ------------------------------------------------------------ strings

CIV3_CDECL(string_strip_newline) {
	c.eax = A(0);
	if (const uint32_t lf = civ3::call(c, civ3_strrchr, {c.eax, '\n'}, civ3::entries::string_strip_newline + 0xc))
		wr8(c, lf, 0);
	return c.eax;
}

CIV3_CDECL(string_trim_end) {
	constexpr uint32_t self = civ3::entries::string_trim_end;
	c.edx = A(0);
	push(c, c.esi);
	push(c, c.edi);
	const uint32_t s = c.edx;
	c.eax = 0;
	c.ecx = scan(c, s);
	c.eax = rd8(c, c.ecx + s - 1);
	c.esi = c.ecx + s - 1;
	if (civ3::call(c, civ3_isspace, {c.eax}, self + 0x20)) {
		do {
			wr8(c, c.esi, 0);
			--c.esi;
			c.ecx = rd8(c, c.esi);
		} while (civ3::call(c, civ3_isspace, {c.ecx}, self + 0x35));
	}
	c.edi = pop(c);
	c.esi = pop(c);
	return c.eax;
}

CIV3_CDECL(string_trim_start) {
	constexpr uint32_t self = civ3::entries::string_trim_start;
	push(c, c.esi);
	push(c, c.edi);
	c.edi = A(2);
	c.eax = 0;
	c.esi = c.edi;
	c.eax = rd8(c, c.edi);
	if (civ3::call(c, civ3_isspace, {c.eax}, self + 0x12)) {
		do {
			++c.esi;
			c.ecx = rd8(c, c.esi);
		} while (civ3::call(c, civ3_isspace, {c.ecx}, self + 0x24));
		if (c.esi != c.edi)
			inline_strcpy(c, c.edi, c.esi);
	}
	c.edi = pop(c);
	c.esi = pop(c);
	return c.eax;
}

CIV3_CDECL(string_trim) {
	constexpr uint32_t self = civ3::entries::string_trim;
	push(c, c.esi);
	c.esi = A(1);
	push(c, c.esi);
	civ3::call(c, civ3_string_trim_end, {}, self + 0xb);
	push(c, c.esi);
	civ3::call(c, civ3_string_trim_start, {}, self + 0x11);
	c.esp += 8;
	c.esi = pop(c);
	return c.eax;
}

// ------------------------------------------------------------ the search path

namespace {

// One of the search path's tries of a folder, as search_path_find's of
// Steam (above), with FindFirstFileA in ebx and the name in ebp; the offset
// of each call's return address follows from the try's FindFirstFileA's.
bool search_try(rc::Cpu& c, uint32_t dir, uint32_t at) {
	constexpr uint32_t self = civ3::entries::search_path_find;
	constexpr uint32_t buffer = civ3::globals::search_path_buffer;
	c.eax = 0;
	wr8(c, buffer, 0);
	inline_strcat(c, buffer, dir);
	const uint32_t data = c.esp + 0x10;
	inline_strcat(c, buffer, c.ebp, [&] {
		c.eax = data;
		push(c, c.eax);
	});
	push(c, buffer);
	c.eax = civ3::call_indirect(c, c.ebx, {}, self + at);
	c.esp += 8;
	if (c.eax == invalid_handle)
		return false;
	civ3::call_import(c, civ3::imports::FindClose, {c.eax}, self + at + 0xc);
	return true;
}

} // namespace

CIV3_CDECL(search_path_find) {
	constexpr uint32_t self = civ3::entries::search_path_find;
	constexpr uint32_t buffer = civ3::globals::search_path_buffer;
	c.esp -= 0x140;
	push(c, c.ebx);
	push(c, c.ebp);
	c.ebp = rd32(c, c.esp + 0x14c);
	push(c, c.esi);
	push(c, c.edi);
	const auto done = [&](uint32_t result) {
		c.edi = pop(c);
		c.esi = pop(c);
		c.ebp = pop(c);
		c.eax = result;
		c.ebx = pop(c);
		c.esp += 0x140;
		return result;
	};
	if (!c.ebp)
		return done(0);
	if (c.ebp == buffer)
		return done(buffer);
	if (rd8(c, c.ebp + 1) == ':') {
		c.eax = 0;
		wr8(c, buffer, 0);
		const uint32_t data = c.esp + 0x10;
		inline_strcat(c, buffer, c.ebp, [&] {
			c.eax = data;
			push(c, c.eax);
		});
		push(c, buffer);
		c.eax = civ3::call_import(c, civ3::imports::FindFirstFileA, {}, self + 0x78);
		c.esp += 8;
		c.esi = c.eax;
		civ3::call_import(c, civ3::imports::FindClose, {c.esi}, self + 0x81);
		return done(c.esi != invalid_handle ? buffer : 0);
	}
	c.eax = low8(c.eax, rd8(c, civ3::globals::search_path_folder));
	c.ebx = rd32(c, civ3::imports::FindFirstFileA);
	if (c.eax & 0xff && search_try(c, civ3::globals::search_path_folder, 0x113))
		return done(buffer);
	if (search_try(c, civ3::globals::search_path_base, 0x197))
		return done(buffer);
	c.eax = low8(c.eax, rd8(c, civ3::globals::search_path_last));
	if (!(c.eax & 0xff))
		return done(0);
	return done(search_try(c, civ3::globals::search_path_last, 0x228) ? buffer : 0);
}

// fopen(name, mode) of where the search path finds the file, or of the name
// itself: the name in its argument's slot replaced, and a jump to fopen.
CIV3_CDECL(search_path_fopen) {
	push(c, c.esi);
	c.esi = A(1);
	c.eax = civ3::call(c, civ3_search_path_find, {c.esi}, civ3::entries::search_path_fopen + 0xb);
	if (!c.eax)
		c.eax = c.esi;
	c.esi = pop(c);
	wr32(c, c.esp + 4, c.eax);
	const uint32_t esp = c.esp;
	civ3_fopen(c);
	c.esp = esp;
	return c.eax;
}

// ------------------------------------------------------------ mapped files

CIV3_THISCALL(mapped_file_close, 0) {
	constexpr uint32_t self = civ3::entries::mapped_file_close;
	push(c, c.esi);
	c.esi = c.ecx;
	const MappedFile file(c, c.esi);
	push(c, c.edi);
	c.eax = file.view().get();
	if (c.eax) {
		civ3::call_import(c, civ3::imports::UnmapViewOfFile, {c.eax}, self + 0x12);
		file.view() = nullptr;
	}
	c.eax = file.mapping();
	c.edi = rd32(c, civ3::imports::CloseHandle);
	if (c.eax) {
		civ3::call_indirect(c, c.edi, {c.eax}, self + 0x2b);
		file.mapping() = 0;
	}
	c.eax = file.handle();
	if (c.eax != invalid_handle) {
		civ3::call_indirect(c, c.edi, {c.eax}, self + 0x3b);
		file.handle() = invalid_handle;
	}
	c.edi = pop(c);
	c.esi = pop(c);
	return c.eax;
}

CIV3_THISCALL(mapped_file_open, 2) {
	constexpr uint32_t self = civ3::entries::mapped_file_open;
	push(c, c.ebx);
	push(c, c.esi);
	c.esi = rd32(c, c.esp + 0x10);
	push(c, c.edi);
	c.esi = (c.esi ? sequential_scan : random_access) | attribute_normal;
	c.edi = c.ecx;
	const MappedFile file(c, c.edi);
	const auto done = [&](uint32_t result) {
		c.edi = pop(c);
		c.esi = pop(c);
		c.eax = result;
		c.ebx = pop(c);
		return result;
	};
	civ3::call(c, civ3_mapped_file_close, {}, self + 0x1e);
	c.ebx = rd32(c, c.esp + 0x10);
	c.eax = civ3::call(c, civ3_search_path_find, {c.ebx}, self + 0x28);
	if (!c.eax)
		c.eax = c.ebx;
	c.eax = civ3::call_import(c, civ3::imports::CreateFileA,
	                          {c.eax, generic_read, share_read, 0, open_existing, c.esi, 0}, self + 0x46);
	file.handle() = c.eax;
	if (c.eax == invalid_handle) {
		civ3::call_import(c, civ3::imports::GetLastError, {}, self + 0x54);
		return done(0);
	}
	c.eax = civ3::call_import(c, civ3::imports::CreateFileMappingA, {c.eax, 0, page_readonly, 0, 0, 0}, self + 0x6d);
	file.mapping() = c.eax;
	if (!c.eax) {
		c.ecx = c.edi;
		civ3::call(c, civ3_mapped_file_close, {}, self + 0x7b);
		return done(0);
	}
	c.eax = civ3::call_import(c, civ3::imports::MapViewOfFile, {c.eax, file_map_read, 0, 0, 0}, self + 0x92);
	file.view().set(c.eax);
	if (!c.eax) {
		c.ecx = c.edi;
		civ3::call(c, civ3_mapped_file_close, {}, self + 0xa0);
		return done(0);
	}
	c.eax = file.handle();
	file.file_size() = civ3::call_import(c, civ3::imports::GetFileSize, {c.eax, 0}, self + 0xb4);
	return done(file.view().get());
}

// ------------------------------------------------------------ the text reader

CIV3_THISCALL(text_reader_construct, 0) {
	const TextReader reader(c, c.ecx);
	c.eax = c.ecx;
	c.ecx = 0;
	reader.vtable() = civ3::globals::text_reader_vtable;
	wr8(c, reader.addr + offsetof(civ3::TextReaderLayout, name), 0);
	reader.next() = nullptr;
	reader.stream() = nullptr;
	reader.line() = nullptr;
	reader.field() = nullptr;
	return reader.addr;
}

CIV3_THISCALL(text_reader_close, 0) {
	push(c, c.esi);
	c.esi = c.ecx;
	const TextReader reader(c, c.esi);
	c.eax = reader.stream().get();
	if (c.eax) {
		civ3::call(c, civ3_fclose, {c.eax}, civ3::entries::text_reader_close + 0x13);
		reader.stream() = nullptr;
	}
	c.esi = pop(c);
	return c.eax;
}

// open(name, key), as Steam's (above), with `this` in ebp. The locals are in
// registers but for whether the search may go round, and the key's buffer,
// which a long key runs past into the return address and the arguments.
CIV3_THISCALL(text_reader_open, 2) {
	constexpr uint32_t at = civ3::entries::text_reader_open;
	const uint32_t entry = c.esp;
	const uint32_t found = entry - 0x54, key_buffer = entry - 0x50;
	c.esp -= 0x54;
	push(c, c.ebx);
	push(c, c.ebp);
	push(c, c.esi);
	c.esi = rd32(c, entry + 4);
	push(c, c.edi);
	c.ebp = c.ecx;
	const TextReader reader(c, c.ebp);
	const auto done = [&](uint32_t result) {
		c.edi = pop(c);
		c.esi = pop(c);
		c.ebp = pop(c);
		c.eax = result;
		c.ebx = pop(c);
		c.esp += 0x54;
		return result;
	};
	wr32(c, found, 0);
	bool open_named = false;
	if (c.esi) {
		c.eax = 0;
		c.ecx = scan(c, c.esi);
		c.ebx = c.ebp + 4;
		open_named = civ3::call(c, civ3__strnicmp, {c.esi, c.ebx, c.ecx}, at + 0x34) != 0;
	}
	if (open_named) {
		inline_strcpy(c, c.ebx, c.esi);
		if (!civ3::call(c, civ3_strchr, {c.ebx, '.'}, at + 0x57))
			inline_strcat(c, c.ebx, civ3::globals::str_txt);
		c.ecx = c.ebp;
		civ3::call(c, civ3_text_reader_close, {}, at + 0x8d);
		c.eax = civ3::call(c, civ3_search_path_fopen, {c.ebx, civ3::globals::str_rt}, at + 0x98);
		reader.stream().set(c.eax);
		if (!c.eax)
			return done(1);
		copy_path(c);
	} else if ((c.eax = reader.stream().get())) {
		wr32(c, found, 1);
	} else {
		c.edx = c.ebp + 4;
		c.eax = civ3::call(c, civ3_search_path_fopen, {c.edx, civ3::globals::str_rt}, at + 0xf1);
		reader.stream().set(c.eax);
		if (!c.eax)
			return done(1);
		copy_path(c);
	}
	c.ebx = rd32(c, entry + 8);
	c.eax = 0;
	if (!c.ebx)
		return done(0);
	// "#", a byte at a time through cl, indexed by eax.
	uint8_t b;
	do {
		b = rd8(c, civ3::globals::str_hash + c.eax);
		wr8(c, key_buffer + c.eax, b);
		++c.eax;
	} while (b);
	c.ecx = low8(c.ecx, 0);
	c.eax = 0;
	inline_strcat(c, key_buffer, c.ebx, [&] {
		push(c, c.ebx);
		c.eax = c.ebp + 4;
		push(c, c.eax);
	});
	c.esi = civ3::call(c, civ3_text_index_find, {}, at + 0x17c);
	c.edi = 0;
	c.esp += 8;
	if (static_cast<int32_t>(c.esi) >= 0) {
		push(c, c.edi);
		push(c, c.edi);
		push(c, c.esi);
		push(c, c.ebx);
		push(c, civ3::globals::str_seeking_to);
		civ3::call(c, civ3_debug_trace, {}, at + 0x195);
		c.ecx = reader.stream().get();
		push(c, c.edi);
		push(c, c.esi);
		push(c, c.ecx);
		civ3::call(c, civ3_fseek, {}, at + 0x1a3);
		c.esp += 0x20;
		wr32(c, found, 1);
	}
	c.ebx = low8(c.ebx, CrtFile::eof);
	for (;;) {
		c.eax = reader.stream().get();
		if (at_eof(c, c.eax)) {
			if (rd32(c, found) == c.edi)
				return done(1);
			push(c, c.eax);
			wr32(c, found, c.edi);
			civ3::call(c, civ3_rewind, {}, at + 0x1cf);
			c.esp += 4;
		}
		c.edx = reader.stream().get();
		c.eax = reader.line().get();
		if (!civ3::call(c, civ3_fgets, {c.eax, TextReader::line_max, c.edx}, at + 0x1ea)) {
			c.ecx = reader.stream().get();
			if (!at_eof(c, c.ecx)) {
				c.ecx = c.ebp;
				civ3::call(c, civ3_text_reader_close, {}, at + 0x25b);
				return done(1);
			}
		}
		c.edx = reader.stream().get();
		if (!at_eof(c, c.edx)) {
			c.eax = reader.line().get();
			push(c, c.eax);
			civ3::call(c, civ3_string_strip_newline, {}, at + 0x213);
			c.ecx = reader.line().get();
			push(c, c.ecx);
			civ3::call(c, civ3_string_trim, {}, at + 0x21f);
			c.esp += 8;
		}
		c.edx = reader.line().get();
		c.eax = key_buffer;
		if (!civ3::call(c, civ3__stricmp, {c.eax, c.edx}, at + 0x233))
			break;
	}
	c.ecx = reader.line().get();
	reader.next().set(c.ecx);
	return done(0);
}

CIV3_THISCALL(text_reader_read_line, 0) {
	constexpr uint32_t at = civ3::entries::text_reader_read_line;
	push(c, c.esi);
	c.esi = c.ecx;
	const TextReader reader(c, c.esi);
	c.eax = reader.stream().get();
	if (at_eof(c, c.eax)) {
		c.eax = reader.line().get();
		c.esi = pop(c);
		wr8(c, c.eax, 0);
		return 0;
	}
	c.ecx = reader.line().get();
	if (!civ3::call(c, civ3_fgets, {c.ecx, TextReader::line_max, c.eax}, at + 0x2e)) {
		c.edx = reader.line().get();
		wr8(c, c.edx, c.eax);
		c.eax = reader.line().get();
		c.esi = pop(c);
		return c.eax;
	}
	c.eax = reader.line().get();
	push(c, c.eax);
	civ3::call(c, civ3_string_strip_newline, {}, at + 0x51);
	c.ecx = reader.line().get();
	push(c, c.ecx);
	civ3::call(c, civ3_string_trim, {}, at + 0x5d);
	c.eax = reader.line().get();
	c.esp += 8;
	reader.next().set(c.eax);
	c.esi = pop(c);
	return c.eax;
}

CIV3_CDECL(text_open) {
	c.eax = A(1);
	c.ecx = A(0);
	const uint32_t name = c.ecx;
	c.ecx = civ3::globals::text_reader;
	return civ3::call(c, civ3_text_reader_open, {name, c.eax}, civ3::entries::text_open + 0x14);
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
