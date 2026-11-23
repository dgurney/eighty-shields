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
struct HurryMessageLayout {
	embed<MessageHead> head;           // 0x00
	int32_t city;                      // 0x30, its id
	int32_t player;                    // 0x34
	int32_t reason;                    // 0x38
};
static_assert(offsetof(HurryMessageLayout, city) == 0x30);
static_assert(offsetof(HurryMessageLayout, reason) == 0x38);
static_assert(sizeof(HurryMessageLayout) == 0x3c);

struct HurryMessage : View<HurryMessage, HurryMessageLayout> {
	using View::View;
	CIV3_FIELDS(head, city, player, reason)
	static constexpr MessageKind kind = MessageKind::hurry;
};

// A unit's new name (mp_send_unit_name's): the unit's id and the name, a C
// string that the sender copies up to its NUL and the receiver
// (0x0046f8b0's case, 0x004701a8) copies so into the unit's.
struct UnitNameMessageLayout {
	embed<MessageHead> head;           // 0x00
	int32_t unit;                      // 0x30
	char name[0x3c];                   // 0x34
};
static_assert(offsetof(UnitNameMessageLayout, name) == 0x34);
static_assert(sizeof(UnitNameMessageLayout) == 0x70);

struct UnitNameMessage : View<UnitNameMessage, UnitNameMessageLayout> {
	using View::View;
	CIV3_FIELDS(head, unit, name)
	static constexpr MessageKind kind = MessageKind::unit_name;
};

// A unit woken (mp_unit_wake, 0x00471a20): the unit and where it was.
struct UnitWakeMessageLayout {
	embed<MessageHead> head;           // 0x00
	int32_t owner;                     // 0x30, the unit's owner, which the sender writes and its handler does not read
	int32_t unit;                      // 0x34
	int32_t x;                         // 0x38
	int32_t y;                         // 0x3c
};
static_assert(sizeof(UnitWakeMessageLayout) == 0x40);

struct UnitWakeMessage : View<UnitWakeMessage, UnitWakeMessageLayout> {
	using View::View;
	CIV3_FIELDS(head, owner, unit, x, y)
	static constexpr MessageKind kind = MessageKind::unit_wake;
};

// A unit's go-to (mp_send_goto, 0x00471b10): the unit's id, its destination
// and where it was as the sender ordered it.
struct GoToMessageLayout {
	embed<MessageHead> head;           // 0x00
	int32_t player;                    // 0x30, the screen player, which the sender writes and its handler does not read
	int32_t unit;                      // 0x34
	int32_t goto_x;                    // 0x38
	int32_t goto_y;                    // 0x3c
	int32_t x;                         // 0x40
	int32_t y;                         // 0x44
};
static_assert(sizeof(GoToMessageLayout) == 0x48);

struct GoToMessage : View<GoToMessage, GoToMessageLayout> {
	using View::View;
	CIV3_FIELDS(head, player, unit, goto_x, goto_y, x, y)
	static constexpr MessageKind kind = MessageKind::go_to;
};

// A player's rate moved by the slider (mp_send_rate_change, 0x00471de0): the
// player, the change in tenths and which rate, science's where set, else
// luxury's; tax takes up or gives what the others leave of the ten.
struct RateChangeMessageLayout {
	embed<MessageHead> head;           // 0x00
	int32_t player;                    // 0x30
	int32_t change;                    // 0x34
	uint8_t science;                   // 0x38
	uint8_t pad0[3];
};
static_assert(offsetof(RateChangeMessageLayout, science) == 0x38);
static_assert(sizeof(RateChangeMessageLayout) == 0x3c);

struct RateChangeMessage : View<RateChangeMessage, RateChangeMessageLayout> {
	using View::View;
	CIV3_FIELDS(head, player, change, science)
	static constexpr MessageKind kind = MessageKind::rate_change;
};

// A city's build queue changed (mp_send_queue_set's, from the city
// screen, city_form_methods.cpp): the city's owner and id, and the
// item's type, its record, its row in the queue, whether it is added and
// the selected row.
struct QueueSetMessageLayout {
	embed<MessageHead> head;           // 0x00
	int32_t owner;                     // 0x30, the city's owner byte
	int32_t city;                      // 0x34, its id
	int32_t type;                      // 0x38
	int32_t id;                        // 0x3c
	int32_t row;                       // 0x40
	int32_t add;                       // 0x44
	int32_t selected;                  // 0x48
};
static_assert(offsetof(QueueSetMessageLayout, owner) == 0x30);
static_assert(offsetof(QueueSetMessageLayout, city) == 0x34);
static_assert(offsetof(QueueSetMessageLayout, type) == 0x38);
static_assert(offsetof(QueueSetMessageLayout, id) == 0x3c);
static_assert(offsetof(QueueSetMessageLayout, row) == 0x40);
static_assert(offsetof(QueueSetMessageLayout, add) == 0x44);
static_assert(offsetof(QueueSetMessageLayout, selected) == 0x48);
static_assert(sizeof(QueueSetMessageLayout) == 0x4c);

struct QueueSetMessage : View<QueueSetMessage, QueueSetMessageLayout> {
	using View::View;
	CIV3_FIELDS(head, owner, city, type, id, row, add, selected)
	static constexpr MessageKind kind = MessageKind::queue_set;
};

// A city's new name (mp_send_city_name's): the city's id and the name, a
// C string that the sender copies up to its NUL and the receiver
// (0x0046f8b0's case, 0x0046faa7) copies with strncpy into the city's.
struct CityNameMessageLayout {
	embed<MessageHead> head;           // 0x00
	int32_t city;                      // 0x30
	char name[0x100];                  // 0x34
};
static_assert(offsetof(CityNameMessageLayout, city) == 0x30);
static_assert(offsetof(CityNameMessageLayout, name) == 0x34);
static_assert(sizeof(CityNameMessageLayout) == 0x134);

struct CityNameMessage : View<CityNameMessage, CityNameMessageLayout> {
	using View::View;
	CIV3_FIELDS(head, city, name)
	static constexpr MessageKind kind = MessageKind::city_name;
};

// A unit's orders set (mp_unit_set_state, 0x00472190): the unit's id, the
// state, and the sender's screen player, which the handler leaves.
struct UnitSetStateMessageLayout {
	embed<MessageHead> head;           // 0x00
	int32_t unit;                      // 0x30
	int32_t state;                     // 0x34, Unit::State
	int32_t player;                    // 0x38
};
static_assert(sizeof(UnitSetStateMessageLayout) == 0x3c);

struct UnitSetStateMessage : View<UnitSetStateMessage, UnitSetStateMessageLayout> {
	using View::View;
	CIV3_FIELDS(head, unit, state, player)
	static constexpr MessageKind kind = MessageKind::unit_set_state;
};

// A citizen's worker type changed (mp_send_specialist_type, 0x00472340): the
// citizen's index in its city's citizens, the city and the CTZN record.
struct SpecialistTypeMessageLayout {
	embed<MessageHead> head;           // 0x00
	int32_t citizen;                   // 0x30
	int32_t city;                      // 0x34
	int32_t worker_type;               // 0x38
};
static_assert(sizeof(SpecialistTypeMessageLayout) == 0x3c);

