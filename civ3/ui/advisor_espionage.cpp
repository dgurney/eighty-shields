// The espionage screen (civ3/include/civ3/ui/advisor_espionage.h).

#include "civ3/guest/bytes.h"
#include "civ3/engine/native/window_create.h"
#include "civ3/net/mp_object.h"
#include "civ3/ui/front_end.h"
#include "civ3/engine/window_graphics.h"
#include "civ3/engine/native/feedback.h"
#include "civ3/engine/native/form_fill.h"
#include "civ3/game/native/city.h"
#include "civ3/ui/native/ui_styles.h"
#include "civ3/engine/native/text_alignment.h"
#include "civ3/ui/popup.h"
#include "civ3/guest/code.h"
#include "civ3/engine/native/drawing.h"
#include "civ3/engine/native/surface.h"
#include "civ3/engine/native/surface_drawing.h"
#include "civ3/engine/native/text_fields.h"
#include "civ3/game/audio.h"
#include "civ3/ui/native/scroll_bar_input.h"
#include "civ3/engine/files.h"
#include "civ3/engine/native/form.h"
#include "civ3/engine/native/sprites.h"
#include "civ3/engine/native/window_helpers.h"
#include "civ3/engine/native/window_tooltip.h"
#include "civ3/net/multiplayer.h"
#include "civ3/game/labels.h"
#include "civ3/ui/native/advisor_espionage.h"
#include "civ3/crt/runtime.h"
#include "civ3/game/player.h"
#include "civ3/ui/main_screen.h"
#include "civ3/source_literals.h"
#include "civ3/ui/source_literals.h"
#include "civ3/guest/override.h"

namespace {
namespace source_literals {

CIV3_STRING(str_art_espionage_background, "art\\espionage\\x_espionagebkg.pcx");
CIV3_STRING(str_art_espionage_parts, "art\\espionage\\x_espionage parts.pcx");
CIV3_STRING(str_art_espionage_parts2, "art\\espionage\\x_espionage parts2.pcx");
CIV3_STRING(str_espionage_cost, " (%d %s)");
CIV3_STRING(str_gcon_espionage_missions, "GCON_Espionage_Missions");

} // namespace source_literals
} // namespace

#include "civ3/crt/format.h"
#include "civ3/net/senders.h"
#include "civ3/ui/advisor_espionage.h"

#include <charconv>
#include <cstring>

#include "civ3/game/biq/building.h"
#include "civ3/game/biq/espionage.h"
#include "civ3/game/biq/government.h"
#include "civ3/game/espionage.h"
#include "civ3/game/game.h"
#include "civ3/game/map.h"
#include "civ3/game/paths.h"
#include "civ3/game/scenario.h"
#include "civ3/ui/screen_lifetimes.h"
#include "civ3/ui/civilopedia.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/scroll_bar.h"

CIV3_HAND_WRITTEN(surface_construct);
CIV3_HAND_WRITTEN(surface_destruct);
CIV3_HAND_WRITTEN(surface_release);
CIV3_HAND_WRITTEN(surface_init);
CIV3_HAND_WRITTEN(surface_fill);
CIV3_HAND_WRITTEN(surface_get_pixel);
CIV3_HAND_WRITTEN(pcx_read);
CIV3_HAND_WRITTEN(sprite_copy_surface);
CIV3_HAND_WRITTEN(sprite_release);
CIV3_HAND_WRITTEN(sprite_draw);
CIV3_HAND_WRITTEN(sprite_draw_keyed);
CIV3_HAND_WRITTEN(surface_set_style0);
CIV3_HAND_WRITTEN(surface_set_font);
CIV3_HAND_WRITTEN(surface_draw_text);
CIV3_HAND_WRITTEN(surface_draw_text_at);
CIV3_HAND_WRITTEN(surface_draw_text_centered_at_with_font);
CIV3_HAND_WRITTEN(text_buffer_check_ptr);
CIV3_HAND_WRITTEN(form_clear);
CIV3_HAND_WRITTEN(window_shown);
CIV3_HAND_WRITTEN(window_set_cursor);
CIV3_HAND_WRITTEN(window_set_cursor_image);
CIV3_HAND_WRITTEN(form_reset);
CIV3_HAND_WRITTEN(scroll_bar_create);
CIV3_HAND_WRITTEN(tooltip_hide);
CIV3_HAND_WRITTEN(feedback_on);
CIV3_HAND_WRITTEN(feedback_play);
CIV3_HAND_WRITTEN(is_multiplayer);
CIV3_HAND_WRITTEN(play_sound_effect);
CIV3_HAND_WRITTEN(message_log_add);
CIV3_HAND_WRITTEN(close_popups);
CIV3_HAND_WRITTEN(scroll_bar_defaults_large);
CIV3_HAND_WRITTEN(player_civ_formal_name);
CIV3_HAND_WRITTEN(count_bits);
CIV3_HAND_WRITTEN(espionage_can_run);
CIV3_HAND_WRITTEN(scroll_bar_destruct);
CIV3_HAND_WRITTEN(civilopedia_find_key);
CIV3_HAND_WRITTEN(operator_delete);

