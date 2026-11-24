// The setup screen's input (civ3/include/civ3/ui/mp_setup_screen.h): the
// mouse's hovers, the wheel, the scroll bars, the rules' check boxes and
// the keys.

#include "civ3/ui/mp_setup_screen.h"

#include <cstring>

#include "platform/timer.h"
#include "civ3/crt/runtime.h"
#include "civ3/crt/strings.h"
#include "civ3/game/biq/game_rules.h"
#include "civ3/game/biq/leader.h"
#include "civ3/game/game.h"
#include "civ3/game/player.h"
#include "civ3/net/setup_messages.h"
#include "civ3/ui/game_popup.h"
#include "civ3/ui/main_screen.h"
#include "civ3/ui/popup.h"
#include "civ3/net/mp_object.h"
#include "civ3/guest/override.h"

CIV3_HAND_WRITTEN(feedback_on);
CIV3_HAND_WRITTEN(feedback_play);
CIV3_HAND_WRITTEN(play_sound_effect);
CIV3_HAND_WRITTEN(is_multiplayer_host);
CIV3_HAND_WRITTEN(mp_layer_local_id);
CIV3_HAND_WRITTEN(mp_session_player_left);
CIV3_HAND_WRITTEN(mp_session_send_chat);
CIV3_HAND_WRITTEN(mp_send_player);
CIV3_HAND_WRITTEN(mp_session_add_line);
CIV3_HAND_WRITTEN(mp_setup_start_game);
CIV3_HAND_WRITTEN(mp_send_game_setup);
CIV3_HAND_WRITTEN(mp_message_send);
CIV3_HAND_WRITTEN(color_from_rgb);
CIV3_HAND_WRITTEN(mp_local_player_slot);
CIV3_HAND_WRITTEN(picker_close);
CIV3_HAND_WRITTEN(picker_select);
CIV3_HAND_WRITTEN(window_shown);
CIV3_HAND_WRITTEN(text_buffer_check_ptr);
CIV3_HAND_WRITTEN(get_popup_form);
CIV3_HAND_WRITTEN(popup_form_set_text);
CIV3_HAND_WRITTEN(text_field_init);
CIV3_HAND_WRITTEN(text_param_int);

namespace civ3::ui {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

bool inside(const UiRect& r, int32_t x, int32_t y) {
	return x >= r.left() && x <= r.right() && y <= r.bottom() && y >= r.top();
}

// The hover's sound, where the interface's sounds are on.
void hover_sound(rc::Cpu& c) {
	if (call(c, civ3_feedback_on)) call(c, civ3_feedback_play, {globals::str_mouseoverleft});
}

bool offline(const rc::Cpu& c) {
	const int32_t type = mp_setup::the_mp_setup(c).game_type();
	return type == 3 || type == 4;
}

// The local machine's record (1 to 8), as mp_local_player_slot finds it,
// inlined: the screen player where the network object does not match
// machines by their ids, else the record of this machine's id, or 0.
int32_t local_slot(rc::Cpu& c, uint32_t depth = 0) {
	if (!the_mp_object(c).unknown_1c()) return Field<int32_t>(c.mem, globals::screen_player);
	for (int32_t k = 1; k <= static_cast<int32_t>(mp_player::machines); ++k)
		if (mp_player::record(c, k).id() == call_at(c, depth, civ3_mp_layer_local_id)) return k;
	return 0;
}

bool human_leader(const rc::Cpu& c) {
	return Field<int32_t>(c.mem, globals::scenario_leader_count) > 0 &&
	       Field<int32_t>(c.mem, globals::scenario_human_leader) > -1;
}

// The most players: the map's, at most the civilizations less random.
int32_t player_limit(const rc::Cpu& c) {
	const int32_t civs = Field<int32_t>(c.mem, globals::scenario_civilization_count) - 1;
	const int32_t map = Field<int32_t>(c.mem, globals::map_civ_count);
	return map < civs ? map : civs;
}

} // namespace

