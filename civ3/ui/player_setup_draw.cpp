// The player setup screen's drawing (civ3/include/civ3/ui/player_setup.h).

#include "civ3/ui/front_end.h"
#include "civ3/game/native/game_start.h"
#include "civ3/ui/native/ui_styles.h"
#include "civ3/engine/native/text_alignment.h"
#include "civ3/engine/native/text_flow.h"
#include "civ3/engine/native/text_markup.h"
#include "civ3/guest/bytes.h"
#include "civ3/engine/native/text_fields.h"
#include "civ3/engine/native/drawing.h"
#include "civ3/engine/native/sprites.h"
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

bool playable(rc::Cpu& c, int32_t civ) {
	return static_cast<uint32_t>(civ3::direct<civ3::biq::game_setup::is_playable>(c, civ3::the_scenario(c).game_setup(), civ)) != 0;
}

// A civilization a player may take: the random one or a playable one, and
// in a scenario of a human leader, one of the list of those it allows,
// where the list is made.
bool may_take(rc::Cpu& c, PlayerSetup self, int32_t civ) {
	if (civ != civ_count(c) && !playable(c, civ)) return false;
	return !(has_human_leader(c) && self.free_civs().get() && !self.free_civs()[u32(civ)].get());
}

biq::Civilization record(const rc::Cpu& c, int32_t civ) {
	return civ3::the_scenario(c).civilizations()[u32(civ)];
}


uint32_t label(rc::Cpu& c, uint32_t offset) {
	return civ3::direct<civ3::engine::text_buffer_check_ptr>(c, civ3::StringPool(c, civ3::the_text_buffer(c).addr),
		civ3::text_labels(c)[(offset) / 4].get()).addr;
}

uint32_t length(rc::Cpu& c, uint32_t text) { return u32(static_cast<int32_t>(::civ3::Bytes(c, text).str().size())); }

// The colours of a choice's text, chosen and under the mouse, RGB555's; a
// plain one's is black. The original asks jgl's IsRGB565 (slot 0xb4) for
// each, even black, which answers 0 (jgl/include/jgl/surface.h,
// SurfaceFormat).
constexpr uint32_t chosen_colour = 0x800001d7, hovered_colour = 0x80005960, plain_colour = 0x80000000;

void style(rc::Cpu& c, PlayerSetup self, uint32_t colour) {
	civ3::direct<civ3::engine::surface_set_style0>(c, self.form().surface(), colour, ~0u, 2, 2);
}

void draw(rc::Cpu& c, PlayerSetup self, uint32_t sprite, int32_t x, int32_t y) {
	civ3::direct<civ3::engine::sprite_draw>(c, civ3::Sprite(c, sprite), self.form().surface(), u32(x),
		u32(y), civ3::Palette(c, 0));
}

void set_font(rc::Cpu& c, PlayerSetup self, uint32_t font) {
	civ3::direct<civ3::engine::surface_set_font>(c, self.form().surface(), civ3::DrawingFont(c, font),
		civ3::DrawingFont(c, 0), civ3::DrawingFont(c, 0), civ3::DrawingFont(c, 0));
}

// A spot of the hit map, its rectangle filled with its number.
void spot(rc::Cpu& c, PlayerSetup self, int32_t x, int32_t y, int32_t w, int32_t h, int32_t number) {
	civ3::direct<civ3::engine::surface_fill>(c, civ3::Surface(c, self.hit_map().addr), u32(x), u32(y), u32(w),
		u32(h), u32(number));
}

// The three states of the round, radio and check box buttons, 0x2c bytes a
// sprite: plain, under the mouse and chosen.
enum State : uint32_t { plain = 0, under_mouse = 1, chosen = 2 };

// A choice's style and button state: chosen, else under the mouse, else
// plain.
State style_choice(rc::Cpu& c, PlayerSetup self, bool is_chosen, bool hovered) {
	if (is_chosen) {
		style(c, self, chosen_colour);
		return chosen;
	}
	if (hovered) {
		style(c, self, hovered_colour);
		return under_mouse;
	}
	style(c, self, plain_colour);
	return plain;
}

