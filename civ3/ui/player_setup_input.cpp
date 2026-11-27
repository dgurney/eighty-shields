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

int32_t civ_count() { return civ3::the_scenario().civilization_count(); }
int32_t difficulty_count() { return civ3::the_scenario().difficulty_count(); }
int32_t map_civs() { return civ3::the_map().civ_count(); }
int32_t leader_count() { return civ3::the_scenario().leader_count(); }
int32_t human_leader() { return civ3::the_scenario().first_human_player(); }
bool has_human_leader() { return leader_count() > 0 && human_leader() > -1; }
int32_t players() { return std::min(map_civs(), civ_count() - 1) - 1; }
uint32_t bit(int32_t k) { return 1u << (u32(k) & 31); }

biq::Civilization record(int32_t civ) {
	return civ3::the_scenario().civilizations()[u32(civ)];
}

// From `depth` below the entry esp.
gaddr<char> label(uint32_t offset) {
	return civ3::engine::text_buffer_check_ptr(civ3::the_text_buffer(), civ3::text_labels()[(offset) / 4].get());
}

bool empty(gaddr<char> text) { return Bytes(text).at<uint8_t>(0) == 0; }

// The sounds of a choice, of a rule's check box, of the Civilopedia and the
// custom leader, of a picker opened, and of the screen's acceptance and
// cancelling.
constexpr uint32_t sound_choice = 0x1b, sound_rule = 0xd, sound_pedia = 0x1a, sound_picker = 0x27, sound_accept = 0,
                   sound_cancel = 1;
constexpr int32_t key_return = 0xd, key_escape = 0x1b;
// The Civilopedia's kinds of a civilization's page and of the
// civilizations' (whose first entry is the second argument, 1).
constexpr int32_t pedia_civilization = 0xc, pedia_civilizations = 0xd;

void sound(uint32_t s) { civ3::game::play_sound_effect(s); }
void refresh(PlayerSetup self) { self.as<::civ3::Window>().refresh(); }
void finish(PlayerSetup self, int32_t result, uint32_t s) {
	self.result() = result;
	sound(s);
	self.as<::civ3::Window>().close();
}

int32_t spot_at(PlayerSetup self, int32_t x, int32_t y) {
	return static_cast<int32_t>(civ3::engine::surface_get_pixel(self.hit_map(), u32(x), u32(y)));
}

// The open picker closed and set back to its player's civilization.
void close_open_picker(PlayerSetup screen) {
	const int32_t open = screen.open_picker();
	if (open == -1) return;
	civ3::ui::picker_close(screen.pickers()[u32(open)].as<civ3::Picker>());
	civ3::ui::picker_reset(screen.pickers()[u32(screen.open_picker())].as<civ3::Picker>());
	const int32_t k = screen.open_picker();
	civ3::ui::picker_select(screen.pickers()[u32(k)].as<civ3::Picker>(), screen.civs()[u32(k)].get());
	screen.open_picker() = -1;
}

// A civilization's Civilopedia page, the civilizations' where it is random.
void show_civilization(int32_t civ) {
	const Civilopedia pedia = civ3::the_civilopedia();
	const int32_t link = civ < civ_count() ? civilopedia_link(pedia, civ, pedia_civilization)
	                                        : civilopedia_link(pedia, 1, pedia_civilizations);
	civilopedia_show_entry(pedia, link, static_cast<uint8_t>(1));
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

void select(PlayerSetup self, int32_t k, int32_t civ) {
	civ3::ui::picker_select(self.pickers()[u32(k)].as<civ3::Picker>(), civ);
}

} // namespace

void player_setup_mouse_move(PlayerSetup self, int32_t x, int32_t y) {
	const int32_t before = self.hovered();
	const int32_t spot = spot_at(self, x, y);
	self.hovered() = spot;
	if (spot == 0xff) self.hovered() = -1;
	if (self.hovered() == before) return;
	if (self.hovered() != -1 && civ3::engine::feedback_on())
		civ3::engine::feedback_play(::civ3::source_literals::str_mouseoverleft.ptr());
	refresh(self);
}