struct SpecialistTypeMessage : View<SpecialistTypeMessage, SpecialistTypeMessageLayout> {
	using View::View;
	CIV3_FIELDS(head, citizen, city, worker_type)
	static constexpr MessageKind kind = MessageKind::specialist_type;
};

// A spy's mission (mp_send_espionage's, espionage_missions.cpp): the
// player (the screen player), the mission's chance, the city's id, a
// dword that the missions pass as -1, the cost, the mission and the
// spy's kind.
struct EspionageMessageLayout {
	embed<MessageHead> head;           // 0x00
	int32_t player;                    // 0x30
	int32_t chance;                    // 0x34
	int32_t city;                      // 0x38
	int32_t unknown_3c;                // 0x3c
	int32_t cost;                      // 0x40
	int32_t mission;                   // 0x44
	int32_t spy_kind;                  // 0x48
};
static_assert(offsetof(EspionageMessageLayout, player) == 0x30);
static_assert(offsetof(EspionageMessageLayout, chance) == 0x34);
static_assert(offsetof(EspionageMessageLayout, city) == 0x38);
static_assert(offsetof(EspionageMessageLayout, unknown_3c) == 0x3c);
static_assert(offsetof(EspionageMessageLayout, cost) == 0x40);
static_assert(offsetof(EspionageMessageLayout, mission) == 0x44);
static_assert(offsetof(EspionageMessageLayout, spy_kind) == 0x48);
static_assert(sizeof(EspionageMessageLayout) == 0x4c);

struct EspionageMessage : View<EspionageMessage, EspionageMessageLayout> {
	using View::View;
	CIV3_FIELDS(head, player, chance, city, unknown_3c, cost, mission, spy_kind)
	static constexpr MessageKind kind = MessageKind::espionage;
};

// A unit's command at a tile (mp_send_unit_target, 0x00472d80): the unit, the
// tile and the main screen's mode of the command (main_screen_unit_target),
// and where the unit was.
struct UnitTargetMessageLayout {
	embed<MessageHead> head;           // 0x00
	int32_t unit;                      // 0x30
	int32_t target_x;                  // 0x34
	int32_t target_y;                  // 0x38
	int32_t mode;                      // 0x3c
	int32_t x;                         // 0x40
	int32_t y;                         // 0x44
};
static_assert(sizeof(UnitTargetMessageLayout) == 0x48);

struct UnitTargetMessage : View<UnitTargetMessage, UnitTargetMessageLayout> {
	using View::View;
	CIV3_FIELDS(head, unit, target_x, target_y, mode, x, y)
	static constexpr MessageKind kind = MessageKind::unit_target;
};

// A player's revolution (mp_start_revolution's): the player.
struct StartRevolutionMessageLayout {
	embed<MessageHead> head;           // 0x00
	int32_t player;                    // 0x30
};
static_assert(offsetof(StartRevolutionMessageLayout, player) == 0x30);
static_assert(sizeof(StartRevolutionMessageLayout) == 0x34);

struct StartRevolutionMessage : View<StartRevolutionMessage, StartRevolutionMessageLayout> {
	using View::View;
	CIV3_FIELDS(head, player)
	static constexpr MessageKind kind = MessageKind::start_revolution;
};

// A city's citizens changed (mp_send_city_citizens's, city_citizens.cpp
// and the city screen's draft): the city's id, the specialist kind, the
// citizen's index and the worker's (each -1 for none) and a flag, a byte
// that the handler (0x00478350) never reads.
struct CityCitizensMessageLayout {
	embed<MessageHead> head;           // 0x00
	int32_t city;                      // 0x30
	int32_t specialist;                // 0x34
	int32_t citizen;                   // 0x38
	int32_t worker;                    // 0x3c
	uint8_t flag;                      // 0x40
	uint8_t pad0[3];                  // 0x41, unset
};
static_assert(offsetof(CityCitizensMessageLayout, city) == 0x30);
static_assert(offsetof(CityCitizensMessageLayout, specialist) == 0x34);
static_assert(offsetof(CityCitizensMessageLayout, citizen) == 0x38);
static_assert(offsetof(CityCitizensMessageLayout, worker) == 0x3c);
static_assert(offsetof(CityCitizensMessageLayout, flag) == 0x40);
static_assert(sizeof(CityCitizensMessageLayout) == 0x44);

struct CityCitizensMessage : View<CityCitizensMessage, CityCitizensMessageLayout> {
	using View::View;
	CIV3_FIELDS(head, city, specialist, citizen, worker, flag)
	static constexpr MessageKind kind = MessageKind::city_citizens;
};

// Every unit of a type upgraded (0x00473380's, from the military
// advisor's upgrade of all, 0x0056aae0): the player and the unit type,
// whose handler (0x0056af00) upgrades each of the player's units of that
// type that can be.
struct UpgradeAllMessageLayout {
	embed<MessageHead> head;           // 0x00
	int32_t player;                    // 0x30
	int32_t unit_type;                 // 0x34
};
static_assert(offsetof(UpgradeAllMessageLayout, player) == 0x30);
static_assert(offsetof(UpgradeAllMessageLayout, unit_type) == 0x34);
static_assert(sizeof(UpgradeAllMessageLayout) == 0x38);

struct UpgradeAllMessage : View<UpgradeAllMessage, UpgradeAllMessageLayout> {
	using View::View;
	CIV3_FIELDS(head, player, unit_type)
	static constexpr MessageKind kind = MessageKind::upgrade_all;
};

// A player's mobilization (mp_send_mobilization's, the main screen's
// cycle keys): the player and whether it mobilizes.
struct MobilizationMessageLayout {
	embed<MessageHead> head;           // 0x00
	int32_t player;                    // 0x30
	int32_t mobilized;                 // 0x34
};
static_assert(offsetof(MobilizationMessageLayout, player) == 0x30);
static_assert(offsetof(MobilizationMessageLayout, mobilized) == 0x34);
static_assert(sizeof(MobilizationMessageLayout) == 0x38);

struct MobilizationMessage : View<MobilizationMessage, MobilizationMessageLayout> {
	using View::View;
	CIV3_FIELDS(head, player, mobilized)
	static constexpr MessageKind kind = MessageKind::mobilization;
};

// A unit left its group (mp_send_leave_group's, unit_move.cpp): its id
// and tile.
struct LeaveGroupMessageLayout {
	embed<MessageHead> head;           // 0x00
	int32_t unit;                      // 0x30
	int32_t x;                         // 0x34
	int32_t y;                         // 0x38
};
static_assert(offsetof(LeaveGroupMessageLayout, unit) == 0x30);
static_assert(offsetof(LeaveGroupMessageLayout, x) == 0x34);
static_assert(offsetof(LeaveGroupMessageLayout, y) == 0x38);
static_assert(sizeof(LeaveGroupMessageLayout) == 0x3c);

