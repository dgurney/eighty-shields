// The city screen (civ3/include/civ3/ui/city_form.h, docs/re/interface.md,
// "The city screen").

#include "civ3/game/biq/building.h"
#include "civ3/game/biq/resource.h"
#include "civ3/game/labels.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/game.h"
#include "civ3/game/unit.h"
#include "civ3/crt/runtime.h"
#include "civ3/engine/pcx.h"
#include "civ3/game/paths.h"
#include "civ3/game/scenario.h"

#include <strings.h>

#include <cstring>
#include <utility>
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/override.h"
#include "civ3/ui/city_form.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/main_screen.h"

CIV3_RECOMPILED(city_form_list_refresh);
CIV3_RECOMPILED(scenario_unit_art_path);
CIV3_RECOMPILED(unit_art_load_animation);
CIV3_RECOMPILED(map_draw_tile_yields);
CIV3_RECOMPILED(sprite_draw);
CIV3_RECOMPILED(map_neighbor_index);
CIV3_RECOMPILED(surface_draw_line);
CIV3_HAND_WRITTEN(clamp_int);
CIV3_HAND_WRITTEN(window_shown);
CIV3_RECOMPILED(city_form_load_improvement_art);
CIV3_RECOMPILED(surface_width);
CIV3_RECOMPILED(city_tourism);
CIV3_RECOMPILED(culture_building_points);
CIV3_RECOMPILED(player_improvement_cost);
CIV3_RECOMPILED(player_unit_cost);
CIV3_HAND_WRITTEN(_itoa);
CIV3_HAND_WRITTEN(is_multiplayer);
CIV3_HAND_WRITTEN(window_close);
CIV3_RECOMPILED(game_has_debug_bit);
CIV3_RECOMPILED(city_form_center);
CIV3_RECOMPILED(window_set_state);
CIV3_RECOMPILED(advisors_can_close);
CIV3_RECOMPILED(message_log_reset);
CIV3_RECOMPILED(main_screen_center_on);
CIV3_RECOMPILED(city_can_draft);
CIV3_RECOMPILED(animator_run);
CIV3_RECOMPILED(city_draw_citizens);
CIV3_RECOMPILED(tutorial_step);
CIV3_RECOMPILED(close_popups);
CIV3_HAND_WRITTEN(toupper);
CIV3_HAND_WRITTEN(tolower);
CIV3_HAND_WRITTEN(get_popup_form);
CIV3_HAND_WRITTEN(popup_show);
CIV3_RECOMPILED(tooltip_hide);
CIV3_RECOMPILED(play_sound_effect);
CIV3_RECOMPILED(city_form_close);
CIV3_RECOMPILED(city_form_previous_city);
CIV3_RECOMPILED(city_form_next_city);
CIV3_RECOMPILED(city_form_queue_set);
CIV3_RECOMPILED(mp_send_clear_queue);
CIV3_RECOMPILED(governor_open);
CIV3_RECOMPILED(city_can_build_unit);
CIV3_RECOMPILED(city_can_build_improvement);
CIV3_RECOMPILED(city_order_cost);
CIV3_RECOMPILED(city_add_population);
CIV3_RECOMPILED(popup_add_choice);
CIV3_RECOMPILED(city_hurry);
CIV3_RECOMPILED(region_map_at);
CIV3_RECOMPILED(window_set_cursor_image);
CIV3_RECOMPILED(window_set_cursor);
CIV3_RECOMPILED(sounds_on);
CIV3_RECOMPILED(play_named_sound);
CIV3_RECOMPILED(city_citizen_at);
CIV3_RECOMPILED(id_list_object);
CIV3_RECOMPILED(window_draw_cursor);
CIV3_RECOMPILED(city_form_citizen_tip);
CIV3_RECOMPILED(city_form_draw_highlighted_yields);
CIV3_RECOMPILED(city_form_hover_lists);
CIV3_RECOMPILED(city_form_list_row_at);
CIV3_RECOMPILED(count_units_at);
CIV3_RECOMPILED(window_invalidate);
CIV3_RECOMPILED(window_show_tip);
CIV3_RECOMPILED(resource_is_luxury);
CIV3_RECOMPILED(city_has_resource);
CIV3_RECOMPILED(font_get);
CIV3_RECOMPILED(surface_set_font);
CIV3_RECOMPILED(surface_text_width);
CIV3_HAND_WRITTEN(surface_construct);
CIV3_HAND_WRITTEN(surface_destruct);
CIV3_HAND_WRITTEN(surface_release);
CIV3_HAND_WRITTEN(surface_init);
CIV3_HAND_WRITTEN(pcx_read);
CIV3_RECOMPILED(sprite_from_surface);
CIV3_RECOMPILED(text_buffer_check_ptr);
CIV3_HAND_WRITTEN(text_reader_construct);
CIV3_RECOMPILED(text_reader_init);
CIV3_HAND_WRITTEN(text_reader_open);
CIV3_HAND_WRITTEN(text_reader_read_line);
CIV3_RECOMPILED(text_reader_base_destruct);
CIV3_RECOMPILED(region_map_add);
CIV3_RECOMPILED(player_food_cost_factor);
CIV3_RECOMPILED(city_size_level);
CIV3_RECOMPILED(surface_set_style0);
CIV3_RECOMPILED(surface_draw_text);
CIV3_RECOMPILED(window_fill_rect);
CIV3_RECOMPILED(city_form_draw_header);
CIV3_RECOMPILED(city_form_fill_improvements);
CIV3_RECOMPILED(format_text);
CIV3_RECOMPILED(surface_draw_text_fit);
CIV3_RECOMPILED(city_draw_production_income_icons);
CIV3_RECOMPILED(city_count_improvements_with_flag);
CIV3_RECOMPILED(city_form_draw_stock);
CIV3_RECOMPILED(surface_draw_text_right);
CIV3_RECOMPILED(city_form_draw_luxuries);
CIV3_RECOMPILED(resource_is_strategic);
CIV3_RECOMPILED(map_resource_sprite);
CIV3_RECOMPILED(surface_draw_text_centered);
CIV3_RECOMPILED(city_draw_units);
CIV3_RECOMPILED(scroll_bar_set_range);
CIV3_RECOMPILED(scroll_bar_set_position);
CIV3_RECOMPILED(city_form_draw_production_art);
CIV3_RECOMPILED(surface_draw_text_centered_in);
CIV3_RECOMPILED(city_shields_toward_order);

namespace civ3::ui {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

// The surface the screen draws on, its window's.
uint32_t surface_of(CityForm self) { return self.addr ? self.addr + Form::surface_at : 0; }

} // namespace

// The unit's animation of its owner's era that the screen shows while the
// city builds the unit.
void load_unit_animation(rc::Cpu& c, CityForm self) {
	const City city(c, self.city());
	rc::wr8(c.mem, globals::temp_str, 0);
	const uint32_t owner = city.owner();
	method_at(c, 0, civ3_scenario_unit_art_path, globals::scenario,
	          {u32(city.order().id()), rc::rd32(c.mem, globals::players_era + owner * sizeof(PlayerLayout)),
	           globals::temp_str, owner});
	method_at(c, 0, civ3_unit_art_load_animation, globals::unit_art,
	          {globals::temp_str, self.addr + CityForm::unit_animation_at, u32(City(c, self.city()).owner()),
	           0xffffffff, 0xffffffff, 0});
}

void city_form_refresh(rc::Cpu& c, CityForm self) {
	method_at(c, 0, civ3_city_form_list_refresh, self.addr + CityForm::production_list_at);
	if (City(c, self.city()).order().type() == City::unit) load_unit_animation(c, self);
	call_virtual(c, self.addr, CityForm::redraw_slot);
}

void city_form_draw_yields(rc::Cpu& c, CityForm self) {
	// The city's place on the screen and the neighbour's offset, where the
	// original's frame has them; the calls go below it.
	constexpr uint32_t depth = 0x30;
	const uint32_t sx_at = c.esp - 0x18, sy_at = c.esp - 0x10, dx_at = c.esp - 0x1c, dy_at = c.esp - 0x14;
	const auto city = [&] { return City(c, self.city()); };
	const auto zoomed = [&] { return static_cast<uint8_t>(virtual_at(c, depth, globals::map, Map::zoomed_slot)) != 0; };
	const auto w = [&] { return zoomed() ? 0x40 : 0x80; };
	const auto h = [&] { return zoomed() ? 0x20 : 0x40; };
	const Map map = the_map(c);
	direct_at<main_screen_tile_to_point>(c, depth, MainScreen(c, globals::main_screen), city().x(), city().y(),
	                                     gaddr<int32_t>(sx_at), gaddr<int32_t>(sy_at));
	Field<int32_t> sx(c.mem, sx_at), sy(c.mem, sy_at), dx(c.mem, dx_at), dy(c.mem, dy_at);
	sx = sx.get() + w() / 2;
	sy = sy.get() + h() / 2;
	for (int32_t k = 0; k < 21; ++k) {
		direct_at<map::neighbor_offset>(c, depth, k, gaddr<int32_t>(dx_at), gaddr<int32_t>(dy_at));
		const int32_t x = direct_at<map::wrap_x>(c, depth, map, city().x() + dx.get());
		const int32_t y = direct_at<map::wrap_y>(c, depth, map, city().y() + dy.get());
		if (x < 0 || x >= map.width() || y < 0 || y >= map.height()) continue;
		const auto index = [&] {
			return static_cast<int32_t>((u32(map.width() >> 1) * u32(y) + ((u32(x) & 0xffff) >> 1)) & 0xffff);
		};
		const auto tile = [&] { return direct_at<map::tile>(c, depth, map, index()); };
		const uint32_t owner = city().owner();
		if (!(tile().explored() & (1u << (player(c, owner).id() & 31)))) continue;
		if (static_cast<uint8_t>(virtual_at(c, depth, tile().addr, Tile::get_territory)) != city().owner()) continue;
		direct_at<map::neighbor_offset>(c, depth, k, gaddr<int32_t>(dx_at), gaddr<int32_t>(dy_at));
		const int32_t px = w() / 2 * dx.get() + sx.get();
		const int32_t py = h() / 2 * dy.get() + sy.get();
		if (tile().city_area() == -1) continue;
		if (tile().city_area() == city().id()) {
			method_at(c, depth, civ3_map_draw_tile_yields, globals::map,
			          {surface_of(self), u32(x), u32(y), u32(px), u32(py), city().owner(), 0});
		} else {
			// Worked by another city.
			const int32_t th = h(), tw = w();
			method_at(c, depth, civ3_sprite_draw, globals::worked_elsewhere_sprite,
			          {surface_of(self), u32(px - tw / 2), u32(py - th / 2), 0});
		}
	}
}

