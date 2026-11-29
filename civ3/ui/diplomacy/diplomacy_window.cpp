// The diplomacy screen as a window: its opening and leaving, its poll and
// its keys (civ3/include/civ3/ui/diplomacy_window.h).

#include "civ3/ui/front_end.h"
#include "civ3/net/state.h"
#include "civ3/engine/state.h"
#include "civ3/ui/image_strings.h"
#include "civ3/engine/text.h"
#include "civ3/engine/window.h"
#include "civ3/engine/files.h"
#include "civ3/engine/audio.h"
#include "civ3/engine/drawing.h"
#include "civ3/game/audio.h"
#include "civ3/net/multiplayer.h"
#include "civ3/game/labels.h"
#include "civ3/ui/main_screen.h"
#include "civ3/guest/frame.h"
#include "civ3/text.h"
#include "civ3/net/session_messages.h"
#include "civ3/source_literals.h"
#include "civ3/ui/advisors.h"
#include "civ3/ui/popup.h"
#include "civ3/ui/source_literals.h"
#include "civ3/guest/override.h"

namespace {
namespace source_literals {

CIV3_STRING(str_pick_whom, "PICKWHOM");

} // namespace source_literals
} // namespace

#include "platform/timer.h"
#include "civ3/net/layer.h"
#include "civ3/net/poll.h"
#include "civ3/net/mp_queries.h"
#include "civ3/net/senders.h"
#include "civ3/ui/diplomacy_window.h"

#include <optional>
#include <cstring>

#include "civ3/crt/runtime.h"
#include "civ3/game/biq/civilization.h"
#include "civ3/game/game.h"
#include "civ3/net/mp_object.h"
#include "civ3/net/mp_player.h"
#include "civ3/game/paths.h"
#include "civ3/game/player.h"
#include "civ3/game/scenario.h"
#include "civ3/ui/context_menu.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/diplomacy_text.h"
#include "civ3/ui/leader_art.h"
#include "civ3/ui/game_popup.h"
#include "civ3/ui/state.h"
#include "civ3/ui/text_field.h"
#include "civ3/game/state.h"

namespace civ3::image_strings {
namespace {

CIV3_GLOBAL_INIT(diplomacy_music_names, diplomacy_music_names, gaddr<const char>[20], {
	str_diplomacy_music_names_0.ptr(),
	str_diplomacy_music_names_1.ptr(),
	str_diplomacy_music_names_2.ptr(),
	str_diplomacy_music_names_3.ptr(),
	str_diplomacy_music_names_4.ptr(),
	str_diplomacy_music_names_5.ptr(),
	str_diplomacy_music_names_6.ptr(),
	str_diplomacy_music_names_7.ptr(),
	str_diplomacy_music_names_8.ptr(),
	str_diplomacy_music_names_9.ptr(),
	str_diplomacy_music_names_10.ptr(),
	str_diplomacy_music_names_11.ptr(),
	str_diplomacy_music_names_11.ptr(),
	str_diplomacy_music_names_13.ptr(),
	str_diplomacy_music_names_14.ptr(),
	str_diplomacy_music_names_15.ptr(),
	str_diplomacy_music_names_16.ptr(),
	str_diplomacy_music_names_16.ptr(),
	str_diplomacy_music_names_18.ptr(),
	str_diplomacy_music_names_19.ptr()
});

} // namespace
} // namespace civ3::image_strings

