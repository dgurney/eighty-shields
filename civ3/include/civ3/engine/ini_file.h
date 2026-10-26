// The engine's INI file (civ3/engine/ini_file.cpp, docs/re/engine.md, "INI
// files"): a file of sections and keys, such as a unit's animations, read
// through the engine's text reader by a path of the file's folder and name.
#pragma once

#include "civ3/native.h"
#include "civ3/view.h"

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

} // namespace ini_file

} // namespace civ3

CIV3_NATIVE(thiscall, civ3::ini_file::path, ini_file_path);
