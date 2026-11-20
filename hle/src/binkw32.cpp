#include "hle/hle.h"
#include "platform/movie.h"
#include "platform/window.h"
#include "platform/display.h"

namespace hle {

HLE_API_AS("binkw32", "_BinkOpen@8", BinkOpen, 2) {
	return platform::movie::open(c, A(0), A(1));
}

HLE_API_AS("binkw32", "_BinkClose@4", BinkClose, 1) {
	return platform::movie::close(c, A(0));
}

HLE_API_AS("binkw32", "_BinkDoFrame@4", BinkDoFrame, 1) {
	return platform::movie::decode(c, A(0));
}

HLE_API_AS("binkw32", "_BinkNextFrame@4", BinkNextFrame, 1) {
	return platform::movie::next(c, A(0));
}

HLE_API_AS("binkw32", "_BinkWait@4", BinkWait, 1) {
	return platform::movie::wait(c, A(0));
}

HLE_API_AS("binkw32", "_BinkCopyToBuffer@28", BinkCopyToBuffer, 7) {
	return platform::movie::copy(c, A(0), A(1), A(2), A(3), A(4), A(5), A(6));
}

HLE_API_AS("binkw32", "_BinkGetRects@8", BinkGetRects, 2) {
	return platform::movie::rectangles(c, A(0), A(1));
}

HLE_API_AS("binkw32", "_BinkSetIOSize@4", BinkSetIOSize, 1) {
	return platform::movie::io_size(c, A(0));
}

HLE_API_AS("binkw32", "_BinkSetSoundSystem@8", BinkSetSoundSystem, 2) {
	return platform::movie::sound_system(c, A(0), A(1));
}

HLE_API_AS("binkw32", "_BinkOpenDirectSound@4", BinkOpenDirectSound, 1) {
	return platform::movie::direct_sound(c, A(0));
}

HLE_API_AS("binkw32", "_BinkBufferOpen@16", BinkBufferOpen, 4) {
	return platform::movie::buffer_open(c, A(0), A(1), A(2), A(3));
}

HLE_API_AS("binkw32", "_BinkBufferClose@4", BinkBufferClose, 1) {
	return platform::movie::buffer_close(c, A(0));
}

HLE_API_AS("binkw32", "_BinkBufferLock@4", BinkBufferLock, 1) {
	return platform::movie::buffer_lock(c, A(0));
}

HLE_API_AS("binkw32", "_BinkBufferUnlock@4", BinkBufferUnlock, 1) {
	return platform::movie::buffer_unlock(c, A(0));
}

HLE_API_AS("binkw32", "_BinkBufferBlit@12", BinkBufferBlit, 3) {
	return platform::movie::buffer_blit(c, A(0), A(1), A(2));
}

HLE_API_AS("binkw32", "_BinkBufferSetOffset@12", BinkBufferSetOffset, 3) {
	return platform::movie::buffer_offset(c, A(0), A(1), A(2));
}

} // namespace hle