// A text of the text font centred on a line of 0x14 from `y`.
int32_t text_y(rc::Cpu& c, PlayerSetup self, int32_t y) {
	return (0x14 - DrawingFont(c, self.text_font().get()).baseline_height()) / 2 + y;
}

void format(rc::Cpu& c, uint32_t text) {
	civ3::crt::format(c, civ3::temp_str(c).addr, ::source_literals::str_percent_s.ptr().addr,
		civ3::crt::string_arg(c, text));
}

void append(rc::Cpu& c, uint32_t text) { ::civ3::Bytes(c, civ3::temp_str(c).addr + length(c, civ3::temp_str(c).addr)).strcpy(::civ3::Bytes(c, text)); }

} // namespace

void player_setup_draw(rc::Cpu& c, PlayerSetup self) {
	draw(c, self, self.background().addr, 0, 0);
	if (const uint32_t text = label(c, 0x87c))
		civ3::direct<civ3::engine::surface_draw_text_right_with_font>(c, self.form().surface(),
			civ3::DrawingFont(c, self.title_font().get()), text, 0x12c, 0x20, static_cast<int32_t>(length(c, text)));
	direct<player_setup_draw_civilizations>(c, self);
	direct<player_setup_draw_all_random>(c, self);
	direct<player_setup_draw_difficulty>(c, self);
	direct<player_setup_draw_rules>(c, self);
	direct<player_setup_draw_aggression>(c, self);
}

void player_setup_draw_civilizations(rc::Cpu& c, PlayerSetup self) {
	if (const uint32_t text = label(c, 0x880))
		civ3::direct<civ3::engine::surface_draw_text_right_with_font>(c, self.form().surface(),
			civ3::DrawingFont(c, self.heading_font().get()), text, 0x120, 0x52,
			static_cast<int32_t>(length(c, text)));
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
			const int32_t width = static_cast<int32_t>(civ3::direct<civ3::engine::surface_text_width>(c,
				self.form().surface(), label(c, 0x884)));
			x = (width + 0x19) / 2 + 0xe6;
		}
		const State state = style_choice(c, self, self.civilization() == k, self.hovered() == k);
		draw(c, self, round_button_sprites(c)[static_cast<uint32_t>(state)].addr, x - 0x14, y);
		const uint32_t name = k == count ? label(c, 0x884) : record(c, k).get_name(c).addr;
		civ3::direct<civ3::engine::surface_draw_wrapped_right>(c, self.form().surface(), name,
			x - 0x19, text_y(c, self, y), 0x88);
		++n;
	}
	// The custom leader's button and its title line.
	spot(c, self, 0x1a0, 0x11b, 0xc4, 0x5a, civ_count(c) + 1);
	const bool hovered = self.hovered() == civ_count(c) + 1;
	draw(c, self, self.custom_leader_buttons()[hovered ? 1 : 0].addr, 0x1a0, 0x11b);
	style(c, self, plain_colour);
	direct<player_setup_draw_leader_title>(c, self, count);
}

