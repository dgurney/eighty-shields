// The City View's window (civ3/include/civ3/ui/aerial_view.h): its life and
// its art's freeing, its opening, its city's site and plan, and its methods.

#include "platform/lifetime.h"
#include "civ3/engine/state.h"
#include "civ3/game/game.h"
#include "civ3/ui/art_assets.h"
#include "civ3/crt/host.h"
#include "civ3/engine/drawing.h"
#include "civ3/engine/startup.h"
#include "civ3/engine/window.h"
#include "civ3/engine/sprites.h"
#include "civ3/engine/text.h"
#include "civ3/game/audio.h"
#include "civ3/game/biq/building.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/popup.h"
#include "civ3/ui/ui_styles.h"
#include "civ3/engine/files.h"
#include "civ3/ui/main_screen.h"
#include "civ3/guest/global.h"
#include "civ3/ui/aerial_view.h"
#include "civ3/game/scenario.h"
#include "civ3/source_literals.h"
#include "civ3/guest/override.h"

namespace {
namespace source_literals {

CIV3_STRING(str_mouseoverbuilding, "mouseoverbuilding");
CIV3_STRING(str_mouseoverwonder, "mouseoverwonder");

} // namespace source_literals
} // namespace

#include "civ3/crt/runtime.h"
#include "civ3/game/biq/civilization.h"
#include "civ3/game/map.h"
#include "civ3/game/tile.h"
#include "civ3/ui/aerial_view_parts.h"
#include "civ3/ui/civilopedia.h"
#include "civ3/ui/game_popup.h"
#include "civ3/game/state.h"
#include "civ3/ui/state.h"

