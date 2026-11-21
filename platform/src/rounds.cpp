// What the platform sees of a round of a loop that redraws
// (platform/host/rounds.h), and the repeat check's hash of guest memory.

#include "platform/host/rounds.h"

#include "rc/runtime.h"

#include <SDL3/SDL.h>

#include <atomic>
#include <bit>
#include <cstring>
#include <string_view>

namespace platform::host::rounds {

namespace {

// The calling thread's round so far, and the token and esp of its last take.
struct Round {
	platform::rounds::Seen seen;
	uint32_t token = 0, esp = 0;
	uint64_t guest_runs = 0;
};
thread_local Round t_round;

std::atomic<uint64_t> g_guest_runs{0}, g_effects{0};
std::atomic<const char*> g_last_effect{""};
std::atomic<bool> g_sleeping{false};

} // namespace

void reading(uint32_t ms) {
	platform::rounds::Seen& s = t_round.seen;
	if (s.readings++ == 0) s.first = ms;
	s.last = ms;
}

void untimed_reading() { t_round.seen.untimed = true; }

void guest_ran() {
	g_guest_runs.fetch_add(1, std::memory_order_seq_cst);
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

platform::rounds::Seen take(uint32_t token, uint32_t esp) {
	Round& r = t_round;
	platform::rounds::Seen out = r.seen;
	const uint64_t runs = g_guest_runs.load(std::memory_order_relaxed);
	out.same_loop = r.token == token && r.esp == esp;
	out.guest_ran = runs != r.guest_runs;
	r.seen = {};
	r.token = token;
	r.esp = esp;
	r.guest_runs = runs;
	return out;
}

void sleeping(bool on) { g_sleeping.store(on, std::memory_order_seq_cst); }

bool guest_ran_since_take() { return g_guest_runs.load(std::memory_order_seq_cst) != t_round.guest_runs; }

// Every committed page of every region of the guest's address space: the
// modules' images (code and data), the heaps, VirtualAlloc's and the mapped
// files' views, the TEBs and the PEB, and the stacks, but the calling thread's
// below `esp`, whose bytes are the callees' of the round and dead. The host's
// call thunks are no guest memory. Hashed eight bytes at a time with a
// multiply-rotate round of XXH64's, which a changed byte anywhere changes;
// the golden master's FNV-1a goes a byte at a time, eight times slower over
// the hundreds of MiB this covers.
uint64_t memory_hash(uint32_t esp, uint64_t* bytes) {
	constexpr uint64_t k1 = 0x9E3779B185EBCA87ull, k2 = 0xC2B2AE3D27D4EB4Full;
	uint64_t h = 0x27D4EB2F165667C5ull;
	const uint8_t* mem = rc::mem();
	const auto mix = [&](uint32_t from, uint32_t to) {
		const uint8_t* p = mem + from;
		for (uint32_t n = (to - from) / 8; n; --n, p += 8) {
			uint64_t w;
			std::memcpy(&w, p, 8);
			h = std::rotl(h ^ (w * k2), 31) * k1;
		}
		for (const uint8_t* end = mem + to; p < end; ++p) h = std::rotl(h ^ (*p * k1), 11) * k2;
		h ^= from; // where a run starts, so that runs that move apart change it
		if (bytes) *bytes += to - from;
	};
	for (const rc::VmRegion& r : rc::vm_regions()) {
		if (std::string_view(r.tag) == "thunks") continue;
		const uint64_t end = uint64_t{r.base} + r.size;
		uint32_t from = r.base;
		if (esp >= r.base && esp < end) from = esp;
		for (uint64_t page = from & ~0xFFFull; page < end; page += 0x1000) {
			const uint32_t at = static_cast<uint32_t>(page);
			if (!rc::vm_is_committed(at, 0x1000)) continue;
			mix(std::max(at, from), at + 0x1000);
		}
	}
	return h;
}

} // namespace platform::host::rounds
