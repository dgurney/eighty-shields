// The main screen's view of the map (civ3/include/civ3/ui/main_screen.h):
// where a tile is drawn, the unit the screen shows on a tile, a city's box
// on the map and the screen's shake.

#include "civ3/ui/advisors_form.h"
#include "civ3/ui/native/ui_styles.h"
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

#include "civ3/engine/native/drawing.h"
#include "civ3/engine/native/lines.h"
#include "civ3/engine/native/sprites.h"
#include "civ3/engine/native/surface_drawing.h"
#include "civ3/engine/native/text_flow.h"
#include "civ3/engine/native/text_markup.h"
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

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

bool zoomed(rc::Cpu& c) { return the_map(c).zoomed(c); }

} // namespace

void main_screen_tile_to_point(rc::Cpu& c, MainScreen self, int32_t x, int32_t y, gaddr<int32_t> sx,
                               gaddr<int32_t> sy) {
	const Map map = the_map(c);
	const int32_t width = map.width(), height = map.height();
	const uint32_t flags = map.wrap_flags();
	// The tile's place from the first tile shown, wrapped once, and the
	// short way round where that is more than half the map.
	int32_t dx = static_cast<int32_t>(u32(x) - u32(self.screen_tile_left()));
	if (flags & Map::wraps_x) {
		if (dx < 0) dx += width;
		else if (dx >= width) dx -= width;
	}
	int32_t dy = static_cast<int32_t>(u32(y) - u32(self.screen_tile_top()));
	if (flags & Map::wraps_y) {
		if (dy < 0) dy += height;
		else if (dy >= height) dy -= height;
	}
	if (dx > width / 2) dx -= width;
	if (dy > height / 2) dy -= height;
	// Half a tile a step, less the middle tile's place within its half
	// tile, by the zoom asked anew for each.
	{
		const int32_t w = zoomed(c) ? 0x40 : 0x80;
		const int32_t cx = self.scroll_x();
		const int32_t w2 = zoomed(c) ? 0x40 : 0x80;
		deref(c, sx) = static_cast<int32_t>(u32(w / 2) * (u32(dx) - 1) - u32(cx % (w2 / 2)));
	}
	{
		const int32_t h = zoomed(c) ? 0x20 : 0x40;
		const int32_t cy = self.scroll_y();
		const int32_t h2 = zoomed(c) ? 0x20 : 0x40;
		deref(c, sy) = static_cast<int32_t>(u32(h / 2) * (u32(dy) - 1) - u32(cy % (h2 / 2)));
	}
}