void player_setup_left_up(PlayerSetup self, int32_t x, int32_t y) {
	self.hovered() = spot_at(self, x, y);
	close_open_picker(self);
	const int32_t spot = self.hovered(), count = civ_count();
	const int32_t d = difficulty_count();
	if (spot <= count) {
		// A civilization: its leader shown (but for random), and the other
		// players that had it made random but those the scenario fixes.
		if (spot == self.civilization()) return refresh(self);
		sound(sound_choice);
		if (!has_human_leader() ||
		    !civ3::the_scenario().leaders()[u32(human_leader())].custom_civ_data())
			clear_custom_leader(self);
		const int32_t before = self.civilization();
		self.civilization() = self.hovered();
		if (self.civilization() >= civ_count()) return refresh(self);
		if (self.civilization() != before) {
			self.leader_time() = platform::timer::milliseconds();
			leader_art_load(self.leader(), self.civilization().get(), true, ::civ3::player_setup_leader_era().get());
			leader_art_reset(self.leader());
			leader_art_set_mood(self.leader(), ::civ3::player_setup_leader_mood().get());
		}
		int32_t fixed = 0;
		for (int32_t k = 0; k < players(); ++k)
			if (has_human_leader() && (self.fixed_players() & bit(k))) ++fixed;
		if (fixed >= players()) return refresh(self);
		for (int32_t k = 0; k < players(); ++k) {
			const int32_t civ = self.civilization();
			if (civ == civ_count() || civ == 0 || self.civs()[u32(k)] != civ) continue;
			self.civs()[u32(k)] = civ_count();
			select(self, k, civ_count());
		}
	} else if (spot == count + 1) {
		player_setup_name_leader(self);
		sound(sound_choice);
	} else if (spot < d + count + 2) {
		sound(sound_choice);
		self.difficulty() = self.hovered() - civ_count() - 2;
	} else if (spot < d + count + 0x14) {
		// A rule's check box, its bit toggled.
		sound(sound_rule);
		const int32_t k = self.hovered() - difficulty_count() - civ_count() - 2;
		const uint32_t rule = static_cast<uint32_t>(::civ3::source_literals::player_setup_rule_bits.get()[u32(k)]);
		self.rules() = (self.rules() & rule) ? self.rules() & ~rule : self.rules() | rule;
		self.hovered() = -1;
	} else if (spot == d + count + 0x14) {
		sound(sound_choice);
		self.rules() = player_setup_all_rules();
	} else if (spot == d + count + 0x15) {
		// All random: every other player but those the scenario fixes.
		for (int32_t k = 0; k < players(); ++k) {
			if (has_human_leader() && (self.fixed_players() & bit(k))) continue;
			self.civs()[u32(k)] = civ_count();
			select(self, k, civ_count());
		}
	} else if (spot < d + count + 0x1b) {
		sound(sound_choice);
		self.aggression() = self.hovered() - difficulty_count() - civ_count() - 0x16;
	} else {
		self.hovered() = -1;
	}
	refresh(self);
}

void player_setup_right_up(PlayerSetup self, int32_t x, int32_t y) {
	self.hovered() = spot_at(self, x, y);
	close_open_picker(self);
	const int32_t spot = self.hovered();
	if (spot <= civ_count()) show_civilization(spot);
}

uint32_t player_setup_key_down(PlayerSetup self, int32_t, int32_t key) {
	if (key == key_return) finish(self, 0, sound_accept);
	else if (key == key_escape) finish(self, -1, sound_cancel);
	return 1;
}

