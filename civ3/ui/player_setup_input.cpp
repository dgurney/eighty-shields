// The player setup screen's input, its custom leader's and limits' popups
// and its pickers' slots (civ3/include/civ3/ui/player_setup.h).

#include "platform/timer.h"
#include <algorithm>
#include <cstring>

#include "civ3/crt/strings.h"
#include "civ3/game/biq/civilization.h"
#include "civ3/game/biq/game_rules.h"
#include "civ3/game/biq/leader.h"
#include "civ3/game/scenario.h"
#include "civ3/guest/override.h"
#include "civ3/ui/civilopedia.h"
#include "civ3/ui/game_popup.h"
#include "civ3/ui/list_box.h"
#include "civ3/ui/player_setup.h"

CIV3_HAND_WRITTEN(surface_get_pixel);
CIV3_HAND_WRITTEN(feedback_on);
CIV3_HAND_WRITTEN(feedback_play);
CIV3_HAND_WRITTEN(play_sound_effect);
CIV3_HAND_WRITTEN(picker_add);
CIV3_HAND_WRITTEN(picker_close);
CIV3_HAND_WRITTEN(picker_create);
CIV3_HAND_WRITTEN(picker_open);
CIV3_HAND_WRITTEN(picker_reset);
CIV3_HAND_WRITTEN(picker_select);
CIV3_HAND_WRITTEN(window_set_font);
CIV3_HAND_WRITTEN(surface_set_font);
CIV3_HAND_WRITTEN(font_get);
CIV3_HAND_WRITTEN(sprite_draw);
CIV3_HAND_WRITTEN(text_buffer_check_ptr);
CIV3_HAND_WRITTEN(game_setup_is_playable);
CIV3_HAND_WRITTEN(get_popup_form);
CIV3_HAND_WRITTEN(popup_show);
CIV3_HAND_WRITTEN(popup_add_choice);
CIV3_HAND_WRITTEN(text_field_init);
CIV3_HAND_WRITTEN(text_param_int);
CIV3_HAND_WRITTEN(text_param_string);
CIV3_HAND_WRITTEN(name_list_clear);
CIV3_HAND_WRITTEN(text_field_form_destruct);
CIV3_HAND_WRITTEN(choice_grid_destruct);
CIV3_HAND_WRITTEN(check_box_form_part_destruct);
CIV3_HAND_WRITTEN(radio_list_destruct);
CIV3_HAND_WRITTEN(list_box_destruct);
CIV3_HAND_WRITTEN(list_part_destruct);

