// The engine's INI file (civ3/engine/ini_file.cpp): a file of sections and
// keys, such as a unit's animations, read through the engine's text reader
// by a path of the file's folder and name.
#pragma once

#include "civ3/guest/native.h"
#include "civ3/guest/view.h"

namespace civ3 {

struct IniFileLayout {
	static constexpr bool partial = true;

	uint32_t unknown_00;               // 0x000
	gaddr<char> folder;                // 0x004, the file's folder, or null till the path is first asked for
	gaddr<char> name;                  // 0x008, the file's name, or null
	char path[0x200];                  // 0x00c, the folder, '\' and the name, as path() made it last
	char section[0x41];                // 0x20c, the section read, of up to 0x40 characters
};
static_assert(offsetof(IniFileLayout, folder) == 0x004);
static_assert(offsetof(IniFileLayout, name) == 0x008);
static_assert(offsetof(IniFileLayout, path) == 0x00c);
static_assert(offsetof(IniFileLayout, section) == 0x20c);

struct IniFile : View<IniFile, IniFileLayout> {
	using View::View;
	CIV3_FIELDS(folder, name, path, section)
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

} // namespace ini_file

} // namespace civ3

CIV3_NATIVE(thiscall, civ3::ini_file::path, ini_file_path);
CIV3_NATIVE(thiscall, civ3::ini_file::destruct, ini_file_destruct);
CIV3_NATIVE(thiscall, civ3::ini_file::scalar_deleting_destructor, ini_file_delete);
CIV3_NATIVE(thiscall, civ3::ini_file::set_path, ini_file_set_path);
