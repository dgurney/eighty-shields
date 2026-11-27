// Bridges for remaining guest callers; the host library owns the locks
// and static lifetimes. There is no guest lock or onexit table to start up.
#include "civ3/crt/host.h"
#include "civ3/guest/override.h"
#include "platform/lifetime.h"

#include <array>
#include <mutex>

namespace {

// CRT internal locks use 1..27; _iob's twenty streams use 28..47
// (_lock_file, 0x0065119a). Other streams have their own critical section.
std::array<std::recursive_mutex, 48> locks;

} // namespace

uint32_t civ3::crt::_lock(uint32_t index) {
	locks[index].lock();
	return 0;
}

uint32_t civ3::crt::_unlock(uint32_t index) {
	locks[index].unlock();
	return 0;
}

void civ3::crt::exit(uint32_t status) { platform::lifetime::exit(status); }

