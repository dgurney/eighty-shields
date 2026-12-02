// Terrain art whose pixel indices come from the base install.
#pragma once

#include <cstdint>
#include <span>

namespace platform::terrain_art {

std::span<const uint8_t> fog_indices();

} // namespace platform::terrain_art
