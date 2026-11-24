// The map views' drawing (civ3/include/civ3/ui/map_view.h): the terrain
// shaded, the territory over it and the tiles' pixels copied to the screen's.

#include "civ3/game/biq/unit_type.h"
#include "civ3/net/multiplayer.h"
#include "civ3/game/game.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/crt/runtime.h"
#include "civ3/engine/pcx.h"
#include "civ3/game/tile.h"
#include "civ3/guest/override.h"
#include "civ3/ui/main_screen.h"
#include "civ3/ui/map_view.h"

#include "civ3/engine/native/drawing.h"
#include "civ3/engine/native/drawing_helpers.h"
#include "civ3/engine/native/surface.h"
#include "civ3/engine/native/surface_drawing.h"
#include "civ3/game/audio.h"
#include "civ3/game/int_vector.h"
#include "civ3/guest/bytes.h"
#include "civ3/guest/frame.h"
#include "civ3/ui/native/advisors_form.h"

namespace civ3::ui {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

// The colours are RGB555's: the originals ask jgl's IsRGB565 (slot 0xb4) for
// each, even for black, which answers 0 (jgl/include/jgl/surface.h,
// SurfaceFormat).

// A surface's jgl surface (Surface's 4).
uint32_t jgl_of(rc::Cpu& c, uint32_t surface) { return Surface(c, surface).jgl_surface(); }

// A tile's index on the map, as the original inlines it.
uint32_t index_of(Map map, int32_t x, int32_t y) {
	return (u32(map.width() >> 1) * u32(y) + ((u32(x) & 0xffff) >> 1)) & 0xffff;
}

// The record of the view's tile (x, y).
MapViewTile record(rc::Cpu& c, MapView self, int32_t x, int32_t y) {
	return self.tiles()[u32(the_map(c).width()) * u32(y) + u32(x)];
}

// The tile's pixels copied from one jgl surface to another, each asked of
// the jgl surfaces `from` and `to` give anew, none's pixel at address 0.
template <typename From, typename To>
void copy_pixels(rc::Cpu& c, uint32_t depth, MapViewTile t, const From& from, const To& to) {
	for (uint32_t at = t.first().get(); at != t.last().get(); at += 4) {
		const Point16 point(c, deref(c, gaddr<uint32_t>(at)));
		const uint32_t x = point.x(), y = point.y();
		const uint32_t src = from() ? JglSurface(c, from()).pixel16_at(c, depth, x, y) : 0;
		const uint32_t dst = to() ? JglSurface(c, to()).pixel16_at(c, depth, x, y) : 0;
		deref(c, gaddr<uint16_t>(dst)) = deref(c, gaddr<uint16_t>(src)).get();
	}
}

// Whether the screen's player has explored the tile (x, y).
bool explored(rc::Cpu& c, uint32_t depth, int32_t x, int32_t y) {
	const int32_t viewer = civ3::the_main_screen(c).screen_player().get();
	const Tile t = direct_at<map::tile>(c, depth, the_map(c), static_cast<int32_t>(index_of(the_map(c), x, y)));
	return (t.explored() & (1u << (civ3::player(c, u32(viewer)).id() & 31))) != 0;
}

// The tile's pixels copied from the shown surface to the drawn one, the
// record no longer dirty, and a city on it drawn over them.
void present(rc::Cpu& c, uint32_t depth, MapView self, MapViewTile t) {
	copy_pixels(c, depth, t, [&] { return jgl_of(c, self.shown()); }, [&] { return jgl_of(c, self.drawn().addr); });
	t.dirty() = 0;
	if (direct_at<map::city_at>(c, depth, int32_t{t.x()}, int32_t{t.y()}).addr)
		(civ3::direct_at<civ3::ui::map_view_draw_city>(c, depth, civ3::MapView(c, self.addr),
			civ3::MapViewTile(c, t.addr)), civ3::previous_result(c));
}

} // namespace

