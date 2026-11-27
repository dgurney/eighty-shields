#include "civ3/ui/civilopedia.h"
#include "civ3/net/screen_views.h"
#include "civ3/engine/window_graphics.h"
#include "civ3/engine/native/form_fill.h"
#include "civ3/engine/native/feedback.h"
#include "civ3/ui/native/ui_styles.h"
#include "civ3/engine/native/text_alignment.h"
#include "civ3/engine/native/text_flow.h"
#include "civ3/engine/native/text_markup.h"
#include "civ3/engine/unit_art.h"
// The city screen (civ3/include/civ3/ui/city_form.h).

#include "civ3/guest/bytes.h"
#include "civ3/engine/native/sprites.h"
#include "civ3/engine/native/drawing.h"
#include "civ3/engine/native/surface.h"
#include "civ3/game/audio.h"
#include "civ3/guest/code.h"
#include "civ3/engine/files.h"
#include "civ3/engine/native/files.h"
#include "civ3/engine/native/text_fields.h"
#include "civ3/engine/native/window_helpers.h"
#include "civ3/engine/native/window_tooltip.h"
#include "civ3/game/clamp.h"
#include "civ3/net/multiplayer.h"
#include "civ3/source_literals.h"
#include "civ3/game/city.h"
#include "civ3/game/map_yields.h"
#include "civ3/game/tutorial.h"
#include "civ3/ui/animator.h"
#include "civ3/ui/governor.h"
#include "civ3/ui/source_literals.h"
#include "civ3/guest/override.h"

namespace {
namespace source_literals {

CIV3_STRING(str_art_city_bottom_alpha, "art\\City Screen\\BottomFadeBarAlpha.pcx");
CIV3_STRING(str_art_city_bottom_bar, "art\\City Screen\\BottomFadeBar.pcx");
CIV3_STRING(str_art_city_buttons, "art\\City Screen\\cityMgmtButtons.pcx");
CIV3_STRING(str_art_city_draft, "art\\City Screen\\DraftButton.pcx");
CIV3_STRING(str_art_city_govern, "Art\\city screen\\govern.pcx");
CIV3_STRING(str_art_city_hurry, "art\\City Screen\\HurryButton.pcx");
CIV3_STRING(str_art_city_icons, "art\\City Screen\\CityIcons.pcx");
CIV3_STRING(str_art_city_icons42, "art\\City Screen\\CityIcons42x42.pcx");
CIV3_STRING(str_art_city_luxuries, "art\\city screen\\luxuryicons_small.pcx");
CIV3_STRING(str_art_city_pophead, "art\\City Screen\\PopheadHilite.pcx");
CIV3_STRING(str_art_city_prod, "art\\City Screen\\ProdButton.pcx");
CIV3_STRING(str_art_city_queue_bar, "art\\City Screen\\ProductionQueueBar.pcx");
CIV3_STRING(str_art_city_queue_box, "art\\City Screen\\ProductionQueueBox.pcx");
CIV3_STRING(str_art_city_queuebase, "art\\City Screen\\queuebase.pcx");
CIV3_STRING(str_art_city_top_alpha, "art\\City Screen\\TopFadeBarAlpha.pcx");
CIV3_STRING(str_art_city_top_bar, "art\\City Screen\\TopFadeBar.pcx");
CIV3_STRING(str_art_city_xandview, "art\\City Screen\\xandview.pcx");
CIV3_STRING(str_cs_city_name, "CS_CITY_NAME");
CIV3_STRING(str_cs_culture_panel, "CS_CULTURE_PANEL");
CIV3_STRING(str_cs_garrison, "CS_GARRISON");
CIV3_STRING(str_cs_mouseover, "CS_MOUSEOVER");
CIV3_STRING(str_cs_queue, "CS_QUEUE");
CIV3_STRING(str_cs_section_labels, "CS_SECTION_LABELS");
CIV3_STRING(str_culture_count, "%s: %d/%d");
CIV3_STRING(str_editorbldg, "EDITORBLDG");

} // namespace source_literals
} // namespace

#include "platform/input.h"
#include "civ3/engine/rectangle.h"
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
#include "civ3/ui/map_renderer.h"
#include "civ3/ui/city_draw.h"
#include "civ3/ui/advisors_form.h"
#include "civ3/ui/city_form.h"
#include "civ3/ui/popup.h"
#include "civ3/ui/regions.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/main_screen.h"

CIV3_HAND_WRITTEN(scenario_unit_art_path);
CIV3_HAND_WRITTEN(unit_art_load_animation);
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
CIV3_HAND_WRITTEN(animator_run);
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

CIV3_GLOBAL(military_advisor_screen, military_advisor, Form);
CIV3_GLOBAL(maintenance_icon, maintenance_icon, Sprite);
CIV3_GLOBAL(tourism_icon, tourism_icon, Sprite);
CIV3_GLOBAL(happy_icon, happy_icon, Sprite);

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t s32(uint32_t v) { return static_cast<int32_t>(v); }

// The surface the screen draws on, its window's.
Surface surface_of(const rc::Cpu& c, CityForm self) { return self ? self.form().surface() : Surface::none(c); }

} // namespace

// The unit's animation of its owner's era that the screen shows while the
// city builds the unit.
namespace {

void load_animation_of(rc::Cpu& c, CityForm self, int32_t type) {
	const City city(c, self.city());
	civ3::temp_str(c).bytes()[0] = 0;
	const uint32_t owner = city.owner();
	civ3::direct_at<civ3::units::type_art_path>(c, 0, the_scenario(c), type,
		player(c, owner).era(), civ3::temp_str(c).ptr(), static_cast<int32_t>(owner));
	civ3::direct_at<civ3::engine::unit_art_load_animation>(c, 0, civ3::the_unit_art(c),
		civ3::temp_str(c).ptr(), self.unit_animation(), City(c, self.city()).owner(),
		0xffffffff, 0xffffffff, false);
}

} // namespace

void load_unit_animation(rc::Cpu& c, CityForm self) { load_animation_of(c, self, City(c, self.city()).order().id()); }

bool city_form_load_unit_art(rc::Cpu& c, CityForm self, int32_t type) {
	load_animation_of(c, self, type);
	return self.unit_animation().holds_art() != 0;
}

void city_form_draw_citizens(rc::Cpu& c, CityForm self) {
	direct<city_draw_citizens>(c, City(c, self.city()), surface_of(c, self),
	                           civ3::cast<UiRect>(c, self.citizens_box()), uint8_t{0});
}

void city_form_refresh(rc::Cpu& c, CityForm self) {
	direct<city_form_list_refresh>(c, self.production_list());
	if (City(c, self.city()).order().type() == City::unit) load_unit_animation(c, self);
	self.as<::civ3::Window>().refresh(c);
}

void city_form_draw_yields(rc::Cpu& c, CityForm self) {
	// The city's place on the screen and the neighbour's offset, where the
	// original's frame has them; the calls go below it.
	constexpr uint32_t depth = 0x30;

	civ3::storage_t<int32_t> sy_storage{};
	civ3::storage_t<int32_t> sx_storage{};
	Local<int32_t> sx = civ3::local_view<int32_t>(sx_storage), sy = civ3::local_view<int32_t>(sy_storage);
	civ3::storage_t<int32_t> dy_storage{};
	civ3::storage_t<int32_t> dx_storage{};
	const Local<int32_t> dx = civ3::local_view<int32_t>(dx_storage), dy = civ3::local_view<int32_t>(dy_storage);
	const auto city = [&] { return City(c, self.city()); };
	const auto zoomed = [&] { return static_cast<uint8_t>(the_map(c).zoomed_at(c, depth)) != 0; };
	const auto w = [&] { return zoomed() ? 0x40 : 0x80; };
	const auto h = [&] { return zoomed() ? 0x20 : 0x40; };
	const Map map = the_map(c);
	direct_at<main_screen_tile_to_point>(c, depth, civ3::the_main_screen(c), city().x(), city().y(),
	                                     sx.ptr(), sy.ptr());
	sx = sx.get() + w() / 2;
	sy = sy.get() + h() / 2;
	for (int32_t k = 0; k < 21; ++k) {
		direct_at<map::neighbor_offset>(c, depth, k, dx.ptr(), dy.ptr());
		const int32_t x = direct_at<map::wrap_x>(c, depth, map, city().x() + dx.get());
		const int32_t y = direct_at<map::wrap_y>(c, depth, map, city().y() + dy.get());
		if (x < 0 || x >= map.width() || y < 0 || y >= map.height()) continue;
		const auto index = [&] {
			return static_cast<int32_t>((u32(map.width() >> 1) * u32(y) + ((u32(x) & 0xffff) >> 1)) & 0xffff);
		};
		const auto tile = [&] { return direct_at<map::tile>(c, depth, map, index()); };
		const uint32_t owner = city().owner();
		if (!(tile().explored() & (1u << (player(c, owner).id() & 31)))) continue;
		if (static_cast<uint8_t>(tile().get_territory_at(c, depth)) != city().owner()) continue;
		direct_at<map::neighbor_offset>(c, depth, k, dx.ptr(), dy.ptr());
		const int32_t px = w() / 2 * dx.get() + sx.get();
		const int32_t py = h() / 2 * dy.get() + sy.get();
		if (tile().city_area() == -1) continue;
		if (tile().city_area() == city().id()) {
			civ3::direct_at<civ3::map::draw_tile_yields>(c, depth, the_map(c),
				surface_of(c, self), x, y, px, py, static_cast<int32_t>(city().owner()), false);
		} else {
			// Worked by another city.
			const int32_t th = h(), tw = w();
			civ3::direct_at<civ3::engine::sprite_draw>(c, depth, worked_elsewhere_marker(c),
				surface_of(c, self), u32(px - tw / 2), u32(py - th / 2), civ3::Palette::none(c));
		}
	}
}

