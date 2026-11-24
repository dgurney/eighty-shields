// The diplomacy screen (civ3/include/civ3/ui/diplomacy_form.h).

#include "civ3/ui/front_end.h"
#include "civ3/ui/native/ui_styles.h"
#include "civ3/engine/native/text_alignment.h"
#include "civ3/engine/native/text_markup.h"
#include "civ3/engine/native/drawing.h"
#include "civ3/engine/files.h"
#include "civ3/engine/native/snippets.h"
#include "civ3/engine/native/surface.h"
#include "civ3/engine/native/text_fields.h"
#include "civ3/game/audio.h"
#include "civ3/engine/native/form.h"
#include "civ3/engine/native/sprites.h"
#include "civ3/engine/native/timer.h"
#include "civ3/ui/native/edit_field.h"
#include "civ3/ui/native/game_popup.h"
#include "civ3/ui/native/scroll_bar_input.h"
#include "civ3/crt/runtime.h"
#include "civ3/net/multiplayer.h"
#include "civ3/guest/frame.h"
#include "civ3/guest/code.h"
#include "civ3/guest/bytes.h"
#include "civ3/net/meetings.h"
#include "civ3/source_literals.h"
#include "civ3/game/ai_diplomacy.h"
#include "civ3/ui/advisors.h"
#include "civ3/ui/main_screen.h"
#include "civ3/ui/popup.h"
#include "civ3/ui/source_literals.h"
#include "platform/timer.h"
#include "civ3/net/mp_screens.h"
#include "civ3/net/senders.h"
#include "civ3/ui/diplomacy_form.h"
#include "civ3/ui/diplomacy_draw.h"
#include "civ3/ui/diplomacy_window.h"

#include <algorithm>
#include <cstring>
#include <string_view>
#include <tuple>

#include "civ3/crt/strings.h"
#include "civ3/game/attitude.h"
#include "civ3/game/biq/civilization.h"
#include "civ3/game/biq/resource.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/city.h"
#include "civ3/game/unit.h"
#include "civ3/game/game.h"
#include "civ3/game/labels.h"
#include "civ3/game/map.h"
#include "civ3/game/paths.h"
#include "civ3/game/player.h"
#include "civ3/game/scenario.h"
#include "civ3/guest/override.h"
#include "civ3/ui/screen_lifetimes.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/game_popup.h"
#include "civ3/ui/text_field.h"

CIV3_HAND_WRITTEN(surface_set_font);
CIV3_HAND_WRITTEN(diplomacy_form_print_ai_message);
CIV3_HAND_WRITTEN(diplomacy_form_print_message);
CIV3_HAND_WRITTEN(surface_wrap_text);
CIV3_HAND_WRITTEN(is_multiplayer);
CIV3_HAND_WRITTEN(window_refresh);
CIV3_HAND_WRITTEN(diplomacy_form_print_any_message);
CIV3_HAND_WRITTEN(surface_wrap_line);
CIV3_HAND_WRITTEN(message_list_append);
CIV3_HAND_WRITTEN(diplomacy_form_ai_answer);
CIV3_HAND_WRITTEN(diplomacy_form_ai_mood);
CIV3_HAND_WRITTEN(advisor_say);
CIV3_HAND_WRITTEN(play_sound_effect);
CIV3_HAND_WRITTEN(surface_set_style0);
CIV3_HAND_WRITTEN(surface_draw_text);
CIV3_HAND_WRITTEN(surface_line_height);
CIV3_HAND_WRITTEN(sprite_draw);
CIV3_HAND_WRITTEN(text_buffer_check_ptr);
CIV3_HAND_WRITTEN(player_civ_noun);
CIV3_HAND_WRITTEN(diplomacy_form_print_tradable_item_name);
CIV3_HAND_WRITTEN(resource_is_strategic);
CIV3_HAND_WRITTEN(resource_is_luxury);
CIV3_HAND_WRITTEN(player_can_research);
CIV3_HAND_WRITTEN(player_would_trade_tech);
CIV3_HAND_WRITTEN(player_can_import_from);
CIV3_HAND_WRITTEN(player_shares_landmass);
CIV3_HAND_WRITTEN(diplomacy_form_end_meeting);
CIV3_HAND_WRITTEN(message_log_add);
CIV3_HAND_WRITTEN(get_popup_form);
CIV3_HAND_WRITTEN(popup_show);
CIV3_HAND_WRITTEN(popup_form_set_text);
CIV3_HAND_WRITTEN(game_popup_construct);
CIV3_HAND_WRITTEN(game_popup_destruct);
CIV3_HAND_WRITTEN(form_construct);
CIV3_HAND_WRITTEN(sprite_construct);
CIV3_HAND_WRITTEN(surface_construct);
CIV3_HAND_WRITTEN(text_field_construct);
CIV3_HAND_WRITTEN(diplomacy_form_reset);
CIV3_HAND_WRITTEN(form_destruct);
CIV3_HAND_WRITTEN(popup_destruct);
CIV3_HAND_WRITTEN(player_has_treaty);
CIV3_HAND_WRITTEN(player_civ_formal_name);
CIV3_HAND_WRITTEN(text_param_int);
CIV3_HAND_WRITTEN(text_param_string);
CIV3_HAND_WRITTEN(player_check_contact);
CIV3_HAND_WRITTEN(diplomacy_form_choose_player);
CIV3_HAND_WRITTEN(player_ai_would_meet_with);
CIV3_HAND_WRITTEN(player_make_contact);
CIV3_HAND_WRITTEN(player_hold_meeting);
CIV3_HAND_WRITTEN(close_popups);
CIV3_HAND_WRITTEN(rand);
CIV3_HAND_WRITTEN(player_leader_name);
CIV3_HAND_WRITTEN(player_civ_adjective);
CIV3_HAND_WRITTEN(player_best_unit);
CIV3_HAND_WRITTEN(diplomacy_form_param_offers);
CIV3_HAND_WRITTEN(player_mood_toward);
CIV3_HAND_WRITTEN(text_open);
CIV3_HAND_WRITTEN(text_read_line);
CIV3_HAND_WRITTEN(script_line_condition);
CIV3_HAND_WRITTEN(process_text_snippet);

