// The main screen's view of the map (civ3/include/civ3/ui/main_screen.h):
// where a tile is drawn, the unit the screen shows on a tile, a city's box
// on the map and the screen's shake.

#include "civ3/ui/advisors_form.h"
#include "civ3/ui/ui_styles.h"
#include "civ3/game/scenario.h"
#include "civ3/crt/runtime.h"
#include "civ3/net/multiplayer.h"
#include "civ3/source_literals.h"
#include "civ3/ui/source_literals.h"
#include "platform/surface.h"
#include "civ3/crt/strings.h"
#include "civ3/engine/flc.h"
#include "civ3/engine/pcx.h"
#include "civ3/game/biq/building.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/city.h"
#include "civ3/game/clamp.h"
#include "civ3/game/fighter.h"
#include "civ3/game/game.h"
#include "civ3/game/map.h"
#include "civ3/game/tile.h"
#include "civ3/game/player.h"
#include "civ3/game/unit.h"
#include "civ3/guest/override.h"
#include "civ3/ui/main_screen.h"

#include "civ3/engine/drawing.h"
#include "civ3/engine/sprites.h"
#include "civ3/engine/text.h"
#include "civ3/guest/bytes.h"
#include "civ3/guest/frame.h"

namespace civ3::ui {

namespace {

CIV3_GLOBAL(shake_x, shake_x, int32_t);
CIV3_GLOBAL(shake_y, shake_y, int32_t);
CIV3_GLOBAL(shake_x_back, shake_x_back, uint8_t);
CIV3_GLOBAL(shake_y_back, shake_y_back, uint8_t);
CIV3_GLOBAL(line_renderer, opengl_renderer, LineRenderer);
CIV3_GLOBAL(harbour_icon, harbour_icon, Sprite);
CIV3_GLOBAL(airport_icon, airport_icon, Sprite);
CIV3_GLOBAL(barracks_icon, barracks_icon, Sprite);



} // namespace

void main_screen_tile_to_point(MainScreen self, int32_t x, int32_t y, gaddr<int32_t> sx, gaddr<int32_t> sy) {
	const Map map = the_map();
	const int32_t width = map.width(), height = map.height();
	const uint32_t flags = map.wrap_flags();
	// The tile's place from the first tile shown, wrapped once, and the
	// short way round where that is more than half the map.
	int32_t dx = static_cast<int32_t>(static_cast<uint32_t>(x) - static_cast<uint32_t>(self.screen_tile_left()));
	if (flags & Map::wraps_x) {
		if (dx < 0) dx += width;
		else if (dx >= width) dx -= width;
	}
	int32_t dy = static_cast<int32_t>(static_cast<uint32_t>(y) - static_cast<uint32_t>(self.screen_tile_top()));
	if (flags & Map::wraps_y) {
		if (dy < 0) dy += height;
		else if (dy >= height) dy -= height;
	}
	if (dx > width / 2) dx -= width;
	if (dy > height / 2) dy -= height;
	// Half a tile a step, less the middle tile's place within its half
	// tile, by the zoom asked anew for each.
	{
		const int32_t w = civ3::the_map().zoomed() ? 0x40 : 0x80;
		const int32_t cx = self.scroll_x();
		const int32_t w2 = civ3::the_map().zoomed() ? 0x40 : 0x80;
		deref(sx) = static_cast<int32_t>(static_cast<uint32_t>(w / 2) * (static_cast<uint32_t>(dx) - 1) - static_cast<uint32_t>(cx % (w2 / 2)));
	}
	{
		const int32_t h = civ3::the_map().zoomed() ? 0x20 : 0x40;
		const int32_t cy = self.scroll_y();
		const int32_t h2 = civ3::the_map().zoomed() ? 0x20 : 0x40;
		deref(sy) = static_cast<int32_t>(static_cast<uint32_t>(h / 2) * (static_cast<uint32_t>(dy) - 1) - static_cast<uint32_t>(cy % (h2 / 2)));
	}
}

Unit main_screen_unit_at(MainScreen self, int32_t x, int32_t y, Unit except) {
	// The tile's next unit's slot, where the original's frame has it, 0x1c
	// below the return address; the calls go below the frame.
	civ3::storage_t<int32_t> next_storage{};
	const auto next = civ3::local_view<int32_t>(next_storage);
	const Map map = the_map();
	if (x < 0 || x >= map.width() || y < 0 || y >= map.height()) return Unit::none();
	const auto index = [&] {
		return static_cast<int32_t>((static_cast<uint32_t>(map.width() >> 1) * static_cast<uint32_t>(y) + ((static_cast<uint32_t>(x) & 0xffff) >> 1)) & 0xffff);
	};
	// The best defender of each class: land, sea and air.
	gaddr<Unit> best[3] = {nullptr, nullptr, nullptr};
	int32_t strength_of[3] = {0, 0, 0};
	if (map::in_bounds(map, x, y)) {
		const units::Stack stack{next.ptr()};
		for (int32_t id = stack.first(map::tile(map, index())); id != -1; id = stack.after()) {
			const Unit u = find_unit(the_unit_list(), id);
			if (!u || u == except) continue;
			if (units::containing_army(u)) continue;
			if (u.group_move() && static_cast<uint8_t>(civ3::units::has_escorters(u))) continue;
			// One that moves or fights [guess] is the one shown.
			if (u.unknown_24e() || u.unknown_1dc() || u.moving()) return u;
			if (!units::is_visible_to(u, self.screen_player(), 1u)) {
				const Game game = the_game();
				if (civ3::net::is_multiplayer()) game.debug_bits() &= ~0x0cu;
				const int32_t a = u.animation().kind();
				if ((game.debug_bits() & 8) != 8 && a != 3 && a != 4 && a != 6) continue;
			}
			const int32_t a = u.animation().kind();
			if ((a >= 3 && a <= 6) || a == 9) return u;
			if (u.ptr() == civ3::the_main_screen().current_unit().get() && u.owner() == self.screen_player() && !u.automated())
				return u;
			if (u.container() != -1) continue;
			int32_t hp = units::max_hit_points(u) - u.damage();
			hp = hp < 0 ? 0 : hp > 9999 ? 9999 : hp;
			// Its defence with its fortification's bonus, by its hit points.
			int32_t bonus = 0;
			const biq::UnitType type = civ3::the_scenario().unit_types()[u.type()];
			if (const Unit army = units::containing_army(u)) {
				bonus = civ3::units::fortification_bonus(army);
			} else if (type.unit_class() == biq::UnitType::land) {
				const Map m = the_map();
				const auto i = static_cast<int32_t>((static_cast<uint32_t>(m.width() >> 1) * static_cast<uint32_t>(u.y()) + ((static_cast<uint32_t>(u.x()) & 0xffff) >> 1)) & 0xffff);
				if (!static_cast<uint8_t>(map::tile(m, i).is_water()) &&
				    u.state() == Unit::fortified) {
					const int32_t used = u.moves_used();
					const int32_t left = units::max_move_points(u) - used;
					if (clamp_int(left, 0, 9999) > 0)
						bonus = civ3::the_scenario().rules().fortification_defence_bonus();
				}
			}
			const int32_t strength = static_cast<int32_t>(
			    static_cast<uint32_t>(units::defence_strength(u)) * static_cast<uint32_t>(bonus + 100) * static_cast<uint32_t>(hp)) / 100;
			const int32_t cls = type.unit_class();
			if (cls < 0 || cls > 2) continue;
			if (fighter::prefer_defender(civ3::the_scenario().fighter(), u, strength, Unit(best[cls]), strength_of[cls], false)) {
				strength_of[cls] = strength;
				best[cls] = u.ptr();
			}
		}
	}
	const gaddr<Unit> land = best[0], sea = best[1], air = best[2];
	if (static_cast<uint8_t>(map::tile(map, index()).is_water()))
		return Unit(sea ? sea : air ? air : land);
	return Unit(land ? land : sea ? sea : air);
}

void screen_shake() {
	// Each axis's shake drawn anew one call, turned round the next, so that
	// the screen goes back.
	const auto axis = [&](auto value, uint8_t flip) {
		if (flip) value = -value.get();
		else value = static_cast<int32_t>(crt::rand()) % 4 - 2;
	};
	axis(shake_x(), shake_x_back());
	axis(shake_y(), shake_y_back());
	const int32_t w = the_scenario().screen_width(), h = the_scenario().screen_height();
	// The surface's picture drawn on itself, moved, through its DC: the main
	// screen's, then the turn window's.
	const auto blit = [&](JglSurface jgl) {
		const uint32_t from = jgl.device_context();
		const uint32_t to = jgl.device_context();
		platform::surface::stretch(to, static_cast<uint32_t>(shake_x()), static_cast<uint32_t>(shake_y()), static_cast<uint32_t>(w), static_cast<uint32_t>(h), from, 0, 0, static_cast<uint32_t>(w), static_cast<uint32_t>(h));
	};
	blit(drawing_surface(the_main_screen().surface()));
	blit(drawing_surface(the_main_screen().turn_window().surface()));
	shake_x_back() = !shake_x_back();
	shake_y_back() = !shake_y_back();
}

void main_screen_draw_city_hud(MainScreen self, Surface surface) {
	// The original's frame, whose boxes, texts, numbers' digits, order and
	// the tile's place on the screen go to the calls; they go below it.

	civ3::storage_t<int32_t> sx_storage{};
	civ3::storage_t<int32_t> sy_storage{};
	auto sy = civ3::local_view<int32_t>(sy_storage), sx = civ3::local_view<int32_t>(sx_storage);
	civ3::storage_t<CityOrder> order_storage{};
	const CityOrder order = civ3::local_view<CityOrder>(order_storage);
	civ3::storage_t<Clip> order_box_storage{};
	civ3::storage_t<Clip> size_box_storage{};
	const Clip size_box = civ3::local_view<Clip>(size_box_storage), order_box = civ3::local_view<Clip>(order_box_storage);
	civ3::storage_t<Clip> icon_box_storage{};
	civ3::storage_t<Clip> name_box_storage{};
	const Clip name_box = civ3::local_view<Clip>(name_box_storage), icon_box = civ3::local_view<Clip>(icon_box_storage);
	civ3::storage_t<Clip> clip_storage{};
	civ3::storage_t<Clip> band_storage{};
	const Clip band = civ3::local_view<Clip>(band_storage), clip = civ3::local_view<Clip>(clip_storage);
	char size_text_storage[48]{};
	const gaddr<char> size_text = local_view<char[48]>(size_text_storage).ptr();
	char order_line_storage[256]{};
	const gaddr<char> order_line = local_view<char[256]>(order_line_storage).ptr();
	char name_line_storage[256]{};
	const gaddr<char> name_line = local_view<char[256]>(name_line_storage).ptr();
	char building_digits_storage[12]{};
	const gaddr<char> building_digits = local_view<char[12]>(building_digits_storage).ptr();
	char unit_digits_storage[12]{};
	const gaddr<char> unit_digits = local_view<char[12]>(unit_digits_storage).ptr();
	char size_digits_storage[12]{};
	const gaddr<char> size_digits = local_view<char[12]>(size_digits_storage).ptr();
	char growth_digits_storage[12]{};
	const gaddr<char> growth_digits = local_view<char[12]>(growth_digits_storage).ptr();
	constexpr int32_t never = 9999;
	if (!surface) surface = self ? self.surface() : Surface::none();
	const Surface target = surface;
	if (engine::window_shown(the_advisors().form().window())) return;
	if (const JglSurface jgl = drawing_surface(target)) jgl.get_clip(clip);
	if (const JglSurface jgl = drawing_surface(target)) jgl.reset_clip();
	const LineRenderer gl = line_renderer();
	engine::opengl_init(gl, target);
	engine::opengl_set_opacity(gl, 0xff);
	engine::opengl_set_color(gl, 0x80000000);
	engine::opengl_set_line_width(gl, 1);
	// The colours are RGB555's: the original asks jgl's IsRGB565 (slot 0xb4)
	// for each, even for black, which answers 0 (jgl/include/jgl/surface.h,
	// SurfaceFormat).
	constexpr uint32_t white = 0x80007fffu;
	const auto style = [&](uint32_t color) { engine::surface_set_style0(target, color, 0xffffffff, 2, 2); };
	const auto font = [&](DrawingFont f) {
		const DrawingFont none = DrawingFont::none();
		engine::surface_set_font(target, f, none, none, none);
	};
	const auto shadow_font = [&](uint32_t shadow) { font(civ3::ui::font_get(0x10, static_cast<int32_t>(shadow))); };
	const auto text_width = [&](gaddr<const char> text) {
		return static_cast<int32_t>(engine::surface_text_width(target, text));
	};
	const auto draw_text = [&](gaddr<const char> text, Clip box) {
		engine::surface_draw_text_in_rect(target, text, box, static_cast<int32_t>(Bytes(text).str().size()));
	};
	const auto tint = [&](Clip box, uint32_t color, uint32_t percent) {
		if (const JglSurface jgl = drawing_surface(target)) jgl.tint(box, color, percent);
	};
	const auto append = [&](gaddr<char> to, gaddr<const char> text) { Bytes(to).strcat(Bytes(text)); };
	const auto number = [&](gaddr<char> to, gaddr<char> digits, int32_t v) {
		if (v == never) {
			append(to, ::civ3::source_literals::str_dash_dash.ptr());
		} else {
			civ3::crt::write_decimal(digits.as<char>(), v);
			append(to, digits);
		}
	};
	const Game game = the_game();
	const IdList cities = the_city_list();
	for (int32_t i = 0; i <= cities.last(); ++i) {
		const City city = find_city(cities, i);
		if (!city) continue;
		if (!civ3::game::has_debug_bit(game, 8) &&
		    !static_cast<uint8_t>(civ3::ui::player_has_explored_tile(the_players()[static_cast<uint32_t>(self.screen_player()) & 0xff], static_cast<uint32_t>(city.x()), city.y())))
			continue;
		if (!civ3::ui::main_screen_tile_on_screen(self, city.x(), city.y(), 0, 0) &&
		    city.x() != 0)
			continue;
		main_screen_tile_to_point(self, city.x(), city.y(), sx.ptr(), sy.ptr());
		sy = sy.get() + 10;
		font(*self.city_font());
		const Player owner = the_players()[city.owner()];
		// Its name, and its civ's adjective.
		Bytes(name_line).at<uint8_t>(0) = 0;
		append(name_line, city.name().ptr());
		if (game.preferences() & 0x200000) {
			append(name_line, ::civ3::source_literals::str_space.ptr());
			append(name_line, ::civ3::source_literals::str_open_paren.ptr());
			append(name_line, civ3::players::civ_adjective(owner));
			append(name_line, ::civ3::source_literals::str_close_paren.ptr());
		}
		// The turns it takes to grow and its production, of the player's
		// own cities or with the debug bits' 8, which a network game clears.
		bool own = city.owner() == static_cast<uint32_t>(self.screen_player());
		if (!own) {
			if (civ3::net::is_multiplayer()) game.debug_bits() &= ~0x0cu;
			own = (game.debug_bits() & 8) == 8;
		}
		int32_t growth = 0;
		int32_t width;
		if (own) {
			append(name_line, ::civ3::source_literals::str_space.ptr());
			append(name_line, ::civ3::source_literals::str_colon.ptr());
			const int32_t surplus = city.yields()[City::food_surplus];
			if (surplus <= 0) {
				growth = never;
			} else {
				const uint32_t factor = static_cast<uint32_t>(civ3::players::food_cost_factor(owner, false));
				const auto level = [&] { return static_cast<uint32_t>(cities::size_level(city)); };
				growth = static_cast<int32_t>(((level() + 1) * factor * 2 - static_cast<uint32_t>(city.food()))) / surplus;
				const auto needed = static_cast<int32_t>((level() * 2 + 2) * factor - static_cast<uint32_t>(city.food()));
				if (static_cast<int32_t>(static_cast<uint32_t>(surplus) * static_cast<uint32_t>(growth)) < needed) ++growth;
				if (growth == 0) growth = cities::requires_improvement_to_grow(city) != -1 ? never : 1;
				else if (growth < 1) growth = 1;
			}
			number(name_line, growth_digits, growth);
			Bytes(order_line).at<uint8_t>(0) = 0;
			cities::get_order(city, order.type().ptr(), order.id().ptr());
			if (order.type() == City::improvement || order.type() == City::unit) {
				append(order_line, order.type() == City::improvement
				                       ? civ3::the_scenario().buildings()[order.id()].name().ptr()
				                       : civ3::the_scenario().unit_types()[order.id()].name().ptr());
				append(order_line, ::civ3::source_literals::str_space.ptr());
				append(order_line, ::civ3::source_literals::str_colon.ptr());
				number(order_line, order.type() == City::improvement ? building_digits : unit_digits,
				       civ3::cities::order_turns(city, order.ptr().as<CityOrder>(), true));
			}
			const int32_t order_width = text_width(order_line);
			width = text_width(text_width(name_line) > order_width ? name_line : order_line);
		} else {
			width = text_width(name_line);
		}
		width += 0xc;
		if (width & 1) ++width;
		const int32_t half = width / 2;
		const bool icon = static_cast<uint8_t>(civ3::cities::has_hud_icon(city));
		const int32_t icon_width = icon ? 0x18 : 0;
		// The tile's size by the zoom, asked anew for each, and the box's
		// edges by it: the name's left and right, its line's top, and 0x15
		// below; the size's box is 0x18 to the left, the icon's to the right.
		const auto w = [&] { return civ3::the_map().zoomed() ? 0x40 : 0x80; };
		const auto h = [&] { return civ3::the_map().zoomed() ? 0x20 : 0x40; };
		const auto left = [&] { return w() / 2 - half + sx.get(); };
		const auto right = [&] { return w() / 2 + half + sx.get(); };
		const auto top = [&](int32_t below) { return h() / 4 * 7 / 2 + below + sy.get(); };
		// The frame: each line's ends asked from its last coordinate back.
		const auto line = [&](auto x1, auto y1, auto x2, auto y2) {
			const int32_t b = y2(), a = x2(), d = y1();
			engine::opengl_draw_line(gl, x1(), d, a, b);
		};
		const auto outer_left = [&] { return left() - 0x18; };
		const auto outer_right = [&] { return right() + icon_width; };
		const auto line_top = [&] { return top(0); };
		const auto line_bottom = [&] { return top(0x15); };
		line(outer_left, line_top, outer_right, line_top);
		line(outer_left, line_top, outer_left, line_bottom);
		line(outer_right, line_top, outer_right, line_bottom);
		line(outer_left, line_bottom, outer_right, line_bottom);
		const auto box = [](Clip frame, int32_t l, int32_t r, int32_t t, int32_t bottom) {
			frame.left() = l;
			frame.right() = r;
			frame.top() = t;
			frame.bottom() = bottom;
		};
		// The name on black, over a band of the owner's colour and the
		// production's box.
		{
			const int32_t l = left(), r = right(), t = top(0), b = top(0xa);
			box(name_box, l, r, t, b);
		}
		style(white);
		tint(name_box, 0x80000000, 0x32);
		draw_text(name_line, name_box);
		{
			const int32_t l = left(), r = right(), t = top(0xa), b = top(0xb);
			box(band, l, r, t, b);
		}
		tint(band, civ3::players::color(owner), 0x19);
		{
			const int32_t l = left(), r = right(), t = top(0xb), b = top(0x15);
			box(order_box, l, r, t, b);
		}
		tint(order_box, 0x800024a5u, 0x19);
		{
			const int32_t l = left() - 0x18, r = left(), t = top(0), b = top(0x15);
			box(size_box, l, r, t, b);
		}
		tint(size_box, civ3::players::color(owner), 0x19);
		// A frame where the governor manages it [guess]: bit 0x10 the
		// production, bit 1 the citizens.
		const auto governor_frame = [&](Clip box) {
			engine::surface_draw_frame(target, static_cast<uint32_t>(box.left() - 1), static_cast<uint32_t>(box.top() - 1), static_cast<uint32_t>(box.right() - 1), static_cast<uint32_t>(box.bottom()), white, white);
		};
		if (own) {
			if (city.governor() & 0x10) governor_frame(order_box);
			style(white);
			draw_text(order_line, order_box);
		}
		// Its size, shadowed, in the colour of its growth.
		Bytes(size_text).at<uint8_t>(0) = 0;
		civ3::crt::write_decimal(size_digits.as<char>(), city.population().size());
		append(size_text, size_digits);
		if (game.preferences() & 0x2000000) {
			shadow_font(1);
			style(0x80000000);
			draw_text(size_text, size_box);
		}
		shadow_font(0);
		if (own) {
			if (city.governor() & 1) governor_frame(size_box);
			if (growth != never) style(white);
			else if (city.yields()[City::food_surplus] < 0) style(0x80007c00u);
			else style(0x80007fe0u);
		} else {
			style(white);
		}
		draw_text(size_text, size_box);
		if (icon) {
			{
				const int32_t l = right(), r = right() + 0x18, t = top(0), b = top(0x15);
				box(icon_box, l, r, t, b);
			}
			tint(icon_box, civ3::players::color(owner), 0x19);
			const int32_t y = top(2), x = right() + 2;
			civ3::cities::draw_hud_icon(city, surface, x, y);
		}
		// The trade icons, above the box: the harbour's, the airport's and
		// the barracks', of the screen's player's own cities.
		const auto offset = [&](Sprite sprite) {
			return civ3::the_scenario().map_zoomed() ? sprite.trimmed_width() : 0;
		};
		const auto icon_at = [&](Sprite sprite, int32_t x, int32_t y) {
			engine::sprite_draw(sprite, target, static_cast<uint32_t>(x), static_cast<uint32_t>(y), Palette::none());
		};
		sy = sy.get() - 10;
		if (cities::can_trade_via_water(city)) {
			const int32_t off = offset(harbour_icon());
			icon_at(harbour_icon(), sx.get() - off, h() + sy.get() - 0x11);
		}
		if (cities::can_trade_via_air(city)) {
			const int32_t off = offset(airport_icon());
			const int32_t y = h() + sy.get() - 0x11;
			icon_at(airport_icon(), off + w() + sx.get() - 0x19, y);
		}
		sy = sy.get() - 0x12;
		if (static_cast<uint8_t>(civ3::cities::has_barracks(city)) &&
		    city.owner() == static_cast<uint32_t>(civ3::the_main_screen().screen_player().get())) {
			const int32_t off = offset(barracks_icon());
			const int32_t y = h() + sy.get() - 0x11;
			icon_at(barracks_icon(), off + w() + sx.get() - 0x19, y);
		}
	}
	engine::surface_set_style0(target, white, 0x80000000, 1, 1);
	font(*self.map_font());
	engine::surface_set_clip(target, clip);
}

} // namespace civ3::ui

