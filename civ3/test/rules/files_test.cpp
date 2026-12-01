#include "civ3/raw.h"
#include "civ3/test/rules/harness.h"

#include "civ3/crt/runtime.h"
#include "civ3/dcl/dcl.h"
#include "civ3/engine/dataio.h"
#include "civ3/engine/file_dialog.h"
#include "civ3/engine/files.h"
#include "civ3/game/biq/scenario_file.h"
#include "civ3/game/biq/terrain.h"
#include "civ3/game/game.h"
#include "civ3/ui/hall_of_fame_screen.h"
#include "civ3/game/image_strings.h"
#include "civ3/game/install.h"
#include "civ3/game/paths.h"
#include "civ3/game/player.h"
#include "civ3/game/prefs.h"
#include "civ3/game/save.h"
#include "civ3/game/scenario.h"
#include "civ3/ui/scenario_list.h"
#include "civ3/game/scenario_load.h"
#include "civ3/net/layer_globals.h"
#include "civ3/engine/drawing.h"
#include "civ3/engine/window.h"
#include "civ3/game/espionage.h"
#include "civ3/ui/main_screen.h"
#include "civ3/ui/name_list.h"
#include "civ3/ui/scenario_screen.h"
#include "platform/dialog.h"
#include "platform/vfs.h"
#include "civ3/game/state.h"
#include "civ3/engine/state.h"
#include "civ3/ui/state.h"

#include <string>
#include <string_view>
#include <vector>

