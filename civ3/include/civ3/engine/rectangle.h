#pragma once

#include "civ3/guest/bytes.h"
#include "platform/rect.h"

#include <cstring>

namespace civ3 {

// A Win32 RECT in a game record or an array of its four coordinates, which
// need not have platform::Rect's alignment.
template <class V> platform::Rect get_rect(const V& v) {
	platform::Rect r;
	if constexpr (detail::is_gaddr_v<V>) std::memcpy(&r, Bytes(v).contiguous_data(), sizeof r);
	else std::memcpy(&r, bytes_of(v).contiguous_data(), sizeof r);
	return r;
}

// `r` written over the rectangle of `v`, and returned.
template <class V> platform::Rect set_rect(const V& v, const platform::Rect& r) {
	if constexpr (detail::is_gaddr_v<V>) std::memcpy(Bytes(v).contiguous_data(), &r, sizeof r);
	else std::memcpy(bytes_of(v).contiguous_data(), &r, sizeof r);
	return r;
}

} // namespace civ3
