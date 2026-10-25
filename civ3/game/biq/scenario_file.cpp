// The scenario file read (civ3/include/civ3/game/biq/scenario_file.h, docs/re/bic.md,
// "The file" and "Loading and writing").
//
// The loader reads the file with the C runtime's streams, a section at a
// time: it notes where the section starts, reads its tag and seeks back, and
// gives it to its reader where the mask has it. The rules' sections of GOOD,
// TECH, CTZN, EXPR, ERAS and CULT, the map's SLOC, CLNY and CITY, and VER#
// and GAME it reads itself, as the original inlines them: the tag, the count,
// the array resized to it, each record by its reader; the others go to their
// section's reader, which reads the tag and count again. Where the stream has
// not moved, as for a section the mask does not have, it skips the section by
// its records' lengths. The section readers are #160's, called through their
// guest ABI.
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
// It calls decompress, the loader and itself from where the original does,
// which differs by the releases' frames: explode leaves the address of
// decompress's streams in its freed work buffer, whose bytes the heap keeps
// (docs/re/heap.md), as in save.cpp, and the loader's locals hold what was
// there before them.
//
// The original's debug output of the loader and the sequence is to the empty
// function (0x00403a40, a release build's logger), which is not called.

#include "civ3/game/biq/scenario_file.h"

#include "version.h"
#include "civ3/crt/runtime.h"
#include "civ3/game/paths.h"
#include "civ3/game/save.h"
#include "civ3/override.h"

#include <algorithm>
#include <cstring>
#include <initializer_list>
#include <string>
#include <string_view>
#ifdef _WIN32
// The UCRT's name for it; it folds ASCII only in the C locale.
#define strcasecmp _stricmp
#else
#include <strings.h>
#endif

CIV3_HAND_WRITTEN(sprintf);
CIV3_HAND_WRITTEN(strncpy);
CIV3_HAND_WRITTEN(is_multiplayer);
CIV3_HAND_WRITTEN(scenario_resize_start_locations);
CIV3_HAND_WRITTEN(scenario_resize_cities);
CIV3_HAND_WRITTEN(scenario_resize_colonies);
CIV3_HAND_WRITTEN(scenario_resize_leaders);
CIV3_HAND_WRITTEN(scenario_resize_units);
CIV3_HAND_WRITTEN(scenario_resize_techs);
CIV3_HAND_WRITTEN(scenario_resize_citizens);
CIV3_HAND_WRITTEN(scenario_resize_experience);
CIV3_HAND_WRITTEN(scenario_resize_eras);
CIV3_HAND_WRITTEN(scenario_resize_cultures);
CIV3_HAND_WRITTEN(resources_resize);
CIV3_HAND_WRITTEN(biq_start_location_read);
CIV3_HAND_WRITTEN(biq_colony_read);
CIV3_HAND_WRITTEN(biq_city_read);
CIV3_HAND_WRITTEN(biq_tech_read);
CIV3_HAND_WRITTEN(biq_citizen_read);
CIV3_HAND_WRITTEN(biq_experience_read);
CIV3_HAND_WRITTEN(biq_era_read);
CIV3_HAND_WRITTEN(biq_culture_read);
CIV3_HAND_WRITTEN(resource_read);
CIV3_HAND_WRITTEN(biq_game_setup_reset);
CIV3_HAND_WRITTEN(biq_game_setup_read);
CIV3_HAND_WRITTEN(scenario_find_lowest_culture_ratio);
CIV3_HAND_WRITTEN(scenario_read_buildings);
CIV3_HAND_WRITTEN(scenario_read_difficulties);
CIV3_HAND_WRITTEN(scenario_read_espionage);
CIV3_HAND_WRITTEN(scenario_read_governments);
CIV3_HAND_WRITTEN(scenario_read_leaders);
CIV3_HAND_WRITTEN(unit_types_read);
CIV3_HAND_WRITTEN(scenario_read_civilizations);
CIV3_HAND_WRITTEN(scenario_read_rules);
CIV3_HAND_WRITTEN(terrains_read);
CIV3_HAND_WRITTEN(scenario_read_worker_jobs);
CIV3_HAND_WRITTEN(scenario_read_units);
CIV3_HAND_WRITTEN(scenario_read_world_sizes);
CIV3_RECOMPILED(scenario_read_continents);
CIV3_RECOMPILED(scenario_read_tiles);
CIV3_RECOMPILED(scenario_read_world_characteristics);
CIV3_RECOMPILED(scenario_read_world_map);
CIV3_RECOMPILED(flavors_read);
CIV3_RECOMPILED(biq_version_reset);
CIV3_RECOMPILED(scenario_swap_players);
CIV3_RECOMPILED(text_param_int);
CIV3_RECOMPILED(text_param_string);
CIV3_RECOMPILED(error_message);
CIV3_RECOMPILED(get_popup_form);
CIV3_RECOMPILED(popup_form_set_text);
CIV3_RECOMPILED(popup_show);