void city_form_draw_border(rc::Cpu& c, CityForm self) {
	// The neighbour's offset and the tile's place on the screen, where the
	// original's frame has them; the calls go below it.
	constexpr uint32_t depth = 0x2c;
	const uint32_t dx_at = c.esp - 0xc, dy_at = c.esp - 8, sx_at = c.esp - 0x18, sy_at = c.esp - 0x1c;
	const auto city = [&] { return City(c, self.city()); };
	const auto zoomed = [&] { return static_cast<uint8_t>(virtual_at(c, depth, globals::map, Map::zoomed_slot)) != 0; };
	const auto w = [&] { return zoomed() ? 0x40 : 0x80; };
	const auto h = [&] { return zoomed() ? 0x20 : 0x40; };
	const Map map = the_map(c);
	const auto on_map = [&](int32_t x, int32_t y) { return x >= 0 && x < map.width() && y >= 0 && y < map.height(); };
	Field<int32_t> sx(c.mem, sx_at), sy(c.mem, sy_at), dx(c.mem, dx_at), dy(c.mem, dy_at);
	for (int32_t k = 0; k < 21; ++k) {
		direct_at<map::neighbor_offset>(c, depth, k, gaddr<int32_t>(dx_at), gaddr<int32_t>(dy_at));
		const int32_t x = direct_at<map::wrap_x>(c, depth, map, city().x() + dx.get());
		const int32_t y = direct_at<map::wrap_y>(c, depth, map, city().y() + dy.get());
		if (!on_map(x, y)) continue;
		const int32_t index = static_cast<int32_t>((u32(map.width() >> 1) * u32(y) + ((u32(x) & 0xffff) >> 1)) & 0xffff);
		const Tile t = direct_at<map::tile>(c, depth, map, index);
		if (static_cast<uint8_t>(virtual_at(c, depth, t.addr, Tile::get_territory)) != city().owner()) continue;
		// A line toward each diagonal neighbour that the city does not
		// control (off its 21 tiles or not its own), which outlines its area.
		for (uint32_t j = 0; j < 4; ++j) {
			const int32_t ox = Field<int32_t>(c.mem, globals::diagonal_dx + 4 * j);
			const int32_t oy = Field<int32_t>(c.mem, globals::diagonal_dy + 4 * j);
			const int32_t nx = direct_at<map::wrap_x>(c, depth, map, x + ox);
			const int32_t ny = direct_at<map::wrap_y>(c, depth, map, y + oy);
			if (!on_map(nx, ny)) continue;
			const auto n = static_cast<int32_t>(method_at(c, depth, civ3_map_neighbor_index, globals::map,
			                                              {u32(city().x()), u32(city().y()), u32(nx), u32(ny), 21}));
			if (n != -1 && direct_at<cities::controls_tile>(c, depth, city(), n, false)) continue;
			direct_at<main_screen_tile_to_point>(c, depth, MainScreen(c, globals::main_screen), x, y,
			                                     gaddr<int32_t>(sx_at), gaddr<int32_t>(sy_at));
			sx = sx.get() + w() / 2;
			sy = sy.get() + h() / 2;
			const uint32_t color = virtual_at(c, depth, rc::rd32(c.mem, globals::jgl), 0xb4) == 1 ? 0x8000ffffu : 0x80007fffu;
			const int32_t th = h(), tw = w();
			method_at(c, depth, civ3_surface_draw_line, self.addr + Form::surface_at,
			          {u32(sx.get() + tw / 2 * ox), u32(sy.get()), u32(sx.get()), u32(sy.get() + th / 2 * oy), color});
		}
	}
}

void city_form_draw_food(rc::Cpu& c, CityForm self) {
	const auto city = [&] { return City(c, self.city()); };
	const auto width = [&](uint32_t sprite) { return static_cast<int32_t>(rc::rd32(c.mem, sprite + 0x18)); };
	const auto height = [&](uint32_t sprite) { return static_cast<int32_t>(rc::rd32(c.mem, sprite + 0x1c)); };
	const auto draw = [&](uint32_t sprite, int32_t x, int32_t y) {
		call_method(c, civ3_sprite_draw, sprite, {surface_of(self), u32(x), u32(y), 0});
	};
	// The food eaten, from the left.
	{
		const uint32_t icon = self.eaten_icon().addr;
		const auto box = self.eaten_box();
		const int32_t room = box[2] - box[0], w = width(icon), n = city().yields()[0];
		int32_t step = w;
		if (n > 1 && static_cast<int32_t>(u32(n) * u32(w)) > room)
			step = static_cast<int32_t>(call(c, civ3_clamp_int, {u32((room - w) / (n - 1)), 1, u32(w)}));
		for (int32_t k = 0, at = 0; k < city().yields()[0]; ++k, at += step)
			draw(icon, box[0] + at, ((box[3] - box[1]) >> 1) - (height(icon) >> 1) + box[1]);
	}
	// The surplus, from the right.
	{
		const uint32_t icon = self.surplus_icon().addr;
		const auto box = self.surplus_box();
		const int32_t y = ((box[3] - box[1]) >> 1) - (height(icon) >> 1) - 1;
		const int32_t room = box[2] - box[0], w = width(icon), n = city().yields()[City::food_surplus];
		int32_t step = w;
		if (n > 1 && static_cast<int32_t>(u32(n) * u32(w)) > room) {
			const int32_t v = (room - w) / (n - 1);
			step = w < 1 || v < 1 ? 1 : v > w ? w : v;
		}
		for (int32_t k = 0, at = 0; k < city().yields()[City::food_surplus]; ++k, at += step)
			draw(icon, box[2] - at - width(icon), box[1] + y);
	}
}

void city_form_draw_improvement_icons(rc::Cpu& c, uint32_t list, int32_t building, uint32_t, int32_t x,
                                      int32_t y) {
	const uint32_t form = globals::city_form;
	call_method(c, civ3_city_form_load_improvement_art, form);
	const uint32_t icon = rc::rd32(c.mem, globals::building_icons) + u32(building) * 0x2c;
	if (!call_method(c, civ3_window_shown, form)) return;
	const uint32_t surface = list ? list + Form::surface_at : 0;
	const auto field = [&](uint32_t at) { return static_cast<int32_t>(rc::rd32(c.mem, at)); };
	const auto draw = [&](uint32_t sprite, int32_t px, int32_t py) {
		call_method(c, civ3_sprite_draw, sprite, {surface, u32(px), u32(py), 0});
	};
	draw(icon, x, y);
	const int32_t icon_width = field(icon + 0x18);
	const auto room = static_cast<int32_t>(call_method(c, civ3_surface_width, list + Form::surface_at));
	const int32_t quarter = (room - 10 - icon_width) / 4;
	const auto middle = [&] { return field(icon + 0x1c) / 2 + y; };
	const City city(c, rc::rd32(c.mem, globals::city_form_city));
	const Player owner = player(c, city.owner());
	// A group of n small icons from `at` to `end`, each its width apart or
	// squeezed together to fit (its width at its 0x10, its height above
	// the middle at its 0x24): the first two clamped by clamp_int, the rest
	// at least 1 even where the icon is narrower.
	int32_t at = x + field(icon + 0x18) - 2, end = at + quarter, step = 0;
	const auto group = [&](uint32_t sprite, int32_t n, int32_t from, bool clamp_call, int32_t mid) {
		const int32_t w = field(sprite + 0x10), room_left = end - from;
		step = w;
		if (n > 1 && static_cast<int32_t>(u32(w) * u32(n)) > room_left) {
			const int32_t v = (room_left - w) / (n - 1);
			step = clamp_call ? static_cast<int32_t>(call(c, civ3_clamp_int, {u32(v), 1, u32(w)}))
			                  : w < 1 || v < 1 ? 1 : v > w ? w : v;
		}
		for (int32_t k = n; k > 0; --k, at += step) draw(sprite, at, mid - field(sprite + 0x24));
	};
	{
		const int32_t mid = middle();
		group(globals::maintenance_icon, direct<cities::improvement_maintenance>(c, city, building), at, true, mid);
	}
	// The second group goes on from the first's end, a step on, where it
	// has icons.
	{
		const int32_t from = end + 1;
		end = from + quarter;
		const int32_t mid = middle();
		const auto n = static_cast<int32_t>(call_method(c, civ3_city_tourism, city.addr, {u32(building)}));
		if (n > 0) {
			at += step;
			group(globals::tourism_icon, n, from, true, mid);
		}
	}
	{
		at = end + 1;
		end = at + quarter;
		const int32_t mid = middle();
		const auto n = static_cast<int32_t>(
		    call_method(c, civ3_culture_building_points, owner.culture().addr, {u32(building), city.addr}));
		group(globals::culture_icon, n, at, false, mid);
	}
	const biq::Building b = Ptr<biq::Building>(c.mem, globals::scenario_buildings)[u32(building)];
	if (b.characteristics() & 4) {
		if (b.required_government() != -1 && b.required_government() != owner.government()) return;
		if (b.obsolete_by() != -1 && direct<players::has_tech>(c, owner, b.obsolete_by())) return;
	}
	at = end + 1;
	end = at + quarter;
	const int32_t mid = middle();
	int32_t happy = b.happy();
	if (direct<players::has_wonder_doubling_happiness_of>(c, owner, building)) happy *= 2;
	group(globals::happy_icon, happy, at, false, mid);
}

void city_form_print_production(rc::Cpu& c, CityForm self, gaddr<char> out, uint32_t) {
	// The turns' digits, where the original's frame has them; the calls go
	// below it.
	constexpr uint32_t depth = 0x60;
	const uint32_t digits = c.esp - 0x4c;
	const uint32_t temp = globals::temp_str;
	const auto append = [&](uint32_t text) { copy_str(c, temp + u32(std::strlen(ptr(c, temp))), text); };
	rc::wr8(c.mem, temp, 0);
	const City city(c, self.city());
	const int32_t type = city.order().type(), id = city.order().id();
	if (type == City::improvement) {
		method_at(c, depth, civ3_player_improvement_cost, player(c, city.owner()).addr, {u32(id), 0});
		append(Ptr<biq::Building>(c.mem, globals::scenario_buildings)[u32(id)].name().addr);
	} else if (type == City::unit) {
		method_at(c, depth, civ3_player_unit_cost, player(c, city.owner()).addr, {u32(id), 0});
		append(Ptr<biq::UnitType>(c.mem, globals::scenario_unit_types)[u32(id)].name().addr);
	}
	copy_str(c, out.addr, temp);
	rc::wr8(c.mem, temp, 0);
	append(rc::rd32(c.mem, self.addr + CityForm::turns_text_at));
	append(globals::str_space);
	const auto turns = [&] { return direct_at<cities::turns_to_build>(c, depth, City(c, self.city()), type, id, true); };
	call_at(c, depth, civ3__itoa, {u32(turns()), digits, 10});
	append(digits);
	append(globals::str_space);
	append(rc::rd32(c.mem, self.addr + (turns() == 1 ? CityForm::turn_text_at : CityForm::turns_after_text_at)));
	copy_str(c, out.addr + 0x100, temp);
}

