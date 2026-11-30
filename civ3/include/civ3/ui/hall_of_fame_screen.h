// The Campaigns screen and the Hall of Fame
// (civ3/ui/screens/campaign_screen.cpp, civ3/ui/screens/hall_of_fame_screen.cpp):
// the screens of the game's records of its players' best games
// (civ3/include/civ3/game/hall_of_fame.h).
#pragma once

#include "civ3/engine/dataio.h"
#include "civ3/engine/flc.h"
#include "civ3/engine/pcx.h"
#include "civ3/game/hall_of_fame.h"
#include "civ3/guest/native.h"
#include "civ3/guest/override.h"
#include "civ3/guest/view.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/scroll_bar.h"

namespace civ3 {

// The Campaigns screen (globals::campaign_screen, 0x009b9c40; vtables
// campaign_screen_vtable and campaign_screen_part_vtable), as far as its
// functions read and write it.
struct CampaignScreen : Form {
	static constexpr bool partial = true;
	Vtable class_vtable() const override;
	Vtable surface_class() const override;
	void delete_instance(uint32_t) override;
	uint32_t is_running_modal() override;
	uint32_t invoke_button(int32_t) override;
	uint32_t left_button_up(int32_t, int32_t) override;
	void list_row_chosen(int32_t) override;
	uint32_t key_down(uint32_t, int32_t) override;
	void paint() override;
	void delete_owned(uint32_t) override;

	Sprite background;          // 0x0574
	Button exit_button;         // 0x05a0
	Button hall_of_fame_button; // 0x0c74
	Sprite next_images[3];      // 0x1348, the Next button's sprites
	Button next_button;         // 0x13cc
	uint8_t show_next;                 // 0x1aa0, the set-up's flag: the Hall of Fame and Next buttons
	uint8_t pad1[3];
	int32_t result;                    // 0x1aa4, the show's: 1 where Next closed it
	FixedString<0x104> next_path;      // 0x1aa8, campaign_path: the next campaign's file, which Next plays
	CIV3_FIELDS(background, exit_button, hall_of_fame_button, next_images, next_button,
	            show_next, result, next_path)

	int32_t& width() { return background.width; }
	int32_t& height() { return background.height; }

	// A button's images, normal, highlighted and pressed [guess].
	static constexpr uint32_t button_images = 0x654;
};

// A high score as the Hall of Fame keeps it, 0x11c bytes, in a list by score.
struct HighScore {
	virtual Vtable class_vtable() const;
	Vtable vtable() const { return class_vtable(); }
	// (flags): the scalar deleting destructor.
	virtual void delete_with(uint32_t flags);
	FixedString<0x100> name;           // 0x004, the leader's, '_' for each space in the file
	int32_t race;                      // 0x104
	int32_t score;                     // 0x108
	int32_t difficulty;                // 0x10c
	int32_t victory;                   // 0x110, the kind of the game's end (Game+0x48)
	int32_t won;                       // 0x114, 1 for a win of the player's
	struct HighScore* next;      // 0x118, the next HighScore, or 0
	CIV3_FIELDS(vtable, name, race, score, difficulty, victory, won, next)
};

// The Hall of Fame's lists of high scores (0x00b2c678 + 0x252c): all of
// them, by score, and the table's (HallOfFame::shown), which the read
// empties too. Each is a vtable, its first node and a cursor.
struct HighScoreList {
	virtual Vtable class_vtable() const;
	Vtable vtable() const { return class_vtable(); }
	// (flags): the scalar deleting destructor.
	virtual void delete_with(uint32_t flags);
	HighScore* first;            // 0x4
	HighScore* cursor;           // 0x8
	CIV3_FIELDS(vtable, first, cursor)
};

// A rectangle the Hall of Fame's mouse is tested against, its edges
// within it (the hit tests' `x < left || x > right`).
struct HallRect {
	int32_t left;                      // 0x0
	int32_t top;                       // 0x4
	int32_t right;                     // 0x8
	int32_t bottom;                    // 0xc
	CIV3_FIELDS(left, top, right, bottom)

