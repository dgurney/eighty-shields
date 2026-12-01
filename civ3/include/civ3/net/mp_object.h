// Multiplayer state read by the senders and session poll (0x00468b70).
#pragma once

#include "civ3/engine/dataio.h"
#include "civ3/game/animation_queue.h"
#include "civ3/net/net_queue.h"
#include "civ3/net/meetings.h"
#include "civ3/exe_names.h"
#include "civ3/game/unit_id_list.h"
#include "civ3/classes.h"

namespace civ3 { struct GameState; }

namespace civ3::net {
struct AbandonCityMessage;
struct AcceptDealMessage;
struct AirActionMessage;
struct AirBombardMessage;
struct AirdropMessage;
struct AlliancePeaceMessage;
struct AttackMessage;
struct AudienceMessage;
struct AudienceReplyMessage;
struct BattleMessage;
struct BombardTileMessage;
struct CaptureCityMessage;
struct CaptureMessage;
struct CheckEliminationMessage;
struct CityCitizensMessage;
struct CityOwnerMessage;
struct ClearQueueMessage;
struct ContactsMessage;
struct DealMessage;
struct DefensiveBombardMessage;
struct DiplomacyMessage;
struct EndDealItemMessage;
struct EndDealsMessage;
struct EspionageMessage;
struct ExpressionMessage;
struct FoundCityMessage;
struct GoReplyMessage;
struct GoToMessage;
struct GoalsMessage;
struct InterceptedMessage;
struct InterceptionMessage;
struct JoinMessage;
struct LandmassRallyMessage;
struct MessageHead;
struct MissileTileMessage;
struct NukeMessage;
struct OfferMessage;
struct PalaceMessage;
struct PauseMessage;
struct PillageMessage;
struct PreferencesMessage;
struct ProductionMessage;
struct QueueAddMessage;
struct QueueSetMessage;
struct RateChangeMessage;
struct RebaseMessage;
struct ResearchMessage;
struct ResynchMessage;
struct RunGameMessage;
struct SpaceshipChoiceMessage;
struct SpecialistTypeMessage;
struct UnElectionMessage;
struct UnVoteMessage;
struct UnitCommandMessage;
struct UnitExperienceMessage;
struct UnitMessage;
struct UnitSetStateMessage;
struct UnitStatusMessage;
struct UnitTargetMessage;
struct UnitWakeMessage;
struct UnlockTechnologyMessage;
struct WakeTransportedMessage;
} // namespace civ3::net

namespace civ3 {

struct MpObject : DataIO {
	static constexpr bool partial = true;

	// "PEER": its block is the steps' fields, 0x20 to 0x34 (the constructor,
	// 0x00468100).
	// The DataIO base: 0x00
	const DataIO& io() const { return *this; }
	// (0x00468100, mp_object_construct) The DataIO "PEER" with the steps'
	// fields as its block (0x20 to 0x37), the held messages' list, the
	// attacks' and the pending deal's lists empty, the clock's fields clear
	// but 0x2c, -1, and no block at 0x2164.
	MpObject();
	Vtable dataio_class() const override;
	DataIO* delete_this(uint32_t) override;
	uint32_t read(GameState&, void*) override;
	uint32_t record_size(GameState&) override;
	// Whether mp_local_player_slot (0x00495ab0) finds this machine's player
	// by its DirectPlay id among the players' records rather than taking the
	// screen player [what: who sets it; mp_setup_screen clears it,
	// 0x00494f22].
	uint8_t unknown_1c;                // 0x1c
	uint8_t pad0b[0x20 - 0x1d];
	// The game's step, which the poll moves on by one at the end of each
	// (0x00469436) and a client at the host's go (0x00468b70, kind 9); a
	// message is handled from the step its head names, two after its
	// sender's (0x0046f640, MessageHead::make). The players' panel's bar
	// shows it between `progress_from` and `progress_to`
	// (MainGui::draw_players_panel).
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
	uint8_t* battle_tiles;       // 0x2164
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
	net::NetQueue queue;        // 0x216c
	// The units whose attacks the other players' messages have queued
	// (globals::mp_attacks, a UnitIdList: civ3/include/civ3/game/unit_id_list.h),
	// which mp_fight fights.
	UnitIdList attacks;         // 0x2190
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
	mp::Queues animation_queues;
	net::MpMeetings meetings;
	uint8_t pad_pending_deal[0x7a3a0 - 0x7a2f8];
	net::MpPendingDeal pending_deal;
	uint8_t pad_city_flags[0x7bdd4 - 0x7a3d4];
	uint8_t city_flags[0x200];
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
	bool started() const { return steps_since_reset > start_steps; }

	// (0x00469b70, mp_fight) The battles of the waiting attacks, once a step
	// unless `again`: none while the animations play or without the buffer of
	// battle tiles. Each attacker alive whose opponent is on the map, where no
	// battle of this round has been fought on its tile or the tile it attacks,
	// fights (fighter_fight); a won battle that leaves the tile moves the unit
	// in on the host (a capture message), and both units end their battle. Then
	// every attack whose units are ready or dead is taken off the list: their
	// battle ends, the living are sent as moved and the dead as despawned by the
	// machines that play them. Whether a battle was fought; true where the
	// battles could not run at all.
	bool fight_attacks(bool again);
	// (0x0046bf10, mp_play_animations) The queued animations and moves played in
	// the order of their times, while the network object's `animating` holds off
	// the cities' events: first the main screen's network tick and the waiting
	// attacks' animations, then each entry once, an animation by its kind or its
	// action (an attack's, an interception's message), its end sent to the other
	// machines where this one plays its unit, and a move by unit_animate_move,
	// its unit put at the tile it moves to; a unit no longer queued and off its
	// tile's centre, or of another animation than none or idle, slides back
	// there (unit_animate_battle_move, 0x0046cd74). A move queued meanwhile
	// starts both queues again.
	void play_animations();

