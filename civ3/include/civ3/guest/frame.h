// Typed views of native locals whose addresses are passed to other functions.
#pragma once

#include "civ3/guest/global.h"

#include <cstdint>
#include <type_traits>

namespace civ3 {

// A scalar local of the frame: its value, as a Field, and its address to
// pass on, as the original passes &local.
template <class T> struct Local : Field<T> {
	using Field<T>::Field;
	using Field<T>::operator=;
};

namespace detail {

template <class T> concept has_layout = requires { typename T::Layout; };

template <class T> auto place_storage(void* storage) {
	if constexpr (has_layout<T>) return Backing::at_storage<T>(storage);
	else if constexpr (std::is_arithmetic_v<T> || std::is_enum_v<T>) return Backing::at_storage<Local<T>>(storage);
	else return Backing::at_storage<proxy_t<T>>(storage);
}

} // namespace detail

template <class T> auto local_view(storage_t<T>& storage) {
	return detail::place_storage<T>(&storage);
}

} // namespace civ3