void mp_session_mouse_move(rc::Cpu& c, MpSession self, int32_t x, int32_t y) {
	bool changed = false;
	const int32_t old_rule = self.unknown_73f44();
	// A hover's flag set as the mouse comes over its spot (with the sound),
	// and cleared as it leaves.
	const auto hover = [&](Field<uint8_t> flag, bool over, bool sound) {
		if (over) {
			if (flag) return;
			if (sound) hover_sound(c);
			flag = 1;
		} else {
			if (!flag) return;
			flag = 0;
		}
		changed = true;
	};
	if (!offline(c)) hover(self.unknown_62100(), inside(self.own_row(), x, y), true);
	hover(self.unknown_62102(), inside(self.unknown_rects()[0], x, y) && !self.unknown_ccc(), true);
	const UiRect number(c.mem, self.unknown_rects()[4].addr + 0x10 * u32(local_slot(c)));
	hover(self.unknown_62103(), inside(number, x, y), false);
	if (static_cast<uint8_t>(call(c, civ3_is_multiplayer_host))) {
		const UiRect rules = self.unknown_rects()[2];
		if (!inside(rules, x, y)) self.unknown_73f44() = -1;
		if (inside(rules, x, y)) direct<mp_session_rules_hit>(c, self, x, y, 1);
		else hover(self.unknown_62101(), inside(self.unknown_rects()[1], x, y), true);
		if (self.unknown_73f44() != old_rule) changed = true;
		// The AI's and the people's numbers.
		bool hit = false;
		for (int32_t k = 0; k < 9; ++k) {
			const int32_t kind = mp_player::record(c, k + 1).kind();
			const UiRect spot(c.mem, self.number_spots()[0].addr + 0x10 * u32(k));
			if ((kind != mp_player::ai && kind != mp_player::person) || !inside(spot, x, y)) continue;
			if (self.unknown_73f50() != k) {
				self.unknown_73f50() = k;
				changed = true;
			}
			hit = true;
		}
		if (!hit && self.unknown_73f50() != -1) {
			self.unknown_73f50() = -1;
			changed = true;
		}
	}
	// The game's name, whose change redraws the screen at once.
	const bool over_name = inside(self.unknown_rects()[4], x, y);
	if (over_name != (self.unknown_6210f() != 0)) {
		self.unknown_6210f() = over_name ? 1 : 0;
		self.redraw() = 1;
		return;
	}
	if (changed) self.redraw() = 1;
}

void mp_session_rules_hit(rc::Cpu& c, MpSession self, int32_t x, int32_t y, int32_t hovering) {
	const int32_t old_rule = self.unknown_73f44();
	const int32_t scroll = self.rules_scroll();
	const biq::GameSetup setup(c, globals::game_setup);
	const mp_setup::MpSetup game = mp_setup::the_mp_setup(c);
	for (int32_t k = 0; k < 18; ++k) {
		const uint32_t rule = rc::rd32(c.mem, globals::mp_setup_rules + 4 * u32(k));
		const int32_t row = k % 9 - scroll;
		bool editable = (setup.default_victory_conditions() != 0 && (rule & 0x1001f)) ||
		                (setup.use_default_rules() != 0 && (rule & 0x6ffe0)) || game.game_kind() == 3;
		if (editable && rule == 0x20000) editable = false;
		if (the_mp_session(c).unknown_ccc()) editable = false;
		if (row < 0 || row >= 5 || !editable) continue;
		const int32_t top = 0x1d0 + 23 * (row % 5), bottom = top + 0x14;
		const int32_t left = k < 9 ? 0x17e : 0x2a0, right = left + 0xfc;
		if (x < left || x > right || y > bottom || y < top) continue;
		if (static_cast<uint8_t>(hovering)) {
			if (k == old_rule) return;
			hover_sound(c);
			self.unknown_73f44() = k;
			self.redraw() = 1;
			return;
		}
		// The rule turned on or off.
		Field<uint32_t> rules = game.rules();
		rules = (rules & rule) ? rules & ~rule : rules | rule;
		self.hosting() = 1;
		call(c, civ3_play_sound_effect, {0xd});
		self.redraw() = 1;
		return;
	}
	// None hit: the game's mode is the mode picker's, or the victory's that
	// the rules set (9 for several). With none set and no victory rule, the
	// original's mode is the flag's whole argument (kept).
	const int32_t choice = game.game_kind();
	if (choice != 0) {
		game.game_rules() = choice;
	} else {
		const uint32_t rules = game.rules();
		const bool victories = (rules & 0x1001f) != 0;
		int32_t mode = hovering, count = 0;
		for (uint32_t bit = 0; bit < 5; ++bit) {
			if (rules & (0x400u << bit)) {
				mode = 4 + static_cast<int32_t>(bit);
				++count;
			}
		}
		if (victories) game.game_rules() = count == 0 ? 0 : count == 1 ? mode : 9;
		else game.game_rules() = count == 1 ? mode : 9;
	}
	if (self.unknown_73f44() != old_rule) {
		if (self.unknown_73f44() != -1) hover_sound(c);
		self.redraw() = 1;
	}
}

uint32_t mp_session_mouse_leave(rc::Cpu&, MpSession self, int32_t, int32_t) {
	self.redraw() = 1;
	self.unknown_73f44() = -1;
	self.unknown_73f50() = -1;
	self.unknown_62100() = 0;
	self.unknown_62102() = 0;
	self.unknown_62103() = 0;
	self.unknown_62101() = 0;
	self.unknown_6210f() = 0;
	return 0xffffff00u;
}

