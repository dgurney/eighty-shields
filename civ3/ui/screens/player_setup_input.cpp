// The player setup screen's input, its custom leader's and limits' popups
// and its pickers' slots (civ3/include/civ3/ui/player_setup.h).

#include "civ3/engine/drawing.h"
#include "civ3/engine/state.h"
#include "civ3/engine/startup.h"
#include "civ3/ui/text_field_group.h"
#include "civ3/ui/choice_grid.h"
#include "civ3/ui/ui_styles.h"
#include "civ3/engine/window_graphics.h"
#include "civ3/engine/snippets.h"
#include "civ3/engine/text.h"
#include "civ3/engine/sprites.h"
#include "civ3/game/audio.h"
#include "civ3/ui/picker.h"
#include "civ3/engine/window.h"
#include "civ3/engine/files.h"
#include "civ3/game/labels.h"
#include "civ3/globals.h"
#include "civ3/game/map.h"
#include "civ3/ui/check_box.h"
#include "civ3/ui/list_part.h"
#include "civ3/ui/name_list.h"
#include "civ3/ui/popup.h"
#include "civ3/ui/radio_list.h"
#include "civ3/source_literals.h"
#include "civ3/ui/source_literals.h"
#include "civ3/exe_names.h"
#include "civ3/text.h"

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
#include "civ3/game/state.h"
#include "civ3/ui/state.h"

namespace civ3::ui {

namespace {

int32_t difficulty_count() { return civ3::the_scenario().difficulty_count; }
int32_t map_civs() { return civ3::the_map().civ_count; }
bool has_human_leader() { return civ3::the_scenario().leader_count > 0 && civ3::the_scenario().first_human_player > -1; }
int32_t players() { return std::min(map_civs(), civ3::the_scenario().civilization_count - 1) - 1; }

biq::Civilization* record(int32_t civ) {
	return &civ3::the_scenario().civilizations[civ];
}

// From `depth` below the entry esp.

bool empty(char* text) { return text[0] == 0; }

// The sounds of a choice, of a rule's check box, of the Civilopedia and the
// custom leader, of a picker opened, and of the screen's acceptance and
// cancelling.
constexpr uint32_t sound_choice = 0x1b, sound_rule = 0xd, sound_pedia = 0x1a, sound_picker = 0x27, sound_accept = 0,
                   sound_cancel = 1;
constexpr int32_t key_return = 0xd, key_escape = 0x1b;
// The Civilopedia's kinds of a civilization's page and of the
// civilizations' (whose first entry is the second argument, 1).
constexpr int32_t pedia_civilization = 0xc, pedia_civilizations = 0xd;

void sound(uint32_t s) { civ3::game::play_sound_effect(civ3::game_state, s); }
void refresh(PlayerSetup* self) { static_cast<::civ3::Window*>(self)->refresh(); }
void finish(PlayerSetup* self, int32_t result, uint32_t s) {
	self->result = result;
	sound(s);
	static_cast<::civ3::Window*>(self)->close();
}

int32_t spot_at(PlayerSetup* self, int32_t x, int32_t y) {
	return static_cast<int32_t>(self->hit_map.Surface::get_pixel(static_cast<uint32_t>(x), static_cast<uint32_t>(y)));
}

// The open picker closed and set back to its player's civilization.
void close_open_picker(PlayerSetup* screen) {
	const int32_t open = screen->open_picker;
	if (open == -1) return;
	static_cast<civ3::Picker*>(&screen->pickers[open])->close();
	static_cast<civ3::Picker*>(&screen->pickers[screen->open_picker])->reset();
	const int32_t k = screen->open_picker;
	static_cast<civ3::Picker*>(&screen->pickers[k])->select(screen->civs[k]);
	screen->open_picker = -1;
}

// A civilization's Civilopedia* page, the civilizations' where it is random.
void show_civilization(int32_t civ) {
	Civilopedia* pedia = &the_civilopedia();
	const int32_t link = civ < civ3::the_scenario().civilization_count ? pedia->linked_entry(civ, pedia_civilization)
	                                        : pedia->linked_entry(1, pedia_civilizations);
	pedia->show_entry(link, static_cast<uint8_t>(1));
}

// The custom leader's names and gender cleared, its unknown_b4 set (as its
// defaults have it).
void clear_custom_leader(PlayerSetup* self) {
	CustomLeader* l = &self->custom_leader;
	l->adjective[0] = 0;
	l->formal_name[0] = 0;
	l->leader_name[0] = 0;
	l->noun[0] = 0;
	l->leader_title[0] = 0;
	l->gender = 0;
	l->unknown_b4 = 1;
}

void select(PlayerSetup* self, int32_t k, int32_t civ) {
	static_cast<civ3::Picker*>(&self->pickers[k])->select(civ);
}

} // namespace

} // namespace civ3::ui

