#include "hle/hle.h"
#include "platform/timer.h"
#include "platform/host/timers.h"

namespace hle {

HLE_API("winmm", timeSetEvent, 5) { return start_callback_timer(A(0), A(2), A(3), A(4)); }

HLE_API("winmm", timeKillEvent, 1) { return platform::timer::cancel_callback(c, A(0)); }

HLE_API("winmm", timeBeginPeriod, 1) { return 0; }

HLE_API("winmm", timeEndPeriod, 1) { return 0; }

HLE_API("winmm", timeGetDevCaps, 2) {
	wr32(A(0), 1);
	wr32(A(0) + 4, 1000000);
	return 0;
}

HLE_API("winmm", mmioStringToFOURCCA, 2) {
	const uint32_t s = A(0), flags = A(1);
	uint32_t cc = 0;
	bool end = false;
	for (int i = 0; i < 4; ++i) {
		uint8_t ch = end ? ' ' : rd8(s + static_cast<uint32_t>(i));
		if (!ch) {
			end = true;
			ch = ' ';
		}
		if (flags & 0x10 && ch >= 'a' && ch <= 'z') ch = static_cast<uint8_t>(ch - 32); // MMIO_TOUPPER
		cc |= static_cast<uint32_t>(ch) << (8 * i);
	}
	return cc;
}

HLE_API("winmm", mmioDescend, 4) {
	RC_WARN("mmioDescend(%08x) without mmioOpen", A(0));
	return 265; // MMIOERR_CHUNKNOTFOUND
}

HLE_API("winmm", mmioAscend, 3) { return 0; }

HLE_API("winmm", mmioRead, 3) { return 0xFFFFFFFF; }

} // namespace hle
