// The main screen's interface (C3X's Main_GUI;
// civ3/include/civ3/ui/main_screen.h): its unit command buttons, set up
// for the selected unit, what its buttons do, and a click on the unit's
// status panel.
//
// Its colours are RGB555's: the originals ask jgl's IsRGB565 (slot 0xb4) for
// each, even for black, which answers 0 (jgl/include/jgl/surface.h,
// SurfaceFormat).

#include "civ3/ui/native/main_screen_ends.h"
#include "civ3/game/biq/terrain.h"
#include "civ3/game/native/game_start.h"
#include "civ3/ui/native/button_input.h"
#include "civ3/engine/native/window_layout.h"
#include "civ3/engine/native/feedback.h"
#include "civ3/engine/native/text_alignment.h"
#include "civ3/engine/native/text_flow.h"
#include "civ3/engine/native/text_markup.h"
#include "civ3/engine/native/window_redraw.h"
#include "civ3/ui/native/popup_setters.h"
#include "civ3/net/screen_views.h"
#include "civ3/net/layer_globals.h"
#include "civ3/engine/window_graphics.h"
#include "civ3/engine/window_state.h"
#include "civ3/guest/bytes.h"
#include "civ3/guest/frame.h"
#include "civ3/ui/animator.h"
#include "civ3/engine/native/drawing.h"
#include "civ3/engine/native/form_fill.h"
#include "civ3/engine/native/form.h"
#include "civ3/engine/native/message_pump.h"
#include "civ3/engine/native/progress_window.h"
#include "civ3/engine/native/snippets.h"
#include "civ3/engine/native/sprites.h"
#include "civ3/engine/native/surface_drawing.h"
#include "civ3/engine/native/text_fields.h"
#include "civ3/engine/native/timer.h"
#include "civ3/engine/native/window_create.h"
#include "civ3/engine/native/window_helpers.h"
#include "civ3/engine/native/window_manager.h"
#include "civ3/engine/native/window_tooltip.h"
#include "civ3/game/audio.h"
#include "civ3/game/clamp.h"
#include "civ3/game/native/dates.h"
#include "civ3/ui/native/advisors_form.h"
#include "civ3/ui/native/game_menu.h"
#include "civ3/ui/native/ui_styles.h"
#include "civ3/engine/files.h"
#include "civ3/net/multiplayer.h"
#include "civ3/ui/native/game_popup_slots.h"
#include "civ3/game/labels.h"
#include "civ3/ui/native/main_gui.h"
#include "civ3/crt/runtime.h"
#include "civ3/ui/advisor_espionage.h"
#include "civ3/ui/advisor_spaceship.h"
#include "civ3/ui/advisors_form.h"
#include "civ3/ui/civilopedia.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/diplomacy_form.h"
#include "civ3/game/scenario.h"
#include "civ3/source_literals.h"
#include "civ3/ui/source_literals.h"
#include "civ3/guest/override.h"

namespace {
namespace source_literals {

CIV3_LITERAL(interface_box_layout, int32_t[49], {
	-5, 0, 294, 276, 2, 2, 0, 5, 0, 281, 131, 0,
	2, 0, 0, -50, 440, 64, 1, 2, 0, -25, 0, 64,
	440, 2, 1, 0, 0, 100, 300, 300, 0, 0, 0, 0,
	12, 470, 224, 2, 0, 0, 0, 0, 284, 121, 0, 0,
	1111490560
});
CIV3_STRING(str_captive, "!!!");
CIV3_STRING(str_dashes, " -- ");
CIV3_STRING(str_dot_space, ". ");
CIV3_STRING(str_ellipsis_close_paren, "...)");
CIV3_STRING(str_ellipsis_colon, "...: ");
CIV3_STRING(str_menu_main, "MENU_Main");
CIV3_STRING(str_space_open_paren, " (");

} // namespace source_literals
} // namespace

#include "platform/timer.h"
#include "platform/input.h"
#include <algorithm>
#include <array>
#include <cstring>
#include <string>

#include "civ3/game/biq/building.h"
#include "civ3/game/biq/civilization.h"
#include "civ3/game/biq/experience.h"
#include "civ3/game/biq/government.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/game.h"
#include "civ3/game/id_list.h"
#include "civ3/game/map.h"
#include "civ3/net/mp_object.h"
#include "civ3/game/palace.h"
#include "civ3/game/player.h"
#include "civ3/game/unit.h"
#include "civ3/crt/strings.h"
#include "civ3/engine/audio.h"
#include "civ3/net/mp_queries.h"
#include "civ3/net/mp_screens.h"
#include "civ3/net/senders.h"
#include "civ3/ui/interface_art.h"
#include "civ3/ui/main_screen.h"
#include "civ3/ui/map_view.h"
#include "civ3/ui/palace_view.h"
#include "civ3/ui/popup.h"
#include "civ3/ui/screen_lifetimes.h"
#include "civ3/ui/unit_draw.h"
#include "civ3/ui/victory_status.h"