void civ3::PlayerSetup::move(int32_t x, int32_t y) {
	PlayerSetup* self = this;
	const int32_t before = self->hovered;
	const int32_t spot = ui::spot_at(self, x, y);
	self->hovered = spot;
	if (spot == 0xff) self->hovered = -1;
	if (self->hovered == before) return;
	if (self->hovered != -1 && civ3::engine::feedback_on())
		civ3::engine::feedback_play(::civ3::source_literals::str_mouseoverleft.ptr());
	ui::refresh(self);
}

void civ3::PlayerSetup::left_up(int32_t x, int32_t y) {
	PlayerSetup* self = this;
	self->hovered = ui::spot_at(self, x, y);
	ui::close_open_picker(self);
	const int32_t spot = self->hovered, count = civ3::the_scenario().civilization_count;
	const int32_t d = ui::difficulty_count();
	if (spot <= count) {
		// A civilization: its leader shown (but for random), and the other
		// players that had it made random but those the scenario fixes.
		if (spot == self->civilization) return ui::refresh(self);
		ui::sound(ui::sound_choice);
		if (!ui::has_human_leader() ||
		    !civ3::the_scenario().leaders[civ3::the_scenario().first_human_player].custom_civ_data)
			ui::clear_custom_leader(self);
		const int32_t before = self->civilization;
		self->civilization = self->hovered;
		if (self->civilization >= civ3::the_scenario().civilization_count) return ui::refresh(self);
		if (self->civilization != before) {
			self->leader_time = platform::timer::milliseconds();
			self->leader.load(self->civilization, true, ::civ3::player_setup_leader_era());
			self->leader.reset();
			self->leader.set_mood(::civ3::player_setup_leader_mood());
		}
		int32_t fixed = 0;
		for (int32_t k = 0; k < ui::players(); ++k)
			if (ui::has_human_leader() && (self->fixed_players & civ3::bit(k))) ++fixed;
		if (fixed >= ui::players()) return ui::refresh(self);
		for (int32_t k = 0; k < ui::players(); ++k) {
			const int32_t civ = self->civilization;
			if (civ == civ3::the_scenario().civilization_count || civ == 0 || self->civs[k] != civ) continue;
			self->civs[k] = civ3::the_scenario().civilization_count;
			ui::select(self, k, civ3::the_scenario().civilization_count);
		}
	} else if (spot == count + 1) {
		self->name_leader();
		ui::sound(ui::sound_choice);
	} else if (spot < d + count + 2) {
		ui::sound(ui::sound_choice);
		self->difficulty = self->hovered - civ3::the_scenario().civilization_count - 2;
	} else if (spot < d + count + 0x14) {
		// A rule's check box, its bit toggled.
		ui::sound(ui::sound_rule);
		const int32_t k = self->hovered - ui::difficulty_count() - civ3::the_scenario().civilization_count - 2;
		const uint32_t rule = static_cast<uint32_t>(::civ3::source_literals::player_setup_rule_bits.get()[k]);
		self->rules = (self->rules & rule) ? self->rules & ~rule : self->rules | rule;
		self->hovered = -1;
	} else if (spot == d + count + 0x14) {
		ui::sound(ui::sound_choice);
		self->rules = ui::player_setup_all_rules();
	} else if (spot == d + count + 0x15) {
		// All random: every other player but those the scenario fixes.
		for (int32_t k = 0; k < ui::players(); ++k) {
			if (ui::has_human_leader() && (self->fixed_players & civ3::bit(k))) continue;
			self->civs[k] = civ3::the_scenario().civilization_count;
			ui::select(self, k, civ3::the_scenario().civilization_count);
		}
	} else if (spot < d + count + 0x1b) {
		ui::sound(ui::sound_choice);
		self->aggression = self->hovered - ui::difficulty_count() - civ3::the_scenario().civilization_count - 0x16;
	} else {
		self->hovered = -1;
	}
	ui::refresh(self);
}