	// (0x0046a3e0, mp_key_down) The key `key` (a virtual key, with 0x10000 for
	// Shift and 0x20000 for Ctrl) and its character `ch` handled, once the
	// game's first steps have run but for Esc: the screens' keys and the
	// arrows' and keypad's directions by the key, a unit's orders and the
	// game's others by the character (the key's own where it is a letter, in
	// upper case with Shift, else in lower case), and last a move in the
	// direction sent as a battle.
	void key_down(int32_t ch, int32_t key);
	// (0x00472410, mp_chat) The network game's chat (MP_DIALOG), unless the
	// game's end runs: a line asked in a game popup of the heap's, which the
	// network object holds meanwhile (globals::mp_popup), sent to the machine
	// of each player of 1 to 8 in the game whose mark (MpObject::player_marks,
	// by its place among those in the game) is set and that a machine plays.
	void chat();

	// (0x00468210, mp_object_destruct) The block at 0x2164 freed, the pending
	// deal's and the attacks' lists' nodes deleted, the held messages' list's
	// end and the DataIO's.
	~MpObject();
	// (0x004681f0, mp_object_delete) The destructor, then the object freed
	// where bit 0 of `flags` says so; the vtable's slot 0.
	MpObject* delete_object(uint32_t flags);
	// (0x004695d0, mp_object_read) The record read as DataIO's read reads it,
	// with a game of type 2 turned to type 0; its result is the read's.
	int32_t read_file(CrtFile* file);
	// (0x00468330, mp_reset) The object made ready for a new game: its steps,
	// clocks, pauses, replies, marks, meetings, the pending deal, the
	// abandonments and both queues cleared, the held messages forgotten and the
	// turn's interval worked out anew.
	void reset();

	// (0x0046f640, mp_due_step) The step from which a message made now is
	// handled, two after this one (mp_message_make inlines it).
	int32_t due_step();
	// (0x0046f650, mp_step_time) The ms since the step began, timeGetTime's.
	uint32_t step_time();
	// (0x0046f7d0, mp_moves_held) Whether the unit with id `unit` has its moves
	// held back: never, the original's answer whatever it is asked (its `xor
	// al, al`), which the senders of a unit's moves test.
	bool moves_held(int32_t unit);
	// (0x0046be30, mp_holds_unit) Whether the queue of animations holds an
	// entry of the unit (mp::animation_queued, all 0x2000 entries).
	bool holds_unit(Unit* unit);
	// (0x0046b9f0, mp_queue_animation) An animation of the unit queued for the
	// other players' screens (mp::queue_entry), of none where there is no unit;
	// its name was mp_send_unit_animation, but it sends nothing.
	void queue_animation(Unit* unit, int32_t kind, int32_t player, uint8_t flag_b, int32_t apart, int32_t by, int32_t facing, uint8_t flag_c, uint32_t time, int32_t last);
	// (0x00470c90, mp_queue_build_city) The current unit's founding of a city
	// queued as its animation (kind 0xc), where this machine's player acts, the
	// game is not paused, more than three steps have run since the reset, no
	// animation of the unit is queued yet and it can found a city
	// (units::can_perform_command's 0x20000002). Its name was
	// mp_send_build_city, but it sends nothing.
	void queue_build_city();
	// (0x0046be70, mp_forget_unit) The unit with id `unit` out of both queues
	// (mp::forget_unit).
	void forget_unit(int32_t unit);
	// (0x00469590, mp_unit_busy) Whether the unit with id `unit` is busy with
	// the network game's actions: where the unit list holds it and it is not
	// network_ready; 1 or 0 in eax.
	int32_t unit_busy(int32_t unit);
	// (0x00469780, mp_slot_of_player) The record (1 to 8) of the machine that
	// plays `player`, 9 for none (mp_player::machine_of).
	int32_t slot_of_player(int32_t player);
	// (0x0046f880, mp_drop_player) The machine of record `record` added to the
	// setup's free slots with its name and DirectPlay id and the flag 1, as a
	// player gone [guess] (mp_slot_add, 0x0047b300).
	void drop_player(int32_t record);
	// (0x0046f7e0, mp_forget_city) The held messages of the city with id `city`
	// (kind city, 0x2e) whose due step has come, as the step plus the interval
	// gives it (-1 where the setup has no timer) compared unsigned, removed; and its pending
	// abandonment cleared (globals::mp_abandons).
	void forget_city(int32_t city);

	// (0x00469880, mp_pump) The screens a network game's step must not stay
	// behind closed: the diplomacy form left, the advisors' closed where their
	// screen agrees, the city screen, the Civilopedia, the demographics, the
	// era's splash, the governor, the City* View, the spaceship's, the wonder's
	// movie and the wonders' screen closed, and the tile's menu dismissed.
	void pump();
	// (0x0046bbf0, screens_free) Whether no screen is up that the network
	// game's messages wait for: neither the diplomacy form, the advisors (where
	// `advisors_too`), mp_pump's screens, the tile's menu, the espionage screen,
	// a spy's mission pending (globals::mp_espionage_pending, where `espionage_too`), the
	// palace's view, the victory status nor the preferences, nor a popup that is
	// not to show now (Popup::not_now); 1 or 0 in al.
	bool screens_free(bool espionage_too, bool advisors_too);
	// (0x004688f0, mp_unit_wait) The main screen's selection moved on in a
	// network game: none where the screen player sits out or does not act now,
	// nothing within two steps of the bar's start, else past the current unit
	// where it has no hit points left to the next unit that has, and where none
	// is current then, the units assembled and the next one with hit points and
	// moves left and no escort duty selected and shown, unless the current
	// unit can still move and no battle is shown on its tile; the main GUI
	// refreshed where the selection changed.
	void unit_wait();
	// (0x004695f0, mp_run_game) The network game's loop until the game's end
	// (victory::check) or the game's quit: the messages polled, the selection
	// moved on (mp_unit_wait, or none with the preference), and once a step the
	// run of the screen player's unit orders asked of the others (kind
	// run_game) where it has none selected; then the deletions deferred.
	void run_game();
	// (0x004697b0, mp_check_current_combat) Whether a battle that the network
	// object shows (MpObject::battles) is at (x, y): its unit's tile, its
	// opponent's, or the tile its unit faces.
	bool check_current_combat(int32_t x, int32_t y);

