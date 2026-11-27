// The name list (civ3/include/civ3/ui/name_list.h): its constructor and its
// base's destructor, its cursor, its staged add and sort, and its vtable's
// fill and free of an item. The sort inlines strcmp and the swap of two
// nodes.

#include "civ3/engine/arena.h"
#include "civ3/ui/native/name_list.h"
#include "civ3/crt/runtime.h"
#include "civ3/engine/drawing.h"
#include "civ3/engine/list_template.h"
#include "civ3/guest/bytes.h"
#include "civ3/ui/name_list.h"

#include <cstring>
#include <strings.h>

namespace civ3::ui {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

// The magnitude the list's seek takes of a negative index, as the
// original's cdq, xor and sub make it: INT32_MIN stays itself.
int32_t magnitude(int32_t at) {
	const uint32_t sign = at < 0 ? 0xffffffffu : 0;
	return static_cast<int32_t>((u32(at) ^ sign) - sign);
}

// The nodes at two indices swapped in place: their ids (exchanged with
// xors, which leave 0 where both are the same node) and their items. 1, or 0
// where either index is out of the list.
int32_t swap(rc::Cpu& c, NameList self, int32_t a, int32_t b) {
	if (!direct<name_list_seek>(c, self, a)) return 0;
	const NameNode x = self.at_cursor();
	if (!direct<name_list_seek>(c, self, b)) return 0;
	const NameNode y = self.at_cursor();
	x.id() ^= y.id();
	y.id() ^= x.id();
	x.id() ^= y.id();
	const gaddr<NameItem> item = x.item().get();
	x.item().set(y.item().get());
	y.item().set(item);
	return 1;
}

// An object deleted through its virtual base's slot 0 (its scalar deleting
// destructor, with 1).
template <class V> void delete_through_base(rc::Cpu& c, V object) {
	// The vbptr is the object's first field: its base is at the offset from
	// the object that the vbtable's entry 1 gives.
	object.vbtable().template virtual_base<ArenaVirtualBase>(1).destroy(c, 1u);
}

// The scalar deleting destructor of an arena object through its virtual
// base. Only a heap allocation is freed, and only for flag 1.
gaddr<void> delete_arena_object(rc::Cpu& c, gaddr<void> object, ArenaVirtualBase base, uint32_t flags, bool may_be_null) {
	const gaddr<Arena> arena = base.arena();
	base.vtable() = CIV3_VTABLE(arena_object_vtable);
	object_arena(c).set(arena);
	if ((flags & 1) && (object || !may_be_null)) {
		if (!arena) direct<crt::free>(c, object);
		object_arena(c) = nullptr;
	}
	return object;
}

ArenaVirtualBase virtual_base(rc::Cpu&, NameList self) {
	return self.vbtable().virtual_base<ArenaVirtualBase>(1);
}

void set_base_vtables(rc::Cpu& c, NameList self, Vtable table = CIV3_VTABLE(name_list_base_vtable),
                      Vtable base = CIV3_VTABLE(name_list_base_vbase_vtable)) {
	self.vtable() = table;
	virtual_base(c, self).vtable() = base;
}

} // namespace

void name_list_clear(rc::Cpu& c, NameList self) {
	if (!self.first()) return;
	for (int32_t i = 0; i < self.count(); ++i) {
		const NameNode node(c, self.first().get());
		self.cursor() = node.next().get();
		const NameItem item = *node.item();
		self.free_item(c, item);
		if (item) delete_through_base(c, item);
		NameNode(c, self.first().get()).item() = nullptr;
		if (self.first()) delete_through_base(c, NameNode(c, self.first()));
		self.first() = self.cursor().get();
	}
	self.first() = 0;
	self.index() = 0;
	self.count() = 0;
}

// (0x00401540) The node at the cursor taken out of the circle, the first
// moved on where it was the first, the cursor on to its next; its item
// given to slot 4 and deleted, the node deleted; the count one less, the
// list emptied at none, and the index kept below the count.
void name_list_remove_cursor(rc::Cpu& c, NameList self) {
	if (!self.first()) return;
	const NameNode at = self.at_cursor();
	NameNode(c, at.next().get()).prev() = at.prev().get();
	NameNode(c, at.prev().get()).next() = at.next().get();
	const NameNode node = self.at_cursor();
	if (node == self.first()) self.first() = node.next().get();
	self.cursor() = node.next().get();
	const NameItem item = *node.item();
	self.free_item(c, item);
	if (item) delete_through_base(c, item);
	node.item() = nullptr;
	delete_through_base(c, node);
	const int32_t count = self.count() - 1;
	self.count() = count;
	if (count == 0) self.first() = 0;
	if (self.index() > count - 1) self.index() = count - 1;
}

