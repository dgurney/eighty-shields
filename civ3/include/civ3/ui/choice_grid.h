#pragma once

#include "civ3/ui/list_box.h"
#include "civ3/ui/regions.h"
#include "civ3/by_value.h"
#include "civ3/word.h"
#include "civ3/ui/controls.h"

// Picture grid control. The popup supplies its shared form and list part.
namespace civ3 {

struct ChoiceGridState : ChoiceControl {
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
	void (*draw_picture)(Sprite*, Form*, uint32_t, int32_t, int32_t);
	uint32_t (*select_picture)(uint32_t);
	uint32_t (*press_handlers[7])(uint32_t);
	CIV3_FIELDS(selected_frame, frame_color, regions, scale_num, scale_den, pictures, cell_width, cell_height,
	            caption_width, line_height, draw_picture, select_picture, press_handlers)

	ChoiceGridState(Form*, ListBoxBase*);
	~ChoiceGridState();
	void reset_control();
	uint32_t layout();
	void draw_item(int32_t at);
	int32_t find(int32_t id);
	int32_t id_at(int32_t at);
};

struct ChoiceGrid : Form, ListBoxBase, ChoiceGridState {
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

	using ChoiceGridState::civ3_fields;
	using ChoiceGridState::civ3_fields_class;
	using ChoiceGridState::for_each_field;
	using ChoiceGridState::for_each_layout_field;

	ChoiceGrid() : ChoiceGridState(this, this) {}
};

} // namespace civ3

namespace civ3::ui {

uint32_t choice_grid_prepare(ChoiceGridState* self, int32_t bytes);
uint32_t choice_grid_set_arena(ChoiceGridState* self, Arena* arena);
uint32_t popup_picture_set(ChoiceGridState* self, Sprite* picture, const char* caption, int32_t id);


uint32_t choice_grid_attach(ChoiceGridState* self, Window* parent, int32_t x, int32_t y, uint32_t style);
uint32_t choice_grid_attach_thunk(ListBoxBase* entry, Window* parent, int32_t x, int32_t y, uint32_t style);

Word choice_grid_paint(ChoiceGridState* self);
uint32_t choice_grid_select_at(ChoiceGridState* self, int32_t x, int32_t y);
uint32_t choice_grid_key(ChoiceGridState* self, uint32_t key);
uint32_t choice_grid_refresh(ChoiceGridState* self, uint32_t unused);
uint32_t choice_grid_press_78(ChoiceGridState* self, int32_t x, int32_t y);
uint32_t choice_grid_press_7c(ChoiceGridState* self, int32_t x, int32_t y);
uint32_t choice_grid_press_80(ChoiceGridState* self, int32_t x, int32_t y);
uint32_t choice_grid_press_84(ChoiceGridState* self, int32_t x, int32_t y);
uint32_t choice_grid_press_88(ChoiceGridState* self, int32_t x, int32_t y);
uint32_t choice_grid_press_98(ChoiceGridState* self, int32_t x, int32_t y);
uint32_t choice_grid_press_9c(ChoiceGridState* self, int32_t x, int32_t y);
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
