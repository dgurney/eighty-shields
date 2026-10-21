// Intel's sample CPU-info and hyper-threading detection library, which
// WinMain calls once, as cpu_info(0, &result) (docs/re/exe-os.md 11). It is
// dropped rather than rewritten (tools/recomp/libraries.py): nothing in the
// game needs what it finds. Steam never reads its result, and GOG reads only
// its SSE2 flag, which chose a faster copy in the FLC palette loader with
// the same result (civ3/engine/flc.cpp's flc_color). WinMain ignores the
// return value, which is 1 on every CPU, and 0 only without a result to
// fill.
//
// The hyper-threading detection pins the process to each processor of its
// affinity mask in turn, twice, and calls Sleep(0) after each to move onto
// it. The HLE's process has one processor, so that is two calls, which this
// keeps: in deterministic mode each one advances the virtual clock, which
// the play time in every saved game is read from.

#include "civ3/override.h"

CIV3_CDECL(cpu_info) {
	if (!A(1)) return 0;
	for (int k = 0; k < 2; ++k) civ3::call_import(c, civ3::imports::Sleep, {0});
	return 1;
}
