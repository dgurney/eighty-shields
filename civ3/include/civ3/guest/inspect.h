// Named source objects and live allocations visible to the value-hash walk.
#pragma once

#include "civ3/guest/override.h"
#include "platform/heap.h"

#include <algorithm>
#include <map>
#include <optional>
#include <string_view>

namespace civ3::inspect {

using Address = const uint8_t*;
inline GlobalMemory memory() { return GlobalMemory{}; }
template<class V> V object(Address address) {
	return detail::Backing::at_storage<V>(const_cast<uint8_t*>(address));
}
template<class T> Address address(const T& value) { return detail::Backing::pointer(value); }

struct ImageRange {
	uint32_t symbol;
	size_t bytes;
	uintptr_t prefix_end;
};
class SourceImage {
public:
	SourceImage() {
		for (auto* r = detail::literals; r; r = r->next) add(r->bytes, r->size, r->addr);
		for (auto* r = detail::globals; r; r = r->next)
			add(*r->location, r->size, r->identity);
		uintptr_t end = 0;
		for (auto& [begin, range] : ranges_) {
			end = std::max(end, reinterpret_cast<uintptr_t>(begin) + range.bytes);
			range.prefix_end = end;
		}
	}
	struct Location { uint32_t symbol; size_t available; };
	std::optional<Location> locate(Address address) const {
		auto next = ranges_.upper_bound(address);
		while (next != ranges_.begin()) {
			const auto& [begin, range] = *--next;
			if (reinterpret_cast<uintptr_t>(address) >= range.prefix_end) break;
			const auto distance = reinterpret_cast<uintptr_t>(address) - reinterpret_cast<uintptr_t>(begin);
			if (distance < range.bytes) return Location{range.symbol + static_cast<uint32_t>(distance), range.bytes - distance};
		}
		return {};
	}

private:
	void add(const void* data, size_t bytes, uint32_t symbol) {
		if (!data || !bytes) return;
		auto& entry = ranges_[static_cast<Address>(data)];
		if (entry.bytes < bytes) entry = {symbol, bytes, 0};
	}
	std::map<Address, ImageRange> ranges_;
};
inline const SourceImage& source_image() {
	static const SourceImage image;
	return image;
}
inline size_t available(Address address) {
	if (const size_t extent = platform::heap::available(address)) return extent;
	if (const auto image = source_image().locate(address)) return image->available;
	return 0;
}
inline bool readable(Address address, size_t size) { return address && available(address) >= size; }
inline std::string_view string(Address address) {
	const auto size = available(address);
	const auto end = static_cast<Address>(std::memchr(address, 0, size));
	return {reinterpret_cast<const char*>(address), end ? static_cast<size_t>(end - address) : size};
}
} // namespace civ3::inspect
