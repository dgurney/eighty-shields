// The diplomacy screen as a window: its opening and leaving, its poll and
// its keys (civ3/include/civ3/ui/diplomacy_window.h).

#include "platform/timer.h"
#include "platform/sync.h"
#include "civ3/net/poll.h"
#include "civ3/ui/diplomacy_window.h"

#include <cstring>

#include "civ3/crt/runtime.h"
#include "civ3/engine/audio.h"
#include "civ3/game/biq/civilization.h"
#include "civ3/game/game.h"
#include "civ3/net/mp_player.h"
#include "civ3/game/paths.h"
#include "civ3/game/player.h"
#include "civ3/game/scenario.h"
#include "civ3/override.h"
#include "civ3/ui/context_menu.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/diplomacy_text.h"
#include "civ3/ui/leader_art.h"
#include "civ3/ui/game_popup.h"
#include "civ3/ui/text_field.h"

CIV3_HAND_WRITTEN(is_multiplayer);
CIV3_HAND_WRITTEN(advisor_say);
CIV3_HAND_WRITTEN(play_sound_effect);
CIV3_HAND_WRITTEN(window_shown);
CIV3_HAND_WRITTEN(sound_mixer_remove);
CIV3_HAND_WRITTEN(sound_wave_unload);
CIV3_HAND_WRITTEN(sound_wave_open);
CIV3_HAND_WRITTEN(sound_mixer_add);
CIV3_HAND_WRITTEN(sound_fade_parameters);
CIV3_HAND_WRITTEN(sound_play);
CIV3_HAND_WRITTEN(sound_fade_out);
CIV3_RECOMPILED(mp_send_end_deals);
CIV3_RECOMPILED(mp_send_end_audience);
CIV3_RECOMPILED(mp_send_expression);
CIV3_RECOMPILED(mp_slot_of_player);
CIV3_RECOMPILED(mp_message_make);
CIV3_RECOMPILED(mp_message_send);
CIV3_HAND_WRITTEN(window_route_key);
CIV3_RECOMPILED(voice_transmit_stop);
CIV3_HAND_WRITTEN(diplomacy_form_destruct);
CIV3_HAND_WRITTEN(popup_show);
CIV3_HAND_WRITTEN(popup_form_set_text);
CIV3_HAND_WRITTEN(popup_add_choice);
CIV3_HAND_WRITTEN(player_civ_formal_name);
CIV3_HAND_WRITTEN(text_buffer_check_ptr);
CIV3_HAND_WRITTEN(surface_copy_at);
CIV3_HAND_WRITTEN(pump_messages_idle);
CIV3_HAND_WRITTEN(form_redraw);
CIV3_HAND_WRITTEN(surface_line_height);

namespace civ3::ui {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

int32_t screen_player(rc::Cpu& c) { return static_cast<int32_t>(rc::rd32(c.mem, globals::screen_player)); }

bool multiplayer(rc::Cpu& c) { return static_cast<uint8_t>(call(c, civ3_is_multiplayer)) != 0; }

// A list's offers deleted, and it emptied.
void empty(rc::Cpu& c, TripleList list) {
	for (uint32_t offer = list.head().get(); offer;) {
		const uint32_t next = TripleNode(c, offer).next().get();
		call_virtual(c, offer, 0, {1});
		offer = next;
	}
	list.head() = nullptr;
	list.tail() = nullptr;
	list.count() = 0;
}

// The sound objects' slot that fades their volume [guess: from, to, over
// so many ms].
constexpr uint32_t sound_fade_slot = 0x34;
// A network game's object's fields [guess: of its exchange with the other
// party] that the end of an audience resets.
constexpr uint32_t mp_unknown_423 = 0x423, mp_unknown_21a0 = 0x21a0, mp_unknown_21a4 = 0x21a4;

} // namespace

