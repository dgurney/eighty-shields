// The diplomacy screen as a window: its opening and leaving, its poll and
// its keys (civ3/include/civ3/ui/diplomacy_window.h).

#include "civ3/ui/front_end.h"
#include "civ3/ui/image_strings.h"
#include "civ3/engine/native/text_alignment.h"
#include "civ3/engine/native/window_redraw.h"
#include "civ3/engine/native/window_routing.h"
#include "civ3/engine/files.h"
#include "civ3/engine/native/audio.h"
#include "civ3/engine/native/audio_helpers.h"
#include "civ3/engine/native/surface_drawing.h"
#include "civ3/engine/native/text_fields.h"
#include "civ3/game/audio.h"
#include "civ3/engine/native/message_pump.h"
#include "civ3/net/multiplayer.h"
#include "civ3/game/labels.h"
#include "civ3/ui/main_screen.h"
#include "civ3/guest/frame.h"
#include "civ3/guest/bytes.h"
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
#include "platform/sync.h"
#include "civ3/net/poll.h"
#include "civ3/net/mp_queries.h"
#include "civ3/net/senders.h"
#include "civ3/ui/diplomacy_window.h"

#include <optional>
#include <cstring>

#include "civ3/crt/runtime.h"
#include "civ3/engine/audio.h"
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
CIV3_HAND_WRITTEN(window_route_key);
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

int32_t screen_player(rc::Cpu& c) { return civ3::the_main_screen(c).screen_player().get(); }

bool multiplayer(rc::Cpu& c) { return static_cast<uint8_t>(civ3::direct<civ3::net::is_multiplayer>(c)) != 0; }

// A list's offers deleted, and it emptied.
void empty(rc::Cpu& c, TripleList list) {
	for (uint32_t offer = list.head().get(); offer;) {
		const uint32_t next = TripleNode(c, offer).next().get();
		TripleNode(c, offer).delete_with(c, 1);
		offer = next;
	}
	list.head() = nullptr;
	list.tail() = nullptr;
	list.count() = 0;
}

CIV3_GLOBAL(player_popup_kind, popup_player_list, uint32_t);
CIV3_GLOBAL(diplomacy_music, diplomacy_music, SoundProxy);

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
			civ3::direct<civ3::ui::advisor_say>(c, civ3::the_advisor_words(c),
				the_diplomacy_form(c).other().get());
			civ3::direct<civ3::game::play_sound_effect>(c, 0x13);
			::civ3::Window(c, self.addr).paint(c);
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
	if (civ3::direct<civ3::engine::window_shown>(c, civ3::the_right_click_menu(c).form().window())) direct<window_dismiss>(c, civ3::the_right_click_menu(c).form().window());
	if (const SoundProxy music = *map_music(c)) music.set_fade_parameters(c, 0, ~0u, 3000);
	self.book_cursor() = 0;
	if (self.other() > 0) {
		// The tune of the other's culture group: the early or the late one by
		// the player's era, of war or of peace.
		const SoundProxy tune = diplomacy_music(c);
		civ3::direct<civ3::engine::sound_mixer_remove>(c, the_sound_wave_manager(c).addr,
			civ3::SoundProxy(c, tune.addr));
		civ3::direct<civ3::engine::sound_wave_unload>(c, tune.addr);
		const Player me = player(c, screen_player(c));
		const bool late = me.era() >= 2, war = me.at_war()[u32(self.other())] != 0;
		const int32_t group =
		    civ3::the_scenario(c).civilizations()[u32(player(c, self.other()).race())].culture_group();
		const auto names = image_strings::diplomacy_music_names(c);
		const uint32_t theme = (late ? 2u : 0u) + (war ? 0u : 1u);
		const uint32_t name = names[5 * theme + u32(group)].get();
		const uint32_t path = direct<paths::scenario_resolve>(c, the_scenario(c), gaddr<const char>(name), true).addr;
		civ3::direct<civ3::engine::sound_wave_open>(c, tune.addr, path, 0x102);
		if (const uint32_t inner = tune.inner()) {
			if (SoundProxy(c, inner).is_loaded(c)) civ3::direct<civ3::engine::sound_mixer_add>(c,
				the_sound_wave_manager(c).addr, 0, civ3::SoundProxy(c, tune.addr));
		}
		civ3::direct<civ3::engine::sound_fade_parameters>(c, tune.addr, ~0u, 0, 1500);
		civ3::direct<civ3::engine::sound_play>(c, civ3::SoundProxy(c, tune.addr));
	}
	direct<window_open>(c, Window(c, self.addr), how);
}

