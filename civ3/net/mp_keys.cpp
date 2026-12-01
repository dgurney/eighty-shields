// The main screen's keys in a network game (civ3/include/civ3/net/mp_keys.h).

#include "civ3/engine/timer.h"
#include "civ3/net/state.h"
#include "civ3/engine/snippets.h"
#include "civ3/ui/game_menu.h"
#include "civ3/ui/context_menu.h"
#include "civ3/net/screens.h"
#include "civ3/net/layer_globals.h"
#include "civ3/text.h"
#include "civ3/net/multiplayer.h"
#include "civ3/globals.h"
#include "civ3/source_literals.h"
#include "civ3/exe_names.h"

namespace {
namespace source_literals {

CIV3_STRING(str_mp_dialog, "MP_DIALOG");

} // namespace source_literals
} // namespace

#include "civ3/net/mp_keys.h"
#include "civ3/net/layer.h"

#include "civ3/crt/runtime.h"
#include "civ3/crt/strings.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/city.h"
#include "civ3/game/game.h"
#include "civ3/game/id_list.h"
#include "civ3/game/map.h"
#include "civ3/game/palace.h"
#include "civ3/game/scenario.h"
#include "civ3/game/tile.h"
#include "civ3/game/unit.h"
#include "civ3/game/victory.h"
#include "civ3/net/messages.h"
#include "civ3/net/mp_player.h"
#include "civ3/net/mp_queries.h"
#include "civ3/net/mp_screens.h"
#include "civ3/net/poll.h"
#include "civ3/net/senders.h"
#include "civ3/ui/advisor_demographics.h"
#include "civ3/ui/advisor_espionage.h"
#include "civ3/ui/advisor_spaceship.h"
#include "civ3/ui/advisor_wonders.h"
#include "civ3/ui/advisors_form.h"
#include "civ3/ui/civilopedia.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/diplomacy_form.h"
#include "civ3/ui/game_popup.h"
#include "civ3/ui/main_screen.h"
#include "civ3/engine/map_renderer.h"
#include "civ3/ui/palace_view.h"
#include "civ3/ui/popup.h"
#include "civ3/ui/state.h"
#include "civ3/ui/victory_status.h"
#include "platform/input.h"
#include "platform/timer.h"
#include "civ3/engine/state.h"
#include "civ3/game/state.h"

#include <string>

namespace civ3::net {

namespace {

// The keys' bits of Shift and Ctrl, which mp_key_down's callers or in.
constexpr uint32_t shift_bit = 0x10000, ctrl_bit = 0x20000;
// The right-click menu's scroll's flag that the menu is split into pages
// (right_click_menu_scroll's 0x8), whose direction Shift turns round.
// The debug bits that a network game clears at Esc, and the one that a
// press of it clears first (Game::debug_bits).
constexpr uint32_t network_cleared = 0x0c, debug_esc = 1;
// The AI's strategies of a unit's type that its keys tell apart
// (UnitType::ai_strategies' bits: 12 a settler's, 13 the one that builds a
// city with its animation, 14 a worker's [guess: from the keys' commands]).
constexpr uint32_t settler_strategy = 12, founder_strategy = 13, worker_strategy = 14;
// A unit's type's class of air units (UnitType::unit_class), whose keys
// issue its air missions.
constexpr int32_t air_class = 2;
// The ability of a unit to carry one more (unit_has_ability's 0x12) where
// its owner has a wonder of the small flag 4 [guess: the Magellan's-like
// bonus], as the original's `l` reads it.
constexpr int32_t extra_capacity_ability = 0x12;
// A city's founding's animation, as mp_queue_build_city queues it.
constexpr int32_t build_city_animation = 0xc;

bool shift_down() {
	return platform::input::is_key_down(platform::input::Key::shift);
}

Unit* current_unit() { return civ3::the_main_screen().current_unit_holder.current_unit; }

// The tile of the unit, by map_tile's index.
Tile* tile_of(Unit* u) {
	Map* map = &the_map();
	const uint32_t index = (static_cast<uint32_t>(map->width >> 1) * static_cast<uint32_t>(u->y) + ((static_cast<uint32_t>(u->x) & 0xffff) >> 1)) & 0xffff;
	return map->tile(civ3::game_state, static_cast<int32_t>(index));
}

} // namespace

} // namespace civ3::net

