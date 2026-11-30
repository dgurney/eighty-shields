#include "civ3/engine/arena.h"
#include "civ3/engine/state.h"
#include "civ3/ui/name_list.h"
#include "civ3/engine/drawing.h"
#include "civ3/engine/window.h"
#include "civ3/engine/sprites.h"
#include "civ3/engine/text.h"
#include "civ3/guest/frame.h"
#include "civ3/engine/flc.h"
#include "civ3/ui/choice_grid.h"
#include "civ3/text.h"
#include "civ3/raw.h"
#include "civ3/ui/list_part.h"
#include "civ3/ui/regions.h"
#include "civ3/crt/runtime.h"
#include "civ3/guest/override.h"
#include "civ3/ui/list_box.h"
#include "civ3/ui/state.h"

#include <cstdlib>
#include <cstring>

namespace {

namespace crt = civ3::crt;

using civ3::ChoiceGrid;
using civ3::NameList;

civ3::ListBoxBase* part_of(ChoiceGrid* grid) { return grid->part(); }
civ3::Surface* surface_of(ChoiceGrid* grid) { return &grid->form()->surface; }

bool seek(NameList* list, int32_t at) {
	const int32_t count = list->count;
	if (at > count - 1) return false;
	list->cursor = list->first;
	if (at < 0) {
		int32_t steps = -at;
		if (steps > count) return false;
		for (; steps > 0; --steps) list->cursor = list->at_cursor()->prev;
		list->index = count + at;
	} else {
		for (int32_t steps = at; steps > 0; --steps) list->cursor = list->at_cursor()->next;
		list->index = at;
	}
	return true;
}

// Picture list stores Sprite pointers in NameItem::name.
civ3::Sprite* sprite_of(NameList* list) {
	return civ3::cast<civ3::Sprite*>(list->first ? list->current()->name : civ3::gaddr<int8_t>(nullptr));
}

// With no nodes the original reads the name field of a null item.
civ3::gaddr<int8_t> cursor_item_word(NameList* list) {
	return list->first ? list->current()->name : static_cast<civ3::NameItem*>(nullptr)->name;
}

void styles_from_part(ChoiceGrid* grid) {
	civ3::ListBoxBase* part = part_of(grid);
	const auto set = [&]<auto fn>(uint32_t k) {
		fn(surface_of(grid), static_cast<uint32_t>(part->text_colors[static_cast<int32_t>(k)]), static_cast<uint32_t>(part->shadow_colors[static_cast<int32_t>(k)]), static_cast<uint32_t>(part->shadow_dx[static_cast<int32_t>(k)]), static_cast<uint32_t>(part->shadow_dy[static_cast<int32_t>(k)]));
	};
	set.operator()<civ3::engine::surface_set_style0>(0);
	set.operator()<civ3::engine::surface_set_style_braces>(1);
	set.operator()<civ3::engine::surface_set_style_brackets>(2);
	civ3::engine::surface_set_font(surface_of(grid), civ3::cast<civ3::DrawingFont*>(part->fonts[0]), civ3::cast<civ3::DrawingFont*>(part->fonts[1]), civ3::cast<civ3::DrawingFont*>(part->fonts[2]), nullptr);
}

void styles_from_defaults(ChoiceGrid* grid, bool font_too) {
	civ3::ListPartImageDefaults& image = civ3::list_image_defaults();
	const auto set = [&]<auto fn>(uint32_t k) {
		fn(surface_of(grid), static_cast<uint32_t>(image.colors[k]), static_cast<uint32_t>(image.shadows[k]), static_cast<uint32_t>(image.dx[k]), static_cast<uint32_t>(image.dy[k]));
	};
	set.operator()<civ3::engine::surface_set_style0>(0);
	set.operator()<civ3::engine::surface_set_style_braces>(1);
	set.operator()<civ3::engine::surface_set_style_brackets>(2);
	if (!font_too) return;
	civ3::ListPartLiveDefaults& live = civ3::list_live_defaults();
	civ3::engine::surface_set_font(surface_of(grid), civ3::cast<civ3::DrawingFont*>(live.fonts[0]), civ3::cast<civ3::DrawingFont*>(live.fonts[1]), civ3::cast<civ3::DrawingFont*>(live.fonts[2]), nullptr);
}

void set_name_vtables(NameList* list, civ3::Vtable instance, civ3::Vtable virtual_base) {
	list->vtable = instance;
	civ3::virtual_base<civ3::ArenaVirtualBase*>(&list->vbtable, 1)->vtable = virtual_base;
}

void set_vtables(ChoiceGrid* grid) {
	civ3::Form* form = grid->form();
	civ3::ListBoxBase* part = grid->part();
	form->window.vtable = CIV3_VTABLE(choice_grid_form_vtable);
	form->surface.vtable = CIV3_VTABLE(choice_grid_surface_vtable);
	part->vtable = CIV3_VTABLE(choice_grid_part_vtable);
	civ3::vtordisp(form) = static_cast<int32_t>(civ3::raw_bytes(form) - civ3::raw_bytes(grid->fixed_form()));
	civ3::vtordisp(part) = static_cast<int32_t>(civ3::raw_bytes(part) - civ3::raw_bytes(grid->fixed_part()));
}

void reset_picture_settings(ChoiceGrid* grid) {
	grid->selected_frame = 0;
	grid->scale_num = 1;
	grid->scale_den = 1;
	grid->cell_width = 0;
	grid->cell_height = 0;
	grid->caption_width = 0;
	grid->line_height = 0;
	grid->draw_picture = nullptr;
	grid->select_picture = nullptr;
	for (uint32_t k = 0; k < 7; ++k) grid->press_handlers[k] = nullptr;
}

} // namespace

