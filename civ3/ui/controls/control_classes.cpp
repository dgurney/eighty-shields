// The windows' classes: each class's identity, its original vtables, and the
// methods called through them, each the function its vtable's slot holds.
#include "civ3/engine/audio.h"
#include "civ3/engine/biq_record_destruct.h"
#include "civ3/engine/sprites.h"
#include "civ3/engine/text.h"
#include "civ3/engine/window.h"
#include "civ3/game/folded_methods.h"
#include "civ3/game/object_lifetimes.h"
#include "civ3/guest/override.h"
#include "civ3/guest/vtable.h"
#include "civ3/net/session.h"
#include "civ3/ui/advisor_espionage.h"
#include "civ3/ui/check_box.h"
#include "civ3/ui/choice_grid.h"
#include "civ3/ui/city_form.h"
#include "civ3/ui/context_menu.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/drop_list.h"
#include "civ3/ui/edit_field.h"
#include "civ3/ui/file_window.h"
#include "civ3/ui/game_popup.h"
#include "civ3/ui/governor.h"
#include "civ3/ui/list_box.h"
#include "civ3/ui/list_part.h"
#include "civ3/ui/main_screen.h"
#include "civ3/ui/name_list.h"
#include "civ3/ui/picker.h"
#include "civ3/ui/popup.h"
#include "civ3/ui/radio_list.h"
#include "civ3/ui/regions.h"
#include "civ3/ui/screen_statics.h"
#include "civ3/ui/scroll_bar.h"
#include "civ3/ui/text_field_group.h"

// WindowHooks: window_hooks_vtable, 0x0067152c
civ3::Vtable civ3::WindowHooks::class_vtable() const { return CIV3_VTABLE(window_hooks_vtable); }
void civ3::WindowHooks::delete_instance(uint32_t a0) { civ3::engine::window_hooks_delete(this, a0); }

// Window: window_vtable, 0x006713c8
civ3::Vtable civ3::Window::class_vtable() const { return CIV3_VTABLE(window_vtable); }
uint32_t civ3::Window::attach_window(Window*) { civ3::detail::vtable_dropped_trap("window_vtable", 0x170, "past the class's vtable"); }
civ3::Window* civ3::Window::inherited_scroll_bar() { return reinterpret_cast<civ3::Window*>(static_cast<uintptr_t>(civ3::engine::engine_method_zero())); }
civ3::Window* civ3::Window::detach_scroll_bar(Window* a0) { return reinterpret_cast<civ3::Window*>(static_cast<uintptr_t>(civ3::game::method_first_argument(static_cast<uint32_t>(reinterpret_cast<uintptr_t>(a0))))); }
void civ3::Window::delete_instance(uint32_t a0) { civ3::engine::window_delete(this, a0); }
uint32_t civ3::Window::is_running_modal() { return civ3::game::method_one(); }
uint32_t civ3::Window::input_wheel(int32_t a0, int32_t a1, int32_t a2) { civ3::game::method_noop_3(civ3::Word::from_bits(static_cast<uintptr_t>(a0)), civ3::Word::from_bits(static_cast<uintptr_t>(a1)), civ3::Word::from_bits(static_cast<uintptr_t>(a2))); return 0; }
uint32_t civ3::Window::input_move(int32_t a0, int32_t a1, uint32_t a2) { civ3::engine::window_route_move(this, static_cast<uint32_t>(a0), static_cast<uint32_t>(a1), a2); return 0; }
void civ3::Window::input_leave(int32_t a0, int32_t a1) { return civ3::game::method_noop_2(civ3::Word::from_bits(static_cast<uintptr_t>(a0)), civ3::Word::from_bits(static_cast<uintptr_t>(a1))); }
void civ3::Window::input_key(uint32_t a0, uint32_t a1) { civ3::engine::window_route_key(this, a0, a1); }
uint32_t civ3::Window::input_character(uint32_t a0) { civ3::engine::window_character(this, static_cast<uint8_t>(a0)); return 0; }
void civ3::Window::input_left_down(uint32_t a0, int32_t a1, int32_t a2, uint32_t a3) { return civ3::engine::window_route_left_down(this, a0, static_cast<uint32_t>(a1), static_cast<uint32_t>(a2), a3); }
uint32_t civ3::Window::input_left_up(int32_t a0, int32_t a1, uint32_t a2) { civ3::engine::window_route_left_up(this, static_cast<uint32_t>(a0), static_cast<uint32_t>(a1), a2); return 0; }
void civ3::Window::input_right_down(uint32_t a0, int32_t a1, int32_t a2, uint32_t a3) { return civ3::engine::window_route_right_down(this, a0, static_cast<uint32_t>(a1), static_cast<uint32_t>(a2), a3); }
uint32_t civ3::Window::input_right_up(int32_t a0, int32_t a1, uint32_t a2) { civ3::engine::window_route_right_up(this, static_cast<uint32_t>(a0), static_cast<uint32_t>(a1), a2); return 0; }
int32_t civ3::Window::hit_frame(int32_t a0, int32_t a1) { return civ3::engine::window_hit_frame(this, a0, a1); }
void civ3::Window::button_hovered(int32_t a0, uint32_t a1) { return civ3::game::method_noop_2(civ3::Word::from_bits(static_cast<uintptr_t>(a0)), civ3::Word::from_bits(static_cast<uintptr_t>(a1))); }
uint32_t civ3::Window::button_repeated(int32_t a0) { return civ3::game::method_zero_1(civ3::Word::from_bits(static_cast<uintptr_t>(a0))); }
void civ3::Window::button_released(int32_t a0) { return civ3::game::method_noop_1(civ3::Word::from_bits(static_cast<uintptr_t>(a0))); }
void civ3::Window::button_pressed(int32_t a0) { return civ3::game::method_noop_1(a0); }
void civ3::Window::button_state(int32_t a0, int32_t a1) { return civ3::game::method_noop_2(a0, a1); }
uint32_t civ3::Window::draw_button_text(Window* a0, const char* a1, int32_t a2) { return civ3::game::method_zero_3(civ3::Word(a0), civ3::Word(a1), civ3::Word::from_bits(static_cast<uintptr_t>(a2))); }
void civ3::Window::menu_to_screen(int32_t*, int32_t*) { civ3::detail::vtable_dropped_trap("window_vtable", 0x180, "past the class's vtable"); }
void civ3::Window::advisor_screen_made() { civ3::detail::vtable_dropped_trap("window_vtable", 0x184, "past the class's vtable"); }
uint32_t civ3::Window::invoke_button(int32_t a0) { civ3::game::method_noop_1(civ3::Word::from_bits(static_cast<uintptr_t>(a0))); return 0; }
void civ3::Window::advance_focus() { return civ3::engine::window_focus_next(this); }
uint32_t civ3::Window::region_mouse_move(uint32_t a0, uint32_t a1, UiRect* a2) { return civ3::game::method_zero_3(civ3::Word::from_bits(static_cast<uintptr_t>(a0)), civ3::Word::from_bits(static_cast<uintptr_t>(a1)), civ3::Word(a2)); }
void civ3::Window::mouse_move(uint32_t a0, uint32_t a1) { return civ3::game::method_noop_2(civ3::Word::from_bits(static_cast<uintptr_t>(a0)), civ3::Word::from_bits(static_cast<uintptr_t>(a1))); }
void civ3::Window::alternate_mouse_move(uint32_t a0, uint32_t a1) { return civ3::game::method_noop_2(a0, a1); }
uint32_t civ3::Window::follow_number_link(uint32_t, int32_t) { civ3::detail::vtable_dropped_trap("window_vtable", 0x160, "past the class's vtable"); }
uint32_t civ3::Window::follow_name_link(uint32_t, const char*) { civ3::detail::vtable_dropped_trap("window_vtable", 0x164, "past the class's vtable"); }
uint32_t civ3::Window::release_key(uint32_t a0) { return civ3::game::method_zero_1(civ3::Word::from_bits(static_cast<uintptr_t>(a0))); }
uint32_t civ3::Window::press_key(uint32_t a0) { return civ3::game::method_zero_1(a0); }
civ3::ScrollBar* civ3::Window::make_scroll_bar() { return reinterpret_cast<civ3::ScrollBar*>(static_cast<uintptr_t>(civ3::engine::engine_method_zero())); }
uint32_t civ3::Window::translate_control_value(uint32_t a0) { return civ3::game::method_first_argument(a0); }
uint32_t civ3::Window::draw_control_background(Window* a0) { return civ3::game::method_zero_1(civ3::Word(a0)); }
uint32_t civ3::Window::draw_control_row(Window* a0, int32_t a1, uint32_t a2, UiRect* a3) { return civ3::game::method_zero_4(civ3::Word(a0), civ3::Word::from_bits(static_cast<uintptr_t>(a1)), civ3::Word::from_bits(static_cast<uintptr_t>(a2)), civ3::Word(a3)); }
uint32_t civ3::Window::left_button_up(int32_t a0, int32_t a1) { civ3::game::method_noop_2(civ3::Word::from_bits(static_cast<uintptr_t>(a0)), civ3::Word::from_bits(static_cast<uintptr_t>(a1))); return 0; }
uint32_t civ3::Window::left_button_down(int32_t a0, int32_t a1) { civ3::game::method_noop_2(a0, a1); return 0; }
uint32_t civ3::Window::left_double_click(int32_t a0, int32_t a1) { civ3::game::method_noop_2(a0, a1); return 0; }
uint32_t civ3::Window::scroll_tracked(int32_t a0, int32_t a1) { civ3::game::method_noop_2(a0, a1); return 0; }
uint32_t civ3::Window::scroll_moved(int32_t a0, int32_t a1) { civ3::game::method_noop_2(a0, a1); return 0; }
void civ3::Window::list_selection_notice(int32_t a0, uint32_t a1) { return civ3::game::method_noop_2(a0, a1); }
void civ3::Window::list_selection(int32_t a0) { return civ3::game::method_noop_1(a0); }
void civ3::Window::list_row_notice(int32_t a0, uint32_t a1) { return civ3::game::method_noop_2(a0, a1); }
void civ3::Window::list_row_chosen(int32_t a0) { return civ3::game::method_noop_1(a0); }
void civ3::Window::adjust_resize(int32_t* a0, int32_t* a1, uint32_t* a2) { return civ3::game::method_noop_3(civ3::Word(a0), civ3::Word(a1), civ3::Word(a2)); }
void civ3::Window::resized(uint32_t a0, uint32_t a1) { return civ3::game::method_noop_2(a0, a1); }
uint32_t civ3::Window::has_drawing_surface() { return civ3::engine::engine_method_zero(); }
void civ3::Window::draw_frame() { return civ3::engine::window_draw_frame(this); }
void civ3::Window::draw_frame_surfaces(int32_t a0) { return civ3::engine::window_draw_frame_parts(this, a0); }
void civ3::Window::present_frame_part(Surface* a0, int32_t a1) { return civ3::game::method_noop_2(civ3::Word(a0), civ3::Word::from_bits(static_cast<uintptr_t>(a1))); }
void civ3::Window::paint_surface(UiRect* a0) { return civ3::engine::window_draw_background(this, a0); }
void civ3::Window::paint_frame(UiRect* a0, int32_t a1) { return civ3::engine::window_draw_frame_to_screen(this, a0, a1); }
uint32_t civ3::Window::close() { civ3::ui::window_close(this); return 0; }
void civ3::Window::closing() { civ3::engine::biq_record_destruct(); }
uint32_t civ3::Window::end_modal() { civ3::ui::window_end_modal(this); return 0; }
void civ3::Window::focus(Window* a0) { return civ3::ui::window_focus(this, a0); }
uint32_t civ3::Window::key_down(uint32_t a0, int32_t a1) { return civ3::game::method_zero_2(civ3::Word::from_bits(static_cast<uintptr_t>(a0)), civ3::Word::from_bits(static_cast<uintptr_t>(a1))); }
uint32_t civ3::Window::open(uint32_t a0) { civ3::ui::window_open(this, a0); return 0; }
void civ3::Window::opening() { civ3::engine::biq_record_destruct(); }
void civ3::Window::paint() { civ3::engine::biq_record_destruct(); }
uint32_t civ3::Window::present() { return civ3::engine::biq_record_destruct(); }
uint32_t civ3::Window::refresh() { return civ3::engine::biq_record_destruct(); }
void civ3::Window::released() { civ3::engine::biq_record_destruct(); }
void civ3::Window::reset() { civ3::detail::vtable_dropped_trap("window_vtable", 0x170, "past the class's vtable"); }
uint32_t civ3::Window::resize(int32_t a0, int32_t a1, uint32_t a2, uint32_t a3) { return civ3::engine::window_resize_base(this, a0, a1, a2, a3); }
int32_t civ3::Window::run(uint32_t a0, uint32_t a1, uint32_t a2) { return static_cast<int32_t>(civ3::engine::window_run_modal(this, a0, reinterpret_cast<uint32_t (*)()>(static_cast<uintptr_t>(a1)), reinterpret_cast<civ3::Window*>(static_cast<uintptr_t>(a2)))); }
int32_t civ3::Window::run_polled(uint32_t a0, uint32_t (*a1)(), Window* a2) { return static_cast<int32_t>(civ3::engine::window_run_modal(this, a0, a1, a2)); }
void civ3::Window::set_focus(uint32_t a0) { return civ3::game::method_noop_1(civ3::Word::from_bits(static_cast<uintptr_t>(a0))); }
uint32_t civ3::Window::frame_extent() { civ3::detail::vtable_dropped_trap("window_vtable", 0x174, "past the class's vtable"); }
uint32_t civ3::Window::region_left_double_click(uint32_t a0, uint32_t a1, UiRect* a2) { return civ3::game::method_zero_3(a0, a1, a2); }
void civ3::Window::alternate_left_double_click(uint32_t a0, uint32_t a1) { return civ3::game::method_noop_2(a0, a1); }
uint32_t civ3::Window::region_right_double_click(uint32_t a0, uint32_t a1, UiRect* a2) { return civ3::game::method_zero_3(a0, a1, a2); }
void civ3::Window::right_double_click(uint32_t a0, uint32_t a1) { return civ3::game::method_noop_2(a0, a1); }
void civ3::Window::alternate_right_double_click(uint32_t a0, uint32_t a1) { return civ3::game::method_noop_2(a0, a1); }
uint32_t civ3::Window::region_left_up(uint32_t a0, uint32_t a1, UiRect* a2) { return civ3::game::method_zero_3(a0, a1, a2); }
void civ3::Window::alternate_left_up(uint32_t a0, uint32_t a1) { return civ3::game::method_noop_2(a0, a1); }
uint32_t civ3::Window::region_left_down(uint32_t a0, uint32_t a1, UiRect* a2) { return civ3::game::method_zero_3(a0, a1, a2); }
void civ3::Window::alternate_left_down(uint32_t a0, uint32_t a1) { return civ3::game::method_noop_2(a0, a1); }
uint32_t civ3::Window::region_left_released(uint32_t a0, uint32_t a1, UiRect* a2) { return civ3::game::method_zero_3(a0, a1, a2); }
uint32_t civ3::Window::left_released(int32_t a0, int32_t a1) { civ3::game::method_noop_2(a0, a1); return 0; }
void civ3::Window::alternate_left_released(uint32_t a0, uint32_t a1) { return civ3::game::method_noop_2(a0, a1); }
uint32_t civ3::Window::region_right_up(uint32_t a0, uint32_t a1, UiRect* a2) { return civ3::game::method_zero_3(a0, a1, a2); }
void civ3::Window::right_up(uint32_t a0, uint32_t a1) { return civ3::game::method_noop_2(a0, a1); }
void civ3::Window::alternate_right_up(uint32_t a0, uint32_t a1) { return civ3::game::method_noop_2(a0, a1); }
uint32_t civ3::Window::region_right_down(uint32_t a0, uint32_t a1, UiRect* a2) { return civ3::game::method_zero_3(a0, a1, a2); }
void civ3::Window::right_down(uint32_t a0, uint32_t a1) { return civ3::game::method_noop_2(a0, a1); }
void civ3::Window::alternate_right_down(uint32_t a0, uint32_t a1) { return civ3::game::method_noop_2(a0, a1); }
uint32_t civ3::Window::region_right_released(uint32_t a0, uint32_t a1, UiRect* a2) { return civ3::game::method_zero_3(a0, a1, a2); }
void civ3::Window::right_released(uint32_t a0, uint32_t a1) { return civ3::game::method_noop_2(a0, a1); }
void civ3::Window::alternate_right_released(uint32_t a0, uint32_t a1) { return civ3::game::method_noop_2(a0, a1); }

