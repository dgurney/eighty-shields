// Saved games written and read (civ3/include/civ3/game/save.h), and the
// files compressed and
// decompressed with PKWARE's DCL through a temporary file.
//
// A save is the mapped file made at the size the objects ask for, the
// header and the records written into its view, and with `compress` the
// file imploded into a temporary save<N>.tmp, which then takes its place; a
// load explodes the file into the temporary file first, which fails for an
// uncompressed one, so that the file itself is read. The files go through
// the platform's (the mapped file, civ3/engine/files.cpp, and the C
// runtime's streams), and the DCL calls the callbacks here through the
// guest addresses compress and decompress give it. The play time
// (Game+0x270, Game+0x4ec) and the GUID stay as the original computes them,
// from GetTickCount and CoCreateGuid, which the saves hold: in deterministic
// mode the HLE's clock and seeded GUIDs make them the same from run to run.
//
// What the original keeps in its frames that nothing reads is not kept: the
// temporary file's 0x400 bytes, which its constructor zeroes but of which
// only the name is read (the hand-written save_game and load_game set its
// first byte), the magic that the loader copies out of the view before it
// compares it (as far as the view's first NUL, into 0x100 bytes of its frame,
// which a file without a NUL there overruns into the temporary file's name
// and on: the hand-written loader compares in place), and the results of the
// "Latest Save" saver's strrchr calls, which it drops. The locals whose
// addresses go to callees are guest memory: the header's fields that
// save_present_with_guid freads, where a short file leaves the frame's
// bytes, and the Save dialog's buffers, at the places the original's frames
// have them, so that a read past what was written reads
// what the original's would; the rest at places of their own. The DCL's
// work buffers are allocated and freed as the original does, as the heap's
// later blocks, and what the saves hold of stale heap memory, depend on it
// (docs/re/heap.md).
//
// The autosaves are named by the turn's date: the rotation removes the one of
// the turn `Max Autosaves` turns back by its name, without looking at the
// folder, and at a new game every file the C runtime's search of
// saves\auto\*.* finds is removed, whatever the order the search gives them
// in. Their paths are built in the game's temporary string, which save_game
// and remove take; the date, the search's pattern and its find data are guest
// memory where the original's frames have them, as their addresses go to the
// callees.

#include "platform/process.h"
#include "platform/timer.h"
#include "platform/input.h"
#include "civ3/crt/format.h"
#include "civ3/ui/main_screen.h"
#include "civ3/game/labels.h"
#include "civ3/game/save.h"

#include "civ3/crt/runtime.h"
#include "civ3/dcl/dcl.h"
#include "civ3/guest/bytes.h"
#include "civ3/engine/dataio.h"
#include "civ3/game/city.h"
#include "civ3/game/game.h"
#include "civ3/game/id_list.h"
#include "civ3/game/player.h"
#include "civ3/game/prefs.h"
#include "civ3/game/unit.h"
#include "civ3/guest/override.h"
#include "civ3/ui/popup.h"

#include <cstring>
#include <string>
#include <string_view>

CIV3_HAND_WRITTEN(crc32);
CIV3_HAND_WRITTEN(dataio_record_size);
CIV3_HAND_WRITTEN(player_record_size);
CIV3_HAND_WRITTEN(is_multiplayer);
CIV3_HAND_WRITTEN(scenario_record_size);
CIV3_HAND_WRITTEN(game_record_size);
CIV3_HAND_WRITTEN(map_world_record_size);
CIV3_HAND_WRITTEN(history_record_size);
CIV3_HAND_WRITTEN(replay_record_size);
CIV3_HAND_WRITTEN(sound_is_playing);
CIV3_HAND_WRITTEN(sound_fade_out);
CIV3_HAND_WRITTEN(map_music_stop);
CIV3_HAND_WRITTEN(initialize_map_music);
CIV3_HAND_WRITTEN(main_screen_select_unit);
CIV3_HAND_WRITTEN(main_screen_center_on);
CIV3_HAND_WRITTEN(main_screen_scroll_to);
CIV3_HAND_WRITTEN(message_log_progress);
CIV3_HAND_WRITTEN(units_set_animations);
CIV3_HAND_WRITTEN(flush_paint_messages);
CIV3_HAND_WRITTEN(get_popup_form);
CIV3_HAND_WRITTEN(popup_show);
CIV3_HAND_WRITTEN(text_param_string);
CIV3_HAND_WRITTEN(text_buffer_check_ptr);
CIV3_HAND_WRITTEN(date_construct);
CIV3_HAND_WRITTEN(date_format);
CIV3_HAND_WRITTEN(date_format_current);
CIV3_HAND_WRITTEN(dataio_construct);
CIV3_HAND_WRITTEN(dataio_destruct);

