// The setup screen's input (civ3/include/civ3/ui/mp_setup_screen.h): the
// mouse's hovers, the wheel, the scroll bars, the rules' check boxes and
// the keys.

#include "civ3/engine/biq_record_destruct.h"
#include "civ3/engine/native/feedback.h"
#include "civ3/engine/native/drawing_helpers.h"
#include "civ3/ui/native/text_field_group.h"
#include "civ3/engine/native/snippets.h"
#include "civ3/engine/native/text_fields.h"
#include "civ3/game/audio.h"
#include "civ3/guest/bytes.h"
#include "civ3/ui/native/picker.h"
#include "civ3/guest/code.h"
#include "civ3/engine/files.h"
#include "civ3/net/multiplayer.h"
#include "civ3/game/labels.h"
#include "civ3/guest/frame.h"
#include "civ3/game/map.h"
#include "civ3/net/layer.h"
#include "civ3/net/session.h"
#include "civ3/game/scenario.h"
#include "civ3/source_literals.h"
#include "civ3/ui/source_literals.h"
#include "civ3/guest/override.h"

namespace {
namespace source_literals {

CIV3_STRING(str_limit_time, "LIMIT_TIME");
CIV3_STRING(str_mp_change_session_name, "MP_CHANGE_SESSION_NAME");
CIV3_STRING(str_mp_end_game_limits, "MP_END_GAME_LIMITS");
CIV3_STRING(str_mp_end_game_limits_server, "MP_END_GAME_LIMITS_SERVER");
CIV3_STRING(str_mp_no_kick_while_joining, "MP_NO_KICK_WHILE_JOINING");
CIV3_STRING(str_mp_no_kick_while_loading, "MP_NO_KICK_WHILE_LOADING");

} // namespace source_literals
} // namespace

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

namespace civ3::ui {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

bool inside(const UiRect& r, int32_t x, int32_t y) {
	return x >= r.left() && x <= r.right() && y <= r.bottom() && y >= r.top();
}

// The hover's sound, where the interface's sounds are on.
void hover_sound() {
	if (civ3::engine::feedback_on())
		civ3::engine::feedback_play(::civ3::source_literals::str_mouseoverleft.ptr());
}

bool offline() {
	const int32_t type = mp_setup::the_mp_setup().game_type();
	return type == 3 || type == 4;
}

// The local machine's record (1 to 8), as mp_local_player_slot finds it,
// inlined: the screen player where the network object does not match
// machines by their ids, else the record of this machine's id, or 0.
int32_t local_slot() {
	if (!civ3::the_mp_object().unknown_1c()) return civ3::the_main_screen().screen_player();
	for (int32_t k = 1; k <= static_cast<int32_t>(mp_player::machines); ++k)
		if (mp_player::record(k).id() == civ3::net::layer_local_id()) return k;
	return 0;
}

bool human_leader() {
	return civ3::the_scenario().leader_count() > 0 &&
	       civ3::the_scenario().first_human_player() > -1;
}

// The most players: the map's, at most the civilizations less random.
int32_t player_limit() {
	const int32_t civs = civ3::the_scenario().civilization_count() - 1;
	const int32_t map = civ3::the_map().civ_count();
	return map < civs ? map : civs;
}

} // namespace