void city_form_show(rc::Cpu& c, CityForm self, uint32_t city_addr, int32_t opener) {
	if (!city_addr || self.open()) return;
	self.unknown_19d0() = 0;
	Field<int32_t>(c.mem, self.addr + CityForm::unknown_96ac_at) = 0;
	self.unknown_19cf() = 0;
	self.unknown_19e8() = 0;
	// What the screen restores as it closes.
	Field<uint8_t>(c.mem, globals::city_form_kept_log) = Field<uint8_t>(c.mem, globals::message_log_shown) != 0;
	Field<uint8_t>(c.mem, globals::city_form_kept_zoom) = Field<uint8_t>(c.mem, globals::map_zoomed);
	Field<uint32_t>(c.mem, globals::battle_shown) |= 1;
	const auto shown = [&](uint32_t w) { return call_method(c, civ3_window_shown, w) != 0; };
	Field<uint8_t>(c.mem, globals::city_form_kept_window_a) = shown(globals::other_window_a);
	const bool b = shown(globals::other_window_b);
	Field<uint8_t>(c.mem, globals::city_form_kept_flag) = 0;
	Field<uint8_t>(c.mem, globals::city_form_kept_window_b) = b;
	self.opener() = opener;
	self.city() = city_addr;
	call_method(c, civ3_city_form_center, self.addr);
	if (City(c, self.city()).order().type() == City::unit) load_unit_animation(c, self);
	const uint32_t jgl = rc::rd32(c.mem, self.addr + Form::surface_at + 4);
	call_method(c, civ3_window_set_state, self.addr, {jgl ? call_virtual(c, jgl, 0xc0) : 0xff});
	if (shown(globals::advisors) && static_cast<uint8_t>(call_method(c, civ3_advisors_can_close, globals::advisors))) {
		call_virtual(c, globals::advisors, 0x114);
		call_method(c, civ3_window_close, globals::advisors);
	}
	call_method(c, civ3_message_log_reset, globals::message_log, {0});
	const City city(c, self.city());
	Field<uint32_t>(c.mem, globals::map_city_shown) = city.addr;
	Field<uint8_t>(c.mem, globals::map_zoomed) = 0;
	self.open() = 1;
	call_method(c, civ3_main_screen_center_on, globals::main_screen,
	            {u32(city.x()), u32(city.y() + 2), 0, 1, 0});
	call_virtual(c, self.addr, CityForm::show_slot, {0});
	// The player's city, or another's for anyone outside a network game
	// with the debug bits' 4.
	const auto controls = [&] {
		return city.owner() == rc::rd32(c.mem, globals::screen_player) ||
		       (!static_cast<uint8_t>(call(c, civ3_is_multiplayer)) &&
		        static_cast<uint8_t>(call_method(c, civ3_game_has_debug_bit, globals::game, {4})));
	};
	const uint32_t draft = self.addr + CityForm::draft_button_at;
	if (static_cast<uint8_t>(call_method(c, civ3_city_can_draft, city.addr, {0})) && controls())
		call_virtual(c, draft, 4, {0});
	else
		call_virtual(c, draft, 8);
	call_method(c, civ3_animator_run, globals::animator);
	call_method(c, civ3_city_draw_citizens, city.addr,
	            {surface_of(self), self.addr + CityForm::citizens_box_at, 0});
	call_virtual(c, self.addr, CityForm::arrange_slot);
	if (!static_cast<uint8_t>(call(c, civ3_is_multiplayer)) && Field<uint8_t>(c.mem, globals::achievements_on))
		call_method(c, civ3_tutorial_step, globals::tutorial);
	// The buttons of the controls: their pictures under the mouse and
	// pressed, and the sound of the mouse over them, for the player's
	// city; the first picture alone and no sound for another's.
	const bool own = controls();
	static constexpr std::pair<uint32_t, uint32_t> buttons[] = {
	    {0x2e6c, 0x62b4}, {0x3540, 0x6230}, {0x3c14, 0x5790}, {0x49bc, 0x5814}, {0x19f0, 0x591c}};
	for (const auto& [at, pictures] : buttons) {
		const Button button(c, self.addr + at);
		for (uint32_t k = 0; k < 3; ++k) button.images()[k] = self.addr + pictures + (own ? 0x2c * k : 0);
		button.sound().set(own ? globals::str_mouseoverleft : 0);
	}
	const Button close(c, self.addr + 0x5090);
	for (uint32_t k = 0; k < 3; ++k) close.images()[k] = self.addr + 0x61ac + 0x2c * k;
	close.sound().set(own ? globals::str_mouseoverleft : 0);
	call(c, civ3_close_popups, {0});
	call_virtual(c, self.addr, CityForm::modal_slot, {0, 0, 0});
}

uint32_t city_form_key_down(rc::Cpu& c, CityForm self, uint32_t character, uint32_t key) {
	call(c, civ3_tooltip_hide);
	const bool shift = (key >> 16) & 1, ctrl = (key >> 17) & 1;
	key &= 0xfffcffffu;
	const auto k = static_cast<int32_t>(key);
	call(c, shift ? civ3_toupper : civ3_tolower, {k >= 'A' && k <= 'Z' ? key : character});
	const auto city = [&] { return City(c, self.city()); };
	const auto multiplayer = [&] { return static_cast<uint8_t>(call(c, civ3_is_multiplayer)) != 0; };
	const auto redraw = [&] { call_virtual(c, self.addr, CityForm::redraw_slot); };
	const auto queue_set = [&](uint32_t type, uint32_t id, uint32_t at, uint32_t add) {
		call_method(c, civ3_city_form_queue_set, self.addr, {type, id, at, add});
	};
	if (city().owner() != rc::rd32(c.mem, globals::screen_player) &&
	    (multiplayer() || !static_cast<uint8_t>(call_method(c, civ3_game_has_debug_bit, globals::game, {4}))) &&
	    key != 0x1b && key != 0x0d)
		return 1;
	// The debug keys' test: the debug bits' 4, which a network game clears.
	const auto debug = [&] {
		Game game = the_game(c);
		if (multiplayer()) game.debug_bits() &= ~0x0cu;
		return (game.debug_bits() & 4) == 4;
	};
	const auto close = [&] { call_method(c, civ3_city_form_close, self.addr); };
	switch (key) {
	case 0x2e: { // Delete
		const uint32_t vbtable = rc::rd32(c.mem, self.addr + CityForm::queue_box_at);
		if (!call_method(c, civ3_window_shown, self.addr + CityForm::queue_box_at + rc::rd32(c.mem, vbtable + 4))) break;
		const auto list = [&] {
			return self.addr + rc::rd32(c.mem, rc::rd32(c.mem, self.addr + CityForm::queue_box_at) + 8);
		};
		if ((call_import(c, imports::GetAsyncKeyState, {0x10}) >> 8) & 0xff) {
			if (multiplayer()) {
				call_method(c, civ3_mp_send_clear_queue, globals::mp_object, {u32(city().id())});
				break;
			}
			while (static_cast<int32_t>(rc::rd32(c.mem, list() + CityForm::queue_count_at)) >= 2) queue_set(0, ~0u, 0, 0);
		} else {
			queue_set(0, ~0u, rc::rd32(c.mem, list() + CityForm::queue_selected_at), 0);
		}
		break;
	}
	case 0x1b:
	case 0x0d:
		call(c, civ3_tooltip_hide);
		call(c, civ3_play_sound_effect, {key == 0x1b ? 1u : 0u});
		close();
		break;
	case 0x25:
	case 0x64:
		call_method(c, civ3_city_form_previous_city, self.addr);
		break;
	case 0x70: case 0x71: case 0x72: case 0x73: case 0x74: case 0x75:
		call(c, civ3_tooltip_hide);
		self.opener() = k;
		close();
		break;
	case 0x27:
	case 0x66:
		call_method(c, civ3_city_form_next_city, self.addr);
		break;
	case 'G':
		if (ctrl) {
			virtual_at(c, 0, globals::map_grid_object, 0x110);
			Field<uint8_t>(c.mem, globals::map_redraw) = 1;
			call_method(c, civ3_animator_run, globals::animator);
			call_method(c, civ3_city_draw_citizens, self.city(),
			            {surface_of(self), self.addr + CityForm::citizens_box_at, 0});
		} else {
			Field<int32_t>(c.mem, globals::governor_city) = city().id();
			call_method(c, civ3_governor_open, globals::governor);
		}
		redraw();
		break;
	case 'Q': {
		if (!call_method(c, civ3_window_shown, self.addr + CityForm::queue_window_at)) break;
		const auto kept = [&](uint32_t n) {
			const uint32_t p = rc::rd32(c.mem, globals::screen_player);
			return player(c, p).unknown_10b0().addr + 8 * n;
		};
		if (shift) {
			// The city's queue kept as the player's, the rest of its nine
			// emptied.
			for (uint32_t n = 0; n < 9; ++n) {
				if (static_cast<int32_t>(n) < city().queue_count()) {
					const CityOrder o = city().queue()[n];
					rc::wr32(c.mem, kept(n), u32(o.id()));
					rc::wr32(c.mem, kept(n) + 4, u32(o.type()));
				} else {
					rc::wr32(c.mem, kept(n) + 4, 0);
				}
			}
			break;
		}
		// The kept queue set where the city can build its orders, the
		// city's orders past them taken off.
		uint32_t at = 0;
		for (uint32_t n = 0; n < 9; ++n) {
			const auto id = rc::rd32(c.mem, kept(n)), type = rc::rd32(c.mem, kept(n) + 4);
			bool can = false;
			if (type == City::improvement)
				can = static_cast<uint8_t>(call_method(c, civ3_city_can_build_improvement, city().addr, {id, 1}));
			else if (type == City::unit)
				can = static_cast<uint8_t>(call_method(c, civ3_city_can_build_unit, city().addr, {id, 1, 0, 0}));
			else
				continue;
			if (!can) continue;
			queue_set(rc::rd32(c.mem, kept(n) + 4), rc::rd32(c.mem, kept(n)), at++, 1);
		}
		for (; at < 9; ++at)
			if (static_cast<int32_t>(at) < city().queue_count()) queue_set(0, ~0u, at, 0);
		break;
	}
	case 'S': {
		if (multiplayer() || !debug() || multiplayer()) break;
		const City cy = city();
		const int32_t shields = cy.shields() + 100;
		if (shields < static_cast<int32_t>(call_method(c, civ3_city_order_cost, cy.addr)))
			cy.shields() = shields;
		else
			cy.shields() = static_cast<int32_t>(call_method(c, civ3_city_order_cost, cy.addr));
		redraw();
		break;
	}
	case 'A': {
		if (multiplayer() || !debug() || multiplayer()) break;
		call_method(c, civ3_city_add_population, city().addr, {1, ~0u});
		// The citizens' box anew for the city's size, up to 16 heads.
		const int32_t x = (Field<int32_t>(c.mem, globals::screen_width) -
		                   static_cast<int32_t>(rc::rd32(c.mem, self.addr + CityForm::citizens_size_at))) / 2;
		const int32_t y = (Field<int32_t>(c.mem, globals::screen_height) -
		                   static_cast<int32_t>(rc::rd32(c.mem, self.addr + CityForm::citizens_size_at + 4))) / 2;
		int32_t heads = 1;
		if (self.city()) heads = (city().population().size() > 15 ? 15 : city().population().size()) + 1;
		const uint32_t box = self.addr + CityForm::citizens_box_at;
		const int32_t left = x - 25 * heads + 0x200;
		rc::wr32(c.mem, box + 4, u32(y + 0x1b1));
		rc::wr32(c.mem, box, u32(left));
		rc::wr32(c.mem, box + 0xc, u32(y + 0x1b1 + 0x32));
		rc::wr32(c.mem, box + 8, u32(left + 2 * (25 * heads + 50)));
		redraw();
		break;
	}
	case 'B': {
		if (multiplayer() || multiplayer() || !debug()) break;
		const uint32_t popup = call(c, civ3_get_popup_form);
		call_virtual(c, popup, 0x170, {globals::script_path, globals::str_editorbldg, ~0u, 0, 0x40, 0});
		int32_t listed = 0;
		const auto count = [&] { return static_cast<int32_t>(rc::rd32(c.mem, globals::scenario_building_count)); };
		for (int32_t b = 0; b < count(); ++b) {
			if (static_cast<uint8_t>(direct<cities::has_improvement>(c, city(), b, false))) continue;
			call_method(c, civ3_popup_add_choice, popup + 0x1468,
			            {Ptr<biq::Building>(c.mem, globals::scenario_buildings)[u32(b)].name().addr, u32(b)});
			++listed;
		}
		if (!listed) break;
		const auto choice = static_cast<int32_t>(call_method(c, civ3_popup_show, popup, {0, 0}));
		if (choice < 0) break;
		direct<cities::add_or_remove_improvement>(c, city(), choice, 1u, 1u);
		redraw();
		break;
	}
	case 'H':
		call_method(c, civ3_city_hurry, city().addr, {0});
		redraw();
		break;
	default:
		break;
	}
	return 1;
}

