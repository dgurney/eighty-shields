// The main screen's view of the map (civ3/include/civ3/ui/main_screen.h):
// where a tile is drawn, the unit the screen shows on a tile, a city's box
// on the map and the screen's shake.

#include "civ3/crt/strings.h"
#include "civ3/engine/flc.h"
#include "civ3/engine/pcx.h"
#include "civ3/game/biq/building.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/city.h"
#include "civ3/game/fighter.h"
#include "civ3/game/game.h"
#include "civ3/game/map.h"
#include "civ3/game/tile.h"
#include "civ3/game/player.h"
#include "civ3/game/unit.h"
#include "civ3/override.h"
#include "civ3/ui/main_screen.h"

CIV3_HAND_WRITTEN(rand);
CIV3_HAND_WRITTEN(is_multiplayer);
CIV3_HAND_WRITTEN(clamp_int);
CIV3_HAND_WRITTEN(unit_has_escorters);
CIV3_HAND_WRITTEN(unit_fortification_bonus);
CIV3_HAND_WRITTEN(window_shown);
CIV3_HAND_WRITTEN(game_has_debug_bit);
CIV3_HAND_WRITTEN(player_has_explored_tile);
CIV3_HAND_WRITTEN(main_screen_tile_on_screen);
CIV3_HAND_WRITTEN(player_civ_adjective);
CIV3_HAND_WRITTEN(player_food_cost_factor);
CIV3_HAND_WRITTEN(player_color);
CIV3_HAND_WRITTEN(city_get_order);
CIV3_HAND_WRITTEN(city_order_turns);
CIV3_HAND_WRITTEN(city_has_hud_icon);
CIV3_HAND_WRITTEN(city_draw_hud_icon);
CIV3_HAND_WRITTEN(city_has_barracks);
CIV3_HAND_WRITTEN(surface_set_font);
CIV3_HAND_WRITTEN(surface_set_style0);
CIV3_HAND_WRITTEN(surface_set_clip);
CIV3_HAND_WRITTEN(surface_text_width);
CIV3_HAND_WRITTEN(surface_draw_text_in_rect);
CIV3_HAND_WRITTEN(surface_draw_frame);
CIV3_HAND_WRITTEN(font_get);
CIV3_HAND_WRITTEN(sprite_draw);
CIV3_HAND_WRITTEN(opengl_init);
CIV3_HAND_WRITTEN(opengl_set_opacity);
CIV3_HAND_WRITTEN(opengl_set_color);
CIV3_HAND_WRITTEN(opengl_set_line_width);
CIV3_HAND_WRITTEN(opengl_draw_line);

namespace civ3::ui {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

bool zoomed(rc::Cpu& c) { return static_cast<uint8_t>(call_virtual(c, globals::map, Map::zoomed_slot)) != 0; }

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
		rc::wr32(c.mem, sx.addr, u32(w / 2) * (u32(dx) - 1) - u32(cx % (w2 / 2)));
	}
	{
		const int32_t h = zoomed(c) ? 0x20 : 0x40;
		const int32_t cy = self.scroll_y();
		const int32_t h2 = zoomed(c) ? 0x20 : 0x40;
		rc::wr32(c.mem, sy.addr, u32(h / 2) * (u32(dy) - 1) - u32(cy % (h2 / 2)));
	}
}

