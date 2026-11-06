// The game's line object, using the shared software renderer.
#include "civ3/crt/runtime.h"
#include "civ3/engine/drawing.h"
#include "civ3/override.h"
#include "platform/graphics.h"
#include <cstring>

CIV3_HAND_WRITTEN(opengl_destruct);
CIV3_HAND_WRITTEN(opengl_close);
CIV3_HAND_WRITTEN(opengl_configure);
namespace {
using civ3::LineRenderer;
using civ3::Surface;
using civ3::call_method;
using civ3::call_virtual;
namespace graphics=platform::graphics;
void color(rc::Cpu& c,LineRenderer line) {
	graphics::color(c,line.rgba()[0],line.rgba()[1],line.rgba()[2],line.rgba()[3]);
}
}
CIV3_THISCALL(opengl_construct,0) {
	const LineRenderer line(c,c.ecx);
	line.vtable()=civ3::globals::line_renderer_vtable;
	// The shared renderer uses NT's top-down DIB convention on every host.
	line.nt_dib_order()=1;
	line.context()=0;line.mode()=3;
	for (uint32_t i=0;i<4;++i) line.rgba()[i]=1.0f;
	return line.addr;
}
CIV3_THISCALL(opengl_destruct,0) {
	LineRenderer(c,c.ecx).vtable()=civ3::globals::line_renderer_vtable;
	return c.eax;
}
CIV3_THISCALL(opengl_delete,1) {
	const uint32_t self=c.ecx,flags=A(0);
	call_method(c,civ3_opengl_destruct,self);
	if (flags&1) civ3::direct<civ3::crt::operator_delete>(c,self);
	return self;
}
CIV3_THISCALL(opengl_init,1) {
	const LineRenderer line(c,c.ecx);const Surface surface(c,A(0));
	const uint32_t dc=call_virtual(c,surface.jgl_surface(),0x28);
	if (!dc) return 2;
	if (line.active()) call_method(c,civ3_opengl_close,line.addr);
	if (!surface.pixel_format_set()) {
		const uint32_t descriptor=((c.esp-4)&~7u)-0x28;
		std::memset(c.mem+descriptor,0,40);
		rc::wr16(c.mem,descriptor,40);rc::wr16(c.mem,descriptor+2,1);
		rc::wr32(c.mem,descriptor+4,0x28);rc::wr8(c.mem,descriptor+9,16);
		const uint32_t format=graphics::choose_pixel_format(c,dc,descriptor);
		if (!format||!graphics::set_pixel_format(c,dc,format,descriptor)) return 2;
		surface.pixel_format_set()=1;
	}
	line.context()=graphics::create(c,dc);
	if (!line.context()||!graphics::bind(c,dc,line.context())) return 2;
	line.active()=1;
	call_method(c,civ3_opengl_configure,line.addr);
	graphics::matrix_mode(c,0x1701);
	const int32_t height=surface.jgl_surface()?call_virtual(c,surface.jgl_surface(),0xdc):0;
	const int32_t width=surface.jgl_surface()?call_virtual(c,surface.jgl_surface(),0xd8):0;
	graphics::ortho(c,0,width,line.nt_dib_order()?0:height,line.nt_dib_order()?height:0,-1,1);
	graphics::matrix_mode(c,0x1700);
	graphics::identity(c);
	return 0;
}
CIV3_THISCALL(opengl_close,0) {
	const LineRenderer line(c,c.ecx);
	if (line.context()) {
		graphics::bind(c,0,0);graphics::destroy(c,line.context());line.context()=0;
	}
	line.active()=0;
	return c.eax;
}
CIV3_THISCALL(opengl_configure,0) {
	if (LineRenderer(c,c.ecx).context()) {
		graphics::hint(c,0xc50,0x1101);graphics::enable(c,0xb20);
		graphics::hint(c,0xc52,0x1102);graphics::enable(c,0xbe2);graphics::blend(c,0x302,0x303);
	}
	return c.eax;
}
CIV3_THISCALL(opengl_draw_line,4) {
	const int32_t x1=A(0),y1=A(1),x2=A(2),y2=A(3);
	graphics::begin(c,1);graphics::vertex(c,x1,y1);graphics::vertex(c,x2,y2);
	graphics::end(c);graphics::flush(c);
	return c.eax;
}
CIV3_THISCALL(opengl_set_color,1) {
	const LineRenderer line(c,c.ecx);const uint32_t pixel=A(0),jgl=rc::rd32(c.mem,civ3::globals::jgl);
	const uint32_t red=(pixel>>(call_virtual(c,jgl,0xb4)==1?8:7))&0xf8;
	constexpr float scale=1.0f/255.0f;
	line.rgba()[0]=static_cast<float>(red)*scale;
	const bool rgb565=call_virtual(c,jgl,0xb4)==1;
	const uint32_t green=rgb565?(pixel>>3)&0xfc:(pixel>>2)&0xf8;
	line.rgba()[1]=static_cast<float>(green)*scale;
	line.rgba()[2]=static_cast<float>(static_cast<uint8_t>(pixel<<3))*scale;
	color(c,line);
	return c.eax;
}
CIV3_THISCALL(opengl_set_opacity,1) {
	const LineRenderer line(c,c.ecx);
	line.rgba()[3]=static_cast<float>(static_cast<uint8_t>(A(0)))*(1.0f/255.0f);
	color(c,line);
	return c.eax;
}
CIV3_THISCALL(opengl_set_line_width,1) {
	graphics::line_width(c,static_cast<float>(static_cast<int32_t>(A(0))));
	return c.eax;
}
CIV3_THISCALL(opengl_stipple_on,0) {
	graphics::enable(c,0xb24);graphics::line_stipple(c,5,0xaaaa);
	return c.eax;
}
CIV3_THISCALL(opengl_stipple_off,0) {
	graphics::disable(c,0xb24);
	return c.eax;
}
