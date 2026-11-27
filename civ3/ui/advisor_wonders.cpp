#include "civ3/ui/wonder_splash.h"
// The wonders screen and the wonder splash (civ3/include/civ3/ui/advisor_wonders.h).

#include "civ3/engine/window_graphics.h"
#include "civ3/ui/native/ui_styles.h"
#include "civ3/engine/flc.h"
#include "civ3/image_strings.h"
#include "civ3/engine/files.h"
#include "civ3/engine/native/drawing.h"
#include "civ3/engine/native/surface.h"
#include "civ3/engine/native/text_helpers.h"
#include "civ3/engine/native/window_create.h"
#include "civ3/ui/native/scroll_bar_input.h"
#include "civ3/engine/native/files.h"
#include "civ3/engine/native/form.h"
#include "civ3/engine/native/lines.h"
#include "civ3/engine/native/sprites.h"
#include "civ3/engine/native/text_fields.h"
#include "civ3/engine/native/window_helpers.h"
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
#include "civ3/ui/screen_lifetimes.h"
#include "civ3/ui/scroll_bar.h"
#include "civ3/guest/bytes.h"
#include "civ3/guest/frame.h"
#include "civ3/engine/native/form_fill.h"
#include "civ3/engine/native/text_alignment.h"
#include "civ3/engine/native/text_flow.h"
#include "civ3/ui/front_end.h"
#include "civ3/ui/popup.h"