// (0x00578780) Its terrain drawn (minimap_draw) and copied to the shaded
// surface, each of whose pixels goes halfway to a grey (0x1ce7) by its red,
// green and blue apart; that copied to the territory's surface; the drawn
// surface cleared, each of the view's pixels listed first among its tile's
// (map_minimap_tile), the tile dirty; the territory drawn over, and the
// tiles drawn.
void map_view_update(rc::Cpu& c, MapView self) {
	// Its locals that the original passes on: the pixel's tile and point.
	constexpr uint32_t depth = 0x2c;
	const Frame frame(c);
	const auto tx = frame.local<int32_t>(0x10), ty = frame.local<int32_t>(0x14);
	auto point = frame.local<uint32_t>(0x4);
	const uint32_t shaded = self.shaded().addr, territory = self.territory().addr;
	direct_at<minimap_draw>(c, depth, self.terrain(), self.width(), self.height());
	const auto bounds = [&](uint32_t surface) {
		const uint32_t jgl = jgl_of(c, surface);
		return jgl ? JglSurface(c, jgl).bounds_at(c, depth).addr : 0;
	};
	direct_at<engine::surface_copy_same_rect>(c, depth, self.terrain(), self.shaded(), Clip(c, bounds(shaded)));
	const uint32_t grey = 0x80001ce7u;
	const auto surface_width = [&] {
		const JglSurface jgl(c, jgl_of(c, shaded));
		return jgl ? static_cast<int32_t>(jgl.width_at(c, depth)) : 0;
	};
	const auto surface_height = [&] {
		const JglSurface jgl(c, jgl_of(c, shaded));
		return jgl ? static_cast<int32_t>(jgl.height_at(c, depth)) : 0;
	};
	const int32_t w = surface_width();
	const int32_t count = surface_height() * w;
	const uint32_t pixels = direct_at<engine::surface_bits16>(c, depth, self.shaded());
	const uint32_t grey_blue = (grey << 3) & 0xff;
	for (int32_t i = 0; i < count; ++i) {
		const uint32_t at = pixels + 2 * u32(i);
		const auto pixel = [&] { return uint32_t{deref(c, gaddr<uint16_t>(at))}; };
		// The colour's parts as the original pushes them: the blue first,
		// below the green's and the red's asking.
		const uint32_t blue = ((((pixel() & 0xff) << 3) & 0xff) + grey_blue) >> 1;
		const uint32_t g1 = direct_at<engine::color_green_byte>(c, depth + 4, static_cast<int32_t>(pixel())) & 0xff;
		const uint32_t green = (g1 + (direct_at<engine::color_green_byte>(c, depth + 8, static_cast<int32_t>(grey)) & 0xff)) >> 1;
		const uint32_t r1 = direct_at<engine::color_red_byte>(c, depth + 8, static_cast<int32_t>(pixel())) & 0xff;
		const uint32_t red = (r1 + (direct_at<engine::color_red_byte>(c, depth + 0xc, static_cast<int32_t>(grey)) & 0xff)) >> 1;
		deref(c, gaddr<uint16_t>(at)) = static_cast<uint16_t>(direct_at<engine::color_from_rgb>(c, depth, red, green, blue));
	}
	direct_at<engine::surface_copy_same_rect>(c, depth, self.shaded(), self.territory(), Clip(c, bounds(territory)));
	direct_at<engine::surface_clear>(c, depth, self.drawn(), 0x80000000);
	for (int32_t y = 0; y < self.height(); ++y)
		for (int32_t x = 0; x < self.width(); ++x) {
			civ3::direct_at<civ3::map::minimap_tile>(c, depth, x, y, tx.ptr(), ty.ptr(), self.width(), self.height(), 0,
				0);
			point = self.points()[u32(self.width()) * u32(y) + u32(x)].addr;
			const auto t = [&] {
				return record(c, self, tx, ty);
			};
			const MapViewTile tile = t();
			direct_at<int_vector::insert>(c, depth, biq::IntVector(c, tile.allocator().addr), tile.first().get(), 1, point.ptr().addr);
			t().dirty() = 1;
		}
	civ3::direct_at<civ3::ui::map_view_draw_territory>(c, depth, civ3::MapView(c, self.addr));
	civ3::direct_at<civ3::ui::map_view_redraw_tiles>(c, depth, civ3::MapView(c, self.addr), 0);
}

// (0x00578a00) Of each tile the screen's player has explored, all or the
// dirty ones: its pixels presented (present); after one of all, a dirty
// record (which a city's drawing may set) is cleared.
void map_view_redraw_tiles(rc::Cpu& c, MapView self, uint8_t all) {
	constexpr uint32_t depth = 0x1c;
	if (!self.tiles().get()) return;
	const Map map = the_map(c);
	for (int32_t y = 0; y < map.height(); ++y)
		for (int32_t x = 0; x < map.width(); ++x) {
			if ((x + y) & 1) continue;
			if (!explored(c, depth, x, y)) continue;
			const MapViewTile t = record(c, self, x, y);
			if (all) {
				present(c, depth, self, t);
				if (t.dirty()) t.dirty() = 0;
			} else if (t.dirty()) {
				present(c, depth, self, t);
			}
		}
}

