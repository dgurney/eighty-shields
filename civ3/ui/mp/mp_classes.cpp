// The windows' classes: each class's identity, its original vtables, and the
// methods called through them, each the function its vtable's slot holds.
#include "civ3/engine/audio.h"
#include "civ3/engine/biq_record_destruct.h"
#include "civ3/engine/window.h"
#include "civ3/game/folded_methods.h"
#include "civ3/guest/override.h"
#include "civ3/guest/vtable.h"
#include "civ3/net/session.h"
#include "civ3/ui/advisor_foreign.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/game_popup.h"
#include "civ3/ui/gamespy_connecting.h"
#include "civ3/ui/gamespy_staging.h"
#include "civ3/ui/mp_filters.h"
#include "civ3/ui/mp_joining.h"
#include "civ3/ui/mp_lobby.h"
#include "civ3/ui/mp_setup_screen.h"
#include "civ3/ui/mp_waiting.h"
#include "civ3/ui/picker.h"
#include "civ3/ui/popup.h"

// MpWaitingPopup: mp_waiting_popup_vtable, 0x00667378, mp_waiting_popup_part_vtable, 0x00667364
civ3::Vtable civ3::MpWaitingPopup::class_vtable() const { return CIV3_VTABLE(mp_waiting_popup_vtable); }
civ3::Vtable civ3::MpWaitingPopup::surface_class() const { return CIV3_VTABLE(mp_waiting_popup_part_vtable); }
void civ3::MpWaitingPopup::delete_instance(uint32_t a0) { return civ3::detail::call_slot<&civ3::ui::mp_waiting_popup_delete, void>(this, a0); }
void civ3::MpWaitingPopup::delete_owned(uint32_t a0) { return civ3::detail::call_slot<&civ3::ui::mp_waiting_popup_surface_delete, void>(static_cast<civ3::Surface*>(this), a0); }

// GamespyConnecting: gamespy_connecting_vtable, 0x0066ccf0, gamespy_connecting_surface_vtable, 0x0066ccdc
civ3::Vtable civ3::GamespyConnecting::class_vtable() const { return CIV3_VTABLE(gamespy_connecting_vtable); }
civ3::Vtable civ3::GamespyConnecting::surface_class() const { return CIV3_VTABLE(gamespy_connecting_surface_vtable); }
void civ3::GamespyConnecting::delete_instance(uint32_t a0) { return civ3::detail::call_slot<&civ3::ui::gamespy_connecting_delete, void>(this, a0); }
uint32_t civ3::GamespyConnecting::is_running_modal() { return civ3::detail::call_slot<&civ3::ui::gamespy_connecting_poll, uint32_t>(this); }
uint32_t civ3::GamespyConnecting::invoke_button(int32_t a0) { return civ3::detail::call_slot<&civ3::ui::gamespy_connecting_on_button, uint32_t>(this, a0); }
uint32_t civ3::GamespyConnecting::key_down(uint32_t a0, int32_t a1) { return civ3::detail::call_slot<&civ3::ui::gamespy_connecting_on_key, uint32_t>(this, a0, a1); }
void civ3::GamespyConnecting::paint() { return civ3::detail::call_slot<&civ3::ui::gamespy_connecting_draw, void>(this); }
void civ3::GamespyConnecting::delete_owned(uint32_t a0) { return civ3::detail::call_slot<&civ3::ui::gamespy_connecting_base_delete, void>(static_cast<civ3::Surface*>(this), a0); }