namespace civ3::ui {

namespace {

struct WondersScreenLayout {
	embed<Form> form;
	embed<Sprite> background, row_back, row_front;
	embed<ScrollBar> scroll;
	embed<UiRect> boxes[6];
	char labels[5][0x104];
	int32_t top, count, shown[6];
	uint32_t kept_key;
	uint8_t hand;
	uint8_t pad[3];
	embed<Button> close_button;
};
// Original WondersScreenLayout.background = 0x574.
// Original WondersScreenLayout.row_back = 0x5a0.
// Original WondersScreenLayout.row_front = 0x5cc.
// Original WondersScreenLayout.scroll = 0x5f8.
// Original WondersScreenLayout.boxes = 0x19b8.
// Original WondersScreenLayout.labels = 0x1a18.
// Original WondersScreenLayout.top = 0x1f2c.
// Original WondersScreenLayout.count = 0x1f30.
// Original WondersScreenLayout.shown = 0x1f34.
// Original WondersScreenLayout.kept_key = 0x1f4c.
// Original WondersScreenLayout.hand = 0x1f50.
// Original WondersScreenLayout.close_button = 0x1f54.

struct WondersScreen : View<WondersScreen, WondersScreenLayout> {
	using View::View;
	CIV3_FIELDS(form, background, row_back, row_front, scroll, boxes, labels, top, count, shown, kept_key, hand, close_button)
};

enum WonderLabel : uint32_t { title, owner_label, year_label, city_label, builder_label };

CIV3_GLOBAL(wonders_line_renderer, opengl_renderer, LineRenderer);
CIV3_GLOBAL(wonders_leader_sprites, leader_pictures, embed<Sprite>[0x180]);
CIV3_GLOBAL(wonders_city_cursor, city_cursor, Sprite);
CIV3_GLOBAL(wonders_city_cursor_x, city_cursor_x, int32_t);
CIV3_GLOBAL(wonders_city_cursor_y, city_cursor_y, int32_t);

// The game's preference for the hand cursor over what the Civilopedia has a
// page of [guess], and the arrow.
constexpr uint32_t hand_preference = 0x80000;
constexpr uint32_t arrow_cursor = 0x7f00;

constexpr uint32_t black = 0x80000000;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

// The colours are RGB555's: the originals ask jgl's IsRGB565 (slot 0xb4) for
// each, even black, which answers 0 (jgl/include/jgl/surface.h,
// SurfaceFormat).

biq::Building building_of(int32_t b) { return the_scenario().buildings()[u32(b)]; }

uint32_t temp_length() { return static_cast<uint32_t>(civ3::bytes_of(temp_str()).str().size()); }

void append(gaddr<const char> text) { civ3::bytes_of(temp_str()).strcat(Bytes(text)); }

// The last first page: two rows across, six to a page.
int32_t last_page(int32_t count) { return (count - 7) / 2 + 1; }

// The first of the page's boxes that holds a place, or -1.
int32_t row_at(WondersScreen screen, int32_t x, int32_t y) {
	for (uint32_t k = 0; k < 6; ++k) {
		const UiRect box = screen.boxes()[k];
		if (x >= box.left() && x <= box.right() && y <= box.bottom() && y >= box.top())
			return static_cast<int32_t>(k);
	}
	return -1;
}

void close_screen(Form self) {
	self.window().end_modal();
	self.window().close();
	civ3::engine::form_reset(self);
}

void set_font(Surface surface, DrawingFont font) {
	civ3::engine::surface_set_font(surface, font, civ3::DrawingFont::none(), civ3::DrawingFont::none(), civ3::DrawingFont::none());
}

void set_style(Surface surface, uint32_t color) {
	civ3::engine::surface_set_style0(surface, color, u32(-1), 2, 2);
}

} // namespace

CIV3_GLOBAL(wonders_screen_object, wonders_screen, WondersScreen);
Form the_wonders_screen() { return wonders_screen_object().form(); }

bool player_building_wonder(Player p, int32_t building) {
	const IdList cities = the_city_list();
	for (int32_t id = 0; id <= cities.last(); ++id) {
		const City at = cities.at_address<City>(cities.object(id));
		if (!at) continue;
		const City city = at;
		if (city.owner() == u32(p.id()) && city.order().type() == 1 && city.order().id() == building) return true;
	}
	return false;
}

void wonder_splash_draw(Form self) {
	const WonderSplash splash = self.as<WonderSplash>();
	const Surface surface = self.surface();
	const engine::WindowSurface jgl_surface = civ3::cast<engine::WindowSurface>(surface.jgl_surface().get());
	engine::form_clear(self, jgl_surface ? jgl_surface.clear_colour() : 0xff);
	civ3::engine::sprite_draw(*splash.background(), surface, 0, 0, civ3::Palette::none());
	engine::form_fill_area(self, splash.movie(), black);
	const uint32_t left = u32(splash.movie().left()), top = u32(splash.movie().top());
	if (splash.fade().get() == 1.0f)
		civ3::engine::sprite_draw_direct(*splash.picture(), surface, left, top, civ3::Palette::none());
	else
		civ3::engine::sprite_draw_tinted(*splash.picture(), surface, left, top, splash.fade().bits().get(), civ3::Palette::none(), 0);
	if (splash.fade().get() >= 1.0f) {
		splash.fade() = 1.0f;
		splash.faded() = 1;
	}
	set_font(surface, civ3::ui::font_get(0x10, 0));
	set_style(surface, black);
	engine::surface_draw_wrapped_at(surface, splash.text().ptr().as<const char>(), 0x133, 0x21f, 0x154);
	civ3::temp_str().bytes()[0] = 0;
	set_font(surface, civ3::ui::font_get(0x18, 0));
	append(building_of(splash.building()).name().ptr());
	// From white as it starts to black as it has faded in.
	uint32_t level = 0;
	if (!splash.faded().get()) {
		const double fade = static_cast<double>(splash.fade().get());
		level = static_cast<uint32_t>(civ3::ftol(255.0 - fade * 255.0)) & 0xff;
	}
	const uint32_t five = level >> 3;
	const uint32_t color = black | five << 10 | five << 5 | five;
	set_style(surface, color);
	engine::surface_draw_text_centered(surface, temp_str().ptr().as<const char>(), 0x14e, 0x1bc, 0x161, static_cast<int32_t>(temp_length()));
}

void wonders_screen_draw(Form self) {
	const WondersScreen screen = self.as<WondersScreen>();
	// The title's box, whose address the drawing is passed, where the
	// original's frame has it.
	const Surface surface = self.surface();
	civ3::storage_t<Clip> box_storage{};
	const Clip box = civ3::local_view<Clip>(box_storage);
	civ3::engine::opengl_init(wonders_line_renderer(), surface);
	civ3::engine::sprite_draw(screen.background(), surface, 0, 0, civ3::Palette::none());
	const DrawingFont font = civ3::ui::font_get(0x18, 0);
	civ3::engine::surface_set_font(surface, font, civ3::DrawingFont::none(), civ3::DrawingFont::none(), civ3::DrawingFont::none());
	civ3::engine::surface_set_style0(surface, black, u32(-1), 2, 2);
	civ3::temp_str().bytes()[0] = 0;
	append(screen.labels()[title].ptr());
	civ3::engine::text_spread(civ3::temp_str().ptr(), 0x104, 0x20, 2);
	box.left() = 0xf7;
	box.top() = 0x15;
	box.right() = 0x309;
	box.bottom() = 0x2f;
	engine::surface_draw_text_in_rect(surface, temp_str().ptr().as<const char>(), box, static_cast<int32_t>(temp_length()));
	wonders_screen_fill(self);
	const int32_t count = screen.count().get();
	const ScrollBar bar = screen.scroll();
	if (count > 6) {
		scroll_bar_set_range(bar, 0, last_page(count));
		scroll_bar_set_position(bar, screen.top().get());
		bar.form().window().open(0);
	} else {
		bar.form().window().close();
	}
}

void wonders_screen_fill(Form self) {
	const WondersScreen screen = self.as<WondersScreen>();
	screen.count() = 0;
	for (uint32_t k = 0; k < 6; ++k) screen.shown()[k] = -1;
	uint32_t shown = 0;
	const auto row = [&](int32_t p, int32_t b, uint32_t building_it) {
		const int32_t top = screen.top().get(), count = screen.count().get();
		if (count >= top + top && count < top + top + 6) {
			wonders_screen_draw_row(self, p, b, building_it);
			screen.shown()[shown++] = b;
		}
		screen.count() += 1;
	};
	for (int32_t b = 0; b < civ3::the_scenario().building_count().get(); ++b) {
		if (!(building_of(b).characteristics() & biq::Building::wonder)) continue;
		for (int32_t p = 0; p < 32; ++p) {
			const Player who = player(u32(p));
			if (!(the_game().player_bits() & (1u << (who.id() & 31)))) continue;
			if (civ3::players::has_wonder(who, b)) row(p, b, 0);
			if (!player_building_wonder(who, b)) continue;
			const int32_t me = civ3::the_main_screen().screen_player().get();
			if (me == p || (player(u32(me)).contact()[u32(p)] & 1)) row(p, b, 1);
		}
	}
}

void wonders_screen_draw_row(Form self, int32_t player_id, int32_t building, uint32_t building_it) {
	const WondersScreen screen = self.as<WondersScreen>();
	// The picture's surface and sprite, and the box of the player's colour,
	// whose addresses the calls are passed, where the original's frame has
	// them; the calls go below them.
	const Surface surface = self.surface();

	civ3::storage_t<Surface> picture_storage{};
	const Surface picture = civ3::local_view<Surface>(picture_storage);
	civ3::storage_t<Sprite> sprite_storage{};
	const Sprite sprite = civ3::local_view<Sprite>(sprite_storage);
	civ3::storage_t<Clip> box_storage{};
	const Clip box = civ3::local_view<Clip>(box_storage);
	const int32_t count = screen.count().get();
	const int32_t y = 202 * (count / 2 - screen.top().get());
	const int32_t x = count % 2 ? 0x192 : 0;
	const auto draw = [&](Sprite what, int32_t at_x, int32_t at_y) {
		civ3::engine::sprite_draw(what, surface, u32(at_x), u32(at_y), civ3::Palette::none());
	};
	const auto draw_line = [&](int32_t x0, int32_t y0, int32_t x1, int32_t y1) {
		civ3::engine::opengl_draw_line(wonders_line_renderer(), x0, y0, x1, y1);
	};
	const auto font_of = [&](uint32_t size, uint32_t bold) { return civ3::ui::font_get(size, bold); };
	civ3::engine::surface_construct(picture);
	civ3::engine::sprite_construct(sprite);
	box.left() = x + 0x7c;
	box.top() = y + 0x6f;
	box.right() = x + 0x7c + 0x14e;
	box.bottom() = y + 0x6f + 0xa9;
	draw(screen.row_back(), x + 0x68, y + 0x64);
	const Player who = player(u32(player_id));
	const uint32_t color = civ3::players::civ_color(who);
	if (const JglSurface jgl_surface = *surface.jgl_surface())
		jgl_surface.tint(box, static_cast<int32_t>(color), 0x32);
	draw(screen.row_front(), x + 0x68, y + 0x64);
	// The player's civilization's head, by its era.
	civ3::engine::sprite_draw_scaled(wonders_leader_sprites()[3 * (u32(who.era()) + 4 * u32(who.race()))], surface, u32(x + 0x18a), u32(y + 0x75), 1, 1, 2, civ3::Palette::none());
	const gaddr<const char> art_name = improvement_art_path(the_improvement_art()[u32(building)], player_id, true);
	const gaddr<char> path =
	    paths::scenario_resolve(civ3::the_scenario(), art_name, true);
	const int32_t art_x = x + 0x83, art_y = y + 0x94;
	if (!civ3::engine::pcx_read(picture, path, civ3::Palette::none(), 0, 0x100, 2)) {
		civ3::engine::sprite_from_surface(sprite, picture, 0, 0, 0x80, 0x80, 1, 1);
		draw(sprite, art_x, art_y);
		civ3::engine::surface_release(picture);
	}
	civ3::engine::opengl_set_opacity(wonders_line_renderer(), 0xff);
	civ3::engine::opengl_set_color(wonders_line_renderer(), black);
	civ3::engine::opengl_set_line_width(wonders_line_renderer(), 1);
	draw_line(art_x - 1, art_y, art_x + 0x81, art_y);
	draw_line(art_x, art_y, art_x, art_y + 0x80);
	draw_line(art_x - 1, art_y + 0x80, art_x + 0x7f, art_y + 0x80);
	draw_line(art_x + 0x80, art_y, art_x + 0x80, art_y + 0x80);
	civ3::engine::surface_set_style0(surface, black, u32(-1), 2, 2);
	const DrawingFont big = font_of(0x10, 1);
	civ3::temp_str().bytes()[0] = 0;
	append(building_of(building).name().ptr());
	engine::surface_draw_text_centered_in(surface, big, temp_str().ptr().as<const char>(), u32(x + 0x68), u32(y + 0x7c), 0x172, static_cast<int32_t>(temp_length()));
	const int32_t text_x = x + 0x118;
	int32_t text_y = y + 0xba;
	civ3::temp_str().bytes()[0] = 0;
	// The player's city that builds or has it. Without one, the last slot's
	// city, whoever's, as the original's register holds it on leaving its walk.
	// The list is never empty here: the fill draws a row only for a city it
	// found. The original then keeps the player in that register.
	const IdList list = the_city_list();
	City at = City::none();
	for (int32_t id = 0; id <= list.last(); ++id) {
		at = list.at_address<City>(list.object(id));
		if (!at) continue;
		const City city = at;
		if (city.owner() != u32(player_id)) continue;
		if (city.order().type() == 1 && city.order().id() == building) break;
		if (cities::has_improvement(city, building, true)) break;
	}
	const City city = at;
	const DrawingFont small = font_of(0xc, 0);
	if (cities::has_improvement(city, building, true)) {
		append(screen.labels()[owner_label].ptr());
		append(::civ3::source_literals::str_space.ptr());
		append(civ3::players::civ_noun(who));
		engine::surface_draw_text_at(surface, small, temp_str().ptr().as<const char>(), u32(text_x), u32(text_y), static_cast<int32_t>(temp_length()));
	}
	text_y += 0x19;
	civ3::temp_str().bytes()[0] = 0;
	if (!static_cast<uint8_t>(building_it)) {
		// The year it was built in, and BC or AD.
		append(screen.labels()[year_label].ptr());
		append(::civ3::source_literals::str_space.ptr());
		const int32_t year = city.buildings().entries()[u32(building)].year().get();
		crt::write_decimal((civ3::temp_str().ptr() + temp_length()).as<char>(), year < 0 ? static_cast<int32_t>(0u - u32(year)) : year);
		append(::civ3::source_literals::str_space.ptr());
		append(civ3::engine::text_buffer_check_ptr(civ3::the_text_buffer(), text_labels()[(year < 0 ? 0x4a8 : 0x4ac) / sizeof(uint32_t)].get()));
		civ3::engine::surface_set_font(surface, small, civ3::DrawingFont::none(), civ3::DrawingFont::none(), civ3::DrawingFont::none());
		engine::surface_draw_wrapped_at(surface, temp_str().ptr().as<const char>(), text_x, text_y, 0xae);
	} else {
		append(screen.labels()[builder_label].ptr());
		append(::civ3::source_literals::str_space.ptr());
		append(civ3::players::civ_noun(player(city.owner())));
		civ3::engine::surface_set_font(surface, small, civ3::DrawingFont::none(), civ3::DrawingFont::none(), civ3::DrawingFont::none());
		engine::surface_draw_wrapped_at(surface, temp_str().ptr().as<const char>(), text_x, text_y - 0x19, 0xae);
	}
	text_y += 0x19;
	civ3::temp_str().bytes()[0] = 0;
	append(screen.labels()[city_label].ptr());
	append(::civ3::source_literals::str_space.ptr());
	append(city.name().ptr());
	engine::surface_draw_text_at(surface, small, temp_str().ptr().as<const char>(), u32(text_x), u32(text_y), static_cast<int32_t>(temp_length()));
	sprite.vtable() = CIV3_VTABLE(sprite_vtable);
	civ3::engine::sprite_release(sprite);
	civ3::engine::surface_destruct(picture);
}

int32_t wonders_screen_key(Form self, uint32_t, int32_t key) {
	const WondersScreen screen = self.as<WondersScreen>();
	if (key == 0x1b || key == 0xd) close_screen(self);
	// F1 to F12.
	if (u32(key - 0x70) <= 0xb && key != 0x76) {
		close_screen(self);
		screen.kept_key() = u32(key);
	}
	return 1;
}

void wonders_screen_click(Form self, int32_t x, int32_t y) {
	const WondersScreen screen = self.as<WondersScreen>();
	const int32_t k = row_at(screen, x, y);
	if (k < 0) return;
	const int32_t b = screen.shown()[u32(k)].get();
	if (b <= 0) return;
	const uint32_t kind = civ3::biq::building::civilopedia_kind(u32(b));
	const uint32_t entry = static_cast<uint32_t>(civ3::ui::civilopedia_link(civ3::the_civilopedia(), b, static_cast<int32_t>(kind)));
	civ3::ui::civilopedia_show_entry(civ3::the_civilopedia(), static_cast<int32_t>(entry), 1);
}

void wonders_screen_scrolled(Form self, uint32_t, int32_t position) {
	const WondersScreen screen = self.as<WondersScreen>();
	screen.top() = position;
	self.as<::civ3::Window>().refresh();
}

void wonders_screen_button(Form self, int32_t id) {
	if (id == 4) close_screen(self);
}

void wonders_screen_wheel(Form self, int32_t delta, uint32_t, uint32_t) {
	const WondersScreen screen = self.as<WondersScreen>();
	const Window f = self.window();
	const int32_t top = screen.top().get();
	if (delta > 0) {
		if (top <= 0) return;
		screen.top() = top - 1;
	} else {
		if (top >= last_page(screen.count().get())) return;
		screen.top() = top + 1;
	}
	f.refresh();
}

void wonders_screen_mouse_move(Form self, int32_t x, int32_t y) {
	const WondersScreen screen = self.as<WondersScreen>();
	const int32_t k = row_at(screen, x, y);
	if (k >= 0 && screen.shown()[u32(k)].get() > 0) {
		if (!(the_game().preferences() & hand_preference) || screen.hand()) return;
		engine::window_set_cursor_image(self.window(), wonders_city_cursor().ptr().as<Sprite>(), wonders_city_cursor_x().get(), wonders_city_cursor_y().get());
		screen.hand() = 1;
	} else if (screen.hand()) {
		civ3::engine::window_set_cursor(self.window(), static_cast<int32_t>(arrow_cursor));
		screen.hand() = 0;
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
uint32_t wonders_screen_set_up(Form self) {
	const WondersScreen screen = self.as<WondersScreen>();
	// The surface and the text reader, where the original's frame has them;
	// the calls go below its frame.

	civ3::storage_t<Surface> surface_storage{};
	const Surface surface = civ3::local_view<Surface>(surface_storage);
	civ3::storage_t<TextReader> reader_storage{};
	const TextReader reader = civ3::local_view<TextReader>(reader_storage);
	const Form a = self;
	civ3::engine::surface_construct(surface);
	civ3::engine::text_reader_construct(reader);
	const auto resolve = [&](gaddr<const char> name) { return civ3::paths::scenario_resolve(the_scenario(), name, true); };
	const auto art = [&](gaddr<const char> name, Sprite sprite, uint32_t w, uint32_t h) {
		civ3::engine::pcx_read(surface, resolve(name), civ3::Palette::none(), 0, 0x100, 2);
		civ3::engine::sprite_from_surface(sprite, surface, 0, 0, static_cast<int32_t>(w), static_cast<int32_t>(h), 1, 1);
	};
	art(::source_literals::str_art_wonders_background.ptr(), screen.background(), 0x400, 0x300);
	art(::source_literals::str_art_wonders_box.ptr(), screen.row_back(), 0x172, 200);
	art(::source_literals::str_art_wonders_box_overlay.ptr(), screen.row_front(), 0x172, 200);
	civ3::engine::surface_release(surface);
	const auto centred = [](int32_t dimension, int32_t size) { return (dimension - size) / 2; };
	civ3::engine::window_create(a, centred(the_scenario().screen_width(), 0x400), centred(the_scenario().screen_height(), 0x300), 0x400, 0x300, civ3::gaddr<const char>(nullptr), 0x20, civ3::the_main_screen().as<civ3::Window>(), civ3::Window::none(), civ3::engine::WindowFrameMetrics::none());
	for (uint32_t k = 0; k < 5; ++k) screen.labels()[k].bytes()[0] = 0;
	civ3::engine::text_reader_init(reader, 0x104);
	if (!civ3::engine::text_reader_open(reader, resolve(::civ3::image_strings::labels_file().get()), ::source_literals::str_wonder_win.ptr())) {
		for (uint32_t k = 0; k < 5; ++k) {
			const gaddr<char> line = civ3::engine::text_reader_read_line(reader);
			platform::cp1252::copy_bounded(civ3::host_buffer(screen.labels()[k].ptr()), civ3::host_text(line), 0x104);
		}
	}
	civ3::engine::text_reader_close(reader);
	for (uint32_t k = 0; k < 6; ++k) screen.shown()[k] = -1;
	civ3::ui::scroll_bar_create(screen.scroll(), 0x38c, 100, 0x14, 0x25c, a.ptr().as<Window>(), 0, 0);
	screen.scroll().form().window().close();
	screen.top() = 0;
	for (int32_t k = 0; k < 6; ++k) {
		const int32_t column = k % 2, row = k / 2;
		const UiRect box = screen.boxes()[u32(k)];
		box.left() = column ? 0x1fa : 0x68;
		box.top() = row * 0xca + 100;
		box.right() = column ? 0x36c : 0x1da;
		box.bottom() = row * 0xca + 300;
	}
	const Button button = screen.close_button();
	civ3::ui::button_create(button, nullptr, 4, 0x3b8, 0x2ce, 0x48, 0x30, a.ptr(), 0u);
	for (uint32_t k = 0; k < 3; ++k) screen.close_button().images()[k] = advisor_close_sprites()[k];
	civ3::temp_str().bytes()[0] = 0;
	const gaddr<char> exit = civ3::engine::text_buffer_check_ptr(civ3::the_text_buffer(), civ3::text_labels()[0x6f0 / sizeof(uint32_t)].get());
	civ3::bytes_of(temp_str()).strcpy(Bytes(exit));
	civ3::ui::button_set_tooltip(button, civ3::temp_str().ptr());
	button.as<::civ3::Window>().close();
	reader.vtable() = CIV3_VTABLE(text_reader_vtable);
	civ3::engine::text_reader_base_destruct(reader);
	civ3::engine::surface_destruct(surface);
	return 1;
}

// (0x005d08a0) The screen shown and run: the right-click menu dismissed in
// a network game, no key kept, the screen set up and opened with its
// button, the popups closed and the screen run; then a key it kept posted
// to the game's window, and forgotten.
void wonders_screen_show(Form self) {
	const WondersScreen screen = self.as<WondersScreen>();
	const Window a = self.window();
	if (civ3::net::is_multiplayer() && civ3::engine::window_shown(civ3::the_right_click_menu().form().window()))
		civ3::ui::window_dismiss(civ3::the_right_click_menu().form().window());
	screen.kept_key() = 0;
	wonders_screen_set_up(self);
	window_open(a, 0u);
	screen.close_button().as<::civ3::Window>().open(0);
	close_popups(false);
	a.run(0, 0, 0);
	if (const uint32_t key = screen.kept_key().get()) {
		const uint32_t window = civ3::engine::window_graphics()->window_handle();
		platform::timer::post(window, 0x100, key, 0);
		screen.kept_key() = 0;
	}
}

Form wonders_screen_construct(Form self) {
	const WondersScreen screen = self.as<WondersScreen>();
	const Form a = self;
	civ3::engine::form_construct(a);
	for (const Sprite sprite : {screen.background(), screen.row_back(), screen.row_front()})
		construct_sprite(sprite);
	construct_scroll_bar(screen.scroll());
	construct_button(screen.close_button());
	self.window().vfptr() = CIV3_VTABLE(wonders_screen_vtable);
	self.surface().vfptr() = CIV3_VTABLE(wonders_screen_part_vtable);
	return self;
}
void wonders_screen_destruct(Form self) {
	const WondersScreen screen = self.as<WondersScreen>();
	const Form a = self;
	self.window().vfptr() = CIV3_VTABLE(wonders_screen_vtable);
	self.surface().vfptr() = CIV3_VTABLE(wonders_screen_part_vtable);
	destruct_button_inline(screen.close_button());
	destruct_scroll_bar<true>(screen.scroll().form());
	for (const Sprite sprite : {screen.row_front(), screen.row_back(), screen.background()})
		destruct_sprite(sprite);
	civ3::engine::form_destruct(a);
}

Form wonders_screen_delete(Form self, uint32_t flags) {
	wonders_screen_destruct(self);
	if (flags & 1) crt::operator_delete(self.ptr());
	return self;
}

Form wonders_screen_part_delete(Surface surface, uint32_t flags) {
	return wonders_screen_delete(Form::from_surface(surface), flags);
}

} // namespace civ3::ui

