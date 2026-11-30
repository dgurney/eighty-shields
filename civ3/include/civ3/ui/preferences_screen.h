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

struct AudioPicker : Picker {
	Vtable class_vtable() const override;
	uint32_t open_choices() override;
	void choice_changed() override;
	AudioPreferences* owner;    // 0x34bc
	uint32_t count;                    // 0x34c0
	uint32_t unused_34c4;
	int32_t x, y, width, height;
	CIV3_FIELDS(owner, count, x, y, width, height)
	Surface* surface() { return &field; }
};

struct AudioPreferences : Form {
	Vtable class_vtable() const override;
	Vtable surface_class() const override;
	void delete_instance(uint32_t) override;
	uint32_t is_running_modal() override;
	uint32_t invoke_button(int32_t) override;
	uint32_t scroll_tracked(int32_t, int32_t) override;
	uint32_t scroll_moved(int32_t, int32_t) override;
	uint32_t close() override;
	uint32_t key_down(uint32_t, int32_t) override;
	void paint() override;
	void delete_owned(uint32_t) override;
	Sprite background;          // 0x0574
	Button ok_button;           // 0x05a0
	Button cancel_button;       // 0x0c74
	CheckBox boxes[33];         // 0x1348
	uint8_t all;
	uint8_t effects;
	uint8_t music;
	uint8_t old_effects;
	uint8_t old_music;
	uint8_t accepted;
	uint8_t pad1[2];
	AudioPicker speed_picker;   // 0xec64
	ScrollBar effects_slider;   // 0x1213c
	ScrollBar music_slider;     // 0x134fc
	ScrollBar main_slider;      // 0x148bc
	int32_t saved_effects_volume;
	int32_t saved_music_volume;
	int32_t saved_main_volume;
	int32_t animation_speed;
	uint8_t pad2[4];
	Float<double> main_fraction;
	Float<double> main_volume;
	Float<double> sound_volume;
	Float<double> music_volume;
	CIV3_FIELDS(background, ok_button, cancel_button, boxes,
	            all, effects, music, old_effects, old_music, accepted, speed_picker, effects_slider,
	            music_slider, main_slider, saved_effects_volume, saved_music_volume, saved_main_volume,
	            animation_speed, main_fraction, main_volume, sound_volume, music_volume)
	Window* window() { return this; }
	CheckBox* box(uint32_t i) { return &boxes[static_cast<int32_t>(i)]; }
	CheckBox* all_box() { return box(30); }
	CheckBox* music_box() { return box(31); }
	CheckBox* effects_box() { return box(32); }

	// The vtable thunk receives the preferences form's surface.
	static AudioPreferences* from_surface(Surface* surface) { return static_cast<AudioPreferences*>(Form::from_surface(surface)); }
};
// Original offsetof(AudioPreferences, boxes) + 30 * sizeof(CheckBox) == 0xd8a0.
// Original offsetof(AudioPreferences, boxes) + 31 * sizeof(CheckBox) == 0xdf34.
// Original offsetof(AudioPreferences, boxes) + 32 * sizeof(CheckBox) == 0xe5c8.

} // namespace civ3

namespace civ3::ui {

uint32_t preferences_poll(civ3::AudioPreferences* prefs);
uint32_t preferences_effects(AudioPreferences* prefs, uint32_t enabled, bool update_all);
uint32_t preferences_music(AudioPreferences* prefs, uint32_t enabled, bool update_all);
uint32_t preferences_close(civ3::AudioPreferences* prefs);
void preferences_run(civ3::AudioPreferences* prefs);
uint32_t preferences_scrolled(AudioPreferences* prefs, uint32_t id, int32_t position);
uint32_t preferences_speed_open(civ3::AudioPicker* picker);
uint32_t preferences_speed_picked(civ3::AudioPicker* picker);
uint32_t preferences_command(civ3::AudioPreferences* prefs, int32_t command);
uint32_t preferences_key(civ3::AudioPreferences* prefs, uint32_t unused_arg_0, uint32_t key);
civ3::AudioPreferences* preferences_construct(civ3::AudioPreferences* prefs);
uint32_t preferences_destruct(civ3::AudioPreferences* prefs);
AudioPreferences* preferences_delete(AudioPreferences* prefs, uint32_t flags);
AudioPreferences* preferences_delete_from_surface(Surface* surface, uint32_t flags);
uint32_t preferences_paint(civ3::AudioPreferences* prefs);

} // namespace civ3::ui