namespace civ3::ui {

namespace {

CIV3_GLOBAL(hud_unit_icons, unit_icons, gaddr<Sprite>);
CIV3_GLOBAL(hud_advisor_sprites, advisor_sprites, embed<Sprite>[96]);
CIV3_GLOBAL(hud_player_palettes, player_palettes, gaddr<Palette>[32]);
CIV3_GLOBAL(hud_marks, mp_player_marks, uint8_t[9]);
CIV3_GLOBAL(hud_turn_done, mp_turn_done, uint8_t[9]);
CIV3_GLOBAL(hud_game_type, mp_game_type, int32_t);
CIV3_GLOBAL(hud_waiting, mp_waiting, uint8_t);
CIV3_GLOBAL(hud_turn_player, mp_turn_player, int32_t);
CIV3_GLOBAL(hud_paused, mp_paused, uint8_t);
CIV3_GLOBAL(turns_left_shown, turns_left_shown, uint8_t);
CIV3_GLOBAL(hud_last_text_x, last_text_x, int32_t);
CIV3_GLOBAL(hud_interface_sounds, interface_sounds, embed<SoundProxy>[5]);
CIV3_GLOBAL(hud_interface_frame, interface_frame, uint32_t[10]);

[[maybe_unused]] uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

bool multiplayer(rc::Cpu& c) { return static_cast<uint8_t>(civ3::direct<civ3::net::is_multiplayer>(c)) != 0; }

// The status panel's idiv, which traps as the original's does.
int32_t divide(rc::Cpu& c, int32_t a, int32_t b) {
	if (b == 0 || (a == INT32_MIN && b == -1)) divide_error(c, "main_gui_click_status_panel");
	return a / b;
}

int32_t screen_player(const rc::Cpu& c) { return civ3::the_main_screen(c).screen_player(); }

const MainScreen the_screen(rc::Cpu& c) { return {c, civ3::the_main_screen(c).addr}; }

Unit screen_unit(rc::Cpu& c) { return {c, civ3::the_main_screen(c).current_unit().get()}; }

// The command of the command button of `index`, the original's index of
// the 42 unchecked.
uint32_t button_command(rc::Cpu&, MainGui self, int32_t index) {
	return self.command_buttons()[u32(index)].command();
}

// The commands that a network game's button issues as it does outside one,
// those whose target the player picks on the map and such.
constexpr uint32_t issued_alike[] = {0x10, 0x10000010, 0x10000020, 0x40000008, 0x40000010, 0x40000004, 0x40000002,
                                     0x40001000, 0x40002000, 0x30000002, 0x30000008, 0x40010000, 0x40008000,
                                     0x30000001, 0x10000004, 0x30000010, 0x10000001};

// A button's pictures, the interface's sprites of `first` and the two
// after it, and its alpha's.
void set_images(const MainGui& self, const Button& b, uint32_t first, uint32_t alpha) {
	for (uint32_t k = 0; k < 3; ++k) b.images()[k] = self.image(first + k);
	b.alpha() = self.image(alpha);
}

// The advisors' field that holds a key they were left with, which the
// button posts to the window again.

} // namespace

void main_gui_button_press(rc::Cpu& c, MainGui self, int32_t button) {
	const MainScreen screen = the_screen(c);
	const auto refresh = [&](const Button& b) { ::civ3::Window(c, b.addr).refresh_at(c, 0); };
	if (button < MainGui::first_button) {
		civ3::direct<civ3::engine::tooltip_hide>(c);
		civ3::direct<civ3::engine::timer_reset>(c, self.timer());
		if (!multiplayer(c)) {
			direct<main_screen_issue_command>(c, screen, button_command(c, self, button), Unit(c, 0));
			return;
		}
		const Unit unit = screen_unit(c);
		if (!unit) return;
		const uint32_t command = button_command(c, self, button);
		for (const uint32_t alike : issued_alike) {
			if (command == alike) {
				direct<main_screen_issue_command>(c, screen, command, unit);
				return;
			}
		}
		if (command == 8) {
			if (civ3::direct<civ3::ui::main_screen_confirm_disband>(c,
				civ3::MainScreen(c, screen.addr), civ3::Unit(c, unit.addr)))
				direct<net::send_unit_command>(c, the_mp_object(c), unit.id(), command);
		} else if (command == 0x20000002) {
			direct<net::queue_build_city>(c, the_mp_object(c));
		} else if (command == 2) {
			direct<net::unit_wait>(c, the_mp_object(c));
		} else {
			direct<net::send_unit_command>(c, the_mp_object(c), unit.id(), command);
		}
		return;
	}
	switch (button - MainGui::first_button) {
	case 0: {
		// The map's navigator between its two kinds [guess: political and
		// physical], redrawn, and its button's text and tooltip.
		const uint32_t navigator = self.navigator().addr, rect = self.navigator_rect().addr;
		direct<navigator_toggle>(c, MapView(c, navigator));
		direct<map_view_draw>(c, MapView(c, navigator), self.form().surface().addr, UiRect(c, rect), 1);
		civ3::direct<civ3::engine::window_redraw_rect>(c, self.form(), civ3::UiRect(c, rect), 0);
		const bool first = MapView(c, navigator).shown() == MapView(c, navigator).territory().addr;
		const Button b = self.map_button();
		direct<button_set_text>(c, b.control(), self.labels()[first ? 0 : 1].addr);
		direct<button_set_tooltip>(c, b, gaddr<const char>(self.labels()[first ? 8 : 9].addr));
		refresh(b);
		return;
	}
	case 1:
		civ3::direct<civ3::ui::diplomacy_form_do_diplomacy>(c, civ3::the_diplomacy_form(c),
			static_cast<int32_t>(0xffffffff), 0, static_cast<int32_t>(0xffffffff), 1, 0, 0, 0, 0);
		return;
	case 2: civ3::direct<civ3::ui::espionage_screen_open>(c, net::screens::espionage_screen(c).addr,
		static_cast<int32_t>(0xffffffff)); return;
	case 3:
		if (!civ3::the_scenario(c).game_setup().unknown_1a72())
			direct<palace_view_show>(c, net::screens::palace_view(c),
			                         the_palaces(c)[u32(the_main_screen(c).screen_player())]);
		return;
	case 4: direct<victory_status_show>(c, net::screens::victory_status(c)); return;
	case 5: civ3::direct<civ3::ui::spaceship_screen_update>(c, net::screens::spaceship_screen(c), false); return;
	case 6: direct<game::game_start_single>(c); return;
	case 7: civ3::direct<civ3::ui::game_menu_show>(c, civ3::ui::the_game_menu(c)); return;
	case 8: civ3::direct<civ3::ui::civilopedia_open>(c, civ3::the_civilopedia(c),
		::source_literals::str_menu_main.ptr().addr, 1); return;
	case 9: {
		// The advisors, modal; a key they ended with is posted to the
		// window again.
		const uint32_t advisors = civ3::the_advisors(c).addr;
		Field<int32_t> key = civ3::the_advisors(c).key_after();
		key = 0;
		direct<window_open>(c, Window(c, advisors), 0u);
		civ3::direct<civ3::ui::advisors_refresh>(c, civ3::AdvisorsForm(c, advisors));
		civ3::direct<civ3::ui::close_popups>(c, false);
		::civ3::Window(c, advisors).run_at(c, 0, 0, 0, 0);
		if (const uint32_t k = key) {
			const uint32_t window = JglObject(c, jgl_object_ptr(c).get()).window_handle(c);
			platform::timer::post(c, window, 0x100, k, 0);
			key = 0;
		}
		return;
	}
	case 10:
		civ3::direct<civ3::ui::main_screen_zoom_key>(c, civ3::MainScreen(c, screen.addr), 1, self.city_mode());
		return;
	case 11: {
		int32_t mode = self.city_mode();
		self.city_mode() = mode == 0;
		mode = self.city_mode();
		const Button b = self.navigator_buttons()[1];
		set_images(self, b, mode ? 27 : 23, mode ? 30 : 26);
		direct<button_set_tooltip>(c, b, gaddr<const char>(self.labels()[mode ? 0x17 : 0x16].addr));
		refresh(b);
		return;
	}
	case 12:
		civ3::direct<civ3::ui::main_screen_zoom_key>(c, civ3::MainScreen(c, screen.addr), 0, self.city_mode());
		return;
	case 13:
		civ3::direct<civ3::ui::main_screen_bracket_key>(c, civ3::MainScreen(c, screen.addr), 1, self.unit_mode());
		return;
	case 14: {
		int32_t mode = self.unit_mode();
		self.unit_mode() = mode == 0;
		mode = self.unit_mode();
		const Button b = self.navigator_buttons()[4];
		set_images(self, b, mode ? 35 : 31, mode ? 38 : 34);
		direct<button_set_tooltip>(c, b, gaddr<const char>(self.labels()[mode ? 0x13 : 0x12].addr));
		refresh(b);
		return;
	}
	case 15:
		civ3::direct<civ3::ui::main_screen_bracket_key>(c, civ3::MainScreen(c, screen.addr), 0, self.unit_mode());
		return;
	case 16:
	case 17: {
		// The group's move, of all its units or of those like the unit
		// only: the two buttons' pictures show which.
		if (!screen_unit(c)) return;
		const bool like = button - MainGui::first_button == 17;
		self.like_units() = like;
		const Button group = self.navigator_buttons()[6], same = self.navigator_buttons()[7];
		for (uint32_t k = 0; k < 3; ++k) group.images()[k] = self.image(like ? 15 + k : 17);
		group.alpha() = self.image(18);
		refresh(group);
		for (uint32_t k = 0; k < 3; ++k) same.images()[k] = self.image(like ? 21 : 19 + k);
		same.alpha() = self.image(22);
		refresh(same);
		direct<main_screen_group_move>(c, screen, screen_unit(c), static_cast<uint8_t>(like));
		return;
	}
	default: return;
	}
}

// The group's moves' two buttons back to their own pictures, the like
// units' first, each refreshed (the group's a tail call), and the group's
// move of a type undone (-1).
void main_gui_reset_group_buttons(rc::Cpu& c, MainGui self) {
	self.like_units() = -1;
	const Button group = self.navigator_buttons()[6], same = self.navigator_buttons()[7];
	for (uint32_t k = 0; k < 3; ++k) same.images()[k] = self.image(19 + k);
	same.alpha() = self.image(22);
	::civ3::Window(c, same.addr).refresh_at(c, 4);
	for (uint32_t k = 0; k < 3; ++k) group.images()[k] = self.image(15 + k);
	group.alpha() = self.image(18);
	::civ3::Window(c, group.addr).refresh_at(c, 0);
}

// (0x00550930) The command of word `w` (its top four bits) and of bit
// index `k` in it, as its buttons are set up: 7 of word 0, 13 of word 1, 17
// of words 2 and 4 and 5 of word 3, each its own bit but word 1's last
// three (0x8000, 0x100000 and 0x200000); 0 past them or for another word.
// Its callers count k up from 0.
uint32_t main_gui_command_at(rc::Cpu&, MainGui, uint32_t w, int32_t k) {
	static constexpr uint32_t word1[13] = {0x10000001, 0x10000002, 0x10000004, 0x10000008, 0x10000010,
	                                       0x10000020, 0x10000040, 0x10000080, 0x10000100, 0x10000200,
	                                       0x10008000, 0x10100000, 0x10200000};
	static constexpr uint32_t count[5] = {7, 13, 17, 5, 17};
	if (w > 4 || u32(k) >= count[w]) return 0;
	return w == 1 ? word1[k] : w << 28 | 1u << k;
}

// (0x005559e0) The tooltip of the command button of `slot`, in temp_str:
// its text (its text's index among the texts from 0x4258); the upgrade's
// with " ", a label (0xf7), " " and the name of the type the selected unit
// would upgrade to; a worker job's with " (", the turns the selected unit
// would take on it and "turn" or "turns" (labels 0xdb and 0xdc), and ")".
uint32_t main_gui_command_tooltip(rc::Cpu& c, MainGui self, int32_t slot) {
	constexpr uint32_t depth = 0x60;
	const CommandButton cb = self.command_buttons()[u32(slot)];
	std::string s((Bytes(c, self.loaded_player_list_parts().addr) + 0x104 * u32(cb.text())).str());
	const auto label = [&](uint32_t k) {
		const uint32_t at = civ3::direct_at<civ3::engine::text_buffer_check_ptr>(c, depth,
			civ3::StringPool(c, civ3::the_text_buffer(c).addr), civ3::text_labels(c)[k].get()).addr;
		return std::string(Bytes(c, at).str());
	};
	const auto done = [&] {
		Bytes(c, temp_str(c).addr).copy(s.c_str(), s.size() + 1);
		return civ3::temp_str(c).addr;
	};
	const uint32_t command = cb.command();
	if (command == 0x10000100) {
		s += " " + label(0xf7) + " ";
		const int32_t type = direct_at<units::upgrade_type>(c, depth, screen_unit(c));
		s += Bytes(c, the_scenario(c).unit_types()[u32(type)].name().addr).str();
		return done();
	}
	// The worker jobs' commands, by the job their turns are of.
	static constexpr std::pair<uint32_t, int32_t> jobs[] = {
	    {0x20000020, 0}, {0x20000040, 1}, {0x20000010, 2}, {0x20000004, 3}, {0x20000008, 4}, {0x20000200, 5}, {0x20000080, 6},
	    {0x20000100, 7}, {0x20000400, 8}, {0x20002000, 9}, {0x20004000, 10}, {0x20008000, 11}, {0x20010000, 12}};
	const auto job = std::find_if(std::begin(jobs), std::end(jobs), [&](const auto& j) { return j.first == command; });
	if (job == std::end(jobs)) return done();
	s += " (";
	const auto turns = civ3::direct_at<civ3::units::job_turns_left>(c, depth,
		civ3::Unit(c, screen_unit(c).addr), job->second);
	s += std::to_string(turns);
	s += label(turns != 1 ? 0xdc : 0xdb);
	s += ")";
	return done();
}

void main_gui_set_up_command_buttons(rc::Cpu& c, MainGui self) {
	for (uint32_t k = 0; k < 42; ++k) ::civ3::Window(c, self.command_buttons()[k].button().addr).close_at(c, 0);
	const Unit unit = screen_unit(c);
	if (!unit) return;
	const biq::UnitType type = civ3::the_scenario(c).unit_types()[u32(unit.type())];
	const auto word = [&](uint32_t w) { return type.actions()[w] & biq::UnitType::action_bits; };
	// The unit's type has the command and the unit can carry it out now.
	const auto offered = [&](uint32_t command) {
		const uint32_t w = type.actions()[(command >> 28)].get();
		return (w & command & biq::UnitType::action_bits) && direct<units::can_perform_command>(c, unit, command);
	};
	const auto command_at = [&](uint32_t w, int32_t k) {
		return direct<main_gui_command_at>(c, self, w, k);
	};
	const bool all_orders = (the_game(c).preferences() & 0x10000000) != 0;
	const auto mix = [&](uint32_t bit) { return all_orders && (type.actions()[biq::UnitType::actions_mix] & bit); };
	// The buttons go in three rows of 14, the bottom one's from 0x1c, each
	// row's centred; a command's text and pictures are by its index among
	// all 59 (CommandButton::text).
	const auto place = [&](int32_t slot, uint32_t command, uint32_t index) {
		const CommandButton cb = self.command_buttons()[u32(slot)];
		const Button b = cb.button();
		cb.command() = command;
		cb.text() = static_cast<int32_t>(index + 6);
		b.images()[0] = self.image(MainGui::command_images + index);
		b.images()[1] = self.image(MainGui::command_images + MainGui::command_row + index);
		b.images()[2] = self.image(MainGui::command_images + 2 * MainGui::command_row + index);
		b.alpha() = self.image(MainGui::alpha_image);
		b.unknown_664() = civ3::the_main_screen(c).surface().addr;
		const uint32_t tip = direct<main_gui_command_tooltip>(c, self, slot);
		direct<button_set_tooltip>(c, b, gaddr<const char>(tip));
		b.unknown_630() = 0;
		::civ3::Window(c, b.addr).open_at(c, 0, 0);
	};
	const auto start = [](int32_t n, int32_t row) {
		const int32_t at = (0xe - n) / 2 + row;
		return at < row + 1 ? row : at;
	};
	// The bottom row: the orders, and the sentry's wait of the mix.
	int32_t n = 0;
	if (word(biq::UnitType::orders))
		for (int32_t k = 0; k < 7; ++k)
			if (offered(1u << k)) ++n;
	if (mix(1) && direct<units::can_perform_command>(c, unit, 0x40000001)) ++n;
	int32_t slot = start(n, 0x1c);
	if (word(biq::UnitType::orders))
		for (uint32_t k = 0; k < 7; ++k)
			if (offered(1u << k)) place(slot++, 1u << k, k);
	if (mix(1) && direct<units::can_perform_command>(c, unit, 0x40000001)) place(slot, 0x40000001, 42);
	// The middle row: the special actions with the mix's automatic bombard,
	// the workers' actions, the air missions, and the mix's automatic air
	// bombing and its 0x2000.
	struct Group {
		uint32_t word;
		int32_t count;
		uint32_t index;
	};
	constexpr Group special{biq::UnitType::special_actions, 13, 7}, workers{biq::UnitType::worker_actions, 17, 20},
	                air{biq::UnitType::air_missions, 5, 37}, mixed{biq::UnitType::actions_mix, 17, 42};
	const auto count = [&](const Group& g, bool (*left_out)(uint32_t)) {
		int32_t m = 0;
		if (word(g.word))
			for (int32_t k = 0; k < g.count; ++k) {
				const uint32_t command = command_at(g.word, k);
				if (!left_out(command) && offered(command)) ++m;
			}
		return m;
	};
	const auto place_group = [&](const Group& g, bool (*left_out)(uint32_t)) {
		if (!word(g.word)) return;
		for (int32_t k = 0; k < g.count; ++k) {
			const uint32_t command = command_at(g.word, k);
			if (!left_out(command) && offered(command)) place(slot++, command, g.index + u32(k));
		}
	};
	const auto none = [](uint32_t) { return false; };
	n = count(special, none);
	if (mix(2) && direct<units::can_perform_command>(c, unit, 0x40000002)) ++n;
	n += count(workers, none);
	n += count(air, none);
	if (all_orders) {
		if (mix(0x1000) && direct<units::can_perform_command>(c, unit, 0x40001000)) ++n;
		if (mix(0x2000) && direct<units::can_perform_command>(c, unit, 0x40002000)) ++n;
	}
	slot = start(n, 0xe);
	place_group(special, none);
	if (mix(2) && direct<units::can_perform_command>(c, unit, 0x40000002)) place(slot++, 0x40000002, 43);
	place_group(workers, none);
	place_group(air, none);
	if (!all_orders) return;
	if (mix(0x1000) && direct<units::can_perform_command>(c, unit, 0x40001000)) place(slot++, 0x40001000, 54);
	if (mix(0x2000) && direct<units::can_perform_command>(c, unit, 0x40002000)) place(slot, 0x40002000, 55);
	// The top row: the rest of the mix.
	const auto placed = [](uint32_t command) {
		return command == 0x40000001 || command == 0x40000002 || command == 0x40001000 || command == 0x40002000;
	};
	n = count(mixed, placed);
	slot = (0xe - n) / 2;
	if (slot < 1) slot = 0;
	place_group(mixed, placed);
}

void main_gui_click_status_panel(rc::Cpu& c, MainGui self, int32_t x, int32_t y) {
	// The tile's next unit's slot, which the walk of its units keeps where
	// the original's frame has it.
	constexpr uint32_t depth = 4;
	const uint32_t next = Frame(c).local<uint32_t>(4).addr;
	const MainScreen screen = the_screen(c);
	const auto middle = [&] { return (self.status_bottom() - self.status_top()) / 2 + self.status_top(); };
	if (y > middle()) {
		// The end of the turn's box, at the panel's left in its lower half.
		const int32_t left = self.status_left(), top = middle();
		const bool in_box = x >= left && x <= left + 0x2f && y <= top + 0x1c && y >= top;
		const auto end_turn = [&](bool sent) {
			if (self.open())
				civ3::direct<civ3::engine::sprite_draw_for_hud>(c, civ3::Sprite(c, self.image(41)),
					civ3::Sprite(c, self.image(44)), civ3::Surface(c, civ3::the_main_screen(c).surface().addr),
					self.form().surface(), u32(self.status_left()), u32(middle()),
					civ3::Palette(c, 0));
			direct_at<main_screen_select_unit>(c, depth, screen, 0u, 0u);
			if (sent || multiplayer(c))
				direct<net::send_end_turn>(c, the_mp_object(c));
			else
				screen.turn_waiting() = 0;
		};
		const Unit unit = screen_unit(c);
		if (unit) {
			if (in_box)
				end_turn(false);
			else
				civ3::direct<civ3::ui::main_screen_center_on>(c, civ3::MainScreen(c, screen.addr), unit.x(),
					unit.y(), 0, 0, 0);
			return;
		}
		const bool waiting = screen.turn_waiting() != 0;
		if (self.unknown_584() && waiting) {
			const Game game = the_game(c);
			if (multiplayer(c)) game.debug_bits() &= ~0x0cu;
			if ((game.debug_bits() & 2) == 2) {
				end_turn(false);
				return;
			}
		}
		if (waiting && in_box) {
			end_turn(false);
			return;
		}
		if (multiplayer(c) && in_box) end_turn(true);
		return;
	}
	// The upper half: the unit's picture and the units it carries, side by
	// side, whose click selects the one under it.
	const Unit unit = screen_unit(c);
	if (!unit) return;
	const auto icon = civ3::direct<civ3::units::icon_index>(c, unit.type(),
		civ3::the_main_screen(c).screen_player(), 0);
	const int32_t left = self.status_left() + 0x1b;
	const uint32_t sprite = hud_unit_icons(c)[u32(icon)].addr;
	const auto height = Sprite(c, sprite).height().get();
	const int32_t top = (self.status_bottom() - self.status_top()) / 4 - height / 2 - 0x14 + self.status_top();
	const int32_t right = self.status_right() - 0x1b;
	if (x < left || x > right || y > height + top - 0xb || y < top) return;
	const auto width = Sprite(c, sprite).width().get();
	const auto carried = [&] { return civ3::direct<civ3::units::carried_count>(c,
		civ3::Unit(c, unit.addr)); };
	const int32_t shown = carried() + 1, span = right - left;
	int32_t step = width;
	if (shown > 1 && shown * width > span) {
		const int32_t fit = divide(c, span - width, shown - 1);
		step = width < 1 ? 1 : fit < 1 ? 1 : fit > width ? width : fit;
	}
	int32_t k = divide(c, x - left, step);
	if (k == carried() + 1) --k;
	const Map map = the_map(c);
	if (!direct<map::in_bounds>(c, map, unit.x(), unit.y())) return;
	const int32_t index =
	    static_cast<int32_t>((u32(map.width() >> 1) * u32(unit.y()) + ((u32(unit.x()) & 0xffff) >> 1)) & 0xffff);
	const units::Stack stack{c, next};
	for (int32_t id = stack.first(direct<map::tile>(c, map, index), depth); id != -1; id = stack.after()) {
		const Unit v = find_unit(the_unit_list(c), id);
		if (!v || (v.id() != unit.id() && v.container() != unit.id())) continue;
		if (k-- != 0) continue;
		const int32_t left_moves = direct_at<units::max_move_points>(c, depth, v) - v.moves_used();
		if (left_moves >= 0 && left_moves != 0 && !direct_at<units::containing_army>(c, depth, v)) {
			direct_at<units::wake>(c, depth, v);
			direct_at<main_screen_select_unit>(c, depth, screen, v.addr, 0u);
		}
		::civ3::Window(c, self.addr).refresh_at(c, depth);
		return;
	}
}

// (0x00553830) The selected unit and the units it carries in a row on its
// status panel, from 0x2a in from its left to 0x2a short of its right, by
// the selected unit's icon (its height centring the row on the panel's
// upper quarter), squeezed together (each at least a pixel) where they do
// not fit: each in the screen player's colours, the one the picture shows
// framed (the selected unit, unless its picture's unit was kept); with the
// row's backing drawn at the screen's bottom right first.
void main_gui_draw_passengers(rc::Cpu& c, MainGui self) {
	// The tile's next unit's slot and the colours, where the original's
	// frame has them, as their addresses are passed on.
	constexpr uint32_t depth = 0x324;
	const Frame frame(c);
	const uint32_t next = frame.local<uint32_t>(0x314).addr;
	const uint32_t colours = frame.local<uint16_t[256]>(0x300).addr;
	const Unit unit = screen_unit(c);
	if (self.picture_unit() == -1) self.picture_unit() = unit.id();
	const auto icon_of = [&](const Unit u, int32_t owner) {
		const auto k = civ3::direct_at<civ3::units::icon_index>(c, depth, u.type(), owner, 0);
		return hud_unit_icons(c)[u32(k)].addr;
	};
	const uint32_t own = icon_of(unit, screen_player(c)) - hud_unit_icons(c).get();
	int32_t x = self.status_left() + 0x2a;
	const int32_t right = self.status_right() - 0x2a;
	const auto height = [&](uint32_t sprite) { return Sprite(c, sprite).height().get(); };
	const auto width = [&](uint32_t sprite) { return Sprite(c, sprite).width().get(); };
	const int32_t top = (self.status_bottom() - self.status_top()) / 4 -
	                    height(hud_unit_icons(c).get() + own) / 2 - 0x14 + self.status_top();
	const uint32_t surface = self.form().surface().addr;
	civ3::direct_at<civ3::engine::sprite_draw_for_hud>(c, depth, civ3::Sprite(c, self.image(58)),
		civ3::Sprite(c, self.image(59)), civ3::Surface(c, civ3::the_main_screen(c).surface().addr),
		civ3::Surface(c, surface), static_cast<uint32_t>(civ3::the_scenario(c).screen_width().get()) - 0x126,
		static_cast<uint32_t>(civ3::the_scenario(c).screen_height().get()) - 0x11f, civ3::Palette(c, 0));
	const int32_t span = right - x;
	const int32_t w = width(hud_unit_icons(c).get() + own);
	const int32_t shown = civ3::direct_at<civ3::units::carried_count>(c, depth,
		civ3::Unit(c, unit.addr)) + 1;
	int32_t step = w;
	if (shown > 1 && shown * w > span)
		step = civ3::direct_at<civ3::clamp_int>(c, depth, (span - w) / (shown - 1), 1, w);
	const Map map = the_map(c);
	if (!direct_at<map::in_bounds>(c, depth, map, unit.x(), unit.y())) return;
	const int32_t index =
	    static_cast<int32_t>((u32(map.width() >> 1) * u32(unit.y()) + ((u32(unit.x()) & 0xffff) >> 1)) & 0xffff);
	const units::Stack stack{c, next};
	for (int32_t id = stack.first(direct_at<map::tile>(c, depth, map, index), depth); id != -1; id = stack.after()) {
		const Unit v = find_unit(the_unit_list(c), id);
		if (!v || (v.id() != unit.id() && v.container() != unit.id())) continue;
		const uint32_t sprite = icon_of(v, v.owner());
		const Palette scheme(c, hud_player_palettes(c)[u32(player(c, u32(screen_player(c))).colour())].get());
		if (const uint32_t jgl = scheme.jgl_palette()) JglPalette(c, jgl).get_entries_at(c, depth, colours, 0, 0x40);
		if (sprite) {
			if (const uint32_t jgl = Sprite(c, sprite).jgl_sprite()) {
				const gaddr<JglPalette> palette = JglSprite(c, jgl).palette_at(c, depth);
				JglPalette(c, palette.addr).set_entries_at(c, depth, gaddr<const uint8_t>(colours), 0, 0x40);
			}
			civ3::direct_at<civ3::engine::sprite_draw>(c, depth, civ3::Sprite(c, sprite), civ3::Surface(c, surface),
				u32(x), u32(top), civ3::Palette(c, 0));
		}
		if (v.id() == self.picture_unit()) {
			const uint32_t mine = hud_unit_icons(c).get() + own;
			civ3::direct_at<civ3::engine::surface_draw_frame>(c, depth, Surface(c, surface), u32(x), u32(top),
				u32(x + width(mine) - 1), u32(top + height(mine) - 1), 0x8000001f, 0x8000001f);
		}
		x += step;
	}
}

// (0x00554280) The selected unit's picture on its status panel, in a box
// from the panel's left to 0x1b short of its right, from 0xb under its
// middle to 0x1b and twice the 12-point font's baseline height above its
// bottom: `unit` drawn still where its animation has its 0x111, else the selected
// unit's icon centred in the box; after the units it carries
// (main_gui_draw_passengers), where it carries any.
void main_gui_draw_unit_picture(rc::Cpu& c, MainGui self, Unit unit) {
	// The box, where the original's frame has it, as its address is passed
	// on.
	constexpr uint32_t depth = 0x20;
	const UiRect box = Frame(c).local<UiRect>(0x10);
	if (static_cast<uint32_t>(civ3::direct_at<civ3::units::carried_count>(c, depth, civ3::Unit(c, screen_unit(c).addr))))
		civ3::direct_at<civ3::ui::main_gui_draw_passengers>(c, depth, civ3::MainGui(c, self.addr));
	const int32_t left = self.status_left(), top = self.status_top();
	const int32_t right = self.status_right() - 0x1b;
	const int32_t middle = (self.status_bottom() - top) / 2 + top + 0xb;
	const int32_t bottom = self.status_bottom() - 2 * DrawingFont(c, self.font_12().get()).baseline_height() - 0x1b;
	box.left() = left;
	box.top() = middle;
	box.right() = right;
	box.bottom() = bottom;
	const uint32_t surface = self.form().surface().addr;
	if (unit.animation().holds_art()) {
		// Its sprite, which nothing reads.
		civ3::direct_at<civ3::engine::flc_player_sprite>(c, depth,
			unit.animation().player());
		direct_at<unit_draw_still>(c, depth, unit, surface, gaddr<int32_t>(box.addr));
		return;
	}
	const auto icon = static_cast<int32_t>(
	    static_cast<uint32_t>(civ3::direct_at<civ3::units::icon_index>(c, depth, screen_unit(c).type(),
	    civ3::the_main_screen(c).screen_player(), 0)));
	const Sprite sprite(c, hud_unit_icons(c)[u32(icon)].addr);
	const int32_t x = (right - left) / 2 - sprite.origin_x() - sprite.trimmed_width() / 2 + left;
	const int32_t y = (bottom - middle) / 2 - sprite.origin_y() - sprite.trimmed_height() / 2 + middle;
	civ3::direct_at<civ3::engine::sprite_draw>(c, depth, civ3::Sprite(c, sprite.addr), civ3::Surface(c, surface),
		u32(x), u32(y), civ3::Palette(c, 0));
}

// (0x005543b0) A unit's strengths as the status panel shows them, into
// `text`: its attack, its type's bombard in brackets where it has one, a
// dot and its defence; and but for an immobile unit a dot, its moves left
// (0 to 9999 points, rounded up to whole moves) and its whole moves.
void main_gui_unit_strengths(rc::Cpu& c, MainGui, gaddr<char> text, Unit unit) {
	constexpr uint32_t depth = 0x60;
	const int32_t attack = direct_at<units::attack_strength>(c, depth, unit);
	const biq::UnitType type = civ3::the_scenario(c).unit_types()[u32(unit.type())];
	const int32_t bombard = type.bombard_strength();
	const int32_t defence = direct_at<units::defence_strength>(c, depth, unit);
	std::string s = std::to_string(attack);
	if (bombard > 0) s += "(" + std::to_string(bombard) + ")";
	s += "." + std::to_string(defence);
	if (!direct_at<units::has_ability>(c, depth, unit, biq::UnitType::immobile)) {
		const int32_t used = unit.moves_used();
		const int32_t left = std::clamp(direct_at<units::max_move_points>(c, depth, unit) - used, 0, 9999);
		// A move's points (the rules' road movement rate), by which the
		// original's idiv traps.
		const int32_t rate = civ3::the_scenario(c).rules().road_movement_rate();
		const auto whole = [&](int32_t points) {
			if (rate == 0 || (points == INT32_MIN && rate == -1)) divide_error(c, "main_gui_unit_strengths");
			return points / rate;
		};
		s += "." + std::to_string(whole(rate - 1 + left));
		s += "/" + std::to_string(whole(direct_at<units::max_move_points>(c, depth, unit)));
	}
	Bytes(c, text).copy(s.c_str(), s.size() + 1);
}

// A TERR record's size.

// (0x00552340) Its players' panel: the box cleared; with the notice shown
// and its advisor one of six, the advisor's picture by the screen player's
// era and its mood. In a network or hotseat game, once it is open: the
// panel's corner from the main screen's surface and its frame; its rows
// (a row of each of players 1 to 8 in the game, in their colours) or the
// screen player's alone; then the turn's progress bar and, but in hotseat,
// the game's clock (or, while a diplomacy waits, its label) in its box.
// A row: its score right-aligned, marked ready (picture 241) by the game's
// kind (mp_game_type) and the player's state; its number, leader and
// civilization, cut to fit before the score with "...)", in red where the
// player is dropped; and its mark (picture 242) where mp_player_marks has
// the player's.
void main_gui_draw_players_panel(rc::Cpu& c, MainGui self) {
	// Below its locals and the four registers it saves: the corner's
	// rectangle at 0x84, and the numbers' buffers, whose addresses are
	// passed on, where the original's frame has them.
	constexpr uint32_t depth = 0x2c4;
	const uint32_t base = Frame(c).local<uint8_t>(depth).addr;
	const UiRect corner = Frame(c).local<UiRect>(depth - 0x84);
	const uint32_t surface = self.form().surface().addr;
	const uint32_t screen_surface = civ3::the_main_screen(c).surface().addr;
	const Bytes temp = Bytes(c, civ3::temp_str(c).addr);
	const Game game = the_game(c);
	const MpObject mp = the_mp_object(c);
	const auto screen_player = [&] { return civ3::the_main_screen(c).screen_player().get(); };
	const auto length = [&] { return u32(static_cast<int32_t>(temp.str().size())); };
	const auto append = [&](uint32_t text) { temp.strcat(Bytes(c, text)); };
	const auto width = [&] { return static_cast<int32_t>(civ3::direct_at<civ3::engine::surface_text_width>(c, depth,
		civ3::Surface(c, surface), civ3::temp_str(c).addr)); };
	const auto draw = [&](uint32_t sprite, int32_t x, int32_t y) {
		civ3::direct_at<civ3::engine::sprite_draw>(c, depth, civ3::Sprite(c, sprite), civ3::Surface(c, surface),
			u32(x), u32(y), civ3::Palette(c, 0));
	};
	const auto style = [&](uint32_t colour) {
		civ3::direct_at<civ3::engine::surface_set_style0>(c, depth, civ3::Surface(c, surface), colour, 0xffffffffu,
			2, 2);
	};
	// A number in the buffer at `at` of the frame, appended.
	const auto append_number = [&](uint32_t at, int32_t v) {
		crt::write_decimal(c, base + at, v);
		append(base + at);
	};
	// A score truncated as _ftol does it.
	const auto append_score = [&](uint32_t at, const Player& p) {
		append_number(at, civ3::ftol(static_cast<double>(p.score().get())));
	};
	const uint32_t box = self.boxes()[4].addr;
	const uint32_t jgl = Surface(c, surface).jgl_surface();
	civ3::direct_at<civ3::engine::form_fill_area>(c, depth, self.form(), civ3::UiRect(c, box), jgl ? civ3::engine::WindowSurface(c, jgl).clear_colour_at(c, depth) : 0xffu);
	civ3::direct_at<civ3::engine::surface_set_font>(c, depth, civ3::Surface(c, surface),
		civ3::DrawingFont(c, civ3::ui::font_get_at(c, depth, 0xc, 0, 0).addr), civ3::DrawingFont(c, 0),
		civ3::DrawingFont(c, 0), civ3::DrawingFont(c, 0));
	if (self.open() && self.notice_shown() && self.notice_advisor() < 6) {
		const uint32_t era = u32(player(c, u32(screen_player())).era());
		if (const uint32_t picture =
		        hud_advisor_sprites(c)[u32(self.notice_mood()) + (era + u32(self.notice_advisor()) * 4) * 4].addr)
			draw(picture, 0x352, 0);
	}
	const int32_t x = UiRect(c, box).left(), y = UiRect(c, box).top();
	// The left of the score's text, which a row's name must stop short of;
	// the original's register keeps it from row to row.
	int32_t name_end = x + 0xdb;
	if (!civ3::direct_at<civ3::net::is_multiplayer>(c, depth) && !game.is_offline_mp()) return;
	if (!self.open()) return;
	corner.left() = x + 0x11e;
	corner.top() = y;
	corner.right() = x + 0x146;
	corner.bottom() = y + 0x28;
	civ3::direct_at<civ3::engine::surface_copy_same_rect>(c, depth, civ3::Surface(c, screen_surface),
		civ3::Surface(c, surface), civ3::Clip(c, corner.addr));
	draw(self.image(MainGui::player_list_images), x, y);
	// A row's score right-aligned at `right` from the buffer at `at`, ready
	// (picture 241 to its right) or not, and where its name ends.
	const auto score = [&](const Player& p, int32_t row_y, uint32_t at, bool ready, int32_t mark_y) {
		const int32_t right = ready ? x + 0xdd : x + 0xf8;
		if (ready) draw(self.image(MainGui::player_list_images + 1), x + 0xe0, mark_y);
		append_score(at, p);
		civ3::direct_at<civ3::engine::surface_draw_text_right>(c, depth, civ3::Surface(c, surface),
			civ3::temp_str(c).addr, u32(right), u32(row_y), static_cast<int32_t>(length()));
		name_end = x - width() + (ready ? 0xdb : 0xf6);
	};
	// "<n>. <leader> (<civilization>)", cut to end before the score with
	// "...)" in place of its last characters.
	const auto name = [&](int32_t k, const Player& p) {
		civ3::temp_str(c).bytes()[0] = 0;
		append_number(0x34, k);
		append(::source_literals::str_dot_space.ptr().addr);
		append(civ3::direct_at<civ3::players::leader_name>(c, depth, civ3::Player(c, p.addr)).addr);
		append(::source_literals::str_space_open_paren.ptr().addr);
		append(civ3::direct_at<civ3::players::civ_noun>(c, depth, civ3::Player(c, p.addr)).addr);
		append(::civ3::source_literals::str_close_paren.ptr().addr);
		const int32_t room = name_end - x - 0x2e;
		if (width() <= room) return;
		const Bytes cut(c, ::source_literals::str_ellipsis_close_paren.ptr());
		(temp + (u32(static_cast<int32_t>(temp.str().size())) - 1)).strcpy(cut);
		while (width() > room) (temp + (u32(static_cast<int32_t>(temp.str().size())) - 5)).strcpy(cut);
	};
	// The player's mark where mp_player_marks has it: its place among the
	// players in the game, from 1, of players 1 to 8.
	const auto mark = [&](int32_t k, int32_t row_y) {
		uint32_t n = 1;
		for (int32_t i = 0; i < 8; ++i) {
			if (!(game.player_bits() & (1u << (player(c, u32(i + 1)).id() & 31)))) continue;
			if (k == i + 1) {
				if (hud_marks(c)[n].get()) draw(self.image(MainGui::player_list_images + 2), x + 0x102, row_y);
				return;
			}
			++n;
		}
	};
	const auto human = [&](const Player& p) { return (game.human_players() & (1u << (p.id() & 31))) != 0; };
	const int32_t kind = hud_game_type(c).get();
	const bool waiting = hud_waiting(c).get() != 0;
	const int32_t bar_y = y + 5;
	if (self.players_expanded()) {
		int32_t row_y = y + 5;
		uint32_t row_box = self.players_rows()[0].addr;
		for (int32_t k = 1; k <= 8; ++k) {
			const Player p = player(c, u32(k));
			if (!(game.player_bits() & (1u << (p.id() & 31)))) continue;
			if (k != 1) {
				civ3::direct_at<civ3::engine::surface_copy_same_area>(c, depth, civ3::Surface(c, screen_surface),
					civ3::Surface(c, surface), u32(x + 8), u32(row_y - 5), 0x111, 0x18);
				draw(self.image(MainGui::player_list_images + 11), x + 8, row_y - 5);
			}
			civ3::direct_at<civ3::engine::form_fill_area>(c, depth, self.form(), civ3::UiRect(c, row_box), civ3::direct_at<civ3::players::civ_color>(c,
				depth, civ3::Player(c, p.addr)));
			const auto plain = [&](uint32_t at) {
				civ3::temp_str(c).bytes()[0] = 0;
				score(p, row_y, at, false, 0);
			};
			const auto ready = [&](uint32_t at) {
				civ3::temp_str(c).bytes()[0] = 0;
				score(p, row_y, at, true, row_y + 1);
			};
			if (kind == 1) {
				const bool turn = hud_turn_player(c).get() == k;
				if (turn && !waiting) human(p) ? ready(0x224) : plain(0x274);
				else if (!waiting) plain(0x274);
				else human(p) ? plain(0x274) : ready(0x224);
			} else if (kind == 0) {
				const bool done = hud_turn_done(c)[u32(k)].get() != 0;
				if (!done && human(p) && !waiting) ready(0x94);
				else if (waiting && !human(p)) ready(0x94);
				else plain(0x184);
			} else if (kind == 3 || kind == 4) {
				k == screen_player() ? ready(0x134) : plain(0x1d4);
			} else if (kind == 2) {
				plain(0xe4);
			}
			name(k, p);
			style(civ3::the_mp_object(c).dropped()[u32(k)].get() ? 0x80007c00u : 0x80000000u);
			civ3::direct_at<civ3::engine::surface_draw_text>(c, depth, civ3::Surface(c, surface),
				civ3::temp_str(c).addr, u32(x + 0x2e), u32(row_y), static_cast<int32_t>(length()));
			civ3::temp_str(c).bytes()[0] = 0;
			style(0x80000000u);
			mark(k, row_y);
			row_box += 0x10;
			row_y += 0x1c;
		}
		const uint32_t sprite = self.image(MainGui::player_list_images + (self.toggle_hovered() ? 4 : 3));
		civ3::direct_at<civ3::engine::sprite_draw_masked>(c, depth, civ3::Sprite(c, sprite),
			civ3::Sprite(c, self.image(MainGui::player_list_images + 9)), civ3::Surface(c, surface), u32(x + 0x11e),
			u32(y), civ3::Palette(c, 0));
	} else {
		const Player me = player(c, u32(screen_player()));
		civ3::direct_at<civ3::engine::form_fill_area>(c, depth, self.form(), civ3::UiRect(c, self.players_rows()[0].addr), civ3::direct_at<civ3::players::civ_color>(c,
			depth, civ3::Player(c, me.addr)));
		const int32_t row_y = y + 5;
		const auto plain = [&] {
			civ3::temp_str(c).bytes()[0] = 0;
			score(me, row_y, 0x34, false, 0);
		};
		const auto ready = [&] {
			civ3::temp_str(c).bytes()[0] = 0;
			score(me, row_y, 0x34, true, y + 6);
		};
		if (kind == 1) {
			mp.turn_begun() ? ready() : plain();
		} else if (kind == 0) {
			hud_turn_done(c)[u32(screen_player())].get() ? plain() : ready();
		} else if (kind == 3 || kind == 4) {
			ready();
		} else if (kind == 2) {
			plain();
		}
		name(screen_player(), me);
		civ3::direct_at<civ3::engine::surface_draw_text>(c, depth, civ3::Surface(c, surface),
			civ3::temp_str(c).addr, u32(x + 0x2e), u32(row_y), static_cast<int32_t>(length()));
		civ3::temp_str(c).bytes()[0] = 0;
		mark(screen_player(), row_y);
		const uint32_t sprite = self.image(MainGui::player_list_images + (self.toggle_hovered() ? 7 : 6));
		civ3::direct_at<civ3::engine::sprite_draw_masked>(c, depth, civ3::Sprite(c, sprite),
			civ3::Sprite(c, self.image(MainGui::player_list_images + 10)), civ3::Surface(c, surface),
			u32(x + 0x11e), u32(y), civ3::Palette(c, 0));
	}
	// The bar: the progress's share of 48 pixels, none where it has no span.
	const int32_t span = mp.progress_to() - mp.progress_from();
	int32_t bar = civ3::ftol(span ? static_cast<double>(mp.step() - mp.progress_from()) / static_cast<double>(span) * 48.0 : 0.0);
	if (bar > 0x30) bar = 0x30;
	for (int32_t i = 0; i < bar; ++i) draw(self.player_list_divider().addr, x + 0x151 + i, bar_y);
	if (game.is_offline_mp()) return;
	civ3::temp_str(c).bytes()[0] = 0;
	if (hud_paused(c).get()) {
		append(civ3::direct_at<civ3::engine::text_buffer_check_ptr>(c, depth,
			civ3::StringPool(c, civ3::the_text_buffer(c).addr), civ3::text_labels(c)[0x88 / 4].get()).addr);
	} else {
		if (mp.clock_started()) {
			mp.clock() = mp.clock() + static_cast<int32_t>(civ3::platform_at<platform::timer::milliseconds>(c, depth) - mp.clock_started());
			mp.clock_started() = civ3::platform_at<platform::timer::milliseconds>(c, depth);
		}
		const int32_t total = mp.clock() / 1000;
		const int32_t seconds = total % 60, hours = total / 60 / 60, minutes = total / 60 % 60;
		if (hours || minutes) {
			if (hours) {
				append_number(0x34, hours);
				append(::civ3::source_literals::str_colon_short.ptr().addr);
			}
			if (minutes < 10 && hours > 0) append_number(0x34, 0);
			append_number(0x34, minutes);
		}
		append(::civ3::source_literals::str_colon_short.ptr().addr);
		if (seconds < 10) append_number(0x34, 0);
		append_number(0x34, seconds);
	}
	civ3::direct_at<civ3::engine::surface_set_font>(c, depth, civ3::Surface(c, surface),
		civ3::DrawingFont(c, civ3::ui::font_get_at(c, depth, 0xa, 0, 0).addr), civ3::DrawingFont(c, 0),
		civ3::DrawingFont(c, 0), civ3::DrawingFont(c, 0));
	civ3::direct_at<civ3::engine::surface_draw_text_in_rect>(c, depth, civ3::Surface(c, surface),
		civ3::temp_str(c).addr, civ3::Clip(c, self.players_box_13f28().addr), static_cast<int32_t>(length()));
}

// (0x00554860) The status panel's unit and turn box: the panel (from 10
// above its top) cleared; with the interface open, its frame (picture
// 54, its alpha 55), the buttons (main_gui_open_buttons) and the global
// warming's picture (237 to 239 by its level). With a unit selected, the
// unit's picture (main_gui_draw_unit_picture) of the unit the picture is
// of (picture_unit, else the selected one), and its lines in the 12-point
// font: its name (its own, else its type's) with its nation's formal name
// in brackets where it is not its owner's; its experience, with "*" where
// it made a leader and "!!!" where it holds a captive, where it has an
// attack or a defence; its strengths (main_gui_unit_strengths); and the
// city or terrain (or landmark) of its tile on the map; and the box's
// picture 39. Without one, the end of the turn's line: "Please wait..."
// (picture 39), or where the turn waits for its end (the game's debug
// bit 2, or in a network game its player's turn not ended) the prompt
// (picture 41, the first three times with sound 0x1b), off while the
// selected unit's blink is (picture 40). Then the date alone where no
// person plays, else the screen player's nation, government and rates,
// the date and its gold and income, and its golden age or war-time and
// research (cut to 0xd2 pixels with "..."); and with the turns left of
// the game's limit 1 to 20, "Turns Left:" and them on the map's box.
void main_gui_draw_unit_box(rc::Cpu& c, MainGui self) {
	// Below its locals (the rectangle it clears at 0x20, whose address is
	// passed on) and the four registers it saves.
	constexpr uint32_t depth = 0x80;
	const UiRect rect = Frame(c).local<UiRect>(0x60);
	const uint32_t surface = self.form().surface().addr;
	const uint32_t part = civ3::the_main_screen(c).surface().addr;
	const Bytes temp = Bytes(c, civ3::temp_str(c).addr);
	const auto append = [&](uint32_t text) { temp.strcat(Bytes(c, text)); };
	const auto append_s = [&](const std::string& s) { temp.strcat(s.c_str()); };
	const auto label = [&](uint32_t offset) {
		return civ3::direct_at<civ3::engine::text_buffer_check_ptr>(c, depth,
			civ3::StringPool(c, civ3::the_text_buffer(c).addr),
			civ3::text_labels(c)[offset / 4].get()).addr;
	};
	const auto length = [&] { return u32(static_cast<int32_t>(temp.str().size())); };
	const auto clear_colour = [&] {
		const uint32_t jgl = Surface(c, surface).jgl_surface();
		return jgl ? civ3::engine::WindowSurface(c, jgl).clear_colour_at(c, depth) : 0xffu;
	};
	const auto fill = [&](int32_t l, int32_t t, int32_t r, int32_t b) {
		rect.left() = l;
		rect.top() = t;
		rect.right() = r;
		rect.bottom() = b;
		civ3::direct_at<civ3::engine::form_fill_area>(c, depth, self.form(), civ3::UiRect(c, rect.addr), clear_colour());
	};
	// The surface's font set, and its baseline's height.
	const auto font = [&](uint32_t f) {
		civ3::direct_at<civ3::engine::surface_set_font>(c, depth, civ3::Surface(c, surface),
			civ3::DrawingFont(c, f), civ3::DrawingFont(c, 0), civ3::DrawingFont(c, 0), civ3::DrawingFont(c, 0));
		return DrawingFont(c, f).baseline_height().get();
	};
	const auto hud = [&](uint32_t k) {
		civ3::direct_at<civ3::engine::sprite_draw_for_hud>(c, depth, civ3::Sprite(c, self.image(k)),
			civ3::Sprite(c, self.image(k + 3)), civ3::Surface(c, part), civ3::Surface(c, surface),
			u32(self.status_left()), u32((self.status_bottom() - self.status_top()) / 2 + self.status_top()),
			civ3::Palette(c, 0));
	};
	const auto right_in = [&](int32_t y) {
		civ3::direct_at<civ3::engine::surface_draw_text_right_in_width>(c, depth, civ3::Surface(c, surface),
			civ3::temp_str(c).addr, u32(self.status_left() + 0x1b), u32(y), 0xe6, static_cast<int32_t>(length()));
	};
	const auto centred = [&](int32_t y) {
		civ3::direct_at<civ3::engine::surface_draw_text_centered>(c, depth, civ3::Surface(c, surface),
			civ3::temp_str(c).addr, u32(self.status_left() + 0x20), u32(y), 0xf0, static_cast<int32_t>(length()));
	};
	fill(self.status_left(), self.status_top() - 10, self.status_right(), self.status_bottom());
	Unit unit = screen_unit(c);
	if (self.picture_unit() != -1) unit = find_unit(the_unit_list(c), self.picture_unit());
	if (self.open()) {
		const int32_t middle = (self.status_bottom() - self.status_top()) / 2 + self.status_top();
		civ3::direct_at<civ3::engine::sprite_draw_for_hud>(c, depth, civ3::Sprite(c, self.image(54)),
			civ3::Sprite(c, self.image(55)), civ3::Surface(c, part), civ3::Surface(c, surface),
			u32(self.status_left()), u32(middle), civ3::Palette(c, 0));
		direct_at<main_gui_open_buttons>(c, depth, self);
		const int32_t warming = the_game(c).warming_level();
		if (warming >= 1 && warming <= 3)
			civ3::direct_at<civ3::engine::sprite_draw>(c, depth, civ3::Sprite(c, self.image(236 + u32(warming))),
				civ3::Surface(c, surface), u32(self.status_left() + 0x25), u32(middle + 0xe), civ3::Palette(c, 0));
		int32_t height = font(self.font_12().get());
		civ3::direct_at<civ3::engine::surface_set_style0>(c, depth, civ3::Surface(c, surface), 0x80000000u,
			0xffffffffu, 2, 2);
		int32_t y = middle + 0x1b;
		const Game game = the_game(c);
		const Player me = player(c, u32(civ3::the_main_screen(c).screen_player().get()));
		if (screen_unit(c)) {
			direct_at<main_gui_draw_unit_picture>(c, depth, self, unit);
			civ3::temp_str(c).bytes()[0] = 0;
			int32_t lines = 0;
			const biq::UnitType type = civ3::the_scenario(c).unit_types()[u32(unit.type())];
			append(unit.name().bytes()[0].get() ? unit.name().addr : type.name().addr);
			if (player(c, u32(unit.owner())).race() != unit.race()) {
				append(::civ3::source_literals::str_space.ptr().addr);
				append(::civ3::source_literals::str_open_paren.ptr().addr);
				const biq::Civilization civ = civ3::the_scenario(c).civilizations()[u32(unit.race())];
				const uint32_t p = static_cast<uint32_t>(civ3::direct_at<civ3::biq::civilization::player>(c, depth,
					civ3::biq::Civilization(c, civ.addr)));
				append(civ3::direct_at<civ3::players::civ_formal_name>(c, depth, civ3::Player(c, player(c, p).addr)).addr);
				append(::civ3::source_literals::str_close_paren.ptr().addr);
			}
			right_in(y - 7);
			if (civ3::direct_at<civ3::units::attack_strength>(c, depth,
				civ3::Unit(c, screen_unit(c).addr)) > 0 ||
			    civ3::direct_at<civ3::units::defence_strength>(c, depth,
			    civ3::Unit(c, screen_unit(c).addr)) > 0) {
				civ3::temp_str(c).bytes()[0] = 0;
				lines = 1;
				append(civ3::the_scenario(c).experience()[u32(unit.experience())].name().addr);
				if ((unit.status() & Unit::made_leader) == Unit::made_leader) append(::civ3::source_literals::str_star.ptr().addr);
				if (unit.captive_race() != -1) append(::source_literals::str_captive.ptr().addr);
				right_in(y - 1 + height);
			}
			direct_at<main_gui_unit_strengths>(c, depth, self, gaddr<char>(civ3::temp_str(c).addr), unit);
			height += 6;
			right_in(height * (lines + 1) + y - 7);
			const Unit cur = screen_unit(c);
			if (static_cast<uint32_t>(civ3::direct_at<civ3::map::in_bounds>(c, depth, the_map(c), cur.x(), cur.y())) & 0xff) {
				civ3::temp_str(c).bytes()[0] = 0;
				lines += 2;
				const uint32_t city = civ3::direct_at<civ3::map::city_at>(c, depth, cur.x(), cur.y()).addr;
				if (city) {
					append(City(c, city).name().addr);
				} else {
					const uint32_t index = (u32((the_map(c).width() >> 1) * cur.y()) + ((u32(cur.x()) & 0xffff) >> 1)) & 0xffff;
					const uint32_t tile = civ3::direct_at<civ3::map::tile>(c, depth, the_map(c),
						static_cast<int32_t>(index)).addr;
					const bool landmark = static_cast<uint32_t>(::civ3::Tile(c, tile).is_landmark_at(c, depth)) & 0xff;
					const biq::Terrain terrain = the_scenario(c).terrains()[static_cast<uint32_t>(Tile(c, tile).terrain_type_at(c, depth))];
					append((landmark ? direct_at<biq::terrain::landmark_name>(c, depth, terrain)
					                 : direct_at<biq::terrain::name>(c, depth, terrain)).addr);
				}
				right_in(height * lines + y - 0xa);
			}
			if (self.open()) hud(39);
			self.end_turn_alerts() = 0;
		} else {
			civ3::temp_str(c).bytes()[0] = 0;
			// The prompt to end the turn, its first three times with sound.
			const auto prompt = [&] {
				if (self.end_turn_alerts() >= 0 && self.end_turn_alerts() <= 2) civ3::direct_at<civ3::game::play_sound_effect>(c,
					depth, 0x1b);
				self.end_turn_alerts() += 1;
				append(label(0x35c));
				self.end_turn_picture() = 2;
			};
			bool shown = true;
			if (civ3::direct_at<civ3::net::is_multiplayer>(c, depth)) {
				const int32_t type = hud_game_type(c).get();
				const uint32_t sp = u32(civ3::the_main_screen(c).screen_player().get());
				shown = type == 1 ? hud_turn_player(c).get() == int32_t(sp)
				                  : type == 0 && hud_turn_done(c)[sp].get() == 0;
				if (shown) {
					self.unknown_584() = 1;
					if (hud_waiting(c).get()) append(label(0x358));
					else if (civ3::the_main_screen(c).blink() == 0) self.end_turn_picture() = 1;
					else prompt();
				}
			} else {
				if (civ3::direct_at<civ3::net::is_multiplayer>(c, depth)) game.debug_bits() &= ~0xcu;
				if ((game.debug_bits() & 2) == 2) {
					self.unknown_584() = 1;
					if (civ3::the_main_screen(c).blink() == 0) self.end_turn_picture() = 1;
					else prompt();
				} else {
					self.end_turn_alerts() = 0;
					self.unknown_584() = 0;
					append(label(0x358));
					self.end_turn_picture() = 0;
				}
			}
			if (shown) {
				right_in(y);
				if (self.open()) hud(39 + u32(self.end_turn_picture()));
			}
		}
		if (game.human_players() == 0) {
			const int32_t h = font(self.fonts_12()[0].get());
			civ3::temp_str(c).bytes()[0] = 0;
			civ3::direct_at<civ3::game::date_append_text>(c, depth);
			centred(y + 0x18 + h * 4);
		} else {
			int32_t h = font(self.fonts_12()[0].get());
			civ3::temp_str(c).bytes()[0] = 0;
			append(civ3::direct_at<civ3::players::civ_formal_name>(c, depth, civ3::Player(c, me.addr)).addr);
			append(::civ3::source_literals::str_space.ptr().addr);
			append(::civ3::source_literals::str_hyphen.ptr().addr);
			append(::civ3::source_literals::str_space.ptr().addr);
			append(civ3::the_scenario(c).governments()[u32(me.government())].name().addr);
			append(::civ3::source_literals::str_space.ptr().addr);
			append(::civ3::source_literals::str_open_paren.ptr().addr);
			append_s(std::to_string(me.tax_rate()));
			append(::civ3::source_literals::str_dot.ptr().addr);
			append_s(std::to_string(me.science_rate()));
			append(::civ3::source_literals::str_dot.ptr().addr);
			append_s(std::to_string(me.luxury_rate()));
			append(::civ3::source_literals::str_close_paren.ptr().addr);
			centred(y + 0x18 + h * 4);
			h = font(self.fonts_12()[2].get());
			civ3::temp_str(c).bytes()[0] = 0;
			civ3::direct_at<civ3::game::date_append_text>(c, depth);
			append(::civ3::source_literals::str_indent.ptr().addr);
			append_s(std::to_string(me.gold_rest() + me.gold_key()));
			append(::civ3::source_literals::str_space.ptr().addr);
			append(label(0x360));
			append(::civ3::source_literals::str_space.ptr().addr);
			append(::civ3::source_literals::str_open_paren.ptr().addr);
			const auto income = civ3::direct_at<civ3::players::compute_income>(c, depth,
				civ3::Player(c, me.addr));
			if (income >= 0) append(label(0x7b8));
			append_s(std::to_string(income));
			append(::civ3::source_literals::str_space.ptr().addr);
			append(label(0x384));
			append(::civ3::source_literals::str_close_paren.ptr().addr);
			centred(y + h * 5 + 0x1c);
			h = font(self.fonts_12()[0].get());
			civ3::temp_str(c).bytes()[0] = 0;
			const bool golden = game.turn() < me.golden_age_end();
			if (golden) append(label(0x7c4));
			else if (me.mobilized() == 1) append(label(0x30c));
			if (me.research() != -1) {
				if (game.turn() < me.golden_age_end() || me.mobilized() == 1) append(::source_literals::str_dashes.ptr().addr);
				civ3::direct_at<civ3::players::research_name>(c, depth, civ3::Player(c, me.addr), civ3::temp_str(c).addr);
				append(::civ3::source_literals::str_space.ptr().addr);
				append(::civ3::source_literals::str_open_paren.ptr().addr);
				civ3::direct_at<civ3::players::research_turns_text>(c, depth, civ3::Player(c, me.addr),
					civ3::temp_str(c).addr, me.research(), true);
				append(::civ3::source_literals::str_close_paren.ptr().addr);
			}
			const uint32_t n = length();
			if (static_cast<int32_t>(civ3::direct_at<civ3::engine::surface_text_width>(c, depth,
				civ3::Surface(c, surface), civ3::temp_str(c).addr)) > 0xd2) {
				uint32_t at = n;
				do {
					civ3::temp_str(c).bytes()[at] = 0;
					--at;
				} while (static_cast<int32_t>(civ3::direct_at<civ3::engine::surface_text_width>(c, depth,
					civ3::Surface(c, surface), civ3::temp_str(c).addr)) > 0xd2);
				append(::civ3::source_literals::str_ellipsis.ptr().addr);
			}
			centred(y + h * 6 + 0x20);
		}
	}
	// The turns left before the game's limit, on the map's box.
	const int32_t x = self.boxes()[0][0] + 10, top = self.boxes()[0][1] - 0x3c;
	const int32_t left = the_game(c).turn_limit() - the_game(c).turn();
	fill(x, top, x + 0xff, top + 0x2e);
	if (self.open() && left <= 0x14 && left > 0) {
		civ3::temp_str(c).bytes()[0] = 0;
		append(label(0x680));
		append(::civ3::source_literals::str_space.ptr().addr);
		append_s(std::to_string(left));
		civ3::direct_at<civ3::engine::sprite_draw>(c, depth, civ3::Sprite(c, self.game_end_image().addr),
			civ3::Surface(c, surface), u32(x), u32(top), civ3::Palette(c, 0));
		font(self.fonts_12()[2].get());
		civ3::direct_at<civ3::engine::surface_draw_text_in>(c, depth, civ3::Surface(c, surface),
			civ3::temp_str(c).addr, u32(x), u32(top), 0xff, 0x2e, static_cast<int32_t>(length()));
		turns_left_shown(c) = 1;
	}
}

// (0x005545d0) Its buttons opened where they are not shown and the game
// has their screens for the screen's player: diplomacy for each other
// player in the game it has met, espionage for each it has an embassy or
// a spy with (or for all where it knows a tech of flag 1), its palace where
// it has built or can build a level of it (not in a game of the set-up's
// 0x1a72), the victory status from turn 10, the spaceship where the rules
// have its ten parts and it knows the tech of one of them, and a new
// game's in a game of the set-up's 0x1a72; and the navigator's eight.
void main_gui_open_buttons(rc::Cpu& c, MainGui self) {
	constexpr uint32_t depth = 0x14;
	const auto shown = [&](uint32_t button) { return civ3::direct_at<civ3::engine::window_shown>(c, depth,
		civ3::Window(c, button)) != 0; };
	const auto open = [&](uint32_t button) { ::civ3::Window(c, button).open_at(c, depth, 0); };
	const Game game = the_game(c);
	const auto in_game = [&](const Player p) { return (game.player_bits() & (1u << (u32(p.id()) & 0x1f))) != 0; };
	const uint32_t diplomacy = self.screen_buttons()[0].addr, espionage = self.screen_buttons()[1].addr;
	if (!shown(diplomacy))
		for (int32_t k = 0; k < 32; ++k) {
			const Player other = player(c, u32(k));
			if (in_game(other) && k != screen_player(c) && other.id() &&
			    (player(c, u32(civ3::the_main_screen(c).screen_player())).contact()[u32(k)] & 1))
				open(diplomacy);
		}
	if (!shown(espionage))
		for (int32_t k = 0; k < 32; ++k) {
			const Player other = player(c, u32(k));
			if (k == screen_player(c) || !in_game(other) || !other.id()) continue;
			const Player mine = player(c, u32(civ3::the_main_screen(c).screen_player()));
			if (direct_at<players::knows_tech_with_flags>(c, depth, mine, 1u) ||
			    direct_at<players::embassy_or_spy>(c, depth, player(c, u32(civ3::the_main_screen(c).screen_player())), k) ||
			    player(c, u32(civ3::the_main_screen(c).screen_player())).spy()[u32(k)])
				open(espionage);
		}
	const uint32_t palace = self.screen_buttons()[2].addr;
	if (!shown(palace) && !civ3::the_scenario(c).game_setup().unknown_1a72()) {
		const Palace own = the_palaces(c)[u32(civ3::the_main_screen(c).screen_player())];
		if (own.levels_built() > 0 || own.levels_to_build() > 0) open(palace);
	}
	const uint32_t victory = self.screen_buttons()[3].addr;
	if (!shown(victory) && game.turn() >= 10) open(victory);
	const uint32_t spaceship = self.screen_buttons()[4].addr;
	if (!shown(spaceship) && civ3::the_scenario(c).rules().spaceship_part_count() == 10)
		for (int32_t k = 0; k < civ3::the_scenario(c).building_count(); ++k) {
			const biq::Building b = civ3::the_scenario(c).buildings()[u32(k)];
			if (b.spaceship_part() == -1) continue;
			if (direct_at<players::has_tech>(c, depth, player(c, u32(civ3::the_main_screen(c).screen_player())), int32_t{b.required_tech()})) {
				open(spaceship);
				break;
			}
		}
	const uint32_t new_game = self.screen_buttons()[5].addr;
	if (!shown(new_game) && civ3::the_scenario(c).game_setup().unknown_1a72()) open(new_game);
	for (uint32_t k = 0; k < 8; ++k)
		if (!shown(self.navigator_buttons()[k].addr)) open(self.navigator_buttons()[k].addr);
}

// The order of the jobs' sprites among its command buttons' differs from
// the TFRM records'.
uint32_t main_gui_job_icon(rc::Cpu&, MainGui self, int32_t job) {
	static constexpr uint32_t images[] = {85, 86, 84, 82, 83, 89, 87, 88, 90, 93, 94, 95, 96};
	return job >= 0 && job < 13 ? self.image(images[job]) : 0;
}

void main_gui_reset_commands(rc::Cpu& c, MainGui self) {
	for (uint32_t k = 0; k < 42; ++k) ::civ3::Window(c, self.command_buttons()[k].addr).reset(c);
}

void units_control_toggle(rc::Cpu& c, MainGui self, int32_t mode) {
	if (mode == self.units_control()) return;
	const uint32_t jgl = self.form().surface().jgl_surface();
	const uint32_t color = jgl ? engine::WindowSurface(c, jgl).clear_colour(c) : 0xffu;
	const uint32_t box = self.boxes()[u32(self.units_control() + 1)].addr;
	direct<engine::form_fill_area>(c, self.form(), UiRect(c, box), color);
	self.units_control() = mode;
	direct<main_gui_reset_commands>(c, self);
	direct<main_gui_create_command_buttons>(c, self);
	civ3::direct<civ3::ui::main_gui_clear_panel>(c, civ3::MainGui(c, self.addr));
	civ3::direct<civ3::engine::window_blit>(c, self.form());
}

// The interface's 42 command buttons made, each closed, by its layout
// (units_control): 0 in rows of 14 from its third box's corner, 1 in three
// columns of 14 ending at its fourth box's right; each of the size of its
// picture 60, with its parent's event hook 27 the interface's fifth sound.
// Then the square of 25 pixels in its second box's corner and its 0x10640.
void main_gui_create_command_buttons(rc::Cpu& c, MainGui self) {
	constexpr uint32_t depth = 0x18;
	const UiRect second(c, self.boxes()[0].addr);
	const UiRect third(c, self.boxes()[1].addr);
	const UiRect fourth(c, self.boxes()[2].addr);
	const Sprite sprite(c, self.image(60));
	// The columns' shift: the fourth box's width less a button's.
	int32_t shift = 0;
	if (self.units_control() == 1) shift = fourth.right() - sprite.width().get() - fourth.left();
	for (int32_t i = 0; i < 42; ++i) {
		const uint32_t button = self.command_buttons()[u32(i)].button().addr;
		const int32_t mode = self.units_control();
		if (mode != 0 && mode != 1) continue;
		const int32_t w = sprite.width().get(), h = sprite.height().get();
		const int32_t row = i / 14, column = i % 14;
		int32_t x, y;
		if (mode == 1) {
			x = fourth.left() - (2 - row) * w + shift - 1;
			y = h * column + fourth.top();
		} else {
			x = w * column + third.left();
			y = h * row + third.top() + shift;
		}
		civ3::direct_at<civ3::ui::button_create>(c, depth, civ3::Button(c, button), 0, i, x, y, w, h, self.addr, 0);
		Window(c, Window(c, button).parent()).event_hooks()[27] = hud_interface_sounds(c)[4].addr;
		::civ3::Window(c, button).close_at(c, depth);
	}
	const int32_t left = second.left() + 1, top = second.top() + 0x19;
	self.unknown_13f58()[0] = left;
	self.unknown_13f58()[1] = top;
	self.unknown_13f58()[2] = left + 0x19;
	self.unknown_13f58()[3] = top + 0x19;
	self.unknown_10640() = -1;
}

// The interface's seven boxes placed on the screen, the status panel's
// first, from interface_box_layout's records of seven dwords: x and y, the
// width and height, and the anchor of each axis (0 the screen's left or
// top, 1 its middle, 2 its right or bottom); the seventh is unread. An
// anchor of none of those keeps the last box's place, the first's `this`,
// as the original's registers do; the table, the image's, has none.
void main_gui_place_boxes(rc::Cpu& c, MainGui self) {
	const int32_t width = civ3::the_scenario(c).screen_width(), height = civ3::the_scenario(c).screen_height();
	int32_t x = static_cast<int32_t>(self.addr), y = x;
	for (uint32_t k = 0; k < 7; ++k) {
		const auto field = [&](uint32_t i) { return static_cast<int32_t>(::source_literals::interface_box_layout.get()[7 * k + i]); };
		const auto place = [](int32_t anchor, int32_t screen, int32_t size, int32_t& at) {
			if (anchor == 0) at = 0;
			else if (anchor == 1) at = screen / 2 - size / 2;
			else if (anchor == 2) at = screen - size;
		};
		place(field(4), width, field(2), x);
		x += field(0);
		place(field(5), height, field(3), y);
		y += field(1);
		const UiRect box(c, k == 0 ? self.status_left().addr : self.boxes()[k - 1].addr);
		box.left() = x;
		box.top() = y;
		box.right() = field(2) + x;
		box.bottom() = field(3) + y;
	}
	self.boxes_placed() = 1;
}

// The interface's progress window opened over `rect` of the main screen, of
// `steps` steps, in `font` (0 for font 12's): the wait cursor shown, the one
// before kept; the boxes placed first where they are not; the window's
// text, bar, fill and frame colours, no border or margin, the interface's
// frame; and the paint messages let through.
void main_gui_open_progress(rc::Cpu& c, MainGui self, int32_t steps, UiRect rect, DrawingFont font) {
	constexpr uint32_t depth = 0xc;
	self.saved_cursor() = civ3::platform_at<platform::input::cursor>(c, depth);
	civ3::platform_at<platform::input::set_cursor>(c, depth, civ3::platform_at<platform::input::load_cursor>(c, depth, 0, 0x7f02));
	if (!self.boxes_placed()) direct_at<main_gui_place_boxes>(c, depth, self);
	if (!font) font = civ3::ui::font_get_at(c, depth, 0xc, 1, 0);
	const ProgressWindow progress = self.progress();
	const Window window = progress.form().window();
	direct_at<engine::progress_window_open>(c, depth, progress, rect, Window(c, the_main_screen(c).addr), steps, font);
	progress.text_colour() = 0x80007fff;
	progress.bar_colour() = 0x80005b36;
	progress.background_colour() = 0x80007fdb;
	direct_at<engine::window_set_border>(c, depth, window, 0);
	direct_at<engine::window_set_bottom_border>(c, depth, window, 0);
	direct_at<engine::window_set_margin>(c, depth, window, 0);
	window.frame_dark() = 0x800056b2;
	window.frame_light() = 0x800056b2;
	progress.frame().set(hud_interface_frame(c).addr);
	window.open_at(c, depth, 0);
	civ3::direct_at<civ3::engine::flush_paint_messages>(c, depth);
	self.progress_open() = 1;
}

} // namespace civ3::ui

