// The City View's window (civ3/include/civ3/ui/aerial_view.h): its life and
// its art's freeing, its opening, its city's site and plan, and its methods.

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

bool is_wonder(const rc::Cpu& c, int32_t b) {
	const uint32_t kind = building(c, b).characteristics();
	return (kind & biq::Building::wonder) || (kind & biq::Building::small_wonder);
}

// The hit map's pixel under (x, y), a building's index or 255 off them,
// which `hovered` takes (-1 for 255).
uint32_t pixel_under(rc::Cpu& c, AerialView self, int32_t x, int32_t y) {
	const uint32_t pixel = civ3::direct<civ3::engine::surface_get_pixel>(c, self.hit_map(), u32(x), u32(y));
	self.hovered() = s32(pixel);
	if (pixel == 0xff) self.hovered() = -1;
	return pixel;
}

void arrow_back(rc::Cpu& c, AerialView self) {
	if (!self.cursor_set()) return;
	civ3::direct<civ3::engine::window_set_cursor>(c, self.form().window(), arrow_cursor);
	self.cursor_set() = 0;
}

// The building's page of the Civilopedia, after its sound (a click's, which
// a right click asks for as the left one does).
void open_page(rc::Cpu& c, int32_t b) {
	const uint32_t kind = civ3::direct<civ3::biq::building::civilopedia_kind>(c, u32(b));
	const Civilopedia pedia = civ3::the_civilopedia(c);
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
	switch (s32(static_cast<uint32_t>(t.base_terrain(c)))) {
	case Tile::desert: return AerialView::desert;
	case Tile::plains: return AerialView::plains;
	case Tile::tundra: return AerialView::tundra;
	default: return AerialView::grassland;
	}
}

// A sprite of the heap deleted (its vtable's slot 0), and its slot cleared.
void delete_sprite(rc::Cpu& c, Field<uint32_t> slot) {
	if (!slot) return;
	Sprite(c, slot).delete_vector(c, 1);
	slot = 0;
}

// A sprite in place destroyed, as the original inlines its destructor.
void destroy_sprite(rc::Cpu& c, Sprite sprite) {
	sprite.vtable() = CIV3_VTABLE(sprite_vtable);
	civ3::direct<civ3::engine::sprite_release>(c, sprite);
}

// The sprite constructed in place at the walls' fifth place, whose first
// dword is the fifth piece's slot.
Sprite fifth_piece(rc::Cpu& c, AerialView self) { return Sprite(c, self.pieces()[4].addr); }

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
	civ3::direct<civ3::engine::form_construct>(c, self.form());
	direct<button_construct>(c, self.close_button());
	civ3::direct<civ3::engine::surface_construct>(c, self.hit_map());
	civ3::direct<civ3::engine::sprite_construct>(c, self.background());
	civ3::direct<civ3::engine::sprite_construct>(c, fifth_piece(c, self));
	civ3::direct<civ3::engine::sprite_construct>(c, self.spare_sprite());
	direct<crt::eh_vector_constructor_iterator>(c, gaddr<void>(self.terrain_sprites().addr), Sprite::size, 4 * 7,
	                                            code_of<&engine::sprite_construct>().addr, code_of<&engine::sprite_destruct>().addr);
	self.form().window().vtable() = CIV3_VTABLE(aerial_view_vtable).addr;
	self.form().surface().vtable() = CIV3_VTABLE(aerial_view_surface_vtable).addr;
	return self;
}

void aerial_view_destruct(rc::Cpu& c, AerialView self) {
	self.form().window().vtable() = CIV3_VTABLE(aerial_view_vtable).addr;
	self.form().surface().vtable() = CIV3_VTABLE(aerial_view_surface_vtable).addr;
	direct<aerial_view_free_art>(c, self);
	direct<crt::eh_vector_destructor_iterator>(c, gaddr<void>(self.terrain_sprites().addr), Sprite::size, 4 * 7,
	                                           code_of<&engine::sprite_destruct>().addr);
	destroy_sprite(c, self.spare_sprite());
	destroy_sprite(c, fifth_piece(c, self));
	destroy_sprite(c, self.background());
	civ3::direct<civ3::engine::surface_destruct>(c, self.hit_map());
	destruct_popup_button<Inline::once>(c, 0, self.close_button());
	civ3::direct<civ3::engine::form_destruct>(c, self.form());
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
	civ3::direct<civ3::engine::surface_release>(c, self.hit_map());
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
		return city_level_max_sizes(c)[u32(level)].get();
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
	return direct<aerial_view_delete>(c, AerialView(c, Form::from_surface(Surface(c, surface)).addr), flags);
}

