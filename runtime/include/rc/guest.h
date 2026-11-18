// Guest execution model shared by the recompiled game code and the runtime.
//
// The recompiler (tools/tester/crates/recomp) turns every guest x86 function into a C++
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

// The stack audit's hooks in every guest memory access (rc/audit.h).
#ifdef RC_STACK_AUDIT
#include "rc/audit.h"
#define RC_AUDIT_READ(a, n) ::rc::audit::on_read((a), (n))
#define RC_AUDIT_WRITE(a, n) ::rc::audit::on_write((a), (n))
// Of a size known at compile time, which the hooks check inline.
#define RC_AUDIT_READ_N(a, n) ::rc::audit::read_n<(n)>(a)
#define RC_AUDIT_WRITE_N(a, n) ::rc::audit::write_n<(n)>(a)
#define RC_AUDIT_COPY(d, s, n) ::rc::audit::on_copy((d), (s), (n))
#define RC_AUDIT_HOST_READ(a, n) ::rc::audit::on_host_read((a), (n))
#else
#define RC_AUDIT_READ(a, n) ((void)(a), (void)(n))
#define RC_AUDIT_WRITE(a, n) ((void)(a), (void)(n))
#define RC_AUDIT_READ_N(a, n) ((void)(a))
#define RC_AUDIT_WRITE_N(a, n) ((void)(a))
#define RC_AUDIT_COPY(d, s, n) ((void)(d), (void)(s), (void)(n))
#define RC_AUDIT_HOST_READ(a, n) ((void)(a), (void)(n))
#endif

namespace rc {

// Host CPU differences the model handles (docs/ARCHITECTURE.md, "Host CPU").
// The defaults follow the host; tests define these to run another host's code
// paths on x86-64.
//   RC_HOST_FLIPS_NAN_SIGN: the host's default NaN is positive (see nan_flip).
//   RC_HOST_ALIGNED_ATOMICS_ONLY: atomics on unaligned addresses fault.
//   RC_HOST_LIBM_X86_NAN: the C library's functions return x86's default NaN
//   for invalid operations, not the host's (the UCRT on ARM64; see flib).
#if defined(__x86_64__)
#ifndef RC_HOST_FLIPS_NAN_SIGN
#define RC_HOST_FLIPS_NAN_SIGN 0
#endif
#ifndef RC_HOST_ALIGNED_ATOMICS_ONLY
#define RC_HOST_ALIGNED_ATOMICS_ONLY 0
#endif
#elif defined(__aarch64__)
#ifndef RC_HOST_FLIPS_NAN_SIGN
#define RC_HOST_FLIPS_NAN_SIGN 1
#endif
#ifndef RC_HOST_ALIGNED_ATOMICS_ONLY
#define RC_HOST_ALIGNED_ATOMICS_ONLY 1
#endif
#else
#error "unsupported host CPU (docs/ARCHITECTURE.md, \"Host CPU\")"
#endif
inline constexpr bool host_flips_nan_sign = RC_HOST_FLIPS_NAN_SIGN;
inline constexpr bool host_aligned_atomics_only = RC_HOST_ALIGNED_ATOMICS_ONLY;
#ifndef RC_HOST_LIBM_X86_NAN
#if defined(_WIN32) && defined(__aarch64__)
#define RC_HOST_LIBM_X86_NAN 1
#else
#define RC_HOST_LIBM_X86_NAN 0
#endif
#endif
inline constexpr bool host_libm_x86_nan = RC_HOST_LIBM_X86_NAN;
static_assert(std::endian::native == std::endian::little, "guest memory is accessed in host byte order");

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
	uint64_t xmm[8][2] = {}; // SSE registers (only bitwise ops and movdqu are supported)
	struct GuestThread* thread = nullptr;
	struct ResumeFrame* frames = nullptr; // innermost running function that can be resumed or returned from (run_resumable)
};

using HostFn = void (*)(Cpu&);

// Return address pushed for host->guest calls. Never executed: the guest's
// `ret` simply returns from the host call.
inline constexpr uint32_t return_to_host = 0x7FFEFFF0;