namespace {

namespace crt = civ3::crt;
using civ3::DataIO;
using civ3::FileStreams;
using civ3::gaddr;
using civ3::MappedFile;
using civ3::SaveHeader;
using civ3::TempFile;

uint8_t rd8(const rc::Cpu& c, uint32_t a) { return rc::rd8(c.mem, a); }
uint32_t rd32(const rc::Cpu& c, uint32_t a) { return rc::rd32(c.mem, a); }
void wr8(rc::Cpu& c, uint32_t a, uint8_t v) { rc::wr8(c.mem, a, v); }
void wr32(rc::Cpu& c, uint32_t a, uint32_t v) { rc::wr32(c.mem, a, v); }
std::string text(const rc::Cpu& c, uint32_t a) { return civ3::ptr(c, a); }

// strcpy's: the bytes and the NUL.
void put(rc::Cpu& c, uint32_t to, std::string_view s) {
	civ3::guest_copy(c, to, s.data(), s.size());
	wr8(c, to + static_cast<uint32_t>(s.size()), 0);
	RC_AUDIT_WRITE(to, static_cast<uint32_t>(s.size() + 1));
}

// n bytes from `from` to `to`, which don't overlap.
void copy(rc::Cpu& c, uint32_t to, uint32_t from, uint32_t n) {
	civ3::guest_copy(c, to, from, n);
	RC_AUDIT_WRITE(to, n);
}

constexpr uint32_t guid_size = 16;
// LoadCursorA's IDC_WAIT, which the cursor is while a game is written or
// read.
constexpr uint32_t idc_wait = 0x7f02;
// The magic, its NUL and the 0x1a after it; the header's bytes, which the
// records follow.
constexpr std::string_view magic = "CIV3";
constexpr uint32_t magic_bytes = 6;
constexpr uint32_t header_size = sizeof(civ3::SaveHeaderLayout);

// The cursor's while a save or a load works, which it gives back.
uint32_t wait_cursor(rc::Cpu& c, uint32_t depth) {
	const uint32_t old = civ3::platform_at<platform::input::cursor>(c, depth);
	const uint32_t wait = civ3::platform_at<platform::input::load_cursor>(c, depth, 0, idc_wait);
	civ3::platform_at<platform::input::set_cursor>(c, depth, wait);
	return old;
}


} // namespace

// ------------------------------------------------------------ the DCL's callbacks

uint32_t civ3::save::dcl_read_file(rc::Cpu& c, gaddr<uint8_t> buffer, gaddr<const uint32_t> size,
                                   gaddr<dcl::Param> param) {
	const FileStreams streams = deref(c, param.as<FileStreams>());
	const uint32_t count_slot = c.esp + 0xc;
	const uint32_t n = direct<crt::fread>(c, buffer.addr, 1u, rd32(c, size.addr), streams.in().get());
	wr32(c, count_slot, n);
	if (n) streams.crc() = civ3::call(c, civ3_crc32, {buffer.addr, count_slot, streams.crc().addr});
	return n;
}

uint32_t civ3::save::dcl_write_file(rc::Cpu& c, gaddr<const uint8_t> buffer, gaddr<const uint32_t> size,
                                    gaddr<dcl::Param> param) {
	const FileStreams streams = deref(c, param.as<FileStreams>());
	const uint32_t count_slot = c.esp + 0xc;
	const uint32_t n = direct<crt::fwrite>(c, buffer.addr, 1u, rd32(c, size.addr), streams.out().get());
	wr32(c, count_slot, n);
	if (!n) return 0;
	const uint32_t crc = civ3::call(c, civ3_crc32, {buffer.addr, count_slot, streams.crc().addr});
	streams.crc() = crc;
	return crc;
}

