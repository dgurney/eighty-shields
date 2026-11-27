// Guest function pointers (#454): the entries that the original passes and
// keeps, such as qsort's comparisons, the array iterators' constructors, the
// exit table's destructors and the windows' callbacks, typed by what they
// are called with, so that hand-written code names the function, not its
// address, and calls a pointer it reads without the guest's calling
// convention in sight.
//
//   // a native function's entry, passed on
//   const Code<int32_t(gaddr<const int32_t>, gaddr<const int32_t>)> compare =
//       code_of<&civ3::map::compare_continents>();
//   // a layout's function pointer, called
//   struct WindowLayout { ...; Code<void(uint32_t, uint32_t)> resize_callback; ... };
//   if (window.resize_callback()) window.resize_callback()(c, width, height);
//
// On guest memory a Code is the guest address of the entry, which
// rc::call_indirect reaches, the HLE's thunks and the tester's stubs and
// callbacks among them, with its arguments pushed and popped as
// civ3::call_indirect does: the call guard, the tester's call log and its
// ANSWER_SITES see the call as before.
#pragma once

#include "civ3/guest/native.h"
#include "civ3/guest/vtable.h"

#include <cstdint>
#include <type_traits>
#include <utility>

namespace civ3 {

namespace detail {
// A parameter of one function that another's takes in its place: the same
// type, or any view or guest pointer for an untyped pointer.
template <class From, class To> concept erases =
	std::is_same_v<From, To> ||
	((std::is_same_v<To, gaddr<void>> || std::is_same_v<To, gaddr<const void>>) && (view<From> || is_gaddr<From>::value));
} // namespace detail

// A guest function pointer of the C++ signature Sig (without the rc::Cpu&)
// and the guest convention C: thiscall's first parameter is `this`, in ecx.
// Parameters and the result are what a native function's may be (an
// integer, an enum, bool, a view, a gaddr or another Code), and a call
// converts them as a native function's adapter does. It is a layout field
// type too, of 4 bytes, whose accessor gives a CodeField.
template <class Sig, Convention C = Convention::cdecl> struct Code;

template <class R, class... P, Convention C> struct Code<R(P...), C> {
	static_assert(C != Convention::none, "a guest function has a convention");
	static_assert(C != Convention::thiscall || sizeof...(P) > 0, "a thiscall function takes this");
	static constexpr bool guest_word = true;

	Code() = default;
	constexpr Code(std::nullptr_t) : entry_(nullptr) {}
	constexpr explicit Code(NativeSlot* entry) : entry_(entry) {}
	template <class R2, class... P2>
		requires(!std::is_same_v<R2(P2...), R(P...)> && sizeof...(P2) == sizeof...(P) &&
		         (detail::erases<P2, P> && ...) && (std::is_void_v<R> || std::is_same_v<R, R2>))
	constexpr Code(Code<R2(P2...), C> other) : entry_(other.target()) {}
	explicit operator bool() const { return entry_ != nullptr; }
	friend constexpr bool operator==(Code, Code) = default;
	constexpr NativeSlot* target() const { return entry_; }
	R operator()(rc::Cpu& c, P... args) const { return at(c, 0, args...); }
	R at(rc::Cpu& c, uint32_t depth, P... args) const {
		const std::array<uintptr_t, sizeof...(P)> values{detail::slot_value(c, args)...};
		[[maybe_unused]] const uintptr_t result = entry_(c, depth, values, C == Convention::thiscall);
		if constexpr (!std::is_void_v<R>) return detail::slot_argument<R>(c, result);
	}
	template <class Sig2, Convention C2 = C> constexpr Code<Sig2, C2> as() const {
		return Code<Sig2, C2>(entry_);
	}

private:
	NativeSlot* entry_;
};

namespace detail {

template <class F> struct code_type;
template <class R, class... P> struct code_type<R (*)(rc::Cpu&, P...)> {
	template <Convention C> using type = Code<R(P...), C>;
};

} // namespace detail

// The Code of the native function Fn (civ3/guest/native.h): its signature
// and convention, and the entry its CIV3_NATIVE names.
template <auto Fn> using code_t = typename detail::code_type<decltype(Fn)>::template type<convention_of<Fn>>;

template <auto Fn> code_t<Fn> code_of() {
	static_assert(convention_of<Fn> != Convention::none, "declare the function with CIV3_NATIVE");
	return code_t<Fn>(detail::function_slot<Fn>);
}

// A nonvirtual selection from a specified class table, for original calls
// that load a slot directly from that table instead of the receiver's vptr.
template <class Signature>
Code<Signature, Convention::thiscall> class_method(const rc::Cpu&, Vtable table, uint32_t slot) {
	return Code<Signature, Convention::thiscall>(virtual_method(table, slot));
}

// A Code field: a function pointer in guest memory, which converts to its
// Code and is called through it.
template <class Sig, Convention C> struct CodeField {
	CodeField(const CodeField&) = default;
	Code<Sig, C> get() const { return detail::Backing::read<Code<Sig, C>>(storage); }
	operator Code<Sig, C>() const { return get(); }
	explicit operator bool() const { return static_cast<bool>(get()); }
	void set(Code<Sig, C> v) const { detail::Backing::write(storage, v); }
	gaddr<Code<Sig, C>> ptr() const { return detail::Backing::pointer_to<gaddr<Code<Sig, C>>>(storage); }
	CodeField& operator=(Code<Sig, C> v) {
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
	template <class... A> decltype(auto) operator()(rc::Cpu& c, A&&... args) const {
		return get()(c, std::forward<A>(args)...);
	}
	template <class... A> decltype(auto) at(rc::Cpu& c, uint32_t depth, A&&... args) const {
		return get().at(c, depth, std::forward<A>(args)...);
	}

private:
	friend struct detail::Backing;
	explicit CodeField(void* p) : storage(p) {}
	void* storage;
};

namespace detail {
template <class Sig, Convention C> struct is_proxy<CodeField<Sig, C>> : std::true_type {};
template <class Sig, Convention C> struct proxy<Code<Sig, C>> {
	using type = CodeField<Sig, C>;
};
template <class Sig, Convention C> struct layout_type<CodeField<Sig, C>> {
	using type = Code<Sig, C>;
};
} // namespace detail
template <class Sig, Convention C> inline constexpr uint32_t elem_size<CodeField<Sig, C>> = sizeof(Code<Sig, C>);

} // namespace civ3
