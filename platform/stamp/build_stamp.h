// The build's two stamps, which change with almost every commit. Only
// build_stamp.cpp sees the headers that hold them, so no other object of a
// build changes when only they do.
#pragma once

#include <string_view>

namespace platform::build_stamp {

// Short git commit hash of the source tree (cmake/BuildVersion.cmake), or "unknown".
std::string_view commit_hash();
// Source inputs key (cmake/BuildIdentity.cmake), or "unknown" where it could not be taken.
std::string_view inputs_key();

} // namespace platform::build_stamp
