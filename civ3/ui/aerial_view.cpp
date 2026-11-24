// The City View's window (civ3/include/civ3/ui/aerial_view.h): its life and
// its art's freeing, its opening, its city's site and plan, and its methods.

#include "civ3/ui/aerial_view.h"

#include "civ3/crt/runtime.h"
#include "civ3/game/biq/civilization.h"
#include "civ3/game/map.h"
#include "civ3/game/tile.h"
#include "civ3/guest/override.h"
#include "civ3/ui/aerial_view_parts.h"
#include "civ3/ui/civilopedia.h"
#include "civ3/ui/game_popup.h"

CIV3_HAND_WRITTEN(building_civilopedia_kind);
CIV3_HAND_WRITTEN(close_popups);
CIV3_HAND_WRITTEN(play_sound_effect);
CIV3_HAND_WRITTEN(atexit);
CIV3_HAND_WRITTEN(font_get);
CIV3_HAND_WRITTEN(feedback_on);
CIV3_HAND_WRITTEN(feedback_play);
CIV3_HAND_WRITTEN(feedback_stop);
CIV3_HAND_WRITTEN(form_clear);
CIV3_HAND_WRITTEN(form_construct);
CIV3_HAND_WRITTEN(sprite_construct);
CIV3_HAND_WRITTEN(sprite_release);
CIV3_HAND_WRITTEN(sprite_draw_direct);
CIV3_HAND_WRITTEN(surface_fill);
CIV3_HAND_WRITTEN(surface_get_pixel);
CIV3_HAND_WRITTEN(surface_construct);
CIV3_HAND_WRITTEN(surface_destruct);
CIV3_HAND_WRITTEN(surface_init);
CIV3_HAND_WRITTEN(surface_release);
CIV3_HAND_WRITTEN(surface_set_font);
CIV3_HAND_WRITTEN(surface_text_width);
CIV3_HAND_WRITTEN(tooltip_hide);
CIV3_HAND_WRITTEN(window_create);
CIV3_HAND_WRITTEN(window_invalidate);
CIV3_HAND_WRITTEN(window_set_cursor);
CIV3_HAND_WRITTEN(window_set_cursor_image);
CIV3_HAND_WRITTEN(window_show_tip);
CIV3_HAND_WRITTEN(window_shown);