int32_t diplomacy_form_poll(rc::Cpu& c, DiplomacyForm self) {
	civ3::direct<civ3::net::poll>(c);
	const auto in_game = [&](int32_t p) { return (the_game(c).player_bits() & (1u << (player(c, p).id() & 31))) != 0; };
	if (multiplayer(c) && (!in_game(self.other()) || !in_game(screen_player(c)))) {
		direct<diplomacy_form_close>(c, self);
		return 1;
	}
	const auto now = [&] { return platform::timer::milliseconds(c); };
	if (now() - self.fade_time() > 0x32 && self.advice_fades()) {
		const int32_t shade = self.advice_shade() + 0x33 > 0xff ? 0xff : self.advice_shade() + 0x33;
		self.advice_shade() = shade;
		if (shade == 0xff) {
			self.advice_fades() = 0;
			self.advice_shade() = 0;
			self.advice_stays() = 0;
			// The original reads the other party at the global form's.
			call_method(c, civ3_advisor_say, globals::advisor_words, {rc::rd32(c.mem, globals::diplomacy_form_other)});
			call(c, civ3_play_sound_effect, {0x13});
			call_virtual(c, self.addr, Window::paint);
			self.advice_time() = now();
		}
		self.drawn_advice() = 1;
	}
	if (now() - self.advice_time() > u32(self.advice_stays()) * 10000 + 5000 && !self.advice_fades()) {
		self.advice_fades() = 1;
		self.fade_time() = now();
	}
	return 1;
}

void diplomacy_form_open(rc::Cpu& c, DiplomacyForm self, uint32_t how) {
	if (call_method(c, civ3_window_shown, globals::right_click_menu)) direct<window_dismiss>(c, Window(c, globals::right_click_menu));
	if (const uint32_t music = rc::rd32(c.mem, globals::map_music)) call_virtual(c, music, sound_fade_slot, {0, ~0u, 3000});
	self.book_cursor() = 0;
	if (self.other() > 0) {
		// The tune of the other's culture group: the early or the late one by
		// the player's era, of war or of peace.
		const SoundProxy tune(c, globals::diplomacy_music);
		call_method(c, civ3_sound_mixer_remove, globals::sound_wave_manager, {tune.addr});
		call_method(c, civ3_sound_wave_unload, tune.addr);
		const Player me = player(c, screen_player(c));
		const bool late = me.era() >= 2, war = me.at_war()[u32(self.other())] != 0;
		const int32_t group =
		    Ptr<biq::Civilization>(c.mem, globals::scenario_civilizations)[u32(player(c, self.other()).race())].culture_group();
		const uint32_t names = globals::diplomacy_music_names + 0x14 * ((late ? 2u : 0u) + (war ? 0u : 1u));
		const uint32_t path = direct<paths::scenario_resolve>(c, Scenario(c, globals::scenario),
		                                                      gaddr<const char>(rc::rd32(c.mem, names + 4 * u32(group))), true)
		                          .addr;
		call_method(c, civ3_sound_wave_open, tune.addr, {path, 0x102});
		if (const uint32_t inner = tune.inner()) {
			if (call_virtual(c, inner, 0x60)) call_method(c, civ3_sound_mixer_add, globals::sound_wave_manager, {0, tune.addr});
		}
		call_method(c, civ3_sound_fade_parameters, tune.addr, {~0u, 0, 1500});
		call_method(c, civ3_sound_play, tune.addr);
	}
	direct<window_open>(c, Window(c, self.addr), how);
}

