// A saved game's file header. The loader maps the
// decompressed file into guest memory and reads the header there, field by
// field into globals; the writer writes it at the start of the mapped file.
// And the functions that write and read a saved game, compress and
// decompress a file (civ3/game/save.cpp), and write and remove the autosaves
// ("Autosaves").
#pragma once

#include "civ3/engine/files.h"
#include "civ3/game/scenario.h"
#include "civ3/guest/override.h"
#include "civ3/guest/native.h"
#include "civ3/guest/view.h"

namespace civ3 {

// The header as the game writes it, from format 0x11.7 on: earlier formats
// lack the minor version (before major 0x11) and the GUID (before minor 7),
// and the fields after them move up. The records follow.
#pragma pack(push, 1)
struct SaveHeaderLayout {
	char magic[5];                     // 0x00, "CIV3" and its NUL
	uint8_t end_of_text;               // 0x05, 0x1a (^Z)
	int32_t major;                     // 0x06
	int32_t minor;                     // 0x0a
	uint8_t guid[16];                  // 0x0e, the game's
};
#pragma pack(pop)
static_assert(offsetof(SaveHeaderLayout, end_of_text) == 0x05);
static_assert(offsetof(SaveHeaderLayout, major) == 0x06);
static_assert(offsetof(SaveHeaderLayout, minor) == 0x0a);
static_assert(offsetof(SaveHeaderLayout, guid) == 0x0e);
static_assert(sizeof(SaveHeaderLayout) == 0x1e);

struct SaveHeader : View<SaveHeader, SaveHeaderLayout> {
	using View::View;
	CIV3_FIELDS(magic, end_of_text, major, minor, guid)

	// The format the game writes. The loader refuses majors below 0x0e and the
	// minor 1.
	static constexpr int32_t current_major = 0x18;
	static constexpr int32_t current_minor = 0x0a;
	static constexpr int32_t oldest_major = 0x0e;
	// The first formats with a minor version, and with a GUID.
	static constexpr int32_t first_major_with_minor = 0x11;
	static constexpr int32_t first_minor_with_guid = 7;
	static constexpr uint8_t end_of_text_mark = 0x1a;
};

// Where the loader keeps the header's fields: the format of the saved game
// last loaded (the writer sets the current one), and the game's GUID.
inline Field<int32_t> save_major(const rc::Cpu& c) { return {c.mem, globals::save_major}; }
inline Field<int32_t> save_minor(const rc::Cpu& c) { return {c.mem, globals::save_minor}; }
inline Array<Field<uint8_t>, 16> save_guid(const rc::Cpu& c) { return {c.mem, globals::save_guid}; }

// The compressor's temporary file (0x005f7800 constructs one, 0x400
// bytes of zeros), which compress and decompress write through: its name,
// "save<N>.tmp", once one of them has made it, and empty before. Its
// destructor deletes the file. Nothing reads past the name's NUL.
struct TempFileLayout {
	char name[0x400];                  // 0x000
};
static_assert(sizeof(TempFileLayout) == 0x400);

struct TempFile : View<TempFile, TempFileLayout> {
	using View::View;
	CIV3_FIELDS(name)

