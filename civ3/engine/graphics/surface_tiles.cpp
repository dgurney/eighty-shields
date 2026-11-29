// Pattern tiling with the original's clipping and phase.
#include "civ3/guest/frame.h"
#include "civ3/engine/state.h"
#include "civ3/engine/drawing.h"
#include "civ3/engine/sprites.h"
#include "civ3/guest/override.h"
#include "platform/rect.h"

namespace {
using civ3::Surface;
using civ3::Sprite;
using civ3::Clip;

platform::Rect read(Clip r) { return {r.left(),r.top(),r.right(),r.bottom()}; }
void write(Clip r, platform::Rect value) {
	r.left()=value.left;r.top()=value.top;r.right()=value.right;r.bottom()=value.bottom;
}

uint32_t tile(Surface dest, Surface source, int32_t ox, int32_t oy, int32_t x, int32_t y, int32_t width, int32_t height, uint32_t key, bool masked, bool sprite) {
	if (!dest.jgl_surface()) return 7;
	if (sprite) {
		const civ3::JglObject jgl = *civ3::the_jgl();
		if (jgl) jgl.set_sprite_scale(1, 1, 1);
	}

	civ3::storage_t<Clip> area_storage{};
	civ3::storage_t<Clip> old_storage{};
	const Clip old = civ3::local_view<Clip>(old_storage), area = civ3::local_view<Clip>(area_storage);
	civ3::drawing_surface(dest).get_clip(old);
	const int32_t right=x+width,bottom=y+height;
	const platform::Rect r=platform::Rect{x,y,right,bottom}.intersect(read(old));
	write(area,r);
	if (r.empty()) return 0;
	civ3::engine::surface_set_clip(dest, area);
	int32_t sw,sh;
	if (sprite) {
		const Sprite s = source.as<Sprite>();sw=s.width();sh=s.height();
	} else {
		const Surface s = source;
		sw=s.jgl_surface()?civ3::drawing_surface(s).width():0;
		sh=s.jgl_surface()?civ3::drawing_surface(s).height():0;
	}
	// A zero-size pattern leaves the narrowed clip installed in the original.
	if (!sw||!sh) return 0;
	int32_t columns=width/sw,rows=height/sh;
	if (columns * sw<width) ++columns;
	if (rows * sh<height) ++rows;
	const int32_t first_x=x-ox%sw;
	int32_t cy=y-oy%sh;
	if (columns * sw+first_x<right) ++columns;
	if (rows * sh+cy<bottom) ++rows;
	for (int32_t row=0;row<rows;++row,cy+=sh) {
		int32_t cx=first_x;
		for (int32_t col=0;col<columns;++col,cx+=sw) {
			if (sprite) civ3::engine::sprite_draw(source.as<civ3::Sprite>(), dest, static_cast<uint32_t>(cx), static_cast<uint32_t>(cy), civ3::Palette(0));
			else if (masked) civ3::drawing_surface(source).copy_masked_area(civ3::drawing_surface(dest), 0, 0, cx, cy, sw, sh, key);
			else civ3::engine::surface_copy_area(source, dest, 0, 0, static_cast<uint32_t>(cx), static_cast<uint32_t>(cy), static_cast<uint32_t>(sw), static_cast<uint32_t>(sh));
		}
	}
	civ3::engine::surface_set_clip(dest, old);
	return 0;
}
}
uint32_t civ3::engine::surface_tile_masked(Surface self, Surface source, uint32_t origin_x, uint32_t origin_y, uint32_t x, uint32_t y, uint32_t width, uint32_t height, uint32_t key) {
	return tile(self, source, origin_x, origin_y, x, y, width, height, key, true, false);
}
uint32_t civ3::engine::surface_tile(Surface self, Surface source, uint32_t origin_x, uint32_t origin_y, uint32_t x, uint32_t y, uint32_t width, uint32_t height) {
	return tile(self, source, origin_x, origin_y, x, y, width, height, 0, false, false);
}
uint32_t civ3::engine::surface_tile_sprite(Surface self, Sprite source, uint32_t origin_x, uint32_t origin_y, uint32_t x, uint32_t y, uint32_t width, uint32_t height) {
	return tile(self, source.as<Surface>(), origin_x, origin_y, x, y, width, height, 0, false, true);
}
