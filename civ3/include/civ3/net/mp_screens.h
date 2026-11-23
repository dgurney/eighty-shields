// The network game's waits for the screens and the units, and its run of
// the game's loop (civ3/net/mp_screens.cpp): what single player calls
// behind is_multiplayer, and the network game's poll and handlers.
#pragma once

#include "civ3/guest/native.h"
#include "civ3/net/mp_object.h"
#include "civ3/ui/main_screen.h"
#include "civ3/guest/view.h"

namespace civ3::net {

// (0x00469880, mp_pump) The screens a network game's step must not stay
// behind closed: the diplomacy form left, the advisors' closed where their
// screen agrees, the city screen, the Civilopedia, the demographics, the
// era's splash, the governor, the City View, the spaceship's, the wonder's
// movie and the wonders' screen closed, and the tile's menu dismissed.
void pump(rc::Cpu& c, MpObject self);
// (0x0046bbf0, screens_free) Whether no screen is up that the network
// game's messages wait for: neither the diplomacy form, the advisors (where
// `advisors_too`), mp_pump's screens, the tile's menu, the espionage screen,
// a spy's mission pending (globals::mp_espionage_pending, where `espionage_too`), the
// palace's view, the victory status nor the preferences, nor a popup that is
// not to show now (Popup::not_now); 1 or 0 in al.
bool screens_free(rc::Cpu& c, MpObject self, bool espionage_too, bool advisors_too);
// (0x004688f0, mp_unit_wait) The main screen's selection moved on in a
// network game: none where the screen player sits out or does not act now,
// nothing within two steps of the bar's start, else past the current unit
// where it has no hit points left to the next unit that has, and where none
// is current then, the units assembled and the next one with hit points and
// moves left and no escort duty selected and shown, unless the current
// unit can still move and no battle is shown on its tile; the main GUI
// refreshed where the selection changed.
void unit_wait(rc::Cpu& c, MpObject self);
// (0x004695f0, mp_run_game) The network game's loop until the game's end
// (victory::check) or the game's quit: the messages polled, the selection
// moved on (mp_unit_wait, or none with the preference), and once a step the
// run of the screen player's unit orders asked of the others (kind
// run_game) where it has none selected; then the deletions deferred.
void run_game(rc::Cpu& c, MpObject self);
// (0x004697b0, mp_check_current_combat) Whether a battle that the network
// object shows (MpObject::battles) is at (x, y): its unit's tile, its
// opponent's, or the tile its unit faces.
bool check_current_combat(rc::Cpu& c, MpObject self, int32_t x, int32_t y);

// (0x004da070, main_screen_ask_city_name) The name of the screen player's
// next city (players::next_city_name): in a network game taken as it is
// into globals::entered_text, with true, else asked in the game's popup
// (NEWCITY, at most 0x17 characters), true where the person accepts it.
bool ask_city_name(rc::Cpu& c, MainScreen self);

} // namespace civ3::net

CIV3_NATIVE(thiscall, civ3::net::pump, mp_pump);
CIV3_NATIVE(thiscall, civ3::net::screens_free, screens_free);
CIV3_NATIVE(thiscall, civ3::net::unit_wait, mp_unit_wait);
CIV3_NATIVE(thiscall, civ3::net::run_game, mp_run_game);
CIV3_NATIVE(thiscall, civ3::net::check_current_combat, mp_check_current_combat);
CIV3_NATIVE(thiscall, civ3::net::ask_city_name, main_screen_ask_city_name);