// ------------------------------------------------------------ compress and decompress

namespace {

// The work buffers' sizes, implode's and explode's.
constexpr uint32_t implode_work = sizeof(civ3::ImplodeWorkLayout), explode_work = sizeof(civ3::ExplodeWorkLayout);
// What compress gives where a file cannot be opened or the work buffer
// allocated.
constexpr uint32_t cannot_compress = 6;

// The locals of compress's and decompress's frames, where the original's
// are: the name they try, the streams the callbacks get, and implode's mode
// and dictionary size; the calls go below them.
constexpr uint32_t name_at = 0x400;
constexpr uint32_t compress_streams_at = 0x414, mode_at = 0x408, dict_at = 0x404;
constexpr uint32_t decompress_streams_at = 0x40c;

// The temporary file made, the first of save0.tmp to save4.tmp that fopen
// can open for writing, its name kept in `temp`; the stream, or null with
// none, which leaves `temp` as it is. Each name is sprintf's, in the
// frame's buffer.
uint32_t make_temp(rc::Cpu& c, TempFile temp, uint32_t depth) {
	const uint32_t name = c.esp - name_at;
	for (int32_t i = 0; i < TempFile::names; ++i) {
		civ3::crt::format(c, name, civ3::globals::str_temp_format,
			civ3::crt::string_arg(c, rd32(c, civ3::globals::temp_name_prefix)),
			static_cast<int32_t>(static_cast<uint32_t>(i)),
			civ3::crt::string_arg(c, rd32(c, civ3::globals::temp_name_suffix)));
		if (const uint32_t out = civ3::direct_at<crt::fopen>(c, depth, name, civ3::globals::str_wb).addr) {
			put(c, temp.addr, text(c, name));
			return out;
		}
	}
	return 0;
}

// The streams that compress and decompress open, at `at` in the frame: the
// file at `path`, and the temporary file. Both closed again (as far as
// they opened) unless both are open.
FileStreams open_streams(rc::Cpu& c, TempFile temp, gaddr<const char> path, uint32_t at) {
	const FileStreams streams(c, c.esp - at);
	const uint32_t in = civ3::direct_at<crt::fopen>(c, at, path, civ3::globals::str_rb).addr;
	const uint32_t out = make_temp(c, temp, at);
	streams.in().set(in);
	streams.out().set(out);
	streams.crc() = 0xffffffff;
	if (!in && out) civ3::direct_at<crt::fclose>(c, at, out);
	if (in && !out) civ3::direct_at<crt::fclose>(c, at, in);
	return streams;
}

void close_streams(rc::Cpu& c, const FileStreams& streams, uint32_t depth) {
	civ3::direct_at<crt::fclose>(c, depth, streams.in().get());
	civ3::direct_at<crt::fclose>(c, depth, streams.out().get());
}

// The temporary file in the place of `target`.
void replace(rc::Cpu& c, TempFile temp, gaddr<const char> target, uint32_t depth) {
	civ3::direct_at<crt::remove>(c, depth, target);
	civ3::direct_at<crt::rename>(c, depth, temp.addr, target);
}

} // namespace

uint32_t civ3::save::compress_file(rc::Cpu& c, TempFile temp, gaddr<const char> path, gaddr<const char> out) {
	constexpr uint32_t depth = compress_streams_at;
	const FileStreams streams = open_streams(c, temp, path, depth);
	if (!streams.in() || !streams.out()) return cannot_compress;
	// The streams stay open where there is no work buffer.
	const uint32_t work = direct_at<crt::operator_new>(c, depth, implode_work).addr;
	if (!work) return cannot_compress;
	const Local<uint32_t> mode = Frame(c).local<uint32_t>(mode_at);
	const Local<uint32_t> dict = Frame(c).local<uint32_t>(dict_at);
	mode.set(dcl::binary);
	dict.set(0x1000);
	const uint32_t r = civ3::direct_at<dcl::implode>(
		c, depth, code_of<&dcl_read_file>(), code_of<&dcl_write_file>(), ImplodeWork(c, work),
		gaddr<dcl::Param>(streams.addr), mode.ptr().as<const uint32_t>(), dict.ptr().as<const uint32_t>());
	close_streams(c, streams, depth);
	direct_at<crt::operator_delete>(c, depth, work);
	replace(c, temp, out.addr ? out : path, depth);
	return r;
}

