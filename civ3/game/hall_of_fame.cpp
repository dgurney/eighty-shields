// The campaigns' record and the high scores
// (civ3/include/civ3/game/hall_of_fame.h).
//
// The record's file goes through the mapped file (civ3/engine/files.cpp), a
// copy of the file's bytes on the platform's files: create makes it at 1.1
// times the size of the record's records and the record's vtable writes them
// into its view, which the close writes back; a read gives the view to the
// vtable's read. The record's create lists the folder of Conquests!'
// scenarios with the platform's directory search, as the original does with
// FindFirstFileA, whose find data nothing else reads.
// The high scores are a text file of the C runtime's streams, a line of
// "%s %d %d %d %d %d\n" (str_high_score_format) each, written as fprintf
// writes it, which the host's formatting does for a string and integers,
// and read as fscanf reads it (civ3/crt/scan.h), byte by byte through the
// stream as _input does, as the player can edit the file; the read never
// closes its file, as the original does not.
//
// The locals whose addresses go to the callees stay where the originals'
// frames have them (the entries, the mapped files, the text reader, the
// surface, the targets of the read's fields), and the calls go from the
// originals' depths but in the record's create, once its search has found a
// file. What else the frames hold nothing reads: the copies of the file
// names that the create makes before it compares them, and the find data.

#include "civ3/game/image_strings.h"
#include "civ3/engine/native/window_create.h"
#include "civ3/ui/front_end.h"
#include "civ3/engine/native/sprites.h"
#include "civ3/engine/native/startup.h"
#include "civ3/image_strings.h"
#include "civ3/ui/main_screen.h"
#include "civ3/engine/native/surface.h"
#include "civ3/engine/native/dataio.h"
#include "civ3/engine/native/files.h"
#include "civ3/engine/native/text_fields.h"
#include "civ3/engine/native/window_host.h"
#include "civ3/guest/frame.h"
#include "civ3/game/native/hall_of_fame.h"
#include "civ3/game/native/campaign_entries.h"
#include "civ3/ui/controls.h"
#include "civ3/game/source_literals.h"
#include "civ3/guest/override.h"
#include "civ3/guest/view.h"
#include "civ3/game/hall_of_fame.h"

#include "civ3/crt/runtime.h"
#include "civ3/crt/scan.h"
#include "civ3/engine/files.h"
#include "civ3/game/biq/civilization.h"
#include "civ3/game/biq/difficulty.h"
#include "civ3/game/game.h"
#include "civ3/game/paths.h"
#include "civ3/game/player.h"
#include "civ3/game/scenario.h"
#include "platform/file.h"

#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <string>
#include <string_view>

namespace {
namespace source_literals {

CIV3_LITERAL(float_0_6, float, 0x1.3333340000000p-1f);
CIV3_LITERAL(float_0_8, float, 0x1.99999a0000000p-1f);
CIV3_LITERAL(float_1_2, float, 0x1.3333340000000p+0f);
CIV3_LITERAL(float_1_6, float, 0x1.99999a0000000p+0f);
CIV3_LITERAL(float_1_8, float, 0x1.cccccc0000000p+0f);
CIV3_STRING(str_append, "a");
CIV3_STRING(str_campaign_background, "art\\Advisors\\CampRecBG.pcx");
CIV3_STRING(str_campaign_buttons, "art\\interface\\campRec.pcx");
CIV3_STRING(str_campaign_record, "CAMPAIGN_RECORD");
CIV3_STRING(str_cmrc, "CMRC");
CIV3_STRING(str_high_score_format, "%s %d %d %d %d %d\n");
CIV3_LITERAL(str_high_scores, char[16], "HighScores.cv3");
CIV3_STRING(str_read, "r");

} // namespace source_literals
} // namespace

