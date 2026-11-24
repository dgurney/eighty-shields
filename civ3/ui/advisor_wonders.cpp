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
static_assert(offsetof(WondersScreenLayout, background) == 0x574);
static_assert(offsetof(WondersScreenLayout, row_back) == 0x5a0);
static_assert(offsetof(WondersScreenLayout, row_front) == 0x5cc);
static_assert(offsetof(WondersScreenLayout, scroll) == 0x5f8);
static_assert(offsetof(WondersScreenLayout, boxes) == 0x19b8);
static_assert(offsetof(WondersScreenLayout, labels) == 0x1a18);
static_assert(offsetof(WondersScreenLayout, top) == 0x1f2c);
static_assert(offsetof(WondersScreenLayout, count) == 0x1f30);
static_assert(offsetof(WondersScreenLayout, shown) == 0x1f34);
static_assert(offsetof(WondersScreenLayout, kept_key) == 0x1f4c);
static_assert(offsetof(WondersScreenLayout, hand) == 0x1f50);
static_assert(offsetof(WondersScreenLayout, close_button) == 0x1f54);

struct WondersScreen : View<WondersScreen, WondersScreenLayout> {
	using View::View;
	CIV3_FIELDS(form, background, row_back, row_front, scroll, boxes, labels, top, count, shown, kept_key, hand, close_button)
};

enum WonderLabel : uint32_t { title, owner_label, year_label, city_label, builder_label };

struct WonderSplashLayout {
	embed<Form> form;
	gaddr<Sprite> background, picture;
	uint8_t before_text[0x600 - 0x57c];
	char text[0x100];
	int32_t building;
	uint8_t before_done[4];
	uint8_t done;
	uint8_t before_fade[3];
	float fade;
	uint8_t before_box[0x1b5c - 0x710];
	embed<UiRect> box;
};
static_assert(offsetof(WonderSplashLayout, background) == 0x574);
static_assert(offsetof(WonderSplashLayout, picture) == 0x578);
static_assert(offsetof(WonderSplashLayout, text) == 0x600);
static_assert(offsetof(WonderSplashLayout, building) == 0x700);
static_assert(offsetof(WonderSplashLayout, done) == 0x708);
static_assert(offsetof(WonderSplashLayout, fade) == 0x70c);
static_assert(offsetof(WonderSplashLayout, box) == 0x1b5c);

struct WonderSplash : View<WonderSplash, WonderSplashLayout> {
	using View::View;
	CIV3_FIELDS(form, background, picture, text, building, done, fade, box)
};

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

biq::Building building_of(rc::Cpu& c, int32_t b) { return the_scenario(c).buildings()[u32(b)]; }

uint32_t temp_length(rc::Cpu& c) { return static_cast<uint32_t>(Bytes(c, temp_str(c).addr).str().size()); }

void append(rc::Cpu& c, uint32_t text) { Bytes(c, temp_str(c).addr).strcat(Bytes(c, text)); }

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

void close_screen(rc::Cpu& c, uint32_t self) {
	::civ3::Window(c, self).end_modal(c);
	::civ3::Window(c, self).close(c);
	civ3::direct<civ3::engine::form_reset>(c, civ3::Form(c, self));
}

void set_font(rc::Cpu& c, uint32_t surface, uint32_t font) {
	civ3::direct<civ3::engine::surface_set_font>(c, civ3::Surface(c, surface), civ3::DrawingFont(c, font),
		civ3::DrawingFont(c, 0), civ3::DrawingFont(c, 0), civ3::DrawingFont(c, 0));
}

void set_style(rc::Cpu& c, uint32_t surface, uint32_t color) {
	civ3::direct<civ3::engine::surface_set_style0>(c, civ3::Surface(c, surface), color, u32(-1), 2, 2);
}

} // namespace

bool player_building_wonder(rc::Cpu& c, Player p, int32_t building) {
	const IdList cities = the_city_list(c);
	for (int32_t id = 0; id <= cities.last(); ++id) {
		const uint32_t at = cities.object(id);
		if (!at) continue;
		const City city(c, at);
		if (city.owner() == u32(p.id()) && city.order().type() == 1 && city.order().id() == building) return true;
	}
	return false;
}

