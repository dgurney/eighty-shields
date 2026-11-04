#pragma once

#include <cstdint>
#include <unordered_map>
#include <vector>

namespace difftest {

// A generator reads the latest write that contains the whole request.
// Later partial writes do not change that rule. The Python writes list
// owns the immutable buffers throughout this index's life.
class WriteIndex {
	struct Write { int64_t at; size_t size; const char* data; };
	std::vector<Write> writes;
	std::unordered_map<int64_t, std::vector<size_t>> pages;
	const char* find(int64_t at, size_t n) const {
		if (!n) {
			for (auto i = writes.rbegin(); i != writes.rend(); ++i)
				if (i->at <= at && at <= i->at + static_cast<int64_t>(i->size)) return i->data + at - i->at;
		} else {
			const auto p = pages.find(at >> 12);
			if (p != pages.end())
				for (auto i = p->second.rbegin(); i != p->second.rend(); ++i) {
					const auto& w = writes[*i];
					if (w.at <= at && at + static_cast<int64_t>(n) <= w.at + static_cast<int64_t>(w.size))
						return w.data + at - w.at;
				}
		}
		return nullptr;
	}
public:
	void add(int64_t at, const char* data, size_t n) {
		const size_t index = writes.size();
		writes.push_back({at, n, data});
		if (n)
			for (int64_t page = at >> 12; page <= ((at + static_cast<int64_t>(n) - 1) >> 12); ++page)
				pages[page].push_back(index);
	}
	const char* read(int64_t at, size_t n) const { return find(at, n); }
	uint64_t word32(int64_t at) const {
		const auto p = reinterpret_cast<const unsigned char*>(find(at, 4));
		if (!p) return 0;
		return (uint64_t{1} << 32) | uint32_t{p[0]} | (uint32_t{p[1]} << 8) |
		       (uint32_t{p[2]} << 16) | (uint32_t{p[3]} << 24);
	}
};

}
