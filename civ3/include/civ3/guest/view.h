// Native layout views and field references. Each view holds a Layout pointer.
// CIV3_FIELDS defines named accessors and their order for the state walk.
#pragma once

#include "civ3/guest/hand_written.h"
#include "platform/log.h"
#include "platform/context.h"

#include <array>
#include <bit>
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

template <class V> struct gaddr;
struct Bytes;
struct VtableSlot;
struct NativeTable {
	uint32_t identity;
	const char* label;
	const VtableSlot* methods;
	const int32_t* bases;
	uint32_t count;
};
template <uint32_t Id> inline constinit NativeTable native_table{Id, nullptr, nullptr, nullptr, 0};

namespace detail {

struct Backing {
	template <class X> static uint8_t* pointer(const X& x) {
		if constexpr (requires { x.storage; }) return reinterpret_cast<uint8_t*>(x.storage);
		else return x.pointer_;
	}
	template <class P> static P pointer_to(const void* p) {
		return P(static_cast<uint8_t*>(const_cast<void*>(p)));
	}
	template <class P> static P at_storage(void* pointer) {
		return P(pointer);
	}
	template <class T> static T read(const void* pointer) {
		std::array<std::byte, sizeof(T)> raw;
		std::memcpy(raw.data(), pointer, sizeof(T));
		return std::bit_cast<T>(raw);
	}
	template <class T> static void write(void* pointer, const T& value) {
		std::memcpy(pointer, &value, sizeof(value));
	}
	template <class P, class V, class L, class T> static P field(const V& v, T L::*member) {
		if (!v.storage) platform::fatal("access to a null game object");
		return at_storage<P>(&(v.storage->*member));
	}
};

template <class T> inline constexpr bool is_gaddr_v = false;
// A pointee whose element is a byte, so that byte and element arithmetic agree.
template <class V> concept byte_pointee =
	std::is_void_v<V> || std::is_same_v<std::remove_const_t<V>, char> || std::is_same_v<std::remove_const_t<V>, uint8_t> ||
	std::is_same_v<std::remove_const_t<V>, int8_t>;
template <class V> inline constexpr bool is_gaddr_v<gaddr<V>> = true;

} // namespace detail

// Layout field types: a 32-bit guest pointer to V, and a V in place (V is a
// view, or for gaddr a field type). A gaddr is also how a native function
// (civ3/guest/native.h) takes and returns a guest pointer: gaddr<const char> for a
// string, gaddr<void> for bytes. Like a C pointer, it converts to the
// pointer to const V and to void, is made null from nullptr or a literal 0,
// and is cast with as<U>() (a static_cast through void*); it is never made
// from an integer or given back as one.
template <class V> struct gaddr {
	gaddr() = default;
	// A literal 0 converts too, as a null pointer constant converts to
	// nullptr_t; no other integer does.
	constexpr gaddr(std::nullptr_t) : pointer_(nullptr) {}
	template <class U>
		requires(!std::is_same_v<U, V> &&
		         (std::is_same_v<const U, V> || std::is_same_v<V, void> || std::is_same_v<V, const void>) &&
		         (!std::is_const_v<U> || std::is_const_v<V>))
	constexpr gaddr(gaddr<U> p) : pointer_(p.pointer_) {}
	static constexpr gaddr none() { return gaddr(nullptr); }
	explicit constexpr operator bool() const { return pointer_ != nullptr; }
	friend constexpr bool operator==(gaddr, gaddr) = default;
	// Ordered by address, as C pointers into one object are.
	friend constexpr auto operator<=>(gaddr a, gaddr b) { return a.pointer_ <=> b.pointer_; }
	// The same address as a pointer to a U, as a static_cast of a void* is.
	template <class U> constexpr gaddr<U> as() const { return gaddr<U>(pointer_); }
	// Pointer arithmetic. `+`, `-` and the difference are a byte pointer's
	// only (void, char and the byte types), where an element is a byte;
	// a typed pointer steps by elements with plus(n), so that no byte
	// offset of the original's is read as a count of elements. It wraps as
	// the guest's address arithmetic does.
	friend constexpr gaddr operator+(gaddr p, int32_t n) requires(detail::byte_pointee<V>) { return p.plus(n); }
	friend constexpr gaddr operator-(gaddr p, int32_t n) requires(detail::byte_pointee<V>) { return p.plus(-n); }
	gaddr& operator+=(int32_t n) requires(detail::byte_pointee<V>) { return *this = plus(n); }
	gaddr& operator-=(int32_t n) requires(detail::byte_pointee<V>) { return *this = plus(-n); }
	friend constexpr int32_t operator-(gaddr a, gaddr b) requires(detail::byte_pointee<V>) {
		return static_cast<int32_t>(a.pointer_ - b.pointer_);
	}
	// n elements on (back, for a negative n), as p + n of a C pointer.
	constexpr gaddr plus(int32_t n) const { return n ? gaddr(pointer_ + static_cast<ptrdiff_t>(n) * stride()) : *this; }
	// The elements from b to this, as a - b of C pointers into one array.
	constexpr int32_t elements_since(gaddr b) const {
		return static_cast<int32_t>((pointer_ - b.pointer_) / static_cast<ptrdiff_t>(stride()));
	}

private:
	static constexpr uint32_t stride();
	template <class> friend struct gaddr;
	friend struct detail::Backing;
	constexpr explicit gaddr(uint8_t* p) : pointer_(p) {}
	uint8_t* pointer_;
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
	Vtable() = default;
	constexpr Vtable(std::nullptr_t) : table_(nullptr) {}
	explicit constexpr Vtable(const NativeTable* table) : table_(table) {}
	explicit constexpr operator bool() const { return table_ != nullptr; }
	friend constexpr bool operator==(Vtable, Vtable) = default;
	const NativeTable* table() const { return table_; }

private:
	const NativeTable* table_;
};
using vptr = Vtable;

