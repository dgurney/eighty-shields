// The palette list's template instance and static drawing resources.
#include "civ3/engine/native/palette_list.h"
#include "civ3/crt/host.h"
#include "civ3/engine/native/drawing.h"
#include "civ3/engine/native/sprites.h"
#include "civ3/crt/runtime.h"
#include "civ3/engine/list_template.h"
#include "civ3/guest/override.h"

namespace {
using civ3::ArenaVirtualBase;
using civ3::Palette;
using civ3::PaletteList;
using civ3::PaletteListItem;
using civ3::PaletteListNode;
using civ3::Sprite;

CIV3_GLOBAL(palette_list_destroyed, palette_list_destroyed, uint8_t);
CIV3_GLOBAL(global_sprite, sprite_global, civ3::Sprite);
CIV3_GLOBAL(sprite_global_destroyed, sprite_global_destroyed, uint8_t);
// A node's or an item's virtual base, by its vbptr (at 0 in both).
ArenaVirtualBase base_of(const civ3::VptrField& vbptr) {
	return vbptr.virtual_base<ArenaVirtualBase>(1);
}

void clear(rc::Cpu& c, PaletteList list) {
	if (!list.head()) return;
	for (int32_t i = 0; i < list.count(); ++i) {
		const PaletteListNode node = *list.head();
		list.current() = node.next().get();
		const PaletteListItem item = *node.item();
		list.free_item(c, item);
		if (item) base_of(item.vbtable()).destroy(c, 1);
		node.item() = nullptr;
		if (list.head()) base_of(list.head()->vbtable()).destroy(c, 1);
		list.head() = list.current().get();
	}
	list.head() = nullptr;
	list.last() = 0;
	list.count() = 0;
}
} // namespace

uint32_t civ3::engine::palette_list_add(rc::Cpu& c, PaletteList list, uint32_t id) {
	return list_template::add(c, list.as<list_template::Links>(), id, sizeof(PaletteListItemLayout),
	                          CIV3_VTABLE(palette_item_vbtable), CIV3_VTABLE(palette_item_virtual_vtable));
}
CIV3_ADAPTER(palette_list_add, civ3::engine::palette_list_add);

PaletteList civ3::engine::palette_list_construct(rc::Cpu& c, PaletteList list, uint32_t construct_base) {
	if (construct_base) {
		list.vbtable() = CIV3_VTABLE(palette_list_vbtable);
		const ArenaVirtualBase base = list.complete_base();
		base.vtable() = CIV3_VTABLE(arena_object_vtable);
		base.arena() = flc_object_arena(c);
		flc_object_arena(c) = nullptr;
	}
	list.vtable() = CIV3_VTABLE(palette_list_base_vtable);
	list.base().vtable() = CIV3_VTABLE(palette_list_base_virtual_vtable);
	list.head() = 0;
	list.current() = 0;
	list.count() = 0;
	list.last() = 0;
	list.arena() = 0;
	list.vtable() = CIV3_VTABLE(palette_list_vtable);
	list.base().vtable() = CIV3_VTABLE(palette_list_virtual_vtable);
	return list;
}
CIV3_ADAPTER(palette_list_construct, civ3::engine::palette_list_construct);

PaletteListNode civ3::engine::palette_list_node_construct(rc::Cpu& c, PaletteListNode node, uint32_t construct_base) {
	if (construct_base) {
		node.vbtable() = CIV3_VTABLE(palette_node_vbtable);
		node.base_vtable() = CIV3_VTABLE(arena_object_vtable);
		node.base_arena() = flc_object_arena(c);
		flc_object_arena(c) = nullptr;
	}
	base_of(node.vbtable()).vtable() = CIV3_VTABLE(palette_node_virtual_vtable);
	return node;
}
CIV3_ADAPTER(palette_list_node_construct, civ3::engine::palette_list_node_construct);

PaletteListItem civ3::engine::palette_list_item_construct(rc::Cpu& c, PaletteListItem item, uint32_t construct_base) {
	if (construct_base) {
		item.vbtable() = CIV3_VTABLE(palette_item_vbtable);
		item.base().vtable() = CIV3_VTABLE(arena_object_vtable);
		item.base().arena() = flc_object_arena(c);
		flc_object_arena(c) = nullptr;
	}
	base_of(item.vbtable()).vtable() = CIV3_VTABLE(palette_item_virtual_vtable);
	return item;
}
CIV3_ADAPTER(palette_list_item_construct, civ3::engine::palette_list_item_construct);

