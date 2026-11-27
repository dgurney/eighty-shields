// The tester substitutes the original entry points for platform bridges.
#include "civ3/guest/jgl_override.h"
#include "platform/lifetime.h"

#include <cstdlib>

namespace platform::lifetime {

void start() { std::abort(); }
int on_exit(Destructor) { std::abort(); }
void terminate(rc::Cpu& c, uint32_t status) { civ3::platform_import(c, jgl::imports::ExitProcess, {status}); }
void exit(uint32_t) { std::abort(); }

} // namespace platform::lifetime