void wonder_splash_draw(rc::Cpu& c, Form self) {
	const WonderSplash splash(c, self.addr);
	const Surface surface = self.surface();
	const uint32_t jgl_surface = surface.jgl_surface();
	direct<engine::form_clear>(c, self, jgl_surface ? engine::WindowSurface(c, jgl_surface).clear_colour(c) : 0xff);
	civ3::direct<civ3::engine::sprite_draw>(c, *splash.background(),
		surface, 0, 0, civ3::Palette(c, 0));
	direct<engine::form_fill_area>(c, self, splash.box(), black);
	const uint32_t left = u32(splash.box().left()), top = u32(splash.box().top());
	if (splash.fade().get() == 1.0f)
		civ3::direct<civ3::engine::sprite_draw_direct>(c, *splash.picture(),
			surface, left, top, civ3::Palette(c, 0));
	else
		civ3::direct<civ3::engine::sprite_draw_tinted>(c, *splash.picture(),
			surface, left, top, splash.fade().bits().get(), civ3::Palette(c, 0), 0);
	if (splash.fade().get() >= 1.0f) {
		splash.fade() = 1.0f;
		splash.done() = 1;
	}
	set_font(c, surface.addr, civ3::ui::font_get_at(c, 0, 0x10, 0, 0).addr);
	set_style(c, surface.addr, black);
	direct<engine::surface_draw_wrapped_at>(c, surface, gaddr<const char>(splash.text().addr), 0x133, 0x21f, 0x154);
	civ3::temp_str(c).bytes()[0] = 0;
	set_font(c, surface.addr, civ3::ui::font_get_at(c, 0, 0x18, 0, 0).addr);
	append(c, building_of(c, splash.building()).name().addr);
	// From white as it starts to black as it has faded in.
	uint32_t level = 0;
	if (!splash.done().get()) {
		const double fade = static_cast<double>(splash.fade().get());
		level = static_cast<uint32_t>(civ3::ftol(255.0 - fade * 255.0)) & 0xff;
	}
	const uint32_t five = level >> 3;
	const uint32_t color = black | five << 10 | five << 5 | five;
	set_style(c, surface.addr, color);
	direct<engine::surface_draw_text_centered>(c, surface, gaddr<const char>(temp_str(c).addr), 0x14e, 0x1bc, 0x161, static_cast<int32_t>(temp_length(c)));
}

void wonders_screen_draw(rc::Cpu& c, Form self) {
	const WondersScreen screen(c, self.addr);
	// The title's box, whose address the drawing is passed, where the
	// original's frame has it.
	constexpr uint32_t depth = 0x10;
	const Surface surface = self.surface();
	const Clip box = Frame(c).local<Clip>(depth);
	civ3::direct_at<civ3::engine::opengl_init>(c, depth, wonders_line_renderer(c),
		surface);
	civ3::direct_at<civ3::engine::sprite_draw>(c, depth, screen.background(),
		surface, 0, 0, civ3::Palette(c, 0));
	const uint32_t font = civ3::ui::font_get_at(c, depth, 0x18, 0, 0).addr;
	civ3::direct_at<civ3::engine::surface_set_font>(c, depth, surface, civ3::DrawingFont(c, font),
		civ3::DrawingFont(c, 0), civ3::DrawingFont(c, 0), civ3::DrawingFont(c, 0));
	civ3::direct_at<civ3::engine::surface_set_style0>(c, depth, surface, black, u32(-1), 2, 2);
	civ3::temp_str(c).bytes()[0] = 0;
	append(c, screen.labels()[title].addr);
	civ3::direct_at<civ3::engine::text_spread>(c, depth, civ3::temp_str(c).addr, 0x104, 0x20, 2);
	box.left() = 0xf7;
	box.top() = 0x15;
	box.right() = 0x309;
	box.bottom() = 0x2f;
	direct_at<engine::surface_draw_text_in_rect>(c, depth, surface, gaddr<const char>(temp_str(c).addr), box, static_cast<int32_t>(temp_length(c)));
	direct_at<wonders_screen_fill>(c, depth, self);
	const int32_t count = screen.count().get();
	const ScrollBar bar = screen.scroll();
	if (count > 6) {
		direct_at<scroll_bar_set_range>(c, depth, bar, 0, last_page(count));
		direct_at<scroll_bar_set_position>(c, depth, bar, screen.top().get());
		bar.form().window().open_at(c, depth, 0);
	} else {
		bar.form().window().close_at(c, depth);
	}
}

