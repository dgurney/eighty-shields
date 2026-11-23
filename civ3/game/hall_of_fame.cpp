// The campaigns' record and the high scores
// (civ3/include/civ3/game/hall_of_fame.h).
//
// The record's file goes through the mapped file (civ3/engine/files.cpp), a
// copy of the file's bytes on the platform's files: create makes it at 1.1
// times the size of the record's records and the record's vtable writes them
// into its view, which the close writes back; a read gives the view to the
// vtable's read. Its vector of entries, the entries' own methods and the
// record's virtual methods stay recompiled; the record's create lists the
// folder of Conquests!' scenarios with the platform's directory search, as
// the original does with FindFirstFileA, whose find data nothing else reads.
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

#include "civ3/view.h"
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
#include "civ3/override.h"
#include "platform/file.h"

#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <string>
#include <string_view>

CIV3_HAND_WRITTEN(dataio_construct);
CIV3_HAND_WRITTEN(dataio_destruct);
CIV3_HAND_WRITTEN(dataio_read);
CIV3_HAND_WRITTEN(text_reader_construct);
CIV3_HAND_WRITTEN(text_reader_open);
CIV3_HAND_WRITTEN(text_reader_read_line);
CIV3_HAND_WRITTEN(text_reader_close);
CIV3_HAND_WRITTEN(surface_construct);
CIV3_HAND_WRITTEN(surface_destruct);
CIV3_HAND_WRITTEN(surface_init);
CIV3_HAND_WRITTEN(surface_release);
CIV3_HAND_WRITTEN(pcx_read);
CIV3_HAND_WRITTEN(text_reader_init);
CIV3_HAND_WRITTEN(text_reader_base_destruct);
CIV3_HAND_WRITTEN(campaign_entry_set_fourcc);
CIV3_HAND_WRITTEN(campaign_entry_clear);
CIV3_HAND_WRITTEN(campaign_entry_destruct);
CIV3_HAND_WRITTEN(campaign_entries_resize);
CIV3_HAND_WRITTEN(campaign_entries_insert);
CIV3_HAND_WRITTEN(campaign_entries_erase);
CIV3_HAND_WRITTEN(campaign_entries_copy);
CIV3_HAND_WRITTEN(campaign_entries_destroy);
CIV3_HAND_WRITTEN(campaign_entries_reset);
CIV3_HAND_WRITTEN(campaign_record_clear);
CIV3_HAND_WRITTEN(sprite_copy_surface);
CIV3_HAND_WRITTEN(sprite_from_surface);
CIV3_HAND_WRITTEN(window_set_rect);
CIV3_HAND_WRITTEN(window_set_host);
CIV3_HAND_WRITTEN(window_show);
CIV3_HAND_WRITTEN(button_create);
CIV3_HAND_WRITTEN(button_set_tooltip);
CIV3_HAND_WRITTEN(player_leader_name);
CIV3_HAND_WRITTEN(_filbuf);
CIV3_HAND_WRITTEN(_ungetc_lk);