struct LeaveGroupMessage : View<LeaveGroupMessage, LeaveGroupMessageLayout> {
	using View::View;
	CIV3_FIELDS(head, unit, x, y)
	static constexpr MessageKind kind = MessageKind::leave_group;
};

// A city's governor (mp_send_governor's, governor.cpp): the city's id,
// the player, and the governor's settings, 14 dwords of the general ones
// and 30 of production's.
struct GovernorMessageLayout {
	embed<MessageHead> head;           // 0x00
	int32_t city;                      // 0x30
	int32_t player;                    // 0x34
	int32_t general[14];               // 0x38
	int32_t production[30];            // 0x70
};
static_assert(offsetof(GovernorMessageLayout, city) == 0x30);
static_assert(offsetof(GovernorMessageLayout, player) == 0x34);
static_assert(offsetof(GovernorMessageLayout, general) == 0x38);
static_assert(offsetof(GovernorMessageLayout, production) == 0x70);
static_assert(sizeof(GovernorMessageLayout) == 0xe8);

struct GovernorMessage : View<GovernorMessage, GovernorMessageLayout> {
	using View::View;
	CIV3_FIELDS(head, city, player, general, production)
	static constexpr MessageKind kind = MessageKind::governor;
};

// A count of a relation between two players (mp_send_relation's,
// diplomacy_deal.cpp and diplomacy_click.cpp): from, to, which count and
// its value.
struct RelationMessageLayout {
	embed<MessageHead> head;           // 0x00
	int32_t from;                      // 0x30
	int32_t to;                        // 0x34
	int32_t which;                     // 0x38
	int32_t value;                     // 0x3c
};
static_assert(offsetof(RelationMessageLayout, from) == 0x30);
static_assert(offsetof(RelationMessageLayout, to) == 0x34);
static_assert(offsetof(RelationMessageLayout, which) == 0x38);
static_assert(offsetof(RelationMessageLayout, value) == 0x3c);
static_assert(sizeof(RelationMessageLayout) == 0x40);

struct RelationMessage : View<RelationMessage, RelationMessageLayout> {
	using View::View;
	CIV3_FIELDS(head, from, to, which, value)
	static constexpr MessageKind kind = MessageKind::relation;
};

// Every deal between two players ended (mp_send_end_deals's): the
// players.
struct EndDealsMessageLayout {
	embed<MessageHead> head;           // 0x00
	int32_t player;                    // 0x30
	int32_t other;                     // 0x34
};
static_assert(offsetof(EndDealsMessageLayout, player) == 0x30);
static_assert(offsetof(EndDealsMessageLayout, other) == 0x34);
static_assert(sizeof(EndDealsMessageLayout) == 0x38);

struct EndDealsMessage : View<EndDealsMessage, EndDealsMessageLayout> {
	using View::View;
	CIV3_FIELDS(head, player, other)
	static constexpr MessageKind kind = MessageKind::end_deals;
};

// A declaration of war (mp_send_war's): the player that declares it and
// the one it is declared on.
struct WarMessageLayout {
	embed<MessageHead> head;           // 0x00
	int32_t player;                    // 0x30
	int32_t other;                     // 0x34
};
static_assert(offsetof(WarMessageLayout, player) == 0x30);
static_assert(offsetof(WarMessageLayout, other) == 0x34);
static_assert(sizeof(WarMessageLayout) == 0x38);

struct WarMessage : View<WarMessage, WarMessageLayout> {
	using View::View;
	CIV3_FIELDS(head, player, other)
	static constexpr MessageKind kind = MessageKind::war;
};

// A unit made by the debug mode's command (mp_send_create_unit, 0x00473ea0):
// where, and the main screen's debug_player, debug_type and
// debug_experience at the sender.
struct CreateUnitMessageLayout {
	embed<MessageHead> head;           // 0x00
	int32_t x;                         // 0x30
	int32_t y;                         // 0x34
	int32_t player;                    // 0x38
	int32_t type;                      // 0x3c
	int32_t experience;                // 0x40
};
static_assert(sizeof(CreateUnitMessageLayout) == 0x44);

struct CreateUnitMessage : View<CreateUnitMessage, CreateUnitMessageLayout> {
	using View::View;
	CIV3_FIELDS(head, x, y, player, type, experience)
	static constexpr MessageKind kind = MessageKind::create_unit;
};

// A unit's action shown to the others (mp_send_unit_action's,
// air_combat.cpp and unit_air.cpp, and mp_send_bombard's), which the
// handler queues with mp_queue_animation (0x0046f8b0's case, which
// reads the two flags' bytes alone, 0x0046ffb9 and 0x0046ffcc): the
// unit's id, a second dword, the other unit's id or -1, the kind of
// action, a flag, the tile, a second flag and the target's id or -1
// [guess: the dwords' meaning].
struct UnitActionMessageLayout {
	embed<MessageHead> head;           // 0x00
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
};
static_assert(offsetof(UnitActionMessageLayout, unit) == 0x30);
static_assert(offsetof(UnitActionMessageLayout, unknown_34) == 0x34);
static_assert(offsetof(UnitActionMessageLayout, other) == 0x38);
static_assert(offsetof(UnitActionMessageLayout, action) == 0x3c);
static_assert(offsetof(UnitActionMessageLayout, flag) == 0x40);
static_assert(offsetof(UnitActionMessageLayout, x) == 0x44);
static_assert(offsetof(UnitActionMessageLayout, y) == 0x48);
static_assert(offsetof(UnitActionMessageLayout, flag_b) == 0x4c);
static_assert(offsetof(UnitActionMessageLayout, target) == 0x50);
static_assert(sizeof(UnitActionMessageLayout) == 0x54);

struct UnitActionMessage : View<UnitActionMessage, UnitActionMessageLayout> {
	using View::View;
	CIV3_FIELDS(head, unit, unknown_34, other, action, flag, x, y, flag_b, target)
	static constexpr MessageKind kind = MessageKind::unit_action;
};

// A player whose turn the steps wait on (0x00474080's): the player, which its
// caller also looks the machine of up (mp_slot_of_player, 0x00467e3b), and
// which the handler makes the turn's player in a game of type 1 or marks done
// in one of type 0 (0x0046f8b0's case).
struct StepDelayMessageLayout {
	embed<MessageHead> head;           // 0x00
	int32_t player;                    // 0x30
};
static_assert(offsetof(StepDelayMessageLayout, player) == 0x30);
static_assert(sizeof(StepDelayMessageLayout) == 0x34);

struct StepDelayMessage : View<StepDelayMessage, StepDelayMessageLayout> {
	using View::View;
	CIV3_FIELDS(head, player)
	static constexpr MessageKind kind = MessageKind::step_delay;
};

// The units of a unit's tile fortified (mp_send_fortify_all's): the
// unit's id and tile.
struct FortifyAllMessageLayout {
	embed<MessageHead> head;           // 0x00
	int32_t unit;                      // 0x30
	int32_t x;                         // 0x34
	int32_t y;                         // 0x38
};
static_assert(offsetof(FortifyAllMessageLayout, unit) == 0x30);
static_assert(offsetof(FortifyAllMessageLayout, x) == 0x34);
static_assert(offsetof(FortifyAllMessageLayout, y) == 0x38);
static_assert(sizeof(FortifyAllMessageLayout) == 0x3c);

