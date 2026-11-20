// The engine's INI file (civ3/include/civ3/engine/ini_file.h).
//
// The original copies the process's current directory with
// GetCurrentDirectoryA the first time a file without a folder of its own is
// read. That is always the game's folder: the game relies on it, the
// original file browser, the only code that changed it, set it back before
// anything read a file again, and the hand-written one never changes it. So
// the copy is of the platform's name for the game's folder, made on the heap
// as the original's, which the file owns.

#include "civ3/engine/ini_file.h"

#include "civ3/crt/runtime.h"
#include "civ3/engine/files.h"
#include "civ3/override.h"
#include "platform/vfs.h"

CIV3_HAND_WRITTEN(text_reader_close);
CIV3_HAND_WRITTEN(text_reader_base_destruct);

#include <bit>
#include <cstring>
#include <string>
#include <string_view>

namespace {

// strcpy's: the bytes and the NUL.
void put(rc::Cpu& c, uint32_t to, std::string_view s) {
	civ3::guest_copy(c, to, s.data(), s.size());
	rc::wr8(c.mem, to + static_cast<uint32_t>(s.size()), 0);
	RC_AUDIT_WRITE(to, static_cast<uint32_t>(s.size() + 1));
}

// A copy of the string at `from` on the heap (operator new's), as the
// original's strlen, new and copy loop make it.
uint32_t copy_string(rc::Cpu& c, uint32_t from) {
	const std::string_view text = civ3::ptr(c, from);
	const uint32_t to = civ3::direct<civ3::crt::operator_new>(c, static_cast<uint32_t>(text.size() + 1)).addr;
	put(c, to, text);
	return to;
}

} // namespace

void civ3::ini_file::set_path(rc::Cpu& c, IniFile file, gaddr<char> path) {
	if (!path.addr) return;
	if (file.name().get()) civ3::direct<crt::operator_delete>(c, gaddr<void>(file.name().get()));
	char* const slash = std::strrchr(civ3::ptr(c, path.addr), '\\');
	if (!slash) {
		file.name().set(copy_string(c, path.addr));
		return;
	}
	const uint32_t at = path.addr + static_cast<uint32_t>(slash - civ3::ptr(c, path.addr));
	rc::wr8(c.mem, at, 0);
	if (file.folder().get()) civ3::direct<crt::operator_delete>(c, gaddr<void>(file.folder().get()));
	file.folder().set(copy_string(c, path.addr));
	rc::wr8(c.mem, at, '\\');
	file.name().set(copy_string(c, at + 1));
}

bool civ3::ini_file::path(rc::Cpu& c, IniFile file) {
	if (!file.folder().get()) {
		constexpr std::string_view folder = platform::vfs::kGameFolder;
		const gaddr<void> copy = civ3::direct<crt::operator_new>(c, static_cast<uint32_t>(folder.size() + 1));
		file.folder().set(copy.addr);
		put(c, copy.addr, folder);
	}
	if (!file.folder().get() || !file.name().get() || !rc::rd8(c.mem, file.section().addr)) return false;
	const std::string folder = civ3::ptr(c, file.folder().get());
	const std::string name = civ3::ptr(c, file.name().get());
	put(c, file.path().addr, folder);
	if (folder.size() + name.size() + 1 > sizeof(IniFileLayout::path)) return false;
	put(c, file.path().addr, folder + "\\" + name);
	return true;
}

void civ3::ini_file::destruct(rc::Cpu& c, IniFile file) {
	constexpr uint32_t reader_at = 0x24c;
	rc::wr32(c.mem, file.addr, globals::ini_file_vtable);
	for (const uint32_t block : {file.folder().get(), file.name().get()})
		if (block) direct<crt::operator_delete>(c, gaddr<void>(block));
	call_method(c, civ3_text_reader_close, file.addr + reader_at);
	rc::wr32(c.mem, file.addr + reader_at, globals::text_reader_vtable);
	call_method(c, civ3_text_reader_base_destruct, file.addr + reader_at);
}

civ3::IniFile civ3::ini_file::scalar_deleting_destructor(rc::Cpu& c, IniFile file, uint32_t flags) {
	direct<destruct>(c, file);
	if (flags & 1) direct<crt::operator_delete>(c, gaddr<void>(file.addr));
	return file;
}

CIV3_ADAPTER(ini_file_path, civ3::ini_file::path);
CIV3_ADAPTER(ini_file_destruct, civ3::ini_file::destruct);
CIV3_ADAPTER(ini_file_delete, civ3::ini_file::scalar_deleting_destructor);
CIV3_ADAPTER(ini_file_set_path, civ3::ini_file::set_path);

// ------------------------------------------------------------------ reading

