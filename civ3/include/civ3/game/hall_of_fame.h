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
#pragma once

#include "civ3/guest/virtual.h"

#include "civ3/engine/dataio.h"
#include "civ3/engine/flc.h"
#include "civ3/engine/pcx.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/scroll_bar.h"
#include "civ3/guest/override.h"
#include "civ3/guest/native.h"
#include "civ3/guest/view.h"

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
static_assert(offsetof(CampaignEntryLayout, version) == 0x01c);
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
	CIV3_FIELDS(io, version, name, campaign, score, unknown_12c, civilization, difficulty, victory, race,
	            civilization_name, difficulty_name)

	CIV3_VIRTUAL(delete_instance, DataIO::scalar_deleting_destructor, void(uint32_t))

	static constexpr uint32_t size = 0x348;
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

// The record's two blocks, of a dword each.
inline constexpr SavedRange<CampaignRecord> campaign_record_first = CIV3_SAVED(CampaignRecord, unknown_1c, unknown_1c);
inline constexpr SavedRange<CampaignRecord> campaign_record_count = CIV3_SAVED(CampaignRecord, count, count);

CIV3_GLOBAL(the_campaign_record, campaign_record, CampaignRecord);

// The Campaigns screen (globals::campaign_screen, 0x009b9c40; vtables
// campaign_screen_vtable and campaign_screen_part_vtable), as far as its
// functions read and write it.
struct CampaignScreenLayout {
	static constexpr bool partial = true;

	embed<Form> form;                  // 0x0000
	embed<Sprite> background;          // 0x0574
	embed<Button> exit_button;         // 0x05a0
	embed<Button> hall_of_fame_button; // 0x0c74
	embed<Sprite> next_images[3];      // 0x1348, the Next button's sprites
	embed<Button> next_button;         // 0x13cc
	uint8_t show_next;                 // 0x1aa0, the set-up's flag: the Hall of Fame and Next buttons
	uint8_t pad1[3];
	int32_t result;                    // 0x1aa4, the show's: 1 where Next closed it
	char next_path[0x104];             // 0x1aa8, campaign_path: the next campaign's file, which Next plays
};
static_assert(offsetof(CampaignScreenLayout, background) == 0x0574);
static_assert(offsetof(CampaignScreenLayout, exit_button) == 0x05a0);
static_assert(offsetof(CampaignScreenLayout, hall_of_fame_button) == 0x0c74);
static_assert(offsetof(CampaignScreenLayout, next_images) == 0x1348);
static_assert(offsetof(CampaignScreenLayout, next_button) == 0x13cc);
static_assert(offsetof(CampaignScreenLayout, show_next) == 0x1aa0);
static_assert(offsetof(CampaignScreenLayout, result) == 0x1aa4);
static_assert(offsetof(CampaignScreenLayout, next_path) == 0x1aa8);

struct CampaignScreen : View<CampaignScreen, CampaignScreenLayout> {
	using View::View;
	CIV3_FIELDS(form, background, exit_button, hall_of_fame_button, next_images, next_button,
	            show_next, result, next_path)

	Field<int32_t> width() const { return background().width(); }
	Field<int32_t> height() const { return background().height(); }

	// A button's images, normal, highlighted and pressed [guess].
	static constexpr uint32_t button_images = 0x654;
};

// A high score as the Hall of Fame keeps it, 0x11c bytes, in a list by score.
struct HighScoreLayout {
	vptr vtable;                       // 0x000, globals::high_score_vtable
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
	CIV3_VIRTUAL(delete_instance, 0, void(uint32_t))
};

// The Hall of Fame's lists of high scores (0x00b2c678 + 0x252c): all of
// them, by score, and the table's (HallOfFame::shown), which the read
// empties too. Each is a vtable, its first node and a cursor.
struct HighScoreListLayout {
	vptr vtable;                       // 0x0, globals::high_score_list_vtable
	gaddr<HighScore> first;            // 0x4
	gaddr<HighScore> cursor;           // 0x8
};
static_assert(offsetof(HighScoreListLayout, first) == 0x4);
static_assert(offsetof(HighScoreListLayout, cursor) == 0x8);
static_assert(sizeof(HighScoreListLayout) == 0xc);

