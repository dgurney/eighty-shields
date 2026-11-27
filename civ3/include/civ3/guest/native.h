// Direct calls and type conversion for flat native class tables.
#pragma once

#include "civ3/guest/hand_written.h"
#include "civ3/guest/view.h"
#include "civ3/guest/word.h"
#ifdef CIV3_RULE_TEST_REFERENCE
#include "civ3_names.h"
#endif

#ifdef CIV3_COVERAGE
#include "platform/coverage.h"
#endif

#include <array>
#include <cstddef>
#include <cstdint>
#include <tuple>
#include <type_traits>
#include <utility>

namespace civ3 {

// Where a native function takes its arguments, and who pops them: thiscall's
// first parameter is `this`, in ecx, and the rest are on the stack.
enum class Convention { none, cdecl, stdcall, thiscall };

// A native result whose original also leaves a pointer in ECX. The native
// callers use the value. A null pointer leaves ECX as the callee left it.
template <class T> struct ResultWithPointer {
	T value;
	gaddr<const void> pointer;
};

// A byte result written to AL, preserving the upper bytes of EAX.
struct ResultInAl {
	uint8_t value;
};

// Keep the callee's private copy when the original passes an aggregate by value.
template <class V> struct by_value {
	explicit by_value(V source) : data(source.native()), in(detail::Backing::at_storage<V>(&data)) {}
	by_value(const by_value& other) : by_value(other.in) {}
	typename V::Layout data;
	V in;
};

template <auto Fn> inline constexpr Convention convention_of = Convention::none;

namespace detail {

#ifdef CIV3_COVERAGE
template <auto Fn> inline constexpr platform::coverage::Counter* counter_of = nullptr;
#endif
template <auto Fn> inline constexpr NativeSlot* function_slot = nullptr;
template <class T> concept view = requires { typename T::Layout; };
template <class T> struct is_gaddr : std::false_type {};
template <class V> struct is_gaddr<gaddr<V>> : std::true_type {};
template <class T> struct is_by_value : std::false_type {};
template <class V> struct is_by_value<by_value<V>> : std::true_type {};
template <class T> struct native_result { using type = T; };
template <class T> struct native_result<ResultWithPointer<T>> { using type = T; };
template <> struct native_result<ResultInAl> { using type = uint8_t; };

template <class T> concept guest_word = requires { requires T::guest_word; };
template <class T> concept dword_param = view<T> || is_gaddr<T>::value || guest_word<T> ||
	std::is_enum_v<T> || (std::is_integral_v<T> && sizeof(T) <= 4);

template <class T> uintptr_t slot_value(const rc::Cpu&, T v) {
	if constexpr (view<T>) return v ? reinterpret_cast<uintptr_t>(&v.native()) : 0;
	else if constexpr (is_gaddr<T>::value)
		return reinterpret_cast<uintptr_t>(Backing::pointer(v));
	else if constexpr (requires { v.target(); }) return reinterpret_cast<uintptr_t>(v.target());
	else if constexpr (std::is_same_v<T, Vtable>) return reinterpret_cast<uintptr_t>(v.table());
	else if constexpr (std::is_same_v<T, Word>) return v.bits();
	else if constexpr (std::is_same_v<T, double>) return std::bit_cast<uint64_t>(v);
	else return static_cast<uintptr_t>(v);
}

template <class T> T slot_argument(rc::Cpu& c, uintptr_t value) {
	// Unit::is_enemy_of_player receives the whole has_city result. Its caller
	// sets only AL and the callee reads only that byte (ai_units.cpp, city_dword).
	if constexpr (std::is_same_v<T, bool>) return static_cast<uint8_t>(value) != 0;
	else if constexpr (view<T>) return Backing::at_storage<T>(reinterpret_cast<void*>(value));
	else if constexpr (is_gaddr<T>::value)
		return Backing::pointer_to<T>(reinterpret_cast<void*>(value));
	else if constexpr (is_by_value<T>::value) return T(slot_argument<decltype(T::in)>(c, value));
	else if constexpr (requires(T t) { t.target(); }) return T(reinterpret_cast<NativeSlot*>(value));
	else if constexpr (std::is_same_v<T, Vtable>) return Vtable(reinterpret_cast<const NativeTable*>(value));
	else if constexpr (std::is_same_v<T, Word>) return Word::from_bits(value);
	else if constexpr (std::is_same_v<T, double>) return std::bit_cast<double>(static_cast<uint64_t>(value));
	else return static_cast<T>(value);
}

template <auto Fn, class... A> decltype(auto) call_native(rc::Cpu& c, A&&... args) {
	#ifdef CIV3_COVERAGE
	if constexpr (counter_of<Fn> != nullptr) counter_of<Fn>->calls.fetch_add(1, std::memory_order_relaxed);
#endif
	using R = decltype(Fn(c, std::forward<A>(args)...));
	if constexpr (std::is_same_v<R, typename native_result<R>::type>) return Fn(c, std::forward<A>(args)...);
	else return Fn(c, std::forward<A>(args)...).value;
}

template <auto Fn, class F = decltype(Fn)> struct Native;

template <auto Fn, class R, class... P> struct Native<Fn, R (*)(rc::Cpu&, P...)> {
	template <size_t... I> static uintptr_t call(rc::Cpu& c, std::span<const uintptr_t> args, std::index_sequence<I...>) {
		if constexpr (std::is_void_v<R>) {
			call_native<Fn>(c, slot_argument<P>(c, args[I])...);
			return 0;
		} else return slot_value(c, call_native<Fn>(c, slot_argument<P>(c, args[I])...));
	}
	static uintptr_t invoke(rc::Cpu& c, uint32_t, std::span<const uintptr_t> args, bool method) {
		if (method && convention_of<Fn> != Convention::thiscall) args = args.subspan(1);
		if (args.size() < sizeof...(P)) platform::fatal("native call has %zu arguments, needs %zu", args.size(), sizeof...(P));
		return call(c, args, std::index_sequence_for<P...>{});
	}
};

} // namespace detail

template <auto Fn, class... Args> decltype(auto) direct(rc::Cpu& c, Args&&... args) {
	return detail::call_native<Fn>(c, std::forward<Args>(args)...);
}
template <auto Fn, class... Args> decltype(auto) direct_at(rc::Cpu& c, uint32_t, Args&&... args) {
	return direct<Fn>(c, std::forward<Args>(args)...);
}
template <auto Fn, class... Args> decltype(auto) direct_at_with_unused_arg(rc::Cpu& c, uint32_t, Word, Args&&... args) {
	return direct<Fn>(c, std::forward<Args>(args)...);
}
template <auto Fn, size_t N, class... Args>
decltype(auto) direct_at_with_unused_args(rc::Cpu& c, uint32_t, const std::array<Word, N>&, Args&&... args) {
	return direct<Fn>(c, std::forward<Args>(args)...);
}

} // namespace civ3

