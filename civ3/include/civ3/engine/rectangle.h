#pragma once

#include "civ3/guest/view.h"
#include "platform/rect.h"

#include <cstring>

namespace civ3 {

// A Win32 RECT in a game record or an array of its four coordinates, which
// need not have platform::Rect's alignment.
template <class V> platform::Rect get_rect(const V& v) {
	platform::Rect r;
	std::memcpy(&r, detail::Backing::pointer(v), sizeof r);
	return r;
}

// `r` written over the rectangle of `v`, and returned.
template <class V> platform::Rect set_rect(const V& v, const platform::Rect& r) {
	std::memcpy(detail::Backing::pointer(v), &r, sizeof r);
	return r;
}

} // namespace civ3
