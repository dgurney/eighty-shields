// Remaster build version shown on the title screen.
#pragma once

#include <string_view>

namespace platform::version {

// Short git commit hash, or "unknown" when built without git metadata.
std::string_view commit_hash();

// Suffix appended to the title screen's version line (" (remaster <hash>)"),
// or empty in deterministic mode so golden and benchmark screen hashes stay
// stable across commits.
std::string_view title_suffix();

} // namespace platform::version
