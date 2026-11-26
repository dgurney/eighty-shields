// The popup that the lobby shows while it connects to GameSpy (the global
// `gamespy_connecting`): "Attempting to Connect to GameSpy." and the
// seconds left of two minutes, with a cancel button. The connect's callback
// ends it, as do a connection, the time running out, ESC and the button.
// GameSpy is dropped (civ3/libs/gamespy.cpp): its connect fails on the
// first think, so the popup ends on its first poll.
#pragma once

#include "civ3/engine/flc.h"
#include "civ3/guest/native.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/regions.h"
#include "civ3/guest/view.h"

namespace civ3 {

// The popup (vtables 0x0066ccf0 and, of its surface, 0x0066ccdc), 0xcec
// bytes.
struct GamespyConnectingLayout {
	embed<Form> form;                  // 0x000
	embed<Button> cancel_button;       // 0x574
	embed<Sprite> cancel_sprites[3];   // 0xc48, the button's images
	embed<UiRect> rect;                // 0xccc, the popup's place, centred on the screen
	uint32_t started;                  // 0xcdc, timeGetTime's as it was set up
	int32_t seconds;                   // 0xce0, the seconds since, as the last poll counted them
	// Whether it connected (the connect's callback's success, 0 on a
	// cancel or once the time is up), and whether the callback came.
	uint8_t connected;                 // 0xce4
	uint8_t answered;                  // 0xce5
	uint8_t pad_ce6[2];
	int32_t success;                   // 0xce8, the callback's
};
static_assert(offsetof(GamespyConnectingLayout, cancel_button) == 0x574);
static_assert(offsetof(GamespyConnectingLayout, cancel_sprites) == 0xc48);
static_assert(offsetof(GamespyConnectingLayout, rect) == 0xccc);
static_assert(offsetof(GamespyConnectingLayout, started) == 0xcdc);
static_assert(offsetof(GamespyConnectingLayout, seconds) == 0xce0);
static_assert(offsetof(GamespyConnectingLayout, connected) == 0xce4);
static_assert(offsetof(GamespyConnectingLayout, answered) == 0xce5);
static_assert(offsetof(GamespyConnectingLayout, success) == 0xce8);
static_assert(sizeof(GamespyConnectingLayout) == 0xcec);

struct GamespyConnecting : View<GamespyConnecting, GamespyConnectingLayout> {
	using View::View;
	CIV3_FIELDS(form, cancel_button, cancel_sprites, rect, started, seconds, connected, answered, success)

	// The seconds it waits for the connect.
	static constexpr int32_t timeout = 120;
};

CIV3_GLOBAL(the_gamespy_connecting, gamespy_connecting, GamespyConnecting);

namespace ui {

// The constructor (0x0053a160): its form's, its button's and its sprites',
// then its vtables. Its `this`. The static constructor (0x0053a130)
// constructs the global with it and gives atexit its destructor
// (0x0053a150).
GamespyConnecting gamespy_connecting_construct(rc::Cpu& c, GamespyConnecting self);
// The destructor (0x0053a200): its vtables, its sprites', its button's
// (inlined: its vtables, its members' and its base's) and its form's.
void gamespy_connecting_destruct(rc::Cpu& c, GamespyConnecting self);
// The set-up (0x0053a2a0): its window, centred on the screen over the main
// screen; the cancel button's images from the Civilopedia's description
// box, the button "Cancel" below the text; and the clock started, nothing
// answered yet.
void gamespy_connecting_setup(rc::Cpu& c, GamespyConnecting self);
// The connect run (0x0053a490), from the lobby with the player's `nick`:
// the popup set up, the peer's connect started (gamespy_connecting_answer
// its callback), and the popup opened and run unless the callback came
// already. Whether it connected.
uint8_t gamespy_connecting_run(rc::Cpu& c, GamespyConnecting self, gaddr<const char> nick);
// The connect's callback (0x0053a4f0), whose `peer` and `param` it does
// not read: the answer kept, and the popup closed and its modal loop left.
void gamespy_connecting_answer(rc::Cpu& c, uint32_t peer, int32_t success, gaddr<void> param);

// The popup drawn (slot 0x58): its frame, its text and the seconds left.
void gamespy_connecting_draw(rc::Cpu& c, GamespyConnecting self);
// A key (slot 0x8c): ESC cancels. 1.
int32_t gamespy_connecting_on_key(rc::Cpu& c, GamespyConnecting self, int32_t unused, int32_t key);
// A button's press (slot 0xd4): the popup ended, cancelled where it is the
// cancel button's (0).
void gamespy_connecting_on_button(rc::Cpu& c, GamespyConnecting self, int32_t id);
// A poll (slot 0x118): the peer's think, the seconds counted and drawn
// when they change, and the popup closed once the peer is connected or
// the time is up. 1.
int32_t gamespy_connecting_poll(rc::Cpu& c, GamespyConnecting self);

GamespyConnecting gamespy_connecting_delete(rc::Cpu& c, GamespyConnecting self, uint32_t flags);

GamespyConnecting gamespy_connecting_base_delete(rc::Cpu& c, Surface base, uint32_t flags);

} // namespace ui
} // namespace civ3

CIV3_NATIVE(thiscall, civ3::ui::gamespy_connecting_construct, gamespy_connecting_construct);
CIV3_NATIVE(thiscall, civ3::ui::gamespy_connecting_destruct, gamespy_connecting_destruct);
CIV3_NATIVE(thiscall, civ3::ui::gamespy_connecting_setup, gamespy_connecting_setup);
CIV3_NATIVE(thiscall, civ3::ui::gamespy_connecting_run, gamespy_connecting_run);
CIV3_NATIVE(cdecl, civ3::ui::gamespy_connecting_answer, gamespy_connecting_answer);
CIV3_NATIVE(thiscall, civ3::ui::gamespy_connecting_draw, gamespy_connecting_draw);
CIV3_NATIVE(thiscall, civ3::ui::gamespy_connecting_on_key, gamespy_connecting_on_key);
CIV3_NATIVE(thiscall, civ3::ui::gamespy_connecting_on_button, gamespy_connecting_on_button);
CIV3_NATIVE(thiscall, civ3::ui::gamespy_connecting_poll, gamespy_connecting_poll);
CIV3_NATIVE(thiscall, civ3::ui::gamespy_connecting_delete, gamespy_connecting_delete);
CIV3_NATIVE(thiscall, civ3::ui::gamespy_connecting_base_delete, gamespy_connecting_base_delete);
