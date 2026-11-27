// INI file reader (sections and keys) backed by TextReader.
#pragma once

#include "civ3/engine/files.h"
#include "civ3/guest/native.h"
#include "civ3/guest/view.h"

namespace civ3 {

struct IniFileLayout {
	static constexpr bool partial = true;

	vptr vtable;                       // 0x000
	gaddr<char> folder;                // 0x004, the file's folder, or null till the path is first asked for
	gaddr<char> name;                  // 0x008, the file's name, or null
	char path[0x200];                  // 0x00c, the folder, '\' and the name, as path() made it last
	// set_section at 0x00427660 writes a 64-character name's NUL into
	// the reader's first byte, so its copy uses Bytes.
	char section[0x40];                // 0x20c
	embed<TextReader> reader;          // 0x24c
};
struct IniFile : View<IniFile, IniFileLayout> {
	using View::View;
	CIV3_FIELDS(vtable, folder, name, path, section, reader)
};

namespace ini_file {

// Builds `path` from folder and name (defaulting folder to current directory); returns false if
// name or section is missing. A 0x1ff-byte path + NUL overflows 1 byte into `section` as in the original.
bool path(IniFile file);

// Splits `path` at its last '\' into heap-allocated folder and name (0x00427590).
void set_path(IniFile file, gaddr<char> path);

// 0x00427a80
void destruct(IniFile file);
// 0x004279e0
IniFile scalar_deleting_destructor(IniFile file, uint32_t flags);

IniFile construct(IniFile, gaddr<char> path);
void set_section(IniFile, gaddr<const char> name);
int32_t profile_int(IniFile, gaddr<const char> section, gaddr<const char> key, int32_t fallback, gaddr<const char> path);
uint32_t profile_string(IniFile, gaddr<const char> section, gaddr<const char> key, gaddr<const char> fallback, gaddr<char> output, uint32_t unused_size, gaddr<const char> path);
uint32_t read_int(IniFile, gaddr<const char> key, gaddr<int32_t> output, int32_t fallback);
uint32_t read_float(IniFile, gaddr<const char> key, gaddr<float> output, uint32_t fallback_bits);
uint32_t read_string(IniFile, gaddr<const char> key, gaddr<char> output, gaddr<const char> fallback);

} // namespace ini_file

} // namespace civ3

