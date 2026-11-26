#pragma once

#include "civ3/guest/native.h"
#include "civ3/ui/picker.h"

namespace civ3 { struct Popup; }

namespace civ3::ui {

uint32_t picker_close(rc::Cpu& c, civ3::Picker p);
gaddr<const char> picker_selected_text(rc::Cpu& c, civ3::Picker p);
uint32_t picker_enable(rc::Cpu& c, civ3::Picker p, uint8_t on);
uint32_t combo_free_topbar(rc::Cpu& c);
uint32_t combo_free_buttons(rc::Cpu& c);
civ3::PickerField picker_field_construct(rc::Cpu& c, civ3::PickerField f);
uint32_t picker_field_destruct(rc::Cpu& c, civ3::PickerField f);
civ3::Picker picker_construct(rc::Cpu& c, civ3::Picker p);
uint32_t picker_draw(rc::Cpu& c, civ3::Picker p);
void picker_reset(rc::Cpu& c, civ3::Picker p);
uint32_t picker_draw_field(rc::Cpu& c, civ3::Picker p);
uint32_t picker_open(rc::Cpu& c, civ3::Picker p);
uint32_t picker_open_with_sound(rc::Cpu& c, civ3::Picker self);
uint32_t picker_select(rc::Cpu& c, civ3::Picker p, int32_t id);
uint32_t picker_field_toggle(rc::Cpu& c, civ3::PickerField f, uint32_t unused_arg_0);
civ3::Word picker_field_mouse_move(rc::Cpu& c, civ3::PickerField f, uint32_t unused_arg_0, uint32_t unused_arg_1, uint32_t unused_arg_2);
uint32_t picker_destruct(rc::Cpu& c, civ3::Picker p);
void picker_click_sound(rc::Cpu& c, uint32_t unused_self);

int32_t picker_add(rc::Cpu& c, Picker p, gaddr<const char> text, int32_t id);
uint32_t picker_field_width(rc::Cpu& c, Picker picker);
uint32_t picker_create(rc::Cpu& c, Picker p, int32_t x, int32_t y, int32_t width, uint32_t height, Window parent, uint32_t flags);
uint32_t picker_destruct_thunk(rc::Cpu& c, Picker p);

uint32_t picker_field_close(rc::Cpu& c, Picker p);
uint32_t picker_field_refresh(rc::Cpu& c, Picker p);
int32_t picker_chosen_id(rc::Cpu& c, Picker p);
gaddr<uint32_t> combo_set_topbar(rc::Cpu& c, gaddr<const uint32_t> sprites);
gaddr<uint32_t> combo_set_buttons(rc::Cpu& c, gaddr<const uint32_t> sprites);
PickerField picker_field_delete(rc::Cpu& c, PickerField field, uint32_t flags);
PickerField picker_field_surface_delete(rc::Cpu& c, Surface surface, uint32_t flags);
uint32_t picker_set_field_sprites(rc::Cpu& c, Picker p, gaddr<const uint32_t> sprites);
uint32_t picker_set_button_sprites(rc::Cpu& c, Picker p, gaddr<const uint32_t> sprites);
uint32_t picker_place(rc::Cpu& c, Picker p, uint32_t width, uint32_t height);
uint32_t picker_field_press(rc::Cpu& c, PickerField f, int32_t x, int32_t y);
Popup picker_popup_delete(rc::Cpu& c, Popup self, uint32_t flags);
Popup picker_popup_surface_delete(rc::Cpu& c, Surface surface, uint32_t flags);
uint32_t picker_show_civilopedia(rc::Cpu& c, Picker, int32_t id);
uint32_t picker_popup_chosen(rc::Cpu& c, Popup popup, int32_t, int32_t);
uint32_t drop_list_form_chosen(rc::Cpu& c, Form form, int32_t, int32_t);
uint32_t drop_list_slot_74(rc::Cpu& c, Form form, int32_t x, int32_t y);
uint32_t picker_popup_destruct(rc::Cpu& c, Popup popup);

} // namespace civ3::ui

