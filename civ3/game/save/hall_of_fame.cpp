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
// writes it, which the host's formatting does for a string and integers;
// the Hall of Fame reads it (civ3/ui/screens/hall_of_fame_screen.cpp).
//
// The locals whose addresses go to the callees are frame locals made and
// ended where the originals make and end them (the entries, the mapped
// files, the text reader); a write's mapped file, which the originals make
// in the caller's frame around each write, is the write's own. What else
// the frames hold nothing reads: the copies of the file names that the
// create makes before it compares them, and the find data.

#include "civ3/engine/saved_fields.h"
#include "civ3/engine/state.h"
#include "civ3/raw.h"
#include "civ3/text.h"
#include "civ3/game/image_strings.h"
#include "civ3/image_strings.h"
#include "civ3/game/interface.h"
#include "civ3/engine/dataio.h"
#include "civ3/engine/files.h"
#include "civ3/engine/text.h"
#include "civ3/globals.h"
#include "civ3/game/hall_of_fame.h"
#include "civ3/game/campaign_entries.h"
#include "civ3/game/source_literals.h"
#include "civ3/exe_names.h"
#include "civ3/classes.h"

#include "civ3/crt/runtime.h"
#include "civ3/game/biq/civilization.h"
#include "civ3/game/biq/difficulty.h"
#include "civ3/game/game.h"
#include "civ3/game/paths.h"
#include "civ3/game/player.h"
#include "civ3/game/scenario.h"
#include "platform/file.h"
#include "civ3/game/state.h"

#include <cstdio>
#include <cstring>
#include <string>
#include <string_view>

namespace civ3::image_strings {
namespace {

CIV3_GLOBAL_INIT(campaign_record_file, campaign_record_file, const char*, str_campaign_record_file_text.ptr());
CIV3_GLOBAL_INIT(scenario_extension, scenario_extension, const char*, str_scenario_extensions_2.ptr());

} // namespace
} // namespace civ3::image_strings

namespace {
namespace source_literals {

CIV3_LITERAL(float_0_6, float, 0x1.3333340000000p-1f);
CIV3_LITERAL(float_0_8, float, 0x1.99999a0000000p-1f);
CIV3_LITERAL(float_1_2, float, 0x1.3333340000000p+0f);
CIV3_LITERAL(float_1_6, float, 0x1.99999a0000000p+0f);
CIV3_LITERAL(float_1_8, float, 0x1.cccccc0000000p+0f);
CIV3_STRING(str_append, "a");
CIV3_STRING(str_campaign_record, "CAMPAIGN_RECORD");
CIV3_STRING(str_cmrc, "CMRC");
CIV3_STRING(str_high_score_format, "%s %d %d %d %d %d\n");
CIV3_LITERAL(str_high_scores, char[16], "HighScores.cv3");

} // namespace source_literals
} // namespace

