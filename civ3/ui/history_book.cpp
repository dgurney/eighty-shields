#include "civ3/ui/front_end.h"
#include "civ3/guest/bytes.h"
#include "civ3/engine/native/dataio.h"
#include "civ3/engine/native/files.h"
#include "civ3/engine/native/snippets.h"
#include "civ3/engine/native/sprites.h"
#include "civ3/engine/native/surface.h"
#include "civ3/engine/native/text_fields.h"
#include "civ3/game/native/count_bits.h"
#include "civ3/game/native/object_lifetimes.h"
// The Great History Book (civ3/include/civ3/ui/history_book.h): its texts'
// and picture's load at each game's start, its start, its showing and its
// five pages.
//
// The load's text reader and surface, the show's eight texts and its date,
// the start's date and each page's ranking are where the original's frames
// have them: their addresses go to the callees (the ranking to qsort and
// its comparison).

#include "civ3/engine/files.h"
#include "civ3/guest/frame.h"
#include "civ3/source_literals.h"
#include "civ3/guest/override.h"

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

#include <cstring>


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
uint32_t length(const rc::Cpu& c, gaddr<const char> s) { return static_cast<uint32_t>(Bytes(c, s).str().size()); }

// A line's text copied into a new block (strlen + 1) in its pointer slot, where the
// reader gave one; the old block freed first, its pointer cleared where
// `clear_old` (HISTORY_RANK's loop does, the other two don't).
void take_line(rc::Cpu& c, uint32_t depth, TextReader reader, Ptr<Field<char>> slot, bool clear_old) {
	const gaddr<char> line = civ3::direct_at<civ3::engine::text_reader_read_line>(c, depth, reader);
	if (!line) return;
	if (const gaddr<char> old = slot.get()) {
		direct_at<crt::operator_delete>(c, depth, old);
		if (clear_old) slot.set(nullptr);
	}
	const gaddr<void> block = direct_at<crt::operator_new>(c, depth, length(c, line) + 1);
	slot.set(block.as<char>());
	Bytes(c, block).strcpy(Bytes(c, line));
}

// Each block of `n` texts `stride` bytes apart freed, its pointer cleared.
void free_texts(rc::Cpu& c, uint32_t depth, gaddr<void> at, uint32_t n, uint32_t stride) {
	for (uint32_t k = 0; k < n; ++k)
		if (const gaddr<char> text = (Bytes(c, at) + k * stride).at<gaddr<char>>(0).get()) {
			direct_at<crt::operator_delete>(c, depth, text);
			(Bytes(c, at) + k * stride).at<gaddr<char>>(0) = nullptr;
		}
}