namespace {

namespace biq = civ3::biq;
namespace crt = civ3::crt;
using civ3::direct_at;
using civ3::Field;
using civ3::gaddr;
using civ3::Scenario;
using rc::Cpu;

uint8_t rd8(const Cpu& c, uint32_t a) { return rc::rd8(c.mem, a); }
uint32_t rd32(const Cpu& c, uint32_t a) { return rc::rd32(c.mem, a); }
void wr8(Cpu& c, uint32_t a, uint8_t v) { rc::wr8(c.mem, a, v); }
void wr32(Cpu& c, uint32_t a, uint32_t v) { rc::wr32(c.mem, a, v); }
std::string text(const Cpu& c, uint32_t a) { return civ3::ptr(c, a); }

// strcpy's: the bytes and the NUL.
void put(Cpu& c, uint32_t to, std::string_view s) {
	std::memmove(civ3::ptr(c, to), s.data(), s.size());
	wr8(c, to + static_cast<uint32_t>(s.size()), 0);
	RC_AUDIT_WRITE(to, static_cast<uint32_t>(s.size() + 1));
}

// strcpy's into a buffer of the frame, as far as `end`: the original's
// goes on past it, over its exception registration and its return address.
void put_below(Cpu& c, uint32_t to, std::string_view s, uint32_t end) {
	put(c, to, s.substr(0, std::min<size_t>(s.size(), end - to - 1)));
}

// lstrcpynA's: at most n - 1 bytes, a byte at a time, and a NUL after them.
void lstrcpyn(Cpu& c, uint32_t to, uint32_t from, uint32_t n) {
	uint32_t i = 0;
	for (; i + 1 < n && rd8(c, from + i); ++i) wr8(c, to + i, rd8(c, from + i));
	wr8(c, to + i, 0);
}

constexpr int32_t seek_set = 0, seek_cur = 1, seek_end = 2;
constexpr uint32_t max_path = 0x104;

} // namespace

// ------------------------------------------------------------ VER#

void civ3::biq::read_version(Cpu& c, BiqVersion version, gaddr<CrtFile> file) {
	Field<uint32_t> left = version.unread();
	const auto read = [&](uint32_t field, uint32_t size) {
		left -= direct<crt::fread>(c, field, 1u, size, file);
	};
	direct<crt::fread>(c, left.addr, 4u, 1u, file);
	if (left >= 4) {
		read(version.unknown_4().addr, 4);
		// The original's test of the field after it falls through to the
		// major version's with exactly 4 left.
		if (left > 4) read(version.unknown_8().addr, 4);
		if (left >= 4) {
			read(version.major().addr, 4);
			if (left >= 4) read(version.minor().addr, 4);
		}
	}
	constexpr uint32_t description_size = sizeof(BiqVersionLayout::description),
	                   title_size = sizeof(BiqVersionLayout::title);
	if (left >= description_size) read(version.description().addr, description_size);
	if (left >= title_size) read(version.title().addr, title_size);
	direct<crt::fseek>(c, file, static_cast<int32_t>(left.get()), seek_cur);
}

// ------------------------------------------------------------ the sum

uint32_t civ3::biq::file_adler32(Cpu& c, Scenario, gaddr<const char> path) {
	return paths::file_adler32(c, path, 0);
}

// ------------------------------------------------------------ the loader