void diplomacy_form_leave(rc::Cpu& c, DiplomacyForm self, uint8_t keep_art) {
	self.open() = 0;
	call_virtual(c, self.addr, Window::end_modal);
	direct<window_close>(c, Window(c, self.addr));
	if (const uint32_t music = rc::rd32(c.mem, globals::map_music)) call_virtual(c, music, sound_fade_slot, {~0u, 0, 2000});
	call_method(c, civ3_sound_fade_out, globals::diplomacy_music, {2000});
	if (!keep_art) direct<leader_art_close>(c, self.leader());
	if (!multiplayer(c)) return;
	// A network game's screen stays as it is for the next audience: the
	// table cleared, the meeting's deals ended, and its lists made anew.
	rc::wr8(c.mem, globals::mp_object + mp_unknown_423, 0);
	rc::wr32(c.mem, globals::mp_object + mp_unknown_21a0, 1);
	rc::wr32(c.mem, globals::mp_object + mp_unknown_21a4, 1);
	self.their_proposal() = 0;
	empty(c, self.their_offers()[u32(self.other())]);
	empty(c, self.our_offers()[u32(self.other())]);
	if (self.meeting()) diplomacy_form_end_meeting(c, self);
	self.first_their_offer() = 0;
	self.first_our_offer() = 0;
	direct<diplomacy_form_assemble_tradable_items>(c, self);
	direct<diplomacy_form_reset_our_message_choices>(c, self);
}

bool diplomacy_form_confirm_war(rc::Cpu& c, DiplomacyForm, int32_t other) {
	// The popup, where the original's frame has it; the calls go below it.
	constexpr uint32_t depth = 0x26c0;
	const GamePopup popup(c, c.esp - depth);
	construct_game_popup(c, depth, popup);
	const auto ask = [&](uint32_t key) {
		virtual_at(c, depth, popup.addr, Popup::text_slot, {globals::script_path, key, ~0u, 0, 0, 0});
		return static_cast<int32_t>(method_at(c, depth, civ3_popup_show, popup.addr, {0, 0}));
	};
	// An alliance [guess: the treaties' bit 4] with the other forbids it.
	if (player(c, screen_player(c)).treaties()[u32(other)] & 4) {
		ask(globals::str_cant_confirm_war);
		destroy_game_popup(c, depth, popup);
		return false;
	}
	const bool confirmed = ask(globals::str_confirm_war) != 1;
	destruct_game_popup<GamePopupInlines{Inline::once, Inline::once}>(c, depth, popup);
	return confirmed;
}

int32_t diplomacy_form_choose_player(rc::Cpu& c, DiplomacyForm, int32_t me) {
	// The popup, where the original's frame has it; the calls go below it.
	constexpr uint32_t depth = 0x26c0;
	const GamePopup popup(c, c.esp - depth);
	construct_game_popup(c, depth, popup);
	rc::wr32(c.mem, globals::popup_player_list, 6);
	method_at(c, depth, civ3_popup_form_set_text, popup.addr, {globals::script_path, globals::str_pick_whom, ~0u, 0, 0x40, 0});
	const auto append = [&](uint32_t text) { copy_str(c, globals::temp_str + u32(std::strlen(ptr(c, globals::temp_str))), text); };
	bool any = false;
	// Each other player in the game whom it has met: the civilization's
	// formal name, then at war or at peace with it.
	for (int32_t p = 1; p < 32; ++p) {
		if (p == me) continue;
		const Player other = player(c, p);
		if (!(the_game(c).player_bits() & (1u << (u32(other.id()) & 31)))) continue;
		if (!(player(c, me).contact()[u32(p)] & Player::has_contact)) continue;
		rc::wr8(c.mem, globals::temp_str, 0);
		append(method_at(c, depth, civ3_player_civ_formal_name, other.addr));
		const bool war = player(c, me).at_war()[u32(p)] != 0;
		append(globals::str_space);
		append(globals::str_open_paren);
		append(method_at(c, depth, civ3_text_buffer_check_ptr, globals::text_buffer,
		                 {rc::rd32(c.mem, rc::rd32(c.mem, globals::text_labels) + (war ? labels::at_war : labels::at_peace))}));
		append(globals::str_close_paren);
		method_at(c, depth, civ3_popup_add_choice, popup.addr + Popup::choices_at, {globals::temp_str, u32(p)});
		any = true;
	}
	if (!any) {
		destruct_game_popup<GamePopupInlines{Inline::once}>(c, depth, popup);
		return -1;
	}
	const auto chosen = static_cast<int32_t>(method_at(c, depth, civ3_popup_show, popup.addr, {0, 0}));
	rc::wr32(c.mem, globals::popup_player_list, 0);
	destruct_game_popup<GamePopupInlines{Inline::once, Inline::once, Inline::once, Inline::once, Inline::once}>(c, depth, popup);
	return chosen;
}