// Control: control_vtable, 0x00671550, control_part_vtable, 0x00671538
civ3::Vtable civ3::Control::class_vtable() const { return CIV3_VTABLE(control_vtable); }
civ3::Vtable civ3::Control::surface_class() const { return CIV3_VTABLE(control_part_vtable); }
uint32_t civ3::Control::attach_window(Window*) { return civ3::ui::control_reset(this); }
void civ3::Control::delete_instance(uint32_t a0) { civ3::ui::control_delete(this, a0); }
void civ3::Control::input_leave(int32_t a0, int32_t a1) { civ3::ui::button_forward_held(this, a0, a1); }
void civ3::Control::mouse_move(uint32_t a0, uint32_t a1) { civ3::ui::button_drag(this, static_cast<int32_t>(a0), static_cast<int32_t>(a1)); }
uint32_t civ3::Control::release_key(uint32_t a0) { return civ3::engine::engine_zero_argument(a0); }
uint32_t civ3::Control::press_key(uint32_t a0) { return civ3::engine::engine_zero_argument(a0); }
uint32_t civ3::Control::left_button_up(int32_t a0, int32_t a1) { civ3::ui::button_click(this, static_cast<uint32_t>(a0), static_cast<uint32_t>(a1)); return 0; }
uint32_t civ3::Control::left_button_down(int32_t a0, int32_t a1) { civ3::ui::button_press(this, static_cast<uint32_t>(a0), static_cast<uint32_t>(a1)); return 0; }
uint32_t civ3::Control::close() { return civ3::ui::control_close(this); }
uint32_t civ3::Control::key_down(uint32_t a0, int32_t a1) { return civ3::ui::control_ignore(static_cast<uint32_t>(reinterpret_cast<uintptr_t>(this)), a0, static_cast<uint32_t>(a1)); }
void civ3::Control::reset() { civ3::ui::control_reset(this); }
void civ3::Control::set_focus(uint32_t a0) { civ3::ui::control_refresh1(this, a0); }
uint32_t civ3::Control::left_released(int32_t a0, int32_t a1) { civ3::ui::button_release(this, static_cast<uint32_t>(a0), static_cast<uint32_t>(a1)); return 0; }
void civ3::Control::right_up(uint32_t a0, uint32_t a1) { civ3::ui::button_show_tip_now(this, static_cast<int32_t>(a0), static_cast<int32_t>(a1)); }
void civ3::Control::delete_owned(uint32_t a0) { civ3::ui::control_part_delete(static_cast<civ3::Surface*>(this), a0); }

// Button: button_vtable, 0x006656c0, button_part_vtable, 0x006656a8
civ3::Vtable civ3::Button::class_vtable() const { return CIV3_VTABLE(button_vtable); }
civ3::Vtable civ3::Button::surface_class() const { return CIV3_VTABLE(button_part_vtable); }
uint32_t civ3::Button::attach_window(Window*) { civ3::engine::button_destruct_members(this); return 0; }
void civ3::Button::delete_instance(uint32_t a0) { civ3::ui::button_delete(this, a0); }
void civ3::Button::input_leave(int32_t a0, int32_t a1) { civ3::ui::button_mouse_leave(static_cast<civ3::Control*>(this), a0, a1); }
void civ3::Button::mouse_move(uint32_t a0, uint32_t a1) { civ3::ui::button_mouse_move(this, static_cast<int32_t>(a0), static_cast<int32_t>(a1)); }
void civ3::Button::paint() { civ3::ui::button_draw(this); }
void civ3::Button::reset() { return civ3::engine::button_destruct_members(this); }
void civ3::Button::delete_owned(uint32_t a0) { civ3::ui::button_surface_delete(static_cast<civ3::Surface*>(this), a0); }

