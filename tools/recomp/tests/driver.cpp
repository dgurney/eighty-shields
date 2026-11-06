// Differential test driver: runs every recompiled test snippet and the
// original machine code under Unicorn from the same initial state, then
// compares the final states.
//
// Built and fed by tools/recomp/tests (see README.md there). The generated
// translation units define `difftest_functions`, the lifted snippets; the
// spec (a file, or standard input for `-`) lists the tests and their
// initial states:
//
//   L <code base> <code file> <fs base> <region base> <size> ...   memory layout
//   R <addr> <file>                                       the image's initialised data at <addr>: the file's bytes, which
//                                                         the region pages of the tests with opt_image start with
//   T <id> <entry> <opts> [<first>]                       begin a test; its states are numbered from <first> (default 0)
//   K <addr> <mask>                                       compare only these bits of a memory dword
//   G <reg> <mask>                                        compare only these bits of a register
//   U <key> <in> <out>                                    Unicorn's results: the test's key, the earlier ones' file (- for none),
//                                                         and the file to save them to (reference cache)
//   I <page> ...                                          the pages of the test's own code, which its key covers (reference cache)
//   S <seed> <eax> <ecx> <edx> <ebx> <esp> <ebp> <esi> <edi> <eflags>
//   V                                                     the states after this run only while none was compared
//   X <cw> <sw> <tag> <st0> ... <st7>                    x87 state (physical registers, double bits)
//   W <addr> <size>                                       memory override, after the state's F and 0 lines: the line is
//                                                         followed by <size> raw bytes
//   F <addr> <file>                                       memory override: the file's bytes
//   0 <addr> <size>                                       memory override: <size> zero bytes, after the F lines and
//                                                         before the W lines
//   N <hex bytes>                                         x87 instruction for the native oracle
//   C <mask>                                              x87 status word bits to compare
//   Y <addr> <slot>                                       a whole function's return address, and where the call pushes it
//   B <lo> <hi> [writers]                                 memory in [lo, hi) is not compared (a returned function's dead frame),
//                                                         or with `writers` where its last writer in Unicorn's run keeps it (O),
//                                                         return addresses as the game's
//   O <base> <size> <game> <entry> <end> all|keep <offset> <len>...
//                                                         code in [base, base + size] is a copy of the game's at <game>, entered
//                                                         at <entry>, which keeps all its frame or [offset, offset + len) from
//                                                         its entry esp, and what it writes from <end> on (B ... writers)
//   M <blocks> <seconds>                                  the test's own limits (kUnicornBlocks, kLiftedSeconds)
//   A <kinds> <fsw bits>                                  differences allowed as known (tests/known.py)
//   f                                                     opt in to known-fill classification through this allowance's
//                                                         exact initial inputs, path, registers and memory ranges
//   P <st> <mode> <ulps>                                  tolerance on ST(st) after the run (Tol)
//   Q <addr> <ulps>                                       tolerance on a float in memory
//   J <header> <size> <word>...                           a call that may be in the call log more or fewer times, as these
//                                                         words (at <header> the log's count, hash, next dword and end; it
//                                                         keeps <size> bytes)
//   r <mask>                                              general registers that may differ, by kRegNames' bit
//   m <base> <offset> <size>                              memory that may differ: [offset, offset + size) from 0 (base a),
//                                                         from register k's value in the state (base r<k>), from the dword
//                                                         at <addr> after Unicorn's run (base p<addr>), from the dword at
//                                                         register k's value plus <d> after it (base i<k>:<d>), or from any
//                                                         object whose first dword is <vtable> on both sides (base o<vtable>)
//   b <base> <offset> <hex bytes>                         exact initial bytes through register k (r<k>), or through the
//                                                         initial pointer at register k plus d (i<k>:<d>); every b line
//                                                         must match before either implementation runs
//   c <addr>... / <addr>...                               the allowance holds only in states whose Unicorn run ran every
//                                                         address before the slash and none after it (any c line of the
//                                                         variant; without one, every state); =<addr> is one that a block
//                                                         started at, which a jump to it gives and a fall-through does not
//   D <id> <from> <to> ...                                a variant of the test, reported as test <id>: the same states and
//                                                         Unicorn's runs of them, against the lifted code with its calls of each
//                                                         <from> going to the function at <to>; the A, P, Q, J, r, m and c
//                                                         lines after it are its own
//   Z [<addr> ...]                                        run the original's lifted code again on each state the first
//                                                         variant compared, with another fill (check_fill)
//   E                                                     end of test
//
// A state's lines end at the next S, V or E line, where it runs. All numbers are hexadecimal, and all but the W
// lines' bytes text. Output, one line per failing state (up to a limit per test) and one summary line per test:
//
//   F <id> <state> <field>=<lifted>/<reference> ...
//   D <id> <state> <field>=<lifted>/<reference> ...      a state that differs only as the A/P/Q lines allow
//   U <id> <state> <field>=<native>/<unicorn> ...        Unicorn disagrees with the host CPU
//   Z <id> <state> <trapped|inconclusive> status=<lifted>/<reference> fault=<lifted>/<reference> eip=<reference>
//                                                         a state not compared
//   R <id> <passed> <failed> <trapped> <inconclusive> <unicorn-wrong> <known>
//   C <id> <addr>:<size>...                               blocks of the test's own code that Unicorn ran (opt_cover)
//   Q <id> <state>                                         a state whose Unicorn run reached an address of DIFFTEST_REACHES
//   P <id> <microseconds> <cached> <rerun> <foreign>      how long the test's states took, how many had Unicorn's result
//                                                         from the cache, how many of those ran again, and how many
//                                                         reached other code, whose results are not kept
//   G <id> <state> <cause> <field>=<first>/<second> ...  a state whose outcome differs with another fill (Z line), and
//                                                         for the first ones where the original's runs went apart
//   W <id> <checked> <failed> <copies> <masked> <known>   the states run with another fill, those whose outcome
//                                                         differed, those that differed only in copies of it, and
//                                                         those only in what masked readers kept (traced_masked)
//
// A variant prints its own F, D, Z and R lines, under its id. Passed, failed
// and known states are the ones whose final states were compared.
// Trapped states trapped the same way on both sides, so only the kind of trap
// was compared; inconclusive states compared nothing.

#include "rc/guest.h"

#include <nettle/sha2.h>
#include <pthread.h>
#include <nettle/version.h>
#include <unicorn/unicorn.h>

#include "fill.h"

#include <algorithm>
#include <array>
#include <bit>
#include <chrono>
#include <cfloat>
#include <cmath>
#include <csetjmp>
#include <csignal>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <map>
#include <optional>
#include <sstream>
#include <string>
#include <sys/mman.h>
#include <sys/time.h>
#include <type_traits>
#include <unistd.h>
#include <unordered_map>
#include <vector>

struct DifftestFn {
	uint32_t addr;
	rc::HostFn fn;
};
extern const DifftestFn difftest_functions[];
extern const uint32_t difftest_function_count;

