// The city screen (civ3/include/civ3/ui/city_form.h).

#include "civ3/crt/format.h"
#include "civ3/crt/strings.h"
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
#include "civ3/ui/map_renderer.h"
#include "civ3/ui/city_draw.h"
#include "civ3/ui/advisors_form.h"
#include "civ3/ui/city_form.h"
#include "civ3/ui/popup.h"
#include "civ3/ui/regions.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/main_screen.h"

CIV3_HAND_WRITTEN(scenario_unit_art_path);
CIV3_RECOMPILED(unit_art_load_animation);
CIV3_HAND_WRITTEN(map_draw_tile_yields);
CIV3_HAND_WRITTEN(sprite_draw);
CIV3_HAND_WRITTEN(map_neighbor_index);
CIV3_HAND_WRITTEN(surface_draw_line);
CIV3_HAND_WRITTEN(clamp_int);
CIV3_HAND_WRITTEN(window_shown);
CIV3_HAND_WRITTEN(surface_width);
CIV3_HAND_WRITTEN(city_tourism);
CIV3_HAND_WRITTEN(culture_building_points);
CIV3_HAND_WRITTEN(player_improvement_cost);
CIV3_HAND_WRITTEN(player_unit_cost);
CIV3_HAND_WRITTEN(is_multiplayer);
CIV3_HAND_WRITTEN(game_has_debug_bit);
CIV3_HAND_WRITTEN(form_clear);
CIV3_HAND_WRITTEN(main_gui_close);
CIV3_HAND_WRITTEN(main_screen_center_on);
CIV3_HAND_WRITTEN(city_can_draft);
CIV3_RECOMPILED(animator_run);
CIV3_HAND_WRITTEN(tutorial_city_screen_lessons);
CIV3_HAND_WRITTEN(close_popups);
CIV3_HAND_WRITTEN(tooltip_hide);
CIV3_HAND_WRITTEN(play_sound_effect);
CIV3_HAND_WRITTEN(governor_open);
CIV3_HAND_WRITTEN(city_order_cost);
CIV3_HAND_WRITTEN(city_hurry);
CIV3_HAND_WRITTEN(window_set_cursor_image);
CIV3_HAND_WRITTEN(window_set_cursor);
CIV3_HAND_WRITTEN(feedback_on);
CIV3_HAND_WRITTEN(feedback_play);
CIV3_HAND_WRITTEN(form_fill_area);
CIV3_HAND_WRITTEN(window_invalidate);
CIV3_HAND_WRITTEN(window_show_tip);
CIV3_HAND_WRITTEN(resource_is_luxury);
CIV3_HAND_WRITTEN(font_get);
CIV3_HAND_WRITTEN(surface_set_font);
CIV3_HAND_WRITTEN(surface_text_width);
CIV3_HAND_WRITTEN(surface_construct);
CIV3_HAND_WRITTEN(surface_destruct);
CIV3_HAND_WRITTEN(surface_release);
CIV3_HAND_WRITTEN(surface_init);
CIV3_HAND_WRITTEN(pcx_read);
CIV3_HAND_WRITTEN(sprite_from_surface);
CIV3_HAND_WRITTEN(text_buffer_check_ptr);
CIV3_HAND_WRITTEN(text_reader_construct);
CIV3_HAND_WRITTEN(text_reader_init);
CIV3_HAND_WRITTEN(text_reader_open);
CIV3_HAND_WRITTEN(text_reader_read_line);
CIV3_HAND_WRITTEN(text_reader_base_destruct);
CIV3_HAND_WRITTEN(region_map_add);
CIV3_HAND_WRITTEN(player_food_cost_factor);
CIV3_HAND_WRITTEN(surface_set_style0);
CIV3_HAND_WRITTEN(surface_draw_text);
CIV3_HAND_WRITTEN(window_fill_rect);
CIV3_HAND_WRITTEN(surface_draw_text_fit);
CIV3_HAND_WRITTEN(city_count_improvements_with_flag);
CIV3_HAND_WRITTEN(surface_draw_text_right);
CIV3_HAND_WRITTEN(resource_is_strategic);
CIV3_HAND_WRITTEN(surface_draw_text_centered);
CIV3_HAND_WRITTEN(surface_draw_text_centered_in);
CIV3_HAND_WRITTEN(city_shields_toward_order);

namespace civ3::ui {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t s32(uint32_t v) { return static_cast<int32_t>(v); }

// The surface the screen draws on, its window's.
uint32_t surface_of(CityForm self) { return self.addr ? self.addr + Form::surface_at : 0; }

} // namespace

// The unit's animation of its owner's era that the screen shows while the
// city builds the unit.
namespace {

void load_animation_of(rc::Cpu& c, CityForm self, int32_t type) {
	const City city(c, self.city());
	rc::wr8(c.mem, globals::temp_str, 0);
	const uint32_t owner = city.owner();
	method_at(c, 0, civ3_scenario_unit_art_path, globals::scenario,
	          {u32(type), u32(player(c, owner).era()), globals::temp_str, owner});
	method_at(c, 0, civ3_unit_art_load_animation, globals::unit_art,
	          {globals::temp_str, self.unit_animation().addr, u32(City(c, self.city()).owner()),
	           0xffffffff, 0xffffffff, 0});
}

} // namespace

void load_unit_animation(rc::Cpu& c, CityForm self) { load_animation_of(c, self, City(c, self.city()).order().id()); }

bool city_form_load_unit_art(rc::Cpu& c, CityForm self, int32_t type) {
	load_animation_of(c, self, type);
	return self.unit_animation().unknown_111() != 0;
}

void city_form_draw_citizens(rc::Cpu& c, CityForm self) {
	direct<city_draw_citizens>(c, City(c, self.city()), self.addr ? self.form().surface().addr : 0,
	                           UiRect(c, self.citizens_box().addr), uint8_t{0});
}

void city_form_refresh(rc::Cpu& c, CityForm self) {
	direct<city_form_list_refresh>(c, self.production_list());
	if (City(c, self.city()).order().type() == City::unit) load_unit_animation(c, self);
	call_virtual(c, self.addr, Window::refresh);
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
			const uint32_t color = virtual_at(c, depth, rc::rd32(c.mem, globals::jgl), jgl_object::is_rgb565) == 1 ? 0x8000ffffu : 0x80007fffu;
			const int32_t th = h(), tw = w();
			method_at(c, depth, civ3_surface_draw_line, self.addr + Form::surface_at,
			          {u32(sx.get() + tw / 2 * ox), u32(sy.get()), u32(sx.get()), u32(sy.get() + th / 2 * oy), color});
		}
	}
}

