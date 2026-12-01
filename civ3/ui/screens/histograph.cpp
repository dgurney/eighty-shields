#include "civ3/engine/state.h"
#include "civ3/globals.h"
#include "civ3/engine/dataio.h"
#include "civ3/engine/drawing.h"
#include "civ3/engine/text.h"
#include "civ3/engine/window.h"
#include "civ3/game/dates.h"
// The victory status screen's histograph: the graph of the civilizations'
// shares of a value over the history's turns, a row of pixels at a time, and
// the side of each page (civ3/include/civ3/ui/victory_status.h).

#include "civ3/crt/format.h"
#include "civ3/ui/ui_styles.h"
#include "civ3/engine/files.h"
#include "civ3/game/scenario.h"
#include "civ3/ui/source_literals.h"
#include "civ3/exe_names.h"
#include "civ3/text.h"

namespace {
namespace source_literals {

CIV3_STRING(str_braced_number, "{%d}");
CIV3_STRING(str_ranking_ellipsis, "...:");
CIV3_STRING(str_score_tenths, "%5.1f");

} // namespace source_literals
} // namespace

#include "platform/input.h"
#include "civ3/ui/victory_status.h"

#include "civ3/crt/runtime.h"
#include "civ3/crt/strings.h"
#include "civ3/game/game.h"
#include "civ3/game/player.h"
#include "civ3/game/score.h"
#include "civ3/ui/victory_status_text.h"
#include "civ3/game/state.h"
#include "civ3/ui/state.h"

#include <bit>
#include <cmath>
#include <cstring>

namespace civ3::ui {

namespace {

using namespace victory_text;

constexpr uint32_t black = 0x80000000u;
// The key the score page asks about.
constexpr platform::input::Key vk_shift = platform::input::Key::shift;
// The widest a name of the ranking may be, its colon with it.
constexpr int32_t name_width = 0x46;

int32_t centred(int32_t screen, int32_t art) { return screen / 2 - art / 2; }

void temp_clear() { civ3::temp_str()[0] = 0; }

// Whether Shift is held now.
bool shift_down() {
	return platform::input::is_key_down(vk_shift);
}
// The score page's real scores (the T key's, with Shift): Shift is asked
// first, every time, as the original's condition asks it.
bool real_scores(VictoryStatus* self) {
	return shift_down() && self->turn_scores && self->page == VictoryStatus::score;
}

void set_font(Surface* surface, DrawingFont* font) {
	surface->Surface::set_font(font, nullptr, nullptr, nullptr);
}
DrawingFont* font(uint32_t size, uint32_t style = 0) {
	return civ3::ui::font_get(static_cast<int32_t>(size), static_cast<int32_t>(style));
}
// A text wrapped at (x, y) to `width`, or right-aligned, or fitted; each
// gives the y after it.
int32_t wrapped(Surface* surface, char* text, int32_t x, int32_t y, int32_t width) {
	return static_cast<int32_t>(surface->Surface::draw_wrapped_at(text, static_cast<uint32_t>(x), static_cast<uint32_t>(y), static_cast<uint32_t>(width)));
}
int32_t fitted(Surface* surface, int32_t x, int32_t y, int32_t width) {
	return static_cast<int32_t>(surface->Surface::draw_text_fit(civ3::temp_str().ptr(), static_cast<uint32_t>(x), static_cast<uint32_t>(y), static_cast<uint32_t>(width)));
}
int32_t wrapped_right(Surface* surface, int32_t x, int32_t y, int32_t width) {
	return static_cast<int32_t>(surface->Surface::draw_wrapped_right(civ3::temp_str().ptr(), static_cast<uint32_t>(x), static_cast<uint32_t>(y), static_cast<uint32_t>(width)));
}
// temp_str formatted as the original's own sprintf (0x005cdcb0) formats it:
// that is the C runtime's vsprintf of its arguments, whose formatting
// (the C runtime's _output) sprintf shares. An int, or a double, which
// takes two of its arguments' dwords.
void format_int(const char* fmt, int32_t v) {
	crt::sprintf_msvc(civ3::temp_str().ptr(), fmt, v);
}
void format_double(const char* fmt, double v) {
	crt::sprintf_msvc(civ3::temp_str().ptr(), fmt, v);
}
void append_decimal(int32_t v) {
	char digits[12];
	*std::to_chars(digits, digits + 11, v).ptr = 0;
	civ3::temp_str().append(digits);
}

// The ranking's 32 entries.
using Rank = HistographRank;
using Ranks = Rank*;

void clear_ranks(Ranks ranks) {
	for (uint32_t k = 0; k < 32; ++k) {
		ranks[k].player = -1;
		ranks[k].value = std::bit_cast<float>(0xffffffffu);
	}
}
void sort_ranks(Ranks ranks, int32_t count) {
	crt::qsort(ranks, static_cast<uint32_t>(count), sizeof(HistographRank), &histograph_compare);
}

// A ranked civilization's name into temp_str, with a colon, cut with
// "...:" a letter at a time while it is wider than the ranking's column.
void ranked_name(Surface* surface, char* name) {
	temp_clear();
	civ3::temp_str().append(cstr::view(name));
	civ3::temp_append(::civ3::source_literals::str_colon_short.ptr());
	const auto wide = [&] { return static_cast<int32_t>(surface->Surface::text_width(civ3::temp_str().ptr())) > name_width; };
	if (!wide()) return;
	cstr::copy(civ3::temp_str().data() + (static_cast<int32_t>(civ3::temp_str().size()) - 1), ::source_literals::str_ranking_ellipsis.get());
	while (wide()) cstr::copy(civ3::temp_str().data() + (static_cast<int32_t>(civ3::temp_str().size()) - 5), ::source_literals::str_ranking_ellipsis.get());
}

// The value of a turn's entry that the page draws, as a double from the
// int (fild): the turn's power, score, culture or victory points.
bool page_value(VictoryStatus* self, HistoryTurn* turn, int32_t k, double& v) {
	switch (self->page) {
	case VictoryStatus::power: v = turn->power[k]; return true;
	case VictoryStatus::score: v = turn->scores[k]; return true;
	case VictoryStatus::culture: v = turn->cultures[k]; return true;
	case VictoryStatus::victory_points: v = turn->victory_points[k]; return true;
	default: return false;
	}
}

} // namespace

int32_t histograph_compare(const void* first, const void* second) {
	// The larger value first; equal (or unordered) ones as they are.
	const auto* a = static_cast<const HistographRank*>(first);
	const auto* b = static_cast<const HistographRank*>(second);
	const double x = static_cast<double>(a->value), y = static_cast<double>(b->value);
	if (x > y) return -1;
	return x < y ? 1 : 0;
}

} // namespace civ3::ui

