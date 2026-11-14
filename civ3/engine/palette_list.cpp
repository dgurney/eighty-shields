// The palette list's template instance and static drawing resources.
#include "civ3/crt/runtime.h"
#include "civ3/engine/drawing.h"
#include "civ3/engine/list_template.h"
#include "civ3/override.h"

CIV3_HAND_WRITTEN(palette_construct);
CIV3_HAND_WRITTEN(palette_destruct);
CIV3_HAND_WRITTEN(sprite_construct);
CIV3_HAND_WRITTEN(sprite_release);
CIV3_HAND_WRITTEN(palette_list_construct);
CIV3_HAND_WRITTEN(palette_list_destruct);
CIV3_HAND_WRITTEN(palette_manager_shutdown);
CIV3_HAND_WRITTEN(palette_primary_construct);
CIV3_HAND_WRITTEN(palette_primary_register);
CIV3_HAND_WRITTEN(palette_secondary_construct);
CIV3_HAND_WRITTEN(palette_secondary_register);
CIV3_HAND_WRITTEN(palette_list_global_construct);
CIV3_HAND_WRITTEN(palette_list_global_register);
CIV3_HAND_WRITTEN(sprite_global_construct);
CIV3_HAND_WRITTEN(sprite_global_register);
CIV3_HAND_WRITTEN(atexit);

namespace {
using civ3::PaletteList;
using civ3::PaletteListNode;
using civ3::PaletteListItem;
using civ3::ArenaVirtualBase;
using civ3::call;
using civ3::call_method;
using civ3::call_virtual;
uint32_t base_of(rc::Cpu& c,uint32_t object) { return object+rc::rd32(c.mem,rc::rd32(c.mem,object)+4); }
ArenaVirtualBase list_base(rc::Cpu& c,PaletteList list) {
	return {c,list.addr+4+rc::rd32(c.mem,list.vbtable()+4)};
}
void clear(rc::Cpu& c,PaletteList list) {
	if (!list.head()) return;
	for (int32_t i=0;i<list.count();++i) {
		const PaletteListNode node(c,list.head());
		list.current()=node.next();
		const uint32_t item=node.item();
		call_virtual(c,list.addr,4,{item});
		if (item) call_virtual(c,base_of(c,item),0,{1});
		node.item()=0;
		if (list.head()) call_virtual(c,base_of(c,list.head()),0,{1});
		list.head()=list.current();
	}
	list.head()=0;list.last()=0;list.count()=0;
}
}

// The template's add for the palette lists' items
// (civ3/include/civ3/engine/list_template.h).
CIV3_THISCALL(palette_list_add, 1) {
	return civ3::list_template::add(c, c.ecx, A(0),
	                                {0x10, civ3::globals::palette_item_vbtable, civ3::globals::palette_item_virtual_vtable});
}

