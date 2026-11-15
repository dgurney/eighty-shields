// The player setup screen's drawing (civ3/include/civ3/ui/player_setup.h).

#include "civ3/crt/format.h"
#include <algorithm>
#include <cstring>

#include "civ3/game/biq/civilization.h"
#include "civ3/game/biq/difficulty.h"
#include "civ3/game/biq/game_rules.h"
#include "civ3/game/biq/leader.h"
#include "civ3/game/scenario.h"
#include "civ3/override.h"
#include "civ3/ui/player_setup.h"

CIV3_HAND_WRITTEN(font_get);
CIV3_HAND_WRITTEN(sprite_draw);
CIV3_HAND_WRITTEN(surface_draw_text);
CIV3_HAND_WRITTEN(surface_draw_text_at);
CIV3_HAND_WRITTEN(surface_draw_text_centered_at);
CIV3_HAND_WRITTEN(surface_draw_text_centered_at_with_font);
CIV3_HAND_WRITTEN(surface_draw_text_fit);
CIV3_HAND_WRITTEN(surface_draw_text_right_with_font);
CIV3_HAND_WRITTEN(surface_draw_wrapped_right);
CIV3_HAND_WRITTEN(surface_fill);
CIV3_HAND_WRITTEN(surface_set_font);
CIV3_HAND_WRITTEN(surface_set_style0);
CIV3_HAND_WRITTEN(surface_text_width);
CIV3_HAND_WRITTEN(surface_wrap);
CIV3_HAND_WRITTEN(text_buffer_check_ptr);
CIV3_HAND_WRITTEN(game_setup_is_playable);
CIV3_HAND_WRITTEN(append_trait_name);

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

bool playable(rc::Cpu& c, int32_t civ) {
	return call_method(c, civ3_game_setup_is_playable, globals::game_setup, {u32(civ)}) != 0;
}

// A civilization a player may take: the random one or a playable one, and
// in a scenario of a human leader, one of the list of those it allows,
// where the list is made.
bool may_take(rc::Cpu& c, PlayerSetup self, int32_t civ) {
	if (civ != civ_count(c) && !playable(c, civ)) return false;
	return !(has_human_leader(c) && self.free_civs().get() && !rc::rd8(c.mem, self.free_civs().get() + u32(civ)));
}

uint32_t record(const rc::Cpu& c, int32_t civ) {
	return rc::rd32(c.mem, globals::scenario_civilizations) + sizeof(biq::CivilizationLayout) * u32(civ);
}

uint32_t surface_of(PlayerSetup self) { return self.addr + Form::surface_at; }

uint32_t label(rc::Cpu& c, uint32_t offset) {
	return call_method(c, civ3_text_buffer_check_ptr, globals::text_buffer,
	                   {rc::rd32(c.mem, rc::rd32(c.mem, globals::text_labels) + offset)});
}

uint32_t length(rc::Cpu& c, uint32_t text) { return u32(static_cast<int32_t>(std::strlen(ptr(c, text)))); }

bool rgb565(rc::Cpu& c) { return call_virtual(c, rc::rd32(c.mem, globals::jgl), jgl_object::is_rgb565) == 1; }

// The colours of a choice's text, chosen and under the mouse, by the
// screen's pixel format (asked each time); a plain one's is black, the
// format asked all the same.
uint32_t chosen_colour(rc::Cpu& c) { return rgb565(c) ? 0x80000397 : 0x800001d7; }
uint32_t hovered_colour(rc::Cpu& c) { return rgb565(c) ? 0x8000b2e0 : 0x80005960; }
uint32_t plain_colour(rc::Cpu& c) {
	rgb565(c);
	return 0x80000000;
}

void style(rc::Cpu& c, PlayerSetup self, uint32_t colour) {
	call_method(c, civ3_surface_set_style0, surface_of(self), {colour, ~0u, 2, 2});
}

void draw(rc::Cpu& c, PlayerSetup self, uint32_t sprite, int32_t x, int32_t y) {
	call_method(c, civ3_sprite_draw, sprite, {surface_of(self), u32(x), u32(y), 0});
}

