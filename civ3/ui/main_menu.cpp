// The main menu over the title: its eleven items (the labels from
// main_menu_items, "Play Last World" first, shown only where the new game
// keeps a world seed), drawn on the title's buttons, and the pick of one.
// game_start shows it (main_menu_choose, with main_menu_shown set, the main
// screen's keys' and clicks' switch: Return picks the highlighted line,
// Escape the last item, Up and Down move the line, a click the item under
// the mouse) until a pick sets main_menu_choice.
#include "civ3/engine/flc.h"
#include "civ3/game/game.h"
#include "civ3/game/labels.h"
#include "civ3/override.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/main_screen.h"

#include <cstring>

CIV3_HAND_WRITTEN(main_menu_draw);
CIV3_HAND_WRITTEN(main_menu_pick);
CIV3_HAND_WRITTEN(text_buffer_check_ptr);
CIV3_HAND_WRITTEN(surface_text_width);
CIV3_HAND_WRITTEN(surface_set_style0);
CIV3_HAND_WRITTEN(surface_draw_text_at);
CIV3_HAND_WRITTEN(surface_draw_text_lines);
CIV3_HAND_WRITTEN(sprite_draw);
CIV3_HAND_WRITTEN(font_table_get);
CIV3_HAND_WRITTEN(play_sound_effect);
CIV3_HAND_WRITTEN(window_present);
CIV3_HAND_WRITTEN(text_reader_construct);
CIV3_HAND_WRITTEN(text_reader_init);
CIV3_HAND_WRITTEN(text_reader_base_destruct);
CIV3_HAND_WRITTEN(surface_construct);
CIV3_HAND_WRITTEN(surface_destruct);
CIV3_HAND_WRITTEN(surface_set_font);
CIV3_HAND_WRITTEN(feedback_on);
CIV3_HAND_WRITTEN(feedback_play);
CIV3_HAND_WRITTEN(pump_messages_idle);

namespace {

namespace globals = civ3::globals;
using civ3::Sprite;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t s32(uint32_t v) { return static_cast<int32_t>(v); }
int32_t rd(const rc::Cpu& c, uint32_t a) { return s32(rc::rd32(c.mem, a)); }

constexpr int32_t items = 11, spacing = 0x2a;
constexpr uint32_t none = 0xffffffff;
// The sound a pick plays.
constexpr uint32_t pick_sound = 0x1e;
// The sound of a click that highlights an item.
constexpr uint32_t highlight_sound = 0x1b;

// The main screen's surface, which the title is drawn on.
constexpr uint32_t surface = globals::main_screen + civ3::Form::surface_at;

// The items' column: its left and the first item's top, on a screen of any
// size centred as on the title's 1024 by 768.
struct Place {
	int32_t left, top;
};
Place place(const rc::Cpu& c) {
	return {(rd(c, globals::screen_width) - 0x400) / 2 + 0xbb, (rd(c, globals::screen_height) - 0x300) / 2 + 0x118};
}

bool shown(const rc::Cpu& c, int32_t k) { return k != 0 || civ3::the_new_game(c).seed() != 0; }

uint32_t item_text(rc::Cpu& c, uint32_t depth, int32_t k) {
	const uint32_t labels = rc::rd32(c.mem, globals::text_labels);
	const uint32_t label = rc::rd32(c.mem, labels + civ3::labels::main_menu_items + 4 * u32(k));
	return civ3::method_at(c, depth, civ3_text_buffer_check_ptr, globals::text_buffer, {label});
}

// Whether the mouse is on item `k`, whose text is `width` wide: its button
// and its text, as high as the title's button.
bool under_mouse(const rc::Cpu& c, Place at, int32_t k, int32_t width) {
	const civ3::MainScreen screen(c, globals::main_screen);
	const int32_t x = screen.mouse_x(), y = screen.mouse_y();
	const int32_t top = s32(u32(at.top) + u32(k) * spacing);
	return x >= at.left && x < s32(u32(width) + 0x40 + u32(at.left)) && y >= top &&
	       y < s32(u32(Sprite(c, globals::title_button_sprites).height()) + u32(top));
}

// jgl's pixel format, asked: whether it is RGB565.
bool rgb565(rc::Cpu& c, uint32_t depth) {
	return civ3::virtual_at(c, depth, rc::rd32(c.mem, globals::jgl), 0xb4) == 1;
}
uint32_t pick(rc::Cpu& c, uint32_t depth, uint32_t if565, uint32_t if555) { return rgb565(c, depth) ? if565 : if555; }

// The item under the mouse, or -1 for none: the first of the items shown.
int32_t item_under_mouse(rc::Cpu& c, Place at) {
	for (int32_t k = 0; k < items; ++k) {
		if (!shown(c, k)) continue;
		const int32_t width = s32(civ3::call_method(c, civ3_surface_text_width, surface, {item_text(c, 0, k)}));
		if (under_mouse(c, at, k, width)) return k;
	}
	return -1;
}

} // namespace

