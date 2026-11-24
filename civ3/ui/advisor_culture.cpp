// The cultural advisor's screen (civ3/include/civ3/ui/advisor_culture.h).

#include "civ3/ui/front_end.h"
#include "civ3/engine/window_graphics.h"
#include "civ3/engine/native/form_fill.h"
#include "civ3/engine/native/feedback.h"
#include "civ3/guest/bytes.h"
#include "civ3/engine/native/text_flow.h"
#include "civ3/engine/native/window_redraw.h"
#include "civ3/engine/files.h"
#include "civ3/engine/native/snippets.h"
#include "civ3/engine/native/sprites.h"
#include "civ3/engine/native/surface_drawing.h"
#include "civ3/engine/native/text_fields.h"
#include "civ3/engine/native/text_helpers.h"
#include "civ3/game/audio.h"
#include "civ3/ui/native/scroll_bar_input.h"
#include "civ3/engine/native/fonts.h"
#include "civ3/engine/native/lines.h"
#include "civ3/engine/native/window_helpers.h"
#include "civ3/engine/native/window_tooltip.h"
#include "civ3/game/native/dates.h"
#include "civ3/game/labels.h"
#include "civ3/ui/main_screen.h"
#include "civ3/game/scenario.h"
#include "civ3/game/map.h"
#include "civ3/ui/advisor_base.h"
#include "civ3/ui/civilopedia.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/source_literals.h"
#include "platform/input.h"
#include "civ3/ui/advisor_culture.h"

#include "civ3/crt/runtime.h"
#include "civ3/crt/strings.h"
#include "civ3/game/biq/building.h"
#include "civ3/game/city.h"
#include "civ3/game/game.h"
#include "civ3/game/player.h"
#include "civ3/guest/override.h"
#include "civ3/ui/city_form.h"
#include "civ3/ui/advisor_text.h"
#include "civ3/ui/advisors_form.h"
#include "civ3/ui/aerial_view.h"
#include "civ3/ui/regions.h"
#include "civ3/ui/screen_lifetimes.h"
#include "civ3/ui/scroll_bar.h"

#include <array>