void city_form_draw_food(rc::Cpu& c, CityForm self) {
	const auto city = [&] { return City(c, self.city()); };
	const auto width = [&](Sprite sprite) { return sprite.width().get(); };
	const auto height = [&](Sprite sprite) { return sprite.height().get(); };
	const auto draw = [&](Sprite sprite, int32_t x, int32_t y) {
		call_method(c, civ3_sprite_draw, sprite.addr, {surface_of(self), u32(x), u32(y), 0});
	};
	// The food eaten, from the left.
	{
		const Sprite icon = self.icons()[CityForm::food_eaten_icon];
		const civ3::Array<civ3::Field<int32_t>, 4> box = self.eaten_box();
		const int32_t room = box[2] - box[0], w = width(icon), n = city().yields()[0];
		int32_t step = w;
		if (n > 1 && static_cast<int32_t>(u32(n) * u32(w)) > room)
			step = static_cast<int32_t>(call(c, civ3_clamp_int, {u32((room - w) / (n - 1)), 1, u32(w)}));
		for (int32_t k = 0, at = 0; k < city().yields()[0]; ++k, at += step)
			draw(icon, box[0] + at, ((box[3] - box[1]) >> 1) - (height(icon) >> 1) + box[1]);
	}
	// The surplus, from the right.
	{
		const Sprite icon = self.icons()[CityForm::food_icon];
		const civ3::Array<civ3::Field<int32_t>, 4> box = self.surplus_box();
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
	direct<city_form_load_improvement_art>(c, CityForm(c, form));
	const Sprite icon = Ptr<Sprite>(c.mem, globals::building_icons)[u32(building)];
	if (!call_method(c, civ3_window_shown, form)) return;
	const uint32_t surface = list ? list + Form::surface_at : 0;
	const auto draw = [&](Sprite sprite, int32_t px, int32_t py) {
		call_method(c, civ3_sprite_draw, sprite.addr, {surface, u32(px), u32(py), 0});
	};
	draw(icon, x, y);
	const int32_t icon_width = icon.width();
	const auto room = static_cast<int32_t>(call_method(c, civ3_surface_width, list + Form::surface_at));
	const int32_t quarter = (room - 10 - icon_width) / 4;
	const auto middle = [&] { return icon.height() / 2 + y; };
	const City city(c, rc::rd32(c.mem, globals::city_form_city));
	const Player owner = player(c, city.owner());
	// A group of n small icons from `at` to `end`, each its width apart or
	// squeezed together to fit (by its trimmed width, its origin above the
	// middle): the first two clamped by clamp_int, the rest at least 1 even
	// where the icon is narrower.
	int32_t at = x + icon.width() - 2, end = at + quarter, step = 0;
	const auto group = [&](uint32_t at_sprite, int32_t n, int32_t from, bool clamp_call, int32_t mid) {
		const Sprite sprite(c, at_sprite);
		const int32_t w = sprite.trimmed_width(), room_left = end - from;
		step = w;
		if (n > 1 && static_cast<int32_t>(u32(w) * u32(n)) > room_left) {
			const int32_t v = (room_left - w) / (n - 1);
			step = clamp_call ? static_cast<int32_t>(call(c, civ3_clamp_int, {u32(v), 1, u32(w)}))
			                  : w < 1 || v < 1 ? 1 : v > w ? w : v;
		}
		for (int32_t k = n; k > 0; --k, at += step) draw(sprite, at, mid - sprite.origin_y());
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
	append(self.section_labels()[CityForm::turns_before_label]);
	append(globals::str_space);
	const auto turns = [&] { return direct_at<cities::turns_to_build>(c, depth, City(c, self.city()), type, id, true); };
	civ3::crt::write_decimal(c, digits, turns());
	append(digits);
	append(globals::str_space);
	append(self.section_labels()[turns() == 1 ? CityForm::turn_label : CityForm::turns_label]);
	// Its second line, after the first's 0x100 bytes.
	copy_str(c, out.addr + 0x100, temp);
}

void city_form_show(rc::Cpu& c, CityForm self, uint32_t city_addr, int32_t opener) {
	if (!city_addr || self.open()) return;
	self.unknown_19d0() = 0;
	self.first_unit_row() = 0;
	self.yields_dirty() = 0;
	self.hover_tile() = 0;
	// What the screen restores as it closes.
	Field<uint8_t>(c.mem, globals::city_form_kept_log) = Field<uint8_t>(c.mem, globals::main_gui_open) != 0;
	Field<uint8_t>(c.mem, globals::city_form_kept_zoom) = Field<uint8_t>(c.mem, globals::map_zoomed);
	Field<uint32_t>(c.mem, globals::battle_shown) |= 1;
	const auto shown = [&](uint32_t w) { return call_method(c, civ3_window_shown, w) != 0; };
	Field<uint8_t>(c.mem, globals::city_form_kept_domestic_advisor) = shown(globals::domestic_advisor);
	const bool b = shown(globals::military_advisor);
	Field<uint8_t>(c.mem, globals::city_form_shift_held) = 0;
	Field<uint8_t>(c.mem, globals::city_form_kept_military_advisor) = b;
	self.opener() = opener;
	self.city() = city_addr;
	direct<city_form_center>(c, self);
	if (City(c, self.city()).order().type() == City::unit) load_unit_animation(c, self);
	const uint32_t jgl = self.form().surface().jgl_surface();
	call_method(c, civ3_form_clear, self.addr, {jgl ? call_virtual(c, jgl, jgl_surface::clear_colour) : 0xff});
	if (shown(globals::advisors) && direct<advisors_can_close>(c, AdvisorsForm(c, globals::advisors))) {
		call_virtual(c, globals::advisors, Window::end_modal);
		direct<window_close>(c, Window(c, globals::advisors));
	}
	call_method(c, civ3_main_gui_close, globals::main_gui, {0});
	const City city(c, self.city());
	Field<uint32_t>(c.mem, globals::map_city_shown) = city.addr;
	Field<uint8_t>(c.mem, globals::map_zoomed) = 0;
	self.open() = 1;
	call_method(c, civ3_main_screen_center_on, globals::main_screen,
	            {u32(city.x()), u32(city.y() + 2), 0, 1, 0});
	call_virtual(c, self.addr, Window::open, {0});
	// The player's city, or another's for anyone outside a network game
	// with the debug bits' 4.
	const auto controls = [&] {
		return city.owner() == rc::rd32(c.mem, globals::screen_player) ||
		       (!static_cast<uint8_t>(call(c, civ3_is_multiplayer)) &&
		        static_cast<uint8_t>(call_method(c, civ3_game_has_debug_bit, globals::game, {4})));
	};
	const uint32_t draft = self.draft_button().addr;
	if (static_cast<uint8_t>(call_method(c, civ3_city_can_draft, city.addr, {0})) && controls())
		call_virtual(c, draft, 4, {0});
	else
		call_virtual(c, draft, 8);
	call_method(c, civ3_animator_run, globals::animator);
	direct<city_draw_citizens>(c, city, surface_of(self), UiRect(c, self.citizens_box().addr), uint8_t{0});
	call_virtual(c, self.addr, Window::present);
	if (!static_cast<uint8_t>(call(c, civ3_is_multiplayer)) && Field<uint8_t>(c.mem, globals::tutorial_on))
		call_method(c, civ3_tutorial_city_screen_lessons, globals::tutorial);
	// The buttons of the controls: their pictures under the mouse and
	// pressed, and the sound of the mouse over them, for the player's
	// city; the first picture alone and no sound for another's.
	const bool own = controls();
	const std::pair<Button, uint32_t> buttons[] = {{self.next_button(), self.next_pictures().addr},
	                                               {self.previous_button(), self.previous_pictures().addr},
	                                               {self.hurry_button(), self.hurry_pictures().addr},
	                                               {self.governor_button(), self.governor_pictures().addr},
	                                               {self.production_button(), self.production_pictures().addr}};
	for (const auto& [button, pictures] : buttons) {
		for (uint32_t k = 0; k < 3; ++k) button.images()[k] = pictures + (own ? Sprite::size * k : 0);
		button.sound().set(own ? globals::str_mouseoverleft : 0);
	}
	// The strategic resources' button: all three pictures for anyone.
	const Button resources = self.resources_button();
	for (uint32_t k = 0; k < 3; ++k) resources.images()[k] = self.resources_pictures()[k].addr;
	resources.sound().set(own ? globals::str_mouseoverleft : 0);
	call(c, civ3_close_popups, {0});
	call_virtual(c, self.addr, Window::run, {0, 0, 0});
}

// The original folds the character's case, or the key's for a letter, and
// then reads neither: the keys are told apart by `key` alone.
uint32_t city_form_key_down(rc::Cpu& c, CityForm self, uint32_t, uint32_t key) {
	call(c, civ3_tooltip_hide);
	const bool shift = (key >> 16) & 1, ctrl = (key >> 17) & 1;
	key &= 0xfffcffffu;
	const auto k = static_cast<int32_t>(key);
	const auto city = [&] { return City(c, self.city()); };
	const auto multiplayer = [&] { return static_cast<uint8_t>(call(c, civ3_is_multiplayer)) != 0; };
	const auto redraw = [&] { call_virtual(c, self.addr, Window::refresh); };
	const auto queue_set = [&](uint32_t type, uint32_t id, uint32_t at, uint32_t add) {
		direct<city_form_queue_set>(c, self, s32(type), s32(id), s32(at), add);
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
	const auto close = [&] { direct<city_form_close>(c, self); };
	switch (key) {
	case 0x2e: { // Delete
		if (!call_method(c, civ3_window_shown, self.queue_list().box().window().addr)) break;
		const auto rows = [&] () -> civ3::NameList { return self.queue_list().box().base().rows(); };
		const auto selected = [&] { return self.queue_list().box().base().selected().get(); };
		if ((call_import(c, imports::GetAsyncKeyState, {0x10}) >> 8) & 0xff) {
			if (multiplayer()) {
				direct<mp_send_clear_queue>(c, the_mp_object(c), city().id());
				break;
			}
			while (rows().count() >= 2) queue_set(0, ~0u, 0, 0);
		} else {
			queue_set(0, ~0u, u32(selected()), 0);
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
		direct<city_form_previous_city>(c, self);
		break;
	case 0x70: case 0x71: case 0x72: case 0x73: case 0x74: case 0x75:
		call(c, civ3_tooltip_hide);
		self.opener() = k;
		close();
		break;
	case 0x27:
	case 0x66:
		direct<city_form_next_city>(c, self);
		break;
	case 'G':
		if (ctrl) {
			virtual_at(c, 0, globals::map_renderer, MapRenderer::toggle_grid);
			Field<uint8_t>(c.mem, globals::map_redraw) = 1;
			call_method(c, civ3_animator_run, globals::animator);
			direct<city_draw_citizens>(c, City(c, self.city()), surface_of(self), UiRect(c, self.citizens_box().addr), uint8_t{0});
		} else {
			Field<int32_t>(c.mem, globals::governor_city) = city().id();
			call_method(c, civ3_governor_open, globals::governor);
		}
		redraw();
		break;
	case 'Q': {
		if (!call_method(c, civ3_window_shown, self.queue_window().addr)) break;
		const auto kept = [&](uint32_t n) -> civ3::CityOrder { return player(c, rc::rd32(c.mem, globals::screen_player)).kept_queue()[n]; };
		if (shift) {
			// The city's queue kept as the player's, the rest of its nine
			// emptied.
			for (uint32_t n = 0; n < 9; ++n) {
				if (static_cast<int32_t>(n) < city().queue_count()) {
					const CityOrder o = city().queue()[n];
					kept(n).id() = o.id();
					kept(n).type() = o.type();
				} else {
					kept(n).type() = City::nothing;
				}
			}
			break;
		}
		// The kept queue set where the city can build its orders, the
		// city's orders past them taken off.
		uint32_t at = 0;
		for (uint32_t n = 0; n < 9; ++n) {
			const int32_t id = kept(n).id(), type = kept(n).type();
			bool can = false;
			if (type == City::improvement)
				can = direct<cities::can_build_improvement>(c, city(), id, 1u);
			else if (type == City::unit)
				can = direct<cities::can_build_unit>(c, city(), id, true, 0, 0u);
			else
				continue;
			if (!can) continue;
			queue_set(u32(kept(n).type()), u32(kept(n).id()), at++, 1);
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
		direct<cities::add_population>(c, city(), 1, -1);
		// The citizens' box anew for the city's size, up to 16 heads.
		const int32_t x = (Field<int32_t>(c.mem, globals::screen_width) - self.background().width()) / 2;
		const int32_t y = (Field<int32_t>(c.mem, globals::screen_height) - self.background().height()) / 2;
		int32_t heads = 1;
		if (self.city()) heads = (city().population().size() > 15 ? 15 : city().population().size()) + 1;
		const civ3::Array<civ3::Field<int32_t>, 4> box = self.citizens_box();
		const int32_t left = x - 25 * heads + 0x200;
		box[1] = y + 0x1b1;
		box[0] = left;
		box[3] = y + 0x1b1 + 0x32;
		box[2] = left + 2 * (25 * heads + 50);
		redraw();
		break;
	}
	case 'B': {
		if (multiplayer() || multiplayer() || !debug()) break;
		const Popup popup = Popup(c, direct<get_popup_form>(c).addr);
		call_virtual(c, popup.addr, Popup::text_slot, {globals::script_path, globals::str_editorbldg, ~0u, 0, 0x40, 0});
		int32_t listed = 0;
		const auto count = [&] { return static_cast<int32_t>(rc::rd32(c.mem, globals::scenario_building_count)); };
		for (int32_t b = 0; b < count(); ++b) {
			if (static_cast<uint8_t>(direct<cities::has_improvement>(c, city(), b, false))) continue;
			direct<popup_add_choice>(c, popup.choices(),
			                         gaddr<const char>(Ptr<biq::Building>(c.mem, globals::scenario_buildings)[u32(b)].name().addr), b);
			++listed;
		}
		if (!listed) break;
		const int32_t choice = direct<popup_show>(c, popup, 0, 0);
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
	const auto city = [&] { return City(c, self.city()); };
	const auto multiplayer = [&] { return static_cast<uint8_t>(call_at(c, depth, civ3_is_multiplayer)) != 0; };
	const int32_t left = (Field<int32_t>(c.mem, globals::screen_width) - self.background().width()) / 2;
	const int32_t top = (Field<int32_t>(c.mem, globals::screen_height) - self.background().height()) / 2;
	int32_t counter = 0;
	if (city().owner() != rc::rd32(c.mem, globals::screen_player) &&
	    (multiplayer() || !static_cast<uint8_t>(method_at(c, depth, civ3_game_has_debug_bit, globals::game, {4}))))
		return;
	const auto list = [&](uint32_t k) { return self.units_box()[k].get(); };
	if (x < list(0) || x > list(2) || y > list(3) || y < list(1)) self.hover_unit_row() = -1;
	// The cursor set once, then a sound as the mouse enters another region.
	const auto enter = [&](int32_t region) {
		if (!self.cursor_set()) {
			if (the_game(c).preferences() & 0x80000)
				method_at(c, depth, civ3_window_set_cursor_image, form,
				          {globals::city_cursor, rc::rd32(c.mem, globals::city_cursor_x),
				           rc::rd32(c.mem, globals::city_cursor_y)});
			self.cursor_set() = 1;
		}
		if (self.hover_region() == region) return;
		self.hover_region() = region;
		if (call_at(c, depth, civ3_feedback_on)) call_at(c, depth, civ3_feedback_play, {globals::str_mouseoverright});
	};
	const auto region = static_cast<int32_t>(
	    direct_at<region_map_at>(c, depth, self.window().regions(), x, y, gaddr<uint32_t>(region_at), gaddr<uint32_t>(0)));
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
	const UiRect tested(c, rect);
	const auto set_rect = [&](int32_t l, int32_t t, int32_t r, int32_t b) {
		tested.left() = l;
		tested.top() = t;
		tested.right() = r;
		tested.bottom() = b;
	};
	if (in(self.culture_box().addr)) {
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
				const biq::Resource good = Ptr<biq::Resource>(c.mem, globals::scenario_goods)[u32(g)];
				if (static_cast<uint8_t>(method_at(c, depth, civ3_resource_is_luxury, good.addr)) &&
				    direct_at<cities::has_resource>(c, depth, city(), g))
					break;
			}
			enter(0x11);
		} else {
			enter(0x12);
		}
		return;
	}
	// The commerce's box, to 0x300 from the background's left and down to
	// the units' box.
	set_rect(self.commerce_box()[0], self.commerce_box()[1], left + 0x300, list(1));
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
	if (self.cursor_set()) {
		method_at(c, depth, civ3_window_set_cursor, form, {0x7f00});
		self.cursor_set() = 0;
		call_at(c, depth, civ3_tooltip_hide);
		self.unknown_99d8() = -1;
	}
	const uint32_t box = self.citizens_box().addr;
	const auto state = [&] {
		const uint32_t jgl = self.form().surface().jgl_surface();
		return jgl ? virtual_at(c, depth, jgl, jgl_surface::clear_colour) : 0xff;
	};
	const auto controls = [&] {
		if (city().owner() == rc::rd32(c.mem, globals::screen_player)) return true;
		if (multiplayer()) return false;
		Game game = the_game(c);
		if (multiplayer()) game.debug_bits() &= ~0x0cu;
		return (game.debug_bits() & 4) == 4;
	};
	const auto sound = [&](uint32_t name) {
		if (call_at(c, depth, civ3_feedback_on)) call_at(c, depth, civ3_feedback_play, {name});
	};
	// A citizen under the mouse: highlighted, with its tip and the tile it
	// works.
	if (in(box)) {
		const auto n = direct_at<city_citizen_at>(c, depth, city(), x, y, UiRect(c, box));
		const Citizen citizen(c, direct_at<id_list::object>(c, depth, city().citizens(), s32(n)));
		if (citizen.addr) {
			method_at(c, depth, civ3_form_fill_area, form, {box, state()});
			direct_at<city_draw_citizens>(c, depth, city(), surface_of(self), UiRect(c, box), uint8_t{0});
			if (static_cast<int32_t>(direct_at<city_citizen_at>(c, depth, city(), x, y, UiRect(c, box))) !=
			    self.hover_citizen()) {
				direct_at<city_form_draw_yields>(c, depth, self);
				virtual_at(c, depth, form, Window::present);
				self.yields_dirty() = 0;
			}
			// The citizens' regions follow the screen's 0x17.
			const int32_t r = citizen.index() + 0x17;
			if (self.hover_region() != r) {
				self.hover_region() = r;
				sound(controls() && citizen.mood() > Citizen::content
				          ? globals::str_mouseoverleftright
				          : globals::str_mouseoverright);
			}
			direct_at<city_form_citizen_tip>(c, depth, self, x, y, false, false);
			const uint8_t worked = citizen.tile();
			if (!worked) return;
			{
				direct_at<map::neighbor_offset>(c, depth, int32_t{worked}, gaddr<int32_t>(dx_at), gaddr<int32_t>(dy_at));
				const Map map = the_map(c);
				const uint32_t flags = map.wrap_flags();
				int32_t wx = city().x() + Field<int32_t>(c.mem, dx_at).get();
				if (flags & 1) wx = wx < 0 ? wx + map.width() : wx >= map.width() ? wx - map.width() : wx;
				int32_t wy = city().y() + Field<int32_t>(c.mem, dy_at).get();
				if (flags & 2) wy = wy < 0 ? wy + map.height() : wy >= map.height() ? wy - map.height() : wy;
				direct_at<city_form_draw_highlighted_yields>(c, depth, self, wx, wy, int32_t{worked});
				self.yields_dirty() = 1;
			}
			return;
		}
	}
	if (direct_at<city_form_hover_tile>(c, depth, self, x, y)) {
		self.yields_dirty() = 1;
		if (self.tip_shown()) {
			call_at(c, depth, civ3_tooltip_hide);
			self.unknown_19d0() = 0;
			self.tip_shown() = 0;
			self.hover_citizen() = -1;
		}
		virtual_at(c, depth, form, Window::present);
		return;
	}
	// The units' rows of the production list: the unit's name as a tip.
	if (x >= list(0) && x <= list(2) && y <= list(3) && y >= list(1)) {
		if (!in(self.units_box().addr)) return;
		auto row = direct_at<city_form_unit_row_at>(c, depth, self, x, y);
		if (row < 0) return;
		row += self.first_unit_row();
		if (row == self.hover_unit_row()) return;
		const int32_t count = direct_at<map::count_units_at>(c, depth, int32_t{city().x()}, int32_t{city().y()}, 0u, -1, -1, -1);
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
			self.tip_shown() = 1;
			const uint32_t surface = form + Form::surface_at;
			method_at(c, depth, civ3_surface_set_font, surface, {call_at(c, depth, civ3_font_get, {0xc, 0, 0}), 0, 0, 0});
			const auto w = static_cast<int32_t>(method_at(c, depth, civ3_surface_text_width, surface, {globals::temp_str}));
			const UiRect tip(c, tip_rect);
			tip.left() = x - 20;
			tip.top() = y - 20;
			tip.bottom() = y - 20 + 0xc;
			tip.right() = x - 20 + w;
			method_at(c, depth, civ3_window_invalidate, form, {tip_rect});
			const Unit u(c, unit);
			const uint32_t name = u.name().bytes()[0]
			                          ? u.name().addr
			                          : Ptr<biq::UnitType>(c.mem, globals::scenario_unit_types)[u32(u.type())].name().addr;
			method_at(c, depth, civ3_window_show_tip, form, {name, tip_rect});
			if (controls()) sound(globals::str_mouseoverright);
			self.hover_region() = -1;
		}
		self.hover_unit_row() = row;
		return;
	}
	if (self.yields_dirty()) {
		direct_at<city_form_draw_yields>(c, depth, self);
		virtual_at(c, depth, form, Window::present);
		self.yields_dirty() = 0;
		self.hover_tile() = 0;
	}
	if (self.tip_shown()) {
		call_at(c, depth, civ3_tooltip_hide);
		self.unknown_19d0() = 0;
		self.tip_shown() = 0;
		self.hover_citizen() = -1;
	}
	if (self.citizens_due()) {
		method_at(c, depth, civ3_form_fill_area, form, {box, state()});
		direct_at<city_draw_citizens>(c, depth, city(), surface_of(self), UiRect(c, box), uint8_t{0});
		virtual_at(c, depth, form, Window::present);
		self.citizens_due() = 0;
	}
	self.hover_region() = -1;
}

void city_form_load_art(rc::Cpu& c, CityForm self) {
	// The picture's surface, the text reader and a line's copy, where the
	// original's frame has them; the calls go below it.
	constexpr uint32_t depth = 0x614;
	const uint32_t surface = c.esp - 0x5e0, reader = c.esp - 0x328, line_copy = c.esp - 0x10c;
	method_at(c, depth, civ3_surface_construct, surface);
	method_at(c, depth, civ3_surface_init, surface,
	          {rc::rd32(c.mem, globals::screen_width), rc::rd32(c.mem, globals::screen_height), 0, 1, 0, 0});
	using Box = Array<Field<int32_t>, 4>;
	// A picture read where the scenario resolves it to another path than
	// the one kept at `paths[kept]`.
	const auto read = [&](uint32_t name, CityForm::Path kept) {
		const uint32_t path =
		    direct_at<paths::scenario_resolve>(c, depth, Scenario(c, globals::scenario), gaddr<const char>(name), true).addr;
		const uint32_t last = self.paths()[kept].addr;
		if (!strcasecmp(ptr(c, path), ptr(c, last))) return false;
		copy_str(c, last, path);
		method_at(c, depth, civ3_pcx_read, surface, {path, 0, 0, 0x100, 2});
		return true;
	};
	const auto jgl_size = [&](uint32_t slot) {
		const uint32_t jgl = Surface(c, surface).jgl_surface();
		return jgl ? static_cast<int32_t>(virtual_at(c, depth, jgl, slot)) : 0;
	};
	const auto cut = [&](Sprite sprite, int32_t x, int32_t y, int32_t w, int32_t h) {
		method_at(c, depth, civ3_sprite_from_surface, sprite.addr, {surface, u32(x), u32(y), u32(w), u32(h), 1, 1});
	};
	// The whole picture, its height asked first.
	const auto whole = [&](Sprite sprite) {
		const int32_t h = jgl_size(jgl_surface::height), w = jgl_size(jgl_surface::width);
		cut(sprite, 0, 0, w, h);
	};
	const auto label = [&](uint32_t offset) {
		return method_at(c, depth, civ3_text_buffer_check_ptr, globals::text_buffer,
		                 {rc::rd32(c.mem, rc::rd32(c.mem, globals::text_labels) + offset)});
	};
	// A button made in its box, its three pictures, and the label's
	// tooltip (copied to temp_str first).
	const auto button = [&](Button b, int32_t id, Box box, Array<Sprite, 3> pictures) {
		direct_at<button_create>(c, depth, b, gaddr<const char>(0), id, box[0], box[1], box[2] - box[0], box[3] - box[1],
		                         gaddr<void>(self.addr), 0u);
		for (uint32_t k = 0; k < 3; ++k) b.images()[k] = pictures[k].addr;
	};
	const auto tooltip = [&](Button b, uint32_t offset) {
		rc::wr8(c.mem, globals::temp_str, 0);
		copy_str(c, globals::temp_str, label(offset));
		direct_at<button_set_tooltip>(c, depth, b, gaddr<const char>(globals::temp_str));
	};
	const auto set_box = [&](Box box, int32_t l, int32_t t, int32_t r, int32_t b) {
		box[0] = l;
		box[1] = t;
		box[2] = r;
		box[3] = b;
	};

	if (read(globals::str_art_city_background, CityForm::background_path)) whole(self.background());
	const int32_t left = (Field<int32_t>(c.mem, globals::screen_width) - self.background().width()) / 2;
	const int32_t top = (Field<int32_t>(c.mem, globals::screen_height) - self.background().height()) / 2;
	if (read(globals::str_art_city_icons, CityForm::icons_path)) {
		// 25 icons in a row, the picture's width split among them.
		const int32_t w = (jgl_size(jgl_surface::width) - 1) / 25, h = jgl_size(jgl_surface::height);
		for (int32_t k = 0, x = 1; k < 25; ++k, x += w) cut(self.icons()[u32(k)], x, 1, w - 1, h - 2);
	}
	if (read(globals::str_art_city_buttons, CityForm::buttons_path)) {
		// The previous button's three pictures then the next's, in two
		// columns of three.
		uint32_t sprite = self.previous_pictures().addr;
		for (int32_t x = 1; x < 0x59; x += 0x2c)
			for (int32_t y = 1; y < 0x91; y += 0x30, sprite += Sprite::size) cut(Sprite(c, sprite), x, y, 0x2b, 0x30);
		set_box(self.previous_box(), left + 0x170, top + 0x23, left + 0x198, top + 0x4b);
		button(self.previous_button(), CityForm::previous_id, self.previous_box(), self.previous_pictures());
		tooltip(self.previous_button(), labels::previous_city);
		self.previous_button().unknown_630() = 0;
		set_box(self.next_box(), left + 0x261, top + 0x23, left + 0x289, top + 0x4b);
		button(self.next_button(), CityForm::next_id, self.next_box(), self.next_pictures());
		tooltip(self.next_button(), labels::next_city);
		self.next_button().unknown_630() = 0;
	}
	if (read(globals::str_art_city_xandview, CityForm::xandview_path)) {
		for (int32_t k = 0, x = 0; x < 0xd8; ++k, x += 0x48) cut(self.city_view_pictures()[u32(k)], x, 1, 0x48, 0x2a);
		const Sprite view = self.city_view_pictures()[0];
		set_box(self.city_view_box(), left + 0x367, top + 0x16, left + 0x367 + view.width(), view.height() + top + 0x16);
		button(self.city_view_button(), CityForm::city_view_id, self.city_view_box(), self.city_view_pictures());
		tooltip(self.city_view_button(), labels::city_view);
		self.city_view_button().unknown_630() = 0;
		for (int32_t k = 0, x = 1; x < 0x70; ++k, x += 0x25) cut(self.close_pictures()[u32(k)], x, 0x2d, 0x25, 0x2d);
		// A square of the first picture's width.
		const int32_t side = self.close_pictures()[0].width();
		set_box(self.close_box(), left + 0x3bc, top + 0x16, left + 0x3bc + side, top + 0x16 + side);
		button(self.close_button(), CityForm::close_id, self.close_box(), self.close_pictures());
	}
	// A button's box of its picture's size at an offset from the screen.
	const auto placed = [&](Box box, int32_t w, int32_t h, int32_t dx, int32_t dy) {
		set_box(box, 0, 0, w, h);
		set_box(box, left + dx, box[1] + top + dy, box[2] + left + dx, box[3] + top + dy);
	};
	if (read(globals::str_art_city_hurry, CityForm::hurry_path)) {
		for (int32_t k = 0, x = 0; x < 0x54; ++k, x += 0x1c) cut(self.hurry_pictures()[u32(k)], x + 1 + k, 0, 0x1c, 0x1c);
		placed(self.hurry_box(), 0x1c, 0x1c, 0x35c, 0x208);
		button(self.hurry_button(), CityForm::hurry_id, self.hurry_box(), self.hurry_pictures());
		tooltip(self.hurry_button(), labels::hurry_production);
		self.hurry_button().unknown_630() = 0;
	}
	if (read(globals::str_art_city_xandview, CityForm::resources_path)) {
		for (int32_t k = 0, x = 0; x < 0xd8; ++k, x += 0x48) cut(self.resources_pictures()[u32(k)], x, 1, 0x48, 0x2a);
		const Sprite first = self.resources_pictures()[0];
		placed(self.resources_box(), first.width(), first.height(), 0x11, 0x28);
		button(self.resources_button(), CityForm::resources_id, self.resources_box(), self.resources_pictures());
		tooltip(self.resources_button(), labels::strategic_resources);
		self.resources_button().unknown_630() = 0;
	}
	if (read(globals::str_art_city_govern, CityForm::govern_path)) {
		for (int32_t k = 0, x = 1; x < 0x58; ++k, x += 0x1d) cut(self.governor_pictures()[u32(k)], x, 0, 0x1c, 0x1c);
		placed(self.governor_box(), 0x1c, 0x1c, 0x345, 0x208);
		button(self.governor_button(), CityForm::governor_id, self.governor_box(), self.governor_pictures());
		tooltip(self.governor_button(), labels::contact_governor);
		self.governor_button().unknown_630() = 0;
	}
	if (read(globals::str_art_city_draft, CityForm::draft_path)) {
		for (int32_t k = 0, x = 1; x < 0x3d; ++k, x += 0x14) cut(self.draft_pictures()[u32(k)], x, 1, 0x14, 0x15);
		placed(self.draft_box(), 0x14, 0x15, 0x376, 0x20c);
		button(self.draft_button(), CityForm::draft_id, self.draft_box(), self.draft_pictures());
		tooltip(self.draft_button(), labels::draft_citizen);
		self.draft_button().unknown_630() = 0;
	}
	if (read(globals::str_art_city_icons42, CityForm::icons42_path))
		for (int32_t k = 0, x = 1; x < 0xad; ++k, x += 0x2b) cut(self.large_icons()[u32(k)], x, 1, 0x2a, 0x2a);
	const std::pair<uint32_t, CityForm::Path> bar_files[] = {
	    {globals::str_art_city_queuebase, CityForm::queuebase_path}, {globals::str_art_city_queue_box, CityForm::queue_box_path},
	    {globals::str_art_city_queue_bar, CityForm::queue_bar_path}, {globals::str_art_city_bottom_bar, CityForm::bottom_bar_path},
	    {globals::str_art_city_bottom_alpha, CityForm::bottom_alpha_path}, {globals::str_art_city_top_bar, CityForm::top_bar_path},
	    {globals::str_art_city_top_alpha, CityForm::top_alpha_path}};
	const Sprite bars[] = {self.queue_base(), self.queue_box(), self.queue_bar(), self.bottom_bar(),
	                       self.bottom_alpha(), self.top_bar(), self.top_alpha()};
	for (uint32_t k = 0; k < 7; ++k)
		if (read(bar_files[k].first, bar_files[k].second)) whole(bars[k]);
	if (read(globals::str_art_city_prod, CityForm::prod_path)) {
		for (int32_t k = 0, x = 0; x < 0x159; ++k, x += 0x73) cut(self.production_pictures()[u32(k)], x + k, 0, 0x73, 0x5f);
		const Sprite first = self.production_pictures()[0];
		set_box(self.production_box(), left + 0x389, top + 0x204, left + 0x389 + first.width(), top + 0x204 + first.height());
		const Button production = self.production_button();
		button(production, CityForm::production_id, self.production_box(), self.production_pictures());
		production.control().unknown_5ec() = 0;
		production.control().unknown_5f0() = 0x20;
		tooltip(production, labels::production);
		production.unknown_630() = 0;
	}
	if (read(globals::str_art_city_pophead, CityForm::pophead_path)) whole(self.citizens_head());
	if (read(globals::str_art_city_luxuries, CityForm::luxuries_path)) {
		// Cells of 22 pixels, at most 8 across, in an array of the heap,
		// the old one deleted.
		int32_t cols = jgl_size(jgl_surface::width) / 0x16;
		cols = cols < 8 ? jgl_size(jgl_surface::width) / 0x16 : 8;
		int32_t rows = jgl_size(jgl_surface::height) / 0x16;
		if (const uint32_t old = self.luxury_icons()) {
			virtual_at(c, depth, old, 0, {3});
			self.luxury_icons() = 0;
		}
		if (cols && rows) {
			const uint32_t count = u32(rows) * u32(cols);
			const uint32_t block = direct_at<crt::operator_new>(c, depth, count * Sprite::size + 4).addr;
			uint32_t sprites = 0;
			if (block) {
				rc::wr32(c.mem, block, count);
				sprites = block + 4;
				direct_at<crt::eh_vector_constructor_iterator>(c, depth, gaddr<void>(sprites), Sprite::size,
				                                               static_cast<int32_t>(count), entries::sprite_construct,
				                                               entries::sprite_destruct);
			}
			self.luxury_icons() = sprites;
			uint32_t sprite = sprites;
			for (int32_t y = 0; rows > 0; --rows, y += 0x16)
				for (int32_t col = 0, x = 0; col < cols; ++col, x += 0x16, sprite += Sprite::size)
					cut(Sprite(c, sprite), x, y, 0x16, 0x16);
		}
	}
	method_at(c, depth, civ3_surface_release, surface);
	// The texts, where Text\labels.txt resolves anew: each section's lines
	// copied into blocks of the heap.
	const uint32_t labels =
	    direct_at<paths::scenario_resolve>(c, depth, Scenario(c, globals::scenario),
	                                       gaddr<const char>(globals::str_labels_txt), true).addr;
	const uint32_t labels_kept = self.paths()[CityForm::labels_path].addr;
	if (strcasecmp(ptr(c, labels), ptr(c, labels_kept))) {
		copy_str(c, labels_kept, labels);
		method_at(c, depth, civ3_text_reader_construct, reader);
		method_at(c, depth, civ3_text_reader_init, reader, {0x400});
		const auto line = [&] { return method_at(c, depth, civ3_text_reader_read_line, reader); };
		const auto keep = [&](uint32_t from) {
			const uint32_t block =
			    direct_at<crt::operator_new>(c, depth, u32(std::strlen(ptr(c, from))) + 1).addr;
			copy_str(c, block, from);
			return block;
		};
		const struct {
			uint32_t section, at, count;
		} sections[] = {{globals::str_cs_section_labels, self.section_labels().addr, 19},
		                {globals::str_cs_city_name, self.city_name_texts().addr, 3},
		                {globals::str_cs_culture_panel, self.culture_texts().addr, 2},
		                {globals::str_cs_queue, self.queue_texts().addr, 3},
		                {globals::str_cs_garrison, self.garrison_texts().addr, 5}};
		for (const auto& sec : sections) {
			if (method_at(c, depth, civ3_text_reader_open, reader, {labels, sec.section})) continue;
			for (uint32_t k = 0; k < sec.count; ++k) rc::wr32(c.mem, sec.at + 4 * k, keep(line()));
		}
		if (!method_at(c, depth, civ3_text_reader_open, reader, {labels, globals::str_cs_mouseover})) {
			// The regions of the mouse's tips: the food's two boxes, the
			// halves of the shields', the six boxes from the tax's, and the
			// signs of the tax's, the science's and the luxuries' rows past
			// their boxes, each with its line.
			const auto region = [&](int32_t id, int32_t x, int32_t y, int32_t w, int32_t h) {
				method_at(c, depth, civ3_region_map_add, self.window().regions().addr,
				          {u32(id), 0, u32(x), u32(y), u32(w), u32(h), line()});
			};
			const auto box = [&](int32_t id, Box at) { region(id, at[0], at[1], at[2] - at[0], at[3] - at[1]); };
			box(0, self.eaten_box());
			box(1, self.surplus_box());
			{
				const Box shields = self.shields_box();
				const int32_t l = shields[0], t = shields[1], r = shields[2], b = shields[3];
				const int32_t mid = (r - l) / 2 + l;
				region(2, mid, t, r - mid, b - t);
				region(3, l, t, ((r - l) / 2 + l) - l, b - t);
			}
			const Box rows[] = {self.tax_box(), self.science_box(), self.luxury_box(),
			                    self.corruption_box(), self.food_box(), self.shields_stock_box()};
			for (int32_t k = 0; k < 6; ++k) box(4 + k, rows[k]);
			const std::pair<Box, Sprite> signs[] = {{self.tax_box(), self.icons()[CityForm::tax_icon]},
			                                        {self.science_box(), self.icons()[CityForm::science_icon]},
			                                        {self.luxury_box(), self.icons()[CityForm::luxury_icon]}};
			for (int32_t k = 0; k < 3; ++k) {
				const auto& [at, sign] = signs[k];
				region(10 + k, at[2] + 0xf, at[1], sign.width(), sign.height());
			}
			// The last line, kept anew.
			copy_str(c, line_copy, line());
			if (const uint32_t old = self.line_copy()) {
				direct_at<crt::operator_delete>(c, depth, gaddr<void>(old));
				self.line_copy() = 0;
			}
			self.line_copy() = keep(line_copy);
			self.window().regions().hover_delay() = 500;
		}
		Field<uint32_t>(c.mem, reader) = globals::text_reader_vtable;
		method_at(c, depth, civ3_text_reader_base_destruct, reader);
	}
	for (Field<uint32_t> icons : {self.improvement_icons_small(), self.improvement_icons_large()}) {
		if (const uint32_t old = icons) {
			virtual_at(c, depth, old, 0, {3});
			icons = 0;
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
	const auto label_text = [&](CityForm::Label k) { return self.section_labels()[k].get(); };
	const auto owner = [&] { return player(c, city.owner()); };
	const auto food_cost = [&] {
		return static_cast<int32_t>(method_at(c, depth, civ3_player_food_cost_factor, owner().addr, {0}));
	};
	const auto size_level = [&] { return direct_at<cities::size_level>(c, depth, city); };
	const auto jgl_rgb565 = [&] { return virtual_at(c, depth, rc::rd32(c.mem, globals::jgl), jgl_object::is_rgb565) == 1; };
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
	const auto heading = [&](CityForm::Label k, int32_t x, int32_t y) {
		const uint32_t text = label_text(k);
		return text ? draw_text(text, x, y) : x;
	};
	const auto append = [&](uint32_t text) { copy_str(c, temp + u32(std::strlen(ptr(c, temp))), text); };
	const auto append_number = [&](int32_t v) {
		civ3::crt::write_decimal(c, digits, v);
		append(digits);
	};
	const auto label = [&](uint32_t offset) {
		return method_at(c, depth, civ3_text_buffer_check_ptr, globals::text_buffer,
		                 {rc::rd32(c.mem, rc::rd32(c.mem, globals::text_labels) + offset)});
	};
	const auto sprite = [&](Sprite s_, int32_t x, int32_t y) {
		method_at(c, depth, civ3_sprite_draw, s_.addr, {surface, u32(x), u32(y), 0});
	};
	const auto icon_of = [&](CityForm::Icon k) -> civ3::Sprite { return self.icons()[k]; };
	const auto stock = [&](uint32_t kind, uint32_t box, int32_t per, int32_t a, int32_t b, int32_t c_) {
		direct_at<city_form_draw_stock>(c, depth, self, s32(kind), UiRect(c, box), per, a, b, c_);
	};
	const auto redraw = [&](Button b) { virtual_at(c, depth, b.addr, Window::refresh); };
	// n icons of width w in `room`: each its width apart, or squeezed
	// together to fit, at least 1 apart.
	const auto step_of = [](int32_t n, int32_t w, int32_t room) {
		if (n <= 1 || static_cast<int32_t>(u32(n) * u32(w)) <= room) return w;
		const int32_t v = (room - w) / (n - 1);
		return w < 1 || v < 1 ? 1 : v > w ? w : v;
	};

	const int32_t cost_factor = food_cost();
	const int32_t left = (Field<int32_t>(c.mem, globals::screen_width) - self.background().width()) / 2;
	const int32_t top = (Field<int32_t>(c.mem, globals::screen_height) - self.background().height()) / 2;
	const auto jgl = [&] { return self.form().surface().jgl_surface().get(); };
	if (const uint32_t j = jgl()) virtual_at(c, depth, j, jgl_surface::reset_clip);
	jgl_rgb565();
	method_at(c, depth, civ3_form_clear, form, {0x80000000});
	{
		const uint32_t j = jgl();
		const uint32_t state = j ? virtual_at(c, depth, j, jgl_surface::clear_colour) : 0xff;
		method_at(c, depth, civ3_window_fill_rect, form,
		          {u32(left), u32(top), u32(self.background().width()), u32(self.background().height()), state});
	}
	direct_at<city_form_draw_yields>(c, depth, self);
	direct_at<city_form_draw_border>(c, depth, self);
	sprite(self.background(), left, top);
	direct_at<city_draw_citizens>(c, depth, City(c, self.city()), surface, UiRect(c, self.citizens_box().addr), uint8_t{0});
	direct_at<city_form_draw_header>(c, depth, self, left, top + 8);
	font_style(0xc);
	if (const uint32_t text = label_text(CityForm::improvements_label)) draw_text(text, self.improvements_box()[0] + 9, top + 0x202);
	direct_at<city_form_fill_improvements>(c, depth, self);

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
		const int32_t end = heading(CityForm::culture_label, self.culture_box()[0] + 3, top + 8);
		font_style(0xa);
		rc::wr8(c.mem, temp, 0);
		append_number(city.culture_income());
		append(globals::str_space);
		append(label_text(CityForm::per_turn_label));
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
			append(self.section_labels()[turns == 1 ? CityForm::turn_label : CityForm::turns_label]);
			draw_text(temp, left + 0x2d6, top + 0x29);
		}
	}
	rc::wr8(c.mem, temp, 0);
	civ3::crt::format(c, temp, globals::str_culture_count,
		civ3::crt::string_arg(c, self.culture_texts()[1].get()),
		static_cast<int32_t>(u32(culture)),
		static_cast<int32_t>(u32(next)));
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
			text = label_text(CityForm::starving_label);
		} else if (surplus == 0) {
			text = label_text(CityForm::stagnant_label);
		} else {
			append(label_text(CityForm::growth_label));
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
			text = self.section_labels()[turns > 1 ? CityForm::turns_label : CityForm::turn_label];
		}
		append(text);
		const civ3::Array<civ3::Field<int32_t>, 4> food = self.food_box();
		method_at(c, depth, civ3_surface_draw_text_fit, surface,
		          {temp, u32(food[0] + 0xf), u32(self.eaten_box()[1] - 7), u32(food[2] - food[0] - 0x1e)});
	}
	// A heading and its number: its yields summed, then the screen's text of
	// a turn.
	const auto heading_number = [&](CityForm::Label k, int32_t x, int32_t y, int32_t number, int32_t ny) {
		font_style(0xc);
		const int32_t end = heading(k, x, y);
		font_style(0xa);
		rc::wr8(c.mem, temp, 0);
		append_number(number);
		append(globals::str_space);
		append(label_text(CityForm::per_turn_label));
		draw_text(temp, end + 10, ny);
	};
	heading_number(CityForm::production_label, self.shields_box()[0] + 0xc, top + 0x202,
	               city.yields()[City::shields_net] + city.yields()[City::shield_waste], self.shields_box()[1] + 4);
	direct_at<city_draw_production_income_icons>(c, depth, city, surface, UiRect(c, self.shields_box().addr));
	heading_number(CityForm::food_label, self.shields_box()[0] + 0xc, self.eaten_box()[1] - 10,
	               city.yields()[City::food_eaten] + city.yields()[City::food_surplus], self.eaten_box()[1] - 10);
	direct_at<city_form_draw_food>(c, depth, self);
	{
		const auto box = [&](uint32_t k) { return Field<int32_t>(c.mem, stock_box + 4 * k); };
		for (uint32_t k = 0; k < 4; ++k) box(k) = self.food_box()[k].get();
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
			const uint32_t text = label_text(CityForm::granary_label);
			const int32_t end = text ? draw_text(text, x, box(1) - 8) : x;
			const uint32_t color = jgl_rgb565() ? 0x80000400u : 0x80000200u;
			const int32_t y = box(1) - 4;
			method_at(c, depth, civ3_surface_draw_line, surface, {u32(end + 4), u32(y), u32(box(2) - 0x28), u32(y), color});
			const int32_t box_top = self.food_box()[1];
			box(1) = box_top;
			box(3) = (self.food_box()[3] - box_top) / 2 + box_top - 4;
			stock(6, stock_box, per, static_cast<int32_t>(count), static_cast<int32_t>(u32(city.food()) - u32(half)), mark);
		} else {
			stock(6, stock_box, static_cast<int32_t>(u32(size_level()) * 2 + 2), cost_factor, city.food(), -1);
		}
	}

	// The commerce: its sum with what corruption takes, the corruption, then
	// each of tax, science and luxury with its rate.
	const civ3::Array<civ3::Field<int32_t>, 4> commerce_box = self.commerce_box();
	heading_number(CityForm::commerce_label, commerce_box[0] + 0xc, commerce_box[1] + 8,
	               city.yields()[City::commerce_net] + city.yields()[City::corruption], commerce_box[1] + 10);
	if (city.yields()[City::corruption] > 0) {
		rc::wr8(c.mem, temp, 0);
		append_number(city.yields()[City::corruption]);
		draw_text(temp, self.corruption_box()[0] + 5, self.corruption_box()[3] + 10);
	}
	// The commerce's kinds (cities::net_commerce's): luxury 0, science 1,
	// tax 2.
	static constexpr struct { int32_t kind; int32_t dy; } rates[] = {{2, 0x1b}, {1, 0x3b}, {0, 0x5b}};
	const auto rate = [&](int32_t kind) {
		return kind == 2 ? owner().tax_rate().get() : kind == 1 ? owner().science_rate().get() : owner().luxury_rate().get();
	};
	const auto commerce = [&](int32_t kind) { return direct_at<cities::net_commerce>(c, depth, city, kind, true); };
	for (const auto& r : rates) {
		rc::wr8(c.mem, temp, 0);
		append_number(commerce(r.kind));
		append(globals::str_space);
		append(globals::str_open_paren);
		append_number(rate(r.kind) * 10);
		append(label_text(CityForm::percent_label));
		append(globals::str_close_paren);
		method_at(c, depth, civ3_surface_draw_text_right, surface,
		          {temp, u32(commerce_box[2] + 0x3c), u32(commerce_box[1] + r.dy), u32(std::strlen(ptr(c, temp)))});
	}
	// Their icons, from the right of their boxes, and each row's sign past
	// it.
	{
		const int32_t w = icon_of(CityForm::commerce_icon).width();
		using Box = Array<Field<int32_t>, 4>;
		const struct { Box box; int32_t kind; CityForm::Icon sign; } rows[] = {
		    {self.tax_box(), 2, CityForm::tax_icon},
		    {self.science_box(), 1, CityForm::science_icon},
		    {self.luxury_box(), 0, CityForm::luxury_icon}};
		for (const auto& r : rows) {
			const int32_t y = r.box[1];
			int32_t x = r.box[2] - w;
			const int32_t step = step_of(commerce(r.kind), w, r.box[2] - r.box[0]);
			for (int32_t k = 0; k < commerce(r.kind); ++k, x = static_cast<int32_t>(u32(x) - u32(step)))
				sprite(icon_of(CityForm::commerce_icon), x, y);
			sprite(icon_of(r.sign), r.box[2] + 0xf, r.box[1]);
		}
	}
	// The corruption's, from the left, as far apart as the commerce's.
	{
		const civ3::Array<civ3::Field<int32_t>, 4> box = self.corruption_box();
		int32_t x = box[0];
		const int32_t y = box[1];
		const int32_t step = step_of(city.yields()[City::corruption], icon_of(CityForm::commerce_icon).width(), box[2] - x);
		for (int32_t k = 0; k < city.yields()[City::corruption]; ++k, x = static_cast<int32_t>(u32(x) + u32(step)))
			sprite(icon_of(CityForm::corruption_icon), x, y);
	}
	direct_at<city_form_draw_luxuries>(c, depth, self);

	// The strategic resources the city has, each with the count its owner
	// has to spare plus one; or, where there are more than 8, the button
	// that shows them.
	font_style(0xc);
	if (const uint32_t text = label_text(CityForm::resources_label)) draw_text(text, left + 0x11, top + 8);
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
	const Button more_button = self.resources_button();
	if (more) {
		virtual_at(c, depth, more_button.addr, Window::open, {0});
	} else {
		int32_t x = left + 6;
		const auto icon = [&](int32_t g) {
			return direct_at<map_renderer_resource_sprite>(c, depth, MapRenderer(c, globals::map_renderer),
			                                               goods()[u32(g)].icon().get(), false);
		};
		for (int32_t g = good_count() - 1; g >= 0; --g) {
			if (!strategic(g)) continue;
			sprite(Sprite(c, icon(g)), x, top + 0x15);
			rc::wr8(c.mem, temp, 0);
			append_number(player(c, City(c, self.city()).owner()).spare_resources()[u32(g)] + 1);
			const int32_t h = Sprite(c, icon(g)).height();
			method_at(c, depth, civ3_surface_draw_text_centered, surface,
			          {temp, u32(x), u32(h + top + 0x15), 0x31, u32(std::strlen(ptr(c, temp)))});
			x += 0x24;
		}
		virtual_at(c, depth, more_button.addr, Window::close);
	}

	// The units in the city, with the scroll bar where they overflow.
	font_style(0xc);
	if (const uint32_t text = self.garrison_texts()[0]) draw_text(text, self.units_box()[0] + 9, top + 0x2cf);
	{
		Field<int32_t> first(c.mem, units_first), rows(c.mem, units_rows);
		first = 0;
		rows = 0;
		// The units' box, 0x10 below its heading.
		const UiRect drawn(c, units_box);
		const civ3::Array<civ3::Field<int32_t>, 4> from = self.units_box();
		drawn.left() = from[0];
		drawn.top() = from[1] + 0x10;
		drawn.right() = from[2];
		drawn.bottom() = from[3];
		const ScrollBar units = self.units_scroll_bar();
		const uint32_t scroll = units.addr;
		if (direct_at<city_draw_units>(c, depth, city, surface, UiRect(c, units_box), self.first_unit_row().get(),
		                              gaddr<int32_t>(units_first), 0, gaddr<int32_t>(units_rows))) {
			direct_at<scroll_bar_set_range>(c, depth, units, 0, rows.get());
			self.units_rows() = rows.get();
			direct_at<scroll_bar_set_position>(c, depth, units, self.first_unit_row().get());
			if (!method_at(c, depth, civ3_window_shown, scroll)) virtual_at(c, depth, scroll, Window::open, {0});
		} else {
			virtual_at(c, depth, scroll, Window::close);
		}
	}

	// The pollution's icons.
	font_style(0xc);
	if (const uint32_t text = label_text(CityForm::pollution_label)) draw_text(text, left + 0xa2, top + 0x2cf);
	if (const int32_t pollution = direct_at<cities::total_pollution>(c, depth, city); pollution > 0) {
		int32_t x = left + 0xa2;
		const Sprite icon = icon_of(CityForm::pollution_icon);
		const int32_t y = self.pollution_box()[1] + 0xc;
		const int32_t step = step_of(pollution, icon.width(), self.pollution_box()[2] - x);
		for (int32_t k = pollution; k > 0; --k, x = static_cast<int32_t>(u32(x) + u32(step))) sprite(icon, x, y);
	}
	// What is left in the text buffer, on the first button's surface.
	method_at(c, depth, civ3_surface_draw_text, self.production_button().control().form().surface().addr,
	          {temp, u32(left), u32(top + 0x64), u32(std::strlen(ptr(c, temp)))});
	for (const Button b : {self.production_button(), self.hurry_button(), self.governor_button(), self.draft_button()}) redraw(b);
	if (more) redraw(self.resources_button());

	// The production: its picture, its turns, the buttons and the lists, and
	// its stock of shields.
	const int32_t type = city.order().type(), id = city.order().id();
	direct_at<city_form_draw_production_art>(c, depth, self, type, id, self.production_button().addr);
	direct_at<city_form_print_production>(c, depth, self, gaddr<char>(production), 0x100);
	{
		const civ3::Array<civ3::Field<int32_t>, 4> box = self.shields_stock_box();
		const int32_t y = box[1] - 9, x = box[0];
		const int32_t w = box[2] - x;
		const uint32_t f = call_at(c, depth, civ3_font_get, {0xa, 0, 0});
		// The second of the two lines of city_form_print_production.
		const uint32_t line = production + 0x100;
		method_at(c, depth, civ3_surface_draw_text_centered_in, surface,
		          {f, line, u32(x), u32(y), u32(w), u32(std::strlen(ptr(c, line)))});
	}
	// The City View button, shown but where game_setup_unknown_1a72 is set.
	const Button city_view = self.city_view_button();
	if (!Field<uint8_t>(c.mem, globals::game_setup_unknown_1a72)) {
		virtual_at(c, depth, city_view.addr, Window::open, {0});
		redraw(city_view);
	} else {
		virtual_at(c, depth, city_view.addr, Window::close);
	}
	for (const Button b : {self.close_button(), self.next_button(), self.previous_button()}) redraw(b);
	// The production list and the queue, virtual bases.
	if (self.list_shown()) virtual_at(c, depth, self.production_list().box().window().addr, Window::refresh);
	if (self.queue_shown()) virtual_at(c, depth, self.queue_list().box().window().addr, Window::refresh);
	int32_t cost = 0;
	if (type == City::improvement) {
		cost = static_cast<int32_t>(method_at(c, depth, civ3_player_improvement_cost, owner().addr, {u32(id), 0}));
		if (Ptr<biq::Building>(c.mem, globals::scenario_buildings)[u32(id)].flags() & 0x80000) cost = 0;
	} else if (type == City::unit) {
		cost = static_cast<int32_t>(method_at(c, depth, civ3_player_unit_cost, owner().addr, {u32(id), 0}));
	}
	const auto shields = static_cast<int32_t>(method_at(c, depth, civ3_city_shields_toward_order, city.addr));
	if (cost_factor == 0 || (cost_factor == -1 && cost == INT32_MIN)) divide_error(c, "city_form_draw");
	stock(4, self.shields_stock_box().addr, cost / cost_factor, cost_factor, shields, cost);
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
CIV3_ADAPTER(city_form_load_unit_art, civ3::ui::city_form_load_unit_art);
CIV3_ADAPTER(city_form_draw_citizens, civ3::ui::city_form_draw_citizens);
