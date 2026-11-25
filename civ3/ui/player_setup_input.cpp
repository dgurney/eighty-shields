// The player setup screen's input, its custom leader's and limits' popups
// and its pickers' slots (civ3/include/civ3/ui/player_setup.h).

#include "civ3/engine/native/drawing.h"
#include "civ3/engine/native/feedback.h"
#include "civ3/ui/native/text_field_group.h"
#include "civ3/ui/native/choice_grid.h"
#include "civ3/ui/native/ui_styles.h"
#include "civ3/engine/window_graphics.h"
#include "civ3/engine/native/snippets.h"
#include "civ3/engine/native/text_fields.h"
#include "civ3/engine/native/sprites.h"
#include "civ3/engine/native/surface_drawing.h"
#include "civ3/game/audio.h"
#include "civ3/ui/native/picker.h"
#include "civ3/guest/bytes.h"
#include "civ3/engine/native/form.h"
#include "civ3/engine/files.h"
#include "civ3/game/labels.h"
#include "civ3/guest/frame.h"
#include "civ3/game/map.h"
#include "civ3/ui/check_box.h"
#include "civ3/ui/list_part.h"
#include "civ3/ui/name_list.h"
#include "civ3/ui/popup.h"
#include "civ3/ui/radio_list.h"
#include "civ3/source_literals.h"
#include "civ3/ui/source_literals.h"
#include "civ3/guest/override.h"

namespace {
namespace source_literals {

CIV3_STRING(str_end_game_limits, "END_GAME_LIMITS");
CIV3_STRING(str_end_game_limits_scenario, "END_GAME_LIMITS_SCENARIO");

} // namespace source_literals
} // namespace

#include "platform/timer.h"
#include <algorithm>
#include <cstring>

#include "civ3/crt/strings.h"
#include "civ3/game/biq/civilization.h"
#include "civ3/game/biq/game_rules.h"
#include "civ3/game/biq/leader.h"
#include "civ3/game/scenario.h"
#include "civ3/ui/civilopedia.h"
#include "civ3/ui/game_popup.h"
#include "civ3/ui/list_box.h"
#include "civ3/ui/player_setup.h"


namespace civ3::ui {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

int32_t civ_count(const rc::Cpu& c) { return civ3::the_scenario(c).civilization_count(); }
int32_t difficulty_count(const rc::Cpu& c) { return civ3::the_scenario(c).difficulty_count(); }
int32_t map_civs(const rc::Cpu& c) { return civ3::the_map(c).civ_count(); }
int32_t leader_count(const rc::Cpu& c) { return civ3::the_scenario(c).leader_count(); }
int32_t human_leader(const rc::Cpu& c) { return civ3::the_scenario(c).first_human_player(); }
bool has_human_leader(const rc::Cpu& c) { return leader_count(c) > 0 && human_leader(c) > -1; }
int32_t players(const rc::Cpu& c) { return std::min(map_civs(c), civ_count(c) - 1) - 1; }
uint32_t bit(int32_t k) { return 1u << (u32(k) & 31); }

biq::Civilization record(const rc::Cpu& c, int32_t civ) {
	return civ3::the_scenario(c).civilizations()[u32(civ)];
}

// From `depth` below the entry esp.
uint32_t label(rc::Cpu& c, uint32_t depth, uint32_t offset) {
	return civ3::direct_at<civ3::engine::text_buffer_check_ptr>(c, depth,
		civ3::StringPool(c, civ3::the_text_buffer(c).addr), civ3::text_labels(c)[(offset) / 4].get()).addr;
}

bool empty(const rc::Cpu& c, uint32_t text) { return Bytes(c, text).at<uint8_t>(0) == 0; }

// The sounds of a choice, of a rule's check box, of the Civilopedia and the
// custom leader, of a picker opened, and of the screen's acceptance and
// cancelling.
constexpr uint32_t sound_choice = 0x1b, sound_rule = 0xd, sound_pedia = 0x1a, sound_picker = 0x27, sound_accept = 0,
                   sound_cancel = 1;
constexpr int32_t key_return = 0xd, key_escape = 0x1b;
// The Civilopedia's kinds of a civilization's page and of the
// civilizations' (whose first entry is the second argument, 1).
constexpr int32_t pedia_civilization = 0xc, pedia_civilizations = 0xd;

void sound(rc::Cpu& c, uint32_t depth, uint32_t s) { civ3::direct_at<civ3::game::play_sound_effect>(c, depth, s); }
void refresh(rc::Cpu& c, uint32_t depth, PlayerSetup self) { ::civ3::Window(c, self.addr).refresh_at(c, depth); }
void finish(rc::Cpu& c, uint32_t depth, PlayerSetup self, int32_t result, uint32_t s) {
	self.result() = result;
	sound(c, depth, s);
	::civ3::Window(c, self.addr).close_at(c, depth);
}

int32_t spot_at(rc::Cpu& c, uint32_t depth, PlayerSetup self, int32_t x, int32_t y) {
	return static_cast<int32_t>(civ3::direct_at<civ3::engine::surface_get_pixel>(c, depth,
		civ3::Surface(c, self.hit_map().addr), u32(x), u32(y)));
}

// The open picker closed and set back to its player's civilization.
void close_open_picker(rc::Cpu& c, uint32_t depth, PlayerSetup screen) {
	const int32_t open = screen.open_picker();
	if (open == -1) return;
	civ3::direct_at<civ3::ui::picker_close>(c, depth, civ3::Picker(c, screen.pickers()[u32(open)].addr));
	civ3::direct_at<civ3::ui::picker_reset>(c, depth,
		civ3::Picker(c, screen.pickers()[u32(screen.open_picker())].addr));
	const int32_t k = screen.open_picker();
	civ3::direct_at<civ3::ui::picker_select>(c, depth, civ3::Picker(c, screen.pickers()[u32(k)].addr),
		screen.civs()[u32(k)].get());
	screen.open_picker() = -1;
}

// A civilization's Civilopedia page, the civilizations' where it is random.
void show_civilization(rc::Cpu& c, uint32_t depth, int32_t civ) {
	const Civilopedia pedia = civ3::the_civilopedia(c);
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
	civ3::direct_at<civ3::ui::picker_select>(c, depth, civ3::Picker(c, self.pickers()[u32(k)].addr), civ);
}

} // namespace

