#pragma once

#include <cstdint>
#if defined(__x86_64__) && (defined(__GNUC__) || defined(__clang__))
#include <immintrin.h>
#endif

namespace difftest {

#if defined(__x86_64__) && (defined(__GNUC__) || defined(__clang__))
// SplitMix is counter based: each lane is one successive scalar draw.
// Keep the scalar path for hosts without these integer vector operations.
__attribute__((target("avx512f,avx512dq")))
inline uint32_t fill_vector(uint32_t* p, uint32_t n, uint64_t& counter, uint64_t step,
	uint32_t base, uint32_t words, bool small) {
	const __m512i steps = _mm512_setr_epi64(step, 2 * step, 3 * step, 4 * step,
	                                       5 * step, 6 * step, 7 * step, 8 * step);
	const __m512i m1 = _mm512_set1_epi64(0xBF58476D1CE4E5B9ull);
	const __m512i m2 = _mm512_set1_epi64(0x94D049BB133111EBull);
	const __m512i zero = _mm512_setzero_si512(), one = _mm512_set1_epi64(1);
	const __m512i three = _mm512_set1_epi64(3), sign = _mm512_set1_epi64(128);
	const __m512i mask = _mm512_set1_epi64(small ? 15 : UINT32_MAX);
	const __m512i region = _mm512_set1_epi64(base), index = _mm512_set1_epi64(words - 1);
	uint32_t k = 0;
	for (; n - k >= 8; k += 8) {
		__m512i x = _mm512_add_epi64(_mm512_set1_epi64(counter), steps);
		counter += 8 * step;
		x = _mm512_mullo_epi64(_mm512_xor_si512(x, _mm512_srli_epi64(x, 30)), m1);
		x = _mm512_mullo_epi64(_mm512_xor_si512(x, _mm512_srli_epi64(x, 27)), m2);
		x = _mm512_xor_si512(x, _mm512_srli_epi64(x, 31));
		const __m512i type = _mm512_and_si512(x, three);
		const __m512i byte = _mm512_and_si512(_mm512_srli_epi64(x, 8), _mm512_set1_epi64(255));
		const __m512i signed_byte = _mm512_sub_epi64(_mm512_xor_si512(byte, sign), sign);
		const __m512i pointer = _mm512_add_epi64(region,
		    _mm512_slli_epi64(_mm512_and_si512(_mm512_srli_epi64(x, 8), index), 2));
		__m512i out = _mm512_and_si512(_mm512_srli_epi64(x, 32), mask);
		out = _mm512_mask_blend_epi64(_mm512_cmpeq_epi64_mask(type, one), out, signed_byte);
		out = _mm512_mask_blend_epi64(_mm512_cmpeq_epi64_mask(type, zero), out, pointer);
		_mm256_storeu_si256(reinterpret_cast<__m256i*>(p + k), _mm512_cvtepi64_epi32(out));
	}
	return k;
}
#endif

inline uint32_t vector_fill(uint32_t* p, uint32_t n, uint64_t& counter, uint64_t step,
	uint32_t base, uint32_t words, bool small) {
#if defined(__x86_64__) && (defined(__GNUC__) || defined(__clang__))
	static const bool supported = __builtin_cpu_supports("avx512f") && __builtin_cpu_supports("avx512dq");
	if (supported && !(words & (words - 1))) return fill_vector(p, n, counter, step, base, words, small);
#else
	(void)p; (void)n; (void)counter; (void)step; (void)base; (void)words; (void)small;
#endif
	return 0;
}

}
