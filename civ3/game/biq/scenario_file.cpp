// The scenario file read (civ3/include/civ3/game/biq/scenario_file.h).
//
// The loader reads the file with the C runtime's streams, a section at a
// time: it notes where the section starts, reads its tag and seeks back, and
// gives it to its reader where the mask has it. The rules' sections of GOOD,
// TECH, CTZN, EXPR, ERAS and CULT, the map's SLOC, CLNY and CITY, and VER#
// and GAME it reads itself, as the original inlines them: the tag, the count,
// the array resized to it, each record by its reader; the others go to their
// section's reader, which reads the tag and count again. Where the stream has
// not moved, as for a section the mask does not have, it skips the section by
// its records' lengths. The section readers are native
// (section_readers.h), called directly, but FLAV's (civ3/game/biq/flavor.cpp),
// which goes through its adapter.
//
// The tags, counts and lengths that fread reads go to locals of the
// original's frame in guest memory, at their places: a file that ends inside
// a count leaves the bytes that were there before, which the loader then
// takes for the count, and resizes the array to, as the original does. The
// version is computed and compared on the x87 as the original's are
// (version.h), with 12.03 (the old format), 12.08 (GAME's rules bit) and 4.00
// (CULT's 8 bytes more).
//
// The load sequence keeps in guest memory the temporary file that decompress
// writes, the mask of the default rules' load, which goes to its own
// recursion, the sum that conquests.mb holds, and its copies of the title,
// the path, the scenario's name and the description, which the original's
// frame has one after another below the temporary file: a string without a
// NUL in its buffer goes on into the next, so a title of 0x40 bytes or more
// gives the path's copy, and the scenario's name, the bytes after it, and a
// long description the temporary file its name, which is then left behind.
// It calls decompress, the loader and itself from where the original does:
// explode leaves the address of decompress's streams in its freed work
// buffer, whose bytes the heap keeps (as in save.cpp), and the loader's
// locals hold what was there before them.
//
// The original's debug output of the loader and the sequence is to the empty
// logger (0x005f9920), which is not called.

#include <functional>
#include "civ3/engine/snippets.h"
#include "civ3/engine/state.h"
#include "civ3/globals.h"
#include "civ3/game/biq/flavor.h"
#include "civ3/game/scenario_load.h"
#include "civ3/net/multiplayer.h"
#include "civ3/game/biq/game_rules.h"
#include "civ3/game/scenario.h"
#include "civ3/source_literals.h"
#include "civ3/exe_names.h"
#include "platform/process.h"
#include "platform/input.h"
#include "civ3/crt/format.h"
#include "civ3/engine/files.h"
#include "civ3/game/interface.h"
#include "civ3/text.h"
#include "civ3/game/biq/scenario_file.h"

#include "version.h"
#include "civ3/crt/runtime.h"
#include "civ3/game/biq/section_readers.h"
#include "civ3/game/paths.h"
#include "civ3/game/save.h"
#include "civ3/game/state.h"

#include <algorithm>
#include <cstring>
#include <string>
#include <string_view>

namespace {
namespace source_literals {

CIV3_STRING(str_bic_error_eras, "BIC_ERROR_ERAS");
CIV3_STRING(str_bic_error_expr, "BIC_ERROR_EXPR");
CIV3_STRING(str_cult_4_00, "[Scenario::loadCULT()]: Setting up data removed in v4.00\n");
CIV3_STRING(str_game_12_08, "[Scenario::loadGAME()]: Setting up data added in v12.08\n");
CIV3_STRING(str_load_scenario_error, "LOAD_SCENARIO_ERROR");
CIV3_STRING(str_load_scenario_error_no_default_rules, "LOAD_SCENARIO_ERROR_NO_DEFAULT_RULES");
CIV3_STRING(str_load_scenario_error_version, "LOAD_SCENARIO_ERROR_VERSION");
CIV3_STRING(str_version_format, "%d.%02d");

} // namespace source_literals
} // namespace
#ifdef _WIN32
// The UCRT's name for it; it folds ASCII only in the C locale.
#define strcasecmp _stricmp
#else
#include <strings.h>

namespace civ3::image_strings {
namespace {

CIV3_GLOBAL_INIT(conquests_mb_name, conquests_mb_name, const char*, str_conquests_mb_name_text.ptr());

} // namespace
} // namespace civ3::image_strings