namespace {

namespace crt = civ3::crt;
namespace engine = civ3::engine;
namespace file = platform::file;
namespace globals = civ3::globals;
namespace imports = civ3::imports;

using civ3::CampaignEntry;
using civ3::CampaignRecord;
using civ3::DataIO;
using civ3::gaddr;
using civ3::MappedFile;
using rc::Cpu;

uint32_t rd32(const Cpu& c, uint32_t a) { return rc::rd32(c.mem, a); }
std::string text(const Cpu& c, uint32_t a) { return civ3::ptr(c, a); }

// strcpy's: the bytes and the NUL.
void put(Cpu& c, uint32_t to, std::string_view s) {
	civ3::guest_copy(c, to, s.data(), s.size());
	rc::wr8(c.mem, to + static_cast<uint32_t>(s.size()), 0);
	RC_AUDIT_WRITE(to, static_cast<uint32_t>(s.size() + 1));
}

// The record's file, .\CampaignRecord.hof, by its pointer.
gaddr<const char> record_file(const Cpu& c) { return rd32(c, globals::campaign_record_file); }

// An entry where the original's frame has one, `at` below the entry: made
// as its constructor makes it, a DataIO with the entry's vtable, "GMRC",
// cleared.
CampaignEntry entry_at(Cpu& c, uint32_t depth, uint32_t at) {
	const CampaignEntry e(c, c.esp - at);
	civ3::method_at(c, depth, civ3_dataio_construct, e.addr);
	e.io().vtable() = globals::campaign_entry_vtable;
	e.io().fourcc() =
		civ3::record_code(c.mem + globals::str_gmrc, true);
	civ3::method_at(c, depth, civ3_campaign_entry_clear, e.addr);
	return e;
}

// Its destructor, inlined: the entry's vtable again, and the DataIO's.
void entry_destruct(Cpu& c, uint32_t depth, CampaignEntry e) {
	e.io().vtable() = globals::campaign_entry_vtable;
	civ3::method_at(c, depth, civ3_dataio_destruct, e.addr);
}

// The vector made `target` entries long: copies of `fill` added at its end,
// or the entries past `target` erased (vector::resize, inlined). Every fill
// is entry_at's, whose DataIO's last_error the constructor leaves as the
// frame held it, so each entry's is a copy of a frame's that nothing set,
// moved with the entry where the insert grows the vector: nothing reads it
// (shadow_known.cpp's campaign_last_error).
void resize(Cpu& c, uint32_t depth, CampaignRecord record, int32_t target, CampaignEntry fill) {
	const uint32_t entries = record.entries().addr;
	if (record.size() < target) {
		const uint32_t last = record.entries().last().get();
		civ3::method_at(c, depth, civ3_campaign_entries_insert, entries,
		                {last, static_cast<uint32_t>(target - record.size()), fill.addr});
		for (int32_t i = 0; i < record.size(); ++i)
			civ3::dead_stack_copied(c, record.entry(i).io().last_error().addr, 4);
	} else if (record.size() > target) {
		civ3::method_at(c, depth, civ3_campaign_entries_erase, entries,
		                {record.entry(target).addr, record.entries().last().get()});
	}
}

// The record's size in bytes, through its vtable, as the file's: 1.1 times
// it, rounded to a float and truncated as the original's x87 code.
uint32_t file_size(Cpu& c, uint32_t depth, CampaignRecord record) {
	const int32_t size = static_cast<int32_t>(civ3::virtual_at(c, depth, record.addr, DataIO::record_size));
	rc::fpush(c, static_cast<double>(size));
	rc::farith(c, 0, rc::ldf32(c.mem, globals::float_1_1), '*', false);
	return static_cast<uint32_t>(civ3::direct_at<crt::_ftol>(c, depth));
}

// The record read from its file through `mapped`, or the file made where it
// cannot be opened.
void read_or_create(Cpu& c, uint32_t depth, CampaignRecord record, MappedFile mapped) {
	const uint32_t view = civ3::direct_at<engine::mapped_file_open>(c, depth, mapped, record_file(c), 1u).addr;
	if (!view) {
		civ3::direct_at<civ3::hall_of_fame::record_create>(c, depth, record);
		return;
	}
	civ3::virtual_at(c, depth, record.addr, DataIO::read, {view});
	civ3::direct_at<engine::mapped_file_close>(c, depth, mapped);
}

// The file made anew through `mapped` and the record written into it.
void write(Cpu& c, uint32_t depth, CampaignRecord record, MappedFile mapped) {
	civ3::direct_at<engine::mapped_file_construct>(c, depth, mapped);
	const uint32_t size = file_size(c, depth, record);
	const uint32_t view =
		civ3::direct_at<engine::mapped_file_create>(c, depth, mapped, record_file(c), size, 1u).addr;
	civ3::virtual_at(c, depth, record.addr, DataIO::write, {view});
	civ3::direct_at<engine::mapped_file_close>(c, depth, mapped);
	civ3::direct_at<engine::mapped_file_destruct>(c, depth, mapped);
}

// The campaigns' labels of #CAMPAIGN_RECORD (Labels.txt), 0x104 bytes each:
// the screen's texts, then from the tenth the campaigns' names, which a
// scenario's file name starts with.
constexpr uint32_t label_size = 0x104, label_count = 19, first_campaign = 10, campaigns = 9;
uint32_t label(uint32_t i) { return globals::campaign_labels + i * label_size; }

// The score weighed by the difficulty, as the original's switch: twice it,
// 1.8, 1.6, 1.4, 1.2, as it is and 0.8 times it from the hardest down, 0.6
// times it for the first and any other, in the x87, truncated.
int32_t weighed(Cpu& c, uint32_t depth, int32_t score, int32_t difficulty) {
	static constexpr uint32_t factors[] = {
		globals::float_0_8, 0, globals::float_1_2, globals::float_1_4, globals::float_1_6, globals::float_1_8};
	rc::fpush(c, static_cast<double>(score));
	const uint32_t k = static_cast<uint32_t>(difficulty) - 1;
	if (k == 6) rc::farith(c, 0, FST(0), '+', false);
	else if (k > 6) rc::farith(c, 0, rc::ldf32(c.mem, globals::float_0_6), '*', false);
	else if (factors[k]) rc::farith(c, 0, rc::ldf32(c.mem, factors[k]), '*', false);
	return static_cast<int32_t>(civ3::direct_at<crt::_ftol>(c, depth));
}

// The difficulty's name, the civilization's noun.
uint32_t difficulty_name(const Cpu& c, int32_t i) {
	return civ3::the_scenario(c).difficulties()[static_cast<uint32_t>(i)].name().addr;
}
uint32_t civilization_noun(Cpu& c, uint32_t depth, int32_t i) {
	const uint32_t civ = civ3::the_scenario(c).civilizations()[static_cast<uint32_t>(i)].addr;
	return civ3::virtual_at(c, depth, civ, civ3::biq::Civilization::get_noun);
}

// The Campaigns screen's pieces: jgl's image's vtable slots of its height
// and width; a sprite's bytes and its width and height; the Next button's
// size and its sprites' in campRec.pcx, one below the other; a button's
// vtable slot that the set-up calls last [guess: enable].
constexpr uint32_t image_height = 0xdc, image_width = 0xd8;
constexpr uint32_t sprite_size = 0x2c, sprite_width = 0x18, sprite_height = 0x1c;
constexpr uint32_t next_width = 0x56, next_height = 0x18;
constexpr uint32_t button_enable = 0x8;

// Game::flags under which a player's score is its victory points
// [guess: victory point scoring's].
constexpr uint32_t victory_point_flags = 0x26000;

} // namespace