void set_font(rc::Cpu& c, PlayerSetup self, uint32_t font) {
	call_method(c, civ3_surface_set_font, surface_of(self), {font, 0, 0, 0});
}

// A spot of the hit map, its rectangle filled with its number.
void spot(rc::Cpu& c, PlayerSetup self, int32_t x, int32_t y, int32_t w, int32_t h, int32_t number) {
	call_method(c, civ3_surface_fill, self.hit_map().addr, {u32(x), u32(y), u32(w), u32(h), u32(number)});
}

// The three states of the round, radio and check box buttons, 0x2c bytes a
// sprite: plain, under the mouse and chosen.
enum State : uint32_t { plain = 0, under_mouse = 1, chosen = 2 };
uint32_t sprite_of(uint32_t sprites, State state) { return sprites + Sprite::size * state; }

// A choice's style and button state: chosen, else under the mouse, else
// plain.
State style_choice(rc::Cpu& c, PlayerSetup self, bool is_chosen, bool hovered) {
	if (is_chosen) {
		style(c, self, chosen_colour(c));
		return chosen;
	}
	if (hovered) {
		style(c, self, hovered_colour(c));
		return under_mouse;
	}
	style(c, self, plain_colour(c));
	return plain;
}

// A text of the text font centred on a line of 0x14 from `y`.
int32_t text_y(rc::Cpu& c, PlayerSetup self, int32_t y) {
	return (0x14 - DrawingFont(c, self.text_font().get()).baseline_height()) / 2 + y;
}

void format(rc::Cpu& c, uint32_t text) {
	civ3::crt::format(c, globals::temp_str, globals::str_percent_s,
		civ3::crt::string_arg(c, text));
}

void append(rc::Cpu& c, uint32_t text) { copy_str(c, globals::temp_str + length(c, globals::temp_str), text); }

} // namespace

void player_setup_draw(rc::Cpu& c, PlayerSetup self) {
	draw(c, self, self.background().addr, 0, 0);
	if (const uint32_t text = label(c, 0x87c))
		call_method(c, civ3_surface_draw_text_right_with_font, surface_of(self),
		            {self.title_font().get(), text, 0x12c, 0x20, length(c, text)});
	direct<player_setup_draw_civilizations>(c, self);
	direct<player_setup_draw_all_random>(c, self);
	direct<player_setup_draw_difficulty>(c, self);
	direct<player_setup_draw_rules>(c, self);
	direct<player_setup_draw_aggression>(c, self);
}

void player_setup_draw_civilizations(rc::Cpu& c, PlayerSetup self) {
	if (const uint32_t text = label(c, 0x880))
		call_method(c, civ3_surface_draw_text_right_with_font, surface_of(self),
		            {self.heading_font().get(), text, 0x120, 0x52, length(c, text)});
	set_font(c, self, self.text_font().get());
	const int32_t count = civ_count(c);
	if (self.civilization() > count) self.civilization() = -1;
	if (self.civilization() == -1 || self.civilization() == count) draw(c, self, self.leader_frame().addr, 0x19e, 0x19);
	// The civilizations a player may take; with fewer than two, the rows are
	// of the whole column and random is left out; with fewer than seven,
	// 0x28 high; else as high as two columns of them share out.
	int32_t takes = 0;
	for (int32_t k = 0; k < count; ++k)
		if (may_take(c, self, k)) ++takes;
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
		if (!may_take(c, self, k)) continue;
		const int32_t y = (n >> 1) * row + 0x77;
		const bool second = (n & 1) != 0;
		const int32_t spot_y = y - (row - 0x14) / 2;
		if (k >= count && !second) spot(c, self, 0x5e, spot_y, 0x111, row, k);
		else spot(c, self, second ? 0x5e + 0x88 : 0x5e, spot_y, 0x88, row, k);
		int32_t x = 0xe6;
		if (second) {
			x = 0x16f;
		} else if (k == count) {
			const int32_t width = static_cast<int32_t>(call_method(c, civ3_surface_text_width, surface_of(self), {label(c, 0x884)}));
			x = (width + 0x19) / 2 + 0xe6;
		}
		const State state = style_choice(c, self, self.civilization() == k, self.hovered() == k);
		draw(c, self, sprite_of(globals::round_button_sprites, state), x - 0x14, y);
		const uint32_t name = k == count ? label(c, 0x884) : call_virtual(c, record(c, k), biq::Civilization::get_name);
		call_method(c, civ3_surface_draw_wrapped_right, surface_of(self), {name, u32(x - 0x19), u32(text_y(c, self, y)), 0x88});
		++n;
	}
	// The custom leader's button and its title line.
	spot(c, self, 0x1a0, 0x11b, 0xc4, 0x5a, civ_count(c) + 1);
	const bool hovered = self.hovered() == civ_count(c) + 1;
	draw(c, self, self.custom_leader_buttons()[hovered ? 1 : 0].addr, 0x1a0, 0x11b);
	style(c, self, plain_colour(c));
	direct<player_setup_draw_leader_title>(c, self, count);
}

