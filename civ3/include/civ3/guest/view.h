// Typed views of the game's structures in guest memory (docs/ARCHITECTURE.md,
// "Typed views of game structures").
//
// A view is a handle on a structure in guest memory, a guest address and the
// memory it is in, so hand-written code works with `map.width()` instead of
// `rc::rd32(c.mem, map + 0x168)`, and runs in the tester as in the game. Views
// compare and copy like pointers. A field is a member function that returns a
// proxy, which reads and writes guest memory through rc/guest.h's accessors,
// bytewise little-endian with no unaligned host access, and the x87 model's
// floats; assigning one proxy to another assigns the value and never rebinds.
//
// Each structure is declared once, as a plain `Layout` struct of the
// original's layout, whose offsets and size are checked with static_asserts.
// No code reads memory through it. It is what the view's accessors are
// derived from, the type to cast to in a debugger, and the structure itself
// once the game's state leaves guest memory (#440):
//
//   struct MapLayout {
//       uint8_t pad0[0x154];
//       int32_t height;                       // 0x154
//       gaddr<gaddr<Tile>> tiles;             // a Tile*[]
//   };
//   static_assert(offsetof(MapLayout, height) == 0x154);
//   struct Map : View<Map, MapLayout> {
//       using View::View;
//       CIV3_FIELDS(height, tiles)
//   };
//
//   const int32_t h = map.height();           // or map.height().get()
//   map.height() += 1;
//   if (map.tiles()) tile = map.tiles()[i];   // a Ptr<Tile>
//
// Field types in a layout, and the proxies their accessors return:
//   integers, enums, float, double   Field<T>: get(), set(), conversion to T,
//                                    and for integers += -= *= &= |= ^= ++ --
//   gaddr<V>, a 32-bit guest pointer Ptr<V>: * -> [] like a pointer, get() for
//                                    the address, assignment from a view
//   embed<V>, a structure in place   the view V
//   T[N]                             Array<P, N>: [] gives the element's proxy
//   char[N]                          Text<N>: std::string_view, set()
//   vptr, a vfptr or a vbptr         VptrField: get() and = of a Vtable, and
//                                    a vbptr's virtual_base<V>(entry)
//   Code<Sig, C>, a function pointer CodeField (civ3/guest/code.h): get(),
//                                    = of a Code, and a call
// V is the view of the structure pointed to, or a field type (gaddr<int32_t>
// gives a Ptr<Field<int32_t>>). A Layout is a plain struct of these, with
// explicit padding, and it declares a C++ class flat, as MSVC laid it out:
// the vfptr and any vbptr are fields (vptr, or uint32_t in the layouts not
// yet moved to it), never C++ inheritance.
//
// Never deduce `auto` from a field: `auto h = map.height();` holds a proxy, a
// reference into guest memory, not the value, and would change meaning when
// the views become real structs. Write the type, or use get(), which is also
// what varargs (printf), template deduction (std::min) and `T&` parameters
// need. Nor use std::swap or the standard algorithms on proxies, which copy
// through temporaries that would be proxies too; swap(a, b) exchanges the
// values. A layout embeds a partial one (below) only as its last field.
#pragma once

#include "civ3/guest/hand_written.h"

#include <concepts>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <initializer_list>
#include <string_view>
#include <type_traits>

