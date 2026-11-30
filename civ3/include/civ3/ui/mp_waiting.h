// The popup that a network game shows while it waits for its players (the
// global `mp_wait_dialog`): "Waiting for players." or "Waiting on Player #%d
// (%s).", with the seconds left of a minute. After half a minute it shows
// its button "Drop Player" where it waits on one player; at a minute, or at
// the button, it drops the player it waits on (or this machine's, where it
// waits for all). The network game's poll opens it (0x0046eaff) and closes
// it (0x00468bc7, 0x0046eab5); its set-up (0x0047d940), run (0x0047db00)
// and close (0x0047de70) are driven by received messages.
#pragma once

#include "civ3/engine/flc.h"
#include "civ3/guest/native.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/regions.h"
#include "civ3/guest/view.h"

namespace civ3 {

// The popup (vtables 0x00666e78 and, of its surface, 0x00666e60).
struct MpWaiting : Form {
	Vtable class_vtable() const override;
	Vtable surface_class() const override;
	void delete_instance(uint32_t) override;
	uint32_t is_running_modal() override;
	uint32_t invoke_button(int32_t) override;
	uint32_t key_down(uint32_t, int32_t) override;
	void paint() override;
	void delete_owned(uint32_t) override;
	Button drop_button;         // 0x574
	Sprite drop_sprites[3];     // 0xc48, the button's images
	// The player it waits on, which its run sets (0x0047db07), or -1 for
	// all of them.
	int32_t player;                    // 0xccc
	UiRect rect;                // 0xcd0, the popup's place
	uint32_t started;                  // 0xce0, timeGetTime's as it was set up
	int32_t seconds;                   // 0xce4, the seconds since, as the last poll counted them
	CIV3_FIELDS(drop_button, drop_sprites, player, rect, started, seconds)

	// The seconds it waits, and those after which it offers to drop the
	// player.
	static constexpr int32_t timeout = 60, offer = 30;
	// The widest its first line is drawn, in pixels.
	static constexpr int32_t line_width = 0x118;
};



// The dialog that waits for a machine that has not replied
// (globals::mp_wait_dialog), a form: its Drop Player button and the
// button's three pictures, cut from the Civilopedia's description box
// (mp_wait_dialog_build), the player it waits for, its rectangle and when it
// opened.
struct MpWaitDialog {
	static constexpr bool partial = true;

	Form form;                  // 0x000
	Button drop;                // 0x574
	Sprite drop_images[3];      // 0xc48
	// The player waited for, -1 for every one (mp_wait_dialog_open), for
	// whom alone the dialog has its button.
	int32_t player;                    // 0xccc
	int32_t rect[4];                   // 0xcd0, its left, top, right and bottom
	uint32_t opened_at;                // 0xce0, timeGetTime's
	int32_t unknown_ce4;               // 0xce4, cleared as it is built [what: who reads it]
	CIV3_FIELDS(form, drop, drop_images, player, rect, opened_at, unknown_ce4)
};



namespace ui {

// The constructor (0x0047d800): its form's, its button's and its sprites',
// then its vtables. Its `this`. The static constructor (0x0047d7d0)
// constructs the global with it and gives atexit its destructor
// (0x0047d7f0).
MpWaiting* mp_waiting_construct(MpWaiting* self);
// The destructor (0x0047d8a0): its vtables, its sprites', its button's
// (inlined: its vtables, its members' and its base's) and its form's.
void mp_waiting_destruct(MpWaiting* self);
// The popup drawn (slot 0x58): its frame, whom it waits on, cut to its
// width with "..." where it is wider, and the seconds left.
void mp_waiting_draw(MpWaiting* self);
// A key (slot 0x8c), which it ignores. 1.
int32_t mp_waiting_on_key(MpWaiting* self, int32_t unused, int32_t key);
// A button's press (slot 0xd4): the drop button's (0) drops the player;
// any ends the popup.
void mp_waiting_on_button(MpWaiting* self, int32_t id);
// A poll (slot 0x118): the network game's poll, the seconds counted and
// drawn when they change, the drop button shown after half a minute where
// it waits on one player, and the player dropped and the popup ended at a
// minute. 1.
int32_t mp_waiting_poll(MpWaiting* self);

// The deleting destructor (its vtable's slot 0): the destructor, and the
// memory freed where `flags` has 1. Its `this`. The same from its surface's
// vtable (0x00666e60, slot 0xc), the object 0x274 before the surface.
MpWaiting* mp_waiting_delete(MpWaiting* self, int32_t flags);
MpWaiting* mp_waiting_delete_from_surface(Surface* surface, int32_t flags);
// The static constructor of the global, in the C runtime's table of
// initialisers: the constructor, and atexit given the static destructor,
// whose result it returns; and that destructor, which exit calls.
int32_t mp_waiting_static_initialize();
void mp_waiting_static_destroy();

} // namespace ui
} // namespace civ3

