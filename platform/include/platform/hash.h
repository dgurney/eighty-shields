#pragma once

#include <cstddef>
#include <cstdint>

namespace platform {
inline constexpr uint64_t fnv_basis = 0xcbf29ce484222325ULL;
inline uint64_t fnv1a64(const void* data, size_t size, uint64_t hash = fnv_basis) {
	const auto* bytes = static_cast<const uint8_t*>(data);
	for (size_t i = 0; i < size; ++i) hash = (hash ^ bytes[i]) * 0x100000001b3ULL;
	return hash;
}
} // namespace platform
