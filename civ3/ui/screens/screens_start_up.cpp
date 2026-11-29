// The screens' start-up (civ3/include/civ3/ui/screens_start_up.h).

#include "civ3/engine/drawing.h"
#include "civ3/engine/window.h"
#include "civ3/engine/sprites.h"
#include "civ3/engine/startup.h"
#include "civ3/guest/bytes.h"
#include "civ3/ui/art_assets.h"
#include "civ3/ui/edit_field.h"
#include "civ3/ui/popup.h"
#include "civ3/ui/scroll_bar.h"
#include "civ3/ui/ui_styles.h"
#include "civ3/ui/main_screen.h"
#include "civ3/guest/frame.h"
#include "civ3/source_literals.h"
#include "civ3/ui/map_renderer.h"
#include "civ3/ui/source_literals.h"
#include "platform/timer.h"
#include "civ3/ui/screens_start_up.h"

#include <cstring>
#include <utility>

#include "civ3/crt/runtime.h"
#include "civ3/crt/strings.h"
#include "civ3/game/paths.h"
#include "civ3/game/prefs.h"
#include "civ3/game/scenario.h"
#include "civ3/guest/override.h"
#include "civ3/ui/regions.h"
#include "civ3/ui/text_field.h"

namespace civ3::ui {

namespace {

CIV3_GLOBAL(the_palace_view, palace_view, PalaceView);
CIV3_GLOBAL(the_demographics, demographics, Demographics);

// The globals that are members of the screens that the start-up makes: each
// name's place within its screen, which every other declaration of the name
// (the network layer's diplomacy_form_is_open, the dialogs' advisor_map_view
// and the others) shares.
CIV3_GLOBAL_ALIAS(advice_value, advisors, (the_advisors)().native().mood);
CIV3_GLOBAL_ALIAS(advisor_map_view, advisors, (the_advisors)().native().advisor_map);
CIV3_GLOBAL_ALIAS(advisor_sprites, advisors, (the_advisors)().native().advisor_pictures);
CIV3_GLOBAL_ALIAS(building_icons, city_form, (the_city_form)().native().improvement_icons_small);
CIV3_GLOBAL_ALIAS(city_form_open, city_form, (the_city_form)().native().open);
CIV3_GLOBAL_ALIAS(wonder_splash_eye_sprite, city_form, (the_city_form)().native().city_view_pictures);
CIV3_GLOBAL_ALIAS(diplomacy_form_is_open, diplomacy_form, (the_diplomacy_form)().native().open);


// The screen's size, as the scenario's run set it (1024 by 768 and up);
// the original reads the globals afresh at each use.
int32_t the_screen_width() { return static_cast<int32_t>(static_cast<uint32_t>(civ3::the_scenario().screen_width().get())); }
int32_t the_screen_height() { return static_cast<int32_t>(static_cast<uint32_t>(civ3::the_scenario().screen_height().get())); }

// Where a screen of 1024 by 768 starts on the screen, as the original
// halves the margin (toward zero).
int32_t left_margin() { return (the_screen_width() - 0x400) / 2; }
int32_t top_margin() { return (the_screen_height() - 0x300) / 2; }

// The colours are RGB555's: the originals ask jgl's IsRGB565 (slot 0xb4)
// before each, even black, which answers 0 (jgl/include/jgl/surface.h,
// SurfaceFormat).

// window_create's flags of a window drawn in its parent [guess], and of the
// main screen's child form.
constexpr uint32_t child_flags = 0x1000020, main_child_flags = 0x1000022;
// The jgl surface's slot that gives the colour a form is cleared with
// [what: not known], and the one cleared with where it has none.
constexpr uint32_t no_clear_color = 0xff;
CIV3_GLOBAL(popup_parent_window, popup_parent, gaddr<Window>);

// The turn window's surface cleared to its colour key, and its text style.
void turn_window_clear(Form child) {
	const JglSurface jgl_surface = drawing_surface(child.surface());
	engine::form_clear(child, jgl_surface ? jgl_surface.colour_key() : no_clear_color);
}
void turn_window_style(Form child) { engine::surface_set_style0(child.surface(), 0x80007fff, 0x80000000, 2, 2); }

} // namespace

std::pair<int32_t, int32_t> centred_block_corner() { return {left_margin(), top_margin()}; }

void main_screen_init(MainScreen self) {
	self.scroll_speed() = prefs::read_int(::civ3::source_literals::str_scroll_speed.ptr().as<const char>(), 1, 0);
	const Window absent(0);
	const engine::WindowFrameMetrics no_frame(0);
	const Form form = self.as<Form>();
	const Window screen = form.window();
	engine::window_create(form, 0, 0, the_screen_width(), the_screen_height(), gaddr<const char>(nullptr), 0, absent, absent, no_frame);
	engine::window_set_host(screen);
	engine::window_show(screen);
	popup_parent_window() = screen;
	popup_set_owner(screen.ptr().as<Window>(), 0, 0, the_screen_width(), the_screen_height());
	screen.open(Window::no_paint);
	engine::opengl_init(the_line_renderer(), form.surface());
	const Form child = self.turn_window();
	engine::window_create(child, 0, 0, the_screen_width(), the_screen_height(), gaddr<const char>(nullptr), main_child_flags, screen, absent, no_frame);
	turn_window_clear(child);
	child.window().open(0);
	turn_window_style(child);
	animator_init(civ3::cast<Animator>(self.animator()));
}

void turn_window_restyle(MainScreen self) {
	turn_window_clear(self.turn_window());
	turn_window_style(self.turn_window());
}

void animator_init(Animator self) {
	self.frequency() = platform::timer::frequency();
}

void advisors_init(AdvisorsForm self) {
	engine::window_create(self.form(), left_margin(), top_margin(), 0x400, 0x300, gaddr<const char>(nullptr), 0x20, the_main_screen().as<Window>(), Window::none(), engine::WindowFrameMetrics::none());
	self.tip().bytes()[0] = 0;
	self.hovered() = -1;
	self.plain_font() = civ3::ui::font_get(10, 0);
	self.bold_font() = civ3::ui::font_get(10, 1);
	advisors_place_area(self);
	// Its six screens (the constructor leaves the last two places empty)
	// take its place, as children of the form.
	for (uint32_t k = 0; k < 8; ++k) {
		const Form screen(self.screens()[k].get().as<Form>());
		if (!screen) continue;
		engine::window_set_rect(screen, civ3::cast<UiRect>(self.area_left()), gaddr<const char>(nullptr), 0x1000000, self.form().window(), Window::none(), engine::WindowFrameMetrics::none());
		screen.window().advisor_screen_made();
	}
	self.mood() = 0;
}

void advisors_place_area(AdvisorsForm self) {
	self.area_left() = left_margin();
	self.area_top() = top_margin();
	self.area_right() = self.area_left() + 0x400;
	self.area_bottom() = self.area_top() + 0x300;
}

void palace_view_init(PalaceView self) {
	for (uint32_t k = 0; k < 5; ++k) {
		self.style_sprites()[k] = 0;
		self.part_needs()[k] = 0;
		self.part_counts()[k] = 0;
	}
	self.places() = 0;
	// Each palace as palace_reset (0x0057cd70) resets it.
	for (uint32_t p = 0; p < Palace::count; ++p) {
		const Palace palace = the_palaces()[p];
		palace.achievements() = 0;
		for (uint32_t k = 0; k < 32; ++k) palace.parts()[k] = -1;
		palace.levels_built() = 0;
		palace.levels_to_build() = 0;
		palace.built() = 0;
	}
	self.most_parts() = 0;
	self.style() = -1;
	self.hover() = -1;
}

bool demographics_init(Demographics self) {
	for (uint32_t k = 0; k < 25; ++k) self.labels()[k].bytes()[0] = 0;
	for (uint32_t k = 0; k < 5; ++k) self.best_cities()[k] = -1;
	// -1.0, as the original stores its bits.
	for (uint32_t k = 0; k < Demographics::statistic_count; ++k) {
		self.values()[k] = -1.0f;
		self.ranks()[k] = -1;
	}
	self.background() = 0;
	return true;
}

void aerial_view_init(AerialView self) {
	const int32_t box[4] = {0x3cc, 0xf, 0x3f0, 0x35};
	for (uint32_t k = 0; k < 4; ++k) self.close_box()[k] = box[k];
	for (uint32_t k = 0; k < 0xf; ++k) self.road_sprites()[k] = 0;
	for (uint32_t k = 0xf; k < 0x12; ++k) self.road_sprites()[k] = 0;
	for (uint32_t k = 0; k < 6; ++k) {
		self.low_tower_sprites()[k] = 0;
		self.low_tower_shadows()[k] = 0;
		if (k < 4) {
			self.high_tower_sprites()[k] = 0;
			self.high_tower_shadows()[k] = 0;
		}
	}
	for (uint32_t k = 0; k < 8; ++k) {
		self.plot_sprites()[k] = 0;
		self.plot_shadows()[k] = 0;
	}
	// The first half of each array of 0x9e sprites, which the release below
	// deletes whole.
	for (uint32_t k = 0; k < 0x4f; ++k) {
		self.building_sprites()[k] = 0;
		self.building_shadows()[k] = 0;
		self.art_taken()[k] = 0;
		self.art_of()[k] = AerialView::no_art;
	}
	for (uint32_t k = 0; k < 0xc; ++k) {
		self.house_sprites()[k] = 0;
		self.house_shadows()[k] = 0;
	}
	for (uint32_t k = 0; k < 0xe; ++k) self.pieces()[k] = 0;
	// No terrain, no culture, no city.
	self.terrain() = 4;
	self.city() = nullptr;
	self.era() = 0;
	self.culture() = -1;
	aerial_view_release(self);
	for (uint32_t k = 0; k < 0xdd; ++k) self.lot_override()[k] = AerialView::empty;
	for (uint32_t k = 0; k < 0xff; ++k) self.landmark_twice()[k] = -1;
}

void city_form_init(CityForm self) {
	// The background's surface, where the original's frame has it; the
	// calls go below it.
	civ3::storage_t<Surface> surface_storage{};
	const Surface surface = civ3::local_view<Surface>(surface_storage);
	engine::surface_construct(surface);
	const int32_t left = left_margin(), top = top_margin();
	engine::window_create(self.form(), 0, 0, the_screen_width(), the_screen_height(), gaddr<const char>(nullptr), child_flags, the_main_screen().as<Window>(), Window::none(), engine::WindowFrameMetrics::none());
	self.as<::civ3::Window>().close();
	self.hover_unit_row() = -1;
	self.cursor_set() = 0;
	civ3::ui::scroll_bar_defaults_small();
	const ScrollBar units = self.units_scroll_bar();
	scroll_bar_create(units, left + 0x176, top + 0x2ce, 0x184, 10, self.ptr().as<Window>(), 0, 0);
	// Its 0x5dc, which the scroll bar's layout counts among its colours.
	units.colors()[1] = art_assets::list_bar_sprite();
	units.as<::civ3::Window>().close();
	self.first_unit_row() = 0;
	self.culture_group() = -1;
	self.art_culture_group() = -1;
	self.era() = -1;
	self.art_era() = -1;
	engine::surface_init(surface, static_cast<uint32_t>(the_screen_width()), static_cast<uint32_t>(the_screen_height()), 0, 1, 0, 0);
	const gaddr<char> path =
		paths::scenario_resolve(the_scenario(), ::civ3::source_literals::str_art_city_background.ptr().as<const char>(), true);
	const gaddr<char> kept = self.paths()[1].ptr();
	// The background read anew where its path differs from the one kept,
	// whose copy is the original's inlined strcpy.
	if (!crt::same_ignoring_case(path, kept)) {
		Bytes(kept).strcpy(Bytes(path));
		engine::pcx_read(surface, path, civ3::Palette::none(), 0, 0x100, 2);
		// Its size, none without a jgl surface; the original reads the jgl
		// surface again before the width.
		uint32_t width = 0, height = 0;
		if (surface.jgl_surface()) {
			height = ::civ3::JglSurface(surface.jgl_surface()).height();
			if (surface.jgl_surface()) width = ::civ3::JglSurface(surface.jgl_surface()).width();
		}
		engine::sprite_from_surface(self.background(), surface, 0, 0, static_cast<int32_t>(width), static_cast<int32_t>(height), 1, 1);
	}
	// The original releases the background's surface after placing the
	// first box, which nothing of the boxes reads.
	engine::surface_release(surface);
	city_form_place_boxes(self);
	const auto [x, y] = city_form_background_corner(self);
	const Form queue = self.queue_window();
	engine::window_set_rect(queue, civ3::cast<UiRect>(self.queue_window_box()), gaddr<const char>(nullptr), 0xa0, self.form().window(), Window::none(), engine::WindowFrameMetrics::none());
	// The original passes the window's surface after a test of the window's
	// address for null, which the global screen's never is.
	engine::sprite_draw(self.queue_box(), queue.surface(), static_cast<uint32_t>(x), static_cast<uint32_t>(y), Palette::none());
	self.unknown_19c4() = 1;
	engine::surface_destruct(surface);
}

std::pair<int32_t, int32_t> city_form_background_corner(CityForm self) {
	const Sprite bg = self.background();
	return {(the_screen_width() - bg.width()) / 2, (the_screen_height() - bg.height()) / 2};
}

void city_form_place_boxes(CityForm self) {
	const auto box = [](auto b, int32_t l, int32_t t, int32_t r, int32_t bottom) {
		b[0] = l;
		b[1] = t;
		b[2] = r;
		b[3] = bottom;
	};
	const auto [x, y] = city_form_background_corner(self);
	box(self.map_box(), x, y + 0x5c, x + 0x3ff, y + 0x1fc);
	// The citizens' row, as wide as the city's size up to 15 and one more:
	// 1 with no city, which its constructor leaves (0x00416691) and
	// the start-up has.
	{
		const auto [cx, cy] = city_form_background_corner(self);
		int32_t places = 1;
		if (const City city{self.city()}) {
			const int32_t size = city.population().size();
			places = (size > 0xf ? 0xf : size) + 1;
		}
		const int32_t left_end = cx - places * 0x19 + 0x200;
		box(self.citizens_box(), left_end, cy + 0x1b1, left_end + (places * 5 + 10) * 10, cy + 0x1e3);
	}
	box(self.unknown_687c(), x, y + 0x1e8, x + 0x400, y + 0x1fc);
	box(self.unknown_688c(), x, y + 0x5c, x + 0x400, y + 0x74);
	box(self.improvements_box(), x + 2, y + 0x200, x + 0x98, y + 0x304);
	box(self.unknown_682c(), x + 0x9b, y + 0x20a, x + 0x114, y + 1);
	box(self.culture_box(), x + 0x2c6, y + 1, x + 0x346, y + 0x58);
	box(self.shields_box(), x + 0x11a, y + 0x1fe, x + 0x341, y + 0x23a);
	box(self.unknown_66dc(), x + 0x11a, y + 0x168, x + 0x37f, y + 0x168);
	box(self.surplus_box(), x + 0x217, y + 0x23a, x + 0x303, y + 0x24e);
	box(self.eaten_box(), x + 0x120, y + 0x23a, x + 0x1f8, y + 0x24e);
	box(self.commerce_box(), x + 0x11a, y + 0x25e, x + 0x2be, y + 0x300);
	box(self.tax_box(), x + 0x1e4, y + 0x26d, x + 0x2a2, y + 0x281);
	box(self.science_box(), x + 0x1e4, y + 0x28c, x + 0x2a2, y + 0x2a0);
	box(self.luxury_box(), x + 0x1e4, y + 0x2ad, x + 0x2a2, y + 0x2c1);
	box(self.corruption_box(), x + 0x12a, y + 0x28d, x + 0x1be, y + 0x2a9);
	box(self.food_box(), x + 0x303, y + 0x243, x + 0x384, y + 0x2f8);
	box(self.shields_stock_box(), x + 0x387, y + 0x26d, x + 0x400, y + 0x300);
	box(self.units_box(), x + 0x127, y + 0x2cb, x + 0x300, y + 0x300);
	box(self.pollution_box(), x + 0x8e, y + 0x2d6, x + 0x118, y + 0x300);
	box(self.unknown_686c(), x, y + 0x1fc, x + 0x400, y + 0x300);
	box(self.queue_window_box(), x + 0x32e, y + 0x80, x + 0x3f9, y + 0x1e8);
}

void diplomacy_form_init(DiplomacyForm self) {
	engine::window_create(self.form(), 0, 0, the_screen_width(), the_screen_height(), gaddr<const char>(nullptr), child_flags, the_main_screen().as<Window>(), Window::none(), engine::WindowFrameMetrics::none());
	const RegionMap boxes = self.boxes();
	region_map_reset(boxes, 16u);
	// The boxes by id: x, y, width and height.
	static constexpr int32_t at[16][4] = {
		{0x16e, 0x2d1, 0x61, 0x18}, {0x1cf, 0x2d1, 0x61, 0x18}, {0x230, 0x2d1, 0x61, 0x18}, {0x2e7, 0x236, 0x1a, 0x18},
		{0x2e7, 0x24e, 0x1a, 0x18}, {0x105, 0x236, 0x1a, 0x18}, {0x105, 0x24e, 0x1a, 0x18}, {0x13c, 0x1cc, 0x192, 0x50},
		{0x119, 0x1dc, 0x1a, 0x18}, {0x119, 0x1f4, 0x1a, 0x18}, {0x2d6, 0x1dc, 0x1a, 0x18}, {0x2d6, 0x1f4, 0x1a, 0x18},
		{0x352, 0, 0xb6, 0x6b},     {0x32f, 0x6c, 0xc1, 0x5c},  {0x220, 0x294, 0x55, 0x18}, {0x27a, 0x294, 0x55, 0x18},
	};
	for (int32_t k = 0; k < 16; ++k) {
		const int32_t* p = at[k];
		region_map_add(boxes, k, 0, p[0], p[1], p[2], p[3], gaddr<const char>(nullptr));
	}
	engine::surface_init(self.leader_surface(), 0xc8, 0xf0, 0, 1, 0, 0);
	const TextField chat = self.chat();
	text_field_create(chat, 0x130, 0x188, 0x1a8, 0x18, self.as<Window>(), 0);
	text_field_set_text(chat, ::civ3::source_literals::str_none.ptr().as<int8_t>());
	text_field_set_limit(chat, 0x104);
	const Surface chat_surface = chat.form().surface();
	chat.background() = static_cast<int32_t>(0x80007fdb);
	engine::surface_set_style0(chat_surface, 0x80000000, 0xffffffff, 2, 2);
	chat.frame_dark() = static_cast<int32_t>(0x800056b2);
	chat.frame_light() = static_cast<int32_t>(0x800056b2);
	chat.selected_text() = static_cast<int32_t>(0x80000000);
	chat.selected_background() = static_cast<int32_t>(0x80005b36);
	chat.as<::civ3::Window>().set_focus(1);
	chat.padding() = 4;
	const DrawingFont no_font(0);
	engine::surface_set_font(chat_surface, font_get(0x10, 0), no_font, no_font, no_font);
	// The tables of the cities' and the units' items, made anew; the
	// original deletes the old ones, which its start-up never has.
	const auto table = [&](auto at, uint32_t count) {
		if (at.get()) crt::operator_delete(at.get());
		at.set(crt::operator_new(count * sizeof(TradableItemLayout)).as<TradableItem>());
		// Each label's word -1, no label of the game's.
		for (uint32_t k = 0; k < count; ++k)
			at[k].label() = TradableItem::generated_name();
	};
	table(self.items()[DiplomacyForm::cities], 512);
	table(self.items()[DiplomacyForm::units], 8192);
}

void advisor_words_init(AdvisorWords self) {
	self.trade_word().bytes()[0] = 0;
	self.kind() = 0;
	for (uint32_t k = 0; k < 6; ++k) {
		self.words()[k].bytes()[0] = 0;
		self.said()[k] = 0;
	}
}

void map_renderer_init(MapRenderer self, int32_t left, int32_t top, int32_t width, int32_t height, Map map) {
	engine::surface_init(self.as<Surface>(), static_cast<uint32_t>(width), static_cast<uint32_t>(height), 0x10, 1, 0, 0);
	self.area_left() = left;
	self.area_top() = top;
	self.area_right() = left + width;
	self.area_bottom() = top + height;
	civ3::ui::map_renderer_set_map(self, map);
	self.city() = 0;
}

void screens_start_up(Scenario scenario) {
	main_screen_init(civ3::the_main_screen());
	map_renderer_init(civ3::cast<MapRenderer>(scenario.map().renderer()), 0, 0, scenario.screen_width().get(), scenario.screen_height().get(), scenario.map());
	advisors_init(civ3::the_advisors());
	palace_view_init(the_palace_view());
	demographics_init(the_demographics());
	aerial_view_init(civ3::the_aerial_view());
	city_form_init(civ3::the_city_form());
	diplomacy_form_init(civ3::the_diplomacy_form());
}

void advisor_words_start_up() { advisor_words_init(civ3::the_advisor_words()); }

} // namespace civ3::ui
