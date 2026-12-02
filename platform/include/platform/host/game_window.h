// The game window's hooks for the rest of the platform: its place and
// painting for presentation, and the game's handler of a close.
#pragma once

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

// What a close does: true where the game handled or ignored it, false to
// exit the process at once.
using CloseHandler = bool (*)();
void set_close_handler(CloseHandler handler);

} // namespace platform::host::game_window
