#include "platform/dialog.h"
#include "civ3/guest/override.h"
namespace platform::dialog {
uint32_t message(rc::Cpu& c, uint32_t owner, const char* text, const char* caption, uint32_t style) {
	return civ3::platform_import(c, civ3::imports::MessageBoxA, {owner, civ3::to_platform(civ3::pointer_from_host<const char>(c, text)),
	                           civ3::to_platform(civ3::pointer_from_host<const char>(c, caption)), style});
}
bool beep(rc::Cpu& c, uint32_t kind) {
	return civ3::platform_import(c, civ3::imports::MessageBeep, {kind}) != 0;
}
} // namespace platform::dialog