NameList name_list_base_construct(rc::Cpu& c, NameList self, int32_t complete) {
	if (complete) {
		self.vbtable() = CIV3_VTABLE(name_list_base_vbtable);
		const ArenaVirtualBase base = self.member_at<ArenaVirtualBase>(NameList::base_size);
		base.vtable() = CIV3_VTABLE(arena_object_vtable);
		base.arena() = object_arena(c).get();
		civ3::object_arena(c).set(nullptr);
	}
	set_base_vtables(c, self);
	self.first() = 0;
	self.cursor() = 0;
	self.count() = 0;
	self.index() = 0;
	self.arena() = 0;
	return self;
}

void name_list_base_destruct(rc::Cpu& c, NameList self) {
	set_base_vtables(c, self);
	name_list_clear(c, self);
	self.index() = 0;
}

NameList name_list_construct(rc::Cpu& c, NameList self, int32_t complete) {
	if (complete) {
		self.vbtable() = CIV3_VTABLE(name_list_vbtable);
		self.base_vtable() = CIV3_VTABLE(arena_object_vtable);
		self.base_arena() = civ3::object_arena(c).get();
		civ3::object_arena(c).set(nullptr);
	}
	// Its virtual base, by the vbtable's second entry.
	const ArenaVirtualBase base = virtual_base(c, self);
	self.vtable() = CIV3_VTABLE(name_list_base_vtable);
	base.vtable() = CIV3_VTABLE(name_list_base_vbase_vtable);
	self.first() = 0;
	self.cursor() = 0;
	self.count() = 0;
	self.index() = 0;
	self.arena() = 0;
	self.vtable() = CIV3_VTABLE(name_list_vtable);
	base.vtable() = CIV3_VTABLE(name_list_vbase_vtable);
	return self;
}

void name_list_destruct_base(rc::Cpu& c, NameList self) {
	direct<arena_list_destruct>(c, self.base_vtable().ptr());
	self.base_vtable() = CIV3_VTABLE(arena_object_vtable);
	civ3::object_arena(c).set(self.base_arena());
}

int32_t name_list_count(rc::Cpu&, NameList self) { return self.count(); }

int32_t name_list_seek(rc::Cpu&, NameList self, int32_t at) {
	const int32_t count = self.count();
	if (at > count - 1) return 0;
	self.cursor() = self.first().get();
	if (at < 0) {
		const int32_t back = magnitude(at);
		if (back > count) return 0;
		for (int32_t k = 0; k < back; ++k) self.cursor() = self.at_cursor().prev().get();
		self.index() = at + count;
	} else {
		for (int32_t k = 0; k < at; ++k) self.cursor() = self.at_cursor().next().get();
		self.index() = at;
	}
	return 1;
}

gaddr<NameItem> name_list_next(rc::Cpu&, NameList self) {
	if (!self.first()) return nullptr;
	self.advance();
	return self.at_cursor().item().get();
}

int32_t name_list_cursor_id(rc::Cpu&, NameList self) { return self.first() ? self.at_cursor().id().get() : 0; }

gaddr<char> name_list_cursor_name(rc::Cpu&, NameList self) {
	return self.first() ? self.current().name().get().as<char>() : nullptr;
}

int32_t name_list_add_named(rc::Cpu& c, NameList self, gaddr<const char> name, int32_t id, uint32_t unknown_20,
                            uint32_t tag, uint32_t depth) {
	self.name().set(name.as<int8_t>());
	self.unknown_20() = unknown_20;
	self.tag() = tag;
	return static_cast<int32_t>(direct_at<name_list_add>(c, depth, self, id));
}

void name_list_sort(rc::Cpu& c, NameList self, int32_t mode) {
	for (int32_t i = 0; i < self.count() - 1; ++i) {
		direct<name_list_seek>(c, self, i);
		gaddr<char> best = name_list_cursor_name(c, self);
		int32_t best_at = i;
		for (int32_t j = i + 1; j < self.count(); ++j) {
			const gaddr<int8_t> name = direct<name_list_next>(c, self) ? self.current().name().get() : 0;
			const char* const left = reinterpret_cast<const char*>(Bytes(c, name).contiguous_data());
			const char* const right = reinterpret_cast<const char*>(Bytes(c, best).contiguous_data());
			const int order = mode == 1 ? strcasecmp(left, right) : std::strcmp(left, right);
			if (order < 0) {
				best = name_list_cursor_name(c, self);
				best_at = self.index();
			}
		}
		if (best_at != i) swap(c, self, best_at, i);
	}
}

