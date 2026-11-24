// The main menu over the title: its eleven items (the labels from
// main_menu_items, "Play Last World" first, shown only where the new game
// keeps a world seed), drawn on the title's buttons, and the pick of one.
// game_start shows it (main_menu_choose, with main_menu_shown set, the main
// screen's keys' and clicks' switch: Return picks the highlighted line,
// Escape the last item, Up and Down move the line, a click the item under
// the mouse) until a pick sets main_menu_choice.
#include "civ3/ui/front_end.h"
#include "civ3/engine/native/feedback.h"
#include "civ3/engine/native/text_alignment.h"
#include "civ3/engine/native/text_markup.h"
#include "civ3/engine/native/drawing.h"
#include "civ3/engine/native/sprites.h"
#include "civ3/engine/native/surface.h"
#include "civ3/game/audio.h"
#include "civ3/engine/native/files.h"
#include "civ3/engine/native/fonts.h"
#include "civ3/engine/native/message_pump.h"
#include "civ3/engine/native/text_fields.h"
#include "civ3/engine/native/window_redraw.h"
#include "civ3/guest/bytes.h"
#include "civ3/engine/files.h"
#include "civ3/game/scenario.h"
#include "civ3/guest/frame.h"
#include "civ3/ui/native/main_menu.h"
#include "civ3/source_literals.h"
#include "civ3/ui/source_literals.h"
#include "civ3/engine/flc.h"
#include "civ3/game/game.h"
#include "civ3/game/labels.h"
#include "civ3/guest/override.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/main_screen.h"

#include <cstring>


namespace {

using civ3::Sprite;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t s32(uint32_t v) { return static_cast<int32_t>(v); }

constexpr int32_t items = 11, spacing = 0x2a;
constexpr uint32_t none = 0xffffffff;
// The sound a pick plays.
constexpr uint32_t pick_sound = 0x1e;
// The sound of a click that highlights an item.
constexpr uint32_t highlight_sound = 0x1b;


// The items' column: its left and the first item's top, on a screen of any
// size centred as on the title's 1024 by 768.
struct Place {
	int32_t left, top;
};
Place place(const rc::Cpu& c) {
	return {(civ3::the_scenario(c).screen_width().get() - 0x400) / 2 + 0xbb, (civ3::the_scenario(c).screen_height().get() - 0x300) / 2 + 0x118};
}

bool shown(const rc::Cpu& c, int32_t k) { return k != 0 || civ3::the_new_game(c).seed() != 0; }

uint32_t item_text(rc::Cpu& c, uint32_t depth, int32_t k) {
	const uint32_t label = civ3::text_labels(c)[civ3::labels::main_menu_items / 4 + u32(k)].get();
	return civ3::direct_at<civ3::engine::text_buffer_check_ptr>(c, depth,
		civ3::StringPool(c, civ3::the_text_buffer(c).addr), label).addr;
}

// Whether the mouse is on item `k`, whose text is `width` wide: its button
// and its text, as high as the title's button.
bool under_mouse(const rc::Cpu& c, Place at, int32_t k, int32_t width) {
	const civ3::MainScreen screen = civ3::the_main_screen(c);
	const int32_t x = screen.mouse_x(), y = screen.mouse_y();
	const int32_t top = s32(u32(at.top) + u32(k) * spacing);
	return x >= at.left && x < s32(u32(width) + 0x40 + u32(at.left)) && y >= top &&
	       y < s32(u32(::civ3::title_button_sprites(c)[0].height()) + u32(top));
}

// The menu's colours are RGB555's: the originals ask jgl's IsRGB565 (slot
// 0xb4) for each, even black, which answers 0 (jgl/include/jgl/surface.h,
// SurfaceFormat).

// The item under the mouse, or -1 for none: the first of the items shown.
int32_t item_under_mouse(rc::Cpu& c, Place at) {
	for (int32_t k = 0; k < items; ++k) {
		if (!shown(c, k)) continue;
		const int32_t width = s32(civ3::direct<civ3::engine::surface_text_width>(c,
			civ3::Surface(c, civ3::the_main_screen(c).surface().addr), item_text(c, 0, k)));
		if (under_mouse(c, at, k, width)) return k;
	}
	return -1;
}

} // namespace

// A click while the menu is shown, wherever the mouse is: the item under the
// mouse picked where it is the highlighted one, else highlighted, with its
// sound, and the menu drawn again.
void civ3::ui::main_menu_click(rc::Cpu& c, int32_t, int32_t) {
	const int32_t item = item_under_mouse(c, place(c));
	if (item == -1) return;
	civ3::MainScreen screen = civ3::the_main_screen(c);
	if (item == screen.main_menu_line()) {
		civ3::direct<civ3::ui::main_menu_pick>(c, item);
		return;
	}
	screen.main_menu_line() = item;
	civ3::direct<civ3::game::play_sound_effect>(c, highlight_sound);
	civ3::direct<civ3::ui::main_menu_draw>(c);
}
CIV3_ADAPTER(main_menu_click, civ3::ui::main_menu_click);