struct FortifyAllMessage : View<FortifyAllMessage, FortifyAllMessageLayout> {
	using View::View;
	CIV3_FIELDS(head, unit, x, y)
	static constexpr MessageKind kind = MessageKind::fortify_all;
};

// The units of a unit's tile woken (mp_send_wake_all's): the unit's id
// and tile.
struct WakeAllMessageLayout {
	embed<MessageHead> head;           // 0x00
	int32_t unit;                      // 0x30
	int32_t x;                         // 0x34
	int32_t y;                         // 0x38
};
static_assert(offsetof(WakeAllMessageLayout, unit) == 0x30);
static_assert(offsetof(WakeAllMessageLayout, x) == 0x34);
static_assert(offsetof(WakeAllMessageLayout, y) == 0x38);
static_assert(sizeof(WakeAllMessageLayout) == 0x3c);

struct WakeAllMessage : View<WakeAllMessage, WakeAllMessageLayout> {
	using View::View;
	CIV3_FIELDS(head, unit, x, y)
	static constexpr MessageKind kind = MessageKind::wake_all;
};

// A city's rally point (mp_send_city_rally's): the city's id and the
// tile, -1 for none.
struct CityRallyMessageLayout {
	embed<MessageHead> head;           // 0x00
	int32_t city;                      // 0x30
	int32_t x;                         // 0x34
	int32_t y;                         // 0x38
};
static_assert(offsetof(CityRallyMessageLayout, city) == 0x30);
static_assert(offsetof(CityRallyMessageLayout, x) == 0x34);
static_assert(offsetof(CityRallyMessageLayout, y) == 0x38);
static_assert(sizeof(CityRallyMessageLayout) == 0x3c);

struct CityRallyMessage : View<CityRallyMessage, CityRallyMessageLayout> {
	using View::View;
	CIV3_FIELDS(head, city, x, y)
	static constexpr MessageKind kind = MessageKind::city_rally;
};

// A defensive bombard (mp_send_defensive_bombard's, fight.cpp): the
// bombarder's id and the attacker's.
struct DefensiveBombardMessageLayout {
	embed<MessageHead> head;           // 0x00
	int32_t bombarder;                 // 0x30
	int32_t attacker;                  // 0x34
};
static_assert(offsetof(DefensiveBombardMessageLayout, bombarder) == 0x30);
static_assert(offsetof(DefensiveBombardMessageLayout, attacker) == 0x34);
static_assert(sizeof(DefensiveBombardMessageLayout) == 0x38);

struct DefensiveBombardMessage : View<DefensiveBombardMessage, DefensiveBombardMessageLayout> {
	using View::View;
	CIV3_FIELDS(head, bombarder, attacker)
	static constexpr MessageKind kind = MessageKind::defensive_bombard;
};

// A nuclear attack (mp_send_nuke, 0x00474990): the unit, the tile, the unit
// that shot it down (-1 for none) and whether it did, and the victims'
// bytes that unit_nuke_blast takes, copied whole.
struct NukeMessageLayout {
	embed<MessageHead> head;           // 0x00
	int32_t unit;                      // 0x30
	int32_t x;                         // 0x34
	int32_t y;                         // 0x38
	int32_t sdi;                       // 0x3c
	int32_t intercepted;               // 0x40
	uint8_t victims[0x20];             // 0x44
};
static_assert(sizeof(NukeMessageLayout) == 0x64);

struct NukeMessage : View<NukeMessage, NukeMessageLayout> {
	using View::View;
	CIV3_FIELDS(head, unit, x, y, sdi, intercepted, victims)
	static constexpr MessageKind kind = MessageKind::nuke;
};

// A cruise missile at a tile (mp_send_missile_tile's, unit_strikes.cpp):
// the unit's id and the tile.
struct MissileTileMessageLayout {
	embed<MessageHead> head;           // 0x00
	int32_t unit;                      // 0x30
	int32_t x;                         // 0x34
	int32_t y;                         // 0x38
};
static_assert(offsetof(MissileTileMessageLayout, unit) == 0x30);
static_assert(offsetof(MissileTileMessageLayout, x) == 0x34);
static_assert(offsetof(MissileTileMessageLayout, y) == 0x38);
static_assert(sizeof(MissileTileMessageLayout) == 0x3c);

struct MissileTileMessage : View<MissileTileMessage, MissileTileMessageLayout> {
	using View::View;
	CIV3_FIELDS(head, unit, x, y)
	static constexpr MessageKind kind = MessageKind::missile_tile;
};

// A cruise missile's bombard (mp_send_missile_bombard's,
// unit_strikes.cpp): the unit's id and the direction.
struct MissileBombardMessageLayout {
	embed<MessageHead> head;           // 0x00
	int32_t unit;                      // 0x30
	int32_t direction;                 // 0x34
};
static_assert(offsetof(MissileBombardMessageLayout, unit) == 0x30);
static_assert(offsetof(MissileBombardMessageLayout, direction) == 0x34);
static_assert(sizeof(MissileBombardMessageLayout) == 0x38);

struct MissileBombardMessage : View<MissileBombardMessage, MissileBombardMessageLayout> {
	using View::View;
	CIV3_FIELDS(head, unit, direction)
	static constexpr MessageKind kind = MessageKind::missile_bombard;
};

// An interception (mp_send_interception's, unit_air.cpp): the
// interceptor's id, the intercepted unit's and the tile.
struct InterceptionMessageLayout {
	embed<MessageHead> head;           // 0x00
	int32_t interceptor;               // 0x30
	int32_t unit;                      // 0x34
	int32_t x;                         // 0x38
	int32_t y;                         // 0x3c
};
static_assert(offsetof(InterceptionMessageLayout, interceptor) == 0x30);
static_assert(offsetof(InterceptionMessageLayout, unit) == 0x34);
static_assert(offsetof(InterceptionMessageLayout, x) == 0x38);
static_assert(offsetof(InterceptionMessageLayout, y) == 0x3c);
static_assert(sizeof(InterceptionMessageLayout) == 0x40);

struct InterceptionMessage : View<InterceptionMessage, InterceptionMessageLayout> {
	using View::View;
	CIV3_FIELDS(head, interceptor, unit, x, y)
	static constexpr MessageKind kind = MessageKind::interception;
};

// An air unit's bombardment of a tile (mp_send_air_bombard, 0x00474d10): the
// unit, the tile and the direction that fighter_bombard_tile takes.
struct AirBombardMessageLayout {
	embed<MessageHead> head;           // 0x00
	int32_t unit;                      // 0x30
	int32_t x;                         // 0x34
	int32_t y;                         // 0x38
	int32_t direction;                 // 0x3c
};
static_assert(sizeof(AirBombardMessageLayout) == 0x40);