	// The names compress and decompress try, save0.tmp to save4.tmp.
	static constexpr int32_t names = 5;
};

// What compress and decompress give the DCL's callbacks (implode's and
// explode's `param`): the file read, the file written and the CRC-32 of the
// bytes that went through, from -1, which nothing reads.
struct FileStreamsLayout {
	gaddr<CrtFile> in;                 // 0x0
	gaddr<CrtFile> out;                // 0x4
	uint32_t crc;                      // 0x8
};
static_assert(offsetof(FileStreamsLayout, out) == 0x4);
static_assert(offsetof(FileStreamsLayout, crc) == 0x8);
static_assert(sizeof(FileStreamsLayout) == 0xc);

struct FileStreams : View<FileStreams, FileStreamsLayout> {
	using View::View;
	CIV3_FIELDS(in, out, crc)
};

namespace save {

// The DCL's callbacks (cdecl (buffer, &size, streams), civ3/dcl/dcl.cpp):
// read_file reads up to *size bytes of the file read into the buffer, and
// gives how many; write_file writes *size bytes of it to the file written,
// and gives the CRC-32 after them, or 0 where nothing was written. Each
// keeps the count in its streams argument's slot, which it runs the CRC-32
// with (the bytes counted, only where there are some).
uint32_t dcl_read_file(rc::Cpu& c, gaddr<uint8_t> buffer, gaddr<const uint32_t> size, FileStreams streams);
uint32_t dcl_write_file(rc::Cpu& c, gaddr<const uint8_t> buffer, gaddr<const uint32_t> size, FileStreams streams);

// compress(path, out): the file `path` imploded (binary, a 4 KiB dictionary)
// into the first of save0.tmp to save4.tmp that can be made, which then
// takes the place of `out`, or of `path` without one. implode's result, or
// 6 where a file cannot be opened or the work buffer allocated, which leaves
// the files as they are.
uint32_t compress_file(rc::Cpu& c, TempFile temp, gaddr<const char> path, gaddr<const char> out);
// decompress(path, out): `path` exploded the same way; the file to read
// what it holds from: `out`, which the temporary file then replaces, or the
// temporary file without one; `path` itself where it cannot be exploded, as
// a file the game wrote uncompressed cannot.
gaddr<const char> decompress_file(rc::Cpu& c, TempFile temp, gaddr<const char> path, gaddr<const char> out);
// The temporary file made, its bytes zeroed; and deleted, if it has a name
// and is there.
TempFile temp_file_construct(rc::Cpu& c, TempFile temp);
void temp_file_destruct(rc::Cpu& c, TempFile temp);

// The bytes a saved game of the game's state takes at most: the header's,
// each object's records' (DataIO's record_size, vtable slot 4) and 0x100.
uint32_t save_size(rc::Cpu& c);
// save_game(path, compress, guid): the game written to `path` (with ".SAV"
// added where it has no '.'), its play time brought up to now, with `guid`,
// or a new one, and compressed with `compress`. The bytes written, or 0.
uint32_t save_game(rc::Cpu& c, gaddr<const char> path, bool compress, gaddr<const uint8_t> guid);
// load_game's results.
enum Load : int32_t { loaded = 0, cannot_open = 1, bad_magic = 2, refused = 3, bad_records = 4 };
// load_game(path): the saved game at `path` read, compressed or not: a Load.
int32_t load_game(rc::Cpu& c, gaddr<const char> path);
// Whether the saved game at `path` is of a format with a GUID and has this
// one: it reads the header with fread.
bool save_present_with_guid(rc::Cpu& c, gaddr<const char> path, gaddr<const uint8_t> guid);
// The Save dialog's game, during the player's turn or a play-by-email game,
// written compressed, its path without the extension kept as "Latest Save";
// a message where it cannot be.
void save_game_dialog(rc::Cpu& c);

// The Save dialog's file (civ3/game/save_dialogs.cpp): the game's file window,
// where the main screen shows in a game and conquests.ini has no
// WindowsFileBox, or else the Windows file box, starting at saves\<leader> of
// the <civilization>, <date>.SAV. 0 with the file's path in `out`, or 1 where
// the player cancels. The second argument, the buffer's size, nothing reads.
int32_t save_file_dialog(rc::Cpu& c, gaddr<char> out, uint32_t);
// The Load command (load_game_dialog): a saved game chosen in the file window
// or the Windows file box (from "Latest Save", which a file chosen that is no
// autosave becomes), or in a network game other than the host's, or the
// host's with a path, `path`; then loaded (load_game), and a popup that says
// how it went. The host's choice goes to `path` and to the players. Whether
// the saved game's files are searched for elsewhere than before is
// start_pending (none in a network game). A Load, or 1 where the player
// cancels.
int32_t load_game_dialog(rc::Cpu& c, gaddr<char> path);
// The scenario's last load marked as failed (0x0059a260), as a load that
// fails leaves it.
void scenario_clear_loaded(rc::Cpu& c, Scenario self);
// A string copied, the original load_game's of the magic (0x005cdc50): the
// bytes the file gives it, its own, its NUL and the end-of-text mark after
// it. The hand-written load_game compares the magic in place.
int32_t save_read_magic(rc::Cpu& c, gaddr<char> to, gaddr<const char> from);
// serialize_game_data(at, write): the game's records written at `at`, a
// save's after its header, or read from there, a load's, in the order
// civ3/game/save_body.cpp lists; the bytes they take, or 0 where one failed
// (what was read before it stays). A load makes the units, cities and the
// other objects of the lists by id anew and sets the game up around them.
uint32_t serialize_game_data(rc::Cpu& c, gaddr<uint8_t> at, bool write);
// After a load's records (0x005d2150, a method of the map that reads none of
// it): each player's automatic improvements and trade connections computed
// again, the barbarians' (player 0) not, then the network's resources.
void rebuild_trade_network(rc::Cpu& c);
// After a load's records (0x0054d800), as the main menu inlines it before a
// game: what two windows, the resources' table, the foreign advisor and the
// culture advisor keep between games reset.
void reset_screens(rc::Cpu& c);

// With the game's autosave preference: the game written uncompressed to
// saves\auto\Conquests <label> <date>.SAV, the date the current turn's, and
// before it the autosave of the turn `Max Autosaves` (5) turns earlier
// removed, by its name, where that turn is after the first.
void autosave(rc::Cpu& c);
// With the game's autosave preference: every file in saves\auto\ removed
// (a new game's start).
void remove_autosaves(rc::Cpu& c);

} // namespace save

} // namespace civ3

CIV3_NATIVE(cdecl, civ3::save::dcl_read_file, dcl_read_file);
CIV3_NATIVE(cdecl, civ3::save::dcl_write_file, dcl_write_file);
CIV3_NATIVE(thiscall, civ3::save::compress_file, compress_file);
CIV3_NATIVE(thiscall, civ3::save::decompress_file, decompress_file);
CIV3_NATIVE(thiscall, civ3::save::temp_file_construct, temp_file_construct);
CIV3_NATIVE(thiscall, civ3::save::temp_file_destruct, temp_file_destruct);
CIV3_NATIVE(cdecl, civ3::save::save_size, save_size);
CIV3_NATIVE(cdecl, civ3::save::save_game, save_game);
CIV3_NATIVE(cdecl, civ3::save::load_game, load_game);
CIV3_NATIVE(cdecl, civ3::save::save_present_with_guid, save_present_with_guid);
CIV3_NATIVE(cdecl, civ3::save::save_game_dialog, save_game_dialog);
CIV3_NATIVE(cdecl, civ3::save::save_file_dialog, save_file_dialog);
CIV3_NATIVE(cdecl, civ3::save::load_game_dialog, load_game_dialog);
CIV3_NATIVE(thiscall, civ3::save::scenario_clear_loaded, scenario_clear_loaded);
CIV3_NATIVE(cdecl, civ3::save::save_read_magic, save_read_magic);
CIV3_NATIVE(cdecl, civ3::save::autosave, autosave);
CIV3_NATIVE(cdecl, civ3::save::remove_autosaves, remove_autosaves);
CIV3_NATIVE(cdecl, civ3::save::serialize_game_data, serialize_game_data);
CIV3_NATIVE(cdecl, civ3::save::rebuild_trade_network, rebuild_trade_network);
CIV3_NATIVE(cdecl, civ3::save::reset_screens, reset_screens);
