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
void civ3::Advisor::delete_instance(uint32_t a0) { return civ3::detail::call_slot<&civ3::ui::advisor_delete, void>(this, a0); }
uint32_t civ3::Advisor::is_running_modal() { return civ3::detail::call_slot<&civ3::ui::advisor_poll, uint32_t>(this); }
void civ3::Advisor::menu_to_screen(int32_t* a0, int32_t* a1) { return civ3::detail::call_slot_no_this<&civ3::engine::biq_record_destruct, void>(a0, a1); }
void civ3::Advisor::advisor_screen_made() { return civ3::detail::call_slot<&civ3::ui::advisor_reset, void>(this); }
void civ3::Advisor::mouse_move(uint32_t a0, uint32_t a1) { return civ3::detail::call_slot<&civ3::ui::advisor_mouse_move, void>(this, a0, a1); }
uint32_t civ3::Advisor::left_button_up(int32_t a0, int32_t a1) { return civ3::detail::call_slot<&civ3::ui::advisor_click, uint32_t>(this, a0, a1); }
void civ3::Advisor::paint() { return civ3::detail::call_slot<&civ3::ui::advisor_draw, void>(this); }
void civ3::Advisor::reset() { civ3::detail::vtable_purecall_trap("advisor_vtable", 0x170, "_purecall"); }
uint32_t civ3::Advisor::frame_extent() { return civ3::detail::call_slot<&civ3::ui::slot_answers_no, uint32_t>(this); }
void civ3::Advisor::delete_owned(uint32_t a0) { return civ3::detail::call_slot<&civ3::ui::advisor_surface_delete, void>(static_cast<civ3::Surface*>(this), a0); }
void civ3::Advisor::free_art() { return civ3::detail::call_slot_no_this<&civ3::engine::biq_record_destruct, void>(); }
int32_t civ3::Advisor::kind() { civ3::detail::vtable_purecall_trap("advisor_vtable", 0x170, "_purecall"); }
uint8_t civ3::Advisor::may_close() { return civ3::detail::call_slot<&civ3::ui::advisor_may_close, uint8_t>(this); }
uint8_t civ3::Advisor::show_self() { return civ3::detail::call_slot<&civ3::ui::advisor_shows_itself, uint8_t>(this); }
void civ3::Advisor::load_art() { return civ3::detail::call_slot_no_this<&civ3::engine::biq_record_destruct, void>(); }

// TechTree: tech_tree_vtable, 0x0066f420, tech_tree_part_vtable, 0x0066f408
civ3::Vtable civ3::ui::TechTree::class_vtable() const { return CIV3_VTABLE(tech_tree_vtable); }
civ3::Vtable civ3::ui::TechTree::surface_class() const { return CIV3_VTABLE(tech_tree_part_vtable); }
uint32_t civ3::ui::TechTree::attach_window(Window* a0) { return civ3::detail::call_slot<&civ3::ui::tech_tree_advisor, uint32_t>(this, a0); }
void civ3::ui::TechTree::delete_instance(uint32_t a0) { return civ3::detail::call_slot<&civ3::ui::tech_tree_delete, void>(this, a0); }
uint32_t civ3::ui::TechTree::is_running_modal() { return civ3::detail::call_slot<&civ3::ui::advisor_poll_jump, uint32_t>(this); }
void civ3::ui::TechTree::menu_to_screen(int32_t* a0, int32_t* a1) { return civ3::detail::call_slot<&civ3::ui::tech_tree_free, void>(this, a0, a1); }
void civ3::ui::TechTree::advisor_screen_made() { return civ3::detail::call_slot<&civ3::ui::tech_tree_reset, void>(this); }
uint32_t civ3::ui::TechTree::invoke_button(int32_t a0) { return civ3::detail::call_slot<&civ3::ui::tech_tree_button, uint32_t>(this, a0); }
void civ3::ui::TechTree::mouse_move(uint32_t a0, uint32_t a1) { return civ3::detail::call_slot<&civ3::ui::tech_tree_move, void>(this, a0, a1); }
uint32_t civ3::ui::TechTree::left_button_up(int32_t a0, int32_t a1) { return civ3::detail::call_slot<&civ3::ui::tech_tree_click, uint32_t>(this, a0, a1); }
uint32_t civ3::ui::TechTree::key_down(uint32_t a0, int32_t a1) { return civ3::detail::call_slot<&civ3::ui::tech_tree_key, uint32_t>(this, a0, a1); }
void civ3::ui::TechTree::paint() { return civ3::detail::call_slot<&civ3::ui::tech_tree_paint, void>(this); }
void civ3::ui::TechTree::reset() { return civ3::detail::call_slot<&civ3::ui::tech_tree_advisor, void>(this); }
void civ3::ui::TechTree::right_up(uint32_t a0, uint32_t a1) { return civ3::detail::call_slot<&civ3::ui::tech_tree_right_click, void>(this, a0, a1); }
void civ3::ui::TechTree::delete_owned(uint32_t a0) { return civ3::detail::call_slot<&civ3::ui::tech_tree_delete_from_surface, void>(static_cast<civ3::Surface*>(this), a0); }
void civ3::ui::TechTree::free_art() { return civ3::detail::call_slot<&civ3::ui::tech_tree_free, void>(this); }
int32_t civ3::ui::TechTree::kind() { return civ3::detail::call_slot<&civ3::ui::tech_tree_advisor, int32_t>(this); }
uint8_t civ3::ui::TechTree::may_close() { return civ3::detail::call_slot<&civ3::ui::tech_tree_can_close, uint8_t>(this); }
uint8_t civ3::ui::TechTree::show_self() { return civ3::detail::call_slot<&civ3::ui::tech_tree_show, uint8_t>(this); }
void civ3::ui::TechTree::load_art() { return civ3::detail::call_slot<&civ3::ui::tech_tree_build, void>(this); }