#ifdef CIV3_COVERAGE
#define CIV3_COUNT_NAME(prefix, name) CIV3_CAT(CIV3_SLOT_NAME(prefix, name), _counter)
#define CIV3_COUNT_DECLARE(prefix, name, fn) \
	extern ::platform::coverage::Counter CIV3_COUNT_NAME(prefix, name); \
	template <> inline constexpr ::platform::coverage::Counter* civ3::detail::counter_of<&::fn> = &CIV3_COUNT_NAME(prefix, name);
#define CIV3_COUNT_DEFINE(prefix, names, name) \
	::platform::coverage::Counter CIV3_COUNT_NAME(prefix, name){#names[0] == 'j' ? "jgl.dll" : "Civ3Conquests.exe", ::names::entries::name, #name};
#else
#define CIV3_COUNT_DECLARE(prefix, name, fn)
#define CIV3_COUNT_DEFINE(prefix, names, name)
#endif

#define CIV3_NATIVE_IN(prefix, names, convention, fn, name) \
	CIV3_COUNT_DECLARE(prefix, name, fn) \
	extern ::civ3::NativeSlot CIV3_SLOT_NAME(prefix, name); \
	template <> inline constexpr ::civ3::Convention civ3::convention_of<&::fn> = ::civ3::Convention::convention; \
	template <> inline constexpr ::civ3::NativeSlot* civ3::detail::function_slot<&::fn> = &CIV3_SLOT_NAME(prefix, name)

#define CIV3_ADAPTER_IN(prefix, names, name, fn) \
	CIV3_COUNT_DEFINE(prefix, names, name) \
	uintptr_t CIV3_SLOT_NAME(prefix, name)(rc::Cpu& c, uint32_t depth, std::span<const uintptr_t> args, bool method) { \
		return ::civ3::detail::Native<&::fn>::invoke(c, depth, args, method); \
	} \
	static const bool CIV3_CAT(register_entry_, name) = ::civ3::function_identities().emplace( \
		&CIV3_SLOT_NAME(prefix, name), ::names::entries::name).second

#define CIV3_NATIVE(convention, fn, name) CIV3_NATIVE_IN(civ3_, civ3, convention, fn, name)
#define CIV3_ADAPTER(name, fn) CIV3_ADAPTER_IN(civ3_, civ3, name, fn)
