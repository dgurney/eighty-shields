// The advisors' map view's tint of its land (0x00578c30), which its refresh
// (map_view_refresh) asks for each tile of a colour.

#include "civ3/engine/pcx.h"
#include "civ3/game/map.h"
#include "civ3/override.h"

CIV3_HAND_WRITTEN(map_tile);

namespace {

namespace globals = civ3::globals;

// The view's picture (its 0x1c) and the target's (its 0x4): images whose slot
// 0x1c gives the address of the pixel at (x, y), 16 bits each.
constexpr uint32_t source_at = 0x1c, target_at = 0x4, pixel_slot = 0x1c;
// A tile's record of the view: its x and y (16 bits each) and its points, a
// vector of pointers to (x, y) pairs of 16 bits.
constexpr uint32_t points_first = 0x8, points_last = 0xc;

} // namespace

// map_view_tint_land(target, tile, colour): where `tile` is land, each of its
// points' pixels on the target three parts `colour` and one part the view's
// pixel there, a channel at a time in the screen's format (RGB565 or 555,
// which jgl is asked anew for each, five times a point, as the original).
// An image that is null gives a null pixel, as the original's.
CIV3_THISCALL(map_view_tint_land, 3) {
	const uint32_t self = c.ecx, target = A(0), tile = A(1);
	const int32_t colour = static_cast<int32_t>(A(2));
	constexpr uint32_t depth = 0x30;
	const auto rgb565 = [&] {
		return civ3::virtual_at(c, depth, rc::rd32(c.mem, globals::jgl), civ3::jgl_object::is_rgb565) == 1;
	};
	const auto pixel = [&](uint32_t image, uint32_t point) {
		if (!image) return 0u;
		return civ3::virtual_at(c, depth, image, pixel_slot, {rc::rd16(c.mem, point), rc::rd16(c.mem, point + 2)});
	};
	for (uint32_t at = rc::rd32(c.mem, tile + points_first); at != rc::rd32(c.mem, tile + points_last); at += 4) {
		const uint32_t point = rc::rd32(c.mem, at);
		const uint32_t from = pixel(rc::rd32(c.mem, self + source_at), point);
		const uint32_t to = pixel(rc::rd32(c.mem, target + target_at), point);
		const civ3::Map map = civ3::the_map(c);
		const uint32_t index =
			(static_cast<uint32_t>(map.width() >> 1) * rc::rd16(c.mem, tile + 2) + (rc::rd16(c.mem, tile) >> 1u)) & 0xffff;
		const civ3::Tile t = civ3::direct_at<civ3::map::tile>(c, depth, map, static_cast<int32_t>(index));
		if (static_cast<uint8_t>(civ3::virtual_at(c, depth, t.addr, civ3::Tile::is_water))) continue;
		const int32_t src = rc::rd16(c.mem, from);
		const int32_t green_src = rgb565() ? (src >> 3) & 0xfc : (src >> 2) & 0xf8;
		const int32_t green = rgb565() ? (colour >> 3) & 0xfc : (colour >> 2) & 0xf8;
		const uint8_t red_src = static_cast<uint8_t>(rgb565() ? src >> 8 : src >> 7);
		const uint8_t red_colour = static_cast<uint8_t>(rgb565() ? static_cast<uint32_t>(colour) >> 8 : colour >> 7);
		const uint32_t red = static_cast<uint32_t>(((red_colour & 0xf8) * 3 + (red_src & 0xf8)) >> 2);
		uint32_t g = static_cast<uint32_t>((green * 3 + green_src) >> 2) & 0xff;
		uint32_t r;
		if (rgb565()) {
			r = ((red & 0xff) >> 3) << 6;
			g >>= 2;
		} else {
			r = ((red & 0xff) >> 3) << 5;
			g >>= 3;
		}
		const uint32_t blue_colour = static_cast<uint8_t>(colour << 3), blue_src = static_cast<uint8_t>(src << 3);
		const uint32_t blue = (((blue_colour * 3 + blue_src) >> 2) & 0xff) >> 3;
		rc::wr16(c.mem, to, static_cast<uint16_t>(((r | g) << 5) | blue));
	}
	return c.eax;
}

namespace {

// The minimap's colours of the 14 terrains (Tile::terrain_type), in RGB565
// and RGB555, the top bit set.
constexpr uint32_t terrain_colors[14][2] = {
	{0x8000f7b7, 0x80007bd7}, {0x8000d56a, 0x80006aaa}, {0x80008ca6, 0x80004646}, {0x8000df5d, 0x80006fbd},
	{0x800061a2, 0x800030c2}, {0x80003326, 0x80001986}, {0x8000ce59, 0x80006739}, {0x80004bc6, 0x800025e6},
	{0x80001ae0, 0x80000d60}, {0x800063cb, 0x800031eb}, {0x80006801, 0x80003401}, {0x80002515, 0x80001295},
	{0x80001c11, 0x80000e11}, {0x8000026b, 0x8000012b},
};

} // namespace

CIV3_HAND_WRITTEN(map_wrap_x);
CIV3_HAND_WRITTEN(map_wrap_y);
CIV3_HAND_WRITTEN(map_minimap_tile);
CIV3_HAND_WRITTEN(color_red_byte);
CIV3_HAND_WRITTEN(color_green_byte);
CIV3_RECOMPILED(color_from_rgb);

