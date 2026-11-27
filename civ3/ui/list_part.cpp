// The list part: the list box's and the popups' choices' second virtual
// base, which holds the rows (a name list) and the box's place and look. Its
// defaults come from the image and from what the startup's setters left.
//
// The original inlines the name list's clear in each of its functions: its
// rows' items and nodes are deleted through their virtual bases' deleting
// destructors, after the list's slot 4 frees an item's name.
#include "civ3/engine/arena.h"
#include "civ3/ui/native/list_part.h"
#include "civ3/ui/name_list.h"
#include "platform/input.h"
#include "civ3/ui/list_part.h"

#include "civ3/crt/runtime.h"
#include "civ3/guest/override.h"

#include "civ3/ui/scroll_bar.h"

namespace civ3::ui {
namespace {

CIV3_GLOBAL(image_defaults, list_part_image_defaults, ListPartImageDefaults);
CIV3_GLOBAL_ALIAS(list_color_defaults, list_part_image_defaults, image_defaults(::civ3::GlobalMemory{}).native().colors);
CIV3_GLOBAL_ALIAS(unknown_0074cf90, list_part_image_defaults, image_defaults(::civ3::GlobalMemory{}).native().flags);
CIV3_GLOBAL(live_defaults, list_part_live_defaults, ListPartLiveDefaults);
CIV3_GLOBAL_ALIAS(list_font_defaults, list_part_live_defaults, live_defaults(::civ3::GlobalMemory{}).native().fonts);

// The deleting destructor of the object whose virtual base's vbtable entry
// is at `vbtable`'s second word: the virtual base's slot 0, with 1.
template <class Object>
void delete_through_base(rc::Cpu& c, Object object) {
	object.vbtable().template virtual_base<ArenaVirtualBase>(1).destroy(c, 1);
}

// The rows emptied and made in `arena` (0 for the heap).
void reset_rows(rc::Cpu& c, NameList rows, gaddr<Arena> arena) {
	name_list_clear_inline(c, rows);
	rows.arena() = arena;
	rows.index() = 0;
}

// The arena of `bytes` (0 for none, the heap), resized: whether it failed.
bool resize(rc::Cpu& c, ListBoxBase self, int32_t bytes, gaddr<Arena>& arena) {
	arena = nullptr;
	if (!bytes) return false;
	arena = self.arena().ptr();
	return direct<engine::arena_resize>(c, self.arena(), static_cast<uint32_t>(bytes)) != 0;
}

// The defaults that the constructor and the reset set.
void set_defaults(rc::Cpu& c, ListBoxBase self) {
	const ListPartImageDefaults image = image_defaults(c);
	const ListPartLiveDefaults live = live_defaults(c);
	self.flags() = image.flags();
	self.x() = 0;
	self.y() = 0;
	self.width() = image.width();
	self.height() = live.height();
	self.selected() = 0;
	self.hovered_row() = -1;
	self.top_margin() = 0;
	self.unknown_40() = 0;
	self.margin() = live.margin();
	self.gap() = image.gap();
	self.unknown_4c() = -1;
	self.text_indent() = live.text_indent();
	self.column_count() = image.column_count();
	self.most_column_rows() = image.most_column_rows();
	self.columns() = 0;
	self.column_rows() = 0;
	self.window_width() = 0;
	self.window_height() = 0;
	self.column_width() = 0;
	self.row_height() = 0;
	self.background() = image.background();
	self.frame_colors()[0] = live.frame_colors()[0];
	self.frame_colors()[1] = live.frame_colors()[1];
	self.unknown_b8() = static_cast<int32_t>(live.unknown_b8());
	self.focus_color() = live.focus_color();
	for (uint32_t i = 0; i < 3; ++i) {
		self.fonts()[i] = live.fonts()[i];
		self.text_colors()[i] = image.colors()[i];
		self.shadow_colors()[i] = image.shadows()[i];
		self.shadow_dx()[i] = image.dx()[i];
		self.shadow_dy()[i] = image.dy()[i];
	}
	self.allocation_bytes() = -1;
}

} // namespace

// The name list's clear, inlined: each node's item given to the list's slot
// 4, then deleted, and the node deleted; the list then empty.
void name_list_clear_inline(rc::Cpu& c, NameList rows) {
	if (rows.first()) {
		for (int32_t i = 0; i < rows.count(); ++i) {
			const NameNode node(c, rows.first().get());
			rows.cursor() = node.next().get();
			const NameItem item = *node.item();
			rows.free_item(c, item);
			if (item) delete_through_base(c, item);
			NameNode(c, rows.first().get()).item() = nullptr;
			if (rows.first()) delete_through_base(c, NameNode(c, rows.first()));
			rows.first() = rows.cursor().get();
		}
		rows.first() = 0;
		rows.index() = 0;
		rows.count() = 0;
	}
	rows.index() = 0;
}

// The constructor: its arena, its rows (a complete name list, whose
// virtual base takes the arena of the object being made) and the defaults.
ListBoxBase list_part_construct(rc::Cpu& c, ListBoxBase self) {
	direct<engine::arena_construct>(c, self.arena());
	const NameList rows = self.rows();
	rows.vbtable() = CIV3_VTABLE(name_list_vbtable);
	rows.base_vtable() = CIV3_VTABLE(arena_object_vtable);
	rows.base_arena() = civ3::object_arena(c).get();
	civ3::object_arena(c).set(0);
	rows.first() = 0;
	rows.cursor() = 0;
	rows.count() = 0;
	rows.index() = 0;
	rows.arena() = 0;
	rows.vtable() = CIV3_VTABLE(name_list_vtable);
	rows.base_vtable() = CIV3_VTABLE(name_list_vbase_vtable);
	self.vtable() = CIV3_VTABLE(list_part_vtable);
	set_defaults(c, self);
	return self;
}

// The destructor: the reset, the rows' destruction through their classes'
// (the list's, which clears them, then its base's, which clears them again)
// and the arena's. The virtual base gives the arena it held back as the
// one being deleted.
void list_part_destruct(rc::Cpu& c, ListBoxBase self) {
	self.vtable() = CIV3_VTABLE(list_part_vtable);
	direct<list_part_reset>(c, self);
	const NameList rows = self.rows();
	rows.vtable() = CIV3_VTABLE(name_list_vtable);
	rows.base_vtable() = CIV3_VTABLE(name_list_vbase_vtable);
	civ3::direct<civ3::ui::name_list_clear>(c, rows);
	rows.index() = 0;
	rows.vtable() = CIV3_VTABLE(name_list_base_vtable);
	rows.base_vtable() = CIV3_VTABLE(name_list_base_vbase_vtable);
	name_list_clear_inline(c, rows);
	rows.base_vtable() = CIV3_VTABLE(arena_object_vtable);
	civ3::object_arena(c).set(rows.base_arena());
	direct<engine::arena_destruct>(c, self.arena());
}

ListBoxBase list_part_delete(rc::Cpu& c, ListBoxBase self, uint8_t flags) {
	direct<list_part_destruct>(c, self);
	if (flags & 1) direct<crt::operator_delete>(c, self.ptr());
	return self;
}

// The reset: the rows emptied, the arena's buffer freed and the defaults.
void list_part_reset(rc::Cpu& c, ListBoxBase self) {
	name_list_clear_inline(c, self.rows());
	direct<engine::arena_reset>(c, self.arena());
	self.external_arena() = 0;
	set_defaults(c, self);
}

// The rows made ready for adding to: emptied, in the arena of the size set
// (the heap for 0). 1 if none is set, 4 if the arena cannot have it.
uint32_t list_part_prepare(rc::Cpu& c, ListBoxBase self) {
	if (self.allocation_bytes() < 0) return 1;
	name_list_clear_inline(c, self.rows());
	gaddr<Arena> arena;
	if (resize(c, self, self.allocation_bytes(), arena)) return 4;
	reset_rows(c, self.rows(), arena);
	return 0;
}

// The bounds in the parent and the rows' arena's size, after a reset: 0, or
// 4 if the arena cannot have them.
uint32_t list_part_set_bounds(rc::Cpu& c, ListBoxBase self, int32_t x, int32_t y, int32_t width, int32_t height,
                           int32_t bytes) {
	direct<list_part_reset>(c, self);
	self.x() = x;
	self.y() = y;
	self.width() = width;
	self.height() = height;
	self.flags() |= 3;
	self.allocation_bytes() = bytes;
	gaddr<Arena> arena;
	if (resize(c, self, bytes, arena)) return 4;
	reset_rows(c, self.rows(), arena);
	return 0;
}

// The same from a rectangle: 3 for none.
uint32_t list_part_set_bounds_rect(rc::Cpu& c, ListBoxBase self, UiRect rect, int32_t bytes) {
	if (!rect) return 3;
	const auto u = [](int32_t v) { return static_cast<uint32_t>(v); };
	return direct<list_part_set_bounds>(c, self, rect.left(), rect.top(),
	                                 static_cast<int32_t>(u(rect.right()) - u(rect.left())),
	                                 static_cast<int32_t>(u(rect.bottom()) - u(rect.top())), bytes);
}

// The rows' arena's size alone, after a reset.
uint32_t list_part_set_allocation(rc::Cpu& c, ListBoxBase self, int32_t bytes) {
	direct<list_part_reset>(c, self);
	self.allocation_bytes() = bytes;
	gaddr<Arena> arena;
	if (resize(c, self, bytes, arena)) return 4;
	reset_rows(c, self.rows(), arena);
	return 0;
}

// The rows made in an arena of the owner's, after a reset.
uint32_t list_part_set_arena(rc::Cpu& c, ListBoxBase self, gaddr<Arena> arena) {
	direct<list_part_reset>(c, self);
	self.allocation_bytes() = -1;
	self.external_arena() = arena;
	reset_rows(c, self.rows(), arena);
	return 0;
}

// A row of `text` and `id` added, one line high: name_list_add's result, or
// 3 for no text.
uint32_t choice_list_add(rc::Cpu& c, ListBoxBase self, gaddr<const char> text, int32_t id) {
	if (!text) return 3;
	const NameList rows = self.rows();
	rows.name().set(text.as<int8_t>());
	rows.unknown_20() = 0;
	rows.tag() = 1;
	return direct<name_list_add>(c, rows, id);
}

} // namespace civ3::ui

