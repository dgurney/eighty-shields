// The network game's received messages (civ3/net/received*.cpp): the handler
// of each kind that 0x0046f8b0 hands a held message to, by its jump table at
// 0x0047055c, once the step its head names has come (net/message.h). Each
// handler is a method of the network object, which most leave unread, and
// takes the message it is handed.
//
// The messages' layouts are here, one per kind, named after MessageKind, each
// the head and every field that its handler reads, at the size its sender
// makes it (mp_message_make's size). A field of the sender's that no handler
// reads is padding here.
#pragma once

#include "civ3/guest/override.h"
#include "civ3/game/city.h"
#include "civ3/game/player.h"
#include "civ3/guest/native.h"
#include "civ3/net/message.h"
#include "civ3/net/messages.h"
#include "civ3/net/mp_object.h"
#include "civ3/ui/diplomacy_form.h"
#include "civ3/ui/main_screen.h"
#include "civ3/guest/view.h"

#include <cstdint>

namespace civ3::net {

// A player's palace as it stands (mp_send_palace, 0x00475830): the fields of
// its record in globals::palaces (civ3/game/palace.h) that the handler copies
// into it, all but its levels to build.
struct PalaceMessage {
	MessageHead head;           // 0x00
	int32_t player;                    // 0x30
	uint32_t achievements;             // 0x34
	int32_t parts[32];                 // 0x38
	int32_t levels_offered;            // 0xb8
	int32_t levels_built;              // 0xbc
	uint32_t built;                    // 0xc0
	CIV3_FIELDS(head, player, achievements, parts, levels_offered, levels_built, built)
	static constexpr MessageKind kind = MessageKind::palace;
};
static_assert(offsetof(PalaceMessage, parts) == 0x38);
static_assert(offsetof(PalaceMessage, built) == 0xc0);
static_assert(sizeof(PalaceMessage) == 0xc4);

// The players' contacts (0x00476330 at the host's step, 0x00476716): each
// player's 32 dwords of Player::contact, of which the handler takes only the
// first 8 of the first 8 players (0x0047a5a0..0x0047a5dd).
struct ContactsMessage {
	MessageHead head;           // 0x000
	uint32_t contact[32][32];          // 0x030, by player and other
	CIV3_FIELDS(head, contact)
	static constexpr MessageKind kind = MessageKind::contacts;
	// The players and the others that the handler takes.
	static constexpr uint32_t taken = 8;
};
static_assert(sizeof(ContactsMessage) == 0x1030);

// An order added to a city's queue (0x0046cf40, the host's turn of a city):
// the city, then city_queue_add's index, id and type.
struct QueueAddMessage {
	MessageHead head;           // 0x00
	int32_t city;                      // 0x30
	int32_t index;                     // 0x34
	int32_t id;                        // 0x38
	int32_t type;                      // 0x3c
	CIV3_FIELDS(head, city, index, id, type)
	static constexpr MessageKind kind = MessageKind::queue_add;
};
static_assert(sizeof(QueueAddMessage) == 0x40);

// A city founded by a unit (0x00470ee0, from the founding's command): the
// sender's screen player, the unit, the tile, the city's name and the
// governor's settings of the new city (the sender's capital's, or the
// game's defaults: City::governor, build_never and build_often).
struct FoundCityMessage {
	MessageHead head;           // 0x000
	int32_t player;                    // 0x030
	int32_t unit;                      // 0x034
	int32_t x;                         // 0x038
	int32_t y;                         // 0x03c
	FixedString<0x100> name;           // 0x040
	uint32_t governor;                 // 0x140
	uint32_t build_never;              // 0x144
	uint32_t build_often;              // 0x148
	CIV3_FIELDS(head, player, unit, x, y, name, governor, build_never, build_often)
	static constexpr MessageKind kind = MessageKind::build_city;
};
static_assert(offsetof(FoundCityMessage, governor) == 0x140);
static_assert(sizeof(FoundCityMessage) == 0x14c);

// An airdrop's end (0x0046bf10): the unit, the tile and whether it drops
// its passengers (unit_airdrop_passengers) or lands (unit_land_airdrop).
struct AirdropMessage {
	MessageHead head;           // 0x00
	int32_t unit;                      // 0x30
	int32_t x;                         // 0x34
	int32_t y;                         // 0x38
	uint8_t passengers;                // 0x3c
	uint8_t pad0[3];
	CIV3_FIELDS(head, unit, x, y, passengers)
	static constexpr MessageKind kind = MessageKind::airdrop;
};
static_assert(sizeof(AirdropMessage) == 0x40);

struct InterceptedMessage {
	MessageHead head;           // 0x00
	int32_t interceptor;               // 0x30
	int32_t bomber;                    // 0x34
	int32_t x;                         // 0x38
	int32_t y;                         // 0x3c
	uint8_t interceptor_won;           // 0x40
	uint8_t pad0[3];
	CIV3_FIELDS(head, interceptor, bomber, x, y, interceptor_won)
	static constexpr MessageKind kind = MessageKind::intercepted;
};
static_assert(sizeof(InterceptedMessage) == 0x44);

// A city's queue emptied (mp_send_clear_queue, 0x00474e60): the city.
struct ClearQueueMessage {
	MessageHead head;           // 0x00
	int32_t city;                      // 0x30
	CIV3_FIELDS(head, city)
	static constexpr MessageKind kind = MessageKind::clear_queue;
};
static_assert(sizeof(ClearQueueMessage) == 0x34);

// A choice of the spaceship screen's (mp_send_spaceship_choice,
// 0x00475b30): the city, another whose queue gives the part up and the
// queue's entry and one (0 for its production), the part (an improvement),
// the choice (Choice) and the player.
struct SpaceshipChoiceMessage {
	MessageHead head;           // 0x00
	int32_t city;                      // 0x30
	int32_t other;                     // 0x34
	int32_t entry;                     // 0x38
	int32_t part;                      // 0x3c
	int32_t choice;                    // 0x40
	int32_t player;                    // 0x44
	CIV3_FIELDS(head, city, other, entry, part, choice, player)
	static constexpr MessageKind kind = MessageKind::spaceship_choice;
	// The choices, as the handler's jump table (0x0047a418) takes them:
	// the city shown, the part built now, next or last.
	enum Choice : int32_t { show_city, build_now, build_next, build_last };
};
static_assert(sizeof(SpaceshipChoiceMessage) == 0x48);

// A city that flips to another player by its culture (0x0046cf40, the
// host's turn of a city): the player and the city.
struct CaptureCityMessage {
	MessageHead head;           // 0x00
	int32_t player;                    // 0x30
	int32_t city;                      // 0x34
	CIV3_FIELDS(head, player, city)
	static constexpr MessageKind kind = MessageKind::capture_city;
};
static_assert(sizeof(CaptureCityMessage) == 0x38);

// A player's research goals, as the science advisor queues them
// (mp_send_goals, 0x00471790): the player and a copy of its goals'
// ring (Player::research_goals), at 0x34.
struct GoalsMessage {
	MessageHead head;
	int32_t player;
	uint32_t ring_type; // mp_send_goals writes the original ring vtable word.
	uint8_t changed;
	uint8_t padding[3];
	int32_t start;
	int32_t count;
	int32_t items[256];
	CIV3_FIELDS(head, player, ring_type, changed, start, count, items)
	static constexpr MessageKind kind = MessageKind::goals;

