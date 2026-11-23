// The Great History Book (civ3/include/civ3/ui/history_book.h): its texts'
// and picture's load at each game's start, its start, its showing and its
// five pages.
//
// The load's text reader and surface, the show's eight texts and its date,
// the start's date and each page's ranking are where the original's frames
// have them: their addresses go to the callees (the ranking to qsort and
// its comparison).

#include "civ3/ui/history_book.h"

#include "civ3/crt/runtime.h"
#include "civ3/crt/strings.h"
#include "civ3/game/city.h"
#include "civ3/game/game.h"
#include "civ3/game/paths.h"
#include "civ3/game/player.h"
#include "civ3/game/scenario.h"
#include "civ3/guest/override.h"
#include "civ3/ui/name_list.h"

#include <cstring>

CIV3_HAND_WRITTEN(surface_construct);
CIV3_HAND_WRITTEN(surface_destruct);
CIV3_HAND_WRITTEN(surface_release);
CIV3_HAND_WRITTEN(pcx_read);
CIV3_HAND_WRITTEN(sprite_from_surface);
CIV3_HAND_WRITTEN(text_reader_construct);
CIV3_HAND_WRITTEN(text_reader_init);
CIV3_HAND_WRITTEN(text_reader_open);
CIV3_HAND_WRITTEN(text_reader_read_line);
CIV3_HAND_WRITTEN(text_reader_close);
CIV3_HAND_WRITTEN(text_reader_base_destruct);
CIV3_HAND_WRITTEN(dataio_construct);
CIV3_HAND_WRITTEN(dataio_destruct);
CIV3_HAND_WRITTEN(date_construct);
CIV3_HAND_WRITTEN(date_construct_turn);
CIV3_HAND_WRITTEN(text_param_string);
CIV3_HAND_WRITTEN(count_bits);
CIV3_HAND_WRITTEN(rand);
CIV3_HAND_WRITTEN(qsort);