void diplomacy_form_send_chat(rc::Cpu& c, DiplomacyForm self) {
	// The text's copy and the message, where the original's frame has them;
	// the calls go below both.
	constexpr uint32_t depth = 0x260;
	const uint32_t copy = c.esp - 0x104, message = c.esp - 0x238;
	const TextField chat(c, self.addr + DiplomacyForm::chat_at);
	if (!std::strcmp(ptr(c, chat.text().get()), ptr(c, globals::str_none))) return;
	copy_str(c, copy, chat.text().get());
	direct_at<text_field_set_text>(c, depth, chat, gaddr<int8_t>(globals::str_none));
	// To the player's own slot, then to the other's.
	for (const bool own : {true, false}) {
		const int32_t me = screen_player(c);
		method_at(c, depth, civ3_mp_message_make, message, {0x1f, 0x134, 0, 0});
		copy_str(c, message + 0x34, copy);
		rc::wr32(c.mem, message + 0x30, u32(me));
		const uint32_t slot =
		    method_at(c, depth, civ3_mp_slot_of_player, globals::mp_object, {u32(own ? screen_player(c) : self.other())});
		call_at(c, depth, civ3_mp_message_send, {slot, message, 8});
	}
}

int32_t diplomacy_form_key(rc::Cpu& c, DiplomacyForm self, int32_t character, int32_t key) {
	// Its calls go where the original's do, under its two saved registers:
	// the popup that asks leaves its frame there, and what the close runs
	// after it copies unset bytes of its locals into memory.
	constexpr uint32_t depth = 8;
	const auto in_network_game = [&] { return static_cast<uint8_t>(call_at(c, depth, civ3_is_multiplayer)) != 0; };
	const auto close = [&] { direct_at<diplomacy_form_close>(c, depth, self); };
	const auto chat = [&] { direct_at<diplomacy_form_send_chat>(c, depth, self); };
	if (key == 0x1b || key == 0xd) {
		const int32_t other = self.other();
		const auto send = [&](uint32_t expression) {
			method_at(c, depth, civ3_mp_send_expression, globals::mp_object, {u32(screen_player(c)), u32(other), expression});
			return 1;
		};
		if ((the_game(c).human_players() & (1u << (player(c, other).id() & 31))) && !the_game(c).is_offline_mp()) {
			// With a person of a network game: an expression of the player's
			// (happy, angry, neutral) [guess], Escape ends the audience for
			// both, Return sends the chat's line.
			if (character == 'h' || character == 'H') return send(0);
			if (character == 'a' || character == 'A') return send(2);
			if (character == 'n') return send(1);
			if (key == 0x1b) {
				if (in_network_game()) method_at(c, depth, civ3_mp_send_end_audience, globals::mp_object, {u32(other), 1});
				else close();
				return 1;
			}
			if (in_network_game()) {
				chat();
				return 1;
			}
		} else if (!(self.meeting() || self.outcome() == 5) || direct_at<diplomacy_form_confirm_war>(c, depth, self, other)) {
			// Leaving a meeting, or with war declared, asks first.
			close();
		}
	}
	if (character == 0x60 && in_network_game()) chat();
	return 1;
}

