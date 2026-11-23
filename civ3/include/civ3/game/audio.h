// Sound preferences and the virtual bases of their three checkboxes.
#pragma once

#include "civ3/ui/controls.h"
#include "civ3/ui/scroll_bar.h"
#include "civ3/engine/drawing.h"
#include "civ3/guest/view.h"

namespace civ3 {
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
struct PreferenceVbTableLayout {
	int32_t self;
	int32_t window;
	int32_t button;
};
static_assert(sizeof(PreferenceVbTableLayout) == 12);
struct PreferenceVbTable : View<PreferenceVbTable, PreferenceVbTableLayout> {
	using View::View;
	CIV3_FIELDS(self, window, button)
};
struct PreferenceCheckPartLayout {
	uint32_t vtable;
	uint8_t pad0[0xec];
	int32_t checked;
};
static_assert(offsetof(PreferenceCheckPartLayout, checked) == 0xf0);
struct PreferenceCheckPart : View<PreferenceCheckPart, PreferenceCheckPartLayout> {
	using View::View;
	CIV3_FIELDS(vtable, checked)
};
struct PreferenceCheckBoxLayout { uint32_t vbtable; };
struct PreferenceCheckBox : View<PreferenceCheckBox, PreferenceCheckBoxLayout> {
	using View::View;
	CIV3_FIELDS(vbtable)
	Window window() const {
		const int32_t offset = PreferenceVbTable(mem, vbtable()).window();
		return Window(mem, addr + static_cast<uint32_t>(offset));
	}
	bool checked() const {
		return button().checked().get() != 0;
	}
	PreferenceCheckPart button() const {
		const int32_t offset = PreferenceVbTable(mem, vbtable()).button();
		return PreferenceCheckPart(mem, addr + static_cast<uint32_t>(offset));
	}
};
struct AudioPickerBaseLayout { uint32_t vbtable; };
struct AudioPickerBase : View<AudioPickerBase, AudioPickerBaseLayout> {
	using View::View;
	CIV3_FIELDS(vbtable)
	Window window() const {
		return Window(mem, addr + static_cast<uint32_t>(PreferenceVbTable(mem, vbtable()).button().get()));
	}
};
struct AudioPickerLayout {
	static constexpr bool partial = true;
	uint32_t vtable;
	uint8_t pad0[0x23cc];
	embed<Surface> surface;
	uint8_t pad1[0x2dbc - 0x2688];
	embed<AudioPickerBase> base;
	uint8_t pad2[0x34bc - 0x2dc0];
	uint32_t owner;
	uint32_t count;
	uint32_t unused_34c4;
	int32_t x, y, width, height;
};
static_assert(offsetof(AudioPickerLayout, surface) == 0x23d0);
static_assert(offsetof(AudioPickerLayout, base) == 0x2dbc);
static_assert(offsetof(AudioPickerLayout, owner) == 0x34bc);
static_assert(offsetof(AudioPickerLayout, x) == 0x34c8);
struct AudioPicker : View<AudioPicker, AudioPickerLayout> {
	using View::View;
	CIV3_FIELDS(vtable, surface, base, owner, count, x, y, width, height)
};
struct AudioPreferencesLayout {
	uint8_t pad0[0xec5c];
	uint8_t all;
	uint8_t effects;
	uint8_t music;
	uint8_t old_effects;
	uint8_t old_music;
	uint8_t accepted;
	uint8_t pad1[0x15c7c - 0xec62];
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
static_assert(offsetof(AudioPreferencesLayout, accepted) == 0xec61);
static_assert(offsetof(AudioPreferencesLayout, main_fraction) == 0x15c90);
static_assert(sizeof(AudioPreferencesLayout) == 0x15cb0);
struct AudioPreferences : View<AudioPreferences, AudioPreferencesLayout> {
	using View::View;
	CIV3_FIELDS(all, effects, music, old_effects, old_music, accepted, saved_effects_volume,
	            saved_music_volume, saved_main_volume, animation_speed, main_fraction, main_volume, sound_volume, music_volume)
	PreferenceCheckBox all_box() const { return PreferenceCheckBox(mem, addr + 0xd8a0); }
	PreferenceCheckBox effects_box() const { return PreferenceCheckBox(mem, addr + 0xe5c8); }
	PreferenceCheckBox music_box() const { return PreferenceCheckBox(mem, addr + 0xdf34); }
	PreferenceCheckBox box(uint32_t i) const { return PreferenceCheckBox(mem, addr + 0x1348 + i * 0x694); }
	Window window() const { return Window(mem, addr); }
	Form form() const { return Form(mem, addr); }
	Sprite background() const { return Sprite(mem, addr + 0x574); }
	Button ok_button() const { return Button(mem, addr + 0x5a0); }
	Button cancel_button() const { return Button(mem, addr + 0xc74); }
	ScrollBar main_slider() const { return ScrollBar(mem, addr + 0x148bc); }
	ScrollBar effects_slider() const { return ScrollBar(mem, addr + 0x1213c); }
	ScrollBar music_slider() const { return ScrollBar(mem, addr + 0x134fc); }
	AudioPicker speed_picker() const { return AudioPicker(mem, addr + 0xec64); }
};
} // namespace civ3
