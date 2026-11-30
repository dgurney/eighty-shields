// Type conversion and slot dispatch for flat native class tables and callbacks.
#pragma once

#include "civ3/guest/hand_written.h"
#include "civ3/guest/view.h"
#include "civ3/guest/word.h"

#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <tuple>
#include <type_traits>
#include <utility>

namespace civ3 {

// Keep the callee's private copy when the original passes an aggregate by value.
template <class V> struct by_value {
	explicit by_value(const V* source) { std::memcpy(static_cast<void*>(&in), source, sizeof(V)); }
	by_value(const by_value& other) : by_value(&other.in) {}
	V in;
};

namespace detail {

template <class T> concept view = requires { typename T::Layout; };
template <class T> struct is_by_value : std::false_type {};
template <class V> struct is_by_value<by_value<V>> : std::true_type {};

template <class T> concept guest_word = requires { requires T::guest_word; };
template <class T> concept dword_param = view<T> || std::is_pointer_v<T> || guest_word<T> ||
	std::is_enum_v<T> || (std::is_integral_v<T> && sizeof(T) <= 4);

template <class T> uintptr_t slot_value(T v) {
	if constexpr (view<T>) return v ? reinterpret_cast<uintptr_t>(&v.native()) : 0;
	else if constexpr (std::is_pointer_v<T>) return reinterpret_cast<uintptr_t>(v);
	else if constexpr (requires { v.target(); }) return reinterpret_cast<uintptr_t>(v.target());
	else if constexpr (std::is_same_v<T, Vtable>) return reinterpret_cast<uintptr_t>(v.table());
	else if constexpr (std::is_same_v<T, Word>) return v.bits();
	else if constexpr (std::is_same_v<T, double>) return std::bit_cast<uint64_t>(v);
	else return static_cast<uintptr_t>(v);
}

template <class T> T slot_argument(uintptr_t value) {
	// Unit::is_enemy_of_player receives the full has_city word where only the low byte is set.
	if constexpr (std::is_same_v<T, bool>) return static_cast<uint8_t>(value) != 0;
	else if constexpr (view<T>) return Backing::at_storage<T>(reinterpret_cast<void*>(value));
	else if constexpr (std::is_pointer_v<T>) return reinterpret_cast<T>(value);
	else if constexpr (is_by_value<T>::value) return T(slot_argument<decltype(T::in)>(value));
	else if constexpr (requires(T t) { t.target(); }) return T(reinterpret_cast<NativeSlot*>(value));
	else if constexpr (std::is_same_v<T, Vtable>) return Vtable(reinterpret_cast<const NativeTable*>(value));
	else if constexpr (std::is_same_v<T, Word>) return Word::from_bits(value);
	else if constexpr (std::is_same_v<T, double>) return std::bit_cast<double>(static_cast<uint64_t>(value));
	else return static_cast<T>(value);
}

template <auto Fn, class F = decltype(Fn)> struct Native;

template <auto Fn, class R, class... P> struct Native<Fn, R (*)(P...)> {
	template <size_t... I> static uintptr_t call(std::span<const uintptr_t> args, std::index_sequence<I...>) {
		if constexpr (std::is_void_v<R>) {
			Fn(slot_argument<P>(args[I])...);
			return 0;
		} else return slot_value(Fn(slot_argument<P>(args[I])...));
	}
	static uintptr_t invoke(std::span<const uintptr_t> args) {
		if (args.size() < sizeof...(P)) platform::fatal("native call has %zu arguments, needs %zu", args.size(), sizeof...(P));
		return call(args, std::index_sequence_for<P...>{});
	}
	// Used by vtable slots whose original target was cdecl/stdcall and ignores `this`.
	static uintptr_t invoke_no_this(std::span<const uintptr_t> args) {
		if (!args.empty()) args = args.subspan(1);
		if (args.size() < sizeof...(P)) platform::fatal("native call has %zu arguments, needs %zu", args.size(), sizeof...(P));
		return call(args, std::index_sequence_for<P...>{});
	}
};

// A method's call of the function that its class's slot held in the
// original's vtable: a direct call where their types are the same, else
// with the conversions of the words the original passes (Native's), so
// that a narrower or wider type reads what the original reads.
template <auto Fn, class R, class Self, class... A> R call_slot(Self* self, A... args) {
	if constexpr (std::is_same_v<decltype(Fn), R (*)(Self*, A...)>) {
		return Fn(self, args...);
	} else {
		const std::array<uintptr_t, sizeof...(A) + 1> values{reinterpret_cast<uintptr_t>(self), slot_value(args)...};
		[[maybe_unused]] const uintptr_t result = Native<Fn>::invoke(values);
		if constexpr (!std::is_void_v<R>) return slot_argument<R>(result);
	}
}
// A slot whose function ignores `this`.
template <auto Fn, class R, class... A> R call_slot_no_this(A... args) {
	if constexpr (std::is_same_v<decltype(Fn), R (*)(A...)>) {
		return Fn(args...);
	} else {
		const std::array<uintptr_t, sizeof...(A)> values{slot_value(args)...};
		[[maybe_unused]] const uintptr_t result = Native<Fn>::invoke(values);
		if constexpr (!std::is_void_v<R>) return slot_argument<R>(result);
	}
}

} // namespace detail

} // namespace civ3
