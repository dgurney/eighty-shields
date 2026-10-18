// Guest execution model shared by the recompiled game code and the runtime.
//
// The recompiler (tools/recomp) turns every guest x86 function into a C++
// function `void <module>_<address>(rc::Cpu&)`. This header provides the
// guest CPU context and the inline helpers the generated code is built from.
// Guest memory is a flat 4 GiB host reservation; guest address A lives at
// host address `c.mem + A`.
#pragma once

#include <atomic>
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>
#include <numbers>
#include <type_traits>

namespace rc {

struct Fpu {
	double st[8] = {};
	uint32_t top = 0;
	uint16_t cw = 0x027F; // Windows default: 53-bit precision, round to nearest
	uint16_t sw = 0;
	uint16_t tw = 0xFFFF;
};

struct Cpu {
	uint32_t eax = 0, ecx = 0, edx = 0, ebx = 0, esp = 0, ebp = 0, esi = 0, edi = 0;
	uint32_t df = 0; // direction flag
	uint32_t eflags_extra = 0x200; // IF, plus NT, AC and ID as last written by popfd
	uint32_t fs_base = 0; // guest address of this thread's TEB
	uint32_t rflags = 0; // EFLAGS published by helpers that return results in flags
	uint8_t* mem = nullptr;
	Fpu fpu;
	uint64_t xmm[8][2] = {}; // SSE registers (only bitwise ops are supported)
	struct GuestThread* thread = nullptr;
	struct ResumeFrame* frames = nullptr; // innermost running function that can be resumed or returned from (run_resumable)
};

using HostFn = void (*)(Cpu&);

// Implemented by the runtime.
void call_indirect(Cpu& c, uint32_t target);
[[noreturn]] void trap(Cpu& c, uint32_t eip, const char* what);
void fpu_precision_changed(Cpu& c, uint16_t cw);

// ---------------------------------------------------------------- memory

inline uint8_t rd8(const uint8_t* m, uint32_t a) { return m[a]; }
inline uint16_t rd16(const uint8_t* m, uint32_t a) { uint16_t v; std::memcpy(&v, m + a, 2); return v; }
inline uint32_t rd32(const uint8_t* m, uint32_t a) { uint32_t v; std::memcpy(&v, m + a, 4); return v; }
inline uint64_t rd64(const uint8_t* m, uint32_t a) { uint64_t v; std::memcpy(&v, m + a, 8); return v; }
inline float rdf32(const uint8_t* m, uint32_t a) { float v; std::memcpy(&v, m + a, 4); return v; }
inline double rdf64(const uint8_t* m, uint32_t a) { double v; std::memcpy(&v, m + a, 8); return v; }
inline void wr8(uint8_t* m, uint32_t a, uint8_t v) { m[a] = v; }
inline void wr16(uint8_t* m, uint32_t a, uint16_t v) { std::memcpy(m + a, &v, 2); }
inline void wr32(uint8_t* m, uint32_t a, uint32_t v) { std::memcpy(m + a, &v, 4); }
inline void wr64(uint8_t* m, uint32_t a, uint64_t v) { std::memcpy(m + a, &v, 8); }
inline void wrf32(uint8_t* m, uint32_t a, float v) { std::memcpy(m + a, &v, 4); }
inline void wrf64(uint8_t* m, uint32_t a, double v) { std::memcpy(m + a, &v, 8); }

// ----------------------------------------------------------------- flags

template <class T> inline bool sgn(T v) { return (v >> (sizeof(T) * 8 - 1)) & 1; }
template <class T> inline bool par(T v) { return !__builtin_parity(static_cast<unsigned>(static_cast<uint8_t>(v))); }
template <class T> inline bool ofa(T a, T b, T r) { return sgn<T>(static_cast<T>((a ^ r) & (b ^ r))); }
template <class T> inline bool ofs(T a, T b, T r) { return sgn<T>(static_cast<T>((a ^ b) & (a ^ r))); }
template <class T> inline bool cf_adc(T a, T b, bool c) {
	return static_cast<uint64_t>(a) + b + c > std::numeric_limits<T>::max();
}
template <class T> inline bool cf_sbb(T a, T b, bool c) {
	return static_cast<uint64_t>(a) < static_cast<uint64_t>(b) + c;
}

template <int N, class T> inline bool shl_cf(T a, uint32_t n) { return n <= N ? ((static_cast<uint32_t>(a) >> (N - n)) & 1) : false; }
template <int N, class T> inline bool shr_cf(T a, uint32_t n) { return n <= N ? ((static_cast<uint32_t>(a) >> (n - 1)) & 1) : false; }
template <int N, class T> inline bool sar_cf(T a, uint32_t n) {
	using S = std::make_signed_t<T>;
	if (n >= N) return sgn<T>(a);
	return (static_cast<int32_t>(static_cast<S>(a)) >> (n - 1)) & 1;
}

template <int N, class T> inline bool rol(T& a, uint32_t n, bool& cf, bool& of) {
	if (!n) return false;
	const uint32_t k = n % N;
	if (k) a = static_cast<T>((a << k) | (a >> (N - k)));
	cf = a & 1;
	of = sgn<T>(a) ^ cf;
	return true;
}
template <int N, class T> inline bool ror(T& a, uint32_t n, bool& cf, bool& of) {
	if (!n) return false;
	const uint32_t k = n % N;
	if (k) a = static_cast<T>((a >> k) | (a << (N - k)));
	cf = sgn<T>(a);
	of = sgn<T>(a) ^ ((a >> (N - 2)) & 1);
	return true;
}
template <int N, class T> inline bool rcl(T& a, uint32_t n, bool& cf, bool& of) {
	if (!n) return false;
	n %= (N + 1);
	for (uint32_t k = 0; k < n; ++k) {
		const bool out = sgn<T>(a);
		a = static_cast<T>((a << 1) | (cf ? 1 : 0));
		cf = out;
	}
	of = sgn<T>(a) ^ cf;
	return true;
}
template <int N, class T> inline bool rcr(T& a, uint32_t n, bool& cf, bool& of) {
	if (!n) return false;
	n %= (N + 1);
	of = sgn<T>(a) ^ cf;
	for (uint32_t k = 0; k < n; ++k) {
		const bool out = a & 1;
		a = static_cast<T>((a >> 1) | (static_cast<T>(cf ? 1 : 0) << (N - 1)));
		cf = out;
	}
	return true;
}
inline bool shld(uint32_t& a, uint32_t s, uint32_t n, bool& cf, bool& of, bool& zf, bool& sf, bool& pf) {
	if (!n) return false;
	const uint32_t r = (a << n) | (s >> (32 - n));
	cf = (a >> (32 - n)) & 1;
	of = sgn(r) ^ sgn(a);
	a = r;
	zf = r == 0; sf = sgn(r); pf = par(r);
	return true;
}
inline bool shrd(uint32_t& a, uint32_t s, uint32_t n, bool& cf, bool& of, bool& zf, bool& sf, bool& pf) {
	if (!n) return false;
	const uint32_t r = (a >> n) | (s << (32 - n));
	cf = (a >> (n - 1)) & 1;
	of = sgn(r) ^ sgn(a);
	a = r;
	zf = r == 0; sf = sgn(r); pf = par(r);
	return true;
}

inline uint32_t make_eflags(const Cpu& c, bool cf, bool pf, bool zf, bool sf, bool of) {
	return (cf ? 0x1u : 0) | 0x2u | (pf ? 0x4u : 0) | (zf ? 0x40u : 0) | (sf ? 0x80u : 0) |
	       (c.df ? 0x400u : 0) | (of ? 0x800u : 0) | c.eflags_extra;
}
inline void split_eflags(Cpu& c, uint32_t v, bool& cf, bool& pf, bool& zf, bool& sf, bool& of) {
	cf = v & 0x1; pf = v & 0x4; zf = v & 0x40; sf = v & 0x80; of = v & 0x800;
	c.df = (v >> 10) & 1;
	// In user mode popfd changes NT, AC and ID, but leaves IF set and IOPL 0.
	c.eflags_extra = 0x200u | (v & (0x4000u | 0x40000u | 0x200000u));
}

// ------------------------------------------------------- multiply/divide

inline bool div8(uint32_t& eax, uint32_t&, uint8_t d) {
	if (!d) return false;
	const uint16_t n = static_cast<uint16_t>(eax);
	const uint32_t q = n / d;
	if (q > 0xFF) return false;
	eax = (eax & 0xFFFF0000u) | ((n % d) << 8) | q;
	return true;
}
inline bool div16(uint32_t& eax, uint32_t& edx, uint16_t d) {
	if (!d) return false;
	const uint32_t n = ((edx & 0xFFFFu) << 16) | (eax & 0xFFFFu);
	const uint32_t q = n / d;
	if (q > 0xFFFF) return false;
	eax = (eax & 0xFFFF0000u) | q;
	edx = (edx & 0xFFFF0000u) | (n % d);
	return true;
}
inline bool div32(uint32_t& eax, uint32_t& edx, uint32_t d) {
	if (!d) return false;
	const uint64_t n = (static_cast<uint64_t>(edx) << 32) | eax;
	const uint64_t q = n / d;
	if (q > 0xFFFFFFFFu) return false;
	eax = static_cast<uint32_t>(q);
	edx = static_cast<uint32_t>(n % d);
	return true;
}
inline bool idiv8(uint32_t& eax, uint32_t&, uint8_t du) {
	const int32_t d = static_cast<int8_t>(du);
	if (!d) return false;
	const int32_t n = static_cast<int16_t>(eax);
	const int32_t q = n / d;
	if (q < -128 || q > 127) return false;
	eax = (eax & 0xFFFF0000u) | (static_cast<uint32_t>(static_cast<uint8_t>(n % d)) << 8) | static_cast<uint8_t>(q);
	return true;
}
inline bool idiv16(uint32_t& eax, uint32_t& edx, uint16_t du) {
	const int64_t d = static_cast<int16_t>(du);
	if (!d) return false;
	// 64-bit arithmetic: 0x80000000 / -1 must be #DE, not a host SIGFPE.
	const int64_t n = static_cast<int32_t>(((edx & 0xFFFFu) << 16) | (eax & 0xFFFFu));
	const int64_t q = n / d;
	if (q < -32768 || q > 32767) return false;
	eax = (eax & 0xFFFF0000u) | static_cast<uint16_t>(q);
	edx = (edx & 0xFFFF0000u) | static_cast<uint16_t>(n % d);
	return true;
}
inline bool idiv32(uint32_t& eax, uint32_t& edx, uint32_t du) {
	const int64_t d = static_cast<int32_t>(du);
	if (!d) return false;
	const int64_t n = static_cast<int64_t>((static_cast<uint64_t>(edx) << 32) | eax);
	if (n == std::numeric_limits<int64_t>::min() && d == -1) return false;
	const int64_t q = n / d;
	if (q < std::numeric_limits<int32_t>::min() || q > std::numeric_limits<int32_t>::max()) return false;
	eax = static_cast<uint32_t>(static_cast<int32_t>(q));
	edx = static_cast<uint32_t>(static_cast<int32_t>(n % d));
	return true;
}

// --------------------------------------------------------------- atomics

template <class T> inline T* gp(uint8_t* m, uint32_t a) { return reinterpret_cast<T*>(m + a); }
#define RC_ATOMIC_OPS(bits)                                                                              \
	inline uint##bits##_t atomic_xchg##bits(uint8_t* m, uint32_t a, uint##bits##_t v) {                  \
		return __atomic_exchange_n(gp<uint##bits##_t>(m, a), v, __ATOMIC_SEQ_CST);                       \
	}                                                                                                    \
	inline uint##bits##_t atomic_fetch_add##bits(uint8_t* m, uint32_t a, uint##bits##_t v) {             \
		return __atomic_fetch_add(gp<uint##bits##_t>(m, a), v, __ATOMIC_SEQ_CST);                        \
	}                                                                                                    \
	inline uint##bits##_t atomic_cmpxchg##bits(uint8_t* m, uint32_t a, uint##bits##_t e, uint##bits##_t n) { \
		__atomic_compare_exchange_n(gp<uint##bits##_t>(m, a), &e, n, false, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST); \
		return e;                                                                                        \
	}                                                                                                    \
	inline uint##bits##_t atomic_fetch_sub##bits(uint8_t* m, uint32_t a, uint##bits##_t v) {             \
		return __atomic_fetch_sub(gp<uint##bits##_t>(m, a), v, __ATOMIC_SEQ_CST);                        \
	}                                                                                                    \
	inline uint##bits##_t atomic_fetch_and##bits(uint8_t* m, uint32_t a, uint##bits##_t v) {             \
		return __atomic_fetch_and(gp<uint##bits##_t>(m, a), v, __ATOMIC_SEQ_CST);                        \
	}                                                                                                    \
	inline uint##bits##_t atomic_fetch_or##bits(uint8_t* m, uint32_t a, uint##bits##_t v) {              \
		return __atomic_fetch_or(gp<uint##bits##_t>(m, a), v, __ATOMIC_SEQ_CST);                         \
	}                                                                                                    \
	inline uint##bits##_t atomic_fetch_xor##bits(uint8_t* m, uint32_t a, uint##bits##_t v) {             \
		return __atomic_fetch_xor(gp<uint##bits##_t>(m, a), v, __ATOMIC_SEQ_CST);                        \
	}
RC_ATOMIC_OPS(8)
RC_ATOMIC_OPS(16)
RC_ATOMIC_OPS(32)
#undef RC_ATOMIC_OPS

// ----------------------------------------------------- system instructions

void cpuid(uint32_t& eax, uint32_t& ebx, uint32_t& ecx, uint32_t& edx);
void rdtsc(uint32_t& eax, uint32_t& edx);

// --------------------------------------------------- string instructions

#define RC_STR_ARGS Cpu &c, uint8_t *m, uint32_t &eax, uint32_t &ecx, uint32_t &esi, uint32_t &edi
#define RC_STR_FLAGS bool &cf, bool &pf, bool &zf, bool &sf, bool &of

template <class T> inline T rdT(const uint8_t* m, uint32_t a) { T v; std::memcpy(&v, m + a, sizeof(T)); return v; }
template <class T> inline void wrT(uint8_t* m, uint32_t a, T v) { std::memcpy(m + a, &v, sizeof(T)); }
template <class T> inline void setacc(uint32_t& eax, T v) {
	if constexpr (sizeof(T) == 4) eax = v;
	else if constexpr (sizeof(T) == 2) eax = (eax & 0xFFFF0000u) | v;
	else eax = (eax & 0xFFFFFF00u) | v;
}
template <class T> inline void cmp_flags(T a, T b, RC_STR_FLAGS) {
	const T r = static_cast<T>(a - b);
	cf = a < b; zf = r == 0; sf = sgn<T>(r); pf = par(r); of = ofs<T>(a, b, r);
}

template <class T> inline void movs(RC_STR_ARGS) {
	(void)eax; (void)ecx;
	wrT<T>(m, edi, rdT<T>(m, esi));
	const uint32_t d = c.df ? static_cast<uint32_t>(-static_cast<int32_t>(sizeof(T))) : sizeof(T);
	esi += d; edi += d;
}
template <class T> inline void rep_movs(RC_STR_ARGS) {
	const uint64_t bytes = static_cast<uint64_t>(ecx) * sizeof(T);
	if (!c.df && bytes && esi + bytes <= 0x100000000ull && edi + bytes <= 0x100000000ull &&
	    (edi <= esi || edi - esi >= bytes)) {
		std::memmove(m + edi, m + esi, bytes);
		esi += static_cast<uint32_t>(bytes); edi += static_cast<uint32_t>(bytes); ecx = 0;
		return;
	}
	while (ecx) { movs<T>(c, m, eax, ecx, esi, edi); --ecx; }
}
template <class T> inline void stos(RC_STR_ARGS) {
	(void)esi; (void)ecx;
	wrT<T>(m, edi, static_cast<T>(eax));
	edi += c.df ? static_cast<uint32_t>(-static_cast<int32_t>(sizeof(T))) : sizeof(T);
}
template <class T> inline void rep_stos(RC_STR_ARGS) {
	if constexpr (sizeof(T) == 1) {
		if (!c.df && ecx && edi + static_cast<uint64_t>(ecx) <= 0x100000000ull) {
			std::memset(m + edi, static_cast<uint8_t>(eax), ecx);
			edi += ecx; ecx = 0;
			return;
		}
	}
	while (ecx) { stos<T>(c, m, eax, ecx, esi, edi); --ecx; }
}
template <class T> inline void lods(RC_STR_ARGS) {
	(void)edi; (void)ecx;
	setacc<T>(eax, rdT<T>(m, esi));
	esi += c.df ? static_cast<uint32_t>(-static_cast<int32_t>(sizeof(T))) : sizeof(T);
}
template <class T> inline void rep_lods(RC_STR_ARGS) { while (ecx) { lods<T>(c, m, eax, ecx, esi, edi); --ecx; } }
template <class T> inline void scas(RC_STR_ARGS, RC_STR_FLAGS) {
	(void)esi; (void)ecx;
	cmp_flags<T>(static_cast<T>(eax), rdT<T>(m, edi), cf, pf, zf, sf, of);
	edi += c.df ? static_cast<uint32_t>(-static_cast<int32_t>(sizeof(T))) : sizeof(T);
}
template <class T> inline void repe_scas(RC_STR_ARGS, RC_STR_FLAGS) {
	while (ecx) { scas<T>(c, m, eax, ecx, esi, edi, cf, pf, zf, sf, of); --ecx; if (!zf) break; }
}
template <class T> inline void repne_scas(RC_STR_ARGS, RC_STR_FLAGS) {
	while (ecx) { scas<T>(c, m, eax, ecx, esi, edi, cf, pf, zf, sf, of); --ecx; if (zf) break; }
}
template <class T> inline void cmps(RC_STR_ARGS, RC_STR_FLAGS) {
	(void)eax; (void)ecx;
	cmp_flags<T>(rdT<T>(m, esi), rdT<T>(m, edi), cf, pf, zf, sf, of);
	const uint32_t d = c.df ? static_cast<uint32_t>(-static_cast<int32_t>(sizeof(T))) : sizeof(T);
	esi += d; edi += d;
}
template <class T> inline void repe_cmps(RC_STR_ARGS, RC_STR_FLAGS) {
	while (ecx) { cmps<T>(c, m, eax, ecx, esi, edi, cf, pf, zf, sf, of); --ecx; if (!zf) break; }
}
template <class T> inline void repne_cmps(RC_STR_ARGS, RC_STR_FLAGS) {
	while (ecx) { cmps<T>(c, m, eax, ecx, esi, edi, cf, pf, zf, sf, of); --ecx; if (zf) break; }
}

#define RC_STR_SIZES(op)                                                          \
	inline void op##8(RC_STR_ARGS) { op<uint8_t>(c, m, eax, ecx, esi, edi); }     \
	inline void op##16(RC_STR_ARGS) { op<uint16_t>(c, m, eax, ecx, esi, edi); }   \
	inline void op##32(RC_STR_ARGS) { op<uint32_t>(c, m, eax, ecx, esi, edi); }
#define RC_STR_SIZES_F(op)                                                                                 \
	inline void op##8(RC_STR_ARGS, RC_STR_FLAGS) { op<uint8_t>(c, m, eax, ecx, esi, edi, cf, pf, zf, sf, of); }   \
	inline void op##16(RC_STR_ARGS, RC_STR_FLAGS) { op<uint16_t>(c, m, eax, ecx, esi, edi, cf, pf, zf, sf, of); } \
	inline void op##32(RC_STR_ARGS, RC_STR_FLAGS) { op<uint32_t>(c, m, eax, ecx, esi, edi, cf, pf, zf, sf, of); }
RC_STR_SIZES(movs)
RC_STR_SIZES(rep_movs)
RC_STR_SIZES(stos)
RC_STR_SIZES(rep_stos)
RC_STR_SIZES(lods)
RC_STR_SIZES(rep_lods)
RC_STR_SIZES_F(scas)
RC_STR_SIZES_F(repe_scas)
RC_STR_SIZES_F(repne_scas)
RC_STR_SIZES_F(cmps)
RC_STR_SIZES_F(repe_cmps)
RC_STR_SIZES_F(repne_cmps)
#undef RC_STR_SIZES
#undef RC_STR_SIZES_F

// ------------------------------------------------------------------- x87
//
// The FPU is modelled with doubles. Windows runs x87 code with the precision
// control set to 53 bits, where x87 arithmetic rounds exactly like IEEE double
// arithmetic; docs/ARCHITECTURE.md lists where the model still differs.

#define FST(i) c.fpu.st[(c.fpu.top + (i)) & 7]

inline void fpush(Cpu& c, double v) { c.fpu.top = (c.fpu.top - 1) & 7; c.fpu.st[c.fpu.top] = v; }
inline void fpop(Cpu& c) { c.fpu.top = (c.fpu.top + 1) & 7; }

inline double fprec(const Cpu& c, double v) {
	return ((c.fpu.cw >> 8) & 3) == 0 ? static_cast<double>(static_cast<float>(v)) : v;
}

inline void farith(Cpu& c, int d, double s, char op, bool rev) {
	double& x = FST(d);
	const double a = rev ? s : x;
	const double b = rev ? x : s;
	double r;
	switch (op) {
	case '+': r = a + b; break;
	case '-': r = a - b; break;
	case '*': r = a * b; break;
	default: r = a / b; break;
	}
	x = fprec(c, r);
}

inline void fcom(Cpu& c, double a, double b) {
	uint16_t sw = c.fpu.sw & ~0x4700; // C1 = 0 as well
	if (std::isnan(a) || std::isnan(b)) sw |= 0x4500;
	else if (a < b) sw |= 0x0100;
	else if (a == b) sw |= 0x4000;
	c.fpu.sw = sw;
}

inline void fcomi(double a, double b, bool& cf, bool& pf, bool& zf) {
	if (std::isnan(a) || std::isnan(b)) { cf = pf = zf = true; return; }
	pf = false;
	cf = a < b;
	zf = a == b;
}

inline uint16_t fsw(const Cpu& c) { return static_cast<uint16_t>((c.fpu.sw & ~0x3800) | ((c.fpu.top & 7) << 11)); }

inline void fldcw(Cpu& c, uint16_t cw) {
	if ((cw & 0x300) != (c.fpu.cw & 0x300)) fpu_precision_changed(c, cw);
	c.fpu.cw = cw;
}

inline double fround(const Cpu& c, double v) {
	switch ((c.fpu.cw >> 10) & 3) {
	case 0: return std::nearbyint(v);
	case 1: return std::floor(v);
	case 2: return std::ceil(v);
	default: return std::trunc(v);
	}
}

template <class T> inline T fist_value(double r) {
	constexpr double lo = static_cast<double>(std::numeric_limits<T>::min());
	if (!(r >= lo && r < -lo)) return std::numeric_limits<T>::min(); // integer indefinite
	return static_cast<T>(r);
}
template <class T> inline T fist(Cpu& c, double v) { return fist_value<T>(fround(c, v)); }
template <class T> inline T fist_trunc(Cpu&, double v) { return fist_value<T>(std::trunc(v)); }

inline void fxam(Cpu& c) {
	const double v = FST(0);
	uint16_t sw = c.fpu.sw & ~0x4700;
	if (std::signbit(v)) sw |= 0x0200;
	switch (std::fpclassify(v)) {
	case FP_NAN: sw |= 0x0100; break;
	case FP_INFINITE: sw |= 0x0500; break;
	case FP_ZERO: sw |= 0x4000; break;
	// Double subnormals are normal numbers in an x87 register.
	default: sw |= 0x0400; break;
	}
	c.fpu.sw = sw;
}

// fsin/fcos/fptan/fsincos leave operands with |x| >= 2^63 unchanged and set
// C2 ("reduce the argument first"); otherwise they clear C2. The CRT's sin()
// and cos() test C2 right after the instruction.
inline bool ftrig_in_range(Cpu& c) {
	const double v = FST(0);
	if (std::isfinite(v) && std::fabs(v) >= 0x1p63) {
		c.fpu.sw |= 0x400;
		return false;
	}
	c.fpu.sw &= ~0x400;
	return true;
}
inline void fsin(Cpu& c) {
	if (ftrig_in_range(c)) FST(0) = std::sin(FST(0));
}
inline void fcos(Cpu& c) {
	if (ftrig_in_range(c)) FST(0) = std::cos(FST(0));
}
inline void fptan(Cpu& c) {
	if (!ftrig_in_range(c)) return;
	FST(0) = std::tan(FST(0));
	fpush(c, 1.0);
}
inline void fsincos(Cpu& c) {
	if (!ftrig_in_range(c)) return;
	const double v = FST(0);
	FST(0) = std::sin(v);
	fpush(c, std::cos(v));
}

// The x87's default NaN ("real indefinite"), the result of invalid operations.
inline constexpr double kIndefinite = std::bit_cast<double>(0xFFF8000000000000ull);

inline void fscale(Cpu& c) {
	const double s = std::trunc(FST(1));
	if (std::isnan(s)) {
		FST(0) += s; // NaN propagates
		return;
	}
	// 0 * 2^+inf and inf * 2^-inf are invalid.
	if (std::isinf(s) && (s > 0 ? FST(0) == 0.0 : std::isinf(FST(0)))) {
		FST(0) = kIndefinite;
		return;
	}
	// Beyond +-65536 every finite double overflows or underflows anyway; the
	// clamp keeps the int conversion defined.
	FST(0) = std::ldexp(FST(0), static_cast<int>(std::fmax(-65536.0, std::fmin(65536.0, s))));
}

// The complete remainder in one step (the x87 stops after 63 bits of
// exponent with C2 set, and code loops until C2 is clear). C0, C3, C1 get
// the low bits of the quotient, exact while it is below about 2^51.
inline void fprem(Cpu& c, bool ieee) {
	const double a = FST(0), b = FST(1);
	int qi = 0;
	const double r = ieee ? std::remquo(a, b, &qi) : std::fmod(a, b);
	unsigned q = 0;
	if (!std::isnan(r))
		q = ieee ? static_cast<unsigned>(qi < 0 ? -qi : qi)
		         : static_cast<unsigned>(std::fmod(std::fabs(std::nearbyint((a - r) / b)), 8.0));
	uint16_t sw = c.fpu.sw & ~0x4700;
	if (q & 4) sw |= 0x0100; // C0
	if (q & 2) sw |= 0x4000; // C3
	if (q & 1) sw |= 0x0200; // C1
	c.fpu.sw = sw;
	FST(0) = r;
}

// The exponent of a NaN is the NaN, of an infinity +inf, of a zero -inf;
// the significand is the operand itself.
inline void fxtract(Cpu& c) {
	const double v = FST(0);
	if (std::isnan(v) || std::isinf(v) || v == 0.0) {
		FST(0) = std::isnan(v) ? v : v == 0.0 ? -INFINITY : INFINITY;
		fpush(c, v);
		return;
	}
	int e = 0;
	const double f = std::frexp(v, &e); // v = f * 2^e, 0.5 <= |f| < 1
	FST(0) = static_cast<double>(e - 1);
	fpush(c, f * 2.0);
}

inline void fninit(Cpu& c) {
	fldcw(c, 0x037F);
	c.fpu.sw = 0;
	c.fpu.tw = 0xFFFF;
	c.fpu.top = 0;
}

double rdf80(const uint8_t* m, uint32_t a);
void wrf80(uint8_t* m, uint32_t a, double v);
void fnstenv(Cpu& c, uint8_t* m, uint32_t a);
void fldenv(Cpu& c, uint8_t* m, uint32_t a);
void fnsave(Cpu& c, uint8_t* m, uint32_t a);
void frstor(Cpu& c, uint8_t* m, uint32_t a);

// --------------------------------------------------- non-local transfers

// longjmp, SEH __except blocks and C++ catch continuations resume a function
// that is still running further up the host stack, at an address inside it
// (a resume point, found by the recompiler). A ret that pops another return
// address than its caller's call pushed returns from such a function instead
// (return_far). These functions run through run_resumable, and the transfer
// unwinds the host stack to them with a C++ exception.

// The jumping code restores ebp (longjmp and the EH runtime) and esp
// (longjmp, to its value after the setjmp call). At a resume point, ebp in a
// function that starts with push ebp; mov ebp, esp, else esp, is `depth`
// bytes below the entry esp of the call to resume; activations of a
// recursive function differ only there.
struct ResumePoint {
	uint32_t addr;
	uint32_t depth;
};

struct ResumeFrame {
	ResumeFrame* prev;
	uint32_t entry_esp; // esp at entry, pointing at the return address
	bool frame_pointer; // the points' depths are ebp's, else esp's
	const ResumePoint* points;
	uint32_t count;
};

struct Resume {
	const ResumeFrame* frame;
	uint32_t target;
};

struct Return {
	const ResumeFrame* frame;
};

// Runs body(c, 0), and body(c, target) again for every Resume aimed at this
// call. The body starts with the registers in c and every flag false. A
// Return aimed at this call returns with the registers in c.
inline void run_resumable(Cpu& c, void (*body)(Cpu&, uint32_t), const ResumePoint* points, uint32_t count,
                          bool frame_pointer) {
	ResumeFrame f{c.frames, c.esp, frame_pointer, points, count};
	c.frames = &f;
	struct Pop {
		Cpu& c;
		ResumeFrame& f;
		~Pop() { c.frames = f.prev; }
	} pop{c, f};
	uint32_t at = 0;
	for (;;) {
		try {
			body(c, at);
			return;
		} catch (const Resume& r) {
			if (r.frame != &f) throw;
			at = r.target;
		} catch (const Return& r) {
			if (r.frame != &f) throw;
			return;
		}
	}
}

// Called with the registers synced to c before an indirect transfer: throws
// Resume if `target` is a resume point of a running call that the restored
// ebp or esp belongs to.
inline void resume_if_live(Cpu& c, uint32_t target) {
	for (const ResumeFrame* f = c.frames; f; f = f->prev) {
		const uint32_t reg = f->frame_pointer ? c.ebp : c.esp;
		for (uint32_t k = 0; k < f->count; ++k)
			if (f->points[k].addr == target && reg + f->points[k].depth == f->entry_esp) throw Resume{f, target};
	}
}

// The ret at `ip` popped the return address at `slot`, which is not the one
// its caller's call pushed, with the registers synced to c: returns from the
// running call whose return address that is.
[[noreturn]] inline void return_far(Cpu& c, uint32_t slot, uint32_t ip) {
	for (const ResumeFrame* f = c.frames; f; f = f->prev)
		if (f->entry_esp == slot) throw Return{f};
	trap(c, ip, "ret pops a return address no running call pushed");
}

// ----------------------------------------------------- module descriptors

struct FnEntry {
	uint32_t addr;
	HostFn fn;
};

struct ImportDesc {
	const char* dll;
	const char* name;
	uint32_t iat; // guest address of the IAT slot
};

struct ExportDesc {
	const char* name;
	uint32_t addr;
};

struct ModuleDesc {
	const char* name; // file name, e.g. "Civ3Conquests.exe"
	const char* md5;  // of the original file the code was translated from
	uint64_t file_size;
	uint64_t fnv1a; // FNV-1a 64 of the original file, checked at load time
	uint32_t base, size, entry;
	const FnEntry* functions;
	uint32_t function_count;
	const ImportDesc* imports;
	HostFn* import_table; // filled by the loader, indexed like `imports`
	uint32_t import_count;
	const ExportDesc* exports;
	uint32_t export_count;
};

} // namespace rc

// Register file as C++ locals; synchronised with the context around calls.
#define RC_LOCALS                                                                            \
	uint8_t* const m = c.mem;                                                                \
	uint32_t eax = c.eax, ecx = c.ecx, edx = c.edx, ebx = c.ebx, esp = c.esp, ebp = c.ebp,  \
	         esi = c.esi, edi = c.edi;                                                       \
	bool cf = false, pf = false, zf = false, sf = false, of = false;                         \
	(void)cf; (void)pf; (void)zf; (void)sf; (void)of
#define RC_SYNC_OUT                                                                          \
	c.eax = eax; c.ecx = ecx; c.edx = edx; c.ebx = ebx; c.esp = esp; c.ebp = ebp;           \
	c.esi = esi; c.edi = edi
#define RC_SYNC_IN                                                                           \
	eax = c.eax; ecx = c.ecx; edx = c.edx; ebx = c.ebx; esp = c.esp; ebp = c.ebp;           \
	esi = c.esi; edi = c.edi
