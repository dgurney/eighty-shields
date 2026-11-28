// The display the game sees: the modes it offers, a change of mode and the
// way back, and the game's resolution following the window.
#pragma once
#include <cstdint>
#include <optional>
#include <span>

namespace platform::display {

struct Mode {
	uint32_t width = 0, height = 0, bpp = 0, hz = 0;
};

// The modes offered, the one the display is in and the desktop's. Each makes
// the display first where it is not yet.
std::span<const Mode> modes();
Mode current_mode();
Mode desktop_mode();
// The display changed to `mode`: false where it offers no such mode.
bool set_mode(const Mode& mode);
void restore_desktop_mode();

// The game's resolution following the window. A window resize (or a script's
// `resize` step) marks a new size as wanted and posts a display change to
// wake a waiting game; nothing changes until the game, at a point where
// nothing on its screen depends on the old size, calls refit.
struct Size {
	uint32_t width, height;
};
// The display's size in its current mode (GetSystemMetrics(SM_CXSCREEN,
// SM_CYSCREEN)'s, indices 0 and 1); the display made first where it is not
// yet.
Size screen_size();
// Cheap; whether refit may have a new size.
bool fit_wanted();
// The display's desktop and current modes changed to the size wanted, which
// it returns, with a new screen buffer and the mouse kept inside it; nothing
// where the size is unchanged or there is no display. Main thread only.
std::optional<Size> refit();

} // namespace platform::display