void civ3::VictoryStatus::draw_row(int32_t x, int32_t y, int32_t width, HistoryTurn* turn, int32_t next_key, uint32_t weight_bits, uint32_t next_weight_bits, Surface* surface, bool plain) {
	VictoryStatus* self = this;
	const double weight = std::bit_cast<float>(weight_bits), next_weight = std::bit_cast<float>(next_weight_bits);
	float columns[32] = {};
	uint32_t colours[32];
	for (uint32_t& k : colours) k = 0xffffffffu;
	// The page's sum of the civilizations counted, and their shares by the
	// weight; a turn whose sum is 0 shares the weight evenly among them.
	float total = 0, shares = 0;
	const auto counted = [&](int32_t p) { return ui::shown(self, p) || plain; };
	const auto add = [&](HistoryTurn* t, double w) {
		for (int32_t k = 0; k < t->count; ++k) {
			double v;
			if (counted(t->players[k]) && ui::page_value(self, t, k, v)) total = static_cast<float>(v + static_cast<double>(total));
		}
		for (int32_t k = 0; k < t->count; ++k) {
			if (!counted(t->players[k])) continue;
			double share;
			if (total == 0.0f) {
				share = w / static_cast<double>(t->count);
			} else {
				// Only the histograph's pages add to the sum, so the value
				// is one of theirs.
				double v = 0;
				ui::page_value(self, t, k, v);
				share = (v / static_cast<double>(total)) * w;
			}
			const float s = static_cast<float>(share);
			const int32_t p = t->players[k];
			columns[p] = static_cast<float>(static_cast<double>(s) + static_cast<double>(columns[p]));
			if (colours[p] == 0xffffffffu) colours[p] = civ3::player(civ3::game_state, p)->civ_color(civ3::game_state);
			shares = static_cast<float>(static_cast<double>(s) + static_cast<double>(shares));
		}
	};
	add(turn, weight);
	// The next turn's shares, where the row lies between two (their sum
	// goes on from the first's).
	if ((self->axis == VictoryStatus::turns && turn->turn != next_key) ||
	    (self->axis == VictoryStatus::years && turn->year != next_key))
		add(turn->next, next_weight);
	// Each civilization's span of the row, in the order of the players, its
	// end the running sum's share of the width, rounded.
	float done = 0;
	int32_t from = 0;
	for (uint32_t p = 0; p < 32; ++p) {
		if (!(columns[p] > 0.0f)) continue;
		const double sum = static_cast<double>(done) + static_cast<double>(columns[p]);
		done = static_cast<float>(sum);
		const double v = (sum / static_cast<double>(shares)) * static_cast<double>(width);
		const int32_t to = civ3::ftol(v + 0.5);
		static_cast<civ3::Surface*>(surface)->Surface::fill(static_cast<uint32_t>(from + x), static_cast<uint32_t>(y), static_cast<uint32_t>(to - from), 1, colours[p]);
		from = to;
	}
}