void wonders_screen_fill(rc::Cpu& c, Form self) {
	const WondersScreen screen(c, self.addr);
	screen.count() = 0;
	for (uint32_t k = 0; k < 6; ++k) screen.shown()[k] = -1;
	uint32_t shown = 0;
	const auto row = [&](int32_t p, int32_t b, uint32_t building_it) {
		const int32_t top = screen.top().get(), count = screen.count().get();
		if (count >= top + top && count < top + top + 6) {
			direct<wonders_screen_draw_row>(c, self, p, b, building_it);
			screen.shown()[shown++] = b;
		}
		screen.count() += 1;
	};
	for (int32_t b = 0; b < civ3::the_scenario(c).building_count().get(); ++b) {
		if (!(building_of(c, b).characteristics() & biq::Building::wonder)) continue;
		for (int32_t p = 0; p < 32; ++p) {
			const Player who = player(c, u32(p));
			if (!(the_game(c).player_bits() & (1u << (who.id() & 31)))) continue;
			if (civ3::direct<civ3::players::has_wonder>(c, civ3::Player(c, who.addr), b)) row(p, b, 0);
			if (!direct<player_building_wonder>(c, who, b)) continue;
			const int32_t me = civ3::the_main_screen(c).screen_player().get();
			if (me == p || (player(c, u32(me)).contact()[u32(p)] & 1)) row(p, b, 1);
		}
	}
}