void mp_session_scrolled(rc::Cpu& c, MpSession self, int32_t bar, int32_t position) {
	if (bar == 0) {
		self.messages_scroll() = position;
		direct<scroll_bar_set_position>(c, self.messages_bar(), position);
	} else if (bar == 1) {
		self.rules_scroll() = position;
		direct<scroll_bar_set_position>(c, self.rules_bar(), position);
	}
	self.redraw() = 1;
}

void mp_session_wheel(rc::Cpu& c, MpSession self, int32_t delta, int32_t x, int32_t y) {
	const auto scroll = [&](int32_t bar, int32_t position) {
		call_virtual(c, self.addr, MpSession::scrolled_slot, {u32(bar), u32(position)});
	};
	if (inside(self.unknown_rects()[2], x, y)) {
		const int32_t at = self.rules_bar().position();
		if (delta < 0) {
			if (at < 3) scroll(1, at + 1);
		} else if (at > 0) {
			scroll(1, at - 1);
		}
	} else if (inside(self.unknown_rects()[3], x, y)) {
		const int32_t at = self.messages_bar().position();
		if (delta > 0) {
			if (at > 0) scroll(0, at - 1);
		} else if (at < (self.last_message() - self.first_message() + 0x100) % 256) {
			scroll(0, at + 1);
		}
	}
}

uint32_t mp_session_key_down(rc::Cpu& c, MpSession self, int32_t, int32_t key) {
	// The original's frame: a local and four registers saved.
	constexpr uint32_t depth = 0x14;
	if (key == 0xd) {
		method_at(c, depth, civ3_mp_session_send_chat, self.addr);
	} else if (key == 0x1b && self.unknown_73f6c()[u32(local_slot(c, depth))]) {
		// Escape: this machine's player dropped from the session, and the
		// screen left.
		const uint32_t id = mp_player::record(c, local_slot(c, depth)).id();
		method_at(c, depth, civ3_mp_session_player_left, self.addr,
		          {mp_player::record(c, local_slot(c, depth)).name().addr, id});
		self.result() = 0;
		virtual_at(c, depth, self.addr, Window::end_modal_slot);
	}
	return 1;
}

