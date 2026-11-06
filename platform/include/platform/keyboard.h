// Keys the host's keyboards lack. The iPad's have no function row, and iPadOS
// keeps the Globe key to itself, so there Cmd with the number row stands in:
// Cmd+1..9, 0 are F1..F10 and the two keys after 0 (- and = on US keys, + and ´
// on Nordic ones) are F11 and F12. Positions, not characters, so every layout
// gets the same chords. Other hosts' keys pass unchanged.
#pragma once

#include <SDL3/SDL.h>

namespace platform::keyboard {

// Rewrites `e` into the key it stands for. A release stays that key's release
// even when Cmd was let go first, so a function key is never left held.
void translate(SDL_KeyboardEvent& e);

} // namespace platform::keyboard