void city_form_mouse_move(rc::Cpu& c, CityForm self, int32_t x, int32_t y) {
	// The region's out-parameter, the units' counter, the rectangle tested
	// and the tip's, the neighbour's offset and the units' walk's next
	// slot (the y parameter's), where the original has them; the calls go
	// below the frame.
	constexpr uint32_t depth = 0x44;
	const uint32_t region_at = c.esp - 0x34, rect = c.esp - 0x20, tip_rect = c.esp - 0x10, dx_at = c.esp - 0x28,
	               dy_at = c.esp - 0x24, next = c.esp + 8;
	const uint32_t form = self.addr;
	const auto at = [&](uint32_t offset) { return Field<int32_t>(c.mem, form + offset); };
	const auto byte = [&](uint32_t offset) { return Field<uint8_t>(c.mem, form + offset); };
	const auto city = [&] { return City(c, self.city()); };
	const auto multiplayer = [&] { return static_cast<uint8_t>(call_at(c, depth, civ3_is_multiplayer)) != 0; };
	const int32_t left = (Field<int32_t>(c.mem, globals::screen_width) - at(CityForm::citizens_size_at).get()) / 2;
	const int32_t top = (Field<int32_t>(c.mem, globals::screen_height) - at(CityForm::citizens_size_at + 4).get()) / 2;
	int32_t counter = 0;
	if (city().owner() != rc::rd32(c.mem, globals::screen_player) &&
	    (multiplayer() || !static_cast<uint8_t>(method_at(c, depth, civ3_game_has_debug_bit, globals::game, {4}))))
		return;
	const auto list = [&](uint32_t k) { return at(CityForm::list_box_at + 4 * k).get(); };
	if (x < list(0) || x > list(2) || y > list(3) || y < list(1)) at(CityForm::hover_row_at) = -1;
	// The cursor set once, then a sound as the mouse enters another region.
	const auto enter = [&](int32_t region) {
		if (!byte(CityForm::cursor_set_at)) {
			if (the_game(c).preferences() & 0x80000)
				method_at(c, depth, civ3_window_set_cursor_image, form,
				          {globals::city_cursor, rc::rd32(c.mem, globals::city_cursor_x),
				           rc::rd32(c.mem, globals::city_cursor_y)});
			byte(CityForm::cursor_set_at) = 1;
		}
		if (at(CityForm::hover_at) == region) return;
		at(CityForm::hover_at) = region;
		if (call_at(c, depth, civ3_sounds_on)) call_at(c, depth, civ3_play_named_sound, {globals::str_mouseoverright});
	};
	const auto region = static_cast<int32_t>(
	    method_at(c, depth, civ3_region_map_at, form + CityForm::regions_at, {u32(x), u32(y), region_at, 0}));
	switch (region) {
	case 3:
	case 7:
		if (!city().yields()[region == 3 ? 1 : 2]) break;
		[[fallthrough]];
	case 8: case 9: case 10: case 11: case 12:
		enter(Field<int32_t>(c.mem, region_at));
		return;
	default:
		break;
	}
	const auto in = [&](uint32_t r) { return import_at(c, depth, imports::PtInRect, {r, u32(x), u32(y)}) != 0; };
	const auto set_rect = [&](int32_t l, int32_t t, int32_t r, int32_t b) {
		rc::wr32(c.mem, rect, u32(l));
		rc::wr32(c.mem, rect + 4, u32(t));
		rc::wr32(c.mem, rect + 8, u32(r));
		rc::wr32(c.mem, rect + 0xc, u32(b));
	};
	if (in(form + CityForm::panel_box_at)) {
		enter(0xf);
		return;
	}
	set_rect(left, top, left + 0x12e, top + 0x57);
	if (in(rect)) {
		enter(0x10);
		return;
	}
	set_rect(left + 0x9c, top + 0x1fe, left + 0x9c + 0x7d, top + 0x1fe + 0xcc);
	if (in(rect)) {
		if (x > left + 0xd6 && x < left + 0x10e) {
			// The goods' luxuries the city has [guess: what it once showed];
			// what the walk finds goes unused.
			for (int32_t g = 0; g < Field<int32_t>(c.mem, globals::scenario_good_count); ++g) {
				const uint32_t good = rc::rd32(c.mem, globals::scenario_goods) + 0x5c * u32(g);
				if (static_cast<uint8_t>(method_at(c, depth, civ3_resource_is_luxury, good)) &&
				    static_cast<uint8_t>(method_at(c, depth, civ3_city_has_resource, city().addr, {u32(g)})))
					break;
			}
			enter(0x11);
		} else {
			enter(0x12);
		}
		return;
	}
	for (uint32_t k = 0; k < 4; ++k) rc::wr32(c.mem, rect + 4 * k, rc::rd32(c.mem, form + CityForm::model_box_at + 4 * k));
	rc::wr32(c.mem, rect + 8, u32(left + 0x300));
	rc::wr32(c.mem, rect + 0xc, u32(list(1)));
	if (in(rect)) {
		enter(0x13);
		return;
	}
	set_rect(left + 0x11a, top + 0x1fe, left + 0x38e, top + 0x22c);
	if (in(rect)) {
		enter(0x14);
		return;
	}
	set_rect(left + 0x11a, top + 0x22e, left + 0x383, top + 0x25c);
	if (in(rect)) {
		enter(0x15);
		return;
	}
	set_rect(left + 0x9b, top + 0x2cb, left + 0x118, top + 0x2ff);
	if (in(rect)) {
		enter(0x16);
		return;
	}
	if (byte(CityForm::cursor_set_at)) {
		method_at(c, depth, civ3_window_set_cursor, form, {0x7f00});
		byte(CityForm::cursor_set_at) = 0;
		call_at(c, depth, civ3_tooltip_hide);
		at(CityForm::tip_at) = -1;
	}
	const uint32_t box = form + CityForm::citizens_box_at;
	const auto state = [&] {
		const uint32_t jgl = rc::rd32(c.mem, form + Form::surface_at + 4);
		return jgl ? virtual_at(c, depth, jgl, 0xc0) : 0xff;
	};
	const auto controls = [&] {
		if (city().owner() == rc::rd32(c.mem, globals::screen_player)) return true;
		if (multiplayer()) return false;
		Game game = the_game(c);
		if (multiplayer()) game.debug_bits() &= ~0x0cu;
		return (game.debug_bits() & 4) == 4;
	};
	const auto sound = [&](uint32_t name) {
		if (call_at(c, depth, civ3_sounds_on)) call_at(c, depth, civ3_play_named_sound, {name});
	};
	// A citizen under the mouse: highlighted, with its tip and the tile it
	// works.
	if (in(box)) {
		const auto n = method_at(c, depth, civ3_city_citizen_at, city().addr, {u32(x), u32(y), box});
		const uint32_t citizen = method_at(c, depth, civ3_id_list_object, city().citizens().addr, {n});
		if (citizen) {
			method_at(c, depth, civ3_window_draw_cursor, form, {box, state()});
			method_at(c, depth, civ3_city_draw_citizens, city().addr, {surface_of(self), box, 0});
			if (static_cast<int32_t>(method_at(c, depth, civ3_city_citizen_at, city().addr, {u32(x), u32(y), box})) !=
			    at(CityForm::hover_citizen_at)) {
				direct_at<city_form_draw_yields>(c, depth, self);
				virtual_at(c, depth, form, CityForm::arrange_slot);
				self.unknown_19cf() = 0;
			}
			const int32_t r = static_cast<int32_t>(rc::rd32(c.mem, citizen + 0x138)) + 0x17;
			if (at(CityForm::hover_at) != r) {
				at(CityForm::hover_at) = r;
				sound(controls() && static_cast<int32_t>(rc::rd32(c.mem, citizen + 0x128)) > 1
				          ? globals::str_mouseoverleftright
				          : globals::str_mouseoverright);
			}
			method_at(c, depth, civ3_city_form_citizen_tip, form, {u32(x), u32(y), 0, 0});
			const uint8_t worked = rc::rd8(c.mem, citizen + 0x21);
			if (!worked) return;
			{
				direct_at<map::neighbor_offset>(c, depth, int32_t{worked}, gaddr<int32_t>(dx_at), gaddr<int32_t>(dy_at));
				const Map map = the_map(c);
				const uint32_t flags = map.wrap_flags();
				int32_t wx = city().x() + static_cast<int32_t>(rc::rd32(c.mem, dx_at));
				if (flags & 1) wx = wx < 0 ? wx + map.width() : wx >= map.width() ? wx - map.width() : wx;
				int32_t wy = city().y() + static_cast<int32_t>(rc::rd32(c.mem, dy_at));
				if (flags & 2) wy = wy < 0 ? wy + map.height() : wy >= map.height() ? wy - map.height() : wy;
				method_at(c, depth, civ3_city_form_draw_highlighted_yields, form, {u32(wx), u32(wy), worked});
				self.unknown_19cf() = 1;
			}
			return;
		}
	}
	if (static_cast<uint8_t>(method_at(c, depth, civ3_city_form_hover_lists, form, {u32(x), u32(y)}))) {
		self.unknown_19cf() = 1;
		if (byte(CityForm::tip_shown_at)) {
			call_at(c, depth, civ3_tooltip_hide);
			self.unknown_19d0() = 0;
			byte(CityForm::tip_shown_at) = 0;
			at(CityForm::hover_citizen_at) = -1;
		}
		virtual_at(c, depth, form, CityForm::arrange_slot);
		return;
	}
	// The units' rows of the production list: the unit's name as a tip.
	if (x >= list(0) && x <= list(2) && y <= list(3) && y >= list(1)) {
		if (!in(form + CityForm::list_box_at)) return;
		auto row = static_cast<int32_t>(method_at(c, depth, civ3_city_form_list_row_at, form, {u32(x), u32(y)}));
		if (row < 0) return;
		row += at(CityForm::unknown_96ac_at);
		if (row == at(CityForm::hover_row_at)) return;
		const auto count = static_cast<int32_t>(
		    call_at(c, depth, civ3_count_units_at, {u32(city().x()), u32(city().y()), 0, ~0u, ~0u, ~0u}));
		if (!count || row > count - 1) return;
		uint32_t unit = 0;
		const Map map = the_map(c);
		const int32_t cx = city().x(), cy = city().y();
		if (cx < 0 || cx >= map.width() || cy < 0 || cy >= map.height()) {
			unit = u32(y);
		} else {
			const units::Stack stack{c, next};
			const int32_t index = static_cast<int32_t>((u32(map.width() >> 1) * u32(cy) + ((u32(cx) & 0xffff) >> 1)) & 0xffff);
			for (int32_t id = stack.first(direct_at<map::tile>(c, depth, map, index), depth); id != -1; id = stack.after()) {
				unit = the_unit_list(c).object(id);
				if (!unit) continue;
				if (counter == row) break;
				++counter;
			}
		}
		if (unit) {
			byte(CityForm::tip_shown_at) = 1;
			const uint32_t surface = form + Form::surface_at;
			method_at(c, depth, civ3_surface_set_font, surface, {call_at(c, depth, civ3_font_get, {0xc, 0, 0}), 0, 0, 0});
			const auto w = static_cast<int32_t>(method_at(c, depth, civ3_surface_text_width, surface, {globals::temp_str}));
			rc::wr32(c.mem, tip_rect, u32(x - 20));
			rc::wr32(c.mem, tip_rect + 4, u32(y - 20));
			rc::wr32(c.mem, tip_rect + 0xc, u32(y - 20 + 0xc));
			rc::wr32(c.mem, tip_rect + 8, u32(x - 20 + w));
			method_at(c, depth, civ3_window_invalidate, form, {tip_rect});
			const Unit u(c, unit);
			const uint32_t name = rc::rd8(c.mem, u.addr + 0x74)
			                          ? u.addr + 0x74
			                          : Ptr<biq::UnitType>(c.mem, globals::scenario_unit_types)[u32(u.type())].name().addr;
			method_at(c, depth, civ3_window_show_tip, form, {name, tip_rect});
			if (controls()) sound(globals::str_mouseoverright);
			at(CityForm::hover_at) = -1;
		}
		at(CityForm::hover_row_at) = row;
		return;
	}
	if (self.unknown_19cf()) {
		direct_at<city_form_draw_yields>(c, depth, self);
		virtual_at(c, depth, form, CityForm::arrange_slot);
		self.unknown_19cf() = 0;
		self.unknown_19e8() = 0;
	}
	if (byte(CityForm::tip_shown_at)) {
		call_at(c, depth, civ3_tooltip_hide);
		self.unknown_19d0() = 0;
		byte(CityForm::tip_shown_at) = 0;
		at(CityForm::hover_citizen_at) = -1;
	}
	if (byte(CityForm::citizens_due_at)) {
		method_at(c, depth, civ3_window_draw_cursor, form, {box, state()});
		method_at(c, depth, civ3_city_draw_citizens, city().addr, {surface_of(self), box, 0});
		virtual_at(c, depth, form, CityForm::arrange_slot);
		byte(CityForm::citizens_due_at) = 0;
	}
	at(CityForm::hover_at) = -1;
}