civ3::gaddr<const char> civ3::save::decompress_file(rc::Cpu& c, TempFile temp, gaddr<const char> path,
                                                    gaddr<const char> out) {
	constexpr uint32_t depth = decompress_streams_at;
	const FileStreams streams = open_streams(c, temp, path, depth);
	if (!streams.in() || !streams.out()) return path;
	const uint32_t work = direct_at<crt::operator_new>(c, depth, explode_work).addr;
	if (!work) return path;
	const uint32_t r = civ3::direct_at<dcl::explode>(
		c, depth, code_of<&dcl_read_file>(), code_of<&dcl_write_file>(), ExplodeWork(c, work),
		gaddr<dcl::Param>(streams.addr));
	close_streams(c, streams, depth);
	direct_at<crt::operator_delete>(c, depth, work);
	if (r != dcl::ok) return path;
	if (!out.addr) return temp.addr;
	replace(c, temp, out, depth);
	return out;
}

// Its 0x400 bytes zeroed (0x005f7800). Returns it.
TempFile civ3::save::temp_file_construct(rc::Cpu& c, TempFile temp) {
	for (uint32_t k = 0; k < 0x400; k += 4) rc::wr32(c.mem, temp.addr + k, 0);
	return temp;
}

void civ3::save::temp_file_destruct(rc::Cpu& c, TempFile temp) {
	if (rd8(c, temp.addr) && direct<crt::_access>(c, temp.addr, 0) == 0) direct<crt::remove>(c, temp.addr);
}

// ------------------------------------------------------------ the save's size

namespace {

// The objects of a list by id (id_list.h) asked for their records' bytes,
// by its slots in turn as far as its last, which each call can change.
uint32_t list_records(rc::Cpu& c, uint32_t list) {
	const civ3::IdList l(c, list);
	uint32_t n = 0;
	for (int32_t id = 0; id <= l.last(); ++id)
		if (const uint32_t object = l.object(id)) n += civ3::call_virtual(c, object, DataIO::record_size_slot);
	return n;
}

uint32_t record_size(rc::Cpu& c, uint32_t object) { return civ3::call_method(c, civ3_dataio_record_size, object); }

// The map's world (the WRLD record and the tiles'), the palaces' records,
// one per player up to their end, and the network game's queue (NETQ),
// whose size is its vtable's.
constexpr uint32_t map_world = 0x1f4;
constexpr uint32_t palace_size = 0xb0, palaces_size = 0x1600;
constexpr uint32_t mp_queue = 0x216c;
// What save_size adds to the records' bytes [guess: room for a record that
// grows as it is written].
constexpr uint32_t slack = 0x100;

} // namespace

uint32_t civ3::save::save_size(rc::Cpu& c) {
	uint32_t n = header_size;
	n += call_method(c, civ3_scenario_record_size, globals::scenario);
	n += call_method(c, civ3_game_record_size, globals::game);
	n += record_size(c, globals::cnsl);
	for (uint32_t i = 0; i < Player::count; ++i) n += call_method(c, civ3_player_record_size, player(c, i).addr);
	n += call_method(c, civ3_map_world_record_size, globals::map + map_world);
	n += list_records(c, globals::unit_list);
	n += list_records(c, globals::city_list);
	n += list_records(c, globals::colony_list);
	n += slack;
	for (uint32_t p = globals::palaces; p < globals::palaces + palaces_size; p += palace_size) n += record_size(c, p);
	n += call_method(c, civ3_history_record_size, globals::history);
	n += record_size(c, globals::tutorial);
	n += record_size(c, globals::faxx);
	n += call_method(c, civ3_replay_record_size, globals::replay);
	n += call_virtual(c, globals::mp_object + mp_queue, DataIO::record_size_slot);
	n += record_size(c, globals::mp_object);
	n += list_records(c, globals::airbase_list);
	n += list_records(c, globals::victory_location_list);
	n += list_records(c, globals::radar_tower_list);
	n += list_records(c, globals::outpost_list);
	return n;
}