namespace {

// The limits' popup's frame: its depth before it saves three more
// registers and after, and below the entry esp the entry's label and the
// limit's key, and the popup of a limit's entry (a game popup).

// A limit of the popup's: its key in the script, its entry's label, and the
// least and most it takes.
struct Limit {
	gaddr<const char> key;
	uint32_t label;
	int32_t least, most;
};

// The limit popup's destructor, inlined: its choices' list's members, the
// list at 0x14c8 by its virtual base's destructor; both name lists whole,
// each step's clear called; and its buttons'.
void destruct_limit_popup(GamePopup p) {
	destruct_game_popup_start(p);
	const Popup popup = p.popup();
	const PopupChoicesStorage choices = popup.choices_storage();
	destruct_popup_choices_members(choices, false);
	list_part_destruct(choices.part());
	engine::form_destruct(choices.form());
	destruct_popup_list<Inline::all>(popup.texts());
	destruct_popup_list<Inline::all>(popup.script_button_labels());
	destruct_game_popup_end<Inline::once, Inline::once>(p);
}

// Game Limits: the limits' popup, the scenario's own where it has its own
// rules or victory conditions, shown until it is closed; with the default
// ones, each choice asks for its limit in a popup of its own, which keeps a
// number in its range (0 only as "0", none below 0).
void limits(PlayerSetup self) {
	uint8_t limit_key_at_storage[0x104]{};
	uint8_t limit_label_at_storage[0x104]{};
	civ3::storage_t<GamePopup> entry_storage{};
	const GamePopup entry = civ3::local_view<GamePopup>(entry_storage);
	construct_game_popup(entry);
	const Popup form = Popup(civ3::ui::get_popup_form());
	int32_t choice = civ3::the_scenario().game_setup().use_time_limit() != 0;
	const biq::GameSetup setup = civ3::the_scenario().game_setup();
	const Limit table[] = {
	    {::civ3::source_literals::str_limit_turn.ptr(), 0x758, 1, 1000},          {::civ3::source_literals::str_limit_vp.ptr(), 0x74c, 1000, 1000000},
	    {::civ3::source_literals::str_limit_elim.ptr(), 0xca0, 1, 10},            {::civ3::source_literals::str_limit_city.ptr(), 0xca4, 2000, 50000},
	    {::civ3::source_literals::str_limit_civ.ptr(), 0xca8, 5000, 500000},      {::civ3::source_literals::str_limit_domt.ptr(), 0xcac, 15, 100},
	    {::civ3::source_literals::str_limit_domp.ptr(), 0xcb0, 15, 100},          {::civ3::source_literals::str_limit_wonder.ptr(), 0xcb4, 0, 100},
	    {::civ3::source_literals::str_limit_kills.ptr(), 0xcb8, 0, 100},          {::civ3::source_literals::str_limit_advance.ptr(), 0xcbc, 0, 100},
	    {::civ3::source_literals::str_limit_conquest.ptr(), 0xcc0, 0, 1000},      {::civ3::source_literals::str_limit_vploc.ptr(), 0xcc4, 0, 100},
	    {::civ3::source_literals::str_limit_vpcap.ptr(), 0xcc8, 0, 10000},        {::civ3::source_literals::str_limit_goldcap.ptr(), 0xccc, 0, 10000},
	};
	// The turn limit and the victory conditions, in the order of the
	// popup's parameters and choices.
	const auto value = [&](int32_t k) -> Field<int32_t> { return k == 0 ? self.turn_limit() : self.victory()[u32(k - 1)]; };
	const auto defaults = [&] { return setup.default_victory_conditions() && setup.use_default_rules(); };
	for (;;) {
		for (int32_t k = 0; k < 14; ++k) civ3::engine::text_param_int(u32(k), value(k).get());
		const gaddr<const char> key = defaults() ? ::source_literals::str_end_game_limits.ptr() : ::source_literals::str_end_game_limits_scenario.ptr();
		form.set_script_text(civ3::script_path().ptr(), key, -1, 0, Popup::cancel, 0);
		form.preset() = choice;
		const int32_t picked = civ3::ui::popup_show(form, 0, 0);
		if (!defaults() || u32(picked) > 0xd) break;
		const Limit& limit = table[picked];
		::civ3::Bytes(civ3::local_view<uint8_t[0x104]>(limit_key_at_storage).ptr()).strcpy(::civ3::Bytes(limit.key));
		::civ3::Bytes(civ3::local_view<uint8_t[0x104]>(limit_label_at_storage).ptr()).strcpy(::civ3::Bytes(label(limit.label)));
		Field<int32_t> v = value(picked);
		entry.as<Popup>().set_script_text(civ3::script_path().ptr(), civ3::local_view<uint8_t[0x104]>(limit_key_at_storage).ptr().as<const char>(), -1, 0, Popup::cancel | 0x4, 0);
		choice = picked;
		civ3::temp_str().bytes()[0] = 0;
		crt::write_decimal(civ3::temp_str().ptr().as<char>(), v);
		civ3::ui::text_field_group_add(entry.popup().choices_storage().text_fields(), civ3::local_view<uint8_t[0x104]>(limit_label_at_storage).ptr().as<const char>(), civ3::temp_str().ptr(), 0x14);
		if (static_cast<uint32_t>(civ3::ui::popup_show(entry.as<civ3::Popup>(), 0, 0)) != 0) continue;
		const int32_t n = crt::read_decimal(civ3::entered_text().ptr());
		if (n == 0 ? civ3::entered_text().get() != Bytes(::civ3::source_literals::str_zero.ptr()).str() : n < 0) continue;
		v = n;
		if (n < limit.least) v = limit.least;
		else if (n > limit.most) v = limit.most;
	}
	destruct_limit_popup(entry);
}

} // namespace

void player_setup_command(PlayerSetup self, int32_t id) {
	switch (id) {
	case -1:
		finish(self, -1, sound_cancel);
		break;
	case 0:
		finish(self, 0, sound_accept);
		break;
	case 1:
		show_civilization(self.civilization());
		sound(sound_pedia);
		break;
	case 2:
		limits(self);
		break;
	default:
		break;
	}
}

