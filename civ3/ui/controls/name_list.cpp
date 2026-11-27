#include "civ3/crt/runtime.h"
#include "civ3/engine/arena.h"
#include "civ3/engine/drawing.h"
#include "civ3/engine/list_template.h"
#include "civ3/guest/bytes.h"
#include "civ3/ui/name_list.h"

#include <cstring>
#include <strings.h>

namespace civ3::ui {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

// Matches original cdq/xor/sub magnitude where INT32_MIN stays negative.
int32_t magnitude(int32_t at) {
	const uint32_t sign = at < 0 ? 0xffffffffu : 0;
	return static_cast<int32_t>((u32(at) ^ sign) - sign);
}

bool seek_index(NameList list, int32_t k) {
	const int32_t count = list.count();
	if (k > count - 1) return false;
	list.cursor() = list.first();
	if (k >= 0) {
		for (int32_t n = k; n > 0; --n) list.cursor() = list.at_cursor().next();
		list.index() = k;
		return true;
	}
	const int32_t back = -k;
	if (back > count) return false;
	for (int32_t n = back; n > 0; --n) list.cursor() = list.at_cursor().prev();
	list.index() = count + k;
	return true;
}

int32_t swap(NameList self, int32_t a, int32_t b) {
	if (!name_list_seek(self, a)) return 0;
	const NameNode x = self.at_cursor();
	if (!name_list_seek(self, b)) return 0;
	const NameNode y = self.at_cursor();
	// Matches original XOR swap (zeros id if a == b).
	x.id() ^= y.id();
	y.id() ^= x.id();
	x.id() ^= y.id();
	const gaddr<NameItem> item = x.item().get();
	x.item().set(y.item().get());
	y.item().set(item);
	return 1;
}

template <class V> void delete_through_base(V object) {
	object.vbtable().template virtual_base<ArenaVirtualBase>(1).destroy(1u);
}

gaddr<void> delete_arena_object(gaddr<void> object, ArenaVirtualBase base, uint32_t flags, bool may_be_null) {
	const gaddr<Arena> arena = base.arena();
	base.vtable() = CIV3_VTABLE(arena_object_vtable);
	object_arena().set(arena);
	if ((flags & 1) && (object || !may_be_null)) {
		if (!arena) crt::free(object);
		object_arena() = nullptr;
	}
	return object;
}

ArenaVirtualBase virtual_base(NameList self) {
	return self.vbtable().virtual_base<ArenaVirtualBase>(1);
}

void set_base_vtables(NameList self, Vtable table = CIV3_VTABLE(name_list_base_vtable), Vtable base = CIV3_VTABLE(name_list_base_vbase_vtable)) {
	self.vtable() = table;
	virtual_base(self).vtable() = base;
}

gaddr<void> delete_list_base(ArenaVirtualBase base, uint32_t flags, Vtable vtable, Vtable vbase_vtable) {
	const NameList self = civ3::containing<NameList>(base, NameList::base_size);
	set_base_vtables(self, vtable, vbase_vtable);
	name_list_clear(self);
	self.index() = 0;
	return delete_arena_object(self.ptr(), base, flags, true);
}

} // namespace

void name_list_clear(NameList self) {
	if (!self.first()) return;
	for (int32_t i = 0; i < self.count(); ++i) {
		const NameNode node(self.first().get());
		self.cursor() = node.next().get();
		const NameItem item = *node.item();
		self.free_item(item);
		if (item) delete_through_base(item);
		NameNode(self.first().get()).item() = nullptr;
		if (self.first()) delete_through_base(NameNode(self.first()));
		self.first() = self.cursor().get();
	}
	self.first() = 0;
	self.index() = 0;
	self.count() = 0;
}

// 0x00401540
void name_list_remove_cursor(NameList self) {
	if (!self.first()) return;
	const NameNode at = self.at_cursor();
	NameNode(at.next().get()).prev() = at.prev().get();
	NameNode(at.prev().get()).next() = at.next().get();
	const NameNode node = self.at_cursor();
	if (node == self.first()) self.first() = node.next().get();
	self.cursor() = node.next().get();
	const NameItem item = *node.item();
	self.free_item(item);
	if (item) delete_through_base(item);
	node.item() = nullptr;
	delete_through_base(node);
	const int32_t count = self.count() - 1;
	self.count() = count;
	if (count == 0) self.first() = 0;
	if (self.index() > count - 1) self.index() = count - 1;
}

