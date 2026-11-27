// The golden master's optional headless prefix experiment. Unsupported host
// resources decline before branching; ordinary playback never enters it.
#pragma once

#include <string>
#include <cstddef>

namespace platform::host::autotest {
// At a completed step boundary. A child returns its suffix script; the root
// waits for its branches and exits without running game exit callbacks.
bool fork_prefix(size_t completed, std::string& suffix);
}