namespace civ3 {

// A four-character code as the game keeps one: the first character in the
// low byte, as mmioStringToFOURCC makes it and as it is in the files.
consteval uint32_t fourcc(const char (&s)[5]) {
	return static_cast<uint8_t>(s[0]) | static_cast<uint8_t>(s[1]) << 8 | static_cast<uint8_t>(s[2]) << 16 |
	       static_cast<uint32_t>(static_cast<uint8_t>(s[3])) << 24;
}

// mmioStringToFOURCCA pads short strings with spaces and can fold ASCII case.
constexpr uint32_t record_code(const uint8_t* text, bool uppercase) {
	uint32_t result = 0;
	for (unsigned i = 0; i < 4; ++i) {
		uint8_t ch = *text ? *text++ : ' ';
		if (uppercase && ch >= 'a' && ch <= 'z') ch -= 'a' - 'A';
		result |= uint32_t{ch} << (8 * i);
	}
	return result;
}

// Layout field types: a 32-bit guest pointer to V, and a V in place (V is a
// view, or for gaddr a field type). A gaddr is also how a native function
// (civ3/guest/native.h) takes and returns a guest pointer: gaddr<const char> for a
// string, gaddr<void> for bytes, from the address.
template <class V> struct gaddr {
	uint32_t addr;

	gaddr() = default;
	constexpr gaddr(uint32_t a) : addr(a) {}
	// Templated so integer literal `0` keeps converting via uint32_t without
	// ambiguity, while `nullptr` constructs a null guest pointer.
	template <std::same_as<std::nullptr_t> Null> constexpr gaddr(Null) : addr(0) {}
	static constexpr gaddr none() { return gaddr(0u); }
	explicit constexpr operator bool() const { return addr != 0; }
	friend constexpr bool operator==(gaddr, gaddr) = default;
	// The same address as a pointer to a U, as a static_cast of a void* is.
	template <class U> constexpr gaddr<U> as() const { return gaddr<U>(addr); }
};
template <class V> struct embed {
	typename V::Layout value;
};

// A vtable or vbtable of the image, as an object's vfptr or vbptr holds it:
// what a constructor installs, and what code compares to tell an object's
// class. CIV3_VTABLE(name) (civ3/guest/override.h) gives one of
// civ3/overrides.toml's [globals] by its name, JGL_VTABLE(name) one of
// jgl.dll's, so that code names the class's table, not its address.
struct Vtable {
	uint32_t addr;
	friend constexpr bool operator==(Vtable, Vtable) = default;
};
// Layout field type: a vfptr or a vbptr, which a VptrField reads and writes.
struct vptr {
	uint32_t addr;
};

// A field's value in guest memory. Floats and doubles are loaded and stored
// as the x87 model's (rc::rdf32), as the recompiled code's fld and fst do.
template <class T> T load(const uint8_t* mem, uint32_t a) {
	if constexpr (std::is_same_v<T, float>) return rc::rdf32(mem, a);
	else if constexpr (std::is_same_v<T, double>) return rc::rdf64(mem, a);
	else return rc::rdT<T>(mem, a);
}
template <class T> void store(uint8_t* mem, uint32_t a, T v) {
	if constexpr (std::is_same_v<T, float>) rc::wrf32(mem, a, v);
	else if constexpr (std::is_same_v<T, double>) rc::wrf64(mem, a, v);
	else rc::wrT<T>(mem, a, v);
}

// A scalar field: a reference to a T in guest memory.
template <class T> struct Field {
	static_assert(!std::is_same_v<T, char>, "use int8_t: MSVC's char is signed, Linux ARM64's is not");
	static_assert(!std::is_same_v<T, bool>, "use uint8_t, which keeps the byte the original stores");
	// Layouts use the fixed-width types: MSVC's long is 4 bytes, an LP64
	// host's 8, but int64_t is long there, so only wchar_t can be refused.
	static_assert(!std::is_same_v<T, wchar_t>, "use uint16_t: MSVC's wchar_t is 2 bytes, the host's 4");
	static_assert(std::is_integral_v<T> || std::is_enum_v<T> || std::is_same_v<T, float> ||
	              std::is_same_v<T, double>, "a field is an integer, an enum, a float or a double (MSVC's long "
	                                         "double is a double)");

	uint8_t* mem;
	uint32_t addr;

	Field(uint8_t* m, uint32_t a) : mem(m), addr(a) {}
	Field(const Field&) = default;
	T get() const { return load<T>(mem, addr); }
	operator T() const { return get(); }
	// The stored word for callers that move it as an integer bit pattern.
	Field<uint32_t> bits() const requires std::is_same_v<T, float> { return {mem, addr}; }
	void set(T v) const { store<T>(mem, addr, v); }
	Field& operator=(T v) {
		set(v);
		return *this;
	}
	Field& operator=(const Field& o) { return *this = o.get(); }
	// Exchanges the values. std::swap would not: its temporary is a proxy,
	// which refers to the first field rather than holding its value.
	friend void swap(Field a, Field b) {
		const T v = a.get();
		a = b.get();
		b = v;
	}

	// Integer arithmetic wraps, as the original's does: it is done unsigned,
	// where neither overflow nor the promotion of narrow types is undefined.
	// Division and shifts are left to the caller, who decides what a zero
	// divisor or a large count does. Floats have no arithmetic here, as the
	// original's goes through the x87 and its precision control.
	Field& operator+=(T v) requires std::is_integral_v<T> { return *this = wrap(wide(get()) + wide(v)); }
	Field& operator-=(T v) requires std::is_integral_v<T> { return *this = wrap(wide(get()) - wide(v)); }
	Field& operator*=(T v) requires std::is_integral_v<T> { return *this = wrap(wide(get()) * wide(v)); }
	Field& operator&=(T v) requires std::is_integral_v<T> { return *this = wrap(wide(get()) & wide(v)); }
	Field& operator|=(T v) requires std::is_integral_v<T> { return *this = wrap(wide(get()) | wide(v)); }
	Field& operator^=(T v) requires std::is_integral_v<T> { return *this = wrap(wide(get()) ^ wide(v)); }
	Field& operator++() requires std::is_integral_v<T> { return *this += 1; }
	Field& operator--() requires std::is_integral_v<T> { return *this -= 1; }
	T operator++(int) requires std::is_integral_v<T> {
		const T old = get();
		++*this;
		return old;
	}
	T operator--(int) requires std::is_integral_v<T> {
		const T old = get();
		--*this;
		return old;
	}

private:
	using Wide = std::conditional_t<(sizeof(T) > 4), uint64_t, uint32_t>;
	static Wide wide(T v) { return static_cast<Wide>(v); }
	static T wrap(Wide v) { return static_cast<T>(v); }
};

template <class V> struct Ptr;
template <class P, size_t N> struct Array;
template <size_t N> struct Text;
struct VptrField;

namespace detail {

template <class T> struct is_proxy : std::false_type {};
template <class T> struct is_proxy<Field<T>> : std::true_type {};
template <class V> struct is_proxy<Ptr<V>> : std::true_type {};
template <class P, size_t N> struct is_proxy<Array<P, N>> : std::true_type {};
template <size_t N> struct is_proxy<Text<N>> : std::true_type {};
template <> struct is_proxy<VptrField> : std::true_type {};

// What an accessor returns for P: a view is const, so that assigning to the
// one a field returns (`city.rect() = r`, which would rebind a temporary
// handle and change nothing) does not compile. Proxies assign the value.
// is_proxy needs no complete type, so a pointer to an opaque structure (a
// view only declared) can be declared, and its address read.
template <class P> using ref_t = std::conditional_t<is_proxy<P>::value, P, const P>;

template <class T> struct proxy {
	using type = Field<T>;
};
template <class V> struct pointee {
	using type = std::conditional_t<std::is_class_v<V>, V, Field<V>>;
};
template <class V> struct pointee<gaddr<V>> {
	using type = Ptr<typename pointee<V>::type>;
};
template <class V> struct proxy<gaddr<V>> {
	using type = Ptr<typename pointee<V>::type>;
};
template <class V> struct proxy<embed<V>> {
	using type = V;
};
template <class T, size_t N> struct proxy<T[N]> {
	using type = Array<typename proxy<T>::type, N>;
};
template <size_t N> struct proxy<char[N]> {
	using type = Text<N>;
};
template <> struct proxy<vptr> {
	using type = VptrField;
};

} // namespace detail

// The proxy (or view) for a layout field of type T.
template <class T> using proxy_t = typename detail::proxy<T>::type;

namespace detail {

// A layout that declares a structure only up to its last known field says so
// (`static constexpr bool partial = true;`): its size is not the structure's,
// so it cannot step through an array of them.
template <class V> consteval uint32_t view_size() {
	if constexpr (requires { V::Layout::partial; })
		static_assert(!V::Layout::partial, "the layout is partial: its size is not the structure's");
	return sizeof(typename V::Layout);
}

} // namespace detail

// The bytes an element takes in an array, or a pointee in pointer arithmetic.
// Only needed where an index is taken, so the pointee of a Ptr can be opaque.
template <class P> inline constexpr uint32_t elem_size = detail::view_size<P>();
template <class T> inline constexpr uint32_t elem_size<Field<T>> = sizeof(T);
template <class V> inline constexpr uint32_t elem_size<Ptr<V>> = 4;
template <class P, size_t N> inline constexpr uint32_t elem_size<Array<P, N>> = N * elem_size<P>;
template <size_t N> inline constexpr uint32_t elem_size<Text<N>> = N;
template <> inline constexpr uint32_t elem_size<VptrField> = 4;

// A pointer field. Like a C pointer, *p and p[i] are what it points to (a
// view, or the proxy of a field type), and p-> a view's fields.
template <class V> struct Ptr {
	uint8_t* mem;
	uint32_t addr;

	Ptr(uint8_t* m, uint32_t a) : mem(m), addr(a) {}
	Ptr(const Ptr&) = default;
	// The guest address it holds.
	uint32_t get() const { return rc::rd32(mem, addr); }
	void set(uint32_t a) const { rc::wr32(mem, addr, a); }
	explicit operator bool() const { return get() != 0; }
	detail::ref_t<V> operator*() const { return V(mem, get()); }
	detail::ref_t<V> operator->() const { return **this; }
	detail::ref_t<V> operator[](uint32_t i) const { return V(mem, get() + i * elem_size<V>); }
	Ptr& operator=(const Ptr& o) {
		set(o.get());
		return *this;
	}
	Ptr& operator=(std::nullptr_t) {
		set(0);
		return *this;
	}
	// Exchanges the addresses (std::swap would not, as for a Field).
	friend void swap(Ptr a, Ptr b) {
		const uint32_t v = a.get();
		a.set(b.get());
		b.set(v);
	}
	// Points it at a structure. A field's address is set(field.addr): a proxy
	// is a reference, and assigning one would read as copying its value.
	Ptr& operator=(const V& v) requires(!detail::is_proxy<V>::value) {
		set(v.addr);
		return *this;
	}
};

// A vfptr or vbptr field: the Vtable it holds. A vbptr also finds the
// object's virtual bases, at the offsets from it that its vbtable gives, as
// the original's code does through it.
struct VptrField {
	uint8_t* mem;
	uint32_t addr;

