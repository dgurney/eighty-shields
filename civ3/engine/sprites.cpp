// Sprites and the FLC player's drawing state.
#include "civ3/crt/runtime.h"
#include "civ3/engine/drawing.h"
#include "civ3/guest/override.h"
#include <cstring>

CIV3_HAND_WRITTEN(sprite_construct);
CIV3_HAND_WRITTEN(sprite_release);
CIV3_HAND_WRITTEN(palette_destruct);
CIV3_HAND_WRITTEN(sprite_create8);
CIV3_HAND_WRITTEN(sprite_draw);
CIV3_HAND_WRITTEN(sprite_draw_keyed);
CIV3_HAND_WRITTEN(sprite_draw_shaded);
CIV3_HAND_WRITTEN(sprite_draw_filtered);
CIV3_HAND_WRITTEN(sprite_from_surface);
CIV3_HAND_WRITTEN(sprite_from_surface_scaled);
CIV3_HAND_WRITTEN(flc_player_release);
CIV3_HAND_WRITTEN(flc_player_decode);
CIV3_HAND_WRITTEN(flc_decode_frame);
CIV3_HAND_WRITTEN(pcx_read);
CIV3_HAND_WRITTEN(surface_release);
CIV3_HAND_WRITTEN(surface_copy_at);
CIV3_HAND_WRITTEN(surface_copy_keyed);
CIV3_HAND_WRITTEN(sprite_capture8);
CIV3_HAND_WRITTEN(sprite_capture_scaled8);
CIV3_HAND_WRITTEN(screen_pixel_format);

namespace {
using civ3::Sprite;
using civ3::Surface;
using civ3::Palette;
using civ3::FlcPlayer;
using civ3::call_method;
using civ3::call_virtual;
using civ3::method_at;
using civ3::virtual_at;
uint32_t jgl(rc::Cpu& c) { return rc::rd32(c.mem, civ3::globals::jgl); }
uint32_t palette(rc::Cpu& c, uint32_t p) { return p ? Palette(c, p).jgl_palette() : 0; }
void dimensions(Sprite s, uint32_t w, uint32_t h) {
	s.trimmed_width() = w; s.width() = w; s.trimmed_height() = h; s.height() = h;
	s.origin_x() = 0; s.origin_y() = 0;
}
uint32_t deferred(rc::Cpu& c, Sprite s, uint32_t dest, uint32_t x, uint32_t y, uint32_t mode, bool keyed,
                  uint32_t depth) {
	const uint32_t temp = civ3::globals::sprite_temporary_surface;
	const uint32_t result = method_at(c, depth, civ3_pcx_read, temp, {s.path().get(), 0, 10, 0xec, 0});
	if (result) return result;
	const uint32_t copied = keyed ? method_at(c, depth, civ3_surface_copy_keyed, temp, {dest, x, y, mode})
	                              : method_at(c, depth, civ3_surface_copy_at, temp, {dest, x, y});
	method_at(c, depth, civ3_surface_release, temp);
	return copied;
}
uint32_t simple_draw(rc::Cpu& c, Sprite s, Surface dest, uint32_t x, uint32_t y, uint32_t mode,
                     uint32_t pal, uint32_t slot) {
	if (s.path().get()) return 0x18;
	if (!dest) return 0x10;
	if (!s.jgl_sprite() || !dest.jgl_surface()) return 7;
	const uint32_t dx = static_cast<uint32_t>(s.origin_x()) + x, dy = static_cast<uint32_t>(s.origin_y()) + y;
	if (slot == 0x5c) return call_virtual(c, s.jgl_sprite(), slot, {dest.jgl_surface(), dx, dy, palette(c, pal)});
	return call_virtual(c, s.jgl_sprite(), slot, {dest.jgl_surface(), dx, dy, mode, palette(c, pal)});
}
uint32_t scaled_origin(int32_t origin, uint32_t numerator, uint32_t denominator) {
	return static_cast<uint32_t>(static_cast<int32_t>(static_cast<uint32_t>(origin) * numerator) /
	                             static_cast<int32_t>(denominator));
}
uint32_t scaled_draw(rc::Cpu& c, Sprite s, uint32_t dest, uint32_t x, uint32_t y, uint32_t mode,
                     uint32_t sx, uint32_t sy, uint32_t den, uint32_t pal, rc::HostFn method) {
	const uint32_t oldx = c.esp - 4, oldy = c.esp - 8, oldden = c.esp - 12;
	virtual_at(c, 0x1c, jgl(c), 0xa0, {oldx, oldy, oldden});
	virtual_at(c, 0x1c, jgl(c), 0x9c, {sx, sy, den});
	const int32_t ox = s.origin_x(), oy = s.origin_y();
	s.origin_x() = scaled_origin(ox, sx, den);
	s.origin_y() = scaled_origin(oy, sy, den);
	const uint32_t result = method_at(c, 0x1c, method, s.addr, {dest, x, y, mode, pal});
	s.origin_x() = ox; s.origin_y() = oy;
	virtual_at(c, 0x1c, jgl(c), 0x9c, {rc::rd32(c.mem, oldx), rc::rd32(c.mem, oldy), rc::rd32(c.mem, oldden)});
	return result;
}
}

