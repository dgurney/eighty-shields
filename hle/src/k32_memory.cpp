// KERNEL32: heaps, virtual memory, global memory and TLS.
//
// Guest heaps are TLSF allocators over pools of guest address space that grow
// geometrically. Each block carries a small header with the size the guest
// asked for, so HeapSize/_msize report exactly what Windows would.

#include "hle/autotest.h"
#include "hle/hle.h"
#include "platform/heap.h"

#include <tlsf.h>

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <memory>
#include <mutex>

namespace hle {

namespace {

// Pools double from kFirstPool up to kMaxPool, which keeps their number small
// without leaving large reservations unused when address space runs short.
constexpr uint64_t kFirstPool = 16 << 20;
constexpr uint64_t kMaxPool = 256 << 20;
// Requests this large can never fit the guest's dynamic address range;
// Windows fails them, and rejecting them early keeps the arithmetic in range.
constexpr uint32_t kMaxRequest = 0x7FF00000;
constexpr uint32_t kHeader = 8;         // [requested size][magic]
constexpr uint32_t kMagic = 0x48454150; // 'HEAP'

struct Heap {
	std::mutex lock;
	tlsf_t tlsf = nullptr;
	std::vector<std::pair<uint32_t, uint32_t>> regions; // base, size
	uint32_t handle = 0;

	bool grow(uint32_t min_bytes) {
		// TLSF rounds a request up to its size class (by up to 1/32) before
		// looking for a free block, so the pool needs that much more.
		const uint64_t need = uint64_t{min_bytes} + min_bytes / 16 + tlsf_size() + tlsf_pool_overhead() + 0x10000;
		const uint64_t step = regions.empty() ? kFirstPool : std::min(2 * uint64_t{regions.back().second}, kMaxPool);
		// A full step, or when that no longer fits, just what this request needs.
		for (const uint64_t size : {std::max(step, need), need}) {
			if (size > kMaxRequest) return false;
			const uint32_t base = rc::vm_reserve(0, static_cast<uint32_t>(size), "heap");
			if (!base) {
				if (size == need) return false;
				continue;
			}
			rc::vm_commit(base, static_cast<uint32_t>(size)); // pages are only backed once touched
			regions.emplace_back(base, static_cast<uint32_t>(size));
			if (!tlsf) {
				tlsf = tlsf_create_with_pool(rc::mem() + base, size);
			} else {
				tlsf_add_pool(tlsf, rc::mem() + base, size);
			}
			return tlsf != nullptr;
		}
		return false;
	}

	uint32_t alloc(uint32_t size, bool zero) {
		if (size > kMaxRequest) return 0;
		std::lock_guard lk(lock);
		void* p = tlsf ? tlsf_memalign(tlsf, 16, size + kHeader) : nullptr;
		if (!p) {
			if (!grow(size + kHeader)) return 0;
			p = tlsf_memalign(tlsf, 16, size + kHeader);
			if (!p) return 0;
		}
		const uint32_t a = static_cast<uint32_t>(static_cast<uint8_t*>(p) - rc::mem());
		wr32(a, size);
		wr32(a + 4, kMagic);
		if (zero) std::memset(rc::mem() + a + kHeader, 0, size);
		return a + kHeader;
	}

	bool owns(uint32_t a) {
		if (a < kHeader || rd32(a - 4) != kMagic) return false;
		for (auto [base, size] : regions)
			if (a >= base && a - base < size) return true;
		return false;
	}

	void free(uint32_t a) {
		std::lock_guard lk(lock);
		wr32(a - 4, 0);
		tlsf_free(tlsf, rc::mem() + a - kHeader);
	}