	VptrField(uint8_t* m, uint32_t a) : mem(m), addr(a) {}
	VptrField(const VptrField&) = default;
	Vtable get() const { return {rc::rd32(mem, addr)}; }
	operator Vtable() const { return get(); }
	void set(Vtable v) const { rc::wr32(mem, addr, v.addr); }
	VptrField& operator=(Vtable v) {
		set(v);
		return *this;
	}
	VptrField& operator=(const VptrField& o) {
		set(o.get());
		return *this;
	}
	friend bool operator==(const VptrField& f, Vtable v) { return f.get() == v; }
	// The virtual base at the offset from this vbptr that entry `index` of its
	// vbtable gives (entry 0 is the vbptr's own offset back to the vfptr).
	template <class B> B virtual_base(uint32_t index) const {
		return B(mem, addr + rc::rd32(mem, rc::rd32(mem, addr) + 4 * index));
	}
};

// A fixed array in place. Indices are not checked, as the original's are not;
// a negative one wraps as the guest's address arithmetic does.
template <class P, size_t N> struct Array {
	static constexpr size_t count = N;

	uint8_t* mem;
	uint32_t addr;

	Array(uint8_t* m, uint32_t a) : mem(m), addr(a) {}
	Array(const Array&) = default;
	Array& operator=(const Array&) = delete;
	detail::ref_t<P> operator[](uint32_t i) const { return P(mem, addr + i * elem_size<P>); }
};

// A string in place, of at most N bytes: up to its NUL, or all N without one.
template <size_t N> struct Text {
	static constexpr size_t count = N;

	uint8_t* mem;
	uint32_t addr;

	Text(uint8_t* m, uint32_t a) : mem(m), addr(a) {}
	Text(const Text&) = default;
	std::string_view get() const {
		const char* p = ptr();
		const void* end = std::memchr(p, 0, N);
		return {p, end ? static_cast<size_t>(static_cast<const char*>(end) - p) : N};
	}
	operator std::string_view() const { return get(); }
	// As the original's `strncpy(field, s, N - 1); field[N - 1] = 0;`, as it
	// sets the rules' names: at most N - 1 bytes, and NULs to the end.
	void set(std::string_view s) const {
		static_assert(N > 0);
		copy(s, N - 1);
		bytes()[N - 1] = 0;
	}
	// As a plain strncpy(field, s, n), where the original has one: a string of
	// n bytes or more is left without its NUL, and the bytes past n as they
	// are.
	template <size_t M = N> void strncpy(std::string_view s) const {
		static_assert(M <= N);
		copy(s, M);
	}
	Text& operator=(std::string_view s) {
		set(s);
		return *this;
	}
	Text& operator=(const Text&) = delete;
	Array<Field<uint8_t>, N> bytes() const { return {mem, addr}; }

private:
	char* ptr() const { return reinterpret_cast<char*>(mem + addr); }
	// Up to `max` bytes of s, to its NUL if it has one, and NULs to `max`, as
	// strncpy; s can be this text's own.
	void copy(std::string_view s, size_t max) const {
		s = s.substr(0, s.find('\0'));
		const size_t n = s.size() < max ? s.size() : max;
		guest_copy(mem, addr, s.data(), n);
		guest_fill(mem, addr + static_cast<uint32_t>(n), 0, max - n);
	}
};

// The base of a structure's view: `struct City : View<City, CityLayout>`,
// with `using View::View;` and a CIV3_FIELD per field.
template <class Derived, class L> struct View {
	static_assert(std::is_standard_layout_v<L> && std::is_trivially_copyable_v<L>,
	              "a layout is a plain struct, so that offsetof is defined on it");

	using Layout = L;

	uint8_t* mem;
	uint32_t addr;

	View(uint8_t* m, uint32_t a) : mem(m), addr(a) {}
	View(const rc::Cpu& c, uint32_t a) : mem(c.mem), addr(a) {}
	static Derived none(const rc::Cpu& c) { return Derived(c.mem, 0); }
	gaddr<Derived> ptr() const { return gaddr<Derived>(addr); }
	explicit operator bool() const { return addr != 0; }
	friend bool operator==(const View& a, const View& b) { return a.addr == b.addr && a.mem == b.mem; }
	// MSVC places a construction displacement immediately before a virtual
	// base. Its adjusting thunks subtract it before calling the method.
	Field<int32_t> vtordisp() const { return {mem, addr - uint32_t{sizeof(uint32_t)}}; }
	Derived adjusted_this() const { return {mem, addr - static_cast<uint32_t>(vtordisp().get())}; }

	// Another view in the same memory, at an address read from this view.
	template <class V> V at_address(uint32_t a) const { return V(mem, a); }

	// So that a Ptr's -> reaches the fields.
	const Derived* operator->() const { return static_cast<const Derived*>(this); }

	// A virtual call on this object: the method at byte offset `slot` of its
	// vtable (the vfptr at offset 0), as civ3::call_virtual.
	uint32_t call_virtual(rc::Cpu& c, uint32_t slot, std::initializer_list<uint32_t> args = {}) const {
		return ::civ3::call_virtual(c, addr, slot, args);
	}
};

// MSVC places a construction displacement immediately before a virtual base
// whose thunks adjust the receiver during construction and destruction.
template <class Base> void set_vtordisp(Base base, uint32_t displacement) {
	rc::wr32(base.mem, base.addr - sizeof(uint32_t), displacement);
}

} // namespace civ3

