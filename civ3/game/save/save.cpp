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
// mode the platform's virtual clock and seeded GUIDs make them the same from
// run to run.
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
// work buffers are allocated and freed as the original does, as later heap
// blocks and stale heap bytes in saves depend on it.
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
#include "civ3/net/state.h"
#include "civ3/engine/state.h"
#include "civ3/game/unit_state.h"
#include "civ3/game/tutorial.h"
#include "civ3/game/palace.h"
#include "civ3/game/tile.h"
#include "civ3/net/layer_globals.h"
#include "civ3/game/image_strings.h"
#include "civ3/net/mp_object.h"
#include "civ3/engine/files.h"
#include "civ3/engine/audio.h"
#include "civ3/engine/snippets.h"
#include "civ3/engine/text.h"
#include "civ3/engine/dataio.h"
#include "civ3/engine/unit_art.h"
#include "civ3/engine/window.h"
#include "civ3/guest/frame.h"
#include "civ3/net/multiplayer.h"
#include "civ3/source_literals.h"
#include "civ3/game/dates.h"
#include "civ3/game/map_save.h"
#include "civ3/game/audio.h"
#include "civ3/game/player.h"
#include "civ3/game/replay.h"
#include "civ3/game/scenario_load.h"
#include "civ3/game/score.h"
#include "civ3/guest/override.h"
#include "platform/process.h"
#include "platform/timer.h"
#include "platform/input.h"
#include "civ3/crt/format.h"
#include "civ3/game/interface.h"
#include "civ3/game/labels.h"
#include "civ3/game/save.h"

#include "civ3/crt/runtime.h"
#include "civ3/dcl/dcl.h"
#include "civ3/game/city.h"
#include "civ3/game/game.h"
#include "civ3/game/id_list.h"
#include "civ3/game/prefs.h"
#include "civ3/game/unit.h"
#include "civ3/game/state.h"

#include <cstring>
#include <string>
#include <string_view>

namespace civ3::image_strings {
namespace {

CIV3_GLOBAL_INIT(autosave_folder, autosave_folder, gaddr<const char>, str_autosave_folder_text.ptr());
CIV3_GLOBAL_INIT(autosave_prefix, autosave_prefix, gaddr<const char>, str_autosave_prefix_text.ptr());
CIV3_GLOBAL_INIT(temp_name_prefix, temp_name_prefix, gaddr<const char>, str_temp_name_prefix_text.ptr());
CIV3_GLOBAL_INIT(temp_name_suffix, temp_name_suffix, gaddr<const char>, str_temp_name_suffix_text.ptr());

} // namespace
} // namespace civ3::image_strings

namespace {
namespace source_literals {

CIV3_STRING(str_all_files, "*.*");
CIV3_STRING(str_max_autosaves, "Max Autosaves");
CIV3_STRING(str_savefailed, "SAVEFAILED");
CIV3_STRING(str_temp_format, "%s%d%s");

} // namespace source_literals
} // namespace

namespace {

namespace crt = civ3::crt;
using civ3::Bytes;
using civ3::DataIO;
using civ3::FileStreams;
using civ3::gaddr;
using civ3::MappedFile;
using civ3::SaveHeader;
using civ3::TempFile;

std::string text(gaddr<const char> a) { return std::string(Bytes(a).str()); }

void put(gaddr<char> to, std::string_view s) {
	const std::string terminated(s);
	Bytes(to).copy(terminated.c_str(), terminated.size() + 1);
}


constexpr uint32_t guid_size = 16;
// The cursor while a game is written or read.
constexpr platform::input::SystemCursor idc_wait = platform::input::SystemCursor::wait;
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
platform::input::SystemCursor wait_cursor() {
	const platform::input::SystemCursor old = platform::input::cursor();
	platform::input::set_cursor(idc_wait);
	return old;
}

} // namespace

// ------------------------------------------------------------ the DCL's callbacks

