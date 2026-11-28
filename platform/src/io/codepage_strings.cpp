#include "platform/cp1252.h"

namespace platform::cp1252 {

void copy_bounded(char* dst, const char* src, uint32_t capacity) {
	if (!capacity) return;
	// lstrcpynA copies forwards, including when the destination overlaps
	// the source. The next source byte can be one which was just written.
	uint32_t i = 0;
	for (; i < capacity - 1 && src[i]; ++i) dst[i] = src[i];
	dst[i] = 0;
}

void uppercase(char* text) {
	for (; *text; ++text) *text = static_cast<char>(to_upper(static_cast<uint8_t>(*text)));
}

} // namespace platform::cp1252