void civ3::hall_of_fame::record_destruct(Cpu& c, CampaignRecord record) {
	record.io().vtable() = globals::campaign_record_vtable;
	const CampaignEntries entries = record.entries();
	for (uint32_t e = entries.first().get(); e != entries.last().get(); e += CampaignEntry::size) call_virtual(c, e, 0, {0});
	direct<crt::operator_delete>(c, gaddr<void>(entries.first().get()));
	entries.first().set(0);
	entries.last().set(0);
	entries.end().set(0);
	call_method(c, civ3_dataio_destruct, record.addr);
}

civ3::CampaignRecord civ3::hall_of_fame::record_construct(Cpu& c, CampaignRecord record) {
	constexpr uint32_t depth = 0x6cc, mapped_at = 0x6b0, reader_at = 0x69c, fill_at = 0x354, empty_at = 0x69c;
	// The vector's allocator, an empty class's byte that nothing reads, is 0
	// (the original copies a byte of its frame that nothing writes).
	method_at(c, depth, civ3_dataio_construct, record.addr);
	const CampaignEntries entries = record.entries();
	entries.allocator() = 0;
	civ3::dead_stack_copied(c, entries.allocator().addr, 1);
	entries.first().set(0);
	entries.last().set(0);
	entries.end().set(0);
	const CampaignEntry fill(c, c.esp - fill_at);
	method_at(c, depth, civ3_dataio_construct, fill.addr);
	fill.io().vtable() = globals::campaign_entry_vtable;
	method_at(c, depth, civ3_campaign_entry_set_fourcc, fill.addr, {globals::str_gmrc});
	method_at(c, depth, civ3_campaign_entry_clear, fill.addr);
	method_at(c, depth, civ3_campaign_entries_resize, entries.addr, {CampaignEntries::least, fill.addr});
	method_at(c, depth, civ3_campaign_entry_destruct, fill.addr);
	record.io().vtable() = globals::campaign_record_vtable;
	const MappedFile mapped(c, c.esp - mapped_at);
	direct_at<engine::mapped_file_construct>(c, depth, mapped);
	if (!Field<uint8_t>(c.mem, globals::campaign_labels_loaded)) {
		const uint32_t reader = c.esp - reader_at;
		method_at(c, depth, civ3_text_reader_construct, reader);
		method_at(c, depth, civ3_text_reader_init, reader, {label_size});
		const gaddr<const char> labels(rd32(c, globals::labels_file));
		const gaddr<char> path = direct_at<paths::scenario_resolve>(c, depth, the_scenario(c), labels, true);
		if (!method_at(c, depth, civ3_text_reader_open, reader, {path.addr, globals::str_campaign_record})) {
			// lstrcpynA's: at most 0x103 bytes and a NUL. read_line is called
			// below lstrcpynA's count, which the original pushes first.
			for (uint32_t i = 0; i < label_count; ++i) {
				const uint32_t line = method_at(c, depth + 4, civ3_text_reader_read_line, reader);
				const std::string s = text(c, line);
				put(c, label(i), std::string_view(s).substr(0, label_size - 1));
			}
		}
		method_at(c, depth, civ3_text_reader_close, reader);
		Field<uint8_t>(c.mem, globals::campaign_labels_loaded) = 1;
		rc::wr32(c.mem, reader, globals::text_reader_vtable);
		method_at(c, depth, civ3_text_reader_base_destruct, reader);
	}
	record.io().fourcc() = civ3::record_code(c.mem + globals::str_cmrc, true);
	method_at(c, depth, civ3_campaign_entries_erase, entries.addr, {entries.first().get(), entries.last().get()});
	const CampaignEntry empty = entry_at(c, depth, empty_at);
	resize(c, depth, record, CampaignEntries::least, empty);
	method_at(c, depth, civ3_campaign_entry_destruct, empty.addr);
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
	put(c, globals::temp_str,
	    text(c, globals::str_conquests_folder) + text(c, globals::str_any_extension) +
	        text(c, rd32(c, globals::scenario_extension)));
	file::Entry found;
	const file::Found first = file::find_first(c, globals::temp_str);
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
			const std::string l = text(c, label(i));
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
			to.version() = e.version().get();
			put(c, to.name().addr, text(c, e.name().addr));
			// The seven dwords from campaign to race.
			for (uint32_t at = offsetof(CampaignEntryLayout, campaign);
			     at < offsetof(CampaignEntryLayout, civilization_name); at += 4)
				rc::wr32(c.mem, to.addr + at, rd32(c, e.addr + at));
			put(c, to.civilization_name().addr, text(c, e.civilization_name().addr));
			put(c, to.difficulty_name().addr, text(c, e.difficulty_name().addr));
			write(c, depth, record, MappedFile(c, c.esp - mapped_at));
			added = true;
		}
		entry_destruct(c, depth, e);
	} while (file::find_next(c, first.search, found) == file::Error::none);
	file::find_close(c, first.search);
	return added;
}