void mp_session_mouse_move(MpSession self, int32_t x, int32_t y) {
	bool changed = false;
	const int32_t old_rule = self.unknown_73f44();
	// A hover's flag set as the mouse comes over its spot (with the sound),
	// and cleared as it leaves.
	const auto hover = [&](Field<uint8_t> flag, bool over, bool sound) {
		if (over) {
			if (flag) return;
			if (sound) hover_sound();
			flag = 1;
		} else {
			if (!flag) return;
			flag = 0;
		}
		changed = true;
	};
	if (!offline()) hover(self.unknown_62100(), inside(self.own_row(), x, y), true);
	hover(self.unknown_62102(), inside(self.unknown_rects()[0], x, y) && !self.from_save(), true);
	const UiRect number = self.local_number_spot(local_slot());
	hover(self.unknown_62103(), inside(number, x, y), false);
	if (civ3::net::is_multiplayer_host()) {
		const UiRect rules = self.unknown_rects()[2];
		if (!inside(rules, x, y)) self.unknown_73f44() = -1;
		if (inside(rules, x, y)) mp_session_rules_hit(self, x, y, 1);
		else hover(self.unknown_62101(), inside(self.unknown_rects()[1], x, y), true);
		if (self.unknown_73f44() != old_rule) changed = true;
		// The AI's and the people's numbers.
		bool hit = false;
		for (int32_t k = 0; k < 9; ++k) {
			const int32_t kind = mp_player::record(k + 1).kind();
			const UiRect spot = self.number_spots()[u32(k)];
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

void mp_session_rules_hit(MpSession self, int32_t x, int32_t y, int32_t hovering) {
	const int32_t old_rule = self.unknown_73f44();
	const int32_t scroll = self.rules_scroll();
	const biq::GameSetup setup = civ3::the_scenario().game_setup();
	const mp_setup::MpSetup game = mp_setup::the_mp_setup();
	for (int32_t k = 0; k < 18; ++k) {
		const uint32_t rule = static_cast<uint32_t>(::civ3::source_literals::mp_setup_rules.get()[u32(k)]);
		const int32_t row = k % 9 - scroll;
		bool editable = (setup.default_victory_conditions() != 0 && (rule & 0x1001f)) ||
		                (setup.use_default_rules() != 0 && (rule & 0x6ffe0)) || game.game_kind() == 3;
		if (editable && rule == 0x20000) editable = false;
		if (the_mp_session().from_save()) editable = false;
		if (row < 0 || row >= 5 || !editable) continue;
		const int32_t top = 0x1d0 + 23 * (row % 5), bottom = top + 0x14;
		const int32_t left = k < 9 ? 0x17e : 0x2a0, right = left + 0xfc;
		if (x < left || x > right || y > bottom || y < top) continue;
		if (static_cast<uint8_t>(hovering)) {
			if (k == old_rule) return;
			hover_sound();
			self.unknown_73f44() = k;
			self.redraw() = 1;
			return;
		}
		// The rule turned on or off.
		Field<uint32_t> rules = game.rules();
		rules = (rules & rule) ? rules & ~rule : rules | rule;
		self.hosting() = 1;
		civ3::game::play_sound_effect(0xd);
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
		if (self.unknown_73f44() != -1) hover_sound();
		self.redraw() = 1;
	}
}

uint32_t mp_session_mouse_leave(MpSession self, int32_t, int32_t) {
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

void mp_session_scrolled(MpSession self, int32_t bar, int32_t position) {
	if (bar == 0) {
		self.messages_scroll() = position;
		scroll_bar_set_position(self.messages_bar(), position);
	} else if (bar == 1) {
		self.rules_scroll() = position;
		scroll_bar_set_position(self.rules_bar(), position);
	}
	self.redraw() = 1;
}

void mp_session_wheel(MpSession self, int32_t delta, int32_t x, int32_t y) {
	const auto scroll = [&](int32_t bar, int32_t position) {
		self.scrolled(bar, position);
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

uint32_t mp_session_key_down(MpSession self, int32_t, int32_t key) {
	// The original's frame: a local and four registers saved.
	if (key == 0xd) {
		civ3::net::session_send_chat(self.as<civ3::net::MpSession>());
	} else if (key == 0x1b && self.joined()[u32(local_slot())]) {
		// Escape: this machine's player dropped from the session, and the
		// screen left.
		const uint32_t id = mp_player::record(local_slot()).id();
		civ3::net::session_player_left(self.as<civ3::net::MpSession>(), mp_player::record(local_slot()).name().ptr(), id);
		self.result() = 0;
		self.as<::civ3::Window>().end_modal();
	}
	return 1;
}

void mp_session_left_up(MpSession self, int32_t x, int32_t y) {
	// The messages of Launch, where the original's frame has them; the
	// calls go below them.
	civ3::storage_t<net::SetupRecordsMessage> state_storage{};
	const net::SetupRecordsMessage state = civ3::local_view<net::SetupRecordsMessage>(state_storage);
	net::MessageHead::Layout closing_storage{};
	const net::MessageHead closing = local_view<net::MessageHead>(closing_storage);
	const auto local = [&] { return local_slot(); };
	const auto own = [&] { return mp_player::record(local()); };
	const auto label = [&](uint32_t offset) {
		return civ3::engine::text_buffer_check_ptr(civ3::the_text_buffer(), civ3::text_labels()[(offset) / 4].get());
	};
	const auto select = [&](const MpSetupSlot& slot, int32_t id) {
		civ3::ui::picker_select(slot.as<civ3::Picker>(), id);
	};
	const mp_setup::MpSetup game = mp_setup::the_mp_setup();
	const uint32_t in_game = the_game().player_bits();
	self.unknown_73f3c() = -1;
	for (uint32_t k = 0; k < 11; ++k) civ3::ui::picker_close(self.settings()[k].as<civ3::Picker>());
	for (uint32_t k = 0; k < 8; ++k) {
		civ3::ui::picker_close(self.players()[k].as<civ3::Picker>());
		civ3::ui::picker_close(self.civs()[k].as<civ3::Picker>());
	}
	// The second button (0x7f0's): the names of this machine's player's
	// leader, who hosts it.
	if (!own().ready() && inside(self.unknown_rects()[0], x, y) && !self.from_save()) {
		mp_session_name_leader(self, local());
		own().kind() = mp_player::remote;
	}
	// The local row's mark: ready, or not, which the others are told of;
	// not within 7 s of Launch.
	if (!offline() && inside(self.own_row(), x, y)) {
		if (self.counting_down() &&
		    platform::timer::milliseconds() - static_cast<uint32_t>(self.countdown_began()) > 7000)
			return;
		const uint8_t ready = own().ready();
		own().ready() = ready == 0;
		civ3::game::play_sound_effect(0xd);
		civ3::net::send_player(self.as<civ3::net::MpSession>(), local(), 1);
	}
	// The local player's number: the next of a loaded game's players, or of
	// a scenario's leaders with its civilization.
	const UiRect number = self.local_number_spot(local());
	if (!own().ready() && (human_leader() || self.from_save()) && inside(number, x, y)) {
		if (self.from_save()) {
			const int32_t old = own().player();
			own().player() = old + 1;
			for (;;) {
				const Player p = player(u32(own().player()));
				if ((in_game & (1u << (static_cast<uint32_t>(p.id()) & 31))) && player(u32(own().player())).id() != 0) {
					civ3::the_main_screen().screen_player() = own().player();
					break;
				}
				if (own().player() == old) return;
				own().player() = own().player() + 1;
				if (own().player() == 32) own().player() = 1;
			}
		} else {
			if (own().player() >= player_limit()) own().player() = 0;
			own().player() = own().player() + 1;
			const biq::Leader leader = civ3::the_scenario().leaders()[u32(own().player() - 1)];
			own().civ() = leader.civ();
			select(self.civs()[u32(local() - 1)], own().civ());
			if (own().civ() == -2 || own().civ() == -3) {
				const int32_t random = civ3::the_scenario().civilization_count();
				own().civ() = random;
				select(self.civs()[u32(local() - 1)], random);
			}
		}
		self.owes_record()[u32(local())] = 1;
	}
	if (!civ3::net::is_multiplayer_host()) return;
	// The game's name, from a popup, its spaces made underscores.
	if (inside(self.unknown_rects()[4], x, y)) {
		const Popup popup = Popup(get_popup_form());
		bool entered = true;
		for (;;) {
			popup_set_text_key(popup, civ3::script_path().ptr().as<const char>(), ::source_literals::str_mp_change_session_name.ptr().as<const char>(), 0x16, game.session_address().ptr(), 0x44u);
			if (popup_show(popup, 0, 0) != 0) {
				entered = false;
				break;
			}
			if (civ3::entered_text().get().size() != 0) break;
		}
		if (entered) {
			for (uint32_t k = 0; k < civ3::entered_text().get().size(); ++k)
				if (civ3::entered_text().bytes()[k] == ' ') civ3::entered_text().bytes()[k] = '_';
			civ3::bytes_of(game.session_address()).strcpy(civ3::bytes_of(civ3::entered_text()));
			self.hosting() = 1;
		}
	}
	// Launch (0x188's button), where the checks pass.
	if (inside(self.unknown_rects()[1], x, y) && !self.counting_down()) {
		if (!mp_session_check_exit(self, uint8_t{0}) ||
		    !mp_session_check_ready(self, uint8_t{1}) ||
		    !mp_session_check_turnless_ai(self) || !mp_session_check_numbers(self) ||
		    !mp_session_check_races(self) || !mp_session_check_people(self) ||
		    !mp_session_check_player_count(self) ||
		    !mp_session_check_all_received(self))
			return;
		main_screen_reset_units(the_main_screen());
		if (!offline()) {
			// A network game: every machine has its files; then the
			// players' count, the world's size for them, the setup and
			// each machine's records sent, the setup closed, and the
			// players told.
			for (uint32_t k = 2; k <= 8; ++k) {
				if (self.owes_scenario()[k] || (self.sends_scenario() && self.joined()[k] && !self.ready()[k])) {
					const Popup popup = Popup(get_popup_form());
					popup_form_set_text(popup, civ3::script_path().ptr().as<const char>(), ::civ3::source_literals::str_mp_no_load_while_loading.ptr().as<const char>(), -1, nullptr, 0u, nullptr);
					popup_show(popup, 0, 0);
					return;
				}
			}
			int32_t hosts = 0;
			for (int32_t k = 1; k <= 8; ++k)
				if (mp_player::record(k).kind() == mp_player::remote) ++hosts;
			game.machine_count() = hosts;
			mp_session_fit_world_size(self);
			civ3::net::send_game_setup(self.as<civ3::net::MpSession>(), 0);
			if (self.sends_scenario() && human_leader()) {
				// The leaders' civilizations, the original's taking the
				// leader before the one it tests (kept).
				const gaddr<biq::Leader> leaders = civ3::the_scenario().leaders().get();
				for (int32_t k = 1; k <= 8; ++k) {
					const mp_player::Record r = mp_player::record(k);
					const biq::Leader at(leaders.plus(r.player()));
					if (at.civ() > 0) r.civ() = biq::Leader(leaders.plus(r.player() - 1)).civ();
				}
			}
			for (int32_t k = 1; k <= 8; ++k) {
				if (mp_player::record(k).id() == 0) continue;
				net::message_make(state.head(), net::MessageKind::setup_records, uint32_t{sizeof(net::SetupRecordsMessageLayout)}, 0u, 0);
				crt::eh_vector_constructor_iterator(state.records()[0].ptr(), mp_player::size, 9, ::civ3::code_of<&::civ3::ui::mp_player_record_construct>(), ::civ3::code_of<&::civ3::engine::biq_record_destruct>().as<void(gaddr<void>)>());
				civ3::bytes_of(state.records()[0]).copy(civ3::bytes_of(mp_player::record(0)), mp_player::size * 9);
				civ3::net::message_send(k, state.as<civ3::net::MessageHead>(), net::guaranteed);
				crt::eh_vector_destructor_iterator(state.records()[0].ptr(), mp_player::size, 9, ::civ3::code_of<&::civ3::engine::biq_record_destruct>().as<void(gaddr<void>)>());
			}
			net::message_make(closing, net::MessageKind::setup_countdown, net::head_size, 0u, 0);
			civ3::net::message_send(static_cast<int32_t>(net::to_all), closing, net::guaranteed);
			for (const uint32_t offset : {0xb4u, 0xb8u}) {
				civ3::temp_str().bytes()[0] = 0;
				civ3::bytes_of(civ3::temp_str()).strcpy(::civ3::Bytes(label(offset)));
				const uint32_t black = civ3::engine::color_from_rgb(0, 0, 0);
				civ3::net::session_add_line(self.as<civ3::net::MpSession>(), civ3::temp_str().ptr(), black);
				self.redraw() = 1;
			}
			self.counting_down() = 1;
			self.countdown_began() = static_cast<int32_t>(platform::timer::milliseconds());
		} else {
			// A hotseat or e-mail game starts at once.
			if (game.game_kind() == 3) game.ocean_coverage() = 4;
			civ3::net::setup_start_game(self.as<civ3::net::MpSession>());
			self.result() = 1;
			if (get_popup_form()) {
				const Window window = Window(get_popup_form().as<Window>());
				if (engine::window_shown(window))
					Window(get_popup_form().as<Window>()).close();
			}
			self.as<::civ3::Window>().end_modal();
		}
	}
	if (!own().ready() && inside(self.unknown_rects()[2], x, y)) mp_session_rules_hit(self, x, y, 0);
	// The AI's and the people's numbers, in a loaded game or a scenario of
	// leaders, or a hotseat or e-mail game: the next number, and its
	// civilization. A hotseat or e-mail game without the scenario's LEAD
	// records (the default rules have none) takes it from their null array:
	// the original's first click on such a row's strip faults at the new
	// number times 0x6c less 0x14 (0x0048d0f2), a bug kept.
	if (!self.from_save() && !human_leader() && !offline()) return;
	if (own().ready()) return;
	for (int32_t k = 0; k < 8; ++k) {
		const mp_player::Record r = mp_player::record(k + 1);
		const int32_t kind = r.kind();
		const UiRect spot = self.number_spots()[u32(k)];
		if ((kind != mp_player::ai && kind != mp_player::person) || !inside(spot, x, y)) continue;
		if (!self.from_save()) {
			if (r.player() >= player_limit()) r.player() = 0;
			r.player() += 1;
		} else {
			if (r.player() == player_limit()) r.player() = 0;
			const int32_t start = r.player();
			r.player() = start + 1;
			for (;;) {
				const int32_t p = r.player();
				const int32_t id = player(u32(p)).id();
				if ((in_game & (1u << (static_cast<uint32_t>(id) & 31))) && id != 0) break;
				if (p == start) return;
				r.player() = p + 1;
				if (p + 1 == 32) r.player() = 1;
			}
		}
		const int32_t civ = self.from_save() ? player(u32(r.player())).race().get()
		                                       : civ3::the_scenario().leaders()[u32(r.player() - 1)]
		                                             .civ()
		                                             .get();
		r.civ() = civ;
		select(self.civs()[u32(k)], civ);
		if (civ == -2 || civ == -3) {
			const int32_t random = civ3::the_scenario().civilization_count();
			r.civ() = random;
			select(self.civs()[u32(k)], random);
		}
		self.owes_record()[u32(k + 1)] = 1;
	}
}

void mp_session_right_up(MpSession self, int32_t x, int32_t y) {
	const auto local = [&] { return local_slot(); };
	const auto own = [&] { return mp_player::record(local()); };
	const auto select = [&](const MpSetupSlot& slot, int32_t id) { civ3::ui::picker_select(slot.as<civ3::Picker>(), id); };
	const uint32_t in_game = the_game().player_bits();
	// The local player's number back by one: the previous of a loaded
	// game's players, or of a scenario's leaders with its civilization.
	const UiRect number = self.local_number_spot(local());
	if (!own().ready() && (human_leader() || self.from_save()) && inside(number, x, y)) {
		const int32_t old = own().player();
		if (old > 1) own().player() = old - 1;
		else if (self.from_save()) own().player() = 31;
		else own().player() = player_limit();
		bool done = true;
		if (self.from_save()) {
			for (;;) {
				const Player p = player(u32(own().player()));
				if ((in_game & (1u << (static_cast<uint32_t>(p.id()) & 31))) && player(u32(own().player())).id() != 0) {
					civ3::the_main_screen().screen_player() = own().player();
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
			const biq::Leader leader = civ3::the_scenario().leaders()[u32(own().player() - 1)];
			own().civ() = leader.civ();
			select(self.civs()[u32(local() - 1)], own().civ());
			if (own().civ() == -2 || own().civ() == -3) {
				const int32_t random = civ3::the_scenario().civilization_count();
				own().civ() = random;
				select(self.civs()[u32(local() - 1)], random);
			}
		}
		if (!done) return;
		self.owes_record()[u32(local())] = 1;
	}
	if (!civ3::net::is_multiplayer_host()) return;
	if (!human_leader() && !offline() && !self.from_save()) return;
	if (mp_player::record(civ3::net::local_player_slot()).ready()) return;
	// The AI's and the people's numbers back by one, with their
	// civilizations: without LEAD records, from their null array, as the
	// left click's (0x0048db34).
	for (int32_t k = 0; k < 8; ++k) {
		const mp_player::Record r = mp_player::record(k + 1);
		const int32_t kind = r.kind();
		if ((kind != mp_player::ai && kind != mp_player::person) || !inside(self.number_spots()[u32(k)], x, y))
			continue;
		if (r.player() <= 1) r.player() = mp_session_player_limit() + 1;
		r.player() -= 1;
		const int32_t civ = self.from_save() ? player(u32(r.player())).race().get()
		                                       : civ3::the_scenario().leaders()[u32(r.player() - 1)]
		                                             .civ()
		                                             .get();
		r.civ() = civ;
		select(self.civs()[u32(k)], civ);
		if (civ == -2 || civ == -3) {
			const int32_t random = civ3::the_scenario().civilization_count();
			r.civ() = random;
			select(self.civs()[u32(k)], random);
		}
		self.owes_record()[u32(k + 1)] = 1;
	}
}

namespace {

// The command's frame: its depth after it saves four registers, and below
// the entry esp the popup of a limit's entry (a game popup), the entry's
// key and its label.

// A victory condition's limit: its key in the script, its entry's label,
// and the least and most it takes.
struct Limit {
	gaddr<const char> key;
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
void command_limits(MpSession self) {
	uint8_t key_at_storage[0x104]{};
	uint8_t label_at_storage[0x104]{};
	if (mp_player::record(local_slot()).ready()) return;
	civ3::storage_t<GamePopup> entry_storage{};
	const GamePopup entry = civ3::local_view<GamePopup>(entry_storage);
	const gaddr<char> key_at = civ3::local_view<uint8_t[0x104]>(key_at_storage).ptr().as<char>(),
	                  label_at = civ3::local_view<uint8_t[0x104]>(label_at_storage).ptr().as<char>();
	construct_game_popup(entry);
	const Popup form = Popup(civ3::ui::get_popup_form());
	const mp_setup::MpSetup game = mp_setup::the_mp_setup();
	const biq::GameSetup setup = civ3::the_scenario().game_setup();
	const auto hosts = [&] { return static_cast<uint8_t>(civ3::net::is_multiplayer_host()) != 0; };
	const auto label = [&](uint32_t offset) {
		return civ3::engine::text_buffer_check_ptr(civ3::the_text_buffer(), civ3::text_labels()[(offset) / 4].get());
	};
	const auto show = [&](Popup popup) {
		return popup_show(popup, 0, 0);
	};
	// An entered number, where it is one: 0 only as "0", none below 0.
	const auto entered = [&](int32_t& n) {
		n = crt::read_decimal(civ3::entered_text().ptr());
		return n == 0 ? civ3::entered_text().get() == Bytes(::civ3::source_literals::str_zero.ptr()).str() : n > 0;
	};
	// The victory conditions, the popup's choices 3 to 14.
	Field<int32_t> victory[] = {game.victory()[0],  game.victory()[1],
	                                  game.victory()[2],   game.victory()[3],
	                                  game.victory()[4], game.victory()[5],
	                                  game.victory()[6], game.victory()[7],
	                                  game.victory()[8],  game.victory()[9],
	                                  game.victory()[10],       game.gold_for_capture()};
	static const Limit limits[] = {
	    {::civ3::source_literals::str_limit_elim.ptr(), 0xca0, 1, 10},           {::civ3::source_literals::str_limit_city.ptr(), 0xca4, 2000, 50000},
	    {::civ3::source_literals::str_limit_civ.ptr(), 0xca8, 5000, 500000},     {::civ3::source_literals::str_limit_domt.ptr(), 0xcac, 15, 100},
	    {::civ3::source_literals::str_limit_domp.ptr(), 0xcb0, 15, 100},         {::civ3::source_literals::str_limit_wonder.ptr(), 0xcb4, 0, 100},
	    {::civ3::source_literals::str_limit_kills.ptr(), 0xcb8, 0, 100},         {::civ3::source_literals::str_limit_advance.ptr(), 0xcbc, 0, 100},
	    {::civ3::source_literals::str_limit_conquest.ptr(), 0xcc0, 0, 1000},     {::civ3::source_literals::str_limit_vploc.ptr(), 0xcc4, 0, 100},
	    {::civ3::source_literals::str_limit_vpcap.ptr(), 0xcc8, 0, 10000},       {::civ3::source_literals::str_limit_goldcap.ptr(), 0xccc, 0, 10000},
	};
	// The turn limit, the time and the points: the entry's key set by the
	// popup's own function or its virtual slot, the value in the screen's
	// text.
	const auto ask = [&](gaddr<const char> key, bool virtual_text, uint32_t label_offset, Field<int32_t> value, int32_t most) {
		if (virtual_text) entry.popup().set_script_text(script_path().ptr(), key, -1, 0, Popup::cancel | 0x4, 0);
		else popup_form_set_text(entry.popup(), script_path().ptr(), key, -1, nullptr, Popup::cancel | 0x4, nullptr);
		self.text().bytes()[0] = 0;
		crt::write_decimal(self.text().ptr().as<char>(), value);
		civ3::ui::text_field_group_add(entry.popup().choices_storage().text_fields(), label(label_offset), self.text().ptr(), 0x14);
		if (show(entry.popup()) != 0) return;
		int32_t n;
		if (entered(n) && n <= most) value = n;
	};
	for (;;) {
		for (int32_t k = 0; k < 15; ++k) {
			const int32_t v = k == 0 ? game.turn_limit() : k == 1 ? game.victory_points() : k == 2 ? game.time_limit()
			                                                                                               : victory[k - 3].get();
			civ3::engine::text_param_int(u32(k), v);
		}
		const bool own = hosts() && ((setup.default_victory_conditions() && setup.use_default_rules()) ||
		                             game.game_kind() == 3);
		civ3::ui::popup_form_set_text(form, civ3::script_path().ptr(), own ? ::source_literals::str_mp_end_game_limits_server.ptr() : ::source_literals::str_mp_end_game_limits.ptr(), -1, nullptr, Popup::cancel, nullptr);
		const int32_t preset = own ? 0 : -1;
		form.preset() = preset;
		const bool host = hosts();
		int32_t picked = show(form);
		if (!host || preset == -1) picked = -1;
		if (!hosts()) break;
		if (picked == 0) {
			ask(::civ3::source_literals::str_limit_turn.ptr(), false, 0x758, game.turn_limit(), 1000);
		} else if (picked == 1) {
			ask(::source_literals::str_limit_time.ptr(), false, 0x90, game.time_limit(), INT32_MAX);
		} else if (picked == 2) {
			ask(::civ3::source_literals::str_limit_vp.ptr(), true, 0x74c, game.victory_points(), INT32_MAX);
		} else if (picked >= 3 && picked <= 14) {
			const Limit& limit = limits[picked - 3];
			::civ3::Bytes(key_at).strcpy(::civ3::Bytes(limit.key));
			::civ3::Bytes(label_at).strcpy(::civ3::Bytes(label(limit.label)));
			Field<int32_t> value = victory[picked - 3];
			if (value == -1) break;
			entry.as<Popup>().set_script_text(civ3::script_path().ptr(), key_at, -1, 0, Popup::cancel | 0x4, 0);
			civ3::temp_str().bytes()[0] = 0;
			crt::write_decimal(civ3::temp_str().ptr().as<char>(), value);
			civ3::ui::text_field_group_add(entry.popup().choices_storage().text_fields(), label_at, civ3::temp_str().ptr(), 0x14);
			if (show(entry.popup()) != 0) continue;
			int32_t n;
			if (!entered(n)) continue;
			value = n < limit.least ? limit.least : n > limit.most ? limit.most : n;
		} else {
			break;
		}
	}
	self.hosting() = 1;
	destruct_game_popup<GamePopupInlines{Inline::once, Inline::once, Inline::once}>(entry);
}

} // namespace

void mp_session_command(MpSession self, int32_t id) {
	const auto local = [&] { return local_slot(); };
	const auto drop = [&](int32_t k, uint32_t id_of) {
		civ3::net::session_player_left(self.as<civ3::net::MpSession>(), mp_player::record(k).name().ptr(), id_of);
	};
	if (id == 0x10) {
		command_limits(self);
	} else if (id == 0x11) {
		// The close box, where this machine's player has [what: not known,
		// unknown_73f6c]: the player dropped from the session, and the
		// screen left.
		if (!self.joined()[u32(local())]) return;
		const uint32_t own_id = mp_player::record(local()).id();
		drop(local(), own_id);
		self.result() = 0;
		civ3::game::play_sound_effect(1);
		self.as<::civ3::Window>().end_modal();
	} else if (id >= 0) {
		// The host's kick of the player in row id: where the player has
		// unknown_73f6c and every other machine unknown_73f9c (or neither
		// unknown_ccc nor unknown_ccf is set), unless more than 7 s have
		// passed since Launch (unknown_6210d, unknown_73f48); or more than
		// 10 s after the player's unknown_73f78. Otherwise a popup says why
		// not. [what: not known, those fields]
		if (!civ3::net::is_multiplayer_host()) return;
		const int32_t k = id + 1;
		bool all = true;
		for (uint32_t m = 2; m <= 8; ++m)
			if (all && !self.ready()[m] && (self.from_save() || self.sends_scenario())) all = false;
		const auto now = [&] { return platform::timer::milliseconds(); };
		const bool late = self.counting_down() && now() - static_cast<uint32_t>(self.countdown_began()) > 7000;
		const bool kicks = (!late && all && self.joined()[u32(k)]) ||
		                   (self.joined_at()[u32(k)] > 0 && now() - static_cast<uint32_t>(self.joined_at()[u32(k)]) > 10000);
		if (kicks) {
			drop(k, mp_player::record(k).id());
			civ3::game::play_sound_effect(0x25);
			return;
		}
		const Popup popup = Popup(civ3::ui::get_popup_form());
		popup.set_script_text(civ3::script_path().ptr(), self.joined()[u32(k)] ? ::source_literals::str_mp_no_kick_while_loading.ptr() : ::source_literals::str_mp_no_kick_while_joining.ptr(), -1, 0, 0, 0);
		popup_show(popup, 0, 0);
	}
}

} // namespace civ3::ui

