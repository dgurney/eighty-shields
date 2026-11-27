// The City View's window (civ3/include/civ3/ui/aerial_view.h): its life and
// its art's freeing, its opening, its city's site and plan, and its methods.

#include "platform/lifetime.h"
#include "civ3/game/game.h"
#include "civ3/ui/art_assets.h"
#include "civ3/guest/code.h"
#include "civ3/crt/host.h"
#include "civ3/engine/native/drawing.h"
#include "civ3/engine/native/feedback.h"
#include "civ3/engine/native/form.h"
#include "civ3/engine/native/form_fill.h"
#include "civ3/engine/native/sprites.h"
#include "civ3/engine/native/surface.h"
#include "civ3/engine/native/surface_drawing.h"
#include "civ3/engine/native/text_markup.h"
#include "civ3/engine/native/window_create.h"
#include "civ3/engine/native/window_helpers.h"
#include "civ3/engine/native/window_tooltip.h"
#include "civ3/game/audio.h"
#include "civ3/game/biq/building.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/popup.h"
#include "civ3/ui/native/ui_styles.h"
#include "civ3/engine/files.h"
#include "civ3/ui/main_screen.h"
#include "civ3/guest/frame.h"
#include "civ3/ui/native/aerial_view.h"
#include "civ3/game/scenario.h"
#include "civ3/source_literals.h"
#include "civ3/guest/override.h"

namespace {
namespace source_literals {

CIV3_STRING(str_mouseoverbuilding, "mouseoverbuilding");
CIV3_STRING(str_mouseoverwonder, "mouseoverwonder");

} // namespace source_literals
} // namespace

#include "civ3/ui/aerial_view.h"

#include "civ3/crt/runtime.h"
#include "civ3/game/biq/civilization.h"
#include "civ3/game/map.h"
#include "civ3/game/tile.h"
#include "civ3/ui/aerial_view_parts.h"
#include "civ3/ui/civilopedia.h"
#include "civ3/ui/game_popup.h"