ChoiceGrid* civ3::ui::choice_grid_construct(ChoiceGrid* self, uint32_t most_derived) {
	if (most_derived) {
		self->vbtable = CIV3_VTABLE(choice_grid_vbtable);
		civ3::engine::form_construct(self->fixed_form());
		list_part_construct(self->fixed_part());
	}
	table_construct(&self->regions);
	NameList* list = &self->pictures;
	list->vbtable = CIV3_VTABLE(choice_grid_names_vbtable);
	list->base_vtable = CIV3_VTABLE(arena_object_vtable);
	list->base_arena = civ3::object_arena();
	civ3::object_arena() = nullptr;
	set_name_vtables(list, CIV3_VTABLE(name_list_base_vtable2), CIV3_VTABLE(name_list_base_vbase_vtable2));
	list->first = 0;
	list->cursor = 0;
	list->count = 0;
	list->index = 0;
	list->arena = 0;
	set_name_vtables(list, CIV3_VTABLE(choice_grid_names_vtable), CIV3_VTABLE(choice_grid_names_vbase_vtable));
	set_vtables(self);
	reset_picture_settings(self);
	self->frame_color = choice_grid_frame_color();
	styles_from_defaults(self, true);
	return self;
}
void civ3::ui::choice_grid_reset(ChoiceGrid* self) {
	civ3::engine::form_reset(self->form());
	list_part_reset(self->part());
	reset_picture_settings(self);
	name_list_clear_inline(&self->pictures);
	region_map_clear(&self->regions);
	self->frame_color = choice_grid_frame_color();
	styles_from_defaults(self, false);
	civ3::engine::surface_set_font(&self->form()->surface, nullptr, nullptr, nullptr, nullptr);
}
void civ3::ui::choice_grid_destruct(Form* form) {
	ChoiceGrid* self = ChoiceGrid::from_form(form);
	set_vtables(self);
	choice_grid_reset(self);
	NameList* list = &self->pictures;
	set_name_vtables(list, CIV3_VTABLE(name_list_base_vtable2), CIV3_VTABLE(name_list_base_vbase_vtable2));
	name_list_clear_inline(list);
	list->base_vtable = CIV3_VTABLE(arena_object_vtable);
	civ3::object_arena() = list->base_arena;
	table_destruct(&self->regions);
}
void civ3::ui::choice_grid_names_clear(gaddr<void> base) {
	NameList* list = NameList::from_arena_base(civ3::cast<civ3::ArenaVirtualBase*>(base));
	set_name_vtables(list, CIV3_VTABLE(name_list_base_vtable2), CIV3_VTABLE(name_list_base_vbase_vtable2));
	name_list_clear_inline(list);
}
NameList* civ3::ui::choice_grid_names_delete(gaddr<void> base, uint32_t flags) {
	NameList* list = NameList::from_arena_base(civ3::cast<civ3::ArenaVirtualBase*>(base));
	choice_grid_names_clear(base);
	list->base_vtable = CIV3_VTABLE(arena_object_vtable);
	civ3::Arena* arena = list->base_arena;
	civ3::object_arena() = arena;
	if ((flags & 1) && list) {
		if (!arena) crt::free(list);
		civ3::object_arena() = nullptr;
	}
	return list;
}

