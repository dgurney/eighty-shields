// Touch screens and pens as a mouse. SDL's own mouse made of them is off
// (src/main.cpp), and a pen's tip comes as a touch (SDL's SDL_PEN_TOUCHID):
// what a contact means is decided here (platform/gesture.h), before the game
// sees a button, so that a right click never starts as a left one.
//
// Times are microseconds of the caller's clock (platform::clock, so that a
// scripted session's long press comes out the same in deterministic mode).
#pragma once

#include <SDL3/SDL.h>

#include <cstdint>
#include <vector>

namespace platform::touch {

// Whether `ev` is touch input, which handle takes.
bool is_input(const SDL_Event& ev);
// The mouse input `ev` makes, as SDL mouse events in window coordinates
// (motion and button events only, their `which` SDL_TOUCH_MOUSEID, or the
// touch device's id for one SDL doesn't know), appended to `out`; `now_us` is when it
// happened, so that a long press due before it fires first. A touch pad's
// fingers are not touch input: SDL makes its mouse of them as before.
void handle(const SDL_Event& ev, uint64_t now_us, std::vector<SDL_Event>& out);
// A long press that has come due.
void tick(uint64_t now_us, std::vector<SDL_Event>& out);
// When tick next has something to do (UINT64_MAX: nothing).
uint64_t deadline_us();
// Focus lost: a held button comes up, and the contacts down are forgotten.
void cancel(std::vector<SDL_Event>& out);

} // namespace platform::touch
