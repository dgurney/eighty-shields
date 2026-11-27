// The military advisor's panels (civ3/include/civ3/ui/advisor_military.h).

#include "civ3/engine/window_graphics.h"
#include "civ3/engine/window.h"
#include "civ3/engine/files.h"
#include "civ3/engine/drawing.h"
#include "civ3/engine/text.h"
#include "civ3/engine/sprites.h"
#include "civ3/game/clamp.h"
#include "civ3/ui/controls.h"
#include "civ3/game/scenario.h"
#include "civ3/game/map.h"
#include "civ3/game/unit.h"
#include "civ3/ui/scroll_bar.h"
#include "civ3/source_literals.h"
#include "civ3/ui/source_literals.h"
#include "civ3/game/city.h"
#include "civ3/game/game.h"
#include "civ3/game/id_list.h"
#include "civ3/game/player.h"
#include "civ3/guest/override.h"
#include "civ3/ui/city_draw.h"
#include "civ3/ui/advisor_military.h"
#include "civ3/ui/advisor_military_text.h"

#include <cstring>

namespace civ3::ui {

using namespace military;

namespace {

CIV3_GLOBAL(military_background, advisor_background, Surface);
CIV3_GLOBAL(military_lines, opengl_renderer, LineRenderer);


// A government's name.
gaddr<char> government_name(int32_t p) {
	return civ3::the_scenario().governments()[player(p).government().get()].name().ptr();
}

// "<label> <civilization> - <government>" of a player.
void text_of_player(MilitaryAdvisor self, int32_t p) {
	text_add(self.labels()[0].ptr());
	text_add(::civ3::source_literals::str_space.ptr());
	text_add(civ3::players::civ_formal_name(player(p)));
	text_add(::civ3::source_literals::str_space.ptr());
	text_add(::civ3::source_literals::str_hyphen.ptr());
	text_add(::civ3::source_literals::str_space.ptr());
	text_add(government_name(p));
}

} // namespace

void military_advisor_draw_maintenance(MilitaryAdvisor self) {
	const Surface surface = self.form().surface();
	const DrawingFont font = get_font(0xe);
	const auto at = [&](uint32_t x, uint32_t y) { draw_text_at(surface, font, x, y); };
	const auto centered = [&](uint32_t x, uint32_t y, uint32_t w) {
		civ3::engine::surface_draw_text_centered_in(surface, font, civ3::temp_str().ptr(), x, y, w, static_cast<int32_t>(text_length(civ3::temp_str().ptr())));
	};
	const auto you = [&] { return player(civ3::ui::screen_player().get()); };
	style_gold(surface);
	text_clear();
	text_add(self.labels()[21].ptr());
	at(0x1ab, 0x60);
	text_clear();
	const int32_t units = you().unit_count();
	text_add_number(units - civ3::players::maintenance_free_units(you()));
	centered(0x1ab, 0x73, 0x44);
	text_clear();
	text_add(self.labels()[22].ptr());
	style_green(surface);
	at(0x1a0, 0x92);
	text_clear();
	text_add_number(civ3::players::free_unit_count(you(), you().government()));
	centered(0x191, 0xa6, 0x78);
	text_clear();
	style_red(surface);
	text_add(self.labels()[23].ptr());
	at(0x190, 0xc4);
	text_clear();
	text_add_number(civ3::players::units_maintenance(you(), you().government()));
	text_add(::civ3::source_literals::str_space.ptr());
	text_add(self.labels()[14].ptr());
	centered(0x18c, 0xd7, 0x82);
	text_clear();
}

void military_advisor_draw_tabs(MilitaryAdvisor self) {
	const Surface surface = self.form().surface();
	const DrawingFont font = get_font(0xc);
	const MilitaryAdvisor screen = self;
	const auto by_city = [&] { return self.our_cities().get() != 0; };
	const auto theirs_by_city = [&] { return self.shown_cities().get() != 0; };
	const auto at = [&](uint32_t x, uint32_t y) { draw_text_at(surface, font, x, y); };
	const auto in_rect = [&](uint32_t tab) { draw_text_rect(surface, font, screen.tabs()[tab]); };
	// A tab's colour: the one chosen, the one the pointer is on, or black.
	const auto tab = [&](bool chosen, int32_t which) {
		if (chosen)
			style_chosen(surface);
		else if (screen.pointed_tab().get() == which)
			style_lit(surface);
		else
			style_black(surface);
	};
	text_clear();
	style_black(surface);
	text_add(self.labels()[5].ptr());
	at(static_cast<uint32_t>(screen.tabs()[0].left().get()) - 0x32, static_cast<uint32_t>(screen.tabs()[0].top().get()) + 2);
	at(static_cast<uint32_t>(screen.tabs()[2].left().get()) - 0x32, static_cast<uint32_t>(screen.tabs()[2].top().get()) + 2);
	text_clear();
	tab(by_city(), 0);
	text_add(self.labels()[6].ptr());
	in_rect(0);
	tab(theirs_by_city(), 2);
	in_rect(2);
	text_clear();
	style_black(surface);
	text_add(self.labels()[8].ptr());
	at(static_cast<uint32_t>(screen.tabs()[2].right().get()) + 2, static_cast<uint32_t>(screen.tabs()[2].top().get()) + 2);
	at(static_cast<uint32_t>(screen.tabs()[0].right().get()) + 2, static_cast<uint32_t>(screen.tabs()[0].top().get()) + 2);
	text_clear();
	tab(!by_city(), 1);
	text_add(self.labels()[7].ptr());
	in_rect(1);
	tab(!theirs_by_city(), 3);
	military_draw_text_in(surface, font, civ3::temp_str().ptr(), screen.tabs()[3].as<civ3::Clip>());
	set_style(surface, civ3::engine::color_from_rgb(0, 0, 0));
}

void military_advisor_draw_titles(MilitaryAdvisor self) {
	// The title's rectangle, where the original's frame has it.
	civ3::storage_t<UiRect> rect_storage{};
	const UiRect rect = civ3::local_view<UiRect>(rect_storage);
	const Surface surface = self.form().surface();
	civ3::engine::surface_set_font(surface, get_font(0x18), civ3::DrawingFont::none(), civ3::DrawingFont::none(), civ3::DrawingFont::none());
	style_black(surface);
	text_clear();
	text_add(self.labels()[24].ptr());
	rect.left() = 0xf7;
	rect.top() = 0x15;
	rect.right() = 0x309;
	rect.bottom() = 0x2f;
	civ3::engine::text_spread(civ3::temp_str().ptr(), 0x104, 0x20, 2);
	const uint32_t width = civ3::engine::surface_width(military_background());
	civ3::engine::surface_copy_same_area(military_background(), self ? surface : Surface::none(), 0, 0x15, width, 0x2f - 0x15);
	civ3::engine::surface_draw_text_in_rect(surface, civ3::temp_str().ptr(), rect.as<civ3::Clip>(), static_cast<int32_t>(text_length(civ3::temp_str().ptr())));
	DrawingFont font = get_font(0x10);
	text_clear();
	text_of_player(self, civ3::ui::screen_player().get());
	draw_text_rect(surface, font, self.our_heading());
	get_font(0x10);
	style_black(surface);
	text_clear();
	if (self.chooser_pointed_at().get()) style_lit(surface);
	font = get_font(0x10);
	text_clear();
	const int32_t shown = self.shown_player().get();
	if (shown <= 0) {
		text_add(self.labels()[9].ptr());
		draw_text_rect(surface, font, self.shown_heading());
	} else {
		text_of_player(self, shown);
		draw_text_rect(surface, font, self.shown_heading());
		text_clear();
		const DrawingFont small = get_font(0xc);
		const bool war = player(civ3::ui::screen_player().get()).at_war()[shown] != 0;
		if (war)
			style_red(surface);
		else
			style_green(surface);
		text_add(self.labels()[war ? 3 : 4].ptr());
		draw_text_at(surface, small, 0x356, 0x12a);
		text_clear();
	}
	style_black(surface);
}

void military_advisor_draw_leaders(MilitaryAdvisor self) {
	// The palette and the name's rectangle, where the original's frame has
	// them.

	civ3::storage_t<uint8_t[0x300]> palette_storage{};
	const auto palette = civ3::local_view<uint8_t[0x300]>(palette_storage);
	civ3::storage_t<UiRect> rect_storage{};
	const UiRect rect = civ3::local_view<UiRect>(rect_storage);
	const Surface surface = self.form().surface();
	const DrawingFont font = get_font(0xe);
	text_clear();
	text_add(self.labels()[25].ptr());
	draw_text_at(surface, font, 0x268, 0x72);
	const auto leading = [&](Unit u) {
		return static_cast<uint8_t>(civ3::units::is_leader(u)) && u.owner() == civ3::ui::screen_player().get();
	};
	int32_t n = 0;
	if (self.first_leader() && leading(*self.first_leader())) {
		n = self.leader_count();
	} else {
		self.leader_count() = 0;
		self.first_leader() = nullptr;
		const IdList units = the_unit_list();
		for (int32_t id = 0; id <= units.last(); ++id) {
			const Unit u = units.at_address<Unit>(units.object(id));
			if (!u || !leading(u)) continue;
			if (!self.first_leader()) self.first_leader() = u;
			++n;
		}
		self.leader_count() = n;
	}
	const int32_t room = self.leaders_panel().right() - self.leaders_panel().left();
	if (n > 1 && n * 0x20 > room) civ3::clamp_int((room - 0x20) / (n - 1), 1, 0x20);
	if (!self.first_leader()) return;
	const Unit u = *self.first_leader();
	if (u.owner() != civ3::ui::screen_player().get()) return;
	const Sprite icon = unit_icon(u.type(), u.owner());
	give_owner_palette(civ3::ui::screen_player().get(), icon, palette.ptr());
	if (icon) civ3::engine::sprite_draw(icon, surface, 0x290, 0x91, civ3::Palette::none());
	civ3::engine::surface_set_font(surface, get_font(0xc), civ3::DrawingFont::none(), civ3::DrawingFont::none(), civ3::DrawingFont::none());
	text_clear();
	const gaddr<char> name = u.name().bytes()[0] ? u.name().ptr() : the_scenario().unit_types()[u.type()].name().ptr();
	text_add(name);
	rect.left() = 0x24b;
	rect.top() = 0xba;
	rect.right() = 0x2f1;
	rect.bottom() = 0xce;
	civ3::engine::surface_draw_text_in_rect(surface, civ3::temp_str().ptr(), rect.as<civ3::Clip>(), static_cast<int32_t>(text_length(civ3::temp_str().ptr())));
}

void military_advisor_scrolled(MilitaryAdvisor self, int32_t id) {
	// The last bar is its window's business.
	if (id == 0x17) {
		self.as<Window>().parent()->window().invoke_button(0);
		return;
	}
	const auto up = [](Field<int32_t> column) { column = static_cast<int32_t>(static_cast<uint32_t>(column.get()) + 1); };
	const auto down = [](Field<int32_t> column) { if (column > 0) column = column.get() - 1; };
	const MilitaryAdvisor screen = self;
	const bool mine = self.our_cities().get() != 0, theirs = self.shown_cities().get() != 0;
	if (id < 0x18) {
		const uint32_t row = static_cast<uint32_t>(id / 6);
		switch (id % 4) {
		case 0: up(screen.row_columns()[mine ? 0 : 2][row]); break;
		case 1: up(screen.row_columns()[theirs ? 1 : 3][row]); break;
		case 2: down(screen.row_columns()[mine ? 0 : 2][row]); break;
		case 3: down(screen.row_columns()[theirs ? 1 : 3][row]); break;
		default: break;
		}
	} else {
		switch (id) {
		case 0x18: down(mine ? screen.first_city_row()[0] : screen.first_type_row()[0]); break;
		case 0x19: up(mine ? screen.first_city_row()[0] : screen.first_type_row()[0]); break;
		case 0x1a: down(theirs ? screen.first_city_row()[1] : screen.first_type_row()[1]); break;
		case 0x1b: up(theirs ? screen.first_city_row()[1] : screen.first_type_row()[1]); break;
		default: break;
		}
	}
	self.as<::civ3::Window>().refresh();
}

void military_advisor_draw_map(Form self, bool redraw, int32_t x, int32_t y) {
	// The rectangle and the tile's place on the map, where the original's
	// frame has them.

	civ3::storage_t<UiRect> rect_storage{};
	const UiRect rect = civ3::local_view<UiRect>(rect_storage);
	civ3::storage_t<int32_t> map_y_storage{};
	civ3::storage_t<int32_t> map_x_storage{};
	const auto map_x = civ3::local_view<int32_t>(map_x_storage), map_y = civ3::local_view<int32_t>(map_y_storage);
	const MapView map = *self.as<MilitaryAdvisor>().map_view();
	const Surface surface = self.as<MilitaryAdvisor>().form().surface();
	int32_t left = 0x50, top = 0x5a;
	const int32_t fit = map.aspect().get();
	if (fit > 1)
		top = (map.box_height().get() - map.height().get()) / 2 + 0x5a;
	else if (fit < 1)
		left = (map.box_width().get() - map.width().get()) / 2 + 0x50;
	const uint32_t l = static_cast<uint32_t>(left), t = static_cast<uint32_t>(top);
	const auto w = [&] { return static_cast<uint32_t>(map.width().get()); };
	const auto h = [&] { return static_cast<uint32_t>(map.height().get()); };
	rect.left() = l;
	rect.top() = t;
	rect.right() = w() + l;
	rect.bottom() = h() + t;
	const engine::WindowSurface image = civ3::cast<civ3::engine::WindowSurface>(surface.jgl_surface().get());
	const uint32_t back = image ? image.clear_colour() : 0xff;
	civ3::engine::window_fill_rect(self, l, t, w(), h(), back);
	civ3::engine::surface_copy_area(map.drawn(), surface, 0, 0, l, t, w(), h());
	if (x >= 0 || y >= 0) {
		civ3::map::minimap_place(x, y, map_x.ptr(), map_y.ptr(), static_cast<int32_t>(w()), static_cast<int32_t>(h()));
		const LineRenderer gl = military_lines();
		civ3::engine::opengl_set_opacity(gl, 0xc0);
		civ3::engine::opengl_set_line_width(gl, 1);
		// RGB555's: the original asks jgl's IsRGB565 (slot 0xb4), which
		// answers 0 (jgl/include/jgl/surface.h, SurfaceFormat).
		civ3::engine::opengl_set_color(gl, 0x800003ffu);
		const uint32_t across = static_cast<uint32_t>(map_y.get()) + t;
		civ3::engine::opengl_draw_line(gl, static_cast<int32_t>(l), static_cast<int32_t>(across), static_cast<int32_t>(w() + l), static_cast<int32_t>(across));
		const uint32_t along = static_cast<uint32_t>(map_x.get()) + l;
		civ3::engine::opengl_draw_line(gl, static_cast<int32_t>(along), static_cast<int32_t>(t), static_cast<int32_t>(along), static_cast<int32_t>(h() + t));
	}
	if (redraw) civ3::engine::window_redraw_rect(self, rect, 0);
}

void military_advisor_draw_city_row(MilitaryAdvisor self, City city, int32_t row, bool, uint32_t) {
	// What city_draw_units and city_order_turns are given, and the palette,
	// where the original's frame has them.

	civ3::storage_t<int32_t> drawn_width_storage{};
	civ3::storage_t<int32_t> more_count_storage{};
	const auto more_count = civ3::local_view<int32_t>(more_count_storage), drawn_width = civ3::local_view<int32_t>(drawn_width_storage);
	civ3::storage_t<CityOrder> order_storage{};
	const CityOrder order = civ3::local_view<CityOrder>(order_storage);
	civ3::storage_t<uint8_t[0x300]> palette_storage{};
	const auto palette = civ3::local_view<uint8_t[0x300]>(palette_storage);
	const Surface surface = self.form().surface();
	const uint32_t k = static_cast<uint32_t>(row);
	const DrawingFont font12 = get_font(0xc);
	get_font(0x14);
	const DrawingFont font8 = get_font(8);
	more_count.set(0);
	civ3::engine::surface_set_font(surface, get_font(0xc), civ3::DrawingFont::none(), civ3::DrawingFont::none(), civ3::DrawingFont::none());
	const auto owner = [&] { return static_cast<int32_t>(city.owner()); };
	const auto mine = [&] { return owner() == civ3::ui::screen_player().get(); };
	const MilitaryAdvisor screen = self;
	const int32_t scroll = screen.row_columns()[mine() ? 0 : 1][k].get();
	const UiRect name_rect = mine() ? screen.our_city_names()[k] : screen.shown_city_names()[k];
	const UiRect rest = mine() ? screen.our_unit_rows()[k] : screen.shown_unit_rows()[k];
	text_clear();
	style_black(surface);
	text_add(city.name().ptr());
	fit_text(surface);
	const int32_t name_y = (name_rect.bottom().get() - name_rect.top().get()) / 2 + name_rect.top().get() - 3;
	draw_text_at(surface, font12, static_cast<uint32_t>(name_rect.left().get() + 0xa), static_cast<uint32_t>(name_y));
	text_clear();
	style_gold(surface);
	// The original's third argument picks another drawing, 0x00573b20, by its
	// only call (0x00572561, under the test at 0x0057254e). Its only caller
	// (the call at 0x00572293) always pushes 1, so that code never runs and
	// is dropped (areas.toml). The same caller shows only rows that pass
	// `seen`, so the original's byte that `more` stands for (frame +0x13) is
	// always set before it is read.
	bool more = scroll > 0;
	const auto seen = [&] { return mine() || debug_bit(8) || (player(civ3::ui::screen_player().get()).contact()[owner()] & Player::military_map); };
	if (seen())
		more = city_draw_units(city, surface, rest, scroll, drawn_width.ptr(), 1, more_count.ptr());
	const auto sees_orders = [&] {
		return mine() || static_cast<uint8_t>(civ3::game::has_debug_bit(the_game(), 8)) ||
		       (player(civ3::ui::screen_player().get()).contact()[owner()] & Player::military_map);
	};
	bool over = false;
	if (sees_orders() && city.order().type() == 2) {
		// The unit it builds, its picture at the row's end and the turns left
		// by its side; where what city_draw_units drew leaves no room, a line
		// more to scroll.
		const uint32_t type = static_cast<uint32_t>(city.order().id());
		order.id() = static_cast<int32_t>(type);
		order.type() = 2;
		const int32_t y = rest.top().get() + 5;
		const Sprite icon = unit_icon(static_cast<int32_t>(type), owner());
		const int32_t right = rest.right().get();
		if (drawn_width.get() + 0x20 > right - rest.left().get()) {
			more_count.set(more_count.get() + 1);
			over = true;
		} else {
			give_owner_palette(owner(), icon, palette.ptr());
			if (icon) civ3::engine::sprite_draw(icon, surface, static_cast<uint32_t>(right - 0x20), static_cast<uint32_t>(y), civ3::Palette::none());
			text_clear();
			text_add_number(civ3::cities::order_turns(city, order.ptr().as<CityOrder>(), true));
			text_add(::civ3::source_literals::str_space.ptr());
			text_add(self.labels()[12].ptr());
			style_gold(surface);
			draw_text_at(surface, font8, static_cast<uint32_t>(rest.right().get() - 0x20), static_cast<uint32_t>(rest.top().get()));
		}
	}
	const ScrollBar bar = screen.row_bars()[mine() ? 0 : 1][k];
	Field<int32_t> range = screen.row_ranges()[mine() ? 0 : 1][k];
	if (over || more) {
		civ3::ui::scroll_bar_set_range(bar, 0, more_count.get());
		range = more_count.get();
		civ3::ui::scroll_bar_set_position(bar, scroll);
		if (!civ3::engine::window_shown(bar.as<Window>())) bar.as<Window>().open(0);
	} else {
		bar.as<Window>().close();
		range = 0;
	}
}

void military_advisor_draw_cities(MilitaryAdvisor self, int32_t p) {
	const int32_t first = self.first_city_row()[p != civ3::ui::screen_player().get()];
	const IdList cities = the_city_list();
	int32_t row = 0;
	bool stopped = false;
	for (int32_t id = 0; id <= cities.last(); ++id) {
		const City city = cities.at_address<City>(cities.object(id));
		if (!city || city.owner().get() != p) continue;
		if (p != civ3::ui::screen_player().get() && !debug_bit(8) && !(player(civ3::ui::screen_player().get()).contact()[p] & Player::military_map)) continue;
		if (row < first) {
			++row;
			continue;
		}
		if (row >= first + 6) {
			stopped = true;
			break;
		}
		military_advisor_draw_city_row(self, city, row - first, true, 0u);
		++row;
	}
	const int32_t total = stopped ? player(p).city_count().get() : row;
	self.city_row_count()[p != civ3::ui::screen_player().get()] = total;
}

} // namespace civ3::ui

