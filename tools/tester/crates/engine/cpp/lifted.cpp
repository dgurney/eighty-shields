// What the lifted code needs of the tester: its calls through addresses, its
// traps and the entry that catches them. C++, so that the Rust driver knows
// nothing of rc::Cpu or of a longjmp over C++ frames.
//
// long double lives here too: the known differences' tolerances and the
// printed x87 values are 80-bit arithmetic, which Rust does not have.

#include "rc/guest.h"

#include <algorithm>
#include <bit>
#include <cfloat>
#include <cmath>
#include <csetjmp>
#include <csignal>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <sys/time.h>

struct DifftestFn {
	uint32_t addr;
	rc::HostFn fn;
};
extern const DifftestFn difftest_functions[];
extern const uint32_t difftest_function_count;

extern "C" {

// As the driver's Rust declares them.
struct LiftedIn {
	uint32_t regs[8];
	uint64_t st[8]; // double bits
	uint8_t* mem;
	uint32_t fs_base;
	uint32_t rflags;
	uint32_t stack_floor;
	const uint32_t* regions; // (base, size) pairs, but the code's
	uint32_t region_count;
	const uint64_t* touched; // the pages of them this side touched, a bit each
	uint16_t cw, sw, tag;
	uint8_t x87;
};

struct LiftedOut {
	uint32_t regs[8];
	uint64_t st[8]; // double bits
	uint16_t cw, sw;
	int32_t stop; // 0: returned; a signal; 1000: a trap, named in `trap`
	char trap[256];
};

// Whether lifted code runs: the signal handler's question, set by the entry.
volatile sig_atomic_t civ3_in_lifted = 0;

// How far down the hand-written side's call guard fills (civ3/include/civ3/
// hand_written.h, detail::scribble): the bottom of the regions the test's
// stack takes.
uint32_t civ3_tester_stack_floor = 0;

// What the tester's frame_wait (tools/tester/platform/frame_wait.cpp) reads
// of the run: the state's regions and the pages of them touched, and a count
// of the runs, which tells its first call in a run from a later one.
const uint32_t* civ3_tester_regions = nullptr;
uint32_t civ3_tester_region_count = 0;
const uint64_t* civ3_tester_touched = nullptr;
uint64_t civ3_tester_run = 0;
// Called where the run returns, inside it, so that it can still trap: the
// tester's frame_wait fails a run that ends after a round it would sleep after.
void (*civ3_tester_run_end)(rc::Cpu&) = nullptr;
}

