// Per-round observation for frame_wait and heap/global hashing for the repeat check.

#include "platform/host/rounds.h"

#include <SDL3/SDL.h>

#include <atomic>
#include <bit>
#include <cstring>
#include <string_view>

namespace platform::host::rounds {

namespace {

// The calling thread's round so far, and the token and invocation of its
// last take.
struct Round {
	platform::rounds::Seen seen;
	uint32_t token = 0;
	uint64_t invocation = 0;
	uint64_t game_code_runs = 0;
};
thread_local Round t_round;

std::atomic<uint64_t> g_game_code_runs{0}, g_effects{0};
std::atomic<const char*> g_last_effect{""};
std::atomic<bool> g_sleeping{false};

} // namespace

void reading(uint32_t ms) {
	platform::rounds::Seen& s = t_round.seen;
	if (s.readings++ == 0) s.first = ms;
	s.last = ms;
}

void untimed_reading() { t_round.seen.untimed = true; }

void game_code_ran() {
	g_game_code_runs.fetch_add(1, std::memory_order_seq_cst);
	// A timer's callback on its own thread while the main thread sleeps in a
	// frame_wait: the round after it must see what the callback wrote now, as
	// the original's next round would.
	if (g_sleeping.load(std::memory_order_seq_cst)) {
		SDL_Event ev{};
		ev.type = SDL_EVENT_USER;
		SDL_PushEvent(&ev);
	}
}

void effect(const char* what) {
	g_last_effect.store(what, std::memory_order_relaxed);
	g_effects.fetch_add(1, std::memory_order_relaxed);
}
uint64_t effects() { return g_effects.load(std::memory_order_relaxed); }
const char* last_effect() { return g_last_effect.load(std::memory_order_relaxed); }

platform::rounds::Seen take(uint32_t token, uint64_t invocation) {
	Round& r = t_round;
	platform::rounds::Seen out = r.seen;
	const uint64_t runs = g_game_code_runs.load(std::memory_order_relaxed);
	out.same_loop = r.token == token && r.invocation == invocation;
	out.game_code_ran = runs != r.game_code_runs;
	r.seen = {};
	r.token = token;
	r.invocation = invocation;
	r.game_code_runs = runs;
	return out;
}

void sleeping(bool on) { g_sleeping.store(on, std::memory_order_seq_cst); }

bool game_code_ran_since_take() { return g_game_code_runs.load(std::memory_order_seq_cst) != t_round.game_code_runs; }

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