#endif

namespace {

namespace biq = civ3::biq;
namespace crt = civ3::crt;
using civ3::Scenario;
uint8_t rd8(const char* a) { return (*reinterpret_cast<const uint8_t*>(a)); }
void wr8(char* a, uint8_t v) { (*reinterpret_cast<uint8_t*>(a)) = v; }
std::string text(const char* a) { return std::string(civ3::cstr::view(a)); }

// strcpy's: the bytes and the NUL.
void put(char* to, std::string_view s) { civ3::cstr::copy(to, s); }

// The original's strcpy can run past the buffer into the next one.
void put_below(char* to, std::string_view s, uint32_t size) {
	put(to, s.substr(0, std::min<size_t>(s.size(), size - 1)));
}

// lstrcpynA's: at most n - 1 bytes, a byte at a time, and a NUL after them.
void lstrcpyn(char* to, const char* from, uint32_t n) {
	uint32_t i = 0;
	for (; i + 1 < n && rd8(from + static_cast<int32_t>(i)); ++i) wr8(to + static_cast<int32_t>(i), rd8(from + static_cast<int32_t>(i)));
	wr8(to + static_cast<int32_t>(i), 0);
}

constexpr int32_t seek_set = 0, seek_cur = 1, seek_end = 2;
constexpr uint32_t max_path = 0x104;

} // namespace

// ------------------------------------------------------------ VER#

void civ3::BiqVersion::reset() {
	BiqVersion* version = this;
	version->unread = 0;
	version->unknown_8 = 0;
	version->major = 12;
	version->minor = 8;
	version->description.assign_padded("");
	version->title.assign_padded("");
}

void civ3::BiqVersion::read(CrtFile* file) {
	BiqVersion* version = this;
	uint32_t& left = version->unread;
	const auto read = [&](void* field, uint32_t size) {
		left -= crt::fread(field, 1u, size, file);
	};
	crt::fread(&left, 4u, 1u, file);
	if (left >= 4) {
		read(&version->unknown_4, 4);
		// The original's test of the field after it falls through to the
		// major version's with exactly 4 left.
		if (left > 4) read(&version->unknown_8, 4);
		if (left >= 4) {
			read(&version->major, 4);
			if (left >= 4) read(&version->minor, 4);
		}
	}
	constexpr uint32_t description_size = sizeof(BiqVersion::description),
	                   title_size = sizeof(BiqVersion::title);
	if (left >= description_size) read(version->description.ptr(), description_size);
	if (left >= title_size) read(version->title.ptr(), title_size);
	crt::fseek(file, static_cast<int32_t>(left), seek_cur);
}

// ------------------------------------------------------------ the sum

uint32_t civ3::Scenario::file_adler32(const char* path) {
	return paths::file_adler32(path);
}

// ------------------------------------------------------------ the loader

namespace {

// The loader's results.
enum Load : int32_t {
	loaded = 0, truncated = 2, too_large = 3, bad_magic = 4, cannot_open = 6, bad_version = 7, bad_map = 8,
};

// The largest file the loader takes, as ftell gives its size.
constexpr uint32_t largest_file = 0xfffffffd;

// The locals that fread reads into, where the original's frame has them:
// the magic and each section's tag, and the count and the
// record's length of a section that is skipped. The calls go below them.

// The tag and count of each section that the loader reads itself, where the
// original's frame has them.
struct Header {
	uint32_t tag_at, count_at;
};
constexpr Header version_header{0x10, 0x34}, game_header{0x24, 0x1c}, resources_header{0x38, 0x84},
                 techs_header{0x14, 0x90}, citizens_header{0x0c, 0x7c}, experience_header{0x04, 0xa4},
                 eras_header{0x30, 0xa8}, start_locations_header{0x2c, 0x94},
                 colonies_header{0x08, 0x9c}, cities_header{0x20, 0x80};

// The tags that only the loader knows.
constexpr uint32_t version_tag = civ3::fourcc("VER#"), flavors_tag = civ3::fourcc("FLAV"),
                   continents_tag = civ3::fourcc("CONT"), tiles_tag = civ3::fourcc("TILE"),
                   world_characteristics_tag = civ3::fourcc("WCHR"), world_map_tag = civ3::fourcc("WMAP");
constexpr uint32_t world_map_bit = 0x10, tiles_bit = 0x40, map_geometry_bits = world_map_bit | tiles_bit;

// The versions that the loader compares the scenario's with.
constexpr float old_format_below = 12.03f, game_rules_below = 12.08f, cultures_padded_below = 4.0f;
// The bytes more that a CULT section of a version before 4.00 has between
// its tag and its count.
constexpr int32_t cultures_padding = 8;
// The major versions the loader takes.
constexpr uint32_t oldest_major = 2, newest_major = 12;
// The count of EXPR and ERAS that the loader expects, and which it only
// shows an error box for otherwise.
constexpr uint32_t expected_count = 4;

class Loader {
public:
	Loader(Scenario* s, civ3::CrtFile* f, const uint32_t* mask) : s_(s), f_(f), mask_(mask) {}