namespace {

// The loader's results.
enum Load : int32_t { loaded = 0, truncated = 2, too_large = 3, bad_magic = 4, cannot_open = 6, bad_version = 7 };

// The largest file the loader takes, as ftell gives its size.
constexpr uint32_t largest_file = 0xfffffffd;

// The locals that fread reads into, where the original's frame has them in
// both releases: the magic and each section's tag, and the count and the
// record's length of a section that is skipped; the float of the version
// that GAME's reader gets. The calls go below them.
constexpr uint32_t tag_at = 0xb0, skip_count_at = 0xa0, skip_length_at = 0x98, version_at = 0xac;
constexpr uint32_t depth = 0xb0;

// The tag and count of each section that the loader reads itself, where the
// original's frame has them.
struct Header {
	uint32_t tag_at, count_at;
};
constexpr Header version_header{0x10, 0x34}, game_header{0x24, 0x1c}, resources_header{0x38, 0x84},
                 techs_header{0x14, 0x90}, citizens_header{0x0c, 0x7c}, experience_header{0x04, 0xa4},
                 eras_header{0x30, 0xa8}, cultures_header{0x18, 0x88}, start_locations_header{0x2c, 0x94},
                 colonies_header{0x08, 0x9c}, cities_header{0x20, 0x80};
constexpr uint32_t flavors_tag_at = 0x28;

// The tags that only the loader knows.
constexpr uint32_t version_tag = civ3::fourcc("VER#"), flavors_tag = civ3::fourcc("FLAV"),
                   continents_tag = civ3::fourcc("CONT"), tiles_tag = civ3::fourcc("TILE"),
                   world_characteristics_tag = civ3::fourcc("WCHR"), world_map_tag = civ3::fourcc("WMAP");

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
	Loader(Cpu& c, Scenario s, uint32_t f, uint32_t mask) : c_(c), s_(s), f_(f), mask_(mask) {}

	// The section at the stream's position, whose tag is `tag`: read where
	// the mask has it, or skipped. The result is the loader's, which only
	// VER# changes.
	Load section(uint32_t tag, int32_t start) {
		Load r = loaded;
		dispatch(tag, r);
		if (direct_at<crt::ftell>(c_, depth, f_) == start) skip(tag);
		return r;
	}

private:
	Cpu& c_;
	const Scenario s_;
	const uint32_t f_, mask_;

	bool wanted(uint32_t word, uint32_t bits) const { return rd32(c_, mask_ + 4 * word) & bits; }
	void done(uint32_t word, uint32_t bits) const { s_.sections_loaded()[word] |= bits; }

	// A section reader's (thiscall (file)), where the mask has its bits.
	void reader(uint32_t word, uint32_t bits, rc::HostFn read) const {
		if (!wanted(word, bits)) return;
		civ3::method_at(c_, depth, read, s_.addr, {f_});
		done(word, bits);
	}

	// The tag and count of a section the loader reads itself, `fread(&x, 4,
	// 1, f)` each; the count.
	uint32_t header(Header h) const {
		direct_at<crt::fread>(c_, depth, c_.esp - h.tag_at, 4u, 1u, f_);
		direct_at<crt::fread>(c_, depth, c_.esp - h.count_at, 4u, 1u, f_);
		return rd32(c_, c_.esp - h.count_at);
	}

	// The records of a section, each by its reader (thiscall (file)) into the
	// array that the resize made, the count and the array read again before
	// each, as the original reads them; `each(i)` after each.
	template <class Each>
	void records(const Field<int32_t>& count, uint32_t array, uint32_t size, rc::HostFn read, Each each) const {
		for (int32_t i = 0; i < count; ++i) {
			civ3::method_at(c_, depth, read, rd32(c_, array) + static_cast<uint32_t>(i) * size, {f_});
			each(i);
		}
	}
	void records(const Field<int32_t>& count, uint32_t array, uint32_t size, rc::HostFn read) const {
		records(count, array, size, read, [](int32_t) {});
	}

	// The error box of a count of EXPR or ERAS other than 4: the popup's
	// parameters (the count expected and the file), then the box of its key.
	void count_error(uint32_t key) const {
		civ3::call_at(c_, depth, civ3_text_param_int, {0, expected_count});
		civ3::call_at(c_, depth, civ3_text_param_string, {0, s_.load_path().addr, 0xffffffff, 0xffffffff});
		civ3::call_at(c_, depth, civ3_error_message, {key, 1});
	}

