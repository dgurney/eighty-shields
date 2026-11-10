// Guest address space: a single 4 GiB host reservation. Guest address A is
// host address mem() + A, so generated code needs no translation at all.

#include "rc/runtime.h"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#else
#include <sys/mman.h>
#include <unistd.h>
#endif

#include <cstdlib>
#include <cstring>
#include <map>
#include <mutex>
#include <vector>

namespace rc {

namespace {

constexpr uint64_t kSpace = 1ull << 32;
constexpr uint32_t kPage = 0x1000; // guest (Windows) page; the host's may be larger
constexpr uint32_t kGranularity = 0x10000;
// Allocations without a fixed address are placed in this range, which keeps
// clear of the exe image at 0x400000 and DLL images at 0x10000000.
// CIV3R_DYNAMIC_BASE raises its start, which moves the heaps and stacks: the
// golden master's value hash must not change with it (docs/ARCHITECTURE.md,
// "Testing aids").
constexpr uint32_t kDynamicLow = 0x20000000;
constexpr uint32_t kDynamicHigh = 0x7F000000;
uint32_t g_dynamic_low = kDynamicLow;

uint8_t* g_mem = nullptr;
uint32_t g_host_page = kPage;
std::mutex g_lock;
std::map<uint32_t, VmRegion> g_regions; // keyed by base
std::vector<uint64_t> g_committed;      // one bit per 4 KiB page

// The host's virtual memory: a reservation without backing, protection
// changes that keep contents, and decommitting that gives back fresh zero,
// inaccessible pages.
#ifdef _WIN32
void* host_reserve(void* hint, uint64_t size) {
	if (void* p = VirtualAlloc(hint, size, MEM_RESERVE, PAGE_NOACCESS)) return p;
	return VirtualAlloc(nullptr, size, MEM_RESERVE, PAGE_NOACCESS);
}
uint32_t host_page_size() {
	SYSTEM_INFO si;
	GetSystemInfo(&si);
	return si.dwPageSize;
}
bool host_protect(void* p, uint64_t size, Prot prot) {
	// Committing pages that are already committed keeps their contents.
	if (!VirtualAlloc(p, size, MEM_COMMIT, PAGE_READWRITE)) return false;
	if (prot & prot_write) return true;
	DWORD old;
	return VirtualProtect(p, size, (prot & prot_read) ? PAGE_READONLY : PAGE_NOACCESS, &old) != 0;
}
bool host_decommit(void* p, uint64_t size) { return VirtualFree(p, size, MEM_DECOMMIT) != 0; }
#else
void* host_reserve(void* hint, uint64_t size) {
	void* p = mmap(hint, size, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
	return p == MAP_FAILED ? nullptr : p;
}
uint32_t host_page_size() { return static_cast<uint32_t>(sysconf(_SC_PAGESIZE)); }
bool host_protect(void* p, uint64_t size, Prot prot) {
	int h = PROT_NONE;
	if (prot & prot_read) h |= PROT_READ;
	if (prot & prot_write) h |= PROT_READ | PROT_WRITE;
	return mprotect(p, size, h) == 0;
}
bool host_decommit(void* p, uint64_t size) {
	return mmap(p, size, PROT_NONE, MAP_FIXED | MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0) != MAP_FAILED;
}
#endif

uint32_t align_up(uint32_t v, uint32_t a) { return (v + a - 1) & ~(a - 1); }

bool overlaps(uint32_t base, uint32_t size) {
	auto it = g_regions.upper_bound(base);
	if (it != g_regions.begin()) {
		auto prev = std::prev(it);
		if (static_cast<uint64_t>(prev->second.base) + prev->second.size > base) return true;
	}
	return it != g_regions.end() && static_cast<uint64_t>(base) + size > it->second.base;
}

void set_committed(uint32_t addr, uint32_t size, bool on) {
	for (uint64_t p = addr / kPage; p < (static_cast<uint64_t>(addr) + size + kPage - 1) / kPage; ++p) {
		if (on) g_committed[p >> 6] |= 1ull << (p & 63);
		else g_committed[p >> 6] &= ~(1ull << (p & 63));
	}
}

} // namespace

uint8_t* mem() { return g_mem; }

#ifdef CIV3_SHADOW
namespace {
uint64_t g_changes = 0;
}
uint64_t vm_changes() { return g_changes; }
#define RC_VM_CHANGED() ++g_changes
#else
#define RC_VM_CHANGED()
#endif

void memory_init() {
	if (g_mem) return;
	// Ask for the same host address every run (allocator metadata inside guest
	// heaps holds host pointers, so a fixed base keeps runs bit-comparable),
	// but take whatever the kernel gives if it is in use.
	void* const hint = reinterpret_cast<void*>(uintptr_t{0x100000000000});
	void* p = host_reserve(hint, kSpace);
	if (!p) fatal("cannot reserve the 4 GiB guest address space");
	if (p != hint) RC_WARN("guest memory at %p instead of %p", p, hint);
	g_mem = static_cast<uint8_t*>(p);
#ifdef RC_STACK_AUDIT
	// Before any guest access, whose hooks read it.
	audit::map_shadow();
#endif
	g_host_page = host_page_size();
	g_committed.assign(kSpace / kPage / 64, 0);
	if (const char* b = std::getenv("CIV3R_DYNAMIC_BASE")) {
		char* end;
		const unsigned long v = std::strtoul(b, &end, 16);
		if (!*b || *end || v < kDynamicLow || v >= kDynamicHigh || v % kGranularity)
			fatal("CIV3R_DYNAMIC_BASE: %s is not a multiple of %x from %x to %x in hex", b, kGranularity, kDynamicLow,
			      kDynamicHigh);
		g_dynamic_low = static_cast<uint32_t>(v);
	}
	RC_DEBUG("guest memory at host %p", p);
}

uint32_t vm_reserve(uint32_t at, uint32_t size, const char* tag) {
	if (!size) fatal("vm_reserve(%08x, 0, %s)", at, tag);
	std::lock_guard lk(g_lock);
	RC_VM_CHANGED();
	size = align_up(size, kGranularity);
	if (at) {
		at &= ~(kGranularity - 1);
		if (overlaps(at, size)) return 0;
	} else {
		uint32_t cand = g_dynamic_low;
		for (auto& [b, r] : g_regions) {
			if (b + r.size <= cand) continue;
			if (b >= cand + static_cast<uint64_t>(size)) break;
			cand = align_up(b + r.size, kGranularity);
		}
		if (static_cast<uint64_t>(cand) + size > kDynamicHigh) return 0;
		at = cand;
	}
	g_regions[at] = VmRegion{at, size, tag};
	return at;
}

void vm_commit(uint32_t addr, uint32_t size, Prot prot) {
	// Host protection works on host pages, which can be larger than the
	// guest's 4 KiB; the bitmap keeps the guest's view.
	const uint64_t start = addr & ~static_cast<uint64_t>(g_host_page - 1);
	const uint64_t end = (static_cast<uint64_t>(addr) + size + g_host_page - 1) & ~static_cast<uint64_t>(g_host_page - 1);
	if (!host_protect(g_mem + start, end - start, prot))
		fatal("cannot protect guest memory %08llx+%llx", (unsigned long long)start, (unsigned long long)(end - start));
	std::lock_guard lk(g_lock);
	RC_VM_CHANGED();
	set_committed(addr & ~(kPage - 1), size + (addr & (kPage - 1)), prot != prot_none);
}

namespace {

// Windows hands out zeroed pages when they are committed again. Host pages
// entirely inside the range are replaced by fresh (zero, inaccessible) ones;
// partly covered ones may hold other committed guest pages, so only the guest
// pages are cleared there. Called with g_lock held.
void decommit_locked(uint32_t addr, uint32_t size) {
	const uint64_t lo = addr & ~static_cast<uint64_t>(kPage - 1);
	const uint64_t hi = (static_cast<uint64_t>(addr) + size + kPage - 1) & ~static_cast<uint64_t>(kPage - 1);
	const uint64_t inner_lo = (lo + g_host_page - 1) & ~static_cast<uint64_t>(g_host_page - 1);
	const uint64_t inner_hi = hi & ~static_cast<uint64_t>(g_host_page - 1);
	const bool whole = inner_lo < inner_hi;
	if (whole && !host_decommit(g_mem + inner_lo, inner_hi - inner_lo))
		fatal("cannot decommit guest memory %08llx-%08llx", (unsigned long long)inner_lo, (unsigned long long)inner_hi);
	for (uint64_t page = lo; page < hi; page += kPage) {
		if (whole && page >= inner_lo && page < inner_hi) continue;
		const uint64_t bit = page / kPage;
		if (g_committed[bit >> 6] & (1ull << (bit & 63))) std::memset(g_mem + page, 0, kPage);
	}
	set_committed(static_cast<uint32_t>(lo), static_cast<uint32_t>(hi - lo), false);
}

} // namespace

void vm_decommit(uint32_t addr, uint32_t size) {
	std::lock_guard lk(g_lock);
	RC_VM_CHANGED();
	decommit_locked(addr, size);
}

bool vm_release(uint32_t addr) {
	// Under one lock, so the range can't be handed out again before its pages
	// are gone.
	std::lock_guard lk(g_lock);
	RC_VM_CHANGED();
	auto it = g_regions.find(addr);
	if (it == g_regions.end()) return false;
	decommit_locked(it->second.base, it->second.size);
	g_regions.erase(it);
	return true;
}

bool vm_query(uint32_t addr, VmRegion* out) {
	std::lock_guard lk(g_lock);
	auto it = g_regions.upper_bound(addr);
	if (it == g_regions.begin()) return false;
	--it;
	if (addr >= it->second.base + static_cast<uint64_t>(it->second.size)) return false;
	if (out) *out = it->second;
	return true;
}

std::vector<VmRegion> vm_regions() {
	std::lock_guard lk(g_lock);
	std::vector<VmRegion> r;
	for (auto& [b, reg] : g_regions) r.push_back(reg);
	return r;
}

bool vm_is_committed(uint32_t addr, uint32_t size) {
	std::lock_guard lk(g_lock);
	const uint64_t end = static_cast<uint64_t>(addr) + (size ? size : 1);
	for (uint64_t p = addr / kPage; p < (end + kPage - 1) / kPage; ++p)
		if (!(g_committed[p >> 6] & (1ull << (p & 63)))) return false;
	return true;
}

std::string read_cstr(uint32_t a, size_t max) {
	std::string s;
	if (!a) return s;
	for (size_t i = 0; i < max; ++i) {
		const char ch = static_cast<char>(g_mem[static_cast<uint32_t>(a + i)]);
		if (!ch) break;
		s.push_back(ch);
	}
	return s;
}

std::u16string read_wstr(uint32_t a, size_t max) {
	std::u16string s;
	if (!a) return s;
	for (size_t i = 0; i < max; ++i) {
		const char16_t ch = rd16(g_mem, static_cast<uint32_t>(a + 2 * i));
		if (!ch) break;
		s.push_back(ch);
	}
	return s;
}

void write_cstr(uint32_t a, std::string_view s) {
	RC_AUDIT_WRITE(a, static_cast<uint32_t>(s.size() + 1));
	std::memcpy(g_mem + a, s.data(), s.size());
	g_mem[static_cast<uint32_t>(a + s.size())] = 0;
}

uint64_t fnv1a64(const void* data, size_t n, uint64_t h) {
	const auto* p = static_cast<const uint8_t*>(data);
	for (size_t i = 0; i < n; ++i) h = (h ^ p[i]) * 0x100000001B3ull;
	return h;
}

} // namespace rc