// GamespyStaging: gamespy_staging_vtable, 0x006676d8, gamespy_staging_surface_vtable, 0x006676c0
civ3::Vtable civ3::GamespyStaging::class_vtable() const { return CIV3_VTABLE(gamespy_staging_vtable); }
civ3::Vtable civ3::GamespyStaging::surface_class() const { return CIV3_VTABLE(gamespy_staging_surface_vtable); }
void civ3::GamespyStaging::delete_instance(uint32_t a0) { return civ3::detail::call_slot<&civ3::ui::gamespy_staging_delete, void>(this, a0); }
uint32_t civ3::GamespyStaging::is_running_modal() { civ3::detail::vtable_dropped_trap("gamespy_staging_vtable", 0x118, "gamespy_staging"); }
uint32_t civ3::GamespyStaging::input_wheel(int32_t, int32_t, int32_t) { civ3::detail::vtable_dropped_trap("gamespy_staging_vtable", 0x64, "gamespy_staging"); }
uint32_t civ3::GamespyStaging::invoke_button(int32_t) { civ3::detail::vtable_dropped_trap("gamespy_staging_vtable", 0xd4, "gamespy_staging"); }
void civ3::GamespyStaging::mouse_move(uint32_t, uint32_t) { civ3::detail::vtable_dropped_trap("gamespy_staging_vtable", 0x6c, "gamespy_staging"); }
uint32_t civ3::GamespyStaging::left_button_up(int32_t, int32_t) { civ3::detail::vtable_dropped_trap("gamespy_staging_vtable", 0x74, "gamespy_staging"); }
uint32_t civ3::GamespyStaging::scroll_tracked(int32_t a0, int32_t a1) { return civ3::detail::call_slot<&civ3::ui::window_scroll_tracked, uint32_t>(this, a0, a1); }
uint32_t civ3::GamespyStaging::scroll_moved(int32_t, int32_t) { civ3::detail::vtable_dropped_trap("gamespy_staging_vtable", 0xe8, "gamespy_staging"); }
uint32_t civ3::GamespyStaging::key_down(uint32_t, int32_t) { civ3::detail::vtable_dropped_trap("gamespy_staging_vtable", 0x8c, "gamespy_staging"); }
void civ3::GamespyStaging::paint() { civ3::detail::vtable_dropped_trap("gamespy_staging_vtable", 0x58, "gamespy_staging"); }
void civ3::GamespyStaging::delete_owned(uint32_t a0) { return civ3::detail::call_slot<&civ3::ui::gamespy_staging_delete_from_surface, void>(static_cast<civ3::Surface*>(this), a0); }

// MpFilters: mp_filters_vtable, 0x00666ce0, mp_filters_surface_vtable, 0x00666cc8
civ3::Vtable civ3::MpFilters::class_vtable() const { return CIV3_VTABLE(mp_filters_vtable); }
civ3::Vtable civ3::MpFilters::surface_class() const { return CIV3_VTABLE(mp_filters_surface_vtable); }
void civ3::MpFilters::delete_instance(uint32_t a0) { return civ3::detail::call_slot<&civ3::ui::mp_filters_delete, void>(this, a0); }
uint32_t civ3::MpFilters::is_running_modal() { return civ3::detail::call_slot<&civ3::ui::mp_filters_poll, uint32_t>(this); }
uint32_t civ3::MpFilters::invoke_button(int32_t a0) { return civ3::detail::call_slot<&civ3::ui::mp_filters_on_button, uint32_t>(this, a0); }
void civ3::MpFilters::mouse_move(uint32_t a0, uint32_t a1) { return civ3::detail::call_slot<&civ3::ui::mp_filters_on_mouse_move, void>(this, a0, a1); }
uint32_t civ3::MpFilters::left_button_up(int32_t a0, int32_t a1) { return civ3::detail::call_slot<&civ3::ui::mp_filters_on_left_click, uint32_t>(this, a0, a1); }
uint32_t civ3::MpFilters::key_down(uint32_t a0, int32_t a1) { return civ3::detail::call_slot<&civ3::ui::mp_filters_on_key, uint32_t>(this, a0, a1); }
void civ3::MpFilters::paint() { return civ3::detail::call_slot<&civ3::ui::mp_filters_draw, void>(this); }
void civ3::MpFilters::delete_owned(uint32_t a0) { return civ3::detail::call_slot<&civ3::ui::mp_filters_delete_from_surface, void>(static_cast<civ3::Surface*>(this), a0); }