int32_t name_list_fill_item(rc::Cpu& c, NameList self, NameItem item) {
	if (self.name()) {
		const uint32_t size = static_cast<uint32_t>(Bytes(self.name()).str().size()) + 1;
		const gaddr<void> copy = self.arena() ? direct<engine::arena_alloc>(c, Arena(c, self.arena()), static_cast<int32_t>(size))
		                                   : direct<crt::malloc>(c, size);
		item.name().set(copy.as<int8_t>());
		if (!copy) return 4;
		Bytes(c, copy).strcpy(Bytes(self.name()));
	}
	item.unknown_8() = self.unknown_20().get().integer();
	item.tag() = self.tag();
	return 0;
}

void name_list_free_item(rc::Cpu& c, NameList self, NameItem item) {
	if (item.name() && !self.arena()) {
		direct<crt::free>(c, gaddr<void>(item.name().get()));
		item.name() = nullptr;
	}
}

} // namespace civ3::ui

// The template's add for the name lists' items and the choice grid's
// pictures' (civ3/include/civ3/engine/list_template.h).
uint32_t civ3::ui::name_list_add(rc::Cpu& c, NameList self, int32_t id) {
	return list_template::add(c, self.as<list_template::Links>(), static_cast<uint32_t>(id),
	                          sizeof(NameItemLayout), CIV3_VTABLE(name_item_vbtable), CIV3_VTABLE(name_item_vtable));
}
CIV3_ADAPTER(name_list_add, civ3::ui::name_list_add);
uint32_t civ3::ui::picture_list_add(rc::Cpu& c, NameList self, uint32_t id) {
	return list_template::add(c, self.as<list_template::Links>(), id, sizeof(PictureItemLayout),
	                          CIV3_VTABLE(picture_item_vbtable), CIV3_VTABLE(picture_item_vtable));
}
CIV3_ADAPTER(picture_list_add, civ3::ui::picture_list_add);

// The base's destructor and its scalar deleting destructor, as its virtual
// base's: `this` is the base's at its own virtual base (NameList::base_size
// into it).
void civ3::ui::name_list_virtual_base_destruct(rc::Cpu& c, gaddr<void> base) {
	name_list_base_destruct(c, NameList(c, (base - NameList::base_size).as<NameList>()));
}
CIV3_ADAPTER(name_list_base_destruct, civ3::ui::name_list_virtual_base_destruct);
// The deleting destructor calls the clear, which the destructor inlines.
// The palette lists' base (palette_list_base_vtable) and the choice grid's
// pictures' (name_list_base_vtable2) are the template's other instances,
// whose deleting destructors are the same but for their vtables.
namespace {
civ3::gaddr<void> delete_list_base(rc::Cpu& c, civ3::ArenaVirtualBase base, uint32_t flags, civ3::Vtable vtable, civ3::Vtable vbase_vtable) {
	const civ3::NameList self = civ3::containing<civ3::NameList>(base, civ3::NameList::base_size);
	civ3::ui::set_base_vtables(c, self, vtable, vbase_vtable);
	civ3::direct<civ3::ui::name_list_clear>(c, self);
	self.index() = 0;
	return civ3::ui::delete_arena_object(c, self.ptr(), base, flags, true);
}
} // namespace
civ3::gaddr<void> civ3::ui::name_list_base_delete(rc::Cpu& c, ArenaVirtualBase base, uint32_t flags) {
	return delete_list_base(c, base, flags, CIV3_VTABLE(name_list_base_vtable), CIV3_VTABLE(name_list_base_vbase_vtable));
}
CIV3_ADAPTER(name_list_base_delete, civ3::ui::name_list_base_delete);
civ3::gaddr<void> civ3::ui::palette_list_base_delete(rc::Cpu& c, ArenaVirtualBase base, uint32_t flags) {
	return delete_list_base(c, base, flags, CIV3_VTABLE(palette_list_base_vtable),
	                        CIV3_VTABLE(palette_list_base_virtual_vtable));
}
CIV3_ADAPTER(palette_list_base_delete, civ3::ui::palette_list_base_delete);
civ3::gaddr<void> civ3::ui::name_list_base2_delete(rc::Cpu& c, ArenaVirtualBase base, uint32_t flags) {
	return delete_list_base(c, base, flags, CIV3_VTABLE(name_list_base_vtable2),
	                        CIV3_VTABLE(name_list_base_vbase_vtable2));
}
CIV3_ADAPTER(name_list_base2_delete, civ3::ui::name_list_base2_delete);