// AdvisorsForm: advisors_vtable, 0x006688b8, advisors_part_vtable, 0x006688a0
civ3::Vtable civ3::AdvisorsForm::class_vtable() const { return CIV3_VTABLE(advisors_vtable); }
civ3::Vtable civ3::AdvisorsForm::surface_class() const { return CIV3_VTABLE(advisors_part_vtable); }
void civ3::AdvisorsForm::delete_instance(uint32_t a0) { return civ3::detail::call_slot<&civ3::ui::advisors_delete, void>(this, a0); }
uint32_t civ3::AdvisorsForm::is_running_modal() { return civ3::detail::call_slot<&civ3::ui::advisors_poll, uint32_t>(this); }
uint32_t civ3::AdvisorsForm::input_wheel(int32_t a0, int32_t a1, int32_t a2) { return civ3::detail::call_slot<&civ3::ui::advisors_pass_on, uint32_t>(this, a0, a1, a2); }
uint32_t civ3::AdvisorsForm::invoke_button(int32_t a0) { return civ3::detail::call_slot<&civ3::ui::advisors_button, uint32_t>(this, a0); }
void civ3::AdvisorsForm::mouse_move(uint32_t a0, uint32_t a1) { return civ3::detail::call_slot<&civ3::ui::advisors_mouse_move, void>(this, a0, a1); }
uint32_t civ3::AdvisorsForm::left_button_up(int32_t a0, int32_t a1) { return civ3::detail::call_slot<&civ3::ui::advisors_left_up, uint32_t>(this, a0, a1); }
uint32_t civ3::AdvisorsForm::close() { return civ3::detail::call_slot<&civ3::ui::advisors_close, uint32_t>(this); }
uint32_t civ3::AdvisorsForm::key_down(uint32_t a0, int32_t a1) { return civ3::detail::call_slot<&civ3::ui::advisors_key, uint32_t>(this, a0, a1); }
void civ3::AdvisorsForm::paint() { return civ3::detail::call_slot<&civ3::ui::advisors_draw, void>(this); }
void civ3::AdvisorsForm::right_up(uint32_t a0, uint32_t a1) { return civ3::detail::call_slot<&civ3::ui::advisors_right_up, void>(this, a0, a1); }
void civ3::AdvisorsForm::delete_owned(uint32_t a0) { return civ3::detail::call_slot<&civ3::ui::advisors_surface_delete, void>(static_cast<civ3::Surface*>(this), a0); }

