// The C runtime's character functions (MSVC 6), in the C locale only
// (civ3/crt/c_locale.h says why).
//
// toupper and tolower are _toupper_lk and _tolower_lk between the CRT's
// locale lock, which only the other path takes. The classification
// functions return the table's bits, not 0 or 1, as the originals do.

#include "c_locale.h"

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