// The city screen's colours are RGB555's: the originals ask jgl's IsRGB565
// (slot 0xb4) for each, even for black, which answers 0
// (jgl/include/jgl/surface.h, SurfaceFormat).
void city_form_draw_border(rc::Cpu& c, CityForm self) {
	// The neighbour's offset and the tile's place on the screen, where the
	// original's frame has them; the calls go below it.
	constexpr uint32_t depth = 0x2c;

	civ3::storage_t<int32_t> sy_storage{};
	civ3::storage_t<int32_t> sx_storage{};
	Local<int32_t> sx = civ3::local_view<int32_t>(sx_storage), sy = civ3::local_view<int32_t>(sy_storage);
	civ3::storage_t<int32_t> dy_storage{};
	civ3::storage_t<int32_t> dx_storage{};
	const Local<int32_t> dx = civ3::local_view<int32_t>(dx_storage), dy = civ3::local_view<int32_t>(dy_storage);
	const auto city = [&] { return City(c, self.city()); };
	const auto zoomed = [&] { return static_cast<uint8_t>(the_map(c).zoomed_at(c, depth)) != 0; };
	const auto w = [&] { return zoomed() ? 0x40 : 0x80; };
	const auto h = [&] { return zoomed() ? 0x20 : 0x40; };
	const Map map = the_map(c);
	const auto on_map = [&](int32_t x, int32_t y) { return x >= 0 && x < map.width() && y >= 0 && y < map.height(); };
	for (int32_t k = 0; k < 21; ++k) {
		direct_at<map::neighbor_offset>(c, depth, k, dx.ptr(), dy.ptr());
		const int32_t x = direct_at<map::wrap_x>(c, depth, map, city().x() + dx.get());
		const int32_t y = direct_at<map::wrap_y>(c, depth, map, city().y() + dy.get());
		if (!on_map(x, y)) continue;
		const int32_t index = static_cast<int32_t>((u32(map.width() >> 1) * u32(y) + ((u32(x) & 0xffff) >> 1)) & 0xffff);
		const Tile t = direct_at<map::tile>(c, depth, map, index);
		if (static_cast<uint8_t>(t.get_territory_at(c, depth)) != city().owner()) continue;
		// A line toward each diagonal neighbour that the city does not
		// control (off its 21 tiles or not its own), which outlines its area.
		for (uint32_t j = 0; j < 4; ++j) {
			const int32_t ox = ::civ3::source_literals::diagonal_dx.get()[j];
			const int32_t oy = ::civ3::source_literals::diagonal_dy.get()[j];
			const int32_t nx = direct_at<map::wrap_x>(c, depth, map, x + ox);
			const int32_t ny = direct_at<map::wrap_y>(c, depth, map, y + oy);
			if (!on_map(nx, ny)) continue;
			const auto n = civ3::direct_at<civ3::map::neighbor_index>(c, depth,
				the_map(c), city().x(), city().y(), nx, ny, 21);
			if (n != -1 && direct_at<cities::controls_tile>(c, depth, city(), n, false)) continue;
			direct_at<main_screen_tile_to_point>(c, depth, civ3::the_main_screen(c), x, y,
			                                     sx.ptr(), sy.ptr());
			sx = sx.get() + w() / 2;
			sy = sy.get() + h() / 2;
			const uint32_t color = 0x80007fffu;
			const int32_t th = h(), tw = w();
			civ3::direct_at<civ3::engine::surface_draw_line>(c, depth,
				self.form().surface(), u32(sx.get() + tw / 2 * ox), u32(sy.get()),
				u32(sx.get()), u32(sy.get() + th / 2 * oy), color);
		}
	}
}