// ScrollBar: scroll_bar_vtable, 0x006660a8, scroll_bar_part_vtable, 0x00666094
civ3::Vtable civ3::ScrollBar::class_vtable() const { return CIV3_VTABLE(scroll_bar_vtable); }
civ3::Vtable civ3::ScrollBar::surface_class() const { return CIV3_VTABLE(scroll_bar_part_vtable); }
void civ3::ScrollBar::delete_instance(uint32_t a0) { civ3::ui::scroll_bar_delete(this, a0); }
void civ3::ScrollBar::input_leave(int32_t a0, int32_t a1) { return civ3::ui::scroll_bar_mouse_leave(this, a0, a1); }
uint32_t civ3::ScrollBar::button_repeated(int32_t a0) { return civ3::ui::scroll_bar_arrow_repeat(this, static_cast<uint32_t>(a0)); }
uint32_t civ3::ScrollBar::invoke_button(int32_t a0) { civ3::ui::scroll_bar_arrow_click(this, static_cast<uint32_t>(a0)); return 0; }
void civ3::ScrollBar::mouse_move(uint32_t a0, uint32_t a1) { return civ3::ui::scroll_bar_mouse_move(this, static_cast<int32_t>(a0), static_cast<int32_t>(a1)); }
uint32_t civ3::ScrollBar::left_button_up(int32_t a0, int32_t a1) { civ3::ui::scroll_bar_drop(this, static_cast<uint32_t>(a0), static_cast<uint32_t>(a1)); return 0; }
uint32_t civ3::ScrollBar::left_button_down(int32_t a0, int32_t a1) { civ3::ui::scroll_bar_press(this, a0, a1); return 0; }
void civ3::ScrollBar::resized(uint32_t a0, uint32_t a1) { civ3::ui::scroll_bar_resize(this, static_cast<int32_t>(a0), static_cast<int32_t>(a1)); }
uint32_t civ3::ScrollBar::key_down(uint32_t a0, int32_t a1) { return civ3::ui::scroll_bar_key(this, a0, static_cast<uint32_t>(a1)); }
void civ3::ScrollBar::paint() { return civ3::ui::scroll_bar_draw(this); }
uint32_t civ3::ScrollBar::left_released(int32_t a0, int32_t a1) { civ3::ui::scroll_bar_release(this, static_cast<uint32_t>(a0), static_cast<uint32_t>(a1)); return 0; }
void civ3::ScrollBar::delete_owned(uint32_t a0) { civ3::ui::scroll_bar_part_delete(static_cast<civ3::Surface*>(this), a0); }

// TextField: edit_field_vtable, 0x00667188, edit_field_surface_vtable, 0x00667170
civ3::Vtable civ3::TextField::class_vtable() const { return CIV3_VTABLE(edit_field_vtable); }
civ3::Vtable civ3::TextField::surface_class() const { return CIV3_VTABLE(edit_field_surface_vtable); }
void civ3::TextField::delete_instance(uint32_t a0) { civ3::ui::edit_field_delete(this, a0); }
void civ3::TextField::advance_focus() { civ3::ui::edit_field_focus_next(this); }
void civ3::TextField::mouse_move(uint32_t a0, uint32_t a1) { return civ3::ui::edit_field_mouse_move(this, static_cast<int32_t>(a0), static_cast<int32_t>(a1)); }
uint32_t civ3::TextField::press_key(uint32_t a0) { return static_cast<uint32_t>(civ3::ui::edit_field_key(this, a0)); }
uint32_t civ3::TextField::left_button_down(int32_t a0, int32_t a1) { civ3::ui::edit_field_press(this, a0, a1); return 0; }
uint32_t civ3::TextField::scroll_tracked(int32_t a0, int32_t a1) { return civ3::ui::text_field_redraw_2(this, static_cast<uint32_t>(a0), static_cast<uint32_t>(a1)); }
uint32_t civ3::TextField::scroll_moved(int32_t a0, int32_t a1) { return civ3::ui::window_scroll_notice(static_cast<civ3::Window*>(this), static_cast<uint32_t>(a0), static_cast<uint32_t>(a1)); }
uint32_t civ3::TextField::key_down(uint32_t a0, int32_t a1) { return static_cast<uint32_t>(civ3::ui::edit_field_character(this, static_cast<int32_t>(a0), static_cast<uint32_t>(a1))); }
void civ3::TextField::paint() { return civ3::ui::edit_field_paint(this); }
void civ3::TextField::set_focus(uint32_t a0) { return civ3::ui::edit_field_set_focus(this, a0); }
uint32_t civ3::TextField::left_released(int32_t a0, int32_t a1) { civ3::ui::edit_field_release(this, a0, a1); return 0; }
void civ3::TextField::delete_owned(uint32_t a0) { civ3::ui::edit_field_surface_delete(static_cast<civ3::Surface*>(this), a0); }

// ContextMenu: context_menu_vtable, 0x00671ac0, context_menu_surface_vtable, 0x00671aac
civ3::Vtable civ3::ContextMenu::class_vtable() const { return CIV3_VTABLE(context_menu_vtable); }
civ3::Vtable civ3::ContextMenu::surface_class() const { return CIV3_VTABLE(context_menu_surface_vtable); }
void civ3::ContextMenu::delete_instance(uint32_t a0) { civ3::ui::context_menu_delete(this, a0); }
void civ3::ContextMenu::input_leave(int32_t a0, int32_t a1) { civ3::ui::engine_noop_2(static_cast<const void*>(this), static_cast<uint32_t>(a0), static_cast<uint32_t>(a1)); }
void civ3::ContextMenu::mouse_move(uint32_t a0, uint32_t a1) { civ3::ui::context_menu_mouse_move(this, static_cast<int32_t>(a0), static_cast<int32_t>(a1)); }
uint32_t civ3::ContextMenu::left_button_down(int32_t a0, int32_t a1) { return civ3::ui::context_menu_mouse_down(this, a0, a1); }
uint32_t civ3::ContextMenu::close() { civ3::ui::window_dismiss(static_cast<civ3::Window*>(this)); return 0; }
uint32_t civ3::ContextMenu::key_down(uint32_t a0, int32_t a1) { return civ3::ui::context_menu_key_down(this, static_cast<int32_t>(a0), static_cast<uint32_t>(a1)); }
void civ3::ContextMenu::paint() { return civ3::ui::context_menu_draw(this); }
uint32_t civ3::ContextMenu::left_released(int32_t a0, int32_t a1) { return civ3::ui::context_menu_mouse_up(this, a0, a1); }
void civ3::ContextMenu::right_down(uint32_t a0, uint32_t a1) { civ3::ui::context_menu_right_down(this, static_cast<int32_t>(a0), static_cast<int32_t>(a1)); }
void civ3::ContextMenu::right_released(uint32_t a0, uint32_t a1) { civ3::ui::context_menu_right_up(this, static_cast<int32_t>(a0), static_cast<int32_t>(a1)); }
void civ3::ContextMenu::delete_owned(uint32_t a0) { civ3::ui::context_menu_surface_delete(static_cast<civ3::Surface*>(this), a0); }

// RightClickMenu: right_click_menu_vtable, 0x0066b240, right_click_menu_part_vtable, 0x0066b22c
civ3::Vtable civ3::ui::RightClickMenu::class_vtable() const { return CIV3_VTABLE(right_click_menu_vtable); }
civ3::Vtable civ3::ui::RightClickMenu::surface_class() const { return CIV3_VTABLE(right_click_menu_part_vtable); }
void civ3::ui::RightClickMenu::delete_instance(uint32_t a0) { civ3::ui::right_click_menu_delete(static_cast<civ3::ContextMenu*>(this), a0); }
uint32_t civ3::ui::RightClickMenu::is_running_modal() { return civ3::game::form_poll_network(); }
uint32_t civ3::ui::RightClickMenu::input_wheel(int32_t a0, int32_t a1, int32_t a2) { civ3::ui::right_click_menu_wheel(static_cast<civ3::ContextMenu*>(this), a0, a1, a2); return 0; }
void civ3::ui::RightClickMenu::delete_owned(uint32_t a0) { civ3::ui::right_click_menu_part_delete(static_cast<civ3::Surface*>(this), a0); }

// FileWindow: file_window_vtable, 0x00668c08, file_window_surface_vtable, 0x00668bf4
civ3::Vtable civ3::FileWindow::class_vtable() const { return CIV3_VTABLE(file_window_vtable); }
civ3::Vtable civ3::FileWindow::surface_class() const { return CIV3_VTABLE(file_window_surface_vtable); }
void civ3::FileWindow::delete_instance(uint32_t a0) { civ3::ui::file_window_delete(this, a0); }
uint32_t civ3::FileWindow::invoke_button(int32_t a0) { civ3::ui::file_window_clicked(this, a0); return 0; }
civ3::ScrollBar* civ3::FileWindow::make_scroll_bar() { return civ3::ui::file_window_make_scroll_bar(this); }
uint32_t civ3::FileWindow::translate_control_value(uint32_t a0) { return civ3::engine::engine_zero_argument(a0); }
uint32_t civ3::FileWindow::scroll_tracked(int32_t a0, int32_t a1) { return civ3::ui::file_window_list_slot_e4(this, a0, a1); }
uint32_t civ3::FileWindow::scroll_moved(int32_t a0, int32_t a1) { return civ3::ui::file_window_list_slot_e8(this, a0, a1); }
void civ3::FileWindow::list_selection(int32_t a0) { return civ3::ui::file_window_chosen(this, static_cast<uint32_t>(a0)); }
void civ3::FileWindow::list_row_chosen(int32_t a0) { return civ3::ui::file_window_ok(this, static_cast<uint32_t>(a0)); }
uint32_t civ3::FileWindow::close() { civ3::ui::file_window_hide(this); return 0; }
uint32_t civ3::FileWindow::key_down(uint32_t a0, int32_t a1) { civ3::ui::file_window_key_down(this, a0, static_cast<uint32_t>(a1)); return 0; }
uint32_t civ3::FileWindow::open(uint32_t a0) { civ3::ui::file_window_show(this, a0); return 0; }
void civ3::FileWindow::paint() { return civ3::ui::file_window_paint(this); }
void civ3::FileWindow::delete_owned(uint32_t a0) { civ3::ui::file_window_surface_delete(static_cast<civ3::Surface*>(this), a0); }

// PickerField: picker_field_vtable, 0x00672328, picker_field_surface_vtable, 0x00672310
civ3::Vtable civ3::PickerField::class_vtable() const { return CIV3_VTABLE(picker_field_vtable); }
civ3::Vtable civ3::PickerField::surface_class() const { return CIV3_VTABLE(picker_field_surface_vtable); }
void civ3::PickerField::delete_instance(uint32_t a0) { civ3::ui::picker_field_delete(this, a0); }
uint32_t civ3::PickerField::input_move(int32_t a0, int32_t a1, uint32_t a2) { return static_cast<uint32_t>(civ3::ui::picker_field_mouse_move(this, static_cast<uint32_t>(a0), static_cast<uint32_t>(a1), a2).bits()); }
uint32_t civ3::PickerField::invoke_button(int32_t a0) { return civ3::ui::picker_field_toggle(this, static_cast<uint32_t>(a0)); }
uint32_t civ3::PickerField::left_button_up(int32_t a0, int32_t a1) { return civ3::ui::picker_field_press(this, a0, a1); }
void civ3::PickerField::delete_owned(uint32_t a0) { civ3::ui::picker_field_surface_delete(static_cast<civ3::Surface*>(this), a0); }