// Implemented by the runtime.
void call_indirect(Cpu& c, uint32_t target);
[[noreturn]] void trap(Cpu& c, uint32_t eip, const char* what);
void fpu_precision_changed(Cpu& c, uint16_t cw);
void unaligned_atomic_lock();
void unaligned_atomic_unlock();

// ---------------------------------------------------------------- memory

// The x87 model keeps its values in host doubles, so the NaN an invalid
// operation (0/0, sqrt(-1)) creates is the host's default NaN: negative on
// x86 like the x87's "real indefinite", positive on ARM64. Where it is
// positive, the model keeps every NaN with its sign bit inverted: the host's
// default NaN then stands for real indefinite, and a propagated NaN keeps
// its guest sign. nan_flip converts between guest and model values (both
// ways); x87 loads and stores, fabs_x87 and fxam apply it.
template <class F> inline F nan_flip(F v) {
	if constexpr (host_flips_nan_sign)
		if (std::isnan(v)) return -v;
	return v;
}

// With the audit's hooks inside, GCC leaves out-of-line copies of these in
// the recompiled code's large functions, and a call per access cost more
// than the hooks' inline tests.
#ifdef RC_STACK_AUDIT
#define RC_ACCESS_INLINE RC_AUDIT_INLINE
#else
#define RC_ACCESS_INLINE inline
#endif
template <class T> RC_ACCESS_INLINE T rdT(const uint8_t* m, uint32_t a) {
	RC_AUDIT_READ_N(a, sizeof(T));
	T v;
	std::memcpy(&v, m + a, sizeof(T));
	return v;
}
template <class T> RC_ACCESS_INLINE void wrT(uint8_t* m, uint32_t a, T v) {
	RC_AUDIT_WRITE_N(a, sizeof(T));
	std::memcpy(m + a, &v, sizeof(T));
}
RC_ACCESS_INLINE uint8_t rd8(const uint8_t* m, uint32_t a) { return rdT<uint8_t>(m, a); }
RC_ACCESS_INLINE uint16_t rd16(const uint8_t* m, uint32_t a) { return rdT<uint16_t>(m, a); }
RC_ACCESS_INLINE uint32_t rd32(const uint8_t* m, uint32_t a) { return rdT<uint32_t>(m, a); }
RC_ACCESS_INLINE uint64_t rd64(const uint8_t* m, uint32_t a) { return rdT<uint64_t>(m, a); }
// x87 loads and stores (the model's representation, see nan_flip).
RC_ACCESS_INLINE float rdf32(const uint8_t* m, uint32_t a) { return nan_flip(rdT<float>(m, a)); }
RC_ACCESS_INLINE double rdf64(const uint8_t* m, uint32_t a) { return nan_flip(rdT<double>(m, a)); }
RC_ACCESS_INLINE void wr8(uint8_t* m, uint32_t a, uint8_t v) { wrT(m, a, v); }
RC_ACCESS_INLINE void wr16(uint8_t* m, uint32_t a, uint16_t v) { wrT(m, a, v); }
RC_ACCESS_INLINE void wr32(uint8_t* m, uint32_t a, uint32_t v) { wrT(m, a, v); }
RC_ACCESS_INLINE void wr64(uint8_t* m, uint32_t a, uint64_t v) { wrT(m, a, v); }
RC_ACCESS_INLINE void wrf32(uint8_t* m, uint32_t a, float v) { wrT(m, a, nan_flip(v)); }
RC_ACCESS_INLINE void wrf64(uint8_t* m, uint32_t a, double v) { wrT(m, a, nan_flip(v)); }
#ifdef RC_STACK_AUDIT
// The recompiled code's accesses in an audit build, which give the audit the
// instruction at `ip` that makes them (rc::audit::insn_ip).
template <class T> RC_ACCESS_INLINE T rdT_at(uint32_t ip, const uint8_t* m, uint32_t a) {
	::rc::audit::read_n<sizeof(T)>(a, ip);
	T v;
	std::memcpy(&v, m + a, sizeof(T));
	return v;
}
template <class T> RC_ACCESS_INLINE void wrT_at(uint32_t ip, uint8_t* m, uint32_t a, T v) {
	::rc::audit::write_n<sizeof(T)>(a, ip);
	std::memcpy(m + a, &v, sizeof(T));
}
RC_ACCESS_INLINE uint8_t rd8_at(uint32_t ip, const uint8_t* m, uint32_t a) { return rdT_at<uint8_t>(ip, m, a); }
RC_ACCESS_INLINE uint16_t rd16_at(uint32_t ip, const uint8_t* m, uint32_t a) { return rdT_at<uint16_t>(ip, m, a); }
RC_ACCESS_INLINE uint32_t rd32_at(uint32_t ip, const uint8_t* m, uint32_t a) { return rdT_at<uint32_t>(ip, m, a); }
RC_ACCESS_INLINE uint64_t rd64_at(uint32_t ip, const uint8_t* m, uint32_t a) { return rdT_at<uint64_t>(ip, m, a); }
RC_ACCESS_INLINE float rdf32_at(uint32_t ip, const uint8_t* m, uint32_t a) { return nan_flip(rdT_at<float>(ip, m, a)); }
RC_ACCESS_INLINE double rdf64_at(uint32_t ip, const uint8_t* m, uint32_t a) { return nan_flip(rdT_at<double>(ip, m, a)); }
RC_ACCESS_INLINE void wr8_at(uint32_t ip, uint8_t* m, uint32_t a, uint8_t v) { wrT_at(ip, m, a, v); }
RC_ACCESS_INLINE void wr16_at(uint32_t ip, uint8_t* m, uint32_t a, uint16_t v) { wrT_at(ip, m, a, v); }
RC_ACCESS_INLINE void wr32_at(uint32_t ip, uint8_t* m, uint32_t a, uint32_t v) { wrT_at(ip, m, a, v); }
RC_ACCESS_INLINE void wr64_at(uint32_t ip, uint8_t* m, uint32_t a, uint64_t v) { wrT_at(ip, m, a, v); }
RC_ACCESS_INLINE void wrf32_at(uint32_t ip, uint8_t* m, uint32_t a, float v) { wrT_at(ip, m, a, nan_flip(v)); }
RC_ACCESS_INLINE void wrf64_at(uint32_t ip, uint8_t* m, uint32_t a, double v) { wrT_at(ip, m, a, nan_flip(v)); }
#endif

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
//
// Locked instructions. x86 allows them on any address; hosts that fault on
// unaligned atomics update an unaligned operand with a compare-and-swap on
// the aligned 8-byte word that holds it, or under a lock when it straddles
// two words. A straddling operand is then atomic only against other locked
// accesses that also straddle: the native and compare-and-swap paths do not
// take the lock. The game's locked operands are aligned.

