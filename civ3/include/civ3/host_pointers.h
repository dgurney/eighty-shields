// Host interfaces for native game pointers.
#pragma once

#include "civ3/classes.h"

#include <cstdint>
#include <type_traits>
#include <utility>

namespace civ3 {

inline const char* host_text(const void* pointer) {
	return static_cast<const char*>(pointer);
}

inline char* host_buffer(void* pointer) {
	return static_cast<char*>(pointer);
}

template <class T> T* pointer_from_host(const void* pointer) {
	return static_cast<T*>(const_cast<void*>(pointer));
}


} // namespace civ3