	uint32_t size_of(uint32_t a) { return rd32(a - kHeader); }
};

std::mutex g_heaps_lock;
std::map<uint32_t, std::unique_ptr<Heap>> g_heaps;
uint32_t g_next_heap = 0x00150000;
Heap* g_internal = nullptr;

Heap* heap_of(uint32_t h) {
	std::lock_guard lk(g_heaps_lock);
	auto it = g_heaps.find(h);
	return it == g_heaps.end() ? nullptr : it->second.get();
}

uint32_t heap_create() {
	auto h = std::make_unique<Heap>();
	std::lock_guard lk(g_heaps_lock);
	h->handle = g_next_heap;
	g_next_heap += 0x10000;
	const uint32_t id = h->handle;
	g_heaps[id] = std::move(h);
	return id;
}

Heap* internal_heap() {
	static std::once_flag once;
	std::call_once(once, [] { g_internal = heap_of(heap_create()); });
	return g_internal;
}

constexpr uint32_t HEAP_ZERO_MEMORY = 0x8;
constexpr uint32_t HEAP_REALLOC_IN_PLACE_ONLY = 0x10;

// With CIV3R_VALUE_COVERAGE, the blocks and regions handed out here, by
// address: their size, the return address of the guest's call (0 for the
// HLE's own) and what handed them out, for write_allocations.
struct Tracked {
	uint32_t size, caller;
	const char* kind;
	uint64_t generation;
};
const bool g_track = std::getenv("CIV3R_VALUE_COVERAGE") != nullptr || std::getenv("CIV3R_RANGES") != nullptr;
std::mutex g_tracked_lock;
std::map<uint32_t, Tracked> g_tracked;
uint64_t g_generation = 0;
std::atomic<uint64_t> g_allocation_revision{0};

void track(uint32_t a, uint32_t size, uint32_t caller, const char* kind) {
	if (!g_track || !a) return;
	std::lock_guard lk(g_tracked_lock);
	const auto old = g_tracked.find(a);
	const uint64_t generation = old == g_tracked.end() ? ++g_generation : old->second.generation;
	const bool changed = old == g_tracked.end() || old->second.size != size;
	g_tracked[a] = {size, caller, kind, generation};
	if (changed) g_allocation_revision.fetch_add(1, std::memory_order_release);
}
void untrack(uint32_t a) {
	if (!g_track) return;
	std::lock_guard lk(g_tracked_lock);
	if (g_tracked.erase(a)) g_allocation_revision.fetch_add(1, std::memory_order_release);
}

void untrack_region(uint32_t address, uint32_t size) {
	if (!g_track) return;
	std::lock_guard lk(g_tracked_lock);
	const auto first = g_tracked.lower_bound(address);
	const uint64_t end = uint64_t{address} + size;
	const auto last = end > UINT32_MAX ? g_tracked.end() : g_tracked.lower_bound(static_cast<uint32_t>(end));
	if (first != last) {
		g_tracked.erase(first, last);
		g_allocation_revision.fetch_add(1, std::memory_order_release);
	}
}

} // namespace

void autotest::write_allocations(std::FILE* f) {
	std::lock_guard lk(g_tracked_lock);
	for (const auto& [a, t] : g_tracked) std::fprintf(f, "%08x %x %08x %s\n", a, t.size, t.caller, t.kind);
}

autotest::Allocation autotest::allocation_at(uint32_t address) {
	if (!g_track) return {};
	std::lock_guard lk(g_tracked_lock);
	auto it = g_tracked.upper_bound(address);
	if (it == g_tracked.begin()) return {};
	--it;
	const Tracked& t = it->second;
	// Commits can overlap within a VirtualAlloc reservation. The heap's
	// disjoint blocks have exact lifetimes; do not infer one for a commit.
	if (std::strcmp(t.kind, "VirtualAlloc") == 0 || address - it->first >= std::max(t.size, 1u)) return {};
	return {it->first, t.size, t.generation};
}

bool autotest::allocation_alive(Allocation allocation, uint32_t address, uint32_t size) {
	std::lock_guard lk(g_tracked_lock);
	const auto it = g_tracked.find(allocation.address);
	return it != g_tracked.end() && it->second.generation == allocation.generation
		&& address >= allocation.address && uint64_t{address} + size <= uint64_t{allocation.address} + it->second.size;
}

uint64_t autotest::allocation_revision() { return g_allocation_revision.load(std::memory_order_acquire); }

uint32_t galloc(uint32_t size, bool zero) {
	const uint32_t a = internal_heap()->alloc(size, zero);
	if (!a) rc::fatal("HLE heap exhausted (allocating %u bytes)", size);
	track(a, size, 0, "hle");
	return a;
}
void gfree(uint32_t a) {
	if (!a) return;
	untrack(a);
	internal_heap()->free(a);
}
uint32_t gsize(uint32_t a) { return internal_heap()->size_of(a); }

std::vector<HeapStats> heap_stats() {
	std::vector<HeapStats> out;
	std::lock_guard lk(g_heaps_lock);
	for (const auto& [handle, h] : g_heaps) {
		HeapStats st{handle, h.get() == g_internal, 0, 0, 0, 0, 0, 0};
		std::lock_guard hk(h->lock);
		if (!h->tlsf) continue;
		for (size_t i = 0; i < h->regions.size(); ++i) {
			st.reserved += h->regions[i].second;
			// The first pool follows the allocator's control structure.
			void* pool = i == 0 ? tlsf_get_pool(h->tlsf) : rc::mem() + h->regions[i].first;
			tlsf_walk_pool(pool, [](void*, size_t size, int used, void* user) {
				auto& s = *static_cast<HeapStats*>(user);
				if (used) {
					s.used += size;
					++s.used_blocks;
				} else {
					s.free += size;
					++s.free_blocks;
					s.largest_free = std::max<uint64_t>(s.largest_free, size);
				}
			}, &st);
		}
		out.push_back(st);
	}
	return out;
}

#ifdef CIV3_SHADOW
std::vector<std::pair<uint32_t, uint32_t>> heap_free_blocks(bool used) {
	struct Walk {
		bool used;
		std::vector<std::pair<uint32_t, uint32_t>> blocks;
	} walk{used, {}};
	auto& out = walk.blocks;
	std::lock_guard lk(g_heaps_lock);
	for (const auto& [handle, h] : g_heaps) {
		std::lock_guard hk(h->lock);
		if (!h->tlsf) continue;
		for (size_t i = 0; i < h->regions.size(); ++i) {
			void* pool = i == 0 ? tlsf_get_pool(h->tlsf) : rc::mem() + h->regions[i].first;
			tlsf_walk_pool(pool, [](void* p, size_t size, int in_use, void* user) {
				auto* w = static_cast<Walk*>(user);
				if ((in_use != 0) != w->used) return;
				const auto at = static_cast<uint32_t>(static_cast<uint8_t*>(p) - rc::mem());
				// A block in use is its header and the allocation: the
				// allocation, of its requested size.
				if (w->used) w->blocks.emplace_back(at + kHeader, rd32(at));
				else w->blocks.emplace_back(at, static_cast<uint32_t>(size));
			}, &walk);
		}
	}
	std::sort(out.begin(), out.end());
	return out;
}
#endif

// ----------------------------------------------------------------- heaps

HLE_API("kernel32", HeapCreate, 3) { return heap_create(); }

HLE_API("kernel32", HeapDestroy, 1) {
	std::unique_ptr<Heap> h;
	{
		std::lock_guard lk(g_heaps_lock);
		auto it = g_heaps.find(A(0));
		if (it == g_heaps.end()) return 0;
		h = std::move(it->second);
		g_heaps.erase(it);
	}
	for (auto [base, size] : h->regions) {
		untrack_region(base, size);
		rc::vm_release(base);
	}
	return 1;
}

} // namespace hle