// Popup: popup_base_vtable, 0x00666240, popup_part_base_vtable, 0x0066622c
civ3::Vtable civ3::Popup::class_vtable() const { return CIV3_VTABLE(popup_base_vtable); }
civ3::Vtable civ3::Popup::surface_class() const { return CIV3_VTABLE(popup_part_base_vtable); }
uint32_t civ3::Popup::attach_window(Window*) { civ3::detail::vtable_short_call_trap("popup_read_script", 2, 7); }
void civ3::Popup::delete_instance(uint32_t a0) { civ3::ui::popup_delete(static_cast<civ3::GamePopup*>(this), a0); }
uint32_t civ3::Popup::is_running_modal() { return civ3::ui::popup_none_shown(this); }
int32_t civ3::Popup::hit_frame(int32_t a0, int32_t a1) { return static_cast<int32_t>(civ3::ui::popup_hit_test(this, a0, a1)); }
void civ3::Popup::menu_to_screen(int32_t* a0, int32_t*) { civ3::ui::popup_set_choices_word_14e4(this, static_cast<uint32_t>(reinterpret_cast<uintptr_t>(a0))); }
void civ3::Popup::advisor_screen_made() { civ3::ui::popup_prepare(this); }
uint32_t civ3::Popup::invoke_button(int32_t a0) { return civ3::ui::popup_answer(this, a0); }
uint32_t civ3::Popup::release_key(uint32_t a0) { return civ3::ui::popup_movable1(this, a0); }
uint32_t civ3::Popup::press_key(uint32_t a0) { return civ3::ui::popup_take_answer(this, a0); }
uint32_t civ3::Popup::left_button_up(int32_t a0, int32_t a1) { return civ3::ui::engine_noop_2(static_cast<const void*>(this), static_cast<uint32_t>(a0), static_cast<uint32_t>(a1)); }
uint32_t civ3::Popup::left_button_down(int32_t a0, int32_t a1) { return civ3::ui::popup_click_region(this, a0, a1); }
void civ3::Popup::draw_frame_surfaces(int32_t a0) { civ3::ui::popup_draw_picture(this, a0); }
uint32_t civ3::Popup::key_down(uint32_t a0, int32_t a1) { return civ3::ui::popup_movable2(this, a0, static_cast<uint32_t>(a1)); }
void civ3::Popup::paint() { return civ3::ui::popup_draw_text(this); }
void civ3::Popup::reset() { civ3::detail::vtable_short_call_trap("popup_read_script", 1, 7); }
uint32_t civ3::Popup::frame_extent() { return civ3::engine::biq_record_destruct(); }
void civ3::Popup::delete_owned(uint32_t a0) { civ3::ui::popup_surface_delete(static_cast<civ3::Surface*>(this), a0); }
void civ3::Popup::refresh_answer() { civ3::engine::biq_record_destruct(); }
uint32_t civ3::Popup::prepare_to_show() { return civ3::ui::popup_prepare(this); }
void civ3::Popup::layout_window() { civ3::engine::biq_record_destruct(); }
void civ3::Popup::window_created() { civ3::engine::biq_record_destruct(); }
void civ3::Popup::position_buttons(int32_t* a0, int32_t* a1, uint32_t* a2) { return civ3::game::method_noop_3(a0, a1, a2); }
uint32_t civ3::Popup::can_show() { return civ3::game::method_one(); }
uint32_t civ3::Popup::draw_background() { return civ3::engine::engine_method_zero(); }
void civ3::Popup::layout_buttons() { civ3::engine::biq_record_destruct(); }
void civ3::Popup::finish_layout() { civ3::engine::biq_record_destruct(); }
void civ3::Popup::reset_contents() { civ3::engine::biq_record_destruct(); }
void civ3::Popup::begin_contents() { civ3::engine::biq_record_destruct(); }
uint32_t civ3::Popup::read_directive(char* a0) { return civ3::ui::popup_slot_1ac(static_cast<uint32_t>(reinterpret_cast<uintptr_t>(this)), static_cast<uint32_t>(reinterpret_cast<uintptr_t>(a0))); }
int32_t civ3::Popup::set_script_text(const char* a0, const char* a1, int32_t a2, Word a3, uint32_t a4, uint32_t a5) { return static_cast<int32_t>(civ3::ui::popup_read_script(this, a0, a1, a2, reinterpret_cast<const char*>(a3.bits()), a4, reinterpret_cast<civ3::Window*>(static_cast<uintptr_t>(a5)))); }
int32_t civ3::Popup::read_script(const char* a0, const char* a1, int32_t a2, const char* a3, uint32_t a4, Window* a5) { return static_cast<int32_t>(civ3::ui::popup_read_script(this, a0, a1, a2, a3, a4, a5)); }

// GamePopup: popup_vtable, 0x00666408, popup_part_vtable, 0x006663f0
civ3::Vtable civ3::GamePopup::class_vtable() const { return CIV3_VTABLE(popup_vtable); }
civ3::Vtable civ3::GamePopup::surface_class() const { return CIV3_VTABLE(popup_part_vtable); }
uint32_t civ3::GamePopup::attach_window(Window*) { civ3::detail::vtable_short_call_trap("game_popup_read_script", 2, 7); }
void civ3::GamePopup::delete_instance(uint32_t a0) { civ3::ui::game_popup_delete(this, a0); }
uint32_t civ3::GamePopup::is_running_modal() { return civ3::ui::game_popup_poll(this); }
uint32_t civ3::GamePopup::invoke_button(int32_t a0) { civ3::ui::game_popup_answer(this, a0); return 0; }
void civ3::GamePopup::mouse_move(uint32_t a0, uint32_t a1) { return civ3::ui::game_popup_mouse_move(this, static_cast<int32_t>(a0), static_cast<int32_t>(a1)); }
uint32_t civ3::GamePopup::follow_number_link(uint32_t a0, int32_t a1) { return civ3::ui::game_popup_show_civilopedia_entry(this, static_cast<int32_t>(a0), a1); }
uint32_t civ3::GamePopup::follow_name_link(uint32_t a0, const char* a1) { return civ3::ui::game_popup_open_civilopedia(this, static_cast<int32_t>(a0), a1); }
uint32_t civ3::GamePopup::left_button_up(int32_t a0, int32_t a1) { civ3::ui::game_popup_close_with_head(this, static_cast<uint32_t>(a0), static_cast<uint32_t>(a1)); return 0; }
void civ3::GamePopup::closing() { civ3::ui::game_popup_close_head(this); }
void civ3::GamePopup::opening() { civ3::ui::game_popup_show_head(this); }
void civ3::GamePopup::reset() { civ3::detail::vtable_short_call_trap("game_popup_read_script", 1, 7); }
uint32_t civ3::GamePopup::frame_extent() { civ3::ui::game_popup_hide_head(this); return 0; }
void civ3::GamePopup::delete_owned(uint32_t a0) { civ3::ui::game_popup_surface_delete(static_cast<civ3::Surface*>(this), a0); }
void civ3::GamePopup::refresh_answer() { return civ3::ui::game_popup_hide_head(this); }
void civ3::GamePopup::position_buttons(int32_t* a0, int32_t* a1, uint32_t* a2) { return civ3::ui::game_popup_text_limit(this, a0, static_cast<uint32_t>(reinterpret_cast<uintptr_t>(a1)), static_cast<uint32_t>(reinterpret_cast<uintptr_t>(a2))); }
uint32_t civ3::GamePopup::can_show() { return static_cast<uint32_t>(civ3::ui::popup_begin_showing(this)); }
void civ3::GamePopup::finish_layout() { civ3::ui::game_popup_place_beside_head(this); }
void civ3::GamePopup::reset_contents() { return civ3::ui::game_popup_hide_head(this); }
void civ3::GamePopup::begin_contents() { civ3::ui::game_popup_reset_style(this); }
uint32_t civ3::GamePopup::read_directive(char* a0) { return civ3::ui::game_popup_read_directive(this, a0); }
int32_t civ3::GamePopup::set_script_text(const char* a0, const char* a1, int32_t a2, Word a3, uint32_t a4, uint32_t a5) { return static_cast<int32_t>(civ3::ui::game_popup_read_script(this, a0, a1, a2, reinterpret_cast<const char*>(a3.bits()), a4, reinterpret_cast<civ3::Window*>(static_cast<uintptr_t>(a5)))); }
int32_t civ3::GamePopup::read_script(const char* a0, const char* a1, int32_t a2, const char* a3, uint32_t a4, Window* a5) { return static_cast<int32_t>(civ3::ui::game_popup_read_script(this, a0, a1, a2, a3, a4, a5)); }

// PickerPopup: picker_popup_vtable, 0x00672160, picker_popup_surface_vtable, 0x00672148
civ3::Vtable civ3::PickerPopup::class_vtable() const { return CIV3_VTABLE(picker_popup_vtable); }
civ3::Vtable civ3::PickerPopup::surface_class() const { return CIV3_VTABLE(picker_popup_surface_vtable); }
void civ3::PickerPopup::delete_instance(uint32_t a0) { civ3::ui::picker_popup_delete(static_cast<civ3::Popup*>(this), a0); }
void civ3::PickerPopup::input_leave(int32_t a0, int32_t a1) { civ3::ui::engine_noop_2(static_cast<const void*>(this), static_cast<uint32_t>(a0), static_cast<uint32_t>(a1)); }
void civ3::PickerPopup::mouse_move(uint32_t a0, uint32_t a1) { civ3::ui::engine_noop_2(static_cast<const void*>(this), a0, a1); }
uint32_t civ3::PickerPopup::left_button_up(int32_t a0, int32_t a1) { return civ3::ui::picker_popup_chosen(static_cast<civ3::Popup*>(this), a0, a1); }
void civ3::PickerPopup::delete_owned(uint32_t a0) { civ3::ui::picker_popup_surface_delete(static_cast<civ3::Surface*>(this), a0); }

// NoticePopup: notice_popup_vtable, 0x00668a40, notice_popup_part_vtable, 0x00668a2c
civ3::Vtable civ3::NoticePopup::class_vtable() const { return CIV3_VTABLE(notice_popup_vtable); }
civ3::Vtable civ3::NoticePopup::surface_class() const { return CIV3_VTABLE(notice_popup_part_vtable); }
void civ3::NoticePopup::delete_instance(uint32_t a0) { civ3::ui::notice_popup_delete(this, a0); }
void civ3::NoticePopup::closing() { civ3::ui::notice_popup_close_head(this); }
void civ3::NoticePopup::delete_owned(uint32_t a0) { civ3::ui::notice_popup_surface_delete(static_cast<civ3::Surface*>(this), a0); }
void civ3::NoticePopup::reset_contents() { return civ3::ui::notice_popup_closed(this); }

// ListBoxBase: list_part_vtable, 0x006716d4
civ3::Vtable civ3::ListBoxBase::part_class() const { return CIV3_VTABLE(list_part_vtable); }
int32_t civ3::ListBoxBase::attach_to(Window*, int32_t, int32_t, uint32_t) { civ3::detail::vtable_purecall_trap("list_part_vtable", 0x4, "_purecall"); }

