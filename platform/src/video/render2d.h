#pragma once

#include <cstdint>
#include <span>

namespace platform::surface {

// The RGB555 rows queued by headless presents, resolved before a screen read.
void convert_waiting_rows(std::span<uint32_t> screen, uint32_t width, uint32_t height);
// A mode change cleared the screen and discarded its queued rows.
void forget_waiting_rows();

} // namespace platform::surface
