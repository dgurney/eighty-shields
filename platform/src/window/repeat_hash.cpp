// Repeat verification includes bytes the game has not read or initialized.
#include "platform/host/rounds.h"

#include <bit>
#include <cstring>

namespace platform::host::rounds {

namespace {
void (*global_ranges)(const platform::heap::Visitor&) = nullptr;
}

void set_globals(void (*enumerate)(const platform::heap::Visitor&)) { global_ranges = enumerate; }

namespace {

// Under MSan new heap blocks stay poisoned until game code writes them, so
// that the game's reads of them are reported. The hash reads them unreported.
#if defined(__clang__)
#define UNPOISONED_READS __attribute__((no_sanitize("memory")))
#else
#define UNPOISONED_READS
#endif

constexpr uint64_t k1 = 0x9E3779B185EBCA87ull, k2 = 0xC2B2AE3D27D4EB4Full, k3 = 0x165667B19E3779F9ull;

UNPOISONED_READS uint64_t word_at(const uint8_t* p) {
	uint64_t word;
	std::memcpy(&word, p, sizeof(word));
	return word;
}

UNPOISONED_READS uint64_t mix(uint64_t lane, uint64_t word) { return std::rotl(lane + word * k2, 31) * k1; }

// A block's bytes in four lanes of 8 bytes each, which run side by side: one
// chain of multiplies was most of what a dropped round cost.
UNPOISONED_READS uint64_t block_hash(const uint8_t* p, size_t size, uint64_t seed) {
	uint64_t a = seed + k1 + k2, b = seed + k2, c = seed, d = seed - k1;
	const uint8_t* const end = p + size;
	for (; end - p >= 32; p += 32) {
		a = mix(a, word_at(p));
		b = mix(b, word_at(p + 8));
		c = mix(c, word_at(p + 16));
		d = mix(d, word_at(p + 24));
	}
	uint64_t h = std::rotl(a, 1) + std::rotl(b, 7) + std::rotl(c, 12) + std::rotl(d, 18) + size;
	for (; end - p >= 8; p += 8) h = std::rotl(h ^ mix(0, word_at(p)), 27) * k1 + k3;
	for (; p < end; ++p) h = std::rotl(h ^ (*p * k3), 11) * k1;
	return h;
}

} // namespace

uint64_t digest(const void* bytes, size_t size, uint64_t seed) {
	return block_hash(static_cast<const uint8_t*>(bytes), size, seed);
}

// Hashes every byte of allocated heap blocks and the globals to detect still
// frames. Each block's hash takes its address and size too.
UNPOISONED_READS uint64_t memory_hash(uint64_t* bytes) {
	uint64_t hash = 0x27D4EB2F165667C5ull;
	const platform::heap::Visitor visit = [&](const void* block, size_t size) {
		const uint64_t at = reinterpret_cast<uintptr_t>(block);
		hash = std::rotl(hash ^ block_hash(static_cast<const uint8_t*>(block), size, at), 29) * k1 + at;
		*bytes += size;
	};
	global_ranges(visit);
	platform::heap::visit_blocks(visit);
	return hash;
}
} // namespace platform::host::rounds