void diplomacy_form_route_key(rc::Cpu& c, DiplomacyForm self, int32_t key, uint32_t down) {
	// Tab is the voice chat's key: held, the player talks to the other.
	if (key == 9) {
		if (down) {
			const uint32_t id =
			    rc::rd32(c.mem, globals::mp_player_records + u32(self.other()) * mp_player::size - mp_player::id_before);
			direct<net::voice_transmit_to>(c, id);
			call_method(c, civ3_window_route_key, self.addr, {9, down});
			return;
		}
		call(c, civ3_voice_transmit_stop);
	}
	call_method(c, civ3_window_route_key, self.addr, {u32(key), down});
}

DiplomacyForm diplomacy_form_delete(rc::Cpu& c, DiplomacyForm self, uint32_t flags) {
	call_method(c, civ3_diplomacy_form_destruct, self.addr);
	if (flags & 1) direct<crt::operator_delete>(c, gaddr<void>(self.addr));
	return self;
}

DiplomacyForm diplomacy_form_surface_delete(rc::Cpu& c, uint32_t surface, uint32_t flags) {
	return direct<diplomacy_form_delete>(c, DiplomacyForm(c, surface - Form::surface_at), flags);
}

TripleNode message_node_delete(rc::Cpu& c, TripleNode self, uint32_t flags) {
	self.vtable() = globals::message_node_vtable;
	if (flags & 1) direct<crt::operator_delete>(c, gaddr<void>(self.addr));
	return self;
}

TripleList message_list_delete(rc::Cpu& c, TripleList self, uint32_t flags) {
	self.vtable() = globals::message_list_vtable;
	empty(c, self);
	if (flags & 1) direct<crt::operator_delete>(c, gaddr<void>(self.addr));
	return self;
}

void diplomacy_form_reset(rc::Cpu& c, DiplomacyForm self) {
	self.mode() = 1;
	self.trade_state() = 1;
	self.other() = -1;
	self.messages_said() = 0;
	self.drawn() = 0;
	self.drawn_choices() = 0;
	self.drawn_theirs() = 0;
	self.drawn_ours() = 0;
	self.drawn_table() = 0;
	self.drawn_advice() = 0;
	self.drawn_expressions() = 0;
	self.open() = 0;
	self.meeting() = 0;
	self.outcome() = 0;
	self.hovered_choice() = -1;
	self.hovered_ours() = -1;
	self.hovered_theirs() = -1;
	self.hovered_their_offer() = -1;
	self.hovered_our_offer() = -1;
	self.first_ours() = 0;
	self.first_theirs() = 0;
	self.first_their_offer() = 0;
	self.first_our_offer() = 0;
	self.first_deal() = 0;
	self.fade_time() = 0;
	self.advice_shade() = 0;
	self.advice_time() = 0;
	self.advice_fades() = 0;
	self.their_proposal() = 0;
	self.leader_time() = 0;
	self.advice_stays() = 0;
	for (uint32_t k = 0; k < 7; ++k) self.can_say()[k] = 0;
	for (uint32_t k = 0; k < DiplomacyForm::category_count; ++k) {
		self.expanded()[k] = 0;
		self.our_open()[k] = 0;
		self.their_open()[k] = 0;
		self.our_counts()[k] = 0;
		self.their_counts()[k] = 0;
	}
	for (uint32_t p = 0; p < 32; ++p) {
		empty(c, self.their_offers()[p]);
		empty(c, self.our_offers()[p]);
	}
	empty(c, self.our_choices());
	self.their_message() = -1;
	self.their_message_arg() = 0;
	self.their_message_lines() = 0;
	// The categories' names, each tradable on both sides; each list's items
	// on neither and offered by none, as many as its kind has.
	const auto items = [&](uint32_t list, uint32_t count_global, int32_t count, uint8_t tradable) {
		if (!list) return;
		for (int32_t j = 0; j < (count_global ? Field<int32_t>(c.mem, count_global).get() : count); ++j) {
			const TradableItem item(c, list + u32(j) * uint32_t{sizeof(TradableItemLayout)});
			item.ours() = tradable;
			item.ours_tradable() = tradable;
			item.theirs() = tradable;
			item.theirs_tradable() = tradable;
			item.offered() = 0;
		}
	};
	items(self.categories().get(), 0, DiplomacyForm::category_count, 1);
	constexpr int32_t counts[DiplomacyForm::category_count] = {3, 32, 32, 2, 32, 0, 0, 2, 0, 0x200, 0x2000};
	for (uint32_t k = 0; k < DiplomacyForm::category_count; ++k) {
		const uint32_t global = k == DiplomacyForm::strategic_resources || k == DiplomacyForm::luxuries ? globals::scenario_good_count
		                        : k == DiplomacyForm::technologies                                         ? globals::scenario_tech_count
		                                                                                                 : 0;
		items(self.items()[k].get(), global, counts[k], 0);
	}
	self.book_cursor() = 0;
}

