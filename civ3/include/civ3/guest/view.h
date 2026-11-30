// Native layout views and field references. Each view holds a Layout pointer.
// CIV3_VIEW_FIELDS defines named accessors and their order for the state walk.
#pragma once

#include "civ3/float.h"
#include "civ3/guest/hand_written.h"
#include "platform/log.h"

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

struct RawStorage {
	void* pointer;
};

// A game structure that is an ordinary class, listed by CIV3_FIELDS.
template <class X> concept plain_class = requires { typename X::civ3_fields; };

struct Backing {
	template <class X> static uint8_t* pointer(const X& x) {
		if constexpr (std::is_pointer_v<X>) return reinterpret_cast<uint8_t*>(const_cast<std::remove_cv_t<std::remove_pointer_t<X>>*>(x));
		else if constexpr (requires { x.storage; }) return reinterpret_cast<uint8_t*>(x.storage);
		else if constexpr (requires { x.pointer_; }) return x.pointer_;
		else return reinterpret_cast<uint8_t*>(const_cast<X*>(&x));
	}
	template <class P> static P pointer_to(const void* p) {
		return P(static_cast<uint8_t*>(const_cast<void*>(p)));
	}
	template <class P> static P at_storage(void* pointer) {
		if constexpr (std::is_reference_v<P>) return *static_cast<std::remove_reference_t<P>*>(pointer);
		else if constexpr (std::is_pointer_v<P>) return static_cast<P>(pointer);
		else if constexpr (requires { typename P::Layout; }) return P(RawStorage{pointer});
		else return P(pointer);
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

// Typed pointer wrapper for layout fields and native callbacks; converts to const/void
// and casts via as<U>() without integer conversions.
template <class V> struct gaddr {
	gaddr() = default;
	constexpr gaddr(std::nullptr_t) : pointer_(nullptr) {}
	template <class U>
		requires(!std::is_same_v<U, V> &&
		         (std::is_same_v<const U, V> || std::is_same_v<V, void> || std::is_same_v<V, const void>) &&
		         (!std::is_const_v<U> || std::is_const_v<V>))
	constexpr gaddr(gaddr<U> p) : pointer_(p.pointer_) {}
	// A host pointer, as converted classes hold them.
	template <class U> requires std::is_convertible_v<U*, V*>
	gaddr(U* p) : pointer_(reinterpret_cast<uint8_t*>(const_cast<std::remove_cv_t<U>*>(p))) {}
	static constexpr gaddr none() { return gaddr(nullptr); }
	template <class U> explicit operator U*() const { return reinterpret_cast<U*>(pointer_); }
	explicit constexpr operator bool() const { return pointer_ != nullptr; }
	friend constexpr bool operator==(gaddr, gaddr) = default;
	friend constexpr auto operator<=>(gaddr a, gaddr b) { return a.pointer_ <=> b.pointer_; }
	template <class U> constexpr gaddr<U> as() const { return gaddr<U>(pointer_); }
	// A pointer to a view, held by an ordinary class, reaches it as a view.
	template <class W = V> requires requires { typename W::Layout; } auto operator*() const {
		return detail::Backing::at_storage<std::remove_const_t<W>>(pointer_);
	}
	template <class W = V> requires requires { typename W::Layout; } auto operator->() const { return **this; }
	// What a host pointer reaches: the element itself (not text, whose char
	// differs in sign between hosts).
	template <class W = V> requires(!std::is_void_v<W> && !requires { typename W::Layout; } &&
	                                !std::is_same_v<std::remove_const_t<W>, char>)
	W& operator*() const { return *reinterpret_cast<W*>(pointer_); }
	template <class W = V> requires(!std::is_void_v<W> && !requires { typename W::Layout; } &&
	                                !std::is_same_v<std::remove_const_t<W>, char>)
	W& operator[](int32_t i) const { return reinterpret_cast<W*>(pointer_)[i]; }
	// Byte pointers support +/-; typed pointers step by element via plus(n).
	friend constexpr gaddr operator+(gaddr p, int32_t n) requires(detail::byte_pointee<V>) { return p.plus(n); }
	friend constexpr gaddr operator-(gaddr p, int32_t n) requires(detail::byte_pointee<V>) { return p.plus(-n); }
	gaddr& operator+=(int32_t n) requires(detail::byte_pointee<V>) { return *this = plus(n); }
	gaddr& operator-=(int32_t n) requires(detail::byte_pointee<V>) { return *this = plus(-n); }
	friend constexpr int32_t operator-(gaddr a, gaddr b) requires(detail::byte_pointee<V>) {
		return static_cast<int32_t>(a.pointer_ - b.pointer_);
	}
	constexpr gaddr plus(int32_t n) const { return n ? gaddr(pointer_ + static_cast<ptrdiff_t>(n) * stride()) : *this; }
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

// Native vtable or vbtable pointer stored in an object's vfptr/vbptr.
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


template <class T> struct Field {
	static_assert(!std::is_same_v<T, char>, "use int8_t: MSVC's char is signed, Linux ARM64's is not");
	static_assert(!std::is_same_v<T, bool>, "use uint8_t, which keeps the byte the original stores");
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
	Field<uint32_t> bits() const requires std::is_same_v<T, float> { return detail::Backing::at_storage<Field<uint32_t>>(storage); }
	Field<uint64_t> bits() const requires std::is_same_v<T, double> { return detail::Backing::at_storage<Field<uint64_t>>(storage); }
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
	// Save the value before assigning: a proxy temporary would alias the first field.
	friend void swap(Field a, Field b) {
		const T v = a.get();
		a = b.get();
		b = v;
	}

	// Wrapping integer arithmetic matching original two's-complement behavior.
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
template <size_t N> struct FixedString;
struct VptrField;

namespace detail {

template <class T> struct is_proxy : std::false_type {};
template <class T> struct is_proxy<Field<T>> : std::true_type {};
template <class V> struct is_proxy<Ptr<V>> : std::true_type {};
template <class P, size_t N> struct is_proxy<Array<P, N>> : std::true_type {};
template <class T> struct is_proxy<T&> : std::true_type {};
template <> struct is_proxy<VptrField> : std::true_type {};

// Return views as const to prevent rebinding temporary handles; proxies remain assignable.
template <class P> using ref_t = std::conditional_t<is_proxy<P>::value, P, const P>;

// A class's field is the member itself, a pointer's the pointer member.
template <class T> struct proxy {
	using type = std::conditional_t<std::is_class_v<T>, T&, Field<T>>;
};
template <class T> struct proxy<T*> {
	using type = T*&;
};
// Tag type for untyped pointers (Ptr<VoidPointee>) without instantiating Field<void>.
struct VoidPointee;
template <class V> struct pointee {
	using type = std::conditional_t<std::is_class_v<V>, V, Field<V>>;
};
template <size_t N> struct pointee<FixedString<N>> {
	using type = FixedString<N>&;
};
// Text pointers: char is no field type (its signedness differs between hosts).
struct CharPointee;
template <> struct pointee<char> {
	using type = CharPointee;
};
template <> struct pointee<const char> {
	using type = const CharPointee;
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
	using type = gaddr<V>&;
};
template <class V> struct proxy<embed<V>> {
	using type = V;
};
template <class T> inline constexpr bool is_fixed_string = false;
template <size_t N> inline constexpr bool is_fixed_string<FixedString<N>> = true;
// An array of classes or pointers is the array member itself.
template <class T, size_t N> struct proxy<T[N]> {
	using type = std::conditional_t<std::is_reference_v<typename proxy<T>::type>, T (&)[N],
	                                Array<typename proxy<T>::type, N>>;
};
template <size_t N> struct proxy<FixedString<N>> {
	using type = FixedString<N>&;
};
template <> struct proxy<vptr> {
	using type = vptr&;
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
template <class T> struct layout_type<T&> {
	using type = T;
};
template <> struct layout_type<VptrField> {
	using type = vptr;
};
template <> struct layout_type<CharPointee> {
	using type = char;
};
template <> struct layout_type<const CharPointee> {
	using type = const char;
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

template <class T> struct global_storage {
	using type = T;
};
template <class T> requires requires { typename T::Layout; } struct global_storage<T> {
	using type = typename T::Layout;
};

} // namespace detail

// The storage of a game structure: a view's layout, or the class itself.
template <class T> using storage_t = typename detail::global_storage<T>::type;

namespace detail {

// Partial layouts (Layout::partial == true) cannot be indexed or stepped.
template <class V> consteval uint32_t view_size() {
	if constexpr (requires { V::Layout::partial; })
		static_assert(!V::Layout::partial, "the layout is partial: its size is not the structure's");
	if constexpr (requires { typename V::Layout; }) return sizeof(typename V::Layout);
	else return sizeof(V);
}

} // namespace detail

template <class P> inline constexpr uint32_t elem_size = detail::view_size<P>();
template <class T> inline constexpr uint32_t elem_size<Field<T>> = sizeof(T);
template <class V> inline constexpr uint32_t elem_size<Ptr<V>> = sizeof(gaddr<V>);
template <class P, size_t N> inline constexpr uint32_t elem_size<Array<P, N>> = N * elem_size<P>;
template <class T> inline constexpr uint32_t elem_size<T&> = sizeof(T);
template <size_t N> inline constexpr uint32_t elem_size<FixedString<N>> = N;
template <> inline constexpr uint32_t elem_size<VptrField> = sizeof(Vtable);

template <class V> constexpr uint32_t gaddr<V>::stride() {
	using T = std::remove_const_t<V>;
	if constexpr (std::is_void_v<T>) return 1;
	else if constexpr (requires { typename T::Layout; }) return detail::view_size<T>();
	else return sizeof(T);
}

template <class V> struct Ptr {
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
	friend void swap(Ptr a, Ptr b) {
		const pointer v = a.get();
		a.set(b.get());
		b.set(v);
	}
	// Accept a view directly; fields require .ptr() so assignment isn't misread as copying a value.
	Ptr& operator=(const V& v) requires(!detail::is_proxy<V>::value) {
		set(v);
		return *this;
	}
	void set(const V& v) const requires(!detail::is_proxy<V>::value) { set(v.ptr()); }
	friend bool operator==(const Ptr& p, pointer q) { return p.get() == q; }
	friend bool operator==(const Ptr& p, const Ptr& q) { return p.get() == q.get(); }
	friend bool operator==(const Ptr& p, const V& v) requires(!detail::is_proxy<V>::value) {
		return p.get() == &v;
	}

private:
	friend struct detail::Backing;
	explicit Ptr(void* p) : storage(static_cast<uint8_t*>(p)) {}
	uint8_t* storage;
};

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
	// Resolve a virtual base from this vbptr using entry `index` of its vbtable.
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

// Fixed-size in-place array without bounds checks.
template <class P, size_t N> struct Array {
	static constexpr size_t count = N;

	Array(const Array&) = default;
	Array& operator=(const Array&) = delete;
	detail::ref_t<P> operator[](uint32_t i) const { return detail::Backing::at_storage<P>(storage + static_cast<ptrdiff_t>(static_cast<int32_t>(i)) * elem_size<P>); }
	gaddr<layout_t<P>> ptr() const { return detail::Backing::pointer_to<gaddr<layout_t<P>>>(storage); }

private:
	friend struct detail::Backing;
	explicit Array(void* p) : storage(static_cast<uint8_t*>(p)) {}
	uint8_t* storage;
};


// MSVC's vtordisp, the word just before a virtual base, which its thunks
// take `this` back by; and the object it takes it back to. `x` is the base's
// object or a pointer to it.
template <class X> intptr_t& vtordisp(const X& x) {
	return *reinterpret_cast<intptr_t*>(detail::Backing::pointer(x) - sizeof(intptr_t));
}
template <class X> auto adjusted_this(const X& x) {
	using T = std::remove_pointer_t<X>;
	return reinterpret_cast<T*>(detail::Backing::pointer(x) - vtordisp(x));
}
template <class Base> void set_vtordisp(const Base& base, uint32_t displacement) {
	vtordisp(base) = static_cast<int32_t>(displacement);
}

// The object `offset` bytes into `x` (an object or a pointer to one), as U.
template <class U, class X> U member_at(const X& x, uint32_t offset) {
	return detail::Backing::at_storage<U>(detail::Backing::pointer(x) + offset);
}

// A virtual base through the vbtable that `vbptr` points to, by entry
// `index`: what the original's vbptr-relative offset reaches.
template <class B> B virtual_base(const Vtable* vbptr, uint32_t index) {
	const NativeTable* table = vbptr->table();
	if (!table || !table->bases || index >= table->count) platform::fatal("missing virtual base %u", index);
	return detail::Backing::at_storage<B>(const_cast<uint8_t*>(reinterpret_cast<const uint8_t*>(vbptr)) + table->bases[index]);
}

template <class U, class X> U cast(const X& x) {
	static_assert(!std::is_arithmetic_v<X> && !std::is_enum_v<X>, "an address is a pointer or a gaddr, not a number");
	return detail::Backing::at_storage<U>(detail::Backing::pointer(x));
}

// Recover an enclosing view given an embedded member and its byte offset.
template <class Outer, class X> Outer containing(const X& x, uint32_t offset) {
	return detail::Backing::at_storage<Outer>(detail::Backing::pointer(x) - offset);
}

template <class A, class B> bool same_place(const A& a, const B& b) {
	return detail::Backing::pointer(a) == detail::Backing::pointer(b);
}

} // namespace civ3

#include "civ3/text.h"

#define CIV3_CONTROL_ACCESSOR(name) auto& name() { return control.name; }

#define CIV3_FIELD(name)                                                                              \
	::civ3::detail::ref_t<::civ3::proxy_t<decltype(Layout::name)>> name() const {                       \
		return ::civ3::detail::Backing::field<::civ3::proxy_t<decltype(Layout::name)>>(                 \
			*this, &Layout::name);                                      \
	}

// Declare field accessors, runtime for_each_field (value hashing), and
// compile-time for_each_layout_field (saved-range checks) in layout order.
#define CIV3_VIEW_FIELDS(...)                                                    \
	CIV3_FOR_EACH(CIV3_FIELD, __VA_ARGS__)                                  \
	template <class F> void for_each_field(F&& f) const {                  \
		CIV3_FOR_EACH(CIV3_VISIT_FIELD, __VA_ARGS__)                        \
	}                                                                       \
	template <class Self, class F> static constexpr void for_each_layout_field(F&& f) { \
		CIV3_FOR_EACH(CIV3_VISIT_LAYOUT_FIELD, __VA_ARGS__)                 \
	}
#define CIV3_VISIT_FIELD(name) f(#name, name());
#define CIV3_VISIT_LAYOUT_FIELD(name)                                        \
	f(std::type_identity<decltype(Self::name)>{}, std::string_view(#name), \
	  static_cast<uint32_t>(offsetof(Self, name)));

// A class's data members in declared order, for the value hash
// (for_each_field) and the saved-range checks (for_each_layout_field, given
// the class as Self).
#define CIV3_FIELDS(...)                                                                \
	using civ3_fields = void;                                                           \
	template <class F> void for_each_field(F&& f) const {                              \
		CIV3_FOR_EACH(CIV3_VISIT_MEMBER, __VA_ARGS__)                                   \
	}                                                                                   \
	template <class Self, class F> static constexpr void for_each_layout_field(F&& f) { \
		CIV3_FOR_EACH(CIV3_VISIT_LAYOUT_FIELD, __VA_ARGS__)                             \
	}
#define CIV3_VISIT_MEMBER(name) f(#name, name);

// Dispatch by arity and apply m(x) in groups of 16. Recursive expansion with
// forced rescans made GCC record over 1 GiB of macro locations in the game PCH.
#define CIV3_FE_1(m, a) m(a)
#define CIV3_FE_2(m, a, b) m(a) m(b)
#define CIV3_FE_3(m, a, b, c) m(a) m(b) m(c)
#define CIV3_FE_4(m, a, b, c, d) m(a) m(b) m(c) m(d)
#define CIV3_FE_5(m, a, b, c, d, e) m(a) m(b) m(c) m(d) m(e)
#define CIV3_FE_6(m, a, b, c, d, e, f) m(a) m(b) m(c) m(d) m(e) m(f)
#define CIV3_FE_7(m, a, b, c, d, e, f, g) m(a) m(b) m(c) m(d) m(e) m(f) m(g)
#define CIV3_FE_8(m, a, b, c, d, e, f, g, h) m(a) m(b) m(c) m(d) m(e) m(f) m(g) m(h)
#define CIV3_FE_9(m, a, b, c, d, e, f, g, h, i) m(a) m(b) m(c) m(d) m(e) m(f) m(g) m(h) m(i)
#define CIV3_FE_10(m, a, b, c, d, e, f, g, h, i, j) m(a) m(b) m(c) m(d) m(e) m(f) m(g) m(h) m(i) m(j)
#define CIV3_FE_11(m, a, b, c, d, e, f, g, h, i, j, k) m(a) m(b) m(c) m(d) m(e) m(f) m(g) m(h) m(i) m(j) m(k)
#define CIV3_FE_12(m, a, b, c, d, e, f, g, h, i, j, k, l) m(a) m(b) m(c) m(d) m(e) m(f) m(g) m(h) m(i) m(j) m(k) m(l)
#define CIV3_FE_13(m, a, b, c, d, e, f, g, h, i, j, k, l, n) m(a) m(b) m(c) m(d) m(e) m(f) m(g) m(h) m(i) m(j) m(k) m(l) m(n)
#define CIV3_FE_14(m, a, b, c, d, e, f, g, h, i, j, k, l, n, o) m(a) m(b) m(c) m(d) m(e) m(f) m(g) m(h) m(i) m(j) m(k) m(l) m(n) m(o)
#define CIV3_FE_15(m, a, b, c, d, e, f, g, h, i, j, k, l, n, o, p) m(a) m(b) m(c) m(d) m(e) m(f) m(g) m(h) m(i) m(j) m(k) m(l) m(n) m(o) m(p)
#define CIV3_FE_16(m, a, b, c, d, e, f, g, h, i, j, k, l, n, o, p, q) m(a) m(b) m(c) m(d) m(e) m(f) m(g) m(h) m(i) m(j) m(k) m(l) m(n) m(o) m(p) m(q)

#define CIV3_FE_PICK15(_1, _2, _3, _4, _5, _6, _7, _8, _9, _10, _11, _12, _13, _14, _15, N, ...) N
#define CIV3_FE_TAIL(m, ...) \
	CIV3_FE_PICK15(__VA_ARGS__, CIV3_FE_15, CIV3_FE_14, CIV3_FE_13, CIV3_FE_12, CIV3_FE_11, CIV3_FE_10, CIV3_FE_9, \
	               CIV3_FE_8, CIV3_FE_7, CIV3_FE_6, CIV3_FE_5, CIV3_FE_4, CIV3_FE_3, CIV3_FE_2, CIV3_FE_1)(m, __VA_ARGS__)

#define CIV3_FE_B1(m, a, b, c, d, e, f, g, h, i, j, k, l, n, o, p, q, ...) \
	CIV3_FE_16(m, a, b, c, d, e, f, g, h, i, j, k, l, n, o, p, q) __VA_OPT__(CIV3_FE_TAIL(m, __VA_ARGS__))
#define CIV3_FE_B2(m, a, b, c, d, e, f, g, h, i, j, k, l, n, o, p, q, ...) \
	CIV3_FE_16(m, a, b, c, d, e, f, g, h, i, j, k, l, n, o, p, q) CIV3_FE_B1(m, __VA_ARGS__)
#define CIV3_FE_B3(m, a, b, c, d, e, f, g, h, i, j, k, l, n, o, p, q, ...) \
	CIV3_FE_16(m, a, b, c, d, e, f, g, h, i, j, k, l, n, o, p, q) CIV3_FE_B2(m, __VA_ARGS__)
#define CIV3_FE_B4(m, a, b, c, d, e, f, g, h, i, j, k, l, n, o, p, q, ...) \
	CIV3_FE_16(m, a, b, c, d, e, f, g, h, i, j, k, l, n, o, p, q) CIV3_FE_B3(m, __VA_ARGS__)
#define CIV3_FE_B5(m, a, b, c, d, e, f, g, h, i, j, k, l, n, o, p, q, ...) \
	CIV3_FE_16(m, a, b, c, d, e, f, g, h, i, j, k, l, n, o, p, q) CIV3_FE_B4(m, __VA_ARGS__)
#define CIV3_FE_B6(m, a, b, c, d, e, f, g, h, i, j, k, l, n, o, p, q, ...) \
	CIV3_FE_16(m, a, b, c, d, e, f, g, h, i, j, k, l, n, o, p, q) CIV3_FE_B5(m, __VA_ARGS__)
#define CIV3_FE_B7(m, a, b, c, d, e, f, g, h, i, j, k, l, n, o, p, q, ...) \
	CIV3_FE_16(m, a, b, c, d, e, f, g, h, i, j, k, l, n, o, p, q) CIV3_FE_B6(m, __VA_ARGS__)
#define CIV3_FE_B8(m, a, b, c, d, e, f, g, h, i, j, k, l, n, o, p, q, ...) \
	CIV3_FE_16(m, a, b, c, d, e, f, g, h, i, j, k, l, n, o, p, q) CIV3_FE_B7(m, __VA_ARGS__)
#define CIV3_FE_B9(m, a, b, c, d, e, f, g, h, i, j, k, l, n, o, p, q, ...) \
	CIV3_FE_16(m, a, b, c, d, e, f, g, h, i, j, k, l, n, o, p, q) CIV3_FE_B8(m, __VA_ARGS__)
#define CIV3_FE_B10(m, a, b, c, d, e, f, g, h, i, j, k, l, n, o, p, q, ...) \
	CIV3_FE_16(m, a, b, c, d, e, f, g, h, i, j, k, l, n, o, p, q) CIV3_FE_B9(m, __VA_ARGS__)
#define CIV3_FE_B11(m, a, b, c, d, e, f, g, h, i, j, k, l, n, o, p, q, ...) \
	CIV3_FE_16(m, a, b, c, d, e, f, g, h, i, j, k, l, n, o, p, q) CIV3_FE_B10(m, __VA_ARGS__)
#define CIV3_FE_B12(m, a, b, c, d, e, f, g, h, i, j, k, l, n, o, p, q, ...) \
	CIV3_FE_16(m, a, b, c, d, e, f, g, h, i, j, k, l, n, o, p, q) CIV3_FE_B11(m, __VA_ARGS__)
#define CIV3_FE_B13(m, a, b, c, d, e, f, g, h, i, j, k, l, n, o, p, q, ...) \
	CIV3_FE_16(m, a, b, c, d, e, f, g, h, i, j, k, l, n, o, p, q) CIV3_FE_B12(m, __VA_ARGS__)
#define CIV3_FE_B14(m, a, b, c, d, e, f, g, h, i, j, k, l, n, o, p, q, ...) \
	CIV3_FE_16(m, a, b, c, d, e, f, g, h, i, j, k, l, n, o, p, q) CIV3_FE_B13(m, __VA_ARGS__)
#define CIV3_FE_B15(m, a, b, c, d, e, f, g, h, i, j, k, l, n, o, p, q, ...) \
	CIV3_FE_16(m, a, b, c, d, e, f, g, h, i, j, k, l, n, o, p, q) CIV3_FE_B14(m, __VA_ARGS__)
#define CIV3_FE_B16(m, a, b, c, d, e, f, g, h, i, j, k, l, n, o, p, q, ...) \
	CIV3_FE_16(m, a, b, c, d, e, f, g, h, i, j, k, l, n, o, p, q) CIV3_FE_B15(m, __VA_ARGS__)

#define CIV3_FE_REP16(x) x, x, x, x, x, x, x, x, x, x, x, x, x, x, x, x
#define CIV3_FE_PICK271( \
	_1,_2,_3,_4,_5,_6,_7,_8,_9,_10,_11,_12,_13,_14,_15,_16, \
	_17,_18,_19,_20,_21,_22,_23,_24,_25,_26,_27,_28,_29,_30,_31,_32, \
	_33,_34,_35,_36,_37,_38,_39,_40,_41,_42,_43,_44,_45,_46,_47,_48, \
	_49,_50,_51,_52,_53,_54,_55,_56,_57,_58,_59,_60,_61,_62,_63,_64, \
	_65,_66,_67,_68,_69,_70,_71,_72,_73,_74,_75,_76,_77,_78,_79,_80, \
	_81,_82,_83,_84,_85,_86,_87,_88,_89,_90,_91,_92,_93,_94,_95,_96, \
	_97,_98,_99,_100,_101,_102,_103,_104,_105,_106,_107,_108,_109,_110,_111,_112, \
	_113,_114,_115,_116,_117,_118,_119,_120,_121,_122,_123,_124,_125,_126,_127,_128, \
	_129,_130,_131,_132,_133,_134,_135,_136,_137,_138,_139,_140,_141,_142,_143,_144, \
	_145,_146,_147,_148,_149,_150,_151,_152,_153,_154,_155,_156,_157,_158,_159,_160, \
	_161,_162,_163,_164,_165,_166,_167,_168,_169,_170,_171,_172,_173,_174,_175,_176, \
	_177,_178,_179,_180,_181,_182,_183,_184,_185,_186,_187,_188,_189,_190,_191,_192, \
	_193,_194,_195,_196,_197,_198,_199,_200,_201,_202,_203,_204,_205,_206,_207,_208, \
	_209,_210,_211,_212,_213,_214,_215,_216,_217,_218,_219,_220,_221,_222,_223,_224, \
	_225,_226,_227,_228,_229,_230,_231,_232,_233,_234,_235,_236,_237,_238,_239,_240, \
	_241,_242,_243,_244,_245,_246,_247,_248,_249,_250,_251,_252,_253,_254,_255,_256, \
	_257,_258,_259,_260,_261,_262,_263,_264,_265,_266,_267,_268,_269,_270,_271, N, ...) N
#define CIV3_FE_CALL(...) CIV3_FE_PICK271(__VA_ARGS__)
#define CIV3_FOR_EACH(m, ...) \
	__VA_OPT__(CIV3_FE_CALL(__VA_ARGS__, \
	                        CIV3_FE_REP16(CIV3_FE_B16), CIV3_FE_REP16(CIV3_FE_B15), CIV3_FE_REP16(CIV3_FE_B14), \
	                        CIV3_FE_REP16(CIV3_FE_B13), CIV3_FE_REP16(CIV3_FE_B12), CIV3_FE_REP16(CIV3_FE_B11), \
	                        CIV3_FE_REP16(CIV3_FE_B10), CIV3_FE_REP16(CIV3_FE_B9), CIV3_FE_REP16(CIV3_FE_B8), \
	                        CIV3_FE_REP16(CIV3_FE_B7), CIV3_FE_REP16(CIV3_FE_B6), CIV3_FE_REP16(CIV3_FE_B5), \
	                        CIV3_FE_REP16(CIV3_FE_B4), CIV3_FE_REP16(CIV3_FE_B3), CIV3_FE_REP16(CIV3_FE_B2), \
	                        CIV3_FE_REP16(CIV3_FE_B1), CIV3_FE_15, CIV3_FE_14, CIV3_FE_13, CIV3_FE_12, CIV3_FE_11, \
	                        CIV3_FE_10, CIV3_FE_9, CIV3_FE_8, CIV3_FE_7, CIV3_FE_6, CIV3_FE_5, CIV3_FE_4, CIV3_FE_3, \
	                        CIV3_FE_2, CIV3_FE_1)(m, __VA_ARGS__))