// ------------------------------------------------------------ writing and reading

namespace {

// save_game's and load_game's locals: the GUID that CoCreateGuid makes, the
// mapped file, the path with its extension, and the temporary file; the
// calls go below them.
constexpr uint32_t guid_at = 0x530, mapped_at = 0x520, path_at = 0x50c, temp_at = 0x40c;
constexpr uint32_t frame = 0x530;
// Where load_game and save_present_with_guid call decompress from, as the
// originals do: explode's work buffer, whose bytes the
// heap keeps after it is freed, holds the address of decompress's streams
// in its frame, as the original's holds it (the DCL keeps its state where
// the original does for the same reason, civ3/dcl/dcl.cpp).
constexpr uint32_t load_decompress_at = 0x53c, present_decompress_at = 0x434;

// The temporary file as its constructor leaves it, as far as its
// destructor reads it.
TempFile temp_file(rc::Cpu& c) {
	const TempFile temp(c, c.esp - temp_at);
	wr8(c, temp.addr, 0);
	return temp;
}

} // namespace

uint32_t civ3::save::save_game(rc::Cpu& c, gaddr<const char> path, bool compress, gaddr<const uint8_t> guid) {
	const uint32_t old_cursor = wait_cursor(c, frame);
	const uint32_t name = c.esp - path_at;
	std::string with_extension = text(c, path.addr);
	if (with_extension.find('.') == std::string::npos)
		with_extension += "." + text(c, rd32(c, globals::save_extension));
	put(c, name, with_extension);
	const MappedFile mapped(c, c.esp - mapped_at);
	direct_at<engine::mapped_file_construct>(c, frame, mapped);
	// The play time adds the ticks since the last save or load, one less
	// where the clock has not moved past them.
	const Game game = the_game(c);
	const uint32_t now = civ3::platform_at<platform::timer::ticks>(c, frame), last = game.ticks_at_save();
	game.play_time() += now > last ? now - last : now - last - 1;
	game.ticks_at_save() = civ3::platform_at<platform::timer::ticks>(c, frame);
	save_major(c) = SaveHeader::current_major;
	save_minor(c) = SaveHeader::current_minor;
	const uint32_t size = direct_at<save_size>(c, frame);
	uint32_t written = 0;
	if (const uint32_t view = direct_at<engine::mapped_file_create>(c, frame, mapped, name, size, MappedFile::sequential).addr) {
		const SaveHeader header(c, view);
		put(c, view, magic);
		header.end_of_text() = SaveHeader::end_of_text_mark;
		header.major() = SaveHeader::current_major;
		header.minor() = SaveHeader::current_minor;
		uint32_t from = guid.addr;
		if (!from) {
			from = c.esp - guid_at;
			civ3::platform_at<platform::process::make_guid>(c, frame, from);
		}
		copy(c, header.guid().addr, from, guid_size);
		const uint32_t records = direct_at<serialize_game_data>(c, frame, gaddr<uint8_t>(view + header_size), true);
		written = records ? header_size + records : 0;
		direct_at<engine::mapped_file_close>(c, frame, mapped);
		if (compress) {
			const TempFile temp = temp_file(c);
			direct_at<compress_file>(c, frame, temp, name, 0u);
			direct_at<temp_file_destruct>(c, frame, temp);
		}
	}
	civ3::platform_at<platform::input::set_cursor>(c, frame, old_cursor);
	direct_at<engine::mapped_file_destruct>(c, frame, mapped);
	return written;
}