namespace civ3::ui {

namespace {

CIV3_GLOBAL(wrapped_text_width, text_flow_used, uint32_t);

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

} // namespace

void diplomacy_form_param_offers(rc::Cpu& c, DiplomacyForm self, uint32_t index, TripleList list, uint8_t skip_peace) {
	// The text, where the original's frame has it; the calls go below it.
	constexpr uint32_t depth = 0x11c;
	const Text<0x100> text = Frame(c).local<char[0x100]>(0x100);
	const auto append = [&](uint32_t s) { Bytes(c, text.addr).strcat(Bytes(c, s)); };
	const auto peace = [&](TripleNode n) { return skip_peace && n.item()[0] == 0 && n.item()[1] == 0; };
	text.bytes()[0] = 0;
	int32_t count = list.count();
	if (skip_peace)
		for (TripleNode n{c, list.head().get()}; n; n = TripleNode{c, n.next().get()})
			if (peace(n)) --count;
	count = std::min(count, 6);
	int32_t shown = 0;
	for (TripleNode n{c, list.head().get()}; n; n = TripleNode{c, n.next().get()}) {
		if (!peace(n)) {
			direct_at<deal_item_text>(c, depth, self, gaddr<char>{text.addr}, n.item()[0].get(), n.item()[1].get(), n.item()[2].get());
			if (count > 2 && shown != count - 1) append(::civ3::source_literals::str_comma_space.ptr().addr);
			if (count > 1 && shown == count - 2) {
				if (count == 2) append(::civ3::source_literals::str_space.ptr().addr);
				append(civ3::direct_at<civ3::engine::text_buffer_check_ptr>(c, depth,
					civ3::StringPool(c, civ3::the_text_buffer(c).addr),
					civ3::text_labels(c)[labels::and_word / sizeof(uint32_t)].get()).addr);
				append(::civ3::source_literals::str_space.ptr().addr);
			}
			++shown;
		}
		if (shown == count) break;
	}
	civ3::direct_at<civ3::engine::text_param_string>(c, depth, index, text.addr, -1, -1);
}

void diplomacy_form_print_any_message(rc::Cpu& c, DiplomacyForm self, int32_t message, int32_t arg) {
	if (message < 0x35) direct<diplomacy_form_print_ai_message>(c, self, message, arg);
	else direct<diplomacy_form_print_message>(c, self, message, arg);
}

uint32_t surface_wrap_line(rc::Cpu& c, uint32_t surface, uint32_t text, int32_t) {
	if (!text) return 0;
	wrapped_text_width(c) = 0;
	const Local<int32_t> width = Frame(c).arg<int32_t>(1);
	return civ3::direct<civ3::engine::surface_wrap_text>(c, civ3::Surface(c, surface), text, width.addr,
		static_cast<uint32_t>(Bytes(c, text).str().size())).addr;
}

int32_t diplomacy_form_set_their_message(rc::Cpu& c, DiplomacyForm self, int32_t message, int32_t arg,
                                         int32_t width) {
	const uint32_t surface = self.form().surface().addr;
	civ3::direct<civ3::engine::surface_set_font>(c, civ3::Surface(c, surface),
		civ3::ui::font_get_at(c, 0, 0xe, 0, 0), civ3::DrawingFont(c, 0),
		civ3::DrawingFont(c, 0), civ3::DrawingFont(c, 0));
	if (message < 0x35) direct<diplomacy_form_print_ai_message>(c, self, message, arg);
	else direct<diplomacy_form_print_message>(c, self, message, arg);
	// Each line's width goes in the argument's slot, whose address the
	// wrapping takes (the original's; thiscall pops it).
	Local<int32_t> room = Frame(c).arg<int32_t>(1);
	int32_t lines = 0;
	uint32_t text = civ3::temp_str(c).addr;
	do {
		room = width;
		if (text) {
			wrapped_text_width(c) = 0;
			text = civ3::direct<civ3::engine::surface_wrap_text>(c, civ3::Surface(c, surface), text, room.addr,
				static_cast<uint32_t>(Bytes(c, text).str().size())).addr;
		}
		++lines;
	} while (text);
	return lines;
}

void diplomacy_form_close(rc::Cpu& c, DiplomacyForm self) {
	const auto multiplayer = [&] { return static_cast<uint8_t>(civ3::direct<civ3::net::is_multiplayer>(c)) != 0; };
	const auto me = [&] { return civ3::the_main_screen(c).screen_player().get(); };
	if (self.meeting()) diplomacy_form_end_meeting(c, self);
	if (self.outcome() == 5) {
		if (multiplayer())
			direct<net::send_war>(c, the_mp_object(c), me(), self.other());
		else
			direct<players::declare_war>(c, player(c, me()), self.other(), 0);
	} else if (self.outcome() == 1) {
		const auto offended = [&] {
			return player(c, self.other()).relations()[u32(me())][8];
		};
		if (multiplayer()) {
			const int32_t n = offended();
			direct<net::send_relation>(c, the_mp_object(c), self.other(), me(), 8, n + 1);
		} else {
			offended() = offended() + 1;
		}
		if (multiplayer()) the_mp_object(c).online_rand_noise() = 1;
		if (direct<players::roll_to_declare_war>(c, player(c, self.other()), me())) {
			if (multiplayer())
				direct<net::send_war>(c, the_mp_object(c), self.other(), me());
			else
				direct<players::declare_war>(c, player(c, self.other()), me(), 0);
		}
		if (multiplayer()) the_mp_object(c).online_rand_noise() = 0;
	}
	if (multiplayer() && (the_game(c).human_players() & (1u << (player(c, self.other()).id() & 31))))
		direct<text_field_set_text>(c, self.chat(), gaddr<int8_t>(::civ3::source_literals::str_none.ptr().addr));
	if (self.mode() != 2) {
		self.their_proposal() = 0;
		// Each side's offers to the other deleted, the lists emptied.
		for (const bool ours : {false, true}) {
			const TripleList list = (ours ? self.our_offers() : self.their_offers())[u32(self.other())];
			for (uint32_t item = list.head().get(); item;) {
				const uint32_t next = TripleNode(c, item).next().get();
				TripleNode(c, item).delete_with(c, 1);
				item = next;
			}
			list.head().set(0);
			list.tail().set(0);
			list.count() = 0;
		}
		if (self.meeting()) diplomacy_form_end_meeting(c, self);
		self.first_their_offer() = 0;
		self.first_our_offer() = 0;
	}
	self.leave(c, 0);
	civ3::direct<civ3::ui::window_refresh>(c, civ3::Form(c, civ3::the_main_gui(c).addr));
}

void diplomacy_form_reset_our_message_choices(rc::Cpu& c, DiplomacyForm self) {
	// A neighbour's offset and the landmass's index, where the original's
	// frame has them; the calls go below it.
	constexpr uint32_t depth = 0x2c;
	const Frame frame(c);
	const Local<int32_t> dx = frame.local<int32_t>(0xc), dy = frame.local<int32_t>(4);
	const TripleList list = self.our_choices();
	for (uint32_t item = list.head().get(); item;) {
		const uint32_t next = TripleNode(c, item).next().get();
		TripleNode(c, item).delete_with_at(c, depth, 1);
		item = next;
	}
	list.head().set(0);
	list.tail().set(0);
	list.count() = 0;
	const uint32_t surface = self.form().surface().addr;
	const auto append = [&](int32_t message, int32_t arg, int32_t lines) {
		civ3::direct_at<civ3::ui::message_list_append>(c, depth, list, message, arg, lines);
	};
	// A choice measured by the words' own setting, or, for some, by printing
	// it in the font of size 0xe and counting the lines it wraps to.
	const auto add = [&](int32_t message, int32_t arg = 0) {
		append(message, arg, direct_at<diplomacy_form_set_their_message>(c, depth, self, message, arg, 0x1a8));
	};
	const auto add_counted = [&](int32_t message) {
		civ3::direct_at<civ3::engine::surface_set_font>(c, depth, civ3::Surface(c, surface),
			civ3::ui::font_get_at(c, depth, 0xe, 0, 0), civ3::DrawingFont(c, 0),
			civ3::DrawingFont(c, 0), civ3::DrawingFont(c, 0));
		civ3::direct_at<civ3::ui::diplomacy_form_print_any_message>(c, depth, civ3::DiplomacyForm(c, self.addr),
			message, 0);
		int32_t lines = 0;
		for (uint32_t text = civ3::temp_str(c).addr; text; ++lines)
			text = civ3::direct_at<civ3::ui::surface_wrap_line>(c, depth, surface, text, 0x1a8);
		append(message, 0, lines);
	};
	const auto me = [&] { return player(c, civ3::the_main_screen(c).screen_player().get()); };
	const auto other = [&] { return self.other().get(); };
	const auto offers = [&](bool ours) {
		return (ours ? self.our_offers() : self.their_offers())[u32(other())];
	};
	const auto at_peace_without_alliance = [&] {
		return !(me().treaties()[u32(other())] & 4) && !me().at_war()[u32(other())];
	};
	switch (self.mode()) {
	case 1: // meeting
		add(0x3f);
		if (!me().at_war()[u32(other())]) {
			if (self.can_say()[0]) {
				int32_t need = me().city_count() * 16;
				const int32_t wonders = direct_at<players::count_wonders_with_small_flag>(c, depth, me(), 8, City(c, 0));
				if (wonders > 0) need += 1000 / wonders;
				if (me().gold_rest() + me().gold_key() < need) add(0x41);
			}
			if (self.can_say()[1] && direct_at<players::can_trade_maps>(c, depth, me(), other()) &&
			    direct_at<players::map_value>(c, depth, me(), other(), false) > 0)
				add(0x42);
			if (self.can_say()[6]) {
				if (me().contact()[u32(other())] & 0x10)
					add(0x47);
				else if (self.can_say()[5] && (me().contact()[u32(other())] & 8))
					add(0x46);
			}
		} else {
			if (self.can_say()[2]) {
				// The city of the other on one of the player's landmasses [guess]
				// that the player's units stand beside alone, or -1.
				int32_t found = -1;
				const Map map = the_map(c);
				for (int32_t g = 0; g < continent_count(map); ++g) {
					const int32_t id = me().unknown_1608()[u32(g)];
					const City city(c, the_city_list(c).object(id));
					if (!city.addr || city.owner() != u32(other())) continue;
					for (int32_t k = 1; k < 25; ++k) {
						direct_at<map::neighbor_offset>(c, depth, k, dx.ptr(), dy.ptr());
						const int32_t x = direct_at<map::wrap_x>(c, depth, map, city.x() + dx.get());
						// The original adds the x offset to y too (it reads the
						// first output twice): the tiles it checks are on a
						// diagonal through the city, not its neighbours.
						const int32_t y = direct_at<map::wrap_y>(c, depth, map, city.y() + dx.get());
						if (x < 0 || x >= map.width() || y < 0 || y >= map.height()) continue;
						const int32_t index =
						    static_cast<int32_t>((u32(map.width() >> 1) * u32(y) + ((u32(x) & 0xffff) >> 1)) & 0xffff);
						const Tile tile = direct_at<map::tile>(c, depth, map, index);
						if (static_cast<int16_t>(tile.get_landmass_at(c, depth)) != g) continue;
						const int32_t mine = civ3::the_main_screen(c).screen_player().get();
						if (direct_at<map::combat_occupier_at>(c, depth, x, y, other(), true) != mine) continue;
						if (found != -1) {
							found = -1;
							break;
						}
						found = city.id();
					}
				}
				add(0x43, found);
			}
			if (self.can_say()[3]) add(0x44);
		}
		if (at_peace_without_alliance()) add(0x4c);
		add(0x4d);
		break;
	case 2: // trading
		if (self.trade_state().get() == 1) {
			if (offers(false).count()) {
				if (!offers(true).count()) {
					add(0x38);
					add(0x39);
				} else if (self.their_proposal()) {
					add(0x35);
					add(0x36);
				} else {
					add(0x3a);
					// Only items of the kinds below 3 on both sides.
					bool small = true;
					for (const bool ours : {false, true})
						for (uint32_t item = offers(ours).head().get(); item; item = TripleNode(c, item).next().get())
							if (TripleNode(c, item).item()[0] >= 3) small = false;
					if (small) add(0x3b);
				}
			} else if (offers(true).count()) {
				add(0x3c);
				add(0x3d);
			}
		}
		add(0x3e);
		break;
	case 3: // their proposal
		if (self.outcome() == 1) {
			add_counted(0x48);
			add(0x49);
		} else if (self.their_message().get() == 5) {
			add(0x3f);
			add(0x40);
		} else {
			add(0x35);
			add_counted(0x36);
			if (self.outcome() == 0) add(0x37);
		}
		add(0x4d);
		break;
	case 4: { // their demand
		const auto passage = [&] {
			if (self.can_say()[4] && direct_at<players::can_sign_passage>(c, depth, me(), other(), 1)) add_counted(0x45);
		};
		if (self.outcome() == 4) {
			add(0x4a);
			passage();
		} else if (self.outcome() == 5) {
			add_counted(0x4b);
			passage();
		}
		if (at_peace_without_alliance()) add_counted(0x4c);
		add_counted(0x4d);
		break;
	}
	default:
		break;
	}
	const auto person = [&] { return the_game(c).human_players() & (1u << (player(c, other()).id() & 31)); };
	if (!person() && self.mode() == 2 && !self.their_proposal() && offers(false).count() &&
	    offers(true).count()) {
		civ3::direct_at<civ3::ui::diplomacy_form_ai_answer>(c, depth, civ3::DiplomacyForm(c, self.addr));
	} else {
		self.advice_stays().set(static_cast<int32_t>(0));
		civ3::direct_at<civ3::ui::advisor_say>(c, depth, civ3::the_advisor_words(c), other());
		civ3::direct_at<civ3::game::play_sound_effect>(c, depth, 0x13);
		self.advice_time().set(civ3::platform_at<platform::timer::milliseconds>(c, depth));
	}
	if (!person()) civ3::direct_at<civ3::ui::diplomacy_form_ai_mood>(c, depth, civ3::DiplomacyForm(c, self.addr));
}

void diplomacy_form_draw_tradeable_items(rc::Cpu& c, DiplomacyForm self, int32_t whose) {
	// The digits' buffers, where the original's frame has them; the calls go
	// below it.
	constexpr uint32_t depth = 0xd0;
	const Frame frame(c);
	const Text<0x50> gold_digits = frame.local<char[0x50]>(0xa0), spare_digits = frame.local<char[0x50]>(0x50);
	const uint32_t surface = self.form().surface().addr;
	const Text<0x1000> temp = civ3::temp_str(c);
	const bool ours = whose == 2;
	const auto append = [&](uint32_t text) { Bytes(c, temp.addr).strcat(Bytes(c, text)); };
	const auto label = [&](uint32_t offset) {
		return civ3::direct_at<civ3::engine::text_buffer_check_ptr>(c, depth,
			civ3::StringPool(c, civ3::the_text_buffer(c).addr),
			civ3::text_labels(c)[offset / sizeof(uint32_t)].get()).addr;
	};
	const auto line_height = [&] { return static_cast<int32_t>(civ3::direct_at<civ3::engine::surface_line_height>(c,
		depth, civ3::Surface(c, surface))); };
	const auto style = [&](uint32_t color) { civ3::direct_at<civ3::engine::surface_set_style0>(c, depth,
		civ3::Surface(c, surface), color, ~0u, 2, 2); };
	const auto draw_text = [&](int32_t x, int32_t y) {
		civ3::direct_at<civ3::engine::surface_draw_text>(c, depth, civ3::Surface(c, surface), temp.addr, u32(x),
			u32(y), Bytes(c, temp.addr).str().size());
	};
	// The side's columns: the text's and the icons'.
	const int32_t x = ours ? 0x319 : 0x2c, icons_x = ours ? 0x3de : 0xf1;
	// Its categories (11): opened (0xf0e ours, 0xf19 theirs), expanded
	// (0xf03), the counts of their items (0xf24 ours, 0xf50 theirs), the
	// first row shown (0xec4, 0xec8) and the selected one (0xeb4, 0xeb8).
	const auto open = [&](int32_t k) { return (ours ? self.our_open() : self.their_open())[u32(k)] != 0; };
	const auto expanded = [&](int32_t k) { return self.expanded()[u32(k)] != 0; };
	const auto count = [&](int32_t k) { return (ours ? self.our_counts() : self.their_counts())[u32(k)].get(); };
	const auto first = [&] { return ours ? self.first_ours().get() : self.first_theirs().get(); };
	const auto selected = [&] { return ours ? self.hovered_ours().get() : self.hovered_theirs().get(); };
	const auto multiplayer = [&] { return static_cast<uint8_t>(civ3::direct_at<civ3::net::is_multiplayer>(c, depth)) != 0; };
	const auto person = [&] {
		return (the_game(c).human_players() & (1u << (player(c, self.other()).id() & 31))) != 0;
	};
	// The room of the list, less where a network game with a person shows
	// the expressions, four radio buttons high.
	const auto room = [&](int32_t full, int32_t with_expressions) {
		return multiplayer() && person()
		           ? static_cast<int32_t>(u32(with_expressions) - u32(radio_button_sprites(c)[0].height().get()) * 4)
		           : full;
	};
	civ3::direct_at<civ3::engine::surface_set_font>(c, depth, civ3::Surface(c, surface),
		civ3::ui::font_get_at(c, depth, 0xe, 0, 0), civ3::DrawingFont(c, 0),
		civ3::DrawingFont(c, 0), civ3::DrawingFont(c, 0));
	int32_t rows = 0;
	for (int32_t k = 0; k < 11; ++k) {
		if (!open(k)) continue;
		++rows;
		if (expanded(k)) rows += count(k);
	}
	// The arrows: up where it scrolled, down where rows are left below.
	const int32_t arrows_x = ours ? 0x2e7 : 0x105;
	if (first() > 0)
		civ3::direct_at<civ3::engine::sprite_draw>(c, depth, civ3::Sprite(c, self.up_arrow().addr),
			civ3::Surface(c, surface), u32(arrows_x), 0x236, civ3::Palette(c, 0));
	{
		const int32_t full = room(0x182, 0x193), height = line_height();
		if (height == 0 || (height == -1 && full == INT32_MIN)) divide_error(c, "diplomacy_form_draw_tradeable_items");
		rows -= full / height;
		if (first() < rows) civ3::direct_at<civ3::engine::sprite_draw>(c, depth,
			civ3::Sprite(c, self.down_arrow().addr), civ3::Surface(c, surface), u32(arrows_x), 0x24e,
			civ3::Palette(c, 0));
	}
	const auto overflows = [&](int32_t y) {
		const int32_t limit = room(0x266, 0x277);
		return y > limit - line_height();
	};
	// A row's colour: grey in a trade that ended (0xeec 2) or where it
	// cannot be traded, yellow [guess] where selected, else white.
	// RGB555's: the original asks jgl's IsRGB565 (slot 0xb4) for each, which
	// answers 0 (jgl/include/jgl/surface.h, SurfaceFormat).
	const auto color = [&](bool grey, int32_t row) {
		if (grey) style(0x80004210u);
		else style(selected() == row - first() ? 0x8000001fu : 0x80000000u);
	};
	int32_t y = 0xe4, row = 0;
	const auto me_or_other = [&] { return ours ? civ3::the_main_screen(c).screen_player().get() : self.other(); };
	for (int32_t k = 0; k < 11; ++k) {
		if (open(k)) {
			if (row >= first()) {
				color(self.trade_state() == 2 || count(k) == 0, row);
				if (expanded(k) && count(k) > 0)
					civ3::direct_at<civ3::engine::sprite_draw>(c, depth,
						civ3::Sprite(c, self.expanded_icons()[u32(k)].addr), civ3::Surface(c, surface),
						u32(icons_x - 0x25), u32(y - 2), civ3::Palette(c, 0));
				else
					civ3::direct_at<civ3::engine::sprite_draw>(c, depth, civ3::Sprite(c, self.icons()[u32(k)].addr),
						civ3::Surface(c, surface), u32(icons_x - 0x1c), u32(y - 2), civ3::Palette(c, 0));
				temp.bytes()[0] = 0;
				append(civ3::direct_at<civ3::engine::text_buffer_check_ptr>(c, depth,
					civ3::StringPool(c, civ3::the_text_buffer(c).addr), self.categories()[u32(k)].label().get()).addr);
				if (k == 7) {
					// Gold: the side's treasury.
					append(::civ3::source_literals::str_space.ptr().addr);
					append(::civ3::source_literals::str_open_paren.ptr().addr);
					const Player p = player(c, me_or_other());
					civ3::crt::write_decimal(c, gold_digits.addr, p.gold_rest() + p.gold_key());
					append(gold_digits.addr);
					append(::civ3::source_literals::str_space.ptr().addr);
					append(label(labels::in_treasury));
					append(::civ3::source_literals::str_close_paren.ptr().addr);
				}
				draw_text(x, y);
				y += line_height();
			}
			++row;
			if (expanded(k) && !overflows(y)) {
				// Its items (12 bytes each: their object at 0, ours and
				// theirs to trade at 4 and 6, tradeable by us and them at 5
				// and 7, and the bits of the sides that offered them at 8).
				const Ptr<TradableItem> items = self.items()[u32(k)];
				for (int32_t j = 0, shown = 0; shown < count(k); ++j) {
					const TradableItem item = items[u32(j)];
					if (!(ours ? item.ours() : item.theirs()) || (item.offered() & (ours ? 2 : 1))) continue;
					if (row >= first()) {
						color(self.trade_state() == 2 || !(ours ? item.ours_tradable() : item.theirs_tradable()), row);
						temp.bytes()[0] = 0;
						civ3::direct_at<civ3::ui::diplomacy_form_print_tradable_item_name>(c, depth,
							self, temp.addr, k, j, item.label().get(),
							item.availability(),
							item.offered().get());
						if (k == 1 || k == 2 || k == 4) {
							// A player's: its civilization's noun.
							append(::civ3::source_literals::str_space.ptr().addr);
							append(civ3::direct_at<civ3::players::civ_noun>(c, depth,
								civ3::Player(c, player(c, j).addr)).addr);
						} else if (k == 5 || k == 6) {
							// A resource: the side's copies of it to spare.
							append(::civ3::source_literals::str_space.ptr().addr);
							append(::civ3::source_literals::str_open_paren.ptr().addr);
							const int32_t spare = player(c, me_or_other()).spare_resources()[u32(j)];
							civ3::crt::write_decimal(c, spare_digits.addr, spare);
							append(spare_digits.addr);
							append(::civ3::source_literals::str_space.ptr().addr);
							append(label(labels::extra));
							append(::civ3::source_literals::str_close_paren.ptr().addr);
						}
						draw_text(x + 10, y);
						y += line_height();
					}
					++row;
					if (overflows(y)) break;
					++shown;
				}
			}
		}
		if (overflows(y)) return;
	}
}

void diplomacy_form_assemble_tradable_items(rc::Cpu& c, DiplomacyForm self) {
	constexpr uint32_t depth = 0x1c;
	const auto me = [&] { return civ3::the_main_screen(c).screen_player().get(); };
	const auto other = [&]() -> int32_t { return self.other(); };
	const auto items = [&](uint32_t k) { return self.items()[k]; };
	const auto in_game = [&](int32_t p) { return (the_game(c).player_bits() & (1u << (player(c, p).id() & 31))) != 0; };
	const auto person = [&](int32_t p) { return (the_game(c).human_players() & (1u << (player(c, p).id() & 31))) != 0; };
	const auto contact = [&](int32_t p, int32_t q) { return (player(c, p).contact()[u32(q)] & 1) != 0; };
	const auto list = [&](bool ours) { return (ours ? self.our_offers() : self.their_offers())[u32(other())]; };
	// An item's four flags: the player has it and can trade it, the other
	// has it and can trade it; its offered bits cleared.
	const auto set = [&](uint32_t k, uint32_t j, bool ours, bool ours_ok, bool theirs, bool theirs_ok) {
		const TradableItem item = items(k)[j];
		item.ours() = ours;
		item.ours_tradable() = ours_ok;
		item.theirs() = theirs;
		item.theirs_tradable() = theirs_ok;
	};
	const auto clear_offered = [&](uint32_t k, uint32_t j) { items(k)[j].offered() = 0; };
	// A category's side opened, its count raised.
	const auto add = [&](uint32_t k, bool ours) {
		(ours ? self.our_open() : self.their_open())[k] = 1;
		++(ours ? self.our_counts() : self.their_counts())[k];
	};
	const auto reset = [&](uint32_t k) {
		self.our_open()[k] = 0;
		self.their_open()[k] = 0;
		self.our_counts()[k] = 0;
		self.their_counts()[k] = 0;
	};
	const auto both = [&](uint32_t k, uint32_t j, bool ok) {
		set(k, j, ok, ok, ok, ok);
		if (ok) {
			add(k, true);
			add(k, false);
		}
	};
	// An offer (0x18 bytes: a kind at 4, an id at 8, an amount at 0xc, the
	// next and previous at 0x10 and 0x14) taken off its list and deleted.
	const auto remove = [&](TripleList from, TripleNode offer) {
		const uint32_t prev = offer.prev().get(), next = offer.next().get();
		if (prev) {
			if (next) {
				TripleNode(c, prev).next().set(next);
				TripleNode(c, next).prev().set(prev);
			} else {
				TripleNode(c, prev).next().set(0);
				from.tail().set(prev);
			}
		} else if (next) {
			TripleNode(c, next).prev().set(0);
			from.head().set(next);
		} else {
			from.head().set(0);
			from.tail().set(0);
		}
		TripleNode(c, offer.addr).delete_with_at(c, depth, 1);
		--from.count();
		return next;
	};
	const auto empty = [&](TripleList from) {
		for (uint32_t o = from.head().get(); o;) {
			const uint32_t next = TripleNode(c, o).next().get();
			TripleNode(c, o).delete_with_at(c, depth, 1);
			o = next;
		}
		from.head().set(0);
		from.tail().set(0);
		from.count() = 0;
	};
	for (;;) {
		// While at war or meeting, nothing but peace unless the player
		// offers it (an offer of kind 0, id 0).
		const bool talking = player(c, me()).at_war()[u32(other())] || self.meeting();
		bool blocked = talking;
		if (talking)
			for (uint32_t o = list(true).head().get(); o; o = TripleNode(c, o).next().get())
				if (!TripleNode(c, o).item()[0] && !TripleNode(c, o).item()[1]) {
					blocked = false;
					break;
				}
		// 0: the treaties: peace, a pact and a right of passage.
		reset(0);
		both(0, 0, player(c, me()).at_war()[u32(other())] || self.meeting());
		clear_offered(0, 0);
		const bool other_is_ai = !person(other());
		both(0, 1, !blocked && direct_at<players::can_sign_pact>(c, depth, player(c, me()), other(), other_is_ai));
		clear_offered(0, 1);
		both(0, 2, !blocked && direct_at<players::can_sign_passage>(c, depth, player(c, me()), other(), !person(other())));
		clear_offered(0, 2);
		// 1, 2: alliances and embargoes against a third that both have met.
		for (uint32_t k = 1; k <= 2; ++k) {
			reset(k);
			for (int32_t p = 1; p < 32; ++p) {
				bool ok = false;
				if (!blocked && in_game(p) && p != me() && p != other() && contact(me(), p) && contact(other(), p)) {
					const bool ai = !person(other());
					ok = k == 1 ? direct_at<players::can_sign_alliance>(c, depth, player(c, me()), other(), p, ai)
					            : direct_at<players::can_sign_embargo>(c, depth, player(c, me()), other(), p, ai);
				}
				both(k, u32(p), ok);
				clear_offered(k, u32(p));
			}
		}
		// 3: the maps, both of them.
		reset(3);
		for (uint32_t j = 0; j < 2; ++j) {
			both(3, j, !blocked && direct_at<players::can_trade_maps>(c, depth, player(c, me()), other()));
			clear_offered(3, j);
		}
		// 4: the contact with a third that one has met and the other not.
		reset(4);
		for (int32_t p = 1; p < 32; ++p) {
			if (!blocked && in_game(p) && p != me() && p != other() &&
			    direct_at<players::can_trade_communications>(c, depth, player(c, me()), other())) {
				const bool ours = contact(me(), p) && !contact(other(), p);
				items(4)[u32(p)].ours() = ours;
				items(4)[u32(p)].ours_tradable() = ours;
				if (ours) add(4, true);
				const bool theirs = contact(other(), p) && !contact(me(), p);
				items(4)[u32(p)].theirs() = theirs;
				items(4)[u32(p)].theirs_tradable() = theirs;
				if (theirs) add(4, false);
			} else {
				set(4, u32(p), false, false, false, false);
			}
			clear_offered(4, u32(p));
		}
		// 5, 6: the strategic and the luxury resources one can import from
		// the other (has, then can trade).
		for (uint32_t k = 5; k <= 6; ++k) {
			reset(k);
			const auto count = [&] { return civ3::the_scenario(c).resource_count().get(); };
			for (int32_t g = 0; g < count(); ++g) {
				const biq::Resource good = the_scenario(c).resources()[g];
				if (!blocked && (k == DiplomacyForm::strategic_resources
				                    ? direct_at<biq::resource::is_strategic>(c, depth, good)
				                    : direct_at<biq::resource::is_luxury>(c, depth, good))) {
					const auto imports = [&](int32_t to, int32_t from, bool routed) {
						return direct_at<players::can_import_from>(c, depth, player(c, to), from, g, false, 0, routed);
					};
					const TradableItem item = items(k)[u32(g)];
					const bool ours = imports(other(), me(), false);
					item.ours() = ours;
					if (ours) add(k, true);
					item.ours_tradable() = imports(other(), me(), true);
					const bool theirs = imports(me(), other(), false);
					item.theirs() = theirs;
					if (theirs) add(k, false);
					item.theirs_tradable() = imports(me(), other(), true);
				} else {
					set(k, u32(g), false, false, false, false);
				}
				clear_offered(k, u32(g));
			}
		}
		// 7: gold: per turn (always) and a lump sum (where the side has
		// any), as the screen's question of the amount checks them.
		reset(7);
		for (uint32_t j = 0; j < 2; ++j) {
			const auto treasury = [&](int32_t p) { return player(c, p).gold_rest() + player(c, p).gold_key(); };
			const bool ours = !blocked && (j == 0 || treasury(me()) > 0);
			items(7)[j].ours() = ours;
			items(7)[j].ours_tradable() = ours;
			if (ours) add(7, true);
			const bool theirs = !blocked && (j == 0 || treasury(other()) > 0);
			items(7)[j].theirs() = theirs;
			items(7)[j].theirs_tradable() = theirs;
			if (theirs) add(7, false);
			clear_offered(7, j);
		}
		// 8: the technologies one knows that the other can research and
		// would take [guess].
		reset(8);
		for (int32_t t = 0; t < civ3::the_scenario(c).tech_count().get(); ++t) {
			if (!blocked) {
				const auto gives = [&](int32_t from, int32_t to) {
					return direct_at<players::has_tech>(c, depth, player(c, from), t) &&
					       static_cast<uint32_t>(civ3::direct_at<civ3::players::can_research>(c, depth,
						civ3::Player(c, player(c, to).addr), t)) &&
					       static_cast<uint8_t>(civ3::direct_at<civ3::players::would_trade_tech>(c, depth,
						civ3::Player(c, player(c, to).addr), t, from));
				};
				const bool ours = gives(me(), other());
				items(8)[u32(t)].ours() = ours;
				items(8)[u32(t)].ours_tradable() = ours;
				if (ours) add(8, true);
				const bool theirs = gives(other(), me());
				items(8)[u32(t)].theirs() = theirs;
				items(8)[u32(t)].theirs_tradable() = theirs;
				if (theirs) add(8, false);
			} else {
				set(8, u32(t), false, false, false, false);
			}
			clear_offered(8, u32(t));
		}
		// 9: the cities, but the capitals, unless the game's rules forbid
		// trading them (0x400).
		reset(9);
		if (!(the_game(c).flags() & 0x400)) {
			const IdList cities = the_city_list(c);
			for (int32_t id = 0; id < 0x200; ++id) {
				if (!blocked) {
					const uint32_t city = cities.object(id);
					const auto tradeable = [&](int32_t p) {
						return city && City(c, city).owner() == u32(p) && City(c, city).id() != player(c, p).capital();
					};
					const bool ours = tradeable(me());
					items(9)[u32(id)].ours() = ours;
					items(9)[u32(id)].ours_tradable() = ours;
					if (ours) add(9, true);
					const bool theirs = tradeable(other());
					items(9)[u32(id)].theirs() = theirs;
					items(9)[u32(id)].theirs_tradable() = theirs;
					if (theirs) add(9, false);
				} else {
					set(9, u32(id), false, false, false, false);
				}
				clear_offered(9, u32(id));
			}
		}
		// 10: the units of the captured type [guess: workers] in a capital,
		// whose type has not the AI strategy 1, where the two share a
		// landmass.
		reset(10);
		{
			const IdList units = the_unit_list(c);
			const IdList cities = the_city_list(c);
			for (int32_t id = 0; id < 0x2000; ++id) {
				const uint32_t unit = units.object(id);
				bool done = false;
				if (unit && !blocked &&
				    static_cast<uint8_t>(civ3::direct_at<civ3::players::shares_landmass>(c, depth,
					civ3::Player(c, player(c, me()).addr), other())) &&
				    Unit(c, unit).type() == civ3::the_scenario(c).rules().captured_unit().get()) {
					const auto in_capital = [&](int32_t p) {
						const uint32_t capital = cities.object(player(c, p).capital());
						if (!capital) return false;
						const Unit u(c, unit);
						if (u.x() != City(c, capital).x() || u.y() != City(c, capital).y()) return false;
						const uint32_t strategies =
						    civ3::the_scenario(c).unit_types()[u32(u.type())].ai_strategies();
						return !((strategies >> 1) & 1);
					};
					const bool ours = in_capital(me());
					items(10)[u32(id)].ours() = ours;
					items(10)[u32(id)].ours_tradable() = ours;
					if (ours) add(10, true);
					const bool theirs = in_capital(other());
					items(10)[u32(id)].theirs() = theirs;
					items(10)[u32(id)].theirs_tradable() = theirs;
					if (theirs) add(10, false);
					done = true;
				}
				if (!done) set(10, u32(id), false, false, false, false);
				clear_offered(10, u32(id));
			}
		}
		// The offers checked against what can be traded: each side's
		// marked offered (their bit 1, ours 2) and counted out of the list,
		// or taken off where it cannot; peace that cannot be offered ends
		// the trade and starts over.
		bool restart = false;
		for (const bool ours : {false, true}) {
			const TripleList from = list(ours);
			const uint32_t bit = ours ? DiplomacyForm::by_us : DiplomacyForm::by_them;
			for (uint32_t o = from.head().get(); o;) {
				const TripleNode offer(c, o);
				const int32_t kind = offer.item()[0], id = offer.item()[1];
				const uint32_t base = kind >= 0 && kind <= 10 ? items(u32(kind)).get() : 0;
				const TradableItem item(c, base + sizeof(TradableItemLayout) * u32(id));
				if (ours ? item.ours_tradable() : item.theirs_tradable()) {
					item.offered() |= bit;
					--(ours ? self.our_counts() : self.their_counts())[u32(kind)];
					o = offer.next().get();
				} else if (kind == 0 && !offer.item()[1]) {
					restart = true;
					break;
				} else {
					o = remove(from, offer);
				}
			}
			if (restart) break;
		}
		if (restart) {
			self.their_proposal() = 0;
			empty(list(false));
			empty(list(true));
			if (self.meeting()) civ3::direct_at<civ3::ui::diplomacy_form_end_meeting>(c, depth,
				self);
			self.first_their_offer() = 0;
			self.first_our_offer() = 0;
			continue;
		}
		break;
	}
	// A lump sum offered beyond the side's treasury taken off.
	const TradableItem lump_sum = items(DiplomacyForm::gold)[1];
	for (const auto& [ours, p] : {std::pair{false, other()}, std::pair{true, me()}}) {
		const uint32_t bit = ours ? DiplomacyForm::by_us : DiplomacyForm::by_them;
		if (!(lump_sum.offered() & bit)) continue;
		const TripleList from = list(ours);
		for (uint32_t o = from.head().get(); o;) {
			const TripleNode offer(c, o);
			const int32_t treasury = player(c, p).gold_rest() + player(c, p).gold_key();
			if (offer.item()[0] == DiplomacyForm::gold && offer.item()[1] == 1 && offer.item()[2] > treasury) {
				lump_sum.offered() &= ~bit;
				--(ours ? self.our_counts() : self.their_counts())[DiplomacyForm::gold];
				o = remove(from, offer);
			} else {
				o = offer.next().get();
			}
		}
	}
	// In a hotseat game, an offer unlike what the two offered each other
	// (hotseat_offers) takes back both players' acceptance
	// (hotseat_accepted).
	if (!the_game(c).is_offline_mp()) return;
	bool differs = false;
	for (const auto& [ours, keeper, kept_for] : {std::tuple{false, other(), me()},
	                                             std::tuple{true, me(), other()}}) {
		if (differs) break;
		const TripleList saved = player(c, keeper).hotseat_offers()[u32(kept_for)];
		for (uint32_t o = list(ours).head().get(); o && !differs; o = TripleNode(c, o).next().get()) {
			const TripleNode offer(c, o);
			bool found = false;
			for (uint32_t q = saved.head().get(); q && !found; q = TripleNode(c, q).next().get()) {
				const TripleNode candidate(c, q);
				found = candidate.item()[2] == offer.item()[2] && candidate.item()[0] == offer.item()[0] &&
				        candidate.item()[1] == offer.item()[1];
			}
			if (!found) differs = true;
		}
	}
	if (!differs) return;
	for (const auto& [p, q] : {std::pair{other(), me()}, std::pair{me(), other()}}) {
		const Array<Field<uint8_t>, 32> accepted = player(c, p).hotseat_accepted();
		if (accepted[u32(q)]) accepted[u32(q)] = 0;
	}
}

void diplomacy_form_do_diplomacy(rc::Cpu& c, DiplomacyForm self, int32_t message, int32_t arg, int32_t civ,
                                 uint8_t no_audience, uint8_t meeting, uint8_t their_proposal, uint32_t our_offers,
                                 uint32_t their_offers) {
	// The two game popups the original makes on its stack (a confirmation
	// of war, the AI's audience), where its frame has them; the calls go
	// below it.
	constexpr uint32_t depth = 0x4dac;
	const GamePopup war_popup = civ3::Frame(c).local<GamePopup>(0x26c0), audience_popup = civ3::Frame(c).local<GamePopup>(0x4d74);
	const auto multiplayer = [&] { return static_cast<uint8_t>(civ3::direct_at<civ3::net::is_multiplayer>(c, depth)) != 0; };
	const auto me = [&] { return civ3::the_main_screen(c).screen_player().get(); };
	const auto other = [&]() -> int32_t { return self.other(); };
	const auto person = [&](int32_t p) { return (the_game(c).human_players() & (1u << (player(c, p).id() & 31))) != 0; };
	const auto label = [&](uint32_t offset) {
		return civ3::direct_at<civ3::engine::text_buffer_check_ptr>(c, depth,
			civ3::StringPool(c, civ3::the_text_buffer(c).addr),
			civ3::text_labels(c)[offset / sizeof(uint32_t)].get()).addr;
	};
	const uint32_t none = ~0u;
	const auto param = [&](uint32_t index, uint32_t text) { civ3::direct_at<civ3::engine::text_param_string>(c,
		depth, index, text, static_cast<int32_t>(none), static_cast<int32_t>(none)); };
	// A paused network game (0x76743d) logs that it cannot.
	if (multiplayer() && the_mp_object(c).paused()) {
		civ3::direct_at<civ3::ui::message_log_add>(c, depth, civ3::the_main_gui(c), label(0x84),
			static_cast<int32_t>(none), static_cast<int32_t>(none));
		return;
	}
	const uint32_t popup_form = civ3::direct_at<civ3::ui::get_popup_form>(c, depth).addr;
	const auto open = [&] { return self.open() != 0; };
	if (open() && multiplayer()) return;
	if (open()) {
		if (other() == civ) return;
		if (self.meeting() || self.outcome() == 5) {
			// Leaving a meeting with war declared: cannot where a treaty of
			// kind 4 [guess] binds, else ask.
			civ3::direct_at<civ3::ui::game_popup_construct>(c, depth, war_popup.addr);
			const auto bound = civ3::direct_at<civ3::players::has_treaty>(c, depth,
				civ3::Player(c, player(c, me()).addr), civ, 4);
			civ3::direct_at<civ3::ui::popup_form_set_text>(c, depth, civ3::Popup(c, war_popup.addr),
				civ3::script_path(c).addr,
				bound ? ::civ3::source_literals::str_cant_confirm_war.ptr().addr : ::civ3::source_literals::str_confirm_war.ptr().addr,
				static_cast<int32_t>(none), 0, 0, 0);
			const auto answer = civ3::direct_at<civ3::ui::popup_show>(c, depth,
				civ3::Popup(c, war_popup.addr), 0, 0);
			if (bound) {
				civ3::direct_at<civ3::engine::form_destruct>(c, depth,
					war_popup.head());
				direct_at<popup_destruct>(c, depth, war_popup);
				return;
			}
			civ3::direct_at<civ3::ui::game_popup_destruct>(c, depth, civ3::GamePopup(c, war_popup.addr));
			if (answer == 1) return;
		}
		direct_at<diplomacy_form_close>(c, depth, self);
	}
	self.other() = civ;
	if (!no_audience) {
		if (!person(civ)) {
			if (multiplayer()) {
				// The AI's audience queued for the network.
				const MpObject network = the_mp_object(c);
				const net::MpPendingDeal pending = net::the_pending_deal(c);
				if (pending.open()) return;
				pending.their_proposal() = their_proposal;
				pending.open() = 1;
				pending.message() = message;
				pending.arg() = arg;
				pending.civ() = civ;
				pending.no_audience() = 0;
				pending.meeting() = meeting;
				const TripleList to_ours = pending.our_offers(), to_theirs = pending.their_offers();
				direct_at<triple_list::clear>(c, depth, to_ours);
				direct_at<triple_list::clear>(c, depth, to_theirs);
				for (const auto& [from, to] : {std::pair{our_offers, to_ours}, std::pair{their_offers, to_theirs}}) {
					if (!from) continue;
					for (TripleNode offer(c, TripleList(c, from).head().get()); offer; offer = *offer.next())
						direct_at<triple_list::append>(c, depth, to, offer.item()[0].get(), offer.item()[1].get(),
						                               offer.item()[2].get());
				}
				network.deferred_popup() = 0x400;
				network.deferred_args()[0] = arg;
				network.deferred_args()[1] = message;
				network.deferred_args()[2] = self.other();
				network.deferred_args()[3] = static_cast<int32_t>(none);
				return;
			}
			// The AI asks the player for an audience.
			construct_game_popup(c, depth, audience_popup);
			param(0, civ3::direct_at<civ3::players::civ_noun>(c, depth, civ3::Player(c, player(c, other()).addr)).addr);
			param(1, civ3::direct_at<civ3::players::civ_formal_name>(c, depth,
				civ3::Player(c, player(c, me()).addr)).addr);
			civ3::direct_at<civ3::engine::text_param_int>(c, depth, 0, me());
			Popup(c, audience_popup.addr).set_script_text_at(c, depth, civ3::script_path(c).addr, ::civ3::source_literals::str_confirm_diplomacy.ptr().addr, -1, 0, 0, 0);
			const auto refused = static_cast<uint32_t>(civ3::direct_at<civ3::ui::popup_show>(c, depth,
				civ3::Popup(c, audience_popup.addr), 0, 0));
			destroy_game_popup(c, depth, audience_popup);
			if (refused) return;
		}
	} else {
		if (civ == -1) {
			// Whom the player meets, chosen from those met, contact checked
			// with the others first.
			for (int32_t p = 1; p < 32; ++p) {
				if (p == me() || !(the_game(c).player_bits() & (1u << (player(c, p).id() & 31))) ||
				    (player(c, me()).contact()[u32(p)] & 1))
					continue;
				civ3::direct_at<civ3::players::check_contact>(c, depth, civ3::Player(c, player(c, me()).addr), p);
			}
			const auto chosen = civ3::direct_at<civ3::ui::diplomacy_form_choose_player>(c,
				depth, self, me());
			self.other() = chosen;
			if (chosen == -1 || player(c, chosen).id() == 0) return;
		}
		if (!(multiplayer() && person(other())) &&
		    !static_cast<uint8_t>(civ3::direct_at<civ3::players::would_meet_with>(c, depth,
			civ3::Player(c, player(c, other()).addr), me()))) {
			param(0, civ3::direct_at<civ3::players::civ_noun>(c, depth, civ3::Player(c, player(c, other()).addr)).addr);
			civ3::direct_at<civ3::ui::popup_form_set_text>(c, depth, civ3::Popup(c, popup_form),
				civ3::script_path(c).addr, ::civ3::source_literals::str_no_diplomacy.ptr().addr,
				static_cast<int32_t>(none), 0, multiplayer() ? 0x4000u : 0u, 0);
			civ3::direct_at<civ3::ui::popup_show>(c, depth, civ3::Popup(c, popup_form), 0, 0);
			return;
		}
	}
	// The meeting.
	if (multiplayer() && person(other()) && no_audience) {
		direct_at<net::send_audience>(c, depth, the_mp_object(c), me(), other());
		return;
	}
	civ3::direct_at<civ3::players::make_contact>(c, depth, civ3::Player(c, player(c, me()).addr), other(), false);
	// The other's flag of a meeting with the player [guess], cleared.
	if (player(c, other()).contact()[u32(me())] & 2) {
		if (multiplayer())
			direct_at<net::send_diplomacy>(c, depth, the_mp_object(c), other(), me(), 2, 1);
		else
			player(c, other()).contact()[u32(me())] = player(c, other()).contact()[u32(me())] & ~2u;
		if (message == -1 && !person(other())) {
			civ3::direct_at<civ3::players::hold_meeting>(c, depth, civ3::Player(c, player(c, other()).addr), me(),
				false);
			return;
		}
	}
	const TextField chat = self.chat();
	if (!person(other()) || !multiplayer()) Window(c, chat.addr).close_at(c, depth);
	if (multiplayer() && person(other()))
		direct_at<text_field_set_text>(c, depth, chat, gaddr<int8_t>(::civ3::source_literals::str_none.ptr().addr));
	if (multiplayer()) direct_at<net::pump>(c, depth, the_mp_object(c));
	const auto theirs_list = [&] {
		return self.their_offers()[u32(other())];
	};
	const auto ours_list = [&] {
		return self.our_offers()[u32(other())];
	};
	// The offers copied in (ours to their side's list, theirs to ours, as
	// the screen sees them from the other side): treaties first, the rest
	// after.
	const auto copy = [&](uint32_t from, auto to) {
		const TripleList offers(c, from);
		for (uint32_t offer = offers.head().get(); offer;) {
			const TripleNode item(c, offer);
			const int32_t kind = item.item()[0], id = item.item()[1], amount = item.item()[2];
			const TripleList list = to();
			const TripleNode node(c, direct_at<crt::operator_new>(c, depth, sizeof(TripleNodeLayout)).addr);
			if (node.addr) {
				node.vtable() = CIV3_VTABLE(triple_node_vtable);
				node.item()[0] = kind;
				node.item()[1] = id;
				node.item()[2] = amount;
				node.next().set(0);
				node.prev().set(0);
			}
			if (kind == 0 || kind == 1 || kind == 2) {
				if (const uint32_t head = list.head().get()) {
					TripleNode(c, head).prev().set(node.addr);
					node.next().set(list.head().get());
					list.head().set(node.addr);
				} else {
					list.head().set(node.addr);
					list.tail().set(node.addr);
				}
			} else if (const uint32_t tail = list.tail().get()) {
				TripleNode(c, tail).next().set(node.addr);
				node.prev().set(list.tail().get());
				list.tail().set(node.addr);
			} else {
				list.head().set(node.addr);
				list.tail().set(node.addr);
			}
			list.count() = list.count() + 1;
			offer = item.next().get();
		}
	};
	const auto start_trade = [&] {
		self.their_proposal() = 0;
		direct_at<triple_list::clear>(c, depth, theirs_list());
		direct_at<triple_list::clear>(c, depth, ours_list());
		if (self.meeting()) civ3::direct_at<civ3::ui::diplomacy_form_end_meeting>(c, depth,
			self);
		self.first_their_offer() = 0;
		self.first_our_offer() = 0;
	};
	if (person(other()) && multiplayer()) {
		self.mode() = 2;
		Window(c, chat.addr).open_at(c, depth, 0);
		chat.redraw_field_at(c, depth);
	} else if (person(other()) && the_game(c).is_offline_mp()) {
		start_trade();
		self.mode() = 2;
		if (our_offers) copy(our_offers, theirs_list);
		if (their_offers) copy(their_offers, ours_list);
	} else if ((our_offers && TripleList(c, our_offers).count()) || (their_offers && TripleList(c, their_offers).count())) {
		start_trade();
		self.mode() = 3;
		self.their_proposal() = 1;
		if (our_offers) copy(our_offers, theirs_list);
		if (their_offers) copy(their_offers, ours_list);
	} else if (their_proposal) {
		start_trade();
		self.mode() = 4;
		self.their_proposal() = 0;
	} else {
		self.mode() = theirs_list().count() || ours_list().count() ? 2 : 1;
		self.their_proposal() = 0;
	}
	self.meeting() = meeting;
	self.leader_time() = civ3::platform_at<platform::timer::milliseconds>(c, depth);
	// The leader's art.
	const LeaderArt leader = self.leader();
	direct_at<leader_art_load>(c, depth, leader, other(), false, -1);
	direct_at<leader_art_draw>(c, depth, leader, self.leader_time().get(), self.leader_surface().addr);
	direct_at<leader_art_reset>(c, depth, leader);
	self.expression() = 1;
	self.hovered_expression() = static_cast<int32_t>(none);
	if (person(other())) direct_at<leader_art_set_mood>(c, depth, leader, 0x32);
	self.first_ours() = 0;
	self.first_theirs() = 0;
	self.first_deal() = 0;
	self.first_their_offer() = 0;
	self.first_our_offer() = 0;
	self.trade_state() = 1;
	for (uint32_t k = 0; k < self.can_say().count; ++k) self.can_say()[k] = 1;
	// Its words: at war, 0x21; without a message, a third the player is at
	// war with too and that is aggressive toward it, from one that rand
	// picks (0x1f with it), or 0x20.
	if (message == -1) {
		if (player(c, me()).at_war()[u32(other())]) {
			message = 0x21;
		} else {
			const int32_t start = (static_cast<int32_t>(civ3::direct_at<civ3::crt::rand>(c, depth)) % 31) & 0xffff;
			message = 0x20;
			for (int32_t k = 1; k < 32; ++k) {
				const int32_t p = (start + k) % 31 + 1;
				if (!(the_game(c).player_bits() & (1u << (player(c, p).id() & 31)))) continue;
				if (!(player(c, me()).alliances()[u32(p)] & (1u << (other() & 31)))) {
					const uint32_t treaties = player(c, me()).treaties()[u32(other())];
					if (!(treaties & 4) && !(treaties & 1)) continue;
				}
				if (!player(c, me()).at_war()[u32(p)] || !player(c, other()).at_war()[u32(p)]) continue;
				if (player(c, p).relations()[u32(me())][5] > 0 || player(c, p).relations()[u32(me())][13] > 0) {
					message = 0x1f;
					arg = p;
					break;
				}
			}
		}
		++self.messages_said();
	} else if (message < 0x35) {
		++self.messages_said();
	}
	const uint32_t surface = self.form().surface().addr;
	civ3::direct_at<civ3::engine::surface_set_font>(c, depth, civ3::Surface(c, surface),
		civ3::ui::font_get_at(c, depth, 0xe, 0, 0), civ3::DrawingFont(c, 0),
		civ3::DrawingFont(c, 0), civ3::DrawingFont(c, 0));
	if (message < 0x35) direct_at<diplomacy_form_print_ai_message>(c, depth, self, message, arg);
	else direct_at<diplomacy_form_print_message>(c, depth, self, message, arg);
	int32_t lines = 0;
	for (uint32_t text = civ3::temp_str(c).addr; text; ++lines)
		text = civ3::direct_at<civ3::ui::surface_wrap_line>(c, depth, surface, text, 0x1a8);
	self.their_message() = message;
	self.their_message_arg() = arg;
	self.their_message_lines() = lines;
	// The outcome its words lead to.
	switch (message) {
	case 2: self.outcome() = 1; break;
	case 5:
		self.their_proposal() = 0;
		self.outcome() = 3;
		break;
	case 6: self.outcome() = 2; break;
	case 7: self.outcome() = 4; break;
	case 8: self.outcome() = 5; break;
	default: self.outcome() = 0; break;
	}
	direct_at<diplomacy_form_assemble_tradable_items>(c, depth, self);
	direct_at<diplomacy_form_reset_our_message_choices>(c, depth, self);
	// The trade ended, its lists emptied inline (each offer deleted).
	const auto ends = [&] {
		self.their_proposal() = 0;
		for (const TripleList& list : {theirs_list(), ours_list()}) {
			for (uint32_t o = list.head().get(); o;) {
				const uint32_t next = TripleNode(c, o).next().get();
				TripleNode(c, o).delete_with_at(c, depth, 1);
				o = next;
			}
			list.head() = nullptr;
			list.tail() = nullptr;
			list.count() = 0;
		}
		if (self.meeting()) civ3::direct_at<civ3::ui::diplomacy_form_end_meeting>(c, depth,
			self);
		self.first_their_offer() = 0;
		self.first_our_offer() = 0;
	};
	if (self.outcome() == 3) {
		if (!theirs_list().count() || !ours_list().count()) {
			ends();
			return;
		}
	} else if (self.outcome() == 1) {
		if (!theirs_list().count() && !ours_list().count()) {
			ends();
			return;
		}
		// Its offence counted.
		if (multiplayer()) {
			const int32_t n = player(c, me()).relations()[u32(other())][6];
			direct_at<net::send_relation>(c, depth, the_mp_object(c), me(), other(), 6, n + 1);
		} else {
			player(c, me()).relations()[u32(other())][6] = player(c, me()).relations()[u32(other())][6] + 1;
		}
	}
	civ3::direct_at<civ3::ui::window_refresh>(c, depth, civ3::Form(c, civ3::the_main_gui(c).addr));
	self.open() = 1;
	civ3::direct_at<civ3::ui::close_popups>(c, depth, false);
	self.form().window().run_at(c, depth, 0, code_of<&diplomacy_form_idle>().addr, 0);
}

void diplomacy_form_print_ai_message(rc::Cpu& c, DiplomacyForm self, int32_t message, int32_t arg) {
	// The name of the script's section, made where the original's frame
	// has it; the calls go below it.
	constexpr uint32_t depth = words_depth;
	const Text<0x100> section = Frame(c).local<char[0x100]>(0x100);
	section.bytes()[0] = 0;
	const uint32_t none = ~0u;
	const auto me = civ3::the_main_screen(c).screen_player().get();
	const int32_t other = self.other();
	const auto param = [&](uint32_t index, uint32_t text) { civ3::direct_at<civ3::engine::text_param_string>(c,
		depth, index, text, static_cast<int32_t>(none), static_cast<int32_t>(none)); };
	// The parameters of the words, from `first`: a name (L its leader's,
	// F the formal one, A the adjective, N the noun) of whom (M the
	// player, O the other, T the third that `arg` names) for each pair of
	// letters, and for "--" one that `special` makes.
	const auto words = [&](uint32_t first, std::string_view spec, auto special) {
		for (uint32_t index = first; spec.size() >= 2; ++index, spec.remove_prefix(std::min<size_t>(spec.size(), 3))) {
			if (spec[0] == '-') {
				special(index);
				continue;
			}
			const int32_t p = spec[1] == 'M' ? me : spec[1] == 'O' ? other : arg;
			const uint32_t of = player(c, p).addr;
			const uint32_t text = spec[0] == 'L'   ? civ3::direct_at<civ3::players::leader_name>(c, depth,
				civ3::Player(c, of)).addr
			                      : spec[0] == 'F' ? civ3::direct_at<civ3::players::civ_formal_name>(c, depth,
				civ3::Player(c, of)).addr
			                      : spec[0] == 'A' ? civ3::direct_at<civ3::players::civ_adjective>(c, depth,
				civ3::Player(c, of)).addr
			                                       : civ3::direct_at<civ3::players::civ_noun>(c, depth,
				civ3::Player(c, of)).addr;
			param(index, text);
		}
	};
	const auto say = [&](std::string_view spec) { words(0, spec, [](uint32_t) {}); };
	const auto name = [&](const char* text) { Bytes(c, section.addr).strcpy(text); };
	// The offers of the other's list to the player (theirs) or the
	// player's to it, as a parameter.
	const TripleList theirs = self.their_offers()[other], ours = self.our_offers()[other];
	const auto offers = [&](uint32_t index, TripleList list, bool skip_peace) {
		direct_at<diplomacy_form_param_offers>(c, depth, self, index, list, static_cast<uint8_t>(skip_peace));
	};
	const auto at_war = [&] { return player(c, me).at_war()[u32(other)] != 0; };
	switch (message) {
	case 0x00: say("LO FO AO NO"), name("AIFIRSTCONTACT"); break;
	case 0x01:
		words(0, "-- -- LM FM LO FO AO NO", [&](uint32_t i) { offers(i, i == 0 ? theirs : ours, false); });
		name("AIFIRSTDEAL");
		break;
	case 0x02:
		// The tribute: what the player gives, and the other's best unit
		// [guess], or its troops.
		words(0, "LM FM AM -- -- LO FO AO NO", [&](uint32_t i) {
			if (i == 3) return offers(i, ours, false);
			const auto unit = civ3::direct_at<civ3::players::best_unit>(c, depth,
				civ3::Player(c, player(c, other).addr));
			if (unit == -1) {
				civ3::temp_str(c).bytes()[0] = 0;
				const auto troops = direct_at<engine::text_buffer_check_ptr>(c, depth, the_text_buffer(c),
					text_labels(c)[labels::troops / sizeof(uint32_t)].get());
				Bytes(c, temp_str(c).addr).strcpy(Bytes(c, troops));
				param(i, civ3::temp_str(c).addr);
			} else {
				param(i, civ3::the_scenario(c).unit_types()[u32(unit)].name().addr);
			}
		});
		name("AIDEMANDTRIBUTE");
		break;
	case 0x03: say("LM LO FO AO NO"), name("AIACCEPTTRIBUTE"); break;
	case 0x04: say("LM FM AM NM LO FO AO NO"), name("AIBLUFFISCALLED"); break;
	case 0x05: say("LM FM AM LO FO"), name("AIRENEGOTIATE"); break;
	case 0x06: say("LM FM AM LO FO AO NO"), name("AIRENEGOTIATEPEACE"); break;
	case 0x07:
		// The city that `arg` names (its name's place past none, where
		// there is no such city).
		words(0, "LM FM AM -- LO FO AO NO",
		      [&](uint32_t i) { param(i, find_city(the_city_list(c), arg).name().addr); });
		name("AIBORDERWARNING");
		break;
	case 0x08: say("LM FO AO"), name("AIBORDERWAR"); break;
	case 0x09: say("LM FM AM NM LO FO AO NO"), name("AIDONTTEST"); break;
	case 0x0a: say("LM FO"), name("AIOVERLOOK"); break;
	case 0x0b: name("AIWILLACCEPT"); break;
	case 0x0c:
		if (at_war()) say("LM"), name("AICOUNTERWAR");
		else say("LM"), name("AICOUNTERPEACE");
		break;
	case 0x0d:
		if (at_war()) say("LM FM AM FO AO"), name("AINOCOUNTERWAR");
		else say("LM FM AM FO AO NM NO"), name("AINOCOUNTERPEACE");
		break;
	case 0x0e:
	case 0x0f:
		words(0, "LM FM AM FO AO -- --", [&](uint32_t i) { offers(i, i == 5 ? theirs : ours, false); });
		name(message == 0x0e ? "AITECHTRADE" : "AILUXURYTRADE");
		break;
	case 0x10: say("LM FM AM LO FO AO NO"), name("AILOANOFFER"); break;
	case 0x11: say("LM FM AM NM LO FO AO NO"), name("AINOLOANOFFER"); break;
	case 0x12: say("LM FM AM FO AO"), name("AIMAPTRADE"); break;
	case 0x13: say("LM FM AM FO AO"), name("AINOMAPTRADE"); break;
	case 0x14:
		words(0, "LM FM AM FO AO FT --", [&](uint32_t i) { offers(i, ours, false); });
		name("AICOMMUNICATIONS");
		break;
	case 0x15:
		words(0, "LM FM AM -- LO FO AO NO", [&](uint32_t i) { offers(i, ours, true); });
		name("AIGIVEPEACETREATY");
		break;
	case 0x16: say("LM FM AM NM LO FO AO NO"), name("AIPEACETREATYTHREAT"); break;
	case 0x17: say("LM FM AM NM LO FO AO NO"), name("AINOPEACETREATYTHREAT"); break;
	case 0x18: say("LM FM AM NM LO FO AO NO"), name("AIPEACETREATY"); break;
	case 0x19: say("LM FM AM NM LO FO AO NO"), name("AINOPEACETREATY"); break;
	case 0x1a: say("LM FM AM LO FO AO NO"), name("AIMUTUALPROTECTION"); break;
	case 0x1b: say("LM FM AM LO FO AO NO"), name("AIRIGHTOFPASSAGE"); break;
	case 0x1c: name("AINORIGHTOFPASSAGE"); break;
	case 0x1d: say("LM FM AM FT NT LO FO AO NO"), name("AIMILITARYALLIANCE"); break;
	case 0x1e: say("LM FM AM FT LO FO AO NO"), name("AITRADEEMBARGO"); break;
	case 0x1f: say("LM FM AM FT AT NM LO FO AO NO"), name("AIALLIANCEGREETINGS"); break;
	case 0x20: say("LM FM AM LO FO AO NO"), name("AIPEACEGREETINGS"); break;
	case 0x21: say("LM FM AM NM LO FO AO NO"), name("AIWARGREETINGS"); break;
	case 0x22:
		words(0, "LM FM AM -- LO FO AO NO", [&](uint32_t i) { offers(i, theirs, false); });
		name("AIGIVETRIBUTE");
		break;
	case 0x23: say("LM FM AM FO AO"), name("AIRECEIVEGIFT"); break;
	case 0x24:
		if (at_war()) say("LM FM AM FO AO"), name("AIACCEPTWAR");
		else name("AIACCEPTPEACE");
		break;
	case 0x25: say("LM FM AM LO FO AO NO"), name("AIWEAKREJECT"); break;
	case 0x26: say("LM FM AM NM LO FO AO NO"), name("AINEUTRALREJECT"); break;
	case 0x27: say("LM FM AM LO FO AO NO"), name("AISTRONGREJECT"); break;
	case 0x28: say("LM FM AM LO FO AO NO"), name("AITOTALREJECT"); break;
	case 0x29: say("LM FM AM LO FO AO NO"), name("AIREJECTTHREAT"); break;
	// A broken deal, a violation of passage or a military presence the
	// player retracts [guess], the other's own, or a third's it was told
	// of.
	case 0x2a:
		if (arg == other) say("LM FM AM FO AO NM NO"), name("AIREJECTBROKENDEAL");
		else say("LM FM AM FO AO FT NO"), name("AIREJECTINFORMEDOFBROKENDEAL");
		break;
	case 0x2b:
		if (arg == other) say("LM FM AM FO AO NM NO"), name("AIREJECTPASSAGEVIOLATION");
		else say("LM FM AM FO AO FT"), name("AIREJECTINFORMEDOFPASSAGEVIOLATION");
		break;
	case 0x2c:
		if (arg == other) say("LM FM AM FO AO NM NO"), name("AIREJECTMILITARYRETRACT");
		else say("LM FM AM FO AO FT"), name("AIREJECTINFORMEDOFMILITARYRETRACT");
		break;
	case 0x2d: say("LM FM AM LO FO AO NO"), name("AITHANKS"); break;
	case 0x2e: name("AIWHATEVER"); break;
	case 0x2f: say("LM FM AM"), name("AIPROPOSALRESPONSE"); break;
	case 0x30: say("LM FM AM"), name("AICOUNTERRESPONSE"); break;
	case 0x31: say("LM FM AM"), name("AIREJECTRESPONSE"); break;
	case 0x32: say("LM FM AM FO AO NM"), name("AIUNDERSTANDRESPONSE"); break;
	case 0x33: say("LM FM AM LO FO AO NO"), name("AIWILLRETREAT"); break;
	case 0x34: say("LM FM AM LO FO AO NO"), name("AIWILLRETURNHOME"); break;
	default: break;
	}
	diplomacy_form_print_section(c, self);
}

} // namespace civ3::ui

