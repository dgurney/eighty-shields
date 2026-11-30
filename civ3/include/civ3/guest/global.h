// The game's mutable globals: each is registered under its original address,
// which value hashing and pointer identities read, and reached by an accessor
// that returns the variable's view or proxy.
//
// A global used by one file is private to it: CIV3_GLOBAL or
// CIV3_GLOBAL_INIT in that file's unnamed namespace. A global several files
// use is a member of one owner struct (the game's, the interface's, the
// engine's, the network's or jgl's), registered after the struct by
// CIV3_SHARED or CIV3_SHARED_INIT. A part of another global with an address of
// its own is registered by CIV3_GLOBAL_PART beside its owner.
#pragma once

#include "civ3/guest/literal.h"
#include "civ3/guest/view.h"

#include <cstdint>
#include <cstring>
#include <type_traits>

namespace civ3 {

namespace detail {

template <class T> struct global_proxy {
	using type = proxy_t<T>;
};
// A global scalar or address is the variable itself: its storage is a T
// of its own.
template <class T> requires(std::is_arithmetic_v<T> || std::is_enum_v<T>) struct global_proxy<T> {
	using type = T&;
};
template <class V> struct global_proxy<gaddr<V>> {
	using type = gaddr<V>&;
};
template <class T> requires(std::is_array_v<T> && (std::is_arithmetic_v<std::remove_all_extents_t<T>> ||
                                                    std::is_enum_v<std::remove_all_extents_t<T>>))
struct global_proxy<T> {
	using type = T&;
};
template <class T> requires requires { typename T::Layout; } struct global_proxy<T> {
	using type = T;
};

} // namespace detail

template <class T> using global_t = typename detail::global_proxy<T>::type;

// The address of a global: a proxy's place, an array's first element, or
// the object.
template <auto Accessor> auto global_ptr() {
	decltype(auto) g = Accessor();
	if constexpr (requires { g.ptr(); }) return g.ptr();
	else if constexpr (std::is_array_v<std::remove_reference_t<decltype(g)>>) return &g[0];
	else return &g;
}

} // namespace civ3

// The value is set as the game starts, before any constructor runs; a pointer
// initial value may name a literal or another global.
#define CIV3_GLOBAL_INITIALIZER(T, ...) \
	[](void* dst) { \
		const struct { ::civ3::storage_t<T> value; } initial{__VA_ARGS__}; \
		std::memcpy(dst, &initial.value, sizeof(initial.value)); \
	}

#define CIV3_GLOBAL_STORAGE(ns, name, ...) (&::civ3::detail::variable<::ns::globals::name, ::civ3::storage_t<__VA_ARGS__>>)
#define CIV3_GLOBAL_ACCESS(accessor, place, ...) \
	inline ::civ3::global_t<__VA_ARGS__> accessor() { \
		return ::civ3::detail::Backing::at_storage<::civ3::global_t<__VA_ARGS__>>(place); \
	}

#define CIV3_GLOBAL_IN(ns, accessor, name, ...) \
	CIV3_GLOBAL_ACCESS(accessor, CIV3_GLOBAL_STORAGE(ns, name, __VA_ARGS__), __VA_ARGS__) \
	inline const ::civ3::detail::GlobalDefinition CIV3_CAT(binding_, accessor){::ns::globals::name, \
		CIV3_GLOBAL_STORAGE(ns, name, __VA_ARGS__), sizeof(::civ3::storage_t<__VA_ARGS__>)}
#define CIV3_GLOBAL_INIT_IN(ns, accessor, name, T, ...) \
	CIV3_GLOBAL_ACCESS(accessor, CIV3_GLOBAL_STORAGE(ns, name, T), T) \
	inline const ::civ3::detail::GlobalDefinition CIV3_CAT(binding_, accessor){::ns::globals::name, \
		CIV3_GLOBAL_STORAGE(ns, name, T), sizeof(::civ3::storage_t<T>), CIV3_GLOBAL_INITIALIZER(T, __VA_ARGS__)}

// A member of an owner struct, named after its original symbol.
#define CIV3_SHARED_CHECK(owner, name, ...) \
	static_assert(std::is_same_v<decltype(owner.name), ::civ3::storage_t<__VA_ARGS__>>, \
	              "an owner's member holds its global's storage");
#define CIV3_SHARED_IN(ns, accessor, owner, name, ...) \
	CIV3_SHARED_CHECK(owner, name, __VA_ARGS__) \
	CIV3_GLOBAL_ACCESS(accessor, &owner.name, __VA_ARGS__) \
	inline const ::civ3::detail::GlobalDefinition CIV3_CAT(binding_, accessor){::ns::globals::name, &owner.name, \
		sizeof(owner.name)}
#define CIV3_SHARED_INIT_IN(ns, accessor, owner, name, T, ...) \
	CIV3_SHARED_CHECK(owner, name, T) \
	CIV3_GLOBAL_ACCESS(accessor, &owner.name, T) \
	inline const ::civ3::detail::GlobalDefinition CIV3_CAT(binding_, accessor){::ns::globals::name, &owner.name, \
		sizeof(owner.name), CIV3_GLOBAL_INITIALIZER(T, __VA_ARGS__)}

// A part of another global that the original names by an address of its own,
// a field or an element of type T at `place`: pointers into it are known by
// that address.
#define CIV3_GLOBAL_PART(accessor, name, T, place) \
	CIV3_GLOBAL_ACCESS(accessor, (place), T) \
	inline const ::civ3::detail::GlobalDefinition CIV3_CAT(part_, accessor){::civ3::globals::name, (place), \
		sizeof(::civ3::storage_t<T>), nullptr, true}
