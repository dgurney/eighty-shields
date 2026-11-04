// Independent scalar oracle for the tester's vector fill. It also checks
// untouched tail bytes and the next counter, which demand pages rely on.
#include "fill.h"
#include <algorithm>
#include <cstdio>
#include <vector>

constexpr uint64_t step = 0x9E3779B97F4A7C15ull;

void scalar(uint32_t* out, uint32_t n, uint64_t& counter, uint32_t base, uint32_t words, bool small) {
	for (uint32_t k = 0; k < n; ++k) {
		counter += step;
		uint64_t x = counter;
		x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ull;
		x = (x ^ (x >> 27)) * 0x94D049BB133111EBull;
		x ^= x >> 31;
		switch (x & 3) {
		case 0: out[k] = base + static_cast<uint32_t>(((x >> 8) % words) * 4); break;
		case 1: out[k] = static_cast<uint32_t>(static_cast<int32_t>(static_cast<int8_t>(x >> 8))); break;
		default: out[k] = static_cast<uint32_t>(small ? (x >> 32) % 16 : x >> 32); break;
		}
	}
}

int main() {
	for (uint32_t words : {1u, 2u, 3u, 16u, 16384u, 4194304u})
	for (uint32_t base : {0u, 0x20000000u, 0xFFFFFFFCu})
	for (uint32_t n : {0u, 1u, 2u, 7u, 8u, 9u, 15u, 16u, 17u, 1023u, 1024u, 2048u})
	for (uint64_t seed : {0ull, 1ull, 0xFFFFFFFFFFFFFFFFull, 0x78ABCDEF0123ull})
	for (bool small : {false, true}) {
		std::vector<uint32_t> expected(n + 8, 0xCCCCCCCC), actual = expected;
		uint64_t a = seed, b = seed;
		scalar(expected.data(), n, a, base, words, small);
		const uint32_t k = difftest::vector_fill(actual.data(), n, b, step, base, words, small);
		scalar(actual.data() + k, n - k, b, base, words, small);
		if (a != b || expected != actual) {
			std::fprintf(stderr, "fill differs: words=%u base=%x n=%u seed=%llx small=%d\n",
			             words, base, n, static_cast<unsigned long long>(seed), small);
			return 1;
		}
	}
}