CIV3_ADAPTER(main_gui_button_press, civ3::ui::main_gui_button_press);
CIV3_ADAPTER(main_gui_reset_group_buttons, civ3::ui::main_gui_reset_group_buttons);
CIV3_ADAPTER(main_gui_set_up_command_buttons, civ3::ui::main_gui_set_up_command_buttons);
CIV3_ADAPTER(main_gui_command_at, civ3::ui::main_gui_command_at);
CIV3_ADAPTER(main_gui_command_tooltip, civ3::ui::main_gui_command_tooltip);
CIV3_ADAPTER(main_gui_click_status_panel, civ3::ui::main_gui_click_status_panel);

// A command button as the interface's constructor makes its 42 (the vector
// constructor's callback, 0x005587e0): its button alone, its command and
// text left as they are.
civ3::CommandButton civ3::ui::command_button_construct(rc::Cpu& c, CommandButton self) {
	direct<button_construct>(c, self.button());
	// 0x00558c18 returns the saved receiver; the callee leaves ecx at 12.
	return self;
}
CIV3_ADAPTER(command_button_construct, civ3::ui::command_button_construct);
CIV3_ADAPTER(main_gui_job_icon, civ3::ui::main_gui_job_icon);
CIV3_ADAPTER(main_gui_reset_commands, civ3::ui::main_gui_reset_commands);
CIV3_ADAPTER(main_gui_create_command_buttons, civ3::ui::main_gui_create_command_buttons);
CIV3_ADAPTER(units_control_toggle, civ3::ui::units_control_toggle);
CIV3_ADAPTER(main_gui_place_boxes, civ3::ui::main_gui_place_boxes);
CIV3_ADAPTER(main_gui_open_progress, civ3::ui::main_gui_open_progress);
CIV3_ADAPTER(main_gui_draw_unit_picture, civ3::ui::main_gui_draw_unit_picture);
CIV3_ADAPTER(main_gui_unit_strengths, civ3::ui::main_gui_unit_strengths);
CIV3_ADAPTER(main_gui_draw_passengers, civ3::ui::main_gui_draw_passengers);
CIV3_ADAPTER(main_gui_open_buttons, civ3::ui::main_gui_open_buttons);
CIV3_ADAPTER(main_gui_draw_unit_box, civ3::ui::main_gui_draw_unit_box);
CIV3_ADAPTER(main_gui_draw_players_panel, civ3::ui::main_gui_draw_players_panel);