	bool contains(int32_t x, int32_t y) const { return x >= left && x <= right && y <= bottom && y >= top; }
};
static_assert(offsetof(HallRect, bottom) == 0xc);
static_assert(sizeof(HallRect) == 0x10);

// The Hall of Fame's form (hall_of_fame, vtables hall_of_fame_vtable and
// hall_of_fame_part_vtable), 0x3bc4 bytes: its labels (Labels.txt's
// HALL_OF_FAME_WIN), its background, cut from a picture of 1024 by 768
// (0x0053f7bc), two sprites that nothing else uses, its one button (at
// 0x3de, 0x2da: 0x0053f8d3), its lists of high scores (all, and those
// shown), its scroll bar, which nothing but the constructor and destructor
// touches, and its table's choices: the civilizations shown (a box each,
// for the RACE records after the barbarians'), the column it is sorted by
// and which way, and what the mouse is over.
struct HallOfFame : Form {
	Vtable class_vtable() const override;
	Vtable surface_class() const override;
	void delete_instance(uint32_t) override;
	uint32_t is_running_modal() override;
	uint32_t invoke_button(int32_t) override;
	void mouse_move(uint32_t, uint32_t) override;
	uint32_t left_button_up(int32_t, int32_t) override;
	uint32_t scroll_tracked(int32_t, int32_t) override;
	uint32_t scroll_moved(int32_t, int32_t) override;
	uint32_t key_down(uint32_t, int32_t) override;
	void paint() override;
	void delete_owned(uint32_t) override;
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
	FixedString<0x104> labels[24];     // 0x0574
	Sprite background;          // 0x1dd4
	Sprite unused_1e00;         // 0x1e00
	Sprite unused_1e2c;         // 0x1e2c
	Button button;              // 0x1e58
	HighScoreList scores;       // 0x252c, HighScores.cv3's, by score
	HighScoreList shown;        // 0x2538, the table's: copies of the scores of the civilizations shown
	ScrollBar scroll_bar;       // 0x2544
	// The civilizations' names, four to a column, a box each: RACE record
	// k + 1's for k from 0 to the records less two.
	HallRect civilizations[32]; // 0x3904
	HallRect heads[5];          // 0x3b04, the sortable columns' heads
	HallRect check_box;         // 0x3b54, all the civilizations or none
	int32_t unknown_3b64[4];           // 0x3b64, which nothing sets or reads
	HallRect close_box;         // 0x3b74, top right: a click there closes the form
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
	CIV3_FIELDS(labels, background, unused_1e00, unused_1e2c, button, scores, shown, scroll_bar, civilizations,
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

// The Campaigns screen set up (civ3/ui/screens/campaign_screen.cpp): the
// record read again (or made), the background and the buttons, the Hall
// of Fame and Next ones only with `show_next`. 1.
bool screen_init(CampaignScreen* screen, uint8_t show_next);
// The screen's constructor (0x004a9c00), its show (set up with `show_next`,
// opened over the popups closed, and run), whose result is 1 where Next
// closed it; its paint (the vtable's slot 0x58) and the table of the
// record it draws; the search of Conquests!' folder for the file of the
// campaign `name` into next_path; and its buttons (slot 0xd4).
CampaignScreen* screen_construct(CampaignScreen* self);
void screen_destruct(CampaignScreen* self);
int32_t screen_show(CampaignScreen* self, uint8_t show_next);
void screen_paint(CampaignScreen* self);
void screen_draw_table(CampaignScreen* self);
bool screen_find_next(CampaignScreen* self, const char* name);
void screen_button(CampaignScreen* self, int32_t id);
uint32_t screen_list_chosen(CampaignScreen* self, int32_t id);
// A key (its vtable's slot 0x8c, also the Hall of Fame's, whose code is
// the same): Escape and Return close the screen, each with its sound. 1.
uint32_t screen_key_down(Form* self, int32_t character, int32_t key);

// The Hall of Fame's lists emptied, and the file's lines read into the
// first, by score, up to the end of the file (which stays open).
void scores_read(HallOfFame* hall);

// The Hall of Fame's screen (civ3/ui/hall_of_fame_screen.cpp). Its set-up:
// the background, the form made in the middle of the screen and shown over
// the main screen, its labels, its button, the boxes of the civilizations'
// names and of the heads, the order by score and the scores read; 1. Its
// show (game_end's and the Campaigns screen's): set up, opened over the
// popups closed, and run.
bool hall_set_up(HallOfFame* self);
void hall_show(HallOfFame* self);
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
void hall_draw(HallOfFame* self);
void hall_draw_title(HallOfFame* self);
void hall_draw_civilizations(HallOfFame* self);
void hall_draw_table(HallOfFame* self);
void hall_draw_heads(HallOfFame* self);
// The shown list made again: a copy of each score of a civilization checked
// (of all where none or all are), sorted by the column.
void hall_fill_shown(HallOfFame* self);
// Its vtable's timer (slot 0x118: refreshed while the check box is checked
// or after it cleared them all; 1), button (0xd4: any closes it), mouse
// (0x6c: what it is over, refreshed with the feedback's sound where that
// is new) and left button (0x74: a civilization's box checked or not, a
// head's column chosen or its order reversed, the corner's box closing the
// form, the check box checking all or none).
uint32_t hall_tick(HallOfFame* self);
void hall_command(HallOfFame* self, int32_t id);
void hall_mouse_move(HallOfFame* self, int32_t x, int32_t y);
void hall_left_down(HallOfFame* self, int32_t x, int32_t y);
// A copy of `from` put in the list before the first score not above its
// own.
void scores_insert(HighScoreList* list, HighScore* from);
// The list sorted by a column (0 to 4, the heads'; none for another), the
// other way where `reversed`.
void scores_sort(HighScoreList* list, int32_t column, int32_t reversed);
// The scalar deleting destructors of a high score (its vtable's slot 0)
// and of a list, which deletes its scores.
HighScore* score_delete(HighScore* self, uint8_t flags);
HighScoreList* score_list_delete(HighScoreList* self, uint8_t flags);
// The sort's orders (cdecl, of two places of its array of scores): by score
// (the higher first), by name, civilization or kind of end (their texts
// with the German letters spelt out, then by score), by difficulty (the
// higher first, then by score), and each the other way.
int32_t order_score(const void* a, const void* b);
int32_t order_score_reverse(const void* a, const void* b);
int32_t order_name(const void* a, const void* b);
int32_t order_name_reverse(const void* a, const void* b);
int32_t order_civilization(const void* a, const void* b);
int32_t order_civilization_reverse(const void* a, const void* b);
int32_t order_difficulty(const void* a, const void* b);
int32_t order_difficulty_reverse(const void* a, const void* b);
int32_t order_victory(const void* a, const void* b);
int32_t order_victory_reverse(const void* a, const void* b);

} // namespace hall_of_fame

namespace ui {

// A text drawn at (x, y) in the surface's font (surface_draw_text): its
// result, or x for none.
uint32_t surface_draw_string(Surface* self, const char* text, int32_t x, int32_t y);
// `from` copied to `to` (cdecl) with the German letters spelt out (ß, ä, ö
// and ü as ss, ae, oe and ue): the place of its terminator.
char* spell_out_umlauts(char* to, const char* from);

} // namespace ui

} // namespace civ3