Unit main_screen_unit_at(rc::Cpu& c, MainScreen self, int32_t x, int32_t y, Unit except) {
	// The tile's next unit's slot, where the original's frame has it, 0x1c
	// below the return address; the calls go below the frame.
	constexpr uint32_t depth = 0x2c;
	civ3::storage_t<int32_t> next_storage{};
	const auto next = civ3::local_view<int32_t>(next_storage);
	const Map map = the_map(c);
	if (x < 0 || x >= map.width() || y < 0 || y >= map.height()) return Unit::none(c);
	const auto index = [&] {
		return static_cast<int32_t>((u32(map.width() >> 1) * u32(y) + ((u32(x) & 0xffff) >> 1)) & 0xffff);
	};
	// The best defender of each class: land, sea and air.
	gaddr<Unit> best[3] = {nullptr, nullptr, nullptr};
	int32_t strength_of[3] = {0, 0, 0};
	if (direct_at<map::in_bounds>(c, depth, map, x, y)) {
		const units::Stack stack{c, next.ptr()};
		for (int32_t id = stack.first(direct_at<map::tile>(c, depth, map, index()), depth); id != -1; id = stack.after()) {
			const Unit u = find_unit(the_unit_list(c), id);
			if (!u || u == except) continue;
			if (direct_at<units::containing_army>(c, depth, u)) continue;
			if (u.group_move() && static_cast<uint8_t>(civ3::direct_at<civ3::units::has_escorters>(c, depth,
				u))) continue;
			// One that moves or fights [guess] is the one shown.
			if (u.unknown_24e() || u.unknown_1dc() || u.moving()) return u;
			if (!direct_at<units::is_visible_to>(c, depth, u, self.screen_player(), 1u)) {
				const Game game = the_game(c);
				if (civ3::direct_at<civ3::net::is_multiplayer>(c, depth)) game.debug_bits() &= ~0x0cu;
				const int32_t a = u.animation().kind();
				if ((game.debug_bits() & 8) != 8 && a != 3 && a != 4 && a != 6) continue;
			}
			const int32_t a = u.animation().kind();
			if ((a >= 3 && a <= 6) || a == 9) return u;
			if (u.ptr() == civ3::the_main_screen(c).current_unit().get() && u.owner() == self.screen_player() && !u.automated())
				return u;
			if (u.container() != -1) continue;
			int32_t hp = direct_at<units::max_hit_points>(c, depth, u) - u.damage();
			hp = hp < 0 ? 0 : hp > 9999 ? 9999 : hp;
			// Its defence with its fortification's bonus, by its hit points.
			int32_t bonus = 0;
			const biq::UnitType type = civ3::the_scenario(c).unit_types()[u32(u.type())];
			if (const Unit army = direct_at<units::containing_army>(c, depth, u)) {
				bonus = civ3::direct_at<civ3::units::fortification_bonus>(c, depth,
					army);
			} else if (type.unit_class() == biq::UnitType::land) {
				const Map m = the_map(c);
				const auto i = static_cast<int32_t>((u32(m.width() >> 1) * u32(u.y()) + ((u32(u.x()) & 0xffff) >> 1)) & 0xffff);
				if (!static_cast<uint8_t>(direct_at<map::tile>(c, depth, m, i).is_water_at(c, depth)) &&
				    u.state() == Unit::fortified) {
					const int32_t used = u.moves_used();
					const int32_t left = direct_at<units::max_move_points>(c, depth, u) - used;
					if (direct_at<clamp_int>(c, depth, left, 0, 9999) > 0)
						bonus = civ3::the_scenario(c).rules().fortification_defence_bonus();
				}
			}
			const int32_t strength = static_cast<int32_t>(
			    u32(direct_at<units::defence_strength>(c, depth, u)) * u32(bonus + 100) * u32(hp)) / 100;
			const int32_t cls = type.unit_class();
			if (cls < 0 || cls > 2) continue;
			if (direct_at<fighter::prefer_defender>(c, depth, civ3::the_scenario(c).fighter(), u, strength,
			                                         Unit(c, best[cls]), strength_of[cls], false)) {
				strength_of[cls] = strength;
				best[cls] = u.ptr();
			}
		}
	}
	const gaddr<Unit> land = best[0], sea = best[1], air = best[2];
	if (static_cast<uint8_t>(direct_at<map::tile>(c, depth, map, index()).is_water_at(c, depth)))
		return Unit(c, sea ? sea : air ? air : land);
	return Unit(c, land ? land : sea ? sea : air);
}

void screen_shake(rc::Cpu& c) {
	// Each axis's shake drawn anew one call, turned round the next, so that
	// the screen goes back.
	const auto axis = [&](auto value, uint8_t flip) {
		if (flip) value = -value.get();
		else value = static_cast<int32_t>(direct<crt::rand>(c)) % 4 - 2;
	};
	axis(shake_x(c), shake_x_back(c));
	axis(shake_y(c), shake_y_back(c));
	const int32_t w = the_scenario(c).screen_width(), h = the_scenario(c).screen_height();
	// The surface's picture drawn on itself, moved, through its DC: the main
	// screen's, then the turn window's.
	const auto blit = [&](JglSurface jgl) {
		const uint32_t from = jgl.device_context(c);
		const uint32_t to = jgl.device_context(c);
		platform::surface::stretch(c, to, u32(shake_x(c)), u32(shake_y(c)),
		                           u32(w), u32(h), from, 0, 0, u32(w), u32(h));
	};
	blit(drawing_surface(c, the_main_screen(c).surface()));
	blit(drawing_surface(c, the_main_screen(c).turn_window().surface()));
	shake_x_back(c) = !shake_x_back(c);
	shake_y_back(c) = !shake_y_back(c);
}