uint32_t main_screen_unit_at(rc::Cpu& c, MainScreen self, int32_t x, int32_t y, uint32_t except) {
	// The tile's next unit's slot, where the original's frame has it, 0x1c
	// below the return address; the calls go below the frame.
	constexpr uint32_t depth = 0x2c;
	const uint32_t next = c.esp - 0x1c;
	const Map map = the_map(c);
	if (x < 0 || x >= map.width() || y < 0 || y >= map.height()) return 0;
	const auto index = [&] {
		return static_cast<int32_t>((u32(map.width() >> 1) * u32(y) + ((u32(x) & 0xffff) >> 1)) & 0xffff);
	};
	// The best defender of each class: land, sea and air.
	uint32_t best[3] = {0, 0, 0};
	int32_t strength_of[3] = {0, 0, 0};
	if (direct_at<map::in_bounds>(c, depth, map, x, y)) {
		const units::Stack stack{c, next};
		for (int32_t id = stack.first(direct_at<map::tile>(c, depth, map, index()), depth); id != -1; id = stack.after()) {
			const Unit u = find_unit(the_unit_list(c), id);
			if (!u || u.addr == except) continue;
			if (direct_at<units::containing_army>(c, depth, u)) continue;
			if (u.group_move() && static_cast<uint8_t>(method_at(c, depth, civ3_unit_has_escorters, u.addr))) continue;
			// One that moves or fights [guess] is the one shown.
			if (u.unknown_24e() || u.unknown_1dc() || u.moving()) return u.addr;
			if (!direct_at<units::is_visible_to>(c, depth, u, self.screen_player(), 1u)) {
				const Game game = the_game(c);
				if (static_cast<uint8_t>(call_at(c, depth, civ3_is_multiplayer))) game.debug_bits() &= ~0x0cu;
				const int32_t a = u.animation().kind();
				if ((game.debug_bits() & 8) != 8 && a != 3 && a != 4 && a != 6) continue;
			}
			const int32_t a = u.animation().kind();
			if ((a >= 3 && a <= 6) || a == 9) return u.addr;
			if (u.addr == rc::rd32(c.mem, globals::current_unit) && u.owner() == self.screen_player() && !u.automated())
				return u.addr;
			if (u.container() != -1) continue;
			int32_t hp = direct_at<units::max_hit_points>(c, depth, u) - u.damage();
			hp = hp < 0 ? 0 : hp > 9999 ? 9999 : hp;
			// Its defence with its fortification's bonus, by its hit points.
			int32_t bonus = 0;
			const biq::UnitType type = Ptr<biq::UnitType>(c.mem, globals::scenario_unit_types)[u32(u.type())];
			if (const Unit army = direct_at<units::containing_army>(c, depth, u)) {
				bonus = static_cast<int32_t>(method_at(c, depth, civ3_unit_fortification_bonus, army.addr));
			} else if (type.unit_class() == biq::UnitType::land) {
				const Map m = the_map(c);
				const auto i = static_cast<int32_t>((u32(m.width() >> 1) * u32(u.y()) + ((u32(u.x()) & 0xffff) >> 1)) & 0xffff);
				if (!static_cast<uint8_t>(virtual_at(c, depth, direct_at<map::tile>(c, depth, m, i).addr, Tile::is_water)) &&
				    u.state() == Unit::fortified) {
					const int32_t used = u.moves_used();
					const int32_t left = direct_at<units::max_move_points>(c, depth, u) - used;
					if (static_cast<int32_t>(call_at(c, depth, civ3_clamp_int, {u32(left), 0, 9999})) > 0)
						bonus = Field<int32_t>(c.mem, globals::scenario_fortification_defence_bonus);
				}
			}
			const int32_t strength = static_cast<int32_t>(
			    u32(direct_at<units::defence_strength>(c, depth, u)) * u32(bonus + 100) * u32(hp)) / 100;
			const int32_t cls = type.unit_class();
			if (cls < 0 || cls > 2) continue;
			if (direct_at<fighter::prefer_defender>(c, depth, Fighter(c, globals::fighter), u, strength,
			                                         Unit(c, best[cls]), strength_of[cls], false)) {
				strength_of[cls] = strength;
				best[cls] = u.addr;
			}
		}
	}
	const uint32_t land = best[0], sea = best[1], air = best[2];
	if (static_cast<uint8_t>(virtual_at(c, depth, direct_at<map::tile>(c, depth, map, index()).addr, Tile::is_water)))
		return sea ? sea : air ? air : land;
	return land ? land : sea ? sea : air;
}

