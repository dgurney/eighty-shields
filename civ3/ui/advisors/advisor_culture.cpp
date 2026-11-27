// The cultural advisor's screen (civ3/include/civ3/ui/advisor_culture.h).

#include "civ3/ui/front_end.h"
#include "civ3/engine/window_graphics.h"
#include "civ3/engine/window.h"
#include "civ3/engine/startup.h"
#include "civ3/guest/bytes.h"
#include "civ3/engine/text.h"
#include "civ3/engine/files.h"
#include "civ3/engine/snippets.h"
#include "civ3/engine/sprites.h"
#include "civ3/engine/drawing.h"
#include "civ3/game/audio.h"
#include "civ3/ui/scroll_bar.h"
#include "civ3/game/dates.h"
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


int32_t slot(Form self, int32_t k) { return self.as<CultureAdvisor>().city_ids()[k].get(); }
Surface surface_of(Form self) { return self.surface(); }
void refresh(Form self) { self.window().refresh(); }

Culture screen_culture() { return player(the_main_screen().screen_player().get()).culture(); }

bool in_box(int32_t x, int32_t y, int32_t left, int32_t right, int32_t top, int32_t bottom) {
	return x >= left && x < right && y >= top && y < bottom;
}

// The meter's panel and the buildings' column, both over the Civilopedia's page on culture.
bool over_culture_help(int32_t x, int32_t y) {
	return in_box(x, y, 0x1ed, 0x29d, 0x63, 0xa4) || in_box(x, y, 0x175, 0x1b1, 0xf3, 0x2d6);
}

// What the mouse is over: the region's id, -1 where it is over none.
int32_t region_id_at(Form self, int32_t x, int32_t y) {
	// The id, which the map fills through a pointer to it; the call goes below it.
	civ3::storage_t<uint32_t> id_storage{};
	const Local<uint32_t> id = civ3::local_view<uint32_t>(id_storage);
	const int32_t found = region_map_at(self.as<CultureAdvisor>().regions(), x, y, id.ptr(), gaddr<uint32_t>(nullptr));
	return found == -1 ? -1 : static_cast<int32_t>(id.get());
}

void set_city_cursor(Form self) {
	if ((the_game().preferences() & 0x80000) && !self.as<CultureAdvisor>().cursor_set()) {
		civ3::engine::window_set_cursor_image(self.as<civ3::Window>(), screen_cursor_sprites()[city_cursor_index].ptr(), cursor_hot_x()[city_cursor_index].get(), cursor_hot_y()[city_cursor_index].get());
		self.as<CultureAdvisor>().cursor_set() = 1;
	}
}

void sound_if_on(gaddr<const char> name) {
	if (civ3::engine::feedback_on()) civ3::engine::feedback_play(name);
}

// A column's header chosen: it sorts by it, or its order turns over if it already does.
void choose_column(Form self, int32_t column) {
	if (self.as<CultureAdvisor>().column().get() == column) {
		auto ascending = self.as<CultureAdvisor>().ascending();
		ascending[column] = ascending[column] == 0;
		return;
	}
	self.as<CultureAdvisor>().column() = column;
	civ3::game::play_sound_effect(0x1a);
}

} // namespace

bool culture_date_after(Date self, Date other) {
	// A part that is 0 stands for 1.
	const int32_t my_year = self.year(), their_year = other.year();
	const int32_t mine = my_year == 0 ? 1 : my_year;
	const int32_t theirs = their_year == 0 ? 1 : their_year;
	const uint32_t calendar = static_cast<uint32_t>(self.unit());
	if (calendar == Date::years) return mine > theirs;
	if (calendar > Date::weeks) return false;
	if (mine > theirs) return true;
	// In the same year the original accepts equality of the parts.
	return mine == theirs && (calendar == Date::months ? self.month() == other.month() : self.week() == other.week());
}

bool date_before(Date self, Date other) {
	const int32_t my_year = self.year(), their_year = other.year();
	const int32_t mine = my_year == 0 ? 1 : my_year;
	const int32_t theirs = their_year == 0 ? 1 : their_year;
	switch (self.unit()) {
	case Date::years: return mine < theirs;
	case Date::months:
		// The original adds one before comparing, including signed wrap.
		return mine < theirs || (mine == theirs && static_cast<int32_t>(static_cast<uint32_t>(self.month()) + 1) < static_cast<int32_t>(static_cast<uint32_t>(other.month()) + 1));
	case Date::weeks: return mine == theirs;
	default: return false;
	}
}

void culture_city_points(Culture self, City city, gaddr<int32_t> wonders, gaddr<int32_t> buildings, gaddr<int32_t> rest) {
	if (buildings) deref(buildings).set(0);
	if (wonders) deref(wonders).set(0);
	if (rest) deref(rest).set(0);
	const Scenario scenario = the_scenario();
	for (int32_t i = 0; i < scenario.building_count(); ++i) {
		if (!cities::has_improvement(city, i, false)) continue;
		const bool obsolete = cities::improvement_obsolete(city, i);
		const bool wonder = (scenario.buildings()[i].characteristics() & biq::Building::wonder) != 0;
		if (obsolete && !wonder) continue;
		const gaddr<int32_t> output = wonder ? wonders : buildings;
		if (output) {
			const int32_t points = culture::building_points(self, i, city);
			const auto total = deref(output);
			total.set(total.get() + points);
		}
	}
	if (rest) deref(rest).set(city.culture_income() - deref(wonders).get() - deref(buildings).get());
}