void mp_session_left_up(rc::Cpu& c, MpSession self, int32_t x, int32_t y) {
	// The messages of Launch, where the original's frame has them; the
	// calls go below them.
	constexpr uint32_t depth = 0x38a4;
	const net::SetupRecordsMessage state(c.mem, c.esp - 0x3858);
	const net::MessageHead closing(c.mem, c.esp - 0x3888);
	const auto local = [&] { return local_slot(c, depth); };
	const auto own = [&] { return mp_player::record(c, local()); };
	const auto label = [&](uint32_t offset) {
		return method_at(c, depth, civ3_text_buffer_check_ptr, globals::text_buffer,
		                 {rc::rd32(c.mem, rc::rd32(c.mem, globals::text_labels) + offset)});
	};
	const auto select = [&](const MpSetupSlot& slot, int32_t id) {
		method_at(c, depth, civ3_picker_select, slot.addr, {u32(id)});
	};
	const mp_setup::MpSetup game = mp_setup::the_mp_setup(c);
	const uint32_t in_game = the_game(c).player_bits();
	self.unknown_73f3c() = -1;
	for (uint32_t k = 0; k < 11; ++k) method_at(c, depth, civ3_picker_close, self.settings()[k].addr);
	for (uint32_t k = 0; k < 8; ++k) {
		method_at(c, depth, civ3_picker_close, self.players()[k].addr);
		method_at(c, depth, civ3_picker_close, self.civs()[k].addr);
	}
	// The second button (0x7f0's): the names of this machine's player's
	// leader, who hosts it.
	if (!own().ready() && inside(self.unknown_rects()[0], x, y) && !self.unknown_ccc()) {
		direct_at<mp_session_name_leader>(c, depth, self, local());
		own().kind() = mp_player::remote;
	}
	// The local row's mark: ready, or not, which the others are told of;
	// not within 7 s of Launch.
	if (!offline(c) && inside(self.own_row(), x, y)) {
		if (self.unknown_6210d() &&
		    civ3::platform_at<platform::timer::milliseconds>(c, depth) - static_cast<uint32_t>(self.unknown_73f48()) > 7000)
			return;
		const uint8_t ready = own().ready();
		own().ready() = ready == 0;
		call_at(c, depth, civ3_play_sound_effect, {0xd});
		method_at(c, depth, civ3_mp_send_player, self.addr, {u32(local()), 1});
	}
	// The local player's number: the next of a loaded game's players, or of
	// a scenario's leaders with its civilization.
	const UiRect number(c.mem, self.unknown_rects()[4].addr + 0x10 * u32(local()));
	if (!own().ready() && (human_leader(c) || self.unknown_ccc()) && inside(number, x, y)) {
		if (self.unknown_ccc()) {
			const int32_t old = own().player();
			own().player() = old + 1;
			for (;;) {
				const Player p = player(c, u32(own().player()));
				if ((in_game & (1u << (static_cast<uint32_t>(p.id()) & 31))) && player(c, u32(own().player())).id() != 0) {
					Field<int32_t>(c.mem, globals::screen_player) = own().player();
					break;
				}
				if (own().player() == old) return;
				own().player() = own().player() + 1;
				if (own().player() == 32) own().player() = 1;
			}
		} else {
			if (own().player() >= player_limit(c)) own().player() = 0;
			own().player() = own().player() + 1;
			const biq::Leader leader(c, rc::rd32(c.mem, globals::scenario_leaders) +
			                                uint32_t{sizeof(biq::LeaderLayout)} * u32(own().player() - 1));
			own().civ() = leader.civ();
			select(self.civs()[u32(local() - 1)], own().civ());
			if (own().civ() == -2 || own().civ() == -3) {
				const int32_t random = Field<int32_t>(c.mem, globals::scenario_civilization_count);
				own().civ() = random;
				select(self.civs()[u32(local() - 1)], random);
			}
		}
		self.unknown_73f58()[u32(local())] = 1;
	}
	if (!static_cast<uint8_t>(call_at(c, depth, civ3_is_multiplayer_host))) return;
	// The game's name, from a popup, its spaces made underscores.
	if (inside(self.unknown_rects()[4], x, y)) {
		const Popup popup(c, direct_at<get_popup_form>(c, depth).addr);
		bool entered = true;
		for (;;) {
			direct_at<popup_set_text_key>(c, depth, popup, gaddr<const char>(globals::script_path),
			                              gaddr<const char>(globals::str_mp_change_session_name), 0x16,
			                              static_cast<int32_t>(game.session_address().addr), 0x44u);
			if (direct_at<popup_show>(c, depth, popup, 0, 0) != 0) {
				entered = false;
				break;
			}
			if (std::strlen(ptr(c, globals::entered_text)) != 0) break;
		}
		if (entered) {
			for (uint32_t k = 0; k < std::strlen(ptr(c, globals::entered_text)); ++k)
				if (rc::rd8(c.mem, globals::entered_text + k) == ' ') rc::wr8(c.mem, globals::entered_text + k, '_');
			copy_str(c, game.session_address().addr, globals::entered_text);
			self.hosting() = 1;
		}
	}
	// Launch (0x188's button), where the checks pass.
	if (inside(self.unknown_rects()[1], x, y) && !self.unknown_6210d()) {
		if (!direct_at<mp_session_check_exit>(c, depth, self, uint8_t{0}) ||
		    !direct_at<mp_session_check_ready>(c, depth, self, uint8_t{1}) ||
		    !direct_at<mp_session_check_turnless_ai>(c, depth, self) || !direct_at<mp_session_check_numbers>(c, depth, self) ||
		    !direct_at<mp_session_check_races>(c, depth, self) || !direct_at<mp_session_check_people>(c, depth, self) ||
		    !direct_at<mp_session_check_player_count>(c, depth, self) ||
		    !direct_at<mp_session_check_all_received>(c, depth, self))
			return;
		direct_at<main_screen_reset_units>(c, depth, the_main_screen(c));
		if (!offline(c)) {
			// A network game: every machine has its files; then the
			// players' count, the world's size for them, the setup and
			// each machine's records sent, the setup closed, and the
			// players told.
			for (uint32_t k = 2; k <= 8; ++k) {
				if (self.unknown_62113()[k] || (self.unknown_ccf() && self.unknown_73f6c()[k] && !self.unknown_73f9c()[k])) {
					const Popup popup(c, direct_at<get_popup_form>(c, depth).addr);
					direct_at<popup_form_set_text>(c, depth, popup, gaddr<const char>(globals::script_path),
					                               gaddr<const char>(globals::str_mp_no_load_while_loading), -1, 0, 0u, 0);
					direct_at<popup_show>(c, depth, popup, 0, 0);
					return;
				}
			}
			int32_t hosts = 0;
			for (int32_t k = 1; k <= 8; ++k)
				if (mp_player::record(c, k).kind() == mp_player::remote) ++hosts;
			game.machine_count() = hosts;
			direct_at<mp_session_fit_world_size>(c, depth, self);
			method_at(c, depth, civ3_mp_send_game_setup, self.addr, {0});
			if (self.unknown_ccf() && human_leader(c)) {
				// The leaders' civilizations, the original's taking the
				// leader before the one it tests (kept).
				const uint32_t leaders = rc::rd32(c.mem, globals::scenario_leaders);
				for (int32_t k = 1; k <= 8; ++k) {
					const mp_player::Record r = mp_player::record(c, k);
					const uint32_t at = leaders + uint32_t{sizeof(biq::LeaderLayout)} * u32(r.player());
					if (biq::Leader(c, at).civ() > 0) r.civ() = biq::Leader(c, at - uint32_t{sizeof(biq::LeaderLayout)}).civ();
				}
			}
			for (int32_t k = 1; k <= 8; ++k) {
				if (mp_player::record(c, k).id() == 0) continue;
				direct_at<net::message_make>(c, depth, state.head(), net::MessageKind::setup_records,
				                             uint32_t{sizeof(net::SetupRecordsMessageLayout)}, 0u, 0);
				direct_at<crt::eh_vector_constructor_iterator>(c, depth, gaddr<void>(state.records()[0].addr), mp_player::size, 9,
				                                               entries::mp_player_record_construct, entries::biq_record_destruct);
				guest_copy(c, state.records()[0].addr, mp_player::record(c, 0).addr, mp_player::size * 9);
				call_at(c, depth, civ3_mp_message_send, {u32(k), state.addr, net::guaranteed});
				direct_at<crt::eh_vector_destructor_iterator>(c, depth, gaddr<void>(state.records()[0].addr), mp_player::size, 9,
				                                              entries::biq_record_destruct);
			}
			direct_at<net::message_make>(c, depth, closing, net::MessageKind::setup_countdown, net::head_size, 0u, 0);
			call_at(c, depth, civ3_mp_message_send, {net::to_all, closing.addr, net::guaranteed});
			for (const uint32_t offset : {0xb4u, 0xb8u}) {
				Field<uint8_t>(c.mem, globals::temp_str) = 0;
				copy_str(c, globals::temp_str, label(offset));
				const uint32_t black = call_at(c, depth, civ3_color_from_rgb, {0, 0, 0});
				method_at(c, depth, civ3_mp_session_add_line, self.addr, {globals::temp_str, black});
				self.redraw() = 1;
			}
			self.unknown_6210d() = 1;
			self.unknown_73f48() = static_cast<int32_t>(civ3::platform_at<platform::timer::milliseconds>(c, depth));
		} else {
			// A hotseat or e-mail game starts at once.
			if (game.game_kind() == 3) game.ocean_coverage() = 4;
			method_at(c, depth, civ3_mp_setup_start_game, self.addr);
			self.result() = 1;
			if (direct_at<get_popup_form>(c, depth).addr &&
			    method_at(c, depth, civ3_window_shown, direct_at<get_popup_form>(c, depth).addr))
				virtual_at(c, depth, direct_at<get_popup_form>(c, depth).addr, Window::close_slot);
			virtual_at(c, depth, self.addr, Window::end_modal_slot);
		}
	}
	if (!own().ready() && inside(self.unknown_rects()[2], x, y)) direct_at<mp_session_rules_hit>(c, depth, self, x, y, 0);
	// The AI's and the people's numbers, in a loaded game or a scenario of
	// leaders, or a hotseat or e-mail game: the next number, and its
	// civilization. A hotseat or e-mail game without the scenario's LEAD
	// records (the default rules have none) takes it from their null array:
	// the original's first click on such a row's strip faults at the new
	// number times 0x6c less 0x14 (0x0048d0f2), a bug kept.
	if (!self.unknown_ccc() && !human_leader(c) && !offline(c)) return;
	if (own().ready()) return;
	for (int32_t k = 0; k < 8; ++k) {
		const mp_player::Record r = mp_player::record(c, k + 1);
		const int32_t kind = r.kind();
		const UiRect spot = self.number_spots()[u32(k)];
		if ((kind != mp_player::ai && kind != mp_player::person) || !inside(spot, x, y)) continue;
		if (!self.unknown_ccc()) {
			if (r.player() >= player_limit(c)) r.player() = 0;
			r.player() += 1;
		} else {
			if (r.player() == player_limit(c)) r.player() = 0;
			const int32_t start = r.player();
			r.player() = start + 1;
			for (;;) {
				const int32_t p = r.player();
				const int32_t id = player(c, u32(p)).id();
				if ((in_game & (1u << (static_cast<uint32_t>(id) & 31))) && id != 0) break;
				if (p == start) return;
				r.player() = p + 1;
				if (p + 1 == 32) r.player() = 1;
			}
		}
		const int32_t civ = self.unknown_ccc() ? player(c, u32(r.player())).race().get()
		                                       : biq::Leader(c, rc::rd32(c.mem, globals::scenario_leaders) +
		                                                            uint32_t{sizeof(biq::LeaderLayout)} * u32(r.player() - 1))
		                                             .civ()
		                                             .get();
		r.civ() = civ;
		select(self.civs()[u32(k)], civ);
		if (civ == -2 || civ == -3) {
			const int32_t random = Field<int32_t>(c.mem, globals::scenario_civilization_count);
			r.civ() = random;
			select(self.civs()[u32(k)], random);
		}
		self.unknown_73f58()[u32(k + 1)] = 1;
	}
}

