#pragma once

#include "civ3/guest/virtual.h"
#include "civ3/engine/dataio.h"
#include "civ3/engine/flc.h"
#include "civ3/engine/pcx.h"
#include "civ3/engine/files.h"
#include "civ3/guest/override.h"
#include "civ3/guest/native.h"
#include "civ3/guest/view.h"

// The game's records of its players' best games
// (civ3/game/hall_of_fame.cpp): the campaigns' record, .\CampaignRecord.hof,
// the best win of each of Conquests!' nine campaigns, which the Campaigns
// screen shows; and the high scores, HighScores.cv3, a line per game ended,
// which the Hall of Fame shows.
//
// The record is a static object (`campaign_record`), a DataIO whose
// records are "CMRC" and its entries' "GMRC": its
// file is the mapped file of its records, written whole each time, made at
// 1.1 times their size. Its entries are a std::vector of 0x348-byte
// objects, ten or more of them, the first `count` in use.
namespace civ3 {

// A campaign's entry, a DataIO of three blocks, "GMRC" each: +0x1c, +0x20 to
// +0x13f and +0x140 to +0x347.
struct CampaignEntryLayout {
	embed<DataIO> io;                  // 0x000, "GMRC", globals::campaign_entry_vtable
	// Its format: 1 or more where its record holds the names (campaign_entry_read).
	int32_t version;                   // 0x01c, 1 from clear
	char name[0x104];                  // 0x020, the scenario's file name without its folder and extension
	int32_t campaign;                  // 0x124, the scenario's GAME unknown_1b94 when it was won; 1 as create makes it
	int32_t score;                     // 0x128, the score won with; -1 as create makes it, for none
	int32_t unknown_12c;               // 0x12c, 0 from clear; nothing else writes it
	int32_t civilization;              // 0x130, a RACE record's index
	int32_t difficulty;                // 0x134, a DIFF record's index
	int32_t victory;                   // 0x138, the kind of the win (Game+0x48)
	int32_t race;                      // 0x13c, the RACE record's index again
	char civilization_name[0x104];     // 0x140, its noun
	char difficulty_name[0x104];       // 0x244
};
struct CampaignEntry : View<CampaignEntry, CampaignEntryLayout> {
	using View::View;
	CIV3_FIELDS(io, version, name, campaign, score, unknown_12c, civilization, difficulty, victory, race,
	            civilization_name, difficulty_name)
	CIV3_SAVE_FIELDS((version, 0x1c, 0x4), (name, 0x20, 0x104), (campaign, 0x124, 0x4), (score, 0x128, 0x4),
	                 (unknown_12c, 0x12c, 0x4), (civilization, 0x130, 0x4), (difficulty, 0x134, 0x4), (victory, 0x138, 0x4),
	                 (race, 0x13c, 0x4), (civilization_name, 0x140, 0x104), (difficulty_name, 0x244, 0x104))

	CIV3_VIRTUAL(delete_instance, DataIO::scalar_deleting_destructor, void(uint32_t))

	static constexpr uint32_t size = sizeof(CampaignEntryLayout);
	// The score of an entry not won yet.
	static constexpr int32_t no_score = -1;
};

// An entry's three blocks: its version, its fields from its name to its
// race, and its two names.
inline constexpr SavedRange<CampaignEntry> campaign_entry_version = CIV3_SAVED(CampaignEntry, version, version);
inline constexpr SavedRange<CampaignEntry> campaign_entry_fields = CIV3_SAVED(CampaignEntry, name, race);
inline constexpr SavedRange<CampaignEntry> campaign_entry_names =
	CIV3_SAVED(CampaignEntry, civilization_name, difficulty_name);

// The record's std::vector<CampaignEntry>.
struct CampaignEntriesLayout {
	uint8_t allocator;                 // 0x00, an empty class's byte
	uint8_t pad0[3];
	gaddr<CampaignEntry> first;        // 0x04
	gaddr<CampaignEntry> last;         // 0x08
	gaddr<CampaignEntry> end;          // 0x0c
};
struct CampaignEntries : View<CampaignEntries, CampaignEntriesLayout> {
	using View::View;
	CIV3_FIELDS(allocator, first, last, end)