void player_setup_draw_leader_title(rc::Cpu& c, PlayerSetup self, int32_t limit) {
	rc::wr8(c.mem, globals::temp_str, 0);
	const CustomLeader custom = self.custom_leader();
	const int32_t civ = self.civilization();
	const auto own = [&](const auto& field) { return ptr(c, field.addr)[0] != 0; };
	if (civ > 0 && civ < limit) {
		const auto of_civ = [&](uint32_t slot) { return call_virtual(c, record(c, self.civilization()), slot); };
		const uint32_t noun = own(custom.noun()) ? custom.noun().addr : of_civ(biq::Civilization::get_noun);
		const uint32_t name = own(custom.leader_name()) ? custom.leader_name().addr : of_civ(biq::Civilization::get_leader_name);
		const uint32_t title =
		    own(custom.leader_title()) ? custom.leader_title().addr : of_civ(biq::Civilization::get_leader_title);
		civ3::crt::format(c, globals::temp_str, globals::str_four_texts,
			civ3::crt::string_arg(c, title),
			civ3::crt::string_arg(c, name),
			civ3::crt::string_arg(c, label(c, 0x398)),
			civ3::crt::string_arg(c, noun));
		// Its traits in brackets after it.
		bool any = false;
		for (int32_t k = 0; k < 8; ++k) {
			if ((call_virtual(c, record(c, self.civilization()), biq::Civilization::has_trait, {u32(k)}) & 0xff) == 0) continue;
			if (any) {
				append(c, globals::str_comma_space);
			} else {
				append(c, globals::str_space);
				append(c, globals::str_open_paren);
				any = true;
			}
			call_method(c, civ3_append_trait_name, the_scenario(c).flavors().get(), {u32(k)});
		}
		if (any) append(c, globals::str_close_paren);
	} else {
		const auto or_unknown = [&](const auto& field) { return own(field) ? field.addr : globals::str_question_mark; };
		const uint32_t noun = or_unknown(custom.noun()), name = or_unknown(custom.leader_name()),
		               title = or_unknown(custom.leader_title());
		civ3::crt::format(c, globals::temp_str, globals::str_four_texts,
			civ3::crt::string_arg(c, title),
			civ3::crt::string_arg(c, name),
			civ3::crt::string_arg(c, label(c, 0x398)),
			civ3::crt::string_arg(c, noun));
	}
	set_font(c, self, self.heading_font().get());
	const int32_t height =
	    static_cast<int32_t>(call_method(c, civ3_surface_wrap, surface_of(self), {globals::temp_str, 0xb4, 0, 0}));
	call_method(c, civ3_surface_draw_text_fit, surface_of(self),
	            {globals::temp_str, 0x1a8, u32((0x5a - height) / 2 + 0x11e), 0xb4});
}

