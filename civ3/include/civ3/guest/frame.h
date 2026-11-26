// Locals whose address a function passes on (#454): a buffer, a structure a
// callee fills, a count a callee writes. They stay in guest memory where the
// original's frame has them, `at` bytes below the esp of the function's
// entry, for the callees that reach past them (docs/ARCHITECTURE.md, "What a
// hand-written function keeps"), and the function's calls go below them, at
// the depths it gives (civ3::direct_at and the others). A Frame names them
// instead of computing their addresses from c.esp:
//
//   const Frame frame(c);
//   const Local<int32_t> dx = frame.local<int32_t>(4), dy = frame.local<int32_t>(8);
//   direct_at<map::neighbor_offset>(c, 8, direction, dx.ptr(), dy.ptr());
//   const int32_t x = plus(from.x, dx);
//   const UiRect area = frame.local<UiRect>(0x30);
//
// The places are the original's, so the call guard's fills (detail::scribble),
// the tester's call log, which logs an argument into the stack as a constant
// or by its offset in a popup on the stack (gen-stubs' popup_anchored), and
// the kept bytes (kept.toml) see what they saw before. On the native build
// (#443) a local becomes a C++ local, and its ptr() a pointer to it.
//
// A stack argument whose slot the original uses as a variable, or whose
// address it passes on, is frame.arg<T>(i): the same proxies, at the slot.
#pragma once

#include "civ3/guest/view.h"

#include <cstdint>
#include <type_traits>

namespace civ3 {

// A scalar local of the frame: its value, as a Field, and its address to
// pass on, as the original passes &local.
template <class T> struct Local : Field<T> {
	using Field<T>::Field;
	using Field<T>::operator=;
};

namespace detail {

template <class T> concept has_layout = requires { typename T::Layout; };

// What is at guest address `a` as T: a view, a scalar's Local, or another
// layout type's proxy (char[N] a Text<N>, T[N] an Array, gaddr<V> a Ptr).
template <class T> auto place(uint8_t* mem, uint32_t a) {
	if constexpr (has_layout<T>) return Backing::place<T>(mem, a);
	else if constexpr (std::is_arithmetic_v<T> || std::is_enum_v<T>) return Backing::place<Local<T>>(mem, a);
	else return Backing::place<proxy_t<T>>(mem, a);
}

} // namespace detail

// A function's frame, from the esp of its entry: construct it there, before
// any call changes c.esp.
class Frame {
public:
	explicit Frame(const rc::Cpu& c) : mem_(c.mem), entry_(c.esp) {}

	// The local `at` bytes below the entry esp.
	template <class T> auto local(uint32_t at) const { return detail::place<T>(mem_, entry_ - at); }
	// An aligned stack slot, where the original rounds its allocation down.
	template <class T> auto aligned_local(uint32_t at, uint32_t alignment) const {
		return detail::place<T>(mem_, (entry_ - at) & ~(alignment - 1));
	}
	// Stack argument i (0 the first, above the return address), where the
	// original uses its slot as a variable or passes its address.
	template <class T> auto arg(uint32_t i) const { return detail::place<T>(mem_, entry_ + 4 + 4 * i); }

private:
	uint8_t* mem_;
	uint32_t entry_;
};

// The callee-saved registers of the code that the platform's dispatch
// interrupts, kept across the handler as rc::guest_call keeps them across
// the adapter's call of the original's.
struct CallbackRegisters {
	rc::Cpu& c;
	const uint32_t esp = c.esp, ebx = c.ebx, esi = c.esi, edi = c.edi, ebp = c.ebp;
	explicit CallbackRegisters(rc::Cpu& cpu) : c(cpu) {}
	~CallbackRegisters() { c.esp = esp, c.ebx = ebx, c.esi = esi, c.edi = edi, c.ebp = ebp; }
};

// The MSVC exception registration chain head (FS:[0]). The vector range
// error leaves its registration in the chain when it throws.
inline proxy_t<gaddr<void>> exception_chain_head(const rc::Cpu& c) {
	return detail::Backing::place<proxy_t<gaddr<void>>>(c.mem, c.fs_base);
}

} // namespace civ3
