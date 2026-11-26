// The drawing defaults copied when a Window is constructed or reset.
#pragma once
#include "civ3/guest/override.h"
#include "civ3/guest/view.h"
namespace civ3 {
struct WindowResourceDefaultsLayout {
	gaddr<struct Sprite> background_sprite;
	gaddr<struct DrawingFont> title_font;
	uint32_t title_color, frame_dark;
};
static_assert(offsetof(WindowResourceDefaultsLayout, title_font) == 4);
static_assert(offsetof(WindowResourceDefaultsLayout, frame_dark) == 12);
static_assert(sizeof(WindowResourceDefaultsLayout) == 16);
struct WindowResourceDefaults : View<WindowResourceDefaults, WindowResourceDefaultsLayout> {
	using View::View;
	CIV3_FIELDS(background_sprite, title_font, title_color, frame_dark)
};
struct WindowFrameDefaultsLayout {
	uint32_t background_color;
	int32_t title_height;
	int32_t title_colors[3];
	int32_t border;
	int32_t bottom_border;
	uint32_t frame_light;
	int32_t margin;
};
static_assert(offsetof(WindowFrameDefaultsLayout, title_height) == 4);
static_assert(offsetof(WindowFrameDefaultsLayout, title_colors) == 8);
static_assert(offsetof(WindowFrameDefaultsLayout, border) == 0x14);
static_assert(offsetof(WindowFrameDefaultsLayout, bottom_border) == 0x18);
static_assert(offsetof(WindowFrameDefaultsLayout, frame_light) == 0x1c);
static_assert(offsetof(WindowFrameDefaultsLayout, margin) == 0x20);
static_assert(sizeof(WindowFrameDefaultsLayout) == 0x24);
struct WindowFrameDefaults : View<WindowFrameDefaults, WindowFrameDefaultsLayout> {
	using View::View;
	CIV3_FIELDS(background_color, title_height, title_colors, border, bottom_border, frame_light, margin)
};

struct WindowMetricsLayout {
	static constexpr bool partial = true;
	uint32_t before_title_height[3];
	int32_t title_height;
};
static_assert(offsetof(WindowMetricsLayout, title_height) == 0xc);
struct WindowMetrics : View<WindowMetrics, WindowMetricsLayout> {
	using View::View;
	CIV3_FIELDS(title_height)
};

CIV3_GLOBAL(the_window_resources, window_resource_defaults, WindowResourceDefaults);
CIV3_GLOBAL_INIT(the_window_frame_defaults, window_frame_settings, WindowFrameDefaults,
                 {247, 24, {-1, 1, 1}, 8, -1, 7, 2});
CIV3_GLOBAL(the_window_metrics, control_metrics, WindowMetrics);

struct ControlSettingsLayout {
	int32_t setting_5fc, setting_600, setting_604, setting_608;
	uint32_t min_press;
};
static_assert(offsetof(ControlSettingsLayout, setting_608) == 0xc);
static_assert(offsetof(ControlSettingsLayout, min_press) == 0x10);
static_assert(sizeof(ControlSettingsLayout) == 0x14);

struct ControlSettings : View<ControlSettings, ControlSettingsLayout> {
	using View::View;
	CIV3_FIELDS(setting_5fc, setting_600, setting_604, setting_608, min_press)
};

struct ControlSettingDefaultsLayout {
	int32_t setting_60c, setting_610;
};
static_assert(offsetof(ControlSettingDefaultsLayout, setting_610) == 4);
static_assert(sizeof(ControlSettingDefaultsLayout) == 8);

struct ControlSettingDefaults : View<ControlSettingDefaults, ControlSettingDefaultsLayout> {
	using View::View;
	CIV3_FIELDS(setting_60c, setting_610)
};

CIV3_GLOBAL_INIT(the_control_settings, control_settings, ControlSettings, {247, 7, 248, 2, 125});
CIV3_GLOBAL(the_control_setting_defaults, control_setting_defaults, ControlSettingDefaults);
} // namespace civ3
