// The player setup screen's drawing (civ3/include/civ3/ui/player_setup.h).

#include "civ3/ui/front_end.h"
#include "civ3/engine/state.h"
#include "civ3/game/game.h"
#include "civ3/ui/ui_styles.h"
#include "civ3/engine/text.h"
#include "civ3/guest/bytes.h"
#include "civ3/engine/drawing.h"
#include "civ3/engine/sprites.h"
#include "civ3/engine/files.h"
#include "civ3/game/labels.h"
#include "civ3/game/map.h"
#include "civ3/source_literals.h"
#include "civ3/ui/source_literals.h"
#include "civ3/guest/override.h"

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

int32_t difficulty_count() { return civ3::the_scenario().difficulty_count(); }
int32_t map_civs() { return civ3::the_map().civ_count(); }
bool has_human_leader() { return civ3::the_scenario().leader_count().get() > 0 && civ3::the_scenario().first_human_player().get() > -1; }
int32_t players() { return std::min(map_civs(), civ3::the_scenario().civilization_count().get() - 1) - 1; }

bool playable(int32_t civ) {
	return static_cast<uint32_t>(civ3::biq::game_setup::is_playable(civ3::the_scenario().game_setup(), civ)) != 0;
}

// A civilization a player may take: the random one or a playable one, and
// in a scenario of a human leader, one of the list of those it allows,
// where the list is made.
bool may_take(PlayerSetup self, int32_t civ) {
	if (civ != civ3::the_scenario().civilization_count().get() && !playable(civ)) return false;
	return !(has_human_leader() && self.free_civs().get() && !self.free_civs()[civ].get());
}

biq::Civilization record(int32_t civ) {
	return civ3::the_scenario().civilizations()[civ];
}

// The colours of a choice's text, chosen and under the mouse, RGB555's; a
// plain one's is black. The original asks jgl's IsRGB565 (slot 0xb4) for
// each, even black, which answers 0 (jgl/include/jgl/surface.h,
// SurfaceFormat).
constexpr uint32_t chosen_colour = 0x800001d7, hovered_colour = 0x80005960, plain_colour = 0x80000000;

void style(PlayerSetup self, uint32_t colour) {
	civ3::engine::surface_set_style0(self.form().surface(), colour, ~0u, 2, 2);
}

void draw(PlayerSetup self, Sprite sprite, int32_t x, int32_t y) {
	civ3::engine::sprite_draw(sprite, self.form().surface(), static_cast<uint32_t>(x), static_cast<uint32_t>(y), civ3::Palette::none());
}

void set_font(PlayerSetup self, gaddr<DrawingFont> font) {
	civ3::engine::surface_set_font(self.form().surface(), civ3::DrawingFont(font), civ3::DrawingFont::none(), civ3::DrawingFont::none(), civ3::DrawingFont::none());
}

// A spot of the hit map, its rectangle filled with its number.
void spot(PlayerSetup self, int32_t x, int32_t y, int32_t w, int32_t h, int32_t number) {
	civ3::engine::surface_fill(self.hit_map(), static_cast<uint32_t>(x), static_cast<uint32_t>(y), static_cast<uint32_t>(w), static_cast<uint32_t>(h), static_cast<uint32_t>(number));
}

// The three states of the round, radio and check box buttons, 0x2c bytes a
// sprite: plain, under the mouse and chosen.
enum State : uint32_t { plain = 0, under_mouse = 1, chosen = 2 };

// A choice's style and button state: chosen, else under the mouse, else
// plain.
State style_choice(PlayerSetup self, bool is_chosen, bool hovered) {
	if (is_chosen) {
		style(self, chosen_colour);
		return chosen;
	}
	if (hovered) {
		style(self, hovered_colour);
		return under_mouse;
	}
	style(self, plain_colour);
	return plain;
}

// A text of the text font centred on a line of 0x14 from `y`.
int32_t text_y(PlayerSetup self, int32_t y) {
	return (0x14 - DrawingFont(self.text_font().get()).baseline_height()) / 2 + y;
}

void format(gaddr<const char> text) {
	civ3::crt::format(civ3::temp_str().ptr(), ::source_literals::str_percent_s.ptr(), civ3::crt::string_arg(text));
}

void append(gaddr<const char> text) {
	::civ3::Bytes(civ3::temp_str().ptr() + static_cast<int32_t>(civ3::Bytes(civ3::temp_str().ptr()).length())).strcpy(::civ3::Bytes(text));
}

} // namespace

