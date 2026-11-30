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
uint32_t civ3::DiplomacyForm::attach_window(Window* a0) { leave(static_cast<uint8_t>(reinterpret_cast<uintptr_t>(a0))); return 0; }
uint32_t civ3::DiplomacyForm::is_running_modal() { return static_cast<uint32_t>(poll()); }
void civ3::DiplomacyForm::input_key(uint32_t a0, uint32_t a1) { return route_key(static_cast<int32_t>(a0), a1); }
void civ3::DiplomacyForm::mouse_move(uint32_t a0, uint32_t a1) { return move(static_cast<int32_t>(a0), static_cast<int32_t>(a1)); }
uint32_t civ3::DiplomacyForm::left_button_up(int32_t a0, int32_t a1) { left_click(a0, a1); return 0; }
uint32_t civ3::DiplomacyForm::key_down(uint32_t a0, int32_t a1) { return static_cast<uint32_t>(on_key(static_cast<int32_t>(a0), a1)); }
uint32_t civ3::DiplomacyForm::open(uint32_t a0) { open_form(a0); return 0; }
void civ3::DiplomacyForm::reset() { civ3::detail::vtable_short_call_trap("DiplomacyForm::leave", 1, 2); }
void civ3::DiplomacyForm::right_up(uint32_t a0, uint32_t a1) { return right_click(static_cast<int32_t>(a0), static_cast<int32_t>(a1)); }