CIV3_THISCALL(palette_list_construct,1) {
	const PaletteList list(c,c.ecx);
	if (A(0)) {
		list.vbtable()=civ3::globals::palette_list_vbtable;
		const ArenaVirtualBase base(c,list.addr+0x20);
		base.vtable()=civ3::globals::arena_object_vtable;
		base.arena()=rc::rd32(c.mem,civ3::globals::object_arena);
		rc::wr32(c.mem,civ3::globals::object_arena,0);
	}
	list.vtable()=civ3::globals::palette_list_base_vtable;
	list_base(c,list).vtable()=civ3::globals::palette_list_base_virtual_vtable;
	list.head()=0;list.current()=0;list.count()=0;list.last()=0;list.arena()=0;
	list.vtable()=civ3::globals::palette_list_vtable;
	list_base(c,list).vtable()=civ3::globals::palette_list_virtual_vtable;
	return list.addr;
}
CIV3_THISCALL(palette_list_node_construct,1) {
	const PaletteListNode node(c,c.ecx);
	if (A(0)) {
		node.vbtable()=civ3::globals::palette_node_vbtable;
		node.base_vtable()=civ3::globals::arena_object_vtable;
		node.base_arena()=rc::rd32(c.mem,civ3::globals::object_arena);
		rc::wr32(c.mem,civ3::globals::object_arena,0);
	}
	ArenaVirtualBase(c,base_of(c,node.addr)).vtable()=civ3::globals::palette_node_virtual_vtable;
	return node.addr;
}
CIV3_THISCALL(palette_list_item_construct,1) {
	const PaletteListItem item(c,c.ecx);
	if (A(0)) {
		item.vbtable()=civ3::globals::palette_item_vbtable;
		item.base().vtable()=civ3::globals::arena_object_vtable;
		item.base().arena()=rc::rd32(c.mem,civ3::globals::object_arena);
		rc::wr32(c.mem,civ3::globals::object_arena,0);
	}
	ArenaVirtualBase(c,base_of(c,item.addr)).vtable()=civ3::globals::palette_item_virtual_vtable;
	return item.addr;
}
CIV3_THISCALL(palette_list_destruct,0) {
	const PaletteList list(c,c.ecx-0x20);
	list.vtable()=civ3::globals::palette_list_vtable;
	list_base(c,list).vtable()=civ3::globals::palette_list_virtual_vtable;
	clear(c,list);
	list.last()=0;
	list.vtable()=civ3::globals::palette_list_base_vtable;
	list_base(c,list).vtable()=civ3::globals::palette_list_base_virtual_vtable;
	return c.eax;
}
CIV3_THISCALL(palette_list_delete,1) {
	const uint32_t self=c.ecx,flags=A(0),list=self-0x20;
	call_method(c,civ3_palette_list_destruct,self);
	const ArenaVirtualBase base(c,self);
	base.vtable()=civ3::globals::arena_object_vtable;
	const uint32_t arena=base.arena();
	rc::wr32(c.mem,civ3::globals::object_arena,arena);
	if ((flags&1)&&list) {
		if (!arena) civ3::direct<civ3::crt::free>(c,list);
		rc::wr32(c.mem,civ3::globals::object_arena,0);
	}
	return list;
}
CIV3_CDECL(palette_manager_shutdown) {
	clear(c,PaletteList(c,civ3::globals::palette_list));
	const uint32_t jgl=rc::rd32(c.mem,civ3::globals::jgl);
	if (jgl) return call_virtual(c,jgl,0xc4);
	return c.eax;
}
CIV3_CDECL(palette_manager_init) {
	call(c,civ3_palette_manager_shutdown);
	return call_virtual(c,rc::rd32(c.mem,civ3::globals::jgl),0xc0,
	                    {civ3::globals::palette_primary,civ3::globals::palette_secondary});
}
CIV3_CDECL(palette_primary_initialize) {call(c,civ3_palette_primary_construct);return call(c,civ3_palette_primary_register);}
CIV3_CDECL(palette_primary_construct) {return call_method(c,civ3_palette_construct,civ3::globals::palette_primary);}
CIV3_CDECL(palette_primary_register) {return call(c,civ3_atexit,{civ3::entries::palette_primary_destruct});}
CIV3_CDECL(palette_primary_destruct) {return call_method(c,civ3_palette_destruct,civ3::globals::palette_primary);}
CIV3_CDECL(palette_secondary_initialize) {call(c,civ3_palette_secondary_construct);return call(c,civ3_palette_secondary_register);}
CIV3_CDECL(palette_secondary_construct) {return call_method(c,civ3_palette_construct,civ3::globals::palette_secondary);}
CIV3_CDECL(palette_secondary_register) {return call(c,civ3_atexit,{civ3::entries::palette_secondary_destruct});}
CIV3_CDECL(palette_secondary_destruct) {return call_method(c,civ3_palette_destruct,civ3::globals::palette_secondary);}
CIV3_CDECL(palette_list_global_initialize) {call(c,civ3_palette_list_global_construct);return call(c,civ3_palette_list_global_register);}
CIV3_CDECL(palette_list_global_construct) {return call_method(c,civ3_palette_list_construct,civ3::globals::palette_list,{1});}
CIV3_CDECL(palette_list_global_register) {return call(c,civ3_atexit,{civ3::entries::palette_list_global_destruct});}
CIV3_CDECL(palette_list_global_destruct) {
	if (!(rc::rd8(c.mem,civ3::globals::palette_list_destroyed)&1)) {
		rc::wr8(c.mem,civ3::globals::palette_list_destroyed,rc::rd8(c.mem,civ3::globals::palette_list_destroyed)|1);
		call_method(c,civ3_palette_list_destruct,civ3::globals::palette_list+0x20);
		const ArenaVirtualBase base(c,civ3::globals::palette_list+0x20);
		base.vtable()=civ3::globals::arena_object_vtable;
		rc::wr32(c.mem,civ3::globals::object_arena,base.arena());
	}
	return c.eax;
}
CIV3_CDECL(sprite_global_initialize) {call(c,civ3_sprite_global_construct);return call(c,civ3_sprite_global_register);}
CIV3_CDECL(sprite_global_construct) {return call_method(c,civ3_sprite_construct,civ3::globals::sprite_global);}
CIV3_CDECL(sprite_global_register) {return call(c,civ3_atexit,{civ3::entries::sprite_global_destruct});}
CIV3_CDECL(sprite_global_destruct) {
	if (!(rc::rd8(c.mem,civ3::globals::sprite_global_destroyed)&1)) {
		rc::wr8(c.mem,civ3::globals::sprite_global_destroyed,rc::rd8(c.mem,civ3::globals::sprite_global_destroyed)|1);
		civ3::Sprite(c,civ3::globals::sprite_global).vtable()=civ3::globals::sprite_vtable;
		return call_method(c,civ3_sprite_release,civ3::globals::sprite_global);
	}
	return c.eax;
}

CIV3_THISCALL(palette_list_fill_item,1) {
	const PaletteList list(c,c.ecx);const PaletteListItem item(c,A(0));
	const uint32_t block=civ3::direct<civ3::crt::operator_new>(c,civ3::Palette::size).addr;
	const uint32_t palette=block?call_method(c,civ3_palette_construct,block):0;
	item.palette().set(palette);
	if (!palette) return 4;
	list.made().set(palette);
	return 0;
}
CIV3_THISCALL(palette_list_free_item,1) {
	const PaletteListItem item(c,A(0));
	if (const uint32_t p=item.palette().get()) {
		call_method(c,civ3_palette_destruct,p);
		civ3::direct<civ3::crt::operator_delete>(c,p);
		item.palette()=nullptr;
	}
	return c.eax;
}