// ARM's default NaN has the opposite sign to the x87 indefinite. Convert
// at the field boundary so stored bit patterns agree across hosts.
template <class T> T float_value(T value) {
#if defined(__aarch64__) || defined(_M_ARM64)
	if (std::isnan(value)) return -value;
#endif
	return value;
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

	Field(const Field&) = default;
	T get() const {
		T value;
		std::memcpy(&value, storage, sizeof(value));
		if constexpr (std::is_floating_point_v<T>) return float_value(value);
		return value;
	}
	operator T() const { return get(); }
	// The stored word for callers that move it as an integer bit pattern.
	Field<uint32_t> bits() const requires std::is_same_v<T, float> { return detail::Backing::at_storage<Field<uint32_t>>(storage); }
	Field<uint64_t> bits() const requires std::is_same_v<T, double> { return detail::Backing::at_storage<Field<uint64_t>>(storage); }
	// Its place, as &field.
	gaddr<T> ptr() const { return detail::Backing::pointer_to<gaddr<T>>(storage); }
	void set(T value) const {
		if constexpr (std::is_floating_point_v<T>) value = float_value(value);
		std::memcpy(storage, &value, sizeof(value));
	}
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

protected:
	friend struct detail::Backing;
	template <class> friend struct Field;
	// Packed file records can place a scalar between aligned words.
	explicit Field(void* p) : storage(p) {}
	void* storage;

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
// What an untyped pointer points to: nothing to read, so that a
// Ptr<VoidPointee> is declared without a Field<void>.
struct VoidPointee;
template <class V> struct pointee {
	using type = std::conditional_t<std::is_class_v<V>, V, Field<V>>;
};
template <> struct pointee<void> {
	using type = VoidPointee;
};
template <> struct pointee<const void> {
	using type = const VoidPointee;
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

// The layout type of a proxy or a view, as proxy_t's inverse: what a gaddr
// to its place, or a Ptr's address, points to.
template <class P> struct layout_type {
	using type = P;
};
template <class T> struct layout_type<Field<T>> {
	using type = T;
};
template <class V> struct layout_type<Ptr<V>> {
	using type = gaddr<typename layout_type<V>::type>;
};
template <class P, size_t N> struct layout_type<Array<P, N>> {
	using type = typename layout_type<P>::type[N];
};
template <size_t N> struct layout_type<Text<N>> {
	using type = char[N];
};
template <> struct layout_type<VptrField> {
	using type = vptr;
};
template <> struct layout_type<VoidPointee> {
	using type = void;
};
template <> struct layout_type<const VoidPointee> {
	using type = const void;
};

} // namespace detail

template <class P> using layout_t = typename detail::layout_type<P>::type;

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
template <class V> inline constexpr uint32_t elem_size<Ptr<V>> = sizeof(gaddr<V>);
template <class P, size_t N> inline constexpr uint32_t elem_size<Array<P, N>> = N * elem_size<P>;
template <size_t N> inline constexpr uint32_t elem_size<Text<N>> = N;
template <> inline constexpr uint32_t elem_size<VptrField> = sizeof(Vtable);

// What one step of a gaddr<V> moves, in bytes: a byte for void, and else the
// pointee's size (a view's layout, a scalar, or another guest word).
template <class V> constexpr uint32_t gaddr<V>::stride() {
	using T = std::remove_const_t<V>;
	if constexpr (std::is_void_v<T>) return 1;
	else if constexpr (requires { typename T::Layout; }) return detail::view_size<T>();
	else return sizeof(T);
}

// A pointer field. Like a C pointer, *p and p[i] are what it points to (a
// view, or the proxy of a field type), and p-> a view's fields.
template <class V> struct Ptr {
	// The guest pointer it holds, and its own place.
	using pointer = gaddr<layout_t<V>>;

	Ptr(const Ptr&) = default;
	pointer get() const { return detail::Backing::read<pointer>(storage); }
	operator pointer() const { return get(); }
	void set(pointer p) const { detail::Backing::write(storage, p); }
	gaddr<pointer> ptr() const { return detail::Backing::pointer_to<gaddr<pointer>>(storage); }
	explicit operator bool() const { return static_cast<bool>(get()); }
	detail::ref_t<V> operator*() const { return detail::Backing::at_storage<V>(detail::Backing::pointer(get())); }
	detail::ref_t<V> operator->() const { return **this; }
	detail::ref_t<V> operator[](uint32_t i) const {
		return detail::Backing::at_storage<V>(detail::Backing::pointer(get().plus(static_cast<int32_t>(i))));
	}
	Ptr& operator=(const Ptr& o) {
		set(o.get());
		return *this;
	}
	Ptr& operator=(pointer p) {
		set(p);
		return *this;
	}
	Ptr& operator=(std::nullptr_t) {
		set(nullptr);
		return *this;
	}
	// Exchanges the pointers (std::swap would not, as for a Field).
	friend void swap(Ptr a, Ptr b) {
		const pointer v = a.get();
		a.set(b.get());
		b.set(v);
	}
	// Points it at a structure. A field is pointed at by its ptr(): a proxy
	// is a reference, and assigning one would read as copying its value.
	Ptr& operator=(const V& v) requires(!detail::is_proxy<V>::value) {
		set(v);
		return *this;
	}
	void set(const V& v) const requires(!detail::is_proxy<V>::value) { set(v.ptr()); }
	friend bool operator==(const Ptr& p, pointer q) { return p.get() == q; }
	friend bool operator==(const Ptr& p, const Ptr& q) { return p.get() == q.get(); }
	friend bool operator==(const Ptr& p, const V& v) requires(!detail::is_proxy<V>::value) {
		return p.get() == v.ptr();
	}

private:
	friend struct detail::Backing;
	explicit Ptr(void* p) : storage(static_cast<uint8_t*>(p)) {}
	uint8_t* storage;
};

// A vfptr or vbptr field: the Vtable it holds. A vbptr also finds the
// object's virtual bases, at the offsets from it that its vbtable gives, as
// the original's code does through it.
struct VptrField {
	VptrField(const VptrField&) = default;
	Vtable get() const { return detail::Backing::read<Vtable>(storage); }
	operator Vtable() const { return get(); }
	void set(Vtable v) const { detail::Backing::write(storage, v); }
	gaddr<vptr> ptr() const { return detail::Backing::pointer_to<gaddr<vptr>>(storage); }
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
		const NativeTable* table = get().table();
		if (!table || !table->bases || index >= table->count) platform::fatal("missing virtual base %u", index);
		return detail::Backing::at_storage<B>(storage + table->bases[index]);
	}

private:
	friend struct detail::Backing;
	explicit VptrField(void* p) : storage(static_cast<uint8_t*>(p)) {}
	uint8_t* storage;
};