namespace civ3::ui {

using namespace aerial;

namespace {

// The arrow, the cursor the view goes back to off a building.
constexpr uint32_t arrow_cursor = 0x7f00;
// The keys that close it.
constexpr int32_t key_escape = 0x1b, key_return = 0xd;

bool is_wonder(const rc::Cpu& c, int32_t b) {
	const uint32_t kind = building(c, b).characteristics();
	return (kind & biq::Building::wonder) || (kind & biq::Building::small_wonder);
}

// The hit map's pixel under (x, y), a building's index or 255 off them,
// which `hovered` takes (-1 for 255).
uint32_t pixel_under(rc::Cpu& c, AerialView self, int32_t x, int32_t y) {
	const uint32_t pixel = call_method(c, civ3_surface_get_pixel, self.hit_map().addr, {u32(x), u32(y)});
	self.hovered() = s32(pixel);
	if (pixel == 0xff) self.hovered() = -1;
	return pixel;
}

void arrow_back(rc::Cpu& c, AerialView self) {
	if (!self.cursor_set()) return;
	call_method(c, civ3_window_set_cursor, self.addr, {arrow_cursor});
	self.cursor_set() = 0;
}

// The building's page of the Civilopedia, after its sound (a click's, which
// a right click asks for as the left one does).
void open_page(rc::Cpu& c, int32_t b) {
	const uint32_t kind = call(c, civ3_building_civilopedia_kind, {u32(b)});
	const Civilopedia pedia(c, globals::civilopedia);
	const int32_t link = direct<civilopedia_link>(c, pedia, b, s32(kind));
	direct<civilopedia_show_entry>(c, pedia, link, uint8_t{1});
}

// A tile of the map by its place, as the view reads them: the index's low
// 16 bits.
Tile tile_at(rc::Cpu& c, int32_t x, int32_t y) {
	const Map m = the_map(c);
	const uint32_t index = (u32(m.width() >> 1) * u32(y) + (u32(x) & 0xffff) / 2) & 0xffff;
	return direct<map::tile>(c, m, s32(index));
}

bool on_map(rc::Cpu& c, int32_t x, int32_t y) {
	const Map m = the_map(c);
	return x >= 0 && x < m.width() && y >= 0 && y < m.height();
}

// The background's terrain for the city's tile's base terrain (Tile's).
int32_t terrain_for(rc::Cpu& c, Tile t) {
	switch (s32(t.call_virtual(c, Tile::base_terrain_slot))) {
	case Tile::desert: return AerialView::desert;
	case Tile::plains: return AerialView::plains;
	case Tile::tundra: return AerialView::tundra;
	default: return AerialView::grassland;
	}
}

// A sprite of the heap deleted (its vtable's slot 0), and its slot cleared.
void delete_sprite(rc::Cpu& c, Field<uint32_t> slot) {
	if (!slot) return;
	call_virtual(c, slot, 0, {1});
	slot = 0;
}

// A sprite in place destroyed, as the original inlines its destructor.
void destroy_sprite(rc::Cpu& c, Sprite sprite) {
	sprite.vtable() = globals::sprite_vtable;
	call_method(c, civ3_sprite_release, sprite.addr);
}

// The sprite constructed in place at the walls' fifth place, whose first
// dword is the fifth piece's slot.
Sprite fifth_piece(AerialView self) { return Sprite(self.mem, self.pieces()[4].addr); }

// Whether the plan's table has a lot of building `b`: of its 13 rows of 17
// lots, or, as the original reads 14 rows of 18 at the table's stride, also
// the next row's first lot after each row and the next plan's first row and
// lot after them.
bool has_lot(const rc::Cpu& c, int32_t layout, int32_t b, bool overread) {
	const int32_t extra = overread ? 1 : 0;
	for (int32_t row = 0; row < AerialView::rows + extra; ++row)
		for (int32_t column = 0; column < AerialView::columns + extra; ++column)
			if (lot(c, layout, row, column) == b) return true;
	return false;
}

} // namespace

AerialView aerial_view_construct(rc::Cpu& c, AerialView self) {
	call_method(c, civ3_form_construct, self.addr);
	direct<button_construct>(c, self.close_button());
	call_method(c, civ3_surface_construct, self.hit_map().addr);
	call_method(c, civ3_sprite_construct, self.background().addr);
	call_method(c, civ3_sprite_construct, fifth_piece(self).addr);
	call_method(c, civ3_sprite_construct, self.spare_sprite().addr);
	direct<crt::eh_vector_constructor_iterator>(c, gaddr<void>(self.terrain_sprites().addr), Sprite::size, 4 * 7,
	                                            entries::sprite_construct, entries::sprite_destruct);
	self.form().window().vtable() = globals::aerial_view_vtable;
	self.form().surface().vtable() = globals::aerial_view_surface_vtable;
	return self;
}

void aerial_view_destruct(rc::Cpu& c, AerialView self) {
	self.form().window().vtable() = globals::aerial_view_vtable;
	self.form().surface().vtable() = globals::aerial_view_surface_vtable;
	direct<aerial_view_free_art>(c, self);
	direct<crt::eh_vector_destructor_iterator>(c, gaddr<void>(self.terrain_sprites().addr), Sprite::size, 4 * 7,
	                                           entries::sprite_destruct);
	destroy_sprite(c, self.spare_sprite());
	destroy_sprite(c, fifth_piece(self));
	destroy_sprite(c, self.background());
	call_method(c, civ3_surface_destruct, self.hit_map().addr);
	destruct_popup_button<Inline::once>(c, 0, self.close_button());
	call_method(c, civ3_form_destruct, self.addr);
}

void aerial_view_free_art(rc::Cpu& c, AerialView self) {
	for (uint32_t k = 0; k < u32(AerialView::art_slots); ++k) {
		self.art_taken()[k] = 0;
		self.art_of()[k] = AerialView::no_art;
		delete_sprite(c, self.building_sprites()[k]);
		delete_sprite(c, self.building_shadows()[k]);
	}
	for (uint32_t k = 0; k < 8; ++k) {
		delete_sprite(c, self.plot_sprites()[k]);
		delete_sprite(c, self.plot_shadows()[k]);
	}
	for (uint32_t k = 0; k < 6; ++k) {
		delete_sprite(c, self.low_tower_sprites()[k]);
		delete_sprite(c, self.low_tower_shadows()[k]);
		if (k < 4) {
			delete_sprite(c, self.high_tower_sprites()[k]);
			delete_sprite(c, self.high_tower_shadows()[k]);
		}
	}
	for (uint32_t k = 0; k < 12; ++k) {
		delete_sprite(c, self.house_sprites()[k]);
		delete_sprite(c, self.house_shadows()[k]);
	}
	for (uint32_t k = 0; k < 18; ++k) delete_sprite(c, self.road_sprites()[k]);
	// The fifth piece is the sprite in place, which the destructor releases.
	// (The original then deletes the third and fourth pieces again where
	// they are not null, which this loop has made them.)
	for (uint32_t k = 0; k < 14; ++k)
		if (k != 4) delete_sprite(c, self.pieces()[k]);
}

void aerial_view_release(rc::Cpu& c, AerialView self) {
	call_method(c, civ3_surface_release, self.hit_map().addr);
	self.hovered() = -1;
	for (uint32_t k = 0; k < 18; ++k) delete_sprite(c, self.road_sprites()[k]);
	for (uint32_t k = 0; k < u32(AerialView::art_slots); ++k) {
		delete_sprite(c, self.building_sprites()[k]);
		delete_sprite(c, self.building_shadows()[k]);
	}
	for (uint32_t k = 0; k < 12; ++k) {
		delete_sprite(c, self.house_sprites()[k]);
		delete_sprite(c, self.house_shadows()[k]);
	}
	// (As in the art's freeing, the original deletes the third and fourth
	// pieces again, which are null by then.)
	for (uint32_t k = 0; k < 14; ++k) delete_sprite(c, self.pieces()[k]);
}

void aerial_view_choose_layout(rc::Cpu& c, AerialView self) {
	const auto max_size = [&](uint32_t level) {
		return s32(rc::rd32(c.mem, globals::scenario_city_level_max_size + 4 * level));
	};
	const int32_t size = self.city()->population().size();
	int32_t layout = size > max_size(1) ? 2 : size > max_size(0) ? 1 : 0;
	// A plan lacks a building the city has where the largest plan has a lot
	// for it and the plan none. The original asks it of the largest too
	// (whether the city has each building, whose calls the tester logs),
	// which it takes either way.
	constexpr int32_t largest = 2;
	for (;; ++layout) {
		bool lacks = false;
		for (int32_t b = 0; b < building_count(c); ++b)
			if (direct<aerial_view_city_has>(c, self, b) && layout < largest && has_lot(c, largest, b, false) &&
			    !has_lot(c, layout, b, true))
				lacks = true;
		if (!lacks) break;
	}
	self.layout() = layout;
}

uint32_t aerial_view_delete(rc::Cpu& c, AerialView self, int32_t flags) {
	direct<aerial_view_destruct>(c, self);
	if (flags & 1) direct<crt::operator_delete>(c, gaddr<void>(self.addr));
	return self.addr;
}

uint32_t aerial_view_delete_from_surface(rc::Cpu& c, uint32_t surface, int32_t flags) {
	return direct<aerial_view_delete>(c, AerialView(c, surface - AerialView::surface_at), flags);
}

void aerial_view_open(rc::Cpu& c, AerialView self, gaddr<City> city) {
	if (!city.addr || rc::rd8(c.mem, globals::game_setup_unknown_1a72)) return;
	const City target(c, city.addr);
	self.cursor_set() = 0;
	self.era() = player(c, target.owner()).era();
	self.river_mouth() = 0;
	direct<aerial_view_set_city>(c, self, city);
	direct<aerial_view_load_terrain>(c, self);
	const uint32_t hit_map = self.hit_map().addr;
	call_method(c, civ3_surface_init, hit_map, {0x400, 0x300, 8, 1, 0, 0});
	const int32_t width = Field<int32_t>(c.mem, globals::screen_width).get(),
	              height = Field<int32_t>(c.mem, globals::screen_height).get();
	call_method(c, civ3_surface_fill, hit_map, {0, 0, u32(width), u32(height), 0xff});
	self.hovered() = -1;
	self.last_hovered() = -1;
	for (int32_t k = 0; k < AerialView::rows * AerialView::columns; ++k) self.lot_override()[u32(k)] = AerialView::empty;
	for (uint32_t k = 0; k < 0xff; ++k) self.landmark_twice()[k] = -1;
	call_method(c, civ3_window_create, self.addr,
	            {u32((width - 0x400) / 2), u32((height - 0x300) / 2), 0x400, 0x300, globals::str_none, 0x4020,
	             globals::main_screen, 0, 0});
	self.call_virtual(c, Window::open_slot, {0});
	call(c, civ3_close_popups, {0});
	self.call_virtual(c, Window::run_slot, {0, 0, 0});
}

void aerial_view_set_city(rc::Cpu& c, AerialView self, gaddr<City> city) {
	self.city().set(city.addr);
	if (!city.addr) return;
	direct<aerial_view_choose_layout>(c, self);
	const int32_t race = player(c, self.city()->owner()).race();
	const int32_t culture = Ptr<biq::Civilization>(c.mem, globals::scenario_civilizations)[u32(race)].culture_group();
	if (self.culture() != culture) self.culture() = culture;
	direct<aerial_view_read_site>(c, self, city, uint8_t{1});
	direct<aerial_view_load_roads>(c, self);
	direct<aerial_view_load_buildings>(c, self);
	self.unknown_2948() = 0;
}

uint8_t aerial_view_read_site(rc::Cpu& c, AerialView self, gaddr<City> city, uint8_t initial) {
	const City target(c, city.addr);
	// neighbor_offset's outputs, where the original's frame has them: the
	// first in the city's argument slot.
	constexpr uint32_t depth = 0x24;
	const gaddr<int32_t> dx(c.esp + 4), dy(c.esp - 0xc);
	const auto neighbour = [&](int32_t n, int32_t& x, int32_t& y) {
		direct_at<map::neighbor_offset>(c, depth, n, dx, dy);
		x = target.x() + s32(rc::rd32(c.mem, dx.addr));
		y = target.y() + s32(rc::rd32(c.mem, dy.addr));
	};
	self.near_river() = 0;
	// The water among the city's tile and the eight around it.
	int32_t water_tiles = 0;
	for (int32_t n = 0; n < 9; ++n) {
		int32_t x, y;
		neighbour(n, x, y);
		if (on_map(c, x, y) && s32(tile_at(c, x, y).call_virtual(c, Tile::terrain_type_slot)) >= Tile::coast) ++water_tiles;
	}
	// A river in the city's 21 tiles, one through a flood plain where the
	// city's own tile is desert or flood plain, and the sea within them
	// where none is next to the city.
	bool river = false, flood_plain = false, far_sea = false;
	for (int32_t n = 0; n < 21; ++n) {
		int32_t x, y;
		neighbour(n, x, y);
		if (!on_map(c, x, y)) continue;
		if (static_cast<uint8_t>(tile_at(c, x, y).call_virtual(c, Tile::has_river_slot))) {
			river = true;
			self.near_river() = 1;
			if (s32(tile_at(c, x, y).call_virtual(c, Tile::terrain_type_slot)) == Tile::flood_plain) {
				const int32_t own = s32(tile_at(c, target.x(), target.y()).call_virtual(c, Tile::terrain_type_slot));
				if (own == Tile::desert ||
				    s32(tile_at(c, target.x(), target.y()).call_virtual(c, Tile::terrain_type_slot)) == Tile::flood_plain)
					flood_plain = true;
			}
		}
		if (water_tiles == 0 && s32(tile_at(c, x, y).call_virtual(c, Tile::terrain_type_slot)) >= Tile::coast) far_sea = true;
	}
	uint8_t changed = 0;
	if (self.terrain() != terrain_for(c, tile_at(c, target.x(), target.y()))) {
		const int32_t terrain = terrain_for(c, tile_at(c, target.x(), target.y()));
		if (self.terrain() != terrain || !initial) {
			self.terrain() = terrain;
			direct<aerial_view_load_background>(c, self, owner_era(c, self), uint8_t{!initial});
			direct<aerial_view_load_roads>(c, self);
		}
		changed = 1;
	}
	int32_t water;
	if (river && flood_plain) {
		water = AerialView::flood_plain;
		if (water_tiles >= 1) self.river_mouth() = 1;
	} else if (water_tiles >= 5) {
		water = AerialView::wide_coast;
	} else if (water_tiles >= 3) {
		water = AerialView::coast;
	} else if (water_tiles >= 1) {
		water = AerialView::narrow_coast;
	} else if (river) {
		water = far_sea ? AerialView::river_and_sea : AerialView::by_river;
	} else {
		water = AerialView::inland;
	}
	if (direct<cities::can_trade_via_water>(c, target)) water += AerialView::water_trade;
	self.water() = water;
	return changed;
}

void aerial_view_paint(rc::Cpu& c, AerialView self) {
	if (!call_method(c, civ3_window_shown, self.addr)) return;
	direct<aerial_view_choose_layout>(c, self);
	// Black: the original asks jgl's IsRGB565 (slot 0xb4) first and doesn't
	// use the answer.
	call_method(c, civ3_form_clear, self.addr, {0x80000000});
	direct<aerial_view_load_background>(c, self, owner_era(c, self), uint8_t{0});
	const uint32_t surface = self.addr + AerialView::surface_at;
	call_method(c, civ3_sprite_draw_direct, self.background().addr, {surface, 0, 0, 0});
	direct<aerial_view_draw_terrain>(c, self, self.terrain(), self.water());
	const Button close = self.close_button();
	const int32_t left = self.close_box()[0], top = self.close_box()[1];
	direct<button_create>(c, close, gaddr<const char>(globals::str_none), 2, left, top, self.close_box()[2] - left,
	                      self.close_box()[3] - top, gaddr<void>(self.addr), 0u);
	for (uint32_t k = 0; k < 3; ++k) close.images()[k] = globals::exit_x_sprites + Sprite::size * k;
	close.call_virtual(c, Window::refresh_slot);
	direct<aerial_view_plan_roads>(c, self);
	direct<aerial_view_draw_roads>(c, self);
	direct<aerial_view_draw_water>(c, self);
	direct<aerial_view_draw_city>(c, self);
}

void aerial_view_mouse_move(rc::Cpu& c, AerialView self, int32_t x, int32_t y) {
	// The tip's rectangle, where the original's frame has it; the calls go
	// below it.
	constexpr uint32_t depth = 0x20;
	const uint32_t rect = c.esp - 0x10;
	if (pixel_under(c, self, x, y) == 0xff) arrow_back(c, self);
	if (self.hovered() == -1) {
		call(c, civ3_tooltip_hide);
		arrow_back(c, self);
		// The original stops the building's sound here where the sounds are
		// on and the building is one of the scenario's, which -1 never is: it
		// only asks whether they are on.
		if (self.hovered() != self.last_hovered()) call(c, civ3_feedback_on);
		self.last_hovered() = -1;
		arrow_back(c, self);
	}
	const int32_t now = self.hovered();
	if (now == self.last_hovered() || now == -1) return;
	const uint32_t surface = self.addr + AerialView::surface_at;
	method_at(c, depth, civ3_surface_set_font, surface, {call_at(c, depth, civ3_font_get, {0xc, 0, 0}), 0, 0, 0});
	call_at(c, depth, civ3_tooltip_hide);
	const int32_t width = s32(method_at(c, depth, civ3_surface_text_width, surface, {globals::temp_str}));
	rc::wr32(c.mem, rect, u32(x));
	rc::wr32(c.mem, rect + 4, u32(y));
	rc::wr32(c.mem, rect + 8, u32(width + x));
	rc::wr32(c.mem, rect + 12, u32(y + 0xc));
	method_at(c, depth, civ3_window_invalidate, self.addr, {rect});
	if (now >= 0 && now < building_count(c)) {
		method_at(c, depth, civ3_window_show_tip, self.addr, {building(c, now).name().addr, rect});
		if ((rc::rd32(c.mem, globals::game + 0x20) & 0x80000) && !self.cursor_set()) {
			method_at(c, depth, civ3_window_set_cursor_image, self.addr,
			          {globals::city_cursor, rc::rd32(c.mem, globals::city_cursor_x), rc::rd32(c.mem, globals::city_cursor_y)});
			self.cursor_set() = 1;
		}
		if (call_at(c, depth, civ3_feedback_on)) {
			// (The original asks twice whether the sounds are on.)
			const bool wonder = is_wonder(c, now);
			if (call_at(c, depth, civ3_feedback_on))
				call_at(c, depth, civ3_feedback_play, {wonder ? globals::str_mouseoverwonder : globals::str_mouseoverbuilding});
		}
	}
	self.last_hovered() = self.hovered();
}

void aerial_view_left_up(rc::Cpu& c, AerialView self, int32_t x, int32_t y) {
	call(c, civ3_tooltip_hide);
	const int32_t b = s32(pixel_under(c, self, x, y));
	if (b == 0xff) return;
	if (b < 0 || b >= building_count(c)) {
		call(c, civ3_feedback_stop, {globals::str_mouseoverbuilding});
		return;
	}
	if (call(c, civ3_feedback_on))
		call(c, civ3_feedback_stop, {is_wonder(c, b) ? globals::str_mouseoverwonder : globals::str_mouseoverbuilding});
	open_page(c, b);
}

void aerial_view_right_up(rc::Cpu& c, AerialView self, int32_t x, int32_t y) {
	call(c, civ3_tooltip_hide);
	const int32_t b = s32(pixel_under(c, self, x, y));
	if (b == 0xff || b < 0 || b >= building_count(c)) return;
	// A wonder's sound only where the sounds are on, as the left button's.
	const bool on = call(c, civ3_feedback_on) != 0;
	const uint32_t kind = building(c, b).characteristics();
	const bool wonder = (on && (kind & biq::Building::wonder)) || (kind & biq::Building::small_wonder);
	call(c, civ3_feedback_stop, {wonder ? globals::str_mouseoverwonder : globals::str_mouseoverbuilding});
	open_page(c, b);
}

void aerial_view_command(rc::Cpu& c, AerialView self, int32_t id) {
	if (id != 2) return;
	call(c, civ3_play_sound_effect, {7});
	direct<aerial_view_release>(c, self);
	self.call_virtual(c, Window::close_slot);
}

uint32_t aerial_view_key(rc::Cpu& c, AerialView self, int32_t, int32_t key) {
	if (key != key_escape && key != key_return) {
		self.call_virtual(c, Window::refresh_slot);
		return 1;
	}
	for (int32_t k = 0; k < AerialView::rows * AerialView::columns; ++k) self.lot_override()[u32(k)] = AerialView::empty;
	direct<aerial_view_release>(c, self);
	self.call_virtual(c, Window::close_slot);
	return 1;
}

} // namespace civ3::ui

