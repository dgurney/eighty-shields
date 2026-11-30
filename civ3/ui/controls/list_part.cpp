// The list part: the list box's and the popups' choices' second virtual
// base, which holds the rows (a name list) and the box's place and look. Its
// defaults come from the image and from what the startup's setters left.
//
// The original inlines the name list's clear in each of its functions: its
// rows' items and nodes are deleted through their virtual bases' deleting
// destructors, after the list's slot 4 frees an item's name.
#include "civ3/engine/arena.h"
#include "civ3/engine/state.h"
#include "civ3/ui/list_part.h"
#include "civ3/ui/name_list.h"
#include "platform/input.h"

#include "civ3/crt/runtime.h"
#include "civ3/guest/override.h"

#include "civ3/ui/scroll_bar.h"
#include "civ3/ui/state.h"

namespace civ3::ui {
namespace {

// The rows emptied and made in `arena` (0 for the heap).
void reset_rows(NameList* rows, Arena* arena) {
	rows->clear_inline();
	rows->arena = arena;
	rows->index = 0;
}

// The arena of `bytes` (0 for none, the heap), resized: whether it failed.
bool resize(ListBoxBase* self, int32_t bytes, Arena*& arena) {
	arena = nullptr;
	if (!bytes) return false;
	arena = &self->arena;
	return engine::arena_resize(&self->arena, static_cast<uint32_t>(bytes)) != 0;
}

// The defaults that the constructor and the reset set.
void set_defaults(ListBoxBase* self) {
	ListPartImageDefaults& image = list_image_defaults();
	ListPartLiveDefaults& live = list_live_defaults();
	self->flags = image.flags;
	self->x = 0;
	self->y = 0;
	self->width = image.width;
	self->height = live.height;
	self->selected = 0;
	self->hovered_row = -1;
	self->top_margin = 0;
	self->unknown_40 = 0;
	self->margin = live.margin;
	self->gap = image.gap;
	self->unknown_4c = -1;
	self->text_indent = live.text_indent;
	self->column_count = image.column_count;
	self->most_column_rows = image.most_column_rows;
	self->columns = 0;
	self->column_rows = 0;
	self->window_width = 0;
	self->window_height = 0;
	self->column_width = 0;
	self->row_height = 0;
	self->background = image.background;
	self->frame_colors[0] = live.frame_colors[0];
	self->frame_colors[1] = live.frame_colors[1];
	self->unknown_b8 = static_cast<int32_t>(live.unknown_b8);
	self->focus_color = live.focus_color;
	for (uint32_t i = 0; i < 3; ++i) {
		self->fonts[i] = live.fonts[i];
		self->text_colors[i] = image.colors[i];
		self->shadow_colors[i] = image.shadows[i];
		self->shadow_dx[i] = image.dx[i];
		self->shadow_dy[i] = image.dy[i];
	}
	self->allocation_bytes = -1;
}

} // namespace

} // namespace civ3::ui

// The name list's clear, inlined: each node's item given to the list's slot
// 4, then deleted, and the node deleted; the list then empty.
void civ3::NameList::clear_inline() {
	NameList* rows = this;
	rows->clear();
	rows->index = 0;
}

namespace civ3::ui {

// The constructor: its arena, its rows (a complete name list, whose
// virtual base takes the arena of the object being made) and the defaults.
ListBoxBase* list_part_construct(ListBoxBase* self) {
	engine::arena_construct(&self->arena);
	name_list_construct(&self->rows);
	new (self) ListBoxBase;
	set_defaults(self);
	return self;
}

// The destructor: the reset, the rows' destruction through their classes'
// (the list's, which clears them, then its base's, which clears them again)
// and the arena's. The virtual base gives the arena it held back as the
// one being deleted.
void list_part_destruct(ListBoxBase* self) {
	new (self) ListBoxBase;
	list_part_reset(self);
	self->rows.destruct_base();
	engine::arena_destruct(&self->arena);
}

ListBoxBase* list_part_delete(ListBoxBase* self, uint8_t flags) {
	list_part_destruct(self);
	if (flags & 1) crt::operator_delete(self);
	return self;
}

// The reset: the rows emptied, the arena's buffer freed and the defaults.
void list_part_reset(ListBoxBase* self) {
	self->rows.clear_inline();
	engine::arena_reset(&self->arena);
	self->external_arena = 0;
	set_defaults(self);
}

// The rows made ready for adding to: emptied, in the arena of the size set
// (the heap for 0). 1 if none is set, 4 if the arena cannot have it.
uint32_t list_part_prepare(ListBoxBase* self) {
	if (self->allocation_bytes < 0) return 1;
	self->rows.clear_inline();
	Arena* arena;
	if (resize(self, self->allocation_bytes, arena)) return 4;
	reset_rows(&self->rows, arena);
	return 0;
}

// The bounds in the parent and the rows' arena's size, after a reset: 0, or
// 4 if the arena cannot have them.
uint32_t list_part_set_bounds(ListBoxBase* self, int32_t x, int32_t y, int32_t width, int32_t height, int32_t bytes) {
	list_part_reset(self);
	self->x = x;
	self->y = y;
	self->width = width;
	self->height = height;
	self->flags |= 3;
	self->allocation_bytes = bytes;
	Arena* arena;
	if (resize(self, bytes, arena)) return 4;
	reset_rows(&self->rows, arena);
	return 0;
}

// The same from a rectangle: 3 for none.
uint32_t list_part_set_bounds_rect(ListBoxBase* self, UiRect* rect, int32_t bytes) {
	if (!rect) return 3;
	return list_part_set_bounds(self, rect->left, rect->top, rect->right - rect->left, rect->bottom - rect->top, bytes);
}

// The rows' arena's size alone, after a reset.
uint32_t list_part_set_allocation(ListBoxBase* self, int32_t bytes) {
	list_part_reset(self);
	self->allocation_bytes = bytes;
	Arena* arena;
	if (resize(self, bytes, arena)) return 4;
	reset_rows(&self->rows, arena);
	return 0;
}

// The rows made in an arena of the owner's, after a reset.
uint32_t list_part_set_arena(ListBoxBase* self, Arena* arena) {
	list_part_reset(self);
	self->allocation_bytes = -1;
	self->external_arena = arena;
	reset_rows(&self->rows, arena);
	return 0;
}

// A row of `text` and `id` added, one line high: name_list_add's result, or
// 3 for no text.
uint32_t choice_list_add(ListBoxBase* self, const char* text, int32_t id) {
	if (!text) return 3;
	NameList* rows = &self->rows;
	rows->name = reinterpret_cast<int8_t*>(const_cast<char*>(text));
	rows->unknown_20 = 0;
	rows->tag = 1;
	return rows->add(id);
}

} // namespace civ3::ui

// The scroll bars' width (0x00cad4e0), the system's horizontal scroll bar's
// height (GetSystemMetrics(3)), at startup.
uint32_t civ3::ui::scroll_bar_width_init() {
	const uint32_t width = platform::input::scroll_bar_height;
	civ3::scroll_bar_width() = static_cast<int32_t>(width);
	return width;
}
