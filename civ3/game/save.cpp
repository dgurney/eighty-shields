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

#include "civ3/guest/bytes.h"
#include "civ3/game/unit_state.h"
#include "civ3/game/tutorial.h"
#include "civ3/game/palace.h"
#include "civ3/game/tile.h"
#include "civ3/net/layer_globals.h"
#include "civ3/game/image_strings.h"
#include "civ3/net/mp_object.h"
#include "civ3/ui/animator.h"
#include "civ3/engine/files.h"
#include "civ3/engine/native/audio.h"
#include "civ3/engine/native/snippets.h"
#include "civ3/engine/native/text_fields.h"
#include "civ3/engine/native/dataio.h"
#include "civ3/engine/unit_art.h"
#include "civ3/engine/native/message_pump.h"
#include "civ3/guest/frame.h"
#include "civ3/net/multiplayer.h"
#include "civ3/source_literals.h"
#include "civ3/game/native/dates.h"
#include "civ3/game/map_save.h"
#include "civ3/game/native/audio_policy.h"
#include "civ3/game/native/dates.h"
#include "civ3/game/native/player.h"
#include "civ3/game/replay.h"
#include "civ3/game/scenario_load.h"
#include "civ3/game/score.h"
#include "civ3/guest/override.h"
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
#include "civ3/ui/popup.h"

#include <cstring>
#include <string>
#include <string_view>

namespace {
namespace source_literals {

CIV3_STRING(str_all_files, "*.*");
CIV3_STRING(str_max_autosaves, "Max Autosaves");
CIV3_STRING(str_savefailed, "SAVEFAILED");
CIV3_STRING(str_temp_format, "%s%d%s");

} // namespace source_literals
} // namespace

CIV3_HAND_WRITTEN(dataio_record_size);
CIV3_HAND_WRITTEN(sound_is_playing);
CIV3_HAND_WRITTEN(sound_fade_out);
CIV3_HAND_WRITTEN(initialize_map_music);
CIV3_HAND_WRITTEN(units_set_animations);
CIV3_HAND_WRITTEN(flush_paint_messages);
CIV3_HAND_WRITTEN(text_param_string);
CIV3_HAND_WRITTEN(text_buffer_check_ptr);
CIV3_HAND_WRITTEN(dataio_construct);
CIV3_HAND_WRITTEN(dataio_destruct);

namespace {

namespace crt = civ3::crt;
using civ3::Bytes;
using civ3::DataIO;
using civ3::FileStreams;
using civ3::gaddr;
using civ3::MappedFile;
using civ3::SaveHeader;
using civ3::TempFile;

std::string text(const rc::Cpu& c, uint32_t a) { return std::string(Bytes(c, a).str()); }

void put(rc::Cpu& c, uint32_t to, std::string_view s) {
	const std::string terminated(s);
	Bytes(c, to).copy(terminated.c_str(), terminated.size() + 1);
}

CIV3_GLOBAL(load_menu_music, menu_music, civ3::SoundProxy);

constexpr uint32_t guid_size = 16;
// LoadCursorA's IDC_WAIT, which the cursor is while a game is written or
// read.
constexpr uint32_t idc_wait = 0x7f02;
// The magic, its NUL and the 0x1a after it; the header's bytes, which the
// records follow.
constexpr std::string_view magic = "CIV3";
constexpr uint32_t magic_bytes = 6;
constexpr uint32_t header_size = sizeof(civ3::SaveHeaderLayout);

bool matches_magic(const Bytes& bytes) {
	for (uint32_t i = 0; i < magic.size(); ++i)
		if (bytes.at<uint8_t>(i) != static_cast<uint8_t>(magic[i])) return false;
	return bytes.at<uint8_t>(magic.size()) == 0;
}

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
	Local<uint32_t> count_slot = Frame(c).arg<uint32_t>(2);
	const uint32_t n = direct<crt::fread>(c, buffer.addr, 1u, Bytes(c, size).at<uint32_t>(0).get(), streams.in().get());
	count_slot = n;
	if (n) streams.crc() = direct<dcl::crc32>(c, buffer.addr, count_slot.ptr().as<const uint32_t>(), streams.crc().addr);
	return n;
}