uint32_t civ3::save::dcl_read_file(gaddr<uint8_t> buffer, gaddr<const uint32_t> size, gaddr<dcl::Param> param) {
	const FileStreams streams = deref(param.as<FileStreams>());
	uint32_t count{};
	Local<uint32_t> count_slot = local_view<uint32_t>(count);
	const uint32_t n = crt::fread(buffer, 1u, Bytes(size).at<uint32_t>(0).get(), streams.in().get());
	count_slot = n;
	if (n) streams.crc() = dcl::crc32(buffer, count_slot.ptr().as<const uint32_t>(), streams.crc().ptr());
	return n;
}

uint32_t civ3::save::dcl_write_file(gaddr<const uint8_t> buffer, gaddr<const uint32_t> size, gaddr<dcl::Param> param) {
	const FileStreams streams = deref(param.as<FileStreams>());
	uint32_t count{};
	Local<uint32_t> count_slot = local_view<uint32_t>(count);
	const uint32_t n = crt::fwrite(buffer, 1u, Bytes(size).at<uint32_t>(0).get(), streams.out().get());
	count_slot = n;
	if (!n) return 0;
	const uint32_t crc = dcl::crc32(buffer, count_slot.ptr().as<const uint32_t>(), streams.crc().ptr());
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

// The temporary file made, the first of save0.tmp to save4.tmp that fopen
// can open for writing, its name kept in `temp`; the stream, or null with
// none, which leaves `temp` as it is. Each name is sprintf's, in the
// frame's buffer.
gaddr<civ3::CrtFile> make_temp(TempFile temp) {
	civ3::storage_t<char[sizeof(TempFile::Layout)]> name_storage{};
	const gaddr<char> name = civ3::local_view<char[sizeof(TempFile::Layout)]>(name_storage).ptr();
	for (int32_t i = 0; i < TempFile::names; ++i) {
		civ3::crt::format(name, ::source_literals::str_temp_format.ptr(), civ3::crt::string_arg(::civ3::image_strings::temp_name_prefix().get()), static_cast<int32_t>(static_cast<uint32_t>(i)), civ3::crt::string_arg(::civ3::image_strings::temp_name_suffix().get()));
		if (const civ3::gaddr<civ3::CrtFile> out = crt::fopen(name, ::civ3::source_literals::str_wb.ptr())) {
			put(temp.name().ptr(), text(name));
			return out;
		}
	}
	return nullptr;
}

// The streams that compress and decompress open, at `at` in the frame: the
// file at `path`, and the temporary file. Both closed again (as far as
// they opened) unless both are open.
void open_streams(FileStreams streams, TempFile temp, gaddr<const char> path) {
	const civ3::gaddr<civ3::CrtFile> in = crt::fopen(path, ::civ3::source_literals::str_rb.ptr());
	const gaddr<civ3::CrtFile> out = make_temp(temp);
	streams.in().set(in);
	streams.out().set(out);
	streams.crc() = 0xffffffff;
	if (!in && out) crt::fclose(out);
	if (in && !out) crt::fclose(in);
}

void close_streams(const FileStreams& streams) {
	crt::fclose(streams.in().get());
	crt::fclose(streams.out().get());
}

// The temporary file in the place of `target`.
void replace(TempFile temp, gaddr<const char> target) {
	crt::remove(target);
	crt::rename(temp.name().ptr(), target);
}

} // namespace

uint32_t civ3::save::compress_file(TempFile temp, gaddr<const char> path, gaddr<const char> out) {
	FileStreams::Layout streams_storage{};
	const FileStreams streams = local_view<FileStreams>(streams_storage);
	open_streams(streams, temp, path);
	if (!streams.in() || !streams.out()) return cannot_compress;
	// The streams stay open where there is no work buffer.
	const ImplodeWork work(crt::operator_new(implode_work).as<ImplodeWork>());
	if (!work) return cannot_compress;
	civ3::storage_t<uint32_t> mode_storage{};
	const Local<uint32_t> mode = civ3::local_view<uint32_t>(mode_storage);
	civ3::storage_t<uint32_t> dict_storage{};
	const Local<uint32_t> dict = civ3::local_view<uint32_t>(dict_storage);
	mode.set(dcl::binary);
	dict.set(0x1000);
	const uint32_t r = dcl::implode(code_of<&dcl_read_file>(), code_of<&dcl_write_file>(), work, streams.ptr().as<dcl::Param>(), mode.ptr().as<const uint32_t>(), dict.ptr().as<const uint32_t>());
	close_streams(streams);
	crt::operator_delete(work.ptr());
	replace(temp, out ? out : path);
	return r;
}