struct HighScoreList : View<HighScoreList, HighScoreListLayout> {
	using View::View;
	CIV3_FIELDS(vtable, first, cursor)
};

// A rectangle the Hall of Fame's mouse is tested against, its edges
// within it (the hit tests' `x < left || x > right`).
struct HallRectLayout {
	int32_t left;                      // 0x0
	int32_t top;                       // 0x4
	int32_t right;                     // 0x8
	int32_t bottom;                    // 0xc
};
static_assert(offsetof(HallRectLayout, bottom) == 0xc);
static_assert(sizeof(HallRectLayout) == 0x10);

struct HallRect : View<HallRect, HallRectLayout> {
	using View::View;
	CIV3_FIELDS(left, top, right, bottom)

	bool contains(int32_t x, int32_t y) const { return x >= left() && x <= right() && y <= bottom() && y >= top(); }
};

// The Hall of Fame's form (hall_of_fame, vtables hall_of_fame_vtable and
// hall_of_fame_part_vtable), 0x3bc4 bytes: its labels (Labels.txt's
// HALL_OF_FAME_WIN), its background, cut from a picture of 1024 by 768
// (0x0053f7bc), two sprites that nothing else uses, its one button (at
// 0x3de, 0x2da: 0x0053f8d3), its lists of high scores (all, and those
// shown), its scroll bar, which nothing but the constructor and destructor
// touches, and its table's choices: the civilizations shown (a box each,
// for the RACE records after the barbarians'), the column it is sorted by
// and which way, and what the mouse is over.
struct HallOfFameLayout {
	embed<Form> form;                  // 0x0000
	// The labels: the title (0), the civilizations' heading (1), the rank's
	// suffix (5), the kinds of a game's end (7 on), the heads of the table
	// (13, the rank's, then 14 to 18: the score, the name, the civilization,
	// the difficulty and the end), the check box's (19) and a loss's and a
	// win's (22 and 23). Labels 2 to 4, 6, 20 and 21 are read and not shown.
	// A score's end is shown with label 7 + HighScore::victory, a
	// Game::EndKind of 0 to 8 (0x005405ff, 0x005416c3), so the install's six
	// names fit domination to the space race; a score's end shows 12's
	// "Retired", and retirement, wonders and victory points the heads' 13 to
	// 15.
	char labels[24][0x104];            // 0x0574
	embed<Sprite> background;          // 0x1dd4
	embed<Sprite> unused_1e00;         // 0x1e00
	embed<Sprite> unused_1e2c;         // 0x1e2c
	embed<Button> button;              // 0x1e58
	embed<HighScoreList> scores;       // 0x252c, HighScores.cv3's, by score
	embed<HighScoreList> shown;        // 0x2538, the table's: copies of the scores of the civilizations shown
	embed<ScrollBar> scroll_bar;       // 0x2544
	// The civilizations' names, four to a column, a box each: RACE record
	// k + 1's for k from 0 to the records less two.
	embed<HallRect> civilizations[32]; // 0x3904
	embed<HallRect> heads[5];          // 0x3b04, the sortable columns' heads
	embed<HallRect> check_box;         // 0x3b54, all the civilizations or none
	int32_t unknown_3b64[4];           // 0x3b64, which nothing sets or reads
	embed<HallRect> close_box;         // 0x3b74, top right: a click there closes the form
	int32_t unknown_3b84[2];           // 0x3b84, which nothing sets or reads
	uint32_t checked_at;               // 0x3b8c, timeGetTime at the check box's last click
	// What the mouse is over: a civilization's box (0 to 31), a head
	// (-2 less its index), or none (-1); and the last of these that it
	// refreshed the form for.
	int32_t hovered;                   // 0x3b90
	int32_t last_hovered;              // 0x3b94
	int32_t reversed;                  // 0x3b98, 1 for the column's order the other way
	int32_t column;                    // 0x3b9c, the head the table is sorted by, 0 to 4 (the score first)
	uint8_t shown_civilizations[32];   // 0x3ba0, 1 for each civilization's box that is checked; none for all
	uint8_t all_checked;               // 0x3bc0, the check box's state
	uint8_t cleared;                   // 0x3bc1, 1 once the check box unchecked them all
	uint8_t pad1[2];
};
static_assert(offsetof(HallOfFameLayout, labels) == 0x0574);
static_assert(offsetof(HallOfFameLayout, background) == 0x1dd4);
static_assert(offsetof(HallOfFameLayout, unused_1e00) == 0x1e00);
static_assert(offsetof(HallOfFameLayout, button) == 0x1e58);
static_assert(offsetof(HallOfFameLayout, scores) == 0x252c);
static_assert(offsetof(HallOfFameLayout, shown) == 0x2538);
static_assert(offsetof(HallOfFameLayout, scroll_bar) == 0x2544);
static_assert(offsetof(HallOfFameLayout, civilizations) == 0x3904);
static_assert(offsetof(HallOfFameLayout, heads) == 0x3b04);
static_assert(offsetof(HallOfFameLayout, check_box) == 0x3b54);
static_assert(offsetof(HallOfFameLayout, close_box) == 0x3b74);
static_assert(offsetof(HallOfFameLayout, checked_at) == 0x3b8c);
static_assert(offsetof(HallOfFameLayout, hovered) == 0x3b90);
static_assert(offsetof(HallOfFameLayout, last_hovered) == 0x3b94);
static_assert(offsetof(HallOfFameLayout, reversed) == 0x3b98);
static_assert(offsetof(HallOfFameLayout, column) == 0x3b9c);
static_assert(offsetof(HallOfFameLayout, shown_civilizations) == 0x3ba0);
static_assert(offsetof(HallOfFameLayout, all_checked) == 0x3bc0);
static_assert(offsetof(HallOfFameLayout, cleared) == 0x3bc1);
static_assert(sizeof(HallOfFameLayout) == 0x3bc4);