void player_setup_name_leader(PlayerSetup self) {
	uint8_t name_at_storage[32]{};
	uint8_t title_at_storage[24]{};
	uint8_t formal_at_storage[40]{};
	uint8_t noun_at_storage[40]{};
	uint8_t adjective_at_storage[40]{};
	// The five names' texts where the original's frame has them, which the
	// popup's fields start from; the calls go below it.
	const gaddr<uint8_t> name_at = civ3::local_view<uint8_t[32]>(name_at_storage).ptr(), title_at = civ3::local_view<uint8_t[24]>(title_at_storage).ptr(), formal_at = civ3::local_view<uint8_t[40]>(formal_at_storage).ptr(), noun_at = civ3::local_view<uint8_t[40]>(noun_at_storage).ptr(),
	               adjective_at = civ3::local_view<uint8_t[40]>(adjective_at_storage).ptr();
	const Popup popup = Popup(civ3::ui::get_popup_form());
	const int32_t count = civ_count();
	civ3::engine::sprite_draw(self.custom_leader_buttons()[2], self.form().surface(), 0x1a0, 0x11b, civ3::Palette::none());
	player_setup_draw_leader_title(self, count);
	sound(sound_pedia);
	const CustomLeader l = self.custom_leader();
	int32_t gender;
	for (;;) {
		popup.set_script_text(civ3::script_path().ptr(), ::civ3::source_literals::str_customnames.ptr(), -1, 0, Popup::cancel | 0x4, 0);
		// Each name the custom leader's, else (but for random) the civilization's.
		if (self.civilization() != civ_count()) {
			const auto name = [&](gaddr<uint8_t> into, gaddr<char> own, auto default_name) {
				const gaddr<const char> text = empty(own) ? default_name(record(self.civilization())) : own;
				Bytes(into).strcpy(Bytes(text));
			};
			name(adjective_at, l.adjective().ptr(), [&](biq::Civilization civ) { return civ.get_adjective(); });
			name(formal_at, l.formal_name().ptr(), [&](biq::Civilization civ) { return civ.get_name(); });
			name(name_at, l.leader_name().ptr(), [&](biq::Civilization civ) { return civ.get_leader_name_text(); });
			name(noun_at, l.noun().ptr(), [&](biq::Civilization civ) { return civ.get_noun(); });
			name(title_at, l.leader_title().ptr(), [&](biq::Civilization civ) { return civ.get_leader_title_text(); });
			gender = !empty(l.leader_name().ptr()) ? l.gender().get()
			                                         : record(self.civilization()).leader_gender().get();
		} else {
			::civ3::Bytes(adjective_at).strcpy(civ3::bytes_of(l.adjective()));
			::civ3::Bytes(formal_at).strcpy(civ3::bytes_of(l.formal_name()));
			::civ3::Bytes(name_at).strcpy(civ3::bytes_of(l.leader_name()));
			::civ3::Bytes(noun_at).strcpy(civ3::bytes_of(l.noun()));
			::civ3::Bytes(title_at).strcpy(civ3::bytes_of(l.leader_title()));
			gender = l.gender();
		}
		const auto field = [&](uint32_t label_at, gaddr<uint8_t> text, uint32_t size) {
			civ3::ui::text_field_group_add(popup.choices_storage().text_fields(), label(label_at), text.as<const char>(), size);
		};
		field(0x388, name_at, 0x14);
		field(0x38c, formal_at, 0x14);
		field(0x390, noun_at, 0x14);
		field(0x394, adjective_at, 0xf);
		field(0x3ec, title_at, 0x17);
		if (civ3::ui::popup_show(popup, 0, 0) < 0) return;
		// [guess] The script's reset button, which clears the names and asks again.
		if (popup.unknown_1fd8() == 0) break;
		clear_custom_leader(self);
	}
	// The names the player changed taken; a new leader's name asks for its
	// gender too.
	const auto take = [&](gaddr<uint8_t> shown, gaddr<char> entered, gaddr<char> into) {
		if (::civ3::Bytes(shown).str() == ::civ3::Bytes(entered).str()) return false;
		::civ3::Bytes(into).strcpy(::civ3::Bytes(entered));
		return true;
	};
	const bool renamed = take(name_at, civ3::entered_text_slots()[0].ptr(), l.leader_name().ptr());
	take(formal_at, civ3::entered_text_slots()[1].ptr(), l.formal_name().ptr());
	take(noun_at, civ3::entered_text_slots()[2].ptr(), l.noun().ptr());
	take(adjective_at, civ3::entered_text_slots()[3].ptr(), l.adjective().ptr());
	take(title_at, civ3::entered_text_slots()[4].ptr(), l.leader_title().ptr());
	if (!renamed) return;
	civ3::engine::text_param_string(0, l.leader_name().ptr(), -1, -1);
	popup.set_script_text(civ3::script_path().ptr(), ::civ3::source_literals::str_customgender.ptr(), -1, 0, 0, 0);
	civ3::ui::popup_add_choice(popup.choices(), label(0x41c), 0);
	civ3::ui::popup_add_choice(popup.choices(), label(0x420), 1);
	popup.preset() = gender;
	l.gender() = civ3::ui::popup_show(popup, 0, 0);
}