void city_form_load_art(rc::Cpu& c, CityForm self) {
	// The picture's surface, the text reader and a line's copy, where the
	// original's frame has them; the calls go below it.
	constexpr uint32_t depth = 0x614;
	const uint32_t surface = c.esp - 0x5e0, reader = c.esp - 0x328, line_copy = c.esp - 0x10c;
	const uint32_t f = self.addr;
	const auto field = [&](uint32_t at) { return static_cast<int32_t>(rc::rd32(c.mem, f + at)); };
	const auto set = [&](uint32_t at, int32_t v) { rc::wr32(c.mem, f + at, u32(v)); };
	method_at(c, depth, civ3_surface_construct, surface);
	method_at(c, depth, civ3_surface_init, surface,
	          {rc::rd32(c.mem, globals::screen_width), rc::rd32(c.mem, globals::screen_height), 0, 1, 0, 0});
	// A picture read where the scenario resolves it to another path than
	// the one kept at `loaded`.
	const auto read = [&](uint32_t name, uint32_t loaded) {
		const uint32_t path =
		    direct_at<paths::scenario_resolve>(c, depth, Scenario(c, globals::scenario), gaddr<const char>(name), true).addr;
		if (!strcasecmp(ptr(c, path), ptr(c, f + loaded))) return false;
		copy_str(c, f + loaded, path);
		method_at(c, depth, civ3_pcx_read, surface, {path, 0, 0, 0x100, 2});
		return true;
	};
	const auto jgl_size = [&](uint32_t slot) {
		const uint32_t jgl = Surface(c, surface).jgl_surface();
		return jgl ? static_cast<int32_t>(virtual_at(c, depth, jgl, slot)) : 0;
	};
	const auto cut = [&](uint32_t sprite, int32_t x, int32_t y, int32_t w, int32_t h) {
		method_at(c, depth, civ3_sprite_from_surface, sprite, {surface, u32(x), u32(y), u32(w), u32(h), 1, 1});
	};
	// The whole picture, its height asked first.
	const auto whole = [&](uint32_t sprite) {
		const int32_t h = jgl_size(jgl_surface::height), w = jgl_size(jgl_surface::width);
		cut(f + sprite, 0, 0, w, h);
	};
	const auto label = [&](uint32_t offset) {
		return method_at(c, depth, civ3_text_buffer_check_ptr, globals::text_buffer,
		                 {rc::rd32(c.mem, rc::rd32(c.mem, globals::text_labels) + offset)});
	};
	// A button made in its box, its three pictures, and the label's
	// tooltip (copied to temp_str first).
	const auto button = [&](uint32_t at, int32_t id, uint32_t box, uint32_t pictures) {
		direct_at<button_create>(c, depth, Button(c, f + at), gaddr<const char>(0), id, field(box), field(box + 4),
		                         field(box + 8) - field(box), field(box + 0xc) - field(box + 4), gaddr<void>(f), 0u);
		const Button b(c, f + at);
		for (uint32_t k = 0; k < 3; ++k) b.images()[k] = f + pictures + 0x2c * k;
	};
	const auto tooltip = [&](uint32_t at, uint32_t offset) {
		rc::wr8(c.mem, globals::temp_str, 0);
		copy_str(c, globals::temp_str, label(offset));
		direct_at<button_set_tooltip>(c, depth, Button(c, f + at), gaddr<const char>(globals::temp_str));
	};
	const auto set_box = [&](uint32_t box, int32_t l, int32_t t, int32_t r, int32_t b) {
		set(box, l);
		set(box + 4, t);
		set(box + 8, r);
		set(box + 0xc, b);
	};

	if (read(globals::str_art_city_background, 0x678)) whole(0x5764);
	const int32_t left = (Field<int32_t>(c.mem, globals::screen_width) - field(CityForm::citizens_size_at)) / 2;
	const int32_t top = (Field<int32_t>(c.mem, globals::screen_height) - field(CityForm::citizens_size_at + 4)) / 2;
	if (read(globals::str_art_city_icons, 0xe98)) {
		// 25 icons in a row, the picture's width split among them.
		const int32_t w = (jgl_size(jgl_surface::width) - 1) / 25, h = jgl_size(jgl_surface::height);
		for (int32_t k = 0, x = 1; k < 25; ++k, x += w) cut(f + 0x5c84 + 0x2c * u32(k), x, 1, w - 1, h - 2);
	}
	if (read(globals::str_art_city_buttons, 0x11a4)) {
		uint32_t sprite = f + 0x6230;
		for (int32_t x = 1; x < 0x59; x += 0x2c)
			for (int32_t y = 1; y < 0x91; y += 0x30, sprite += 0x2c) cut(sprite, x, y, 0x2b, 0x30);
		set_box(0x67bc, left + 0x170, top + 0x23, left + 0x198, top + 0x4b);
		button(0x3540, 0x223, 0x67bc, 0x6230);
		tooltip(0x3540, labels::previous_city);
		set(0x3b70, 0);
		set_box(0x67cc, left + 0x261, top + 0x23, left + 0x289, top + 0x4b);
		button(0x2e6c, 0x222, 0x67cc, 0x62b4);
		tooltip(0x2e6c, labels::next_city);
		set(0x349c, 0);
	}
	if (read(globals::str_art_city_xandview, 0x17bc)) {
		for (int32_t k = 0, x = 0; x < 0xd8; ++k, x += 0x48) cut(f + 0x6338 + 0x2c * u32(k), x, 1, 0x48, 0x2a);
		set_box(0x678c, left + 0x367, top + 0x16, left + 0x367 + field(0x6350), field(0x6354) + top + 0x16);
		button(0x20c4, 0x21f, 0x678c, 0x6338);
		tooltip(0x20c4, labels::city_view);
		set(0x26f4, 0);
		for (int32_t k = 0, x = 1; x < 0x70; ++k, x += 0x25) cut(f + 0x63bc + 0x2c * u32(k), x, 0x2d, 0x25, 0x2d);
		set_box(0x67ac, left + 0x3bc, top + 0x16, left + 0x3bc + field(0x63d4), top + 0x16 + field(0x63d4));
		button(0x2798, 0x221, 0x67ac, 0x63bc);
	}
	// A button's box of its picture's size at an offset from the screen.
	const auto placed = [&](uint32_t box, int32_t w, int32_t h, int32_t dx, int32_t dy) {
		set_box(box, 0, 0, w, h);
		set_box(box, left + dx, field(box + 4) + top + dy, field(box + 8) + left + dx, field(box + 0xc) + top + dy);
	};
	if (read(globals::str_art_city_hurry, 0xd94)) {
		for (int32_t k = 0, x = 0; x < 0x54; ++k, x += 0x1c) cut(f + 0x5790 + 0x2c * u32(k), x + 1 + k, 0, 0x1c, 0x1c);
		placed(0x680c, 0x1c, 0x1c, 0x35c, 0x208);
		button(0x3c14, 0x224, 0x680c, 0x5790);
		tooltip(0x3c14, labels::hurry_production);
		set(0x4244, 0);
	}
	if (read(globals::str_art_city_xandview, 0x18c0)) {
		for (int32_t k = 0, x = 0; x < 0xd8; ++k, x += 0x48) cut(f + 0x61ac + 0x2c * u32(k), x, 1, 0x48, 0x2a);
		placed(0x67fc, field(0x61c4), field(0x61c8), 0x11, 0x28);
		button(0x5090, 0x227, 0x67fc, 0x61ac);
		tooltip(0x5090, labels::strategic_resources);
		set(0x56c0, 0);
	}
	if (read(globals::str_art_city_govern, 0xc90)) {
		for (int32_t k = 0, x = 1; x < 0x58; ++k, x += 0x1d) cut(f + 0x5814 + 0x2c * u32(k), x, 0, 0x1c, 0x1c);
		placed(0x67ec, 0x1c, 0x1c, 0x345, 0x208);
		button(0x49bc, 0x226, 0x67ec, 0x5814);
		tooltip(0x49bc, labels::contact_governor);
		set(0x4fec, 0);
	}
	if (read(globals::str_art_city_draft, 0x77c)) {
		for (int32_t k = 0, x = 1; x < 0x3d; ++k, x += 0x14) cut(f + 0x5898 + 0x2c * u32(k), x, 1, 0x14, 0x15);
		placed(0x67dc, 0x14, 0x15, 0x376, 0x20c);
		button(0x42e8, 0x225, 0x67dc, 0x5898);
		tooltip(0x42e8, labels::draft_citizen);
		set(0x4918, 0);
	}
	if (read(globals::str_art_city_icons42, 0x574))
		for (int32_t k = 0, x = 1; x < 0xad; ++k, x += 0x2b) cut(f + 0x60d0 + 0x2c * u32(k), x, 1, 0x2a, 0x2a);
	static constexpr std::pair<uint32_t, uint32_t> bars[] = {{0x14b0, 0x99dc}, {0x15b4, 0x64f0}, {0x13ac, 0x651c},
	                                                         {0x880, 0x6440},  {0x984, 0x646c},  {0xa88, 0x6498},
	                                                         {0xb8c, 0x64c4}};
	static constexpr uint32_t bar_names[] = {globals::str_art_city_queuebase, globals::str_art_city_queue_box,
	                                         globals::str_art_city_queue_bar, globals::str_art_city_bottom_bar,
	                                         globals::str_art_city_bottom_alpha, globals::str_art_city_top_bar,
	                                         globals::str_art_city_top_alpha};
	for (uint32_t k = 0; k < 7; ++k)
		if (read(bar_names[k], bars[k].first)) whole(bars[k].second);
	if (read(globals::str_art_city_prod, 0x12a8)) {
		for (int32_t k = 0, x = 0; x < 0x159; ++k, x += 0x73) cut(f + 0x591c + 0x2c * u32(k), x + k, 0, 0x73, 0x5f);
		set_box(0x677c, left + 0x389, top + 0x204, left + 0x389 + field(0x5934), top + 0x204 + field(0x5938));
		button(0x19f0, 0x21e, 0x677c, 0x591c);
		set(0x1fdc, 0);
		set(0x1fe0, 0x20);
		tooltip(0x19f0, labels::production);
		set(0x2020, 0);
	}
	if (read(globals::str_art_city_pophead, 0x10a0)) whole(0x59a0);
	if (read(globals::str_art_city_luxuries, 0xf9c)) {
		// Cells of 22 pixels, at most 8 across, in an array of the heap,
		// the old one deleted.
		int32_t cols = jgl_size(jgl_surface::width) / 0x16;
		cols = cols < 8 ? jgl_size(jgl_surface::width) / 0x16 : 8;
		int32_t rows = jgl_size(jgl_surface::height) / 0x16;
		if (const uint32_t old = rc::rd32(c.mem, f + 0x6550)) {
			virtual_at(c, depth, old, 0, {3});
			set(0x6550, 0);
		}
		if (cols && rows) {
			const uint32_t count = u32(rows) * u32(cols);
			const uint32_t block = direct_at<crt::operator_new>(c, depth, count * 0x2c + 4).addr;
			uint32_t sprites = 0;
			if (block) {
				rc::wr32(c.mem, block, count);
				sprites = block + 4;
				direct_at<crt::eh_vector_constructor_iterator>(c, depth, gaddr<void>(sprites), 0x2cu,
				                                               static_cast<int32_t>(count), entries::popup_13a8_construct,
				                                               entries::popup_13a8_element_destruct);
			}
			set(0x6550, static_cast<int32_t>(sprites));
			uint32_t sprite = sprites;
			for (int32_t y = 0; rows > 0; --rows, y += 0x16)
				for (int32_t col = 0, x = 0; col < cols; ++col, x += 0x16, sprite += 0x2c) cut(sprite, x, y, 0x16, 0x16);
		}
	}
	method_at(c, depth, civ3_surface_release, surface);
	// The texts, where Text\labels.txt resolves anew: each section's lines
	// copied into blocks of the heap.
	const uint32_t labels =
	    direct_at<paths::scenario_resolve>(c, depth, Scenario(c, globals::scenario),
	                                       gaddr<const char>(globals::str_labels_txt), true).addr;
	if (strcasecmp(ptr(c, labels), ptr(c, f + 0x16b8))) {
		copy_str(c, f + 0x16b8, labels);
		method_at(c, depth, civ3_text_reader_construct, reader);
		method_at(c, depth, civ3_text_reader_init, reader, {0x400});
		const auto line = [&] { return method_at(c, depth, civ3_text_reader_read_line, reader); };
		const auto keep = [&](uint32_t from) {
			const uint32_t block =
			    direct_at<crt::operator_new>(c, depth, u32(std::strlen(ptr(c, from))) + 1).addr;
			copy_str(c, block, from);
			return block;
		};
		static constexpr struct {
			uint32_t section, at, count;
		} sections[] = {{globals::str_cs_section_labels, 0x9850, 19}, {globals::str_cs_city_name, 0x989c, 3},
		                {globals::str_cs_culture_panel, 0x98a8, 2},   {globals::str_cs_queue, 0x98b0, 3},
		                {globals::str_cs_garrison, 0x98bc, 5}};
		for (const auto& sec : sections) {
			if (method_at(c, depth, civ3_text_reader_open, reader, {labels, sec.section})) continue;
			for (uint32_t k = 0; k < sec.count; ++k) set(sec.at + 4 * k, static_cast<int32_t>(keep(line())));
		}
		if (!method_at(c, depth, civ3_text_reader_open, reader, {labels, globals::str_cs_mouseover})) {
			// The regions of the mouse's tips: the food's two boxes, the
			// halves of another, six boxes, and three icons beside three of
			// them, each with its line.
			const auto region = [&](int32_t id, int32_t x, int32_t y, int32_t w, int32_t h) {
				method_at(c, depth, civ3_region_map_add, f + CityForm::regions_at,
				          {u32(id), 0, u32(x), u32(y), u32(w), u32(h), line()});
			};
			const auto box = [&](int32_t id, uint32_t at) {
				region(id, field(at), field(at + 4), field(at + 8) - field(at), field(at + 0xc) - field(at + 4));
			};
			box(0, 0x66fc);
			box(1, 0x66ec);
			{
				const int32_t l = field(0x66cc), t = field(0x66d0), r = field(0x66d4), b = field(0x66d8);
				const int32_t mid = (r - l) / 2 + l;
				region(2, mid, t, r - mid, b - t);
				region(3, l, t, ((r - l) / 2 + l) - l, b - t);
			}
			for (int32_t k = 0; k < 6; ++k) box(4 + k, 0x671c + 0x10 * u32(k));
			static constexpr std::pair<uint32_t, uint32_t> icons[] = {{0x671c, 0x60bc}, {0x672c, 0x5cc8}, {0x673c, 0x5eac}};
			for (int32_t k = 0; k < 3; ++k) {
				const auto [at, size] = icons[k];
				region(10 + k, field(at + 8) + 0xf, field(at + 4), field(size), field(size + 4));
			}
			// The last line, kept anew.
			copy_str(c, line_copy, line());
			if (const uint32_t old = rc::rd32(c.mem, f + 0x98d0)) {
				direct_at<crt::operator_delete>(c, depth, gaddr<void>(old));
				set(0x98d0, 0);
			}
			set(0x98d0, static_cast<int32_t>(keep(line_copy)));
			set(0x118, 500);
		}
		Field<uint32_t>(c.mem, reader) = globals::text_reader_vtable;
		method_at(c, depth, civ3_text_reader_base_destruct, reader);
	}
	for (const uint32_t at : {0x6548u, 0x654cu}) {
		if (const uint32_t old = rc::rd32(c.mem, f + at)) {
			virtual_at(c, depth, old, 0, {3});
			set(at, 0);
		}
	}
	method_at(c, depth, civ3_surface_destruct, surface);
}