void civ3::MpObject::key_down(int32_t ch, int32_t key) {
	MpObject* self = this;
	// The messages' place in the original's frame (the turn's end and the
	// run of the orders, 0x34 bytes each), the frame's top; the calls go
	// below it.
	constexpr uint32_t depth = sizeof(net::EndTurnMessage);
	static_assert(sizeof(net::RunGameMessage) == depth);
	const int32_t vk = static_cast<int32_t>(static_cast<uint32_t>(key) & ~(net::shift_bit | net::ctrl_bit));
	if (vk == 0x12 || vk == 0) return;
	const bool ctrl = static_cast<uint32_t>(key) & net::ctrl_bit, shift = static_cast<uint32_t>(key) & net::shift_bit;
	int32_t character = static_cast<int32_t>(crt::to_upper(static_cast<uint32_t>(vk >= 'A' && vk <= 'Z' ? vk : ch)));
	if (!shift) character = static_cast<int32_t>(crt::to_lower(static_cast<uint32_t>(character)));
	if (net::shift_down() && right_click_scroll().split)
		the_right_click_menu().flip_scroll();
	MainScreen* screen = &the_main_screen();
	Form* screen_form = static_cast<Form*>(&civ3::the_main_screen());
	MainGui* gui = &civ3::the_main_gui();
	Form* gui_form = static_cast<Form*>(&civ3::the_main_gui());
	Game* game = &the_game();
if (vk == 0x1b) {
		if (civ3::net::is_multiplayer()) game->debug_bits &= ~net::network_cleared;
		if ((game->debug_bits & net::debug_esc) != net::debug_esc) {
			ui::window_refresh(screen_form);
			ui::window_refresh(gui_form);
			screen->cancel();
			return;
		}
		game->debug_bits &= ~net::debug_esc;
		ui::window_refresh(screen_form);
		return;
	}
	if (self->steps_since_reset < 2) return;
	const auto send_command = [&](uint32_t command) {
		self->MpObject::send_unit_command(net::current_unit()->id, command);
	};
	const auto issue = [&](uint32_t command, Unit* unit = nullptr) {
		screen->issue_command(command, static_cast<Unit*>(unit));
	};
	// The turn's end sent to the host, as mp_send_end_turn sends it, where
	// this machine's player may end it: in its turn, or always in a game of
	// type 0. The Enter key's (`enter`) asks Shift or no unit selected too,
	// once the first test holds.
	const auto end_turn = [&](bool enter) {
		const int32_t type = net::game_type();
		if (!self->turn_begun && type != 0) return;
		if (enter && !net::shift_down() && net::current_unit()) return;
		if (!((type != net::game_type_2 && self->turn_begun) || type == 0)) return;
		if (self->waiting || self->step - self->end_turn_step <= 2) return;
		self->turn_begun = 0;
		net::EndTurnMessage message_storage{};
		net::EndTurnMessage* message = make_message<net::EndTurnMessage>(message_storage);
		message->player = civ3::screen_player();
		civ3::net::message_send(static_cast<int32_t>(static_cast<uint32_t>(net::to_host)), reinterpret_cast<civ3::net::MessageHead*>(message), static_cast<uint32_t>(net::guaranteed));
		self->end_turn_step = self->step;
		if (net::game_type() == net::game_type_1) screen->select_unit(nullptr, 0u);
	};
	int32_t direction = 0;
	switch (vk) {
	case 0x08:
		gui->toggle_units_control(screen->main_gui_units_control() ^ 1);
		break;
	case 0x0d: {
		NoticePopup* notice = &the_notice_popup();
		Window* window = notice;
		if (window->Window::shown()) {
			notice->timer.stop();
			ui::window_close(window);
			if (Window* companion = window->companion) companion->close();
			notice->flags |= 1;
		} else {
			Popup* active = ui::get_popup_form();
			if (static_cast<Window*>(active)->Window::shown())
				static_cast<Popup*>(ui::get_popup_form())->reset_popup();
			else
				end_turn(true);
		}
		break;
	}
	case 0x13: self->MpObject::send_pause(civ3::screen_player()); break;
	case 0x21: case 0x69: direction = 1; break;
	case 0x22: case 0x63: direction = 3; break;
	case 0x23: case 0x61: direction = 5; break;
	case 0x24: case 0x67: direction = 7; break;
	case 0x25: case 0x64: direction = 6; break;
	case 0x26: case 0x68: direction = 8; break;
	case 0x27: case 0x66: direction = 2; break;
	case 0x28: case 0x62: direction = 4; break;
	case 0x2e:
		if (screen->main_gui_open()) {
			gui->close_gui(uint8_t{0});
		} else {
			for (Form* panel : {&turn_panel_1(), &turn_panel_2(), &turn_panel_3()})
				static_cast<Window*>(panel)->open(0);
			if (!screen->main_gui_open()) {
				screen->main_gui_open() = 1;
				static_cast<::civ3::Window*>(gui)->refresh();
			} else {
				ui::window_open(static_cast<Window*>(gui), 0u);
			}
		}
		break;
	case 0x70: case 0x71: case 0x72: case 0x73: case 0x74: case 0x75:
		the_advisors().open_advisor(vk - 0x70);
		break;
	case 0x76: the_wonders_screen().show(); break;
	case 0x77: the_victory_status().show(); break;
	case 0x78:
		the_palace_view().show(&the_palaces()[civ3::screen_player()]);
		break;
	case 0x79: the_spaceship_screen().update(false); break;
	case 0x7a: the_demographics().show(); break;
	}
	const auto strategy = [&](uint32_t bit) { return (civ3::scenario::unit_type(civ3::game_state, net::current_unit()->type)->ai_strategies >> bit) & 1; };
	const auto unit_class = [&] { return civ3::scenario::unit_type(civ3::game_state, net::current_unit()->type)->unit_class; };
	const auto capital = [&] { return find_city(&the_city_list(), civ3::player(civ3::game_state, civ3::screen_player())->capital); };
	const auto civilopedia = [&] {
		Civilopedia* pedia = &the_civilopedia();
		pedia->show_entry(pedia->linked_entry(0, 0xd), uint8_t{1});
	};
	switch (character) {
	case ' ':
		if (screen->end_mode()) {
			screen->set_mode(0, -1);
			map_redraw() = 1;
		}
		if (net::current_unit()) send_command(1);
		else end_turn(false);
		break;
	case '+': case '=': case '-': case '_': {
		const int32_t speed = screen->scroll_speed + (character == '+' || character == '=' ? 1 : -1);
		screen->scroll_speed = speed < 0 ? 0 : speed > 2 ? 2 : speed;
		break;
	}
	case ',': screen->zoom_key(1u, 0); break;
	case '.': screen->zoom_key(0u, 0); break;
	case '<': screen->zoom_key(1u, 1); break;
	case '>': screen->zoom_key(0u, 1); break;
	case 'A':
		if (net::current_unit() && strategy(net::settler_strategy)) send_command(ctrl ? 0x20002000 : 0x40000800);
		break;
	case 'B': case 'b': {
		if (ctrl) {
			issue(0x40000004);
			break;
		}
		if (!net::current_unit()) break;
		const uint32_t strategies = civ3::scenario::unit_type(civ3::game_state, net::current_unit()->type)->ai_strategies;
		if ((strategies >> net::founder_strategy) & 1) {
			if (net::tile_of(net::current_unit())->has_city()) {
				send_command(0x20001000);
			} else if (net::may_act(self) && !self->paused && self->steps_since_reset > 3 &&
			           !self->MpObject::holds_unit(net::current_unit()) &&
			           net::current_unit()->can_perform_command(civ3::game_state, 0x20000002u)) {
				Unit* u = net::current_unit();
				const uint32_t now = platform::timer::milliseconds();
				the_mp_object().MpObject::queue_animation(u, net::build_city_animation, -1, uint8_t{0}, 0, -1, -1, uint8_t{0}, now, -1);
			}
		} else if ((strategies >> net::settler_strategy) & 1) {
			send_command(net::tile_of(net::current_unit())->has_city() ? 0x20001000 : 0x20000001);
		} else if ((strategies >> net::worker_strategy) & 1) {
			send_command(0x10000040);
		} else if (civ3::scenario::unit_type(civ3::game_state, net::current_unit()->type)->unit_class == net::air_class) {
			issue(character == 'b' ? 0x30000001 : 0x40001000);
		} else {
			issue(character == 'b' ? 0x10000010 : 0x40000002);
		}
		break;
	}
	case 'C': {
		if (ctrl) {
			civilopedia();
			break;
		}
		if (!net::current_unit()) break;
		Tile* tile = net::tile_of(net::current_unit());
		if (static_cast<uint8_t>(tile->has_pollution_or_craters(0))) {
			send_command(0x20000400);
		} else if (static_cast<uint32_t>(tile->terrain_type()) == 7) {
			send_command(0x20000080);
		} else if (static_cast<uint32_t>(tile->terrain_type()) == 8 ||
		           static_cast<uint32_t>(tile->terrain_type()) == 9) {
			send_command(0x20000100);
		}
		break;
	}
	case 'D':
		if (ctrl || !net::current_unit() || !strategy(net::settler_strategy))
			the_diplomacy_form().do_diplomacy(-1, 0, -1, uint8_t{1}, uint8_t{0}, uint8_t{0}, nullptr, nullptr);
		else
			send_command(0x40000200);
		break;
	case 'E':
		if (capital()) the_espionage_screen().open_on(-1);
		break;
	case 'F':
		if (net::current_unit() && strategy(net::settler_strategy)) send_command(0x40000080);
		break;
	case 'G':
		if (ctrl) issue(0x40008000);
		else screen->confirm_revolution();
		break;
	case 'H': case 'h':
		if (ctrl) {
			if (net::current_unit()) send_command(0x10000080);
		} else if (City* city = capital()) {
			screen->center_on(city->x, city->y, 0, 0, uint8_t{0});
		}
		break;
	case 'I':
		if (net::current_unit()) send_command(ctrl ? 0x40004000 : 0x40000400);
		break;
	case 'L': screen->cities_popup(); break;
	case 'M':
		if (ctrl) screen->toggle_clean_map();
		else screen->m_key();
		break;
	case 'N':
		if (ctrl) screen->clean_map_popup();
		else issue(0x40010000);
		break;
	case 'P':
		if (!net::current_unit()) break;
		if (strategy(net::settler_strategy)) send_command(0x40000200);
		else if (unit_class() == net::air_class) issue(0x40002000);
		else send_command(0x10000008);
		break;
	case 'Q':
		if (ctrl) screen->leave();
		break;
	case 'R':
		if (ctrl) {
			if (net::current_unit()) issue(0x40000010);
		} else if (net::current_unit()) {
			if (unit_class() == net::air_class) issue(0x30000008);
			else send_command(0x20000008);
		}
		break;
	case 'S':
		if (net::current_unit()) send_command(0x10000200);
		break;
	case 'T':
		if (net::current_unit()) issue(0x10000004);
		break;
	case 'U':
		if (net::current_unit())
			net::player_upgrade_all_units(civ3::player(civ3::game_state, civ3::screen_player()), net::current_unit()->type);
		break;
	case 'W':
		if (net::current_unit() && strategy(net::settler_strategy)) send_command(0x40000100);
		break;
	case 'X': gui->log_jump(); break;
	case 'Y':
		if (net::current_unit()) send_command(0x40000001);
		break;
	case 'Z': case 'z': screen->toggle_zoom(); break;
	case '[': screen->bracket_key(1u, 0); break;
	case ']': screen->bracket_key(0u, 0); break;
	case '{': screen->bracket_key(1u, 1); break;
	case '}': screen->bracket_key(0u, 1); break;
	case '`': case '~': self->MpObject::chat(); break;
	case 'a':
		if (!net::current_unit()) break;
		if (strategy(net::settler_strategy)) send_command(0x20000800);
		else issue(0x10000020);
		break;
	case 'c':
		if (ctrl) civilopedia();
		else if (net::current_unit())
			screen->center_on(net::current_unit()->x, net::current_unit()->y, 0, 0, uint8_t{0});
		break;
	case 'd': {
		Unit* u = net::current_unit();
		if (u && screen->confirm_disband(u))
			self->MpObject::send_unit_command(u->id, 8u);
		break;
	}
	case 'e':
		if (net::current_unit()) send_command(0x20);
		break;
	case 'f':
		if (net::current_unit()) send_command(ctrl ? 0x20000010 : 4);
		break;
	case 'g':
		if (ctrl) {
			the_map_renderer().toggle_grid();
			ui::window_refresh(screen_form);
		} else if (net::current_unit()) {
			issue(0x10);
		}
		break;
	case 'i':
		if (net::current_unit()) send_command(ctrl ? 0x40000040 : 0x20000040);
		break;
	case 'j': case 'x':
		if (net::current_unit()) screen->group_move(net::current_unit(), uint8_t{ctrl});
		break;
	case 'k': case 'l': {
		Unit* u = net::current_unit();
		if (!u) break;
		int32_t capacity = civ3::scenario::unit_type(civ3::game_state, u->type)->capacity;
		if (u->has_ability(civ3::game_state, net::extra_capacity_ability) &&
		    civ3::player(civ3::game_state, u->owner)->count_wonders_with_small_flag(civ3::game_state, 4u, nullptr) > 0)
			capacity = static_cast<int32_t>(static_cast<uint32_t>(civ3::scenario::unit_type(civ3::game_state, u->type)->capacity) + 1);
		if (capacity < 1 || net::current_unit()->has_ability(civ3::game_state, net::extra_capacity_ability))
			issue(0x10000001, net::current_unit());
		else
			send_command(0x10000002);
		break;
	}
	case 'm':
		if (ctrl) ui::the_game_menu().show();
		else if (net::current_unit()) send_command(0x20000020);
		break;
	case 'n':
		if (ctrl) {
			if (net::current_unit() && strategy(net::settler_strategy)) send_command(0x40000020);
		} else if (net::current_unit()) {
			send_command(0x20000200);
		}
		break;
	case 'o':
		if (ctrl && net::current_unit()) send_command(0x20008000);
		break;
	case 'p':
		if (ctrl) screen->preferences();
		else if (net::current_unit()) {
			if (unit_class() == net::air_class) issue(0x30000010);
			else send_command(0x10000020);
		}
		break;
	case 'q':
		if (ctrl) screen->retire();
		break;
	case 'r':
		if (ctrl) {
			if (net::current_unit()) issue(0x40000008);
			break;
		}
		if (!net::current_unit()) break;
		if (unit_class() == net::air_class) {
			issue(0x30000002);
			break;
		}
		send_command(static_cast<uint8_t>(net::tile_of(net::current_unit())->has_road(civ3::game_state, 0))
		                 ? 0x20000008
		                 : 0x20000004);
		break;
	case 's':
		if (ctrl) self->MpObject::save_game();
		else if (net::current_unit() && unit_class() == net::air_class) send_command(0x30000004);
		break;
	case 't':
		if (ctrl && net::current_unit()) send_command(0x20004000);
		break;
	case 'u':
		if (!ctrl) {
			if (net::current_unit()) send_command(0x10000100);
			break;
		}
		// The run of the player's orders asked of the others, once a turn,
		// as mp_run_game asks it.
		if ((net::game_type() == 0 || net::game_type() == net::game_type_1) && !self->run_sent[civ3::screen_player()]) {
			const int32_t player = civ3::screen_player();
			net::RunGameMessage message_storage{};
			net::RunGameMessage* message = make_message<net::RunGameMessage>(message_storage);
			message->player = player;
			// The head's time overwritten with the player's mark (0x0046b466).
			message->head.time = static_cast<uint32_t>(civ3::screen_player() * 5 + 0x20d) * 2;
			send(self, message);
			self->run_sent[civ3::screen_player()] = 1;
		}
		break;
	case 'w': self->MpObject::unit_wait(); break;
	case 'y':
		if (net::current_unit()) send_command(0x40);
		break;
	}
	if (direction > 0) self->MpObject::send_battle(net::current_unit(), direction);
}