CIV3_THISCALL(sprite_construct, 0) {
	const Sprite s(c, c.ecx);
	s.vtable() = civ3::globals::sprite_vtable;
	s.jgl_sprite() = 0; s.path() = nullptr; s.palette() = nullptr;
	dimensions(s, 0, 0);
	return s.addr;
}
CIV3_THISCALL(sprite_destruct, 0) {
	const Sprite s(c, c.ecx);
	s.vtable() = civ3::globals::sprite_vtable;
	return call_method(c, civ3_sprite_release, s.addr);
}
// The vector deleting destructor (slot 0): with the flags' bit 1 an array
// of sprites, its count in the dword before it, destroyed by the iterator,
// else the one sprite; then the block freed where bit 0 asks.
CIV3_THISCALL(sprite_vector_delete, 1) {
	const uint32_t self = c.ecx, flags = A(0);
	uint32_t block = self;
	if (flags & 2) {
		block = self - 4;
		civ3::direct<civ3::crt::eh_vector_destructor_iterator>(c, civ3::gaddr<void>(self), uint32_t{sizeof(civ3::SpriteLayout)},
		                                                     static_cast<int32_t>(rc::rd32(c.mem, block)),
		                                                     civ3::entries::sprite_destruct);
	} else {
		const Sprite s(c, self);
		s.vtable() = civ3::globals::sprite_vtable;
		call_method(c, civ3_sprite_release, s.addr);
	}
	if (flags & 1) civ3::direct<civ3::crt::operator_delete>(c, civ3::gaddr<void>(block));
	return block;
}
CIV3_THISCALL(sprite_release, 0) {
	const Sprite s(c, c.ecx);
	if (!jgl(c)) return c.eax;
	if (s.jgl_sprite()) call_virtual(c, jgl(c), 0x94, {s.jgl_sprite()});
	if (s.path().get()) {
		civ3::direct<civ3::crt::free>(c, s.path().get());
		s.path() = nullptr;
	}
	if (const uint32_t p = s.palette().get()) {
		call_method(c, civ3_palette_destruct, p);
		civ3::direct<civ3::crt::operator_delete>(c, p);
		s.palette() = nullptr;
	}
	dimensions(s, 0, 0);
	return c.eax;
}
CIV3_THISCALL(sprite_defer_file, 3) {
	const Sprite s(c, c.ecx);
	const uint32_t path = A(0), w = A(1), h = A(2);
	if (!path) return 0x10;
	call_method(c, civ3_sprite_release, s.addr);
	const uint32_t bytes = static_cast<uint32_t>(std::strlen(reinterpret_cast<const char*>(c.mem + path))) + 1;
	const uint32_t name = civ3::direct<civ3::crt::malloc>(c, bytes).addr;
	s.path().set(name);
	if (!name) return 4;
	civ3::guest_copy(c.mem, name, c.mem + path, bytes);
	dimensions(s, w, h);
	return 0;
}
CIV3_THISCALL(sprite_from_surface, 7) {
	const uint32_t self = c.ecx;
	const Surface source(c, A(0));
	uint32_t w = A(3);
	const uint32_t a1=A(1), a2=A(2), a4=A(4), a5=A(5), a6=A(6);
	if (!source) return 0x10;
	if (!source.jgl_surface()) return 7;
	const civ3::PixelFormat format(c, call_virtual(c, source.jgl_surface(), 0xe4));
	if (format.bits() != 8) return 0;
	if (static_cast<int32_t>(w) > 1 && (w & 1)) --w;
	return call_method(c, civ3_sprite_capture8, self, {source.addr, a1, a2, w, a4, a5, a6});
}
CIV3_THISCALL(sprite_from_surface_scaled, 10) {
	const uint32_t self = c.ecx;
	const Surface source(c, A(0));
	uint32_t w = A(3);
	const uint32_t a1=A(1), a2=A(2), a4=A(4), a5=A(5), a6=A(6), a7=A(7), a8=A(8), a9=A(9);
	if (!source) return 0x10;
	if (!source.jgl_surface()) return 7;
	const civ3::PixelFormat format(c, call_virtual(c, source.jgl_surface(), 0xe4));
	if (format.bits() != 8) return 0;
	if (static_cast<int32_t>(w) > 1 && (w & 1)) --w;
	return call_method(c, civ3_sprite_capture_scaled8, self, {source.addr, a1, a2, w, a4, a5, a6, a7, a8, a9});
}
CIV3_THISCALL(sprite_copy_surface, 7) {
	const Sprite s(c, c.ecx); const Surface source(c, A(0));
	const uint32_t a1=A(1),a2=A(2),a3=A(3),a4=A(4),a5=A(5),a6=A(6);
	call_method(c, civ3_sprite_from_surface, s.addr, {source.addr,a1,a2,a3,a4,a5,a6});
	s.palette() = source.own_palette(); source.own_palette() = nullptr;
	return c.eax;
}
CIV3_THISCALL(sprite_copy_surface_scaled, 10) {
	const Sprite s(c, c.ecx); const Surface source(c, A(0));
	const uint32_t a1=A(1),a2=A(2),a3=A(3),a4=A(4),a5=A(5),a6=A(6),a7=A(7),a8=A(8),a9=A(9);
	call_method(c, civ3_sprite_from_surface_scaled, s.addr, {source.addr,a1,a2,a3,a4,a5,a6,a7,a8,a9});
	s.palette() = source.own_palette(); source.own_palette() = nullptr;
	return c.eax;
}
CIV3_THISCALL(sprite_draw_direct, 4) {
	return simple_draw(c, Sprite(c,c.ecx), Surface(c,A(0)), A(1), A(2), 0, A(3), 0x5c);
}
CIV3_THISCALL(sprite_draw_shaded, 5) {
	return simple_draw(c, Sprite(c,c.ecx), Surface(c,A(0)), A(1), A(2), A(3), A(4), 0x7c);
}
CIV3_THISCALL(sprite_draw_filtered, 5) {
	return simple_draw(c, Sprite(c,c.ecx), Surface(c,A(0)), A(1), A(2), A(3), A(4), 0x84);
}
CIV3_THISCALL(sprite_draw_keyed, 5) {
	const Sprite s(c,c.ecx); const Surface dest(c,A(0));
	const uint32_t x=A(1),y=A(2),mode=A(3),pal=A(4);
	if (s.path().get()) return deferred(c,s,dest.addr,x,y,mode,true,4);
	if (!dest) return 0x10;
	if (!s.jgl_sprite() || !dest.jgl_surface()) return 7;
	return call_virtual(c,s.jgl_sprite(),0x74,{dest.jgl_surface(),static_cast<uint32_t>(s.origin_x())+x,
	                                        static_cast<uint32_t>(s.origin_y())+y,mode,palette(c,pal)});
}
CIV3_THISCALL(sprite_draw_keyed_scaled, 8) {
	return scaled_draw(c,Sprite(c,c.ecx),A(0),A(1),A(2),A(3),A(4),A(5),A(6),A(7),civ3_sprite_draw_keyed);
}
CIV3_THISCALL(sprite_draw_shaded_scaled, 8) {
	return scaled_draw(c,Sprite(c,c.ecx),A(0),A(1),A(2),A(3),A(4),A(5),A(6),A(7),civ3_sprite_draw_shaded);
}
CIV3_THISCALL(sprite_draw_filtered_scaled, 8) {
	return scaled_draw(c,Sprite(c,c.ecx),A(0),A(1),A(2),A(3),A(4),A(5),A(6),A(7),civ3_sprite_draw_filtered);
}
// jgl's sprite slot 0x50 (jgl/sprite_blit_more.cpp): the sprite onto `onto`
// through the alpha sprite, lightened by `under`'s pixels.
CIV3_THISCALL(sprite_draw_for_hud, 6) {
	const Sprite s(c,c.ecx), alpha(c,A(0)); const Surface under(c,A(1)), onto(c,A(2));
	if (!under || !alpha) return 0x10;
	if (!s.jgl_sprite() || !under.jgl_surface() || !alpha.jgl_sprite() || !onto.jgl_surface()) return 7;
	return call_virtual(c,s.jgl_sprite(),0x50,{alpha.jgl_sprite(),under.jgl_surface(),onto.jgl_surface(),A(3),A(4),palette(c,A(5))});
}
// jgl's sprite slot 0x58 (jgl/sprite_blit_more.cpp): the sprite onto `dest`,
// blended with its pixels through the `mask` sprite (main_gui.cpp's player
// list passes its images 9 and 10, and the form's surface).
CIV3_THISCALL(sprite_draw_masked, 5) {
	const Sprite s(c,c.ecx), mask(c,A(0)); const Surface dest(c,A(1));
	if (!mask || !dest) return 0x10;
	if (!s.jgl_sprite() || !dest.jgl_surface() || !mask.jgl_sprite()) return 7;
	return call_virtual(c,s.jgl_sprite(),0x58,{mask.jgl_sprite(),dest.jgl_surface(),A(2),A(3),palette(c,A(4))});
}
// jgl's sprite slot 0x8c: the sprite onto `onto`, its shades of what is
// under it, `under`'s pixels where `onto` has its key colour.
CIV3_THISCALL(sprite_draw_blended, 6) {
	const Sprite s(c,c.ecx); const Surface under(c,A(0)),onto(c,A(1));
	if (s.path().get()) return 0x18;
	if (!under || !onto) return 0x10;
	if (!s.jgl_sprite() || !onto.jgl_surface() || !under.jgl_surface()) return 7;
	return call_virtual(c,s.jgl_sprite(),0x8c,{under.jgl_surface(),onto.jgl_surface(),static_cast<uint32_t>(s.origin_x())+A(2),
	                                       static_cast<uint32_t>(s.origin_y())+A(3),A(4),palette(c,A(5))});
}
CIV3_THISCALL(sprite_draw_tinted, 6) {
	const Sprite s(c,c.ecx); const Surface dest(c,A(0));
	if (s.path().get()) return 0x18;
	if (!dest) return 0x10;
	if (!s.jgl_sprite() || !dest.jgl_surface()) return 7;
	return call_virtual(c,s.jgl_sprite(),0x94,{dest.jgl_surface(),static_cast<uint32_t>(s.origin_x())+A(1),
	                                       static_cast<uint32_t>(s.origin_y())+A(2),A(3),palette(c,A(4)),A(5)});
}
CIV3_THISCALL(sprite_copy, 1) {
	const Sprite s(c,c.ecx), source(c,A(0));
	if (!source.jgl_sprite()) return c.eax;
	call_method(c,civ3_sprite_release,s.addr);
	s.path()=source.path(); s.trimmed_width()=source.trimmed_width(); s.trimmed_height()=source.trimmed_height();
	s.width()=source.width(); s.height()=source.height(); s.origin_x()=source.origin_x(); s.origin_y()=source.origin_y(); s.flags()=source.flags();
	s.jgl_sprite()=call_virtual(c,jgl(c),0x80,{s.addr+4,s.flags()});
	call_virtual(c,s.jgl_sprite(),0x18,{0xff});
	return call_virtual(c,s.jgl_sprite(),0xc,{source.jgl_sprite()});
}
CIV3_THISCALL(sprite_create8, 2) {
	const Sprite s(c,c.ecx); const uint32_t w=A(0),h=A(1);
	call_method(c,civ3_sprite_release,s.addr);
	s.jgl_sprite()=call_virtual(c,jgl(c),0x80,{s.addr ? s.addr+4 : 0,1});
	call_virtual(c,s.jgl_sprite(),0x18,{0xff});
	const uint32_t result=call_virtual(c,s.jgl_sprite(),4,{0,w,h,8,1,rc::rd32(c.mem,civ3::globals::palette_primary_jgl_palette)});
	if (!result) dimensions(s,w,h);
	return result;
}
CIV3_THISCALL(sprite_create_screen, 2) {
	const Sprite s(c,c.ecx); const uint32_t w=A(0),h=A(1);
	call_method(c,civ3_sprite_release,s.addr);
	s.jgl_sprite()=call_virtual(c,jgl(c),0x80,{s.addr ? s.addr+4 : 0,1});
	call_virtual(c,s.jgl_sprite(),0x18,{0xff});
	const uint32_t fmt=civ3::call(c,civ3_screen_pixel_format);
	const uint32_t result=call_virtual(c,s.jgl_sprite(),4,{0,w,h,rc::rd32(c.mem,fmt),1,rc::rd32(c.mem,civ3::globals::palette_primary_jgl_palette)});
	// This variant reverses the success test of create8 in the original.
	if (result) dimensions(s,w,h);
	return 0;
}
CIV3_THISCALL(flc_player_construct, 0) {
	const FlcPlayer p(c,c.ecx);
	call_method(c,civ3_sprite_construct,p.addr+FlcPlayer::sprite_at);
	p.vtable()=civ3::globals::flc_player_vtable;
	p.flc()=nullptr; p.cache()=0; p.chunk()=nullptr; p.frame()=0; p.direction()=-1;
	return p.addr;
}
CIV3_THISCALL(flc_player_release, 0) {
	const FlcPlayer p(c,c.ecx);
	p.flc()=nullptr; p.chunk()=nullptr; p.frame()=0; p.direction()=-1;
	if (p.cache()) {call_virtual(c,p.cache(),0,{3}); p.cache()=0;}
	return call_method(c,civ3_sprite_release,p.addr+FlcPlayer::sprite_at);
}
CIV3_THISCALL(flc_player_sprite, 0) {
	const FlcPlayer p(c,c.ecx);
	return p.flc().get() ? p.addr+FlcPlayer::sprite_at : 0;
}
CIV3_THISCALL(flc_player_decode, 3) {
	const FlcPlayer p(c,c.ecx);
	return p.flc().get() ? call_method(c,civ3_flc_decode_frame,p.flc().get(),{A(0),A(1),p.addr,A(2)}) : 0;
}