// Demographics: demographics_vtable, 0x0066bf10, demographics_part_vtable, 0x0066bef8
civ3::Vtable civ3::Demographics::class_vtable() const { return CIV3_VTABLE(demographics_vtable); }
civ3::Vtable civ3::Demographics::surface_class() const { return CIV3_VTABLE(demographics_part_vtable); }
void civ3::Demographics::delete_instance(uint32_t a0) { return civ3::detail::call_slot<&civ3::ui::demographics_delete, void>(this, a0); }
uint32_t civ3::Demographics::is_running_modal() { return civ3::detail::call_slot_no_this<&civ3::game::form_poll_network, uint32_t>(); }
uint32_t civ3::Demographics::invoke_button(int32_t a0) { return civ3::detail::call_slot<&civ3::ui::demographics_button, uint32_t>(this, a0); }
uint32_t civ3::Demographics::left_button_up(int32_t a0, int32_t a1) { return civ3::detail::call_slot<&civ3::ui::engine_noop_2, uint32_t>(this, a0, a1); }
uint32_t civ3::Demographics::key_down(uint32_t a0, int32_t a1) { return civ3::detail::call_slot<&civ3::ui::demographics_key, uint32_t>(this, a0, a1); }
void civ3::Demographics::paint() { return civ3::detail::call_slot<&civ3::ui::demographics_draw, void>(this); }
void civ3::Demographics::delete_owned(uint32_t a0) { return civ3::detail::call_slot<&civ3::ui::demographics_surface_delete, void>(static_cast<civ3::Surface*>(this), a0); }

// EspionageState: espionage_screen_vtable, 0x0066c5e0, espionage_screen_part_vtable, 0x0066c5cc
civ3::Vtable civ3::ui::EspionageState::class_vtable() const { return CIV3_VTABLE(espionage_screen_vtable); }
civ3::Vtable civ3::ui::EspionageState::surface_class() const { return CIV3_VTABLE(espionage_screen_part_vtable); }
void civ3::ui::EspionageState::delete_instance(uint32_t a0) { return civ3::detail::call_slot<&civ3::ui::espionage_screen_delete, void>(this, a0); }
uint32_t civ3::ui::EspionageState::is_running_modal() { return civ3::detail::call_slot_no_this<&civ3::game::form_poll_network, uint32_t>(); }
uint32_t civ3::ui::EspionageState::input_wheel(int32_t a0, int32_t a1, int32_t a2) { return civ3::detail::call_slot<&civ3::ui::espionage_screen_on_wheel, uint32_t>(this, a0, a1, a2); }
uint32_t civ3::ui::EspionageState::invoke_button(int32_t a0) { return civ3::detail::call_slot<&civ3::ui::espionage_screen_on_button, uint32_t>(this, a0); }
void civ3::ui::EspionageState::mouse_move(uint32_t a0, uint32_t a1) { return civ3::detail::call_slot<&civ3::ui::espionage_screen_on_move, void>(this, a0, a1); }
uint32_t civ3::ui::EspionageState::left_button_up(int32_t a0, int32_t a1) { return civ3::detail::call_slot<&civ3::ui::espionage_screen_on_left, uint32_t>(this, a0, a1); }
uint32_t civ3::ui::EspionageState::scroll_tracked(int32_t a0, int32_t a1) { return civ3::detail::call_slot<&civ3::ui::espionage_screen_scrolled, uint32_t>(this, a0, a1); }
uint32_t civ3::ui::EspionageState::scroll_moved(int32_t a0, int32_t a1) { return civ3::detail::call_slot<&civ3::ui::window_scroll_notice, uint32_t>(this, a0, a1); }
uint32_t civ3::ui::EspionageState::close() { return civ3::detail::call_slot<&civ3::ui::espionage_screen_close, uint32_t>(this); }
uint32_t civ3::ui::EspionageState::key_down(uint32_t a0, int32_t a1) { return civ3::detail::call_slot<&civ3::ui::espionage_screen_on_key, uint32_t>(this, a0, a1); }
void civ3::ui::EspionageState::paint() { return civ3::detail::call_slot<&civ3::ui::espionage_screen_draw, void>(this); }
void civ3::ui::EspionageState::right_up(uint32_t a0, uint32_t a1) { return civ3::detail::call_slot<&civ3::ui::espionage_screen_on_right, void>(this, a0, a1); }
void civ3::ui::EspionageState::delete_owned(uint32_t a0) { return civ3::detail::call_slot<&civ3::ui::espionage_screen_base_delete, void>(static_cast<civ3::Surface*>(this), a0); }