// MpJoining: mp_joining_vtable, 0x00666b50, mp_joining_surface_vtable, 0x00666b3c
civ3::Vtable civ3::MpJoining::class_vtable() const { return CIV3_VTABLE(mp_joining_vtable); }
civ3::Vtable civ3::MpJoining::surface_class() const { return CIV3_VTABLE(mp_joining_surface_vtable); }
void civ3::MpJoining::delete_instance(uint32_t a0) { return civ3::detail::call_slot<&civ3::ui::mp_joining_delete, void>(this, a0); }
uint32_t civ3::MpJoining::is_running_modal() { return civ3::detail::call_slot<&civ3::ui::mp_joining_poll, uint32_t>(this); }
uint32_t civ3::MpJoining::invoke_button(int32_t a0) { return civ3::detail::call_slot<&civ3::ui::mp_joining_on_button, uint32_t>(this, a0); }
uint32_t civ3::MpJoining::key_down(uint32_t a0, int32_t a1) { return civ3::detail::call_slot<&civ3::ui::mp_joining_on_key, uint32_t>(this, a0, a1); }
void civ3::MpJoining::paint() { return civ3::detail::call_slot<&civ3::ui::mp_joining_draw, void>(this); }
void civ3::MpJoining::delete_owned(uint32_t a0) { return civ3::detail::call_slot<&civ3::ui::mp_joining_delete_from_surface, void>(static_cast<civ3::Surface*>(this), a0); }

// MpLobby: mp_lobby_vtable, 0x00667000, mp_lobby_surface_vtable, 0x00666fec
civ3::Vtable civ3::MpLobby::class_vtable() const { return CIV3_VTABLE(mp_lobby_vtable); }
civ3::Vtable civ3::MpLobby::surface_class() const { return CIV3_VTABLE(mp_lobby_surface_vtable); }
void civ3::MpLobby::delete_instance(uint32_t a0) { return civ3::detail::call_slot<&civ3::ui::mp_lobby_delete, void>(this, a0); }
uint32_t civ3::MpLobby::is_running_modal() { return civ3::detail::call_slot<&civ3::ui::mp_lobby_poll, uint32_t>(this); }
uint32_t civ3::MpLobby::input_wheel(int32_t a0, int32_t a1, int32_t a2) { return civ3::detail::call_slot<&civ3::ui::mp_lobby_on_wheel, uint32_t>(this, a0, a1, a2); }
uint32_t civ3::MpLobby::invoke_button(int32_t a0) { return civ3::detail::call_slot<&civ3::ui::mp_lobby_on_button, uint32_t>(this, a0); }
void civ3::MpLobby::mouse_move(uint32_t a0, uint32_t a1) { return civ3::detail::call_slot<&civ3::ui::mp_lobby_on_mouse_move, void>(this, a0, a1); }
uint32_t civ3::MpLobby::left_button_up(int32_t a0, int32_t a1) { return civ3::detail::call_slot<&civ3::ui::mp_lobby_on_left_click, uint32_t>(this, a0, a1); }
uint32_t civ3::MpLobby::left_double_click(int32_t a0, int32_t a1) { return civ3::detail::call_slot<&civ3::ui::mp_lobby_on_double_click, uint32_t>(this, a0, a1); }
uint32_t civ3::MpLobby::scroll_tracked(int32_t a0, int32_t a1) { return civ3::detail::call_slot<&civ3::ui::window_scroll_tracked, uint32_t>(this, a0, a1); }
uint32_t civ3::MpLobby::scroll_moved(int32_t a0, int32_t a1) { return civ3::detail::call_slot<&civ3::ui::mp_lobby_on_scroll, uint32_t>(this, a0, a1); }
uint32_t civ3::MpLobby::key_down(uint32_t a0, int32_t a1) { return civ3::detail::call_slot<&civ3::ui::mp_lobby_on_key, uint32_t>(this, a0, a1); }
void civ3::MpLobby::paint() { return civ3::detail::call_slot<&civ3::ui::mp_lobby_draw, void>(this); }
void civ3::MpLobby::delete_owned(uint32_t a0) { return civ3::detail::call_slot<&civ3::ui::mp_lobby_delete_from_surface, void>(static_cast<civ3::Surface*>(this), a0); }

