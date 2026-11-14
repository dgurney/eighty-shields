// The scenario screen's own (the Load Scenario window that scenario_load
// runs where no scenario is named): its texts and art, its buttons, its run,
// its paint and the description of the chosen scenario, its row icons,
// its buttons' handler and the end of Conquests!' list of scenarios. Its
// lists (civ3/game/scenario_list.cpp) are filled and shown by the run.
//
// The originals' locals whose addresses go to callees (the text reader, the
// surface, _itoa's digits) are where the originals' frames have them, the
// calls below the frame.

#include "civ3/game/biq/game_rules.h"
#include "civ3/game/scenario.h"
#include "civ3/game/scenario_list.h"
#include "civ3/game/scenario_load.h"
#include "civ3/game/game.h"
#include "civ3/game/map.h"
#include "civ3/game/paths.h"
#include "civ3/override.h"
#include "civ3/ui/game_popup.h"
#include "civ3/ui/scenario_screen.h"

#include <string>

CIV3_HAND_WRITTEN(text_reader_construct);
CIV3_HAND_WRITTEN(text_reader_init);
CIV3_HAND_WRITTEN(text_reader_open);
CIV3_HAND_WRITTEN(text_reader_read_line);
CIV3_HAND_WRITTEN(text_reader_close);
CIV3_HAND_WRITTEN(text_reader_base_destruct);
CIV3_HAND_WRITTEN(surface_construct);
CIV3_HAND_WRITTEN(surface_destruct);
CIV3_HAND_WRITTEN(surface_release);
CIV3_HAND_WRITTEN(surface_init);
CIV3_HAND_WRITTEN(surface_copy_area);
CIV3_HAND_WRITTEN(pcx_read);
CIV3_HAND_WRITTEN(sprite_from_surface);
CIV3_HAND_WRITTEN(sprite_draw);
CIV3_HAND_WRITTEN(button_create);
CIV3_HAND_WRITTEN(button_set_tooltip);
CIV3_HAND_WRITTEN(window_create);
CIV3_HAND_WRITTEN(window_open);
CIV3_HAND_WRITTEN(close_popups);
CIV3_HAND_WRITTEN(play_sound_effect);
CIV3_HAND_WRITTEN(arena_list_destruct);
CIV3_HAND_WRITTEN(font_get);
CIV3_HAND_WRITTEN(surface_set_font);
CIV3_HAND_WRITTEN(surface_set_style0);
CIV3_HAND_WRITTEN(surface_draw_text);
CIV3_HAND_WRITTEN(surface_draw_text_centered);
CIV3_HAND_WRITTEN(surface_draw_text_fit);
CIV3_HAND_WRITTEN(surface_draw_text_in);
CIV3_HAND_WRITTEN(surface_line_height);
CIV3_HAND_WRITTEN(text_buffer_check_ptr);
CIV3_HAND_WRITTEN(game_has_setup_kind);
CIV3_HAND_WRITTEN(scenario_lists_fill);
CIV3_HAND_WRITTEN(scenario_screen_list);
CIV3_HAND_WRITTEN(text_spread);
CIV3_RECOMPILED(_itoa);
CIV3_HAND_WRITTEN(minimap_draw);
CIV3_HAND_WRITTEN(scenario_screen_delete);
CIV3_HAND_WRITTEN(scenario_screen_destruct);
CIV3_HAND_WRITTEN(list_box_destruct);
CIV3_HAND_WRITTEN(list_part_destruct);
CIV3_HAND_WRITTEN(form_destruct);
CIV3_HAND_WRITTEN(sprite_release);
CIV3_HAND_WRITTEN(list_box_clear);
CIV3_HAND_WRITTEN(list_box_construct);
CIV3_HAND_WRITTEN(button_construct);
CIV3_HAND_WRITTEN(form_construct);
CIV3_HAND_WRITTEN(operator_delete);

