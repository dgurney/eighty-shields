// The player setup screen's drawing (civ3/include/civ3/ui/player_setup.h).

#include "civ3/ui/front_end.h"
#include "civ3/engine/state.h"
#include "civ3/game/game.h"
#include "civ3/ui/ui_styles.h"
#include "civ3/engine/text.h"
#include "civ3/engine/drawing.h"
#include "civ3/engine/sprites.h"
#include "civ3/engine/files.h"
#include "civ3/game/labels.h"
#include "civ3/game/map.h"
#include "civ3/source_literals.h"
#include "civ3/ui/source_literals.h"
#include "civ3/exe_names.h"
#include "civ3/text.h"

namespace {
namespace source_literals {

CIV3_STRING(str_percent_s, "%s");
CIV3_STRING(str_question_mark, "\?");

} // namespace source_literals
} // namespace

#include "civ3/crt/format.h"
#include <algorithm>
#include <cstring>

#include "civ3/game/biq/civilization.h"
#include "civ3/game/biq/difficulty.h"
#include "civ3/game/biq/game_rules.h"
#include "civ3/game/biq/leader.h"
#include "civ3/game/scenario.h"
#include "civ3/ui/player_setup.h"
#include "civ3/game/state.h"
#include "civ3/ui/state.h"

namespace civ3::ui {

namespace {

int32_t difficulty_count() { return civ3::the_scenario().difficulty_count; }
int32_t map_civs() { return civ3::the_map().civ_count; }
bool has_human_leader() { return civ3::the_scenario().leader_count > 0 && civ3::the_scenario().first_human_player > -1; }
int32_t players() { return std::min(map_civs(), civ3::the_scenario().civilization_count - 1) - 1; }

bool playable(int32_t civ) {
	return static_cast<uint32_t>(civ3::the_scenario().game_setup.is_playable(civ)) != 0;
}

// A civilization a player may take: the random one or a playable one, and
// in a scenario of a human leader, one of the list of those it allows,
// where the list is made.
bool may_take(PlayerSetup* self, int32_t civ) {
	if (civ != civ3::the_scenario().civilization_count && !playable(civ)) return false;
	return !(has_human_leader() && self->free_civs && !self->free_civs[civ]);
}

biq::Civilization* record(int32_t civ) {
	return &civ3::the_scenario().civilizations[civ];
}

// The colours of a choice's text, chosen and under the mouse, RGB555's; a
// plain one's is black. The original asks jgl's IsRGB565 (slot 0xb4) for
// each, even black, which answers 0 (jgl/include/jgl/surface.h,
// SurfaceFormat).
constexpr uint32_t chosen_colour = 0x800001d7, hovered_colour = 0x80005960, plain_colour = 0x80000000;

void style(PlayerSetup* self, uint32_t colour) {
	self->Surface::set_style0(colour, ~0u, 2, 2);
}

void draw(PlayerSetup* self, Sprite* sprite, int32_t x, int32_t y) {
	sprite->draw(self, static_cast<uint32_t>(x), static_cast<uint32_t>(y), nullptr);
}

void set_font(PlayerSetup* self, DrawingFont* font) {
	self->Surface::set_font(static_cast<civ3::DrawingFont*>(font), nullptr, nullptr, nullptr);
}

// A spot of the hit map, its rectangle filled with its number.
void spot(PlayerSetup* self, int32_t x, int32_t y, int32_t w, int32_t h, int32_t number) {
	self->hit_map.Surface::fill(static_cast<uint32_t>(x), static_cast<uint32_t>(y), static_cast<uint32_t>(w), static_cast<uint32_t>(h), static_cast<uint32_t>(number));
}

// The three states of the round, radio and check box buttons, 0x2c bytes a
// sprite: plain, under the mouse and chosen.
enum State : uint32_t { plain = 0, under_mouse = 1, chosen = 2 };

// A choice's style and button state: chosen, else under the mouse, else
// plain.
State style_choice(PlayerSetup* self, bool is_chosen, bool hovered) {
	if (is_chosen) {
		ui::style(self, chosen_colour);
		return chosen;
	}
	if (hovered) {
		ui::style(self, hovered_colour);
		return under_mouse;
	}
	ui::style(self, plain_colour);
	return plain;
}

// A text of the text font centred on a line of 0x14 from `y`.
int32_t text_y(PlayerSetup* self, int32_t y) {
	return (0x14 - static_cast<DrawingFont*>(self->text_font)->baseline_height) / 2 + y;
}

void format(const char* text) {
	civ3::crt::format(civ3::temp_str().ptr(), ::source_literals::str_percent_s.ptr(), civ3::crt::string_arg(text));
}

void append(const char* text) {
	civ3::temp_str().append(cstr::view(text));
}

} // namespace

} // namespace civ3::ui

