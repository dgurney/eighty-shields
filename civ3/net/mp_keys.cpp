// The main screen's keys in a network game (civ3/include/civ3/net/mp_keys.h).

#include "civ3/engine/timer.h"
#include "civ3/engine/snippets.h"
#include "civ3/ui/game_menu.h"
#include "civ3/ui/context_menu.h"
#include "civ3/net/screen_views.h"
#include "civ3/net/layer_globals.h"
#include "civ3/guest/bytes.h"
#include "civ3/net/multiplayer.h"
#include "civ3/guest/frame.h"
#include "civ3/source_literals.h"
#include "civ3/guest/override.h"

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
#include "civ3/ui/map_renderer.h"
#include "civ3/ui/palace_view.h"
#include "civ3/ui/popup.h"
#include "civ3/ui/victory_status.h"
#include "platform/input.h"
#include "platform/timer.h"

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
	return ((platform::input::asynchronous_key_state(0x10) >> 8) & 0xff) != 0;
}


Unit current_unit() { return {civ3::the_main_screen().current_unit().get()}; }

// The tile of the unit, by map_tile's index.
Tile tile_of(Unit u) {
	const Map map = the_map();
	const uint32_t index = (static_cast<uint32_t>(map.width() >> 1) * static_cast<uint32_t>(u.y()) + ((static_cast<uint32_t>(u.x()) & 0xffff) >> 1)) & 0xffff;
	return map::tile(map, static_cast<int32_t>(index));
}

} // namespace