namespace {

namespace crt = civ3::crt;
namespace engine = civ3::engine;
namespace file = platform::file;

using civ3::Bytes;
using civ3::Frame;
using civ3::Local;
using civ3::CampaignEntry;
using civ3::CampaignRecord;
using civ3::gaddr;
using civ3::MappedFile;
using rc::Cpu;

std::string text(const Cpu& c, uint32_t a) { return std::string(Bytes(c, a).str()); }

// strcpy's: the bytes and the NUL.
void put(Cpu& c, uint32_t to, std::string_view s) {
	const Bytes dest(c, to);
	dest.copy(s.data(), s.size());
	dest.at<uint8_t>(static_cast<uint32_t>(s.size())) = 0;
}

gaddr<const char> record_file(const Cpu& c) { return civ3::image_strings::campaign_record_file(c).get(); }

// An entry where the original's frame has one, `at` below the entry: made
// as its constructor makes it, a DataIO with the entry's vtable, "GMRC",
// cleared.
CampaignEntry entry_at(Cpu& c, uint32_t depth, uint32_t at) {
	const CampaignEntry e = civ3::Frame(c).local<CampaignEntry>(at);
	civ3::direct_at<civ3::engine::dataio_construct>(c, depth, civ3::DataIO(c, e.addr));
	e.io().vtable() = CIV3_VTABLE(campaign_entry_vtable).addr;
	e.io().fourcc() =
		civ3::record_code(reinterpret_cast<const uint8_t*>(::civ3::source_literals::str_gmrc.get()), true);
	civ3::direct_at<civ3::game::campaign_entry_clear>(c, depth, civ3::CampaignEntry(c, e.addr));
	return e;
}

// Its destructor, inlined: the entry's vtable again, and the DataIO's.
void entry_destruct(Cpu& c, uint32_t depth, CampaignEntry e) {
	e.io().vtable() = CIV3_VTABLE(campaign_entry_vtable).addr;
	civ3::direct_at<civ3::engine::dataio_destruct>(c, depth, civ3::DataIO(c, e.addr));
}

// The vector made `target` entries long: copies of `fill` added at its end,
// or the entries past `target` erased (vector::resize, inlined). Every fill
// is entry_at's, whose DataIO's last_error the constructor leaves as the
// frame held it, so each entry's is a copy of a frame's that nothing set,
// moved with the entry where the insert grows the vector: nothing reads it
// (shadow_known.cpp's campaign_last_error).
void resize(Cpu& c, uint32_t depth, CampaignRecord record, int32_t target, CampaignEntry fill) {
	const civ3::CampaignEntries entries = record.entries();
	if (record.size() < target) {
		const uint32_t last = record.entries().last().get();
		civ3::direct_at<civ3::game::campaign_entries_insert>(c, depth, entries, last,
		                                                     static_cast<uint32_t>(target - record.size()), fill);
		for (int32_t i = 0; i < record.size(); ++i)
			civ3::dead_stack_copied(c, record.entry(i).io().last_error().addr, 4);
	} else if (record.size() > target) {
		civ3::direct_at<civ3::game::campaign_entries_erase>(c, depth, entries, record.entry(target).addr,
		                                                    entries.last().get());
	}
}

// The record's size in bytes, through its vtable, as the file's: 1.1 times
// it, truncated.
uint32_t file_size(Cpu& c, uint32_t depth, CampaignRecord record) {
	const int32_t size = static_cast<int32_t>(::civ3::DataIO(c, record.addr).record_size_at(c, depth));
	return static_cast<uint32_t>(
		civ3::ftol(static_cast<double>(size) * static_cast<double>(::civ3::source_literals::float_1_1.get())));
}

// The record read from its file through `mapped`, or the file made where it
// cannot be opened.
void read_or_create(Cpu& c, uint32_t depth, CampaignRecord record, MappedFile mapped) {
	const uint32_t view = civ3::direct_at<engine::mapped_file_open>(c, depth, mapped, record_file(c), 1u).addr;
	if (!view) {
		civ3::direct_at<civ3::hall_of_fame::record_create>(c, depth, record);
		return;
	}
	::civ3::DataIO(c, record.addr).read_at(c, depth, view);
	civ3::direct_at<engine::mapped_file_close>(c, depth, mapped);
}

// The file made anew through `mapped` and the record written into it.
void write(Cpu& c, uint32_t depth, CampaignRecord record, MappedFile mapped) {
	civ3::direct_at<engine::mapped_file_construct>(c, depth, mapped);
	const uint32_t size = file_size(c, depth, record);
	const uint32_t view =
		civ3::direct_at<engine::mapped_file_create>(c, depth, mapped, record_file(c), size, 1u).addr;
	::civ3::DataIO(c, record.addr).write_at(c, depth, view);
	civ3::direct_at<engine::mapped_file_close>(c, depth, mapped);
	civ3::direct_at<engine::mapped_file_destruct>(c, depth, mapped);
}

// The campaigns' labels of #CAMPAIGN_RECORD (Labels.txt), 0x104 bytes each:
// the screen's texts, then from the tenth the campaigns' names, which a
// scenario's file name starts with.
constexpr uint32_t label_size = 0x104, label_count = 19, first_campaign = 10, campaigns = 9;
CIV3_GLOBAL(campaign_labels, campaign_labels, char[label_count][label_size]);
CIV3_GLOBAL(campaign_labels_loaded, campaign_labels_loaded, uint8_t);

gaddr<const char> label(const Cpu& c, uint32_t i) { return campaign_labels(c)[i].addr; }

// The score weighed by the difficulty, as the original's switch: twice it,
// 1.8, 1.6, 1.4, 1.2, as it is and 0.8 times it from the hardest down, 0.6
// times it for the first and any other, truncated.
int32_t weighed(Cpu&, uint32_t, int32_t score, int32_t difficulty) {
	const float factors[] = {
		::source_literals::float_0_8.get(), 1.0f, ::source_literals::float_1_2.get(),
		::civ3::source_literals::float_1_4.get(), ::source_literals::float_1_6.get(),
		::source_literals::float_1_8.get(),
	};
	double v = static_cast<double>(score);
	const uint32_t k = static_cast<uint32_t>(difficulty) - 1;
	if (k == 6) v += v;
	else if (k > 6) v *= static_cast<double>(::source_literals::float_0_6.get());
	else if (k != 1) v *= static_cast<double>(factors[k]);
	return civ3::ftol(v);
}

// The difficulty's name, the civilization's noun.
uint32_t difficulty_name(const Cpu& c, int32_t i) {
	return civ3::the_scenario(c).difficulties()[static_cast<uint32_t>(i)].name().addr;
}
uint32_t civilization_noun(Cpu& c, uint32_t depth, int32_t i) {
	const uint32_t civ = civ3::the_scenario(c).civilizations()[static_cast<uint32_t>(i)].addr;
	return ::civ3::biq::Civilization(c, civ).get_noun_at(c, depth).addr;
}

// The Campaigns screen's pieces: jgl's image's vtable slots of its height
// and width; a sprite's bytes and its width and height; the Next button's
// size and its sprites' in campRec.pcx, one below the other; a button's
// vtable slot that the set-up calls last [guess: enable].
constexpr uint32_t next_width = 0x56, next_height = 0x18;

// Game::flags under which a player's score is its victory points
// [guess: victory point scoring's].
constexpr uint32_t victory_point_flags = 0x26000;

} // namespace