void wonders_screen_draw_row(rc::Cpu& c, Form self, int32_t player_id, int32_t building, uint32_t building_it) {
	const WondersScreen screen(c, self.addr);
	// The picture's surface and sprite, and the box of the player's colour,
	// whose addresses the calls are passed, where the original's frame has
	// them; the calls go below them.
	constexpr uint32_t depth = 0x350;
	const Surface surface = self.surface();
	const Frame frame(c);
	const Surface picture = frame.local<Surface>(0x2c4);
	const Sprite sprite = frame.local<Sprite>(0x340);
	const Clip box = frame.local<Clip>(depth);
	const int32_t count = screen.count().get();
	const int32_t y = 202 * (count / 2 - screen.top().get());
	const int32_t x = count % 2 ? 0x192 : 0;
	const auto draw = [&](Sprite what, int32_t at_x, int32_t at_y) {
		civ3::direct_at<civ3::engine::sprite_draw>(c, depth, what, surface,
			u32(at_x), u32(at_y), civ3::Palette(c, 0));
	};
	const auto draw_line = [&](int32_t x0, int32_t y0, int32_t x1, int32_t y1) {
		civ3::direct_at<civ3::engine::opengl_draw_line>(c, depth, wonders_line_renderer(c),
			x0, y0, x1, y1);
	};
	const auto font_of = [&](uint32_t size, uint32_t bold) { return civ3::ui::font_get_at(c, depth, size, bold, 0).addr; };
	civ3::direct_at<civ3::engine::surface_construct>(c, depth, picture);
	civ3::direct_at<civ3::engine::sprite_construct>(c, depth, sprite);
	box.left() = x + 0x7c;
	box.top() = y + 0x6f;
	box.right() = x + 0x7c + 0x14e;
	box.bottom() = y + 0x6f + 0xa9;
	draw(screen.row_back(), x + 0x68, y + 0x64);
	const Player who = player(c, u32(player_id));
	const uint32_t color = civ3::direct_at<civ3::players::civ_color>(c, depth, civ3::Player(c, who.addr));
	if (const uint32_t jgl_surface = surface.jgl_surface())
		JglSurface(c, jgl_surface).tint_at(c, depth, box, static_cast<int32_t>(color), 0x32);
	draw(screen.row_front(), x + 0x68, y + 0x64);
	// The player's civilization's head, by its era.
	civ3::direct_at<civ3::engine::sprite_draw_scaled>(c, depth,
		wonders_leader_sprites(c)[3 * (u32(who.era()) + 4 * u32(who.race()))],
		surface, u32(x + 0x18a), u32(y + 0x75), 1, 1, 2, civ3::Palette(c, 0));
	const gaddr<const char> art_name = direct_at<improvement_art_path>(c, depth,
		the_improvement_art(c)[u32(building)], player_id, true);
	const uint32_t path =
	    direct_at<paths::scenario_resolve>(c, depth, civ3::the_scenario(c), art_name, true).addr;
	const int32_t art_x = x + 0x83, art_y = y + 0x94;
	if (!civ3::direct_at<civ3::engine::pcx_read>(c, depth, picture, path, 0, 0, 0x100, 2)) {
		civ3::direct_at<civ3::engine::sprite_from_surface>(c, depth, sprite,
			picture, 0, 0, 0x80, 0x80, 1, 1);
		draw(sprite, art_x, art_y);
		civ3::direct_at<civ3::engine::surface_release>(c, depth, picture);
	}
	civ3::direct_at<civ3::engine::opengl_set_opacity>(c, depth, wonders_line_renderer(c),
		0xff);
	civ3::direct_at<civ3::engine::opengl_set_color>(c, depth, wonders_line_renderer(c),
		black);
	civ3::direct_at<civ3::engine::opengl_set_line_width>(c, depth, wonders_line_renderer(c),
		1);
	draw_line(art_x - 1, art_y, art_x + 0x81, art_y);
	draw_line(art_x, art_y, art_x, art_y + 0x80);
	draw_line(art_x - 1, art_y + 0x80, art_x + 0x7f, art_y + 0x80);
	draw_line(art_x + 0x80, art_y, art_x + 0x80, art_y + 0x80);
	civ3::direct_at<civ3::engine::surface_set_style0>(c, depth, surface, black, u32(-1), 2, 2);
	const uint32_t big = font_of(0x10, 1);
	civ3::temp_str(c).bytes()[0] = 0;
	append(c, building_of(c, building).name().addr);
	direct_at<engine::surface_draw_text_centered_in>(c, depth, surface, DrawingFont(c, big),
		gaddr<const char>(temp_str(c).addr), u32(x + 0x68), u32(y + 0x7c), 0x172, static_cast<int32_t>(temp_length(c)));
	const int32_t text_x = x + 0x118;
	int32_t text_y = y + 0xba;
	civ3::temp_str(c).bytes()[0] = 0;
	// The player's city that builds or has it. Without one, the last slot's
	// city, whoever's, as the original's register holds it on leaving its walk.
	// The list is never empty here: the fill draws a row only for a city it
	// found. The original then keeps the player in that register.
	const IdList list = the_city_list(c);
	uint32_t at = 0;
	for (int32_t id = 0; id <= list.last(); ++id) {
		at = list.object(id);
		if (!at) continue;
		const City city(c, at);
		if (city.owner() != u32(player_id)) continue;
		if (city.order().type() == 1 && city.order().id() == building) break;
		if (direct_at<cities::has_improvement>(c, depth, city, building, true)) break;
	}
	const City city(c, at);
	const uint32_t small = font_of(0xc, 0);
	if (direct_at<cities::has_improvement>(c, depth, city, building, true)) {
		append(c, screen.labels()[owner_label].addr);
		append(c, ::civ3::source_literals::str_space.ptr().addr);
		append(c, civ3::direct_at<civ3::players::civ_noun>(c, depth, civ3::Player(c, who.addr)).addr);
		direct_at<engine::surface_draw_text_at>(c, depth, surface, DrawingFont(c, small),
		gaddr<const char>(temp_str(c).addr), u32(text_x), u32(text_y), static_cast<int32_t>(temp_length(c)));
	}
	text_y += 0x19;
	civ3::temp_str(c).bytes()[0] = 0;
	if (!static_cast<uint8_t>(building_it)) {
		// The year it was built in, and BC or AD.
		append(c, screen.labels()[year_label].addr);
		append(c, ::civ3::source_literals::str_space.ptr().addr);
		const int32_t year = city.buildings().entries()[u32(building)].year().get();
		crt::write_decimal(c, civ3::temp_str(c).addr + temp_length(c), year < 0 ? static_cast<int32_t>(0u - u32(year)) : year);
		append(c, ::civ3::source_literals::str_space.ptr().addr);
		append(c, civ3::direct_at<civ3::engine::text_buffer_check_ptr>(c, depth,
			civ3::StringPool(c, civ3::the_text_buffer(c).addr),
			text_labels(c)[(year < 0 ? 0x4a8 : 0x4ac) / sizeof(uint32_t)].get()).addr);
		civ3::direct_at<civ3::engine::surface_set_font>(c, depth, surface,
			civ3::DrawingFont(c, small), civ3::DrawingFont(c, 0), civ3::DrawingFont(c, 0), civ3::DrawingFont(c, 0));
		direct_at<engine::surface_draw_wrapped_at>(c, depth, surface, gaddr<const char>(temp_str(c).addr), text_x, text_y, 0xae);
	} else {
		append(c, screen.labels()[builder_label].addr);
		append(c, ::civ3::source_literals::str_space.ptr().addr);
		append(c, civ3::direct_at<civ3::players::civ_noun>(c, depth, civ3::Player(c, player(c, city.owner()).addr)).addr);
		civ3::direct_at<civ3::engine::surface_set_font>(c, depth, surface,
			civ3::DrawingFont(c, small), civ3::DrawingFont(c, 0), civ3::DrawingFont(c, 0), civ3::DrawingFont(c, 0));
		direct_at<engine::surface_draw_wrapped_at>(c, depth, surface, gaddr<const char>(temp_str(c).addr), text_x, text_y - 0x19, 0xae);
	}
	text_y += 0x19;
	civ3::temp_str(c).bytes()[0] = 0;
	append(c, screen.labels()[city_label].addr);
	append(c, ::civ3::source_literals::str_space.ptr().addr);
	append(c, city.name().addr);
	direct_at<engine::surface_draw_text_at>(c, depth, surface, DrawingFont(c, small),
		gaddr<const char>(temp_str(c).addr), u32(text_x), u32(text_y), static_cast<int32_t>(temp_length(c)));
	sprite.vtable() = CIV3_VTABLE(sprite_vtable);
	civ3::direct_at<civ3::engine::sprite_release>(c, depth, sprite);
	civ3::direct_at<civ3::engine::surface_destruct>(c, depth, picture);
}