// Spaceship: spaceship_screen_vtable, 0x0066ee48, spaceship_screen_part_vtable, 0x0066ee34
civ3::Vtable civ3::ui::Spaceship::class_vtable() const { return CIV3_VTABLE(spaceship_screen_vtable); }
civ3::Vtable civ3::ui::Spaceship::surface_class() const { return CIV3_VTABLE(spaceship_screen_part_vtable); }
void civ3::ui::Spaceship::delete_instance(uint32_t a0) { return civ3::detail::call_slot<&civ3::ui::spaceship_screen_delete, void>(this, a0); }
uint32_t civ3::ui::Spaceship::is_running_modal() { return civ3::detail::call_slot_no_this<&civ3::game::form_poll_network, uint32_t>(); }
uint32_t civ3::ui::Spaceship::invoke_button(int32_t a0) { return civ3::detail::call_slot<&civ3::ui::spaceship_screen_button, uint32_t>(this, a0); }
void civ3::ui::Spaceship::mouse_move(uint32_t a0, uint32_t a1) { return civ3::detail::call_slot<&civ3::ui::spaceship_screen_mouse_move, void>(this, a0, a1); }
uint32_t civ3::ui::Spaceship::follow_number_link(uint32_t a0, int32_t a1) { return civ3::detail::call_slot<&civ3::ui::spaceship_screen_show_entry, uint32_t>(this, a0, a1); }
uint32_t civ3::ui::Spaceship::follow_name_link(uint32_t a0, const char* a1) { return civ3::detail::call_slot<&civ3::ui::spaceship_screen_open_page, uint32_t>(this, a0, a1); }
uint32_t civ3::ui::Spaceship::left_button_down(int32_t a0, int32_t a1) { return civ3::detail::call_slot<&civ3::ui::spaceship_screen_click, uint32_t>(this, a0, a1); }
uint32_t civ3::ui::Spaceship::key_down(uint32_t a0, int32_t a1) { return civ3::detail::call_slot<&civ3::ui::spaceship_screen_key, uint32_t>(this, a0, a1); }
void civ3::ui::Spaceship::paint() { return civ3::detail::call_slot<&civ3::ui::spaceship_screen_draw, void>(this); }
void civ3::ui::Spaceship::right_down(uint32_t a0, uint32_t a1) { return civ3::detail::call_slot<&civ3::ui::spaceship_screen_right_click, void>(this, a0, a1); }
void civ3::ui::Spaceship::delete_owned(uint32_t a0) { return civ3::detail::call_slot<&civ3::ui::spaceship_screen_part_delete, void>(static_cast<civ3::Surface*>(this), a0); }

// WondersScreen: wonders_screen_vtable, 0x0066ff98, wonders_screen_part_vtable, 0x0066ff80
civ3::Vtable civ3::ui::WondersScreen::class_vtable() const { return CIV3_VTABLE(wonders_screen_vtable); }
civ3::Vtable civ3::ui::WondersScreen::surface_class() const { return CIV3_VTABLE(wonders_screen_part_vtable); }
void civ3::ui::WondersScreen::delete_instance(uint32_t a0) { return civ3::detail::call_slot<&civ3::ui::wonders_screen_delete, void>(this, a0); }
uint32_t civ3::ui::WondersScreen::is_running_modal() { return civ3::detail::call_slot_no_this<&civ3::game::form_poll_network, uint32_t>(); }
uint32_t civ3::ui::WondersScreen::input_wheel(int32_t a0, int32_t a1, int32_t a2) { return civ3::detail::call_slot<&civ3::ui::wonders_screen_wheel, uint32_t>(this, a0, a1, a2); }
uint32_t civ3::ui::WondersScreen::invoke_button(int32_t a0) { return civ3::detail::call_slot<&civ3::ui::wonders_screen_button, uint32_t>(this, a0); }
void civ3::ui::WondersScreen::mouse_move(uint32_t a0, uint32_t a1) { return civ3::detail::call_slot<&civ3::ui::wonders_screen_mouse_move, void>(this, a0, a1); }
uint32_t civ3::ui::WondersScreen::left_button_up(int32_t a0, int32_t a1) { return civ3::detail::call_slot<&civ3::ui::wonders_screen_click, uint32_t>(this, a0, a1); }
uint32_t civ3::ui::WondersScreen::scroll_tracked(int32_t a0, int32_t a1) { return civ3::detail::call_slot<&civ3::ui::wonders_screen_scrolled, uint32_t>(this, a0, a1); }
uint32_t civ3::ui::WondersScreen::scroll_moved(int32_t a0, int32_t a1) { return civ3::detail::call_slot<&civ3::ui::wonders_screen_scrolled, uint32_t>(this, a0, a1); }
uint32_t civ3::ui::WondersScreen::key_down(uint32_t a0, int32_t a1) { return civ3::detail::call_slot<&civ3::ui::wonders_screen_key, uint32_t>(this, a0, a1); }
void civ3::ui::WondersScreen::paint() { return civ3::detail::call_slot<&civ3::ui::wonders_screen_draw, void>(this); }
void civ3::ui::WondersScreen::delete_owned(uint32_t a0) { return civ3::detail::call_slot<&civ3::ui::wonders_screen_part_delete, void>(static_cast<civ3::Surface*>(this), a0); }