namespace {

namespace crt = civ3::crt;
namespace engine = civ3::engine;
namespace file = platform::file;

using civ3::CampaignEntry;
using civ3::CampaignRecord;
using civ3::MappedFile;
std::string text(const char* a) { return std::string(civ3::cstr::view(a)); }

// strcpy's: the bytes and the NUL.
void put(char* to, std::string_view s) { civ3::cstr::copy(to, s); }

const char* record_file() { return civ3::image_strings::campaign_record_file(); }

// The vector made `target` entries long: copies of `fill` added at its end,
// or the entries past `target` erased (vector::resize, inlined). Every fill
// is entry_at's, whose DataIO's last_error the constructor leaves as the
// frame held it, so each entry's is a copy of a frame's that nothing set,
// moved with the entry where the insert grows the vector: nothing reads it
// (shadow_known.cpp's campaign_last_error).
void resize(CampaignRecord* record, int32_t target, CampaignEntry* fill) {
	civ3::CampaignEntries* entries = &record->entries;
	if (record->size() < target) {
		civ3::CampaignEntry* last = record->entries.last;
		entries->insert(last, static_cast<uint32_t>(target - record->size()), fill);

	} else if (record->size() > target) {
		entries->erase(record->entry(target), entries->last);
	}
}

// The record's size in bytes, through its vtable, as the file's: 1.1 times
// it, truncated.
uint32_t file_size(civ3::GameState& rules_state, CampaignRecord* record) {
	const int32_t size = static_cast<int32_t>(static_cast<::civ3::DataIO*>(record)->record_size(rules_state));
	return static_cast<uint32_t>(
		civ3::ftol(static_cast<double>(size) * static_cast<double>(::civ3::source_literals::float_1_1.get())));
}

// The record read from its file through `mapped`, or the file made where it
// cannot be opened.
void read_or_create(civ3::GameState& rules_state, CampaignRecord* record, MappedFile* mapped) {
	uint8_t* const view = mapped->open(record_file(), 1u);
	if (!view) {
		record->create(rules_state);
		return;
	}
	static_cast<::civ3::DataIO*>(record)->read(rules_state, view);
	mapped->close();
}

// The file made anew through a mapped file and the record written into it.
void write_file(civ3::GameState& rules_state, CampaignRecord* record) {
	civ3::ZeroFilled<MappedFile> mapped;
	const uint32_t size = file_size(rules_state, record);
	uint8_t* const view =
		mapped->create(record_file(), size, 1u);
	static_cast<::civ3::DataIO*>(record)->write(rules_state, view);
	mapped->close();
}

// The campaigns' labels of #CAMPAIGN_RECORD (Labels.txt), 0x104 bytes each:
// the screen's texts, then from the tenth the campaigns' names, which a
// scenario's file name starts with.
constexpr uint32_t label_size = 0x104, label_count = 19, first_campaign = 10, campaigns = 9;
CIV3_GLOBAL(campaign_labels_loaded, campaign_labels_loaded, uint8_t);

char* label(civ3::GameState& rules_state, uint32_t i) { return rules_state.campaign_labels[static_cast<int32_t>(i)].ptr(); }

// The score weighed by the difficulty, as the original's switch: twice it,
// 1.8, 1.6, 1.4, 1.2, as it is and 0.8 times it from the hardest down, 0.6
// times it for the first and any other, truncated.
int32_t weighed(uint32_t, int32_t score, int32_t difficulty) {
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
char* difficulty_name(civ3::GameState& rules_state, int32_t i) {
	return rules_state.scenario.difficulties[static_cast<uint32_t>(i)].name.ptr();
}
const char* civilization_noun(civ3::GameState& rules_state, int32_t i) {
	::civ3::biq::Civilization& civ = rules_state.scenario.civilizations[static_cast<uint32_t>(i)];
	return civ.get_noun();
}

// Game::flags under which a player's score is its victory points
// [guess: victory point scoring's].
constexpr uint32_t victory_point_flags = 0x26000;

} // namespace

// The record: no entries, then the least of them, each a copy of a cleared
// entry; the labels read once; "CMRC"; the least again, emptied; and the
// file made where it is not there.
civ3::CampaignRecord::CampaignRecord(civ3::GameState& rules_state) {
	using namespace civ3::hall_of_fame;
	CampaignRecord* record = this;
	CampaignEntries* entries = &record->entries;
	{
		CampaignEntry fill_storage;
		CampaignEntry* fill = &fill_storage;
		fill->set_fourcc(::civ3::source_literals::str_gmrc.ptr());
		entries->resize(CampaignEntries::least, fill);
	}
	ZeroFilled<MappedFile> mapped_storage;
	MappedFile* mapped = mapped_storage.get();
	if (!campaign_labels_loaded()) {
		ZeroFilled<TextReader> reader_storage(label_size);
		TextReader* reader = reader_storage.get();
		const char* const labels = image_strings::labels_file();
		char* const path = paths::resolve_before_scenario(labels, true);
		if (!reader->open(path, ::source_literals::str_campaign_record.ptr())) {
			// lstrcpynA's: at most 0x103 bytes and a NUL. read_line is called
			// below lstrcpynA's count, which the original pushes first.
			for (uint32_t i = 0; i < label_count; ++i) {
				char* const line = reader->read_line();
				const std::string s = text(line);
				put(label(rules_state, i), std::string_view(s).substr(0, label_size - 1));
			}
		}
		reader->close();
		campaign_labels_loaded() = 1;
	}
	record->fourcc = civ3::record_code(reinterpret_cast<const uint8_t*>(::source_literals::str_cmrc.get()), true);
	entries->erase(entries->first, entries->last);
	{
		CampaignEntry empty_storage;
		resize(record, CampaignEntries::least, &empty_storage);
	}
	record->unknown_1c = 0;
	record->count = 0;
	if (mapped->open(record_file(), 1u))
		mapped->close();
	else
		record->create(rules_state);
}

bool civ3::CampaignRecord::create(civ3::GameState& rules_state) {
	CampaignRecord* record = this;
	// The calls are below a frame of their own (the original's is a dword
	// deeper once the search has found a file).
	// The pattern: the folder of Conquests!' scenarios (0x00593f30's
	// constant), "*." and the extension, in the game's temporary string.
	put(civ3::temp_str().ptr(), text(::civ3::source_literals::str_conquests_folder.ptr()) + text(::civ3::source_literals::str_any_extension.ptr()) +
	        text(::civ3::image_strings::scenario_extension()));
	file::Entry found;
	file::Found first = file::find_first(civ3::cstr::view((civ3::temp_str().ptr())));
	if (first.error != file::Error::none) return false;
	found = first.entry;
	bool added = false;
	do {
		const std::string& name = found.name;
		bool known = false;
		for (int32_t i = 0; i < record->count && !known; ++i)
			known = record->entry(i)->name_text() == name;
		if (known) continue;
		CampaignEntry e_storage;
		CampaignEntry* e = &e_storage;
		// The name without its folder and extension, where its last '.'
		// comes after the folder; else the whole name.
		const size_t slash = name.rfind('\\');
		const size_t base = slash == std::string::npos ? 0 : slash + 1;
		const size_t dot = name.rfind('.');
		put(e->name.ptr(), dot != std::string::npos && dot > base ? name.substr(base, dot - base) : name);
		bool campaign = false;
		const std::string entry_name = e->name_text();
		for (uint32_t i = first_campaign; i < first_campaign + campaigns; ++i) {
			const std::string l = text(label(rules_state, i));
			campaign = campaign || std::string_view(entry_name).starts_with(l);
		}
		if (campaign) {
			e->score = CampaignEntry::no_score;
			e->campaign = 1;
			if (record->size() <= record->count) {
				CampaignEntry empty_storage;
				resize(record, record->count + 10, &empty_storage);
			}
			const int32_t k = record->count;
			record->count = k + 1;
			CampaignEntry* to = record->entry(k);
			to->assign(e);
			write_file(rules_state, record);
			added = true;
		}
	} while (file::find_next(first.search, found));
	return added;
}

bool civ3::CampaignRecord::reload(civ3::GameState& rules_state) {
	CampaignRecord* record = this;
	ZeroFilled<MappedFile> mapped_storage;
	MappedFile* mapped = mapped_storage.get();
	// The entries erased (erase(first, last), inlined): the copy of none of
	// them to the first, and what is left destroyed.
	CampaignEntries* entries = &record->entries;
	civ3::CampaignEntry* last = entries->last;
	CampaignEntry* kept = game::campaign_entries_copy(last, last, entries->first);
	entries->destroy(kept, last);
	entries->last = kept;
	{
		CampaignEntry empty_storage;
		resize(record, CampaignEntries::least, &empty_storage);
	}
	record->unknown_1c = 0;
	record->count = 0;
	read_or_create(rules_state, record, mapped);
	return true;
}

bool civ3::CampaignRecord::add(civ3::GameState& rules_state, int32_t campaign, const char* name, int32_t civilization, int32_t score, int32_t difficulty, int32_t victory, int32_t race) {
	CampaignRecord* record = this;
	CampaignEntry won_storage;
	constexpr uint32_t depth = 0x380;
	CampaignEntry* won = &won_storage;
	won->set_fourcc(::civ3::source_literals::str_gmrc.ptr());
	won->campaign = campaign;
	put(won->name.ptr(), text(name));
	won->civilization = civilization;
	won->score = score;
	put(won->difficulty_name.ptr(), text(difficulty_name(rules_state, difficulty)));
	put(won->civilization_name.ptr(), text(civilization_noun(rules_state, civilization)));
	const int32_t weight = weighed(depth, score, difficulty);
	{
		ZeroFilled<MappedFile> mapped;
		record->clear();
		read_or_create(rules_state, record, mapped.get());
	}
	int32_t i = 0;
	const std::string won_name = won->name_text();
	while (i < record->count && record->entry(i)->name_text() != won_name) ++i;
	CampaignEntry* e = record->entry(i);
	// The campaign's entry takes the win where its own weighs no more.
	const auto old_weight = [&] {
		return civ3::hall_of_fame::score(e->score, e->difficulty);
	};
	if (i >= record->count || old_weight() > weight) return false;
	e->score = score;
	e->civilization = civilization;
	e->race = race;
	e->victory = victory;
	e->difficulty = difficulty;
	// Names that the scenario left empty are asked for again: the
	// difficulty's by the entry's own, which is the first.
	if (won->difficulty_name.empty())
		won->difficulty_name.assign(text(difficulty_name(rules_state, won->difficulty)));
	e->difficulty_name.assign(won->difficulty_name_text());
	if (won->civilization_name.empty())
		won->civilization_name.assign(text(civilization_noun(rules_state, won->civilization)));
	e->civilization_name.assign(won->civilization_name_text());
	write_file(rules_state, record);
	return true;
}

void civ3::CampaignRecord::read_file(civ3::GameState& rules_state) {
	CampaignRecord* record = this;
	ZeroFilled<MappedFile> mapped;
	record->entries.reset();
	record->unknown_1c = 0;
	record->count = 0;
	read_or_create(rules_state, record, mapped.get());
}

void civ3::hall_of_fame::scores_write(civ3::GameState& rules_state, void*, int32_t victory, int32_t won) {
	civ3::FixedString<0x100> buffer_storage{};
	// The calls are below the original's frame, which saves edi only around
	// the loop.
	civ3::CrtFile* const f = crt::fopen(::source_literals::str_high_scores.ptr(), ::source_literals::str_append.ptr())
	                       ;
	const int32_t id = civ3::game::the_interface().screen_player();
	Player* p = player(rules_state, static_cast<uint32_t>(id));
	std::string name = text(p->leader_name(rules_state));
	for (char& ch : name)
		if (ch == ' ') ch = '_';
	buffer_storage.assign(name);
	int32_t score;
	if (rules_state.game.flags & victory_point_flags) {
		score = p->victory_points[0];
	} else {
		score = civ3::ftol(static_cast<double>(p->score));
	}
	const char* format = ::source_literals::str_high_score_format.get();
	const int32_t race = p->race, difficulty = p->difficulty;
	const int n = std::snprintf(nullptr, 0, format, buffer_storage.data(), race, score, difficulty, victory, won);
	std::string line(static_cast<size_t>(n) + 1, '\0');
	std::snprintf(line.data(), line.size(), format, buffer_storage.data(), race, score, difficulty, victory, won); // raw: a host string
	line.pop_back();
	crt::lock_stream(static_cast<CrtFile*>(f));
	crt::put_text(static_cast<CrtFile*>(f), line);
	crt::unlock_stream(static_cast<CrtFile*>(f));
	crt::fclose(static_cast<CrtFile*>(f));
}

int32_t civ3::hall_of_fame::score(int32_t score, int32_t difficulty) { return weighed(0, score, difficulty); }

// Whether every campaign of the record, read again, is won: its score weighed
// by its difficulty at least 1. None where the read fails.
bool civ3::CampaignRecord::all_won(civ3::GameState& rules_state) {
	CampaignRecord* record = this;
	if (!record->reload(rules_state)) return false;
	const int32_t n = record->count;
	for (int32_t i = 0; i < n; ++i)
		if (weighed(0, record->entry(i)->score, record->entry(i)->difficulty) < 1) return false;
	return true;
}

// An entry's scalar deleting destructor, slot 0 of its vtable.
civ3::DataIO* civ3::CampaignEntry::delete_this(uint32_t flags) {
	CampaignEntry* entry = this;
	entry->~CampaignEntry();
	if (flags & 1) crt::operator_delete(entry);
	return entry;
}
// An entry's read (DataIO::read_slot, slot 0xc) from `bytes`: its version's
// record, then the one of its fields from its name to its race, then, from
// version 1, its names'. The bytes read.
uint32_t civ3::CampaignEntry::read(civ3::GameState&, void* a0) {
	civ3::CampaignEntry* e = this;
	uint8_t* const bytes = static_cast<uint8_t*>(a0);
	const auto read = [&](const civ3::SavedRange<civ3::CampaignEntry>& r, uint8_t* at) {
		return read_saved_record(e, e, r, civ3::raw_bytes(at));
	};
	uint32_t n = read(civ3::campaign_entry_version, bytes);
	n += read(civ3::campaign_entry_fields, bytes + static_cast<int32_t>(n));
	if (e->version >= 1) n += read(civ3::campaign_entry_names, bytes + static_cast<int32_t>(n));
	return n;
}