	// The entries a record keeps at least.
	static constexpr uint32_t least = 10;
};

// The record, 0x34 bytes: a DataIO of two blocks, "CMRC" each, +0x1c and
// +0x20, then its entries' records.
struct CampaignRecordLayout {
	embed<DataIO> io;                  // 0x00, "CMRC", globals::campaign_record_vtable
	int32_t unknown_1c;                // 0x1c, 0 from clear
	int32_t count;                     // 0x20, the entries in use
	embed<CampaignEntries> entries;    // 0x24
};
struct CampaignRecord : View<CampaignRecord, CampaignRecordLayout> {
	using View::View;
	CIV3_FIELDS(io, unknown_1c, count, entries)
	CIV3_SAVE_FIELDS((unknown_1c, 0x1c, 0x4), (count, 0x20, 0x4))

	// The number of the entries' vector, (last - first) / 0x348, or 0
	// without any, as the originals inline the vector's size().
	int32_t size() const {
		const CampaignEntries e = entries();
		if (!e.first()) return 0;
		return e.last().get().elements_since(e.first().get());
	}
	CampaignEntry entry(int32_t i) const {
		return entries().first()[static_cast<uint32_t>(i)];
	}
};

// The record's two blocks, of a dword each.
inline constexpr SavedRange<CampaignRecord> campaign_record_first = CIV3_SAVED(CampaignRecord, unknown_1c, unknown_1c);
inline constexpr SavedRange<CampaignRecord> campaign_record_count = CIV3_SAVED(CampaignRecord, count, count);

CIV3_GLOBAL(the_campaign_record, campaign_record, CampaignRecord);

namespace hall_of_fame {

// The record's constructor, before WinMain: its entries ten cleared ones,
// the campaigns' names read from text\Labels.txt's #CAMPAIGN_RECORD once,
// and the file made where it cannot be opened (create), but not read.
CampaignRecord record_construct(CampaignRecord record);
// Its destructor at the exit: each entry destroyed through its slot 0 (with
// 0), the entries' storage freed, then the record's DataIO.
void record_destruct(CampaignRecord record);
// The file made from what the folder of Conquests!' scenarios holds: an
// entry for each BIQ file whose name starts with a campaign's, not won
// yet, and the file written after each. Whether it added any.
bool record_create(CampaignRecord record);
// The entries cleared and read again from the file, or the file made. 1.
bool record_reload(CampaignRecord record);
// A win of the campaign `name` (the scenario's file name without its folder
// and extension): the record read again (or made), and the campaign's
// entry, if it has one, takes the win where its score weighed by its
// difficulty is not above the new one's; the file is then written. Whether
// the entry took it.
bool record_add(CampaignRecord record, int32_t campaign, gaddr<const char> name, int32_t civilization, int32_t score, int32_t difficulty, int32_t victory, int32_t race);
// The record cleared and read again through `mapped`, its caller's local,
// or the file made, as the Campaigns screen's set-up reads it.
void record_read(CampaignRecord record, MappedFile mapped);
// A campaign's score weighed by its difficulty (cdecl), and whether every
// campaign of the record is won.
int32_t score(int32_t score, int32_t difficulty);
bool record_all_won(CampaignRecord record);

// The game's end appends a line to HighScores.cv3: the screen player's
// leader's name (its spaces '_'), race, score, difficulty, the end's kind
// and whether the player won.
// Its first argument, the Hall of Fame, is unread.
void scores_write(gaddr<void> hall, int32_t victory, int32_t won);

} // namespace hall_of_fame

} // namespace civ3

namespace civ3::game {

CampaignEntry campaign_entry_delete(CampaignEntry entry, uint32_t flags);
uint32_t campaign_entry_read(civ3::CampaignEntry e, gaddr<uint8_t> bytes);

} // namespace civ3::game