// The accessor of the layout field `name`, in a view's body.
#define CIV3_FIELD(name)                                                                \
	::civ3::detail::ref_t<::civ3::proxy_t<decltype(Layout::name)>> name() const {         \
		return {this->mem, this->addr + static_cast<uint32_t>(offsetof(Layout, name))}; \
	}

// The accessors of all of a view's layout fields (its padding has none), and
// for_each_field(f), which calls f(name, accessor's result) for each in their
// order: what walks a structure by its fields (civ3/state/value_hash.cpp).
// for_each_layout_field(f) calls f(std::type_identity<T>, name, offset) for
// each at compile time, with the field's layout type and offset: what checks
// a structure's fields without an object (civ3/engine/dataio.h's saved
// ranges). A view lists its fields in one CIV3_FIELDS, in the layout's order.
#define CIV3_FIELDS(...)                                                    \
	CIV3_FOR_EACH(CIV3_FIELD, __VA_ARGS__)                                  \
	template <class F> void for_each_field(F&& f) const {                  \
		CIV3_FOR_EACH(CIV3_VISIT_FIELD, __VA_ARGS__)                        \
	}                                                                       \
	template <class F> static constexpr void for_each_layout_field(F&& f) { \
		CIV3_FOR_EACH(CIV3_VISIT_LAYOUT_FIELD, __VA_ARGS__)                 \
	}