// The screen's paint (the vtable's slot 0x58, 0x00582220): its background,
// title and each part below.
void civ3::PlayerSetup::paint() {
	PlayerSetup* self = this;
	ui::draw(self, &self->background, 0, 0);
	if (char* const text = civ3::labels::get(civ3::game_state, 0x87c))
		self->Surface::draw_text_right_with_font(static_cast<civ3::DrawingFont*>(self->title_font), text, 0x12c, 0x20, static_cast<int32_t>(std::strlen(text)));
	self->draw_civilizations();
	self->draw_all_random();
	self->draw_difficulty();
	self->draw_rules();
	self->draw_aggression();
}

void civ3::PlayerSetup::draw_civilizations() {
	PlayerSetup* self = this;
	if (char* const text = civ3::labels::get(civ3::game_state, 0x880))
		self->Surface::draw_text_right_with_font(static_cast<civ3::DrawingFont*>(self->heading_font), text, 0x120, 0x52, static_cast<int32_t>(std::strlen(text)));
	ui::set_font(self, self->text_font);
	const int32_t count = civ3::the_scenario().civilization_count;
	if (self->civilization > count) self->civilization = -1;
	if (self->civilization == -1 || self->civilization == count) ui::draw(self, &self->leader_frame, 0x19e, 0x19);
	// The civilizations a player may take; with fewer than two, the rows are
	// of the whole column and random is left out; with fewer than seven,
	// 0x28 high; else as high as two columns of them share out.
	int32_t takes = 0;
	for (int32_t k = 0; k < count; ++k)
		if (ui::may_take(self, k)) ++takes;
	int32_t row, last;
	if (count <= 0 || takes < 2) {
		row = 0x140;
		last = count - 1;
	} else {
		last = count;
		row = takes < 7 ? 0x28 : 0x140 / (takes / 2);
	}
	// From the first civilization (the barbarians' 0 is none), the random
	// one last, in two columns of 0x88, the first's spot the whole row's
	// where it is random.
	for (int32_t k = 0, n = 0; k <= last; ++k) {
		if (k == 0) k = 1;
		if (!ui::may_take(self, k)) continue;
		const int32_t y = (n >> 1) * row + 0x77;
		const bool second = (n & 1) != 0;
		const int32_t spot_y = y - (row - 0x14) / 2;
		if (k >= count && !second) ui::spot(self, 0x5e, spot_y, 0x111, row, k);
		else ui::spot(self, second ? 0x5e + 0x88 : 0x5e, spot_y, 0x88, row, k);
		int32_t x = 0xe6;
		if (second) {
			x = 0x16f;
		} else if (k == count) {
			const int32_t width = static_cast<int32_t>(self->Surface::text_width(civ3::labels::get(civ3::game_state, 0x884)));
			x = (width + 0x19) / 2 + 0xe6;
		}
		const ui::State state = ui::style_choice(self, self->civilization == k, self->hovered == k);
		ui::draw(self, &round_button_sprites()[static_cast<int32_t>(state)], x - 0x14, y);
		const char* const name = k == count ? civ3::labels::get(civ3::game_state, 0x884) : ui::record(k)->get_name();
		self->Surface::draw_wrapped_right(name, x - 0x19, ui::text_y(self, y), 0x88);
		++n;
	}
	// The custom leader's button and its title line.
	ui::spot(self, 0x1a0, 0x11b, 0xc4, 0x5a, civ3::the_scenario().civilization_count + 1);
	const bool hovered = self->hovered == civ3::the_scenario().civilization_count + 1;
	ui::draw(self, &self->custom_leader_buttons[hovered ? 1 : 0], 0x1a0, 0x11b);
	ui::style(self, ui::plain_colour);
	self->draw_leader_title(count);
}

