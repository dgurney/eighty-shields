// The network game's object (the global mp_object, C3X's p_mp_object), as
// far as its messages' senders, its poll (0x00468b70) and the players' panel
// read it. Its parts past the steps' times have names of their own in
// civ3/overrides.toml's [globals] (mp_diplomacy_request at +0x2064,
// mp_turn_player +0x207c, mp_turn_done +0x2129, mp_player_marks +0x2132,
// mp_diplomacy_busy +0x213d, game_end_running +0x2140, mp_waiting +0x216a
// and the others), as does its queue of animations
// (civ3/game/animation_queue.cpp).
#pragma once

#include "civ3/override.h"
#include "civ3/view.h"

namespace civ3 {

struct MpObjectLayout {
	static constexpr bool partial = true;

	uint8_t pad0[0x1c];
	// Whether mp_local_player_slot (0x00495ab0) finds this machine's player
	// by its DirectPlay id among the players' records rather than taking the
	// screen player [what: who sets it; mp_setup_screen clears it,
	// 0x00494f22].
	uint8_t unknown_1c;                // 0x1c
	uint8_t pad0b[0x20 - 0x1d];
	// The game's step, which the poll moves on by one at the end of each
	// (0x00469436) and a client at the host's go (0x00468b70, kind 9); a
	// message is handled from the step its head names, two after its
	// sender's (0x0046f640, net::message_make). The players' panel's bar
	// shows it between `progress_from` and `progress_to`
	// (main_gui_draw_players_panel).
	int32_t step;                      // 0x20
	// The game's clock in ms, which the panel adds the time since
	// `clock_started` to as it draws.
	int32_t clock;                     // 0x24
	int32_t unknown_28;                // 0x28, cleared by the resynchronisation's reset (mp_restart) [what: not known]
	int32_t unknown_2c;                // 0x2c, so too
	int32_t progress_from;             // 0x30
	int32_t progress_to;               // 0x34
	// Set on a client by the host's go (0x00468d67, kind 9), and 0 in the
	// static object: whether the game runs, which the game popups' poll
	// tests to poll the game's messages rather than the setup's.
	uint8_t running;                   // 0x38
	// Set by the turn's begin (0x004690ac, kind 0x13) and cleared where the
	// step sends the turn's end to the host (0x0046932e, 0x004693d9); the
	// panel marks the screen player's row in a game of kind 1 while it is
	// set.
	uint8_t turn_begun;                // 0x39
	uint8_t unknown_3a;                // 0x3a, read by the step (0x00469142) and cleared at its end (0x0046943f) [what: not known]
	// By the step modulo 100 and the player (`(step % 100) * 9 + player`):
	// whether the player's go reply (kind 10) of that step has come, which
	// the poll marks (0x00468f0c) and clears (0x00469200), and timeGetTime's
	// when it came (0x00468f2f).
	uint8_t go_replied[900];           // 0x3b
	uint8_t unknown_3bf[100];          // 0x3bf, by the step modulo 100, cleared by mp_restart [what: not known]
	uint8_t unknown_423;               // 0x423, so too
	uint8_t dropped[9];                // 0x424, by player (1 to 8): the panel writes its name in red [guess: dropped from the game]
	uint8_t pad4[0x430 - 0x42d];
	uint32_t go_replied_at[900];       // 0x430
	int32_t unknown_1240[900];         // 0x1240, as go_replied, -1 from mp_restart [what: not known]
	// timeGetTime's at the host's go on a client (0x00468d6d), and when the
	// step began (0x00468d75 at the go, 0x00469428 at the step's end), from
	// which a message's head takes its time (0x0046f650).
	uint32_t go_at;                    // 0x2050
	uint32_t step_began;               // 0x2054
	// The ms that the latency messages (kind 0x1d) add up, kept within 50 to
	// 500 (0x0046901a..0x00469049), and the step of the last (0x0046904f)
	// [guess: the steps' delay].
	int32_t latency;                   // 0x2058
	int32_t latency_step;              // 0x205c
	// The steps since the game's reset: cleared by mp_reset (0x00468330) and
	// 0x00468690, and counted with `step` at each step's end (0x00469439).
	int32_t steps_since_reset;         // 0x2060
	uint8_t pad6[0x2078 - 0x2064];
	uint32_t clock_started;            // 0x2078, timeGetTime's when the clock last ran on, or 0 while it stands
	uint8_t pad7[0x2080 - 0x207c];
	// The factors of the steps' interval, which the go weighs with the rules'
	// (0x009c71c4..0x009c71cc) into `interval` (0x00468e63..0x00468eb1)
	// [what: of what].
	int32_t interval_factor_a;         // 0x2080
	int32_t interval_factor_b;         // 0x2084
	int32_t unknown_2088;              // 0x2088, cleared by mp_restart [what: not known]
	uint8_t pad8[0x209c - 0x208c];
	int32_t unknown_209c[32];          // 0x209c, by player, cleared by mp_restart [what: not known]
	int32_t interval;                  // 0x211c, in steps [guess]; the go reads it as -1 where the setup's 0x009905c4 is -1 (0x0046f7b0)
	// The step at which a check_elimination message last came for a
	// player in the game (0x00479cf6) [what: who reads it].
	int32_t elimination_step;          // 0x2120
	int32_t end_turn_step;             // 0x2124, the step at which the step last sent the turn's end to the host (0x00469358, 0x00469403)
	uint8_t unknown_2128;              // 0x2128, cleared by mp_restart [what: not known]
	uint8_t pad10[0x213e - 0x2129];
	// While it is set the poll takes no message (0x00468b86) [what: who sets
	// it].
	uint8_t unknown_213e;              // 0x213e
	uint8_t unknown_213f;              // 0x213f, cleared by mp_restart [what: not known]
	uint8_t pad11[0x2168 - 0x2140];
	uint8_t unknown_2168;              // 0x2168, so too
	uint8_t pad11b[0x216b - 0x2169];
	// Set by the first request_end message, whose handler runs the victory
	// check once for it (0x0047a51c).
	uint8_t end_requested;             // 0x216b
	// The messages held until their step (0x00484040 keeps them, 0x00484010
	// clears them) [what: its layout].
	uint8_t held[0x2188 - 0x216c];     // 0x216c
	int32_t unknown_2188;              // 0x2188, the go keeps the held messages (0x00484010) where it is not 0 (0x00468e41) [what: not known]
	uint8_t pad12[0x21a8 - 0x218c];
	int32_t unknown_21a8[32];          // 0x21a8, by player, -1 from mp_restart [what: not known]
	uint8_t unknown_2228[32];          // 0x2228, by player, cleared by mp_restart [what: not known]
};
static_assert(offsetof(MpObjectLayout, unknown_1c) == 0x1c);
static_assert(offsetof(MpObjectLayout, step) == 0x20);
static_assert(offsetof(MpObjectLayout, progress_to) == 0x34);
static_assert(offsetof(MpObjectLayout, running) == 0x38);
static_assert(offsetof(MpObjectLayout, turn_begun) == 0x39);
static_assert(offsetof(MpObjectLayout, go_replied) == 0x3b);
static_assert(offsetof(MpObjectLayout, dropped) == 0x424);
static_assert(offsetof(MpObjectLayout, go_replied_at) == 0x430);
static_assert(offsetof(MpObjectLayout, go_at) == 0x2050);
static_assert(offsetof(MpObjectLayout, step_began) == 0x2054);
static_assert(offsetof(MpObjectLayout, latency_step) == 0x205c);
static_assert(offsetof(MpObjectLayout, steps_since_reset) == 0x2060);
static_assert(offsetof(MpObjectLayout, clock_started) == 0x2078);
static_assert(offsetof(MpObjectLayout, interval_factor_b) == 0x2084);
static_assert(offsetof(MpObjectLayout, interval) == 0x211c);
static_assert(offsetof(MpObjectLayout, elimination_step) == 0x2120);
static_assert(offsetof(MpObjectLayout, end_turn_step) == 0x2124);
static_assert(offsetof(MpObjectLayout, unknown_213e) == 0x213e);
static_assert(offsetof(MpObjectLayout, end_requested) == 0x216b);
static_assert(offsetof(MpObjectLayout, unknown_2188) == 0x2188);
static_assert(offsetof(MpObjectLayout, unknown_28) == 0x28);
static_assert(offsetof(MpObjectLayout, unknown_423) == 0x423);
static_assert(offsetof(MpObjectLayout, unknown_1240) == 0x1240);
static_assert(offsetof(MpObjectLayout, unknown_2088) == 0x2088);
static_assert(offsetof(MpObjectLayout, unknown_209c) == 0x209c);
static_assert(offsetof(MpObjectLayout, unknown_2128) == 0x2128);
static_assert(offsetof(MpObjectLayout, unknown_213f) == 0x213f);
static_assert(offsetof(MpObjectLayout, unknown_2168) == 0x2168);
static_assert(offsetof(MpObjectLayout, held) == 0x216c);
static_assert(offsetof(MpObjectLayout, unknown_21a8) == 0x21a8);
static_assert(offsetof(MpObjectLayout, unknown_2228) == 0x2228);

struct MpObject : View<MpObject, MpObjectLayout> {
	using View::View;
	CIV3_FIELDS(unknown_1c, step, clock, unknown_28, unknown_2c, progress_from, progress_to, running, turn_begun,
	            unknown_3a, go_replied, unknown_3bf, unknown_423, dropped, go_replied_at, unknown_1240, go_at, step_began,
	            latency, latency_step, steps_since_reset, clock_started, interval_factor_a, interval_factor_b,
	            unknown_2088, unknown_209c, interval, elimination_step, end_turn_step, unknown_2128, unknown_213e,
	            unknown_213f, unknown_2168, end_requested, held, unknown_2188, unknown_21a8, unknown_2228)

	// Whether the game's first steps have run since its reset, after which
	// every kind of message goes out; before them only the session's kinds
	// do (net::sent_before_start). Every sender tests `steps_since_reset > 2`
	// (mp_send_hurry's at 0x004722c7).
	static constexpr int32_t start_steps = 2;
	bool started() const { return steps_since_reset() > start_steps; }
};

inline MpObject the_mp_object(const rc::Cpu& c) { return {c.mem, globals::mp_object}; }

} // namespace civ3
