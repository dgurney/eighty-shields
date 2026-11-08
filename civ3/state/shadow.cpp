// The shadow check (CIV3_SHADOW; docs/ARCHITECTURE.md, "Testing aids"): in
// a build whose recompiler also made the hand-written functions' originals
// (tools/tester/crates/recomp/src/emit.rs, `originals`), each call of a function that
// CIV3R_SHADOW names (or all of them, `all`) runs both from the same state,
// in a real game, and compares what they leave: the guest memory the game
// state lives in (the exe's data, the heaps, VirtualAlloc's memory and the
// stack, but for the frame below the entry esp that nothing reads after the
// return and the arguments it pops, and the bytes of the dropped
// libraries) and the registers that later code reads. The hand-written function runs first, and its outcome
// is what the game goes on with, so a session plays as the overrides build
// plays it. A call in which the hand-written function calls a host function
// with effects outside guest memory (rc::host_calls) is not compared, so
// that nothing outside happens twice; where the original calls one and the
// hand-written function did not, that is reported, and happened once. A
// call that grows the memory (a new heap region) is not compared either.
//
// Each call's inputs also go to the ranges record, with CIV3R_RANGES
// (civ3/state/value_hash.cpp).
//
// CIV3R_SHADOW_LOG=<file> takes the report (else the log), a line per call
// that differs or could not be compared, and a summary by function at exit;
// CIV3R_SHADOW_LIMIT=<n> compares at most n calls of each function (default
// 1000). A shadowed call in the hand-written run of another is compared
// too; in the original's run the callees run as they are, compared as part
// of it.

#include "rc/guest.h"
#include "rc/log.h"
#include "rc/runtime.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <map>
#include <string>
#include <string_view>
#include <vector>

extern const rc::ShadowDesc civ3_originals[];
extern const uint32_t civ3_original_count;
extern const rc::ModuleDesc civ3_module;

namespace civ3::state {
void ranges_call(const char* name, const rc::Cpu& c);
}