void player_setup_mouse_move(rc::Cpu& c, PlayerSetup self, int32_t x, int32_t y) {
	constexpr uint32_t depth = 8;
	const int32_t before = self.hovered();
	const int32_t spot = spot_at(c, depth, self, x, y);
	self.hovered() = spot;
	if (spot == 0xff) self.hovered() = -1;
	if (self.hovered() == before) return;
	if (self.hovered() != -1 && civ3::direct_at<civ3::engine::feedback_on>(c, depth))
		civ3::direct_at<civ3::engine::feedback_play>(c, depth, ::civ3::source_literals::str_mouseoverleft.ptr());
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
		    !biq::Leader(c, civ3::the_scenario(c).leaders().get() + sizeof(biq::LeaderLayout) * u32(human_leader(c)))
		         .custom_civ_data())
			clear_custom_leader(self);
		const int32_t before = self.civilization();
		self.civilization() = self.hovered();
		if (self.civilization() >= civ_count(c)) return refresh(c, depth, self);
		if (self.civilization() != before) {
			self.leader_time() = civ3::platform_at<platform::timer::milliseconds>(c, depth);
			direct_at<leader_art_load>(c, depth, self.leader(), self.civilization().get(), true,
			                           ::civ3::player_setup_leader_era(c).get());
			direct_at<leader_art_reset>(c, depth, self.leader());
			direct_at<leader_art_set_mood>(c, depth, self.leader(), ::civ3::player_setup_leader_mood(c).get());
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
		const uint32_t rule = static_cast<uint32_t>(::civ3::source_literals::player_setup_rule_bits.get()[u32(k)]);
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
	destruct_game_popup_start(c, depth, p);
	const Popup popup = p.popup();
	const PopupChoicesStorage choices = popup.choices_storage();
	destruct_popup_choices_members(c, depth, choices, false);
	direct_at<list_part_destruct>(c, depth, choices.part());
	direct_at<engine::form_destruct>(c, depth, choices.form());
	destruct_popup_list<Inline::all>(c, depth, popup.texts());
	destruct_popup_list<Inline::all>(c, depth, popup.script_button_labels());
	destruct_game_popup_end<Inline::once, Inline::once>(c, depth, p);
}

