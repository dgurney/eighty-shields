// The network game's object (the global mp_object, C3X's p_mp_object), as
// far as its messages' senders, its poll (0x00468b70) and the players' panel
// read it. Its parts past the steps' times have names of their own in
// civ3/overrides.toml's [globals] (mp_deferred_popup at +0x2064,
// mp_turn_player +0x207c, mp_turn_done +0x2129, mp_player_marks +0x2132,
// mp_paused +0x213d, game_end_running +0x2140, mp_waiting +0x216a
// and the others), as does its queue of animations
// (civ3/game/animation_queue.cpp).
#pragma once

#include "civ3/engine/dataio.h"
#include "civ3/game/animation_queue.h"
#include "civ3/net/net_queue.h"
#include "civ3/net/meetings.h"
#include "civ3/guest/override.h"
#include "civ3/ui/main_screen.h"
#include "civ3/guest/view.h"

namespace civ3 {

struct MpObjectLayout {
	static constexpr bool partial = true;

	// "PEER": its block is the steps' fields, 0x20 to 0x34 (the constructor,
	// 0x00468100).
	embed<DataIO> io;                  // 0x00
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
	// The network game's type, which the setup copies to globals::mp_game_type
	// (0x004856df..0x004856ea, 0x00486722) and a load turns from 2 to 0
	// (0x004695d0); the constructor sets it to -1, and the reset and the
	// resynchronisation's reset (mp_restart) clear it.
	int32_t game_type;                 // 0x28
	int32_t turn_timer;                // 0x2c, copied to and from the setup's turn timer (mp_setup_run)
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
	// Whether this step's battles have been fought (mp_fight sets it, the
	// step's end clears it, 0x0046943f): the poll fights them once a step
	// (0x00469142).
	uint8_t fought;                    // 0x3a
	// By the step modulo 100 and the player (`(step % 100) * 9 + player`):
	// whether the player's go reply (kind 10) of that step has come, which
	// the poll marks (0x00468f0c) and clears (0x00469200), and timeGetTime's
	// when it came (0x00468f2f).
	uint8_t go_replied[900];           // 0x3b
	// By the step modulo 100: whether a go reply's draw of the step has been
	// kept (0x0046f020), which the step clears for the step 90 on (0x004691cc).
	uint8_t draw_kept[100];            // 0x3bf
	// Set while the diplomacy screen is open for an audience that this
	// machine's person asked for or granted (0x004779f1, 0x00477aa5), and
	// cleared where the asked refused (0x00477c46) [what: who reads it].
	uint8_t in_audience;               // 0x423
	uint8_t dropped[9];                // 0x424, by player (1 to 8): the panel writes its name in red [guess: dropped from the game]
	uint8_t pad4[0x430 - 0x42d];
	uint32_t go_replied_at[900];       // 0x430
	// By the step modulo 100 and the player, as go_replied: the draw of the
	// player's go reply of the step, -1 for none (0x004691e7), which the
	// replies of the step are checked against (0x0046f020).
	int32_t draws[900];                // 0x1240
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
	// The popup that waits for the screens to be free (globals::
	// mp_deferred_popup): its kind's bit, which mp_show_deferred_popup shows and
	// clears, and four dwords of what it shows, by kind.
	uint32_t deferred_popup;           // 0x2064
	int32_t deferred_args[4];          // 0x2068
	uint32_t clock_started;            // 0x2078, timeGetTime's when the clock last ran on, or 0 while it stands
	int32_t turn_player;               // 0x207c, globals::mp_turn_player
	// The most units without orders and the most cities that any player
	// has, which mp_weigh_players counts once a step (`weighed_step`) and the
	// go weighs with the rules' times of a unit and a city
	// (biq::GameSetup's mp_unit_time and mp_city_time) into `interval`
	// (0x00468e63..0x00468eb1).
	int32_t most_idle_units;           // 0x2080
	int32_t most_cities;               // 0x2084
	int32_t weighed_step;              // 0x2088
	// The pauses left, by a player's era (Player::era, 0x00474f7e), which a
	// pause takes one of where more than one person plays (mp_send_pause,
	// 0x00474fc7), and which mp_reset sets to 3 each (0x004683ae..0x004683c3)
	// [guess: by the era is how the original indexes a count of each
	// player's].
	int32_t pauses[4];                 // 0x208c
	// By player: the turns before the player may ask this machine's person
	// for an audience again, which the person's refusal for twenty turns
	// sets (0x004778f6); while it is not 0 the audience is refused at once
	// (0x004777db) [what: who counts it down].
	int32_t audience_wait[32];         // 0x209c
	int32_t interval;                  // 0x211c, in steps [guess]; the go reads it as -1 where the setup's 0x009905c4 is -1 (0x0046f7b0)
	// The step at which a check_elimination message last came for a
	// player in the game (0x00479cf6); the wait dialog opens only five
	// steps past it (0x0046eaab).
	int32_t elimination_step;          // 0x2120
	int32_t end_turn_step;             // 0x2124, the step at which the step last sent the turn's end to the host (0x00469358, 0x00469403)
	// Set as the poll's deferred popup's turn comes, once the screens are
	// free (mp_show_deferred_popup, 0x0046cf92), whether one waits or not, so
	// that it comes once a poll; the poll clears it after (0x00468c63).
	uint8_t unknown_2128;              // 0x2128
	uint8_t turn_done[9];              // 0x2129, globals::mp_turn_done, by player: 0 from the reset
	uint8_t player_marks[9];           // 0x2132, globals::mp_player_marks, by player: 1 from the reset
	uint8_t online_rand_noise;         // 0x213b, globals::online_rand_noise
	uint8_t pad10;
	// Whether the game is paused (globals::mp_paused): the pause's message
	// toggles it (0x00478e71).
	uint8_t paused;                    // 0x213d
	// While a resynchronisation by saved game runs (0x0046f020): the poll
	// takes no message (0x00468b86).
	uint8_t resynching;                // 0x213e
	uint8_t unknown_213f;              // 0x213f, cleared by mp_restart [what: not known]
	uint8_t game_end_running;          // 0x2140, globals::game_end_running
	// By player: whether the run of its unit orders has been asked of the
	// others since the reset (mp_run_game, 0x004696f6), which mp_reset
	// clears.
	uint8_t run_sent[32];              // 0x2141
	uint8_t pad11[0x2164 - 0x2161];
	// A byte by pair of tiles of the map (half its width by its height),
	// which mp_fight clears and marks where a battle of its queue's has been
	// fought this round, so that only one battle a tile is fought (0x00469bc7);
	// the game's start makes it anew (mp_setup_screen, 0x00495121..0x0049514b).
	gaddr<uint8_t> battle_tiles;       // 0x2164
	// While the poll's battles (mp_fight) and animations (0x0046bf10) run,
	// which the poll does not start again meanwhile (0x00468c25, 0x00468c48).
	uint8_t fighting;                  // 0x2168
	uint8_t animating;                 // 0x2169
	// Whether this machine waits for the others (globals::mp_waiting), which
	// keeps it from ending its turn (mp_send_end_turn, 0x0047171b).
	uint8_t waiting;                   // 0x216a
	// Set by the first request_end message, whose handler runs the victory
	// check once for it (0x0047a51c).
	uint8_t end_requested;             // 0x216b
	// The messages held until their step (net/net_queue.h); a client's go
	// clears it where it holds any (0x00468e41).
	embed<net::NetQueue> queue;        // 0x216c
	// The units whose attacks the other players' messages have queued
	// (globals::mp_attacks, a UnitIdList: civ3/include/civ3/ui/main_screen.h),
	// which mp_fight fights.
	embed<UnitIdList> attacks;         // 0x2190
	int32_t we_have_not_accepted;      // 0x21a0, globals::mp_we_have_not_accepted
	int32_t they_have_not_accepted;    // 0x21a4, globals::mp_they_have_not_accepted
	// A network game's election of the United Nations: by player, its vote
	// (a candidate, or 0 to abstain; -1 from mp_restart) and whether it has
	// come (cleared by mp_restart), which the un_vote messages give
	// (0x004793ec, 0x004793f6), and the candidates, which the un_election
	// message gives (0x004790a9).
	int32_t un_votes[32];              // 0x21a8
	uint8_t un_voted[32];              // 0x2228
	uint8_t un_candidates[32];         // 0x2248
	embed<mp::Queues> animation_queues;
	embed<net::MpMeetings> meetings;
	uint8_t pad_pending_deal[0x7a3a0 - 0x7a2f8];
	embed<net::MpPendingDeal> pending_deal;
	uint8_t pad_city_flags[0x7bdd4 - 0x7a3d4];
	uint8_t city_flags[0x200];
};
// Original MpObjectLayout.unknown_1c = 0x1c.
// Original MpObjectLayout.step = 0x20.
// Original MpObjectLayout.progress_to = 0x34.
// Original MpObjectLayout.running = 0x38.
// Original MpObjectLayout.turn_begun = 0x39.
// Original MpObjectLayout.go_replied = 0x3b.
// Original MpObjectLayout.dropped = 0x424.
// Original MpObjectLayout.go_replied_at = 0x430.
// Original MpObjectLayout.go_at = 0x2050.
// Original MpObjectLayout.step_began = 0x2054.
// Original MpObjectLayout.latency_step = 0x205c.
// Original MpObjectLayout.steps_since_reset = 0x2060.
// Original MpObjectLayout.clock_started = 0x2078.
// Original MpObjectLayout.most_cities = 0x2084.
// Original MpObjectLayout.weighed_step = 0x2088.
// Original MpObjectLayout.interval = 0x211c.
// Original MpObjectLayout.elimination_step = 0x2120.
// Original MpObjectLayout.end_turn_step = 0x2124.
// Original MpObjectLayout.draw_kept = 0x3bf.
// Original MpObjectLayout.draws = 0x1240.
// Original MpObjectLayout.unknown_2128 = 0x2128.
// Original MpObjectLayout.resynching = 0x213e.
// Original MpObjectLayout.fighting = 0x2168.
// Original MpObjectLayout.end_requested = 0x216b.
// Original MpObjectLayout.queue = 0x216c.
// Original MpObjectLayout.in_audience = 0x423.
// Original MpObjectLayout.deferred_popup = 0x2064.
// Original MpObjectLayout.audience_wait = 0x209c.
// Original MpObjectLayout.battle_tiles = 0x2164.
// Original MpObjectLayout.attacks = 0x2190.
// Original MpObjectLayout.game_type = 0x28.
// Original MpObjectLayout.turn_timer = 0x2c.
// Original MpObjectLayout.turn_player = 0x207c.
// Original MpObjectLayout.pauses = 0x208c.
// Original MpObjectLayout.turn_done = 0x2129.
// Original MpObjectLayout.player_marks = 0x2132.
// Original MpObjectLayout.online_rand_noise = 0x213b.
// Original MpObjectLayout.paused = 0x213d.
// Original MpObjectLayout.game_end_running = 0x2140.
// Original MpObjectLayout.run_sent = 0x2141.
// Original MpObjectLayout.waiting = 0x216a.
// Original MpObjectLayout.we_have_not_accepted = 0x21a0.
// Original MpObjectLayout.unknown_213f = 0x213f.
// Original MpObjectLayout.un_votes = 0x21a8.
// Original MpObjectLayout.un_voted = 0x2228.
// Original MpObjectLayout.un_candidates = 0x2248.
// Original MpObjectLayout.animation_queues = 0x2268.
// Original MpObjectLayout.meetings = 0x7a26c.
// Original MpObjectLayout.pending_deal = 0x7a3a0.
// Original MpObjectLayout.city_flags = 0x7bdd4.
struct MpObject : View<MpObject, MpObjectLayout> {
	using View::View;
	CIV3_FIELDS(io, unknown_1c, step, clock, progress_from, progress_to, running, turn_begun, fought, go_replied, draw_kept,
	            dropped, go_replied_at, draws, go_at, step_began, latency, latency_step, steps_since_reset, clock_started,
	            most_idle_units, most_cities, weighed_step, interval, elimination_step, end_turn_step, unknown_2128,
	            resynching, fighting, animating, end_requested, queue, attacks, in_audience, audience_wait, battle_tiles, deferred_popup,
	            deferred_args, game_type, turn_timer, unknown_213f, un_votes, un_voted, un_candidates, turn_player, pauses,
	            turn_done, player_marks, online_rand_noise, paused, game_end_running, run_sent, waiting, we_have_not_accepted,
	            they_have_not_accepted, animation_queues, meetings, pending_deal, city_flags)
	CIV3_SAVE_FIELDS((step, 0x20, 0x4), (clock, 0x24, 0x4), (progress_from, 0x30, 0x4), (progress_to, 0x34, 0x4),
	                 (game_type, 0x28, 0x4), (turn_timer, 0x2c, 0x4))