CIV3_THISCALL(sprite_draw, 4) {
	const Sprite s(c,c.ecx); const Surface dest(c,A(0));
	const uint32_t x=A(1),y=A(2),pal=A(3);
	if (s.path().get()) return deferred(c,s,dest.addr,x,y,0,false,0x14);
	if (!dest) return 0x10;
	if (!s.jgl_sprite() || !dest.jgl_surface()) return 7;
	const uint32_t sx=c.esp-12,sy=c.esp-4,den=c.esp-8;
	virtual_at(c,0x18,jgl(c),0xa0,{sx,sy,den});
	return virtual_at(c,0x18,s.jgl_sprite(),0x44,{dest.jgl_surface(),
	              scaled_origin(s.origin_x(),rc::rd32(c.mem,sx),rc::rd32(c.mem,den))+x,
	              scaled_origin(s.origin_y(),rc::rd32(c.mem,sy),rc::rd32(c.mem,den))+y,palette(c,pal)});
}
CIV3_THISCALL(sprite_draw_scaled, 7) {
	const Sprite s(c,c.ecx); const Surface dest(c,A(0));
	const uint32_t x=A(1),y=A(2),sx=A(3),sy=A(4),den=A(5),pal=A(6);
	if (!dest) return 0x10;
	if (!s.jgl_sprite() || !dest.jgl_surface()) return 7;
	if (s.path().get()) return deferred(c,s,dest.addr,x,y,0,false,0x14);
	const uint32_t oldx=c.esp-4,oldy=c.esp-12,oldden=c.esp-8;
	virtual_at(c,0x1c,jgl(c),0xa0,{oldx,oldy,oldden});
	virtual_at(c,0x1c,jgl(c),0x9c,{sx,sy,den});
	virtual_at(c,0x1c,s.jgl_sprite(),0x44,{dest.jgl_surface(),scaled_origin(s.origin_x(),sx,den)+x,
	                                  scaled_origin(s.origin_y(),sy,den)+y,palette(c,pal)});
	virtual_at(c,0x1c,jgl(c),0x9c,{rc::rd32(c.mem,oldx),rc::rd32(c.mem,oldy),rc::rd32(c.mem,oldden)});
	return 0;
}
CIV3_THISCALL(sprite_draw_blended_scaled, 9) {
	const Sprite s(c,c.ecx); const Surface under(c,A(0)),onto(c,A(1));
	const uint32_t x=A(2),y=A(3),sx=A(4),sy=A(5),den=A(6),mode=A(7),pal=A(8);
	if (!under) return 0x10;
	if (!s.jgl_sprite() || !under.jgl_surface()) return 7;
	const uint32_t oldx=c.esp-4,oldy=c.esp-8,oldden=c.esp-12;
	const int32_t ox=s.origin_x(),oy=s.origin_y();
	virtual_at(c,0x24,jgl(c),0xa0,{oldx,oldy,oldden});
	virtual_at(c,0x24,jgl(c),0x9c,{sx,sy,den});
	s.origin_x()=scaled_origin(ox,sx,den); s.origin_y()=scaled_origin(oy,sy,den);
	const uint32_t result=virtual_at(c,0x24,s.jgl_sprite(),0x88,{under.jgl_surface(),onto.jgl_surface(),
	                       static_cast<uint32_t>(s.origin_x())+x,static_cast<uint32_t>(s.origin_y())+y,sx,sy,den,mode,palette(c,pal)});
	s.origin_x()=ox; s.origin_y()=oy;
	virtual_at(c,0x24,jgl(c),0x9c,{rc::rd32(c.mem,oldx),rc::rd32(c.mem,oldy),rc::rd32(c.mem,oldden)});
	return result;
}
CIV3_THISCALL(flc_player_attach, 2) {
	const FlcPlayer p(c,c.ecx); const civ3::Flc flc(c,A(0)); const uint32_t cache=A(1);
	if (!flc) return 0x10;
	if (!flc.data().get()) return 7;
	call_method(c,civ3_flc_player_release,p.addr);
	p.flc()=flc;
	const civ3::FlcHeader header=*flc.header();
	const uint32_t result=call_method(c,civ3_sprite_create8,p.addr+FlcPlayer::sprite_at,{header.width(),header.height()});
	if (result) {call_method(c,civ3_flc_player_release,p.addr);return result;}
	const Sprite main=p.sprite();
	main.origin_x()=header.left(); main.origin_y()=header.top(); main.width()=header.sprite_width(); main.height()=header.sprite_height();
	const uint32_t pal=flc.palette().get() ? flc.palette().get() : rc::rd32(c.mem,civ3::globals::default_palette);
	if (main.jgl_sprite() && pal) call_virtual(c,main.jgl_sprite(),0x10,{Palette(c,pal).jgl_palette()});
	if (cache) {
		const uint32_t count=header.directions();
		const uint32_t block=civ3::direct<civ3::crt::operator_new>(c,count*Sprite::size+4).addr;
		p.cache()=block ? block+4 : 0;
		if (block) {
			rc::wr32(c.mem,block,count);
			civ3::direct<civ3::crt::eh_vector_constructor_iterator>(c,civ3::gaddr<void>{block+4},Sprite::size,count,
				civ3::entries::sprite_construct,civ3::entries::sprite_destruct);
			const uint32_t mask=header.direction_mask();
			for (uint32_t i=0;i<header.directions();++i) {
				if (mask && !(mask & (1u<<(i&31)))) continue;
				const Sprite frame(c,p.cache()+i*Sprite::size);
				const uint32_t made=call_method(c,civ3_sprite_create8,frame.addr,{header.width(),header.height()});
				if (made) {call_method(c,civ3_flc_player_release,p.addr);return made;}
				frame.origin_x()=header.left(); frame.origin_y()=header.top(); frame.width()=header.sprite_width(); frame.height()=header.sprite_height();
				if (!call_method(c,civ3_flc_player_decode,p.addr,{i,0xffffffff,frame.addr})) return 1;
			}
		}
	}
	return !call_method(c,civ3_flc_player_decode,p.addr,{0,0xffffffff,0});
}
