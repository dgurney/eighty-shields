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
uint32_t civ3::Civilopedia::is_running_modal() { return civ3::game::form_poll_network(); }
uint32_t civ3::Civilopedia::invoke_button(int32_t a0) { this->button(a0); return 0; }
uint32_t civ3::Civilopedia::left_button_up(int32_t a0, int32_t a1) { click(a0, a1); return 0; }
uint32_t civ3::Civilopedia::scroll_tracked(int32_t a0, int32_t a1) { return civ3::ui::window_scroll_tracked(static_cast<civ3::Window*>(this), static_cast<uint32_t>(a0), static_cast<uint32_t>(a1)); }
