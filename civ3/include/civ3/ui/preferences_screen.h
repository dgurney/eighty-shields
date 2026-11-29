// The preferences screen (civ3/ui/screens/preferences_screen.cpp): the
// form that the main screen's Preferences opens, and its animation speed
// picker.
#pragma once

#include "civ3/engine/drawing.h"
#include "civ3/guest/native.h"
#include "civ3/guest/view.h"
#include "civ3/ui/check_box.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/picker.h"
#include "civ3/ui/scroll_bar.h"

namespace civ3 {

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
} // namespace civ3

namespace civ3::ui {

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

} // namespace civ3::ui