void mp_session_right_up(rc::Cpu& c, MpSession self, int32_t x, int32_t y) {
	const auto local = [&] { return local_slot(c); };
	const auto own = [&] { return mp_player::record(c, local()); };
	const auto select = [&](const MpSetupSlot& slot, int32_t id) { call_method(c, civ3_picker_select, slot.addr, {u32(id)}); };
	const uint32_t in_game = the_game(c).player_bits();
	// The local player's number back by one: the previous of a loaded
	// game's players, or of a scenario's leaders with its civilization.
	const UiRect number(c.mem, self.unknown_rects()[4].addr + 0x10 * u32(local()));
	if (!own().ready() && (human_leader(c) || self.unknown_ccc()) && inside(number, x, y)) {
		const int32_t old = own().player();
		if (old > 1) own().player() = old - 1;
		else if (self.unknown_ccc()) own().player() = 31;
		else own().player() = player_limit(c);
		bool done = true;
		if (self.unknown_ccc()) {
			for (;;) {
				const Player p = player(c, u32(own().player()));
				if ((in_game & (1u << (static_cast<uint32_t>(p.id()) & 31))) && player(c, u32(own().player())).id() != 0) {
					Field<int32_t>(c.mem, globals::screen_player) = own().player();
					break;
				}
				if (own().player() == old) {
					done = false;
					break;
				}
				own().player() = own().player() - 1;
				if (own().player() == 0) own().player() = 31;
			}
		} else {
			const biq::Leader leader(c, rc::rd32(c.mem, globals::scenario_leaders) +
			                                uint32_t{sizeof(biq::LeaderLayout)} * u32(own().player() - 1));
			own().civ() = leader.civ();
			select(self.civs()[u32(local() - 1)], own().civ());
			if (own().civ() == -2 || own().civ() == -3) {
				const int32_t random = Field<int32_t>(c.mem, globals::scenario_civilization_count);
				own().civ() = random;
				select(self.civs()[u32(local() - 1)], random);
			}
		}
		if (!done) return;
		self.unknown_73f58()[u32(local())] = 1;
	}
	if (!static_cast<uint8_t>(call(c, civ3_is_multiplayer_host))) return;
	if (!human_leader(c) && !offline(c) && !self.unknown_ccc()) return;
	if (mp_player::record(c, static_cast<int32_t>(call(c, civ3_mp_local_player_slot))).ready()) return;
	// The AI's and the people's numbers back by one, with their
	// civilizations: without LEAD records, from their null array, as the
	// left click's (0x0048db34).
	for (int32_t k = 0; k < 8; ++k) {
		const mp_player::Record r = mp_player::record(c, k + 1);
		const int32_t kind = r.kind();
		if ((kind != mp_player::ai && kind != mp_player::person) || !inside(self.number_spots()[u32(k)], x, y))
			continue;
		if (r.player() <= 1) r.player() = direct<mp_session_player_limit>(c) + 1;
		r.player() -= 1;
		const int32_t civ = self.unknown_ccc() ? player(c, u32(r.player())).race().get()
		                                       : biq::Leader(c, rc::rd32(c.mem, globals::scenario_leaders) +
		                                                            uint32_t{sizeof(biq::LeaderLayout)} * u32(r.player() - 1))
		                                             .civ()
		                                             .get();
		r.civ() = civ;
		select(self.civs()[u32(k)], civ);
		if (civ == -2 || civ == -3) {
			const int32_t random = Field<int32_t>(c.mem, globals::scenario_civilization_count);
			r.civ() = random;
			select(self.civs()[u32(k)], random);
		}
		self.unknown_73f58()[u32(k + 1)] = 1;
	}
}