	// The section at the stream's position, whose tag is `tag`: read where
	// the mask has it, or skipped.
	Load section(civ3::GameState& rules_state, uint32_t tag, int32_t start) {
		Load r = loaded;
		dispatch(rules_state, tag, r);
		if (r == loaded && crt::ftell(f_) == start) skip(tag);
		return r;
	}

	bool valid_map(const civ3::Map& map) const {
		if (!map_geometry_read_) return true;
		// When reading a complete map, both dimensions and tiles must come from this file.
		if ((mask_[1] & map_geometry_bits) == map_geometry_bits && map_geometry_read_ != map_geometry_bits)
			return false;
		const uint16_t count = map.tile_count_for_dimensions();
		return count && count == map.tile_count;
	}

private:
		Scenario* s_;
	civ3::CrtFile* const f_;
	const uint32_t* const mask_;
	uint32_t map_geometry_read_ = 0;

	bool wanted(uint32_t word, uint32_t bits) { return (*(mask_ + static_cast<int32_t>(word))) & bits; }
	void done(uint32_t word, uint32_t bits) { s_->sections_loaded[static_cast<int32_t>(word)] |= bits; }

	// A section's reader (section_readers.h), where the mask has its bits.
	template <auto Read, class... Args> void reader(uint32_t word, uint32_t bits, Args&... args) {
		if (!wanted(word, bits)) return;
		(s_->*Read)(args..., f_);
		done(word, bits);
	}

	// The tag and count of a section the loader reads itself, `fread(&x, 4,
	// 1, f)` each; the count.
	uint32_t header(Header ) const {

		uint32_t tag{};
		uint32_t count{};
		crt::fread(&tag, 4u, 1u, f_);
		crt::fread(&count, 4u, 1u, f_);
		return count;
	}

	// The records of a section, each by its reader (thiscall (file)) into the
	// array that the resize made, the count and the array read again before
	// each, as the original reads them; `each(i)` after each.
	template <auto read, class V, class Each>
	void records(int32_t& count, V* const& array, Each each) const {
		for (int32_t i = 0; i < count; ++i) {
			std::invoke(read, &array[i], f_);
			each(i);
		}
	}

	template <auto read, class V>
	void records(int32_t& count, V* const& array) const {
		records<read>(count, array, [](int32_t) {});
	}

	// The error box of a count of EXPR or ERAS other than 4: the popup's
	// parameters (the count expected and the file), then the box of its key.
	void count_error(const char* key) const {
		civ3::engine::text_param_int(0u, static_cast<int32_t>(expected_count));
		civ3::engine::text_param_string(0u, static_cast<const char*>(s_->load_path.ptr()), -1, -1);
		civ3::game::the_interface().error(static_cast<const char*>(key), 1);
	}

	// OutputDebugStringA of the message of a set-up for an older file.
	void debug_message(const char* message) const {
		platform::process::debug_output(civ3::host_text(message));
	}

