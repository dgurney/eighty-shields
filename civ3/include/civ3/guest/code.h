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

#include <cstdint>
#include <type_traits>
#include <utility>

namespace civ3 {

// A guest function pointer of the C++ signature Sig (without the rc::Cpu&)
// and the guest convention C: thiscall's first parameter is `this`, in ecx.
// Parameters and the result are what a native function's may be (an
// integer, an enum, bool, a view, a gaddr or another Code), and a call
// converts them as a native function's adapter does. It is a layout field
// type too, of 4 bytes, whose accessor gives a CodeField.
template <class Sig, Convention C = Convention::cdecl> struct Code;

template <class R, class... P, Convention C> struct Code<R(P...), C> {
	static_assert(C != Convention::none, "a guest function has a convention");
	static_assert((detail::dword_param<P> && ...), "a parameter is an integer, an enum, bool, a view or a guest word");
	static_assert(std::is_void_v<R> || detail::dword_param<R>, "a result is void or what a parameter may be");
	static_assert(C != Convention::thiscall || sizeof...(P) > 0, "a thiscall function takes this");
	static constexpr bool guest_word = true;

	uint32_t addr;

	Code() = default;
	constexpr explicit Code(uint32_t a) : addr(a) {}
	constexpr Code(std::nullptr_t) : addr(0) {}
	explicit operator bool() const { return addr != 0; }
	friend constexpr bool operator==(Code, Code) = default;

	// A call from c.esp, as civ3::call_indirect's, and from `depth` bytes
	// below it, as civ3::call_indirect_at's.
	R operator()(rc::Cpu& c, P... args) const { return at(c, 0, args...); }
	R at(rc::Cpu& c, uint32_t depth, P... args) const {
		[[maybe_unused]] const uint32_t r = through(c, depth, args...);
		if constexpr (!std::is_void_v<R>) return detail::from_guest<R>(c, r);
	}

	// An indirect CALL through eax leaves the entry in eax for a callback
	// that preserves its caller's result.
	R with_entry_result(rc::Cpu& c, P... args) const {
		c.eax = addr;
		return (*this)(c, args...);
	}

private:
	template <class... A> uint32_t through(rc::Cpu& c, uint32_t depth, const A&... args) const {
		if constexpr (C == Convention::thiscall) return with_this(c, depth, args...);
		else return call_indirect_at(c, depth, addr, {detail::to_guest(args)...});
	}
	template <class T, class... A> uint32_t with_this(rc::Cpu& c, uint32_t depth, const T& self, const A&... args) const {
		c.ecx = detail::to_guest(self);
		return call_indirect_at(c, depth, addr, {detail::to_guest(args)...});
	}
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
#ifdef CIV3_RULE_TEST_REFERENCE
	return code_t<Fn>(detail::ref_entry_of<Fn>);
#else
	return code_t<Fn>(detail::entry_of<Fn>());
#endif
}

// A nonvirtual selection from a specified class table, for original calls
// that load a slot directly from that table instead of the receiver's vptr.
template <class Signature>
Code<Signature, Convention::thiscall> class_method(const rc::Cpu& c, Vtable table, uint32_t slot) {
	return Code<Signature, Convention::thiscall>(rc::rd32(c.mem, table.addr + slot));
}

// A Code field: a function pointer in guest memory, which converts to its
// Code and is called through it.
template <class Sig, Convention C> struct CodeField {
	uint8_t* mem;
	uint32_t addr;

	CodeField(uint8_t* m, uint32_t a) : mem(m), addr(a) {}
	CodeField(const CodeField&) = default;
	Code<Sig, C> get() const { return Code<Sig, C>(rc::rd32(mem, addr)); }
	operator Code<Sig, C>() const { return get(); }
	explicit operator bool() const { return get().addr != 0; }
	void set(Code<Sig, C> v) const { rc::wr32(mem, addr, v.addr); }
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
};

namespace detail {
template <class Sig, Convention C> struct is_proxy<CodeField<Sig, C>> : std::true_type {};
template <class Sig, Convention C> struct proxy<Code<Sig, C>> {
	using type = CodeField<Sig, C>;
};
} // namespace detail
template <class Sig, Convention C> inline constexpr uint32_t elem_size<CodeField<Sig, C>> = 4;

} // namespace civ3
