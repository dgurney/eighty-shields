// The platform's own module (platform::module::game) in the tester, for
// jgl.dll's Init: GetModuleHandleA(NULL) of jgl's import table, as the
// original asks it.
#include "jgl/override.h"
#include "platform/module.h"

namespace platform::module {

Handle game(rc::Cpu& c) { return civ3::call_import(c, jgl::imports::GetModuleHandleA, {0}); }

} // namespace platform::module
