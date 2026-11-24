// The art of the controls, the popups and the cursors, which the start-up
// and the title screen load (startup_load_art, interface_load_art,
// title_load_art): each picture read where the scenario resolves its path
// to another than it last read, and cut into the interface's global
// sprites (civ3/ui/art_statics.cpp's).
#pragma once

#include "civ3/guest/native.h"
#include "civ3/guest/view.h"

namespace civ3 {
struct Animator;
struct Window;
struct Surface;
}

namespace civ3::ui {

// The cursors that Art\CURSOR.PCX holds (cursor_sprites).
inline constexpr uint32_t cursors = 23;

// The popups' art (0x00549d10): the controls' three frame styles
// (Art\oldinterface.pcx), each one's pieces, its background and its table
// in control_styles; the popups' frame (Art\popupborders.pcx) and the
// progress bars' (art\ProgressBar.pcx).
void popup_load_art(rc::Cpu& c);

// The controls' art (0x0054a550): the city screen's icons, the exit
// button, the drop lists' arrows, the scroll bars' and sliders' pieces,
// the round buttons and the exit box.
void controls_load_art(rc::Cpu& c);

// The cursors' art (0x0054aec0): the cursors and their hot spots, the
// units' ovals and the mark of a tile worked elsewhere; then the
// animator's cursor animation.
void cursors_load_art(rc::Cpu& c);

// The animator's cursor animation (0x004f0640, its 0x193c) loaded from
// Art\Animations\Cursor\Cursor.ini.
void animator_load_cursor(rc::Cpu& c, Animator self);

// The popups' background hook (popup_background_hook, which forms
// take): a window's title drawn on its surface, in the window's title
// colours and font, clipped to the surface's bounds and indented by its
// title_indent, left, right or centred by its flags (0x10000, 0x40000);
// nothing without a text.
void popup_paint_background(rc::Cpu& c, Window window, gaddr<const char> text, Surface surface);

} // namespace civ3::ui

CIV3_NATIVE(cdecl, civ3::ui::popup_load_art, popup_load_art);
CIV3_NATIVE(cdecl, civ3::ui::controls_load_art, controls_load_art);
CIV3_NATIVE(cdecl, civ3::ui::cursors_load_art, cursors_load_art);
CIV3_NATIVE(thiscall, civ3::ui::animator_load_cursor, animator_load_cursor);
CIV3_NATIVE(cdecl, civ3::ui::popup_paint_background, popup_paint_background);