namespace civ3::ui {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

int32_t civ_count(const rc::Cpu& c) { return Field<int32_t>(c.mem, globals::scenario_civilization_count); }
int32_t difficulty_count(const rc::Cpu& c) { return the_scenario(c).difficulty_count(); }
int32_t map_civs(const rc::Cpu& c) { return Field<int32_t>(c.mem, globals::map_civ_count); }
int32_t leader_count(const rc::Cpu& c) { return Field<int32_t>(c.mem, globals::scenario_leader_count); }
int32_t human_leader(const rc::Cpu& c) { return Field<int32_t>(c.mem, globals::scenario_human_leader); }
bool has_human_leader(const rc::Cpu& c) { return leader_count(c) > 0 && human_leader(c) > -1; }
int32_t players(const rc::Cpu& c) { return std::min(map_civs(c), civ_count(c) - 1) - 1; }
uint32_t bit(int32_t k) { return 1u << (u32(k) & 31); }

uint32_t record(const rc::Cpu& c, int32_t civ) {
	return rc::rd32(c.mem, globals::scenario_civilizations) + sizeof(biq::CivilizationLayout) * u32(civ);
}

// From `depth` below the entry esp.
uint32_t label(rc::Cpu& c, uint32_t depth, uint32_t offset) {
	return method_at(c, depth, civ3_text_buffer_check_ptr, globals::text_buffer,
	                 {rc::rd32(c.mem, rc::rd32(c.mem, globals::text_labels) + offset)});
}

bool empty(const rc::Cpu& c, uint32_t text) { return ptr(c, text)[0] == 0; }

// The sounds of a choice, of a rule's check box, of the Civilopedia and the
// custom leader, of a picker opened, and of the screen's acceptance and
// cancelling.
constexpr uint32_t sound_choice = 0x1b, sound_rule = 0xd, sound_pedia = 0x1a, sound_picker = 0x27, sound_accept = 0,
                   sound_cancel = 1;
constexpr int32_t key_return = 0xd, key_escape = 0x1b;
// The Civilopedia's kinds of a civilization's page and of the
// civilizations' (whose first entry is the second argument, 1).
constexpr int32_t pedia_civilization = 0xc, pedia_civilizations = 0xd;

void sound(rc::Cpu& c, uint32_t depth, uint32_t s) { call_at(c, depth, civ3_play_sound_effect, {s}); }
void refresh(rc::Cpu& c, uint32_t depth, PlayerSetup self) { virtual_at(c, depth, self.addr, Window::refresh_slot); }
void finish(rc::Cpu& c, uint32_t depth, PlayerSetup self, int32_t result, uint32_t s) {
	self.result() = result;
	sound(c, depth, s);
	virtual_at(c, depth, self.addr, Window::close_slot);
}

int32_t spot_at(rc::Cpu& c, uint32_t depth, PlayerSetup self, int32_t x, int32_t y) {
	return static_cast<int32_t>(method_at(c, depth, civ3_surface_get_pixel, self.hit_map().addr, {u32(x), u32(y)}));
}

// The open picker closed and set back to its player's civilization.
void close_open_picker(rc::Cpu& c, uint32_t depth, PlayerSetup screen) {
	const int32_t open = screen.open_picker();
	if (open == -1) return;
	method_at(c, depth, civ3_picker_close, screen.pickers()[u32(open)].addr);
	method_at(c, depth, civ3_picker_reset, screen.pickers()[u32(screen.open_picker())].addr);
	const int32_t k = screen.open_picker();
	method_at(c, depth, civ3_picker_select, screen.pickers()[u32(k)].addr, {u32(screen.civs()[u32(k)].get())});
	screen.open_picker() = -1;
}

// A civilization's Civilopedia page, the civilizations' where it is random.
void show_civilization(rc::Cpu& c, uint32_t depth, int32_t civ) {
	const Civilopedia pedia(c, globals::civilopedia);
	const int32_t link = civ < civ_count(c) ? direct_at<civilopedia_link>(c, depth, pedia, civ, pedia_civilization)
	                                        : direct_at<civilopedia_link>(c, depth, pedia, 1, pedia_civilizations);
	direct_at<civilopedia_show_entry>(c, depth, pedia, link, static_cast<uint8_t>(1));
}

// The custom leader's names and gender cleared, its unknown_b4 set (as its
// defaults have it).
void clear_custom_leader(PlayerSetup self) {
	const CustomLeader l = self.custom_leader();
	l.adjective().bytes()[0] = 0;
	l.formal_name().bytes()[0] = 0;
	l.leader_name().bytes()[0] = 0;
	l.noun().bytes()[0] = 0;
	l.leader_title().bytes()[0] = 0;
	l.gender() = 0;
	l.unknown_b4() = 1;
}

void select(rc::Cpu& c, uint32_t depth, PlayerSetup self, int32_t k, int32_t civ) {
	method_at(c, depth, civ3_picker_select, self.pickers()[u32(k)].addr, {u32(civ)});
}

} // namespace

void player_setup_mouse_move(rc::Cpu& c, PlayerSetup self, int32_t x, int32_t y) {
	constexpr uint32_t depth = 8;
	const int32_t before = self.hovered();
	const int32_t spot = spot_at(c, depth, self, x, y);
	self.hovered() = spot;
	if (spot == 0xff) self.hovered() = -1;
	if (self.hovered() == before) return;
	if (self.hovered() != -1 && call_at(c, depth, civ3_feedback_on)) call_at(c, depth, civ3_feedback_play, {globals::str_mouseoverleft});
	refresh(c, depth, self);
}