namespace {

namespace globals = civ3::globals;
using civ3::gaddr;
using rc::Cpu;

uint32_t rd(const Cpu& c, uint32_t a) { return rc::rd32(c.mem, a); }
void wr(Cpu& c, uint32_t a, uint32_t v) { rc::wr32(c.mem, a, v); }
int32_t global(const Cpu& c, uint32_t a) { return static_cast<int32_t>(rd(c, a)); }
uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

constexpr uint32_t line = 0x104, sprite_size = 0x2c;
// The screen's lines of Text\labels.txt's SCENARIO_WINDOW_LABELS, from
// 0x958: its tooltips (0, 1), the prompts without and with a preview (2,
// 3), the players' and the map's captions (4, 5), the victory conditions'
// captions with and without the defaults (6, 7), the rules' (8, 9) and the
// title (10).
constexpr uint32_t labels = 0x958;
uint32_t label(uint32_t screen, uint32_t k) { return screen + labels + line * k; }
// Its picture of the scenario's map (a surface).
constexpr uint32_t map_at = 0x59c, surface_at = 0x274;
// Its buttons, OK and close, and its list box.
constexpr uint32_t ok_at = 0x1b5c, close_at = 0x1488, list_at = 0x2230;

// lstrcpynA's: at most n - 1 bytes, and a NUL after them.
void copy_line(Cpu& c, uint32_t to, uint32_t from, uint32_t n) {
	uint32_t k = 0;
	for (; k + 1 < n; ++k) {
		const uint8_t b = rc::rd8(c.mem, from + k);
		if (!b) break;
		rc::wr8(c.mem, to + k, b);
	}
	rc::wr8(c.mem, to + k, 0);
}

std::string text(const Cpu& c, uint32_t a) { return civ3::ptr(c, a); }
// The game's temporary string made `s`, as the originals' strcpy and
// strcat leave it.
void temp(Cpu& c, const std::string& s) {
	for (uint32_t k = 0; k <= s.size(); ++k) rc::wr8(c.mem, globals::temp_str + k, k < s.size() ? s[k] : 0);
}

uint32_t resolve(Cpu& c, uint32_t depth, uint32_t name) {
	return civ3::direct_at<civ3::paths::scenario_resolve>(c, depth, civ3::Scenario(c, globals::scenario),
	                                                      gaddr<const char>(name), true)
	    .addr;
}

// The sprite cut from the surface at (x, y), w by h.
void cut(Cpu& c, uint32_t depth, uint32_t sprite, uint32_t surface, uint32_t x, uint32_t y, uint32_t w, uint32_t h) {
	civ3::method_at(c, depth, civ3_sprite_from_surface, sprite, {surface, x, y, w, h, 1, 1});
}

// The paint's font and colour, as each text sets them: a size and a style
// (font_get's), and the style's colour.
constexpr uint32_t black = 0x80000000u;
// The font set, and the JGL's slot 0xb4 (whether the screen is RGB 565)
// asked, as each text's set-up asks it; its answer.
uint32_t set_font(Cpu& c, uint32_t surface, uint32_t size, uint32_t style) {
	const uint32_t f = civ3::call(c, civ3_font_get, {size, style, 0});
	civ3::call_method(c, civ3_surface_set_font, surface, {f, 0, 0, 0});
	return civ3::call_virtual(c, rd(c, globals::jgl), 0xb4);
}
void set_color(Cpu& c, uint32_t surface, uint32_t color) {
	civ3::call_method(c, civ3_surface_set_style0, surface, {color, 0xffffffffu, 2, 2});
}
void font(Cpu& c, uint32_t surface, uint32_t size, uint32_t style, uint32_t color) {
	set_font(c, surface, size, style);
	set_color(c, surface, color);
}
uint32_t length(const Cpu& c, uint32_t s) { return static_cast<uint32_t>(text(c, s).size()); }
void centered(Cpu& c, uint32_t surface, uint32_t s, uint32_t x, uint32_t y, uint32_t w) {
	civ3::call_method(c, civ3_surface_draw_text_centered, surface, {s, x, y, w, length(c, s)});
}
void at(Cpu& c, uint32_t surface, uint32_t s, uint32_t x, uint32_t y) {
	civ3::call_method(c, civ3_surface_draw_text, surface, {s, x, y, length(c, s)});
}

// _itoa's decimal digits of `v`, into the buffer at `digits` (the
// original's frame's), as _itoa writes them.
std::string itoa(Cpu& c, uint32_t depth, int32_t v, uint32_t digits) {
	civ3::call_at(c, depth, civ3__itoa, {u32(v), digits, 10});
	return text(c, digits);
}

// The rules' captions, a bit each of GAME's rules: the labels' 0x89c to
// 0x8b0 for the defaults' victory conditions, 0x8b4 to 0x8e0 for the rules.
void rules(Cpu& c, uint32_t surface, uint32_t bits, uint32_t first, uint32_t end, uint32_t x) {
	uint32_t n = 0;
	for (uint32_t k = first; k < end; k += 4) {
		if (!(civ3::biq::GameSetup(c, globals::game_setup).rules() & rd(c, bits + k - first))) continue;
		rc::wr8(c.mem, globals::temp_str, 0);
		const uint32_t s = civ3::call_method(c, civ3_text_buffer_check_ptr, globals::text_buffer,
		                                     {rd(c, rd(c, globals::text_labels) + k)});
		temp(c, text(c, s));
		const uint32_t y = civ3::call_method(c, civ3_surface_line_height, surface) * n + 0x15d;
		++n;
		at(c, surface, globals::temp_str, x, y);
	}
}

} // namespace

