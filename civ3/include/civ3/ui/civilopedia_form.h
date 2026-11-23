// The Civilopedia's form: its drawing, its buttons, its alphabet, its keys
// and its life.
#pragma once

#include "civ3/guest/native.h"
#include "civ3/ui/civilopedia.h"

namespace civ3::ui {

// The next entry of the shown one's kind, around from the last to the
// first (0x004cbe90); the main section for none shown, and nothing from
// the main section.
void civilopedia_next(rc::Cpu& c, Civilopedia self);

// The section the shown entry is of (0x004cbf00): an entry's section's
// head, a resources' head's resources, and from a head, none shown or an
// invalid entry the main section or the index.
void civilopedia_up(rc::Cpu& c, Civilopedia self);

// Slot 0x58: its own drawing. Its background (by the shown entry's kind,
// the first on a second page), its title, its alphabet, its buttons (the
// arrows lit only where they lead somewhere), and the entry's page with the
// button of its second page where it has a description; "Invalid Entry"
// for none shown.
void civilopedia_paint(rc::Cpu& c, Civilopedia self);

// Its alphabet drawn (0x004cc600): 26 letters, four in a row, the one the
// pointer is on lit, and the shown entry's (a head's list's chosen row's)
// marked.
void civilopedia_draw_alphabet(rc::Cpu& c, Civilopedia self);

// Slot 0x8c: a key. Escape closes it; left and right (and 4 and 6 of the
// number pad) go back and forward in the history; up (and 8) goes up. 1.
uint32_t civilopedia_key(rc::Cpu& c, Civilopedia self, uint32_t unused, int32_t key);

// Slot 0x74: a click. On a letter of the alphabet: the shown entry's
// section's head (the head itself, for one) opened at the letter. Off it,
// the lit letter put out.
void civilopedia_click(rc::Cpu& c, Civilopedia self, int32_t x, int32_t y);

// Slot 0x6c: the pointer moved: the letter it is on lit (with a sound), or
// the hand's cursor over a link of the page's text.
void civilopedia_move(rc::Cpu& c, Civilopedia self, int32_t x, int32_t y);

// Slots 0x164 and 0x160: a link of the page's text followed, by an entry's
// key (none shown where no entry has it) and by its place. 0.
uint32_t civilopedia_follow_key(rc::Cpu& c, Civilopedia self, uint32_t unused, gaddr<const char> key);
uint32_t civilopedia_follow(rc::Cpu& c, Civilopedia self, uint32_t unused, int32_t index);

// Slot 0xd4: a button (Civilopedia::ButtonId), each with its sound.
void civilopedia_button(rc::Cpu& c, Civilopedia self, int32_t id);

// Slot 0xe8: a scroll bar moved: its position kept, the form redrawn.
uint32_t civilopedia_scrolled(rc::Cpu& c, Civilopedia self, int32_t which, int32_t position);

// The Civilopedia closed (0x004cd590): its buttons hidden, its art and the
// history freed, its scroll bars reset, its window closed and the shown
// entry's page left.
void civilopedia_close(rc::Cpu& c, Civilopedia self);

// Its constructor and destructor (0x004d71c0, 0x004d73f0), its deleting
// destructor (slot 0, 0x004d77c0) and that of its surface's vtable
// (civilopedia_surface_vtable's slot 0xc, 0x004d73e0).
Civilopedia civilopedia_construct(rc::Cpu& c, Civilopedia self);
void civilopedia_destruct(rc::Cpu& c, Civilopedia self);
Civilopedia civilopedia_delete(rc::Cpu& c, Civilopedia self, uint32_t flags);
Civilopedia civilopedia_delete_from_surface(rc::Cpu& c, uint32_t surface, uint32_t flags);

} // namespace civ3::ui

CIV3_NATIVE(thiscall, civ3::ui::civilopedia_next, civilopedia_next);
CIV3_NATIVE(thiscall, civ3::ui::civilopedia_up, civilopedia_up);
CIV3_NATIVE(thiscall, civ3::ui::civilopedia_paint, civilopedia_paint);
CIV3_NATIVE(thiscall, civ3::ui::civilopedia_draw_alphabet, civilopedia_draw_alphabet);
CIV3_NATIVE(thiscall, civ3::ui::civilopedia_key, civilopedia_key);
CIV3_NATIVE(thiscall, civ3::ui::civilopedia_click, civilopedia_click);
CIV3_NATIVE(thiscall, civ3::ui::civilopedia_move, civilopedia_move);
CIV3_NATIVE(thiscall, civ3::ui::civilopedia_follow_key, civilopedia_follow_key);
CIV3_NATIVE(thiscall, civ3::ui::civilopedia_follow, civilopedia_follow);
CIV3_NATIVE(thiscall, civ3::ui::civilopedia_button, civilopedia_button);
CIV3_NATIVE(thiscall, civ3::ui::civilopedia_scrolled, civilopedia_scrolled);
CIV3_NATIVE(thiscall, civ3::ui::civilopedia_close, civilopedia_close);
CIV3_NATIVE(thiscall, civ3::ui::civilopedia_construct, civilopedia_construct);
CIV3_NATIVE(thiscall, civ3::ui::civilopedia_destruct, civilopedia_destruct);
CIV3_NATIVE(thiscall, civ3::ui::civilopedia_delete, civilopedia_delete);
CIV3_NATIVE(thiscall, civ3::ui::civilopedia_delete_from_surface, civilopedia_delete_from_surface);