namespace civ3::ui {

using namespace aerial;

namespace {

// The arrow, the cursor the view goes back to off a building.
constexpr uint32_t arrow_cursor = 0x7f00;
// The keys that close it.
constexpr int32_t key_escape = 0x1b, key_return = 0xd;

bool is_wonder(int32_t b) {
	const uint32_t kind = civ3::scenario::building(b)->characteristics;
	return (kind & biq::Building::wonder) || (kind & biq::Building::small_wonder);
}

// The hit map's pixel under (x, y), a building's index or 255 off them,
// which `hovered` takes (-1 for 255).
uint32_t pixel_under(AerialView* self, int32_t x, int32_t y) {
	const uint32_t pixel = civ3::engine::surface_get_pixel(&self->hit_map, static_cast<uint32_t>(x), static_cast<uint32_t>(y));
	self->hovered = static_cast<int32_t>(pixel);
	if (pixel == 0xff) self->hovered = -1;
	return pixel;
}

void arrow_back(AerialView* self) {
	if (!self->cursor_set) return;
	civ3::engine::window_set_cursor(self, arrow_cursor);
	self->cursor_set = 0;
}

// The building's page of the Civilopedia, after its sound (a click's, which
// a right click asks for as the left one does).
void open_page(int32_t b) {
	const uint32_t kind = civ3::biq::building::civilopedia_kind(static_cast<uint32_t>(b));
	Civilopedia* pedia = &the_civilopedia();
	const int32_t link = pedia->linked_entry(b, static_cast<int32_t>(kind));
	pedia->show_entry(link, uint8_t{1});
}

// A tile of the map by its place, as the view reads them: the index's low
// 16 bits.

// The background's terrain for the city's tile's base terrain (Tile's).
int32_t terrain_for(Tile* t) {
	switch (static_cast<int32_t>(static_cast<uint32_t>(t->base_terrain()))) {
	case Tile::desert: return AerialView::desert;
	case Tile::plains: return AerialView::plains;
	case Tile::tundra: return AerialView::tundra;
	default: return AerialView::grassland;
	}
}

// A sprite of the heap deleted (its vtable's slot 0), and its slot cleared.
void delete_sprite(Sprite*& slot) {
	if (!slot) return;
	slot->delete_with(1);
	slot = nullptr;
}

// A sprite in place destroyed, as the original inlines its destructor.
void destroy_sprite(Sprite* sprite) {
	civ3::engine::sprite_release(sprite);
}

// The sprite constructed in place at the walls' fifth place, whose first
// dword is the fifth piece's slot.
Sprite* fifth_piece(AerialView* self) { return reinterpret_cast<Sprite*>(&self->pieces[4]); }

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

AerialView* aerial_view_construct(AerialView* self) {
	civ3::engine::form_construct(self);
	button_construct(&self->close_button);
	civ3::engine::surface_construct(&self->hit_map);
	civ3::engine::sprite_construct(&self->background);
	civ3::engine::sprite_construct(fifth_piece(self));
	civ3::engine::sprite_construct(&self->spare_sprite);
	crt::eh_vector_constructor_iterator(&self->terrain_sprites, Sprite::size, 4 * 7, &engine::sprite_construct, &engine::sprite_destruct);
	new (self) civ3::AerialView;
	return self;
}

} // namespace civ3::ui

void civ3::AerialView::destruct() {
	AerialView* self = this;
	new (self) civ3::AerialView;
	free_art();
	crt::eh_vector_destructor_iterator(&self->terrain_sprites, Sprite::size, 4 * 7, &engine::sprite_destruct);
	ui::destroy_sprite(&self->spare_sprite);
	ui::destroy_sprite(ui::fifth_piece(self));
	ui::destroy_sprite(&self->background);
	civ3::engine::surface_destruct(&self->hit_map);
	ui::button_destruct(&self->close_button);
	civ3::engine::form_destruct(self);
}

void civ3::AerialView::free_art() {
	AerialView* self = this;
	for (uint32_t k = 0; k < static_cast<uint32_t>(AerialView::art_slots); ++k) {
		self->art_taken[k] = 0;
		self->art_of[k] = AerialView::no_art;
		ui::delete_sprite(self->building_sprites[k]);
		ui::delete_sprite(self->building_shadows[k]);
	}
	for (uint32_t k = 0; k < 8; ++k) {
		ui::delete_sprite(self->plot_sprites[k]);
		ui::delete_sprite(self->plot_shadows[k]);
	}
	for (uint32_t k = 0; k < 6; ++k) {
		ui::delete_sprite(self->low_tower_sprites[k]);
		ui::delete_sprite(self->low_tower_shadows[k]);
		if (k < 4) {
			ui::delete_sprite(self->high_tower_sprites[k]);
			ui::delete_sprite(self->high_tower_shadows[k]);
		}
	}
	for (uint32_t k = 0; k < 12; ++k) {
		ui::delete_sprite(self->house_sprites[k]);
		ui::delete_sprite(self->house_shadows[k]);
	}
	for (uint32_t k = 0; k < 18; ++k) ui::delete_sprite(self->road_sprites[k]);
	// The fifth piece is the sprite in place, which the destructor releases.
	// (The original then deletes the third and fourth pieces again where
	// they are not null, which this loop has made them.)
	for (uint32_t k = 0; k < 14; ++k)
		if (k != 4) ui::delete_sprite(self->pieces[k]);
}

void civ3::AerialView::release_art() {
	AerialView* self = this;
	civ3::engine::surface_release(&self->hit_map);
	self->hovered = -1;
	for (uint32_t k = 0; k < 18; ++k) ui::delete_sprite(self->road_sprites[k]);
	for (uint32_t k = 0; k < static_cast<uint32_t>(AerialView::art_slots); ++k) {
		ui::delete_sprite(self->building_sprites[k]);
		ui::delete_sprite(self->building_shadows[k]);
	}
	for (uint32_t k = 0; k < 12; ++k) {
		ui::delete_sprite(self->house_sprites[k]);
		ui::delete_sprite(self->house_shadows[k]);
	}
	// (As in the art's freeing, the original deletes the third and fourth
	// pieces again, which are null by then.)
	for (uint32_t k = 0; k < 14; ++k) ui::delete_sprite(self->pieces[k]);
}

void civ3::AerialView::choose_layout() {
	AerialView* self = this;
	const auto max_size = [&](uint32_t level) {
		return city_level_max_sizes()[static_cast<int32_t>(level)];
	};
	const int32_t size = self->city->population.size;
	int32_t layout = size > max_size(1) ? 2 : size > max_size(0) ? 1 : 0;
	// A plan lacks a building the city has where the largest plan has a lot
	// for it and the plan none. The original asks it of the largest too
	// (whether the city has each building, whose calls the tester logs),
	// which it takes either way.
	constexpr int32_t largest = 2;
	for (;; ++layout) {
		bool lacks = false;
		for (int32_t b = 0; b < civ3::the_scenario().building_count; ++b)
			if (city_has(b) && layout < largest && ui::has_lot(largest, b, false) &&
			    !ui::has_lot(layout, b, true))
				lacks = true;
		if (!lacks) break;
	}
	self->layout = layout;
}

void civ3::AerialView::delete_instance(uint32_t a0) {
	AerialView* self = this;
	int32_t flags = static_cast<int32_t>(a0);
	destruct();
	if (flags & 1) crt::operator_delete(self);
}

void civ3::AerialView::delete_owned(uint32_t a0) {
	Surface* surface = static_cast<civ3::Surface*>(this);
	int32_t flags = static_cast<int32_t>(a0);
	static_cast<AerialView*>(Form::from_surface(surface))->AerialView::delete_instance(flags);
}

void civ3::AerialView::open_on(City* city) {
	AerialView* self = this;
	if (!city || civ3::the_scenario().game_setup.unknown_1a72) return;
	City* target = static_cast<City*>(city);
	self->cursor_set = 0;
	self->era = player(target->owner)->era;
	self->river_mouth = 0;
	set_city(city);
	load_terrain();
	Surface* hit_map = &self->hit_map;
	civ3::engine::surface_init(hit_map, 0x400, 0x300, 8, 1, 0, 0);
	const int32_t width = civ3::the_scenario().screen_width,
	              height = civ3::the_scenario().screen_height;
	civ3::engine::surface_fill(hit_map, 0, 0, static_cast<uint32_t>(width), static_cast<uint32_t>(height), 0xff);
	self->hovered = -1;
	self->last_hovered = -1;
	for (int32_t k = 0; k < AerialView::rows * AerialView::columns; ++k) self->lot_override[k] = AerialView::empty;
	for (uint32_t k = 0; k < 0xff; ++k) self->landmark_twice[k] = -1;
	civ3::engine::window_create(self, static_cast<uint32_t>((width - 0x400) / 2), static_cast<uint32_t>((height - 0x300) / 2), 0x400, 0x300, ::civ3::source_literals::str_none.ptr(), 0x4020, static_cast<civ3::Window*>(&civ3::the_main_screen()), nullptr, nullptr);
	self->open(0);
	civ3::ui::close_popups(0);
	self->run(0, 0, 0);
}

void civ3::AerialView::set_city(City* city) {
	AerialView* self = this;
	self->city = city;
	if (!city) return;
	choose_layout();
	const int32_t race = player(self->city->owner)->race;
	const int32_t culture = civ3::the_scenario().civilizations[race].culture_group;
	if (self->culture != culture) self->culture = culture;
	read_site(city, uint8_t{1});
	load_roads();
	load_buildings();
	self->unknown_2948 = 0;
}

uint8_t civ3::AerialView::read_site(City* city, uint8_t initial) {
	AerialView* self = this;
	int32_t dx_storage{};
	City* target = static_cast<City*>(city);
	// neighbor_offset's outputs, where the original's frame has them: the
	// first in the city's argument slot.
	int32_t dy_storage{};
	int32_t* const dx = &dx_storage, *dy = &dy_storage;
	const auto neighbour = [&](int32_t n, int32_t& x, int32_t& y) {
		map::neighbor_offset(n, dx, dy);
		x = target->x + (*dx);
		y = target->y + (*dy);
	};
	self->near_river = 0;
	// The water among the city's tile and the eight around it.
	int32_t water_tiles = 0;
	for (int32_t n = 0; n < 9; ++n) {
		int32_t x, y;
		neighbour(n, x, y);
		if (civ3::the_map().in_bounds(x, y) && static_cast<int32_t>(static_cast<uint32_t>(civ3::map::tile_at(x, y)->terrain_type())) >= Tile::coast) ++water_tiles;
	}
	// A river in the city's 21 tiles, one through a flood plain where the
	// city's own tile is desert or flood plain, and the sea within them
	// where none is next to the city.
	bool river = false, flood_plain = false, far_sea = false;
	for (int32_t n = 0; n < 21; ++n) {
		int32_t x, y;
		neighbour(n, x, y);
		if (!civ3::the_map().in_bounds(x, y)) continue;
		if (static_cast<uint8_t>(civ3::map::tile_at(x, y)->has_river())) {
			river = true;
			self->near_river = 1;
			if (static_cast<int32_t>(static_cast<uint32_t>(civ3::map::tile_at(x, y)->terrain_type())) == Tile::flood_plain) {
				const int32_t own = static_cast<int32_t>(static_cast<uint32_t>(civ3::map::tile_at(target->x, target->y)->terrain_type()));
				if (own == Tile::desert ||
				    static_cast<int32_t>(static_cast<uint32_t>(civ3::map::tile_at(target->x, target->y)->terrain_type())) == Tile::flood_plain)
					flood_plain = true;
			}
		}
		if (water_tiles == 0 && static_cast<int32_t>(static_cast<uint32_t>(civ3::map::tile_at(x, y)->terrain_type())) >= Tile::coast) far_sea = true;
	}
	uint8_t changed = 0;
	if (self->terrain != ui::terrain_for(civ3::map::tile_at(target->x, target->y))) {
		const int32_t terrain = ui::terrain_for(civ3::map::tile_at(target->x, target->y));
		if (self->terrain != terrain || !initial) {
			self->terrain = terrain;
			load_background(ui::aerial::owner_era(self), uint8_t{!initial});
			load_roads();
		}
		changed = 1;
	}
	int32_t water;
	if (river && flood_plain) {
		water = AerialView::flood_plain;
		if (water_tiles >= 1) self->river_mouth = 1;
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
	if (target->can_trade_via_water()) water += AerialView::water_trade;
	self->water = water;
	return changed;
}

void civ3::AerialView::paint() {
	AerialView* self = this;
	if (!civ3::engine::window_shown(self)) return;
	choose_layout();
	// Black: the original asks jgl's IsRGB565 (slot 0xb4) first and doesn't
	// use the answer.
	civ3::engine::form_clear(self, 0x80000000);
	load_background(ui::aerial::owner_era(self), uint8_t{0});
	Surface* surface = self;
	civ3::engine::sprite_draw_direct(&self->background, surface, 0, 0, nullptr);
	draw_terrain(self->terrain, self->water);
	Button* close = &self->close_button;
	const int32_t left = self->close_box[0], top = self->close_box[1];
	close->create_button(::civ3::source_literals::str_none.ptr(), 2, left, top, self->close_box[2] - left, self->close_box[3] - top, self, 0u);
	for (uint32_t k = 0; k < 3; ++k) close->images[k] = &art_assets::exit_x_sprites()[k];
	static_cast<::civ3::Window*>(close)->refresh();
	plan_roads();
	draw_roads();
	draw_water();
	draw_city();
}

void civ3::AerialView::mouse_move(uint32_t a0, uint32_t a1) {
	AerialView* self = this;
	int32_t x = static_cast<int32_t>(a0);
	int32_t y = static_cast<int32_t>(a1);
	// The tip's rectangle, where the original's frame has it; the calls go
	// below it.
	UiRect rect_storage{};
	UiRect* rect = &rect_storage;
	if (ui::pixel_under(self, x, y) == 0xff) ui::arrow_back(self);
	if (self->hovered == -1) {
		civ3::engine::tooltip_hide();
		ui::arrow_back(self);
		// The original stops the building's sound here where the sounds are
		// on and the building is one of the scenario's, which -1 never is: it
		// only asks whether they are on.
		if (self->hovered != self->last_hovered) civ3::engine::feedback_on();
		self->last_hovered = -1;
		ui::arrow_back(self);
	}
	const int32_t now = self->hovered;
	if (now == self->last_hovered || now == -1) return;
	Surface* surface = self;
	civ3::engine::surface_set_font(surface, civ3::ui::font_get(0xc, 0), nullptr, nullptr, nullptr);
	civ3::engine::tooltip_hide();
	const int32_t width = static_cast<int32_t>(civ3::engine::surface_text_width(surface, civ3::temp_str().ptr()));
	rect->left = x;
	rect->top = y;
	rect->right = width + x;
	rect->bottom = y + 0xc;
	civ3::engine::window_invalidate(self, rect);
	if (now >= 0 && now < civ3::the_scenario().building_count) {
		civ3::engine::window_show_tip(self, civ3::scenario::building(now)->name.ptr(), rect);
		if ((the_game().preferences & 0x80000) && !self->cursor_set) {
			civ3::engine::window_set_cursor_image(self, &the_city_cursor(), city_cursor_x(), city_cursor_y());
			self->cursor_set = 1;
		}
		if (civ3::engine::feedback_on()) {
			// (The original asks twice whether the sounds are on.)
			const bool wonder = ui::is_wonder(now);
			if (civ3::engine::feedback_on())
				civ3::engine::feedback_play(wonder ? ::source_literals::str_mouseoverwonder.ptr() : ::source_literals::str_mouseoverbuilding.ptr());
		}
	}
	self->last_hovered = self->hovered;
}

void civ3::AerialView::left_up(int32_t x, int32_t y) {
	AerialView* self = this;
	civ3::engine::tooltip_hide();
	const int32_t b = static_cast<int32_t>(ui::pixel_under(self, x, y));
	if (b == 0xff) return;
	if (b < 0 || b >= civ3::the_scenario().building_count) {
		engine::feedback_stop(::source_literals::str_mouseoverbuilding.ptr());
		return;
	}
	if (civ3::engine::feedback_on())
		engine::feedback_stop(ui::is_wonder(b) ? ::source_literals::str_mouseoverwonder.ptr() : ::source_literals::str_mouseoverbuilding.ptr());
	ui::open_page(b);
}

void civ3::AerialView::right_up(uint32_t a0, uint32_t a1) {
	AerialView* self = this;
	int32_t x = static_cast<int32_t>(a0);
	int32_t y = static_cast<int32_t>(a1);
	civ3::engine::tooltip_hide();
	const int32_t b = static_cast<int32_t>(ui::pixel_under(self, x, y));
	if (b == 0xff || b < 0 || b >= civ3::the_scenario().building_count) return;
	// A wonder's sound only where the sounds are on, as the left button's.
	const bool on = civ3::engine::feedback_on() != 0;
	const uint32_t kind = civ3::scenario::building(b)->characteristics;
	const bool wonder = (on && (kind & biq::Building::wonder)) || (kind & biq::Building::small_wonder);
	engine::feedback_stop(wonder ? ::source_literals::str_mouseoverwonder.ptr() : ::source_literals::str_mouseoverbuilding.ptr());
	ui::open_page(b);
}

void civ3::AerialView::command(int32_t id) {
	AerialView* self = this;
	if (id != 2) return;
	civ3::game::play_sound_effect(7);
	release_art();
	self->close();
}

uint32_t civ3::AerialView::key_down(uint32_t, int32_t key) {
	AerialView* self = this;
	if (key != ui::key_escape && key != ui::key_return) {
		self->refresh();
		return 1;
	}
	for (int32_t k = 0; k < AerialView::rows * AerialView::columns; ++k) self->lot_override[k] = AerialView::empty;
	release_art();
	self->close();
	return 1;
}

// The global view's static constructor, and its destructor registered.
uint32_t civ3::ui::aerial_view_static_init() {
	civ3::ui::aerial_view_construct(&civ3::the_aerial_view());
	return platform::lifetime::on_exit(&civ3::ui::aerial_view_static_destruct);
}
void civ3::ui::aerial_view_static_destruct() {
	civ3::the_aerial_view().destruct();
	return;
}
