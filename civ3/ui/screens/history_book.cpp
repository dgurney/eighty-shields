#include "civ3/ui/front_end.h"
#include "civ3/engine/dataio.h"
#include "civ3/engine/files.h"
#include "civ3/engine/snippets.h"
#include "civ3/engine/sprites.h"
#include "civ3/engine/drawing.h"
#include "civ3/engine/text.h"
#include "civ3/game/clamp.h"
#include "civ3/game/object_lifetimes.h"
// The Great History Book (civ3/include/civ3/ui/history_book.h): its texts'
// and picture's load at each game's start, its start, its showing and its
// five pages.
//
// The load's text reader and surface, the show's eight texts and its date,
// the start's date and each page's ranking are where the original's frames
// have them: their addresses go to the callees (the ranking to qsort and
// its comparison).

#include "civ3/guest/frame.h"
#include "civ3/source_literals.h"
#include "civ3/guest/override.h"
#include "civ3/text.h"

namespace {
namespace source_literals {

CIV3_STRING(str_book_title, "BOOK_TITLE");
CIV3_STRING(str_great_books_path, "Text\\Great Books.txt");
CIV3_STRING(str_great_books_script, "text\\Great Books.txt");
CIV3_STRING(str_great_history_book, "GREAT_HISTORY_BOOK");
CIV3_STRING(str_historian, "HISTORIAN");
CIV3_STRING(str_history_book_art, "art\\interface\\menuPedia.pcx");
CIV3_STRING(str_history_rank, "HISTORY_RANK");

} // namespace source_literals
} // namespace

#include "civ3/ui/history_book.h"

#include "civ3/crt/runtime.h"
#include "civ3/crt/strings.h"
#include "civ3/game/city.h"
#include "civ3/game/game.h"
#include "civ3/game/paths.h"
#include "civ3/game/player.h"
#include "civ3/game/scenario.h"
#include "civ3/ui/name_list.h"
#include "civ3/game/state.h"

#include <cstring>