void player_setup_draw(PlayerSetup self) {
	draw(self, self.background(), 0, 0);
	if (const gaddr<char> text = civ3::labels::get(0x87c))
		civ3::engine::surface_draw_text_right_with_font(self.form().surface(), civ3::DrawingFont(self.title_font().get()), text, 0x12c, 0x20, static_cast<int32_t>(civ3::Bytes(text).length()));
	player_setup_draw_civilizations(self);
	player_setup_draw_all_random(self);
	player_setup_draw_difficulty(self);
	player_setup_draw_rules(self);
	player_setup_draw_aggression(self);
}

void player_setup_draw_civilizations(PlayerSetup self) {
	if (const gaddr<char> text = civ3::labels::get(0x880))
		civ3::engine::surface_draw_text_right_with_font(self.form().surface(), civ3::DrawingFont(self.heading_font().get()), text, 0x120, 0x52, static_cast<int32_t>(civ3::Bytes(text).length()));
	set_font(self, self.text_font().get());
	const int32_t count = civ3::the_scenario().civilization_count().get();
	if (self.civilization() > count) self.civilization() = -1;
	if (self.civilization() == -1 || self.civilization() == count) draw(self, self.leader_frame(), 0x19e, 0x19);
	// The civilizations a player may take; with fewer than two, the rows are
	// of the whole column and random is left out; with fewer than seven,
	// 0x28 high; else as high as two columns of them share out.
	int32_t takes = 0;
	for (int32_t k = 0; k < count; ++k)
		if (may_take(self, k)) ++takes;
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
		if (!may_take(self, k)) continue;
		const int32_t y = (n >> 1) * row + 0x77;
		const bool second = (n & 1) != 0;
		const int32_t spot_y = y - (row - 0x14) / 2;
		if (k >= count && !second) spot(self, 0x5e, spot_y, 0x111, row, k);
		else spot(self, second ? 0x5e + 0x88 : 0x5e, spot_y, 0x88, row, k);
		int32_t x = 0xe6;
		if (second) {
			x = 0x16f;
		} else if (k == count) {
			const int32_t width = static_cast<int32_t>(civ3::engine::surface_text_width(self.form().surface(), civ3::labels::get(0x884)));
			x = (width + 0x19) / 2 + 0xe6;
		}
		const State state = style_choice(self, self.civilization() == k, self.hovered() == k);
		draw(self, round_button_sprites()[static_cast<uint32_t>(state)], x - 0x14, y);
		const gaddr<const char> name = k == count ? civ3::labels::get(0x884) : record(k).get_name();
		civ3::engine::surface_draw_wrapped_right(self.form().surface(), name, x - 0x19, text_y(self, y), 0x88);
		++n;
	}
	// The custom leader's button and its title line.
	spot(self, 0x1a0, 0x11b, 0xc4, 0x5a, civ3::the_scenario().civilization_count().get() + 1);
	const bool hovered = self.hovered() == civ3::the_scenario().civilization_count().get() + 1;
	draw(self, self.custom_leader_buttons()[hovered ? 1 : 0], 0x1a0, 0x11b);
	style(self, plain_colour);
	player_setup_draw_leader_title(self, count);
}

void player_setup_draw_leader_title(PlayerSetup self, int32_t limit) {
	civ3::temp_str().bytes()[0] = 0;
	const CustomLeader custom = self.custom_leader();
	const int32_t civ = self.civilization();
	const auto own = [](const auto& field) { return field.bytes()[0].get() != 0; };
	if (civ > 0 && civ < limit) {
		const biq::Civilization civilization = record(civ);
		const gaddr<const char> noun = own(custom.noun()) ? custom.noun().ptr() : civilization.get_noun();
		const gaddr<const char> name = own(custom.leader_name()) ? custom.leader_name().ptr() : civilization.get_leader_name_text();
		const gaddr<const char> title =
		    own(custom.leader_title()) ? custom.leader_title().ptr() : civilization.get_leader_title_text();
		civ3::crt::format(civ3::temp_str().ptr(), ::civ3::source_literals::str_four_texts.ptr(), civ3::crt::string_arg(title), civ3::crt::string_arg(name), civ3::crt::string_arg(civ3::labels::get(0x398)), civ3::crt::string_arg(noun));
		// Its traits in brackets after it.
		bool any = false;
		for (int32_t k = 0; k < 8; ++k) {
			if ((record(self.civilization()).has_trait(k) & 0xff) == 0) continue;
			if (any) {
				append(::civ3::source_literals::str_comma_space.ptr());
			} else {
				append(::civ3::source_literals::str_space.ptr());
				append(::civ3::source_literals::str_open_paren.ptr());
				any = true;
			}
			civ3::game::append_trait_name(*civ3::the_scenario().flavors(), k);
		}
		if (any) append(::civ3::source_literals::str_close_paren.ptr());
	} else {
		const auto or_unknown = [&](const auto& field) { return own(field) ? field.ptr() : ::source_literals::str_question_mark.ptr(); };
		const gaddr<const char> noun = or_unknown(custom.noun()), name = or_unknown(custom.leader_name()),
		               title = or_unknown(custom.leader_title());
		civ3::crt::format(civ3::temp_str().ptr(), ::civ3::source_literals::str_four_texts.ptr(), civ3::crt::string_arg(title), civ3::crt::string_arg(name), civ3::crt::string_arg(civ3::labels::get(0x398)), civ3::crt::string_arg(noun));
	}
	set_font(self, self.heading_font().get());
	const int32_t height =
	    static_cast<int32_t>(civ3::engine::surface_wrap(self.form().surface(), civ3::temp_str().ptr(), 0xb4, nullptr, nullptr));
	civ3::engine::surface_draw_text_fit(self.form().surface(), civ3::temp_str().ptr(), 0x1a8, (0x5a - height) / 2 + 0x11e, 0xb4);
}