void player_setup_left_up(rc::Cpu& c, PlayerSetup self, int32_t x, int32_t y) {
	constexpr uint32_t depth = 0x10;
	self.hovered() = spot_at(c, depth, self, x, y);
	close_open_picker(c, depth, self);
	const int32_t spot = self.hovered(), count = civ_count(c);
	const int32_t d = difficulty_count(c);
	if (spot <= count) {
		// A civilization: its leader shown (but for random), and the other
		// players that had it made random but those the scenario fixes.
		if (spot == self.civilization()) return refresh(c, depth, self);
		sound(c, depth, sound_choice);
		if (!has_human_leader(c) ||
		    !biq::Leader(c, rc::rd32(c.mem, globals::scenario_leaders) + sizeof(biq::LeaderLayout) * u32(human_leader(c)))
		         .custom_civ_data())
			clear_custom_leader(self);
		const int32_t before = self.civilization();
		self.civilization() = self.hovered();
		if (self.civilization() >= civ_count(c)) return refresh(c, depth, self);
		if (self.civilization() != before) {
			self.leader_time() = civ3::platform_at<platform::timer::milliseconds>(c, depth);
			direct_at<leader_art_load>(c, depth, self.leader(), self.civilization().get(), true,
			                           Field<int32_t>(c.mem, globals::player_setup_leader_era).get());
			direct_at<leader_art_reset>(c, depth, self.leader());
			direct_at<leader_art_set_mood>(c, depth, self.leader(), Field<int32_t>(c.mem, globals::player_setup_leader_mood).get());
		}
		int32_t fixed = 0;
		for (int32_t k = 0; k < players(c); ++k)
			if (has_human_leader(c) && (self.fixed_players() & bit(k))) ++fixed;
		if (fixed >= players(c)) return refresh(c, depth, self);
		for (int32_t k = 0; k < players(c); ++k) {
			const int32_t civ = self.civilization();
			if (civ == civ_count(c) || civ == 0 || self.civs()[u32(k)] != civ) continue;
			self.civs()[u32(k)] = civ_count(c);
			select(c, depth, self, k, civ_count(c));
		}
	} else if (spot == count + 1) {
		direct_at<player_setup_name_leader>(c, depth, self);
		sound(c, depth, sound_choice);
	} else if (spot < d + count + 2) {
		sound(c, depth, sound_choice);
		self.difficulty() = self.hovered() - civ_count(c) - 2;
	} else if (spot < d + count + 0x14) {
		// A rule's check box, its bit toggled.
		sound(c, depth, sound_rule);
		const int32_t k = self.hovered() - difficulty_count(c) - civ_count(c) - 2;
		const uint32_t rule = rc::rd32(c.mem, globals::player_setup_rule_bits + 4 * u32(k));
		self.rules() = (self.rules() & rule) ? self.rules() & ~rule : self.rules() | rule;
		self.hovered() = -1;
	} else if (spot == d + count + 0x14) {
		sound(c, depth, sound_choice);
		self.rules() = direct_at<player_setup_all_rules>(c, depth);
	} else if (spot == d + count + 0x15) {
		// All random: every other player but those the scenario fixes.
		for (int32_t k = 0; k < players(c); ++k) {
			if (has_human_leader(c) && (self.fixed_players() & bit(k))) continue;
			self.civs()[u32(k)] = civ_count(c);
			select(c, depth, self, k, civ_count(c));
		}
	} else if (spot < d + count + 0x1b) {
		sound(c, depth, sound_choice);
		self.aggression() = self.hovered() - difficulty_count(c) - civ_count(c) - 0x16;
	} else {
		self.hovered() = -1;
	}
	refresh(c, depth, self);
}

void player_setup_right_up(rc::Cpu& c, PlayerSetup self, int32_t x, int32_t y) {
	constexpr uint32_t depth = 4;
	self.hovered() = spot_at(c, depth, self, x, y);
	close_open_picker(c, depth, self);
	const int32_t spot = self.hovered();
	if (spot <= civ_count(c)) show_civilization(c, depth, spot);
}

uint32_t player_setup_key_down(rc::Cpu& c, PlayerSetup self, int32_t, int32_t key) {
	constexpr uint32_t depth = 4;
	if (key == key_return) finish(c, depth, self, 0, sound_accept);
	else if (key == key_escape) finish(c, depth, self, -1, sound_cancel);
	return 1;
}