namespace civ3::ui {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
constexpr uint32_t none = 0xffffffffu;

// The lines a text reader gives are at most this long (text_reader_init's).
constexpr uint32_t line_size = 0x104;
// The picture: menuPedia.pcx's part of 0x32 by 0x26 at (0x33, 1), read as
// 8-bit with its palette (pcx_read's 0x100 and 2).
constexpr uint32_t picture_x = 0x33, picture_y = 1, picture_width = 0x32, picture_height = 0x26;

// The C runtime's inline strlen.
uint32_t length(const rc::Cpu& c, uint32_t s) { return static_cast<uint32_t>(std::strlen(ptr(c, s))); }

// A line's text copied into a new block (strlen + 1) at `at`, where the
// reader gave one; the old block freed first, its pointer cleared where
// `clear_old` (HISTORY_RANK's loop does, the other two don't).
void take_line(rc::Cpu& c, uint32_t depth, uint32_t reader, uint32_t at, bool clear_old) {
	const uint32_t line = method_at(c, depth, civ3_text_reader_read_line, reader);
	if (!line) return;
	if (const uint32_t old = rc::rd32(c.mem, at)) {
		direct_at<crt::operator_delete>(c, depth, gaddr<void>(old));
		if (clear_old) rc::wr32(c.mem, at, 0);
	}
	const uint32_t block = direct_at<crt::operator_new>(c, depth, length(c, line) + 1).addr;
	rc::wr32(c.mem, at, block);
	copy_str(c, block, line);
}

// Each block of `n` texts `stride` bytes apart freed, its pointer cleared.
void free_texts(rc::Cpu& c, uint32_t depth, uint32_t at, uint32_t n, uint32_t stride) {
	for (uint32_t k = 0; k < n; ++k)
		if (const uint32_t text = rc::rd32(c.mem, at + k * stride)) {
			direct_at<crt::operator_delete>(c, depth, gaddr<void>(text));
			rc::wr32(c.mem, at + k * stride, 0);
		}
}

// An unused entry of `n` from a draw, the next ones round from it in turn,
// marked used; where all are used, the draw's own, unmarked.
int32_t draw_entry(rc::Cpu& c, uint32_t depth, HistoryBook self, bool titles, int32_t n) {
	int32_t k = static_cast<int32_t>(static_cast<int32_t>(call_at(c, depth, civ3_rand)) % n & 0xffff);
	const auto entry = [&](int32_t i) { return titles ? self.titles()[u32(i)] : self.historians()[u32(i)]; };
	for (int32_t tries = 0; tries < n; ++tries) {
		if (!entry(k).used()) {
			entry(k).used() = 1;
			break;
		}
		k = (k + 1) % n;
	}
	return k;
}

// The players that count in the game but for its last one, at most eight:
// the lines the script's text has for them. count_bits is asked again where
// the first answer is within eight, as the original's min does.
int32_t ranked(rc::Cpu& c, uint32_t depth) {
	const auto players = [&] { return static_cast<int32_t>(call_at(c, depth, civ3_count_bits, {the_game(c).player_bits()})); };
	if (players() - 1 > 8) return 8;
	return players() - 1;
}

// The cursor's node of the popup's lines dropped, as the list template's
// remove inlines it: its neighbours joined, the first moved on past it, the
// cursor on to the next, its item freed (the list's slot 4) and deleted, the
// node deleted (both through their virtual bases), the count one less (the
// list empty at none) and the index within it.
void remove_line(rc::Cpu& c, uint32_t depth, NameList list) {
	const NameNode node = list.at_cursor();
	NameNode(c, node.next().get()).prev() = node.prev().get();
	NameNode(c, node.prev().get()).next() = node.next().get();
	if (list.cursor().get() == list.first().get()) list.first() = node.next().get();
	list.cursor() = node.next().get();
	const uint32_t item = node.item().get();
	virtual_at(c, depth, list.addr, 4, {item});
	const auto delete_through_base = [&](uint32_t object) {
		virtual_at(c, depth, object + u32(Vbtable(c, rc::rd32(c.mem, object)).base()), 0, {1});
	};
	if (item) delete_through_base(item);
	node.item() = nullptr;
	delete_through_base(node.addr);
	list.count() -= 1;
	if (list.count() == 0) list.first() = 0;
	if (list.index() > list.count() - 1) list.index() = list.count() - 1;
}

// A page: the civilizations in the game but the barbarians (players 1 to
// 31, their bits in the game's) by `value_of`, sorted most first into the
// ranking on the page's frame; then the first eight ranks' texts, "<the
// rank's word> <the civilization's noun>", each a new block in `lines`. The
// ranking's slots past the players' (the original fills all 32 with -1)
// are read by nothing.
template <class F> void rank_page(rc::Cpu& c, HistoryBook self, gaddr<uint32_t> lines, F value_of) {
	constexpr uint32_t depth = 0x100;
	const uint32_t ranking = c.esp - 0x100;
	int32_t n = 0;
	for (uint32_t k = 1; k < Player::count; ++k) {
		const Player p = player(c, k);
		if (!(the_game(c).player_bits() & 1u << (u32(p.id()) & 31))) continue;
		const HistoryRank r(c, ranking + u32(n) * uint32_t{sizeof(HistoryRankLayout)});
		r.player() = static_cast<int32_t>(k);
		r.value() = value_of(p);
		++n;
	}
	call_at(c, depth, civ3_qsort, {ranking, u32(n), sizeof(HistoryRankLayout), entries::history_book_compare_ranks});
	for (int32_t i = 0; i < (n < 8 ? n : 8); ++i) {
		const HistoryRank r(c, ranking + u32(i) * uint32_t{sizeof(HistoryRankLayout)});
		if (r.player() <= 0) continue;
		const Player p = player(c, u32(r.player()));
		const uint32_t noun = direct_at<players::civ_noun>(c, depth, p).addr;
		const uint32_t rank = self.ranks()[u32(i)].get();
		const uint32_t text = direct_at<crt::operator_new>(c, depth, length(c, noun) + length(c, rank) + 2).addr;
		rc::wr32(c.mem, lines.addr + 4 * u32(i), text);
		copy_str(c, text, rank);
		guest_strcat(c, text, globals::str_space);
		guest_strcat(c, text, direct_at<players::civ_noun>(c, depth, p).addr);
	}
}

} // namespace

