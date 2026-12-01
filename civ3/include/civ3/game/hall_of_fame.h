#pragma once

#include "civ3/engine/dataio.h"
#include "civ3/engine/flc.h"
#include "civ3/engine/pcx.h"
#include "civ3/engine/files.h"
#include "civ3/exe_names.h"
#include "civ3/by_value.h"
#include "civ3/classes.h"
#include "civ3/text.h"

#include <string>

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

struct GameState;

// A campaign's entry, a DataIO of three blocks, "GMRC" each: +0x1c, +0x20 to
// +0x13f and +0x140 to +0x347.
struct CampaignEntry : DataIO {
	// The DataIO base: 0x000, "GMRC", globals::campaign_entry_vtable
	const DataIO& io() const { return *this; }
	CampaignEntry();
	CampaignEntry(const CampaignEntry& src);
	Vtable dataio_class() const override;
	DataIO* delete_this(uint32_t) override;
	uint32_t write(GameState&, void*) override;
	uint32_t read(GameState&, void*) override;
	uint32_t record_size(GameState&) override;
	// Its format: 1 or more where its record holds the names (CampaignEntry::read).
	int32_t version;                   // 0x01c, 1 from clear
	FixedString<0x104> name;           // 0x020, the scenario's file name without its folder and extension
	int32_t campaign;                  // 0x124, the scenario's GAME unknown_1b94 when it was won; 1 as create makes it
	int32_t score;                     // 0x128, the score won with; -1 as create makes it, for none
	int32_t unknown_12c;               // 0x12c, 0 from clear; nothing else writes it
	int32_t civilization;              // 0x130, a RACE record's index
	int32_t difficulty;                // 0x134, a DIFF record's index
	int32_t victory;                   // 0x138, the kind of the win (Game+0x48)
	int32_t race;                      // 0x13c, the RACE record's index again
	FixedString<0x104> civilization_name; // 0x140, its noun
	FixedString<0x104> difficulty_name; // 0x244
	CIV3_FIELDS(io, version, name, campaign, score, unknown_12c, civilization, difficulty, victory, race,
	            civilization_name, difficulty_name)
	CIV3_SAVE_FIELDS((version, 0x1c, 0x4), (name, 0x20, 0x104), (campaign, 0x124, 0x4), (score, 0x128, 0x4),
	                 (unknown_12c, 0x12c, 0x4), (civilization, 0x130, 0x4), (difficulty, 0x134, 0x4), (victory, 0x138, 0x4),
	                 (race, 0x13c, 0x4), (civilization_name, 0x140, 0x104), (difficulty_name, 0x244, 0x104))

	static const uint32_t size;
	// The score of an entry not won yet.
	static constexpr int32_t no_score = -1;

	uint32_t clear();
	CampaignEntry* assign(CampaignEntry* from);
	uint32_t set_fourcc(const char* text);
	// Each text field read as a C string across the entry's members to its end,
	// up to the first zero byte (stopping at the entry's end where no NUL follows).
	std::string name_text() const;
	std::string civilization_name_text() const;
	std::string difficulty_name_text() const;
};
inline constexpr uint32_t CampaignEntry::size = sizeof(CampaignEntry);

// An entry's three blocks: its version, its fields from its name to its
// race, and its two names.
inline constexpr SavedRange<CampaignEntry> campaign_entry_version = CIV3_SAVED(CampaignEntry, version, version);
inline constexpr SavedRange<CampaignEntry> campaign_entry_fields = CIV3_SAVED(CampaignEntry, name, race);
inline constexpr SavedRange<CampaignEntry> campaign_entry_names =
	CIV3_SAVED(CampaignEntry, civilization_name, difficulty_name);

// The record's std::vector<CampaignEntry>.
struct CampaignEntries {
	// Empty, as the record's constructor inlines it.
	CampaignEntries();
	// Each entry destroyed (its slot 0 with 0), then the storage freed.
	~CampaignEntries();
	CampaignEntries(const CampaignEntries&) = delete;
	CampaignEntries& operator=(const CampaignEntries&) = delete;