void aerial_view_open(rc::Cpu& c, AerialView self, gaddr<City> city) {
	if (!city.addr || civ3::the_scenario(c).game_setup().unknown_1a72().get()) return;
	const City target(c, city.addr);
	self.cursor_set() = 0;
	self.era() = player(c, target.owner()).era();
	self.river_mouth() = 0;
	direct<aerial_view_set_city>(c, self, city);
	direct<aerial_view_load_terrain>(c, self);
	const uint32_t hit_map = self.hit_map().addr;
	civ3::direct<civ3::engine::surface_init>(c, civ3::Surface(c, hit_map), 0x400, 0x300, 8, 1, 0, 0);
	const int32_t width = civ3::the_scenario(c).screen_width().get(),
	              height = civ3::the_scenario(c).screen_height().get();
	civ3::direct<civ3::engine::surface_fill>(c, civ3::Surface(c, hit_map), 0, 0, u32(width), u32(height), 0xff);
	self.hovered() = -1;
	self.last_hovered() = -1;
	for (int32_t k = 0; k < AerialView::rows * AerialView::columns; ++k) self.lot_override()[u32(k)] = AerialView::empty;
	for (uint32_t k = 0; k < 0xff; ++k) self.landmark_twice()[k] = -1;
	civ3::direct<civ3::engine::window_create>(c, self.form(), u32((width - 0x400) / 2), u32((height - 0x300) / 2), 0x400, 0x300, ::civ3::source_literals::str_none.ptr().addr, 0x4020, civ3::Window(c, civ3::the_main_screen(c).addr), civ3::Window(c, 0), engine::WindowFrameMetrics(c, 0));
	self.form().window().open(c, 0);
	civ3::direct<civ3::ui::close_popups>(c, 0);
	self.form().window().run(c, 0, 0, 0);
}

