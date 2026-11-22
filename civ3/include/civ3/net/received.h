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

#include "civ3/native.h"
#include "civ3/net/message.h"
#include "civ3/net/mp_object.h"
#include "civ3/ui/diplomacy_form.h"
#include "civ3/ui/main_screen.h"
#include "civ3/view.h"

#include <cstdint>

namespace civ3::net {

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

// A player's palace as it stands (mp_send_palace, 0x00475830): the fields of
// its record in globals::palaces (civ3/game/palace.h) that the handler copies
// into it, all but its levels to build.
struct PalaceMessageLayout {
	embed<MessageHead> head;           // 0x00
	int32_t player;                    // 0x30
	uint32_t achievements;             // 0x34
	int32_t parts[32];                 // 0x38
	int32_t levels_offered;            // 0xb8
	int32_t levels_built;              // 0xbc
	uint32_t built;                    // 0xc0
};
static_assert(offsetof(PalaceMessageLayout, parts) == 0x38);
static_assert(offsetof(PalaceMessageLayout, built) == 0xc0);
static_assert(sizeof(PalaceMessageLayout) == 0xc4);

struct PalaceMessage : View<PalaceMessage, PalaceMessageLayout> {
	using View::View;
	CIV3_FIELDS(head, player, achievements, parts, levels_offered, levels_built, built)
	static constexpr MessageKind kind = MessageKind::palace;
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

// The players' contacts (0x00476330 at the host's step, 0x00476716): each
// player's 32 dwords of Player::contact, of which the handler takes only the
// first 8 of the first 8 players (0x0047a5a0..0x0047a5dd).
struct ContactsMessageLayout {
	embed<MessageHead> head;           // 0x000
	uint32_t contact[32][32];          // 0x030, by player and other
};
static_assert(sizeof(ContactsMessageLayout) == 0x1030);

struct ContactsMessage : View<ContactsMessage, ContactsMessageLayout> {
	using View::View;
	CIV3_FIELDS(head, contact)
	static constexpr MessageKind kind = MessageKind::contacts;
	// The players and the others that the handler takes.
	static constexpr uint32_t taken = 8;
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

// A message of a player alone: run_game's (mp_run_game, 0x004695f0) and
// check_elimination's (0x00475590).
struct PlayerMessageLayout {
	embed<MessageHead> head;           // 0x00
	int32_t player;                    // 0x30
};
static_assert(sizeof(PlayerMessageLayout) == 0x34);

struct RunGameMessage : View<RunGameMessage, PlayerMessageLayout> {
	using View::View;
	CIV3_FIELDS(head, player)
	static constexpr MessageKind kind = MessageKind::run_game;
};

struct CheckEliminationMessage : View<CheckEliminationMessage, PlayerMessageLayout> {
	using View::View;
	CIV3_FIELDS(head, player)
	static constexpr MessageKind kind = MessageKind::check_elimination;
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

// An order added to a city's queue (0x0046cf40, the host's turn of a city):
// the city, then city_queue_add's index, id and type.
struct QueueAddMessageLayout {
	embed<MessageHead> head;           // 0x00
	int32_t city;                      // 0x30
	int32_t index;                     // 0x34
	int32_t id;                        // 0x38
	int32_t type;                      // 0x3c
};
static_assert(sizeof(QueueAddMessageLayout) == 0x40);

struct QueueAddMessage : View<QueueAddMessage, QueueAddMessageLayout> {
	using View::View;
	CIV3_FIELDS(head, city, index, id, type)
	static constexpr MessageKind kind = MessageKind::queue_add;
};

// The rally point of a city's landmass (mp_send_landmass_rally, 0x00475f70):
// the city's id and the tile, which the handler passes as words.
struct LandmassRallyMessageLayout {
	embed<MessageHead> head;           // 0x00
	int32_t city;                      // 0x30
	int16_t x;                         // 0x34
	uint8_t pad0[2];
	int16_t y;                         // 0x38
	uint8_t pad1[2];
};
static_assert(offsetof(LandmassRallyMessageLayout, y) == 0x38);
static_assert(sizeof(LandmassRallyMessageLayout) == 0x3c);

struct LandmassRallyMessage : View<LandmassRallyMessage, LandmassRallyMessageLayout> {
	using View::View;
	CIV3_FIELDS(head, city, x, y)
	static constexpr MessageKind kind = MessageKind::landmass_rally;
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

// A unit's go-to (mp_send_goto, 0x00471b10): the unit's id, its destination
// and where it was as the sender ordered it.
struct GoToMessageLayout {
	embed<MessageHead> head;           // 0x00
	uint8_t pad0[4];                   // 0x30
	int32_t unit;                      // 0x34
	int32_t goto_x;                    // 0x38
	int32_t goto_y;                    // 0x3c
	int32_t x;                         // 0x40
	int32_t y;                         // 0x44
};
static_assert(sizeof(GoToMessageLayout) == 0x48);

struct GoToMessage : View<GoToMessage, GoToMessageLayout> {
	using View::View;
	CIV3_FIELDS(head, unit, goto_x, goto_y, x, y)
	static constexpr MessageKind kind = MessageKind::go_to;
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

// A command of a unit's (mp_send_unit_command, 0x004714c0, and 0x0046bf10):
// the unit, the command (main_screen_issue_command's) and where the unit
// was.
struct UnitCommandMessageLayout {
	embed<MessageHead> head;           // 0x00
	uint8_t pad0[4];                   // 0x30
	int32_t unit;                      // 0x34
	uint32_t command;                  // 0x38
	int32_t x;                         // 0x3c
	int32_t y;                         // 0x40
};
static_assert(sizeof(UnitCommandMessageLayout) == 0x44);

struct UnitCommandMessage : View<UnitCommandMessage, UnitCommandMessageLayout> {
	using View::View;
	CIV3_FIELDS(head, unit, command, x, y)
	static constexpr MessageKind kind = MessageKind::unit_command;
};

// A unit woken (mp_unit_wake, 0x00471a20): the unit and where it was.
struct UnitWakeMessageLayout {
	embed<MessageHead> head;           // 0x00
	uint8_t pad0[4];                   // 0x30
	int32_t unit;                      // 0x34
	int32_t x;                         // 0x38
	int32_t y;                         // 0x3c
};
static_assert(sizeof(UnitWakeMessageLayout) == 0x40);

struct UnitWakeMessage : View<UnitWakeMessage, UnitWakeMessageLayout> {
	using View::View;
	CIV3_FIELDS(head, unit, x, y)
	static constexpr MessageKind kind = MessageKind::unit_wake;
};

// A unit's bombardment of a tile, as an order or as the main screen's
// command (0x0047a990's): the unit, the tile, whether by the main screen's
// command (main_screen_unit_action's mode 0x1f), and where the unit was.
struct UnitOrderMessageLayout {
	embed<MessageHead> head;           // 0x00
	int32_t unit;                      // 0x30
	int32_t target_x;                  // 0x34
	int32_t target_y;                  // 0x38
	uint8_t by_command;                // 0x3c
	uint8_t pad0[3];
	int32_t x;                         // 0x40
	int32_t y;                         // 0x44
};
static_assert(sizeof(UnitOrderMessageLayout) == 0x48);

struct UnitOrderMessage : View<UnitOrderMessage, UnitOrderMessageLayout> {
	using View::View;
	CIV3_FIELDS(head, unit, target_x, target_y, by_command, x, y)
	static constexpr MessageKind kind = MessageKind::unit_order;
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

// The cities whose abandonment the abandon_city messages ask (the global
// mp_abandons, the network object's from 0x7a3d4): a city's id or -1, the
// steps left before the turn's step abandons it (0x00476330), and the player
// that asked.
struct MpAbandonsLayout {
	int32_t city[0x200];               // 0x0000
	int32_t steps[0x200];              // 0x0800
	int32_t player[0x200];             // 0x1000
};
static_assert(offsetof(MpAbandonsLayout, steps) == 0x800);
static_assert(sizeof(MpAbandonsLayout) == 0x1800);

struct MpAbandons : View<MpAbandons, MpAbandonsLayout> {
	using View::View;
	CIV3_FIELDS(city, steps, player)
	static constexpr uint32_t count = 0x200;
};

inline MpAbandons the_mp_abandons(const rc::Cpu& c) { return {c.mem, globals::mp_abandons}; }

// (0x00478e80, mp_receive_preferences) The player's unknown_130c set to
// the message's flag.
void receive_preferences(rc::Cpu& c, MpObject self, PreferencesMessage message);
// (0x00479c40, mp_receive_research) The player's research_bulbs set.
void receive_research(rc::Cpu& c, MpObject self, ResearchMessage message);
// (0x00479d30, mp_receive_diplomacy) The bits of the player's contact with
// the other set or cleared.
void receive_diplomacy(rc::Cpu& c, MpObject self, DiplomacyMessage message);
// (0x00479da0, mp_receive_palace) The player's palace's fields set.
void receive_palace(rc::Cpu& c, MpObject self, PalaceMessage message);
// (0x0047a1f0, mp_receive_unit_status) The bits or'ed into the status of the
// unit, where the unit list holds it.
void receive_unit_status(rc::Cpu& c, MpObject self, UnitStatusMessage message);
// (0x0047a590, mp_receive_contacts) The first 8 contacts of the first 8
// players set to the message's.
void receive_contacts(rc::Cpu& c, MpObject self, ContactsMessage message);
// (0x004787e0, mp_receive_abandon_city) The city queued for its
// abandonment, unless it is queued already: in the first free entry, for
// as many steps as its size level and one.
void receive_abandon_city(rc::Cpu& c, MpObject self, AbandonCityMessage message);
// (0x0047a510, mp_receive_request_end) The first request to end the game
// noted, and the victory check run for it.
void receive_request_end(rc::Cpu& c, MpObject self, MessageHead message);
// (0x00479bb0, mp_receive_run_game) The player's units' orders run.
void receive_run_game(rc::Cpu& c, MpObject self, RunGameMessage message);
// (0x00479b70, mp_receive_wake_transported) The transport's units woken,
// where the unit list holds it.
void receive_wake_transported(rc::Cpu& c, MpObject self, WakeTransportedMessage message);
// (0x00479cc0, mp_receive_check_elimination) For a player in the game, the
// step noted and its elimination checked.
void receive_check_elimination(rc::Cpu& c, MpObject self, CheckEliminationMessage message);
// (0x00478b80, mp_receive_queue_add) The order added to the city's queue,
// where the city list holds it.
void receive_queue_add(rc::Cpu& c, MpObject self, QueueAddMessage message);
// (0x0047a5f0, mp_receive_landmass_rally) The rally point of the city's
// landmass set, where the city list holds it.
void receive_landmass_rally(rc::Cpu& c, MpObject self, LandmassRallyMessage message);

// (0x00477590, mp_receive_unit_set_state) The unit's orders set and its turn
// run, then its state sent on where the game type sends them; and the
// selected unit's wait (after_command, received_units.cpp).
void receive_unit_set_state(rc::Cpu& c, MpObject self, UnitSetStateMessage message);
// (0x00477260, mp_receive_go_to) The unit moved where the sender had it, its
// go-to set and its turn run, then as receive_unit_set_state.
void receive_go_to(rc::Cpu& c, MpObject self, GoToMessage message);
// (0x00478190, mp_receive_unit_target) The unit moved where the sender had
// it and its command at the tile issued, then as receive_unit_set_state.
void receive_unit_target(rc::Cpu& c, MpObject self, UnitTargetMessage message);
// (0x004784d0, mp_receive_join) The unit moved where the sender had it and,
// unless a battle holds it or is fought at either tile, joined to the tile's
// units; then the selected unit's wait.
void receive_join(rc::Cpu& c, MpObject self, JoinMessage message);
// (0x00478900, mp_receive_nuke) The unit's nuclear attack, shot down or not.
void receive_nuke(rc::Cpu& c, MpObject self, NukeMessage message);
// (0x00478ac0, mp_receive_air_bombard) The unit's bombardment of the tile,
// and its moves taken as the sender's were.
void receive_air_bombard(rc::Cpu& c, MpObject self, AirBombardMessage message);
// (0x00476fb0, mp_receive_unit) Unless a battle holds it, the unit's turn
// started and run, then sent on: its move, of a person's unit without orders
// that is not automated, else its state, unless it moves with a group; and
// the selected unit's wait.
void receive_unit(rc::Cpu& c, MpObject self, UnitMessage message);
// (0x00476e60, mp_receive_unit_command) The unit moved where the sender had
// it and its command issued; for the commands that leave it on the map, its
// turn run and its move (for 0x10000100) or state sent on where the game
// type sends them; the city screen's units scrolled where it is shown; and
// the selected unit's wait. Nothing for a unit the list no longer holds.
void receive_unit_command(rc::Cpu& c, MpObject self, UnitCommandMessage message);
// (0x004771a0, mp_receive_unit_wake) Of a unit with hit points left: the
// next unit selected where its owner sits out the turn, else the unit moved
// where the sender had it and woken, and the main interface redrawn.
void receive_unit_wake(rc::Cpu& c, MpObject self, UnitWakeMessage message);
// (0x00478250, mp_receive_unit_order) Of a unit with hit points left: moved
// where the sender had it, and unless it attacked this turn its bombardment
// of the tile, then its state (by the main screen's command, with the
// command's action) or its move sent on; and the selected unit's wait.
void receive_unit_order(rc::Cpu& c, MpObject self, UnitOrderMessage message);
// (0x0047a670, mp_receive_rebase) The unit loaded into the carrier where
// the list holds both, and the selected unit's wait where the unit is the
// screen player's.
void receive_rebase(rc::Cpu& c, MpObject self, RebaseMessage message);
// (0x0047a440, mp_receive_attack) The unit moved where the sender had it,
// its unknown_230 set, its network flag cleared and its id added to the
// network object's attacks.
void receive_attack(rc::Cpu& c, MpObject self, AttackMessage message);
// (0x00477330, mp_receive_rate_change) The player's luxury or science rate
// moved: lowered by at most what it has, which tax gains; raised to at most
// the government's cap, the other two lowered to keep the ten; then, for the
// screen player with the domestic advisor shown, the slider's sound and the
// advisor redrawn.
void receive_rate_change(rc::Cpu& c, MpObject self, RateChangeMessage message);
// (0x00479be0, mp_receive_city_owner) The governor's settings of the city,
// where the list holds it and its owner is still the message's.
void receive_city_owner(rc::Cpu& c, MpObject self, CityOwnerMessage message);
// (0x00477620, mp_receive_specialist_type) The citizen's worker type set,
// its mood a specialist's for another than the default citizen, the city's
// food and yields recomputed, and the city screen redrawn for the screen
// player's city where it is shown.
void receive_specialist_type(rc::Cpu& c, MpObject self, SpecialistTypeMessage message);
// (0x00478bd0, mp_receive_expression) The other party's expression shown,
// where the diplomacy screen is.
void receive_expression(rc::Cpu& c, MpObject self, ExpressionMessage message);
// (0x00479e00, mp_receive_pillage) The tile's improvements destroyed by the
// unit, where the list holds it.
void receive_pillage(rc::Cpu& c, MpObject self, PillageMessage message);
} // namespace civ3::net

namespace civ3::ui {

// (0x0047a8f0, main_screen_set_debug_unit) The player, the type and the
// experience of the units that the debug mode's command makes, which the
// handler of a received create_unit sets before it makes the unit.
void main_screen_set_debug_unit(rc::Cpu& c, MainScreen self, int32_t player, int32_t type, int32_t experience);
// (0x0051c550, diplomacy_form_set_expression) The other party's leader's
// mood by a received expression: 10 for 2, 50 for 1, else 90.
void diplomacy_form_set_expression(rc::Cpu& c, DiplomacyForm self, int32_t expression);

} // namespace civ3::ui

CIV3_NATIVE(thiscall, civ3::net::receive_preferences, mp_receive_preferences);
CIV3_NATIVE(thiscall, civ3::net::receive_research, mp_receive_research);
CIV3_NATIVE(thiscall, civ3::net::receive_diplomacy, mp_receive_diplomacy);
CIV3_NATIVE(thiscall, civ3::net::receive_palace, mp_receive_palace);
CIV3_NATIVE(thiscall, civ3::net::receive_unit_status, mp_receive_unit_status);
CIV3_NATIVE(thiscall, civ3::net::receive_contacts, mp_receive_contacts);
CIV3_NATIVE(thiscall, civ3::net::receive_abandon_city, mp_receive_abandon_city);
CIV3_NATIVE(thiscall, civ3::net::receive_request_end, mp_receive_request_end);
CIV3_NATIVE(thiscall, civ3::net::receive_run_game, mp_receive_run_game);
CIV3_NATIVE(thiscall, civ3::net::receive_wake_transported, mp_receive_wake_transported);
CIV3_NATIVE(thiscall, civ3::net::receive_check_elimination, mp_receive_check_elimination);
CIV3_NATIVE(thiscall, civ3::net::receive_queue_add, mp_receive_queue_add);
CIV3_NATIVE(thiscall, civ3::net::receive_landmass_rally, mp_receive_landmass_rally);
CIV3_NATIVE(thiscall, civ3::net::receive_unit_set_state, mp_receive_unit_set_state);
CIV3_NATIVE(thiscall, civ3::net::receive_go_to, mp_receive_go_to);
CIV3_NATIVE(thiscall, civ3::net::receive_unit_target, mp_receive_unit_target);
CIV3_NATIVE(thiscall, civ3::net::receive_join, mp_receive_join);
CIV3_NATIVE(thiscall, civ3::net::receive_nuke, mp_receive_nuke);
CIV3_NATIVE(thiscall, civ3::net::receive_air_bombard, mp_receive_air_bombard);
CIV3_NATIVE(thiscall, civ3::net::receive_unit, mp_receive_unit);
CIV3_NATIVE(thiscall, civ3::net::receive_unit_command, mp_receive_unit_command);
CIV3_NATIVE(thiscall, civ3::net::receive_unit_wake, mp_receive_unit_wake);
CIV3_NATIVE(thiscall, civ3::net::receive_unit_order, mp_receive_unit_order);
CIV3_NATIVE(thiscall, civ3::net::receive_rebase, mp_receive_rebase);
CIV3_NATIVE(thiscall, civ3::net::receive_attack, mp_receive_attack);
CIV3_NATIVE(thiscall, civ3::net::receive_rate_change, mp_receive_rate_change);
CIV3_NATIVE(thiscall, civ3::net::receive_city_owner, mp_receive_city_owner);
CIV3_NATIVE(thiscall, civ3::net::receive_specialist_type, mp_receive_specialist_type);
CIV3_NATIVE(thiscall, civ3::net::receive_expression, mp_receive_expression);
CIV3_NATIVE(thiscall, civ3::net::receive_pillage, mp_receive_pillage);
CIV3_NATIVE(thiscall, civ3::ui::diplomacy_form_set_expression, diplomacy_form_set_expression);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_set_debug_unit, main_screen_set_debug_unit);
