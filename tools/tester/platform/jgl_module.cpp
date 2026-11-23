// The platform's own module (platform::module::game) in the tester, for
// jgl.dll's Init: GetModuleHandleA(NULL) of jgl's import table, as the
// original asks it.
#include "civ3/guest/jgl_override.h"
#include "platform/module.h"

namespace platform::module {

Handle game(rc::Cpu& c) { return civ3::call_import(c, jgl::imports::GetModuleHandleA, {0}); }

uint32_t file_name(rc::Cpu& c, Handle handle, uint32_t buffer, uint32_t size) {
	return civ3::platform_import(c, jgl::imports::GetModuleFileNameA, {handle, buffer, size});
}

} // namespace platform::module