void screen_shake(rc::Cpu& c) {
	// Each axis's shake drawn anew one call, turned round the next, so that
	// the screen goes back.
	const auto axis = [&](uint32_t offset, uint32_t flip) {
		Field<int32_t> v(c.mem, offset);
		if (Field<uint8_t>(c.mem, flip)) v = -v.get();
		else v = static_cast<int32_t>(call(c, civ3_rand)) % 4 - 2;
	};
	axis(globals::shake_x, globals::shake_x_back);
	axis(globals::shake_y, globals::shake_y_back);
	const int32_t w = Field<int32_t>(c.mem, globals::screen_width), h = Field<int32_t>(c.mem, globals::screen_height);
	// The surface's picture drawn on itself, moved, through its DC: the main
	// screen's, then the window's [guess].
	const auto blit = [&](uint32_t jgl) {
		const uint32_t from = call_virtual(c, jgl, 0x28);
		const uint32_t to = call_virtual(c, jgl, 0x28);
		call_import(c, imports::StretchBlt,
		            {to, u32(Field<int32_t>(c.mem, globals::shake_x)), u32(Field<int32_t>(c.mem, globals::shake_y)),
		             u32(w), u32(h), from, 0, 0, u32(w), u32(h), 0xcc0020});
	};
	blit(rc::rd32(c.mem, globals::main_screen + Form::surface_at + 4));
	blit(Form(c, globals::turn_window).surface().jgl_surface());
	Field<uint8_t>(c.mem, globals::shake_x_back) = !Field<uint8_t>(c.mem, globals::shake_x_back);
	Field<uint8_t>(c.mem, globals::shake_y_back) = !Field<uint8_t>(c.mem, globals::shake_y_back);
}

