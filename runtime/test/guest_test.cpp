// Checks of the host-dependent parts of rc/guest.h (docs/ARCHITECTURE.md,
// "Host CPU"): x87 NaN bit patterns and locked instructions on unaligned
// addresses. Built twice: for this host (guest_test) and with ARM64's code
// paths (guest_test_arm64_paths, GUEST_TEST_FORCED). Expected NaN results
// are what an x87 does. Run with `ctest --test-dir build`.

#include "rc/guest.h"

#include <atomic>
#include <chrono>
#include <cstdio>
#include <iterator>
#include <thread>
#include <vector>

static int g_fail = 0;
#define CHECK(cond)                                                     \
	do {                                                                \
		if (!(cond)) {                                                  \
			++g_fail;                                                   \
			std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
		}                                                               \
	} while (0)
#define CHECK_EQ(a, b)                                                                                    \
	do {                                                                                                  \
		const uint64_t va = (a), vb = (b);                                                                \
		if (va != vb) {                                                                                   \
			++g_fail;                                                                                     \
			std::printf("FAIL %s:%d: %s == %s (%llx != %llx)\n", __FILE__, __LINE__, #a, #b,             \
			            static_cast<unsigned long long>(va), static_cast<unsigned long long>(vb));         \
		}                                                                                                 \
	} while (0)

