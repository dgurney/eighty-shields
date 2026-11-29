// The main menu over the title: its eleven items (the labels from
// main_menu_items, "Play Last World" first, shown only where the new game
// keeps a world seed), drawn on the title's buttons, and the pick of one.
// game_start shows it (main_menu_choose, with main_menu_shown set, the main
// screen's keys' and clicks' switch: Return picks the highlighted line,
// Escape the last item, Up and Down move the line, a click the item under
// the mouse) until a pick sets main_menu_choice.
#include "civ3/ui/front_end.h"
#include "civ3/engine/state.h"
#include "civ3/engine/startup.h"
#include "civ3/engine/text.h"
#include "civ3/engine/drawing.h"
#include "civ3/engine/sprites.h"
#include "civ3/game/audio.h"
#include "civ3/engine/files.h"
#include "civ3/engine/window.h"
#include "civ3/guest/bytes.h"
#include "civ3/game/scenario.h"
#include "civ3/guest/frame.h"
#include "civ3/ui/main_menu.h"
#include "civ3/source_literals.h"
#include "civ3/ui/source_literals.h"
#include "civ3/engine/flc.h"
#include "civ3/game/game.h"
#include "civ3/game/labels.h"
#include "civ3/guest/override.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/main_screen.h"
#include "civ3/ui/screen_fit.h"
#include "civ3/ui/state.h"
#include "civ3/game/state.h"

#include <cstring>

namespace {

using civ3::Sprite;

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
Place place() {
	return {(civ3::the_scenario().screen_width().get() - 0x400) / 2 + 0xbb, (civ3::the_scenario().screen_height().get() - 0x300) / 2 + 0x118};
}

bool shown(int32_t k) { return k != 0 || civ3::the_new_game().seed() != 0; }

civ3::gaddr<char> item_text(int32_t k) {
	const civ3::gaddr<const char> label = civ3::text_labels()[civ3::labels::main_menu_items / 4 + static_cast<uint32_t>(k)].get();
	return civ3::engine::text_buffer_check_ptr(civ3::the_text_buffer(), label);
}

// Whether the mouse is on item `k`, whose text is `width` wide: its button
// and its text, as high as the title's button.
bool under_mouse(Place at, int32_t k, int32_t width) {
	const civ3::MainScreen screen = civ3::the_main_screen();
	const int32_t x = screen.mouse_x(), y = screen.mouse_y();
	const int32_t top = static_cast<int32_t>(static_cast<uint32_t>(at.top) + static_cast<uint32_t>(k) * spacing);
	return x >= at.left && x < static_cast<int32_t>(static_cast<uint32_t>(width) + 0x40 + static_cast<uint32_t>(at.left)) && y >= top &&
	       y < static_cast<int32_t>(static_cast<uint32_t>(civ3::art_assets::title_button_sprites()[0].height()) + static_cast<uint32_t>(top));
}

// The menu's colours are RGB555's: the originals ask jgl's IsRGB565 (slot
// 0xb4) for each, even black, which answers 0 (jgl/include/jgl/surface.h,
// SurfaceFormat).

// The item under the mouse, or -1 for none: the first of the items shown.
int32_t item_under_mouse(Place at) {
	for (int32_t k = 0; k < items; ++k) {
		if (!shown(k)) continue;
		const int32_t width = static_cast<int32_t>(civ3::engine::surface_text_width(civ3::the_main_screen().surface(), item_text(k)));
		if (under_mouse(at, k, width)) return k;
	}
	return -1;
}

} // namespace