namespace {

// The command's frame: its depth after it saves four registers, and below
// the entry esp the popup of a limit's entry (a game popup), the entry's
// key and its label.
constexpr uint32_t command_depth = 0x2884;
constexpr uint32_t limit_popup_at = 0x26c0, limit_key_at = 0x2834, limit_label_at = 0x2868;

// A victory condition's limit: its key in the script, its entry's label,
// and the least and most it takes.
struct Limit {
	uint32_t key;
	uint32_t label;
	int32_t least, most;
};

// Game Limits, unless this machine's player is ready: the limits' popup,
// shown until it is closed. Only the host picks one to change (and only
// with the default rules and victory conditions, or in game mode 3), in a
// popup of its own: the turn limit 0 to 1000, the time and the points any
// number from 0, the victory conditions kept in their ranges; 0 only as
// "0", nothing below 0, and the turn limit unchanged out of its range. A
// victory condition at -1 ends the popup instead. The settings are then
// sent again (hosting).
void command_limits(rc::Cpu& c, MpSession self) {
	constexpr uint32_t depth = command_depth;
	if (mp_player::record(c, local_slot(c, depth)).ready()) return;
	const GamePopup entry(c, c.esp - limit_popup_at);
	const uint32_t key_at = c.esp - limit_key_at, label_at = c.esp - limit_label_at;
	construct_game_popup(c, depth, entry);
	const uint32_t form = call_at(c, depth, civ3_get_popup_form);
	const mp_setup::MpSetup game = mp_setup::the_mp_setup(c);
	const biq::GameSetup setup(c, globals::game_setup);
	const auto hosts = [&] { return static_cast<uint8_t>(call_at(c, depth, civ3_is_multiplayer_host)) != 0; };
	const auto label = [&](uint32_t offset) {
		return method_at(c, depth, civ3_text_buffer_check_ptr, globals::text_buffer,
		                 {rc::rd32(c.mem, rc::rd32(c.mem, globals::text_labels) + offset)});
	};
	const auto show = [&](uint32_t popup) {
		return direct_at<popup_show>(c, depth, Popup(c, popup), 0, 0);
	};
	// An entered number, where it is one: 0 only as "0", none below 0.
	const auto entered = [&](int32_t& n) {
		n = crt::read_decimal(c, globals::entered_text);
		return n == 0 ? std::strcmp(ptr(c, globals::entered_text), ptr(c, globals::str_zero)) == 0 : n > 0;
	};
	// The victory conditions, the popup's choices 3 to 14.
	Field<int32_t> victory[] = {game.victory()[0],  game.victory()[1],
	                                  game.victory()[2],   game.victory()[3],
	                                  game.victory()[4], game.victory()[5],
	                                  game.victory()[6], game.victory()[7],
	                                  game.victory()[8],  game.victory()[9],
	                                  game.victory()[10],       game.gold_for_capture()};
	static constexpr Limit limits[] = {
	    {globals::str_limit_elim, 0xca0, 1, 10},           {globals::str_limit_city, 0xca4, 2000, 50000},
	    {globals::str_limit_civ, 0xca8, 5000, 500000},     {globals::str_limit_domt, 0xcac, 15, 100},
	    {globals::str_limit_domp, 0xcb0, 15, 100},         {globals::str_limit_wonder, 0xcb4, 0, 100},
	    {globals::str_limit_kills, 0xcb8, 0, 100},         {globals::str_limit_advance, 0xcbc, 0, 100},
	    {globals::str_limit_conquest, 0xcc0, 0, 1000},     {globals::str_limit_vploc, 0xcc4, 0, 100},
	    {globals::str_limit_vpcap, 0xcc8, 0, 10000},       {globals::str_limit_goldcap, 0xccc, 0, 10000},
	};
	// The turn limit, the time and the points: the entry's key set by the
	// popup's own function or its virtual slot, the value in the screen's
	// text.
	const auto ask = [&](uint32_t key, bool virtual_text, uint32_t label_offset, Field<int32_t> value, int32_t most) {
		const std::initializer_list<uint32_t> args{globals::script_path, key, ~0u, 0, Popup::cancel | 0x4, 0};
		if (virtual_text) virtual_at(c, depth, entry.addr, Popup::text_slot, args);
		else method_at(c, depth, civ3_popup_form_set_text, entry.addr, args);
		rc::wr8(c.mem, self.text().addr, 0);
		crt::write_decimal(c, self.text().addr, value);
		method_at(c, depth, civ3_text_field_init, entry.addr + Popup::text_field_at,
		          {label(label_offset), self.text().addr, 0x14});
		if (show(entry.addr) != 0) return;
		int32_t n;
		if (entered(n) && n <= most) value = n;
	};
	for (;;) {
		for (int32_t k = 0; k < 15; ++k) {
			const int32_t v = k == 0 ? game.turn_limit() : k == 1 ? game.victory_points() : k == 2 ? game.time_limit()
			                                                                                               : victory[k - 3].get();
			call_at(c, depth, civ3_text_param_int, {u32(k), u32(v)});
		}
		const bool own = hosts() && ((setup.default_victory_conditions() && setup.use_default_rules()) ||
		                             game.game_kind() == 3);
		method_at(c, depth, civ3_popup_form_set_text, form,
		          {globals::script_path, own ? globals::str_mp_end_game_limits_server : globals::str_mp_end_game_limits, ~0u,
		           0, Popup::cancel, 0});
		const int32_t preset = own ? 0 : -1;
		Popup(c, form).preset() = preset;
		const bool host = hosts();
		int32_t picked = show(form);
		if (!host || preset == -1) picked = -1;
		if (!hosts()) break;
		if (picked == 0) {
			ask(globals::str_limit_turn, false, 0x758, game.turn_limit(), 1000);
		} else if (picked == 1) {
			ask(globals::str_limit_time, false, 0x90, game.time_limit(), INT32_MAX);
		} else if (picked == 2) {
			ask(globals::str_limit_vp, true, 0x74c, game.victory_points(), INT32_MAX);
		} else if (picked >= 3 && picked <= 14) {
			const Limit& limit = limits[picked - 3];
			copy_str(c, key_at, limit.key);
			copy_str(c, label_at, label(limit.label));
			Field<int32_t> value = victory[picked - 3];
			if (value == -1) break;
			virtual_at(c, depth, entry.addr, Popup::text_slot, {globals::script_path, key_at, ~0u, 0, Popup::cancel | 0x4, 0});
			rc::wr8(c.mem, globals::temp_str, 0);
			crt::write_decimal(c, globals::temp_str, value);
			method_at(c, depth, civ3_text_field_init, entry.addr + Popup::text_field_at, {label_at, globals::temp_str, 0x14});
			if (show(entry.addr) != 0) continue;
			int32_t n;
			if (!entered(n)) continue;
			value = n < limit.least ? limit.least : n > limit.most ? limit.most : n;
		} else {
			break;
		}
	}
	self.hosting() = 1;
	destruct_game_popup<GamePopupInlines{Inline::once, Inline::once, Inline::once}>(c, depth, entry);
}

} // namespace

