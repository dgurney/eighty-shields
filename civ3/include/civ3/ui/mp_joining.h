// The popup that a join shows while the network layer connects to the
// session (the global `mp_joining`): "Attempting to Connect to Multiplayer
// Game." and the seconds left of twenty, with a cancel button. The lobby
// joins a game of its list with it, and the setup screen a session at an
// address (Direct IP) or the one it was given. The connect's result ends it,
// as do the time running out, ESC and the button; a join that neither
// connected nor was cancelled is tried again.
#pragma once

#include "civ3/engine/flc.h"
#include "civ3/guest/native.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/regions.h"
#include "civ3/guest/view.h"

namespace civ3 {

// The popup (vtables 0x00666b50 and, of its surface, 0x00666b3c).
struct MpJoining : Form {
	Vtable class_vtable() const override;
	Vtable surface_class() const override;
	void delete_instance(uint32_t) override;
	uint32_t is_running_modal() override;
	uint32_t invoke_button(int32_t) override;
	uint32_t key_down(uint32_t, int32_t) override;
	void paint() override;
	void delete_owned(uint32_t) override;
	Button cancel_button;       // 0x574
	Sprite cancel_sprites[3];   // 0xc48, the button's images
	UiRect rect;                // 0xccc, the popup's place, centred on the screen
	// The connect's state as the network layer gives it: above 0 while it
	// goes on (the poll asks again, 0x0047b2b2), 0 once it connected and an
	// error below 0 (DirectPlay's HRESULTs, 0x0049ad80).
	int32_t connect;                   // 0xcdc
	uint32_t started;                  // 0xce0, timeGetTime's as it was set up
	int32_t seconds;                   // 0xce4, the seconds since, as the last poll counted them
	// The joins tried, which the joins by address pass the network layer
	// (0x0047afbd, 0x0047aeca) and count (0x0047afd6); 0 from the
	// constructor and never reset.
	int32_t attempts;                  // 0xce8
	// Whether it connected (1 from the set-up, 0 once the time is up, the
	// connect failed or the player cancelled), and whether the player
	// cancelled.
	uint8_t connected;                 // 0xcec
	uint8_t cancelled;                 // 0xced
	uint8_t pad_cee[2];
	CIV3_FIELDS(cancel_button, cancel_sprites, rect, connect, started, seconds, attempts, connected, cancelled)

	// The seconds it waits for the connect.
	static constexpr int32_t timeout = 20;

	// (0x0047aea0, mp_connect_direct) The session at `address` joined as `name`
	// (the records emptied first), "IP is <address>, name is <name>" appended to
	// IPLogfile.txt, and the popup run until the connect ends it. The line is
	// made in 0x100 bytes of the original's frame, right below its return address
	// (its sprintf at 0x0047af15), which an address and a name of 239 characters
	// or more together overrun, the original then returning to an address of the
	// line's text; the rewrite sizes its buffer to fit the full line. Where it
	// did not connect and nobody cancelled, the connect cancelled and the join
	// tried again, on the other port, until one of them; the connect cancelled
	// after a cancel too. Whether it connected.
	uint8_t connect_direct(const char* name, const char* address);

	// The destructor (0x0047abb0): its vtables, its sprites', its button's
	// (inlined: its vtables, its members' and its base's) and its form's.
	void destruct();
	// The set-up (0x0047ac50): its window, centred on the screen over the main
	// screen; the cancel button's images from the Civilopedia's description
	// box, the button "Cancel" below the text; the clock started, connected
	// until it is not and nothing cancelled.
	void setup();
	// The join of the lobby's game `game` (0x0047ae40), as `player`: the
	// players' records cleared, the network layer's join started, and the
	// popup set up and run. Whether it connected.
	uint8_t run_listed(const char* player, int32_t game);
	// The join of the session at the IPv4 address `ip` (0x0047afa0, its bytes
	// in order from the lowest), as `player`: the same, with the joins tried; a
	// join that neither connected nor was cancelled is called off and tried
	// again, a cancelled one called off. Whether it connected.
	uint8_t run_address(const char* player, uint32_t ip);
	// A key (slot 0x8c): ESC cancels. 1.
	int32_t on_key(int32_t unused, int32_t key);
	// A button's press (slot 0xd4): the popup ended, cancelled where it is the
	// cancel button's (0).
	void on_button(int32_t id);
	// A poll (slot 0x118): the seconds counted and drawn when they change; the
	// popup closed, not connected, once the time is up or the connect failed,
	// and connected once it did; then the network layer asked again while the
	// connect goes on. 1.
	int32_t poll();
};

namespace ui {

// The constructor (0x0047ab10): its form's, its button's and its sprites',
// its vtables and no join tried. Its `this`. The static constructor
// (0x0047aae0) constructs the global with it and gives atexit its
// destructor (0x0047ab00).
MpJoining* mp_joining_construct(MpJoining* self);

// The static constructor of the global, in the C runtime's table of
// initialisers: the constructor, and atexit given the static destructor,
// whose result it returns; and that destructor, which exit calls.
int32_t mp_joining_static_initialize();
void mp_joining_static_destroy();

} // namespace ui
} // namespace civ3