void civ3::VictoryStatus::draw_graph(int32_t from, int32_t to, Surface* surface, int32_t x, int32_t y, int32_t width, int32_t rows, bool plain) {
	VictoryStatus* self = this;
	Surface* own = self;
	// The rows' step through the span: the span over the rows less one.
	const float step = static_cast<float>(static_cast<double>(to - from) / static_cast<double>(rows - 1));
	int32_t left = ui::centred(civ3::the_scenario().screen_width, self->histograph_art.width);
	int32_t top = ui::centred(civ3::the_scenario().screen_height, self->histograph_art.height);
	ui::set_font(own, self->graph_font);
	if (plain) left = top = 0;
	// The first turn of the span.
	HistoryTurn* t = the_history().first;
	if (!t) return;
	const int32_t axis = self->axis;
	for (;;) {
		if (axis == VictoryStatus::turns) {
			if (t->turn >= from) break;
		} else if (axis == VictoryStatus::years) {
			if (t->year >= from) break;
		} else {
			break;
		}
		t = t->next;
		if (!t) return;
	}
	// A date of the span's frame at `turn`, as text in temp_str. The first
	// date is made here and the last after the rows, as the original makes
	// them; both end with the frame, the last first.
	const auto date_of = [&](Date* d, int32_t turn) {
		ui::temp_clear();
		d->set_turn(civ3::game_state, turn);
		civ3::game::date_format(civ3::game_state, civ3::temp_str().ptr(), d);
	};
	ZeroFilled<Date> first_date_storage(civ3::game_state);
	Date* first_date = first_date_storage.get();
	date_of(first_date, t->turn);
	if (!plain)
		static_cast<civ3::Surface*>(surface)->Surface::draw_text_right(civ3::temp_str().ptr(), static_cast<uint32_t>(left + x - 10), static_cast<uint32_t>(top + y + 6), static_cast<uint32_t>(civ3::temp_str().size()));

	// Each row: its place in the span, the turn it starts in (`row_turn`),
	// and how much of it is that turn's and how much the next's.
	HistoryTurn* row_turn = t;
	const float origin = static_cast<float>(from);
	const int32_t row_x = left + x;
	int32_t row_y = top + y;
	for (int32_t k = 0; k < rows; ++k, ++row_y) {
		row_turn = t;
		const float at = static_cast<float>(static_cast<double>(k) * static_cast<double>(step) + static_cast<double>(origin));
		const float next_at = static_cast<float>(static_cast<double>(k + 1) * static_cast<double>(step) + static_cast<double>(origin));
		float weight = 1.0f, next_share = 0.0f;
		int32_t key;
		HistoryTurn* next = t->next;
		if (self->axis == VictoryStatus::turns) {
			if (!next) {
				key = t->turn;
			} else {
				// By turns: the next turn's share the place's fraction, the
				// turn the last whose turn is not past the next row's.
				const double fraction = static_cast<double>(at) - std::floor(static_cast<double>(at));
				next_share = static_cast<float>(fraction);
				weight = static_cast<float>(1.0 - fraction);
				key = next->turn;
				const int32_t last = civ3::ftol(next_at);
				for (HistoryTurn* n = t->next; n; n = t->next) {
					if (n->turn > last) break;
					t = n;
				}
			}
		} else if (!next) {
			key = t->year;
		} else {
			// By years: the share the place's way from the turn's year to the
			// next's, and the turn on while the next row's floor is not
			// below the next turn's year.
			key = next->year;
			const double fraction =
			    (static_cast<double>(at) - static_cast<double>(t->year)) / static_cast<double>(next->year - t->year);
			next_share = static_cast<float>(fraction);
			weight = static_cast<float>(1.0 - fraction);
			for (HistoryTurn* n = t->next; n; n = t->next) {
				// False for NaN (fcom sets C0|C2|C3), advancing as original did.
				if (std::floor(static_cast<double>(next_at)) < static_cast<double>(n->year)) break;
				t = n;
			}
		}
		// The axis's mark every 64 rows: a line across, and the row's year
		// (BC or AD), where the scenario counts its time in years.
		if (civ3::the_scenario().game_setup.base_time_unit == 0 && !plain && (k & 0x3f) == 0x3f) {
			// Black: the original asks jgl's IsRGB565 (slot 0xb4) first and takes the same colour
			// whatever it answers (civ3/include/civ3/engine/pcx.h, jgl_object).
			static_cast<civ3::Form*>(self)->Form::fill_rect(static_cast<uint32_t>(row_x), static_cast<uint32_t>(row_y), static_cast<uint32_t>(width), 1, ui::black);
			ui::temp_clear();
			int32_t year;
			if (self->axis == VictoryStatus::years) {
				year = civ3::ftol(at);
			} else {
				// The row's turn's year and its fraction's share of the years
				// to the next turn.
				HistoryTurn* r = row_turn, *n = r->next;
				const double part = n ? static_cast<double>(n->year - r->year) * static_cast<double>(next_share) : 0.0;
				year = civ3::ftol(static_cast<double>(r->year) + part);
			}
			// _itoa of its magnitude (cdq, xor, sub: INT_MIN stays itself).
			ui::append_decimal(year < 0 ? static_cast<int32_t>(0u - static_cast<uint32_t>(year)) : year);
			civ3::temp_append(civ3::labels::get(civ3::game_state, year > 0 ? ui::label::ad : ui::label::bc));
			const int32_t mid = self->graph_font->baseline_height / 2;
			own->Surface::draw_text_right(civ3::temp_str().ptr(), static_cast<uint32_t>(row_x - 10), static_cast<uint32_t>(k - mid + top + y), static_cast<uint32_t>(civ3::temp_str().size()));
		}
		self->draw_row(row_x, row_y, width, row_turn, key, std::bit_cast<uint32_t>(weight), std::bit_cast<uint32_t>(next_share), surface, plain);
	}
	ZeroFilled<Date> last_date_storage(civ3::game_state);
	Date* last_date = last_date_storage.get();
	date_of(last_date, row_turn->turn);
	if (!plain) {
		const int32_t h = self->graph_font->baseline_height;
		own->Surface::draw_text_right(civ3::temp_str().ptr(), static_cast<uint32_t>(left + x - 10), static_cast<uint32_t>(top - h + y + 0x237), static_cast<uint32_t>(civ3::temp_str().size()));
	}
}

