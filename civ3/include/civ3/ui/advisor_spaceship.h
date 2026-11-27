// The spaceship screen (F10): a form with the ten parts of the spaceship, what
// builds each and a map of its hot spots (the surface at 0x574: a part's index,
// or 0xfc to 0xfe for its buttons, by pixel).
#pragma once

#include "civ3/guest/native.h"
#include "civ3/ui/controls.h"

namespace civ3 { struct MpObject; }

namespace civ3::ui {

Form the_spaceship_screen(GlobalMemory memory);

// Its opening (where the rules allow a space race): its art loaded and its
// parts filled in, shown and run until closed, unless all parts are built
// and it is not `locked` (opened by the launch, which no key closes); the
// key kept that closed it is then posted to the main screen.
void spaceship_screen_update(rc::Cpu& c, Form self, bool locked);
void spaceship_screen_close(rc::Cpu& c, Form self);
void spaceship_screen_fill(rc::Cpu& c, Form self);
// Its hot spots' map marked (0x005a3b20).
void spaceship_screen_mark_hot_spots(rc::Cpu& c, Form self);
// Its art loaded (0x005a3470).
void spaceship_screen_load(rc::Cpu& c, Form self);
// The parts' colours and fades for this frame: a part is brighter under the
// mouse, and fades in and out for 8 and 16 ticks as the mouse enters and leaves.
void spaceship_screen_animate(rc::Cpu& c, Form self);
// Its paint: its background, launch and close buttons, heads, the parts built
// and their rows with who builds each, and each row's hot spot.
void spaceship_screen_draw(rc::Cpu& c, Form self);
// The mouse over a hot spot: its cursor and sound, and the parts' fades.
void spaceship_screen_mouse_move(rc::Cpu& c, Form self, int32_t x, int32_t y);
// Escape, Enter and the function keys but F10 close it, the latter kept
// (0xda8) for what opened the screen, unless it is locked (0xe57).
int32_t spaceship_screen_key(rc::Cpu& c, Form self, uint32_t modifiers, int32_t key);
// The links of its Civilopedia's text.
int32_t spaceship_screen_open_page(rc::Cpu& c, Form self, uint32_t modifiers, gaddr<const char> page);
int32_t spaceship_screen_show_entry(rc::Cpu& c, Form self, uint32_t modifiers, uint32_t entry);
// A click on a hot spot: its button, or a part not built: the player chooses
// a city to build it, then whether it replaces what the city builds, is
// added to its queue or goes first; a part no city can build shows its page.
void spaceship_screen_click(rc::Cpu& c, Form self, int32_t x, int32_t y);
// A right click: the page of the spaceship's, or of the part's.
void spaceship_screen_right_click(rc::Cpu& c, Form self, int32_t x, int32_t y);
// Its button: launch where all parts are built, else a buzzer; close; and
// the parts of the players it knows of.
void spaceship_screen_button(rc::Cpu& c, Form self, int32_t id);
void spaceship_screen_parts_popup(rc::Cpu& c, Form self);
// Its constructor and destructor.
Form spaceship_screen_construct(rc::Cpu& c, Form self);
void spaceship_screen_destruct(rc::Cpu& c, Form self);
Form spaceship_screen_delete(rc::Cpu& c, Form self, uint32_t flags);
// The same through the vtable of the form's surface, at 0x274.
Form spaceship_screen_part_delete(rc::Cpu& c, Surface surface, uint32_t flags);
// The network's message of a player's choice in that popup (0x65).
void mp_send_spaceship_choice(rc::Cpu& c, MpObject self, int32_t city, int32_t from, int32_t slot, int32_t building, int32_t choice);

} // namespace civ3::ui

CIV3_NATIVE(thiscall, civ3::ui::spaceship_screen_update, spaceship_screen_update);
CIV3_NATIVE(thiscall, civ3::ui::spaceship_screen_close, spaceship_screen_close);
CIV3_NATIVE(thiscall, civ3::ui::spaceship_screen_fill, spaceship_screen_fill);
CIV3_NATIVE(thiscall, civ3::ui::spaceship_screen_mark_hot_spots, spaceship_screen_mark_hot_spots);
CIV3_NATIVE(thiscall, civ3::ui::spaceship_screen_load, spaceship_screen_load);
CIV3_NATIVE(thiscall, civ3::ui::spaceship_screen_animate, spaceship_screen_animate);
CIV3_NATIVE(thiscall, civ3::ui::spaceship_screen_draw, spaceship_screen_draw);
CIV3_NATIVE(thiscall, civ3::ui::spaceship_screen_mouse_move, spaceship_screen_mouse_move);
CIV3_NATIVE(thiscall, civ3::ui::spaceship_screen_key, spaceship_screen_key);
CIV3_NATIVE(thiscall, civ3::ui::spaceship_screen_open_page, spaceship_screen_open_page);
CIV3_NATIVE(thiscall, civ3::ui::spaceship_screen_show_entry, spaceship_screen_show_entry);
CIV3_NATIVE(thiscall, civ3::ui::spaceship_screen_click, spaceship_screen_click);
CIV3_NATIVE(thiscall, civ3::ui::spaceship_screen_right_click, spaceship_screen_right_click);
CIV3_NATIVE(thiscall, civ3::ui::spaceship_screen_button, spaceship_screen_button);
CIV3_NATIVE(thiscall, civ3::ui::spaceship_screen_parts_popup, spaceship_screen_parts_popup);
CIV3_NATIVE(thiscall, civ3::ui::spaceship_screen_construct, spaceship_screen_construct);
CIV3_NATIVE(thiscall, civ3::ui::spaceship_screen_destruct, spaceship_screen_destruct);
CIV3_NATIVE(thiscall, civ3::ui::spaceship_screen_delete, spaceship_screen_delete);
CIV3_NATIVE(thiscall, civ3::ui::spaceship_screen_part_delete, spaceship_screen_part_delete);
CIV3_NATIVE(thiscall, civ3::ui::mp_send_spaceship_choice, mp_send_spaceship_choice);