namespace {

[[maybe_unused]] uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

// A box (left, top, right, bottom) holds (x, y).
bool within(rc::Cpu& c, uint32_t box, int32_t x, int32_t y) {
	const civ3::UiRect rect(c, box);
	return x >= rect.left() && x <= rect.right() && y <= rect.bottom() && y >= rect.top();
}

// Its `boxes`, by index: the map's 0; the panel's 1 or 2 by its command
// buttons' layout (units_control, unchecked as the original adds it); the
// turn window's 3; its multiplayer players' panel 4; and 5 [what: not
// known].
uint32_t gui_box(rc::Cpu& c, uint32_t self, uint32_t k) { return civ3::MainGui(c, self).boxes()[k].addr; }

uint32_t panel_box(rc::Cpu& c, uint32_t self) {
	return gui_box(c, self, 1) + 0x10 * static_cast<uint32_t>(civ3::MainGui(c, self).units_control());
}

// Its panel's box filled with its surface's clear colour (0xff without a
// jgl surface); and its command buttons set up again where it is open or
// the first byte of the seventh dword of interface_box_layout's record 1
// + its mode (not read by main_gui_place_boxes) is set [what: not known].
void clear_panel(rc::Cpu& c, uint32_t depth, uint32_t self) {
	const civ3::MainGui gui(c, self);
	const uint32_t jgl = gui.form().surface().jgl_surface();
	const uint32_t colour = jgl ? civ3::engine::WindowSurface(c, jgl).clear_colour_at(c, depth) : 0xff;
	civ3::direct_at<civ3::engine::form_fill_area>(c, depth, gui.form(), civ3::UiRect(c, panel_box(c, self)), colour);
	const uint32_t mode = static_cast<uint32_t>(gui.units_control());
	if (gui.open() || civ3::Bytes(c, ::source_literals::interface_box_layout.ptr()).at<uint8_t>((7 * (1 + mode) + 6) * sizeof(int32_t)).get())
		civ3::direct_at<civ3::ui::main_gui_set_up_command_buttons>(c, depth, gui);
}

// A hand cursor of the system's (0x7f89, and no image) made the arrow
// (0x7f00) again, the players' panel drawn and the window blitted.
void drop_hand_cursor(rc::Cpu& c, uint32_t depth, uint32_t self) {
	const civ3::MainGui gui(c, self);
	const civ3::Window w = gui.form().window();
	if (w.cursor_214() || w.cursor_image() || w.system_cursor() != 0x7f89) return;
	civ3::direct_at<civ3::engine::window_set_cursor>(c, depth, civ3::Window(c, self), 0x7f00);
	civ3::direct_at<civ3::ui::main_gui_draw_players_panel>(c, depth, civ3::MainGui(c, self));
	civ3::direct_at<civ3::engine::window_blit>(c, depth, gui.form());
}

// What each of its mouse's slots does first: its tooltip hidden and its
// timer reset.
void quiet(rc::Cpu& c, uint32_t depth, civ3::MainGui gui) {
	civ3::direct_at<civ3::engine::tooltip_hide>(c, depth);
	civ3::direct_at<civ3::engine::timer_reset>(c, depth, gui.timer());
}

} // namespace