void key_down(MpObject self, int32_t ch, int32_t key) {
	// The messages' place in the original's frame (the turn's end and the
	// run of the orders, 0x34 bytes each), the frame's top; the calls go
	// below it.
	constexpr uint32_t depth = sizeof(EndTurnMessageLayout);
	static_assert(sizeof(RunGameMessageLayout) == depth);
	const int32_t vk = static_cast<int32_t>(static_cast<uint32_t>(key) & ~(shift_bit | ctrl_bit));
	if (vk == 0x12 || vk == 0) return;
	const bool ctrl = static_cast<uint32_t>(key) & ctrl_bit, shift = static_cast<uint32_t>(key) & shift_bit;
	int32_t character = static_cast<int32_t>(crt::to_upper(static_cast<uint32_t>(vk >= 'A' && vk <= 'Z' ? vk : ch)));
	if (!shift) character = static_cast<int32_t>(crt::to_lower(static_cast<uint32_t>(character)));
	if (shift_down() && screens::menu_scroll().paged())
		ui::right_click_menu_flip_scroll(screens::right_click_menu().as<ContextMenu>());
	const MainScreen screen = the_main_screen();
	const Form screen_form = civ3::the_main_screen().as<Form>();
	const MainGui gui = civ3::the_main_gui();
	const Form gui_form = civ3::the_main_gui().as<Form>();
	const Game game = the_game();
if (vk == 0x1b) {
		if (civ3::net::is_multiplayer()) game.debug_bits() &= ~network_cleared;
		if ((game.debug_bits() & debug_esc) != debug_esc) {
			ui::window_refresh(screen_form);
			ui::window_refresh(gui_form);
			ui::main_screen_cancel(screen);
			return;
		}
		game.debug_bits() &= ~debug_esc;
		ui::window_refresh(screen_form);
		return;
	}
	if (self.steps_since_reset() < 2) return;
	const auto send_command = [&](uint32_t command) {
		send_unit_command(self, current_unit().id().get(), command);
	};
	const auto issue = [&](uint32_t command, gaddr<Unit> unit = nullptr) {
		ui::main_screen_issue_command(screen, command, Unit(unit));
	};
	// The turn's end sent to the host, as mp_send_end_turn sends it, where
	// this machine's player may end it: in its turn, or always in a game of
	// type 0. The Enter key's (`enter`) asks Shift or no unit selected too,
	// once the first test holds.
	const auto end_turn = [&](bool enter) {
		const int32_t type = game_type();
		if (!self.turn_begun() && type != 0) return;
		if (enter && !shift_down() && current_unit()) return;
		if (!((type != game_type_2 && self.turn_begun()) || type == 0)) return;
		if (self.waiting() || self.step() - self.end_turn_step() <= 2) return;
		self.turn_begun() = 0;
		EndTurnMessage::Layout message_storage{};
		const EndTurnMessage message = make_message<EndTurnMessage>(message_storage);
		message.player() = civ3::ui::screen_player();
		civ3::net::message_send(static_cast<int32_t>(static_cast<uint32_t>(to_host)), message.as<civ3::net::MessageHead>(), static_cast<uint32_t>(guaranteed));
		self.end_turn_step() = self.step().get();
		if (game_type() == game_type_1) ui::main_screen_select_unit(screen, Unit::none(), 0u);
	};
	int32_t direction = 0;
	switch (vk) {
	case 0x08:
		ui::units_control_toggle(gui, screen.main_gui_units_control() ^ 1);
		break;
	case 0x0d: {
		const screens::NoticePopupView notice = screens::notice_popup();
		const Window window = notice.popup().popup().form().window();
		if (engine::window_shown(window)) {
			engine::timer_stop(notice.timer());
			ui::window_close(window);
			if (const Window companion = *window.companion()) companion.close();
			notice.flags() |= 1;
		} else {
			const gaddr<Popup> active = ui::get_popup_form();
			if (engine::window_shown(Window(active.as<Window>())))
				ui::popup_reset(Popup(ui::get_popup_form()));
			else
				end_turn(true);
		}
		break;
	}
	case 0x13: send_pause(self, civ3::ui::screen_player()); break;
	case 0x21: case 0x69: direction = 1; break;
	case 0x22: case 0x63: direction = 3; break;
	case 0x23: case 0x61: direction = 5; break;
	case 0x24: case 0x67: direction = 7; break;
	case 0x25: case 0x64: direction = 6; break;
	case 0x26: case 0x68: direction = 8; break;
	case 0x27: case 0x66: direction = 2; break;
	case 0x28: case 0x62: direction = 4; break;
	case 0x2e:
		if (screen.main_gui_open()) {
			ui::main_gui_close(gui, uint8_t{0});
		} else {
			for (const Form panel : {screens::turn_panel_1(), screens::turn_panel_2(), screens::turn_panel_3()})
				panel.as<Window>().open(0);
			if (!screen.main_gui_open()) {
				screen.main_gui_open() = 1;
				gui.as<::civ3::Window>().refresh();
			} else {
				ui::window_open(gui.as<Window>(), 0u);
			}
		}
		break;
	case 0x70: case 0x71: case 0x72: case 0x73: case 0x74: case 0x75:
		ui::advisors_open(screens::advisors(), vk - 0x70);
		break;
	case 0x76: ui::wonders_screen_show(screens::wonders_screen()); break;
	case 0x77: ui::victory_status_show(screens::victory_status()); break;
	case 0x78:
		ui::palace_view_show(screens::palace_view(), the_palaces()[civ3::ui::screen_player()]);
		break;
	case 0x79: ui::spaceship_screen_update(screens::spaceship_screen(), false); break;
	case 0x7a: ui::demographics_show(screens::demographics()); break;
	}
	const auto strategy = [&](uint32_t bit) { return (civ3::scenario::unit_type(current_unit().type()).ai_strategies() >> bit) & 1; };
	const auto unit_class = [&] { return civ3::scenario::unit_type(current_unit().type()).unit_class().get(); };
	const auto capital = [&] { return find_city(the_city_list(), civ3::player(civ3::ui::screen_player()).capital()); };
	const auto civilopedia = [&] {
		const Civilopedia pedia = screens::civilopedia();
		ui::civilopedia_show_entry(pedia, ui::civilopedia_link(pedia, 0, 0xd), uint8_t{1});
	};
	switch (character) {
	case ' ':
		if (ui::main_screen_end_mode(screen)) {
			ui::main_screen_set_mode(screen, 0, -1);
			net_globals::map_redraw() = 1;
		}
		if (current_unit()) send_command(1);
		else end_turn(false);
		break;
	case '+': case '=': case '-': case '_': {
		const int32_t speed = screen.scroll_speed() + (character == '+' || character == '=' ? 1 : -1);
		screen.scroll_speed() = speed < 0 ? 0 : speed > 2 ? 2 : speed;
		break;
	}
	case ',': ui::main_screen_zoom_key(screen, 1u, 0); break;
	case '.': ui::main_screen_zoom_key(screen, 0u, 0); break;
	case '<': ui::main_screen_zoom_key(screen, 1u, 1); break;
	case '>': ui::main_screen_zoom_key(screen, 0u, 1); break;
	case 'A':
		if (current_unit() && strategy(settler_strategy)) send_command(ctrl ? 0x20002000 : 0x40000800);
		break;
	case 'B': case 'b': {
		if (ctrl) {
			issue(0x40000004);
			break;
		}
		if (!current_unit()) break;
		const uint32_t strategies = civ3::scenario::unit_type(current_unit().type()).ai_strategies();
		if ((strategies >> founder_strategy) & 1) {
			if (tile::has_city(tile_of(current_unit()))) {
				send_command(0x20001000);
			} else if (may_act(self) && !self.paused() && self.steps_since_reset() > 3 &&
			           !holds_unit(self, current_unit()) &&
			           units::can_perform_command(current_unit(), 0x20000002u)) {
				const Unit u = current_unit();
				const uint32_t now = platform::timer::milliseconds();
				queue_animation(the_mp_object(), u, build_city_animation, -1, uint8_t{0}, 0, -1, -1, uint8_t{0}, now, -1);
			}
		} else if ((strategies >> settler_strategy) & 1) {
			send_command(tile::has_city(tile_of(current_unit())) ? 0x20001000 : 0x20000001);
		} else if ((strategies >> worker_strategy) & 1) {
			send_command(0x10000040);
		} else if (civ3::scenario::unit_type(current_unit().type()).unit_class() == air_class) {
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
		if (!current_unit()) break;
		const Tile tile = tile_of(current_unit());
		if (static_cast<uint8_t>(tile.has_pollution_or_craters(0))) {
			send_command(0x20000400);
		} else if (static_cast<uint32_t>(tile.terrain_type()) == 7) {
			send_command(0x20000080);
		} else if (static_cast<uint32_t>(tile.terrain_type()) == 8 ||
		           static_cast<uint32_t>(tile.terrain_type()) == 9) {
			send_command(0x20000100);
		}
		break;
	}
	case 'D':
		if (ctrl || !current_unit() || !strategy(settler_strategy))
			ui::diplomacy_form_do_diplomacy(screens::diplomacy_form(), -1, 0, -1, uint8_t{1}, uint8_t{0}, uint8_t{0}, TripleList::none(), TripleList::none());
		else
			send_command(0x40000200);
		break;
	case 'E':
		if (capital()) ui::espionage_screen_open(screens::espionage_screen(), -1);
		break;
	case 'F':
		if (current_unit() && strategy(settler_strategy)) send_command(0x40000080);
		break;
	case 'G':
		if (ctrl) issue(0x40008000);
		else main_screen::confirm_revolution(screen.ptr());
		break;
	case 'H': case 'h':
		if (ctrl) {
			if (current_unit()) send_command(0x10000080);
		} else if (const City city = capital()) {
			ui::main_screen_center_on(screen, city.x(), city.y(), 0, 0, uint8_t{0});
		}
		break;
	case 'I':
		if (current_unit()) send_command(ctrl ? 0x40004000 : 0x40000400);
		break;
	case 'L': ui::main_screen_cities_popup(screen); break;
	case 'M':
		if (ctrl) ui::main_screen_toggle_clean_map(screen);
		else ui::main_screen_m_key(screen);
		break;
	case 'N':
		if (ctrl) ui::main_screen_clean_map_popup(screen);
		else issue(0x40010000);
		break;
	case 'P':
		if (!current_unit()) break;
		if (strategy(settler_strategy)) send_command(0x40000200);
		else if (unit_class() == air_class) issue(0x40002000);
		else send_command(0x10000008);
		break;
	case 'Q':
		if (ctrl) ui::main_screen_leave(screen);
		break;
	case 'R':
		if (ctrl) {
			if (current_unit()) issue(0x40000010);
		} else if (current_unit()) {
			if (unit_class() == air_class) issue(0x30000008);
			else send_command(0x20000008);
		}
		break;
	case 'S':
		if (current_unit()) send_command(0x10000200);
		break;
	case 'T':
		if (current_unit()) issue(0x10000004);
		break;
	case 'U':
		if (current_unit())
			player_upgrade_all_units(civ3::player(civ3::ui::screen_player()), current_unit().type().get());
		break;
	case 'W':
		if (current_unit() && strategy(settler_strategy)) send_command(0x40000100);
		break;
	case 'X': ui::message_log_jump(gui); break;
	case 'Y':
		if (current_unit()) send_command(0x40000001);
		break;
	case 'Z': case 'z': ui::main_screen_toggle_zoom(screen); break;
	case '[': ui::main_screen_bracket_key(screen, 1u, 0); break;
	case ']': ui::main_screen_bracket_key(screen, 0u, 0); break;
	case '{': ui::main_screen_bracket_key(screen, 1u, 1); break;
	case '}': ui::main_screen_bracket_key(screen, 0u, 1); break;
	case '`': case '~': chat(self); break;
	case 'a':
		if (!current_unit()) break;
		if (strategy(settler_strategy)) send_command(0x20000800);
		else issue(0x10000020);
		break;
	case 'c':
		if (ctrl) civilopedia();
		else if (current_unit())
			ui::main_screen_center_on(screen, current_unit().x(), current_unit().y(), 0, 0, uint8_t{0});
		break;
	case 'd': {
		const Unit u = current_unit();
		if (u && ui::main_screen_confirm_disband(screen, u))
			send_unit_command(self, u.id().get(), 8u);
		break;
	}
	case 'e':
		if (current_unit()) send_command(0x20);
		break;
	case 'f':
		if (current_unit()) send_command(ctrl ? 0x20000010 : 4);
		break;
	case 'g':
		if (ctrl) {
			screens::map_renderer().toggle_grid();
			ui::window_refresh(screen_form);
		} else if (current_unit()) {
			issue(0x10);
		}
		break;
	case 'i':
		if (current_unit()) send_command(ctrl ? 0x40000040 : 0x20000040);
		break;
	case 'j': case 'x':
		if (current_unit()) ui::main_screen_group_move(screen, current_unit(), uint8_t{ctrl});
		break;
	case 'k': case 'l': {
		const Unit u = current_unit();
		if (!u) break;
		int32_t capacity = civ3::scenario::unit_type(u.type()).capacity();
		if (units::has_ability(u, extra_capacity_ability) &&
		    players::count_wonders_with_small_flag(civ3::player(u.owner()), 4u, City::none()) > 0)
			capacity = static_cast<int32_t>(static_cast<uint32_t>(civ3::scenario::unit_type(u.type()).capacity()) + 1);
		if (capacity < 1 || units::has_ability(current_unit(), extra_capacity_ability))
			issue(0x10000001, current_unit().ptr());
		else
			send_command(0x10000002);
		break;
	}
	case 'm':
		if (ctrl) civ3::ui::game_menu_show(civ3::ui::the_game_menu());
		else if (current_unit()) send_command(0x20000020);
		break;
	case 'n':
		if (ctrl) {
			if (current_unit() && strategy(settler_strategy)) send_command(0x40000020);
		} else if (current_unit()) {
			send_command(0x20000200);
		}
		break;
	case 'o':
		if (ctrl && current_unit()) send_command(0x20008000);
		break;
	case 'p':
		if (ctrl) ui::main_screen_preferences(screen);
		else if (current_unit()) {
			if (unit_class() == air_class) issue(0x30000010);
			else send_command(0x10000020);
		}
		break;
	case 'q':
		if (ctrl) main_screen::retire(screen);
		break;
	case 'r':
		if (ctrl) {
			if (current_unit()) issue(0x40000008);
			break;
		}
		if (!current_unit()) break;
		if (unit_class() == air_class) {
			issue(0x30000002);
			break;
		}
		send_command(static_cast<uint8_t>(tile_of(current_unit()).has_road(0))
		                 ? 0x20000008
		                 : 0x20000004);
		break;
	case 's':
		if (ctrl) save_game(self);
		else if (current_unit() && unit_class() == air_class) send_command(0x30000004);
		break;
	case 't':
		if (ctrl && current_unit()) send_command(0x20004000);
		break;
	case 'u':
		if (!ctrl) {
			if (current_unit()) send_command(0x10000100);
			break;
		}
		// The run of the player's orders asked of the others, once a turn,
		// as mp_run_game asks it.
		if ((game_type() == 0 || game_type() == game_type_1) && !self.run_sent()[civ3::ui::screen_player()]) {
			const int32_t player = civ3::ui::screen_player();
			RunGameMessage::Layout message_storage{};
			const RunGameMessage message = make_message<RunGameMessage>(message_storage);
			message.player() = player;
			// The head's time overwritten with the player's mark (0x0046b466).
			message.head().time() = static_cast<uint32_t>(civ3::ui::screen_player() * 5 + 0x20d) * 2;
			send(self, message);
			self.run_sent()[civ3::ui::screen_player()] = 1;
		}
		break;
	case 'w': unit_wait(self); break;
	case 'y':
		if (current_unit()) send_command(0x40);
		break;
	}
	if (direction > 0) send_battle(self, current_unit(), direction);
}

void chat(MpObject self) {
	// The message's place in the original's frame (0x00472603), with its
	// line's local above it, which no call is given; the calls go below.
	constexpr uint32_t line_limit = 200;
	if (self.game_end_running()) return;
	const GamePopup popup = GamePopup(crt::operator_new(uint32_t{sizeof(GamePopupLayout)}).as<GamePopup>());
	if (popup) ui::construct_game_popup(popup);
	net_globals::mp_popup().set(popup.ptr());
	civ3::entered_text().bytes()[0] = 0;
	ui::popup_form_set_text(popup.as<Popup>(), civ3::script_path().ptr().as<const char>(), ::source_literals::str_mp_dialog.ptr().as<const char>(), int32_t{line_limit}, nullptr, 0x44u, nullptr);
	if (!ui::popup_show(popup.as<Popup>(), 0, 0) && civ3::entered_text().bytes()[0]) {
		const std::string line(civ3::bytes_of(civ3::entered_text()).str().data());
		uint32_t in_game = the_game().player_bits();
		for (int32_t slot = 1; slot <= static_cast<int32_t>(mp_player::machines); ++slot) {
			// The slot's place among players 1 to 8 in the game, from 1, and
			// whether the slot's player is in it.
			int32_t place = 1;
			bool listed = false;
			for (uint32_t k = 1; k <= mp_player::machines; ++k) {
				if (!(in_game & (1u << (static_cast<uint32_t>(civ3::player(k).id()) & 31)))) continue;
				if (static_cast<int32_t>(k) == slot) {
					listed = true;
					break;
				}
				++place;
			}
			if (!listed || !self.player_marks()[place]) continue;
			if (mp_player::machine_of(slot) > static_cast<int32_t>(mp_player::machines)) continue;
			if (!mp_player::record(static_cast<uint32_t>(mp_player::machine_of(slot))).id()) continue;
			const int32_t player = civ3::ui::screen_player();
			civ3::storage_t<ChatMessage> message_storage{};
			const ChatMessage message = civ3::local_view<ChatMessage>(message_storage);
			message_make(message.head(), ChatMessage::kind, uint32_t{sizeof(ChatMessageLayout)}, 0u, int32_t{to_all});
			civ3::bytes_of(message.text()).strcpy(line.c_str());
			message.player() = player;
			civ3::net::message_send(static_cast<int32_t>(static_cast<uint32_t>(mp_player::machine_of(slot))), message.as<civ3::net::MessageHead>(), static_cast<uint32_t>(guaranteed));
			in_game = the_game().player_bits();
		}
	}
	if (popup) popup.popup().delete_popup(1);
	net_globals::mp_popup().set(0);
}

namespace {

// The popup's destructor, as player_upgrade_all_units inlines it: each
// member a level.

} // namespace

void player_upgrade_all_units(Player self, int32_t type) {
	// The popup's place in the original's frame, and the frame's bottom,
	// from which its calls go.
	constexpr uint32_t upgrade_command = 0x10000100, none = 0xffffffffu;
	const Popup form = Popup(ui::get_popup_form());
	// The player's units of the type that can upgrade, by the unit list's
	// ids.
	const auto each = [&](const auto& fn) {
		for (int32_t id = 0; id <= the_unit_list().last(); ++id) {
			const Unit u = find_unit(the_unit_list(), id);
			if (u && u.owner() == self.id() && u.type() == type &&
			    units::can_perform_command(u, upgrade_command))
				fn(u);
		}
	};
	int32_t count = 0;
	uint32_t cost = 0;
	each([&](Unit u) {
		++count;
		cost += static_cast<uint32_t>(units::upgrade_cost(u));
	});
	const gaddr<char> name = civ3::the_scenario().unit_types()[type].name().ptr();
	const auto not_now = [&] { return static_cast<uint8_t>(civ3::net::is_multiplayer()) ? Popup::not_now : 0u; };
	if (!count) {
		civ3::engine::text_param_string(0, name, static_cast<int32_t>(none), static_cast<int32_t>(none));
		ui::popup_form_set_text(form, civ3::script_path().ptr().as<const char>(), ::civ3::source_literals::str_no_units_to_upgrade_all.ptr().as<const char>(), -1, nullptr, not_now(), nullptr);
		ui::popup_show(form, 0, 0);
		return;
	}
	if (static_cast<int32_t>(cost) > static_cast<int32_t>(static_cast<uint32_t>(self.gold_rest()) + static_cast<uint32_t>(self.gold_key()))) {
		civ3::engine::text_param_int(0, static_cast<int32_t>(cost));
		form.set_script_text(civ3::script_path().ptr(), ::civ3::source_literals::str_no_gold_to_upgrade_all.ptr(), -1, 0, not_now(), 0);
		ui::popup_show(form, 0, 0);
		return;
	}
	civ3::storage_t<GamePopup> popup_storage{};
	const GamePopup popup = civ3::local_view<GamePopup>(popup_storage);
	ui::construct_game_popup(popup);
	civ3::engine::text_param_string(0, name, static_cast<int32_t>(none), static_cast<int32_t>(none));
	civ3::engine::text_param_int(0, count);
	civ3::engine::text_param_int(1, static_cast<int32_t>(cost));
	popup.as<Popup>().set_script_text(civ3::script_path().ptr(), ::civ3::source_literals::str_upgrade_all.ptr(), -1, 0, 0, 0);
	if (!ui::popup_show(popup.as<Popup>(), 0, 0)) {
		if (civ3::net::is_multiplayer())
			send_upgrade_all(the_mp_object(), self.id().get(), type);
		else
			player_upgrade_all(self, type);
	}
	ui::game_popup_destruct(popup);
}

} // namespace civ3::net