void culture_advisor_init(Form self) {
	const CultureAdvisor screen = self.as<CultureAdvisor>();
	screen.unknown_2840() = 0;
	screen.cursor_set() = 0;
	screen.keeps_art() = 0;
	const Advisor base = self.as<Advisor>();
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
		civ3::ui::region_map_add(screen.regions(), static_cast<int32_t>(k), 0, 0x72, static_cast<int32_t>(y), 0x22c, 0x2d, nullptr);
	}
	for (uint32_t k = 0, y = 0x136; k < building_rows; ++k, y += 0x37) {
		const UiRect box = screen.building_boxes()[k];
		box.left() = 0x2d4;
		box.top() = static_cast<int32_t>(y);
		box.right() = 0x3f1;
		box.bottom() = static_cast<int32_t>(y + 0x37);
		civ3::ui::region_map_add(screen.regions(), static_cast<int32_t>(rows + k), 0, 0x2d4, static_cast<int32_t>(y), 0x11d, 0x37, nullptr);
	}
	const DrawingFont f = font(0xc);
	const Button close = screen.close_button();
	screen.row_font() = f;
	screen.first_city() = 0;
	screen.selected_row() = -1;
	button_create(close, gaddr<const char>(nullptr), 0x17, 0x3b8, 0x2ce, 0x48, 0x30, self.ptr(), 0u);
	for (uint32_t k = 0; k < 3; ++k) close.images()[k] = advisor_close_sprites()[k];
	temp_clear();
	temp_append_at(civ3::engine::text_buffer_check_ptr(civ3::the_text_buffer(), text_labels()[labels::exit_word / sizeof(uint32_t)].get()));
	civ3::ui::button_set_tooltip(close, civ3::temp_str().ptr());
	close.as<Window>().close();
	// The map's frame (left, top, right, bottom, twice).
	static constexpr std::array<uint32_t, 8> frame = {0x5e, 0x140, 0x5e, 0x2c7, 0x3d5, 0x140, 0x3d5, 0x2c7};
	for (uint32_t k = 0; k < frame.size(); ++k) screen.map_frame()[k] = static_cast<int32_t>(frame[k]);
	screen.map() = advisor_map();
	civ3::ui::scroll_bar_defaults_small();
	civ3::ui::scroll_bar_create(screen.rows_bar(), 0x5e, 0x142, 0xa, 0x160, self.window().ptr(), 0, 0);
	civ3::ui::scroll_bar_create(screen.buildings_bar(), 0x3c5, 0x131, 0xa, 0x18d, self.window().ptr(), 1, 0);
	screen.rows_bar().as<Window>().close();
	screen.buildings_bar().as<Window>().close();
}

void culture_advisor_command(Form self, int32_t id) {
	if (id == 0x17) {
		self.window().parent()->window().invoke_button(0);
		return;
	}
	if (id != 0) return;
	const int32_t selected = self.as<CultureAdvisor>().selected_row().get();
	if (selected < 0 || civ3::the_scenario().game_setup().unknown_1a72().get()) return;
	const City city = city_at(slot(self, selected));
	self.window().close();
	civ3::game::play_sound_effect(7);
	aerial_view_open(the_aerial_view(), city.ptr());
	civ3::ui::window_open(civ3::the_advisors().form().window(), 0);
	civ3::ui::window_open(self.as<civ3::Window>(), 0);
}

void culture_advisor_paint(Form self) {
	const Surface surface = surface_of(self);
	culture_advisor_list_cities(self);
	// The aerial view's button, where there is a city and the scenario lets it.
	if (slot(self, 0) != -1 && !civ3::the_scenario().game_setup().unknown_1a72().get())
		self.as<CultureAdvisor>().view_button().as<Window>().open(0);
	else
		self.as<CultureAdvisor>().view_button().as<Window>().close();
	civ3::engine::opengl_init(the_line_renderer(), surface);
	const engine::WindowSurface own = civ3::cast<engine::WindowSurface>(surface.jgl_surface().get());
	civ3::engine::form_clear(self, own ? own.clear_colour() : 0xff);
	// The advisors' common background, but its leftmost part.
	const Surface back = advisor_background();
	const uint32_t height = back.jgl_surface().get() ? civ3::cast<civ3::engine::WindowSurface>(back.jgl_surface().get()).height() : 0;
	const uint32_t width = back.jgl_surface().get() ? civ3::cast<civ3::engine::WindowSurface>(back.jgl_surface().get()).width() : 0;
	civ3::engine::surface_copy_same_area(back, surface, 0x42, 0, width - 0x42, height);
	culture_advisor_sort(self);
	int32_t x = -1, y = -1;
	const int32_t selected = self.as<CultureAdvisor>().selected_row().get();
	if (selected >= 0) {
		if (const City city = city_at(slot(self, selected))) {
			x = city.x().get();
			y = city.y().get();
		}
	}
	culture_advisor_draw_map(self, true, x, y);
	// The selection kept among the rows shown, and its arrow.
	const int32_t top = self.as<CultureAdvisor>().first_city().get();
	int32_t row = self.as<CultureAdvisor>().selected_row().get() - top;
	if (row < 0) {
		row = 0;
		self.as<CultureAdvisor>().selected_row() = top;
	} else if (row >= static_cast<int32_t>(rows)) {
		row = rows - 1;
		self.as<CultureAdvisor>().selected_row() = top + row;
	}
	const UiRect box = self.as<CultureAdvisor>().row_boxes()[row];
	civ3::engine::sprite_draw(*self.as<CultureAdvisor>().arrow(), surface, static_cast<uint32_t>(box.right().get()), static_cast<uint32_t>(box.top().get()) + 0xd, civ3::Palette::none());
	culture_advisor_draw_titles(self);
	culture_advisor_draw_total(self);
	culture_advisor_draw_cities(self);
	culture_advisor_draw_buildings(self);
	civ3::ui::advisor_draw(self.as<civ3::Advisor>());
}