CIV3_ADAPTER(diplomacy_form_param_offers, civ3::ui::diplomacy_form_param_offers);
CIV3_ADAPTER(diplomacy_form_print_any_message, civ3::ui::diplomacy_form_print_any_message);
CIV3_ADAPTER(surface_wrap_line, civ3::ui::surface_wrap_line);
CIV3_ADAPTER(diplomacy_form_set_their_message, civ3::ui::diplomacy_form_set_their_message);
CIV3_ADAPTER(diplomacy_form_close, civ3::ui::diplomacy_form_close);
CIV3_ADAPTER(diplomacy_form_reset_our_message_choices, civ3::ui::diplomacy_form_reset_our_message_choices);
CIV3_ADAPTER(diplomacy_form_draw_tradeable_items, civ3::ui::diplomacy_form_draw_tradeable_items);
CIV3_ADAPTER(diplomacy_form_assemble_tradable_items, civ3::ui::diplomacy_form_assemble_tradable_items);
CIV3_ADAPTER(diplomacy_form_print_ai_message, civ3::ui::diplomacy_form_print_ai_message);
CIV3_ADAPTER(diplomacy_form_do_diplomacy, civ3::ui::diplomacy_form_do_diplomacy);

// The constructor (0x00504450), of the global diplomacy_form alone: the
// form, the table's lists of offers, the player's choices empty (a message
// list, constructed inline), the boxes, the art, the leader's surface and
// head, a text field, then its own vtables; no categories or items yet and
// no path read, then the reset.
civ3::DiplomacyForm civ3::ui::diplomacy_form_construct(rc::Cpu& c, DiplomacyForm f) {
	using civ3::gaddr;
	namespace crt = civ3::crt;
	civ3::direct<civ3::engine::form_construct>(c, civ3::Form(c, f.addr));
	for (const uint32_t offers : {f.their_offers()[0].addr, f.our_offers()[0].addr})
		civ3::direct<crt::eh_vector_constructor_iterator>(c, gaddr<void>(offers), sizeof(civ3::TripleListLayout), 32,
		                                                  civ3::code_of<&civ3::triple_list::construct>().addr,
		                                                  civ3::code_of<&civ3::triple_list::destruct>().addr);
	const civ3::TripleList choices = f.our_choices();
	choices.vtable() = CIV3_VTABLE(message_list_vtable);
	choices.head().set(0);
	choices.tail().set(0);
	choices.count() = 0;
	civ3::direct<civ3::ui::table_construct>(c, f.boxes());
	for (const civ3::Sprite s : {f.talk_art(), f.proposal_art(), f.trade_art(), f.up_arrow(), f.down_arrow(), f.person_art()})
		civ3::direct<civ3::engine::sprite_construct>(c, s);
	for (const uint32_t icons : {f.expanded_icons()[0].addr, f.icons()[0].addr})
		civ3::direct<crt::eh_vector_constructor_iterator>(c, gaddr<void>(icons), civ3::Sprite::size, 11,
		                                                  ::civ3::code_of<&civ3::engine::sprite_construct>().addr, ::civ3::code_of<&civ3::engine::sprite_destruct>().addr);
	civ3::direct<civ3::engine::sprite_construct>(c, civ3::Sprite(c, f.advice_box().addr));
	civ3::direct<civ3::engine::surface_construct>(c, civ3::Surface(c, f.leader_surface().addr));
	civ3::direct<civ3::ui::leader_art_construct>(c, f.leader());
	civ3::direct<civ3::ui::text_field_construct>(c, civ3::TextField(c, f.chat().addr));
	const civ3::Form form = f.form();
	form.window().vtable() = CIV3_VTABLE(diplomacy_form_vtable).addr;
	form.surface().vtable() = CIV3_VTABLE(diplomacy_form_surface_vtable).addr;
	f.categories().set(0);
	for (uint32_t k = 0; k < 11; ++k) f.items()[k].set(0);
	for (uint32_t k = 0; k < f.paths().count; ++k) f.paths()[k].bytes()[0] = 0;
	civ3::direct<civ3::ui::diplomacy_form_reset>(c, f);
	return f;
}
CIV3_ADAPTER(diplomacy_form_construct, civ3::ui::diplomacy_form_construct);