	void dispatch(civ3::GameState&, uint32_t tag, Load& r);
	void skip(uint32_t tag) const;
};

void Loader::dispatch(civ3::GameState& rules_state, uint32_t tag, Load& r) {
	uint32_t flavors_tag_storage{};
	uint32_t result_storage{};
	Scenario* s = s_;
	switch (tag) {
	case version_tag: {
		header(version_header);
		civ3::BiqVersion* v = &s->version;
		v->BiqVersion::reset();
		v->BiqVersion::read(f_);
		if (biq::Version(s).unrounded_below(old_format_below)) s->old_format = 1;
		done(4, 1);
		if (const uint32_t major = v->major; major < oldest_major || major > newest_major) r = bad_version;
		return;
	}
	case biq::GameSetup::tag: {
		if (!wanted(2, 1)) return;
		header(game_header);
		biq::GameSetup* g = &s->game_setup;
		g->reset();
		const biq::Version version(s);
		g->read(f_, version.bits());
		if (version.below(game_rules_below)) {
			debug_message(::source_literals::str_game_12_08.ptr());
			g->rules |= biq::GameSetup::added_in_12_08;
		}
		done(2, 1);
		return;
	}
	case biq::Leader::tag: return reader<&Scenario::read_leaders>(2, 2);
	case biq::Building::tag: return reader<&Scenario::read_buildings>(0, 1);
	case biq::Difficulty::tag: return reader<&Scenario::read_difficulties>(0, 8);
	case biq::Espionage::tag: return reader<&Scenario::read_espionage>(0, 0x20);
	case biq::Government::tag: return reader<&Scenario::read_governments>(0, 0x100);
	case biq::Rules::tag: return reader<&Scenario::read_rules>(0, 0x200);
	case biq::UnitType::tag: return reader<&Scenario::read_unit_types>(0, 0x400);
	case biq::Civilization::tag: return reader<&Scenario::read_civilizations>(0, 0x800);
	case biq::Terrain::tag: return reader<&Scenario::read_terrains>(0, 0x2000);
	case biq::WorkerJob::tag: return reader<&Scenario::read_worker_jobs>(0, 0x4000, rules_state);
	case biq::WorldSize::tag: return reader<&Scenario::read_world_sizes>(0, 0x8000);
	case biq::Unit::tag: return reader<&Scenario::read_units>(1, 8);
	case world_map_tag:
		if (!wanted(1, world_map_bit)) return;
		s->read_world_map(rules_state, f_);
		map_geometry_read_ |= world_map_bit;
		done(1, world_map_bit);
		return;
	case continents_tag: return reader<&Scenario::read_continents>(1, 0x20, rules_state);
	case tiles_tag:
		if (!wanted(1, tiles_bit)) return;
		if (!s->read_tiles(rules_state, f_, map_geometry_read_ & world_map_bit)) {
			r = bad_map;
			return;
		}
		map_geometry_read_ |= tiles_bit;
		done(1, tiles_bit);
		return;
	case world_characteristics_tag: return reader<&Scenario::read_world_characteristics>(1, 0x80, rules_state);
	case flavors_tag:
		// FLAV's reader takes the section after its tag, which the loader reads.
		if (!wanted(0, 0x10000)) return;
		crt::fread(&flavors_tag_storage, 4u, 1u, f_);
		s->flavors->read(rules_state, f_);
		done(0, 0x10000);
		return;
	case biq::Resource::tag:
		if (!wanted(0, 0x80)) return;
		s->resources_resize(static_cast<int32_t>(header(resources_header)));
		records<&biq::Resource::read>(s->resource_count, s->resources);
		done(0, 0x80);
		return;
	case biq::Tech::tag:
		if (!wanted(0, 0x1000)) return;
		s->resize_techs(static_cast<int32_t>(header(techs_header)));
		s->dated_tech_count = 0;
		records<&biq::Tech::read>(s->tech_count, s->techs, [&](int32_t i) {
			if (s->techs[static_cast<uint32_t>(i)].era != -1) ++s->dated_tech_count;
		});
		done(0, 0x1000);
		return;
	case biq::Citizen::tag:
		if (!wanted(0, 2)) return;
		s->resize_citizens(static_cast<int32_t>(header(citizens_header)));
		s->default_citizen = 0;
		records<&biq::Citizen::read>(s->citizen_count, s->citizens,
		        [&](int32_t i) {
			        if (s->citizens[static_cast<uint32_t>(i)].is_default) s->default_citizen = i;
		        });
		done(0, 2);
		return;
	case biq::Experience::tag: {
		if (!wanted(0, 0x40)) return;
		const uint32_t count = header(experience_header);
		if (count != expected_count) count_error(::source_literals::str_bic_error_expr.ptr());
		s->resize_experience(static_cast<int32_t>(count));
		for (int32_t i = 0; i < s->experience_count; ++i)
			s->experience[static_cast<uint32_t>(i)].read(f_);
		done(0, 0x40);
		return;
	}
	case biq::Era::tag: {
		if (!wanted(0, 0x10)) return;
		const uint32_t count = header(eras_header);
		if (count != expected_count) count_error(::source_literals::str_bic_error_eras.ptr());
		s->resize_eras(static_cast<int32_t>(count));
		for (int32_t i = 0; i < s->era_count; ++i)
			s->eras[static_cast<uint32_t>(i)].read(f_);
		done(0, 0x10);
		return;
	}
	case biq::Culture::tag: {
		if (!wanted(0, 4)) return;
		crt::fread(&result_storage, 4u, 1u, f_);
		if (biq::Version(s).unrounded_below(cultures_padded_below)) {
			debug_message(::source_literals::str_cult_4_00.ptr());
			crt::fseek(f_, cultures_padding, seek_cur);
		}
		uint32_t read_count{};
		crt::fread(&read_count, 4u, 1u, f_);
		const uint32_t count = read_count;
		s->resize_cultures(static_cast<int32_t>(count));
		s->lowest_culture_ratio = 0;
		s->lowest_culture_ratio_index = -1;
		for (int32_t i = 0; i < s->culture_count; ++i)
			s->cultures[static_cast<uint32_t>(i)].read(f_);
		s->find_lowest_culture_ratio();
		done(0, 4);
		return;
	}
	case biq::StartLocation::tag:
		if (!wanted(1, 4)) return;
		s->resize_start_locations(static_cast<int32_t>(header(start_locations_header)));
		records<&biq::StartLocation::read>(s->start_location_count, s->start_locations);
		done(1, 4);
		return;
	case biq::Colony::tag:
		if (!wanted(1, 2)) return;
		s->resize_colonies(static_cast<int32_t>(header(colonies_header)));
		records<&biq::Colony::read>(s->colony_count, s->colonies);
		done(1, 2);
		return;
	case biq::City::tag:
		if (!wanted(1, 1)) return;
		s->resize_cities(static_cast<int32_t>(header(cities_header)));
		records<&biq::City::read>(s->city_count, s->cities);
		done(1, 1);
		return;
	default: return;
	}
}

// A section skipped from its start: the tag, CULT's 8 bytes more before
// 4.00, the count and each record by its length. A count or a length that
// the file ends inside is what the original's local held before.
void Loader::skip(uint32_t tag) const {
	crt::fseek(f_, 4, seek_cur);
	if (tag == biq::Culture::tag && biq::Version(s_).unrounded_below(cultures_padded_below))
		crt::fseek(f_, cultures_padding, seek_cur);

	int32_t count{};
	int32_t length{};
	crt::fread(&count, 4u, 1u, f_);
	for (int32_t i = 0; i < count; ++i) {
		crt::fread(&length, 4u, 1u, f_);
		crt::fseek(f_, length, seek_cur);
	}
}

} // namespace