struct AirBombardMessage : View<AirBombardMessage, AirBombardMessageLayout> {
	using View::View;
	CIV3_FIELDS(head, unit, x, y, direction)
	static constexpr MessageKind kind = MessageKind::air_bombard;
};

// The expression that a player chose on the diplomacy screen
// (mp_send_expression, 0x00474df0, from the screen's keys and its radio
// buttons, civ3/ui/diplomacy_window.cpp and diplomacy_click.cpp): the player,
// the other party and the expression, 0 to 2, which
// diplomacy_form_set_expression shows.
struct ExpressionMessageLayout {
	embed<MessageHead> head;           // 0x00
	int32_t player;                    // 0x30
	int32_t other;                     // 0x34
	int32_t expression;                // 0x38
};
static_assert(sizeof(ExpressionMessageLayout) == 0x3c);

struct ExpressionMessage : View<ExpressionMessage, ExpressionMessageLayout> {
	using View::View;
	CIV3_FIELDS(head, player, other, expression)
	static constexpr MessageKind kind = MessageKind::expression;
};

// A player's preference of 0x20000 changed (mp_send_preferences, from the
// preferences' close, civ3/game/audio_policy.cpp): the player and whether it
// is set, which the handler keeps in the player's unknown_130c, read by the
// AI's choice of a person's city's production (civ3/game/ai_production.cpp).
struct PreferencesMessageLayout {
	embed<MessageHead> head;           // 0x00
	int32_t player;                    // 0x30
	uint8_t set;                       // 0x34
	uint8_t pad0[3];
};
static_assert(offsetof(PreferencesMessageLayout, set) == 0x34);
static_assert(sizeof(PreferencesMessageLayout) == 0x38);

struct PreferencesMessage : View<PreferencesMessage, PreferencesMessageLayout> {
	using View::View;
	CIV3_FIELDS(head, player, set)
	static constexpr MessageKind kind = MessageKind::preferences;
};

// The units that a transport carries woken (mp_send_wake_transported,
// 0x00475180): the transport's id.
struct WakeTransportedMessageLayout {
	embed<MessageHead> head;           // 0x00
	int32_t transport;                 // 0x30
};
static_assert(sizeof(WakeTransportedMessageLayout) == 0x34);

struct WakeTransportedMessage : View<WakeTransportedMessage, WakeTransportedMessageLayout> {
	using View::View;
	CIV3_FIELDS(head, transport)
	static constexpr MessageKind kind = MessageKind::wake_transported;
};

// A player's bulbs toward its research (mp_send_research, 0x00475390).
struct ResearchMessageLayout {
	embed<MessageHead> head;           // 0x00
	int32_t player;                    // 0x30
	int32_t bulbs;                     // 0x34
};
static_assert(sizeof(ResearchMessageLayout) == 0x38);

struct ResearchMessage : View<ResearchMessage, ResearchMessageLayout> {
	using View::View;
	CIV3_FIELDS(head, player, bulbs)
	static constexpr MessageKind kind = MessageKind::research;
};

// A player's elimination checked (0x00475590's): the player.
struct CheckEliminationMessageLayout {
	embed<MessageHead> head;           // 0x00
	int32_t player;                    // 0x30
};
static_assert(offsetof(CheckEliminationMessageLayout, player) == 0x30);
static_assert(sizeof(CheckEliminationMessageLayout) == 0x34);

struct CheckEliminationMessage : View<CheckEliminationMessage, CheckEliminationMessageLayout> {
	using View::View;
	CIV3_FIELDS(head, player)
	static constexpr MessageKind kind = MessageKind::check_elimination;
};

// Bits of a player's contact with another set or cleared (mp_send_diplomacy,
// 0x00475670).
struct DiplomacyMessageLayout {
	embed<MessageHead> head;           // 0x00
	int32_t player;                    // 0x30
	int32_t other;                     // 0x34
	uint32_t bits;                     // 0x38, of Player::contact
	uint8_t clear;                     // 0x3c, clear them, or set them where 0
	uint8_t pad0[3];
};
static_assert(offsetof(DiplomacyMessageLayout, clear) == 0x3c);
static_assert(sizeof(DiplomacyMessageLayout) == 0x40);

struct DiplomacyMessage : View<DiplomacyMessage, DiplomacyMessageLayout> {
	using View::View;
	CIV3_FIELDS(head, player, other, bits, clear)
	static constexpr MessageKind kind = MessageKind::diplomacy;
};

// A tile's improvements destroyed (mp_send_pillage, 0x00475750): whether by
// a bombardment, the tile, the player that destroys them and the unit.
struct PillageMessageLayout {
	embed<MessageHead> head;           // 0x00
	uint8_t bombard;                   // 0x30
	uint8_t pad0[3];
	int32_t x;                         // 0x34
	int32_t y;                         // 0x38
	int32_t player;                    // 0x3c
	int32_t unit;                      // 0x40
};
static_assert(offsetof(PillageMessageLayout, unit) == 0x40);
static_assert(sizeof(PillageMessageLayout) == 0x44);

struct PillageMessage : View<PillageMessage, PillageMessageLayout> {
	using View::View;
	CIV3_FIELDS(head, bombard, x, y, player, unit)
	static constexpr MessageKind kind = MessageKind::pillage;
};

// A unit's experience (mp_send_unit_experience's, combat_credit.cpp):
// its id, the new level and its tile.
struct UnitExperienceMessageLayout {
	embed<MessageHead> head;           // 0x00
	int32_t unit;                      // 0x30
	int32_t experience;                // 0x34
	int32_t x;                         // 0x38
	int32_t y;                         // 0x3c
};
static_assert(offsetof(UnitExperienceMessageLayout, unit) == 0x30);
static_assert(offsetof(UnitExperienceMessageLayout, experience) == 0x34);
static_assert(offsetof(UnitExperienceMessageLayout, x) == 0x38);
static_assert(offsetof(UnitExperienceMessageLayout, y) == 0x3c);
static_assert(sizeof(UnitExperienceMessageLayout) == 0x40);

struct UnitExperienceMessage : View<UnitExperienceMessage, UnitExperienceMessageLayout> {
	using View::View;
	CIV3_FIELDS(head, unit, experience, x, y)
	static constexpr MessageKind kind = MessageKind::unit_experience;
};

// Status bits of a unit set (mp_send_unit_status, 0x00475a60, the host's
// credit of a combat, civ3/game/combat_credit.cpp).
struct UnitStatusMessageLayout {
	embed<MessageHead> head;           // 0x00
	int32_t unit;                      // 0x30, its id
	uint32_t bits;                     // 0x34, of Unit::status
};
static_assert(sizeof(UnitStatusMessageLayout) == 0x38);

struct UnitStatusMessage : View<UnitStatusMessage, UnitStatusMessageLayout> {
	using View::View;
	CIV3_FIELDS(head, unit, bits)
	static constexpr MessageKind kind = MessageKind::unit_status;
};