int32_t history_book_load_art(rc::Cpu& c, HistoryBook self) {
	constexpr uint32_t depth = 0x4e0;
	const uint32_t surface = c.esp - 0x2c4, reader = c.esp - 0x4e0;
	method_at(c, depth, civ3_surface_construct, surface);
	method_at(c, depth, civ3_text_reader_construct, reader);
	method_at(c, depth, civ3_text_reader_init, reader, {line_size});
	const Scenario scenario(c, globals::scenario);
	const uint32_t text = direct_at<paths::scenario_resolve>(c, depth, scenario, gaddr<const char>(globals::str_great_books_path), true).addr;
	const auto finish = [&](int32_t result) {
		rc::wr32(c.mem, reader, globals::text_reader_vtable);
		method_at(c, depth, civ3_text_reader_base_destruct, reader);
		method_at(c, depth, civ3_surface_destruct, surface);
		return result;
	};
	if (!crt::same_ignoring_case(c, text, self.text_path().addr)) {
		copy_str(c, self.text_path().addr, text);
		const auto open = [&](uint32_t key) { return method_at(c, depth, civ3_text_reader_open, reader, {text, key}) == 0; };
		const uint32_t historians = self.historians().addr, titles = self.titles().addr;
		constexpr uint32_t stride = sizeof(HistoryBookEntryLayout);
		if (!open(globals::str_historian)) return finish(3);
		for (uint32_t k = 0; k < HistoryBook::historian_count; ++k) take_line(c, depth, reader, historians + k * stride, false);
		if (!open(globals::str_book_title)) {
			free_texts(c, depth, historians, HistoryBook::historian_count, stride);
			free_texts(c, depth, titles, HistoryBook::title_count, stride);
			return finish(3);
		}
		for (uint32_t k = 0; k < HistoryBook::title_count; ++k) take_line(c, depth, reader, titles + k * stride, false);
		if (!open(globals::str_history_rank)) {
			free_texts(c, depth, historians, HistoryBook::historian_count, stride);
			free_texts(c, depth, titles, HistoryBook::title_count, stride);
			return finish(3);
		}
		for (uint32_t k = 0; k < HistoryBook::rank_count; ++k) take_line(c, depth, reader, self.ranks().addr + 4 * k, true);
		method_at(c, depth, civ3_text_reader_close, reader);
	}
	const uint32_t art = direct_at<paths::scenario_resolve>(c, depth, scenario, gaddr<const char>(globals::str_history_book_art), true).addr;
	if (!crt::same_ignoring_case(c, art, self.picture_path().addr)) {
		copy_str(c, self.picture_path().addr, art);
		method_at(c, depth, civ3_pcx_read, surface, {art, 0, 0, 0x100, 2});
		method_at(c, depth, civ3_sprite_from_surface, self.picture().addr,
		          {surface, picture_x, picture_y, picture_width, picture_height, 1, 1});
		method_at(c, depth, civ3_surface_release, surface);
	}
	return finish(0);
}

void history_book_start(rc::Cpu& c, HistoryBook self) {
	constexpr uint32_t depth = 0x7c;
	const Date date(c, c.esp - 0x7c);
	const int32_t turn = the_game(c).turn();
	method_at(c, depth, civ3_dataio_construct, date.addr);
	date.io().vtable() = globals::date_vtable;
	method_at(c, depth, civ3_date_construct, date.addr);
	direct_at<date::set_turn>(c, depth, date, turn);
	self.year() = date.year() ? int32_t{date.year()} : 1;
	self.started() |= 1;
	method_at(c, depth, civ3_dataio_destruct, date.addr);
}