namespace {

constexpr uint64_t kSpace = 0x100000000ull + 0x10000; // 4 GiB plus room for accesses that wrap
constexpr uint32_t kPage = 0x1000;
constexpr uint32_t kMagic = 0x3FFFF000;               // return address: stops Unicorn
constexpr uint32_t kExit = 0x0E0E0000;                 // unmapped: where the stubs of exit read (gen_overrides.EXIT)
constexpr uint32_t kGdt = 0x3FFFE000;                 // Unicorn only: descriptors, and the way into user mode
constexpr uint32_t kUserEntry = kGdt + 0x800;          // iretd from the frame at kUserFrame
constexpr uint32_t kUserFrame = kGdt + 0x810;
// Windows' selectors (as lift.py's SEGREG reads them): user-mode code and
// flat data, the TEB in FS, and a ring-0 stack for the way in.
constexpr uint32_t kSelCs = 0x23, kSelData = 0x2B, kSelFs = 0x53, kSelSs0 = 0x18;
// Every state runs under these limits, so code that does not end cannot hang
// the run: Unicorn's in translation blocks, the lifted code's in CPU time. A
// test that runs far longer by design (the DCL's over whole saved games) has
// its own (M line). Unicorn's own instruction limit is not used: the code
// hook it installs loses CF across rep string instructions.
constexpr uint64_t kUnicornBlocks = 2000000;
constexpr time_t kLiftedSeconds = 2;

enum Opt : uint32_t {
	opt_x87 = 1,     // compare the x87 stack, TOP, the control word and the C line's status word bits
	opt_nan_any = 4, // any NaN equals any NaN
	opt_native = 32, // x87 reference is the host CPU running the N bytes, not Unicorn
	opt_func = 64,   // whole functions: random states may not end, so a Unicorn timeout is inconclusive; see TestRun::run_state
	opt_fp_fill = 128, // memory holds many moderate doubles (odd dwords are plausible high halves)
	// In about one state in four, memory holds small values instead of
	// random words, so loops over counts and lists read from memory end.
	opt_small_fill = 256,
	opt_traps = 512, // every state is expected to trap: one that traps the same way on both sides counts as compared
	// Memory that Unicorn last wrote with fst/fstp m32 or m64 compares equal
	// where that float or double is a NaN on both sides: the double model
	// propagates the first of two NaN operands, the x87 the larger, and QEMU
	// does not quiet signalling NaNs that fld loads.
	opt_nan_mem = 1024,
	// No demand pages: an access outside the fixed regions faults, as an
	// access to unmapped memory does in the game (hand-written functions
	// must not read further than the original).
	opt_no_demand = 2048,
	// Note the blocks of the test's own code that Unicorn runs, kept with
	// each state's reference, and print them (C lines): the overrides
	// suite's coverage of the originals (report.function_coverage).
	opt_cover = 4096,
	// The region pages start with the image's initialised data (R lines)
	// where they hold it, as the game's memory does, and with the fill
	// elsewhere: the overrides suite's, whose copies read the image's
	// constants and initialised globals in place.
	opt_image = 8192,
};

struct Region {
	uint32_t base, size;
	bool code;
	uint64_t words = 0; // the words of the regions before it, which fill_regions' generator fills first
};

struct State {
	uint64_t seed = 0;
	uint32_t regs[8] = {};
	uint32_t eflags = 0;
	bool x87 = false;
	uint16_t cw = 0x27F, sw = 0, tag = 0xFFFF;
	uint64_t st[8] = {};
	std::vector<std::pair<uint32_t, std::string>> writes;
	std::vector<std::pair<uint32_t, std::string>> files; // F lines: address, path
	std::vector<std::pair<uint32_t, uint32_t>> zeros;    // 0 lines: address, size
};

// Known differences (tests/known.py): what a state may differ in and still
// count as a known difference instead of a failure.
enum Kind : uint32_t {
	kind_regs = 1,
	kind_mem = 2,
	kind_status = 4,
	kind_st = 8,     // any x87 stack value
	kind_x87ctl = 16, // TOP, control word
	// A float or double Unicorn stored with fst/fstp (see opt_nan_mem) one
	// step from the reference in the subnormal range: the x87 rounds such
	// results twice, to its precision and then to the format.
	kind_fp_range = 32,
};

struct Tol {
	enum Mode : uint32_t { nearest, ulps, trig, tan, unit, range, any } mode = nearest;
	uint32_t st = 0; // relative to the reference's final TOP
	uint32_t n = 0;  // ulps
};

struct MemTol {
	uint32_t addr = 0, n = 0; // a float at addr, within n ulps
};

// Calls that may be in the call log (gen_overrides.record) more or fewer
// times, anywhere: the logs compare as the same with every one of them
// left out, and with as many calls besides them (J lines).
struct Calls {
	uint32_t header = 0, size = 0;
	std::vector<std::vector<uint32_t>> records;
};

// Memory that may differ (m lines): [offset, offset + size) from a base
// that the state or Unicorn's run gives.
struct MemRange {
	enum Base : uint32_t { absolute, reg, ptr, reg_ptr, object } base = absolute;
	uint32_t at = 0;    // the register's index, the pointer's address, or the objects' vtable
	uint32_t at_off = 0; // reg_ptr: the pointer's offset from the register's value
	uint32_t offset = 0, size = 0;
};

// The code that a state's Unicorn run must have run, and must not have, for
// the allowance to hold in it (c lines): a game's bug whose precondition the
// original's own run shows.
struct Ran {
	std::vector<uint32_t> all, none, starts;
};

struct InitialBytes {
	uint32_t reg = 0, pointer_offset = 0, offset = 0;
	bool indirect = false;
	std::string bytes;
};

struct Allow {
	uint32_t kinds = 0;
	uint16_t fsw = 0;
	uint32_t regs = 0; // by kRegNames' index
	std::vector<Tol> st;
	std::vector<MemTol> mem;
	std::vector<MemRange> ranges;
	std::vector<Ran> when;
	std::vector<InitialBytes> initial;
	bool known_fill = false;
	Calls calls;
};

// The call log at the J lines' header without the calls they allow, and the
// number of those left out; false where the log is not whole (it ran out of
// room, or its pointers are not the log's).
bool log_without(const uint8_t* m, const Calls& c, std::vector<uint32_t>& out, uint32_t& left_out) {
	const uint32_t ptr = rc::rd32(m, c.header + 8), end = rc::rd32(m, c.header + 12), start = end - c.size;
	if (ptr < start || ptr >= end || (ptr - start) % 4) return false;
	out.clear();
	left_out = 0;
	for (uint32_t a = start; a < ptr;) {
		const auto at = [&](const std::vector<uint32_t>& r) {
			if (r.size() > (ptr - a) / 4) return false;
			for (size_t k = 0; k < r.size(); ++k)
				if (rc::rd32(m, a + 4 * static_cast<uint32_t>(k)) != r[k]) return false;
			return true;
		};
		const auto r = std::find_if(c.records.begin(), c.records.end(), at);
		if (r != c.records.end()) {
			++left_out;
			a += 4 * static_cast<uint32_t>(r->size());
		} else {
			out.push_back(rc::rd32(m, a));
			a += 4;
		}
	}
	return true;
}

struct Test {
	uint32_t entry = 0, opts = 0;
	// The test itself (its id, no redirect), then its variants (D lines):
	// each runs the lifted code against the same runs of Unicorn's, so that
	// the hand-written function and the recompiled one, which take the
	// original's place in turn, need one run of the original.
	struct Variant {
		uint32_t id = 0;
		std::vector<std::pair<uint32_t, uint32_t>> redirect; // the lifted code's calls of the first go to the second
		Allow allow;
	};
	std::vector<Variant> variants;
	std::string native; // x87 instruction bytes for the native oracle
	uint16_t sw_mask = 0; // status word bits compared (condition codes the instruction defines)
	std::vector<std::pair<uint32_t, uint32_t>> masks; // memory dword address -> compared bits
	uint32_t gpr_mask[8] = {~0u, ~0u, ~0u, ~0u, ~0u, ~0u, ~0u, ~0u};
	uint32_t ret_addr = 0, ret_slot = 0; // Y line
	uint32_t dead_lo = 0, dead_hi = 0;   // B line
	bool dead_writers = false;           // B line: compared by its writers' keeps, return addresses as the game's
	struct Copy {
		uint32_t base, size, game, entry;
		int32_t end;                                     // where its arguments end, from its entry esp
		bool all;                                        // keeps all of its frame
		std::vector<std::pair<int32_t, uint32_t>> keeps; // or these (offset from its entry esp, length)
	};
	std::vector<Copy> copies; // O lines, by base
	std::vector<uint32_t> own; // I line
	size_t first = 0; // the number of the first state
	size_t reserve = SIZE_MAX; // index of the first reserve state
	uint64_t max_blocks = kUnicornBlocks; // M line
	time_t max_seconds = kLiftedSeconds;
	bool fill_check = false; // Z line (check_fill)
	std::vector<uint32_t> masked; // Z line's addresses: the copies' readers that the heap audit lists as masked (check_fill)
};

const char* const kRegNames[8] = {"eax", "ecx", "edx", "ebx", "esp", "ebp", "esi", "edi"};
const int kUcRegs[8] = {UC_X86_REG_EAX, UC_X86_REG_ECX, UC_X86_REG_EDX, UC_X86_REG_EBX,
                        UC_X86_REG_ESP, UC_X86_REG_EBP, UC_X86_REG_ESI, UC_X86_REG_EDI};

std::vector<Region> g_regions;
// The image's initialised data (R lines): its address and bytes, in order.
std::vector<std::pair<uint32_t, std::vector<uint8_t>>> g_image;
std::vector<uint8_t> g_code;
uint32_t g_code_base = 0;
uint32_t g_code_size = 0; // in whole pages
uint32_t g_fs_base = 0;
uint8_t* g_lmem = nullptr; // guest memory seen by the lifted code
uint8_t* g_umem = nullptr; // guest memory seen by Unicorn
uc_engine* g_uc = nullptr;
uc_context* g_uc_clean = nullptr; // CPU state after setup, restored before every run
uint64_t g_gdt[kSelFs / 8 + 1] = {}; // at kGdt (open_unicorn)
void open_unicorn();
std::vector<uint8_t> read_file(const std::string& path);

// ------------------------------------------------------------ helpers

[[noreturn]] void die(const char* msg) {
	std::fprintf(stderr, "driver: %s\n", msg);
	std::exit(2);
}

uint8_t* reserve() {
	// Guest pages are mapped and protected one by one.
	if (sysconf(_SC_PAGESIZE) != kPage) die("needs a host with 4 KiB pages");
	void* p = mmap(nullptr, kSpace, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
	if (p == MAP_FAILED) die("cannot reserve guest space");
	return static_cast<uint8_t*>(p);
}

void commit(uint8_t* space, uint32_t base, uint32_t size) {
	if (mprotect(space + base, size, PROT_READ | PROT_WRITE)) die("mprotect failed");
}

// SplitMix64: a counter, so the generator after n numbers is Rng{s + n * kRngStep}.
constexpr uint64_t kRngStep = 0x9E3779B97F4A7C15ull;
struct Rng {
	uint64_t s;
	uint64_t next() {
		s += kRngStep;
		uint64_t z = s;
		z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
		z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
		return z ^ (z >> 31);
	}
};

// Double <-> x87 80-bit extended (exact).
struct F80 {
	uint64_t mant;
	uint16_t se;
	bool operator==(const F80& o) const { return mant == o.mant && se == o.se; }
};

F80 to_f80(uint64_t bits) {
	const uint16_t sign = (bits >> 63) ? 0x8000 : 0;
	const int exp = static_cast<int>((bits >> 52) & 0x7FF);
	const uint64_t frac = bits & ((1ull << 52) - 1);
	if (exp == 0x7FF) return {0x8000000000000000ull | (frac << 11), static_cast<uint16_t>(sign | 0x7FFF)};
	if (exp == 0) {
		if (!frac) return {0, sign};
		const int sh = __builtin_clzll(frac);
		return {frac << sh, static_cast<uint16_t>(sign | (15372 - sh))};
	}
	return {0x8000000000000000ull | (frac << 11), static_cast<uint16_t>(sign | (exp - 1023 + 16383))};
}

bool is_nan(const F80& v) { return (v.se & 0x7FFF) == 0x7FFF && (v.mant << 1) != 0; }

// Exact where long double holds every x87 value: the x87 format itself on
// x86-64, binary128 on aarch64 Linux. Encodings without the integer bit
// that the x87 rejects as operands (unnormals, pseudo-NaNs and
// pseudo-infinities) are NaNs, as they are in x86's long double.
long double f80_value(const F80& v) {
	const int exp = v.se & 0x7FFF;
	const bool integer_bit = v.mant >> 63;
	long double r;
	if (exp == 0x7FFF || (exp != 0 && !integer_bit)) r = v.mant == 1ull << 63 ? INFINITY : NAN;
	else r = std::ldexp(static_cast<long double>(v.mant), std::max(exp, 1) - 16383 - 63);
	return (v.se & 0x8000) ? -r : r;
}

std::string f80_str(const F80& v) {
	char buf[96];
	std::snprintf(buf, sizeof buf, "%04x:%016llx(%.21Lg)", v.se, static_cast<unsigned long long>(v.mant), f80_value(v));
	return buf;
}

std::string hex8(uint32_t v) {
	char buf[12];
	std::snprintf(buf, sizeof buf, "%08x", v);
	return buf;
}

std::string hex(uint64_t v) {
	char buf[24];
	std::snprintf(buf, sizeof buf, "%llx", static_cast<unsigned long long>(v));
	return buf;
}

// ----------------------------------------------------- demand pages
//
// Game code follows pointers it loaded or computed, which random initial
// states rarely make valid. Instead of faulting, an access to an unmapped
// page outside the fixed regions maps it on that side, filled from the
// state's seed and the page address, so both sides see the same contents
// and the run can still be compared. Pages either side mapped are compared
// like the fixed regions.

constexpr size_t kMaxDemandPages = 256; // accesses per side and state; beyond, they fault

struct DemandPages {
	uint8_t* mem = nullptr;
	int wrap_fd = -1; // lifted side: page 0, also mapped after 4 GiB (see demand_page)
	uint32_t pages[2 * kMaxDemandPages] = {}; // room for the other side's pages too (see diff)
	size_t count = 0;
	uint64_t mapped[(1u << 20) / 64] = {}; // one bit per page
	bool has(uint32_t page) const { return mapped[page >> 18] >> ((page >> 12) & 63) & 1; }
};
DemandPages g_lpages, g_upages;
uint32_t g_uc_mapped = 0; // g_upages.pages[0..g_uc_mapped) are mapped in g_uc
uint64_t g_fill_seed = 0;
uint32_t g_fill_opts = 0;
bool g_no_demand = false; // opt_no_demand
bool g_fill_small = false;

// A mix of pointers into the data region, small signed values and random
// (or, with `small`, small unsigned) words.
void fill_words(uint32_t* p, uint32_t n, Rng& rng, uint32_t opts, bool small) {
	const Region& data = g_regions[0];
	uint32_t k = (opts & opt_fp_fill) ? 0 : difftest::vector_fill(p, n, rng.s, kRngStep, data.base, data.size / 4, small);
	for (; k < n; ++k) {
		const uint64_t x = rng.next();
		if ((opts & opt_fp_fill) && (k & 1) && (x & 4)) {
			// sign, exponent 2^-40..2^40, random mantissa bits
			p[k] = static_cast<uint32_t>((x >> 63) << 31 | (983 + (x >> 8) % 81) << 20 | ((x >> 24) & 0xFFFFF));
			continue;
		}
		switch (x & 3) {
		case 0: p[k] = data.base + static_cast<uint32_t>(((x >> 8) % (data.size / 4)) * 4); break;
		case 1: p[k] = static_cast<uint32_t>(static_cast<int32_t>(static_cast<int8_t>(x >> 8))); break;
		default: p[k] = static_cast<uint32_t>(small ? (x >> 32) % 16 : x >> 32); break;
		}
	}
}

bool fixed_page(uint32_t page) {
	if (page == kMagic || page == kGdt) return true;
	for (const Region& r : g_regions)
		if (page >= r.base && page - r.base < r.size) return true;
	return false;
}

// A demand page's initial words.
void fill_demand_words(uint8_t* p, uint32_t page, uint64_t seed = g_fill_seed) {
	Rng rng{seed ^ (static_cast<uint64_t>(page) * 0xD1B54A32D192ED03ull)};
	fill_words(reinterpret_cast<uint32_t*>(p), kPage / 4, rng, g_fill_opts, g_fill_small);
}

bool demand_page(DemandPages& d, uint32_t page, size_t limit = kMaxDemandPages) {
	if (g_no_demand || fixed_page(page) || d.has(page) || d.count == limit) return false;
	// This runs in the SIGSEGV handler: no allocation.
	if (page == 0 && d.wrap_fd >= 0) {
		// The lifted code does not wrap addresses at 4 GiB, so the page
		// after 4 GiB shows page 0 as well.
		for (uint64_t at : {uint64_t{0}, uint64_t{1} << 32})
			if (mmap(d.mem + at, kPage, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_FIXED, d.wrap_fd, 0) == MAP_FAILED)
				die("cannot map page 0");
	} else if (mprotect(d.mem + page, kPage, PROT_READ | PROT_WRITE)) {
		die("cannot map a demand page");
	}
	fill_demand_words(d.mem + page, page);
	d.pages[d.count++] = page;
	d.mapped[page >> 18] |= uint64_t{1} << ((page >> 12) & 63);
	return true;
}

void release_pages(DemandPages& d) {
	for (size_t k = 0; k < d.count; ++k) {
		if (d.pages[k] == 0 && d.wrap_fd >= 0) {
			for (uint64_t at : {uint64_t{0}, uint64_t{1} << 32})
				if (mmap(d.mem + at, kPage, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED | MAP_NORESERVE, -1, 0) ==
				    MAP_FAILED)
					die("cannot release page 0");
		} else if (mprotect(d.mem + d.pages[k], kPage, PROT_NONE) ||
		           madvise(d.mem + d.pages[k], kPage, MADV_DONTNEED)) {
			die("cannot release a demand page");
		}
		d.mapped[d.pages[k] >> 18] &= ~(uint64_t{1} << ((d.pages[k] >> 12) & 63));
	}
	d.count = 0;
}

// ------------------------------------------------------ region pages
//
// Filling the fixed regions anew for every state took longer than most
// states take to run (the BIG region alone is 16 MiB). Instead their pages
// start every state inaccessible on both sides, and the first access to
// one, by either side or by the driver, fills it with the words that
// filling the whole region would have put there: fill_regions' generator
// is a counter (Rng), so a page's words follow from the state's seed and
// where the page is in the regions. A page that neither side touched holds
// the same words on both, which diff leaves out.

struct RegionPages {
	uint8_t* mem = nullptr;
	std::vector<uint32_t> pages; // filled this state: the first `count`, room for all (none allocated in a handler)
	size_t count = 0;
	uint64_t filled[(1u << 20) / 64] = {}; // one bit per page
	bool has(uint32_t page) const { return filled[page >> 18] >> ((page >> 12) & 63) & 1; }
};
RegionPages g_lregion, g_uregion;

const Region* filled_region(uint32_t page) {
	for (const Region& r : g_regions)
		if (!r.code && page - r.base < r.size) return &r;
	return nullptr;
}

// A region page's initial words: the image's data where the test starts
// from it, which the state holds whatever its fill, and the fill elsewhere.
void region_words(uint8_t* p, const Region& r, uint32_t page, uint64_t seed = g_fill_seed) {
	Rng rng{seed + (r.words + (page - r.base) / 4) * kRngStep};
	fill_words(reinterpret_cast<uint32_t*>(p), kPage / 4, rng, g_fill_opts, g_fill_small);
	if (!(g_fill_opts & opt_image)) return;
	for (const auto& [addr, bytes] : g_image) {
		const uint64_t lo = std::max<uint64_t>(addr, page), hi = std::min<uint64_t>(uint64_t{addr} + bytes.size(), uint64_t{page} + kPage);
		if (lo < hi) std::memcpy(p + (lo - page), bytes.data() + (lo - addr), hi - lo);
	}
}

void init_region_page(RegionPages& z, const Region& r, uint32_t page, bool fill) {
	if (fill) region_words(z.mem + page, r, page);
	z.pages[z.count++] = page;
	z.filled[page >> 18] |= uint64_t{1} << ((page >> 12) & 63);
}

// Without `fill` the caller writes the whole page.
void fill_region_page(RegionPages& z, const Region& r, uint32_t page, bool fill = true) {
	if (mprotect(z.mem + page, kPage, PROT_READ | PROT_WRITE)) die("cannot fill a region page");
	init_region_page(z, r, page, fill);
}

// Fills the pages of [addr, addr + size) that are in the regions.
void fill_region_range(RegionPages& z, uint32_t addr, size_t size, bool overwrite = false) {
	if (!size) return;
	const uint64_t end = uint64_t{addr} + size;
	for (uint64_t page = addr & ~uint64_t{kPage - 1}; page < end;) {
		const uint32_t p = static_cast<uint32_t>(page);
		const Region* r = filled_region(p);
		if (z.has(p) || !r) {
			page += kPage;
			continue;
		}
		const uint64_t hi = std::min(end, uint64_t{r->base} + r->size);
		const uint64_t stop = (hi + kPage - 1) & ~uint64_t{kPage - 1};
		// Large inputs and zero spans need one protection change per region,
		// rather than one syscall per page.
		if (mprotect(z.mem + page, stop - page, PROT_READ | PROT_WRITE)) die("cannot fill region pages");
		for (; page < stop; page += kPage) {
			const uint32_t at = static_cast<uint32_t>(page);
			if (!z.has(at)) init_region_page(z, *r, at, !(overwrite && page >= addr && page + kPage <= end));
		}
	}
}

// A fault on a region page neither filled nor touched this state (on
// SIGSEGV, before anything else).
bool fill_on_fault(const void* addr) {
	const uint8_t* a = static_cast<const uint8_t*>(addr);
	for (RegionPages* z : {&g_lregion, &g_uregion}) {
		if (a < z->mem || a >= z->mem + (uint64_t{1} << 32)) continue;
		const uint32_t page = static_cast<uint32_t>(a - z->mem) & ~(kPage - 1);
		const Region* r = filled_region(page);
		if (!r || z->has(page)) return false;
		fill_region_page(*z, *r, page);
		return true;
	}
	return false;
}

void release_region_pages(RegionPages& z) {
	std::sort(z.pages.begin(), z.pages.begin() + z.count);
	for (size_t k = 0; k < z.count;) {
		size_t n = 1;
		while (k + n < z.count && z.pages[k + n] == z.pages[k] + n * kPage) ++n;
		if (mprotect(z.mem + z.pages[k], n * kPage, PROT_NONE)) die("cannot release region pages");
		for (size_t j = k; j < k + n; ++j) z.filled[z.pages[j] >> 18] &= ~(uint64_t{1} << ((z.pages[j] >> 12) & 63));
		k += n;
	}
	z.count = 0;
}

// ------------------------------------------- the other tests' code
//
// Unicorn's run of a state is kept by the pages of the test's own code (the
// I line, which its key covers) rather than by all of the code, so that a
// change to other tests' code leaves it kept. A run that reaches other code
// is not kept: one that runs it (uc_on_block), reads it (its pages are
// inaccessible on Unicorn's side while Unicorn runs, and on_signal notes
// the first access to each) or touches the code region past the code's
// end, whose pages are code or not as the rest of the code makes them
// (uc_on_invalid). The lifted side sees all of the code, as before.

std::vector<uint8_t> g_own; // per page of the code region (g_code_base to kGdt): the test's own
std::vector<std::pair<uint32_t, uint32_t>> g_foreign; // the code's other pages, as [lo, hi)
volatile sig_atomic_t g_foreign_read = 0;

bool in_code_region(uint64_t a) { return a >= g_code_base && a < kGdt; }

bool own_page(uint64_t a) {
	const uint64_t k = (a - g_code_base) / kPage;
	return in_code_region(a) && k < g_own.size() && g_own[k];
}

void set_own(const std::vector<uint32_t>& pages) {
	g_own.assign((kGdt - g_code_base) / kPage, 0);
	for (uint32_t p : pages)
		if (in_code_region(p)) g_own[(p - g_code_base) / kPage] = 1;
	g_foreign.clear();
	for (uint32_t p = g_code_base; p < g_code_base + g_code_size; p += kPage) {
		if (own_page(p)) continue;
		if (!g_foreign.empty() && g_foreign.back().second == p) g_foreign.back().second += kPage;
		else g_foreign.push_back({p, p + kPage});
	}
}

void protect_foreign(int prot) {
	for (const auto& [lo, hi] : g_foreign)
		if (mprotect(g_umem + lo, hi - lo, prot)) die("cannot protect other tests' code");
}

// A fault on Unicorn's side of another test's code page while Unicorn runs
// (on SIGSEGV): makes it accessible and notes the read.
bool foreign_fault(const void* addr) {
	const uint8_t* a = static_cast<const uint8_t*>(addr);
	if (a < g_umem + g_code_base || a >= g_umem + g_code_base + g_code_size) return false;
	const uint32_t page = static_cast<uint32_t>(a - g_umem) & ~(kPage - 1);
	if (own_page(page)) return false;
	if (mprotect(g_umem + page, kPage, PROT_READ | PROT_WRITE)) die("cannot unprotect other tests' code");
	g_foreign_read = 1;
	return true;
}

// ------------------------------------------------------- lifted side

sigjmp_buf g_jmp;
volatile sig_atomic_t g_in_lifted = 0;
// On x86-64 hosts QEMU's idiv helpers divide on the host, so INT64_MIN / -1
// raises SIGFPE inside Unicorn instead of #DE in the guest.
sigjmp_buf g_uc_jmp;
volatile sig_atomic_t g_in_unicorn = 0;
std::string g_trap;
uint64_t g_fault_addr = 0;

// The host stack the tests run on (main), with a guard page below it.
// Lifted code recurses on the host stack as the guest code does on its own,
// with larger frames: the game gives a guest thread 16 times its guest
// stack (hle::host_stack_for), and so does the driver, for the largest
// guest stack of the tester's layouts (harness.py: STACK_SIZE and
// DEEP_STACK_SIZE).
constexpr size_t kHostStack = 16 * (0x18000 + 0xF8000);
uint8_t* g_stack_guard = nullptr;

void on_signal(int sig, siginfo_t* si, void*) {
	if (sig == SIGSEGV && fill_on_fault(si->si_addr)) return; // retries the access
	// Code that recursed past even that ends its run (on the signal stack),
	// which compares as a trap that Unicorn's run does not have.
	const uint8_t* at = static_cast<const uint8_t*>(si->si_addr);
	if (sig == SIGSEGV && g_in_lifted && at >= g_stack_guard && at < g_stack_guard + kPage) {
		g_trap = "host stack overflow";
		siglongjmp(g_jmp, 1000);
	}
	if (sig == SIGSEGV && g_in_unicorn && foreign_fault(si->si_addr)) return;
	if (g_in_unicorn && sig == SIGFPE) siglongjmp(g_uc_jmp, 1);
	if (sig == SIGPROF && !g_in_lifted) return; // the limit expired just after the code finished
	if (!g_in_lifted) {
		signal(sig, SIG_DFL);
		raise(sig);
		return;
	}
	g_fault_addr = reinterpret_cast<uint8_t*>(si->si_addr) - g_lmem;
	if (sig == SIGSEGV && g_fault_addr < (uint64_t{1} << 32) + kPage &&
	    demand_page(g_lpages, static_cast<uint32_t>(g_fault_addr) & ~(kPage - 1)))
		return; // retries the access
	siglongjmp(g_jmp, sig);
}

// The running variant's redirected calls (Test::Variant).
const std::vector<std::pair<uint32_t, uint32_t>>* g_redirect = nullptr;

rc::HostFn find_fn(uint32_t addr) {
	if (g_redirect)
		for (const auto& [from, to] : *g_redirect)
			if (addr == from) {
				addr = to;
				break;
			}
	const DifftestFn* end = difftest_functions + difftest_function_count;
	const DifftestFn* it = std::lower_bound(difftest_functions, end, addr,
	                                        [](const DifftestFn& f, uint32_t a) { return f.addr < a; });
	return (it != end && it->addr == addr) ? it->fn : nullptr;
}

} // namespace

namespace rc {

void call_indirect(Cpu& c, uint32_t target) {
	resume_if_live(c, target);
	HostFn fn = find_fn(target);
	if (!fn) trap(c, target, "indirect call to an address with no function");
	fn(c);
}

void trap(Cpu&, uint32_t eip, const char* what) {
	char buf[256];
	std::snprintf(buf, sizeof buf, "trap@%x:%s", eip, what);
	g_trap = buf;
	siglongjmp(g_jmp, 1000);
}

} // namespace rc

namespace {

// --------------------------------------------------------------- run

struct FpStore {
	uint32_t addr, size; // a float (4) or a double (8)
};

struct Final {
	std::string status; // "ok", "fault", "de" (divide error), "trap:<what>", ...
	uint32_t regs[8] = {};
	uint16_t cw = 0, sw = 0, tag = 0;
	F80 st[8] = {};
	uint64_t fault = 0;
	bool fault_read = false; // Unicorn only: the fault was a data read
	uint32_t eip = 0;        // Unicorn only: where it stopped
	std::vector<FpStore> fp_stores; // Unicorn only (uc_on_write): float stores no later write overlapped
	bool bad_return = false;         // Unicorn only (Y line): the function returned elsewhere
	bool foreign = false;            // Unicorn only: the run reached other tests' code (not kept)
	// Unicorn only (B ... writers): the runs of dead bytes whose last writer
	// does not keep them, as [lo, hi).
	std::vector<std::pair<uint32_t, uint32_t>> unkept;
};

void release_unicorn_pages() {
	for (uint32_t k = 0; k < g_uc_mapped; ++k)
		if (uc_mem_unmap(g_uc, g_upages.pages[k], kPage) != UC_ERR_OK) die("uc_mem_unmap failed");
	g_uc_mapped = 0;
	release_pages(g_upages);
}

// With `seed`, the bytes that the state does not write are filled from it
// rather than from the state's seed (check_fill).
void fill_regions(const Test& t, const State& s, uint64_t seed, bool unicorn = true) {
	release_pages(g_lpages);
	release_unicorn_pages();
	release_region_pages(g_lregion);
	release_region_pages(g_uregion);
	g_fill_seed = seed;
	g_fill_opts = t.opts;
	g_no_demand = t.opts & opt_no_demand;
	g_fill_small = (t.opts & opt_small_fill) && s.seed % 4 == 0;
	auto write = [](uint32_t addr, const void* data, size_t size) {
		// A whole page of input replaces its fill before anything reads it.
		fill_region_range(g_lregion, addr, size, true);
		std::memcpy(g_lmem + addr, data, size);
	};
	for (const auto& [addr, path] : s.files) {
		const std::vector<uint8_t> bytes = read_file(path);
		write(addr, bytes.data(), bytes.size());
	}
	for (const auto& [addr, size] : s.zeros) {
		fill_region_range(g_lregion, addr, size, true);
		std::memset(g_lmem + addr, 0, size);
	}
	for (const auto& [addr, bytes] : s.writes) write(addr, bytes.data(), bytes.size());
	const uint32_t esp = s.regs[4];
	const uint32_t frame[2] = {s.eflags, kMagic};
	write(esp, frame, sizeof frame);
	// Unicorn starts from the same memory: the pages written so far as they
	// are now, the others as they fill.
	for (size_t k = 0; unicorn && k < g_lregion.count;) {
		const uint32_t page = g_lregion.pages[k];
		size_t n = 1;
		while (k + n < g_lregion.count && g_lregion.pages[k + n] == page + n * kPage) ++n;
		fill_region_range(g_uregion, page, n * kPage, true);
		std::memcpy(g_umem + page, g_lmem + page, n * kPage);
		k += n;
	}
	// Wild pointers reach the driver's pages too: each state starts them
	// afresh, on both sides, so that a store into the descriptors cannot
	// break later runs, and diff compares them.
	const uint32_t user_frame[5] = {t.entry, kSelCs, 0x202, s.regs[4], kSelData};
	for (uint8_t* m : {g_lmem, g_umem}) {
		if (m == g_umem && !unicorn) continue;
		std::memset(m + kMagic, 0, kPage);
		m[kMagic] = 0xF4; // hlt
		std::memset(m + kGdt, 0, kPage);
		std::memcpy(m + kGdt, g_gdt, sizeof g_gdt);
		m[kUserEntry] = 0xCF; // iretd
		std::memcpy(m + kUserFrame, user_frame, sizeof user_frame);
	}
}

void fill_regions(const Test& t, const State& s) { fill_regions(t, s, s.seed); }

Final run_lifted(const Test& t, const State& s, rc::HostFn fn) {
	Final f;
	rc::Cpu c;
	c.mem = g_lmem;
	c.fs_base = g_fs_base;
	// Lifted code reads c.rflags only after a publish: a call or tail jump
	// into a function that reads flags on entry, or a return from one that
	// returns them. Random flags (those split_eflags takes) instead of the
	// all-clear default make a missing publish show.
	c.rflags = static_cast<uint32_t>(Rng{s.seed ^ 0x5DEECE66Dull}.next()) & 0x244CC5u;
	uint32_t* regs[8] = {&c.eax, &c.ecx, &c.edx, &c.ebx, &c.esp, &c.ebp, &c.esi, &c.edi};
	for (int k = 0; k < 8; ++k) *regs[k] = s.regs[k];
	if (s.x87) {
		// The model's representation of the guest's values (rc::nan_flip).
		for (int k = 0; k < 8; ++k) c.fpu.st[k] = rc::nan_flip(std::bit_cast<double>(s.st[k]));
		c.fpu.top = (s.sw >> 11) & 7;
		c.fpu.sw = s.sw & ~0x3800;
		c.fpu.cw = s.cw;
		c.fpu.tw = s.tag;
	}
	g_trap.clear();
	itimerval limit{};
	limit.it_value.tv_sec = t.max_seconds;
	const int sig = sigsetjmp(g_jmp, 1);
	if (sig == 0) {
		g_in_lifted = 1;
		setitimer(ITIMER_PROF, &limit, nullptr);
		fn(c);
		g_in_lifted = 0;
		f.status = "ok";
	} else {
		g_in_lifted = 0;
		if (sig == SIGPROF) {
			f.status = "timeout";
		} else if (sig == 1000) {
			f.status = g_trap.find("divide error") != std::string::npos ? "de" : g_trap;
		} else {
			f.status = "fault";
			f.fault = g_fault_addr;
		}
	}
	const itimerval off{};
	setitimer(ITIMER_PROF, &off, nullptr);
	for (int k = 0; k < 8; ++k) f.regs[k] = *regs[k];
	f.cw = c.fpu.cw;
	f.sw = rc::fsw(c);
	for (int k = 0; k < 8; ++k) f.st[k] = to_f80(std::bit_cast<uint64_t>(rc::nan_flip(c.fpu.st[k])));
	return f;
}

// Where Unicorn keeps the general registers (QEMU's CPUX86State regs, 64
// bits each, in the order of kUcRegs): uc_on_block reads ESP for every
// block, through uc_reg_read in about as long as most blocks take to run.
// uc_reg_read reads the same place, which the hook's helper call has
// brought up to date; run_unicorn checks that it holds the registers after
// every run.
const uint64_t* g_uc_regs = nullptr;

// Finds g_uc_regs: the one place in the process' writable memory that
// holds the registers' values, given distinct random ones.
void find_unicorn_regs() {
	uint32_t vals[8];
	Rng rng{0x7F4A7C159E3779B9ull};
	for (int k = 0; k < 8; ++k) {
		vals[k] = static_cast<uint32_t>(rng.next());
		if (uc_reg_write(g_uc, kUcRegs[k], &vals[k]) != UC_ERR_OK) die("cannot write a register");
	}
	std::ifstream maps("/proc/self/maps");
	std::string line;
	g_uc_regs = nullptr;
	int found = 0;
	while (std::getline(maps, line)) {
		unsigned long long lo = 0, hi = 0;
		char perms[5] = {};
		if (std::sscanf(line.c_str(), "%llx-%llx %4s", &lo, &hi, perms) != 3) continue;
		if (perms[0] != 'r' || perms[1] != 'w' || perms[2] == 'x') continue;
		// Guest memory holds what the tests put there.
		bool guest = false;
		for (const uint8_t* m : {g_lmem, g_umem})
			guest |= lo < reinterpret_cast<uintptr_t>(m) + kSpace && reinterpret_cast<uintptr_t>(m) < hi;
		if (guest) continue;
		const uint64_t* p = reinterpret_cast<const uint64_t*>(lo);
		const uint64_t* end = reinterpret_cast<const uint64_t*>(hi) - 8;
		for (; p <= end; ++p) {
			if (static_cast<uint32_t>(*p) != vals[0]) continue;
			int k = 1;
			while (k < 8 && static_cast<uint32_t>(p[k]) == vals[k]) ++k;
			if (k == 8) g_uc_regs = p, ++found;
		}
	}
	if (found != 1) die("cannot find Unicorn's registers");
}

struct UcHookState {
	int intno = -1;
	uint64_t fault = 0;
	bool faulted = false;
	bool fetch = false; // control left the code (a ret to a value that was not a return address)
	bool read = false;
	uint64_t blocks = 0;
	uint64_t max_blocks = 0;
	bool limit = false; // stopped after max_blocks
	bool foreign = false; // ran or touched code outside the test's own pages
	std::vector<FpStore> fp_stores;
	uint32_t ret_addr = 0, ret_slot = 0; // from the test's Y line
	bool called = false, returned = false, bad_return = false;
	// B ... writers: the test, the frames of copies that are running, as
	// (entry esp, index in copies), the copy the block that runs is in and
	// its frame's entry esp (none: null), and whether each dead byte's last
	// writer keeps it.
	const Test* writers = nullptr;
	std::vector<std::pair<uint32_t, size_t>> frames;
	const Test::Copy* copy = nullptr;
	uint32_t copy_esp = 0;
	// Whether that frame is the first, which the test's own code called.
	bool copy_outermost = false;
	// The esp that code that is no copy (a stub, a callback) was entered
	// with from a copy: what it writes below it is its own frame.
	uint32_t stub_esp = 0;
	// Per dead byte: whether its last writer keeps it, or `unwritten`.
	std::vector<uint8_t> kept;
} g_hook;

// With opt_nan_mem or kind_fp_range: records each fst/fstp m32/m64 store
// (decoded at EIP, which Unicorn keeps exact in memory hooks) and forgets the
// ones a later write overlaps.
void uc_on_write(uc_engine* uc, uc_mem_type, uint64_t address, int size, int64_t, void*) {
	const uint64_t end = address + static_cast<uint64_t>(size);
	std::erase_if(g_hook.fp_stores,
	              [&](const FpStore& f) { return f.addr < end && address < uint64_t{f.addr} + f.size; });
	uint32_t eip = 0;
	uc_reg_read(uc, UC_X86_REG_EIP, &eip);
	const uint8_t* p = g_umem + eip;
	while (std::memchr("\x26\x2e\x36\x3e\x64\x65\x66\x67\xf0\xf2\xf3", *p, 11)) ++p;
	const uint32_t reg = (p[1] >> 3) & 7, fsize = p[0] == 0xD9 ? 4 : p[0] == 0xDD ? 8 : 0;
	if ((reg == 2 || reg == 3) && static_cast<int>(fsize) == size)
		g_hook.fp_stores.push_back({static_cast<uint32_t>(address), fsize});
}

// The copy of a game function whose code `ip` is in, or none.
const Test::Copy* copy_at(const Test& t, uint32_t ip) {
	auto it = std::upper_bound(t.copies.begin(), t.copies.end(), ip,
	                           [](uint32_t a, const Test::Copy& c) { return a < c.base; });
	if (it == t.copies.begin()) return nullptr;
	--it;
	return ip - it->base < it->size ? &*it : nullptr;
}

constexpr uint8_t unwritten = 2;

// B ... writers: notes for each byte of the dead frame a write reaches
// whether its writer keeps it, from the copy the block that runs is in (a
// block never spans two) and that copy's frame. The bytes above the
// arguments of the copy that the test's own code calls, its callers', which
// it writes through pointers, are compared; those that the copies and stubs
// it calls write into the frames above them are read, if at all, by code of
// the test, whose results show it. So is what the test's own code writes,
// but not the frames of the stubs and callbacks, which stand for the HLE's
// imports and the rest of the process: what they push is the tester's own,
// and the HLE leaves nothing below the guest's esp.
void uc_on_dead_write(uc_engine*, uc_mem_type, uint64_t address, int size, int64_t, void*) {
	const Test& t = *g_hook.writers;
	const Test::Copy* c = g_hook.copy;
	for (int k = 0; k < size; ++k) {
		const uint32_t a = static_cast<uint32_t>(address) + static_cast<uint32_t>(k);
		if (a - t.dead_lo >= t.dead_hi - t.dead_lo) continue;
		bool keep = c || !g_hook.stub_esp;
		if (c && !c->all) {
			const auto offset = static_cast<int32_t>(a - g_hook.copy_esp);
			keep = (g_hook.copy_outermost && offset >= c->end) ||
			       std::any_of(c->keeps.begin(), c->keeps.end(),
			                   [&](const auto& r) { return static_cast<uint32_t>(offset - r.first) < r.second; });
		}
		g_hook.kept[a - t.dead_lo] = keep;
	}
}

// The blocks Unicorn ran of the current test's code, with opt_cover: their
// starts and their sizes (QEMU's translation blocks, which run on past a
// branch target that code falls through to). g_run_covered is the current
// run's, which its reference keeps; g_covered all the test's states', kept
// ones too, which TestRun::finish prints.
using Blocks = std::unordered_map<uint32_t, uint32_t>;
Blocks g_covered, g_run_covered;
bool g_cover = false;

void add_blocks(Blocks& to, const std::vector<std::pair<uint32_t, uint32_t>>& blocks) {
	for (const auto& [a, n] : blocks) {
		uint32_t& m = to[a];
		m = std::max(m, n);
	}
}

// The code addresses of DIFFTEST_REACHES (hex, comma-separated), and whether
// Unicorn's run of the current state ran a block that starts at one:
// TestRun::run_state prints a Q line for each such state.
const std::vector<uint32_t> g_reaches = [] {
	std::vector<uint32_t> out;
	if (const char* e = std::getenv("DIFFTEST_REACHES")) {
		std::istringstream in(e);
		for (std::string a; std::getline(in, a, ',');) out.push_back(static_cast<uint32_t>(std::stoul(a, nullptr, 16)));
	}
	return out;
}();
bool g_reached = false;

void uc_on_block(uc_engine* uc, uint64_t address, uint32_t size, void*) {
	if (std::find(g_reaches.begin(), g_reaches.end(), static_cast<uint32_t>(address)) != g_reaches.end()) g_reached = true;
	const bool own = own_page(address);
	if (g_cover && own) {
		uint32_t& n = g_run_covered[static_cast<uint32_t>(address)];
		n = std::max(n, size);
	}
	const uint64_t last = address + std::max(size, 1u) - 1;
	if (in_code_region(address) && !(own && ((address / kPage == last / kPage) || own_page(last))))
		g_hook.foreign = true;
	if (const Test* t = g_hook.writers) {
		// A frame ends when esp rises above its entry esp; a copy's frame
		// starts at its entry, with the return address at esp (once for a
		// loop back to the entry).
		const uint32_t esp = static_cast<uint32_t>(g_uc_regs[4]);
		auto& frames = g_hook.frames;
		while (!frames.empty() && frames.back().first < esp) frames.pop_back();
		// Most blocks stay in the same copy, and both decisions below need
		// the same lookup when a call or return leaves it.
		const Test::Copy* c = g_hook.copy;
		if (!c || address - c->base >= c->size) c = copy_at(*t, static_cast<uint32_t>(address));
		// A stub or callback entered from a running copy; the test's own
		// code, which a returning copy goes back to, is no stub.
		if (g_hook.copy && !c) g_hook.stub_esp = frames.empty() ? 0 : esp;
		g_hook.copy = nullptr;
		if (c) {
			const auto k = static_cast<size_t>(c - t->copies.data());
			if (c->entry == address && (frames.empty() || frames.back() != std::pair{esp, k}))
				frames.push_back({esp, k});
			const auto f = std::find_if(frames.rbegin(), frames.rend(), [&](const auto& x) { return x.second == k; });
			if (f != frames.rend())
				g_hook.copy = c, g_hook.copy_esp = f->first, g_hook.copy_outermost = f == std::prev(frames.rend());
		}
	}
	// The function returns when its return address is popped: the block
	// that follows must be the one at that address.
	if (g_hook.ret_slot && !g_hook.returned) {
		const uint32_t esp = static_cast<uint32_t>(g_uc_regs[4]);
		if (!g_hook.called) {
			g_hook.called = esp == g_hook.ret_slot;
		} else if (esp > g_hook.ret_slot) {
			g_hook.returned = true;
			g_hook.bad_return = address != g_hook.ret_addr;
		}
	}
	if (++g_hook.blocks > g_hook.max_blocks) {
		g_hook.limit = true;
		uc_emu_stop(uc);
	}
}

void uc_on_intr(uc_engine* uc, uint32_t intno, void*) {
	g_hook.intno = static_cast<int>(intno);
	if (std::getenv("DIFFTEST_TRACE")) std::fprintf(stderr, "  uc interrupt %u\n", intno);
	uc_emu_stop(uc);
}

void uc_on_code(uc_engine* uc, uint64_t address, uint32_t size, void*) {
	uint32_t r[8], efl = 0;
	for (int k = 0; k < 8; ++k) uc_reg_read(uc, kUcRegs[k], &r[k]);
	uc_reg_read(uc, UC_X86_REG_EFLAGS, &efl);
	std::fprintf(stderr, "  uc %08llx (%u) eax=%08x ecx=%08x edx=%08x ebx=%08x esp=%08x ebp=%08x esi=%08x edi=%08x efl=%08x\n",
	             static_cast<unsigned long long>(address), size, r[0], r[1], r[2], r[3], r[4], r[5], r[6], r[7], efl);
}

bool uc_on_invalid(uc_engine* uc, uc_mem_type type, uint64_t address, int size, int64_t, void*) {
	for (const uint64_t a : {address, address + static_cast<uint64_t>(std::max(size, 1)) - 1})
		if (in_code_region(a) && !own_page(a)) g_hook.foreign = true;
	if (type == UC_MEM_READ_UNMAPPED || type == UC_MEM_WRITE_UNMAPPED) {
		// The access may start in a mapped page and end in an unmapped one,
		// or wrap around 4 GiB.
		const uint64_t end = address + static_cast<uint64_t>(size) - 1;
		bool mapped = true;
		for (uint64_t page = address & ~uint64_t{kPage - 1}; mapped && page <= end; page += kPage) {
			const uint32_t p = static_cast<uint32_t>(page);
			if (fixed_page(p) || g_upages.has(p)) continue;
			mapped = demand_page(g_upages, p);
			if (mapped) {
				if (uc_mem_map_ptr(uc, p, kPage, UC_PROT_READ | UC_PROT_WRITE, g_umem + p) != UC_ERR_OK)
					die("uc_mem_map_ptr failed");
				++g_uc_mapped;
			}
		}
		if (mapped) return true; // retries the access
	}
	g_hook.faulted = true;
	g_hook.fault = address;
	g_hook.fetch = type == UC_MEM_FETCH_UNMAPPED || type == UC_MEM_FETCH_PROT;
	g_hook.read = type == UC_MEM_READ_UNMAPPED || type == UC_MEM_READ_PROT;
	return false;
}

struct UcF80 {
	uint64_t mant;
	uint16_t se;
	uint8_t pad[6];
};

Final run_unicorn(const Test& t, const State& s) {
	Final f;
	uc_context_restore(g_uc, g_uc_clean);
	for (int k = 0; k < 8; ++k) {
		uint32_t v = s.regs[k];
		uc_reg_write(g_uc, kUcRegs[k], &v);
	}
	// Snippets run in user mode, as the game does: popfd there cannot
	// change IF or IOPL. Unicorn starts in ring 0, and QEMU takes the
	// privilege level from SS, which a register write cannot load with a
	// user-mode selector, so an iretd enters the snippet from kUserFrame
	// (fill_regions).
	uint32_t frame_esp = kUserFrame, eflags = 0x2;
	uc_reg_write(g_uc, UC_X86_REG_ESP, &frame_esp);
	uc_reg_write(g_uc, UC_X86_REG_EFLAGS, &eflags);
	if (s.x87) {
		uint16_t cw = s.cw, sw = s.sw, tag = s.tag;
		uc_reg_write(g_uc, UC_X86_REG_FPCW, &cw);
		uc_reg_write(g_uc, UC_X86_REG_FPSW, &sw);
		for (int k = 0; k < 8; ++k) {
			const F80 v = to_f80(s.st[k]);
			UcF80 u{v.mant, v.se, {}};
			uc_reg_write(g_uc, UC_X86_REG_FP0 + k, &u);
		}
		uc_reg_write(g_uc, UC_X86_REG_FPTAG, &tag);
	}
	g_hook = {};
	g_hook.ret_addr = t.ret_addr;
	g_hook.ret_slot = t.ret_slot;
	g_hook.max_blocks = t.max_blocks;
	g_foreign_read = 0;
	if (sigsetjmp(g_uc_jmp, 1)) {
		// The engine was abandoned in the middle of a helper: replace it.
		g_in_unicorn = 0;
		protect_foreign(PROT_READ | PROT_WRITE);
		f.foreign = g_hook.foreign || g_foreign_read;
		g_uc_mapped = 0;
		release_pages(g_upages);
		open_unicorn();
		f.status = "de";
		return f;
	}
	// A write hook slows every run down, so only the runs that compare
	// float stores have one.
	uc_hook write_hook = 0, dead_hook = 0;
	if ((t.opts & opt_nan_mem) ||
	    std::any_of(t.variants.begin(), t.variants.end(), [](const Test::Variant& v) { return v.allow.kinds & kind_fp_range; }))
		uc_hook_add(g_uc, &write_hook, UC_HOOK_MEM_WRITE, reinterpret_cast<void*>(uc_on_write), nullptr, 1, 0);
	// The write hook makes every store slower, so a test whose copies all
	// keep all they write, which compares the whole frame, has none.
	if (t.dead_writers && std::any_of(t.copies.begin(), t.copies.end(), [](const Test::Copy& c) { return !c.all; })) {
		g_hook.writers = &t;
		g_hook.kept.assign(t.dead_hi - t.dead_lo, unwritten);
		uc_hook_add(g_uc, &dead_hook, UC_HOOK_MEM_WRITE, reinterpret_cast<void*>(uc_on_dead_write), nullptr,
		            t.dead_lo, t.dead_hi - 1);
	}
	protect_foreign(PROT_NONE);
	g_in_unicorn = 1;
	const uc_err err = uc_emu_start(g_uc, kUserEntry, kMagic, 0, 0);
	g_in_unicorn = 0;
	protect_foreign(PROT_READ | PROT_WRITE);
	f.foreign = g_hook.foreign || g_foreign_read;
	if (write_hook) uc_hook_del(g_uc, write_hook);
	if (dead_hook) uc_hook_del(g_uc, dead_hook);
	// The dead bytes that nothing wrote hold what earlier code left there,
	// which no later read that matters reads: a read that did would be of
	// its writer's kept bytes (kept.json), and the call log has the depth of
	// a call into code whose frames those are (frame.Exposure). So they are
	// not compared, however deep or high the hand-written code calls.
	for (uint32_t k = 0; k < g_hook.kept.size(); ++k) {
		if (g_hook.kept[k] == 1) continue;
		const uint32_t a = t.dead_lo + k;
		if (!f.unkept.empty() && f.unkept.back().second == a) ++f.unkept.back().second;
		else f.unkept.push_back({a, a + 1});
	}
	uint32_t& eip = f.eip;
	uc_reg_read(g_uc, UC_X86_REG_EIP, &eip);
	if (g_hook.intno >= 0) {
		f.status = g_hook.intno == 0 ? "de" : "int" + std::to_string(g_hook.intno);
	} else if (g_hook.faulted) {
		f.status = g_hook.fetch ? "wild" : "fault";
		f.fault = g_hook.fault;
		f.fault_read = g_hook.read;
	} else if (err != UC_ERR_OK) {
		f.status = std::string("uc:") + uc_strerror(err);
	} else if (g_hook.limit) {
		f.status = "timeout";
	} else if (eip != kMagic) {
		f.status = "eip:" + hex(eip);
	} else {
		f.status = "ok";
	}
	for (int k = 0; k < 8; ++k) {
		uc_reg_read(g_uc, kUcRegs[k], &f.regs[k]);
		if (static_cast<uint32_t>(g_uc_regs[k]) != f.regs[k]) die("Unicorn's registers moved");
	}
	f.fp_stores = std::move(g_hook.fp_stores);
	f.bad_return = g_hook.bad_return;
	// EFLAGS (and DF) are not read back: Unicorn's lazily computed flags
	// are not reliable after uc_emu_start returns. Snippets observe flags
	// with pushfd instead.
	uc_reg_read(g_uc, UC_X86_REG_FPCW, &f.cw);
	uc_reg_read(g_uc, UC_X86_REG_FPSW, &f.sw);
	uc_reg_read(g_uc, UC_X86_REG_FPTAG, &f.tag);
	for (int k = 0; k < 8; ++k) {
		UcF80 u{};
		uc_reg_read(g_uc, UC_X86_REG_FP0 + k, &u);
		f.st[k] = {u.mant, u.se};
	}
	return f;
}

// ------------------------------------------------------ native x87
//
// x87 instructions without memory operands encode and behave the same in
// 64-bit mode, so the host CPU can run them: frstor the state, run the
// instruction, fnsave the result. Used where QEMU's x87 emulation is known
// to be inexact (partial remainders, transcendentals).

using NativeFn = void (*)(uint8_t* area);
uint8_t* g_jit = nullptr;

void run_native(const Test& t, const State& s, Final& f) {
	if (!g_jit) {
		void* p = mmap(nullptr, 4096, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
		if (p == MAP_FAILED) die("cannot map native code page");
		g_jit = static_cast<uint8_t*>(p);
	}
	uint8_t* code = g_jit;
	size_t n = 0;
	code[n++] = 0xDD, code[n++] = 0x27; // frstor [rdi]
	std::memcpy(code + n, t.native.data(), t.native.size());
	n += t.native.size();
	code[n++] = 0xDD, code[n++] = 0x37; // fnsave [rdi]
	code[n++] = 0xC3;
	alignas(16) uint8_t area[108] = {};
	const uint32_t top = (s.sw >> 11) & 7;
	rc::wr16(area, 0, s.cw);
	rc::wr16(area, 4, s.sw);
	rc::wr16(area, 8, s.tag);
	for (int k = 0; k < 8; ++k) {
		const F80 v = to_f80(s.st[(top + k) & 7]);
		std::memcpy(area + 28 + 10 * k, &v.mant, 8);
		std::memcpy(area + 36 + 10 * k, &v.se, 2);
	}
	reinterpret_cast<NativeFn>(code)(area);
	f.cw = rc::rd16(area, 0);
	f.sw = rc::rd16(area, 4);
	f.tag = rc::rd16(area, 8);
	const uint32_t ntop = (f.sw >> 11) & 7;
	for (int k = 0; k < 8; ++k) {
		F80 v;
		std::memcpy(&v.mant, area + 28 + 10 * k, 8);
		std::memcpy(&v.se, area + 36 + 10 * k, 2);
		f.st[(ntop + k) & 7] = v;
	}
}

// ----------------------------------------------------------- compare

// One unit in the last place of r in a format with `bits` of mantissa.
long double ulp(long double r, int bits, int min_exp) {
	int e = 0;
	std::frexp(r, &e);
	return std::ldexp(1.0L, std::max(e - bits, min_exp));
}

// The lifted double `l` against the reference `r` (64-bit) under a tolerance;
// x0 is the initial ST(0), the argument of a trigonometric instruction.
bool within(const Tol& tol, long double l, long double r, long double x0) {
	if (tol.mode == Tol::any) return true;
	if (tol.mode == Tol::range) {
		// Outside the double range the double model overflows, underflows or
		// rounds to a subnormal: the result is the reference converted to a
		// double, within one subnormal step (rounded twice).
		const long double ar = std::fabs(r);
		if (!std::isfinite(r) || (ar <= DBL_MAX && (ar == 0 || ar >= DBL_MIN))) return false;
		const double d = static_cast<double>(r);
		return l == d || (std::isfinite(l) && std::fabs(l - d) <= 0x1p-1074L);
	}
	// Ulps are counted from the reference rounded to a double.
	const long double rd = static_cast<double>(r);
	if (!std::isfinite(l) || !std::isfinite(rd)) return false;
	if (tol.mode == Tol::nearest) return l == rd;
	long double bound = tol.n * ulp(rd, 53, -1074);
	if (tol.mode == Tol::trig) bound += std::fabs(x0) * 0x1p-64L;
	if (tol.mode == Tol::tan) bound += (1 + std::max(l * l, rd * rd)) * std::fabs(x0) * 0x1p-64L;
	if (tol.mode == Tol::unit) bound += tol.n * 0x1p-52L;
	return std::fabs(l - rd) <= bound;
}

bool mem_within(const MemTol& m, uint32_t lv, uint32_t uv) {
	float l, r;
	std::memcpy(&l, &lv, 4), std::memcpy(&r, &uv, 4);
	return std::isfinite(l) && std::isfinite(r) && std::fabs(l - r) <= m.n * ulp(r, 24, -149);
}

// Whether a dword of a dead frame that differs holds the same return address
// on both sides: in the reference the address in a copy of a game function
// (O lines), in the lifted code the game's address that it stands for, which
// a hand-written function pushes (override.h, civ3::call). Byte writes may
// have overwritten some of its bytes on both sides since, so only the bytes
// that differ have to be the address's, and of those only the `kept` ones
// (B ... writers); the top one always differs where it is kept, as the copies
// are at CODE_BASE and the game's code below 0x01000000. A return address
// can be one past a copy's last byte (a call that never returns).
bool same_return_address(const Test& t, uint32_t lv, uint32_t uv, uint32_t kept) {
	uint32_t differ = 0;
	for (uint32_t k = 0; k < 4; ++k)
		if ((lv ^ uv) >> 8 * k & 0xFF) differ |= 0xFFu << 8 * k;
	differ &= kept;
	if (kept >> 24 == 0xFF && !(differ & 0xFF000000u)) return false;
	for (const Test::Copy& c : t.copies) {
		if (uv - c.base <= c.size && c.game + (uv - c.base) == lv) return true;
		if (differ == ~0u) continue;
		for (uint32_t a = c.base; a - c.base <= c.size; ++a)
			if (!((a ^ uv) & differ) && !((c.game + (a - c.base) ^ lv) & differ)) return true;
	}
	return false;
}

// Appends the differences between the lifted (l) and the reference (u)
// final state to `out`; returns whether any of them is not allowed by
// `allow` (nullptr: none is).
bool diff(const Test& t, const State& s, const Final& l, const Final& u, const Allow* allow, std::string& out) {
	static const Allow strict;
	const Allow& a = allow ? *allow : strict;
	bool bad = false;
	auto add = [&](const std::string& field, const std::string& lv, const std::string& rv, bool ok) {
		out += " " + field + "=" + lv + "/" + rv;
		bad |= !ok;
	};
	for (int k = 0; k < 8; ++k)
		if ((l.regs[k] ^ u.regs[k]) & t.gpr_mask[k])
			add(kRegNames[k], hex(l.regs[k]), hex(u.regs[k]), (a.kinds & kind_regs) || ((a.regs >> k) & 1));
	// The call log, where it differs only in the calls the J lines allow:
	// then its words and its header's count, hash and pointer are not
	// compared word by word.
	uint32_t log_lo = 0, log_hi = 0, log_header = 0;
	if (!a.calls.records.empty()) {
		const Calls& c = a.calls;
		std::vector<uint32_t> lw, uw;
		uint32_t ln = 0, un = 0;
		const uint32_t end = rc::rd32(g_umem, c.header + 12);
		if (rc::rd32(g_lmem, c.header + 12) == end && log_without(g_lmem, c, lw, ln) &&
		    log_without(g_umem, c, uw, un) && lw == uw &&
		    rc::rd32(g_lmem, c.header) - ln == rc::rd32(g_umem, c.header) - un) {
			log_lo = end - c.size, log_hi = end, log_header = c.header;
			if (std::memcmp(g_lmem + c.header, g_umem + c.header, 12) ||
			    std::memcmp(g_lmem + log_lo, g_umem + log_lo, c.size))
				add("allowed-calls", std::to_string(ln), std::to_string(un), true);
		}
	}
	auto in_log = [&](uint32_t w) {
		return log_hi && ((w >= log_lo && w < log_hi) || (w >= log_header && w < log_header + 12));
	};
	// The differing words shown per state (DIFFTEST_SHOW: more, for debugging).
	static const int show = std::getenv("DIFFTEST_SHOW") ? std::atoi(std::getenv("DIFFTEST_SHOW")) : 4;
	int shown = 0;
	bool words_ok = true; // every differing memory word is allowed
	// The bytes of the word at w that the m lines allow to differ.
	auto range_bytes = [&](uint32_t w) {
		uint32_t bytes = 0;
		for (const MemRange& r : a.ranges) {
			if (r.base == MemRange::object) {
				// The byte's object starts `offset` (to `offset + size`) below
				// it, on pages both sides have (the rest of the space is not
				// mapped).
				const auto readable = [](uint32_t a) {
					const uint32_t p = a & ~(kPage - 1), q = (a + 3) & ~(kPage - 1);
					const auto both = [](uint32_t page) {
						return (g_lpages.has(page) || g_lregion.has(page)) && (g_upages.has(page) || g_uregion.has(page));
					};
					return both(p) && both(q);
				};
				for (uint32_t b = 0; b < 4; ++b)
					for (uint32_t k = 0; k < r.size; ++k) {
						const uint32_t base = w + b - r.offset - k;
						if (readable(base) && rc::rd32(g_lmem, base) == r.at && rc::rd32(g_umem, base) == r.at)
							bytes |= 0xFFu << 8 * b;
					}
				continue;
			}
			const uint32_t base = r.base == MemRange::reg       ? s.regs[r.at]
			                      : r.base == MemRange::ptr     ? rc::rd32(g_umem, r.at)
			                      : r.base == MemRange::reg_ptr ? rc::rd32(g_umem, s.regs[r.at] + r.at_off)
			                                                    : 0;
			for (uint32_t b = 0; b < 4; ++b)
				if (w + b - (base + r.offset) < r.size) bytes |= 0xFFu << 8 * b;
		}
		return bytes;
	};
	auto in_mem_tol = [&](uint32_t addr) {
		for (const MemTol& m : a.mem)
			if (addr + 3 >= m.addr && addr < m.addr + 4) return true;
		return false;
	};
	// The bytes of the word at w in reference float stores that are a NaN on
	// both sides (they compare equal), and in ones a kind_fp_range allowance
	// covers (they are a known difference).
	struct StoreBytes {
		uint32_t nan = 0, range = 0;
	};
	auto store_bytes = [&](uint32_t w) {
		StoreBytes out;
		for (const FpStore& f : u.fp_stores) {
			uint32_t bytes = 0;
			for (uint32_t b = 0; b < 4; ++b)
				if (w + b - f.addr < f.size) bytes |= 0xFFu << 8 * b;
			if (!bytes) continue;
			auto rd = [&](const uint8_t* m) {
				return rc::rd32(m, f.addr) | (f.size == 8 ? uint64_t{rc::rd32(m, f.addr + 4)} << 32 : 0);
			};
			const uint64_t lv = rd(g_lmem), uv = rd(g_umem);
			const uint64_t sign = f.size == 4 ? 0x80000000u : 0x8000000000000000u;
			const uint64_t inf = f.size == 4 ? 0x7F800000u : 0x7FF0000000000000u;
			const uint64_t min_normal = f.size == 4 ? 0x800000u : 0x10000000000000u;
			if ((lv & ~sign) > inf && (uv & ~sign) > inf) {
				out.nan |= bytes;
			} else if ((a.kinds & kind_fp_range) && !((lv ^ uv) & sign) && (std::max(lv, uv) & ~sign) <= min_normal &&
			           std::max(lv, uv) - std::min(lv, uv) == 1) {
				out.range |= bytes;
			}
		}
		return out;
	};
	// B ... writers: whether the last writer of a dead byte in Unicorn's run
	// did not keep it.
	auto unkept = [&](uint32_t a) {
		const auto it = std::upper_bound(u.unkept.begin(), u.unkept.end(), a,
		                                 [](uint32_t x, const auto& r) { return x < r.first; });
		return it != u.unkept.begin() && a < std::prev(it)->second;
	};
	auto compare = [&](uint32_t base, uint32_t size) {
		if (std::memcmp(g_lmem + base, g_umem + base, size) == 0) return;
		for (uint32_t w = base; w < base + size; w += 4) {
			uint32_t lv = rc::rd32(g_lmem, w), uv = rc::rd32(g_umem, w);
			if (lv == uv || in_mem_tol(w) || in_log(w)) continue;
			if (w >= t.dead_lo && w < t.dead_hi) {
				// The bytes whose last writers keep them.
				uint32_t kept = 0;
				if (t.dead_writers)
					for (uint32_t b = 0; b < 4; ++b)
						if (!unkept(w + b)) kept |= 0xFFu << 8 * b;
				if (!((lv ^ uv) & kept) || same_return_address(t, lv, uv, kept)) continue;
				lv &= kept, uv &= kept;
			}
			for (const auto& [ma, mask] : t.masks)
				if (ma == w) lv &= mask, uv &= mask;
			const StoreBytes sb = store_bytes(w);
			lv &= ~sb.nan, uv &= ~sb.nan;
			if (lv == uv) continue;
			const bool ok = (a.kinds & kind_mem) || !((lv ^ uv) & ~(sb.range | range_bytes(w)));
			words_ok &= ok;
			if (shown++ < show) add("[" + hex(w) + "]", hex(lv), hex(uv), ok);
		}
	};
	// A page only one side touched holds its initial contents on the other
	// (the compiled code may drop a load that the CPU performs).
	for (size_t k = 0; k < g_lpages.count; ++k) demand_page(g_upages, g_lpages.pages[k], 2 * kMaxDemandPages);
	for (size_t k = 0; k < g_upages.count; ++k) demand_page(g_lpages, g_upages.pages[k], 2 * kMaxDemandPages);
	// So does a region page; one that neither side touched holds the same
	// words on both (fill_region_page).
	for (size_t k = 0; k < g_lregion.count; ++k) fill_region_range(g_uregion, g_lregion.pages[k], kPage);
	for (size_t k = 0; k < g_uregion.count; ++k) fill_region_range(g_lregion, g_uregion.pages[k], kPage);
	const auto filled = g_lregion.pages.begin(), filled_end = filled + g_lregion.count;
	std::sort(filled, filled_end);
	for (const Region& r : g_regions) {
		// Both mappings reject stores into code. Comparing it for every
		// state only rereads the same immutable bytes.
		if (r.code) continue;
		for (auto p = std::lower_bound(filled, filled_end, r.base); p != filled_end && *p - r.base < r.size; ++p)
			compare(*p, kPage);
	}
	compare(kMagic, kPage);
	compare(kGdt, kPage);
	for (size_t k = 0; k < g_lpages.count; ++k) compare(g_lpages.pages[k], kPage);
	if (shown > 4) add("mem-words", std::to_string(shown), "", words_ok);
	for (const MemTol& m : a.mem) {
		const uint32_t lv = rc::rd32(g_lmem, m.addr), uv = rc::rd32(g_umem, m.addr);
		if (lv != uv) add("m32[" + hex(m.addr) + "]", hex(lv), hex(uv), mem_within(m, lv, uv));
	}
	if (t.opts & opt_x87) {
		const uint32_t ltop = (l.sw >> 11) & 7, utop = (u.sw >> 11) & 7;
		if (ltop != utop) add("top", hex(ltop), hex(utop), a.kinds & kind_x87ctl);
		if (const uint16_t d = (l.sw ^ u.sw) & t.sw_mask) add("fsw", hex(l.sw), hex(u.sw), !(d & ~a.fsw));
		if (l.cw != u.cw) add("fcw", hex(l.cw), hex(u.cw), a.kinds & kind_x87ctl);
		double x0 = 0;
		std::memcpy(&x0, &s.st[(s.sw >> 11) & 7], 8);
		for (int k = 0; k < 8; ++k) {
			if (((u.tag >> (2 * k)) & 3) == 3) continue; // empty in Unicorn
			if (l.st[k] == u.st[k]) continue;
			if ((t.opts & opt_nan_any) && is_nan(l.st[k]) && is_nan(u.st[k])) continue;
			const uint32_t rel = (k - utop) & 7;
			bool ok = a.kinds & kind_st;
			for (const Tol& tol : a.st)
				ok |= tol.st == rel && within(tol, f80_value(l.st[k]), f80_value(u.st[k]), x0);
			add("st" + std::to_string(rel) + "(p" + std::to_string(k) + ")", f80_str(l.st[k]), f80_str(u.st[k]), ok);
		}
	}
	return bad;
}

// ------------------------------------------------------ reference cache
//
// Unicorn's runs take most of a run's time, and one depends only on the
// state, the code and the driver (the U line's test key and state_key), so
// its result can come from an earlier run. The cache keeps its Final and the
// pages it touched, with the words that differ from the page's initial ones,
// or for a page with many, a hash. A state whose reference is in the cache is
// compared as with Unicorn, against the memory its run left, rebuilt; one
// whose lifted run leaves a page that the cache has only as a hash other than
// Unicorn's run did runs again from the start, with Unicorn.

using Digest = std::array<uint8_t, 32>;

struct Sha256 {
	sha256_ctx ctx;
	Sha256() { sha256_init(&ctx); }
	Sha256& add(const void* p, size_t n) {
		sha256_update(&ctx, n, static_cast<const uint8_t*>(p));
		return *this;
	}
	template <class T>
	Sha256& add(const T& v) {
		static_assert(std::is_trivially_copyable_v<T>);
		return add(&v, sizeof v);
	}
	Digest digest() {
		Digest d;
#if NETTLE_VERSION_MAJOR >= 4
		sha256_digest(&ctx, d.data());
#else
		sha256_digest(&ctx, d.size(), d.data());
#endif
		return d;
	}
};

// A page with more changed words than this is kept as a hash, unless it is
// in the test's dead range, which diff compares other than word for word,
// or it made its state run again (restore_reference): the lifted run may
// differ in it in a way that diff allows.
constexpr size_t kMaxChangedWords = 128;

struct TouchedPage {
	uint32_t page;
	std::vector<std::pair<uint16_t, uint32_t>> words; // word index in the page, value
	bool hashed;
	Digest digest; // if hashed
};

struct Reference {
	Final u;
	std::vector<TouchedPage> touched;
	std::vector<std::pair<uint32_t, uint32_t>> blocks; // the run's g_run_covered, sorted
};

struct ReferenceCache {
	bool on = false;
	Digest test{};
	std::unordered_map<std::string, Reference> earlier; // by state_key
	std::string out_path, out;
	// The blocks of the references in `out` (Reference::blocks), each list
	// once: most states of a test reach the same blocks as one before them.
	std::map<std::vector<std::pair<uint32_t, uint32_t>>, uint32_t> blocks;
} g_ref; // the current test's (U line)

std::string state_key(const State& s) {
	Sha256 h;
	h.add(g_ref.test).add(s.seed).add(s.regs).add(s.eflags).add(s.x87);
	if (s.x87) h.add(s.cw).add(s.sw).add(s.tag).add(s.st);
	for (const auto& [addr, path] : s.files) {
		const std::vector<uint8_t> bytes = read_file(path);
		h.add(addr).add(Sha256().add(bytes.data(), bytes.size()).digest());
	}
	for (const auto& [addr, size] : s.zeros) h.add(addr).add(size);
	for (const auto& [addr, bytes] : s.writes) h.add(addr).add(uint64_t{bytes.size()}).add(bytes.data(), bytes.size());
	const Digest d = h.digest();
	return {d.begin(), d.end()};
}

// Right after Unicorn's run, while the lifted side holds only what
// fill_regions wrote.
Reference record_reference(const Test& t, const Final& u, const std::vector<uint32_t>& as_words) {
	Reference r{u, {}};
	alignas(8) uint8_t initial[kPage];
	auto check = [&](uint32_t page, const uint8_t* start) {
		TouchedPage c{page, {}, false, {}};
		const bool hashable = (uint64_t{page} + kPage <= t.dead_lo || page >= t.dead_hi) &&
		                      std::find(as_words.begin(), as_words.end(), page) == as_words.end();
		for (uint32_t k = 0; k < kPage / 4; ++k) {
			if (const uint32_t v = rc::rd32(g_umem, page + 4 * k); v != rc::rd32(start, 4 * k)) {
				c.words.emplace_back(static_cast<uint16_t>(k), v);
				if (hashable && c.words.size() > kMaxChangedWords) {
					c.words.clear();
					c.hashed = true;
					c.digest = Sha256().add(g_umem + page, kPage).digest();
					break;
				}
			}
		}
		r.touched.push_back(std::move(c));
	};
	for (size_t k = 0; k < g_uregion.count; ++k) {
		const uint32_t page = g_uregion.pages[k];
		if (g_lregion.has(page)) {
			check(page, g_lmem + page);
		} else {
			region_words(initial, *filled_region(page), page);
			check(page, initial);
		}
	}
	for (size_t k = 0; k < g_upages.count; ++k) {
		fill_demand_words(initial, g_upages.pages[k]);
		check(g_upages.pages[k], initial);
	}
	// What fill_regions put there (both sides start the same).
	check(kMagic, g_lmem + kMagic);
	check(kGdt, g_lmem + kGdt);
	return r;
}

// After the lifted run, gives Unicorn's side the pages that the run in `r`
// touched, as it left them. A page the cache has only as a hash is the
// lifted side's, if it is the same; the others are added to `differ`, and
// the state has to run again.
bool restore_reference(const Reference& r, std::vector<uint32_t>& differ) {
	alignas(8) uint8_t initial[kPage];
	for (const TouchedPage& c : r.touched) {
		if (filled_region(c.page)) fill_region_range(g_uregion, c.page, kPage);
		else if (!fixed_page(c.page)) demand_page(g_upages, c.page);
		uint8_t* u = g_umem + c.page;
		if (!c.hashed) {
			for (const auto& [k, v] : c.words) rc::wr32(u, 4 * k, v);
			continue;
		}
		const uint8_t* l = g_lmem + c.page;
		if (!fixed_page(c.page) && !g_lpages.has(c.page)) {
			fill_demand_words(initial, c.page);
			l = initial;
		}
		if (Sha256().add(l, kPage).digest() != c.digest) differ.push_back(c.page);
		else std::memcpy(u, l, kPage);
	}
	return differ.empty();
}

template <class T>
void put(std::string& out, const T& v) {
	static_assert(std::is_trivially_copyable_v<T>);
	out.append(reinterpret_cast<const char*>(&v), sizeof v);
}

void put_varint(std::string& out, uint32_t v) {
	for (; v >= 0x80; v >>= 7) out += static_cast<char>(v | 0x80);
	out += static_cast<char>(v);
}

// A file of references starts with kBlocksReset, a key that no state's has:
// the lists of blocks are numbered from there (save_reference), and the
// harness puts the drivers' files one after another.
const std::string kBlocksReset(32, '\0');

void save_reference(const std::string& key, const Reference& r) {
	std::string& o = g_ref.out;
	const Final& u = r.u;
	if (o.empty()) o += kBlocksReset;
	o += key;
	put(o, static_cast<uint32_t>(u.status.size()));
	o += u.status;
	put(o, u.regs), put(o, u.cw), put(o, u.sw), put(o, u.tag);
	for (const F80& v : u.st) put(o, v.mant), put(o, v.se);
	put(o, u.fault), put(o, u.fault_read), put(o, u.eip), put(o, u.bad_return);
	put(o, static_cast<uint32_t>(u.fp_stores.size()));
	for (const FpStore& f : u.fp_stores) put(o, f.addr), put(o, f.size);
	put(o, static_cast<uint32_t>(u.unkept.size()));
	for (const auto& [lo, hi] : u.unkept) put(o, lo), put(o, hi);
	// The blocks: 0 and a new list (its size, then each block's start as
	// the distance from the one before and its size), or the number of a
	// list written before in this file, plus one.
	if (const auto it = g_ref.blocks.find(r.blocks); it != g_ref.blocks.end()) {
		put_varint(o, it->second + 1);
	} else {
		put_varint(o, 0);
		put_varint(o, static_cast<uint32_t>(r.blocks.size()));
		uint32_t last = 0;
		for (const auto& [a, n] : r.blocks) put_varint(o, a - last), put_varint(o, n), last = a;
		g_ref.blocks.emplace(r.blocks, static_cast<uint32_t>(g_ref.blocks.size()));
	}
	put(o, static_cast<uint32_t>(r.touched.size()));
	for (const TouchedPage& c : r.touched) {
		put(o, c.page), put(o, c.hashed);
		if (c.hashed) {
			put(o, c.digest);
		} else {
			put(o, static_cast<uint32_t>(c.words.size()));
			for (const auto& [k, v] : c.words) put(o, k), put(o, v);
		}
	}
}

// The references an earlier run saved to `path`, if it did.
void load_references(const std::string& path) {
	std::ifstream f(path, std::ios::binary);
	if (!f) return;
	const std::string data{std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>()};
	size_t at = 0;
	auto get = [&](void* p, size_t n) {
		if (data.size() - at < n) die(("cut short (--fresh makes it anew): " + path).c_str());
		std::memcpy(p, data.data() + at, n);
		at += n;
	};
	auto varint = [&] {
		uint32_t v = 0;
		for (int shift = 0;; shift += 7) {
			uint8_t b = 0;
			get(&b, 1);
			v |= uint32_t{b & 0x7Fu} << shift;
			if (!(b & 0x80)) return v;
		}
	};
	std::vector<std::vector<std::pair<uint32_t, uint32_t>>> lists; // since the last kBlocksReset
	while (at < data.size()) {
		std::string key(32, '\0');
		get(key.data(), key.size());
		if (key == kBlocksReset) {
			lists.clear();
			continue;
		}
		Reference r;
		Final& u = r.u;
		uint32_t n = 0;
		get(&n, sizeof n);
		u.status.resize(n);
		get(u.status.data(), n);
		get(u.regs, sizeof u.regs), get(&u.cw, 2), get(&u.sw, 2), get(&u.tag, 2);
		for (F80& v : u.st) get(&v.mant, 8), get(&v.se, 2);
		get(&u.fault, sizeof u.fault), get(&u.fault_read, 1), get(&u.eip, 4), get(&u.bad_return, 1);
		get(&n, sizeof n);
		u.fp_stores.resize(n);
		for (FpStore& fs : u.fp_stores) get(&fs.addr, 4), get(&fs.size, 4);
		get(&n, sizeof n);
		u.unkept.resize(n);
		for (auto& [lo, hi] : u.unkept) get(&lo, 4), get(&hi, 4);
		if (const uint32_t list = varint(); list == 0) {
			r.blocks.resize(varint());
			uint32_t last = 0;
			for (auto& [a, size] : r.blocks) a = last += varint(), size = varint();
			lists.push_back(r.blocks);
		} else if (list <= lists.size()) {
			r.blocks = lists[list - 1];
		} else {
			die(("a list of blocks that is not there (--fresh makes it anew): " + path).c_str());
		}
		get(&n, sizeof n);
		r.touched.resize(n);
		for (TouchedPage& c : r.touched) {
			get(&c.page, 4), get(&c.hashed, 1);
			if (c.hashed) {
				get(c.digest.data(), c.digest.size());
				continue;
			}
			get(&n, sizeof n);
			c.words.resize(n);
			for (auto& [k, v] : c.words) get(&k, 2), get(&v, 4);
		}
		g_ref.earlier.insert_or_assign(std::move(key), std::move(r));
	}
}

// ------------------------------------------------------- the second fill
//
// The bytes a state does not write hold the fill (fill_regions), random
// words that no game gives the code. A state whose outcome depends on them
// reads garbage, whether or not the original crashes on it (README.md,
// "Reachable states"). With the Z line, each state that the test's first
// variant compared (the original's lifted code against Unicorn's run of the
// original) keeps that lifted run and runs it once with another fill,
// and fails where the two runs end otherwise: in how they
// ended, their registers, the x87 results, or a byte of memory that either
// run changed or that the state wrote (G line). The lifted code stands for
// the original: it was just found to run this state as the original does,
// it is the recompiler's, which the other suites test instruction by
// instruction, and it is native, so the check adds one lifted run, not
// another of Unicorn's. A byte that both runs left as its fill differs between
// them and is no outcome; a byte that each run copied from the same place
// of its fill is a copy, not a decision (copied_from), and fails nothing.
// For the first failing states of a test, Unicorn runs the original on both
// fills with a trace, which gives where the runs went apart and the last
// read of a byte of the fill before it.

constexpr uint64_t kSecondFill = 0xC2B2AE3D27D4EB4Full;

using PageBytes = std::vector<uint8_t>;

struct FillRun {
	uint64_t seed = 0;
	Final f;
	std::unordered_map<uint32_t, PageBytes> start; // the pages fill_regions wrote, as it left them
	std::unordered_map<uint32_t, PageBytes> end;   // the pages the run touched, as it left them
	void initial(uint32_t page, uint8_t* out) const {
		if (const auto it = start.find(page); it != start.end()) std::memcpy(out, it->second.data(), kPage);
		else if (const Region* r = filled_region(page)) region_words(out, *r, page, seed);
		else fill_demand_words(out, page, seed);
	}
	void final_bytes(uint32_t page, uint8_t* out) const {
		if (const auto it = end.find(page); it != end.end()) std::memcpy(out, it->second.data(), kPage);
		else initial(page, out);
	}
	bool ended() const { return f.status == "ok" || (f.status == "fault" && f.fault == kExit); }
};

void snap(std::unordered_map<uint32_t, PageBytes>& m, uint32_t page) {
	m[page].assign(g_lmem + page, g_lmem + page + kPage);
}

FillRun start_fill(uint64_t seed) {
	FillRun r;
	r.seed = seed;
	for (size_t k = 0; k < g_lregion.count; ++k) snap(r.start, g_lregion.pages[k]);
	snap(r.start, kMagic), snap(r.start, kGdt);
	return r;
}

void finish_fill(FillRun& r, const Final& f) {
	r.f = f;
	for (size_t k = 0; k < g_lregion.count; ++k) snap(r.end, g_lregion.pages[k]);
	for (size_t k = 0; k < g_lpages.count; ++k) snap(r.end, g_lpages.pages[k]);
	snap(r.end, kMagic), snap(r.end, kGdt);
}

FillRun run_fill(const Test& t, const State& s, rc::HostFn fn, uint64_t seed) {
	fill_regions(t, s, seed, false);
	FillRun r = start_fill(seed);
	g_redirect = nullptr;
	finish_fill(r, run_lifted(t, s, fn));
	return r;
}

// Each page either run touched: the initial and final bytes of both.
struct FillPage {
	std::array<uint8_t, kPage> ia, ib, fa, fb;
};

struct FillDiff {
	std::string cause; // status, registers, x87, memory, copy, or none
	std::string fields;
	std::vector<uint32_t> bytes; // differing bytes that are no copies
	size_t copied = 0;           // differing bytes that are copies
	bool more = false;           // more bytes than `bytes` differ, which are no copies
};

// Splits the differing bytes `d` (sorted) into copies of the fill, bytes
// that each run holds from the same other place of its own initial bytes,
// and the others. A copy starts where four differing bytes, none more than
// 16 apart (a struct copied whole, with its padding between fields the
// state wrote, which differ in neither run), are the initial bytes of one
// place in both runs, so that a computed value matches a place of the
// fill by chance once in 2^64, and goes on while the bytes after it are
// at the same shift; fewer bytes are copies only at a shift found so for
// the state, as the tail of a copy whose other bytes the state wrote.
// The differing bytes that no copy explains kept of a state (split_copies).
constexpr size_t kShownBytes = 64;

void split_copies(const std::unordered_map<uint32_t, FillPage>& pages, const std::vector<uint32_t>& d,
                  std::vector<uint32_t>& others, size_t& copied, bool& more) {
	if (d.empty()) return;
	uint32_t cached_page = 1;
	const FillPage* cached = nullptr;
	auto at = [&](uint32_t a) -> const FillPage* {
		if ((a & ~(kPage - 1)) != cached_page) {
			cached_page = a & ~(kPage - 1);
			const auto it = pages.find(cached_page);
			cached = it == pages.end() ? nullptr : &it->second;
		}
		return cached;
	};
	auto match = [&](uint32_t x, uint32_t shift) {
		if (!shift) return false;
		const FillPage* src = at(x + shift);
		if (!src) return false;
		const uint8_t ia = src->ia[(x + shift) & (kPage - 1)], ib = src->ib[(x + shift) & (kPage - 1)];
		const FillPage* dst = at(x);
		return ia == dst->fa[x & (kPage - 1)] && ib == dst->fb[x & (kPage - 1)];
	};
	// The places of the fill, by their initial bytes in both runs: those
	// where the fills differ, which a differing byte's copy is from. Made
	// at the first search.
	std::vector<uint32_t> starts, offsets;
	auto index = [&] {
		starts.assign(0x10001, 0);
		for (const auto& [page, p] : pages)
			for (uint32_t o = 0; o < kPage; ++o)
				if (p.ia[o] != p.ib[o]) ++starts[(uint32_t{p.ia[o]} << 8 | p.ib[o]) + 1];
		for (size_t k = 1; k < starts.size(); ++k) starts[k] += starts[k - 1];
		offsets.resize(starts.back());
		std::vector<uint32_t> next(starts.begin(), starts.end() - 1);
		for (const auto& [page, p] : pages)
			for (uint32_t o = 0; o < kPage; ++o)
				if (p.ia[o] != p.ib[o]) offsets[next[uint32_t{p.ia[o]} << 8 | p.ib[o]]++] = page + o;
	};
	std::vector<uint32_t> known;
	auto search = [&](size_t i) -> uint32_t {
		if (i + 4 > d.size()) return 0;
		for (size_t k = i + 1; k < i + 4; ++k)
			if (d[k] - d[k - 1] > 16) return 0;
		if (starts.empty()) index();
		const FillPage* p = at(d[i]);
		const uint32_t o = d[i] & (kPage - 1), key = uint32_t{p->fa[o]} << 8 | p->fb[o];
		for (uint32_t c = starts[key]; c < starts[key + 1]; ++c) {
			const uint32_t shift = offsets[c] - d[i];
			bool all = true;
			for (size_t k = i; all && k < i + 4; ++k) all = match(d[k], shift);
			if (all) return shift;
		}
		return 0;
	};
	for (size_t i = 0; i < d.size();) {
		uint32_t shift = search(i);
		if (shift) {
			if (std::find(known.begin(), known.end(), shift) == known.end()) known.push_back(shift);
		} else {
			for (const uint32_t k : known)
				if (match(d[i], k)) {
					shift = k;
					break;
				}
		}
		if (!shift) {
			// The state fails: no more is shown of it than its first bytes.
			others.push_back(d[i++]);
			if (others.size() == kShownBytes) {
				more = true;
				return;
			}
			continue;
		}
		size_t j = i + 1;
		while (j < d.size() && d[j] - d[j - 1] <= 16 && match(d[j], shift)) ++j;
		copied += j - i;
		i = j;
	}
}

FillDiff compare_fills(const Test& t, const State& s, const FillRun& a, const FillRun& b,
                       std::unordered_map<uint32_t, FillPage>& pages, const Allow* allow = nullptr) {
	FillDiff out;
	auto add = [&](const std::string& field, const std::string& av, const std::string& bv) {
		out.fields += " " + field + "=" + av + "/" + bv;
	};
	if (a.f.status != b.f.status || (a.f.status == "fault" && a.f.fault != b.f.fault)) {
		out.cause = "status";
		add("status", a.f.status, b.f.status);
		if (a.f.status == "fault" || b.f.status == "fault") add("fault", hex(a.f.fault), hex(b.f.fault));
		return out;
	}
	if (!a.ended()) {
		out.cause = "none"; // both trapped alike, which only a test that expects it compares
		return out;
	}
	if (a.f.status == "ok") {
		for (int k = 0; k < 8; ++k)
			if (((a.f.regs[k] ^ b.f.regs[k]) & t.gpr_mask[k]) && !(allow && (allow->regs >> k & 1))) {
				if (out.cause.empty()) out.cause = "registers";
				add(kRegNames[k], hex(a.f.regs[k]), hex(b.f.regs[k]));
			}
		if (t.opts & opt_x87) {
			// What the function leaves on the x87 stack: the values it pushed
			// beyond what it was given, its TOP, control word and the
			// condition codes the test compares. Popped values are dead.
			const uint32_t ta = (a.f.sw >> 11) & 7, tb = (b.f.sw >> 11) & 7, t0 = (s.sw >> 11) & 7;
			bool x87 = false;
			if (ta != tb) x87 = true, add("top", hex(ta), hex(tb));
			if ((a.f.sw ^ b.f.sw) & t.sw_mask) x87 = true, add("fsw", hex(a.f.sw), hex(b.f.sw));
			if (a.f.cw != b.f.cw) x87 = true, add("fcw", hex(a.f.cw), hex(b.f.cw));
			if (ta == tb)
				for (uint32_t k = 0; k < ((t0 - ta) & 7); ++k) {
					const F80& va = a.f.st[(ta + k) & 7];
					const F80& vb = b.f.st[(ta + k) & 7];
					if (!(va == vb) && !((t.opts & opt_nan_any) && is_nan(va) && is_nan(vb)))
						x87 = true, add("st" + std::to_string(k), f80_str(va), f80_str(vb));
				}
			if (x87 && out.cause.empty()) out.cause = "x87";
		}
	}
	// Memory, byte by byte: a byte differs where its final values do, unless
	// each run left its initial value there (the fill, which differs). The
	// dead frame below the stack is not compared: what a returned function
	// left there is a local, and one that decided something shows in what
	// it decided.
	std::vector<uint32_t> list;
	for (const auto* m : {&a.end, &b.end})
		for (const auto& [page, _] : *m) list.push_back(page);
	std::sort(list.begin(), list.end());
	list.erase(std::unique(list.begin(), list.end()), list.end());
	std::unordered_map<uint32_t, uint32_t> masks(t.masks.begin(), t.masks.end());
	const auto final_word = [&](uint32_t address) {
		uint32_t result = 0;
		PageBytes page(kPage);
		for (uint32_t k = 0; k < 4; ++k) {
			b.final_bytes((address + k) & ~(kPage - 1), page.data());
			result |= uint32_t{page[(address + k) & (kPage - 1)]} << (8 * k);
		}
		return result;
	};
	std::vector<std::pair<uint32_t, uint32_t>> allowed_ranges;
	if (allow)
		for (const MemRange& range : allow->ranges) {
			if (range.base == MemRange::object) continue;
			const uint32_t base = range.base == MemRange::reg ? s.regs[range.at]
				: range.base == MemRange::ptr ? final_word(range.at)
				: range.base == MemRange::reg_ptr ? final_word(s.regs[range.at] + range.at_off) : 0;
			allowed_ranges.push_back({base + range.offset, range.size});
		}
	const auto allowed_byte = [&](uint32_t address) {
		return std::any_of(allowed_ranges.begin(), allowed_ranges.end(), [&](const auto& range) {
			return address - range.first < range.second;
		});
	};
	std::vector<uint32_t> differ;
	for (const uint32_t page : list) {
		FillPage& p = pages[page];
		a.initial(page, p.ia.data()), b.initial(page, p.ib.data());
		a.final_bytes(page, p.fa.data()), b.final_bytes(page, p.fb.data());
		if (p.fa == p.fb) continue;
		for (uint32_t o = 0; o < kPage; ++o) {
			if (!(o & 7)) {
				// Eight bytes at a time where none differs.
				uint64_t fa, fb, ia, ib;
				std::memcpy(&fa, &p.fa[o], 8), std::memcpy(&fb, &p.fb[o], 8);
				std::memcpy(&ia, &p.ia[o], 8), std::memcpy(&ib, &p.ib[o], 8);
				if (fa == fb || (fa == ia && fb == ib)) {
					o += 7;
					continue;
				}
			}
			const uint32_t x = page + o;
			if (x >= t.dead_lo && x < t.dead_hi) continue;
			uint8_t m = 0xFF;
			if (const auto it = masks.find(x & ~3u); it != masks.end()) m = static_cast<uint8_t>(it->second >> 8 * (x & 3));
			if (!((p.fa[o] ^ p.fb[o]) & m)) continue;
			if (!((p.fa[o] ^ p.ia[o]) & m) && !((p.fb[o] ^ p.ib[o]) & m)) continue;
			if (allowed_byte(x)) continue;
			differ.push_back(x);
		}
	}
	bool more = false;
	split_copies(pages, differ, out.bytes, out.copied, more);
	out.more = more;
	int shown = 0;
	uint32_t last = 1;
	for (const uint32_t x : out.bytes) {
		const uint32_t w = x & ~3u;
		if (w == last) continue;
		last = w;
		if (shown++ == 4) break;
		const FillPage& p = pages[w & ~(kPage - 1)];
		const uint32_t o = w & (kPage - 1);
		add("[" + hex8(w) + "]", hex(rc::rd32(p.fa.data(), o)), hex(rc::rd32(p.fb.data(), o)));
	}
	if (!out.bytes.empty()) out.fields += " bytes=" + std::to_string(out.bytes.size()) + (more ? "+" : "");
	if (out.copied) out.fields += " copied=" + std::to_string(out.copied);
	if (out.cause.empty()) out.cause = !out.bytes.empty() ? "memory" : out.copied ? "copy" : "none";
	return out;
}

// Unicorn's run of the original with a trace (trace_fills): the blocks it
// ran, its reads of bytes that differ between the fills and that the run had
// not written yet, and the last writer of each byte.
struct FillTrace {
	const FillRun* a = nullptr;
	const FillRun* b = nullptr;
	std::unordered_map<uint32_t, std::pair<PageBytes, PageBytes>> init; // initial bytes of both, by page
	struct Write {
		uint32_t eip = 0; // 0: not written
		uint32_t reads = 0; // the reads before it
		uint32_t copy_reads = 0; // the copy_reads before it
	};
	std::unordered_map<uint32_t, std::vector<Write>> writer; // by page, per byte: its last write
	std::vector<uint32_t> blocks;
	struct Read {
		size_t at; // the number of blocks run so far: the read is in blocks[at - 1]
		uint32_t eip, addr; // addr: its first byte of the fill
		uint32_t base, size; // the access
	};
	std::vector<Read> reads;
	// The reads that take a byte of the fill, those that also take bytes the
	// run wrote among them: a struct copied a dword at a time takes its
	// padding with the fields beside it (traced_copies).
	std::vector<Read> copy_reads;
	bool unset(uint32_t x) {
		const uint32_t page = x & ~(kPage - 1), o = x & (kPage - 1);
		if (in_code_region(x)) return false;
		if (const auto w = writer.find(page); w != writer.end() && w->second[o].eip) return false;
		auto it = init.find(page);
		if (it == init.end()) {
			PageBytes ia(kPage), ib(kPage);
			a->initial(page, ia.data()), b->initial(page, ib.data());
			it = init.emplace(page, std::pair{std::move(ia), std::move(ib)}).first;
		}
		return it->second.first[o] != it->second.second[o];
	}
} * g_fill_trace = nullptr;

void trace_on_block(uc_engine*, uint64_t address, uint32_t, void*) {
	g_fill_trace->blocks.push_back(static_cast<uint32_t>(address));
}

// A read that also takes bytes the run wrote is left out: the compiler loads
// a byte it just stored as a dword and masks the rest (`and eax, 0xff`).
void trace_on_read(uc_engine* uc, uc_mem_type, uint64_t address, int size, int64_t, void*) {
	FillTrace& tr = *g_fill_trace;
	if (tr.copy_reads.size() >= (1u << 22)) return;
	int unset = -1;
	bool wrote = false;
	for (int k = 0; k < size; ++k) {
		const uint32_t x = static_cast<uint32_t>(address + k);
		if (const auto w = tr.writer.find(x & ~(kPage - 1)); w != tr.writer.end() && w->second[x & (kPage - 1)].eip)
			wrote = true;
		else if (unset < 0 && tr.unset(x))
			unset = k;
	}
	if (unset < 0) return;
	uint32_t eip = 0;
	uc_reg_read(uc, UC_X86_REG_EIP, &eip);
	const FillTrace::Read r{tr.blocks.size(), eip, static_cast<uint32_t>(address + unset), static_cast<uint32_t>(address),
	                        static_cast<uint32_t>(size)};
	tr.copy_reads.push_back(r);
	if (!wrote) tr.reads.push_back(r);
}

void trace_on_write(uc_engine* uc, uc_mem_type, uint64_t address, int size, int64_t, void*) {
	uint32_t eip = 0;
	uc_reg_read(uc, UC_X86_REG_EIP, &eip);
	for (int k = 0; k < size; ++k) {
		const uint32_t x = static_cast<uint32_t>(address + k);
		std::vector<FillTrace::Write>& w = g_fill_trace->writer[x & ~(kPage - 1)];
		if (w.empty()) w.resize(kPage);
		w[x & (kPage - 1)] = {eip, static_cast<uint32_t>(g_fill_trace->reads.size()),
		                      static_cast<uint32_t>(g_fill_trace->copy_reads.size())};
	}
}

Final trace_fill(const Test& t, const State& s, const FillRun& a, const FillRun& b, uint64_t seed, FillTrace& tr) {
	tr.a = &a, tr.b = &b;
	fill_regions(t, s, seed);
	g_fill_trace = &tr;
	uc_engine* uc = g_uc;
	uc_hook h[3];
	uc_hook_add(uc, &h[0], UC_HOOK_BLOCK, reinterpret_cast<void*>(trace_on_block), nullptr, 1, 0);
	uc_hook_add(uc, &h[1], UC_HOOK_MEM_READ, reinterpret_cast<void*>(trace_on_read), nullptr, 1, 0);
	uc_hook_add(uc, &h[2], UC_HOOK_MEM_WRITE, reinterpret_cast<void*>(trace_on_write), nullptr, 1, 0);
	const Final u = run_unicorn(t, s);
	if (uc == g_uc)
		for (uc_hook x : h) uc_hook_del(uc, x);
	g_fill_trace = nullptr;
	return u;
}

// Where the original's runs on the two fills went apart (the block before
// the first that differs) and the last read of the fill before it; where
// they ran the same blocks, the last write of the first byte that differs
// and the last read of the fill before it, or for registers alone the last
// read of the fill. Also whether Unicorn's run on the second
// fill ends as the lifted one did.
std::string trace_fills(const Test& t, const State& s, const FillRun& a, const FillRun& b, const FillDiff& d) {
	FillTrace ta, tb;
	const Final ua = trace_fill(t, s, a, b, a.seed, ta);
	const Final ub = trace_fill(t, s, a, b, b.seed, tb);
	std::string out;
	const size_t n = std::min(ta.blocks.size(), tb.blocks.size());
	size_t i = 0;
	while (i < n && ta.blocks[i] == tb.blocks[i]) ++i;
	auto read = [&](const FillTrace::Read& r) { out += " read=" + hex(r.eip) + "@[" + hex8(r.addr) + "]"; };
	if (i < n || ta.blocks.size() != tb.blocks.size()) {
		if (i) out += " branch=" + hex(ta.blocks[i - 1]);
		const auto r = std::find_if(ta.reads.rbegin(), ta.reads.rend(), [&](const FillTrace::Read& x) { return x.at <= i; });
		if (r != ta.reads.rend()) read(*r);
	} else {
		size_t before = ta.reads.size();
		if (!d.bytes.empty()) {
			const uint32_t x = d.bytes[0];
			const auto w = ta.writer.find(x & ~(kPage - 1));
			if (w != ta.writer.end() && w->second[x & (kPage - 1)].eip) {
				const FillTrace::Write& wr = w->second[x & (kPage - 1)];
				out += " write=" + hex(wr.eip) + "@[" + hex8(x & ~3u) + "]";
				before = wr.reads;
			}
		}
		if (before) read(ta.reads[before - 1]);
	}
	// The lifted code stands for the original (check_fill): where Unicorn's
	// run on the second fill ends otherwise, it does not.
	const bool ua_ok = ua.status == a.f.status, ub_ok = ub.status == b.f.status;
	if (!ua_ok || !ub_ok) out += " unicorn=" + ua.status + "/" + ub.status;
	return out;
}

// Whether each differing byte that split_copies could not tell a copy by its
// values (too few bytes at one shift, or one place copied to several, as a
// local's padding into each element of an array it fills) is one by
// Unicorn's run of the original on the state's fill: the last read of the
// fill before the byte's last write took, at one of its bytes, the byte's
// final values of both runs.
bool traced_copies(const Test& t, const State& s, const FillRun& a, const FillRun& b, const FillDiff& d) {
	FillTrace tr;
	trace_fill(t, s, a, b, a.seed, tr);
	for (const uint32_t x : d.bytes) {
		const auto w = tr.writer.find(x & ~(kPage - 1));
		if (w == tr.writer.end() || !w->second[x & (kPage - 1)].eip || !w->second[x & (kPage - 1)].copy_reads) return false;
		const FillTrace::Read& r = tr.copy_reads[w->second[x & (kPage - 1)].copy_reads - 1];
		PageBytes fa(kPage), fb(kPage);
		a.final_bytes(x & ~(kPage - 1), fa.data()), b.final_bytes(x & ~(kPage - 1), fb.data());
		bool found = false;
		for (uint32_t k = 0; !found && k < r.size; ++k) {
			const uint32_t src = r.base + k;
			if (src == x) continue;
			PageBytes ia(kPage), ib(kPage);
			a.initial(src & ~(kPage - 1), ia.data()), b.initial(src & ~(kPage - 1), ib.data());
			found = ia[src & (kPage - 1)] == fa[x & (kPage - 1)] && ib[src & (kPage - 1)] == fb[x & (kPage - 1)];
		}
		if (!found) return false;
	}
	return true;
}

// Whether each differing byte is one that a reader the heap audit lists as
// masked (tools/recomp/data/heap-reads.toml, the test's Z line), or one
// of an unset stack byte whose copy nothing reads (stack-reads.toml), read of
// the fill in the original's run on the first: a field of new heap memory
// whose bits the code changes some of and keeps the rest of as the heap
// held them, which the game masks out of every decision (docs/re/heap.md,
// "Classes"). Such states are counted apart, not hidden.
bool traced_masked(const Test& t, const State& s, const FillRun& a, const FillRun& b, const FillDiff& d) {
	if (t.masked.empty() || d.bytes.empty() || d.more) return false;
	FillTrace tr;
	trace_fill(t, s, a, b, a.seed, tr);
	const auto listed = [&](uint32_t eip) { return std::find(t.masked.begin(), t.masked.end(), eip) != t.masked.end(); };
	for (const uint32_t x : d.bytes) {
		bool read = false;
		for (const FillTrace::Read& r : tr.reads)
			if (r.base <= x && x - r.base < r.size && listed(r.eip)) {
				read = true;
				break;
			}
		// Or a byte that a listed reader's copy wrote: its last write's read
		// before it is such a reader's (data/stack-reads.toml).
		if (!read) {
			const uint32_t page = x & ~(kPage - 1), o = x & (kPage - 1);
			if (const auto w = tr.writer.find(page); w != tr.writer.end() && w->second[o].eip && w->second[o].reads &&
			                                          listed(tr.reads[w->second[o].reads - 1].eip))
				read = true;
		}
		if (!read) return false;
	}
	return true;
}

struct FillCounts {
	int checked = 0, failed = 0, copies = 0, masked = 0;
	int known = 0;
	int traced = 0;
};

void check_fill(const Test& t, const State& s, size_t index, rc::HostFn fn, const FillRun& a,
                FillCounts& n, int max_print, const std::vector<const Allow*>& allowances) {
	const FillRun b = run_fill(t, s, fn, s.seed ^ kSecondFill);
	std::unordered_map<uint32_t, FillPage> pages;
	FillDiff d = compare_fills(t, s, a, b, pages);
	++n.checked;
	if (d.cause == "memory" && !d.more && traced_copies(t, s, a, b, d)) {
		d.copied += d.bytes.size();
		d.bytes.clear();
		d.cause = "copy";
		d.fields = " copied=" + std::to_string(d.copied);
	}
	if (d.cause == "memory" && traced_masked(t, s, a, b, d)) {
		d.cause = "masked";
		d.fields += " masked=" + std::to_string(d.bytes.size());
	}
	if (d.cause == "none") return;
	if (d.cause != "copy" && d.cause != "masked")
		for (const Allow* allowance : allowances) {
			std::unordered_map<uint32_t, FillPage> narrowed_pages;
			const FillDiff narrowed = compare_fills(t, s, a, b, narrowed_pages, allowance);
			if (narrowed.cause == "none" || narrowed.cause == "copy") {
				++n.known;
				std::printf("G %x %zx known%s\n", t.variants[0].id, index, d.fields.c_str());
				return;
			}
		}
	if (d.cause == "copy") {
		++n.copies;
	} else if (d.cause == "masked") {
		++n.masked;
	} else {
		++n.failed;
	}
	// DIFFTEST_FILL_TRACES: how many of a test's failing states are traced.
	static const int traces = std::getenv("DIFFTEST_FILL_TRACES") ? std::atoi(std::getenv("DIFFTEST_FILL_TRACES")) : max_print;
	std::string where;
	if (d.cause != "copy" && d.cause != "masked" && n.traced++ < traces) where = trace_fills(t, s, a, b, d);
	std::printf("G %x %zx %s%s%s\n", t.variants[0].id, index, d.cause.c_str(), d.fields.c_str(), where.c_str());
}

// -------------------------------------------------------------- spec

std::vector<uint8_t> read_file(const std::string& path) {
	std::ifstream f(path, std::ios::binary | std::ios::ate);
	if (!f) die(("cannot open " + path).c_str());
	std::vector<uint8_t> bytes(static_cast<size_t>(f.tellg()));
	f.seekg(0);
	if (!f.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size())))
		die(("cannot read " + path).c_str());
	return bytes;
}

uint64_t hx(const std::string& s) { return std::strtoull(s.c_str(), nullptr, 16); }

std::string unhex(const std::string& s) {
	auto digit = [](char c) { return c <= '9' ? c - '0' : (c | 0x20) - 'a' + 10; };
	std::string out(s.size() / 2, '\0');
	for (size_t k = 0; k < out.size(); ++k) out[k] = static_cast<char>(digit(s[2 * k]) << 4 | digit(s[2 * k + 1]));
	return out;
}

void setup(const std::string& layout_line) {
	std::istringstream in(layout_line);
	std::string tag, code_file, base, size;
	in >> tag >> base >> code_file >> size;
	g_code_base = static_cast<uint32_t>(hx(base));
	g_fs_base = static_cast<uint32_t>(hx(size));
	g_code = read_file(code_file);
	uint64_t words = 0;
	while (in >> base >> size) {
		g_regions.push_back({static_cast<uint32_t>(hx(base)), static_cast<uint32_t>(hx(size)), false, words});
		words += g_regions.back().size / 4;
	}
	const uint32_t code_size = g_code_size = (static_cast<uint32_t>(g_code.size()) + 0xFFF) & ~0xFFFu;
	g_regions.push_back({g_code_base, code_size, true});

	g_lmem = reserve();
	g_umem = reserve();
	g_lpages.mem = g_lmem;
	g_upages.mem = g_umem;
	g_lpages.wrap_fd = memfd_create("difftest-page0", 0);
	if (g_lpages.wrap_fd < 0 || ftruncate(g_lpages.wrap_fd, kPage)) die("cannot create the page 0 file");
	// The other regions' pages are filled as they are touched.
	commit(g_lmem, g_code_base, code_size);
	commit(g_umem, g_code_base, code_size);
	g_lregion.mem = g_lmem;
	g_uregion.mem = g_umem;
	g_lregion.pages.resize(words * 4 / kPage);
	g_uregion.pages.resize(words * 4 / kPage);
	std::memcpy(g_lmem + g_code_base, g_code.data(), g_code.size());
	std::memcpy(g_umem + g_code_base, g_code.data(), g_code.size());
	// The return address page holds a hlt; Unicorn stops before reaching it.
	// It and the GDT page exist (identically, see run_unicorn) on both sides.
	for (uint8_t* m : {g_lmem, g_umem}) {
		commit(m, kMagic, 0x1000);
		commit(m, kGdt, 0x1000);
	}
	open_unicorn();
	// Code is read-only on both sides, so a stray write faults on both
	// instead of changing later tests.
	if (mprotect(g_lmem + g_code_base, g_regions.back().size, PROT_READ)) die("mprotect failed");

	struct sigaction sa{};
	sa.sa_sigaction = on_signal;
	sa.sa_flags = SA_SIGINFO | SA_NODEFER | SA_ONSTACK;
	sigaction(SIGPROF, &sa, nullptr);
	// The time limit must not interrupt a demand page being mapped.
	sigaddset(&sa.sa_mask, SIGPROF);
	sigaction(SIGSEGV, &sa, nullptr);
	sigaction(SIGBUS, &sa, nullptr);
	sigaction(SIGFPE, &sa, nullptr);
}

void open_unicorn() {
	if (uc_open(UC_ARCH_X86, UC_MODE_32, &g_uc) != UC_ERR_OK) die("uc_open failed");
	for (const Region& r : g_regions)
		if (uc_mem_map_ptr(g_uc, r.base, r.size, r.code ? UC_PROT_READ | UC_PROT_EXEC : UC_PROT_READ | UC_PROT_WRITE,
		                   g_umem + r.base) != UC_ERR_OK)
			die("uc_mem_map_ptr failed");
	if (uc_mem_map_ptr(g_uc, kMagic, 0x1000, UC_PROT_ALL, g_umem + kMagic) != UC_ERR_OK) die("uc_mem_map_ptr failed");

	// Unicorn has no FS base register in 32-bit mode: load FS from a GDT,
	// which also holds the user-mode descriptors (run_unicorn).
	auto desc = [](uint32_t base, uint32_t access) {
		const uint64_t limit = 0xFFFFF;
		return (limit & 0xFFFF) | (static_cast<uint64_t>(base & 0xFFFFFF) << 16) | (static_cast<uint64_t>(access) << 40) |
		       (((limit >> 16) & 0xF) << 48) | (0xCull << 52) | (static_cast<uint64_t>(base >> 24) << 56);
	};
	g_gdt[kSelSs0 / 8] = desc(0, 0x93); // ring-0 data
	g_gdt[kSelCs / 8] = desc(0, 0xFB);  // user code
	g_gdt[kSelData / 8] = desc(0, 0xF3);
	g_gdt[kSelFs / 8] = desc(g_fs_base, 0xF3);
	std::memcpy(g_umem + kGdt, g_gdt, sizeof g_gdt);
	if (uc_mem_map_ptr(g_uc, kGdt, 0x1000, UC_PROT_ALL, g_umem + kGdt) != UC_ERR_OK) die("uc_mem_map_ptr failed");
	uc_x86_mmr gdtr{0, kGdt, sizeof g_gdt - 1, 0};
	uc_reg_write(g_uc, UC_X86_REG_GDTR, &gdtr);
	// Data segments must be user-mode ones before the iretd, which would
	// clear them otherwise.
	for (const auto& [reg, sel] : {std::pair{UC_X86_REG_SS, kSelSs0}, {UC_X86_REG_DS, kSelData},
	                               {UC_X86_REG_ES, kSelData}, {UC_X86_REG_GS, kSelData}, {UC_X86_REG_FS, kSelFs}})
		if (uc_reg_write(g_uc, reg, &sel) != UC_ERR_OK) die("cannot load a segment register");

	// An exception that stops emulation is never delivered, so QEMU would
	// treat the next one as a double fault; every run starts from this state.
	uc_context_alloc(g_uc, &g_uc_clean);
	uc_context_save(g_uc, g_uc_clean);
	find_unicorn_regs();

	uc_hook h1, h2, h3, h4;
	uc_hook_add(g_uc, &h1, UC_HOOK_INTR, reinterpret_cast<void*>(uc_on_intr), nullptr, 1, 0);
	uc_hook_add(g_uc, &h4, UC_HOOK_BLOCK, reinterpret_cast<void*>(uc_on_block), nullptr, 1, 0);
	if (std::getenv("DIFFTEST_TRACE")) uc_hook_add(g_uc, &h3, UC_HOOK_CODE, reinterpret_cast<void*>(uc_on_code), nullptr, 1, 0);
	uc_hook_add(g_uc, &h2, UC_HOOK_MEM_INVALID, reinterpret_cast<void*>(uc_on_invalid), nullptr, 1, 0);
}

// A test's run, a state at a time as the spec gives them: the tester makes
// each as the driver runs the one before, and a part of a test can have
// thousands of states of a world each, which are never held together.
class TestRun {
public:
	TestRun(const Test& t, int max_print) : t(t), max_print(max_print), fn(find_fn(t.entry)) {
		if (!fn) {
			// Once for the test, if its states are split over several specs.
			for (const Test::Variant& v : t.variants) {
				if (t.first == 0) std::printf("F %x 0 missing-function=%x/\nR %x 0 1 0 0 0 0\n", v.id, t.entry, v.id);
				else std::printf("R %x 0 0 0 0 0 0\n", v.id);
			}
			return;
		}
		counts.resize(t.variants.size());
		set_own(t.own);
		g_cover = t.opts & opt_cover;
	}

