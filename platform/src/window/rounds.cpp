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

// Hashes every byte of allocated heap blocks to detect still frames; new heap
// blocks are zero-filled but kept poisoned under MSan so game-code reads still
// trigger reports.
#if defined(__clang__)
__attribute__((no_sanitize("memory")))
#endif
uint64_t memory_hash(uint64_t* bytes) {
	constexpr uint64_t k1 = 0x9E3779B185EBCA87ull, k2 = 0xC2B2AE3D27D4EB4Full;
	uint64_t hash = 0x27D4EB2F165667C5ull;
	const platform::heap::Visitor mix = [&](const void* block, size_t size) {
		auto* p = static_cast<const uint8_t*>(block);
		hash ^= reinterpret_cast<uintptr_t>(block);
		hash ^= size;
		for (size_t n = size / 8; n; --n, p += 8) {
			uint64_t word;
			std::memcpy(&word, p, sizeof(word));
			hash = std::rotl(hash ^ (word * k2), 31) * k1;
		}
		for (size_t n = size % 8; n; --n, ++p) hash = std::rotl(hash ^ (*p * k1), 11) * k2;
		*bytes += size;
	};
	global_ranges(mix);
	platform::heap::visit_blocks(mix);
	return hash;
}
} // namespace platform::host::rounds