// (0x00578e90) Of the tiles within 2 * `level` rows and columns of (x, y)
// (wrapped across where the map wraps, none past its bottom row): the
// territory's surface given the owner's colour where a player owns it, else
// the shaded terrain's pixels; and where the territory's surface is shown,
// a tile not dirty presented.
void map_view_refresh(rc::Cpu& c, MapView self, int32_t x, int32_t y, int32_t level) {
	constexpr uint32_t depth = 0x24;
	const Map map = the_map(c);
	const int32_t reach = level + level;
	for (int32_t row = y - reach; row <= y + reach; ++row)
		for (int32_t col = x - reach; col <= x + reach; ++col) {
			if ((row + col) & 1) continue;
			if (row < 0) continue;
			if (row >= map.height()) break;
			const int32_t w = map.width();
			int32_t tx = col;
			if (map.wrap_flags() & Map::wraps_x) tx = col < 0 ? w + col : col >= w ? col - w : col;
			if (tx < 0 || tx >= w) continue;
			const Tile tile = direct_at<map::tile>(c, depth, map, static_cast<int32_t>(index_of(map, tx, row)));
			const uint8_t owner = static_cast<uint8_t>(::civ3::Tile(c, tile.addr).get_territory(c));
			const MapViewTile t = record(c, self, tx, row);
			if (owner > 0 && owner < 0x20) {
				const uint32_t colour = civ3::direct_at<civ3::players::civ_color>(c, depth,
					civ3::Player(c, civ3::player(c, owner).addr));
				direct_at<map_view_tint_land>(c, depth, self, self.territory(), t, static_cast<int32_t>(colour));
			} else {
				copy_pixels(c, depth, t, [&] { return jgl_of(c, self.shaded().addr); }, [&] { return jgl_of(c, self.territory().addr); });
			}
			if (!t.dirty() && self.shown() == self.territory().addr) present(c, depth, self, t);
		}
}

// (0x0057af90) The tile at the view's pixel (x, y), written over the
// arguments as the original has it: where there is one, the click's sound
// and the main screen centred on it.
void map_view_click(rc::Cpu& c, MapView self, int32_t, int32_t) {
	constexpr uint32_t depth = 0;
	const Frame frame(c);
	const auto x = frame.arg<int32_t>(0), y = frame.arg<int32_t>(1);
	if (static_cast<uint32_t>(civ3::direct_at<civ3::map::minimap_tile>(c, depth, x,
		y, x.ptr(), y.ptr(), self.width(), self.height(), 0, 0)))
		return;
	direct_at<game::play_sound_effect>(c, depth, 2);
	direct_at<main_screen_center_on>(c, depth, the_main_screen(c), x,
	                                 y, 0, 0, uint8_t{0});
}

// (0x005780e0) Laid out at (width, height), or, where either is negative,
// at the navigator's box's size: the main interface's navigator rectangle
// its second box less 0x1a across and 0xc down (rect_deflate), the bottom
// one lower for the height. The size cut to the map's shape (its height
// over the aspect, a whole width over height, where that is 2 or more; its
// width over the height over width where that is 0) and made even; its
// place the navigator's box, which it sets less 0x1a, 0xc, 0x1a and 0xb,
// moved by half what the shape leaves. Its target the interface's surface,
// the territory shown; its points made anew and set; its tile records
// destroyed and made anew (new[]'s), each its tile's place and dirty; its
// pixels a tile; its surfaces made (map_view_make_surfaces), and with
// `draw` its territory and tiles drawn.
void map_view_lay_out(rc::Cpu& c, MapView self, int32_t width, int32_t height, uint8_t draw) {
	constexpr uint32_t depth = 0x1c;
	const MainGui gui(c, civ3::the_main_gui(c).addr);
	const civ3::Array<civ3::Field<int32_t>, 4> box = gui.boxes()[0];
	civ3::Array<civ3::Field<int32_t>, 4> nav = gui.navigator_rect();
	const auto from_box = [&] {
		for (uint32_t k = 0; k < 4; ++k) nav[k] = int32_t{box[k]};
		direct_at<rect_deflate>(c, depth, UiRect(c, nav.addr), 0x1a, 0xc);
	};
	self.laid_out() = 1;
	if (width < 0 || height < 0) {
		from_box();
		self.width() = nav[2] - nav[0];
		self.box_width() = self.width();
		from_box();
		nav[3] = nav[3] + 1;
		self.height() = nav[3] - nav[1];
		self.box_height() = self.height();
	} else {
		self.width() = width;
		self.box_width() = width;
		self.height() = height;
		self.box_height() = height;
	}
	const auto map = [&] { return the_map(c); };
	const int32_t aspect = map().width() / map().height();
	self.aspect() = aspect;
	if (aspect > 1) self.height() = self.height() / aspect;
	else if (aspect < 1) self.width() = self.width() / (map().height() / map().width());
	if (self.width() & 1) self.width() = self.width() + 1;
	int32_t dx = 0, dy = 0;
	if (aspect > 1) dy = (self.box_height() - self.height()) / 2;
	else if (aspect < 1) dx = (self.box_width() - self.width()) / 2;
	nav[0] = int32_t{box[0]} + 0x1a;
	nav[1] = int32_t{box[1]} + 0xc;
	nav[2] = int32_t{box[2]} - 0x1a;
	nav[3] = int32_t{box[3]} - 0xb;
	self.place()[0] = nav[0] + dx;
	self.place()[1] = nav[1] + dy;
	self.place()[2] = int32_t{nav[2]};
	self.place()[3] = int32_t{nav[3]};
	self.target() = civ3::the_main_gui(c).form().surface().addr;
	self.shown() = self.territory().addr;
	if (const uint32_t points = self.points().get()) {
		direct_at<crt::operator_delete>(c, depth, gaddr<void>(points));
		self.points().set(0);
	}
	self.points().set(direct_at<crt::operator_new>(c, depth, u32(self.height() * self.width()) * sizeof(Point16Layout)).addr);
	for (int32_t y = 0; y < self.height(); ++y)
		for (int32_t x = 0; x < self.width(); ++x) {
			const Point16 point = self.points()[u32(self.width() * y + x)];
			point.x() = static_cast<uint16_t>(x);
			point.y() = static_cast<uint16_t>(y);
		}
	if (const uint32_t records = self.tiles().get()) {
		direct_at<crt::eh_vector_destructor_iterator>(c, depth, gaddr<void>(records), sizeof(MapViewTileLayout), deref(c, gaddr<int32_t>(records - 4)),
		                                              code_of<&map_view_tile_destruct>().addr);
		direct_at<crt::operator_delete>(c, depth, gaddr<void>(records - 4));
		self.tiles().set(0);
	}
	const int32_t count = map().height() * map().width();
	const uint32_t block = direct_at<crt::operator_new>(c, depth, u32(count) * sizeof(MapViewTileLayout) + sizeof(int32_t)).addr;
	uint32_t records = 0;
	if (block) {
		deref(c, gaddr<int32_t>(block)) = count;
		records = block + 4;
		direct_at<crt::eh_vector_constructor_iterator>(c, depth, gaddr<void>(records), sizeof(MapViewTileLayout), count, code_of<&map_view_tile_construct>().addr,
		                                               code_of<&map_view_tile_destruct>().addr);
	}
	self.tiles().set(records);
	for (int32_t y = 0; y < map().height(); ++y)
		for (int32_t x = 0; x < map().width(); ++x) {
			const MapViewTile t = record(c, self, x, y);
			t.x() = static_cast<uint16_t>(x);
			t.y() = static_cast<uint16_t>(y);
			t.dirty() = 1;
		}
	self.tile_pixels() = self.width() / map().width();
	civ3::direct_at<civ3::ui::map_view_make_surfaces>(c, depth, civ3::MapView(c, self.addr));
	if (!draw) return;
	civ3::direct_at<civ3::ui::map_view_draw_territory>(c, depth, civ3::MapView(c, self.addr));
	civ3::direct_at<civ3::ui::map_view_redraw_tiles>(c, depth, civ3::MapView(c, self.addr), 0);
}