	void state(const State& s) {
		const size_t k = next++;
		if (!fn || (k >= t.reserve && std::all_of(counts.begin(), counts.end(), [&](const Counts& n) { return compared(n) > 0; })))
			return;
		const auto start = std::chrono::steady_clock::now();
		run_state(s, k);
		took += std::chrono::steady_clock::now() - start;
	}

	void finish();

private:
	struct Counts {
		int pass = 0, fail = 0, trapped = 0, inconclusive = 0, uc_wrong = 0, known = 0;
	};
	bool compared(const Counts& n) const {
		return n.pass + n.fail + n.known + ((t.opts & opt_traps) ? n.trapped : 0);
	}
	void run_state(const State& s, size_t k);

	const Test& t;
	const int max_print;
	const rc::HostFn fn;
	std::vector<Counts> counts;
	int cached = 0, rerun = 0; // states whose reference was in the cache, and runs of them again
	int foreign = 0;           // states whose Unicorn run reached other tests' code
	FillCounts fills;
	size_t next = 0; // the number of the next state, from the test's first
	// The time of its states, not of the waits for them.
	std::chrono::steady_clock::duration took{};
};

void TestRun::run_state(const State& s, size_t k) {
	fill_regions(t, s);
	// Capture the predicate before either implementation can change an input
	// pointer or the string it points to. An unmapped input cannot match.
	const auto readable = [&](uint32_t address, size_t size) {
		const uint64_t end = uint64_t{address} + size;
		if (end > (uint64_t{1} << 32)) return false;
		for (uint64_t page = address & ~uint64_t{kPage - 1}; page < end; page += kPage)
			if (!filled_region(static_cast<uint32_t>(page))) return false;
		fill_region_range(g_lregion, address, size);
		return true;
	};
	std::vector<bool> initial_matches;
	for (const Test::Variant& variant : t.variants) {
		initial_matches.push_back(std::all_of(variant.allow.initial.begin(), variant.allow.initial.end(), [&](const InitialBytes& condition) {
			uint32_t address = s.regs[condition.reg];
			if (condition.indirect) {
				address += condition.pointer_offset;
				if (!readable(address, 4)) return false;
				address = rc::rd32(g_lmem, address);
			}
			address += condition.offset;
			return readable(address, condition.bytes.size()) &&
			       !std::memcmp(g_lmem + address, condition.bytes.data(), condition.bytes.size());
		}));
	}
	std::string key;
	const Reference* earlier = nullptr;
	if (g_ref.on) {
		key = state_key(s);
		if (auto it = g_ref.earlier.find(key); it != g_ref.earlier.end()) earlier = &it->second, ++cached;
	}
	if (earlier) {
		save_reference(key, *earlier);
		add_blocks(g_covered, earlier->blocks);
	}
	// Unicorn's run that the first variant made, which the others are
	// compared against as against a kept one.
	std::optional<Reference> made;
	// The blocks of Unicorn's run of the state, which a variant's c lines
	// ask after.
	std::vector<std::pair<uint32_t, uint32_t>> ran = earlier ? earlier->blocks : std::vector<std::pair<uint32_t, uint32_t>>{};
	// Whether the first variant's lifted run, the original's, called
	// through a pointer to no function: a state whose garbage the
	// original calls, which the others are not compared on either.
	bool garbage_call = false;
	std::optional<FillRun> first_fill;
	std::vector<const Allow*> fill_allowances;
	const int compared_before = counts[0].pass + counts[0].known;
	for (size_t v = 0; v < t.variants.size(); ++v) {
		const Test::Variant& var = t.variants[v];
		Counts& n = counts[v];
		// Every state not compared: a whole function's state that the
		// original does not run to its end is one that the game does not
		// make (tests/README.md, "Reachable states").
		auto skip = [&](const char* why, const Final& l, const Final& u) {
			std::printf("Z %x %zx %s status=%s/%s fault=%llx/%llx eip=%x\n", var.id, t.first + k, why, l.status.c_str(),
			            u.status.c_str(), static_cast<unsigned long long>(l.fault),
			            static_cast<unsigned long long>(u.fault), u.eip);
		};
		if (v > 0) fill_regions(t, s);
		const Reference* ref = earlier ? earlier : made ? &*made : nullptr;
		std::vector<uint32_t> differ; // pages kept as hashes that the lifted run left otherwise
		auto reference = [&] {
			// Where a trace's state starts, by its test and number as the Z
			// and D lines give them.
			if (std::getenv("DIFFTEST_TRACE")) std::fprintf(stderr, "  uc state %x %zx\n", t.variants[0].id, t.first + k);
			g_reached = false;
			g_run_covered.clear();
			const Final u = run_unicorn(t, s);
			std::vector<std::pair<uint32_t, uint32_t>> blocks(g_run_covered.begin(), g_run_covered.end());
			std::sort(blocks.begin(), blocks.end());
			add_blocks(g_covered, blocks);
			ran = blocks;
			if (g_reached) std::printf("Q %x %zx\n", t.variants[0].id, t.first + k);
			if (v == 0) foreign += u.foreign;
			// A run that reached other tests' code is not kept, but
			// serves this test's other variants.
			if ((g_ref.on && !u.foreign) || t.variants.size() > 1) {
				Reference r = record_reference(t, u, differ);
				r.blocks = std::move(blocks);
				if (g_ref.on && !u.foreign) save_reference(key, r);
				made = std::move(r);
			}
			return u;
		};
		Final u = ref ? ref->u : reference();
		if (u.status == "timeout") {
			// Not run on the lifted side, which might run into its own limit.
			// Snippets end by construction, so there the test is broken;
			// a function may not end from a random state.
			if (t.opts & opt_func) {
				Final none;
				none.status = "-";
				++n.inconclusive;
				skip("inconclusive", none, u);
			} else if (n.fail++ < max_print) {
				std::printf("F %x %zx status=-/timeout eip=%x\n", var.id, t.first + k, u.eip);
			}
			continue;
		}
		g_redirect = &var.redirect;
		if (v == 0 && t.fill_check) first_fill = start_fill(s.seed);
		Final l = run_lifted(t, s, fn);
		if (v == 0 && t.fill_check) finish_fill(*first_fill, l);
		// A stub of a function that ends the process (exit) reads kExit as
		// its first instruction: both runs stop there with the memory of
		// the call, which is compared as a return's. Nothing sees the
		// registers that the process ends with, nor the depth it was called
		// at.
		auto exits = [&] {
			if (l.status == "fault" && u.status == "fault" && l.fault == kExit && u.fault == kExit) {
				l.status = u.status = "ok";
				std::copy(std::begin(u.regs), std::end(u.regs), std::begin(l.regs));
			}
		};
		exits();
		// Unicorn's memory is needed only where diff compares it: when both
		// runs end, and in the host CPU check.
		if (ref && u.status == "ok" && (l.status == "ok" || (t.opts & opt_native)) && !restore_reference(*ref, differ)) {
			// The state runs again as without a cache (and its reference is
			// saved again, which takes the place of the first when read).
			++rerun;
			fill_regions(t, s);
			u = reference();
			if (v == 0 && t.fill_check) first_fill = start_fill(s.seed);
			l = run_lifted(t, s, fn);
			if (v == 0 && t.fill_check) finish_fill(*first_fill, l);
			exits();
		}
		g_redirect = nullptr;
		if ((t.opts & opt_native) && u.status == "ok") {
			Final nat = u;
			run_native(t, s, nat);
			std::string nd;
			diff(t, s, nat, u, nullptr, nd);
			if (!nd.empty()) {
				++n.uc_wrong;
				if (n.uc_wrong <= max_print) std::printf("U %x %zx%s\n", var.id, t.first + k, nd.c_str());
			}
			u = nat;
		}
		// Where the original's run shows no precondition of a c line, the
		// variant's allowance does not hold.
		static const Allow strict;
		const Allow& allow = initial_matches[v] && (var.allow.when.empty() || std::any_of(var.allow.when.begin(), var.allow.when.end(), [&](const Ran& r) {
			const auto did = [&](uint32_t a) {
				return std::any_of(ran.begin(), ran.end(), [&](const auto& b) { return a - b.first < b.second; });
			};
			const auto started = [&](uint32_t a) {
				return std::any_of(ran.begin(), ran.end(), [&](const auto& b) { return b.first == a; });
			};
			return std::all_of(r.all.begin(), r.all.end(), did) && std::all_of(r.starts.begin(), r.starts.end(), started) &&
			       std::none_of(r.none.begin(), r.none.end(), did);
		})) ? var.allow : strict;
		if (allow.known_fill) fill_allowances.push_back(&allow);
		std::string d;
		bool bad = true;
		const bool no_function = l.status.find(":indirect call to an address with no function") != std::string::npos;
		if (v == 0 && no_function) garbage_call = true;
		if ((t.opts & opt_func) &&
		    (u.status == "wild" || u.bad_return || (u.status == "fault" && u.fault_read && l.status == "ok") ||
		     (no_function && u.status != "ok") || garbage_call ||
		     ((t.opts & opt_x87) && (u.sw & 0x40) && !(s.sw & 0x40)))) {
			// Inconclusive: a whole function returned through a slot that did
			// not hold its return address (the lifted code returns
			// structurally), out of the code or into it; or it ran out of
			// demand pages on a load into a dead register (the compiler drops
			// such loads, but not stores); or it called through a pointer to
			// no function, which Unicorn runs from wherever it points until
			// that faults (a state's garbage vtable that lands in the code,
			// where the place of each test's code decides what happens), or
			// in the original's own lifted run whatever Unicorn made of it;
			// or the x87 stack under/overflowed (the function expected
			// different x87 arguments; tags are not modelled).
			++n.inconclusive;
			skip("inconclusive", l, u);
			continue;
		}
		if (l.status != u.status) {
			d = " status=" + l.status + "/" + u.status;
			if (l.status == "fault" || u.status == "fault") d += " fault=" + hex(l.fault) + "/" + hex(u.fault);
			bad = !(allow.kinds & kind_status);
		} else if (l.status == "ok") {
			bad = diff(t, s, l, u, &allow, d);
		} else {
			// Both trapped the same way. Fault addresses are not compared:
			// the compiled code may reorder independent loads.
			++n.trapped;
			skip("trapped", l, u);
			continue;
		}
		if (const char* dump = std::getenv("DIFFTEST_DUMP")) {
			// Both sides' words in [lo, hi), for debugging (README.md).
			const uint32_t lo = static_cast<uint32_t>(std::strtoul(dump, nullptr, 16)),
			               hi = static_cast<uint32_t>(std::strtoul(std::strchr(dump, ':') + 1, nullptr, 16));
			for (uint32_t a = lo & ~3u; a < hi; a += 4)
				std::fprintf(stderr, "M %x %zx %08x %08x %08x\n", var.id, t.first + k, a, rc::rd32(g_lmem, a),
				             rc::rd32(g_umem, a));
		}
		if (d.empty()) {
			++n.pass;
		} else if (!bad) {
			if (n.known++ < max_print) std::printf("D %x %zx%s\n", var.id, t.first + k, d.c_str());
		} else {
			if (n.fail++ < max_print) std::printf("F %x %zx%s\n", var.id, t.first + k, d.c_str());
		}
	}
	// The first variant already ran the lifted original on this fill.
	if (t.fill_check && counts[0].pass + counts[0].known > compared_before)
		check_fill(t, s, t.first + k, fn, *first_fill, fills, max_print, fill_allowances);
}

void TestRun::finish() {
	if (!fn) return;
	const auto start = std::chrono::steady_clock::now();
	if (t.fill_check)
		std::printf("W %x %x %x %x %x %x\n", t.variants[0].id, fills.checked, fills.failed, fills.copies, fills.masked, fills.known);
	for (size_t v = 0; v < t.variants.size(); ++v) {
		const Counts& n = counts[v];
		std::printf("R %x %x %x %x %x %x %x\n", t.variants[v].id, n.pass, n.fail, n.trapped, n.inconclusive, n.uc_wrong,
		            n.known);
	}
	if (g_cover) {
		std::vector<std::pair<uint32_t, uint32_t>> blocks(g_covered.begin(), g_covered.end());
		std::sort(blocks.begin(), blocks.end());
		for (size_t k = 0; k < blocks.size(); k += 64) {
			std::printf("C %x", t.variants[0].id);
			for (size_t j = k; j < std::min(blocks.size(), k + 64); ++j)
				std::printf(" %x:%x", blocks[j].first, blocks[j].second);
			std::printf("\n");
		}
		g_covered.clear();
	}
	// The time of all its variants.
	took += std::chrono::steady_clock::now() - start;
	const auto us = std::chrono::duration_cast<std::chrono::microseconds>(took);
	std::printf("P %x %llx %x %x %x\n", t.variants[0].id, static_cast<unsigned long long>(us.count()), cached, rerun,
	            foreign);
	if (g_ref.on) {
		std::ofstream f(g_ref.out_path, std::ios::binary);
		f.write(g_ref.out.data(), static_cast<std::streamsize>(g_ref.out.size()));
		f.close();
		if (!f) die("cannot save references");
	}
}

int run(int argc, char** argv);

} // namespace