namespace {

// The limits' popup's frame: its depth before it saves three more
// registers and after, and below the entry esp the entry's label and the
// limit's key, and the popup of a limit's entry (a game popup).
constexpr uint32_t command_depth = 0x27d0, limits_depth = 0x27dc;
constexpr uint32_t limit_label_at = limits_depth - 0x64, limit_key_at = limits_depth - 0x98,
                   limit_popup_at = limits_depth - 0x11c;

// A limit of the popup's: its key in the script, its entry's label, and the
// least and most it takes.
struct Limit {
	uint32_t key;
	uint32_t label;
	int32_t least, most;
};

// The limit popup's destructor, inlined: its choices' list's members, the
// list at 0x14c8 by its virtual base's destructor; both name lists whole,
// each step's clear called; and its buttons'.
void destruct_limit_popup(rc::Cpu& c, uint32_t depth, GamePopup p) {
	const auto vbase = [&](uint32_t vbptr, uint32_t k) { return rc::rd32(c.mem, rc::rd32(c.mem, vbptr) + 4 * k); };
	const auto set_vbase = [&](uint32_t vbptr, uint32_t k, uint32_t extra, uint32_t value) {
		rc::wr32(c.mem, vbptr + vbase(vbptr, k) + extra, value);
	};
	destruct_game_popup_start(c, depth, p);
	const uint32_t member = p.addr + Popup::choices_at, vbptr = member + 4;
	rc::wr32(c.mem, member, globals::popup_choices_vtable);
	set_vbase(vbptr, 1, 0, globals::popup_choices_form_vtable);
	set_vbase(vbptr, 1, 0x274, globals::popup_choices_surface_vtable);
	set_vbase(vbptr, 2, 0, globals::popup_choices_part_vtable);
	set_vbase(vbptr, 1, u32(-4), vbase(vbptr, 1) - 0x208);
	set_vbase(vbptr, 2, u32(-4), vbase(vbptr, 2) - 0x780);
	// The member's first call, which the linker folded with debug_trace,
	// does nothing and is left out.
	method_at(c, depth, civ3_text_field_form_destruct, member + 0x208);
	method_at(c, depth, civ3_choice_grid_destruct, member + 0x180);
	method_at(c, depth, civ3_check_box_form_part_destruct, member + 0xa4);
	method_at(c, depth, civ3_radio_list_destruct, member + 0x88);
	method_at(c, depth, civ3_list_box_destruct, member + 0x64);
	method_at(c, depth, civ3_list_part_destruct, member + 0x784);
	method_at(c, depth, civ3_form_destruct, member + 0x20c);
	destruct_popup_list<Inline::all>(c, depth, NameList(c, p.addr + Popup::texts_at));
	destruct_popup_list<Inline::all>(c, depth, NameList(c, p.addr + Popup::name_list_13e8_at));
	destruct_game_popup_end<Inline::once, Inline::once>(c, depth, p);
}

// Game Limits: the limits' popup, the scenario's own where it has its own
// rules or victory conditions, shown until it is closed; with the default
// ones, each choice asks for its limit in a popup of its own, which keeps a
// number in its range (0 only as "0", none below 0).
void limits(rc::Cpu& c, PlayerSetup self) {
	const GamePopup entry(c, c.esp - limit_popup_at);
	construct_game_popup(c, command_depth, entry);
	const uint32_t form = call_at(c, command_depth, civ3_get_popup_form);
	int32_t choice = Field<int32_t>(c.mem, globals::game_setup_has_turn_limit) != 0;
	const biq::GameSetup setup(c, globals::game_setup);
	const Limit table[] = {
	    {globals::str_limit_turn, 0x758, 1, 1000},          {globals::str_limit_vp, 0x74c, 1000, 1000000},
	    {globals::str_limit_elim, 0xca0, 1, 10},            {globals::str_limit_city, 0xca4, 2000, 50000},
	    {globals::str_limit_civ, 0xca8, 5000, 500000},      {globals::str_limit_domt, 0xcac, 15, 100},
	    {globals::str_limit_domp, 0xcb0, 15, 100},          {globals::str_limit_wonder, 0xcb4, 0, 100},
	    {globals::str_limit_kills, 0xcb8, 0, 100},          {globals::str_limit_advance, 0xcbc, 0, 100},
	    {globals::str_limit_conquest, 0xcc0, 0, 1000},      {globals::str_limit_vploc, 0xcc4, 0, 100},
	    {globals::str_limit_vpcap, 0xcc8, 0, 10000},        {globals::str_limit_goldcap, 0xccc, 0, 10000},
	};
	// The turn limit and the victory conditions, in the order of the
	// popup's parameters and choices.
	const auto value = [&](int32_t k) { return k == 0 ? self.turn_limit() : self.victory()[u32(k - 1)]; };
	const auto defaults = [&] { return setup.default_victory_conditions() && setup.use_default_rules(); };
	for (;;) {
		for (int32_t k = 0; k < 14; ++k) call_at(c, limits_depth, civ3_text_param_int, {u32(k), u32(value(k).get())});
		const uint32_t key = defaults() ? globals::str_end_game_limits : globals::str_end_game_limits_scenario;
		virtual_at(c, limits_depth, form, Popup::text_slot, {globals::script_path, key, ~0u, 0, Popup::cancel, 0});
		Popup(c, form).preset() = choice;
		const int32_t picked = static_cast<int32_t>(method_at(c, limits_depth, civ3_popup_show, form, {0, 0}));
		if (!defaults() || u32(picked) > 0xd) break;
		const Limit& limit = table[picked];
		copy_str(c, c.esp - limit_key_at, limit.key);
		copy_str(c, c.esp - limit_label_at, label(c, limits_depth, limit.label));
		Field<int32_t> v = value(picked);
		virtual_at(c, limits_depth, entry.addr, Popup::text_slot,
		           {globals::script_path, c.esp - limit_key_at, ~0u, 0, Popup::cancel | 0x4, 0});
		choice = picked;
		rc::wr8(c.mem, globals::temp_str, 0);
		crt::write_decimal(c, globals::temp_str, v);
		method_at(c, limits_depth, civ3_text_field_init, entry.addr + Popup::text_field_at,
		          {c.esp - limit_label_at, globals::temp_str, 0x14});
		if (method_at(c, limits_depth, civ3_popup_show, entry.addr, {0, 0}) != 0) continue;
		const int32_t n = crt::read_decimal(c, globals::entered_text);
		if (n == 0 ? std::strcmp(ptr(c, globals::entered_text), ptr(c, globals::str_zero)) != 0 : n < 0) continue;
		v = n;
		if (n < limit.least) v = limit.least;
		else if (n > limit.most) v = limit.most;
	}
	destruct_limit_popup(c, limits_depth, entry);
}

} // namespace

