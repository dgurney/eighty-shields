// The diplomacy screen's answer to the mouse's moves
// (civ3/include/civ3/ui/diplomacy_draw.h).

#include "civ3/ui/front_end.h"
#include "civ3/ui/city_form.h"
#include "civ3/guest/frame.h"
#include "civ3/engine/startup.h"
#include "civ3/ui/controls.h"
#include "civ3/engine/window.h"
#include "civ3/source_literals.h"
#include "civ3/ui/source_literals.h"
#include "civ3/ui/diplomacy_draw.h"

#include <algorithm>

#include "civ3/ui/diplomacy_text.h"
#include "civ3/game/state.h"
#include "civ3/ui/state.h"

namespace civ3::ui {

using namespace diplomacy_screen;

namespace {

constexpr const char* name = "diplomacy_form_mouse_move";

// The force feedback's effects.
bool feedback_on() { return civ3::engine::feedback_on() != 0; }
void play(gaddr<const char> effect) { civ3::engine::feedback_play(effect); }
void play_left() { play(::civ3::source_literals::str_mouseoverleft.ptr()); }

int32_t radio_height() { return radio_button_sprites()[0].height; }

// Where the lists of what can be traded end: higher in a network game with a
// person, over the expressions.
int32_t list_bottom(DiplomacyForm* self) {
	return civ3::net::is_multiplayer() && with_person(self) ? static_cast<int32_t>(0x277 - static_cast<uint32_t>(radio_height()) * 4) : 0x266;
}

int32_t table_rows(Surface* surface) { return civ3::checked_div(0x50, line_height(surface), name); }

// What the mouse is over in a list of what can be traded.
struct ListHover {
	int32_t category = -1;   // 11 past the last row, -1 where the mouse is over no list
	int32_t item = -1;       // its place among the category's items shown, or -1 on the category's own row
	bool ours = false;       // the list is ours, not theirs
	bool has_entry = false;  // the Civilopedia has an entry for it
};

// The row of a list under the mouse while the two trade: its category, and
// under an expanded one the item.
ListHover find_list_hover(DiplomacyForm* self, int32_t x, int32_t y) {
	ListHover hover;
	const bool over_ours = x >= 0x319 && x <= 0x3de, over_theirs = x >= 0x2c && x <= 0xf1;
	if ((!over_ours && !over_theirs) || y < 0xe4) return hover;
	if (y > list_bottom(self)) return hover;
	if (self->mode != 2 || self->trade_state != 1) return hover;
	// With a person only our list is shown.
	if (with_person(self) && !over_ours) return hover;
	hover.ours = over_ours;
	const int32_t first = over_ours ? self->first_ours : self->first_theirs;
	uint32_t row = static_cast<uint32_t>(civ3::checked_div(y - 0xe4, line_height(surface_of(self)), name)) + static_cast<uint32_t>(first);
	for (int32_t k = 0; k < DiplomacyForm::category_count; ++k) {
		if (!(over_ours ? self->our_open : self->their_open)[k]) continue;
		if (row == 0) {
			hover.category = k;
			hover.has_entry = k < DiplomacyForm::maps || k == DiplomacyForm::strategic_resources || k == DiplomacyForm::luxuries;
			return hover;
		}
		if (!self->expanded[k]) {
			--row;
			continue;
		}
		const int32_t count = (over_ours ? self->our_counts : self->their_counts)[k];
		if (static_cast<int32_t>(row) <= count) {
			// The original finds the item by walking the category's items
			// that are shown, which the count says are there.
			hover.category = k;
			hover.item = static_cast<int32_t>(row - 1);
			hover.has_entry = k < DiplomacyForm::maps || k == DiplomacyForm::strategic_resources ||
			                  k == DiplomacyForm::luxuries || k == DiplomacyForm::technologies;
			return hover;
		}
		row -= 1 + static_cast<uint32_t>(count);
	}
	hover.category = DiplomacyForm::category_count;
	return hover;
}

// The effect for a list's row that the mouse came to: the left one where
// what it is over can be traded, the right one where the Civilopedia has it,
// or the one of both.
void play_list_effect(DiplomacyForm* self, const ListHover& hover) {
	if (hover.category >= DiplomacyForm::category_count || hover.category <= -1) return;
	const uint32_t category = static_cast<uint32_t>(hover.category);
	bool tradeable;
	if (hover.item == -1) {
		tradeable = (hover.ours ? self->our_counts : self->their_counts)[static_cast<int32_t>(category)] != 0;
	} else {
		const TradableItem* items = self->items[static_cast<int32_t>(category)];
		uint32_t j = ~0u;
		int32_t shown = -1;
		do {
			++j;
			TradableItem* item = civ3::cast<TradableItem*>((items + static_cast<int32_t>(j)));
			if (hover.ours ? item->ours && !(item->offered & 2) : item->theirs && !(item->offered & 1)) ++shown;
		} while (shown < hover.item);
		tradeable = hover.ours ? civ3::cast<TradableItem*>((items + static_cast<int32_t>(j)))->ours_tradable != 0 : civ3::cast<TradableItem*>((items + static_cast<int32_t>(j)))->theirs_tradable != 0;
	}
	if (tradeable)
		play(hover.has_entry ? ::civ3::source_literals::str_mouseoverleftright.ptr() : ::civ3::source_literals::str_mouseoverleft.ptr());
	else if (hover.has_entry)
		play(::civ3::source_literals::str_mouseoverright.ptr());
}

// The row of the player's choices that the choice under the mouse starts
// at, or -1. The choices fill nine rows from the bottom, from the fourth
// line under the other's words.
int32_t find_choice(DiplomacyForm* self, int32_t x, int32_t y) {
	Surface* surface = surface_of(self);
	if (x < 0x130 || x > 0x2d8) return -1;
	const uint32_t shift = static_cast<uint32_t>(table_shift(self));
	const uint32_t top = static_cast<uint32_t>(line_height(surface)) * 3 + shift + 0x15e;
	if (y < static_cast<int32_t>(top)) return -1;
	uint32_t lines = static_cast<uint32_t>(line_height(surface)) * 3;
	lines += static_cast<uint32_t>(line_height(surface));
	if (y > static_cast<int32_t>(shift + lines * 3 + 0x15e)) return -1;
	const uint32_t offset = static_cast<uint32_t>(y) - static_cast<uint32_t>(line_height(surface)) * 3 - shift - 0x15e;
	const int32_t row = civ3::checked_div(static_cast<int32_t>(offset), line_height(surface), name);
	// From the last choice up, the first that starts at or above the row.
	uint32_t start = static_cast<uint32_t>(choice_rows(self, name));
	bool found = false;
	for (TripleNode* choice = &*self->our_choices.tail; choice; choice = choice->prev) {
		if (row >= static_cast<int32_t>(start)) {
			found = true;
			break;
		}
		start -= static_cast<uint32_t>(choice->item[2]);
	}
	if (!found && row < static_cast<int32_t>(start)) return -1;
	return row < choice_rows(self, name) ? static_cast<int32_t>(start) : -1;
}

// The table's rows under the mouse while the two trade. A treaty binds both
// sides, so its row counts for the other side too where the mouse is over
// none there.
bool hover_offers(DiplomacyForm* self, int32_t x, int32_t y) {
	Surface* surface = surface_of(self);
	const auto row_at = [&](int32_t left, int32_t right) {
		if (x < left || x > right || y < 0x1cc || y > 0x21c) return -1;
		return civ3::checked_div(y - 0x1cc, line_height(surface), name);
	};
	// Whether the row the mouse came to holds a treaty; the effect, unless
	// the mouse was on the treaty's row of the other side. The original
	// takes the row's offer from the list's start, whatever its first row
	// shown.
	const auto treaty = [&](TripleList* list, int32_t row, int32_t was, int32_t across) {
		if (row == was || row <= -1 || row >= list->count) return false;
		TripleNode* offer = &*list->head;
		for (int32_t n = row; n > 0; --n)
			if (offer) offer = offer->next;
		const int32_t kind = offer->item[0];
		const bool binds_both = kind == DiplomacyForm::treaties || kind == DiplomacyForm::alliances || kind == DiplomacyForm::embargoes;
		if ((!binds_both || across != row) && feedback_on()) play_left();
		return binds_both;
	};
	const uint32_t other = static_cast<uint32_t>(self->other);
	const int32_t their_row = row_at(0x13c, 0x205);
	bool mutual = treaty(&self->their_offers[static_cast<int32_t>(other)], their_row, self->hovered_their_offer, self->hovered_our_offer);
	const int32_t our_row = row_at(0x205, 0x2ce);
	if (treaty(&self->our_offers[static_cast<int32_t>(other)], our_row, self->hovered_our_offer, self->hovered_their_offer)) mutual = true;
	const bool changed = self->hovered_their_offer != their_row || self->hovered_our_offer != our_row;
	self->hovered_their_offer = mutual && their_row == -1 && our_row != -1 ? our_row : their_row;
	self->hovered_our_offer = mutual && their_row != -1 && our_row == -1 ? their_row : our_row;
	return changed;
}

// The table's row under the mouse while it shows the deals in force, with
// the effect where a deal that binds no longer is under it. The original
// leaves a deal's items at the effect without stepping past the rest, and
// goes on from there as if at the next deal's head.
bool hover_deals(DiplomacyForm* self, int32_t x, int32_t y) {
	Surface* surface = surface_of(self);
	int32_t row = -1;
	if (x >= 0x13c && x <= 0x2ce && y >= 0x1cc && y <= 0x21c) row = civ3::checked_div(y - 0x1cc, line_height(surface), name);
	if (row == self->hovered_our_offer) return false;
	self->hovered_their_offer = row;
	self->hovered_our_offer = row;
	if (!feedback_on()) return true;
	TripleNode* theirs = deals(self->other, civ3::screen_player()), *ours = deals(civ3::screen_player(), self->other);
	uint32_t n = 0;
	while (theirs && ours) {
		const int32_t end_turn = ours->item[2];
		const int32_t our_count = ours->item[1], their_count = theirs->item[1];
		ours = ours->next;
		theirs = theirs->next;
		const uint32_t rows = static_cast<uint32_t>(std::max(their_count, our_count));
		const auto items = [&](TripleNode*& item, int32_t count, bool our_side) {
			for (int32_t k = 0; k < count; ++k) {
				const uint32_t first = static_cast<uint32_t>(self->first_deal);
				const int32_t shown = static_cast<int32_t>(n - first + static_cast<uint32_t>(k));
				if (shown >= 0 && shown < table_rows(surface)) {
					const int32_t hovered = our_side ? self->hovered_our_offer : self->hovered_their_offer;
					if (end_turn <= the_game().turn && static_cast<int32_t>(n - first) <= hovered &&
					    static_cast<int32_t>(rows - first + n) > hovered) {
						play_left();
						return;
					}
					line_height(surface);
				}
				if (item) item = item->next;
			}
		};
		items(theirs, their_count, false);
		items(ours, our_count, true);
		n += rows;
	}
	return true;
}

// The effect over a box the mouse came to, where a click there would do
// something; the box to remember, which is none for the table, and for the
// second button once it was remembered.
int32_t box_effect(DiplomacyForm* self, int32_t box) {
	using F = DiplomacyForm;
	Surface* surface = surface_of(self);
	const uint32_t other = static_cast<uint32_t>(self->other);
	TripleList* theirs = &self->their_offers[static_cast<int32_t>(other)], *ours = &self->our_offers[static_cast<int32_t>(other)];
	const bool came = self->hovered_box != box;
	const bool trading = self->trade_state == 1;
	const auto any_deals = [&] { return deals(civ3::screen_player(), self->other) || deals(self->other, civ3::screen_player()); };
	// The rows of a list of what can be traded that its room does not hold.
	const auto rows_below = [&](bool our_side) {
		uint32_t rows = 0;
		for (uint32_t k = 0; k < F::category_count; ++k) {
			if (!(our_side ? self->our_open : self->their_open)[k]) continue;
			++rows;
			if (self->expanded[k]) rows += static_cast<uint32_t>((our_side ? self->our_counts : self->their_counts)[k]);
		}
		const int32_t room = civ3::net::is_multiplayer() && with_person(self) ? static_cast<int32_t>(0x193 - static_cast<uint32_t>(radio_height()) * 4) : 0x182;
		return static_cast<int32_t>(rows - static_cast<uint32_t>(civ3::checked_div(room, line_height(surface), name)));
	};
	const auto offers_below = [&](TripleList* list) {
		return static_cast<int32_t>(static_cast<uint32_t>(list->count) - static_cast<uint32_t>(table_rows(surface)));
	};
	// The rows of the deals in force: of each, as many as the side with more.
	const auto deals_below = [&] {
		TripleNode* their_deal = deals(self->other, civ3::screen_player()), *our_deal = deals(civ3::screen_player(), self->other);
		uint32_t rows = 0;
		while (their_deal && our_deal) {
			const int32_t their_count = their_deal->item[1], our_count = our_deal->item[1];
			rows += static_cast<uint32_t>(std::max(their_count, our_count));
			// Past the head and its items, or as far as the list goes.
			for (int32_t k = static_cast<int32_t>(static_cast<uint32_t>(their_count) + 1); k > 0 && their_deal; --k) their_deal = their_deal->next;
			for (int32_t k = static_cast<int32_t>(static_cast<uint32_t>(our_count) + 1); k > 0 && our_deal; --k) our_deal = our_deal->next;
		}
		return static_cast<int32_t>(rows - static_cast<uint32_t>(table_rows(surface)));
	};
	bool effect = false;
	switch (box) {
	case F::clear_table_box:
		effect = came && self->mode == 2 && trading && (theirs->count != 0 || ours->count != 0);
		break;
	case F::new_deal_box:
		effect = came && self->mode == 2 && self->trade_state == 2 && any_deals();
		break;
	case F::active_deals_box:
		effect = came && self->mode == 2 && trading && any_deals();
		break;
	case F::ours_up_box:
		effect = came && self->first_ours > 0;
		break;
	case F::ours_down_box:
		effect = came && self->first_ours < rows_below(true);
		break;
	case F::theirs_up_box:
		effect = came && !with_person(self) && self->first_theirs > 0;
		break;
	case F::theirs_down_box:
		effect = came && !with_person(self) && self->first_theirs < rows_below(false);
		break;
	case F::their_offers_up_box:
		effect = came && self->first_their_offer > 0;
		break;
	case F::their_offers_down_box:
		effect = came && self->first_their_offer < offers_below(theirs);
		break;
	case F::our_offers_up_box:
		effect = came && (trading ? self->first_our_offer : self->first_deal) > 0;
		break;
	case F::our_offers_down_box:
		effect = came && (trading ? self->first_our_offer < offers_below(ours) : self->first_deal < deals_below());
		break;
	case F::advisor_head_box:
	case F::advisor_words_box:
		effect = came && !with_person(self);
		break;
	case F::accept_box:
		effect = came && with_person(self);
		break;
	case F::send_box:
		if (!came) return -1;
		effect = with_person(self);
		break;
	default:
		return -1;
	}
	if (effect) play_left();
	return box;
}

// The Civilopedia's cursor over an item that has an entry.
void set_cursor(DiplomacyForm* self, bool has_entry) {
	if (self->book_cursor && !has_entry) {
		civ3::engine::window_set_cursor(civ3::cast<civ3::Window*>(self), 0x7f00);
		self->book_cursor = 0;
	} else if (!self->book_cursor && has_entry) {
		civ3::engine::window_set_cursor_image(civ3::cast<civ3::Window*>(self), &screen_cursor_sprites()[static_cast<int32_t>(city_cursor_index)], cursor_hot_x()[static_cast<int32_t>(city_cursor_index)], cursor_hot_y()[static_cast<int32_t>(city_cursor_index)]);
		self->book_cursor = 1;
	}
}

// A network game's expression under the mouse, drawn again as it changes.
void hover_expressions(DiplomacyForm* self, int32_t x, int32_t y) {
	Sprite* radio = &radio_button_sprites()[0];
	const uint32_t height = static_cast<uint32_t>(radio->height);
	int32_t hovered = -1;
	if (x >= 0x31c && x < static_cast<int32_t>(static_cast<uint32_t>(radio->width) + 0x31c) && y < 0x286 &&
	    y >= static_cast<int32_t>(0x280 - height * 3))
		hovered = civ3::checked_div(static_cast<int32_t>(height * 3 + static_cast<uint32_t>(y) - 0x280), static_cast<int32_t>(height + 2), name);
	else if (self->hovered_expression == -1)
		return;
	self->hovered_expression = hovered;
	diplomacy_form_draw_expressions(self, false);
	self->drawn_expressions = 1;
}

} // namespace

void diplomacy_form_mouse_move(DiplomacyForm* self, int32_t x, int32_t y) {
	Surface* surface = surface_of(self);
	const bool book_cursor = (the_game().preferences & 0x80000) != 0;
	bool redraw_choices = false, redraw_ours = false, redraw_theirs = false, redraw_table = false;

	ListHover list;
	if (book_cursor || feedback_on()) list = find_list_hover(self, x, y);
	if (book_cursor) set_cursor(self, list.has_entry);

	const int32_t choice = find_choice(self, x, y);
	if (choice != self->hovered_choice) {
		if (self->trade_state != 2 && choice != -1 && feedback_on()) play_left();
		self->hovered_choice = choice;
		redraw_choices = true;
	}

	if (self->mode == 2) {
		int32_t row = -1;
		if (x >= 0x319 && x <= 0x3de && y >= 0xe4 && y <= list_bottom(self))
			row = civ3::checked_div(y - 0xe4, line_height(surface), name);
		if (row != self->hovered_ours) {
			if (feedback_on() && row != -1) play_list_effect(self, list);
			self->hovered_ours = row;
			redraw_ours = true;
		}
		row = -1;
		if (x >= 0x2c && x <= 0xf1 && y >= 0xe4 && y <= 0x266 && !with_person(self))
			row = civ3::checked_div(y - 0xe4, line_height(surface), name);
		if (row != self->hovered_theirs) {
			if (feedback_on() && row != -1) play_list_effect(self, list);
			self->hovered_theirs = row;
			redraw_theirs = true;
		}
		if (self->trade_state == 1)
			redraw_table = hover_offers(self, x, y);
		else if (self->trade_state == 2)
			redraw_table = hover_deals(self, x, y);
	}

	int32_t box = -1;
	if (feedback_on()) {
		// The box's id, where the original's frame has it for the search to
		// fill; the search's call goes below it.
		civ3::storage_t<int32_t> found_storage{};
		civ3::Local<int32_t> found = civ3::local_view<int32_t>(found_storage);
		if (region_map_at(&self->boxes, x, y, found.ptr().as<uint32_t>(), gaddr<uint32_t>(nullptr)) != -1)
			box = box_effect(self, found.get());
	}

	if (with_person(self) && !the_game().is_offline_mp) hover_expressions(self, x, y);

	// A network game draws the whole screen again.
	if (civ3::net::is_multiplayer()) {
		if (redraw_choices || redraw_ours || redraw_theirs || redraw_table) self->form.window.paint();
		self->hovered_box = box;
		return;
	}
	if (redraw_choices && !with_person(self)) {
		diplomacy_form_draw_our_choices(self);
		self->drawn_choices = 1;
	}
	if (redraw_ours) {
		diplomacy_form_draw_tradeable_items(self, 2);
		self->drawn_ours = 1;
	}
	if (redraw_theirs && !with_person(self)) {
		diplomacy_form_draw_tradeable_items(self, 1);
		self->drawn_theirs = 1;
	}
	if (redraw_table) {
		diplomacy_form_draw_table(self);
		self->drawn_table = 1;
	}
	self->hovered_box = box;
}

} // namespace civ3::ui

