// The network game's messages that the senders make (civ3/net/senders.cpp),
// one layout per kind of message.h: the head and the fields that its
// sender writes. A field that the sender leaves unset is padding of the
// layout, and the tester's stub of mp_message_send leaves it out of what it
// records only where the receiver is shown not to read it
// (tools/tester/crates/gen-stubs/src/messages.rs).
#pragma once

#include "civ3/net/battles.h"
#include "civ3/net/message.h"
#include "civ3/net/session_messages.h"
#include "civ3/guest/view.h"

#include <cstdint>

namespace civ3::net {

// A city's rush (mp_send_hurry's): the city, the player that rushes it (the
// screen player) and why, as city_hurry takes it.
struct HurryMessage {
	MessageHead head;           // 0x00
	int32_t city;                      // 0x30, its id
	int32_t player;                    // 0x34
	int32_t reason;                    // 0x38
	CIV3_FIELDS(head, city, player, reason)
	static constexpr MessageKind kind = MessageKind::hurry;
};
static_assert(offsetof(HurryMessage, city) == 0x30);
static_assert(offsetof(HurryMessage, reason) == 0x38);
static_assert(sizeof(HurryMessage) == 0x3c);

// A unit's new name (mp_send_unit_name's): the unit's id and the name, a C
// string that the sender copies up to its NUL and the receiver
// (0x0046f8b0's case, 0x004701a8) copies so into the unit's.
struct UnitNameMessage {
	MessageHead head;           // 0x00
	int32_t unit;                      // 0x30
	FixedString<0x3c> name;            // 0x34
	CIV3_FIELDS(head, unit, name)
	static constexpr MessageKind kind = MessageKind::unit_name;
};
static_assert(offsetof(UnitNameMessage, name) == 0x34);
static_assert(sizeof(UnitNameMessage) == 0x70);

// A unit woken (mp_unit_wake, 0x00471a20): the unit and where it was.
struct UnitWakeMessage {
	MessageHead head;           // 0x00
	int32_t owner;                     // 0x30, the unit's owner, which the sender writes and its handler does not read
	int32_t unit;                      // 0x34
	int32_t x;                         // 0x38
	int32_t y;                         // 0x3c
	CIV3_FIELDS(head, owner, unit, x, y)
	static constexpr MessageKind kind = MessageKind::unit_wake;
};
static_assert(sizeof(UnitWakeMessage) == 0x40);

// A unit's go-to (mp_send_goto, 0x00471b10): the unit's id, its destination
// and where it was as the sender ordered it.
struct GoToMessage {
	MessageHead head;           // 0x00
	int32_t player;                    // 0x30, the screen player, which the sender writes and its handler does not read
	int32_t unit;                      // 0x34
	int32_t goto_x;                    // 0x38
	int32_t goto_y;                    // 0x3c
	int32_t x;                         // 0x40
	int32_t y;                         // 0x44
	CIV3_FIELDS(head, player, unit, goto_x, goto_y, x, y)
	static constexpr MessageKind kind = MessageKind::go_to;
};
static_assert(sizeof(GoToMessage) == 0x48);

// A player's rate moved by the slider (mp_send_rate_change, 0x00471de0): the
// player, the change in tenths and which rate, science's where set, else
// luxury's; tax takes up or gives what the others leave of the ten.
struct RateChangeMessage {
	MessageHead head;           // 0x00
	int32_t player;                    // 0x30
	int32_t change;                    // 0x34
	uint8_t science;                   // 0x38
	uint8_t pad0[3];
	CIV3_FIELDS(head, player, change, science)
	static constexpr MessageKind kind = MessageKind::rate_change;
};
static_assert(offsetof(RateChangeMessage, science) == 0x38);
static_assert(sizeof(RateChangeMessage) == 0x3c);

// A city's build queue changed (mp_send_queue_set's, from the city
// screen, city_form_methods.cpp): the city's owner and id, and the
// item's type, its record, its row in the queue, whether it is added and
// the selected row.
struct QueueSetMessage {
	MessageHead head;           // 0x00
	int32_t owner;                     // 0x30, the city's owner byte
	int32_t city;                      // 0x34, its id
	int32_t type;                      // 0x38
	int32_t id;                        // 0x3c
	int32_t row;                       // 0x40
	int32_t add;                       // 0x44
	int32_t selected;                  // 0x48
	CIV3_FIELDS(head, owner, city, type, id, row, add, selected)
	static constexpr MessageKind kind = MessageKind::queue_set;
};
static_assert(offsetof(QueueSetMessage, owner) == 0x30);
static_assert(offsetof(QueueSetMessage, city) == 0x34);
static_assert(offsetof(QueueSetMessage, type) == 0x38);
static_assert(offsetof(QueueSetMessage, id) == 0x3c);
static_assert(offsetof(QueueSetMessage, row) == 0x40);
static_assert(offsetof(QueueSetMessage, add) == 0x44);
static_assert(offsetof(QueueSetMessage, selected) == 0x48);
static_assert(sizeof(QueueSetMessage) == 0x4c);

// A city's new name (mp_send_city_name's): the city's id and the name, a
// C string that the sender copies up to its NUL and the receiver
// (0x0046f8b0's case, 0x0046faa7) copies with strncpy into the city's.
struct CityNameMessage {
	MessageHead head;           // 0x00
	int32_t city;                      // 0x30
	FixedString<0x100> name;           // 0x34
	CIV3_FIELDS(head, city, name)
	static constexpr MessageKind kind = MessageKind::city_name;
};
static_assert(offsetof(CityNameMessage, city) == 0x30);
static_assert(offsetof(CityNameMessage, name) == 0x34);
static_assert(sizeof(CityNameMessage) == 0x134);

// A unit's orders set (mp_unit_set_state, 0x00472190): the unit's id, the
// state, and the sender's screen player, which the handler leaves.
struct UnitSetStateMessage {
	MessageHead head;           // 0x00
	int32_t unit;                      // 0x30
	int32_t state;                     // 0x34, Unit::State
	int32_t player;                    // 0x38
	CIV3_FIELDS(head, unit, state, player)
	static constexpr MessageKind kind = MessageKind::unit_set_state;
};
static_assert(sizeof(UnitSetStateMessage) == 0x3c);

// A citizen's worker type changed (mp_send_specialist_type, 0x00472340): the
// citizen's index in its city's citizens, the city and the CTZN record.
struct SpecialistTypeMessage {
	MessageHead head;           // 0x00
	int32_t citizen;                   // 0x30
	int32_t city;                      // 0x34
	int32_t worker_type;               // 0x38
	CIV3_FIELDS(head, citizen, city, worker_type)
	static constexpr MessageKind kind = MessageKind::specialist_type;
};
static_assert(sizeof(SpecialistTypeMessage) == 0x3c);

// A spy's mission (mp_send_espionage's, espionage_missions.cpp): the
// player (the screen player), the mission's chance, the city's id, a
// dword that the missions pass as -1, the cost, the mission and the
// spy's kind.
struct EspionageMessage {
	MessageHead head;           // 0x00
	int32_t player;                    // 0x30
	int32_t chance;                    // 0x34
	int32_t city;                      // 0x38
	int32_t unknown_3c;                // 0x3c
	int32_t cost;                      // 0x40
	int32_t mission;                   // 0x44
	int32_t spy_kind;                  // 0x48
	CIV3_FIELDS(head, player, chance, city, unknown_3c, cost, mission, spy_kind)
	static constexpr MessageKind kind = MessageKind::espionage;
};
static_assert(offsetof(EspionageMessage, player) == 0x30);
static_assert(offsetof(EspionageMessage, chance) == 0x34);
static_assert(offsetof(EspionageMessage, city) == 0x38);
static_assert(offsetof(EspionageMessage, unknown_3c) == 0x3c);
static_assert(offsetof(EspionageMessage, cost) == 0x40);
static_assert(offsetof(EspionageMessage, mission) == 0x44);
static_assert(offsetof(EspionageMessage, spy_kind) == 0x48);
static_assert(sizeof(EspionageMessage) == 0x4c);

// A unit's command at a tile (mp_send_unit_target, 0x00472d80): the unit, the
// tile and the main screen's mode of the command (MainScreen::unit_target),
// and where the unit was.
struct UnitTargetMessage {
	MessageHead head;           // 0x00
	int32_t unit;                      // 0x30
	int32_t target_x;                  // 0x34
	int32_t target_y;                  // 0x38
	int32_t mode;                      // 0x3c
	int32_t x;                         // 0x40
	int32_t y;                         // 0x44
	CIV3_FIELDS(head, unit, target_x, target_y, mode, x, y)
	static constexpr MessageKind kind = MessageKind::unit_target;
};
static_assert(sizeof(UnitTargetMessage) == 0x48);

// A player's revolution (mp_start_revolution's): the player.
struct StartRevolutionMessage {
	MessageHead head;           // 0x00
	int32_t player;                    // 0x30
	CIV3_FIELDS(head, player)
	static constexpr MessageKind kind = MessageKind::start_revolution;
};
static_assert(offsetof(StartRevolutionMessage, player) == 0x30);
static_assert(sizeof(StartRevolutionMessage) == 0x34);

// A city's citizens changed (mp_send_city_citizens's, city_citizens.cpp
// and the city screen's draft): the city's id, the specialist kind, the
// citizen's index and the worker's (each -1 for none) and a flag, a byte
// that the handler (0x00478350) never reads.
struct CityCitizensMessage {
	MessageHead head;           // 0x00
	int32_t city;                      // 0x30
	int32_t specialist;                // 0x34
	int32_t citizen;                   // 0x38
	int32_t worker;                    // 0x3c
	uint8_t flag;                      // 0x40
	uint8_t pad0[3];                  // 0x41, unset
	CIV3_FIELDS(head, city, specialist, citizen, worker, flag)
	static constexpr MessageKind kind = MessageKind::city_citizens;
};
static_assert(offsetof(CityCitizensMessage, city) == 0x30);
static_assert(offsetof(CityCitizensMessage, specialist) == 0x34);
static_assert(offsetof(CityCitizensMessage, citizen) == 0x38);
static_assert(offsetof(CityCitizensMessage, worker) == 0x3c);
static_assert(offsetof(CityCitizensMessage, flag) == 0x40);
static_assert(sizeof(CityCitizensMessage) == 0x44);

// Every unit of a type upgraded (0x00473380's, from the military
// advisor's upgrade of all, 0x0056aae0): the player and the unit type,
// whose handler (0x0056af00) upgrades each of the player's units of that
// type that can be.
struct UpgradeAllMessage {
	MessageHead head;           // 0x00
	int32_t player;                    // 0x30
	int32_t unit_type;                 // 0x34
	CIV3_FIELDS(head, player, unit_type)
	static constexpr MessageKind kind = MessageKind::upgrade_all;
};
static_assert(offsetof(UpgradeAllMessage, player) == 0x30);
static_assert(offsetof(UpgradeAllMessage, unit_type) == 0x34);
static_assert(sizeof(UpgradeAllMessage) == 0x38);

// A player's mobilization (mp_send_mobilization's, the main screen's
// cycle keys): the player and whether it mobilizes.
struct MobilizationMessage {
	MessageHead head;           // 0x00
	int32_t player;                    // 0x30
	int32_t mobilized;                 // 0x34
	CIV3_FIELDS(head, player, mobilized)
	static constexpr MessageKind kind = MessageKind::mobilization;
};
static_assert(offsetof(MobilizationMessage, player) == 0x30);
static_assert(offsetof(MobilizationMessage, mobilized) == 0x34);
static_assert(sizeof(MobilizationMessage) == 0x38);

// A unit left its group (mp_send_leave_group's, unit_move.cpp): its id
// and tile.
struct LeaveGroupMessage {
	MessageHead head;           // 0x00
	int32_t unit;                      // 0x30
	int32_t x;                         // 0x34
	int32_t y;                         // 0x38
	CIV3_FIELDS(head, unit, x, y)
	static constexpr MessageKind kind = MessageKind::leave_group;
};
static_assert(offsetof(LeaveGroupMessage, unit) == 0x30);
static_assert(offsetof(LeaveGroupMessage, x) == 0x34);
static_assert(offsetof(LeaveGroupMessage, y) == 0x38);
static_assert(sizeof(LeaveGroupMessage) == 0x3c);

// A city's governor (mp_send_governor's, governor.cpp): the city's id,
// the player, and the governor's settings, 14 dwords of the general ones
// and 30 of production's.
struct GovernorMessage {
	MessageHead head;           // 0x00
	int32_t city;                      // 0x30
	int32_t player;                    // 0x34
	int32_t general[14];               // 0x38
	int32_t production[30];            // 0x70
	CIV3_FIELDS(head, city, player, general, production)
	static constexpr MessageKind kind = MessageKind::governor;
};
static_assert(offsetof(GovernorMessage, city) == 0x30);
static_assert(offsetof(GovernorMessage, player) == 0x34);
static_assert(offsetof(GovernorMessage, general) == 0x38);
static_assert(offsetof(GovernorMessage, production) == 0x70);
static_assert(sizeof(GovernorMessage) == 0xe8);

// A count of a relation between two players (mp_send_relation's,
// diplomacy_deal.cpp and diplomacy_click.cpp): from, to, which count and
// its value.
struct RelationMessage {
	MessageHead head;           // 0x00
	int32_t from;                      // 0x30
	int32_t to;                        // 0x34
	int32_t which;                     // 0x38
	int32_t value;                     // 0x3c
	CIV3_FIELDS(head, from, to, which, value)
	static constexpr MessageKind kind = MessageKind::relation;
};
static_assert(offsetof(RelationMessage, from) == 0x30);
static_assert(offsetof(RelationMessage, to) == 0x34);
static_assert(offsetof(RelationMessage, which) == 0x38);
static_assert(offsetof(RelationMessage, value) == 0x3c);
static_assert(sizeof(RelationMessage) == 0x40);

// Every deal between two players ended (mp_send_end_deals's): the
// players.
struct EndDealsMessage {
	MessageHead head;           // 0x00
	int32_t player;                    // 0x30
	int32_t other;                     // 0x34
	CIV3_FIELDS(head, player, other)
	static constexpr MessageKind kind = MessageKind::end_deals;
};
static_assert(offsetof(EndDealsMessage, player) == 0x30);
static_assert(offsetof(EndDealsMessage, other) == 0x34);
static_assert(sizeof(EndDealsMessage) == 0x38);

// A declaration of war (mp_send_war's): the player that declares it and
// the one it is declared on.
struct WarMessage {
	MessageHead head;           // 0x00
	int32_t player;                    // 0x30
	int32_t other;                     // 0x34
	CIV3_FIELDS(head, player, other)
	static constexpr MessageKind kind = MessageKind::war;
};
static_assert(offsetof(WarMessage, player) == 0x30);
static_assert(offsetof(WarMessage, other) == 0x34);
static_assert(sizeof(WarMessage) == 0x38);

// A unit made by the debug mode's command (mp_send_create_unit, 0x00473ea0):
// where, and the main screen's debug_player, debug_type and
// debug_experience at the sender.
struct CreateUnitMessage {
	MessageHead head;           // 0x00
	int32_t x;                         // 0x30
	int32_t y;                         // 0x34
	int32_t player;                    // 0x38
	int32_t type;                      // 0x3c
	int32_t experience;                // 0x40
	CIV3_FIELDS(head, x, y, player, type, experience)
	static constexpr MessageKind kind = MessageKind::create_unit;
};
static_assert(sizeof(CreateUnitMessage) == 0x44);

// A unit's action shown to the others (mp_send_unit_action's,
// air_combat.cpp and unit_air.cpp, and mp_send_bombard's), which the
// handler queues with mp_queue_animation (0x0046f8b0's case, which
// reads the two flags' bytes alone, 0x0046ffb9 and 0x0046ffcc): the
// unit's id, a second dword, the other unit's id or -1, the kind of
// action, a flag, the tile, a second flag and the target's id or -1
// [guess: the dwords' meaning].
struct UnitActionMessage {
	MessageHead head;           // 0x00
	int32_t unit;                      // 0x30
	int32_t unknown_34;                // 0x34
	int32_t other;                     // 0x38
	int32_t action;                    // 0x3c
	uint8_t flag;                      // 0x40
	uint8_t pad0[3];                  // 0x41, unset
	int32_t x;                         // 0x44
	int32_t y;                         // 0x48
	uint8_t flag_b;                    // 0x4c
	uint8_t pad1[3];                  // 0x4d, unset
	int32_t target;                    // 0x50
	CIV3_FIELDS(head, unit, unknown_34, other, action, flag, x, y, flag_b, target)
	static constexpr MessageKind kind = MessageKind::unit_action;

