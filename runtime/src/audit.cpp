// The stack audit's shadow of the guest stacks and its log (rc/audit.h).

#include "rc/runtime.h"

#ifdef RC_STACK_AUDIT

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <mutex>
#include <string>
#include <string_view>

namespace rc::audit {

thread_local Thread* t = nullptr;
uint32_t watched[4] = {};
int poison_stack = -1, poison_registers = -1;
uint32_t poison_from = 0, poison_to = 0xFFFFFFFF;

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

const Frame& top(const Thread& s) {
	static const Frame none{0, 0, 0};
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
		if (poison_stack >= 0 && kind == dead && s.ip - poison_from < poison_to - poison_from)
			std::memset(mem() + a + k, poison_stack, run);
		++g_reads[{f.entry, s.ip, static_cast<int32_t>(a + k - f.entry_esp), run, n, kind, st & ~kind_mask,
		           s.death[off + k], s.place[off + k], s.source[off + k]}];
		k += run;
	}
	s.quiet = false;
}

uint32_t reg_read(Thread& s, uint32_t parts, uint32_t merges, bool push) {
	const Frame& f = top(s);
	// The parts by kind and writer.
	struct Found {
		uint32_t kind, writer, parts;
	};
	std::vector<Found> found;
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
		++g_regs[{f.entry, s.ip, x.parts, push, x.kind, x.writer}];
		if (x.kind == merge) out |= x.parts;
	}
	return out;
}

void poison(uint32_t ip, uint32_t& eax, uint32_t& ecx, uint32_t& edx, uint32_t merges) {
	Thread* s = t;
	if (!s || poison_registers < 0 || ip - poison_from >= poison_to - poison_from) return;
	const uint64_t cur = top(*s).serial;
	uint32_t* regs[3] = {&eax, &ecx, &edx};
	for (int p = 0; p < 9; ++p) {
		if (s->reg_serial[p] <= cur || !merged(*s, p, merges, cur)) continue;
		const uint32_t mask = p % 3 == 1 ? 0x0000FF00u : 0xFFFF0000u;
		uint32_t& r = *regs[p / 3];
		r = (r & ~mask) | (poison_registers * 0x01010101u & mask);
	}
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
	for (int p = 0; p < 9; ++p) {
		std::vector<uint32_t>& calls = s->reg_through[p];
		if (s->reg_serial[p] <= cur && std::find(calls.begin(), calls.end(), call) == calls.end())
			calls.push_back(call);
	}
}

void host_returned(uint32_t call) {
	Thread* s = t;
	if (!s) return;
	for (int p = 0; p < 9; ++p) {
		s->reg_serial[p] = UINT64_MAX;
		s->reg_writer[p] = host | call;
		s->reg_through[p].clear();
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
		for (uint32_t k = esp - s->lo + first; k < esp - s->lo + first + n; ++k) {
			s->state[k] = stale | (s->state[k] & ~kind_mask);
			s->source[k] = (p / 3 + 1u) << source_register | s->reg_writer[p];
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
}

} // namespace rc::audit

#endif