// The destructor: the vtables, the tradable items' lists freed, the edit
// field (0x2070, its destructor inlined: its own reset, its timer and its
// scroll bar's, which calls its buttons' destructors), the leader, the
// surface, the sprites, the boxes, the messages the player can say (each
// node deleted) and the lists of offers, and the form's.
CIV3_HAND_WRITTEN(text_field_destroy);
CIV3_HAND_WRITTEN(timer_destruct);
CIV3_HAND_WRITTEN(scroll_bar_reset);
uint32_t civ3::ui::diplomacy_form_destruct(rc::Cpu& c, DiplomacyForm f) {
	using civ3::gaddr;
	namespace crt = civ3::crt;

	const civ3::Form form = f.form();
	form.window().vtable() = CIV3_VTABLE(diplomacy_form_vtable).addr;
	form.surface().vtable() = CIV3_VTABLE(diplomacy_form_surface_vtable).addr;
	if (const uint32_t list = f.categories().get()) civ3::direct<crt::operator_delete>(c, gaddr<void>(list));
	for (uint32_t k = 0; k < 11; ++k)
		if (const uint32_t list = f.items()[k].get()) civ3::direct<crt::operator_delete>(c, gaddr<void>(list));
	const uint32_t field = f.chat().addr;
	civ3::ui::set_form_vtables(civ3::Form(c, field), CIV3_VTABLE(edit_field_vtable), CIV3_VTABLE(edit_field_surface_vtable));
	civ3::direct<civ3::ui::text_field_destroy>(c, civ3::TextField(c, field));
	civ3::direct<civ3::engine::timer_destruct>(c, civ3::EngineTimer(c, f.chat().blink_timer().addr));
	const ScrollBar bar = f.chat().scroll_bar();
	civ3::ui::set_form_vtables(civ3::Form(c, bar.addr), CIV3_VTABLE(scroll_bar_vtable), CIV3_VTABLE(scroll_bar_part_vtable));
	civ3::direct<civ3::ui::scroll_bar_reset>(c, civ3::ScrollBar(c, bar.addr));
	civ3::ui::destruct_button(c, bar.last().addr);
	civ3::ui::destruct_button(c, bar.first().addr);
	civ3::direct<civ3::engine::form_destruct>(c, civ3::Form(c, bar.addr));
	civ3::direct<civ3::engine::form_destruct>(c, civ3::Form(c, field));
	civ3::direct<civ3::ui::leader_art_destruct>(c, f.leader());
	civ3::direct<civ3::engine::surface_destruct>(c, civ3::Surface(c, f.leader_surface().addr));
	civ3::ui::destruct_sprite(c, f.advice_box().addr);
	for (const uint32_t icons : {f.icons()[0].addr, f.expanded_icons()[0].addr})
		civ3::direct<crt::eh_vector_destructor_iterator>(c, gaddr<void>(icons), civ3::Sprite::size, 11,
		                                                 ::civ3::code_of<&civ3::engine::sprite_destruct>().addr);
	for (const civ3::Sprite s : {f.person_art(), f.down_arrow(), f.up_arrow(), f.trade_art(), f.proposal_art(), f.talk_art()})
		civ3::ui::destruct_sprite(c, s.addr);
	civ3::direct<civ3::ui::table_destruct>(c, f.boxes());
	const civ3::TripleList choices = f.our_choices();
	choices.vtable() = CIV3_VTABLE(message_list_vtable);
	for (uint32_t node = choices.head().get(); node;) {
		const uint32_t next = civ3::TripleNode(c, node).next().get();
		TripleNode(c, node).delete_with(c, 1);
		node = next;
	}
	choices.head().set(0);
	choices.tail().set(0);
	choices.count() = 0;
	for (const uint32_t offers : {f.our_offers()[0].addr, f.their_offers()[0].addr})
		civ3::direct<crt::eh_vector_destructor_iterator>(c, gaddr<void>(offers), sizeof(civ3::TripleListLayout), 32,
		                                                 civ3::code_of<&civ3::triple_list::destruct>().addr);
	return civ3::direct<civ3::engine::form_destruct>(c, civ3::Form(c, f.addr));
}

CIV3_ADAPTER(diplomacy_form_destruct, civ3::ui::diplomacy_form_destruct);