namespace civ3::ui {

// The atexit end of Conquests!' list (0x0059eb50): its list's base's.
void conquests_scenario_list_destruct(Cpu& c) {
	const uint32_t base = globals::conquests_scenario_list + 0x28;
	call_method(c, civ3_arena_list_destruct, base);
	wr(c, base, globals::arena_object_vtable);
	wr(c, globals::object_arena, rd(c, base + 4));
}

void scenario_screen_load_labels(Cpu& c, uint32_t self) {
	constexpr uint32_t depth = 0x22c;
	const uint32_t reader = c.esp - 0x228;
	method_at(c, depth, civ3_text_reader_construct, reader);
	method_at(c, depth, civ3_text_reader_init, reader, {0x104});
	const uint32_t file = resolve(c, depth + 4, globals::str_main_gui_labels);
	if (!method_at(c, depth, civ3_text_reader_open, reader, {file, globals::str_scenario_window_labels})) {
		for (uint32_t k = 0; k < 11; ++k) {
			rc::wr8(c.mem, label(self, k), 0);
			copy_line(c, label(self, k), method_at(c, depth + 12, civ3_text_reader_read_line, reader), line);
		}
		method_at(c, depth + 8, civ3_text_reader_close, reader);
	}
	wr(c, reader, globals::text_reader_vtable);
	method_at(c, depth, civ3_text_reader_base_destruct, reader);
}

// The background, the list box's frame (eight sprites and the middle's
// surface) from Art\Scenario Mgmt\SCENARIO POP UP.PCX, and the icons of a
// BIC, a BIX and another file from Art\file.pcx, into the screen's globals.
void scenario_screen_load_art(Cpu& c, uint32_t) {
	constexpr uint32_t depth = 0x2c8;
	const uint32_t surface = c.esp - 0x2c4;
	method_at(c, depth, civ3_surface_construct, surface);
	const auto read = [&](uint32_t name) {
		method_at(c, depth, civ3_pcx_read, surface, {resolve(c, depth, name), 0, 0, 0x100, 2});
	};
	read(globals::str_scenario_background);
	const uint32_t jgl = rd(c, surface + 4);
	const uint32_t h = jgl ? virtual_at(c, depth, jgl, 0xdc) : 0;
	const uint32_t w = jgl ? virtual_at(c, depth, rd(c, surface + 4), 0xd8) : 0;
	method_at(c, depth, civ3_sprite_from_surface, globals::scenario_background, {surface, 0, 0, w, h, 1, 1});
	method_at(c, depth, civ3_surface_release, surface);
	read(globals::str_scenario_pane);
	const struct {
		uint32_t sprite, x, y;
	} pane[] = {
		{globals::scenario_pane_top_left, 0xfb, 1},    {globals::scenario_pane_top, 0x139, 1},
		{globals::scenario_pane_top_right, 0x177, 1},  {globals::scenario_pane_left, 0xfb, 0x2e},
		{globals::scenario_pane_right, 0x177, 0x2e},   {globals::scenario_pane_bottom_left, 0xfb, 0x5b},
		{globals::scenario_pane_bottom, 0x139, 0x5b},  {globals::scenario_pane_bottom_right, 0x177, 0x5b},
	};
	for (const auto& p : pane) cut(c, depth, p.sprite, surface, p.x, p.y, 0x3d, 0x2c);
	method_at(c, depth, civ3_surface_init, globals::scenario_pane_middle, {0x3d, 0x2c, 0, 1, 0, 0});
	method_at(c, depth, civ3_surface_copy_area, surface, {globals::scenario_pane_middle, 0x139, 0x2e, 0, 0, 0x3d, 0x2c});
	method_at(c, depth, civ3_surface_release, surface);
	read(globals::str_file_icons);
	cut(c, depth, globals::scenario_icon_bic, surface, 0x41, 1, 0x10, 0xe);
	cut(c, depth, globals::scenario_icon_bix, surface, 0x31, 1, 0x10, 0xe);
	cut(c, depth, globals::scenario_icon_file, surface, 0x51, 1, 0x10, 0xe);
	method_at(c, depth, civ3_surface_release, surface);
	method_at(c, depth, civ3_surface_destruct, surface);
}

// OK (-1) and close (-2), with their tooltips (the labels' 0x104 and 0)
// and their three sprites each, shown.
void scenario_screen_make_buttons(Cpu& c, uint32_t self) {
	const struct {
		uint32_t at, id, x, sprites, tip;
	} buttons[] = {
		{ok_at, 0xffffffffu, 0x3c5, globals::ok_button_sprites, label(self, 1)},
		{close_at, 0xfffffffeu, 0x3e3, globals::close_button_sprites, label(self, 0)},
	};
	for (const auto& b : buttons) {
		const uint32_t button = self + b.at;
		method_at(c, 8, civ3_button_create, button,
		          {0, b.id, b.x, 0x2df, rd(c, b.sprites + 0x18), rd(c, b.sprites + 0x1c), self, 0});
		for (uint32_t k = 0; k < 3; ++k) wr(c, button + 0x654 + 4 * k, b.sprites + sprite_size * k);
		method_at(c, 8, civ3_button_set_tooltip, button, {b.tip});
		virtual_at(c, 8, button, 8);
	}
}

void scenario_screen_run(Cpu& c, uint32_t self) {
	constexpr uint32_t depth = 8;
	direct_at<scenario_screen_load_labels>(c, depth, self);
	direct_at<scenario_screen_load_art>(c, depth, self);
	direct_at<scenario_list::fill>(c, depth, ScenarioScreen(c, self));
	const int32_t w = global(c, globals::scenario_background + 0x18), h = global(c, globals::scenario_background + 0x1c);
	method_at(c, depth, civ3_window_create, self,
	          {u32((global(c, globals::screen_width) - w) / 2), u32((global(c, globals::screen_height) - h) / 2), u32(w),
	           u32(h), 0, 0, 0, 0, 0});
	direct_at<scenario_screen_make_buttons>(c, depth, self);
	direct_at<scenario_list::show>(c, depth, ScenarioScreen(c, self));
	method_at(c, depth, civ3_window_open, self, {0});
	// The list box's window, by its virtual base, its OK and its close
	// button shown (their slot 4).
	const uint32_t list = self + list_at;
	const uint32_t list_window = list + 4 + rd(c, rd(c, list + 4) + 4);
	virtual_at(c, depth, list_window, 4, {0});
	virtual_at(c, depth, self + ok_at, 4, {0});
	virtual_at(c, depth, self + close_at, 4, {0});
	call_at(c, depth, civ3_close_popups, {0});
	virtual_at(c, depth, self, 0x110, {0, 0, 0});
	direct<scenario_screen_end>(c, self);
}

// The map's picture made for the chosen scenario where it has a map (the
// sections' second word): 230 by 110, its height divided by the map's
// width over its height (an integer quotient) where that is above 1, or
// its width by the height over the width where that is 0; its width made
// even; drawn by the minimap's draw, and previewed 2. Else previewed 0.
void scenario_screen_describe(Cpu& c, uint32_t self) {
	method_at(c, 8, civ3_surface_release, self + map_at);
	if (!rd(c, globals::scenario_map_sections_loaded)) {
		ScenarioScreen(c, self).previewed() = 0;
		return;
	}
	const Map map = the_map(c);
	int32_t w = 0xe6, h = 0x6e;
	const int32_t ratio = map.width() / map.height();
	if (ratio > 1) h = 0x6e / ratio;
	else if (ratio < 1) w = 0xe6 / (map.height() / map.width());
	if (w & 1) ++w;
	method_at(c, 0x14, civ3_surface_init, self + map_at, {u32(w), u32(h), 0x10, 1, 0, 0});
	call_at(c, 0x14, civ3_minimap_draw, {self + map_at, u32(w), u32(h)});
	ScenarioScreen(c, self).previewed() = 2;
}

// The paint (its vtable's): the background, the title, then the chosen
// scenario's description, which the original's tail jump to it draws.
void scenario_screen_paint(Cpu& c, uint32_t self) {
	const uint32_t surface = self ? self + surface_at : 0;
	method_at(c, 0x10, civ3_sprite_draw, globals::scenario_background, {surface, 0, 0, 0});
	font(c, self + surface_at, 0x18, 0, black);
	temp(c, text(c, label(self, 10)));
	call_at(c, 0x10, civ3_text_spread, {globals::temp_str, 0x1000, 0x20, 2});
	centered(c, self + surface_at, globals::temp_str, 0xd3, 0x1c, 0x22e);
	scenario_screen_draw_description(c, self);
}

// The players (a scenario's leaders, else the map's civilizations) where
// the scenario has a map or leaders and a human one, its title, its
// description, the victory conditions (the default ones' caption or each
// of GAME's), the rules, then the map's picture or the prompt (with or
// without a preview), and the map's size where it has one. The digits of
// _itoa go where the original's frame has them, 0x50 below the entry.
void scenario_screen_draw_description(Cpu& c, uint32_t self) {
	constexpr uint32_t depth = 0x6c;
	const uint32_t digits = c.esp - 0x50;
	const uint32_t s = self + surface_at;
	const Scenario sc(c, globals::scenario);
	const bool has_map = rd(c, globals::scenario_map_sections_loaded) != 0;
	const bool has_players = sc.leader_count() > 0 && sc.first_human_player() > -1;
	if (has_map || has_players) {
		font(c, s, 0x12, 0, black);
		std::string t = text(c, label(self, 4)) + text(c, globals::str_space);
		t += itoa(c, depth, has_players ? sc.leader_count().get() : the_map(c).civ_count().get(), digits);
		temp(c, t);
		centered(c, s, globals::temp_str, 0x1f6, 0x5a, 0x1c5);
	}
	set_color(c, s, set_font(c, s, 0x16, 0) == 1 ? 0x8000ffb9u : 0x80007fd9u);
	temp(c, text(c, sc.version().title().addr));
	centered(c, s, globals::temp_str, 0x1f6, 0x7c, 0x1c5);
	font(c, s, 0xe, 0, black);
	call_method(c, civ3_surface_draw_text_fit, s, {sc.version().description().addr, 0x1f6, 0xaa, 0x1c5});
	font(c, s, 0x12, 2, black);
	const bool kind = static_cast<uint8_t>(call_method(c, civ3_game_has_setup_kind, globals::game, {2})) != 0;
	centered(c, s, label(self, kind ? 6 : 7), 0x1f6, 0x140, 0x1c5);
	const civ3::biq::GameSetup setup(c, globals::game_setup);
	if (setup.default_victory_conditions()) {
		font(c, s, 0xe, 2, black);
		at(c, s, label(self, 9), 0x1f6, 0x15d);
	} else {
		font(c, s, 0xe, 0, black);
		rules(c, s, globals::victory_condition_bits, 0x89c, 0x8b4, 0x1eb);
	}
	if (setup.use_default_rules()) {
		font(c, s, 0xe, 2, black);
		at(c, s, label(self, 8), 0x2e7, 0x15d);
	} else {
		font(c, s, 0xe, 0, black);
		rules(c, s, globals::rule_bits, 0x8b4, 0x8e4, 0x2dc);
	}
	switch (ScenarioScreen(c, self).previewed()) {
	case 2: {
		const uint32_t map = self + map_at;
		const auto slot = [&](uint32_t n) { return rd(c, map + 4) ? virtual_at(c, depth, rd(c, map + 4), n) : 0; };
		const uint32_t mh = slot(0xdc), mw = slot(0xd8), mh2 = slot(0xdc), mw2 = slot(0xd8);
		method_at(c, depth, civ3_surface_copy_area, map,
		          {s, 0, 0, u32((0xe6 - static_cast<int32_t>(mw2)) / 2 + 0x26f), u32((0x6e - static_cast<int32_t>(mh2)) / 2 + 0x213), mw, mh});
		break;
	}
	case 1:
		font(c, s, 0x10, 2, black);
		call_method(c, civ3_surface_draw_text_in, s, {label(self, 3), 0x26f, 0x213, 0xe6, 0x6e, length(c, label(self, 3))});
		break;
	case 0:
		font(c, s, 0x10, 2, black);
		call_method(c, civ3_surface_draw_text_in, s, {label(self, 2), 0x26f, 0x213, 0xe6, 0x6e, length(c, label(self, 2))});
		break;
	default: break;
	}
	if (!has_map) return;
	font(c, s, 0x12, 0, black);
	std::string t = text(c, label(self, 5)) + text(c, globals::str_space);
	t += itoa(c, depth, the_map(c).width().get(), digits);
	t += text(c, globals::str_by);
	t += itoa(c, depth, the_map(c).height().get(), digits);
	temp(c, t);
	centered(c, s, globals::temp_str, 0x26f, 0x28a, 0xe6);
}

// A row's icon (the list box's draw callback): the file's of the row's id
// in the first list that has it, BIQs', BICs' then BIXs', centred in the
// row's height a quarter of the icon's width in. Each list's cursor is left
// at its search's end.
void scenario_row_draw(Cpu& c, uint32_t owner, int32_t id, uint32_t, int32_t x, int32_t y, int32_t height) {
	if (const uint32_t jgl = rd(c, globals::jgl)) virtual_at(c, 8, jgl, 0x9c, {1, 1, 1});
	const struct {
		uint32_t list, icon;
	} lists[] = {
		{globals::scenario_list_biq, globals::scenario_icon_file},
		{globals::scenario_list_bic, globals::scenario_icon_bic},
		{globals::scenario_list_bix, globals::scenario_icon_bix},
	};
	for (const auto& l : lists) {
		const NameList list(c.mem, l.list);
		if (!list.first()) continue;
		list.index() = 0;
		list.cursor() = list.first().get();
		for (int32_t k = 0; k < list.count(); ++k) {
			if (static_cast<int32_t>(rd(c, list.cursor() + 4)) == id) {
				const int32_t w = global(c, l.icon + 0x18), h = global(c, l.icon + 0x1c);
				method_at(c, 8, civ3_sprite_draw, l.icon,
				          {owner ? owner + surface_at : 0, u32(w / 4 + x), u32((height - h) / 2 + y), 0});
				return;
			}
			list.index() += 1;
			list.cursor() = rd(c, list.cursor() + 0xc);
		}
	}
}

// Its buttons' handler (a vtable slot): close (-2) empties the path, with
// sound 1; OK (-1) empties the BIQ data, with sound 0; either closes the
// screen (its slot 8).
void scenario_screen_button(Cpu& c, uint32_t self, int32_t id) {
	if (id == -2) {
		rc::wr8(c.mem, self + 0x854, 0);
		call(c, civ3_play_sound_effect, {1});
	} else if (id == -1) {
		direct<scenario::set_up>(c, Scenario(c, globals::scenario));
		call(c, civ3_play_sound_effect, {0});
	} else {
		return;
	}
	virtual_at(c, 4, self, 8);
}

// Its slot that sets the list box's selection: its slot 0x104 with the
// argument, then 0xd4 with none.
void scenario_screen_select(Cpu& c, uint32_t self, uint32_t arg) {
	virtual_at(c, 4, self, 0x104, {arg});
	virtual_at(c, 4, self, 0xd4, {0xffffffffu});
}

// The screen's end (0x0059ce50): its two buttons hidden (their slot
// 0x170), its list box's rows cleared (the list's clear inlined) and the
// box cleared, its art released, Conquests!'s three lists of scenarios
// cleared (the same) with their cursors' index 0, and its surface at 0x59c
// released, a tail call. Its result is the release's.
uint32_t scenario_screen_end(Cpu& c, uint32_t self) {
	constexpr uint32_t depth = 0x14;
	virtual_at(c, depth, self + close_at, 0x170);
	virtual_at(c, depth, self + ok_at, 0x170);
	const ListBox box(c, self + list_at);
	const ListBoxBase base = box.base();
	name_list_clear(c, base.rows());
	base.selected() = 0;
	box.top() = 0;
	box.lines() = 0;
	direct_at<list_box_clear>(c, depth, box);
	method_at(c, depth, civ3_surface_release, globals::scenario_pane_middle);
	for (const uint32_t sprite :
	     {globals::scenario_background, globals::scenario_pane_bottom, globals::scenario_pane_bottom_left,
	      globals::scenario_pane_bottom_right, globals::scenario_pane_left, globals::scenario_pane_right,
	      globals::scenario_pane_top, globals::scenario_pane_top_left, globals::scenario_pane_top_right,
	      globals::scenario_icon_bic, globals::scenario_icon_bix})
		method_at(c, depth, civ3_sprite_release, sprite);
	for (const uint32_t list : {globals::scenario_list_bic, globals::scenario_list_bix, globals::scenario_list_biq}) {
		const NameList l(c, list);
		name_list_clear(c, l);
		l.index() = 0;
	}
	return method_at(c, 0, civ3_surface_release, self + 0x59c);
}

} // namespace civ3::ui