namespace civ3::ui {

CIV3_GLOBAL(city_cursor, city_cursor, Sprite);
CIV3_GLOBAL(city_cursor_x, city_cursor_x, int32_t);
CIV3_GLOBAL(city_cursor_y, city_cursor_y, int32_t);

using namespace aerial;

namespace {

// The arrow, the cursor the view goes back to off a building.
constexpr uint32_t arrow_cursor = 0x7f00;
// The keys that close it.
constexpr int32_t key_escape = 0x1b, key_return = 0xd;

bool is_wonder(int32_t b) {
	const uint32_t kind = building(b).characteristics();
	return (kind & biq::Building::wonder) || (kind & biq::Building::small_wonder);
}

// The hit map's pixel under (x, y), a building's index or 255 off them,
// which `hovered` takes (-1 for 255).
uint32_t pixel_under(AerialView self, int32_t x, int32_t y) {
	const uint32_t pixel = civ3::engine::surface_get_pixel(self.hit_map(), u32(x), u32(y));
	self.hovered() = s32(pixel);
	if (pixel == 0xff) self.hovered() = -1;
	return pixel;
}

void arrow_back(AerialView self) {
	if (!self.cursor_set()) return;
	civ3::engine::window_set_cursor(self.form().window(), arrow_cursor);
	self.cursor_set() = 0;
}

// The building's page of the Civilopedia, after its sound (a click's, which
// a right click asks for as the left one does).
void open_page(int32_t b) {
	const uint32_t kind = civ3::biq::building::civilopedia_kind(u32(b));
	const Civilopedia pedia = civ3::the_civilopedia();
	const int32_t link = civilopedia_link(pedia, b, s32(kind));
	civilopedia_show_entry(pedia, link, uint8_t{1});
}

// A tile of the map by its place, as the view reads them: the index's low
// 16 bits.
Tile tile_at(int32_t x, int32_t y) {
	const Map m = the_map();
	const uint32_t index = (u32(m.width() >> 1) * u32(y) + (u32(x) & 0xffff) / 2) & 0xffff;
	return map::tile(m, s32(index));
}

bool on_map(int32_t x, int32_t y) {
	const Map m = the_map();
	return x >= 0 && x < m.width() && y >= 0 && y < m.height();
}

// The background's terrain for the city's tile's base terrain (Tile's).
int32_t terrain_for(Tile t) {
	switch (s32(static_cast<uint32_t>(t.base_terrain()))) {
	case Tile::desert: return AerialView::desert;
	case Tile::plains: return AerialView::plains;
	case Tile::tundra: return AerialView::tundra;
	default: return AerialView::grassland;
	}
}

// A sprite of the heap deleted (its vtable's slot 0), and its slot cleared.
void delete_sprite(Ptr<Sprite> slot) {
	if (!slot) return;
	slot->delete_vector(1);
	slot = nullptr;
}

// A sprite in place destroyed, as the original inlines its destructor.
void destroy_sprite(Sprite sprite) {
	sprite.vtable() = CIV3_VTABLE(sprite_vtable);
	civ3::engine::sprite_release(sprite);
}

// The sprite constructed in place at the walls' fifth place, whose first
// dword is the fifth piece's slot.
Sprite fifth_piece(AerialView self) { return civ3::cast<Sprite>(self.pieces()[4]); }

// Whether the plan's table has a lot of building `b`: of its 13 rows of 17
// lots, or, as the original reads 14 rows of 18 at the table's stride, also
// the next row's first lot after each row and the next plan's first row and
// lot after them.
bool has_lot(int32_t layout, int32_t b, bool overread) {
	const int32_t extra = overread ? 1 : 0;
	for (int32_t row = 0; row < AerialView::rows + extra; ++row)
		for (int32_t column = 0; column < AerialView::columns + extra; ++column)
			if (lot(layout, row, column) == b) return true;
	return false;
}

} // namespace

AerialView aerial_view_construct(AerialView self) {
	civ3::engine::form_construct(self.form());
	button_construct(self.close_button());
	civ3::engine::surface_construct(self.hit_map());
	civ3::engine::sprite_construct(self.background());
	civ3::engine::sprite_construct(fifth_piece(self));
	civ3::engine::sprite_construct(self.spare_sprite());
	crt::eh_vector_constructor_iterator(self.terrain_sprites().ptr(), Sprite::size, 4 * 7, code_of<&engine::sprite_construct>(), code_of<&engine::sprite_destruct>());
	self.form().window().vtable() = CIV3_VTABLE(aerial_view_vtable);
	self.form().surface().vtable() = CIV3_VTABLE(aerial_view_surface_vtable);
	return self;
}

void aerial_view_destruct(AerialView self) {
	self.form().window().vtable() = CIV3_VTABLE(aerial_view_vtable);
	self.form().surface().vtable() = CIV3_VTABLE(aerial_view_surface_vtable);
	aerial_view_free_art(self);
	crt::eh_vector_destructor_iterator(self.terrain_sprites().ptr(), Sprite::size, 4 * 7, code_of<&engine::sprite_destruct>());
	destroy_sprite(self.spare_sprite());
	destroy_sprite(fifth_piece(self));
	destroy_sprite(self.background());
	civ3::engine::surface_destruct(self.hit_map());
	destruct_popup_button<Inline::once>(self.close_button());
	civ3::engine::form_destruct(self.form());
}

void aerial_view_free_art(AerialView self) {
	for (uint32_t k = 0; k < u32(AerialView::art_slots); ++k) {
		self.art_taken()[k] = 0;
		self.art_of()[k] = AerialView::no_art;
		delete_sprite(self.building_sprites()[k]);
		delete_sprite(self.building_shadows()[k]);
	}
	for (uint32_t k = 0; k < 8; ++k) {
		delete_sprite(self.plot_sprites()[k]);
		delete_sprite(self.plot_shadows()[k]);
	}
	for (uint32_t k = 0; k < 6; ++k) {
		delete_sprite(self.low_tower_sprites()[k]);
		delete_sprite(self.low_tower_shadows()[k]);
		if (k < 4) {
			delete_sprite(self.high_tower_sprites()[k]);
			delete_sprite(self.high_tower_shadows()[k]);
		}
	}
	for (uint32_t k = 0; k < 12; ++k) {
		delete_sprite(self.house_sprites()[k]);
		delete_sprite(self.house_shadows()[k]);
	}
	for (uint32_t k = 0; k < 18; ++k) delete_sprite(self.road_sprites()[k]);
	// The fifth piece is the sprite in place, which the destructor releases.
	// (The original then deletes the third and fourth pieces again where
	// they are not null, which this loop has made them.)
	for (uint32_t k = 0; k < 14; ++k)
		if (k != 4) delete_sprite(self.pieces()[k]);
}

void aerial_view_release(AerialView self) {
	civ3::engine::surface_release(self.hit_map());
	self.hovered() = -1;
	for (uint32_t k = 0; k < 18; ++k) delete_sprite(self.road_sprites()[k]);
	for (uint32_t k = 0; k < u32(AerialView::art_slots); ++k) {
		delete_sprite(self.building_sprites()[k]);
		delete_sprite(self.building_shadows()[k]);
	}
	for (uint32_t k = 0; k < 12; ++k) {
		delete_sprite(self.house_sprites()[k]);
		delete_sprite(self.house_shadows()[k]);
	}
	// (As in the art's freeing, the original deletes the third and fourth
	// pieces again, which are null by then.)
	for (uint32_t k = 0; k < 14; ++k) delete_sprite(self.pieces()[k]);
}

void aerial_view_choose_layout(AerialView self) {
	const auto max_size = [&](uint32_t level) {
		return city_level_max_sizes()[u32(level)].get();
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
		for (int32_t b = 0; b < building_count(); ++b)
			if (aerial_view_city_has(self, b) && layout < largest && has_lot(largest, b, false) &&
			    !has_lot(layout, b, true))
				lacks = true;
		if (!lacks) break;
	}
	self.layout() = layout;
}

AerialView aerial_view_delete(AerialView self, int32_t flags) {
	aerial_view_destruct(self);
	if (flags & 1) crt::operator_delete(self.ptr());
	return self;
}

AerialView aerial_view_delete_from_surface(Surface surface, int32_t flags) {
	return aerial_view_delete(Form::from_surface(surface).as<AerialView>(), flags);
}

void aerial_view_open(AerialView self, gaddr<City> city) {
	if (!city || civ3::the_scenario().game_setup().unknown_1a72().get()) return;
	const City target = City(city);
	self.cursor_set() = 0;
	self.era() = player(target.owner()).era();
	self.river_mouth() = 0;
	aerial_view_set_city(self, city);
	aerial_view_load_terrain(self);
	const Surface hit_map = self.hit_map();
	civ3::engine::surface_init(hit_map, 0x400, 0x300, 8, 1, 0, 0);
	const int32_t width = civ3::the_scenario().screen_width().get(),
	              height = civ3::the_scenario().screen_height().get();
	civ3::engine::surface_fill(hit_map, 0, 0, u32(width), u32(height), 0xff);
	self.hovered() = -1;
	self.last_hovered() = -1;
	for (int32_t k = 0; k < AerialView::rows * AerialView::columns; ++k) self.lot_override()[u32(k)] = AerialView::empty;
	for (uint32_t k = 0; k < 0xff; ++k) self.landmark_twice()[k] = -1;
	civ3::engine::window_create(self.form(), u32((width - 0x400) / 2), u32((height - 0x300) / 2), 0x400, 0x300, ::civ3::source_literals::str_none.ptr(), 0x4020, civ3::the_main_screen().as<civ3::Window>(), civ3::Window::none(), engine::WindowFrameMetrics::none());
	self.form().window().open(0);
	civ3::ui::close_popups(0);
	self.form().window().run(0, 0, 0);
}

void aerial_view_set_city(AerialView self, gaddr<City> city) {
	self.city().set(city);
	if (!city) return;
	aerial_view_choose_layout(self);
	const int32_t race = player(self.city()->owner()).race();
	const int32_t culture = civ3::the_scenario().civilizations()[u32(race)].culture_group();
	if (self.culture() != culture) self.culture() = culture;
	aerial_view_read_site(self, city, uint8_t{1});
	aerial_view_load_roads(self);
	aerial_view_load_buildings(self);
	self.unknown_2948() = 0;
}

uint8_t aerial_view_read_site(AerialView self, gaddr<City> city, uint8_t initial) {
	civ3::storage_t<int32_t> dx_storage{};
	const City target = City(city);
	// neighbor_offset's outputs, where the original's frame has them: the
	// first in the city's argument slot.
	civ3::storage_t<int32_t> dy_storage{};
	const gaddr<int32_t> dx = civ3::local_view<int32_t>(dx_storage).ptr(), dy = civ3::local_view<int32_t>(dy_storage).ptr();
	const auto neighbour = [&](int32_t n, int32_t& x, int32_t& y) {
		map::neighbor_offset(n, dx, dy);
		x = target.x() + deref(dx).get();
		y = target.y() + deref(dy).get();
	};
	self.near_river() = 0;
	// The water among the city's tile and the eight around it.
	int32_t water_tiles = 0;
	for (int32_t n = 0; n < 9; ++n) {
		int32_t x, y;
		neighbour(n, x, y);
		if (on_map(x, y) && s32(static_cast<uint32_t>(tile_at(x, y).terrain_type())) >= Tile::coast) ++water_tiles;
	}
	// A river in the city's 21 tiles, one through a flood plain where the
	// city's own tile is desert or flood plain, and the sea within them
	// where none is next to the city.
	bool river = false, flood_plain = false, far_sea = false;
	for (int32_t n = 0; n < 21; ++n) {
		int32_t x, y;
		neighbour(n, x, y);
		if (!on_map(x, y)) continue;
		if (static_cast<uint8_t>(tile_at(x, y).has_river())) {
			river = true;
			self.near_river() = 1;
			if (s32(static_cast<uint32_t>(tile_at(x, y).terrain_type())) == Tile::flood_plain) {
				const int32_t own = s32(static_cast<uint32_t>(tile_at(target.x(), target.y()).terrain_type()));
				if (own == Tile::desert ||
				    s32(static_cast<uint32_t>(tile_at(target.x(), target.y()).terrain_type())) == Tile::flood_plain)
					flood_plain = true;
			}
		}
		if (water_tiles == 0 && s32(static_cast<uint32_t>(tile_at(x, y).terrain_type())) >= Tile::coast) far_sea = true;
	}
	uint8_t changed = 0;
	if (self.terrain() != terrain_for(tile_at(target.x(), target.y()))) {
		const int32_t terrain = terrain_for(tile_at(target.x(), target.y()));
		if (self.terrain() != terrain || !initial) {
			self.terrain() = terrain;
			aerial_view_load_background(self, owner_era(self), uint8_t{!initial});
			aerial_view_load_roads(self);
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
	if (cities::can_trade_via_water(target)) water += AerialView::water_trade;
	self.water() = water;
	return changed;
}

void aerial_view_paint(AerialView self) {
	if (!civ3::engine::window_shown(self.form().window())) return;
	aerial_view_choose_layout(self);
	// Black: the original asks jgl's IsRGB565 (slot 0xb4) first and doesn't
	// use the answer.
	civ3::engine::form_clear(self.form(), 0x80000000);
	aerial_view_load_background(self, owner_era(self), uint8_t{0});
	const Surface surface = self.form().surface();
	civ3::engine::sprite_draw_direct(self.background(), surface, 0, 0, civ3::Palette::none());
	aerial_view_draw_terrain(self, self.terrain(), self.water());
	const Button close = self.close_button();
	const int32_t left = self.close_box()[0], top = self.close_box()[1];
	button_create(close, ::civ3::source_literals::str_none.ptr().as<const char>(), 2, left, top, self.close_box()[2] - left, self.close_box()[3] - top, self.ptr(), 0u);
	for (uint32_t k = 0; k < 3; ++k) close.images()[k] = art_assets::exit_x_sprites()[k];
	close.as<::civ3::Window>().refresh();
	aerial_view_plan_roads(self);
	aerial_view_draw_roads(self);
	aerial_view_draw_water(self);
	aerial_view_draw_city(self);
}

void aerial_view_mouse_move(AerialView self, int32_t x, int32_t y) {
	// The tip's rectangle, where the original's frame has it; the calls go
	// below it.
	civ3::storage_t<UiRect> rect_storage{};
	const UiRect rect = civ3::local_view<UiRect>(rect_storage);
	if (pixel_under(self, x, y) == 0xff) arrow_back(self);
	if (self.hovered() == -1) {
		civ3::engine::tooltip_hide();
		arrow_back(self);
		// The original stops the building's sound here where the sounds are
		// on and the building is one of the scenario's, which -1 never is: it
		// only asks whether they are on.
		if (self.hovered() != self.last_hovered()) civ3::engine::feedback_on();
		self.last_hovered() = -1;
		arrow_back(self);
	}
	const int32_t now = self.hovered();
	if (now == self.last_hovered() || now == -1) return;
	const Surface surface = self.form().surface();
	civ3::engine::surface_set_font(surface, civ3::ui::font_get(0xc, 0), civ3::DrawingFont::none(), civ3::DrawingFont::none(), civ3::DrawingFont::none());
	civ3::engine::tooltip_hide();
	const int32_t width = s32(civ3::engine::surface_text_width(surface, civ3::temp_str().ptr()));
	rect.left() = x;
	rect.top() = y;
	rect.right() = width + x;
	rect.bottom() = y + 0xc;
	civ3::engine::window_invalidate(self.form().window(), rect);
	if (now >= 0 && now < building_count()) {
		civ3::engine::window_show_tip(self.form().window(), building(now).name().ptr(), rect);
		if ((the_game().preferences().get() & 0x80000) && !self.cursor_set()) {
			civ3::engine::window_set_cursor_image(self.form().window(), city_cursor().ptr().as<Sprite>(), city_cursor_x().get(), city_cursor_y().get());
			self.cursor_set() = 1;
		}
		if (civ3::engine::feedback_on()) {
			// (The original asks twice whether the sounds are on.)
			const bool wonder = is_wonder(now);
			if (civ3::engine::feedback_on())
				civ3::engine::feedback_play(wonder ? ::source_literals::str_mouseoverwonder.ptr() : ::source_literals::str_mouseoverbuilding.ptr());
		}
	}
	self.last_hovered() = self.hovered();
}

void aerial_view_left_up(AerialView self, int32_t x, int32_t y) {
	civ3::engine::tooltip_hide();
	const int32_t b = s32(pixel_under(self, x, y));
	if (b == 0xff) return;
	if (b < 0 || b >= building_count()) {
		engine::feedback_stop(::source_literals::str_mouseoverbuilding.ptr());
		return;
	}
	if (civ3::engine::feedback_on())
		engine::feedback_stop(is_wonder(b) ? ::source_literals::str_mouseoverwonder.ptr() : ::source_literals::str_mouseoverbuilding.ptr());
	open_page(b);
}

void aerial_view_right_up(AerialView self, int32_t x, int32_t y) {
	civ3::engine::tooltip_hide();
	const int32_t b = s32(pixel_under(self, x, y));
	if (b == 0xff || b < 0 || b >= building_count()) return;
	// A wonder's sound only where the sounds are on, as the left button's.
	const bool on = civ3::engine::feedback_on() != 0;
	const uint32_t kind = building(b).characteristics();
	const bool wonder = (on && (kind & biq::Building::wonder)) || (kind & biq::Building::small_wonder);
	engine::feedback_stop(wonder ? ::source_literals::str_mouseoverwonder.ptr() : ::source_literals::str_mouseoverbuilding.ptr());
	open_page(b);
}

void aerial_view_command(AerialView self, int32_t id) {
	if (id != 2) return;
	civ3::game::play_sound_effect(7);
	aerial_view_release(self);
	self.form().window().close();
}

uint32_t aerial_view_key(AerialView self, int32_t, int32_t key) {
	if (key != key_escape && key != key_return) {
		self.form().window().refresh();
		return 1;
	}
	for (int32_t k = 0; k < AerialView::rows * AerialView::columns; ++k) self.lot_override()[u32(k)] = AerialView::empty;
	aerial_view_release(self);
	self.form().window().close();
	return 1;
}

} // namespace civ3::ui

// The global view's static constructor, and its destructor registered.
uint32_t civ3::ui::aerial_view_static_init() {
	civ3::ui::aerial_view_construct(civ3::ui::aerial::the_aerial_view());
	return platform::lifetime::on_exit(&civ3::ui::aerial_view_static_destruct);
}
void civ3::ui::aerial_view_static_destruct() {
	civ3::ui::aerial_view_destruct(civ3::ui::aerial::the_aerial_view());
	return;
}
