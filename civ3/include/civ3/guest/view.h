// The game's classes' support: their field listings (CIV3_FIELDS) for the
// value hash and the save checks, their vtable words, and the conversions
// between an object and the places in it the original's code computes.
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
		else return P(pointer);
	}
};

} // namespace detail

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
	static_assert(!std::is_arithmetic_v<X> && !std::is_enum_v<X>, "an address is a pointer, not a number");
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
