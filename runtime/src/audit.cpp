// The stack audit's shadow of the guest stacks and its log (rc/audit.h).

#include "rc/runtime.h"

#ifdef RC_STACK_AUDIT

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <mutex>

namespace rc::audit {

thread_local Thread* t = nullptr;
uint32_t watched[4] = {};

namespace {

// A run of bytes that are not live in a read: the reading instruction and
// the recompiled function it runs in, the run's offset from that function's
// entry esp, its length and the read's size, the run's kind, and the
// instruction that wrote its bytes last and the one at which they died.
struct ReadKey {
	uint32_t entry, ip;
	int32_t offset;
	uint32_t run, size, kind, writer, death;
	auto operator<=>(const ReadKey&) const = default;
};
// A read of register parts that another frame left: the reader, the parts,
// whether it is a push, the kind (left by a returned function or host code,
// or kept through a call) and the instruction that wrote them or the call.
struct RegKey {
	uint32_t entry, ip, parts, push, kind, writer;
	auto operator<=>(const RegKey&) const = default;
};

enum : uint32_t { left = 0, through = 1 };

// A write to a watched address: the address, and the writing instruction
// and its function (0 for host code).
struct WatchKey {
	uint32_t addr, entry, ip;
	auto operator<=>(const WatchKey&) const = default;
};

std::mutex g_lock;
std::map<ReadKey, uint64_t> g_reads;
std::map<RegKey, uint64_t> g_regs;
std::map<WatchKey, uint64_t> g_watches;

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
	std::fprintf(f, "# stack: kind function reader offset run size writer death count\n");
	for (const auto& [k, n] : g_reads)
		std::fprintf(f, "stack\t%s\t%08x\t%08x\t%d\t%u\t%u\t%08x\t%08x\t%llu\n", kind_name(k.kind), k.entry, k.ip,
		             k.offset, k.run, k.size, k.writer, k.death, static_cast<unsigned long long>(n));
	std::fprintf(f, "# register: kind function reader parts push writer count\n");
	for (const auto& [k, n] : g_regs)
		std::fprintf(f, "register\t%s\t%08x\t%08x\t%03x\t%u\t%08x\t%llu\n", k.kind == through ? "through" : "left",
		             k.entry, k.ip, k.parts, k.push, k.writer, static_cast<unsigned long long>(n));
	std::fprintf(f, "# watch: address function writer count\n");
	for (const auto& [k, n] : g_watches)
		std::fprintf(f, "watch\t%08x\t%08x\t%08x\t%llu\n", k.addr, k.entry, k.ip, static_cast<unsigned long long>(n));
	std::fclose(f);
}

const Frame& top(const Thread& s) {
	static const Frame none{0, 0, 0};
	return s.frames.empty() ? none : s.frames.back();
}

// The bytes of a register part in the register's dword: the low byte, the
// high byte or the upper half.
void part_bytes(int p, uint32_t& first, uint32_t& n) {
	first = p % 3;
	n = first == 2 ? 2 : 1;
}

} // namespace

void attach(uint32_t lo, uint32_t size) {
	static std::once_flag once;
	std::call_once(once, [] {
		at_process_exit(write_log);
		if (const char* w = std::getenv("CIV3R_STACK_AUDIT_WATCH")) {
			int k = 0;
			for (char* end; *w && k < 4; w = *end ? end + 1 : end)
				watched[k++] = static_cast<uint32_t>(std::strtoul(w, &end, 16));
		}
	});
	auto* s = new Thread;
	s->lo = lo;
	s->size = size;
	s->state.assign(size, dead | never);
	s->death.assign(size, 0);
	s->live_lo = lo + size;
	t = s;
}

void detach() {
	delete t;
	t = nullptr;
}

void watch_hit(uint32_t addr) {
	const Thread* s = t;
	std::lock_guard lk(g_lock);
	++g_watches[{addr, s->ip ? top(*s).entry : 0, s->ip}];
}

