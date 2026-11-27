// The game's mutable globals by name: an accessor returns the native variable's view or proxy.
#pragma once

#include "civ3/guest/literal.h"
#include "civ3/guest/view.h"

#include <cstdint>
#include <type_traits>

namespace civ3 {

namespace detail {

template <class T> struct global_proxy {
	using type = proxy_t<T>;
};
template <class T> requires requires { typename T::Layout; } struct global_proxy<T> {
	using type = T;
};

template <class T> struct global_storage {
	using type = T;
};
template <class T> requires requires { typename T::Layout; } struct global_storage<T> {
	using type = typename T::Layout;
};

} // namespace detail

template <class T> using global_t = typename detail::global_proxy<T>::type;
template <class T> using storage_t = typename detail::global_storage<T>::type;

template <auto Accessor> auto global_ptr() { return Accessor().ptr(); }

} // namespace civ3

#define CIV3_GLOBAL_ACCESS(ns, accessor, name, ...) \
	inline ::civ3::global_t<__VA_ARGS__> accessor() { \
		return ::civ3::detail::Backing::at_storage<::civ3::global_t<__VA_ARGS__>>(\
			::civ3::detail::global_data<::ns::globals::name, ::civ3::storage_t<__VA_ARGS__>>()); \
	}
#define CIV3_GLOBAL_STORAGE(ns, name, ...) \
	::ns::globals::name, &::civ3::detail::global_location<::ns::globals::name>, \
	&::civ3::detail::variable<::ns::globals::name, ::civ3::storage_t<__VA_ARGS__>>, sizeof(::civ3::storage_t<__VA_ARGS__>)

#define CIV3_GLOBAL_IN(ns, accessor, name, ...) \
	CIV3_GLOBAL_ACCESS(ns, accessor, name, __VA_ARGS__) \
	inline const ::civ3::detail::GlobalDefinition CIV3_CAT(binding_, accessor){CIV3_GLOBAL_STORAGE(ns, name, __VA_ARGS__)}

#define CIV3_GLOBAL_INIT_IN(ns, accessor, name, T, ...) \
	CIV3_GLOBAL_ACCESS(ns, accessor, name, T) \
	inline const ::civ3::detail::GlobalDefinition CIV3_CAT(binding_, accessor){CIV3_GLOBAL_STORAGE(ns, name, T), \
		[](void* dst) { \
			const struct { ::civ3::storage_t<T> value; } initial{__VA_ARGS__}; \
			std::memcpy(dst, &initial.value, sizeof(initial.value)); \
		}}

#define CIV3_GLOBAL_MEMBER(name, owner, ...) \
	inline const ::civ3::detail::GlobalDefinition CIV3_CAT(alias_, name){::civ3::globals::name, \
		&::civ3::detail::global_location<::civ3::globals::name>, nullptr, 0, nullptr, \
		[]() -> void* { return (__VA_ARGS__); }, ::civ3::globals::owner}

#define CIV3_GLOBAL_ALIAS(name, owner, ...) CIV3_GLOBAL_MEMBER(name, owner, &(__VA_ARGS__))
#define CIV3_GLOBAL_ELEMENT(name, owner, accessor, index) \
	CIV3_GLOBAL_MEMBER(name, owner, ::civ3::detail::Backing::pointer(accessor()[index]))
