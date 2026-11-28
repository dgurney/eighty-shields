// The game window's hooks for the rest of the platform: its place and
// painting for presentation, the autotest's scripted focus changes and
// closes, the display's size change notice, the cursor it reports, and the
// game's handler of a close.
#pragma once

#include "platform/input.h"
#include "platform/rect.h"

#include <optional>

namespace platform::host::game_window {

// The window's place on the screen, and while a paint is handled the area
// painted, in its coordinates; none where there is no window.
struct Placement {
	Rect frame;
	std::optional<Rect> painting;
};
std::optional<Placement> placement();

// The cursor shown, none where it is hidden.
input::SystemCursor shown_cursor();
// The same activation as a host focus change, for replays.
void queue_focus(bool gained);
// The same close request as the window's close button or Alt+F4, for replays.
void queue_close();
// A display change posted, unless one is already queued: it wakes a game
// waiting for input to take a new resolution.
void post_display_change();
// What a close does: true where the game handled or ignored it, false to
// exit the process at once.
using CloseHandler = bool (*)();
void set_close_handler(CloseHandler handler);

} // namespace platform::host::game_window