template <class T> inline T* gp(uint8_t* m, uint32_t a) { return reinterpret_cast<T*>(m + a); }

// Replaces the T at p with f(old) atomically and returns old.
template <class T, class F> inline T atomic_update_unaligned(uint8_t* p, F f) {
	static_assert(sizeof(T) < 8);
	const uintptr_t at = reinterpret_cast<uintptr_t>(p);
	const unsigned off = at & 7;
	if (off + sizeof(T) <= 8) {
		auto* const word = reinterpret_cast<uint64_t*>(at - off);
		const unsigned shift = off * 8;
		const uint64_t mask = ((uint64_t{1} << (sizeof(T) * 8)) - 1) << shift;
		uint64_t cur = __atomic_load_n(word, __ATOMIC_RELAXED);
		for (;;) {
			const T old = static_cast<T>(cur >> shift);
			const uint64_t next = (cur & ~mask) | (static_cast<uint64_t>(f(old)) << shift);
			if (__atomic_compare_exchange_n(word, &cur, next, true, __ATOMIC_SEQ_CST, __ATOMIC_RELAXED)) return old;
		}
	}
	// Fault (on an unmapped or read-only page) before taking the lock, not
	// while holding it: the tester recovers from guest faults.
	__atomic_fetch_or(p, uint8_t{0}, __ATOMIC_RELAXED);
	__atomic_fetch_or(p + sizeof(T) - 1, uint8_t{0}, __ATOMIC_RELAXED);
	unaligned_atomic_lock();
	T old;
	std::memcpy(&old, p, sizeof(T));
	const T next = f(old);
	std::memcpy(p, &next, sizeof(T));
	unaligned_atomic_unlock();
	return old;
}

