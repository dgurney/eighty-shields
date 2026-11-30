// Typed views of native locals whose addresses are passed to other functions.
#pragma once

#include "civ3/guest/global.h"

#include <cstdint>
#include <type_traits>

namespace civ3 {

// Scalar stack local whose address can be passed to game functions.
template <class T> struct Local : Field<T> {
	using Field<T>::Field;
	using Field<T>::operator=;
};

namespace detail {

template <class T> concept has_layout = requires { typename T::Layout; };

template <class T> decltype(auto) place_storage(void* storage) {
	// A game structure's local: its address, the pointer the code passes.
	if constexpr (std::is_class_v<T> && std::is_reference_v<proxy_t<T>> && !is_fixed_string<T> && !is_gaddr_v<T> &&
	              !std::is_same_v<T, Vtable>)
		return static_cast<T*>(storage);
	else if constexpr (has_layout<T>) return Backing::at_storage<T>(storage);
	else if constexpr (std::is_arithmetic_v<T> || std::is_enum_v<T>) return Backing::at_storage<Local<T>>(storage);
	else return Backing::at_storage<proxy_t<T>>(storage);
}

} // namespace detail

template <class T> decltype(auto) local_view(storage_t<T>& storage) {
	return detail::place_storage<T>(&storage);
}

// What a pointer points to, and the elements from it on.
template <class T> decltype(auto) deref(gaddr<T> p) {
	return detail::place_storage<std::remove_const_t<T>>(detail::Backing::pointer(p));
}

template <class T> auto elements(gaddr<T> p) {
	using E = std::remove_const_t<T>;
	using P = std::conditional_t<detail::has_layout<E>, E, proxy_t<E>>;
	return detail::Backing::at_storage<Array<P, 0>>(detail::Backing::pointer(p));
}

} // namespace civ3