namespace {

using civ3::save::Load;
using enum civ3::save::Load;

// The menu's music, which a load fades out over two seconds.
constexpr uint32_t fade_ms = 2000;

// The header from the view: the format and the GUID into their globals, and
// where the records start; or why the game refuses it.
Load read_header(rc::Cpu& c, uint32_t view, uint32_t& records) {
	using civ3::save_major, civ3::save_minor;
	if (std::strncmp(civ3::ptr(c, view), magic.data(), magic.size() + 1) != 0) return bad_magic;
	uint32_t at = view + magic_bytes;
	const int32_t major = static_cast<int32_t>(rd32(c, at));
	at += 4;
	if (major < SaveHeader::oldest_major) return refused;
	save_major(c) = major;
	int32_t minor = 0;
	if (major >= SaveHeader::first_major_with_minor) {
		minor = static_cast<int32_t>(rd32(c, at));
		at += 4;
		if (minor == 1) return refused;
	}
	save_minor(c) = minor;
	const uint32_t guid = c.esp - guid_at;
	if (minor >= SaveHeader::first_minor_with_guid) {
		copy(c, guid, at, guid_size);
		at += guid_size;
	} else {
		civ3::platform_at<platform::process::make_guid>(c, frame, guid);
	}
	copy(c, civ3::globals::save_guid, guid, guid_size);
	records = at;
	return loaded;
}

} // namespace

int32_t civ3::save::load_game(rc::Cpu& c, gaddr<const char> path) {
	const MappedFile mapped(c, c.esp - mapped_at);
	direct_at<engine::mapped_file_construct>(c, frame, mapped);
	const uint32_t old_cursor = wait_cursor(c, frame);
	const TempFile temp = temp_file(c);
	const gaddr<const char> file = direct_at<decompress_file>(c, load_decompress_at, temp, path, 0u);
	const uint32_t view = direct_at<engine::mapped_file_open>(c, frame, mapped, file, MappedFile::sequential).addr;
	Load r = cannot_open;
	if (view) {
		if (method_at(c, frame, civ3_sound_is_playing, globals::menu_music))
			method_at(c, frame, civ3_sound_fade_out, globals::menu_music, {fade_ms});
		call_at(c, frame, civ3_map_music_stop);
		uint32_t records = 0;
		r = read_header(c, view, records);
		if (r == loaded) {
			method_at(c, frame, civ3_main_screen_select_unit, globals::main_screen, {0, 0});
			Field<uint8_t>(c.mem, globals::turn_waiting) = 0;
			Field<uint8_t>(c.mem, globals::loading) = 1;
			method_at(c, frame, civ3_message_log_progress, globals::main_gui, {1, 0});
			if (!direct_at<serialize_game_data>(c, frame, gaddr<uint8_t>(records), false)) {
				r = bad_records;
			} else {
				the_game(c).ticks_at_save() = civ3::platform_at<platform::timer::ticks>(c, frame);
				Field<uint8_t>(c.mem, globals::map_redraw) = 1;
				if (const Unit unit{c.mem, rd32(c, globals::current_unit)})
					method_at(c, frame, civ3_main_screen_center_on, globals::main_screen,
					          {static_cast<uint32_t>(unit.x().get()), static_cast<uint32_t>(unit.y().get()), 0, 1, 0});
				else
					method_at(c, frame, civ3_main_screen_scroll_to, globals::main_screen,
					          {static_cast<uint32_t>(the_main_screen(c).scroll_x()), static_cast<uint32_t>(the_main_screen(c).scroll_y()), 0, 1});
				call_at(c, frame, civ3_units_set_animations);
				const int32_t id = Field<int32_t>(c.mem, globals::screen_player);
				call_at(c, frame, civ3_initialize_map_music,
				        {static_cast<uint32_t>(id), static_cast<uint32_t>(player(c, static_cast<uint32_t>(id)).era().get()), 0});
			}
		}
		direct_at<engine::mapped_file_close>(c, frame, mapped);
		call_at(c, frame, civ3_flush_paint_messages);
	}
	civ3::platform_at<platform::input::set_cursor>(c, frame, old_cursor);
	direct_at<temp_file_destruct>(c, frame, temp);
	direct_at<engine::mapped_file_destruct>(c, frame, mapped);
	return r;
}

