// A city's citizens and production as the city screen, the domestic advisor
// and the main screen change them (civ3/ui/city_citizens.cpp,
// civ3/ui/city_production_menu.cpp), `this` the city.
#pragma once

#include "civ3/game/city.h"
#include "civ3/guest/native.h"
#include "civ3/ui/context_menu.h"
#include "civ3/ui/picker.h"

namespace civ3::ui {

// The tile `index` of the city's area (0 its own) toggled (0x004bb950):
// nothing off the map. The governor's control of the citizens given up,
// unless the player keeps it (a network game asks no one). The city's own
// tile reassigns the citizens. A tile it works: its first worker (of those
// who neither resist nor specialize) made a specialist of the best kind, or
// none. A tile no city works, which the city controls: the tile it gives up
// first let go of by its worker (its yields recomputed) where it has no
// specialists, else its specialists reset; then its citizens set to work
// the tile.
void city_toggle_tile(rc::Cpu& c, City self, int32_t index);

// A specialist's kind cycled (0x004bed80; the pointer's place unused, the
// citizen and the form shown): nothing for a citizen of the default kind.
// The governor's control of the citizens given up, unless the player keeps
// it (outside a network game, the bit cleared). The next kind after the
// citizen's, round the kinds but the last, that is not the default and the
// owner can have: in a network game sent to the host; else the citizen's,
// the food its citizens eat (less the resisting ones), its yields and
// happiness recomputed, and the form refreshed. Whether a kind was found,
// which no caller reads.
bool city_cycle_specialist_type(rc::Cpu& c, City self, int32_t x, int32_t y, Citizen citizen, uint32_t form);

// A citizen's menu (0x004bf080; the pointer's place, the citizen and
// whether to offer its conversion), on the popup form: its conversion to a
// specialist where offered to one who does not resist, and its draft where
// the city can draft it. A draft: in a network game sent to the host, else
// the city's. A conversion: the popup of the kinds (but the citizen's and
// the default) that the owner can have. A specialist of the kind chosen:
// sent to the host, or its kind and the city's yields. A worker: the city's
// worker of the tile it gives up first made a specialist of the kind (sent
// to the host where it is another than the citizen): the citizen when it
// is that worker; else the two let go of their tiles (the city's food,
// yields and happiness recomputed), the citizen made the specialist, and
// the citizen's tile taken by the first worker without one (the city's
// yields recomputed).
void city_citizen_menu(rc::Cpu& c, City self, int32_t x, int32_t y, Citizen citizen, bool offer);

// A city's production menu (0x004b6050), which the main screen opens on a
// city into `menu`: the city's order first, then the units it can build, by
// era (that of the advance each needs, the first's for none) and in each by
// land, sea and air, then the improvements: the plain ones, those of the
// capitalization's kind, the wonders, the small wonders and the
// spaceship's parts. Each item is its name with its turns at the city's
// production (none where it makes no shields), its id the Civilopedia's
// link of its entry and its icon: a unit's, in the screen player's
// colours, or an improvement's of the city screen. The rows are those of
// the city screen's production list (city_form_production_open), but for
// the order, which comes first here.
void city_production_menu(rc::Cpu& c, City self, ContextMenu menu);

// The same items without icons in `picker` (0x004b74d0), the order chosen:
// the choices of the production-done popup (city_show_production_done).
// A city with no order (the AI's choice for one that can build none of
// what it looks at: ai_set_production) chooses none, where the original
// passes picker_select a local nothing set (docs/re/departures.md, "The
// production picker's choice without an order").
void city_production_picker(rc::Cpu& c, City self, Picker picker);

} // namespace civ3::ui

CIV3_NATIVE(thiscall, civ3::ui::city_toggle_tile, city_toggle_tile);
CIV3_NATIVE(thiscall, civ3::ui::city_cycle_specialist_type, city_cycle_specialist_type);
CIV3_NATIVE(thiscall, civ3::ui::city_citizen_menu, city_citizen_menu);
CIV3_NATIVE(thiscall, civ3::ui::city_production_menu, city_production_menu);
CIV3_NATIVE(thiscall, civ3::ui::city_production_picker, city_production_picker);
