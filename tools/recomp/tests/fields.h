#pragma once

#include "memory.h"
#include <memory_resource>
#include <unordered_set>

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
	struct Entry { int64_t first; size_t second; int64_t length; };
	std::vector<Entry> entries;
public:
	size_t base_id = 0;
	int64_t object_size = 0;
	void add(int64_t offset, size_t slot, int64_t length) { entries.push_back({offset, slot, length}); }
	size_t size() const { return entries.size(); }
	size_t first(int64_t offset) const {
		return std::lower_bound(entries.begin(), entries.end(), offset,
		                        [](const Entry& e, int64_t o) { return e.first < o; }) - entries.begin();
	}
	int64_t offset(size_t i) const { return entries[i].first; }
	size_t slot(size_t i) const { return entries[i].second; }
	int64_t length(size_t i) const { return entries[i].length; }
};

class FieldState {
	using Span = std::pair<int64_t, int64_t>;
	struct Object {
		size_t base;
		int64_t at;
		bool operator==(const Object&) const = default;
	};
	struct ObjectHash {
		size_t operator()(const Object& o) const {
			const size_t h = std::hash<int64_t>{}(o.at);
			return h ^ (o.base + 0x9e3779b97f4a7c15ULL + (h << 6) + (h >> 2));
		}
	};
	struct Part { int64_t lo, hi, owner; bool has_owner; };
	std::vector<uint8_t> seen;
	std::pmr::monotonic_buffer_resource arena;
	std::pmr::unordered_set<Object, ObjectHash> checked{&arena};
	std::unordered_map<Object, std::vector<Span>, ObjectHash> typed;
	std::vector<Part> parts;
	std::vector<Span> scratch;
	const std::vector<Span>* own = &scratch;
	std::unordered_set<int64_t> partial, anchored;
	std::vector<std::pair<int64_t, size_t>> kinds;
	int64_t stop = 0;
public:
	void part(int64_t lo, int64_t hi, int64_t owner, bool has_owner) { parts.push_back({lo, hi, owner, has_owner}); }
	void seal_parts() {
		std::sort(parts.begin(), parts.end(), [](const Part& a, const Part& b) { return a.lo < b.lo; });
	}
	void typed_begin(size_t base, int64_t at) { typed.try_emplace(Object{base, at}); }
	void typed_part(size_t base, int64_t at, int64_t lo, int64_t hi) { typed[Object{base, at}].emplace_back(lo, hi); }
	void partial_at(int64_t at, bool has_anchor) {
		partial.insert(at);
		if (has_anchor) anchored.insert(at);
	}
	bool prepare(const FieldTable& table, int64_t at, int64_t from, const Memory& memory, const Placements& placed) {
		if (!checked.insert(Object{table.base_id, at}).second) return false;
		const auto p = typed.find(Object{table.base_id, at});
		if (p != typed.end()) own = &p->second;
		else {
			scratch.clear();
			for (auto i = std::lower_bound(parts.begin(), parts.end(), at,
			                               [](const Part& p, int64_t a) { return p.lo < a; });
			     i != parts.end() && i->lo < at + table.object_size; ++i)
				if (i->hi <= at + table.object_size && (!i->has_owner || i->owner == at))
					scratch.emplace_back(i->lo, i->hi);
			own = &scratch;
		}
		stop = at + (own->empty() ? std::min(table.object_size, placed.end(from) - at) : table.object_size);
		return memory.written(from, stop - from);
	}
	int64_t object_stop() const { return stop; }
	void kind(size_t base, int64_t at) {
		const auto p = typed.find(Object{base, at});
		if (p != typed.end()) {
			if (std::none_of(p->second.begin(), p->second.end(),
			                 [at](const Span& s) { return s.first <= at && at < s.second; })) return;
		} else if (partial.contains(at) && !anchored.contains(at)) return;
		kinds.emplace_back(at, base);
	}
	void seal_kinds() {
		std::sort(kinds.begin(), kinds.end());
		kinds.erase(std::unique(kinds.begin(), kinds.end()), kinds.end());
	}
	bool has_kind(int64_t at, size_t base) const { return std::binary_search(kinds.begin(), kinds.end(), std::pair{at, base}); }
	std::vector<size_t> kinds_at(int64_t at) const {
		std::vector<size_t> out;
		for (auto i = std::lower_bound(kinds.begin(), kinds.end(), at,
		                               [](const auto& k, int64_t a) { return k.first < a; });
		     i != kinds.end() && i->first == at; ++i) out.push_back(i->second);
		return out;
	}
	void mark(size_t slot) { seen[slot] = 1; }
	size_t next(const FieldTable& table, const FieldRules& rules, const Memory& memory,
	            int64_t at, int64_t stop, size_t from, bool check_seen) {
		if (seen.size() < rules.size()) seen.resize(rules.size());
		for (size_t i = from; i < table.size(); ++i) {
			const int64_t address = at + table.offset(i);
			if (address >= stop) break;
			const size_t slot = table.slot(i);
			if ((check_seen && seen[slot]) || !memory.byte_written(address)) continue;
			if (!rules.passes(memory, address, slot)) {
				if (!own->empty() && std::none_of(own->begin(), own->end(), [&](const Span& s) {
					return s.first <= address && address + table.length(i) <= s.second;
				})) continue;
				return i;
			}
		}
		return table.size();
	}
};

}
