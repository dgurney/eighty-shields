#pragma once

#include "civ3/game/audio.h"
#include "civ3/guest/native.h"

namespace civ3::game {

uint32_t map_music_custom(rc::Cpu& c, bool cd, gaddr<const char> prefix);
uint32_t initialize_map_music(rc::Cpu& c, uint32_t player, uint32_t era, uint8_t introduction);
uint32_t main_menu_music(rc::Cpu& c);
uint32_t map_music_stop(rc::Cpu& c);
uint32_t game_cleanup(rc::Cpu& c);
uint32_t advisor_close(rc::Cpu& c);
uint32_t sound_stop(rc::Cpu& c);
uint32_t interface_sound_load(rc::Cpu& c, gaddr<uint16_t> system);
void play_city_sound(rc::Cpu& c, uint32_t index);
uint32_t unit_sound_event(rc::Cpu& c, AudioEvent event);
uint32_t ok_click_sound_play(rc::Cpu& c);
uint32_t button_hover_sound_play(rc::Cpu& c);
CIV3_GLOBAL(sound_system, sound_system, uint16_t);
uint32_t sound_set_up(rc::Cpu& c, gaddr<uint16_t> system);
uint32_t preferences_poll(rc::Cpu& c, civ3::AudioPreferences prefs);
uint32_t preferences_effects(rc::Cpu& c, AudioPreferences prefs, uint32_t enabled, bool update_all);
uint32_t preferences_music(rc::Cpu& c, AudioPreferences prefs, uint32_t enabled, bool update_all);
uint32_t preferences_close(rc::Cpu& c, civ3::AudioPreferences prefs);
void preferences_run(rc::Cpu& c, civ3::AudioPreferences prefs);
uint32_t preferences_scrolled(rc::Cpu& c, AudioPreferences prefs, uint32_t id, int32_t position);
uint32_t preferences_speed_open(rc::Cpu& c, civ3::AudioPicker picker);
uint32_t preferences_speed_picked(rc::Cpu& c, civ3::AudioPicker picker);
uint32_t preferences_command(rc::Cpu& c, civ3::AudioPreferences prefs, int32_t command);
uint32_t preferences_key(rc::Cpu& c, civ3::AudioPreferences prefs, uint32_t unused_arg_0, uint32_t key);
civ3::AudioPreferences preferences_construct(rc::Cpu& c, civ3::AudioPreferences prefs);
uint32_t preferences_destruct(rc::Cpu& c, civ3::AudioPreferences prefs);
AudioPreferences preferences_delete(rc::Cpu& c, AudioPreferences prefs, uint32_t flags);
AudioPreferences preferences_delete_from_surface(rc::Cpu& c, Surface surface, uint32_t flags);
uint32_t preferences_paint(rc::Cpu& c, civ3::AudioPreferences prefs);

} // namespace civ3::game

CIV3_NATIVE(cdecl, civ3::game::map_music_custom, map_music_custom);
CIV3_NATIVE(cdecl, civ3::game::initialize_map_music, initialize_map_music);
CIV3_NATIVE(cdecl, civ3::game::main_menu_music, main_menu_music);
CIV3_NATIVE(cdecl, civ3::game::map_music_stop, map_music_stop);
CIV3_NATIVE(cdecl, civ3::game::game_cleanup, game_cleanup);
CIV3_NATIVE(cdecl, civ3::game::advisor_close, advisor_close);
CIV3_NATIVE(cdecl, civ3::game::sound_stop, sound_stop);
CIV3_NATIVE(thiscall, civ3::game::interface_sound_load, interface_sound_load);
CIV3_NATIVE(cdecl, civ3::game::play_city_sound, play_city_sound);
CIV3_NATIVE(cdecl, civ3::game::unit_sound_event, unit_sound_event);
CIV3_NATIVE(cdecl, civ3::game::ok_click_sound_play, ok_click_sound_play);
CIV3_NATIVE(cdecl, civ3::game::button_hover_sound_play, button_hover_sound_play);
CIV3_NATIVE(thiscall, civ3::game::sound_set_up, sound_set_up);
CIV3_NATIVE(thiscall, civ3::game::preferences_poll, preferences_poll);
CIV3_NATIVE(thiscall, civ3::game::preferences_effects, preferences_effects);
CIV3_NATIVE(thiscall, civ3::game::preferences_music, preferences_music);
CIV3_NATIVE(thiscall, civ3::game::preferences_close, preferences_close);
CIV3_NATIVE(thiscall, civ3::game::preferences_run, preferences_run);
CIV3_NATIVE(thiscall, civ3::game::preferences_scrolled, preferences_scrolled);
CIV3_NATIVE(thiscall, civ3::game::preferences_speed_open, preferences_speed_open);
CIV3_NATIVE(thiscall, civ3::game::preferences_speed_picked, preferences_speed_picked);
CIV3_NATIVE(thiscall, civ3::game::preferences_command, preferences_command);
CIV3_NATIVE(thiscall, civ3::game::preferences_key, preferences_key);
CIV3_NATIVE(thiscall, civ3::game::preferences_construct, preferences_construct);
CIV3_NATIVE(thiscall, civ3::game::preferences_destruct, preferences_destruct);
CIV3_NATIVE(thiscall, civ3::game::preferences_delete, preferences_delete);
CIV3_NATIVE(thiscall, civ3::game::preferences_delete_from_surface, preferences_delete_from_surface);
CIV3_NATIVE(thiscall, civ3::game::preferences_paint, preferences_paint);
