// The screens' start-up (civ3/ui/screens_start_up.cpp): what the scenario's
// start-up (civ3/game/start_up.cpp) asks of each global screen once, as the
// game starts, after their static constructors and before the main menu:
// their windows made over the screen of the size the scenario's run set,
// their parts placed around its middle, and their tables reset.
#pragma once

#include "civ3/game/map.h"
#include "civ3/game/palace.h"
#include "civ3/guest/native.h"
#include "civ3/ui/advisor_demographics.h"
#include "civ3/ui/advisors.h"
#include "civ3/ui/advisors_form.h"
#include "civ3/ui/aerial_view.h"
#include "civ3/ui/animator.h"
#include "civ3/ui/city_form.h"
#include "civ3/ui/diplomacy_form.h"
#include "civ3/ui/main_screen.h"
#include "civ3/ui/map_renderer.h"

namespace civ3::ui {

// The main screen (0x004e2b00): the preferences' ScrollSpeed; its window
// over the whole screen, the host's and shown, the popups' owner, opened;
// its surface given to the OpenGL renderer; its child form over the whole
// screen, filled with its surface's colour 0xc0 (0xff without a jgl
// surface) and opened without its paint; the child's text style white by
// jgl's pixels; then the animator's start-up.
void main_screen_init(rc::Cpu& c, MainScreen self);

// The animator's start-up (0x004ee9f0): QueryPerformanceFrequency's into
// its frequency.
void animator_init(rc::Cpu& c, Animator self);

// The advisors' form (0x0049db60): its window of 1024 by 768 in the screen's
// middle, a child of the main screen; no tooltip and no tab hovered; its
// fonts of size 10, plain and bold; its place, which each of its screens is
// given as its own place with the form as parent, then its slot 0x184 [what:
// not known]; the advisor's mood 0.
void advisors_init(rc::Cpu& c, AdvisorsForm self);

// The palace's view (0x0057b4d0): its rows cleared, each palace reset as
// palace_reset does, and the view's reset (0x3410 to -1) with the dword
// after it.
void palace_view_init(rc::Cpu& c, PalaceView self);

// The demographics screen (0x004fcfc0): its labels empty, no cities, each
// statistic -1.0 and unranked, no background. It returns 1.
bool demographics_init(rc::Cpu& c, Demographics self);

// The aerial view (0x00407940): its box at the screen's top right, its
// sprites' places cleared and its tables reset, its art released
// (aerial_view_release), and its two tables of -8 and -1 filled.
void aerial_view_init(rc::Cpu& c, AerialView self);

// The city screen (0x00416eb0): its window over the whole screen, a child of
// the main screen, closed; no row hovered and no cursor; the popups'
// lists reset [guess]; the units' scroll bar made, closed, with the list's
// bar; its art's eras forgotten; City Screen\background.pcx resolved and,
// where its path differs from the one kept, kept, read and cut into the
// background's sprite; its boxes placed around the screen's middle by the
// background's size and the city's size (none at start-up); the production
// queue's window placed, its 0x64f0 sprite drawn into it; then made.
void city_form_init(rc::Cpu& c, CityForm self);

// The diplomacy screen (0x005049d0): its window over the whole screen, a
// child of the main screen; its 16 boxes [guess]; the leader's surface of
// 200 by 240; the chat field made, empty, of 0x104 characters, focused, in
// colours by jgl's pixels and a font of size 16, with a padding of 4; its
// tables of what can be traded of the cities and the units made anew.
void diplomacy_form_init(rc::Cpu& c, DiplomacyForm self);

// What the advisors say (0x0042b260): its text and each advisor's word
// emptied, the kind of the foreign advisor's next word and each advisor's
// count 0.
void advisor_words_init(rc::Cpu& c, AdvisorWords self);

// The map's renderer (0x004c3080): a surface of `width` by `height` at 16
// bits, its place on the screen from (left, top), the map it draws
// (map_renderer_set_map, its slot 0x114), and its 0x3e94 cleared.
void map_renderer_init(rc::Cpu& c, MapRenderer self, int32_t left, int32_t top, int32_t width, int32_t height,
                       Map map);

} // namespace civ3::ui

CIV3_NATIVE(thiscall, civ3::ui::main_screen_init, main_screen_init);
CIV3_NATIVE(thiscall, civ3::ui::animator_init, animator_init);
CIV3_NATIVE(thiscall, civ3::ui::advisors_init, advisors_init);
CIV3_NATIVE(thiscall, civ3::ui::palace_view_init, palace_view_init);
CIV3_NATIVE(thiscall, civ3::ui::demographics_init, demographics_init);
CIV3_NATIVE(thiscall, civ3::ui::aerial_view_init, aerial_view_init);
CIV3_NATIVE(thiscall, civ3::ui::city_form_init, city_form_init);
CIV3_NATIVE(thiscall, civ3::ui::diplomacy_form_init, diplomacy_form_init);
CIV3_NATIVE(thiscall, civ3::ui::advisor_words_init, advisor_words_init);
CIV3_NATIVE(thiscall, civ3::ui::map_renderer_init, map_renderer_init);