	// (0x0047aa00, mp_make_unit_action)
	UnitActionMessage* make(int32_t unit, int32_t unknown_34, int32_t other, uint8_t flag, int32_t action, int32_t x, int32_t y, uint8_t flag_b, int32_t target);
};
static_assert(offsetof(UnitActionMessage, unit) == 0x30);
static_assert(offsetof(UnitActionMessage, unknown_34) == 0x34);
static_assert(offsetof(UnitActionMessage, other) == 0x38);
static_assert(offsetof(UnitActionMessage, action) == 0x3c);
static_assert(offsetof(UnitActionMessage, flag) == 0x40);
static_assert(offsetof(UnitActionMessage, x) == 0x44);
static_assert(offsetof(UnitActionMessage, y) == 0x48);
static_assert(offsetof(UnitActionMessage, flag_b) == 0x4c);
static_assert(offsetof(UnitActionMessage, target) == 0x50);
static_assert(sizeof(UnitActionMessage) == 0x54);

// A player whose turn the steps wait on (0x00474080's): the player, which its
// caller also looks the machine of up (mp_slot_of_player, 0x00467e3b), and
// which the handler makes the turn's player in a game of type 1 or marks done
// in one of type 0 (0x0046f8b0's case).
struct StepDelayMessage {
	MessageHead head;           // 0x00
	int32_t player;                    // 0x30
	CIV3_FIELDS(head, player)
	static constexpr MessageKind kind = MessageKind::step_delay;
};
static_assert(offsetof(StepDelayMessage, player) == 0x30);
static_assert(sizeof(StepDelayMessage) == 0x34);

// The units of a unit's tile fortified (mp_send_fortify_all's): the
// unit's id and tile.
struct FortifyAllMessage {
	MessageHead head;           // 0x00
	int32_t unit;                      // 0x30
	int32_t x;                         // 0x34
	int32_t y;                         // 0x38
	CIV3_FIELDS(head, unit, x, y)
	static constexpr MessageKind kind = MessageKind::fortify_all;
};
static_assert(offsetof(FortifyAllMessage, unit) == 0x30);
static_assert(offsetof(FortifyAllMessage, x) == 0x34);
static_assert(offsetof(FortifyAllMessage, y) == 0x38);
static_assert(sizeof(FortifyAllMessage) == 0x3c);

// The units of a unit's tile woken (mp_send_wake_all's): the unit's id
// and tile.
struct WakeAllMessage {
	MessageHead head;           // 0x00
	int32_t unit;                      // 0x30
	int32_t x;                         // 0x34
	int32_t y;                         // 0x38
	CIV3_FIELDS(head, unit, x, y)
	static constexpr MessageKind kind = MessageKind::wake_all;
};
static_assert(offsetof(WakeAllMessage, unit) == 0x30);
static_assert(offsetof(WakeAllMessage, x) == 0x34);
static_assert(offsetof(WakeAllMessage, y) == 0x38);
static_assert(sizeof(WakeAllMessage) == 0x3c);

// A city's rally point (mp_send_city_rally's): the city's id and the
// tile, -1 for none.
struct CityRallyMessage {
	MessageHead head;           // 0x00
	int32_t city;                      // 0x30
	int32_t x;                         // 0x34
	int32_t y;                         // 0x38
	CIV3_FIELDS(head, city, x, y)
	static constexpr MessageKind kind = MessageKind::city_rally;
};
static_assert(offsetof(CityRallyMessage, city) == 0x30);
static_assert(offsetof(CityRallyMessage, x) == 0x34);
static_assert(offsetof(CityRallyMessage, y) == 0x38);
static_assert(sizeof(CityRallyMessage) == 0x3c);

// A defensive bombard (mp_send_defensive_bombard's, fight.cpp): the
// bombarder's id and the attacker's.
struct DefensiveBombardMessage {
	MessageHead head;           // 0x00
	int32_t bombarder;                 // 0x30
	int32_t attacker;                  // 0x34
	CIV3_FIELDS(head, bombarder, attacker)
	static constexpr MessageKind kind = MessageKind::defensive_bombard;
};
static_assert(offsetof(DefensiveBombardMessage, bombarder) == 0x30);
static_assert(offsetof(DefensiveBombardMessage, attacker) == 0x34);
static_assert(sizeof(DefensiveBombardMessage) == 0x38);

// A nuclear attack (mp_send_nuke, 0x00474990): the unit, the tile, the unit
// that shot it down (-1 for none) and whether it did, and the victims'
// bytes that unit_nuke_blast takes, copied whole.
struct NukeMessage {
	MessageHead head;           // 0x00
	int32_t unit;                      // 0x30
	int32_t x;                         // 0x34
	int32_t y;                         // 0x38
	int32_t sdi;                       // 0x3c
	int32_t intercepted;               // 0x40
	uint8_t victims[0x20];             // 0x44
	CIV3_FIELDS(head, unit, x, y, sdi, intercepted, victims)
	static constexpr MessageKind kind = MessageKind::nuke;
};
static_assert(sizeof(NukeMessage) == 0x64);

// A cruise missile at a tile (mp_send_missile_tile's, unit_strikes.cpp):
// the unit's id and the tile.
struct MissileTileMessage {
	MessageHead head;           // 0x00
	int32_t unit;                      // 0x30
	int32_t x;                         // 0x34
	int32_t y;                         // 0x38
	CIV3_FIELDS(head, unit, x, y)
	static constexpr MessageKind kind = MessageKind::missile_tile;
};
static_assert(offsetof(MissileTileMessage, unit) == 0x30);
static_assert(offsetof(MissileTileMessage, x) == 0x34);
static_assert(offsetof(MissileTileMessage, y) == 0x38);
static_assert(sizeof(MissileTileMessage) == 0x3c);

// A cruise missile's bombard (mp_send_missile_bombard's,
// unit_strikes.cpp): the unit's id and the direction.
struct MissileBombardMessage {
	MessageHead head;           // 0x00
	int32_t unit;                      // 0x30
	int32_t direction;                 // 0x34
	CIV3_FIELDS(head, unit, direction)
	static constexpr MessageKind kind = MessageKind::missile_bombard;
};
static_assert(offsetof(MissileBombardMessage, unit) == 0x30);
static_assert(offsetof(MissileBombardMessage, direction) == 0x34);
static_assert(sizeof(MissileBombardMessage) == 0x38);

// An interception (mp_send_interception's, unit_air.cpp): the
// interceptor's id, the intercepted unit's and the tile.
struct InterceptionMessage {
	MessageHead head;           // 0x00
	int32_t interceptor;               // 0x30
	int32_t unit;                      // 0x34
	int32_t x;                         // 0x38
	int32_t y;                         // 0x3c
	CIV3_FIELDS(head, interceptor, unit, x, y)
	static constexpr MessageKind kind = MessageKind::interception;
};
static_assert(offsetof(InterceptionMessage, interceptor) == 0x30);
static_assert(offsetof(InterceptionMessage, unit) == 0x34);
static_assert(offsetof(InterceptionMessage, x) == 0x38);
static_assert(offsetof(InterceptionMessage, y) == 0x3c);
static_assert(sizeof(InterceptionMessage) == 0x40);

// An air unit's bombardment of a tile (mp_send_air_bombard, 0x00474d10): the
// unit, the tile and the direction that fighter_bombard_tile takes.
struct AirBombardMessage {
	MessageHead head;           // 0x00
	int32_t unit;                      // 0x30
	int32_t x;                         // 0x34
	int32_t y;                         // 0x38
	int32_t direction;                 // 0x3c
	CIV3_FIELDS(head, unit, x, y, direction)
	static constexpr MessageKind kind = MessageKind::air_bombard;
};
static_assert(sizeof(AirBombardMessage) == 0x40);

// The expression that a player chose on the diplomacy screen
// (mp_send_expression, 0x00474df0, from the screen's keys and its radio
// buttons, civ3/ui/diplomacy_window.cpp and diplomacy_click.cpp): the player,
// the other party and the expression, 0 to 2, which
// DiplomacyForm::set_expression shows.
struct ExpressionMessage {
	MessageHead head;           // 0x00
	int32_t player;                    // 0x30
	int32_t other;                     // 0x34
	int32_t expression;                // 0x38
	CIV3_FIELDS(head, player, other, expression)
	static constexpr MessageKind kind = MessageKind::expression;
};
static_assert(sizeof(ExpressionMessage) == 0x3c);

// A change to "Always Build Previously Built Unit" sent when preferences
// close (0x00588397). The player's city production reads the received flag
// at 0x00436fe0.
struct PreferencesMessage {
	MessageHead head;           // 0x00
	int32_t player;                    // 0x30
	uint8_t set;                       // 0x34
	uint8_t pad0[3];
	CIV3_FIELDS(head, player, set)
	static constexpr MessageKind kind = MessageKind::preferences;
};
static_assert(offsetof(PreferencesMessage, set) == 0x34);
static_assert(sizeof(PreferencesMessage) == 0x38);

// The units that a transport carries woken (mp_send_wake_transported,
// 0x00475180): the transport's id.
struct WakeTransportedMessage {
	MessageHead head;           // 0x00
	int32_t transport;                 // 0x30
	CIV3_FIELDS(head, transport)
	static constexpr MessageKind kind = MessageKind::wake_transported;
};
static_assert(sizeof(WakeTransportedMessage) == 0x34);

// A player's bulbs toward its research (mp_send_research, 0x00475390).
struct ResearchMessage {
	MessageHead head;           // 0x00
	int32_t player;                    // 0x30
	int32_t bulbs;                     // 0x34
	CIV3_FIELDS(head, player, bulbs)
	static constexpr MessageKind kind = MessageKind::research;
};
static_assert(sizeof(ResearchMessage) == 0x38);

// A player's elimination checked (0x00475590's): the player.
struct CheckEliminationMessage {
	MessageHead head;           // 0x00
	int32_t player;                    // 0x30
	CIV3_FIELDS(head, player)
	static constexpr MessageKind kind = MessageKind::check_elimination;
};
static_assert(offsetof(CheckEliminationMessage, player) == 0x30);
static_assert(sizeof(CheckEliminationMessage) == 0x34);

// Bits of a player's contact with another set or cleared (mp_send_diplomacy,
// 0x00475670).
struct DiplomacyMessage {
	MessageHead head;           // 0x00
	int32_t player;                    // 0x30
	int32_t other;                     // 0x34
	uint32_t bits;                     // 0x38, of Player::contact
	uint8_t clear;                     // 0x3c, clear them, or set them where 0
	uint8_t pad0[3];
	CIV3_FIELDS(head, player, other, bits, clear)
	static constexpr MessageKind kind = MessageKind::diplomacy;
};
static_assert(offsetof(DiplomacyMessage, clear) == 0x3c);
static_assert(sizeof(DiplomacyMessage) == 0x40);

// A tile's improvements destroyed (mp_send_pillage, 0x00475750): whether by
// a bombardment, the tile, the player that destroys them and the unit.
struct PillageMessage {
	MessageHead head;           // 0x00
	uint8_t bombard;                   // 0x30
	uint8_t pad0[3];
	int32_t x;                         // 0x34
	int32_t y;                         // 0x38
	int32_t player;                    // 0x3c
	int32_t unit;                      // 0x40
	CIV3_FIELDS(head, bombard, x, y, player, unit)
	static constexpr MessageKind kind = MessageKind::pillage;
};
static_assert(offsetof(PillageMessage, unit) == 0x40);
static_assert(sizeof(PillageMessage) == 0x44);

// A unit's experience (mp_send_unit_experience's, combat_credit.cpp):
// its id, the new level and its tile.
struct UnitExperienceMessage {
	MessageHead head;           // 0x00
	int32_t unit;                      // 0x30
	int32_t experience;                // 0x34
	int32_t x;                         // 0x38
	int32_t y;                         // 0x3c
	CIV3_FIELDS(head, unit, experience, x, y)
	static constexpr MessageKind kind = MessageKind::unit_experience;
};
static_assert(offsetof(UnitExperienceMessage, unit) == 0x30);
static_assert(offsetof(UnitExperienceMessage, experience) == 0x34);
static_assert(offsetof(UnitExperienceMessage, x) == 0x38);
static_assert(offsetof(UnitExperienceMessage, y) == 0x3c);
static_assert(sizeof(UnitExperienceMessage) == 0x40);

// Status bits of a unit set (mp_send_unit_status, 0x00475a60, the host's
// credit of a combat, civ3/game/combat_credit.cpp).
struct UnitStatusMessage {
	MessageHead head;           // 0x00
	int32_t unit;                      // 0x30, its id
	uint32_t bits;                     // 0x34, of Unit::status
	CIV3_FIELDS(head, unit, bits)
	static constexpr MessageKind kind = MessageKind::unit_status;
};
static_assert(sizeof(UnitStatusMessage) == 0x38);

// A unit's attack of a person's (mp_send_attack, 0x00475c20, from the move's
// attack, civ3/game/unit_move.cpp): the unit, its tile and the direction of its attack.
struct AttackMessage {
	MessageHead head;           // 0x00
	int32_t unit;                      // 0x30
	int32_t x;                         // 0x34
	int32_t y;                         // 0x38
	int32_t attack_direction;          // 0x3c
	CIV3_FIELDS(head, unit, x, y, attack_direction)
	static constexpr MessageKind kind = MessageKind::attack;
};
static_assert(sizeof(AttackMessage) == 0x40);

// A deal's item ended (mp_send_end_deal_item's, diplomacy_click.cpp):
// the player, the other, the item's kind, its id and its amount.
struct EndDealItemMessage {
	MessageHead head;           // 0x00
	int32_t player;                    // 0x30
	int32_t other;                     // 0x34
	int32_t item_kind;                 // 0x38
	int32_t id;                        // 0x3c
	int32_t amount;                    // 0x40
	CIV3_FIELDS(head, player, other, item_kind, id, amount)
	static constexpr MessageKind kind = MessageKind::end_deal_item;
};
static_assert(offsetof(EndDealItemMessage, player) == 0x30);
static_assert(offsetof(EndDealItemMessage, other) == 0x34);
static_assert(offsetof(EndDealItemMessage, item_kind) == 0x38);
static_assert(offsetof(EndDealItemMessage, id) == 0x3c);
static_assert(offsetof(EndDealItemMessage, amount) == 0x40);
static_assert(sizeof(EndDealItemMessage) == 0x44);

// The rally point of a city's landmass (mp_send_landmass_rally, 0x00475f70):
// the city's id and the tile, dwords as the sender writes them, whose low
// words the handler passes on (civ3/net/received_players.cpp).
struct LandmassRallyMessage {
	MessageHead head;           // 0x00
	int32_t city;                      // 0x30
	int32_t x;                         // 0x34
	int32_t y;                         // 0x38
	CIV3_FIELDS(head, city, x, y)
	static constexpr MessageKind kind = MessageKind::landmass_rally;
};
static_assert(offsetof(LandmassRallyMessage, y) == 0x38);
static_assert(sizeof(LandmassRallyMessage) == 0x3c);

// A unit loaded into a carrier (mp_send_rebase, 0x00476110): their ids.
struct RebaseMessage {
	MessageHead head;           // 0x00
	int32_t unit;                      // 0x30
	int32_t carrier;                   // 0x34
	CIV3_FIELDS(head, unit, carrier)
	static constexpr MessageKind kind = MessageKind::rebase;
};
static_assert(sizeof(RebaseMessage) == 0x38);

// A unit teleported (mp_send_teleport's, the main screen's): the player
// (the screen player), the unit's id, the tile, and the id of the unit it
// goes by or -1; the handler does nothing with it (0x0046f8b0's case,
// engine_noop_argument).
struct TeleportMessage {
	MessageHead head;           // 0x00
	int32_t player;                    // 0x30
	int32_t unit;                      // 0x34
	int32_t x;                         // 0x38
	int32_t y;                         // 0x3c
	int32_t by;                        // 0x40
	CIV3_FIELDS(head, player, unit, x, y, by)
	static constexpr MessageKind kind = MessageKind::teleport;
};
static_assert(offsetof(TeleportMessage, player) == 0x30);
static_assert(offsetof(TeleportMessage, unit) == 0x34);
static_assert(offsetof(TeleportMessage, x) == 0x38);
static_assert(offsetof(TeleportMessage, y) == 0x3c);
static_assert(offsetof(TeleportMessage, by) == 0x40);
static_assert(sizeof(TeleportMessage) == 0x44);

// A unit's bombardment of a tile, as an order or as the main screen's
// command (0x0047a990's, for the network's queue of animations, 0x0046bf10): the unit, the tile, whether by the main screen's
// command (MainScreen::unit_action's mode 0x1f), and where the unit was.
struct BombardTileMessage {
	MessageHead head;           // 0x00
	int32_t unit;                      // 0x30
	int32_t target_x;                  // 0x34
	int32_t target_y;                  // 0x38
	uint8_t by_command;                // 0x3c
	uint8_t pad0[3];
	int32_t x;                         // 0x40
	int32_t y;                         // 0x44
	CIV3_FIELDS(head, unit, target_x, target_y, by_command, x, y)
	static constexpr MessageKind kind = MessageKind::unit_order;

