// The windows' classes: each class's identity, its original vtables, and the
// methods called through them, each the function its vtable's slot holds.
#include "civ3/engine/audio.h"
#include "civ3/engine/biq_record_destruct.h"
#include "civ3/engine/debug_trace.h"
#include "civ3/engine/window.h"
#include "civ3/game/folded_methods.h"
#include "civ3/guest/override.h"
#include "civ3/guest/vtable.h"
#include "civ3/ui/advisor_foreign.h"
#include "civ3/ui/civilopedia_entry.h"
#include "civ3/ui/civilopedia_form.h"
#include "civ3/ui/civilopedia_records.h"
#include "civ3/ui/civilopedia_section.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/main_screen.h"

// Civilopedia: civilopedia_vtable, 0x0066b0a8, civilopedia_surface_vtable, 0x0066b094
civ3::Vtable civ3::Civilopedia::class_vtable() const { return CIV3_VTABLE(civilopedia_vtable); }
civ3::Vtable civ3::Civilopedia::surface_class() const { return CIV3_VTABLE(civilopedia_surface_vtable); }
void civ3::Civilopedia::delete_instance(uint32_t a0) { return civ3::detail::call_slot<&civ3::ui::civilopedia_delete, void>(this, a0); }
uint32_t civ3::Civilopedia::is_running_modal() { return civ3::detail::call_slot_no_this<&civ3::game::form_poll_network, uint32_t>(); }
uint32_t civ3::Civilopedia::invoke_button(int32_t a0) { return civ3::detail::call_slot<&civ3::ui::civilopedia_button, uint32_t>(this, a0); }
void civ3::Civilopedia::mouse_move(uint32_t a0, uint32_t a1) { return civ3::detail::call_slot<&civ3::ui::civilopedia_move, void>(this, a0, a1); }
uint32_t civ3::Civilopedia::follow_number_link(uint32_t a0, int32_t a1) { return civ3::detail::call_slot<&civ3::ui::civilopedia_follow, uint32_t>(this, a0, a1); }
uint32_t civ3::Civilopedia::follow_name_link(uint32_t a0, const char* a1) { return civ3::detail::call_slot<&civ3::ui::civilopedia_follow_key, uint32_t>(this, a0, a1); }
uint32_t civ3::Civilopedia::left_button_up(int32_t a0, int32_t a1) { return civ3::detail::call_slot<&civ3::ui::civilopedia_click, uint32_t>(this, a0, a1); }
uint32_t civ3::Civilopedia::scroll_tracked(int32_t a0, int32_t a1) { return civ3::detail::call_slot<&civ3::ui::window_scroll_tracked, uint32_t>(this, a0, a1); }
uint32_t civ3::Civilopedia::scroll_moved(int32_t a0, int32_t a1) { return civ3::detail::call_slot<&civ3::ui::civilopedia_scrolled, uint32_t>(this, a0, a1); }
uint32_t civ3::Civilopedia::key_down(uint32_t a0, int32_t a1) { return civ3::detail::call_slot<&civ3::ui::civilopedia_key, uint32_t>(this, a0, a1); }
void civ3::Civilopedia::paint() { return civ3::detail::call_slot<&civ3::ui::civilopedia_paint, void>(this); }
void civ3::Civilopedia::delete_owned(uint32_t a0) { return civ3::detail::call_slot<&civ3::ui::civilopedia_delete_from_surface, void>(static_cast<civ3::Surface*>(this), a0); }