void civ3::hall_of_fame::record_destruct(Cpu& c, CampaignRecord record) {
	record.io().vtable() = CIV3_VTABLE(campaign_record_vtable).addr;
	const CampaignEntries entries = record.entries();
	for (uint32_t e = entries.first().get(); e != entries.last().get(); e += CampaignEntry::size)
		CampaignEntry(c, e).delete_instance(c, 0u);
	direct<crt::operator_delete>(c, gaddr<void>(entries.first().get()));
	entries.first().set(0);
	entries.last().set(0);
	entries.end().set(0);
	civ3::direct<civ3::engine::dataio_destruct>(c, civ3::DataIO(c, record.addr));
}

civ3::CampaignRecord civ3::hall_of_fame::record_construct(Cpu& c, CampaignRecord record) {
	constexpr uint32_t depth = 0x6cc, mapped_at = 0x6b0, reader_at = 0x69c, fill_at = 0x354, empty_at = 0x69c;
	// The vector's allocator, an empty class's byte that nothing reads, is 0
	// (the original copies a byte of its frame that nothing writes).
	civ3::direct_at<civ3::engine::dataio_construct>(c, depth, civ3::DataIO(c, record.addr));
	const CampaignEntries entries = record.entries();
	entries.allocator() = 0;
	civ3::dead_stack_copied(c, entries.allocator().addr, 1);
	entries.first().set(0);
	entries.last().set(0);
	entries.end().set(0);
	const CampaignEntry fill = civ3::Frame(c).local<CampaignEntry>(fill_at);
	civ3::direct_at<civ3::engine::dataio_construct>(c, depth, civ3::DataIO(c, fill.addr));
	fill.io().vtable() = CIV3_VTABLE(campaign_entry_vtable).addr;
	direct_at<game::campaign_entry_set_fourcc>(c, depth, fill, ::civ3::source_literals::str_gmrc.ptr());
	civ3::direct_at<civ3::game::campaign_entry_clear>(c, depth, civ3::CampaignEntry(c, fill.addr));
	direct_at<game::campaign_entries_resize>(c, depth, entries, CampaignEntries::least, fill);
	direct_at<game::campaign_entry_destruct>(c, depth, fill);
	record.io().vtable() = CIV3_VTABLE(campaign_record_vtable).addr;
	const MappedFile mapped = civ3::Frame(c).local<MappedFile>(mapped_at);
	direct_at<engine::mapped_file_construct>(c, depth, mapped);
	if (!campaign_labels_loaded(c)) {
		const TextReader reader = Frame(c).local<TextReader>(reader_at);
		civ3::direct_at<civ3::engine::text_reader_construct>(c, depth, reader);
		civ3::direct_at<civ3::engine::text_reader_init>(c, depth, reader, label_size);
		const gaddr<const char> labels = image_strings::labels_file(c).get();
		const gaddr<char> path = direct_at<paths::scenario_resolve>(c, depth, the_scenario(c), labels, true);
		if (!civ3::direct_at<civ3::engine::text_reader_open>(c, depth, reader, path.addr,
			::source_literals::str_campaign_record.ptr().addr)) {
			// lstrcpynA's: at most 0x103 bytes and a NUL. read_line is called
			// below lstrcpynA's count, which the original pushes first.
			for (uint32_t i = 0; i < label_count; ++i) {
				const uint32_t line = civ3::direct_at<civ3::engine::text_reader_read_line>(c, depth + 4,
					reader);
				const std::string s = text(c, line);
				put(c, label(c, i).addr, std::string_view(s).substr(0, label_size - 1));
			}
		}
		civ3::direct_at<civ3::engine::text_reader_close>(c, depth, reader);
		campaign_labels_loaded(c) = 1;
		reader.vtable() = CIV3_VTABLE(text_reader_vtable);
		civ3::direct_at<civ3::engine::text_reader_base_destruct>(c, depth, reader);
	}
	record.io().fourcc() = civ3::record_code(reinterpret_cast<const uint8_t*>(::source_literals::str_cmrc.get()), true);
	direct_at<game::campaign_entries_erase>(c, depth, entries, entries.first().get(), entries.last().get());
	const CampaignEntry empty = entry_at(c, depth, empty_at);
	resize(c, depth, record, CampaignEntries::least, empty);
	direct_at<game::campaign_entry_destruct>(c, depth, empty);
	record.unknown_1c() = 0;
	record.count() = 0;
	if (direct_at<engine::mapped_file_open>(c, depth, mapped, record_file(c), 1u).addr)
		direct_at<engine::mapped_file_close>(c, depth, mapped);
	else
		direct_at<record_create>(c, depth, record);
	direct_at<engine::mapped_file_destruct>(c, depth, mapped);
	return record;
}