int32_t wonders_screen_key(rc::Cpu& c, Form self, uint32_t, int32_t key) {
	const WondersScreen screen(c, self.addr);
	if (key == 0x1b || key == 0xd) close_screen(c, self.addr);
	// F1 to F12.
	if (u32(key - 0x70) <= 0xb && key != 0x76) {
		close_screen(c, self.addr);
		screen.kept_key() = u32(key);
	}
	return 1;
}

void wonders_screen_click(rc::Cpu& c, Form self, int32_t x, int32_t y) {
	const WondersScreen screen(c, self.addr);
	const int32_t k = row_at(screen, x, y);
	if (k < 0) return;
	const int32_t b = screen.shown()[u32(k)].get();
	if (b <= 0) return;
	const uint32_t kind = civ3::direct<civ3::biq::building::civilopedia_kind>(c, u32(b));
	const uint32_t entry = static_cast<uint32_t>(civ3::direct<civ3::ui::civilopedia_link>(c, civ3::the_civilopedia(c),
		b, static_cast<int32_t>(kind)));
	civ3::direct<civ3::ui::civilopedia_show_entry>(c, civ3::the_civilopedia(c),
		static_cast<int32_t>(entry), 1);
}

void wonders_screen_scrolled(rc::Cpu& c, Form self, uint32_t, int32_t position) {
	const WondersScreen screen(c, self.addr);
	screen.top() = position;
	::civ3::Window(c, self.addr).refresh(c);
}