// Its slot 0x74 (0x00557f00), the left button let go at (x, y): unknown_587
// cleared; nothing on the panel's box or on its box 5; the status panel's
// click (main_gui_click_status_panel) on the status panel, whose top is
// taken 0x14 higher; the players' panel's click (main_gui_click_players_panel) on that.
void civ3::ui::main_gui_left_up(rc::Cpu& c, MainGui gui, int32_t x, int32_t y) {
	constexpr uint32_t depth = 0x20;
	const uint32_t self = gui.addr;
	civ3::MainGui(c, self).unknown_587() = 0;
	quiet(c, depth, gui);
	if (within(c, panel_box(c, self), x, y)) return;
	if (x >= gui.status_left() && x <= gui.status_right() && y <= gui.status_bottom() && y >= gui.status_top() - 0x14) {
		civ3::direct_at<civ3::ui::main_gui_click_status_panel>(c, depth, gui, x, y);
		return;
	}
	if (within(c, gui_box(c, self, 5), x, y)) return;
	if (within(c, gui_box(c, self, 4), x, y)) civ3::direct_at<civ3::ui::main_gui_click_players_panel>(c, depth,
		civ3::MainGui(c, self), x, y);
}
CIV3_ADAPTER(main_gui_left_up, civ3::ui::main_gui_left_up);

