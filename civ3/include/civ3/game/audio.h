#pragma once

#include "civ3/ui/controls.h"
#include "civ3/ui/check_box.h"
#include "civ3/ui/picker.h"
#include "civ3/ui/scroll_bar.h"
#include "civ3/engine/audio.h"
#include "civ3/engine/drawing.h"
#include "civ3/guest/native.h"
#include "civ3/guest/view.h"

// Sound preferences and the virtual bases of their three checkboxes.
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
struct AudioPreferences;

struct AudioPickerLayout {
	embed<Picker> control;             // 0x0000
	gaddr<AudioPreferences> owner;    // 0x34bc
	uint32_t count;                    // 0x34c0
	uint32_t unused_34c4;
	int32_t x, y, width, height;
};
struct AudioPicker : View<AudioPicker, AudioPickerLayout> {
	using View::View;
	CIV3_FIELDS(control, owner, count, x, y, width, height)
	Surface surface() const { return control().field().form().surface(); }
};

struct AudioPreferencesLayout {
	embed<Form> form;                  // 0x0000
	embed<Sprite> background;          // 0x0574
	embed<Button> ok_button;           // 0x05a0
	embed<Button> cancel_button;       // 0x0c74
	embed<CheckBox> boxes[33];         // 0x1348
	uint8_t all;
	uint8_t effects;
	uint8_t music;
	uint8_t old_effects;
	uint8_t old_music;
	uint8_t accepted;
	uint8_t pad1[2];
	embed<AudioPicker> speed_picker;   // 0xec64
	embed<ScrollBar> effects_slider;   // 0x1213c
	embed<ScrollBar> music_slider;     // 0x134fc
	embed<ScrollBar> main_slider;      // 0x148bc
	int32_t saved_effects_volume;
	int32_t saved_music_volume;
	int32_t saved_main_volume;
	int32_t animation_speed;
	uint8_t pad2[4];
	double main_fraction;
	double main_volume;
	double sound_volume;
	double music_volume;
};
// Original offsetof(AudioPreferencesLayout, boxes) + 30 * sizeof(CheckBoxLayout) == 0xd8a0.
// Original offsetof(AudioPreferencesLayout, boxes) + 31 * sizeof(CheckBoxLayout) == 0xdf34.
// Original offsetof(AudioPreferencesLayout, boxes) + 32 * sizeof(CheckBoxLayout) == 0xe5c8.
struct AudioPreferences : View<AudioPreferences, AudioPreferencesLayout> {
	using View::View;
	CIV3_FIELDS(form, background, ok_button, cancel_button, boxes,
	            all, effects, music, old_effects, old_music, accepted, speed_picker, effects_slider,
	            music_slider, main_slider, saved_effects_volume, saved_music_volume, saved_main_volume,
	            animation_speed, main_fraction, main_volume, sound_volume, music_volume)
	Window window() const { return form().window(); }
	CheckBox box(uint32_t i) const { return boxes()[i]; }
	CheckBox all_box() const { return box(30); }
	CheckBox music_box() const { return box(31); }
	CheckBox effects_box() const { return box(32); }

	// The vtable thunk receives the preferences form's surface.
	static AudioPreferences from_surface(Surface surface) {
		return civ3::containing<AudioPreferences>(surface, uint32_t{offsetof(FormLayout, surface)});
	}
};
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
