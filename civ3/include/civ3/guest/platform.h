// Host interfaces for native game pointers.
#pragma once

#include "civ3/guest/view.h"

#include <cstdint>
#include <type_traits>
#include <utility>

namespace civ3 {

inline const char* host_text(gaddr<const void> pointer) {
	return reinterpret_cast<const char*>(detail::Backing::pointer(pointer));
}

inline char* host_buffer(gaddr<void> pointer) {
	return reinterpret_cast<char*>(detail::Backing::pointer(pointer));
}

template <class T> gaddr<T> pointer_from_host(const void* pointer) {
	return detail::Backing::pointer_to<gaddr<T>>(pointer);
}

template <class V> V* native_view(V& object) { return &object; }

// The object returned as the user pointer of a host callback.
template <class V> V* view_from_host(const void* user) { return static_cast<V*>(const_cast<void*>(user)); }

} // namespace civ3