CIV3_ADAPTER(list_part_construct, civ3::ui::list_part_construct);
CIV3_ADAPTER(list_part_destruct, civ3::ui::list_part_destruct);
CIV3_ADAPTER(list_part_delete, civ3::ui::list_part_delete);
CIV3_ADAPTER(list_part_reset, civ3::ui::list_part_reset);
CIV3_ADAPTER(list_part_prepare, civ3::ui::list_part_prepare);
CIV3_ADAPTER(list_part_set_bounds, civ3::ui::list_part_set_bounds);
CIV3_ADAPTER(list_part_set_bounds_rect, civ3::ui::list_part_set_bounds_rect);
CIV3_ADAPTER(list_part_set_allocation, civ3::ui::list_part_set_allocation);
CIV3_ADAPTER(list_part_set_arena, civ3::ui::list_part_set_arena);
CIV3_ADAPTER(choice_list_add, civ3::ui::choice_list_add);

// The scroll bars' width, the system's (SM_CYHSCROLL), at startup.
uint32_t civ3::ui::scroll_bar_width_init(rc::Cpu& c) {
	const uint32_t width = platform::input::metric(c, 3);
	civ3::scroll_bar_width(c) = static_cast<int32_t>(width);
	return width;
}
CIV3_ADAPTER(scroll_bar_width_init, civ3::ui::scroll_bar_width_init);