struct HallOfFame : View<HallOfFame, HallOfFameLayout> {
	using View::View;
	CIV3_FIELDS(form, labels, background, unused_1e00, unused_1e2c, button, scores, shown, scroll_bar, civilizations,
	            heads, check_box, unknown_3b64, close_box, unknown_3b84, checked_at, hovered, last_hovered, reversed,
	            column, shown_civilizations, all_checked, cleared)

	// The labels' places.
	enum Label : uint32_t {
		title = 0,
		civilizations_head = 1,
		rank_suffix = 5,
		first_victory = 7,
		rank_head = 13,
		first_head = 14,
		check_box_label = 19,
		loss = 22,
		win = 23,
	};
	static constexpr uint32_t label_count = 24, label_size = 0x104, head_count = 5;
	// `hovered` of nothing, and of head k.
	static constexpr int32_t nothing = -1;
	static constexpr int32_t head(int32_t k) { return -2 - k; }
};
namespace hall_of_fame {

// The record's constructor, before WinMain: its entries ten cleared ones,
// the campaigns' names read from text\Labels.txt's #CAMPAIGN_RECORD once,
// and the file made where it cannot be opened (create), but not read.
CampaignRecord record_construct(rc::Cpu& c, CampaignRecord record);
// Its destructor at the exit: each entry destroyed through its slot 0 (with
// 0), the entries' storage freed, then the record's DataIO.
void record_destruct(rc::Cpu& c, CampaignRecord record);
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
// The screen's constructor (0x004a9c00), its show (set up with `show_next`,
// opened over the popups closed, and run), whose result is 1 where Next
// closed it; its paint (the vtable's slot 0x58) and the table of the
// record it draws; the search of Conquests!' folder for the file of the
// campaign `name` into next_path; and its buttons (slot 0xd4).
CampaignScreen screen_construct(rc::Cpu& c, CampaignScreen self);
void screen_destruct(rc::Cpu& c, CampaignScreen self);
int32_t screen_show(rc::Cpu& c, CampaignScreen self, uint8_t show_next);
void screen_paint(rc::Cpu& c, CampaignScreen self);
void screen_draw_table(rc::Cpu& c, CampaignScreen self);
bool screen_find_next(rc::Cpu& c, CampaignScreen self, gaddr<const char> name);
void screen_button(rc::Cpu& c, CampaignScreen self, int32_t id);
uint32_t screen_list_chosen(rc::Cpu& c, CampaignScreen self, int32_t id);
// A key (its vtable's slot 0x8c, also the Hall of Fame's, whose code is
// the same): Escape and Return close the screen, each with its sound. 1.
uint32_t screen_key_down(rc::Cpu& c, Form self, int32_t character, int32_t key);

// A campaign's score weighed by its difficulty (cdecl), and whether every
// campaign of the record is won.
int32_t score(rc::Cpu& c, int32_t score, int32_t difficulty);
bool record_all_won(rc::Cpu& c, CampaignRecord record);

// The game's end appends a line to HighScores.cv3: the screen player's
// leader's name (its spaces '_'), race, score, difficulty, the end's kind
// and whether the player won.
void scores_write(rc::Cpu& c, HallOfFame hall, int32_t victory, int32_t won);
// The Hall of Fame's lists emptied, and the file's lines read into the
// first, by score, up to the end of the file (which stays open).
void scores_read(rc::Cpu& c, HallOfFame hall);

// The Hall of Fame's screen (civ3/ui/hall_of_fame_screen.cpp). Its set-up:
// the background, the form made in the middle of the screen and shown over
// the main screen, its labels, its button, the boxes of the civilizations'
// names and of the heads, the order by score and the scores read; 1. Its
// show (game_end's and the Campaigns screen's): set up, opened over the
// popups closed, and run.
bool hall_set_up(rc::Cpu& c, HallOfFame self);
void hall_show(rc::Cpu& c, HallOfFame self);
// Its drawing (its vtable's slot 0x58): white, the background, the title
// and the check box, the civilizations, the table and the button. The
// title with the check box (checked where all_checked) and its label; the
// civilizations' names, the one under the mouse and those checked in their
// colours; the table: its heads, then a row of the shown list for each of
// its first ten scores of a civilization of the scenario's (the others'
// rows left empty), its lines in the civilization's colour, its rank,
// score, name, civilization, difficulty and kind of end, with "(Won)" or
// "(Lost)"; and the heads, the one under the mouse and the column's in
// their colours.
void hall_draw(rc::Cpu& c, HallOfFame self);
void hall_draw_title(rc::Cpu& c, HallOfFame self);
void hall_draw_civilizations(rc::Cpu& c, HallOfFame self);
void hall_draw_table(rc::Cpu& c, HallOfFame self);
void hall_draw_heads(rc::Cpu& c, HallOfFame self);
// The shown list made again: a copy of each score of a civilization checked
// (of all where none or all are), sorted by the column.
void hall_fill_shown(rc::Cpu& c, HallOfFame self);
// Its vtable's timer (slot 0x118: refreshed while the check box is checked
// or after it cleared them all; 1), button (0xd4: any closes it), mouse
// (0x6c: what it is over, refreshed with the feedback's sound where that
// is new) and left button (0x74: a civilization's box checked or not, a
// head's column chosen or its order reversed, the corner's box closing the
// form, the check box checking all or none).
uint32_t hall_tick(rc::Cpu& c, HallOfFame self);
void hall_command(rc::Cpu& c, HallOfFame self, int32_t id);
void hall_mouse_move(rc::Cpu& c, HallOfFame self, int32_t x, int32_t y);
void hall_left_down(rc::Cpu& c, HallOfFame self, int32_t x, int32_t y);
// A copy of `from` put in the list before the first score not above its
// own.
void scores_insert(rc::Cpu& c, HighScoreList list, HighScore from);
// The list sorted by a column (0 to 4, the heads'; none for another), the
// other way where `reversed`.
void scores_sort(rc::Cpu& c, HighScoreList list, int32_t column, int32_t reversed);
// The scalar deleting destructors of a high score (its vtable's slot 0)
// and of a list, which deletes its scores.
HighScore score_delete(rc::Cpu& c, HighScore self, uint8_t flags);
HighScoreList score_list_delete(rc::Cpu& c, HighScoreList self, uint8_t flags);
// The sort's orders (cdecl, of two places of its array of scores): by score
// (the higher first), by name, civilization or kind of end (their texts
// with the German letters spelt out, then by score), by difficulty (the
// higher first, then by score), and each the other way.
int32_t order_score(rc::Cpu& c, gaddr<uint32_t> a, gaddr<uint32_t> b);
int32_t order_score_reverse(rc::Cpu& c, gaddr<uint32_t> a, gaddr<uint32_t> b);
int32_t order_name(rc::Cpu& c, gaddr<uint32_t> a, gaddr<uint32_t> b);
int32_t order_name_reverse(rc::Cpu& c, gaddr<uint32_t> a, gaddr<uint32_t> b);
int32_t order_civilization(rc::Cpu& c, gaddr<uint32_t> a, gaddr<uint32_t> b);
int32_t order_civilization_reverse(rc::Cpu& c, gaddr<uint32_t> a, gaddr<uint32_t> b);
int32_t order_difficulty(rc::Cpu& c, gaddr<uint32_t> a, gaddr<uint32_t> b);
int32_t order_difficulty_reverse(rc::Cpu& c, gaddr<uint32_t> a, gaddr<uint32_t> b);
int32_t order_victory(rc::Cpu& c, gaddr<uint32_t> a, gaddr<uint32_t> b);
int32_t order_victory_reverse(rc::Cpu& c, gaddr<uint32_t> a, gaddr<uint32_t> b);

} // namespace hall_of_fame

