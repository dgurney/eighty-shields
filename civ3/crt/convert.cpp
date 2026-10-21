// The C runtime's conversions between numbers and strings (MSVC 6), in the
// C locale (civ3/crt/c_locale.h), whose ctype table classifies the
// characters.
//
// They leave below the stack only what later code reads of the originals'
// frames (tools/recomp/data/kept.json), and call where the originals call,
// as later code reads their callees' frames there too.

#include "c_locale.h"
#include "civ3/crt/runtime.h"

// _itoa's and _ultoa's conversion: (value, buffer, radix, negative).
CIV3_RECOMPILED(xtoa);

using namespace civ3::crt;

// A minus sign for negative values in radix 10 only; other radices convert
// the value as unsigned. xtoa takes the radix as it is: 0 is a divide
// error, 1 never ends (it writes until it faults), and above 36 the digits
// go on past 'z'. The original has an ebp frame: later code reads the ebp it
// saves, and xtoa saves the original's.
civ3::gaddr<char> civ3::crt::_itoa(rc::Cpu& c, int32_t value, gaddr<char> buffer, int32_t radix) {
	const bool negative = radix == 10 && value < 0;
	leave(c, -4, c.ebp);
	const Holding ebp = frame_pointer(c);
	call_at(c, 4, civ3_xtoa,
	        {static_cast<uint32_t>(value), buffer.addr, negative ? 10u : static_cast<uint32_t>(radix), negative});
	return buffer;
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

// abs(INT_MIN) is INT_MIN, as the original's `neg` gives.
int32_t civ3::crt::abs(rc::Cpu&, int32_t v) { return v < 0 ? static_cast<int32_t>(0 - static_cast<uint32_t>(v)) : v; }

CIV3_ADAPTER(_itoa, civ3::crt::_itoa);
CIV3_ADAPTER(abs, civ3::crt::abs);
