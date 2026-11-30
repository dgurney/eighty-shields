// The host owns process lifetime.
#pragma once

#include <cstdint>

namespace civ3::crt {

[[noreturn]] void exit(uint32_t status);

} // namespace civ3::crt

