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

// The count of `key` in `map`, with g_lock held. A loop reports the same
// few reads at every pass, so each thread keeps the counts it found last
// by a hash of their keys, as the maps' nodes stay where they are.
template <class Key> uint64_t& count(std::map<Key, uint64_t>& map, const Key& key) {
	static_assert(sizeof(Key) % 4 == 0 && std::has_unique_object_representations_v<Key>);
	struct Entry {
		Key key;
		uint64_t* n = nullptr;
	};
	thread_local Entry memo[256];
	uint32_t w[sizeof(Key) / 4];
	std::memcpy(w, &key, sizeof(Key));
	uint32_t h = 0x811C9DC5u;
	for (uint32_t x : w) h = (h ^ x) * 0x01000193u;
	Entry& e = memo[(h ^ h >> 16) & 255];
	if (!e.n || e.key != key) e = {key, &map[key]};
	return *e.n;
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

void write_log() {
	const char* path = std::getenv("CIV3R_STACK_AUDIT");
	std::lock_guard lk(g_lock);
	if (!path) {
		RC_WARN("stack audit: CIV3R_STACK_AUDIT names no file for its %zu reads of dead stack and %zu of "
		        "registers", g_reads.size(), g_regs.size());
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
		             k.entry, k.ip, k.offset, k.run, k.size, k.writer, k.death, k.place, k.source,
		             static_cast<unsigned long long>(n));
	std::fprintf(f, "# register: kind function reader parts push writer count\n");
	for (const auto& [k, n] : g_regs)
		std::fprintf(f, "register\t%s\t%08x\t%08x\t%03x\t%u\t%08x\t%llu\n",
		             k.kind == through ? "through" : k.kind == merge ? "merge" : "left",
		             k.entry, k.ip, k.parts, k.push, k.writer, static_cast<unsigned long long>(n));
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
		std::fprintf(f, "heap\t%s\t%s\t%08x\t%08x\t%08x\t%08x\t%u\t%u\t%u\t%u\t%u\t%llu\n",
		             state_name(k.state), k.host ? "host" : "guest", k.entry, k.ip, k.caller, k.site, k.size, k.offset,
		             k.run, k.pos, k.read, static_cast<unsigned long long>(n));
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
void rescan(Thread& s) {
	uint32_t m = 0;
	for (int p = 0; p < 9; ++p)
		if (s.reg_serial[p] > s.serial || !s.reg_through[p].empty()) m |= 1u << p;
	s.suspect = m;
}

const Frame& top(const Thread& s) {
	static const Frame none{0, 0, 0, false};
	return s.frames.empty() ? none : s.frames.back();
}

// Whether a read of part p that a returned function left, by an instruction
// that reads `merges` together, merges it with a part below it that the
// code replaced (`mov cx, [m]` before `add eax, ecx`). Where the parts below
// were left too, they are all one value (a callee's result in ax), and so
// is an import's (GetKeyState's in ah), and a part the code has read
// already is a value it uses.
bool merged(const Thread& s, int p, uint32_t merges, uint64_t cur) {
	if (!(merges >> p & 1) || !(p % 3) || s.reg_writer[p] & host || s.reg_used >> p & 1) return false;
	for (int q = p - p % 3; q < p; ++q)
		if (merges >> q & 1 && s.reg_serial[q] <= cur) return true;
	return false;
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
#ifdef _WIN32
	// Committed up front, but pages are only backed once touched.
	void* p = VirtualAlloc(nullptr, 1ull << 32, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
#else
	void* p = mmap(nullptr, 1ull << 32, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
	if (p == MAP_FAILED) p = nullptr;
#endif
	if (!p) fatal("heap audit: cannot reserve its shadow of the address space");
	heap_shadow = static_cast<uint8_t*>(p);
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

void attach(uint32_t lo, uint32_t size) {
	static std::once_flag once;
	std::call_once(once, [] {
		at_process_exit(write_log);
		heap_init();
		if (const char* w = std::getenv("CIV3R_STACK_AUDIT_WATCH")) {
			int k = 0;
			for (char* end; *w && k < 4; w = *end ? end + 1 : end)
				watched[k++] = static_cast<uint32_t>(std::strtoul(w, &end, 16));
			for (uint32_t a : watched) watching |= a != 0;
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
	});
	auto* s = new Thread;
	s->lo = lo;
	s->size = size;
	s->state.assign(size, dead | never);
	s->death.assign(size, 0);
	s->place.assign(size, 0);
	s->source.assign(size, 0);
	s->live_lo = lo + size;
	t = s;
	insn_ip = 0;
}

void detach() {
	delete t;
	t = nullptr;
}

void watch_hit(uint32_t addr) {
	const Thread* s = t;
	std::lock_guard lk(g_lock);
	++g_watches[{addr, insn_ip ? top(*s).entry : 0, insn_ip}];
}

// How far above its entry esp HostCall takes a frame's arguments to go.
constexpr uint32_t kArgs = 0x40;

Scope::Scope(uint32_t esp, uint32_t entry, bool heap) {
	if (Thread* s = t) {
		s->serial = s->next_serial++;
		s->frames.push_back({s->serial, esp, entry, heap});
		outer_ = s->frame_esp;
		s->frame_esp = esp;
		s->in_heap += heap;
		rescan(*s);
	}
}

Scope::~Scope() {
	if (Thread* s = t) {
		s->in_heap -= s->frames.back().heap;
		s->frames.pop_back();
		s->frame_esp = outer_;
		s->serial = s->frames.empty() ? 0 : s->frames.back().serial;
		rescan(*s);
	}
}

HostCall::HostCall(uint32_t esp) {
	const Thread* s = t;
	if (!s || s->frames.empty()) return;
	const uint8_t* m = mem();
	const uint32_t to = std::min(s->frames.back().entry_esp + kArgs, s->lo + s->size);
	for (uint32_t a = std::max(esp, s->lo); a < to; ++a)
		if (s->state[a - s->lo] & kind_mask) dead_.emplace_back(a, m[a]);
}

HostCall::~HostCall() {
	Thread* s = t;
	if (!s) return;
	const uint8_t* m = mem();
	for (const auto& [a, v] : dead_)
		if (m[a] != v) {
			s->state[a - s->lo] = live;
			s->source[a - s->lo] = 0;
			if (a < s->live_lo) s->live_lo = a;
		}
}

void read_slow(Thread& s, uint32_t a, uint32_t n) {
	const Frame& f = top(s);
	const uint32_t off = a - s.lo;
	n = std::min(n, s.size - off);
	std::lock_guard lk(g_lock);
	for (uint32_t k = 0; k < n;) {
		const uint32_t st = s.state[off + k];
		const uint32_t kind = st & kind_mask;
		if (kind == live || (kind == stale && s.quiet)) {
			++k;
			continue;
		}
		uint32_t run = 1;
		while (k + run < n && s.state[off + k + run] == st && s.death[off + k + run] == s.death[off + k] &&
		       s.place[off + k + run] == s.place[off + k] + static_cast<int32_t>(run) &&
		       s.source[off + k + run] == s.source[off + k])
			++run;
		// A stale slot holds a register's value, which may be meant (a
		// callee's result that the code saves on the stack): only dead bytes.
		if (poison_stack >= 0 && kind == dead && insn_ip - poison_from < poison_to - poison_from)
			std::memset(mem() + a + k, poison_stack, run);
		++count(g_reads, ReadKey{f.entry, insn_ip, static_cast<int32_t>(a + k - f.entry_esp), run, n, kind,
		                         st & ~kind_mask, s.death[off + k], s.place[off + k], s.source[off + k]});
		k += run;
	}
	s.quiet = false;
}

void on_read(uint32_t a, uint32_t n) {
	Thread* s = t;
	if (!s || !insn_ip) return;
	if (heap_shadow && !s->in_heap && heap_marked(a, n)) [[unlikely]]
		heap_read(*s, a, n, false);
	const uint32_t off = a - s->lo;
	if (off >= s->size) return;
	const uint32_t* st = s->state.data() + off;
	uint32_t kinds = 0;
	for (uint32_t k = 0, e = std::min(n, s->size - off); k < e; ++k) kinds |= st[k];
	if (kinds & kind_mask) [[unlikely]]
		read_slow(*s, a, n);
	s->quiet = false;
}

void on_write(uint32_t a, uint32_t n) {
	if (heap_shadow && heap_marked(a, n)) [[unlikely]]
		std::memset(heap_shadow + a, 0, n > 0x100000000ull - a ? static_cast<size_t>(0x100000000ull - a) : n);
	Thread* s = t;
	if (!s) return;
	if (watching || 0u - a < n) [[unlikely]]
		for (uint32_t w : watched)
			if (w - a < n) watch_hit(w);
	const uint32_t off = a - s->lo;
	if (off >= s->size) return;
	const uint32_t ip = insn_ip, place = a - s->frame_esp;
	uint32_t* st = s->state.data() + off;
	int32_t* pl = s->place.data() + off;
	uint32_t* so = s->source.data() + off;
	for (uint32_t k = 0, e = std::min(n, s->size - off); k < e; ++k) {
		st[k] = ip;
		pl[k] = static_cast<int32_t>(place + k);
		so[k] = 0;
	}
	if (a < s->live_lo) s->live_lo = a;
}

namespace {

// Apart, so that insn's common case saves no registers.
[[gnu::noinline]] void insn_suspect(Thread& s, uint32_t ip, uint32_t rd, uint32_t rp, uint32_t wr, uint32_t keep,
                                    uint32_t merges) {
	const uint64_t cur = s.serial;
	uint32_t left = 0, through = 0;
	for (uint32_t m = rd | rp; m; m &= m - 1) {
		const int p = __builtin_ctz(m);
		if (s.reg_serial[p] > cur) left |= 1u << p;
		else if (!s.reg_through[p].empty()) through |= 1u << p;
	}
	if (left | through) {
		// A merged part stays the leftover it was: a later read merges it too.
		uint32_t merged = 0;
		if (rd) merged |= reg_read(s, rd, merges, false);
		if (rp) merged |= reg_read(s, rp, merges, true);
		s.reg_used |= left & ~merged;
	}
	for (uint32_t m = wr; m; m &= m - 1) {
		const int p = __builtin_ctz(m);
		// A part that the instruction changes bit by bit from what a returned
		// function left (`and al, 0FEh` after the call) is still that
		// function's.
		if (keep >> p & 1 && s.reg_serial[p] > cur) continue;
		s.reg_serial[p] = cur;
		s.reg_writer[p] = ip;
		s.reg_through[p].clear();
		s.reg_used &= ~(1u << p);
		s.suspect &= ~(1u << p);
	}
}

} // namespace

void insn(uint32_t ip, uint32_t rd, uint32_t rp, uint32_t wr, uint32_t keep, uint32_t merges) {
	Thread* s = t;
	if (!s) return;
	insn_ip = ip;
	if ((rd | rp | wr) & s->suspect) [[unlikely]] {
		insn_suspect(*s, ip, rd, rp, wr, keep, merges);
		return;
	}
	// Mostly the parts are the frame's own, written since its last call:
	// none is read as another's, and a write bit by bit replaces them too.
	for (uint32_t m = wr; m; m &= m - 1) {
		const int p = __builtin_ctz(m);
		s->reg_serial[p] = s->serial;
		s->reg_writer[p] = ip;
	}
	s->reg_used &= ~wr;
}

uint32_t reg_read(Thread& s, uint32_t parts, uint32_t merges, bool push) {
	const Frame& f = top(s);
	// The parts by kind and writer.
	struct Found {
		uint32_t kind, writer, parts;
	};
	thread_local std::vector<Found> found;
	found.clear();
	const auto add = [&](uint32_t kind, uint32_t writer, int p) {
		auto it = std::find_if(found.begin(), found.end(),
		                       [&](const Found& x) { return x.kind == kind && x.writer == writer; });
		if (it == found.end()) it = found.insert(found.end(), {kind, writer, 0});
		it->parts |= 1u << p;
	};
	for (uint32_t m = parts; m; m &= m - 1) {
		const int p = __builtin_ctz(m);
		if (s.reg_serial[p] > f.serial) add(merged(s, p, merges, f.serial) ? merge : left, s.reg_writer[p], p);
		else
			for (uint32_t call : s.reg_through[p]) add(through, call, p);
	}
	uint32_t out = 0;
	std::lock_guard lk(g_lock);
	for (const Found& x : found) {
		++count(g_regs, RegKey{f.entry, insn_ip, x.parts, push, x.kind, x.writer});
		if (x.kind == merge) out |= x.parts;
	}
	return out;
}

Registers poison_regs(uint32_t ip, uint32_t eax, uint32_t ecx, uint32_t edx, uint32_t merges) {
	Thread* s = t;
	if (s && ip - poison_from < poison_to - poison_from) {
		const uint64_t cur = top(*s).serial;
		uint32_t* reg[3] = {&eax, &ecx, &edx};
		for (int p = 0; p < 9; ++p) {
			if (s->reg_serial[p] <= cur || !merged(*s, p, merges, cur)) continue;
			const uint32_t mask = p % 3 == 1 ? 0x0000FF00u : 0xFFFF0000u;
			uint32_t& r = *reg[p / 3];
			r = (r & ~mask) | (poison_registers * 0x01010101u & mask);
		}
	}
	return {eax | uint64_t{ecx} << 32, edx};
}

void kill(Thread& s, uint32_t esp) {
	const uint32_t from = std::max(s.live_lo, s.lo), to = std::min(esp, s.lo + s.size);
	uint32_t* __restrict st = s.state.data() + (from - s.lo);
	uint32_t* __restrict death = s.death.data() + (from - s.lo);
	const uint32_t ip = insn_ip;
	// Without branches, which the mix of dead bytes and others mispredicts,
	// and so in vectors.
	for (uint32_t k = 0, n = to > from ? to - from : 0; k < n; ++k) {
		const uint32_t v = st[k];
		const uint32_t was = 0u - ((v & kind_mask) == dead);
		death[k] = (death[k] & was) | (ip & ~was);
		st[k] = dead | (v & ~kind_mask);
	}
	s.live_lo = esp;
}

void returned(uint32_t esp, uint32_t call, bool by_host) {
	Thread* s = t;
	if (!s) return;
	// What the callee left below esp died at the call.
	const uint32_t ip = insn_ip;
	insn_ip = call;
	freed(esp);
	insn_ip = ip;
	if (by_host) {
		host_returned(call);
		return;
	}
	const uint64_t cur = top(*s).serial;
	for (int p = 0; p < 9; ++p) {
		std::vector<uint32_t>& calls = s->reg_through[p];
		if (s->reg_serial[p] <= cur && std::find(calls.begin(), calls.end(), call) == calls.end())
			calls.push_back(call);
	}
	rescan(*s);
}

void host_returned(uint32_t call) {
	Thread* s = t;
	if (!s) return;
	for (int p = 0; p < 9; ++p) {
		s->reg_serial[p] = UINT64_MAX;
		s->reg_writer[p] = host | call;
		s->reg_through[p].clear();
	}
	rescan(*s);
}

void pushed(uint32_t esp, uint32_t parts) {
	Thread* ts = t;
	// Only the parts that may be a returned function's.
	if (!ts || !(parts & ts->suspect) || esp - ts->lo >= ts->size - 3) return;
	Thread& s = *ts;
	const uint64_t cur = top(s).serial;
	for (uint32_t m = parts; m; m &= m - 1) {
		const int p = __builtin_ctz(m);
		// A part kept through a call is the function's own value.
		if (s.reg_serial[p] <= cur) continue;
		uint32_t first, n;
		part_bytes(p, first, n);
		for (uint32_t k = esp - s.lo + first; k < esp - s.lo + first + n; ++k) {
			s.state[k] = stale | (s.state[k] & ~kind_mask);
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
		if ((s->state[k] & kind_mask) == stale) {
			s->reg_serial[p] = UINT64_MAX;
			s->reg_writer[p] = s->source[k] & ((1u << source_register) - 1);
			s->quiet = true;
		}
	}
	rescan(*s);
}

void heap_read(Thread& s, uint32_t a, uint32_t n, bool host) {
	const Frame& f = top(s);
	const uint32_t caller = s.frames.empty() ? 0 : raw32(f.entry_esp);
	const uint32_t ip = host ? s.call : insn_ip;
	if (n > 0xFFFFFFFFu - a) n = 0xFFFFFFFFu - a;
	std::lock_guard lk(g_lock);
	for (uint32_t k = 0; k < n;) {
		const uint8_t st = heap_shadow[a + k];
		if (!st) {
			++k;
			continue;
		}
		const Piece* p = piece_at(a + k);
		uint32_t run = 1;
		while (k + run < n && heap_shadow[a + k + run] == st && piece_at(a + k + run) == p) ++run;
		++g_heap_reads[{st, f.entry, ip, caller, p ? p->site : 0, p ? p->size : 0, p ? a + k - p->base : 0, run, k,
		                n, host}];
		k += run;
	}
}

void write_heap_blocks(std::FILE* f) {
	std::lock_guard lk(g_lock);
	for (const auto& [a, p] : g_pieces)
		if (!p.live) std::fprintf(f, "%08x %x %08x freed\n", a, p.end - a, p.site);
		else if (p.base == a) std::fprintf(f, "%08x %x %08x live\n", p.base, p.size, p.site);
}

void heap_copy(uint32_t dst, uint32_t src, uint32_t n) {
	if (n > 0xFFFFFFFFu - dst) n = 0xFFFFFFFFu - dst;
	if (n > 0xFFFFFFFFu - src) n = 0xFFFFFFFFu - src;
	std::memmove(heap_shadow + dst, heap_shadow + src, n);
	for (uint8_t* p = heap_shadow + dst; p < heap_shadow + dst + n; ++p)
		if (*p) *p |= heap_copied;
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
			old_.assign(heap_shadow + block_, heap_shadow + p->end);
		}
		break;
	}
	case HeapRole::copy: {
		block_ = arg(0);
		size_ = arg(2);
		const uint32_t src = arg(1);
		if (size_ > 0xFFFFFFFFu - src || size_ > 0xFFFFFFFFu - block_) size_ = 0;
		old_.assign(heap_shadow + src, heap_shadow + src + size_);
		break;
	}
	case HeapRole::free: {
		// Before the heap writes its own links into the block.
		block_ = arg(0);
		std::lock_guard lk(g_lock);
		if (Piece* p = block_at(block_)) {
			p->live = false;
			std::memset(heap_shadow + block_, heap_freed, p->end - block_);
			if (poisons(poison_free, p->site)) std::memset(mem() + block_, poison_free, p->size);
		}
		break;
	}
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
		std::memset(heap_shadow + r, heap_unset, n);
		if (poisons(poison_alloc, site)) std::memset(mem() + r, poison_alloc, std::min(size_, n));
		break;
	}
	case HeapRole::calloc: {
		const uint32_t product = block_ * size_;
		if (!r) break;
		const uint32_t n = add_block(r, product, site);
		std::memset(heap_shadow + r, 0, std::min(product, n));
		if (product < n) std::memset(heap_shadow + r + product, heap_unset, n - product);
		break;
	}
	case HeapRole::realloc: {
		// A null block or a size of 0 went to malloc or free, which did it.
		if (!block_ || !size_ || !r) break;
		if (r != block_ && !old_.empty()) {
			std::memset(heap_shadow + block_, heap_freed, old_.size());
			if (Piece* p = block_at(block_)) p->live = false;
		}
		const uint32_t n = add_block(r, size_, site);
		// A block the audit did not see allocated is taken as written.
		const uint32_t kept = old_.empty() ? n : std::min({old_size_, size_, n});
		if (!old_.empty()) std::memcpy(heap_shadow + r, old_.data(), kept);
		else std::memset(heap_shadow + r, 0, kept);
		std::memset(heap_shadow + r + kept, heap_unset, n - kept);
		if (poisons(poison_alloc, site) && kept < size_) std::memset(mem() + r + kept, poison_alloc, std::min(size_, n) - kept);
		break;
	}
	case HeapRole::copy:
		std::memcpy(heap_shadow + block_, old_.data(), old_.size());
		for (uint8_t* p = heap_shadow + block_; p < heap_shadow + block_ + old_.size(); ++p)
			if (*p) *p |= heap_copied;
		break;
	case HeapRole::free: break;
	}
}

} // namespace rc::audit

#endif