void civ3::MpObject::chat() {
	MpObject* self = this;
	// The message's place in the original's frame (0x00472603), with its
	// line's local above it, which no call is given; the calls go below.
	constexpr uint32_t line_limit = 200;
	if (self->game_end_running) return;
	void* const block = crt::operator_new(uint32_t{sizeof(GamePopup)});
	GamePopup* popup = block ? new (block) GamePopup : nullptr;
	mp_popup() = static_cast<Popup*>(popup);
	snippet_state::entered_text()[0][0] = 0;
	static_cast<Popup*>(popup)->form_set_text(static_cast<const char*>(civ3::script_path().ptr()), ::source_literals::str_mp_dialog.ptr(), int32_t{line_limit}, nullptr, 0x44u, nullptr);
	if (!static_cast<Popup*>(popup)->show(0, 0) && snippet_state::entered_text()[0][0]) {
		// The field takes line_limit characters, so the line fits the message.
		const std::string line(snippet_state::entered_text()[0].view());
		uint32_t in_game = the_game().player_bits;
		for (int32_t slot = 1; slot <= static_cast<int32_t>(mp_player::machines); ++slot) {
			// The slot's place among players 1 to 8 in the game, from 1, and
			// whether the slot's player is in it.
			int32_t place = 1;
			bool listed = false;
			for (uint32_t k = 1; k <= mp_player::machines; ++k) {
				if (!(in_game & (1u << (static_cast<uint32_t>(civ3::player(civ3::game_state, k)->id) & 31)))) continue;
				if (static_cast<int32_t>(k) == slot) {
					listed = true;
					break;
				}
				++place;
			}
			if (!listed || !self->player_marks[place]) continue;
			if (mp_player::machine_of(slot) > static_cast<int32_t>(mp_player::machines)) continue;
			if (!mp_player::record(static_cast<uint32_t>(mp_player::machine_of(slot)))->id) continue;
			const int32_t player = civ3::screen_player();
			net::ChatMessage message_storage{};
			net::ChatMessage* message = &message_storage;
			message->head.MessageHead::make(net::ChatMessage::kind, uint32_t{sizeof(net::ChatMessage)}, 0u, int32_t{net::to_all});
			message->text.assign(line);
			message->player = player;
			civ3::net::message_send(static_cast<int32_t>(static_cast<uint32_t>(mp_player::machine_of(slot))), reinterpret_cast<civ3::net::MessageHead*>(message), static_cast<uint32_t>(net::guaranteed));
			in_game = the_game().player_bits;
		}
	}
	if (popup) popup->delete_instance(1);
	mp_popup() = 0;
}

