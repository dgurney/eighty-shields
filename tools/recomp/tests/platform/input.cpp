#include "civ3/override.h"
#include "platform/input.h"

namespace platform::input {
uint32_t asynchronous_key_state(rc::Cpu& c, uint32_t key) {
	return civ3::call_import(c, civ3::imports::GetAsyncKeyState, {key});
}
uint32_t virtual_key(rc::Cpu& c, uint32_t code, uint32_t type) {
	return civ3::call_import(c, civ3::imports::MapVirtualKeyA, {code, type});
}
uint32_t metric(rc::Cpu& c, uint32_t index) {
	return civ3::call_import(c, civ3::imports::GetSystemMetrics, {index});
}
uint32_t foreground_window(rc::Cpu& c) {
	return civ3::call_import(c, civ3::imports::GetForegroundWindow);
}
bool confine_cursor(rc::Cpu& c, uint32_t rectangle) {
	return civ3::call_import(c, civ3::imports::ClipCursor, {rectangle}) != 0;
}
int32_t show_cursor(rc::Cpu& c, bool visible) {
	return static_cast<int32_t>(civ3::call_import(c, civ3::imports::ShowCursor, {visible ? 1u : 0u}));
}
} // namespace platform::input
