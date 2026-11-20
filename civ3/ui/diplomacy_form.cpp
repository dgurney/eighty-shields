// The diplomacy screen (civ3/include/civ3/ui/diplomacy_form.h).

#include "platform/timer.h"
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
#include "civ3/override.h"
#include "civ3/ui/screen_lifetimes.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/game_popup.h"
#include "civ3/ui/text_field.h"

CIV3_HAND_WRITTEN(font_get);
CIV3_HAND_WRITTEN(surface_set_font);
CIV3_HAND_WRITTEN(diplomacy_form_print_ai_message);
CIV3_HAND_WRITTEN(diplomacy_form_print_message);
CIV3_HAND_WRITTEN(surface_wrap_text);
CIV3_HAND_WRITTEN(is_multiplayer);
CIV3_RECOMPILED(mp_send_end_deals);
CIV3_RECOMPILED(mp_send_war);
CIV3_RECOMPILED(mp_send_relation);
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
CIV3_RECOMPILED(mp_send_audience);
CIV3_HAND_WRITTEN(player_make_contact);
CIV3_RECOMPILED(mp_send_diplomacy);
CIV3_HAND_WRITTEN(player_hold_meeting);
CIV3_RECOMPILED(mp_pump);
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

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

} // namespace

void diplomacy_form_param_offers(rc::Cpu& c, DiplomacyForm self, uint32_t index, TripleList list, uint8_t skip_peace) {
	// The text, where the original's frame has it; the calls go below it.
	constexpr uint32_t depth = 0x11c;
	const uint32_t text = c.esp - 0x100;
	const auto append = [&](uint32_t s) { copy_str(c, text + u32(std::strlen(ptr(c, text))), s); };
	const auto peace = [&](TripleNode n) { return skip_peace && n.item()[0] == 0 && n.item()[1] == 0; };
	rc::wr8(c.mem, text, 0);
	int32_t count = list.count();
	if (skip_peace)
		for (TripleNode n{c.mem, list.head().get()}; n; n = TripleNode{c.mem, n.next().get()})
			if (peace(n)) --count;
	count = std::min(count, 6);
	int32_t shown = 0;
	for (TripleNode n{c.mem, list.head().get()}; n; n = TripleNode{c.mem, n.next().get()}) {
		if (!peace(n)) {
			direct_at<deal_item_text>(c, depth, self, gaddr<char>{text}, n.item()[0].get(), n.item()[1].get(), n.item()[2].get());
			if (count > 2 && shown != count - 1) append(globals::str_comma_space);
			if (count > 1 && shown == count - 2) {
				if (count == 2) append(globals::str_space);
				append(method_at(c, depth, civ3_text_buffer_check_ptr, globals::text_buffer,
				                 {rc::rd32(c.mem, rc::rd32(c.mem, globals::text_labels) + labels::and_word)}));
				append(globals::str_space);
			}
			++shown;
		}
		if (shown == count) break;
	}
	call_at(c, depth, civ3_text_param_string, {index, text, ~0u, ~0u});
}

void diplomacy_form_print_any_message(rc::Cpu& c, DiplomacyForm self, int32_t message, int32_t arg) {
	if (message < 0x35) direct<diplomacy_form_print_ai_message>(c, self, message, arg);
	else direct<diplomacy_form_print_message>(c, self, message, arg);
}

uint32_t surface_wrap_line(rc::Cpu& c, uint32_t surface, uint32_t text, int32_t) {
	if (!text) return 0;
	rc::wr32(c.mem, globals::text_flow_used, 0);
	return call_method(c, civ3_surface_wrap_text, surface, {text, c.esp + 8, u32(std::strlen(ptr(c, text)))});
}

int32_t diplomacy_form_set_their_message(rc::Cpu& c, DiplomacyForm self, int32_t message, int32_t arg,
                                         int32_t width) {
	const uint32_t surface = self.addr + Form::surface_at;
	call_method(c, civ3_surface_set_font, surface, {call(c, civ3_font_get, {0xe, 0, 0}), 0, 0, 0});
	call_method(c, message < 0x35 ? civ3_diplomacy_form_print_ai_message : civ3_diplomacy_form_print_message, self.addr,
	            {u32(message), u32(arg)});
	// Each line's width goes in the argument's slot, whose address the
	// wrapping takes (the original's; thiscall pops it).
	const uint32_t room = c.esp + 8;
	int32_t lines = 0;
	uint32_t text = globals::temp_str;
	do {
		rc::wr32(c.mem, room, u32(width));
		if (text) {
			rc::wr32(c.mem, globals::text_flow_used, 0);
			text = call_method(c, civ3_surface_wrap_text, surface, {text, room, u32(std::strlen(ptr(c, text)))});
		}
		++lines;
	} while (text);
	return lines;
}

void diplomacy_form_close(rc::Cpu& c, DiplomacyForm self) {
	const auto multiplayer = [&] { return static_cast<uint8_t>(call(c, civ3_is_multiplayer)) != 0; };
	const auto me = [&] { return static_cast<int32_t>(rc::rd32(c.mem, globals::screen_player)); };
	if (self.meeting()) diplomacy_form_end_meeting(c, self);
	if (self.outcome() == 5) {
		if (multiplayer())
			call_method(c, civ3_mp_send_war, globals::mp_object, {u32(me()), u32(self.other())});
		else
			direct<players::declare_war>(c, player(c, me()), self.other(), 0);
	} else if (self.outcome() == 1) {
		const auto offended = [&] {
			return player(c, self.other()).relations()[u32(me())][8];
		};
		if (multiplayer()) {
			const int32_t n = offended();
			call_method(c, civ3_mp_send_relation, globals::mp_object, {u32(self.other()), u32(me()), 8, u32(n + 1)});
		} else {
			offended() = offended() + 1;
		}
		if (multiplayer()) Field<uint8_t>(c.mem, globals::online_rand_noise) = 1;
		if (direct<players::roll_to_declare_war>(c, player(c, self.other()), me())) {
			if (multiplayer())
				call_method(c, civ3_mp_send_war, globals::mp_object, {u32(self.other()), u32(me())});
			else
				direct<players::declare_war>(c, player(c, self.other()), me(), 0);
		}
		if (multiplayer()) Field<uint8_t>(c.mem, globals::online_rand_noise) = 0;
	}
	if (multiplayer() && (the_game(c).human_players() & (1u << (player(c, self.other()).id() & 31))))
		direct<text_field_set_text>(c, TextField(c, self.addr + DiplomacyForm::chat_at), gaddr<int8_t>(globals::str_none));
	if (self.mode() != 2) {
		self.their_proposal() = 0;
		// Each side's offers to the other deleted, the lists emptied.
		for (const uint32_t at : {DiplomacyForm::their_offers_at, DiplomacyForm::our_offers_at}) {
			const uint32_t list = self.addr + at + u32(self.other()) * DiplomacyForm::offer_list_size;
			for (uint32_t item = rc::rd32(c.mem, list + 8); item;) {
				const uint32_t next = rc::rd32(c.mem, item + 0x10);
				call_virtual(c, item, 0, {1});
				item = next;
			}
			rc::wr32(c.mem, list + 8, 0);
			rc::wr32(c.mem, list + 0xc, 0);
			rc::wr32(c.mem, list + 4, 0);
		}
		if (self.meeting()) diplomacy_form_end_meeting(c, self);
		self.first_their_offer() = 0;
		self.first_our_offer() = 0;
	}
	call_virtual(c, self.addr, DiplomacyForm::leave_slot, {0});
	call_method(c, civ3_window_refresh, globals::main_gui);
}

