// The diplomacy screen's right click (civ3/include/civ3/ui/diplomacy_window.h).

#include "civ3/guest/bytes.h"
#include "civ3/ui/front_end.h"
#include "civ3/ui/native/popup_setters.h"
#include "civ3/engine/files.h"
#include "civ3/engine/native/text_alignment.h"
#include "civ3/net/multiplayer.h"
#include "civ3/ui/main_screen.h"
#include "civ3/source_literals.h"
#include "civ3/ui/source_literals.h"
#include "civ3/ui/diplomacy_window.h"

#include <cstring>

#include "civ3/crt/strings.h"
#include "civ3/game/game.h"
#include "civ3/game/player.h"
#include "civ3/guest/override.h"
#include "civ3/ui/civilopedia.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/popup.h"

CIV3_HAND_WRITTEN(is_multiplayer);
CIV3_HAND_WRITTEN(get_popup_form);
CIV3_HAND_WRITTEN(popup_show);
CIV3_HAND_WRITTEN(popup_set_position);
CIV3_HAND_WRITTEN(surface_line_height);

namespace civ3::ui {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

// The popup's slot that measures it before it is shown (popup.h's ready).
constexpr uint32_t strategic = DiplomacyForm::strategic_resources, luxuries = DiplomacyForm::luxuries,
                   gold = DiplomacyForm::gold, technologies = DiplomacyForm::technologies;

} // namespace

