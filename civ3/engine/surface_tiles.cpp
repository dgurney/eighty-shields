// Pattern tiling with the original's clipping and phase (docs/re/engine-drawing.md).
#include "civ3/engine/drawing.h"
#include "civ3/override.h"
#include "platform/rect.h"

CIV3_HAND_WRITTEN(surface_set_clip);
CIV3_HAND_WRITTEN(surface_copy_area);
CIV3_HAND_WRITTEN(sprite_draw);

namespace {
using civ3::Surface;
using civ3::Sprite;
using civ3::Clip;
using civ3::method_at;
using civ3::virtual_at;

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
		const uint32_t jgl=rc::rd32(c.mem,civ3::globals::jgl);
		if (jgl) virtual_at(c,depth,jgl,0x9c,{1,1,1});
	}
	const Clip old(c,c.esp-16), area(c,c.esp-32);
	virtual_at(c,depth,dest.jgl_surface(),0xc8,{old.addr});
	const int32_t right=add(x,width),bottom=add(y,height);
	const platform::Rect r=platform::Rect{x,y,right,bottom}.intersect(read(old));
	write(area,r);
	if (r.empty()) return 0;
	method_at(c,depth,civ3_surface_set_clip,dest.addr,{area.addr});
	int32_t sw,sh;
	if (sprite) {
		const Sprite s(c,source);sw=s.width();sh=s.height();
	} else {
		const Surface s(c,source);
		sw=s.jgl_surface()?virtual_at(c,depth,s.jgl_surface(),0xd8):0;
		sh=s.jgl_surface()?virtual_at(c,depth,s.jgl_surface(),0xdc):0;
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
			if (sprite) method_at(c,depth,civ3_sprite_draw,source,{dest.addr,static_cast<uint32_t>(cx),static_cast<uint32_t>(cy),0});
			else if (masked) virtual_at(c,depth,Surface(c,source).jgl_surface(),0x38,
				{dest.jgl_surface(),0,0,static_cast<uint32_t>(cx),static_cast<uint32_t>(cy),static_cast<uint32_t>(sw),static_cast<uint32_t>(sh),key});
			else method_at(c,depth,civ3_surface_copy_area,source,
				{dest.addr,0,0,static_cast<uint32_t>(cx),static_cast<uint32_t>(cy),static_cast<uint32_t>(sw),static_cast<uint32_t>(sh)});
		}
	}
	method_at(c,depth,civ3_surface_set_clip,dest.addr,{old.addr});
	return 0;
}
}
CIV3_THISCALL(surface_tile_masked,8) {
	return tile(c,Surface(c,c.ecx),A(0),A(1),A(2),A(3),A(4),A(5),A(6),A(7),true,false);
}
CIV3_THISCALL(surface_tile,7) {
	return tile(c,Surface(c,c.ecx),A(0),A(1),A(2),A(3),A(4),A(5),A(6),0,false,false);
}
CIV3_THISCALL(surface_tile_sprite,7) {
	return tile(c,Surface(c,c.ecx),A(0),A(1),A(2),A(3),A(4),A(5),A(6),0,false,true);
}
