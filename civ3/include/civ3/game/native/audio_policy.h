#pragma once

#include "civ3/game/audio.h"
#include "civ3/guest/native.h"

namespace civ3::game {

uint32_t map_music_custom(bool cd, gaddr<const char> prefix);
uint32_t initialize_map_music(uint32_t player, uint32_t era, uint8_t introduction);
uint32_t main_menu_music();
uint32_t map_music_stop();
uint32_t game_cleanup();
uint32_t advisor_close();
uint32_t sound_stop();
uint32_t interface_sound_load(gaddr<uint16_t> system);
void play_city_sound(uint32_t index);
uint32_t unit_sound_event(AudioEvent event);
uint32_t ok_click_sound_play();
uint32_t button_hover_sound_play();
CIV3_GLOBAL(sound_system, sound_system, uint16_t);
uint32_t sound_set_up(gaddr<uint16_t> system);
uint32_t preferences_poll(civ3::AudioPreferences prefs);
uint32_t preferences_effects(AudioPreferences prefs, uint32_t enabled, bool update_all);
uint32_t preferences_music(AudioPreferences prefs, uint32_t enabled, bool update_all);
uint32_t preferences_close(civ3::AudioPreferences prefs);
void preferences_run(civ3::AudioPreferences prefs);
uint32_t preferences_scrolled(AudioPreferences prefs, uint32_t id, int32_t position);
uint32_t preferences_speed_open(civ3::AudioPicker picker);
uint32_t preferences_speed_picked(civ3::AudioPicker picker);
uint32_t preferences_command(civ3::AudioPreferences prefs, int32_t command);
uint32_t preferences_key(civ3::AudioPreferences prefs, uint32_t unused_arg_0, uint32_t key);
civ3::AudioPreferences preferences_construct(civ3::AudioPreferences prefs);
uint32_t preferences_destruct(civ3::AudioPreferences prefs);
AudioPreferences preferences_delete(AudioPreferences prefs, uint32_t flags);
AudioPreferences preferences_delete_from_surface(Surface surface, uint32_t flags);
uint32_t preferences_paint(civ3::AudioPreferences prefs);

} // namespace civ3::game