void civ3::PlayerSetup::right_click(int32_t x, int32_t y) {
	PlayerSetup* self = this;
	self->hovered = ui::spot_at(self, x, y);
	ui::close_open_picker(self);
	const int32_t spot = self->hovered;
	if (spot <= civ3::the_scenario().civilization_count) ui::show_civilization(spot);
}

uint32_t civ3::PlayerSetup::on_key(int32_t, int32_t key) {
	PlayerSetup* self = this;
	if (key == ui::key_return) ui::finish(self, 0, ui::sound_accept);
	else if (key == ui::key_escape) ui::finish(self, -1, ui::sound_cancel);
	return 1;
}

namespace civ3::ui {

namespace {

// The limits' popup's frame: its depth before it saves three more
// registers and after, and below the entry esp the entry's label and the
// limit's key, and the popup of a limit's entry (a game popup).

// A limit of the popup's: its key in the script, its entry's label, and the
// least and most it takes.
struct Limit {
	const char* key;
	uint32_t label;
	int32_t least, most;
};

void limits(PlayerSetup* self) {
	civ3::FixedString<0x104> limit_key_at{};
	civ3::FixedString<0x104> limit_label_at{};
	ZeroFilled<GamePopup> entry_storage;
	GamePopup* entry = entry_storage.get();
	Popup* form = static_cast<Popup*>(civ3::ui::get_popup_form());
	int32_t choice = civ3::the_scenario().game_setup.use_time_limit != 0;
	biq::GameSetup* setup = &civ3::the_scenario().game_setup;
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
	const auto value = [&](int32_t k) -> int32_t& { return k == 0 ? self->turn_limit : self->victory[k - 1]; };
	const auto defaults = [&] { return setup->default_victory_conditions && setup->use_default_rules; };
	for (;;) {
		for (int32_t k = 0; k < 14; ++k) civ3::engine::text_param_int(static_cast<uint32_t>(k), value(k));
		const char* const key = defaults() ? ::source_literals::str_end_game_limits.ptr() : ::source_literals::str_end_game_limits_scenario.ptr();
		form->set_script_text(civ3::script_path().ptr(), key, -1, 0, Popup::cancel, 0);
		form->preset = choice;
		const int32_t picked = form->show(0, 0);
		if (!defaults() || static_cast<uint32_t>(picked) > 0xd) break;
		const Limit& limit = table[picked];
		limit_key_at.assign(cstr::view(limit.key));
		limit_label_at.assign(cstr::view((civ3::labels::get(civ3::game_state, limit.label))));
		auto&& v = value(picked);
		static_cast<Popup*>(entry)->set_script_text(civ3::script_path().ptr(), limit_key_at.ptr(), -1, 0, Popup::cancel | 0x4, 0);
		choice = picked;
		civ3::temp_str()[0] = 0;
		crt::write_decimal(civ3::temp_str().ptr(), v);
		entry->choices_storage.text_fields()->add(limit_label_at.ptr(), civ3::temp_str().ptr(), 0x14);
		if (static_cast<uint32_t>(static_cast<civ3::Popup*>(entry)->show(0, 0)) != 0) continue;
		const int32_t n = crt::read_decimal(snippet_state::entered_text()[0].ptr());
		if (n == 0 ? snippet_state::entered_text()[0].view() != std::string_view(::civ3::source_literals::str_zero.get()) : n < 0) continue;
		v = n;
		if (n < limit.least) v = limit.least;
		else if (n > limit.most) v = limit.most;
	}
}

} // namespace

} // namespace civ3::ui

void civ3::PlayerSetup::command(int32_t id) {
	PlayerSetup* self = this;
	switch (id) {
	case -1:
		ui::finish(self, -1, ui::sound_cancel);
		break;
	case 0:
		ui::finish(self, 0, ui::sound_accept);
		break;
	case 1:
		ui::show_civilization(self->civilization);
		ui::sound(ui::sound_pedia);
		break;
	case 2:
		ui::limits(self);
		break;
	default:
		break;
	}
}