int main(int argc, char** argv) {
	// The tests run on a thread of their own, for its stack (kHostStack);
	// the time limit's SIGPROF goes to it, as this one blocks it.
	sigset_t prof;
	sigemptyset(&prof);
	sigaddset(&prof, SIGPROF);
	pthread_sigmask(SIG_BLOCK, &prof, nullptr);
	void* stack = mmap(nullptr, kPage + kHostStack, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE,
	                   -1, 0);
	if (stack == MAP_FAILED || mprotect(stack, kPage, PROT_NONE)) die("cannot map the host stack");
	g_stack_guard = static_cast<uint8_t*>(stack);
	struct Args {
		int argc;
		char** argv;
		int status;
	} args{argc, argv, 0};
	pthread_attr_t attr;
	pthread_attr_init(&attr);
	pthread_attr_setstack(&attr, g_stack_guard + kPage, kHostStack);
	pthread_t thread;
	if (pthread_create(&thread, &attr, [](void* p) -> void* {
		    sigset_t prof;
		    sigemptyset(&prof);
		    sigaddset(&prof, SIGPROF);
		    pthread_sigmask(SIG_UNBLOCK, &prof, nullptr);
		    // The signal handler's stack, for a fault on a full host stack.
		    static std::vector<uint8_t> signal_stack(1 << 16);
		    stack_t ss{};
		    ss.ss_sp = signal_stack.data();
		    ss.ss_size = signal_stack.size();
		    sigaltstack(&ss, nullptr);
		    auto* a = static_cast<Args*>(p);
		    a->status = run(a->argc, a->argv);
		    return nullptr;
	    }, &args))
		die("cannot start the tests' thread");
	pthread_join(thread, nullptr);
	return args.status;
}