namespace {

sigjmp_buf g_jmp;
char g_trap[256];
const uint32_t* g_redirect = nullptr; // from, to, ...
size_t g_redirects = 0;

rc::HostFn find_fn(uint32_t addr) {
	for (size_t k = 0; k < g_redirects; ++k)
		if (addr == g_redirect[2 * k]) {
			addr = g_redirect[2 * k + 1];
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
	std::snprintf(g_trap, sizeof g_trap, "trap@%x:%s", eip, what);
	siglongjmp(g_jmp, 1000);
}

} // namespace rc

namespace {

// Double <-> x87 80-bit extended (exact), for the tolerances' values.
struct F80 {
	uint64_t mant;
	uint16_t se;
};

// Exact where long double holds every x87 value: the x87 format itself on
// x86-64. Encodings without the integer bit that the x87 rejects as operands
// (unnormals, pseudo-NaNs and pseudo-infinities) are NaNs, as they are in
// x86's long double.
long double f80_value(const F80& v) {
	const int exp = v.se & 0x7FFF;
	const bool integer_bit = v.mant >> 63;
	long double r;
	if (exp == 0x7FFF || (exp != 0 && !integer_bit)) r = v.mant == 1ull << 63 ? INFINITY : NAN;
	else r = std::ldexp(static_cast<long double>(v.mant), std::max(exp, 1) - 16383 - 63);
	return (v.se & 0x8000) ? -r : r;
}

// One unit in the last place of r in a format with `bits` of mantissa.
long double ulp(long double r, int bits, int min_exp) {
	int e = 0;
	std::frexp(r, &e);
	return std::ldexp(1.0L, std::max(e - bits, min_exp));
}

enum Mode : uint32_t { mode_nearest, mode_ulps, mode_trig, mode_tan, mode_unit, mode_range, mode_any };

} // namespace

extern "C" {

void* civ3_find_fn(uint32_t addr) { return reinterpret_cast<void*>(find_fn(addr)); }

// The running variant's redirected calls, as pairs (Test::Variant's lines).
void civ3_set_redirects(const uint32_t* pairs, size_t n) {
	g_redirect = pairs;
	g_redirects = n;
}

// Ends the running lifted code from the signal handler.
[[noreturn]] void civ3_lifted_abort(int32_t stop, const char* trap) {
	if (trap) std::snprintf(g_trap, sizeof g_trap, "%s", trap);
	siglongjmp(g_jmp, stop);
}

void civ3_run_lifted(const LiftedIn* in, LiftedOut* out, void* fn, int64_t micros) {
	rc::Cpu c;
	c.mem = in->mem;
	c.fs_base = in->fs_base;
	c.rflags = in->rflags;
	civ3_tester_stack_floor = in->stack_floor;
	civ3_tester_regions = in->regions;
	civ3_tester_region_count = in->region_count;
	civ3_tester_touched = in->touched;
	++civ3_tester_run;
	uint32_t* regs[8] = {&c.eax, &c.ecx, &c.edx, &c.ebx, &c.esp, &c.ebp, &c.esi, &c.edi};
	for (int k = 0; k < 8; ++k) *regs[k] = in->regs[k];
	if (in->x87) {
		// The model's representation of the guest's values (rc::nan_flip).
		for (int k = 0; k < 8; ++k) c.fpu.st[k] = rc::nan_flip(std::bit_cast<double>(in->st[k]));
		c.fpu.top = (in->sw >> 11) & 7;
		c.fpu.sw = in->sw & ~0x3800;
		c.fpu.cw = in->cw;
		c.fpu.tw = in->tag;
	}
	g_trap[0] = 0;
	itimerval limit{};
	limit.it_value.tv_sec = micros / 1000000;
	limit.it_value.tv_usec = micros % 1000000;
	const int sig = sigsetjmp(g_jmp, 1);
	if (sig == 0) {
		civ3_in_lifted = 1;
		setitimer(ITIMER_PROF, &limit, nullptr);
		reinterpret_cast<rc::HostFn>(fn)(c);
		if (civ3_tester_run_end) civ3_tester_run_end(c);
		civ3_in_lifted = 0;
		out->stop = 0;
	} else {
		civ3_in_lifted = 0;
		out->stop = sig;
		std::memcpy(out->trap, g_trap, sizeof g_trap);
	}
	const itimerval off{};
	setitimer(ITIMER_PROF, &off, nullptr);
	for (int k = 0; k < 8; ++k) out->regs[k] = *regs[k];
	out->cw = c.fpu.cw;
	out->sw = rc::fsw(c);
	for (int k = 0; k < 8; ++k) out->st[k] = std::bit_cast<uint64_t>(rc::nan_flip(c.fpu.st[k]));
}

// The lifted double `l` against the reference `r` (64-bit) under a tolerance;
// x0 is the initial ST(0), the argument of a trigonometric instruction.
bool civ3_within(uint32_t mode, uint32_t n, uint64_t l_mant, uint16_t l_se, uint64_t r_mant, uint16_t r_se, double x0) {
	if (mode == mode_any) return true;
	const long double l = f80_value({l_mant, l_se}), r = f80_value({r_mant, r_se});
	if (mode == mode_range) {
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
	if (mode == mode_nearest) return l == rd;
	long double bound = n * ulp(rd, 53, -1074);
	if (mode == mode_trig) bound += std::fabs(static_cast<long double>(x0)) * 0x1p-64L;
	if (mode == mode_tan) bound += (1 + std::max(l * l, rd * rd)) * std::fabs(static_cast<long double>(x0)) * 0x1p-64L;
	if (mode == mode_unit) bound += n * 0x1p-52L;
	return std::fabs(l - rd) <= bound;
}

bool civ3_mem_within(uint32_t n, uint32_t lv, uint32_t rv) {
	float l, r;
	std::memcpy(&l, &lv, 4), std::memcpy(&r, &rv, 4);
	return std::isfinite(l) && std::isfinite(r) && std::fabs(l - r) <= n * ulp(r, 24, -149);
}

// As the driver's Rust declares it (lifted.rs): what it calls here.
struct LiftedApi {
	volatile sig_atomic_t* in_lifted;
	void* (*find_fn)(uint32_t);
	void (*set_redirects)(const uint32_t*, size_t);
	void (*lifted_abort)(int32_t, const char*);
	void (*run_lifted)(const LiftedIn*, LiftedOut*, void*, int64_t);
	bool (*within)(uint32_t, uint32_t, uint64_t, uint16_t, uint64_t, uint16_t, double);
	bool (*mem_within)(uint32_t, uint32_t, uint32_t);
	size_t (*f80_str)(uint64_t, uint16_t, char*, size_t);
};

size_t civ3_f80_str(uint64_t mant, uint16_t se, char* buf, size_t size);

__attribute__((visibility("default"))) extern const LiftedApi civ3_lifted_api = {
	&civ3_in_lifted, civ3_find_fn, civ3_set_redirects, civ3_lifted_abort, civ3_run_lifted, civ3_within, civ3_mem_within, civ3_f80_str,
};

// The value as the output lines print it; returns its length.
size_t civ3_f80_str(uint64_t mant, uint16_t se, char* buf, size_t size) {
	return static_cast<size_t>(std::snprintf(buf, size, "%04x:%016llx(%.21Lg)", se, static_cast<unsigned long long>(mant),
	                                         f80_value({mant, se})));
}

} // extern "C"
