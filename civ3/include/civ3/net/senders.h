// The network game's senders (civ3/net/senders.cpp): each makes a message of
// its kind (net/message.h) in its frame, or a block of the heap, writes its
// fields (net/messages.h) and sends it.
#pragma once

#include "civ3/ui/main_screen.h"
#include "civ3/net/mp_setup.h"
#include "civ3/guest/frame.h"
#include "civ3/guest/native.h"
#include "civ3/net/layer.h"
#include "civ3/game/city.h"
#include "civ3/game/unit.h"
#include "civ3/net/message.h"
#include "civ3/net/messages.h"
#include "civ3/net/mp_object.h"
#include "civ3/guest/view.h"


namespace civ3::net {

// A message of `M` made at the entry esp less its size, where every
// sender's `sub esp, <size>` puts it, with its calls below it.
template <class M> M make_in_frame(rc::Cpu& c) {
	constexpr uint32_t size = sizeof(typename M::Layout);
	const M message = Frame(c).local<M>(size);
	direct_at<message_make>(c, size, message.head(), M::kind, size, 0u, int32_t{to_all});
	return message;
}

// The message, `depth` deep in the frame, sent to every player once the
// game's first steps have run, or at once where its kind is one of the
// session's: the test that every sender inlines after making its message.
inline void send_to_all(rc::Cpu& c, uint32_t depth, MpObject self, MessageHead message) {
	if (self.started() || sent_before_start(message.kind()))
		direct_at<civ3::net::message_send>(c, depth, static_cast<int32_t>(static_cast<uint32_t>(to_all)), civ3::net::MessageHead(c, message.addr), static_cast<uint32_t>(guaranteed));
}

// The network game's type (globals::mp_game_type), as the setup chooses it
// (mp_object+0x28, copied at 0x00486722) or the main menu sets it: 3 for
// hot seat, 4 for play by e-mail (civ3/ui/front_end.cpp), and the setup's
// others below them [guess: 1 a game played turn by turn].
inline int32_t game_type(const rc::Cpu& c) { return mp_setup::the_mp_setup(c).game_type().get(); }
inline constexpr int32_t game_type_1 = 1, game_type_2 = 2;

// Whether this machine's player acts now: always, but in a game of type 1
// only in its turn (MpObject::turn_begun), the test of the senders of a
// unit's orders (mp_unit_wake's at 0x00471a24).
inline bool may_act(const rc::Cpu& c, MpObject self) { return game_type(c) != game_type_1 || self.turn_begun(); }

// The setup's turn timer (globals::mp_turn_timer), -1 for none.
inline int32_t setup_timer(const rc::Cpu& c) { return mp_setup::the_mp_setup(c).turn_timer().get(); }

// The steps after the network object's at which the heap's messages are due:
// its interval, or -1 without the setup's timer (mp_send_unit_moved's at
// 0x00470789).
inline int32_t due_after(const rc::Cpu& c, MpObject self) { return setup_timer(c) == -1 ? -1 : self.interval().get(); }

// The screen player, whom most senders name as the message's player.
inline int32_t screen_player(const rc::Cpu& c) { return the_main_screen(c).screen_player().get(); }

// The message made in the frame and sent to every player, as send_to_all.
template <class M> void send(rc::Cpu& c, MpObject self, M message) {
	send_to_all(c, sizeof(typename M::Layout), self, message.head());
}

// (0x00475ec0, mp_request_end) The request to end the game, a head alone,
// which game_check_victory sends where the time limit is reached and the
// end not yet agreed (civ3/game/victory.cpp).
void request_end(rc::Cpu& c, MpObject self);
// (0x00472270, mp_send_hurry) The rush of the city with id `city` by the
// screen player, for `reason` (city_hurry, civ3/game/city_hurry.cpp).
void send_hurry(rc::Cpu& c, MpObject self, int32_t city, int32_t reason);
// (0x00474650, mp_send_unit_name) The unit with id `unit` named `name`,
// which main_screen_name_unit sends in a network game for the name the
// person entered, at most 0x38 characters.
void send_unit_name(rc::Cpu& c, MpObject self, int32_t unit, gaddr<const char> name);
// (0x00472c10, mp_send_clear_deal) The deal on the diplomacy screen's table
// with `player` cleared [guess: kind 0x5e's handler, 0x004780f0, clears the
// screen's offers]: a head alone, sent to the machine of `player`'s record
// and then, made again, to this machine; whatever the game's steps. The
// diplomacy screen's acceptance of a deal (0x0051c300) sends it.
void send_clear_deal(rc::Cpu& c, MpObject self, int32_t player);

// The senders of one message each, made in the frame and sent to every
// player as send_to_all, unless they say otherwise. Their arguments are the
// message's fields (net/messages.h), and their callers are named there.

// (0x00471a20, mp_unit_wake) The unit woken, where this machine's player
// acts (may_act).
void unit_wake(rc::Cpu& c, MpObject self, Unit unit);
// (0x00471b10, mp_send_goto) The unit sent to (x, y), where this machine's
// player acts and there is a unit.
void send_goto(rc::Cpu& c, MpObject self, Unit unit, int32_t x, int32_t y);
// (0x00471c20, mp_send_teleport) The unit teleported to (x, y) by the unit
// `by`, or none, where this machine's player acts and there is a unit.
void send_teleport(rc::Cpu& c, MpObject self, Unit unit, Unit by, int32_t x, int32_t y);
// (0x00471de0, mp_send_rate_change) The screen player's rate changed.
void send_rate_change(rc::Cpu& c, MpObject self, int32_t change, uint8_t science);
// (0x00471eb0, mp_send_queue_set) The city's queue changed.
void send_queue_set(rc::Cpu& c, MpObject self, City city, int32_t type, int32_t id, int32_t row, int32_t add,
                    int32_t selected);
// (0x004720b0, mp_send_city_name) The city named `name`.
void send_city_name(rc::Cpu& c, MpObject self, City city, gaddr<const char> name);
// (0x00472190, mp_unit_set_state) The state of the unit with id `unit` set,
// where this machine's player acts.
void unit_set_state(rc::Cpu& c, MpObject self, int32_t unit, int32_t state);
// (0x00472340, mp_send_specialist_type)
void send_specialist_type(rc::Cpu& c, MpObject self, int32_t citizen, int32_t city, int32_t type);
// (0x004728b0, mp_send_end_audience) The audience with `player` ended: sent
// to the machine of `player` (mp_player::machine_of) and, where `here`,
// made again and sent to this machine; whatever the game's steps.
void send_end_audience(rc::Cpu& c, MpObject self, int32_t player, bool here);
// (0x00472c90, mp_send_espionage)
void send_espionage(rc::Cpu& c, MpObject self, int32_t chance, int32_t city, int32_t unknown_3c, int32_t cost,
                    int32_t mission, int32_t spy_kind);
// (0x00472d80, mp_send_unit_target) The target of the unit with id `unit`,
// where this machine's player acts.
void send_unit_target(rc::Cpu& c, MpObject self, int32_t unit, int32_t x, int32_t y, int32_t target);
// (0x004731e0, mp_start_revolution)
void start_revolution(rc::Cpu& c, MpObject self, int32_t player);
// (0x004732a0, mp_send_city_citizens)
void send_city_citizens(rc::Cpu& c, MpObject self, int32_t city, int32_t specialist, int32_t citizen, int32_t worker,
                        uint8_t flag);
// (0x00473380, mp_send_upgrade_all)
void send_upgrade_all(rc::Cpu& c, MpObject self, int32_t player, int32_t unit_type);
// (0x00473450, mp_send_mobilization)
void send_mobilization(rc::Cpu& c, MpObject self, int32_t player, int32_t mobilized);
// (0x004736b0, mp_send_leave_group) The unit with id `unit` left its group.
void send_leave_group(rc::Cpu& c, MpObject self, int32_t unit);
// (0x004737c0, mp_send_governor) The governor's settings, copied from
// `general` (14 dwords) and `production` (30).
void send_governor(rc::Cpu& c, MpObject self, int32_t city, int32_t player, gaddr<const int32_t> general,
                   gaddr<const int32_t> production);
// (0x00473b50, mp_send_relation)
void send_relation(rc::Cpu& c, MpObject self, int32_t from, int32_t to, int32_t which, int32_t value);
// (0x00473c30, mp_send_end_deals)
void send_end_deals(rc::Cpu& c, MpObject self, int32_t player, int32_t other);
// (0x00473d00, mp_send_war)
void send_war(rc::Cpu& c, MpObject self, int32_t player, int32_t other);
// (0x00473ea0, mp_send_create_unit)
void send_create_unit(rc::Cpu& c, MpObject self, int32_t owner, int32_t type, int32_t experience, int32_t x,
                      int32_t y);
// (0x00473f80, mp_send_unit_action)
void send_unit_action(rc::Cpu& c, MpObject self, int32_t unit, int32_t unknown_34, int32_t other, uint8_t flag,
                      int32_t action, int32_t x, int32_t y, uint8_t flag_b, int32_t target);
// (0x00474080, mp_send_step_delay)
void send_step_delay(rc::Cpu& c, MpObject self, int32_t player);
// (0x004743d0, mp_send_fortify_all) The units of the tile of the unit with
// id `unit` fortified, where the unit list holds it (IdList::object, and
// not the item base alone: 0x004743f4).
void send_fortify_all(rc::Cpu& c, MpObject self, int32_t unit);
// (0x00474510, mp_send_wake_all) The units of its tile woken, so too.
void send_wake_all(rc::Cpu& c, MpObject self, int32_t unit);
// (0x00474720, mp_send_city_rally)
void send_city_rally(rc::Cpu& c, MpObject self, int32_t city, int32_t x, int32_t y);
// (0x004748c0, mp_send_defensive_bombard)
void send_defensive_bombard(rc::Cpu& c, MpObject self, int32_t bombarder, int32_t attacker);
// (0x00474990, mp_send_nuke) The strike, its victims copied from
// `victims` (8 dwords).
void send_nuke(rc::Cpu& c, MpObject self, int32_t unit, int32_t x, int32_t y, int32_t sdi, gaddr<const int32_t> victims,
               int32_t roll);
// (0x00474a90, mp_send_missile_tile)
void send_missile_tile(rc::Cpu& c, MpObject self, int32_t unit, int32_t x, int32_t y);
// (0x00474b60, mp_send_missile_bombard)
void send_missile_bombard(rc::Cpu& c, MpObject self, int32_t unit, int32_t direction);
// (0x00474c30, mp_send_interception)
void send_interception(rc::Cpu& c, MpObject self, int32_t interceptor, int32_t unit, int32_t x, int32_t y);
// (0x00474d10, mp_send_air_bombard)
void send_air_bombard(rc::Cpu& c, MpObject self, int32_t unit, int32_t x, int32_t y, int32_t direction);
// (0x00474df0, mp_send_expression) Sent to the machine of `other`, whatever
// the game's steps.
void send_expression(rc::Cpu& c, MpObject self, int32_t player, int32_t other, int32_t expression);
// (0x004750b0, mp_send_preferences)
void send_preferences(rc::Cpu& c, MpObject self, int32_t player, uint8_t checked);
// (0x00475180, mp_send_wake_transported)
void send_wake_transported(rc::Cpu& c, MpObject self, int32_t unit);
// (0x00475390, mp_send_research) The screen player's bulbs toward its research.
void send_research(rc::Cpu& c, MpObject self, int32_t bulbs);
// (0x00475590, mp_send_check_elimination) Where the player is in the game
// (Game::player_bits).
void send_check_elimination(rc::Cpu& c, MpObject self, int32_t player);
// (0x00475670, mp_send_diplomacy)
void send_diplomacy(rc::Cpu& c, MpObject self, int32_t player, int32_t other, int32_t bits, uint8_t clear);
// (0x00475750, mp_send_pillage)
void send_pillage(rc::Cpu& c, MpObject self, int32_t unit, uint8_t bombard, int32_t x, int32_t y, int32_t territory);
// (0x00475940, mp_send_unit_experience)
void send_unit_experience(rc::Cpu& c, MpObject self, int32_t unit, int32_t experience);
// (0x00475a60, mp_send_unit_status)
void send_unit_status(rc::Cpu& c, MpObject self, int32_t unit, int32_t flag);
// (0x00475c20, mp_send_attack)
void send_attack(rc::Cpu& c, MpObject self, int32_t unit, int32_t x, int32_t y, int32_t attack_direction);
// (0x00475d00, mp_send_end_deal_item)
void send_end_deal_item(rc::Cpu& c, MpObject self, int32_t player, int32_t other, int32_t item_kind, int32_t id,
                        int32_t amount);
// (0x00475de0, mp_send_drop_player) The time of the player's go reply of
// the step 97 steps on, modulo 100, set to now (MpObject::go_replied_at),
// and the message sent.
void send_drop_player(rc::Cpu& c, MpObject self, int32_t player);
// (0x00475f70, mp_send_landmass_rally)
void send_landmass_rally(rc::Cpu& c, MpObject self, int32_t city, int32_t x, int32_t y);
// (0x00476110, mp_send_rebase)
void send_rebase(rc::Cpu& c, MpObject self, int32_t unit, int32_t carrier);

// The builders of a message that they are given (`this`), which the network
// object's queue of animations makes on its stack and plays (0x0046bf10 and
// 0x0046cf40), and mp_fight and mp_send_unit_command: each makes its head
// and writes its fields, and returns it.

// (0x0047a990, mp_make_bombard_tile)
BombardTileMessage make_bombard_tile(rc::Cpu& c, BombardTileMessage m, int32_t unit, int32_t x, int32_t y,
                                     uint8_t shown, int32_t from_x, int32_t from_y);
// (0x0047a9d0, mp_make_government)
GovernmentMessage make_government(rc::Cpu& c, GovernmentMessage m, int32_t player, int32_t government);
// (0x0047aa00, mp_make_unit_action)
UnitActionMessage make_unit_action(rc::Cpu& c, UnitActionMessage m, int32_t unit, int32_t unknown_34, int32_t other,
                                   uint8_t flag, int32_t action, int32_t x, int32_t y, uint8_t flag_b, int32_t target);
// (0x0047aa60, mp_make_despawn)
DespawnMessage make_despawn(rc::Cpu& c, DespawnMessage m, int32_t unit, int32_t killer, uint8_t count_loss,
                            uint8_t lose_aircraft_passengers, uint8_t keep_landmass, uint8_t keep_landmass_too);
// (0x0047aaa0, mp_make_capture)
CaptureMessage make_capture(rc::Cpu& c, CaptureMessage m, int32_t player, int32_t unit, int32_t direction, int32_t x,
                            int32_t y);

// Whether this machine tells the others of what `player` does: its own
// player's, and on the host the computer's players' (no person's in
// Game::human_players), the test of mp_despawn (0x00474184..0x004741c3).
bool speaks_for(rc::Cpu& c, int32_t player);

// (0x00474140, mp_despawn) The unit with id `unit` despawned, where the unit
// list holds it (and not the item base alone) and this machine speaks for
// its owner.
void despawn(rc::Cpu& c, MpObject self, int32_t unit, int32_t killer, uint8_t count_loss,
             uint8_t lose_aircraft_passengers, uint8_t keep_landmass, uint8_t keep_landmass_too);
// (0x00475460, mp_unlock_technology) The tech unlocked, where this machine
// speaks for the player: the tech's flag set (globals::mp_tech_flags) and
// the message sent.
void unlock_technology(rc::Cpu& c, MpObject self, int32_t player, int32_t tech, uint8_t researched, uint8_t silent,
                       uint8_t era_check);
// (0x004742b0, mp_send_abandon_city) In a block of the heap, handled
// `delay` steps after the others (its due step), and deleted after its send.
void send_abandon_city(rc::Cpu& c, MpObject self, int32_t city, int32_t player, int32_t delay);
// (0x00474f20, mp_send_pause) The game paused or resumed by `player`, or -1
// for none: where the game runs and the player has no pause left nothing is
// sent, and where it runs and more than one person plays the player's era's
// count loses one.
void send_pause(rc::Cpu& c, MpObject self, int32_t player);
// (0x0046e3c0, mp_un_election) The United Nations' election called by the
// host for an AI owner of the wonder (game_check_victory): its candidates,
// the players in the game with the wonder or more than a quarter of the
// land or of the citizens, and where that is one alone the most populous
// other, sent to every player.
void un_election(rc::Cpu& c, MpObject self);
// (0x00473040, mp_save_game) The host's order to save a network game, from
// the game's menu: the file the save dialog chose, by its name alone as a
// search of the current folder spells it, and a new GUID, sent to every
// player with the time 0x4c80 in its head; each saves its own game under
// them (no file goes with it).
void save_game(rc::Cpu& c, MpObject self);
// (0x00470ee0, mp_send_build_city) The founding of a city by `unit`, which
// mp_key_down sends for the build key: where this machine's player acts,
// the unit's type can found cities, any war its tile's owner would need is
// confirmed, no founding of the unit's is sent yet (Unit::founding_sent)
// and the name is asked; it marks the unit.
void send_build_city(rc::Cpu& c, MpObject self, Unit unit);
// (0x00475240, mp_send_city_owner)
void send_city_owner(rc::Cpu& c, MpObject self, int32_t city, int32_t player);
// (0x00471700, mp_send_end_turn) The screen player's turn ended, sent to
// the host whatever the steps: where the player acts (in a game of type 0
// always, of type 2 never, of the others in its turn), this machine waits
// for no other and the last such message is more than two steps old. Its
// turn is then over (MpObject::turn_begun), and in a game of type 1 the
// main screen selects no unit.
void send_end_turn(rc::Cpu& c, MpObject self);
// (0x00471fb0, mp_send_production) The city's production, where the person
// confirms the switch (cities::confirm_production_switch).
void send_production(rc::Cpu& c, MpObject self, City city, int32_t type, int32_t id);
// (0x00471180, mp_send_battle) The unit's attack in `direction`, where this
// machine's player acts, the unit is not moving and has moves left, and the
// war that an attack there starts is confirmed; the main screen shows why
// the move fails where it does (COMBATCONQUER and the others), and the
// attack is sent all the same.
void send_battle(rc::Cpu& c, MpObject self, Unit unit, int32_t direction);
// (0x00471370, mp_send_capture) The unit's capture in `direction`, where it
// has moves left and the war it starts is confirmed.
void send_capture(rc::Cpu& c, MpObject self, Unit unit, int32_t direction);

// The senders of a message in a block of the heap, in a game of type 2
// alone, due as due_after gives it and timed by their own reckoning; a
// message not sent stays in the heap, as the original's does.

// (0x00470700, mp_send_unit_moved) The unit's move, timed by its id plus
// `mark`, sent where its moves are not held (mp_moves_held) and this machine
// speaks for its owner (its own, or on the host the computer's), and once the
// game's first steps have run.
void send_unit_moved(rc::Cpu& c, MpObject self, Unit unit, int32_t mark);
// (0x004708b0, mp_send_unit) The same of a unit made [guess], timed by its id
// plus `mark` plus 10000.
void send_unit(rc::Cpu& c, MpObject self, Unit unit, int32_t mark);
// (0x00470bd0, mp_send_city) The city's state, on the host alone, timed by
// its id plus 50000, whatever the game's steps; the second argument is read
// by nothing.
void send_city(rc::Cpu& c, MpObject self, int32_t city, int32_t unused);
// (0x00470a60, mp_send_step) The host's step, timed by `time` plus 999999,
// where no step's message is held already (the walk of the held messages
// from the first, net_queue_next_of_kind); and the players' panel's bar set to run
// from the step to its interval on (MpObject::progress_from, progress_to),
// told to the debugger (str_faction_upkeep).
void send_step(rc::Cpu& c, MpObject self, int32_t time);

// (0x005b5c20, unit_needs_war) Whether the unit's move into what `player`
// holds starts a war: never for a unit of hidden nationality (by its type,
// or its army's) unless `hidden_too`, and else where the player is another
// civilization's than the unit's owner, which is not at war with it
// (Player::at_war). Its first `false` leaves the upper bytes of eax as the
// ability's test left them, which no caller reads.
bool unit_needs_war(rc::Cpu& c, Unit unit, int32_t player, bool hidden_too);

// (0x004714c0, mp_send_unit_command) The command of the unit with id
// `unit`, where this machine's player acts, the list holds the unit and it
// can carry the command out. A pillage (0x10000008) goes as the unit's
// action, a pillage's of the tile's owner where the war it starts is
// confirmed (mp_make_unit_action, mp_send_to_all); an upgrade
// (0x10000100) only where the person confirms it.
void send_unit_command(rc::Cpu& c, MpObject self, int32_t unit, uint32_t command);
// (0x00472ec0, mp_send_bombard) The bombard of (x, y) by the unit with id
// `unit`, as the unit's action, where this machine's player acts: where the
// list holds the unit and a city's owner there (or, without one, the
// occupier) is one it must declare war on, only once the war is confirmed.
void send_bombard(rc::Cpu& c, MpObject self, int32_t unit, int32_t x, int32_t y, uint8_t flag_b);
// (0x00473520, mp_send_join) The unit with id `unit` joining at (x, y),
// where this machine's player acts and the list holds it; a step into a
// neighbour's tile only where the war it starts is confirmed.
void send_join(rc::Cpu& c, MpObject self, int32_t unit, int32_t x, int32_t y, uint8_t kind_of_join, uint8_t control);
// (0x004738f0, mp_send_air_action) The air unit's action at (x, y), where
// this machine's player acts: a bombing (1) or recon (6) only where the war
// against the city's owner there, or the occupier, is confirmed and a
// nuclear unit's strike prepared (units::prepare_nuke); a drop or patrol (5,
// 7) where the city's owner's is; the others as they are.
void send_air_action(rc::Cpu& c, MpObject self, int32_t unit, int32_t x, int32_t y, int32_t action);

// (0x00472a90, mp_send_deal) The trade agreed with `other`, its items copied
// from `ours` and `theirs` (0x264 of three dwords each).
void send_deal(rc::Cpu& c, MpObject self, int32_t player, int32_t other, gaddr<const int32_t> theirs,
               gaddr<const int32_t> ours);

// (0x004726a0, mp_send_audience) An audience asked of `other`, sent to its
// machine once since the reset, more than two steps into the bar, where the
// scenario's alliances do not set the two at war; where they do, the game's
// popup tells the screen player so (MP_DIPLOREJECT).
void send_audience(rc::Cpu& c, MpObject self, int32_t asker, int32_t asked);

} // namespace civ3::net

