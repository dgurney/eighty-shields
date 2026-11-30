// Pointer-sized slot holding either an integer or a pointer (variadic arguments
// or mixed return values).
#pragma once

#include "civ3/classes.h"

#include <cstdint>
#include <type_traits>

namespace civ3 {

class Word {
public:
	static constexpr bool is_word = true;
	Word() = default;
	template <class T> requires(std::is_integral_v<T> || std::is_enum_v<T>)
	constexpr Word(T v) : addr(static_cast<uint32_t>(v)) {}
	template <class X>
		requires(std::is_pointer_v<X> || std::is_same_v<X, Vtable>)
	Word(const X& p) {
		if constexpr (std::is_same_v<X, Vtable>) addr = reinterpret_cast<uintptr_t>(p.table());
		else addr = reinterpret_cast<uintptr_t>(p);
	}
	template <class T> T* pointer() const { return reinterpret_cast<T*>(addr); }
	uintptr_t bits() const { return addr; }
	static Word from_bits(uintptr_t value) {
		Word result(0);
		result.addr = value;
		return result;
	}
	uint32_t integer() const { return addr; }
	friend bool operator==(Word, Word) = default;

private:
	uintptr_t addr;
};

// High bits of a pointer left in a register after overwriting its low byte/half.
template <class X> uint32_t pointer_bits(const X& p, uint32_t mask) { return static_cast<uint32_t>(reinterpret_cast<uintptr_t>(p) & mask); }

// Pointer address comparison (replaces original signed jg).
template <class A, class B> bool above_signed(const A& a, const B& b) {
	return std::less<>{}(reinterpret_cast<const void*>(b), reinterpret_cast<const void*>(a));
}

} // namespace civ3
