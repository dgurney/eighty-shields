#include "civ3/guest/code.h"
#include "civ3/guest/bytes.h"
#include "civ3/guest/frame.h"
#include "civ3/engine/native/dataio.h"
#include "civ3/engine/native/drawing.h"
#include "civ3/engine/native/text_alignment.h"
#include "civ3/engine/native/text_flow.h"
#include "civ3/engine/native/text_markup.h"
#include "civ3/engine/native/window_helpers.h"
#include "civ3/game/native/dates.h"
// The victory status screen's histograph: the graph of the civilizations'
// shares of a value over the history's turns, a row of pixels at a time, and
// the side of each page (civ3/include/civ3/ui/victory_status.h).

#include "civ3/crt/format.h"
#include "civ3/ui/native/ui_styles.h"
#include "civ3/engine/files.h"
#include "civ3/game/scenario.h"
#include "civ3/ui/source_literals.h"
#include "civ3/guest/override.h"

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

#include <bit>
#include <cmath>
#include <cstring>


namespace civ3::ui {

CIV3_GLOBAL(graph_history, history, History);

namespace {

using namespace victory_text;

constexpr uint32_t black = 0x80000000u;
// GetAsyncKeyState's key, Shift, and whether it is down (the answer's high
// byte, as the original tests it).
constexpr uint32_t vk_shift = 0x10;
// The widest a name of the ranking may be, its colon with it.
constexpr int32_t name_width = 0x46;

int32_t centred(int32_t screen, int32_t art) { return screen / 2 - art / 2; }

// The graph and both side panels save EBP before aligning the stack to 8 bytes.
uint32_t aligned_call_depth(const Frame& frame, uint32_t bytes_below_alignment) {
	return frame.local<uint8_t>(0).addr - frame.aligned_local<uint8_t>(4, 8).addr + bytes_below_alignment;
}

void temp_clear(rc::Cpu& c) { civ3::temp_str(c).bytes()[0] = 0; }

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
	civ3::direct_at<civ3::engine::surface_set_font>(c, depth, civ3::Surface(c, surface), civ3::DrawingFont(c, font), civ3::DrawingFont(c, 0), civ3::DrawingFont(c, 0), civ3::DrawingFont(c, 0));
}
uint32_t font(rc::Cpu& c, uint32_t depth, uint32_t size, uint32_t style = 0) {
	return civ3::ui::font_get_at(c, depth, static_cast<int32_t>(size), static_cast<int32_t>(style), 0).addr;
}
// A text wrapped at (x, y) to `width`, or right-aligned, or fitted; each
// gives the y after it.
int32_t wrapped(rc::Cpu& c, uint32_t depth, uint32_t surface, uint32_t text, int32_t x, int32_t y, int32_t width) {
	return s32(civ3::direct_at<civ3::engine::surface_draw_wrapped_at>(c, depth, civ3::Surface(c, surface), text, u32(x), u32(y), u32(width)));
}
int32_t fitted(rc::Cpu& c, uint32_t depth, uint32_t surface, int32_t x, int32_t y, int32_t width) {
	return s32(civ3::direct_at<civ3::engine::surface_draw_text_fit>(c, depth, civ3::Surface(c, surface), civ3::temp_str(c).addr, u32(x), u32(y), u32(width)));
}
int32_t wrapped_right(rc::Cpu& c, uint32_t depth, uint32_t surface, int32_t x, int32_t y, int32_t width) {
	return s32(civ3::direct_at<civ3::engine::surface_draw_wrapped_right>(c, depth, civ3::Surface(c, surface), civ3::temp_str(c).addr, u32(x), u32(y), u32(width)));
}
// temp_str formatted as the original's own sprintf (0x005cdcb0) formats it:
// that is the C runtime's vsprintf of its arguments, whose formatting
// (the C runtime's _output) sprintf shares. An int, or a double, which
// takes two of its arguments' dwords.
void format_int(rc::Cpu& c, uint32_t depth, uint32_t fmt, int32_t v) {
	crt::sprintf_msvc(c, depth, civ3::temp_str(c).addr, fmt, v);
}
void format_double(rc::Cpu& c, uint32_t depth, uint32_t fmt, double v) {
	crt::sprintf_msvc(c, depth, civ3::temp_str(c).addr, fmt, v);
}
void append_decimal(rc::Cpu& c, int32_t v) {
	char digits[12];
	*std::to_chars(digits, digits + 11, v).ptr = 0;
	Bytes(c, civ3::temp_str(c).addr).strcat(digits);
}

// The ranking's 32 entries.
using Rank = HistographRank;
using Ranks = Array<Rank, 32>;

void clear_ranks(rc::Cpu&, Ranks ranks) {
	for (uint32_t k = 0; k < 32; ++k) {
		ranks[k].player() = -1;
		ranks[k].value() = std::bit_cast<float>(0xffffffffu);
	}
}
void sort_ranks(rc::Cpu& c, uint32_t depth, Ranks ranks, int32_t count) {
	direct_at<crt::qsort>(c, depth, ranks.addr, u32(count), sizeof(HistographRankLayout), crt::SortCompare(code_of<&histograph_compare>().addr));
}

// A ranked civilization's name into temp_str, with a colon, cut with
// "...:" a letter at a time while it is wider than the ranking's column.
void ranked_name(rc::Cpu& c, uint32_t depth, uint32_t surface, uint32_t name) {
	temp_clear(c);
	Bytes(c, civ3::temp_str(c).addr).strcat(Bytes(c, name));
	append(c, civ3::temp_str(c).addr, ::civ3::source_literals::str_colon_short.ptr().addr);
	const auto wide = [&] { return s32(civ3::direct_at<civ3::engine::surface_text_width>(c, depth, civ3::Surface(c, surface), civ3::temp_str(c).addr)) > name_width; };
	if (!wide()) return;
	(Bytes(c, civ3::temp_str(c).addr) + (length(c, civ3::temp_str(c).addr) - 1)).strcpy(Bytes(c, ::source_literals::str_ranking_ellipsis.ptr()));
	while (wide()) (Bytes(c, civ3::temp_str(c).addr) + (length(c, civ3::temp_str(c).addr) - 5)).strcpy(Bytes(c, ::source_literals::str_ranking_ellipsis.ptr()));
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

int32_t histograph_compare(rc::Cpu&, HistographRank a, HistographRank b) {
	// The larger value first; equal (or unordered) ones as they are.
	const double x = static_cast<double>(a.value().get()), y = static_cast<double>(b.value().get());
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
			if (counted(t.players()[u32(k)]) && page_value(self, t, k, v)) total = to_float(v + static_cast<double>(total));
		}
		for (int32_t k = 0; k < t.count(); ++k) {
			if (!counted(t.players()[u32(k)])) continue;
			double share;
			if (total == 0.0f) {
				share = w / static_cast<double>(t.count());
			} else {
				// Only the histograph's pages add to the sum, so the value
				// is one of theirs.
				double v = 0;
				page_value(self, t, k, v);
				share = (v / static_cast<double>(total)) * w;
			}
			const float s = to_float(share);
			const int32_t p = t.players()[u32(k)];
			columns[p] = to_float(static_cast<double>(s) + static_cast<double>(columns[p]));
			if (colours[p] == 0xffffffffu) colours[p] = direct<players::civ_color>(c, player_at(c, p));
			shares = to_float(static_cast<double>(s) + static_cast<double>(shares));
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
		if (!(columns[p] > 0.0f)) continue;
		const double sum = static_cast<double>(done) + static_cast<double>(columns[p]);
		done = to_float(sum);
		const double v = (sum / static_cast<double>(shares)) * static_cast<double>(width);
		const int32_t to = civ3::ftol(v + 0.5);
		civ3::direct_at<civ3::engine::surface_fill>(c, 0, civ3::Surface(c, surface.addr), u32(from + x), u32(y), u32(to - from), 1, colours[p]);
		from = to;
	}
}

void histograph_draw_graph(rc::Cpu& c, VictoryStatus self, int32_t from, int32_t to, gaddr<Surface> surface, int32_t x,
                           int32_t y, int32_t width, int32_t rows, bool plain) {
	// The two dates' objects, in the original's frame, which is aligned to 8
	// bytes; the calls below them.
	const Frame frame(c);
	const uint32_t depth = aligned_call_depth(frame, 0x1a0);
	const Date first_date = frame.local<Date>(depth - 0x60);
	const Date last_date = frame.local<Date>(depth - 0xd0);
	const uint32_t own = self.form().surface().addr;
	// The rows' step through the span: the span over the rows less one.
	const float step = to_float(static_cast<double>(to - from) / static_cast<double>(rows - 1));
	int32_t left = centred(civ3::the_scenario(c).screen_width(), self.histograph_art().width());
	int32_t top = centred(civ3::the_scenario(c).screen_height(), self.histograph_art().height());
	set_font(c, depth, own, self.graph_font().get());
	if (plain) left = top = 0;
	// The first turn of the span.
	HistoryTurn t = *graph_history(c).first();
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
		civ3::direct_at<civ3::engine::dataio_construct>(c, depth, d.io());
		d.io().vtable() = CIV3_VTABLE(date_vtable).addr;
		direct_at<date::construct>(c, depth, d);
		direct_at<date::set_turn>(c, depth, d, turn);
		civ3::direct_at<civ3::game::date_format>(c, depth, civ3::temp_str(c).addr, d);
	};
	date_of(first_date, t.turn());
	if (!plain)
		civ3::direct_at<civ3::engine::surface_draw_text_right>(c, depth, civ3::Surface(c, surface.addr), civ3::temp_str(c).addr, u32(left + x - 10), u32(top + y + 6), length(c, civ3::temp_str(c).addr));

