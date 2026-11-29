// The controls' metrics and press settings that the interface's styles set.
#pragma once

#include "civ3/engine/window_defaults.h"
#include "civ3/guest/override.h"
#include "civ3/guest/view.h"

namespace civ3 {

struct WindowMetricsLayout {
	uint32_t before_title_height[3];
	int32_t title_height;
	uint32_t after_title_height[3];
};
static_assert(offsetof(WindowMetricsLayout, title_height) == 0xc);
static_assert(sizeof(WindowMetricsLayout) == 0x1c);
struct WindowMetrics : View<WindowMetrics, WindowMetricsLayout> {
	using View::View;
	CIV3_FIELDS(before_title_height, title_height, after_title_height)
};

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

} // namespace civ3