void main_screen_draw_city_hud(rc::Cpu& c, MainScreen self, Surface surface) {
	// The original's frame, whose boxes, texts, numbers' digits, order and
	// the tile's place on the screen go to the calls; they go below it.
	constexpr uint32_t depth = 0x418;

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
	if (!surface) surface = self ? self.surface() : Surface::none(c);
	const Surface target = surface;
	if (direct_at<engine::window_shown>(c, depth, the_advisors(c).form().window())) return;
	if (const JglSurface jgl = drawing_surface(c, target)) jgl.get_clip_at(c, depth, clip);
	if (const JglSurface jgl = drawing_surface(c, target)) jgl.reset_clip_at(c, depth);
	const LineRenderer gl = line_renderer(c);
	direct_at<engine::opengl_init>(c, depth, gl, target);
	direct_at<engine::opengl_set_opacity>(c, depth, gl, 0xff);
	direct_at<engine::opengl_set_color>(c, depth, gl, 0x80000000);
	direct_at<engine::opengl_set_line_width>(c, depth, gl, 1);
	// The colours are RGB555's: the original asks jgl's IsRGB565 (slot 0xb4)
	// for each, even for black, which answers 0 (jgl/include/jgl/surface.h,
	// SurfaceFormat).
	constexpr uint32_t white = 0x80007fffu;
	const auto style = [&](uint32_t color) { direct_at<engine::surface_set_style0>(c, depth, target, color, 0xffffffff, 2, 2); };
	const auto font = [&](DrawingFont f) {
		const DrawingFont none = DrawingFont::none(c);
		direct_at<engine::surface_set_font>(c, depth, target, f, none, none, none);
	};
	const auto shadow_font = [&](uint32_t shadow) { font(civ3::ui::font_get_at(c, depth, 0x10, static_cast<int32_t>(shadow), 0)); };
	const auto text_width = [&](gaddr<const char> text) {
		return static_cast<int32_t>(direct_at<engine::surface_text_width>(c, depth, target, text));
	};
	const auto draw_text = [&](gaddr<const char> text, Clip box) {
		direct_at<engine::surface_draw_text_in_rect>(c, depth, target, text, box,
		                                             static_cast<int32_t>(Bytes(c, text).str().size()));
	};
	const auto tint = [&](Clip box, uint32_t color, uint32_t percent) {
		if (const JglSurface jgl = drawing_surface(c, target)) jgl.tint_at(c, depth, box, color, percent);
	};
	const auto append = [&](gaddr<char> to, gaddr<const char> text) { Bytes(c, to).strcat(Bytes(c, text)); };
	const auto number = [&](gaddr<char> to, gaddr<char> digits, int32_t v) {
		if (v == never) {
			append(to, ::civ3::source_literals::str_dash_dash.ptr());
		} else {
			civ3::crt::write_decimal(c, digits.as<char>(), v);
			append(to, digits);
		}
	};
	const Game game = the_game(c);
	const IdList cities = the_city_list(c);
	for (int32_t i = 0; i <= cities.last(); ++i) {
		const City city = find_city(cities, i);
		if (!city) continue;
		if (!civ3::direct_at<civ3::game::has_debug_bit>(c, depth, game, 8) &&
		    !static_cast<uint8_t>(civ3::direct_at<civ3::ui::player_has_explored_tile>(c, depth,
		    the_players(c)[u32(self.screen_player()) & 0xff], u32(city.x()), city.y())))
			continue;
		if (!civ3::direct_at<civ3::ui::main_screen_tile_on_screen>(c, depth,
			self, city.x(), city.y(), 0, 0) &&
		    city.x() != 0)
			continue;
		direct_at<main_screen_tile_to_point>(c, depth, self, city.x(), city.y(), sx.ptr(), sy.ptr());
		sy = sy.get() + 10;
		font(*self.city_font());
		const Player owner = the_players(c)[city.owner()];
		// Its name, and its civ's adjective.
		Bytes(c, name_line).at<uint8_t>(0) = 0;
		append(name_line, city.name().ptr());
		if (game.preferences() & 0x200000) {
			append(name_line, ::civ3::source_literals::str_space.ptr());
			append(name_line, ::civ3::source_literals::str_open_paren.ptr());
			append(name_line, civ3::direct_at<civ3::players::civ_adjective>(c, depth, owner));
			append(name_line, ::civ3::source_literals::str_close_paren.ptr());
		}
		// The turns it takes to grow and its production, of the player's
		// own cities or with the debug bits' 8, which a network game clears.
		bool own = city.owner() == u32(self.screen_player());
		if (!own) {
			if (civ3::direct_at<civ3::net::is_multiplayer>(c, depth)) game.debug_bits() &= ~0x0cu;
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
				const uint32_t factor = static_cast<uint32_t>(civ3::direct_at<civ3::players::food_cost_factor>(c, depth,
					owner, false));
				const auto level = [&] { return static_cast<uint32_t>(direct_at<cities::size_level>(c, depth, city)); };
				growth = static_cast<int32_t>(((level() + 1) * factor * 2 - u32(city.food()))) / surplus;
				const auto needed = static_cast<int32_t>((level() * 2 + 2) * factor - u32(city.food()));
				if (static_cast<int32_t>(u32(surplus) * u32(growth)) < needed) ++growth;
				if (growth == 0) growth = direct_at<cities::requires_improvement_to_grow>(c, depth, city) != -1 ? never : 1;
				else if (growth < 1) growth = 1;
			}
			number(name_line, growth_digits, growth);
			Bytes(c, order_line).at<uint8_t>(0) = 0;
			direct_at<cities::get_order>(c, depth, city, order.type().ptr(), order.id().ptr());
			if (order.type() == City::improvement || order.type() == City::unit) {
				append(order_line, order.type() == City::improvement
				                       ? civ3::the_scenario(c).buildings()[u32(order.id())].name().ptr()
				                       : civ3::the_scenario(c).unit_types()[u32(order.id())].name().ptr());
				append(order_line, ::civ3::source_literals::str_space.ptr());
				append(order_line, ::civ3::source_literals::str_colon.ptr());
				number(order_line, order.type() == City::improvement ? building_digits : unit_digits,
				       civ3::direct_at<civ3::cities::order_turns>(c, depth,
				    city, order.ptr().as<CityOrder>(), true));
			}
			const int32_t order_width = text_width(order_line);
			width = text_width(text_width(name_line) > order_width ? name_line : order_line);
		} else {
			width = text_width(name_line);
		}
		width += 0xc;
		if (width & 1) ++width;
		const int32_t half = width / 2;
		const bool icon = static_cast<uint8_t>(civ3::direct_at<civ3::cities::has_hud_icon>(c, depth,
			city));
		const int32_t icon_width = icon ? 0x18 : 0;
		// The tile's size by the zoom, asked anew for each, and the box's
		// edges by it: the name's left and right, its line's top, and 0x15
		// below; the size's box is 0x18 to the left, the icon's to the right.
		const auto zoomed = [&] { return the_map(c).zoomed_at(c, depth); };
		const auto w = [&] { return zoomed() ? 0x40 : 0x80; };
		const auto h = [&] { return zoomed() ? 0x20 : 0x40; };
		const auto left = [&] { return w() / 2 - half + sx.get(); };
		const auto right = [&] { return w() / 2 + half + sx.get(); };
		const auto top = [&](int32_t below) { return h() / 4 * 7 / 2 + below + sy.get(); };
		// The frame: each line's ends asked from its last coordinate back.
		const auto line = [&](auto x1, auto y1, auto x2, auto y2) {
			const int32_t b = y2(), a = x2(), d = y1();
			direct_at<engine::opengl_draw_line>(c, depth, gl, x1(), d, a, b);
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
		tint(band, civ3::direct_at<civ3::players::color>(c, depth, owner), 0x19);
		{
			const int32_t l = left(), r = right(), t = top(0xb), b = top(0x15);
			box(order_box, l, r, t, b);
		}
		tint(order_box, 0x800024a5u, 0x19);
		{
			const int32_t l = left() - 0x18, r = left(), t = top(0), b = top(0x15);
			box(size_box, l, r, t, b);
		}
		tint(size_box, civ3::direct_at<civ3::players::color>(c, depth, owner), 0x19);
		// A frame where the governor manages it [guess]: bit 0x10 the
		// production, bit 1 the citizens.
		const auto governor_frame = [&](Clip box) {
			direct_at<engine::surface_draw_frame>(c, depth, target,
				u32(box.left() - 1), u32(box.top() - 1), u32(box.right() - 1), u32(box.bottom()), white, white);
		};
		if (own) {
			if (city.governor() & 0x10) governor_frame(order_box);
			style(white);
			draw_text(order_line, order_box);
		}
		// Its size, shadowed, in the colour of its growth.
		Bytes(c, size_text).at<uint8_t>(0) = 0;
		civ3::crt::write_decimal(c, size_digits.as<char>(), city.population().size());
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
			tint(icon_box, civ3::direct_at<civ3::players::color>(c, depth, owner), 0x19);
			const int32_t y = top(2), x = right() + 2;
			civ3::direct_at<civ3::cities::draw_hud_icon>(c, depth, city, surface, x, y);
		}
		// The trade icons, above the box: the harbour's, the airport's and
		// the barracks', of the screen's player's own cities.
		const auto offset = [&](Sprite sprite) {
			return civ3::the_scenario(c).map_zoomed() ? sprite.trimmed_width() : 0;
		};
		const auto icon_at = [&](Sprite sprite, int32_t x, int32_t y) {
			direct_at<engine::sprite_draw>(c, depth, sprite, target, u32(x), u32(y), Palette::none(c));
		};
		sy = sy.get() - 10;
		if (direct_at<cities::can_trade_via_water>(c, depth, city)) {
			const int32_t off = offset(harbour_icon(c));
			icon_at(harbour_icon(c), sx.get() - off, h() + sy.get() - 0x11);
		}
		if (direct_at<cities::can_trade_via_air>(c, depth, city)) {
			const int32_t off = offset(airport_icon(c));
			const int32_t y = h() + sy.get() - 0x11;
			icon_at(airport_icon(c), off + w() + sx.get() - 0x19, y);
		}
		sy = sy.get() - 0x12;
		if (static_cast<uint8_t>(civ3::direct_at<civ3::cities::has_barracks>(c, depth, city)) &&
		    city.owner() == static_cast<uint32_t>(civ3::the_main_screen(c).screen_player().get())) {
			const int32_t off = offset(barracks_icon(c));
			const int32_t y = h() + sy.get() - 0x11;
			icon_at(barracks_icon(c), off + w() + sx.get() - 0x19, y);
		}
	}
	direct_at<engine::surface_set_style0>(c, depth, target, white, 0x80000000, 1, 1);
	font(*self.map_font());
	direct_at<engine::surface_set_clip>(c, depth, target, clip);
}

} // namespace civ3::ui

CIV3_ADAPTER(main_screen_tile_to_point, civ3::ui::main_screen_tile_to_point);
CIV3_ADAPTER(main_screen_unit_at, civ3::ui::main_screen_unit_at);
CIV3_ADAPTER(screen_shake, civ3::ui::screen_shake);
CIV3_ADAPTER(main_screen_draw_city_hud, civ3::ui::main_screen_draw_city_hud);