bool civ3::hall_of_fame::record_reload(Cpu& c, CampaignRecord record) {
	constexpr uint32_t depth = 0x378, mapped_at = 0x368, fill_at = 0x354;
	const MappedFile mapped(c, c.esp - mapped_at);
	direct_at<engine::mapped_file_construct>(c, depth, mapped);
	// The entries erased (erase(first, last), inlined): the copy of none of
	// them to the first, and what is left destroyed.
	const CampaignEntries entries = record.entries();
	const uint32_t last = entries.last().get();
	const uint32_t kept = call_at(c, depth, civ3_campaign_entries_copy, {last, last, entries.first().get()});
	method_at(c, depth, civ3_campaign_entries_destroy, entries.addr, {kept, last});
	entries.last().set(kept);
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
	const CampaignEntry won(c, c.esp - won_at);
	method_at(c, depth, civ3_dataio_construct, won.addr);
	won.io().vtable() = globals::campaign_entry_vtable;
	method_at(c, depth, civ3_campaign_entry_set_fourcc, won.addr, {globals::str_gmrc});
	method_at(c, depth, civ3_campaign_entry_clear, won.addr);
	won.campaign() = campaign;
	put(c, won.name().addr, text(c, name.addr));
	won.civilization() = civilization;
	won.score() = score;
	put(c, won.difficulty_name().addr, text(c, difficulty_name(c, difficulty)));
	put(c, won.civilization_name().addr, text(c, civilization_noun(c, depth, civilization)));
	const int32_t weight = weighed(c, depth, score, difficulty);
	const MappedFile mapped(c, c.esp - mapped_at);
	direct_at<engine::mapped_file_construct>(c, depth, mapped);
	method_at(c, depth, civ3_campaign_record_clear, record.addr);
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
	const uint32_t surface = c.esp - surface_at;
	method_at(c, depth, civ3_surface_construct, surface);
	screen.show_next() = show_next;
	const CampaignRecord record = the_campaign_record(c);
	const MappedFile mapped(c, c.esp - mapped_at);
	direct_at<engine::mapped_file_construct>(c, depth, mapped);
	method_at(c, depth, civ3_campaign_entries_reset, record.entries().addr);
	record.unknown_1c() = 0;
	record.count() = 0;
	read_or_create(c, depth, record, mapped);
	direct_at<engine::mapped_file_destruct>(c, depth, mapped);
	const auto resolve = [&](uint32_t name) {
		return direct_at<paths::scenario_resolve>(c, depth, the_scenario(c), gaddr<const char>(name), true).addr;
	};
	method_at(c, depth, civ3_surface_init, surface,
	          {rd32(c, globals::screen_width), rd32(c, globals::screen_height), 0, 1, 0, 0});
	method_at(c, depth, civ3_pcx_read, surface, {resolve(globals::str_campaign_background), 0, 0, 0x100, 1});
	// The background's sprite of the whole picture, by its image's size (the
	// surface's +4, an object of jgl's, whose vtable gives it).
	uint32_t width = 0, height = 0;
	if (const uint32_t image = rd32(c, surface + 4)) {
		height = virtual_at(c, depth, image, image_height);
		width = virtual_at(c, depth, image, image_width);
	}
	method_at(c, depth, civ3_sprite_copy_surface, screen.background().addr, {surface, 0, 0, width, height, 1, 1});
	method_at(c, depth, civ3_surface_release, surface);
	const uint32_t rect = c.esp - rect_at;
	const uint32_t screen_width = rd32(c, globals::screen_width), screen_height = rd32(c, globals::screen_height);
	rc::wr32(c.mem, rect, 0);
	rc::wr32(c.mem, rect + 4, 0);
	rc::wr32(c.mem, rect + 8, screen_width);
	rc::wr32(c.mem, rect + 12, screen_height);
	method_at(c, depth, civ3_window_set_rect, screen.addr, {rect, 0, 0, 0, 0, 0});
	// The background centred, as the original's signed halves.
	const auto half = [&](uint32_t global, int32_t size) {
		return static_cast<int32_t>(rd32(c, global) - static_cast<uint32_t>(size)) / 2;
	};
	const int32_t left = half(globals::screen_width, screen.width()), top = half(globals::screen_height, screen.height());
	// The four calls leave their arguments on the stack until the last.
	call_at(c, depth, civ3_window_set_host, {screen.addr});
	call_at(c, depth + 4, civ3_window_show, {screen.addr});
	call_at(c, depth + 8, civ3_window_set_host, {globals::main_screen});
	call_at(c, depth + 12, civ3_window_show, {globals::main_screen});
	const auto at = [](int32_t base, int32_t d) { return static_cast<uint32_t>(base + d); };
	// A button's images: three sprites one after another, the first of
	// which gives the Hall of Fame's and Exit's buttons their size.
	const auto images = [&](uint32_t button, uint32_t first) {
		for (uint32_t k = 0; k < 3; ++k)
			rc::wr32(c.mem, button + CampaignScreen::button_images + 4 * k, first + k * sprite_size);
	};
	if (show_next) {
		const uint32_t hall = screen.hall_of_fame_button().addr;
		method_at(c, depth, civ3_button_create, hall,
		          {0, 3, at(left, 0x3c0), at(top, 0x2da), rd32(c, globals::ok_button_sprites + sprite_width),
		           rd32(c, globals::ok_button_sprites + sprite_height), screen.addr, 0});
		images(hall, globals::ok_button_sprites);
		method_at(c, depth, civ3_button_set_tooltip, hall, {label(1)});
		method_at(c, depth, civ3_pcx_read, surface, {resolve(globals::str_campaign_buttons), 0, 0, 0x100, 2});
		const uint32_t sprites = screen.next_images().addr;
		for (uint32_t k = 0; k < 3; ++k)
			method_at(c, depth, civ3_sprite_from_surface, sprites + k * sprite_size,
			          {surface, 0, k * next_height, next_width, next_height, 1, 1});
		const uint32_t next = screen.next_button().addr;
		method_at(c, depth, civ3_button_create, next,
		          {label(8), 4, at(left, 200), at(top, 10), next_width, next_height, screen.addr, 0});
		images(next, sprites);
		method_at(c, depth, civ3_button_set_tooltip, next, {label(9)});
		virtual_at(c, depth, next, button_enable);
	}
	const uint32_t exit = screen.exit_button().addr;
	method_at(c, depth, civ3_button_create, exit,
	          {0, 2, at(left, 0x3de), at(top, 0x2da), rd32(c, globals::close_button_sprites + sprite_width),
	           rd32(c, globals::close_button_sprites + sprite_height), screen.addr, 0});
	images(exit, globals::close_button_sprites);
	method_at(c, depth, civ3_button_set_tooltip, exit, {label(2)});
	method_at(c, depth, civ3_surface_destruct, surface);
	return true;
}

