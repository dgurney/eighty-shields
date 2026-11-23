// The network game's battles and animations of the poll (civ3/net/battles.cpp):
// the battles of the units whose attacks wait (mp_object's `attacks`), and the
// queued animations and moves that the other players' messages leave
// (civ3/include/civ3/game/animation_queue.h), with the messages they send.
#pragma once

#include "civ3/guest/native.h"
#include "civ3/net/message.h"
#include "civ3/net/mp_object.h"
#include "civ3/guest/view.h"

namespace civ3::net {

// A unit's death that the other machines are to play (kind 0x3d, the
// constructor 0x0047aa60's, and mp_despawn's): its id, a player [what:
// mp_fight and the animations pass 0 or the queued entry's player, and
// mp_despawn the killer], and the flags that the handler passes
// unit_despawn (0x0046f8b0's case, 0x004700af to 0x004700c9).
struct DespawnMessageLayout {
	embed<MessageHead> head;           // 0x00
	int32_t unit;                      // 0x30
	int32_t player;                    // 0x34
	uint8_t count_loss;                // 0x38
	uint8_t lose_aircraft_passengers;  // 0x39
	uint8_t keep_landmass;             // 0x3a
	uint8_t keep_landmass_too;         // 0x3b
};
static_assert(offsetof(DespawnMessageLayout, count_loss) == 0x38);
static_assert(offsetof(DespawnMessageLayout, keep_landmass_too) == 0x3b);
static_assert(sizeof(DespawnMessageLayout) == 0x3c);

struct DespawnMessage : View<DespawnMessage, DespawnMessageLayout> {
	using View::View;
	CIV3_FIELDS(head, unit, player, count_loss, lose_aircraft_passengers, keep_landmass, keep_landmass_too)
	static constexpr MessageKind kind = MessageKind::despawn;
};

// A unit's move into the tile it won toward (kind 0x5c, the constructor
// 0x0047aaa0's): the screen player that sends it, the unit, the direction
// and the place it moves from.
struct CaptureMessageLayout {
	embed<MessageHead> head;           // 0x00
	int32_t player;                    // 0x30
	int32_t unit;                      // 0x34
	int32_t direction;                 // 0x38
	int32_t x;                         // 0x3c
	int32_t y;                         // 0x40
};
static_assert(offsetof(CaptureMessageLayout, y) == 0x40);
static_assert(sizeof(CaptureMessageLayout) == 0x44);

struct CaptureMessage : View<CaptureMessage, CaptureMessageLayout> {
	using View::View;
	CIV3_FIELDS(head, player, unit, direction, x, y)
	static constexpr MessageKind kind = MessageKind::capture;
};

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
bool fight_attacks(rc::Cpu& c, MpObject self, bool again);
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
void play_animations(rc::Cpu& c, MpObject self);

} // namespace civ3::net

CIV3_NATIVE(thiscall, civ3::net::fight_attacks, mp_fight);
CIV3_NATIVE(thiscall, civ3::net::play_animations, mp_play_animations);
