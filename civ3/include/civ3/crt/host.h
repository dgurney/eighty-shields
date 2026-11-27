// The host owns process lifetime and the CRT's internal locks.
#pragma once

#include "civ3/guest/code.h"

namespace civ3::crt {

[[noreturn]] void exit(uint32_t status);
uint32_t _lock(uint32_t index);
uint32_t _unlock(uint32_t index);

} // namespace civ3::crt