void player_setup_draw_leader_title(rc::Cpu& c, PlayerSetup self, int32_t limit) {
	civ3::temp_str(c).bytes()[0] = 0;
	const CustomLeader custom = self.custom_leader();
	const int32_t civ = self.civilization();
	const auto own = [](const auto& field) { return field.bytes()[0].get() != 0; };
	if (civ > 0 && civ < limit) {
		const biq::Civilization civilization = record(c, civ);
		const uint32_t noun = own(custom.noun()) ? custom.noun().addr : civilization.get_noun(c).addr;
		const uint32_t name = own(custom.leader_name()) ? custom.leader_name().addr : civilization.get_leader_name_text(c).addr;
		const uint32_t title =
		    own(custom.leader_title()) ? custom.leader_title().addr : civilization.get_leader_title_text(c).addr;
		civ3::crt::format(c, civ3::temp_str(c).addr, ::civ3::source_literals::str_four_texts.ptr().addr,
			civ3::crt::string_arg(c, title),
			civ3::crt::string_arg(c, name),
			civ3::crt::string_arg(c, label(c, 0x398)),
			civ3::crt::string_arg(c, noun));
		// Its traits in brackets after it.
		bool any = false;
		for (int32_t k = 0; k < 8; ++k) {
			if ((record(c, self.civilization()).has_trait(c, k) & 0xff) == 0) continue;
			if (any) {
				append(c, ::civ3::source_literals::str_comma_space.ptr().addr);
			} else {
				append(c, ::civ3::source_literals::str_space.ptr().addr);
				append(c, ::civ3::source_literals::str_open_paren.ptr().addr);
				any = true;
			}
			civ3::direct<civ3::game::append_trait_name>(c, *civ3::the_scenario(c).flavors(), k);
		}
		if (any) append(c, ::civ3::source_literals::str_close_paren.ptr().addr);
	} else {
		const auto or_unknown = [&](const auto& field) { return own(field) ? field.addr : ::source_literals::str_question_mark.ptr().addr; };
		const uint32_t noun = or_unknown(custom.noun()), name = or_unknown(custom.leader_name()),
		               title = or_unknown(custom.leader_title());
		civ3::crt::format(c, civ3::temp_str(c).addr, ::civ3::source_literals::str_four_texts.ptr().addr,
			civ3::crt::string_arg(c, title),
			civ3::crt::string_arg(c, name),
			civ3::crt::string_arg(c, label(c, 0x398)),
			civ3::crt::string_arg(c, noun));
	}
	set_font(c, self, self.heading_font().get());
	const int32_t height =
	    static_cast<int32_t>(civ3::direct<civ3::engine::surface_wrap>(c, self.form().surface(),
		civ3::temp_str(c).addr, 0xb4, 0, 0));
	civ3::direct<civ3::engine::surface_draw_text_fit>(c, self.form().surface(), civ3::temp_str(c).addr,
		0x1a8, (0x5a - height) / 2 + 0x11e, 0xb4);
}

void player_setup_draw_aggression(rc::Cpu& c, PlayerSetup self) {
	const int32_t first = civ_count(c) + difficulty_count(c) + 0x16;
	const int32_t hovered = self.hovered() - first;
	set_font(c, self, self.heading_font().get());
	if (const uint32_t text = label(c, 0x4bc))
		civ3::direct<civ3::engine::surface_draw_text>(c, self.form().surface(), text, 0x32a, 0x1db,
			static_cast<int32_t>(length(c, text)));
	set_font(c, self, self.text_font().get());
	for (int32_t k = 0, y = 0x1fe; k < 5; ++k, y += 0x17) {
		spot(c, self, 0x316, y, 0x111, 0x17, k + first);
		const State state = style_choice(c, self, self.aggression() == k, hovered == k);
		draw(c, self, round_button_sprites(c)[static_cast<uint32_t>(state)].addr, 0x316, y);
		format(c, label(c, 0x4c0 + 4 * u32(k)));
		civ3::direct<civ3::engine::surface_draw_text>(c, self.form().surface(), civ3::temp_str(c).addr,
			0x33e, u32(text_y(c, self, y)), static_cast<int32_t>(length(c, civ3::temp_str(c).addr)));
	}
	style(c, self, plain_colour);
}