namespace {

constexpr uint64_t kIndefinite = 0xFFF8000000000000ull; // the x87's default NaN
constexpr uint64_t kSign = 1ull << 63;

alignas(64) uint8_t g_mem[64];

// Guest values through the model: loads as fld m64, stores as fst m64.
double fld(uint64_t bits) {
	rc::wr64(g_mem, 0, bits);
	return rc::ldf64(g_mem, 0);
}
uint64_t fst(double v) {
	rc::wrf64(g_mem, 0, v);
	return rc::rd64(g_mem, 0);
}

// farith on ST(0) = a and the operand b (from a register or memory).
uint64_t arith(double a, double b, char op) {
	rc::Cpu c;
	rc::fpush(c, a);
	rc::farith(c, 0, b, op, false);
	return fst(FST(0));
}

void nans() {
	// Volatile, so the compiler cannot fold the invalid operations.
	volatile double zero = 0.0, inf = INFINITY, minus_one = -1.0;
	// Invalid operations give the host's default NaN, which the model
	// stores as real indefinite (with the forced ARM64 paths on x86-64: as
	// its positive twin).
	const uint64_t indefinite = std::signbit(zero / zero) != rc::host_flips_nan_sign ? kIndefinite
	                                                                                 : kIndefinite & ~kSign;
#ifndef GUEST_TEST_FORCED
	// This host's default NaN matches its RC_HOST_FLIPS_NAN_SIGN.
	CHECK_EQ(indefinite, kIndefinite);
#endif
	CHECK_EQ(arith(zero, zero, '/'), indefinite);
	CHECK_EQ(arith(inf, inf, '-'), indefinite);
	CHECK_EQ(arith(zero, inf, '*'), indefinite);
	{
		rc::Cpu c;
		CHECK_EQ(fst(rc::fprec(c, std::sqrt(minus_one))), indefinite);
		rc::fpush(c, inf);
		rc::fsin(c);
		CHECK_EQ(fst(FST(0)), indefinite);
		rc::wrf32(g_mem, 8, static_cast<float>(FST(0)));
		CHECK_EQ(rc::rd32(g_mem, 8), static_cast<uint32_t>(indefinite >> 32) & 0xFFC00000u);
		rc::wrf80(g_mem, 16, FST(0));
		CHECK_EQ(rc::rd64(g_mem, 16), 0xC000000000000000ull);
		CHECK_EQ(rc::rd16(g_mem, 24), (indefinite & kSign) ? 0xFFFF : 0x7FFF);
	}

	// Under 24-bit precision an operation rounds once, as the x87 does: an
	// int above 2^24 (fild) plus a little is above the halfway point that
	// its double sum rounds to, which rounding again to nearest even would
	// take down.
	{
		rc::Cpu c;
		c.fpu.cw = 0x007F;
		volatile double big = 16777217.0, tiny = 0x1p-60;
		CHECK_EQ(fst(rc::fop(c, big, tiny, '+')), fst(16777218.0));
		CHECK_EQ(fst(rc::fop(c, big, tiny, '-')), fst(16777216.0));
		CHECK_EQ(fst(rc::fop(c, -big, tiny, '+')), fst(-16777216.0));
		CHECK_EQ(fst(rc::fop(c, big, 0.0, '+')), fst(16777216.0)); // a true tie: to even
		CHECK_EQ(fst(rc::fop(c, big, 1.0, '*')), fst(16777216.0));
		c.fpu.cw = 0x027F;
		CHECK_EQ(fst(rc::fop(c, big, tiny, '+')), fst(16777217.0));
	}

	// Loads and stores keep sign and payload; fld m64 and float loads quiet
	// a signalling NaN (as the x87 does).
	for (uint64_t v : {uint64_t{0x7FF8000000000123}, uint64_t{0xFFF8000000000123}, uint64_t{0x7FF8000000000000},
	                   kIndefinite})
		CHECK_EQ(fst(fld(v)), v);
	CHECK_EQ(fst(fld(0x7FF0000000000123ull)), 0x7FF8000000000123ull);
	CHECK_EQ(fst(fld(0xFFF0000000000123ull)), 0xFFF8000000000123ull);
	for (uint32_t v : {0x7FC12345u, 0xFFC12345u, 0x7FA17FD9u}) {
		rc::wr32(g_mem, 0, v);
		const double d = rc::ldf32(g_mem, 0);
		rc::wrf32(g_mem, 8, static_cast<float>(d));
		CHECK_EQ(rc::rd32(g_mem, 8), v | 0x00400000u);
	}
	for (uint16_t se : {0x7FFF, 0xFFFF}) {
		rc::wr64(g_mem, 0, 0xC000000000000000ull);
		rc::wr16(g_mem, 8, se);
		const double d = rc::rdf80(g_mem, 0);
		CHECK_EQ(fst(d), (se & 0x8000) ? kIndefinite : kIndefinite & ~kSign);
		rc::wrf80(g_mem, 16, d);
		CHECK_EQ(rc::rd16(g_mem, 24), se);
	}

	// fchs flips the guest's sign, fabs clears it, fxam reports it in C1.
	CHECK_EQ(fst(-fld(0x7FF8000000000123ull)), 0xFFF8000000000123ull);
	CHECK_EQ(fst(rc::fabs_x87(fld(0xFFF8000000000123ull))), 0x7FF8000000000123ull);
	CHECK_EQ(fst(rc::fabs_x87(fld(0x7FF8000000000123ull))), 0x7FF8000000000123ull);
	for (uint64_t v : {uint64_t{0x7FF8000000000123}, kIndefinite}) {
		rc::Cpu c;
		rc::fpush(c, fld(v));
		rc::fxam(c);
		CHECK_EQ(c.fpu.sw & 0x4700, (v & kSign) ? 0x0300 : 0x0100);
	}

	// f2xm1 keeps a NaN operand's sign and payload.
	for (uint64_t v : {uint64_t{0x7FF8000000000123}, uint64_t{0xFFF8000000000123}}) {
		rc::Cpu c;
		rc::fpush(c, fld(v));
		rc::f2xm1(c);
		CHECK_EQ(fst(FST(0)), v);
	}

	// Two NaNs: the larger significand, then the positive one; a signalling
	// memory operand loses to a quiet NaN.
	const double q1 = fld(0x7FF8000000000001ull), q2 = fld(0x7FF8000000000002ull);
	const double nq1 = fld(0xFFF8000000000001ull), nq2 = fld(0xFFF8000000000002ull);
	for (char op : {'+', '-', '*', '/'}) {
		CHECK_EQ(arith(q1, q2, op), 0x7FF8000000000002ull);
		CHECK_EQ(arith(q2, q1, op), 0x7FF8000000000002ull);
		CHECK_EQ(arith(nq1, q1, op), 0x7FF8000000000001ull);
		CHECK_EQ(arith(q1, nq1, op), 0x7FF8000000000001ull);
		CHECK_EQ(arith(nq2, nq1, op), 0xFFF8000000000002ull);
		CHECK_EQ(arith(1.0, nq1, op), 0xFFF8000000000001ull);
		rc::wr64(g_mem, 8, 0x7FF0000000000009ull); // signalling, as a memory operand
		CHECK_EQ(arith(q2, rc::rdf64(g_mem, 8), op), 0x7FF8000000000002ull);
		CHECK_EQ(arith(1.0, rc::rdf64(g_mem, 8), op), 0x7FF8000000000009ull);
	}
}

// ------------------------------------------------------------- atomics

template <class T> T get(const uint8_t* p) {
	T v;
	std::memcpy(&v, p, sizeof(T));
	return v;
}

// Every operation at every offset of a 32-byte buffer: the old value, the
// new value, and the bytes around the operand untouched.
template <class T, class Op, class Ref> void check_op(const char* name, Op op, Ref ref) {
	alignas(16) uint8_t buf[32];
	for (uint32_t off = 0; off + sizeof(T) <= sizeof buf; ++off) {
		for (uint32_t k = 0; k < sizeof buf; ++k) buf[k] = static_cast<uint8_t>(0x5A + 37 * k);
		uint8_t before[sizeof buf];
		std::memcpy(before, buf, sizeof buf);
		const T old = get<T>(buf + off);
		const T got = op(buf, off);
		const T want = ref(old);
		if (got != old || get<T>(buf + off) != want) {
			++g_fail;
			std::printf("FAIL %s%zu at offset %u: returned %llx (want %llx), stored %llx (want %llx)\n", name,
			            sizeof(T) * 8, off, static_cast<unsigned long long>(got), static_cast<unsigned long long>(old),
			            static_cast<unsigned long long>(get<T>(buf + off)), static_cast<unsigned long long>(want));
		}
		std::memcpy(buf + off, before + off, sizeof(T));
		CHECK(std::memcmp(buf, before, sizeof buf) == 0);
	}
}

template <class T> using Fetch = T (*)(uint8_t*, uint32_t, T);

template <class T> void atomics_of(Fetch<T> xchg, T (*cmpxchg)(uint8_t*, uint32_t, T, T), Fetch<T> add,
                                   Fetch<T> sub, Fetch<T> and_, Fetch<T> or_, Fetch<T> xor_) {
	const T v = static_cast<T>(0xC3A59617u);
	check_op<T>("xchg", [&](uint8_t* m, uint32_t a) { return xchg(m, a, v); }, [&](T) { return v; });
	check_op<T>("add", [&](uint8_t* m, uint32_t a) { return add(m, a, v); }, [&](T o) { return T(o + v); });
	check_op<T>("sub", [&](uint8_t* m, uint32_t a) { return sub(m, a, v); }, [&](T o) { return T(o - v); });
	check_op<T>("and", [&](uint8_t* m, uint32_t a) { return and_(m, a, v); }, [&](T o) { return T(o & v); });
	check_op<T>("or", [&](uint8_t* m, uint32_t a) { return or_(m, a, v); }, [&](T o) { return T(o | v); });
	check_op<T>("xor", [&](uint8_t* m, uint32_t a) { return xor_(m, a, v); }, [&](T o) { return T(o ^ v); });
	// cmpxchg, failing (a value no operand holds) and succeeding.
	check_op<T>("cmpxchg", [&](uint8_t* m, uint32_t a) { return cmpxchg(m, a, T(0x1111), v); },
	            [&](T o) { return o; });
	check_op<T>("cmpxchg", [&](uint8_t* m, uint32_t a) { return cmpxchg(m, a, get<T>(m + a), v); },
	            [&](T) { return v; });
	// The fallback itself, also on hosts that never need it.
	check_op<T>("atomic_update_unaligned",
	            [&](uint8_t* m, uint32_t a) { return rc::atomic_update_unaligned<T>(m + a, [&](T o) { return T(o + v); }); },
	            [&](T o) { return T(o + v); });
}

// Concurrent increments of operands that need the compare-and-swap path
// (bytes 2-5, sharing their 8-byte word with an aligned 16-bit counter at 6)
// and the lock path (bytes 13-16). `add32` is rc::atomic_fetch_add32 or the
// fallback called directly.
template <class Add32> void concurrent(Add32 add32) {
	constexpr int kThreads = 4, kIters = 100000;
	alignas(16) uint8_t buf[32] = {};
	std::vector<std::thread> threads;
	for (int t = 0; t < kThreads; ++t)
		threads.emplace_back([&] {
			for (int i = 0; i < kIters; ++i) {
				add32(buf, 2);
				rc::atomic_fetch_add16(buf, 6, 1);
				add32(buf, 13);
			}
		});
	for (auto& t : threads) t.join();
	CHECK_EQ(get<uint32_t>(buf + 2), uint32_t{kThreads * kIters});
	CHECK_EQ(get<uint16_t>(buf + 6), uint16_t(kThreads * kIters));
	CHECK_EQ(get<uint32_t>(buf + 13), uint32_t{kThreads * kIters});
}

// Which operands rc::atomic_* send to the fallback. x86 does unaligned
// atomics natively, so check_op passes either way; the predicate is checked
// directly, and the macros' routing through the lock, which blocks a
// straddling operand while the test holds it.
void atomic_routing() {
	alignas(16) uint8_t buf[16];
	for (uint32_t off = 0; off < 8; ++off) {
		CHECK_EQ(rc::atomic_misaligned<uint16_t>(buf + off), rc::host_aligned_atomics_only && off % 2);
		CHECK_EQ(rc::atomic_misaligned<uint32_t>(buf + off), rc::host_aligned_atomics_only && off % 4);
	}
	if constexpr (!rc::host_aligned_atomics_only) return;

	// Each operation on its own operand at byte 7 of a 16-byte slot.
	using Op = void (*)(uint8_t*, uint32_t);
	const Op ops[] = {
		[](uint8_t* m, uint32_t a) { rc::atomic_xchg16(m, a, 1); },
		[](uint8_t* m, uint32_t a) { rc::atomic_cmpxchg16(m, a, 0, 1); },
		[](uint8_t* m, uint32_t a) { rc::atomic_fetch_add16(m, a, 1); },
		[](uint8_t* m, uint32_t a) { rc::atomic_fetch_sub16(m, a, 1); },
		[](uint8_t* m, uint32_t a) { rc::atomic_fetch_and16(m, a, 1); },
		[](uint8_t* m, uint32_t a) { rc::atomic_fetch_or16(m, a, 1); },
		[](uint8_t* m, uint32_t a) { rc::atomic_fetch_xor16(m, a, 1); },
		[](uint8_t* m, uint32_t a) { rc::atomic_xchg32(m, a, 1); },
		[](uint8_t* m, uint32_t a) { rc::atomic_cmpxchg32(m, a, 0, 1); },
		[](uint8_t* m, uint32_t a) { rc::atomic_fetch_add32(m, a, 1); },
		[](uint8_t* m, uint32_t a) { rc::atomic_fetch_sub32(m, a, 1); },
		[](uint8_t* m, uint32_t a) { rc::atomic_fetch_and32(m, a, 1); },
		[](uint8_t* m, uint32_t a) { rc::atomic_fetch_or32(m, a, 1); },
		[](uint8_t* m, uint32_t a) { rc::atomic_fetch_xor32(m, a, 1); },
	};
	constexpr size_t kOps = std::size(ops);
	alignas(16) uint8_t mem[kOps * 16] = {};
	std::atomic<size_t> started{0}, finished{0};
	rc::unaligned_atomic_lock();
	std::vector<std::thread> threads;
	for (size_t i = 0; i < kOps; ++i)
		threads.emplace_back([&, i] {
			++started;
			ops[i](mem, static_cast<uint32_t>(i * 16 + 7));
			++finished;
		});
	while (started < kOps) std::this_thread::yield();
	std::this_thread::sleep_for(std::chrono::milliseconds(100));
	CHECK_EQ(finished.load(), 0);
	rc::unaligned_atomic_unlock();
	for (auto& t : threads) t.join();
	CHECK_EQ(finished.load(), kOps);
}

void atomics() {
	atomic_routing();
	atomics_of<uint16_t>(rc::atomic_xchg16, rc::atomic_cmpxchg16, rc::atomic_fetch_add16, rc::atomic_fetch_sub16,
	                     rc::atomic_fetch_and16, rc::atomic_fetch_or16, rc::atomic_fetch_xor16);
	atomics_of<uint32_t>(rc::atomic_xchg32, rc::atomic_cmpxchg32, rc::atomic_fetch_add32, rc::atomic_fetch_sub32,
	                     rc::atomic_fetch_and32, rc::atomic_fetch_or32, rc::atomic_fetch_xor32);
	concurrent([](uint8_t* m, uint32_t a) { rc::atomic_fetch_add32(m, a, 1); });
	concurrent([](uint8_t* m, uint32_t a) {
		rc::atomic_update_unaligned<uint32_t>(m + a, [](uint32_t o) { return o + 1; });
	});
}

} // namespace

int main() {
	nans();
	atomics();
	if (g_fail) {
		std::printf("%d failures\n", g_fail);
		return 1;
	}
	std::printf("guest: all passed\n");
	return 0;
}
