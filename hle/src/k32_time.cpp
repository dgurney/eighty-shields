#include "hle/hle.h"
#include "platform/timer.h"
#include "platform/host/timers.h"
#include "platform/clock.h"

namespace hle {

HLE_API("kernel32", GetTickCount, 0) { return platform::timer::ticks(c); }

HLE_API("winmm", timeGetTime, 0) { return platform::timer::milliseconds(c); }

HLE_API("kernel32", QueryPerformanceFrequency, 1) { return platform::timer::frequency(c, A(0)); }

HLE_API("kernel32", QueryPerformanceCounter, 1) { return platform::timer::counter(c, A(0)); }

HLE_API("kernel32", GetSystemTimeAsFileTime, 1) {
	const uint64_t ft = static_cast<uint64_t>(platform::clock::unix_now_us() * 10) + 116444736000000000ull;
	wr32(A(0), static_cast<uint32_t>(ft));
	wr32(A(0) + 4, static_cast<uint32_t>(ft >> 32));
	return 0;
}

HLE_API("kernel32", GetLocalTime, 1) { platform::timer::local_time(c, A(0)); return 0; }

HLE_API("kernel32", GetSystemTime, 1) { write_systemtime(A(0), platform::clock::calendar(false)); return 0; }

HLE_API("kernel32", FileTimeToLocalFileTime, 2) {
	const uint64_t ft = rd32(A(0)) | (static_cast<uint64_t>(rd32(A(0) + 4)) << 32);
	const uint64_t lt = ft + static_cast<uint64_t>(platform::clock::utc_offset_seconds() * 10000000);
	wr32(A(1), static_cast<uint32_t>(lt));
	wr32(A(1) + 4, static_cast<uint32_t>(lt >> 32));
	return 1;
}

HLE_API("kernel32", FileTimeToSystemTime, 2) {
	const uint64_t ft = rd32(A(0)) | (static_cast<uint64_t>(rd32(A(0) + 4)) << 32);
	const int64_t unix100 = static_cast<int64_t>(ft) - 116444736000000000ll;
	write_systemtime(A(1), platform::clock::calendar_fields(unix100 / 10000000, static_cast<uint16_t>((unix100 / 10000) % 1000)));
	return 1;
}

HLE_API("kernel32", GetTimeZoneInformation, 1) {
	const uint32_t p = A(0);
	std::memset(gw(p, 172), 0, 172);
	wr32(p, static_cast<uint32_t>(-platform::clock::utc_offset_seconds() / 60)); // Bias, minutes
	return 0; // TIME_ZONE_ID_UNKNOWN
}

} // namespace hle