// ListBox: list_box_vtable, 0x00671a58, list_box_form_vtable, 0x006718e8, list_box_surface_vtable, 0x006718d0, list_box_part_vtable, 0x006718c4
civ3::Vtable civ3::ListBox::list_box_class() const { return CIV3_VTABLE(list_box_vtable); }
civ3::Vtable civ3::ListBox::class_vtable() const { return CIV3_VTABLE(list_box_form_vtable); }
civ3::Vtable civ3::ListBox::surface_class() const { return CIV3_VTABLE(list_box_surface_vtable); }
civ3::Vtable civ3::ListBox::part_class() const { return CIV3_VTABLE(list_box_part_vtable); }
civ3::Window* civ3::ListBox::inherited_scroll_bar() { return static_cast<civ3::Window*>(civ3::ui::list_box_slot_18(static_cast<civ3::Form*>(this))); }
civ3::Window* civ3::ListBox::detach_scroll_bar(Window* a0) { return reinterpret_cast<civ3::Window*>(static_cast<uintptr_t>(civ3::ui::list_box_slot_1c(static_cast<civ3::Form*>(this), static_cast<uint32_t>(reinterpret_cast<uintptr_t>(a0))))); }
void civ3::ListBox::delete_instance(uint32_t a0) { civ3::ui::list_box_delete_thunk(static_cast<civ3::Form*>(this), a0); }
uint32_t civ3::ListBox::input_wheel(int32_t a0, int32_t a1, int32_t a2) { civ3::ui::list_box_slot_64(static_cast<civ3::Form*>(this), a0, a1, a2); return 0; }
void civ3::ListBox::input_leave(int32_t a0, int32_t a1) { return civ3::ui::list_box_slot_70(static_cast<civ3::Form*>(this), a0, a1); }
void civ3::ListBox::mouse_move(uint32_t a0, uint32_t a1) { civ3::ui::list_box_slot_6c(static_cast<civ3::Form*>(this), static_cast<int32_t>(a0), static_cast<int32_t>(a1)); }
uint32_t civ3::ListBox::press_key(uint32_t a0) { return civ3::ui::list_box_slot_90(static_cast<civ3::Form*>(this), a0); }
uint32_t civ3::ListBox::left_button_up(int32_t a0, int32_t a1) { civ3::ui::list_box_slot_74(static_cast<civ3::Form*>(this), a0, a1); return 0; }
uint32_t civ3::ListBox::left_button_down(int32_t a0, int32_t a1) { return civ3::ui::list_box_slot_78(static_cast<civ3::Form*>(this), a0, a1); }
uint32_t civ3::ListBox::left_double_click(int32_t a0, int32_t a1) { civ3::ui::list_box_slot_98(static_cast<civ3::Form*>(this), a0, a1); return 0; }
uint32_t civ3::ListBox::scroll_tracked(int32_t a0, int32_t a1) { return civ3::ui::list_box_slot_e4(static_cast<civ3::Form*>(this), a0, a1); }
uint32_t civ3::ListBox::scroll_moved(int32_t a0, int32_t a1) { civ3::ui::list_box_slot_e8(static_cast<civ3::Form*>(this), a0, a1); return 0; }
void civ3::ListBox::paint() { civ3::ui::list_box_slot_58(static_cast<civ3::Form*>(this)); }
void civ3::ListBox::set_focus(uint32_t a0) { civ3::ui::list_box_slot_f0(static_cast<civ3::Form*>(this), a0); }
void civ3::ListBox::right_double_click(uint32_t a0, uint32_t a1) { civ3::ui::list_box_slot_9c(static_cast<civ3::Form*>(this), static_cast<int32_t>(a0), static_cast<int32_t>(a1)); }
void civ3::ListBox::right_down(uint32_t a0, uint32_t a1) { civ3::ui::list_box_slot_84(static_cast<civ3::Form*>(this), static_cast<int32_t>(a0), static_cast<int32_t>(a1)); }
void civ3::ListBox::delete_owned(uint32_t a0) { civ3::ui::list_box_surface_delete(static_cast<civ3::Surface*>(this), a0); }
int32_t civ3::ListBox::attach_to(Window* a0, int32_t a1, int32_t a2, uint32_t a3) { return civ3::ui::list_box_part_attach(static_cast<civ3::ListBoxBase*>(this), a0, a1, a2, a3); }
void civ3::ListBox::draw_row(int32_t a0) { return civ3::ui::list_box_draw_row(this, a0); }

// TaggedListBox: tagged_list_box_vtable, 0x00666748, tagged_list_box_form_vtable, 0x006665d8, tagged_list_box_surface_vtable, 0x006665c4, tagged_list_box_part_vtable, 0x006665b8
civ3::Vtable civ3::TaggedListBox::list_box_class() const { return CIV3_VTABLE(tagged_list_box_vtable); }
civ3::Vtable civ3::TaggedListBox::class_vtable() const { return CIV3_VTABLE(tagged_list_box_form_vtable); }
civ3::Vtable civ3::TaggedListBox::surface_class() const { return CIV3_VTABLE(tagged_list_box_surface_vtable); }
civ3::Vtable civ3::TaggedListBox::part_class() const { return CIV3_VTABLE(tagged_list_box_part_vtable); }
civ3::Window* civ3::TaggedListBox::inherited_scroll_bar() { return static_cast<civ3::Window*>(civ3::ui::tagged_list_box_slot_18(static_cast<civ3::Form*>(this))); }
civ3::Window* civ3::TaggedListBox::detach_scroll_bar(Window* a0) { return reinterpret_cast<civ3::Window*>(static_cast<uintptr_t>(civ3::ui::tagged_list_box_slot_1c(static_cast<civ3::Form*>(this), static_cast<uint32_t>(reinterpret_cast<uintptr_t>(a0))))); }
void civ3::TaggedListBox::delete_instance(uint32_t a0) { civ3::ui::tagged_list_box_form_delete(static_cast<civ3::Form*>(this), a0); }
uint32_t civ3::TaggedListBox::input_wheel(int32_t a0, int32_t a1, int32_t a2) { return civ3::ui::tagged_list_box_slot_64(static_cast<civ3::Form*>(this), a0, static_cast<uint32_t>(a1), static_cast<uint32_t>(a2)); }
void civ3::TaggedListBox::input_leave(int32_t a0, int32_t a1) { civ3::ui::tagged_list_box_slot_70(static_cast<civ3::Form*>(this), static_cast<uint32_t>(a0), static_cast<uint32_t>(a1)); }
void civ3::TaggedListBox::mouse_move(uint32_t a0, uint32_t a1) { civ3::ui::tagged_list_box_slot_6c(static_cast<civ3::Form*>(this), a0, a1); }
uint32_t civ3::TaggedListBox::press_key(uint32_t a0) { return civ3::ui::tagged_list_box_key_down(static_cast<civ3::Form*>(this), a0); }
uint32_t civ3::TaggedListBox::left_button_up(int32_t a0, int32_t a1) { return civ3::ui::tagged_list_box_slot_74(static_cast<civ3::Form*>(this), static_cast<uint32_t>(a0), static_cast<uint32_t>(a1)); }
uint32_t civ3::TaggedListBox::left_button_down(int32_t a0, int32_t a1) { return civ3::ui::tagged_list_box_slot_78(static_cast<civ3::Form*>(this), static_cast<uint32_t>(a0), static_cast<uint32_t>(a1)); }
uint32_t civ3::TaggedListBox::left_double_click(int32_t a0, int32_t a1) { return civ3::ui::tagged_list_box_slot_98(static_cast<civ3::Form*>(this), static_cast<uint32_t>(a0), static_cast<uint32_t>(a1)); }
uint32_t civ3::TaggedListBox::scroll_tracked(int32_t a0, int32_t a1) { return civ3::ui::tagged_list_box_slot_e4(static_cast<civ3::Form*>(this), static_cast<uint32_t>(a0), static_cast<uint32_t>(a1)); }
uint32_t civ3::TaggedListBox::scroll_moved(int32_t a0, int32_t a1) { return civ3::ui::tagged_list_box_slot_e8(static_cast<civ3::Form*>(this), a0, a1); }
void civ3::TaggedListBox::paint() { civ3::ui::tagged_list_box_slot_58(static_cast<civ3::Form*>(this)); }
void civ3::TaggedListBox::set_focus(uint32_t a0) { civ3::ui::tagged_list_box_slot_f0(static_cast<civ3::Form*>(this), a0); }
void civ3::TaggedListBox::right_double_click(uint32_t a0, uint32_t a1) { civ3::ui::tagged_list_box_slot_9c(static_cast<civ3::Form*>(this), a0, a1); }
void civ3::TaggedListBox::right_down(uint32_t a0, uint32_t a1) { civ3::ui::tagged_list_box_slot_84(static_cast<civ3::Form*>(this), a0, a1); }
void civ3::TaggedListBox::delete_owned(uint32_t a0) { civ3::ui::tagged_list_box_surface_delete(static_cast<civ3::Surface*>(this), a0); }
int32_t civ3::TaggedListBox::attach_to(Window* a0, int32_t a1, int32_t a2, uint32_t a3) { return static_cast<int32_t>(civ3::ui::tagged_list_box_part_attach(static_cast<civ3::ListBoxBase*>(this), a0, a1, a2, a3)); }
void civ3::TaggedListBox::draw_row(int32_t a0) { civ3::ui::city_list_draw_row(this, a0); }