civ3::gaddr<const char> civ3::save::decompress_file(TempFile temp, gaddr<const char> path, gaddr<const char> out) {
	FileStreams::Layout streams_storage{};
	const FileStreams streams = local_view<FileStreams>(streams_storage);
	open_streams(streams, temp, path);
	if (!streams.in() || !streams.out()) return path;
	const ExplodeWork work(crt::operator_new(explode_work).as<ExplodeWork>());
	if (!work) return path;
	const uint32_t r = dcl::explode(code_of<&dcl_read_file>(), code_of<&dcl_write_file>(), work, streams.ptr().as<dcl::Param>());
	close_streams(streams);
	crt::operator_delete(work.ptr());
	if (r != dcl::ok) return path;
	if (!out) return temp.name().ptr();
	replace(temp, out);
	return out;
}

// Its 0x400 bytes zeroed (0x005f7800). Returns it.
TempFile civ3::save::temp_file_construct(TempFile temp) {
	civ3::bytes_of(temp).fill(0, sizeof(TempFile::Layout));
	return temp;
}

void civ3::save::temp_file_destruct(TempFile temp) {
	if (temp.name().bytes()[0] && crt::_access(temp.name().ptr(), 0) == 0) crt::remove(temp.name().ptr());
}

// ------------------------------------------------------------ the save's size

namespace {

// The objects of a list by id (id_list.h) asked for their records' bytes,
// by its slots in turn as far as its last, which each call can change.
uint32_t list_records(civ3::IdList l) {
	uint32_t n = 0;
	for (int32_t id = 0; id <= l.last(); ++id)
		if (const ::civ3::DataIO object = l.at_address<::civ3::DataIO>(l.object(id))) n += object.record_size();
	return n;
}

uint32_t record_size(DataIO object) { return civ3::engine::dataio_record_size(object); }

// What save_size adds to the records' bytes [guess: room for a record that
// grows as it is written].
constexpr uint32_t slack = 0x100;

} // namespace

uint32_t civ3::save::save_size() {
	uint32_t n = header_size;
	n += civ3::scenario::record_size(the_scenario());
	n += static_cast<uint32_t>(civ3::game::record_size(the_game()));
	n += record_size(civ3::game::the_interface().console_record());
	for (uint32_t i = 0; i < Player::count; ++i) n += civ3::game::player_record_size(player(i));
	n += civ3::map::world_record_size(the_map().world_record());
	n += list_records(the_unit_list());
	n += list_records(the_city_list());
	n += list_records(civ3::the_colony_list());
	n += slack;
	for (uint32_t i = 0; i < Palace::count; ++i) n += record_size(civ3::the_palaces()[i].io());
	n += static_cast<uint32_t>(civ3::history::record_size(civ3::the_history()));
	n += record_size(the_tutorial().io());
	n += record_size(civ3::game::the_interface().foreign_advisor_record());
	n += static_cast<uint32_t>(civ3::replay::size(civ3::the_replay()));
	n += civ3::the_mp_object().queue().as<::civ3::DataIO>().record_size();
	n += record_size(the_mp_object().io());
	n += list_records(civ3::the_airbase_list());
	n += list_records(the_victory_location_list());
	n += list_records(civ3::the_radar_tower_list());
	n += list_records(civ3::the_outpost_list());
	return n;
}

// ------------------------------------------------------------ writing and reading

namespace {

// save_game's and load_game's locals: the GUID that CoCreateGuid makes, the
// mapped file, the path with its extension, and the temporary file; the
// calls go below them.

// Where load_game and save_present_with_guid call decompress from, as the
// originals do: explode's work buffer, whose bytes the
// heap keeps after it is freed, holds the address of decompress's streams
// in its frame, as the original's holds it (the DCL keeps its state where
// the original does for the same reason, civ3/dcl/dcl.cpp).

} // namespace

