// The platform's display (platform/display.h) in the tester, for jgl.dll's
// display modes and global palette: each call is the call of jgl's import
// stub that the original makes where it stands, with the same arguments, so
// that the hand-written function and its original get the same answers and
// leave the same call log.
#include "civ3/guest/jgl_override.h"
#include "platform/display.h"

namespace platform::display {

bool describe(rc::Cpu& c, uint32_t index, uint32_t record) {
	return civ3::call_import(c, jgl::imports::EnumDisplaySettingsA, {0, index, record}) != 0;
}

int32_t change(rc::Cpu& c, uint32_t record, uint32_t flags) {
	return static_cast<int32_t>(civ3::call_import(c, jgl::imports::ChangeDisplaySettingsA, {record, flags}));
}

uint32_t make_palette(rc::Cpu& c, uint32_t logpalette) {
	return civ3::call_import(c, jgl::imports::CreatePalette, {logpalette});
}

uint32_t animate_palette(rc::Cpu& c, uint32_t palette, uint32_t first, uint32_t count, uint32_t entries) {
	return civ3::platform_import(c, jgl::imports::AnimatePalette, {palette, first, count, entries});
}

bool delete_palette(rc::Cpu& c, uint32_t palette) {
	return civ3::call_import(c, jgl::imports::DeleteObject, {palette}) != 0;
}

} // namespace platform::display
