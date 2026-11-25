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
// explode leaves the address of
// decompress's streams in its freed work buffer, whose bytes the heap keeps
// (docs/re/heap.md), as in save.cpp, and the loader's locals hold what was
// there before them.
//
// The original's debug output of the loader and the sequence is to the empty
// logger (0x005f9920), which is not called.

#include "civ3/engine/native/snippets.h"
#include "civ3/guest/frame.h"
#include "civ3/game/biq/flavor.h"
#include "civ3/game/scenario_load.h"
#include "civ3/net/multiplayer.h"
#include "civ3/guest/bytes.h"
#include "civ3/game/biq/game_rules.h"
#include "civ3/game/scenario.h"
#include "civ3/source_literals.h"
#include "civ3/guest/override.h"
#include "platform/process.h"
#include "platform/input.h"
#include "civ3/crt/format.h"
#include "civ3/engine/files.h"
#include "civ3/ui/native/error_message.h"
#include "civ3/game/biq/scenario_file.h"

#include "version.h"
#include "civ3/crt/runtime.h"
#include "civ3/game/biq/section_readers.h"
#include "civ3/game/paths.h"
#include "civ3/game/save.h"
#include "civ3/ui/popup.h"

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
#endif


namespace {

namespace biq = civ3::biq;
namespace crt = civ3::crt;
using civ3::Bytes;
using civ3::direct_at;
using civ3::Field;
using civ3::Frame;
using civ3::Local;
using civ3::gaddr;
using civ3::Scenario;
using rc::Cpu;

uint8_t rd8(const Cpu& c, uint32_t a) { return Bytes(c, a).at<uint8_t>(0).get(); }
uint32_t rd32(const Cpu& c, uint32_t a) { return Bytes(c, a).at<uint32_t>(0).get(); }
void wr8(Cpu& c, uint32_t a, uint8_t v) { Bytes(c, a).at<uint8_t>(0) = v; }
std::string text(const Cpu& c, uint32_t a) { return std::string(Bytes(c, a).str()); }

// strcpy's: the bytes and the NUL.
void put(Cpu& c, uint32_t to, std::string_view s) {
	Bytes(c, to).copy(s.data(), s.size());
	wr8(c, to + static_cast<uint32_t>(s.size()), 0);
	RC_AUDIT_WRITE(to, static_cast<uint32_t>(s.size() + 1));
}

// The original's strcpy can run past the buffer into the next one.
void put_below(Cpu& c, uint32_t to, std::string_view s, uint32_t size) {
	put(c, to, s.substr(0, std::min<size_t>(s.size(), size - 1)));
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

void civ3::biq::reset_version(Cpu&, BiqVersion version) {
	version.unread() = 0;
	version.unknown_8() = 0;
	version.major() = 12;
	version.minor() = 8;
	version.description() = "";
	version.title() = "";
}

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

// The locals that fread reads into, where the original's frame has them:
// the magic and each section's tag, and the count and the
// record's length of a section that is skipped. The calls go below them.
constexpr uint32_t tag_at = 0xb0, skip_count_at = 0xa0, skip_length_at = 0x98;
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

	// A section's reader (section_readers.h), where the mask has its bits.
	template <auto Read> void reader(uint32_t word, uint32_t bits) const {
		if (!wanted(word, bits)) return;
		direct_at<Read>(c_, depth, s_, gaddr<civ3::CrtFile>(f_));
		done(word, bits);
	}

	// The tag and count of a section the loader reads itself, `fread(&x, 4,
	// 1, f)` each; the count.
	uint32_t header(Header h) const {
		const Frame frame(c_);
		const Local<uint32_t> tag = frame.local<uint32_t>(h.tag_at);
		const Local<uint32_t> count = frame.local<uint32_t>(h.count_at);
		direct_at<crt::fread>(c_, depth, tag.ptr().as<void>(), 4u, 1u, f_);
		direct_at<crt::fread>(c_, depth, count.ptr().as<void>(), 4u, 1u, f_);
		return count.get();
	}

	// The records of a section, each by its reader (thiscall (file)) into the
	// array that the resize made, the count and the array read again before
	// each, as the original reads them; `each(i)` after each.
	template <auto read, class V, class Each>
	void records(const Field<int32_t>& count, const civ3::Ptr<V>& array, Each each) const {
		for (int32_t i = 0; i < count; ++i) {
			direct_at<read>(c_, depth, array[static_cast<uint32_t>(i)], gaddr<civ3::CrtFile>(f_));
			each(i);
		}
	}

	template <auto read, class V>
	void records(const Field<int32_t>& count, const civ3::Ptr<V>& array) const {
		records<read>(count, array, [](int32_t) {});
	}

	// The error box of a count of EXPR or ERAS other than 4: the popup's
	// parameters (the count expected and the file), then the box of its key.
	void count_error(uint32_t key) const {
		civ3::direct_at<civ3::engine::text_param_int>(c_, depth, 0u, static_cast<int32_t>(expected_count));
		civ3::direct_at<civ3::engine::text_param_string>(c_, depth, 0u, civ3::gaddr<const char>(s_.load_path().addr), -1, -1);
		direct_at<civ3::ui::error_message>(c_, depth, gaddr<const char>(key), 1);
	}

	// OutputDebugStringA of the message of a set-up for an older file.
	void debug_message(uint32_t message) const {
		civ3::platform_at<platform::process::debug_output>(c_, depth, message);
	}

	void dispatch(uint32_t tag, Load& r) const;
	void skip(uint32_t tag) const;
};

void Loader::dispatch(uint32_t tag, Load& r) const {
	const Scenario s = s_;
	switch (tag) {
	case version_tag: {
		header(version_header);
		const civ3::BiqVersion v = s.version();
		direct_at<biq::reset_version>(c_, depth, v);
		direct_at<biq::read_version>(c_, depth, v, f_);
		if (biq::Version(s).unrounded_below(old_format_below)) s.old_format() = 1;
		done(4, 1);
		if (const uint32_t major = v.major(); major < oldest_major || major > newest_major) r = bad_version;
		return;
	}
	case biq::GameSetup::tag: {
		if (!wanted(2, 1)) return;
		header(game_header);
		const biq::GameSetup g = s.game_setup();
		civ3::direct_at<civ3::biq::game_setup::reset>(c_, depth, civ3::biq::GameSetup(c_, g.addr));
		const biq::Version version(s);
		civ3::direct_at<civ3::biq::game_setup::read>(c_, depth, civ3::biq::GameSetup(c_, g.addr), f_,
			version.bits());
		if (version.below(game_rules_below)) {
			debug_message(::source_literals::str_game_12_08.ptr().addr);
			g.rules() |= biq::GameSetup::added_in_12_08;
		}
		done(2, 1);
		return;
	}
	case biq::Leader::tag: return reader<biq::read_leaders>(2, 2);
	case biq::Building::tag: return reader<biq::read_buildings>(0, 1);
	case biq::Difficulty::tag: return reader<biq::read_difficulties>(0, 8);
	case biq::Espionage::tag: return reader<biq::read_espionage>(0, 0x20);
	case biq::Government::tag: return reader<biq::read_governments>(0, 0x100);
	case biq::Rules::tag: return reader<biq::read_rules>(0, 0x200);
	case biq::UnitType::tag: return reader<biq::read_unit_types>(0, 0x400);
	case biq::Civilization::tag: return reader<biq::read_civilizations>(0, 0x800);
	case biq::Terrain::tag: return reader<biq::read_terrains>(0, 0x2000);
	case biq::WorkerJob::tag: return reader<biq::read_worker_jobs>(0, 0x4000);
	case biq::WorldSize::tag: return reader<biq::read_world_sizes>(0, 0x8000);
	case biq::Unit::tag: return reader<biq::read_units>(1, 8);
	case world_map_tag: return reader<biq::read_world_map>(1, 0x10);
	case continents_tag: return reader<biq::read_continents>(1, 0x20);
	case tiles_tag: return reader<biq::read_tiles>(1, 0x40);
	case world_characteristics_tag: return reader<biq::read_world_characteristics>(1, 0x80);
	case flavors_tag:
		// FLAV's reader takes the section after its tag, which the loader reads.
		if (!wanted(0, 0x10000)) return;
		direct_at<crt::fread>(c_, depth, Frame(c_).local<uint32_t>(flavors_tag_at).ptr().as<void>(), 4u, 1u, f_);
		civ3::direct_at<civ3::biq::flavors::read>(c_, depth, civ3::biq::Flavors(c_, s.flavors().get()), f_);
		done(0, 0x10000);
		return;
	case biq::Resource::tag:
		if (!wanted(0, 0x80)) return;
		civ3::direct_at<civ3::biq::resources_resize>(c_, depth, s,
			static_cast<int32_t>(header(resources_header)));
		records<biq::resource::read>(s.resource_count(), s.resources());
		done(0, 0x80);
		return;
	case biq::Tech::tag:
		if (!wanted(0, 0x1000)) return;
		civ3::direct_at<civ3::biq::resize_techs>(c_, depth, s,
			static_cast<int32_t>(header(techs_header)));
		s.dated_tech_count() = 0;
		records<biq::tech::read>(s.tech_count(), s.techs(), [&](int32_t i) {
			if (s.techs()[static_cast<uint32_t>(i)].era() != -1) ++s.dated_tech_count();
		});
		done(0, 0x1000);
		return;
	case biq::Citizen::tag:
		if (!wanted(0, 2)) return;
		civ3::direct_at<civ3::biq::resize_citizens>(c_, depth, s,
			static_cast<int32_t>(header(citizens_header)));
		s.default_citizen() = 0;
		records<biq::citizen::read>(s.citizen_count(), s.citizens(),
		        [&](int32_t i) {
			        if (s.citizens()[static_cast<uint32_t>(i)].is_default()) s.default_citizen() = i;
		        });
		done(0, 2);
		return;
	case biq::Experience::tag: {
		if (!wanted(0, 0x40)) return;
		const uint32_t count = header(experience_header);
		if (count != expected_count) count_error(::source_literals::str_bic_error_expr.ptr().addr);
		civ3::direct_at<civ3::biq::resize_experience>(c_, depth, s,
			static_cast<int32_t>(count));
		for (int32_t i = 0; i < s.experience_count(); ++i)
			direct_at<biq::experience::read>(c_, depth, s.experience()[static_cast<uint32_t>(i)], f_);
		done(0, 0x40);
		return;
	}
	case biq::Era::tag: {
		if (!wanted(0, 0x10)) return;
		const uint32_t count = header(eras_header);
		if (count != expected_count) count_error(::source_literals::str_bic_error_eras.ptr().addr);
		civ3::direct_at<civ3::biq::resize_eras>(c_, depth, s, static_cast<int32_t>(count));
		for (int32_t i = 0; i < s.era_count(); ++i)
			direct_at<biq::era::read>(c_, depth, s.eras()[static_cast<uint32_t>(i)], f_);
		done(0, 0x10);
		return;
	}
	case biq::Culture::tag: {
		if (!wanted(0, 4)) return;
		direct_at<crt::fread>(c_, depth, Frame(c_).local<uint32_t>(cultures_header.tag_at).ptr().as<void>(), 4u, 1u, f_);
		if (biq::Version(s).unrounded_below(cultures_padded_below)) {
			debug_message(::source_literals::str_cult_4_00.ptr().addr);
			direct_at<crt::fseek>(c_, depth, f_, cultures_padding, seek_cur);
		}
		const Local<uint32_t> read_count = Frame(c_).local<uint32_t>(cultures_header.count_at);
		direct_at<crt::fread>(c_, depth, read_count.ptr().as<void>(), 4u, 1u, f_);
		const uint32_t count = read_count.get();
		civ3::direct_at<civ3::biq::resize_cultures>(c_, depth, s,
			static_cast<int32_t>(count));
		s.lowest_culture_ratio() = 0;
		s.lowest_culture_ratio_index() = -1;
		for (int32_t i = 0; i < s.culture_count(); ++i)
			direct_at<biq::culture::read>(c_, depth, s.cultures()[static_cast<uint32_t>(i)], f_);
		direct_at<biq::find_lowest_culture_ratio>(c_, depth, s);
		done(0, 4);
		return;
	}
	case biq::StartLocation::tag:
		if (!wanted(1, 4)) return;
		civ3::direct_at<civ3::biq::resize_start_locations>(c_, depth, s,
			static_cast<int32_t>(header(start_locations_header)));
		records<biq::start_location::read>(s.start_location_count(), s.start_locations());
		done(1, 4);
		return;
	case biq::Colony::tag:
		if (!wanted(1, 2)) return;
		civ3::direct_at<civ3::biq::resize_colonies>(c_, depth, s,
			static_cast<int32_t>(header(colonies_header)));
		records<biq::colony::read>(s.colony_count(), s.colonies());
		done(1, 2);
		return;
	case biq::City::tag:
		if (!wanted(1, 1)) return;
		civ3::direct_at<civ3::biq::resize_cities>(c_, depth, s,
			static_cast<int32_t>(header(cities_header)));
		records<biq::city::read>(s.city_count(), s.cities());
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
	if (tag == biq::Culture::tag && biq::Version(s_).unrounded_below(cultures_padded_below))
		direct_at<crt::fseek>(c_, depth, f_, cultures_padding, seek_cur);
	const Frame frame(c_);
	const Local<int32_t> count = frame.local<int32_t>(skip_count_at);
	const Local<int32_t> length = frame.local<int32_t>(skip_length_at);
	direct_at<crt::fread>(c_, depth, count.ptr().as<void>(), 4u, 1u, f_);
	for (int32_t i = 0; i < count.get(); ++i) {
		direct_at<crt::fread>(c_, depth, length.ptr().as<void>(), 4u, 1u, f_);
		direct_at<crt::fseek>(c_, depth, f_, length.get(), seek_cur);
	}
}

} // namespace

int32_t civ3::biq::load_file(Cpu& c, Scenario s, gaddr<const char> path, gaddr<const uint32_t> mask) {
	s.old_format() = 0;
	lstrcpyn(c, s.load_path().addr, path.addr, max_path);
	const uint32_t f = direct_at<crt::fopen>(c, depth, path, ::civ3::source_literals::str_rb.ptr().addr).addr;
	if (!f) return cannot_open;
	direct_at<crt::fseek>(c, depth, f, 0, seek_end);
	s.biq_size() = static_cast<uint32_t>(direct_at<crt::ftell>(c, depth, f));
	direct_at<crt::fseek>(c, depth, f, 0, seek_set);
	const Local<uint32_t> tag = Frame(c).local<uint32_t>(tag_at);
	Load r = loaded;
	if (s.biq_size() > largest_file) {
		r = too_large;
	} else if (direct_at<crt::fread>(c, depth, tag.ptr().as<void>(), 1u, 4u, f) != 4) {
		r = truncated;
	} else if (const uint32_t magic = tag.get();
	           magic != Scenario::magic_bic && magic != Scenario::magic_bicx && magic != Scenario::magic_bicq) {
		r = bad_magic;
	} else {
		Loader loader(c, s, f, mask.addr);
		do {
			const int32_t start = direct_at<crt::ftell>(c, depth, f);
			if (direct_at<crt::fread>(c, depth, tag.ptr().as<void>(), 1u, 4u, f) != 4) break;
			direct_at<crt::fseek>(c, depth, f, start, seek_set);
			r = loader.section(tag.get(), start);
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
// them: the sum that conquests.mb holds, the mask of the
// default rules' load, and the temporary file; the calls go below them.
constexpr uint32_t expected_sum_at = 0x8f0, default_mask_at = 0x8e8, temp_at = 0x40c;
constexpr uint32_t sequence_depth = 0x8f0;
// Where it calls decompress, the loader and itself from, as the original
// does.
constexpr uint32_t load_at = 0x904;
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
constexpr uint32_t none = 0xffffffff;

// The file the default rules are taken from: the scenario's rules_file, or
// that of its rules_kind (scenario_rules_file_name, 0x0059b650, with its
// argument set).
uint32_t default_rules(const Scenario& s) {
	if (s.rules_file().bytes()[0]) return s.rules_file().addr;
	return s.rules_kind() == 2 ? ::civ3::source_literals::str_civ3f_bix.ptr().addr : ::civ3::source_literals::str_conquests_biq.ptr().addr;
}

// Whether the default rules that the scenario has are those it loaded last
// (0x0059b680).
bool default_rules_loaded(const Scenario& s) {
	return s.loaded() && s.rules_kind() && s.default_rules_kind() == s.rules_kind();
}

// The popup's text of `key`, through its vtable's slot (or with
// popup_form_set_text and `flags`), then the popup shown.
void set_text(Cpu& c, civ3::Popup popup, civ3::gaddr<const char> key, bool by_slot, uint32_t flags = 0) {
	const gaddr<const char> script(civ3::script_path(c).addr);
	if (by_slot)
		popup.set_script_text_at(c, sequence_depth, script, key, -1, 0u, flags, 0u);
	else
		civ3::direct_at<civ3::ui::popup_form_set_text>(c, sequence_depth, popup, script, key, -1, 0, flags, 0);
	civ3::direct_at<civ3::ui::popup_show>(c, sequence_depth, popup, 0, 0);
}

civ3::Popup popup_form(Cpu& c) {
	return civ3::deref(c, civ3::direct_at<civ3::ui::get_popup_form>(c, sequence_depth));
}

CIV3_GLOBAL(conquests_checksum_path, conquests_mb_name, gaddr<const char>);

} // namespace

int32_t civ3::biq::load_sequence(Cpu& c, Scenario s, gaddr<const char> path, gaddr<const uint32_t> mask) {
	constexpr uint32_t depth = sequence_depth;
	const uint32_t old_cursor = civ3::platform_at<platform::input::cursor>(c, depth);
	civ3::platform_at<platform::input::set_cursor>(c, depth, civ3::platform_at<platform::input::load_cursor>(c, depth, 0, idc_wait));
	const auto sections = civ3::Bytes(c, mask).at<uint32_t[mask_words]>(0);
	const auto word = [&](uint32_t k) { return sections[k].get(); };
	for (uint32_t k = 0; k < mask_words; ++k)
		if (word(k)) s.sections_loaded()[k] = 0;
	if (word(2)) {
		civ3::direct_at<civ3::biq::resize_leaders>(c, depth, s, 0);
		s.first_human_player() = -1;
		civ3::direct_at<civ3::biq::game_setup::reset>(c, depth, s.game_setup());
	}
	if (word(1)) {
		civ3::direct_at<civ3::biq::resize_start_locations>(c, depth, s, 0);
		civ3::direct_at<civ3::biq::resize_cities>(c, depth, s, 0);
		civ3::direct_at<civ3::biq::resize_units>(c, depth, s, 0);
		civ3::direct_at<civ3::biq::resize_colonies>(c, depth, s, 0);
	}
	const Frame frame(c);
	const uint32_t path_copy = frame.local<char[max_path]>(path_copy_at).addr;
	put_below(c, path_copy, text(c, path.addr), path_copy_at - locals_end_at);
	// The temporary file as its constructor leaves it, as far as its
	// destructor reads it (save.cpp).
	const TempFile temp = frame.local<TempFile>(temp_at);
	temp.name().bytes()[0] = 0;
	const gaddr<const char> file = direct_at<save::decompress_file>(c, load_at, temp, path, 0u);
	int32_t r = direct_at<load_file>(c, load_at, s, file, mask);
	s.loaded() = r == 0;
	if (r == 0) {
		if (!s.sections_loaded()[0]) {
			if (strcasecmp(Bytes(c, file).str().data(), Bytes(c, default_rules(s)).str().data()) == 0) {
				r = no_default_rules;
				const Popup popup = popup_form(c);
				const bool network = static_cast<uint8_t>(civ3::direct_at<civ3::net::is_multiplayer>(c, depth));
				set_text(c, popup, ::source_literals::str_load_scenario_error_no_default_rules.ptr().addr, false,
				         network ? civ3::Popup::not_now : 0u);
				s.loaded() = 0;
			} else {
				// The game's scenario's title and description, by their
				// addresses, as the original copies them: the scenario it
				// loads.
				const BiqVersion current_version = the_scenario(c).version();
				const Text<sizeof(BiqVersionLayout::title)> title = current_version.title();
				const Text<sizeof(BiqVersionLayout::description)> description = current_version.description();
				const Text<sizeof(BiqVersionLayout::title)> title_copy = frame.local<char[64]>(title_copy_at);
				const Text<sizeof(BiqVersionLayout::description)> description_copy =
					frame.local<char[640]>(description_copy_at);
				put_below(c, title_copy.addr, text(c, title.addr), title_copy_at - locals_end_at);
				put_below(c, description_copy.addr, text(c, description.addr), description_copy_at - locals_end_at);
				if (default_rules_loaded(s) && !s.rules_file().bytes()[0]) {
					r = 0;
				} else {
					s.default_rules_kind() = s.rules_kind();
					const Array<Field<uint32_t>, mask_words> rules_mask =
						frame.local<uint32_t[mask_words]>(default_mask_at);
					rules_mask[0] = none;
					for (uint32_t k = 1; k < mask_words; ++k) rules_mask[k] = 0;
					r = direct_at<load_sequence>(c, load_at, s, default_rules(s), rules_mask.addr);
					s.default_rules_kind() = s.rules_kind();
				}
				s.unknown_331() = 0;
				title.set(text(c, title_copy.addr));
				description.set(text(c, description_copy.addr));
			}
		} else {
			Local<uint32_t> expected = frame.local<uint32_t>(expected_sum_at);
			expected = 0;
			const gaddr<const char> mb_name(conquests_checksum_path(c).get());
			if (const uint32_t mb = direct_at<crt::fopen>(c, depth, mb_name, ::civ3::source_literals::str_rb.ptr().addr).addr) {
				direct_at<crt::fread>(c, depth, expected.ptr().as<void>(), 4u, 1u, mb);
				direct_at<crt::fclose>(c, depth, mb);
			}
			if (direct_at<file_adler32>(c, depth, s, file) != expected.get())
				s.rules_kind() = 0;
			else if (!s.rules_kind())
				s.rules_kind() = 1;
		}
		// The first human player moved to the first place, one place at a
		// time, outside a network game.
		if (s.sections_loaded()[2] && s.leader_count() > 0 && s.first_human_player() > -1 &&
		    !static_cast<uint8_t>(civ3::direct_at<civ3::net::is_multiplayer>(c, depth)) && s.leader_count() != 0 &&
		    s.first_human_player() != 0) {
			for (int32_t i = s.first_human_player(); i > 0; --i)
				(civ3::direct_at<civ3::scenario::swap_players>(c, depth, civ3::Scenario(c, s.addr), i, i - 1), civ3::previous_result(c));
			s.first_human_player() = 0;
		}
	}
	s.rules_file().bytes()[0] = 0;
	civ3::platform_at<platform::input::set_cursor>(c, depth, old_cursor);
	if (r < 0 || (r > 1 && r != bad_version)) {
		set_text(c, popup_form(c), ::source_literals::str_load_scenario_error.ptr().addr, true);
	} else if (r == bad_version) {
		const Popup popup = popup_form(c);
		const Text<0x1000> scratch = temp_str(c);
		scratch.bytes()[0] = 0;
		civ3::crt::format(c, scratch.addr, ::source_literals::str_version_format.ptr().addr,
			static_cast<int32_t>(s.version().major()),
			static_cast<int32_t>(s.version().minor()));
		set_text(c, popup, ::source_literals::str_load_scenario_error_version.ptr().addr, true);
	} else if (Bytes(c, path_copy).str() != Bytes(bic_input_path(c)).str()) {
		// The scenario's name: the file's, without its folder and extension,
		// through the name's buffer, with the C runtime's strncpy, as the
		// path's copy can go on into it.
		const std::string_view copied_path = Bytes(c, path_copy).str();
		const size_t slash = copied_path.rfind('\\'), dot = copied_path.rfind('.');
		const uint32_t base = slash == std::string_view::npos ? 0 : static_cast<uint32_t>(slash + 1);
		if (dot != std::string_view::npos && dot > base) {
			const uint32_t name_copy = frame.local<char[max_path]>(name_copy_at).addr;
			Bytes(c, name_copy).fill(0, max_path);
			direct_at<crt::strncpy_msvc>(c, depth, gaddr<char>(name_copy), gaddr<const char>(path_copy + base),
			                       static_cast<uint32_t>(dot) - base);
			put(c, s.game_setup().scenario_name().addr, text(c, name_copy));
		}
	}
	direct_at<save::temp_file_destruct>(c, depth, temp);
	return r;
}

CIV3_ADAPTER(scenario_load_sequence, civ3::biq::load_sequence);
CIV3_ADAPTER(scenario_load_file, civ3::biq::load_file);
CIV3_ADAPTER(biq_version_reset, civ3::biq::reset_version);
CIV3_ADAPTER(biq_version_read, civ3::biq::read_version);
CIV3_ADAPTER(scenario_file_adler32, civ3::biq::file_adler32);
