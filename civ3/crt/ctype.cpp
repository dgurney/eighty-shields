// The C runtime's character functions (MSVC 6), in the C locale only
// (civ3/crt/c_locale.h says why).
//
// toupper and tolower are _toupper_lk and _tolower_lk between the CRT's
// locale lock, which only the other path takes. The classification
// functions return the table's bits, not 0 or 1, as the originals do.
//
// Later code reads nothing they leave below the stack or in ecx and edx
// (tools/recomp/data/kept.json).

#include "c_locale.h"

// The type of characters as Windows has it (dwInfoType, string, length,
// types, code page, locale, whether to fail on an error): 0 when it fails.
CIV3_HAND_WRITTEN(__crtGetStringTypeA);

using namespace civ3::crt;

CIV3_CDECL(toupper) { return to_upper(A(0)); }
CIV3_CDECL(_toupper_lk) { return to_upper(A(0)); }
CIV3_CDECL(tolower) { return to_lower(A(0)); }
CIV3_CDECL(_tolower_lk) { return to_lower(A(0)); }

CIV3_CDECL(isdigit) { return ctype_byte(c, A(0)) & digit; }
CIV3_CDECL(isxdigit) { return ctype_byte(c, A(0)) & hex; }
CIV3_CDECL(isspace) { return ctype_byte(c, A(0)) & space; }
// The printable classes include alpha, whose bit is in the entry's high byte.
CIV3_CDECL(isprint) { return ctype(c, A(0)) & (blank | punct | alpha | upper | lower | digit); }

// The classes of `c` in `mask`, the whole entry: from the table for -1 to
// 255. Any other int is not the locale's other path but a character of one
// or two bytes (two if the table marks the second byte from the bottom as a
// lead byte, which the C locale's never does), whose type Windows gives:
// __crtGetStringTypeA writes it into the upper half of the original's own
// argument slot of `c`, and a type of two characters on into the slot of
// `mask`, which the original reads afterwards. The bytes go into the
// original's local of 4 bytes (`push ecx` under its ebp), where the callee
// reads them.
CIV3_CDECL(_isctype) {
	const uint32_t ch = A(0);
	if (ch + 1 <= 0x100) return ctype(c, ch) & A(1);
	const uint32_t local = c.esp - 8, types = c.esp + 6;
	const uint8_t high = static_cast<uint8_t>(static_cast<int32_t>(ch) >> 8), low = static_cast<uint8_t>(ch);
	uint32_t n = 1;
	if (ctype(c, high) & 0x8000) {
		rc::wr8(c.mem, local + 2, 0);
		rc::wr8(c.mem, local, high);
		rc::wr8(c.mem, local + 1, low);
		n = 2;
	} else {
		rc::wr8(c.mem, local + 1, 0);
		rc::wr8(c.mem, local, low);
	}
	if (!civ3::call_at(c, 8, civ3___crtGetStringTypeA, {1, local, n, types, 0, 0, 1})) return 0;
	return rc::rd16(c.mem, types) & A(1);
}
