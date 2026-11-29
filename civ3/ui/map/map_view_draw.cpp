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

#include "civ3/engine/drawing.h"
#include "civ3/game/audio.h"
#include "civ3/game/int_vector.h"
#include "civ3/raw.h"
#include "civ3/guest/frame.h"
#include "civ3/ui/advisors_form.h"
#include "civ3/game/state.h"
#include "civ3/ui/state.h"

namespace civ3::ui {

namespace {

// The colours are RGB555's: the originals ask jgl's IsRGB565 (slot 0xb4) for
// each, even for black, which answers 0 (jgl/include/jgl/surface.h,
// SurfaceFormat).

// A surface's jgl surface (Surface's 4).
JglSurface jgl_of(Surface surface) { return *surface.jgl_surface(); }

// A tile's index on the map, as the original inlines it.

// The record of the view's tile (x, y).
MapViewTile record(MapView self, int32_t x, int32_t y) {
	return self.tiles()[static_cast<uint32_t>(the_map().width()) * static_cast<uint32_t>(y) + static_cast<uint32_t>(x)];
}

// map_view_make_surfaces and map_view_update insert each point at the front.
void prepend_point(MapViewTile tile, gaddr<Point16> point) {
	auto first = tile.first().get();
	const int32_t count = first ? tile.last().get().elements_since(first) : 0;
	if (tile.last().get() == tile.end().get()) {
		const int32_t capacity = count ? count * 2 : 1;
		auto room = crt::operator_new(capacity * sizeof(point)).as<gaddr<Point16>>();
		// The first point is null until one is kept, when nothing is copied.
		if (count) std::memmove(raw_bytes(room.plus(1)), raw_bytes(first), count * sizeof(point));
		crt::operator_delete(first);
		tile.first() = room;
		tile.end() = room.plus(capacity);
		first = room;
	} else {
		std::memmove(raw_bytes(first.plus(1)), raw_bytes(first), count * sizeof(point));
	}
	deref(first) = point;
	tile.last() = first.plus(count + 1);
}

// The tile's pixels copied from one jgl surface to another, each asked of
// the jgl surfaces `from` and `to` give anew, none's pixel at address 0.
template <typename From, typename To>
void copy_pixels(MapViewTile t, const From& from, const To& to) {
	for (gaddr<gaddr<Point16>> at = t.first().get(); at != t.last().get(); at = at.plus(1)) {
		const Point16 point = *deref(at);
		const uint32_t x = point.x(), y = point.y();
		const gaddr<uint16_t> src = from() ? from().pixel16(x, y) : nullptr;
		const gaddr<uint16_t> dst = to() ? to().pixel16(x, y) : nullptr;
		deref(dst) = deref(src).get();
	}
}

// Whether the screen's player has explored the tile (x, y).
bool explored(int32_t x, int32_t y) {
	const int32_t viewer = civ3::the_main_screen().screen_player().get();
	const Tile t = civ3::map::tile_at(the_map(), x, y);
	return (t.explored() & (1u << (civ3::player(viewer).id() & 31))) != 0;
}

// The tile's pixels copied from the shown surface to the drawn one, the
// record no longer dirty, and a city on it drawn over them.
void present(MapView self, MapViewTile t) {
	copy_pixels(t, [&] { return jgl_of(*self.shown()); }, [&] { return jgl_of(self.drawn()); });
	t.dirty() = 0;
	if (map::city_at(int32_t{t.x()}, int32_t{t.y()}))
		civ3::ui::map_view_draw_city(self, t);
}

} // namespace

// (0x00578780) Its terrain drawn (minimap_draw) and copied to the shaded
// surface, each of whose pixels goes halfway to a grey (0x1ce7) by its red,
// green and blue apart; that copied to the territory's surface; the drawn
// surface cleared, each of the view's pixels listed first among its tile's
// (map_minimap_tile), the tile dirty; the territory drawn over, and the
// tiles drawn.
void map_view_update(MapView self) {
	// Its locals that the original passes on: the pixel's tile and point.

	civ3::storage_t<int32_t> ty_storage{};
	civ3::storage_t<int32_t> tx_storage{};
	const auto tx = civ3::local_view<int32_t>(tx_storage), ty = civ3::local_view<int32_t>(ty_storage);
	const Surface shaded = self.shaded(), territory = self.territory();
	minimap_draw(self.terrain(), self.width(), self.height());
	const auto bounds = [&](Surface surface) {
		const JglSurface jgl = jgl_of(surface);
		return jgl ? jgl.bounds() : Clip::none();
	};
	engine::surface_copy_same_rect(self.terrain(), self.shaded(), bounds(shaded));
	const uint32_t grey = 0x80001ce7u;
	const auto surface_width = [&] {
		const JglSurface jgl = jgl_of(shaded);
		return jgl ? static_cast<int32_t>(jgl.width()) : 0;
	};
	const auto surface_height = [&] {
		const JglSurface jgl = jgl_of(shaded);
		return jgl ? static_cast<int32_t>(jgl.height()) : 0;
	};
	const int32_t w = surface_width();
	const int32_t count = surface_height() * w;
	const gaddr<uint16_t> pixels = engine::surface_bits16(self.shaded());
	const uint32_t grey_blue = (grey << 3) & 0xff;
	for (int32_t i = 0; i < count; ++i) {
		const gaddr<uint16_t> at = pixels.plus(i);
		const auto pixel = [&] { return uint32_t{deref(at)}; };
		// The colour's parts as the original pushes them: the blue first,
		// below the green's and the red's asking.
		const uint32_t blue = ((((pixel() & 0xff) << 3) & 0xff) + grey_blue) >> 1;
		const uint32_t g1 = engine::color_green_byte(static_cast<int32_t>(pixel())) & 0xff;
		const uint32_t green = (g1 + (engine::color_green_byte(static_cast<int32_t>(grey)) & 0xff)) >> 1;
		const uint32_t r1 = engine::color_red_byte(static_cast<int32_t>(pixel())) & 0xff;
		const uint32_t red = (r1 + (engine::color_red_byte(static_cast<int32_t>(grey)) & 0xff)) >> 1;
		deref(at) = static_cast<uint16_t>(engine::color_from_rgb(red, green, blue));
	}
	engine::surface_copy_same_rect(self.shaded(), self.territory(), bounds(territory));
	engine::surface_clear(self.drawn(), 0x80000000);
	for (int32_t y = 0; y < self.height(); ++y)
		for (int32_t x = 0; x < self.width(); ++x) {
			civ3::map::minimap_tile(x, y, tx.ptr(), ty.ptr(), self.width(), self.height(), nullptr, nullptr);
			const Point16 point = self.points()[static_cast<uint32_t>(self.width()) * static_cast<uint32_t>(y) + static_cast<uint32_t>(x)];
			const MapViewTile tile = record(self, tx, ty);
			prepend_point(tile, point.ptr());
			tile.dirty() = 1;
		}
	civ3::ui::map_view_draw_territory(self);
	civ3::ui::map_view_redraw_tiles(self, 0);
}

// (0x00578a00) Of each tile the screen's player has explored, all or the
// dirty ones: its pixels presented (present); after one of all, a dirty
// record (which a city's drawing may set) is cleared.
void map_view_redraw_tiles(MapView self, uint8_t all) {
	if (!self.tiles().get()) return;
	const Map map = the_map();
	for (int32_t y = 0; y < map.height(); ++y)
		for (int32_t x = 0; x < map.width(); ++x) {
			if ((x + y) & 1) continue;
			if (!explored(x, y)) continue;
			const MapViewTile t = record(self, x, y);
			if (all) {
				present(self, t);
				if (t.dirty()) t.dirty() = 0;
			} else if (t.dirty()) {
				present(self, t);
			}
		}
}

// (0x00578e90) Of the tiles within 2 * `level` rows and columns of (x, y)
// (wrapped across where the map wraps, none past its bottom row): the
// territory's surface given the owner's colour where a player owns it, else
// the shaded terrain's pixels; and where the territory's surface is shown,
// a tile not dirty presented.
void map_view_refresh(MapView self, int32_t x, int32_t y, int32_t level) {
	const Map map = the_map();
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
			const Tile tile = civ3::map::tile_at(map, tx, row);
			const uint8_t owner = static_cast<uint8_t>(tile.get_territory());
			const MapViewTile t = record(self, tx, row);
			if (owner > 0 && owner < 0x20) {
				const uint32_t colour = civ3::players::civ_color(civ3::player(owner));
				map_view_tint_land(self, self.territory(), t, static_cast<int32_t>(colour));
			} else {
				copy_pixels(t, [&] { return jgl_of(self.shaded()); }, [&] { return jgl_of(self.territory()); });
			}
			if (!t.dirty() && self.shown() == self.territory()) present(self, t);
		}
}

