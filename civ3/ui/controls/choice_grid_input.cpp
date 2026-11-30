#include "civ3/guest/global.h"
#include "civ3/engine/drawing.h"
#include "civ3/ui/choice_grid.h"
#include "civ3/guest/override.h"
#include "civ3/ui/regions.h"

namespace {

using civ3::ChoiceGrid;
using civ3::ListBoxBase;

ChoiceGrid* grid_of(civ3::Form* self) { return ChoiceGrid::from_form(self); }

int32_t picture_at(ChoiceGrid* grid, int32_t x, int32_t y, uint32_t& id) {
	return civ3::ui::region_map_at(&grid->regions, x, y, &id, static_cast<uint32_t*>(nullptr));
}

uint32_t redraw_selection(ChoiceGrid* grid, uint32_t old) {
	ChoiceGrid* self = grid;
	civ3::ui::choice_grid_draw_item(self, static_cast<int32_t>(old));
	civ3::ui::choice_grid_draw_item(self, self->part()->selected);
	return self->form()->present();
}

uint32_t press(ChoiceGrid* grid, int32_t x, int32_t y, uint32_t handler) {
	uint32_t id_slot = static_cast<uint32_t>(x);
	const int32_t at = picture_at(grid, x, y, id_slot);
	if (at == -1) return static_cast<uint32_t>(at);
	const civ3::Code<uint32_t(uint32_t)> on_press = grid->press_handlers[static_cast<int32_t>(handler)];
	return on_press ? on_press(id_slot) : 0;
}

} // namespace