// (0x005784c0) Its four surfaces made at its size (surface_init, 16 bits),
// its terrain drawn (minimap_draw) and copied to the shaded surface, each of
// whose pixels goes halfway to a grey (0x1ce7), that copied to the
// territory's, the drawn surface cleared, and each of its pixels listed
// first among its tile's (map_minimap_tile).
void map_view_make_surfaces(rc::Cpu& c, MapView self) {
	// Its locals that the original passes on: the pixel's tile and point.
	constexpr uint32_t depth = 0x2c;
	const Frame frame(c);
	const auto tx = frame.local<int32_t>(0x4), ty = frame.local<int32_t>(0x8);
	auto point = frame.local<uint32_t>(0xc);
	const uint32_t shaded = self.shaded().addr, territory = self.territory().addr;
	for (const uint32_t surface : {self.terrain().addr, territory, shaded, self.drawn().addr})
		direct_at<engine::surface_init>(c, depth, Surface(c, surface), u32(self.width()), u32(self.height()), 0x10, 1, 0, 0);
	direct_at<minimap_draw>(c, depth, self.terrain(), self.width(), self.height());
	const auto bounds = [&](uint32_t surface) {
		const uint32_t jgl = jgl_of(c, surface);
		return jgl ? JglSurface(c, jgl).bounds_at(c, depth).addr : 0;
	};
	direct_at<engine::surface_copy_same_rect>(c, depth, self.terrain(), self.shaded(), Clip(c, bounds(shaded)));
	const uint32_t grey = 0x80001ce7u;
	const auto surface_width = [&] {
		const JglSurface jgl(c, jgl_of(c, shaded));
		return jgl ? static_cast<int32_t>(jgl.width_at(c, depth)) : 0;
	};
	const auto surface_height = [&] {
		const JglSurface jgl(c, jgl_of(c, shaded));
		return jgl ? static_cast<int32_t>(jgl.height_at(c, depth)) : 0;
	};
	const int32_t w = surface_width();
	const int32_t count = surface_height() * w;
	const uint32_t pixels = direct_at<engine::surface_bits16>(c, depth, self.shaded());
	const uint32_t grey_blue = (grey << 3) & 0xff;
	for (int32_t i = 0; i < count; ++i) {
		const uint32_t at = pixels + 2 * u32(i);
		const auto pixel = [&] { return uint32_t{deref(c, gaddr<uint16_t>(at))}; };
		// The colour's parts as the original pushes them: the blue first,
		// below the green's and the red's asking.
		const uint32_t blue = ((((pixel() & 0xff) << 3) & 0xff) + grey_blue) >> 1;
		const uint32_t g1 = direct_at<engine::color_green_byte>(c, depth + 4, static_cast<int32_t>(pixel())) & 0xff;
		const uint32_t green = (g1 + (direct_at<engine::color_green_byte>(c, depth + 8, static_cast<int32_t>(grey)) & 0xff)) >> 1;
		const uint32_t r1 = direct_at<engine::color_red_byte>(c, depth + 8, static_cast<int32_t>(pixel())) & 0xff;
		const uint32_t red = (r1 + (direct_at<engine::color_red_byte>(c, depth + 0xc, static_cast<int32_t>(grey)) & 0xff)) >> 1;
		deref(c, gaddr<uint16_t>(at)) = static_cast<uint16_t>(direct_at<engine::color_from_rgb>(c, depth, red, green, blue));
	}
	direct_at<engine::surface_copy_same_rect>(c, depth, self.shaded(), self.territory(), Clip(c, bounds(territory)));
	direct_at<engine::surface_clear>(c, depth, self.drawn(), 0x80000000);
	for (int32_t y = 0; y < self.height(); ++y)
		for (int32_t x = 0; x < self.width(); ++x) {
			civ3::direct_at<civ3::map::minimap_tile>(c, depth, x, y, tx.ptr(), ty.ptr(), self.width(), self.height(), 0,
				0);
			point = self.points()[u32(self.width()) * u32(y) + u32(x)].addr;
			const MapViewTile t =
			    record(c, self, tx, ty);
			direct_at<int_vector::insert>(c, depth, biq::IntVector(c, t.allocator().addr), t.first().get(), 1, point.ptr().addr);
		}
}