void player_setup_command(rc::Cpu& c, PlayerSetup self, int32_t id) {
	constexpr uint32_t depth = command_depth;
	switch (id) {
	case -1:
		finish(c, depth, self, -1, sound_cancel);
		break;
	case 0:
		finish(c, depth, self, 0, sound_accept);
		break;
	case 1:
		show_civilization(c, depth, self.civilization());
		sound(c, depth, sound_pedia);
		break;
	case 2:
		limits(c, self);
		break;
	default:
		break;
	}
}

void player_setup_name_leader(rc::Cpu& c, PlayerSetup self) {
	// The five names' texts where the original's frame has them, which the
	// popup's fields start from; the calls go below it.
	constexpr uint32_t depth = 0xcc;
	const uint32_t name_at = c.esp - 0xb8, title_at = c.esp - 0x98, formal_at = c.esp - 0x80, noun_at = c.esp - 0x58,
	               adjective_at = c.esp - 0x30;
	const uint32_t popup = call_at(c, depth, civ3_get_popup_form);
	const int32_t count = civ_count(c);
	method_at(c, depth, civ3_sprite_draw, self.custom_leader_buttons()[2].addr, {self.addr + Form::surface_at, 0x1a0, 0x11b, 0});
	direct_at<player_setup_draw_leader_title>(c, depth, self, count);
	sound(c, depth, sound_pedia);
	const CustomLeader l = self.custom_leader();
	int32_t gender;
	for (;;) {
		virtual_at(c, depth, popup, Popup::text_slot, {globals::script_path, globals::str_customnames, ~0u, 0, Popup::cancel | 0x4, 0});
		// Each name the custom leader's, else (but for random) the civilization's.
		if (self.civilization() != civ_count(c)) {
			const auto name = [&](uint32_t into, uint32_t own, uint32_t slot) {
				copy_str(c, into, !empty(c, own) ? own : virtual_at(c, depth, record(c, self.civilization()), slot));
			};
			name(adjective_at, l.adjective().addr, biq::Civilization::get_adjective_slot);
			name(formal_at, l.formal_name().addr, biq::Civilization::get_name_slot);
			name(name_at, l.leader_name().addr, biq::Civilization::get_leader_name);
			name(noun_at, l.noun().addr, biq::Civilization::get_noun_slot);
			name(title_at, l.leader_title().addr, biq::Civilization::get_leader_title);
			gender = !empty(c, l.leader_name().addr) ? l.gender().get()
			                                         : biq::Civilization(c, record(c, self.civilization())).leader_gender().get();
		} else {
			copy_str(c, adjective_at, l.adjective().addr);
			copy_str(c, formal_at, l.formal_name().addr);
			copy_str(c, name_at, l.leader_name().addr);
			copy_str(c, noun_at, l.noun().addr);
			copy_str(c, title_at, l.leader_title().addr);
			gender = l.gender();
		}
		const auto field = [&](uint32_t label_at, uint32_t text, uint32_t size) {
			method_at(c, depth, civ3_text_field_init, popup + Popup::text_field_at, {label(c, depth, label_at), text, size});
		};
		field(0x388, name_at, 0x14);
		field(0x38c, formal_at, 0x14);
		field(0x390, noun_at, 0x14);
		field(0x394, adjective_at, 0xf);
		field(0x3ec, title_at, 0x17);
		if (static_cast<int32_t>(method_at(c, depth, civ3_popup_show, popup, {0, 0})) < 0) return;
		// [guess] The script's reset button, which clears the names and asks again.
		if (Popup(c, popup).unknown_1fd8() == 0) break;
		clear_custom_leader(self);
	}
	// The names the player changed taken; a new leader's name asks for its
	// gender too.
	const auto take = [&](uint32_t shown, uint32_t entered, uint32_t into) {
		if (std::strcmp(ptr(c, shown), ptr(c, entered)) == 0) return false;
		copy_str(c, into, entered);
		return true;
	};
	const bool renamed = take(name_at, globals::entered_text, l.leader_name().addr);
	take(formal_at, globals::entered_text + 0x1000, l.formal_name().addr);
	take(noun_at, globals::entered_text + 0x2000, l.noun().addr);
	take(adjective_at, globals::entered_text + 0x3000, l.adjective().addr);
	take(title_at, globals::entered_text + 0x4000, l.leader_title().addr);
	if (!renamed) return;
	call_at(c, depth, civ3_text_param_string, {0, l.leader_name().addr, ~0u, ~0u});
	virtual_at(c, depth, popup, Popup::text_slot, {globals::script_path, globals::str_customgender, ~0u, 0, 0, 0});
	method_at(c, depth, civ3_popup_add_choice, popup + Popup::choices_at, {label(c, depth, 0x41c), 0});
	method_at(c, depth, civ3_popup_add_choice, popup + Popup::choices_at, {label(c, depth, 0x420), 1});
	Popup(c, popup).preset() = gender;
	l.gender() = static_cast<int32_t>(method_at(c, depth, civ3_popup_show, popup, {0, 0}));
}