uint32_t civ3::ui::choice_grid_prepare(ChoiceGrid* self, int32_t bytes) {
	choice_grid_reset(self);
	styles_from_defaults(self, true);
	return list_part_set_allocation(self->part(), bytes);
}
uint32_t civ3::ui::choice_grid_set_arena(ChoiceGrid* self, Arena* arena) {
	choice_grid_reset(self);
	return list_part_set_arena(self->part(), arena);
}
uint32_t civ3::ui::popup_picture_set(ChoiceGrid* self, Sprite* picture, gaddr<const char> caption, int32_t id) {
	if (!picture) return 3;
	NameList* list = &self->pictures;
	list->name = reinterpret_cast<int8_t*>(picture);
	list->unknown_20 = 0;
	list->tag = 0;
	if (civ3::ui::picture_list_add(list, static_cast<uint32_t>(id))) return 4;
	if (!caption) return 0;
	NameList* rows = &self->part()->rows;
	rows->name = caption.as<int8_t>();
	rows->unknown_20 = 0;
	rows->tag = 0;
	return civ3::ui::name_list_add(rows, id) ? 4 : 0;
}
uint32_t civ3::ui::choice_grid_layout(ChoiceGrid* self) {
	NameList* list = &self->pictures;
	if (!static_cast<uint32_t>(list->count)) return 7;
	styles_from_part(self);
	self->caption_width = 0;
	self->cell_width = 0;
	self->cell_height = 0;
	for (int32_t left = list->count; left > 0; --left) {
		list->advance();
		civ3::Sprite* sprite = nullptr;
		if (list->cursor) sprite = civ3::cast<civ3::Sprite*>(cursor_item_word(list));
		NameList* rows = &self->part()->rows;
		rows->advance();
		gaddr<const char> caption = nullptr;
		if (rows->cursor) caption = cursor_item_word(rows).as<const char>();
		const int32_t num = self->scale_num, den = self->scale_den;
		const int32_t w = civ3::checked_div(sprite->width * num, den, "choice_grid_layout");
		if (self->cell_width <= w) self->cell_width = w;
		const int32_t h = civ3::checked_div(sprite->height * num, den, "choice_grid_layout");
		if (self->cell_height <= h) self->cell_height = h;
		const int32_t tw = static_cast<int32_t>(civ3::engine::surface_text_width(&self->form()->surface, caption));
		if (self->caption_width <= tw) self->caption_width = tw;
	}
	const int32_t lh = static_cast<int32_t>(civ3::engine::surface_line_height(&self->form()->surface));
	self->line_height = lh;
	const int32_t tall = lh > self->cell_height ? lh : self->cell_height;
	ListBoxBase* part = self->part();
	part->row_height = part->gap + tall;
	part->column_width = static_cast<uint32_t>(self->cell_width + 2 * part->margin + self->caption_width);
	const int32_t n = list->count;
	part->column_rows = static_cast<uint32_t>(n < part->most_column_rows ? n : part->most_column_rows);
	if (part->flags & 1 && part->height) {
		part->column_rows = civ3::checked_div(part->height, part->row_height, "choice_grid_layout");
		part->window_height = part->height;
	} else {
		part->window_height = static_cast<uint32_t>(part->row_height * part->column_rows + part->gap);
	}
	if (part->flags & 2 && part->width) {
		part->columns = civ3::checked_div(part->width, part->column_width, "choice_grid_layout");
		part->window_width = part->width;
		return 0;
	}
	const int32_t per = part->column_rows;
	part->columns = civ3::checked_div(per + n - 1, per, "choice_grid_layout");
	const int32_t wide = (part->column_width + part->gap) * part->columns - part->gap;
	part->window_width = part->width > wide ? part->width : wide;
	return 0;
}
uint32_t civ3::ui::choice_grid_attach(ListBoxBase* entry, Window* parent, int32_t x, int32_t y, uint32_t style) {
	if (!parent) return 3;
	ChoiceGrid* self = ChoiceGrid::from_part(entry);
	choice_grid_layout(self);
	self->part()->x = x;
	self->part()->y = y;
	if (!(parent->flags & 0x1000)) style |= 0x100000;
	civ3::ListBoxBase* columns = self->part();
	if (const uint32_t error = civ3::engine::window_create(self->form(), x, y, columns->window_width, columns->window_height, civ3::gaddr<const char>(nullptr), style, parent, nullptr, nullptr))
		return error;
	NameList* list = &self->pictures;
	civ3::ui::region_map_reset(&self->regions, static_cast<uint32_t>(list->count));
	int32_t left = 0, right = self->cell_width;
	int32_t top = std::abs(columns->row_height - self->cell_height) >> 1;
	int32_t bottom = columns->row_height + top;
	seek(list, -1);
	for (int32_t col = 0; col < columns->columns; ++col) {
		for (int32_t row = 0; row < columns->column_rows; ++row) {
			uint32_t id = 0;
			if (list->first) {
				list->advance();
				id = static_cast<uint32_t>(list->at_cursor()->id);
			}
			civ3::ui::region_map_add(&self->regions, static_cast<int32_t>(id), 0, left, top, right - left, bottom - top, civ3::gaddr<const char>(nullptr));
			top += columns->row_height;
			bottom += columns->row_height;
			if (list->index == list->count - 1) break;
		}
		if (list->index == list->count - 1) break;
		// Original resets bottom to cell_height instead of top + row_height.
		bottom = self->cell_height;
		top = std::abs(columns->row_height - bottom) >> 1;
		const int32_t step = columns->gap + columns->column_width;
		left += step;
		right += step;
	}
	styles_from_part(self);
	return 0;
}
uint32_t civ3::ui::choice_grid_attach_thunk(ListBoxBase* entry, Window* parent, int32_t x, int32_t y, uint32_t style) {
	return choice_grid_attach(civ3::adjusted_this(entry), parent, x, y, style);
}

