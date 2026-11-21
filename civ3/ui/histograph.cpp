// The victory status screen's histograph: the graph of the civilizations'
// shares of a value over the history's turns, a row of pixels at a time, and
// the side of each page (civ3/include/civ3/ui/victory_status.h).

#include "platform/input.h"
#include "civ3/ui/victory_status.h"

#include "civ3/crt/runtime.h"
#include "civ3/crt/strings.h"
#include "civ3/game/game.h"
#include "civ3/game/player.h"
#include "civ3/game/score.h"
#include "civ3/override.h"
#include "civ3/ui/victory_status_text.h"

#include <bit>
#include <cmath>
#include <cstring>

CIV3_HAND_WRITTEN(dataio_construct);
CIV3_HAND_WRITTEN(dataio_destruct);
CIV3_HAND_WRITTEN(date_format);
CIV3_HAND_WRITTEN(font_get);
CIV3_HAND_WRITTEN(qsort);
CIV3_HAND_WRITTEN(surface_draw_text);
CIV3_HAND_WRITTEN(surface_draw_text_fit);
CIV3_HAND_WRITTEN(surface_draw_text_right);
CIV3_HAND_WRITTEN(surface_draw_wrapped_at);
CIV3_HAND_WRITTEN(surface_draw_wrapped_right);
CIV3_HAND_WRITTEN(surface_fill);
CIV3_HAND_WRITTEN(sprintf);
CIV3_HAND_WRITTEN(surface_set_font);
CIV3_HAND_WRITTEN(surface_text_width);
CIV3_HAND_WRITTEN(window_fill_rect);

