#include "platform/clipboard.h"
#include "platform/cp1252.h"

#include <SDL3/SDL.h>

namespace platform::clipboard {
bool set(rc::Cpu&, std::string_view text) {
	return SDL_SetClipboardText(cp1252::to_utf8(text).c_str());
}

bool read(rc::Cpu&, const std::function<void(std::string_view)>& receive) {
	if (SDL_HasClipboardText()) {
		char* text = SDL_GetClipboardText();
		if (text) receive(cp1252::from_utf8(text));
		SDL_free(text);
	}
	return true;
}
}