void diplomacy_form_end_meeting(rc::Cpu& c, DiplomacyForm self) {
	self.meeting() = 0;
	if (multiplayer(c)) {
		call_method(c, civ3_mp_send_end_deals, globals::mp_object, {u32(screen_player(c)), u32(self.other())});
		return;
	}
	direct<players::end_deal_item>(c, player(c, screen_player(c)), self.other(), 0, 0, 0);
	direct<players::end_deal_item>(c, player(c, self.other()), screen_player(c), 0, 0, 0);
}

void message_list_append(rc::Cpu& c, TripleList self, int32_t message, int32_t arg, int32_t lines) {
	const TripleNode n{c.mem, direct<crt::operator_new>(c, sizeof(TripleNode::Layout)).addr};
	if (n) {
		n.vtable() = globals::message_node_vtable;
		n.next() = nullptr;
		n.prev() = nullptr;
		n.item()[0] = message;
		n.item()[1] = arg;
		n.item()[2] = lines;
	}
	if (const TripleNode tail{c.mem, self.tail().get()}) {
		tail.next() = n;
		n.prev() = TripleNode{c.mem, self.tail().get()};
		self.tail() = n;
	} else {
		self.head() = n;
		self.tail() = n;
	}
	self.count() += 1;
}

int32_t diplomacy_form_show_drawn(rc::Cpu& c, DiplomacyForm self) {
	if (call_method(c, civ3_window_shown, self.addr)) {
		self.leader_time() = direct<leader_art_draw>(c, self.leader(), self.leader_time().get(), self.leader_surface().addr);
		call_method(c, civ3_surface_copy_at, self.leader_surface().addr, {self.addr + Form::surface_at, 0x19b, 0x3b});
	}
	call(c, civ3_pump_messages_idle);
	const auto show = [&](int32_t x, int32_t y, int32_t width, int32_t height) {
		call_method(c, civ3_form_redraw, self.addr, {u32(x), u32(y), u32(width), u32(height), 0});
	};
	// A list's room, less the chat's lines in a network game with a person.
	const auto list_room = [&] {
		const bool chat = multiplayer(c) && diplomacy_screen::with_person(c, self);
		return chat ? static_cast<int32_t>(0x193 - u32(Sprite(c, globals::radio_button_sprites).height()) * 4) : 0x182;
	};
	if (self.drawn()) {
		call_virtual(c, self.addr, Window::present);
	} else {
		if (self.drawn_choices()) {
			const int32_t trading = self.mode() == 2 || self.mode() == 3 ? 0x8a : 0;
			const auto line = [&] { return static_cast<int32_t>(call_method(c, civ3_surface_line_height, self.addr + Form::surface_at)); };
			const int32_t first = line();
			const int32_t rows = 3 * first + line();
			show(0x130, 0x15e, 0x1a8, 3 * rows + trading);
		}
		if (self.drawn_theirs()) show(0x2c, 0xe4, 0xc5, list_room());
		if (self.drawn_ours()) show(0x319, 0xe4, 0xc5, list_room());
		if (self.drawn_table()) show(0x13c, 0x1cc, 0x192, 0x50);
		if (self.drawn_advice()) show(0x32f, 0x6c, 0xc1, 0x5c);
		if (self.drawn_expressions()) {
			const int32_t radio = Sprite(c, globals::radio_button_sprites).height();
			show(0x31c, 0x280 - 3 * radio, 0xc5, 3 * radio + 6);
		}
		show(0x19b, 0x3b, 0xc8, 0xf0);
	}
	self.drawn() = 0;
	self.drawn_choices() = 0;
	self.drawn_theirs() = 0;
	self.drawn_ours() = 0;
	self.drawn_table() = 0;
	self.drawn_advice() = 0;
	self.drawn_expressions() = 0;
	return 1;
}

