// Loaders for control, popup, and cursor art sprites.
#pragma once

#include "civ3/guest/native.h"
#include "civ3/guest/view.h"

namespace civ3 {
struct Animator;
struct Window;
struct Surface;
}

namespace civ3::ui {

inline constexpr uint32_t cursors = 23;

// 0x00549d10: control frame styles, popup borders, and progress bar art.
void popup_load_art();
// 0x0054a550: city icons, exit/round buttons, scrollbars, sliders, and arrows.
void controls_load_art();
// 0x0054aec0: cursors, unit ovals, worked-tile mark, and animator cursor animation.
void cursors_load_art();
// 0x004f0640: load Art\Animations\Cursor\Cursor.ini into Animator::marker.
void animator_load_cursor(Animator* self);
// Background hook drawing a window's title onto its surface.
void popup_paint_background(Window* window, gaddr<const char> text, Surface* surface);

} // namespace civ3::ui