void culture_advisor_draw_titles(Form self) {
	const Surface surface = surface_of(self);
	const auto label = [&](uint32_t index, DrawingFont f, int32_t x, int32_t y) {
		temp_clear();
		temp_append_at(self.as<CultureAdvisor>().labels()[index].ptr());
		draw_temp_at(surface, f, x, y);
	};
	set_font(surface, font(0xe));
	style_black(surface);
	temp_clear();
	temp_append_at(self.as<CultureAdvisor>().labels()[20].ptr());
	draw_temp_at(surface, font(0xe), 0x7c, 0x107);
	temp_clear();
	const DrawingFont f = font(0xc);
	temp_append_at(self.as<CultureAdvisor>().labels()[0].ptr());
	draw_temp_at(surface, f, 0xed, 0x107);
	label(7, f, 0x12d, 0x107);
	style(surface, 0x800014d2);
	label(0, f, 0x180, 0x100);
	int32_t y = f.baseline_height().get() + 0x107;
	label(1, f, 0x180, y);
	y -= f.baseline_height().get();
	style(surface, 0x800041e0);
	label(3, f, 0x1cb, y);
	style(surface, 0x80007984);
	label(5, f, 0x239, y);
	temp_clear();
	set_font(surface, font(0x18));
	style_black(surface);
	// The title, its letters spread out, over the background's strip of it.
	temp_clear();
	temp_append_at(self.as<CultureAdvisor>().labels()[25].ptr());
	civ3::engine::text_spread(civ3::temp_str().ptr(), 0x104, 0x20, 2);
	const Surface back = advisor_background();
	const uint32_t width = back.jgl_surface().get() ? civ3::cast<civ3::engine::WindowSurface>(back.jgl_surface().get()).width() : 0;
	civ3::engine::surface_copy_same_area(back, surface, 0, 0x15, width, 0x1a);
	// Its rectangle, which the text's drawing gets a pointer to; the call goes below it.
	civ3::storage_t<UiRect> rect_storage{};
	const UiRect rect = civ3::local_view<UiRect>(rect_storage);
	rect.left() = 0xf7;
	rect.top() = 0x15;
	rect.right() = 0x309;
	rect.bottom() = 0x2f;
	civ3::engine::surface_draw_text_in_rect(surface, civ3::temp_str().ptr(), rect.as<civ3::Clip>(), static_cast<int32_t>(civ3::bytes_of(civ3::temp_str()).length()));
	// The date.
	temp_clear();
	temp_append_at(self.as<CultureAdvisor>().labels()[27].ptr());
	temp_append(" ");
	civ3::game::date_append_text();
	draw_temp_at(surface, font(0x10), 0x1ed, 0xc8);
	temp_clear();
}

void culture_advisor_draw_cities(Form self) {
	const Surface surface = surface_of(self);
	int32_t k = self.as<CultureAdvisor>().first_city().get();
	const bool scrolled = k > 0;
	for (uint32_t row = 0; slot(self, k) != -1 && row < rows; ++row, ++k) {
		const UiRect box = self.as<CultureAdvisor>().row_boxes()[row];
		style_black(surface);
		if (self.as<CultureAdvisor>().hovered_row().get() == static_cast<int32_t>(row)) style(surface, 0x80005960);
		if (self.as<CultureAdvisor>().selected_row().get() == k) style(surface, 0x800001d7);
		const DrawingFont f = font(0xe);
		const City city = city_at(slot(self, k));
		temp_clear();
		temp_append_at(city.name().ptr());
		fit_by_font(f, 0x64);
		const int32_t x = box.left().get() + 0xa, y = box.top().get();
		draw_temp_at(surface, f, x, y + 7);
		civ3::engine::sprite_draw(*self.as<CultureAdvisor>().meter(), surface, static_cast<uint32_t>(x), static_cast<uint32_t>(y + 0x19), civ3::Palette::none());
		// The bar: the player's culture in the city, against the next power of the border factor.
		const int32_t culture = city.culture()[city.owner().get()].get();
		const int32_t factor = the_scenario().rules().border_factor().get();
		uint32_t next = static_cast<uint32_t>(factor);
		if (factor > 1) {
			while (static_cast<int32_t>(next) <= culture) next *= static_cast<uint32_t>(factor);
		}
		const auto fraction = static_cast<float>(static_cast<double>(culture) / static_cast<double>(static_cast<int32_t>(next)));
		if (culture > 0) {
			const uint32_t rgb = 0x80006f0a;
			const auto width = static_cast<uint32_t>(civ3::ftol(static_cast<double>(fraction) * 69.0));
			civ3::engine::window_fill_rect(self, static_cast<uint32_t>(x), static_cast<uint32_t>(y + 0x1a), width, 0xb, rgb);
		}
		culture_advisor_draw_row(self, city, static_cast<int32_t>(row));
	}
	const ScrollBar bar = self.as<CultureAdvisor>().rows_bar();
	if (self.as<CultureAdvisor>().city_count().get() > k || scrolled) {
		scroll_bar_set_range(bar, 0, self.as<CultureAdvisor>().city_count().get() - static_cast<int32_t>(rows));
		const int32_t last = self.as<CultureAdvisor>().city_count().get() - static_cast<int32_t>(rows), top = self.as<CultureAdvisor>().first_city().get();
		self.as<CultureAdvisor>().previous_first_city() = last;
		scroll_bar_set_position(bar, top);
		if (!civ3::engine::window_shown(bar.as<civ3::Window>())) bar.as<Window>().open(0);
	} else {
		bar.as<Window>().close();
	}
}