void diplomacy_form_reset_our_message_choices(rc::Cpu& c, DiplomacyForm self) {
	// A neighbour's offset and the landmass's index, where the original's
	// frame has them; the calls go below it.
	constexpr uint32_t depth = 0x2c;
	const uint32_t dx_at = c.esp - 0xc, dy_at = c.esp - 4;
	const uint32_t list = self.addr + DiplomacyForm::our_choices_at;
	for (uint32_t item = rc::rd32(c.mem, list + 8); item;) {
		const uint32_t next = rc::rd32(c.mem, item + 0x10);
		virtual_at(c, depth, item, 0, {1});
		item = next;
	}
	rc::wr32(c.mem, list + 8, 0);
	rc::wr32(c.mem, list + 0xc, 0);
	rc::wr32(c.mem, list + 4, 0);
	const uint32_t surface = self.addr + Form::surface_at;
	const auto append = [&](int32_t message, int32_t arg, int32_t lines) {
		method_at(c, depth, civ3_message_list_append, list, {u32(message), u32(arg), u32(lines)});
	};
	// A choice measured by the words' own setting, or, for some, by printing
	// it in the font of size 0xe and counting the lines it wraps to.
	const auto add = [&](int32_t message, int32_t arg = 0) {
		append(message, arg, direct_at<diplomacy_form_set_their_message>(c, depth, self, message, arg, 0x1a8));
	};
	const auto add_counted = [&](int32_t message) {
		method_at(c, depth, civ3_surface_set_font, surface, {call_at(c, depth, civ3_font_get, {0xe, 0, 0}), 0, 0, 0});
		method_at(c, depth, civ3_diplomacy_form_print_any_message, self.addr, {u32(message), 0});
		int32_t lines = 0;
		for (uint32_t text = globals::temp_str; text; ++lines)
			text = method_at(c, depth, civ3_surface_wrap_line, surface, {text, 0x1a8});
		append(message, 0, lines);
	};
	const auto byte = [&](uint32_t at) { return rc::rd8(c.mem, self.addr + at) != 0; };
	const auto me = [&] { return player(c, static_cast<int32_t>(rc::rd32(c.mem, globals::screen_player))); };
	const auto other = [&] { return self.other().get(); };
	const auto offers = [&](uint32_t at) {
		return self.addr + at + u32(other()) * DiplomacyForm::offer_list_size;
	};
	const auto count = [&](uint32_t at) { return rc::rd32(c.mem, offers(at) + 4); };
	const auto at_peace_without_alliance = [&] {
		return !(me().treaties()[u32(other())] & 4) && !me().at_war()[u32(other())];
	};
	switch (self.mode()) {
	case 1: // meeting
		add(0x3f);
		if (!me().at_war()[u32(other())]) {
			if (byte(0xefc)) {
				int32_t need = me().city_count() * 16;
				const int32_t wonders = direct_at<players::count_wonders_with_small_flag>(c, depth, me(), 8, City(c, 0));
				if (wonders > 0) need += 1000 / wonders;
				if (me().gold_rest() + me().gold_key() < need) add(0x41);
			}
			if (byte(0xefd) && direct_at<players::can_trade_maps>(c, depth, me(), other()) &&
			    direct_at<players::map_value>(c, depth, me(), other(), false) > 0)
				add(0x42);
			if (byte(0xf02)) {
				if (me().contact()[u32(other())] & 0x10)
					add(0x47);
				else if (byte(0xf01) && (me().contact()[u32(other())] & 8))
					add(0x46);
			}
		} else {
			if (byte(0xefe)) {
				// The city of the other on one of the player's landmasses [guess]
				// that the player's units stand beside alone, or -1.
				int32_t found = -1;
				const auto landmasses = [&] {
					const uint16_t n = Field<uint16_t>(c.mem, globals::map_landmass_count);
					return n ? int32_t{n}
					         : static_cast<int32_t>(u32(Field<int32_t>(c.mem, globals::map_landmass_last)) -
					                                u32(Field<int32_t>(c.mem, globals::map_landmass_free_count)) + 1);
				};
				const Map map = the_map(c);
				for (int32_t g = 0; g < landmasses(); ++g) {
					const int32_t id = Field<int32_t>(c.mem, me().unknown_1608().get() + 4 * u32(g));
					const City city{c.mem, the_city_list(c).object(id)};
					if (!city.addr || city.owner() != u32(other())) continue;
					Field<int32_t> dx(c.mem, dx_at);
					for (int32_t k = 1; k < 25; ++k) {
						direct_at<map::neighbor_offset>(c, depth, k, gaddr<int32_t>(dx_at), gaddr<int32_t>(dy_at));
						const int32_t x = direct_at<map::wrap_x>(c, depth, map, city.x() + dx.get());
						// The original adds the x offset to y too (it reads the
						// first output twice): the tiles it checks are on a
						// diagonal through the city, not its neighbours.
						const int32_t y = direct_at<map::wrap_y>(c, depth, map, city.y() + dx.get());
						if (x < 0 || x >= map.width() || y < 0 || y >= map.height()) continue;
						const int32_t index =
						    static_cast<int32_t>((u32(map.width() >> 1) * u32(y) + ((u32(x) & 0xffff) >> 1)) & 0xffff);
						const Tile tile = direct_at<map::tile>(c, depth, map, index);
						if (static_cast<int16_t>(virtual_at(c, depth, tile.addr, Tile::get_landmass)) != g) continue;
						const int32_t mine = static_cast<int32_t>(rc::rd32(c.mem, globals::screen_player));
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
			if (byte(0xeff)) add(0x44);
		}
		if (at_peace_without_alliance()) add(0x4c);
		add(0x4d);
		break;
	case 2: // trading
		if (static_cast<int32_t>(rc::rd32(c.mem, self.addr + 0xeec)) == 1) {
			if (count(DiplomacyForm::their_offers_at)) {
				if (!count(DiplomacyForm::our_offers_at)) {
					add(0x38);
					add(0x39);
				} else if (byte(0xee9)) {
					add(0x35);
					add(0x36);
				} else {
					add(0x3a);
					// Only items of the kinds below 3 on both sides.
					bool small = true;
					for (const uint32_t at : {DiplomacyForm::their_offers_at, DiplomacyForm::our_offers_at})
						for (uint32_t item = rc::rd32(c.mem, offers(at) + 8); item; item = rc::rd32(c.mem, item + 0x10))
							if (static_cast<int32_t>(rc::rd32(c.mem, item + 4)) >= 3) small = false;
					if (small) add(0x3b);
				}
			} else if (count(DiplomacyForm::our_offers_at)) {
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
		} else if (static_cast<int32_t>(rc::rd32(c.mem, self.addr + 0x1390)) == 5) {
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
			if (byte(0xf00) && direct_at<players::can_sign_passage>(c, depth, me(), other(), 1)) add_counted(0x45);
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
	if (!person() && self.mode() == 2 && !byte(0xee9) && count(DiplomacyForm::their_offers_at) &&
	    count(DiplomacyForm::our_offers_at)) {
		method_at(c, depth, civ3_diplomacy_form_ai_answer, self.addr);
	} else {
		rc::wr32(c.mem, self.addr + 0xef4, 0);
		method_at(c, depth, civ3_advisor_say, globals::advisor_words, {u32(other())});
		call_at(c, depth, civ3_play_sound_effect, {0x13});
		rc::wr32(c.mem, self.addr + 0xee4, civ3::platform_at<platform::timer::milliseconds>(c, depth));
	}
	if (!person()) method_at(c, depth, civ3_diplomacy_form_ai_mood, self.addr);
}

void diplomacy_form_draw_tradeable_items(rc::Cpu& c, DiplomacyForm self, int32_t whose) {
	// The digits' buffers, where the original's frame has them; the calls go
	// below it.
	constexpr uint32_t depth = 0xd0;
	const uint32_t frame = c.esp - depth;
	const uint32_t gold_digits = frame + 0x30, spare_digits = frame + 0x80;
	const uint32_t f = self.addr, surface = f + Form::surface_at, temp = globals::temp_str;
	const bool ours = whose == 2;
	const auto i32 = [&](uint32_t at) { return static_cast<int32_t>(rc::rd32(c.mem, f + at)); };
	const auto byte = [&](uint32_t at) { return rc::rd8(c.mem, f + at); };
	const auto append = [&](uint32_t text) { copy_str(c, temp + u32(std::strlen(ptr(c, temp))), text); };
	const auto label = [&](uint32_t offset) {
		return method_at(c, depth, civ3_text_buffer_check_ptr, globals::text_buffer,
		                 {rc::rd32(c.mem, rc::rd32(c.mem, globals::text_labels) + offset)});
	};
	const auto line_height = [&] { return static_cast<int32_t>(method_at(c, depth, civ3_surface_line_height, surface)); };
	const auto style = [&](uint32_t color) { method_at(c, depth, civ3_surface_set_style0, surface, {color, ~0u, 2, 2}); };
	const auto draw_text = [&](int32_t x, int32_t y) {
		method_at(c, depth, civ3_surface_draw_text, surface, {temp, u32(x), u32(y), u32(std::strlen(ptr(c, temp)))});
	};
	// The side's columns: the text's and the icons'.
	const int32_t x = ours ? 0x319 : 0x2c, icons_x = ours ? 0x3de : 0xf1;
	// Its categories (11): opened (0xf0e ours, 0xf19 theirs), expanded
	// (0xf03), the counts of their items (0xf24 ours, 0xf50 theirs), the
	// first row shown (0xec4, 0xec8) and the selected one (0xeb4, 0xeb8).
	const auto open = [&](int32_t k) { return byte((ours ? 0xf0e : 0xf19) + u32(k)) != 0; };
	const auto expanded = [&](int32_t k) { return byte(0xf03 + u32(k)) != 0; };
	const auto count = [&](int32_t k) { return i32((ours ? 0xf24 : 0xf50) + 4 * u32(k)); };
	const auto first = [&] { return i32(ours ? 0xec4 : 0xec8); };
	const auto selected = [&] { return i32(ours ? 0xeb4 : 0xeb8); };
	const auto multiplayer = [&] { return static_cast<uint8_t>(call_at(c, depth, civ3_is_multiplayer)) != 0; };
	const auto person = [&] {
		return (the_game(c).human_players() & (1u << (player(c, self.other()).id() & 31))) != 0;
	};
	// The room of the list, less where a network game with a person shows
	// the expressions, four radio buttons high.
	const auto room = [&](int32_t full, int32_t with_expressions) {
		return multiplayer() && person()
		           ? static_cast<int32_t>(u32(with_expressions) - u32(Sprite(c, globals::radio_button_sprites).height().get()) * 4)
		           : full;
	};
	method_at(c, depth, civ3_surface_set_font, surface, {call_at(c, depth, civ3_font_get, {0xe, 0, 0}), 0, 0, 0});
	int32_t rows = 0;
	for (int32_t k = 0; k < 11; ++k) {
		if (!open(k)) continue;
		++rows;
		if (expanded(k)) rows += count(k);
	}
	// The arrows: up where it scrolled, down where rows are left below.
	const int32_t arrows_x = ours ? 0x2e7 : 0x105;
	if (first() > 0)
		method_at(c, depth, civ3_sprite_draw, f + 0x14c4, {surface, u32(arrows_x), 0x236, 0});
	{
		const int32_t full = room(0x182, 0x193), height = line_height();
		if (height == 0 || (height == -1 && full == INT32_MIN)) divide_error(c, "diplomacy_form_draw_tradeable_items");
		rows -= full / height;
		if (first() < rows) method_at(c, depth, civ3_sprite_draw, f + 0x14f0, {surface, u32(arrows_x), 0x24e, 0});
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
	const auto me_or_other = [&] { return ours ? static_cast<int32_t>(rc::rd32(c.mem, globals::screen_player)) : self.other(); };
	for (int32_t k = 0; k < 11; ++k) {
		if (open(k)) {
			if (row >= first()) {
				color(i32(0xeec) == 2 || count(k) == 0, row);
				if (expanded(k) && count(k) > 0)
					method_at(c, depth, civ3_sprite_draw, f + 0x1548 + 0x2c * u32(k), {surface, u32(icons_x - 0x25), u32(y - 2), 0});
				else
					method_at(c, depth, civ3_sprite_draw, f + 0x172c + 0x2c * u32(k), {surface, u32(icons_x - 0x1c), u32(y - 2), 0});
				rc::wr8(c.mem, temp, 0);
				append(method_at(c, depth, civ3_text_buffer_check_ptr, globals::text_buffer,
				                 {rc::rd32(c.mem, rc::rd32(c.mem, f + 0x139c) + 12 * u32(k))}));
				if (k == 7) {
					// Gold: the side's treasury.
					append(globals::str_space);
					append(globals::str_open_paren);
					const Player p = player(c, me_or_other());
					civ3::crt::write_decimal(c, gold_digits, p.gold_rest() + p.gold_key());
					append(gold_digits);
					append(globals::str_space);
					append(label(labels::in_treasury));
					append(globals::str_close_paren);
				}
				draw_text(x, y);
				y += line_height();
			}
			++row;
			if (expanded(k) && !overflows(y)) {
				// Its items (12 bytes each: their object at 0, ours and
				// theirs to trade at 4 and 6, tradeable by us and them at 5
				// and 7, and the bits of the sides that offered them at 8).
				const uint32_t items = rc::rd32(c.mem, f + 0x13a0 + 4 * u32(k));
				uint32_t item = items;
				for (int32_t j = 0, shown = 0; shown < count(k); ++j, item += 12) {
					if (!rc::rd8(c.mem, item + (ours ? 4 : 6)) || (rc::rd8(c.mem, item + 8) & (ours ? 2 : 1))) continue;
					if (row >= first()) {
						color(i32(0xeec) == 2 || !rc::rd8(c.mem, item + (ours ? 5 : 7)), row);
						rc::wr8(c.mem, temp, 0);
						method_at(c, depth, civ3_diplomacy_form_print_tradable_item_name, f,
						          {temp, u32(k), u32(j), rc::rd32(c.mem, item), rc::rd32(c.mem, item + 4),
						           rc::rd32(c.mem, item + 8)});
						if (k == 1 || k == 2 || k == 4) {
							// A player's: its civilization's noun.
							append(globals::str_space);
							append(method_at(c, depth, civ3_player_civ_noun, player(c, j).addr));
						} else if (k == 5 || k == 6) {
							// A resource: the side's copies of it to spare.
							append(globals::str_space);
							append(globals::str_open_paren);
							const uint32_t spare = player(c, me_or_other()).spare_resources().get();
							civ3::crt::write_decimal(c, spare_digits, static_cast<int32_t>(rc::rd8(c.mem, spare + u32(j))));
							append(spare_digits);
							append(globals::str_space);
							append(label(labels::extra));
							append(globals::str_close_paren);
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
	const uint32_t f = self.addr;
	const auto me = [&] { return static_cast<int32_t>(rc::rd32(c.mem, globals::screen_player)); };
	const auto other = [&]() -> int32_t { return self.other(); };
	const auto items = [&](uint32_t k) { return rc::rd32(c.mem, f + 0x13a0 + 4 * k); };
	const auto in_game = [&](int32_t p) { return (the_game(c).player_bits() & (1u << (player(c, p).id() & 31))) != 0; };
	const auto person = [&](int32_t p) { return (the_game(c).human_players() & (1u << (player(c, p).id() & 31))) != 0; };
	const auto contact = [&](int32_t p, int32_t q) { return (player(c, p).contact()[u32(q)] & 1) != 0; };
	const auto list = [&](uint32_t at) { return f + at + u32(other()) * DiplomacyForm::offer_list_size; };
	// An item's four flags: the player has it and can trade it, the other
	// has it and can trade it; its offered bits cleared.
	const auto set = [&](uint32_t k, uint32_t j, bool ours, bool ours_ok, bool theirs, bool theirs_ok) {
		const uint32_t item = items(k) + 12 * j;
		rc::wr8(c.mem, item + 4, ours);
		rc::wr8(c.mem, item + 5, ours_ok);
		rc::wr8(c.mem, item + 6, theirs);
		rc::wr8(c.mem, item + 7, theirs_ok);
	};
	const auto clear_offered = [&](uint32_t k, uint32_t j) { rc::wr32(c.mem, items(k) + 12 * j + 8, 0); };
	// A category's side opened, its count raised.
	const auto add = [&](uint32_t k, bool ours) {
		rc::wr8(c.mem, f + (ours ? 0xf0e : 0xf19) + k, 1);
		const uint32_t at = f + (ours ? 0xf24 : 0xf50) + 4 * k;
		rc::wr32(c.mem, at, rc::rd32(c.mem, at) + 1);
	};
	const auto reset = [&](uint32_t k) {
		rc::wr8(c.mem, f + 0xf0e + k, 0);
		rc::wr8(c.mem, f + 0xf19 + k, 0);
		rc::wr32(c.mem, f + 0xf24 + 4 * k, 0);
		rc::wr32(c.mem, f + 0xf50 + 4 * k, 0);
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
	const auto remove = [&](uint32_t from, uint32_t o) {
		const uint32_t prev = rc::rd32(c.mem, o + 0x14), next = rc::rd32(c.mem, o + 0x10);
		if (prev) {
			if (next) {
				rc::wr32(c.mem, prev + 0x10, next);
				rc::wr32(c.mem, next + 0x14, prev);
			} else {
				rc::wr32(c.mem, prev + 0x10, 0);
				rc::wr32(c.mem, from + 0xc, prev);
			}
		} else if (next) {
			rc::wr32(c.mem, next + 0x14, 0);
			rc::wr32(c.mem, from + 8, next);
		} else {
			rc::wr32(c.mem, from + 8, 0);
			rc::wr32(c.mem, from + 0xc, 0);
		}
		virtual_at(c, depth, o, 0, {1});
		rc::wr32(c.mem, from + 4, rc::rd32(c.mem, from + 4) - 1);
		return next;
	};
	const auto empty = [&](uint32_t from) {
		for (uint32_t o = rc::rd32(c.mem, from + 8); o;) {
			const uint32_t next = rc::rd32(c.mem, o + 0x10);
			virtual_at(c, depth, o, 0, {1});
			o = next;
		}
		rc::wr32(c.mem, from + 8, 0);
		rc::wr32(c.mem, from + 0xc, 0);
		rc::wr32(c.mem, from + 4, 0);
	};
	for (;;) {
		// While at war or meeting, nothing but peace unless the player
		// offers it (an offer of kind 0, id 0).
		const bool talking = player(c, me()).at_war()[u32(other())] || self.meeting();
		bool blocked = talking;
		if (talking)
			for (uint32_t o = rc::rd32(c.mem, list(DiplomacyForm::our_offers_at) + 8); o; o = rc::rd32(c.mem, o + 0x10))
				if (!rc::rd32(c.mem, o + 4) && !rc::rd32(c.mem, o + 8)) {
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
				rc::wr8(c.mem, items(4) + 12 * u32(p) + 4, ours);
				rc::wr8(c.mem, items(4) + 12 * u32(p) + 5, ours);
				if (ours) add(4, true);
				const bool theirs = contact(other(), p) && !contact(me(), p);
				rc::wr8(c.mem, items(4) + 12 * u32(p) + 6, theirs);
				rc::wr8(c.mem, items(4) + 12 * u32(p) + 7, theirs);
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
			const auto count = [&] { return Field<int32_t>(c.mem, globals::scenario_good_count).get(); };
			for (int32_t g = 0; g < count(); ++g) {
				const uint32_t good = rc::rd32(c.mem, globals::scenario_goods) + u32(g) * sizeof(biq::Resource::Layout);
				if (!blocked && static_cast<uint8_t>(method_at(c, depth, k == 5 ? civ3_resource_is_strategic : civ3_resource_is_luxury, good))) {
					const auto imports = [&](int32_t to, int32_t from, uint32_t trade) {
						return static_cast<uint8_t>(method_at(c, depth, civ3_player_can_import_from, player(c, to).addr,
						                                      {u32(from), u32(g), 0, 0, trade})) != 0;
					};
					const uint32_t item = items(k) + 12 * u32(g);
					const bool ours = imports(other(), me(), 0);
					rc::wr8(c.mem, item + 4, ours);
					if (ours) add(k, true);
					rc::wr8(c.mem, item + 5, imports(other(), me(), 1));
					const bool theirs = imports(me(), other(), 0);
					rc::wr8(c.mem, item + 6, theirs);
					if (theirs) add(k, false);
					rc::wr8(c.mem, item + 7, imports(me(), other(), 1));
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
			rc::wr8(c.mem, items(7) + 12 * j + 4, ours);
			rc::wr8(c.mem, items(7) + 12 * j + 5, ours);
			if (ours) add(7, true);
			const bool theirs = !blocked && (j == 0 || treasury(other()) > 0);
			rc::wr8(c.mem, items(7) + 12 * j + 6, theirs);
			rc::wr8(c.mem, items(7) + 12 * j + 7, theirs);
			if (theirs) add(7, false);
			clear_offered(7, j);
		}
		// 8: the technologies one knows that the other can research and
		// would take [guess].
		reset(8);
		for (int32_t t = 0; t < Field<int32_t>(c.mem, globals::scenario_tech_count).get(); ++t) {
			if (!blocked) {
				const auto gives = [&](int32_t from, int32_t to) {
					return direct_at<players::has_tech>(c, depth, player(c, from), t) &&
					       method_at(c, depth, civ3_player_can_research, player(c, to).addr, {u32(t)}) &&
					       static_cast<uint8_t>(method_at(c, depth, civ3_player_would_trade_tech, player(c, to).addr,
					                                      {u32(t), u32(from)}));
				};
				const bool ours = gives(me(), other());
				rc::wr8(c.mem, items(8) + 12 * u32(t) + 4, ours);
				rc::wr8(c.mem, items(8) + 12 * u32(t) + 5, ours);
				if (ours) add(8, true);
				const bool theirs = gives(other(), me());
				rc::wr8(c.mem, items(8) + 12 * u32(t) + 6, theirs);
				rc::wr8(c.mem, items(8) + 12 * u32(t) + 7, theirs);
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
					rc::wr8(c.mem, items(9) + 12 * u32(id) + 4, ours);
					rc::wr8(c.mem, items(9) + 12 * u32(id) + 5, ours);
					if (ours) add(9, true);
					const bool theirs = tradeable(other());
					rc::wr8(c.mem, items(9) + 12 * u32(id) + 6, theirs);
					rc::wr8(c.mem, items(9) + 12 * u32(id) + 7, theirs);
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
				    static_cast<uint8_t>(method_at(c, depth, civ3_player_shares_landmass, player(c, me()).addr, {u32(other())})) &&
				    Unit(c, unit).type() == Field<int32_t>(c.mem, globals::scenario_captured_unit).get()) {
					const auto in_capital = [&](int32_t p) {
						const uint32_t capital = cities.object(player(c, p).capital());
						if (!capital) return false;
						const Unit u(c, unit);
						if (u.x() != City(c, capital).x() || u.y() != City(c, capital).y()) return false;
						const uint32_t strategies =
						    Ptr<biq::UnitType>(c.mem, globals::scenario_unit_types)[u32(u.type())].ai_strategies();
						return !((strategies >> 1) & 1);
					};
					const bool ours = in_capital(me());
					rc::wr8(c.mem, items(10) + 12 * u32(id) + 4, ours);
					rc::wr8(c.mem, items(10) + 12 * u32(id) + 5, ours);
					if (ours) add(10, true);
					const bool theirs = in_capital(other());
					rc::wr8(c.mem, items(10) + 12 * u32(id) + 6, theirs);
					rc::wr8(c.mem, items(10) + 12 * u32(id) + 7, theirs);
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
		for (const auto& [at, ok, bit, counts] : {std::tuple{DiplomacyForm::their_offers_at, 7u, 1u, 0xf50u},
		                                          std::tuple{DiplomacyForm::our_offers_at, 5u, 2u, 0xf24u}}) {
			const uint32_t from = list(at);
			for (uint32_t o = rc::rd32(c.mem, from + 8); o;) {
				const auto kind = static_cast<int32_t>(rc::rd32(c.mem, o + 4));
				const uint32_t base = kind >= 0 && kind <= 10 ? items(u32(kind)) : 0;
				const uint32_t item = base + 12 * rc::rd32(c.mem, o + 8);
				if (rc::rd8(c.mem, item + ok)) {
					rc::wr32(c.mem, item + 8, rc::rd32(c.mem, item + 8) | bit);
					const uint32_t count = f + counts + 4 * u32(kind);
					rc::wr32(c.mem, count, rc::rd32(c.mem, count) - 1);
					o = rc::rd32(c.mem, o + 0x10);
				} else if (kind == 0 && !rc::rd32(c.mem, o + 8)) {
					restart = true;
					break;
				} else {
					o = remove(from, o);
				}
			}
			if (restart) break;
		}
		if (restart) {
			self.their_proposal() = 0;
			empty(list(DiplomacyForm::their_offers_at));
			empty(list(DiplomacyForm::our_offers_at));
			if (self.meeting()) method_at(c, depth, civ3_diplomacy_form_end_meeting, f);
			self.first_their_offer() = 0;
			self.first_our_offer() = 0;
			continue;
		}
		break;
	}
	// A lump sum offered beyond the side's treasury taken off.
	const uint32_t gold = items(7);
	for (const auto& [at, bit, counts, p] : {std::tuple{DiplomacyForm::their_offers_at, 1u, 0xf6cu, other()},
	                                         std::tuple{DiplomacyForm::our_offers_at, 2u, 0xf40u, me()}}) {
		if (!(rc::rd32(c.mem, gold + 0x14) & bit)) continue;
		const uint32_t from = list(at);
		for (uint32_t o = rc::rd32(c.mem, from + 8); o;) {
			const int32_t treasury = player(c, p).gold_rest() + player(c, p).gold_key();
			if (rc::rd32(c.mem, o + 4) == 7 && rc::rd32(c.mem, o + 8) == 1 &&
			    static_cast<int32_t>(rc::rd32(c.mem, o + 0xc)) > treasury) {
				rc::wr32(c.mem, gold + 0x14, rc::rd32(c.mem, gold + 0x14) & ~bit);
				rc::wr32(c.mem, f + counts, rc::rd32(c.mem, f + counts) - 1);
				o = remove(from, o);
			} else {
				o = rc::rd32(c.mem, o + 0x10);
			}
		}
	}
	// In a hotseat game, an offer unlike what the two offered each other
	// (hotseat_offers) takes back both players' acceptance
	// (hotseat_accepted).
	if (!the_game(c).is_offline_mp()) return;
	bool differs = false;
	for (const auto& [at, keeper, kept_for] : {std::tuple{DiplomacyForm::their_offers_at, other(), me()},
	                                           std::tuple{DiplomacyForm::our_offers_at, me(), other()}}) {
		if (differs) break;
		for (uint32_t o = rc::rd32(c.mem, list(at) + 8); o && !differs; o = rc::rd32(c.mem, o + 0x10)) {
			bool found = false;
			for (uint32_t q = rc::rd32(c.mem, player(c, keeper).hotseat_offers()[u32(kept_for)].addr + 8); q && !found;
			     q = rc::rd32(c.mem, q + 0x10))
				found = rc::rd32(c.mem, q + 0xc) == rc::rd32(c.mem, o + 0xc) && rc::rd32(c.mem, q + 4) == rc::rd32(c.mem, o + 4) &&
				        rc::rd32(c.mem, q + 8) == rc::rd32(c.mem, o + 8);
			if (!found) differs = true;
		}
	}
	if (!differs) return;
	for (const auto& [p, q] : {std::pair{other(), me()}, std::pair{me(), other()}}) {
		const uint32_t flag = player(c, p).hotseat_accepted().addr + u32(q);
		if (rc::rd8(c.mem, flag)) rc::wr8(c.mem, flag, 0);
	}
}

void diplomacy_form_do_diplomacy(rc::Cpu& c, DiplomacyForm self, int32_t message, int32_t arg, int32_t civ,
                                 uint8_t no_audience, uint8_t meeting, uint8_t their_proposal, uint32_t our_offers,
                                 uint32_t their_offers) {
	// The two game popups the original makes on its stack (a confirmation
	// of war, the AI's audience), where its frame has them; the calls go
	// below it.
	constexpr uint32_t depth = 0x4dac;
	const GamePopup war_popup(c, c.esp - 0x26c0), audience_popup(c, c.esp - 0x4d74);
	const uint32_t f = self.addr;
	const auto multiplayer = [&] { return static_cast<uint8_t>(call_at(c, depth, civ3_is_multiplayer)) != 0; };
	const auto me = [&] { return static_cast<int32_t>(rc::rd32(c.mem, globals::screen_player)); };
	const auto other = [&]() -> int32_t { return self.other(); };
	const auto person = [&](int32_t p) { return (the_game(c).human_players() & (1u << (player(c, p).id() & 31))) != 0; };
	const auto label = [&](uint32_t offset) {
		return method_at(c, depth, civ3_text_buffer_check_ptr, globals::text_buffer,
		                 {rc::rd32(c.mem, rc::rd32(c.mem, globals::text_labels) + offset)});
	};
	const uint32_t none = ~0u;
	const auto param = [&](uint32_t index, uint32_t text) { call_at(c, depth, civ3_text_param_string, {index, text, none, none}); };
	// A network game that waits [guess] (0x76743d) logs that it cannot.
	if (multiplayer() && rc::rd8(c.mem, globals::mp_diplomacy_busy)) {
		method_at(c, depth, civ3_message_log_add, globals::main_gui, {label(0x84), none, none});
		return;
	}
	const uint32_t popup_form = call_at(c, depth, civ3_get_popup_form);
	const auto open = [&] { return rc::rd8(c.mem, f + 0xea7) != 0; };
	if (open() && multiplayer()) return;
	if (open()) {
		if (other() == civ) return;
		if (self.meeting() || self.outcome() == 5) {
			// Leaving a meeting with war declared: cannot where a treaty of
			// kind 4 [guess] binds, else ask.
			method_at(c, depth, civ3_game_popup_construct, war_popup.addr);
			const auto bound = method_at(c, depth, civ3_player_has_treaty, player(c, me()).addr, {u32(civ), 4});
			method_at(c, depth, civ3_popup_form_set_text, war_popup.addr,
			          {globals::script_path, bound ? globals::str_cant_confirm_war : globals::str_confirm_war, none, 0, 0, 0});
			const auto answer = static_cast<int32_t>(method_at(c, depth, civ3_popup_show, war_popup.addr, {0, 0}));
			if (bound) {
				method_at(c, depth, civ3_form_destruct, war_popup.addr + GamePopup::head_at);
				method_at(c, depth, civ3_popup_destruct, war_popup.addr);
				return;
			}
			method_at(c, depth, civ3_game_popup_destruct, war_popup.addr);
			if (answer == 1) return;
		}
		direct_at<diplomacy_form_close>(c, depth, self);
	}
	self.other() = civ;
	if (!no_audience) {
		if (!person(civ)) {
			if (multiplayer()) {
				// The AI's audience queued for the network.
				const uint32_t pending = globals::mp_pending_deal;
				if (rc::rd8(c.mem, pending)) return;
				rc::wr8(c.mem, pending + 0x12, their_proposal);
				rc::wr8(c.mem, pending, 1);
				rc::wr32(c.mem, pending + 4, u32(message));
				rc::wr32(c.mem, pending + 8, u32(arg));
				rc::wr32(c.mem, pending + 0xc, u32(civ));
				rc::wr8(c.mem, pending + 0x10, 0);
				rc::wr8(c.mem, pending + 0x11, meeting);
				const TripleList to_ours{c.mem, pending + 0x14}, to_theirs{c.mem, pending + 0x24};
				direct_at<triple_list::clear>(c, depth, to_ours);
				direct_at<triple_list::clear>(c, depth, to_theirs);
				for (const auto& [from, to] : {std::pair{our_offers, to_ours}, std::pair{their_offers, to_theirs}}) {
					if (!from) continue;
					for (uint32_t o = rc::rd32(c.mem, from + 8); o; o = rc::rd32(c.mem, o + 0x10))
						direct_at<triple_list::append>(c, depth, to, static_cast<int32_t>(rc::rd32(c.mem, o + 4)),
						                               static_cast<int32_t>(rc::rd32(c.mem, o + 8)),
						                               static_cast<int32_t>(rc::rd32(c.mem, o + 0xc)));
				}
				const uint32_t request = globals::mp_diplomacy_request;
				rc::wr32(c.mem, request, 0x400);
				rc::wr32(c.mem, request + 4, u32(arg));
				rc::wr32(c.mem, request + 8, u32(message));
				rc::wr32(c.mem, request + 0xc, u32(self.other()));
				rc::wr32(c.mem, request + 0x10, none);
				return;
			}
			// The AI asks the player for an audience.
			construct_game_popup(c, depth, audience_popup);
			param(0, method_at(c, depth, civ3_player_civ_noun, player(c, other()).addr));
			param(1, method_at(c, depth, civ3_player_civ_formal_name, player(c, me()).addr));
			call_at(c, depth, civ3_text_param_int, {0, u32(me())});
			virtual_at(c, depth, audience_popup.addr, Popup::text_slot,
			           {globals::script_path, globals::str_confirm_diplomacy, none, 0, 0, 0});
			const auto refused = method_at(c, depth, civ3_popup_show, audience_popup.addr, {0, 0});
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
				method_at(c, depth, civ3_player_check_contact, player(c, me()).addr, {u32(p)});
			}
			const auto chosen = static_cast<int32_t>(method_at(c, depth, civ3_diplomacy_form_choose_player, f, {u32(me())}));
			self.other() = chosen;
			if (chosen == -1 || player(c, chosen).id() == 0) return;
		}
		if (!(multiplayer() && person(other())) &&
		    !static_cast<uint8_t>(method_at(c, depth, civ3_player_ai_would_meet_with, player(c, other()).addr, {u32(me())}))) {
			param(0, method_at(c, depth, civ3_player_civ_noun, player(c, other()).addr));
			method_at(c, depth, civ3_popup_form_set_text, popup_form,
			          {globals::script_path, globals::str_no_diplomacy, none, 0, multiplayer() ? 0x4000u : 0u, 0});
			method_at(c, depth, civ3_popup_show, popup_form, {0, 0});
			return;
		}
	}
	// The meeting.
	if (multiplayer() && person(other()) && no_audience) {
		method_at(c, depth, civ3_mp_send_audience, globals::mp_object, {u32(me()), u32(other())});
		return;
	}
	method_at(c, depth, civ3_player_make_contact, player(c, me()).addr, {u32(other()), 0});
	// The other's flag of a meeting with the player [guess], cleared.
	if (player(c, other()).contact()[u32(me())] & 2) {
		if (multiplayer())
			method_at(c, depth, civ3_mp_send_diplomacy, globals::mp_object, {u32(other()), u32(me()), 2, 1});
		else
			player(c, other()).contact()[u32(me())] = player(c, other()).contact()[u32(me())] & ~2u;
		if (message == -1 && !person(other())) {
			method_at(c, depth, civ3_player_hold_meeting, player(c, other()).addr, {u32(me()), 0});
			return;
		}
	}
	const uint32_t chat = f + DiplomacyForm::chat_at;
	if (!person(other()) || !multiplayer()) virtual_at(c, depth, chat, 8);
	if (multiplayer() && person(other()))
		direct_at<text_field_set_text>(c, depth, TextField(c, chat), gaddr<int8_t>(globals::str_none));
	if (multiplayer()) method_at(c, depth, civ3_mp_pump, globals::mp_object);
	const auto theirs_list = [&] {
		return TripleList{c.mem, f + DiplomacyForm::their_offers_at + u32(other()) * DiplomacyForm::offer_list_size};
	};
	const auto ours_list = [&] {
		return TripleList{c.mem, f + DiplomacyForm::our_offers_at + u32(other()) * DiplomacyForm::offer_list_size};
	};
	// The offers copied in (ours to their side's list, theirs to ours, as
	// the screen sees them from the other side): treaties first, the rest
	// after.
	const auto copy = [&](uint32_t from, auto to) {
		for (uint32_t o = rc::rd32(c.mem, from + 8); o; o = rc::rd32(c.mem, o + 0x10)) {
			const auto kind = static_cast<int32_t>(rc::rd32(c.mem, o + 4));
			const auto id = rc::rd32(c.mem, o + 8), amount = rc::rd32(c.mem, o + 0xc);
			const TripleList list = to();
			const uint32_t node = direct_at<crt::operator_new>(c, depth, 0x18u).addr;
			if (node) {
				rc::wr32(c.mem, node, globals::triple_node_vtable);
				rc::wr32(c.mem, node + 4, u32(kind));
				rc::wr32(c.mem, node + 8, id);
				rc::wr32(c.mem, node + 0xc, amount);
				rc::wr32(c.mem, node + 0x10, 0);
				rc::wr32(c.mem, node + 0x14, 0);
			}
			if (kind == 0 || kind == 1 || kind == 2) {
				if (const uint32_t head = list.head().get()) {
					rc::wr32(c.mem, head + 0x14, node);
					rc::wr32(c.mem, node + 0x10, list.head().get());
					list.head().set(node);
				} else {
					list.head().set(node);
					list.tail().set(node);
				}
			} else if (const uint32_t tail = list.tail().get()) {
				rc::wr32(c.mem, tail + 0x10, node);
				rc::wr32(c.mem, node + 0x14, list.tail().get());
				list.tail().set(node);
			} else {
				list.head().set(node);
				list.tail().set(node);
			}
			list.count() = list.count() + 1;
		}
	};
	const auto start_trade = [&] {
		self.their_proposal() = 0;
		direct_at<triple_list::clear>(c, depth, theirs_list());
		direct_at<triple_list::clear>(c, depth, ours_list());
		if (self.meeting()) method_at(c, depth, civ3_diplomacy_form_end_meeting, f);
		self.first_their_offer() = 0;
		self.first_our_offer() = 0;
	};
	if (person(other()) && multiplayer()) {
		self.mode() = 2;
		virtual_at(c, depth, chat, 4, {0});
		virtual_at(c, depth, chat, 0x124);
	} else if (person(other()) && the_game(c).is_offline_mp()) {
		start_trade();
		self.mode() = 2;
		if (our_offers) copy(our_offers, theirs_list);
		if (their_offers) copy(their_offers, ours_list);
	} else if ((our_offers && rc::rd32(c.mem, our_offers + 4)) || (their_offers && rc::rd32(c.mem, their_offers + 4))) {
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
	rc::wr32(c.mem, f + 0x2068, 1);
	rc::wr32(c.mem, f + 0x206c, none);
	if (person(other())) direct_at<leader_art_set_mood>(c, depth, leader, 0x32);
	for (const uint32_t at : {0xec4u, 0xec8u, 0xed4u, 0xeccu, 0xed0u}) rc::wr32(c.mem, f + at, 0);
	rc::wr32(c.mem, f + 0xeec, 1);
	for (uint32_t at = 0xefc; at <= 0xf02; ++at) rc::wr8(c.mem, f + at, 1);
	// Its words: at war, 0x21; without a message, a third the player is at
	// war with too and that is aggressive toward it, from one that rand
	// picks (0x1f with it), or 0x20.
	if (message == -1) {
		if (player(c, me()).at_war()[u32(other())]) {
			message = 0x21;
		} else {
			const int32_t start = (static_cast<int32_t>(call_at(c, depth, civ3_rand)) % 31) & 0xffff;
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
		rc::wr32(c.mem, f + 0xe9c, rc::rd32(c.mem, f + 0xe9c) + 1);
	} else if (message < 0x35) {
		rc::wr32(c.mem, f + 0xe9c, rc::rd32(c.mem, f + 0xe9c) + 1);
	}
	const uint32_t surface = f + Form::surface_at;
	method_at(c, depth, civ3_surface_set_font, surface, {call_at(c, depth, civ3_font_get, {0xe, 0, 0}), 0, 0, 0});
	method_at(c, depth, message < 0x35 ? civ3_diplomacy_form_print_ai_message : civ3_diplomacy_form_print_message, f,
	          {u32(message), u32(arg)});
	int32_t lines = 0;
	for (uint32_t text = globals::temp_str; text; ++lines)
		text = method_at(c, depth, civ3_surface_wrap_line, surface, {text, 0x1a8});
	rc::wr32(c.mem, f + 0x1390, u32(message));
	rc::wr32(c.mem, f + 0x1394, u32(arg));
	rc::wr32(c.mem, f + 0x1398, u32(lines));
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
				const uint32_t next = rc::rd32(c.mem, o + 0x10);
				virtual_at(c, depth, o, 0, {1});
				o = next;
			}
			list.head() = nullptr;
			list.tail() = nullptr;
			list.count() = 0;
		}
		if (self.meeting()) method_at(c, depth, civ3_diplomacy_form_end_meeting, f);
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
			method_at(c, depth, civ3_mp_send_relation, globals::mp_object, {u32(me()), u32(other()), 6, u32(n + 1)});
		} else {
			player(c, me()).relations()[u32(other())][6] = player(c, me()).relations()[u32(other())][6] + 1;
		}
	}
	method_at(c, depth, civ3_window_refresh, globals::main_gui);
	rc::wr8(c.mem, f + 0xea7, 1);
	call_at(c, depth, civ3_close_popups, {0});
	virtual_at(c, depth, f, 0x110, {0, entries::diplomacy_form_idle, 0});
}

void diplomacy_form_print_ai_message(rc::Cpu& c, DiplomacyForm self, int32_t message, int32_t arg) {
	// The name of the script's section, made where the original's frame
	// has it; the calls go below it.
	constexpr uint32_t depth = words_depth;
	const uint32_t section = c.esp - 0x100;
	rc::wr8(c.mem, section, 0);
	const uint32_t none = ~0u;
	const auto me = static_cast<int32_t>(rc::rd32(c.mem, globals::screen_player));
	const int32_t other = self.other();
	const auto param = [&](uint32_t index, uint32_t text) { call_at(c, depth, civ3_text_param_string, {index, text, none, none}); };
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
			const uint32_t text = spec[0] == 'L'   ? method_at(c, depth, civ3_player_leader_name, of)
			                      : spec[0] == 'F' ? method_at(c, depth, civ3_player_civ_formal_name, of)
			                      : spec[0] == 'A' ? method_at(c, depth, civ3_player_civ_adjective, of)
			                                       : method_at(c, depth, civ3_player_civ_noun, of);
			param(index, text);
		}
	};
	const auto say = [&](std::string_view spec) { words(0, spec, [](uint32_t) {}); };
	const auto name = [&](const char* text) { civ3::guest_copy(c, section, text, std::strlen(text) + 1); };
	// The offers of the other's list to the player (theirs) or the
	// player's to it, as a parameter.
	const uint32_t theirs = self.addr + DiplomacyForm::their_offers_at + u32(other) * DiplomacyForm::offer_list_size;
	const uint32_t ours = self.addr + DiplomacyForm::our_offers_at + u32(other) * DiplomacyForm::offer_list_size;
	const auto offers = [&](uint32_t index, uint32_t list, bool flag) {
		method_at(c, depth, civ3_diplomacy_form_param_offers, self.addr, {index, list, flag ? 1u : 0u});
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
			const auto unit = static_cast<int32_t>(method_at(c, depth, civ3_player_best_unit, player(c, other).addr));
			if (unit == -1) {
				rc::wr8(c.mem, globals::temp_str, 0);
				copy_str(c, globals::temp_str, method_at(c, depth, civ3_text_buffer_check_ptr, globals::text_buffer,
				                                         {rc::rd32(c.mem, rc::rd32(c.mem, globals::text_labels) + labels::troops)}));
				param(i, globals::temp_str);
			} else {
				param(i, Ptr<biq::UnitType>(c.mem, globals::scenario_unit_types)[u32(unit)].name().addr);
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
CIV3_THISCALL(diplomacy_form_construct, 0) {
	using civ3::gaddr;
	namespace entries = civ3::entries;
	namespace crt = civ3::crt;
	// A text field after the layout's last field, which nothing here names.
	constexpr uint32_t text_field_at = 0x2070;
	const civ3::DiplomacyForm f(c, c.ecx);
	civ3::call_method(c, civ3_form_construct, f.addr);
	for (const uint32_t offers : {f.their_offers()[0].addr, f.our_offers()[0].addr})
		civ3::direct<crt::eh_vector_constructor_iterator>(c, gaddr<void>(offers), sizeof(civ3::TripleListLayout), 32,
		                                                  entries::triple_list_construct, entries::triple_list_destruct);
	const civ3::TripleList choices = f.our_choices();
	choices.vtable() = civ3::globals::message_list_vtable;
	choices.head().set(0);
	choices.tail().set(0);
	choices.count() = 0;
	civ3::direct<civ3::ui::table_construct>(c, f.boxes());
	for (const civ3::Sprite s : {f.talk_art(), f.proposal_art(), f.trade_art(), f.up_arrow(), f.down_arrow(), f.person_art()})
		civ3::call_method(c, civ3_sprite_construct, s.addr);
	for (const uint32_t icons : {f.expanded_icons()[0].addr, f.icons()[0].addr})
		civ3::direct<crt::eh_vector_constructor_iterator>(c, gaddr<void>(icons), civ3::Sprite::size, 11,
		                                                  entries::sprite_construct, entries::sprite_destruct);
	civ3::call_method(c, civ3_sprite_construct, f.advice_box().addr);
	civ3::call_method(c, civ3_surface_construct, f.leader_surface().addr);
	civ3::direct<civ3::ui::leader_art_construct>(c, f.leader());
	civ3::call_method(c, civ3_text_field_construct, f.addr + text_field_at);
	const civ3::Form form(c, f.addr);
	form.window().vtable() = civ3::globals::diplomacy_form_vtable;
	form.surface().vtable() = civ3::globals::diplomacy_form_surface_vtable;
	f.categories().set(0);
	for (uint32_t k = 0; k < 11; ++k) f.items()[k].set(0);
	for (uint32_t k = 0; k < 9; ++k) rc::wr8(c.mem, f.paths().addr + k * 0x104, 0);
	civ3::call_method(c, civ3_diplomacy_form_reset, f.addr);
	return f.addr;
}

// The destructor: the vtables, the tradable items' lists freed, the edit
// field (0x2070, its destructor inlined: its own reset, its timer and its
// scroll bar's, which calls its buttons' destructors), the leader, the
// surface, the sprites, the boxes, the messages the player can say (each
// node deleted) and the lists of offers, and the form's.
CIV3_HAND_WRITTEN(text_field_destroy);
CIV3_HAND_WRITTEN(timer_destruct);
CIV3_HAND_WRITTEN(scroll_bar_reset);
CIV3_THISCALL(diplomacy_form_destruct, 0) {
	using civ3::gaddr;
	namespace crt = civ3::crt;
	constexpr uint32_t text_field_at = 0x2070, timer_at = 0x1974, bar_at = 0x574;
	const civ3::DiplomacyForm f(c, c.ecx);
	const civ3::Form form(c, f.addr);
	form.window().vtable() = civ3::globals::diplomacy_form_vtable;
	form.surface().vtable() = civ3::globals::diplomacy_form_surface_vtable;
	if (const uint32_t list = f.categories().get()) civ3::direct<crt::operator_delete>(c, gaddr<void>(list));
	for (uint32_t k = 0; k < 11; ++k)
		if (const uint32_t list = f.items()[k].get()) civ3::direct<crt::operator_delete>(c, gaddr<void>(list));
	const uint32_t field = f.addr + text_field_at;
	civ3::ui::set_form_vtables(c, field, civ3::globals::edit_field_vtable, civ3::globals::edit_field_surface_vtable);
	civ3::call_method(c, civ3_text_field_destroy, field);
	civ3::call_method(c, civ3_timer_destruct, field + timer_at);
	const civ3::ScrollBar bar(c, field + bar_at);
	civ3::ui::set_form_vtables(c, bar.addr, civ3::globals::scroll_bar_vtable, civ3::globals::scroll_bar_part_vtable);
	civ3::call_method(c, civ3_scroll_bar_reset, bar.addr);
	civ3::ui::destruct_button(c, bar.last().addr);
	civ3::ui::destruct_button(c, bar.first().addr);
	civ3::call_method(c, civ3_form_destruct, bar.addr);
	civ3::call_method(c, civ3_form_destruct, field);
	civ3::direct<civ3::ui::leader_art_destruct>(c, f.leader());
	civ3::call_method(c, civ3_surface_destruct, f.leader_surface().addr);
	civ3::ui::destruct_sprite(c, f.advice_box().addr);
	for (const uint32_t icons : {f.icons()[0].addr, f.expanded_icons()[0].addr})
		civ3::direct<crt::eh_vector_destructor_iterator>(c, gaddr<void>(icons), civ3::Sprite::size, 11,
		                                                 civ3::entries::sprite_destruct);
	for (const civ3::Sprite s : {f.person_art(), f.down_arrow(), f.up_arrow(), f.trade_art(), f.proposal_art(), f.talk_art()})
		civ3::ui::destruct_sprite(c, s.addr);
	civ3::direct<civ3::ui::table_destruct>(c, f.boxes());
	const civ3::TripleList choices = f.our_choices();
	choices.vtable() = civ3::globals::message_list_vtable;
	for (uint32_t node = choices.head().get(); node;) {
		const uint32_t next = civ3::TripleNode(c, node).next().get();
		civ3::call_virtual(c, node, 0, {1});
		node = next;
	}
	choices.head().set(0);
	choices.tail().set(0);
	choices.count() = 0;
	for (const uint32_t offers : {f.our_offers()[0].addr, f.their_offers()[0].addr})
		civ3::direct<crt::eh_vector_destructor_iterator>(c, gaddr<void>(offers), sizeof(civ3::TripleListLayout), 32,
		                                                 civ3::entries::triple_list_destruct);
	return civ3::call_method(c, civ3_form_destruct, f.addr);
}
