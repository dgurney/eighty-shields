#pragma once

#include <algorithm>
#include <bit>
#include <cstdint>
#include <cstring>
#include <locale>
#include <random>
#include <sstream>
#include <string>
#include <vector>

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
	std::string text_bytes(size_t n, const std::string& chars, const std::vector<std::string>& endings,
	                       const std::vector<double>& cumulative) {
		if (real() < 0.2) return bytes(n * 8);
		if (!n) return {};
		std::string out;
		out.reserve(n + 32);
		while (out.size() < n) {
			const size_t length = 1 + below(23);
			size_t accepted = 0;
			while (accepted < length) {
				const uint32_t ch = engine() >> 28;
				if (ch < chars.size()) {
					out.push_back(chars[ch]);
					++accepted;
				}
			}
			const double choice = real() * cumulative.back();
			const size_t k = std::upper_bound(cumulative.begin(), cumulative.end() - 1, choice) - cumulative.begin();
			out += endings[k];
		}
		out.resize(n);
		return out;
	}
};

inline bool intervals_fit(const int64_t* starts, const int64_t* ends, size_t n, int64_t at,
                          int64_t stride, size_t count, int64_t length) {
	for (size_t i = 0; i < count; ++i) {
		const int64_t lo = at + stride * static_cast<int64_t>(i);
		const auto p = std::lower_bound(starts, starts + n, lo + length + 4);
		if (p != starts && ends[p - starts - 1] + 4 > lo) return false;
	}
	return true;
}

inline int64_t probe_intervals(Random& rng, const int64_t* starts, const int64_t* ends, size_t n,
                               int64_t low, uint64_t width, int64_t align, int64_t stride, size_t count,
                               int64_t length, size_t tries) {
	for (size_t i = 0; i < tries; ++i) {
		const int64_t at = ((low + static_cast<int64_t>(rng.below(width))) & ~int64_t{3}) | align;
		if (intervals_fit(starts, ends, n, at, stride, count, length)) return at;
	}
	return -1;
}

inline int64_t scan_intervals(const int64_t* starts, const int64_t* ends, size_t n, int64_t low,
                              int64_t stop, int64_t step, int64_t stride, size_t count, int64_t length) {
	for (int64_t at = low; at < stop; at += step)
		if (intervals_fit(starts, ends, n, at, stride, count, length)) return at;
	return -1;
}

}