// A unit's attack of a person's (mp_send_attack, 0x00475c20, from the move's
// attack, civ3/game/unit_move.cpp): the unit, its tile and its unknown_230.
struct AttackMessageLayout {
	embed<MessageHead> head;           // 0x00
	int32_t unit;                      // 0x30
	int32_t x;                         // 0x34
	int32_t y;                         // 0x38
	int32_t unknown_230;               // 0x3c
};
static_assert(sizeof(AttackMessageLayout) == 0x40);

struct AttackMessage : View<AttackMessage, AttackMessageLayout> {
	using View::View;
	CIV3_FIELDS(head, unit, x, y, unknown_230)
	static constexpr MessageKind kind = MessageKind::attack;
};

// A deal's item ended (mp_send_end_deal_item's, diplomacy_click.cpp):
// the player, the other, the item's kind, its id and its amount.
struct EndDealItemMessageLayout {
	embed<MessageHead> head;           // 0x00
	int32_t player;                    // 0x30
	int32_t other;                     // 0x34
	int32_t item_kind;                 // 0x38
	int32_t id;                        // 0x3c
	int32_t amount;                    // 0x40
};
static_assert(offsetof(EndDealItemMessageLayout, player) == 0x30);
static_assert(offsetof(EndDealItemMessageLayout, other) == 0x34);
static_assert(offsetof(EndDealItemMessageLayout, item_kind) == 0x38);
static_assert(offsetof(EndDealItemMessageLayout, id) == 0x3c);
static_assert(offsetof(EndDealItemMessageLayout, amount) == 0x40);
static_assert(sizeof(EndDealItemMessageLayout) == 0x44);

struct EndDealItemMessage : View<EndDealItemMessage, EndDealItemMessageLayout> {
	using View::View;
	CIV3_FIELDS(head, player, other, item_kind, id, amount)
	static constexpr MessageKind kind = MessageKind::end_deal_item;
};

// The rally point of a city's landmass (mp_send_landmass_rally, 0x00475f70):
// the city's id and the tile, dwords as the sender writes them, whose low
// words the handler passes on (civ3/net/received_players.cpp).
struct LandmassRallyMessageLayout {
	embed<MessageHead> head;           // 0x00
	int32_t city;                      // 0x30
	int32_t x;                         // 0x34
	int32_t y;                         // 0x38
};
static_assert(offsetof(LandmassRallyMessageLayout, y) == 0x38);
static_assert(sizeof(LandmassRallyMessageLayout) == 0x3c);

struct LandmassRallyMessage : View<LandmassRallyMessage, LandmassRallyMessageLayout> {
	using View::View;
	CIV3_FIELDS(head, city, x, y)
	static constexpr MessageKind kind = MessageKind::landmass_rally;
};

// A unit loaded into a carrier (mp_send_rebase, 0x00476110): their ids.
struct RebaseMessageLayout {
	embed<MessageHead> head;           // 0x00
	int32_t unit;                      // 0x30
	int32_t carrier;                   // 0x34
};
static_assert(sizeof(RebaseMessageLayout) == 0x38);

struct RebaseMessage : View<RebaseMessage, RebaseMessageLayout> {
	using View::View;
	CIV3_FIELDS(head, unit, carrier)
	static constexpr MessageKind kind = MessageKind::rebase;
};

// A unit teleported (mp_send_teleport's, the main screen's): the player
// (the screen player), the unit's id, the tile, and the id of the unit it
// goes by or -1; the handler does nothing with it (0x0046f8b0's case,
// engine_noop_argument).
struct TeleportMessageLayout {
	embed<MessageHead> head;           // 0x00
	int32_t player;                    // 0x30
	int32_t unit;                      // 0x34
	int32_t x;                         // 0x38
	int32_t y;                         // 0x3c
	int32_t by;                        // 0x40
};
static_assert(offsetof(TeleportMessageLayout, player) == 0x30);
static_assert(offsetof(TeleportMessageLayout, unit) == 0x34);
static_assert(offsetof(TeleportMessageLayout, x) == 0x38);
static_assert(offsetof(TeleportMessageLayout, y) == 0x3c);
static_assert(offsetof(TeleportMessageLayout, by) == 0x40);
static_assert(sizeof(TeleportMessageLayout) == 0x44);

struct TeleportMessage : View<TeleportMessage, TeleportMessageLayout> {
	using View::View;
	CIV3_FIELDS(head, player, unit, x, y, by)
	static constexpr MessageKind kind = MessageKind::teleport;
};

// A unit's bombardment of a tile, as an order or as the main screen's
// command (0x0047a990's, for the network's queue of animations, 0x0046bf10): the unit, the tile, whether by the main screen's
// command (main_screen_unit_action's mode 0x1f), and where the unit was.
struct BombardTileMessageLayout {
	embed<MessageHead> head;           // 0x00
	int32_t unit;                      // 0x30
	int32_t target_x;                  // 0x34
	int32_t target_y;                  // 0x38
	uint8_t by_command;                // 0x3c
	uint8_t pad0[3];
	int32_t x;                         // 0x40
	int32_t y;                         // 0x44
};
static_assert(sizeof(BombardTileMessageLayout) == 0x48);

struct BombardTileMessage : View<BombardTileMessage, BombardTileMessageLayout> {
	using View::View;
	CIV3_FIELDS(head, unit, target_x, target_y, by_command, x, y)
	static constexpr MessageKind kind = MessageKind::unit_order;
};

// A player's government set (0x0047a9d0 fills it for 0x0046cf40): the
// player and the government.
struct GovernmentMessageLayout {
	embed<MessageHead> head;           // 0x00
	int32_t player;                    // 0x30
	int32_t government;                // 0x34
};
static_assert(offsetof(GovernmentMessageLayout, player) == 0x30);
static_assert(offsetof(GovernmentMessageLayout, government) == 0x34);
static_assert(sizeof(GovernmentMessageLayout) == 0x38);

struct GovernmentMessage : View<GovernmentMessage, GovernmentMessageLayout> {
	using View::View;
	CIV3_FIELDS(head, player, government)
	static constexpr MessageKind kind = MessageKind::government;
};

// A unit's attack (mp_send_battle's): the player (the screen player), the
// unit's id, the direction it attacks in and its tile.
struct BattleMessageLayout {
	embed<MessageHead> head;           // 0x00
	int32_t player;                    // 0x30
	int32_t unit;                      // 0x34
	int32_t direction;                 // 0x38
	int32_t x;                         // 0x3c
	int32_t y;                         // 0x40
};
static_assert(offsetof(BattleMessageLayout, player) == 0x30);
static_assert(offsetof(BattleMessageLayout, unit) == 0x34);
static_assert(offsetof(BattleMessageLayout, direction) == 0x38);
static_assert(offsetof(BattleMessageLayout, x) == 0x3c);
static_assert(offsetof(BattleMessageLayout, y) == 0x40);
static_assert(sizeof(BattleMessageLayout) == 0x44);

struct BattleMessage : View<BattleMessage, BattleMessageLayout> {
	using View::View;
	CIV3_FIELDS(head, player, unit, direction, x, y)
	static constexpr MessageKind kind = MessageKind::battle;
};