// The file's reads, over its text reader (at 0x24c): a section's header is
// found as a line that starts with "[section]", and a key, after it, as a
// line that starts with the key, in this section or any later one, as the
// original matches them (strncmp of the header's and the key's lengths). A
// stream at its end is read again from its start once while the header is
// looked for.
CIV3_HAND_WRITTEN(text_reader_construct);
CIV3_HAND_WRITTEN(text_reader_init);
CIV3_HAND_WRITTEN(text_reader_open);
CIV3_HAND_WRITTEN(text_reader_read_line);
CIV3_HAND_WRITTEN(string_trim);
CIV3_HAND_WRITTEN(ini_file_profile_int);
CIV3_HAND_WRITTEN(ini_file_profile_string);
CIV3_RECOMPILED(sscanf);
CIV3_RECOMPILED(atof);

namespace {

constexpr uint32_t reader_at = 0x24c;
// A FILE's flag at its end (the C runtime's _IOEOF).
constexpr uint32_t eof_flag = 0x10;

bool at_end(rc::Cpu& c, uint32_t file) {
	const civ3::TextReader reader(c, file + reader_at);
	return (civ3::CrtFile(c, reader.stream().get()).flag() & eof_flag) != 0;
}

uint32_t read_line(rc::Cpu& c, uint32_t file, uint32_t depth) {
	return civ3::method_at(c, depth, civ3_text_reader_read_line, file + reader_at);
}

void rewind_stream(rc::Cpu& c, uint32_t file) {
	civ3::direct<civ3::crt::rewind>(c, civ3::gaddr<civ3::CrtFile>(civ3::TextReader(c, file + reader_at).stream().get()));
}

bool starts(rc::Cpu& c, const std::string& prefix, uint32_t line) {
	return std::strncmp(prefix.c_str(), civ3::ptr(c, line), prefix.size()) == 0;
}

// The file opened and its key's line found, as profile_int and
// profile_string share it: the line, or 0 where the file's end comes first.
uint32_t find_key(rc::Cpu& c, uint32_t file, uint32_t section, uint32_t key, uint32_t path, uint32_t depth) {
	civ3::method_at(c, depth, civ3_text_reader_open, file + reader_at, {path, 0});
	const std::string header = std::string("[") + civ3::ptr(c, section) + "]";
	for (bool first = true;;) {
		const bool end = at_end(c, file);
		if (end && !first) return 0;
		if (end) first = false;
		const uint32_t line = read_line(c, file, depth);
		if (!line) {
			rewind_stream(c, file);
			continue;
		}
		if (starts(c, header, line)) break;
	}
	const std::string name = civ3::ptr(c, key);
	for (;;) {
		if (at_end(c, file)) return 0;
		const uint32_t line = read_line(c, file, depth);
		if (!line) {
			rewind_stream(c, file);
			continue;
		}
		if (starts(c, name, line)) return line;
	}
}

} // namespace

// profile_int(section, key, default, path) (0x00427b00): the number after
// the key's " = ", which sscanf reads into a local of the original's frame
// (at 0x10c below the entry), or `default` where the key is not found. Where
// sscanf reads no number the original returns what the local held before,
// which the stack decides; the rewrite returns `default` there, as for a key
// it does not find (docs/re/departures.md, "An INI's number that is no
// number").
CIV3_THISCALL(ini_file_profile_int, 4) {
	constexpr uint32_t depth = 0x120, value_at = 0x10c;
	const uint32_t file = c.ecx, key = A(1), fallback = A(2);
	const uint32_t entry = c.esp;
	const uint32_t line = find_key(c, file, A(0), key, A(3), depth);
	if (!line) return fallback;
	const uint32_t value = entry - value_at;
	rc::wr32(c.mem, value, fallback);
	const uint32_t after = line + static_cast<uint32_t>(std::strlen(civ3::ptr(c, key)));
	civ3::call_at(c, depth, civ3_sscanf, {after, civ3::globals::str_ini_int_format, value});
	return rc::rd32(c.mem, value);
}

// profile_string(section, key, default, buffer, size, path) (0x00427cf0):
// the key's line after its first '=' (or nothing where it has none), trimmed,
// into `buffer` (whose size it heeds not), and its length; else `default`
// copied there, and 0.
CIV3_THISCALL(ini_file_profile_string, 6) {
	constexpr uint32_t depth = 0x11c;
	const uint32_t file = c.ecx, key = A(1), fallback = A(2), buffer = A(3);
	const uint32_t line = find_key(c, file, A(0), key, A(5), depth);
	if (!line) {
		civ3::guest_strcpy(c, buffer, fallback);
		return 0;
	}
	const std::string_view text = civ3::ptr(c, line);
	size_t at = std::strlen(civ3::ptr(c, key));
	while (at < text.size())
		if (text[at++] == '=') break;
	civ3::guest_strcpy(c, buffer, line + static_cast<uint32_t>(at));
	civ3::call_at(c, depth, civ3_string_trim, {buffer});
	return static_cast<uint32_t>(std::strlen(civ3::ptr(c, buffer)));
}

