#pragma once

#include "civ3/ui/list_box.h"
#include "civ3/ui/regions.h"
#include "civ3/guest/native.h"
#include "civ3/guest/word.h"
#include "civ3/ui/controls.h"

// Picture grid control with virtual bases Form and ListBoxBase.
namespace civ3 {

struct ChoiceGrid : virtual Form, virtual ListBoxBase {
	Vtable class_vtable() const override;
	Vtable surface_class() const override;
	Vtable part_class() const override;
	void delete_instance(uint32_t) override;
	void input_leave(int32_t, int32_t) override;
	void mouse_move(uint32_t, uint32_t) override;
	uint32_t press_key(uint32_t) override;
	uint32_t left_button_up(int32_t, int32_t) override;
	uint32_t left_button_down(int32_t, int32_t) override;
	uint32_t left_double_click(int32_t, int32_t) override;
	void paint() override;
	void set_focus(uint32_t) override;
	void right_double_click(uint32_t, uint32_t) override;
	uint32_t left_released(int32_t, int32_t) override;
	void right_up(uint32_t, uint32_t) override;
	void right_down(uint32_t, uint32_t) override;
	void right_released(uint32_t, uint32_t) override;
	void delete_owned(uint32_t) override;
	int32_t attach_to(Window*, int32_t, int32_t, uint32_t) override;
	uint32_t selected_frame;
	uint32_t frame_color;
	uint8_t pad0[4];
	RegionMap regions;
	int32_t scale_num;
	int32_t scale_den;
	PictureList pictures;
	int32_t cell_width;
	int32_t cell_height;
	int32_t caption_width;
	int32_t line_height;
	// Signature: (sprite, form, item_id, x, y).
	Code<void(Sprite*, Form*, uint32_t, int32_t, int32_t)> draw_picture;
	Code<uint32_t(uint32_t)> select_picture;
	Code<uint32_t(uint32_t)> press_handlers[7];
	CIV3_FIELDS(selected_frame, frame_color, regions, scale_num, scale_den, pictures, cell_width, cell_height,
	            caption_width, line_height, draw_picture, select_picture, press_handlers)

	Form* fixed_form() { return this; }
	ListBoxBase* fixed_part() { return this; }
	static ChoiceGrid* from_form(Form* form) { return dynamic_cast<ChoiceGrid*>(form); }
	static ChoiceGrid* from_part(ListBoxBase* part) { return dynamic_cast<ChoiceGrid*>(part); }
	Form* form() { return this; }
	ListBoxBase* part() { return this; }
};

} // namespace civ3

namespace civ3::ui {

void choice_grid_reset(ChoiceGrid* self);
uint32_t choice_grid_layout(ChoiceGrid* self);
void choice_grid_draw_item(ChoiceGrid* self, int32_t at);

uint32_t choice_grid_prepare(ChoiceGrid* self, int32_t bytes);
uint32_t choice_grid_set_arena(ChoiceGrid* self, Arena* arena);
uint32_t popup_picture_set(ChoiceGrid* self, Sprite* picture, const char* caption, int32_t id);
int32_t choice_grid_find(ChoiceGrid* self, int32_t id);
int32_t choice_grid_id_at(ChoiceGrid* self, int32_t at);

ChoiceGrid* choice_grid_construct(ChoiceGrid* self, uint32_t most_derived);
void choice_grid_destruct(Form* form);
void choice_grid_names_clear(PictureList* list);
PictureList* choice_grid_names_delete(PictureList* list, uint32_t flags);

uint32_t choice_grid_attach(ListBoxBase* entry, Window* parent, int32_t x, int32_t y, uint32_t style);
uint32_t choice_grid_attach_thunk(ListBoxBase* entry, Window* parent, int32_t x, int32_t y, uint32_t style);

} // namespace civ3::ui

namespace civ3::ui {

Word choice_grid_paint(Form* form);
uint32_t choice_grid_select_at(Form* form, int32_t x, int32_t y);
uint32_t choice_grid_key(Form* form, uint32_t key);
uint32_t choice_grid_refresh(Form* form, uint32_t unused);
uint32_t choice_grid_press_78(Form* self, int32_t x, int32_t y);
uint32_t choice_grid_press_7c(Form* self, int32_t x, int32_t y);
uint32_t choice_grid_press_80(Form* self, int32_t x, int32_t y);
uint32_t choice_grid_press_84(Form* self, int32_t x, int32_t y);
uint32_t choice_grid_press_88(Form* self, int32_t x, int32_t y);
uint32_t choice_grid_press_98(Form* self, int32_t x, int32_t y);
uint32_t choice_grid_press_9c(Form* self, int32_t x, int32_t y);
uint32_t engine_noop_2(const void* unused_self, uint32_t unused_arg_0, uint32_t unused_arg_1);
// Vtable thunks adjusting from the Form or ListBoxBase subobject.
Word choice_grid_slot_58(Form* self);
Word choice_grid_part_paint(ListBoxBase* self);
uint32_t choice_grid_slot_6c(Form* self, uint32_t x, uint32_t y);
uint32_t choice_grid_slot_74(Form* self, int32_t x, int32_t y);
uint32_t choice_grid_slot_90(Form* self, uint32_t key);
uint32_t choice_grid_slot_f0(Form* self, uint32_t has_focus);

uint32_t choice_grid_slot_78(Form* self, int32_t x, int32_t y);
uint32_t choice_grid_slot_7c(Form* self, int32_t x, int32_t y);
uint32_t choice_grid_slot_80(Form* self, int32_t x, int32_t y);
uint32_t choice_grid_slot_84(Form* self, int32_t x, int32_t y);
uint32_t choice_grid_slot_88(Form* self, int32_t x, int32_t y);
uint32_t choice_grid_slot_98(Form* self, int32_t x, int32_t y);
uint32_t choice_grid_slot_9c(Form* self, int32_t x, int32_t y);

} // namespace civ3::ui