// DropList: drop_list_vtable, 0x00672138, drop_list_form_vtable, 0x00671fc8, drop_list_surface_vtable, 0x00671fb4, drop_list_part_vtable, 0x00671fa8
civ3::Vtable civ3::DropList::list_box_class() const { return CIV3_VTABLE(drop_list_vtable); }
civ3::Vtable civ3::DropList::class_vtable() const { return CIV3_VTABLE(drop_list_form_vtable); }
civ3::Vtable civ3::DropList::surface_class() const { return CIV3_VTABLE(drop_list_surface_vtable); }
civ3::Vtable civ3::DropList::part_class() const { return CIV3_VTABLE(drop_list_part_vtable); }
civ3::Window* civ3::DropList::inherited_scroll_bar() { return static_cast<civ3::Window*>(civ3::ui::drop_list_slot_18(static_cast<civ3::Form*>(this))); }
civ3::Window* civ3::DropList::detach_scroll_bar(Window* a0) { return reinterpret_cast<civ3::Window*>(static_cast<uintptr_t>(civ3::ui::drop_list_slot_1c(static_cast<civ3::Form*>(this), static_cast<uint32_t>(reinterpret_cast<uintptr_t>(a0))))); }
void civ3::DropList::delete_instance(uint32_t a0) { civ3::ui::drop_list_delete(static_cast<civ3::Form*>(this), a0); }
uint32_t civ3::DropList::input_wheel(int32_t a0, int32_t a1, int32_t a2) { civ3::ui::drop_list_slot_64(static_cast<civ3::Form*>(this), a0, a1, a2); return 0; }
void civ3::DropList::input_leave(int32_t a0, int32_t a1) { return civ3::ui::drop_list_slot_70(static_cast<civ3::Form*>(this), a0, a1); }
void civ3::DropList::mouse_move(uint32_t a0, uint32_t a1) { civ3::ui::drop_list_slot_6c(static_cast<civ3::Form*>(this), static_cast<int32_t>(a0), static_cast<int32_t>(a1)); }
uint32_t civ3::DropList::press_key(uint32_t a0) { return civ3::ui::drop_list_slot_90(static_cast<civ3::Form*>(this), a0); }
uint32_t civ3::DropList::left_button_up(int32_t a0, int32_t a1) { return civ3::ui::drop_list_slot_74(static_cast<civ3::Form*>(this), a0, a1); }
uint32_t civ3::DropList::left_button_down(int32_t a0, int32_t a1) { return civ3::ui::drop_list_slot_78(static_cast<civ3::Form*>(this), a0, a1); }
uint32_t civ3::DropList::left_double_click(int32_t a0, int32_t a1) { civ3::ui::drop_list_slot_98(static_cast<civ3::Form*>(this), a0, a1); return 0; }
uint32_t civ3::DropList::scroll_tracked(int32_t a0, int32_t a1) { return civ3::ui::drop_list_slot_e4(static_cast<civ3::Form*>(this), a0, a1); }
uint32_t civ3::DropList::scroll_moved(int32_t a0, int32_t a1) { civ3::ui::drop_list_slot_e8(static_cast<civ3::Form*>(this), a0, a1); return 0; }
void civ3::DropList::paint() { civ3::ui::drop_list_slot_58(static_cast<civ3::Form*>(this)); }
void civ3::DropList::set_focus(uint32_t a0) { civ3::ui::drop_list_slot_f0(static_cast<civ3::Form*>(this), a0); }
void civ3::DropList::right_double_click(uint32_t a0, uint32_t a1) { civ3::ui::drop_list_slot_9c(static_cast<civ3::Form*>(this), static_cast<int32_t>(a0), static_cast<int32_t>(a1)); }
void civ3::DropList::right_down(uint32_t a0, uint32_t a1) { civ3::ui::drop_list_slot_84(static_cast<civ3::Form*>(this), static_cast<int32_t>(a0), static_cast<int32_t>(a1)); }
void civ3::DropList::delete_owned(uint32_t a0) { civ3::ui::drop_list_surface_delete(static_cast<civ3::Surface*>(this), a0); }
int32_t civ3::DropList::attach_to(Window* a0, int32_t a1, int32_t a2, uint32_t a3) { return civ3::ui::drop_list_part_attach(static_cast<civ3::ListBoxBase*>(this), a0, a1, a2, a3); }

// CheckBox: check_box_vtable, 0x00671c70, check_box_surface_vtable, 0x00671c58, check_box_part_vtable, 0x00671c4c
civ3::Vtable civ3::CheckBox::class_vtable() const { return CIV3_VTABLE(check_box_vtable); }
civ3::Vtable civ3::CheckBox::surface_class() const { return CIV3_VTABLE(check_box_surface_vtable); }
civ3::Vtable civ3::CheckBox::part_class() const { return CIV3_VTABLE(check_box_part_vtable); }
void civ3::CheckBox::delete_instance(uint32_t a0) { civ3::ui::check_box_delete(static_cast<civ3::Form*>(this), a0); }
void civ3::CheckBox::input_leave(int32_t a0, int32_t a1) { civ3::ui::check_box_slot_70(static_cast<civ3::Form*>(this), a0, a1); }
void civ3::CheckBox::mouse_move(uint32_t a0, uint32_t a1) { civ3::ui::check_box_slot_6c(static_cast<civ3::Form*>(this), static_cast<int32_t>(a0), static_cast<int32_t>(a1)); }
uint32_t civ3::CheckBox::press_key(uint32_t a0) { return civ3::ui::check_box_slot_90(static_cast<civ3::Form*>(this), a0); }
uint32_t civ3::CheckBox::left_button_down(int32_t a0, int32_t a1) { return civ3::ui::check_box_slot_78(static_cast<civ3::Form*>(this), a0, a1); }
uint32_t civ3::CheckBox::left_double_click(int32_t a0, int32_t a1) { return civ3::ui::check_box_slot_98(static_cast<civ3::Form*>(this), a0, a1); }
void civ3::CheckBox::paint() { civ3::ui::check_box_slot_58(static_cast<civ3::Form*>(this)); }
void civ3::CheckBox::set_focus(uint32_t a0) { civ3::ui::check_box_slot_f0(static_cast<civ3::Form*>(this), a0); }
void civ3::CheckBox::delete_owned(uint32_t a0) { civ3::ui::check_box_surface_delete(static_cast<civ3::Surface*>(this), a0); }
int32_t civ3::CheckBox::attach_to(Window* a0, int32_t a1, int32_t a2, uint32_t a3) { return static_cast<int32_t>(civ3::ui::check_box_part_attach(static_cast<civ3::ListBoxBase*>(this), a0, a1, a2, a3)); }

// RadioList: radio_list_form_vtable, 0x00666778, radio_list_surface_vtable, 0x00666764, radio_list_part_vtable, 0x00666758
civ3::Vtable civ3::RadioList::class_vtable() const { return CIV3_VTABLE(radio_list_form_vtable); }
civ3::Vtable civ3::RadioList::surface_class() const { return CIV3_VTABLE(radio_list_surface_vtable); }
civ3::Vtable civ3::RadioList::part_class() const { return CIV3_VTABLE(radio_list_part_vtable); }
void civ3::RadioList::delete_instance(uint32_t a0) { civ3::ui::radio_list_delete(static_cast<civ3::Form*>(this), a0); }
void civ3::RadioList::input_leave(int32_t a0, int32_t a1) { civ3::ui::radio_list_slot_70(static_cast<civ3::Form*>(this), a0, a1); }
void civ3::RadioList::mouse_move(uint32_t a0, uint32_t a1) { civ3::ui::radio_list_slot_6c(static_cast<civ3::Form*>(this), static_cast<int32_t>(a0), static_cast<int32_t>(a1)); }
uint32_t civ3::RadioList::press_key(uint32_t a0) { return civ3::ui::radio_list_slot_90(static_cast<civ3::Form*>(this), a0); }
uint32_t civ3::RadioList::left_button_down(int32_t a0, int32_t a1) { return civ3::ui::radio_list_slot_78(static_cast<civ3::Form*>(this), a0, a1); }
uint32_t civ3::RadioList::left_double_click(int32_t a0, int32_t a1) { return civ3::ui::radio_list_slot_98(static_cast<civ3::Form*>(this), a0, a1); }
void civ3::RadioList::paint() { civ3::ui::radio_list_slot_58(static_cast<civ3::Form*>(this)); }
void civ3::RadioList::set_focus(uint32_t a0) { civ3::ui::radio_list_slot_f0(static_cast<civ3::Form*>(this), a0); }
void civ3::RadioList::delete_owned(uint32_t a0) { civ3::ui::radio_list_surface_delete(static_cast<civ3::Surface*>(this), a0); }
int32_t civ3::RadioList::attach_to(Window* a0, int32_t a1, int32_t a2, uint32_t a3) { return static_cast<int32_t>(civ3::ui::radio_list_part_attach(static_cast<civ3::ListBoxBase*>(this), a0, a1, a2, a3)); }

// ChoiceGrid: choice_grid_form_vtable, 0x00671730, choice_grid_surface_vtable, 0x0067171c, choice_grid_part_vtable, 0x00671710
civ3::Vtable civ3::ChoiceGrid::class_vtable() const { return CIV3_VTABLE(choice_grid_form_vtable); }
civ3::Vtable civ3::ChoiceGrid::surface_class() const { return CIV3_VTABLE(choice_grid_surface_vtable); }
civ3::Vtable civ3::ChoiceGrid::part_class() const { return CIV3_VTABLE(choice_grid_part_vtable); }
void civ3::ChoiceGrid::delete_instance(uint32_t) { civ3::detail::vtable_dropped_trap("choice_grid_form_vtable", 0x0, "grid_complete"); }
void civ3::ChoiceGrid::input_leave(int32_t a0, int32_t a1) { civ3::ui::choice_grid_slot_6c(static_cast<civ3::Form*>(this), static_cast<uint32_t>(a0), static_cast<uint32_t>(a1)); }
void civ3::ChoiceGrid::mouse_move(uint32_t a0, uint32_t a1) { civ3::ui::choice_grid_slot_6c(static_cast<civ3::Form*>(this), a0, a1); }
uint32_t civ3::ChoiceGrid::press_key(uint32_t a0) { return civ3::ui::choice_grid_slot_90(static_cast<civ3::Form*>(this), a0); }
uint32_t civ3::ChoiceGrid::left_button_up(int32_t a0, int32_t a1) { return civ3::ui::choice_grid_slot_74(static_cast<civ3::Form*>(this), a0, a1); }
uint32_t civ3::ChoiceGrid::left_button_down(int32_t a0, int32_t a1) { return civ3::ui::choice_grid_slot_78(static_cast<civ3::Form*>(this), a0, a1); }
uint32_t civ3::ChoiceGrid::left_double_click(int32_t a0, int32_t a1) { return civ3::ui::choice_grid_slot_98(static_cast<civ3::Form*>(this), a0, a1); }
void civ3::ChoiceGrid::paint() { civ3::ui::choice_grid_slot_58(static_cast<civ3::Form*>(this)); }
void civ3::ChoiceGrid::set_focus(uint32_t a0) { civ3::ui::choice_grid_slot_f0(static_cast<civ3::Form*>(this), a0); }
void civ3::ChoiceGrid::right_double_click(uint32_t a0, uint32_t a1) { civ3::ui::choice_grid_slot_9c(static_cast<civ3::Form*>(this), static_cast<int32_t>(a0), static_cast<int32_t>(a1)); }
uint32_t civ3::ChoiceGrid::left_released(int32_t a0, int32_t a1) { return civ3::ui::choice_grid_slot_7c(static_cast<civ3::Form*>(this), a0, a1); }
void civ3::ChoiceGrid::right_up(uint32_t a0, uint32_t a1) { civ3::ui::choice_grid_slot_80(static_cast<civ3::Form*>(this), static_cast<int32_t>(a0), static_cast<int32_t>(a1)); }
void civ3::ChoiceGrid::right_down(uint32_t a0, uint32_t a1) { civ3::ui::choice_grid_slot_84(static_cast<civ3::Form*>(this), static_cast<int32_t>(a0), static_cast<int32_t>(a1)); }
void civ3::ChoiceGrid::right_released(uint32_t a0, uint32_t a1) { civ3::ui::choice_grid_slot_88(static_cast<civ3::Form*>(this), static_cast<int32_t>(a0), static_cast<int32_t>(a1)); }
void civ3::ChoiceGrid::delete_owned(uint32_t) { civ3::detail::vtable_dropped_trap("choice_grid_surface_vtable", 0xc, "grid_complete"); }
int32_t civ3::ChoiceGrid::attach_to(Window* a0, int32_t a1, int32_t a2, uint32_t a3) { return static_cast<int32_t>(civ3::ui::choice_grid_attach_thunk(static_cast<civ3::ListBoxBase*>(this), a0, a1, a2, a3)); }

