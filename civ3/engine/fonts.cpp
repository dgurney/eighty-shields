// Engine font objects and the eight style rows of the font table.
#include "civ3/crt/runtime.h"
#include "civ3/engine/drawing.h"
#include "civ3/guest/override.h"
#include <cstring>

CIV3_HAND_WRITTEN(font_construct);
CIV3_HAND_WRITTEN(font_release);
CIV3_HAND_WRITTEN(font_destruct);
CIV3_HAND_WRITTEN(font_create);
CIV3_HAND_WRITTEN(font_create_file);
CIV3_HAND_WRITTEN(font_text_width_n);
CIV3_HAND_WRITTEN(fonts_shutdown);
CIV3_HAND_WRITTEN(font_table_release);
CIV3_HAND_WRITTEN(atexit);
CIV3_HAND_WRITTEN(font_global_construct);
CIV3_HAND_WRITTEN(font_global_register);

namespace {
using civ3::DrawingFont;
using civ3::DrawingFontTable;
using civ3::gaddr;
using civ3::call_method;
using civ3::call_virtual;
uint32_t jgl(rc::Cpu& c) {return rc::rd32(c.mem,civ3::globals::jgl);}
uint32_t length(rc::Cpu& c,uint32_t text) {return static_cast<uint32_t>(std::strlen(reinterpret_cast<const char*>(c.mem+text)));}
}
CIV3_THISCALL(font_construct,0) {
	const DrawingFont font(c,c.ecx);
	font.vtable()=civ3::globals::font_vtable;font.jgl_font()=0;
	return font.addr;
}
CIV3_THISCALL(font_release,0) {
	const DrawingFont font(c,c.ecx);
	if (font.jgl_font()) call_virtual(c,jgl(c),0x88,{font.jgl_font()});
	font.baseline_height()=0;font.line_height()=0;font.ascent()=0;font.descent()=0;font.extra_height()=-1;
	return c.eax;
}
CIV3_THISCALL(font_destruct,0) {
	const DrawingFont font(c,c.ecx);font.vtable()=civ3::globals::font_vtable;
	return call_method(c,civ3_font_release,font.addr);
}
CIV3_THISCALL(font_create,3) {
	const DrawingFont font(c,c.ecx);const uint32_t name=A(0),size=A(1),style=A(2);
	if (!name) return 3;
	call_method(c,civ3_font_release,font.addr);
	font.jgl_font()=call_virtual(c,jgl(c),0x74,{font.addr?font.addr+4:0});
	return call_virtual(c,font.jgl_font(),8,{name,size,style});
}
CIV3_THISCALL(font_create_file,4) {
	const DrawingFont font(c,c.ecx);const uint32_t path=A(0),name=A(1),size=A(2),style=A(3);
	if (!path||!name) return 0x10;
	call_method(c,civ3_font_release,font.addr);
	font.jgl_font()=call_virtual(c,jgl(c),0x74,{font.addr?font.addr+4:0});
	return call_virtual(c,font.jgl_font(),4,{path,name,size,style});
}
CIV3_THISCALL(font_text_width,1) {
	const DrawingFont font(c,c.ecx);const uint32_t text=A(0);
	if (!font.jgl_font()||!text) return 0;
	return call_virtual(c,font.jgl_font(),0x10,{text,length(c,text)});
}
CIV3_THISCALL(font_text_width_n,2) {
	const DrawingFont font(c,c.ecx);const uint32_t text=A(0);int32_t count=A(1);
	if (!font.jgl_font()||!text) return 0;
	const uint32_t size=length(c,text);
	if (static_cast<int32_t>(size)<=count) count=size;
	return call_virtual(c,font.jgl_font(),0x10,{text,static_cast<uint32_t>(count)});
}
CIV3_THISCALL(font_wrap_text,3) {
	const uint32_t font=c.ecx,first=A(0),out=A(1);uint32_t remaining=A(2),at=first;
	int32_t available=rc::rd32(c.mem,out);
	const auto consumed=[&] {
		rc::wr32(c.mem,civ3::globals::text_flow_used,rc::rd32(c.mem,civ3::globals::text_flow_used)+rc::rd32(c.mem,out)-static_cast<uint32_t>(available));
		rc::wr32(c.mem,out,available);
		return 0;
	};
	for (;;) {
		if (!remaining) return consumed();
		const void* found=std::memchr(c.mem+at+1,' ',remaining);
		if (!found) break;
		const uint32_t space=static_cast<uint32_t>(static_cast<const uint8_t*>(found)-c.mem);
		const uint32_t width=call_method(c,civ3_font_text_width_n,font,{at,space-at});
		available=static_cast<int32_t>(static_cast<uint32_t>(available)-width);
		if (available<0) {
			rc::wr32(c.mem,out,0);
			if (at!=first) return at+1;
			return rc::rd32(c.mem,civ3::globals::text_flow_used)?at:space+1;
		}
		remaining=at+remaining-space;at=space;
	}
	const uint32_t width=call_method(c,civ3_font_text_width_n,font,{at,remaining});
	available=static_cast<int32_t>(static_cast<uint32_t>(available)-width);
	if (available>=0) return consumed();
	rc::wr32(c.mem,out,0);
	if (at!=first) return at+1;
	return rc::rd32(c.mem,civ3::globals::text_flow_used)?at:0;
}
CIV3_CDECL(fonts_initialize) {
	const DrawingFont font(c,A(0));
	if (!font) return 3;
	civ3::call(c,civ3_fonts_shutdown);
	const uint32_t result=call_virtual(c,jgl(c),0xb8);
	if (result) return result;
	rc::wr32(c.mem,civ3::globals::default_font,font.addr);
	if (!font.jgl_font()) return call_method(c,civ3_font_create,font.addr,{civ3::globals::font_default_name,12,0});
	return 0;
}
CIV3_CDECL(fonts_shutdown) {
	if (jgl(c)) call_virtual(c,jgl(c),0xbc);
	rc::wr32(c.mem,civ3::globals::default_font,0);
	return c.eax;
}
CIV3_THISCALL(font_table_construct,0) {
	const DrawingFontTable table(c,c.ecx);table.vtable()=civ3::globals::font_table_vtable;
	table.count()=0;table.fonts()=nullptr;
	return table.addr;
}
CIV3_THISCALL(font_table_release,0) {
	const DrawingFontTable table(c,c.ecx);
	if (table.fonts().get()) call_virtual(c,table.fonts().get(),0,{3});
	table.fonts()=nullptr;
	return c.eax;
}
// Its deleting destructor (slot 0): its own vtable, its fonts released.
CIV3_THISCALL(font_table_delete, 1) {
	const uint32_t self = c.ecx;
	rc::wr32(c.mem, self, civ3::globals::font_table_vtable);
	civ3::call_method(c, civ3_font_table_release, self);
	if (A(0) & 1) civ3::direct<civ3::crt::operator_delete>(c, civ3::gaddr<void>(self));
	return self;
}
CIV3_THISCALL(font_table_create,5) {
	const DrawingFontTable table(c,c.ecx);const uint32_t path=A(0),name=A(1);const int32_t lo=A(2),hi=A(3),step=A(4);
	if (!step) return 3;
	call_method(c,civ3_font_table_release,table.addr);
	table.step()=step;table.maximum()=hi;table.minimum()=lo;
	const int32_t count=static_cast<int32_t>(static_cast<uint32_t>(hi)-static_cast<uint32_t>(lo))/step+1;
	table.count()=count;
	const uint32_t block=civ3::direct<civ3::crt::operator_new>(c,static_cast<uint32_t>(count)*0x100+4).addr;
	table.fonts().set(block?block+4:0);
	if (!block) return 4;
	const uint32_t all=static_cast<uint32_t>(count)*8;
	rc::wr32(c.mem,block,all);
	civ3::direct<civ3::crt::eh_vector_constructor_iterator>(c,gaddr<void>{block+4},0x20,all,
		civ3::entries::font_construct,civ3::entries::font_destruct);
	for (uint32_t style=0;style<8;++style) {
		int32_t size=lo;
		for (uint32_t i=0;size<=hi;++i,size=static_cast<int32_t>(static_cast<uint32_t>(size)+static_cast<uint32_t>(step))) {
			const uint32_t font=table.fonts().get()+(static_cast<uint32_t>(count)*style+i)*0x20;
			const uint32_t result=path?call_method(c,civ3_font_create_file,font,{path,name,static_cast<uint32_t>(size),style}):
			                            call_method(c,civ3_font_create,font,{name,static_cast<uint32_t>(size),style});
			if (result) return result;
		}
	}
	return 0;
}
CIV3_THISCALL(font_delete,1) {
	const uint32_t self=c.ecx,flags=A(0);
	if (flags&2) {
		const uint32_t count=rc::rd32(c.mem,self-4);
		civ3::direct<civ3::crt::eh_vector_destructor_iterator>(c,gaddr<void>{self},0x20,count,
			civ3::entries::font_destruct);
		if (flags&1) civ3::direct<civ3::crt::operator_delete>(c,self-4);
		return self-4;
	}
	DrawingFont(c,self).vtable()=civ3::globals::font_vtable;
	call_method(c,civ3_font_release,self);
	if (flags&1) civ3::direct<civ3::crt::operator_delete>(c,self);
	return self;
}
CIV3_THISCALL(font_table_get,2) {
	const DrawingFontTable table(c,c.ecx);const int32_t size=A(0);int32_t style=A(1);
	int32_t index=static_cast<int32_t>(static_cast<uint32_t>(size)-static_cast<uint32_t>(table.minimum()))/table.step();
	if (style<0) style=0;
	if (style>255) style=256;
	if (index<0) index=0;
	const int32_t count=table.count();
	if (count<=index) index=count;
	return table.fonts().get()+(static_cast<uint32_t>(count)*static_cast<uint32_t>(style)+static_cast<uint32_t>(index))*0x20;
}
CIV3_CDECL(font_global_initialize) {civ3::call(c,civ3_font_global_construct);return civ3::call(c,civ3_font_global_register);}
CIV3_CDECL(font_global_construct) {return call_method(c,civ3_font_construct,civ3::globals::font_global);}
CIV3_CDECL(font_global_register) {return civ3::call(c,civ3_atexit,{civ3::entries::font_global_destruct});}
CIV3_CDECL(font_global_destruct) {
	DrawingFont(c,civ3::globals::font_global).vtable()=civ3::globals::font_vtable;
	return call_method(c,civ3_font_release,civ3::globals::font_global);
}