MapViewTile map_view_tile_construct(rc::Cpu& c, MapViewTile self) {
	// The vector's allocator, an empty class's byte that nothing reads, is 0
	// (the original copies the top byte of `this` from its spill of ecx).
	self.allocator() = 0;
	dead_stack_copied(c, self.allocator().addr, 1);
	self.first().set(0);
	self.last().set(0);
	self.end().set(0);
	return self;
}

// (0x00579120) The city's mark on the tile of `tile` (a record of the view,
// or none): the tile's place, wrapped (map_wrap_x, map_wrap_y), at its
// pixel in the view; a square of 2 * r + 1 pixels around it, r a quarter
// of the tile's pixels from 1 to 4, at a quarter of them across and a
// sixteenth down from it, white (0xffff, 0x7fff in RGB555) on the
// territory's surface where inside it; and where the territory is shown,
// the square copied from it to the drawn surface.
void map_view_draw_city(rc::Cpu& c, MapView self, MapViewTile tile) {
	constexpr uint32_t depth = 0x18;
	int32_t r = self.tile_pixels() >> 2;
	if (r < 1) r = 1;
	else if (r > 4) r = 4;
	if (!tile.addr) return;
	const Map map = the_map(c);
	const int32_t x = direct_at<map::wrap_x>(c, depth, map, int32_t{tile.x()});
	const int32_t y = direct_at<map::wrap_y>(c, depth, map, int32_t{tile.y()});
	// A record's place is on the map, which its wrap keeps, so the
	// original's path for one off it (0x00579191 on) is left out: its four
	// callers (0x00578b46, 0x00578bef, 0x005790d5, 0x0057aed0) call it only
	// after city_at of the record's place gave a city, which city_at gives
	// none for off the map (map::city_at's bounds).
	const int32_t px = x * self.width() / map.width(), py = y * self.height() / (map.height() - 1);
	const uint32_t territory = self.territory().addr;
	const auto surface_width = [&] {
		const JglSurface jgl(c, jgl_of(c, territory));
		return jgl ? static_cast<int32_t>(jgl.width_at(c, depth)) : 0;
	};
	const auto surface_height = [&] {
		const JglSurface jgl(c, jgl_of(c, territory));
		return jgl ? static_cast<int32_t>(jgl.height_at(c, depth)) : 0;
	};
	for (int32_t row = (self.tile_pixels() >> 4) - r + py; row < self.height(); ++row) {
		if (row > (self.tile_pixels() >> 4) + py + r) break;
		for (int32_t col = (self.tile_pixels() >> 2) - r + px; col < self.width(); ++col) {
			if (col > (self.tile_pixels() >> 2) + px + r) break;
			if (col <= 0 || row <= 0) continue;
			if (col >= surface_width() || row >= surface_height()) continue;
			const uint32_t white = 0x80007fffu;
			const uint32_t jgl = jgl_of(c, territory);
			const uint32_t at = jgl ? JglSurface(c, jgl).pixel16_at(c, depth, u32(col), u32(row)) : 0;
			deref(c, gaddr<uint16_t>(at)) = static_cast<uint16_t>(white);
		}
	}
	if (self.shown() != territory) return;
	const int32_t side = 2 * r + 1;
	direct_at<engine::surface_copy_same_area>(c, depth - 4, self.territory(), self.drawn(),
		u32((self.tile_pixels() >> 2) - r + px), u32((self.tile_pixels() >> 4) - r + py), u32(side), u32(side));
}