	// OutputDebugStringA of the message of a set-up for an older file.
	void debug_message(uint32_t message) const {
		civ3::import_at(c_, depth, civ3::imports::OutputDebugStringA, {message});
	}

	void dispatch(uint32_t tag, Load& r) const;
	void skip(uint32_t tag) const;
};

void Loader::dispatch(uint32_t tag, Load& r) const {
	namespace globals = civ3::globals;
	const Scenario s = s_;
	uint32_t eax = 0;
	switch (tag) {
	case version_tag: {
		header(version_header);
		const civ3::BiqVersion v = s.version();
		civ3::method_at(c_, depth, civ3_biq_version_reset, v.addr);
		direct_at<biq::read_version>(c_, depth, v, f_);
		if (biq::Version(c_, s).unrounded_below(eax, old_format_below)) s.old_format() = 1;
		done(4, 1);
		if (const uint32_t major = v.major(); major < oldest_major || major > newest_major) r = bad_version;
		return;
	}
	case biq::GameSetup::tag: {
		if (!wanted(2, 1)) return;
		header(game_header);
		const biq::GameSetup g = s.game_setup();
		civ3::method_at(c_, depth, civ3_biq_game_setup_reset, g.addr);
		biq::Version version(c_, s);
		version.store(c_.esp - version_at);
		civ3::method_at(c_, depth, civ3_biq_game_setup_read, g.addr, {f_, version.bits()});
		if (version.below(eax, game_rules_below)) {
			debug_message(globals::str_game_12_08);
			g.rules() |= biq::GameSetup::added_in_12_08;
		}
		done(2, 1);
		return;
	}
	case biq::Leader::tag: return reader(2, 2, civ3_scenario_read_leaders);
	case biq::Building::tag: return reader(0, 1, civ3_scenario_read_buildings);
	case biq::Difficulty::tag: return reader(0, 8, civ3_scenario_read_difficulties);
	case biq::Espionage::tag: return reader(0, 0x20, civ3_scenario_read_espionage);
	case biq::Government::tag: return reader(0, 0x100, civ3_scenario_read_governments);
	case biq::Rules::tag: return reader(0, 0x200, civ3_scenario_read_rules);
	case biq::UnitType::tag: return reader(0, 0x400, civ3_unit_types_read);
	case biq::Civilization::tag: return reader(0, 0x800, civ3_scenario_read_civilizations);
	case biq::Terrain::tag: return reader(0, 0x2000, civ3_terrains_read);
	case biq::WorkerJob::tag: return reader(0, 0x4000, civ3_scenario_read_worker_jobs);
	case biq::WorldSize::tag: return reader(0, 0x8000, civ3_scenario_read_world_sizes);
	case biq::Unit::tag: return reader(1, 8, civ3_scenario_read_units);
	case world_map_tag: return reader(1, 0x10, civ3_scenario_read_world_map);
	case continents_tag: return reader(1, 0x20, civ3_scenario_read_continents);
	case tiles_tag: return reader(1, 0x40, civ3_scenario_read_tiles);
	case world_characteristics_tag: return reader(1, 0x80, civ3_scenario_read_world_characteristics);
	case flavors_tag:
		// FLAV's reader takes the section after its tag, which the loader reads.
		if (!wanted(0, 0x10000)) return;
		direct_at<crt::fread>(c_, depth, c_.esp - flavors_tag_at, 4u, 1u, f_);
		civ3::method_at(c_, depth, civ3_flavors_read, s.flavors(), {f_});
		done(0, 0x10000);
		return;
	case biq::Resource::tag:
		if (!wanted(0, 0x80)) return;
		civ3::method_at(c_, depth, civ3_resources_resize, s.addr, {header(resources_header)});
		records(s.resource_count(), s.resources().addr, civ3::elem_size<biq::Resource>, civ3_resource_read);
		done(0, 0x80);
		return;
	case biq::Tech::tag:
		if (!wanted(0, 0x1000)) return;
		civ3::method_at(c_, depth, civ3_scenario_resize_techs, s.addr, {header(techs_header)});
		s.dated_tech_count() = 0;
		records(s.tech_count(), s.techs().addr, civ3::elem_size<biq::Tech>, civ3_biq_tech_read, [&](int32_t i) {
			if (s.techs()[static_cast<uint32_t>(i)].era() != -1) ++s.dated_tech_count();
		});
		done(0, 0x1000);
		return;
	case biq::Citizen::tag:
		if (!wanted(0, 2)) return;
		civ3::method_at(c_, depth, civ3_scenario_resize_citizens, s.addr, {header(citizens_header)});
		s.default_citizen() = 0;
		records(s.citizen_count(), s.citizens().addr, civ3::elem_size<biq::Citizen>, civ3_biq_citizen_read,
		        [&](int32_t i) {
			        if (s.citizens()[static_cast<uint32_t>(i)].is_default()) s.default_citizen() = i;
		        });
		done(0, 2);
		return;
	case biq::Experience::tag: {
		if (!wanted(0, 0x40)) return;
		const uint32_t count = header(experience_header);
		if (count != expected_count) count_error(globals::str_bic_error_expr);
		civ3::method_at(c_, depth, civ3_scenario_resize_experience, s.addr, {count});
		records(s.experience_count(), s.experience().addr, civ3::elem_size<biq::Experience>,
		        civ3_biq_experience_read);
		done(0, 0x40);
		return;
	}
	case biq::Era::tag: {
		if (!wanted(0, 0x10)) return;
		const uint32_t count = header(eras_header);
		if (count != expected_count) count_error(globals::str_bic_error_eras);
		civ3::method_at(c_, depth, civ3_scenario_resize_eras, s.addr, {count});
		records(s.era_count(), s.eras().addr, civ3::elem_size<biq::Era>, civ3_biq_era_read);
		done(0, 0x10);
		return;
	}
	case biq::Culture::tag: {
		if (!wanted(0, 4)) return;
		direct_at<crt::fread>(c_, depth, c_.esp - cultures_header.tag_at, 4u, 1u, f_);
		if (biq::Version(c_, s).unrounded_below(eax, cultures_padded_below)) {
			debug_message(globals::str_cult_4_00);
			direct_at<crt::fseek>(c_, depth, f_, cultures_padding, seek_cur);
		}
		direct_at<crt::fread>(c_, depth, c_.esp - cultures_header.count_at, 4u, 1u, f_);
		const uint32_t count = rd32(c_, c_.esp - cultures_header.count_at);
		civ3::method_at(c_, depth, civ3_scenario_resize_cultures, s.addr, {count});
		s.lowest_culture_ratio() = 0;
		s.lowest_culture_ratio_index() = -1;
		records(s.culture_count(), s.cultures().addr, civ3::elem_size<biq::Culture>, civ3_biq_culture_read);
		civ3::method_at(c_, depth, civ3_scenario_find_lowest_culture_ratio, s.addr);
		done(0, 4);
		return;
	}
	case biq::StartLocation::tag:
		if (!wanted(1, 4)) return;
		civ3::method_at(c_, depth, civ3_scenario_resize_start_locations, s.addr, {header(start_locations_header)});
		records(s.start_location_count(), s.start_locations().addr, civ3::elem_size<biq::StartLocation>,
		        civ3_biq_start_location_read);
		done(1, 4);
		return;
	case biq::Colony::tag:
		if (!wanted(1, 2)) return;
		civ3::method_at(c_, depth, civ3_scenario_resize_colonies, s.addr, {header(colonies_header)});
		records(s.colony_count(), s.colonies().addr, civ3::elem_size<biq::Colony>, civ3_biq_colony_read);
		done(1, 2);
		return;
	case biq::City::tag:
		if (!wanted(1, 1)) return;
		civ3::method_at(c_, depth, civ3_scenario_resize_cities, s.addr, {header(cities_header)});
		records(s.city_count(), s.cities().addr, civ3::elem_size<biq::City>, civ3_biq_city_read);
		done(1, 1);
		return;
	default: return;
	}
}