civ3::Word civ3::ui::choice_grid_paint(Form* input) {
	ChoiceGrid* grid = grid_of(input);
	civ3::Form* form = grid->form();
	Form* parent = form->parent;
	// The original returns what its EAX holds, which no caller reads.
	if (!parent) return 0u;
	uint32_t height = 0, width = 0;
	if (JglSurface* jgl = drawing_surface(form); jgl) height = static_cast<uint32_t>(jgl->get_height());
	if (JglSurface* jgl = drawing_surface(form); jgl) width = static_cast<uint32_t>(jgl->get_width());
	ListBoxBase* part = grid->part();
	civ3::engine::surface_copy_area(parent, form, static_cast<uint32_t>(part->x), static_cast<uint32_t>(part->y), 0, 0, width, height);
	ChoiceGrid* self = grid;
	for (int32_t i = 0; i < self->pictures.count; ++i)
		civ3::ui::choice_grid_draw_item(self, i);
	return static_cast<uint32_t>(grid->pictures.count);
}
uint32_t civ3::ui::choice_grid_select_at(Form* input, int32_t x, int32_t y) {
	uint32_t id_slot = static_cast<uint32_t>(y);
	ChoiceGrid* grid = grid_of(input);

	const int32_t at = picture_at(grid, x, y, id_slot);
	if (at == -1) return static_cast<uint32_t>(at);
	const uint32_t id = id_slot;
	if (const civ3::Code<uint32_t(uint32_t)> select = grid->select_picture; select) select(id);
	ListBoxBase* part = grid->part();
	const uint32_t old = static_cast<uint32_t>(part->selected);
	const uint32_t index = static_cast<uint32_t>(civ3::ui::choice_grid_find(grid, static_cast<int32_t>(id_slot)));
	grid->part()->selected = static_cast<int32_t>(index);
	return redraw_selection(grid, old);
}
uint32_t civ3::ui::choice_grid_press_78(Form* self, int32_t x, int32_t y) {
	return press(grid_of(self), x, y, 0);
}
uint32_t civ3::ui::choice_grid_press_7c(Form* self, int32_t x, int32_t y) {
	return press(grid_of(self), x, y, 1);
}
uint32_t civ3::ui::choice_grid_press_80(Form* self, int32_t x, int32_t y) {
	return press(grid_of(self), x, y, 2);
}
uint32_t civ3::ui::choice_grid_press_84(Form* self, int32_t x, int32_t y) {
	return press(grid_of(self), x, y, 3);
}
uint32_t civ3::ui::choice_grid_press_88(Form* self, int32_t x, int32_t y) {
	return press(grid_of(self), x, y, 4);
}
uint32_t civ3::ui::choice_grid_press_98(Form* self, int32_t x, int32_t y) {
	return press(grid_of(self), x, y, 5);
}
uint32_t civ3::ui::choice_grid_press_9c(Form* self, int32_t x, int32_t y) {
	return press(grid_of(self), x, y, 6);
}
uint32_t civ3::ui::choice_grid_key(Form* input, uint32_t key) {
	ChoiceGrid* grid = grid_of(input);
	enum Move { left, up, right, down, other };
	Move move = other;
	switch (key) {
	case 0x25: case 0x64: move = left; break;
	case 0x26: case 0x68: move = up; break;
	case 0x27: case 0x66: move = right; break;
	case 0x28: case 0x62: move = down; break;
	default: return 0;
	}
	ListBoxBase* part = grid->part();
	const int32_t sel = part->selected;
	switch (move) {
	case up:
		if (sel == 0) return 1;
		part->selected = sel - 1;
		break;
	case down:
		if (sel == grid->pictures.count - 1) return 1;
		part->selected = sel + 1;
		break;
	case left: {
		if (part->columns == 1) return 1;
		const int32_t per = part->column_rows;
		if (sel < per) return 1;
		part->selected = sel - per;
		break;
	}
	case right: {
		const int32_t cols = part->columns;
		if (cols == 1) return 1;
		const int32_t per = part->column_rows;
		if (sel >= (cols - 1) * per) return 1;
		part->selected = per + sel;
		if (part->selected > grid->pictures.count - 1) {
			part->selected = sel;
			return 1;
		}
		break;
	}
	case other: break;
	}
	redraw_selection(grid, static_cast<uint32_t>(sel));
	return 1;
}
uint32_t civ3::ui::choice_grid_refresh(Form* input, uint32_t) {
	return grid_of(input)->form()->refresh();
}
uint32_t civ3::ui::engine_noop_2(const void*, uint32_t, uint32_t) { return 0u; }
civ3::Word civ3::ui::choice_grid_slot_58(Form* self) {
	return choice_grid_paint(self);
}
uint32_t civ3::ui::choice_grid_slot_6c(Form* self, uint32_t x, uint32_t y) {
	return civ3::ui::engine_noop_2(self, x, y);
}
uint32_t civ3::ui::choice_grid_slot_74(Form* self, int32_t x, int32_t y) {
	return civ3::ui::choice_grid_select_at(self, x, y);
}
uint32_t civ3::ui::choice_grid_slot_78(Form* self, int32_t x, int32_t y) {
	return civ3::ui::choice_grid_press_78(self, x, y);
}
uint32_t civ3::ui::choice_grid_slot_7c(Form* self, int32_t x, int32_t y) {
	return civ3::ui::choice_grid_press_7c(self, x, y);
}
uint32_t civ3::ui::choice_grid_slot_80(Form* self, int32_t x, int32_t y) {
	return civ3::ui::choice_grid_press_80(self, x, y);
}
uint32_t civ3::ui::choice_grid_slot_84(Form* self, int32_t x, int32_t y) {
	return civ3::ui::choice_grid_press_84(self, x, y);
}
uint32_t civ3::ui::choice_grid_slot_88(Form* self, int32_t x, int32_t y) {
	return civ3::ui::choice_grid_press_88(self, x, y);
}
uint32_t civ3::ui::choice_grid_slot_90(Form* self, uint32_t key) {
	return civ3::ui::choice_grid_key(self, key);
}
uint32_t civ3::ui::choice_grid_slot_98(Form* self, int32_t x, int32_t y) {
	return civ3::ui::choice_grid_press_98(self, x, y);
}
uint32_t civ3::ui::choice_grid_slot_9c(Form* self, int32_t x, int32_t y) {
	return civ3::ui::choice_grid_press_9c(self, x, y);
}
uint32_t civ3::ui::choice_grid_slot_f0(Form* self, uint32_t has_focus) {
	return civ3::ui::choice_grid_refresh(self, has_focus);
}
civ3::Word civ3::ui::choice_grid_part_paint(ListBoxBase* self) {
	return choice_grid_paint(ChoiceGrid::from_part(self)->fixed_form());
}