// The destructor (0x0059cd50): its vtables; its end (as its run's), its
// list box (its own destructor's, its list part's, then its form's), its
// two buttons (their destructors inlined), its surface
// at 0x59c, then its form.
CIV3_THISCALL(scenario_screen_destruct, 0) {
	const uint32_t self = c.ecx;
	rc::wr32(c.mem, self, civ3::globals::scenario_screen_vtable);
	rc::wr32(c.mem, self + civ3::Form::surface_at, civ3::globals::scenario_screen_part_vtable);
	civ3::direct<civ3::ui::scenario_screen_end>(c, self);
	// The list box's own destructor and its form's take its form part, 0x64
	// into it, as the popup's choices' do (popup_choices_life.cpp).
	const uint32_t list = self + list_at;
	civ3::call_method(c, civ3_list_box_destruct, list + 0x64);
	civ3::call_method(c, civ3_list_part_destruct, list + 0x5dc);
	civ3::call_method(c, civ3_form_destruct, list + 0x64);
	for (const uint32_t at : {ok_at, close_at})
		civ3::ui::destruct_popup_button<civ3::ui::Inline::once>(c, 0, civ3::Button(c, self + at));
	civ3::call_method(c, civ3_surface_destruct, self + 0x59c);
	return civ3::call_method(c, civ3_form_destruct, self);
}
// Its deleting destructor (0x0059cd30).
CIV3_THISCALL(scenario_screen_delete, 1) {
	const uint32_t self = c.ecx;
	civ3::call_method(c, civ3_scenario_screen_destruct, self);
	if (A(0) & 1) civ3::call(c, civ3_operator_delete, {self});
	return self;
}