void culture_advisor_draw_row(Form self, City city, int32_t row) {
	const Surface surface = surface_of(self);
	const int32_t y = row * 0x2d + 0x14b;
	const DrawingFont f = font(0xc);
	temp_clear();
	style_black(surface);
	temp_append_int(city.culture()[city.owner().get()].get());
	draw_temp_centered(surface, f, 0xf2, y, 0x1e);
	temp_clear();
	temp_append_int(city.culture_level().get());
	draw_temp_centered(surface, f, 0x147, y, 0xa);
	temp_clear();
	style(surface, 0x800014d2);
	temp_append_int(city.culture_income().get());
	draw_temp_centered(surface, f, 0x191, y, 0xa);
	temp_clear();
	style_black(surface);
	temp_append_at(self.as<CultureAdvisor>().labels()[2].ptr());
	draw_temp_centered(surface, f, 0x1be, y, 0xa);
	// What the city's wonders and other buildings earn, which the function fills through pointers to them; the
	// calls go below them.

	civ3::storage_t<int32_t> others_storage{};
	civ3::storage_t<int32_t> wonders_storage{};
	const auto wonders = civ3::local_view<int32_t>(wonders_storage), others = civ3::local_view<int32_t>(others_storage);
	civ3::storage_t<int32_t> rest_storage{};
	const auto rest = civ3::local_view<int32_t>(rest_storage);
	culture_city_points(screen_culture(), city, wonders.ptr(), others.ptr(), rest.ptr());
	const int32_t earned_by_others = others.get(), earned_by_wonders = wonders.get();
	temp_clear();
	style(surface, 0x800041e0);
	temp_append_int(earned_by_others);
	draw_temp_centered(surface, f, 0x1eb, y, 0xa);
	temp_clear();
	style_black(surface);
	temp_append_at(self.as<CultureAdvisor>().labels()[4].ptr());
	draw_temp_centered(surface, f, 0x21d, y, 0xa);
	temp_clear();
	style(surface, 0x80007984);
	temp_append_int(earned_by_wonders);
	draw_temp_centered(surface, f, 0x24f, y, 0xa);
	temp_clear();
}

void culture_advisor_draw_total(Form self) {
	const Surface surface = surface_of(self);
	const DrawingFont f = font(0xc);
	style(surface, 0x80000de5);
	temp_clear();
	temp_append_at(self.as<CultureAdvisor>().labels()[22].ptr());
	draw_temp_centered(surface, f, 0x1ed, 0x74, 0xb0);
	temp_clear();
	const DrawingFont total = font(0xe);
	temp_append_int(screen_culture().total());
	draw_temp_centered(surface, total, 0x1ed, 0x85, 0xb0);
	temp_clear();
}

void culture_advisor_draw_buildings(Form self) {
	const Surface surface = surface_of(self);
	self.as<CultureAdvisor>().building_count() = 0;
	const DrawingFont title = font(0x12);
	const int32_t selected = self.as<CultureAdvisor>().selected_row().get();
	if (selected < 0) return;
	const City city = city_at(slot(self, selected));
	if (!city) return;
	temp_clear();
	style_black(surface);
	set_font(surface, title);
	temp_append_at(city.name().ptr());
	fit_by_surface(surface, 0x69);
	// The rectangle of the city's name, which the text's drawing gets a pointer to; the call goes below it.
	civ3::storage_t<UiRect> rect_storage{};
	const UiRect rect = civ3::local_view<UiRect>(rect_storage);
	rect.left() = 0x320;
	rect.top() = 0xff;
	rect.right() = 0x389;
	rect.bottom() = 0x113;
	civ3::engine::surface_draw_text_in_rect(surface, civ3::temp_str().ptr(), rect.as<civ3::Clip>(), static_cast<int32_t>(civ3::bytes_of(civ3::temp_str()).length()));
	for (uint32_t k = 0; k < building_rows; ++k) self.as<CultureAdvisor>().shown_buildings()[k] = -1;
	const DrawingFont f = font(0xa);
	set_font(surface, f);
	const Array<Text<0x104>, 30> labels = self.as<CultureAdvisor>().labels();
	bool more = false;
	// A wonder (or great wonder) in one colour, others in another.
	const auto kind_colour = [&](uint32_t b) {
		const uint32_t flags = the_scenario().buildings()[b].characteristics();
		style(surface, !(flags & 4) && !(flags & 8) ? 0x800041e0 : 0x80007984);
	};
	for (int32_t i = 0; i < the_scenario().building_count().get(); ++i) {
		const auto b = static_cast<uint32_t>(i);
		if (!civ3::cities::has_improvement(city, static_cast<int32_t>(b), false)) continue;
		const bool obsolete = static_cast<uint8_t>(civ3::cities::improvement_obsolete(city, static_cast<int32_t>(b)));
		const biq::Building record = the_scenario().buildings()[b];
		if (obsolete && !(record.characteristics() & 4)) continue;
		if (record.culture() <= 0) continue;
		const int32_t row = self.as<CultureAdvisor>().building_count().get() - self.as<CultureAdvisor>().first_building().get();
		if (row < 0 || row >= static_cast<int32_t>(building_rows)) {
			more = true;
		} else {
			self.as<CultureAdvisor>().shown_buildings()[row] = i;
			const UiRect box = self.as<CultureAdvisor>().building_boxes()[row];
			const int32_t left = box.left().get() + 0xa, top = box.top().get();
			const Sprite icon = city_form_building_icon(the_city_form(), i, false);
			engine::sprite_draw(icon, surface, static_cast<uint32_t>(left), static_cast<uint32_t>(top), Palette::none());
			kind_colour(b);
			int32_t x = left + 0x37, y = top + 5;
			temp_clear();
			temp_append_at(the_scenario().buildings()[b].name().ptr());
			temp_append(" ");
			temp_append_at(labels[11].ptr());
			temp_append(" ");
			temp_append_at(city.name().ptr());
			fit_by_font(f, 0x8f);
			draw_temp_at(surface, f, x, y);
			temp_clear();
			y += 0xf;
			style_black(surface);
			temp_append_at(labels[12].ptr());
			temp_append(" ");
			const BuildingEntry entry = city.buildings().entries()[b];
			// Its year, BC where it is below 0.
			const int32_t year = entry.year().get();
			temp_append_int(year < 0 ? static_cast<int32_t>(0 - static_cast<uint32_t>(year)) : year);
			temp_append(" ");
			temp_append_at(civ3::engine::text_buffer_check_ptr(civ3::the_text_buffer(), text_labels()[(year < 0 ? 0x4a8 : 0x4ac) / sizeof(uint32_t)].get()));
			draw_temp_at(surface, f, x, y);
			temp_clear();
			y += 0xf;
			temp_append_at(labels[26].ptr());
			draw_temp_at(surface, f, x, y);
			x += static_cast<int32_t>(civ3::engine::font_text_width(f, civ3::temp_str().ptr()));
			temp_clear();
			temp_append(" ");
			kind_colour(b);
			temp_append_int(city.buildings().entries()[b].culture().get());
			draw_temp_at(surface, f, x, y);
			style_black(surface);
		}
		self.as<CultureAdvisor>().building_count() = self.as<CultureAdvisor>().building_count().get() + 1;
	}
	const ScrollBar bar = self.as<CultureAdvisor>().buildings_bar();
	if (more) {
		scroll_bar_set_range(bar, 0, self.as<CultureAdvisor>().building_count().get() - static_cast<int32_t>(building_rows));
		const int32_t last = self.as<CultureAdvisor>().building_count().get() - static_cast<int32_t>(building_rows), top = self.as<CultureAdvisor>().first_building().get();
		self.as<CultureAdvisor>().previous_first_building() = last;
		scroll_bar_set_position(bar, top);
		if (!civ3::engine::window_shown(bar.as<civ3::Window>())) bar.as<Window>().open(0);
	} else {
		bar.as<Window>().close();
	}
}