void civ3::VictoryStatus::draw_side() {
	VictoryStatus* self = this;
	// The score's parts that game_turn_score fills, and the ranking, above
	// the calls in the original's aligned frame.
	int32_t future{};
	int32_t content{};
	int32_t territory{};
	int32_t happy{};
	ui::Rank ranks_storage[32]{};
	ui::Ranks ranks = ranks_storage;
	Surface* s = self;
	const int32_t sp = civ3::screen_player();
	const bool alliances = ui::alliances_win();
	const int32_t own_alliance = alliances ? ui::alliance_of(civ3::player(civ3::game_state, sp)->race) : 0;
	const int32_t top = ui::centred(civ3::the_scenario().screen_height, self->histograph_art.height);
	const int32_t left = ui::centred(civ3::the_scenario().screen_width, self->histograph_art.width);
	const int32_t x = left + 0x32a;
	const int32_t turn_score =
	    score::turn_score(civ3::game_state, sp, &happy, &content, &territory, &future);
	// A value of the screen player's, or the sum of its alliance's members'.
	const auto own = [&](auto of) {
		if (!(alliances && own_alliance)) return of(civ3::player(civ3::game_state, sp));
		float sum = 0;
		for (int32_t p = 1; p < int32_t{Player::count}; ++p) {
			Player* pl = civ3::player(civ3::game_state, p);
			if (civ3::game::player_in_game(civ3::game_state, pl->id) && ui::alliance_of(pl->race) == own_alliance)
				sum = static_cast<float>(static_cast<double>(of(pl)) + static_cast<double>(sum));
		}
		return sum;
	};
	const float score = own([](Player* pl) { return float{pl->score}; });
	ui::set_font(s, ui::font(0x12));
	int32_t at_y = ui::wrapped(s, civ3::labels::get(civ3::game_state, ui::real_scores(self) ? ui::label::current_turn_score : ui::label::your_score), x, top + 0x177, 0x96);
	ui::temp_clear();
	if (ui::real_scores(self)) {
		ui::append_decimal(turn_score);
	} else {
		ui::append_decimal(civ3::ftol(std::floor(static_cast<double>(score) + 0.5)));
	}
	at_y = ui::fitted(s, x, at_y, 0x96);
	ui::set_font(s, ui::font(0xe));
	at_y = ui::wrapped(s, civ3::labels::get(civ3::game_state, ui::label::summary), x, at_y, 0x96);
	DrawingFont* bold = ui::font(0xc, 1);
	s->Surface::set_font(ui::font(0xc), bold, nullptr, nullptr);
	const int32_t part_x = x + 0xf;
	// The parts of the score: each its label, then its average (times the
	// difficulty's factor, the happy citizens twice), or its real value
	// braced with Shift held on the score page.
	const int32_t factor = the_game().difficulty + 1;
	const auto part = [&](uint32_t what, int32_t width, int32_t y0, uint32_t index, int32_t& real, int32_t times) {
		const int32_t y1 = ui::wrapped(s, civ3::labels::get(civ3::game_state, what), part_x, y0, width);
		ui::temp_clear();
		const float average = own([&](Player* pl) { return float{pl->score_parts[static_cast<int32_t>(index)]}; });
		if (ui::real_scores(self)) {
			ui::format_int(::source_literals::str_braced_number.ptr(), factor * real * times);
		} else {
			double v = static_cast<double>(factor) * static_cast<double>(average);
			if (times == 2) v = v + v;
			ui::format_double(::source_literals::str_score_tenths.ptr(), v);
		}
		return ui::fitted(s, x, y1, 0x96);
	};
	int32_t y_next = part(ui::label::happy, 0x96, at_y, 0, happy, 2);
	y_next = part(ui::label::content, 0x78, y_next, 1, content, 1);
	y_next = part(ui::label::territory, 0x96, y_next, 2, territory, 1);
	part(ui::label::future_techs, 0x96, y_next, 3, future, 1);

	// The ranking: the civilizations shown (an alliance in its first
	// member's place, its members' values summed), by their averaged scores
	// or real ones, the largest first, 16 of them from the scroll bar's.
	ui::set_font(s, ui::font(0x12));
	int32_t rank_y = ui::wrapped(s, civ3::labels::get(civ3::game_state, ui::label::ranking), x, top + 0x5f, 0x96);
	DrawingFont* bold2 = ui::font(0xc, 1);
	s->Surface::set_font(ui::font(0xc), bold2, nullptr, nullptr);
	ui::clear_ranks(ranks);
	int32_t slots[5] = {-1, -1, -1, -1, -1};
	int32_t count = 0;
	// An entry's value: its real score with Shift held, else its averaged one.
	const auto value_of = [&](int32_t p) -> double {
		if (!ui::real_scores(self)) return static_cast<double>(civ3::player(civ3::game_state, p)->score);
		int32_t* const none(nullptr);
		return score::turn_score(civ3::game_state, p, none, none, none, none);
	};
	for (int32_t p = 1; p < int32_t{Player::count}; ++p) {
		const int32_t a = alliances ? ui::alliance_of(civ3::player(civ3::game_state, p)->race) : 0;
		if (a) {
			if (slots[a] == -1) {
				slots[a] = count;
				ranks[count].player = p;
				ranks[count].value = static_cast<float>(value_of(p));
				++count;
			} else {
				ui::Rank* r = &ranks[slots[a]];
				r->value = static_cast<float>(value_of(p) + static_cast<double>(r->value));
			}
			continue;
		}
		if (!(the_history().players & civ3::bit(p)) || !ui::shown(self, p)) continue;
		ranks[count].player = p;
		ranks[count].value = static_cast<float>(value_of(p));
		++count;
	}
	ui::sort_ranks(ranks, count);
	for (int32_t k = 0; k < (count > 16 ? 16 : count) && self->scroll + k < count; ++k) {
		ui::Rank* r = &ranks[self->scroll + k];
		const int32_t a = alliances ? ui::alliance_of(civ3::player(civ3::game_state, r->player)->race) : 0;
		char* const name = a ? ui::alliance_name(a) : civ3::player(civ3::game_state, r->player)->civ_formal_name(civ3::game_state);
		ui::ranked_name(s, name);
		s->Surface::draw_text(civ3::temp_str().ptr(), static_cast<uint32_t>(part_x), static_cast<uint32_t>(rank_y), static_cast<uint32_t>(civ3::temp_str().size()));
		ui::temp_clear();
		ui::format_int(::civ3::source_literals::str_number.ptr(), civ3::ftol(std::floor(static_cast<double>(ranks[self->scroll + k].value) + 0.5)));
		rank_y = ui::wrapped_right(s, x + 0x82, rank_y, 0x1e);
	}
	// What the page's value is.
	ui::temp_clear();
	uint32_t help;
	if (self->page == VictoryStatus::score) help = ui::shift_down() && self->turn_scores ? ui::label::about_turn_score : ui::label::about_score;
	else help = self->page == VictoryStatus::power ? ui::label::about_power : ui::label::about_culture;
	civ3::temp_append(civ3::labels::get(civ3::game_state, help));
	ui::wrapped(s, civ3::temp_str().ptr(), x, top + 0x24e, 0x96);
}

