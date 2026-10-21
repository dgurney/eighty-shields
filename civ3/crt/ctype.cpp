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
#include "civ3/crt/runtime.h"

using namespace civ3::crt;

CIV3_CDECL(toupper) { return to_upper(A(0)); }
CIV3_CDECL(tolower) { return to_lower(A(0)); }
CIV3_CDECL(isdigit) { return ctype_byte(c, A(0)) & digit; }
int32_t civ3::crt::isspace(rc::Cpu& c, int32_t ch) { return ctype_byte(c, static_cast<uint32_t>(ch)) & space; }

CIV3_ADAPTER(isspace, civ3::crt::isspace);