void main_screen_draw_city_hud(rc::Cpu& c, MainScreen self, uint32_t surface) {
	// The original's frame, whose boxes, texts, numbers' digits, order and
	// the tile's place on the screen go to the calls; they go below it.
	constexpr uint32_t depth = 0x418;
	const uint32_t frame = c.esp - depth;
	const uint32_t sy_at = frame + 0x10, sx_at = frame + 0x14, order = frame + 0x3c;
	const uint32_t size_box = frame + 0x44, order_box = frame + 0x54, name_box = frame + 0x78;
	const uint32_t icon_box = frame + 0x88, band = frame + 0x98, size_text = frame + 0xa8, clip = frame + 0xc8;
	const uint32_t order_line = frame + 0xd8, name_line = frame + 0x1d8;
	const uint32_t building_digits = frame + 0x2d8, unit_digits = frame + 0x328, size_digits = frame + 0x378;
	const uint32_t growth_digits = frame + 0x3c8;
	constexpr int32_t never = 9999;
	if (!surface) surface = self.addr ? self.addr + Form::surface_at : 0;
	if (method_at(c, depth, civ3_window_shown, globals::advisors)) return;
	const auto jgl_surface = [&] { return rc::rd32(c.mem, surface + 4); };
	if (const uint32_t j = jgl_surface()) virtual_at(c, depth, j, jgl_surface::get_clip, {clip});
	if (const uint32_t j = jgl_surface()) virtual_at(c, depth, j, jgl_surface::reset_clip);
	const uint32_t gl = globals::opengl_renderer;
	method_at(c, depth, civ3_opengl_init, gl, {surface});
	method_at(c, depth, civ3_opengl_set_opacity, gl, {0xff});
	const auto rgb565 = [&] {
		return virtual_at(c, depth, rc::rd32(c.mem, globals::jgl), jgl_object::is_rgb565) == 1;
	};
	rgb565();
	method_at(c, depth, civ3_opengl_set_color, gl, {0x80000000});
	method_at(c, depth, civ3_opengl_set_line_width, gl, {1});
	const auto white = [&] { return rgb565() ? 0x8000ffffu : 0x80007fffu; };
	const auto style = [&](uint32_t color) { method_at(c, depth, civ3_surface_set_style0, surface, {color, 0xffffffff, 2, 2}); };
	const auto font = [&](uint32_t f) { method_at(c, depth, civ3_surface_set_font, surface, {f, 0, 0, 0}); };
	const auto shadow_font = [&](uint32_t shadow) { font(call_at(c, depth, civ3_font_get, {0x10, shadow, 0})); };
	const auto text_width = [&](uint32_t text) {
		return static_cast<int32_t>(method_at(c, depth, civ3_surface_text_width, surface, {text}));
	};
	const auto draw_text = [&](uint32_t text, uint32_t box) {
		method_at(c, depth, civ3_surface_draw_text_in_rect, surface,
		          {text, box, u32(static_cast<int32_t>(std::strlen(ptr(c, text))))});
	};
	const auto tint = [&](uint32_t box, uint32_t color, uint32_t percent) {
		if (const uint32_t j = jgl_surface()) virtual_at(c, depth, j, jgl_surface::tint, {box, color, percent});
	};
	const auto append = [&](uint32_t to, uint32_t text) { copy_str(c, to + u32(std::strlen(ptr(c, to))), text); };
	const auto number = [&](uint32_t to, uint32_t digits, int32_t v) {
		if (v == never) {
			append(to, globals::str_dash_dash);
		} else {
			civ3::crt::write_decimal(c, digits, v);
			append(to, digits);
		}
	};
	const Game game = the_game(c);
	const IdList cities = the_city_list(c);
	for (int32_t i = 0; i <= cities.last(); ++i) {
		const City city = find_city(cities, i);
		if (!city) continue;
		if (!static_cast<uint8_t>(method_at(c, depth, civ3_game_has_debug_bit, game.addr, {8})) &&
		    !static_cast<uint8_t>(method_at(c, depth, civ3_player_has_explored_tile,
		                                    the_players(c)[u32(self.screen_player()) & 0xff].addr,
		                                    {u32(city.x()), u32(city.y())})))
			continue;
		if (!static_cast<uint8_t>(method_at(c, depth, civ3_main_screen_tile_on_screen, self.addr,
		                                    {u32(city.x()), u32(city.y()), 0, 0})) &&
		    city.x() != 0)
			continue;
		direct_at<main_screen_tile_to_point>(c, depth, self, city.x(), city.y(), gaddr<int32_t>(sx_at),
		                                     gaddr<int32_t>(sy_at));
		Field<int32_t> sx(c.mem, sx_at), sy(c.mem, sy_at);
		sy = sy.get() + 10;
		font(self.city_font());
		const Player owner = the_players(c)[city.owner()];
		// Its name, and its civ's adjective.
		rc::wr8(c.mem, name_line, 0);
		append(name_line, city.name().addr);
		if (game.preferences() & 0x200000) {
			append(name_line, globals::str_space);
			append(name_line, globals::str_open_paren);
			append(name_line, method_at(c, depth, civ3_player_civ_adjective, owner.addr));
			append(name_line, globals::str_close_paren);
		}
		// The turns it takes to grow and its production, of the player's
		// own cities or with the debug bits' 8, which a network game clears.
		bool own = city.owner() == u32(self.screen_player());
		if (!own) {
			if (static_cast<uint8_t>(call_at(c, depth, civ3_is_multiplayer))) game.debug_bits() &= ~0x0cu;
			own = (game.debug_bits() & 8) == 8;
		}
		int32_t growth = 0;
		int32_t width;
		if (own) {
			append(name_line, globals::str_space);
			append(name_line, globals::str_colon);
			const int32_t surplus = city.yields()[City::food_surplus];
			if (surplus <= 0) {
				growth = never;
			} else {
				const uint32_t factor = method_at(c, depth, civ3_player_food_cost_factor, owner.addr, {0});
				const auto level = [&] { return static_cast<uint32_t>(direct_at<cities::size_level>(c, depth, city)); };
				growth = static_cast<int32_t>(((level() + 1) * factor * 2 - u32(city.food()))) / surplus;
				const auto needed = static_cast<int32_t>((level() * 2 + 2) * factor - u32(city.food()));
				if (static_cast<int32_t>(u32(surplus) * u32(growth)) < needed) ++growth;
				if (growth == 0) growth = direct_at<cities::requires_improvement_to_grow>(c, depth, city) != -1 ? never : 1;
				else if (growth < 1) growth = 1;
			}
			number(name_line, growth_digits, growth);
			rc::wr8(c.mem, order_line, 0);
			method_at(c, depth, civ3_city_get_order, city.addr, {order + 4, order});
			const CityOrder o(c, order);
			if (o.type() == City::improvement || o.type() == City::unit) {
				append(order_line, o.type() == City::improvement
				                       ? Ptr<biq::Building>(c.mem, globals::scenario_buildings)[u32(o.id())].name().addr
				                       : Ptr<biq::UnitType>(c.mem, globals::scenario_unit_types)[u32(o.id())].name().addr);
				append(order_line, globals::str_space);
				append(order_line, globals::str_colon);
				number(order_line, o.type() == City::improvement ? building_digits : unit_digits,
				       static_cast<int32_t>(method_at(c, depth, civ3_city_order_turns, city.addr, {order, 1})));
			}
			const int32_t order_width = text_width(order_line);
			width = text_width(text_width(name_line) > order_width ? name_line : order_line);
		} else {
			width = text_width(name_line);
		}
		width += 0xc;
		if (width & 1) ++width;
		const int32_t half = width / 2;
		const bool icon = static_cast<uint8_t>(method_at(c, depth, civ3_city_has_hud_icon, city.addr));
		const int32_t icon_width = icon ? 0x18 : 0;
		// The tile's size by the zoom, asked anew for each, and the box's
		// edges by it: the name's left and right, its line's top, and 0x15
		// below; the size's box is 0x18 to the left, the icon's to the right.
		const auto zoomed = [&] { return static_cast<uint8_t>(virtual_at(c, depth, globals::map, Map::zoomed_slot)) != 0; };
		const auto w = [&] { return zoomed() ? 0x40 : 0x80; };
		const auto h = [&] { return zoomed() ? 0x20 : 0x40; };
		const auto left = [&] { return w() / 2 - half + sx.get(); };
		const auto right = [&] { return w() / 2 + half + sx.get(); };
		const auto top = [&](int32_t below) { return h() / 4 * 7 / 2 + below + sy.get(); };
		// The frame: each line's ends asked from its last coordinate back.
		const auto line = [&](auto x1, auto y1, auto x2, auto y2) {
			const int32_t b = y2(), a = x2(), d = y1();
			method_at(c, depth, civ3_opengl_draw_line, gl, {u32(x1()), u32(d), u32(a), u32(b)});
		};
		const auto outer_left = [&] { return left() - 0x18; };
		const auto outer_right = [&] { return right() + icon_width; };
		const auto line_top = [&] { return top(0); };
		const auto line_bottom = [&] { return top(0x15); };
		line(outer_left, line_top, outer_right, line_top);
		line(outer_left, line_top, outer_left, line_bottom);
		line(outer_right, line_top, outer_right, line_bottom);
		line(outer_left, line_bottom, outer_right, line_bottom);
		const auto box = [&](uint32_t at, int32_t l, int32_t r, int32_t t, int32_t bottom) {
			rc::wr32(c.mem, at, u32(l));
			rc::wr32(c.mem, at + 8, u32(r));
			rc::wr32(c.mem, at + 4, u32(t));
			rc::wr32(c.mem, at + 0xc, u32(bottom));
		};
		const auto at = [&](uint32_t b, uint32_t k) { return static_cast<int32_t>(rc::rd32(c.mem, b + 4 * k)); };
		// The name on black, over a band of the owner's colour and the
		// production's box.
		{
			const int32_t l = left(), r = right(), t = top(0), b = top(0xa);
			box(name_box, l, r, t, b);
		}
		style(white());
		rgb565();
		tint(name_box, 0x80000000, 0x32);
		draw_text(name_line, name_box);
		{
			const int32_t l = left(), r = right(), t = top(0xa), b = top(0xb);
			box(band, l, r, t, b);
		}
		tint(band, method_at(c, depth, civ3_player_color, owner.addr), 0x19);
		{
			const int32_t l = left(), r = right(), t = top(0xb), b = top(0x15);
			box(order_box, l, r, t, b);
		}
		tint(order_box, rgb565() ? 0x80004945u : 0x800024a5u, 0x19);
		{
			const int32_t l = left() - 0x18, r = left(), t = top(0), b = top(0x15);
			box(size_box, l, r, t, b);
		}
		tint(size_box, method_at(c, depth, civ3_player_color, owner.addr), 0x19);
		// A frame where the governor manages it [guess]: bit 0x10 the
		// production, bit 1 the citizens.
		const auto governor_frame = [&](uint32_t b) {
			const uint32_t color = white();
			method_at(c, depth, civ3_surface_draw_frame, surface,
			          {u32(at(b, 0) - 1), u32(at(b, 1) - 1), u32(at(b, 2) - 1), u32(at(b, 3)), color, color});
		};
		if (own) {
			if (city.governor() & 0x10) governor_frame(order_box);
			style(white());
			draw_text(order_line, order_box);
		}
		// Its size, shadowed, in the colour of its growth.
		rc::wr8(c.mem, size_text, 0);
		civ3::crt::write_decimal(c, size_digits, city.population().size());
		append(size_text, size_digits);
		if (game.preferences() & 0x2000000) {
			shadow_font(1);
			rgb565();
			style(0x80000000);
			draw_text(size_text, size_box);
		}
		shadow_font(0);
		if (own) {
			if (city.governor() & 1) governor_frame(size_box);
			if (growth != never) style(white());
			else if (city.yields()[City::food_surplus] < 0) style(rgb565() ? 0x8000f800u : 0x80007c00u);
			else style(rgb565() ? 0x8000ffe0u : 0x80007fe0u);
		} else {
			style(white());
		}
		draw_text(size_text, size_box);
		if (icon) {
			{
				const int32_t l = right(), r = right() + 0x18, t = top(0), b = top(0x15);
				box(icon_box, l, r, t, b);
			}
			tint(icon_box, method_at(c, depth, civ3_player_color, owner.addr), 0x19);
			const int32_t y = top(2), x = right() + 2;
			method_at(c, depth, civ3_city_draw_hud_icon, city.addr, {surface, u32(x), u32(y)});
		}
		// The trade icons, above the box: the harbour's, the airport's and
		// the barracks', of the screen's player's own cities.
		const auto offset = [&](uint32_t sprite) {
			return Field<uint8_t>(c.mem, globals::map_zoomed) ? Sprite(c, sprite).trimmed_width() : 0;
		};
		const auto icon_at = [&](uint32_t sprite, int32_t x, int32_t y) {
			method_at(c, depth, civ3_sprite_draw, sprite, {surface, u32(x), u32(y), 0});
		};
		sy = sy.get() - 10;
		if (direct_at<cities::can_trade_via_water>(c, depth, city)) {
			const int32_t off = offset(globals::harbour_icon);
			icon_at(globals::harbour_icon, sx.get() - off, h() + sy.get() - 0x11);
		}
		if (direct_at<cities::can_trade_via_air>(c, depth, city)) {
			const int32_t off = offset(globals::airport_icon);
			const int32_t y = h() + sy.get() - 0x11;
			icon_at(globals::airport_icon, off + w() + sx.get() - 0x19, y);
		}
		sy = sy.get() - 0x12;
		if (static_cast<uint8_t>(method_at(c, depth, civ3_city_has_barracks, city.addr)) &&
		    city.owner() == rc::rd32(c.mem, globals::screen_player)) {
			const int32_t off = offset(globals::barracks_icon);
			const int32_t y = h() + sy.get() - 0x11;
			icon_at(globals::barracks_icon, off + w() + sx.get() - 0x19, y);
		}
	}
	rgb565();
	method_at(c, depth, civ3_surface_set_style0, surface, {white(), 0x80000000, 1, 1});
	font(self.map_font());
	method_at(c, depth, civ3_surface_set_clip, surface, {clip});
}

} // namespace civ3::ui

CIV3_ADAPTER(main_screen_tile_to_point, civ3::ui::main_screen_tile_to_point);
CIV3_ADAPTER(main_screen_unit_at, civ3::ui::main_screen_unit_at);
CIV3_ADAPTER(screen_shake, civ3::ui::screen_shake);
CIV3_ADAPTER(main_screen_draw_city_hud, civ3::ui::main_screen_draw_city_hud);