int32_t diplomacy_form_idle(rc::Cpu& c) { return diplomacy_form_show_drawn(c, DiplomacyForm(c, globals::diplomacy_form)); }

} // namespace civ3::ui

namespace civ3::net {

uint32_t voice_transmit_to(rc::Cpu& c, uint32_t id) {
	// The id's slot, whose address the client takes; thiscall's caller owns
	// it, as the original's.
	const uint32_t id_at = c.esp + 4;
	if (!rc::rd8(c.mem, globals::voice_ready)) return dverr_not_initialized;
	if (!id || id == rc::rd32(c.mem, globals::mp_local_id)) return dverr_invalid_target;
	platform::sync::enter(c, globals::mp_peers_lock);
	bool known = false;
	for (uint32_t k = 0; k < 8 && !known; ++k) known = rc::rd32(c.mem, globals::mp_peer_ids + 4 * k) == id;
	platform::sync::leave(c, globals::mp_peers_lock);
	if (!known) return dverr_invalid_target;
	const uint32_t client = rc::rd32(c.mem, globals::voice_client);
	const uint32_t result = call_indirect(c, rc::rd32(c.mem, rc::rd32(c.mem, client) + voice_set_transmit_targets), {client, id_at, 1, 0});
	return static_cast<int32_t>(result) < 0 ? result : 0;
}

} // namespace civ3::net

CIV3_ADAPTER(diplomacy_form_poll, civ3::ui::diplomacy_form_poll);
CIV3_ADAPTER(diplomacy_form_open, civ3::ui::diplomacy_form_open);
CIV3_ADAPTER(diplomacy_form_leave, civ3::ui::diplomacy_form_leave);
CIV3_ADAPTER(diplomacy_form_confirm_war, civ3::ui::diplomacy_form_confirm_war);
CIV3_ADAPTER(diplomacy_form_choose_player, civ3::ui::diplomacy_form_choose_player);
CIV3_ADAPTER(diplomacy_form_send_chat, civ3::ui::diplomacy_form_send_chat);
CIV3_ADAPTER(diplomacy_form_key, civ3::ui::diplomacy_form_key);
CIV3_ADAPTER(diplomacy_form_route_key, civ3::ui::diplomacy_form_route_key);
CIV3_ADAPTER(diplomacy_form_delete, civ3::ui::diplomacy_form_delete);
CIV3_ADAPTER(diplomacy_form_surface_delete, civ3::ui::diplomacy_form_surface_delete);
CIV3_ADAPTER(message_node_delete, civ3::ui::message_node_delete);
CIV3_ADAPTER(message_list_delete, civ3::ui::message_list_delete);
CIV3_ADAPTER(message_list_append, civ3::ui::message_list_append);
CIV3_ADAPTER(diplomacy_form_end_meeting, civ3::ui::diplomacy_form_end_meeting);
CIV3_ADAPTER(diplomacy_form_reset, civ3::ui::diplomacy_form_reset);
CIV3_ADAPTER(diplomacy_form_show_drawn, civ3::ui::diplomacy_form_show_drawn);
CIV3_ADAPTER(diplomacy_form_idle, civ3::ui::diplomacy_form_idle);
CIV3_ADAPTER(voice_transmit_to, civ3::net::voice_transmit_to);
