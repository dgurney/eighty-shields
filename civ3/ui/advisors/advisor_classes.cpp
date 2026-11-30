// The windows' classes: each class's identity, its original vtables, and the
// methods called through them, each the function its vtable's slot holds.
#include "civ3/engine/audio.h"
#include "civ3/engine/biq_record_destruct.h"
#include "civ3/engine/window.h"
#include "civ3/game/folded_methods.h"
#include "civ3/game/game_statics.h"
#include "civ3/guest/override.h"
#include "civ3/guest/vtable.h"
#include "civ3/ui/advisor_base.h"
#include "civ3/ui/advisor_demographics.h"
#include "civ3/ui/advisor_espionage.h"
#include "civ3/ui/advisor_spaceship.h"
#include "civ3/ui/advisor_tree.h"
#include "civ3/ui/advisor_wonders.h"
#include "civ3/ui/advisors_form.h"
#include "civ3/ui/choice_grid.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/interface_statics.h"
#include "civ3/ui/main_screen.h"

// Advisor: advisor_vtable, 0x0066bd60, advisor_part_vtable, 0x0066bd4c
civ3::Vtable civ3::Advisor::class_vtable() const { return CIV3_VTABLE(advisor_vtable); }
civ3::Vtable civ3::Advisor::surface_class() const { return CIV3_VTABLE(advisor_part_vtable); }
uint32_t civ3::Advisor::attach_window(Window*) { civ3::detail::vtable_purecall_trap("advisor_vtable", 0x170, "_purecall"); }
uint32_t civ3::Advisor::is_running_modal() { return static_cast<uint32_t>(poll_words()); }
void civ3::Advisor::menu_to_screen(int32_t*, int32_t*) { civ3::engine::biq_record_destruct(); }
void civ3::Advisor::mouse_move(uint32_t a0, uint32_t a1) { word_box_move(static_cast<int32_t>(a0), static_cast<int32_t>(a1)); }
uint32_t civ3::Advisor::left_button_up(int32_t a0, int32_t a1) { word_box_click(a0, a1); return 0; }
void civ3::Advisor::reset() { civ3::detail::vtable_purecall_trap("advisor_vtable", 0x170, "_purecall"); }
uint32_t civ3::Advisor::frame_extent() { return static_cast<uint32_t>(civ3::ui::slot_answers_no(static_cast<uint32_t>(reinterpret_cast<uintptr_t>(this)))); }
void civ3::Advisor::free_art() { civ3::engine::biq_record_destruct(); }
int32_t civ3::Advisor::kind() { civ3::detail::vtable_purecall_trap("advisor_vtable", 0x170, "_purecall"); }
uint8_t civ3::Advisor::may_close() { return static_cast<uint8_t>(civ3::ui::advisor_may_close(static_cast<uint32_t>(reinterpret_cast<uintptr_t>(this)))); }
void civ3::Advisor::load_art() { civ3::engine::biq_record_destruct(); }

// TechTree: tech_tree_vtable, 0x0066f420, tech_tree_part_vtable, 0x0066f408
civ3::Vtable civ3::ui::TechTree::class_vtable() const { return CIV3_VTABLE(tech_tree_vtable); }
civ3::Vtable civ3::ui::TechTree::surface_class() const { return CIV3_VTABLE(tech_tree_part_vtable); }
uint32_t civ3::ui::TechTree::attach_window(Window*) { return static_cast<uint32_t>(advisor_index()); }
uint32_t civ3::ui::TechTree::is_running_modal() { return static_cast<uint32_t>(static_cast<civ3::Advisor*>(this)->poll_jump()); }
void civ3::ui::TechTree::menu_to_screen(int32_t*, int32_t*) { return free_tree_art(); }
void civ3::ui::TechTree::advisor_screen_made() { return reset_tree(); }
uint32_t civ3::ui::TechTree::invoke_button(int32_t a0) { button(a0); return 0; }
void civ3::ui::TechTree::mouse_move(uint32_t a0, uint32_t a1) { move(static_cast<int32_t>(a0), static_cast<int32_t>(a1)); }
uint32_t civ3::ui::TechTree::left_button_up(int32_t a0, int32_t a1) { click(a0, a1); return 0; }
uint32_t civ3::ui::TechTree::key_down(uint32_t a0, int32_t a1) { return static_cast<uint32_t>(on_key(static_cast<int32_t>(a0), a1)); }
void civ3::ui::TechTree::reset() { advisor_index(); }
void civ3::ui::TechTree::right_up(uint32_t a0, uint32_t a1) { right_click(static_cast<int32_t>(a0), static_cast<int32_t>(a1)); }
void civ3::ui::TechTree::free_art() { return free_tree_art(); }
int32_t civ3::ui::TechTree::kind() { return advisor_index(); }
uint8_t civ3::ui::TechTree::may_close() { return static_cast<uint8_t>(can_close()); }
uint8_t civ3::ui::TechTree::show_self() { return static_cast<uint8_t>(show()); }
void civ3::ui::TechTree::load_art() { build(); }