// The global view's static constructor, and its destructor registered.
CIV3_CDECL(aerial_view_static_init) {
	civ3::direct<civ3::ui::aerial_view_construct>(c, civ3::AerialView(c, civ3::globals::aerial_view));
	return civ3::call(c, civ3_atexit, {civ3::entries::aerial_view_static_destruct});
}

CIV3_CDECL(aerial_view_static_destruct) {
	civ3::direct<civ3::ui::aerial_view_destruct>(c, civ3::AerialView(c, civ3::globals::aerial_view));
	return c.eax;
}

CIV3_ADAPTER(aerial_view_construct, civ3::ui::aerial_view_construct);
CIV3_ADAPTER(aerial_view_destruct, civ3::ui::aerial_view_destruct);
CIV3_ADAPTER(aerial_view_free_art, civ3::ui::aerial_view_free_art);
CIV3_ADAPTER(aerial_view_release, civ3::ui::aerial_view_release);
CIV3_ADAPTER(aerial_view_choose_layout, civ3::ui::aerial_view_choose_layout);
CIV3_ADAPTER(aerial_view_delete, civ3::ui::aerial_view_delete);
CIV3_ADAPTER(aerial_view_delete_from_surface, civ3::ui::aerial_view_delete_from_surface);
CIV3_ADAPTER(aerial_view_open, civ3::ui::aerial_view_open);
CIV3_ADAPTER(aerial_view_set_city, civ3::ui::aerial_view_set_city);
CIV3_ADAPTER(aerial_view_read_site, civ3::ui::aerial_view_read_site);
CIV3_ADAPTER(aerial_view_paint, civ3::ui::aerial_view_paint);
CIV3_ADAPTER(aerial_view_mouse_move, civ3::ui::aerial_view_mouse_move);
CIV3_ADAPTER(aerial_view_left_up, civ3::ui::aerial_view_left_up);
CIV3_ADAPTER(aerial_view_right_up, civ3::ui::aerial_view_right_up);
CIV3_ADAPTER(aerial_view_command, civ3::ui::aerial_view_command);
CIV3_ADAPTER(aerial_view_key, civ3::ui::aerial_view_key);