int32_t civ3::Scenario::load_file(civ3::GameState& rules_state, const char* path, const uint32_t* mask) {
	Scenario* s = this;
	s->old_format = 0;
	lstrcpyn(s->load_path.ptr(), path, max_path);
	civ3::CrtFile* const f = crt::fopen(path, ::civ3::source_literals::str_rb.ptr());
	if (!f) return cannot_open;
	crt::fseek(f, 0, seek_end);
	s->biq_size = static_cast<uint32_t>(crt::ftell(f));
	crt::fseek(f, 0, seek_set);
	uint32_t tag{};
	Load r = Load::loaded;
	if (s->biq_size > largest_file) {
		r = too_large;
	} else if (crt::fread(&tag, 1u, 4u, f) != 4) {
		r = truncated;
	} else if (const uint32_t magic = tag;
	           magic != Scenario::magic_bic && magic != Scenario::magic_bicx && magic != Scenario::magic_bicq) {
		r = bad_magic;
	} else {
		Map& map = rules_state.scenario.map;
		const int32_t previous_width = map.width, previous_height = map.height;
		const uint16_t previous_count = map.tile_count;
		Loader loader(s, f, mask);
		do {
			const int32_t start = crt::ftell(f);
			if (crt::fread(&tag, 1u, 4u, f) != 4) break;
			crt::fseek(f, start, seek_set);
			r = loader.section(rules_state, tag, start);
		} while (r == Load::loaded);
		if (r == bad_map || !loader.valid_map(map)) {
			if (r == loaded) r = bad_map;
			// A rejected load must leave dimensions that fit the tiles still held.
			if (map.tile_count == previous_count) {
				map.width = previous_width;
				map.height = previous_height;
			} else {
				map.free_tiles();
				map.width = map.height = 0;
			}
			s->sections_loaded[1] = 0;
		}
	}
	crt::fclose(f);
	return r;
}