namespace civ3::ui {

namespace {

// A list's offers deleted, and it emptied.
void empty(TripleList list) {
	for (TripleNode offer = *list.head(); offer;) {
		const TripleNode next = *offer.next();
		offer.delete_with(1);
		offer = next;
	}
	list.head() = nullptr;
	list.tail() = nullptr;
	list.count() = 0;
}

} // namespace

int32_t diplomacy_form_poll(DiplomacyForm self) {
	civ3::net::poll();
	const auto in_game = [&](int32_t p) { return (the_game().player_bits() & (1u << (player(p).id() & 31))) != 0; };
	if (civ3::net::is_multiplayer() && (!in_game(self.other()) || !in_game(civ3::screen_player().get()))) {
		diplomacy_form_close(self);
		return 1;
	}
	const auto now = [&] { return platform::timer::milliseconds(); };
	if (now() - self.fade_time() > 0x32 && self.advice_fades()) {
		const int32_t shade = self.advice_shade() + 0x33 > 0xff ? 0xff : self.advice_shade() + 0x33;
		self.advice_shade() = shade;
		if (shade == 0xff) {
			self.advice_fades() = 0;
			self.advice_shade() = 0;
			self.advice_stays() = 0;
			// The original reads the other party at the global form's.
			civ3::ui::advisor_say(the_advisor_words(), the_diplomacy_form().other().get());
			civ3::game::play_sound_effect(0x13);
			self.as<::civ3::Window>().paint();
			self.advice_time() = now();
		}
		self.drawn_advice() = 1;
	}
	if (now() - self.advice_time() > static_cast<uint32_t>(self.advice_stays()) * 10000 + 5000 && !self.advice_fades()) {
		self.advice_fades() = 1;
		self.fade_time() = now();
	}
	return 1;
}

void diplomacy_form_open(DiplomacyForm self, uint32_t how) {
	if (civ3::engine::window_shown(the_right_click_menu().menu().form().window())) window_dismiss(the_right_click_menu().menu().form().window());
	if (const SoundProxy music = *map_music()) music.as<civ3::SoundPlaylist>().fade(0, ~0u, 3000);
	self.book_cursor() = 0;
	if (self.other() > 0) {
		// The tune of the other's culture group: the early or the late one by
		// the player's era, of war or of peace.
		const SoundProxy tune = diplomacy_music();
		civ3::engine::sound_mixer_remove(the_sound_wave_manager(), tune);
		civ3::engine::sound_wave_unload(tune);
		const Player me = player(civ3::screen_player().get());
		const bool late = me.era() >= 2, war = me.at_war()[self.other()] != 0;
		const int32_t group =
		    civ3::the_scenario().civilizations()[player(self.other()).race()].culture_group();
		const auto names = image_strings::diplomacy_music_names();
		const uint32_t theme = (late ? 2u : 0u) + (war ? 0u : 1u);
		const gaddr<const char> name = names[5 * theme + static_cast<uint32_t>(group)].get();
		const gaddr<char> path = paths::scenario_resolve(the_scenario(), gaddr<const char>(name), true);
		civ3::engine::sound_wave_open(tune, path, 0x102);
		if (const SoundProxy inner = *tune.inner()) {
			if (civ3::engine::library_sound(inner).is_loaded()) civ3::engine::sound_mixer_add(the_sound_wave_manager(), 0, tune);
		}
		civ3::engine::sound_fade_parameters(tune, ~0u, 0, 1500);
		civ3::engine::sound_play(tune);
	}
	window_open(self.as<Window>(), how);
}

void diplomacy_form_leave(DiplomacyForm self, uint8_t keep_art) {
	self.open() = 0;
	self.as<::civ3::Window>().end_modal();
	window_close(self.as<Window>());
	if (const SoundProxy music = *map_music()) music.as<civ3::SoundPlaylist>().fade(~0u, 0, 2000);
	civ3::engine::sound_fade_out(diplomacy_music(), 2000);
	if (!keep_art) leader_art_close(self.leader());
	if (!civ3::net::is_multiplayer()) return;
	// A network game's screen stays as it is for the next audience: the
	// table cleared, the meeting's deals ended, and its lists made anew.
	civ3::the_mp_object().in_audience() = 0;
	the_mp_object().we_have_not_accepted() = 1;
	the_mp_object().they_have_not_accepted() = 1;
	self.their_proposal() = 0;
	empty(self.their_offers()[self.other()]);
	empty(self.our_offers()[self.other()]);
	if (self.meeting()) diplomacy_form_end_meeting(self);
	self.first_their_offer() = 0;
	self.first_our_offer() = 0;
	diplomacy_form_assemble_tradable_items(self);
	diplomacy_form_reset_our_message_choices(self);
}

bool diplomacy_form_confirm_war(DiplomacyForm, int32_t other) {
	// The popup, where the original's frame has it; the calls go below it.
	civ3::storage_t<GamePopup> popup_storage{};
	const GamePopup popup = civ3::local_view<GamePopup>(popup_storage);
	construct_game_popup(popup);
	const auto ask = [&](gaddr<const char> key) {
		popup.as<::civ3::Popup>().set_script_text(civ3::script_path().ptr(), key, static_cast<int32_t>(~0u), 0, 0, 0);
		return civ3::ui::popup_show(popup.as<civ3::Popup>(), 0, 0);
	};
	// An alliance [guess: the treaties' bit 4] with the other forbids it.
	if (player(civ3::screen_player().get()).treaties()[other] & 4) {
		ask(::civ3::source_literals::str_cant_confirm_war.ptr());
		destroy_game_popup(popup);
		return false;
	}
	const bool confirmed = ask(::civ3::source_literals::str_confirm_war.ptr()) != 1;
	game_popup_destruct(popup);
	return confirmed;
}

int32_t diplomacy_form_choose_player(DiplomacyForm, int32_t me) {
	// The popup, where the original's frame has it; the calls go below it.
	civ3::storage_t<GamePopup> popup_storage{};
	const GamePopup popup = civ3::local_view<GamePopup>(popup_storage);
	construct_game_popup(popup);
	popup_player_list() = 6;
	civ3::ui::popup_form_set_text(popup.as<civ3::Popup>(), civ3::script_path().ptr(), ::source_literals::str_pick_whom.ptr(), -1, nullptr, 0x40, nullptr);
	const auto append = [&](gaddr<const char> text) { civ3::temp_str().append(cstr::view(chars(text))); };
	bool any = false;
	// Each other player in the game whom it has met: the civilization's
	// formal name, then at war or at peace with it.
	for (int32_t p = 1; p < 32; ++p) {
		if (p == me) continue;
		const Player other = player(p);
		if (!(the_game().player_bits() & (1u << (static_cast<uint32_t>(other.id()) & 31)))) continue;
		if (!(player(me).contact()[p] & Player::has_contact)) continue;
		civ3::temp_str()[0] = 0;
		append(civ3::players::civ_formal_name(other));
		const bool war = player(me).at_war()[p] != 0;
		append(::civ3::source_literals::str_space.ptr());
		append(::civ3::source_literals::str_open_paren.ptr());
		append(civ3::engine::text_buffer_check_ptr(civ3::the_text_buffer(), text_labels()[(war ? labels::at_war : labels::at_peace) / sizeof(uint32_t)].get()));
		append(::civ3::source_literals::str_close_paren.ptr());
		civ3::ui::popup_add_choice(popup.popup().choices(), civ3::temp_str().ptr(), p);
		any = true;
	}
	if (!any) {
		game_popup_destruct(popup);
		return -1;
	}
	const auto chosen = civ3::ui::popup_show(popup.as<civ3::Popup>(), 0, 0);
	popup_player_list() = 0;
	game_popup_destruct(popup);
	return chosen;
}

void diplomacy_form_send_chat(DiplomacyForm self) {
	// The text's copy and the message, where the original's frame has them;
	// the calls go below both.

	// The field takes 0x104 characters, so the original's copies run past
	// both into the rest of its frame: the copy's NUL a byte past its 0x104,
	// the message's text up to five bytes past its end. Both have room for
	// that here.
	civ3::FixedString<0x105> copy{};
	struct {
		civ3::storage_t<net::ChatMessage> message;
		char spill[5];
	} message_storage{};
	const net::ChatMessage message = civ3::local_view<net::ChatMessage>(message_storage.message);
	const TextField chat = self.chat();
	const std::string_view typed = cstr::view(chars(chat.text().get().as<char>()));
	if (typed == std::string_view(::civ3::source_literals::str_none.get())) return;
	copy.assign(typed);
	text_field_set_text(chat, ::civ3::source_literals::str_none.ptr().as<int8_t>());
	// To the player's own slot, then to the other's.
	for (const bool own : {true, false}) {
		const int32_t me = civ3::screen_player().get();
		net::message_make(message.head(), net::ChatMessage::kind, sizeof(net::ChatMessageLayout), 0u, int32_t{net::to_all});
		cstr::copy(message.text().data(), copy.view());
		message.player() = me;
		const uint32_t slot =
		    net::slot_of_player(the_mp_object(), own ? civ3::screen_player().get() : self.other());
		civ3::net::message_send(static_cast<int32_t>(slot), message.head(), 8u);
	}
}

int32_t diplomacy_form_key(DiplomacyForm self, int32_t character, int32_t key) {
	// Its calls go where the original's do, under its two saved registers:
	// the popup that asks leaves its frame there, and what the close runs
	// after it copies unset bytes of its locals into memory.
	const auto in_network_game = [&] { return static_cast<uint8_t>(civ3::net::is_multiplayer()) != 0; };
	const auto close = [&] { diplomacy_form_close(self); };
	const auto chat = [&] { diplomacy_form_send_chat(self); };
	if (key == 0x1b || key == 0xd) {
		const int32_t other = self.other();
		const auto send = [&](uint32_t expression) {
			net::send_expression(the_mp_object(), civ3::screen_player().get(), other, expression);
			return 1;
		};
		if ((the_game().human_players() & (1u << (player(other).id() & 31))) && !the_game().is_offline_mp()) {
			// With a person of a network game: an expression of the player's
			// (happy, angry, neutral) [guess], Escape ends the audience for
			// both, Return sends the chat's line.
			if (character == 'h' || character == 'H') return send(0);
			if (character == 'a' || character == 'A') return send(2);
			if (character == 'n') return send(1);
			if (key == 0x1b) {
				if (in_network_game()) net::send_end_audience(the_mp_object(), other, 1);
				else close();
				return 1;
			}
			if (in_network_game()) {
				chat();
				return 1;
			}
		} else if (!(self.meeting() || self.outcome() == 5) || diplomacy_form_confirm_war(self, other)) {
			// Leaving a meeting, or with war declared, asks first.
			close();
		}
	}
	if (character == 0x60 && in_network_game()) chat();
	return 1;
}

void diplomacy_form_route_key(DiplomacyForm self, int32_t key, uint32_t down) {
	// Tab is the voice chat's key: held, the player talks to the other.
	if (key == 9) {
		if (down) {
			const uint32_t id = mp_player::record(self.other()).id();
			net::voice_transmit_to(id);
			civ3::engine::window_route_key(self.as<civ3::Window>(), 9, down);
			return;
		}
		civ3::net::voice_transmit_stop();
	}
	civ3::engine::window_route_key(self.as<civ3::Window>(), static_cast<uint32_t>(key), down);
}

DiplomacyForm diplomacy_form_delete(DiplomacyForm self, uint32_t flags) {
	diplomacy_form_destruct(self);
	if (flags & 1) crt::operator_delete(self.ptr());
	return self;
}

DiplomacyForm diplomacy_form_surface_delete(Surface surface, uint32_t flags) {
	return diplomacy_form_delete(DiplomacyForm::from_surface(surface), flags);
}

TripleNode message_node_delete(TripleNode self, uint32_t flags) {
	self.vtable() = CIV3_VTABLE(message_node_vtable);
	if (flags & 1) crt::operator_delete(self.ptr());
	return self;
}

TripleList message_list_delete(TripleList self, uint32_t flags) {
	self.vtable() = CIV3_VTABLE(message_list_vtable);
	empty(self);
	if (flags & 1) crt::operator_delete(self.ptr());
	return self;
}

void diplomacy_form_reset(DiplomacyForm self) {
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
		empty(self.their_offers()[p]);
		empty(self.our_offers()[p]);
	}
	empty(self.our_choices());
	self.their_message() = -1;
	self.their_message_arg() = 0;
	self.their_message_lines() = 0;
	// The categories' names, each tradable on both sides; each list's items
	// on neither and offered by none, as many as its kind has.
	const auto items = [&](Ptr<TradableItem> list, std::optional<Field<int32_t>> count_field, int32_t count, uint8_t tradable) {
		if (!list) return;
		for (int32_t j = 0; j < (count_field ? count_field->get() : count); ++j) {
			const TradableItem item = list[j];
			item.ours() = tradable;
			item.ours_tradable() = tradable;
			item.theirs() = tradable;
			item.theirs_tradable() = tradable;
			item.offered() = 0;
		}
	};
	items(self.categories(), std::nullopt, DiplomacyForm::category_count, 1);
	constexpr int32_t counts[DiplomacyForm::category_count] = {3, 32, 32, 2, 32, 0, 0, 2, 0, 0x200, 0x2000};
	for (uint32_t k = 0; k < DiplomacyForm::category_count; ++k) {
		const Scenario scenario = the_scenario();
		std::optional<Field<int32_t>> count_field;
		if (k == DiplomacyForm::strategic_resources || k == DiplomacyForm::luxuries)
			count_field.emplace(scenario.resource_count());
		else if (k == DiplomacyForm::technologies)
			count_field.emplace(scenario.tech_count());
		items(self.items()[k], count_field, counts[k], 0);
	}
	self.book_cursor() = 0;
}