namespace civ3::ui {

namespace {

using namespace advisor_text;

CIV3_GLOBAL(advisor_background, advisor_background, Surface);
CIV3_GLOBAL(advisor_map, advisor_map_view, MapView);
CIV3_GLOBAL(culture_text_formatter, unknown_00a2a7e8, uint32_t);

// The screen's fields, by their places in the form.
// The window's slots.
constexpr uint32_t rows = 8, building_rows = 7;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t s32(uint32_t v) { return static_cast<int32_t>(v); }

int32_t slot(const rc::Cpu& c, Form self, int32_t k) { return CultureAdvisor(c, self.addr).city_ids()[u32(k)].get(); }
uint32_t surface_of(Form self) { return self.surface().addr; }
void refresh(rc::Cpu& c, Form self) { self.window().refresh(c); }

Culture screen_culture(const rc::Cpu& c) { return player(c, the_main_screen(c).screen_player().get()).culture(); }

bool in_box(int32_t x, int32_t y, int32_t left, int32_t right, int32_t top, int32_t bottom) {
	return x >= left && x < right && y >= top && y < bottom;
}

// The meter's panel and the buildings' column, both over the Civilopedia's page on culture.
bool over_culture_help(int32_t x, int32_t y) {
	return in_box(x, y, 0x1ed, 0x29d, 0x63, 0xa4) || in_box(x, y, 0x175, 0x1b1, 0xf3, 0x2d6);
}

// What the mouse is over: the region's id, -1 where it is over none.
int32_t region_id_at(rc::Cpu& c, Form self, int32_t x, int32_t y) {
	// The id, which the map fills through a pointer to it; the call goes below it.
	constexpr uint32_t depth = 4;
	const Local<uint32_t> id = Frame(c).local<uint32_t>(depth);
	const int32_t found = direct_at<region_map_at>(c, depth, CultureAdvisor(c, self.addr).regions(), x, y, id.ptr(), gaddr<uint32_t>(0u));
	return found == -1 ? -1 : s32(id.get());
}

void set_city_cursor(rc::Cpu& c, Form self) {
	if ((the_game(c).preferences() & 0x80000) && !CultureAdvisor(c, self.addr).cursor_set()) {
		civ3::direct<civ3::engine::window_set_cursor_image>(c, civ3::Window(c, self.addr),
			screen_cursor_sprites(c)[city_cursor_index].addr, cursor_hot_x(c)[city_cursor_index].get(),
			cursor_hot_y(c)[city_cursor_index].get());
		CultureAdvisor(c, self.addr).cursor_set() = 1;
	}
}

void sound_if_on(rc::Cpu& c, uint32_t name) {
	if (civ3::direct<civ3::engine::feedback_on>(c)) civ3::direct<civ3::engine::feedback_play>(c, name);
}

// A column's header chosen: it sorts by it, or its order turns over if it already does.
void choose_column(rc::Cpu& c, Form self, int32_t column) {
	if (CultureAdvisor(c, self.addr).column().get() == column) {
		auto ascending = CultureAdvisor(c, self.addr).ascending();
		ascending[column] = ascending[column] == 0;
		return;
	}
	CultureAdvisor(c, self.addr).column() = column;
	civ3::direct<civ3::game::play_sound_effect>(c, 0x1a);
}

} // namespace

bool culture_date_after(rc::Cpu&, Date self, Date other) {
	// A part that is 0 stands for 1.
	const int32_t my_year = self.year(), their_year = other.year();
	const int32_t mine = my_year == 0 ? 1 : my_year;
	const int32_t theirs = their_year == 0 ? 1 : their_year;
	const uint32_t calendar = u32(self.unit());
	if (calendar == Date::years) return mine > theirs;
	if (calendar > Date::weeks) return false;
	if (mine > theirs) return true;
	// In the same year the original accepts equality of the parts.
	return mine == theirs && (calendar == Date::months ? self.month() == other.month() : self.week() == other.week());
}

bool date_before(rc::Cpu&, Date self, Date other) {
	const int32_t my_year = self.year(), their_year = other.year();
	const int32_t mine = my_year == 0 ? 1 : my_year;
	const int32_t theirs = their_year == 0 ? 1 : their_year;
	switch (self.unit()) {
	case Date::years: return mine < theirs;
	case Date::months:
		// The original adds one before comparing, including signed wrap.
		return mine < theirs || (mine == theirs && s32(u32(self.month()) + 1) < s32(u32(other.month()) + 1));
	case Date::weeks: return mine == theirs;
	default: return false;
	}
}

void culture_city_points(rc::Cpu& c, Culture self, City city, gaddr<int32_t> wonders, gaddr<int32_t> buildings,
                         gaddr<int32_t> rest) {
	if (buildings.addr) deref(c, buildings).set(0);
	if (wonders.addr) deref(c, wonders).set(0);
	if (rest.addr) deref(c, rest).set(0);
	const Scenario scenario = the_scenario(c);
	for (int32_t i = 0; i < scenario.building_count(); ++i) {
		if (!direct<cities::has_improvement>(c, city, i, false)) continue;
		const bool obsolete = direct<cities::improvement_obsolete>(c, city, i);
		const bool wonder = (scenario.buildings()[i].characteristics() & biq::Building::wonder) != 0;
		if (obsolete && !wonder) continue;
		const gaddr<int32_t> output = wonder ? wonders : buildings;
		if (output.addr) {
			const int32_t points = direct<culture::building_points>(c, self, i, city);
			const auto total = deref(c, output);
			total.set(total.get() + points);
		}
	}
	if (rest.addr) deref(c, rest).set(city.culture_income() - deref(c, wonders).get() - deref(c, buildings).get());
}

void culture_advisor_init(rc::Cpu& c, Form self) {
	const uint32_t a = self.addr;
	const CultureAdvisor screen(c, a);
	screen.unknown_2840() = 0;
	screen.cursor_set() = 0;
	screen.keeps_art() = 0;
	const Advisor base(c, a);
	base.said_at() = 0;
	base.faded_at() = 0;
	base.fade() = 0;
	base.fading() = 0;
	screen.previous_first_city() = -1;
	screen.previous_first_building() = -1;
	screen.view_icons() = 0;
	screen.meter() = 0;
	screen.arrow() = 0;
	screen.hovered_row() = -1;
	screen.sounded_row() = -1;
	for (uint32_t k = 0; k < screen.labels().count; ++k) screen.labels()[k].bytes()[0] = 0;
	screen.first_city() = 0;
	screen.city_count() = 0;
	for (uint32_t k = 0; k < 0x200; ++k) screen.city_ids()[k] = -1;
	for (uint32_t k = 0; k < 7; ++k) {
		screen.ascending()[k] = 1;
		screen.sorted_ascending()[k] = 1;
	}
	screen.ascending()[0] = 0;
	screen.column() = 1;
	screen.sorted_column() = 1;
	screen.sorted_ascending()[0] = 0;
	screen.ascending()[1] = 0;
	screen.sorted_ascending()[1] = 0;
	// The rows' boxes, each also a region of the mouse's, and the buildings'.
	for (uint32_t k = 0, y = 0x13a; k < rows; ++k, y += 0x2d) {
		const UiRect box = screen.row_boxes()[k];
		box.left() = 0x72;
		box.top() = static_cast<int32_t>(y);
		box.right() = 0x29e;
		box.bottom() = static_cast<int32_t>(y + 0x2d);
		civ3::direct<civ3::ui::region_map_add>(c, screen.regions(), static_cast<int32_t>(k), 0,
			0x72, static_cast<int32_t>(y), 0x22c, 0x2d, 0);
	}
	for (uint32_t k = 0, y = 0x136; k < building_rows; ++k, y += 0x37) {
		const UiRect box = screen.building_boxes()[k];
		box.left() = 0x2d4;
		box.top() = static_cast<int32_t>(y);
		box.right() = 0x3f1;
		box.bottom() = static_cast<int32_t>(y + 0x37);
		civ3::direct<civ3::ui::region_map_add>(c, screen.regions(),
			static_cast<int32_t>(rows + k), 0, 0x2d4, static_cast<int32_t>(y), 0x11d, 0x37, 0);
	}
	const uint32_t f = font(c, 0xc);
	const Button close = screen.close_button();
	screen.row_font() = f;
	screen.first_city() = 0;
	screen.selected_row() = -1;
	direct<button_create>(c, close, gaddr<const char>(0), 0x17, 0x3b8, 0x2ce, 0x48, 0x30, gaddr<void>(a), 0u);
	for (uint32_t k = 0; k < 3; ++k) close.images()[k] = advisor_close_sprites(c)[k].addr;
	temp_clear(c);
	temp_append_at(c, civ3::direct<civ3::engine::text_buffer_check_ptr>(c,
		civ3::StringPool(c, civ3::the_text_buffer(c).addr), text_labels(c)[labels::exit_word / sizeof(uint32_t)].get()).addr);
	civ3::direct<civ3::ui::button_set_tooltip>(c, civ3::Button(c, close.addr), civ3::temp_str(c).addr);
	Window(c, close.addr).close(c);
	// The map's frame (left, top, right, bottom, twice).
	static constexpr std::array<uint32_t, 8> frame = {0x5e, 0x140, 0x5e, 0x2c7, 0x3d5, 0x140, 0x3d5, 0x2c7};
	for (uint32_t k = 0; k < frame.size(); ++k) screen.map_frame()[k] = static_cast<int32_t>(frame[k]);
	screen.map() = advisor_map(c).addr;
	civ3::direct<civ3::ui::scroll_bar_defaults_small>(c);
	civ3::direct<civ3::ui::scroll_bar_create>(c, screen.rows_bar(), 0x5e, 0x142, 0xa, 0x160, a, 0,
		0);
	civ3::direct<civ3::ui::scroll_bar_create>(c, screen.buildings_bar(), 0x3c5, 0x131, 0xa, 0x18d,
		a, 1, 0);
	Window(c, screen.rows_bar().addr).close(c);
	Window(c, screen.buildings_bar().addr).close(c);
}

void culture_advisor_command(rc::Cpu& c, Form self, int32_t id) {
	if (id == 0x17) {
		Window(c, self.window().parent()).invoke_button(c, 0);
		return;
	}
	if (id != 0) return;
	const int32_t selected = CultureAdvisor(c, self.addr).selected_row().get();
	if (selected < 0 || civ3::the_scenario(c).game_setup().unknown_1a72().get()) return;
	const uint32_t city = city_at(c, slot(c, self, selected));
	self.window().close(c);
	civ3::direct<civ3::game::play_sound_effect>(c, 7);
	direct<aerial_view_open>(c, the_aerial_view(c), gaddr<City>(city));
	civ3::direct<civ3::ui::window_open>(c, civ3::the_advisors(c).form().window(), 0);
	civ3::direct<civ3::ui::window_open>(c, civ3::Window(c, self.addr), 0);
}

void culture_advisor_paint(rc::Cpu& c, Form self) {
	const uint32_t surface = surface_of(self);
	direct<culture_advisor_list_cities>(c, self);
	// The aerial view's button, where there is a city and the scenario lets it.
	if (slot(c, self, 0) != -1 && !civ3::the_scenario(c).game_setup().unknown_1a72().get())
		Window(c, CultureAdvisor(c, self.addr).view_button().addr).open(c, 0);
	else
		Window(c, CultureAdvisor(c, self.addr).view_button().addr).close(c);
	civ3::direct<civ3::engine::opengl_init>(c, the_line_renderer(c),
		civ3::Surface(c, surface));
	const uint32_t own = Surface(c, surface).jgl_surface().get();
	civ3::direct<civ3::engine::form_clear>(c, civ3::Form(c, self.addr),
		own ? civ3::engine::WindowSurface(c, own).clear_colour(c) : 0xff);
	// The advisors' common background, but its leftmost part.
	const Surface back = advisor_background(c);
	const uint32_t height = back.jgl_surface().get() ? civ3::engine::WindowSurface(c, back.jgl_surface().get()).height(c) : 0;
	const uint32_t width = back.jgl_surface().get() ? civ3::engine::WindowSurface(c, back.jgl_surface().get()).width(c) : 0;
	civ3::direct<civ3::engine::surface_copy_same_area>(c, back, civ3::Surface(c, surface), 0x42,
		0, width - 0x42, height);
	direct<culture_advisor_sort>(c, self);
	int32_t x = -1, y = -1;
	const int32_t selected = CultureAdvisor(c, self.addr).selected_row().get();
	if (selected >= 0) {
		if (const uint32_t city = city_at(c, slot(c, self, selected))) {
			x = City(c, city).x().get();
			y = City(c, city).y().get();
		}
	}
	direct<culture_advisor_draw_map>(c, self, true, x, y);
	// The selection kept among the rows shown, and its arrow.
	const int32_t top = CultureAdvisor(c, self.addr).first_city().get();
	int32_t row = CultureAdvisor(c, self.addr).selected_row().get() - top;
	if (row < 0) {
		row = 0;
		CultureAdvisor(c, self.addr).selected_row() = top;
	} else if (row >= static_cast<int32_t>(rows)) {
		row = rows - 1;
		CultureAdvisor(c, self.addr).selected_row() = top + row;
	}
	const UiRect box = CultureAdvisor(c, self.addr).row_boxes()[row];
	civ3::direct<civ3::engine::sprite_draw>(c, civ3::Sprite(c, CultureAdvisor(c, self.addr).arrow().get()),
		civ3::Surface(c, surface), u32(box.right().get()), u32(box.top().get()) + 0xd, civ3::Palette(c, 0));
	direct<culture_advisor_draw_titles>(c, self);
	direct<culture_advisor_draw_total>(c, self);
	direct<culture_advisor_draw_cities>(c, self);
	direct<culture_advisor_draw_buildings>(c, self);
	civ3::direct<civ3::ui::advisor_draw>(c, civ3::Advisor(c, self.addr));
}

void culture_advisor_draw_titles(rc::Cpu& c, Form self) {
	const uint32_t surface = surface_of(self);
	const auto label = [&](uint32_t index, uint32_t f, int32_t x, int32_t y) {
		temp_clear(c);
		temp_append_at(c, CultureAdvisor(c, self.addr).labels()[index].addr);
		draw_temp_at(c, surface, f, x, y);
	};
	set_font(c, surface, font(c, 0xe));
	style_black(c, surface);
	temp_clear(c);
	temp_append_at(c, CultureAdvisor(c, self.addr).labels()[20].addr);
	draw_temp_at(c, surface, font(c, 0xe), 0x7c, 0x107);
	temp_clear(c);
	const uint32_t f = font(c, 0xc);
	temp_append_at(c, CultureAdvisor(c, self.addr).labels()[0].addr);
	draw_temp_at(c, surface, f, 0xed, 0x107);
	label(7, f, 0x12d, 0x107);
	style(c, surface, 0x800014d2);
	label(0, f, 0x180, 0x100);
	int32_t y = DrawingFont(c, f).baseline_height().get() + 0x107;
	label(1, f, 0x180, y);
	y -= DrawingFont(c, f).baseline_height().get();
	style(c, surface, 0x800041e0);
	label(3, f, 0x1cb, y);
	style(c, surface, 0x80007984);
	label(5, f, 0x239, y);
	temp_clear(c);
	set_font(c, surface, font(c, 0x18));
	style_black(c, surface);
	// The title, its letters spread out, over the background's strip of it.
	temp_clear(c);
	temp_append_at(c, CultureAdvisor(c, self.addr).labels()[25].addr);
	civ3::direct<civ3::engine::text_spread>(c, civ3::temp_str(c).addr, 0x104, 0x20, 2);
	const Surface back = advisor_background(c);
	const uint32_t width = back.jgl_surface().get() ? civ3::engine::WindowSurface(c, back.jgl_surface().get()).width(c) : 0;
	civ3::direct<civ3::engine::surface_copy_same_area>(c, back, civ3::Surface(c, surface), 0,
		0x15, width, 0x1a);
	// Its rectangle, which the text's drawing gets a pointer to; the call goes below it.
	constexpr uint32_t depth = 0x10;
	const UiRect rect = Frame(c).local<UiRect>(depth);
	rect.left() = 0xf7;
	rect.top() = 0x15;
	rect.right() = 0x309;
	rect.bottom() = 0x2f;
	civ3::direct_at<civ3::engine::surface_draw_text_in_rect>(c, depth, civ3::Surface(c, surface),
		civ3::temp_str(c).addr, civ3::Clip(c, rect.addr), static_cast<int32_t>(temp_length(c)));
	// The date.
	temp_clear(c);
	temp_append_at(c, CultureAdvisor(c, self.addr).labels()[27].addr);
	temp_append(c, " ");
	civ3::direct<civ3::game::date_append_text>(c);
	draw_temp_at(c, surface, font(c, 0x10), 0x1ed, 0xc8);
	temp_clear(c);
}

void culture_advisor_draw_cities(rc::Cpu& c, Form self) {
	const uint32_t surface = surface_of(self);
	int32_t k = CultureAdvisor(c, self.addr).first_city().get();
	const bool scrolled = k > 0;
	for (uint32_t row = 0; slot(c, self, k) != -1 && row < rows; ++row, ++k) {
		const UiRect box = CultureAdvisor(c, self.addr).row_boxes()[row];
		style_black(c, surface);
		if (CultureAdvisor(c, self.addr).hovered_row().get() == s32(row)) style(c, surface, 0x80005960);
		if (CultureAdvisor(c, self.addr).selected_row().get() == k) style(c, surface, 0x800001d7);
		const uint32_t f = font(c, 0xe);
		const uint32_t city = city_at(c, slot(c, self, k));
		temp_clear(c);
		temp_append_at(c, City(c, city).name().addr);
		fit_by_font(c, f, 0x64);
		const int32_t x = box.left().get() + 0xa, y = box.top().get();
		draw_temp_at(c, surface, f, x, y + 7);
		civ3::direct<civ3::engine::sprite_draw>(c, civ3::Sprite(c, CultureAdvisor(c, self.addr).meter().get()),
			civ3::Surface(c, surface), u32(x), u32(y + 0x19), civ3::Palette(c, 0));
		// The bar: the player's culture in the city, against the next power of the border factor.
		const int32_t culture = City(c, city).culture()[City(c, city).owner().get()].get();
		const int32_t factor = the_scenario(c).rules().border_factor().get();
		uint32_t next = u32(factor);
		if (factor > 1) {
			while (s32(next) <= culture) next *= u32(factor);
		}
		const auto fraction = static_cast<float>(static_cast<double>(culture) / static_cast<double>(s32(next)));
		if (culture > 0) {
			const uint32_t rgb = 0x80006f0a;
			const auto width = static_cast<uint32_t>(civ3::ftol(static_cast<double>(fraction) * 69.0));
			civ3::direct<civ3::engine::window_fill_rect>(c, civ3::Form(c, self.addr), u32(x), u32(y + 0x1a), width,
				0xb, rgb);
		}
		direct<culture_advisor_draw_row>(c, self, city, s32(row));
	}
	const ScrollBar bar = CultureAdvisor(c, self.addr).rows_bar();
	if (CultureAdvisor(c, self.addr).city_count().get() > k || scrolled) {
		direct<scroll_bar_set_range>(c, bar, 0, CultureAdvisor(c, self.addr).city_count().get() - s32(rows));
		const int32_t last = CultureAdvisor(c, self.addr).city_count().get() - s32(rows), top = CultureAdvisor(c, self.addr).first_city().get();
		CultureAdvisor(c, self.addr).previous_first_city() = last;
		direct<scroll_bar_set_position>(c, bar, top);
		if (!civ3::direct<civ3::engine::window_shown>(c, civ3::Window(c, bar.addr))) Window(c, bar.addr).open(c, 0);
	} else {
		Window(c, bar.addr).close(c);
	}
}

void culture_advisor_draw_row(rc::Cpu& c, Form self, uint32_t city, int32_t row) {
	const uint32_t surface = surface_of(self);
	const int32_t y = row * 0x2d + 0x14b;
	const uint32_t f = font(c, 0xc);
	temp_clear(c);
	style_black(c, surface);
	temp_append_int(c, City(c, city).culture()[City(c, city).owner().get()].get());
	draw_temp_centered(c, surface, f, 0xf2, y, 0x1e);
	temp_clear(c);
	temp_append_int(c, City(c, city).culture_level().get());
	draw_temp_centered(c, surface, f, 0x147, y, 0xa);
	temp_clear(c);
	style(c, surface, 0x800014d2);
	temp_append_int(c, City(c, city).culture_income().get());
	draw_temp_centered(c, surface, f, 0x191, y, 0xa);
	temp_clear(c);
	style_black(c, surface);
	temp_append_at(c, CultureAdvisor(c, self.addr).labels()[2].addr);
	draw_temp_centered(c, surface, f, 0x1be, y, 0xa);
	// What the city's wonders and other buildings earn, which the function fills through pointers to them; the
	// calls go below them.
	constexpr uint32_t depth = 0xc;
	const Frame frame(c);
	const auto wonders = frame.local<int32_t>(4), others = frame.local<int32_t>(8);
	const auto rest = frame.local<int32_t>(12);
	direct_at<culture_city_points>(c, depth, screen_culture(c), City(c, city), wonders.ptr(), others.ptr(), rest.ptr());
	const int32_t earned_by_others = others.get(), earned_by_wonders = wonders.get();
	temp_clear(c);
	style(c, surface, 0x800041e0);
	temp_append_int(c, earned_by_others);
	draw_temp_centered(c, surface, f, 0x1eb, y, 0xa);
	temp_clear(c);
	style_black(c, surface);
	temp_append_at(c, CultureAdvisor(c, self.addr).labels()[4].addr);
	draw_temp_centered(c, surface, f, 0x21d, y, 0xa);
	temp_clear(c);
	style(c, surface, 0x80007984);
	temp_append_int(c, earned_by_wonders);
	draw_temp_centered(c, surface, f, 0x24f, y, 0xa);
	temp_clear(c);
}

void culture_advisor_draw_total(rc::Cpu& c, Form self) {
	const uint32_t surface = surface_of(self);
	const uint32_t f = font(c, 0xc);
	style(c, surface, 0x80000de5);
	temp_clear(c);
	temp_append_at(c, CultureAdvisor(c, self.addr).labels()[22].addr);
	draw_temp_centered(c, surface, f, 0x1ed, 0x74, 0xb0);
	temp_clear(c);
	const uint32_t total = font(c, 0xe);
	temp_append_int(c, screen_culture(c).total());
	draw_temp_centered(c, surface, total, 0x1ed, 0x85, 0xb0);
	temp_clear(c);
}

void culture_advisor_draw_buildings(rc::Cpu& c, Form self) {
	const uint32_t surface = surface_of(self);
	CultureAdvisor(c, self.addr).building_count() = 0;
	const uint32_t title = font(c, 0x12);
	const int32_t selected = CultureAdvisor(c, self.addr).selected_row().get();
	if (selected < 0) return;
	const uint32_t city = city_at(c, slot(c, self, selected));
	if (!city) return;
	temp_clear(c);
	style_black(c, surface);
	set_font(c, surface, title);
	temp_append_at(c, City(c, city).name().addr);
	fit_by_surface(c, surface, 0x69);
	// The rectangle of the city's name, which the text's drawing gets a pointer to; the call goes below it.
	constexpr uint32_t depth = 0x10;
	const UiRect rect = Frame(c).local<UiRect>(depth);
	rect.left() = 0x320;
	rect.top() = 0xff;
	rect.right() = 0x389;
	rect.bottom() = 0x113;
	civ3::direct_at<civ3::engine::surface_draw_text_in_rect>(c, depth, civ3::Surface(c, surface),
		civ3::temp_str(c).addr, civ3::Clip(c, rect.addr), static_cast<int32_t>(temp_length(c)));
	for (uint32_t k = 0; k < building_rows; ++k) CultureAdvisor(c, self.addr).shown_buildings()[k] = -1;
	const uint32_t f = font(c, 0xa);
	set_font(c, surface, f);
	const Array<Text<0x104>, 30> labels = CultureAdvisor(c, self.addr).labels();
	bool more = false;
	// A wonder (or great wonder) in one colour, others in another.
	const auto kind_colour = [&](uint32_t b) {
		const uint32_t flags = the_scenario(c).buildings()[b].characteristics();
		style(c, surface, !(flags & 4) && !(flags & 8) ? 0x800041e0 : 0x80007984);
	};
	for (int32_t i = 0; i < the_scenario(c).building_count().get(); ++i) {
		const auto b = u32(i);
		if (!civ3::direct<civ3::cities::has_improvement>(c, civ3::City(c, city),
			static_cast<int32_t>(b), false)) continue;
		const bool obsolete = static_cast<uint8_t>(civ3::direct<civ3::cities::improvement_obsolete>(c,
			civ3::City(c, city), static_cast<int32_t>(b)));
		const biq::Building record = the_scenario(c).buildings()[b];
		if (obsolete && !(record.characteristics() & 4)) continue;
		if (record.culture() <= 0) continue;
		const int32_t row = CultureAdvisor(c, self.addr).building_count().get() - CultureAdvisor(c, self.addr).first_building().get();
		if (row < 0 || row >= static_cast<int32_t>(building_rows)) {
			more = true;
		} else {
			CultureAdvisor(c, self.addr).shown_buildings()[u32(row)] = i;
			const UiRect box = CultureAdvisor(c, self.addr).building_boxes()[row];
			const int32_t left = box.left().get() + 0xa, top = box.top().get();
			const Sprite icon = direct<city_form_building_icon>(c, the_city_form(c), i, false);
			direct<engine::sprite_draw>(c, icon, Surface(c, surface), u32(left), u32(top), Palette(c, 0));
			kind_colour(b);
			int32_t x = left + 0x37, y = top + 5;
			temp_clear(c);
			temp_append_at(c, the_scenario(c).buildings()[b].name().addr);
			temp_append(c, " ");
			temp_append_at(c, labels[11].addr);
			temp_append(c, " ");
			temp_append_at(c, City(c, city).name().addr);
			fit_by_font(c, f, 0x8f);
			draw_temp_at(c, surface, f, x, y);
			temp_clear(c);
			y += 0xf;
			style_black(c, surface);
			temp_append_at(c, labels[12].addr);
			temp_append(c, " ");
			const BuildingEntry entry = City(c, city).buildings().entries()[b];
			// Its year, BC where it is below 0.
			const int32_t year = entry.year().get();
			temp_append_int(c, year < 0 ? s32(0 - u32(year)) : year);
			temp_append(c, " ");
			temp_append_at(c, civ3::direct<civ3::engine::text_buffer_check_ptr>(c,
				civ3::StringPool(c, civ3::the_text_buffer(c).addr),
				text_labels(c)[(year < 0 ? 0x4a8 : 0x4ac) / sizeof(uint32_t)].get()).addr);
			draw_temp_at(c, surface, f, x, y);
			temp_clear(c);
			y += 0xf;
			temp_append_at(c, labels[26].addr);
			draw_temp_at(c, surface, f, x, y);
			x += s32(civ3::direct<civ3::engine::font_text_width>(c, civ3::DrawingFont(c, f), civ3::temp_str(c).addr));
			temp_clear(c);
			temp_append(c, " ");
			kind_colour(b);
			temp_append_int(c, City(c, city).buildings().entries()[b].culture().get());
			draw_temp_at(c, surface, f, x, y);
			style_black(c, surface);
		}
		CultureAdvisor(c, self.addr).building_count() = CultureAdvisor(c, self.addr).building_count().get() + 1;
	}
	const ScrollBar bar = CultureAdvisor(c, self.addr).buildings_bar();
	if (more) {
		direct<scroll_bar_set_range>(c, bar, 0, CultureAdvisor(c, self.addr).building_count().get() - s32(building_rows));
		const int32_t last = CultureAdvisor(c, self.addr).building_count().get() - s32(building_rows), top = CultureAdvisor(c, self.addr).first_building().get();
		CultureAdvisor(c, self.addr).previous_first_building() = last;
		direct<scroll_bar_set_position>(c, bar, top);
		if (!civ3::direct<civ3::engine::window_shown>(c, civ3::Window(c, bar.addr))) Window(c, bar.addr).open(c, 0);
	} else {
		Window(c, bar.addr).close(c);
	}
}

void culture_advisor_draw_map(rc::Cpu& c, Form self, bool redraw, int32_t x, int32_t y) {
	const uint32_t surface = surface_of(self);
	const MapView view(c, CultureAdvisor(c, self.addr).map().get());
	int32_t left = 0x50, top = 0x5a;
	// The map centred in its box along its shorter side.
	const int32_t fit = view.aspect().get();
	if (fit > 1) top += (view.box_height().get() - view.height().get()) / 2;
	else if (fit < 1) left += (view.box_width().get() - view.width().get()) / 2;
	const int32_t width = view.width().get(), height = view.height().get();
	const uint32_t own = Surface(c, surface).jgl_surface().get();
	direct<engine::window_fill_rect>(c, self, u32(left), u32(top), u32(width), u32(height),
	                                 own ? civ3::engine::WindowSurface(c, own).clear_colour(c) : 0xff);
	direct<engine::surface_copy_area>(c, view.drawn(), Surface(c, surface), 0, 0, u32(left), u32(top),
		u32(view.width().get()), u32(view.height().get()));
	if (x >= 0 || y >= 0) {
		// The city's place in the map's pixels, which the function fills through pointers; the call goes below them.
		constexpr uint32_t depth = 8;
		const Frame frame(c);
		const auto px = frame.local<int32_t>(4), py = frame.local<int32_t>(8);
		civ3::direct_at<civ3::map::minimap_place>(c, depth, x, y, px.ptr(), py.ptr(), view.width().get(),
			view.height().get());
		const int32_t at_x = px.get(), at_y = py.get();
		civ3::direct<civ3::engine::opengl_set_opacity>(c, the_line_renderer(c), 0xc0);
		civ3::direct<civ3::engine::opengl_set_line_width>(c, the_line_renderer(c), 1);
		civ3::direct<civ3::engine::opengl_set_color>(c, the_line_renderer(c), 0x800003ff);
		const int32_t line_y = at_y + top;
		civ3::direct<civ3::engine::opengl_draw_line>(c, the_line_renderer(c), left,
			line_y, view.width().get() + left, line_y);
		const int32_t line_x = left + at_x;
		civ3::direct<civ3::engine::opengl_draw_line>(c, the_line_renderer(c), line_x,
			top, line_x, view.height().get() + top);
	}
	if (redraw) {
		// The rectangle drawn, which the redraw gets a pointer to; the call goes below it.
		constexpr uint32_t depth = 0x10;
		const UiRect rect = Frame(c).local<UiRect>(depth);
		rect.left() = u32(left);
		rect.top() = u32(top);
		rect.right() = u32(left + width);
		rect.bottom() = u32(top + height);
		civ3::direct_at<civ3::engine::window_redraw_rect>(c, depth, civ3::Form(c, self.addr),
			civ3::UiRect(c, rect.addr), 0);
	}
}

void culture_advisor_left_up(rc::Cpu& c, Form self, int32_t x, int32_t y) {
	civ3::direct<civ3::ui::advisor_click>(c, civ3::Advisor(c, self.addr), x, y);
	const bool shift = (platform::input::asynchronous_key_state(c, 0x10) >> 8 & 0xff) != 0;
	direct<culture_advisor_header_click>(c, self, x, y, shift);
	const int32_t id = region_id_at(c, self, x, y);
	if (id != -1 && id < static_cast<int32_t>(rows)) {
		const int32_t k = CultureAdvisor(c, self.addr).first_city().get() + id;
		if (city_at(c, slot(c, self, k))) {
			CultureAdvisor(c, self.addr).selected_row() = k;
			CultureAdvisor(c, self.addr).first_building() = 0;
		}
	}
	refresh(c, self);
}

void culture_advisor_scrolled(rc::Cpu& c, Form self, int32_t which, int32_t position) {
	const CultureAdvisor advisor(c, self.addr);
	(which == 0 ? advisor.first_city() : advisor.first_building()) = position;
	refresh(c, self);
}

void culture_advisor_select_city(rc::Cpu& c, Form self, uint32_t city) {
	const int32_t count = CultureAdvisor(c, self.addr).city_count().get();
	for (int32_t k = 0; k < count; ++k)
		if (slot(c, self, k) == City(c, city).id().get()) CultureAdvisor(c, self.addr).selected_row() = k;
}

void culture_advisor_right_up(rc::Cpu& c, Form self, int32_t x, int32_t y) {
	if (over_culture_help(x, y)) {
		civ3::direct<civ3::ui::civilopedia_open>(c, civ3::the_civilopedia(c),
			::civ3::source_literals::str_gcon_culture.ptr().addr, 1);
		return;
	}
	const int32_t id = region_id_at(c, self, x, y);
	if (id == -1) return;
	if (id < static_cast<int32_t>(rows)) {
		// A city: to the domestic advisor, if the one shown closes.
		const AdvisorsForm advisors = the_advisors(c);
		if (slot(c, self, id) == -1 || !advisors.current()) return;
		if (!direct<advisors_can_close>(c, advisors)) return;
		advisors.current() = 0;
		if (!civ3::direct<civ3::engine::window_shown>(c, civ3::Window(c, advisors.addr))) return;
		Window(c, advisors.addr).refresh(c);
		direct<advisors_refresh>(c, advisors);
		return;
	}
	const uint32_t n = u32(id) - rows;
	if (s32(n) >= static_cast<int32_t>(building_rows)) return;
	const int32_t building = CultureAdvisor(c, self.addr).shown_buildings()[n].get();
	if (building == -1) return;
	const uint32_t kind = civ3::direct<civ3::biq::building::civilopedia_kind>(c, u32(building));
	const uint32_t link = static_cast<uint32_t>(civ3::direct<civ3::ui::civilopedia_link>(c, civ3::the_civilopedia(c),
		building, static_cast<int32_t>(kind)));
	civ3::direct<civ3::ui::civilopedia_show_entry>(c, civ3::the_civilopedia(c),
		static_cast<int32_t>(link), 1);
}

bool culture_advisor_release(rc::Cpu& c, Form self) {
	const CultureAdvisor advisor(c, self.addr);
	if (!advisor.keeps_art()) {
		const auto release = [&](Field<uint32_t> owned, uint32_t count) {
			const uint32_t art = owned;
			if (!art) return;
			Sprite(c, art).delete_vector(c, count);
			owned = 0;
		};
		release(advisor.view_icons(), 3);
		release(advisor.meter(), 1);
		release(advisor.arrow(), 1);
	}
	return true;
}

void culture_advisor_mouse_move(rc::Cpu& c, Form self, int32_t x, int32_t y) {
	const CultureAdvisor advisor(c, self.addr);
	const int32_t before = advisor.hovered_region();
	bool over_row = false;
	civ3::direct<civ3::ui::advisor_mouse_move>(c, civ3::Advisor(c, self.addr), x, y);
	int32_t hovered;
	if (over_culture_help(x, y)) {
		set_city_cursor(c, self);
		if (before != 8) sound_if_on(c, ::civ3::source_literals::str_mouseoverright.ptr().addr);
		hovered = 8;
	} else {
		const int32_t id = region_id_at(c, self, x, y);
		hovered = id != -1 ? id : (advisor.hovered_region().get() ? -1 : 0);
		if (id != -1 && hovered >= static_cast<int32_t>(rows) && advisor.shown_buildings()[u32(hovered) - rows].get() != -1) {
			set_city_cursor(c, self);
			if (hovered != advisor.hovered_region().get()) sound_if_on(c, ::civ3::source_literals::str_mouseoverright.ptr().addr);
		} else if (CultureAdvisor(c, self.addr).cursor_set()) {
			civ3::direct<civ3::engine::window_set_cursor>(c, civ3::Window(c, self.addr), 0x7f00);
			advisor.cursor_set() = 0;
		}
	}
	advisor.hovered_region() = hovered;
	for (uint32_t row = 0; row < rows; ++row) {
		const UiRect box = CultureAdvisor(c, self.addr).row_boxes()[row];
		if (x < box.left().get() || x > box.right().get() || y > box.bottom().get() || y < box.top().get()) continue;
		const uint32_t sounded = CultureAdvisor(c, self.addr).sounded_row().get();
		CultureAdvisor(c, self.addr).hovered_row() = row;
		over_row = true;
		if (row == sounded) continue;
		CultureAdvisor(c, self.addr).sounded_row() = row;
		if (slot(c, self, s32(row)) != -1) {
			sound_if_on(c, ::civ3::source_literals::str_mouseoverleftright.ptr().addr);
			civ3::direct<civ3::game::play_sound_effect>(c, 0xf);
		}
		refresh(c, self);
	}
	if (!over_row) {
		const int32_t sounded = CultureAdvisor(c, self.addr).sounded_row().get();
		CultureAdvisor(c, self.addr).hovered_row() = -1;
		if (sounded != -1) {
			CultureAdvisor(c, self.addr).sounded_row() = -1;
			refresh(c, self);
		}
	}
}

void culture_advisor_wheel(rc::Cpu& c, Form self, int32_t delta, int32_t x, int32_t) {
	direct<engine::tooltip_hide>(c);
	const bool over_rows = x < 0x2d2;
	const CultureAdvisor advisor(c, self.addr);
	Field<int32_t> first = over_rows ? advisor.first_city() : advisor.first_building();
	const int32_t top = first;
	if (delta > 0) {
		if (top > 0) {
			first = top - 1;
			refresh(c, self);
		}
	} else if (top < (over_rows ? advisor.previous_first_city() : advisor.previous_first_building())) {
		first = top + 1;
		refresh(c, self);
	}
}

void culture_advisor_double_click(rc::Cpu& c, Form self, int32_t x, int32_t y) {
	const int32_t id = region_id_at(c, self, x, y);
	if (id == -1 || id >= static_cast<int32_t>(rows)) return;
	if (!city_at(c, slot(c, self, CultureAdvisor(c, self.addr).first_city().get() + id))) return;
	self.window().close(c);
	const uint32_t city = city_at(c, slot(c, self, CultureAdvisor(c, self.addr).first_city().get() + id));
	civ3::direct<civ3::cities::zoom_to>(c, civ3::City(c, city), 0x74);
}

void culture_advisor_list_cities(rc::Cpu& c, Form self) {
	CultureAdvisor(c, self.addr).city_count() = 0;
	for (uint32_t k = 0; k < 0x200; ++k) CultureAdvisor(c, self.addr).city_ids()[k] = -1;
	for (int32_t id = 0; id <= the_city_list(c).last().get(); ++id) {
		const uint32_t city = city_at(c, id);
		if (!city || City(c, city).owner().get() != static_cast<uint32_t>(civ3::the_main_screen(c).screen_player().get())) continue;
		const int32_t count = CultureAdvisor(c, self.addr).city_count().get();
		CultureAdvisor(c, self.addr).city_ids()[u32(count)] = id;
		CultureAdvisor(c, self.addr).city_count() = count + 1;
	}
	const int32_t count = CultureAdvisor(c, self.addr).city_count().get();
	if (CultureAdvisor(c, self.addr).first_city().get() != 0) {
		if (count < static_cast<int32_t>(rows)) CultureAdvisor(c, self.addr).first_city() = 0;
		if (CultureAdvisor(c, self.addr).first_city().get() + s32(rows) > count) CultureAdvisor(c, self.addr).first_city() = count - s32(rows);
	}
	if (CultureAdvisor(c, self.addr).selected_row().get() < 0 && CultureAdvisor(c, self.addr).city_count().get() > 0) CultureAdvisor(c, self.addr).selected_row() = 0;
}

void culture_advisor_header_click(rc::Cpu& c, Form self, int32_t x, int32_t y, bool shift) {
	if (y <= 0xf6 || y >= 0x120) return;
	// The first header holds two columns: Shift chooses the first.
	if (x >= 0x6e && x < 0xd5) return choose_column(c, self, shift ? 0 : 1);
	if (x >= 0xdc && x < 0x122) return choose_column(c, self, 2);
	if (x >= 0x122 && x < 0x169) return choose_column(c, self, 3);
	if (x >= 0x177 && x < 0x1b0) return choose_column(c, self, 4);
	if (x >= 0x1be && x < 0x22c) return choose_column(c, self, 5);
	if (x >= 0x22c && x < 0x28c) return choose_column(c, self, 6);
}

void culture_advisor_sort(rc::Cpu& c, Form self) {
	if (CultureAdvisor(c, self.addr).city_count().get() < 2) return;
	const int32_t sorted = CultureAdvisor(c, self.addr).column().get();
	CultureAdvisor(c, self.addr).sorted_column() = sorted;
	CultureAdvisor(c, self.addr).sorted_ascending()[u32(sorted)] = CultureAdvisor(c, self.addr).ascending()[u32(sorted)].get();
	// The earned culture's parts, which the function fills through pointers to them; the calls go below them.
	constexpr uint32_t depth = 8;
	const Frame frame(c);
	const auto wonders = frame.local<int32_t>(4), others = frame.local<int32_t>(8);
	std::array<int16_t, 0x200> order{};
	// Selection by the column; `chosen` stays the last where no city's value reaches the bound, and starts at the
	// first row where none does at all (docs/re/departures.md, "The advisors' sorts past their bounds").
	int32_t chosen = 0;
	for (int32_t out = 0; out < CultureAdvisor(c, self.addr).city_count().get(); ++out) {
		const CultureAdvisor advisor(c, self.addr);
		const auto dir = [&] { return advisor.ascending()[advisor.column().get()].get(); };
		int32_t best = dir() == 1 ? -99999999 : 99999999;
		int32_t best_id = -1;
		for (int32_t k = 0; k < CultureAdvisor(c, self.addr).city_count().get(); ++k) {
			const int32_t id = slot(c, self, k);
			if (id == -1) continue;
			const uint32_t city = city_at(c, id);
			if (!city) continue;
			const int32_t column = CultureAdvisor(c, self.addr).column().get();
			const bool ascending = dir() == 1;
			const auto take = [&] {
				best_id = City(c, city).id().get();
				chosen = k;
			};
			if (column == 0 || column == 1) {
				if (best_id == -1) {
					take();
				} else if (column == 0) {
					const Date a = City(c, city).founded(), b = City(c, city_at(c, best_id)).founded();
					const bool after = ascending ? date_before(c, a, b) : culture_date_after(c, a, b);
					if (!after) take();
				} else {
					const int32_t compared = crt::compare_ignoring_case(c, City(c, city).name().addr, City(c, city_at(c, best_id)).name().addr);
					if (ascending ? compared >= 0 : compared <= 0) take();
				}
				continue;
			}
			int32_t value;
			if (column == 2) value = City(c, city).culture()[City(c, city).owner().get()].get();
			else if (column == 3) value = City(c, city).culture_level().get();
			else if (column == 4) value = City(c, city).culture_income().get();
			else if (column == 5 || column == 6) {
				direct_at<culture_city_points>(c, depth, screen_culture(c), City(c, city), wonders.ptr(), others.ptr(), gaddr<int32_t>(0u));
				value = (column == 5 ? others : wonders).get();
			} else {
				continue;
			}
			if (ascending ? value >= best : value <= best) {
				best = value;
				take();
			}
		}
		order[static_cast<size_t>(out)] = static_cast<int16_t>(best_id);
		CultureAdvisor(c, self.addr).city_ids()[u32(chosen)] = -1;
	}
	for (int32_t k = 0; k < CultureAdvisor(c, self.addr).city_count().get(); ++k) CultureAdvisor(c, self.addr).city_ids()[u32(k)] = order[static_cast<size_t>(k)];
}

// The text of how a culture compares with another's (0x004f8dc0): the
// CULT record culture::opinion picks, and advice_value 0 where the first is
// over four thirds of the second (0x004f8dd4), else 2 where it is over three
// quarters of it (0x004f8dee), else left. Its `this` is unread.
uint32_t culture_compare_text(rc::Cpu& c, uint32_t receiver, int32_t mine, int32_t theirs) {
	Field<int32_t> value = civ3::the_advisors(c).mood();
	// The products wrap, as the original's lea and shl do.
	const auto times = [](int32_t v, uint32_t k) { return s32(u32(v) * k); };
	if (times(theirs, 4) < times(mine, 3)) value = 0;
	else if (s32(u32(times(mine, 4)) - u32(times(theirs, 3))) != 0 && times(theirs, 3) <= times(mine, 4)) value = 2;
	// The call at 0x004f8dfe keeps the receiver and two saved registers.
	const int32_t k = direct_at<culture::opinion>(c, 8, gaddr<void>(receiver), mine, theirs);
	return civ3::the_scenario(c).cultures().get() + 4 + u32(k) * 0x5c;
}

// The cultural advisor's words' parameters (culture_advisor_advice); each
// counts what it speaks of and names the one that rand picks (among the
// count's low 16 bits). Their `this` is the advisor, which they do not read.
namespace {
uint32_t pick(rc::Cpu& c, uint32_t count) {
	const uint32_t n = count & 0xffff;
	return n ? u32(static_cast<int32_t>(civ3::direct<civ3::crt::rand>(c)) % static_cast<int32_t>(n)) & 0xffff : 0;
}
void param_text(rc::Cpu& c, uint32_t index, uint32_t text) { civ3::direct<civ3::engine::text_param_string>(c, index,
	text, -1, -1); }
int32_t screen_player_id(const rc::Cpu& c) { return civ3::the_main_screen(c).screen_player().get(); }
// Players 1 to 32 as the original's loop walks them: past the last of the
// array its 32 is the bytes after it, read as a player's id and contact.
bool met_in_game(rc::Cpu& c, uint32_t p) {
	const int32_t me = screen_player_id(c);
	if (static_cast<int32_t>(p) == me) return false;
	const int32_t id = player(c, p).id();
	if (!(the_game(c).player_bits() & (1u << (id & 31)))) return false;
	return (player(c, u32(me)).contact()[p] & Player::has_contact) != 0;
}
// The buildings a city of the screen player's can build (city_can_build_improvement
// with 1) that `want` takes, by building and then city slot; `on` is
// called with each's index and the count so far. Whether `on` stopped.
template <class Want, class On>
bool each_buildable(rc::Cpu& c, Want want, On on) {
	const int32_t buildings = static_cast<int32_t>(static_cast<uint32_t>(civ3::the_scenario(c).building_count().get()));
	const IdList cities = the_city_list(c);
	for (int32_t b = 0; b < buildings; ++b)
		for (int32_t k = 0; k <= cities.last(); ++k) {
			const City city = find_city(cities, k);
			if (!city || city.owner() != screen_player_id(c)) continue;
			if (!direct<cities::can_build_improvement>(c, city, b, true)) continue;
			if (want(civ3::the_scenario(c).buildings()[u32(b)]) && on(b)) return true;
		}
	return false;
}
// A building's name, copied into the game's temporary text as the
// parameter (its strcat onto an emptied temp_str).
void building_param(rc::Cpu& c, int32_t b) {
	const biq::Building r = civ3::the_scenario(c).buildings()[u32(b)];
	const std::string_view name = r.name();
	Bytes(c, temp_str(c).addr).copy(name.data(), name.size());
	civ3::temp_str(c).bytes()[u32(name.size())] = 0;
	param_text(c, 0, civ3::temp_str(c).addr);
}
template <class Want>
bool building_advice(rc::Cpu& c, Want want) {
	uint32_t count = 0;
	each_buildable(c, want, [&](int32_t) {
		++count;
		return false;
	});
	if (!count) return false;
	uint32_t k = pick(c, count);
	each_buildable(c, want, [&](int32_t b) {
		if (!k) {
			building_param(c, b);
			return true;
		}
		--k;
		return false;
	});
	return true;
}
} // namespace

// CULTURALADVICEOPINION's civilization (0x004fb330): one in the game that
// the screen player has met, its formal name, how its culture compares with
// the player's (culture_compare_text) and its adjective. Whether there is
// one.
bool culture_advisor_opinion_advice(rc::Cpu& c, uint32_t) {
	uint32_t count = 0;
	for (uint32_t p = 1; p <= 32; ++p)
		if (met_in_game(c, p)) ++count;
	if (!count) return false;
	uint32_t k = pick(c, count);
	for (uint32_t p = 1; p <= 32; ++p) {
		if (!met_in_game(c, p)) continue;
		if (!k) {
			const Player them = player(c, p);
			param_text(c, 0, direct<players::civ_formal_name>(c, them).addr);
			const int32_t mine = player(c, u32(screen_player_id(c))).culture().total();
			param_text(c, 1, direct<culture_compare_text>(c, culture_text_formatter(c).addr, mine, them.culture().total()));
			param_text(c, 2, direct<players::civ_adjective>(c, them).addr);
			return true;
		}
		--k;
	}
	return true;
}

// CULTURALADVICEWONDER's wonder (0x004fb4a0): one a city of the screen
// player's can build. Whether there is one.
bool culture_advisor_wonder_advice(rc::Cpu& c, uint32_t) {
	return building_advice(c, [](biq::Building r) { return (r.characteristics() & biq::Building::wonder) != 0; });
}

// CULTURALADVICEIMPROVEMENT's improvement (0x004fb660): one a city of the
// screen player's can build that is neither a wonder nor a small wonder,
// has none of the flags' bit 0 and gives culture. Whether there is one.
bool culture_advisor_improvement_advice(rc::Cpu& c, uint32_t) {
	return building_advice(c, [](biq::Building r) {
		const uint32_t kinds = r.characteristics();
		return !(kinds & biq::Building::wonder) && !(kinds & biq::Building::small_wonder) && !(r.flags() & 1) &&
		       r.culture() > 0;
	});
}

int32_t culture_advisor_kind(rc::Cpu&, Form) { return 4; }

uint8_t culture_advisor_keeps_art(rc::Cpu& c, Form self) { return CultureAdvisor(c, self.addr).keeps_art(); }

// Its buttons, its regions' table and its two scroll bars.

Form culture_advisor_construct(rc::Cpu& c, Form self) {
	construct_advisor_base(c, self.addr);
	const CultureAdvisor advisor(c, self.addr);
	for (uint32_t i = 0; i < advisor.unused_buttons().count; ++i) construct_button(c, advisor.unused_buttons()[i].addr);
	construct_button(c, advisor.view_button().addr);
	construct_button(c, advisor.close_button().addr);
	construct_table(c, advisor.regions().addr);
	construct_scroll_bar(c, advisor.rows_bar().addr);
	construct_scroll_bar(c, advisor.buildings_bar().addr);
	set_form_vtables(self, CIV3_VTABLE(culture_advisor_vtable), CIV3_VTABLE(culture_advisor_part_vtable));
	return self;
}

// The members' destructors, the last first, the buttons' inlined.
void culture_advisor_destruct(rc::Cpu& c, Form self) {
	set_form_vtables(self, CIV3_VTABLE(culture_advisor_vtable), CIV3_VTABLE(culture_advisor_part_vtable));
	const CultureAdvisor advisor(c, self.addr);
	destruct_scroll_bar(c, advisor.buildings_bar().addr);
	destruct_scroll_bar(c, advisor.rows_bar().addr);
	destruct_table(c, advisor.regions().addr);
	destruct_button_inline(c, advisor.close_button().addr);
	destruct_button_inline(c, advisor.view_button().addr);
	for (size_t i = advisor.unused_buttons().count; i-- > 0;) destruct_button_inline(c, advisor.unused_buttons()[i].addr);
	destruct_advisor_base(c, self.addr);
}

uint32_t culture_advisor_delete(rc::Cpu& c, Form self, int32_t flags) {
	direct<culture_advisor_destruct>(c, self);
	if (flags & 1) direct<crt::operator_delete>(c, gaddr<void>(self.addr));
	return self.addr;
}

uint32_t culture_advisor_delete_from_surface(rc::Cpu& c, uint32_t surface, int32_t flags) {
	return direct<culture_advisor_delete>(c, Form::from_surface(Surface(c, surface)), flags);
}

} // namespace civ3::ui

