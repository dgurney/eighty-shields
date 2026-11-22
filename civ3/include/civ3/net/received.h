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
#include "civ3/net/messages.h"
#include "civ3/net/mp_object.h"
#include "civ3/ui/diplomacy_form.h"
#include "civ3/ui/main_screen.h"
#include "civ3/view.h"

#include <cstdint>

namespace civ3::net {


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
void receive_unit_order(rc::Cpu& c, MpObject self, BombardTileMessage message);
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
