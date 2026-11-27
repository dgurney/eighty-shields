// The engine's INI file (civ3/include/civ3/engine/ini_file.h).
//
// The original copies the process's current directory with
// GetCurrentDirectoryA the first time a file without a folder of its own is
// read. That is always the game's folder: the game relies on it, the
// original file browser, the only code that changed it, set it back before
// anything read a file again, and the hand-written one never changes it. So
// the copy is of the platform's name for the game's folder, made on the heap
// as the original's, which the file owns.

#include "civ3/guest/bytes.h"
#include "civ3/engine/native/files.h"
#include "civ3/engine/native/text_fields.h"

namespace {
namespace source_literals {

CIV3_STRING(str_cini_error, "CINIError");
CIV3_STRING(str_ini_null, "NULL");

} // namespace source_literals
} // namespace

#include "civ3/engine/ini_file.h"

#include "civ3/crt/runtime.h"
#include "civ3/crt/scan.h"
#include "civ3/crt/strings.h"
#include "civ3/engine/files.h"
#include "civ3/guest/override.h"
#include "platform/vfs.h"


#include <bit>
#include <cstring>
#include <string>
#include <string_view>

namespace {

// strcpy's: the bytes and the NUL.
void put(civ3::Bytes to, std::string_view text) {
	to.copy(text.data(), text.size());
	to.at<uint8_t>(text.size()) = 0;
}

civ3::gaddr<char> copy_string(rc::Cpu& c, civ3::Bytes from) {
	const std::string_view text = from.str();
	const civ3::gaddr<void> to = civ3::direct<civ3::crt::operator_new>(c, static_cast<uint32_t>(text.size() + 1));
	put(civ3::Bytes(c, to), text);
	return to.as<char>();
}

} // namespace

void civ3::ini_file::set_path(rc::Cpu& c, IniFile file, gaddr<char> path) {
	if (!path) return;
	if (file.name().get()) civ3::direct<crt::operator_delete>(c, gaddr<void>(file.name().get()));
	const Bytes input(c, path);
	const size_t slash = input.str().rfind('\\');
	if (slash == std::string_view::npos) {
		file.name().set(copy_string(c, input));
		return;
	}
	input.at<uint8_t>(slash) = 0;
	if (file.folder().get()) direct<crt::operator_delete>(c, gaddr<void>(file.folder().get()));
	file.folder().set(copy_string(c, input));
	input.at<uint8_t>(slash) = '\\';
	file.name().set(copy_string(c, input + slash + 1));
}

bool civ3::ini_file::path(rc::Cpu& c, IniFile file) {
	if (!file.folder().get()) {
		constexpr std::string_view folder = platform::vfs::kGameFolder;
		const gaddr<void> copy = civ3::direct<crt::operator_new>(c, static_cast<uint32_t>(folder.size() + 1));
		file.folder().set(copy.as<char>());
		put(Bytes(c, copy), folder);
	}
	if (!file.folder().get() || !file.name().get() || !file.section().bytes()[0].get()) return false;
	const std::string folder(Bytes(file.folder()).str());
	const std::string name(Bytes(file.name()).str());
	put(civ3::bytes_of(file.path()), folder);
	if (folder.size() + name.size() + 1 > sizeof(IniFileLayout::path)) return false;
	put(civ3::bytes_of(file.path()), folder + "\\" + name);
	return true;
}

void civ3::ini_file::destruct(rc::Cpu& c, IniFile file) {
	file.vtable() = CIV3_VTABLE(ini_file_vtable);
	for (const gaddr<char> block : {file.folder().get(), file.name().get()})
		if (block) direct<crt::operator_delete>(c, block);
	const TextReader reader = file.reader();
	direct<engine::text_reader_close>(c, reader);
	reader.vtable() = CIV3_VTABLE(text_reader_vtable);
	direct<engine::text_reader_base_destruct>(c, reader);
}