template <class T> inline bool atomic_misaligned(const uint8_t* p) {
	return host_aligned_atomics_only && (reinterpret_cast<uintptr_t>(p) & (sizeof(T) - 1));
}

#define RC_ATOMIC_FETCH(op, bits, expr)                                                                  \
	inline uint##bits##_t atomic_fetch_##op##bits(uint8_t* m, uint32_t a, uint##bits##_t v) {            \
		using T = uint##bits##_t;                                                                        \
		RC_AUDIT_READ_N(a, sizeof(T));                                                                   \
		RC_AUDIT_WRITE_N(a, sizeof(T));                                                                  \
		if (atomic_misaligned<T>(m + a)) [[unlikely]]                                                    \
			return atomic_update_unaligned<T>(m + a, [v](T o) { return static_cast<T>(expr); });         \
		return __atomic_fetch_##op(gp<T>(m, a), v, __ATOMIC_SEQ_CST);                                    \
	}
#define RC_ATOMIC_OPS(bits)                                                                              \
	inline uint##bits##_t atomic_xchg##bits(uint8_t* m, uint32_t a, uint##bits##_t v) {                  \
		using T = uint##bits##_t;                                                                        \
		RC_AUDIT_READ_N(a, sizeof(T));                                                                   \
		RC_AUDIT_WRITE_N(a, sizeof(T));                                                                  \
		if (atomic_misaligned<T>(m + a)) [[unlikely]]                                                    \
			return atomic_update_unaligned<T>(m + a, [v](T) { return v; });                              \
		return __atomic_exchange_n(gp<T>(m, a), v, __ATOMIC_SEQ_CST);                                    \
	}                                                                                                    \
	inline uint##bits##_t atomic_cmpxchg##bits(uint8_t* m, uint32_t a, uint##bits##_t e, uint##bits##_t n) { \
		using T = uint##bits##_t;                                                                        \
		RC_AUDIT_READ_N(a, sizeof(T));                                                                   \
		RC_AUDIT_WRITE_N(a, sizeof(T));                                                                  \
		if (atomic_misaligned<T>(m + a)) [[unlikely]]                                                    \
			return atomic_update_unaligned<T>(m + a, [e, n](T o) { return o == e ? n : o; });            \
		__atomic_compare_exchange_n(gp<T>(m, a), &e, n, false, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST);      \
		return e;                                                                                        \
	}                                                                                                    \
	RC_ATOMIC_FETCH(add, bits, o + v)                                                                    \
	RC_ATOMIC_FETCH(sub, bits, o - v)                                                                    \
	RC_ATOMIC_FETCH(and, bits, o & v)                                                                    \
	RC_ATOMIC_FETCH(or, bits, o | v)                                                                     \
	RC_ATOMIC_FETCH(xor, bits, o ^ v)
RC_ATOMIC_OPS(8)
RC_ATOMIC_OPS(16)
RC_ATOMIC_OPS(32)
#undef RC_ATOMIC_OPS
#undef RC_ATOMIC_FETCH

// ----------------------------------------------------- system instructions

void cpuid(uint32_t& eax, uint32_t& ebx, uint32_t& ecx, uint32_t& edx);
void rdtsc(uint32_t& eax, uint32_t& edx);

// Begins each block of a guest loop that has no way out (a `jmp $`). C++ lets a compiler
// assume that a loop without volatile or atomic accesses, I/O or synchronisation ends
// ([intro.progress]), and Clang deletes every path into one, the code before it included.
inline void spin() {
	volatile uint8_t pass = 0;
	(void)pass;
}

// --------------------------------------------------- string instructions

