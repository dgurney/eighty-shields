// The stack audit's shadow of the guest stacks and its log, and the heap
// audit's (rc/audit.h).

#include "rc/runtime.h"

#ifdef RC_STACK_AUDIT

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#else
#include <sys/mman.h>
#endif

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <mutex>
#include <string>
#include <string_view>
#include <thread>
#include <type_traits>

namespace rc::audit {

constinit thread_local Thread* t = nullptr;
constinit thread_local uint32_t insn_ip = 0;
uint32_t watched[4] = {};
bool watching = false;
int poison_stack = -1, poison_registers = -1;
uint32_t poison_from = 0, poison_to = 0xFFFFFFFF;
uint8_t* heap_shadow = nullptr;
constinit uint8_t* shadow = nullptr;
bool detail = false;
bool track_registers = false;
constinit thread_local Fast fast;

namespace {

// A run of bytes that are not live in a read: the reading instruction and
// the recompiled function it runs in, the run's offset from that function's
// entry esp, its length and the read's size, the run's kind, the
// instruction that wrote its bytes last and the one at which they died,
// their offset from the entry esp of the frame that wrote them, and for a
// push of a register that a returned function left, that register's writer.
struct ReadKey {
	uint32_t entry, ip;
	int32_t offset;
	uint32_t run, size, kind, writer, death;
	int32_t place;
	uint32_t source;
	auto operator<=>(const ReadKey&) const = default;
};
// A read of register parts that another frame left: the reader, the parts,
// whether it is a push, the kind (left by a returned function or host code,
// or kept through a call) and the instruction that wrote them or the call.
struct RegKey {
	uint32_t entry, ip, parts, push, kind, writer;
	auto operator<=>(const RegKey&) const = default;
};

enum : uint32_t { left = 0, through = 1, merge = 2 };

// A write to a watched address: the address, and the writing instruction
// and its function (0 for host code).
struct WatchKey {
	uint32_t addr, entry, ip;
	auto operator<=>(const WatchKey&) const = default;
};

// A spin lock: the threads seldom report at once, and a mutex's calls
// cost more than the map's update in the loops that report the same read
// at every pass.
class SpinLock {
public:
	void lock() {
		while (held_.exchange(true, std::memory_order_acquire))
			while (held_.load(std::memory_order_relaxed)) std::this_thread::yield();
	}
	void unlock() { held_.store(false, std::memory_order_release); }

private:
	std::atomic<bool> held_{false};
};
SpinLock g_lock;
std::map<ReadKey, uint64_t> g_reads;
std::map<RegKey, uint64_t> g_regs;
std::map<WatchKey, uint64_t> g_watches;

// A read of marked heap bytes: the state of a run of them, the reading
// instruction (for the host's reads, the call of the host code) and the
// function it runs in, that function's return address, the block they are in
// (the return address of the call that allocated it, its size, the run's
// offset in it), the run's length, its offset in the read and the read's
// size, and whether the host read it.
struct HeapKey {
	uint32_t state, entry, ip, caller, site, size, offset, run, pos, read, host;
	auto operator<=>(const HeapKey&) const = default;
};
std::map<HeapKey, uint64_t> g_heap_reads;

// A loop reports the same few reads at every pass, so each thread keeps
// the keys it counted last by a hash of them, with the map's node of each
// (the maps' nodes stay where they are) and the count of it that the
// thread has not added to the node yet: a read that finds its key there
// takes no lock, whose atomic exchange at every read cost more than the
// rest of the count. Another key's taking the entry adds its count to the
// node, under the thread's lock and g_lock; so does detach. The log adds
// the counts that the threads' entries have then (write_log).
template <class Key> struct Memo {
	static_assert(sizeof(Key) % 4 == 0 && std::has_unique_object_representations_v<Key>);
	struct Entry {
		Key key;
		uint64_t* n = nullptr;
		// Changed by the thread without a lock, and so read by another
		// (the log's) as a whole, which a relaxed atomic is.
		std::atomic<uint64_t> pending{0};
	};
	Entry entries[256];
	void flush() {
		for (Entry& e : entries)
			if (e.n) {
				*e.n += e.pending.load(std::memory_order_relaxed);
				e.pending.store(0, std::memory_order_relaxed);
			}
	}
};
// A thread's memos, with a log. Its lock is taken by the thread only where
// an entry changes key (and at detach), and by the log. Locks are taken in
// the order g_memos_lock, a thread's lock, g_lock.
struct ThreadMemo {
	SpinLock lock;
	Memo<ReadKey> reads;
	Memo<RegKey> regs;
};
constinit thread_local ThreadMemo* t_memo = nullptr;
std::mutex g_memos_lock;
std::vector<ThreadMemo*> g_memos; // the attached threads', with g_memos_lock held

// Counts a read of `key`, by the thread whose memo `tm` is.
template <class Key> void count(ThreadMemo& tm, Memo<Key>& memo, std::map<Key, uint64_t>& map, const Key& key) {
	// A word at a time: the key was just stored a field at a time, and a copy
	// of it whole, in vectors, waited for those stores to reach the cache.
	const auto* bytes = reinterpret_cast<const unsigned char*>(&key);
	uint32_t h = 0x811C9DC5u;
	for (size_t i = 0; i < sizeof(Key); i += 4) {
		uint32_t x;
		std::memcpy(&x, bytes + i, 4);
		h = (h ^ x) * 0x01000193u;
	}
	auto& e = memo.entries[(h ^ h >> 16) & 255];
	if (e.n && e.key == key) [[likely]] {
		// Only this thread writes it: no read-modify-write needs to be atomic.
		e.pending.store(e.pending.load(std::memory_order_relaxed) + 1, std::memory_order_relaxed);
		return;
	}
	std::lock_guard lt(tm.lock);
	std::lock_guard lk(g_lock);
	if (e.n) *e.n += e.pending.load(std::memory_order_relaxed);
	e.key = key;
	e.n = &map[key];
	e.pending.store(1, std::memory_order_relaxed);
}

// The heap's blocks, live and freed, as pieces by their start: a freed block
// that a later one overlaps keeps the pieces outside it. `base` and `size`
// are the whole block's, `site` the return address of the call that
// allocated it.
struct Piece {
	uint32_t end, base, size, site;
	bool live;
};
std::map<uint32_t, Piece> g_pieces;
uint64_t g_heap_blocks = 0;
// What the heap poison (CIV3R_HEAP_AUDIT_POISON) fills the bytes handed out
// and taken back with, or -1, for the blocks allocated by calls whose return
// addresses are in [poison_site_from, poison_site_to)
// (CIV3R_HEAP_AUDIT_POISON_SITES, all by default).
int poison_alloc = -1, poison_free = -1;
uint32_t poison_site_from = 0, poison_site_to = 0xFFFFFFFF;

const char* kind_name(uint32_t k) { return k == dead ? "dead" : k == stale ? "stale" : "live"; }

// A shadow byte's stack kind, as the log gives it.
uint32_t kind_of(uint8_t sh) { return sh & stack_dead ? dead : sh & stack_stale ? stale : live; }

// The heap's states of n bytes at a set to v, or to the n states at src
// (with heap_copied where they have one), leaving the stack's kinds and
// slow_write, as a copy goes to the stack too.
void heap_set(uint32_t a, uint32_t n, uint8_t v) {
	for (uint8_t *p = shadow + a, *e = p + n; p < e; ++p) *p = (*p & ~heap_bits) | v;
}
void heap_put(uint32_t a, const uint8_t* src, uint32_t n, bool copied) {
	const uint8_t c = copied ? heap_copied : 0;
	for (uint32_t k = 0; k < n; ++k) {
		const uint8_t h = src[k] & heap_bits;
		shadow[a + k] = (shadow[a + k] & ~heap_bits) | (h ? h | c : 0);
	}
}
// The heap's states of n bytes at a.
std::vector<uint8_t> heap_get(uint32_t a, uint32_t n) {
	std::vector<uint8_t> v(shadow + a, shadow + a + n);
	for (uint8_t& x : v) x &= heap_bits;
	return v;
}

void write_log() {
	const char* path = std::getenv("CIV3R_STACK_AUDIT");
	// The threads' counts that their memos have not added to the nodes yet,
	// read with their locks held, which keeps each entry's key and node:
	// a thread that still counts may add to an entry while it is read, and
	// so count a read before or after the log, as with the maps alone.
	std::lock_guard lc(g_memos_lock);
	std::vector<std::unique_lock<SpinLock>> held;
	for (ThreadMemo* m : g_memos) held.emplace_back(m->lock);
	std::lock_guard lk(g_lock);
	std::map<const uint64_t*, uint64_t> pending;
	const auto take = [&](const auto& memo) {
		for (const auto& e : memo.entries)
			if (e.n) pending[e.n] += e.pending.load(std::memory_order_relaxed);
	};
	for (const ThreadMemo* m : g_memos) {
		take(m->reads);
		take(m->regs);
	}
	const auto total = [&](const uint64_t& n) {
		const auto it = pending.find(&n);
		return static_cast<unsigned long long>(n + (it == pending.end() ? 0 : it->second));
	};
	if (!path) {
		RC_WARN("stack audit: CIV3R_STACK_AUDIT names no file, so it counted nothing and kept no log");
		return;
	}
	FILE* f = std::fopen(path, "w");
	if (!f) {
		RC_ERROR("stack audit: cannot write %s", path);
		return;
	}
	std::fprintf(f, "# stack: kind function reader offset run size writer death place source count\n");
	for (const auto& [k, n] : g_reads)
		std::fprintf(f, "stack\t%s\t%08x\t%08x\t%d\t%u\t%u\t%08x\t%08x\t%d\t%08x\t%llu\n", kind_name(k.kind),
		             k.entry, k.ip, k.offset, k.run, k.size, k.writer, k.death, k.place, k.source, total(n));
	std::fprintf(f, "# register: kind function reader parts push writer count\n");
	for (const auto& [k, n] : g_regs)
		std::fprintf(f, "register\t%s\t%08x\t%08x\t%03x\t%u\t%08x\t%llu\n",
		             k.kind == through ? "through" : k.kind == merge ? "merge" : "left",
		             k.entry, k.ip, k.parts, k.push, k.writer, total(n));
	std::fprintf(f, "# watch: address function writer count\n");
	for (const auto& [k, n] : g_watches)
		std::fprintf(f, "watch\t%08x\t%08x\t%08x\t%llu\n", k.addr, k.entry, k.ip, static_cast<unsigned long long>(n));
	std::fclose(f);
}

const char* state_name(uint32_t st) {
	switch (st) {
	case heap_unset: return "unset";
	case heap_freed: return "freed";
	case heap_unset | heap_copied: return "unset-copied";
	case heap_freed | heap_copied: return "freed-copied";
	case heap_own: return "own";
	case heap_own | heap_copied: return "own-copied";
	}
	return "mixed";
}

void write_heap_log() {
	const char* path = std::getenv("CIV3R_HEAP_AUDIT");
	std::lock_guard lk(g_lock);
	if (!g_heap_blocks)
		RC_WARN("heap audit: no heap function ran (the hand-written heap has no hooks: build with "
		        "-DCIV3_OVERRIDES=OFF)");
	if (!path) return;
	FILE* f = std::fopen(path, "w");
	if (!f) {
		RC_ERROR("heap audit: cannot write %s", path);
		return;
	}
	std::fprintf(f, "# heap: state by function reader caller site size offset run pos read count\n");
	for (const auto& [k, n] : g_heap_reads)
		std::fprintf(f, "heap\t%s\t%s\t%08x\t%08x\t%08x\t%08x\t%u\t%d\t%u\t%u\t%u\t%llu\n",
		             state_name(k.state), k.host ? "host" : "guest", k.entry, k.ip, k.caller, k.site, k.size,
		             static_cast<int32_t>(k.offset), k.run, k.pos, k.read, static_cast<unsigned long long>(n));
	std::fprintf(f, "# blocks %llu\n", static_cast<unsigned long long>(g_heap_blocks));
	std::fclose(f);
}

uint32_t raw32(uint32_t a) {
	uint32_t v;
	std::memcpy(&v, mem() + a, 4);
	return v;
}

// The piece of a block that holds a, or null.
Piece* piece_at(uint32_t a) {
	auto it = g_pieces.upper_bound(a);
	if (it == g_pieces.begin()) return nullptr;
	--it;
	return a < it->second.end ? &it->second : nullptr;
}

// The live block that starts at a, or null.
Piece* block_at(uint32_t a) {
	Piece* p = piece_at(a);
	return p && p->live && p->base == a ? p : nullptr;
}

// Takes [lo, hi) out of the pieces.
void carve(uint32_t lo, uint32_t hi) {
	auto it = g_pieces.upper_bound(lo);
	if (it != g_pieces.begin()) {
		auto prev = std::prev(it);
		if (prev->second.end > lo) {
			const Piece whole = prev->second;
			prev->second.end = lo;
			if (prev->first == lo) g_pieces.erase(prev);
			if (whole.end > hi) {
				g_pieces.emplace(hi, whole);
				return;
			}
		}
	}
	while (it != g_pieces.end() && it->first < hi) {
		if (it->second.end > hi) {
			const Piece rest = it->second;
			g_pieces.erase(it);
			g_pieces.emplace(hi, rest);
			return;
		}
		it = g_pieces.erase(it);
	}
}

// Notes a block of n bytes at a, and returns how many bytes it takes in the
// shadow: up to the end of its last dword, which the C runtime's string
// functions read whole, as they read the string's dwords.
uint32_t add_block(uint32_t a, uint32_t n, uint32_t site) {
	++g_heap_blocks;
	if (!n || a + static_cast<uint64_t>(n) + 3 > 0xFFFFFFFFu) return 0;
	const uint32_t end = (a + n + 3) & ~3u;
	carve(a, end);
	g_pieces.emplace(a, Piece{end, a, n, site, true});
	return end - a;
}

// Notes a debug heap's block of n bytes at a (HeapRole::debug_alloc): its
// piece holds its header before it and its guard after it, the heap's own,
// so that a read of them has the block's offset, below 0 for the header.
void add_debug_block(uint32_t a, uint32_t n, uint32_t site) {
	++g_heap_blocks;
	if (a < debug_header || a + uint64_t{n} + debug_guard > 0xFFFFFFFFu) return;
	const uint32_t lo = a - debug_header, end = a + n + debug_guard;
	carve(lo, end);
	g_pieces.emplace(lo, Piece{end, a, n, site, true});
	heap_set(lo, debug_header, heap_own);
	heap_set(a, n, heap_unset);
	heap_set(a + n, debug_guard, heap_own);
}

// The return address of the call into the heap that the heap's frames on
// top of the stack began with: who allocated or freed the block.
uint32_t heap_site() {
	const Thread* s = t;
	if (!s || s->frames.empty()) return 0;
	size_t k = s->frames.size();
	while (k > 0 && s->frames[k - 1].heap) --k;
	return k < s->frames.size() ? raw32(s->frames[k].entry_esp) : 0;
}

bool poisons(int value, uint32_t site) { return value >= 0 && site - poison_site_from < poison_site_to - poison_site_from; }

// CIV3R_HEAP_AUDIT_POISON: `<byte>` for both, or `alloc:<byte>`,
// `free:<byte>`, comma-separated.
void parse_heap_poison(const char* p) {
	for (std::string_view rest = p; !rest.empty();) {
		const std::string_view item = rest.substr(0, rest.find(','));
		rest.remove_prefix(std::min(rest.size(), item.size() + 1));
		const size_t colon = item.find(':');
		const std::string_view what = colon == item.npos ? "" : item.substr(0, colon);
		if (colon != item.npos && what != "alloc" && what != "free")
			fatal("CIV3R_HEAP_AUDIT_POISON: %s is not <byte>, alloc:<byte> or free:<byte>", p);
		const std::string value(colon == item.npos ? item : item.substr(colon + 1));
		char* end;
		const unsigned long v = std::strtoul(value.c_str(), &end, 16);
		if (value.empty() || *end || v > 0xFF) fatal("CIV3R_HEAP_AUDIT_POISON: %s is not a byte in hex", p);
		if (what != "free") poison_alloc = static_cast<int>(v);
		if (what != "alloc") poison_free = static_cast<int>(v);
	}
}


// Sets s.suspect anew, after the frame on top or the parts' frames or calls
// changed other than by an instruction's writes.
void rescan(Thread& s) { s.suspect = s.left | s.forever | s.thru; }

const Frame& top(const Thread& s) {
	static const Frame none{0, 0, 0, 0, false};
	return s.frames.empty() ? none : s.frames.back();
}

// Whether a read of part p that a returned function left, by an instruction
// that reads `merges` together, merges it with a part below it that the
// code replaced (`mov cx, [m]` before `add eax, ecx`). Where the parts below
// were left too, they are all one value (a callee's result in ax), and so
// is an import's (GetKeyState's in ah), and a part the code has read
// already is a value it uses.
// `pending` are parts that a run has written but not yet told (rc/audit.h,
// reads), the frame's own.
bool merged(const Thread& s, int p, uint32_t merges, uint32_t pending) {
	if (!(merges >> p & 1) || !(p % 3) || s.reg_writer[p] & host || s.reg_used >> p & 1) return false;
	// The parts below p in its register that the frame on top has.
	const uint32_t below = ((1u << p % 3) - 1) << (p - p % 3);
	return merges & below & (~(s.left | s.forever) | pending);
}

// A hex number that is all of `text` and at most `max`, or exits.
uint32_t parse_hex(const char* var, const std::string& text, uint32_t max) {
	char* end;
	const unsigned long v = std::strtoul(text.c_str(), &end, 16);
	if (text.empty() || *end || v > max) fatal("%s: %s is not a hex number up to %x", var, text.c_str(), max);
	return static_cast<uint32_t>(v);
}

// The bytes of a register part in the register's dword: the low byte, the
// high byte or the upper half.
void part_bytes(int p, uint32_t& first, uint32_t& n) {
	first = p % 3;
	n = first == 2 ? 2 : 1;
}

void heap_init() {
	const char* poison = std::getenv("CIV3R_HEAP_AUDIT_POISON");
	if (!std::getenv("CIV3R_HEAP_AUDIT") && !poison) return;
	heap_shadow = shadow;
	if (poison) parse_heap_poison(poison);
	if (const char* r = std::getenv("CIV3R_HEAP_AUDIT_POISON_SITES")) {
		const std::string_view range = r;
		const size_t dash = range.find('-');
		if (dash == range.npos) fatal("CIV3R_HEAP_AUDIT_POISON_SITES: %s is not <from>-<to>", r);
		poison_site_from = parse_hex("CIV3R_HEAP_AUDIT_POISON_SITES", std::string(range.substr(0, dash)), 0xFFFFFFFF);
		poison_site_to = parse_hex("CIV3R_HEAP_AUDIT_POISON_SITES", std::string(range.substr(dash + 1)), 0xFFFFFFFF);
		if (poison_site_from >= poison_site_to) fatal("CIV3R_HEAP_AUDIT_POISON_SITES: %s is an empty range", r);
	}
	at_process_exit(write_heap_log);
}

} // namespace

void map_shadow() {
	if (shadow) return;
	constexpr uint64_t size = (1ull << 32) + 4096;
#ifdef _WIN32
	// Committed up front, but pages are only backed once touched.
	void* p = VirtualAlloc(nullptr, size, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
#else
	void* p = mmap(nullptr, size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
	if (p == MAP_FAILED) p = nullptr;
#endif
	if (!p) fatal("stack audit: cannot reserve its shadow of the address space");
	shadow = static_cast<uint8_t*>(p);
	// A write that takes in address 0, which unused watches are, as one that
	// wraps around does (write_hook).
	std::memset(shadow + (1ull << 32), slow_write, 8);
	shadow[0] = slow_write;
}

void attach(uint32_t lo, uint32_t size) {
	static std::once_flag once;
	std::call_once(once, [] {
		at_process_exit(write_log);
		heap_init();
		// Without a log the kinds are all that poison and pop need.
		detail = std::getenv("CIV3R_STACK_AUDIT") != nullptr;
		if (const char* w = std::getenv("CIV3R_STACK_AUDIT_WATCH")) {
			int k = 0;
			for (char* end; *w && k < 4; w = *end ? end + 1 : end)
				watched[k++] = static_cast<uint32_t>(std::strtoul(w, &end, 16));
			for (uint32_t a : watched) watching |= a != 0;
			for (uint32_t a : watched)
				if (a) shadow[a] |= slow_write;
		}
		// `stack:<byte>`, `registers:<byte>`, or both, comma-separated.
		if (const char* p = std::getenv("CIV3R_STACK_AUDIT_POISON")) {
			for (std::string_view rest = p; !rest.empty();) {
				const std::string_view item = rest.substr(0, rest.find(','));
				rest.remove_prefix(std::min(rest.size(), item.size() + 1));
				const size_t colon = item.find(':');
				const std::string_view what = item.substr(0, colon);
				if (colon == item.npos || (what != "stack" && what != "registers"))
					fatal("CIV3R_STACK_AUDIT_POISON: %s is not stack:<byte> or registers:<byte>", p);
				const int v = static_cast<int>(
				    parse_hex("CIV3R_STACK_AUDIT_POISON", std::string(item.substr(colon + 1)), 0xFF));
				(what == "stack" ? poison_stack : poison_registers) = v;
			}
		}
		// <from>-<to>, instruction addresses in hex.
		if (const char* r = std::getenv("CIV3R_STACK_AUDIT_POISON_AT")) {
			const std::string_view range = r;
			const size_t dash = range.find('-');
			if (dash == range.npos) fatal("CIV3R_STACK_AUDIT_POISON_AT: %s is not <from>-<to>", r);
			poison_from = parse_hex("CIV3R_STACK_AUDIT_POISON_AT", std::string(range.substr(0, dash)), 0xFFFFFFFF);
			poison_to = parse_hex("CIV3R_STACK_AUDIT_POISON_AT", std::string(range.substr(dash + 1)), 0xFFFFFFFF);
			if (poison_from >= poison_to) fatal("CIV3R_STACK_AUDIT_POISON_AT: %s is an empty range", r);
		}
		track_registers = detail || poison_registers >= 0;
	});
	auto* s = new Thread;
	s->lo = lo;
	s->size = size;
	// Dead, written by nothing (never), at offset 0 from its frame.
	for (uint32_t k = 0; k < size; ++k) shadow[lo + k] = (shadow[lo + k] & ~stack_bits) | stack_dead;
	if (detail) {
		s->wrote.resize(size);
		for (uint32_t k = 0; k < size; ++k) s->wrote[k] = never | uint64_t{lo + k} << 32;
		s->death.assign(size, 0);
	}
	s->source.assign(size, 0);
	if (detail) {
		t_memo = new ThreadMemo;
		std::lock_guard lc(g_memos_lock);
		g_memos.push_back(t_memo);
	}
	t = s;
	insn_ip = 0;
	// An 8-byte write from below lo + span is in the stack. With a log, one
	// from above it goes to write_hook (Fast), as all do while a watch is set.
	if (detail)
		for (uint32_t a = watching ? lo : lo + size - 7; a < lo + size; ++a) shadow[a] |= slow_write;
	fast = {lo,
	        watching ? 0 : size - 7,
	        lo + size,
	        detail,
	        size - max_freed_by,
	        0,
	        detail ? reinterpret_cast<uintptr_t>(s->wrote.data()) - uintptr_t{lo} * 8 : 0,
	        detail ? reinterpret_cast<uintptr_t>(s->death.data()) - uintptr_t{lo} * 4 : 0};
}

void detach() {
	if (ThreadMemo* m = t_memo) {
		{
			std::lock_guard lc(g_memos_lock);
			std::erase(g_memos, m);
			std::lock_guard lt(m->lock);
			std::lock_guard lk(g_lock);
			m->reads.flush();
			m->regs.flush();
		}
		delete m;
		t_memo = nullptr;
	}
	if (Thread* s = t; s && detail)
		for (uint32_t a = watching ? s->lo : s->lo + s->size - 7; a < s->lo + s->size; ++a)
			if (std::find(std::begin(watched), std::end(watched), a) == std::end(watched)) shadow[a] &= ~slow_write;
	delete t;
	t = nullptr;
	fast = {};
}

void watch_hit(uint32_t addr, uint32_t ip) {
	const Thread* s = t;
	std::lock_guard lk(g_lock);
	++g_watches[{addr, ip ? top(*s).entry : 0, ip}];
}

// How far above its entry esp HostCall takes a frame's arguments to go.
constexpr uint32_t kArgs = 0x40;

// The register masks as Thread describes them.
Scope::Scope(uint32_t esp, uint32_t entry, bool heap) {
	if (Thread* s = t) {
		s->frames.push_back({esp, entry, s->left, s->own, heap});
		s->left = 0;
		s->own = 0;
		outer_ = fast.frame_esp;
		fast.frame_esp = esp;
		s->in_heap += heap;
		rescan(*s);
	}
}

Scope::~Scope() {
	if (Thread* s = t) {
		const Frame& f = s->frames.back();
		const uint32_t wrote = s->own | s->left;
		s->left = (f.left | wrote) & ~s->forever;
		s->own = f.own & ~wrote & ~s->forever;
		s->in_heap -= f.heap;
		s->frames.pop_back();
		fast.frame_esp = outer_;
		rescan(*s);
	}
}

HostCall::HostCall(uint32_t esp) {
	Thread* s = t;
	if (!s || !fast.frame_esp) return;
	const uint8_t* m = mem();
	const uint32_t to = std::min(fast.frame_esp + kArgs, s->lo + s->size);
	active_ = true;
	from_ = static_cast<uint32_t>(s->host_dead.size());
	constexpr uint64_t kinds = (stack_dead | stack_stale) * 0x0101010101010101ull;
	for (uint32_t a = std::max(esp, s->lo); a < to;) {
		if (to - a >= 8) {
			uint64_t w;
			std::memcpy(&w, shadow + a, 8);
			if (!(w & kinds)) {
				a += 8;
				continue;
			}
		}
		if (shadow[a] & (stack_dead | stack_stale)) s->host_dead.emplace_back(a, m[a]);
		++a;
	}
	to_ = static_cast<uint32_t>(s->host_dead.size());
}

HostCall::~HostCall() {
	Thread* s = t;
	if (!s || !active_) return;
	const uint8_t* m = mem();
	// Entries past to_ are those of a HostCall within this one that did not
	// end, which the old vector per call dropped too.
	for (uint32_t i = from_; i < to_ && i < s->host_dead.size(); ++i) {
		const auto [a, v] = s->host_dead[i];
		if (m[a] != v) {
			shadow[a] &= ~stack_bits;
			if (detail) s->wrote[a - s->lo] &= ~uint64_t{0xFFFFFFFF};
			if (a < fast.live_lo) fast.live_lo = a;
		}
	}
	if (from_ < s->host_dead.size()) s->host_dead.resize(from_);
}

void read_slow(Thread& s, uint32_t a, uint32_t n, uint32_t ip) {
	const Frame& f = top(s);
	const uint32_t off = a - s.lo;
	n = std::min(n, s.size - off);
	const bool poisons = poison_stack >= 0 && ip - poison_from < poison_to - poison_from;
	if (!detail) {
		// A stale slot holds a register's value, which may be meant (a
		// callee's result that the code saves on the stack): only dead bytes.
		if (poisons)
			for (uint32_t k = 0; k < n; ++k)
				if (shadow[a + k] & stack_dead) mem()[a + k] = static_cast<uint8_t>(poison_stack);
		s.quiet = false;
		return;
	}
	const auto source = [&](uint32_t k) { return shadow[a + k] & stack_sourced ? s.source[off + k] : 0; };
	ThreadMemo& tm = *t_memo;
	for (uint32_t k = 0; k < n;) {
		const uint32_t kind = kind_of(shadow[a + k]);
		if (kind == live || (kind == stale && s.quiet)) {
			++k;
			continue;
		}
		const uint64_t wrote = s.wrote[off + k];
		const uint32_t death = s.death[off + k], src = source(k);
		uint32_t run = 1;
		while (k + run < n && kind_of(shadow[a + k + run]) == kind && s.wrote[off + k + run] == wrote &&
		       s.death[off + k + run] == death && source(k + run) == src)
			++run;
		if (poisons && kind == dead) std::memset(mem() + a + k, poison_stack, run);
		count(tm, tm.reads, g_reads,
		      ReadKey{f.entry, ip, static_cast<int32_t>(a + k - f.entry_esp), run, n, kind,
		              static_cast<uint32_t>(wrote), death,
		              static_cast<int32_t>(a + k - static_cast<uint32_t>(wrote >> 32)), src});
		k += run;
	}
	s.quiet = false;
}

void read_hook(uint32_t a, uint32_t n, uint32_t ip) {
	Thread* s = t;
	if (!s || !ip) return;
	if (heap_shadow && !s->in_heap && heap_marked(a, n)) [[unlikely]]
		heap_read(*s, a, n, false, ip);
	const uint32_t off = a - s->lo;
	if (off >= s->size) return;
	uint8_t kinds = 0;
	for (uint32_t k = 0, e = std::min(n, s->size - off); k < e; ++k) kinds |= shadow[a + k];
	if (kinds & (stack_dead | stack_stale)) [[unlikely]]
		read_slow(*s, a, n, ip);
	s->quiet = false;
}

void write_hook(uint32_t a, uint32_t n, uint32_t ip) {
	const uint32_t whole = n > 0x100000000ull - a ? static_cast<uint32_t>(0x100000000ull - a) : n;
	if (heap_shadow && heap_marked(a, n)) [[unlikely]]
		heap_set(a, whole, 0);
	Thread* s = t;
	if (!s) return;
	if (watching || 0u - a < n) [[unlikely]]
		for (uint32_t w : watched)
			if (w - a < n) watch_hit(w, ip);
	const uint32_t off = a - s->lo;
	if (off >= s->size) return;
	const uint32_t e = std::min(n, s->size - off);
	for (uint32_t k = 0; k < e; ++k) shadow[a + k] &= ~stack_bits;
	if (detail) {
		const uint64_t wrote = ip | uint64_t{fast.frame_esp} << 32;
		uint64_t* w = s->wrote.data() + off;
		for (uint32_t k = 0; k < e; ++k) w[k] = wrote;
	}
	if (a < fast.live_lo) fast.live_lo = a;
}

void copy_hook(uint32_t dst, uint32_t src, uint32_t n) {
	Thread* s = t;
	const uint32_t in_heap = s ? s->in_heap : 0;
	const bool marked = heap_shadow && heap_marked(src, n);
	if (s && marked) ++s->in_heap;
	read_hook(src, n, insn_ip);
	if (s && marked) s->in_heap = in_heap;
	write_hook(dst, n, insn_ip);
	if (marked) heap_copy(dst, src, n);
}

namespace {

// The reads of insn and reads: `rd` and `rp` are none of `pending`.
void read_parts(Thread& s, uint32_t rd, uint32_t rp, uint32_t merges, uint32_t pending, uint32_t ip) {
	const uint32_t others = s.left | s.forever;
	const uint32_t left = (rd | rp) & others, through = (rd | rp) & ~others & s.thru;
	if (left | through) {
		// A merged part stays the leftover it was: a later read merges it too.
		uint32_t merged = 0;
		if (rd) merged |= reg_read(s, rd, merges, false, pending, ip);
		if (rp) merged |= reg_read(s, rp, merges, true, pending, ip);
		s.reg_used |= left & ~merged;
	}
}

// Apart, so that insn's common case saves no registers.
[[gnu::noinline]] void insn_suspect(Thread& s, uint32_t ip, uint32_t rd, uint32_t rp, uint32_t wr, uint32_t keep,
                                    uint32_t merges) {
	read_parts(s, rd, rp, merges, 0, ip);
	// A part that the instruction changes bit by bit from what a returned
	// function left (`and al, 0FEh` after the call) is still that function's.
	const uint32_t w = wr & ~(keep & (s.left | s.forever));
	for (uint32_t m = w; m; m &= m - 1) s.reg_writer[__builtin_ctz(m)] = ip;
	wrote_suspect(s, w);
	s.own |= w;
	s.reg_used &= ~w;
}

} // namespace

void insn(uint32_t ip, uint32_t rd, uint32_t rp, uint32_t wr, uint32_t keep, uint32_t merges) {
	Thread* s = t;
	if (!s) return;
	if ((rd | rp | wr) & s->suspect) [[unlikely]] {
		insn_suspect(*s, ip, rd, rp, wr, keep, merges);
		return;
	}
	// Mostly the parts are the frame's own, written since its last call:
	// none is read as another's, and a write bit by bit replaces them too.
	for (uint32_t m = wr; m; m &= m - 1) s->reg_writer[__builtin_ctz(m)] = ip;
	s->own |= wr;
	s->reg_used &= ~wr;
}

void reads_suspect(Thread& s, uint32_t ip, uint32_t rd, uint32_t rp, uint32_t merges, uint32_t pending) {
	read_parts(s, rd, rp, merges, pending, ip);
}

void wrote_through(Thread& s, uint32_t parts) {
	for (uint32_t m = parts & s.thru; m; m &= m - 1) s.reg_through[__builtin_ctz(m)].clear();
	s.thru &= ~parts;
}

uint32_t reg_read(Thread& s, uint32_t parts, uint32_t merges, bool push, uint32_t pending, uint32_t ip) {
	if (!detail) {
		// Without a log only the merges matter, which the poison reads.
		uint32_t out = 0;
		const uint32_t others = s.left | s.forever;
		for (uint32_t m = parts & others & merge_above(merges, ~others | pending); m; m &= m - 1) {
			const int p = __builtin_ctz(m);
			if (merged(s, p, merges, pending)) out |= 1u << p;
		}
		return out;
	}
	const Frame& f = top(s);
	// The parts by kind and writer: those another frame wrote, at most one
	// each, and those kept through calls, as many as their calls.
	struct Found {
		uint32_t kind, writer, parts;
	};
	Found found[9];
	uint32_t n = 0, out = 0;
	const uint32_t others = s.left | s.forever, above = merge_above(merges, ~others | pending);
	for (uint32_t m = parts & others; m; m &= m - 1) {
		const int p = __builtin_ctz(m);
		const uint32_t kind = above >> p & 1 && merged(s, p, merges, pending) ? merge : left, writer = s.reg_writer[p];
		uint32_t k = 0;
		while (k < n && (found[k].kind != kind || found[k].writer != writer)) ++k;
		if (k == n) found[n++] = {kind, writer, 0};
		found[k].parts |= 1u << p;
		if (kind == merge) out |= 1u << p;
	}
	thread_local std::vector<Found> kept;
	kept.clear();
	for (uint32_t m = parts & ~others; m; m &= m - 1) {
		const int p = __builtin_ctz(m);
		for (uint32_t call : s.reg_through[p]) {
			auto it = std::find_if(kept.begin(), kept.end(), [&](const Found& x) { return x.writer == call; });
			if (it == kept.end()) it = kept.insert(kept.end(), {through, call, 0});
			it->parts |= 1u << p;
		}
	}
	ThreadMemo& tm = *t_memo;
	for (uint32_t k = 0; k < n; ++k)
		count(tm, tm.regs, g_regs, RegKey{f.entry, ip, found[k].parts, push, found[k].kind, found[k].writer});
	for (const Found& x : kept) count(tm, tm.regs, g_regs, RegKey{f.entry, ip, x.parts, push, x.kind, x.writer});
	return out;
}

Registers poison_regs(uint32_t ip, uint32_t eax, uint32_t ecx, uint32_t edx, uint32_t merges, uint32_t pending) {
	Thread* s = t;
	if (s && ip - poison_from < poison_to - poison_from) {
		const uint32_t others = (s->left | s->forever) & ~pending;
		uint32_t* reg[3] = {&eax, &ecx, &edx};
		for (int p = 0; p < 9; ++p) {
			if (!(others >> p & 1) || !merged(*s, p, merges, pending)) continue;
			const uint32_t mask = p % 3 == 1 ? 0x0000FF00u : 0xFFFF0000u;
			uint32_t& r = *reg[p / 3];
			r = (r & ~mask) | (poison_registers * 0x01010101u & mask);
		}
	}
	return {eax | uint64_t{ecx} << 32, edx};
}

void kill(uint32_t esp, uint32_t ip) {
	Thread& s = *t;
	const uint32_t from = std::max(fast.live_lo, s.lo), to = std::min(esp, s.lo + s.size);
	const uint32_t n = to > from ? to - from : 0;
	uint8_t* __restrict sh = shadow + from;
	// Without branches, which the mix of dead bytes and others mispredicts,
	// and so in vectors.
	if (detail) {
		uint32_t* __restrict death = s.death.data() + (from - s.lo);
		for (uint32_t k = 0; k < n; ++k) {
			const uint32_t was = 0u - ((sh[k] & stack_dead) != 0);
			death[k] = (death[k] & was) | (ip & ~was);
		}
	}
	// A stale byte that dies keeps its source. Eight bytes at a time, as
	// most kills are of a few (a pop, a return); the last word only within
	// the stack, whose shadow no other thread writes.
	constexpr uint64_t stale8 = stack_stale * 0x0101010101010101ull, dead8 = stack_dead * 0x0101010101010101ull;
	uint32_t k = 0;
	for (; k + 8 <= n; k += 8) {
		uint64_t w;
		std::memcpy(&w, sh + k, 8);
		w = (w & ~stale8) | dead8;
		std::memcpy(sh + k, &w, 8);
	}
	if (k < n) {
		if (from + k + 8 <= s.lo + s.size) {
			const uint64_t m = (uint64_t{1} << 8 * (n - k)) - 1;
			uint64_t w;
			std::memcpy(&w, sh + k, 8);
			w = (w & ~(stale8 & m)) | (dead8 & m);
			std::memcpy(sh + k, &w, 8);
		} else {
			for (; k < n; ++k) sh[k] = (sh[k] & ~stack_stale) | stack_dead;
		}
	}
	fast.live_lo = esp;
}

void returned(uint32_t esp, uint32_t call, bool by_host) {
	Thread* s = t;
	if (!s) return;
	// What the callee left below esp died at the call.
	freed(esp, call);
	if (by_host) {
		host_returned(call);
		return;
	}
	// What a call kept is only the log's, which reg_read counts.
	if (!detail) return;
	// The parts the frame on top has, its own and those it got from below.
	const uint32_t kept = all_parts & ~(s->left | s->forever);
	for (uint32_t m = kept; m; m &= m - 1) {
		std::vector<uint32_t>& calls = s->reg_through[__builtin_ctz(m)];
		// Mostly the same call again, in a loop.
		if (!calls.empty() && calls.back() == call) continue;
		if (std::find(calls.begin(), calls.end(), call) == calls.end()) calls.push_back(call);
	}
	s->thru |= kept;
	rescan(*s);
}

void host_returned(uint32_t call) {
	Thread* s = t;
	if (!s) return;
	for (int p = 0; p < 9; ++p) {
		s->reg_writer[p] = host | call;
		s->reg_through[p].clear();
	}
	s->forever = all_parts;
	s->left = s->own = s->thru = 0;
	rescan(*s);
}

void pushed(uint32_t esp, uint32_t parts) {
	Thread* ts = t;
	// Only the parts that may be a returned function's.
	if (!ts || !(parts & ts->suspect) || esp - ts->lo >= ts->size - 3) return;
	Thread& s = *ts;
	// A part kept through a call is the function's own value.
	for (uint32_t m = parts & (s.left | s.forever); m; m &= m - 1) {
		const int p = __builtin_ctz(m);
		uint32_t first, n;
		part_bytes(p, first, n);
		for (uint32_t k = esp - s.lo + first; k < esp - s.lo + first + n; ++k) {
			uint8_t& sh = shadow[s.lo + k];
			sh = (sh & ~stack_dead) | stack_stale | stack_sourced;
			s.source[k] = (p / 3 + 1u) << source_register | s.reg_writer[p];
		}
	}
}

void pop(uint32_t esp, uint32_t parts) {
	Thread* s = t;
	if (!s || esp - s->lo >= s->size - 3) return;
	for (uint32_t m = parts; m; m &= m - 1) {
		const int p = __builtin_ctz(m);
		uint32_t first, n;
		part_bytes(p, first, n);
		const uint32_t k = esp - s->lo + first;
		if (shadow[s->lo + k] & stack_stale) {
			s->forever |= 1u << p;
			s->left &= ~(1u << p);
			s->own &= ~(1u << p);
			s->reg_writer[p] = s->source[k] & ((1u << source_register) - 1);
			s->quiet = true;
		}
	}
	rescan(*s);
}

uint32_t pop_stale(Thread& s, uint32_t esp, uint32_t parts, uint32_t ip) {
	if (esp - s.lo >= s.size - 3) return 0;
	// The pop's write, as insn tells it (no reads, no keep).
	if (s.suspect & parts) wrote_suspect(s, parts);
	s.own |= parts;
	s.reg_used &= ~parts;
	for (uint32_t m = parts; m; m &= m - 1) s.reg_writer[__builtin_ctz(m)] = ip;
	pop(esp, parts);
	return parts;
}

void heap_read(Thread& s, uint32_t a, uint32_t n, bool host, uint32_t reader) {
	const Frame& f = top(s);
	const uint32_t caller = s.frames.empty() ? 0 : raw32(f.entry_esp);
	const uint32_t ip = host ? s.call : reader;
	if (n > 0xFFFFFFFFu - a) n = 0xFFFFFFFFu - a;
	std::lock_guard lk(g_lock);
	for (uint32_t k = 0; k < n;) {
		const uint8_t st = heap_shadow[a + k] & heap_bits;
		if (!st) {
			++k;
			continue;
		}
		const Piece* p = piece_at(a + k);
		uint32_t run = 1;
		while (k + run < n && (heap_shadow[a + k + run] & heap_bits) == st && piece_at(a + k + run) == p) ++run;
		++g_heap_reads[{st, f.entry, ip, caller, p ? p->site : 0, p ? p->size : 0, p ? a + k - p->base : 0, run, k,
		                n, host}];
		k += run;
	}
}

void write_heap_blocks(std::FILE* f) {
	std::lock_guard lk(g_lock);
	for (const auto& [a, p] : g_pieces)
		if (!p.live) std::fprintf(f, "%08x %x %08x freed\n", a, p.end - a, p.site);
		else if (a <= p.base && p.base < p.end) std::fprintf(f, "%08x %x %08x live\n", p.base, p.size, p.site);
}

void heap_copy(uint32_t dst, uint32_t src, uint32_t n) {
	if (n > 0xFFFFFFFFu - dst) n = 0xFFFFFFFFu - dst;
	if (n > 0xFFFFFFFFu - src) n = 0xFFFFFFFFu - src;
	const std::vector<uint8_t> states = heap_get(src, n);
	heap_put(dst, states.data(), n, true);
}

HeapScope::HeapScope(const Cpu& c, HeapRole role) : c_(c), role_(role) {
	if (!heap_shadow) return;
	const auto arg = [&](int k) { return raw32(c.esp + 4 + 4 * k); };
	switch (role) {
	case HeapRole::alloc: size_ = arg(0); break;
	case HeapRole::calloc:
		block_ = arg(0);
		size_ = arg(1);
		break;
	case HeapRole::realloc: {
		block_ = arg(0);
		size_ = arg(1);
		if (!block_ || !size_) break;
		std::lock_guard lk(g_lock);
		if (const Piece* p = block_at(block_)) {
			old_size_ = p->size;
			old_ = heap_get(block_, p->end - block_);
		}
		break;
	}
	case HeapRole::copy: {
		block_ = arg(0);
		size_ = arg(2);
		const uint32_t src = arg(1);
		if (size_ > 0xFFFFFFFFu - src || size_ > 0xFFFFFFFFu - block_) size_ = 0;
		old_ = heap_get(src, size_);
		break;
	}
	case HeapRole::free: {
		// Before the heap writes its own links into the block.
		block_ = arg(0);
		std::lock_guard lk(g_lock);
		if (Piece* p = block_at(block_)) {
			p->live = false;
			heap_set(block_, p->end - block_, heap_freed);
			if (poisons(poison_free, p->site)) std::memset(mem() + block_, poison_free, p->size);
		}
		break;
	}
	case HeapRole::debug_alloc: size_ = arg(0); break;
	case HeapRole::debug_free: block_ = arg(0); break;
	}
}

HeapScope::~HeapScope() {
	if (!heap_shadow) return;
	const uint32_t r = c_.eax;
	const uint32_t site = heap_site();
	std::lock_guard lk(g_lock);
	switch (role_) {
	case HeapRole::alloc: {
		if (!r) break;
		const uint32_t n = add_block(r, size_, site);
		heap_set(r, n, heap_unset);
		if (poisons(poison_alloc, site)) std::memset(mem() + r, poison_alloc, std::min(size_, n));
		break;
	}
	case HeapRole::calloc: {
		const uint32_t product = block_ * size_;
		if (!r) break;
		const uint32_t n = add_block(r, product, site);
		heap_set(r, std::min(product, n), 0);
		if (product < n) heap_set(r + product, n - product, heap_unset);
		break;
	}
	case HeapRole::realloc: {
		// A null block or a size of 0 went to malloc or free, which did it.
		if (!block_ || !size_ || !r) break;
		if (r != block_ && !old_.empty()) {
			heap_set(block_, static_cast<uint32_t>(old_.size()), heap_freed);
			if (Piece* p = block_at(block_)) p->live = false;
		}
		const uint32_t n = add_block(r, size_, site);
		// A block the audit did not see allocated is taken as written.
		const uint32_t kept = old_.empty() ? n : std::min({old_size_, size_, n});
		if (!old_.empty()) heap_put(r, old_.data(), kept, false);
		else heap_set(r, kept, 0);
		heap_set(r + kept, n - kept, heap_unset);
		if (poisons(poison_alloc, site) && kept < size_) std::memset(mem() + r + kept, poison_alloc, std::min(size_, n) - kept);
		break;
	}
	case HeapRole::copy:
		heap_put(block_, old_.data(), static_cast<uint32_t>(old_.size()), true);
		break;
	case HeapRole::free: break;
	case HeapRole::debug_alloc:
		if (!r) break;
		add_debug_block(r, size_, site);
		if (poisons(poison_alloc, site)) std::memset(mem() + r, poison_alloc, size_);
		break;
	case HeapRole::debug_free:
		// The runtime has filled the block, header and guard, and given it to
		// HeapFree; none of it is written since.
		if (Piece* p = block_at(block_)) {
			p->live = false;
			heap_set(block_ - debug_header, p->end - (block_ - debug_header), heap_freed);
		}
		break;
	}
}

} // namespace rc::audit

#endif
