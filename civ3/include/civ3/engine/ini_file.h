// INI file reader (sections and keys) backed by TextReader.
#pragma once

#include "civ3/engine/files.h"
#include "civ3/guest/native.h"
#include "civ3/guest/view.h"

namespace civ3 {

struct IniFile {
	static constexpr bool partial = true;

	virtual Vtable class_vtable() const;
	Vtable vtable() const { return class_vtable(); }
	char* folder;                // 0x004, the file's folder, or null till the path is first asked for
	char* name;                  // 0x008, the file's name, or null
	FixedString<0x200> path;           // 0x00c, the folder, '\' and the name, as path() made it last
	FixedString<0x40> section;         // 0x20c
	TextReader reader;          // 0x24c
	CIV3_FIELDS(vtable, folder, name, path, section, reader)
};

namespace ini_file {

// Builds `path` from folder and name (defaulting folder to current directory); returns false if
// name or section is missing.
bool path(IniFile* file);

// Splits `path` at its last '\' into heap-allocated folder and name (0x00427590).
void set_path(IniFile* file, char* path);

// 0x00427a80
void destruct(IniFile* file);
// 0x004279e0
IniFile* scalar_deleting_destructor(IniFile* file, uint32_t flags);

IniFile* construct(IniFile*, char* path);
void set_section(IniFile*, const char* name);
int32_t profile_int(IniFile*, const char* section, const char* key, int32_t fallback, const char* path);
uint32_t profile_string(IniFile*, const char* section, const char* key, const char* fallback, char* output, uint32_t unused_size, const char* path);
uint32_t read_int(IniFile*, const char* key, int32_t* output, int32_t fallback);
uint32_t read_float(IniFile*, const char* key, float* output, uint32_t fallback_bits);
uint32_t read_string(IniFile*, const char* key, char* output, const char* fallback);

} // namespace ini_file

} // namespace civ3