uint32_t civ3::save::save_game(gaddr<const char> path, bool compress, gaddr<const uint8_t> guid) {
	const platform::input::SystemCursor old_cursor = wait_cursor();
	civ3::storage_t<char[0x104]> name_storage{};
	const gaddr<char> name = civ3::local_view<char[0x104]>(name_storage).ptr();
	std::string with_extension = text(path);
	if (with_extension.find('.') == std::string::npos)
		with_extension += "." + text(::civ3::image_strings::save_extension().get());
	put(name, with_extension);
	civ3::storage_t<MappedFile> mapped_storage{};
	const MappedFile mapped = civ3::local_view<MappedFile>(mapped_storage);
	engine::mapped_file_construct(mapped);
	// The play time adds the ticks since the last save or load, one less
	// where the clock has not moved past them.
	const Game game = the_game();
	const uint32_t now = platform::timer::milliseconds(), last = game.ticks_at_save();
	game.play_time() += now > last ? now - last : now - last - 1;
	game.ticks_at_save() = platform::timer::milliseconds();
	save_major() = SaveHeader::current_major;
	save_minor() = SaveHeader::current_minor;
	const uint32_t size = save_size();
	uint32_t written = 0;
	if (const gaddr<uint8_t> view = engine::mapped_file_create(mapped, name, size, MappedFile::sequential)) {
		const SaveHeader header(view.as<SaveHeader>());
		put(view.as<char>(), magic);
		header.end_of_text() = SaveHeader::end_of_text_mark;
		header.major() = SaveHeader::current_major;
		header.minor() = SaveHeader::current_minor;
		if (guid) {
			civ3::bytes_of(header.guid()).copy(Bytes(guid), guid_size);
		} else {
			uint8_t generated[guid_size];
			platform::process::make_guid(generated);
			civ3::bytes_of(header.guid()).copy(generated, sizeof generated);
		}
		const uint32_t records = serialize_game_data(view + static_cast<int32_t>(header_size), true);
		written = records ? header_size + records : 0;
		engine::mapped_file_close(mapped);
		if (compress) {
			TempFile::Layout temp_storage{};
			const TempFile temp = local_view<TempFile>(temp_storage);
			compress_file(temp, name, nullptr);
			temp_file_destruct(temp);
		}
	}
	platform::input::set_cursor(old_cursor);
	engine::mapped_file_destruct(mapped);
	return written;
}

namespace {

using civ3::save::Load;
using enum civ3::save::Load;

// The menu's music, which a load fades out over two seconds.
constexpr uint32_t fade_ms = 2000;

// The header from the view: the format and the GUID into their globals, and
// where the records start; or why the game refuses it.
Load read_header(civ3::gaddr<uint8_t> view, civ3::gaddr<uint8_t>& records) {
	using civ3::save_major, civ3::save_minor;
	if (!matches_magic(Bytes(view))) return bad_magic;
	gaddr<uint8_t> at = view + magic_bytes;
	const int32_t major = Bytes(at).at<int32_t>(0).get();
	at += 4;
	if (major < SaveHeader::oldest_major) return refused;
	save_major() = major;
	int32_t minor = 0;
	if (major >= SaveHeader::first_major_with_minor) {
		minor = Bytes(at).at<int32_t>(0).get();
		at += 4;
		if (minor == 1) return refused;
	}
	save_minor() = minor;
	civ3::storage_t<uint8_t[guid_size]> guid_storage{};
	const gaddr<uint8_t> guid = civ3::local_view<uint8_t[guid_size]>(guid_storage).ptr();
	if (minor >= SaveHeader::first_minor_with_guid) {
		Bytes(guid).copy(Bytes(at), guid_size);
		at += guid_size;
	} else {
		platform::process::make_guid(guid_storage);
	}
	civ3::bytes_of(civ3::save_guid()).copy(Bytes(guid), guid_size);
	records = at;
	return loaded;
}

} // namespace

