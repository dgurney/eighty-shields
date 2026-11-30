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

// AerialView: aerial_view_vtable, 0x00665538, aerial_view_surface_vtable, 0x00665520
civ3::Vtable civ3::AerialView::class_vtable() const { return CIV3_VTABLE(aerial_view_vtable); }
civ3::Vtable civ3::AerialView::surface_class() const { return CIV3_VTABLE(aerial_view_surface_vtable); }
uint32_t civ3::AerialView::is_running_modal() { return civ3::game::form_poll_network(); }
uint32_t civ3::AerialView::invoke_button(int32_t a0) { command(a0); return 0; }
uint32_t civ3::AerialView::left_button_up(int32_t a0, int32_t a1) { left_up(a0, a1); return 0; }
uint32_t civ3::AerialView::left_button_down(int32_t a0, int32_t a1) { return civ3::ui::engine_noop_2(static_cast<const void*>(this), static_cast<uint32_t>(a0), static_cast<uint32_t>(a1)); }
uint32_t civ3::AerialView::left_released(int32_t a0, int32_t a1) { return civ3::ui::engine_noop_2(this, a0, a1); }

// CityForm: city_form_vtable, 0x006658b0, city_form_surface_vtable, 0x00665898
civ3::Vtable civ3::CityForm::class_vtable() const { return CIV3_VTABLE(city_form_vtable); }
civ3::Vtable civ3::CityForm::surface_class() const { return CIV3_VTABLE(city_form_surface_vtable); }
uint32_t civ3::CityForm::input_wheel(int32_t a0, int32_t a1, int32_t a2) { wheel(a0, a1, a2); return 0; }
uint32_t civ3::CityForm::invoke_button(int32_t a0) { button(a0); return 0; }
uint32_t civ3::CityForm::left_button_up(int32_t a0, int32_t a1) { left_up(a0, a1); return 0; }
uint32_t civ3::CityForm::scroll_tracked(int32_t a0, int32_t a1) { return civ3::ui::window_scroll_tracked(static_cast<civ3::Window*>(this), static_cast<uint32_t>(a0), static_cast<uint32_t>(a1)); }
uint32_t civ3::CityForm::scroll_moved(int32_t a0, int32_t a1) { units_scroll(a0, a1); return 0; }

// Governor: governor_vtable, 0x0066ce90, governor_surface_vtable, 0x0066ce78
civ3::Vtable civ3::Governor::class_vtable() const { return CIV3_VTABLE(governor_vtable); }
civ3::Vtable civ3::Governor::surface_class() const { return CIV3_VTABLE(governor_surface_vtable); }
uint32_t civ3::Governor::is_running_modal() { return civ3::game::form_poll_network(); }
void civ3::Governor::mouse_move(uint32_t a0, uint32_t a1) { on_move(static_cast<int32_t>(a0), static_cast<int32_t>(a1)); }
uint32_t civ3::Governor::left_button_up(int32_t a0, int32_t a1) { on_left(a0, a1); return 0; }
uint32_t civ3::Governor::key_down(uint32_t a0, int32_t a1) { return static_cast<uint32_t>(on_key(static_cast<int32_t>(a0), a1)); }

// CityList: city_list_vtable, 0x00665ef8, city_list_form_vtable, 0x00665d88, city_list_surface_vtable, 0x00665d70, city_list_part_vtable, 0x00665d64
civ3::Vtable civ3::CityList::list_box_class() const { return CIV3_VTABLE(city_list_vtable); }
civ3::Vtable civ3::CityList::class_vtable() const { return CIV3_VTABLE(city_list_form_vtable); }
civ3::Vtable civ3::CityList::surface_class() const { return CIV3_VTABLE(city_list_surface_vtable); }
civ3::Vtable civ3::CityList::part_class() const { return CIV3_VTABLE(city_list_part_vtable); }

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
uint32_t civ3::ImprovementsList::left_button_up(int32_t a0, int32_t a1) { return civ3::ui::improvements_list_slot_74(static_cast<civ3::Form*>(this), static_cast<uint32_t>(a0), static_cast<uint32_t>(a1)); }
void civ3::ImprovementsList::right_up(uint32_t a0, uint32_t a1) { civ3::ui::improvements_list_slot_80(static_cast<civ3::Form*>(this), a0, a1); }
void civ3::ImprovementsList::right_down(uint32_t a0, uint32_t a1) { civ3::ui::improvements_list_slot_84(static_cast<civ3::Form*>(this), a0, a1); }