#define CIV3_VISIT_FIELD(name) f(#name, name());
#define CIV3_VISIT_LAYOUT_FIELD(name)                                        \
	f(std::type_identity<decltype(Layout::name)>{}, std::string_view(#name), \
	  static_cast<uint32_t>(offsetof(Layout, name)));

// m(x) for each argument, for up to 256 of them.
#define CIV3_FOR_EACH(m, ...) __VA_OPT__(CIV3_EXPAND(CIV3_FOR_EACH_1(m, __VA_ARGS__)))
#define CIV3_FOR_EACH_1(m, x, ...) m(x) __VA_OPT__(CIV3_FOR_EACH_AGAIN CIV3_PARENS(m, __VA_ARGS__))
#define CIV3_FOR_EACH_AGAIN() CIV3_FOR_EACH_1
#define CIV3_PARENS ()
#define CIV3_EXPAND(...) CIV3_EXPAND4(CIV3_EXPAND4(CIV3_EXPAND4(CIV3_EXPAND4(__VA_ARGS__))))
#define CIV3_EXPAND4(...) CIV3_EXPAND3(CIV3_EXPAND3(CIV3_EXPAND3(CIV3_EXPAND3(__VA_ARGS__))))
#define CIV3_EXPAND3(...) CIV3_EXPAND2(CIV3_EXPAND2(CIV3_EXPAND2(CIV3_EXPAND2(__VA_ARGS__))))
#define CIV3_EXPAND2(...) CIV3_EXPAND1(CIV3_EXPAND1(CIV3_EXPAND1(CIV3_EXPAND1(__VA_ARGS__))))
#define CIV3_EXPAND1(...) __VA_ARGS__
