// Intel's sample CPU-info and hyper-threading detection library, which
// WinMain calls once, as cpu_info(0, &result). It is
// dropped rather than rewritten (tools/tester/crates/recomp/src/libraries.rs): nothing in the
// game needs what it finds. The game reads only its SSE2 flag, which chose
// a faster copy in the FLC palette loader with
// the same result (civ3/engine/flc.cpp's flc_color). WinMain ignores the
// return value, which is 1 on every CPU, and 0 only without a result to
// fill.
//
// The hyper-threading detection pins the process to each processor of its
// affinity mask in turn, twice, and calls Sleep(0) after each to move onto
// it. The HLE's process has one processor, so that is two calls, which this
// keeps: in deterministic mode each one advances the virtual clock, which
// the play time in every saved game is read from.

#include "platform/timer.h"
#include "civ3/guest/override.h"
#include "civ3/guest/native.h"
#include "civ3/guest/bytes.h"
#include "civ3/libs/cpu_info.h"

uint32_t cpu_info(rc::Cpu& c, uint32_t, civ3::gaddr<void> result) {
	if (!civ3::Bytes(c, result)) return 0;
	for (int k = 0; k < 2; ++k) platform::timer::sleep(c, 0);
	return 1;
}

CIV3_ADAPTER(cpu_info, cpu_info);