// An unused entry of `n` from a draw, the next ones round from it in turn,
// marked used; where all are used, the draw's own, unmarked.
int32_t draw_entry(rc::Cpu& c, uint32_t depth, HistoryBook self, bool titles, int32_t n) {
	int32_t k = static_cast<int32_t>(static_cast<int32_t>(civ3::direct_at<civ3::crt::rand>(c, depth)) % n & 0xffff);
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
	const auto players = [&] { return static_cast<int32_t>(civ3::direct_at<civ3::game::count_bits>(c, depth, the_game(c).player_bits())); };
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
	const NameItem item = NameItem(c, node.item().get());
	list.free_item_at(c, depth, item);
	const auto delete_through_base = [&](const auto& object) {
		object.vbtable().template virtual_base<ArenaVirtualBase>(1).destroy_at(c, depth, 1);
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
template <class F> void rank_page(rc::Cpu& c, HistoryBook self, gaddr<gaddr<char>> lines, F value_of) {
	uint8_t ranking_storage[0x104]{};
	constexpr uint32_t depth = 0x100;
	const gaddr<uint8_t> ranking = civ3::local_view<uint8_t[0x104]>(ranking_storage).ptr();
	int32_t n = 0;
	for (uint32_t k = 1; k < Player::count; ++k) {
		const Player p = player(c, k);
		if (!(the_game(c).player_bits() & 1u << (u32(p.id()) & 31))) continue;
		const HistoryRank r(c, (ranking + u32(n) * uint32_t{sizeof(HistoryRankLayout)}).as<HistoryRank>());
		r.player() = static_cast<int32_t>(k);
		r.value() = value_of(p);
		++n;
	}
	direct_at<crt::qsort>(c, depth, ranking, u32(n), sizeof(HistoryRankLayout), code_of<&history_book_compare_ranks>().as<int32_t(gaddr<const void>, gaddr<const void>)>());
	for (int32_t i = 0; i < (n < 8 ? n : 8); ++i) {
		const HistoryRank r(c, (ranking + u32(i) * uint32_t{sizeof(HistoryRankLayout)}).as<HistoryRank>());
		if (r.player() <= 0) continue;
		const Player p = player(c, u32(r.player()));
		const gaddr<char> noun = direct_at<players::civ_noun>(c, depth, p);
		const gaddr<char> rank = self.ranks()[u32(i)].get();
		const gaddr<void> text = direct_at<crt::operator_new>(c, depth, length(c, noun) + length(c, rank) + 2);
		civ3::elements(c, lines)[u32(i)] = text.as<char>();
		Bytes(c, text).strcpy(Bytes(c, rank));
		Bytes(c, text).strcat(Bytes(c, ::civ3::source_literals::str_space.ptr()));
		Bytes(c, text).strcat(Bytes(c, direct_at<players::civ_noun>(c, depth, p)));
	}
}

} // namespace

int32_t history_book_load_art(rc::Cpu& c, HistoryBook self) {
	constexpr uint32_t depth = 0x4e0;

	civ3::storage_t<Surface> surface_storage{};
	const Surface surface = civ3::local_view<Surface>(surface_storage);
	civ3::storage_t<TextReader> reader_storage{};
	const TextReader reader = civ3::local_view<TextReader>(reader_storage);
	civ3::direct_at<civ3::engine::surface_construct>(c, depth, surface);
	civ3::direct_at<civ3::engine::text_reader_construct>(c, depth, reader);
	civ3::direct_at<civ3::engine::text_reader_init>(c, depth, reader, line_size);
	const Scenario scenario = civ3::the_scenario(c);
	const gaddr<char> text = direct_at<paths::scenario_resolve>(c, depth, scenario, ::source_literals::str_great_books_path.ptr().as<const char>(), true);
	const auto finish = [&](int32_t result) {
		reader.vtable() = CIV3_VTABLE(text_reader_vtable);
		civ3::direct_at<civ3::engine::text_reader_base_destruct>(c, depth, reader);
		civ3::direct_at<civ3::engine::surface_destruct>(c, depth, surface);
		return result;
	};
	if (!crt::same_ignoring_case(c, text, self.text_path().ptr())) {
		civ3::bytes_of(self.text_path()).strcpy(Bytes(c, text));
		const auto open = [&](gaddr<const char> key) { return civ3::direct_at<civ3::engine::text_reader_open>(c, depth, reader, text, key) == 0; };
		const gaddr<HistoryBookEntry> historians = self.historians().ptr(), titles = self.titles().ptr();
		constexpr uint32_t stride = sizeof(HistoryBookEntryLayout);
		if (!open(::source_literals::str_historian.ptr())) return finish(3);
		for (uint32_t k = 0; k < HistoryBook::historian_count; ++k) ::civ3::ui::take_line(c, depth, reader, self.historians()[k].text(), false);
		if (!open(::source_literals::str_book_title.ptr())) {
			free_texts(c, depth, historians, HistoryBook::historian_count, stride);
			free_texts(c, depth, titles, HistoryBook::title_count, stride);
			return finish(3);
		}
		for (uint32_t k = 0; k < HistoryBook::title_count; ++k) ::civ3::ui::take_line(c, depth, reader, self.titles()[k].text(), false);
		if (!open(::source_literals::str_history_rank.ptr())) {
			free_texts(c, depth, historians, HistoryBook::historian_count, stride);
			free_texts(c, depth, titles, HistoryBook::title_count, stride);
			return finish(3);
		}
		for (uint32_t k = 0; k < HistoryBook::rank_count; ++k) ::civ3::ui::take_line(c, depth, reader, self.ranks()[k], true);
		civ3::direct_at<civ3::engine::text_reader_close>(c, depth, reader);
	}
	const gaddr<char> art = direct_at<paths::scenario_resolve>(c, depth, scenario, ::source_literals::str_history_book_art.ptr().as<const char>(), true);
	if (!crt::same_ignoring_case(c, art, self.picture_path().ptr())) {
		civ3::bytes_of(self.picture_path()).strcpy(Bytes(c, art));
		civ3::direct_at<civ3::engine::pcx_read>(c, depth, surface, art, civ3::Palette::none(c), 0, 0x100, 2);
		civ3::direct_at<civ3::engine::sprite_from_surface>(c, depth, self.picture(), surface, picture_x, picture_y, picture_width, picture_height, 1, 1);
		civ3::direct_at<civ3::engine::surface_release>(c, depth, surface);
	}
	return finish(0);
}

void history_book_start(rc::Cpu& c, HistoryBook self) {
	constexpr uint32_t depth = 0x7c;
	civ3::storage_t<Date> date_storage{};
	const Date date = civ3::local_view<Date>(date_storage);
	const int32_t turn = the_game(c).turn();
	civ3::direct_at<civ3::engine::dataio_construct>(c, depth, date.io());
	date.io().vtable() = CIV3_VTABLE(date_vtable);
	civ3::direct_at<civ3::date::construct>(c, depth, date);
	direct_at<date::set_turn>(c, depth, date, turn);
	self.year() = date.year() ? int32_t{date.year()} : 1;
	self.started() |= 1;
	civ3::direct_at<civ3::engine::dataio_destruct>(c, depth, date.io());
}

int32_t history_book_show(rc::Cpu& c, HistoryBook self) {
	constexpr uint32_t depth = 0x90;
	civ3::storage_t<gaddr<char>[HistoryBook::rank_count]> lines_storage{};
	const auto lines = civ3::local_view<gaddr<char>[HistoryBook::rank_count]>(lines_storage);
	if (!(self.started() & 1)) return 4;
	const int32_t historian = draw_entry(c, depth, self, false, HistoryBook::historian_count);
	const int32_t title = draw_entry(c, depth, self, true, HistoryBook::title_count);
	civ3::direct_at<civ3::engine::text_param_string>(c, depth, 0, self.historians()[u32(historian)].text().get(), none, none);
	civ3::direct_at<civ3::engine::text_param_string>(c, depth, 1, self.titles()[u32(title)].text().get(), none, none);
	switch (title) {
	case 0: direct_at<history_book_rank_wealth>(c, depth, self, lines.ptr()); break;
	case 1: direct_at<history_book_rank_power>(c, depth, self, lines.ptr()); break;
	case 2: direct_at<history_book_rank_techs>(c, depth, self, lines.ptr()); break;
	case 3: direct_at<history_book_rank_happiness>(c, depth, self, lines.ptr()); break;
	case 4: direct_at<history_book_rank_cities>(c, depth, self, lines.ptr()); break;
	default: break;
	}
	int32_t shown = 0;
	for (; shown < ranked(c, depth); ++shown)
		if (const gaddr<char> text = lines[u32(shown)].get())
			civ3::direct_at<civ3::engine::text_param_string>(c, depth, u32(shown + 2), text, none, none);
	const Popup popup = self.popup().popup();
	const gaddr<char> script =
	    direct_at<paths::scenario_resolve>(c, depth, civ3::the_scenario(c), ::source_literals::str_great_books_script.ptr().as<const char>(), true);
	direct_at<popup_form_set_text>(c, depth, popup, gaddr<const char>(script), ::source_literals::str_great_history_book.ptr().as<const char>(), -1, nullptr,
	                               0u, nullptr);
	// The script's lines of the ranks past those shown dropped: its text's
	// ten lines after the title and the book's are the eight ranks', from
	// the line of the first one not shown. Where the text has fewer lines,
	// the cursor stays where it was.
	const NameList texts = popup.texts();
	direct_at<name_list_seek>(c, depth, texts, shown + 2);
	for (int32_t k = 8 - shown; k > 0; --k)
		if (texts.first()) remove_line(c, depth, texts);
	popup.picture() = self.picture();
	popup.form().window().title_indent() = self.picture().width().get();
	direct_at<popup_show>(c, depth, popup, 0, 0);
	direct_at<history_book_free_lines>(c, depth, self, lines.ptr());
	civ3::storage_t<Date> date_storage{};
	const Date date = civ3::local_view<Date>(date_storage);
	civ3::direct_at<civ3::game::date_construct_turn>(c, depth, date, u32(the_game(c).turn()));
	self.year() = date.year() ? int32_t{date.year()} : 1;
	civ3::direct_at<civ3::engine::dataio_destruct>(c, depth, date.io());
	return 0;
}

void history_book_free_lines(rc::Cpu& c, HistoryBook, gaddr<gaddr<char>> lines) { free_texts(c, 0, lines, HistoryBook::rank_count, sizeof(gaddr<char>)); }

int32_t history_book_compare_ranks(rc::Cpu&, HistoryRank a, HistoryRank b) {
	if (a.value() > b.value()) return -1;
	return a.value() < b.value() ? 1 : 0;
}

void history_book_rank_wealth(rc::Cpu& c, HistoryBook self, gaddr<gaddr<char>> lines) {
	rank_page(c, self, lines, [](const Player& p) { return static_cast<int32_t>(u32(p.gold_rest()) + u32(p.gold_key())); });
}
void history_book_rank_power(rc::Cpu& c, HistoryBook self, gaddr<gaddr<char>> lines) {
	rank_page(c, self, lines, [](const Player& p) { return int32_t{p.unknown_24()}; });
}
void history_book_rank_techs(rc::Cpu& c, HistoryBook self, gaddr<gaddr<char>> lines) {
	rank_page(c, self, lines, [](const Player& p) { return int32_t{p.tech_count()}; });
}
void history_book_rank_happiness(rc::Cpu& c, HistoryBook self, gaddr<gaddr<char>> lines) {
	constexpr uint32_t depth = 0x100;
	rank_page(c, self, lines, [&](const Player& p) { return direct_at<players::happiness>(c, depth, p); });
}
void history_book_rank_cities(rc::Cpu& c, HistoryBook self, gaddr<gaddr<char>> lines) {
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
