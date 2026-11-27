// Optional force-feedback device support. An unavailable device is null.
#pragma once

#include <cstdint>

namespace platform::feedback {
uint32_t create_device(uint32_t instance, uint32_t window);
} // namespace platform::feedback