// The arena objects' scalar deleting destructors: of one made alone (slot
// 0 of arena_object_vtable), and of the nodes' and the items' virtual bases
// (their vtables' slot 0), `this` at the base.
civ3::gaddr<void> civ3::ui::arena_object_delete(rc::Cpu& c, ArenaVirtualBase base, uint32_t flags) {
	return delete_arena_object(c, base.ptr(), base, flags, false);
}
CIV3_ADAPTER(arena_object_delete, civ3::ui::arena_object_delete);

civ3::gaddr<void> civ3::ui::name_node_delete(rc::Cpu& c, ArenaVirtualBase base, uint32_t flags) {
	return delete_arena_object(c, NameNode::from_arena_base(base).ptr(), base, flags, true);
}
CIV3_ADAPTER(name_node_delete, civ3::ui::name_node_delete);

civ3::gaddr<void> civ3::ui::name_item_delete(rc::Cpu& c, ArenaVirtualBase base, uint32_t flags) {
	return delete_arena_object(c, NameItem::from_arena_base(base).ptr(), base, flags, true);
}
CIV3_ADAPTER(name_item_delete, civ3::ui::name_item_delete);

civ3::gaddr<void> civ3::ui::palette_item_delete(rc::Cpu& c, ArenaVirtualBase base, uint32_t flags) {
	return delete_arena_object(c, PaletteListItem::from_arena_base(base).ptr(), base, flags, true);
}
CIV3_ADAPTER(palette_item_delete, civ3::ui::palette_item_delete);

civ3::gaddr<void> civ3::ui::picture_item_delete(rc::Cpu& c, ArenaVirtualBase base, uint32_t flags) {
	return delete_arena_object(c, (civ3::bytes_of(base) - offsetof(PictureItemLayout, base)).ptr(), base, flags, true);
}
CIV3_ADAPTER(picture_item_delete, civ3::ui::picture_item_delete);

CIV3_ADAPTER(name_list_clear, civ3::ui::name_list_clear);
CIV3_ADAPTER(name_list_remove_cursor, civ3::ui::name_list_remove_cursor);
CIV3_ADAPTER(name_list_base_construct, civ3::ui::name_list_base_construct);

// The destructor of a list's arena part (its virtual base, `this`): the
// list's own destructor and its base's, each its vtables, the clear and the
// index 0, all inlined.
void civ3::ui::arena_list_destruct(rc::Cpu& c, gaddr<void> arena_base) {
	const NameList list = NameList::from_arena_base(ArenaVirtualBase(c, arena_base.as<ArenaVirtualBase>()));
	list.vtable() = CIV3_VTABLE(name_list_vtable);
	virtual_base(c, list).vtable() = CIV3_VTABLE(name_list_vbase_vtable);
	civ3::ui::name_list_clear(c, list);
	list.index() = 0;
	civ3::ui::set_base_vtables(c, list);
	civ3::ui::name_list_clear(c, list);
	list.index() = 0;
}
CIV3_ADAPTER(arena_list_destruct, civ3::ui::arena_list_destruct);

// The list's deleting destructor through its virtual base (that base's
// slot 0): the arena part's destructor, then the arena object's.
civ3::gaddr<void> civ3::ui::name_list_vbase_delete(rc::Cpu& c, ArenaVirtualBase base, uint32_t flags) {
	const gaddr<void> list = NameList::from_arena_base(base).ptr().as<void>();
	direct<arena_list_destruct>(c, base.ptr());
	return delete_arena_object(c, list, base, flags, true);
}
CIV3_ADAPTER(name_list_vbase_delete, civ3::ui::name_list_vbase_delete);
CIV3_ADAPTER(name_list_construct, civ3::ui::name_list_construct);
CIV3_ADAPTER(popup_list_destruct, civ3::ui::name_list_destruct_base);
CIV3_ADAPTER(name_list_seek, civ3::ui::name_list_seek);
CIV3_ADAPTER(name_list_next, civ3::ui::name_list_next);
CIV3_ADAPTER(name_list_sort, civ3::ui::name_list_sort);
CIV3_ADAPTER(name_list_fill_item, civ3::ui::name_list_fill_item);
CIV3_ADAPTER(name_list_free_item, civ3::ui::name_list_free_item);