namespace ui {

// A text drawn at (x, y) in the surface's font (surface_draw_text): its
// result, or x for none.
uint32_t surface_draw_string(rc::Cpu& c, Surface self, gaddr<const char> text, int32_t x, int32_t y);
// `from` copied to `to` (cdecl) with the German letters spelt out (ß, ä, ö
// and ü as ss, ae, oe and ue): the place of its terminator.
gaddr<char> spell_out_umlauts(rc::Cpu& c, gaddr<char> to, gaddr<const char> from);

} // namespace ui

} // namespace civ3

CIV3_NATIVE(thiscall, civ3::hall_of_fame::record_construct, campaign_record_construct);
CIV3_NATIVE(thiscall, civ3::hall_of_fame::record_destruct, campaign_record_destruct);
CIV3_NATIVE(thiscall, civ3::hall_of_fame::record_create, campaign_record_create);
CIV3_NATIVE(thiscall, civ3::hall_of_fame::record_reload, campaign_record_reload);
CIV3_NATIVE(thiscall, civ3::hall_of_fame::record_add, campaign_record_add);
CIV3_NATIVE(thiscall, civ3::hall_of_fame::screen_init, campaign_screen_init);
CIV3_NATIVE(thiscall, civ3::hall_of_fame::screen_construct, campaign_screen_construct);
CIV3_NATIVE(thiscall, civ3::hall_of_fame::screen_destruct, campaign_screen_destruct);
CIV3_NATIVE(thiscall, civ3::hall_of_fame::screen_show, campaign_screen_show);
CIV3_NATIVE(thiscall, civ3::hall_of_fame::screen_paint, campaign_screen_paint);
CIV3_NATIVE(thiscall, civ3::hall_of_fame::screen_draw_table, campaign_screen_draw_table);
CIV3_NATIVE(thiscall, civ3::hall_of_fame::screen_find_next, campaign_screen_find_next);
CIV3_NATIVE(thiscall, civ3::hall_of_fame::screen_button, campaign_screen_button);
CIV3_NATIVE(thiscall, civ3::hall_of_fame::screen_list_chosen, campaign_screen_list_chosen);
CIV3_NATIVE(thiscall, civ3::hall_of_fame::screen_key_down, campaign_screen_key_down);
CIV3_NATIVE(thiscall, civ3::hall_of_fame::scores_write, high_scores_write);
CIV3_NATIVE(cdecl, civ3::hall_of_fame::score, campaign_score);
CIV3_NATIVE(thiscall, civ3::hall_of_fame::record_all_won, campaign_record_all_won);
CIV3_NATIVE(thiscall, civ3::hall_of_fame::scores_read, high_scores_read);
CIV3_NATIVE(thiscall, civ3::hall_of_fame::hall_set_up, hall_of_fame_set_up);
CIV3_NATIVE(thiscall, civ3::hall_of_fame::hall_show, hall_of_fame_show);
CIV3_NATIVE(thiscall, civ3::hall_of_fame::hall_draw, hall_of_fame_draw);
CIV3_NATIVE(thiscall, civ3::hall_of_fame::hall_draw_title, hall_of_fame_draw_title);
CIV3_NATIVE(thiscall, civ3::hall_of_fame::hall_draw_civilizations, hall_of_fame_draw_civilizations);
CIV3_NATIVE(thiscall, civ3::hall_of_fame::hall_draw_table, hall_of_fame_draw_table);
CIV3_NATIVE(thiscall, civ3::hall_of_fame::hall_draw_heads, hall_of_fame_draw_heads);
CIV3_NATIVE(thiscall, civ3::hall_of_fame::hall_fill_shown, hall_of_fame_fill_shown);
CIV3_NATIVE(thiscall, civ3::hall_of_fame::hall_tick, hall_of_fame_tick);
CIV3_NATIVE(thiscall, civ3::hall_of_fame::hall_command, hall_of_fame_command);
CIV3_NATIVE(thiscall, civ3::hall_of_fame::hall_mouse_move, hall_of_fame_mouse_move);
CIV3_NATIVE(thiscall, civ3::hall_of_fame::hall_left_down, hall_of_fame_left_up);
CIV3_NATIVE(thiscall, civ3::hall_of_fame::scores_insert, high_scores_insert);
CIV3_NATIVE(thiscall, civ3::hall_of_fame::scores_sort, high_scores_sort);
CIV3_NATIVE(thiscall, civ3::hall_of_fame::score_delete, high_score_delete);
CIV3_NATIVE(thiscall, civ3::hall_of_fame::score_list_delete, high_score_list_delete);
CIV3_NATIVE(cdecl, civ3::hall_of_fame::order_score, high_score_order_score);
CIV3_NATIVE(cdecl, civ3::hall_of_fame::order_score_reverse, high_score_order_score_reverse);
CIV3_NATIVE(cdecl, civ3::hall_of_fame::order_name, high_score_order_name);
CIV3_NATIVE(cdecl, civ3::hall_of_fame::order_name_reverse, high_score_order_name_reverse);
CIV3_NATIVE(cdecl, civ3::hall_of_fame::order_civilization, high_score_order_civilization);
CIV3_NATIVE(cdecl, civ3::hall_of_fame::order_civilization_reverse, high_score_order_civilization_reverse);
CIV3_NATIVE(cdecl, civ3::hall_of_fame::order_difficulty, high_score_order_difficulty);
CIV3_NATIVE(cdecl, civ3::hall_of_fame::order_difficulty_reverse, high_score_order_difficulty_reverse);
CIV3_NATIVE(cdecl, civ3::hall_of_fame::order_victory, high_score_order_victory);
CIV3_NATIVE(cdecl, civ3::hall_of_fame::order_victory_reverse, high_score_order_victory_reverse);
CIV3_NATIVE(thiscall, civ3::ui::surface_draw_string, surface_draw_string);
CIV3_NATIVE(cdecl, civ3::ui::spell_out_umlauts, spell_out_umlauts);