// TextFieldGroup: text_field_group_form_vtable, 0x00671e10, text_field_group_surface_vtable, 0x00671dfc, text_field_group_part_vtable, 0x00671df0
civ3::Vtable civ3::TextFieldGroup::class_vtable() const { return CIV3_VTABLE(text_field_group_form_vtable); }
civ3::Vtable civ3::TextFieldGroup::surface_class() const { return CIV3_VTABLE(text_field_group_surface_vtable); }
civ3::Vtable civ3::TextFieldGroup::part_class() const { return CIV3_VTABLE(text_field_group_part_vtable); }
void civ3::TextFieldGroup::delete_instance(uint32_t a0) { civ3::engine::text_field_delete(static_cast<civ3::Form*>(this), a0); }
void civ3::TextFieldGroup::advance_focus() { return civ3::engine::text_field_focus_next_thunk(static_cast<civ3::Form*>(this)); }
void civ3::TextFieldGroup::paint() { return civ3::engine::text_field_paint_thunk(static_cast<civ3::Form*>(this)); }
void civ3::TextFieldGroup::set_focus(uint32_t a0) { return civ3::engine::text_field_set_focus_thunk(static_cast<civ3::Form*>(this), a0); }
void civ3::TextFieldGroup::delete_owned(uint32_t a0) { civ3::engine::text_field_surface_delete(static_cast<civ3::Surface*>(this), a0); }
int32_t civ3::TextFieldGroup::attach_to(Window* a0, int32_t a1, int32_t a2, uint32_t a3) { return static_cast<int32_t>(civ3::engine::text_field_make_thunk(static_cast<civ3::ListBoxBase*>(this), a0, a1, a2, a3)); }

