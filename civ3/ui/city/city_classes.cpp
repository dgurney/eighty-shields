// The windows' classes: each class's identity, its original vtables, and the
// methods called through them, each the function its vtable's slot holds.
#include "civ3/engine/audio.h"
#include "civ3/engine/biq_record_destruct.h"
#include "civ3/engine/window.h"
#include "civ3/game/folded_methods.h"
#include "civ3/guest/override.h"
#include "civ3/guest/vtable.h"
#include "civ3/ui/advisor_foreign.h"
#include "civ3/ui/aerial_view.h"
#include "civ3/ui/choice_grid.h"
#include "civ3/ui/city_form.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/governor.h"
#include "civ3/ui/list_box.h"

// CityProductionButton: city_production_button_vtable, 0x00665f20, city_production_button_part_vtable, 0x00665f08
civ3::Vtable civ3::CityProductionButton::class_vtable() const { return CIV3_VTABLE(city_production_button_vtable); }
civ3::Vtable civ3::CityProductionButton::surface_class() const { return CIV3_VTABLE(city_production_button_part_vtable); }
void civ3::CityProductionButton::delete_instance(uint32_t a0) { return civ3::detail::call_slot<&civ3::ui::city_production_button_delete, void>(this, a0); }
void civ3::CityProductionButton::paint() { return civ3::detail::call_slot<&civ3::ui::city_production_button_draw, void>(this); }
void civ3::CityProductionButton::right_up(uint32_t a0, uint32_t a1) { return civ3::detail::call_slot<&civ3::ui::city_production_button_right_click, void>(this, a0, a1); }
void civ3::CityProductionButton::delete_owned(uint32_t a0) { return civ3::detail::call_slot<&civ3::ui::city_production_button_part_delete, void>(static_cast<civ3::Surface*>(this), a0); }

// AerialView: aerial_view_vtable, 0x00665538, aerial_view_surface_vtable, 0x00665520
civ3::Vtable civ3::AerialView::class_vtable() const { return CIV3_VTABLE(aerial_view_vtable); }
civ3::Vtable civ3::AerialView::surface_class() const { return CIV3_VTABLE(aerial_view_surface_vtable); }
void civ3::AerialView::delete_instance(uint32_t a0) { return civ3::detail::call_slot<&civ3::ui::aerial_view_delete, void>(this, a0); }
uint32_t civ3::AerialView::is_running_modal() { return civ3::detail::call_slot_no_this<&civ3::game::form_poll_network, uint32_t>(); }
uint32_t civ3::AerialView::invoke_button(int32_t a0) { return civ3::detail::call_slot<&civ3::ui::aerial_view_command, uint32_t>(this, a0); }
void civ3::AerialView::mouse_move(uint32_t a0, uint32_t a1) { return civ3::detail::call_slot<&civ3::ui::aerial_view_mouse_move, void>(this, a0, a1); }
uint32_t civ3::AerialView::left_button_up(int32_t a0, int32_t a1) { return civ3::detail::call_slot<&civ3::ui::aerial_view_left_up, uint32_t>(this, a0, a1); }
uint32_t civ3::AerialView::left_button_down(int32_t a0, int32_t a1) { return civ3::detail::call_slot<&civ3::ui::engine_noop_2, uint32_t>(this, a0, a1); }
uint32_t civ3::AerialView::key_down(uint32_t a0, int32_t a1) { return civ3::detail::call_slot<&civ3::ui::aerial_view_key, uint32_t>(this, a0, a1); }
void civ3::AerialView::paint() { return civ3::detail::call_slot<&civ3::ui::aerial_view_paint, void>(this); }
uint32_t civ3::AerialView::left_released(int32_t a0, int32_t a1) { return civ3::detail::call_slot<&civ3::ui::engine_noop_2, uint32_t>(this, a0, a1); }
void civ3::AerialView::right_up(uint32_t a0, uint32_t a1) { return civ3::detail::call_slot<&civ3::ui::aerial_view_right_up, void>(this, a0, a1); }
void civ3::AerialView::delete_owned(uint32_t a0) { return civ3::detail::call_slot<&civ3::ui::aerial_view_delete_from_surface, void>(static_cast<civ3::Surface*>(this), a0); }