void player_setup_draw_aggression(rc::Cpu& c, PlayerSetup self) {
	const int32_t first = civ_count(c) + difficulty_count(c) + 0x16;
	const int32_t hovered = self.hovered() - first;
	set_font(c, self, self.heading_font().get());
	if (const uint32_t text = label(c, 0x4bc))
		call_method(c, civ3_surface_draw_text, surface_of(self), {text, 0x32a, 0x1db, length(c, text)});
	set_font(c, self, self.text_font().get());
	for (int32_t k = 0, y = 0x1fe; k < 5; ++k, y += 0x17) {
		spot(c, self, 0x316, y, 0x111, 0x17, k + first);
		const State state = style_choice(c, self, self.aggression() == k, hovered == k);
		draw(c, self, sprite_of(globals::round_button_sprites, state), 0x316, y);
		format(c, label(c, 0x4c0 + 4 * u32(k)));
		call_method(c, civ3_surface_draw_text, surface_of(self),
		            {globals::temp_str, 0x33e, u32(text_y(c, self, y)), length(c, globals::temp_str)});
	}
	style(c, self, plain_colour(c));
}

void player_setup_draw_difficulty(rc::Cpu& c, PlayerSetup self) {
	if (const uint32_t text = label(c, 0x888))
		call_method(c, civ3_surface_draw_text_right_with_font, surface_of(self),
		            {self.heading_font().get(), text, 0xbc, 0x286, length(c, text)});
	const int32_t first = civ_count(c) + 2;
	const int32_t width = 0x35a / difficulty_count(c);
	for (int32_t k = 0; k < difficulty_count(c); ++k) {
		// A human leader of a difficulty of its own (not -2, any) leaves only that one.
		if (has_human_leader(c)) {
			const int32_t own = biq::Leader(c, rc::rd32(c.mem, globals::scenario_leaders) +
			                                           sizeof(biq::LeaderLayout) * u32(human_leader(c)))
			                        .difficulty();
			if (own != -2 && own != k) continue;
		}
		const State state = style_choice(c, self, self.difficulty() == k, self.hovered() == k + first);
		const int32_t x = k * width + 0x54;
		spot(c, self, x, 0x2b2, width, 0x34, k + first);
		const int32_t centre = x + width / 2;
		const uint32_t name = rc::rd32(c.mem, globals::scenario_difficulties) + sizeof(biq::DifficultyLayout) * u32(k) +
		                      offsetof(biq::DifficultyLayout, name);
		if (name)
			call_method(c, civ3_surface_draw_text_centered_at, surface_of(self), {name, u32(centre), 0x2b2, length(c, name)});
		const int32_t y = DrawingFont(c, self.text_font().get()).baseline_height() + 0x2b7;
		// The easiest's and the hardest's labels below their names.
		const auto end_label = [&](uint32_t offset) {
			const uint32_t text = label(c, offset);
			const uint32_t font = call(c, civ3_font_get, {0xc, 0, 0});
			if (text)
				call_method(c, civ3_surface_draw_text_centered_at_with_font, surface_of(self),
				            {font, text, u32(centre), u32(y), length(c, text)});
		};
		if (k == 0) end_label(0x88c);
		else if (k == difficulty_count(c) - 1) end_label(0x890);
		draw(c, self, sprite_of(globals::radio_button_sprites, state), centre - 10, y + 0xf);
	}
	style(c, self, plain_colour(c));
}