// The surface part's deleting destructor: the screen's, `this` moved back
// to it.
CIV3_THISCALL(scenario_screen_surface_delete, 1) {
	return civ3::call_method(c, civ3_scenario_screen_delete, c.ecx - 0x274, {A(0)});
}

CIV3_ADAPTER(conquests_scenario_list_destruct, civ3::ui::conquests_scenario_list_destruct);
CIV3_ADAPTER(scenario_screen_load_labels, civ3::ui::scenario_screen_load_labels);
CIV3_ADAPTER(scenario_screen_load_art, civ3::ui::scenario_screen_load_art);
CIV3_ADAPTER(scenario_screen_make_buttons, civ3::ui::scenario_screen_make_buttons);
CIV3_ADAPTER(scenario_screen_run, civ3::ui::scenario_screen_run);
CIV3_ADAPTER(scenario_screen_describe, civ3::ui::scenario_screen_describe);
CIV3_ADAPTER(scenario_screen_paint, civ3::ui::scenario_screen_paint);
CIV3_ADAPTER(scenario_row_draw, civ3::ui::scenario_row_draw);
CIV3_ADAPTER(scenario_screen_button, civ3::ui::scenario_screen_button);
CIV3_ADAPTER(scenario_screen_select, civ3::ui::scenario_screen_select);
CIV3_ADAPTER(scenario_screen_end, civ3::ui::scenario_screen_end);

// The constructor (scenario_screen_construct): the form, its surface at
// 0x59c, its two buttons and its list box (complete), then its argument at
// 0x2908 and the screen's vtables. Its `this`.
CIV3_THISCALL(scenario_screen_construct, 1) {
	constexpr uint32_t depth = 0x14;
	const uint32_t self = c.ecx, arg = A(0);
	civ3::method_at(c, depth, civ3_form_construct, self);
	civ3::method_at(c, depth, civ3_surface_construct, self + 0x59c);
	civ3::method_at(c, depth, civ3_button_construct, self + close_at);
	civ3::method_at(c, depth, civ3_button_construct, self + ok_at);
	civ3::method_at(c, depth, civ3_list_box_construct, self + list_at, {1});
	rc::wr32(c.mem, self + 0x2908, arg);
	rc::wr32(c.mem, self, civ3::globals::scenario_screen_vtable);
	rc::wr32(c.mem, self + civ3::Form::surface_at, civ3::globals::scenario_screen_part_vtable);
	return self;
}
