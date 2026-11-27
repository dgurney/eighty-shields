#pragma once

#include "civ3/guest/bytes.h"
#include "platform/rect_storage.h"

namespace civ3 {

// A Win32 RECT in a game record or an array of its four coordinates.
template <class V> platform::rect::Storage rect_storage(const rc::Cpu& c, const V& v) {
	if constexpr (detail::is_gaddr_v<V>) return platform::rect::Storage(Bytes(c, v).contiguous_data());
	else return platform::rect::Storage(bytes_of(v).contiguous_data());
}

} // namespace civ3