namespace civ3::shadow {

void run(rc::Cpu& c, const char* name, rc::HostFn hand_written);

namespace {

constexpr uint32_t page = 0x1000;
constexpr uint32_t shown_ranges = 8, shown_bytes = 16;

struct Counts {
	uint64_t same = 0, differ = 0, skipped = 0, original_outside = 0, grew = 0;
};

struct State {
	bool ready = false, all = false;
	std::vector<std::string> names;
	uint32_t limit = 1000;
	FILE* log = nullptr;
	std::map<std::string, const rc::ShadowDesc*> descs;
	std::map<std::string, Counts> counts;
	// How deep the shadowed calls run in each other, and whether an
	// original is running, whose callees run as they are.
	int depth = 0;
	bool in_original = false;
};

State& state() {
	static State s;
	return s;
}

// The pages the game state lives in (as the state hash's, hle/src/autotest.cpp,
// with the stack): the exe's writable data, the heaps', VirtualAlloc's and
// the stacks' committed pages.
struct Pages {
	std::vector<uint32_t> at;
	std::vector<uint8_t> bytes;
	size_t regions = 0;
};

std::pair<uint32_t, uint32_t> exe_data() {
	constexpr uint32_t base = 0x400000;
	const uint32_t pe = base + rc::rd32(rc::mem(), base + 0x3C);
	const uint16_t n = rc::rd16(rc::mem(), pe + 6);
	uint32_t sec = pe + 24 + rc::rd16(rc::mem(), pe + 20);
	for (uint16_t i = 0; i < n; ++i, sec += 40) {
		char s[9] = {};
		std::memcpy(s, rc::mem() + sec, 8);
		if (std::string_view(s) == ".data")
			return {base + rc::rd32(rc::mem(), sec + 12), (rc::rd32(rc::mem(), sec + 8) + page - 1) & ~(page - 1)};
	}
	return {0, 0};
}

void take(Pages& p) {
	p.at.clear();
	const auto [data, size] = exe_data();
	for (uint32_t a = data; a < data + size; a += page) p.at.push_back(a);
	const std::vector<rc::VmRegion> regions = rc::vm_regions();
	p.regions = regions.size();
	for (const rc::VmRegion& r : regions) {
		const std::string_view tag(r.tag);
		if (tag != "heap" && tag != "VirtualAlloc" && tag != "stack") continue;
		for (uint32_t off = 0; off < r.size; off += page)
			if (rc::vm_is_committed(r.base + off, page)) p.at.push_back(r.base + off);
	}
	p.bytes.resize(p.at.size() * page);
	for (size_t i = 0; i < p.at.size(); ++i) std::memcpy(&p.bytes[i * page], rc::mem() + p.at[i], page);
}

void put(const Pages& p) {
	for (size_t i = 0; i < p.at.size(); ++i) std::memcpy(rc::mem() + p.at[i], &p.bytes[i * page], page);
}

// Whether later code may read the byte at `a`: not in the stack below `top`
// (the esp the function returns with: its frame, and the arguments it
// pops) but for the bytes the function keeps, nor in a dropped library's
// memory.
bool read_later(const rc::ShadowDesc& d, uint32_t entry_esp, uint32_t top, uint32_t a) {
	for (uint32_t i = 0; i < civ3_module.unhashed_count; ++i) {
		const rc::MemRange& r = civ3_module.unhashed[i];
		if (a - r.addr < r.size) return false;
	}
	const rc::VmRegion* stack = nullptr;
	rc::VmRegion r;
	if (rc::vm_query(entry_esp, &r)) stack = &r;
	if (stack && a >= stack->base && a < top) {
		for (uint32_t i = 0; i < d.frame_count; ++i)
			if (a - (entry_esp + d.frame[i].addr) < d.frame[i].size) return true;
		return false;
	}
	return true;
}

// The bits of a register that later code reads, of registers.parse's
// three a register: the low byte, the high byte and the upper half.
uint32_t mask_of(uint32_t parts, int k) {
	const uint32_t p = parts >> (3 * k) & 7;
	return (p & 1 ? 0xFFu : 0) | (p & 2 ? 0xFF00u : 0) | (p & 4 ? 0xFFFF0000u : 0);
}

std::string hex(uint32_t v) {
	char b[16];
	std::snprintf(b, sizeof b, "%08x", v);
	return b;
}

void say(const std::string& line) {
	State& s = state();
	if (s.log) {
		std::fputs((line + "\n").c_str(), s.log);
		std::fflush(s.log);
	} else {
		RC_INFO("shadow: %s", line.c_str());
	}
}

// What differs between the hand-written function's outcome (`hand`, its
// registers `h`) and the original's (in memory and `c`), as a report line,
// or empty.
std::string compare(const rc::ShadowDesc& d, uint32_t entry_esp, const Pages& hand, const rc::Cpu& h,
                    const rc::Cpu& o) {
	std::string out;
	uint32_t ranges = 0, bytes = 0;
	const uint32_t top = std::max(std::max(h.esp, o.esp), entry_esp);
	for (size_t i = 0; i < hand.at.size(); ++i) {
		const uint8_t* x = &hand.bytes[i * page];
		const uint8_t* y = rc::mem() + hand.at[i];
		if (std::memcmp(x, y, page) == 0) continue;
		for (uint32_t k = 0; k < page;) {
			const uint32_t a = hand.at[i] + k;
			if (x[k] == y[k] || !read_later(d, entry_esp, top, a)) {
				++k;
				continue;
			}
			uint32_t n = 0;
			while (k + n < page && x[k + n] != y[k + n] && read_later(d, entry_esp, top, a + n)) ++n;
			bytes += n;
			if (ranges++ < shown_ranges) {
				out += " [" + hex(a) + "+" + std::to_string(n) + "] original";
				for (uint32_t j = 0; j < std::min(n, shown_bytes); ++j) out += " " + hex(y[k + j]).substr(6);
				out += " hand-written";
				for (uint32_t j = 0; j < std::min(n, shown_bytes); ++j) out += " " + hex(x[k + j]).substr(6);
			}
			k += n;
		}
	}
	const auto reg = [&](const char* what, uint32_t a, uint32_t b, uint32_t mask) {
		if ((a & mask) != (b & mask)) out += std::string(" ") + what + " original " + hex(b & mask) + " hand-written " + hex(a & mask);
	};
	reg("esp", h.esp, o.esp, ~0u);
	reg("ebx", h.ebx, o.ebx, ~0u);
	reg("ebp", h.ebp, o.ebp, ~0u);
	reg("esi", h.esi, o.esi, ~0u);
	reg("edi", h.edi, o.edi, ~0u);
	switch (d.returns) {
	case rc::ShadowReturns::al: reg("al", h.eax, o.eax, 0xFF); break;
	case rc::ShadowReturns::ax: reg("ax", h.eax, o.eax, 0xFFFF); break;
	case rc::ShadowReturns::eax: reg("eax", h.eax, o.eax, ~0u); break;
	case rc::ShadowReturns::edx_eax:
		reg("eax", h.eax, o.eax, ~0u);
		reg("edx", h.edx, o.edx, ~0u);
		break;
	case rc::ShadowReturns::st0:
		if (h.fpu.top != o.fpu.top) out += " the x87 stack's top";
		else if (std::memcmp(&h.fpu.st[h.fpu.top & 7], &o.fpu.st[o.fpu.top & 7], sizeof h.fpu.st[0]) != 0)
			out += " st0";
		break;
	case rc::ShadowReturns::none: break;
	}
	reg("kept eax", h.eax, o.eax, mask_of(d.keeps_registers, 0));
	reg("kept ecx", h.ecx, o.ecx, mask_of(d.keeps_registers, 1));
	reg("kept edx", h.edx, o.edx, mask_of(d.keeps_registers, 2));
	if (bytes) out = " " + std::to_string(bytes) + " bytes in " + std::to_string(ranges) + " runs:" + out;
	return out;
}

void report() {
	State& s = state();
	for (const auto& [name, n] : s.counts)
		say("summary " + name + ": " + std::to_string(n.same) + " same, " + std::to_string(n.differ) + " differ, " +
		    std::to_string(n.skipped) + " not compared (host calls), " + std::to_string(n.original_outside) +
		    " where only the original calls the host, " + std::to_string(n.grew) + " not compared (memory grew)");
	if (s.log) std::fclose(s.log);
}

void setup() {
	State& s = state();
	s.ready = true;
	const char* names = std::getenv("CIV3R_SHADOW");
	if (!names || !*names) return;
	for (std::string_view rest = names; !rest.empty();) {
		const size_t k = rest.find(',');
		s.names.emplace_back(rest.substr(0, k));
		rest = k == std::string_view::npos ? std::string_view{} : rest.substr(k + 1);
	}
	s.all = std::find(s.names.begin(), s.names.end(), "all") != s.names.end();
	if (const char* limit = std::getenv("CIV3R_SHADOW_LIMIT")) s.limit = static_cast<uint32_t>(std::strtoul(limit, nullptr, 0));
	if (const char* path = std::getenv("CIV3R_SHADOW_LOG")) {
		if (!(s.log = std::fopen(path, "w"))) RC_ERROR("CIV3R_SHADOW_LOG: cannot write %s", path);
	}
	for (uint32_t i = 0; i < civ3_original_count; ++i) {
		const rc::ShadowDesc& d = civ3_originals[i];
		if (s.all || std::find(s.names.begin(), s.names.end(), d.name) != s.names.end()) s.descs[d.name] = &d;
	}
	for (const std::string& n : s.names)
		if (n != "all" && !s.descs.count(n)) RC_ERROR("CIV3R_SHADOW: %s is not a hand-written function", n.c_str());
	rc::at_process_exit(report);
}

} // namespace

void run(rc::Cpu& c, const char* name, rc::HostFn hand_written) {
	State& s = state();
	if (!s.ready) setup();
	// The ranges record's (civ3/state/value_hash.cpp): every call's inputs,
	// but those of the originals' callees, which the hand-written run has.
	if (!s.in_original) state::ranges_call(name, c);
	const auto it = s.descs.find(name);
	if (it == s.descs.end() || s.in_original) {
		hand_written(c);
		return;
	}
	Counts& n = s.counts[name];
	const uint64_t calls = n.same + n.differ + n.skipped + n.original_outside + n.grew;
	if (calls >= s.limit) {
		hand_written(c);
		return;
	}
	const rc::ShadowDesc& d = *it->second;
	const uint32_t entry_esp = c.esp;
	// The snapshots of each depth: a shadowed call in the hand-written run
	// of another is compared too.
	static std::deque<std::pair<Pages, Pages>> snapshots;
	if (snapshots.size() <= static_cast<size_t>(s.depth)) snapshots.resize(s.depth + 1);
	Pages& before = snapshots[s.depth].first;
	Pages& hand = snapshots[s.depth].second;
	++s.depth;
	take(before);
	const rc::Cpu at_entry = c;
	uint64_t host = rc::host_calls();
	hand_written(c);
	if (rc::host_calls() != host) {
		++n.skipped;
		say(std::string(name) + " #" + std::to_string(calls) + ": not compared, it calls host functions");
		--s.depth;
		return;
	}
	take(hand);
	if (hand.regions != before.regions) {
		++n.grew;
		say(std::string(name) + " #" + std::to_string(calls) + ": not compared, the memory grew");
		--s.depth;
		return;
	}
	const rc::Cpu h = c;
	put(before);
	c = at_entry;
	host = rc::host_calls();
	s.in_original = true;
	d.original(c);
	s.in_original = false;
	const bool outside = rc::host_calls() != host;
	const rc::Cpu o = c;
	const std::string diff = compare(d, entry_esp, hand, h, o);
	put(hand);
	c = h;
	if (outside) {
		++n.original_outside;
		say(std::string(name) + " #" + std::to_string(calls) + ": the original calls host functions, the hand-written one does not" + diff);
	} else if (!diff.empty()) {
		++n.differ;
		say(std::string(name) + " #" + std::to_string(calls) + " at entry esp " + hex(entry_esp) + ":" + diff);
	} else {
		++n.same;
	}
	--s.depth;
}

} // namespace civ3::shadow