void mp_session_command(rc::Cpu& c, MpSession self, int32_t id) {
	constexpr uint32_t depth = command_depth;
	const auto local = [&] { return local_slot(c, depth); };
	const auto drop = [&](int32_t k, uint32_t id_of) {
		method_at(c, depth, civ3_mp_session_player_left, self.addr, {mp_player::record(c, k).name().addr, id_of});
	};
	if (id == 0x10) {
		command_limits(c, self);
	} else if (id == 0x11) {
		// The close box, where this machine's player has [what: not known,
		// unknown_73f6c]: the player dropped from the session, and the
		// screen left.
		if (!self.unknown_73f6c()[u32(local())]) return;
		const uint32_t own_id = mp_player::record(c, local()).id();
		drop(local(), own_id);
		self.result() = 0;
		call_at(c, depth, civ3_play_sound_effect, {1});
		virtual_at(c, depth, self.addr, Window::end_modal_slot);
	} else if (id >= 0) {
		// The host's kick of the player in row id: where the player has
		// unknown_73f6c and every other machine unknown_73f9c (or neither
		// unknown_ccc nor unknown_ccf is set), unless more than 7 s have
		// passed since Launch (unknown_6210d, unknown_73f48); or more than
		// 10 s after the player's unknown_73f78. Otherwise a popup says why
		// not. [what: not known, those fields]
		if (!static_cast<uint8_t>(call_at(c, depth, civ3_is_multiplayer_host))) return;
		const int32_t k = id + 1;
		bool all = true;
		for (uint32_t m = 2; m <= 8; ++m)
			if (all && !self.unknown_73f9c()[m] && (self.unknown_ccc() || self.unknown_ccf())) all = false;
		const auto now = [&] { return civ3::platform_at<platform::timer::milliseconds>(c, depth); };
		const bool late = self.unknown_6210d() && now() - static_cast<uint32_t>(self.unknown_73f48()) > 7000;
		const bool kicks = (!late && all && self.unknown_73f6c()[u32(k)]) ||
		                   (self.unknown_73f78()[u32(k)] > 0 && now() - static_cast<uint32_t>(self.unknown_73f78()[u32(k)]) > 10000);
		if (kicks) {
			drop(k, mp_player::record(c, k).id());
			call_at(c, depth, civ3_play_sound_effect, {0x25});
			return;
		}
		const uint32_t popup = call_at(c, depth, civ3_get_popup_form);
		virtual_at(c, depth, popup, Popup::text_slot,
		           {globals::script_path,
		            self.unknown_73f6c()[u32(k)] ? globals::str_mp_no_kick_while_loading : globals::str_mp_no_kick_while_joining,
		            ~0u, 0, 0, 0});
		direct_at<popup_show>(c, depth, Popup(c, popup), 0, 0);
	}
}

} // namespace civ3::ui

CIV3_ADAPTER(mp_session_command, civ3::ui::mp_session_command);
CIV3_ADAPTER(mp_session_right_up, civ3::ui::mp_session_right_up);
CIV3_ADAPTER(mp_session_left_up, civ3::ui::mp_session_left_up);
CIV3_ADAPTER(mp_session_mouse_move, civ3::ui::mp_session_mouse_move);
CIV3_ADAPTER(mp_session_rules_hit, civ3::ui::mp_session_rules_hit);
CIV3_ADAPTER(mp_session_mouse_leave, civ3::ui::mp_session_mouse_leave);
CIV3_ADAPTER(mp_session_scrolled, civ3::ui::mp_session_scrolled);
CIV3_ADAPTER(mp_session_wheel, civ3::ui::mp_session_wheel);
CIV3_ADAPTER(mp_session_key_down, civ3::ui::mp_session_key_down);
