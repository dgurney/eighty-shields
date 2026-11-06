#include "platform/keyboard.h"

namespace platform::keyboard {

void translate([[maybe_unused]] SDL_KeyboardEvent& e) {
#ifdef SDL_PLATFORM_IOS
	static bool held[12];
	int n = -1;
	if (e.scancode >= SDL_SCANCODE_1 && e.scancode <= SDL_SCANCODE_0) n = e.scancode - SDL_SCANCODE_1;
	else if (e.scancode == SDL_SCANCODE_MINUS) n = 10;
	else if (e.scancode == SDL_SCANCODE_EQUALS) n = 11;
	if (n < 0) return;
	if (e.down) {
		if (!(e.mod & SDL_KMOD_GUI)) return;
		held[n] = true;
	} else {
		if (!held[n]) return;
		held[n] = false;
	}
	e.scancode = static_cast<SDL_Scancode>(SDL_SCANCODE_F1 + n);
	e.key = SDLK_F1 + static_cast<SDL_Keycode>(n);
	e.raw = static_cast<Uint16>(e.scancode); // iOS reports HID usages, which these equal
	// The game sees Cmd as the Windows key, which no function key's handler reads.
	e.mod &= static_cast<SDL_Keymod>(~SDL_KMOD_GUI);
#endif
}

} // namespace platform::keyboard