// (0x005565b0) The notice of script entry `key` shown without waiting:
// the notice popup (the_notice_popup) loaded with it (flag 0x4000 in a
// network game), placed at (900, 700) and shown, then kept with `action`
// and marked shown, the text parameters saved; and a popup that runs,
// shown, modal and not the notice nor of flag 0x4000, registered again
// [guess: so that it stays above the notice].
void civ3::ui::main_gui_show_notice(rc::Cpu& c, MainGui gui, gaddr<const char> key, NoticeAction action) {
	constexpr uint32_t depth = 0xc;
	const Popup popup = direct_at<the_notice_popup>(c, depth).popup().popup();
	if (!popup) return;
	const uint32_t flags = direct_at<net::is_multiplayer>(c, depth) ? 0x4000 : 0;
	if (popup.set_script_text_at(c, depth, script_path(c).addr, key, -1, 0, flags, 0)) return;
	civ3::direct_at<civ3::ui::popup_set_position>(c, depth, civ3::Popup(c, popup.addr), 0x384, 0x2bc);
	direct_at<popup_show>(c, depth, popup, 0, 0);
	gui.notice().set(popup.addr);
	gui.notice_shown() = 1;
	gui.notice_action() = action;
	civ3::direct_at<civ3::engine::text_params_save>(c, depth);
	const uint32_t running = net::net_globals::popup_running(c).get();
	if (!running || !civ3::direct_at<civ3::engine::window_shown>(c, depth, civ3::Window(c, running))) return;
	const Popup again(c, net::net_globals::popup_running(c).get());
	if (again.flags() & 0x4000) return;
	if (again.addr != engine::window_system(c).modal_window().get() || again == popup) return;
	civ3::direct_at<civ3::engine::window_register>(c, depth, civ3::Window(c, again.addr));
}
CIV3_ADAPTER(main_gui_show_notice, civ3::ui::main_gui_show_notice);

// (0x005564b0) The turn window's box (its `boxes`' 3) filled with the
// turn window's clear colour (0xff without a jgl surface); then, with
// `whole`, the interface closed (window_close), else marked closed, its
// tooltip hidden, its timer reset, each of its buttons closed (the 42
// command buttons, the navigator's, the screens', the one at 0xff44, and
// the map's, Civilopedia's, menu's and advisors'), and it refreshed.
void civ3::ui::main_gui_close(rc::Cpu& c, MainGui gui, uint8_t whole) {
	constexpr uint32_t depth = 0xc;
	const uint32_t self = gui.addr;
	const uint32_t jgl = civ3::the_main_screen(c).turn_window().surface().jgl_surface();
	const uint32_t colour = jgl ? civ3::engine::WindowSurface(c, jgl).clear_colour_at(c, depth) : 0xff;
	civ3::direct_at<civ3::engine::form_fill_area>(c, depth, civ3::Form(c, civ3::the_main_screen(c).turn_window().addr), civ3::UiRect(c, gui_box(c, self, 3)), colour);
	if (whole) {
		civ3::direct_at<civ3::ui::window_close>(c, depth, civ3::Window(c, self));
		return;
	}
	gui.open() = 0;
	quiet(c, depth, gui);
	const auto close = [&](uint32_t button) { ::civ3::Window(c, button).close_at(c, depth); };
	for (uint32_t k = 0; k < 42; ++k) close(gui.command_buttons()[k].addr);
	for (uint32_t k = 0; k < 8; ++k) close(gui.navigator_buttons()[k].addr);
	for (uint32_t k = 0; k < 6; ++k) close(gui.screen_buttons()[k].addr);
	close(gui.button_ff44().addr);
	for (const uint32_t b : {gui.map_button().addr, gui.civilopedia_button().addr, gui.menu_button().addr, gui.advisors_button().addr})
		close(b);
	::civ3::Window(c, self).refresh_at(c, depth);
}
CIV3_ADAPTER(main_gui_close, civ3::ui::main_gui_close);

// (0x00553b40) Its log's messages drawn in its panel's third box, where it
// is open and has its 16-point font: the box cleared and clipped to, then
// from the oldest each message added in the last 14 seconds, below the one
// before (8 apart) from the box's top and 10 in from its left: a chat
// message's sender's leader name and ": " in the sender's colours (cut to
// "...: " within 90 pixels), then the message in yellow; and, where it
// ends above the box's bottom, the turn window's backing of it filled and
// shaded. An older message is cleared from its slot (its box cleared on
// both, where it had a time). The font, the style and the clip after.
void civ3::ui::main_gui_draw_messages(rc::Cpu& c, MainGui gui) {
	// The two backings' boxes and the clip it saves, where the original's
	// frame has them, as their addresses are passed on.
	constexpr uint32_t depth = 0x58;
	const Frame slots(c);
	const UiRect first_box = slots.local<UiRect>(0x30), second_box = slots.local<UiRect>(0x20);
	const Clip clip = slots.local<Clip>(0x10);
	const uint32_t self = gui.addr;
	const uint32_t surface = gui.form().surface().addr;
	const uint32_t box = gui_box(c, self, 3);
	const UiRect bounds(c, box);
	int32_t y = bounds.top().get() + 2;
	const auto clear_of = [&](uint32_t jgl) { return jgl ? civ3::engine::WindowSurface(c, jgl).clear_colour_at(c, depth) : 0xffu; };
	const uint32_t turn_jgl = civ3::the_main_screen(c).turn_window().surface().jgl_surface();
	const uint32_t turn_clear = clear_of(turn_jgl);
	civ3::direct_at<civ3::engine::surface_reset_links>(c, depth, civ3::Surface(c, surface));
	const auto own_jgl = [&] { return civ3::Surface(c, surface).jgl_surface().get(); };
	civ3::direct_at<civ3::engine::form_fill_area>(c, depth, gui.form(), civ3::UiRect(c, box), clear_of(own_jgl()));
	if (const uint32_t jgl = own_jgl()) JglSurface(c, jgl).get_clip_at(c, depth, clip);
	civ3::direct_at<civ3::engine::surface_set_clip>(c, depth, civ3::Surface(c, surface), civ3::Clip(c, box));
	if (gui.open() && gui.font_16().get()) {
		const uint32_t font = civ3::Surface(c, surface).fonts()[0].get();
		const uint32_t bold = civ3::ui::font_get_at(c, depth + 4, 0x10, 2, 0).addr;
		const uint32_t italic = civ3::ui::font_get_at(c, depth + 8, 0x10, 1, 0).addr;
		civ3::direct_at<civ3::engine::surface_set_font>(c, depth, civ3::Surface(c, surface),
			civ3::DrawingFont(c, gui.font_16().get()), civ3::DrawingFont(c, italic), civ3::DrawingFont(c, bold),
			civ3::DrawingFont(c, 0));
		const auto width = [&](uint32_t text) { return static_cast<int32_t>(civ3::direct_at<civ3::engine::surface_text_width>(c,
			depth, civ3::Surface(c, surface), text)); };
		const auto line = [&] { return static_cast<int32_t>(civ3::direct_at<civ3::engine::surface_line_height>(c,
			depth, civ3::Surface(c, surface))); };
		const auto draw = [&](uint32_t text, int32_t x, int32_t at, int32_t w) {
			return static_cast<int32_t>(civ3::direct_at<civ3::engine::surface_draw_wrapped_at>(c, depth,
				civ3::Surface(c, surface), text, x, at, w));
		};
		const auto backing = [&](UiRect at, int32_t top, int32_t right, int32_t bottom) {
			at.left() = 0xa;
			at.top() = top;
			at.right() = right;
			at.bottom() = bottom;
			civ3::direct_at<civ3::engine::form_fill_area>(c, depth, civ3::Form(c, civ3::the_main_screen(c).turn_window().addr), civ3::UiRect(c, at.addr), turn_clear);
			civ3::direct_at<civ3::engine::surface_fill_pattern>(c, depth,
				civ3::the_main_screen(c).turn_window().surface(), civ3::Clip(c, at.addr),
				civ3::Surface(c, civ3::the_main_screen(c).surface().addr), 0x28,
				civ3::the_scenario(c).explosion_palette().get());
		};
		const auto temp = [&] { return Bytes(c, civ3::temp_str(c).addr); };
		const int32_t next = gui.next_message();
		for (int32_t k = next == 0xb ? 0 : next + 1; k != gui.next_message(); k = k == 0xb ? 0 : k + 1) {
			const uint32_t time = gui.message_time()[u32(k)];
			if (civ3::platform_at<platform::timer::milliseconds>(c, depth) - time > 0x36b0) {
				if (static_cast<int32_t>(time) > 0) {
					civ3::direct_at<civ3::engine::form_fill_area>(c, depth, gui.form(), civ3::UiRect(c, box), clear_of(own_jgl()));
					civ3::direct_at<civ3::engine::form_fill_area>(c, depth, civ3::Form(c, civ3::the_main_screen(c).turn_window().addr), civ3::UiRect(c, box), turn_clear);
				}
				const Bytes none(c, ::civ3::source_literals::str_none.ptr());
				Bytes(c, gui.messages()[u32(k)].addr).strcpy(none);
				gui.message_time()[u32(k)] = 0;
				gui.message_from()[u32(k)] = -1;
				continue;
			}
			int32_t x = bounds.left().get() + 10;
			const int32_t top = y;
			civ3::temp_str(c).bytes()[0] = 0;
			if (const int32_t from = gui.message_from()[u32(k)]; from > -1) {
				const civ3::Player p = civ3::player(c, u32(from));
				const uint32_t text_colour = civ3::direct_at<civ3::players::text_color>(c, depth + 8, p);
				const uint32_t dark = civ3::direct_at<civ3::players::dark_color>(c, depth + 0xc, p);
				civ3::direct_at<civ3::engine::surface_set_style0>(c, depth, civ3::Surface(c, surface), dark,
					text_colour, 2, 2);
				const Bytes name(c, civ3::direct_at<civ3::players::leader_name>(c, depth, p));
				std::string s = std::string(name.str()) + ": ";
				temp().copy(s.c_str(), s.size() + 1);
				if (width(civ3::temp_str(c).addr) > 0x5a) {
					// The width of "...: " is asked before the text's each time.
					for (;;) {
						const int32_t ellipsis = width(::source_literals::str_ellipsis_colon.ptr().addr);
						if (width(civ3::temp_str(c).addr) <= 0x5a - ellipsis) break;
						civ3::temp_str(c).bytes()[static_cast<uint32_t>(temp().str().size()) - 1] = 0;
					}
					(temp() + static_cast<uint32_t>(temp().str().size())).copy(Bytes(c, ::source_literals::str_ellipsis_colon.ptr()), 6);
				}
				draw(civ3::temp_str(c).addr, x, y, 0x5a);
				x += width(civ3::temp_str(c).addr) < 0x5a ? width(civ3::temp_str(c).addr) : 0x5a;
			}
			civ3::direct_at<civ3::engine::surface_set_style0>(c, depth, civ3::Surface(c, surface), 0x80007fffu, ~0u,
				2, 2);
			const int32_t bottom = draw(gui.messages()[u32(k)].addr, x, y, 0x118 - width(civ3::temp_str(c).addr));
			if (bottom < line() + bounds.bottom().get()) {
				if (top < bottom - line()) {
					const int32_t from_top = top - 2;
					backing(first_box, from_top, 0x122, from_top + (bottom - top - line() + 2));
				}
				const int32_t tall = line() + 2;
				const int32_t right = hud_last_text_x(c).get() + 0xa;
				const int32_t last = bottom - line() - 2;
				backing(second_box, last, right, last + tall);
			}
			y = bottom + 8;
		}
		civ3::direct_at<civ3::engine::surface_set_font>(c, depth, civ3::Surface(c, surface),
			civ3::DrawingFont(c, font), civ3::DrawingFont(c, 0), civ3::DrawingFont(c, 0), civ3::DrawingFont(c, 0));
		civ3::direct_at<civ3::engine::surface_set_style0>(c, depth, civ3::Surface(c, surface), 0x80000000, ~0u, 2,
			2);
	}
	civ3::direct_at<civ3::engine::surface_set_clip>(c, depth, civ3::Surface(c, surface), clip);
}
CIV3_ADAPTER(main_gui_draw_messages, civ3::ui::main_gui_draw_messages);

// (0x005587e0) Its constructor: its form; its advisors', menu's, map's and
// Civilopedia's buttons, the navigator's eight and the screens' seven; the
// navigator's map view; the notice window (a popup and a form after it, of
// the popup's vtables, its 0x2134 cleared); the progress window; its
// sprites; its two timers; its 42 command buttons; its vtables; and its
// fields as a game finds them: no unit painted or pictured (-1), no
// notice (its advisor 6), open, its panel's mode 0, and its art's loaded
// paths empty.
uint32_t civ3::ui::main_gui_construct(rc::Cpu& c, MainGui gui) {
	constexpr uint32_t depth = 0x20;
	const uint32_t self = gui.addr;
	civ3::direct_at<civ3::engine::form_construct>(c, depth, gui.form());
	for (const uint32_t b : {gui.advisors_button().addr, gui.menu_button().addr, gui.map_button().addr, gui.civilopedia_button().addr})
		civ3::direct_at<civ3::ui::button_construct>(c, depth, civ3::Button(c, b));
	const auto array = [&](uint32_t at, uint32_t size, int32_t n, uint32_t ctor, uint32_t dtor) {
		civ3::direct_at<civ3::crt::eh_vector_constructor_iterator>(c, depth, civ3::gaddr<void>(at), size, n, ctor, dtor);
	};
	array(gui.navigator_buttons().addr, civ3::Button::size, 8, civ3::code_of<&civ3::ui::button_construct>().addr, civ3::code_of<&civ3::ui::button_destruct>().addr);
	array(gui.screen_buttons().addr, civ3::Button::size, 7, civ3::code_of<&civ3::ui::button_construct>().addr, civ3::code_of<&civ3::ui::button_destruct>().addr);
	civ3::direct_at<civ3::ui::map_view_construct>(c, depth, gui.navigator().addr);
	const GamePopup notice = gui.notice_window();
	direct_at<popup_construct>(c, depth, notice.popup());
	direct_at<engine::form_construct>(c, depth, notice.head());
	notice.popup().form().window().vtable() = CIV3_VTABLE(popup_vtable).addr;
	notice.popup().form().surface().vtable() = CIV3_VTABLE(popup_part_vtable).addr;
	notice.with_advisor() = 0;
	civ3::direct_at<civ3::engine::progress_window_construct>(c, depth, gui.progress().addr);
	const auto sprite = [&](uint32_t at) { civ3::direct_at<civ3::engine::sprite_construct>(c, depth,
		civ3::Sprite(c, at)); };
	const auto sprites = [&](uint32_t at, int32_t n) {
		array(at, civ3::MainGui::sprite_size, n, civ3::code_of<&civ3::engine::sprite_construct>().addr, civ3::code_of<&civ3::engine::sprite_destruct>().addr);
	};
	sprite(gui.game_end_image().addr);
	sprite(gui.player_list_divider().addr);
	sprite(gui.image(0));
	for (const uint32_t k : {1u, 4u, 7u}) sprites(gui.image(k), k == 7 ? 0x20 : 3);
	for (const uint32_t k : {39u, 42u, 45u, 48u, 51u}) sprites(gui.image(k), 3);
	sprites(gui.image(54), 0xba);
	for (const uint32_t k : {240u, 241u, 242u}) sprite(gui.image(k));
	sprites(gui.image(243), 3);
	sprites(gui.image(246), 3);
	for (const uint32_t k : {249u, 250u, 251u}) sprite(gui.image(k));
	civ3::direct_at<civ3::engine::timer_construct>(c, depth, gui.timer());
	civ3::direct_at<civ3::engine::timer_construct>(c, depth, gui.second_timer());
	array(gui.command_buttons().addr, sizeof(civ3::CommandButtonLayout), 42, civ3::code_of<&civ3::ui::command_button_construct>().addr,
	      civ3::code_of<&civ3::ui::command_button_destruct>().addr);
	gui.form().window().vfptr() = CIV3_VTABLE(main_gui_vtable);
	gui.form().surface().vfptr() = CIV3_VTABLE(main_gui_part_vtable);
	gui.painted_unit() = -1;
	gui.picture_unit() = -1;
	gui.notice_mood() = 0;
	gui.notice_advisor() = 6;
	gui.progress_open() = 0;
	gui.boxes_placed() = 0;
	gui.unknown_584() = 0;
	gui.open() = 1;
	gui.notice_shown() = 0;
	gui.unknown_587() = 0;
	gui.units_control() = 0;
	gui.notice().set(0);
	// Its art's paths as loaded, so that its load reads every picture
	// anew (main_gui_load_art).
	for (uint32_t k = 0; k < 4; ++k) gui.loaded_cycle_buttons()[k].bytes()[0] = 0;
	for (uint32_t k = 0; k < 2; ++k) gui.loaded_next_turn()[k].bytes()[0] = 0;
	gui.loaded_global_warming().bytes()[0] = 0;
	for (uint32_t k = 0; k < 6; ++k) gui.loaded_boxes()[k].bytes()[0] = 0;
	for (uint32_t k = 0; k < 2; ++k) gui.loaded_menu_buttons()[k].bytes()[0] = 0;
	for (uint32_t k = 0; k < 3; ++k) gui.loaded_player_list_arrows()[k].bytes()[0] = 0;
	gui.loaded_player_list_bar().bytes()[0] = 0;
	gui.loaded_player_list_parts().bytes()[0] = 0;
	gui.loaded_labels().bytes()[0] = 0;
	for (uint32_t k = 0; k < 4; ++k) gui.loaded_buttons()[k].bytes()[0] = 0;
	return self;
}
CIV3_ADAPTER(main_gui_construct, civ3::ui::main_gui_construct);

