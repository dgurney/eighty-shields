// The C runtime's float-to-integer conversion (MSVC 6), which every cast in
// hand-written code calls (civ3/crt/runtime.h). The floating-point
// initialisation and the control word functions are not in the hand-written
// build: only the original's start-up and the runtime's own code call them
// (tools/tester/data/areas.toml, crt).

#include "civ3/crt/runtime.h"
#include "civ3/override.h"

// The float-to-integer conversion of every cast: ST(0) truncated towards zero
// and popped, in edx:eax. The original sets the rounding control to chop
// around its fistp and restores it, so the model's truncating conversion is
// the same, under any rounding control on entry. NaNs, infinities and values
// outside the int64 range give the integer indefinite, as the recompiled
// fistp does: the model sets no exception flags, and leaves an unmasked
// invalid-operation exception unraised, and an empty ST(0) is whatever its
// register holds.
int64_t civ3::crt::_ftol(rc::Cpu& c) {
	const auto r = rc::fist_trunc<int64_t>(c, FST(0));
	rc::fpop(c);
	return r;
}

CIV3_ADAPTER(_ftol, civ3::crt::_ftol);
