// The network object's queries and changes that game rules and the
// interface call behind is_multiplayer, apart from the messages' senders
// (net/senders.h): its queues of animations and of moves, the messages it
// holds, the step's numbers, and the players' records.
#pragma once

#include "civ3/game/unit.h"
#include "civ3/guest/native.h"
#include "civ3/net/mp_object.h"
#include "civ3/net/net_queue.h"
#include "civ3/guest/view.h"

namespace civ3::net {

// (0x0046f640, mp_due_step) The step from which a message made now is
// handled, two after this one (mp_message_make inlines it).
int32_t due_step(rc::Cpu& c, MpObject self);
// (0x0046f650, mp_step_time) The ms since the step began, timeGetTime's.
uint32_t step_time(rc::Cpu& c, MpObject self);
// (0x0046f7d0, mp_moves_held) Whether the unit with id `unit` has its moves
// held back: never, the original's answer whatever it is asked (its `xor
// al, al`), which the senders of a unit's moves test.
bool moves_held(rc::Cpu& c, MpObject self, int32_t unit);
// (0x0046be30, mp_holds_unit) Whether the queue of animations holds an
// entry of the unit (mp::animation_queued, all 0x2000 entries).
bool holds_unit(rc::Cpu& c, MpObject self, Unit unit);
// (0x0046b9f0, mp_queue_animation) An animation of the unit queued for the
// other players' screens (mp::queue_entry), of none where there is no unit;
// its name was mp_send_unit_animation, but it sends nothing.
void queue_animation(rc::Cpu& c, MpObject self, Unit unit, int32_t kind, int32_t player, uint8_t flag_b, int32_t apart,
                     int32_t by, int32_t facing, uint8_t flag_c, uint32_t time, int32_t last);
// (0x00470c90, mp_queue_build_city) The current unit's founding of a city
// queued as its animation (kind 0xc), where this machine's player acts, the
// game is not paused, more than three steps have run since the reset, no
// animation of the unit is queued yet and it can found a city
// (units::can_perform_command's 0x20000002). Its name was
// mp_send_build_city, but it sends nothing.
void queue_build_city(rc::Cpu& c, MpObject self);
// (0x0046be70, mp_forget_unit) The unit with id `unit` out of both queues
// (mp::forget_unit).
void forget_unit(rc::Cpu& c, MpObject self, int32_t unit);
// (0x00469590, mp_unit_busy) Whether the unit with id `unit` is busy with
// the network game's actions: where the unit list holds it and it is not
// network_ready; 1 or 0 in eax.
int32_t unit_busy(rc::Cpu& c, MpObject self, int32_t unit);
// (0x00469780, mp_slot_of_player) The record (1 to 8) of the machine that
// plays `player`, 9 for none (mp_player::machine_of).
int32_t slot_of_player(rc::Cpu& c, MpObject self, int32_t player);
// (0x0046f880, mp_drop_player) The machine of record `record` added to the
// setup's free slots with its name and DirectPlay id and the flag 1, as a
// player gone [guess] (mp_slot_add, 0x0047b300).
void drop_player(rc::Cpu& c, MpObject self, int32_t record);
// (0x004845c0, net_queue_remove) The node at the cursor of the queue
// removed and deleted, where there is one: the first's makes the next the
// first and leaves the cursor at the deleted node (the original's, which its
// callers move on from at once: mp_forget_city's walk), any other's makes
// the node before it the cursor.
void queue_remove(rc::Cpu& c, NetQueue q);
// (0x0046f7e0, mp_forget_city) The held messages of the city with id `city`
// (kind city, 0x2e) whose due step has come, as the step plus the interval
// gives it (-1 where the setup has no timer) compared unsigned, removed; and its pending
// abandonment cleared (globals::mp_abandons).
void forget_city(rc::Cpu& c, MpObject self, int32_t city);

} // namespace civ3::net

CIV3_NATIVE(thiscall, civ3::net::due_step, mp_due_step);
CIV3_NATIVE(thiscall, civ3::net::step_time, mp_step_time);
CIV3_NATIVE(thiscall, civ3::net::moves_held, mp_moves_held);
CIV3_NATIVE(thiscall, civ3::net::holds_unit, mp_holds_unit);
CIV3_NATIVE(thiscall, civ3::net::forget_unit, mp_forget_unit);
CIV3_NATIVE(thiscall, civ3::net::queue_animation, mp_queue_animation);
CIV3_NATIVE(thiscall, civ3::net::queue_build_city, mp_queue_build_city);
CIV3_NATIVE(thiscall, civ3::net::unit_busy, mp_unit_busy);
CIV3_NATIVE(thiscall, civ3::net::slot_of_player, mp_slot_of_player);
CIV3_NATIVE(thiscall, civ3::net::drop_player, mp_drop_player);
CIV3_NATIVE(thiscall, civ3::net::queue_remove, net_queue_remove);
CIV3_NATIVE(thiscall, civ3::net::forget_city, mp_forget_city);