// A tech unlocked (mp_unlock_technology's): the player, the tech and
// player_unlock_technology's three flags, bytes, which the handler passes
// on (0x00479c8e to 0x00479c95).
struct UnlockTechnologyMessageLayout {
	embed<MessageHead> head;           // 0x00
	int32_t player;                    // 0x30
	int32_t tech;                      // 0x34
	uint8_t flags[3];                  // 0x38
	uint8_t pad0[1];                   // 0x3b, unset
};
static_assert(offsetof(UnlockTechnologyMessageLayout, player) == 0x30);
static_assert(offsetof(UnlockTechnologyMessageLayout, tech) == 0x34);
static_assert(offsetof(UnlockTechnologyMessageLayout, flags) == 0x38);
static_assert(sizeof(UnlockTechnologyMessageLayout) == 0x3c);

struct UnlockTechnologyMessage : View<UnlockTechnologyMessage, UnlockTechnologyMessageLayout> {
	using View::View;
	CIV3_FIELDS(head, player, tech, flags)
	static constexpr MessageKind kind = MessageKind::unlock_technology;
};

// A city to be abandoned by its owner (mp_send_abandon_city, 0x004742b0):
// the city's id and the player, which the handler queues (MpAbandons).
struct AbandonCityMessageLayout {
	embed<MessageHead> head;           // 0x00
	int32_t city;                      // 0x30
	int32_t player;                    // 0x34
};
static_assert(sizeof(AbandonCityMessageLayout) == 0x38);

struct AbandonCityMessage : View<AbandonCityMessage, AbandonCityMessageLayout> {
	using View::View;
	CIV3_FIELDS(head, city, player)
	static constexpr MessageKind kind = MessageKind::abandon_city;
};

// The United Nations' election called (mp_un_election's): a byte per
// player, whether it is a candidate, which the handler (0x00478fe0) runs
// the vote with.
struct UnElectionMessageLayout {
	embed<MessageHead> head;           // 0x00
	uint8_t candidates[32];            // 0x30
};
static_assert(offsetof(UnElectionMessageLayout, candidates) == 0x30);
static_assert(sizeof(UnElectionMessageLayout) == 0x50);

struct UnElectionMessage : View<UnElectionMessage, UnElectionMessageLayout> {
	using View::View;
	CIV3_FIELDS(head, candidates)
	static constexpr MessageKind kind = MessageKind::un_election;
};

// The host's order to save the game now (mp_save_game's), with no file: the
// save's file name as the folder's search gives it and the GUID made for it,
// under which each machine that handles it saves its own game (0x0046f8b0's
// case).
struct SaveGameMessageLayout {
	embed<MessageHead> head;           // 0x000
	char name[0x100];                  // 0x030
	uint8_t guid[0x10];                // 0x130
};
static_assert(offsetof(SaveGameMessageLayout, name) == 0x30);
static_assert(offsetof(SaveGameMessageLayout, guid) == 0x130);
static_assert(sizeof(SaveGameMessageLayout) == 0x140);

struct SaveGameMessage : View<SaveGameMessage, SaveGameMessageLayout> {
	using View::View;
	CIV3_FIELDS(head, name, guid)
	static constexpr MessageKind kind = MessageKind::save_game;
};

// A city founded (mp_send_build_city's): the screen player, the unit's
// id and place, the name asked and the governor's settings the city
// starts with, the capital's or the setup's, which the handler gives the
// city that unit_found_city makes (0x004761e0).
struct BuildCityMessageLayout {
	embed<MessageHead> head;           // 0x000
	int32_t player;                    // 0x030
	int32_t unit;                      // 0x034
	int32_t x;                         // 0x038
	int32_t y;                         // 0x03c
	char name[0x100];                  // 0x040
	uint32_t governor;                 // 0x140
	uint32_t build_never;              // 0x144
	uint32_t build_often;              // 0x148
};
static_assert(offsetof(BuildCityMessageLayout, player) == 0x30);
static_assert(offsetof(BuildCityMessageLayout, unit) == 0x34);
static_assert(offsetof(BuildCityMessageLayout, x) == 0x38);
static_assert(offsetof(BuildCityMessageLayout, y) == 0x3c);
static_assert(offsetof(BuildCityMessageLayout, name) == 0x40);
static_assert(offsetof(BuildCityMessageLayout, governor) == 0x140);
static_assert(offsetof(BuildCityMessageLayout, build_never) == 0x144);
static_assert(offsetof(BuildCityMessageLayout, build_often) == 0x148);
static_assert(sizeof(BuildCityMessageLayout) == 0x14c);

struct BuildCityMessage : View<BuildCityMessage, BuildCityMessageLayout> {
	using View::View;
	CIV3_FIELDS(head, player, unit, x, y, name, governor, build_never, build_often)
	static constexpr MessageKind kind = MessageKind::build_city;
};

// A city's governor's settings (mp_send_city_owner, 0x00475240): the city,
// the owner that set them, and City::governor, build_never and build_often.
struct CityOwnerMessageLayout {
	embed<MessageHead> head;           // 0x00
	int32_t city;                      // 0x30
	uint32_t owner;                    // 0x34
	uint32_t governor;                 // 0x38
	uint32_t build_never;              // 0x3c
	uint32_t build_often;              // 0x40
};
static_assert(sizeof(CityOwnerMessageLayout) == 0x44);

struct CityOwnerMessage : View<CityOwnerMessage, CityOwnerMessageLayout> {
	using View::View;
	CIV3_FIELDS(head, city, owner, governor, build_never, build_often)
	static constexpr MessageKind kind = MessageKind::city_owner;
};

// A city's production switched (mp_send_production's): the city's owner,
// the order's record, the city's id and the order's type.
struct ProductionMessageLayout {
	embed<MessageHead> head;           // 0x00
	int32_t owner;                     // 0x30, the city's owner byte
	int32_t id;                        // 0x34
	int32_t city;                      // 0x38
	int32_t type;                      // 0x3c
};
static_assert(offsetof(ProductionMessageLayout, owner) == 0x30);
static_assert(offsetof(ProductionMessageLayout, id) == 0x34);
static_assert(offsetof(ProductionMessageLayout, city) == 0x38);
static_assert(offsetof(ProductionMessageLayout, type) == 0x3c);
static_assert(sizeof(ProductionMessageLayout) == 0x40);

struct ProductionMessage : View<ProductionMessage, ProductionMessageLayout> {
	using View::View;
	CIV3_FIELDS(head, owner, id, city, type)
	static constexpr MessageKind kind = MessageKind::production;
};

// A unit's move (mp_send_unit_moved's, a block of the heap): the player
// (the screen player), the unit's id and its tile.
struct UnitMovedMessageLayout {
	embed<MessageHead> head;           // 0x00
	int32_t player;                    // 0x30
	int32_t unit;                      // 0x34
	int32_t x;                         // 0x38
	int32_t y;                         // 0x3c
};
static_assert(offsetof(UnitMovedMessageLayout, player) == 0x30);
static_assert(offsetof(UnitMovedMessageLayout, unit) == 0x34);
static_assert(offsetof(UnitMovedMessageLayout, x) == 0x38);
static_assert(offsetof(UnitMovedMessageLayout, y) == 0x3c);
static_assert(sizeof(UnitMovedMessageLayout) == 0x40);