// (0x005574d0) It started for a game: its fonts (12 points, 16, and three
// more of 12), its window the screen's size (of the main screen) cleared,
// its boxes and command buttons laid out, its log emptied, its menu's
// buttons made, the map's button made at its box's corner (7, 0x3a; id
// 0x2a, labels 0 and 8) and closed, its navigator's buttons and players'
// panel made, the navigator laid out in its box; then the menu's buttons
// opened, and it opened (refreshed where it was not yet), twice where it
// was not open.
void civ3::ui::main_gui_start(rc::Cpu& c, MainGui gui) {
	constexpr uint32_t depth = 0x14;
	const uint32_t self = gui.addr;
	const auto font = [&](uint32_t size) {
		return civ3::ui::font_get_at(c, depth, static_cast<int32_t>(size), 0, 0).addr;
	};
	gui.font_12().set(font(0xc));
	gui.font_16().set(font(0x10));
	for (uint32_t k = 0; k < 3; ++k) gui.fonts_12()[k].set(font(0xc));
	civ3::direct_at<civ3::engine::window_create>(c, depth, gui.form(), 0, 0,
		civ3::the_scenario(c).screen_width().get(), civ3::the_scenario(c).screen_height().get(), 0, 0x1000020,
		civ3::Window(c, civ3::the_main_screen(c).addr), civ3::Window(c, 0), civ3::engine::WindowFrameMetrics(c, 0));
	const uint32_t jgl = gui.form().surface().jgl_surface();
	direct_at<engine::form_clear>(c, depth, gui.form(), jgl ? engine::WindowSurface(c, jgl).clear_colour_at(c, depth) : 0xff);
	civ3::direct_at<civ3::ui::main_gui_place_boxes>(c, depth, civ3::MainGui(c, self));
	civ3::direct_at<civ3::ui::main_gui_create_command_buttons>(c, depth, civ3::MainGui(c, self));
	gui.next_message() = 0;
	gui.jump_at() = 0;
	const Bytes none(c, ::civ3::source_literals::str_none.ptr());
	for (uint32_t k = 0; k < 12; ++k) {
		gui.message_time()[k] = 0;
		gui.message_from()[k] = -1;
		Bytes(c, gui.messages()[k].addr).strcpy(none);
		gui.message_x()[k] = -1;
		gui.message_y()[k] = -1;
	}
	civ3::direct_at<civ3::ui::main_gui_make_menu_buttons>(c, depth, civ3::MainGui(c, self));
	gui.unknown_587() = 0;
	const uint32_t map = gui.map_button().addr;
	civ3::direct_at<civ3::ui::button_create>(c, depth, civ3::Button(c, map), gui.labels()[0].addr, 0x2a,
		civ3::UiRect(c, gui.boxes()[0].addr).left().get() + 7,
		civ3::UiRect(c, gui.boxes()[0].addr).top().get() + 0x3a, 0xf, 0xf, self, 0);
	for (uint32_t k = 0; k < 3; ++k) gui.map_button().images()[k] = gui.image(4 + k);
	civ3::direct_at<civ3::ui::button_set_tooltip>(c, depth, civ3::Button(c, map), gui.labels()[8].addr);
	gui.map_button().unknown_630() = 0;
	::civ3::Window(c, map).close_at(c, depth);
	civ3::direct_at<civ3::ui::main_gui_make_navigator_buttons>(c, depth, civ3::MainGui(c, self));
	civ3::direct_at<civ3::ui::main_gui_lay_out_players_panel>(c, depth, civ3::MainGui(c, self));
	civ3::direct_at<civ3::ui::map_view_lay_out>(c, depth, civ3::MapView(c, gui.navigator().addr),
		static_cast<int32_t>(0xffffffff), static_cast<int32_t>(0xffffffff), 1);
	const auto open = [&] {
		for (const uint32_t b : {gui.civilopedia_button().addr, gui.menu_button().addr, gui.advisors_button().addr})
			::civ3::Window(c, b).open_at(c, depth, 0);
		if (!gui.open()) {
			gui.open() = 1;
			::civ3::Window(c, self).refresh_at(c, depth);
		} else {
			civ3::direct_at<civ3::ui::window_open>(c, depth, civ3::Window(c, self), 0);
		}
	};
	if (!gui.open()) open();
	open();
}
CIV3_ADAPTER(main_gui_start, civ3::ui::main_gui_start);

// (0x00551a30) Its menu's, Civilopedia's and advisors' buttons made at its
// top left (ids 0x31 to 0x33, 0x15, 0x39 and 0x5e across, 0xc down, 0x24 or
// 0x22 by 0x1e), each with three of its images, a fourth and the main
// screen's surface, and a label as its tooltip, kept in a buffer of its own
// (the advisors' in the log's thirteenth slot, which no message takes),
// and closed.
void civ3::ui::main_gui_make_menu_buttons(rc::Cpu& c, MainGui gui) {
	constexpr uint32_t depth = 0x14;
	const auto make = [&](uint32_t button, uint32_t id, uint32_t x, uint32_t width, uint32_t first, uint32_t fourth,
	                      uint32_t buffer, uint32_t label) {
		civ3::direct_at<civ3::ui::button_create>(c, depth, civ3::Button(c, button), 0, static_cast<int32_t>(id),
			static_cast<int32_t>(x), 0xc, static_cast<int32_t>(width), 0x1e, gui.addr, 0);
		for (uint32_t k = 0; k < 3; ++k) civ3::Button(c, button).images()[k] = gui.image(first + k);
		civ3::Button(c, button).alpha() = gui.image(fourth);
		civ3::Button(c, button).unknown_664() = civ3::the_main_screen(c).surface().addr;
		Bytes(c, buffer).at<uint8_t>(0).set(0);
		civ3::temp_str(c).bytes()[0] = 0;
		const uint32_t text = civ3::direct_at<civ3::engine::text_buffer_check_ptr>(c, depth,
			civ3::StringPool(c, civ3::the_text_buffer(c).addr), civ3::text_labels(c)[label / 4].get()).addr;
		const auto copy = [&](uint32_t to, uint32_t from) {
			Bytes(c, to).strcpy(Bytes(c, from));
		};
		copy(civ3::temp_str(c).addr, text);
		copy(buffer, civ3::temp_str(c).addr);
		civ3::direct_at<civ3::ui::button_set_tooltip>(c, depth, civ3::Button(c, button), buffer);
		civ3::Button(c, button).unknown_630() = 0;
		::civ3::Window(c, button).close_at(c, depth);
	};
	make(gui.menu_button().addr, 0x31, 0x15, 0x24, 48, 45, gui.menu_tooltip().addr, 0x7cc);
	make(gui.civilopedia_button().addr, 0x32, 0x39, 0x24, 51, 46, gui.civilopedia_tooltip().addr, 0x514);
	make(gui.advisors_button().addr, 0x33, 0x5e, 0x22, 1, 47, gui.messages()[12].addr, 0x7c8);
}
CIV3_ADAPTER(main_gui_make_menu_buttons, civ3::ui::main_gui_make_menu_buttons);

// (0x00551de0) Its screens' buttons and its navigator's made by its status
// panel, closed, with its navigator's modes reset (the cities' and the
// units' 0, the like units' -1) and the end of the turn's box unhovered
// (-1): the screens' seven, 0xf square, at 0x10e across and from 0x1e
// below the panel's middle 0x11 apart (ids 0x2b on, their labels 2 on as
// their text and 10 on as their tooltips); and the navigator's, ids 0x34
// to 0x3b, along the panel's middle, each with its images (by its mode
// for the modes' buttons and the group's moves) and its label as its
// tooltip.
void civ3::ui::main_gui_make_navigator_buttons(rc::Cpu& c, MainGui gui) {
	constexpr uint32_t depth = 0x1c;
	const int32_t left = gui.status_left();
	gui.end_turn_hovered() = -1;
	gui.end_turn_hover() = -1;
	gui.end_turn_picture() = 1;
	gui.city_mode() = 0;
	gui.unit_mode() = 0;
	gui.like_units() = -1;
	const int32_t middle = (gui.status_bottom() - gui.status_top()) / 2 + gui.status_top();
	const auto label = [&](uint32_t k) { return gui.labels()[k].addr; };
	const auto make = [&](uint32_t button, uint32_t text, uint32_t id, int32_t x, int32_t y, uint32_t w, uint32_t h,
	                      std::initializer_list<uint32_t> images, uint32_t tooltip) {
		civ3::direct_at<civ3::ui::button_create>(c, depth, civ3::Button(c, button), text, static_cast<int32_t>(id),
			x, y, static_cast<int32_t>(w), static_cast<int32_t>(h), gui.addr, 0);
		uint32_t slot = 0;
		const civ3::Button control(c, button);
		for (const uint32_t image : images) {
			if (slot < 3) control.images()[slot] = image;
			else control.alpha() = image;
			++slot;
		}
		civ3::direct_at<civ3::ui::button_set_tooltip>(c, depth, civ3::Button(c, button), tooltip);
		civ3::Button(c, button).unknown_630() = 0;
		::civ3::Window(c, button).close_at(c, depth);
	};
	const auto images = [&](uint32_t first) {
		return std::array<uint32_t, 4>{gui.image(first), gui.image(first + 1), gui.image(first + 2), gui.image(first + 3)};
	};
	for (uint32_t k = 0; k < 7; ++k) {
		const uint32_t button = k < 6 ? gui.screen_buttons()[k].addr : gui.button_ff44().addr;
		make(button, label(2 + k), 0x2b + k, left + 0x10e, middle + 0x1e + 0x11 * static_cast<int32_t>(k), 0xf, 0xf,
		     {gui.image(4), gui.image(5), gui.image(6)}, label(10 + k));
	}
	const auto nav = [&](uint32_t k) { return gui.navigator_buttons()[k].addr; };
	const auto put4 = [&](uint32_t button, uint32_t text, uint32_t id, int32_t x, int32_t y, uint32_t w, uint32_t first,
	                      uint32_t tooltip) {
		const auto i = images(first);
		make(button, text, id, x, y, w, 0x1c, {i[0], i[1], i[2], i[3]}, tooltip);
	};
	put4(nav(0), 0, 0x34, left + 0x3c, middle - 0x10, 0xe, 7, label(20));
	put4(nav(1), 0, 0x35, left + 0x4b, middle - 0x11, 0x1c, 7 + 4 * ((gui.city_mode() != 0) + 4), label(0x16 + (gui.city_mode() != 0)));
	put4(nav(2), 0, 0x36, left + 0x68, middle - 0x11, 0xe, 11, label(21));
	// The group's moves, lit where the like units' move is on.
	const bool like = gui.like_units() == 1;
	make(nav(6), 0, 0x3a, left + 0x80, middle - 0x11, 0x1c, 0x1c,
	     {gui.image(like ? 17 : 15), gui.image(like ? 17 : 16), gui.image(17), gui.image(18)}, label(24));
	make(nav(7), 0, 0x3b, left + 0x9d, middle - 0x11, 0x1c, 0x1c,
	     {gui.image(like ? 21 : 19), gui.image(like ? 21 : 20), gui.image(21), gui.image(22)}, label(25));
	put4(nav(3), 0, 0x37, left + 0xc3, middle - 0x10, 0xe, 7, label(16));
	put4(nav(4), 0, 0x38, left + 0xd2, middle - 0x11, 0x1c, 7 + 4 * ((gui.unit_mode() != 0) + 6), label(0x12 + (gui.unit_mode() != 0)));
	put4(nav(5), 0, 0x39, left + 0xef, middle - 0x11, 0xe, 11, label(17));
}
CIV3_ADAPTER(main_gui_make_navigator_buttons, civ3::ui::main_gui_make_navigator_buttons);

// (0x00551d10) Its multiplayer players' panel laid out at its box's corner
// (x, y), its rows shown: its toggle (0x124 to 0x14c across, 7 to 0x25
// down), the box beside it (0x194 to 0x1c4, 3 to 0x15) and each of its eight
// rows 0x1c apart, a mark (0x102 to 0x114) and a box (0xd to 0x26).
void civ3::ui::main_gui_lay_out_players_panel(rc::Cpu& c, MainGui gui) {
	const int32_t x = civ3::UiRect(c, gui.boxes()[4].addr).left().get(),
	              y = civ3::UiRect(c, gui.boxes()[4].addr).top().get();
	gui.players_expanded() = 1;
	gui.toggle_hovered() = 0;
	const auto put = [&](auto box, int32_t l, int32_t t, int32_t r, int32_t b) {
		box[0] = l;
		box[1] = t;
		box[2] = r;
		box[3] = b;
	};
	put(gui.players_box_13f28(), x + 0x194, y + 3, x + 0x1c4, y + 0x15);
	put(gui.players_toggle(), x + 0x124, y + 7, x + 0x14c, y + 0x25);
	for (uint32_t k = 0; k < 8; ++k) {
		const int32_t row = y + 0x15 + 0x1c * static_cast<int32_t>(k);
		put(gui.players_marks()[k], x + 0x102, row - 0x10, x + 0x114, row + 1);
		put(gui.players_rows()[k], x + 0xd, row - 0x11, x + 0x26, row);
	}
}
CIV3_ADAPTER(main_gui_lay_out_players_panel, civ3::ui::main_gui_lay_out_players_panel);