namespace {

// The stream as _input reads it: getc's next byte of the buffer, else
// _filbuf's of the stream (0x00651083), and a byte but EOF given back with
// _ungetc_lk (0x0065109d).
struct StreamBytes {
	Cpu& c;
	uint32_t depth;
	uint32_t f;
	int32_t get() {
		const civ3::CrtFile file(c, f);
		file.cnt() -= 1;
		if (file.cnt() >= 0) {
			const uint32_t at = file.ptr();
			file.ptr() = at + 1;
			return rc::rd8(c.mem, at);
		}
		return static_cast<int32_t>(civ3::call_at(c, depth, civ3__filbuf, {f}));
	}
	void unget(int32_t ch) {
		if (ch != crt::scan::end) civ3::call_at(c, depth, civ3__ungetc_lk, {static_cast<uint32_t>(ch), f});
	}
};

// fscanf(f, "%s %d %d %d %d %d\n", name, ...) (0x00540820's call): the name's
// bytes as they are read, its terminator, and each number into its target,
// up to the first that does not convert or the stream's end; what is not
// read keeps what it held.
void read_score(Cpu& c, uint32_t depth, uint32_t f, uint32_t name, std::initializer_list<uint32_t> targets) {
	namespace scan = crt::scan;
	StreamBytes in{c, depth, f};
	crt::lock_stream(c, depth, f);
	struct Unlock {
		Cpu& c;
		uint32_t depth, f;
		~Unlock() { crt::unlock_stream(c, depth, f); }
	} unlock{c, depth, f};
	uint32_t at = name;
	const scan::Read word = scan::word(in, [&](uint8_t b) { rc::wr8(c.mem, at++, b); });
	if (!word.converted) return;
	rc::wr8(c.mem, at, 0);
	if (word.ended) return;
	for (const uint32_t target : targets) {
		scan::white(in);
		int32_t v;
		const scan::Read r = scan::decimal(in, v);
		if (!r.converted) return;
		rc::wr32(c.mem, target, static_cast<uint32_t>(v));
		if (r.ended) return;
	}
	scan::white_at_end(in);
}

} // namespace