int32_t civ3::save::load_game(gaddr<const char> path) {
	civ3::storage_t<MappedFile> mapped_storage{};
	const MappedFile mapped = civ3::local_view<MappedFile>(mapped_storage);
	engine::mapped_file_construct(mapped);
	const platform::input::SystemCursor old_cursor = wait_cursor();
	TempFile::Layout temp_storage{};
	const TempFile temp = local_view<TempFile>(temp_storage);
	const gaddr<const char> file = decompress_file(temp, path, nullptr);
	const civ3::gaddr<uint8_t> view = engine::mapped_file_open(mapped, file, MappedFile::sequential);
	Load r = cannot_open;
	if (view) {
		if (civ3::engine::sound_is_playing(civ3::menu_music()))
			civ3::engine::sound_fade_out(civ3::menu_music(), fade_ms);
		civ3::game::map_music_stop();
		civ3::gaddr<uint8_t> records = nullptr;
		r = read_header(view, records);
		if (r == loaded) {
			civ3::game::Interface& ui = civ3::game::the_interface();
			ui.select_unit(civ3::Unit::none(), 0u);
			ui.set_turn_waiting(false);
			civ3::game::the_interface().set_loading(true);
			ui.progress(1, nullptr);
			if (!serialize_game_data(records, false)) {
				r = bad_records;
			} else {
				the_game().ticks_at_save() = platform::timer::milliseconds();
				ui.redraw_map();
				if (const Unit unit = ui.selected_unit())
					ui.center_on(unit.x().get(), unit.y().get(), 1, false);
				else
					ui.scroll_back();
				engine::units_set_animations();
				const int32_t id = ui.screen_player();
				game::initialize_map_music(static_cast<uint32_t>(id), static_cast<uint32_t>(player(static_cast<uint32_t>(id)).era().get()), 0);
			}
		}
		engine::mapped_file_close(mapped);
		civ3::engine::flush_paint_messages();
	}
	platform::input::set_cursor(old_cursor);
	temp_file_destruct(temp);
	engine::mapped_file_destruct(mapped);
	return r;
}

namespace {

// save_present_with_guid's locals, where the original's frame has them:
// the temporary file, and what it freads of the header, the
// magic, the 0x1a, a version (the major, then the minor) and the GUID.

} // namespace

bool civ3::save::save_present_with_guid(gaddr<const char> path, gaddr<const uint8_t> guid) {
	civ3::storage_t<TempFile> temp_storage{};
	const TempFile temp = civ3::local_view<TempFile>(temp_storage);
	temp.name().bytes()[0] = 0;
	const gaddr<const char> file = decompress_file(temp, path, nullptr);
	bool present = false;
	if (const civ3::gaddr<civ3::CrtFile> stream = crt::fopen(file, ::civ3::source_literals::str_rb.ptr())) {
		alignas(int32_t) uint8_t buffer[guid_size]{};
		const auto read = [&](uint32_t size) {
			const gaddr<uint8_t> local = local_view<uint8_t[guid_size]>(buffer).ptr();
			crt::fread(local, size, 1u, stream);
			return Bytes(local);
		};
		const auto number = [&] { return read(4).at<int32_t>(0).get(); };
		present = matches_magic(read(magic_bytes - 1)) &&
		          read(1).at<uint8_t>(0) == SaveHeader::end_of_text_mark &&
		          number() >= SaveHeader::first_major_with_minor && number() >= SaveHeader::first_minor_with_guid;
		if (present) {
			const Bytes saved = read(guid_size);
			const Bytes expected(guid);
			for (uint32_t i = 0; i < guid_size; ++i)
				if (saved.at<uint8_t>(i) != expected.at<uint8_t>(i)) { present = false; break; }
		}
		crt::fclose(stream);
	}
	temp_file_destruct(temp);
	return present;
}

namespace {

// The Save dialog's path and its copy without the extension, where the
// original's frame has them.

constexpr uint32_t path_size = 0x100;
constexpr uint32_t none = 0xffffffff;

} // namespace