void wonders_screen_button(rc::Cpu& c, Form self, int32_t id) {
	if (id == 4) close_screen(c, self.addr);
}

void wonders_screen_wheel(rc::Cpu& c, Form self, int32_t delta, uint32_t, uint32_t) {
	const WondersScreen screen(c, self.addr);
	const uint32_t f = self.addr;
	const int32_t top = screen.top().get();
	if (delta > 0) {
		if (top <= 0) return;
		screen.top() = top - 1;
	} else {
		if (top >= last_page(screen.count().get())) return;
		screen.top() = top + 1;
	}
	::civ3::Window(c, f).refresh(c);
}

void wonders_screen_mouse_move(rc::Cpu& c, Form self, int32_t x, int32_t y) {
	const WondersScreen screen(c, self.addr);
	const int32_t k = row_at(screen, x, y);
	if (k >= 0 && screen.shown()[u32(k)].get() > 0) {
		if (!(the_game(c).preferences() & hand_preference) || screen.hand()) return;
		direct<engine::window_set_cursor_image>(c, self.window(), gaddr<Sprite>(wonders_city_cursor(c).addr), wonders_city_cursor_x(c).get(), wonders_city_cursor_y(c).get());
		screen.hand() = 1;
	} else if (screen.hand()) {
		civ3::direct<civ3::engine::window_set_cursor>(c, self.window(), static_cast<int32_t>(arrow_cursor));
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
uint32_t wonders_screen_set_up(rc::Cpu& c, Form self) {
	const WondersScreen screen(c, self.addr);
	// The surface and the text reader, where the original's frame has them;
	// the calls go below its frame.
	constexpr uint32_t depth = 0x4ec;
	const Frame frame(c);
	const Surface surface = frame.local<Surface>(0x2c4);
	const TextReader reader = frame.local<TextReader>(0x4e0);
	const uint32_t a = self.addr;
	civ3::direct_at<civ3::engine::surface_construct>(c, depth, surface);
	civ3::direct_at<civ3::engine::text_reader_construct>(c, depth, reader);
	const auto resolve = [&](uint32_t name) { return civ3::direct_at<civ3::paths::scenario_resolve>(c, depth,
		the_scenario(c), name, true).addr; };
	const auto art = [&](uint32_t name, Sprite sprite, uint32_t w, uint32_t h) {
		civ3::direct_at<civ3::engine::pcx_read>(c, depth, surface, resolve(name), 0, 0, 0x100, 2);
		civ3::direct_at<civ3::engine::sprite_from_surface>(c, depth, sprite,
			surface, 0, 0, static_cast<int32_t>(w), static_cast<int32_t>(h), 1, 1);
	};
	art(::source_literals::str_art_wonders_background.ptr().addr, screen.background(), 0x400, 0x300);
	art(::source_literals::str_art_wonders_box.ptr().addr, screen.row_back(), 0x172, 200);
	art(::source_literals::str_art_wonders_box_overlay.ptr().addr, screen.row_front(), 0x172, 200);
	civ3::direct_at<civ3::engine::surface_release>(c, depth, surface);
	const auto centred = [](int32_t dimension, int32_t size) { return (dimension - size) / 2; };
	civ3::direct_at<civ3::engine::window_create>(c, depth, civ3::Form(c, a),
		centred(the_scenario(c).screen_width(), 0x400),
		centred(the_scenario(c).screen_height(), 0x300), 0x400, 0x300, 0, 0x20,
		civ3::Window(c, civ3::the_main_screen(c).addr), civ3::Window(c, 0), civ3::engine::WindowFrameMetrics(c, 0));
	for (uint32_t k = 0; k < 5; ++k) screen.labels()[k].bytes()[0] = 0;
	civ3::direct_at<civ3::engine::text_reader_init>(c, depth, reader, 0x104);
	if (!civ3::direct_at<civ3::engine::text_reader_open>(c, depth, reader,
		resolve(::civ3::image_strings::labels_file(c).get()), ::source_literals::str_wonder_win.ptr().addr)) {
		for (uint32_t k = 0; k < 5; ++k) {
			const uint32_t line = civ3::direct_at<civ3::engine::text_reader_read_line>(c, depth + 0x8,
				reader);
			civ3::platform_at<platform::cp1252::copy_bounded>(c, depth + 4, screen.labels()[k].addr, line, 0x104);
		}
	}
	civ3::direct_at<civ3::engine::text_reader_close>(c, depth, reader);
	for (uint32_t k = 0; k < 6; ++k) screen.shown()[k] = -1;
	civ3::direct_at<civ3::ui::scroll_bar_create>(c, depth, screen.scroll(), 0x38c, 100, 0x14,
		0x25c, a, 0, 0);
	screen.scroll().form().window().close_at(c, depth);
	screen.top() = 0;
	for (int32_t k = 0; k < 6; ++k) {
		const int32_t column = k % 2, row = k / 2;
		const UiRect box = screen.boxes()[u32(k)];
		box.left() = column ? 0x1fa : 0x68;
		box.top() = row * 0xca + 100;
		box.right() = column ? 0x36c : 0x1da;
		box.bottom() = row * 0xca + 300;
	}
	const uint32_t button = screen.close_button().addr;
	civ3::direct_at<civ3::ui::button_create>(c, depth, civ3::Button(c, button), 0, 4, 0x3b8, 0x2ce, 0x48, 0x30, a,
		0);
	for (uint32_t k = 0; k < 3; ++k) screen.close_button().images()[k] = advisor_close_sprites(c)[k].addr;
	civ3::temp_str(c).bytes()[0] = 0;
	const uint32_t exit = civ3::direct_at<civ3::engine::text_buffer_check_ptr>(c, depth,
		civ3::StringPool(c, civ3::the_text_buffer(c).addr), civ3::text_labels(c)[0x6f0 / sizeof(uint32_t)].get()).addr;
	Bytes(c, temp_str(c).addr).strcpy(Bytes(c, exit));
	civ3::direct_at<civ3::ui::button_set_tooltip>(c, depth, civ3::Button(c, button), civ3::temp_str(c).addr);
	::civ3::Window(c, button).close_at(c, depth);
	reader.vtable() = CIV3_VTABLE(text_reader_vtable);
	civ3::direct_at<civ3::engine::text_reader_base_destruct>(c, depth, reader);
	civ3::direct_at<civ3::engine::surface_destruct>(c, depth, surface);
	return 1;
}

// (0x005d08a0) The screen shown and run: the right-click menu dismissed in
// a network game, no key kept, the screen set up and opened with its
// button, the popups closed and the screen run; then a key it kept posted
// to the game's window, and forgotten.
void wonders_screen_show(rc::Cpu& c, Form self) {
	const WondersScreen screen(c, self.addr);
	constexpr uint32_t depth = 4;
	const uint32_t a = self.addr;
	if (civ3::direct_at<civ3::net::is_multiplayer>(c, depth) && civ3::direct_at<civ3::engine::window_shown>(c,
		depth, civ3::the_right_click_menu(c).form().window()))
		(civ3::direct_at<civ3::ui::window_dismiss>(c, depth, civ3::the_right_click_menu(c).form().window()), civ3::previous_result(c));
	screen.kept_key() = 0;
	direct_at<wonders_screen_set_up>(c, depth, self);
	direct_at<window_open>(c, depth, Window(c, a), 0u);
	::civ3::Window(c, screen.close_button().addr).open_at(c, depth, 0);
	direct_at<close_popups>(c, depth, false);
	::civ3::Window(c, a).run_at(c, depth, 0, 0, 0);
	if (const uint32_t key = screen.kept_key().get()) {
		const uint32_t window = civ3::engine::window_graphics(c)->window_handle_at(c, depth);
		civ3::platform_at<platform::timer::post>(c, depth, window, 0x100, key, 0);
		screen.kept_key() = 0;
	}
}

Form wonders_screen_construct(rc::Cpu& c, Form self) {
	const WondersScreen screen(c, self.addr);
	const uint32_t a = self.addr;
	civ3::direct<civ3::engine::form_construct>(c, civ3::Form(c, a));
	for (const Sprite sprite : {screen.background(), screen.row_back(), screen.row_front()})
		construct_sprite(c, sprite.addr);
	construct_scroll_bar(c, screen.scroll().addr);
	construct_button(c, screen.close_button().addr);
	self.window().vfptr() = CIV3_VTABLE(wonders_screen_vtable);
	self.surface().vfptr() = CIV3_VTABLE(wonders_screen_part_vtable);
	return self;
}
void wonders_screen_destruct(rc::Cpu& c, Form self) {
	const WondersScreen screen(c, self.addr);
	const uint32_t a = self.addr;
	self.window().vfptr() = CIV3_VTABLE(wonders_screen_vtable);
	self.surface().vfptr() = CIV3_VTABLE(wonders_screen_part_vtable);
	destruct_button_inline(c, screen.close_button().addr);
	destruct_scroll_bar<true>(c, screen.scroll().addr);
	for (const Sprite sprite : {screen.row_front(), screen.row_back(), screen.background()})
		destruct_sprite(c, sprite.addr);
	civ3::direct<civ3::engine::form_destruct>(c, civ3::Form(c, a));
}

uint32_t wonders_screen_delete(rc::Cpu& c, Form self, uint32_t flags) {
	direct<wonders_screen_destruct>(c, self);
	if (flags & 1) direct<crt::operator_delete>(c, gaddr<void>(self.addr));
	return self.addr;
}

uint32_t wonders_screen_part_delete(rc::Cpu& c, uint32_t surface, uint32_t flags) {
	return wonders_screen_delete(c, Form::from_surface(Surface(c, surface)), flags);
}

} // namespace civ3::ui

CIV3_ADAPTER(player_building_wonder, civ3::ui::player_building_wonder);
CIV3_ADAPTER(wonder_splash_draw, civ3::ui::wonder_splash_draw);
CIV3_ADAPTER(wonders_screen_draw, civ3::ui::wonders_screen_draw);
CIV3_ADAPTER(wonders_screen_set_up, civ3::ui::wonders_screen_set_up);
CIV3_ADAPTER(wonders_screen_show, civ3::ui::wonders_screen_show);
CIV3_ADAPTER(wonders_screen_fill, civ3::ui::wonders_screen_fill);
CIV3_ADAPTER(wonders_screen_draw_row, civ3::ui::wonders_screen_draw_row);
CIV3_ADAPTER(wonders_screen_key, civ3::ui::wonders_screen_key);
CIV3_ADAPTER(wonders_screen_click, civ3::ui::wonders_screen_click);
CIV3_ADAPTER(wonders_screen_scrolled, civ3::ui::wonders_screen_scrolled);
CIV3_ADAPTER(wonders_screen_button, civ3::ui::wonders_screen_button);
CIV3_ADAPTER(wonders_screen_wheel, civ3::ui::wonders_screen_wheel);
CIV3_ADAPTER(wonders_screen_mouse_move, civ3::ui::wonders_screen_mouse_move);
CIV3_ADAPTER(wonders_screen_construct, civ3::ui::wonders_screen_construct);
CIV3_ADAPTER(wonders_screen_destruct, civ3::ui::wonders_screen_destruct);
CIV3_ADAPTER(wonders_screen_delete, civ3::ui::wonders_screen_delete);
CIV3_ADAPTER(wonders_screen_part_delete, civ3::ui::wonders_screen_part_delete);
