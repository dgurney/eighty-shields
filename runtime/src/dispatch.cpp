// Guest address -> host function lookup for indirect calls, the thunk area
// that gives host functions guest addresses, and the API registry.

#include "rc/runtime.h"

#include <atomic>
#include <map>
#include <mutex>
#include <string>
#include <string_view>
#include <unordered_map>

namespace rc {

namespace {

// Open-addressing hash table. Lookups are lock-free; inserts take a lock.
constexpr uint32_t kTableBits = 17;
constexpr uint32_t kTableSize = 1u << kTableBits;
struct Slot {
	std::atomic<uint32_t> key{0};
	std::atomic<HostFn> fn{nullptr};
};
Slot g_table[kTableSize];
std::mutex g_insert_lock;
uint32_t g_count = 0;

inline uint32_t hash(uint32_t a) { return (a * 0x9E3779B1u) >> (32 - kTableBits); }

// Thunk area: each host function exposed to the guest gets 16 bytes here.
constexpr uint32_t kThunkBase = 0x7F000000;
constexpr uint32_t kThunkSize = 0x00100000;
constexpr uint32_t kThunkStride = 16;
uint32_t g_thunk_next = 0;
std::mutex g_thunk_lock;
std::map<uint32_t, std::string> g_thunk_names;
std::unordered_map<HostFn, uint32_t> g_thunk_of;
// By thunk: whether its host function has effects outside guest memory, and
// how many calls such functions have had (host_calls).
bool g_thunk_outside[kThunkSize / kThunkStride];
std::atomic<uint64_t> g_host_calls{0};

// The host functions whose effects are all in guest memory: the heaps (but
// a heap's growth, which vm_regions shows), critical sections, thread-local
// slots and the last error.
bool inside_guest(std::string_view name) {
	static constexpr std::string_view names[] = {
		"HeapAlloc", "HeapFree", "HeapReAlloc", "HeapSize", "EnterCriticalSection", "LeaveCriticalSection",
		"InitializeCriticalSection", "DeleteCriticalSection", "TlsGetValue", "TlsSetValue", "GetLastError",
		"SetLastError", "InterlockedIncrement", "InterlockedDecrement", "InterlockedExchange"};
	for (const std::string_view n : names)
		if (n == name) return true;
	return false;
}

std::map<std::string, HostFn>& api_registry() {
	static std::map<std::string, HostFn> r;
	return r;
}

std::string api_key(std::string_view dll, std::string_view name) {
	std::string k;
	for (char ch : dll) k.push_back(static_cast<char>(ch >= 'A' && ch <= 'Z' ? ch + 32 : ch));
	if (k.size() > 4 && k.ends_with(".dll")) k.resize(k.size() - 4);
	k.push_back('!');
	k.append(name);
	return k;
}

} // namespace

void register_function(uint32_t addr, HostFn fn) {
	std::lock_guard lk(g_insert_lock);
	if (!addr) fatal("register_function(0)");
	for (uint32_t i = hash(addr);; i = (i + 1) & (kTableSize - 1)) {
		const uint32_t k = g_table[i].key.load(std::memory_order_relaxed);
		if (k == addr) {
			g_table[i].fn.store(fn, std::memory_order_release);
			return;
		}
		if (k == 0) {
			if (++g_count > kTableSize * 3 / 4) fatal("function table full");
			g_table[i].fn.store(fn, std::memory_order_relaxed);
			g_table[i].key.store(addr, std::memory_order_release);
			return;
		}
	}
}

HostFn lookup_function(uint32_t addr) {
	for (uint32_t i = hash(addr);; i = (i + 1) & (kTableSize - 1)) {
		const uint32_t k = g_table[i].key.load(std::memory_order_acquire);
		if (k == addr) return g_table[i].fn.load(std::memory_order_acquire);
		if (k == 0) return nullptr;
	}
}

void call_indirect(Cpu& c, uint32_t target) {
	resume_if_live(c, target);
	if (target - kThunkBase < kThunkSize && g_thunk_outside[(target - kThunkBase) / kThunkStride])
		g_host_calls.fetch_add(1, std::memory_order_relaxed);
	if (HostFn fn = lookup_function(target)) {
#ifdef RC_STACK_AUDIT
		// The stack audit does not see what a host function leaves in the
		// registers.
		if (target - kThunkBase < kThunkSize && audit::t) {
			const uint32_t call = audit::t->call;
			{
				const audit::HostCall host(c.esp);
				fn(c);
			}
			audit::host_returned(call);
			return;
		}
#endif
		fn(c);
		return;
	}
	trap(c, target, "indirect call/jump to an address with no recompiled function");
}

uint32_t make_thunk(HostFn fn, const char* name) {
	std::lock_guard lk(g_thunk_lock);
	if (auto it = g_thunk_of.find(fn); it != g_thunk_of.end()) return it->second;
	if (g_thunk_next == 0) {
		if (vm_reserve(kThunkBase, kThunkSize, "thunks") != kThunkBase) fatal("cannot reserve thunk area");
		vm_commit(kThunkBase, kThunkSize);
		std::memset(mem() + kThunkBase, 0xCC, kThunkSize); // int3, never executed
		g_thunk_next = kThunkBase;
	}
	if (g_thunk_next >= kThunkBase + kThunkSize) fatal("thunk area exhausted");
	const uint32_t a = g_thunk_next;
	g_thunk_next += kThunkStride;
	g_thunk_names[a] = name ? name : "?";
	g_thunk_outside[(a - kThunkBase) / kThunkStride] = !inside_guest(name ? name : "");
	g_thunk_of[fn] = a;
	register_function(a, fn);
	return a;
}

uint64_t host_calls() { return g_host_calls.load(std::memory_order_relaxed); }

const char* thunk_name(uint32_t addr) {
	std::lock_guard lk(g_thunk_lock);
	auto it = g_thunk_names.find(addr & ~(kThunkStride - 1));
	return it == g_thunk_names.end() ? nullptr : it->second.c_str();
}

void register_api(const char* dll, const char* name, HostFn fn) { api_registry()[api_key(dll, name)] = fn; }

HostFn find_api(std::string_view dll, std::string_view name) {
	auto& r = api_registry();
	auto it = r.find(api_key(dll, name));
	return it == r.end() ? nullptr : it->second;
}

} // namespace rc
