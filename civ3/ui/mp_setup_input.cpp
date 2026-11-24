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
void hover_sound(rc::Cpu& c) {
	if (civ3::direct<civ3::engine::feedback_on>(c))
		civ3::direct<civ3::engine::feedback_play>(c, ::civ3::source_literals::str_mouseoverleft.ptr());
}

bool offline(const rc::Cpu& c) {
	const int32_t type = mp_setup::the_mp_setup(c).game_type();
	return type == 3 || type == 4;
}

// The local machine's record (1 to 8), as mp_local_player_slot finds it,
// inlined: the screen player where the network object does not match
// machines by their ids, else the record of this machine's id, or 0.
int32_t local_slot(rc::Cpu& c, uint32_t depth = 0) {
	if (!civ3::the_mp_object(c).unknown_1c()) return civ3::the_main_screen(c).screen_player();
	for (int32_t k = 1; k <= static_cast<int32_t>(mp_player::machines); ++k)
		if (mp_player::record(c, k).id() == civ3::direct_at<civ3::net::layer_local_id>(c, depth)) return k;
	return 0;
}

bool human_leader(const rc::Cpu& c) {
	return civ3::the_scenario(c).leader_count() > 0 &&
	       civ3::the_scenario(c).first_human_player() > -1;
}

// The most players: the map's, at most the civilizations less random.
int32_t player_limit(const rc::Cpu& c) {
	const int32_t civs = civ3::the_scenario(c).civilization_count() - 1;
	const int32_t map = civ3::the_map(c).civ_count();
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
	const UiRect number = self.local_number_spot(local_slot(c));
	hover(self.unknown_62103(), inside(number, x, y), false);
	if (civ3::direct<civ3::net::is_multiplayer_host>(c)) {
		const UiRect rules = self.unknown_rects()[2];
		if (!inside(rules, x, y)) self.unknown_73f44() = -1;
		if (inside(rules, x, y)) direct<mp_session_rules_hit>(c, self, x, y, 1);
		else hover(self.unknown_62101(), inside(self.unknown_rects()[1], x, y), true);
		if (self.unknown_73f44() != old_rule) changed = true;
		// The AI's and the people's numbers.
		bool hit = false;
		for (int32_t k = 0; k < 9; ++k) {
			const int32_t kind = mp_player::record(c, k + 1).kind();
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

void mp_session_rules_hit(rc::Cpu& c, MpSession self, int32_t x, int32_t y, int32_t hovering) {
	const int32_t old_rule = self.unknown_73f44();
	const int32_t scroll = self.rules_scroll();
	const biq::GameSetup setup = civ3::the_scenario(c).game_setup();
	const mp_setup::MpSetup game = mp_setup::the_mp_setup(c);
	for (int32_t k = 0; k < 18; ++k) {
		const uint32_t rule = static_cast<uint32_t>(::civ3::source_literals::mp_setup_rules.get()[u32(k)]);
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
		civ3::direct<civ3::game::play_sound_effect>(c, 0xd);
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
		self.scrolled(c, bar, position);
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
		civ3::direct_at<civ3::net::session_send_chat>(c, depth, civ3::net::MpSession(c, self.addr));
	} else if (key == 0x1b && self.unknown_73f6c()[u32(local_slot(c, depth))]) {
		// Escape: this machine's player dropped from the session, and the
		// screen left.
		const uint32_t id = mp_player::record(c, local_slot(c, depth)).id();
		civ3::direct_at<civ3::net::session_player_left>(c, depth, civ3::net::MpSession(c, self.addr),
			mp_player::record(c, local_slot(c, depth)).name().addr, id);
		self.result() = 0;
		::civ3::Window(c, self.addr).end_modal_at(c, depth);
	}
	return 1;
}

void mp_session_left_up(rc::Cpu& c, MpSession self, int32_t x, int32_t y) {
	// The messages of Launch, where the original's frame has them; the
	// calls go below them.
	constexpr uint32_t depth = 0x38a4;
	const net::SetupRecordsMessage state = Frame(c).local<net::SetupRecordsMessage>(0x3858);
	const net::MessageHead closing = Frame(c).local<net::MessageHead>(0x3888);
	const auto local = [&] { return local_slot(c, depth); };
	const auto own = [&] { return mp_player::record(c, local()); };
	const auto label = [&](uint32_t offset) {
		return civ3::direct_at<civ3::engine::text_buffer_check_ptr>(c, depth,
			civ3::StringPool(c, civ3::the_text_buffer(c).addr), civ3::text_labels(c)[(offset) / 4].get()).addr;
	};
	const auto select = [&](const MpSetupSlot& slot, int32_t id) {
		civ3::direct_at<civ3::ui::picker_select>(c, depth, civ3::Picker(c, slot.addr), id);
	};
	const mp_setup::MpSetup game = mp_setup::the_mp_setup(c);
	const uint32_t in_game = the_game(c).player_bits();
	self.unknown_73f3c() = -1;
	for (uint32_t k = 0; k < 11; ++k) civ3::direct_at<civ3::ui::picker_close>(c, depth,
		civ3::Picker(c, self.settings()[k].addr));
	for (uint32_t k = 0; k < 8; ++k) {
		civ3::direct_at<civ3::ui::picker_close>(c, depth, civ3::Picker(c, self.players()[k].addr));
		civ3::direct_at<civ3::ui::picker_close>(c, depth, civ3::Picker(c, self.civs()[k].addr));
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
		civ3::direct_at<civ3::game::play_sound_effect>(c, depth, 0xd);
		civ3::direct_at<civ3::net::send_player>(c, depth, civ3::net::MpSession(c, self.addr), local(), 1);
	}
	// The local player's number: the next of a loaded game's players, or of
	// a scenario's leaders with its civilization.
	const UiRect number = self.local_number_spot(local());
	if (!own().ready() && (human_leader(c) || self.unknown_ccc()) && inside(number, x, y)) {
		if (self.unknown_ccc()) {
			const int32_t old = own().player();
			own().player() = old + 1;
			for (;;) {
				const Player p = player(c, u32(own().player()));
				if ((in_game & (1u << (static_cast<uint32_t>(p.id()) & 31))) && player(c, u32(own().player())).id() != 0) {
					civ3::the_main_screen(c).screen_player() = own().player();
					break;
				}
				if (own().player() == old) return;
				own().player() = own().player() + 1;
				if (own().player() == 32) own().player() = 1;
			}
		} else {
			if (own().player() >= player_limit(c)) own().player() = 0;
			own().player() = own().player() + 1;
			const biq::Leader leader(c, civ3::the_scenario(c).leaders().get() +
			                                uint32_t{sizeof(biq::LeaderLayout)} * u32(own().player() - 1));
			own().civ() = leader.civ();
			select(self.civs()[u32(local() - 1)], own().civ());
			if (own().civ() == -2 || own().civ() == -3) {
				const int32_t random = civ3::the_scenario(c).civilization_count();
				own().civ() = random;
				select(self.civs()[u32(local() - 1)], random);
			}
		}
		self.unknown_73f58()[u32(local())] = 1;
	}
	if (!civ3::direct_at<civ3::net::is_multiplayer_host>(c, depth)) return;
	// The game's name, from a popup, its spaces made underscores.
	if (inside(self.unknown_rects()[4], x, y)) {
		const Popup popup(c, direct_at<get_popup_form>(c, depth).addr);
		bool entered = true;
		for (;;) {
			direct_at<popup_set_text_key>(c, depth, popup, gaddr<const char>(civ3::script_path(c).addr),
			                              gaddr<const char>(::source_literals::str_mp_change_session_name.ptr().addr), 0x16,
			                              static_cast<int32_t>(game.session_address().addr), 0x44u);
			if (direct_at<popup_show>(c, depth, popup, 0, 0) != 0) {
				entered = false;
				break;
			}
			if (civ3::entered_text(c).get().size() != 0) break;
		}
		if (entered) {
			for (uint32_t k = 0; k < civ3::entered_text(c).get().size(); ++k)
				if (civ3::entered_text(c).bytes()[k] == ' ') civ3::entered_text(c).bytes()[k] = '_';
			::civ3::Bytes(c, game.session_address().addr).strcpy(::civ3::Bytes(c, civ3::entered_text(c).addr));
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
					direct_at<popup_form_set_text>(c, depth, popup, gaddr<const char>(civ3::script_path(c).addr),
					                               gaddr<const char>(::civ3::source_literals::str_mp_no_load_while_loading.ptr().addr), -1, 0, 0u, 0);
					direct_at<popup_show>(c, depth, popup, 0, 0);
					return;
				}
			}
			int32_t hosts = 0;
			for (int32_t k = 1; k <= 8; ++k)
				if (mp_player::record(c, k).kind() == mp_player::remote) ++hosts;
			game.machine_count() = hosts;
			direct_at<mp_session_fit_world_size>(c, depth, self);
			civ3::direct_at<civ3::net::send_game_setup>(c, depth, civ3::net::MpSession(c, self.addr), 0);
			if (self.unknown_ccf() && human_leader(c)) {
				// The leaders' civilizations, the original's taking the
				// leader before the one it tests (kept).
				const uint32_t leaders = civ3::the_scenario(c).leaders().get();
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
				                                               ::civ3::code_of<&::civ3::ui::mp_player_record_construct>().addr, ::civ3::code_of<&::civ3::engine::biq_record_destruct>().addr);
				::civ3::Bytes(c, state.records()[0].addr).copy(::civ3::Bytes(c, mp_player::record(c, 0).addr), mp_player::size * 9);
				civ3::direct_at<civ3::net::message_send>(c, depth, k, civ3::net::MessageHead(c, state.addr),
					net::guaranteed);
				direct_at<crt::eh_vector_destructor_iterator>(c, depth, gaddr<void>(state.records()[0].addr), mp_player::size, 9,
				                                              ::civ3::code_of<&::civ3::engine::biq_record_destruct>().addr);
			}
			direct_at<net::message_make>(c, depth, closing, net::MessageKind::setup_countdown, net::head_size, 0u, 0);
			civ3::direct_at<civ3::net::message_send>(c, depth, static_cast<int32_t>(net::to_all),
				civ3::net::MessageHead(c, closing.addr), net::guaranteed);
			for (const uint32_t offset : {0xb4u, 0xb8u}) {
				civ3::temp_str(c).bytes()[0] = 0;
				::civ3::Bytes(c, civ3::temp_str(c).addr).strcpy(::civ3::Bytes(c, label(offset)));
				const uint32_t black = civ3::direct_at<civ3::engine::color_from_rgb>(c, depth, 0, 0, 0);
				civ3::direct_at<civ3::net::session_add_line>(c, depth, civ3::net::MpSession(c, self.addr),
					civ3::temp_str(c).addr, black);
				self.redraw() = 1;
			}
			self.unknown_6210d() = 1;
			self.unknown_73f48() = static_cast<int32_t>(civ3::platform_at<platform::timer::milliseconds>(c, depth));
		} else {
			// A hotseat or e-mail game starts at once.
			if (game.game_kind() == 3) game.ocean_coverage() = 4;
			civ3::direct_at<civ3::net::setup_start_game>(c, depth, civ3::net::MpSession(c, self.addr));
			self.result() = 1;
			if (direct_at<get_popup_form>(c, depth).addr) {
				const Window window(c, direct_at<get_popup_form>(c, depth).addr);
				if (direct_at<engine::window_shown>(c, depth, window))
					Window(c, direct_at<get_popup_form>(c, depth).addr).close_at(c, depth);
			}
			::civ3::Window(c, self.addr).end_modal_at(c, depth);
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
		                                       : biq::Leader(c, civ3::the_scenario(c).leaders().get() +
		                                                            uint32_t{sizeof(biq::LeaderLayout)} * u32(r.player() - 1))
		                                             .civ()
		                                             .get();
		r.civ() = civ;
		select(self.civs()[u32(k)], civ);
		if (civ == -2 || civ == -3) {
			const int32_t random = civ3::the_scenario(c).civilization_count();
			r.civ() = random;
			select(self.civs()[u32(k)], random);
		}
		self.unknown_73f58()[u32(k + 1)] = 1;
	}
}

void mp_session_right_up(rc::Cpu& c, MpSession self, int32_t x, int32_t y) {
	const auto local = [&] { return local_slot(c); };
	const auto own = [&] { return mp_player::record(c, local()); };
	const auto select = [&](const MpSetupSlot& slot, int32_t id) { civ3::direct<civ3::ui::picker_select>(c,
		civ3::Picker(c, slot.addr), id); };
	const uint32_t in_game = the_game(c).player_bits();
	// The local player's number back by one: the previous of a loaded
	// game's players, or of a scenario's leaders with its civilization.
	const UiRect number = self.local_number_spot(local());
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
					civ3::the_main_screen(c).screen_player() = own().player();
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
			const biq::Leader leader(c, civ3::the_scenario(c).leaders().get() +
			                                uint32_t{sizeof(biq::LeaderLayout)} * u32(own().player() - 1));
			own().civ() = leader.civ();
			select(self.civs()[u32(local() - 1)], own().civ());
			if (own().civ() == -2 || own().civ() == -3) {
				const int32_t random = civ3::the_scenario(c).civilization_count();
				own().civ() = random;
				select(self.civs()[u32(local() - 1)], random);
			}
		}
		if (!done) return;
		self.unknown_73f58()[u32(local())] = 1;
	}
	if (!civ3::direct<civ3::net::is_multiplayer_host>(c)) return;
	if (!human_leader(c) && !offline(c) && !self.unknown_ccc()) return;
	if (mp_player::record(c, civ3::direct<civ3::net::local_player_slot>(c)).ready()) return;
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
		                                       : biq::Leader(c, civ3::the_scenario(c).leaders().get() +
		                                                            uint32_t{sizeof(biq::LeaderLayout)} * u32(r.player() - 1))
		                                             .civ()
		                                             .get();
		r.civ() = civ;
		select(self.civs()[u32(k)], civ);
		if (civ == -2 || civ == -3) {
			const int32_t random = civ3::the_scenario(c).civilization_count();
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
	const GamePopup entry = Frame(c).local<GamePopup>(limit_popup_at);
	const uint32_t key_at = Frame(c).local<uint8_t>(limit_key_at).ptr().addr, label_at = Frame(c).local<uint8_t>(limit_label_at).ptr().addr;
	construct_game_popup(c, depth, entry);
	const uint32_t form = civ3::direct_at<civ3::ui::get_popup_form>(c, depth).addr;
	const mp_setup::MpSetup game = mp_setup::the_mp_setup(c);
	const biq::GameSetup setup = civ3::the_scenario(c).game_setup();
	const auto hosts = [&] { return static_cast<uint8_t>(civ3::direct_at<civ3::net::is_multiplayer_host>(c, depth)) != 0; };
	const auto label = [&](uint32_t offset) {
		return civ3::direct_at<civ3::engine::text_buffer_check_ptr>(c, depth,
			civ3::StringPool(c, civ3::the_text_buffer(c).addr), civ3::text_labels(c)[(offset) / 4].get()).addr;
	};
	const auto show = [&](uint32_t popup) {
		return direct_at<popup_show>(c, depth, Popup(c, popup), 0, 0);
	};
	// An entered number, where it is one: 0 only as "0", none below 0.
	const auto entered = [&](int32_t& n) {
		n = crt::read_decimal(c, civ3::entered_text(c).addr);
		return n == 0 ? civ3::entered_text(c).get() == Bytes(c, ::civ3::source_literals::str_zero.ptr()).str() : n > 0;
	};
	// The victory conditions, the popup's choices 3 to 14.
	Field<int32_t> victory[] = {game.victory()[0],  game.victory()[1],
	                                  game.victory()[2],   game.victory()[3],
	                                  game.victory()[4], game.victory()[5],
	                                  game.victory()[6], game.victory()[7],
	                                  game.victory()[8],  game.victory()[9],
	                                  game.victory()[10],       game.gold_for_capture()};
	static const Limit limits[] = {
	    {::civ3::source_literals::str_limit_elim.ptr().addr, 0xca0, 1, 10},           {::civ3::source_literals::str_limit_city.ptr().addr, 0xca4, 2000, 50000},
	    {::civ3::source_literals::str_limit_civ.ptr().addr, 0xca8, 5000, 500000},     {::civ3::source_literals::str_limit_domt.ptr().addr, 0xcac, 15, 100},
	    {::civ3::source_literals::str_limit_domp.ptr().addr, 0xcb0, 15, 100},         {::civ3::source_literals::str_limit_wonder.ptr().addr, 0xcb4, 0, 100},
	    {::civ3::source_literals::str_limit_kills.ptr().addr, 0xcb8, 0, 100},         {::civ3::source_literals::str_limit_advance.ptr().addr, 0xcbc, 0, 100},
	    {::civ3::source_literals::str_limit_conquest.ptr().addr, 0xcc0, 0, 1000},     {::civ3::source_literals::str_limit_vploc.ptr().addr, 0xcc4, 0, 100},
	    {::civ3::source_literals::str_limit_vpcap.ptr().addr, 0xcc8, 0, 10000},       {::civ3::source_literals::str_limit_goldcap.ptr().addr, 0xccc, 0, 10000},
	};
	// The turn limit, the time and the points: the entry's key set by the
	// popup's own function or its virtual slot, the value in the screen's
	// text.
	const auto ask = [&](uint32_t key, bool virtual_text, uint32_t label_offset, Field<int32_t> value, int32_t most) {
		if (virtual_text) entry.popup().set_script_text_at(c, depth, script_path(c).addr, key, -1, 0, Popup::cancel | 0x4, 0);
		else direct_at<popup_form_set_text>(c, depth, entry.popup(), script_path(c).addr, key, -1, 0, Popup::cancel | 0x4, 0);
		self.text().bytes()[0] = 0;
		crt::write_decimal(c, self.text().addr, value);
		civ3::direct_at<civ3::ui::text_field_group_add>(c, depth,
			entry.popup().choices_storage().text_fields(), label(label_offset), self.text().addr, 0x14);
		if (show(entry.addr) != 0) return;
		int32_t n;
		if (entered(n) && n <= most) value = n;
	};
	for (;;) {
		for (int32_t k = 0; k < 15; ++k) {
			const int32_t v = k == 0 ? game.turn_limit() : k == 1 ? game.victory_points() : k == 2 ? game.time_limit()
			                                                                                               : victory[k - 3].get();
			civ3::direct_at<civ3::engine::text_param_int>(c, depth, u32(k), v);
		}
		const bool own = hosts() && ((setup.default_victory_conditions() && setup.use_default_rules()) ||
		                             game.game_kind() == 3);
		civ3::direct_at<civ3::ui::popup_form_set_text>(c, depth, civ3::Popup(c, form), civ3::script_path(c).addr,
			own ? ::source_literals::str_mp_end_game_limits_server.ptr().addr : ::source_literals::str_mp_end_game_limits.ptr().addr,
			-1, 0, Popup::cancel, 0);
		const int32_t preset = own ? 0 : -1;
		Popup(c, form).preset() = preset;
		const bool host = hosts();
		int32_t picked = show(form);
		if (!host || preset == -1) picked = -1;
		if (!hosts()) break;
		if (picked == 0) {
			ask(::civ3::source_literals::str_limit_turn.ptr().addr, false, 0x758, game.turn_limit(), 1000);
		} else if (picked == 1) {
			ask(::source_literals::str_limit_time.ptr().addr, false, 0x90, game.time_limit(), INT32_MAX);
		} else if (picked == 2) {
			ask(::civ3::source_literals::str_limit_vp.ptr().addr, true, 0x74c, game.victory_points(), INT32_MAX);
		} else if (picked >= 3 && picked <= 14) {
			const Limit& limit = limits[picked - 3];
			::civ3::Bytes(c, key_at).strcpy(::civ3::Bytes(c, limit.key));
			::civ3::Bytes(c, label_at).strcpy(::civ3::Bytes(c, label(limit.label)));
			Field<int32_t> value = victory[picked - 3];
			if (value == -1) break;
			Popup(c, entry.addr).set_script_text_at(c, depth, civ3::script_path(c).addr, key_at, -1, 0, Popup::cancel | 0x4, 0);
			civ3::temp_str(c).bytes()[0] = 0;
			crt::write_decimal(c, civ3::temp_str(c).addr, value);
			civ3::direct_at<civ3::ui::text_field_group_add>(c, depth,
				entry.popup().choices_storage().text_fields(), label_at, civ3::temp_str(c).addr, 0x14);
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
		civ3::direct_at<civ3::net::session_player_left>(c, depth, civ3::net::MpSession(c, self.addr),
			mp_player::record(c, k).name().addr, id_of);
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
		civ3::direct_at<civ3::game::play_sound_effect>(c, depth, 1);
		::civ3::Window(c, self.addr).end_modal_at(c, depth);
	} else if (id >= 0) {
		// The host's kick of the player in row id: where the player has
		// unknown_73f6c and every other machine unknown_73f9c (or neither
		// unknown_ccc nor unknown_ccf is set), unless more than 7 s have
		// passed since Launch (unknown_6210d, unknown_73f48); or more than
		// 10 s after the player's unknown_73f78. Otherwise a popup says why
		// not. [what: not known, those fields]
		if (!civ3::direct_at<civ3::net::is_multiplayer_host>(c, depth)) return;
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
			civ3::direct_at<civ3::game::play_sound_effect>(c, depth, 0x25);
			return;
		}
		const uint32_t popup = civ3::direct_at<civ3::ui::get_popup_form>(c, depth).addr;
		Popup(c, popup).set_script_text_at(c, depth, civ3::script_path(c).addr, self.unknown_73f6c()[u32(k)] ? ::source_literals::str_mp_no_kick_while_loading.ptr().addr : ::source_literals::str_mp_no_kick_while_joining.ptr().addr, -1, 0, 0, 0);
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