// A section skipped from its start: the tag, CULT's 8 bytes more before
// 4.00, the count and each record by its length. A count or a length that
// the file ends inside is what the original's local held before.
void Loader::skip(uint32_t tag) const {
	direct_at<crt::fseek>(c_, depth, f_, 4, seek_cur);
	uint32_t eax = 0;
	if (tag == biq::Culture::tag && biq::Version(c_, s_).unrounded_below(eax, cultures_padded_below))
		direct_at<crt::fseek>(c_, depth, f_, cultures_padding, seek_cur);
	const uint32_t count = c_.esp - skip_count_at, length = c_.esp - skip_length_at;
	direct_at<crt::fread>(c_, depth, count, 4u, 1u, f_);
	for (int32_t i = 0; i < static_cast<int32_t>(rd32(c_, count)); ++i) {
		direct_at<crt::fread>(c_, depth, length, 4u, 1u, f_);
		direct_at<crt::fseek>(c_, depth, f_, static_cast<int32_t>(rd32(c_, length)), seek_cur);
	}
}

} // namespace

int32_t civ3::biq::load_file(Cpu& c, Scenario s, gaddr<const char> path, gaddr<const uint32_t> mask) {
	s.old_format() = 0;
	lstrcpyn(c, s.load_path().addr, path.addr, max_path);
	const uint32_t f = direct_at<crt::fopen>(c, depth, path, globals::str_rb).addr;
	if (!f) return cannot_open;
	direct_at<crt::fseek>(c, depth, f, 0, seek_end);
	s.biq_size() = static_cast<uint32_t>(direct_at<crt::ftell>(c, depth, f));
	direct_at<crt::fseek>(c, depth, f, 0, seek_set);
	const uint32_t tag = c.esp - tag_at;
	Load r = loaded;
	if (s.biq_size() > largest_file) {
		r = too_large;
	} else if (direct_at<crt::fread>(c, depth, tag, 1u, 4u, f) != 4) {
		r = truncated;
	} else if (const uint32_t magic = rd32(c, tag);
	           magic != Scenario::magic_bic && magic != Scenario::magic_bicx && magic != Scenario::magic_bicq) {
		r = bad_magic;
	} else {
		Loader loader(c, s, f, mask.addr);
		do {
			const int32_t start = direct_at<crt::ftell>(c, depth, f);
			if (direct_at<crt::fread>(c, depth, tag, 1u, 4u, f) != 4) break;
			direct_at<crt::fseek>(c, depth, f, start, seek_set);
			r = loader.section(rd32(c, tag), start);
		} while (r == loaded);
	}
	direct_at<crt::fclose>(c, depth, f);
	return r;
}