// AdvisorsForm: advisors_vtable, 0x006688b8, advisors_part_vtable, 0x006688a0
civ3::Vtable civ3::AdvisorsForm::class_vtable() const { return CIV3_VTABLE(advisors_vtable); }
civ3::Vtable civ3::AdvisorsForm::surface_class() const { return CIV3_VTABLE(advisors_part_vtable); }
uint32_t civ3::AdvisorsForm::is_running_modal() { return static_cast<uint32_t>(poll_shown()); }
uint32_t civ3::AdvisorsForm::input_wheel(int32_t a0, int32_t a1, int32_t a2) { pass_on(static_cast<uint32_t>(a0), static_cast<uint32_t>(a1), static_cast<uint32_t>(a2)); return 0; }
uint32_t civ3::AdvisorsForm::invoke_button(int32_t a0) { button(a0); return 0; }
void civ3::AdvisorsForm::mouse_move(uint32_t a0, uint32_t a1) { move(static_cast<int32_t>(a0), static_cast<int32_t>(a1)); }
uint32_t civ3::AdvisorsForm::left_button_up(int32_t a0, int32_t a1) { left_up(a0, a1); return 0; }
uint32_t civ3::AdvisorsForm::close() { close_form(); return 0; }
uint32_t civ3::AdvisorsForm::key_down(uint32_t a0, int32_t a1) { return static_cast<uint32_t>(on_key(static_cast<int32_t>(a0), a1)); }
void civ3::AdvisorsForm::right_up(uint32_t a0, uint32_t a1) { right_click(static_cast<int32_t>(a0), static_cast<int32_t>(a1)); }

// Demographics: demographics_vtable, 0x0066bf10, demographics_part_vtable, 0x0066bef8
civ3::Vtable civ3::Demographics::class_vtable() const { return CIV3_VTABLE(demographics_vtable); }
civ3::Vtable civ3::Demographics::surface_class() const { return CIV3_VTABLE(demographics_part_vtable); }
uint32_t civ3::Demographics::is_running_modal() { return civ3::game::form_poll_network(); }
uint32_t civ3::Demographics::invoke_button(int32_t a0) { button(a0); return 0; }
uint32_t civ3::Demographics::left_button_up(int32_t a0, int32_t a1) { return civ3::ui::engine_noop_2(static_cast<const void*>(this), static_cast<uint32_t>(a0), static_cast<uint32_t>(a1)); }
uint32_t civ3::Demographics::key_down(uint32_t a0, int32_t a1) { return static_cast<uint32_t>(on_key(static_cast<int32_t>(a0), a1)); }

