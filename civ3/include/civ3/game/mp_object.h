// The network game's object (the global mp_object, C3X's p_mp_object), as
// far as the senders of its messages read it.
#pragma once

#include "civ3/override.h"
#include "civ3/view.h"

namespace civ3 {

struct MpObjectLayout {
	static constexpr bool partial = true;

	uint8_t pad0[0x20];
	// The turn's progress that the players' panel's bar shows, from `from`
	// to `to` (main_gui_draw_players_panel) [what: of what], and the
	// game's clock in ms, which the panel adds the time since
	// `clock_started` to as it draws.
	int32_t progress;                  // 0x20
	int32_t clock;                     // 0x24
	uint8_t pad1[0x30 - 0x28];
	int32_t progress_from;             // 0x30
	int32_t progress_to;               // 0x34
	uint8_t pad2[0x39 - 0x38];
	uint8_t unknown_39;                // 0x39, the panel marks the screen player's row in a game of kind 1 where it is set [what: not known]
	uint8_t pad3[0x424 - 0x3a];
	uint8_t dropped[9];                // 0x424, by player (1 to 8): the panel writes its name in red [guess: dropped from the game]
	uint8_t pad4[0x2060 - 0x42d];
	// The state of its connection, of which the senders test only whether
	// it is above `up_from`: most kinds of messages go out only then.
	int32_t connection_state;          // 0x2060
	uint8_t pad5[0x2078 - 0x2064];
	uint32_t clock_started;            // 0x2078, timeGetTime's when the clock last ran on, or 0 while it stands
};
static_assert(offsetof(MpObjectLayout, progress) == 0x20);
static_assert(offsetof(MpObjectLayout, progress_to) == 0x34);
static_assert(offsetof(MpObjectLayout, unknown_39) == 0x39);
static_assert(offsetof(MpObjectLayout, dropped) == 0x424);
static_assert(offsetof(MpObjectLayout, connection_state) == 0x2060);
static_assert(offsetof(MpObjectLayout, clock_started) == 0x2078);

struct MpObject : View<MpObject, MpObjectLayout> {
	using View::View;
	CIV3_FIELDS(progress, clock, progress_from, progress_to, unknown_39, dropped, connection_state, clock_started)

	static constexpr int32_t up_from = 2;
	// A byte that the game popups' poll tests: set, it polls the network's
	// messages; clear, the network's setup screens. 0 from the static
	// object, set by the network layer's set-up (0x004952c0) and never
	// cleared [guess: the layer is up].
	static constexpr uint32_t session_flag_at = 0x38;
	bool up() const { return connection_state() > up_from; }
};

inline MpObject the_mp_object(const rc::Cpu& c) { return {c.mem, globals::mp_object}; }

} // namespace civ3