// A fixed array in place. Indices are not checked, as the original's are not;
// a negative one wraps as the guest's address arithmetic does.
template <class P, size_t N> struct Array {
	static constexpr size_t count = N;

	Array(const Array&) = default;
	Array& operator=(const Array&) = delete;
	detail::ref_t<P> operator[](uint32_t i) const { return detail::Backing::at_storage<P>(storage + static_cast<ptrdiff_t>(static_cast<int32_t>(i)) * elem_size<P>); }
	// Its first element's place, as a C array decays.
	gaddr<layout_t<P>> ptr() const { return detail::Backing::pointer_to<gaddr<layout_t<P>>>(storage); }

private:
	friend struct detail::Backing;
	explicit Array(void* p) : storage(static_cast<uint8_t*>(p)) {}
	uint8_t* storage;
};

// A string in place, of at most N bytes: up to its NUL, or all N without one.
template <size_t N> struct Text {
	static constexpr size_t count = N;

	Text(const Text&) = default;
	std::string_view get() const {
		const char* p = chars();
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
	Array<Field<uint8_t>, N> bytes() const { return detail::Backing::at_storage<Array<Field<uint8_t>, N>>(storage); }
	// Its first character's place, the C string to pass on.
	gaddr<char> ptr() const { return detail::Backing::pointer_to<gaddr<char>>(storage); }

private:
	friend struct detail::Backing;
	explicit Text(void* p) : storage(static_cast<uint8_t*>(p)) {}
	uint8_t* storage;
	char* chars() const { return reinterpret_cast<char*>(storage); }
	// Up to `max` bytes of s, to its NUL if it has one, and NULs to `max`, as
	// strncpy; s can be this text's own.
	void copy(std::string_view s, size_t max) const {
		s = s.substr(0, s.find('\0'));
		const size_t n = s.size() < max ? s.size() : max;
		if (n) std::memmove(storage, s.data(), n);
		std::memset(storage + n, 0, max - n);
	}
};

// The base of a structure's view: `struct City : View<City, CityLayout>`,
// with `using View::View;` and a CIV3_FIELD per field.
template <class Derived, class L> struct View {
	static_assert(std::is_standard_layout_v<L> && std::is_trivially_copyable_v<L>,
	              "a layout is a plain struct, so that offsetof is defined on it");

	using Layout = L;
	L& native() const { return *storage; }

	// The structure a guest pointer points to, as *p.
	View(const rc::Cpu&, gaddr<Derived> p) : View(static_cast<void*>(detail::Backing::pointer(p))) {}
	template <std::same_as<gaddr<const Derived>> P>
	View(const rc::Cpu&, P p) : View(static_cast<void*>(detail::Backing::pointer(p))) {}
	static Derived none(const rc::Cpu&) { return detail::Backing::at_storage<Derived>(nullptr); }
	gaddr<Derived> ptr() const { return detail::Backing::pointer_to<gaddr<Derived>>(storage); }
	explicit operator bool() const { return storage != nullptr; }
	friend bool operator==(const View& a, const View& b) { return a.storage == b.storage; }
	// Whether p points to this structure, as a pointer compares with &object.
	friend bool operator==(const View& a, gaddr<Derived> p) { return detail::Backing::pointer(a) == detail::Backing::pointer(p); }
	// The same place as a U, as a reinterpret_cast of the pointer is: a
	// structure that begins with another, or a class's base in a flat layout.
	template <class U> U as() const { return detail::Backing::at_storage<U>(storage); }
	// The U at byte `offset` of this structure, a part that no field names
	// (a class's base or a member found by a computed offset).
	template <class U> U member_at(uint32_t offset) const { return detail::Backing::at_storage<U>(reinterpret_cast<uint8_t*>(storage) + offset); }
	// What a pointer read from this structure points to, as a U.
	template <class U, class P> U at_address(gaddr<P> p) const {
		return detail::Backing::at_storage<U>(detail::Backing::pointer(p));
	}
	// MSVC places a construction displacement immediately before a virtual
	// base. Its adjusting thunks subtract it before calling the method.
	Field<intptr_t> vtordisp() const {
		return detail::Backing::at_storage<Field<intptr_t>>(reinterpret_cast<uint8_t*>(storage) - sizeof(intptr_t));
	}
	Derived adjusted_this() const {
		return detail::Backing::at_storage<Derived>(reinterpret_cast<uint8_t*>(storage) - vtordisp().get());
	}

	// So that a Ptr's -> reaches the fields.
	const Derived* operator->() const { return static_cast<const Derived*>(this); }

private:
	friend struct detail::Backing;
	explicit View(void* p) : storage(static_cast<L*>(p)) {}
	L* storage;
};

// MSVC places a construction displacement immediately before a virtual base
// whose thunks adjust the receiver during construction and destruction.
template <class Base> void set_vtordisp(Base base, uint32_t displacement) {
	base.vtordisp().set(static_cast<int32_t>(displacement));
}

// x as a U: the structure or field that x refers to (a view or a proxy), or
// that a guest pointer x points to, reinterpreted as U, as a reinterpret_cast
// of its pointer is.
template <class U, class X> U cast(const rc::Cpu&, const X& x) {
	return detail::Backing::at_storage<U>(detail::Backing::pointer(x));
}
template <class U, class X> requires(!detail::is_gaddr_v<X>) U cast(const X& x) {
	return detail::Backing::at_storage<U>(detail::Backing::pointer(x));
}

// The structure whose field at byte `offset` x is (offsetof(OuterLayout,
// field)), as the original subtracts the field's offset from its pointer:
// an embedded part's owner, or a class from its base in a flat layout.
template <class Outer, class X> Outer containing(const X& x, uint32_t offset) {
	return detail::Backing::at_storage<Outer>(detail::Backing::pointer(x) - offset);
}

// Whether two views, proxies or pointers refer to the same place, whatever
// their types: a structure and its first member, or a base and its class.
template <class A, class B> bool same_place(const A& a, const B& b) {
	return detail::Backing::pointer(a) == detail::Backing::pointer(b);
}

} // namespace civ3

// The accessor of the layout field `name`, in a view's body.
#define CIV3_CONTROL_ACCESSOR(name) auto name() const { return control().name(); }

#define CIV3_FIELD(name)                                                                              \
	::civ3::detail::ref_t<::civ3::proxy_t<decltype(Layout::name)>> name() const {                       \
		return ::civ3::detail::Backing::field<::civ3::proxy_t<decltype(Layout::name)>>(                 \
			*this, &Layout::name);                                      \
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