	// (0x00468b70, mp_game_poll) The network object's poll: each message the
	// layer has received acted on by its kind, the session's at once and the
	// others held until their step; then the animations and the cities' events
	// that the messages queued, the AI's meetings and the pending diplomacy,
	// and the players' panel; once every machine's go reply of the step has
	// come, the held messages of the step handled and the step's battles
	// fought; and once the step's delay has passed, the next step: this
	// machine's go reply, the turn's end where it has come, the step moved on.
	void game_poll();
	// (0x0046cf40, mp_show_deferred_popup) The popup that waits for the screens
	// to be free (MpObject::deferred_popup), shown once a poll (unknown_2128)
	// on a game popup of its own, by its kind's bit, the lowest first but the
	// convert-city kinds' 0x1000 before 0x800: a spy's report, the choice of a
	// government after a revolution, a meltdown, a wonder built elsewhere, a
	// building sold for want of gold, a government made available, a city's
	// disorder (DISORDER_REPORT), a city's growth that needs a building, the
	// United Nations' vote, an AI's pending deal and a city that converts; and
	// what the person chooses sent to the other machines. A kind whose city is
	// gone shows nothing.
	void show_deferred_popup();
	// (0x0046e900, mp_check_replies) Whether the go replies of the step before
	// last have come from every machine; on the way, each machine whose reply
	// has not come for 5 s (60 s in the steps after a turn's begin) marked as
	// dropped and the wait dialog opened for it, or for all where more than one
	// has not replied.
	bool check_replies();
	// (0x0046f020, mp_check_draws) A go reply's draw of `step` from `player`'s
	// machine: the first of the step kept; each other machine's kept draw of the
	// step that differs from it ends the game's run, the host saving the game to
	// Saves\resynch.sav for the others first (MP_RESYNCH) and a client waiting
	// for it (MP_CLIENT_RESYNCH); then the draw kept as the player's.
	void check_draws(int32_t step, int32_t draw, int32_t player);
	// (0x0046bd40, mp_hold_meetings) Once the screens are free, the first AI
	// of the players 1 to 8 whom no person plays that asks this machine's
	// person for a meeting has it (MpMeetings), its ask cleared.
	void hold_meetings();
	// (0x0046eb30, mp_open_pending_diplomacy) Once the screens are free and no
	// deferred popup of kind 0x400 waits, an AI's pending deal opens the
	// diplomacy screen (MpPendingDeal), and is cleared.
	void open_pending_diplomacy();
	// (0x00477740, mp_audience_received) An audience asked of this machine's
	// person: refused where it was refused for twenty turns, the diplomacy
	// screen is open or the screens are busy, else asked (MP_DIPLOCONTACT); the
	// answer sent to the asker's machine, and where it was met the diplomacy
	// screen opened with the asker.
	void audience_received(net::AudienceMessage* message);
	// (0x00477a30, mp_audience_reply_received) An audience's answer: where it
	// was met, the diplomacy screen opened with the asked, or where it cannot
	// open the audience's end sent; else the refusal shown.
	void audience_reply_received(net::AudienceReplyMessage* message);
	// (0x00478c60, mp_pause_received) A pause or its end: the clock stopped or
	// started again, who did it logged (with the pauses left where two or more
	// persons play), and the game's pause turned over.
	void pause_received(net::PauseMessage* message);
	// (0x0046ebf0, mp_send_latency) The host's answer to a go reply of another
	// machine: the steps' delay of the machine that is ahead of the host's own
	// latest reply lengthened, or of every machine shortened where one is behind;
	// and every machine's shortened once more where nine steps have passed since.
	void send_latency(net::GoReplyMessage* reply);
	// (0x00468ad0, mp_send_to_all) The message sent to every player once the
	// game's first steps have run, or at once where its kind is one of the
	// session's (net::send_to_all, which the senders inline).
	void send_message_to_all(net::MessageHead* message);
	// (0x0046f670, mp_weigh_players) Once a step: the most units without orders
	// and the most cities that any player has, the interval's factors.
	void weigh_players();
	// (0x0046f7b0, mp_step_interval) The steps' interval, or -1 where the
	// setup's timer (globals::mp_turn_timer) is -1. Its argument is unread.
	int32_t step_interval(int32_t unused);
	// (0x0046f4d0, mp_send_world) When the host or client begins a Turnless
	// game (type 2), send the step unless the queue holds one, then every
	// human player's units and cities.
	void send_world();