#define RC_STR_ARGS Cpu &c, uint8_t *m, uint32_t &eax, uint32_t &ecx, uint32_t &esi, uint32_t &edi
#define RC_STR_FLAGS bool &cf, bool &pf, bool &zf, bool &sf, bool &of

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
		RC_AUDIT_COPY(edi, esi, static_cast<uint32_t>(bytes));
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
	const uint32_t n = ecx;
	const uint64_t bytes = static_cast<uint64_t>(n) * sizeof(T);
	if (!c.df && n && edi + bytes <= 0x100000000ull) {
		RC_AUDIT_WRITE(edi, static_cast<uint32_t>(bytes));
		uint8_t* const to = m + edi;
		const T v = static_cast<T>(eax);
		// An element of one byte repeated, as zeroing's, is memset's.
		constexpr T ones = static_cast<T>(static_cast<T>(~T{0}) / 0xFFu);
		if (v == static_cast<T>(static_cast<uint8_t>(v) * ones)) {
			std::memset(to, static_cast<uint8_t>(v), bytes);
		} else {
			// The count and the element are locals, as a write through `to`
			// could be to ecx or eax for all the compiler knows, which would
			// make it read them again after each element.
			for (uint32_t k = 0; k < n; ++k) std::memcpy(to + static_cast<size_t>(k) * sizeof(T), &v, sizeof(T));
		}
		edi += static_cast<uint32_t>(bytes); ecx = 0;
		return;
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

inline double fquiet(double v) {
	return std::isnan(v) ? std::bit_cast<double>(std::bit_cast<uint64_t>(v) | (1ull << 51)) : v;
}

// x87 loads quiet a signalling NaN. Explicitly: the compiler may drop a
// float-double-float round trip. Arithmetic keeps m64 operands as they are
// (rdf64), for fnan's choice; 80-bit loads never give signalling NaNs.
inline double ldf32(const uint8_t* m, uint32_t a) { return fquiet(static_cast<double>(rdf32(m, a))); }
inline double ldf64(const uint8_t* m, uint32_t a) { return fquiet(rdf64(m, a)); }
#ifdef RC_STACK_AUDIT
inline double ldf32_at(uint32_t ip, const uint8_t* m, uint32_t a) {
	return fquiet(static_cast<double>(rdf32_at(ip, m, a)));
}
inline double ldf64_at(uint32_t ip, const uint8_t* m, uint32_t a) { return fquiet(rdf64_at(ip, m, a)); }
#endif

// The x87's result for an operation on a and b when either is a NaN: a quiet
// NaN wins over a signalling one, then the larger significand, then the
// positive sign; the result is quiet. Host arithmetic picks an operand by its
// own rules (by position, and the compiler may swap operands).
inline double fnan(double a, double b) {
	constexpr uint64_t quiet = 1ull << 51, frac = (1ull << 52) - 1;
	const uint64_t ua = std::bit_cast<uint64_t>(a), ub = std::bit_cast<uint64_t>(b);
	uint64_t r;
	if (!std::isnan(b)) r = ua;
	else if (!std::isnan(a)) r = ub;
	else if ((ua & quiet) != (ub & quiet)) r = (ua & quiet) ? ua : ub;
	else if ((ua & frac) != (ub & frac)) r = (ua & frac) > (ub & frac) ? ua : ub;
	else r = std::signbit(nan_flip(a)) ? ub : ua;
	return std::bit_cast<double>(r | quiet);
}

// a op b (+, -, * or /) rounded to the precision control, as the x87 rounds
// it: once. Under 24-bit precision the double result, rounded to 53 bits
// first, can fall halfway between two floats where the exact one does not
// (an operand of more than 24 bits: fild's int32 plus a float), and
// rounding it to nearest again then picks by evenness instead of by where
// the exact result lies; the error of the double result, which these
// operations give exactly, decides that tie. The directed modes round
// both times the same way, which gives the same result as rounding once.
inline double fop(const Cpu& c, double a, double b, char op) {
	if (std::isunordered(a, b)) [[unlikely]] return fnan(a, b);
	double r, err = 0; // the exact result is r + err, or its sign for a quotient
	switch (op) {
	case '+': r = a + b; break;
	case '-': r = a - b; break;
	case '*': r = a * b; break;
	default: r = a / b; break;
	}
	if (((c.fpu.cw >> 8) & 3) != 0) return r;
	const float f = static_cast<float>(r);
	if (((c.fpu.cw >> 10) & 3) != 0 || static_cast<double>(f) == r || !std::isfinite(r)) return f;
	const float g = std::nextafter(f, r > f ? INFINITY : -INFINITY);
	if (r - static_cast<double>(f) != static_cast<double>(g) - r) return f; // not a tie
	switch (op) {
	case '+': {
		const double bb = r - a; // TwoSum
		err = (a - (r - bb)) + (b - bb);
		break;
	}
	case '-': {
		const double bb = r - a;
		err = (a - (r - bb)) - (b + bb);
		break;
	}
	case '*': err = std::fma(a, b, -r); break;
	default: err = std::copysign(1.0, b) * -std::fma(r, b, -a); break;
	}
	if (err == 0) return f;
	return (err > 0) == (g > f) ? g : f;
}

inline void farith(Cpu& c, int d, double s, char op, bool rev) {
	double& x = FST(d);
	x = rev ? fop(c, s, x, op) : fop(c, x, s, op);
}

// fabs clears the guest's sign bit.
inline double fabs_x87(double v) { return nan_flip(std::fabs(nan_flip(v))); }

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
	if (std::signbit(nan_flip(v))) sw |= 0x0200;
	switch (std::fpclassify(v)) {
	case FP_NAN: sw |= 0x0100; break;
	case FP_INFINITE: sw |= 0x0500; break;
	case FP_ZERO: sw |= 0x4000; break;
	// Double subnormals are normal numbers in an x87 register.
	default: sw |= 0x0400; break;
	}
	c.fpu.sw = sw;
}

