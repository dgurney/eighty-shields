// Native function pointers stored in game structures (qsort comparators,
// array constructors/destructors, timer and UI callbacks).
#pragma once

#include "civ3/guest/native.h"
#include "civ3/guest/vtable.h"

#include <array>
#include <cstdint>
#include <type_traits>
#include <utility>

namespace civ3 {

namespace detail {
// A parameter of one function that another's takes in its place: the same
// type, or any view or pointer for an untyped pointer.
template <class From, class To> concept erases =
	std::is_same_v<From, To> ||
	((std::is_same_v<To, gaddr<void>> || std::is_same_v<To, gaddr<const void>>) &&
	 (view<From> || is_gaddr<From>::value || std::is_pointer_v<From>));
} // namespace detail

template <class Sig> struct Code;

template <class R, class... P> struct Code<R(P...)> {
	static constexpr bool guest_word = true;

	Code() = default;
	constexpr Code(std::nullptr_t) : entry_(nullptr) {}
	constexpr explicit Code(NativeSlot* entry) : entry_(entry) {}
	template <class R2, class... P2>
		requires(!std::is_same_v<R2(P2...), R(P...)> && sizeof...(P2) == sizeof...(P) &&
		         (detail::erases<P2, P> && ...) && (std::is_void_v<R> || std::is_same_v<R, R2>))
	constexpr Code(Code<R2(P2...)> other) : entry_(other.target()) {}
	explicit operator bool() const { return entry_ != nullptr; }
	friend constexpr bool operator==(Code, Code) = default;
	constexpr NativeSlot* target() const { return entry_; }
	R operator()(P... args) const {
		const std::array<uintptr_t, sizeof...(P)> values{detail::slot_value(args)...};
		[[maybe_unused]] const uintptr_t result = entry_(values);
		if constexpr (!std::is_void_v<R>) return detail::slot_argument<R>(result);
	}
	template <class Sig2> constexpr Code<Sig2> as() const {
		return Code<Sig2>(entry_);
	}

private:
	NativeSlot* entry_;
};

namespace detail {

template <class F> struct code_type;
template <class R, class... P> struct code_type<R (*)(P...)> {
	using type = Code<R(P...)>;
};

} // namespace detail

template <auto Fn> using code_t = typename detail::code_type<decltype(Fn)>::type;

template <auto Fn> code_t<Fn> code_of() {
	return code_t<Fn>(&detail::Native<Fn>::invoke);
}

// A nonvirtual selection from a specified class table, for original calls
// that load a slot directly from that table instead of the receiver's vptr.
template <class Signature>
Code<Signature> class_method(Vtable table, uint32_t slot) {
	return Code<Signature>(virtual_method(table, slot));
}

template <class Sig> struct CodeField {
	CodeField(const CodeField&) = default;
	Code<Sig> get() const { return detail::Backing::read<Code<Sig>>(storage); }
	operator Code<Sig>() const { return get(); }
	explicit operator bool() const { return static_cast<bool>(get()); }
	void set(Code<Sig> v) const { detail::Backing::write(storage, v); }
	gaddr<Code<Sig>> ptr() const { return detail::Backing::pointer_to<gaddr<Code<Sig>>>(storage); }
	CodeField& operator=(Code<Sig> v) {
		set(v);
		return *this;
	}
	CodeField& operator=(std::nullptr_t) {
		set(nullptr);
		return *this;
	}
	CodeField& operator=(const CodeField& o) {
		set(o.get());
		return *this;
	}
	template <class... A> decltype(auto) operator()(A&&... args) const {
		return get()(std::forward<A>(args)...);
	}

private:
	friend struct detail::Backing;
	explicit CodeField(void* p) : storage(p) {}
	void* storage;
};

namespace detail {
template <class Sig> struct is_proxy<CodeField<Sig>> : std::true_type {};
template <class Sig> struct proxy<Code<Sig>> {
	using type = CodeField<Sig>;
};
template <class Sig> struct layout_type<CodeField<Sig>> {
	using type = Code<Sig>;
};
} // namespace detail
template <class Sig> inline constexpr uint32_t elem_size<CodeField<Sig>> = sizeof(Code<Sig>);

} // namespace civ3