void civ3::engine::palette_list_destruct(rc::Cpu& c, ArenaVirtualBase base) {
	const PaletteList list = PaletteList::from_base(base);
	list.vtable() = CIV3_VTABLE(palette_list_vtable);
	list.base().vtable() = CIV3_VTABLE(palette_list_virtual_vtable);
	clear(c, list);
	list.last() = 0;
	list.vtable() = CIV3_VTABLE(palette_list_base_vtable);
	list.base().vtable() = CIV3_VTABLE(palette_list_base_virtual_vtable);
}
CIV3_ADAPTER(palette_list_destruct, civ3::engine::palette_list_destruct);

PaletteList civ3::engine::palette_list_delete(rc::Cpu& c, ArenaVirtualBase base, uint32_t flags) {
	const PaletteList list = PaletteList::from_base(base);
	civ3::direct<palette_list_destruct>(c, base);
	base.vtable() = CIV3_VTABLE(arena_object_vtable);
	const civ3::Arena arena = *base.arena();
	flc_object_arena(c) = arena;
	if ((flags & 1) && list) {
		if (!arena) civ3::direct<civ3::crt::free>(c, list.ptr());
		flc_object_arena(c) = nullptr;
	}
	return list;
}
CIV3_ADAPTER(palette_list_delete, civ3::engine::palette_list_delete);

void civ3::engine::palette_manager_shutdown(rc::Cpu& c) {
	clear(c, the_palette_list(c));
	if (jgl_object_ptr(c)) jgl_object_ptr(c)->release_global_palette(c);
}
CIV3_ADAPTER(palette_manager_shutdown, civ3::engine::palette_manager_shutdown);

uint32_t civ3::engine::palette_manager_init(rc::Cpu& c) {
	civ3::direct<palette_manager_shutdown>(c);
	return jgl_object_ptr(c)->init_global_palette(c, primary_palette(c), secondary_palette(c));
}
CIV3_ADAPTER(palette_manager_init, civ3::engine::palette_manager_init);

uint32_t civ3::engine::palette_primary_initialize(rc::Cpu& c) {
	civ3::direct<palette_primary_construct>(c);
	return civ3::direct<palette_primary_register>(c);
}
CIV3_ADAPTER(palette_primary_initialize, civ3::engine::palette_primary_initialize);

civ3::Palette civ3::engine::palette_primary_construct(rc::Cpu& c) {
	return civ3::direct<palette_construct>(c, primary_palette(c));
}
CIV3_ADAPTER(palette_primary_construct, civ3::engine::palette_primary_construct);

uint32_t civ3::engine::palette_primary_register(rc::Cpu& c) {
	return civ3::direct<civ3::crt::atexit>(c, civ3::Code<void()>(code_of<&palette_primary_destruct>()));
}
CIV3_ADAPTER(palette_primary_register, civ3::engine::palette_primary_register);

void civ3::engine::palette_primary_destruct(rc::Cpu& c) {
	civ3::direct<palette_destruct>(c, primary_palette(c));
}
CIV3_ADAPTER(palette_primary_destruct, civ3::engine::palette_primary_destruct);

uint32_t civ3::engine::palette_secondary_initialize(rc::Cpu& c) {
	civ3::direct<palette_secondary_construct>(c);
	return civ3::direct<palette_secondary_register>(c);
}
CIV3_ADAPTER(palette_secondary_initialize, civ3::engine::palette_secondary_initialize);

civ3::Palette civ3::engine::palette_secondary_construct(rc::Cpu& c) {
	return civ3::direct<palette_construct>(c, secondary_palette(c));
}
CIV3_ADAPTER(palette_secondary_construct, civ3::engine::palette_secondary_construct);

uint32_t civ3::engine::palette_secondary_register(rc::Cpu& c) {
	return civ3::direct<civ3::crt::atexit>(c, civ3::Code<void()>(code_of<&palette_secondary_destruct>()));
}
CIV3_ADAPTER(palette_secondary_register, civ3::engine::palette_secondary_register);