// The menu shown until an item is picked (main_menu_choice, which the
// pick's keys and clicks set): the items' style and font, the highlighted
// line the menu last chose (the new game's top_menu), the menu drawn, then
// drawn again with the sound of a new item each time the mouse comes onto
// another, the messages pumped between.
void civ3::ui::main_menu_choose(rc::Cpu& c) {
	const Place at = place(c);
	civ3::direct<civ3::engine::surface_set_style0>(c, civ3::Surface(c, civ3::the_main_screen(c).surface().addr),
		0x80007fff, none, 2, 2);
	const uint32_t font = civ3::direct<civ3::engine::font_table_get>(c,
		font_table(c), 0x12, 0);
	civ3::direct<civ3::engine::surface_set_font>(c, civ3::Surface(c, civ3::the_main_screen(c).surface().addr),
		civ3::DrawingFont(c, font), civ3::DrawingFont(c, 0), civ3::DrawingFont(c, 0), civ3::DrawingFont(c, 0));
	int32_t hovered = item_under_mouse(c, at);
	civ3::the_main_screen(c).main_menu_line() = civ3::the_new_game(c).top_menu();
	civ3::direct<civ3::ui::main_menu_draw>(c);
	do {
		const int32_t now = item_under_mouse(c, at);
		if (now != hovered) {
			if (civ3::direct<civ3::engine::feedback_on>(c))
				civ3::direct<civ3::engine::feedback_play>(c, ::civ3::source_literals::str_mouseoverleft.ptr());
			civ3::direct<civ3::ui::main_menu_draw>(c);
			hovered = now;
		}
		civ3::direct<civ3::engine::pump_messages_idle>(c);
	} while (::civ3::main_menu_choice(c).get() == -1);
}
CIV3_ADAPTER(main_menu_choose, civ3::ui::main_menu_choose);

// The pick of item `item`, or with -1 of the one under the mouse (none,
// -1, where it is on none): the menu drawn again and the pick's sound
// played. It leaves the pick in main_menu_choice, -1 for none.
uint32_t civ3::ui::main_menu_pick(rc::Cpu& c, int32_t item) {
	::civ3::main_menu_choice(c) = item;
	if (item == -1) {
		const Place at = place(c);
		int32_t hit = -1;
		for (int32_t k = 0; k < items && hit == -1; ++k) {
			if (!shown(c, k)) continue;
			const uint32_t text = item_text(c, 0, k);
			const int32_t width = s32(civ3::direct<civ3::engine::surface_text_width>(c,
				civ3::Surface(c, civ3::the_main_screen(c).surface().addr), text));
			if (under_mouse(c, at, k, width)) {
				hit = k;
				::civ3::main_menu_choice(c) = k;
			}
		}
		if (hit == -1) return none;
	}
	civ3::direct<civ3::ui::main_menu_draw>(c);
	return civ3::direct<civ3::game::play_sound_effect>(c, pick_sound);
}
CIV3_ADAPTER(main_menu_pick, civ3::ui::main_menu_pick);