// (0x00579840) The city's mark on the replay's map view at tile (tx, ty): the
// view's tile record for (tx, ty), its place wrapped (map_wrap_x, map_wrap_y)
// and scaled to the view, and a square of 2 * r + 1 white pixels (RGB555
// 0x7fff) around it on the territory's surface, copied to the drawn one where
// the territory shows. Unlike map_view_draw_city, the loops do not stop at
// the view's width and height and instead test each pixel against the
// territory surface's size.
void replay_mark_city(rc::Cpu& c, MapView self, int32_t tx, int32_t ty) {
	int32_t r = self.tile_pixels() >> 2;
	if (r < 1) r = 1;
	else if (r > 4) r = 4;
	const MapViewTile tile = record(c, self, tx, ty);
	if (!tile.addr) return;
	const Map map = the_map(c);
	const int32_t x = direct<map::wrap_x>(c, map, int32_t{tile.x()});
	const int32_t y = direct<map::wrap_y>(c, map, int32_t{tile.y()});
	// A record's place is on the map, which its wrap keeps, so the
	// original's path for one off it (0x005798c7 to 0x005798df, which leaves
	// tx and ty as the pixel) is left out: the lay-out gives every record
	// its own x below the map's width and y below its height (0x00578411,
	// 0x00578428).
	const int32_t px = x * self.width() / map.width(), py = y * self.height() / (map.height() - 1);
	const uint32_t territory = self.territory().addr;
	const auto surface_width = [&] {
		const JglSurface jgl(c, jgl_of(c, territory));
		return jgl ? static_cast<int32_t>(jgl.width(c)) : 0;
	};
	const auto surface_height = [&] {
		const JglSurface jgl(c, jgl_of(c, territory));
		return jgl ? static_cast<int32_t>(jgl.height(c)) : 0;
	};
	for (int32_t row = (self.tile_pixels() >> 4) - r + py; row <= (self.tile_pixels() >> 4) + py + r; ++row)
		for (int32_t col = (self.tile_pixels() >> 2) - r + px; col <= (self.tile_pixels() >> 2) + px + r; ++col) {
			if (col <= 0 || row <= 0) continue;
			if (col >= surface_width() || row >= surface_height()) continue;
			const uint32_t white = 0x80007fffu;
			const uint32_t jgl = jgl_of(c, territory);
			const uint32_t at = jgl ? JglSurface(c, jgl).pixel16(c, u32(col), u32(row)) : 0;
			deref(c, gaddr<uint16_t>(at)) = static_cast<uint16_t>(white);
		}
	if (self.shown() != territory) return;
	const int32_t side = 2 * r + 1;
	direct<engine::surface_copy_same_area>(c, self.territory(), self.drawn(),
		u32((self.tile_pixels() >> 2) - r + px), u32((self.tile_pixels() >> 4) - r + py), u32(side), u32(side));
}

// (0x00579e20) Of each tile of the map (those of an even x + y), owned by
// a player (its territory 1 to 31): its pixels on the territory's surface
// in the owner's colour (map_view_tint_land).
void map_view_draw_territory(rc::Cpu& c, MapView self) {
	constexpr uint32_t depth = 0x14;
	const Map map = the_map(c);
	for (int32_t y = 0; y < map.height(); ++y)
		for (int32_t x = 0; x < map.width(); ++x) {
			if ((x + y) & 1) continue;
			const Tile tile = direct_at<map::tile>(c, depth, map, static_cast<int32_t>(index_of(map, x, y)));
			const uint8_t owner = static_cast<uint8_t>(::civ3::Tile(c, tile.addr).get_territory(c));
			if (owner == 0 || owner >= 0x20) continue;
			const uint32_t colour = civ3::direct_at<civ3::players::civ_color>(c, depth,
				civ3::Player(c, civ3::player(c, owner).addr));
			direct_at<map_view_tint_land>(c, depth, self, self.territory(), record(c, self, x, y), static_cast<int32_t>(colour));
		}
}

// The debug bits (Game::debug_bits) that a network game clears, and the one
// that shows everything.
constexpr uint32_t network_cleared = 0x0c, reveal_all = 0x08;

