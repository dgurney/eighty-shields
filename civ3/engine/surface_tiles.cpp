// Pattern tiling with the original's clipping and phase.
#include "civ3/guest/frame.h"
#include "civ3/engine/native/drawing.h"
#include "civ3/engine/native/sprites.h"
#include "civ3/engine/native/surface_tiles.h"
#include "civ3/engine/native/surface_drawing.h"
#include "civ3/engine/drawing.h"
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
uint32_t plus(int32_t a, int32_t b) { return static_cast<uint32_t>(a)+static_cast<uint32_t>(b); }
int32_t times(int32_t a, int32_t b) { return static_cast<int32_t>(static_cast<uint32_t>(a)*static_cast<uint32_t>(b)); }
int32_t add(int32_t a, int32_t b) { return static_cast<int32_t>(plus(a,b)); }

uint32_t tile(rc::Cpu& c, Surface dest, uint32_t source, int32_t ox, int32_t oy, int32_t x, int32_t y,
              int32_t width, int32_t height, uint32_t key, bool masked, bool sprite) {
	if (!dest.jgl_surface()) return 7;
	const uint32_t depth=sprite?0x3c:0x34;
	if (sprite) {
		const civ3::JglObject jgl = *civ3::jgl_object_ptr(c);
		if (jgl) jgl.set_sprite_scale_at(c, depth, 1, 1, 1);
	}
	const civ3::Frame frame(c);
	const Clip old = frame.local<Clip>(16), area = frame.local<Clip>(32);
	civ3::drawing_surface(c, dest).get_clip_at(c, depth, old);
	const int32_t right=add(x,width),bottom=add(y,height);
	const platform::Rect r=platform::Rect{x,y,right,bottom}.intersect(read(old));
	write(area,r);
	if (r.empty()) return 0;
	civ3::direct_at<civ3::engine::surface_set_clip>(c, depth, civ3::Surface(c, dest.addr), civ3::Clip(c, area.addr));
	int32_t sw,sh;
	if (sprite) {
		const Sprite s(c,source);sw=s.width();sh=s.height();
	} else {
		const Surface s(c,source);
		sw=s.jgl_surface()?civ3::drawing_surface(c, s).width_at(c, depth):0;
		sh=s.jgl_surface()?civ3::drawing_surface(c, s).height_at(c, depth):0;
	}
	// A zero-size pattern leaves the narrowed clip installed in the original.
	if (!sw||!sh) return 0;
	int32_t columns=width/sw,rows=height/sh;
	if (times(columns,sw)<width) ++columns;
	if (times(rows,sh)<height) ++rows;
	const int32_t first_x=static_cast<int32_t>(static_cast<uint32_t>(x)-static_cast<uint32_t>(ox%sw));
	int32_t cy=static_cast<int32_t>(static_cast<uint32_t>(y)-static_cast<uint32_t>(oy%sh));
	if (add(times(columns,sw),first_x)<right) ++columns;
	if (add(times(rows,sh),cy)<bottom) ++rows;
	for (int32_t row=0;row<rows;++row,cy=add(cy,sh)) {
		int32_t cx=first_x;
		for (int32_t col=0;col<columns;++col,cx=add(cx,sw)) {
			if (sprite) civ3::direct_at<civ3::engine::sprite_draw>(c, depth, civ3::Sprite(c, source),
				civ3::Surface(c, dest.addr), static_cast<uint32_t>(cx), static_cast<uint32_t>(cy),
				civ3::Palette(c, 0));
			else if (masked) civ3::drawing_surface(c, Surface(c, source)).copy_masked_area_at(c, depth,
				civ3::drawing_surface(c, dest), 0, 0, cx, cy, sw, sh, key);
			else civ3::direct_at<civ3::engine::surface_copy_area>(c, depth, Surface(c, source), dest, 0, 0,
				static_cast<uint32_t>(cx), static_cast<uint32_t>(cy), static_cast<uint32_t>(sw),
				static_cast<uint32_t>(sh));
		}
	}
	civ3::direct_at<civ3::engine::surface_set_clip>(c, depth, civ3::Surface(c, dest.addr), civ3::Clip(c, old.addr));
	return 0;
}
}
uint32_t civ3::engine::surface_tile_masked(rc::Cpu& c, uint32_t self, uint32_t source, uint32_t origin_x, uint32_t origin_y, uint32_t x, uint32_t y, uint32_t width, uint32_t height, uint32_t key) {
	return tile(c,Surface(c,self),source,origin_x,origin_y,x,y,width,height,key,true,false);
}
CIV3_ADAPTER(surface_tile_masked, civ3::engine::surface_tile_masked);
uint32_t civ3::engine::surface_tile(rc::Cpu& c, uint32_t self, uint32_t source, uint32_t origin_x, uint32_t origin_y, uint32_t x, uint32_t y, uint32_t width, uint32_t height) {
	return tile(c,Surface(c,self),source,origin_x,origin_y,x,y,width,height,0,false,false);
}
CIV3_ADAPTER(surface_tile, civ3::engine::surface_tile);
uint32_t civ3::engine::surface_tile_sprite(rc::Cpu& c, uint32_t self, uint32_t source, uint32_t origin_x, uint32_t origin_y, uint32_t x, uint32_t y, uint32_t width, uint32_t height) {
	return tile(c,Surface(c,self),source,origin_x,origin_y,x,y,width,height,0,false,true);
}
CIV3_ADAPTER(surface_tile_sprite, civ3::engine::surface_tile_sprite);