// PopupChoices: popup_choices_vtable, 0x00666a78, popup_choices_form_vtable, 0x00666908, popup_choices_surface_vtable, 0x006668f4, popup_choices_part_vtable, 0x006668e8
civ3::Vtable civ3::PopupChoices::list_box_class() const { return CIV3_VTABLE(popup_choices_vtable); }
civ3::Vtable civ3::PopupChoices::class_vtable() const { return CIV3_VTABLE(popup_choices_form_vtable); }
civ3::Vtable civ3::PopupChoices::surface_class() const { return CIV3_VTABLE(popup_choices_surface_vtable); }
civ3::Vtable civ3::PopupChoices::part_class() const { return CIV3_VTABLE(popup_choices_part_vtable); }
uint32_t civ3::PopupChoices::attach_window(Window*) { civ3::detail::vtable_dropped_trap("popup_choices_form_vtable", 0x170, "past the class's vtable"); }
civ3::Window* civ3::PopupChoices::inherited_scroll_bar() { return static_cast<civ3::Window*>(civ3::ui::popup_choices_slot_18(static_cast<civ3::Form*>(this))); }
civ3::Window* civ3::PopupChoices::detach_scroll_bar(Window* a0) { return reinterpret_cast<civ3::Window*>(static_cast<uintptr_t>(civ3::ui::popup_choices_slot_1c(static_cast<civ3::Form*>(this), static_cast<uint32_t>(reinterpret_cast<uintptr_t>(a0))))); }
void civ3::PopupChoices::delete_instance(uint32_t a0) { civ3::ui::popup_choices_delete(static_cast<civ3::Form*>(this), a0); }
uint32_t civ3::PopupChoices::is_running_modal() { return civ3::game::method_one(); }
uint32_t civ3::PopupChoices::input_wheel(int32_t a0, int32_t a1, int32_t a2) { return civ3::ui::popup_choices_slot_64(static_cast<civ3::Form*>(this), a0, a1, a2); }
uint32_t civ3::PopupChoices::input_move(int32_t a0, int32_t a1, uint32_t a2) { civ3::engine::window_route_move(static_cast<civ3::Window*>(static_cast<civ3::Form*>(this)), static_cast<uint32_t>(a0), static_cast<uint32_t>(a1), a2); return 0; }
void civ3::PopupChoices::input_leave(int32_t a0, int32_t a1) { civ3::ui::popup_choices_slot_70(static_cast<civ3::Form*>(this), a0, a1); }
void civ3::PopupChoices::input_key(uint32_t a0, uint32_t a1) { civ3::engine::window_route_key(static_cast<civ3::Window*>(static_cast<civ3::Form*>(this)), a0, a1); }
uint32_t civ3::PopupChoices::input_character(uint32_t a0) { civ3::engine::window_character(static_cast<civ3::Window*>(static_cast<civ3::Form*>(this)), static_cast<uint8_t>(a0)); return 0; }
void civ3::PopupChoices::input_left_down(uint32_t a0, int32_t a1, int32_t a2, uint32_t a3) { return civ3::engine::window_route_left_down(static_cast<civ3::Window*>(static_cast<civ3::Form*>(this)), a0, static_cast<uint32_t>(a1), static_cast<uint32_t>(a2), a3); }
uint32_t civ3::PopupChoices::input_left_up(int32_t a0, int32_t a1, uint32_t a2) { civ3::engine::window_route_left_up(static_cast<civ3::Window*>(static_cast<civ3::Form*>(this)), static_cast<uint32_t>(a0), static_cast<uint32_t>(a1), a2); return 0; }
void civ3::PopupChoices::input_right_down(uint32_t a0, int32_t a1, int32_t a2, uint32_t a3) { return civ3::engine::window_route_right_down(static_cast<civ3::Window*>(static_cast<civ3::Form*>(this)), a0, static_cast<uint32_t>(a1), static_cast<uint32_t>(a2), a3); }
uint32_t civ3::PopupChoices::input_right_up(int32_t a0, int32_t a1, uint32_t a2) { civ3::engine::window_route_right_up(static_cast<civ3::Window*>(static_cast<civ3::Form*>(this)), static_cast<uint32_t>(a0), static_cast<uint32_t>(a1), a2); return 0; }
int32_t civ3::PopupChoices::hit_frame(int32_t a0, int32_t a1) { return civ3::engine::window_hit_frame(static_cast<civ3::Window*>(static_cast<civ3::Form*>(this)), a0, a1); }
void civ3::PopupChoices::button_hovered(int32_t a0, uint32_t a1) { return civ3::game::method_noop_2(a0, a1); }
uint32_t civ3::PopupChoices::button_repeated(int32_t a0) { return civ3::game::method_zero_1(a0); }
void civ3::PopupChoices::button_released(int32_t a0) { return civ3::game::method_noop_1(a0); }
void civ3::PopupChoices::button_pressed(int32_t a0) { return civ3::game::method_noop_1(a0); }
void civ3::PopupChoices::button_state(int32_t a0, int32_t a1) { return civ3::game::method_noop_2(a0, a1); }
uint32_t civ3::PopupChoices::draw_button_text(Window* a0, const char* a1, int32_t a2) { return civ3::game::method_zero_3(a0, a1, a2); }
void civ3::PopupChoices::menu_to_screen(int32_t*, int32_t*) { civ3::detail::vtable_dropped_trap("popup_choices_form_vtable", 0x180, "past the class's vtable"); }
void civ3::PopupChoices::advisor_screen_made() { civ3::detail::vtable_dropped_trap("popup_choices_form_vtable", 0x184, "past the class's vtable"); }
uint32_t civ3::PopupChoices::invoke_button(int32_t a0) { civ3::game::method_noop_1(a0); return 0; }
void civ3::PopupChoices::advance_focus() { civ3::ui::popup_choices_slot_12c(static_cast<civ3::Form*>(this)); }
uint32_t civ3::PopupChoices::region_mouse_move(uint32_t a0, uint32_t a1, UiRect* a2) { return civ3::game::method_zero_3(a0, a1, a2); }
void civ3::PopupChoices::mouse_move(uint32_t a0, uint32_t a1) { civ3::ui::popup_choices_slot_6c(static_cast<civ3::Form*>(this), static_cast<int32_t>(a0), static_cast<int32_t>(a1)); }
void civ3::PopupChoices::alternate_mouse_move(uint32_t a0, uint32_t a1) { return civ3::game::method_noop_2(a0, a1); }
uint32_t civ3::PopupChoices::follow_number_link(uint32_t a0, int32_t a1) { return civ3::game::method_one_2(civ3::Word::from_bits(static_cast<uintptr_t>(a0)), civ3::Word::from_bits(static_cast<uintptr_t>(a1))); }
uint32_t civ3::PopupChoices::follow_name_link(uint32_t a0, const char* a1) { return civ3::game::method_one_2(civ3::Word::from_bits(static_cast<uintptr_t>(a0)), civ3::Word(a1)); }
uint32_t civ3::PopupChoices::release_key(uint32_t a0) { return civ3::game::method_zero_1(a0); }
uint32_t civ3::PopupChoices::press_key(uint32_t a0) { return civ3::ui::popup_choices_slot_90(static_cast<civ3::Form*>(this), a0); }
civ3::ScrollBar* civ3::PopupChoices::make_scroll_bar() { return reinterpret_cast<civ3::ScrollBar*>(static_cast<uintptr_t>(civ3::engine::engine_method_zero())); }
uint32_t civ3::PopupChoices::translate_control_value(uint32_t a0) { return civ3::game::method_first_argument(a0); }
uint32_t civ3::PopupChoices::draw_control_background(Window* a0) { return civ3::game::method_zero_1(a0); }
uint32_t civ3::PopupChoices::draw_control_row(Window* a0, int32_t a1, uint32_t a2, UiRect* a3) { return civ3::game::method_zero_4(a0, a1, a2, a3); }
uint32_t civ3::PopupChoices::left_button_up(int32_t a0, int32_t a1) { return civ3::ui::popup_choices_slot_74(static_cast<civ3::Form*>(this), a0, a1); }
uint32_t civ3::PopupChoices::left_button_down(int32_t a0, int32_t a1) { return civ3::ui::popup_choices_slot_78(static_cast<civ3::Form*>(this), a0, a1); }
uint32_t civ3::PopupChoices::left_double_click(int32_t a0, int32_t a1) { return civ3::ui::popup_choices_slot_98(static_cast<civ3::Form*>(this), a0, a1); }
uint32_t civ3::PopupChoices::scroll_tracked(int32_t a0, int32_t a1) { return civ3::ui::popup_choices_slot_e4(static_cast<civ3::Form*>(this), a0, a1); }
uint32_t civ3::PopupChoices::scroll_moved(int32_t a0, int32_t a1) { return civ3::ui::popup_choices_slot_e4(static_cast<civ3::Form*>(this), a0, a1); }
void civ3::PopupChoices::list_selection_notice(int32_t a0, uint32_t a1) { return civ3::game::method_noop_2(a0, a1); }
void civ3::PopupChoices::list_selection(int32_t a0) { return civ3::game::method_noop_1(a0); }
void civ3::PopupChoices::list_row_notice(int32_t a0, uint32_t a1) { return civ3::game::method_noop_2(a0, a1); }
void civ3::PopupChoices::list_row_chosen(int32_t a0) { return civ3::game::method_noop_1(a0); }
void civ3::PopupChoices::adjust_resize(int32_t* a0, int32_t* a1, uint32_t* a2) { return civ3::game::method_noop_3(a0, a1, a2); }
void civ3::PopupChoices::resized(uint32_t a0, uint32_t a1) { return civ3::game::method_noop_2(a0, a1); }
uint32_t civ3::PopupChoices::has_drawing_surface() { return static_cast<uint32_t>(reinterpret_cast<uintptr_t>(civ3::game::method_this(static_cast<void*>(static_cast<civ3::Form*>(this))))); }
void civ3::PopupChoices::draw_frame() { return civ3::engine::form_draw_frame(static_cast<civ3::Form*>(this)); }
void civ3::PopupChoices::draw_frame_surfaces(int32_t a0) { civ3::engine::form_draw_frame_parts(static_cast<civ3::Form*>(this), a0); }
void civ3::PopupChoices::present_frame_part(Surface* a0, int32_t a1) { return civ3::game::method_noop_2(a0, a1); }
void civ3::PopupChoices::paint_surface(UiRect* a0) { return civ3::engine::form_draw_to_screen(static_cast<civ3::Form*>(this), a0); }
void civ3::PopupChoices::paint_frame(UiRect* a0, int32_t a1) { return civ3::engine::window_draw_frame_to_screen(static_cast<civ3::Window*>(static_cast<civ3::Form*>(this)), a0, a1); }
uint32_t civ3::PopupChoices::close() { civ3::ui::window_close(static_cast<civ3::Window*>(static_cast<civ3::Form*>(this))); return 0; }
void civ3::PopupChoices::closing() { civ3::engine::biq_record_destruct(); }
uint32_t civ3::PopupChoices::end_modal() { civ3::ui::window_end_modal(static_cast<civ3::Window*>(static_cast<civ3::Form*>(this))); return 0; }
void civ3::PopupChoices::focus(Window* a0) { return civ3::ui::window_focus(static_cast<civ3::Window*>(static_cast<civ3::Form*>(this)), a0); }
uint32_t civ3::PopupChoices::key_down(uint32_t a0, int32_t a1) { return civ3::game::method_zero_2(a0, a1); }
uint32_t civ3::PopupChoices::open(uint32_t a0) { civ3::ui::window_open(static_cast<civ3::Window*>(static_cast<civ3::Form*>(this)), a0); return 0; }
void civ3::PopupChoices::opening() { civ3::engine::biq_record_destruct(); }
void civ3::PopupChoices::paint() { civ3::ui::popup_choices_slot_58(static_cast<civ3::Form*>(this)); }
uint32_t civ3::PopupChoices::present() { return civ3::game::form_slot_present(static_cast<civ3::Form*>(this)); }
uint32_t civ3::PopupChoices::refresh() { civ3::ui::window_refresh(static_cast<civ3::Form*>(this)); return 0; }
void civ3::PopupChoices::released() { civ3::engine::biq_record_destruct(); }
void civ3::PopupChoices::reset() { civ3::detail::vtable_dropped_trap("popup_choices_form_vtable", 0x170, "past the class's vtable"); }
uint32_t civ3::PopupChoices::resize(int32_t a0, int32_t a1, uint32_t a2, uint32_t a3) { return civ3::engine::window_resize(static_cast<civ3::Form*>(this), a0, a1, a2, a3); }
int32_t civ3::PopupChoices::run(uint32_t a0, uint32_t a1, uint32_t a2) { return static_cast<int32_t>(civ3::engine::window_run_modal(static_cast<civ3::Window*>(static_cast<civ3::Form*>(this)), a0, reinterpret_cast<uint32_t (*)()>(static_cast<uintptr_t>(a1)), reinterpret_cast<civ3::Window*>(static_cast<uintptr_t>(a2)))); }
int32_t civ3::PopupChoices::run_polled(uint32_t a0, uint32_t (*a1)(), Window* a2) { return static_cast<int32_t>(civ3::engine::window_run_modal(static_cast<civ3::Window*>(static_cast<civ3::Form*>(this)), a0, a1, a2)); }
void civ3::PopupChoices::set_focus(uint32_t a0) { civ3::ui::popup_choices_slot_f0(static_cast<civ3::Form*>(this), a0); }
void civ3::PopupChoices::draw_caption(const char* a0, Surface* a1) { return civ3::game::method_noop_2(civ3::Word(a0), civ3::Word(a1)); }
uint32_t civ3::PopupChoices::frame_extent() { civ3::detail::vtable_dropped_trap("popup_choices_form_vtable", 0x174, "past the class's vtable"); }
uint32_t civ3::PopupChoices::region_left_double_click(uint32_t a0, uint32_t a1, UiRect* a2) { return civ3::game::method_zero_3(a0, a1, a2); }
void civ3::PopupChoices::alternate_left_double_click(uint32_t a0, uint32_t a1) { return civ3::game::method_noop_2(a0, a1); }
uint32_t civ3::PopupChoices::region_right_double_click(uint32_t a0, uint32_t a1, UiRect* a2) { return civ3::game::method_zero_3(a0, a1, a2); }
void civ3::PopupChoices::right_double_click(uint32_t a0, uint32_t a1) { civ3::ui::popup_choices_slot_9c(static_cast<civ3::Form*>(this), static_cast<int32_t>(a0), static_cast<int32_t>(a1)); }
void civ3::PopupChoices::alternate_right_double_click(uint32_t a0, uint32_t a1) { return civ3::game::method_noop_2(a0, a1); }
uint32_t civ3::PopupChoices::region_left_up(uint32_t a0, uint32_t a1, UiRect* a2) { return civ3::game::method_zero_3(a0, a1, a2); }
void civ3::PopupChoices::alternate_left_up(uint32_t a0, uint32_t a1) { return civ3::game::method_noop_2(a0, a1); }
uint32_t civ3::PopupChoices::region_left_down(uint32_t a0, uint32_t a1, UiRect* a2) { return civ3::game::method_zero_3(a0, a1, a2); }
void civ3::PopupChoices::alternate_left_down(uint32_t a0, uint32_t a1) { return civ3::game::method_noop_2(a0, a1); }
uint32_t civ3::PopupChoices::region_left_released(uint32_t a0, uint32_t a1, UiRect* a2) { return civ3::game::method_zero_3(a0, a1, a2); }
uint32_t civ3::PopupChoices::left_released(int32_t a0, int32_t a1) { return civ3::ui::popup_choices_slot_7c(static_cast<civ3::Form*>(this), a0, a1); }
void civ3::PopupChoices::alternate_left_released(uint32_t a0, uint32_t a1) { return civ3::game::method_noop_2(a0, a1); }
uint32_t civ3::PopupChoices::region_right_up(uint32_t a0, uint32_t a1, UiRect* a2) { return civ3::game::method_zero_3(a0, a1, a2); }
void civ3::PopupChoices::right_up(uint32_t a0, uint32_t a1) { civ3::ui::popup_choices_slot_80(static_cast<civ3::Form*>(this), static_cast<int32_t>(a0), static_cast<int32_t>(a1)); }
void civ3::PopupChoices::alternate_right_up(uint32_t a0, uint32_t a1) { return civ3::game::method_noop_2(a0, a1); }
uint32_t civ3::PopupChoices::region_right_down(uint32_t a0, uint32_t a1, UiRect* a2) { return civ3::game::method_zero_3(a0, a1, a2); }
void civ3::PopupChoices::right_down(uint32_t a0, uint32_t a1) { civ3::ui::popup_choices_slot_84(static_cast<civ3::Form*>(this), static_cast<int32_t>(a0), static_cast<int32_t>(a1)); }
void civ3::PopupChoices::alternate_right_down(uint32_t a0, uint32_t a1) { return civ3::game::method_noop_2(a0, a1); }
uint32_t civ3::PopupChoices::region_right_released(uint32_t a0, uint32_t a1, UiRect* a2) { return civ3::game::method_zero_3(a0, a1, a2); }
void civ3::PopupChoices::right_released(uint32_t a0, uint32_t a1) { civ3::ui::popup_choices_slot_88(static_cast<civ3::Form*>(this), static_cast<int32_t>(a0), static_cast<int32_t>(a1)); }
void civ3::PopupChoices::alternate_right_released(uint32_t a0, uint32_t a1) { return civ3::game::method_noop_2(a0, a1); }
civ3::Window* civ3::PopupChoices::delegate_window() { return static_cast<civ3::Window*>(civ3::game::method_this_from_surface(static_cast<civ3::Surface*>(this))); }
void civ3::PopupChoices::delete_owned(uint32_t a0) { civ3::ui::popup_choices_surface_delete(static_cast<civ3::Surface*>(this), a0); }
int32_t civ3::PopupChoices::attach_to(Window* a0, int32_t a1, int32_t a2, uint32_t a3) { return static_cast<int32_t>(civ3::ui::popup_choices_part_attach(static_cast<civ3::ListBoxBase*>(this), a0, a1, a2, a3)); }
uint32_t civ3::PopupChoices::make(int32_t a0, int32_t a1, int32_t a2, uint32_t a3) { return civ3::game::surface_slot_init(static_cast<civ3::Surface*>(this), static_cast<uint32_t>(a0), static_cast<uint32_t>(a1), static_cast<uint32_t>(a2), a3); }
uint32_t civ3::PopupChoices::release() { return civ3::game::surface_slot_release(static_cast<civ3::Surface*>(this)); }