void culture_advisor_draw_map(Form self, bool redraw, int32_t x, int32_t y) {
	const Surface surface = surface_of(self);
	const MapView view(self.as<CultureAdvisor>().map().get());
	int32_t left = 0x50, top = 0x5a;
	// The map centred in its box along its shorter side.
	const int32_t fit = view.aspect().get();
	if (fit > 1) top += (view.box_height().get() - view.height().get()) / 2;
	else if (fit < 1) left += (view.box_width().get() - view.width().get()) / 2;
	const int32_t width = view.width().get(), height = view.height().get();
	const engine::WindowSurface own = civ3::cast<engine::WindowSurface>(surface.jgl_surface().get());
	engine::window_fill_rect(self, static_cast<uint32_t>(left), static_cast<uint32_t>(top), static_cast<uint32_t>(width), static_cast<uint32_t>(height), own ? own.clear_colour() : 0xff);
	engine::surface_copy_area(view.drawn(), surface, 0, 0, static_cast<uint32_t>(left), static_cast<uint32_t>(top), static_cast<uint32_t>(view.width().get()), static_cast<uint32_t>(view.height().get()));
	if (x >= 0 || y >= 0) {
		// The city's place in the map's pixels, which the function fills through pointers; the call goes below them.

		civ3::storage_t<int32_t> py_storage{};
		civ3::storage_t<int32_t> px_storage{};
		const auto px = civ3::local_view<int32_t>(px_storage), py = civ3::local_view<int32_t>(py_storage);
		civ3::map::minimap_place(x, y, px.ptr(), py.ptr(), view.width().get(), view.height().get());
		const int32_t at_x = px.get(), at_y = py.get();
		civ3::engine::opengl_set_opacity(the_line_renderer(), 0xc0);
		civ3::engine::opengl_set_line_width(the_line_renderer(), 1);
		civ3::engine::opengl_set_color(the_line_renderer(), 0x800003ff);
		const int32_t line_y = at_y + top;
		civ3::engine::opengl_draw_line(the_line_renderer(), left, line_y, view.width().get() + left, line_y);
		const int32_t line_x = left + at_x;
		civ3::engine::opengl_draw_line(the_line_renderer(), line_x, top, line_x, view.height().get() + top);
	}
	if (redraw) {
		// The rectangle drawn, which the redraw gets a pointer to; the call goes below it.
		civ3::storage_t<UiRect> rect_storage{};
		const UiRect rect = civ3::local_view<UiRect>(rect_storage);
		rect.left() = static_cast<uint32_t>(left);
		rect.top() = static_cast<uint32_t>(top);
		rect.right() = static_cast<uint32_t>(left + width);
		rect.bottom() = static_cast<uint32_t>(top + height);
		civ3::engine::window_redraw_rect(self, rect, 0);
	}
}

void culture_advisor_left_up(Form self, int32_t x, int32_t y) {
	civ3::ui::advisor_click(self.as<civ3::Advisor>(), x, y);
	const bool shift = (platform::input::asynchronous_key_state(0x10) >> 8 & 0xff) != 0;
	culture_advisor_header_click(self, x, y, shift);
	const int32_t id = region_id_at(self, x, y);
	if (id != -1 && id < static_cast<int32_t>(rows)) {
		const int32_t k = self.as<CultureAdvisor>().first_city().get() + id;
		if (city_at(slot(self, k))) {
			self.as<CultureAdvisor>().selected_row() = k;
			self.as<CultureAdvisor>().first_building() = 0;
		}
	}
	refresh(self);
}

void culture_advisor_scrolled(Form self, int32_t which, int32_t position) {
	const CultureAdvisor advisor = self.as<CultureAdvisor>();
	(which == 0 ? advisor.first_city() : advisor.first_building()) = position;
	refresh(self);
}

void culture_advisor_select_city(Form self, City city) {
	const int32_t count = self.as<CultureAdvisor>().city_count().get();
	for (int32_t k = 0; k < count; ++k)
		if (slot(self, k) == city.id().get()) self.as<CultureAdvisor>().selected_row() = k;
}