namespace {

// save_present_with_guid's locals, where the original's frame has them:
// the temporary file, and what it freads of the header, the
// magic, the 0x1a, a version (the major, then the minor) and the GUID.
constexpr uint32_t present_temp_at = 0x40c, present_magic_at = 0x424, present_mark_at = 0x429,
                   present_number_at = 0x428, present_guid_at = 0x41c;
constexpr uint32_t present_frame = 0x430;

} // namespace

bool civ3::save::save_present_with_guid(rc::Cpu& c, gaddr<const char> path, gaddr<const uint8_t> guid) {
	constexpr uint32_t depth = present_frame;
	const TempFile temp(c, c.esp - present_temp_at);
	wr8(c, temp.addr, 0);
	const gaddr<const char> file = direct_at<decompress_file>(c, present_decompress_at, temp, path, 0u);
	bool present = false;
	if (const uint32_t stream = direct_at<crt::fopen>(c, depth, file, globals::str_rb).addr) {
		const auto read = [&](uint32_t at, uint32_t size) {
			direct_at<crt::fread>(c, depth, c.esp - at, size, 1u, stream);
			return c.esp - at;
		};
		const auto number = [&] { return static_cast<int32_t>(rd32(c, read(present_number_at, 4))); };
		present = std::strcmp(ptr(c, read(present_magic_at, magic_bytes - 1)), magic.data()) == 0 &&
		          rd8(c, read(present_mark_at, 1)) == SaveHeader::end_of_text_mark &&
		          number() >= SaveHeader::first_major_with_minor && number() >= SaveHeader::first_minor_with_guid &&
		          std::memcmp(ptr(c, read(present_guid_at, guid_size)), ptr(c, guid.addr), guid_size) == 0;
		direct_at<crt::fclose>(c, depth, stream);
	}
	direct_at<temp_file_destruct>(c, depth, temp);
	return present;
}

namespace {

// The Save dialog's path and its copy without the extension, where the
// original's frame has them.
constexpr uint32_t dialog_path_at = 0x100, dialog_copy_at = 0x200;
constexpr uint32_t dialog_frame = 0x200;
constexpr uint32_t path_size = 0x100;
constexpr uint32_t none = 0xffffffff;

} // namespace

void civ3::save::save_game_dialog(rc::Cpu& c) {
	constexpr uint32_t depth = dialog_frame;
	if (!Field<uint8_t>(c.mem, globals::turn_waiting) && !the_game(c).is_pbem()) return;
	const uint32_t chosen = c.esp - dialog_path_at, latest = c.esp - dialog_copy_at;
	if (direct_at<save_file_dialog>(c, depth, chosen, path_size) != 0) return;
	const uint32_t popup = call_at(c, depth, civ3_get_popup_form);
	const std::string name = text(c, chosen);
	put(c, latest, name.substr(0, name.find('.')));
	direct_at<prefs::write_string>(c, depth, globals::str_latest_save, latest);
	if (direct_at<save_game>(c, depth, chosen, true, 0u)) return;
	call_at(c, depth, civ3_text_param_string, {0, chosen, none, none});
	const uint32_t flags = static_cast<uint8_t>(call_at(c, depth, civ3_is_multiplayer)) ? civ3::Popup::not_now : 0u;
	virtual_at(c, depth, popup, civ3::Popup::text_slot, {globals::script_path, globals::str_savefailed, none, 0, flags, 0});
	method_at(c, depth, civ3_popup_show, popup, {0, 0});
	call_at(c, depth, civ3_flush_paint_messages);
}

// ------------------------------------------------------------ the autosaves