// A click while the menu is shown, wherever the mouse is: the item under the
// mouse picked where it is the highlighted one, else highlighted, with its
// sound, and the menu drawn again.
void civ3::ui::main_menu_click(int32_t, int32_t) {
	const int32_t item = item_under_mouse(place());
	if (item == -1) return;
	civ3::MainScreen screen = civ3::the_main_screen();
	if (item == screen.main_menu_line()) {
		civ3::ui::main_menu_pick(item);
		return;
	}
	screen.main_menu_line() = item;
	civ3::game::play_sound_effect(highlight_sound);
	civ3::ui::main_menu_draw();
}
// The menu shown until an item is picked (main_menu_choice, which the
// pick's keys and clicks set): the items' style and font, the highlighted
// line the menu last chose (the new game's top_menu), the menu drawn, then
// drawn again with the sound of a new item each time the mouse comes onto
// another, the messages pumped between.
void civ3::ui::main_menu_choose() {
	main_menu_style();
	int32_t hovered = item_under_mouse(place());
	civ3::the_main_screen().main_menu_line() = civ3::the_new_game().top_menu();
	civ3::ui::main_menu_draw();
	do {
		// A new resolution taken while the menu waits; the original keeps
		// place() from before the loop, which is the same while the screen's
		// size does not change.
		civ3::ui::screen_fit_at_menu();
		const int32_t now = item_under_mouse(place());
		if (now != hovered) {
			if (civ3::engine::feedback_on())
				civ3::engine::feedback_play(::civ3::source_literals::str_mouseoverleft.ptr());
			civ3::ui::main_menu_draw();
			hovered = now;
		}
		civ3::engine::pump_messages_idle();
	} while (::civ3::main_menu_choice().get() == -1);
}
void civ3::ui::main_menu_style() {
	civ3::engine::surface_set_style0(civ3::the_main_screen().surface(), 0x80007fff, none, 2, 2);
	const civ3::DrawingFont font = civ3::engine::font_table_get(civ3::font_table(), 0x12, 0);
	civ3::engine::surface_set_font(civ3::the_main_screen().surface(), font, civ3::DrawingFont::none(), civ3::DrawingFont::none(), civ3::DrawingFont::none());
}
// The pick of item `item`, or with -1 of the one under the mouse (none,
// -1, where it is on none): the menu drawn again and the pick's sound
// played. It leaves the pick in main_menu_choice, -1 for none.
uint32_t civ3::ui::main_menu_pick(int32_t item) {
	::civ3::main_menu_choice() = item;
	if (item == -1) {
		const Place at = place();
		int32_t hit = -1;
		for (int32_t k = 0; k < items && hit == -1; ++k) {
			if (!shown(k)) continue;
			const civ3::gaddr<char> text = item_text(k);
			const int32_t width = static_cast<int32_t>(civ3::engine::surface_text_width(civ3::the_main_screen().surface(), text));
			if (under_mouse(at, k, width)) {
				hit = k;
				::civ3::main_menu_choice() = k;
			}
		}
		if (hit == -1) return none;
	}
	civ3::ui::main_menu_draw();
	return civ3::game::play_sound_effect(pick_sound);
}
// The title drawn again with the menu: the title's background, the version
// and its remark at the bottom left, the copyright's four lines, and each
// item on its button, the one under the mouse lit, the highlighted line
// marked; then the screen presented. A text reader and a surface that it
// makes and destroys again, unused, stay at the original's places.
uint32_t civ3::ui::main_menu_draw() {

	civ3::storage_t<TextReader> reader_storage{};
	const TextReader reader = civ3::local_view<TextReader>(reader_storage);
	civ3::storage_t<Surface> unused_storage{};
	const Surface unused = civ3::local_view<Surface>(unused_storage);
	civ3::engine::text_reader_construct(reader);
	civ3::engine::text_reader_init(reader, 0x104);
	civ3::engine::surface_construct(unused);
	const Place at = place();
	const auto style = [&](uint32_t colour, uint32_t shadow, uint32_t dx, uint32_t dy) {
		civ3::engine::surface_set_style0(civ3::the_main_screen().surface(), colour, shadow, dx, dy);
	};
	const auto font = [&](uint32_t size, uint32_t kind) {
		return civ3::engine::font_table_get(civ3::font_table(), static_cast<int32_t>(size), static_cast<int32_t>(kind));
	};
	const auto length = [&](gaddr<char> s) { return static_cast<uint32_t>(static_cast<int32_t>(::civ3::Bytes(s).str().size())); };

	const Sprite title = ::civ3::title_background_sprite();
	const int32_t width = civ3::the_scenario().screen_width().get(), height = civ3::the_scenario().screen_height().get();
	civ3::engine::sprite_draw(title, civ3::the_main_screen().surface(), static_cast<uint32_t>((width - title.width()) / 2), static_cast<uint32_t>((height - title.height()) / 2), civ3::Palette::none());
	style(0x80007fff, none, 2, 2);

	// "<version> - <remark>", or the version alone, plus the remaster suffix outside deterministic mode.
	const int32_t version_len = civ3::ui::format_version_line();
	const int32_t bottom = civ3::the_scenario().screen_height().get() - 0xd;
	const civ3::DrawingFont small = font(0xc, 0);
	civ3::engine::surface_draw_text_at(civ3::the_main_screen().surface(), small, ::civ3::version_line().ptr(), 1, static_cast<uint32_t>(bottom), version_len);
	style(0x80007fff, none, 2, 2);

	{
		// The original (0x0054f01c) takes a quarter of the screen's width,
		// which on its only title screen, 1024 wide, is a quarter of the
		// title's. On a wider screen that quarter falls left of the title's
		// and puts the lines, centred in 0x400, over the items, so here it
		// is the title's, centred as place() centres the items.
		const int32_t x = (civ3::the_scenario().screen_width().get() - 0x400) / 2 + 0x400 / 4;
		int32_t y = (civ3::the_scenario().screen_height().get() - title.height()) / 2 + 0x2c3;
		for (const uint32_t line : {civ3::labels::copyright_1, civ3::labels::copyright_2, civ3::labels::copyright_3,
		                            civ3::labels::copyright_4}) {
			const civ3::DrawingFont f = font(0xa, 0);
			const civ3::gaddr<char> text = civ3::engine::text_buffer_check_ptr(civ3::the_text_buffer(), civ3::text_labels()[line / 4].get());
			y = static_cast<int32_t>(civ3::engine::surface_draw_text_lines(civ3::the_main_screen().surface(), f, text, x, y, 0x400));
		}
	}
	style(0x80000000, none, 2, 2);

	// The items: lit (the button's second state) under the mouse, marked
	// (its third) on the highlighted line.
	for (int32_t k = 0; k < items; ++k) {
		if (!shown(k)) continue;
		const civ3::gaddr<char> text = item_text(k);
		const int32_t w = static_cast<int32_t>(civ3::engine::surface_text_width(civ3::the_main_screen().surface(), text));
		const int32_t top = static_cast<int32_t>(static_cast<uint32_t>(at.top) + static_cast<uint32_t>(k) * spacing);
		const uint32_t state = under_mouse(at, k, w)                                         ? 1
		                       : civ3::the_main_screen().main_menu_line() == k ? 2
		                                                                                        : 0;
		civ3::engine::sprite_draw(civ3::art_assets::title_button_sprites()[state], civ3::the_main_screen().surface(), static_cast<uint32_t>(at.left), static_cast<uint32_t>(top), civ3::Palette::none());
		const uint32_t shadow = 0x80001084;
		const uint32_t colour = state == 1   ? 0x80006b5a
		                        : state == 2 ? 0x80007fff
		                                     : 0x80005ad6;
		style(colour, shadow, 1, 4);
		const civ3::DrawingFont big = font(0x14, 1);
		if (text)
			civ3::engine::surface_draw_text_at(civ3::the_main_screen().surface(), big, text, static_cast<uint32_t>(at.left + 0x2c), static_cast<uint32_t>(top + 10), static_cast<int32_t>(length(text)));
	}
	civ3::engine::window_present(civ3::the_main_screen().as<civ3::Form>(), 0);
	civ3::engine::surface_destruct(unused);
	reader.vtable() = CIV3_VTABLE(text_reader_vtable);
	return civ3::engine::text_reader_base_destruct(reader);
}