// The title drawn again with the menu: the title's background, the version
// and its remark at the bottom left, the copyright's four lines, and each
// item on its button, the one under the mouse lit, the highlighted line
// marked; then the screen presented. A text reader and a surface that it
// makes and destroys again, unused, stay at the original's places.
uint32_t civ3::ui::main_menu_draw(rc::Cpu& c) {
	constexpr uint32_t depth = 0x4fc;
	const Frame frame(c);
	const TextReader reader = frame.local<TextReader>(0x4e0);
	const Surface unused = frame.local<Surface>(0x2c4);
	civ3::direct_at<civ3::engine::text_reader_construct>(c, depth, civ3::TextReader(c, reader.addr));
	civ3::direct_at<civ3::engine::text_reader_init>(c, depth, civ3::TextReader(c, reader.addr), 0x104);
	civ3::direct_at<civ3::engine::surface_construct>(c, depth, civ3::Surface(c, unused.addr));
	const Place at = place(c);
	const auto style = [&](uint32_t colour, uint32_t shadow, uint32_t dx, uint32_t dy) {
		civ3::direct_at<civ3::engine::surface_set_style0>(c, depth,
			civ3::Surface(c, civ3::the_main_screen(c).surface().addr), colour, shadow, dx, dy);
	};
	const auto font = [&](uint32_t size, uint32_t kind) {
		return civ3::direct_at<civ3::engine::font_table_get>(c, depth,
			font_table(c), static_cast<int32_t>(size), static_cast<int32_t>(kind));
	};
	const auto length = [&](uint32_t s) { return u32(static_cast<int32_t>(::civ3::Bytes(c, s).str().size())); };

	const Sprite title = ::civ3::title_background_sprite(c);
	const int32_t width = civ3::the_scenario(c).screen_width().get(), height = civ3::the_scenario(c).screen_height().get();
	civ3::direct_at<civ3::engine::sprite_draw>(c, depth, civ3::Sprite(c, title.addr),
		civ3::Surface(c, civ3::the_main_screen(c).surface().addr), u32((width - title.width()) / 2),
		u32((height - title.height()) / 2), civ3::Palette(c, 0));
	style(0x80007fff, none, 2, 2);

	// "<version> - <remark>", or the version alone.
	::civ3::version_line(c).bytes()[0] = 0;
	::civ3::Bytes(c, ::civ3::version_line(c).addr).strcpy(::civ3::Bytes(c, ::civ3::version_text(c).addr));
	if (::civ3::version_remark(c).bytes()[0].get()) {
		::civ3::Bytes(c, ::civ3::version_line(c).addr + length(::civ3::version_line(c).addr)).strcpy(::civ3::Bytes(c, ::civ3::source_literals::str_dash.ptr().addr));
		::civ3::Bytes(c, ::civ3::version_line(c).addr + length(::civ3::version_line(c).addr)).strcpy(::civ3::Bytes(c, ::civ3::version_remark(c).addr));
	}
	const int32_t bottom = civ3::the_scenario(c).screen_height().get() - 0xd;
	const uint32_t small = font(0xc, 0);
	civ3::direct_at<civ3::engine::surface_draw_text_at>(c, depth,
		civ3::Surface(c, civ3::the_main_screen(c).surface().addr), civ3::DrawingFont(c, small),
		::civ3::version_line(c).addr, 1, u32(bottom), static_cast<int32_t>(length(::civ3::version_line(c).addr)));
	style(0x80007fff, none, 2, 2);

	{
		const int32_t x = civ3::the_scenario(c).screen_width().get() / 4;
		int32_t y = (civ3::the_scenario(c).screen_height().get() - title.height()) / 2 + 0x2c3;
		for (const uint32_t line : {civ3::labels::copyright_1, civ3::labels::copyright_2, civ3::labels::copyright_3,
		                            civ3::labels::copyright_4}) {
			const uint32_t f = font(0xa, 0);
			const uint32_t text = civ3::direct_at<civ3::engine::text_buffer_check_ptr>(c, depth,
				civ3::StringPool(c, civ3::the_text_buffer(c).addr), civ3::text_labels(c)[line / 4].get()).addr;
			y = s32(civ3::direct_at<civ3::engine::surface_draw_text_lines>(c, depth,
				civ3::Surface(c, civ3::the_main_screen(c).surface().addr), civ3::DrawingFont(c, f), text, x, y,
				0x400));
		}
	}
	style(0x80000000, none, 2, 2);

	// The items: lit (the button's second state) under the mouse, marked
	// (its third) on the highlighted line.
	for (int32_t k = 0; k < items; ++k) {
		if (!shown(c, k)) continue;
		const uint32_t text = item_text(c, depth, k);
		const int32_t w = s32(civ3::direct_at<civ3::engine::surface_text_width>(c, depth,
			civ3::Surface(c, civ3::the_main_screen(c).surface().addr), text));
		const int32_t top = s32(u32(at.top) + u32(k) * spacing);
		const uint32_t state = under_mouse(c, at, k, w)                                         ? 1
		                       : civ3::the_main_screen(c).main_menu_line() == k ? 2
		                                                                                        : 0;
		civ3::direct_at<civ3::engine::sprite_draw>(c, depth,
			civ3::Sprite(c, ::civ3::title_button_sprites(c)[state].addr),
			civ3::Surface(c, civ3::the_main_screen(c).surface().addr), u32(at.left), u32(top), civ3::Palette(c, 0));
		const uint32_t shadow = 0x80001084;
		const uint32_t colour = state == 1   ? 0x80006b5a
		                        : state == 2 ? 0x80007fff
		                                     : 0x80005ad6;
		style(colour, shadow, 1, 4);
		const uint32_t big = font(0x14, 1);
		if (text)
			civ3::direct_at<civ3::engine::surface_draw_text_at>(c, depth,
				civ3::Surface(c, civ3::the_main_screen(c).surface().addr), civ3::DrawingFont(c, big), text,
				u32(at.left + 0x2c), u32(top + 10), static_cast<int32_t>(length(text)));
	}
	civ3::direct_at<civ3::engine::window_present>(c, depth, civ3::Form(c, civ3::the_main_screen(c).addr), 0);
	civ3::direct_at<civ3::engine::surface_destruct>(c, depth, civ3::Surface(c, unused.addr));
	reader.vtable() = CIV3_VTABLE(text_reader_vtable);
	return civ3::direct_at<civ3::engine::text_reader_base_destruct>(c, depth, civ3::TextReader(c, reader.addr));
}
CIV3_ADAPTER(main_menu_draw, civ3::ui::main_menu_draw);
