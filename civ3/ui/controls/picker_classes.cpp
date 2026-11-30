// The pickers' classes: each class's identity, its original vtable, and the
// methods called through it, each the function its vtable's slot holds.
#include "civ3/engine/biq_record_destruct.h"
#include "civ3/game/folded_methods.h"
#include "civ3/guest/override.h"
#include "civ3/guest/vtable.h"
#include "civ3/ui/gamespy_staging.h"
#include "civ3/ui/governor.h"
#include "civ3/ui/mp_filters.h"
#include "civ3/ui/mp_setup_screen.h"
#include "civ3/ui/picker.h"
#include "civ3/ui/player_setup.h"
#include "civ3/ui/preferences_screen.h"
#include "civ3/ui/replay_screen.h"
#include "civ3/ui/victory_status.h"

// engine_picker_vtable, 0x00671f9c
civ3::Vtable civ3::Picker::class_vtable() const { return CIV3_VTABLE(engine_picker_vtable); }
uint32_t civ3::Picker::open_choices() { return civ3::detail::call_slot<&civ3::ui::picker_open, uint32_t>(this); }
uint32_t civ3::Picker::show_choice_help(int32_t a0) { return civ3::detail::call_slot_no_this<&civ3::game::method_noop_1, uint32_t>(a0); }
void civ3::Picker::choice_changed() { return civ3::detail::call_slot_no_this<&civ3::engine::biq_record_destruct, void>(); }

// governor_picker_vtable, 0x0066d000
civ3::Vtable civ3::GovernorPicker::class_vtable() const { return CIV3_VTABLE(governor_picker_vtable); }
uint32_t civ3::GovernorPicker::open_choices() { return civ3::detail::call_slot<&civ3::ui::governor_picker_open, uint32_t>(this); }
void civ3::GovernorPicker::choice_changed() { return civ3::detail::call_slot<&civ3::ui::governor_picker_chosen, void>(this); }

// mp_setup_slot_vtable, 0x006676b0
civ3::Vtable civ3::MpSetupSlot::class_vtable() const { return CIV3_VTABLE(mp_setup_slot_vtable); }
uint32_t civ3::MpSetupSlot::open_choices() { return civ3::detail::call_slot<&civ3::ui::mp_setup_slot_open, uint32_t>(this); }
void civ3::MpSetupSlot::choice_changed() { return civ3::detail::call_slot<&civ3::ui::mp_setup_slot_chosen, void>(this); }

// player_setup_picker_vtable, 0x0066e460
civ3::Vtable civ3::PlayerSetupPicker::class_vtable() const { return CIV3_VTABLE(player_setup_picker_vtable); }
uint32_t civ3::PlayerSetupPicker::open_choices() { return civ3::detail::call_slot<&civ3::ui::player_setup_picker_open, uint32_t>(this); }
void civ3::PlayerSetupPicker::choice_changed() { return civ3::detail::call_slot<&civ3::ui::player_setup_picker_chosen, void>(this); }

// preferences_picker_vtable, 0x0066e798
civ3::Vtable civ3::AudioPicker::class_vtable() const { return CIV3_VTABLE(preferences_picker_vtable); }
uint32_t civ3::AudioPicker::open_choices() { return civ3::detail::call_slot<&civ3::ui::preferences_speed_open, uint32_t>(this); }
void civ3::AudioPicker::choice_changed() { return civ3::detail::call_slot<&civ3::ui::preferences_speed_picked, void>(this); }

// replay_picker_vtable, 0x0066e9a8
civ3::Vtable civ3::ReplayPicker::class_vtable() const { return CIV3_VTABLE(replay_picker_vtable); }
uint32_t civ3::ReplayPicker::open_choices() { return civ3::detail::call_slot<&civ3::ui::picker_open_with_sound, uint32_t>(this); }
void civ3::ReplayPicker::choice_changed() { return civ3::detail::call_slot<&civ3::ui::replay_picker_choose, void>(this); }

// victory_status_picker_vtable, 0x0066d4f0
civ3::Vtable civ3::VictoryStatusPicker::class_vtable() const { return CIV3_VTABLE(victory_status_picker_vtable); }
uint32_t civ3::VictoryStatusPicker::open_choices() { return civ3::detail::call_slot<&civ3::ui::victory_status_picker_open, uint32_t>(this); }
void civ3::VictoryStatusPicker::choice_changed() { return civ3::detail::call_slot<&civ3::ui::victory_status_picker_chosen, void>(this); }

// mp_filters_picker_vtable, 0x00666e50
civ3::Vtable civ3::MpFiltersPicker::class_vtable() const { return CIV3_VTABLE(mp_filters_picker_vtable); }
uint32_t civ3::MpFiltersPicker::open_choices() { return civ3::detail::call_slot<&civ3::ui::picker_open_with_sound, uint32_t>(this); }
void civ3::MpFiltersPicker::choice_changed() { return civ3::detail::call_slot<&civ3::ui::mp_filters_ping_chosen, void>(this); }

// gamespy_picker_vtable, 0x00667848
civ3::Vtable civ3::GamespyPicker::class_vtable() const { return CIV3_VTABLE(gamespy_picker_vtable); }
uint32_t civ3::GamespyPicker::open_choices() { civ3::detail::vtable_dropped_trap("gamespy_picker_vtable", 0x0, "gamespy_staging"); }
void civ3::GamespyPicker::choice_changed() { civ3::detail::vtable_dropped_trap("gamespy_picker_vtable", 0x8, "gamespy_staging"); }

// picker_vtable, 0x00669064
civ3::Vtable civ3::CivilopediaPicker::class_vtable() const { return CIV3_VTABLE(picker_vtable); }
uint32_t civ3::CivilopediaPicker::open_choices() { return civ3::detail::call_slot<&civ3::ui::picker_open_with_sound, uint32_t>(this); }
uint32_t civ3::CivilopediaPicker::show_choice_help(int32_t a0) { return civ3::detail::call_slot<&civ3::ui::picker_show_civilopedia, uint32_t>(this, a0); }
void civ3::CivilopediaPicker::choice_changed() { return civ3::detail::call_slot<&civ3::ui::picker_click_sound, void>(this); }
