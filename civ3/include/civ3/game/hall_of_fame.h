// The game's records of its players' best games (civ3/game/hall_of_fame.cpp,
// docs/re/exe-os.md, 3.9): the campaigns' record, .\CampaignRecord.hof, the
// best win of each of Conquests!' nine campaigns, which the Campaigns screen
// shows; and the high scores, HighScores.cv3, a line per game ended, which
// the Hall of Fame shows.
//
// The record is a static object (`campaign_record`), a DataIO whose
// records are "CMRC" and its entries' "GMRC" (docs/re/exe-os.md, 3.9): its
// file is the mapped file of its records, written whole each time, made at
// 1.1 times their size. Its entries are a std::vector of 0x348-byte
// objects, ten or more of them, the first `count` in use.
#pragma once

#include "civ3/engine/dataio.h"
#include "civ3/native.h"
#include "civ3/view.h"

namespace civ3 {

// A campaign's entry, a DataIO of three blocks, "GMRC" each: +0x1c, +0x20 to
// +0x13f and +0x140 to +0x347.
struct CampaignEntryLayout {
	embed<DataIO> io;                  // 0x000, "GMRC", globals::campaign_entry_vtable
	int32_t unknown_1c;                // 0x01c, 1 from clear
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
static_assert(offsetof(CampaignEntryLayout, unknown_1c) == 0x01c);
static_assert(offsetof(CampaignEntryLayout, name) == 0x020);
static_assert(offsetof(CampaignEntryLayout, campaign) == 0x124);
static_assert(offsetof(CampaignEntryLayout, score) == 0x128);
static_assert(offsetof(CampaignEntryLayout, unknown_12c) == 0x12c);
static_assert(offsetof(CampaignEntryLayout, civilization) == 0x130);
static_assert(offsetof(CampaignEntryLayout, difficulty) == 0x134);
static_assert(offsetof(CampaignEntryLayout, victory) == 0x138);
static_assert(offsetof(CampaignEntryLayout, race) == 0x13c);
static_assert(offsetof(CampaignEntryLayout, civilization_name) == 0x140);
static_assert(offsetof(CampaignEntryLayout, difficulty_name) == 0x244);
static_assert(sizeof(CampaignEntryLayout) == 0x348);

struct CampaignEntry : View<CampaignEntry, CampaignEntryLayout> {
	using View::View;
	CIV3_FIELDS(io, unknown_1c, name, campaign, score, unknown_12c, civilization, difficulty, victory, race,
	            civilization_name, difficulty_name)

	static constexpr uint32_t size = 0x348;
	// The score of an entry not won yet.
	static constexpr int32_t no_score = -1;
};

// The record's std::vector<CampaignEntry>.
struct CampaignEntriesLayout {
	uint8_t allocator;                 // 0x00, an empty class's byte
	uint8_t pad0[3];
	gaddr<CampaignEntry> first;        // 0x04
	gaddr<CampaignEntry> last;         // 0x08
	gaddr<CampaignEntry> end;          // 0x0c
};
static_assert(offsetof(CampaignEntriesLayout, first) == 0x04);
static_assert(offsetof(CampaignEntriesLayout, last) == 0x08);
static_assert(offsetof(CampaignEntriesLayout, end) == 0x0c);
static_assert(sizeof(CampaignEntriesLayout) == 0x10);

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
static_assert(offsetof(CampaignRecordLayout, unknown_1c) == 0x1c);
static_assert(offsetof(CampaignRecordLayout, count) == 0x20);
static_assert(offsetof(CampaignRecordLayout, entries) == 0x24);
static_assert(sizeof(CampaignRecordLayout) == 0x34);

struct CampaignRecord : View<CampaignRecord, CampaignRecordLayout> {
	using View::View;
	CIV3_FIELDS(io, unknown_1c, count, entries)

	// The number of the entries' vector, (last - first) / 0x348, or 0
	// without any, as the originals inline the vector's size().
	int32_t size() const {
		const CampaignEntries e = entries();
		if (!e.first()) return 0;
		return static_cast<int32_t>(e.last().get() - e.first().get()) / static_cast<int32_t>(CampaignEntry::size);
	}
	CampaignEntry entry(int32_t i) const {
		return {mem, entries().first().get() + static_cast<uint32_t>(i) * CampaignEntry::size};
	}
};

inline CampaignRecord the_campaign_record(const rc::Cpu& c) { return {c, globals::campaign_record}; }

// The Campaigns screen (globals::campaign_screen, Steam 0x009dc438), as far
// as its set-up reads and writes it.
struct CampaignScreenLayout {
	static constexpr bool partial = true;

	uint8_t pad0[0x574];
	uint8_t background[0x18];          // 0x0574, the background's sprite, 0x2c bytes, to its size:
	int32_t width;                     // 0x058c
	int32_t height;                    // 0x0590
	uint8_t background_rest[0x5a0 - 0x594];
	uint8_t exit_button[0x6d4];        // 0x05a0, each button's images at +0x654 to +0x65c
	uint8_t hall_of_fame_button[0x6d4]; // 0x0c74
	uint8_t next_images[3][0x2c];      // 0x1348, the Next button's sprites
	uint8_t next_button[0x6d4];        // 0x13cc
	uint8_t show_next;                 // 0x1aa0, the set-up's flag: the Hall of Fame and Next buttons
};
static_assert(offsetof(CampaignScreenLayout, width) == 0x058c);
static_assert(offsetof(CampaignScreenLayout, height) == 0x0590);
static_assert(offsetof(CampaignScreenLayout, exit_button) == 0x05a0);
static_assert(offsetof(CampaignScreenLayout, hall_of_fame_button) == 0x0c74);
static_assert(offsetof(CampaignScreenLayout, next_images) == 0x1348);
static_assert(offsetof(CampaignScreenLayout, next_button) == 0x13cc);
static_assert(offsetof(CampaignScreenLayout, show_next) == 0x1aa0);

struct CampaignScreen : View<CampaignScreen, CampaignScreenLayout> {
	using View::View;
	CIV3_FIELDS(background, width, height, background_rest, exit_button, hall_of_fame_button, next_images, next_button,
	            show_next)