void civ3::PlayerSetup::draw_leader_title(int32_t limit) {
	PlayerSetup* self = this;
	civ3::temp_str()[0] = 0;
	CustomLeader* custom = &self->custom_leader;
	const int32_t civ = self->civilization;
	const auto own = [](const auto& field) { return field[0] != 0; };
	if (civ > 0 && civ < limit) {
		biq::Civilization* civilization = ui::record(civ);
		const char* const noun = own(custom->noun) ? custom->noun.ptr() : civilization->get_noun();
		const char* const name = own(custom->leader_name) ? custom->leader_name.ptr() : civilization->get_leader_name_text();
		const char* const title =
		    own(custom->leader_title) ? custom->leader_title.ptr() : civilization->get_leader_title_text();
		civ3::crt::format(civ3::temp_str().ptr(), ::civ3::source_literals::str_four_texts.ptr(), civ3::crt::string_arg(title), civ3::crt::string_arg(name), civ3::crt::string_arg(civ3::labels::get(civ3::game_state, 0x398)), civ3::crt::string_arg(noun));
		// Its traits in brackets after it.
		bool any = false;
		for (int32_t k = 0; k < 8; ++k) {
			if ((ui::record(self->civilization)->has_trait(k) & 0xff) == 0) continue;
			if (any) {
				ui::append(::civ3::source_literals::str_comma_space.ptr());
			} else {
				ui::append(::civ3::source_literals::str_space.ptr());
				ui::append(::civ3::source_literals::str_open_paren.ptr());
				any = true;
			}
			civ3::the_scenario().flavors->Flavors::append_trait_name(civ3::game_state, k);
		}
		if (any) ui::append(::civ3::source_literals::str_close_paren.ptr());
	} else {
		const auto or_unknown = [&](const auto& field) { return own(field) ? field.ptr() : ::source_literals::str_question_mark.ptr(); };
		const char* const noun = or_unknown(custom->noun), *name = or_unknown(custom->leader_name),
		               *title = or_unknown(custom->leader_title);
		civ3::crt::format(civ3::temp_str().ptr(), ::civ3::source_literals::str_four_texts.ptr(), civ3::crt::string_arg(title), civ3::crt::string_arg(name), civ3::crt::string_arg(civ3::labels::get(civ3::game_state, 0x398)), civ3::crt::string_arg(noun));
	}
	ui::set_font(self, self->heading_font);
	const int32_t height =
	    static_cast<int32_t>(self->Surface::wrap(civ3::temp_str().ptr(), 0xb4, nullptr, nullptr));
	self->Surface::draw_text_fit(civ3::temp_str().ptr(), 0x1a8, (0x5a - height) / 2 + 0x11e, 0xb4);
}

void civ3::PlayerSetup::draw_aggression() {
	PlayerSetup* self = this;
	const int32_t first = civ3::the_scenario().civilization_count + ui::difficulty_count() + 0x16;
	const int32_t hovered = self->hovered - first;
	ui::set_font(self, self->heading_font);
	if (char* const text = civ3::labels::get(civ3::game_state, 0x4bc))
		self->Surface::draw_text(text, 0x32a, 0x1db, static_cast<int32_t>(std::strlen(text)));
	ui::set_font(self, self->text_font);
	for (int32_t k = 0, y = 0x1fe; k < 5; ++k, y += 0x17) {
		ui::spot(self, 0x316, y, 0x111, 0x17, k + first);
		const ui::State state = ui::style_choice(self, self->aggression == k, hovered == k);
		ui::draw(self, &round_button_sprites()[static_cast<int32_t>(state)], 0x316, y);
		ui::format(civ3::labels::get(civ3::game_state, 0x4c0 + 4 * static_cast<uint32_t>(k)));
		self->Surface::draw_text(civ3::temp_str().ptr(), 0x33e, static_cast<uint32_t>(ui::text_y(self, y)), static_cast<int32_t>(civ3::temp_str().size()));
	}
	ui::style(self, ui::plain_colour);
}