namespace {

int run(int argc, char** argv) {
	if (argc < 2) die("usage: driver <spec, or - for standard input> [max failures printed per test]");
	const int max_print = argc > 2 ? std::atoi(argv[2]) : 4;
	// The tester streams its specs (harness.py): they are made as the driver
	// runs them, and never stored.
	std::ifstream in(std::strcmp(argv[1], "-") ? argv[1] : "/dev/stdin", std::ios::binary);
	if (!in) die("cannot open spec");
	std::string line;
	Test t;
	// The test's run, from its first state on, and the state being read,
	// which runs when its lines end.
	std::optional<TestRun> run;
	std::optional<State> state;
	size_t states = 0;
	auto run_state = [&] {
		if (!state) return;
		if (!run) run.emplace(t, max_print);
		run->state(*state);
		state.reset();
	};
	bool have_layout = false;
	while (std::getline(in, line)) {
		if (line.empty()) continue;
		std::istringstream ls(line);
		std::string tag;
		ls >> tag;
		if (tag == "L") {
			setup(line);
			have_layout = true;
		} else if (tag == "R") {
			std::string a, path;
			ls >> a >> path;
			g_image.emplace_back(static_cast<uint32_t>(hx(a)), read_file(path));
		} else if (tag == "T") {
			if (!have_layout) die("spec has no layout line");
			std::string id, entry, opts, first = "0";
			ls >> id >> entry >> opts >> first;
			t = Test{};
			g_ref = {};
			states = 0;
			t.variants.push_back({static_cast<uint32_t>(hx(id)), {}, {}});
			t.entry = static_cast<uint32_t>(hx(entry));
			t.opts = static_cast<uint32_t>(hx(opts));
			if ((t.opts & opt_image) && g_image.empty()) die("a test starts from the image's data, which the spec has no R line of");
			t.first = hx(first);
		} else if (tag == "K") {
			std::string a, m;
			ls >> a >> m;
			t.masks.emplace_back(static_cast<uint32_t>(hx(a)), static_cast<uint32_t>(hx(m)));
		} else if (tag == "G") {
			std::string r, m;
			ls >> r >> m;
			t.gpr_mask[hx(r) & 7] = static_cast<uint32_t>(hx(m));
		} else if (tag == "S") {
			run_state();
			State& s = state.emplace();
			++states;
			std::string v;
			ls >> v;
			s.seed = hx(v);
			for (uint32_t& r : s.regs) ls >> v, r = static_cast<uint32_t>(hx(v));
			ls >> v;
			s.eflags = static_cast<uint32_t>(hx(v));
		} else if (tag == "V") {
			run_state();
			t.reserve = states;
		} else if (tag == "X") {
			State& s = *state;
			std::string v;
			s.x87 = true;
			ls >> v, s.cw = static_cast<uint16_t>(hx(v));
			ls >> v, s.sw = static_cast<uint16_t>(hx(v));
			ls >> v, s.tag = static_cast<uint16_t>(hx(v));
			for (uint64_t& st : s.st) ls >> v, st = hx(v);
		} else if (tag == "Y") {
			std::string a, sl;
			ls >> a >> sl;
			t.ret_addr = static_cast<uint32_t>(hx(a));
			t.ret_slot = static_cast<uint32_t>(hx(sl));
		} else if (tag == "B") {
			std::string lo, hi, mode;
			ls >> lo >> hi >> mode;
			t.dead_lo = static_cast<uint32_t>(hx(lo));
			t.dead_hi = static_cast<uint32_t>(hx(hi));
			t.dead_writers = mode == "writers";
		} else if (tag == "O") {
			std::string base, size, game, entry, end, keeps;
			ls >> base >> size >> game >> entry >> end >> keeps;
			if (keeps != "all" && keeps != "keep") die(("O line without all or keep: " + line).c_str());
			Test::Copy c{static_cast<uint32_t>(hx(base)), static_cast<uint32_t>(hx(size)),
			             static_cast<uint32_t>(hx(game)), static_cast<uint32_t>(hx(entry)),
			             static_cast<int32_t>(hx(end)), keeps == "all", {}};
			for (std::string a, n; ls >> a >> n;)
				c.keeps.push_back({static_cast<int32_t>(hx(a)), static_cast<uint32_t>(hx(n))});
			// copy_at needs them by base, which harness.copies_of gives.
			if (!t.copies.empty() && t.copies.back().base >= c.base) die(("O lines out of order: " + line).c_str());
			t.copies.push_back(std::move(c));
		} else if (tag == "C") {
			std::string m;
			ls >> m;
			t.sw_mask = static_cast<uint16_t>(hx(m));
		} else if (tag == "A") {
			std::string k, f;
			ls >> k >> f;
			t.variants.back().allow.kinds = static_cast<uint32_t>(hx(k));
			t.variants.back().allow.fsw = static_cast<uint16_t>(hx(f));
		} else if (tag == "P") {
			std::string r, m, n;
			ls >> r >> m >> n;
			t.variants.back().allow.st.push_back({static_cast<Tol::Mode>(hx(m)), static_cast<uint32_t>(hx(r)), static_cast<uint32_t>(hx(n))});
		} else if (tag == "Q") {
			std::string a, n;
			ls >> a >> n;
			t.variants.back().allow.mem.push_back({static_cast<uint32_t>(hx(a)), static_cast<uint32_t>(hx(n))});
		} else if (tag == "r") {
			std::string m;
			ls >> m;
			t.variants.back().allow.regs = static_cast<uint32_t>(hx(m));
		} else if (tag == "m") {
			std::string base, off, size;
			ls >> base >> off >> size;
			MemRange r;
			if (base[0] == 'r') r.base = MemRange::reg, r.at = static_cast<uint32_t>(hx(base.substr(1)));
			else if (base[0] == 'p') r.base = MemRange::ptr, r.at = static_cast<uint32_t>(hx(base.substr(1)));
			else if (base[0] == 'o') r.base = MemRange::object, r.at = static_cast<uint32_t>(hx(base.substr(1)));
			else if (base[0] == 'i' && base.find(':') != std::string::npos) {
				r.base = MemRange::reg_ptr;
				r.at = static_cast<uint32_t>(hx(base.substr(1, base.find(':') - 1)));
				r.at_off = static_cast<uint32_t>(hx(base.substr(base.find(':') + 1)));
			} else if (base != "a") die(("m line with an unknown base: " + line).c_str());
			if ((r.base == MemRange::reg || r.base == MemRange::reg_ptr) && r.at >= 8)
				die(("m line with no such register: " + line).c_str());
			r.offset = static_cast<uint32_t>(hx(off));
			r.size = static_cast<uint32_t>(hx(size));
			t.variants.back().allow.ranges.push_back(r);
		} else if (tag == "f") {
			t.variants.back().allow.known_fill = true;
		} else if (tag == "b") {
			std::string base, offset, bytes;
			ls >> base >> offset >> bytes;
			InitialBytes condition;
			const size_t colon = base.find(':');
			condition.indirect = base[0] == 'i';
			if ((base[0] != 'r' && !condition.indirect) || (condition.indirect && colon == std::string::npos))
				die(("b line with an unknown base: " + line).c_str());
			condition.reg = static_cast<uint32_t>(hx(base.substr(1, colon - 1)));
			if (condition.reg >= 8 || bytes.empty() || bytes.size() % 2 || bytes.find_first_not_of("0123456789abcdefABCDEF") != std::string::npos)
				die(("invalid b line: " + line).c_str());
			if (condition.indirect) condition.pointer_offset = static_cast<uint32_t>(hx(base.substr(colon + 1)));
			condition.offset = static_cast<uint32_t>(hx(offset));
			condition.bytes = unhex(bytes);
			t.variants.back().allow.initial.push_back(std::move(condition));
		} else if (tag == "c") {
			Ran r;
			bool after = false;
			for (std::string w; ls >> w;) {
				if (w == "/") after = true;
				else if (w[0] == '=' && !after) r.starts.push_back(static_cast<uint32_t>(hx(w.substr(1))));
				else (after ? r.none : r.all).push_back(static_cast<uint32_t>(hx(w)));
			}
			if (!after) die(("c line without a slash: " + line).c_str());
			t.variants.back().allow.when.push_back(std::move(r));
		} else if (tag == "J") {
			std::string h, n;
			ls >> h >> n;
			Calls& calls = t.variants.back().allow.calls;
			calls.header = static_cast<uint32_t>(hx(h));
			calls.size = static_cast<uint32_t>(hx(n));
			std::vector<uint32_t> r;
			for (std::string w; ls >> w;) r.push_back(static_cast<uint32_t>(hx(w)));
			if (r.empty()) die(("J line without words: " + line).c_str());
			calls.records.push_back(std::move(r));
		} else if (tag == "D") {
			Test::Variant v;
			std::string id;
			ls >> id;
			v.id = static_cast<uint32_t>(hx(id));
			for (std::string from, to; ls >> from >> to;)
				v.redirect.emplace_back(static_cast<uint32_t>(hx(from)), static_cast<uint32_t>(hx(to)));
			if (v.redirect.empty()) die(("D line without a redirect: " + line).c_str());
			t.variants.push_back(std::move(v));
		} else if (tag == "Z") {
			t.fill_check = true;
			for (std::string p; ls >> p;) t.masked.push_back(static_cast<uint32_t>(hx(p)));
		} else if (tag == "I") {
			for (std::string p; ls >> p;) t.own.push_back(static_cast<uint32_t>(hx(p)));
		} else if (tag == "N") {
			std::string b;
			ls >> b;
			t.native = unhex(b);
		} else if (tag == "M") {
			std::string b, sec;
			ls >> b >> sec;
			t.max_blocks = hx(b);
			t.max_seconds = static_cast<time_t>(hx(sec));
		} else if (tag == "F") {
			std::string a, path;
			ls >> a >> path;
			state->files.emplace_back(static_cast<uint32_t>(hx(a)), path);
		} else if (tag == "0") {
			std::string a, n;
			ls >> a >> n;
			state->zeros.emplace_back(static_cast<uint32_t>(hx(a)), static_cast<uint32_t>(hx(n)));
		} else if (tag == "U") {
			// A trace needs Unicorn's runs, and so does DIFFTEST_REACHES.
			if (std::getenv("DIFFTEST_TRACE") || std::getenv("DIFFTEST_REACHES")) continue;
			std::string key, in;
			ls >> key >> in >> g_ref.out_path;
			const std::string k = unhex(key);
			std::memcpy(g_ref.test.data(), k.data(), g_ref.test.size());
			g_ref.on = true;
			if (in != "-") load_references(in);
		} else if (tag == "W") {
			std::string a, n;
			ls >> a >> n;
			std::string b(hx(n), '\0');
			if (!in.read(b.data(), static_cast<std::streamsize>(b.size()))) die(("spec ends in the bytes of: " + line).c_str());
			state->writes.emplace_back(static_cast<uint32_t>(hx(a)), std::move(b));
		} else if (tag == "E") {
			run_state();
			if (!run) run.emplace(t, max_print);
			run->finish();
			run.reset();
			std::fflush(stdout);
		}
	}
	uc_close(g_uc);
	return 0;
}

} // namespace