namespace civ3::ui {

namespace {


uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

CIV3_GLOBAL(spy_city_cursor, city_cursor, Sprite);
CIV3_GLOBAL(spy_city_cursor_x, city_cursor_x, int32_t);
CIV3_GLOBAL(spy_city_cursor_y, city_cursor_y, int32_t);

int32_t screen_w(rc::Cpu& c) { return civ3::the_scenario(c).screen_width().get(); }
int32_t screen_h(rc::Cpu& c) { return civ3::the_scenario(c).screen_height().get(); }
int32_t me(rc::Cpu& c) { return civ3::the_main_screen(c).screen_player().get(); }

bool in_game(rc::Cpu& c, int32_t p) { return (the_game(c).player_bits() & (1u << (player(c, u32(p)).id() & 31))) != 0; }

// The screen's corner, centred; its size is the background sprite's.
int32_t left_of(rc::Cpu& c, uint32_t self) { return (screen_w(c) - EspionageState(c, self).background().width().get()) / 2; }
int32_t top_of(rc::Cpu& c, uint32_t self) { return (screen_h(c) - EspionageState(c, self).background().height().get()) / 2; }

uint32_t label(rc::Cpu& c, uint32_t depth, uint32_t offset) {
	return civ3::direct_at<civ3::engine::text_buffer_check_ptr>(c, depth,
		civ3::StringPool(c, civ3::the_text_buffer(c).addr), civ3::text_labels(c)[offset / sizeof(uint32_t)].get()).addr;
}

// Whether the screen's player has explored the city's tile.
bool city_known(rc::Cpu& c, uint32_t depth, City city) {
	const int32_t half = the_map(c).width().get() >> 1;
	const uint32_t index = (u32(half) * static_cast<uint16_t>(city.y().get()) + (static_cast<uint16_t>(city.x().get()) >> 1)) & 0xffff;
	const Tile tile = direct_at<civ3::map::tile>(c, depth, the_map(c), static_cast<int32_t>(index));
	return (tile.explored() & (1u << (player(c, u32(me(c))).id() & 31))) != 0;
}

// The agent a civilization's row starts with: the diplomat where the slot
// allows one, else the spy, or none.
int32_t first_agent(rc::Cpu& c, uint32_t depth) {
	const Player p = player(c, u32(me(c)));
	if (p.espionage()[0].can_run_mission_at(c, depth)) return 0;
	return p.espionage()[1].can_run_mission_at(c, depth) ? 1 : -1;
}

// The cities of the civilization selected that the player knows.
void count_cities(rc::Cpu& c, uint32_t depth, uint32_t self) {
	Field<int32_t> count = EspionageState(c, self).city_count();
	count = 0;
	const IdList cities = the_city_list(c);
	for (int32_t id = 0; id <= cities.last(); ++id) {
		const uint32_t at = cities.object(id);
		if (!at) continue;
		const int32_t civ = EspionageState(c, self).civs()[u32(EspionageState(c, self).selected().get())].get();
		if (City(c, at).owner() != civ || !city_known(c, depth, City(c, at))) continue;
		count = count.get() + 1;
	}
}

// The list's scroll bar, shown where the cities take more than its rows.
void show_cities_bar(rc::Cpu& c, uint32_t depth, uint32_t self) {
	const ScrollBar bar = EspionageState(c, self).bars()[1];
	if (EspionageState(c, self).city_count().get() > 0xd) {
		EspionageState(c, self).first_shown()[1] = 0;
		direct_at<scroll_bar_set_range>(c, depth, bar, 0, EspionageState(c, self).city_count().get() - 0xd);
		::civ3::Window(c, bar.addr).open_at(c, depth, 0);
	} else {
		::civ3::Window(c, bar.addr).close_at(c, depth);
	}
}

// The screen run anew on row `row`, unless the network game is paused.
void reopen(rc::Cpu& c, uint32_t depth, uint32_t self, int32_t row) {
	if (civ3::direct_at<civ3::net::is_multiplayer>(c, depth) && the_mp_object(c).paused().get()) {
		const uint32_t text = label(c, depth, 0x80);
		civ3::direct_at<civ3::ui::message_log_add>(c, depth, civ3::the_main_gui(c), text, -1, -1);
		return;
	}
	direct_at<espionage_screen_setup>(c, depth, self, row);
	direct_at<window_open>(c, depth, Window(c, self), 0u);
	EspionageState(c, self).ok_button().control().form().window().open_at(c, depth, 0);
	EspionageState(c, self).close_button().control().form().window().open_at(c, depth, 0);
	civ3::direct_at<civ3::ui::close_popups>(c, depth, false);
	Window(c, self).run_at(c, depth, 0, 0, 0);
}

// The sprite of a control: 1 hovered, 2 on, else 0.
uint32_t state_of(bool hovered, bool on) { return hovered ? 1 : on ? 2 : 0; }

// The control under the pointer, from the second surface's pixel.
void hover_at(rc::Cpu& c, uint32_t self, int32_t x, int32_t y) {
	const uint32_t pixel = civ3::direct<civ3::engine::surface_get_pixel>(c, EspionageState(c, self).hit_surface(),
		u32(x), u32(y));
	EspionageState(c, self).hover() = pixel == 0xff ? ~0u : pixel;
}

// The part of the screen where the missions are.
bool over_missions(int32_t x, int32_t y, int32_t x0, int32_t y0) {
	return x > x0 + 0x183 && x < x0 + 0x2a8 && y > y0 + 0x5e && y < y0 + 0x1bf;
}

} // namespace

void espionage_screen_open(rc::Cpu& c, uint32_t self, int32_t row) { reopen(c, 4, self, row); }

void espionage_screen_setup(rc::Cpu& c, uint32_t self, int32_t row) {
	// The surface and the screen's rectangle, where the original's frame has
	// them; the calls go below it.
	constexpr uint32_t depth = 0x2f0;
	const Frame frame(c);
	const Surface surface = frame.local<Surface>(0x2c4);
	const UiRect rect = frame.local<UiRect>(0x2d4);
	civ3::direct_at<civ3::engine::surface_construct>(c, depth, surface);
	EspionageState(c, self).open() = 1;
	EspionageState(c, self).cursor_set() = 0;
	civ3::direct_at<civ3::engine::surface_init>(c, depth, surface, u32(screen_w(c)),
		u32(screen_h(c)), 0, 1, 0, 0);
	const auto read_art = [&](uint32_t name) {
		const uint32_t path =
		    direct_at<paths::scenario_resolve>(c, depth, civ3::the_scenario(c), gaddr<const char>(name), true).addr;
		civ3::direct_at<civ3::engine::pcx_read>(c, depth, surface, path, 0, 0, 0x100, 1);
	};
	const auto copy = [&](Sprite sprite, uint32_t x, uint32_t y, uint32_t w, uint32_t h) {
		civ3::direct_at<civ3::engine::sprite_copy_surface>(c, depth, sprite,
			surface, static_cast<int32_t>(x), static_cast<int32_t>(y), static_cast<int32_t>(w),
			static_cast<int32_t>(h), 1, 1);
	};
	read_art(::source_literals::str_art_espionage_background.ptr().addr);
	uint32_t w = 0, h = 0;
	if (const uint32_t jgl = surface.jgl_surface().get()) {
		h = civ3::engine::WindowSurface(c, jgl).height_at(c, depth);
		w = civ3::engine::WindowSurface(c, surface.jgl_surface().get()).width_at(c, depth);
	}
	copy(EspionageState(c, self).background(), 0, 0, w, h);
	read_art(::source_literals::str_art_espionage_parts.ptr().addr);
	copy(EspionageState(c, self).row_sprites()[0], 2, 0, 0x141, 0x30);
	copy(EspionageState(c, self).row_sprites()[2], 2, 0x38, 0x141, 0x30);
	copy(EspionageState(c, self).row_sprites()[1], 2, 0x150, 0x141, 0x30);
	for (uint32_t k = 0; k < 4; ++k) copy(EspionageState(c, self).city_sprites()[k], 1, 0xc3 + 0x23 * k, 0x100, 0x18);
	copy(EspionageState(c, self).button_sprites()[0], 0x123, 0xf9, 0x18, 0x18);
	copy(EspionageState(c, self).plain_button(), 0x123, 0x11b, 0x18, 0x18);
	copy(EspionageState(c, self).embassy_icon(), 1, 0x79, 0x18, 0x18);
	copy(EspionageState(c, self).spy_icon(), 1, 0x9e, 0x18, 0x18);
	read_art(::source_literals::str_art_espionage_parts2.ptr().addr);
	copy(EspionageState(c, self).button_sprites()[1], 0, 0, 0x18, 0x18);
	copy(EspionageState(c, self).button_sprites()[2], 0, 0x19, 0x18, 0x18);
	civ3::direct_at<civ3::engine::surface_release>(c, depth, surface);

	const int32_t x0 = left_of(c, self), y0 = top_of(c, self);
	rect.left() = 0;
	rect.top() = 0;
	rect.right() = screen_w(c);
	rect.bottom() = screen_h(c);
	if (direct_at<engine::window_set_rect>(c, depth, Form(c, self), rect, gaddr<const char>(0), 0,
	                                       Window(c, 0), Window(c, 0), engine::WindowFrameMetrics(c, 0))) {
		civ3::direct_at<civ3::engine::surface_destruct>(c, depth, surface);
		return;
	}
	EspionageState(c, self).restart() = 0;
	civ3::direct_at<civ3::engine::form_clear>(c, depth, civ3::Form(c, self), 0x80000000);
	const auto make_button = [&](Button button, int32_t id, int32_t x, const Array<Sprite, 3>& sprites, uint32_t tooltip) {
		direct_at<button_create>(c, depth, button, gaddr<const char>(0), id, x, y0 + 0x2da, sprites[0].width().get(),
		                         sprites[0].height().get(), gaddr<void>(self), 0u);
		for (uint32_t k = 0; k < 3; ++k) button.images()[k] = sprites[k].addr;
		direct_at<button_set_tooltip>(c, depth, button, gaddr<const char>(label(c, depth, tooltip)));
		button.unknown_630() = 0;
		::civ3::Window(c, button.addr).close_at(c, depth);
	};
	make_button(EspionageState(c, self).ok_button(), 0, x0 + 0x3c0, civ3::ok_button_sprites(c), 0x374);
	make_button(EspionageState(c, self).close_button(), -1, x0 + 0x3de, civ3::close_button_sprites(c), 0x378);
	EspionageState(c, self).hover() = -1;
	civ3::direct_at<civ3::engine::surface_init>(c, depth, EspionageState(c, self).hit_surface(), u32(screen_w(c)),
		u32(screen_h(c)), 8, 1, 0, 0);
	civ3::direct_at<civ3::engine::surface_fill>(c, depth, EspionageState(c, self).hit_surface(), 0, 0,
		u32(screen_w(c)), u32(screen_h(c)), 0xff);

	// The civilizations it lists: the others in the game that the player has
	// met, or all of them with the debug bits' 4 outside a network game.
	Field<int32_t> count = EspionageState(c, self).civ_count();
	count = 0;
	Game game = the_game(c);
	const auto multiplayer = [&] { return static_cast<uint8_t>(civ3::direct_at<civ3::net::is_multiplayer>(c, depth)) != 0; };
	for (int32_t p = 0; p < 32; ++p) {
		EspionageState(c, self).civs()[u32(p)] = -1;
		if (!in_game(c, p) || p == 0 || p == me(c)) continue;
		if (!(player(c, u32(me(c))).contact()[u32(p)] & 1)) {
			if (multiplayer()) continue;
			if (multiplayer()) game.debug_bits() &= ~0x0cu;
			if ((game.debug_bits() & 4) != 4) continue;
		}
		EspionageState(c, self).civs()[u32(count.get())] = p;
		count = count.get() + 1;
	}
	const int32_t selected = row == -1 ? (count.get() ? 0 : -1) : row;
	EspionageState(c, self).selected() = selected;
	EspionageState(c, self).chosen() = selected == -1 ? ~0u : EspionageState(c, self).civs()[u32(selected)].get();
	EspionageState(c, self).target() = -1;
	EspionageState(c, self).mission() = -1;
	EspionageState(c, self).level() = -1;
	EspionageState(c, self).agent() = selected == -1 ? -1 : first_agent(c, depth);
	EspionageState(c, self).city_count() = 0;
	civ3::direct_at<civ3::ui::scroll_bar_defaults_large>(c, depth);
	EspionageState(c, self).first_shown()[1] = 0;
	civ3::direct_at<civ3::ui::scroll_bar_create>(c, depth, EspionageState(c, self).bars()[1], x0 + 0x3d1,
		y0 + 0x6a, 0x14, 0x138, self, 1, 0);
	if (count.get()) count_cities(c, depth, self);
	show_cities_bar(c, depth, self);
	if (count.get() > 10) {
		const int32_t last = count.get() - 10;
		EspionageState(c, self).first_shown()[0] = row == -1 ? 0 : last < row ? last : row;
		const ScrollBar bar = EspionageState(c, self).bars()[0];
		civ3::direct_at<civ3::ui::scroll_bar_create>(c, depth, civ3::ScrollBar(c, bar.addr), x0 + 0xe, y0 + 0x5f,
			0x14, 0x24e, self, 0, 0);
		direct_at<scroll_bar_set_range>(c, depth, bar, 0, count.get() - 10);
		direct_at<scroll_bar_set_position>(c, depth, bar, EspionageState(c, self).first_shown()[0].get());
	}
	civ3::direct_at<civ3::engine::surface_destruct>(c, depth, surface);
}

int32_t espionage_screen_city_state(rc::Cpu& c, uint32_t self, City city, int32_t row) {
	const int32_t mission = EspionageState(c, self).mission().get();
	if (mission == -1) return 3;
	const Player civ = player(c, u32(EspionageState(c, self).civs()[u32(EspionageState(c, self).selected().get())].get()));
	if (civ3::the_scenario(c).governments()[u32(civ.government().get())].immune_to() == mission) return 3;
	// These missions aim at any city; the others only at the capital.
	if (mission != 1 && mission != 6 && mission != 7) return city.id() != civ.capital() ? 3 : 2;
	if (EspionageState(c, self).hover().get() - 0x29 == row) return 1;
	return city.id() != EspionageState(c, self).target().get() ? 0 : 2;
}

void espionage_screen_draw(rc::Cpu& c, uint32_t self) {
	const int32_t chosen = EspionageState(c, self).chosen().get();
	if (chosen > 0 && !in_game(c, chosen)) {
		::civ3::Window(c, self).close(c);
		reopen(c, 0, self, -1);
		return;
	}
	const int32_t mine = me(c);
	if (!in_game(c, mine)) {
		EspionageState(c, self).open() = 0;
		::civ3::Window(c, self).close(c);
		return;
	}
	const Player player_me = player(c, u32(mine));
	const Game game = the_game(c);
	const EspionageState screen(c, self);
	const Surface surface = screen.form().surface();
	const Surface hit = screen.hit_surface();
	const uint32_t temp = civ3::temp_str(c).addr;
	const int32_t x0 = left_of(c, self), y0 = top_of(c, self);
	const auto draw_sprite = [&](Sprite sprite, int32_t x, int32_t y) {
		civ3::direct<civ3::engine::sprite_draw>(c, sprite, surface,
			u32(x), u32(y), civ3::Palette(c, 0));
	};
	const auto draw_keyed = [&](Sprite sprite, int32_t x, int32_t y, int32_t key) {
		civ3::direct<civ3::engine::sprite_draw_keyed>(c, sprite, hit,
			u32(x), u32(y), u32(key), civ3::Palette(c, 0));
	};
	const auto style = [&](uint32_t color) { civ3::direct<civ3::engine::surface_set_style0>(c,
		surface, color, ~0u, 2, 2); };
	// The colours are RGB555's: the original asks jgl's IsRGB565 (slot 0xb4)
	// for each, even black, which answers 0 (jgl/include/jgl/surface.h,
	// SurfaceFormat).
	const auto black = [&] { style(0x80000000); };
	const auto yellow = [&] { style(0x80007fd9); };
	const auto white = [&] { style(0x80007fff); };
	const auto grey = [&] { style(0x800056b5); };
	const auto font = [&](uint32_t size) { return civ3::ui::font_get_at(c, 0, size, 0, 0).addr; };
	const auto set_font = [&](uint32_t size) { civ3::direct<civ3::engine::surface_set_font>(c,
		surface, civ3::DrawingFont(c, font(size)), civ3::DrawingFont(c, 0),
		civ3::DrawingFont(c, 0), civ3::DrawingFont(c, 0)); };
	const auto text = [&](uint32_t at, int32_t x, int32_t y) {
		return static_cast<int32_t>(civ3::direct<civ3::engine::surface_draw_text>(c, surface, at,
			u32(x), u32(y), Bytes(c, at).str().size()));
	};
	const auto label_text = [&](uint32_t offset, int32_t x, int32_t y) {
		const uint32_t at = label(c, 0, offset);
		return at ? text(at, x, y) : x;
	};
	const auto text_at = [&](uint32_t with, uint32_t at, int32_t x, int32_t y) {
		civ3::direct<civ3::engine::surface_draw_text_at>(c, surface, civ3::DrawingFont(c, with),
			at, u32(x), u32(y), Bytes(c, at).str().size());
	};
	const auto append = [&](uint32_t at) { Bytes(c, temp).strcat(Bytes(c, at)); };
	const auto yes_no = [&](bool yes) { return yes ? 0xbe4u : 0xbe0u; };
	const auto gold = [&] { return static_cast<int32_t>(u32(player_me.gold_key().get()) + u32(player_me.gold_rest().get())); };

	draw_sprite(screen.background(), x0, y0);
	civ3::direct<civ3::engine::surface_fill>(c, hit, 0, 0, u32(screen_w(c)), u32(screen_h(c)),
		0xff);
	black();
	const int32_t center = screen.background().width().get() / 2 + x0;
	const uint32_t title = label(c, 0, 0xba0);
	const uint32_t title_font = font(0x18);
	if (title)
		civ3::direct<civ3::engine::surface_draw_text_centered_at_with_font>(c, surface,
			civ3::DrawingFont(c, title_font), title, u32(center), u32(y0 + 0x14), Bytes(c, title).str().size());
	set_font(0x12);
	label_text(0xba4, x0 + 0x18b, y0 + 0x55);
	label_text(0xba8, x0 + 0x18b, y0 + 0x89);
	label_text(0xbac, x0 + 0x2c7, y0 + 0x55);
	label_text(0xbb0, x0 + 0x2c7, y0 + 0x1f4);
	temp_str(c).bytes()[0] = 0;
	append(civ3::direct<civ3::players::civ_formal_name>(c, civ3::Player(c, player_me.addr)).addr);
	append(::civ3::source_literals::str_space.ptr().addr);
	append(::civ3::source_literals::str_hyphen.ptr().addr);
	append(::civ3::source_literals::str_space.ptr().addr);
	append(label(c, 0, 0xbb4));
	text(temp, x0 + 0x18b, y0 + 0x1f4);
	set_font(0x10);
	label_text(0x24c, x0 + 0x193, y0 + 0x20c);
	temp_str(c).bytes()[0] = 0;
	char digits[12];
	*std::to_chars(digits, digits + 11, gold()).ptr = 0;
	Bytes(c, temp).strcpy(digits);
	append(::civ3::source_literals::str_space.ptr().addr);
	append(label(c, 0, 0x360));
	text(temp, x0 + 0x19a, y0 + 0x229);

	// What the player's civilization has: its four lines, each a yellow
	// label and a white answer after it.
	const int32_t lines_x = x0 + 0x193;
	yellow();
	const int32_t after = label_text(0xbb8, lines_x, y0 + 0x249);
	white();
	label_text(yes_no(direct<players::knows_tech_with_flags>(c, player_me, 1u)), after + 6, y0 + 0x249);
	yellow();
	label_text(0xbbc, lines_x, y0 + 0x262);
	white();
	label_text(yes_no(direct<player_knows_building_with_flags>(c, player_me, 0x80u)), after + 6, y0 + 0x262);
	yellow();
	const int32_t after_2 = label_text(0xbc0, lines_x, y0 + 0x27b);
	white();
	label_text(yes_no(direct<players::count_wonders_with_small_flag>(c, player_me, 0x80u, City(c, 0)) != 0), after_2 + 6, y0 + 0x27b);
	yellow();
	const int32_t after_3 = label_text(0xbc4, lines_x, y0 + 0x294);
	white();
	const int32_t spy_level = civ3::the_scenario(c).governments()[u32(player_me.government().get())].spy_level();
	text(the_scenario(c).experience()[spy_level].name().addr, after_3 + 6, y0 + 0x294);
	yellow();

	// The civilizations' rows: as many as the players but the player and the
	// barbarians, of which it shows ten.
	const auto others = [&] { return static_cast<int32_t>(civ3::direct<civ3::game::count_bits>(c,
		game.player_bits().get())) - 2; };
	const Civilopedia pedia = civ3::the_civilopedia(c);
	for (int32_t k = screen.first_shown()[0].get(); k < others(); ++k) {
		const int32_t row = k - screen.first_shown()[0].get();
		if (row >= 10) break;
		const int32_t y = y0 + 0x5c + row * 0x3a, x = x0 + 0x34;
		draw_sprite(screen.row_sprites()[state_of(screen.hover().get() == k, screen.selected().get() == k)], x, y);
		if (k >= screen.civ_count().get()) {
			const uint32_t name = label(c, 0, 0xbc8);
			const uint32_t with = font(0x10);
			if (name) text_at(with, name, x + 0x3a, y + 0x12);
			continue;
		}
		const uint32_t civ = u32(screen.civs()[u32(k)].get());
		const int32_t link = direct<civilopedia_link>(c, pedia, player(c, civ).race().get(), 0xc);
		const CivilopediaEntry entry = pedia.entry(link);
		entry.draw_icon(c, x + 6, y + 6, self);
		text_at(font(0x10), entry.name().addr, x + 0x3a, y + 0x12);
		draw_keyed(screen.row_sprites()[0], x, y, k);
		if (player_me.embassy()[civ]) draw_sprite(screen.embassy_icon(), x + 0x100, y + 0xe);
		if (player_me.spy()[civ]) draw_sprite(screen.spy_icon(), x + 0x122, y + 0xe);
	}

	// The two agents' buttons: on where the player has that agent and a
	// civilization is selected.
	const int32_t agent_x = x0 + 0x192, buttons_y = y0 + 0x6b;
	const auto plain_width = [&] { return screen.plain_button().width().get(); };
	const auto agent_button = [&](int32_t k, uint32_t name, int32_t text_x) {
		const int32_t x = agent_x + (k ? 0x7d : 0);
		if (screen.selected().get() != -1 && player_me.espionage()[u32(k)].can_run_mission(c)) {
			yellow();
			draw_sprite(screen.button_sprites()[state_of(screen.hover().get() - 0x36 == k, screen.agent().get() == k)], x, buttons_y);
			draw_keyed(screen.plain_button(), x, buttons_y, 0x36 + k);
		} else {
			grey();
			draw_sprite(screen.plain_button(), x, buttons_y);
		}
		const int32_t to = plain_width() + agent_x + text_x;
		const uint32_t at = label(c, 0, name);
		const uint32_t with = font(0xe);
		if (at) text_at(with, at, to, buttons_y + 6);
	};
	agent_button(0, 0x108, 5);
	agent_button(1, 0xbcc, 0x82);

	// The missions, each lit where the agent chosen can run it.
	const Ptr<biq::Espionage> records = the_scenario(c).espionage();
	const auto civ_selected = [&] { return u32(screen.civs()[u32(screen.selected().get())].get()); };
	const auto can_run = [&](uint32_t k, int32_t m) {
		const civ3::Espionage e = player_me.espionage()[k];
		if (!(records[u32(m)].performed_by() & e.kind())) return false;
		// Where the player has no embassy or spy there yet, these two ask
		// about the player itself.
		const uint32_t civ = civ_selected();
		uint32_t target = civ;
		if ((m == 0 && !player_me.embassy()[civ]) || (m == 4 && !player_me.spy()[civ])) target = u32(mine);
		return static_cast<uint8_t>(civ3::direct<civ3::espionage::can_run>(c, civ3::Espionage(c, e.addr), m,
			static_cast<int32_t>(target))) != 0;
	};
	for (int32_t m = 0; m < 9; ++m) {
		const int32_t y = y0 + 0xa1 + m * (screen.plain_button().height().get() + 8);
		set_font(0xe);
		temp_str(c).bytes()[0] = 0;
		append(records[u32(m)].name().addr);
		const bool lit = (screen.agent().get() == 0 && can_run(0, m) && !player_me.at_war()[civ_selected()]) ||
		                 (screen.agent().get() == 1 && can_run(1, m));
		if (lit) {
			yellow();
			draw_sprite(screen.button_sprites()[state_of(screen.hover().get() - 0x20 == m, screen.mission().get() == m)], agent_x, y);
			draw_keyed(screen.plain_button(), agent_x, y, m + 0x20);
		} else {
			grey();
			draw_sprite(screen.plain_button(), agent_x, y);
		}
		text(temp, plain_width() + agent_x + 5, y + 6);
	}

	// The cities: the selected civilization's that the player knows, from the
	// first shown, noted by row for a click.
	black();
	int32_t shown = 0, id = 0;
	const IdList cities = the_city_list(c);
	uint32_t city = 0;
	for (int32_t row = 0; row < 0xd; ++row) {
		const int32_t y = y0 + 0x6a + screen.city_sprites()[0].height().get() * row, x = x0 + 0x2ce;
		if (shown >= screen.city_count().get()) {
			screen.row_cities()[u32(row)] = -1;
			draw_sprite(screen.city_sprites()[3], x, y);
			continue;
		}
		for (; id <= cities.last(); ++id) {
			city = cities.object(id);
			if (!city) continue;
			const int32_t selected = screen.selected().get();
			if (selected != -1 && City(c, city).owner() != screen.civs()[u32(selected)].get()) continue;
			if (city_known(c, 0, City(c, city)) && shown++ >= screen.first_shown()[1].get()) break;
		}
		screen.row_cities()[u32(row)] = id;
		const int32_t state = direct<espionage_screen_city_state>(c, self, City(c, city), row);
		draw_sprite(screen.city_sprites()[u32(state)], x, y);
		if (state != 3) draw_keyed(screen.city_sprites()[0], x, y, row + 0x29);
		const uint32_t with = font(0xe);
		text_at(with, City(c, city).name().addr, x0 + 0x2d8, y + 6);
		++id;
	}

	// The levels' buttons, each with its cost where the player can pay it.
	const int32_t mission = screen.mission().get();
	const bool leveled = mission == 2 || mission == 5 || mission == 7 || mission == 8 || mission == 3;
	const int32_t levels_x = x0 + 0x2d8;
	static constexpr uint32_t percents[] = {100, 150, 200};
	for (int32_t k = 0; k < 3; ++k) {
		const int32_t y = y0 + 0x20e + 0x20 * k;
		int32_t cost = -1;
		if (screen.target().get() != -1) {
			const civ3::Espionage e = player_me.espionage()[screen.agent().get() == 1 ? 1 : 0];
			const int32_t base = direct<espionage::cost>(c, e, mission, screen.target().get());
			cost = static_cast<int32_t>(u32(base) * (leveled ? percents[k] : 100)) / 100;
		}
		if (screen.target().get() != -1 && cost > 0 && cost <= gold() && (k == 2 || leveled)) {
			yellow();
			draw_keyed(screen.plain_button(), levels_x, y, k + 0x38);
			draw_sprite(screen.button_sprites()[state_of(screen.hover().get() - 0x38 == k, screen.level().get() == k)], levels_x, y);
		} else {
			grey();
			draw_sprite(screen.plain_button(), levels_x, y);
		}
		const int32_t end = label_text(0xbd0 + 4 * u32(k), plain_width() + levels_x + 5, y + 6);
		if (cost > 0) {
			temp_str(c).bytes()[0] = 0;
			civ3::crt::format(c, temp, ::source_literals::str_espionage_cost.ptr().addr,
				static_cast<int32_t>(u32(cost)),
				civ3::crt::string_arg(c, label(c, 0, 0x360)));
			text(temp, end, y + 6);
		}
	}

	// The go and leave buttons, on once a level is chosen.
	const int32_t last_y = y0 + 0x280;
	const auto last_button = [&](int32_t x, int32_t key, uint32_t name) {
		if (screen.level().get() != -1) {
			yellow();
			draw_keyed(screen.plain_button(), x, last_y, key);
			draw_sprite(screen.button_sprites()[u32(screen.hover().get() == key ? 1 : 0)], x, last_y);
		} else {
			grey();
			draw_sprite(screen.plain_button(), x, last_y);
		}
		label_text(name, plain_width() + x + 5, last_y + 6);
	};
	last_button(levels_x, 0x3b, 0xbdc);
	last_button(levels_x + 0x82, 0x3c, 0x378);
}

void espionage_screen_close(rc::Cpu& c, uint32_t self) {
	const bool shown = civ3::direct<civ3::engine::window_shown>(c, civ3::Window(c, self)) != 0;
	direct<window_close>(c, Window(c, self));
	EspionageState(c, self).bars()[0].form().window().close(c);
	EspionageState(c, self).first_shown()[0] = 0;
	EspionageState(c, self).bars()[1].form().window().close(c);
	EspionageState(c, self).first_shown()[1] = 0;
	if (!shown) return;
	civ3::direct<civ3::game::play_sound_effect>(c, 0);
	civ3::direct<civ3::engine::surface_release>(c, EspionageState(c, self).hit_surface());
	const EspionageState screen(c, self);
	const auto release = [&](const auto& sprites) {
		for (uint32_t k = 0; k < sprites.count; ++k)
			civ3::direct<civ3::engine::sprite_release>(c, sprites[k]);
	};
	release(screen.row_sprites());
	release(screen.city_sprites());
	release(screen.button_sprites());
	civ3::direct<civ3::engine::sprite_release>(c, screen.embassy_icon());
	civ3::direct<civ3::engine::sprite_release>(c, screen.spy_icon());
	EspionageState(c, self).ok_button().control().form().window().reset(c);
	EspionageState(c, self).close_button().control().form().window().reset(c);
	civ3::direct<civ3::engine::sprite_release>(c, EspionageState(c, self).background());
	civ3::direct<civ3::engine::form_reset>(c, civ3::Form(c, self));
}

void espionage_screen_on_button(rc::Cpu& c, uint32_t self, int32_t id) {
	if (id != -1 && id != 0) return;
	EspionageState(c, self).open() = 0;
	::civ3::Window(c, self).close(c);
}

int32_t espionage_screen_on_key(rc::Cpu& c, uint32_t self, int32_t, int32_t key) {
	if (key == 0xd || key == 0x1b) {
		EspionageState(c, self).open() = 0;
		::civ3::Window(c, self).close(c);
	}
	return 1;
}

void espionage_screen_scrolled(rc::Cpu& c, uint32_t self, int32_t bar, int32_t position) {
	EspionageState(c, self).first_shown()[u32(bar)] = position;
	::civ3::Window(c, self).refresh(c);
}

void espionage_screen_on_wheel(rc::Cpu& c, uint32_t self, int32_t delta, int32_t x, int32_t y) {
	uint32_t bar;
	if (x >= 0 && x <= 0x184 && y <= 0x2c8 && y >= 0x3e) {
		bar = 0;
		if (!civ3::direct<civ3::engine::window_shown>(c, EspionageState(c, self).bars()[0].form().window())) return;
	} else {
		if (x < 0x2be || x > 0x3f0 || y > 0x1a9 || y < 0x5e) return;
		bar = 1;
		if (!civ3::direct<civ3::engine::window_shown>(c, EspionageState(c, self).bars()[1].form().window())) return;
	}
	civ3::direct<civ3::engine::tooltip_hide>(c);
	Field<int32_t> first = EspionageState(c, self).first_shown()[bar];
	int32_t position = first.get();
	if (delta > 0) {
		if (position <= 0) return;
		--position;
	} else {
		if (delta == 0) return;
		const int32_t last = bar == 1 ? EspionageState(c, self).city_count().get() - 0xd : EspionageState(c, self).civ_count().get() - 0xa;
		if (position >= last) return;
		++position;
	}
	first = position;
	direct<scroll_bar_set_position>(c, EspionageState(c, self).bars()[bar], position);
	::civ3::Window(c, self).refresh(c);
}

void espionage_screen_on_move(rc::Cpu& c, uint32_t self, int32_t x, int32_t y) {
	const int32_t before = EspionageState(c, self).hover().get();
	const int32_t x0 = left_of(c, self), y0 = top_of(c, self);
	hover_at(c, self, x, y);
	const int32_t now = EspionageState(c, self).hover().get();
	if (over_missions(x, y, x0, y0) || (now != before && now != -1 && now < 0x20)) {
		if ((the_game(c).preferences() & 0x80000) && !EspionageState(c, self).cursor_set().get()) {
			civ3::direct<civ3::engine::window_set_cursor_image>(c, civ3::Window(c, self),
				gaddr<Sprite>(spy_city_cursor(c).addr), spy_city_cursor_x(c).get(), spy_city_cursor_y(c).get());
			EspionageState(c, self).cursor_set() = 1;
		}
		if (civ3::direct<civ3::engine::feedback_on>(c)) civ3::direct<civ3::engine::feedback_play>(c,
			::civ3::source_literals::str_mouseoverright.ptr().addr);
	} else if ((now < 0 || now > 0x20) && EspionageState(c, self).cursor_set().get()) {
		civ3::direct<civ3::engine::window_set_cursor>(c, civ3::Window(c, self), 0x7f00);
		EspionageState(c, self).cursor_set() = 0;
	}
	if (before != now) ::civ3::Window(c, self).refresh(c);
}

void espionage_screen_on_right(rc::Cpu& c, uint32_t self, int32_t x, int32_t y) {
	const int32_t x0 = left_of(c, self), y0 = top_of(c, self);
	hover_at(c, self, x, y);
	const Civilopedia pedia = civ3::the_civilopedia(c);
	if (over_missions(x, y, x0, y0)) {
		const auto entry = civ3::direct<civ3::ui::civilopedia_find_key>(c,
			civ3::Civilopedia(c, pedia.addr), ::source_literals::str_gcon_espionage_missions.ptr().addr);
		direct<civilopedia_show_entry>(c, pedia, entry, static_cast<uint8_t>(1));
	}
	const int32_t hover = EspionageState(c, self).hover().get();
	if (hover == -1 || hover >= 0x20) return;
	const int32_t race = player(c, u32(EspionageState(c, self).civs()[u32(hover)].get())).race();
	direct<civilopedia_show_entry>(c, pedia, direct<civilopedia_link>(c, pedia, race, 0xc), static_cast<uint8_t>(1));
}

void espionage_screen_on_left(rc::Cpu& c, uint32_t self, int32_t x, int32_t y) {
	// The mission's choice, where the original's frame has it; the calls go
	// below it.
	constexpr uint32_t depth = 0x18;
	const EspionageChoice choice = Frame(c).local<EspionageChoice>(8);
	const auto civ_selected = [&] { return EspionageState(c, self).civs()[u32(EspionageState(c, self).selected().get())].get(); };
	const uint32_t pixel = civ3::direct_at<civ3::engine::surface_get_pixel>(c, depth,
		EspionageState(c, self).hit_surface(), u32(x), u32(y));
	const int32_t hit = pixel == 0xff ? -1 : static_cast<int32_t>(pixel);
	EspionageState(c, self).hover() = hit;
	if (hit == -1) return;
	if (hit < 0x20 && hit != EspionageState(c, self).selected().get()) {
		EspionageState(c, self).selected() = hit;
		EspionageState(c, self).chosen() = EspionageState(c, self).civs()[u32(hit)].get();
		EspionageState(c, self).target() = -1;
		EspionageState(c, self).mission() = -1;
		EspionageState(c, self).level() = -1;
		EspionageState(c, self).agent() = first_agent(c, depth);
		count_cities(c, depth, self);
		show_cities_bar(c, depth, self);
	}
	if (hit >= 0x36 && hit < 0x38 && hit - 0x36 != EspionageState(c, self).agent().get()) {
		EspionageState(c, self).agent() = hit - 0x36;
		EspionageState(c, self).target() = -1;
		EspionageState(c, self).mission() = -1;
		EspionageState(c, self).level() = -1;
	}
	if (hit >= 0x20 && hit < 0x29 && hit - 0x20 != EspionageState(c, self).mission().get()) {
		const int32_t m = hit - 0x20;
		EspionageState(c, self).mission() = m;
		EspionageState(c, self).level() = -1;
		EspionageState(c, self).target() = m == 1 || m == 6 || m == 7 ? -1 : player(c, u32(civ_selected())).capital().get();
	}
	if (hit >= 0x29 && hit < 0x36) {
		const int32_t city = EspionageState(c, self).row_cities()[u32(hit - 0x29)].get();
		if (city != EspionageState(c, self).target().get()) {
			EspionageState(c, self).target() = city;
			EspionageState(c, self).level() = -1;
		}
	}
	if (hit >= 0x38 && hit < 0x3b) EspionageState(c, self).level() = hit - 0x38;
	if (hit < 0x3b || hit >= 0x3d) {
		::civ3::Window(c, self).refresh_at(c, depth);
		return;
	}
	::civ3::Window(c, self).close_at(c, depth);
	if (hit == 0x3b) {
		const int32_t target = EspionageState(c, self).target().get(), chosen = EspionageState(c, self).chosen().get();
		const uint32_t city = the_city_list(c).object(target);
		if (civ_selected() == chosen && in_game(c, chosen) && city && City(c, city).owner() == chosen) {
			choice.city() = target;
			choice.level() = EspionageState(c, self).level().get();
			const civ3::Espionage agent = player(c, u32(me(c))).espionage()[EspionageState(c, self).agent().get() == 0 ? 0 : 1];
			direct_at<espionage::start>(c, depth, agent, EspionageState(c, self).mission().get(), chosen, gaddr<EspionageChoice>(choice.addr));
		}
	}
	if (civ3::direct_at<civ3::net::is_multiplayer>(c, depth) && hit == 0x3b) {
		EspionageState(c, self).restart() = 1;
		return;
	}
	reopen(c, depth, self, civ_selected() == EspionageState(c, self).chosen().get() ? EspionageState(c, self).selected().get() : -1);
}

bool player_knows_building_with_flags(rc::Cpu& c, Player self, uint32_t flags) {
	const Ptr<biq::Building> buildings = civ3::the_scenario(c).buildings();
	for (int32_t b = 0; b < the_scenario(c).building_count().get(); ++b) {
		const biq::Building record = buildings[u32(b)];
		if (!(record.small_wonder_flags() & flags)) continue;
		const int32_t tech = record.required_tech();
		if (tech == -1) return true;
		if (tech != the_scenario(c).tech_count().get() && (the_game(c).per_tech_1()[u32(tech)] & (1 << (self.id() & 31)))) return true;
	}
	return false;
}

} // namespace civ3::ui