namespace {

using namespace civ3;
using namespace civ3::rule_test;

// The game's files are read and written through the game's C runtime, from
// the game's folder (C:\Civ3\Conquests), so a case sees what the game would.
// Each case writes the files it reads first, and puts back what it changed,
// so the install's own files (whose contents differ between machines) decide
// nothing and later cases see the overlay as it was.
struct GameFile {
	bool found = false;
	std::string bytes;
};

GameFile read_file(std::string_view path) {
	const ScratchString name(path), mode("rb");
	CrtFile* const f = crt::fopen(name.ptr(), mode.ptr());
	if (!f) return {};
	crt::fseek(f, 0, 2);
	const int32_t size = crt::ftell(f);
	crt::fseek(f, 0, 0);
	const ScratchString buffer(static_cast<uint32_t>(size) + 1);
	const uint32_t got = crt::fread(static_cast<void*>(buffer.mut_ptr()), 1u, static_cast<uint32_t>(size), f);
	crt::fclose(f);
	GameFile out{true, {}};
	out.bytes.assign((buffer.ptr()), got);
	return out;
}

bool write_file(std::string_view path, std::string_view bytes) {
	const ScratchString name(path), mode("wb"), body(bytes);
	CrtFile* const f = crt::fopen(name.ptr(), mode.ptr());
	if (!f) return false;
	const uint32_t written = bytes.empty() ? 0u
	    : crt::fwrite(body.ptr(), 1u, static_cast<uint32_t>(bytes.size()), f);
	return crt::fclose(f) == 0 && written == bytes.size();
}

bool exists(std::string_view path) {
	const ScratchString name(path);
	return crt::_access(name.ptr(), 0) == 0;
}

void remove_file(std::string_view path) {
	const ScratchString name(path);
	crt::remove(name.ptr());
}

// A file put back as it was at the case's start, or removed where it was not
// there.
class KeptFile {
public:
	KeptFile(std::string path) : path_(std::move(path)), kept_(read_file(path_)) {}
	~KeptFile() {
		if (kept_.found) write_file(path_, kept_.bytes);
		else remove_file(path_);
	}
	KeptFile(const KeptFile&) = delete;
	KeptFile& operator=(const KeptFile&) = delete;

private:
		std::string path_;
	GameFile kept_;
};

uint32_t fnv1a(std::string_view bytes) {
	uint32_t h = 0x811c9dc5u;
	for (const char ch : bytes) h = (h ^ static_cast<uint8_t>(ch)) * 0x01000193u;
	return h;
}

std::string le32(uint32_t v) {
	std::string s(4, '\0');
	for (uint32_t i = 0; i < 4; ++i) s[i] = static_cast<char>(v >> (8 * i) & 0xff);
	return s;
}

// ------------------------------------------------------------ conquests.ini

// The preferences file as the game names it (".\conquests.ini"), with the
// keys the rule tests' overlay starts with, so no earlier case's keys stay.
constexpr std::string_view ini_head = "[Conquests]\r\nNoSound=1\r\nNoForceFeedback=1\r\nNoAIPatrol=1\r\n";

std::string prefs_path() { return std::string((civ3::image_strings::prefs_file())); }

void test_prefs_reads(Harness& h) {
h.load_save("saves/rome_multiplayer.SAV");
	const std::string ini = prefs_path();
	const KeptFile kept(ini);
	const auto read_text = [&](std::string_view key, std::string_view value) {
		const ScratchString k(key), v(value);
		return std::string((prefs::read_string(civ3::game_state, k.ptr(), v.ptr(), 0)));
	};
	const auto read_number = [&](std::string_view key, int32_t value) {
		const ScratchString k(key);
		return prefs::read_int(civ3::game_state, k.ptr(), value, 0);
	};
	// A value that a player wrote in quotes keeps its white space
	// (GetPrivateProfileStringA strips only the quotes): atoi's skip at the
	// start of the value (0x00585b00 reads the number with atoi).
	const std::string long_value(0x120, 'L');
	h.require(write_file(ini, std::string(ini_head) + "Prefs Format=2\r\nRuleTestNumber=\" \t42\"\r\n"
	                                   "RuleTestText=from file\r\nRuleTestLong=" + long_value + "\r\n"),
	          "The preferences file can be written");
	h.check("prefs_read_int", "0x00585b00", "quoted_white_space", Record()
	        .add("value", read_number("RuleTestNumber", 7)).add("missing", read_number("RuleTestMissing", -3)));
	// Format 2 asks the file: a key it lacks gives the default without the
	// spaces at its end, and a long value is cut to the 0x100 bytes of the
	// value buffer, its NUL included (0x00585a30).
	const std::string padded = read_text("RuleTestMissing", "Default text   ");
	const std::string from_file = read_text("RuleTestText", "default");
	const std::string cut = read_text("RuleTestLong", "default");
	h.check("prefs_read_string", "0x00585a30", "format_2", Record()
	        .add("padded_default", padded).add("padded_size", static_cast<uint32_t>(padded.size()))
	        .add("from_file", from_file).add("long_size", static_cast<uint32_t>(cut.size())));
	// An older file's format, 1, or none: the text is the default, whatever
	// the file has.
	for (const std::string_view format : {"1", ""}) {
		std::string body(ini_head);
		if (!format.empty()) body += "Prefs Format=" + std::string(format) + "\r\n";
		body += "RuleTestText=from file\r\n";
		h.require(write_file(ini, body), "The preferences file can be written");
		h.check("prefs_read_string", "0x00585a30", format.empty() ? "no_format" : "format_1", Record()
		        .add("value", read_text("RuleTestText", "default")));
	}
}

CIV3_RULE_TEST("files", "prefs_read_int", "0x00585b00", test_prefs_reads);

// The new-game setup's write (0x00587090), as the game's start writes it: the
// game's preferences go into the setup's first, and "Prefs Format" is written
// before the keys.
void test_prefs_write_setup(Harness& h) {
h.load_save("saves/rome_multiplayer.SAV");
	const std::string ini = prefs_path();
	const KeptFile kept(ini);
	h.require(write_file(ini, ini_head), "The preferences file can be written");
	Game* game = &the_game();
	NewGame* setup = &the_new_game();
	const uint32_t game_preferences = game->preferences;
	// The setup's own differ from the game's: the options screen changes
	// the game's (preferences 0x00585xxx keys of the in-game options).
	setup->preferences = game_preferences ^ 0x00000101u;
	prefs::write_setup(civ3::game_state);
	const GameFile written = read_file(ini);
	h.require(written.found, "The setup was written");
	const size_t format_at = written.bytes.find("Prefs Format=");
	const size_t difficulty_at = written.bytes.find("Difficulty=");
	const size_t preferences_at = written.bytes.find("\nPreferences=");
	const std::string preferences = preferences_at == std::string::npos ? std::string()
	    : written.bytes.substr(preferences_at + 13, written.bytes.find('\r', preferences_at) - preferences_at - 13);
	h.check("prefs_write_setup", "0x00587090", "game_preferences", Record()
	        .add("format_first", format_at != std::string::npos && format_at < difficulty_at)
	        .add("setup_is_game", setup->preferences == game_preferences)
	        .add("preferences", preferences).add("file_hash", fnv1a(written.bytes)).hex("game", game_preferences));
}

CIV3_RULE_TEST("files", "prefs_write_setup", "0x00587090", test_prefs_write_setup);

// ------------------------------------------------------------ DataIO

// A record read into a block (0x004fcbb0), as a load reads each of a saved
// game's: one of another FOURCC (a damaged file) fails, one recorded longer
// than the block (a later format's) fills the block and no more and gives
// its own size, and one whose block overlaps the bytes it is read from is
// copied forwards.
void test_dataio_read(Harness& h) {
h.load_save("saves/rome_multiplayer.SAV");
	constexpr uint32_t size = 16;
	const ScratchString bytes(0x40);
	uint8_t* const b = raw_bytes(bytes.mut_ptr());
	DataIO storage;
	DataIO* io = &storage;
	io->fourcc = 0x54494e55; // "UNIT"
	const auto fill = [&](uint32_t fourcc, uint32_t recorded) {
		for (uint32_t i = 0; i < 0x40; ++i) b[i] = static_cast<uint8_t>(0x80 + i);
		store(b, fourcc);
		store(b + 4, recorded);
	};
	const auto record = [&](uint32_t result, uint32_t block_at) {
		Record r;
		r.add("result", result).add("error", io->last_error);
		std::string block;
		for (uint32_t i = 0; i < size + 2; ++i) block += std::to_string(b[block_at + i]) + ",";
		return r.add("block", block);
	};
	const auto set_block = [&](uint32_t at) {
		io->DataIO::set_block(static_cast<void*>((bytes.mut_ptr() + static_cast<int32_t>(at))), static_cast<void*>((bytes.mut_ptr() + static_cast<int32_t>(at + size - 4))), 4u);
	};
	set_block(0x20);
	io->last_error = 0;
	fill(0x54494e56, size); // "VNIT": its low byte differs
	h.check("other_fourcc", record(io->DataIO::read(civ3::game_state, static_cast<void*>(bytes.mut_ptr())), 0x20));
	io->last_error = 0;
	fill(0x55494e55, size); // "UNIU": only its high byte differs
	h.check("other_fourcc_high_byte", record(io->DataIO::read(civ3::game_state, static_cast<void*>(bytes.mut_ptr())), 0x20));
	io->last_error = 0;
	fill(0x54494e55, size + 1);
	h.check("longer_by_one", record(io->DataIO::read(civ3::game_state, static_cast<void*>(bytes.mut_ptr())), 0x20));
	fill(0x54494e55, size + 8);
	h.check("longer", record(io->DataIO::read(civ3::game_state, static_cast<void*>(bytes.mut_ptr())), 0x20));
	fill(0x54494e55, size - 4);
	h.check("shorter", record(io->DataIO::read(civ3::game_state, static_cast<void*>(bytes.mut_ptr())), 0x20));
	// The block four bytes past the record's own block.
	set_block(DataIO::header + 4);
	fill(0x54494e55, size);
	h.check("overlapping", record(io->DataIO::read(civ3::game_state, static_cast<void*>(bytes.mut_ptr())), DataIO::header + 4));
}

CIV3_RULE_TEST("files", "dataio_read", "0x004fcbb0", test_dataio_read);

// ------------------------------------------------------------ the DCL

// The original loads, then writes back, the unnamed bytes in the 0x1d8
// UNIT payload (unit_write, 0x005cd050). The fixture has the exact input
// bytes for the recorded compression check. Only substitute those bytes
// after checking the native writer zeroed them in every unit.
void restore_fixture_unit_padding(Harness& h, const std::string& fixture, std::string& saved) {
	const std::string header = "UNIT" + le32(0x1d8);
	size_t cursor = 0;
	size_t units = 0;
	for (size_t pos; (pos = fixture.find(header, cursor)) != std::string::npos;) {
		const size_t payload = pos + header.size();
		cursor = payload + 0x1d8;
		h.require(cursor <= fixture.size() && cursor <= saved.size() &&
		          saved.compare(pos, header.size() + 4, fixture, pos, header.size() + 4) == 0,
		          "UNIT header and id match the loaded fixture");
		for (size_t i : {0x3e, 0x3f, 0x49, 0x4a, 0x4b, 0x1bd, 0x1be, 0x1bf, 0x1c9, 0x1ce, 0x1cf}) {
			h.require(saved[payload + i] == 0, "UNIT file padding is zero");
			saved[payload + i] = fixture[payload + i];
		}
		++units;
	}
	h.require(units == 128, "All 128 UNIT records in rome_multiplayer.SAV were checked");
}

// A saved game's compression (0x005f7540) and decompression (0x005f76c0)
// of a text file of the install, and the CRC-32 the callbacks keep of
// what they move (0x006488e0, from 0x005f74b0 and 0x005f7500).
void test_dcl(Harness& h) {
h.load_save("saves/rome_multiplayer.SAV");
	// Text\PediaIcons.txt has long runs of repeated bytes (its lines of
	// art paths), which implode codes as repetitions.
	const std::string source = R"(Text\PediaIcons.txt)";
	const GameFile plain = read_file(source);
	h.require(plain.found && plain.bytes.size() > 0x4000, "The install has the text file");
	const std::string packed_path = R"(Saves\RuleTest\rule-dcl.bin)", unpacked_path = R"(Saves\RuleTest\rule-dcl.txt)";
	const ScratchString from(source), packed(packed_path), unpacked(unpacked_path);
	{
		ScratchObject<TempFile> temp;
		const uint32_t r = temp.get()->TempFile::compress_file(from.ptr(), packed.ptr());
		temp.end();
		const GameFile out = read_file(packed_path);
		h.check("compress_file", "0x005f7540", "pedia_icons", Record().add("result", r)
		        .add("size", static_cast<uint32_t>(out.bytes.size())).hex("hash", fnv1a(out.bytes)));
	}
	{
		ScratchObject<TempFile> temp;
		const char* const r = temp.get()->TempFile::decompress_file(packed.ptr(), unpacked.ptr());
		temp.end();
		const GameFile out = read_file(unpacked_path);
		h.check("decompress_file", "0x005f76c0", "pedia_icons", Record()
		        .add("to_out", r == unpacked.ptr()).add("same", out.bytes == plain.bytes));
	}
	// A saved game compressed as save_game compresses one, with the custom
	// names a player typed on the new game's screen (Player 0x10fc on),
	// which repeat an eleven-letter text twice before the third: implode
	// takes the first repetition of exactly that length it finds.
	{
		Player* p = player(civ3::game_state, static_cast<uint32_t>(the_main_screen().screen_player));
		p->custom_leader_name.assign_padded("Rule Harbor1");
		p->custom_leader_title.assign_padded("Rule Harbor2");
		p->custom_formal_name.assign_padded("The Rule Harbor3");
		const std::string game_packed = R"(Saves\RuleTest\rule-dcl.SAV)";
		// The network game's GUID, which a save of one keeps.
		const ScratchString out(game_packed), guid("0123456789abcdef");
		const uint32_t written = save::save_game(civ3::game_state, out.ptr(), true, reinterpret_cast<const uint8_t*>(guid.ptr()));
		// The original file is 60370 bytes. Its checked prefix ends at
		// 56274, even when the size of the trailing RPLE records changes.
		constexpr size_t checked_bytes = 60370 - 0x1000;
		const GameFile actual = read_file(game_packed);
		// Running the original save_game (0x00591bb0) with only the eleven
		// UNIT padding bytes cleared in each of the fixture's 128 units
		// gives this hash over the very same prefix of its DCL output.
		h.require(actual.bytes.size() >= checked_bytes &&
		          fnv1a(std::string_view(actual.bytes).substr(0, checked_bytes)) == 0x9a7a1884,
		          "The saved file matches the original compressor on zero-padded units");
		const std::string comparison = R"(Saves\RuleTest\rule-dcl-comparison.SAV)";
		const ScratchString copy(comparison);
		ScratchObject<TempFile> temp;
		h.require(temp.get()->TempFile::decompress_file(out.ptr(), copy.ptr()) == copy.ptr(),
		          "The compressed game can be decompressed");
		const GameFile fixture = read_file(R"(Saves\RuleTest\test.SAV)");
		GameFile comparison_game = read_file(comparison);
		restore_fixture_unit_padding(h, fixture.bytes, comparison_game.bytes);
		h.require(write_file(comparison, comparison_game.bytes), "The comparison copy was written");
		h.require(temp.get()->TempFile::compress_file(copy.ptr(), nullptr) == 0,
		          "The comparison copy was compressed");
		temp.end();
		const GameFile packed_game = read_file(comparison);
		remove_file(comparison);
		remove_file(game_packed);
		h.require(packed_game.bytes.size() >= checked_bytes, "The saved game contains the checked prefix");
		h.check("save_game", "0x00591bb0", "compressed_custom_names", Record().add("written", written != 0)
		        .hex("hash", fnv1a(std::string_view(packed_game.bytes).substr(0, checked_bytes))));
	}
	// The compressed file cut short inside its second block of input: the
	// read past the cut ends the explosion.
	{
		const GameFile whole = read_file(packed_path);
		h.require(whole.bytes.size() > 0x1000, "The compressed file is more than two of explode's reads");
		const std::string cut_path = R"(Saves\RuleTest\rule-dcl-cut.bin)", cut_out = R"(Saves\RuleTest\rule-dcl-cut.txt)";
		h.require(write_file(cut_path, whole.bytes.substr(0, 0xa40)), "The cut file can be written");
		remove_file(cut_out);
		const ScratchString cut(cut_path), out(cut_out);
		ScratchObject<TempFile> temp;
		const char* const r = temp.get()->TempFile::decompress_file(cut.ptr(), out.ptr());
		const std::string temp_name(temp->name.view());
		const GameFile left = read_file(temp_name);
		temp.end();
		h.check("explode", "0x00649400", "cut_short", Record().add("to_path", r == cut.ptr())
		        .add("out_made", exists(cut_out)).add("temp_size", static_cast<uint32_t>(left.bytes.size()))
		        .hex("temp_hash", fnv1a(left.bytes)).add("temp_removed", !exists(temp_name)));
		remove_file(cut_path);
	}
	// The CRC of the file's bytes as the read callback starts it.
	{
		const std::string head = plain.bytes.substr(0, 0x800);
		const ScratchString buffer(head);
		const Scratch<uint32_t> size(static_cast<uint32_t>(head.size()));
		Scratch<uint32_t> prior(0xffffffffu);
		const uint32_t crc = dcl::crc32(reinterpret_cast<const uint8_t*>(buffer.ptr()), static_cast<const uint32_t*>(size.ptr()), static_cast<const uint32_t*>(prior.ptr()));
		prior = crc;
		const uint32_t continued = dcl::crc32(reinterpret_cast<const uint8_t*>(buffer.ptr()), static_cast<const uint32_t*>(size.ptr()), static_cast<const uint32_t*>(prior.ptr()));
		h.check("crc32", "0x006488e0", "pedia_icons_block", Record().hex("crc", crc).hex("continued", continued)
		        .hex("prior_kept", prior.get()));
	}
	remove_file(packed_path);
	remove_file(unpacked_path);
}

CIV3_RULE_TEST("files", "implode", "0x00648920", test_dcl);

// ------------------------------------------------------------ mapped files

// The campaign record's and the saves' file (0x0062aee0 to 0x0062b0c0): the
// size an open keeps, a file made over a longer one, and the handle a close
// gives back, which the next open takes again.
void test_mapped_files(Harness& h) {
h.load_save("saves/rome_multiplayer.SAV");
	const std::string path = R"(Saves\RuleTest\rule-mapped.bin)";
	h.require(write_file(path, std::string(0x123, 'M')), "The file can be written");
	const ScratchString name(path);
	ScratchObject<MappedFile> storage;
	MappedFile* file = storage.get();
	uint8_t* const view = file->open(name.ptr(), 1u);
	h.require(view != 0, "The file maps");
	const uint32_t first_handle = file->handle;
	const uint32_t size = file->file_size;
	const uint8_t first_byte = *raw_bytes(view);
	file->close();
	const uint32_t closed_handle = file->handle;
	h.require(file->open(name.ptr(), 1u) != 0, "The file maps again");
	const uint32_t second_handle = file->handle;
	file->close();
	h.check("mapped_file_open", "0x0062aee0", "existing", Record().add("size", size).add("first_byte", first_byte));
	h.check("mapped_file_close", "0x0062b0c0", "reopened", Record().add("same_handle", second_handle == first_handle)
	        .hex("closed_handle", closed_handle));
	// Made at 0x20 bytes over the file of 0x123.
	uint8_t* const made = file->create(name.ptr(), 0x20u, 1u);
	h.require(made != 0, "The file is made");
	*raw_bytes(made) = 'N';
	file->close();
	const GameFile after = read_file(path);
	h.check("mapped_file_create", "0x0062afa0", "over_longer", Record()
	        .add("size", static_cast<uint32_t>(after.bytes.size())).hex("hash", fnv1a(after.bytes)));
	storage.end();
	remove_file(path);
}

CIV3_RULE_TEST("files", "mapped_file_open", "0x0062aee0", test_mapped_files);

// ------------------------------------------------------------ saved games

// The compressor's temporary file deleted with its name (0x005f7820), as
// load_game deletes the exploded copy of a save.
void test_temp_file(Harness& h) {
h.load_save("saves/rome_multiplayer.SAV");
	const std::string path = "save3.tmp";
	h.require(write_file(path, "temporary"), "The temporary file can be written");
	ScratchObject<TempFile> temp;
	temp->name.assign_padded(path);
	temp.end();
	const bool removed = !exists(path);
	remove_file(path);
	h.check("temp_file_destruct", "0x005f7820", "existing", Record().add("removed", removed));
}

CIV3_RULE_TEST("files", "temp_file_destruct", "0x005f7820", test_temp_file);

// A saved game's header as save_game writes it (0x00591bb0): "CIV3", its NUL
// and 0x1a, the major and minor versions and the GUID.
std::string save_header(int32_t major, int32_t minor, std::string_view guid) {
	std::string s("CIV3", 4);
	s += '\0';
	s += '\x1a';
	s += le32(static_cast<uint32_t>(major));
	s += le32(static_cast<uint32_t>(minor));
	s += guid;
	return s;
}

// Headers of older formats, which the load (0x005920e0) refuses or reads
// on, and the network game's check of a save's GUID (0x00592b10), which only
// a format with one has.
void test_save_headers(Harness& h) {
h.load_save("saves/rome_multiplayer.SAV");
	const std::string guid = "0123456789abcdef";
	const std::string path = R"(Saves\RuleTest\rule-header.SAV)";
	const ScratchString name(path);
	// The saved game's records under the header of an older format, which
	// has no GUID: the minor version 1 of the major 0x11 on is refused, the
	// minor 2 read (0x005920e0's test of the minor, then of a GUID's).
	{
		const ScratchString saved(R"(Saves\RuleTest\test.SAV)"), plain(R"(Saves\RuleTest\rule-plain.SAV)");
		ScratchObject<TempFile> temp;
		temp.get()->TempFile::decompress_file(saved.ptr(), plain.ptr());
		temp.end();
	}
	// A saved game written uncompressed is not exploded.
	GameFile plain = read_file(R"(Saves\RuleTest\rule-plain.SAV)");
	if (!plain.found) plain = read_file(R"(Saves\RuleTest\test.SAV)");
	remove_file(R"(Saves\RuleTest\rule-plain.SAV)");
	const uint32_t header_bytes = sizeof(SaveHeader);
	h.require(plain.found && plain.bytes.substr(0, 4) == "CIV3" && plain.bytes.size() > header_bytes,
	          "The saved game decompresses");
	for (const int32_t minor : {1, 2}) {
		h.require(write_file(path, save_header(0x18, minor, "") + plain.bytes.substr(header_bytes)),
		          "The saved game can be written");
		const int32_t r = save::load_game(civ3::game_state, name.ptr());
		the_scenario().clear_loaded();
		h.check("load_game", "0x005920e0", "minor_" + std::to_string(minor), Record().add("result", r)
		        .add("turn", the_game().turn));
	}
	const ScratchString id(guid);
	for (const int32_t minor : {6, 7}) {
		h.require(write_file(path, save_header(0x18, minor, guid)), "The header can be written");
		h.check("save_present_with_guid", "0x00592b10", "minor_" + std::to_string(minor), Record()
		        .add("present", save::save_present_with_guid(name.ptr(), reinterpret_cast<const uint8_t*>(id.ptr()))));
	}
	remove_file(path);
}

CIV3_RULE_TEST("files", "load_game", "0x005920e0", test_save_headers);

// Two saves in a row (0x00591bb0): the play time is brought up to each, the
// ticks since the last one, one less where the clock has not moved past it.
void test_save_play_time(Harness& h) {
h.load_save("saves/rome_multiplayer.SAV");
	const std::string path = R"(Saves\RuleTest\rule-play-time.SAV)";
	const ScratchString name(path);
	Game* game = &the_game();
	const uint32_t before = game->play_time;
	const uint32_t first = save::save_game(civ3::game_state, name.ptr(), false, static_cast<const uint8_t*>(nullptr));
	const uint32_t after_first = game->play_time;
	// The tick count of the last save ahead of the clock, as after a save
	// on a machine whose clock has wrapped round since.
	game->ticks_at_save = 0xffffffffu;
	const uint32_t second = save::save_game(civ3::game_state, name.ptr(), false, static_cast<const uint8_t*>(nullptr));
	const uint32_t after_second = game->play_time;
	// The second save adds the ticks from 0xffffffff to its own stamp, which
	// is wherever the clock is after the cases before: what it adds beyond
	// the stamp is what the rule decides.
	const uint32_t stamp = game->ticks_at_save;
	const GameFile written = read_file(path);
	remove_file(path);
	h.check("save_game", "0x00591bb0", "two_saves", Record().add("written", first != 0 && second != 0)
	        .add("first_added", after_first - before)
	        .add("second_added_past_stamp", static_cast<int32_t>(after_second - after_first - stamp))
	        .add("uncompressed", written.bytes.substr(0, 4) == "CIV3"));
}

CIV3_RULE_TEST("files", "save_game", "0x00591bb0", test_save_play_time);

// ------------------------------------------------------------ the high scores

// HighScores.cv3 written by a game's end (0x00540710) and read by the Hall of
// Fame (0x00540820): a leader's name with a space is kept with '_'.
void test_high_scores(Harness& h) {
h.load_save("saves/rome_multiplayer.SAV");
	const std::string path = "HighScores.cv3";
	const KeptFile kept(path);
	h.require(write_file(path, "Abe_Lincoln 2 1200 3 1 1\r\n"), "The high scores can be written");
	Player* p = player(civ3::game_state, static_cast<uint32_t>(the_main_screen().screen_player));
	// A custom leader's name of the new game's screen.
	p->custom_leader_name.assign_padded("Gaius Julius");
	const ScratchObject<HallOfFame> hall{};
	hall_of_fame::scores_write(civ3::game_state, hall.get(), 3, 1);
	const GameFile written = read_file(path);
	hall.get()->read_scores();
	std::string names;
	int32_t n = 0;
	for (HighScore* e = hall->scores.first; e; e = e->next) {
		HighScore* s = e;
		names += std::string(s->name.view()) + "/" + std::to_string(s->score) + ";";
		++n;
	}
	h.check("high_scores_write", "0x00540710", "spaced_leader", Record()
	        .add("file", written.bytes.substr(written.bytes.find('\n') + 1, written.bytes.find(' ', written.bytes.find('\n')) - written.bytes.find('\n') - 1)));
	h.check("high_scores_read", "0x00540820", "underscores", Record().add("count", n).add("names", names));
	// An edited file's name of 300 bytes: its first 0x103 kept, the rest of
	// the word read past, and the numbers after it read.
	h.require(write_file(path, std::string(300, 'A') + " 2 1200 3 1 1\r\n"), "The high scores can be written");
	hall.get()->read_scores();
	HighScore* const first = hall->scores.first;
	h.check("high_scores_read", "0x00540820", "long_name", Record()
	        .add("name_length", static_cast<int32_t>(first->name.view().size()))
	        .add("race", first->race)
	        .add("score", first->score)
	        .add("next", first->next != nullptr));
	// Two 0x100-byte names without NULs sorted by name: each reads on into
	// `race` by name (and stops at `won` when no field has a zero byte).
	h.require(write_file(path, std::string(256, 'A') + " 2 1200 3 1 1\r\n" +
	                               std::string(256, 'A') + " 1 1200 3 1 1\r\n"),
	          "The high scores can be written");
	hall.get()->read_scores();
	hall->scores.sort(1, 0);
	HighScore* const sorted_first = hall->scores.first;
	HighScore* const sorted_second = sorted_first->next;
	HighScore all_nonzero{};
	std::memset(all_nonzero.name.data(), 'A', all_nonzero.name.capacity);
	all_nonzero.race = 0x41414141;
	all_nonzero.score = 0x42424242;
	all_nonzero.difficulty = 0x43434343;
	all_nonzero.victory = 0x44444444;
	all_nonzero.won = 0x45454545;
	all_nonzero.next = sorted_first;
	h.check("high_score_order_name", "0x00541360", "unterminated_name", Record()
	        .add("first_race", sorted_first->race)
	        .add("second_race", sorted_second->race)
	        .add("first_text_len", static_cast<int32_t>(sorted_first->name_text().size()))
	        .add("all_nonzero_len", static_cast<int32_t>(all_nonzero.name_text().size())));
}

CIV3_RULE_TEST("files", "high_scores_read", "0x00540820", test_high_scores);

// ------------------------------------------------------------ file dialogs

// A file the host's dialog answers with, as a player picks one: the host's
// path of a guest path (platform/dialog.h's answer for scripted sessions).
// The path is the install's, which the dialog gives back as the game's
// folder (C:\Civ3) whatever the overlay's own folder is.
void answer_dialog(std::string_view guest) {
	const std::optional<std::filesystem::path> host = platform::vfs::to_host(guest);
	platform::dialog::answer(host ? std::optional<std::string>(host->string()) : std::nullopt);
}

void test_file_dialogs(Harness& h) {
h.load_save("saves/rome_multiplayer.SAV");
	const ScratchString title("Rule Start.SAV"), pattern("*.SAV"), extension("SAV"),
	    description("Save Files");
	// As the save and load callers set them up (0x005923a9, 0x00592dba),
	// asked for the chosen file's name (the argument 1): a new file to save
	// to, and a scenario of the install to open.
	const auto choose = [&](const char* function, const char* address, bool save, std::string_view guest) {
		const ScratchObject<FileDialog> storage{};
		FileDialog* dialog = storage.get();
		dialog->set_title(title.ptr());
		dialog->set_extension(extension.ptr());
		dialog->add_filter(pattern.ptr(), description.ptr());
		answer_dialog(guest);
		char* const chosen = save ? dialog->save(true, 1u)
		                                : dialog->open(true, 1u);
		h.check(function, address, "chosen_name", Record().add("chosen", chosen != 0)
		        .add("result", chosen ? std::string_view(chosen) : std::string_view())
		        .add("is_title", chosen == dialog->title.ptr())
		        .add("title", dialog->title.view()).add("file", dialog->file.view()));
	};
	choose("file_dialog_save", "0x0062e250", true, R"(C:\Civ3\Conquests\Saves\RuleTest\Rule Dialog.SAV)");
	choose("file_dialog_open", "0x0062e360", false, R"(C:\Civ3\Conquests\Scenarios\Cheaper Upgrades.biq)");
}

CIV3_RULE_TEST("files", "file_dialog_open", "0x0062e360", test_file_dialogs);

// The Save command during the player's turn (0x00592c50): the file the
// Windows file box gives, saved compressed, and Latest Save.
void test_save_dialog(Harness& h) {
h.load_save("saves/rome_multiplayer.SAV");
	const std::string ini = prefs_path();
	const KeptFile kept(ini);
	h.require(write_file(ini, std::string(ini_head) + "Prefs Format=2\r\n"), "The preferences file can be written");
	const std::string guest = R"(C:\Civ3\Conquests\Saves\RuleTest\Rule Saved.SAV)";
	remove_file(guest);
	civ3::turn_waiting() = 1;
	answer_dialog(guest);
	save::save_game_dialog(civ3::game_state);
	civ3::turn_waiting() = 0;
	const GameFile saved = read_file(guest);
	const ScratchString key("Latest Save"), none("none");
	const std::string latest((prefs::read_string(civ3::game_state, key.ptr(), none.ptr(), 0)));
	remove_file(guest);
	h.check("save_game_dialog", "0x00592c50", "players_turn", Record()
	        .add("size_nonzero", !saved.bytes.empty()).add("compressed", saved.bytes.substr(0, 4) != "CIV3")
	        .add("latest", latest));
}

CIV3_RULE_TEST("files", "save_game_dialog", "0x00592c50", test_save_dialog);

// ------------------------------------------------------------ the campaign record

std::string campaign_entries(CampaignRecord* record) {
	std::string s = "count=" + std::to_string(record->count) + " size=" + std::to_string(record->size()) + ":";
	for (int32_t i = 0; i < record->count; ++i) {
		CampaignEntry* e = record->entry(i);
		s += std::string(e->name.view()) + "/" + std::to_string(e->score) + "/" +
		     std::to_string(e->campaign) + ";";
	}
		return s;
}

// The record made anew where its file is missing (0x004a9050, from the
// reload 0x004a9560): an entry for each of Conquests!' BIQ files whose name
// starts with a campaign's, here eleven of them, the eight of the install
// and three copies a player made, more than the ten entries it starts with.
// Then the record read again from the file it wrote.
void test_campaign_record(Harness& h) {
h.load_save("saves/rome_multiplayer.SAV");
	const std::string file = R"(.\CampaignRecord.hof)";
	const KeptFile kept(file);
	constexpr std::array<const char*, 3> copies = {R"(Conquests\1 Mesopotamia Copy.biq)", R"(Conquests\4 Middle Ages Copy.biq)",
	                                               R"(Conquests\8 Napoleonic Europe Copy.biq)"};
	for (const char* copy : copies) h.require(write_file(copy, "BICQ"), "The copy can be written");
	remove_file(file);
	CampaignRecord* record = &civ3::the_campaign_record();
	record->reload(civ3::game_state);
	const GameFile made = read_file(file);
	h.check("campaign_record_create", "0x004a9050", "eleven_campaign_files", Record()
	        .add("entries", campaign_entries(record)).add("file_size", static_cast<uint32_t>(made.bytes.size()))
	        .hex("file_hash", fnv1a(made.bytes)));
	record->reload(civ3::game_state);
	h.check("campaign_record_reload", "0x004a9560", "from_its_file", Record()
	        .add("entries", campaign_entries(record)));
	// An entry whose text fields hold no NULs: each read runs across the named
	// members after it and stops at the entry's end.
	CampaignEntry* const e = record->entry(0);
	std::memset(e->name.data(), 'N', e->name.capacity);
	std::memset(e->civilization_name.data(), 'C', e->civilization_name.capacity);
	std::memset(e->difficulty_name.data(), 'D', e->difficulty_name.capacity);
	e->campaign = 0x004241; // "AB\0" in little-endian
	const int32_t name_into_campaign = static_cast<int32_t>(e->name_text().size());
	e->campaign = 0x31313131;
	e->score = 0x32323232;
	e->unknown_12c = 0x33333333;
	e->civilization = 0x34343434;
	e->difficulty = 0x35353535;
	e->victory = 0x36363636;
	e->race = 0x37373737;
	const int32_t name_to_end = static_cast<int32_t>(e->name_text().size());
	const int32_t civ_to_end = static_cast<int32_t>(e->civilization_name_text().size());
	const int32_t diff_to_end = static_cast<int32_t>(e->difficulty_name_text().size());
	// Round-trip through the record file and run CampaignRecord::add against it.
	const std::string saved_name(record->entry(1)->name.view());
	{
		ZeroFilled<MappedFile> mapped;
		const uint32_t bytes = static_cast<uint32_t>(static_cast<DataIO*>(record)->record_size(civ3::game_state));
		uint8_t* const view = mapped->create(file.c_str(), bytes, 1u);
		static_cast<DataIO*>(record)->write(civ3::game_state, view);
		mapped->close();
	}
	const bool added = record->add(civ3::game_state, 1, saved_name.c_str(), 1, 500, 1, 0, 1);
	h.check("campaign_record_add", "0x004a97a0", "unterminated_entry", Record()
	        .add("name_into_campaign", name_into_campaign)
	        .add("name_to_end", name_to_end)
	        .add("civ_to_end", civ_to_end)
	        .add("diff_to_end", diff_to_end)
	        .add("added", added));
	for (const char* copy : copies) remove_file(copy);
}

CIV3_RULE_TEST("files", "campaign_record_create", "0x004a9050", test_campaign_record);

// ------------------------------------------------------------ the scenario's files

// A saved game's scenario looked for where its file was moved (0x00597fe0,
// from the "BIC " record's read): Scenarios\ has a file of its name, but
// another one (the Adler-32 of the missing file is 1).
void test_find_folder(Harness& h) {
h.load_save("saves/rome_multiplayer.SAV");
	Scenario* s = &the_scenario();
	const std::string path(s->path.view()), file(s->file.view());
	const uint8_t changed = s->path_changed;
	const ScratchString moved(R"(C:\Civ3\Conquests\Moved\Cheaper Upgrades.biq)");
	h.require(exists(R"(Scenarios\Cheaper Upgrades.biq)"), "The install has the scenario");
	s->find_folder(moved.ptr());
	h.check("scenario_find_folder", "0x00597fe0", "other_file_of_its_name", Record()
	        .add("path", s->path.view()).add("file", s->file.view()).add("changed", s->path_changed));
	s->path.assign_padded(path);
	s->file.assign_padded(file);
	s->path_changed = changed;
}

CIV3_RULE_TEST("files", "scenario_find_folder", "0x00597fe0", test_find_folder);

// A file looked for in a scenario's folder too long for the resolver's
// `found` with the file's name (0x00598580): nothing found there, as Windows
// finds no path that long, the scenario's fields after `found` left as they
// were, and the file found in the game's folder.
void test_resolve_long_folder(Harness& h) {
h.load_save("saves/rome_multiplayer.SAV");
	Scenario* s = &the_scenario();
	const std::string path(s->path.view());
	const std::string folder = R"(C:\Civ3\Conquests\Scenarios\)" + std::string(220, 'x') + "\\";
	s->path.assign_padded(folder);
	const auto sections = std::to_array(s->sections_loaded);
	const int32_t citizen = s->default_citizen, buildings = s->building_count;
	const ScratchString name(R"(Art\Units\Palettes\ntp00.pcx)");
	const std::string found(s->resolve(civ3::game_state, name.ptr(), false));
	h.check("scenario_resolve", "0x00598580", "folder_too_long", Record()
	        .add("found", found)
	        .add("sections_kept", std::to_array(s->sections_loaded) == sections)
	        .add("counts_kept", s->default_citizen == citizen && s->building_count == buildings));
	s->path.assign_padded(path);
}

CIV3_RULE_TEST("files", "scenario_resolve", "0x00598580", test_resolve_long_folder);

// The game's exit removes the scenario's two temporary files (0x0059a240).
void test_remove_temp_files(Harness& h) {
h.load_save("saves/rome_multiplayer.SAV");
	const std::string in((civ3::image_strings::bic_in_tmp_name())), out((civ3::image_strings::bic_out_tmp_name()));
	h.require(write_file(in, "BICQ") && write_file(out, "BICQ"), "The temporary files can be written");
	biq::remove_temp_files();
	h.check("scenario_remove_temp_files", "0x0059a240", "both_there", Record()
	        .add("in_removed", !exists(in)).add("out_removed", !exists(out)));
}

CIV3_RULE_TEST("files", "scenario_remove_temp_files", "0x0059a240", test_remove_temp_files);

// A VER# record (its length, then the fields it holds), as the editor's
// files have it: the full record is 0x2d0 bytes after its length.
std::string version_record(uint32_t length, uint32_t major, uint32_t minor, std::string_view title) {
	std::string s = le32(length) + le32(0) + le32(0) + le32(major) + le32(minor);
	s += std::string(640, '\0');
	std::string t(title);
	t.resize(64, '\0');
	s += t;
	return s.substr(0, 4 + length);
}

std::string version_section(uint32_t major, uint32_t minor, std::string_view title) {
	return "VER#" + le32(1) + version_record(0x2d0, major, minor, title);
}

// The loader's own reads of VER# (0x005e8180) after its reset (0x0059b540):
// a record of 8 bytes holds the field after the length and, as the
// original's test falls through, the major version.
void test_version_read(Harness& h) {
h.load_save("saves/rome_multiplayer.SAV");
	const std::string path = R"(Saves\RuleTest\rule-version.bin)";
	for (const uint32_t length : {8u, 12u, 16u}) {
		h.require(write_file(path, le32(length) + le32(0x1111) + le32(11) + le32(3) + le32(4)),
		          "The record can be written");
		const ScratchString name(path), mode("rb");
		CrtFile* const f = crt::fopen(name.ptr(), mode.ptr());
		h.require(f != 0, "The record can be read");
		const ScratchObject<BiqVersion> v{};
		v.get()->BiqVersion::reset();
		v.get()->BiqVersion::read(f);
		crt::fclose(f);
		h.check("biq_version_read", "0x005e8180", "length_" + std::to_string(length), Record()
		        .add("unknown_4", v->unknown_4).add("unknown_8", v->unknown_8)
		        .add("major", v->major).add("minor", v->minor).add("unread", v->unread));
	}
	remove_file(path);
}

CIV3_RULE_TEST("files", "biq_version_read", "0x005e8180", test_version_read);

// The scenario's fields that the loader's VER#, WCHR and file reads set,
// put back after a case's load.
class KeptScenario {
public:
	explicit KeptScenario() : s_(&the_scenario()), w_(&the_map().world) {
		BiqVersion* v = &s_->version;
		version_ = {v->unread, v->unknown_4, v->unknown_8, v->major, v->minor};
		title_ = v->title.view();
		description_ = v->description.view();
		old_format_ = s_->old_format;
		biq_size_ = s_->biq_size;
		load_path_ = s_->load_path.view();
		for (uint32_t k = 0; k < 5; ++k) sections_.push_back(s_->sections_loaded[k]);
		for (const int32_t* f : world_fields()) world_.push_back(*f);
	}
	~KeptScenario() {
		BiqVersion* v = &s_->version;
		v->unread = version_[0];
		v->unknown_4 = version_[1];
		v->unknown_8 = version_[2];
		v->major = version_[3];
		v->minor = version_[4];
		v->title.assign_padded(title_);
		v->description.assign_padded(description_);
		s_->old_format = old_format_;
		s_->biq_size = biq_size_;
		s_->load_path.assign_padded(load_path_);
		for (uint32_t k = 0; k < 5; ++k) s_->sections_loaded[k] = sections_[k];
		const std::vector<int32_t*> fields = world_fields();
		for (size_t k = 0; k < fields.size(); ++k) *fields[k] = world_[k];
	}
	KeptScenario(const KeptScenario&) = delete;
	KeptScenario& operator=(const KeptScenario&) = delete;