	// (0x0047a920, mp_goals_message_ring) The message's ring of goals copied
	// into `out`, which it returns.
	Ring* ring(Ring* out);
};
static_assert(offsetof(GoalsMessage, ring_type) == 0x34);
static_assert(offsetof(GoalsMessage, items) == 0x44);
static_assert(sizeof(GoalsMessage) == 0x444);

// Two players: an alliance's peace (mp_send_alliance_peace, 0x00476040) and
// the end of their deals (mp_send_end_deals, 0x00473c30).
struct TwoPlayersMessage {
	MessageHead head;           // 0x00
	int32_t player;                    // 0x30
	int32_t other;                     // 0x34
	CIV3_FIELDS(head, player, other)
};
static_assert(sizeof(TwoPlayersMessage) == 0x38);

struct AlliancePeaceMessage : TwoPlayersMessage {
	static constexpr MessageKind kind = MessageKind::alliance_peace;
};

// A deal's acceptance on the diplomacy screen (mp_send_accept_deal,
// 0x00472940): the player who accepts.
struct AcceptDealMessage {
	MessageHead head;           // 0x00
	int32_t player;                    // 0x30
	CIV3_FIELDS(head, player)
	static constexpr MessageKind kind = MessageKind::accept_deal;
};
static_assert(sizeof(AcceptDealMessage) == 0x34);

// A change of the diplomacy screen's table (mp_send_offer, 0x004729c0): the
// player who makes it, the offer's index in that side's list, its kind
// (DiplomacyForm::Category), sub and amount, and the change (Change).
struct OfferMessage {
	MessageHead head;           // 0x00
	int32_t player;                    // 0x30
	int32_t index;                     // 0x34
	int32_t category;                  // 0x38
	int32_t sub;                       // 0x3c
	int32_t amount;                    // 0x40
	int32_t change;                    // 0x44
	CIV3_FIELDS(head, player, index, category, sub, amount, change)
	static constexpr MessageKind kind = MessageKind::offer;
	// The changes: an offer put on the table, one taken off, or the table
	// cleared.
	enum Change : int32_t { put = 0, withdraw = 1, clear = 2 };
};
static_assert(sizeof(OfferMessage) == 0x48);

// The steps' interval, the host's at its step (0x00476330): the step's
// interval (MpObject::interval), which the handler sets.
struct IntervalMessage {
	MessageHead head;           // 0x00
	int32_t interval;                  // 0x30
	CIV3_FIELDS(head, interval)
	static constexpr MessageKind kind = MessageKind::interval;
};
static_assert(sizeof(IntervalMessage) == 0x34);

// A person's vote in it (0x00478fe0): the voter, the screen player of its
// machine, and its choice, a candidate or 0 to abstain.
struct UnVoteMessage {
	MessageHead head;           // 0x00
	int32_t voter;                     // 0x30
	int32_t choice;                    // 0x34
	CIV3_FIELDS(head, voter, choice)
	static constexpr MessageKind kind = MessageKind::un_vote;
};
static_assert(sizeof(UnVoteMessage) == 0x38);

// The kinds that the held messages' switch (0x0046f8b0) handles itself,
// by their senders.

// A city's tile worked or let go (mp_send_work_tile, 0x00471940): the
// city's area's tile and the city.
struct WorkTileMessage {
	MessageHead head;           // 0x00
	uint8_t pad0[4];                   // 0x30
	int32_t tile;                      // 0x34
	int32_t city;                      // 0x38
	CIV3_FIELDS(head, tile, city)
	static constexpr MessageKind kind = MessageKind::work_tile;
};
static_assert(sizeof(WorkTileMessage) == 0x3c);

// The trespassers bounced (mp_send_bounce_trespassers, 0x00473dd0): the
// player and the other, whose units it bounces.
struct BounceTrespassersMessage {
	MessageHead head;           // 0x00
	int32_t player;                    // 0x30
	int32_t other;                     // 0x34
	CIV3_FIELDS(head, player, other)
	static constexpr MessageKind kind = MessageKind::bounce_trespassers;
};
static_assert(sizeof(BounceTrespassersMessage) == 0x38);

// A city's order restored (0x0046cf40, DISORDER_REPORT): the city.
struct CityRestoreOrderMessage {
	MessageHead head;           // 0x00
	int32_t city;                      // 0x30
	CIV3_FIELDS(head, city)
	static constexpr MessageKind kind = MessageKind::city_restore_order;
};
static_assert(sizeof(CityRestoreOrderMessage) == 0x34);

// An improvement sold (mp_send_sell_improvement, 0x004747f0): the city, the
// improvement and city_sell_improvement's flag.
struct SellImprovementMessage {
	MessageHead head;           // 0x00
	int32_t city;                      // 0x30
	int32_t building;                  // 0x34
	uint8_t set_status;                // 0x38
	uint8_t pad0[3];
	CIV3_FIELDS(head, city, building, set_status)
	static constexpr MessageKind kind = MessageKind::sell_improvement;
};
static_assert(sizeof(SellImprovementMessage) == 0x3c);

// (0x0056aa40, player_carry_out_espionage) A mission of the agent of a kind
// (1 or 2) set up and carried out, where the city list holds the city.
void player_carry_out_espionage(Player* self, int32_t chance, int32_t city, int32_t unknown_34, int32_t cost, int32_t mission, int32_t agent);
// (0x004f5160, mp_world_turn) The world's part of a network game's turn,
// which the host's step runs in a game of type 2: the plague, the climate,
// the resources' upkeep and the culture's leaders; outside a network game
// the history book where its years have come (1000 before the era 2, 500
// from it); the cities' trade connections, the power ranking, the scores'
// averages, the turn counted, the history's record of it, the main
// interface and the map redrawn, the units' art refreshed and the deferred
// deletions flushed.
void world_turn();
} // namespace civ3::net