void civ3::engine::palette_secondary_destruct(rc::Cpu& c) {
	civ3::direct<palette_destruct>(c, secondary_palette(c));
}
CIV3_ADAPTER(palette_secondary_destruct, civ3::engine::palette_secondary_destruct);

uint32_t civ3::engine::palette_list_global_initialize(rc::Cpu& c) {
	civ3::direct<palette_list_global_construct>(c);
	return civ3::direct<palette_list_global_register>(c);
}
CIV3_ADAPTER(palette_list_global_initialize, civ3::engine::palette_list_global_initialize);

civ3::PaletteList civ3::engine::palette_list_global_construct(rc::Cpu& c) {
	return civ3::direct<palette_list_construct>(c, the_palette_list(c), 1);
}
CIV3_ADAPTER(palette_list_global_construct, civ3::engine::palette_list_global_construct);

uint32_t civ3::engine::palette_list_global_register(rc::Cpu& c) {
	return civ3::direct<civ3::crt::atexit>(c, code_of<&palette_list_global_destruct>());
}
CIV3_ADAPTER(palette_list_global_register, civ3::engine::palette_list_global_register);

void civ3::engine::palette_list_global_destruct(rc::Cpu& c) {
	if (!(palette_list_destroyed(c) & 1)) {
		palette_list_destroyed(c) |= 1;
		const ArenaVirtualBase base = the_palette_list(c).complete_base();
		civ3::direct<palette_list_destruct>(c, base);
		base.vtable() = CIV3_VTABLE(arena_object_vtable);
		flc_object_arena(c) = base.arena();
	}
}
CIV3_ADAPTER(palette_list_global_destruct, civ3::engine::palette_list_global_destruct);

uint32_t civ3::engine::sprite_global_initialize(rc::Cpu& c) {
	civ3::direct<sprite_global_construct>(c);
	return civ3::direct<sprite_global_register>(c);
}
CIV3_ADAPTER(sprite_global_initialize, civ3::engine::sprite_global_initialize);

civ3::Sprite civ3::engine::sprite_global_construct(rc::Cpu& c) {
	return civ3::direct<sprite_construct>(c, global_sprite(c));
}
CIV3_ADAPTER(sprite_global_construct, civ3::engine::sprite_global_construct);

uint32_t civ3::engine::sprite_global_register(rc::Cpu& c) {
	return civ3::direct<civ3::crt::atexit>(c, civ3::Code<void()>(code_of<&sprite_global_destruct>()));
}
CIV3_ADAPTER(sprite_global_register, civ3::engine::sprite_global_register);

void civ3::engine::sprite_global_destruct(rc::Cpu& c) {
	if (!(sprite_global_destroyed(c) & 1)) {
		sprite_global_destroyed(c) |= 1;
		const Sprite sprite = global_sprite(c);
		sprite.vtable() = CIV3_VTABLE(sprite_vtable);
		civ3::direct<sprite_release>(c, sprite);
	}
}
CIV3_ADAPTER(sprite_global_destruct, civ3::engine::sprite_global_destruct);

uint32_t civ3::engine::palette_list_fill_item(rc::Cpu& c, const civ3::PaletteList list, const civ3::PaletteListItem item) {
	const gaddr<void> block = civ3::direct<civ3::crt::operator_new>(c, Palette::size);
	const Palette storage = Palette(c, block.as<Palette>());
	const Palette palette = storage ? civ3::direct<palette_construct>(c, storage) : storage;
	item.palette() = palette;
	if (!palette) return 4;
	list.made() = palette;
	return 0;
}
CIV3_ADAPTER(palette_list_fill_item, civ3::engine::palette_list_fill_item);

void civ3::engine::palette_list_free_item(rc::Cpu& c, PaletteList, const civ3::PaletteListItem item) {
	if (const Palette palette = *item.palette(); palette) {
		civ3::direct<palette_destruct>(c, palette);
		civ3::direct<civ3::crt::operator_delete>(c, palette.ptr());
		item.palette() = nullptr;
	}
}
CIV3_ADAPTER(palette_list_free_item, civ3::engine::palette_list_free_item);