void civ3::PlayerSetup::draw_difficulty() {
	PlayerSetup* self = this;
	if (char* const text = civ3::labels::get(civ3::game_state, 0x888))
		self->Surface::draw_text_right_with_font(static_cast<civ3::DrawingFont*>(self->heading_font), text, 0xbc, 0x286, static_cast<int32_t>(std::strlen(text)));
	const int32_t first = civ3::the_scenario().civilization_count + 2;
	const int32_t width = 0x35a / ui::difficulty_count();
	for (int32_t k = 0; k < ui::difficulty_count(); ++k) {
		// A human leader of a difficulty of its own (not -2, any) leaves only that one.
		if (ui::has_human_leader()) {
			const int32_t own = civ3::the_scenario().leaders[civ3::the_scenario().first_human_player].difficulty;
			if (own != -2 && own != k) continue;
		}
		const ui::State state = ui::style_choice(self, self->difficulty == k, self->hovered == k + first);
		const int32_t x = k * width + 0x54;
		ui::spot(self, x, 0x2b2, width, 0x34, k + first);
		const int32_t centre = x + width / 2;
		char* const name = civ3::the_scenario().difficulties[k].name.ptr();
		if (name)
			self->Surface::draw_text_centered_at(name, static_cast<uint32_t>(centre), 0x2b2, static_cast<int32_t>(std::strlen(name)));
		const int32_t y = static_cast<DrawingFont*>(self->text_font)->baseline_height + 0x2b7;
		// The easiest's and the hardest's labels below their names.
		const auto end_label = [&](uint32_t offset) {
			char* const text = civ3::labels::get(civ3::game_state, offset);
			DrawingFont* font = civ3::ui::font_get(0xc, 0);
			if (text)
				self->Surface::draw_text_centered_at_with_font(font, text, static_cast<uint32_t>(centre), static_cast<uint32_t>(y), static_cast<int32_t>(std::strlen(text)));
		};
		if (k == 0) end_label(0x88c);
		else if (k == ui::difficulty_count() - 1) end_label(0x890);
		ui::draw(self, &radio_button_sprites()[static_cast<int32_t>(state)], centre - 10, y + 0xf);
	}
	ui::style(self, ui::plain_colour);
}

void civ3::PlayerSetup::draw_all_random() {
	PlayerSetup* self = this;
	const int32_t n = ui::players();
	if (n > 0) {
		// Below the last row of the pickers' columns (PlayerSetup::fill_lists').
		const int32_t columns = (n - 1) / 8 + 1, per_column = (n - 1) / columns + 1;
		ui::set_font(self, self->text_font);
		const int32_t dy = ui::text_y(self, 0);
		const int32_t number = ui::difficulty_count() + civ3::the_scenario().civilization_count + 0x15;
		const int32_t y = 0x140 / per_column * per_column + 0x77;
		bool all_random = true;
		int32_t fixed = 0;
		for (int32_t k = 0; k < n; ++k) {
			if (ui::has_human_leader() && (self->fixed_players & civ3::bit(k))) ++fixed;
			else if (self->civs[k] != civ3::the_scenario().civilization_count) all_random = false;
		}
		if (fixed != n) {
			if (char* const text = civ3::labels::get(civ3::game_state, 0x894))
				self->Surface::draw_text_at(static_cast<civ3::DrawingFont*>(self->heading_font), text, 0x2e4, 0x52, static_cast<int32_t>(std::strlen(text)));
			ui::spot(self, 0x295, y, 0x111, 0x14, number);
			const int32_t width = static_cast<int32_t>(self->Surface::text_width(civ3::labels::get(civ3::game_state, 0x8e8)));
			const int32_t x = 0x31d - (width + 0x19) / 2;
			const ui::State state = ui::style_choice(self, all_random, self->hovered == number);
			ui::draw(self, &round_button_sprites()[static_cast<int32_t>(state)], x - 10, y);
			if (char* const text = civ3::labels::get(civ3::game_state, 0x8e8))
				self->Surface::draw_text(text, static_cast<uint32_t>(x + 0x19), static_cast<uint32_t>(y + dy), static_cast<int32_t>(std::strlen(text)));
		}
	}
	ui::style(self, ui::plain_colour);
}