// MpSession: mp_session_vtable, 0x00667540, mp_session_surface_vtable, 0x00667528
civ3::Vtable civ3::MpSession::class_vtable() const { return CIV3_VTABLE(mp_session_vtable); }
civ3::Vtable civ3::MpSession::surface_class() const { return CIV3_VTABLE(mp_session_surface_vtable); }
void civ3::MpSession::delete_instance(uint32_t a0) { return civ3::detail::call_slot<&civ3::ui::mp_session_delete, void>(this, a0); }
uint32_t civ3::MpSession::is_running_modal() { return civ3::detail::call_slot<&civ3::net::session_poll, uint32_t>(this); }
uint32_t civ3::MpSession::input_wheel(int32_t a0, int32_t a1, int32_t a2) { return civ3::detail::call_slot<&civ3::ui::mp_session_wheel, uint32_t>(this, a0, a1, a2); }
void civ3::MpSession::input_leave(int32_t a0, int32_t a1) { return civ3::detail::call_slot<&civ3::ui::mp_session_mouse_leave, void>(this, a0, a1); }
uint32_t civ3::MpSession::invoke_button(int32_t a0) { return civ3::detail::call_slot<&civ3::ui::mp_session_command, uint32_t>(this, a0); }
void civ3::MpSession::mouse_move(uint32_t a0, uint32_t a1) { return civ3::detail::call_slot<&civ3::ui::mp_session_mouse_move, void>(this, a0, a1); }
uint32_t civ3::MpSession::left_button_up(int32_t a0, int32_t a1) { return civ3::detail::call_slot<&civ3::ui::mp_session_left_up, uint32_t>(this, a0, a1); }
uint32_t civ3::MpSession::scroll_tracked(int32_t a0, int32_t a1) { return civ3::detail::call_slot<&civ3::ui::window_scroll_tracked, uint32_t>(this, a0, a1); }
uint32_t civ3::MpSession::scroll_moved(int32_t a0, int32_t a1) { return civ3::detail::call_slot<&civ3::ui::mp_session_scrolled, uint32_t>(this, a0, a1); }
uint32_t civ3::MpSession::key_down(uint32_t a0, int32_t a1) { return civ3::detail::call_slot<&civ3::ui::mp_session_key_down, uint32_t>(this, a0, a1); }
void civ3::MpSession::paint() { return civ3::detail::call_slot<&civ3::ui::mp_session_draw, void>(this); }
void civ3::MpSession::right_up(uint32_t a0, uint32_t a1) { return civ3::detail::call_slot<&civ3::ui::mp_session_right_up, void>(this, a0, a1); }
void civ3::MpSession::delete_owned(uint32_t a0) { return civ3::detail::call_slot<&civ3::ui::mp_session_delete_from_surface, void>(static_cast<civ3::Surface*>(this), a0); }

// MpWaiting: mp_waiting_vtable, 0x00666e78, mp_waiting_surface_vtable, 0x00666e60
civ3::Vtable civ3::MpWaiting::class_vtable() const { return CIV3_VTABLE(mp_waiting_vtable); }
civ3::Vtable civ3::MpWaiting::surface_class() const { return CIV3_VTABLE(mp_waiting_surface_vtable); }
void civ3::MpWaiting::delete_instance(uint32_t a0) { return civ3::detail::call_slot<&civ3::ui::mp_waiting_delete, void>(this, a0); }
uint32_t civ3::MpWaiting::is_running_modal() { return civ3::detail::call_slot<&civ3::ui::mp_waiting_poll, uint32_t>(this); }
uint32_t civ3::MpWaiting::invoke_button(int32_t a0) { return civ3::detail::call_slot<&civ3::ui::mp_waiting_on_button, uint32_t>(this, a0); }
uint32_t civ3::MpWaiting::key_down(uint32_t a0, int32_t a1) { return civ3::detail::call_slot<&civ3::ui::mp_waiting_on_key, uint32_t>(this, a0, a1); }
void civ3::MpWaiting::paint() { return civ3::detail::call_slot<&civ3::ui::mp_waiting_draw, void>(this); }
void civ3::MpWaiting::delete_owned(uint32_t a0) { return civ3::detail::call_slot<&civ3::ui::mp_waiting_delete_from_surface, void>(static_cast<civ3::Surface*>(this), a0); }
