#pragma once

#include "rust/cxx.h"

namespace platform::io_bridge {

void io_effect(rust::Slice<const uint8_t> operation);

} // namespace platform::io_bridge