void aerial_view_set_city(rc::Cpu& c, AerialView self, gaddr<City> city) {
	self.city().set(city.addr);
	if (!city.addr) return;
	direct<aerial_view_choose_layout>(c, self);
	const int32_t race = player(c, self.city()->owner()).race();
	const int32_t culture = civ3::the_scenario(c).civilizations()[u32(race)].culture_group();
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
	const gaddr<int32_t> dx = civ3::Frame(c).arg<int32_t>(0).ptr(), dy = civ3::Frame(c).local<int32_t>(0xc).ptr();
	const auto neighbour = [&](int32_t n, int32_t& x, int32_t& y) {
		direct_at<map::neighbor_offset>(c, depth, n, dx, dy);
		x = target.x() + deref(c, dx).get();
		y = target.y() + deref(c, dy).get();
	};
	self.near_river() = 0;
	// The water among the city's tile and the eight around it.
	int32_t water_tiles = 0;
	for (int32_t n = 0; n < 9; ++n) {
		int32_t x, y;
		neighbour(n, x, y);
		if (on_map(c, x, y) && s32(static_cast<uint32_t>(::civ3::Tile(c, tile_at(c, x, y).addr).terrain_type(c))) >= Tile::coast) ++water_tiles;
	}
	// A river in the city's 21 tiles, one through a flood plain where the
	// city's own tile is desert or flood plain, and the sea within them
	// where none is next to the city.
	bool river = false, flood_plain = false, far_sea = false;
	for (int32_t n = 0; n < 21; ++n) {
		int32_t x, y;
		neighbour(n, x, y);
		if (!on_map(c, x, y)) continue;
		if (static_cast<uint8_t>(::civ3::Tile(c, tile_at(c, x, y).addr).has_river(c))) {
			river = true;
			self.near_river() = 1;
			if (s32(static_cast<uint32_t>(::civ3::Tile(c, tile_at(c, x, y).addr).terrain_type(c))) == Tile::flood_plain) {
				const int32_t own = s32(static_cast<uint32_t>(::civ3::Tile(c, tile_at(c, target.x(), target.y()).addr).terrain_type(c)));
				if (own == Tile::desert ||
				    s32(static_cast<uint32_t>(::civ3::Tile(c, tile_at(c, target.x(), target.y()).addr).terrain_type(c))) == Tile::flood_plain)
					flood_plain = true;
			}
		}
		if (water_tiles == 0 && s32(static_cast<uint32_t>(::civ3::Tile(c, tile_at(c, x, y).addr).terrain_type(c))) >= Tile::coast) far_sea = true;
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
	if (!civ3::direct<civ3::engine::window_shown>(c, self.form().window())) return;
	direct<aerial_view_choose_layout>(c, self);
	// Black: the original asks jgl's IsRGB565 (slot 0xb4) first and doesn't
	// use the answer.
	civ3::direct<civ3::engine::form_clear>(c, self.form(), 0x80000000);
	direct<aerial_view_load_background>(c, self, owner_era(c, self), uint8_t{0});
	const uint32_t surface = self.form().surface().addr;
	civ3::direct<civ3::engine::sprite_draw_direct>(c, self.background(), civ3::Surface(c, surface), 0, 0, civ3::Palette(c, 0));
	direct<aerial_view_draw_terrain>(c, self, self.terrain(), self.water());
	const Button close = self.close_button();
	const int32_t left = self.close_box()[0], top = self.close_box()[1];
	direct<button_create>(c, close, gaddr<const char>(::civ3::source_literals::str_none.ptr().addr), 2, left, top, self.close_box()[2] - left,
	                      self.close_box()[3] - top, gaddr<void>(self.addr), 0u);
	for (uint32_t k = 0; k < 3; ++k) close.images()[k] = art_assets::exit_x_sprites(c)[k].addr;
	::civ3::Window(c, close.addr).refresh(c);
	direct<aerial_view_plan_roads>(c, self);
	direct<aerial_view_draw_roads>(c, self);
	direct<aerial_view_draw_water>(c, self);
	direct<aerial_view_draw_city>(c, self);
}

void aerial_view_mouse_move(rc::Cpu& c, AerialView self, int32_t x, int32_t y) {
	// The tip's rectangle, where the original's frame has it; the calls go
	// below it.
	constexpr uint32_t depth = 0x20;
	const UiRect rect = Frame(c).local<UiRect>(0x10);
	if (pixel_under(c, self, x, y) == 0xff) arrow_back(c, self);
	if (self.hovered() == -1) {
		civ3::direct<civ3::engine::tooltip_hide>(c);
		arrow_back(c, self);
		// The original stops the building's sound here where the sounds are
		// on and the building is one of the scenario's, which -1 never is: it
		// only asks whether they are on.
		if (self.hovered() != self.last_hovered()) civ3::direct<civ3::engine::feedback_on>(c);
		self.last_hovered() = -1;
		arrow_back(c, self);
	}
	const int32_t now = self.hovered();
	if (now == self.last_hovered() || now == -1) return;
	const uint32_t surface = self.form().surface().addr;
	civ3::direct_at<civ3::engine::surface_set_font>(c, depth, civ3::Surface(c, surface), civ3::DrawingFont(c, civ3::ui::font_get_at(c, depth, 0xc, 0, 0).addr), civ3::DrawingFont(c, 0), civ3::DrawingFont(c, 0), civ3::DrawingFont(c, 0));
	civ3::direct_at<civ3::engine::tooltip_hide>(c, depth);
	const int32_t width = s32(civ3::direct_at<civ3::engine::surface_text_width>(c, depth, civ3::Surface(c, surface), civ3::temp_str(c).addr));
	rect.left() = x;
	rect.top() = y;
	rect.right() = width + x;
	rect.bottom() = y + 0xc;
	civ3::direct_at<civ3::engine::window_invalidate>(c, depth, self.form().window(), rect);
	if (now >= 0 && now < building_count(c)) {
		civ3::direct_at<civ3::engine::window_show_tip>(c, depth, self.form().window(), building(c, now).name().addr, rect);
		if ((the_game(c).preferences().get() & 0x80000) && !self.cursor_set()) {
			civ3::direct_at<civ3::engine::window_set_cursor_image>(c, depth, self.form().window(), gaddr<Sprite>(city_cursor(c).addr), city_cursor_x(c).get(), city_cursor_y(c).get());
			self.cursor_set() = 1;
		}
		if (civ3::direct_at<civ3::engine::feedback_on>(c, depth)) {
			// (The original asks twice whether the sounds are on.)
			const bool wonder = is_wonder(c, now);
			if (civ3::direct_at<civ3::engine::feedback_on>(c, depth))
				civ3::direct_at<civ3::engine::feedback_play>(c, depth, wonder ? ::source_literals::str_mouseoverwonder.ptr().addr : ::source_literals::str_mouseoverbuilding.ptr().addr);
		}
	}
	self.last_hovered() = self.hovered();
}

void aerial_view_left_up(rc::Cpu& c, AerialView self, int32_t x, int32_t y) {
	civ3::direct<civ3::engine::tooltip_hide>(c);
	const int32_t b = s32(pixel_under(c, self, x, y));
	if (b == 0xff) return;
	if (b < 0 || b >= building_count(c)) {
		direct<engine::feedback_stop>(c, ::source_literals::str_mouseoverbuilding.ptr().addr);
		return;
	}
	if (civ3::direct<civ3::engine::feedback_on>(c))
		direct<engine::feedback_stop>(c, is_wonder(c, b) ? ::source_literals::str_mouseoverwonder.ptr().addr : ::source_literals::str_mouseoverbuilding.ptr().addr);
	open_page(c, b);
}

void aerial_view_right_up(rc::Cpu& c, AerialView self, int32_t x, int32_t y) {
	civ3::direct<civ3::engine::tooltip_hide>(c);
	const int32_t b = s32(pixel_under(c, self, x, y));
	if (b == 0xff || b < 0 || b >= building_count(c)) return;
	// A wonder's sound only where the sounds are on, as the left button's.
	const bool on = civ3::direct<civ3::engine::feedback_on>(c) != 0;
	const uint32_t kind = building(c, b).characteristics();
	const bool wonder = (on && (kind & biq::Building::wonder)) || (kind & biq::Building::small_wonder);
	direct<engine::feedback_stop>(c, wonder ? ::source_literals::str_mouseoverwonder.ptr().addr : ::source_literals::str_mouseoverbuilding.ptr().addr);
	open_page(c, b);
}

void aerial_view_command(rc::Cpu& c, AerialView self, int32_t id) {
	if (id != 2) return;
	civ3::direct<civ3::game::play_sound_effect>(c, 7);
	direct<aerial_view_release>(c, self);
	self.form().window().close(c);
}

uint32_t aerial_view_key(rc::Cpu& c, AerialView self, int32_t, int32_t key) {
	if (key != key_escape && key != key_return) {
		self.form().window().refresh(c);
		return 1;
	}
	for (int32_t k = 0; k < AerialView::rows * AerialView::columns; ++k) self.lot_override()[u32(k)] = AerialView::empty;
	direct<aerial_view_release>(c, self);
	self.form().window().close(c);
	return 1;
}

} // namespace civ3::ui

// The global view's static constructor, and its destructor registered.
uint32_t civ3::ui::aerial_view_static_init(rc::Cpu& c) {
	civ3::direct<civ3::ui::aerial_view_construct>(c, civ3::ui::aerial::the_aerial_view(c));
	return civ3::direct<civ3::crt::atexit>(c, civ3::code_of<&civ3::ui::aerial_view_static_destruct>());
}
CIV3_ADAPTER(aerial_view_static_init, civ3::ui::aerial_view_static_init);

void civ3::ui::aerial_view_static_destruct(rc::Cpu& c) {
	civ3::direct<civ3::ui::aerial_view_destruct>(c, civ3::ui::aerial::the_aerial_view(c));
	return;
}
CIV3_ADAPTER(aerial_view_static_destruct, civ3::ui::aerial_view_static_destruct);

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