int32_t history_book_show(rc::Cpu& c, HistoryBook self) {
	constexpr uint32_t depth = 0x90;
	const uint32_t lines = c.esp - 0x90;
	if (!(self.started() & 1)) return 4;
	guest_fill(c, lines, 0, 8 * 4);
	const int32_t historian = draw_entry(c, depth, self, false, HistoryBook::historian_count);
	const int32_t title = draw_entry(c, depth, self, true, HistoryBook::title_count);
	call_at(c, depth, civ3_text_param_string, {0, self.historians()[u32(historian)].text().get(), none, none});
	call_at(c, depth, civ3_text_param_string, {1, self.titles()[u32(title)].text().get(), none, none});
	switch (title) {
	case 0: direct_at<history_book_rank_wealth>(c, depth, self, gaddr<uint32_t>(lines)); break;
	case 1: direct_at<history_book_rank_power>(c, depth, self, gaddr<uint32_t>(lines)); break;
	case 2: direct_at<history_book_rank_techs>(c, depth, self, gaddr<uint32_t>(lines)); break;
	case 3: direct_at<history_book_rank_happiness>(c, depth, self, gaddr<uint32_t>(lines)); break;
	case 4: direct_at<history_book_rank_cities>(c, depth, self, gaddr<uint32_t>(lines)); break;
	default: break;
	}
	int32_t shown = 0;
	for (; shown < ranked(c, depth); ++shown)
		if (const uint32_t text = rc::rd32(c.mem, lines + 4 * u32(shown)))
			call_at(c, depth, civ3_text_param_string, {u32(shown + 2), text, none, none});
	const Popup popup = self.popup().popup();
	const uint32_t script =
	    direct_at<paths::scenario_resolve>(c, depth, Scenario(c, globals::scenario), gaddr<const char>(globals::str_great_books_script), true).addr;
	direct_at<popup_form_set_text>(c, depth, popup, gaddr<const char>(script), gaddr<const char>(globals::str_great_history_book), -1, 0,
	                               0u, 0);
	// The script's lines of the ranks past those shown dropped: its text's
	// ten lines after the title and the book's are the eight ranks', from
	// the line of the first one not shown. Where the text has fewer lines,
	// the cursor stays where it was.
	const NameList texts(c, popup.addr + Popup::texts_at);
	direct_at<name_list_seek>(c, depth, texts, shown + 2);
	for (int32_t k = 8 - shown; k > 0; --k)
		if (texts.first()) remove_line(c, depth, texts);
	popup.picture() = self.picture().addr;
	popup.form().window().title_indent() = self.picture().width().get();
	direct_at<popup_show>(c, depth, popup, 0, 0);
	direct_at<history_book_free_lines>(c, depth, self, gaddr<uint32_t>(lines));
	const Date date(c, c.esp - 0x70);
	method_at(c, depth, civ3_date_construct_turn, date.addr, {u32(the_game(c).turn())});
	self.year() = date.year() ? int32_t{date.year()} : 1;
	method_at(c, depth, civ3_dataio_destruct, date.addr);
	return 0;
}

void history_book_free_lines(rc::Cpu& c, HistoryBook, gaddr<uint32_t> lines) { free_texts(c, 0, lines.addr, 8, 4); }

int32_t history_book_compare_ranks(rc::Cpu&, HistoryRank a, HistoryRank b) {
	if (a.value() > b.value()) return -1;
	return a.value() < b.value() ? 1 : 0;
}

void history_book_rank_wealth(rc::Cpu& c, HistoryBook self, gaddr<uint32_t> lines) {
	rank_page(c, self, lines, [](const Player& p) { return static_cast<int32_t>(u32(p.gold_rest()) + u32(p.gold_key())); });
}
void history_book_rank_power(rc::Cpu& c, HistoryBook self, gaddr<uint32_t> lines) {
	rank_page(c, self, lines, [](const Player& p) { return int32_t{p.unknown_24()}; });
}
void history_book_rank_techs(rc::Cpu& c, HistoryBook self, gaddr<uint32_t> lines) {
	rank_page(c, self, lines, [](const Player& p) { return int32_t{p.tech_count()}; });
}
void history_book_rank_happiness(rc::Cpu& c, HistoryBook self, gaddr<uint32_t> lines) {
	constexpr uint32_t depth = 0x100;
	rank_page(c, self, lines, [&](const Player& p) { return direct_at<players::happiness>(c, depth, p); });
}
void history_book_rank_cities(rc::Cpu& c, HistoryBook self, gaddr<uint32_t> lines) {
	rank_page(c, self, lines, [](const Player& p) { return int32_t{p.city_count()}; });
}

} // namespace civ3::ui

CIV3_ADAPTER(history_book_load_art, civ3::ui::history_book_load_art);
CIV3_ADAPTER(history_book_start, civ3::ui::history_book_start);
CIV3_ADAPTER(history_book_show, civ3::ui::history_book_show);
CIV3_ADAPTER(history_book_free_lines, civ3::ui::history_book_free_lines);
CIV3_ADAPTER(history_book_compare_ranks, civ3::ui::history_book_compare_ranks);
CIV3_ADAPTER(history_book_rank_wealth, civ3::ui::history_book_rank_wealth);
CIV3_ADAPTER(history_book_rank_power, civ3::ui::history_book_rank_power);
CIV3_ADAPTER(history_book_rank_techs, civ3::ui::history_book_rank_techs);
CIV3_ADAPTER(history_book_rank_happiness, civ3::ui::history_book_rank_happiness);
CIV3_ADAPTER(history_book_rank_cities, civ3::ui::history_book_rank_cities);