bool map_view_draw(rc::Cpu& c, MapView self, uint32_t target, UiRect box, uint32_t flags) {
	constexpr uint32_t depth = 0x18;
	const bool laid_out = (Bytes(c, self.laid_out().addr).at<uint8_t>(0) & 1) != 0;
	int32_t dx = 0, dy = 0;
	if (self.aspect() > 1) dy = (self.box_height() - self.height()) / 2;
	else if (self.aspect() < 1) dx = (self.box_width() - self.width()) / 2;
	const int32_t left = box.left(), top = box.top(), right = box.right(), bottom = box.bottom();
	self.place()[0] = left + dx;
	self.place()[1] = top + dy;
	self.place()[2] = right;
	self.place()[3] = bottom;
	if (laid_out && self.tiles().get()) {
		// The main screen's list of tiles to redraw (MainScreenLayout's
		// map_list, a vector of places), its last read anew for each tile, as
		// the original's loop reads it.
		const biq::IntVector list(c, the_main_screen(c).map_list().addr);
		for (uint32_t at = list.first().get(); at != list.last().get(); at += 4) {
			const Point16 place(c, at);
			const MapViewTile t = record(c, self, place.x(), place.y());
			if (t.dirty()) present(c, depth, self, t);
		}
	}
	const Game game = the_game(c);
	if (civ3::direct_at<civ3::net::is_multiplayer>(c, depth)) game.debug_bits() &= ~network_cleared;
	const bool whole = (game.debug_bits() & reveal_all) == reveal_all || (flags & map_view_draw_whole);
	direct_at<engine::surface_copy_area>(c, depth, whole ? Surface(c, self.shown().get()) : self.drawn(),
		Surface(c, target), 0, 0, u32(self.place()[0]), u32(self.place()[1]), u32(self.width()), u32(self.height()));
	if (!(flags & map_view_no_view_box)) direct_at<map_view_draw_view_box>(c, depth, self);
	self.laid_out() = 0;
	return laid_out;
}

void map_view_draw_view_box(rc::Cpu& c, MapView self) {
	// Its locals that the original passes on: the box's rectangle (to
	// surface_draw_frame_rect) and the target's clip, which its jgl surface
	// copies out and surface_set_clip puts back.
	constexpr uint32_t depth = 0x38;
	const Frame frame(c);
	const Clip box = frame.local<Clip>(0x20), clip = frame.local<Clip>(0x10);
	const Map map = the_map(c);
	const uint32_t wraps = map.wrap_flags();
	// A corner's tile: the screen's, kept on the map where it does not wrap.
	const auto corner = [&](int32_t v, int32_t size, uint32_t wrap) {
		if (wraps & wrap) return v;
		const int32_t last = size - 1;
		if (last < 0 || v < 0) return 0;
		return v > last ? last : v;
	};
	// Its tile wrapped onto the map twice, as the original wraps it, and its
	// pixel in the view; none where it is off the map.
	struct Pixel {
		bool on;
		int32_t x, y;
	};
	const auto pixel = [&](int32_t x, int32_t y, int32_t w, int32_t h) {
		const int32_t wy = direct_at<map::wrap_y>(c, depth, map, y);
		const int32_t wx = direct_at<map::wrap_x>(c, depth, map, x);
		const int32_t tx = direct_at<map::wrap_x>(c, depth, map, wx);
		const int32_t ty = direct_at<map::wrap_y>(c, depth, map, wy);
		if (!direct_at<map::in_bounds>(c, depth, map, tx, ty)) return Pixel{false, 0, 0};
		const int32_t px = static_cast<int32_t>(u32(tx) * u32(w)) / map.width();
		return Pixel{true, px, static_cast<int32_t>(u32(ty) * u32(h)) / (map.height() - 1)};
	};
	const int32_t left = corner(the_main_screen(c).screen_tile_left(), map.width(), Map::wraps_x);
	const int32_t top = corner(the_main_screen(c).screen_tile_top(), map.height(), Map::wraps_y);
	const Pixel from = pixel(left, top, self.width(), self.height());
	if (!from.on) return;
	const int32_t right = corner(the_main_screen(c).screen_tile_right(), map.width(), Map::wraps_x);
	const int32_t bottom = corner(the_main_screen(c).screen_tile_bottom(), map.height(), Map::wraps_y);
	const Pixel to = pixel(right, bottom, self.width(), self.height());
	if (!to.on) return;
	const uint32_t target = self.target();
	const auto jgl = [&]() -> uint32_t { return Surface(c, target).jgl_surface(); };
	if (jgl()) JglSurface(c, jgl()).get_clip_at(c, depth, clip);
	if (jgl()) JglSurface(c, jgl()).reset_clip_at(c, depth);
	const int32_t view_left = self.place()[0], view_top = self.place()[1];
	const int32_t x1 = from.x + view_left, y1 = from.y + view_top, x2 = to.x + view_left, y2 = to.y + view_top;
	const int32_t view_right = self.width() + view_left - 1, view_bottom = self.height() + view_top - 1;
	// White, in RGB555 (as the originals' colours are, map_view_draw.cpp's
	// note on jgl's IsRGB565).
	constexpr uint32_t white = 0x80007fffu;
	const auto hline = [&](int32_t xa, int32_t xb, int32_t y) {
		direct_at<engine::surface_hline>(c, depth, Surface(c, target), u32(xa), u32(xb), u32(y), white);
	};
	const auto vline = [&](int32_t x, int32_t ya, int32_t yb) {
		direct_at<engine::surface_vline>(c, depth, Surface(c, target), u32(x), u32(ya), u32(yb), white);
	};
	if (x1 > x2 && y1 > y2) {
		// Across both edges: the four corners' parts.
		hline(view_left, x2 - 1, y1);
		hline(view_left, x2 - 1, y2 - 1);
		hline(x1, view_right, y1);
		hline(x1, view_right, y2 - 1);
		vline(x1, view_top, y2 - 1);
		vline(x2 - 1, view_top, y2 - 1);
		vline(x1, y1, view_bottom);
		vline(x2 - 1, y1, view_bottom);
	} else if (y1 > y2) {
		// Across the top and bottom edges.
		hline(x1, x2 - 1, y2 - 1);
		vline(x1, view_top, y2 - 1);
		vline(x2 - 1, view_top, y2 - 1);
		hline(x1, x2 - 1, y1);
		vline(x1, y1, view_bottom);
		vline(x2 - 1, y1, view_bottom);
	} else if (x1 > x2) {
		// Across the sides.
		vline(x2 - 1, y1, y2 - 1);
		hline(view_left, x2 - 1, y1);
		hline(view_left, x2 - 1, y2 - 1);
		vline(x1, y1, y2 - 1);
		hline(x1, view_right, y1);
		hline(x1, view_right, y2 - 1);
	} else {
		const uint32_t colour = direct_at<engine::color_from_rgb>(c, depth, 0xff, 0xff, 0xff);
		box.left() = x1;
		box.top() = y1;
		box.right() = x2;
		box.bottom() = y2;
		direct_at<engine::surface_draw_frame_rect>(c, depth, Surface(c, target), box, colour, colour);
	}
	direct_at<engine::surface_set_clip>(c, depth, Surface(c, target), clip);
}