	uint8_t allocator;                 // 0x00, an empty class's byte
	uint8_t pad0[3];
	CampaignEntry* first;        // 0x04
	CampaignEntry* last;         // 0x08
	CampaignEntry* end;          // 0x0c
	CIV3_FIELDS(allocator, first, last, end)

	// The entries a record keeps at least.
	static constexpr uint32_t least = 10;

	void destroy(CampaignEntry* first, CampaignEntry* last);
	int32_t size();
	void insert(CampaignEntry* pos, uint32_t n, CampaignEntry* value);
	CampaignEntry* erase(CampaignEntry* first, CampaignEntry* last);
	void resize(uint32_t n, CampaignEntry* value);
	void reset();
};

// The record, 0x34 bytes: a DataIO of two blocks, "CMRC" each, +0x1c and
// +0x20, then its entries' records.
struct CampaignRecord : DataIO {
	// The DataIO base: 0x00, "CMRC", globals::campaign_record_vtable
	const DataIO& io() const { return *this; }
	// The record's constructor, before WinMain: its entries ten cleared ones,
	// the campaigns' names read from text\Labels.txt's #CAMPAIGN_RECORD once,
	// and the file made where it cannot be opened (create), but not read. Its
	// destructor, at the exit, is its entries' and its DataIO's.
	explicit CampaignRecord(GameState&);
	Vtable dataio_class() const override;
	DataIO* delete_this(uint32_t) override;
	uint32_t write(GameState&, void*) override;
	uint32_t read(GameState&, void*) override;
	uint32_t record_size(GameState&) override;
	int32_t unknown_1c;                // 0x1c, 0 from clear
	int32_t count;                     // 0x20, the entries in use
	CampaignEntries entries;    // 0x24
	CIV3_FIELDS(io, unknown_1c, count, entries)
	CIV3_SAVE_FIELDS((unknown_1c, 0x1c, 0x4), (count, 0x20, 0x4))

	// The number of the entries' vector, (last - first) / 0x348, or 0
	// without any, as the originals inline the vector's size().
	int32_t size() {
		CampaignEntries* e = &entries;
		if (!e->first) return 0;
		return static_cast<int32_t>(e->last - e->first);
	}
	CampaignEntry* entry(int32_t i) const {
		return &entries.first[i];
	}

	uint32_t clear();

	// The file made from what the folder of Conquests!' scenarios holds: an
	// entry for each BIQ file whose name starts with a campaign's, not won
	// yet, and the file written after each. Whether it added any.
	bool create(GameState&);
	// The entries cleared and read again from the file, or the file made. 1.
	bool reload(GameState&);
	// A win of the campaign `name` (the scenario's file name without its folder
	// and extension): the record read again (or made), and the campaign's
	// entry, if it has one, takes the win where its score weighed by its
	// difficulty is not above the new one's; the file is then written. Whether
	// the entry took it.
	bool add(GameState&, int32_t campaign, const char* name, int32_t civilization, int32_t score, int32_t difficulty, int32_t victory, int32_t race);
	// The record cleared and read again through a mapped file of its own, or
	// the file made, as the Campaigns screen's set-up reads it.
	void read_file(GameState&);
	bool all_won(GameState&);
};

// The record's two blocks, of a dword each.
inline constexpr SavedRange<CampaignRecord> campaign_record_first = CIV3_SAVED(CampaignRecord, unknown_1c, unknown_1c);
inline constexpr SavedRange<CampaignRecord> campaign_record_count = CIV3_SAVED(CampaignRecord, count, count);

namespace hall_of_fame {

// A campaign's score weighed by its difficulty (cdecl), and whether every
// campaign of the record is won.
int32_t score(int32_t score, int32_t difficulty);

// The game's end appends a line to HighScores.cv3: the screen player's
// leader's name (its spaces '_'), race, score, difficulty, the end's kind
// and whether the player won.
// Its first argument, the Hall of Fame, is unread.
void scores_write(GameState&, void* hall, int32_t victory, int32_t won);

} // namespace hall_of_fame

} // namespace civ3

