// The engine's list template, of which the game has an instance per item
// type: the name lists (name_list.h), the palette lists (drawing.h) and the
// pictures' lists of the popups. Each list is laid out alike: its vtable and
// vbtable, its circle of nodes with a cursor, its count and the cursor's
// index, the arena it makes its nodes and items in (or none), and a
// virtual base whose arena takes the place of the list's where that has
// none. Its nodes (0x1c bytes, name_list.h's NameNode) are the same in
// every instance; the items differ in size and vtables, and each ends with
// its arena's virtual base (a vtable and the arena it was made in).
#pragma once

#include "civ3/engine/arena.h"
#include "civ3/guest/override.h"

namespace civ3 {

// An instance's items: their size and their vbtable's and vbase's vtable.
struct ListItemKind {
	uint32_t size, vbtable, vtable;
};

namespace list_template {

// The list's fields, by offset.
constexpr uint32_t vbtable_at = 0x04, first_at = 0x08, cursor_at = 0x0c, count_at = 0x10, index_at = 0x14,
                   arena_at = 0x18;
// The node's.
constexpr uint32_t node_size = 0x1c, node_id_at = 0x04, node_item_at = 0x08, node_next_at = 0x0c,
                   node_prev_at = 0x10;
// add's error where a block could not be had.
constexpr uint32_t out_of_memory = 4;

// An object of `size` bytes with a virtual base made in `arena`
// (new_in_arena), its constructor inlined: its vbtable, its arena base's
// vtable and the arena it was made in, then its virtual base's vtable. 0
// where malloc fails.
inline uint32_t make(rc::Cpu& c, uint32_t size, uint32_t arena, uint32_t vbtable, uint32_t vtable) {
	const uint32_t object = new_in_arena(c, size, arena);
	if (!object) return 0;
	rc::wr32(c.mem, object, vbtable);
	rc::wr32(c.mem, object + size - 8, globals::arena_object_vtable);
	rc::wr32(c.mem, object + size - 4, rc::rd32(c.mem, globals::object_arena));
	rc::wr32(c.mem, globals::object_arena, 0);
	rc::wr32(c.mem, object + rc::rd32(c.mem, vbtable + 4), vtable);
	return object;
}

// add(id): a node of `id` with a new item appended (the first node, in a
// circle of its own, for an empty list, which becomes the cursor after the
// item's fill; another before it), the item
// filled from the list's staged fields (its vtable's slot 0, whose result
// is not looked at), and the count grown. 0, or out_of_memory where the
// node or the item could not be made, which leaves the list as far as it
// got.
inline uint32_t add(rc::Cpu& c, uint32_t self, uint32_t id, const ListItemKind& kind) {
	const auto rd = [&](uint32_t at) { return rc::rd32(c.mem, at); };
	const auto wr = [&](uint32_t at, uint32_t v) { rc::wr32(c.mem, at, v); };
	// The arena of the list's virtual base, where the list has none.
	const auto arena = [&] {
		const uint32_t own = rd(self + arena_at);
		return own ? own : rd(self + 8 + rd(rd(self + vbtable_at) + 4));
	};
	const auto new_node = [&] { return make(c, node_size, arena(), globals::name_node_vbtable, globals::name_node_vtable); };
	uint32_t node;
	const bool empty = !rd(self + count_at);
	if (const uint32_t first = rd(self + first_at); empty) {
		node = new_node();
		wr(self + first_at, node);
		if (!node) return out_of_memory;
		wr(node + node_id_at, id);
		wr(node + node_next_at, node);
		wr(node + node_prev_at, node);
	} else {
		node = new_node();
		const uint32_t last = rd(first + node_prev_at);
		wr(last + node_next_at, node);
		if (!node) return out_of_memory;
		wr(node + node_prev_at, last);
		wr(node + node_next_at, first);
		wr(first + node_prev_at, node);
		wr(self + cursor_at, node);
		wr(node + node_id_at, id);
	}
	const uint32_t item = make(c, kind.size, arena(), kind.vbtable, kind.vtable);
	wr(node + node_item_at, item);
	if (!item) return out_of_memory;
	call_virtual(c, self, 0, {item});
	if (empty) wr(self + cursor_at, node);
	wr(self + index_at, rd(self + count_at));
	wr(self + count_at, rd(self + count_at) + 1);
	return 0;
}

} // namespace list_template
} // namespace civ3