void diplomacy_form_leave(rc::Cpu& c, DiplomacyForm self, uint8_t keep_art) {
	self.open() = 0;
	::civ3::Window(c, self.addr).end_modal(c);
	direct<window_close>(c, Window(c, self.addr));
	if (const SoundProxy music = *map_music(c)) music.set_fade_parameters(c, ~0u, 0, 2000);
	civ3::direct<civ3::engine::sound_fade_out>(c, diplomacy_music(c).addr, 2000);
	if (!keep_art) direct<leader_art_close>(c, self.leader());
	if (!multiplayer(c)) return;
	// A network game's screen stays as it is for the next audience: the
	// table cleared, the meeting's deals ended, and its lists made anew.
	civ3::the_mp_object(c).in_audience() = 0;
	the_mp_object(c).we_have_not_accepted() = 1;
	the_mp_object(c).they_have_not_accepted() = 1;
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
	const GamePopup popup = Frame(c).local<GamePopup>(depth);
	construct_game_popup(c, depth, popup);
	const auto ask = [&](uint32_t key) {
		::civ3::Popup(c, popup.addr).set_script_text_at(c, depth, civ3::script_path(c).addr, key, static_cast<int32_t>(~0u), 0, 0, 0);
		return civ3::direct_at<civ3::ui::popup_show>(c, depth, civ3::Popup(c, popup.addr), 0,
			0);
	};
	// An alliance [guess: the treaties' bit 4] with the other forbids it.
	if (player(c, screen_player(c)).treaties()[u32(other)] & 4) {
		ask(::civ3::source_literals::str_cant_confirm_war.ptr().addr);
		destroy_game_popup(c, depth, popup);
		return false;
	}
	const bool confirmed = ask(::civ3::source_literals::str_confirm_war.ptr().addr) != 1;
	destruct_game_popup<GamePopupInlines{Inline::once, Inline::once}>(c, depth, popup);
	return confirmed;
}

int32_t diplomacy_form_choose_player(rc::Cpu& c, DiplomacyForm, int32_t me) {
	// The popup, where the original's frame has it; the calls go below it.
	constexpr uint32_t depth = 0x26c0;
	const GamePopup popup = Frame(c).local<GamePopup>(depth);
	construct_game_popup(c, depth, popup);
	player_popup_kind(c) = 6;
	civ3::direct_at<civ3::ui::popup_form_set_text>(c, depth, civ3::Popup(c, popup.addr), civ3::script_path(c).addr,
		::source_literals::str_pick_whom.ptr().addr, -1, 0, 0x40, 0);
	const auto append = [&](uint32_t text) { Bytes(c, civ3::temp_str(c).addr).strcat(Bytes(c, text)); };
	bool any = false;
	// Each other player in the game whom it has met: the civilization's
	// formal name, then at war or at peace with it.
	for (int32_t p = 1; p < 32; ++p) {
		if (p == me) continue;
		const Player other = player(c, p);
		if (!(the_game(c).player_bits() & (1u << (u32(other.id()) & 31)))) continue;
		if (!(player(c, me).contact()[u32(p)] & Player::has_contact)) continue;
		civ3::temp_str(c).bytes()[0] = 0;
		append(civ3::direct_at<civ3::players::civ_formal_name>(c, depth, civ3::Player(c, other.addr)).addr);
		const bool war = player(c, me).at_war()[u32(p)] != 0;
		append(::civ3::source_literals::str_space.ptr().addr);
		append(::civ3::source_literals::str_open_paren.ptr().addr);
		append(civ3::direct_at<civ3::engine::text_buffer_check_ptr>(c, depth,
			civ3::StringPool(c, civ3::the_text_buffer(c).addr),
			text_labels(c)[(war ? labels::at_war : labels::at_peace) / sizeof(uint32_t)].get()).addr);
		append(::civ3::source_literals::str_close_paren.ptr().addr);
		civ3::direct_at<civ3::ui::popup_add_choice>(c, depth, popup.popup().choices(), civ3::temp_str(c).addr, p);
		any = true;
	}
	if (!any) {
		destruct_game_popup<GamePopupInlines{Inline::once}>(c, depth, popup);
		return -1;
	}
	const auto chosen = civ3::direct_at<civ3::ui::popup_show>(c, depth,
		civ3::Popup(c, popup.addr), 0, 0);
	player_popup_kind(c) = 0;
	destruct_game_popup<GamePopupInlines{Inline::once, Inline::once, Inline::once, Inline::once, Inline::once}>(c, depth, popup);
	return chosen;
}