void player_setup_picker_open(rc::Cpu& c, PlayerSetupPicker self) {
	constexpr uint32_t depth = 0x10;
	const PlayerSetup screen(c, self.screen());
	const int32_t count = civ_count(c);
	// The civilizations taken: the player's and the other players'.
	uint32_t taken = screen.civilization() >= 0 && screen.civilization() != count ? bit(screen.civilization()) : 0;
	for (int32_t k = 0; k < players(c); ++k) taken |= bit(screen.civs()[u32(k)]);
	// Its list emptied.
	const ListBox drop(c, self.addr + Picker::drop_list_at);
	method_at(c, depth, civ3_name_list_clear, drop.base().rows().addr);
	drop.base().selected() = 0;
	drop.top() = 0;
	drop.lines() = 0;
	const auto own = [&] { return int32_t{screen.civs()[u32(self.player().get())]}; };
	const auto add = [&](uint32_t text, int32_t id) { method_at(c, depth, civ3_picker_add, self.addr, {text, u32(id)}); };
	const auto civ_name = [&](int32_t civ) { return call_virtual(c, record(c, civ), biq::Civilization::get_name_slot); };
	// Its own first (none, random or a civilization), then none, random and
	// each civilization that no one has and is playable, but its own.
	{
		const int32_t civ = own();
		add(civ == 0 ? label(c, depth, 0x354) : civ == civ_count(c) ? label(c, depth, 0x884) : civ_name(civ), civ);
	}
	int32_t rows = 1;
	for (int32_t k = 0; k <= civ_count(c); ++k) {
		++rows;
		if (k == 0 && own() != 0) add(label(c, depth, 0x354), 0);
		else if (k == civ_count(c) && own() != civ_count(c)) add(label(c, depth, 0x884), k);
		else if ((~taken & bit(k)) && call_method(c, civ3_game_setup_is_playable, globals::game_setup, {u32(k)}))
			add(civ_name(k), k);
		else --rows;
	}
	// As high as its rows of 19, up to 0x156, below its field.
	const auto field_height = [&](uint32_t at) {
		const uint32_t jgl = self.picker().field().form().surface().jgl_surface();
		return jgl ? static_cast<int32_t>(virtual_at(c, at, jgl, jgl_surface::height)) : 0;
	};
	const int32_t lines = 19 * rows;
	const int32_t first = field_height(depth + 4);
	const int32_t most = field_height(depth + 4) + 0x156;
	const int32_t height = lines + first < most ? field_height(depth) + lines : field_height(depth) + 0x156;
	method_at(c, depth, civ3_picker_create, self.addr,
	          {u32(self.x().get()), u32(self.y().get()), u32(self.width().get()), u32(height), screen.addr, 0});
	const uint32_t vbptr = self.addr + Picker::drop_list_vbptr;
	const uint32_t form = vbptr + rc::rd32(c.mem, rc::rd32(c.mem, vbptr) + 8);
	method_at(c, depth, civ3_window_set_font, form, {call_at(c, depth, civ3_font_get, {0xe, 0, 0}), 0, 0});
	method_at(c, depth, civ3_surface_set_font, self.picker().field().form().surface().addr,
	          {call_at(c, depth, civ3_font_get, {0xe, 0, 0}), 0, 0, 0});
	close_open_picker(c, depth, screen);
	screen.open_picker() = self.player().get();
	method_at(c, depth, civ3_picker_open, self.addr);
	method_at(c, depth, civ3_picker_reset, self.addr);
	method_at(c, depth, civ3_picker_select, self.addr, {u32(own())});
	sound(c, depth, sound_picker);
}