// (0x00555cc0) A click at (x, y) on its players' panel. A notice shown with
// an advisor's picture is dismissed: below the picture its action (if any)
// is run with what the notice window's showing gives, the text parameters
// restored first; on the picture that advisor's screen opens. Then the
// toggle shows or hides the rows (and the panel is refreshed); without the
// rows the first row's mark marks the screen player, with them each row's
// mark its player's (from player 1).
void civ3::ui::main_gui_click_players_panel(rc::Cpu& c, MainGui gui, int32_t x, int32_t y) {
	constexpr uint32_t depth = 0x14;
	const uint32_t self = gui.addr;
	if (gui.notice_shown() && gui.notice_advisor() < 6) {
		const uint32_t era = u32(civ3::player(c, u32(civ3::the_main_screen(c).screen_player())).era());
		const uint32_t picture =
		    hud_advisor_sprites(c)[u32(gui.notice_mood()) + (era + u32(gui.notice_advisor()) * 4) * 4].addr;
		const int32_t height = civ3::Sprite(c, picture).height();
		gui.notice_shown() = 0;
		const auto dismiss = [&] {
			if (const uint32_t notice = gui.notice().get()) {
				civ3::direct_at<civ3::ui::popup_reset>(c, depth, civ3::Popup(c, notice));
				gui.notice().set(0);
			}
		};
		dismiss();
		if (y > height) {
			if (const civ3::NoticeAction action = gui.notice_action(); action) {
				civ3::direct_at<civ3::engine::text_params_restore>(c, depth);
				const int32_t shown = civ3::direct_at<civ3::ui::popup_show>(c, depth, gui.notice_window().popup(), 0, 0);
				action.at(c, depth, shown);
			}
		} else {
			civ3::direct_at<civ3::ui::advisors_open>(c, depth, civ3::the_advisors(c),
				gui.notice_advisor());
		}
	}
	const auto toggle = [&](uint32_t index) { hud_marks(c)[index] = hud_marks(c)[index].get() == 0; };
	if (within(c, gui.players_toggle().addr, x, y)) {
		gui.players_expanded() = gui.players_expanded() == 0;
		::civ3::Window(c, self).refresh_at(c, depth);
		return;
	}
	if (!gui.players_expanded()) {
		if (within(c, gui.players_marks()[0].addr, x, y)) {
			toggle(u32(civ3::the_main_screen(c).screen_player()));
			::civ3::Window(c, self).refresh_at(c, depth);
		}
		return;
	}
	for (uint32_t k = 0; k < 8; ++k)
		if (within(c, gui.players_marks()[k].addr, x, y)) {
			toggle(1 + k);
			::civ3::Window(c, self).refresh_at(c, depth);
			return;
		}
}
CIV3_ADAPTER(main_gui_click_players_panel, civ3::ui::main_gui_click_players_panel);

// (0x00555ed0) A click at (x, y) on its navigator: within the navigator's
// box less the margins the map's shape leaves (above and below a map wider
// than high, at the sides of one higher than wide), unknown_587 set and the
// navigator's view clicked (map_view_click) at the point within it.
void civ3::ui::main_gui_click_map(rc::Cpu& c, MainGui gui, int32_t x, int32_t y) {
	const civ3::MapView view(c, gui.navigator().addr);
	int32_t dx = 0, dy = 0;
	if (view.aspect() > 1)
		dy = (view.box_height() - view.height()) / 2;
	else if (view.aspect() < 1)
		dx = (view.box_width() - view.width()) / 2;
	const auto box = [&](uint32_t k) { return int32_t{gui.navigator_rect()[k]}; };
	const int32_t left = box(0) + dx, top = box(1) + dy, right = box(2) - dx, bottom = box(3) - dy;
	if (x < left || x > right || y > bottom || y < top) return;
	gui.unknown_587() = 1;
	civ3::direct_at<civ3::ui::map_view_click>(c, 0x20, view, x - left, y - top);
}
CIV3_ADAPTER(main_gui_click_map, civ3::ui::main_gui_click_map);

// Its slot 0x78 (0x00557fe0), the left button pressed at (x, y): the map's
// click (main_gui_click_map) on the map's box.
void civ3::ui::main_gui_left_down(rc::Cpu& c, MainGui gui, int32_t x, int32_t y) {
	const uint32_t self = gui.addr;
	quiet(c, 4, gui);
	if (within(c, gui_box(c, self, 0), x, y))
		civ3::direct_at<civ3::ui::main_gui_click_map>(c, 4, civ3::MainGui(c, self), x, y);
}
CIV3_ADAPTER(main_gui_left_down, civ3::ui::main_gui_left_down);

// Its slot 0x80 (0x00558030), the right button let go at (x, y):
// unknown_587 cleared. The original goes on to compare (x, y) with the map's
// and the panel's boxes and, on the panel's, writes the box's top over its x
// argument, which its `ret` pops: nothing reads that slot after (its one
// caller, window_right_up's pointer_event in civ3/engine/window_input.cpp, is
// hand-written; kept.toml lists no frame bytes), so the rewrite stops here.
void civ3::ui::main_gui_right_up(rc::Cpu& c, MainGui gui, uint32_t, uint32_t) {
	gui.unknown_587() = 0;
	quiet(c, 4, gui);
	return;
}
CIV3_ADAPTER(main_gui_right_up, civ3::ui::main_gui_right_up);

// Its slot 0x70 (0x005580a0), the mouse's at (x, y) [guess: as it leaves]:
// a hand cursor of the system's (0x7f89, and no image) made the arrow
// (0x7f00) again, the players' panel drawn and the window blitted.
void civ3::ui::main_gui_drop_hand_cursor(rc::Cpu& c, MainGui gui, uint32_t, uint32_t) {
	quiet(c, 4, gui);
	drop_hand_cursor(c, 4, gui.addr);
	return;
}
CIV3_ADAPTER(main_gui_drop_hand_cursor, civ3::ui::main_gui_drop_hand_cursor);

// Its slot 0x6c (0x00558100), the mouse moved to (x, y): a drag on the
// navigator while its click holds (unknown_587) the navigator's click
// again; the end of the turn's box drawn lit or not as the pointer comes
// onto it (with a sound) or leaves it, where it is open; the players'
// panel's toggle refreshed as the pointer comes onto it (with a sound) or
// leaves it; with sounds on, a sound as the pointer comes onto a mark of
// the panel (the first, without its rows; else a row's of a player in the
// game, players 1 to 8); and the system's hand cursor dropped.
void civ3::ui::main_gui_mouse_move(rc::Cpu& c, MainGui gui, int32_t x, int32_t y) {
	constexpr uint32_t depth = 0x24;
	const uint32_t self = gui.addr;
	if (gui.unknown_587() && within(c, gui.navigator_rect().addr, x, y)) {
		quiet(c, depth, gui);
		civ3::direct_at<civ3::ui::main_gui_click_map>(c, depth, civ3::MainGui(c, self), x, y);
	}
	const auto sound = [&](uint32_t d) { civ3::direct_at<civ3::engine::feedback_play>(c, d,
		::civ3::source_literals::str_mouseoverleft.ptr().addr); };
	const auto sounds = [&](uint32_t d) { return civ3::direct_at<civ3::engine::feedback_on>(c, d) != 0; };
	{
		const int32_t left = gui.status_left(), top = (gui.status_bottom() - gui.status_top()) / 2 + gui.status_top();
		const bool on = x >= left && x <= left + 0x2f && y <= top + 0x1c && y >= top;
		gui.end_turn_hover() = on ? 1 : 0;
		if (gui.end_turn_hovered() != gui.end_turn_hover()) {
			if (on && sounds(depth)) sound(depth + 4);
			if (gui.open())
				civ3::direct_at<civ3::engine::sprite_draw_for_hud>(c, depth,
					civ3::Sprite(c, gui.image(on ? 40 : 39)), civ3::Sprite(c, gui.image(on ? 43 : 42)),
					civ3::Surface(c, civ3::the_main_screen(c).surface().addr),
					gui.form().surface(), u32(left), u32(top), civ3::Palette(c, 0));
			gui.end_turn_hovered() = gui.end_turn_hover();
		}
	}
	if (within(c, gui.players_toggle().addr, x, y)) {
		if (!gui.toggle_hovered()) {
			if (sounds(depth)) sound(depth + 4);
			gui.toggle_hovered() = 1;
			::civ3::Window(c, self).refresh_at(c, depth);
		}
	} else if (gui.toggle_hovered()) {
		gui.toggle_hovered() = 0;
		::civ3::Window(c, self).refresh_at(c, depth);
	}
	if (sounds(depth)) {
		if (!gui.players_expanded()) {
			if (within(c, gui.players_marks()[0].addr, x, y)) {
				if (!gui.mark_hovered()) {
					gui.mark_hovered() = 1;
					sound(depth + 4);
				}
			} else {
				gui.mark_hovered() = 0;
			}
		} else {
			const civ3::Game game = civ3::the_game(c);
			uint32_t k = 0;
			for (; k < 8; ++k) {
				const uint32_t id = u32(civ3::player(c, k + 1).id());
				if ((game.player_bits() & (1u << (id & 0x1f))) && within(c, gui.players_marks()[k].addr, x, y)) break;
			}
			if (k < 8 && !gui.mark_hovered()) sound(depth + 4);
			gui.mark_hovered() = k < 8;
		}
	}
	drop_hand_cursor(c, depth, self);
}
CIV3_ADAPTER(main_gui_mouse_move, civ3::ui::main_gui_mouse_move);

// (0x005534c0) Its navigator drawn on `surface` with its corner at (x, y):
// the map's box cleared first where `surface` is its own; then, where it
// is open (and the map redrawn first with `redo`), the navigator's box the
// map's less 0x1a at the sides and 0xc above and below (and a pixel lower),
// a frame of its size at (x + 0x1a, y + 0xc) filled black, the lines that
// end the map's shape (above and below a map wider than high, at the sides
// of one higher than wide) in yellow, the navigator (map_view_draw, with
// `a`) in it and its border's sprites over it, the map's button opened and
// the players' panel drawn; the sight drawn again where the navigator asks.
void civ3::ui::main_gui_draw_navigator(rc::Cpu& c, MainGui gui, Surface surface, int32_t x, int32_t y, uint32_t mode, uint8_t redraw) {
	constexpr uint32_t depth = 0x20;
	const uint32_t self = gui.addr;
	const uint32_t own = gui.form().surface().addr;
	if (surface.addr == own) {
		const uint32_t jgl = civ3::Surface(c, own).jgl_surface();
		const uint32_t colour = jgl ? civ3::engine::WindowSurface(c, jgl).clear_colour_at(c, 8) : 0xff;
		civ3::direct_at<civ3::engine::form_fill_area>(c, 8, gui.form(), civ3::UiRect(c, gui_box(c, self, 0)), colour);
	}
	if (!gui.open()) return;
	if (static_cast<uint8_t>(redraw)) civ3::direct_at<civ3::ui::request_redraw>(c, 8);
	const civ3::UiRect map_box(c, gui_box(c, self, 0));
	civ3::Array<civ3::Field<int32_t>, 4> nav = gui.navigator_rect();
	nav[0] = map_box.left().get() + 0x1a;
	nav[1] = map_box.top().get() + 0xc;
	nav[2] = map_box.right().get() - 0x1a;
	nav[3] = map_box.bottom().get() - 0xc + 1;
	// The frame, where the original's frame has it, as its address is passed
	// on.
	const civ3::UiRect frame = civ3::Frame(c).local<civ3::UiRect>(0x10);
	const int32_t left = x + 0x1a, top = y + 0xc;
	const int32_t right = (int32_t{nav[2]} - int32_t{nav[0]}) + left, bottom = (int32_t{nav[3]} - int32_t{nav[1]}) + top;
	frame.left() = left;
	frame.top() = top;
	frame.right() = right;
	frame.bottom() = bottom;
	civ3::direct_at<civ3::engine::form_fill_area>(c, depth, gui.form(), civ3::UiRect(c, frame.addr), 0x80000000);
	const civ3::MapView view(c, gui.navigator().addr);
	const auto line = [&](int32_t x1, int32_t y1, int32_t x2, int32_t y2) {
		civ3::direct_at<civ3::engine::surface_draw_line>(c, depth, civ3::Surface(c, own), u32(x1), u32(y1), u32(x2),
			u32(y2), 0x80007fffu);
	};
	if (view.aspect() > 1) {
		const int32_t dy = (view.box_height() - view.height()) / 2;
		line(left, top + dy - 1, right, top + dy - 1);
		line(left, bottom - dy, right, bottom - dy);
	} else if (view.aspect() < 1) {
		const int32_t dx = (view.box_width() - view.width()) / 2;
		line(left + dx - 1, top, left + dx - 1, bottom);
		line(right - dx, top, right - dx, bottom);
	}
	const bool asks = civ3::direct_at<civ3::ui::map_view_draw>(c, depth, view, surface.addr, frame, mode);
	civ3::direct_at<civ3::engine::sprite_draw_for_hud>(c, depth, civ3::Sprite(c, gui.image(56)),
		civ3::Sprite(c, gui.image(57)), civ3::Surface(c, civ3::the_main_screen(c).surface().addr),
		civ3::Surface(c, own), u32(x), u32(y), civ3::Palette(c, 0));
	::civ3::Window(c, gui.map_button().addr).open_at(c, depth, 0);
	if (asks) civ3::the_animator(c).sight_redraw() = 1;
	civ3::direct_at<civ3::ui::main_gui_draw_players_panel>(c, 0x14, civ3::MainGui(c, self));
}
CIV3_ADAPTER(main_gui_draw_navigator, civ3::ui::main_gui_draw_navigator);

// (0x00553450) Its panel cleared (clear_panel).
void civ3::ui::main_gui_clear_panel(rc::Cpu& c, MainGui gui) {
	clear_panel(c, 4, gui.addr);
}
CIV3_ADAPTER(main_gui_clear_panel, civ3::ui::main_gui_clear_panel);

// Its slot 0x58 (0x00558400), its paint, where it shows: the selected
// unit's id kept (and the picture's unit forgotten where it changed), the
// menu's buttons opened, its animation and players' panel drawn in a network
// game or a hotseat one, the unit box drawn, the panel cleared (as
// main_gui_clear_panel) and the navigator drawn in the map's box.
void civ3::ui::main_gui_paint(rc::Cpu& c, MainGui gui) {
	constexpr uint32_t depth = 0x18;
	const uint32_t self = gui.addr;
	if (!civ3::direct_at<civ3::engine::window_shown>(c, 8, civ3::Window(c, self))) return;
	const uint32_t unit = civ3::the_main_screen(c).current_unit().get();
	const int32_t id = unit ? civ3::Unit(c, unit).id() : -1;
	if (id != gui.painted_unit()) {
		gui.painted_unit() = id;
		gui.picture_unit() = -1;
	}
	civ3::direct_at<civ3::ui::main_gui_open_menu_buttons>(c, 8, civ3::MainGui(c, self));
	if (civ3::direct_at<civ3::net::is_multiplayer>(c, 8) || civ3::the_game(c).is_offline_mp()) {
		civ3::direct_at<civ3::ui::main_gui_draw_messages>(c, 8, civ3::MainGui(c, self));
		civ3::direct_at<civ3::ui::main_gui_draw_players_panel>(c, 8, civ3::MainGui(c, self));
	}
	civ3::direct_at<civ3::ui::main_gui_draw_unit_box>(c, 0xc, civ3::MainGui(c, self));
	clear_panel(c, 0xc, self);
	civ3::direct_at<civ3::ui::main_gui_draw_navigator>(c, depth, civ3::MainGui(c, self),
		gui.form().surface(), civ3::UiRect(c, gui.boxes()[0].addr).left().get(),
		civ3::UiRect(c, gui.boxes()[0].addr).top().get(), 0, 0);
}
CIV3_ADAPTER(main_gui_paint, civ3::ui::main_gui_paint);

// (0x005537b0) Where it is open, its menu's, Civilopedia's and advisors'
// buttons each opened where not shown, else refreshed.
void civ3::ui::main_gui_open_menu_buttons(rc::Cpu& c, MainGui gui) {
	if (!gui.open()) return;
	for (const uint32_t button : {gui.menu_button().addr, gui.civilopedia_button().addr, gui.advisors_button().addr}) {
		if (!civ3::direct_at<civ3::engine::window_shown>(c, 0xc, civ3::Window(c, button)))
			::civ3::Window(c, button).open_at(c, 0xc, 0);
		else
			::civ3::Window(c, button).refresh_at(c, 0xc);
	}
}
CIV3_ADAPTER(main_gui_open_menu_buttons, civ3::ui::main_gui_open_menu_buttons);

// Its vtable's (0x0066b570) slot 0x7c, the left button let go at (x, y),
// wherever it was pressed: unknown_587 cleared.
void civ3::ui::main_gui_left_released(rc::Cpu&, MainGui gui, int32_t, int32_t) {
	gui.unknown_587() = 0;
}
CIV3_ADAPTER(main_gui_left_released, civ3::ui::main_gui_left_released);
// Its deleting destructor (its vtable's slot 0), and its surface part's
// (0x0066b558's slot 0xc), of the interface the part (at its 0x274) is of.
uint32_t civ3::ui::main_gui_delete(rc::Cpu& c, MainGui gui, uint32_t flags) {
	const uint32_t self = gui.addr;
	civ3::direct<civ3::ui::main_gui_destruct>(c, self);
	if (flags & 1) civ3::direct<civ3::crt::operator_delete>(c, self);
	return self;
}
CIV3_ADAPTER(main_gui_delete, civ3::ui::main_gui_delete);
uint32_t civ3::ui::main_gui_delete_from_surface(rc::Cpu& c, Surface surface, uint32_t flags) {
	return direct<main_gui_delete>(c, MainGui(c, Form::from_surface(surface).addr), flags);
}
CIV3_ADAPTER(main_gui_delete_from_surface, civ3::ui::main_gui_delete_from_surface);