void diplomacy_form_end_meeting(DiplomacyForm self) {
	self.meeting() = 0;
	if (civ3::net::is_multiplayer()) {
		net::send_end_deals(the_mp_object(), civ3::screen_player().get(), self.other());
		return;
	}
	players::end_deal_item(player(civ3::screen_player().get()), self.other(), 0, 0, 0);
	players::end_deal_item(player(self.other()), civ3::screen_player().get(), 0, 0, 0);
}

void message_list_append(TripleList self, int32_t message, int32_t arg, int32_t lines) {
	const TripleNode n{crt::operator_new(sizeof(TripleNode::Layout)).as<TripleNode>()};
	if (n) {
		n.vtable() = CIV3_VTABLE(message_node_vtable);
		n.next() = nullptr;
		n.prev() = nullptr;
		n.item()[0] = message;
		n.item()[1] = arg;
		n.item()[2] = lines;
	}
	if (const TripleNode tail{self.tail().get()}) {
		tail.next() = n;
		n.prev() = TripleNode{self.tail().get()};
		self.tail() = n;
	} else {
		self.head() = n;
		self.tail() = n;
	}
	self.count() += 1;
}

int32_t diplomacy_form_show_drawn(DiplomacyForm self) {
	if (civ3::engine::window_shown(self.as<civ3::Window>())) {
		self.leader_time() = leader_art_draw(self.leader(), self.leader_time().get(), self.leader_surface());
		civ3::engine::surface_copy_at(self.leader_surface(), self.form().surface(), 0x19b, 0x3b);
	}
	civ3::engine::pump_messages_idle();
	const auto show = [&](int32_t x, int32_t y, int32_t width, int32_t height) {
		civ3::engine::form_redraw(self.as<civ3::Window>(), x, y, width, height, 0);
	};
	// A list's room, less the chat's lines in a network game with a person.
	const auto list_room = [&] {
		const bool chat = civ3::net::is_multiplayer() && diplomacy_screen::with_person(self);
		return chat ? static_cast<int32_t>(0x193 - static_cast<uint32_t>(radio_button_sprites()[0].height()) * 4) : 0x182;
	};
	if (self.drawn()) {
		self.as<::civ3::Window>().present();
	} else {
		if (self.drawn_choices()) {
			const int32_t trading = self.mode() == 2 || self.mode() == 3 ? 0x8a : 0;
			const auto line = [&] { return static_cast<int32_t>(civ3::engine::surface_line_height(self.form().surface())); };
			const int32_t first = line();
			const int32_t rows = 3 * first + line();
			show(0x130, 0x15e, 0x1a8, 3 * rows + trading);
		}
		if (self.drawn_theirs()) show(0x2c, 0xe4, 0xc5, list_room());
		if (self.drawn_ours()) show(0x319, 0xe4, 0xc5, list_room());
		if (self.drawn_table()) show(0x13c, 0x1cc, 0x192, 0x50);
		if (self.drawn_advice()) show(0x32f, 0x6c, 0xc1, 0x5c);
		if (self.drawn_expressions()) {
			const int32_t radio = radio_button_sprites()[0].height();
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

int32_t diplomacy_form_idle() { return diplomacy_form_show_drawn(the_diplomacy_form()); }

} // namespace civ3::ui

namespace civ3::net {

// DirectPlay Voice is never up in the remaster (civ3/include/civ3/net/layer.h).
uint32_t voice_transmit_to(uint32_t) { return hr::voice_not_initialized; }

} // namespace civ3::net

