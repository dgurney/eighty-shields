// Clipboard text in the game's Windows-1252 encoding.
#pragma once

#include <functional>
#include <string_view>

namespace rc { struct Cpu; }

namespace platform::clipboard {
bool set(rc::Cpu& c, std::string_view text);
// Calls receive while the clipboard is open if text is available.
// The return value says whether the clipboard could be opened.
bool read(rc::Cpu& c, const std::function<void(std::string_view)>& receive);
}