// A click while the menu is shown, wherever the mouse is: the item under the
// mouse picked where it is the highlighted one, else highlighted, with its
// sound, and the menu drawn again.
CIV3_CDECL(main_menu_click) {
	const int32_t item = item_under_mouse(c, place(c));
	if (item == -1) return c.eax;
	civ3::MainScreen screen(c, globals::main_screen);
	if (item == screen.main_menu_line()) return civ3::call(c, civ3_main_menu_pick, {u32(item)});
	screen.main_menu_line() = item;
	civ3::call(c, civ3_play_sound_effect, {highlight_sound});
	return civ3::call(c, civ3_main_menu_draw);
}

// The menu shown until an item is picked (main_menu_choice, which the
// pick's keys and clicks set): the items' style and font, the highlighted
// line the menu last chose (the new game's top_menu), the menu drawn, then
// drawn again with the sound of a new item each time the mouse comes onto
// another, the messages pumped between.
CIV3_CDECL(main_menu_choose) {
	const Place at = place(c);
	civ3::call_method(c, civ3_surface_set_style0, surface, {pick(c, 0, 0x8000ffff, 0x80007fff), none, 2, 2});
	const uint32_t font = civ3::call_method(c, civ3_font_table_get, globals::font_table, {0x12, 0});
	civ3::call_method(c, civ3_surface_set_font, surface, {font, 0, 0, 0});
	int32_t hovered = item_under_mouse(c, at);
	civ3::MainScreen(c, globals::main_screen).main_menu_line() = civ3::the_new_game(c).top_menu();
	civ3::call(c, civ3_main_menu_draw);
	do {
		const int32_t now = item_under_mouse(c, at);
		if (now != hovered) {
			if (civ3::call(c, civ3_feedback_on)) civ3::call(c, civ3_feedback_play, {globals::str_mouseoverleft});
			civ3::call(c, civ3_main_menu_draw);
			hovered = now;
		}
		civ3::call(c, civ3_pump_messages_idle);
	} while (rd(c, globals::main_menu_choice) == -1);
	return c.eax;
}

// The pick of item `item`, or with -1 of the one under the mouse (none,
// -1, where it is on none): the menu drawn again and the pick's sound
// played. It leaves the pick in main_menu_choice, -1 for none.
CIV3_CDECL(main_menu_pick) {
	const int32_t item = s32(A(0));
	rc::wr32(c.mem, globals::main_menu_choice, u32(item));
	if (item == -1) {
		const Place at = place(c);
		int32_t hit = -1;
		for (int32_t k = 0; k < items && hit == -1; ++k) {
			if (!shown(c, k)) continue;
			const uint32_t text = item_text(c, 0, k);
			const int32_t width = s32(civ3::call_method(c, civ3_surface_text_width, surface, {text}));
			if (under_mouse(c, at, k, width)) {
				hit = k;
				rc::wr32(c.mem, globals::main_menu_choice, u32(k));
			}
		}
		if (hit == -1) return none;
	}
	civ3::call(c, civ3_main_menu_draw);
	return civ3::call(c, civ3_play_sound_effect, {pick_sound});
}