namespace {

// The autosave's date and the listing's pattern and find data, where the
// original's frames have them; the calls go below them.
constexpr uint32_t date_at = 0x7c;
constexpr uint32_t pattern_at = 0x104, find_data_at = 0x21c;
constexpr int32_t default_autosaves = 5;

std::string pointed(const rc::Cpu& c, uint32_t global) { return text(c, rd32(c, global)); }

// saves\auto\Conquests <label> into the temporary string, for a date to
// follow.
void autosave_prefix(rc::Cpu& c, uint32_t depth) {
	namespace globals = civ3::globals;
	const uint32_t label = rd32(c, rd32(c, globals::text_labels) + civ3::labels::autosave);
	const uint32_t checked = civ3::method_at(c, depth, civ3_text_buffer_check_ptr, globals::text_buffer, {label});
	put(c, globals::temp_str, pointed(c, globals::autosave_folder) + pointed(c, globals::autosave_prefix) +
	                              text(c, checked) + text(c, globals::str_space));
}

// The extension after the date that the temporary string holds.
void add_extension(rc::Cpu& c) {
	namespace globals = civ3::globals;
	put(c, globals::temp_str,
	    text(c, globals::temp_str) + text(c, globals::str_dot) + pointed(c, globals::save_extension));
}

bool autosaving(const rc::Cpu& c) { return civ3::the_game(c).preferences() & civ3::Game::autosaves; }

} // namespace

void civ3::save::autosave(rc::Cpu& c) {
	constexpr uint32_t depth = date_at;
	if (!autosaving(c)) return;
	const int32_t kept = direct_at<prefs::read_int>(c, depth, globals::str_max_autosaves, default_autosaves, 0);
	// The turn whose autosave goes, as the original's subtraction wraps.
	const uint32_t turn = static_cast<uint32_t>(the_game(c).turn().get());
	const int32_t oldest = static_cast<int32_t>(turn - static_cast<uint32_t>(kept));
	if (oldest > 0) {
		autosave_prefix(c, depth);
		const Date date(c, c.esp - date_at);
		method_at(c, depth, civ3_dataio_construct, date.addr);
		date.io().vtable() = globals::date_vtable;
		method_at(c, depth, civ3_date_construct, date.addr);
		direct_at<date::set_turn>(c, depth, date, oldest);
		call_at(c, depth, civ3_date_format, {globals::temp_str, date.addr});
		add_extension(c);
		direct_at<crt::remove>(c, depth, globals::temp_str);
		method_at(c, depth, civ3_dataio_destruct, date.addr);
	}
	autosave_prefix(c, depth);
	call_at(c, depth, civ3_date_format_current, {globals::temp_str});
	add_extension(c);
	direct_at<save_game>(c, depth, globals::temp_str, false, 0u);
}

void civ3::save::remove_autosaves(rc::Cpu& c) {
	constexpr uint32_t depth = find_data_at;
	if (!autosaving(c)) return;
	const std::string folder = pointed(c, globals::autosave_folder);
	const uint32_t pattern = c.esp - pattern_at;
	put(c, pattern, folder + text(c, globals::str_all_files));
	const FindData data(c, c.esp - find_data_at);
	const int32_t search = direct_at<crt::_findfirst>(c, depth, pattern, data);
	if (search == -1) return;
	do {
		put(c, globals::temp_str, folder + std::string(data.name().get()));
		direct_at<crt::remove>(c, depth, globals::temp_str);
	} while (direct_at<crt::_findnext>(c, depth, search, data) == 0);
	direct_at<crt::_findclose>(c, depth, search);
}

CIV3_ADAPTER(dcl_read_file, civ3::save::dcl_read_file);
CIV3_ADAPTER(dcl_write_file, civ3::save::dcl_write_file);
CIV3_ADAPTER(compress_file, civ3::save::compress_file);
CIV3_ADAPTER(decompress_file, civ3::save::decompress_file);
CIV3_ADAPTER(temp_file_construct, civ3::save::temp_file_construct);
CIV3_ADAPTER(temp_file_destruct, civ3::save::temp_file_destruct);
CIV3_ADAPTER(save_size, civ3::save::save_size);
CIV3_ADAPTER(save_game, civ3::save::save_game);
CIV3_ADAPTER(load_game, civ3::save::load_game);
CIV3_ADAPTER(save_present_with_guid, civ3::save::save_present_with_guid);
CIV3_ADAPTER(save_game_dialog, civ3::save::save_game_dialog);
CIV3_ADAPTER(autosave, civ3::save::autosave);
CIV3_ADAPTER(remove_autosaves, civ3::save::remove_autosaves);
