// The C runtime's conversions between numbers and strings (MSVC 6), in the
// C locale (civ3/crt/c_locale.h), whose ctype table classifies the
// characters.
//
// They leave below the stack only what later code reads of the originals'
// frames (tools/recomp/data/kept.json), and call where the originals call,
// as later code reads their callees' frames there too.

#include "c_locale.h"

// The calling thread's errno (&_getptd()->_terrno), allocating its data block
// on the first call.
CIV3_HAND_WRITTEN(_errno);
CIV3_HAND_WRITTEN(toupper);
// _itoa's and _ultoa's conversion: (value, buffer, radix, negative).
CIV3_RECOMPILED(xtoa);

using namespace civ3::crt;

namespace {

// strtoxl's flags: the caller's (strtoul passes unsigned) and its own.
constexpr uint32_t fl_unsigned = 1, fl_neg = 2, fl_overflow = 4, fl_readdigit = 8;
constexpr uint32_t erange = 0x22;

// The originals' depths below the entry esp at their calls: strtoxl's ebp
// frame of three locals and three saved registers, and _atoi64's four saved
// registers and its local.
constexpr uint32_t strtoxl_depth = 0x1C, atoi64_depth = 0x14;

} // namespace

// strtol and strtoul (docs/re/crt.md). The original keeps its base and flags
// in their argument slots and changes them there, which its caller sees. A
// character is a digit or letter by its byte, but its value is the signed
// char's, so a byte from 0x80 up that the table called one would not be one.
// Its ebp frame pointer reaches toupper's and _errno's callees, which save it
// where later code reads it.
CIV3_CDECL(strtoxl) {
	const civ3::Holding ebp = civ3::frame_pointer(c);
	const uint32_t nptr = A(0), endptr = A(1), base_slot = c.esp + 0xC, flags_slot = c.esp + 0x10;
	uint32_t flags = A(3);
	const auto set_flags = [&](uint32_t bits) {
		flags |= bits;
		rc::wr32(c.mem, flags_slot, flags);
	};
	uint32_t p = nptr;
	uint8_t ch = rc::rd8(c.mem, p++);
	while (ctype_byte(c, ch) & space) ch = rc::rd8(c.mem, p++);
	if (ch == '-') set_flags(fl_neg);
	if (ch == '-' || ch == '+') ch = rc::rd8(c.mem, p++);

	uint32_t base = A(2);
	if (static_cast<int32_t>(base) < 0 || base == 1 || static_cast<int32_t>(base) > 36) {
		if (endptr) rc::wr32(c.mem, endptr, nptr);
		return 0;
	}
	// The original's `push 16; pop ecx`, which later code reads where no
	// call writes over it.
	civ3::leave(c, -0x20, 16);
	const auto x_at = [&](uint32_t a) {
		const uint8_t x = rc::rd8(c.mem, a);
		return x == 'x' || x == 'X';
	};
	if (!base) {
		base = ch != '0' ? 10 : x_at(p) ? 16 : 8;
		rc::wr32(c.mem, base_slot, base);
	}
	if (base == 16 && ch == '0' && x_at(p)) {
		ch = rc::rd8(c.mem, p + 1);
		p += 2;
	}

	const uint32_t maxval = 0xFFFFFFFFu / base, maxdigit = 0xFFFFFFFFu % base;
	uint32_t number = 0;
	for (;; ch = rc::rd8(c.mem, p++)) {
		const uint32_t value = static_cast<uint32_t>(static_cast<int8_t>(ch));
		uint32_t d;
		if (ctype_byte(c, ch) & digit) {
			d = value - '0';
		} else if (ctype(c, ch) & (alpha | upper | lower)) {
			d = civ3::call_at(c, strtoxl_depth, civ3_toupper, {value}) - 'A' + 10;
		} else {
			break;
		}
		if (d >= base) break;
		set_flags(fl_readdigit);
		if (number < maxval || (number == maxval && d <= maxdigit)) {
			number = number * base + d;
		} else {
			set_flags(fl_overflow);
		}
	}
	// The character that ended it.
	--p;

	if (!(flags & fl_readdigit)) {
		if (endptr) p = nptr;
		number = 0;
	} else if (flags & fl_overflow ||
	           (!(flags & fl_unsigned) && (flags & fl_neg ? number > 0x80000000u : number > 0x7FFFFFFFu))) {
		// Later code reads the return address of this call. The original
		// holds endptr in ebx, which _errno's callees save (GOG).
		const civ3::Holding ebx(c, &rc::Cpu::ebx, endptr);
		const uint32_t errno_ptr =
			civ3::call_at(c, strtoxl_depth, civ3__errno, {}, civ3::entries::strtoxl + 0x1b7);
		rc::wr32(c.mem, errno_ptr, erange);
		number = flags & fl_unsigned ? 0xFFFFFFFFu : flags & fl_neg ? 0x80000000u : 0x7FFFFFFFu;
	}
	if (endptr) rc::wr32(c.mem, endptr, p);
	return flags & fl_neg ? 0 - number : number;
}