bool civ3::hall_of_fame::record_create(Cpu& c, CampaignRecord record) {
	// The calls are below a frame of their own (the original's is a dword
	// deeper once the search has found a file).
	constexpr uint32_t depth = 0x910, mapped_at = 0x8f4, found_at = 0x8e0, fill_at = 0x354;
	// The pattern: the folder of Conquests!' scenarios (0x00593f30's
	// constant), "*." and the extension, in the game's temporary string.
	put(c, civ3::temp_str(c).addr,
	    text(c, ::civ3::source_literals::str_conquests_folder.ptr().addr) + text(c, ::civ3::source_literals::str_any_extension.ptr().addr) +
	        text(c, ::civ3::image_strings::scenario_extension(c).get()));
	file::Entry found;
	const file::Found first = file::find_first(c, civ3::temp_str(c).addr);
	if (first.error != file::Error::none) return false;
	found = first.entry;
	bool added = false;
	do {
		const std::string& name = found.name;
		bool known = false;
		for (int32_t i = 0; i < record.count() && !known; ++i)
			known = std::strcmp(record.entry(i).name().get().data(), name.c_str()) == 0;
		if (known) continue;
		const CampaignEntry e = entry_at(c, depth, found_at);
		// The name without its folder and extension, where its last '.'
		// comes after the folder; else the whole name.
		const size_t slash = name.rfind('\\');
		const size_t base = slash == std::string::npos ? 0 : slash + 1;
		const size_t dot = name.rfind('.');
		put(c, e.name().addr, dot != std::string::npos && dot > base ? name.substr(base, dot - base) : name);
		bool campaign = false;
		for (uint32_t i = first_campaign; i < first_campaign + campaigns; ++i) {
			const std::string l = text(c, label(c, i).addr);
			campaign = campaign || std::strncmp(l.c_str(), e.name().get().data(), l.size()) == 0;
		}
		if (campaign) {
			e.score() = CampaignEntry::no_score;
			e.campaign() = 1;
			if (record.size() <= record.count()) {
				const CampaignEntry empty = entry_at(c, depth, fill_at);
				resize(c, depth, record, record.count() + 10, empty);
				entry_destruct(c, depth, empty);
			}
			const int32_t k = record.count();
			record.count() = k + 1;
			const CampaignEntry to = record.entry(k);
			game::campaign_entry_assign(c, to, e);
			write(c, depth, record, Frame(c).local<MappedFile>(mapped_at));
			added = true;
		}
		entry_destruct(c, depth, e);
	} while (file::find_next(c, first.search, found) == file::Error::none);
	file::find_close(c, first.search);
	return added;
}