	// Its parts far past its layout's, which [globals] names too: what the
	// start of an AI's turn leaves for this machine's person (mp_meetings,
	// mp_pending_deal; civ3/include/civ3/net/meetings.h) and the bytes by
	// city of a capture on the host (mp_city_flags).
	static constexpr uint32_t meetings_at = 0x7a26c, pending_deal_at = 0x7a3a0, city_flags_at = 0x7bdd4;

	// Whether the game's first steps have run since its reset, after which
	// every kind of message goes out; before them only the session's kinds
	// do (net::sent_before_start). Every sender tests `steps_since_reset > 2`
	// (mp_send_hurry's at 0x004722c7).
	static constexpr int32_t start_steps = 2;
	// The kinds of deferred_popup that keep an AI's pending deal from
	// opening the diplomacy screen (0x0046eb3a) [what: which popup].
	static constexpr uint32_t deferred_400 = 0x400;
	bool started() const { return steps_since_reset() > start_steps; }
};

inline constexpr SavedRange<MpObject> mp_object_block = CIV3_SAVED(MpObject, step, progress_to);

CIV3_GLOBAL(the_mp_object, mp_object, MpObject);
CIV3_GLOBAL_ALIAS(mp_animation_queues, mp_object, the_mp_object(::civ3::GlobalMemory{}).native().animation_queues);
CIV3_GLOBAL_ALIAS(mp_attacks, mp_object, the_mp_object(::civ3::GlobalMemory{}).native().attacks);
CIV3_GLOBAL_ALIAS(mp_city_flags, mp_object, the_mp_object(::civ3::GlobalMemory{}).native().city_flags);
CIV3_GLOBAL_ALIAS(mp_meetings, mp_object, the_mp_object(::civ3::GlobalMemory{}).native().meetings);
CIV3_GLOBAL_ALIAS(mp_paused, mp_object, the_mp_object(::civ3::GlobalMemory{}).native().paused);
CIV3_GLOBAL_ALIAS(mp_pending_deal, mp_object, the_mp_object(::civ3::GlobalMemory{}).native().pending_deal);
CIV3_GLOBAL_ALIAS(mp_player_marks, mp_object, the_mp_object(::civ3::GlobalMemory{}).native().player_marks);
CIV3_GLOBAL_ALIAS(mp_running, mp_object, the_mp_object(::civ3::GlobalMemory{}).native().running);
CIV3_GLOBAL_ALIAS(mp_turn_done, mp_object, the_mp_object(::civ3::GlobalMemory{}).native().turn_done);
CIV3_GLOBAL_ALIAS(mp_turn_player, mp_object, the_mp_object(::civ3::GlobalMemory{}).native().turn_player);
CIV3_GLOBAL_ALIAS(mp_waiting, mp_object, the_mp_object(::civ3::GlobalMemory{}).native().waiting);

} // namespace civ3