void player_setup_draw_all_random(rc::Cpu& c, PlayerSetup self) {
	const int32_t n = players(c);
	if (n > 0) {
		// Below the last row of the pickers' columns (player_setup_fill_lists').
		const int32_t columns = (n - 1) / 8 + 1, per_column = (n - 1) / columns + 1;
		set_font(c, self, self.text_font().get());
		const int32_t dy = text_y(c, self, 0);
		const int32_t number = difficulty_count(c) + civ_count(c) + 0x15;
		const int32_t y = 0x140 / per_column * per_column + 0x77;
		bool all_random = true;
		int32_t fixed = 0;
		for (int32_t k = 0; k < n; ++k) {
			if (has_human_leader(c) && (self.fixed_players() & bit(k))) ++fixed;
			else if (self.civs()[u32(k)] != civ_count(c)) all_random = false;
		}
		if (fixed != n) {
			if (const uint32_t text = label(c, 0x894))
				call_method(c, civ3_surface_draw_text_at, surface_of(self),
				            {self.heading_font().get(), text, 0x2e4, 0x52, length(c, text)});
			spot(c, self, 0x295, y, 0x111, 0x14, number);
			const int32_t width = static_cast<int32_t>(call_method(c, civ3_surface_text_width, surface_of(self), {label(c, 0x8e8)}));
			const int32_t x = 0x31d - (width + 0x19) / 2;
			const State state = style_choice(c, self, all_random, self.hovered() == number);
			draw(c, self, sprite_of(globals::round_button_sprites, state), x - 10, y);
			if (const uint32_t text = label(c, 0x8e8))
				call_method(c, civ3_surface_draw_text, surface_of(self), {text, u32(x + 0x19), u32(y + dy), length(c, text)});
		}
	}
	style(c, self, plain_colour(c));
}

void player_setup_draw_rules(rc::Cpu& c, PlayerSetup self) {
	constexpr int32_t all = 0x12;
	if (const uint32_t text = label(c, 0x898))
		call_method(c, civ3_surface_draw_text_at, surface_of(self),
		            {self.heading_font().get(), text, 0x64, 0x1db, length(c, text)});
	const int32_t first = civ_count(c) + difficulty_count(c) + 2;
	const biq::GameSetup setup(c, globals::game_setup);
	const auto rule = [&](int32_t k) { return rc::rd32(c.mem, globals::player_setup_rule_bits + 4 * u32(k)); };
	// Two columns of nine, then all of them across both, above them.
	for (int32_t k = 0; k <= all; ++k) {
		int32_t x = 0x4b, row;
		if (k == all) {
			const int32_t width = static_cast<int32_t>(call_method(c, civ3_surface_text_width, surface_of(self), {label(c, 0x8e4)}));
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
				spot(c, self, x, 0x1d9, 0x240, 0xd, first + 0x12);
			} else {
				spot(c, self, x, y, 0x120, 0xd, k + first);
			}
		}
		const bool checked = (self.rules() & rule(k)) || (k == all && self.rules() == direct<player_setup_all_rules>(c));
		const bool hovered = !checked && self.hovered() - first == k && enabled;
		const State state = style_choice(c, self, checked, hovered);
		if (enabled) {
			if (k == all) draw(c, self, sprite_of(globals::round_button_sprites, state), x, y);
			else draw(c, self, sprite_of(globals::check_box_sprites, state), x, y + 1);
		} else if (k == all) {
			continue;
		}
		rc::wr8(c.mem, globals::temp_str, 0);
		if (k == all) append(c, label(c, 0x8e4));
		else format(c, label(c, 0x89c + 4 * u32(k)));
		call_method(c, civ3_surface_draw_text, surface_of(self),
		            {globals::temp_str, u32(x + 0x19), u32(text_y(c, self, y)), length(c, globals::temp_str)});
	}
	style(c, self, plain_colour(c));
}

uint32_t player_setup_all_rules(rc::Cpu&) { return 0x481df; }

} // namespace civ3::ui

CIV3_ADAPTER(player_setup_draw, civ3::ui::player_setup_draw);
CIV3_ADAPTER(player_setup_draw_civilizations, civ3::ui::player_setup_draw_civilizations);
CIV3_ADAPTER(player_setup_draw_leader_title, civ3::ui::player_setup_draw_leader_title);
CIV3_ADAPTER(player_setup_draw_aggression, civ3::ui::player_setup_draw_aggression);
CIV3_ADAPTER(player_setup_draw_difficulty, civ3::ui::player_setup_draw_difficulty);
CIV3_ADAPTER(player_setup_draw_all_random, civ3::ui::player_setup_draw_all_random);
CIV3_ADAPTER(player_setup_draw_rules, civ3::ui::player_setup_draw_rules);
CIV3_ADAPTER(player_setup_all_rules, civ3::ui::player_setup_all_rules);