void city_form_draw(rc::Cpu& c, CityForm self) {
	// The locals whose addresses the callees get, where the original's frame
	// has them: the digits, the box of a stock, the units' box and the two
	// counts its drawing returns, and the production's two lines; the calls
	// go below it.
	constexpr uint32_t depth = 0x2c4;
	const uint32_t frame = c.esp - depth;
	const uint32_t digits = frame + 0x54, stock_box = frame + 0x3c, units_box = frame + 0xa4,
	               units_first = frame + 0x50, units_rows = frame + 0x38, production = frame + 0xc4;
	if (!self.city()) return;
	const City city(c, self.city());
	const uint32_t form = self.addr, surface = surface_of(self), temp = globals::temp_str;
	const auto i32 = [&](uint32_t at) { return static_cast<int32_t>(rc::rd32(c.mem, at)); };
	const auto text_at = [&](uint32_t at) { return rc::rd32(c.mem, form + at); };
	const auto owner = [&] { return player(c, city.owner()); };
	const auto food_cost = [&] {
		return static_cast<int32_t>(method_at(c, depth, civ3_player_food_cost_factor, owner().addr, {0}));
	};
	const auto size_level = [&] { return static_cast<int32_t>(method_at(c, depth, civ3_city_size_level, city.addr)); };
	const auto jgl_rgb565 = [&] { return virtual_at(c, depth, rc::rd32(c.mem, globals::jgl), 0xb4) == 1; };
	const auto font = [&](uint32_t size, uint32_t shadow) {
		method_at(c, depth, civ3_surface_set_font, surface, {call_at(c, depth, civ3_font_get, {size, shadow, 0}), 0, 0, 0});
	};
	const auto style = [&](uint32_t color) { method_at(c, depth, civ3_surface_set_style0, surface, {color, ~0u, 2, 2}); };
	// The usual fonts: the headings' (0xc) and the values' (0xa), white.
	const auto font_style = [&](uint32_t size) {
		font(size, 0);
		jgl_rgb565();
		style(0x80000000);
	};
	const auto draw_text = [&](uint32_t text, int32_t x, int32_t y) {
		return static_cast<int32_t>(method_at(c, depth, civ3_surface_draw_text, surface,
		                                      {text, u32(x), u32(y), u32(std::strlen(ptr(c, text)))}));
	};
	// A heading of the screen's texts at (x, y), returning where it ends.
	const auto heading = [&](uint32_t at, int32_t x, int32_t y) {
		const uint32_t text = text_at(at);
		return text ? draw_text(text, x, y) : x;
	};
	const auto append = [&](uint32_t text) { copy_str(c, temp + u32(std::strlen(ptr(c, temp))), text); };
	const auto append_number = [&](int32_t v) {
		call_at(c, depth, civ3__itoa, {u32(v), digits, 10});
		append(digits);
	};
	const auto label = [&](uint32_t offset) {
		return method_at(c, depth, civ3_text_buffer_check_ptr, globals::text_buffer,
		                 {rc::rd32(c.mem, rc::rd32(c.mem, globals::text_labels) + offset)});
	};
	const auto sprite = [&](uint32_t sprite_addr, int32_t x, int32_t y) {
		method_at(c, depth, civ3_sprite_draw, sprite_addr, {surface, u32(x), u32(y), 0});
	};
	const auto stock = [&](uint32_t kind, uint32_t box, int32_t per, int32_t a, int32_t b, int32_t c_) {
		method_at(c, depth, civ3_city_form_draw_stock, form, {kind, box, u32(per), u32(a), u32(b), u32(c_)});
	};
	const auto redraw = [&](uint32_t at) { virtual_at(c, depth, form + at, CityForm::redraw_slot); };
	// n icons of width w in `room`: each its width apart, or squeezed
	// together to fit, at least 1 apart.
	const auto step_of = [](int32_t n, int32_t w, int32_t room) {
		if (n <= 1 || static_cast<int32_t>(u32(n) * u32(w)) <= room) return w;
		const int32_t v = (room - w) / (n - 1);
		return w < 1 || v < 1 ? 1 : v > w ? w : v;
	};

	const int32_t cost_factor = food_cost();
	const int32_t left = (Field<int32_t>(c.mem, globals::screen_width) - i32(form + CityForm::citizens_size_at)) / 2;
	const int32_t top = (Field<int32_t>(c.mem, globals::screen_height) - i32(form + CityForm::citizens_size_at + 4)) / 2;
	if (const uint32_t jgl_surface = rc::rd32(c.mem, surface + 4)) virtual_at(c, depth, jgl_surface, 0xc4);
	jgl_rgb565();
	method_at(c, depth, civ3_window_set_state, form, {0x80000000});
	{
		const uint32_t jgl_surface = rc::rd32(c.mem, surface + 4);
		const uint32_t state = jgl_surface ? virtual_at(c, depth, jgl_surface, 0xc0) : 0xff;
		method_at(c, depth, civ3_window_fill_rect, form,
		          {u32(left), u32(top), text_at(CityForm::citizens_size_at), text_at(CityForm::citizens_size_at + 4), state});
	}
	direct_at<city_form_draw_yields>(c, depth, self);
	direct_at<city_form_draw_border>(c, depth, self);
	sprite(form + 0x5764, left, top);
	method_at(c, depth, civ3_city_draw_citizens, self.city(), {surface, form + CityForm::citizens_box_at, 0});
	method_at(c, depth, civ3_city_form_draw_header, form, {u32(left), u32(top + 8)});
	font_style(0xc);
	if (const uint32_t text = text_at(0x9854)) draw_text(text, i32(form + 0x681c) + 9, top + 0x202);
	method_at(c, depth, civ3_city_form_fill_improvements, form);

	// The culture: its owner's in the city against the next power of the
	// border factor, its bar, the turns to that, and the two numbers.
	const int32_t culture = city.culture()[city.owner()];
	const int32_t factor = Field<int32_t>(c.mem, globals::scenario_border_factor);
	int32_t next = factor;
	if (factor > 1)
		for (int32_t v = factor; v <= culture;) {
			next = static_cast<int32_t>(u32(next) * u32(factor));
			v = static_cast<int32_t>(u32(v) * u32(factor));
		}
	// The original divides on the x87 at double precision and keeps a float;
	// _ftol makes the bar's width of it, the low half of a 64-bit integer.
	const float share = static_cast<float>(static_cast<double>(culture) / static_cast<double>(next));
	{
		const int32_t end = heading(0x9868, i32(form + 0x683c) + 3, top + 8);
		font_style(0xa);
		rc::wr8(c.mem, temp, 0);
		append_number(city.culture_income());
		append(globals::str_space);
		append(text_at(0x9870));
		draw_text(temp, end + 10, top + 8);
	}
	if (culture > 0) {
		const uint32_t color = jgl_rgb565() ? 0x8000de2au : 0x80006f0au;
		method_at(c, depth, civ3_window_fill_rect, form,
		          {u32(left + 0x2d0), u32(top + 0x26), u32(static_cast<int32_t>(rc::fist_trunc<int64_t>(c, static_cast<double>(share) * 105.0))), 0xe,
		           color});
		if (city.culture_income() > 0) {
			rc::wr8(c.mem, temp, 0);
			append(label(labels::expand));
			append(globals::str_space);
			append(label(labels::in));
			append(globals::str_space);
			const int32_t left_over = static_cast<int32_t>(u32(next) - u32(culture)), income = city.culture_income();
			int32_t turns = left_over / income;
			if (left_over > static_cast<int32_t>(u32(turns) * u32(income))) ++turns;
			append_number(turns);
			append(globals::str_space);
			append(text_at(turns == 1 ? CityForm::turn_text_at : CityForm::turns_after_text_at));
			draw_text(temp, left + 0x2d6, top + 0x29);
		}
	}
	rc::wr8(c.mem, temp, 0);
	call_at(c, depth, civ3_format_text, {temp, globals::str_culture_count, text_at(0x98ac), u32(culture), u32(next)});
	draw_text(temp, left + 0x2d0, top + 0x3e);

	// The food: the turns to grow (red when it starves), its two numbers, the
	// icons and its stock.
	font_style(0xa);
	rc::wr8(c.mem, temp, 0);
	{
		uint32_t text;
		const int32_t surplus = city.yields()[City::food_surplus];
		if (surplus < 0) {
			font(0xe, 1);
			style(jgl_rgb565() ? 0x8000f800u : 0x80007c00u);
			text = text_at(0x9894);
		} else if (surplus == 0) {
			text = text_at(0x9898);
		} else {
			append(text_at(0x9874));
			append(globals::str_space);
			int32_t turns = 9999;
			if (city.yields()[City::food_surplus] > 0) {
				const int32_t cost = food_cost();
				const int32_t food = city.food();
				int32_t q = static_cast<int32_t>((u32(size_level()) + 1) * u32(cost) * 2 - u32(food)) /
				            city.yields()[City::food_surplus];
				const int32_t need = static_cast<int32_t>((u32(size_level()) * 2 + 2) * u32(cost) - u32(city.food()));
				if (static_cast<int32_t>(u32(q) * u32(city.yields()[City::food_surplus])) < need) ++q;
				if (q == 0)
					turns = direct_at<cities::requires_improvement_to_grow>(c, depth, city) != -1 ? 9999 : 1;
				else
					turns = q < 1 ? 1 : q;
			}
			append_number(turns);
			append(globals::str_space);
			text = text_at(turns > 1 ? CityForm::turns_after_text_at : CityForm::turn_text_at);
		}
		append(text);
		method_at(c, depth, civ3_surface_draw_text_fit, surface,
		          {temp, u32(i32(form + 0x675c) + 0xf), u32(i32(form + 0x6700) - 7),
		           u32(i32(form + 0x6764) - i32(form + 0x675c) - 0x1e)});
	}
	// A heading and its number: its yields summed, then the screen's text of
	// a turn.
	const auto heading_number = [&](uint32_t at, int32_t x, int32_t y, int32_t number, int32_t ny) {
		font_style(0xc);
		const int32_t end = heading(at, x, y);
		font_style(0xa);
		rc::wr8(c.mem, temp, 0);
		append_number(number);
		append(globals::str_space);
		append(text_at(0x9870));
		draw_text(temp, end + 10, ny);
	};
	heading_number(0x9858, i32(form + 0x66cc) + 0xc, top + 0x202,
	               city.yields()[City::shields_net] + city.yields()[City::shield_waste], i32(form + 0x66d0) + 4);
	method_at(c, depth, civ3_city_draw_production_income_icons, city.addr, {surface, form + 0x66cc});
	heading_number(0x985c, i32(form + 0x66cc) + 0xc, i32(form + 0x6700) - 10,
	               city.yields()[City::food_eaten] + city.yields()[City::food_surplus], i32(form + 0x6700) - 10);
	direct_at<city_form_draw_food>(c, depth, self);
	{
		const auto box = [&](uint32_t k) { return Field<int32_t>(c.mem, stock_box + 4 * k); };
		for (uint32_t k = 0; k < 4; ++k) box(k) = i32(form + 0x675c + 4 * k);
		const int32_t cost = food_cost();
		const int32_t half = static_cast<int32_t>((u32(size_level()) + 1) * u32(cost) * 2) / 2;
		if (method_at(c, depth, civ3_city_count_improvements_with_flag, city.addr, {0x200}) && city.food() >= half) {
			// With a granary [guess]: the half that it keeps after the city
			// grows above, the rest below, a line between them.
			box(1) = (box(3) - box(1)) / 2 + box(1) + 4;
			const int32_t per = static_cast<int32_t>(u32(size_level()) * 2 + 2);
			// The count and its food wrap as the original's registers do.
			uint32_t count = u32(food_cost() / 2);
			int32_t mark = -1;
			if (count != 0)
				for (uint32_t v = count * u32(per); static_cast<int32_t>(v) < half; v += u32(per)) {
					++count;
					mark = half;
					if (count == 0) break;
				}
			stock(6, stock_box, per, static_cast<int32_t>(count), half, mark);
			const int32_t x = box(0) + 3;
			const uint32_t text = text_at(0x9890);
			const int32_t end = text ? draw_text(text, x, box(1) - 8) : x;
			const uint32_t color = jgl_rgb565() ? 0x80000400u : 0x80000200u;
			const int32_t y = box(1) - 4;
			method_at(c, depth, civ3_surface_draw_line, surface, {u32(end + 4), u32(y), u32(box(2) - 0x28), u32(y), color});
			const int32_t box_top = i32(form + 0x6760);
			box(1) = box_top;
			box(3) = (i32(form + 0x6768) - box_top) / 2 + box_top - 4;
			stock(6, stock_box, per, static_cast<int32_t>(count), static_cast<int32_t>(u32(city.food()) - u32(half)), mark);
		} else {
			stock(6, stock_box, static_cast<int32_t>(u32(size_level()) * 2 + 2), cost_factor, city.food(), -1);
		}
	}

	// The commerce: its sum with what corruption takes, the corruption, then
	// each of tax, science and luxury with its rate.
	heading_number(0x9860, i32(form + 0x670c) + 0xc, i32(form + 0x6710) + 8,
	               city.yields()[City::commerce_net] + city.yields()[City::corruption], i32(form + 0x6710) + 10);
	if (city.yields()[City::corruption] > 0) {
		rc::wr8(c.mem, temp, 0);
		append_number(city.yields()[City::corruption]);
		draw_text(temp, i32(form + 0x674c) + 5, i32(form + 0x6758) + 10);
	}
	static constexpr struct { int32_t kind; uint32_t rate; int32_t dy; } rates[] = {
	    {2, offsetof(PlayerLayout, tax_rate), 0x1b},
	    {1, offsetof(PlayerLayout, science_rate), 0x3b},
	    {0, offsetof(PlayerLayout, luxury_rate), 0x5b},
	};
	const auto commerce = [&](int32_t kind) { return direct_at<cities::net_commerce>(c, depth, city, kind, true); };
	for (const auto& r : rates) {
		rc::wr8(c.mem, temp, 0);
		append_number(commerce(r.kind));
		append(globals::str_space);
		append(globals::str_open_paren);
		append_number(i32(owner().addr + r.rate) * 10);
		append(text_at(0x9884));
		append(globals::str_close_paren);
		method_at(c, depth, civ3_surface_draw_text_right, surface,
		          {temp, u32(i32(form + 0x6714) + 0x3c), u32(i32(form + 0x6710) + r.dy), u32(std::strlen(ptr(c, temp)))});
	}
	// Their icons, from the right of their boxes, and each row's sign past
	// it.
	{
		const int32_t w = i32(form + 0x5cf4);
		static constexpr struct { uint32_t box; int32_t kind; uint32_t sign; } rows[] = {
		    {0x671c, 2, 0x60a4}, {0x672c, 1, 0x5cb0}, {0x673c, 0, 0x5e94}};
		for (const auto& r : rows) {
			const int32_t y = i32(form + r.box + 4);
			int32_t x = i32(form + r.box + 8) - w;
			const int32_t step = step_of(commerce(r.kind), w, i32(form + r.box + 8) - i32(form + r.box));
			for (int32_t k = 0; k < commerce(r.kind); ++k, x = static_cast<int32_t>(u32(x) - u32(step))) sprite(form + 0x5cdc, x, y);
			sprite(form + r.sign, i32(form + r.box + 8) + 0xf, i32(form + r.box + 4));
		}
	}
	// The corruption's, from the left, as far apart as the commerce's.
	{
		int32_t x = i32(form + 0x674c);
		const int32_t y = i32(form + 0x6750);
		const int32_t step = step_of(city.yields()[City::corruption], i32(form + 0x5cf4), i32(form + 0x6754) - x);
		for (int32_t k = 0; k < city.yields()[City::corruption]; ++k, x = static_cast<int32_t>(u32(x) + u32(step))) sprite(form + 0x5d08, x, y);
	}
	method_at(c, depth, civ3_city_form_draw_luxuries, form);

	// The strategic resources the city has, each with the count its owner
	// has to spare plus one; or, where there are more than 8, the button
	// that shows them.
	font_style(0xc);
	if (const uint32_t text = text_at(0x9850)) draw_text(text, left + 0x11, top + 8);
	font_style(0xa);
	const auto goods = [&] { return Ptr<biq::Resource>(c.mem, globals::scenario_goods); };
	const auto strategic = [&](int32_t g) {
		return direct_at<cities::has_resource>(c, depth, city, g) &&
		       static_cast<uint8_t>(method_at(c, depth, civ3_resource_is_strategic, goods()[u32(g)].addr));
	};
	const auto good_count = [&] { return Field<int32_t>(c.mem, globals::scenario_good_count).get(); };
	int32_t held = 0;
	for (int32_t g = good_count() - 1; g >= 0; --g)
		if (strategic(g)) ++held;
	const bool more = held > 8;
	const uint32_t more_button = form + 0x5090;
	if (more) {
		virtual_at(c, depth, more_button, 4, {0});
	} else {
		int32_t x = left + 6;
		const auto icon = [&](int32_t g) {
			return method_at(c, depth, civ3_map_resource_sprite, globals::map_grid_object, {u32(goods()[u32(g)].icon()), 0});
		};
		for (int32_t g = good_count() - 1; g >= 0; --g) {
			if (!strategic(g)) continue;
			sprite(icon(g), x, top + 0x15);
			rc::wr8(c.mem, temp, 0);
			const uint32_t spare = player(c, City(c, self.city()).owner()).unknown_1618().get();
			append_number(rc::rd8(c.mem, spare + u32(g)) + 1);
			const int32_t h = i32(icon(g) + 0x1c);
			method_at(c, depth, civ3_surface_draw_text_centered, surface,
			          {temp, u32(x), u32(h + top + 0x15), 0x31, u32(std::strlen(ptr(c, temp)))});
			x += 0x24;
		}
		virtual_at(c, depth, more_button, 8);
	}

	// The units in the city, with the scroll bar where they overflow.
	font_style(0xc);
	if (const uint32_t text = text_at(0x98bc)) draw_text(text, i32(form + CityForm::list_box_at) + 9, top + 0x2cf);
	{
		rc::wr32(c.mem, units_first, 0);
		rc::wr32(c.mem, units_rows, 0);
		const uint32_t lb = form + CityForm::list_box_at;
		rc::wr32(c.mem, units_box, rc::rd32(c.mem, lb));
		rc::wr32(c.mem, units_box + 4, u32(i32(lb + 4) + 0x10));
		rc::wr32(c.mem, units_box + 8, rc::rd32(c.mem, lb + 8));
		rc::wr32(c.mem, units_box + 0xc, rc::rd32(c.mem, lb + 0xc));
		const uint32_t scroll = form + 0x68bc;
		if (static_cast<uint8_t>(method_at(c, depth, civ3_city_draw_units, city.addr,
		                                   {surface, units_box, text_at(CityForm::unknown_96ac_at), units_first, 0,
		                                    units_rows}))) {
			method_at(c, depth, civ3_scroll_bar_set_range, scroll, {0, rc::rd32(c.mem, units_rows)});
			rc::wr32(c.mem, form + 0x96b0, rc::rd32(c.mem, units_rows));
			method_at(c, depth, civ3_scroll_bar_set_position, scroll, {text_at(CityForm::unknown_96ac_at)});
			if (!method_at(c, depth, civ3_window_shown, scroll)) virtual_at(c, depth, scroll, 4, {0});
		} else {
			virtual_at(c, depth, scroll, 8);
		}
	}

	// The pollution's icons.
	font_style(0xc);
	if (const uint32_t text = text_at(0x986c)) draw_text(text, left + 0xa2, top + 0x2cf);
	if (const int32_t pollution = direct_at<cities::total_pollution>(c, depth, city); pollution > 0) {
		int32_t x = left + 0xa2;
		const int32_t y = i32(form + 0x6860) + 0xc;
		const int32_t step = step_of(pollution, i32(form + 0x5e80), i32(form + 0x6864) - x);
		for (int32_t k = pollution; k > 0; --k, x = static_cast<int32_t>(u32(x) + u32(step))) sprite(form + 0x5e68, x, y);
	}
	// What is left in the text buffer, on the first button's surface.
	method_at(c, depth, civ3_surface_draw_text, form + 0x19f0 + Form::surface_at,
	          {temp, u32(left), u32(top + 0x64), u32(std::strlen(ptr(c, temp)))});
	for (const uint32_t at : {0x19f0u, 0x3c14u, 0x49bcu, 0x42e8u}) redraw(at);
	if (more) redraw(0x5090);

	// The production: its picture, its turns, the buttons and the lists, and
	// its stock of shields.
	const int32_t type = city.order().type(), id = city.order().id();
	method_at(c, depth, civ3_city_form_draw_production_art, form, {u32(type), u32(id), form + 0x19f0});
	direct_at<city_form_print_production>(c, depth, self, gaddr<char>(production), 0x100);
	{
		const int32_t y = i32(form + 0x6770) - 9, x = i32(form + 0x676c);
		const int32_t w = i32(form + 0x6774) - x;
		const uint32_t f = call_at(c, depth, civ3_font_get, {0xa, 0, 0});
		const uint32_t line = production + 0x100;
		method_at(c, depth, civ3_surface_draw_text_centered_in, surface,
		          {f, line, u32(x), u32(y), u32(w), u32(std::strlen(ptr(c, line)))});
	}
	const uint32_t hurry = form + 0x20c4;
	if (!Field<uint8_t>(c.mem, globals::game_setup_unknown_1a72)) {
		virtual_at(c, depth, hurry, 4, {0});
		redraw(0x20c4);
	} else {
		virtual_at(c, depth, hurry, 8);
	}
	for (const uint32_t at : {0x2798u, 0x2e6cu, 0x3540u}) redraw(at);
	// The production list and the queue, virtual bases.
	for (const auto& [shown, at] : {std::pair{0x19c5u, CityForm::production_list_at + 4}, std::pair{0x19ccu, CityForm::queue_box_at}})
		if (rc::rd8(c.mem, form + shown)) redraw(at + rc::rd32(c.mem, rc::rd32(c.mem, form + at) + 4));
	int32_t cost = 0;
	if (type == City::improvement) {
		cost = static_cast<int32_t>(method_at(c, depth, civ3_player_improvement_cost, owner().addr, {u32(id), 0}));
		if (Ptr<biq::Building>(c.mem, globals::scenario_buildings)[u32(id)].flags() & 0x80000) cost = 0;
	} else if (type == City::unit) {
		cost = static_cast<int32_t>(method_at(c, depth, civ3_player_unit_cost, owner().addr, {u32(id), 0}));
	}
	const auto shields = static_cast<int32_t>(method_at(c, depth, civ3_city_shields_toward_order, city.addr));
	if (cost_factor == 0 || (cost_factor == -1 && cost == INT32_MIN)) divide_error(c, "city_form_draw");
	stock(4, form + 0x676c, cost / cost_factor, cost_factor, shields, cost);
}

} // namespace civ3::ui

CIV3_ADAPTER(city_form_refresh, civ3::ui::city_form_refresh);
CIV3_ADAPTER(city_form_draw_yields, civ3::ui::city_form_draw_yields);
CIV3_ADAPTER(city_form_draw_border, civ3::ui::city_form_draw_border);
CIV3_ADAPTER(city_form_draw_food, civ3::ui::city_form_draw_food);
CIV3_ADAPTER(city_form_draw_improvement_icons, civ3::ui::city_form_draw_improvement_icons);
CIV3_ADAPTER(city_form_print_production, civ3::ui::city_form_print_production);
CIV3_ADAPTER(city_form_show, civ3::ui::city_form_show);
CIV3_ADAPTER(city_form_key_down, civ3::ui::city_form_key_down);
CIV3_ADAPTER(city_form_mouse_move, civ3::ui::city_form_mouse_move);
CIV3_ADAPTER(city_form_load_art, civ3::ui::city_form_load_art);
CIV3_ADAPTER(city_form_draw, civ3::ui::city_form_draw);