// The x87's default NaN ("real indefinite"), the result of invalid operations,
// as the model holds it (see nan_flip).
inline constexpr double kIndefinite =
	std::bit_cast<double>(host_flips_nan_sign ? 0x7FF8000000000000ull : 0xFFF8000000000000ull);

// The result of a C library function of `x`: where the library returns x86's
// default NaN for an invalid operation, the NaN it makes is the model's
// (a NaN operand's propagates as it is).
inline double flib(double r, double x) {
	if constexpr (host_libm_x86_nan)
		if (std::isnan(r) && !std::isnan(x)) return kIndefinite;
	return r;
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
	if (ftrig_in_range(c)) FST(0) = flib(std::sin(FST(0)), FST(0));
}
inline void fcos(Cpu& c) {
	if (ftrig_in_range(c)) FST(0) = flib(std::cos(FST(0)), FST(0));
}
// An invalid operand (NaN, infinity) pushes the NaN result instead of 1.
inline void fptan(Cpu& c) {
	if (!ftrig_in_range(c)) return;
	const double t = flib(std::tan(FST(0)), FST(0));
	FST(0) = t;
	fpush(c, std::isnan(t) ? t : 1.0);
}
inline void fsincos(Cpu& c) {
	if (!ftrig_in_range(c)) return;
	const double v = FST(0);
	FST(0) = flib(std::sin(v), v);
	fpush(c, flib(std::cos(v), v));
}

// pow() matches the x87 in the CRT's exp() (f2xm1; fld1; faddp) more often
// than exp2() does. Some libms (musl) return a new NaN for pow(2, NaN).
inline void f2xm1(Cpu& c) {
	const double v = FST(0);
	FST(0) = std::isnan(v) ? fquiet(v) : std::pow(2.0, v) - 1.0;
}