void culture_advisor_right_up(Form self, int32_t x, int32_t y) {
	if (over_culture_help(x, y)) {
		civ3::ui::civilopedia_open(civ3::the_civilopedia(), ::civ3::source_literals::str_gcon_culture.ptr(), 1);
		return;
	}
	const int32_t id = region_id_at(self, x, y);
	if (id == -1) return;
	if (id < static_cast<int32_t>(rows)) {
		// A city: to the domestic advisor, if the one shown closes.
		const AdvisorsForm advisors = the_advisors();
		if (slot(self, id) == -1 || !advisors.current()) return;
		if (!advisors_can_close(advisors)) return;
		advisors.current() = 0;
		if (!civ3::engine::window_shown(advisors.as<civ3::Window>())) return;
		advisors.as<Window>().refresh();
		advisors_refresh(advisors);
		return;
	}
	const uint32_t n = static_cast<uint32_t>(id) - rows;
	if (static_cast<int32_t>(n) >= static_cast<int32_t>(building_rows)) return;
	const int32_t building = self.as<CultureAdvisor>().shown_buildings()[n].get();
	if (building == -1) return;
	const uint32_t kind = civ3::biq::building::civilopedia_kind(static_cast<uint32_t>(building));
	const uint32_t link = static_cast<uint32_t>(civ3::ui::civilopedia_link(civ3::the_civilopedia(), building, static_cast<int32_t>(kind)));
	civ3::ui::civilopedia_show_entry(civ3::the_civilopedia(), static_cast<int32_t>(link), 1);
}

bool culture_advisor_release(Form self) {
	const CultureAdvisor advisor = self.as<CultureAdvisor>();
	if (!advisor.keeps_art()) {
		const auto release = [&](Ptr<Sprite> owned, uint32_t count) {
			const Sprite art = *owned;
			if (!art) return;
			art.delete_vector(count);
			owned = nullptr;
		};
		release(advisor.view_icons(), 3);
		release(advisor.meter(), 1);
		release(advisor.arrow(), 1);
	}
	return true;
}

void culture_advisor_mouse_move(Form self, int32_t x, int32_t y) {
	const CultureAdvisor advisor = self.as<CultureAdvisor>();
	const int32_t before = advisor.advisor().mouse_away();
	bool over_row = false;
	civ3::ui::advisor_mouse_move(self.as<civ3::Advisor>(), x, y);
	int32_t hovered;
	if (over_culture_help(x, y)) {
		set_city_cursor(self);
		if (before != 8) sound_if_on(::civ3::source_literals::str_mouseoverright.ptr());
		hovered = 8;
	} else {
		const int32_t id = region_id_at(self, x, y);
		hovered = id != -1 ? id : (advisor.advisor().mouse_away().get() ? -1 : 0);
		if (id != -1 && hovered >= static_cast<int32_t>(rows) && advisor.shown_buildings()[static_cast<uint32_t>(hovered) - rows].get() != -1) {
			set_city_cursor(self);
			if (hovered != advisor.advisor().mouse_away().get()) sound_if_on(::civ3::source_literals::str_mouseoverright.ptr());
		} else if (self.as<CultureAdvisor>().cursor_set()) {
			civ3::engine::window_set_cursor(self.as<civ3::Window>(), 0x7f00);
			advisor.cursor_set() = 0;
		}
	}
	advisor.advisor().mouse_away() = hovered;
	for (uint32_t row = 0; row < rows; ++row) {
		const UiRect box = self.as<CultureAdvisor>().row_boxes()[row];
		if (x < box.left().get() || x > box.right().get() || y > box.bottom().get() || y < box.top().get()) continue;
		const uint32_t sounded = self.as<CultureAdvisor>().sounded_row().get();
		self.as<CultureAdvisor>().hovered_row() = row;
		over_row = true;
		if (row == sounded) continue;
		self.as<CultureAdvisor>().sounded_row() = row;
		if (slot(self, static_cast<int32_t>(row)) != -1) {
			sound_if_on(::civ3::source_literals::str_mouseoverleftright.ptr());
			civ3::game::play_sound_effect(0xf);
		}
		refresh(self);
	}
	if (!over_row) {
		const int32_t sounded = self.as<CultureAdvisor>().sounded_row().get();
		self.as<CultureAdvisor>().hovered_row() = -1;
		if (sounded != -1) {
			self.as<CultureAdvisor>().sounded_row() = -1;
			refresh(self);
		}
	}
}

void culture_advisor_wheel(Form self, int32_t delta, int32_t x, int32_t) {
	engine::tooltip_hide();
	const bool over_rows = x < 0x2d2;
	const CultureAdvisor advisor = self.as<CultureAdvisor>();
	Field<int32_t> first = over_rows ? advisor.first_city() : advisor.first_building();
	const int32_t top = first;
	if (delta > 0) {
		if (top > 0) {
			first = top - 1;
			refresh(self);
		}
	} else if (top < (over_rows ? advisor.previous_first_city() : advisor.previous_first_building())) {
		first = top + 1;
		refresh(self);
	}
}

void culture_advisor_double_click(Form self, int32_t x, int32_t y) {
	const int32_t id = region_id_at(self, x, y);
	if (id == -1 || id >= static_cast<int32_t>(rows)) return;
	if (!city_at(slot(self, self.as<CultureAdvisor>().first_city().get() + id))) return;
	self.window().close();
	const City city = city_at(slot(self, self.as<CultureAdvisor>().first_city().get() + id));
	civ3::cities::zoom_to(city, 0x74);
}