// ------------------------------------------------------------ the load sequence

namespace {

// The load sequence's results besides the loader's: 5 where a file of the
// default rules has none.
constexpr int32_t no_default_rules = 5;

// Its locals whose addresses go to callees, where the original's frame has
// them in both releases: the sum that conquests.mb holds, the mask of the
// default rules' load, and the temporary file; the calls go below them.
constexpr uint32_t expected_sum_at = 0x8f0, default_mask_at = 0x8e8, temp_at = 0x40c;
constexpr uint32_t sequence_depth = 0x8f0;
// Where it calls decompress, the loader and itself from, as the originals
// do: the releases' frames differ by a dword.
constexpr uint32_t load_at = civ3::off(0x900, 0x904);
// The mask's words.
constexpr uint32_t mask_words = 5;

// The buffers of the copies of the title (0x40 bytes), the path (0x104),
// the scenario's name (0x104) and the description (0x280), one after
// another in the original's frame, below the temporary file; a copy as far
// as its NUL goes on into the next.
constexpr uint32_t title_copy_at = 0x8d4, path_copy_at = 0x894, name_copy_at = 0x790, description_copy_at = 0x68c;
// The end of the original's locals, where its exception registration is.
constexpr uint32_t locals_end_at = 0xc;

// LoadCursorA's IDC_WAIT.
constexpr uint32_t idc_wait = 0x7f02;
// The flags of a message in a network game [guess: a message the other
// players see too], and the popup's slot of its text.
constexpr uint32_t popup_network = 0x4000, popup_text_slot = 0x170;
constexpr uint32_t none = 0xffffffff;

// The file the default rules are taken from: the scenario's rules_file, or
// that of its rules_kind (0x005a9190 with its argument set).
uint32_t default_rules(const Scenario& s) {
	if (s.rules_file().bytes()[0]) return s.rules_file().addr;
	return s.rules_kind() == 2 ? civ3::globals::str_civ3f_bix : civ3::globals::str_conquests_biq;
}

// Whether the default rules that the scenario has are those it loaded last
// (0x005a91c0).
bool default_rules_loaded(const Scenario& s) {
	return s.loaded() && s.rules_kind() && s.default_rules_kind() == s.rules_kind();
}

// The popup's text of `key`, through its vtable's slot (or with
// popup_form_set_text and `flags`), then the popup shown.
void set_text(Cpu& c, uint32_t popup, uint32_t key, bool by_slot, uint32_t flags = 0) {
	const std::initializer_list<uint32_t> args = {civ3::globals::script_path, key, none, 0, flags, 0};
	if (by_slot)
		civ3::virtual_at(c, sequence_depth, popup, popup_text_slot, args);
	else
		civ3::method_at(c, sequence_depth, civ3_popup_form_set_text, popup, args);
	civ3::method_at(c, sequence_depth, civ3_popup_show, popup, {0, 0});
}

uint32_t popup_form(Cpu& c) { return civ3::call_at(c, sequence_depth, civ3_get_popup_form); }

} // namespace

