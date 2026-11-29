#pragma once

#include "civ3/engine/audio.h"
#include "civ3/engine/drawing.h"
#include "civ3/guest/native.h"
#include "civ3/guest/view.h"

// Music, interface sounds, and the sound settings.
namespace civ3 {

CIV3_GLOBAL(map_music, map_music, gaddr<SoundProxy>);

struct MusicTrackLayout {
	char name[24];
	int32_t introduction_count;
};
static_assert(offsetof(MusicTrackLayout, introduction_count) == 0x18);
static_assert(sizeof(MusicTrackLayout) == 0x1c);
struct MusicTrack : View<MusicTrack, MusicTrackLayout> {
	using View::View;
	CIV3_FIELDS(name, introduction_count)
};
struct AudioEventLayout {
	static constexpr bool partial = true;
	uint8_t pad[0x104];
	int32_t sound;
	int32_t enabled;
};
static_assert(offsetof(AudioEventLayout, sound) == 0x104);
static_assert(offsetof(AudioEventLayout, enabled) == 0x108);
struct AudioEvent : View<AudioEvent, AudioEventLayout> {
	using View::View;
	CIV3_FIELDS(sound, enabled)
};
// The settings the preferences screen shows and keeps (conquests.ini's):
// the volumes, 0 to 127, and the animation speed.
CIV3_GLOBAL(main_volume_setting, main_volume, int32_t);
CIV3_GLOBAL(music_volume_setting, music_volume, int32_t);
CIV3_GLOBAL(sound_volume_setting, sound_volume, int32_t);
CIV3_GLOBAL(scroll_speed_setting, scroll_speed, int32_t);

namespace game {
uint32_t play_sound_effect(uint32_t effect);
} // namespace game

} // namespace civ3

namespace civ3::game {

uint32_t map_music_custom(bool cd, gaddr<const char> prefix);
uint32_t initialize_map_music(uint32_t player, uint32_t era, uint8_t introduction);
uint32_t main_menu_music();
uint32_t map_music_stop();
uint32_t game_cleanup();
uint32_t map_music_next_track();
uint32_t map_music_poll();
uint32_t interface_sound_load(gaddr<uint16_t> system);
void play_city_sound(uint32_t index);
uint32_t unit_sound_event(AudioEvent event);
uint32_t ok_click_sound_play();
uint32_t button_hover_sound_play();
CIV3_GLOBAL(sound_system, sound_system, uint16_t);
uint32_t sound_set_up(gaddr<uint16_t> system);

} // namespace civ3::game

namespace civ3::game {

uint32_t unused_playlist_initialize();
uint32_t unused_playlist_destroy();
uint32_t menu_sound_initialize();
uint32_t menu_sound_destroy();
uint32_t credits_sound_initialize();
uint32_t credits_sound_destroy();
uint32_t unit_sounds_initialize();
uint32_t unit_sounds_destroy();
uint32_t interface_sounds_initialize();
uint32_t interface_sounds_destroy();
uint32_t diplomacy_sounds_initialize();
uint32_t diplomacy_sounds_destroy();
uint32_t button_hover_sound_initialize();
uint32_t button_hover_sound_destroy();
uint32_t ok_click_sound_initialize();
uint32_t ok_click_sound_destroy();
uint32_t diplomacy_sound_initialize();
uint32_t diplomacy_sound_destroy();
uint32_t title_sound_initialize();
uint32_t title_sound_destroy();

} // namespace civ3::game