void culture_advisor_list_cities(Form self) {
	self.as<CultureAdvisor>().city_count() = 0;
	for (uint32_t k = 0; k < 0x200; ++k) self.as<CultureAdvisor>().city_ids()[k] = -1;
	for (int32_t id = 0; id <= the_city_list().last().get(); ++id) {
		const City city = city_at(id);
		if (!city || city.owner().get() != static_cast<uint32_t>(civ3::the_main_screen().screen_player().get())) continue;
		const int32_t count = self.as<CultureAdvisor>().city_count().get();
		self.as<CultureAdvisor>().city_ids()[count] = id;
		self.as<CultureAdvisor>().city_count() = count + 1;
	}
	const int32_t count = self.as<CultureAdvisor>().city_count().get();
	if (self.as<CultureAdvisor>().first_city().get() != 0) {
		if (count < static_cast<int32_t>(rows)) self.as<CultureAdvisor>().first_city() = 0;
		if (self.as<CultureAdvisor>().first_city().get() + static_cast<int32_t>(rows) > count) self.as<CultureAdvisor>().first_city() = count - static_cast<int32_t>(rows);
	}
	if (self.as<CultureAdvisor>().selected_row().get() < 0 && self.as<CultureAdvisor>().city_count().get() > 0) self.as<CultureAdvisor>().selected_row() = 0;
}

void culture_advisor_header_click(Form self, int32_t x, int32_t y, bool shift) {
	if (y <= 0xf6 || y >= 0x120) return;
	// The first header holds two columns: Shift chooses the first.
	if (x >= 0x6e && x < 0xd5) return choose_column(self, shift ? 0 : 1);
	if (x >= 0xdc && x < 0x122) return choose_column(self, 2);
	if (x >= 0x122 && x < 0x169) return choose_column(self, 3);
	if (x >= 0x177 && x < 0x1b0) return choose_column(self, 4);
	if (x >= 0x1be && x < 0x22c) return choose_column(self, 5);
	if (x >= 0x22c && x < 0x28c) return choose_column(self, 6);
}