// CityForm: city_form_vtable, 0x006658b0, city_form_surface_vtable, 0x00665898
civ3::Vtable civ3::CityForm::class_vtable() const { return CIV3_VTABLE(city_form_vtable); }
civ3::Vtable civ3::CityForm::surface_class() const { return CIV3_VTABLE(city_form_surface_vtable); }
void civ3::CityForm::delete_instance(uint32_t a0) { return civ3::detail::call_slot<&civ3::ui::city_form_delete, void>(this, a0); }
uint32_t civ3::CityForm::is_running_modal() { return civ3::detail::call_slot<&civ3::ui::city_form_poll, uint32_t>(this); }
uint32_t civ3::CityForm::input_wheel(int32_t a0, int32_t a1, int32_t a2) { return civ3::detail::call_slot<&civ3::ui::city_form_wheel, uint32_t>(this, a0, a1, a2); }
void civ3::CityForm::input_key(uint32_t a0, uint32_t a1) { return civ3::detail::call_slot<&civ3::ui::city_form_key_up_down, void>(this, a0, a1); }
uint32_t civ3::CityForm::invoke_button(int32_t a0) { return civ3::detail::call_slot<&civ3::ui::city_form_button, uint32_t>(this, a0); }
void civ3::CityForm::mouse_move(uint32_t a0, uint32_t a1) { return civ3::detail::call_slot<&civ3::ui::city_form_mouse_move, void>(this, a0, a1); }
uint32_t civ3::CityForm::left_button_up(int32_t a0, int32_t a1) { return civ3::detail::call_slot<&civ3::ui::city_form_left_up, uint32_t>(this, a0, a1); }
uint32_t civ3::CityForm::scroll_tracked(int32_t a0, int32_t a1) { return civ3::detail::call_slot<&civ3::ui::window_scroll_tracked, uint32_t>(this, a0, a1); }
uint32_t civ3::CityForm::scroll_moved(int32_t a0, int32_t a1) { return civ3::detail::call_slot<&civ3::ui::city_form_units_scroll, uint32_t>(this, a0, a1); }
uint32_t civ3::CityForm::key_down(uint32_t a0, int32_t a1) { return civ3::detail::call_slot<&civ3::ui::city_form_key_down, uint32_t>(this, a0, a1); }
void civ3::CityForm::paint() { return civ3::detail::call_slot<&civ3::ui::city_form_draw, void>(this); }
void civ3::CityForm::right_up(uint32_t a0, uint32_t a1) { return civ3::detail::call_slot<&civ3::ui::city_form_right_click, void>(this, a0, a1); }
void civ3::CityForm::delete_owned(uint32_t a0) { return civ3::detail::call_slot<&civ3::ui::city_form_surface_delete, void>(static_cast<civ3::Surface*>(this), a0); }

// Governor: governor_vtable, 0x0066ce90, governor_surface_vtable, 0x0066ce78
civ3::Vtable civ3::Governor::class_vtable() const { return CIV3_VTABLE(governor_vtable); }
civ3::Vtable civ3::Governor::surface_class() const { return CIV3_VTABLE(governor_surface_vtable); }
void civ3::Governor::delete_instance(uint32_t a0) { return civ3::detail::call_slot<&civ3::ui::governor_delete, void>(this, a0); }
uint32_t civ3::Governor::is_running_modal() { return civ3::detail::call_slot_no_this<&civ3::game::form_poll_network, uint32_t>(); }
void civ3::Governor::mouse_move(uint32_t a0, uint32_t a1) { return civ3::detail::call_slot<&civ3::ui::governor_on_move, void>(this, a0, a1); }
uint32_t civ3::Governor::left_button_up(int32_t a0, int32_t a1) { return civ3::detail::call_slot<&civ3::ui::governor_on_left, uint32_t>(this, a0, a1); }
uint32_t civ3::Governor::key_down(uint32_t a0, int32_t a1) { return civ3::detail::call_slot<&civ3::ui::governor_on_key, uint32_t>(this, a0, a1); }
void civ3::Governor::paint() { return civ3::detail::call_slot<&civ3::ui::governor_draw, void>(this); }
void civ3::Governor::delete_owned(uint32_t a0) { return civ3::detail::call_slot<&civ3::ui::governor_base_delete, void>(static_cast<civ3::Surface*>(this), a0); }