void civ3::VictoryStatus::draw_points_side() {
	VictoryStatus* self = this;
	ui::Rank ranks_storage[32]{};
	ui::Ranks ranks = ranks_storage;
	Surface* s = self;
	const bool alliances = ui::alliances_win();
	const int32_t top = ui::centred(civ3::the_scenario().screen_height, self->histograph_art.height);
	const int32_t left = ui::centred(civ3::the_scenario().screen_width, self->histograph_art.width);
	const int32_t x = left + 0x320;
	ui::set_font(s, ui::font(0xf, 1));
	int32_t rank_y = ui::wrapped(s, civ3::labels::get(civ3::game_state, ui::label::world_points), x, top + 0x51, 0xaa);
	ui::set_font(s, ui::font(0xc));

	// The ranking: those in the game the screen player has met, an alliance
	// in its first member's place with its members' points summed.
	ui::clear_ranks(ranks);
	int32_t slots[5] = {-1, -1, -1, -1, -1};
	int32_t count = 0;
	for (int32_t p = 1; p < int32_t{Player::count}; ++p) {
		Player* pl = civ3::player(civ3::game_state, p);
		const int32_t sp = civ3::screen_player();
		if (!civ3::game::player_in_game(civ3::game_state, pl->id) || (p != sp && !(civ3::player(civ3::game_state, sp)->contact[p] & 1))) continue;
		const int32_t points = pl->victory_points[0];
		if (alliances) {
			const int32_t a = ui::alliance_of(pl->race);
			if (a && slots[a] != -1) {
				ui::Rank* r = &ranks[slots[a]];
				r->value = static_cast<float>(static_cast<double>(points) + static_cast<double>(r->value));
				continue;
			}
			if (a) slots[a] = count;
		}
		ranks[count].player = p;
		ranks[count].value = static_cast<float>(points);
		++count;
	}
	ui::sort_ranks(ranks, count);
	for (int32_t k = 0; k < (count > 16 ? 16 : count); ++k) {
		ui::Rank* r = &ranks[self->scroll + k];
		if (r->player < 0) continue;
		ui::temp_clear();
		const int32_t a = alliances ? ui::alliance_of(civ3::player(civ3::game_state, r->player)->race) : 0;
		char* const name = a ? ui::alliance_name(a) : civ3::player(civ3::game_state, r->player)->civ_formal_name(civ3::game_state);
		ui::ranked_name(s, name);
		s->Surface::draw_text(civ3::temp_str().ptr(), static_cast<uint32_t>(x + 0xf), static_cast<uint32_t>(rank_y), static_cast<uint32_t>(civ3::temp_str().size()));
		ui::temp_clear();
		ui::format_int(::civ3::source_literals::str_number.ptr(), civ3::ftol(static_cast<double>(ranks[self->scroll + k].value)));
		rank_y = ui::wrapped_right(s, x + 0x82, rank_y, 0x1e);
	}

	// The screen player's points, then those of each source the game gives
	// them: its own, or its alliance's members' summed.
	ui::set_font(s, ui::font(0xe, 1));
	int32_t at_y = ui::wrapped(s, civ3::labels::get(civ3::game_state, ui::label::your_points), x, top + 0x172, 0x96) + 5;
	ui::temp_clear();
	ui::set_font(s, ui::font(0x10, 1));
	ui::append_decimal(civ3::player(civ3::game_state, civ3::screen_player())->victory_points[0]);
	at_y = ui::fitted(s, x, at_y, 0x96);
	ui::temp_clear();
	const auto source = [&](uint32_t what, auto of) {
		ui::set_font(s, ui::font(0xe));
		const int32_t y1 = ui::wrapped(s, civ3::labels::get(civ3::game_state, what), x, at_y + 5, 0x96) + 1;
		const int32_t sp = civ3::screen_player();
		const int32_t a = alliances ? ui::alliance_of(civ3::player(civ3::game_state, sp)->race) : 0;
		int32_t v = 0;
		if (a) {
			for (int32_t p = 1; p < int32_t{Player::count}; ++p) {
				Player* pl = civ3::player(civ3::game_state, p);
				if (civ3::game::player_in_game(civ3::game_state, pl->id) && ui::alliance_of(pl->race) == a) v = static_cast<int32_t>(static_cast<uint32_t>(v) + static_cast<uint32_t>(of(pl)));
			}
		} else {
			v = of(civ3::player(civ3::game_state, sp));
		}
		ui::append_decimal(v);
		at_y = ui::fitted(s, x, y1, 0x96);
		ui::temp_clear();
	};
	Game* game = &the_game();
	// The sources: the victory locations (Game::flags 0x2000) and the
	// captured units' (0x24000), Player::victory_points' [2] and [3], and
	// those that the setup's conditions 5 to 8 give points for, the
	// wonders, the kills, the advances and the conquests, of unknown_15b8
	// (as player_techs.cpp, unit_life.cpp and city_capture.cpp add them).
	if (game->flags & ui::location_points) source(ui::label::by_location, [](Player* pl) { return pl->victory_points[2]; });
	if (game->flags & ui::capture_points) source(ui::label::by_capture, [](Player* pl) { return pl->victory_points[3]; });
	if (game->unknown_340[5] > 0) source(ui::label::by_wonder, [](Player* pl) { return pl->unknown_15b8[0]; });
	if (game->unknown_340[6] > 0) source(ui::label::by_kill, [](Player* pl) { return pl->unknown_15b8[1]; });
	if (game->unknown_340[7] > 0) source(ui::label::by_advance, [](Player* pl) { return pl->unknown_15b8[2]; });
	if (game->unknown_340[8] > 0) source(ui::label::by_conquest, [](Player* pl) { return pl->unknown_15b8[3]; });
	ui::set_font(s, ui::font(0xc));
	ui::temp_clear();
}