NameList name_list_base_construct(NameList self, int32_t complete) {
	if (complete) {
		self.vbtable() = CIV3_VTABLE(name_list_base_vbtable);
		const ArenaVirtualBase base = self.member_at<ArenaVirtualBase>(NameList::base_size);
		base.vtable() = CIV3_VTABLE(arena_object_vtable);
		base.arena() = object_arena().get();
		civ3::object_arena().set(nullptr);
	}
	set_base_vtables(self);
	self.first() = 0;
	self.cursor() = 0;
	self.count() = 0;
	self.index() = 0;
	self.arena() = 0;
	return self;
}

void name_list_base_destruct(NameList self) {
	set_base_vtables(self);
	name_list_clear(self);
	self.index() = 0;
}

NameList name_list_construct(NameList self, int32_t complete) {
	if (complete) {
		self.vbtable() = CIV3_VTABLE(name_list_vbtable);
		self.base_vtable() = CIV3_VTABLE(arena_object_vtable);
		self.base_arena() = civ3::object_arena().get();
		civ3::object_arena().set(nullptr);
	}
	const ArenaVirtualBase base = virtual_base(self);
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

void name_list_destruct_base(NameList self) {
	arena_list_destruct(self.base_vtable().ptr());
	self.base_vtable() = CIV3_VTABLE(arena_object_vtable);
	civ3::object_arena().set(self.base_arena());
}

int32_t name_list_count(NameList self) { return self.count(); }

int32_t name_list_seek(NameList self, int32_t at) {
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

gaddr<NameItem> name_list_next(NameList self) {
	if (!self.first()) return nullptr;
	self.advance();
	return self.at_cursor().item().get();
}

int32_t name_list_cursor_id(NameList self) { return self.first() ? self.at_cursor().id().get() : 0; }

gaddr<char> name_list_cursor_name(NameList self) {
	return self.first() ? self.current().name().get().as<char>() : nullptr;
}

int32_t name_list_add_named(NameList self, gaddr<const char> name, int32_t id, uint32_t unknown_20, uint32_t tag) {
	self.name().set(name.as<int8_t>());
	self.unknown_20() = unknown_20;
	self.tag() = tag;
	return static_cast<int32_t>(name_list_add(self, id));
}

// 0x0061b850
uint32_t name_list_add_first(NameList list, gaddr<const char> name, int32_t id, uint32_t metadata, uint32_t tag) {
	list.name().set(name.as<int8_t>());
	list.unknown_20() = metadata;
	list.tag() = tag;
	const uint32_t result = name_list_add(list, id);
	if (result) return result;
	int32_t slot = list.count();
	for (int32_t i = list.count() - 1; i > 0; --i, --slot) {
		if (!seek_index(list, i)) continue;
		const int32_t count = list.count();
		const int32_t j = slot % count;
		const NameNode a(list.cursor());
		if (!seek_index(list, j)) continue;
		const NameNode b(list.cursor());
		a.id() = a.id() ^ b.id();
		b.id() = b.id() ^ a.id();
		a.id() = a.id() ^ b.id();
		const gaddr<NameItem> item = a.item().get();
		a.item().set(b.item().get());
		b.item().set(item);
	}
	return 0;
}

void name_list_sort(NameList self, int32_t mode) {
	for (int32_t i = 0; i < self.count() - 1; ++i) {
		name_list_seek(self, i);
		gaddr<char> best = name_list_cursor_name(self);
		int32_t best_at = i;
		for (int32_t j = i + 1; j < self.count(); ++j) {
			const gaddr<int8_t> name = name_list_next(self) ? self.current().name().get() : 0;
			const char* const left = reinterpret_cast<const char*>(Bytes(name).contiguous_data());
			const char* const right = reinterpret_cast<const char*>(Bytes(best).contiguous_data());
			const int order = mode == 1 ? strcasecmp(left, right) : std::strcmp(left, right);
			if (order < 0) {
				best = name_list_cursor_name(self);
				best_at = self.index();
			}
		}
		if (best_at != i) swap(self, best_at, i);
	}
}

int32_t name_list_fill_item(NameList self, NameItem item) {
	if (self.name()) {
		const uint32_t size = static_cast<uint32_t>(Bytes(self.name()).str().size()) + 1;
		const gaddr<void> copy = self.arena() ? engine::arena_alloc(Arena(self.arena()), static_cast<int32_t>(size))
		                                      : crt::malloc(size);
		item.name().set(copy.as<int8_t>());
		if (!copy) return 4;
		Bytes(copy).strcpy(Bytes(self.name()));
	}
	item.unknown_8() = self.unknown_20().get().integer();
	item.tag() = self.tag();
	return 0;
}

void name_list_free_item(NameList self, NameItem item) {
	if (item.name() && !self.arena()) {
		crt::free(gaddr<void>(item.name().get()));
		item.name() = nullptr;
	}
}

uint32_t name_list_add(NameList self, int32_t id) {
	return list_template::add(self.as<list_template::Links>(), static_cast<uint32_t>(id),
	                          sizeof(NameItemLayout), CIV3_VTABLE(name_item_vbtable), CIV3_VTABLE(name_item_vtable));
}

uint32_t picture_list_add(NameList self, uint32_t id) {
	return list_template::add(self.as<list_template::Links>(), id, sizeof(PictureItemLayout),
	                          CIV3_VTABLE(picture_item_vbtable), CIV3_VTABLE(picture_item_vtable));
}

void name_list_virtual_base_destruct(gaddr<void> base) {
	name_list_base_destruct(NameList((base - NameList::base_size).as<NameList>()));
}

gaddr<void> name_list_base_delete(ArenaVirtualBase base, uint32_t flags) {
	return delete_list_base(base, flags, CIV3_VTABLE(name_list_base_vtable), CIV3_VTABLE(name_list_base_vbase_vtable));
}

gaddr<void> palette_list_base_delete(ArenaVirtualBase base, uint32_t flags) {
	return delete_list_base(base, flags, CIV3_VTABLE(palette_list_base_vtable), CIV3_VTABLE(palette_list_base_virtual_vtable));
}

gaddr<void> name_list_base2_delete(ArenaVirtualBase base, uint32_t flags) {
	return delete_list_base(base, flags, CIV3_VTABLE(name_list_base_vtable2), CIV3_VTABLE(name_list_base_vbase_vtable2));
}

gaddr<void> arena_object_delete(ArenaVirtualBase base, uint32_t flags) {
	return delete_arena_object(base.ptr(), base, flags, false);
}

gaddr<void> name_node_delete(ArenaVirtualBase base, uint32_t flags) {
	return delete_arena_object(NameNode::from_arena_base(base).ptr(), base, flags, true);
}

gaddr<void> name_item_delete(ArenaVirtualBase base, uint32_t flags) {
	return delete_arena_object(NameItem::from_arena_base(base).ptr(), base, flags, true);
}

gaddr<void> palette_item_delete(ArenaVirtualBase base, uint32_t flags) {
	return delete_arena_object(PaletteListItem::from_arena_base(base).ptr(), base, flags, true);
}

gaddr<void> picture_item_delete(ArenaVirtualBase base, uint32_t flags) {
	return delete_arena_object((civ3::bytes_of(base) - offsetof(PictureItemLayout, base)).ptr(), base, flags, true);
}

void arena_list_destruct(gaddr<void> arena_base) {
	const NameList list = NameList::from_arena_base(ArenaVirtualBase(arena_base.as<ArenaVirtualBase>()));
	list.vtable() = CIV3_VTABLE(name_list_vtable);
	virtual_base(list).vtable() = CIV3_VTABLE(name_list_vbase_vtable);
	name_list_clear(list);
	list.index() = 0;
	set_base_vtables(list);
	name_list_clear(list);
	list.index() = 0;
}

gaddr<void> name_list_vbase_delete(ArenaVirtualBase base, uint32_t flags) {
	const gaddr<void> list = NameList::from_arena_base(base).ptr().as<void>();
	arena_list_destruct(base.ptr());
	return delete_arena_object(list, base, flags, true);
}

} // namespace civ3::ui