CIV3_ADAPTER(espionage_screen_open, civ3::ui::espionage_screen_open);
CIV3_ADAPTER(espionage_screen_setup, civ3::ui::espionage_screen_setup);
CIV3_ADAPTER(espionage_screen_draw, civ3::ui::espionage_screen_draw);
CIV3_ADAPTER(espionage_screen_city_state, civ3::ui::espionage_screen_city_state);
CIV3_ADAPTER(espionage_screen_close, civ3::ui::espionage_screen_close);
CIV3_ADAPTER(espionage_screen_on_button, civ3::ui::espionage_screen_on_button);
CIV3_ADAPTER(espionage_screen_on_key, civ3::ui::espionage_screen_on_key);
CIV3_ADAPTER(espionage_screen_scrolled, civ3::ui::espionage_screen_scrolled);
CIV3_ADAPTER(espionage_screen_on_wheel, civ3::ui::espionage_screen_on_wheel);
CIV3_ADAPTER(espionage_screen_on_move, civ3::ui::espionage_screen_on_move);
CIV3_ADAPTER(espionage_screen_on_right, civ3::ui::espionage_screen_on_right);
CIV3_ADAPTER(espionage_screen_on_left, civ3::ui::espionage_screen_on_left);
CIV3_ADAPTER(player_knows_building_with_flags, civ3::ui::player_knows_building_with_flags);