int32_t civ3::biq::load_sequence(Cpu& c, Scenario s, gaddr<const char> path, gaddr<const uint32_t> mask) {
	constexpr uint32_t depth = sequence_depth;
	const uint32_t old_cursor = import_at(c, depth, imports::GetCursor);
	import_at(c, depth, imports::SetCursor, {import_at(c, depth, imports::LoadCursorA, {0, idc_wait})});
	const auto word = [&](uint32_t k) { return rd32(c, mask.addr + 4 * k); };
	for (uint32_t k = 0; k < mask_words; ++k)
		if (word(k)) s.sections_loaded()[k] = 0;
	if (word(2)) {
		method_at(c, depth, civ3_scenario_resize_leaders, s.addr, {0});
		s.first_human_player() = -1;
		method_at(c, depth, civ3_biq_game_setup_reset, s.game_setup().addr);
	}
	if (word(1)) {
		method_at(c, depth, civ3_scenario_resize_start_locations, s.addr, {0});
		method_at(c, depth, civ3_scenario_resize_cities, s.addr, {0});
		method_at(c, depth, civ3_scenario_resize_units, s.addr, {0});
		method_at(c, depth, civ3_scenario_resize_colonies, s.addr, {0});
	}
	const uint32_t path_copy = c.esp - path_copy_at;
	put_below(c, path_copy, text(c, path.addr), c.esp - locals_end_at);
	// The temporary file as its constructor leaves it, as far as its
	// destructor reads it (save.cpp).
	const TempFile temp(c, c.esp - temp_at);
	wr8(c, temp.addr, 0);
	const gaddr<const char> file = direct_at<save::decompress_file>(c, load_at, temp, path, 0u);
	int32_t r = direct_at<load_file>(c, load_at, s, file, mask);
	s.loaded() = r == 0;
	if (r == 0) {
		if (!s.sections_loaded()[0]) {
			if (strcasecmp(ptr(c, file.addr), ptr(c, default_rules(s))) == 0) {
				r = no_default_rules;
				const uint32_t popup = popup_form(c);
				const bool network = static_cast<uint8_t>(call_at(c, depth, civ3_is_multiplayer));
				set_text(c, popup, globals::str_load_scenario_error_no_default_rules, false,
				         network ? popup_network : 0);
				s.loaded() = 0;
			} else {
				// The game's scenario's title and description, by their
				// addresses, as the original copies them: the scenario it
				// loads.
				const Text<sizeof(BiqVersionLayout::title)> title(c.mem, globals::scenario_title);
				const Text<sizeof(BiqVersionLayout::description)> description(c.mem, globals::scenario_description);
				const uint32_t title_copy = c.esp - title_copy_at, description_copy = c.esp - description_copy_at;
				put_below(c, title_copy, text(c, title.addr), c.esp - locals_end_at);
				put_below(c, description_copy, text(c, description.addr), c.esp - locals_end_at);
				if (default_rules_loaded(s) && !s.rules_file().bytes()[0]) {
					r = 0;
				} else {
					s.default_rules_kind() = s.rules_kind();
					const uint32_t rules_mask = c.esp - default_mask_at;
					wr32(c, rules_mask, none);
					for (uint32_t k = 1; k < mask_words; ++k) wr32(c, rules_mask + 4 * k, 0);
					r = direct_at<load_sequence>(c, load_at, s, default_rules(s), rules_mask);
					s.default_rules_kind() = s.rules_kind();
				}
				s.unknown_331() = 0;
				title.set(text(c, title_copy));
				description.set(text(c, description_copy));
			}
		} else {
			const uint32_t expected = c.esp - expected_sum_at;
			wr32(c, expected, 0);
			const gaddr<const char> mb_name = rd32(c, globals::conquests_mb_name);
			if (const uint32_t mb = direct_at<crt::fopen>(c, depth, mb_name, globals::str_rb).addr) {
				direct_at<crt::fread>(c, depth, expected, 4u, 1u, mb);
				direct_at<crt::fclose>(c, depth, mb);
			}
			if (direct_at<file_adler32>(c, depth, s, file) != rd32(c, expected))
				s.rules_kind() = 0;
			else if (!s.rules_kind())
				s.rules_kind() = 1;
		}
		// The first human player moved to the first place, one place at a
		// time, outside a network game.
		if (s.sections_loaded()[2] && s.leader_count() > 0 && s.first_human_player() > -1 &&
		    !static_cast<uint8_t>(call_at(c, depth, civ3_is_multiplayer)) && s.leader_count() != 0 &&
		    s.first_human_player() != 0) {
			for (int32_t i = s.first_human_player(); i > 0; --i)
				method_at(c, depth, civ3_scenario_swap_players, s.addr,
				          {static_cast<uint32_t>(i), static_cast<uint32_t>(i - 1)});
			s.first_human_player() = 0;
		}
	}
	s.rules_file().bytes()[0] = 0;
	import_at(c, depth, imports::SetCursor, {old_cursor});
	if (r < 0 || (r > 1 && r != bad_version)) {
		set_text(c, popup_form(c), globals::str_load_scenario_error, true);
	} else if (r == bad_version) {
		const uint32_t popup = popup_form(c);
		wr8(c, globals::temp_str, 0);
		call_at(c, depth, civ3_sprintf,
		        {globals::temp_str, globals::str_version_format, s.version().major(), s.version().minor()});
		set_text(c, popup, globals::str_load_scenario_error_version, true);
	} else if (std::strcmp(ptr(c, path_copy), ptr(c, rd32(c, globals::bic_in_tmp_name))) != 0) {
		// The scenario's name: the file's, without its folder and extension,
		// through the name's buffer, with the C runtime's strncpy, as the
		// path's copy can go on into it.
		const char* p = ptr(c, path_copy);
		const char *slash = std::strrchr(p, '\\'), *dot = std::strrchr(p, '.');
		const uint32_t base = slash ? path_copy + static_cast<uint32_t>(slash - p) + 1 : path_copy;
		if (dot && path_copy + static_cast<uint32_t>(dot - p) > base) {
			const uint32_t name_copy = c.esp - name_copy_at;
			std::memset(ptr(c, name_copy), 0, max_path);
			RC_AUDIT_WRITE(name_copy, max_path);
			call_at(c, depth, civ3_strncpy, {name_copy, base, path_copy + static_cast<uint32_t>(dot - p) - base});
			put(c, s.game_setup().unknown_name().addr, text(c, name_copy));
		}
	}
	direct_at<save::temp_file_destruct>(c, depth, temp);
	return r;
}

CIV3_ADAPTER(scenario_load_sequence, civ3::biq::load_sequence);
CIV3_ADAPTER(scenario_load_file, civ3::biq::load_file);
CIV3_ADAPTER(biq_version_read, civ3::biq::read_version);
CIV3_ADAPTER(scenario_file_adler32, civ3::biq::file_adler32);
