// Bridges for remaining guest callers; the host library owns the locks
// and static lifetimes. There is no guest lock or onexit table to start up.
#include "civ3/guest/override.h"
#include "platform/lifetime.h"

#include <array>
#include <mutex>

namespace {

// CRT internal locks use 1..27; _iob's twenty streams use 28..47
// (_lock_file, 0x0065119a). Other streams have their own critical section.
std::array<std::recursive_mutex, 48> locks;

} // namespace

CIV3_CDECL(_lock) {
	locks[A(0)].lock();
	return 0;
}

CIV3_CDECL(_unlock) {
	locks[A(0)].unlock();
	return 0;
}

CIV3_CDECL(atexit) { return static_cast<uint32_t>(platform::lifetime::on_exit(A(0))); }

CIV3_CDECL(exit) { platform::lifetime::exit(A(0)); }