void city_form_draw_food(rc::Cpu& c, CityForm self) {
	const auto city = [&] { return City(c, self.city()); };
	const auto width = [&](Sprite sprite) { return sprite.width().get(); };
	const auto height = [&](Sprite sprite) { return sprite.height().get(); };
	const auto draw = [&](Sprite sprite, int32_t x, int32_t y) {
		civ3::direct<civ3::engine::sprite_draw>(c, sprite, surface_of(c, self),
			u32(x), u32(y), civ3::Palette::none(c));
	};
	// The food eaten, from the left.
	{
		const Sprite icon = self.icons()[CityForm::food_eaten_icon];
		const civ3::Array<civ3::Field<int32_t>, 4> box = self.eaten_box();
		const int32_t room = box[2] - box[0], w = width(icon), n = city().yields()[0];
		int32_t step = w;
		if (n > 1 && static_cast<int32_t>(u32(n) * u32(w)) > room)
			step = civ3::direct<civ3::clamp_int>(c, (room - w) / (n - 1), 1, w);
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

void city_form_draw_improvement_icons(rc::Cpu& c, Form list, int32_t building, uint32_t, int32_t x,
                                      int32_t y) {
	const CityForm form = civ3::the_city_form(c);
	direct<city_form_load_improvement_art>(c, form);
	const Sprite icon = building_icons(c)[u32(building)];
	if (!civ3::direct<civ3::engine::window_shown>(c, form.as<civ3::Window>())) return;
	const Surface list_surface = list.surface();
	const Surface surface = list ? list_surface : Surface::none(c);
	const auto draw = [&](Sprite sprite, int32_t px, int32_t py) {
		civ3::direct<civ3::engine::sprite_draw>(c, sprite, surface, u32(px),
			u32(py), civ3::Palette::none(c));
	};
	draw(icon, x, y);
	const int32_t icon_width = icon.width();
	const auto room = static_cast<int32_t>(civ3::direct<civ3::engine::surface_width>(c, list_surface));
	const int32_t quarter = (room - 10 - icon_width) / 4;
	const auto middle = [&] { return icon.height() / 2 + y; };
	const City city(c, civ3::the_city_form(c).city().get());
	const Player owner = player(c, city.owner());
	// A group of n small icons from `at` to `end`, each its width apart or
	// squeezed together to fit (by its trimmed width, its origin above the
	// middle): the first two clamped by clamp_int, the rest at least 1 even
	// where the icon is narrower.
	int32_t at = x + icon.width() - 2, end = at + quarter, step = 0;
	const auto group = [&](Sprite at_sprite, int32_t n, int32_t from, bool clamp_call, int32_t mid) {
		const Sprite sprite = at_sprite;
		const int32_t w = sprite.trimmed_width(), room_left = end - from;
		step = w;
		if (n > 1 && static_cast<int32_t>(u32(w) * u32(n)) > room_left) {
			const int32_t v = (room_left - w) / (n - 1);
			step = clamp_call ? civ3::direct<civ3::clamp_int>(c, v, 1, w)
			                  : w < 1 || v < 1 ? 1 : v > w ? w : v;
		}
		for (int32_t k = n; k > 0; --k, at += step) draw(sprite, at, mid - sprite.origin_y());
	};
	{
		const int32_t mid = middle();
		group(maintenance_icon(c), direct<cities::improvement_maintenance>(c, city, building), at, true, mid);
	}
	// The second group goes on from the first's end, a step on, where it
	// has icons.
	{
		const int32_t from = end + 1;
		end = from + quarter;
		const int32_t mid = middle();
		const auto n = civ3::direct<civ3::cities::tourism>(c, city,
			building);
		if (n > 0) {
			at += step;
			group(tourism_icon(c), n, from, true, mid);
		}
	}
	{
		at = end + 1;
		end = at + quarter;
		const int32_t mid = middle();
		const auto n = static_cast<int32_t>(
		    static_cast<uint32_t>(civ3::direct<civ3::culture::building_points>(c, owner.culture(), building,
			city)));
		group(culture_icon(c), n, at, false, mid);
	}
	const biq::Building b = civ3::the_scenario(c).buildings()[u32(building)];
	if (b.characteristics() & 4) {
		if (b.required_government() != -1 && b.required_government() != owner.government()) return;
		if (b.obsolete_by() != -1 && direct<players::has_tech>(c, owner, b.obsolete_by())) return;
	}
	at = end + 1;
	end = at + quarter;
	const int32_t mid = middle();
	int32_t happy = b.happy();
	if (direct<players::has_wonder_doubling_happiness_of>(c, owner, building)) happy *= 2;
	group(happy_icon(c), happy, at, false, mid);
}

void city_form_print_production(rc::Cpu& c, CityForm self, CityProductionText out, uint32_t) {
	// The turns' digits, where the original's frame has them; the calls go
	// below it.
	constexpr uint32_t depth = 0x60;
	civ3::storage_t<char[0x4c]> digits_storage{};
	const Text<0x4c> digits = civ3::local_view<char[0x4c]>(digits_storage);
	const gaddr<char> temp = civ3::temp_str(c).ptr();
	const auto append = [&](gaddr<const char> text) { Bytes(c, temp).strcat(Bytes(c, text)); };
	civ3::temp_str(c).bytes()[0] = 0;
	const City city(c, self.city());
	const int32_t type = city.order().type(), id = city.order().id();
	if (type == City::improvement) {
		civ3::direct_at<civ3::players::improvement_cost>(c, depth, player(c, city.owner()),
			id, false);
		append(civ3::the_scenario(c).buildings()[u32(id)].name().ptr());
	} else if (type == City::unit) {
		civ3::direct_at<civ3::players::unit_cost>(c, depth, player(c, city.owner()), id,
			false);
		append(civ3::the_scenario(c).unit_types()[u32(id)].name().ptr());
	}
	civ3::bytes_of(out.order()).strcpy(Bytes(c, temp));
	civ3::temp_str(c).bytes()[0] = 0;
	append(self.section_labels()[CityForm::turns_before_label].get());
	append(::civ3::source_literals::str_space.ptr());
	const auto turns = [&] { return direct_at<cities::turns_to_build>(c, depth, City(c, self.city()), type, id, true); };
	civ3::crt::write_decimal(c, digits.ptr().as<char>(), turns());
	append(digits.ptr());
	append(::civ3::source_literals::str_space.ptr());
	append(self.section_labels()[turns() == 1 ? CityForm::turn_label : CityForm::turns_label].get());
	civ3::bytes_of(out.turns()).strcpy(Bytes(c, temp));
}

void city_form_show(rc::Cpu& c, CityForm self, City city_addr, int32_t opener) {
	if (!city_addr || self.open()) return;
	self.unknown_19d0() = 0;
	self.first_unit_row() = 0;
	self.yields_dirty() = 0;
	self.hover_tile() = 0;
	// What the screen restores as it closes.
	city_form_kept_log(c) = civ3::the_main_screen(c).main_gui_open() != 0;
	city_form_kept_zoom(c) = civ3::the_scenario(c).map_zoomed();
	the_animator(c).battle_shown() |= 1;
	const auto shown = [&](Form f) { return civ3::direct<civ3::engine::window_shown>(c, f.window()) != 0; };
	city_form_kept_domestic_advisor(c) = shown(net::screens::domestic_advisor(c));
	const bool b = shown(military_advisor_screen(c));
	civ3::city_form_shift_held(c) = 0;
	city_form_kept_military_advisor(c) = b;
	self.opener() = opener;
	self.city() = city_addr;
	direct<city_form_center>(c, self);
	if (City(c, self.city()).order().type() == City::unit) load_unit_animation(c, self);
	const engine::WindowSurface jgl = civ3::cast<engine::WindowSurface>(c, self.form().surface().jgl_surface().get());
	civ3::direct<civ3::engine::form_clear>(c, self.as<civ3::Form>(),
		jgl ? jgl.clear_colour(c) : 0xff);
	if (shown(civ3::the_advisors(c).form()) && direct<advisors_can_close>(c, civ3::the_advisors(c))) {
		::civ3::the_advisors(c).form().window().end_modal(c);
		direct<window_close>(c, civ3::the_advisors(c).form().window());
	}
	civ3::direct<civ3::ui::main_gui_close>(c, civ3::the_main_gui(c), 0);
	const City city(c, self.city());
	map_city_shown(c) = city;
	civ3::the_scenario(c).map_zoomed() = 0;
	self.open() = 1;
	civ3::direct<civ3::ui::main_screen_center_on>(c, civ3::the_main_screen(c), city.x(),
		city.y() + 2, 0, 1, 0);
	self.as<::civ3::Window>().open(c, 0);
	// The player's city, or another's for anyone outside a network game
	// with the debug bits' 4.
	const auto controls = [&] {
		return city.owner() == static_cast<uint32_t>(civ3::the_main_screen(c).screen_player().get()) ||
		       (!static_cast<uint8_t>(civ3::direct<civ3::net::is_multiplayer>(c)) &&
		        static_cast<uint8_t>(civ3::direct<civ3::game::has_debug_bit>(c, the_game(c), 4)));
	};
	const Window draft = self.draft_button().control().form().window();
	if (civ3::direct<civ3::cities::can_draft>(c, city, civ3::Citizen::none(c)) && controls())
		draft.open(c, 0);
	else
		draft.close(c);
	civ3::direct<civ3::ui::animator_run>(c, civ3::the_animator(c));
	direct<city_draw_citizens>(c, city, surface_of(c, self), civ3::cast<UiRect>(c, self.citizens_box()), uint8_t{0});
	self.as<::civ3::Window>().present(c);
	if (!civ3::direct<civ3::net::is_multiplayer>(c) && the_tutorial(c).on())
		civ3::direct<civ3::tutorial::city_screen_lessons>(c, the_tutorial(c));
	// The buttons of the controls: their pictures under the mouse and
	// pressed, and the sound of the mouse over them, for the player's
	// city; the first picture alone and no sound for another's.
	const bool own = controls();
	const std::pair<Button, Array<Sprite, 3>> buttons[] = {
		{self.next_button(), self.next_pictures()},
		{self.previous_button(), self.previous_pictures()},
		{self.hurry_button(), self.hurry_pictures()},
		{self.governor_button(), self.governor_pictures()},
		{self.production_button(), self.production_pictures()},
	};
	for (const auto& [button, pictures] : buttons) {
		for (uint32_t k = 0; k < 3; ++k) button.images()[k] = pictures[own ? k : 0];
		button.sound().set(own ? ::civ3::source_literals::str_mouseoverleft.ptr().as<int8_t>() : gaddr<int8_t>(nullptr));
	}
	// The strategic resources' button: all three pictures for anyone.
	const Button resources = self.resources_button();
	for (uint32_t k = 0; k < 3; ++k) resources.images()[k] = self.resources_pictures()[k];
	resources.sound().set(own ? ::civ3::source_literals::str_mouseoverleft.ptr().as<int8_t>() : gaddr<int8_t>(nullptr));
	civ3::direct<civ3::ui::close_popups>(c, false);
	self.as<::civ3::Window>().run(c, 0, 0, 0);
}

// The original folds the character's case, or the key's for a letter, and
// then reads neither: the keys are told apart by `key` alone.
uint32_t city_form_key_down(rc::Cpu& c, CityForm self, uint32_t, uint32_t key) {
	civ3::direct<civ3::engine::tooltip_hide>(c);
	const bool shift = (key >> 16) & 1, ctrl = (key >> 17) & 1;
	key &= 0xfffcffffu;
	const auto k = static_cast<int32_t>(key);
	const auto city = [&] { return City(c, self.city()); };
	const auto multiplayer = [&] { return static_cast<uint8_t>(civ3::direct<civ3::net::is_multiplayer>(c)) != 0; };
	const auto redraw = [&] { self.as<::civ3::Window>().refresh(c); };
	const auto queue_set = [&](uint32_t type, uint32_t id, uint32_t at, uint32_t add) {
		direct<city_form_queue_set>(c, self, s32(type), s32(id), s32(at), add);
	};
	if (city().owner() != static_cast<uint32_t>(civ3::the_main_screen(c).screen_player().get()) &&
	    (multiplayer() || !static_cast<uint8_t>(civ3::direct<civ3::game::has_debug_bit>(c,
		the_game(c), 4))) &&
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
		if (!civ3::direct<civ3::engine::window_shown>(c, self.queue_list().box().window().as<civ3::Window>())) break;
		const auto rows = [&] () -> civ3::NameList { return self.queue_list().box().base().rows(); };
		const auto selected = [&] { return self.queue_list().box().base().selected().get(); };
		if ((platform::input::asynchronous_key_state(c, 0x10) >> 8) & 0xff) {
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
		civ3::direct<civ3::engine::tooltip_hide>(c);
		civ3::direct<civ3::game::play_sound_effect>(c, key == 0x1b ? 1u : 0u);
		close();
		break;
	case 0x25:
	case 0x64:
		direct<city_form_previous_city>(c, self);
		break;
	case 0x70: case 0x71: case 0x72: case 0x73: case 0x74: case 0x75:
		civ3::direct<civ3::engine::tooltip_hide>(c);
		self.opener() = k;
		close();
		break;
	case 0x27:
	case 0x66:
		direct<city_form_next_city>(c, self);
		break;
	case 'G':
		if (ctrl) {
			the_map_renderer(c).toggle_grid_at(c, 0);
			civ3::the_animator(c).map_redraw() = 1;
			civ3::direct<civ3::ui::animator_run>(c, civ3::the_animator(c));
			direct<city_draw_citizens>(c, City(c, self.city()), surface_of(c, self), civ3::cast<UiRect>(c, self.citizens_box()), uint8_t{0});
		} else {
			net::screens::governor(c).city() = city().id();
			civ3::direct<civ3::ui::governor_open>(c, net::screens::governor(c));
		}
		redraw();
		break;
	case 'Q': {
		if (!civ3::direct<civ3::engine::window_shown>(c, self.queue_window().as<civ3::Window>())) break;
		const auto kept = [&](uint32_t n) -> civ3::CityOrder { return player(c, static_cast<uint32_t>(civ3::the_main_screen(c).screen_player().get())).kept_queue()[n]; };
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
		if (shields < civ3::direct<civ3::cities::order_cost>(c, cy))
			cy.shields() = shields;
		else
			cy.shields() = civ3::direct<civ3::cities::order_cost>(c, cy);
		redraw();
		break;
	}
	case 'A': {
		if (multiplayer() || !debug() || multiplayer()) break;
		direct<cities::add_population>(c, city(), 1, -1);
		// The citizens' box anew for the city's size, up to 16 heads.
		const int32_t x = (civ3::the_scenario(c).screen_width() - self.background().width()) / 2;
		const int32_t y = (civ3::the_scenario(c).screen_height() - self.background().height()) / 2;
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
		const Popup popup = Popup(c, direct<get_popup_form>(c));
		popup.set_script_text(c, civ3::script_path(c).ptr(), ::source_literals::str_editorbldg.ptr(), -1, 0, 0x40, 0);
		int32_t listed = 0;
		const auto count = [&] { return static_cast<int32_t>(static_cast<uint32_t>(civ3::the_scenario(c).building_count().get())); };
		for (int32_t b = 0; b < count(); ++b) {
			if (static_cast<uint8_t>(direct<cities::has_improvement>(c, city(), b, false))) continue;
			direct<popup_add_choice>(c, popup.choices(),
			                         civ3::the_scenario(c).buildings()[u32(b)].name().ptr().as<const char>(), b);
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
		civ3::direct<civ3::cities::hurry>(c, city(), 0);
		redraw();
		break;
	default:
		break;
	}
	return 1;
}

void city_form_mouse_move(rc::Cpu& c, CityForm self, int32_t x, int32_t y) {
	civ3::storage_t<uint32_t> next_storage = static_cast<uint32_t>(y);
	// The region's out-parameter, the units' counter, the rectangle tested
	// and the tip's, the neighbour's offset and the units' walk's next
	// slot (the y parameter's), where the original has them; the calls go
	// below the frame.
	constexpr uint32_t depth = 0x44;

	civ3::storage_t<uint32_t> region_at_storage{};
	const Local<uint32_t> region_at = civ3::local_view<uint32_t>(region_at_storage), next = civ3::local_view<uint32_t>(next_storage);
	civ3::storage_t<UiRect> tip_storage{};
	civ3::storage_t<UiRect> tested_storage{};
	const UiRect tested = civ3::local_view<UiRect>(tested_storage), tip = civ3::local_view<UiRect>(tip_storage);
	civ3::storage_t<int32_t> dy_storage{};
	civ3::storage_t<int32_t> dx_storage{};
	const Local<int32_t> dx = civ3::local_view<int32_t>(dx_storage), dy = civ3::local_view<int32_t>(dy_storage);
	const Window form = self.window();
	const auto city = [&] { return City(c, self.city()); };
	const auto multiplayer = [&] { return static_cast<uint8_t>(civ3::direct_at<civ3::net::is_multiplayer>(c, depth)) != 0; };
	const int32_t left = (civ3::the_scenario(c).screen_width() - self.background().width()) / 2;
	const int32_t top = (civ3::the_scenario(c).screen_height() - self.background().height()) / 2;
	int32_t counter = 0;
	if (city().owner() != static_cast<uint32_t>(civ3::the_main_screen(c).screen_player().get()) &&
	    (multiplayer() || !static_cast<uint8_t>(civ3::direct_at<civ3::game::has_debug_bit>(c, depth,
		the_game(c), 4))))
		return;
	const auto list = [&](uint32_t k) { return self.units_box()[k].get(); };
	if (x < list(0) || x > list(2) || y > list(3) || y < list(1)) self.hover_unit_row() = -1;
	// The cursor set once, then a sound as the mouse enters another region.
	const auto enter = [&](int32_t region) {
		if (!self.cursor_set()) {
			if (the_game(c).preferences() & 0x80000)
				civ3::direct_at<civ3::engine::window_set_cursor_image>(c, depth, form,
					screen_cursor_sprites(c)[city_cursor_index].ptr(), cursor_hot_x(c)[city_cursor_index].get(),
					cursor_hot_y(c)[city_cursor_index].get());
			self.cursor_set() = 1;
		}
		if (self.hover_region() == region) return;
		self.hover_region() = region;
		if (civ3::direct_at<civ3::engine::feedback_on>(c, depth)) civ3::direct_at<civ3::engine::feedback_play>(c, depth,
			::civ3::source_literals::str_mouseoverright.ptr());
	};
	const auto region = static_cast<int32_t>(
	    direct_at<region_map_at>(c, depth, self.window().regions(), x, y, region_at.ptr(), gaddr<uint32_t>(nullptr)));
	switch (region) {
	case 3:
	case 7:
		if (!city().yields()[region == 3 ? 1 : 2]) break;
		[[fallthrough]];
	case 8: case 9: case 10: case 11: case 12:
		enter(static_cast<int32_t>(region_at.get()));
		return;
	default:
		break;
	}
	const auto in = [&](UiRect r) { return platform::rect::contains(civ3::rect_storage(c, r), u32(x), u32(y)) != 0; };
	const auto set_rect = [&](int32_t l, int32_t t, int32_t r, int32_t b) {
		tested.left() = l;
		tested.top() = t;
		tested.right() = r;
		tested.bottom() = b;
	};
	if (in(civ3::cast<UiRect>(c, self.culture_box()))) {
		enter(0xf);
		return;
	}
	set_rect(left, top, left + 0x12e, top + 0x57);
	if (in(tested)) {
		enter(0x10);
		return;
	}
	set_rect(left + 0x9c, top + 0x1fe, left + 0x9c + 0x7d, top + 0x1fe + 0xcc);
	if (in(tested)) {
		if (x > left + 0xd6 && x < left + 0x10e) {
			// The goods' luxuries the city has [guess: what it once showed];
			// what the walk finds goes unused.
			for (int32_t g = 0; g < civ3::the_scenario(c).resource_count(); ++g) {
				const biq::Resource good = civ3::the_scenario(c).resources()[u32(g)];
				if (civ3::direct_at<civ3::biq::resource::is_luxury>(c, depth,
					good) &&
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
	if (in(tested)) {
		enter(0x13);
		return;
	}
	set_rect(left + 0x11a, top + 0x1fe, left + 0x38e, top + 0x22c);
	if (in(tested)) {
		enter(0x14);
		return;
	}
	set_rect(left + 0x11a, top + 0x22e, left + 0x383, top + 0x25c);
	if (in(tested)) {
		enter(0x15);
		return;
	}
	set_rect(left + 0x9b, top + 0x2cb, left + 0x118, top + 0x2ff);
	if (in(tested)) {
		enter(0x16);
		return;
	}
	if (self.cursor_set()) {
		civ3::direct_at<civ3::engine::window_set_cursor>(c, depth, form, 0x7f00);
		self.cursor_set() = 0;
		civ3::direct_at<civ3::engine::tooltip_hide>(c, depth);
		self.unknown_99d8() = -1;
	}
	const UiRect box = civ3::cast<UiRect>(c, self.citizens_box());
	const auto state = [&] {
		const engine::WindowSurface jgl = civ3::cast<engine::WindowSurface>(c, self.form().surface().jgl_surface().get());
		return jgl ? jgl.clear_colour_at(c, depth) : 0xff;
	};
	const auto controls = [&] {
		if (city().owner() == static_cast<uint32_t>(civ3::the_main_screen(c).screen_player().get())) return true;
		if (multiplayer()) return false;
		Game game = the_game(c);
		if (multiplayer()) game.debug_bits() &= ~0x0cu;
		return (game.debug_bits() & 4) == 4;
	};
	const auto sound = [&](gaddr<const char> name) {
		if (civ3::direct_at<civ3::engine::feedback_on>(c, depth)) civ3::direct_at<civ3::engine::feedback_play>(c, depth, name);
	};
	// A citizen under the mouse: highlighted, with its tip and the tile it
	// works.
	if (in(box)) {
		const auto n = direct_at<city_citizen_at>(c, depth, city(), x, y, box);
		const Citizen citizen = civ3::cast<Citizen>(c, direct_at<id_list::object>(c, depth, city().citizens(), s32(n)));
		if (citizen) {
			civ3::direct_at<civ3::engine::form_fill_area>(c, depth, self.form(), box,
				state());
			direct_at<city_draw_citizens>(c, depth, city(), surface_of(c, self), box, uint8_t{0});
			if (static_cast<int32_t>(direct_at<city_citizen_at>(c, depth, city(), x, y, box)) !=
			    self.hover_citizen()) {
				direct_at<city_form_draw_yields>(c, depth, self);
				form.present_at(c, depth);
				self.yields_dirty() = 0;
			}
			// The citizens' regions follow the screen's 0x17.
			const int32_t r = citizen.index() + 0x17;
			if (self.hover_region() != r) {
				self.hover_region() = r;
				sound(controls() && citizen.mood() > Citizen::content
				          ? ::civ3::source_literals::str_mouseoverleftright.ptr()
				          : ::civ3::source_literals::str_mouseoverright.ptr());
			}
			direct_at<city_form_citizen_tip>(c, depth, self, x, y, false, false);
			const uint8_t worked = citizen.tile();
			if (!worked) return;
			{
				direct_at<map::neighbor_offset>(c, depth, int32_t{worked}, dx.ptr(), dy.ptr());
				const Map map = the_map(c);
				const uint32_t flags = map.wrap_flags();
				int32_t wx = city().x() + dx.get();
				if (flags & 1) wx = wx < 0 ? wx + map.width() : wx >= map.width() ? wx - map.width() : wx;
				int32_t wy = city().y() + dy.get();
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
			civ3::direct_at<civ3::engine::tooltip_hide>(c, depth);
			self.unknown_19d0() = 0;
			self.tip_shown() = 0;
			self.hover_citizen() = -1;
		}
		form.present_at(c, depth);
		return;
	}
	// The units' rows of the production list: the unit's name as a tip.
	if (x >= list(0) && x <= list(2) && y <= list(3) && y >= list(1)) {
		if (!in(civ3::cast<UiRect>(c, self.units_box()))) return;
		auto row = direct_at<city_form_unit_row_at>(c, depth, self, x, y);
		if (row < 0) return;
		row += self.first_unit_row();
		if (row == self.hover_unit_row()) return;
		const int32_t count = direct_at<map::count_units_at>(c, depth, int32_t{city().x()}, int32_t{city().y()}, 0u, -1, -1, -1);
		if (!count || row > count - 1) return;
		Unit unit = Unit::none(c);
		const Map map = the_map(c);
		const int32_t cx = city().x(), cy = city().y();
		// Off the map the original leaves y where the unit goes; it never gets
		// there, since count_units_at gives 0 for such a place (map::in_bounds,
		// the same test, in civ3/game/occupancy.cpp) and the screen returned
		// above.
		if (!(cx < 0 || cx >= map.width() || cy < 0 || cy >= map.height())) {
			const units::Stack stack{c, next.ptr().as<int32_t>()};
			const int32_t index = static_cast<int32_t>((u32(map.width() >> 1) * u32(cy) + ((u32(cx) & 0xffff) >> 1)) & 0xffff);
			for (int32_t id = stack.first(direct_at<map::tile>(c, depth, map, index), depth); id != -1; id = stack.after()) {
				unit = the_unit_list(c).at_address<Unit>(the_unit_list(c).object(id));
				if (!unit) continue;
				if (counter == row) break;
				++counter;
			}
		}
		if (unit) {
			self.tip_shown() = 1;
			const Surface surface = self.form().surface();
			civ3::direct_at<civ3::engine::surface_set_font>(c, depth, surface,
				civ3::ui::font_get_at(c, depth, 0xc, 0, 0), civ3::DrawingFont::none(c),
				civ3::DrawingFont::none(c), civ3::DrawingFont::none(c));
			const auto w = static_cast<int32_t>(civ3::direct_at<civ3::engine::surface_text_width>(c, depth,
				surface, civ3::temp_str(c).ptr()));
			tip.left() = x - 20;
			tip.top() = y - 20;
			tip.bottom() = y - 20 + 0xc;
			tip.right() = x - 20 + w;
			civ3::direct_at<civ3::engine::window_invalidate>(c, depth, form,
				tip);
			const Unit u = unit;
			const gaddr<char> name = u.name().bytes()[0]
			                          ? u.name().ptr()
			                          : civ3::the_scenario(c).unit_types()[u32(u.type())].name().ptr();
			civ3::direct_at<civ3::engine::window_show_tip>(c, depth, form, name,
				tip);
			if (controls()) sound(::civ3::source_literals::str_mouseoverright.ptr());
			self.hover_region() = -1;
		}
		self.hover_unit_row() = row;
		return;
	}
	if (self.yields_dirty()) {
		direct_at<city_form_draw_yields>(c, depth, self);
		form.present_at(c, depth);
		self.yields_dirty() = 0;
		self.hover_tile() = 0;
	}
	if (self.tip_shown()) {
		civ3::direct_at<civ3::engine::tooltip_hide>(c, depth);
		self.unknown_19d0() = 0;
		self.tip_shown() = 0;
		self.hover_citizen() = -1;
	}
	if (self.citizens_due()) {
		civ3::direct_at<civ3::engine::form_fill_area>(c, depth, self.form(), box, state());
		direct_at<city_draw_citizens>(c, depth, city(), surface_of(c, self), box, uint8_t{0});
		form.present_at(c, depth);
		self.citizens_due() = 0;
	}
	self.hover_region() = -1;
}

void city_form_load_art(rc::Cpu& c, CityForm self) {
	// The picture's surface, the text reader and a line's copy, where the
	// original's frame has them; the calls go below it.
	constexpr uint32_t depth = 0x614;

	civ3::storage_t<Surface> surface_storage{};
	const Surface surface = civ3::local_view<Surface>(surface_storage);
	civ3::storage_t<TextReader> reader_storage{};
	const TextReader reader = civ3::local_view<TextReader>(reader_storage);
	civ3::storage_t<char[0x104]> line_copy_storage{};
	const Text<0x104> line_copy = civ3::local_view<char[0x104]>(line_copy_storage);
	civ3::direct_at<civ3::engine::surface_construct>(c, depth, surface);
	civ3::direct_at<civ3::engine::surface_init>(c, depth, surface,
		static_cast<uint32_t>(civ3::the_scenario(c).screen_width().get()),
		static_cast<uint32_t>(civ3::the_scenario(c).screen_height().get()), 0, 1, 0, 0);
	using Box = Array<Field<int32_t>, 4>;
	// A picture read where the scenario resolves it to another path than
	// the one kept at `paths[kept]`.
	const auto read = [&](gaddr<const char> name, CityForm::Path kept) {
		const gaddr<char> path =
		    direct_at<paths::scenario_resolve>(c, depth, civ3::the_scenario(c), gaddr<const char>(name), true);
		const gaddr<char> last = self.paths()[kept].ptr();
		if (crt::same_ignoring_case(c, path, last)) return false;
		Bytes(c, last).strcpy(Bytes(c, path));
		civ3::direct_at<civ3::engine::pcx_read>(c, depth, surface, path, civ3::Palette::none(c), 0, 0x100, 2);
		return true;
	};
	const auto surface_width = [&] {
		const JglSurface jgl(c, surface.jgl_surface());
		return jgl ? jgl.width_at(c, depth) : 0;
	};
	const auto surface_height = [&] {
		const JglSurface jgl(c, surface.jgl_surface());
		return jgl ? jgl.height_at(c, depth) : 0;
	};
	const auto cut = [&](Sprite sprite, int32_t x, int32_t y, int32_t w, int32_t h) {
		civ3::direct_at<civ3::engine::sprite_from_surface>(c, depth, sprite,
			surface, x, y, w, h, 1, 1);
	};
	// The whole picture, its height asked first.
	const auto whole = [&](Sprite sprite) {
		const int32_t h = surface_height(), w = surface_width();
		cut(sprite, 0, 0, w, h);
	};
	const auto label = [&](uint32_t offset) {
		return civ3::direct_at<civ3::engine::text_buffer_check_ptr>(c, depth,
			civ3::the_text_buffer(c),
			civ3::text_labels(c)[offset / sizeof(uint32_t)].get());
	};
	// A button made in its box, its three pictures, and the label's
	// tooltip (copied to temp_str first).
	const auto button = [&](Button b, int32_t id, Box box, Array<Sprite, 3> pictures) {
		direct_at<button_create>(c, depth, b, gaddr<const char>(nullptr), id, box[0], box[1], box[2] - box[0], box[3] - box[1],
		                         self.ptr(), 0u);
		for (uint32_t k = 0; k < 3; ++k) b.images()[k] = pictures[k];
	};
	const auto tooltip = [&](Button b, uint32_t offset) {
		civ3::temp_str(c).bytes()[0] = 0;
		civ3::bytes_of(civ3::temp_str(c)).strcpy(Bytes(c, label(offset)));
		direct_at<button_set_tooltip>(c, depth, b, civ3::temp_str(c).ptr().as<const char>());
	};
	const auto set_box = [&](Box box, int32_t l, int32_t t, int32_t r, int32_t b) {
		box[0] = l;
		box[1] = t;
		box[2] = r;
		box[3] = b;
	};

	if (read(::civ3::source_literals::str_art_city_background.ptr(), CityForm::background_path)) whole(self.background());
	const int32_t left = (civ3::the_scenario(c).screen_width() - self.background().width()) / 2;
	const int32_t top = (civ3::the_scenario(c).screen_height() - self.background().height()) / 2;
	if (read(::source_literals::str_art_city_icons.ptr(), CityForm::icons_path)) {
		// 25 icons in a row, the picture's width split among them.
		const int32_t w = (surface_width() - 1) / 25, h = surface_height();
		for (int32_t k = 0, x = 1; k < 25; ++k, x += w) cut(self.icons()[u32(k)], x, 1, w - 1, h - 2);
	}
	if (read(::source_literals::str_art_city_buttons.ptr(), CityForm::buttons_path)) {
		// The previous button's three pictures then the next's, in two
		// columns of three.
		// They run on into the next button's array, as the original's
		// pointer does.
		gaddr<Sprite> sprite = self.previous_pictures().ptr();
		for (int32_t x = 1; x < 0x59; x += 0x2c)
			for (int32_t y = 1; y < 0x91; y += 0x30, sprite = sprite.plus(1)) cut(deref(c, sprite), x, y, 0x2b, 0x30);
		set_box(self.previous_box(), left + 0x170, top + 0x23, left + 0x198, top + 0x4b);
		button(self.previous_button(), CityForm::previous_id, self.previous_box(), self.previous_pictures());
		tooltip(self.previous_button(), labels::previous_city);
		self.previous_button().unknown_630() = 0;
		set_box(self.next_box(), left + 0x261, top + 0x23, left + 0x289, top + 0x4b);
		button(self.next_button(), CityForm::next_id, self.next_box(), self.next_pictures());
		tooltip(self.next_button(), labels::next_city);
		self.next_button().unknown_630() = 0;
	}
	if (read(::source_literals::str_art_city_xandview.ptr(), CityForm::xandview_path)) {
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
	if (read(::source_literals::str_art_city_hurry.ptr(), CityForm::hurry_path)) {
		for (int32_t k = 0, x = 0; x < 0x54; ++k, x += 0x1c) cut(self.hurry_pictures()[u32(k)], x + 1 + k, 0, 0x1c, 0x1c);
		placed(self.hurry_box(), 0x1c, 0x1c, 0x35c, 0x208);
		button(self.hurry_button(), CityForm::hurry_id, self.hurry_box(), self.hurry_pictures());
		tooltip(self.hurry_button(), labels::hurry_production);
		self.hurry_button().unknown_630() = 0;
	}
	if (read(::source_literals::str_art_city_xandview.ptr(), CityForm::resources_path)) {
		for (int32_t k = 0, x = 0; x < 0xd8; ++k, x += 0x48) cut(self.resources_pictures()[u32(k)], x, 1, 0x48, 0x2a);
		const Sprite first = self.resources_pictures()[0];
		placed(self.resources_box(), first.width(), first.height(), 0x11, 0x28);
		button(self.resources_button(), CityForm::resources_id, self.resources_box(), self.resources_pictures());
		tooltip(self.resources_button(), labels::strategic_resources);
		self.resources_button().unknown_630() = 0;
	}
	if (read(::source_literals::str_art_city_govern.ptr(), CityForm::govern_path)) {
		for (int32_t k = 0, x = 1; x < 0x58; ++k, x += 0x1d) cut(self.governor_pictures()[u32(k)], x, 0, 0x1c, 0x1c);
		placed(self.governor_box(), 0x1c, 0x1c, 0x345, 0x208);
		button(self.governor_button(), CityForm::governor_id, self.governor_box(), self.governor_pictures());
		tooltip(self.governor_button(), labels::contact_governor);
		self.governor_button().unknown_630() = 0;
	}
	if (read(::source_literals::str_art_city_draft.ptr(), CityForm::draft_path)) {
		for (int32_t k = 0, x = 1; x < 0x3d; ++k, x += 0x14) cut(self.draft_pictures()[u32(k)], x, 1, 0x14, 0x15);
		placed(self.draft_box(), 0x14, 0x15, 0x376, 0x20c);
		button(self.draft_button(), CityForm::draft_id, self.draft_box(), self.draft_pictures());
		tooltip(self.draft_button(), labels::draft_citizen);
		self.draft_button().unknown_630() = 0;
	}
	if (read(::source_literals::str_art_city_icons42.ptr(), CityForm::icons42_path))
		for (int32_t k = 0, x = 1; x < 0xad; ++k, x += 0x2b) cut(self.large_icons()[u32(k)], x, 1, 0x2a, 0x2a);
	const std::pair<gaddr<const char>, CityForm::Path> bar_files[] = {
	    {::source_literals::str_art_city_queuebase.ptr(), CityForm::queuebase_path}, {::source_literals::str_art_city_queue_box.ptr(), CityForm::queue_box_path},
	    {::source_literals::str_art_city_queue_bar.ptr(), CityForm::queue_bar_path}, {::source_literals::str_art_city_bottom_bar.ptr(), CityForm::bottom_bar_path},
	    {::source_literals::str_art_city_bottom_alpha.ptr(), CityForm::bottom_alpha_path}, {::source_literals::str_art_city_top_bar.ptr(), CityForm::top_bar_path},
	    {::source_literals::str_art_city_top_alpha.ptr(), CityForm::top_alpha_path}};
	const Sprite bars[] = {self.queue_base(), self.queue_box(), self.queue_bar(), self.bottom_bar(),
	                       self.bottom_alpha(), self.top_bar(), self.top_alpha()};
	for (uint32_t k = 0; k < 7; ++k)
		if (read(bar_files[k].first, bar_files[k].second)) whole(bars[k]);
	if (read(::source_literals::str_art_city_prod.ptr(), CityForm::prod_path)) {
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
	if (read(::source_literals::str_art_city_pophead.ptr(), CityForm::pophead_path)) whole(self.citizens_head());
	if (read(::source_literals::str_art_city_luxuries.ptr(), CityForm::luxuries_path)) {
		// Cells of 22 pixels, at most 8 across, in an array of the heap,
		// the old one deleted.
		int32_t cols = surface_width() / 0x16;
		cols = cols < 8 ? surface_width() / 0x16 : 8;
		int32_t rows = surface_height() / 0x16;
		if (const Sprite old = *self.luxury_icons()) {
			old.delete_vector_at(c, depth, 3);
			self.luxury_icons() = nullptr;
		}
		if (cols && rows) {
			const uint32_t count = u32(rows) * u32(cols);
			const gaddr<void> block = direct_at<crt::operator_new>(c, depth, count * Sprite::size + SpriteArray::header_size);
			gaddr<Sprite> sprites = nullptr;
			if (block) {
				Bytes(c, block).at<uint32_t>(0).set(count);
				sprites = (block.as<uint8_t>() + SpriteArray::header_size).as<Sprite>();
				direct_at<crt::eh_vector_constructor_iterator>(c, depth, sprites, Sprite::size,
				                                               static_cast<int32_t>(count), ::civ3::code_of<&civ3::engine::sprite_construct>(),
				                                               ::civ3::code_of<&civ3::engine::sprite_destruct>());
			}
			self.luxury_icons() = sprites;
			const Array<Sprite, 0> icons = elements(c, sprites.as<Sprite>());
			uint32_t sprite = 0;
			for (int32_t y = 0; rows > 0; --rows, y += 0x16)
				for (int32_t col = 0, x = 0; col < cols; ++col, x += 0x16, ++sprite)
					cut(icons[sprite], x, y, 0x16, 0x16);
		}
	}
	civ3::direct_at<civ3::engine::surface_release>(c, depth, surface);
	// The texts, where Text\labels.txt resolves anew: each section's lines
	// copied into blocks of the heap.
	const gaddr<char> labels =
	    direct_at<paths::scenario_resolve>(c, depth, civ3::the_scenario(c),
	                                       ::civ3::source_literals::str_labels_txt.ptr().as<const char>(), true);
	const gaddr<char> labels_kept = self.paths()[CityForm::labels_path].ptr();
	if (!crt::same_ignoring_case(c, labels, labels_kept)) {
		Bytes(c, labels_kept).strcpy(Bytes(c, labels));
		civ3::direct_at<civ3::engine::text_reader_construct>(c, depth, reader);
		civ3::direct_at<civ3::engine::text_reader_init>(c, depth, reader, 0x400);
		const auto line = [&] { return civ3::direct_at<civ3::engine::text_reader_read_line>(c, depth,
			reader); };
		const auto keep = [&](gaddr<char> from) {
			const gaddr<void> block =
			    direct_at<crt::operator_new>(c, depth, u32(Bytes(c, from).str().size()) + 1);
			Bytes(c, block).strcpy(Bytes(c, from));
			return block;
		};
		const struct {
			gaddr<const char> section;
			gaddr<gaddr<char>> at;
			uint32_t count;
		} sections[] = {{::source_literals::str_cs_section_labels.ptr(), self.section_labels().ptr(), 19},
		                {::source_literals::str_cs_city_name.ptr(), self.city_name_texts().ptr(), 3},
		                {::source_literals::str_cs_culture_panel.ptr(), self.culture_texts().ptr(), 2},
		                {::source_literals::str_cs_queue.ptr(), self.queue_texts().ptr(), 3},
		                {::source_literals::str_cs_garrison.ptr(), self.garrison_texts().ptr(), 5}};
		for (const auto& sec : sections) {
			if (civ3::direct_at<civ3::engine::text_reader_open>(c, depth, reader, labels,
				sec.section)) continue;
			for (uint32_t k = 0; k < sec.count; ++k) deref(c, sec.at.plus(static_cast<int32_t>(k))) = keep(line()).as<char>();
		}
		if (!civ3::direct_at<civ3::engine::text_reader_open>(c, depth, reader, labels,
			::source_literals::str_cs_mouseover.ptr())) {
			// The regions of the mouse's tips: the food's two boxes, the
			// halves of the shields', the six boxes from the tax's, and the
			// signs of the tax's, the science's and the luxuries' rows past
			// their boxes, each with its line.
			const auto region = [&](int32_t id, int32_t x, int32_t y, int32_t w, int32_t h) {
				civ3::direct_at<civ3::ui::region_map_add>(c, depth,
					self.window().regions(), id, 0, x, y, w, h, line());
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
			Bytes(c, line_copy.ptr()).strcpy(Bytes(c, line()));
			if (const gaddr<void> old = self.line_copy()) {
				direct_at<crt::operator_delete>(c, depth, old);
				self.line_copy() = nullptr;
			}
			self.line_copy() = keep(line_copy.ptr());
			self.window().regions().hover_delay() = 500;
		}
		reader.vtable() = CIV3_VTABLE(text_reader_vtable);
		civ3::direct_at<civ3::engine::text_reader_base_destruct>(c, depth, reader);
	}
	for (Ptr<Sprite> icons : {self.improvement_icons_small(), self.improvement_icons_large()}) {
		if (const Sprite old = *icons) {
			old.delete_vector_at(c, depth, 3);
			icons = nullptr;
		}
	}
	civ3::direct_at<civ3::engine::surface_destruct>(c, depth, surface);
}

void city_form_draw(rc::Cpu& c, CityForm self) {
	// The locals whose addresses the callees get, where the original's frame
	// has them: the digits, the box of a stock, the units' box and the two
	// counts its drawing returns, and the production's two lines; the calls
	// go below it.
	constexpr uint32_t depth = 0x2c4;

	civ3::storage_t<char[12]> digits_storage{};
	const Text<12> digits = civ3::local_view<char[12]>(digits_storage);
	civ3::storage_t<int32_t[4]> stock_box_storage{};
	const Array<Field<int32_t>, 4> stock_box = civ3::local_view<int32_t[4]>(stock_box_storage);
	civ3::storage_t<UiRect> units_box_storage{};
	const UiRect units_box = civ3::local_view<UiRect>(units_box_storage);
	civ3::storage_t<int32_t> rows_storage{};
	civ3::storage_t<int32_t> first_storage{};
	Local<int32_t> first = civ3::local_view<int32_t>(first_storage), rows = civ3::local_view<int32_t>(rows_storage);
	civ3::storage_t<CityProductionText> production_storage{};
	const CityProductionText production = civ3::local_view<CityProductionText>(production_storage);
	if (!self.city()) return;
	const City city(c, self.city());
	const Form form = self.form();
	const Surface surface = surface_of(c, self); const gaddr<char> temp = civ3::temp_str(c).ptr();
	const auto label_text = [&](CityForm::Label k) { return self.section_labels()[k].get(); };
	const auto owner = [&] { return player(c, city.owner()); };
	const auto food_cost = [&] {
		return civ3::direct_at<civ3::players::food_cost_factor>(c, depth,
			owner(), false);
	};
	const auto size_level = [&] { return direct_at<cities::size_level>(c, depth, city); };
	const auto font = [&](uint32_t size, uint32_t shadow) {
		civ3::direct_at<civ3::engine::surface_set_font>(c, depth, surface,
			civ3::ui::font_get_at(c, depth, size, shadow, 0), civ3::DrawingFont::none(c),
			civ3::DrawingFont::none(c), civ3::DrawingFont::none(c));
	};
	const auto style = [&](uint32_t color) { civ3::direct_at<civ3::engine::surface_set_style0>(c, depth,
		surface, color, ~0u, 2, 2); };
	// The usual fonts: the headings' (0xc) and the values' (0xa), white.
	const auto font_style = [&](uint32_t size) {
		font(size, 0);
		style(0x80000000);
	};
	const auto draw_text = [&](gaddr<char> text, int32_t x, int32_t y) {
		return static_cast<int32_t>(civ3::direct_at<civ3::engine::surface_draw_text>(c, depth,
			surface, text, u32(x), u32(y), Bytes(c, text).str().size()));
	};
	// A heading of the screen's texts at (x, y), returning where it ends.
	const auto heading = [&](CityForm::Label k, int32_t x, int32_t y) {
		const gaddr<char> text = label_text(k);
		return text ? draw_text(text, x, y) : x;
	};
	const auto append = [&](gaddr<const char> text) { Bytes(c, temp).strcat(Bytes(c, text)); };
	const auto append_number = [&](int32_t v) {
		civ3::crt::write_decimal(c, digits.ptr().as<char>(), v);
		append(digits.ptr());
	};
	const auto label = [&](uint32_t offset) {
		return civ3::direct_at<civ3::engine::text_buffer_check_ptr>(c, depth,
			civ3::the_text_buffer(c),
			civ3::text_labels(c)[offset / sizeof(uint32_t)].get());
	};
	const auto sprite = [&](Sprite s_, int32_t x, int32_t y) {
		civ3::direct_at<civ3::engine::sprite_draw>(c, depth, s_, surface,
			u32(x), u32(y), civ3::Palette::none(c));
	};
	const auto icon_of = [&](CityForm::Icon k) -> civ3::Sprite { return self.icons()[k]; };
	const auto stock = [&](uint32_t kind, UiRect box, int32_t per, int32_t a, int32_t b, int32_t c_) {
		direct_at<city_form_draw_stock>(c, depth, self, s32(kind), box, per, a, b, c_);
	};
	const auto redraw = [&](Button b) { b.as<::civ3::Window>().refresh_at(c, depth); };
	// n icons of width w in `room`: each its width apart, or squeezed
	// together to fit, at least 1 apart.
	const auto step_of = [](int32_t n, int32_t w, int32_t room) {
		if (n <= 1 || static_cast<int32_t>(u32(n) * u32(w)) <= room) return w;
		const int32_t v = (room - w) / (n - 1);
		return w < 1 || v < 1 ? 1 : v > w ? w : v;
	};

	const int32_t cost_factor = food_cost();
	const int32_t left = (civ3::the_scenario(c).screen_width() - self.background().width()) / 2;
	const int32_t top = (civ3::the_scenario(c).screen_height() - self.background().height()) / 2;
	const auto jgl = [&] { return self.form().surface().jgl_surface().get(); };
	if (const JglSurface j = civ3::deref(c, jgl())) j.reset_clip_at(c, depth);
	civ3::direct_at<civ3::engine::form_clear>(c, depth, form, 0x80000000);
	{
		const civ3::engine::WindowSurface j = civ3::cast<civ3::engine::WindowSurface>(c, jgl());
		const uint32_t state = j ? j.clear_colour_at(c, depth) : 0xff;
		civ3::direct_at<civ3::engine::window_fill_rect>(c, depth, form, u32(left), u32(top),
			u32(self.background().width()), u32(self.background().height()), state);
	}
	direct_at<city_form_draw_yields>(c, depth, self);
	direct_at<city_form_draw_border>(c, depth, self);
	sprite(self.background(), left, top);
	direct_at<city_draw_citizens>(c, depth, City(c, self.city()), surface, civ3::cast<UiRect>(c, self.citizens_box()), uint8_t{0});
	direct_at<city_form_draw_header>(c, depth, self, left, top + 8);
	font_style(0xc);
	if (const gaddr<char> text = label_text(CityForm::improvements_label)) draw_text(text, self.improvements_box()[0] + 9, top + 0x202);
	direct_at<city_form_fill_improvements>(c, depth, self);

	// The culture: its owner's in the city against the next power of the
	// border factor, its bar, the turns to that, and the two numbers.
	const int32_t culture = city.culture()[city.owner()];
	const int32_t factor = civ3::the_scenario(c).rules().border_factor();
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
		civ3::temp_str(c).bytes()[0] = 0;
		append_number(city.culture_income());
		append(::civ3::source_literals::str_space.ptr());
		append(label_text(CityForm::per_turn_label));
		draw_text(temp, end + 10, top + 8);
	}
	if (culture > 0) {
		const uint32_t color = 0x80006f0au;
		civ3::direct_at<civ3::engine::window_fill_rect>(c, depth, form, u32(left + 0x2d0),
			u32(top + 0x26), u32(civ3::ftol(static_cast<double>(share) * 105.0)), 0xe, color);
		if (city.culture_income() > 0) {
			civ3::temp_str(c).bytes()[0] = 0;
			append(label(labels::expand));
			append(::civ3::source_literals::str_space.ptr());
			append(label(labels::in));
			append(::civ3::source_literals::str_space.ptr());
			const int32_t left_over = static_cast<int32_t>(u32(next) - u32(culture)), income = city.culture_income();
			int32_t turns = left_over / income;
			if (left_over > static_cast<int32_t>(u32(turns) * u32(income))) ++turns;
			append_number(turns);
			append(::civ3::source_literals::str_space.ptr());
			append(self.section_labels()[turns == 1 ? CityForm::turn_label : CityForm::turns_label].get());
			draw_text(temp, left + 0x2d6, top + 0x29);
		}
	}
	civ3::temp_str(c).bytes()[0] = 0;
	civ3::crt::format(c, temp, ::source_literals::str_culture_count.ptr(),
		civ3::crt::string_arg(c, self.culture_texts()[1].get()),
		static_cast<int32_t>(u32(culture)),
		static_cast<int32_t>(u32(next)));
	draw_text(temp, left + 0x2d0, top + 0x3e);

	// The food: the turns to grow (red when it starves), its two numbers, the
	// icons and its stock.
	font_style(0xa);
	civ3::temp_str(c).bytes()[0] = 0;
	{
		gaddr<char> text = nullptr;
		const int32_t surplus = city.yields()[City::food_surplus];
		if (surplus < 0) {
			font(0xe, 1);
			style(0x80007c00u);
			text = label_text(CityForm::starving_label);
		} else if (surplus == 0) {
			text = label_text(CityForm::stagnant_label);
		} else {
			append(label_text(CityForm::growth_label));
			append(::civ3::source_literals::str_space.ptr());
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
			append(::civ3::source_literals::str_space.ptr());
			text = self.section_labels()[turns > 1 ? CityForm::turns_label : CityForm::turn_label].get();
		}
		append(text);
		const civ3::Array<civ3::Field<int32_t>, 4> food = self.food_box();
		civ3::direct_at<civ3::engine::surface_draw_text_fit>(c, depth, surface, temp,
			food[0] + 0xf, self.eaten_box()[1] - 7, food[2] - food[0] - 0x1e);
	}
	// A heading and its number: its yields summed, then the screen's text of
	// a turn.
	const auto heading_number = [&](CityForm::Label k, int32_t x, int32_t y, int32_t number, int32_t ny) {
		font_style(0xc);
		const int32_t end = heading(k, x, y);
		font_style(0xa);
		civ3::temp_str(c).bytes()[0] = 0;
		append_number(number);
		append(::civ3::source_literals::str_space.ptr());
		append(label_text(CityForm::per_turn_label));
		draw_text(temp, end + 10, ny);
	};
	heading_number(CityForm::production_label, self.shields_box()[0] + 0xc, top + 0x202,
	               city.yields()[City::shields_net] + city.yields()[City::shield_waste], self.shields_box()[1] + 4);
	direct_at<city_draw_production_income_icons>(c, depth, city, surface, civ3::cast<UiRect>(c, self.shields_box()));
	heading_number(CityForm::food_label, self.shields_box()[0] + 0xc, self.eaten_box()[1] - 10,
	               city.yields()[City::food_eaten] + city.yields()[City::food_surplus], self.eaten_box()[1] - 10);
	direct_at<city_form_draw_food>(c, depth, self);
	{
		const auto box = [&](uint32_t k) { return stock_box[k]; };
		for (uint32_t k = 0; k < 4; ++k) box(k) = self.food_box()[k].get();
		const int32_t cost = food_cost();
		const int32_t half = static_cast<int32_t>((u32(size_level()) + 1) * u32(cost) * 2) / 2;
		if (static_cast<uint32_t>(civ3::direct_at<civ3::cities::count_improvements_with_flag>(c, depth, city, 0x200)) && city.food() >= half) {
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
			stock(6, civ3::cast<UiRect>(c, stock_box), per, static_cast<int32_t>(count), half, mark);
			const int32_t x = box(0) + 3;
			const gaddr<char> text = label_text(CityForm::granary_label);
			const int32_t end = text ? draw_text(text, x, box(1) - 8) : x;
			const uint32_t color = 0x80000200u;
			const int32_t y = box(1) - 4;
			civ3::direct_at<civ3::engine::surface_draw_line>(c, depth, surface, u32(end + 4),
				u32(y), u32(box(2) - 0x28), u32(y), color);
			const int32_t box_top = self.food_box()[1];
			box(1) = box_top;
			box(3) = (self.food_box()[3] - box_top) / 2 + box_top - 4;
			stock(6, civ3::cast<UiRect>(c, stock_box), per, static_cast<int32_t>(count), static_cast<int32_t>(u32(city.food()) - u32(half)), mark);
		} else {
			stock(6, civ3::cast<UiRect>(c, stock_box), static_cast<int32_t>(u32(size_level()) * 2 + 2), cost_factor, city.food(), -1);
		}
	}

	// The commerce: its sum with what corruption takes, the corruption, then
	// each of tax, science and luxury with its rate.
	const civ3::Array<civ3::Field<int32_t>, 4> commerce_box = self.commerce_box();
	heading_number(CityForm::commerce_label, commerce_box[0] + 0xc, commerce_box[1] + 8,
	               city.yields()[City::commerce_net] + city.yields()[City::corruption], commerce_box[1] + 10);
	if (city.yields()[City::corruption] > 0) {
		civ3::temp_str(c).bytes()[0] = 0;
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
		civ3::temp_str(c).bytes()[0] = 0;
		append_number(commerce(r.kind));
		append(::civ3::source_literals::str_space.ptr());
		append(::civ3::source_literals::str_open_paren.ptr());
		append_number(rate(r.kind) * 10);
		append(label_text(CityForm::percent_label));
		append(::civ3::source_literals::str_close_paren.ptr());
		civ3::direct_at<civ3::engine::surface_draw_text_right>(c, depth, surface, temp,
			u32(commerce_box[2] + 0x3c), u32(commerce_box[1] + r.dy), Bytes(c, temp).str().size());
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
	if (const gaddr<char> text = label_text(CityForm::resources_label)) draw_text(text, left + 0x11, top + 8);
	font_style(0xa);
	const auto goods = [&] { return civ3::the_scenario(c).resources(); };
	const auto strategic = [&](int32_t g) {
		return direct_at<cities::has_resource>(c, depth, city, g) &&
		       static_cast<uint8_t>(civ3::direct_at<civ3::biq::resource::is_strategic>(c, depth,
			goods()[u32(g)]));
	};
	const auto good_count = [&] { return civ3::the_scenario(c).resource_count().get(); };
	int32_t held = 0;
	for (int32_t g = good_count() - 1; g >= 0; --g)
		if (strategic(g)) ++held;
	const bool more = held > 8;
	const Button more_button = self.resources_button();
	if (more) {
		more_button.as<::civ3::Window>().open_at(c, depth, 0);
	} else {
		int32_t x = left + 6;
		const auto icon = [&](int32_t g) {
			return direct_at<map_renderer_resource_sprite>(c, depth, the_map_renderer(c),
			                                               goods()[u32(g)].icon().get(), false);
		};
		for (int32_t g = good_count() - 1; g >= 0; --g) {
			if (!strategic(g)) continue;
			sprite(icon(g), x, top + 0x15);
			civ3::temp_str(c).bytes()[0] = 0;
			append_number(player(c, City(c, self.city()).owner()).spare_resources()[u32(g)] + 1);
			const int32_t h = icon(g).height();
			civ3::direct_at<civ3::engine::surface_draw_text_centered>(c, depth, surface, temp,
				u32(x), u32(h + top + 0x15), 0x31, Bytes(c, temp).str().size());
			x += 0x24;
		}
		more_button.as<::civ3::Window>().close_at(c, depth);
	}

	// The units in the city, with the scroll bar where they overflow.
	font_style(0xc);
	if (const gaddr<char> text = self.garrison_texts()[0].get()) draw_text(text, self.units_box()[0] + 9, top + 0x2cf);
	{
		first = 0;
		rows = 0;
		// The units' box, 0x10 below its heading.
		const UiRect drawn = units_box;
		const civ3::Array<civ3::Field<int32_t>, 4> from = self.units_box();
		drawn.left() = from[0];
		drawn.top() = from[1] + 0x10;
		drawn.right() = from[2];
		drawn.bottom() = from[3];
		const ScrollBar units = self.units_scroll_bar();
		const Window scroll = units.form().window();
		if (direct_at<city_draw_units>(c, depth, city, surface, units_box, self.first_unit_row().get(),
		                              first.ptr(), 0, rows.ptr())) {
			direct_at<scroll_bar_set_range>(c, depth, units, 0, rows.get());
			self.units_rows() = rows.get();
			direct_at<scroll_bar_set_position>(c, depth, units, self.first_unit_row().get());
			if (!civ3::direct_at<civ3::engine::window_shown>(c, depth, scroll)) scroll.open_at(c, depth, 0);
		} else {
			scroll.close_at(c, depth);
		}
	}

	// The pollution's icons.
	font_style(0xc);
	if (const gaddr<char> text = label_text(CityForm::pollution_label)) draw_text(text, left + 0xa2, top + 0x2cf);
	if (const int32_t pollution = direct_at<cities::total_pollution>(c, depth, city); pollution > 0) {
		int32_t x = left + 0xa2;
		const Sprite icon = icon_of(CityForm::pollution_icon);
		const int32_t y = self.pollution_box()[1] + 0xc;
		const int32_t step = step_of(pollution, icon.width(), self.pollution_box()[2] - x);
		for (int32_t k = pollution; k > 0; --k, x = static_cast<int32_t>(u32(x) + u32(step))) sprite(icon, x, y);
	}
	// What is left in the text buffer, on the first button's surface.
	civ3::direct_at<civ3::engine::surface_draw_text>(c, depth,
		self.production_button().control().form().surface(), temp, u32(left),
		u32(top + 0x64), Bytes(c, temp).str().size());
	for (const Button b : {self.production_button(), self.hurry_button(), self.governor_button(), self.draft_button()}) redraw(b);
	if (more) redraw(self.resources_button());

	// The production: its picture, its turns, the buttons and the lists, and
	// its stock of shields.
	const int32_t type = city.order().type(), id = city.order().id();
	direct_at<city_form_draw_production_art>(c, depth, self, type, id, self.production_button().control().form());
	direct_at<city_form_print_production>(c, depth, self, production, 0x100);
	{
		const civ3::Array<civ3::Field<int32_t>, 4> box = self.shields_stock_box();
		const int32_t y = box[1] - 9, x = box[0];
		const int32_t w = box[2] - x;
		const DrawingFont f = civ3::ui::font_get_at(c, depth, 0xa, 0, 0);
		// The second of the two lines of city_form_print_production.
		const gaddr<char> line = production.turns().ptr();
		civ3::direct_at<civ3::engine::surface_draw_text_centered_in>(c, depth, surface,
			f, line, u32(x), u32(y), u32(w), Bytes(c, line).str().size());
	}
	// The City View button, shown but where game_setup_unknown_1a72 is set.
	const Button city_view = self.city_view_button();
	if (!civ3::the_scenario(c).game_setup().unknown_1a72()) {
		city_view.as<::civ3::Window>().open_at(c, depth, 0);
		redraw(city_view);
	} else {
		city_view.as<::civ3::Window>().close_at(c, depth);
	}
	for (const Button b : {self.close_button(), self.next_button(), self.previous_button()}) redraw(b);
	// The production list and the queue, virtual bases.
	if (self.list_shown()) self.production_list().box().window().as<::civ3::Window>().refresh_at(c, depth);
	if (self.queue_shown()) self.queue_list().box().window().as<::civ3::Window>().refresh_at(c, depth);
	int32_t cost = 0;
	if (type == City::improvement) {
		cost = civ3::direct_at<civ3::players::improvement_cost>(c, depth,
			owner(), id, false);
		if (civ3::the_scenario(c).buildings()[u32(id)].flags() & 0x80000) cost = 0;
	} else if (type == City::unit) {
		cost = civ3::direct_at<civ3::players::unit_cost>(c, depth,
			owner(), id, false);
	}
	const auto shields = civ3::direct_at<civ3::cities::shields_toward_order>(c, depth,
		city);
	if (cost_factor == 0 || (cost_factor == -1 && cost == INT32_MIN)) divide_error(c, "city_form_draw");
	stock(4, civ3::cast<UiRect>(c, self.shields_stock_box()), cost / cost_factor, cost_factor, shields, cost);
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