void civ3::PlayerSetup::name_leader() {
	PlayerSetup* self = this;
	// The five names' texts, which the popup's fields start from.
	civ3::FixedString<32> name_at{};
	civ3::FixedString<24> title_at{};
	civ3::FixedString<40> formal_at{};
	civ3::FixedString<40> noun_at{};
	civ3::FixedString<40> adjective_at{};
	Popup* popup = static_cast<Popup*>(civ3::ui::get_popup_form());
	const int32_t count = civ3::the_scenario().civilization_count;
	self->custom_leader_buttons[2].draw(self, 0x1a0, 0x11b, nullptr);
	self->draw_leader_title(count);
	ui::sound(ui::sound_pedia);
	CustomLeader* l = &self->custom_leader;
	int32_t gender;
	for (;;) {
		popup->set_script_text(civ3::script_path().ptr(), ::civ3::source_literals::str_customnames.ptr(), -1, 0, Popup::cancel | 0x4, 0);
		// Each name the custom leader's, else (but for random) the civilization's.
		if (self->civilization != civ3::the_scenario().civilization_count) {
			const auto name = [&](auto& into, char* own, auto default_name) {
				const char* const text = ui::empty(own) ? default_name(ui::record(self->civilization)) : own;
				into.assign(cstr::view(text));
			};
			name(adjective_at, l->adjective.ptr(), [&](biq::Civilization* civ) { return civ->get_adjective(); });
			name(formal_at, l->formal_name.ptr(), [&](biq::Civilization* civ) { return civ->get_name(); });
			name(name_at, l->leader_name.ptr(), [&](biq::Civilization* civ) { return civ->get_leader_name_text(); });
			name(noun_at, l->noun.ptr(), [&](biq::Civilization* civ) { return civ->get_noun(); });
			name(title_at, l->leader_title.ptr(), [&](biq::Civilization* civ) { return civ->get_leader_title_text(); });
			gender = !ui::empty(l->leader_name.ptr()) ? l->gender
			                                         : ui::record(self->civilization)->leader_gender;
		} else {
			adjective_at.assign(l->adjective.view());
			formal_at.assign(l->formal_name.view());
			name_at.assign(l->leader_name.view());
			noun_at.assign(l->noun.view());
			title_at.assign(l->leader_title.view());
			gender = l->gender;
		}
		const auto field = [&](uint32_t label_at, const char* text, uint32_t size) {
			popup->choices_storage.text_fields()->add(civ3::labels::get(civ3::game_state, label_at), text, size);
		};
		field(0x388, name_at.ptr(), 0x14);
		field(0x38c, formal_at.ptr(), 0x14);
		field(0x390, noun_at.ptr(), 0x14);
		field(0x394, adjective_at.ptr(), 0xf);
		field(0x3ec, title_at.ptr(), 0x17);
		if (popup->show(0, 0) < 0) return;
		// [guess] The script's reset button, which clears the names and asks again.
		if (popup->unknown_1fd8 == 0) break;
		ui::clear_custom_leader(self);
	}
	// The names the player changed taken; a new leader's name asks for its
	// gender too.
	const auto take = [&](const char* shown, char* entered, auto&& into) {
		if (cstr::view(shown) == cstr::view(entered)) return false;
		into.assign(cstr::view(entered));
		return true;
	};
	const bool renamed = take(name_at.data(), snippet_state::entered_text()[0].ptr(), l->leader_name);
	take(formal_at.data(), snippet_state::entered_text()[1].ptr(), l->formal_name);
	take(noun_at.data(), snippet_state::entered_text()[2].ptr(), l->noun);
	take(adjective_at.data(), snippet_state::entered_text()[3].ptr(), l->adjective);
	take(title_at.data(), snippet_state::entered_text()[4].ptr(), l->leader_title);
	if (!renamed) return;
	civ3::engine::text_param_string(0, l->leader_name.ptr(), -1, -1);
	popup->set_script_text(civ3::script_path().ptr(), ::civ3::source_literals::str_customgender.ptr(), -1, 0, 0, 0);
	popup->choices()->add_choice(civ3::labels::get(civ3::game_state, 0x41c), 0);
	popup->choices()->add_choice(civ3::labels::get(civ3::game_state, 0x420), 1);
	popup->preset = gender;
	l->gender = popup->show(0, 0);
}

