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
struct DespawnMessage {
	MessageHead head;           // 0x00
	int32_t unit;                      // 0x30
	int32_t player;                    // 0x34
	uint8_t count_loss;                // 0x38
	uint8_t lose_aircraft_passengers;  // 0x39
	uint8_t keep_landmass;             // 0x3a
	uint8_t keep_landmass_too;         // 0x3b
	CIV3_FIELDS(head, unit, player, count_loss, lose_aircraft_passengers, keep_landmass, keep_landmass_too)
	static constexpr MessageKind kind = MessageKind::despawn;

	// (0x0047aa60, mp_make_despawn)
	DespawnMessage* make(int32_t unit, int32_t killer, uint8_t count_loss, uint8_t lose_aircraft_passengers, uint8_t keep_landmass, uint8_t keep_landmass_too);
};
static_assert(offsetof(DespawnMessage, count_loss) == 0x38);
static_assert(offsetof(DespawnMessage, keep_landmass_too) == 0x3b);
static_assert(sizeof(DespawnMessage) == 0x3c);

// A unit's move into the tile it won toward (kind 0x5c, the constructor
// 0x0047aaa0's): the screen player that sends it, the unit, the direction
// and the place it moves from.
struct CaptureMessage {
	MessageHead head;           // 0x00
	int32_t player;                    // 0x30
	int32_t unit;                      // 0x34
	int32_t direction;                 // 0x38
	int32_t x;                         // 0x3c
	int32_t y;                         // 0x40
	CIV3_FIELDS(head, player, unit, direction, x, y)
	static constexpr MessageKind kind = MessageKind::capture;

	// (0x0047aaa0, mp_make_capture)
	CaptureMessage* make(int32_t player, int32_t unit, int32_t direction, int32_t x, int32_t y);
};
static_assert(offsetof(CaptureMessage, y) == 0x40);
static_assert(sizeof(CaptureMessage) == 0x44);

} // namespace civ3::net

