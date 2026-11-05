// USER32 internals shared with GDI and the other HLE modules.
#pragma once

#include <cstdint>

namespace hle::user {

struct WindowInfo {
	int32_t x = 0, y = 0, width = 0, height = 0;
	bool visible = false;
	uint32_t owner_thread = 0;
};
bool window_info(uint32_t hwnd, WindowInfo* out);
// The IDC_ id of the system cursor the game shows, 0 if it shows none.
uint32_t cursor_id();
// Queue the same activation messages as a host focus change, for replays.
void queue_focus(bool gained);

} // namespace hle::user
