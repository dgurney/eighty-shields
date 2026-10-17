// Out-of-line helpers for rarely used instructions.

#include "rc/runtime.h"

#include <atomic>
#include <chrono>
#include <cstring>
#include <mutex>

namespace rc {

void cpuid(uint32_t& eax, uint32_t& ebx, uint32_t& ecx, uint32_t& edx) {
	// A Pentium III-class CPU without MMX/SSE, so the game's CPU checks pick
	// its plain x86/x87 code paths (which is all the recompiler supports).
	switch (eax) {
	case 0:
		eax = 1;
		std::memcpy(&ebx, "Genu", 4);
		std::memcpy(&edx, "ineI", 4);
		std::memcpy(&ecx, "ntel", 4);
		break;
	case 1:
		eax = 0x0683; // family 6, model 8, stepping 3
		ebx = 0;
		ecx = 0;
		edx = (1u << 0) | (1u << 4) | (1u << 8) | (1u << 15); // FPU, TSC, CX8, CMOV
		break;
	default:
		eax = ebx = ecx = edx = 0;
		break;
	}
}

namespace {
uint64_t (*g_rdtsc_source)() = nullptr;
}

void set_rdtsc_source(uint64_t (*now_ns)()) { g_rdtsc_source = now_ns; }

void rdtsc(uint32_t& eax, uint32_t& edx) {
	const uint64_t ns = g_rdtsc_source ? g_rdtsc_source()
	                                   : static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(
	                                         std::chrono::steady_clock::now().time_since_epoch()).count());
	eax = static_cast<uint32_t>(ns);
	edx = static_cast<uint32_t>(ns >> 32);
}

namespace {
std::mutex g_unaligned_atomic_lock;
}

void unaligned_atomic_lock() { g_unaligned_atomic_lock.lock(); }
void unaligned_atomic_unlock() { g_unaligned_atomic_lock.unlock(); }

void fpu_precision_changed(Cpu& c, uint16_t cw) {
	static std::atomic<bool> warned{false};
	const int pc = (cw >> 8) & 3;
	if (pc == 3 && !warned.exchange(true))
		RC_WARN("guest set x87 precision control to 64-bit (cw=%04x); emulated with 53-bit doubles", cw);
	(void)c;
}

// ------------------------------------------------- 80-bit extended format

double rdf80(const uint8_t* m, uint32_t a) {
	uint64_t mant;
	uint16_t se;
	std::memcpy(&mant, m + a, 8);
	std::memcpy(&se, m + a + 8, 2);
	const bool neg = se & 0x8000;
	const int exp = se & 0x7FFF;
	double v;
	if (exp == 0 && mant == 0) v = 0.0;
	else if (exp == 0x7FFF) v = (mant << 1) ? NAN : INFINITY;
	else v = std::ldexp(static_cast<double>(mant), exp - 16383 - 63);
	return nan_flip(neg ? -v : v);
}

void wrf80(uint8_t* m, uint32_t a, double v) {
	uint64_t mant = 0;
	uint16_t se = std::signbit(nan_flip(v)) ? 0x8000 : 0;
	if (std::isnan(v)) {
		se |= 0x7FFF;
		mant = 0xC000000000000000ull;
	} else if (std::isinf(v)) {
		se |= 0x7FFF;
		mant = 0x8000000000000000ull;
	} else if (v != 0.0) {
		int e;
		const double f = std::frexp(std::fabs(v), &e); // [0.5, 1)
		mant = static_cast<uint64_t>(std::ldexp(f, 64));
		se |= static_cast<uint16_t>(e - 1 + 16383);
	}
	std::memcpy(m + a, &mant, 8);
	std::memcpy(m + a + 8, &se, 2);
}

// 32-bit protected-mode FPU environment (28 bytes).
void fnstenv(Cpu& c, uint8_t* m, uint32_t a) {
	std::memset(m + a, 0, 28);
	wr32(m, a + 0, c.fpu.cw | 0xFFFF0000u);
	wr32(m, a + 4, fsw(c) | 0xFFFF0000u);
	wr32(m, a + 8, c.fpu.tw | 0xFFFF0000u);
}

void fldenv(Cpu& c, uint8_t* m, uint32_t a) {
	fldcw(c, static_cast<uint16_t>(rd32(m, a + 0)));
	const uint16_t sw = static_cast<uint16_t>(rd32(m, a + 4));
	c.fpu.sw = sw & ~0x3800;
	c.fpu.top = (sw >> 11) & 7;
	c.fpu.tw = static_cast<uint16_t>(rd32(m, a + 8));
}

void fnsave(Cpu& c, uint8_t* m, uint32_t a) {
	fnstenv(c, m, a);
	for (int i = 0; i < 8; ++i) wrf80(m, a + 28 + 10 * i, FST(i));
	// Reinitialised like fninit, but without the 64-bit precision warning:
	// code that saves the state restores it right away.
	c.fpu.cw = 0x037F;
	c.fpu.sw = 0;
	c.fpu.tw = 0xFFFF;
	c.fpu.top = 0;
}

void frstor(Cpu& c, uint8_t* m, uint32_t a) {
	fldenv(c, m, a);
	for (int i = 0; i < 8; ++i) FST(i) = rdf80(m, a + 28 + 10 * i);
}

} // namespace rc