CIV3_CDECL(strtoul) { return civ3::call(c, civ3_strtoxl, {A(0), A(1), A(2), fl_unsigned}); }

CIV3_CDECL(_ultoa) {
	civ3::call(c, civ3_xtoa, {A(0), A(1), A(2), 0});
	return A(1);
}

// A minus sign for negative values in radix 10 only; other radices convert
// the value as unsigned. xtoa takes the radix as it is: 0 is a divide
// error, 1 never ends (it writes until it faults), and above 36 the digits
// go on past 'z'. The original has an ebp frame: later code reads the ebp it
// saves, and xtoa saves the original's.
CIV3_CDECL(_itoa) {
	const uint32_t value = A(0), buffer = A(1), radix = A(2);
	const bool negative = radix == 10 && static_cast<int32_t>(value) < 0;
	civ3::leave(c, -4, c.ebp);
	const civ3::Holding ebp(c, &rc::Cpu::ebp, c.esp - 4);
	civ3::call_at(c, 4, civ3_xtoa, {value, buffer, negative ? 10 : radix, negative});
	return A(1);
}

// Leading white space, one sign and decimal digits by the ctype table, the
// value wrapping as it overflows (it does not saturate like strtol). Later
// code reads the registers the original saves.
CIV3_CDECL(atol) {
	civ3::leave(c, -4, c.ebx);
	civ3::leave(c, -8, c.ebp);
	civ3::leave(c, -12, c.esi);
	civ3::leave(c, -16, c.edi);
	uint32_t p = A(0);
	while (ctype_byte(c, rc::rd8(c.mem, p)) & space) ++p;
	const uint8_t sign = rc::rd8(c.mem, p++);
	uint32_t ch = sign == '-' || sign == '+' ? rc::rd8(c.mem, p++) : sign;
	uint32_t total = 0;
	for (; ctype_byte(c, ch) & digit; ch = rc::rd8(c.mem, p++)) total = total * 10 + ch - '0';
	return sign == '-' ? 0 - total : total;
}

// atol, whose argument and return address later code reads.
CIV3_CDECL(atoi) { return civ3::call(c, civ3_atol, {A(0)}, civ3::entries::atoi + 9); }

#ifdef CIV3_RELEASE_STEAM

CIV3_HAND_WRITTEN(_allmul);

// Leading white space, one sign and decimal digits; no overflow check, the
// value wraps. The original keeps each digit's value in its argument slot,
// which the caller sees, and multiplies the total by 10 with _allmul.
CIV3_CDECL64(_atoi64) {
	const uint32_t digit_slot = c.esp + 4;
	uint32_t p = A(0);
	while (ctype_byte(c, rc::rd8(c.mem, p)) & space) ++p;
	const uint8_t sign = rc::rd8(c.mem, p++);
	uint32_t ch = sign == '-' || sign == '+' ? rc::rd8(c.mem, p++) : sign;
	uint64_t total = 0;
	for (; ctype_byte(c, ch) & digit; ch = rc::rd8(c.mem, p++)) {
		const uint32_t d = ch - '0';
		rc::wr32(c.mem, digit_slot, d);
		const uint32_t lo = civ3::call_at(c, atoi64_depth, civ3__allmul,
		                                  {static_cast<uint32_t>(total), static_cast<uint32_t>(total >> 32), 10, 0});
		total = (lo | uint64_t{c.edx} << 32) + d;
	}
	return sign == '-' ? 0 - total : total;
}

#endif

// abs(INT_MIN) is INT_MIN, as the original's `neg` gives.
CIV3_CDECL(abs) { return static_cast<int32_t>(A(0)) < 0 ? 0 - A(0) : A(0); }