void player_setup_draw_difficulty(rc::Cpu& c, PlayerSetup self) {
	if (const uint32_t text = label(c, 0x888))
		civ3::direct<civ3::engine::surface_draw_text_right_with_font>(c, self.form().surface(),
			civ3::DrawingFont(c, self.heading_font().get()), text, 0xbc, 0x286,
			static_cast<int32_t>(length(c, text)));
	const int32_t first = civ_count(c) + 2;
	const int32_t width = 0x35a / difficulty_count(c);
	for (int32_t k = 0; k < difficulty_count(c); ++k) {
		// A human leader of a difficulty of its own (not -2, any) leaves only that one.
		if (has_human_leader(c)) {
			const int32_t own = biq::Leader(c, civ3::the_scenario(c).leaders().get() +
			                                           sizeof(biq::LeaderLayout) * u32(human_leader(c)))
			                        .difficulty();
			if (own != -2 && own != k) continue;
		}
		const State state = style_choice(c, self, self.difficulty() == k, self.hovered() == k + first);
		const int32_t x = k * width + 0x54;
		spot(c, self, x, 0x2b2, width, 0x34, k + first);
		const int32_t centre = x + width / 2;
		const uint32_t name = civ3::the_scenario(c).difficulties().get() + sizeof(biq::DifficultyLayout) * u32(k) +
		                      offsetof(biq::DifficultyLayout, name);
		if (name)
			civ3::direct<civ3::engine::surface_draw_text_centered_at>(c, self.form().surface(), name,
				u32(centre), 0x2b2, static_cast<int32_t>(length(c, name)));
		const int32_t y = DrawingFont(c, self.text_font().get()).baseline_height() + 0x2b7;
		// The easiest's and the hardest's labels below their names.
		const auto end_label = [&](uint32_t offset) {
			const uint32_t text = label(c, offset);
			const uint32_t font = civ3::ui::font_get_at(c, 0, 0xc, 0, 0).addr;
			if (text)
				civ3::direct<civ3::engine::surface_draw_text_centered_at_with_font>(c,
					self.form().surface(), civ3::DrawingFont(c, font), text, u32(centre), u32(y),
					static_cast<int32_t>(length(c, text)));
		};
		if (k == 0) end_label(0x88c);
		else if (k == difficulty_count(c) - 1) end_label(0x890);
		draw(c, self, radio_button_sprites(c)[static_cast<uint32_t>(state)].addr, centre - 10, y + 0xf);
	}
	style(c, self, plain_colour);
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
				civ3::direct<civ3::engine::surface_draw_text_at>(c, self.form().surface(),
					civ3::DrawingFont(c, self.heading_font().get()), text, 0x2e4, 0x52,
					static_cast<int32_t>(length(c, text)));
			spot(c, self, 0x295, y, 0x111, 0x14, number);
			const int32_t width = static_cast<int32_t>(civ3::direct<civ3::engine::surface_text_width>(c,
				self.form().surface(), label(c, 0x8e8)));
			const int32_t x = 0x31d - (width + 0x19) / 2;
			const State state = style_choice(c, self, all_random, self.hovered() == number);
			draw(c, self, round_button_sprites(c)[static_cast<uint32_t>(state)].addr, x - 10, y);
			if (const uint32_t text = label(c, 0x8e8))
				civ3::direct<civ3::engine::surface_draw_text>(c, self.form().surface(), text,
					u32(x + 0x19), u32(y + dy), static_cast<int32_t>(length(c, text)));
		}
	}
	style(c, self, plain_colour);
}

void player_setup_draw_rules(rc::Cpu& c, PlayerSetup self) {
	constexpr int32_t all = 0x12;
	if (const uint32_t text = label(c, 0x898))
		civ3::direct<civ3::engine::surface_draw_text_at>(c, self.form().surface(),
			civ3::DrawingFont(c, self.heading_font().get()), text, 0x64, 0x1db,
			static_cast<int32_t>(length(c, text)));
	const int32_t first = civ_count(c) + difficulty_count(c) + 2;
	const biq::GameSetup setup = civ3::the_scenario(c).game_setup();
	const auto rule = [&](int32_t k) { return static_cast<uint32_t>(::civ3::source_literals::player_setup_rule_bits.get()[u32(k)]); };
	// Two columns of nine, then all of them across both, above them.
	for (int32_t k = 0; k <= all; ++k) {
		int32_t x = 0x4b, row;
		if (k == all) {
			const int32_t width = static_cast<int32_t>(civ3::direct<civ3::engine::surface_text_width>(c,
				self.form().surface(), label(c, 0x8e4)));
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
			if (k == all) draw(c, self, round_button_sprites(c)[static_cast<uint32_t>(state)].addr, x, y);
			else draw(c, self, check_box_sprites(c)[static_cast<uint32_t>(state)].addr, x, y + 1);
		} else if (k == all) {
			continue;
		}
		civ3::temp_str(c).bytes()[0] = 0;
		if (k == all) append(c, label(c, 0x8e4));
		else format(c, label(c, 0x89c + 4 * u32(k)));
		civ3::direct<civ3::engine::surface_draw_text>(c, self.form().surface(), civ3::temp_str(c).addr,
			u32(x + 0x19), u32(text_y(c, self, y)), static_cast<int32_t>(length(c, civ3::temp_str(c).addr)));
	}
	style(c, self, plain_colour);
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