// CityList: city_list_vtable, 0x00665ef8, city_list_form_vtable, 0x00665d88, city_list_surface_vtable, 0x00665d70, city_list_part_vtable, 0x00665d64
civ3::Vtable civ3::CityList::list_box_class() const { return CIV3_VTABLE(city_list_vtable); }
civ3::Vtable civ3::CityList::class_vtable() const { return CIV3_VTABLE(city_list_form_vtable); }
civ3::Vtable civ3::CityList::surface_class() const { return CIV3_VTABLE(city_list_surface_vtable); }
civ3::Vtable civ3::CityList::part_class() const { return CIV3_VTABLE(city_list_part_vtable); }
void civ3::CityList::delete_instance(uint32_t a0) { return civ3::detail::call_slot<&civ3::ui::city_list_delete, void>(static_cast<civ3::Form*>(this), a0); }
void civ3::CityList::right_down(uint32_t a0, uint32_t a1) { return civ3::detail::call_slot<&civ3::ui::city_list_right_press, void>(static_cast<civ3::Form*>(this), a0, a1); }
void civ3::CityList::delete_owned(uint32_t a0) { return civ3::detail::call_slot<&civ3::ui::city_list_surface_delete, void>(static_cast<civ3::Surface*>(this), a0); }

// ProductionList: production_list_vtable, 0x00665d60, production_list_form_vtable, 0x00665bf0, production_list_surface_vtable, 0x00665bd8, production_list_part_vtable, 0x00665bcc
civ3::Vtable civ3::ProductionList::list_box_class() const { return CIV3_VTABLE(production_list_vtable); }
civ3::Vtable civ3::ProductionList::class_vtable() const { return CIV3_VTABLE(production_list_form_vtable); }
civ3::Vtable civ3::ProductionList::surface_class() const { return CIV3_VTABLE(production_list_surface_vtable); }
civ3::Vtable civ3::ProductionList::part_class() const { return CIV3_VTABLE(production_list_part_vtable); }

// ImprovementsList: improvements_list_vtable, 0x00665bb0, improvements_list_form_vtable, 0x00665a40, improvements_list_surface_vtable, 0x00665a2c, improvements_list_part_vtable, 0x00665a20
civ3::Vtable civ3::ImprovementsList::list_box_class() const { return CIV3_VTABLE(improvements_list_vtable); }
civ3::Vtable civ3::ImprovementsList::class_vtable() const { return CIV3_VTABLE(improvements_list_form_vtable); }
civ3::Vtable civ3::ImprovementsList::surface_class() const { return CIV3_VTABLE(improvements_list_surface_vtable); }
civ3::Vtable civ3::ImprovementsList::part_class() const { return CIV3_VTABLE(improvements_list_part_vtable); }
uint32_t civ3::ImprovementsList::left_button_up(int32_t a0, int32_t a1) { return civ3::detail::call_slot<&civ3::ui::improvements_list_slot_74, uint32_t>(static_cast<civ3::Form*>(this), a0, a1); }
void civ3::ImprovementsList::right_up(uint32_t a0, uint32_t a1) { return civ3::detail::call_slot<&civ3::ui::improvements_list_slot_80, void>(static_cast<civ3::Form*>(this), a0, a1); }
void civ3::ImprovementsList::right_down(uint32_t a0, uint32_t a1) { return civ3::detail::call_slot<&civ3::ui::improvements_list_slot_84, void>(static_cast<civ3::Form*>(this), a0, a1); }