namespace platform::heap {

using namespace hle;

uint32_t create() { return heap_create(); }

uint32_t allocate(rc::Cpu& c, uint32_t heap, uint32_t size, bool zero) {
	Heap* h = heap_of(heap);
	if (!h) return 0;
	const uint32_t a = h->alloc(size, zero);
	track(a, size, rc::rd32(c.mem, c.esp), "HeapAlloc");
	return a;
}

bool release(uint32_t heap, uint32_t p) {
	if (!p) return true;
	Heap* h = heap_of(heap);
	if (!h || !h->owns(p)) return false;
	untrack(p);
	h->free(p);
	return true;
}

uint32_t reallocate(rc::Cpu& c, uint32_t heap, uint32_t p, uint32_t size, uint32_t flags) {
	Heap* h = heap_of(heap);
	if (!h || !h->owns(p)) return 0;
	const uint32_t old = h->size_of(p);
	if (size <= old) {
		// Shrinking in place is always possible; keep the block.
		wr32(p - kHeader, size);
		track(p, size, rc::rd32(c.mem, c.esp), "HeapAlloc");
		return p;
	}
	if (flags & HEAP_REALLOC_IN_PLACE_ONLY) return 0;
	const uint32_t n = h->alloc(size, false);
	if (!n) return 0;
	std::memcpy(rc::mem() + n, rc::mem() + p, old);
	if (flags & HEAP_ZERO_MEMORY) std::memset(rc::mem() + n + old, 0, size - old);
	untrack(p);
	h->free(p);
	track(n, size, rc::rd32(c.mem, c.esp), "HeapAlloc");
	return n;
}

} // namespace platform::heap