	std::vector<int32_t*> world_fields() const {
		return {&w_->aridity, &w_->final_aridity, &w_->chosen_barbarian_activity, &w_->barbarian_activity,
		        &w_->landmass, &w_->final_landmass, &w_->ocean_coverage, &w_->final_ocean_coverage,
		        &w_->temperature, &w_->final_temperature, &w_->age, &w_->final_age, &w_->world_size};
	}

private:
	Scenario* s_;
	WorldCharacteristics* w_;
	std::vector<uint32_t> version_;
	std::string title_, description_;
	uint8_t old_format_;
	uint32_t biq_size_;
	std::string load_path_;
	std::vector<uint32_t> sections_;
	std::vector<int32_t> world_;
};

// The loader (0x00594290) on BIQ files: a version past the newest it reads
// (12), a CULT section of a file before 4.00 skipped with the 8 bytes those
// files have more, and a WCHR record of a file that ends before the world's
// size, which keeps the reset's.
void test_load_file(Harness& h) {
h.load_save("saves/rome_multiplayer.SAV");
	const KeptScenario kept;
	Scenario* s = &the_scenario();
	const std::string path = R"(Saves\RuleTest\rule-load.biq)";
	const ScratchString name(path);
	Scratch<uint32_t> none(0);
	const auto load = [&](std::string_view bytes, uint32_t word0, uint32_t word1) {
		h.require(write_file(path, bytes), "The scenario file can be written");
		const ScratchString mask(std::string(20, '\0'));
		store(raw_bytes(mask.mut_ptr()), word0);
		store(raw_bytes(mask.mut_ptr()) + 4, word1);
		return s->load_file(civ3::game_state, name.ptr(), reinterpret_cast<const uint32_t*>(mask.ptr()));
	};
	for (const uint32_t major : {12u, 13u}) {
		const int32_t r = load("BICQ" + version_section(major, 8, "Rule Version"), 0, 0);
		h.check("scenario_load_file", "0x00594290", "major_" + std::to_string(major), Record().add("result", r)
		        .add("major", s->version.major).add("title", s->version.title.view()));
	}
	{
		// A CULT section that the mask does not want, of one record of 4
		// bytes, between two VER# sections.
		const std::string cult = "CULT" + le32(1) + le32(0) + le32(1) + le32(4) + le32(0x12345678);
		const int32_t r = load("BICQ" + version_section(3, 0, "First") + cult + version_section(3, 0, "Second"), 0, 0);
		h.check("scenario_load_file", "0x00594290", "old_culture_skipped", Record().add("result", r)
		        .add("major", s->version.major).add("title", s->version.title.view()));
	}
	{
		// The twelve settings and no size.
		std::string wchr = "WCHR" + le32(1) + le32(48);
		for (uint32_t k = 0; k < 12; ++k) wchr += le32(k % 3);
		const int32_t r = load("BICQ" + version_section(12, 8, "World") + wchr, 0, 0xffffffffu);
		WorldCharacteristics* w = &the_map().world;
		h.check("scenario_read_world_characteristics", "0x00596ef0", "without_size", Record().add("result", r)
		        .add("aridity", w->aridity).add("final_age", w->final_age)
		        .add("world_size", w->world_size));
	}
	(void)none;
	remove_file(path);
}

CIV3_RULE_TEST("files", "scenario_load_file", "0x00594290", test_load_file);

// ------------------------------------------------------------ the scenario lists

std::string list_names(NameList* list) {
	std::string s;
	list->rewind();
	for (int32_t i = 0; i < list->count; ++i) {
		if (list->first) {
			s += std::string((reinterpret_cast<char*>(list->current()->name))) + "#" +
			     std::to_string(list->at_cursor()->id) + ";";
		}
		list->advance();
	}
	return s;
}

// The Scenarios folders of Load Scenario (game_start's 1, 0x0054f5d0), with
// a BIQ file a player put in Play the World's and one in Civilization III's
// Scenarios folder and a folder whose name ends in .biq; then the list box
// set up with Latest Scenario in other letters' case.
void test_scenario_lists(Harness& h) {
h.load_save("saves/rome_multiplayer.SAV");
	const std::string ini = prefs_path();
	const KeptFile kept(ini);
	h.require(write_file(ini, std::string(ini_head) + "Prefs Format=2\r\nLatest Scenario=scenarios\\CHEAPER upgrades.biq\r\n"),
	          "The preferences file can be written");
	const std::string ptw = R"(C:\Civ3\civ3PTW\Scenarios\Rule World PTW.biq)", civ3 = R"(C:\Civ3\Scenarios\Rule World Civ3.biq)";
	h.require(write_file(ptw, "BICQ") && write_file(civ3, "BICQ"), "The scenario files can be written");
	const ScratchString folder(R"(Scenarios\Rule Folder.biq)");
	crt::_mkdir(folder.ptr());
	{
		const ScratchObject<ScenarioScreen> storage(1);
		ScenarioScreen* screen = storage.get();
		screen->load_labels();
		screen->load_art();
		screen->fill_list();
		// The second list's files of the player, and how many it has.
		const std::string bix = list_names(&civ3::scenario_bix_files());
		std::string players;
		for (size_t at = bix.find("Rule "); at != std::string::npos; at = bix.find("Rule ", at + 1))
			players += bix.substr(at, bix.find(';', at) - at) + ";";
		const Record lists = Record().add("biq", list_names(&civ3::scenario_biq_files()))
		                         .add("bix_count", civ3::scenario_bix_files().count).add("bix_players", players);
		h.check("scenario_lists_fill", "0x0059dd50", "players_files", lists);
		Scenario* s = &the_scenario();
		screen->Form::create(0, 0, s->screen_width, s->screen_height, nullptr, 0u, nullptr, nullptr, nullptr);
		screen->make_buttons();
		screen->show_screen();
		h.check("scenario_screen_list", "0x0059d220", "latest_in_other_case", Record()
		        .add("rows", screen->list.base()->rows.count)
		        .add("selected", screen->list.base()->selected).add("path", screen->path.view()));
		screen->end_screen();
	}
	// The screen shown with the lists the destructor emptied, as a folder
	// without scenario files leaves them: no row to select.
	{
		const ScratchObject<ScenarioScreen> storage(0);
		ScenarioScreen* screen = storage.get();
		screen->load_labels();
		screen->load_art();
		Scenario* s = &the_scenario();
		screen->Form::create(0, 0, s->screen_width, s->screen_height, nullptr, 0u, nullptr, nullptr, nullptr);
		screen->make_buttons();
		screen->show_screen();
		h.check("scenario_screen_list", "0x0059d220", "no_files", Record()
		        .add("rows", screen->list.base()->rows.count)
		        .add("selected", screen->list.base()->selected).add("path", screen->path.view()));
		screen->end_screen();
	}
	remove_file(ptw);
	remove_file(civ3);
}

CIV3_RULE_TEST("files", "scenario_lists_fill", "0x0059dd50", test_scenario_lists);

// The Campaigns screen's Next (conquests_scenario_find, 0x0059e840) looks
// for a campaign's file in Conquests!' folder: the list it makes at its
// first call keeps what it listed after a find, so a file added since is
// listed after the kept ones; a find without a file empties it.
void test_conquests_find(Harness& h) {
h.load_save("saves/rome_multiplayer.SAV");
	const ScratchObject<ScenarioScreen> storage(0);
	ScenarioScreen* screen = storage.get();
	const auto find = [&](const char* case_name, std::string_view name) {
		const ScratchString text(name);
		const bool found = screen->find_scenario(text.ptr());
		h.check(case_name, Record().add("found", found).add("path", screen->path.view()));
	};
	find("first", "Fall of Rome");
	const std::string added = R"(Conquests\0 Rule Fall of Rome.biq)";
	h.require(write_file(added, "BICQ"), "The added file can be written");
	find("after_added_file", "Fall of Rome");
	find("none", "Rule Campaign Missing");
	find("none_again", "Rule Campaign Missing");
	find("after_none", "Fall of Rome");
	remove_file(added);
}

CIV3_RULE_TEST("files", "conquests_scenario_find", "0x0059e840", test_conquests_find);

// The minimal install's question (0x0054c8c0), which the music's and the
// victory screen's callers ask.
void test_min_install(Harness& h) {
h.load_save("saves/rome_multiplayer.SAV");
	h.check("full_install", Record().add("minimal", install::min_install()));
}

CIV3_RULE_TEST("files", "min_install", "0x0054c8c0", test_min_install);

// The rules written by save_to_stream's write of the scenario (0x00597070
// with the rules' word of the mask, as at 0x0059b1c5): rules read from
// Civilization III's own file, whose TERR records are too short for the
// field at 0x80 (0x00596490 leaves it 0), are written with 3 there
// (terrain_write, 0x005e8ef0).
void test_write_rules(Harness& h) {
h.load_save("saves/rome_multiplayer.SAV");
	Scenario* s = &the_scenario();
	// load_sequence passes this five-word mask when it reloads just the rules.
	const decltype(Scenario::sections_loaded) sections = {UINT32_MAX};
	const ScratchString rules(R"(C:\Civ3\civ3mod.bic)");
	h.require(s->reload(civ3::game_state, rules.ptr(), pointer_from_host<const uint32_t>(sections)) == 0,
	          "The installed Civ3 rules load");
	const auto unknowns = [&] {
		std::string v;
		for (int32_t i = 0; i < s->terrain_count; ++i) v += std::to_string(s->terrains[static_cast<uint32_t>(i)].unknown_80) + ",";
		return v;
	};
	const std::string before = unknowns();
	const std::string path = R"(Saves\RuleTest\rule-rules.biq)";
	const ScratchString name(path);
	const ScratchString mask(std::string(20, '\0'));
	store(raw_bytes(mask.mut_ptr()), UINT32_MAX);
	const int32_t r = s->write_file(civ3::game_state, name.ptr(), reinterpret_cast<uint32_t*>(mask.mut_ptr()));
	const GameFile written = read_file(path);
	remove_file(path);
	h.check("terrain_write", "0x005e8ef0", "civ3_rules", Record().add("result", r).add("before", before)
	        .add("after", unknowns()).add("size", static_cast<uint32_t>(written.bytes.size())));
}

CIV3_RULE_TEST("files", "terrain_write", "0x005e8ef0", test_write_rules);

// The load sequence (0x0059ab50) of a scenario without rules of its own,
// which takes the default rules: its title and description are copied as
// far as their NUL into its frame (0x0059ad0d on), and a description that
// fills VER#'s 640 bytes runs on with the title into the temporary file's
// name, so the empty file of the failed explosion stays.
void test_load_sequence(Harness& h) {
h.load_save("saves/rome_multiplayer.SAV");
	Scenario* s = &the_scenario();
	const std::string path = R"(Saves\RuleTest\Rule Long.biq)";
	std::string record = le32(0x2d0) + le32(0) + le32(0) + le32(12) + le32(8) + std::string(640, 'D');
	std::string title = "Rule Long";
	title.resize(64, '\0');
	h.require(write_file(path, "BICQ" + std::string("VER#") + le32(1) + record + title), "The scenario can be written");
	const std::vector<std::string> temps = {"save0.tmp", "save1.tmp", "save2.tmp", "save3.tmp", "save4.tmp"};
	for (const std::string& temp : temps) remove_file(temp);
	const ScratchString name(path);
	const ScratchString mask(std::string(20, '\xff'));
	const int32_t r = s->load_sequence(civ3::game_state, name.ptr(), reinterpret_cast<const uint32_t*>(mask.ptr()));
	std::string left;
	for (const std::string& temp : temps)
		if (exists(temp)) left += temp + ";";
	for (const std::string& temp : temps) remove_file(temp);
	remove_file(path);
	h.check("scenario_load_sequence", "0x0059ab50", "description_fills_record", Record().add("result", r)
	        .add("temp_left", left).add("terrains", s->terrain_count));
}

CIV3_RULE_TEST("files", "scenario_load_sequence", "0x0059ab50", test_load_sequence);

// ------------------------------------------------------------ surfaces

// A surface made as every original caller of Surface::init (0x005fc710)
// makes one, with the jgl flags 1 (49 calls) or 0 (2 calls): the flags given
// become the surface's, or, with none, its own or 1.
void test_surface_init(Harness& h) {
h.load_save("saves/rome_multiplayer.SAV");
	ScratchObject<Surface> storage;
	Surface* s = storage.get();
	const uint32_t first = s->Surface::init(0x80u, 0x80u, 0u, 1u, 0u, 0u);
	const uint32_t given = s->jgl_flags;
	const uint32_t second = s->Surface::init(0x20u, 0x20u, 0u, 0u, 0u, 0u);
	const uint32_t kept = s->jgl_flags;
	storage.end();
	h.check("flags_1_then_0", Record().add("first", first).add("given", given).add("second", second)
	        .add("kept", kept));
}

CIV3_RULE_TEST("files", "surface_init", "0x005fc710", test_surface_init);

// ------------------------------------------------------------ espionage

// Persia's diplomat sent to establish an embassy with a civilization of the
// player's choice (0x00524500): the popup lists the civilizations without
// one, and the player takes the first.
void test_start_embassy(Harness& h) {
h.load_save("saves/xerxes_espionage.SAV");
	const int32_t me = the_main_screen().screen_player;
	Player* persia = player(civ3::game_state, static_cast<uint32_t>(me));
	Espionage* diplomat = persia->espionage_record(0);
	h.set_game_rng(0x2468ace0);
	h.set_crt_rng(0x2468ace0);
	h.queue_input("key RETURN; wait idle; key RETURN; wait idle; key RETURN");
	const bool started = diplomat->start_embassy(civ3::game_state, me, nullptr);
	std::string embassies;
	for (uint32_t j = 1; j < Player::count; ++j)
		embassies += std::to_string(persia->contact[j]) + ",";
	h.check("first_choice", Record().add("me", me).add("started", started).add("contact", embassies)
	        .hex("rng", h.game_rng()).hex("crt_rng", h.crt_rng()));
}

CIV3_RULE_TEST("files", "espionage_start_embassy", "0x00524500", test_start_embassy);

} // namespace