// Game Limits: the limits' popup, the scenario's own where it has its own
// rules or victory conditions, shown until it is closed; with the default
// ones, each choice asks for its limit in a popup of its own, which keeps a
// number in its range (0 only as "0", none below 0).
void limits(rc::Cpu& c, PlayerSetup self) {
	const GamePopup entry = Frame(c).local<GamePopup>(limit_popup_at);
	construct_game_popup(c, command_depth, entry);
	const uint32_t form = civ3::direct_at<civ3::ui::get_popup_form>(c, command_depth).addr;
	int32_t choice = civ3::the_scenario(c).game_setup().use_time_limit() != 0;
	const biq::GameSetup setup = civ3::the_scenario(c).game_setup();
	const Limit table[] = {
	    {::civ3::source_literals::str_limit_turn.ptr().addr, 0x758, 1, 1000},          {::civ3::source_literals::str_limit_vp.ptr().addr, 0x74c, 1000, 1000000},
	    {::civ3::source_literals::str_limit_elim.ptr().addr, 0xca0, 1, 10},            {::civ3::source_literals::str_limit_city.ptr().addr, 0xca4, 2000, 50000},
	    {::civ3::source_literals::str_limit_civ.ptr().addr, 0xca8, 5000, 500000},      {::civ3::source_literals::str_limit_domt.ptr().addr, 0xcac, 15, 100},
	    {::civ3::source_literals::str_limit_domp.ptr().addr, 0xcb0, 15, 100},          {::civ3::source_literals::str_limit_wonder.ptr().addr, 0xcb4, 0, 100},
	    {::civ3::source_literals::str_limit_kills.ptr().addr, 0xcb8, 0, 100},          {::civ3::source_literals::str_limit_advance.ptr().addr, 0xcbc, 0, 100},
	    {::civ3::source_literals::str_limit_conquest.ptr().addr, 0xcc0, 0, 1000},      {::civ3::source_literals::str_limit_vploc.ptr().addr, 0xcc4, 0, 100},
	    {::civ3::source_literals::str_limit_vpcap.ptr().addr, 0xcc8, 0, 10000},        {::civ3::source_literals::str_limit_goldcap.ptr().addr, 0xccc, 0, 10000},
	};
	// The turn limit and the victory conditions, in the order of the
	// popup's parameters and choices.
	const auto value = [&](int32_t k) -> Field<int32_t> { return k == 0 ? self.turn_limit() : self.victory()[u32(k - 1)]; };
	const auto defaults = [&] { return setup.default_victory_conditions() && setup.use_default_rules(); };
	for (;;) {
		for (int32_t k = 0; k < 14; ++k) civ3::direct_at<civ3::engine::text_param_int>(c, limits_depth, u32(k),
			value(k).get());
		const uint32_t key = defaults() ? ::source_literals::str_end_game_limits.ptr().addr : ::source_literals::str_end_game_limits_scenario.ptr().addr;
		Popup(c, form).set_script_text_at(c, limits_depth, civ3::script_path(c).addr, key, -1, 0, Popup::cancel, 0);
		Popup(c, form).preset() = choice;
		const int32_t picked = civ3::direct_at<civ3::ui::popup_show>(c, limits_depth,
			civ3::Popup(c, form), 0, 0);
		if (!defaults() || u32(picked) > 0xd) break;
		const Limit& limit = table[picked];
		::civ3::Bytes(c, Frame(c).local<uint8_t>(limit_key_at).ptr().addr).strcpy(::civ3::Bytes(c, limit.key));
		::civ3::Bytes(c, Frame(c).local<uint8_t>(limit_label_at).ptr().addr).strcpy(::civ3::Bytes(c, label(c, limits_depth, limit.label)));
		Field<int32_t> v = value(picked);
		Popup(c, entry.addr).set_script_text_at(c, limits_depth, civ3::script_path(c).addr, Frame(c).local<uint8_t>(limit_key_at).ptr().addr, -1, 0, Popup::cancel | 0x4, 0);
		choice = picked;
		civ3::temp_str(c).bytes()[0] = 0;
		crt::write_decimal(c, civ3::temp_str(c).addr, v);
		civ3::direct_at<civ3::ui::text_field_group_add>(c, limits_depth,
			entry.popup().choices_storage().text_fields(),
			Frame(c).local<uint8_t>(limit_label_at).ptr().addr, civ3::temp_str(c).addr, 0x14);
		if (static_cast<uint32_t>(civ3::direct_at<civ3::ui::popup_show>(c, limits_depth, civ3::Popup(c, entry.addr), 0, 0)) != 0) continue;
		const int32_t n = crt::read_decimal(c, civ3::entered_text(c).addr);
		if (n == 0 ? civ3::entered_text(c).get() != Bytes(c, ::civ3::source_literals::str_zero.ptr()).str() : n < 0) continue;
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
	const uint32_t name_at = Frame(c).local<uint8_t>(0xb8).ptr().addr, title_at = Frame(c).local<uint8_t>(0x98).ptr().addr, formal_at = Frame(c).local<uint8_t>(0x80).ptr().addr, noun_at = Frame(c).local<uint8_t>(0x58).ptr().addr,
	               adjective_at = Frame(c).local<uint8_t>(0x30).ptr().addr;
	const uint32_t popup = civ3::direct_at<civ3::ui::get_popup_form>(c, depth).addr;
	const int32_t count = civ_count(c);
	civ3::direct_at<civ3::engine::sprite_draw>(c, depth, civ3::Sprite(c, self.custom_leader_buttons()[2].addr),
		self.form().surface(), 0x1a0, 0x11b, civ3::Palette(c, 0));
	direct_at<player_setup_draw_leader_title>(c, depth, self, count);
	sound(c, depth, sound_pedia);
	const CustomLeader l = self.custom_leader();
	int32_t gender;
	for (;;) {
		Popup(c, popup).set_script_text_at(c, depth, civ3::script_path(c).addr, ::civ3::source_literals::str_customnames.ptr().addr, -1, 0, Popup::cancel | 0x4, 0);
		// Each name the custom leader's, else (but for random) the civilization's.
		if (self.civilization() != civ_count(c)) {
			const auto name = [&](uint32_t into, uint32_t own, auto default_name) {
				const uint32_t text = empty(c, own) ? default_name(record(c, self.civilization())).addr : own;
				Bytes(c, into).strcpy(Bytes(c, text));
			};
			name(adjective_at, l.adjective().addr, [&](biq::Civilization civ) { return civ.get_adjective_at(c, depth); });
			name(formal_at, l.formal_name().addr, [&](biq::Civilization civ) { return civ.get_name_at(c, depth); });
			name(name_at, l.leader_name().addr, [&](biq::Civilization civ) { return civ.get_leader_name_text_at(c, depth); });
			name(noun_at, l.noun().addr, [&](biq::Civilization civ) { return civ.get_noun_at(c, depth); });
			name(title_at, l.leader_title().addr, [&](biq::Civilization civ) { return civ.get_leader_title_text_at(c, depth); });
			gender = !empty(c, l.leader_name().addr) ? l.gender().get()
			                                         : record(c, self.civilization()).leader_gender().get();
		} else {
			::civ3::Bytes(c, adjective_at).strcpy(::civ3::Bytes(c, l.adjective().addr));
			::civ3::Bytes(c, formal_at).strcpy(::civ3::Bytes(c, l.formal_name().addr));
			::civ3::Bytes(c, name_at).strcpy(::civ3::Bytes(c, l.leader_name().addr));
			::civ3::Bytes(c, noun_at).strcpy(::civ3::Bytes(c, l.noun().addr));
			::civ3::Bytes(c, title_at).strcpy(::civ3::Bytes(c, l.leader_title().addr));
			gender = l.gender();
		}
		const auto field = [&](uint32_t label_at, uint32_t text, uint32_t size) {
			civ3::direct_at<civ3::ui::text_field_group_add>(c, depth,
				Popup(c, popup).choices_storage().text_fields(), label(c, depth, label_at), text, size);
		};
		field(0x388, name_at, 0x14);
		field(0x38c, formal_at, 0x14);
		field(0x390, noun_at, 0x14);
		field(0x394, adjective_at, 0xf);
		field(0x3ec, title_at, 0x17);
		if (civ3::direct_at<civ3::ui::popup_show>(c, depth, civ3::Popup(c, popup), 0, 0) < 0) return;
		// [guess] The script's reset button, which clears the names and asks again.
		if (Popup(c, popup).unknown_1fd8() == 0) break;
		clear_custom_leader(self);
	}
	// The names the player changed taken; a new leader's name asks for its
	// gender too.
	const auto take = [&](uint32_t shown, uint32_t entered, uint32_t into) {
		if (::civ3::Bytes(c, shown).str() == ::civ3::Bytes(c, entered).str()) return false;
		::civ3::Bytes(c, into).strcpy(::civ3::Bytes(c, entered));
		return true;
	};
	const bool renamed = take(name_at, civ3::entered_text_slots(c)[0].addr, l.leader_name().addr);
	take(formal_at, civ3::entered_text_slots(c)[1].addr, l.formal_name().addr);
	take(noun_at, civ3::entered_text_slots(c)[2].addr, l.noun().addr);
	take(adjective_at, civ3::entered_text_slots(c)[3].addr, l.adjective().addr);
	take(title_at, civ3::entered_text_slots(c)[4].addr, l.leader_title().addr);
	if (!renamed) return;
	civ3::direct_at<civ3::engine::text_param_string>(c, depth, 0, l.leader_name().addr, -1, -1);
	Popup(c, popup).set_script_text_at(c, depth, civ3::script_path(c).addr, ::civ3::source_literals::str_customgender.ptr().addr, -1, 0, 0, 0);
	civ3::direct_at<civ3::ui::popup_add_choice>(c, depth, Popup(c, popup).choices(), label(c, depth, 0x41c), 0);
	civ3::direct_at<civ3::ui::popup_add_choice>(c, depth, Popup(c, popup).choices(), label(c, depth, 0x420), 1);
	Popup(c, popup).preset() = gender;
	l.gender() = civ3::direct_at<civ3::ui::popup_show>(c, depth, civ3::Popup(c, popup), 0, 0);
}

void player_setup_picker_open(rc::Cpu& c, PlayerSetupPicker self) {
	constexpr uint32_t depth = 0x10;
	const PlayerSetup screen(c, self.screen());
	const int32_t count = civ_count(c);
	// The civilizations taken: the player's and the other players'.
	uint32_t taken = screen.civilization() >= 0 && screen.civilization() != count ? bit(screen.civilization()) : 0;
	for (int32_t k = 0; k < players(c); ++k) taken |= bit(screen.civs()[u32(k)]);
	// Its list emptied.
	const ListBox drop = self.picker().drop().box();
	civ3::direct_at<civ3::ui::name_list_clear>(c, depth, civ3::NameList(c, drop.base().rows().addr));
	drop.base().selected() = 0;
	drop.top() = 0;
	drop.lines() = 0;
	const auto own = [&] { return int32_t{screen.civs()[u32(self.player().get())]}; };
	const auto add = [&](uint32_t text, int32_t id) { civ3::direct_at<civ3::ui::picker_add>(c, depth,
		self.picker(), text, id); };
	const auto civ_name = [&](int32_t civ) { return record(c, civ).get_name(c).addr; };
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
		else if ((~taken & bit(k)) && static_cast<uint32_t>(civ3::direct<civ3::biq::game_setup::is_playable>(c,
			civ3::the_scenario(c).game_setup(), k)))
			add(civ_name(k), k);
		else --rows;
	}
	// As high as its rows of 19, up to 0x156, below its field.
	const auto field_height = [&](uint32_t at) {
		const uint32_t jgl = self.picker().field().form().surface().jgl_surface();
		return jgl ? static_cast<int32_t>(engine::WindowSurface(c, jgl).height_at(c, at)) : 0;
	};
	const int32_t lines = 19 * rows;
	const int32_t first = field_height(depth + 4);
	const int32_t most = field_height(depth + 4) + 0x156;
	const int32_t height = lines + first < most ? field_height(depth) + lines : field_height(depth) + 0x156;
	civ3::direct_at<civ3::ui::picker_create>(c, depth, self.picker(), self.x().get(), self.y().get(),
		self.width().get(), u32(height), civ3::Window(c, screen.addr), 0);
	const ListBoxBase font_list = Bytes(c, self.addr + Picker::drop_list_vbptr).at<vptr>(0).virtual_base<ListBoxBase>(2);
	const DrawingFont list_font = civ3::ui::font_get_at(c, depth, 0xe, 0, 0);
	direct_at<ui::list_part_set_fonts>(c, depth, font_list, list_font, 0, 0);
	const Surface font_surface(c, self.picker().field().form().surface().addr);
	const DrawingFont main_font = civ3::ui::font_get_at(c, depth, 0xe, 0, 0);
	direct_at<engine::surface_set_font>(c, depth, font_surface, main_font, DrawingFont(c, 0), DrawingFont(c, 0), DrawingFont(c, 0));
	close_open_picker(c, depth, screen);
	screen.open_picker() = self.player().get();
	civ3::direct_at<civ3::ui::picker_open>(c, depth, civ3::Picker(c, self.addr));
	civ3::direct_at<civ3::ui::picker_reset>(c, depth, civ3::Picker(c, self.addr));
	civ3::direct_at<civ3::ui::picker_select>(c, depth, civ3::Picker(c, self.addr), own());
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
	civ3::direct_at<civ3::ui::picker_reset>(c, 0, civ3::Picker(c, self.addr));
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
