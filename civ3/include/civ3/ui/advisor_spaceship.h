// The spaceship screen (F10): a form with the ten parts of the spaceship, what
// builds each and a map of its hot spots (the surface at 0x574: a part's index,
// or 0xfc to 0xfe for its buttons, by pixel).
#pragma once

#include "civ3/guest/native.h"
#include "civ3/ui/controls.h"

namespace civ3 { struct MpObject; }

namespace civ3::ui {

Form the_spaceship_screen();

// Its opening (where the rules allow a space race): its art loaded and its
// parts filled in, shown and run until closed, unless all parts are built
// and it is not `locked` (opened by the launch, which no key closes); the
// key kept that closed it is then posted to the main screen.
void spaceship_screen_update(Form self, bool locked);
void spaceship_screen_close(Form self);
void spaceship_screen_fill(Form self);
// Its hot spots' map marked (0x005a3b20).
void spaceship_screen_mark_hot_spots(Form self);
// Its art loaded (0x005a3470).
void spaceship_screen_load(Form self);
// The parts' colours and fades for this frame: a part is brighter under the
// mouse, and fades in and out for 8 and 16 ticks as the mouse enters and leaves.
void spaceship_screen_animate(Form self);
// Its paint: its background, launch and close buttons, heads, the parts built
// and their rows with who builds each, and each row's hot spot.
void spaceship_screen_draw(Form self);
// The mouse over a hot spot: its cursor and sound, and the parts' fades.
void spaceship_screen_mouse_move(Form self, int32_t x, int32_t y);
// Escape, Enter and the function keys but F10 close it, the latter kept
// (0xda8) for what opened the screen, unless it is locked (0xe57).
int32_t spaceship_screen_key(Form self, uint32_t modifiers, int32_t key);
// The links of its Civilopedia's text.
int32_t spaceship_screen_open_page(Form self, uint32_t modifiers, gaddr<const char> page);
int32_t spaceship_screen_show_entry(Form self, uint32_t modifiers, uint32_t entry);
// A click on a hot spot: its button, or a part not built: the player chooses
// a city to build it, then whether it replaces what the city builds, is
// added to its queue or goes first; a part no city can build shows its page.
void spaceship_screen_click(Form self, int32_t x, int32_t y);
// A right click: the page of the spaceship's, or of the part's.
void spaceship_screen_right_click(Form self, int32_t x, int32_t y);
// Its button: launch where all parts are built, else a buzzer; close; and
// the parts of the players it knows of.
void spaceship_screen_button(Form self, int32_t id);
void spaceship_screen_parts_popup(Form self);
// Its constructor and destructor.
Form spaceship_screen_construct(Form self);
void spaceship_screen_destruct(Form self);
Form spaceship_screen_delete(Form self, uint32_t flags);
// The same through the vtable of the form's surface, at 0x274.
Form spaceship_screen_part_delete(Surface surface, uint32_t flags);
// The network's message of a player's choice in that popup (0x65).
void mp_send_spaceship_choice(MpObject self, int32_t city, int32_t from, int32_t slot, int32_t building, int32_t choice);

} // namespace civ3::ui

