// Fixed-width RECT parameters. Game records also store rectangles as four
// consecutive 32-bit coordinates, which need not have C++ Rect alignment.
#pragma once
#include "platform/rect.h"

#include <cstring>

namespace platform::rect {

class Storage {
public:
	explicit Storage(void* bytes) : bytes_(bytes) {}
	Rect get() const {
		Rect r;
		std::memcpy(&r, bytes_, sizeof r);
		return r;
	}
	void set(const Rect& r) const { std::memcpy(bytes_, &r, sizeof r); }
private:
	void* bytes_;
};

bool clear(Storage out);
bool equal(Storage a, Storage b);
bool intersect(Storage out, Storage a, Storage b);
bool unite(Storage out, Storage a, Storage b);
bool offset(Storage out, uint32_t dx, uint32_t dy);
bool inflate(Storage out, uint32_t dx, uint32_t dy);
bool contains(Storage area, int32_t x, int32_t y);
bool empty(Storage area);
} // namespace platform::rect
