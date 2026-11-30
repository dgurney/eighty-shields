#include "civ3/ui/wonder_splash.h"
#include "civ3/engine/state.h"
// The wonders screen and the wonder splash (civ3/include/civ3/ui/advisor_wonders.h).

#include "civ3/engine/window_graphics.h"
#include "civ3/ui/ui_styles.h"
#include "civ3/engine/flc.h"
#include "civ3/image_strings.h"
#include "civ3/engine/files.h"
#include "civ3/engine/drawing.h"
#include "civ3/engine/text.h"
#include "civ3/engine/window.h"
#include "civ3/ui/scroll_bar.h"
#include "civ3/engine/sprites.h"
#include "civ3/net/multiplayer.h"
#include "civ3/game/labels.h"
#include "civ3/ui/main_screen.h"
#include "civ3/source_literals.h"
#include "civ3/game/player.h"
#include "civ3/ui/civilopedia.h"
#include "civ3/ui/context_menu.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/interface_art.h"
#include "civ3/guest/override.h"

namespace {
namespace source_literals {

CIV3_STRING(str_art_wonders_background, "art\\Advisors\\wonders_background.pcx");
CIV3_STRING(str_art_wonders_box, "art\\Advisors\\WondersBox.pcx");
CIV3_STRING(str_art_wonders_box_overlay, "art\\Advisors\\WondersBoxOverlay.pcx");
CIV3_STRING(str_wonder_win, "WONDER_WIN");

} // namespace source_literals
} // namespace

#include "platform/timer.h"
#include "platform/window.h"
#include "platform/cp1252.h"
#include "civ3/ui/advisor_wonders.h"

#include <cstring>

#include "civ3/crt/runtime.h"
#include "civ3/crt/strings.h"
#include "civ3/game/biq/building.h"
#include "civ3/game/city.h"
#include "civ3/game/game.h"
#include "civ3/game/paths.h"
#include "civ3/game/scenario.h"
#include "civ3/ui/art_assets.h"
#include "civ3/ui/screen_lifetimes.h"
#include "civ3/text.h"
#include "civ3/guest/global.h"
#include "civ3/ui/front_end.h"
#include "civ3/ui/popup.h"
#include "civ3/ui/state.h"
#include "civ3/game/state.h"

namespace civ3::ui {

namespace {

enum WonderLabel : uint32_t { title, owner_label, year_label, city_label, builder_label };

// The game's preference for the hand cursor over what the Civilopedia has a
// page of [guess], and the arrow.
constexpr uint32_t hand_preference = 0x80000;
constexpr uint32_t arrow_cursor = 0x7f00;

constexpr uint32_t black = 0x80000000;

// The colours are RGB555's: the originals ask jgl's IsRGB565 (slot 0xb4) for
// each, even black, which answers 0 (jgl/include/jgl/surface.h,
// SurfaceFormat).

// The last first page: two rows across, six to a page.
int32_t last_page(int32_t count) { return (count - 7) / 2 + 1; }

// The first of the page's boxes that holds a place, or -1.
int32_t row_at(WondersScreen* screen, int32_t x, int32_t y) {
	for (uint32_t k = 0; k < 6; ++k) {
		UiRect* box = &screen->boxes[k];
		if (x >= box->left && x <= box->right && y <= box->bottom && y >= box->top)
			return static_cast<int32_t>(k);
	}
	return -1;
}

void close_screen(Form* self) {
	self->end_modal();
	self->close();
	civ3::engine::form_reset(self);
}

void set_font(Surface* surface, DrawingFont* font) {
	civ3::engine::surface_set_font(surface, font, nullptr, nullptr, nullptr);
}

void set_style(Surface* surface, uint32_t color) {
	civ3::engine::surface_set_style0(surface, color, static_cast<uint32_t>(-1), 2, 2);
}

} // namespace

bool player_building_wonder(Player* p, int32_t building) {
	IdList* cities = &the_city_list();
	for (int32_t id = 0; id <= cities->last; ++id) {
		City* at = static_cast<City*>(cities->object(id));
		if (!at) continue;
		City* city = at;
		if (city->owner == static_cast<uint32_t>(p->id) && city->order.type == 1 && city->order.id == building) return true;
	}
	return false;
}

} // namespace civ3::ui

