// The engine's INI file (civ3/engine/ini_file.cpp): a file of sections and
// keys, such as a unit's animations, read through the engine's text reader
// by a path of the file's folder and name.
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
static_assert(offsetof(IniFileLayout, folder) == 0x004);
static_assert(offsetof(IniFileLayout, name) == 0x008);
static_assert(offsetof(IniFileLayout, path) == 0x00c);
static_assert(offsetof(IniFileLayout, section) == 0x20c);
static_assert(offsetof(IniFileLayout, reader) == 0x24c);
static_assert(sizeof(IniFileLayout) == 0x468);

struct IniFile : View<IniFile, IniFileLayout> {
	using View::View;
	CIV3_FIELDS(vtable, folder, name, path, section, reader)
};

namespace ini_file {

// The file's path, in `path`, for a read of its section: the folder (where
// it has none, a copy of the current directory's, the game's folder, made on
// the heap) and the name. false where the file has no name or section, the
// path as it was, and where the folder and the name are more than 0x1ff
// bytes, the path the folder alone; a path of 0x1ff bytes and its NUL runs
// one byte into the section, as the original's does.
bool path(rc::Cpu& c, IniFile file);

// The file's folder and name from a path (0x00427590): its name freed, then
// the path's part after its last '\' the name and the part before it the
// folder (the old folder freed), or without a '\' the whole path the name
// and the folder kept; both copies on the heap. Nothing for a null path.
void set_path(rc::Cpu& c, IniFile file, gaddr<char> path);

// Its destructor (0x00427a80): its vtable, its folder and name freed, then
// its text reader's close and base destructor (the reader at 0x24c).
void destruct(rc::Cpu& c, IniFile file);
// Its deleting destructor (0x004279e0, its vtable's slot 0).
IniFile scalar_deleting_destructor(rc::Cpu& c, IniFile file, uint32_t flags);

IniFile construct(rc::Cpu&, IniFile, gaddr<char> path);
void set_section(rc::Cpu&, IniFile, gaddr<const char> name);
int32_t profile_int(rc::Cpu&, IniFile, gaddr<const char> section, gaddr<const char> key,
                    int32_t fallback, gaddr<const char> path);
uint32_t profile_string(rc::Cpu&, IniFile, gaddr<const char> section, gaddr<const char> key,
                        gaddr<const char> fallback, gaddr<char> output, uint32_t unused_size, gaddr<const char> path);
uint32_t read_int(rc::Cpu&, IniFile, gaddr<const char> key, gaddr<int32_t> output, int32_t fallback);
uint32_t read_float(rc::Cpu&, IniFile, gaddr<const char> key, gaddr<float> output, uint32_t fallback_bits);
uint32_t read_string(rc::Cpu&, IniFile, gaddr<const char> key, gaddr<char> output, gaddr<const char> fallback);

} // namespace ini_file

} // namespace civ3

CIV3_NATIVE(thiscall, civ3::ini_file::path, ini_file_path);
CIV3_NATIVE(thiscall, civ3::ini_file::destruct, ini_file_destruct);
CIV3_NATIVE(thiscall, civ3::ini_file::scalar_deleting_destructor, ini_file_delete);
CIV3_NATIVE(thiscall, civ3::ini_file::set_path, ini_file_set_path);
CIV3_NATIVE(thiscall, civ3::ini_file::construct, ini_file_construct);
CIV3_NATIVE(thiscall, civ3::ini_file::set_section, ini_file_set_section);
CIV3_NATIVE(thiscall, civ3::ini_file::profile_int, ini_file_profile_int);
CIV3_NATIVE(thiscall, civ3::ini_file::profile_string, ini_file_profile_string);
CIV3_NATIVE(thiscall, civ3::ini_file::read_int, ini_file_read_int);
CIV3_NATIVE(thiscall, civ3::ini_file::read_float, ini_file_read_float);
CIV3_NATIVE(thiscall, civ3::ini_file::read_string, ini_file_read_string);