void player_setup_draw_aggression(PlayerSetup self) {
	const int32_t first = civ3::the_scenario().civilization_count().get() + difficulty_count() + 0x16;
	const int32_t hovered = self.hovered() - first;
	set_font(self, self.heading_font().get());
	if (const gaddr<char> text = civ3::labels::get(0x4bc))
		civ3::engine::surface_draw_text(self.form().surface(), text, 0x32a, 0x1db, static_cast<int32_t>(civ3::Bytes(text).length()));
	set_font(self, self.text_font().get());
	for (int32_t k = 0, y = 0x1fe; k < 5; ++k, y += 0x17) {
		spot(self, 0x316, y, 0x111, 0x17, k + first);
		const State state = style_choice(self, self.aggression() == k, hovered == k);
		draw(self, round_button_sprites()[static_cast<uint32_t>(state)], 0x316, y);
		format(civ3::labels::get(0x4c0 + 4 * static_cast<uint32_t>(k)));
		civ3::engine::surface_draw_text(self.form().surface(), civ3::temp_str().ptr(), 0x33e, static_cast<uint32_t>(text_y(self, y)), static_cast<int32_t>(civ3::Bytes(civ3::temp_str().ptr()).length()));
	}
	style(self, plain_colour);
}

void player_setup_draw_difficulty(PlayerSetup self) {
	if (const gaddr<char> text = civ3::labels::get(0x888))
		civ3::engine::surface_draw_text_right_with_font(self.form().surface(), civ3::DrawingFont(self.heading_font().get()), text, 0xbc, 0x286, static_cast<int32_t>(civ3::Bytes(text).length()));
	const int32_t first = civ3::the_scenario().civilization_count().get() + 2;
	const int32_t width = 0x35a / difficulty_count();
	for (int32_t k = 0; k < difficulty_count(); ++k) {
		// A human leader of a difficulty of its own (not -2, any) leaves only that one.
		if (has_human_leader()) {
			const int32_t own = civ3::the_scenario().leaders()[civ3::the_scenario().first_human_player().get()].difficulty();
			if (own != -2 && own != k) continue;
		}
		const State state = style_choice(self, self.difficulty() == k, self.hovered() == k + first);
		const int32_t x = k * width + 0x54;
		spot(self, x, 0x2b2, width, 0x34, k + first);
		const int32_t centre = x + width / 2;
		const gaddr<char> name = civ3::the_scenario().difficulties()[k].name().ptr();
		if (name)
			civ3::engine::surface_draw_text_centered_at(self.form().surface(), name, static_cast<uint32_t>(centre), 0x2b2, static_cast<int32_t>(civ3::Bytes(name).length()));
		const int32_t y = DrawingFont(self.text_font().get()).baseline_height() + 0x2b7;
		// The easiest's and the hardest's labels below their names.
		const auto end_label = [&](uint32_t offset) {
			const gaddr<char> text = civ3::labels::get(offset);
			const DrawingFont font = civ3::ui::font_get(0xc, 0);
			if (text)
				civ3::engine::surface_draw_text_centered_at_with_font(self.form().surface(), font, text, static_cast<uint32_t>(centre), static_cast<uint32_t>(y), static_cast<int32_t>(civ3::Bytes(text).length()));
		};
		if (k == 0) end_label(0x88c);
		else if (k == difficulty_count() - 1) end_label(0x890);
		draw(self, radio_button_sprites()[static_cast<uint32_t>(state)], centre - 10, y + 0xf);
	}
	style(self, plain_colour);
}

