// The diplomacy screen's table (civ3/include/civ3/ui/diplomacy_draw.h).

#include "civ3/net/mp_object.h"
#include "civ3/engine/native/sprites.h"
#include "civ3/engine/files.h"
#include "civ3/source_literals.h"
#include "civ3/game/player.h"
#include "civ3/ui/diplomacy_draw.h"

#include <algorithm>

#include "civ3/ui/diplomacy_text.h"

CIV3_HAND_WRITTEN(player_civ_formal_name);
CIV3_HAND_WRITTEN(player_leader_name);

namespace civ3::ui {

using namespace diplomacy_screen;

namespace {

constexpr const char* name = "diplomacy_form_draw_table";

// The rows the table shows of each list: 0x50 pixels of the surface's lines.
int32_t table_rows(rc::Cpu& c, uint32_t surface) { return divide(c, 0x50, line_height(c, surface), name); }

void draw_centered_label(rc::Cpu& c, uint32_t surface, uint32_t offset, int32_t x, int32_t y, int32_t width) {
	set_text(c, label(c, offset));
	draw_text_centered(c, surface, x, y, width);
}

// A side's head over its offers, "<who> <verb>" in blue: theirs from the
// left, ours ending at the right.
template <class Who> void draw_head(rc::Cpu& c, uint32_t surface, bool ours, Who who, uint32_t verb) {
	style_blue(c, surface);
	set_text(c, who());
	append(c, civ3::temp_str(c).addr, ::civ3::source_literals::str_space.ptr().addr);
	append(c, civ3::temp_str(c).addr, label(c, verb));
	if (ours)
		draw_text_right(c, surface, 0x2ce, 0x1ba);
	else
		draw_text(c, surface, 0x13c, 0x1ba);
}

// The tabs of the table's two views, the one shown in blue, where the two
// have deals in force.
void draw_view_tabs(rc::Cpu& c, DiplomacyForm self, bool in_force) {
	const uint32_t surface = surface_of(self);
	if (!deals(c, me(c), self.other()) && !deals(c, self.other(), me(c))) return;
	if (in_force)
		style_black(c, surface);
	else
		style_blue(c, surface);
	draw_centered_label(c, surface, labels::new_deal, 0x1cf, 0x2da, 0x61);
	if (in_force)
		style_blue(c, surface);
	else
		style_black(c, surface);
	draw_centered_label(c, surface, labels::active, 0x230, 0x2da, 0x61);
}

// With a person: the two buttons' words, and whether each side has accepted
// what is on the table (a network game's flags, or a hotseat game's, which
// the players keep of each other in hotseat_accepted).
void draw_acceptance(rc::Cpu& c, DiplomacyForm self) {
	const uint32_t surface = surface_of(self);
	const TripleList theirs = self.their_offers()[u32(self.other())], ours = self.our_offers()[u32(self.other())];
	const auto not_accepted = [&](Field<int32_t> flag, int32_t by, int32_t of) {
		if (multiplayer(c) && flag.get() == 1) return true;
		return the_game(c).is_offline_mp() && !player(c, u32(by)).hotseat_accepted()[u32(of)];
	};
	style_black(c, surface);
	const bool accept = not_accepted(the_mp_object(c).we_have_not_accepted(), me(c), self.other());
	draw_centered_label(c, surface, accept ? labels::accept : labels::do_not_accept, 0x220, 0x294, 0x55);
	const bool send = the_game(c).is_offline_mp() && (theirs.count() != 0 || ours.count() != 0);
	draw_centered_label(c, surface, send ? labels::send : labels::exit_talk, 0x27a, 0x294, 0x55);
	if (not_accepted(the_mp_object(c).we_have_not_accepted(), me(c), self.other())) {
		style_red(c, surface);
		draw_centered_label(c, surface, labels::we_not_accepted, 0x140, 0x26c, 0xc2);
	} else {
		style_blue(c, surface);
		draw_centered_label(c, surface, labels::we_accepted, 0x140, 0x26c, 0xc2);
	}
	if (not_accepted(the_mp_object(c).they_have_not_accepted(), self.other(), me(c))) {
		style_red(c, surface);
		draw_centered_label(c, surface, labels::they_not_accepted, 0x140, 0x248, 0xc2);
	} else {
		style_blue(c, surface);
		draw_centered_label(c, surface, labels::they_accepted, 0x140, 0x248, 0xc2);
	}
}

// One side's offers from its first row shown, and its arrows; whether one of
// the offers lasts over turns.
bool draw_offers(rc::Cpu& c, DiplomacyForm self, bool ours) {
	const uint32_t surface = surface_of(self);
	const TripleList list = ours ? self.our_offers()[u32(self.other())] : self.their_offers()[u32(self.other())];
	const auto first = [&]() -> int32_t { return ours ? self.first_our_offer() : self.first_their_offer(); };
	bool lasts = false;
	uint32_t y = 0x1cc;
	int32_t n = 0;
	for (TripleNode offer = *list.head(); offer; offer = *offer.next()) {
		const int32_t kind = offer.item()[0], id = offer.item()[1], amount = offer.item()[2];
		if (n >= first()) {
			const int32_t row = n - first();
			if (row < table_rows(c, surface)) {
				// Blue under the mouse, and a treaty also where the mouse is
				// over its row on the other side.
				const auto hovered = [&] {
					if (self.mode() != 2) return false;
					if ((ours ? self.hovered_our_offer() : self.hovered_their_offer()) == row) return true;
					const int32_t across = ours ? self.hovered_their_offer() : self.hovered_our_offer();
					const int32_t across_first = ours ? self.first_their_offer() : self.first_our_offer();
					return across != -1 && across == n - across_first && (kind == 0 || kind == 1 || kind == 2);
				};
				if (hovered())
					style_blue(c, surface);
				else
					style_black(c, surface);
				civ3::temp_str(c).bytes()[0] = 0;
				direct<deal_item_text>(c, self, gaddr<char>(civ3::temp_str(c).addr), kind, id, amount);
				if (ours)
					draw_text_right(c, surface, 0x2ce, static_cast<int32_t>(y));
				else
					draw_text(c, surface, 0x13c, static_cast<int32_t>(y));
				y += u32(line_height(c, surface));
			}
		}
		++n;
		if (direct<civ3::diplomacy::item_lasts>(c, kind, id, amount)) lasts = true;
	}
	const uint32_t arrows_x = ours ? 0x2d6 : 0x119;
	if (first() > 0) civ3::direct<civ3::engine::sprite_draw>(c, civ3::Sprite(c, self.up_arrow().addr),
		civ3::Surface(c, surface), arrows_x, 0x1dc, civ3::Palette(c, 0));
	const int32_t below = static_cast<int32_t>(u32(list.count()) - u32(table_rows(c, surface)));
	if (first() < below) civ3::direct<civ3::engine::sprite_draw>(c, civ3::Sprite(c, self.down_arrow().addr),
		civ3::Surface(c, surface), arrows_x, 0x1f4, civ3::Palette(c, 0));
	return lasts;
}

// How long the deal on the table lasts, in red, where an offer lasts: with
// such offers on both sides, by whether peace (the treaties' first item) is
// on the table.
void draw_duration(rc::Cpu& c, DiplomacyForm self, bool theirs_last, bool ours_last) {
	const uint32_t surface = surface_of(self);
	if (!theirs_last && !ours_last) return;
	style_red(c, surface);
	uint32_t text = labels::lasts_twenty_turns;
	if (theirs_last && ours_last)
		text = self.items()[DiplomacyForm::treaties][0].offered() ? labels::lasts_until_war : labels::lasts_or_canceled;
	draw_centered_label(c, surface, text, 0x13c, 0x232, 0x192);
}

// The two sides' heads over the offers: what was given once a deal is made
// (outcome 3), a person's or the AI's own proposal by the leader's name,
// else what the player wants and offers.
void draw_offer_heads(rc::Cpu& c, DiplomacyForm self) {
	const uint32_t surface = surface_of(self);
	const auto has = [&](bool ours) {
		return (ours ? self.our_offers() : self.their_offers())[u32(self.other())].count() != 0;
	};
	const auto other = [&] { return player(c, u32(self.other())); };
	const auto we = [&] { return label(c, labels::we); };
	const auto leader = [&] { return civ3::direct<civ3::players::leader_name>(c, civ3::Player(c, other().addr)).addr; };
	if (self.outcome() == 3) {
		const auto they = [&] {
			return with_person(c, self) ? civ3::direct<civ3::players::civ_formal_name>(c,
				civ3::Player(c, other().addr)).addr : label(c, labels::they);
		};
		if (has(false)) draw_head(c, surface, false, they, labels::gave);
		if (has(true)) draw_head(c, surface, true, we, labels::gave);
	} else if (with_person(c, self)) {
		if (has(false)) draw_head(c, surface, false, leader, labels::offers);
		if (has(true)) draw_head(c, surface, true, we, labels::offer);
	} else if (self.their_proposal()) {
		if (has(false)) draw_head(c, surface, false, leader, labels::offers);
		if (has(true)) draw_head(c, surface, true, leader, labels::wants);
	} else {
		if (has(false)) draw_head(c, surface, false, we, labels::want);
		if (has(true)) draw_head(c, surface, true, we, labels::offer);
	}
}

// The grey of a deal's item that still binds: the fewer turns, the darker.
// Its level is 0x8000294a's green, RGB555's: the original asks jgl's
// IsRGB565 (slot 0xb4) seven times, which answers 0
// (jgl/include/jgl/surface.h, SurfaceFormat).
uint32_t binding_grey(rc::Cpu& c, int32_t end_turn) {
	constexpr uint32_t level = (0x8000294au >> 2) & 0xf8;
	const int32_t turn = the_game(c).turn();
	const int32_t faded = static_cast<int32_t>((u32(turn) - u32(end_turn) + 0x14) * level) / 0x14;
	const uint32_t grey = (level - u32(faded)) & 0xff;
	return pixel(grey, grey, grey);
}

// The deals in force: each deal's items of both sides side by side, from the
// first row shown, and the arrows. A deal is a head on each player's list (its
// items' count, and on ours the turn it binds until) and then its items.
void draw_deals(rc::Cpu& c, DiplomacyForm self) {
	const uint32_t surface = surface_of(self);
	uint32_t y_theirs = 0x1cc, y_ours = 0x1cc;
	int32_t row = 0;
	TripleNode theirs = deals(c, self.other(), me(c)), ours = deals(c, me(c), self.other());
	while (theirs && ours) {
		const int32_t end_turn = ours.item()[2];
		const int32_t their_count = theirs.item()[1], our_count = ours.item()[1];
		theirs = *theirs.next();
		ours = *ours.next();
		const int32_t rows = std::max(their_count, our_count);
		const auto draw_items = [&](TripleNode& item, int32_t count, bool our_side, uint32_t& y) {
			for (int32_t k = 0; k < count && item && item.item()[0] >= 0; ++k, item = *item.next()) {
				const int32_t first = self.first_deal();
				const int32_t shown = static_cast<int32_t>(u32(k) - u32(first) + u32(row));
				if (shown < 0 || shown >= table_rows(c, surface)) continue;
				if (end_turn > the_game(c).turn()) {
					style(c, surface, binding_grey(c, end_turn));
				} else {
					// Blue with the mouse over the deal's rows.
					const int32_t hovered = our_side ? self.hovered_our_offer() : self.hovered_their_offer();
					if (row - first <= hovered && rows - first + row > hovered)
						style_blue(c, surface);
					else
						style_black(c, surface);
				}
				civ3::temp_str(c).bytes()[0] = 0;
				const int32_t turn = the_game(c).turn();
				if (end_turn > turn) {
					append(c, civ3::temp_str(c).addr, ::civ3::source_literals::str_open_paren.ptr().addr);
					append_number(c, civ3::temp_str(c).addr, static_cast<int32_t>(u32(end_turn) - u32(turn)));
					append(c, civ3::temp_str(c).addr, ::civ3::source_literals::str_close_paren.ptr().addr);
					append(c, civ3::temp_str(c).addr, ::civ3::source_literals::str_space.ptr().addr);
				}
				direct<deal_item_text>(c, self, gaddr<char>(civ3::temp_str(c).addr), item.item()[0], item.item()[1], item.item()[2]);
				if (our_side)
					draw_text_right(c, surface, 0x2ce, static_cast<int32_t>(y));
				else
					draw_text(c, surface, 0x13c, static_cast<int32_t>(y));
				y += u32(line_height(c, surface));
			}
		};
		draw_items(theirs, their_count, false, y_theirs);
		draw_items(ours, our_count, true, y_ours);
		y_theirs = y_ours = static_cast<uint32_t>(std::max(static_cast<int32_t>(y_theirs), static_cast<int32_t>(y_ours)));
		row = static_cast<int32_t>(u32(row) + u32(rows));
	}
	if (self.first_deal() > 0) civ3::direct<civ3::engine::sprite_draw>(c, civ3::Sprite(c, self.up_arrow().addr),
		civ3::Surface(c, surface), 0x2d6, 0x1dc, civ3::Palette(c, 0));
	const int32_t below = static_cast<int32_t>(u32(row) - u32(table_rows(c, surface)));
	if (self.first_deal() < below) civ3::direct<civ3::engine::sprite_draw>(c,
		civ3::Sprite(c, self.down_arrow().addr), civ3::Surface(c, surface), 0x2d6, 0x1f4, civ3::Palette(c, 0));
}

} // namespace

void diplomacy_form_draw_table(rc::Cpu& c, DiplomacyForm self) {
	const uint32_t surface = surface_of(self);
	set_font(c, surface, 0);
	if (self.trade_state() == 1) {
		if (with_person(c, self)) draw_acceptance(c, self);
		if (self.mode() == 2) {
			const TripleList theirs = self.their_offers()[u32(self.other())], ours = self.our_offers()[u32(self.other())];
			if (theirs.count() != 0 || ours.count() != 0) {
				style_black(c, surface);
				draw_centered_label(c, surface, labels::clear_table, 0x16e, 0x2da, 0x61);
			}
			draw_view_tabs(c, self, false);
		}
		const bool theirs_last = draw_offers(c, self, false);
		const bool ours_last = draw_offers(c, self, true);
		draw_duration(c, self, theirs_last, ours_last);
		draw_offer_heads(c, self);
	} else if (self.trade_state() == 2) {
		if (self.mode() == 2) draw_view_tabs(c, self, true);
		draw_deals(c, self);
		const auto leader = [&] { return civ3::direct<civ3::players::leader_name>(c,
			civ3::Player(c, player(c, u32(self.other())).addr)).addr; };
		if (deals(c, self.other(), me(c))) draw_head(c, surface, false, leader, labels::gives);
		if (deals(c, me(c), self.other())) draw_head(c, surface, true, [&] { return label(c, labels::we); }, labels::give);
	}
}

} // namespace civ3::ui

CIV3_ADAPTER(diplomacy_form_draw_table, civ3::ui::diplomacy_form_draw_table);