uint32_t civ3::save::dcl_write_file(rc::Cpu& c, gaddr<const uint8_t> buffer, gaddr<const uint32_t> size,
                                    gaddr<dcl::Param> param) {
	const FileStreams streams = deref(c, param.as<FileStreams>());
	Local<uint32_t> count_slot = Frame(c).arg<uint32_t>(2);
	const uint32_t n = direct<crt::fwrite>(c, buffer.addr, 1u, Bytes(c, size).at<uint32_t>(0).get(), streams.out().get());
	count_slot = n;
	if (!n) return 0;
	const uint32_t crc = direct<dcl::crc32>(c, buffer.addr, count_slot.ptr().as<const uint32_t>(), streams.crc().addr);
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
	const uint32_t name = civ3::Frame(c).local<char[sizeof(TempFile::Layout)]>(name_at).addr;
	for (int32_t i = 0; i < TempFile::names; ++i) {
		civ3::crt::format(c, name, ::source_literals::str_temp_format.ptr().addr,
			civ3::crt::string_arg(c, ::civ3::image_strings::temp_name_prefix(c).get()),
			static_cast<int32_t>(static_cast<uint32_t>(i)),
			civ3::crt::string_arg(c, ::civ3::image_strings::temp_name_suffix(c).get()));
		if (const uint32_t out = civ3::direct_at<crt::fopen>(c, depth, name, ::civ3::source_literals::str_wb.ptr().addr).addr) {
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
	const FileStreams streams = civ3::Frame(c).local<FileStreams>(at);
	const uint32_t in = civ3::direct_at<crt::fopen>(c, at, path, ::civ3::source_literals::str_rb.ptr().addr).addr;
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
	Bytes(c, temp.addr).fill(0, sizeof(TempFile::Layout));
	return temp;
}

void civ3::save::temp_file_destruct(rc::Cpu& c, TempFile temp) {
	if (temp.name().bytes()[0] && direct<crt::_access>(c, temp.addr, 0) == 0) direct<crt::remove>(c, temp.addr);
}

// ------------------------------------------------------------ the save's size

namespace {

// The objects of a list by id (id_list.h) asked for their records' bytes,
// by its slots in turn as far as its last, which each call can change.
uint32_t list_records(rc::Cpu& c, civ3::IdList l) {
	uint32_t n = 0;
	for (int32_t id = 0; id <= l.last(); ++id)
		if (const uint32_t object = l.object(id)) n += ::civ3::DataIO(c, object).record_size(c);
	return n;
}

uint32_t record_size(rc::Cpu& c, DataIO object) { return civ3::direct<civ3::engine::dataio_record_size>(c, object); }

// What save_size adds to the records' bytes [guess: room for a record that
// grows as it is written].
constexpr uint32_t slack = 0x100;

} // namespace

uint32_t civ3::save::save_size(rc::Cpu& c) {
	uint32_t n = header_size;
	n += civ3::direct<civ3::scenario::record_size>(c, the_scenario(c));
	n += static_cast<uint32_t>(civ3::direct<civ3::game::record_size>(c, the_game(c)));
	n += record_size(c, the_main_screen(c).cnsl());
	for (uint32_t i = 0; i < Player::count; ++i) n += civ3::direct<civ3::game::player_record_size>(c,
		player(c, i));
	n += civ3::direct<civ3::map::world_record_size>(c, the_map(c).world_record());
	n += list_records(c, the_unit_list(c));
	n += list_records(c, the_city_list(c));
	n += list_records(c, colonies(c));
	n += slack;
	for (uint32_t i = 0; i < Palace::count; ++i) n += record_size(c, the_palaces(c)[i].io());
	n += static_cast<uint32_t>(civ3::direct<civ3::history::record_size>(c, the_history(c)));
	n += record_size(c, the_tutorial(c).io());
	n += record_size(c, faxx_record(c));
	n += static_cast<uint32_t>(civ3::direct<civ3::replay::size>(c, civ3::the_replay(c)));
	n += ::civ3::DataIO(c, civ3::the_mp_object(c).queue().addr).record_size(c);
	n += record_size(c, the_mp_object(c).io());
	n += list_records(c, airbases(c));
	n += list_records(c, victory_locations(c));
	n += list_records(c, radar_towers(c));
	n += list_records(c, outposts(c));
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
	const TempFile temp = civ3::Frame(c).local<TempFile>(temp_at);
	temp.name().bytes()[0] = 0;
	return temp;
}

} // namespace

uint32_t civ3::save::save_game(rc::Cpu& c, gaddr<const char> path, bool compress, gaddr<const uint8_t> guid) {
	const uint32_t old_cursor = wait_cursor(c, frame);
	const uint32_t name = Frame(c).local<char[0x104]>(path_at).addr;
	std::string with_extension = text(c, path.addr);
	if (with_extension.find('.') == std::string::npos)
		with_extension += "." + text(c, ::civ3::image_strings::save_extension(c).get());
	put(c, name, with_extension);
	const MappedFile mapped = civ3::Frame(c).local<MappedFile>(mapped_at);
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
			from = Frame(c).local<uint8_t[guid_size]>(guid_at).addr;
			civ3::platform_at<platform::process::make_guid>(c, frame, from);
		}
		Bytes(c, header.guid().addr).copy(Bytes(c, from), guid_size);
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
	if (!matches_magic(Bytes(c, view))) return bad_magic;
	uint32_t at = view + magic_bytes;
	const int32_t major = Bytes(c, at).at<int32_t>(0).get();
	at += 4;
	if (major < SaveHeader::oldest_major) return refused;
	save_major(c) = major;
	int32_t minor = 0;
	if (major >= SaveHeader::first_major_with_minor) {
		minor = Bytes(c, at).at<int32_t>(0).get();
		at += 4;
		if (minor == 1) return refused;
	}
	save_minor(c) = minor;
	const uint32_t guid = civ3::Frame(c).local<uint8_t[guid_size]>(guid_at).addr;
	if (minor >= SaveHeader::first_minor_with_guid) {
		Bytes(c, guid).copy(Bytes(c, at), guid_size);
		at += guid_size;
	} else {
		civ3::platform_at<platform::process::make_guid>(c, frame, guid);
	}
	Bytes(c, civ3::save_guid(c).addr).copy(Bytes(c, guid), guid_size);
	records = at;
	return loaded;
}

} // namespace