void civ3::PlayerSetup::draw_rules() {
	PlayerSetup* self = this;
	constexpr int32_t all = 0x12;
	if (char* const text = civ3::labels::get(civ3::game_state, 0x898))
		self->Surface::draw_text_at(static_cast<civ3::DrawingFont*>(self->heading_font), text, 0x64, 0x1db, static_cast<int32_t>(std::strlen(text)));
	const int32_t first = civ3::the_scenario().civilization_count + ui::difficulty_count() + 2;
	biq::GameSetup* setup = &civ3::the_scenario().game_setup;
	const auto rule = [&](int32_t k) { return static_cast<uint32_t>(::civ3::source_literals::player_setup_rule_bits.get()[k]); };
	// Two columns of nine, then all of them across both, above them.
	for (int32_t k = 0; k <= all; ++k) {
		int32_t x = 0x4b, row;
		if (k == all) {
			const int32_t width = static_cast<int32_t>(self->Surface::text_width(civ3::labels::get(civ3::game_state, 0x8e4)));
			x = 0x16b - (width + 0x19) / 2;
			row = 9;
		} else {
			if (k >= 9) x = 0x16b;
			row = k % 9;
		}
		int32_t y = row * 13 + 0x1fe;
		// The rules a scenario's own rules (their bits 0x6ffe0) and own
		// victory conditions (0x1001f) leave to the player; all of them only
		// with the default rules.
		bool enabled;
		if (k == all) enabled = setup->use_default_rules != 0;
		else
			enabled = ((setup->default_victory_conditions && (rule(k) & 0x1001f)) ||
			           (setup->use_default_rules && (rule(k) & 0x6ffe0))) &&
			          rule(k) != 0x20000;
		if (enabled) {
			if (k == all) {
				y = 0x1d9;
				ui::spot(self, x, 0x1d9, 0x240, 0xd, first + 0x12);
			} else {
				ui::spot(self, x, y, 0x120, 0xd, k + first);
			}
		}
		const bool checked = (self->rules & rule(k)) || (k == all && self->rules == ui::player_setup_all_rules());
		const bool hovered = !checked && self->hovered - first == k && enabled;
		const ui::State state = ui::style_choice(self, checked, hovered);
		if (enabled) {
			if (k == all) ui::draw(self, &round_button_sprites()[static_cast<int32_t>(state)], x, y);
			else ui::draw(self, &check_box_sprites()[static_cast<int32_t>(state)], x, y + 1);
		} else if (k == all) {
			continue;
		}
		civ3::temp_str()[0] = 0;
		if (k == all) ui::append(civ3::labels::get(civ3::game_state, 0x8e4));
		else ui::format(civ3::labels::get(civ3::game_state, 0x89c + 4 * static_cast<uint32_t>(k)));
		self->Surface::draw_text(civ3::temp_str().ptr(), static_cast<uint32_t>(x + 0x19), static_cast<uint32_t>(ui::text_y(self, y)), static_cast<int32_t>(civ3::temp_str().size()));
	}
	ui::style(self, ui::plain_colour);
}

namespace civ3::ui {

uint32_t player_setup_all_rules() { return 0x481df; }

} // namespace civ3::ui