// minimap_draw(image, width, height): the map drawn on `image` (its picture at
// its 0x4, whose slot 0x1c(0, 0) gives its first pixel), `width` by `height`:
// each point the map's tile there (map_minimap_tile) and, where it is on the
// map, a pixel of the four tiles about it (each the terrain's colour, or off
// the map black where the map does not wrap, else white) blended by the
// point's remainders, a channel at a time, clamped to a byte. The pixels go
// one after another; a point off the map writes none. The remainder of x goes
// in the image's argument slot and that of y, the tile and the point's count
// in the original's locals (0x34, 0x30, 0x2c below the entry esp).
CIV3_CDECL(minimap_draw) {
	constexpr uint32_t depth = 0x44;
	const int32_t width = static_cast<int32_t>(A(1)), height = static_cast<int32_t>(A(2));
	const uint32_t rem_x = c.esp + 4, rem_y = c.esp - 0x34, tx = c.esp - 0x30, ty = c.esp - 0x2c;
	const uint32_t d = static_cast<uint32_t>(width) * static_cast<uint32_t>(height) * 2;
	const uint32_t image = rc::rd32(c.mem, A(0) + 4);
	uint32_t pixel = image ? civ3::virtual_at(c, depth - 4, image, pixel_slot, {0, 0}) : 0;
	const civ3::Map map = civ3::the_map(c);
	const auto rd = [&](uint32_t at) { return rc::rd32(c.mem, at); };
	const auto wr = [&](uint32_t at, uint32_t v) { rc::wr32(c.mem, at, v); };
	const auto rgb565 = [&] {
		return civ3::virtual_at(c, depth, rc::rd32(c.mem, globals::jgl), civ3::jgl_object::is_rgb565) == 1;
	};
	for (int32_t y = 0; y < height; ++y) {
		for (int32_t x = 0; x < width; ++x) {
			if (civ3::call_at(c, depth, civ3_map_minimap_tile, {static_cast<uint32_t>(x), static_cast<uint32_t>(y), tx, ty,
			                                                   static_cast<uint32_t>(width), static_cast<uint32_t>(height), rem_x, rem_y}))
				continue;
			const uint32_t half = d >> 1;
			if (rd(rem_x) < half) {
				wr(tx, rd(tx) - 1);
				wr(ty, rd(ty) + 1);
				wr(rem_x, rd(rem_x) + half);
			} else {
				wr(rem_x, rd(rem_x) - half);
			}
			if (rd(rem_y) < half) {
				wr(tx, rd(tx) - 1);
				wr(ty, rd(ty) - 1);
				wr(rem_y, rd(rem_y) + half);
			} else {
				wr(rem_y, rd(rem_y) - half);
			}
			uint32_t red = 0, green = 0, blue = 0;
			for (uint32_t k = 0; k < 4; ++k) {
				const int32_t mx = civ3::direct_at<civ3::map::wrap_x>(c, depth, map, static_cast<int32_t>(((k + 1) >> 1) + rd(tx)));
				const uint32_t right = k & 1, below = k >> 1;
				const int32_t my = civ3::direct_at<civ3::map::wrap_y>(c, depth, map, static_cast<int32_t>(below - right + rd(ty)));
				uint32_t color;
				if (mx < 0 || mx >= map.width() || my < 0 || my >= map.height()) {
					if ((map.wrap_flags() & 3) == 0) {
						rgb565();
						color = 0x80000000;
					} else {
						color = rgb565() ? 0x8000ffff : 0x80007fff;
					}
				} else {
					const uint32_t index =
						(static_cast<uint32_t>(map.width() >> 1) * static_cast<uint32_t>(my) + ((static_cast<uint32_t>(mx) >> 1) & 0x7fff)) & 0xffff;
					const civ3::Tile t = civ3::direct_at<civ3::map::tile>(c, depth, map, static_cast<int32_t>(index));
					const uint32_t terrain = civ3::virtual_at(c, depth, t.addr, civ3::Tile::terrain_type);
					if (terrain < 14) color = terrain_colors[terrain][rgb565() ? 0 : 1];
					else color = civ3::call_at(c, depth, civ3_color_from_rgb, {0, 0, 0});
				}
				const auto share = [&](uint32_t v) {
					const uint32_t wx = right ? rd(rem_x) : d - rd(rem_x), wy = below ? rd(rem_y) : d - rd(rem_y);
					return v * wx / d * wy / d;
				};
				red += share(civ3::call_at(c, depth, civ3_color_red_byte, {color}) & 0xff);
				green += share(civ3::call_at(c, depth, civ3_color_green_byte, {color}) & 0xff);
				blue += share(static_cast<uint8_t>(color << 3));
			}
			const auto clamp = [](uint32_t v) { return v > 0xff ? 0xffu : v; };
			const uint32_t packed = civ3::call_at(c, depth, civ3_color_from_rgb, {clamp(red), clamp(green), clamp(blue)});
			rc::wr16(c.mem, pixel, static_cast<uint16_t>(packed));
			pixel += 2;
		}
	}
	return c.eax;
}