CIV3_ADAPTER(date_before, civ3::ui::date_before);
CIV3_ADAPTER(culture_date_after, civ3::ui::culture_date_after);
CIV3_ADAPTER(culture_city_points, civ3::ui::culture_city_points);
CIV3_ADAPTER(culture_advisor_init, civ3::ui::culture_advisor_init);
CIV3_ADAPTER(culture_advisor_command, civ3::ui::culture_advisor_command);
CIV3_ADAPTER(culture_advisor_paint, civ3::ui::culture_advisor_paint);
CIV3_ADAPTER(culture_advisor_draw_titles, civ3::ui::culture_advisor_draw_titles);
CIV3_ADAPTER(culture_advisor_draw_cities, civ3::ui::culture_advisor_draw_cities);
CIV3_ADAPTER(culture_advisor_draw_row, civ3::ui::culture_advisor_draw_row);
CIV3_ADAPTER(culture_advisor_draw_total, civ3::ui::culture_advisor_draw_total);
CIV3_ADAPTER(culture_advisor_draw_buildings, civ3::ui::culture_advisor_draw_buildings);
CIV3_ADAPTER(culture_advisor_draw_map, civ3::ui::culture_advisor_draw_map);
CIV3_ADAPTER(culture_advisor_left_up, civ3::ui::culture_advisor_left_up);
CIV3_ADAPTER(culture_advisor_scrolled, civ3::ui::culture_advisor_scrolled);
CIV3_ADAPTER(culture_advisor_select_city, civ3::ui::culture_advisor_select_city);
CIV3_ADAPTER(culture_advisor_right_up, civ3::ui::culture_advisor_right_up);
CIV3_ADAPTER(culture_advisor_release, civ3::ui::culture_advisor_release);
CIV3_ADAPTER(culture_advisor_mouse_move, civ3::ui::culture_advisor_mouse_move);
CIV3_ADAPTER(culture_advisor_wheel, civ3::ui::culture_advisor_wheel);
CIV3_ADAPTER(culture_advisor_double_click, civ3::ui::culture_advisor_double_click);
CIV3_ADAPTER(culture_advisor_list_cities, civ3::ui::culture_advisor_list_cities);
CIV3_ADAPTER(culture_advisor_header_click, civ3::ui::culture_advisor_header_click);
CIV3_ADAPTER(culture_advisor_sort, civ3::ui::culture_advisor_sort);
CIV3_ADAPTER(culture_compare_text, civ3::ui::culture_compare_text);
CIV3_ADAPTER(culture_advisor_opinion_advice, civ3::ui::culture_advisor_opinion_advice);
CIV3_ADAPTER(culture_advisor_wonder_advice, civ3::ui::culture_advisor_wonder_advice);
CIV3_ADAPTER(culture_advisor_improvement_advice, civ3::ui::culture_advisor_improvement_advice);
CIV3_ADAPTER(culture_advisor_kind, civ3::ui::culture_advisor_kind);
CIV3_ADAPTER(culture_advisor_keeps_art, civ3::ui::culture_advisor_keeps_art);
CIV3_ADAPTER(culture_advisor_construct, civ3::ui::culture_advisor_construct);
CIV3_ADAPTER(culture_advisor_destruct, civ3::ui::culture_advisor_destruct);
CIV3_ADAPTER(culture_advisor_delete, civ3::ui::culture_advisor_delete);
CIV3_ADAPTER(culture_advisor_delete_from_surface, civ3::ui::culture_advisor_delete_from_surface);
