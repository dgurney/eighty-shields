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

namespace civ3::ui {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

CIV3_GLOBAL(spy_city_cursor, city_cursor, Sprite);
CIV3_GLOBAL(spy_city_cursor_x, city_cursor_x, int32_t);
CIV3_GLOBAL(spy_city_cursor_y, city_cursor_y, int32_t);

int32_t screen_w() { return civ3::the_scenario().screen_width().get(); }
int32_t screen_h() { return civ3::the_scenario().screen_height().get(); }
int32_t me() { return civ3::the_main_screen().screen_player().get(); }

bool in_game(int32_t p) { return (the_game().player_bits() & (1u << (player(u32(p)).id() & 31))) != 0; }

// The screen's corner, centred; its size is the background sprite's.
int32_t left_of(EspionageState self) { return (screen_w() - self.background().width().get()) / 2; }
int32_t top_of(EspionageState self) { return (screen_h() - self.background().height().get()) / 2; }

gaddr<char> label(uint32_t offset) {
	return civ3::engine::text_buffer_check_ptr(civ3::the_text_buffer(), civ3::text_labels()[offset / sizeof(uint32_t)].get());
}

// Whether the screen's player has explored the city's tile.
bool city_known(City city) {
	const int32_t half = the_map().width().get() >> 1;
	const uint32_t index = (u32(half) * static_cast<uint16_t>(city.y().get()) + (static_cast<uint16_t>(city.x().get()) >> 1)) & 0xffff;
	const Tile tile = civ3::map::tile(the_map(), static_cast<int32_t>(index));
	return (tile.explored() & (1u << (player(u32(me())).id() & 31))) != 0;
}

// The agent a civilization's row starts with: the diplomat where the slot
// allows one, else the spy, or none.
int32_t first_agent() {
	const Player p = player(u32(me()));
	if (p.espionage()[0].can_run_mission()) return 0;
	return p.espionage()[1].can_run_mission() ? 1 : -1;
}

// The cities of the civilization selected that the player knows.
void count_cities(EspionageState self) {
	Field<int32_t> count = self.city_count();
	count = 0;
	const IdList cities = the_city_list();
	for (int32_t id = 0; id <= cities.last(); ++id) {
		const City at = cities.at_address<City>(cities.object(id));
		if (!at) continue;
		const int32_t civ = self.civs()[u32(self.selected().get())].get();
		if (at.owner() != civ || !city_known(at)) continue;
		count = count.get() + 1;
	}
}

// The list's scroll bar, shown where the cities take more than its rows.
void show_cities_bar(EspionageState self) {
	const ScrollBar bar = self.bars()[1];
	if (self.city_count().get() > 0xd) {
		self.first_shown()[1] = 0;
		scroll_bar_set_range(bar, 0, self.city_count().get() - 0xd);
		bar.as<::civ3::Window>().open(0);
	} else {
		bar.as<::civ3::Window>().close();
	}
}

// The screen run anew on row `row`, unless the network game is paused.
void reopen(EspionageState self, int32_t row) {
	if (civ3::net::is_multiplayer() && the_mp_object().paused().get()) {
		const gaddr<char> text = label(0x80);
		civ3::ui::message_log_add(civ3::the_main_gui(), text, -1, -1);
		return;
	}
	espionage_screen_setup(self, row);
	window_open(self.as<Window>(), 0u);
	self.ok_button().control().form().window().open(0);
	self.close_button().control().form().window().open(0);
	civ3::ui::close_popups(false);
	self.as<Window>().run(0, 0, 0);
}

// The sprite of a control: 1 hovered, 2 on, else 0.
uint32_t state_of(bool hovered, bool on) { return hovered ? 1 : on ? 2 : 0; }

// The control under the pointer, from the second surface's pixel.
void hover_at(EspionageState self, int32_t x, int32_t y) {
	const uint32_t pixel = civ3::engine::surface_get_pixel(self.hit_surface(), u32(x), u32(y));
	self.hover() = pixel == 0xff ? ~0u : pixel;
}

// The part of the screen where the missions are.
bool over_missions(int32_t x, int32_t y, int32_t x0, int32_t y0) {
	return x > x0 + 0x183 && x < x0 + 0x2a8 && y > y0 + 0x5e && y < y0 + 0x1bf;
}

} // namespace