	// (0x00478e80, mp_receive_preferences) Sets whether the sending player's
	// cities build the previous unit again.
	void receive_preferences(net::PreferencesMessage* message);
	// (0x00479c40, mp_receive_research) The player's research_bulbs set.
	void receive_research(net::ResearchMessage* message);
	// (0x00479d30, mp_receive_diplomacy) The bits of the player's contact with
	// the other set or cleared.
	void receive_diplomacy(net::DiplomacyMessage* message);
	// (0x00479da0, mp_receive_palace) The player's palace's fields set.
	void receive_palace(net::PalaceMessage* message);
	// (0x0047a1f0, mp_receive_unit_status) The bits or'ed into the status of the
	// unit, where the unit list holds it.
	void receive_unit_status(net::UnitStatusMessage* message);
	// (0x0047a590, mp_receive_contacts) The first 8 contacts of the first 8
	// players set to the message's.
	void receive_contacts(net::ContactsMessage* message);
	// (0x004787e0, mp_receive_abandon_city) The city queued for its
	// abandonment, unless it is queued already: in the first free entry, for
	// as many steps as its size level and one.
	void receive_abandon_city(net::AbandonCityMessage* message);
	// (0x0047a510, mp_receive_request_end) The first request to end the game
	// noted, and the victory check run for it.
	void receive_request_end(net::MessageHead* message);
	// (0x00479bb0, mp_receive_run_game) The player's units' orders run.
	void receive_run_game(net::RunGameMessage* message);
	// (0x00479b70, mp_receive_wake_transported) The transport's units woken,
	// where the unit list holds it.
	void receive_wake_transported(net::WakeTransportedMessage* message);
	// (0x00479cc0, mp_receive_check_elimination) For a player in the game, the
	// step noted and its elimination checked.
	void receive_check_elimination(net::CheckEliminationMessage* message);
	// (0x00478b80, mp_receive_queue_add) The order added to the city's queue,
	// where the city list holds it.
	void receive_queue_add(net::QueueAddMessage* message);
	// (0x0047a5f0, mp_receive_landmass_rally) The rally point of the city's
	// landmass set, where the city list holds it.
	void receive_landmass_rally(net::LandmassRallyMessage* message);
	// (0x00477590, mp_receive_unit_set_state) The unit's orders set and its turn
	// run, then its state sent on where the game type sends them; and the
	// selected unit's wait (after_command, received_units.cpp).
	void receive_unit_set_state(net::UnitSetStateMessage* message);
	// (0x00477260, mp_receive_go_to) The unit moved where the sender had it, its
	// go-to set and its turn run, then as receive_unit_set_state.
	void receive_go_to(net::GoToMessage* message);
	// (0x00478190, mp_receive_unit_target) The unit moved where the sender had
	// it and its command at the tile issued, then as receive_unit_set_state.
	void receive_unit_target(net::UnitTargetMessage* message);
	// (0x004784d0, mp_receive_join) The unit moved where the sender had it and,
	// unless a battle holds it or is fought at either tile, joined to the tile's
	// units; then the selected unit's wait.
	void receive_join(net::JoinMessage* message);
	// (0x00478900, mp_receive_nuke) The unit's nuclear attack, shot down or not.
	void receive_nuke(net::NukeMessage* message);
	// (0x00478ac0, mp_receive_air_bombard) The unit's bombardment of the tile,
	// and its moves taken as the sender's were.
	void receive_air_bombard(net::AirBombardMessage* message);
	// (0x00476fb0, mp_receive_unit) Unless a battle holds it, the unit's turn
	// started and run, then sent on: its move, of a person's unit without orders
	// that is not automated, else its state, unless it moves with a group; and
	// the selected unit's wait.
	void receive_unit(net::UnitMessage* message);
	// (0x00476e60, mp_receive_unit_command) The unit moved where the sender had
	// it and its command issued; for the commands that leave it on the map, its
	// turn run and its move (for 0x10000100) or state sent on where the game
	// type sends them; the city screen's units scrolled where it is shown; and
	// the selected unit's wait. Nothing for a unit the list no longer holds.
	void receive_unit_command(net::UnitCommandMessage* message);
	// (0x004771a0, mp_receive_unit_wake) Of a unit with hit points left: the
	// next unit selected where its owner sits out the turn, else the unit moved
	// where the sender had it and woken, and the main interface redrawn.
	void receive_unit_wake(net::UnitWakeMessage* message);
	// (0x00478250, mp_receive_unit_order) Of a unit with hit points left: moved
	// where the sender had it, and unless it attacked this turn its bombardment
	// of the tile, then its state (by the main screen's command, with the
	// command's action) or its move sent on; and the selected unit's wait.
	void receive_unit_order(net::BombardTileMessage* message);
	// (0x0047a670, mp_receive_rebase) The unit loaded into the carrier where
	// the list holds both, and the selected unit's wait where the unit is the
	// screen player's.
	void receive_rebase(net::RebaseMessage* message);
	// (0x0047a440, mp_receive_attack) The unit moved where the sender had it,
	// its attack_direction set, its network flag cleared and its id added to the
	// network object's attacks.
	void receive_attack(net::AttackMessage* message);
	// (0x00477330, mp_receive_rate_change) The player's luxury or science rate
	// moved: lowered by at most what it has, which tax gains; raised to at most
	// the government's cap, the other two lowered to keep the ten; then, for the
	// screen player with the domestic advisor shown, the slider's sound and the
	// advisor redrawn.
	void receive_rate_change(net::RateChangeMessage* message);
	// (0x00479be0, mp_receive_city_owner) The governor's settings of the city,
	// where the list holds it and its owner is still the message's.
	void receive_city_owner(net::CityOwnerMessage* message);
	// (0x00477620, mp_receive_specialist_type) The citizen's worker type set,
	// its mood a specialist's for another than the default citizen, the city's
	// food and yields recomputed, and the city screen redrawn for the screen
	// player's city where it is shown.
	void receive_specialist_type(net::SpecialistTypeMessage* message);
	// (0x00478bd0, mp_receive_expression) The other party's expression shown,
	// where the diplomacy screen is.
	void receive_expression(net::ExpressionMessage* message);
	// (0x00479e00, mp_receive_pillage) The tile's improvements destroyed by the
	// unit, where the list holds it.
	void receive_pillage(net::PillageMessage* message);
	// (0x004768c0, mp_receive_battle) Of a unit the list holds and no battle
	// holds, where none is fought at either tile and a city there has its flag
	// of mp_city_flags: a war with the tile's holder declared first where the
	// step needs one and their treaty (bit 4) allows it, then the unit's step
	// where it may take it; its move sent on where it has no moves left, and
	// then the selected unit's wait.
	void receive_battle(net::BattleMessage* message);
	// (0x00476a90, mp_receive_capture) The same of a step that may capture:
	// the tile's city flagged where units are there, the holder's war declared
	// (none's too) unless their treaty forbids it; a step that only blitz
	// limits (8) taken where no battle and no unit is there; a city of another
	// captured by the unit, or else the step taken and the unit's moves left
	// cut to whole moves.
	void receive_capture(net::CaptureMessage* message);
	// (0x004761e0, mp_receive_found_city) The unit's city founded where the
	// sender had it, unless the site is blocked (the unit's flag of its sent
	// founding, 0x200, cleared then, or where the founding fails), with the
	// governor's settings, the AI's choice of its production, the trade net's
	// roads, the screen player's notice and the city sent on.
	void receive_found_city(net::FoundCityMessage* message);
	// (0x004785c0, mp_receive_air_action) The unit moved where the sender had
	// it and its mission carried out; then the selected unit's wait.
	void receive_air_action(net::AirActionMessage* message);
	// (0x00478b30, mp_receive_airdrop) The airdrop's end: the passengers
	// dropped or the unit landed, where the list holds it.
	void receive_airdrop(net::AirdropMessage* message);
	// (0x00478890, mp_receive_defensive_bombard) The bombarder's damage of the
	// attacker, and the attacker's unknown_244 cleared, where the list holds
	// both.
	void receive_defensive_bombard(net::DefensiveBombardMessage* message);
	// (0x00478970, mp_receive_missile_tile) The missile's strike of the tile,
	// then the missile gone.
	void receive_missile_tile(net::MissileTileMessage* message);
	// (0x004789d0, mp_receive_interception) The air combat of the two, where
	// the list holds both.
	void receive_interception(net::InterceptionMessage* message);
	// (0x00478a40, mp_receive_intercepted) Its end, by the outcome the sender
	// had.
	void receive_intercepted(net::InterceptedMessage* message);
	// (0x00479e50, mp_receive_unit_experience) The unit moved where the sender
	// had it and promoted; for the screen player's, the promotion's notice and,
	// where its art is held and the preferences of its class (0x400) show it,
	// the promotion's animation (9) queued, of land and sea units.
	void receive_unit_experience(net::UnitExperienceMessage* message);
	// (0x00476d80, mp_receive_production) The city's production set where it
	// can build it; then the city screen's list, art and window redrawn where
	// it is shown, else the map marked for its redraw.
	void receive_production(net::ProductionMessage* message);
	// (0x00477500, mp_receive_queue_set) The change of the city's queue made,
	// and the city screen's list changed where the city is the screen
	// player's and the screen is shown. The owner is read of a city the list
	// no longer holds too, at address 0x28 (0x00477550), as the original does
	// (a bug kept: a city lost before the message's step would reach it).
	void receive_queue_set(net::QueueSetMessage* message);
	// (0x00478350, mp_receive_city_citizens) Of a city the list holds: a draft
	// for no citizen; the other made a specialist of the kind where only it is
	// given; the citizen's worker type set where only it is, its mood a
	// specialist's for another than the default citizen, and the city's food
	// and yields recomputed; or for both, the citizen's tile left, the citizen
	// made a specialist, the other's tile left and the citizen's taken
	// instead. A citizen the list does not hold is read and written at
	// address 0, as the original does.
	void receive_city_citizens(net::CityCitizensMessage* message);
	// (0x00478c00, mp_receive_clear_queue) The city's queue emptied.
	void receive_clear_queue(net::ClearQueueMessage* message);
	// (0x0047a230, mp_receive_spaceship_choice) The choice of the spaceship
	// screen of a city the list holds: for the screen player, the screen
	// closed and the city shown; or the part taken out of the other city's
	// queue (or its production, which the AI chooses anew where its queue is
	// empty) and built in this one now, next or last.
	void receive_spaceship_choice(net::SpaceshipChoiceMessage* message);
	// (0x0047a530, mp_receive_capture_city) The city taken by the player as a
	// culture flip (player_do_capture_city's converted, not involuntary).
	void receive_capture_city(net::CaptureCityMessage* message);
	// (0x00477090, mp_receive_goals) The player's research goals set to the
	// message's, then its research the first of them.
	void receive_goals(net::GoalsMessage* message);
	// (0x00479c70, mp_receive_unlock_technology) The tech unlocked for the
	// player; for the screen player, the mark of its own sending cleared first.
	void receive_unlock_technology(net::UnlockTechnologyMessage* message);
	// (0x0047a640, mp_receive_alliance_peace) The player's peace with the other's
	// alliance (player_make_alliance_peace).
	void receive_alliance_peace(net::AlliancePeaceMessage* message);
	// (0x0047a4c0, mp_receive_end_deal_item) The item of the player's deal with
	// the other ended.
	void receive_end_deal_item(net::EndDealItemMessage* message);
	// (0x00478710, mp_receive_end_deals) Each one's deals with the other ended;
	// where the diplomacy screen is shown and either is the screen player, the
	// screen left and the meeting over.
	void receive_end_deals(net::EndDealsMessage* message);
	// (0x00478110, mp_receive_espionage) The mission carried out; then, where
	// the espionage screen is to open anew (EspionageState::restart) and the
	// screens let it, it opens on the row selected, else it is marked closed.
	void receive_espionage(net::EspionageMessage* message);
	// (0x00477c70, mp_receive_accept_deal) The acceptance noted, of the screen
	// player (they_have_not_accepted) or the other (we_have_not_accepted): the
	// first marks it, the second, where the other side has accepted too,
	// completes the deal: sent by the lower of the two players, both marks set
	// anew, the message log's word of it, the screen left and the meeting
	// over. Then the screen redrawn where it is open.
	void receive_accept_deal(net::AcceptDealMessage* message);
	// (0x00477df0, mp_receive_offer) Where the diplomacy screen is open, the
	// table's change made, and both marks of the acceptance set anew.
	void receive_offer(net::OfferMessage* message);
	// (0x00477e90, mp_receive_deal) The deal applied to both players, each with
	// lists of the offers made in its frame (player_apply_trade), which it then
	// deletes.
	void receive_deal(net::DealMessage* message);
	// (0x004780f0, mp_receive_clear_deal) The diplomacy screen's table cleared,
	// where it is open.
	void receive_clear_deal(net::MessageHead* message);
	// (0x00476330, mp_receive_step) The turn's step, the host's (kind 0x0c):
	// the battles fought (up to 501 rounds of mp_fight), the cities taken by
	// the foreign units in them, and while this machine waits: on the host the
	// interval sent; the step sent on (mp_send_step); the turns done cleared;
	// the cities whose abandonment was asked counted down and abandoned at 0,
	// where their owner still has them and another city; the audiences' waits
	// counted down. Then the turn's work: in a game of type 2 the barbarians'
	// units' turns and the production and turn of the players in the game but
	// the people's who are not, the AI's diplomacy and the world's turn
	// (mp_world_turn) unless the game quits, and the trade net's resources;
	// otherwise the people's units' turns, their players' turns and the
	// interturn. Where the game starts from a saved game (globals::mp_game_kind,
	// 0x00476694), each unit without moves left sent on; on the host the players' contacts sent. Then the autosave, the
	// deferred deletions, the main screen's units, and the bar of the players'
	// panel from this step to the next's due one.
	void receive_step(net::MessageHead* message);
	// (0x00476840, mp_step_interval_of) The steps' interval: the GAME record's
	// mp_base_time with mp_unit_time and mp_city_time of the most units and
	// cities a player has (mp_weigh_players), doubled for the turn timer 0 and
	// three quarters for 2, doubled, halved in a game of type 2; kept as the
	// interval where `set`.
	int32_t step_interval_of(bool set);
	// (0x004699d0, mp_take_occupied_cities) Each city on whose tile a player's
	// units stand but none of its owner's: taken by the last of them, the
	// barbarians' units aside.
	void take_occupied_cities();
	// (0x0046f8b0, mp_handle_message) A held message handed to its kind's
	// handler, once its step has come: the handlers of received*.cpp, and the
	// kinds the switch handles itself.
	void handle_message(net::MessageHead* message);
	// (0x00478fe0, mp_receive_un_election) The election's candidates kept,
	// and this machine's person's ballot on a popup of the frame (abstain or a
	// candidate in the game, by the leaders' names), whose choice is sent to
	// all as its vote (un_vote).
	void receive_un_election(net::UnElectionMessage* message);
	// (0x00479370, mp_receive_un_vote) The voter's vote kept; once as many have
	// voted as people play, the AIs' votes, the results on a popup of the frame
	// (each player in the game's vote), and the winner: the first candidate
	// with more votes than half of the players in the game but one, whose
	// diplomatic victory ends the game (game_end), and outside a network game
	// asks the person on a second popup whether to go back to the menu; else
	// the popup form's word that no one won.
	void receive_un_vote(net::UnVoteMessage* message);

