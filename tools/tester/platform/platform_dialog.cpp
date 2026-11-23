#include "platform/dialog.h"
#include "civ3/guest/override.h"
namespace platform::dialog {
uint32_t message(rc::Cpu& c, uint32_t owner, uint32_t text, uint32_t caption, uint32_t style) {
	return civ3::platform_import(c, civ3::imports::MessageBoxA, {owner, text, caption, style});
}
bool beep(rc::Cpu& c, uint32_t kind) {
	return civ3::platform_import(c, civ3::imports::MessageBeep, {kind}) != 0;
}
} // namespace platform::dialog