civ3::IniFile civ3::ini_file::scalar_deleting_destructor(rc::Cpu& c, IniFile file, uint32_t flags) {
	direct<destruct>(c, file);
	if (flags & 1) direct<crt::operator_delete>(c, file.ptr());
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

namespace {

bool at_end(rc::Cpu& c, civ3::TextReader reader) { return civ3::crt::at_eof(c, reader.stream().get()); }

void rewind_stream(rc::Cpu& c, civ3::TextReader reader) {
	civ3::direct<civ3::crt::rewind>(c, civ3::gaddr<civ3::CrtFile>(reader.stream().get()));
}

// Return the first matching key after the section header.
civ3::Bytes find_key(rc::Cpu& c, civ3::TextReader reader, civ3::Bytes section, civ3::Bytes key,
                     civ3::gaddr<const char> path, uint32_t depth) {
	using namespace civ3;
	direct_at<engine::text_reader_open>(c, depth, reader, path, gaddr<const char>{});
	const std::string header = "[" + std::string(section.str()) + "]";
	const auto read_line = [&] { return Bytes(c, direct_at<engine::text_reader_read_line>(c, depth, reader)); };
	for (bool first = true;;) {
		const bool end = at_end(c, reader);
		if (end && !first) return Bytes(c, nullptr);
		if (end) first = false;
		const Bytes line = read_line();
		if (!line) {
			rewind_stream(c, reader);
			continue;
		}
		if (line.str().starts_with(header)) break;
	}
	const std::string name(key.str());
	for (;;) {
		if (at_end(c, reader)) return Bytes(c, nullptr);
		const Bytes line = read_line();
		if (!line) {
			rewind_stream(c, reader);
			continue;
		}
		if (line.str().starts_with(name)) return line;
	}
}

} // namespace

// profile_int(section, key, default, path) (0x00427b00): the number after
// the key's " = ", as sscanf's " = %d" (0x0068421c) reads it into a
// local of the original's frame, or `default` where the key is not found.
// Where sscanf reads no number the original returns what the local held
// before, which the stack decides; the rewrite returns `default` there, as
// for a key it does not find (docs/re/departures.md, "An INI's number that
// is no number").
int32_t civ3::ini_file::profile_int(rc::Cpu& c, IniFile file, gaddr<const char> section, gaddr<const char> key,
                                    int32_t fallback, gaddr<const char> path) {
	constexpr uint32_t depth = 0x120;
	const Bytes name(c, key);
	const Bytes line = find_key(c, file.reader(), Bytes(c, section), name, path, depth);
	if (!line) return fallback;
	namespace scan = civ3::crt::scan;
	scan::Text text{c, ((line + name.str().size()).ptr()).as<const uint8_t>()};
	int32_t value = fallback;
	scan::white(text);
	if (scan::literal(text, '=')) {
		scan::white(text);
		scan::decimal(text, value);
	}
	return value;
}
CIV3_ADAPTER(ini_file_profile_int, civ3::ini_file::profile_int);

// profile_string(section, key, default, buffer, size, path) (0x00427cf0):
// the key's line after its first '=' (or nothing where it has none), trimmed,
// into `buffer` (whose size it heeds not), and its length; else `default`
// copied there, and 0.
uint32_t civ3::ini_file::profile_string(rc::Cpu& c, IniFile file, gaddr<const char> section, gaddr<const char> key,
                                        gaddr<const char> fallback, gaddr<char> output, uint32_t, gaddr<const char> path) {
	constexpr uint32_t depth = 0x11c;
	const Bytes name(c, key), buffer(c, output);
	const Bytes line = find_key(c, file.reader(), Bytes(c, section), name, path, depth);
	if (!line) {
		buffer.strcpy(Bytes(c, fallback));
		return 0;
	}
	const std::string_view text = line.str();
	size_t at = name.str().size();
	while (at < text.size())
		if (text[at++] == '=') break;
	buffer.strcpy(line + at);
	direct_at<engine::string_trim>(c, depth, output);
	return static_cast<uint32_t>(buffer.str().size());
}
CIV3_ADAPTER(ini_file_profile_string, civ3::ini_file::profile_string);

void civ3::ini_file::set_section(rc::Cpu& c, IniFile file, gaddr<const char> name) {
	const Bytes text(c, name);
	if (text && text.str().size() <= 0x40) civ3::bytes_of(file.section()).strcpy(text);
}
CIV3_ADAPTER(ini_file_set_section, civ3::ini_file::set_section);

namespace {
// The value of a key of the section as a string, where the file has it:
// profile_string's into `buffer`, its length (0 where it reads none), and
// whether it is "CINIError", profile_string's default, which the reads take
// for none.
struct Value {
	bool read;
	bool error;
};
Value read_value(rc::Cpu& c, civ3::IniFile file, civ3::gaddr<const char> key, civ3::Bytes buffer, uint32_t depth) {
	using namespace civ3;
	if (!key || !direct<ini_file::path>(c, file)) return {false, false};
	if (!direct_at<ini_file::profile_string>(c, depth, file, file.section().ptr().as<const char>(), key,
	                                         ::source_literals::str_cini_error.ptr(), buffer.ptr<char>(), 0x200,
	                                         file.path().ptr().as<const char>()))
		return {false, false};
	const bool error = buffer.str() == "CINIError";
	return {!error, error};
}

} // namespace

// read_int(key, out, default) (0x004276a0): the key's number, in `out` and
// true; `default` and false where the file has no such key, or its number is
// -1 (profile_int's default). The bool in al, over what eax held.
uint32_t civ3::ini_file::read_int(rc::Cpu& c, IniFile file, gaddr<const char> key, gaddr<int32_t> output, int32_t fallback) {
	Local<int32_t> out = Bytes(c, output).at<int32_t>(0);
	if (key && direct<path>(c, file)) {
		const int32_t value = direct<profile_int>(c, file, file.section().ptr().as<const char>(), key,
		                                          -1, file.path().ptr().as<const char>());
		out = value;
		if (value != -1) return (static_cast<uint32_t>(value) & ~0xffu) | 1;
	}
	out = fallback;
	return static_cast<uint32_t>(fallback) & ~0xffu;
}
CIV3_ADAPTER(ini_file_read_int, civ3::ini_file::read_int);

// read_float(key, out, default) (0x00427700): the key's value read by atof
// into `out` (the original's from a copy of the string in its frame, which
// nothing reads after), as a float, and true; else `default`, as the x87
// loads and stores it, and false.
uint32_t civ3::ini_file::read_float(rc::Cpu& c, IniFile file, gaddr<const char> key, gaddr<float> output,
                                    uint32_t fallback_bits) {
	constexpr uint32_t depth = 0x26c;
	char buffer_storage[0x200]{};
	const Bytes buffer(c, local_view<char[0x200]>(buffer_storage).ptr());
	Local<float> out = Bytes(c, output).at<float>(0);
	if (read_value(c, file, key, buffer, depth).read) {
		out = static_cast<float>(crt::read_float(buffer.str().data()));
		return 1;
	}
	out = std::bit_cast<float>(fallback_bits);
	return 0;
}
CIV3_ADAPTER(ini_file_read_float, civ3::ini_file::read_float);

// read_string(key, out, default) (0x004277c0): the key's value in `out`, and
// true; else `default` copied there (over "CINIError" where the file gives
// that), and false. A null default would be
// "NULL" copied to address 0 and then to `out`, as the original does; its
// callers all pass one (str_none).
uint32_t civ3::ini_file::read_string(rc::Cpu& c, IniFile file, gaddr<const char> key, gaddr<char> output,
                                     gaddr<const char> fallback) {
	constexpr uint32_t depth = 0x214;
	char buffer_storage[0x200]{};
	const Bytes buffer(c, local_view<char[0x200]>(buffer_storage).ptr()), out(c, output);
	const Value value = read_value(c, file, key, buffer, depth);
	if (value.read) {
		out.strcpy(buffer);
		return 1;
	}
	if (value.error) out.strcpy(Bytes(c, ::source_literals::str_cini_error.ptr()));
	if (!fallback) Bytes(c, nullptr).strcpy(Bytes(c, ::source_literals::str_ini_null.ptr()));
	out.strcpy(Bytes(c, fallback));
	return 0;
}
CIV3_ADAPTER(ini_file_read_string, civ3::ini_file::read_string);

// The constructor (0x00427a00): its text reader made and given a line of
// 0x104, no folder, name, path or section, then its path set.
civ3::IniFile civ3::ini_file::construct(rc::Cpu& c, IniFile file, gaddr<char> path) {
	direct<engine::text_reader_construct>(c, file.reader());
	file.vtable() = CIV3_VTABLE(ini_file_vtable);
	direct<engine::text_reader_init>(c, file.reader(), 0x104);
	file.folder() = nullptr;
	file.name() = nullptr;
	file.section().bytes()[0] = 0;
	file.path().bytes()[0] = 0;
	direct<set_path>(c, file, path);
	return file;
}
CIV3_ADAPTER(ini_file_construct, civ3::ini_file::construct);