bool civ3::hall_of_fame::record_reload(Cpu& c, CampaignRecord record) {
	constexpr uint32_t depth = 0x378, mapped_at = 0x368, fill_at = 0x354;
	const MappedFile mapped = civ3::Frame(c).local<MappedFile>(mapped_at);
	direct_at<engine::mapped_file_construct>(c, depth, mapped);
	// The entries erased (erase(first, last), inlined): the copy of none of
	// them to the first, and what is left destroyed.
	const CampaignEntries entries = record.entries();
	const uint32_t last = entries.last().get();
	const gaddr<CampaignEntry> kept = direct_at<game::campaign_entries_copy>(c, depth, last, last, entries.first().get());
	direct_at<game::campaign_entries_destroy>(c, depth, entries, kept, last);
	entries.last().set(kept.addr);
	const CampaignEntry empty = entry_at(c, depth, fill_at);
	resize(c, depth, record, CampaignEntries::least, empty);
	entry_destruct(c, depth, empty);
	record.unknown_1c() = 0;
	record.count() = 0;
	read_or_create(c, depth, record, mapped);
	direct_at<engine::mapped_file_destruct>(c, depth, mapped);
	return true;
}

bool civ3::hall_of_fame::record_add(Cpu& c, CampaignRecord record, int32_t campaign, gaddr<const char> name,
                                    int32_t civilization, int32_t score, int32_t difficulty, int32_t victory,
                                    int32_t race) {
	constexpr uint32_t depth = 0x380, mapped_at = 0x368, won_at = 0x354;
	const CampaignEntry won = civ3::Frame(c).local<CampaignEntry>(won_at);
	civ3::direct_at<civ3::engine::dataio_construct>(c, depth, civ3::DataIO(c, won.addr));
	won.io().vtable() = CIV3_VTABLE(campaign_entry_vtable).addr;
	direct_at<game::campaign_entry_set_fourcc>(c, depth, won, ::civ3::source_literals::str_gmrc.ptr());
	civ3::direct_at<civ3::game::campaign_entry_clear>(c, depth, civ3::CampaignEntry(c, won.addr));
	won.campaign() = campaign;
	put(c, won.name().addr, text(c, name.addr));
	won.civilization() = civilization;
	won.score() = score;
	put(c, won.difficulty_name().addr, text(c, difficulty_name(c, difficulty)));
	put(c, won.civilization_name().addr, text(c, civilization_noun(c, depth, civilization)));
	const int32_t weight = weighed(c, depth, score, difficulty);
	const MappedFile mapped = civ3::Frame(c).local<MappedFile>(mapped_at);
	direct_at<engine::mapped_file_construct>(c, depth, mapped);
	civ3::direct_at<civ3::game::campaign_record_clear>(c, depth, civ3::CampaignRecord(c, record.addr));
	read_or_create(c, depth, record, mapped);
	direct_at<engine::mapped_file_destruct>(c, depth, mapped);
	int32_t i = 0;
	while (i < record.count() && std::strcmp(record.entry(i).name().get().data(), won.name().get().data()) != 0) ++i;
	const CampaignEntry e = record.entry(i);
	// The campaign's entry takes the win where its own weighs no more.
	const auto old_weight = [&] {
		return direct_at<civ3::hall_of_fame::score>(c, depth, e.score().get(), e.difficulty().get());
	};
	if (i >= record.count() || old_weight() > weight) {
		entry_destruct(c, depth, won);
		return false;
	}
	e.score() = score;
	e.civilization() = civilization;
	e.race() = race;
	e.victory() = victory;
	e.difficulty() = difficulty;
	// Names that the scenario left empty are asked for again: the
	// difficulty's by the entry's own, which is the first.
	if (won.difficulty_name().get().empty())
		put(c, won.difficulty_name().addr, text(c, difficulty_name(c, won.difficulty())));
	put(c, e.difficulty_name().addr, text(c, won.difficulty_name().addr));
	if (won.civilization_name().get().empty())
		put(c, won.civilization_name().addr, text(c, civilization_noun(c, depth, won.civilization())));
	put(c, e.civilization_name().addr, text(c, won.civilization_name().addr));
	write(c, depth, record, mapped);
	entry_destruct(c, depth, won);
	return true;
}

