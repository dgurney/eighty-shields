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
	bool operator==(const Rect&) const = default;
	bool contains(int32_t x, int32_t y) const { return x >= left && x < right && y >= top && y < bottom; }
	Rect united(const Rect& b) const {
		if (empty()) return b.empty() ? Rect{} : b;
		if (b.empty()) return *this;
		return {std::min(left, b.left), std::min(top, b.top), std::max(right, b.right), std::max(bottom, b.bottom)};
	}
	Rect offset(uint32_t dx, uint32_t dy) const {
		return {int32_t(left + dx), int32_t(top + dy), int32_t(right + dx), int32_t(bottom + dy)};
	}
	Rect inflated(uint32_t dx, uint32_t dy) const {
		return {int32_t(left - dx), int32_t(top - dy), int32_t(right + dx), int32_t(bottom + dy)};
	}
	Rect intersect(const Rect& other) const {
		Rect result{std::max(left, other.left), std::max(top, other.top),
		            std::min(right, other.right), std::min(bottom, other.bottom)};
		return result.empty() ? Rect{} : result;
	}
};
} // namespace platform