void civ3::save::save_game_dialog() {
	if (!civ3::game::the_interface().turn_waiting() && !the_game().is_pbem()) return;

	civ3::storage_t<char[path_size]> chosen_storage{};
	const gaddr<char> chosen = civ3::local_view<char[path_size]>(chosen_storage).ptr();
	civ3::storage_t<char[path_size]> latest_storage{};
	const gaddr<char> latest = civ3::local_view<char[path_size]>(latest_storage).ptr();
	if (save_file_dialog(chosen, path_size) != 0) return;
	civ3::game::Popup popup(civ3::game::PopupKind::shared);
	const std::string name = text(chosen);
	put(latest, name.substr(0, name.find('.')));
	prefs::write_string(::civ3::source_literals::str_latest_save.ptr(), latest);
	if (save_game(chosen, true, nullptr)) return;
	civ3::engine::text_param_string(0, chosen, static_cast<int32_t>(none), static_cast<int32_t>(none));
	const uint32_t flags = static_cast<uint8_t>(civ3::net::is_multiplayer()) ? civ3::game::Popup::not_now : 0u;
	popup.text(::source_literals::str_savefailed.ptr(), -1, nullptr, flags);
	popup.show();
	civ3::engine::flush_paint_messages();
}

// ------------------------------------------------------------ the autosaves

namespace {

// The autosave's date and the listing's pattern and find data, where the
// original's frames have them; the calls go below them.
constexpr int32_t default_autosaves = 5;

// saves\auto\Conquests <label> into the temporary string, for a date to
// follow.
void autosave_prefix() {
	const gaddr<const char> label = civ3::text_labels()[civ3::labels::autosave / sizeof(uint32_t)].get();
	const civ3::gaddr<char> checked = civ3::engine::text_buffer_check_ptr(civ3::the_text_buffer(), label);
	put(civ3::temp_str().ptr(), text(::civ3::image_strings::autosave_folder().get()) + text(::civ3::image_strings::autosave_prefix().get()) +
	                              text(checked) + text(::civ3::source_literals::str_space.ptr()));
}

// The extension after the date that the temporary string holds.
void add_extension() {
	put(civ3::temp_str().ptr(), text(civ3::temp_str().ptr()) + text(::civ3::source_literals::str_dot.ptr()) + text(::civ3::image_strings::save_extension().get()));
}

bool autosaving() { return civ3::the_game().preferences() & civ3::Game::autosaves; }

} // namespace

void civ3::save::autosave() {
	if (!autosaving()) return;
	const int32_t kept = prefs::read_int(::source_literals::str_max_autosaves.ptr(), default_autosaves, 0);
	// The turn whose autosave goes, as the original's subtraction wraps.
	const uint32_t turn = static_cast<uint32_t>(the_game().turn().get());
	const int32_t oldest = static_cast<int32_t>(turn - static_cast<uint32_t>(kept));
	if (oldest > 0) {
		autosave_prefix();
		civ3::storage_t<Date> date_storage{};
		const Date date = civ3::local_view<Date>(date_storage);
		civ3::engine::dataio_construct(date.as<civ3::DataIO>());
		date.io().vtable() = CIV3_VTABLE(date_vtable);
		civ3::date::construct(date);
		date::set_turn(date, oldest);
		civ3::game::date_format(civ3::temp_str().ptr(), date);
		add_extension();
		crt::remove(civ3::temp_str().ptr());
		civ3::engine::dataio_destruct(date.as<civ3::DataIO>());
	}
	autosave_prefix();
	civ3::game::date_format_current(civ3::temp_str().ptr());
	add_extension();
	save_game(civ3::temp_str().ptr(), false, nullptr);
}

void civ3::save::remove_autosaves() {
	if (!autosaving()) return;
	const std::string folder = text(::civ3::image_strings::autosave_folder().get());
	civ3::storage_t<char[0x104]> pattern_storage{};
	const gaddr<char> pattern = civ3::local_view<char[0x104]>(pattern_storage).ptr();
	put(pattern, folder + text(::source_literals::str_all_files.ptr()));
	civ3::storage_t<FindData> data_storage{};
	const FindData data = civ3::local_view<FindData>(data_storage);
	const int32_t search = crt::_findfirst(pattern, data);
	if (search == -1) return;
	do {
		put(civ3::temp_str().ptr(), folder + std::string(data.name().get()));
		crt::remove(civ3::temp_str().ptr());
	} while (crt::_findnext(search, data) == 0);
	crt::_findclose(search);
}