void civ3::ui::choice_grid_draw_item(ChoiceGrid* self, int32_t at) {
	Form* parent = &*self->form()->window.parent;
	if (!parent) return;
	if (civ3::JglObject* jgl = &*civ3::the_jgl(); jgl)
		jgl->set_sprite_scale(static_cast<uint32_t>(self->scale_num), static_cast<uint32_t>(self->scale_num), static_cast<uint32_t>(self->scale_den));
	civ3::ListBoxBase* part = self->part();
	const int32_t per = part->column_rows;
	const int32_t col = civ3::checked_div(at, per, "choice_grid_draw_item");
	int32_t x = col * (part->column_width + part->gap);
	int32_t y = (at - per * col) * part->row_height + (part->gap >> 1);
	NameList* list = &self->pictures;
	if (!seek(list, at)) return;
	NameList* rows = &self->part()->rows;
	if (!seek(rows, at)) return;
	part = self->part();
	civ3::UiRect rect_storage{};
	civ3::UiRect* rect = civ3::local_view<civ3::UiRect>(rect_storage);
	rect->left = x + self->cell_width + 4;
	rect->top = y;
	rect->right = part->column_width + x;
	rect->bottom = part->row_height + y;
	civ3::engine::surface_copy_area(&parent->surface, &self->form()->surface, static_cast<uint32_t>(part->x + x), static_cast<uint32_t>(part->y + y), static_cast<uint32_t>(x), static_cast<uint32_t>(y), static_cast<uint32_t>(part->column_width), static_cast<uint32_t>(part->row_height));
	const int32_t num = self->scale_num, den = self->scale_den;
	civ3::Sprite* sprite = sprite_of(list);
	const int32_t h = civ3::checked_div(sprite->height * num, den, "choice_grid_draw_item");
	y += (self->part()->row_height - h) / 2;
	civ3::Sprite* sprite2 = sprite_of(list);
	const int32_t w = civ3::checked_div(sprite2->width * num, den, "choice_grid_draw_item");
	x += (self->cell_width - w) / 2;
	if (const civ3::Code<void(civ3::Sprite*, Form*, uint32_t, int32_t, int32_t)> hook = self->draw_picture; hook) {
		const uint32_t id = list->first ? static_cast<uint32_t>(list->at_cursor()->id) : 0;
		civ3::Sprite* picture = sprite_of(list);
		hook(picture, self->form(), id, x, y);
		styles_from_part(self);
	} else {
		civ3::Sprite* picture = sprite_of(list);
		civ3::engine::sprite_draw(picture, &self->form()->surface, static_cast<uint32_t>(x), static_cast<uint32_t>(y), nullptr);
	}
	part = self->part();
	if (part->selected == at && self->selected_frame) {
		civ3::Sprite* picture = sprite_of(list);
		const int32_t fw = civ3::checked_div(picture->width * self->scale_num, self->scale_den, "choice_grid_draw_item");
		const uint32_t color = self->frame_color;
		civ3::engine::surface_draw_frame(&self->form()->surface, static_cast<uint32_t>(x), static_cast<uint32_t>(y + 1), static_cast<uint32_t>(fw + x - 1), static_cast<uint32_t>(part->row_height + y + 1 - 3), color, color);
	}
	NameList* rows2 = &self->part()->rows;
	if (!rows2->first) return;
	const gaddr<int8_t> text = rows2->current()->name;
	if (!text) return;
	const uint32_t n = static_cast<uint32_t>(std::strlen(civ3::chars(text.as<const char>())));
	civ3::engine::surface_draw_text_left_in_rect(&self->form()->surface, text.as<const char>(), civ3::cast<civ3::Clip*>(rect), static_cast<int32_t>(n));
}
int32_t civ3::ui::choice_grid_find(ChoiceGrid* self, int32_t id) {
	NameList* list = &self->pictures;
	if (!list->first) return list->index;
	list->index = 0;
	list->cursor = list->first;
	for (int32_t k = 0; k < list->count; ++k) {
		if (list->at_cursor()->id == id) break;
		list->index += 1;
		list->cursor = list->at_cursor()->next;
	}
	return list->index;
}
int32_t civ3::ui::choice_grid_id_at(ChoiceGrid* self, int32_t at) {
	NameList* list = &self->pictures;
	seek(list, at);
	return list->first ? list->at_cursor()->id : 0;
}