	// (0x0047a990, mp_make_bombard_tile)
	BombardTileMessage* make(int32_t unit, int32_t x, int32_t y, uint8_t shown, int32_t from_x, int32_t from_y);
};
static_assert(sizeof(BombardTileMessage) == 0x48);

// A player's government set (0x0047a9d0 fills it for 0x0046cf40): the
// player and the government.
struct GovernmentMessage {
	MessageHead head;           // 0x00
	int32_t player;                    // 0x30
	int32_t government;                // 0x34
	CIV3_FIELDS(head, player, government)
	static constexpr MessageKind kind = MessageKind::government;

	// (0x0047a9d0, mp_make_government)
	GovernmentMessage* make(int32_t player, int32_t government);
};
static_assert(offsetof(GovernmentMessage, player) == 0x30);
static_assert(offsetof(GovernmentMessage, government) == 0x34);
static_assert(sizeof(GovernmentMessage) == 0x38);

// A unit's attack (mp_send_battle's): the player (the screen player), the
// unit's id, the direction it attacks in and its tile.
struct BattleMessage {
	MessageHead head;           // 0x00
	int32_t player;                    // 0x30
	int32_t unit;                      // 0x34
	int32_t direction;                 // 0x38
	int32_t x;                         // 0x3c
	int32_t y;                         // 0x40
	CIV3_FIELDS(head, player, unit, direction, x, y)
	static constexpr MessageKind kind = MessageKind::battle;
};
static_assert(offsetof(BattleMessage, player) == 0x30);
static_assert(offsetof(BattleMessage, unit) == 0x34);
static_assert(offsetof(BattleMessage, direction) == 0x38);
static_assert(offsetof(BattleMessage, x) == 0x3c);
static_assert(offsetof(BattleMessage, y) == 0x40);
static_assert(sizeof(BattleMessage) == 0x44);

// A tech unlocked (mp_unlock_technology's): the player, the tech and
// player_unlock_technology's three flags, bytes, which the handler passes
// on (0x00479c8e to 0x00479c95).
struct UnlockTechnologyMessage {
	MessageHead head;           // 0x00
	int32_t player;                    // 0x30
	int32_t tech;                      // 0x34
	uint8_t flags[3];                  // 0x38
	uint8_t pad0[1];                   // 0x3b, unset
	CIV3_FIELDS(head, player, tech, flags)
	static constexpr MessageKind kind = MessageKind::unlock_technology;
};
static_assert(offsetof(UnlockTechnologyMessage, player) == 0x30);
static_assert(offsetof(UnlockTechnologyMessage, tech) == 0x34);
static_assert(offsetof(UnlockTechnologyMessage, flags) == 0x38);
static_assert(sizeof(UnlockTechnologyMessage) == 0x3c);

// A city to be abandoned by its owner (mp_send_abandon_city, 0x004742b0):
// the city's id and the player, which the handler queues (MpAbandons).
struct AbandonCityMessage {
	MessageHead head;           // 0x00
	int32_t city;                      // 0x30
	int32_t player;                    // 0x34
	CIV3_FIELDS(head, city, player)
	static constexpr MessageKind kind = MessageKind::abandon_city;
};
static_assert(sizeof(AbandonCityMessage) == 0x38);

// The United Nations' election called (mp_un_election's): a byte per
// player, whether it is a candidate, which the handler (0x00478fe0) runs
// the vote with.
struct UnElectionMessage {
	MessageHead head;           // 0x00
	uint8_t candidates[32];            // 0x30
	CIV3_FIELDS(head, candidates)
	static constexpr MessageKind kind = MessageKind::un_election;
};
static_assert(offsetof(UnElectionMessage, candidates) == 0x30);
static_assert(sizeof(UnElectionMessage) == 0x50);

// The host's order to save the game now (mp_save_game's), with no file: the
// save's file name as the folder's search gives it and the GUID made for it,
// under which each machine that handles it saves its own game (0x0046f8b0's
// case).
struct SaveGameMessage {
	MessageHead head;           // 0x000
	FixedString<0x100> name;           // 0x030
	uint8_t guid[0x10];                // 0x130
	CIV3_FIELDS(head, name, guid)
	static constexpr MessageKind kind = MessageKind::save_game;
};
static_assert(offsetof(SaveGameMessage, name) == 0x30);
static_assert(offsetof(SaveGameMessage, guid) == 0x130);
static_assert(sizeof(SaveGameMessage) == 0x140);

// A city founded (mp_send_build_city's): the screen player, the unit's
// id and place, the name asked and the governor's settings the city
// starts with, the capital's or the setup's, which the handler gives the
// city that unit_found_city makes (0x004761e0).
struct BuildCityMessage {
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
static_assert(offsetof(BuildCityMessage, player) == 0x30);
static_assert(offsetof(BuildCityMessage, unit) == 0x34);
static_assert(offsetof(BuildCityMessage, x) == 0x38);
static_assert(offsetof(BuildCityMessage, y) == 0x3c);
static_assert(offsetof(BuildCityMessage, name) == 0x40);
static_assert(offsetof(BuildCityMessage, governor) == 0x140);
static_assert(offsetof(BuildCityMessage, build_never) == 0x144);
static_assert(offsetof(BuildCityMessage, build_often) == 0x148);
static_assert(sizeof(BuildCityMessage) == 0x14c);

// A city's governor's settings (mp_send_city_owner, 0x00475240): the city,
// the owner that set them, and City::governor, build_never and build_often.
struct CityOwnerMessage {
	MessageHead head;           // 0x00
	int32_t city;                      // 0x30
	uint32_t owner;                    // 0x34
	uint32_t governor;                 // 0x38
	uint32_t build_never;              // 0x3c
	uint32_t build_often;              // 0x40
	CIV3_FIELDS(head, city, owner, governor, build_never, build_often)
	static constexpr MessageKind kind = MessageKind::city_owner;
};
static_assert(sizeof(CityOwnerMessage) == 0x44);

// A city's production switched (mp_send_production's): the city's owner,
// the order's record, the city's id and the order's type.
struct ProductionMessage {
	MessageHead head;           // 0x00
	int32_t owner;                     // 0x30, the city's owner byte
	int32_t id;                        // 0x34
	int32_t city;                      // 0x38
	int32_t type;                      // 0x3c
	CIV3_FIELDS(head, owner, id, city, type)
	static constexpr MessageKind kind = MessageKind::production;
};
static_assert(offsetof(ProductionMessage, owner) == 0x30);
static_assert(offsetof(ProductionMessage, id) == 0x34);
static_assert(offsetof(ProductionMessage, city) == 0x38);
static_assert(offsetof(ProductionMessage, type) == 0x3c);
static_assert(sizeof(ProductionMessage) == 0x40);

// A unit's move (mp_send_unit_moved's, a block of the heap): the player
// (the screen player), the unit's id and its tile.
struct UnitMovedMessage {
	MessageHead head;           // 0x00
	int32_t player;                    // 0x30
	int32_t unit;                      // 0x34
	int32_t x;                         // 0x38
	int32_t y;                         // 0x3c
	CIV3_FIELDS(head, player, unit, x, y)
	static constexpr MessageKind kind = MessageKind::unit_moved;
};
static_assert(offsetof(UnitMovedMessage, player) == 0x30);
static_assert(offsetof(UnitMovedMessage, unit) == 0x34);
static_assert(offsetof(UnitMovedMessage, x) == 0x38);
static_assert(offsetof(UnitMovedMessage, y) == 0x3c);
static_assert(sizeof(UnitMovedMessage) == 0x40);

// A unit's state as its owner's machine has it (mp_send_unit, 0x004708b0):
// the sender's screen player, the unit's id and its tile, of which the
// handler reads the id alone.
struct UnitMessage {
	MessageHead head;           // 0x00
	int32_t player;                    // 0x30
	int32_t unit;                      // 0x34
	int32_t x;                         // 0x38
	int32_t y;                         // 0x3c
	CIV3_FIELDS(head, player, unit, x, y)
	static constexpr MessageKind kind = MessageKind::unit;
};
static_assert(sizeof(UnitMessage) == 0x40);

// A city's state (mp_send_city's, a block of the heap): the city's id,
// which mp_forget_city looks for among the held messages.
struct CityMessage {
	MessageHead head;           // 0x00
	int32_t city;                      // 0x30
	CIV3_FIELDS(head, city)
	static constexpr MessageKind kind = MessageKind::city;
};
static_assert(offsetof(CityMessage, city) == 0x30);
static_assert(sizeof(CityMessage) == 0x34);

// The host's step (mp_send_step's, a block of the heap): a head alone, whose
// time names the step [guess].
struct StepMessage {
	MessageHead head;           // 0x00
	CIV3_FIELDS(head)
	static constexpr MessageKind kind = MessageKind::step;
};
static_assert(sizeof(StepMessage) == 0x30);

// A command of a unit's (mp_send_unit_command, 0x004714c0, and 0x0046bf10):
// the unit, the command (MainScreen::issue_command's) and where the unit
// was.
struct UnitCommandMessage {
	MessageHead head;           // 0x00
	int32_t player;                    // 0x30, the screen player, which the sender writes and its handler does not read
	int32_t unit;                      // 0x34
	uint32_t command;                  // 0x38
	int32_t x;                         // 0x3c
	int32_t y;                         // 0x40
	CIV3_FIELDS(head, player, unit, command, x, y)
	static constexpr MessageKind kind = MessageKind::unit_command;
};
static_assert(sizeof(UnitCommandMessage) == 0x44);

// A unit's joining of the units at a tile, an army's or a carrier's
// (mp_send_join, 0x00473520): the unit, the tile, MainScreen::join's flag,
// whether by air (MainScreen::join_air), and where the unit was.
struct JoinMessage {
	MessageHead head;           // 0x00
	int32_t unit;                      // 0x30
	int32_t target_x;                  // 0x34
	int32_t target_y;                  // 0x38
	uint8_t like;                      // 0x3c
	uint8_t air;                       // 0x3d
	uint8_t pad0[2];
	int32_t x;                         // 0x40
	int32_t y;                         // 0x44
	CIV3_FIELDS(head, unit, target_x, target_y, like, air, x, y)
	static constexpr MessageKind kind = MessageKind::join;
};
static_assert(offsetof(JoinMessage, air) == 0x3d);
static_assert(sizeof(JoinMessage) == 0x48);

// An air unit's action (mp_send_air_action's, the main screen's): the
// unit's id, the tile, the action (1 to 7, the main screen's modes'), and
// the unit's own tile.
struct AirActionMessage {
	MessageHead head;           // 0x00
	int32_t unit;                      // 0x30
	int32_t x;                         // 0x34
	int32_t y;                         // 0x38
	int32_t action;                    // 0x3c
	int32_t from_x;                    // 0x40
	int32_t from_y;                    // 0x44
	CIV3_FIELDS(head, unit, x, y, action, from_x, from_y)
	static constexpr MessageKind kind = MessageKind::air_action;
};
static_assert(offsetof(AirActionMessage, unit) == 0x30);
static_assert(offsetof(AirActionMessage, x) == 0x34);
static_assert(offsetof(AirActionMessage, y) == 0x38);
static_assert(offsetof(AirActionMessage, action) == 0x3c);
static_assert(offsetof(AirActionMessage, from_x) == 0x40);
static_assert(offsetof(AirActionMessage, from_y) == 0x44);
static_assert(sizeof(AirActionMessage) == 0x48);

// The run of a player's unit orders asked of the others (mp_run_game's):
// the player (the screen player), whose head's time is the player's mark
// ((player * 5 + 0x20d) * 2) rather than the step's.
struct RunGameMessage {
	MessageHead head;           // 0x00
	int32_t player;                    // 0x30
	CIV3_FIELDS(head, player)
	static constexpr MessageKind kind = MessageKind::run_game;
};
static_assert(offsetof(RunGameMessage, player) == 0x30);
static_assert(sizeof(RunGameMessage) == 0x34);

// A trade agreed (mp_send_deal's, diplomacy_deal.cpp): the player, the
// other and the two sides' items, 0x264 of three dwords each, the
// player's own (`ours`) first, then the other's, which the handler
// applies (0x00477e90, player_apply_trade).
struct DealMessage {
	MessageHead head;           // 0x00
	int32_t player;                    // 0x30
	int32_t other;                     // 0x34
	int32_t ours[1836];                // 0x38
	int32_t theirs[1836];              // 0x1ce8
	CIV3_FIELDS(head, player, other, ours, theirs)
	static constexpr MessageKind kind = MessageKind::deal;
};
static_assert(offsetof(DealMessage, player) == 0x30);
static_assert(offsetof(DealMessage, other) == 0x34);
static_assert(offsetof(DealMessage, ours) == 0x38);
static_assert(offsetof(DealMessage, theirs) == 0x1ce8);
static_assert(sizeof(DealMessage) == 0x3998);

} // namespace civ3::net