bool civ3::hall_of_fame::screen_init(Cpu& c, CampaignScreen screen, uint8_t show_next) {
	constexpr uint32_t depth = 0x308, mapped_at = 0x2d8, surface_at = 0x2c4, rect_at = 0x2f8;
	const Surface surface = Frame(c).local<Surface>(surface_at);
	civ3::direct_at<civ3::engine::surface_construct>(c, depth, surface);
	screen.show_next() = show_next;
	const CampaignRecord record = the_campaign_record(c);
	const MappedFile mapped = civ3::Frame(c).local<MappedFile>(mapped_at);
	direct_at<engine::mapped_file_construct>(c, depth, mapped);
	direct_at<game::campaign_entries_reset>(c, depth, record.entries());
	record.unknown_1c() = 0;
	record.count() = 0;
	read_or_create(c, depth, record, mapped);
	direct_at<engine::mapped_file_destruct>(c, depth, mapped);
	const auto resolve = [&](uint32_t name) {
		return direct_at<paths::scenario_resolve>(c, depth, the_scenario(c), gaddr<const char>(name), true).addr;
	};
	civ3::direct_at<civ3::engine::surface_init>(c, depth, surface,
		static_cast<uint32_t>(civ3::the_scenario(c).screen_width().get()),
		static_cast<uint32_t>(civ3::the_scenario(c).screen_height().get()), 0, 1, 0, 0);
	civ3::direct_at<civ3::engine::pcx_read>(c, depth, surface,
		resolve(::source_literals::str_campaign_background.ptr().addr), 0, 0, 0x100, 1);
	// The background's sprite of the whole picture, by its image's size (the
	// surface's +4, an object of jgl's, whose vtable gives it).
	int32_t width = 0, height = 0;
	if (const JglSurface image(c, surface.jgl_surface()); image) {
		height = image.height_at(c, depth);
		width = image.width_at(c, depth);
	}
	direct_at<engine::sprite_copy_surface>(c, depth, screen.background(), surface, 0, 0, width, height, 1, 1);
	direct_at<engine::surface_release>(c, depth, surface);
	const UiRect rect = Frame(c).local<UiRect>(rect_at);
	rect.left() = 0;
	rect.top() = 0;
	rect.right() = the_scenario(c).screen_width().get();
	rect.bottom() = the_scenario(c).screen_height().get();
	direct_at<engine::window_set_rect>(c, depth, screen.form(), rect, gaddr<const char>{0}, 0u,
	                                  Window(c, 0), Window(c, 0), engine::WindowFrameMetrics(c, 0));
	const auto half = [](int32_t dimension, int32_t size) {
		return static_cast<int32_t>(static_cast<uint32_t>(dimension) - static_cast<uint32_t>(size)) / 2;
	};
	const int32_t left = half(the_scenario(c).screen_width(), screen.width());
	const int32_t top = half(the_scenario(c).screen_height(), screen.height());

	// The four calls leave their arguments on the stack until the last.
	civ3::direct_at<civ3::engine::window_set_host>(c, depth, civ3::Window(c, screen.addr));
	civ3::direct_at<civ3::engine::window_show>(c, depth + 4, civ3::Window(c, screen.addr));
	civ3::direct_at<civ3::engine::window_set_host>(c, depth + 8, civ3::Window(c, civ3::the_main_screen(c).addr));
	civ3::direct_at<civ3::engine::window_show>(c, depth + 12, civ3::Window(c, civ3::the_main_screen(c).addr));
	const auto images = [](Button button, Array<Sprite, 3> sprites) {
		for (uint32_t k = 0; k < 3; ++k) button.images()[k] = sprites[k].addr;
	};
	if (show_next) {
		const Button hall = screen.hall_of_fame_button();
		const Array<Sprite, 3> sprites = ok_button_sprites(c);
		direct_at<ui::button_create>(c, depth, hall, 0, 3, left + 0x3c0, top + 0x2da,
		                             sprites[0].width(), sprites[0].height(), screen.addr, 0);
		images(hall, sprites);
		direct_at<ui::button_set_tooltip>(c, depth, hall, label(c, 1).addr);
		direct_at<engine::pcx_read>(c, depth, surface, resolve(::source_literals::str_campaign_buttons.ptr().addr),
		                           0, 0, 0x100, 2);
		const Array<Sprite, 3> next_images = screen.next_images();
		for (uint32_t k = 0; k < 3; ++k)
			direct_at<engine::sprite_from_surface>(c, depth, next_images[k], surface, 0,
			                                      static_cast<int32_t>(k * next_height), next_width, next_height, 1, 1);
		const Button next = screen.next_button();
		direct_at<ui::button_create>(c, depth, next, label(c, 8).addr, 4, left + 200, top + 10,
		                             next_width, next_height, screen.addr, 0);
		images(next, next_images);
		direct_at<ui::button_set_tooltip>(c, depth, next, label(c, 9).addr);
		next.control().form().window().close_at(c, depth);
	}
	const Button exit = screen.exit_button();
	const Array<Sprite, 3> sprites = close_button_sprites(c);
	direct_at<ui::button_create>(c, depth, exit, 0, 2, left + 0x3de, top + 0x2da,
	                             sprites[0].width(), sprites[0].height(), screen.addr, 0);
	images(exit, sprites);
	direct_at<ui::button_set_tooltip>(c, depth, exit, label(c, 2).addr);
	direct_at<engine::surface_destruct>(c, depth, surface);
	return true;
}

