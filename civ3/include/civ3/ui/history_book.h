// The Great History Book (the global history_book, a game popup of its own;
// civ3/ui/history_book.cpp): a historian's ranking of the civilizations by
// one of five measures, which the turn loop shows every 1000 years in the
// first two eras and every 500 after (turn_loop.cpp). Its texts are
// Text\Great Books.txt's HISTORIAN (eleven names), BOOK_TITLE (the five
// measures) and HISTORY_RANK (eight words, from the best rank), and its
// picture art\interface\menuPedia.pcx's.
#pragma once

#include "civ3/engine/flc.h"
#include "civ3/guest/native.h"
#include "civ3/ui/popup.h"
#include "civ3/guest/view.h"

namespace civ3 {

// A historian or a title: its text (a block of operator new, or none) and
// whether a book has used it (history_book_entry_construct: none, 0).
struct HistoryBookEntryLayout {
	gaddr<char> text;                  // 0x0
	uint8_t used;                      // 0x4
	uint8_t pad0[3];
};
static_assert(offsetof(HistoryBookEntryLayout, used) == 0x4);
static_assert(sizeof(HistoryBookEntryLayout) == 0x8);

struct HistoryBookEntry : View<HistoryBookEntry, HistoryBookEntryLayout> {
	using View::View;
	CIV3_FIELDS(text, used)
};

// A civilization's place in a ranking (the pages' qsort array): its player
// index and the measure.
struct HistoryRankLayout {
	int32_t player;                    // 0x0, 1 to 31
	int32_t value;                     // 0x4
};
static_assert(offsetof(HistoryRankLayout, value) == 0x4);
static_assert(sizeof(HistoryRankLayout) == 0x8);

struct HistoryRank : View<HistoryRank, HistoryRankLayout> {
	using View::View;
	CIV3_FIELDS(player, value)
};

// The book (constructor history_book_construct, vtables history_book_vtable
// and history_book_part_vtable), 0x2990 bytes.
struct HistoryBookLayout {
	embed<GamePopup> popup;            // 0x0000, whose layout is the game popup's whole size
	uint8_t started;                   // 0x26b4, bit 0 once a game has started (history_book_start)
	uint8_t pad0[3];
	embed<HistoryBookEntry> historians[11]; // 0x26b8, HISTORIAN's lines
	embed<HistoryBookEntry> titles[5]; // 0x2710, BOOK_TITLE's lines, a page's each
	gaddr<char> ranks[8];              // 0x2738, HISTORY_RANK's lines (blocks of operator new, or none)
	int32_t year;                      // 0x2758, the date's year when the book last came, 1 for the year 0
	embed<Sprite> picture;             // 0x275c, menuPedia.pcx's part, beside the text
	char picture_path[0x104];          // 0x2788, the picture's file as last read
	char text_path[0x104];             // 0x288c, Great Books.txt's as last read
};
static_assert(offsetof(HistoryBookLayout, started) == 0x26b4);
static_assert(offsetof(HistoryBookLayout, historians) == 0x26b8);
static_assert(offsetof(HistoryBookLayout, titles) == 0x2710);
static_assert(offsetof(HistoryBookLayout, ranks) == 0x2738);
static_assert(offsetof(HistoryBookLayout, year) == 0x2758);
static_assert(offsetof(HistoryBookLayout, picture) == 0x275c);
static_assert(offsetof(HistoryBookLayout, picture_path) == 0x2788);
static_assert(offsetof(HistoryBookLayout, text_path) == 0x288c);
static_assert(sizeof(HistoryBookLayout) == 0x2990);

struct HistoryBook : View<HistoryBook, HistoryBookLayout> {
	using View::View;
	CIV3_FIELDS(popup, started, historians, titles, ranks, year, picture, picture_path, text_path)

	static constexpr uint32_t historian_count = 11, title_count = 5, rank_count = 8;
};

namespace ui {

// Great Books.txt (resolved through the scenario) read where it is not the
// file last read: its three sections into the historians, titles and ranks
// (each line's text a new block, the old one freed). 3 where a section is
// missing: HISTORIAN, with nothing freed; BOOK_TITLE or HISTORY_RANK, with
// the historians' and titles' texts freed. Else the picture read where its
// file is not the one last read, and 0.
int32_t history_book_load_art(rc::Cpu& c, HistoryBook self);
// At a game's start (game_loop): the year of the turn's date (1 for the
// year 0), from which the book's years count, and the book's start bit.
void history_book_start(rc::Cpu& c, HistoryBook self);
// The book shown, once a game has started (else 4): a historian and a page
// (a draw each, the next one unused from it), the page's ranks of the
// civilizations as texts 2 up of the script's GREAT_HISTORY_BOOK, its
// lines past the players' (as many as are in the game less one, at most
// eight) dropped, the picture beside it, and the year of now. 0.
int32_t history_book_show(rc::Cpu& c, HistoryBook self);
// The pages' texts in `lines` (eight) freed.
void history_book_free_lines(rc::Cpu& c, HistoryBook self, gaddr<gaddr<char>> lines);
// qsort's order of the ranks (cdecl): the greater value first.
int32_t history_book_compare_ranks(rc::Cpu& c, HistoryRank a, HistoryRank b);
// The pages: the civilizations in the game (but the barbarians) ranked by
// the page's measure, and for the first eight a text of a new block in
// `lines`, "<rank> <noun>": by treasury, by power (Player::unknown_24), by
// techs known, by happiness and by cities.
void history_book_rank_wealth(rc::Cpu& c, HistoryBook self, gaddr<gaddr<char>> lines);
void history_book_rank_power(rc::Cpu& c, HistoryBook self, gaddr<gaddr<char>> lines);
void history_book_rank_techs(rc::Cpu& c, HistoryBook self, gaddr<gaddr<char>> lines);
void history_book_rank_happiness(rc::Cpu& c, HistoryBook self, gaddr<gaddr<char>> lines);
void history_book_rank_cities(rc::Cpu& c, HistoryBook self, gaddr<gaddr<char>> lines);

} // namespace ui

} // namespace civ3

CIV3_NATIVE(thiscall, civ3::ui::history_book_load_art, history_book_load_art);
CIV3_NATIVE(thiscall, civ3::ui::history_book_start, history_book_start);
CIV3_NATIVE(thiscall, civ3::ui::history_book_show, history_book_show);
CIV3_NATIVE(thiscall, civ3::ui::history_book_free_lines, history_book_free_lines);
CIV3_NATIVE(cdecl, civ3::ui::history_book_compare_ranks, history_book_compare_ranks);
CIV3_NATIVE(thiscall, civ3::ui::history_book_rank_wealth, history_book_rank_wealth);
CIV3_NATIVE(thiscall, civ3::ui::history_book_rank_power, history_book_rank_power);
CIV3_NATIVE(thiscall, civ3::ui::history_book_rank_techs, history_book_rank_techs);
CIV3_NATIVE(thiscall, civ3::ui::history_book_rank_happiness, history_book_rank_happiness);
CIV3_NATIVE(thiscall, civ3::ui::history_book_rank_cities, history_book_rank_cities);
