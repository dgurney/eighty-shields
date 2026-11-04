#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <limits>
#include <functional>
#include <unordered_map>
#include <utility>
#include <vector>

namespace difftest {

class Placements {
	using Point = std::pair<int64_t, int64_t>;
	std::vector<Point> events, points;
public:
	void add(int64_t lo, int64_t hi) { events.emplace_back(lo, hi); events.emplace_back(hi, 0); }
	void seal() {
		std::sort(events.begin(), events.end());
		std::vector<int64_t> active;
		for (size_t i = 0; i < events.size();) {
			const int64_t at = events[i].first;
			do {
				if (events[i].second > at) {
					active.push_back(events[i].second);
					std::push_heap(active.begin(), active.end(), std::greater<>{});
				}
				++i;
			} while (i < events.size() && events[i].first == at);
			while (!active.empty() && active.front() <= at) {
				std::pop_heap(active.begin(), active.end(), std::greater<>{});
				active.pop_back();
			}
			points.emplace_back(at, active.empty() ? 4294967296LL : active.front());
		}
		events.clear();
		events.shrink_to_fit();
	}
	int64_t end(int64_t at) const {
		const auto p = std::upper_bound(points.begin(), points.end(), at,
		                                [](int64_t a, const Point& p) { return a < p.first; });
		return p == points.begin() ? 4294967296LL : (p - 1)->second;
	}
};

// Only known bytes may be read. Unset data needs neither initialization
// nor a Python object for each page, mask, address and temporary scalar.
class Memory {
	struct Page {
		std::array<unsigned char, 4096> data;
		std::array<uint64_t, 64> mask;
		Page() : mask{} {}
		static uint64_t bits(size_t off, size_t n) {
			return (~uint64_t{0} >> (64 - n)) << (off & 63);
		}
		void mark(size_t off, size_t n) {
			while (n) {
				const size_t k = std::min(n, 64 - (off & 63));
				mask[off >> 6] |= bits(off, k);
				off += k;
				n -= k;
			}
		}
		bool known(size_t off, size_t n) const {
			while (n) {
				const size_t k = std::min(n, 64 - (off & 63));
				const uint64_t b = bits(off, k);
				if ((mask[off >> 6] & b) != b) return false;
				off += k;
				n -= k;
			}
			return true;
		}
	};
	using Span = std::pair<int64_t, int64_t>;
	std::unordered_map<int64_t, Page> pages;
	std::vector<Span> spans;
	mutable int64_t cached_key = std::numeric_limits<int64_t>::min();
	mutable const Page* cached = nullptr;
	const Page* page(int64_t key) const {
		if (key != cached_key) {
			const auto p = pages.find(key);
			cached = p == pages.end() ? nullptr : &p->second;
			cached_key = key;
		}
		return cached;
	}
public:
	void write(int64_t at, const char* data, size_t n) {
		if (!n) return;
		spans.emplace_back(at, at + static_cast<int64_t>(n));
		cached_key = std::numeric_limits<int64_t>::min();
		while (n) {
			const size_t off = at & 4095, k = std::min(n, 4096 - off);
			auto& p = pages.try_emplace(at >> 12).first->second;
			std::memcpy(p.data.data() + off, data, k);
			p.mark(off, k);
			at += k;
			data += k;
			n -= k;
		}
	}
	void seal() {
		std::sort(spans.begin(), spans.end());
		size_t n = 0;
		for (const auto& span : spans) {
			if (n && span.first <= spans[n - 1].second)
				spans[n - 1].second = std::max(spans[n - 1].second, span.second);
			else spans[n++] = span;
		}
		spans.resize(n);
	}
	bool has_page(int64_t at) const { return page(at >> 12) != nullptr; }
	bool byte_written(int64_t at) const {
		const Page* p = page(at >> 12);
		return p && p->known(at & 4095, 1);
	}
	bool read(int64_t at, char* out, size_t n) const {
		while (n) {
			const size_t off = at & 4095, k = std::min(n, 4096 - off);
			const Page* p = page(at >> 12);
			if (!p || !p->known(off, k)) return false;
			std::memcpy(out, p->data.data() + off, k);
			at += k;
			out += k;
			n -= k;
		}
		return true;
	}
	uint64_t word(int64_t at, unsigned n) const {
		const size_t off = at & 4095;
		const Page* p = page(at >> 12);
		if (!p) return 0;
		uint32_t value = 0;
		if (off + n <= 4096) {
			if (!p->known(off, n)) return 0;
			for (unsigned i = 0; i < n; ++i) value |= uint32_t{p->data[off + i]} << (8 * i);
		} else {
			std::array<unsigned char, 4> bytes;
			if (!read(at, reinterpret_cast<char*>(bytes.data()), n)) return 0;
			for (unsigned i = 0; i < n; ++i) value |= uint32_t{bytes[i]} << (8 * i);
		}
		return (uint64_t{1} << 32) | value;
	}
	size_t stop_run(int64_t at) const {
		return std::lower_bound(spans.begin(), spans.end(), at,
		                        [](const Span& s, int64_t a) { return s.first < a; }) - spans.begin();
	}
	size_t first_run(int64_t at) const {
		const size_t n = std::upper_bound(spans.begin(), spans.end(), at,
		                                  [](int64_t a, const Span& s) { return a < s.first; }) - spans.begin();
		return n ? n - 1 : 0;
	}
	int64_t run_lo(size_t i) const { return spans[i].first; }
	int64_t run_hi(size_t i) const { return spans[i].second; }
	bool written(int64_t at, int64_t n) const {
		if (n <= 0) return false;
		const size_t k = stop_run(at + n);
		return k && spans[k - 1].second > at;
	}
};

}
