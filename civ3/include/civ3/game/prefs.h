// The game's preferences in conquests.ini, [Conquests], read and written a
// key at a time (civ3/game/prefs.cpp) on the
// platform's INI files (platform/ini.h). A value read goes into the
// buffer that `prefs_value` points to, which is the global text reader's
// line, whose `next` is reset to it; the readers return what the line then
// holds. With `flag` set, a reader takes the default without asking the file.
#pragma once

#include "civ3/by_value.h"
#include "civ3/classes.h"

namespace civ3 { struct GameState; }

namespace civ3::prefs {

// The key's number, by atoi of the line: the default, as _itoa writes it
// into the game's temporary string, where the file has no value.
int32_t read_int(GameState&, const char* key, int32_t value, int32_t flag);
// The line, which holds the key's text, or the default: the file is asked
// only where its "Prefs Format" is 2.
char* read_string(GameState&, const char* key, const char* value, int32_t flag);
// The number in decimal, or with `bits` its 32 bits as "1" and "0" from the
// highest, through the game's temporary string. 1, or 0 where the file
// cannot be written.
uint32_t write_int(GameState&, const char* key, uint32_t value, int32_t bits);
uint32_t write_string(GameState&, const char* key, const char* value);
// read_int, then write_int of what it read.
int32_t read_and_write_int(GameState&, const char* key, int32_t value);
// New code with no original address: read_int and write_int's number in the
// file, but through none of the game's buffers (the value buffer, the text
// reader's line, and the temporary string), for remaster settings that leave
// the game's memory as they find it.
int32_t peek_int(GameState&, const char* key, int32_t value);
bool put_int(GameState&, const char* key, int32_t value);

// The new-game setup (game.h's NewGame) read key by key, each the default
// with `reset` (but the file's format, which the reader always asks the file
// for); the game's preferences then get the setup's bits too. The keys are
// a table that the writer goes through too (prefs.cpp).
void read_setup(GameState&, int32_t reset);
// The setup written, its preferences first set to the game's, and "Prefs
// Format" 2 before its keys.
void write_setup(GameState&);

} // namespace civ3::prefs