namespace {
// The scroll bars forward their notice to slot 0xe4 of the same window.
struct ScrollNoticeTarget : civ3::View<ScrollNoticeTarget, civ3::WindowLayout> {
	using View::View;
	CIV3_VIRTUAL(notify_scroll, 0xe4, uint32_t(uint32_t, uint32_t))
};
} // namespace

uint32_t civ3::ui::window_scroll_notice(rc::Cpu& c, Window self, uint32_t bar, uint32_t position) {
	return ScrollNoticeTarget(c, self.addr).notify_scroll(c, bar, position);
}
CIV3_ADAPTER(window_scroll_notice, civ3::ui::window_scroll_notice);

// The screen's members: its form, a sprite (0x574), two buttons (0x5a0
// and 0xc74), four arrays of sprites, two scroll bars (0x158c) and its
// surface (0x3dc8), and its vtables; its byte at 0x40a0 clear.
uint32_t civ3::ui::espionage_screen_construct(rc::Cpu& c, const uint32_t a) {
	const EspionageState screen(c, a);
	civ3::direct<civ3::engine::form_construct>(c, screen.form());
	civ3::ui::construct_sprite(c, screen.background().addr);
	civ3::ui::construct_button(c, screen.ok_button().addr);
	civ3::ui::construct_button(c, screen.close_button().addr);
	const auto construct_sprites = [&](const auto& sprites) {
		civ3::direct<civ3::crt::eh_vector_constructor_iterator>(c, civ3::gaddr<void>(sprites.addr),
			civ3::Sprite::size, sprites.count, ::civ3::code_of<&civ3::engine::sprite_construct>().addr,
			::civ3::code_of<&civ3::engine::sprite_destruct>().addr);
	};
	construct_sprites(screen.row_sprites());
	construct_sprites(screen.city_sprites());
	construct_sprites(screen.button_sprites());
	construct_sprites(screen.intelligence_icons());
	civ3::direct<civ3::crt::eh_vector_constructor_iterator>(c, civ3::gaddr<void>(screen.bars().addr), sizeof(civ3::ScrollBarLayout), screen.bars().count,
	                                                        ::civ3::code_of<&civ3::ui::scroll_bar_construct>().addr,
	                                                        ::civ3::code_of<&civ3::ui::scroll_bar_destruct>().addr);
	civ3::direct<civ3::engine::surface_construct>(c, screen.hit_surface());
	civ3::ui::set_form_vtables(screen.form(), CIV3_VTABLE(espionage_screen_vtable), CIV3_VTABLE(espionage_screen_part_vtable));
	screen.open() = 0;
	return a;
}
CIV3_ADAPTER(espionage_screen_construct, civ3::ui::espionage_screen_construct);
uint32_t civ3::ui::espionage_screen_destruct(rc::Cpu& c, const uint32_t a) {
	const EspionageState screen(c, a);
	civ3::ui::set_form_vtables(screen.form(), CIV3_VTABLE(espionage_screen_vtable), CIV3_VTABLE(espionage_screen_part_vtable));
	civ3::direct<civ3::engine::surface_destruct>(c, screen.hit_surface());
	civ3::direct<civ3::crt::eh_vector_destructor_iterator>(c, civ3::gaddr<void>(screen.bars().addr), sizeof(civ3::ScrollBarLayout), screen.bars().count,
	                                                       ::civ3::code_of<&civ3::ui::scroll_bar_destruct>().addr);
	const auto destruct_sprites = [&](const auto& sprites) {
		civ3::direct<civ3::crt::eh_vector_destructor_iterator>(c, civ3::gaddr<void>(sprites.addr),
			civ3::Sprite::size, sprites.count, ::civ3::code_of<&civ3::engine::sprite_destruct>().addr);
	};
	destruct_sprites(screen.intelligence_icons());
	destruct_sprites(screen.button_sprites());
	destruct_sprites(screen.city_sprites());
	destruct_sprites(screen.row_sprites());
	civ3::ui::destruct_button_inline(c, screen.close_button().addr);
	civ3::ui::destruct_button_inline(c, screen.ok_button().addr);
	civ3::ui::destruct_sprite(c, screen.background().addr);
	return civ3::direct<civ3::engine::form_destruct>(c, screen.form());
}
CIV3_ADAPTER(espionage_screen_destruct, civ3::ui::espionage_screen_destruct);

// The deleting destructor (the vtable's slot 0).
uint32_t civ3::ui::espionage_screen_delete(rc::Cpu& c, uint32_t self, uint32_t flags) {
	civ3::direct<civ3::ui::espionage_screen_destruct>(c, self);
	if (flags & 1) civ3::direct<civ3::crt::operator_delete>(c, self);
	return self;
}
CIV3_ADAPTER(espionage_screen_delete, civ3::ui::espionage_screen_delete);

// The same from the second base's vtable (0x66c5cc, slot 0xc).
uint32_t civ3::ui::espionage_screen_base_delete(rc::Cpu& c, Surface surface, uint32_t flags) {
	const uint32_t self = Form::from_surface(surface).addr;
	civ3::direct<civ3::ui::espionage_screen_destruct>(c, self);
	if (flags & 1) civ3::direct<civ3::crt::operator_delete>(c, self);
	return self;
}
CIV3_ADAPTER(espionage_screen_base_delete, civ3::ui::espionage_screen_base_delete);