CIV3_NATIVE(thiscall, civ3::net::request_end, mp_request_end);
CIV3_NATIVE(thiscall, civ3::net::send_hurry, mp_send_hurry);
CIV3_NATIVE(thiscall, civ3::net::send_unit_name, mp_send_unit_name);
CIV3_NATIVE(thiscall, civ3::net::send_clear_deal, mp_send_clear_deal);
CIV3_NATIVE(thiscall, civ3::net::unit_wake, mp_unit_wake);
CIV3_NATIVE(thiscall, civ3::net::send_goto, mp_send_goto);
CIV3_NATIVE(thiscall, civ3::net::send_teleport, mp_send_teleport);
CIV3_NATIVE(thiscall, civ3::net::send_rate_change, mp_send_rate_change);
CIV3_NATIVE(thiscall, civ3::net::send_queue_set, mp_send_queue_set);
CIV3_NATIVE(thiscall, civ3::net::send_city_name, mp_send_city_name);
CIV3_NATIVE(thiscall, civ3::net::unit_set_state, mp_unit_set_state);
CIV3_NATIVE(thiscall, civ3::net::send_specialist_type, mp_send_specialist_type);
CIV3_NATIVE(thiscall, civ3::net::send_end_audience, mp_send_end_audience);
CIV3_NATIVE(thiscall, civ3::net::send_espionage, mp_send_espionage);
CIV3_NATIVE(thiscall, civ3::net::send_unit_target, mp_send_unit_target);
CIV3_NATIVE(thiscall, civ3::net::start_revolution, mp_start_revolution);
CIV3_NATIVE(thiscall, civ3::net::send_city_citizens, mp_send_city_citizens);
CIV3_NATIVE(thiscall, civ3::net::send_upgrade_all, mp_send_upgrade_all);
CIV3_NATIVE(thiscall, civ3::net::send_mobilization, mp_send_mobilization);
CIV3_NATIVE(thiscall, civ3::net::send_leave_group, mp_send_leave_group);
CIV3_NATIVE(thiscall, civ3::net::send_governor, mp_send_governor);
CIV3_NATIVE(thiscall, civ3::net::send_relation, mp_send_relation);
CIV3_NATIVE(thiscall, civ3::net::send_end_deals, mp_send_end_deals);
CIV3_NATIVE(thiscall, civ3::net::send_war, mp_send_war);
CIV3_NATIVE(thiscall, civ3::net::send_create_unit, mp_send_create_unit);
CIV3_NATIVE(thiscall, civ3::net::send_unit_action, mp_send_unit_action);
CIV3_NATIVE(thiscall, civ3::net::send_step_delay, mp_send_step_delay);
CIV3_NATIVE(thiscall, civ3::net::send_fortify_all, mp_send_fortify_all);
CIV3_NATIVE(thiscall, civ3::net::send_wake_all, mp_send_wake_all);
CIV3_NATIVE(thiscall, civ3::net::send_city_rally, mp_send_city_rally);
CIV3_NATIVE(thiscall, civ3::net::send_defensive_bombard, mp_send_defensive_bombard);
CIV3_NATIVE(thiscall, civ3::net::send_nuke, mp_send_nuke);
CIV3_NATIVE(thiscall, civ3::net::send_missile_tile, mp_send_missile_tile);
CIV3_NATIVE(thiscall, civ3::net::send_missile_bombard, mp_send_missile_bombard);
CIV3_NATIVE(thiscall, civ3::net::send_interception, mp_send_interception);
CIV3_NATIVE(thiscall, civ3::net::send_air_bombard, mp_send_air_bombard);
CIV3_NATIVE(thiscall, civ3::net::send_expression, mp_send_expression);
CIV3_NATIVE(thiscall, civ3::net::send_preferences, mp_send_preferences);
CIV3_NATIVE(thiscall, civ3::net::send_wake_transported, mp_send_wake_transported);
CIV3_NATIVE(thiscall, civ3::net::send_research, mp_send_research);
CIV3_NATIVE(thiscall, civ3::net::send_check_elimination, mp_send_check_elimination);
CIV3_NATIVE(thiscall, civ3::net::send_diplomacy, mp_send_diplomacy);
CIV3_NATIVE(thiscall, civ3::net::send_pillage, mp_send_pillage);
CIV3_NATIVE(thiscall, civ3::net::send_unit_experience, mp_send_unit_experience);
CIV3_NATIVE(thiscall, civ3::net::send_unit_status, mp_send_unit_status);
CIV3_NATIVE(thiscall, civ3::net::send_attack, mp_send_attack);
CIV3_NATIVE(thiscall, civ3::net::send_end_deal_item, mp_send_end_deal_item);
CIV3_NATIVE(thiscall, civ3::net::send_drop_player, mp_send_drop_player);
CIV3_NATIVE(thiscall, civ3::net::send_landmass_rally, mp_send_landmass_rally);
CIV3_NATIVE(thiscall, civ3::net::send_rebase, mp_send_rebase);
CIV3_NATIVE(thiscall, civ3::net::make_bombard_tile, mp_make_bombard_tile);
CIV3_NATIVE(thiscall, civ3::net::make_government, mp_make_government);
CIV3_NATIVE(thiscall, civ3::net::make_unit_action, mp_make_unit_action);
CIV3_NATIVE(thiscall, civ3::net::make_despawn, mp_make_despawn);
CIV3_NATIVE(thiscall, civ3::net::make_capture, mp_make_capture);
CIV3_NATIVE(thiscall, civ3::net::despawn, mp_despawn);
CIV3_NATIVE(thiscall, civ3::net::unlock_technology, mp_unlock_technology);
CIV3_NATIVE(thiscall, civ3::net::send_abandon_city, mp_send_abandon_city);
CIV3_NATIVE(thiscall, civ3::net::send_pause, mp_send_pause);
CIV3_NATIVE(thiscall, civ3::net::un_election, mp_un_election);
CIV3_NATIVE(thiscall, civ3::net::save_game, mp_save_game);
CIV3_NATIVE(thiscall, civ3::net::send_build_city, mp_send_build_city);
CIV3_NATIVE(thiscall, civ3::net::send_city_owner, mp_send_city_owner);
CIV3_NATIVE(thiscall, civ3::net::send_end_turn, mp_send_end_turn);
CIV3_NATIVE(thiscall, civ3::net::send_production, mp_send_production);
CIV3_NATIVE(thiscall, civ3::net::send_battle, mp_send_battle);
CIV3_NATIVE(thiscall, civ3::net::send_capture, mp_send_capture);
CIV3_NATIVE(thiscall, civ3::net::send_unit_moved, mp_send_unit_moved);
CIV3_NATIVE(thiscall, civ3::net::send_unit, mp_send_unit);
CIV3_NATIVE(thiscall, civ3::net::send_city, mp_send_city);
CIV3_NATIVE(thiscall, civ3::net::send_step, mp_send_step);
CIV3_NATIVE(thiscall, civ3::net::unit_needs_war, unit_needs_war);
CIV3_NATIVE(thiscall, civ3::net::send_unit_command, mp_send_unit_command);
CIV3_NATIVE(thiscall, civ3::net::send_bombard, mp_send_bombard);
CIV3_NATIVE(thiscall, civ3::net::send_join, mp_send_join);
CIV3_NATIVE(thiscall, civ3::net::send_air_action, mp_send_air_action);
CIV3_NATIVE(thiscall, civ3::net::send_deal, mp_send_deal);
CIV3_NATIVE(thiscall, civ3::net::send_audience, mp_send_audience);
