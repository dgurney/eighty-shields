#pragma once

#include "memory.h"
#include <deque>
#include <string>

namespace difftest {

// Scalars stay inline; larger immutable byte buffers are owned by the
// extension. Consumers walk these records without materializing tuples.
class WriteStore {
	struct Write {
		int64_t at;
		size_t size, owner;
		union { uint64_t value; const char* bytes; } data;
		const char* bytes() const { return size <= 8 ? reinterpret_cast<const char*>(&data.value) : data.bytes; }
	};
	std::vector<Write> writes;
	std::deque<std::string> copied;
	std::unordered_map<int64_t, std::vector<size_t>> pages;
	size_t indexed = 0;
	const char* find(int64_t at, size_t n) {
		if (!n) {
			for (auto i = writes.rbegin(); i != writes.rend(); ++i)
				if (i->at <= at && at <= i->at + static_cast<int64_t>(i->size)) return i->bytes() + at - i->at;
			return nullptr;
		}
		while (indexed < writes.size()) {
			const auto& w = writes[indexed];
			if (w.size)
				for (int64_t p = w.at >> 12; p <= ((w.at + static_cast<int64_t>(w.size) - 1) >> 12); ++p)
					pages[p].push_back(indexed);
			++indexed;
		}
		const auto p = pages.find(at >> 12);
		if (p != pages.end())
			for (auto i = p->second.rbegin(); i != p->second.rend(); ++i) {
				const auto& w = writes[*i];
				if (w.at <= at && at + static_cast<int64_t>(n) <= w.at + static_cast<int64_t>(w.size))
					return w.bytes() + at - w.at;
			}
		return nullptr;
	}
public:
	void add(int64_t at, const char* data, size_t n, size_t owner) {
		Write w{at, n, owner, {0}};
		if (n <= 8) std::memcpy(&w.data.value, data, n);
		else w.data.bytes = data;
		writes.push_back(w);
	}
	void sparse(int64_t at, const char* data, const char* mask, size_t n) {
		size_t k = 0;
		while (k < n) {
			const auto first = static_cast<const char*>(std::memchr(mask + k, 1, n - k));
			if (!first) break;
			const size_t lo = first - mask;
			const auto end = static_cast<const char*>(std::memchr(first, 0, n - lo));
			const size_t hi = end ? static_cast<size_t>(end - mask) : n;
			const char* bytes = data + lo;
			if (hi - lo > 8) {
				copied.emplace_back(bytes, hi - lo);
				bytes = copied.back().data();
			}
			add(static_cast<uint32_t>(at + lo), bytes, hi - lo, SIZE_MAX);
			k = hi;
		}
	}
	void word32(int64_t at, uint32_t value) {
		Write w{at, 4, 0, {0}};
		for (unsigned k = 0; k < 4; ++k) reinterpret_cast<unsigned char*>(&w.data.value)[k] = value >> (8 * k);
		writes.push_back(w);
	}
	size_t size() const { return writes.size(); }
	int64_t address(size_t i) const { return writes[i].at; }
	size_t length(size_t i) const { return writes[i].size; }
	size_t owner(size_t i) const { return writes[i].owner; }
	bool external(size_t i) const { return writes[i].size > 8 && writes[i].owner != SIZE_MAX; }
	const char* data(size_t i) const { return writes[i].bytes(); }
	const char* read(int64_t at, size_t n) { return find(at, n); }
	uint64_t read32(int64_t at) {
		const auto p = reinterpret_cast<const unsigned char*>(find(at, 4));
		return p ? (uint64_t{1} << 32) | uint32_t{p[0]} | (uint32_t{p[1]} << 8) |
		           (uint32_t{p[2]} << 16) | (uint32_t{p[3]} << 24) : 0;
	}
	bool starts(int64_t at) const {
		return std::any_of(writes.begin(), writes.end(), [at](const Write& w) { return w.at == at; });
	}
	bool overlaps_rows(int64_t first, int64_t stride, int64_t count, int64_t width) const {
		for (const auto& w : writes) {
			const int64_t d = w.at - first - width;
			const int64_t p = std::max(int64_t{0}, d / stride - (d % stride < 0) + 1);
			if (p < count && first + p * stride < w.at + static_cast<int64_t>(w.size)) return true;
		}
		return false;
	}
	void copy_to(Memory& memory, size_t start) const {
		for (size_t i = start; i < writes.size(); ++i) {
			const auto& w = writes[i];
			memory.write(w.at, w.bytes(), w.size);
		}
	}
};

}