namespace hle {

HLE_API("kernel32", HeapAlloc, 3) {
	return platform::heap::allocate(c, A(0), A(2), A(1) & HEAP_ZERO_MEMORY);
}

HLE_API("kernel32", HeapFree, 3) {
	const bool ok = platform::heap::release(A(0), A(2));
	if (!ok) RC_WARN("HeapFree(%08x, %08x): not a block of this heap", A(0), A(2));
	return ok;
}

HLE_API("kernel32", HeapSize, 3) {
	Heap* h = heap_of(A(0));
	const uint32_t p = A(2);
	if (!h || !h->owns(p)) return 0xFFFFFFFF;
	return h->size_of(p);
}

HLE_API("kernel32", HeapReAlloc, 4) {
	return platform::heap::reallocate(c, A(0), A(2), A(3), A(1));
}

HLE_API("kernel32", HeapValidate, 3) { return 1; }

// -------------------------------------------------------- virtual memory

constexpr uint32_t MEM_COMMIT = 0x1000, MEM_RESERVE = 0x2000, MEM_DECOMMIT = 0x4000, MEM_RELEASE = 0x8000;

HLE_API("kernel32", VirtualAlloc, 4) {
	uint32_t addr = A(0);
	const uint32_t size = A(1), type = A(2);
	if (!size) {
		set_last_error(ERROR_INVALID_PARAMETER);
		return 0;
	}
	if (type & MEM_RESERVE || !addr) {
		addr = rc::vm_reserve(addr, size, "VirtualAlloc");
		if (!addr) {
			set_last_error(ERROR_NOT_ENOUGH_MEMORY);
			return 0;
		}
	}
	if (type & MEM_COMMIT) {
		rc::VmRegion r;
		if (!rc::vm_query(addr, &r) || uint64_t{addr} + size > uint64_t{r.base} + r.size) {
			set_last_error(ERROR_INVALID_PARAMETER);
			return 0;
		}
		rc::vm_commit(addr, size); // freshly committed pages read as zero
		track(addr, size, rd32(c.esp), "VirtualAlloc");
	}
	return addr;
}

HLE_API("kernel32", VirtualFree, 3) {
	const uint32_t addr = A(0), size = A(1), type = A(2);
	if (type & MEM_RELEASE) {
		rc::VmRegion r;
		const bool found = !size && rc::vm_query(addr, &r);
		if (size || !rc::vm_release(addr)) {
			set_last_error(ERROR_INVALID_PARAMETER);
			return 0;
		}
		if (found) untrack_region(r.base, r.size);
		return 1;
	}
	if (type & MEM_DECOMMIT) {
		rc::VmRegion r;
		if (!rc::vm_query(addr, &r)) {
			set_last_error(ERROR_INVALID_PARAMETER);
			return 0;
		}
		// Size 0 at a region's base means the whole region.
		rc::vm_decommit(addr, size ? size : (addr == r.base ? r.size : 0));
		return 1;
	}
	set_last_error(ERROR_INVALID_PARAMETER);
	return 0;
}

// --------------------------------------------------------- global memory

// A block's bytes are zeros whether or not GMEM_ZEROINIT asks for them: what
// Windows leaves in a block it does not zero is its heap's leftovers, which
// are the platform's to choose, not the game's. Here they would be those of
// the HLE's own allocations, which differ with what the hand-written code
// asks of the HLE. The exe's one GlobalAlloc (0x00624c42, its edit field's
// copy) leaves the block's last byte, the selection's NUL, unset, which the
// clipboard takes as a character where it is not 0 (docs/re/departures.md,
// "The clipboard's copy past its selection"); jgl.dll imports none.
HLE_API("kernel32", GlobalAlloc, 2) {
	const uint32_t a = galloc(std::max<uint32_t>(A(1), 1), true);
	track(a, std::max<uint32_t>(A(1), 1), rd32(c.esp), "GlobalAlloc");
	return a;
}
HLE_API("kernel32", GlobalLock, 1) { return A(0); }
HLE_API("kernel32", GlobalUnlock, 1) { return 1; }

// ------------------------------------------------------------------- TLS
//
// TlsGetValue slots live in the TEB at 0xE10, as on Windows.

namespace {
std::mutex g_tls_lock;
uint64_t g_tls_used = 0;
constexpr uint32_t kTlsSlots = 64;
uint32_t tls_array() { return rc::current_thread()->teb + 0xE10; }
} // namespace

HLE_API("kernel32", TlsAlloc, 0) {
	std::lock_guard lk(g_tls_lock);
	for (uint32_t i = 0; i < kTlsSlots; ++i) {
		if (!(g_tls_used & (1ull << i))) {
			g_tls_used |= 1ull << i;
			return i;
		}
	}
	return 0xFFFFFFFF;
}

HLE_API("kernel32", TlsFree, 1) {
	std::lock_guard lk(g_tls_lock);
	if (A(0) >= kTlsSlots) return 0;
	g_tls_used &= ~(1ull << A(0));
	return 1;
}

HLE_API("kernel32", TlsGetValue, 1) {
	if (A(0) >= kTlsSlots) return 0;
	set_last_error(ERROR_SUCCESS);
	return rd32(tls_array() + 4 * A(0));
}

HLE_API("kernel32", TlsSetValue, 2) {
	if (A(0) >= kTlsSlots) return 0;
	wr32(tls_array() + 4 * A(0), A(1));
	return 1;
}

} // namespace hle