void player_setup_picker_chosen(rc::Cpu& c, PlayerSetupPicker self) {
	constexpr uint32_t depth = 8;
	const PlayerSetup screen(c, self.screen());
	Field<int32_t> civ = screen.civs()[u32(self.player().get())];
	const int32_t chosen = self.picker().chosen();
	if (chosen != civ && chosen != -1) {
		civ = chosen;
		refresh(c, depth, PlayerSetup(c, self.screen()));
	}
	sound(c, depth, sound_choice);
	method_at(c, 0, civ3_picker_reset, self.addr);
}

} // namespace civ3::ui

CIV3_ADAPTER(player_setup_mouse_move, civ3::ui::player_setup_mouse_move);
CIV3_ADAPTER(player_setup_left_up, civ3::ui::player_setup_left_up);
CIV3_ADAPTER(player_setup_right_up, civ3::ui::player_setup_right_up);
CIV3_ADAPTER(player_setup_key_down, civ3::ui::player_setup_key_down);
CIV3_ADAPTER(player_setup_command, civ3::ui::player_setup_command);
CIV3_ADAPTER(player_setup_name_leader, civ3::ui::player_setup_name_leader);
CIV3_ADAPTER(player_setup_picker_open, civ3::ui::player_setup_picker_open);
CIV3_ADAPTER(player_setup_picker_chosen, civ3::ui::player_setup_picker_chosen);
