// The game's preferences in conquests.ini, [Conquests], read and written a
// key at a time (civ3/game/prefs.cpp) on the
// platform's INI files (platform/ini.h). A value read goes into the
// buffer that `prefs_value` points to, which is the global text reader's
// line, whose `next` is reset to it; the readers return what the line then
// holds. With `flag` set, a reader takes the default without asking the file.
#pragma once

#include "civ3/guest/native.h"
#include "civ3/guest/view.h"

namespace civ3::prefs {

CIV3_GLOBAL(value, prefs_value, gaddr<const char>);

// The key's number, by atoi of the line: the default, as _itoa writes it
// into the game's temporary string, where the file has no value.
int32_t read_int(rc::Cpu& c, gaddr<const char> key, int32_t value, int32_t flag);
// The line, which holds the key's text, or the default: the file is asked
// only where its "Prefs Format" is 2.
gaddr<char> read_string(rc::Cpu& c, gaddr<const char> key, gaddr<const char> value, int32_t flag);
// The number in decimal, or with `bits` its 32 bits as "1" and "0" from the
// highest, through the game's temporary string. 1, or 0 where the file
// cannot be written.
uint32_t write_int(rc::Cpu& c, gaddr<const char> key, uint32_t value, int32_t bits);
uint32_t write_string(rc::Cpu& c, gaddr<const char> key, gaddr<const char> value);
// read_int, then write_int of what it read.
int32_t read_and_write_int(rc::Cpu& c, gaddr<const char> key, int32_t value);

// The new-game setup (game.h's NewGame) read key by key, each the default
// with `reset` (but the file's format, which the reader always asks the file
// for); the game's preferences then get the setup's bits too. The keys are
// a table that the writer goes through too (prefs.cpp).
void read_setup(rc::Cpu& c, int32_t reset);
// The setup written, its preferences first set to the game's, and "Prefs
// Format" 2 before its keys.
void write_setup(rc::Cpu& c);

} // namespace civ3::prefs

CIV3_NATIVE(cdecl, civ3::prefs::read_int, prefs_read_int);
CIV3_NATIVE(cdecl, civ3::prefs::read_string, prefs_read_string);
CIV3_NATIVE(cdecl, civ3::prefs::write_int, prefs_write_int);
CIV3_NATIVE(cdecl, civ3::prefs::write_string, prefs_write_string);
CIV3_NATIVE(cdecl, civ3::prefs::read_and_write_int, prefs_read_and_write_int);
CIV3_NATIVE(cdecl, civ3::prefs::read_setup, prefs_read_setup);
CIV3_NATIVE(cdecl, civ3::prefs::write_setup, prefs_write_setup);