void espionage_screen_open(EspionageState self, int32_t row) { reopen(self, row); }

void espionage_screen_setup(EspionageState self, int32_t row) {
	// The surface and the screen's rectangle, where the original's frame has
	// them; the calls go below it.

	civ3::storage_t<Surface> surface_storage{};
	const Surface surface = civ3::local_view<Surface>(surface_storage);
	civ3::storage_t<UiRect> rect_storage{};
	const UiRect rect = civ3::local_view<UiRect>(rect_storage);
	civ3::engine::surface_construct(surface);
	self.open() = 1;
	self.cursor_set() = 0;
	civ3::engine::surface_init(surface, u32(screen_w()), u32(screen_h()), 0, 1, 0, 0);
	const auto read_art = [&](gaddr<const char> name) {
		const gaddr<char> path =
		    paths::scenario_resolve(civ3::the_scenario(), gaddr<const char>(name), true);
		civ3::engine::pcx_read(surface, path, civ3::Palette::none(), 0, 0x100, 1);
	};
	const auto copy = [&](Sprite sprite, uint32_t x, uint32_t y, uint32_t w, uint32_t h) {
		civ3::engine::sprite_copy_surface(sprite, surface, static_cast<int32_t>(x), static_cast<int32_t>(y), static_cast<int32_t>(w), static_cast<int32_t>(h), 1, 1);
	};
	read_art(::source_literals::str_art_espionage_background.ptr());
	uint32_t w = 0, h = 0;
	if (const engine::WindowSurface jgl = civ3::cast<engine::WindowSurface>(surface.jgl_surface().get())) {
		h = jgl.height();
		w = civ3::cast<civ3::engine::WindowSurface>(surface.jgl_surface().get()).width();
	}
	copy(self.background(), 0, 0, w, h);
	read_art(::source_literals::str_art_espionage_parts.ptr());
	copy(self.row_sprites()[0], 2, 0, 0x141, 0x30);
	copy(self.row_sprites()[2], 2, 0x38, 0x141, 0x30);
	copy(self.row_sprites()[1], 2, 0x150, 0x141, 0x30);
	for (uint32_t k = 0; k < 4; ++k) copy(self.city_sprites()[k], 1, 0xc3 + 0x23 * k, 0x100, 0x18);
	copy(self.button_sprites()[0], 0x123, 0xf9, 0x18, 0x18);
	copy(self.plain_button(), 0x123, 0x11b, 0x18, 0x18);
	copy(self.embassy_icon(), 1, 0x79, 0x18, 0x18);
	copy(self.spy_icon(), 1, 0x9e, 0x18, 0x18);
	read_art(::source_literals::str_art_espionage_parts2.ptr());
	copy(self.button_sprites()[1], 0, 0, 0x18, 0x18);
	copy(self.button_sprites()[2], 0, 0x19, 0x18, 0x18);
	civ3::engine::surface_release(surface);

	const int32_t x0 = left_of(self), y0 = top_of(self);
	rect.left() = 0;
	rect.top() = 0;
	rect.right() = screen_w();
	rect.bottom() = screen_h();
	if (engine::window_set_rect(self.as<Form>(), rect, gaddr<const char>(nullptr), 0, Window::none(), Window::none(), engine::WindowFrameMetrics::none())) {
		civ3::engine::surface_destruct(surface);
		return;
	}
	self.restart() = 0;
	civ3::engine::form_clear(self.as<Form>(), 0x80000000);
	const auto make_button = [&](Button button, int32_t id, int32_t x, const Array<Sprite, 3>& sprites, uint32_t tooltip) {
		button_create(button, gaddr<const char>(nullptr), id, x, y0 + 0x2da, sprites[0].width().get(), sprites[0].height().get(), self.ptr(), 0u);
		for (uint32_t k = 0; k < 3; ++k) button.images()[k] = sprites[k];
		button_set_tooltip(button, gaddr<const char>(label(tooltip)));
		button.unknown_630() = 0;
		button.as<::civ3::Window>().close();
	};
	make_button(self.ok_button(), 0, x0 + 0x3c0, civ3::ok_button_sprites(), 0x374);
	make_button(self.close_button(), -1, x0 + 0x3de, civ3::close_button_sprites(), 0x378);
	self.hover() = -1;
	civ3::engine::surface_init(self.hit_surface(), u32(screen_w()), u32(screen_h()), 8, 1, 0, 0);
	civ3::engine::surface_fill(self.hit_surface(), 0, 0, u32(screen_w()), u32(screen_h()), 0xff);

	// The civilizations it lists: the others in the game that the player has
	// met, or all of them with the debug bits' 4 outside a network game.
	Field<int32_t> count = self.civ_count();
	count = 0;
	Game game = the_game();
	const auto multiplayer = [&] { return static_cast<uint8_t>(civ3::net::is_multiplayer()) != 0; };
	for (int32_t p = 0; p < 32; ++p) {
		self.civs()[u32(p)] = -1;
		if (!in_game(p) || p == 0 || p == me()) continue;
		if (!(player(u32(me())).contact()[u32(p)] & 1)) {
			if (multiplayer()) continue;
			if (multiplayer()) game.debug_bits() &= ~0x0cu;
			if ((game.debug_bits() & 4) != 4) continue;
		}
		self.civs()[u32(count.get())] = p;
		count = count.get() + 1;
	}
	const int32_t selected = row == -1 ? (count.get() ? 0 : -1) : row;
	self.selected() = selected;
	self.chosen() = selected == -1 ? ~0u : self.civs()[u32(selected)].get();
	self.target() = -1;
	self.mission() = -1;
	self.level() = -1;
	self.agent() = selected == -1 ? -1 : first_agent();
	self.city_count() = 0;
	civ3::ui::scroll_bar_defaults_large();
	self.first_shown()[1] = 0;
	civ3::ui::scroll_bar_create(self.bars()[1], x0 + 0x3d1, y0 + 0x6a, 0x14, 0x138, self.ptr().as<Window>(), 1, 0);
	if (count.get()) count_cities(self);
	show_cities_bar(self);
	if (count.get() > 10) {
		const int32_t last = count.get() - 10;
		self.first_shown()[0] = row == -1 ? 0 : last < row ? last : row;
		const ScrollBar bar = self.bars()[0];
		civ3::ui::scroll_bar_create(bar, x0 + 0xe, y0 + 0x5f, 0x14, 0x24e, self.ptr().as<Window>(), 0, 0);
		scroll_bar_set_range(bar, 0, count.get() - 10);
		scroll_bar_set_position(bar, self.first_shown()[0].get());
	}
	civ3::engine::surface_destruct(surface);
}