// The splash's paint: its picture, tinted while it fades in and marked done
// once it has, its text and its name, in a grey that darkens as it fades in.
void civ3::WonderSplash::paint() {
	Form* self = this;
	WonderSplash* splash = static_cast<WonderSplash*>(self);
	Surface* surface = self;
	engine::WindowSurface* jgl_surface = static_cast<engine::WindowSurface*>(surface->jgl_surface);
	engine::form_clear(self, jgl_surface ? jgl_surface->get_clear_colour() : 0xff);
	civ3::engine::sprite_draw(splash->background, surface, 0, 0, nullptr);
	engine::form_fill_area(self, &splash->movie, ui::black);
	const uint32_t left = static_cast<uint32_t>(splash->movie.left), top = static_cast<uint32_t>(splash->movie.top);
	if (splash->fade == 1.0f)
		civ3::engine::sprite_draw_direct(splash->picture, surface, left, top, nullptr);
	else
		civ3::engine::sprite_draw_tinted(splash->picture, surface, left, top, std::bit_cast<uint32_t>(splash->fade), nullptr, 0);
	if (splash->fade >= 1.0f) {
		splash->fade = 1.0f;
		splash->faded = 1;
	}
	ui::set_font(surface, civ3::ui::font_get(0x10, 0));
	ui::set_style(surface, ui::black);
	engine::surface_draw_wrapped_at(surface, static_cast<const char*>(splash->text.ptr()), 0x133, 0x21f, 0x154);
	civ3::temp_str()[0] = 0;
	ui::set_font(surface, civ3::ui::font_get(0x18, 0));
	civ3::temp_append(civ3::scenario::building(splash->building)->name.ptr());
	// From white as it starts to black as it has faded in.
	uint32_t level = 0;
	if (!splash->faded) {
		const double fade = static_cast<double>(splash->fade);
		level = static_cast<uint32_t>(civ3::ftol(255.0 - fade * 255.0)) & 0xff;
	}
	const uint32_t five = level >> 3;
	const uint32_t color = ui::black | five << 10 | five << 5 | five;
	ui::set_style(surface, color);
	engine::surface_draw_text_centered(surface, static_cast<const char*>(temp_str().ptr()), 0x14e, 0x1bc, 0x161, static_cast<int32_t>(civ3::temp_str().size()));
}

