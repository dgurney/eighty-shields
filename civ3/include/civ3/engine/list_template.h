// The common links of the engine's name, palette and popup picture lists.
#pragma once

#include "civ3/engine/arena.h"
#include "civ3/engine/flc.h"
#include "civ3/guest/bytes.h"
#include "civ3/ui/name_list.h"

namespace civ3 {

struct ListItemKind {
	uint32_t size, vbtable, vtable;
};

namespace list_template {

struct LinksLayout {
	vptr vtable, vbtable;
	gaddr<PaletteListNode> head, cursor;
	int32_t count, index;
	gaddr<Arena> arena;
};
static_assert(offsetof(LinksLayout, head) == offsetof(NameListLayout, first));
static_assert(offsetof(LinksLayout, cursor) == offsetof(NameListLayout, cursor));
static_assert(offsetof(LinksLayout, index) == offsetof(NameListLayout, index));
static_assert(offsetof(LinksLayout, arena) == offsetof(NameListLayout, arena));
static_assert(offsetof(LinksLayout, head) == offsetof(PaletteListLayout, head));
static_assert(offsetof(LinksLayout, cursor) == offsetof(PaletteListLayout, current));
static_assert(offsetof(LinksLayout, index) == offsetof(PaletteListLayout, last));
static_assert(offsetof(LinksLayout, arena) == offsetof(PaletteListLayout, arena));

struct Links : View<Links, LinksLayout> {
	using View::View;
	CIV3_FIELDS(vtable, vbtable, head, cursor, count, index, arena)
	CIV3_VIRTUAL(fill_item, 0, void(gaddr<void>))
};

// The item and node constructors inlined by add (0x004017e0 and
// 0x00401130). Each item's virtual base is the last field of its layout.
inline gaddr<void> make(rc::Cpu& c, uint32_t size, Arena arena, Vtable vbtable, Vtable vtable) {
	const gaddr<void> object(new_in_arena(c, size, arena.addr));
	if (!object.addr) return object;
	const Bytes bytes(c, object);
	const VptrField table = bytes.at<vptr>(0);
	table.set(vbtable);
	const ArenaVirtualBase base = bytes.at<ArenaVirtualBase>(size - sizeof(ArenaVirtualBaseLayout));
	base.vtable() = CIV3_VTABLE(arena_object_vtable);
	base.arena() = flc_object_arena(c);
	flc_object_arena(c) = 0;
	table.virtual_base<ArenaVirtualBase>(1).vtable() = vtable;
	return object;
}

// If allocating a node or an item fails, add leaves the list as far as it
// got. In particular, the old tail's next is written before the null check.
inline uint32_t add(rc::Cpu& c, Links list, uint32_t id, uint32_t item_size, Vtable item_vbtable, Vtable item_vtable) {
	constexpr uint32_t out_of_memory = 4;
	const auto arena = [&] {
		if (list.arena()) return *list.arena();
		return Arena(c, list.vbtable().virtual_base<ArenaVirtualBase>(1).arena());
	};
	const auto new_node = [&] {
		return PaletteListNode(c, make(c, PaletteListNode::size, arena(),
		                              CIV3_VTABLE(name_node_vbtable), CIV3_VTABLE(name_node_vtable)).addr);
	};
	const bool empty = !list.count();
	const PaletteListNode first = *list.head();
	const PaletteListNode node = new_node();
	if (empty) {
		list.head() = node;
		if (!node) return out_of_memory;
		node.key() = id;
		node.next() = node.addr;
		node.prev() = node.addr;
	} else {
		const PaletteListNode last(c, first.prev());
		last.next() = node.addr;
		if (!node) return out_of_memory;
		node.prev() = last.addr;
		node.next() = first.addr;
		first.prev() = node.addr;
		list.cursor() = node;
		node.key() = id;
	}
	const gaddr<void> item = make(c, item_size, arena(), item_vbtable, item_vtable);
	node.item() = item.addr;
	if (!item.addr) return out_of_memory;
	list.fill_item(c, item);
	if (empty) list.cursor() = node;
	list.index() = list.count();
	list.count() += 1;
	return 0;
}

// The name and picture list callers still expose their original signatures.
inline uint32_t add(rc::Cpu& c, uint32_t self, uint32_t id, const ListItemKind& kind) {
	return add(c, Links(c, self), id, kind.size, Vtable{kind.vbtable}, Vtable{kind.vtable});
}

} // namespace list_template
} // namespace civ3