void player_setup_picker_open(PlayerSetupPicker self) {
	const PlayerSetup screen(self.screen());
	const int32_t count = civ_count();
	// The civilizations taken: the player's and the other players'.
	uint32_t taken = screen.civilization() >= 0 && screen.civilization() != count ? bit(screen.civilization()) : 0;
	for (int32_t k = 0; k < players(); ++k) taken |= bit(screen.civs()[u32(k)]);
	// Its list emptied.
	const ListBox drop = self.picker().drop().box();
	civ3::ui::name_list_clear(drop.base().rows());
	drop.base().selected() = 0;
	drop.top() = 0;
	drop.lines() = 0;
	const auto own = [&] { return int32_t{screen.civs()[u32(self.player().get())]}; };
	const auto add = [&](gaddr<const char> text, int32_t id) { civ3::ui::picker_add(self.picker(), text, id); };
	const auto civ_name = [&](int32_t civ) { return record(civ).get_name(); };
	// Its own first (none, random or a civilization), then none, random and
	// each civilization that no one has and is playable, but its own.
	{
		const int32_t civ = own();
		add(civ == 0 ? label(0x354) : civ == civ_count() ? label(0x884) : civ_name(civ), civ);
	}
	int32_t rows = 1;
	for (int32_t k = 0; k <= civ_count(); ++k) {
		++rows;
		if (k == 0 && own() != 0) add(label(0x354), 0);
		else if (k == civ_count() && own() != civ_count()) add(label(0x884), k);
		else if ((~taken & bit(k)) && static_cast<uint32_t>(civ3::biq::game_setup::is_playable(civ3::the_scenario().game_setup(), k)))
			add(civ_name(k), k);
		else --rows;
	}
	// As high as its rows of 19, up to 0x156, below its field.
	const auto field_height = [&]() {
		const engine::WindowSurface jgl = self.picker().field().form().surface().jgl_surface()->as<engine::WindowSurface>();
		return jgl ? static_cast<int32_t>(jgl.height()) : 0;
	};
	const int32_t lines = 19 * rows;
	const int32_t first = field_height();
	const int32_t most = field_height() + 0x156;
	const int32_t height = lines + first < most ? field_height() + lines : field_height() + 0x156;
	civ3::ui::picker_create(self.picker(), self.x().get(), self.y().get(), self.width().get(), u32(height), screen.as<civ3::Window>(), 0);
	const ListBoxBase font_list = self.picker().drop().box().base();
	const DrawingFont list_font = civ3::ui::font_get(0xe, 0);
	ui::list_part_set_fonts(font_list, list_font, civ3::DrawingFont::none(), civ3::DrawingFont::none());
	const Surface font_surface = self.picker().field().form().surface();
	const DrawingFont main_font = civ3::ui::font_get(0xe, 0);
	engine::surface_set_font(font_surface, main_font, DrawingFont::none(), DrawingFont::none(), DrawingFont::none());
	close_open_picker(screen);
	screen.open_picker() = self.player().get();
	civ3::ui::picker_open(self.as<civ3::Picker>());
	civ3::ui::picker_reset(self.as<civ3::Picker>());
	civ3::ui::picker_select(self.as<civ3::Picker>(), own());
	sound(sound_picker);
}

void player_setup_picker_chosen(PlayerSetupPicker self) {
	const PlayerSetup screen(self.screen());
	Field<int32_t> civ = screen.civs()[u32(self.player().get())];
	const int32_t chosen = self.picker().chosen();
	if (chosen != civ && chosen != -1) {
		civ = chosen;
		refresh(PlayerSetup(self.screen()));
	}
	sound(sound_choice);
	civ3::ui::picker_reset(self.as<civ3::Picker>());
}

} // namespace civ3::ui