namespace civ3::ui {

namespace {

using namespace victory_text;

constexpr uint32_t temp = globals::temp_str;
constexpr uint32_t black = 0x80000000u;
// GetAsyncKeyState's key, Shift, and whether it is down (the answer's high
// byte, as the original tests it).
constexpr uint32_t vk_shift = 0x10;
// The widest a name of the ranking may be, its colon with it.
constexpr int32_t name_width = 0x46;

int32_t centred(int32_t screen, int32_t art) { return screen / 2 - art / 2; }

void temp_clear(rc::Cpu& c) { rc::wr8(c.mem, temp, 0); }

// floor (0x0064bf08, the C runtime's), whose finite arguments here (sums of
// scores and the graph's places) the host's gives; the result on the x87's
// stack and the condition codes of the original's last compare, of the
// result with the argument (C0 below it, C3 equal).
void push_floor(rc::Cpu& c, double x) {
	const double f = std::floor(x);
	rc::fpush(c, f);
	rc::fcom(c, f, x);
}
// The result truncated to an int (_ftol, which pops it).
int32_t pop_int(rc::Cpu& c, uint32_t depth) { return static_cast<int32_t>(direct_at<crt::_ftol>(c, depth)); }

// Whether Shift is down: GetAsyncKeyState's answer's high byte.
bool shift_down(rc::Cpu& c, uint32_t depth) {
	return (civ3::platform_at<platform::input::asynchronous_key_state>(c, depth, vk_shift) >> 8 & 0xff) != 0;
}
// The score page's real scores (the T key's, with Shift): Shift is asked
// first, every time, as the original's condition asks it.
bool real_scores(rc::Cpu& c, uint32_t depth, VictoryStatus self) {
	return shift_down(c, depth) && self.turn_scores() && self.page() == VictoryStatus::score;
}

void set_font(rc::Cpu& c, uint32_t depth, uint32_t surface, uint32_t font) {
	method_at(c, depth, civ3_surface_set_font, surface, {font, 0, 0, 0});
}
uint32_t font(rc::Cpu& c, uint32_t depth, uint32_t size, uint32_t style = 0) {
	return call_at(c, depth, civ3_font_get, {size, style, 0});
}
// A text wrapped at (x, y) to `width`, or right-aligned, or fitted; each
// gives the y after it.
int32_t wrapped(rc::Cpu& c, uint32_t depth, uint32_t surface, uint32_t text, int32_t x, int32_t y, int32_t width) {
	return s32(method_at(c, depth, civ3_surface_draw_wrapped_at, surface, {text, u32(x), u32(y), u32(width)}));
}
int32_t fitted(rc::Cpu& c, uint32_t depth, uint32_t surface, int32_t x, int32_t y, int32_t width) {
	return s32(method_at(c, depth, civ3_surface_draw_text_fit, surface, {temp, u32(x), u32(y), u32(width)}));
}
int32_t wrapped_right(rc::Cpu& c, uint32_t depth, uint32_t surface, int32_t x, int32_t y, int32_t width) {
	return s32(method_at(c, depth, civ3_surface_draw_wrapped_right, surface, {temp, u32(x), u32(y), u32(width)}));
}
// temp_str formatted as the original's own sprintf (0x005cdcb0) formats it:
// that is the C runtime's vsprintf of its arguments, whose formatting
// (the C runtime's _output) sprintf shares. An int, or a double, which
// takes two of its arguments' dwords.
void format_int(rc::Cpu& c, uint32_t depth, uint32_t fmt, int32_t v) {
	call_at(c, depth, civ3_sprintf, {temp, fmt, u32(v)});
}
void format_double(rc::Cpu& c, uint32_t depth, uint32_t fmt, double v) {
	const uint64_t bits = std::bit_cast<uint64_t>(v);
	call_at(c, depth, civ3_sprintf, {temp, fmt, static_cast<uint32_t>(bits), static_cast<uint32_t>(bits >> 32)});
}
void append_decimal(rc::Cpu& c, int32_t v) {
	char digits[12];
	*std::to_chars(digits, digits + 11, v).ptr = 0;
	guest_strcat(c, temp, digits);
}

// The ranking's 32 entries.
using Rank = HistographRank;
using Ranks = Array<Rank, 32>;

void clear_ranks(rc::Cpu& c, Ranks ranks) {
	for (uint32_t k = 0; k < 32; ++k) {
		ranks[k].player() = -1;
		rc::wr32(c.mem, ranks[k].value().addr, 0xffffffffu);
	}
}
void sort_ranks(rc::Cpu& c, uint32_t depth, Ranks ranks, int32_t count) {
	call_at(c, depth, civ3_qsort, {ranks.addr, u32(count), uint32_t{sizeof(HistographRankLayout)}, entries::histograph_compare});
}

// A ranked civilization's name into temp_str, with a colon, cut with
// "...:" a letter at a time while it is wider than the ranking's column.
void ranked_name(rc::Cpu& c, uint32_t depth, uint32_t surface, uint32_t name) {
	temp_clear(c);
	guest_strcat(c, temp, name);
	append(c, temp, globals::str_colon_short);
	const auto wide = [&] { return s32(method_at(c, depth, civ3_surface_text_width, surface, {temp})) > name_width; };
	if (!wide()) return;
	copy_str(c, temp + length(c, temp) - 1, globals::str_ranking_ellipsis);
	while (wide()) copy_str(c, temp + length(c, temp) - 5, globals::str_ranking_ellipsis);
}

// The value of a turn's entry that the page draws, as a double from the
// int (fild): the turn's power, score, culture or victory points.
bool page_value(VictoryStatus self, HistoryTurn turn, int32_t k, double& v) {
	switch (self.page()) {
	case VictoryStatus::power: v = turn.power()[u32(k)]; return true;
	case VictoryStatus::score: v = turn.scores()[u32(k)]; return true;
	case VictoryStatus::culture: v = turn.cultures()[u32(k)]; return true;
	case VictoryStatus::victory_points: v = turn.victory_points()[u32(k)]; return true;
	default: return false;
	}
}

float to_float(double v) { return static_cast<float>(v); }

} // namespace

int32_t histograph_compare(rc::Cpu& c, HistographRank a, HistographRank b) {
	// The larger value first; equal (or unordered) ones as they are.
	const double x = rc::ldf32(c.mem, a.value().addr), y = rc::ldf32(c.mem, b.value().addr);
	rc::fcom(c, x, y);
	if (x > y) return -1;
	return x < y ? 1 : 0;
}

void histograph_draw_row(rc::Cpu& c, VictoryStatus self, int32_t x, int32_t y, int32_t width, HistoryTurn turn,
                         int32_t next_key, uint32_t weight_bits, uint32_t next_weight_bits, gaddr<Surface> surface,
                         bool plain) {
	const double weight = std::bit_cast<float>(weight_bits), next_weight = std::bit_cast<float>(next_weight_bits);
	float columns[32] = {};
	uint32_t colours[32];
	for (uint32_t& k : colours) k = 0xffffffffu;
	// The page's sum of the civilizations counted, and their shares by the
	// weight; a turn whose sum is 0 shares the weight evenly among them.
	float total = 0, shares = 0;
	const auto counted = [&](int32_t p) { return shown(c, 0, self, p) || plain; };
	const auto add = [&](HistoryTurn t, double w) {
		for (int32_t k = 0; k < t.count(); ++k) {
			double v;
			if (counted(t.players()[u32(k)]) && page_value(self, t, k, v)) total = to_float(rc::fop(c, v, total, '+'));
		}
		for (int32_t k = 0; k < t.count(); ++k) {
			if (!counted(t.players()[u32(k)])) continue;
			rc::fcom(c, total, 0.0);
			double share;
			if (total == 0.0f) {
				share = rc::fop(c, w, static_cast<double>(t.count()), '/');
			} else {
				// Only the histograph's pages add to the sum, so the value
				// is one of theirs.
				double v = 0;
				page_value(self, t, k, v);
				share = rc::fop(c, rc::fop(c, v, total, '/'), w, '*');
			}
			const float s = to_float(share);
			const int32_t p = t.players()[u32(k)];
			columns[p] = to_float(rc::fop(c, s, columns[p], '+'));
			if (colours[p] == 0xffffffffu) colours[p] = direct<players::civ_color>(c, player_at(c, p));
			shares = to_float(rc::fop(c, s, shares, '+'));
		}
	};
	add(turn, weight);
	// The next turn's shares, where the row lies between two (their sum
	// goes on from the first's).
	if ((self.axis() == VictoryStatus::turns && turn.turn() != next_key) ||
	    (self.axis() == VictoryStatus::years && turn.year() != next_key))
		add(*turn.next(), next_weight);
	// Each civilization's span of the row, in the order of the players, its
	// end the running sum's share of the width, rounded.
	float done = 0;
	int32_t from = 0;
	for (uint32_t p = 0; p < 32; ++p) {
		rc::fcom(c, columns[p], 0.0);
		if (!(columns[p] > 0.0f)) continue;
		const double sum = rc::fop(c, done, columns[p], '+');
		done = to_float(sum);
		double v = rc::fop(c, sum, shares, '/');
		v = rc::fop(c, v, static_cast<double>(width), '*');
		rc::fpush(c, rc::fop(c, v, 0.5, '+'));
		const int32_t to = pop_int(c, 0);
		method_at(c, 0, civ3_surface_fill, surface.addr, {u32(from + x), u32(y), u32(to - from), 1, colours[p]});
		from = to;
	}
}

void histograph_draw_graph(rc::Cpu& c, VictoryStatus self, int32_t from, int32_t to, gaddr<Surface> surface, int32_t x,
                           int32_t y, int32_t width, int32_t rows, bool plain) {
	// The two dates' objects, in the original's frame, which is aligned to 8
	// bytes; the calls below them.
	const uint32_t aligned = (c.esp - 4) & ~7u;
	const uint32_t depth = c.esp - (aligned - 0x1a0);
	const Date first_date(c, aligned - 0x140), last_date(c, aligned - 0xd0);
	const uint32_t own = self.form().surface().addr;
	// The rows' step through the span: the span over the rows less one.
	const float step = to_float(rc::fop(c, static_cast<double>(to - from), static_cast<double>(rows - 1), '/'));
	int32_t left = centred(Field<int32_t>(c.mem, globals::screen_width), self.histograph_art().width());
	int32_t top = centred(Field<int32_t>(c.mem, globals::screen_height), self.histograph_art().height());
	set_font(c, depth, own, self.graph_font().get());
	if (plain) left = top = 0;
	// The first turn of the span.
	HistoryTurn t = *History(c, globals::history).first();
	if (!t) return;
	const int32_t axis = self.axis();
	for (;;) {
		if (axis == VictoryStatus::turns) {
			if (t.turn() >= from) break;
		} else if (axis == VictoryStatus::years) {
			if (t.year() >= from) break;
		} else {
			break;
		}
		t = *t.next();
		if (!t) return;
	}
	const auto date_of = [&](Date d, int32_t turn) {
		temp_clear(c);
		method_at(c, depth, civ3_dataio_construct, d.addr);
		d.io().vtable() = globals::date_vtable;
		direct_at<date::construct>(c, depth, d);
		direct_at<date::set_turn>(c, depth, d, turn);
		call_at(c, depth, civ3_date_format, {temp, d.addr});
	};
	date_of(first_date, t.turn());
	if (!plain)
		method_at(c, depth, civ3_surface_draw_text_right, surface.addr, {temp, u32(left + x - 10), u32(top + y + 6), length(c, temp)});

	// Each row: its place in the span, the turn it starts in (`row_turn`),
	// and how much of it is that turn's and how much the next's.
	HistoryTurn row_turn = t;
	const float origin = static_cast<float>(from);
	const int32_t row_x = left + x;
	int32_t row_y = top + y;
	for (int32_t k = 0; k < rows; ++k, ++row_y) {
		row_turn = t;
		const float at = to_float(rc::fop(c, rc::fop(c, static_cast<double>(k), step, '*'), origin, '+'));
		const float next_at = to_float(rc::fop(c, rc::fop(c, static_cast<double>(k + 1), step, '*'), origin, '+'));
		float weight = 1.0f, next_share = 0.0f;
		int32_t key;
		const HistoryTurn next = *t.next();
		if (self.axis() == VictoryStatus::turns) {
			if (!next) {
				key = t.turn();
			} else {
				// By turns: the next turn's share the place's fraction, the
				// turn the last whose turn is not past the next row's.
				push_floor(c, at);
				const double fraction = rc::fop(c, at, FST(0), '-');
				rc::fpop(c);
				next_share = to_float(fraction);
				weight = to_float(rc::fop(c, 1.0, fraction, '-'));
				key = next.turn();
				rc::fpush(c, next_at);
				const int32_t last = pop_int(c, depth);
				for (HistoryTurn n = *t.next(); n; n = *t.next()) {
					if (n.turn() > last) break;
					t = n;
				}
			}
		} else if (!next) {
			key = t.year();
		} else {
			// By years: the share the place's way from the turn's year to the
			// next's, and the turn on while the next row's floor is not
			// below the next turn's year.
			key = next.year();
			const double fraction =
			    rc::fop(c, rc::fop(c, static_cast<double>(at), static_cast<double>(t.year()), '-'),
			            static_cast<double>(next.year() - t.year()), '/');
			next_share = to_float(fraction);
			weight = to_float(rc::fop(c, 1.0, fraction, '-'));
			for (HistoryTurn n = *t.next(); n; n = *t.next()) {
				push_floor(c, next_at);
				const bool below = FST(0) < static_cast<double>(n.year());
				rc::fcom(c, FST(0), static_cast<double>(n.year()));
				rc::fpop(c);
				if (below) break;
				t = n;
			}
		}
		// The axis's mark every 64 rows: a line across, and the row's year
		// (BC or AD), where the scenario counts its time in years.
		if (Field<int32_t>(c.mem, globals::game_setup_time_unit) == 0 && !plain && (k & 0x3f) == 0x3f) {
			// Black: the original asks jgl's IsRGB565 (slot 0xb4) first and takes the same colour
			// whatever it answers (civ3/include/civ3/engine/pcx.h, jgl_object).
			method_at(c, depth, civ3_window_fill_rect, self.addr, {u32(row_x), u32(row_y), u32(width), 1, black});
			temp_clear(c);
			int32_t year;
			if (self.axis() == VictoryStatus::years) {
				rc::fpush(c, at);
				year = pop_int(c, depth);
			} else {
				// The row's turn's year and its fraction's share of the years
				// to the next turn (fild, fmul, fild, fadd st,st(1)).
				const HistoryTurn r = row_turn, n = *r.next();
				const double part = n ? rc::fop(c, static_cast<double>(n.year() - r.year()), next_share, '*') : 0.0;
				rc::fpush(c, part);
				rc::fpush(c, rc::fop(c, static_cast<double>(r.year()), part, '+'));
				year = pop_int(c, depth);
				rc::fpop(c);
			}
			// _itoa of its magnitude (cdq, xor, sub: INT_MIN stays itself).
			append_decimal(c, year < 0 ? s32(0u - u32(year)) : year);
			append(c, temp, label_text(c, depth, year > 0 ? label::ad : label::bc));
			const int32_t mid = self.graph_font()->baseline_height() / 2;
			method_at(c, depth, civ3_surface_draw_text_right, own, {temp, u32(row_x - 10), u32(k - mid + top + y), length(c, temp)});
		}
		direct_at<histograph_draw_row>(c, depth, self, row_x, row_y, width, row_turn, key, std::bit_cast<uint32_t>(weight),
		                               std::bit_cast<uint32_t>(next_share), surface, plain);
	}
	date_of(last_date, row_turn.turn());
	if (!plain) {
		const int32_t h = self.graph_font()->baseline_height();
		method_at(c, depth, civ3_surface_draw_text_right, own,
		          {temp, u32(left + x - 10), u32(top - h + y + 0x237), length(c, temp)});
	}
	method_at(c, depth, civ3_dataio_destruct, last_date.addr);
	method_at(c, depth, civ3_dataio_destruct, first_date.addr);
}

void histograph_draw_side(rc::Cpu& c, VictoryStatus self) {
	// The score's parts that game_turn_score fills, the ranking and the
	// decimal's buffer, in the original's frame, aligned to 8; the calls below.
	const uint32_t aligned = (c.esp - 4) & ~7u;
	const uint32_t base = aligned - 0x1a8;
	const uint32_t depth = c.esp - base;
	const gaddr<int32_t> future(base + 0x34), content(base + 0x38), territory(base + 0x3c), happy(base + 0x40);
	const Ranks ranks(c.mem, base + 0xa8);
	const uint32_t s = self.form().surface().addr;
	const int32_t sp = screen_player(c);
	const bool alliances = alliances_win(c, depth);
	const int32_t own_alliance = alliances ? alliance_of(c, depth, player_at(c, sp).race()) : 0;
	const int32_t top = centred(Field<int32_t>(c.mem, globals::screen_height), self.histograph_art().height());
	const int32_t left = centred(Field<int32_t>(c.mem, globals::screen_width), self.histograph_art().width());
	const int32_t x = left + 0x32a;
	const int32_t turn_score =
	    direct_at<score::turn_score>(c, depth, sp, happy, content, territory, future);
	// A value of the screen player's, or the sum of its alliance's members'.
	const auto own = [&](auto of) {
		if (!(alliances && own_alliance)) return of(player_at(c, sp));
		float sum = 0;
		for (int32_t p = 1; p < int32_t{Player::count}; ++p) {
			const Player pl = player_at(c, p);
			if (in_game(c, pl.id()) && alliance_of(c, depth, pl.race()) == own_alliance)
				sum = to_float(rc::fop(c, of(pl), sum, '+'));
		}
		return sum;
	};
	const float score = own([](Player pl) { return pl.score().get(); });
	set_font(c, depth, s, font(c, depth, 0x12));
	int32_t at_y = wrapped(c, depth, s, label_text(c, depth, real_scores(c, depth, self) ? label::current_turn_score : label::your_score),
	                       x, top + 0x177, 0x96);
	temp_clear(c);
	if (real_scores(c, depth, self)) {
		append_decimal(c, turn_score);
	} else {
		push_floor(c, rc::fop(c, score, 0.5, '+'));
		append_decimal(c, pop_int(c, depth));
	}
	at_y = fitted(c, depth, s, x, at_y, 0x96);
	set_font(c, depth, s, font(c, depth, 0xe));
	at_y = wrapped(c, depth, s, label_text(c, depth, label::summary), x, at_y, 0x96);
	const uint32_t bold = font(c, depth, 0xc, 1);
	method_at(c, depth, civ3_surface_set_font, s, {font(c, depth, 0xc), bold, 0, 0});
	const int32_t part_x = x + 0xf;
	// The parts of the score: each its label, then its average (times the
	// difficulty's factor, the happy citizens twice), or its real value
	// braced with Shift held on the score page.
	const int32_t factor = the_game(c).difficulty() + 1;
	const auto part = [&](uint32_t what, int32_t width, int32_t y0, uint32_t index, gaddr<int32_t> real, int32_t times) {
		const int32_t y1 = wrapped(c, depth, s, label_text(c, depth, what), part_x, y0, width);
		temp_clear(c);
		const float average = own([&](Player pl) { return pl.score_parts()[index].get(); });
		if (real_scores(c, depth, self)) {
			format_int(c, depth, globals::str_braced_number, factor * Field<int32_t>(c.mem, real.addr) * times);
		} else {
			double v = rc::fop(c, static_cast<double>(factor), average, '*');
			if (times == 2) v = rc::fop(c, v, v, '+');
			format_double(c, depth, globals::str_score_tenths, v);
		}
		return fitted(c, depth, s, x, y1, 0x96);
	};
	int32_t y_next = part(label::happy, 0x96, at_y, 0, happy, 2);
	y_next = part(label::content, 0x78, y_next, 1, content, 1);
	y_next = part(label::territory, 0x96, y_next, 2, territory, 1);
	part(label::future_techs, 0x96, y_next, 3, future, 1);

	// The ranking: the civilizations shown (an alliance in its first
	// member's place, its members' values summed), by their averaged scores
	// or real ones, the largest first, 16 of them from the scroll bar's.
	set_font(c, depth, s, font(c, depth, 0x12));
	int32_t rank_y = wrapped(c, depth, s, label_text(c, depth, label::ranking), x, top + 0x5f, 0x96);
	const uint32_t bold2 = font(c, depth, 0xc, 1);
	method_at(c, depth, civ3_surface_set_font, s, {font(c, depth, 0xc), bold2, 0, 0});
	clear_ranks(c, ranks);
	int32_t slots[5] = {-1, -1, -1, -1, -1};
	int32_t count = 0;
	// An entry's value: its real score with Shift held, else its averaged
	// one, as the x87 loads it (fild, fld).
	const auto value_of = [&](int32_t p) -> double {
		if (!real_scores(c, depth, self)) return rc::ldf32(c.mem, player_at(c, p).score().addr);
		const gaddr<int32_t> none(0u);
		return direct_at<score::turn_score>(c, depth, p, none, none, none, none);
	};
	for (int32_t p = 1; p < int32_t{Player::count}; ++p) {
		const int32_t a = alliances ? alliance_of(c, depth, player_at(c, p).race()) : 0;
		if (a) {
			if (slots[a] == -1) {
				slots[a] = count;
				ranks[u32(count)].player() = p;
				ranks[u32(count)].value() = to_float(value_of(p));
				++count;
			} else {
				const Rank r = ranks[u32(slots[a])];
				r.value() = to_float(rc::fop(c, value_of(p), r.value(), '+'));
			}
			continue;
		}
		if (!(History(c, globals::history).players() & bit(p)) || !shown(c, depth, self, p)) continue;
		ranks[u32(count)].player() = p;
		ranks[u32(count)].value() = to_float(value_of(p));
		++count;
	}
	sort_ranks(c, depth, ranks, count);
	for (int32_t k = 0; k < (count > 16 ? 16 : count) && self.scroll() + k < count; ++k) {
		const Rank r = ranks[u32(self.scroll() + k)];
		const int32_t a = alliances ? alliance_of(c, depth, player_at(c, r.player()).race()) : 0;
		const uint32_t name = a ? alliance_name(c, a) : direct_at<players::civ_formal_name>(c, depth, player_at(c, r.player())).addr;
		ranked_name(c, depth, s, name);
		method_at(c, depth, civ3_surface_draw_text, s, {temp, u32(part_x), u32(rank_y), length(c, temp)});
		temp_clear(c);
		push_floor(c, rc::fop(c, ranks[u32(self.scroll() + k)].value(), 0.5, '+'));
		format_int(c, depth, globals::str_number, pop_int(c, depth));
		rank_y = wrapped_right(c, depth, s, x + 0x82, rank_y, 0x1e);
	}
	// What the page's value is.
	temp_clear(c);
	uint32_t help;
	if (self.page() == VictoryStatus::score) help = shift_down(c, depth) && self.turn_scores() ? label::about_turn_score : label::about_score;
	else help = self.page() == VictoryStatus::power ? label::about_power : label::about_culture;
	append(c, temp, label_text(c, depth, help));
	wrapped(c, depth, s, temp, x, top + 0x24e, 0x96);
}

void histograph_draw_points_side(rc::Cpu& c, VictoryStatus self) {
	const uint32_t aligned = (c.esp - 4) & ~7u;
	const uint32_t base = aligned - 0x190;
	const uint32_t depth = c.esp - base;
	const Ranks ranks(c.mem, base + 0x90);
	const uint32_t s = self.form().surface().addr;
	const bool alliances = alliances_win(c, depth);
	const int32_t top = centred(Field<int32_t>(c.mem, globals::screen_height), self.histograph_art().height());
	const int32_t left = centred(Field<int32_t>(c.mem, globals::screen_width), self.histograph_art().width());
	const int32_t x = left + 0x320;
	set_font(c, depth, s, font(c, depth, 0xf, 1));
	int32_t rank_y = wrapped(c, depth, s, label_text(c, depth, label::world_points), x, top + 0x51, 0xaa);
	set_font(c, depth, s, font(c, depth, 0xc));

	// The ranking: those in the game the screen player has met, an alliance
	// in its first member's place with its members' points summed.
	clear_ranks(c, ranks);
	int32_t slots[5] = {-1, -1, -1, -1, -1};
	int32_t count = 0;
	for (int32_t p = 1; p < int32_t{Player::count}; ++p) {
		const Player pl = player_at(c, p);
		const int32_t sp = screen_player(c);
		if (!in_game(c, pl.id()) || (p != sp && !(player_at(c, sp).contact()[u32(p)] & 1))) continue;
		const int32_t points = pl.victory_points()[0];
		if (alliances) {
			const int32_t a = alliance_of(c, depth, pl.race());
			if (a && slots[a] != -1) {
				const Rank r = ranks[u32(slots[a])];
				r.value() = to_float(rc::fop(c, static_cast<double>(points), r.value(), '+'));
				continue;
			}
			if (a) slots[a] = count;
		}
		ranks[u32(count)].player() = p;
		ranks[u32(count)].value() = static_cast<float>(points);
		++count;
	}
	sort_ranks(c, depth, ranks, count);
	for (int32_t k = 0; k < (count > 16 ? 16 : count); ++k) {
		const Rank r = ranks[u32(self.scroll() + k)];
		if (r.player() < 0) continue;
		temp_clear(c);
		const int32_t a = alliances ? alliance_of(c, depth, player_at(c, r.player()).race()) : 0;
		const uint32_t name = a ? alliance_name(c, a) : direct_at<players::civ_formal_name>(c, depth, player_at(c, r.player())).addr;
		ranked_name(c, depth, s, name);
		method_at(c, depth, civ3_surface_draw_text, s, {temp, u32(x + 0xf), u32(rank_y), length(c, temp)});
		temp_clear(c);
		rc::fpush(c, ranks[u32(self.scroll() + k)].value());
		format_int(c, depth, globals::str_number, pop_int(c, depth));
		rank_y = wrapped_right(c, depth, s, x + 0x82, rank_y, 0x1e);
	}

	// The screen player's points, then those of each source the game gives
	// them: its own, or its alliance's members' summed.
	set_font(c, depth, s, font(c, depth, 0xe, 1));
	int32_t at_y = wrapped(c, depth, s, label_text(c, depth, label::your_points), x, top + 0x172, 0x96) + 5;
	temp_clear(c);
	set_font(c, depth, s, font(c, depth, 0x10, 1));
	append_decimal(c, player_at(c, screen_player(c)).victory_points()[0]);
	at_y = fitted(c, depth, s, x, at_y, 0x96);
	temp_clear(c);
	const auto source = [&](uint32_t what, auto of) {
		set_font(c, depth, s, font(c, depth, 0xe));
		const int32_t y1 = wrapped(c, depth, s, label_text(c, depth, what), x, at_y + 5, 0x96) + 1;
		const int32_t sp = screen_player(c);
		const int32_t a = alliances ? alliance_of(c, depth, player_at(c, sp).race()) : 0;
		int32_t v = 0;
		if (a) {
			for (int32_t p = 1; p < int32_t{Player::count}; ++p) {
				const Player pl = player_at(c, p);
				if (in_game(c, pl.id()) && alliance_of(c, depth, pl.race()) == a) v = s32(u32(v) + u32(of(pl)));
			}
		} else {
			v = of(player_at(c, sp));
		}
		append_decimal(c, v);
		at_y = fitted(c, depth, s, x, y1, 0x96);
		temp_clear(c);
	};
	const Game game = the_game(c);
	// The sources: the victory locations (Game::flags 0x2000) and the
	// captured units' (0x24000), Player::victory_points' [2] and [3], and
	// those that the setup's conditions 5 to 8 give points for, the
	// wonders, the kills, the advances and the conquests, of unknown_15b8
	// (as player_techs.cpp, unit_life.cpp and city_capture.cpp add them).
	if (game.flags() & location_points) source(label::by_location, [](Player pl) { return pl.victory_points()[2].get(); });
	if (game.flags() & capture_points) source(label::by_capture, [](Player pl) { return pl.victory_points()[3].get(); });
	if (game.unknown_340()[5] > 0) source(label::by_wonder, [](Player pl) { return pl.unknown_15b8()[0].get(); });
	if (game.unknown_340()[6] > 0) source(label::by_kill, [](Player pl) { return pl.unknown_15b8()[1].get(); });
	if (game.unknown_340()[7] > 0) source(label::by_advance, [](Player pl) { return pl.unknown_15b8()[2].get(); });
	if (game.unknown_340()[8] > 0) source(label::by_conquest, [](Player pl) { return pl.unknown_15b8()[3].get(); });
	set_font(c, depth, s, font(c, depth, 0xc));
	temp_clear(c);
}

} // namespace civ3::ui

CIV3_ADAPTER(histograph_compare, civ3::ui::histograph_compare);
CIV3_ADAPTER(histograph_draw_row, civ3::ui::histograph_draw_row);
CIV3_ADAPTER(histograph_draw_graph, civ3::ui::histograph_draw_graph);
CIV3_ADAPTER(histograph_draw_side, civ3::ui::histograph_draw_side);
CIV3_ADAPTER(histograph_draw_points_side, civ3::ui::histograph_draw_points_side);