// EspionageState: espionage_screen_vtable, 0x0066c5e0, espionage_screen_part_vtable, 0x0066c5cc
civ3::Vtable civ3::ui::EspionageState::class_vtable() const { return CIV3_VTABLE(espionage_screen_vtable); }
civ3::Vtable civ3::ui::EspionageState::surface_class() const { return CIV3_VTABLE(espionage_screen_part_vtable); }
uint32_t civ3::ui::EspionageState::is_running_modal() { return civ3::game::form_poll_network(); }
uint32_t civ3::ui::EspionageState::input_wheel(int32_t a0, int32_t a1, int32_t a2) { on_wheel(a0, a1, a2); return 0; }
uint32_t civ3::ui::EspionageState::invoke_button(int32_t a0) { on_button(a0); return 0; }
void civ3::ui::EspionageState::mouse_move(uint32_t a0, uint32_t a1) { on_move(static_cast<int32_t>(a0), static_cast<int32_t>(a1)); }
uint32_t civ3::ui::EspionageState::left_button_up(int32_t a0, int32_t a1) { on_left(a0, a1); return 0; }
uint32_t civ3::ui::EspionageState::scroll_tracked(int32_t a0, int32_t a1) { scrolled(a0, a1); return 0; }
uint32_t civ3::ui::EspionageState::scroll_moved(int32_t a0, int32_t a1) { return civ3::ui::window_scroll_notice(static_cast<civ3::Window*>(this), static_cast<uint32_t>(a0), static_cast<uint32_t>(a1)); }
uint32_t civ3::ui::EspionageState::close() { close_screen(); return 0; }
uint32_t civ3::ui::EspionageState::key_down(uint32_t a0, int32_t a1) { return static_cast<uint32_t>(on_key(static_cast<int32_t>(a0), a1)); }
void civ3::ui::EspionageState::right_up(uint32_t a0, uint32_t a1) { on_right(static_cast<int32_t>(a0), static_cast<int32_t>(a1)); }

// Spaceship: spaceship_screen_vtable, 0x0066ee48, spaceship_screen_part_vtable, 0x0066ee34
civ3::Vtable civ3::ui::Spaceship::class_vtable() const { return CIV3_VTABLE(spaceship_screen_vtable); }
civ3::Vtable civ3::ui::Spaceship::surface_class() const { return CIV3_VTABLE(spaceship_screen_part_vtable); }
uint32_t civ3::ui::Spaceship::is_running_modal() { return civ3::game::form_poll_network(); }
uint32_t civ3::ui::Spaceship::invoke_button(int32_t a0) { button(a0); return 0; }
void civ3::ui::Spaceship::mouse_move(uint32_t a0, uint32_t a1) { move(static_cast<int32_t>(a0), static_cast<int32_t>(a1)); }
uint32_t civ3::ui::Spaceship::follow_number_link(uint32_t a0, int32_t a1) { return static_cast<uint32_t>(show_entry(a0, static_cast<uint32_t>(a1))); }
uint32_t civ3::ui::Spaceship::follow_name_link(uint32_t a0, const char* a1) { return static_cast<uint32_t>(open_page(a0, a1)); }
uint32_t civ3::ui::Spaceship::left_button_down(int32_t a0, int32_t a1) { click(a0, a1); return 0; }
uint32_t civ3::ui::Spaceship::key_down(uint32_t a0, int32_t a1) { return static_cast<uint32_t>(on_key(a0, a1)); }
void civ3::ui::Spaceship::right_down(uint32_t a0, uint32_t a1) { right_click(static_cast<int32_t>(a0), static_cast<int32_t>(a1)); }

// WondersScreen: wonders_screen_vtable, 0x0066ff98, wonders_screen_part_vtable, 0x0066ff80
civ3::Vtable civ3::ui::WondersScreen::class_vtable() const { return CIV3_VTABLE(wonders_screen_vtable); }
civ3::Vtable civ3::ui::WondersScreen::surface_class() const { return CIV3_VTABLE(wonders_screen_part_vtable); }
uint32_t civ3::ui::WondersScreen::is_running_modal() { return civ3::game::form_poll_network(); }
uint32_t civ3::ui::WondersScreen::input_wheel(int32_t a0, int32_t a1, int32_t a2) { wheel(a0, static_cast<uint32_t>(a1), static_cast<uint32_t>(a2)); return 0; }
uint32_t civ3::ui::WondersScreen::invoke_button(int32_t a0) { button(a0); return 0; }
uint32_t civ3::ui::WondersScreen::left_button_up(int32_t a0, int32_t a1) { click(a0, a1); return 0; }
uint32_t civ3::ui::WondersScreen::scroll_tracked(int32_t a0, int32_t a1) { scrolled(static_cast<uint32_t>(a0), a1); return 0; }
uint32_t civ3::ui::WondersScreen::scroll_moved(int32_t a0, int32_t a1) { scrolled(a0, a1); return 0; }