namespace civ3::ui {

// The screen's paint: its background, title and the page of rows.
void WondersScreen::paint() {
	Form* self = this;
	WondersScreen* screen = static_cast<WondersScreen*>(self);
	// The title's box, whose address the drawing is passed, where the
	// original's frame has it.
	Surface* surface = self;
	Clip box_storage{};
	Clip* box = &box_storage;
	civ3::engine::opengl_init(&the_line_renderer(), surface);
	civ3::engine::sprite_draw(&screen->background, surface, 0, 0, nullptr);
	DrawingFont* font = civ3::ui::font_get(0x18, 0);
	civ3::engine::surface_set_font(surface, font, nullptr, nullptr, nullptr);
	civ3::engine::surface_set_style0(surface, black, static_cast<uint32_t>(-1), 2, 2);
	civ3::temp_str()[0] = 0;
	civ3::temp_append(screen->labels[WonderLabel::title].ptr());
	civ3::engine::text_spread(civ3::temp_str().ptr(), 0x104, 0x20, 2);
	box->left = 0xf7;
	box->top = 0x15;
	box->right = 0x309;
	box->bottom = 0x2f;
	engine::surface_draw_text_in_rect(surface, static_cast<const char*>(temp_str().ptr()), box, static_cast<int32_t>(civ3::temp_str().size()));
	fill();
	const int32_t count = screen->count;
	ScrollBar* bar = &screen->scroll;
	if (count > 6) {
		bar->set_range(0, last_page(count));
		bar->set_position(screen->top);
		bar->open(0);
	} else {
		bar->close();
	}
}

void WondersScreen::fill() {
	Form* self = this;
	WondersScreen* screen = static_cast<WondersScreen*>(self);
	screen->count = 0;
	for (uint32_t k = 0; k < 6; ++k) screen->shown[k] = -1;
	uint32_t shown = 0;
	const auto row = [&](int32_t p, int32_t b, uint32_t building_it) {
		const int32_t top = screen->top, count = screen->count;
		if (count >= top + top && count < top + top + 6) {
			draw_row(p, b, building_it);
			screen->shown[static_cast<int32_t>(shown++)] = b;
		}
		screen->count += 1;
	};
	for (int32_t b = 0; b < civ3::the_scenario().building_count; ++b) {
		if (!(civ3::scenario::building(b)->characteristics & biq::Building::wonder)) continue;
		for (int32_t p = 0; p < 32; ++p) {
			Player* who = player(p);
			if (!(the_game().player_bits & (1u << (who->id & 31)))) continue;
			if (who->has_wonder(b)) row(p, b, 0);
			if (!player_building_wonder(who, b)) continue;
			const int32_t me = civ3::the_main_screen().screen_player;
			if (me == p || (player(me)->contact[p] & 1)) row(p, b, 1);
		}
	}
}

void WondersScreen::draw_row(int32_t player_id, int32_t building, uint32_t building_it) {
	Form* self = this;
	WondersScreen* screen = static_cast<WondersScreen*>(self);
	// The picture's surface and sprite, and the box of the player's colour,
	// whose addresses the calls are passed, where the original's frame has
	// them; the calls go below them.
	Surface* surface = self;

	Surface picture_storage{};
	Surface* picture = &picture_storage;
	Sprite sprite_storage{};
	Sprite* sprite = &sprite_storage;
	Clip box_storage{};
	Clip* box = &box_storage;
	const int32_t count = screen->count;
	const int32_t y = 202 * (count / 2 - screen->top);
	const int32_t x = count % 2 ? 0x192 : 0;
	const auto draw = [&](Sprite* what, int32_t at_x, int32_t at_y) {
		civ3::engine::sprite_draw(what, surface, static_cast<uint32_t>(at_x), static_cast<uint32_t>(at_y), nullptr);
	};
	const auto draw_line = [&](int32_t x0, int32_t y0, int32_t x1, int32_t y1) {
		civ3::engine::opengl_draw_line(&the_line_renderer(), x0, y0, x1, y1);
	};
	const auto font_of = [&](uint32_t size, uint32_t bold) { return civ3::ui::font_get(size, bold); };
	civ3::engine::surface_construct(picture);
	civ3::engine::sprite_construct(sprite);
	box->left = x + 0x7c;
	box->top = y + 0x6f;
	box->right = x + 0x7c + 0x14e;
	box->bottom = y + 0x6f + 0xa9;
	draw(&screen->row_back, x + 0x68, y + 0x64);
	Player* who = player(player_id);
	const uint32_t color = who->civ_color();
	if (JglSurface* jgl_surface = surface->jgl_surface)
		jgl_surface->tint(box, static_cast<int32_t>(color), 0x32);
	draw(&screen->row_front, x + 0x68, y + 0x64);
	// The player's civilization's head, by its era.
	civ3::engine::sprite_draw_scaled(&art_assets::leader_pictures()[static_cast<int32_t>(3 * (static_cast<uint32_t>(who->era) + 4 * static_cast<uint32_t>(who->race)))], surface, static_cast<uint32_t>(x + 0x18a), static_cast<uint32_t>(y + 0x75), 1, 1, 2, nullptr);
	const char* const art_name = the_improvement_art()[building].path(player_id, true);
	char* const path =
	    civ3::the_scenario().resolve(art_name, true);
	const int32_t art_x = x + 0x83, art_y = y + 0x94;
	if (!civ3::engine::pcx_read(picture, path, nullptr, 0, 0x100, 2)) {
		civ3::engine::sprite_from_surface(sprite, picture, 0, 0, 0x80, 0x80, 1, 1);
		draw(sprite, art_x, art_y);
		civ3::engine::surface_release(picture);
	}
	civ3::engine::opengl_set_opacity(&the_line_renderer(), 0xff);
	civ3::engine::opengl_set_color(&the_line_renderer(), black);
	civ3::engine::opengl_set_line_width(&the_line_renderer(), 1);
	draw_line(art_x - 1, art_y, art_x + 0x81, art_y);
	draw_line(art_x, art_y, art_x, art_y + 0x80);
	draw_line(art_x - 1, art_y + 0x80, art_x + 0x7f, art_y + 0x80);
	draw_line(art_x + 0x80, art_y, art_x + 0x80, art_y + 0x80);
	civ3::engine::surface_set_style0(surface, black, static_cast<uint32_t>(-1), 2, 2);
	DrawingFont* big = font_of(0x10, 1);
	civ3::temp_str()[0] = 0;
	civ3::temp_append(civ3::scenario::building(building)->name.ptr());
	engine::surface_draw_text_centered_in(surface, big, static_cast<const char*>(temp_str().ptr()), static_cast<uint32_t>(x + 0x68), static_cast<uint32_t>(y + 0x7c), 0x172, static_cast<int32_t>(civ3::temp_str().size()));
	const int32_t text_x = x + 0x118;
	int32_t text_y = y + 0xba;
	civ3::temp_str()[0] = 0;
	// The player's city that builds or has it. Without one, the last slot's
	// city, whoever's, as the original's register holds it on leaving its walk.
	// The list is never empty here: the fill draws a row only for a city it
	// found. The original then keeps the player in that register.
	IdList* list = &the_city_list();
	City* at = nullptr;
	for (int32_t id = 0; id <= list->last; ++id) {
		at = static_cast<City*>(list->object(id));
		if (!at) continue;
		City* city = at;
		if (city->owner != static_cast<uint32_t>(player_id)) continue;
		if (city->order.type == 1 && city->order.id == building) break;
		if (city->has_improvement(building, true)) break;
	}
	City* city = at;
	DrawingFont* small = font_of(0xc, 0);
	if (city->has_improvement(building, true)) {
		civ3::temp_append(screen->labels[owner_label].ptr());
		civ3::temp_append(::civ3::source_literals::str_space.ptr());
		civ3::temp_append(who->civ_noun());
		engine::surface_draw_text_at(surface, small, static_cast<const char*>(temp_str().ptr()), static_cast<uint32_t>(text_x), static_cast<uint32_t>(text_y), static_cast<int32_t>(civ3::temp_str().size()));
	}
	text_y += 0x19;
	civ3::temp_str()[0] = 0;
	if (!static_cast<uint8_t>(building_it)) {
		// The year it was built in, and BC or AD.
		civ3::temp_append(screen->labels[year_label].ptr());
		civ3::temp_append(::civ3::source_literals::str_space.ptr());
		const int32_t year = city->buildings.entries[building].year;
		crt::write_decimal(civ3::temp_str().ptr() + static_cast<int32_t>(civ3::temp_str().size()), year < 0 ? static_cast<int32_t>(0u - static_cast<uint32_t>(year)) : year);
		civ3::temp_append(::civ3::source_literals::str_space.ptr());
		civ3::temp_append(civ3::engine::text_buffer_check_ptr(&civ3::the_text_buffer(), text_labels()[(year < 0 ? 0x4a8 : 0x4ac) / sizeof(uint32_t)]));
		civ3::engine::surface_set_font(surface, small, nullptr, nullptr, nullptr);
		engine::surface_draw_wrapped_at(surface, static_cast<const char*>(temp_str().ptr()), text_x, text_y, 0xae);
	} else {
		civ3::temp_append(screen->labels[builder_label].ptr());
		civ3::temp_append(::civ3::source_literals::str_space.ptr());
		civ3::temp_append(player(city->owner)->civ_noun());
		civ3::engine::surface_set_font(surface, small, nullptr, nullptr, nullptr);
		engine::surface_draw_wrapped_at(surface, static_cast<const char*>(temp_str().ptr()), text_x, text_y - 0x19, 0xae);
	}
	text_y += 0x19;
	civ3::temp_str()[0] = 0;
	civ3::temp_append(screen->labels[city_label].ptr());
	civ3::temp_append(::civ3::source_literals::str_space.ptr());
	civ3::temp_append(city->name.ptr());
	engine::surface_draw_text_at(surface, small, static_cast<const char*>(temp_str().ptr()), static_cast<uint32_t>(text_x), static_cast<uint32_t>(text_y), static_cast<int32_t>(civ3::temp_str().size()));
	civ3::engine::sprite_release(sprite);
	civ3::engine::surface_destruct(picture);
}

// Escape and Enter close it; a function key but F7 closes it too and is kept
// (0x1f4c) for what opened the screen.
uint32_t WondersScreen::key_down(uint32_t, int32_t key) {
	Form* self = this;
	WondersScreen* screen = static_cast<WondersScreen*>(self);
	if (key == 0x1b || key == 0xd) close_screen(self);
	// F1 to F12.
	if (static_cast<uint32_t>(key - 0x70) <= 0xb && key != 0x76) {
		close_screen(self);
		screen->kept_key = static_cast<uint32_t>(key);
	}
	return 1;
}

void WondersScreen::click(int32_t x, int32_t y) {
	Form* self = this;
	WondersScreen* screen = static_cast<WondersScreen*>(self);
	const int32_t k = row_at(screen, x, y);
	if (k < 0) return;
	const int32_t b = screen->shown[k];
	if (b <= 0) return;
	const uint32_t kind = civ3::biq::building::civilopedia_kind(static_cast<uint32_t>(b));
	const uint32_t entry = static_cast<uint32_t>(the_civilopedia().linked_entry(b, static_cast<int32_t>(kind)));
	the_civilopedia().show_entry(static_cast<int32_t>(entry), 1);
}

void WondersScreen::scrolled(uint32_t, int32_t position) {
	Form* self = this;
	WondersScreen* screen = static_cast<WondersScreen*>(self);
	screen->top = position;
	static_cast<::civ3::Window*>(self)->refresh();
}

void WondersScreen::button(int32_t id) {
	Form* self = this;
	if (id == 4) close_screen(self);
}

void WondersScreen::wheel(int32_t delta, uint32_t, uint32_t) {
	Form* self = this;
	WondersScreen* screen = static_cast<WondersScreen*>(self);
	Window* f = self;
	const int32_t top = screen->top;
	if (delta > 0) {
		if (top <= 0) return;
		screen->top = top - 1;
	} else {
		if (top >= last_page(screen->count)) return;
		screen->top = top + 1;
	}
	f->refresh();
}

// The hand cursor over a row with a wonder, where the game's preference has it.
void WondersScreen::mouse_move(uint32_t a0, uint32_t a1) {
	Form* self = this;
	int32_t x = static_cast<int32_t>(a0), y = static_cast<int32_t>(a1);
	WondersScreen* screen = static_cast<WondersScreen*>(self);
	const int32_t k = row_at(screen, x, y);
	if (k >= 0 && screen->shown[k] > 0) {
		if (!(the_game().preferences & hand_preference) || screen->hand) return;
		engine::window_set_cursor_image(self, &the_city_cursor(), city_cursor_x(), city_cursor_y());
		screen->hand = 1;
	} else if (screen->hand) {
		civ3::engine::window_set_cursor(self, static_cast<int32_t>(arrow_cursor));
		screen->hand = 0;
	}
}

// Its form, three sprites (0x574, 0x5a0 and 0x5cc), its scroll bar (0x5f8)
// and its button (0x1f54), and its vtables.

// (0x005d0520) Its art (the background, a row's box and the box's
// overlay, each of the scenario's), its window, 1024 by 768 in the
// screen's middle, its five labels (labels.txt's WONDER_WIN), no rows
// shown, its scroll bar made and closed at the top, its six rows' boxes
// (two across, three down) and its button (id 4, the advisors' close
// sprites, "Exit" its tooltip) made and closed. 1.
uint32_t WondersScreen::set_up() {
	Form* self = this;
	WondersScreen* screen = static_cast<WondersScreen*>(self);
	// The surface and the text reader, where the original's frame has them;
	// the calls go below its frame.

	Surface surface_storage{};
	Surface* surface = &surface_storage;
	TextReader reader_storage{};
	TextReader* reader = &reader_storage;
	Form* a = self;
	civ3::engine::surface_construct(surface);
	civ3::engine::text_reader_construct(reader);
	const auto resolve = [&](const char* name) { return the_scenario().resolve(name, true); };
	const auto art = [&](const char* name, Sprite* sprite, uint32_t w, uint32_t h) {
		civ3::engine::pcx_read(surface, resolve(name), nullptr, 0, 0x100, 2);
		civ3::engine::sprite_from_surface(sprite, surface, 0, 0, static_cast<int32_t>(w), static_cast<int32_t>(h), 1, 1);
	};
	art(::source_literals::str_art_wonders_background.ptr(), &screen->background, 0x400, 0x300);
	art(::source_literals::str_art_wonders_box.ptr(), &screen->row_back, 0x172, 200);
	art(::source_literals::str_art_wonders_box_overlay.ptr(), &screen->row_front, 0x172, 200);
	civ3::engine::surface_release(surface);
	const auto centred = [](int32_t dimension, int32_t size) { return (dimension - size) / 2; };
	civ3::engine::window_create(a, centred(the_scenario().screen_width, 0x400), centred(the_scenario().screen_height, 0x300), 0x400, 0x300, static_cast<const char*>(nullptr), 0x20, static_cast<civ3::Window*>(&civ3::the_main_screen()), nullptr, nullptr);
	for (uint32_t k = 0; k < 5; ++k) screen->labels[k][0] = 0;
	civ3::engine::text_reader_init(reader, 0x104);
	if (!civ3::engine::text_reader_open(reader, resolve(::civ3::image_strings::labels_file()), ::source_literals::str_wonder_win.ptr())) {
		for (uint32_t k = 0; k < 5; ++k) {
			char* const line = civ3::engine::text_reader_read_line(reader);
			platform::cp1252::copy_bounded(civ3::host_buffer(screen->labels[k].ptr()), civ3::host_text(line), 0x104);
		}
	}
	civ3::engine::text_reader_close(reader);
	for (uint32_t k = 0; k < 6; ++k) screen->shown[k] = -1;
	screen->scroll.create(0x38c, 100, 0x14, 0x25c, static_cast<Window*>(a), 0, 0);
	screen->scroll.close();
	screen->top = 0;
	for (int32_t k = 0; k < 6; ++k) {
		const int32_t column = k % 2, row = k / 2;
		UiRect* box = &screen->boxes[k];
		box->left = column ? 0x1fa : 0x68;
		box->top = row * 0xca + 100;
		box->right = column ? 0x36c : 0x1da;
		box->bottom = row * 0xca + 300;
	}
	Button* button = &screen->close_button;
	button->create_button(nullptr, 4, 0x3b8, 0x2ce, 0x48, 0x30, a, 0u);
	for (uint32_t k = 0; k < 3; ++k) screen->close_button.images[k] = &advisor_close_sprites()[k];
	civ3::temp_str()[0] = 0;
	char* const exit = civ3::engine::text_buffer_check_ptr(&civ3::the_text_buffer(), civ3::text_labels()[0x6f0 / sizeof(uint32_t)]);
	civ3::temp_str().assign(cstr::view(exit));
	button->set_tooltip(civ3::temp_str().ptr());
	static_cast<::civ3::Window*>(button)->close();
	civ3::engine::text_reader_base_destruct(reader);
	civ3::engine::surface_destruct(surface);
	return 1;
}

// (0x005d08a0) The screen shown and run: the right-click menu dismissed in
// a network game, no key kept, the screen set up and opened with its
// button, the popups closed and the screen run; then a key it kept posted
// to the game's window, and forgotten.
void WondersScreen::show() {
	Form* self = this;
	WondersScreen* screen = static_cast<WondersScreen*>(self);
	Window* a = self;
	if (civ3::net::is_multiplayer() && civ3::engine::window_shown(&the_right_click_menu()))
		civ3::ui::window_dismiss(&the_right_click_menu());
	screen->kept_key = 0;
	set_up();
	window_open(a, 0u);
	static_cast<::civ3::Window*>(&screen->close_button)->open(0);
	close_popups(false);
	a->run(0, 0, 0);
	if (const uint32_t key = screen->kept_key) {
		platform::window::post_key_down(static_cast<platform::input::Key>(key));
		screen->kept_key = 0;
	}
}

Form* wonders_screen_construct(Form* self) {
	WondersScreen* screen = static_cast<WondersScreen*>(self);
	Form* a = self;
	civ3::engine::form_construct(a);
	for (Sprite* sprite : {&screen->background, &screen->row_back, &screen->row_front})
		construct_sprite(sprite);
	construct_scroll_bar(&screen->scroll);
	construct_button(&screen->close_button);
	new (self) civ3::ui::WondersScreen;
	return self;
}
void WondersScreen::destruct() {
	Form* self = this;
	WondersScreen* screen = static_cast<WondersScreen*>(self);
	Form* a = self;
	new (self) civ3::ui::WondersScreen;
	button_destruct(&screen->close_button);
	destruct_scroll_bar(&screen->scroll);
	for (Sprite* sprite : {&screen->row_front, &screen->row_back, &screen->background})
		destruct_sprite(sprite);
	civ3::engine::form_destruct(a);
}

void WondersScreen::delete_instance(uint32_t a0) {
	Form* self = this;
	uint32_t flags = a0;
	destruct();
	if (flags & 1) crt::operator_delete(self);
}

// The same through the vtable of the form's surface, at 0x274.
void WondersScreen::delete_owned(uint32_t a0) {
	Surface* surface = static_cast<civ3::Surface*>(this);
	static_cast<WondersScreen*>(Form::from_surface(surface))->WondersScreen::delete_instance(a0);
}

} // namespace civ3::ui