struct UnitMovedMessage : View<UnitMovedMessage, UnitMovedMessageLayout> {
	using View::View;
	CIV3_FIELDS(head, player, unit, x, y)
	static constexpr MessageKind kind = MessageKind::unit_moved;
};

// A unit's state as its owner's machine has it (mp_send_unit, 0x004708b0):
// the sender's screen player, the unit's id and its tile, of which the
// handler reads the id alone.
struct UnitMessageLayout {
	embed<MessageHead> head;           // 0x00
	int32_t player;                    // 0x30
	int32_t unit;                      // 0x34
	int32_t x;                         // 0x38
	int32_t y;                         // 0x3c
};
static_assert(sizeof(UnitMessageLayout) == 0x40);

struct UnitMessage : View<UnitMessage, UnitMessageLayout> {
	using View::View;
	CIV3_FIELDS(head, player, unit, x, y)
	static constexpr MessageKind kind = MessageKind::unit;
};

// A city's state (mp_send_city's, a block of the heap): the city's id,
// which mp_forget_city looks for among the held messages.
struct CityMessageLayout {
	embed<MessageHead> head;           // 0x00
	int32_t city;                      // 0x30
};
static_assert(offsetof(CityMessageLayout, city) == 0x30);
static_assert(sizeof(CityMessageLayout) == 0x34);

struct CityMessage : View<CityMessage, CityMessageLayout> {
	using View::View;
	CIV3_FIELDS(head, city)
	static constexpr MessageKind kind = MessageKind::city;
};

// The host's step (mp_send_step's, a block of the heap): a head alone, whose
// time names the step [guess].
struct StepMessageLayout {
	embed<MessageHead> head;           // 0x00
};
static_assert(sizeof(StepMessageLayout) == 0x30);

struct StepMessage : View<StepMessage, StepMessageLayout> {
	using View::View;
	CIV3_FIELDS(head)
	static constexpr MessageKind kind = MessageKind::step;
};

// A command of a unit's (mp_send_unit_command, 0x004714c0, and 0x0046bf10):
// the unit, the command (main_screen_issue_command's) and where the unit
// was.
struct UnitCommandMessageLayout {
	embed<MessageHead> head;           // 0x00
	int32_t player;                    // 0x30, the screen player, which the sender writes and its handler does not read
	int32_t unit;                      // 0x34
	uint32_t command;                  // 0x38
	int32_t x;                         // 0x3c
	int32_t y;                         // 0x40
};
static_assert(sizeof(UnitCommandMessageLayout) == 0x44);

struct UnitCommandMessage : View<UnitCommandMessage, UnitCommandMessageLayout> {
	using View::View;
	CIV3_FIELDS(head, player, unit, command, x, y)
	static constexpr MessageKind kind = MessageKind::unit_command;
};

// A unit's joining of the units at a tile, an army's or a carrier's
// (mp_send_join, 0x00473520): the unit, the tile, main_screen_join's flag,
// whether by air (main_screen_join_air), and where the unit was.
struct JoinMessageLayout {
	embed<MessageHead> head;           // 0x00
	int32_t unit;                      // 0x30
	int32_t target_x;                  // 0x34
	int32_t target_y;                  // 0x38
	uint8_t like;                      // 0x3c
	uint8_t air;                       // 0x3d
	uint8_t pad0[2];
	int32_t x;                         // 0x40
	int32_t y;                         // 0x44
};
static_assert(offsetof(JoinMessageLayout, air) == 0x3d);
static_assert(sizeof(JoinMessageLayout) == 0x48);

struct JoinMessage : View<JoinMessage, JoinMessageLayout> {
	using View::View;
	CIV3_FIELDS(head, unit, target_x, target_y, like, air, x, y)
	static constexpr MessageKind kind = MessageKind::join;
};

// An air unit's action (mp_send_air_action's, the main screen's): the
// unit's id, the tile, the action (1 to 7, the main screen's modes'), and
// the unit's own tile.
struct AirActionMessageLayout {
	embed<MessageHead> head;           // 0x00
	int32_t unit;                      // 0x30
	int32_t x;                         // 0x34
	int32_t y;                         // 0x38
	int32_t action;                    // 0x3c
	int32_t from_x;                    // 0x40
	int32_t from_y;                    // 0x44
};
static_assert(offsetof(AirActionMessageLayout, unit) == 0x30);
static_assert(offsetof(AirActionMessageLayout, x) == 0x34);
static_assert(offsetof(AirActionMessageLayout, y) == 0x38);
static_assert(offsetof(AirActionMessageLayout, action) == 0x3c);
static_assert(offsetof(AirActionMessageLayout, from_x) == 0x40);
static_assert(offsetof(AirActionMessageLayout, from_y) == 0x44);
static_assert(sizeof(AirActionMessageLayout) == 0x48);

struct AirActionMessage : View<AirActionMessage, AirActionMessageLayout> {
	using View::View;
	CIV3_FIELDS(head, unit, x, y, action, from_x, from_y)
	static constexpr MessageKind kind = MessageKind::air_action;
};

// The run of a player's unit orders asked of the others (mp_run_game's):
// the player (the screen player), whose head's time is the player's mark
// ((player * 5 + 0x20d) * 2) rather than the step's.
struct RunGameMessageLayout {
	embed<MessageHead> head;           // 0x00
	int32_t player;                    // 0x30
};
static_assert(offsetof(RunGameMessageLayout, player) == 0x30);
static_assert(sizeof(RunGameMessageLayout) == 0x34);

struct RunGameMessage : View<RunGameMessage, RunGameMessageLayout> {
	using View::View;
	CIV3_FIELDS(head, player)
	static constexpr MessageKind kind = MessageKind::run_game;
};

// A trade agreed (mp_send_deal's, diplomacy_deal.cpp): the player, the
// other and the two sides' items, 0x264 of three dwords each, the
// player's own (`ours`) first, then the other's, which the handler
// applies (0x00477e90, player_apply_trade).
struct DealMessageLayout {
	embed<MessageHead> head;           // 0x00
	int32_t player;                    // 0x30
	int32_t other;                     // 0x34
	int32_t ours[1836];                // 0x38
	int32_t theirs[1836];              // 0x1ce8
};
static_assert(offsetof(DealMessageLayout, player) == 0x30);
static_assert(offsetof(DealMessageLayout, other) == 0x34);
static_assert(offsetof(DealMessageLayout, ours) == 0x38);
static_assert(offsetof(DealMessageLayout, theirs) == 0x1ce8);
static_assert(sizeof(DealMessageLayout) == 0x3998);

struct DealMessage : View<DealMessage, DealMessageLayout> {
	using View::View;
	CIV3_FIELDS(head, player, other, ours, theirs)
	static constexpr MessageKind kind = MessageKind::deal;
};

} // namespace civ3::net