int32_t espionage_screen_city_state(EspionageState self, City city, int32_t row) {
	const int32_t mission = self.mission().get();
	if (mission == -1) return 3;
	const Player civ = player(u32(self.civs()[u32(self.selected().get())].get()));
	if (civ3::the_scenario().governments()[u32(civ.government().get())].immune_to() == mission) return 3;
	// These missions aim at any city; the others only at the capital.
	if (mission != 1 && mission != 6 && mission != 7) return city.id() != civ.capital() ? 3 : 2;
	if (self.hover().get() - 0x29 == row) return 1;
	return city.id() != self.target().get() ? 0 : 2;
}

void espionage_screen_draw(EspionageState self) {
	const int32_t chosen = self.chosen().get();
	if (chosen > 0 && !in_game(chosen)) {
		self.as<Window>().close();
		reopen(self, -1);
		return;
	}
	const int32_t mine = me();
	if (!in_game(mine)) {
		self.open() = 0;
		self.as<Window>().close();
		return;
	}
	const Player player_me = player(u32(mine));
	const Game game = the_game();
	const EspionageState screen = self;
	const Surface surface = screen.form().surface();
	const Surface hit = screen.hit_surface();
	const gaddr<char> temp = civ3::temp_str().ptr();
	const int32_t x0 = left_of(self), y0 = top_of(self);
	const auto draw_sprite = [&](Sprite sprite, int32_t x, int32_t y) {
		civ3::engine::sprite_draw(sprite, surface, u32(x), u32(y), civ3::Palette::none());
	};
	const auto draw_keyed = [&](Sprite sprite, int32_t x, int32_t y, int32_t key) {
		civ3::engine::sprite_draw_keyed(sprite, hit, u32(x), u32(y), u32(key), civ3::Palette::none());
	};
	const auto style = [&](uint32_t color) { civ3::engine::surface_set_style0(surface, color, ~0u, 2, 2); };
	// The colours are RGB555's: the original asks jgl's IsRGB565 (slot 0xb4)
	// for each, even black, which answers 0 (jgl/include/jgl/surface.h,
	// SurfaceFormat).
	const auto black = [&] { style(0x80000000); };
	const auto yellow = [&] { style(0x80007fd9); };
	const auto white = [&] { style(0x80007fff); };
	const auto grey = [&] { style(0x800056b5); };
	const auto font = [&](uint32_t size) { return civ3::ui::font_get(size, 0); };
	const auto set_font = [&](uint32_t size) { civ3::engine::surface_set_font(surface, font(size), civ3::DrawingFont::none(), civ3::DrawingFont::none(), civ3::DrawingFont::none()); };
	const auto text = [&](gaddr<char> at, int32_t x, int32_t y) {
		return static_cast<int32_t>(civ3::engine::surface_draw_text(surface, at, u32(x), u32(y), Bytes(at).str().size()));
	};
	const auto label_text = [&](uint32_t offset, int32_t x, int32_t y) {
		const gaddr<char> at = label(offset);
		return at ? text(at, x, y) : x;
	};
	const auto text_at = [&](DrawingFont with, gaddr<char> at, int32_t x, int32_t y) {
		civ3::engine::surface_draw_text_at(surface, with, at, u32(x), u32(y), Bytes(at).str().size());
	};
	const auto append = [&](gaddr<const char> at) { Bytes(temp).strcat(Bytes(at)); };
	const auto yes_no = [&](bool yes) { return yes ? 0xbe4u : 0xbe0u; };
	const auto gold = [&] { return static_cast<int32_t>(u32(player_me.gold_key().get()) + u32(player_me.gold_rest().get())); };

	draw_sprite(screen.background(), x0, y0);
	civ3::engine::surface_fill(hit, 0, 0, u32(screen_w()), u32(screen_h()), 0xff);
	black();
	const int32_t center = screen.background().width().get() / 2 + x0;
	const gaddr<char> title = label(0xba0);
	const DrawingFont title_font = font(0x18);
	if (title)
		civ3::engine::surface_draw_text_centered_at_with_font(surface, title_font, title, u32(center), u32(y0 + 0x14), Bytes(title).str().size());
	set_font(0x12);
	label_text(0xba4, x0 + 0x18b, y0 + 0x55);
	label_text(0xba8, x0 + 0x18b, y0 + 0x89);
	label_text(0xbac, x0 + 0x2c7, y0 + 0x55);
	label_text(0xbb0, x0 + 0x2c7, y0 + 0x1f4);
	temp_str().bytes()[0] = 0;
	append(civ3::players::civ_formal_name(player_me));
	append(::civ3::source_literals::str_space.ptr());
	append(::civ3::source_literals::str_hyphen.ptr());
	append(::civ3::source_literals::str_space.ptr());
	append(label(0xbb4));
	text(temp, x0 + 0x18b, y0 + 0x1f4);
	set_font(0x10);
	label_text(0x24c, x0 + 0x193, y0 + 0x20c);
	temp_str().bytes()[0] = 0;
	char digits[12];
	*std::to_chars(digits, digits + 11, gold()).ptr = 0;
	Bytes(temp).strcpy(digits);
	append(::civ3::source_literals::str_space.ptr());
	append(label(0x360));
	text(temp, x0 + 0x19a, y0 + 0x229);

	// What the player's civilization has: its four lines, each a yellow
	// label and a white answer after it.
	const int32_t lines_x = x0 + 0x193;
	yellow();
	const int32_t after = label_text(0xbb8, lines_x, y0 + 0x249);
	white();
	label_text(yes_no(players::knows_tech_with_flags(player_me, 1u)), after + 6, y0 + 0x249);
	yellow();
	label_text(0xbbc, lines_x, y0 + 0x262);
	white();
	label_text(yes_no(player_knows_building_with_flags(player_me, 0x80u)), after + 6, y0 + 0x262);
	yellow();
	const int32_t after_2 = label_text(0xbc0, lines_x, y0 + 0x27b);
	white();
	label_text(yes_no(players::count_wonders_with_small_flag(player_me, 0x80u, City::none()) != 0), after_2 + 6, y0 + 0x27b);
	yellow();
	const int32_t after_3 = label_text(0xbc4, lines_x, y0 + 0x294);
	white();
	const int32_t spy_level = civ3::the_scenario().governments()[u32(player_me.government().get())].spy_level();
	text(the_scenario().experience()[spy_level].name().ptr(), after_3 + 6, y0 + 0x294);
	yellow();

	// The civilizations' rows: as many as the players but the player and the
	// barbarians, of which it shows ten.
	const auto others = [&] { return static_cast<int32_t>(civ3::game::count_bits(game.player_bits().get())) - 2; };
	const Civilopedia pedia = civ3::the_civilopedia();
	for (int32_t k = screen.first_shown()[0].get(); k < others(); ++k) {
		const int32_t row = k - screen.first_shown()[0].get();
		if (row >= 10) break;
		const int32_t y = y0 + 0x5c + row * 0x3a, x = x0 + 0x34;
		draw_sprite(screen.row_sprites()[state_of(screen.hover().get() == k, screen.selected().get() == k)], x, y);
		if (k >= screen.civ_count().get()) {
			const gaddr<char> name = label(0xbc8);
			const DrawingFont with = font(0x10);
			if (name) text_at(with, name, x + 0x3a, y + 0x12);
			continue;
		}
		const uint32_t civ = u32(screen.civs()[u32(k)].get());
		const int32_t link = civilopedia_link(pedia, player(civ).race().get(), 0xc);
		const CivilopediaEntry entry = pedia.entry(link);
		entry.draw_icon(x + 6, y + 6, self.form());
		text_at(font(0x10), entry.name().ptr(), x + 0x3a, y + 0x12);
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
		if (screen.selected().get() != -1 && player_me.espionage()[u32(k)].can_run_mission()) {
			yellow();
			draw_sprite(screen.button_sprites()[state_of(screen.hover().get() - 0x36 == k, screen.agent().get() == k)], x, buttons_y);
			draw_keyed(screen.plain_button(), x, buttons_y, 0x36 + k);
		} else {
			grey();
			draw_sprite(screen.plain_button(), x, buttons_y);
		}
		const int32_t to = plain_width() + agent_x + text_x;
		const gaddr<char> at = label(name);
		const DrawingFont with = font(0xe);
		if (at) text_at(with, at, to, buttons_y + 6);
	};
	agent_button(0, 0x108, 5);
	agent_button(1, 0xbcc, 0x82);

	// The missions, each lit where the agent chosen can run it.
	const Ptr<biq::Espionage> records = the_scenario().espionage();
	const auto civ_selected = [&] { return u32(screen.civs()[u32(screen.selected().get())].get()); };
	const auto can_run = [&](uint32_t k, int32_t m) {
		const civ3::Espionage e = player_me.espionage()[k];
		if (!(records[u32(m)].performed_by() & e.kind())) return false;
		// Where the player has no embassy or spy there yet, these two ask
		// about the player itself.
		const uint32_t civ = civ_selected();
		uint32_t target = civ;
		if ((m == 0 && !player_me.embassy()[civ]) || (m == 4 && !player_me.spy()[civ])) target = u32(mine);
		return static_cast<uint8_t>(civ3::espionage::can_run(e, m, static_cast<int32_t>(target))) != 0;
	};
	for (int32_t m = 0; m < 9; ++m) {
		const int32_t y = y0 + 0xa1 + m * (screen.plain_button().height().get() + 8);
		set_font(0xe);
		temp_str().bytes()[0] = 0;
		append(records[u32(m)].name().ptr());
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
	const IdList cities = the_city_list();
	City city = City::none();
	for (int32_t row = 0; row < 0xd; ++row) {
		const int32_t y = y0 + 0x6a + screen.city_sprites()[0].height().get() * row, x = x0 + 0x2ce;
		if (shown >= screen.city_count().get()) {
			screen.row_cities()[u32(row)] = -1;
			draw_sprite(screen.city_sprites()[3], x, y);
			continue;
		}
		for (; id <= cities.last(); ++id) {
			city = cities.at_address<City>(cities.object(id));
			if (!city) continue;
			const int32_t selected = screen.selected().get();
			if (selected != -1 && city.owner() != screen.civs()[u32(selected)].get()) continue;
			if (city_known(city) && shown++ >= screen.first_shown()[1].get()) break;
		}
		screen.row_cities()[u32(row)] = id;
		const int32_t state = espionage_screen_city_state(self, city, row);
		draw_sprite(screen.city_sprites()[u32(state)], x, y);
		if (state != 3) draw_keyed(screen.city_sprites()[0], x, y, row + 0x29);
		const DrawingFont with = font(0xe);
		text_at(with, city.name().ptr(), x0 + 0x2d8, y + 6);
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
			const int32_t base = espionage::cost(e, mission, screen.target().get());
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
			temp_str().bytes()[0] = 0;
			civ3::crt::format(temp, ::source_literals::str_espionage_cost.ptr(), static_cast<int32_t>(u32(cost)), civ3::crt::string_arg(label(0x360)));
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

void espionage_screen_close(EspionageState self) {
	const bool shown = civ3::engine::window_shown(self.as<civ3::Window>()) != 0;
	window_close(self.as<Window>());
	self.bars()[0].form().window().close();
	self.first_shown()[0] = 0;
	self.bars()[1].form().window().close();
	self.first_shown()[1] = 0;
	if (!shown) return;
	civ3::game::play_sound_effect(0);
	civ3::engine::surface_release(self.hit_surface());
	const EspionageState screen = self;
	const auto release = [&](const auto& sprites) {
		for (uint32_t k = 0; k < sprites.count; ++k)
			civ3::engine::sprite_release(sprites[k]);
	};
	release(screen.row_sprites());
	release(screen.city_sprites());
	release(screen.button_sprites());
	civ3::engine::sprite_release(screen.embassy_icon());
	civ3::engine::sprite_release(screen.spy_icon());
	self.ok_button().control().form().window().reset();
	self.close_button().control().form().window().reset();
	civ3::engine::sprite_release(self.background());
	civ3::engine::form_reset(self.as<civ3::Form>());
}

void espionage_screen_on_button(EspionageState self, int32_t id) {
	if (id != -1 && id != 0) return;
	self.open() = 0;
	self.as<::civ3::Window>().close();
}

int32_t espionage_screen_on_key(EspionageState self, int32_t, int32_t key) {
	if (key == 0xd || key == 0x1b) {
		self.open() = 0;
		self.as<::civ3::Window>().close();
	}
	return 1;
}

void espionage_screen_scrolled(EspionageState self, int32_t bar, int32_t position) {
	self.first_shown()[u32(bar)] = position;
	self.as<::civ3::Window>().refresh();
}

void espionage_screen_on_wheel(EspionageState self, int32_t delta, int32_t x, int32_t y) {
	uint32_t bar;
	if (x >= 0 && x <= 0x184 && y <= 0x2c8 && y >= 0x3e) {
		bar = 0;
		if (!civ3::engine::window_shown(self.bars()[0].form().window())) return;
	} else {
		if (x < 0x2be || x > 0x3f0 || y > 0x1a9 || y < 0x5e) return;
		bar = 1;
		if (!civ3::engine::window_shown(self.bars()[1].form().window())) return;
	}
	civ3::engine::tooltip_hide();
	Field<int32_t> first = self.first_shown()[bar];
	int32_t position = first.get();
	if (delta > 0) {
		if (position <= 0) return;
		--position;
	} else {
		if (delta == 0) return;
		const int32_t last = bar == 1 ? self.city_count().get() - 0xd : self.civ_count().get() - 0xa;
		if (position >= last) return;
		++position;
	}
	first = position;
	scroll_bar_set_position(self.bars()[bar], position);
	self.as<::civ3::Window>().refresh();
}

void espionage_screen_on_move(EspionageState self, int32_t x, int32_t y) {
	const int32_t before = self.hover().get();
	const int32_t x0 = left_of(self), y0 = top_of(self);
	hover_at(self, x, y);
	const int32_t now = self.hover().get();
	if (over_missions(x, y, x0, y0) || (now != before && now != -1 && now < 0x20)) {
		if ((the_game().preferences() & 0x80000) && !self.cursor_set().get()) {
			civ3::engine::window_set_cursor_image(self.as<Window>(), spy_city_cursor().ptr().as<Sprite>(), spy_city_cursor_x().get(), spy_city_cursor_y().get());
			self.cursor_set() = 1;
		}
		if (civ3::engine::feedback_on()) civ3::engine::feedback_play(::civ3::source_literals::str_mouseoverright.ptr());
	} else if ((now < 0 || now > 0x20) && self.cursor_set().get()) {
		civ3::engine::window_set_cursor(self.as<Window>(), 0x7f00);
		self.cursor_set() = 0;
	}
	if (before != now) self.as<Window>().refresh();
}

void espionage_screen_on_right(EspionageState self, int32_t x, int32_t y) {
	const int32_t x0 = left_of(self), y0 = top_of(self);
	hover_at(self, x, y);
	const Civilopedia pedia = civ3::the_civilopedia();
	if (over_missions(x, y, x0, y0)) {
		const auto entry = civ3::ui::civilopedia_find_key(pedia, ::source_literals::str_gcon_espionage_missions.ptr());
		civilopedia_show_entry(pedia, entry, static_cast<uint8_t>(1));
	}
	const int32_t hover = self.hover().get();
	if (hover == -1 || hover >= 0x20) return;
	const int32_t race = player(u32(self.civs()[u32(hover)].get())).race();
	civilopedia_show_entry(pedia, civilopedia_link(pedia, race, 0xc), static_cast<uint8_t>(1));
}

void espionage_screen_on_left(EspionageState self, int32_t x, int32_t y) {
	// The mission's choice, where the original's frame has it; the calls go
	// below it.
	civ3::storage_t<EspionageChoice> choice_storage{};
	const EspionageChoice choice = civ3::local_view<EspionageChoice>(choice_storage);
	const auto civ_selected = [&] { return self.civs()[u32(self.selected().get())].get(); };
	const uint32_t pixel = civ3::engine::surface_get_pixel(self.hit_surface(), u32(x), u32(y));
	const int32_t hit = pixel == 0xff ? -1 : static_cast<int32_t>(pixel);
	self.hover() = hit;
	if (hit == -1) return;
	if (hit < 0x20 && hit != self.selected().get()) {
		self.selected() = hit;
		self.chosen() = self.civs()[u32(hit)].get();
		self.target() = -1;
		self.mission() = -1;
		self.level() = -1;
		self.agent() = first_agent();
		count_cities(self);
		show_cities_bar(self);
	}
	if (hit >= 0x36 && hit < 0x38 && hit - 0x36 != self.agent().get()) {
		self.agent() = hit - 0x36;
		self.target() = -1;
		self.mission() = -1;
		self.level() = -1;
	}
	if (hit >= 0x20 && hit < 0x29 && hit - 0x20 != self.mission().get()) {
		const int32_t m = hit - 0x20;
		self.mission() = m;
		self.level() = -1;
		self.target() = m == 1 || m == 6 || m == 7 ? -1 : player(u32(civ_selected())).capital().get();
	}
	if (hit >= 0x29 && hit < 0x36) {
		const int32_t city = self.row_cities()[u32(hit - 0x29)].get();
		if (city != self.target().get()) {
			self.target() = city;
			self.level() = -1;
		}
	}
	if (hit >= 0x38 && hit < 0x3b) self.level() = hit - 0x38;
	if (hit < 0x3b || hit >= 0x3d) {
		self.as<Window>().refresh();
		return;
	}
	self.as<Window>().close();
	if (hit == 0x3b) {
		const int32_t target = self.target().get(), chosen = self.chosen().get();
		const City city = the_city_list().at_address<City>(the_city_list().object(target));
		if (civ_selected() == chosen && in_game(chosen) && city && city.owner() == chosen) {
			choice.city() = target;
			choice.level() = self.level().get();
			const civ3::Espionage agent = player(u32(me())).espionage()[self.agent().get() == 0 ? 0 : 1];
			espionage::start(agent, self.mission().get(), chosen, choice.ptr().as<EspionageChoice>());
		}
	}
	if (civ3::net::is_multiplayer() && hit == 0x3b) {
		self.restart() = 1;
		return;
	}
	reopen(self, civ_selected() == self.chosen().get() ? self.selected().get() : -1);
}

bool player_knows_building_with_flags(Player self, uint32_t flags) {
	const Ptr<biq::Building> buildings = civ3::the_scenario().buildings();
	for (int32_t b = 0; b < the_scenario().building_count().get(); ++b) {
		const biq::Building record = buildings[u32(b)];
		if (!(record.small_wonder_flags() & flags)) continue;
		const int32_t tech = record.required_tech();
		if (tech == -1) return true;
		if (tech != the_scenario().tech_count().get() && (the_game().per_tech_1()[u32(tech)] & (1 << (self.id() & 31)))) return true;
	}
	return false;
}

} // namespace civ3::ui

namespace {
// The scroll bars forward their notice to slot 0xe4 of the same window.
struct ScrollNoticeTarget : civ3::View<ScrollNoticeTarget, civ3::WindowLayout> {
	using View::View;
	CIV3_VIRTUAL(notify_scroll, 0xe4, uint32_t(uint32_t, uint32_t))
};
} // namespace

uint32_t civ3::ui::window_scroll_notice(Window self, uint32_t bar, uint32_t position) {
	return self.as<ScrollNoticeTarget>().notify_scroll(bar, position);
}
// The screen's members: its form, a sprite (0x574), two buttons (0x5a0
// and 0xc74), four arrays of sprites, two scroll bars (0x158c) and its
// surface (0x3dc8), and its vtables; its byte at 0x40a0 clear.
civ3::ui::EspionageState civ3::ui::espionage_screen_construct(const EspionageState a) {
	const EspionageState screen = a;
	civ3::engine::form_construct(screen.form());
	civ3::ui::construct_sprite(screen.background());
	civ3::ui::construct_button(screen.ok_button());
	civ3::ui::construct_button(screen.close_button());
	const auto construct_sprites = [&](const auto& sprites) {
		civ3::crt::eh_vector_constructor_iterator(sprites.ptr(), civ3::Sprite::size, sprites.count, ::civ3::code_of<&civ3::engine::sprite_construct>(), ::civ3::code_of<&civ3::engine::sprite_destruct>());
	};
	construct_sprites(screen.row_sprites());
	construct_sprites(screen.city_sprites());
	construct_sprites(screen.button_sprites());
	construct_sprites(screen.intelligence_icons());
	civ3::crt::eh_vector_constructor_iterator(screen.bars().ptr(), sizeof(civ3::ScrollBarLayout), screen.bars().count, ::civ3::code_of<&civ3::ui::scroll_bar_construct>(), ::civ3::code_of<&civ3::ui::scroll_bar_destruct>());
	civ3::engine::surface_construct(screen.hit_surface());
	civ3::ui::set_form_vtables(screen.form(), CIV3_VTABLE(espionage_screen_vtable), CIV3_VTABLE(espionage_screen_part_vtable));
	screen.open() = 0;
	return a;
}
uint32_t civ3::ui::espionage_screen_destruct(const EspionageState a) {
	const EspionageState screen = a;
	civ3::ui::set_form_vtables(screen.form(), CIV3_VTABLE(espionage_screen_vtable), CIV3_VTABLE(espionage_screen_part_vtable));
	civ3::engine::surface_destruct(screen.hit_surface());
	civ3::crt::eh_vector_destructor_iterator(screen.bars().ptr(), sizeof(civ3::ScrollBarLayout), screen.bars().count, ::civ3::code_of<&civ3::ui::scroll_bar_destruct>());
	const auto destruct_sprites = [&](const auto& sprites) {
		civ3::crt::eh_vector_destructor_iterator(sprites.ptr(), civ3::Sprite::size, sprites.count, ::civ3::code_of<&civ3::engine::sprite_destruct>());
	};
	destruct_sprites(screen.intelligence_icons());
	destruct_sprites(screen.button_sprites());
	destruct_sprites(screen.city_sprites());
	destruct_sprites(screen.row_sprites());
	civ3::ui::destruct_button_inline(screen.close_button());
	civ3::ui::destruct_button_inline(screen.ok_button());
	civ3::ui::destruct_sprite(screen.background());
	return civ3::engine::form_destruct(screen.form());
}
// The deleting destructor (the vtable's slot 0).
civ3::ui::EspionageState civ3::ui::espionage_screen_delete(EspionageState self, uint32_t flags) {
	civ3::ui::espionage_screen_destruct(self);
	if (flags & 1) civ3::crt::operator_delete(self.ptr());
	return self;
}
// The same from the second base's vtable (0x66c5cc, slot 0xc).
civ3::ui::EspionageState civ3::ui::espionage_screen_base_delete(Surface surface, uint32_t flags) {
	const EspionageState self = Form::from_surface(surface).as<EspionageState>();
	civ3::ui::espionage_screen_destruct(self);
	if (flags & 1) civ3::crt::operator_delete(self.ptr());
	return self;
}