void diplomacy_form_send_chat(rc::Cpu& c, DiplomacyForm self) {
	// The text's copy and the message, where the original's frame has them;
	// the calls go below both.
	constexpr uint32_t depth = 0x260;
	const Frame frame(c);
	const Text<0x104> copy = frame.local<char[0x104]>(0x104);
	const net::ChatMessage message = frame.local<net::ChatMessage>(0x238);
	const TextField chat = self.chat();
	if (Bytes(c, chat.text().get()).str() == Bytes(c, ::civ3::source_literals::str_none.ptr().addr).str()) return;
	Bytes(c, copy.addr).strcpy(Bytes(chat.text()));
	direct_at<text_field_set_text>(c, depth, chat, gaddr<int8_t>(::civ3::source_literals::str_none.ptr().addr));
	// To the player's own slot, then to the other's.
	for (const bool own : {true, false}) {
		const int32_t me = screen_player(c);
		direct_at<net::message_make>(c, depth, message.head(), net::ChatMessage::kind, sizeof(net::ChatMessageLayout), 0u, int32_t{net::to_all});
		Bytes(c, message.text().addr).strcpy(Bytes(c, copy.addr));
		message.player() = me;
		const uint32_t slot =
		    direct_at<net::slot_of_player>(c, depth, the_mp_object(c), own ? screen_player(c) : self.other());
		direct_at<civ3::net::message_send>(c, depth, static_cast<int32_t>(slot), message.head(), 8u);
	}
}

int32_t diplomacy_form_key(rc::Cpu& c, DiplomacyForm self, int32_t character, int32_t key) {
	// Its calls go where the original's do, under its two saved registers:
	// the popup that asks leaves its frame there, and what the close runs
	// after it copies unset bytes of its locals into memory.
	constexpr uint32_t depth = 8;
	const auto in_network_game = [&] { return static_cast<uint8_t>(civ3::direct_at<civ3::net::is_multiplayer>(c,
		depth)) != 0; };
	const auto close = [&] { direct_at<diplomacy_form_close>(c, depth, self); };
	const auto chat = [&] { direct_at<diplomacy_form_send_chat>(c, depth, self); };
	if (key == 0x1b || key == 0xd) {
		const int32_t other = self.other();
		const auto send = [&](uint32_t expression) {
			direct_at<net::send_expression>(c, depth, the_mp_object(c), screen_player(c), other, expression);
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
				if (in_network_game()) direct_at<net::send_end_audience>(c, depth, the_mp_object(c), other, 1);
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
			const uint32_t id = mp_player::record(c, self.other()).id();
			direct<net::voice_transmit_to>(c, id);
			civ3::direct<civ3::engine::window_route_key>(c, civ3::Window(c, self.addr), 9, down);
			return;
		}
		direct<civ3::net::voice_transmit_stop>(c);
	}
	civ3::direct<civ3::engine::window_route_key>(c, civ3::Window(c, self.addr), u32(key), down);
}

DiplomacyForm diplomacy_form_delete(rc::Cpu& c, DiplomacyForm self, uint32_t flags) {
	direct<diplomacy_form_destruct>(c, self);
	if (flags & 1) direct<crt::operator_delete>(c, gaddr<void>(self.addr));
	return self;
}

DiplomacyForm diplomacy_form_surface_delete(rc::Cpu& c, uint32_t surface, uint32_t flags) {
	return direct<diplomacy_form_delete>(c, DiplomacyForm::from_surface(Surface(c, surface)), flags);
}

TripleNode message_node_delete(rc::Cpu& c, TripleNode self, uint32_t flags) {
	self.vtable() = CIV3_VTABLE(message_node_vtable);
	if (flags & 1) direct<crt::operator_delete>(c, gaddr<void>(self.addr));
	return self;
}