void navigator_toggle(rc::Cpu& c, MapView self) {
	self.shown() = self.shown() == self.territory().addr ? self.terrain().addr : self.territory().addr;
	const auto jgl_of_drawn = [&] { return jgl_of(c, self.drawn().addr); };
	const uint32_t to = jgl_of_drawn() ? JglSurface(c, jgl_of_drawn()).bits16_at(c, 0) : 0;
	const uint32_t shown = jgl_of(c, self.shown());
	const uint32_t from = shown ? JglSurface(c, shown).bits16_at(c, 0) : 0;
	const uint32_t w = jgl_of_drawn() ? ::civ3::JglSurface(c, jgl_of_drawn()).width_at(c, 0) : 0;
	const uint32_t h = jgl_of_drawn() ? ::civ3::JglSurface(c, jgl_of_drawn()).height_at(c, 0) : 0;
	// Each pixel drawn (lit, not 0) takes the shown surface's. The original
	// counts down from w * h before it tests the count, as a do-while: its
	// surfaces are the view's, which its lay-out made at its size
	// (map_view_make_surfaces), so the count is never 0.
	uint32_t n = h * w, at = 0;
	do {
		if (auto pixel = deref(c, gaddr<uint16_t>(to + at)); pixel) pixel = deref(c, gaddr<uint16_t>(from + at)).get();
		at += 2;
	} while (--n);
}

void rect_deflate(rc::Cpu&, UiRect rect, int32_t dx, int32_t dy) {
	rect.left() += dx;
	rect.right() -= dx;
	rect.top() += dy;
	rect.bottom() -= dy;
}

} // namespace civ3::ui

CIV3_ADAPTER(map_view_update, civ3::ui::map_view_update);
CIV3_ADAPTER(map_view_redraw_tiles, civ3::ui::map_view_redraw_tiles);
CIV3_ADAPTER(map_view_refresh, civ3::ui::map_view_refresh);
CIV3_ADAPTER(map_view_click, civ3::ui::map_view_click);
CIV3_ADAPTER(map_view_lay_out, civ3::ui::map_view_lay_out);
CIV3_ADAPTER(map_view_make_surfaces, civ3::ui::map_view_make_surfaces);
CIV3_ADAPTER(map_view_tile_construct, civ3::ui::map_view_tile_construct);
CIV3_ADAPTER(map_view_draw_city, civ3::ui::map_view_draw_city);
CIV3_ADAPTER(replay_mark_city, civ3::ui::replay_mark_city);
CIV3_ADAPTER(map_view_draw_territory, civ3::ui::map_view_draw_territory);
CIV3_ADAPTER(map_view_draw, civ3::ui::map_view_draw);
CIV3_ADAPTER(map_view_draw_view_box, civ3::ui::map_view_draw_view_box);
CIV3_ADAPTER(navigator_toggle, civ3::ui::navigator_toggle);
CIV3_ADAPTER(rect_deflate, civ3::ui::rect_deflate);