	// (0x00475ec0, mp_request_end) The request to end the game, a head alone,
	// which game_check_victory sends where the time limit is reached and the
	// end not yet agreed (civ3/game/victory.cpp).
	void request_end();
	// (0x00472270, mp_send_hurry) The rush of the city with id `city` by the
	// screen player, for `reason` (city_hurry, civ3/game/city_hurry.cpp).
	void send_hurry(int32_t city, int32_t reason);
	// (0x00474650, mp_send_unit_name) The unit with id `unit` named `name`,
	// which MainScreen::name_unit sends in a network game for the name the
	// person entered, at most 0x38 characters.
	void send_unit_name(int32_t unit, const char* name);
	// (0x00472c10, mp_send_clear_deal) The deal on the diplomacy screen's table
	// with `player` cleared [guess: kind 0x5e's handler, 0x004780f0, clears the
	// screen's offers]: a head alone, sent to the machine of `player`'s record
	// and then, made again, to this machine; whatever the game's steps. The
	// diplomacy screen's acceptance of a deal (0x0051c300) sends it.
	void send_clear_deal(int32_t player);
	// (0x00471a20, mp_unit_wake) The unit woken, where this machine's player
	// acts (may_act).
	void unit_wake(Unit* unit);
	// (0x00471b10, mp_send_goto) The unit sent to (x, y), where this machine's
	// player acts and there is a unit.
	void send_goto(Unit* unit, int32_t x, int32_t y);
	// (0x00471c20, mp_send_teleport) The unit teleported to (x, y) by the unit
	// `by`, or none, where this machine's player acts and there is a unit.
	void send_teleport(Unit* unit, Unit* by, int32_t x, int32_t y);
	// (0x00471de0, mp_send_rate_change) The screen player's rate changed.
	void send_rate_change(int32_t change, uint8_t science);
	// (0x00471eb0, mp_send_queue_set) The city's queue changed.
	void send_queue_set(City* city, int32_t type, int32_t id, int32_t row, int32_t add, int32_t selected);
	// (0x004720b0, mp_send_city_name) The city named `name`.
	void send_city_name(City* city, const char* name);
	// (0x00472190, mp_unit_set_state) The state of the unit with id `unit` set,
	// where this machine's player acts.
	void unit_set_state(int32_t unit, int32_t state);
	// (0x00472340, mp_send_specialist_type)
	void send_specialist_type(int32_t citizen, int32_t city, int32_t type);
	// (0x004728b0, mp_send_end_audience) The audience with `player` ended: sent
	// to the machine of `player` (mp_player::machine_of) and, where `here`,
	// made again and sent to this machine; whatever the game's steps.
	void send_end_audience(int32_t player, bool here);
	// (0x00472c90, mp_send_espionage)
	void send_espionage(int32_t chance, int32_t city, int32_t unknown_3c, int32_t cost, int32_t mission, int32_t spy_kind);
	// (0x00472d80, mp_send_unit_target) The target of the unit with id `unit`,
	// where this machine's player acts.
	void send_unit_target(int32_t unit, int32_t x, int32_t y, int32_t target);
	// (0x004731e0, mp_start_revolution)
	void start_revolution(int32_t player);
	// (0x004732a0, mp_send_city_citizens)
	void send_city_citizens(int32_t city, int32_t specialist, int32_t citizen, int32_t worker, uint8_t flag);
	// (0x00473380, mp_send_upgrade_all)
	void send_upgrade_all(int32_t player, int32_t unit_type);
	// (0x00473450, mp_send_mobilization)
	void send_mobilization(int32_t player, int32_t mobilized);
	// (0x004736b0, mp_send_leave_group) The unit with id `unit` left its group.
	void send_leave_group(int32_t unit);
	// (0x004737c0, mp_send_governor) The governor's settings, copied from
	// `general` (14 dwords) and `production` (30).
	void send_governor(int32_t city, int32_t player, const int32_t* general, const int32_t* production);
	// (0x00473b50, mp_send_relation)
	void send_relation(int32_t from, int32_t to, int32_t which, int32_t value);
	// (0x00473c30, mp_send_end_deals)
	void send_end_deals(int32_t player, int32_t other);
	// (0x00473d00, mp_send_war)
	void send_war(int32_t player, int32_t other);
	// (0x00473ea0, mp_send_create_unit)
	void send_create_unit(int32_t owner, int32_t type, int32_t experience, int32_t x, int32_t y);
	// (0x00473f80, mp_send_unit_action)
	void send_unit_action(int32_t unit, int32_t unknown_34, int32_t other, uint8_t flag, int32_t action, int32_t x, int32_t y, uint8_t flag_b, int32_t target);
	// (0x00474080, mp_send_step_delay)
	void send_step_delay(int32_t player);
	// (0x004743d0, mp_send_fortify_all) The units of the tile of the unit with
	// id `unit` fortified, where the unit list holds it (IdList::object, and
	// not the item base alone: 0x004743f4).
	void send_fortify_all(int32_t unit);
	// (0x00474510, mp_send_wake_all) The units of its tile woken, so too.
	void send_wake_all(int32_t unit);
	// (0x00474720, mp_send_city_rally)
	void send_city_rally(int32_t city, int32_t x, int32_t y);
	// (0x004748c0, mp_send_defensive_bombard)
	void send_defensive_bombard(int32_t bombarder, int32_t attacker);
	// (0x00474990, mp_send_nuke) The strike, its victims copied from
	// `victims` (8 dwords).
	void send_nuke(int32_t unit, int32_t x, int32_t y, int32_t sdi, const int32_t* victims, int32_t roll);
	// (0x00474a90, mp_send_missile_tile)
	void send_missile_tile(int32_t unit, int32_t x, int32_t y);
	// (0x00474b60, mp_send_missile_bombard)
	void send_missile_bombard(int32_t unit, int32_t direction);
	// (0x00474c30, mp_send_interception)
	void send_interception(int32_t interceptor, int32_t unit, int32_t x, int32_t y);
	// (0x00474d10, mp_send_air_bombard)
	void send_air_bombard(int32_t unit, int32_t x, int32_t y, int32_t direction);
	// (0x00474df0, mp_send_expression) Sent to the machine of `other`, whatever
	// the game's steps.
	void send_expression(int32_t player, int32_t other, int32_t expression);
	// (0x004750b0, mp_send_preferences)
	void send_preferences(int32_t player, uint8_t checked);
	// (0x00475180, mp_send_wake_transported)
	void send_wake_transported(int32_t unit);
	// (0x00475390, mp_send_research) The screen player's bulbs toward its research.
	void send_research(int32_t bulbs);
	// (0x00475590, mp_send_check_elimination) Where the player is in the game
	// (Game::player_bits).
	void send_check_elimination(int32_t player);
	// (0x00475670, mp_send_diplomacy)
	void send_diplomacy(int32_t player, int32_t other, int32_t bits, uint8_t clear);
	// (0x00475750, mp_send_pillage)
	void send_pillage(int32_t unit, uint8_t bombard, int32_t x, int32_t y, int32_t territory);
	// (0x00475940, mp_send_unit_experience)
	void send_unit_experience(int32_t unit, int32_t experience);
	// (0x00475a60, mp_send_unit_status)
	void send_unit_status(int32_t unit, int32_t flag);
	// (0x00475c20, mp_send_attack)
	void send_attack(int32_t unit, int32_t x, int32_t y, int32_t attack_direction);
	// (0x00475d00, mp_send_end_deal_item)
	void send_end_deal_item(int32_t player, int32_t other, int32_t item_kind, int32_t id, int32_t amount);
	// (0x00475de0, mp_send_drop_player) The time of the player's go reply of
	// the step 97 steps on, modulo 100, set to now (MpObject::go_replied_at),
	// and the message sent.
	void send_drop_player(int32_t player);
	// (0x00475f70, mp_send_landmass_rally)
	void send_landmass_rally(int32_t city, int32_t x, int32_t y);
	// (0x00476110, mp_send_rebase)
	void send_rebase(int32_t unit, int32_t carrier);
	// (0x00474140, mp_despawn) The unit with id `unit` despawned, where the unit
	// list holds it (and not the item base alone) and this machine speaks for
	// its owner.
	void despawn(int32_t unit, int32_t killer, uint8_t count_loss, uint8_t lose_aircraft_passengers, uint8_t keep_landmass, uint8_t keep_landmass_too);
	// (0x00475460, mp_unlock_technology) The tech unlocked, where this machine
	// speaks for the player: the tech's flag set (globals::mp_tech_flags) and
	// the message sent.
	void unlock_technology(int32_t player, int32_t tech, uint8_t researched, uint8_t silent, uint8_t era_check);
	// (0x004742b0, mp_send_abandon_city) In a block of the heap, handled
	// `delay` steps after the others (its due step), and deleted after its send.
	void send_abandon_city(int32_t city, int32_t player, int32_t delay);
	// (0x00474f20, mp_send_pause) The game paused or resumed by `player`, or -1
	// for none: where the game runs and the player has no pause left nothing is
	// sent, and where it runs and more than one person plays the player's era's
	// count loses one.
	void send_pause(int32_t player);
	// (0x0046e3c0, mp_un_election) The United Nations' election called by the
	// host for an AI owner of the wonder (game_check_victory): its candidates,
	// the players in the game with the wonder or more than a quarter of the
	// land or of the citizens, and where that is one alone the most populous
	// other, sent to every player.
	void un_election();
	// (0x00473040, mp_save_game) The host's order to save a network game, from
	// the game's menu: the file the save dialog chose, by its name alone as a
	// search of the current folder spells it, and a new GUID, sent to every
	// player with the time 0x4c80 in its head; each saves its own game under
	// them (no file goes with it).
	void save_game();
	// (0x00470ee0, mp_send_build_city) The founding of a city by `unit`, which
	// mp_key_down sends for the build key: where this machine's player acts,
	// the unit's type can found cities, any war its tile's owner would need is
	// confirmed, no founding of the unit's is sent yet (Unit::founding_sent)
	// and the name is asked; it marks the unit.
	void send_build_city(Unit* unit);
	// (0x00475240, mp_send_city_owner)
	void send_city_owner(int32_t city, int32_t player);
	// (0x00471700, mp_send_end_turn) The screen player's turn ended, sent to
	// the host whatever the steps: where the player acts (in a game of type 0
	// always, of type 2 never, of the others in its turn), this machine waits
	// for no other and the last such message is more than two steps old. Its
	// turn is then over (MpObject::turn_begun), and in a game of type 1 the
	// main screen selects no unit.
	void send_end_turn();
	// (0x00471fb0, mp_send_production) The city's production, where the person
	// confirms the switch (cities::confirm_production_switch).
	void send_production(City* city, int32_t type, int32_t id);
	// (0x00471180, mp_send_battle) The unit's attack in `direction`, where this
	// machine's player acts, the unit is not moving and has moves left, and the
	// war that an attack there starts is confirmed; the main screen shows why
	// the move fails where it does (COMBATCONQUER and the others), and the
	// attack is sent all the same.
	void send_battle(Unit* unit, int32_t direction);
	// (0x00471370, mp_send_capture) The unit's capture in `direction`, where it
	// has moves left and the war it starts is confirmed.
	void send_capture(Unit* unit, int32_t direction);
	// (0x00470700, mp_send_unit_moved) The unit's move, timed by its id plus
	// `mark`, sent where its moves are not held (mp_moves_held) and this machine
	// speaks for its owner (its own, or on the host the computer's), and once the
	// game's first steps have run.
	void send_unit_moved(Unit* unit, int32_t mark);
	// (0x004708b0, mp_send_unit) The same of a unit made [guess], timed by its id
	// plus `mark` plus 10000.
	void send_unit(Unit* unit, int32_t mark);
	// (0x00470bd0, mp_send_city) The city's state, on the host alone, timed by
	// its id plus 50000, whatever the game's steps; the second argument is read
	// by nothing.
	void send_city(int32_t city, int32_t unused);
	// (0x00470a60, mp_send_step) The host's step, timed by `time` plus 999999,
	// where no step's message is held already (the walk of the held messages
	// from the first, net_queue_next_of_kind); and the players' panel's bar set to run
	// from the step to its interval on (MpObject::progress_from, progress_to),
	// told to the debugger (str_faction_upkeep).
	void send_step(int32_t time);
	// (0x004714c0, mp_send_unit_command) The command of the unit with id
	// `unit`, where this machine's player acts, the list holds the unit and it
	// can carry the command out. A pillage (0x10000008) goes as the unit's
	// action, a pillage's of the tile's owner where the war it starts is
	// confirmed (mp_make_unit_action, mp_send_to_all); an upgrade
	// (0x10000100) only where the person confirms it.
	void send_unit_command(int32_t unit, uint32_t command);
	// (0x00472ec0, mp_send_bombard) The bombard of (x, y) by the unit with id
	// `unit`, as the unit's action, where this machine's player acts: where the
	// list holds the unit and a city's owner there (or, without one, the
	// occupier) is one it must declare war on, only once the war is confirmed.
	void send_bombard(int32_t unit, int32_t x, int32_t y, uint8_t flag_b);
	// (0x00473520, mp_send_join) The unit with id `unit` joining at (x, y),
	// where this machine's player acts and the list holds it; a step into a
	// neighbour's tile only where the war it starts is confirmed.
	void send_join(int32_t unit, int32_t x, int32_t y, uint8_t kind_of_join, uint8_t control);
	// (0x004738f0, mp_send_air_action) The air unit's action at (x, y), where
	// this machine's player acts: a bombing (1) or recon (6) only where the war
	// against the city's owner there, or the occupier, is confirmed and a
	// nuclear unit's strike prepared (units::prepare_nuke); a drop or patrol (5,
	// 7) where the city's owner's is; the others as they are.
	void send_air_action(int32_t unit, int32_t x, int32_t y, int32_t action);
	// (0x00472a90, mp_send_deal) The trade agreed with `other`, its items copied
	// from `ours` and `theirs` (0x264 of three dwords each).
	void send_deal(int32_t player, int32_t other, const int32_t* theirs, const int32_t* ours);
	// (0x004726a0, mp_send_audience) An audience asked of `other`, sent to its
	// machine once since the reset, more than two steps into the bar, where the
	// scenario's alliances do not set the two at war; where they do, the game's
	// popup tells the screen player so (MP_DIPLOREJECT).
	void send_audience(int32_t asker, int32_t asked);

	// (0x00468690, mp_restart) The network object's steps, messages, turn and
	// queues reset for a resynchronisation's saved game.
	void mp_restart();
	// (0x00478eb0, mp_apply_resynch) A resynchronisation's saved game loaded,
	// this machine's rules, screen player and preferences kept around it.
	void apply_resynch(net::ResynchMessage* message);
};

inline constexpr SavedRange<MpObject> mp_object_block = CIV3_SAVED(MpObject, step, progress_to);

} // namespace civ3

namespace civ3::net {

// The cities whose abandonment the abandon_city messages ask (the global
// mp_abandons, the network object's from 0x7a3d4): a city's id or -1, the
// steps left before the turn's step abandons it (0x00476330), and the player
// that asked.
struct MpAbandons {
	int32_t city[0x200];               // 0x0000
	int32_t steps[0x200];              // 0x0800
	int32_t player[0x200];             // 0x1000
	CIV3_FIELDS(city, steps, player)
	static constexpr uint32_t count = 0x200;
};
static_assert(offsetof(MpAbandons, steps) == 0x800);
static_assert(sizeof(MpAbandons) == 0x1800);

} // namespace civ3::net