// (0x0057af90) The tile at the view's pixel (x, y), written over the
// arguments as the original has it: where there is one, the click's sound
// and the main screen centred on it.
void map_view_click(MapView self, int32_t input_x, int32_t input_y) {

	const auto x = civ3::local_view<int32_t>(input_x), y = civ3::local_view<int32_t>(input_y);
	if (static_cast<uint32_t>(civ3::map::minimap_tile(x, y, x.ptr(), y.ptr(), self.width(), self.height(), nullptr, nullptr)))
		return;
	game::play_sound_effect(2);
	main_screen_center_on(the_main_screen(), x, y, 0, 0, uint8_t{0});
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
void map_view_lay_out(MapView self, int32_t width, int32_t height, uint8_t draw) {
	const MainGui gui = civ3::the_main_gui();
	const civ3::Array<civ3::Field<int32_t>, 4> box = gui.boxes()[0];
	civ3::Array<civ3::Field<int32_t>, 4> nav = gui.navigator_rect();
	const auto from_box = [&] {
		for (uint32_t k = 0; k < 4; ++k) nav[k] = int32_t{box[k]};
		rect_deflate(civ3::cast<UiRect>(nav), 0x1a, 0xc);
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
	const auto map = [&] { return the_map(); };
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
	self.target() = civ3::the_main_gui().form().surface();
	self.shown() = self.territory();
	if (const gaddr<Point16> points = self.points().get()) {
		crt::operator_delete(points);
		self.points().set(nullptr);
	}
	self.points().set(crt::operator_new(static_cast<uint32_t>(self.height() * self.width()) * sizeof(Point16Layout)).as<Point16>());
	for (int32_t y = 0; y < self.height(); ++y)
		for (int32_t x = 0; x < self.width(); ++x) {
			const Point16 point = self.points()[self.width() * y + x];
			point.x() = static_cast<uint16_t>(x);
			point.y() = static_cast<uint16_t>(y);
		}
	if (const gaddr<MapViewTile> records = self.tiles().get()) {
		// new[]'s block: the count in the dword before the records.
		const gaddr<crt::ArrayHeader> block = (records.as<uint8_t>() - tile_array_header).as<crt::ArrayHeader>();
		crt::eh_vector_destructor_iterator(records, sizeof(MapViewTileLayout), crt::ArrayHeader(block).count(), code_of<&map_view_tile_destruct>());
		crt::operator_delete(block);
		self.tiles().set(nullptr);
	}
	const int32_t count = map().height() * map().width();
	const gaddr<void> block = crt::operator_new(static_cast<uint32_t>(count) * sizeof(MapViewTileLayout) + tile_array_header);
	gaddr<MapViewTile> records = nullptr;
	if (block) {
		civ3::crt::ArrayHeader(block.as<civ3::crt::ArrayHeader>()).count() = static_cast<int32_t>(count);
		records = (block.as<uint8_t>() + tile_array_header).as<MapViewTile>();
		crt::eh_vector_constructor_iterator(records, sizeof(MapViewTileLayout), count, code_of<&map_view_tile_construct>(), code_of<&map_view_tile_destruct>());
	}
	self.tiles().set(records);
	for (int32_t y = 0; y < map().height(); ++y)
		for (int32_t x = 0; x < map().width(); ++x) {
			const MapViewTile t = record(self, x, y);
			t.x() = static_cast<uint16_t>(x);
			t.y() = static_cast<uint16_t>(y);
			t.dirty() = 1;
		}
	self.tile_pixels() = self.width() / map().width();
	civ3::ui::map_view_make_surfaces(self);
	if (!draw) return;
	civ3::ui::map_view_draw_territory(self);
	civ3::ui::map_view_redraw_tiles(self, 0);
}

// (0x005784c0) Its four surfaces made at its size (surface_init, 16 bits),
// its terrain drawn (minimap_draw) and copied to the shaded surface, each of
// whose pixels goes halfway to a grey (0x1ce7), that copied to the
// territory's, the drawn surface cleared, and each of its pixels listed
// first among its tile's (map_minimap_tile).
void map_view_make_surfaces(MapView self) {
	// Its locals that the original passes on: the pixel's tile and point.

	civ3::storage_t<int32_t> ty_storage{};
	civ3::storage_t<int32_t> tx_storage{};
	const auto tx = civ3::local_view<int32_t>(tx_storage), ty = civ3::local_view<int32_t>(ty_storage);
	const Surface shaded = self.shaded(), territory = self.territory();
	for (const Surface surface : {self.terrain(), territory, shaded, self.drawn()})
		engine::surface_init(surface, static_cast<uint32_t>(self.width()), static_cast<uint32_t>(self.height()), 0x10, 1, 0, 0);
	minimap_draw(self.terrain(), self.width(), self.height());
	const auto bounds = [&](Surface surface) {
		const JglSurface jgl = jgl_of(surface);
		return jgl ? jgl.bounds() : Clip::none();
	};
	engine::surface_copy_same_rect(self.terrain(), self.shaded(), bounds(shaded));
	const uint32_t grey = 0x80001ce7u;
	const auto surface_width = [&] {
		const JglSurface jgl = jgl_of(shaded);
		return jgl ? static_cast<int32_t>(jgl.width()) : 0;
	};
	const auto surface_height = [&] {
		const JglSurface jgl = jgl_of(shaded);
		return jgl ? static_cast<int32_t>(jgl.height()) : 0;
	};
	const int32_t w = surface_width();
	const int32_t count = surface_height() * w;
	const gaddr<uint16_t> pixels = engine::surface_bits16(self.shaded());
	const uint32_t grey_blue = (grey << 3) & 0xff;
	for (int32_t i = 0; i < count; ++i) {
		const gaddr<uint16_t> at = pixels.plus(i);
		const auto pixel = [&] { return uint32_t{deref(at)}; };
		// The colour's parts as the original pushes them: the blue first,
		// below the green's and the red's asking.
		const uint32_t blue = ((((pixel() & 0xff) << 3) & 0xff) + grey_blue) >> 1;
		const uint32_t g1 = engine::color_green_byte(static_cast<int32_t>(pixel())) & 0xff;
		const uint32_t green = (g1 + (engine::color_green_byte(static_cast<int32_t>(grey)) & 0xff)) >> 1;
		const uint32_t r1 = engine::color_red_byte(static_cast<int32_t>(pixel())) & 0xff;
		const uint32_t red = (r1 + (engine::color_red_byte(static_cast<int32_t>(grey)) & 0xff)) >> 1;
		deref(at) = static_cast<uint16_t>(engine::color_from_rgb(red, green, blue));
	}
	engine::surface_copy_same_rect(self.shaded(), self.territory(), bounds(territory));
	engine::surface_clear(self.drawn(), 0x80000000);
	for (int32_t y = 0; y < self.height(); ++y)
		for (int32_t x = 0; x < self.width(); ++x) {
			civ3::map::minimap_tile(x, y, tx.ptr(), ty.ptr(), self.width(), self.height(), nullptr, nullptr);
			const Point16 point = self.points()[static_cast<uint32_t>(self.width()) * static_cast<uint32_t>(y) + static_cast<uint32_t>(x)];
			const MapViewTile t =
			    record(self, tx, ty);
			prepend_point(t, point.ptr());
		}
}

MapViewTile map_view_tile_construct(MapViewTile self) {
	// The vector's allocator, an empty class's byte that nothing reads, is 0
	// (the original copies the top byte of `this` from its spill of ecx).
	self.allocator() = 0;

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
void map_view_draw_city(MapView self, MapViewTile tile) {
	int32_t r = self.tile_pixels() >> 2;
	if (r < 1) r = 1;
	else if (r > 4) r = 4;
	if (!tile) return;
	const Map map = the_map();
	const int32_t x = map::wrap_x(map, int32_t{tile.x()});
	const int32_t y = map::wrap_y(map, int32_t{tile.y()});
	// A record's place is on the map, which its wrap keeps, so the
	// original's path for one off it (0x00579191 on) is left out: its four
	// callers (0x00578b46, 0x00578bef, 0x005790d5, 0x0057aed0) call it only
	// after city_at of the record's place gave a city, which city_at gives
	// none for off the map (map::city_at's bounds).
	const int32_t px = x * self.width() / map.width(), py = y * self.height() / (map.height() - 1);
	const Surface territory = self.territory();
	const auto surface_width = [&] {
		const JglSurface jgl = jgl_of(territory);
		return jgl ? static_cast<int32_t>(jgl.width()) : 0;
	};
	const auto surface_height = [&] {
		const JglSurface jgl = jgl_of(territory);
		return jgl ? static_cast<int32_t>(jgl.height()) : 0;
	};
	for (int32_t row = (self.tile_pixels() >> 4) - r + py; row < self.height(); ++row) {
		if (row > (self.tile_pixels() >> 4) + py + r) break;
		for (int32_t col = (self.tile_pixels() >> 2) - r + px; col < self.width(); ++col) {
			if (col > (self.tile_pixels() >> 2) + px + r) break;
			if (col <= 0 || row <= 0) continue;
			if (col >= surface_width() || row >= surface_height()) continue;
			const uint32_t white = 0x80007fffu;
			const JglSurface jgl = jgl_of(territory);
			const gaddr<uint16_t> at = jgl ? jgl.pixel16(static_cast<uint32_t>(col), static_cast<uint32_t>(row)) : nullptr;
			deref(at) = static_cast<uint16_t>(white);
		}
	}
	if (self.shown() != territory) return;
	const int32_t side = 2 * r + 1;
	engine::surface_copy_same_area(self.territory(), self.drawn(), static_cast<uint32_t>((self.tile_pixels() >> 2) - r + px), static_cast<uint32_t>((self.tile_pixels() >> 4) - r + py), static_cast<uint32_t>(side), static_cast<uint32_t>(side));
}

// (0x00579840) The city's mark on the replay's map view at tile (tx, ty): the
// view's tile record for (tx, ty), its place wrapped (map_wrap_x, map_wrap_y)
// and scaled to the view, and a square of 2 * r + 1 white pixels (RGB555
// 0x7fff) around it on the territory's surface, copied to the drawn one where
// the territory shows. Unlike map_view_draw_city, the loops do not stop at
// the view's width and height and instead test each pixel against the
// territory surface's size.
void replay_mark_city(MapView self, int32_t tx, int32_t ty) {
	int32_t r = self.tile_pixels() >> 2;
	if (r < 1) r = 1;
	else if (r > 4) r = 4;
	const MapViewTile tile = record(self, tx, ty);
	if (!tile) return;
	const Map map = the_map();
	const int32_t x = map::wrap_x(map, int32_t{tile.x()});
	const int32_t y = map::wrap_y(map, int32_t{tile.y()});
	// A record's place is on the map, which its wrap keeps, so the
	// original's path for one off it (0x005798c7 to 0x005798df, which leaves
	// tx and ty as the pixel) is left out: the lay-out gives every record
	// its own x below the map's width and y below its height (0x00578411,
	// 0x00578428).
	const int32_t px = x * self.width() / map.width(), py = y * self.height() / (map.height() - 1);
	const Surface territory = self.territory();
	const auto surface_width = [&] {
		const JglSurface jgl = jgl_of(territory);
		return jgl ? static_cast<int32_t>(jgl.width()) : 0;
	};
	const auto surface_height = [&] {
		const JglSurface jgl = jgl_of(territory);
		return jgl ? static_cast<int32_t>(jgl.height()) : 0;
	};
	for (int32_t row = (self.tile_pixels() >> 4) - r + py; row <= (self.tile_pixels() >> 4) + py + r; ++row)
		for (int32_t col = (self.tile_pixels() >> 2) - r + px; col <= (self.tile_pixels() >> 2) + px + r; ++col) {
			if (col <= 0 || row <= 0) continue;
			if (col >= surface_width() || row >= surface_height()) continue;
			const uint32_t white = 0x80007fffu;
			const JglSurface jgl = jgl_of(territory);
			const gaddr<uint16_t> at = jgl ? jgl.pixel16(static_cast<uint32_t>(col), static_cast<uint32_t>(row)) : nullptr;
			deref(at) = static_cast<uint16_t>(white);
		}
	if (self.shown() != territory) return;
	const int32_t side = 2 * r + 1;
	engine::surface_copy_same_area(self.territory(), self.drawn(), static_cast<uint32_t>((self.tile_pixels() >> 2) - r + px), static_cast<uint32_t>((self.tile_pixels() >> 4) - r + py), static_cast<uint32_t>(side), static_cast<uint32_t>(side));
}

// (0x00579e20) Of each tile of the map (those of an even x + y), owned by
// a player (its territory 1 to 31): its pixels on the territory's surface
// in the owner's colour (map_view_tint_land).
void map_view_draw_territory(MapView self) {
	const Map map = the_map();
	for (int32_t y = 0; y < map.height(); ++y)
		for (int32_t x = 0; x < map.width(); ++x) {
			if ((x + y) & 1) continue;
			const Tile tile = civ3::map::tile_at(map, x, y);
			const uint8_t owner = static_cast<uint8_t>(tile.get_territory());
			if (owner == 0 || owner >= 0x20) continue;
			const uint32_t colour = civ3::players::civ_color(civ3::player(owner));
			map_view_tint_land(self, self.territory(), record(self, x, y), static_cast<int32_t>(colour));
		}
}

// The debug bits (Game::debug_bits) that a network game clears, and the one
// that shows everything.
constexpr uint32_t network_cleared = 0x0c, reveal_all = 0x08;

bool map_view_draw(MapView self, Surface target, UiRect box, uint32_t flags) {
	const bool laid_out = (static_cast<uint8_t>(self.laid_out().get()) & 1) != 0;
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
		const biq::IntVector list = the_main_screen().map_list().as<biq::IntVector>();
		for (gaddr<int32_t> at = list.first().get(); at != list.last().get(); at = at.plus(1)) {
			const Point16 place(at.as<Point16>());
			const MapViewTile t = record(self, place.x(), place.y());
			if (t.dirty()) present(self, t);
		}
	}
	const Game game = the_game();
	if (civ3::net::is_multiplayer()) game.debug_bits() &= ~network_cleared;
	const bool whole = (game.debug_bits() & reveal_all) == reveal_all || (flags & map_view_draw_whole);
	engine::surface_copy_area(whole ? Surface(self.shown().get()) : self.drawn(), target, 0, 0, static_cast<uint32_t>(self.place()[0]), static_cast<uint32_t>(self.place()[1]), static_cast<uint32_t>(self.width()), static_cast<uint32_t>(self.height()));
	if (!(flags & map_view_no_view_box)) map_view_draw_view_box(self);
	self.laid_out() = 0;
	return laid_out;
}

void map_view_draw_view_box(MapView self) {
	// Its locals that the original passes on: the box's rectangle (to
	// surface_draw_frame_rect) and the target's clip, which its jgl surface
	// copies out and surface_set_clip puts back.

	civ3::storage_t<Clip> clip_storage{};
	civ3::storage_t<Clip> box_storage{};
	const Clip box = civ3::local_view<Clip>(box_storage), clip = civ3::local_view<Clip>(clip_storage);
	const Map map = the_map();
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
		const int32_t wy = map::wrap_y(map, y);
		const int32_t wx = map::wrap_x(map, x);
		const int32_t tx = map::wrap_x(map, wx);
		const int32_t ty = map::wrap_y(map, wy);
		if (!map::in_bounds(map, tx, ty)) return Pixel{false, 0, 0};
		const int32_t px = static_cast<int32_t>(static_cast<uint32_t>(tx) * static_cast<uint32_t>(w)) / map.width();
		return Pixel{true, px, static_cast<int32_t>(static_cast<uint32_t>(ty) * static_cast<uint32_t>(h)) / (map.height() - 1)};
	};
	const int32_t left = corner(the_main_screen().screen_tile_left(), map.width(), Map::wraps_x);
	const int32_t top = corner(the_main_screen().screen_tile_top(), map.height(), Map::wraps_y);
	const Pixel from = pixel(left, top, self.width(), self.height());
	if (!from.on) return;
	const int32_t right = corner(the_main_screen().screen_tile_right(), map.width(), Map::wraps_x);
	const int32_t bottom = corner(the_main_screen().screen_tile_bottom(), map.height(), Map::wraps_y);
	const Pixel to = pixel(right, bottom, self.width(), self.height());
	if (!to.on) return;
	const Surface target = *self.target();
	const auto jgl = [&]() -> Ptr<JglSurface> { return target.jgl_surface(); };
	if (jgl()) JglSurface(jgl()).get_clip(clip);
	if (jgl()) JglSurface(jgl()).reset_clip();
	const int32_t view_left = self.place()[0], view_top = self.place()[1];
	const int32_t x1 = from.x + view_left, y1 = from.y + view_top, x2 = to.x + view_left, y2 = to.y + view_top;
	const int32_t view_right = self.width() + view_left - 1, view_bottom = self.height() + view_top - 1;
	// White, in RGB555 (as the originals' colours are, map_view_draw.cpp's
	// note on jgl's IsRGB565).
	constexpr uint32_t white = 0x80007fffu;
	const auto hline = [&](int32_t xa, int32_t xb, int32_t y) {
		engine::surface_hline(target, static_cast<uint32_t>(xa), static_cast<uint32_t>(xb), static_cast<uint32_t>(y), white);
	};
	const auto vline = [&](int32_t x, int32_t ya, int32_t yb) {
		engine::surface_vline(target, static_cast<uint32_t>(x), static_cast<uint32_t>(ya), static_cast<uint32_t>(yb), white);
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
		const uint32_t colour = engine::color_from_rgb(0xff, 0xff, 0xff);
		box.left() = x1;
		box.top() = y1;
		box.right() = x2;
		box.bottom() = y2;
		engine::surface_draw_frame_rect(target, box, colour, colour);
	}
	engine::surface_set_clip(target, clip);
}

void navigator_toggle(MapView self) {
	self.shown() = self.shown() == self.territory() ? self.terrain() : self.territory();
	const auto jgl_of_drawn = [&] { return jgl_of(self.drawn()); };
	const gaddr<uint16_t> to = jgl_of_drawn() ? jgl_of_drawn().bits16() : nullptr;
	const JglSurface shown = jgl_of(*self.shown());
	const gaddr<uint16_t> from = shown ? shown.bits16() : nullptr;
	const uint32_t w = jgl_of_drawn() ? jgl_of_drawn().width() : 0;
	const uint32_t h = jgl_of_drawn() ? jgl_of_drawn().height() : 0;
	// Each pixel drawn (lit, not 0) takes the shown surface's. The original
	// counts down from w * h before it tests the count, as a do-while: its
	// surfaces are the view's, which its lay-out made at its size
	// (map_view_make_surfaces), so the count is never 0.
	uint32_t n = h * w;
	int32_t at = 0;
	do {
		if (auto pixel = deref(to.plus(at)); pixel) pixel = deref(from.plus(at)).get();
		at += 1;
	} while (--n);
}

void rect_deflate(UiRect rect, int32_t dx, int32_t dy) {
	rect.left() += dx;
	rect.right() -= dx;
	rect.top() += dy;
	rect.bottom() -= dy;
}

} // namespace civ3::ui