// How far above its entry esp HostCall takes a frame's arguments to go.
constexpr uint32_t kArgs = 0x40;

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
		while (k + run < n && s.state[off + k + run] == st && s.death[off + k + run] == s.death[off + k]) ++run;
		++g_reads[{f.entry, s.ip, static_cast<int32_t>(a + k - f.entry_esp), run, n, kind, st & ~kind_mask,
		           s.death[off + k]}];
		k += run;
	}
	s.quiet = false;
}

void reg_read(Thread& s, uint32_t parts, bool push) {
	const Frame& f = top(s);
	// The parts by kind and writer: at most one entry per part.
	struct Found {
		uint32_t kind, writer, parts;
	} found[9];
	int n = 0;
	for (uint32_t m = parts; m; m &= m - 1) {
		const int p = __builtin_ctz(m);
		uint32_t kind, writer;
		if (s.reg_serial[p] > f.serial) kind = left, writer = s.reg_writer[p];
		else if (s.reg_through[p]) kind = through, writer = s.reg_through[p];
		else continue;
		int k = 0;
		while (k < n && (found[k].kind != kind || found[k].writer != writer)) ++k;
		if (k == n) found[n++] = {kind, writer, 0};
		found[k].parts |= 1u << p;
	}
	std::lock_guard lk(g_lock);
	for (int k = 0; k < n; ++k) ++g_regs[{f.entry, s.ip, found[k].parts, push, found[k].kind, found[k].writer}];
}

void kill(Thread& s, uint32_t esp) {
	const uint32_t from = std::max(s.live_lo, s.lo), to = std::min(esp, s.lo + s.size);
	for (uint32_t a = from; a < to; ++a) {
		uint32_t& st = s.state[a - s.lo];
		if ((st & kind_mask) != dead) {
			st = dead | (st & ~kind_mask);
			s.death[a - s.lo] = s.ip;
		}
	}
	s.live_lo = esp;
}

void returned(uint32_t esp, uint32_t call, bool by_host) {
	Thread* s = t;
	if (!s) return;
	// What the callee left below esp died at the call.
	const uint32_t ip = s->ip;
	s->ip = call;
	freed(esp);
	s->ip = ip;
	if (by_host) {
		host_returned(call);
		return;
	}
	const uint64_t cur = top(*s).serial;
	for (int p = 0; p < 9; ++p)
		if (s->reg_serial[p] <= cur && !s->reg_through[p]) s->reg_through[p] = call;
}

void host_returned(uint32_t call) {
	Thread* s = t;
	if (!s) return;
	for (int p = 0; p < 9; ++p) {
		s->reg_serial[p] = UINT64_MAX;
		s->reg_writer[p] = host | call;
		s->reg_through[p] = 0;
	}
}

void pushed(uint32_t esp, uint32_t parts) {
	Thread* s = t;
	if (!s || esp - s->lo >= s->size - 3) return;
	const uint64_t cur = top(*s).serial;
	for (uint32_t m = parts; m; m &= m - 1) {
		const int p = __builtin_ctz(m);
		// A part kept through a call is the function's own value.
		if (s->reg_serial[p] <= cur) continue;
		uint32_t first, n;
		part_bytes(p, first, n);
		for (uint32_t k = 0; k < n; ++k) s->state[esp - s->lo + first + k] = stale | (s->reg_writer[p] & ~kind_mask);
	}
}

void pop(uint32_t esp, uint32_t parts) {
	Thread* s = t;
	if (!s || esp - s->lo >= s->size - 3) return;
	for (uint32_t m = parts; m; m &= m - 1) {
		const int p = __builtin_ctz(m);
		uint32_t first, n;
		part_bytes(p, first, n);
		const uint32_t st = s->state[esp - s->lo + first];
		if ((st & kind_mask) == stale) {
			s->reg_serial[p] = UINT64_MAX;
			s->reg_writer[p] = st & ~kind_mask;
			s->quiet = true;
		}
	}
}

} // namespace rc::audit

#endif