void civ3::PlayerSetupPicker::open_picker() {
	PlayerSetupPicker* self = this;
	PlayerSetup* screen(self->screen);
	const int32_t count = civ3::the_scenario().civilization_count;
	// The civilizations taken: the player's and the other players'.
	uint32_t taken = screen->civilization >= 0 && screen->civilization != count ? civ3::bit(screen->civilization) : 0;
	for (int32_t k = 0; k < ui::players(); ++k) taken |= civ3::bit(screen->civs[k]);
	// Its list emptied.
	ListBox* drop = self->drop()->box();
	drop->base()->rows.clear_names();
	drop->base()->selected = 0;
	drop->top = 0;
	drop->lines = 0;
	const auto own = [&] { return int32_t{screen->civs[self->player]}; };
	const auto add = [&](const char* text, int32_t id) { self->add(text, id); };
	const auto civ_name = [&](int32_t civ) { return ui::record(civ)->get_name(); };
	// Its own first (none, random or a civilization), then none, random and
	// each civilization that no one has and is playable, but its own.
	{
		const int32_t civ = own();
		add(civ == 0 ? civ3::labels::get(civ3::game_state, 0x354) : civ == civ3::the_scenario().civilization_count ? civ3::labels::get(civ3::game_state, 0x884) : civ_name(civ), civ);
	}
	int32_t rows = 1;
	for (int32_t k = 0; k <= civ3::the_scenario().civilization_count; ++k) {
		++rows;
		if (k == 0 && own() != 0) add(civ3::labels::get(civ3::game_state, 0x354), 0);
		else if (k == civ3::the_scenario().civilization_count && own() != civ3::the_scenario().civilization_count) add(civ3::labels::get(civ3::game_state, 0x884), k);
		else if ((~taken & civ3::bit(k)) && static_cast<uint32_t>(civ3::the_scenario().game_setup.is_playable(k)))
			add(civ_name(k), k);
		else --rows;
	}
	// As high as its rows of 19, up to 0x156, below its field.
	const auto field_height = [&]() {
		engine::WindowSurface* jgl = static_cast<engine::WindowSurface*>(self->field.jgl_surface);
		return jgl ? static_cast<int32_t>(jgl->get_height()) : 0;
	};
	const int32_t lines = 19 * rows;
	const int32_t first = field_height();
	const int32_t most = field_height() + 0x156;
	const int32_t height = lines + first < most ? field_height() + lines : field_height() + 0x156;
	self->create(self->x, self->y, self->width, static_cast<uint32_t>(height), static_cast<civ3::Window*>(screen), 0);
	ListBoxBase* font_list = self->drop()->box()->base();
	DrawingFont* list_font = civ3::ui::font_get(0xe, 0);
	ui::list_part_set_fonts(font_list, list_font, nullptr, nullptr);
	Surface* font_surface = &self->field;
	DrawingFont* main_font = civ3::ui::font_get(0xe, 0);
	font_surface->Surface::set_font(main_font, nullptr, nullptr, nullptr);
	ui::close_open_picker(screen);
	screen->open_picker = self->player;
	static_cast<civ3::Picker*>(self)->open_list();
	static_cast<civ3::Picker*>(self)->reset();
	static_cast<civ3::Picker*>(self)->select(own());
	ui::sound(ui::sound_picker);
}

void civ3::PlayerSetupPicker::choice_changed() {
	PlayerSetupPicker* self = this;
	PlayerSetup* screen(self->screen);
	int32_t& civ = screen->civs[self->player];
	const int32_t chosen = self->chosen;
	if (chosen != civ && chosen != -1) {
		civ = chosen;
		ui::refresh(static_cast<PlayerSetup*>(self->screen));
	}
	ui::sound(ui::sound_choice);
	static_cast<civ3::Picker*>(self)->reset();
}

