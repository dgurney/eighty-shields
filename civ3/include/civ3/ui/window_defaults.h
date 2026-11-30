// The controls' metrics and press settings that the interface's styles set.
#pragma once

#include "civ3/engine/window_defaults.h"
#include "civ3/guest/override.h"
#include "civ3/guest/view.h"

namespace civ3 {

struct WindowMetrics {
	uint32_t before_title_height[3];
	int32_t title_height;
	uint32_t after_title_height[3];
	CIV3_FIELDS(before_title_height, title_height, after_title_height)
};
static_assert(offsetof(WindowMetrics, title_height) == 0xc);
static_assert(sizeof(WindowMetrics) == 0x1c);

struct ControlSettings {
	int32_t setting_5fc, setting_600, setting_604, setting_608;
	uint32_t min_press;
	CIV3_FIELDS(setting_5fc, setting_600, setting_604, setting_608, min_press)
};
static_assert(offsetof(ControlSettings, setting_608) == 0xc);
static_assert(offsetof(ControlSettings, min_press) == 0x10);
static_assert(sizeof(ControlSettings) == 0x14);

struct ControlSettingDefaults {
	int32_t setting_60c, setting_610;
	CIV3_FIELDS(setting_60c, setting_610)
};
static_assert(offsetof(ControlSettingDefaults, setting_610) == 4);
static_assert(sizeof(ControlSettingDefaults) == 8);

} // namespace civ3