void diplomacy_form_right_click(rc::Cpu& c, DiplomacyForm self, int32_t x, int32_t y) {
	// The box's id and the amount's digits, where the original's frame has
	// them; the calls go below it.
	constexpr uint32_t depth = 0x64;

	civ3::storage_t<uint32_t> id_at_storage{};
	const auto id_at = civ3::local_view<uint32_t>(id_at_storage);
	civ3::storage_t<char[0x50]> digits_storage{};
	const auto digits = civ3::local_view<char[0x50]>(digits_storage);
	const Popup popup = Popup(c, civ3::direct_at<civ3::ui::get_popup_form>(c, depth));
	const Civilopedia pedia = civ3::the_civilopedia(c);
	const auto paint = [&] { self.as<::civ3::Window>().paint_at(c, depth); };
	const auto multiplayer = [&] { return static_cast<uint8_t>(civ3::direct_at<civ3::net::is_multiplayer>(c, depth)) != 0; };
	const auto person = [&] { return (the_game(c).human_players() & (1u << (player(c, self.other()).id() & 31))) != 0; };
	const auto trading = [&] { return self.mode() == 2 && self.trade_state() == 1; };
	// The rows that `pixels` are, in the screen's font.
	const auto rows = [&](int32_t pixels) {
		const auto height = static_cast<int32_t>(civ3::direct_at<civ3::engine::surface_line_height>(c, depth,
			self.form().surface()));
		if (height == 0 || (height == -1 && pixels == INT32_MIN)) divide_error(c, "diplomacy_form_right_click");
		return pixels / height;
	};
	const auto open = [&](gaddr<const char> key) { direct_at<civilopedia_open>(c, depth, pedia, key, uint8_t{1}); };

	// The lists of what can be traded: ours and theirs, down to where a
	// network game with a person shows the expressions, four radio buttons
	// high.
	const bool ours = x >= 0x319 && x <= 0x3de;
	if ((ours || (x >= 0x2c && x <= 0xf1)) && y >= 0xe4 &&
	    y <= (multiplayer() && person()
	              ? static_cast<int32_t>(0x277 - u32(radio_button_sprites(c)[0].height().get()) * 4)
	              : 0x266)) {
		if (!trading() || (person() && !ours)) return paint();
		// The row under the mouse: a category's, or one of its items' where
		// it is expanded. The Civilopedia opens at the treaties' concept
		// for the first three categories, and at the resources' for theirs
		// or at the resource's or the technology's page.
		int32_t row = ours ? self.first_ours() : self.first_theirs();
		row += rows(static_cast<int32_t>(u32(y) - 0xe4));
		for (uint32_t k = 0; k < 11; ++k) {
			if (!(ours ? self.our_open()[k] : self.their_open()[k])) continue;
			if (row == 0) {
				if (k < 3) open(::civ3::source_literals::str_gcon_agreements.ptr());
				else if (k == strategic) open(::civ3::source_literals::str_gcon_resources_strategic.ptr());
				else if (k == luxuries) open(::civ3::source_literals::str_gcon_resources_luxury.ptr());
				return paint();
			}
			if (!self.expanded()[k]) {
				--row;
				continue;
			}
			const int32_t count = ours ? self.our_counts()[k] : self.their_counts()[k];
			if (row > count) {
				row = static_cast<int32_t>(u32(row) - 1 - u32(count));
				continue;
			}
			// The row's item: of those the side has and has not offered.
			const civ3::gaddr<TradableItem> items = self.items()[k].get();
			uint32_t j = 0;
			for (int32_t shown = 0;; ++j) {
				const TradableItem item = TradableItem(c, items.plus(static_cast<int32_t>(j)));
				if (!(ours ? item.ours() : item.theirs()) || (item.offered() & (ours ? 2u : 1u))) continue;
				if (shown == row - 1) break;
				++shown;
			}
			if (k < 3) {
				open(::civ3::source_literals::str_gcon_agreements.ptr());
			} else if (k == strategic || k == luxuries || k == technologies) {
				const int32_t kind = k == strategic ? 3 : k == luxuries ? 2 : 6;
				const int32_t entry = direct_at<civilopedia_link>(c, depth, pedia, static_cast<int32_t>(j), kind);
				direct_at<civilopedia_show_entry>(c, depth, pedia, entry, uint8_t{1});
			}
			return paint();
		}
		return paint();
	}

	// The table: an offer of gold, whose amount a popup asks anew.
	if (direct_at<region_map_at>(c, depth, self.boxes(), x, y, id_at.ptr(), gaddr<uint32_t>(nullptr)) == -1) return paint();
	if (id_at.get() != DiplomacyForm::table_box || !trading()) return paint();
	const bool in_rows = y >= 0x1cc && y <= 0x21c;
	const bool theirs = x >= 0x13c && x <= 0x205 && in_rows && !person();
	if (!theirs && !(x >= 0x205 && x <= 0x2ce && in_rows)) return paint();
	const TripleList list = (theirs ? self.their_offers() : self.our_offers())[u32(self.other())];
	const int32_t row = rows(static_cast<int32_t>(u32(y) - 0x1cc)) + (theirs ? self.first_their_offer() : self.first_our_offer());
	if (row >= list.count()) return paint();
	TripleNode offer{c, list.head().get()};
	for (int32_t k = row; k > 0; --k) {
		if (offer) offer = TripleNode{c, offer.next().get()};
	}
	if (offer.item()[0] != static_cast<int32_t>(gold)) return paint();
	civ3::temp_str(c).bytes()[0] = 0;
	crt::write_decimal(c, digits.ptr().as<char>(), offer.item()[2]);
	civ3::bytes_of(civ3::temp_str(c)).strcat(civ3::bytes_of(digits));
	popup.set_script_text_at(c, depth, civ3::script_path(c).ptr(), ::civ3::source_literals::str_askgold.ptr(), 6, civ3::temp_str(c).ptr(), 0x44, 0);
	popup.prepare_to_show_at(c, depth);
	{
		// In the middle of the 1024 by 768 screen.
		const int32_t top = static_cast<int32_t>(0x300 - u32(popup.height())) / 2;
		const int32_t left = static_cast<int32_t>(0x400 - u32(popup.width())) / 2;
		civ3::direct_at<civ3::ui::popup_set_position>(c, depth, popup, left, top);
	}
	if (static_cast<uint32_t>(civ3::direct_at<civ3::ui::popup_show>(c, depth, popup, 0, 0))) return paint();
	const auto entered = [&] { return crt::read_decimal(c, civ3::entered_text(c).ptr()); };
	if (entered() > 0) {
		// The lump sum [guess: the gold's second item] cannot be more than
		// the side's treasury.
		if (offer.item()[1] == 1) {
			const Player payer = player(c, theirs ? self.other() : civ3::the_main_screen(c).screen_player().get());
			const int32_t treasury = payer.gold_rest() + payer.gold_key();
			if (entered() > treasury) {
				const uint32_t flags = multiplayer() ? 0x4000 : 0;
				popup.set_script_text_at(c, depth, civ3::script_path(c).ptr(), ::civ3::source_literals::str_notenoughgold.ptr(), -1, 0, flags, 0);
				civ3::direct_at<civ3::ui::popup_show>(c, depth, popup, 0, 0);
				return paint();
			}
		}
		if (offer.item()[2] == entered()) return paint();
		offer.item()[2] = entered();
	} else {
		// No amount: the offer is taken off the table, deleted.
		const TradableItem item = self.items()[gold][u32(offer.item()[1])];
		item.offered() &= ~(theirs ? 1u : 2u);
		(theirs ? self.their_counts() : self.our_counts())[gold] += 1;
		const TripleNode prev{c, offer.prev().get()}, next{c, offer.next().get()};
		if (prev) {
			if (next) {
				prev.next() = next;
				next.prev() = prev;
			} else {
				prev.next() = nullptr;
				list.tail() = prev;
			}
		} else if (next) {
			next.prev() = nullptr;
			list.head() = next;
		} else {
			list.tail() = nullptr;
			list.head() = nullptr;
		}
		offer.delete_with_at(c, depth, 1);
		list.count() -= 1;
	}
	self.their_proposal() = 0;
	direct_at<diplomacy_form_reset_our_message_choices>(c, depth, self);
	paint();
}

} // namespace civ3::ui

CIV3_ADAPTER(diplomacy_form_right_click, civ3::ui::diplomacy_form_right_click);
