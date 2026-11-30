#pragma once

#include "civ3/guest/view.h"
#include "platform/rect.h"

#include <cstring>

namespace civ3 {

// The bytes of a rectangle: `v` itself, or what it points to.
template <class V> void* rect_bytes(const V& v) {
	if constexpr (std::is_pointer_v<V>) return const_cast<std::remove_const_t<std::remove_pointer_t<V>>*>(v);
	else return const_cast<V*>(&v);
}

// A Win32 RECT in a game record or an array of its four coordinates, which
// need not have platform::Rect's alignment.
template <class V> platform::Rect get_rect(const V& v) {
	platform::Rect r;
	std::memcpy(&r, rect_bytes(v), sizeof r);
	return r;
}

// `r` written over the rectangle of `v`, and returned.
template <class V> platform::Rect set_rect(const V& v, const platform::Rect& r) {
	std::memcpy(rect_bytes(v), &r, sizeof r);
	return r;
}

} // namespace civ3
