// Sound preferences and the virtual bases of their three checkboxes.
#pragma once

#include "civ3/ui/controls.h"
#include "civ3/ui/check_box.h"
#include "civ3/ui/picker.h"
#include "civ3/ui/scroll_bar.h"
#include "civ3/engine/audio.h"
#include "civ3/engine/drawing.h"
#include "civ3/guest/native.h"
#include "civ3/guest/view.h"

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
// Original AudioPickerLayout.owner = 0x34bc.
// Original AudioPickerLayout.x = 0x34c8.
// Original AudioPickerLayout size = 0x34d8.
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
// Original AudioPreferencesLayout.background = 0x574.
// Original AudioPreferencesLayout.ok_button = 0x5a0.
// Original AudioPreferencesLayout.cancel_button = 0xc74.
// Original AudioPreferencesLayout.boxes = 0x1348.
// Original offsetof(AudioPreferencesLayout, boxes) + 30 * sizeof(CheckBoxLayout) == 0xd8a0.
// Original offsetof(AudioPreferencesLayout, boxes) + 31 * sizeof(CheckBoxLayout) == 0xdf34.
// Original offsetof(AudioPreferencesLayout, boxes) + 32 * sizeof(CheckBoxLayout) == 0xe5c8.
// Original AudioPreferencesLayout.accepted = 0xec61.
// Original AudioPreferencesLayout.speed_picker = 0xec64.
// Original AudioPreferencesLayout.effects_slider = 0x1213c.
// Original AudioPreferencesLayout.music_slider = 0x134fc.
// Original AudioPreferencesLayout.main_slider = 0x148bc.
// Original AudioPreferencesLayout.saved_effects_volume = 0x15c7c.
// Original AudioPreferencesLayout.main_fraction = 0x15c90.
// Original AudioPreferencesLayout size = 0x15cb0.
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
	static AudioPreferences from_surface(rc::Cpu&, Surface surface) {
		return civ3::containing<AudioPreferences>(surface, uint32_t{offsetof(FormLayout, surface)});
	}
};
namespace game {
uint32_t play_sound_effect(rc::Cpu& c, uint32_t effect);
} // namespace game

} // namespace civ3

CIV3_NATIVE(cdecl, civ3::game::play_sound_effect, play_sound_effect);
