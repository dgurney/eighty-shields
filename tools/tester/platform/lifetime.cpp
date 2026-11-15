// The tester substitutes the original entry points for platform bridges.
#include "platform/lifetime.h"

#include <cstdlib>

namespace platform::lifetime {

void start() { std::abort(); }
int on_exit(uint32_t) { std::abort(); }
void exit(uint32_t) { std::abort(); }

} // namespace platform::lifetime
