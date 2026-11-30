// Pointer-sized slot holding either an integer or a pointer (variadic arguments
// or mixed return values).
#pragma once

#include "civ3/guest/view.h"

#include <cstdint>
#include <type_traits>

namespace civ3 {

class Word {
public:
	static constexpr bool guest_word = true;
	Word() = default;
	template <class T> requires(std::is_integral_v<T> || std::is_enum_v<T>)
	constexpr Word(T v) : addr(static_cast<uint32_t>(v)) {}
	template <class X>
		requires(detail::is_gaddr_v<X> || std::is_pointer_v<X> || requires { typename X::Layout; } ||
	             requires { X::guest_word; } || std::is_same_v<X, Vtable>)
	Word(const X& p) {
		if constexpr (requires { p.target(); }) addr = reinterpret_cast<uintptr_t>(p.target());
		else if constexpr (std::is_same_v<X, Vtable>) addr = reinterpret_cast<uintptr_t>(p.table());
		else addr = reinterpret_cast<uintptr_t>(detail::Backing::pointer(p));
	}
	template <class T> gaddr<T> pointer() const { return detail::Backing::pointer_to<gaddr<T>>(reinterpret_cast<void*>(addr)); }
	uintptr_t bits() const { return addr; }
	static Word from_bits(uintptr_t value) {
		Word result(0);
		result.addr = value;
		return result;
	}
	template <class V> V view() const { return detail::Backing::at_storage<V>(reinterpret_cast<void*>(addr)); }
	uint32_t integer() const { return addr; }
	friend bool operator==(Word, Word) = default;
	template <class T> requires(std::is_integral_v<T> || std::is_enum_v<T>)
	Word(const Field<T>& f) : Word(f.get()) {}

private:
	friend struct detail::Backing;
	uintptr_t addr;
};

struct WordField {
	WordField(const WordField&) = default;
	Word get() const { return detail::Backing::read<Word>(storage); }
	operator Word() const { return get(); }
	void set(Word w) const { detail::Backing::write(storage, w); }
	WordField& operator=(Word w) {
		set(w);
		return *this;
	}
	WordField& operator=(const WordField& o) {
		set(o.get());
		return *this;
	}
	gaddr<Word> ptr() const { return detail::Backing::pointer_to<gaddr<Word>>(storage); }

private:
	friend struct detail::Backing;
	explicit WordField(void* p) : storage(p) {}
	void* storage;
};
namespace detail {
template <> struct is_proxy<WordField> : std::true_type {};
template <> struct pointee<Word> { using type = WordField; };
template <> struct proxy<Word> {
	using type = WordField;
};
template <> struct layout_type<WordField> {
	using type = Word;
};
} // namespace detail
template <> inline constexpr uint32_t elem_size<WordField> = sizeof(Word);

// High bits of a pointer left in a register after overwriting its low byte/half.
template <class X> uint32_t pointer_bits(const X& p, uint32_t mask) { return static_cast<uint32_t>(reinterpret_cast<uintptr_t>(detail::Backing::pointer(p)) & mask); }

// Pointer address comparison (replaces original signed jg).
template <class A, class B> bool above_signed(const A& a, const B& b) {
	return std::less<>{}(detail::Backing::pointer(b), detail::Backing::pointer(a));
}

} // namespace civ3