namespace civ3::net {

void player_upgrade_all_units(Player* self, int32_t type) {
	// The popup's place in the original's frame, and the frame's bottom,
	// from which its calls go.
	constexpr uint32_t upgrade_command = 0x10000100, none = 0xffffffffu;
	Popup* form = static_cast<Popup*>(ui::get_popup_form());
	// The player's units of the type that can upgrade, by the unit list's
	// ids.
	const auto each = [&](const auto& fn) {
		for (int32_t id = 0; id <= the_unit_list().last; ++id) {
			Unit* u = find_unit(&the_unit_list(), id);
			if (u && u->owner == self->id && u->type == type &&
			    u->can_perform_command(civ3::game_state, upgrade_command))
				fn(u);
		}
	};
	int32_t count = 0;
	uint32_t cost = 0;
	each([&](Unit* u) {
		++count;
		cost += static_cast<uint32_t>(u->upgrade_cost(civ3::game_state));
	});
	char* const name = civ3::the_scenario().unit_types[type].name.ptr();
	const auto not_now = [&] { return static_cast<uint8_t>(civ3::net::is_multiplayer()) ? Popup::not_now : 0u; };
	if (!count) {
		civ3::engine::text_param_string(0, name, static_cast<int32_t>(none), static_cast<int32_t>(none));
		form->form_set_text(static_cast<const char*>(civ3::script_path().ptr()), ::civ3::source_literals::str_no_units_to_upgrade_all.ptr(), -1, nullptr, not_now(), nullptr);
		form->show(0, 0);
		return;
	}
	if (static_cast<int32_t>(cost) > static_cast<int32_t>(static_cast<uint32_t>(self->gold_rest) + static_cast<uint32_t>(self->gold_key))) {
		civ3::engine::text_param_int(0, static_cast<int32_t>(cost));
		form->set_script_text(civ3::script_path().ptr(), ::civ3::source_literals::str_no_gold_to_upgrade_all.ptr(), -1, 0, not_now(), 0);
		form->show(0, 0);
		return;
	}
	ZeroFilled<GamePopup> popup_storage;
	GamePopup* popup = popup_storage.get();
	civ3::engine::text_param_string(0, name, static_cast<int32_t>(none), static_cast<int32_t>(none));
	civ3::engine::text_param_int(0, count);
	civ3::engine::text_param_int(1, static_cast<int32_t>(cost));
	static_cast<Popup*>(popup)->set_script_text(civ3::script_path().ptr(), ::civ3::source_literals::str_upgrade_all.ptr(), -1, 0, 0, 0);
	if (!static_cast<Popup*>(popup)->show(0, 0)) {
		if (civ3::net::is_multiplayer())
			the_mp_object().MpObject::send_upgrade_all(self->id, type);
		else
			player_upgrade_all(self, type);
	}
}

} // namespace civ3::net