namespace {

// fscanf(f, "%s %d %d %d %d %d\n", name, ...) (0x00540820's call): the name's
// bytes as they are read, its terminator, and each number into its target,
// up to the first that does not convert or the stream's end; what is not
// read keeps what it held.
void read_score(Cpu& c, uint32_t depth, gaddr<civ3::CrtFile> f, Bytes name, std::initializer_list<Local<int32_t>> targets) {
	namespace scan = crt::scan;
	scan::Stream in{c, depth, f};
	crt::lock_stream(c, depth, f);
	struct Unlock {
		Cpu& c;
		uint32_t depth;
		gaddr<civ3::CrtFile> f;
		~Unlock() { crt::unlock_stream(c, depth, f); }
	} unlock{c, depth, f};
	uint32_t at = 0;
	const scan::Read word = scan::word(in, [&](uint8_t b) { name.at<uint8_t>(at++) = b; });
	if (!word.converted) return;
	name.at<uint8_t>(at) = 0;
	if (word.ended) return;
	for (const Local<int32_t>& target : targets) {
		scan::white(in);
		int32_t v;
		const scan::Read r = scan::decimal(in, v);
		if (!r.converted) return;
		target.set(v);
		if (r.ended) return;
	}
	scan::white_at_end(in);
}

} // namespace

void civ3::hall_of_fame::scores_write(Cpu& c, HallOfFame, int32_t victory, int32_t won) {
	// The calls are below the original's frame, which saves edi only around
	// the loop.
	constexpr uint32_t depth = 0x108, name_at = 0x100;
	const uint32_t f = direct_at<crt::fopen>(c, depth, gaddr<const char>(::source_literals::str_high_scores.ptr().addr),
	                                         gaddr<const char>(::source_literals::str_append.ptr().addr))
	                       .addr;
	const int32_t id = civ3::the_main_screen(c).screen_player();
	const Player p = player(c, static_cast<uint32_t>(id));
	std::string name = text(c, civ3::direct_at<civ3::players::leader_name>(c, depth, civ3::Player(c, p.addr)).addr);
	for (char& ch : name)
		if (ch == ' ') ch = '_';
	const Bytes buffer(c, Frame(c).local<char[0x100]>(name_at).addr);
	put(c, buffer.addr, name);
	int32_t score;
	if (the_game(c).flags() & victory_point_flags) {
		score = p.victory_points()[0];
	} else {
		score = civ3::ftol(static_cast<double>(p.score().get()));
	}
	const char* format = ::source_literals::str_high_score_format.get();
	const int32_t race = p.race(), difficulty = p.difficulty();
	const int n = std::snprintf(nullptr, 0, format, buffer.str().data(), race, score, difficulty, victory, won);
	std::string line(static_cast<size_t>(n) + 1, '\0');
	std::snprintf(line.data(), line.size(), format, buffer.str().data(), race, score, difficulty, victory, won); // raw: a host string
	line.pop_back();
	crt::lock_stream(c, depth, gaddr<CrtFile>(f));
	crt::put_text(c, depth, gaddr<CrtFile>(f), line);
	crt::unlock_stream(c, depth, gaddr<CrtFile>(f));
	direct_at<crt::fclose>(c, depth, gaddr<CrtFile>(f));
}