// ------------------------------------------------------------ the load sequence

namespace {

// The load sequence's results besides the loader's: 5 where a file of the
// default rules has none.
constexpr int32_t no_default_rules = 5;

// Its locals whose addresses go to callees, where the original's frame has
// them: the sum that conquests.mb holds, the mask of the
// default rules' load, and the temporary file; the calls go below them.

// Where it calls decompress, the loader and itself from, as the original
// does.
// The mask's words.
constexpr uint32_t mask_words = 5;

// load_sequence (0x0059ad0d) copies through the NUL. A full VER#
// description reaches the temporary file's name, which its destructor
// later uses. A full title similarly reaches the path used for the stem.
// Keep just these adjoining strings in their copy order.
struct ScenarioLoadText {
	civ3::FixedString<sizeof(civ3::BiqVersion::title)> title;
	civ3::FixedString<max_path> path;
	civ3::FixedString<max_path> name;
	civ3::FixedString<sizeof(civ3::BiqVersion::description)> description;
	civ3::TempFile temporary;
};

// The cursor while the scenario loads.
constexpr platform::input::SystemCursor idc_wait = platform::input::SystemCursor::wait;
constexpr uint32_t none = 0xffffffff;

// The file the default rules are taken from: the scenario's rules_file, or
// that of its rules_kind (scenario_rules_file_name, 0x0059b650, with its
// argument set).
const char* default_rules(Scenario* s) {
	if (s->rules_file[0]) return s->rules_file.ptr();
	return s->rules_kind == 2 ? ::civ3::source_literals::str_civ3f_bix.ptr() : ::civ3::source_literals::str_conquests_biq.ptr();
}

// Whether the default rules that the scenario has are those it loaded last
// (0x0059b680).
bool default_rules_loaded(Scenario* s) {
	return s->loaded && s->rules_kind && s->default_rules_kind == s->rules_kind;
}

// The popup's text of `key` with `flags` (its vtable's slot, which
// Popup::form_set_text calls too), then the popup shown.
void set_text(civ3::game::Popup& popup, const char* key, uint32_t flags = 0) {
	popup.text(key, -1, nullptr, flags);
	popup.show();
}

} // namespace