void player_setup_draw_all_random(PlayerSetup self) {
	const int32_t n = players();
	if (n > 0) {
		// Below the last row of the pickers' columns (player_setup_fill_lists').
		const int32_t columns = (n - 1) / 8 + 1, per_column = (n - 1) / columns + 1;
		set_font(self, self.text_font().get());
		const int32_t dy = text_y(self, 0);
		const int32_t number = difficulty_count() + civ3::the_scenario().civilization_count().get() + 0x15;
		const int32_t y = 0x140 / per_column * per_column + 0x77;
		bool all_random = true;
		int32_t fixed = 0;
		for (int32_t k = 0; k < n; ++k) {
			if (has_human_leader() && (self.fixed_players() & civ3::bit(k))) ++fixed;
			else if (self.civs()[k] != civ3::the_scenario().civilization_count().get()) all_random = false;
		}
		if (fixed != n) {
			if (const gaddr<char> text = civ3::labels::get(0x894))
				civ3::engine::surface_draw_text_at(self.form().surface(), civ3::DrawingFont(self.heading_font().get()), text, 0x2e4, 0x52, static_cast<int32_t>(civ3::Bytes(text).length()));
			spot(self, 0x295, y, 0x111, 0x14, number);
			const int32_t width = static_cast<int32_t>(civ3::engine::surface_text_width(self.form().surface(), civ3::labels::get(0x8e8)));
			const int32_t x = 0x31d - (width + 0x19) / 2;
			const State state = style_choice(self, all_random, self.hovered() == number);
			draw(self, round_button_sprites()[static_cast<uint32_t>(state)], x - 10, y);
			if (const gaddr<char> text = civ3::labels::get(0x8e8))
				civ3::engine::surface_draw_text(self.form().surface(), text, static_cast<uint32_t>(x + 0x19), static_cast<uint32_t>(y + dy), static_cast<int32_t>(civ3::Bytes(text).length()));
		}
	}
	style(self, plain_colour);
}

void player_setup_draw_rules(PlayerSetup self) {
	constexpr int32_t all = 0x12;
	if (const gaddr<char> text = civ3::labels::get(0x898))
		civ3::engine::surface_draw_text_at(self.form().surface(), civ3::DrawingFont(self.heading_font().get()), text, 0x64, 0x1db, static_cast<int32_t>(civ3::Bytes(text).length()));
	const int32_t first = civ3::the_scenario().civilization_count().get() + difficulty_count() + 2;
	const biq::GameSetup setup = civ3::the_scenario().game_setup();
	const auto rule = [&](int32_t k) { return static_cast<uint32_t>(::civ3::source_literals::player_setup_rule_bits.get()[k]); };
	// Two columns of nine, then all of them across both, above them.
	for (int32_t k = 0; k <= all; ++k) {
		int32_t x = 0x4b, row;
		if (k == all) {
			const int32_t width = static_cast<int32_t>(civ3::engine::surface_text_width(self.form().surface(), civ3::labels::get(0x8e4)));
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
		if (k == all) enabled = setup.use_default_rules() != 0;
		else
			enabled = ((setup.default_victory_conditions() && (rule(k) & 0x1001f)) ||
			           (setup.use_default_rules() && (rule(k) & 0x6ffe0))) &&
			          rule(k) != 0x20000;
		if (enabled) {
			if (k == all) {
				y = 0x1d9;
				spot(self, x, 0x1d9, 0x240, 0xd, first + 0x12);
			} else {
				spot(self, x, y, 0x120, 0xd, k + first);
			}
		}
		const bool checked = (self.rules() & rule(k)) || (k == all && self.rules() == player_setup_all_rules());
		const bool hovered = !checked && self.hovered() - first == k && enabled;
		const State state = style_choice(self, checked, hovered);
		if (enabled) {
			if (k == all) draw(self, round_button_sprites()[static_cast<uint32_t>(state)], x, y);
			else draw(self, check_box_sprites()[static_cast<uint32_t>(state)], x, y + 1);
		} else if (k == all) {
			continue;
		}
		civ3::temp_str().bytes()[0] = 0;
		if (k == all) append(civ3::labels::get(0x8e4));
		else format(civ3::labels::get(0x89c + 4 * static_cast<uint32_t>(k)));
		civ3::engine::surface_draw_text(self.form().surface(), civ3::temp_str().ptr(), static_cast<uint32_t>(x + 0x19), static_cast<uint32_t>(text_y(self, y)), static_cast<int32_t>(civ3::Bytes(civ3::temp_str().ptr()).length()));
	}
	style(self, plain_colour);
}

uint32_t player_setup_all_rules() { return 0x481df; }

} // namespace civ3::ui