CIV3_NATIVE(thiscall, civ3::ui::picker_close, picker_close);
CIV3_NATIVE(thiscall, civ3::ui::picker_selected_text, picker_selected_text);
CIV3_NATIVE(thiscall, civ3::ui::picker_enable, picker_enable);
CIV3_NATIVE(cdecl, civ3::ui::combo_free_topbar, combo_free_topbar);
CIV3_NATIVE(cdecl, civ3::ui::combo_free_buttons, combo_free_buttons);
CIV3_NATIVE(thiscall, civ3::ui::picker_field_construct, picker_field_construct);
CIV3_NATIVE(thiscall, civ3::ui::picker_field_destruct, picker_field_destruct);
CIV3_NATIVE(thiscall, civ3::ui::picker_construct, picker_construct);
CIV3_NATIVE(thiscall, civ3::ui::picker_draw, picker_draw);
CIV3_NATIVE(thiscall, civ3::ui::picker_reset, picker_reset);
CIV3_NATIVE(thiscall, civ3::ui::picker_draw_field, picker_draw_field);
CIV3_NATIVE(thiscall, civ3::ui::picker_open, picker_open);
CIV3_NATIVE(thiscall, civ3::ui::picker_open_with_sound, picker_open_with_sound);
CIV3_NATIVE(thiscall, civ3::ui::picker_select, picker_select);
CIV3_NATIVE(thiscall, civ3::ui::picker_field_toggle, picker_field_toggle);
CIV3_NATIVE(thiscall, civ3::ui::picker_field_mouse_move, picker_field_mouse_move);
CIV3_NATIVE(thiscall, civ3::ui::picker_destruct, picker_destruct);
CIV3_NATIVE(thiscall, civ3::ui::picker_click_sound, picker_click_sound);
CIV3_NATIVE(thiscall, civ3::ui::picker_add, picker_add);
CIV3_NATIVE(thiscall, civ3::ui::picker_create, picker_create);
CIV3_NATIVE(thiscall, civ3::ui::picker_destruct_thunk, picker_destruct_thunk);
CIV3_NATIVE(thiscall, civ3::ui::picker_field_close, picker_field_close);
CIV3_NATIVE(thiscall, civ3::ui::picker_field_refresh, picker_field_refresh);
CIV3_NATIVE(thiscall, civ3::ui::picker_field_width, picker_field_width);
CIV3_NATIVE(thiscall, civ3::ui::picker_chosen_id, picker_chosen_id);
CIV3_NATIVE(cdecl, civ3::ui::combo_set_topbar, combo_set_topbar);
CIV3_NATIVE(cdecl, civ3::ui::combo_set_buttons, combo_set_buttons);
CIV3_NATIVE(thiscall, civ3::ui::picker_field_delete, picker_field_delete);
CIV3_NATIVE(thiscall, civ3::ui::picker_field_surface_delete, picker_field_surface_delete);
CIV3_NATIVE(thiscall, civ3::ui::picker_set_field_sprites, picker_set_field_sprites);
CIV3_NATIVE(thiscall, civ3::ui::picker_set_button_sprites, picker_set_button_sprites);
CIV3_NATIVE(thiscall, civ3::ui::picker_place, picker_place);
CIV3_NATIVE(thiscall, civ3::ui::picker_field_press, picker_field_press);
CIV3_NATIVE(thiscall, civ3::ui::picker_popup_delete, picker_popup_delete);
CIV3_NATIVE(thiscall, civ3::ui::picker_popup_surface_delete, picker_popup_surface_delete);
CIV3_NATIVE(thiscall, civ3::ui::picker_show_civilopedia, picker_show_civilopedia);
CIV3_NATIVE(thiscall, civ3::ui::picker_popup_chosen, picker_popup_chosen);
CIV3_NATIVE(thiscall, civ3::ui::drop_list_form_chosen, drop_list_form_chosen);
CIV3_NATIVE(thiscall, civ3::ui::drop_list_slot_74, drop_list_slot_74);
CIV3_NATIVE(thiscall, civ3::ui::picker_popup_destruct, picker_popup_destruct);
