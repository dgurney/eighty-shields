// The host owns process lifetime.
#pragma once

#include "civ3/guest/code.h"

namespace civ3::crt {

[[noreturn]] void exit(uint32_t status);

} // namespace civ3::crt