int32_t civ3::save::load_game(rc::Cpu& c, gaddr<const char> path) {
	const MappedFile mapped = civ3::Frame(c).local<MappedFile>(mapped_at);
	direct_at<engine::mapped_file_construct>(c, frame, mapped);
	const uint32_t old_cursor = wait_cursor(c, frame);
	const TempFile temp = temp_file(c);
	const gaddr<const char> file = direct_at<decompress_file>(c, load_decompress_at, temp, path, 0u);
	const uint32_t view = direct_at<engine::mapped_file_open>(c, frame, mapped, file, MappedFile::sequential).addr;
	Load r = cannot_open;
	if (view) {
		if (civ3::direct_at<civ3::engine::sound_is_playing>(c, frame, load_menu_music(c)))
			civ3::direct_at<civ3::engine::sound_fade_out>(c, frame, load_menu_music(c).addr, fade_ms);
		civ3::direct_at<civ3::game::map_music_stop>(c, frame);
		uint32_t records = 0;
		r = read_header(c, view, records);
		if (r == loaded) {
			civ3::direct_at<civ3::ui::main_screen_select_unit>(c, frame, civ3::the_main_screen(c),
				0, 0);
			civ3::net::net_globals::turn_waiting(c) = 0;
			loading_game(c) = 1;
			civ3::direct_at<civ3::ui::message_log_progress>(c, frame, civ3::the_main_gui(c), 1, 0);
			if (!direct_at<serialize_game_data>(c, frame, gaddr<uint8_t>(records), false)) {
				r = bad_records;
			} else {
				the_game(c).ticks_at_save() = civ3::platform_at<platform::timer::ticks>(c, frame);
				civ3::the_animator(c).map_redraw() = 1;
				if (const Unit unit{c, civ3::the_main_screen(c).current_unit().get()})
					(civ3::direct_at<civ3::ui::main_screen_center_on>(c, frame,
						civ3::the_main_screen(c), unit.x().get(), unit.y().get(), 0, 1, 0), civ3::previous_result(c));
				else
					civ3::direct_at<civ3::ui::main_screen_scroll_to>(c, frame,
						civ3::the_main_screen(c), the_main_screen(c).scroll_x(),
						the_main_screen(c).scroll_y(), 0, 1);
				direct_at<engine::units_set_animations>(c, frame);
				const int32_t id = civ3::the_main_screen(c).screen_player();
				direct_at<game::initialize_map_music>(c, frame, static_cast<uint32_t>(id),
					static_cast<uint32_t>(player(c, static_cast<uint32_t>(id)).era().get()), 0);
			}
		}
		direct_at<engine::mapped_file_close>(c, frame, mapped);
		civ3::direct_at<civ3::engine::flush_paint_messages>(c, frame);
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
	const TempFile temp = civ3::Frame(c).local<TempFile>(present_temp_at);
	temp.name().bytes()[0] = 0;
	const gaddr<const char> file = direct_at<decompress_file>(c, present_decompress_at, temp, path, 0u);
	bool present = false;
	if (const uint32_t stream = direct_at<crt::fopen>(c, depth, file, ::civ3::source_literals::str_rb.ptr().addr).addr) {
		const Frame frame(c);
		const auto read = [&](uint32_t at, uint32_t size) {
			const uint32_t local = frame.local<uint8_t>(at).addr;
			direct_at<crt::fread>(c, depth, local, size, 1u, stream);
			return Bytes(c, local);
		};
		const auto number = [&] { return read(present_number_at, 4).at<int32_t>(0).get(); };
		present = matches_magic(read(present_magic_at, magic_bytes - 1)) &&
		          read(present_mark_at, 1).at<uint8_t>(0) == SaveHeader::end_of_text_mark &&
		          number() >= SaveHeader::first_major_with_minor && number() >= SaveHeader::first_minor_with_guid;
		if (present) {
			const Bytes saved = read(present_guid_at, guid_size);
			const Bytes expected(c, guid);
			for (uint32_t i = 0; i < guid_size; ++i)
				if (saved.at<uint8_t>(i) != expected.at<uint8_t>(i)) { present = false; break; }
		}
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
	if (!civ3::net::net_globals::turn_waiting(c) && !the_game(c).is_pbem()) return;
	const Frame frame(c);
	const uint32_t chosen = frame.local<char[path_size]>(dialog_path_at).addr;
	const uint32_t latest = frame.local<char[path_size]>(dialog_copy_at).addr;
	if (direct_at<save_file_dialog>(c, depth, chosen, path_size) != 0) return;
	const uint32_t popup = civ3::direct_at<civ3::ui::get_popup_form>(c, depth).addr;
	const std::string name = text(c, chosen);
	put(c, latest, name.substr(0, name.find('.')));
	direct_at<prefs::write_string>(c, depth, ::civ3::source_literals::str_latest_save.ptr().addr, latest);
	if (direct_at<save_game>(c, depth, chosen, true, 0u)) return;
	civ3::direct_at<civ3::engine::text_param_string>(c, depth, 0, chosen, static_cast<int32_t>(none),
		static_cast<int32_t>(none));
	const uint32_t flags = static_cast<uint8_t>(civ3::direct_at<civ3::net::is_multiplayer>(c, depth)) ? civ3::Popup::not_now : 0u;
	Popup(c, popup).set_script_text_at(c, depth, script_path(c).addr,
		::source_literals::str_savefailed.ptr().addr, -1, 0, flags, 0);
	civ3::direct_at<civ3::ui::popup_show>(c, depth, civ3::Popup(c, popup), 0, 0);
	civ3::direct_at<civ3::engine::flush_paint_messages>(c, depth);
}

// ------------------------------------------------------------ the autosaves

namespace {

// The autosave's date and the listing's pattern and find data, where the
// original's frames have them; the calls go below them.
constexpr uint32_t date_at = 0x7c;
constexpr uint32_t pattern_at = 0x104, find_data_at = 0x21c;
constexpr int32_t default_autosaves = 5;


// saves\auto\Conquests <label> into the temporary string, for a date to
// follow.
void autosave_prefix(rc::Cpu& c, uint32_t depth) {
	const gaddr<const char> label = civ3::text_labels(c)[civ3::labels::autosave / sizeof(uint32_t)].get();
	const uint32_t checked = civ3::direct_at<civ3::engine::text_buffer_check_ptr>(c, depth,
		civ3::the_text_buffer(c), label).addr;
	put(c, civ3::temp_str(c).addr, text(c, ::civ3::image_strings::autosave_folder(c).get()) + text(c, ::civ3::image_strings::autosave_prefix(c).get()) +
	                              text(c, checked) + text(c, ::civ3::source_literals::str_space.ptr().addr));
}

// The extension after the date that the temporary string holds.
void add_extension(rc::Cpu& c) {
	put(c, civ3::temp_str(c).addr,
	    text(c, civ3::temp_str(c).addr) + text(c, ::civ3::source_literals::str_dot.ptr().addr) + text(c, ::civ3::image_strings::save_extension(c).get()));
}

bool autosaving(const rc::Cpu& c) { return civ3::the_game(c).preferences() & civ3::Game::autosaves; }

} // namespace

void civ3::save::autosave(rc::Cpu& c) {
	constexpr uint32_t depth = date_at;
	if (!autosaving(c)) return;
	const int32_t kept = direct_at<prefs::read_int>(c, depth, ::source_literals::str_max_autosaves.ptr().addr, default_autosaves, 0);
	// The turn whose autosave goes, as the original's subtraction wraps.
	const uint32_t turn = static_cast<uint32_t>(the_game(c).turn().get());
	const int32_t oldest = static_cast<int32_t>(turn - static_cast<uint32_t>(kept));
	if (oldest > 0) {
		autosave_prefix(c, depth);
		const Date date = civ3::Frame(c).local<Date>(date_at);
		civ3::direct_at<civ3::engine::dataio_construct>(c, depth, civ3::DataIO(c, date.addr));
		date.io().vtable() = CIV3_VTABLE(date_vtable).addr;
		civ3::direct_at<civ3::date::construct>(c, depth, civ3::Date(c, date.addr));
		direct_at<date::set_turn>(c, depth, date, oldest);
		civ3::direct_at<civ3::game::date_format>(c, depth, civ3::temp_str(c).addr, civ3::Date(c, date.addr));
		add_extension(c);
		direct_at<crt::remove>(c, depth, civ3::temp_str(c).addr);
		civ3::direct_at<civ3::engine::dataio_destruct>(c, depth, civ3::DataIO(c, date.addr));
	}
	autosave_prefix(c, depth);
	civ3::direct_at<civ3::game::date_format_current>(c, depth, civ3::temp_str(c).addr);
	add_extension(c);
	direct_at<save_game>(c, depth, civ3::temp_str(c).addr, false, 0u);
}

void civ3::save::remove_autosaves(rc::Cpu& c) {
	constexpr uint32_t depth = find_data_at;
	if (!autosaving(c)) return;
	const std::string folder = text(c, ::civ3::image_strings::autosave_folder(c).get());
	const uint32_t pattern = Frame(c).local<char[0x104]>(pattern_at).addr;
	put(c, pattern, folder + text(c, ::source_literals::str_all_files.ptr().addr));
	const FindData data = civ3::Frame(c).local<FindData>(find_data_at);
	const int32_t search = direct_at<crt::_findfirst>(c, depth, pattern, data);
	if (search == -1) return;
	do {
		put(c, civ3::temp_str(c).addr, folder + std::string(data.name().get()));
		direct_at<crt::remove>(c, depth, civ3::temp_str(c).addr);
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