	// A button's images, normal, highlighted and pressed [guess].
	static constexpr uint32_t button_images = 0x654;
};

// A high score as the Hall of Fame keeps it, 0x11c bytes, in a list by score.
struct HighScoreLayout {
	uint32_t vtable;                   // 0x000, globals::high_score_vtable
	char name[0x100];                  // 0x004, the leader's, '_' for each space in the file
	int32_t race;                      // 0x104
	int32_t score;                     // 0x108
	int32_t difficulty;                // 0x10c
	int32_t victory;                   // 0x110, the kind of the game's end (Game+0x48)
	int32_t won;                       // 0x114, 1 for a win of the player's
	uint32_t next;                     // 0x118, the next HighScore, or 0
};
static_assert(offsetof(HighScoreLayout, name) == 0x004);
static_assert(offsetof(HighScoreLayout, race) == 0x104);
static_assert(offsetof(HighScoreLayout, score) == 0x108);
static_assert(offsetof(HighScoreLayout, difficulty) == 0x10c);
static_assert(offsetof(HighScoreLayout, victory) == 0x110);
static_assert(offsetof(HighScoreLayout, won) == 0x114);
static_assert(offsetof(HighScoreLayout, next) == 0x118);
static_assert(sizeof(HighScoreLayout) == 0x11c);

struct HighScore : View<HighScore, HighScoreLayout> {
	using View::View;
	CIV3_FIELDS(vtable, name, race, score, difficulty, victory, won, next)
};

// The Hall of Fame's lists of high scores (Steam 0x00b4ee78 + 0x252c): the
// first, by score, and one more, which the read empties too. Each is a
// field, its first node and a cursor.
struct HighScoreListLayout {
	uint32_t unknown_0;                // 0x0
	gaddr<HighScore> first;            // 0x4
	gaddr<HighScore> cursor;           // 0x8
};
static_assert(offsetof(HighScoreListLayout, first) == 0x4);
static_assert(offsetof(HighScoreListLayout, cursor) == 0x8);
static_assert(sizeof(HighScoreListLayout) == 0xc);

struct HighScoreList : View<HighScoreList, HighScoreListLayout> {
	using View::View;
	CIV3_FIELDS(unknown_0, first, cursor)
};

struct HallOfFameLayout {
	static constexpr bool partial = true;

	uint8_t pad0[0x252c];
	embed<HighScoreList> scores;       // 0x252c
	embed<HighScoreList> others;       // 0x2538
};
static_assert(offsetof(HallOfFameLayout, scores) == 0x252c);
static_assert(offsetof(HallOfFameLayout, others) == 0x2538);

struct HallOfFame : View<HallOfFame, HallOfFameLayout> {
	using View::View;
	CIV3_FIELDS(scores, others)
};

namespace hall_of_fame {

// The record's constructor, before WinMain: its entries ten cleared ones,
// the campaigns' names read from text\Labels.txt's #CAMPAIGN_RECORD once,
// and the file made where it cannot be opened (create), but not read.
CampaignRecord record_construct(rc::Cpu& c, CampaignRecord record);
// The file made from what the folder of Conquests!' scenarios holds: an
// entry for each BIQ file whose name starts with a campaign's, not won
// yet, and the file written after each. Whether it added any.
bool record_create(rc::Cpu& c, CampaignRecord record);
// The entries cleared and read again from the file, or the file made. 1.
bool record_reload(rc::Cpu& c, CampaignRecord record);
// A win of the campaign `name` (the scenario's file name without its folder
// and extension): the record read again (or made), and the campaign's
// entry, if it has one, takes the win where its score weighed by its
// difficulty is not above the new one's; the file is then written. Whether
// the entry took it.
bool record_add(rc::Cpu& c, CampaignRecord record, int32_t campaign, gaddr<const char> name, int32_t civilization,
                int32_t score, int32_t difficulty, int32_t victory, int32_t race);
// The Campaigns screen set up: the record read again (or made), the
// background and the buttons, the Hall of Fame and Next ones only with
// `show_next`. 1.
bool screen_init(rc::Cpu& c, CampaignScreen screen, uint8_t show_next);

// The game's end appends a line to HighScores.cv3: the screen player's
// leader's name (its spaces '_'), race, score, difficulty, the end's kind
// and whether the player won.
void scores_write(rc::Cpu& c, HallOfFame hall, int32_t victory, int32_t won);
// The Hall of Fame's lists emptied, and the file's lines read into the
// first, by score, up to the end of the file (which stays open).
void scores_read(rc::Cpu& c, HallOfFame hall);

} // namespace hall_of_fame

} // namespace civ3

CIV3_NATIVE(thiscall, civ3::hall_of_fame::record_construct, campaign_record_construct);
CIV3_NATIVE(thiscall, civ3::hall_of_fame::record_create, campaign_record_create);
CIV3_NATIVE(thiscall, civ3::hall_of_fame::record_reload, campaign_record_reload);
CIV3_NATIVE(thiscall, civ3::hall_of_fame::record_add, campaign_record_add);
CIV3_NATIVE(thiscall, civ3::hall_of_fame::screen_init, campaign_screen_init);
CIV3_NATIVE(thiscall, civ3::hall_of_fame::scores_write, high_scores_write);
CIV3_NATIVE(thiscall, civ3::hall_of_fame::scores_read, high_scores_read);