int32_t civ3::Scenario::load_sequence(civ3::GameState& rules_state, const char* path, const uint32_t* mask) {
	Scenario* s = this;
	const platform::input::SystemCursor old_cursor = platform::input::cursor();
	platform::input::set_cursor(idc_wait);
	const auto word = [&](uint32_t k) -> decltype(auto) { return mask[static_cast<int32_t>(k)]; };
	for (uint32_t k = 0; k < mask_words; ++k)
		if (word(k)) s->sections_loaded[k] = 0;
	if (word(2)) {
		s->resize_leaders(0);
		s->first_human_player = -1;
		s->game_setup.reset();
	}
	if (word(1)) {
		s->resize_start_locations(0);
		s->resize_cities(0);
		s->resize_units(0);
		s->resize_colonies(0);
	}

	ScenarioLoadText copies{};
	char* const start = pointer_from_host<char>(&copies);
	char* const path_copy = start + offsetof(ScenarioLoadText, path);
	put_below(path_copy, text(path), sizeof(copies) - offsetof(ScenarioLoadText, path));
	TempFile* temp = &copies.temporary;
	temp->name[0] = 0;
	const char* const file = temp->TempFile::decompress_file(path, nullptr);
	int32_t r = s->load_file(rules_state, file, mask);
	s->loaded = r == 0;
	if (r == 0) {
		if (!s->sections_loaded[0]) {
			if (strcasecmp(civ3::cstr::view(file).data(), civ3::cstr::view((default_rules(s))).data()) == 0) {
				r = no_default_rules;
				civ3::game::Popup popup(civ3::game::PopupKind::shared);
				const bool network = static_cast<uint8_t>(civ3::net::is_multiplayer());
				set_text(popup, ::source_literals::str_load_scenario_error_no_default_rules.ptr(), network ? civ3::game::Popup::not_now : 0u);
				s->loaded = 0;
			} else {
				// The game's scenario's title and description, by their
				// addresses, as the original copies them: the scenario it
				// loads.
				BiqVersion* current_version = &rules_state.scenario.version;
				civ3::FixedString<sizeof(BiqVersion::title)>& title = current_version->title;
				civ3::FixedString<sizeof(BiqVersion::description)>& description = current_version->description;
				char* const description_copy = start + offsetof(ScenarioLoadText, description);
				put_below(start, text(title.ptr()), sizeof(copies));
				put_below(description_copy, text(description.ptr()), sizeof(copies.description) + sizeof(copies.temporary));
				if (default_rules_loaded(s) && !s->rules_file[0]) {
					r = 0;
				} else {
					s->default_rules_kind = s->rules_kind;
					uint32_t rules_mask_storage[mask_words]{};
					const auto rules_mask = rules_mask_storage;
					rules_mask[0] = none;
					for (uint32_t k = 1; k < mask_words; ++k) rules_mask[k] = 0;
					r = s->load_sequence(rules_state, default_rules(s), rules_mask);
					s->default_rules_kind = s->rules_kind;
				}
				s->unknown_331 = 0;
				title.assign_padded(text(start));
				description.assign_padded(text(description_copy));
			}
		} else {
			uint32_t expected{};
			expected = 0;
			const char* const mb_name(civ3::image_strings::conquests_mb_name());
			if (civ3::CrtFile* const mb = crt::fopen(mb_name, ::civ3::source_literals::str_rb.ptr())) {
				crt::fread(&expected, 4u, 1u, mb);
				crt::fclose(mb);
			}
			if (s->file_adler32(file) != expected)
				s->rules_kind = 0;
			else if (!s->rules_kind)
				s->rules_kind = 1;
		}
		// The first human player moved to the first place, one place at a
		// time, outside a network game.
		if (s->sections_loaded[2] && s->leader_count > 0 && s->first_human_player > -1 &&
		    !static_cast<uint8_t>(civ3::net::is_multiplayer()) && s->leader_count != 0 &&
		    s->first_human_player != 0) {
			for (int32_t i = s->first_human_player; i > 0; --i)
				s->swap_players(i, i - 1);
			s->first_human_player = 0;
		}
	}
	s->rules_file[0] = 0;
	platform::input::set_cursor(old_cursor);
	if (r < 0 || (r > 1 && r != bad_version)) {
		civ3::game::Popup popup(civ3::game::PopupKind::shared);
		set_text(popup, ::source_literals::str_load_scenario_error.ptr());
	} else if (r == bad_version) {
		civ3::game::Popup popup(civ3::game::PopupKind::shared);
		civ3::FixedString<0x1000>& scratch = temp_str();
		scratch[0] = 0;
		civ3::crt::format(scratch.ptr(), ::source_literals::str_version_format.ptr(), static_cast<int32_t>(s->version.major), static_cast<int32_t>(s->version.minor));
		set_text(popup, ::source_literals::str_load_scenario_error_version.ptr());
	} else if (civ3::cstr::view(path_copy) != civ3::cstr::view((civ3::image_strings::bic_in_tmp_name()))) {
		// The scenario's name: the file's, without its folder and extension,
		// through the name's buffer, with the C runtime's strncpy, as the
		// path's copy can go on into it.
		const std::string_view copied_path = civ3::cstr::view(path_copy);
		const size_t slash = copied_path.rfind('\\'), dot = copied_path.rfind('.');
		const uint32_t base = slash == std::string_view::npos ? 0 : static_cast<uint32_t>(slash + 1);
		if (dot != std::string_view::npos && dot > base) {
			char* const name_copy = start + offsetof(ScenarioLoadText, name);
			std::memset(name_copy, 0, max_path);
			crt::strncpy_msvc(static_cast<char*>(name_copy), static_cast<const char*>(path_copy + static_cast<int32_t>(base)), static_cast<uint32_t>(dot) - base);
			put(s->game_setup.scenario_name.ptr(), text(name_copy));
		}
	}
	// The temporary file's destructor, the last of the frame's, deletes it.
	return r;
}

