// A guest dword that holds an integer or a pointer by the path that sets
// it (#481): a variadic call's argument, as the callee's format reads it (an
// integer, or a pointer for a %s or a %p), or a result that a function
// leaves as its original's paths leave eax (a message on one, a count on
// another). Its constructors are the backing's one conversion of the two
// kinds into the word; a native function or a variadic call takes it as a
// guest word (civ3/guest/native.h). On the native branch (#443) it is as
// wide as a host pointer.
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
		requires(detail::is_gaddr_v<X> || requires { typename X::Layout; } || requires { X::guest_word; } ||
	             std::is_same_v<X, Vtable>)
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
	// The word as the object the original passes it on as, whatever it holds
	// (a flag that a path leaves where its object goes).
	template <class V> V view(const rc::Cpu&) const { return detail::Backing::at_storage<V>(reinterpret_cast<void*>(addr)); }
	// The integer it holds, on a path that left one (an event, a count).
	uint32_t integer() const { return addr; }
	friend bool operator==(Word, Word) = default;
	// An integer field's value.
	template <class T> requires(std::is_integral_v<T> || std::is_enum_v<T>)
	Word(const Field<T>& f) : Word(f.get()) {}

private:
	friend struct detail::Backing;
	uintptr_t addr;
};

// A Word in guest memory, as a layout field or a list's dword of mixed kind
// holds it (deref(c, p) of a gaddr<Word>).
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

// What a pointer leaves of itself in a register whose low byte or half the
// original then loads with an integer and passes on whole: the pointer's
// bits under `mask` (~0xffu above a byte, 0xffff0000 above a half), of the
// address a view or a proxy is at or a pointer holds. A callee's result
// depends on them only where the original's does.
template <class X> uint32_t pointer_bits(const X& p, uint32_t mask) { return static_cast<uint32_t>(reinterpret_cast<uintptr_t>(detail::Backing::pointer(p)) & mask); }

// Whether a is above b as the original compares two pointers with a signed
// jump (jg), which differs from the pointers' order above 0x7fffffff.
template <class A, class B> bool above_signed(const A& a, const B& b) {
	return std::less<>{}(detail::Backing::pointer(b), detail::Backing::pointer(a));
}

} // namespace civ3
