// The C runtime's conversions between numbers and strings (MSVC 6), in the
// C locale (civ3/crt/c_locale.h), whose ctype table classifies the
// characters.

#include "c_locale.h"

// The calling thread's errno (&_getptd()->_terrno), allocating its data block
// on the first call.
CIV3_HAND_WRITTEN(_errno);
// _itoa's and _ultoa's conversion: (value, buffer, radix, negative).
CIV3_RECOMPILED(xtoa);

using namespace civ3::crt;

namespace {

// strtoxl's flags: the caller's (strtoul passes unsigned) and its own.
constexpr uint32_t fl_unsigned = 1, fl_neg = 2, fl_overflow = 4, fl_readdigit = 8;
constexpr uint32_t erange = 0x22;

// strtol and strtoul (docs/re/crt.md). The original changes its base and
// flags arguments in place, which its caller sees: `args` is the address of
// the base's slot, with the flags' after it, or 0 for strtoul's call, whose
// copies would be in its own dead frame.
uint32_t strtoxl(rc::Cpu& c, uint32_t nptr, uint32_t endptr, uint32_t base, uint32_t flags, uint32_t args) {
	const auto set = [&](uint32_t bits) {
		flags |= bits;
		if (args) rc::wr32(c.mem, args + 4, flags);
	};
	uint32_t p = nptr;
	uint8_t ch = rc::rd8(c.mem, p++);
	while (ctype_byte(c, ch) & space) ch = rc::rd8(c.mem, p++);
	if (ch == '-') {
		set(fl_neg);
		ch = rc::rd8(c.mem, p++);
	} else if (ch == '+') {
		ch = rc::rd8(c.mem, p++);
	}
	if (static_cast<int32_t>(base) < 0 || base == 1 || static_cast<int32_t>(base) > 36) {
		if (endptr) rc::wr32(c.mem, endptr, nptr);
		return 0;
	}
	const auto x_next = [&] { return (rc::rd8(c.mem, p) | 0x20) == 'x'; };
	if (base == 0) {
		base = ch != '0' ? 10 : x_next() ? 16 : 8;
		if (args) rc::wr32(c.mem, args, base);
	}
	if (base == 16 && ch == '0' && x_next()) {
		ch = rc::rd8(c.mem, p + 1);
		p += 2;
	}
	const uint32_t maxval = 0xFFFFFFFFu / base;
	uint32_t number = 0;
	for (;; ch = rc::rd8(c.mem, p++)) {
		uint32_t digval;
		// The character is signed here, as in the original, so a byte
		// from 0x80 up that the table called a digit or letter would
		// not be one.
		if (ctype_byte(c, ch) & digit)
			digval = static_cast<uint32_t>(static_cast<int8_t>(ch)) - '0';
		else if (ctype(c, ch) & (alpha | upper | lower))
			digval = to_upper(static_cast<uint32_t>(static_cast<int8_t>(ch))) - 'A' + 10;
		else
			break;
		if (digval >= base) break;
		set(fl_readdigit);
		if (number < maxval || (number == maxval && digval <= 0xFFFFFFFFu % base))
			number = number * base + digval;
		else
			set(fl_overflow);
	}
	--p;
	if (!(flags & fl_readdigit)) {
		p = nptr;
		number = 0;
	} else if (flags & fl_overflow ||
	           (!(flags & fl_unsigned) && (flags & fl_neg ? number > 0x80000000u : number > 0x7FFFFFFFu))) {
		rc::wr32(c.mem, civ3::call(c, civ3__errno), erange);
		number = flags & fl_unsigned ? 0xFFFFFFFFu : flags & fl_neg ? 0x80000000u : 0x7FFFFFFFu;
	}
	if (endptr) rc::wr32(c.mem, endptr, p);
	return flags & fl_neg ? 0 - number : number;
}

} // namespace

CIV3_CDECL(strtoxl) { return strtoxl(c, A(0), A(1), A(2), A(3), c.esp + 12); }

CIV3_CDECL(strtoul) { return strtoxl(c, A(0), A(1), A(2), fl_unsigned, 0); }

CIV3_CDECL(_ultoa) {
	civ3::call(c, civ3_xtoa, {A(0), A(1), A(2), 0});
	return A(1);
}

// Leading white space, one sign and decimal digits; no overflow check, the
// value wraps. The original keeps each digit's value in its argument slot,
// which the caller sees.
CIV3_CDECL64(_atoi64) {
	uint32_t p = A(0);
	while (ctype_byte(c, rc::rd8(c.mem, p)) & space) ++p;
	const uint8_t sign = rc::rd8(c.mem, p++);
	uint8_t ch = sign == '-' || sign == '+' ? rc::rd8(c.mem, p++) : sign;
	uint64_t total = 0;
	for (; ctype_byte(c, ch) & digit; ch = rc::rd8(c.mem, p++)) {
		const uint32_t d = ch - uint32_t{'0'};
		rc::wr32(c.mem, c.esp + 4, d);
		total = total * 10 + static_cast<uint64_t>(static_cast<int64_t>(static_cast<int32_t>(d)));
	}
	return sign == '-' ? 0 - total : total;
}

// abs(INT_MIN) is INT_MIN, as the original's `neg` gives.
CIV3_CDECL(abs) { return static_cast<int32_t>(A(0)) < 0 ? 0 - A(0) : A(0); }