inline void fscale(Cpu& c) {
	if (std::isunordered(FST(0), FST(1))) {
		FST(0) = fnan(FST(0), FST(1));
		return;
	}
	const double s = std::trunc(FST(1));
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
	const double r = std::isunordered(a, b) ? fnan(a, b) : flib(ieee ? std::remquo(a, b, &qi) : std::fmod(a, b), 0.0);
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
// the significand is the operand itself. libm leaves frexp's exponent
// unspecified for NaNs and infinities.
inline void fxtract(Cpu& c) {
	const double v = FST(0);
	if (std::isnan(v)) {
		FST(0) = fquiet(v);
		fpush(c, FST(0));
		return;
	}
	if (std::isinf(v) || v == 0.0) {
		FST(0) = v == 0.0 ? -INFINITY : INFINITY;
		fpush(c, v);
		return;
	}
	int e = 0;
	const double f = std::frexp(v, &e); // v = f * 2^e, 0.5 <= |f| < 1
	FST(0) = static_cast<double>(e - 1);
	fpush(c, f * 2.0);
}

// Two-operand transcendentals: ST(1) op ST(0), popped into ST(0).
inline void ftrans2(Cpu& c, double v) {
	const double x = FST(0), y = FST(1);
	fpop(c);
	FST(0) = std::isunordered(x, y) ? fnan(x, y) : v;
}
// The operands' NaNs are ftrans2's, so any NaN of these is a new one.
inline void fpatan(Cpu& c) { ftrans2(c, flib(std::atan2(FST(1), FST(0)), 0.0)); }
inline void fyl2x(Cpu& c) { ftrans2(c, flib(FST(1) * std::log2(FST(0)), 0.0)); }
inline void fyl2xp1(Cpu& c) { ftrans2(c, flib(FST(1) * (std::log1p(FST(0)) / std::numbers::ln2), 0.0)); }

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

// Guest memory [addr, addr + size).
struct MemRange {
	uint32_t addr, size;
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
	// What the dropped libraries' original code writes and the game never
	// reads, which the golden master's state hash leaves out
	// (tools/tester/data/areas.toml).
	const MemRange* unhashed;
	uint32_t unhashed_count;
};

// Where a hand-written function leaves its result (overrides.toml's
// `returns`), as the shadow check compares it.
enum class ShadowReturns : uint8_t { none, al, ax, eax, edx_eax, st0 };

// A hand-written function's original, recompiled for the shadow check
// (CIV3_SHADOW, civ3/state/shadow.cpp): its name, entry and code, where it
// leaves its result, the parts of eax, ecx and edx that later code reads
// (three bits each: the low byte, the high byte and the upper half), the
// bytes of its frame that later code reads, at offsets from its entry esp
// (`frame` of them), and the bytes of its stack arguments, which no caller
// reads after it returns for one with overrides.toml's `dead_args`, and 0
// otherwise (the recompiler's table, tools/tester/crates/recomp/src/emit.rs).
struct ShadowDesc {
	const char* name;
	uint32_t entry;
	HostFn original;
	ShadowReturns returns;
	uint32_t keeps_registers;
	const MemRange* frame;
	uint32_t frame_count;
	uint32_t dead_args;
	// overrides.toml's `platform = true`: a C runtime function on the
	// platform's, whose original works on state the platform keeps instead.
	bool platform;
};

// A shadow build's note of `size` bytes at `at` just copied from stack that
// nothing set (tools/tester/data/dead-copies.toml's stores, and
// civ3::dead_stack_copied's), which the shadow check takes with what they
// hold.
void shadow_dead_copy(const uint8_t* mem, uint32_t at, uint32_t size);
// A shadow build's note of the dword at `at`, a place where its writer
// leaves a pointer into frames that are gone once its caller returns
// (civ3::frame_pointer_left), with what it holds.
void shadow_frame_place(const uint8_t* mem, uint32_t at);

} // namespace rc

// Register file as C++ locals, loaded from the context on entry and after
// each call. Where control leaves, the recompiler stores the registers the
// function writes (tools/tester/crates/recomp/src/sync.rs).
#define RC_LOCALS                                                                            \
	uint8_t* const m = c.mem;                                                                \
	uint32_t eax = c.eax, ecx = c.ecx, edx = c.edx, ebx = c.ebx, esp = c.esp, ebp = c.ebp,  \
	         esi = c.esi, edi = c.edi;                                                       \
	bool cf = false, pf = false, zf = false, sf = false, of = false;                         \
	(void)cf; (void)pf; (void)zf; (void)sf; (void)of
#define RC_SYNC_IN                                                                           \
	eax = c.eax; ecx = c.ecx; edx = c.edx; ebx = c.ebx; esp = c.esp; ebp = c.ebp;           \
	esi = c.esi; edi = c.edi
