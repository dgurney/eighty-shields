#pragma once

#include "civ3/engine/audio.h"
#include "civ3/engine/drawing.h"
#include "civ3/by_value.h"
#include "civ3/classes.h"

// Music, interface sounds, and the sound settings.
namespace civ3 {

struct GameState;

struct MusicTrack {
	FixedString<24> name;
	int32_t introduction_count;
	CIV3_FIELDS(name, introduction_count)
};
static_assert(offsetof(MusicTrack, introduction_count) == 0x18);
static_assert(sizeof(MusicTrack) == 0x1c);

struct AudioEvent {
	static constexpr bool partial = true;
	uint8_t pad[0x104];
	int32_t sound;
	int32_t enabled;
	CIV3_FIELDS(sound, enabled)
};
static_assert(offsetof(AudioEvent, sound) == 0x104);
static_assert(offsetof(AudioEvent, enabled) == 0x108);

namespace game {
uint32_t play_sound_effect(GameState&, uint32_t effect);
} // namespace game

} // namespace civ3

namespace civ3::game {

uint32_t map_music_custom(GameState&, bool cd, const char* prefix);
uint32_t initialize_map_music(GameState&, uint32_t player, uint32_t era, uint8_t introduction);
uint32_t main_menu_music(GameState&);
uint32_t map_music_stop(GameState&);
uint32_t game_cleanup(GameState&);
uint32_t map_music_next_track(GameState&);
uint32_t map_music_poll(GameState&);
uint32_t interface_sound_load(GameState&, uint16_t* system);
void play_city_sound(GameState&, uint32_t index);
// The popups' sound hook: the choices' sounds, which it reads as audio
// events, and whether they are shown, which it ignores.
uint32_t unit_sound_event(void* sounds, uint32_t shown);
uint32_t ok_click_sound_play();
uint32_t button_hover_sound_play();
uint32_t sound_set_up(GameState&, uint16_t* system);

} // namespace civ3::game

namespace civ3::game {

uint32_t unused_playlist_initialize();
void unused_playlist_destroy();
uint32_t menu_sound_initialize(GameState&);
void menu_sound_destroy();
uint32_t credits_sound_initialize(GameState&);
void credits_sound_destroy();
uint32_t unit_sounds_initialize();
void unit_sounds_destroy();
uint32_t interface_sounds_initialize(GameState&);
void interface_sounds_destroy();
uint32_t diplomacy_sounds_initialize();
void diplomacy_sounds_destroy();
uint32_t button_hover_sound_initialize(GameState&);
void button_hover_sound_destroy();
uint32_t ok_click_sound_initialize();
void ok_click_sound_destroy();
uint32_t diplomacy_sound_initialize(GameState&);
void diplomacy_sound_destroy();
uint32_t title_sound_initialize();
void title_sound_destroy();

} // namespace civ3::game
