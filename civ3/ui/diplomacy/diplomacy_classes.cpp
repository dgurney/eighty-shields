// The windows' classes: each class's identity, its original vtables, and the
// methods called through them, each the function its vtable's slot holds.
#include "civ3/engine/audio.h"
#include "civ3/engine/biq_record_destruct.h"
#include "civ3/engine/window.h"
#include "civ3/game/folded_methods.h"
#include "civ3/guest/override.h"
#include "civ3/guest/vtable.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/diplomacy_click.h"
#include "civ3/ui/diplomacy_draw.h"
#include "civ3/ui/diplomacy_window.h"
#include "civ3/ui/leader_art.h"

// DiplomacyForm: diplomacy_form_vtable, 0x0066c0d8, diplomacy_form_surface_vtable, 0x0066c0c4
civ3::Vtable civ3::DiplomacyForm::class_vtable() const { return CIV3_VTABLE(diplomacy_form_vtable); }
civ3::Vtable civ3::DiplomacyForm::surface_class() const { return CIV3_VTABLE(diplomacy_form_surface_vtable); }
uint32_t civ3::DiplomacyForm::attach_window(Window* a0) { return civ3::detail::call_slot<&civ3::ui::diplomacy_form_leave, uint32_t>(this, a0); }
void civ3::DiplomacyForm::delete_instance(uint32_t a0) { return civ3::detail::call_slot<&civ3::ui::diplomacy_form_delete, void>(this, a0); }
uint32_t civ3::DiplomacyForm::is_running_modal() { return civ3::detail::call_slot<&civ3::ui::diplomacy_form_poll, uint32_t>(this); }
void civ3::DiplomacyForm::input_key(uint32_t a0, uint32_t a1) { return civ3::detail::call_slot<&civ3::ui::diplomacy_form_route_key, void>(this, a0, a1); }
void civ3::DiplomacyForm::mouse_move(uint32_t a0, uint32_t a1) { return civ3::detail::call_slot<&civ3::ui::diplomacy_form_mouse_move, void>(this, a0, a1); }
uint32_t civ3::DiplomacyForm::left_button_up(int32_t a0, int32_t a1) { return civ3::detail::call_slot<&civ3::ui::diplomacy_form_handle_left_click, uint32_t>(this, a0, a1); }
uint32_t civ3::DiplomacyForm::key_down(uint32_t a0, int32_t a1) { return civ3::detail::call_slot<&civ3::ui::diplomacy_form_key, uint32_t>(this, a0, a1); }
uint32_t civ3::DiplomacyForm::open(uint32_t a0) { return civ3::detail::call_slot<&civ3::ui::diplomacy_form_open, uint32_t>(this, a0); }
void civ3::DiplomacyForm::paint() { return civ3::detail::call_slot<&civ3::ui::diplomacy_form_draw, void>(this); }
void civ3::DiplomacyForm::reset() { return civ3::detail::call_slot<&civ3::ui::diplomacy_form_leave, void>(this); }
void civ3::DiplomacyForm::right_up(uint32_t a0, uint32_t a1) { return civ3::detail::call_slot<&civ3::ui::diplomacy_form_right_click, void>(this, a0, a1); }
void civ3::DiplomacyForm::delete_owned(uint32_t a0) { return civ3::detail::call_slot<&civ3::ui::diplomacy_form_surface_delete, void>(static_cast<civ3::Surface*>(this), a0); }
void civ3::DiplomacyForm::leave(uint8_t a0) { return civ3::detail::call_slot<&civ3::ui::diplomacy_form_leave, void>(this, a0); }
