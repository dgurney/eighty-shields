#pragma once

#include <algorithm>
#include <bit>
#include <cstdint>
#include <cstring>
#include <locale>
#include <random>
#include <sstream>
#include <string>

namespace difftest {

// Python seeds the engine. The standard engine consumes those same MT19937
// words without allocating Python integers for rejected placement draws.
class Random {
	std::mt19937 engine;
public:
	void load(const std::string& state) {
		std::istringstream in(state);
		in.imbue(std::locale::classic());
		in >> engine;
	}
	std::string state() const {
		std::ostringstream out;
		out.imbue(std::locale::classic());
		out << engine;
		return out.str();
	}
	uint64_t bits(unsigned n) {
		if (!n) return 0;
		const uint64_t lo = engine();
		if (n <= 32) return lo >> (32 - n);
		return lo | (uint64_t{engine() >> (64 - n)} << 32);
	}
	uint64_t below(uint64_t n) {
		const unsigned k = 64 - std::countl_zero(n);
		uint64_t r;
		do { r = bits(k); } while (r >= n);
		return r;
	}
	int64_t range(int64_t lo, int64_t hi) {
		return std::bit_cast<int64_t>(static_cast<uint64_t>(lo) +
		                            below(static_cast<uint64_t>(hi) - static_cast<uint64_t>(lo)));
	}
	double real() {
		const uint32_t a = engine() >> 5, b = engine() >> 6;
		return (a * 67108864.0 + b) * (1.0 / 9007199254740992.0);
	}
	std::string bytes(size_t nbits) {
		std::string out((nbits + 7) / 8, '\0');
		for (size_t at = 0; at < out.size(); at += 4) {
			const unsigned n = static_cast<unsigned>(std::min<size_t>(32, nbits - 8 * at));
			const uint32_t word = static_cast<uint32_t>(bits(n));
			for (unsigned k = 0; k < (n + 7) / 8; ++k) out[at + k] = static_cast<char>(word >> (8 * k));
		}
		return out;
	}
	std::string choices(const std::string& pool, size_t width, size_t count, size_t n) {
		std::string out(width * n, '\0');
		for (size_t i = 0; i < n; ++i) {
			const size_t choice = below(count);
			std::memcpy(out.data() + width * i, pool.data() + width * choice, width);
		}
		return out;
	}
};

}