TripleList message_list_delete(rc::Cpu& c, TripleList self, uint32_t flags) {
	self.vtable() = CIV3_VTABLE(message_list_vtable);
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
		const Scenario scenario = the_scenario(c);
		std::optional<Field<int32_t>> count_field;
		if (k == DiplomacyForm::strategic_resources || k == DiplomacyForm::luxuries)
			count_field.emplace(scenario.resource_count());
		else if (k == DiplomacyForm::technologies)
			count_field.emplace(scenario.tech_count());
		items(self.items()[k], count_field, counts[k], 0);
	}
	self.book_cursor() = 0;
}

void diplomacy_form_end_meeting(rc::Cpu& c, DiplomacyForm self) {
	self.meeting() = 0;
	if (multiplayer(c)) {
		direct<net::send_end_deals>(c, the_mp_object(c), screen_player(c), self.other());
		return;
	}
	direct<players::end_deal_item>(c, player(c, screen_player(c)), self.other(), 0, 0, 0);
	direct<players::end_deal_item>(c, player(c, self.other()), screen_player(c), 0, 0, 0);
}

void message_list_append(rc::Cpu& c, TripleList self, int32_t message, int32_t arg, int32_t lines) {
	const TripleNode n{c, direct<crt::operator_new>(c, sizeof(TripleNode::Layout)).addr};
	if (n) {
		n.vtable() = CIV3_VTABLE(message_node_vtable);
		n.next() = nullptr;
		n.prev() = nullptr;
		n.item()[0] = message;
		n.item()[1] = arg;
		n.item()[2] = lines;
	}
	if (const TripleNode tail{c, self.tail().get()}) {
		tail.next() = n;
		n.prev() = TripleNode{c, self.tail().get()};
		self.tail() = n;
	} else {
		self.head() = n;
		self.tail() = n;
	}
	self.count() += 1;
}

int32_t diplomacy_form_show_drawn(rc::Cpu& c, DiplomacyForm self) {
	if (civ3::direct<civ3::engine::window_shown>(c, civ3::Window(c, self.addr))) {
		self.leader_time() = direct<leader_art_draw>(c, self.leader(), self.leader_time().get(), self.leader_surface().addr);
		civ3::direct<civ3::engine::surface_copy_at>(c, civ3::Surface(c, self.leader_surface().addr),
			self.form().surface(), 0x19b, 0x3b);
	}
	civ3::direct<civ3::engine::pump_messages_idle>(c);
	const auto show = [&](int32_t x, int32_t y, int32_t width, int32_t height) {
		civ3::direct<civ3::engine::form_redraw>(c, civ3::Window(c, self.addr), x, y, width, height, 0);
	};
	// A list's room, less the chat's lines in a network game with a person.
	const auto list_room = [&] {
		const bool chat = multiplayer(c) && diplomacy_screen::with_person(c, self);
		return chat ? static_cast<int32_t>(0x193 - u32(radio_button_sprites(c)[0].height()) * 4) : 0x182;
	};
	if (self.drawn()) {
		::civ3::Window(c, self.addr).present(c);
	} else {
		if (self.drawn_choices()) {
			const int32_t trading = self.mode() == 2 || self.mode() == 3 ? 0x8a : 0;
			const auto line = [&] { return static_cast<int32_t>(civ3::direct<civ3::engine::surface_line_height>(c,
				self.form().surface())); };
			const int32_t first = line();
			const int32_t rows = 3 * first + line();
			show(0x130, 0x15e, 0x1a8, 3 * rows + trading);
		}
		if (self.drawn_theirs()) show(0x2c, 0xe4, 0xc5, list_room());
		if (self.drawn_ours()) show(0x319, 0xe4, 0xc5, list_room());
		if (self.drawn_table()) show(0x13c, 0x1cc, 0x192, 0x50);
		if (self.drawn_advice()) show(0x32f, 0x6c, 0xc1, 0x5c);
		if (self.drawn_expressions()) {
			const int32_t radio = radio_button_sprites(c)[0].height();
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

int32_t diplomacy_form_idle(rc::Cpu& c) { return diplomacy_form_show_drawn(c, the_diplomacy_form(c)); }

} // namespace civ3::ui

namespace civ3::net {

// DirectPlay Voice is never up in the remaster (civ3/include/civ3/net/layer.h).
uint32_t voice_transmit_to(rc::Cpu&, uint32_t) { return hr::voice_not_initialized; }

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
