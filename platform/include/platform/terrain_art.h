// Terrain art whose pixel indices come from the base install.
#pragma once

#include <cstdint>
#include <span>

namespace platform::terrain_art {

inline constexpr int fog_width = 1152;
inline constexpr int fog_height = 576;
std::span<const uint8_t> fog_indices();

} // namespace platform::terrain_art