void civ3::hall_of_fame::scores_write(Cpu& c, HallOfFame, int32_t victory, int32_t won) {
	// The calls are below the original's frame, which saves edi only around
	// the loop.
	constexpr uint32_t depth = 0x108, name_at = 0x100;
	const uint32_t f = direct_at<crt::fopen>(c, depth, gaddr<const char>(globals::str_high_scores),
	                                         gaddr<const char>(globals::str_append))
	                       .addr;
	const int32_t id = Field<int32_t>(c.mem, globals::screen_player);
	const Player p = player(c, static_cast<uint32_t>(id));
	std::string name = text(c, method_at(c, depth, civ3_player_leader_name, p.addr));
	for (char& ch : name)
		if (ch == ' ') ch = '_';
	const uint32_t buffer = c.esp - name_at;
	put(c, buffer, name);
	int32_t score;
	if (the_game(c).flags() & victory_point_flags) {
		score = p.victory_points()[0];
	} else {
		rc::fpush(c, static_cast<double>(p.score().get()));
		score = static_cast<int32_t>(direct_at<crt::_ftol>(c, depth));
	}
	const char* format = civ3::ptr(c, globals::str_high_score_format);
	const int32_t race = p.race(), difficulty = p.difficulty();
	const int n = std::snprintf(nullptr, 0, format, civ3::ptr(c, buffer), race, score, difficulty, victory, won);
	std::string line(static_cast<size_t>(n) + 1, '\0');
	std::snprintf(line.data(), line.size(), format, civ3::ptr(c, buffer), race, score, difficulty, victory, won); // raw: a host string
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
	const HighScore entry(c, c.esp - entry_at);
	entry.vtable() = globals::high_score_vtable;
	rc::wr8(c.mem, entry.name().addr, 0);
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
			if (const uint32_t first = list.first().get()) virtual_at(c, depth, first, 0, {1});
			list.first().set(list.cursor().get());
		}
	}
	const uint32_t f =
		direct_at<crt::fopen>(c, depth, gaddr<const char>(globals::str_high_scores), gaddr<const char>(globals::str_read))
			.addr;
	if (!f || CrtFile(c, f).flag() & CrtFile::eof) return;
	const uint32_t name = c.esp - name_at;
	do {
		read_score(c, reading, f, name,
		           {c.esp - race_at, c.esp - score_at, c.esp - difficulty_at, c.esp - victory_at, c.esp - won_at});
		std::string s = text(c, name);
		for (char& ch : s)
			if (ch == '_') ch = ' ';
		put(c, name, s);
		put(c, entry.name().addr, s);
		entry.race() = static_cast<int32_t>(rd32(c, c.esp - race_at));
		entry.score() = static_cast<int32_t>(rd32(c, c.esp - score_at));
		entry.difficulty() = static_cast<int32_t>(rd32(c, c.esp - difficulty_at));
		entry.victory() = static_cast<int32_t>(rd32(c, c.esp - victory_at));
		entry.won() = static_cast<int32_t>(rd32(c, c.esp - won_at));
		direct_at<scores_insert>(c, reading, hall.scores(), entry);
	} while (!(CrtFile(c, f).flag() & CrtFile::eof));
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
CIV3_THISCALL(campaign_entry_delete, 1) {
	const uint32_t self = c.ecx;
	civ3::call_method(c, civ3_campaign_entry_destruct, self);
	if (A(0) & 1) civ3::direct<civ3::crt::operator_delete>(c, civ3::gaddr<void>(self));
	return self;
}

// An entry's read (DataIO::read, slot 0xc) from `bytes`: its version's
// record, then the one of its fields from its name to its race, then, from
// version 1, its names'. The bytes read.
CIV3_THISCALL(campaign_entry_read, 1) {
	const civ3::CampaignEntry e(c, c.ecx);
	const uint32_t bytes = A(0);
	const auto read = [&](uint32_t first, uint32_t last, uint32_t last_size, uint32_t at) {
		e.io().set_block(c, first, last, last_size);
		return civ3::call_method(c, civ3_dataio_read, e.addr, {at});
	};
	const uint32_t version_at = e.addr + offsetof(civ3::CampaignEntryLayout, version);
	uint32_t n = read(version_at, version_at, 4, bytes);
	n += read(e.addr + offsetof(civ3::CampaignEntryLayout, name), e.addr + offsetof(civ3::CampaignEntryLayout, race), 4,
	          bytes + n);
	if (e.version() >= 1)
		n += read(e.addr + offsetof(civ3::CampaignEntryLayout, civilization_name),
		          e.addr + offsetof(civ3::CampaignEntryLayout, difficulty_name), 0x104, bytes + n);
	return n;
}
