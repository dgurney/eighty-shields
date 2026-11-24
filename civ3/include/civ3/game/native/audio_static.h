#pragma once

#include "civ3/guest/native.h"

namespace civ3::game {

uint32_t unused_playlist_initialize(rc::Cpu& c);
uint32_t unused_playlist_destroy(rc::Cpu& c);
uint32_t menu_sound_initialize(rc::Cpu& c);
uint32_t menu_sound_destroy(rc::Cpu& c);
uint32_t credits_sound_initialize(rc::Cpu& c);
uint32_t credits_sound_destroy(rc::Cpu& c);
uint32_t unit_sounds_initialize(rc::Cpu& c);
uint32_t unit_sounds_destroy(rc::Cpu& c);
uint32_t interface_sounds_initialize(rc::Cpu& c);
uint32_t interface_sounds_destroy(rc::Cpu& c);
uint32_t diplomacy_sounds_initialize(rc::Cpu& c);
uint32_t diplomacy_sounds_destroy(rc::Cpu& c);
uint32_t button_hover_sound_initialize(rc::Cpu& c);
uint32_t button_hover_sound_destroy(rc::Cpu& c);
uint32_t ok_click_sound_initialize(rc::Cpu& c);
uint32_t ok_click_sound_destroy(rc::Cpu& c);
uint32_t diplomacy_sound_initialize(rc::Cpu& c);
uint32_t diplomacy_sound_destroy(rc::Cpu& c);
uint32_t title_sound_initialize(rc::Cpu& c);
uint32_t title_sound_destroy(rc::Cpu& c);

} // namespace civ3::game

CIV3_NATIVE(cdecl, civ3::game::unused_playlist_initialize, unused_playlist_initialize);
CIV3_NATIVE(cdecl, civ3::game::unused_playlist_destroy, unused_playlist_destroy);
CIV3_NATIVE(cdecl, civ3::game::menu_sound_initialize, menu_sound_initialize);
CIV3_NATIVE(cdecl, civ3::game::menu_sound_destroy, menu_sound_destroy);
CIV3_NATIVE(cdecl, civ3::game::credits_sound_initialize, credits_sound_initialize);
CIV3_NATIVE(cdecl, civ3::game::credits_sound_destroy, credits_sound_destroy);
CIV3_NATIVE(cdecl, civ3::game::unit_sounds_initialize, unit_sounds_initialize);
CIV3_NATIVE(cdecl, civ3::game::unit_sounds_destroy, unit_sounds_destroy);
CIV3_NATIVE(cdecl, civ3::game::interface_sounds_initialize, interface_sounds_initialize);
CIV3_NATIVE(cdecl, civ3::game::interface_sounds_destroy, interface_sounds_destroy);
CIV3_NATIVE(cdecl, civ3::game::diplomacy_sounds_initialize, diplomacy_sounds_initialize);
CIV3_NATIVE(cdecl, civ3::game::diplomacy_sounds_destroy, diplomacy_sounds_destroy);
CIV3_NATIVE(cdecl, civ3::game::button_hover_sound_initialize, button_hover_sound_initialize);
CIV3_NATIVE(cdecl, civ3::game::button_hover_sound_destroy, button_hover_sound_destroy);
CIV3_NATIVE(cdecl, civ3::game::ok_click_sound_initialize, ok_click_sound_initialize);
CIV3_NATIVE(cdecl, civ3::game::ok_click_sound_destroy, ok_click_sound_destroy);
CIV3_NATIVE(cdecl, civ3::game::diplomacy_sound_initialize, diplomacy_sound_initialize);
CIV3_NATIVE(cdecl, civ3::game::diplomacy_sound_destroy, diplomacy_sound_destroy);
CIV3_NATIVE(cdecl, civ3::game::title_sound_initialize, title_sound_initialize);
CIV3_NATIVE(cdecl, civ3::game::title_sound_destroy, title_sound_destroy);
