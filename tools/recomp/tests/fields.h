#pragma once

#include "memory.h"

namespace difftest {

struct FieldRule {
	uint32_t flags = 0, mask = 0;
	unsigned size = 0;
	int64_t lo = 0, hi = 0, limit_lo = 0, limit_hi = 0, scenario_lo = 0, scenario_hi = 0;
	enum {
		Supported = 1, Pointer = 2, Signed = 4, Known = 8, Addresses = 16, Zero = 32,
		AllNull = 64, Even = 128, Limited = 256, Masked = 512, Scenario = 1024
	};
};

class FieldRules {
	std::vector<FieldRule> rules;
	std::vector<std::pair<uint64_t, uint64_t>> regions;
	uint64_t min_pointer = UINT64_MAX, max_pointer = 0;
	bool pointer(uint32_t value) const {
		if (value < min_pointer || value >= max_pointer) return false;
		for (const auto& [lo, hi] : regions)
			if (lo <= value && value < hi) return true;
		return false;
	}
public:
	void region(uint64_t lo, uint64_t hi) {
		regions.emplace_back(lo, hi);
		min_pointer = std::min(min_pointer, lo);
		max_pointer = std::max(max_pointer, hi);
	}
	size_t add(const FieldRule& rule) { rules.push_back(rule); return rules.size() - 1; }
	size_t size() const { return rules.size(); }
	bool passes(const Memory& memory, int64_t at, size_t slot) const {
		const auto& r = rules[slot];
		const auto flags = r.flags;
		if (!(flags & FieldRule::Supported)) return false;
		const uint64_t word = memory.word(at, r.size);
		if (!word) return true;
		const uint32_t raw = static_cast<uint32_t>(word);
		int64_t value = raw;
		if ((flags & FieldRule::Signed) && (raw & (int64_t{1} << (8 * r.size - 1))))
			value -= int64_t{1} << (8 * r.size);
		if (flags & FieldRule::Pointer)
			return raw ? !(flags & FieldRule::AllNull) && pointer(raw) : flags & FieldRule::Zero;
		if (r.size == 4 && raw && pointer(raw))
			return (flags & FieldRule::Addresses) || ((flags & FieldRule::Known) && r.lo <= value && value <= r.hi);
		if (!(flags & FieldRule::Known) || ((flags & FieldRule::Even) && value % 2)) return false;
		return (r.lo <= value && value <= r.hi) ||
		       ((flags & FieldRule::Masked) && !(raw & ~r.mask)) ||
		       ((flags & FieldRule::Limited) && r.limit_lo <= value && value <= r.limit_hi) ||
		       ((flags & FieldRule::Scenario) && r.scenario_lo <= value && value <= r.scenario_hi);
	}
};

class FieldTable {
	using Entry = std::pair<int64_t, size_t>;
	std::vector<Entry> entries;
public:
	void add(int64_t offset, size_t slot) { entries.emplace_back(offset, slot); }
	size_t size() const { return entries.size(); }
	size_t first(int64_t offset) const {
		return std::lower_bound(entries.begin(), entries.end(), offset,
		                        [](const Entry& e, int64_t o) { return e.first < o; }) - entries.begin();
	}
	int64_t offset(size_t i) const { return entries[i].first; }
	size_t slot(size_t i) const { return entries[i].second; }
};

class FieldState {
	std::vector<uint8_t> seen;
public:
	void mark(size_t slot) { seen[slot] = 1; }
	size_t next(const FieldTable& table, const FieldRules& rules, const Memory& memory,
	            int64_t at, int64_t stop, size_t from, bool check_seen) {
		if (seen.size() < rules.size()) seen.resize(rules.size());
		for (size_t i = from; i < table.size(); ++i) {
			const int64_t address = at + table.offset(i);
			if (address >= stop) break;
			const size_t slot = table.slot(i);
			if ((check_seen && seen[slot]) || !memory.byte_written(address)) continue;
			if (!rules.passes(memory, address, slot)) return i;
		}
		return table.size();
	}
};

}