void culture_advisor_sort(Form self) {
	if (self.as<CultureAdvisor>().city_count().get() < 2) return;
	const int32_t sorted = self.as<CultureAdvisor>().column().get();
	self.as<CultureAdvisor>().sorted_column() = sorted;
	self.as<CultureAdvisor>().sorted_ascending()[sorted] = self.as<CultureAdvisor>().ascending()[sorted].get();
	// The earned culture's parts, which the function fills through pointers to them; the calls go below them.

	civ3::storage_t<int32_t> others_storage{};
	civ3::storage_t<int32_t> wonders_storage{};
	const auto wonders = civ3::local_view<int32_t>(wonders_storage), others = civ3::local_view<int32_t>(others_storage);
	std::array<int16_t, 0x200> order{};
	// Selection by the column; `chosen` stays the last where no city's value reaches the bound, and starts at the
	// first row where none does at all (docs/re/departures.md, "The advisors' sorts past their bounds").
	int32_t chosen = 0;
	for (int32_t out = 0; out < self.as<CultureAdvisor>().city_count().get(); ++out) {
		const CultureAdvisor advisor = self.as<CultureAdvisor>();
		const auto dir = [&] { return advisor.ascending()[advisor.column().get()].get(); };
		int32_t best = dir() == 1 ? -99999999 : 99999999;
		int32_t best_id = -1;
		for (int32_t k = 0; k < self.as<CultureAdvisor>().city_count().get(); ++k) {
			const int32_t id = slot(self, k);
			if (id == -1) continue;
			const City city = city_at(id);
			if (!city) continue;
			const int32_t column = self.as<CultureAdvisor>().column().get();
			const bool ascending = dir() == 1;
			const auto take = [&] {
				best_id = city.id().get();
				chosen = k;
			};
			if (column == 0 || column == 1) {
				if (best_id == -1) {
					take();
				} else if (column == 0) {
					const Date a = city.founded(), b = city_at(best_id).founded();
					const bool after = ascending ? date_before(a, b) : culture_date_after(a, b);
					if (!after) take();
				} else {
					const int32_t compared = crt::compare_ignoring_case(city.name().ptr(), city_at(best_id).name().ptr());
					if (ascending ? compared >= 0 : compared <= 0) take();
				}
				continue;
			}
			int32_t value;
			if (column == 2) value = city.culture()[city.owner().get()].get();
			else if (column == 3) value = city.culture_level().get();
			else if (column == 4) value = city.culture_income().get();
			else if (column == 5 || column == 6) {
				culture_city_points(screen_culture(), city, wonders.ptr(), others.ptr(), gaddr<int32_t>(nullptr));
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
		self.as<CultureAdvisor>().city_ids()[chosen] = -1;
	}
	for (int32_t k = 0; k < self.as<CultureAdvisor>().city_count().get(); ++k) self.as<CultureAdvisor>().city_ids()[k] = order[static_cast<size_t>(k)];
}

// The text of how a culture compares with another's (0x004f8dc0): the
// CULT record culture::opinion picks, and advice_value 0 where the first is
// over four thirds of the second (0x004f8dd4), else 2 where it is over three
// quarters of it (0x004f8dee), else left. Its `this` is unread.
gaddr<char> culture_compare_text(gaddr<void> receiver, int32_t mine, int32_t theirs) {
	Field<int32_t> value = civ3::the_advisors().mood();
	// The products wrap, as the original's lea and shl do.
	if (theirs * 4 < mine * 3) value = 0;
	else if (mine * 4 - theirs * 3 != 0 && theirs * 3 <= mine * 4) value = 2;
	// The call at 0x004f8dfe keeps the receiver and two saved registers.
	const int32_t k = culture::opinion(receiver, mine, theirs);
	return civ3::the_scenario().cultures()[k].name().ptr();
}

// The cultural advisor's words' parameters (culture_advisor_advice); each
// counts what it speaks of and names the one that rand picks (among the
// count's low 16 bits). Their `this` is the advisor, which they do not read.
namespace {
uint32_t pick(uint32_t count) {
	const uint32_t n = count & 0xffff;
	return n ? static_cast<uint32_t>(static_cast<int32_t>(civ3::crt::rand()) % static_cast<int32_t>(n)) & 0xffff : 0;
}
void param_text(uint32_t index, gaddr<char> text) { civ3::engine::text_param_string(index, text, -1, -1); }
int32_t screen_player_id() { return civ3::the_main_screen().screen_player().get(); }
// Players 1 to 32 as the original's loop walks them: past the last of the
// array its 32 is the bytes after it, read as a player's id and contact.
bool met_in_game(uint32_t p) {
	const int32_t me = screen_player_id();
	if (static_cast<int32_t>(p) == me) return false;
	const int32_t id = player(p).id();
	if (!(the_game().player_bits() & (1u << (id & 31)))) return false;
	return (player(me).contact()[p] & Player::has_contact) != 0;
}
// The buildings a city of the screen player's can build (city_can_build_improvement
// with 1) that `want` takes, by building and then city slot; `on` is
// called with each's index and the count so far. Whether `on` stopped.
template <class Want, class On>
bool each_buildable(Want want, On on) {
	const int32_t buildings = static_cast<int32_t>(static_cast<uint32_t>(civ3::the_scenario().building_count().get()));
	const IdList cities = the_city_list();
	for (int32_t b = 0; b < buildings; ++b)
		for (int32_t k = 0; k <= cities.last(); ++k) {
			const City city = find_city(cities, k);
			if (!city || city.owner() != screen_player_id()) continue;
			if (!cities::can_build_improvement(city, b, true)) continue;
			if (want(civ3::the_scenario().buildings()[b]) && on(b)) return true;
		}
	return false;
}
// A building's name, copied into the game's temporary text as the
// parameter (its strcat onto an emptied temp_str).
void building_param(int32_t b) {
	const biq::Building r = civ3::the_scenario().buildings()[b];
	const std::string_view name = r.name();
	civ3::bytes_of(temp_str()).copy(name.data(), name.size());
	civ3::temp_str().bytes()[name.size()] = 0;
	param_text(0, civ3::temp_str().ptr());
}
template <class Want>
bool building_advice(Want want) {
	uint32_t count = 0;
	each_buildable(want, [&](int32_t) {
		++count;
		return false;
	});
	if (!count) return false;
	uint32_t k = pick(count);
	each_buildable(want, [&](int32_t b) {
		if (!k) {
			building_param(b);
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
bool culture_advisor_opinion_advice(CultureAdvisor) {
	uint32_t count = 0;
	for (uint32_t p = 1; p <= 32; ++p)
		if (met_in_game(p)) ++count;
	if (!count) return false;
	uint32_t k = pick(count);
	for (uint32_t p = 1; p <= 32; ++p) {
		if (!met_in_game(p)) continue;
		if (!k) {
			const Player them = player(p);
			param_text(0, players::civ_formal_name(them));
			const int32_t mine = player(screen_player_id()).culture().total();
			param_text(1, culture_compare_text(culture_text_formatter().ptr(), mine, them.culture().total()));
			param_text(2, players::civ_adjective(them));
			return true;
		}
		--k;
	}
	return true;
}

// CULTURALADVICEWONDER's wonder (0x004fb4a0): one a city of the screen
// player's can build. Whether there is one.
bool culture_advisor_wonder_advice(CultureAdvisor) {
	return building_advice([](biq::Building r) { return (r.characteristics() & biq::Building::wonder) != 0; });
}

// CULTURALADVICEIMPROVEMENT's improvement (0x004fb660): one a city of the
// screen player's can build that is neither a wonder nor a small wonder,
// has none of the flags' bit 0 and gives culture. Whether there is one.
bool culture_advisor_improvement_advice(CultureAdvisor) {
	return building_advice([](biq::Building r) {
		const uint32_t kinds = r.characteristics();
		return !(kinds & biq::Building::wonder) && !(kinds & biq::Building::small_wonder) && !(r.flags() & 1) &&
		       r.culture() > 0;
	});
}

int32_t culture_advisor_kind(Form) { return 4; }

uint8_t culture_advisor_keeps_art(Form self) { return self.as<CultureAdvisor>().keeps_art(); }

// Its buttons, its regions' table and its two scroll bars.

Form culture_advisor_construct(Form self) {
	construct_advisor_base(self.as<Advisor>());
	const CultureAdvisor advisor = self.as<CultureAdvisor>();
	for (uint32_t i = 0; i < advisor.unused_buttons().count; ++i) construct_button(advisor.unused_buttons()[i]);
	construct_button(advisor.view_button());
	construct_button(advisor.close_button());
	construct_table(advisor.regions());
	construct_scroll_bar(advisor.rows_bar());
	construct_scroll_bar(advisor.buildings_bar());
	set_form_vtables(self, CIV3_VTABLE(culture_advisor_vtable), CIV3_VTABLE(culture_advisor_part_vtable));
	return self;
}

// The members' destructors, the last first, the buttons' inlined.
void culture_advisor_destruct(Form self) {
	set_form_vtables(self, CIV3_VTABLE(culture_advisor_vtable), CIV3_VTABLE(culture_advisor_part_vtable));
	const CultureAdvisor advisor = self.as<CultureAdvisor>();
	destruct_scroll_bar(advisor.buildings_bar().form());
	destruct_scroll_bar(advisor.rows_bar().form());
	destruct_table(advisor.regions());
	button_destruct(advisor.close_button());
	button_destruct(advisor.view_button());
	for (size_t i = advisor.unused_buttons().count; i-- > 0;) button_destruct(advisor.unused_buttons()[i]);
	destruct_advisor_base(self.as<Advisor>());
}

Form culture_advisor_delete(Form self, int32_t flags) {
	culture_advisor_destruct(self);
	if (flags & 1) crt::operator_delete(self.ptr());
	return self;
}

Form culture_advisor_delete_from_surface(Surface surface, int32_t flags) {
	return culture_advisor_delete(Form::from_surface(surface), flags);
}

} // namespace civ3::ui

