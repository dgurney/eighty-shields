// Optional force-feedback device support. An unavailable device is null.
#pragma once

#include <cstdint>

#include "platform/context.h"

namespace platform::feedback {
uint32_t create_device(rc::Cpu& c, uint32_t instance, uint32_t window);
} // namespace platform::feedback
