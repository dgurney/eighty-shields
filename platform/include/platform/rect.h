// Axis-aligned drawing rectangles shared by native engine code and Win32 adapters.
#pragma once
#include <algorithm>
#include <cstdint>

namespace platform {
struct Rect {
	int32_t left = 0, top = 0, right = 0, bottom = 0;
	int32_t width() const { return right - left; }
	int32_t height() const { return bottom - top; }
	bool empty() const { return right <= left || bottom <= top; }
	Rect intersect(const Rect& other) const {
		Rect result{std::max(left, other.left), std::max(top, other.top),
		            std::min(right, other.right), std::min(bottom, other.bottom)};
		return result.empty() ? Rect{} : result;
	}
};
} // namespace platform
