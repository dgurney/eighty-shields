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