namespace civ3::ui {

namespace {

constexpr uint32_t none = 0xffffffffu;

// The lines a text reader gives are at most this long (text_reader_init's).
constexpr uint32_t line_size = 0x104;
// The picture: menuPedia.pcx's part of 0x32 by 0x26 at (0x33, 1), read as
// 8-bit with its palette (pcx_read's 0x100 and 2).
constexpr uint32_t picture_x = 0x33, picture_y = 1, picture_width = 0x32, picture_height = 0x26;

// The C runtime's inline strlen.

// A line's text copied into a new block (strlen + 1) in its pointer slot, where the
// reader gave one; the old block freed first, its pointer cleared where
// `clear_old` (HISTORY_RANK's loop does, the other two don't).
void take_line(TextReader reader, proxy_t<gaddr<char>> slot, bool clear_old) {
	const gaddr<char> line = civ3::engine::text_reader_read_line(reader);
	if (!line) return;
	if (const gaddr<char> old = slot.get()) {
		crt::operator_delete(old);
		if (clear_old) slot.set(nullptr);
	}
	const gaddr<char> block = crt::operator_new(static_cast<uint32_t>(std::strlen(chars(line))) + 1).as<char>();
	slot.set(block);
	cstr::copy(chars(block), cstr::view(chars(line)));
}

// Each of `n` texts' blocks freed, its pointer (`slot(k)`) cleared.
template <class Slot> void free_texts(uint32_t n, Slot slot) {
	for (uint32_t k = 0; k < n; ++k)
		if (const gaddr<char> text = slot(k).get()) {
			crt::operator_delete(text);
			slot(k) = nullptr;
		}
}

// An unused entry of `n` from a draw, the next ones round from it in turn,
// marked used; where all are used, the draw's own, unmarked.
int32_t draw_entry(HistoryBook self, bool titles, int32_t n) {
	int32_t k = static_cast<int32_t>(static_cast<int32_t>(civ3::crt::rand()) % n & 0xffff);
	const auto entry = [&](int32_t i) { return titles ? self.titles()[i] : self.historians()[i]; };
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
int32_t ranked() {
	const auto players = [&] { return static_cast<int32_t>(civ3::game::count_bits(the_game().player_bits())); };
	if (players() - 1 > 8) return 8;
	return players() - 1;
}

// The cursor's node of the popup's lines dropped, as the list template's
// remove inlines it: its neighbours joined, the first moved on past it, the
// cursor on to the next, its item freed (the list's slot 4) and deleted, the
// node deleted (both through their virtual bases), the count one less (the
// list empty at none) and the index within it.
void remove_line(NameList list) {
	const NameNode node = list.at_cursor();
	NameNode(node.next().get()).prev() = node.prev().get();
	NameNode(node.prev().get()).next() = node.next().get();
	if (list.cursor().get() == list.first().get()) list.first() = node.next().get();
	list.cursor() = node.next().get();
	const NameItem item = NameItem(node.item().get());
	list.free_item(item);
	const auto delete_through_base = [&](const auto& object) {
		object.vbtable().template virtual_base<ArenaVirtualBase>(1).destroy(1);
	};
	if (item) delete_through_base(item);
	node.item() = nullptr;
	delete_through_base(node);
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
template <class F> void rank_page(HistoryBook self, gaddr<gaddr<char>> lines, F value_of) {
	uint8_t ranking_storage[0x104]{};
	const gaddr<uint8_t> ranking = civ3::local_view<uint8_t[0x104]>(ranking_storage).ptr();
	int32_t n = 0;
	for (uint32_t k = 1; k < Player::count; ++k) {
		const Player p = player(k);
		if (!(the_game().player_bits() & 1u << (static_cast<uint32_t>(p.id()) & 31))) continue;
		const HistoryRank r((ranking + static_cast<uint32_t>(n) * uint32_t{sizeof(HistoryRankLayout)}).as<HistoryRank>());
		r.player() = static_cast<int32_t>(k);
		r.value() = value_of(p);
		++n;
	}
	crt::qsort(ranking, static_cast<uint32_t>(n), sizeof(HistoryRankLayout), code_of<&history_book_compare_ranks>().as<int32_t(gaddr<const void>, gaddr<const void>)>());
	for (int32_t i = 0; i < (n < 8 ? n : 8); ++i) {
		const HistoryRank r((ranking + static_cast<uint32_t>(i) * uint32_t{sizeof(HistoryRankLayout)}).as<HistoryRank>());
		if (r.player() <= 0) continue;
		const Player p = player(r.player());
		const gaddr<char> noun = players::civ_noun(p);
		const gaddr<char> rank = self.ranks()[i].get();
		const gaddr<char> text = crt::operator_new(static_cast<uint32_t>(std::strlen(chars(noun))) + static_cast<uint32_t>(std::strlen(chars(rank))) + 2).as<char>();
		civ3::elements(lines)[i] = text;
		char* const s = chars(text);
		cstr::copy(s, cstr::view(chars(rank)));
		cstr::append(s, ::civ3::source_literals::str_space.get());
		cstr::append(s, cstr::view(chars(players::civ_noun(p))));
	}
}

} // namespace

int32_t history_book_load_art(HistoryBook self) {

	civ3::storage_t<Surface> surface_storage{};
	const Surface surface = civ3::local_view<Surface>(surface_storage);
	civ3::storage_t<TextReader> reader_storage{};
	const TextReader reader = civ3::local_view<TextReader>(reader_storage);
	civ3::engine::surface_construct(surface);
	civ3::engine::text_reader_construct(reader);
	civ3::engine::text_reader_init(reader, line_size);
	const Scenario scenario = civ3::the_scenario();
	const gaddr<char> text = paths::scenario_resolve(scenario, ::source_literals::str_great_books_path.ptr().as<const char>(), true);
	const auto finish = [&](int32_t result) {
		reader.vtable() = CIV3_VTABLE(text_reader_vtable);
		civ3::engine::text_reader_base_destruct(reader);
		civ3::engine::surface_destruct(surface);
		return result;
	};
	if (!crt::same_ignoring_case(text, self.text_path().ptr())) {
		self.text_path().assign(cstr::view(chars(text)));
		const auto open = [&](gaddr<const char> key) { return civ3::engine::text_reader_open(reader, text, key) == 0; };
		const auto historian = [&](uint32_t k) { return self.historians()[k].text(); };
		const auto title = [&](uint32_t k) { return self.titles()[k].text(); };
		if (!open(::source_literals::str_historian.ptr())) return finish(3);
		for (uint32_t k = 0; k < HistoryBook::historian_count; ++k) ::civ3::ui::take_line(reader, self.historians()[k].text(), false);
		if (!open(::source_literals::str_book_title.ptr())) {
			free_texts(HistoryBook::historian_count, historian);
			free_texts(HistoryBook::title_count, title);
			return finish(3);
		}
		for (uint32_t k = 0; k < HistoryBook::title_count; ++k) ::civ3::ui::take_line(reader, self.titles()[k].text(), false);
		if (!open(::source_literals::str_history_rank.ptr())) {
			free_texts(HistoryBook::historian_count, historian);
			free_texts(HistoryBook::title_count, title);
			return finish(3);
		}
		for (uint32_t k = 0; k < HistoryBook::rank_count; ++k) ::civ3::ui::take_line(reader, self.ranks()[k], true);
		civ3::engine::text_reader_close(reader);
	}
	const gaddr<char> art = paths::scenario_resolve(scenario, ::source_literals::str_history_book_art.ptr().as<const char>(), true);
	if (!crt::same_ignoring_case(art, self.picture_path().ptr())) {
		self.picture_path().assign(cstr::view(chars(art)));
		civ3::engine::pcx_read(surface, art, civ3::Palette::none(), 0, 0x100, 2);
		civ3::engine::sprite_from_surface(self.picture(), surface, picture_x, picture_y, picture_width, picture_height, 1, 1);
		civ3::engine::surface_release(surface);
	}
	return finish(0);
}

int32_t history_book_years(HistoryBook self) {
	civ3::storage_t<Date> now_storage{};
	const Date now = civ3::local_view<Date>(now_storage);
	const int32_t turn = the_game().turn();
	civ3::engine::dataio_construct(now.as<civ3::DataIO>());
	now.io().vtable() = CIV3_VTABLE(date_vtable);
	civ3::date::construct(now);
	date::set_turn(now, turn);
	const int32_t year = now.year() ? int32_t{now.year()} : 1;
	const int32_t years = static_cast<int32_t>(static_cast<uint32_t>(year) - static_cast<uint32_t>(self.year().get()));
	civ3::engine::dataio_destruct(now.as<civ3::DataIO>());
	return years;
}

void history_book_turn(HistoryBook self, int32_t era) {
	if (era < 2 && history_book_years(self) >= 1000) history_book_show(self);
	if (era >= 2 && history_book_years(self) >= 500) history_book_show(self);
}

void history_book_start(HistoryBook self) {
	civ3::storage_t<Date> date_storage{};
	const Date date = civ3::local_view<Date>(date_storage);
	const int32_t turn = the_game().turn();
	civ3::engine::dataio_construct(date.io());
	date.io().vtable() = CIV3_VTABLE(date_vtable);
	civ3::date::construct(date);
	date::set_turn(date, turn);
	self.year() = date.year() ? int32_t{date.year()} : 1;
	self.started() |= 1;
	civ3::engine::dataio_destruct(date.io());
}

int32_t history_book_show(HistoryBook self) {
	civ3::storage_t<gaddr<char>[HistoryBook::rank_count]> lines_storage{};
	const auto lines = civ3::local_view<gaddr<char>[HistoryBook::rank_count]>(lines_storage);
	if (!(self.started() & 1)) return 4;
	const int32_t historian = draw_entry(self, false, HistoryBook::historian_count);
	const int32_t title = draw_entry(self, true, HistoryBook::title_count);
	civ3::engine::text_param_string(0, self.historians()[historian].text().get(), none, none);
	civ3::engine::text_param_string(1, self.titles()[title].text().get(), none, none);
	switch (title) {
	case 0: history_book_rank_wealth(self, lines.ptr()); break;
	case 1: history_book_rank_power(self, lines.ptr()); break;
	case 2: history_book_rank_techs(self, lines.ptr()); break;
	case 3: history_book_rank_happiness(self, lines.ptr()); break;
	case 4: history_book_rank_cities(self, lines.ptr()); break;
	default: break;
	}
	int32_t shown = 0;
	for (; shown < ranked(); ++shown)
		if (const gaddr<char> text = lines[shown].get())
			civ3::engine::text_param_string(static_cast<uint32_t>(shown + 2), text, none, none);
	const Popup popup = self.popup().popup();
	const gaddr<char> script =
	    paths::scenario_resolve(civ3::the_scenario(), ::source_literals::str_great_books_script.ptr().as<const char>(), true);
	popup_form_set_text(popup, gaddr<const char>(script), ::source_literals::str_great_history_book.ptr().as<const char>(), -1, nullptr, 0u, nullptr);
	// The script's lines of the ranks past those shown dropped: its text's
	// ten lines after the title and the book's are the eight ranks', from
	// the line of the first one not shown. Where the text has fewer lines,
	// the cursor stays where it was.
	const NameList texts = popup.texts();
	name_list_seek(texts, shown + 2);
	for (int32_t k = 8 - shown; k > 0; --k)
		if (texts.first()) remove_line(texts);
	popup.picture() = self.picture();
	popup.form().window().title_indent() = self.picture().width().get();
	popup_show(popup, 0, 0);
	history_book_free_lines(self, lines.ptr());
	civ3::storage_t<Date> date_storage{};
	const Date date = civ3::local_view<Date>(date_storage);
	civ3::game::date_construct_turn(date, static_cast<uint32_t>(the_game().turn()));
	self.year() = date.year() ? int32_t{date.year()} : 1;
	civ3::engine::dataio_destruct(date.io());
	return 0;
}

void history_book_free_lines(HistoryBook, gaddr<gaddr<char>> lines) { free_texts(HistoryBook::rank_count, [&](uint32_t k) { return civ3::elements(lines)[k]; }); }

int32_t history_book_compare_ranks(HistoryRank a, HistoryRank b) {
	if (a.value() > b.value()) return -1;
	return a.value() < b.value() ? 1 : 0;
}

void history_book_rank_wealth(HistoryBook self, gaddr<gaddr<char>> lines) {
	rank_page(self, lines, [](const Player& p) { return static_cast<int32_t>(static_cast<uint32_t>(p.gold_rest()) + static_cast<uint32_t>(p.gold_key())); });
}
void history_book_rank_power(HistoryBook self, gaddr<gaddr<char>> lines) {
	rank_page(self, lines, [](const Player& p) { return int32_t{p.unknown_24()}; });
}
void history_book_rank_techs(HistoryBook self, gaddr<gaddr<char>> lines) {
	rank_page(self, lines, [](const Player& p) { return int32_t{p.tech_count()}; });
}
void history_book_rank_happiness(HistoryBook self, gaddr<gaddr<char>> lines) {
	rank_page(self, lines, [&](const Player& p) { return players::happiness(p); });
}
void history_book_rank_cities(HistoryBook self, gaddr<gaddr<char>> lines) {
	rank_page(self, lines, [](const Player& p) { return int32_t{p.city_count()}; });
}

} // namespace civ3::ui