void civ3::hall_of_fame::scores_read(Cpu& c, HallOfFame hall) {
	// The calls are below the original's frame, a dword deeper once the
	// file is open.
	constexpr uint32_t depth = 0x244, reading = 0x248;
	constexpr uint32_t entry_at = 0x228, name_at = 0x10c, race_at = 0x238, score_at = 0x22c, difficulty_at = 0x230,
	                   victory_at = 0x23c, won_at = 0x234;
	const HighScore entry = civ3::Frame(c).local<HighScore>(entry_at);
	entry.vtable() = CIV3_VTABLE(high_score_vtable);
	entry.name().bytes()[0] = 0;
	entry.race() = -1;
	entry.score() = -1;
	entry.difficulty() = -1;
	entry.victory() = -1;
	entry.won() = -1;
	entry.next() = 0;
	// Both lists emptied, each node deleted through its vtable.
	for (const HighScoreList list : {hall.scores(), hall.shown()}) {
		list.cursor().set(list.first().get());
		while (list.cursor()) {
			list.cursor().set(list.cursor()->next());
			if (list.first()) list.first()->delete_instance_at(c, depth, 1u);
			list.first().set(list.cursor().get());
		}
	}
	const uint32_t f =
		direct_at<crt::fopen>(c, depth, gaddr<const char>(::source_literals::str_high_scores.ptr().addr), gaddr<const char>(::source_literals::str_read.ptr().addr))
			.addr;
	if (!f || crt::at_eof(c, f)) return;
	const Frame frame(c);
	const Bytes name(c, frame.local<char[0x104]>(name_at).addr);
	const Local<int32_t> race = frame.local<int32_t>(race_at), score = frame.local<int32_t>(score_at),
	                     difficulty = frame.local<int32_t>(difficulty_at), victory = frame.local<int32_t>(victory_at),
	                     won = frame.local<int32_t>(won_at);
	do {
		read_score(c, reading, f, name, {race, score, difficulty, victory, won});
		std::string decoded(name.str());
		for (char& ch : decoded)
			if (ch == '_') ch = ' ';
		put(c, name.addr, decoded);
		put(c, entry.name().addr, decoded);
		entry.race() = race.get();
		entry.score() = score.get();
		entry.difficulty() = difficulty.get();
		entry.victory() = victory.get();
		entry.won() = won.get();
		direct_at<scores_insert>(c, reading, hall.scores(), entry);
	} while (!crt::at_eof(c, f));
}

CIV3_ADAPTER(campaign_record_construct, civ3::hall_of_fame::record_construct);
CIV3_ADAPTER(campaign_record_destruct, civ3::hall_of_fame::record_destruct);
CIV3_ADAPTER(campaign_record_create, civ3::hall_of_fame::record_create);
CIV3_ADAPTER(campaign_record_reload, civ3::hall_of_fame::record_reload);
CIV3_ADAPTER(campaign_record_add, civ3::hall_of_fame::record_add);
CIV3_ADAPTER(campaign_screen_init, civ3::hall_of_fame::screen_init);
CIV3_ADAPTER(high_scores_write, civ3::hall_of_fame::scores_write);
CIV3_ADAPTER(high_scores_read, civ3::hall_of_fame::scores_read);

int32_t civ3::hall_of_fame::score(Cpu& c, int32_t score, int32_t difficulty) { return weighed(c, 0, score, difficulty); }

// Whether every campaign of the record, read again, is won: its score weighed
// by its difficulty at least 1. None where the read fails.
bool civ3::hall_of_fame::record_all_won(Cpu& c, CampaignRecord record) {
	if (!direct<record_reload>(c, record)) return false;
	const int32_t n = record.count();
	for (int32_t i = 0; i < n; ++i)
		if (weighed(c, 0, record.entry(i).score(), record.entry(i).difficulty()) < 1) return false;
	return true;
}

CIV3_ADAPTER(campaign_score, civ3::hall_of_fame::score);
CIV3_ADAPTER(campaign_record_all_won, civ3::hall_of_fame::record_all_won);

// An entry's scalar deleting destructor, slot 0 of its vtable.
civ3::CampaignEntry civ3::game::campaign_entry_delete(Cpu& c, CampaignEntry entry, uint32_t flags) {
	direct<campaign_entry_destruct>(c, entry);
	if (flags & 1) direct<crt::operator_delete>(c, gaddr<void>(entry.addr));
	return entry;
}
CIV3_ADAPTER(campaign_entry_delete, civ3::game::campaign_entry_delete);

// An entry's read (DataIO::read_slot, slot 0xc) from `bytes`: its version's
// record, then the one of its fields from its name to its race, then, from
// version 1, its names'. The bytes read.
uint32_t civ3::game::campaign_entry_read(rc::Cpu& c, const civ3::CampaignEntry e, const uint32_t bytes) {
	const auto read = [&](const civ3::SavedRange<civ3::CampaignEntry>& r, uint32_t at) {
		e.io().set_block(c, e, r);
		return civ3::direct<civ3::engine::dataio_read>(c, civ3::DataIO(c, e.addr), at);
	};
	uint32_t n = read(civ3::campaign_entry_version, bytes);
	n += read(civ3::campaign_entry_fields, bytes + n);
	if (e.version() >= 1) n += read(civ3::campaign_entry_names, bytes + n);
	return n;
}
CIV3_ADAPTER(campaign_entry_read, civ3::game::campaign_entry_read);
