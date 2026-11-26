// The game's mutable globals by name (#449): an accessor gives the global's
// proxy, as a layout field of its type gives one (civ3/guest/view.h), so that
// code reads `save_major(c)` and `the_map(c).width()` instead of guest memory
// at a global's address. In a header of the structure, with override.h's
// form,
//
//   CIV3_GLOBAL(the_map, map, Map);                  // a view: Map
//   CIV3_GLOBAL(save_major, save_major, int32_t);    // Field<int32_t>
//   CIV3_GLOBAL(save_guid, save_guid, uint8_t[16]);  // Array<Field<uint8_t>, 16>
//   CIV3_GLOBAL(the_players, players, embed<Player>[Player::count]);
//
// defines `accessor(c)` of [globals]'s `name` (civ3/overrides.toml,
// jgl/overrides.toml). T is what a layout field of the global would be,
// and a view stands for itself (embed<V>). The accessor is named for what the
// global is: `the_<structure>` for an object, otherwise the global's own
// name. T comes last, so that it may hold commas. Constants are literals
// instead (civ3/guest/literal.h).
//
// On the native build (#443) an accessor returns the native variable.
#pragma once

#include "civ3/guest/view.h"

#include <cstdint>
#include <type_traits>

namespace civ3 {

// A host observer of the running game can name the same globals as a
// hand-written call, which supplies its own (possibly tester-owned) memory.
struct GlobalMemory {
	uint8_t* mem;
	explicit GlobalMemory(uint8_t* m) : mem(m) {}
	GlobalMemory(const rc::Cpu& c) : mem(c.mem) {}
};

namespace detail {

template <class T> struct global_proxy {
	using type = proxy_t<T>;
};
template <class T> requires requires { typename T::Layout; } struct global_proxy<T> {
	using type = T;
};

} // namespace detail

// What an accessor of a global of type T returns.
template <class T> using global_t = typename detail::global_proxy<T>::type;

} // namespace civ3

// `accessor(c)`, the global `name` of `ns`'s names as a T (override.h's
// CIV3_GLOBAL and jgl_override.h's JGL_GLOBAL). The static_assert takes the
// semicolon after the macro, which would be an empty declaration after the
// function.
#define CIV3_GLOBAL_IN(ns, accessor, name, ...)                               \
	inline ::civ3::global_t<__VA_ARGS__> accessor(::civ3::GlobalMemory m) {  \
		return ::civ3::detail::Backing::place<::civ3::global_t<__VA_ARGS__>>(m.mem, ::ns::globals::name); \
	}                                                                       \
	static_assert(true)