	// Each row: its place in the span, the turn it starts in (`row_turn`),
	// and how much of it is that turn's and how much the next's.
	HistoryTurn row_turn = t;
	const float origin = static_cast<float>(from);
	const int32_t row_x = left + x;
	int32_t row_y = top + y;
	for (int32_t k = 0; k < rows; ++k, ++row_y) {
		row_turn = t;
		const float at = to_float(static_cast<double>(k) * static_cast<double>(step) + static_cast<double>(origin));
		const float next_at = to_float(static_cast<double>(k + 1) * static_cast<double>(step) + static_cast<double>(origin));
		float weight = 1.0f, next_share = 0.0f;
		int32_t key;
		const HistoryTurn next = *t.next();
		if (self.axis() == VictoryStatus::turns) {
			if (!next) {
				key = t.turn();
			} else {
				// By turns: the next turn's share the place's fraction, the
				// turn the last whose turn is not past the next row's.
				const double fraction = static_cast<double>(at) - std::floor(static_cast<double>(at));
				next_share = to_float(fraction);
				weight = to_float(1.0 - fraction);
				key = next.turn();
				const int32_t last = civ3::ftol(next_at);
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
			    (static_cast<double>(at) - static_cast<double>(t.year())) / static_cast<double>(next.year() - t.year());
			next_share = to_float(fraction);
			weight = to_float(1.0 - fraction);
			for (HistoryTurn n = *t.next(); n; n = *t.next()) {
				// False for NaN (fcom sets C0|C2|C3), advancing as original did.
				if (std::floor(static_cast<double>(next_at)) < static_cast<double>(n.year())) break;
				t = n;
			}
		}
		// The axis's mark every 64 rows: a line across, and the row's year
		// (BC or AD), where the scenario counts its time in years.
		if (civ3::the_scenario(c).game_setup().base_time_unit() == 0 && !plain && (k & 0x3f) == 0x3f) {
			// Black: the original asks jgl's IsRGB565 (slot 0xb4) first and takes the same colour
			// whatever it answers (civ3/include/civ3/engine/pcx.h, jgl_object).
			civ3::direct_at<civ3::engine::window_fill_rect>(c, depth, civ3::Form(c, self.addr), u32(row_x), u32(row_y), u32(width), 1, black);
			temp_clear(c);
			int32_t year;
			if (self.axis() == VictoryStatus::years) {
				year = civ3::ftol(at);
			} else {
				// The row's turn's year and its fraction's share of the years
				// to the next turn.
				const HistoryTurn r = row_turn, n = *r.next();
				const double part = n ? static_cast<double>(n.year() - r.year()) * static_cast<double>(next_share) : 0.0;
				year = civ3::ftol(static_cast<double>(r.year()) + part);
			}
			// _itoa of its magnitude (cdq, xor, sub: INT_MIN stays itself).
			append_decimal(c, year < 0 ? s32(0u - u32(year)) : year);
			append(c, civ3::temp_str(c).addr, label_text(c, depth, year > 0 ? label::ad : label::bc));
			const int32_t mid = self.graph_font()->baseline_height() / 2;
			civ3::direct_at<civ3::engine::surface_draw_text_right>(c, depth, civ3::Surface(c, own), civ3::temp_str(c).addr, u32(row_x - 10), u32(k - mid + top + y), length(c, civ3::temp_str(c).addr));
		}
		direct_at<histograph_draw_row>(c, depth, self, row_x, row_y, width, row_turn, key, std::bit_cast<uint32_t>(weight),
		                               std::bit_cast<uint32_t>(next_share), surface, plain);
	}
	date_of(last_date, row_turn.turn());
	if (!plain) {
		const int32_t h = self.graph_font()->baseline_height();
		civ3::direct_at<civ3::engine::surface_draw_text_right>(c, depth, civ3::Surface(c, own), civ3::temp_str(c).addr, u32(left + x - 10), u32(top - h + y + 0x237), length(c, civ3::temp_str(c).addr));
	}
	civ3::direct_at<civ3::engine::dataio_destruct>(c, depth, last_date.io());
	civ3::direct_at<civ3::engine::dataio_destruct>(c, depth, first_date.io());
}

void histograph_draw_side(rc::Cpu& c, VictoryStatus self) {
	// The score's parts that game_turn_score fills, and the ranking, above
	// the calls in the original's aligned frame.
	const Frame frame(c);
	const uint32_t depth = aligned_call_depth(frame, 0x1a8);
	const Local<int32_t> future = frame.local<int32_t>(depth - 0x34);
	const Local<int32_t> content = frame.local<int32_t>(depth - 0x38);
	const Local<int32_t> territory = frame.local<int32_t>(depth - 0x3c);
	const Local<int32_t> happy = frame.local<int32_t>(depth - 0x40);
	const Ranks ranks = frame.local<embed<Rank>[32]>(depth - 0xa8);
	const uint32_t s = self.form().surface().addr;
	const int32_t sp = screen_player(c);
	const bool alliances = alliances_win(c, depth);
	const int32_t own_alliance = alliances ? alliance_of(c, depth, player_at(c, sp).race()) : 0;
	const int32_t top = centred(civ3::the_scenario(c).screen_height(), self.histograph_art().height());
	const int32_t left = centred(civ3::the_scenario(c).screen_width(), self.histograph_art().width());
	const int32_t x = left + 0x32a;
	const int32_t turn_score =
	    direct_at<score::turn_score>(c, depth, sp, happy.ptr(), content.ptr(), territory.ptr(), future.ptr());
	// A value of the screen player's, or the sum of its alliance's members'.
	const auto own = [&](auto of) {
		if (!(alliances && own_alliance)) return of(player_at(c, sp));
		float sum = 0;
		for (int32_t p = 1; p < int32_t{Player::count}; ++p) {
			const Player pl = player_at(c, p);
			if (in_game(c, pl.id()) && alliance_of(c, depth, pl.race()) == own_alliance)
				sum = to_float(static_cast<double>(of(pl)) + static_cast<double>(sum));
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
		append_decimal(c, civ3::ftol(std::floor(static_cast<double>(score) + 0.5)));
	}
	at_y = fitted(c, depth, s, x, at_y, 0x96);
	set_font(c, depth, s, font(c, depth, 0xe));
	at_y = wrapped(c, depth, s, label_text(c, depth, label::summary), x, at_y, 0x96);
	const uint32_t bold = font(c, depth, 0xc, 1);
	civ3::direct_at<civ3::engine::surface_set_font>(c, depth, civ3::Surface(c, s), civ3::DrawingFont(c, font(c, depth, 0xc)), civ3::DrawingFont(c, bold), civ3::DrawingFont(c, 0), civ3::DrawingFont(c, 0));
	const int32_t part_x = x + 0xf;
	// The parts of the score: each its label, then its average (times the
	// difficulty's factor, the happy citizens twice), or its real value
	// braced with Shift held on the score page.
	const int32_t factor = the_game(c).difficulty() + 1;
	const auto part = [&](uint32_t what, int32_t width, int32_t y0, uint32_t index, const Local<int32_t>& real, int32_t times) {
		const int32_t y1 = wrapped(c, depth, s, label_text(c, depth, what), part_x, y0, width);
		temp_clear(c);
		const float average = own([&](Player pl) { return pl.score_parts()[index].get(); });
		if (real_scores(c, depth, self)) {
			format_int(c, depth, ::source_literals::str_braced_number.ptr().addr, factor * real.get() * times);
		} else {
			double v = static_cast<double>(factor) * static_cast<double>(average);
			if (times == 2) v = v + v;
			format_double(c, depth, ::source_literals::str_score_tenths.ptr().addr, v);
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
	civ3::direct_at<civ3::engine::surface_set_font>(c, depth, civ3::Surface(c, s), civ3::DrawingFont(c, font(c, depth, 0xc)), civ3::DrawingFont(c, bold2), civ3::DrawingFont(c, 0), civ3::DrawingFont(c, 0));
	clear_ranks(c, ranks);
	int32_t slots[5] = {-1, -1, -1, -1, -1};
	int32_t count = 0;
	// An entry's value: its real score with Shift held, else its averaged one.
	const auto value_of = [&](int32_t p) -> double {
		if (!real_scores(c, depth, self)) return static_cast<double>(player_at(c, p).score().get());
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
				r.value() = to_float(value_of(p) + static_cast<double>(r.value().get()));
			}
			continue;
		}
		if (!(graph_history(c).players() & bit(p)) || !shown(c, depth, self, p)) continue;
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
		civ3::direct_at<civ3::engine::surface_draw_text>(c, depth, civ3::Surface(c, s), civ3::temp_str(c).addr, u32(part_x), u32(rank_y), length(c, civ3::temp_str(c).addr));
		temp_clear(c);
		format_int(c, depth, ::civ3::source_literals::str_number.ptr().addr, civ3::ftol(std::floor(static_cast<double>(ranks[u32(self.scroll() + k)].value().get()) + 0.5)));
		rank_y = wrapped_right(c, depth, s, x + 0x82, rank_y, 0x1e);
	}
	// What the page's value is.
	temp_clear(c);
	uint32_t help;
	if (self.page() == VictoryStatus::score) help = shift_down(c, depth) && self.turn_scores() ? label::about_turn_score : label::about_score;
	else help = self.page() == VictoryStatus::power ? label::about_power : label::about_culture;
	append(c, civ3::temp_str(c).addr, label_text(c, depth, help));
	wrapped(c, depth, s, civ3::temp_str(c).addr, x, top + 0x24e, 0x96);
}

void histograph_draw_points_side(rc::Cpu& c, VictoryStatus self) {
	const Frame frame(c);
	const uint32_t depth = aligned_call_depth(frame, 0x190);
	const Ranks ranks = frame.local<embed<Rank>[32]>(depth - 0x90);
	const uint32_t s = self.form().surface().addr;
	const bool alliances = alliances_win(c, depth);
	const int32_t top = centred(civ3::the_scenario(c).screen_height(), self.histograph_art().height());
	const int32_t left = centred(civ3::the_scenario(c).screen_width(), self.histograph_art().width());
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
				r.value() = to_float(static_cast<double>(points) + static_cast<double>(r.value().get()));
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
		civ3::direct_at<civ3::engine::surface_draw_text>(c, depth, civ3::Surface(c, s), civ3::temp_str(c).addr, u32(x + 0xf), u32(rank_y), length(c, civ3::temp_str(c).addr));
		temp_clear(c);
		format_int(c, depth, ::civ3::source_literals::str_number.ptr().addr, civ3::ftol(static_cast<double>(ranks[u32(self.scroll() + k)].value().get())));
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