// set_section(name) (0x00427660): the section the reads look in, unless the
// name is null or longer than 0x40.
CIV3_THISCALL(ini_file_set_section, 1) {
	if (A(0) && std::strlen(civ3::ptr(c, A(0))) <= 0x40) civ3::guest_strcpy(c, civ3::IniFile(c, c.ecx).section().addr, A(0));
	return c.eax;
}

namespace {
// The value of a key of the section as a string, where the file has it:
// profile_string's into `buffer`, its length (0 where it reads none), and
// whether it is "CINIError", profile_string's default, which the reads take
// for none.
struct Value {
	bool read;
	bool error;
};
Value read_value(rc::Cpu& c, uint32_t file, uint32_t key, uint32_t buffer, uint32_t depth) {
	if (!key || !civ3::direct<civ3::ini_file::path>(c, civ3::IniFile(c, file))) return {false, false};
	const civ3::IniFile f(c, file);
	if (!civ3::method_at(c, depth, civ3_ini_file_profile_string, file,
	                     {f.section().addr, key, civ3::globals::str_cini_error, buffer, 0x200, f.path().addr}))
		return {false, false};
	const bool error = std::memcmp(civ3::ptr(c, buffer), civ3::ptr(c, civ3::globals::str_cini_error), 10) == 0;
	return {!error, error};
}
} // namespace

// read_int(key, out, default) (0x004276a0): the key's number, in `out` and
// true; `default` and false where the file has no such key, or its number is
// -1 (profile_int's default). The bool in al, over what eax held.
CIV3_THISCALL(ini_file_read_int, 3) {
	const uint32_t file = c.ecx, key = A(0), out = A(1), fallback = A(2);
	if (key && civ3::direct<civ3::ini_file::path>(c, civ3::IniFile(c, file))) {
		const civ3::IniFile f(c, file);
		const uint32_t v =
		    civ3::method_at(c, 0, civ3_ini_file_profile_int, file, {f.section().addr, key, 0xffffffffu, f.path().addr});
		if (v != 0xffffffffu) {
			rc::wr32(c.mem, out, v);
			return (v & ~0xffu) | 1;
		}
		rc::wr32(c.mem, out, v);
	}
	rc::wr32(c.mem, out, fallback);
	return fallback & ~0xffu;
}

// read_float(key, out, default) (0x00427700): the key's value read by atof
// into `out` (from a copy of the string, both in the original's frame), and
// true; else `default`, as the x87 loads and stores it, and false.
CIV3_THISCALL(ini_file_read_float, 3) {
	constexpr uint32_t depth = 0x26c, buffer_at = 0x200, copy_at = 0x264;
	const uint32_t file = c.ecx, key = A(0), out = A(1), entry = c.esp;
	const uint32_t buffer = entry - buffer_at, copy = entry - copy_at;
	if (read_value(c, file, key, buffer, depth).read) {
		civ3::guest_strcpy(c, copy, buffer);
		civ3::call_at(c, depth, civ3_atof, {copy});
		rc::wrf32(c.mem, out, static_cast<float>(FST(0)));
		rc::fpop(c);
		return 1;
	}
	rc::fpush(c, static_cast<double>(std::bit_cast<float>(A(2))));
	rc::wrf32(c.mem, out, static_cast<float>(FST(0)));
	rc::fpop(c);
	return out & ~0xffu;
}

// read_string(key, out, default) (0x004277c0): the key's value in `out`, and
// true; else `default` copied there (over "CINIError" where the file gives
// that), and false. A null default would be
// "NULL" copied to address 0 and then to `out`, as the original does; its
// callers all pass one (str_none).
CIV3_THISCALL(ini_file_read_string, 3) {
	constexpr uint32_t depth = 0x214, buffer_at = 0x200;
	const uint32_t file = c.ecx, key = A(0), out = A(1), fallback = A(2);
	const uint32_t buffer = c.esp - buffer_at;
	const Value v = read_value(c, file, key, buffer, depth);
	if (v.read) {
		civ3::guest_strcpy(c, out, buffer);
		return 1;
	}
	if (v.error) civ3::guest_strcpy(c, out, civ3::globals::str_cini_error);
	if (!fallback) civ3::guest_strcpy(c, 0, civ3::globals::str_ini_null);
	civ3::guest_strcpy(c, out, fallback);
	return 0;
}

// The constructor (0x00427a00): its text reader made and given a line of
// 0x104, no folder, name, path or section, then its path set.
CIV3_THISCALL(ini_file_construct, 1) {
	const civ3::IniFile file(c, c.ecx);
	civ3::call_method(c, civ3_text_reader_construct, file.addr + reader_at);
	rc::wr32(c.mem, file.addr, civ3::globals::ini_file_vtable);
	civ3::call_method(c, civ3_text_reader_init, file.addr + reader_at, {0x104});
	file.folder() = nullptr;
	file.name() = nullptr;
	rc::wr8(c.mem, file.section().addr, 0);
	rc::wr8(c.mem, file.path().addr, 0);
	civ3::direct<civ3::ini_file::set_path>(c, file, civ3::gaddr<char>(A(0)));
	return file.addr;
}
