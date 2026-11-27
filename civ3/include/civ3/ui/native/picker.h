#pragma once

#include "civ3/guest/native.h"
#include "civ3/ui/picker.h"

namespace civ3 { struct Popup; }

namespace civ3::ui {

uint32_t picker_close(civ3::Picker p);
gaddr<const char> picker_selected_text(civ3::Picker p);
uint32_t picker_enable(civ3::Picker p, uint8_t on);
uint32_t combo_free_topbar();
uint32_t combo_free_buttons();
civ3::PickerField picker_field_construct(civ3::PickerField f);
uint32_t picker_field_destruct(civ3::PickerField f);
civ3::Picker picker_construct(civ3::Picker p);
uint32_t picker_draw(civ3::Picker p);
void picker_reset(civ3::Picker p);
uint32_t picker_draw_field(civ3::Picker p);
uint32_t picker_open(civ3::Picker p);
uint32_t picker_open_with_sound(civ3::Picker self);
uint32_t picker_select(civ3::Picker p, int32_t id);
uint32_t picker_field_toggle(civ3::PickerField f, uint32_t unused_arg_0);
civ3::Word picker_field_mouse_move(civ3::PickerField f, uint32_t unused_arg_0, uint32_t unused_arg_1, uint32_t unused_arg_2);
uint32_t picker_destruct(civ3::Picker p);
void picker_click_sound(uint32_t unused_self);

int32_t picker_add(Picker p, gaddr<const char> text, int32_t id);
uint32_t picker_field_width(Picker picker);
uint32_t picker_create(Picker p, int32_t x, int32_t y, int32_t width, uint32_t height, Window parent, uint32_t flags);
uint32_t picker_destruct_thunk(Picker p);

uint32_t picker_field_close(Picker p);
uint32_t picker_field_refresh(Picker p);
int32_t picker_chosen_id(Picker p);
gaddr<uint32_t> combo_set_topbar(gaddr<gaddr<Sprite>> sprites);
gaddr<uint32_t> combo_set_buttons(gaddr<gaddr<Sprite>> sprites);
PickerField picker_field_delete(PickerField field, uint32_t flags);
PickerField picker_field_surface_delete(Surface surface, uint32_t flags);
uint32_t picker_set_field_sprites(Picker p, gaddr<gaddr<Sprite>> sprites);
uint32_t picker_set_button_sprites(Picker p, gaddr<gaddr<Sprite>> sprites);
uint32_t picker_place(Picker p, uint32_t width, uint32_t height);
uint32_t picker_field_press(PickerField f, int32_t x, int32_t y);
Popup picker_popup_delete(Popup self, uint32_t flags);
Popup picker_popup_surface_delete(Surface surface, uint32_t flags);
uint32_t picker_show_civilopedia(Picker, int32_t id);
uint32_t picker_popup_chosen(Popup popup, int32_t, int32_t);
uint32_t drop_list_form_chosen(Form form, int32_t, int32_t);
uint32_t drop_list_slot_74(Form form, int32_t x, int32_t y);
uint32_t picker_popup_destruct(Popup popup);

} // namespace civ3::ui