// The title drawn again with the menu: the title's background, the version
// and its remark at the bottom left, the copyright's four lines, and each
// item on its button, the one under the mouse lit, the highlighted line
// marked; then the screen presented. A text reader and a surface that it
// makes and destroys again, unused, stay at the original's places.
CIV3_CDECL(main_menu_draw) {
	constexpr uint32_t depth = 0x4fc;
	const uint32_t reader = c.esp - 0x4e0, unused = c.esp - 0x2c4;
	civ3::method_at(c, depth, civ3_text_reader_construct, reader);
	civ3::method_at(c, depth, civ3_text_reader_init, reader, {0x104});
	civ3::method_at(c, depth, civ3_surface_construct, unused);
	const Place at = place(c);
	const auto style = [&](uint32_t colour, uint32_t shadow, uint32_t dx, uint32_t dy) {
		civ3::method_at(c, depth, civ3_surface_set_style0, surface, {colour, shadow, dx, dy});
	};
	const auto font = [&](uint32_t size, uint32_t kind) {
		return civ3::method_at(c, depth, civ3_font_table_get, globals::font_table, {size, kind});
	};
	const auto length = [&](uint32_t s) { return u32(static_cast<int32_t>(std::strlen(civ3::ptr(c, s)))); };

	const Sprite title(c, globals::title_background_sprite);
	const int32_t width = rd(c, globals::screen_width), height = rd(c, globals::screen_height);
	civ3::method_at(c, depth, civ3_sprite_draw, title.addr,
	                {surface, u32((width - title.width()) / 2), u32((height - title.height()) / 2), 0});
	style(pick(c, depth, 0x8000ffff, 0x80007fff), none, 2, 2);

	// "<version> - <remark>", or the version alone.
	rc::wr8(c.mem, globals::version_line, 0);
	civ3::copy_str(c, globals::version_line, globals::version_text);
	if (rc::rd8(c.mem, globals::version_remark)) {
		civ3::copy_str(c, globals::version_line + length(globals::version_line), globals::str_dash);
		civ3::copy_str(c, globals::version_line + length(globals::version_line), globals::version_remark);
	}
	const int32_t bottom = rd(c, globals::screen_height) - 0xd;
	const uint32_t small = font(0xc, 0);
	civ3::method_at(c, depth, civ3_surface_draw_text_at, surface,
	                {small, globals::version_line, 1, u32(bottom), length(globals::version_line)});
	style(pick(c, depth, 0x8000ffff, 0x80007fff), none, 2, 2);

	{
		const int32_t x = rd(c, globals::screen_width) / 4;
		int32_t y = (rd(c, globals::screen_height) - title.height()) / 2 + 0x2c3;
		for (const uint32_t line : {civ3::labels::copyright_1, civ3::labels::copyright_2, civ3::labels::copyright_3,
		                            civ3::labels::copyright_4}) {
			const uint32_t f = font(0xa, 0);
			const uint32_t labels = rc::rd32(c.mem, globals::text_labels);
			const uint32_t text = civ3::method_at(c, depth, civ3_text_buffer_check_ptr, globals::text_buffer,
			                                      {rc::rd32(c.mem, labels + line)});
			y = s32(civ3::method_at(c, depth, civ3_surface_draw_text_lines, surface, {f, text, u32(x), u32(y), 0x400}));
		}
	}
	rgb565(c, depth);
	style(0x80000000, none, 2, 2);

	// The items: lit (the button's second state) under the mouse, marked
	// (its third) on the highlighted line.
	for (int32_t k = 0; k < items; ++k) {
		if (!shown(c, k)) continue;
		const uint32_t text = item_text(c, depth, k);
		const int32_t w = s32(civ3::method_at(c, depth, civ3_surface_text_width, surface, {text}));
		const int32_t top = s32(u32(at.top) + u32(k) * spacing);
		const uint32_t state = under_mouse(c, at, k, w)                                         ? 1
		                       : civ3::MainScreen(c, globals::main_screen).main_menu_line() == k ? 2
		                                                                                        : 0;
		civ3::method_at(c, depth, civ3_sprite_draw, globals::title_button_sprites + Sprite::size * state,
		                {surface, u32(at.left), u32(top), 0});
		const uint32_t shadow = pick(c, depth, 0x80002104, 0x80001084);
		const uint32_t colour = state == 1   ? pick(c, depth, 0x8000d69a, 0x80006b5a)
		                        : state == 2 ? pick(c, depth, 0x8000ffff, 0x80007fff)
		                                     : pick(c, depth, 0x8000b5b6, 0x80005ad6);
		style(colour, shadow, 1, 4);
		const uint32_t big = font(0x14, 1);
		if (text)
			civ3::method_at(c, depth, civ3_surface_draw_text_at, surface,
			                {big, text, u32(at.left + 0x2c), u32(top + 10), length(text)});
	}
	civ3::method_at(c, depth, civ3_window_present, globals::main_screen, {0});
	civ3::method_at(c, depth, civ3_surface_destruct, unused);
	rc::wr32(c.mem, reader, globals::text_reader_vtable);
	return civ3::method_at(c, depth, civ3_text_reader_base_destruct, reader);
}
