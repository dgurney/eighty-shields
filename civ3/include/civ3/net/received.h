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
#include "civ3/net/senders.h"
#include "civ3/ui/diplomacy_form.h"
#include "civ3/ui/main_screen.h"
#include "civ3/guest/view.h"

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

CIV3_GLOBAL(the_mp_abandons, mp_abandons, MpAbandons);

// A city founded by a unit (0x00470ee0, from the founding's command): the
// sender's screen player, the unit, the tile, the city's name and the
// governor's settings of the new city (the sender's capital's, or the
// game's defaults: City::governor, build_never and build_often).
struct FoundCityMessageLayout {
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
static_assert(offsetof(FoundCityMessageLayout, governor) == 0x140);
static_assert(sizeof(FoundCityMessageLayout) == 0x14c);

struct FoundCityMessage : View<FoundCityMessage, FoundCityMessageLayout> {
	using View::View;
	CIV3_FIELDS(head, player, unit, x, y, name, governor, build_never, build_often)
	static constexpr MessageKind kind = MessageKind::build_city;
};

// An airdrop's end (0x0046bf10): the unit, the tile and whether it drops
// its passengers (unit_airdrop_passengers) or lands (unit_land_airdrop).
struct AirdropMessageLayout {
	embed<MessageHead> head;           // 0x00
	int32_t unit;                      // 0x30
	int32_t x;                         // 0x34
	int32_t y;                         // 0x38
	uint8_t passengers;                // 0x3c
	uint8_t pad0[3];
};
static_assert(sizeof(AirdropMessageLayout) == 0x40);

struct AirdropMessage : View<AirdropMessage, AirdropMessageLayout> {
	using View::View;
	CIV3_FIELDS(head, unit, x, y, passengers)
	static constexpr MessageKind kind = MessageKind::airdrop;
};

struct InterceptedMessageLayout {
	embed<MessageHead> head;           // 0x00
	int32_t interceptor;               // 0x30
	int32_t bomber;                    // 0x34
	int32_t x;                         // 0x38
	int32_t y;                         // 0x3c
	uint8_t interceptor_won;           // 0x40
	uint8_t pad0[3];
};
static_assert(sizeof(InterceptedMessageLayout) == 0x44);

struct InterceptedMessage : View<InterceptedMessage, InterceptedMessageLayout> {
	using View::View;
	CIV3_FIELDS(head, interceptor, bomber, x, y, interceptor_won)
	static constexpr MessageKind kind = MessageKind::intercepted;
};

// A city's queue emptied (mp_send_clear_queue, 0x00474e60): the city.
struct ClearQueueMessageLayout {
	embed<MessageHead> head;           // 0x00
	int32_t city;                      // 0x30
};
static_assert(sizeof(ClearQueueMessageLayout) == 0x34);

struct ClearQueueMessage : View<ClearQueueMessage, ClearQueueMessageLayout> {
	using View::View;
	CIV3_FIELDS(head, city)
	static constexpr MessageKind kind = MessageKind::clear_queue;
};

// A choice of the spaceship screen's (mp_send_spaceship_choice,
// 0x00475b30): the city, another whose queue gives the part up and the
// queue's entry and one (0 for its production), the part (an improvement),
// the choice (Choice) and the player.
struct SpaceshipChoiceMessageLayout {
	embed<MessageHead> head;           // 0x00
	int32_t city;                      // 0x30
	int32_t other;                     // 0x34
	int32_t entry;                     // 0x38
	int32_t part;                      // 0x3c
	int32_t choice;                    // 0x40
	int32_t player;                    // 0x44
};
static_assert(sizeof(SpaceshipChoiceMessageLayout) == 0x48);

struct SpaceshipChoiceMessage : View<SpaceshipChoiceMessage, SpaceshipChoiceMessageLayout> {
	using View::View;
	CIV3_FIELDS(head, city, other, entry, part, choice, player)
	static constexpr MessageKind kind = MessageKind::spaceship_choice;
	// The choices, as the handler's jump table (0x0047a418) takes them:
	// the city shown, the part built now, next or last.
	enum Choice : int32_t { show_city, build_now, build_next, build_last };
};

// A city that flips to another player by its culture (0x0046cf40, the
// host's turn of a city): the player and the city.
struct CaptureCityMessageLayout {
	embed<MessageHead> head;           // 0x00
	int32_t player;                    // 0x30
	int32_t city;                      // 0x34
};
static_assert(sizeof(CaptureCityMessageLayout) == 0x38);

struct CaptureCityMessage : View<CaptureCityMessage, CaptureCityMessageLayout> {
	using View::View;
	CIV3_FIELDS(head, player, city)
	static constexpr MessageKind kind = MessageKind::capture_city;
};

// A player's research goals, as the science advisor queues them
// (mp_send_goals, 0x00471790): the player and a copy of its goals'
// ring (Player::research_goals), at 0x34.
struct GoalsMessageLayout {
	embed<MessageHead> head;
	int32_t player;
	uint32_t ring_type; // mp_send_goals writes the original ring vtable word.
	uint8_t changed;
	uint8_t padding[3];
	int32_t start;
	int32_t count;
	int32_t items[256];
};
static_assert(offsetof(GoalsMessageLayout, ring_type) == 0x34);
static_assert(offsetof(GoalsMessageLayout, items) == 0x44);
static_assert(sizeof(GoalsMessageLayout) == 0x444);
struct GoalsMessage : View<GoalsMessage, GoalsMessageLayout> {
	using View::View;
	CIV3_FIELDS(head, player, ring_type, changed, start, count, items)
	static constexpr MessageKind kind = MessageKind::goals;
};

// Two players: an alliance's peace (mp_send_alliance_peace, 0x00476040) and
// the end of their deals (mp_send_end_deals, 0x00473c30).
struct TwoPlayersMessageLayout {
	embed<MessageHead> head;           // 0x00
	int32_t player;                    // 0x30
	int32_t other;                     // 0x34
};
static_assert(sizeof(TwoPlayersMessageLayout) == 0x38);

struct AlliancePeaceMessage : View<AlliancePeaceMessage, TwoPlayersMessageLayout> {
	using View::View;
	CIV3_FIELDS(head, player, other)
	static constexpr MessageKind kind = MessageKind::alliance_peace;
};

// A deal's acceptance on the diplomacy screen (mp_send_accept_deal,
// 0x00472940): the player who accepts.
struct AcceptDealMessageLayout {
	embed<MessageHead> head;           // 0x00
	int32_t player;                    // 0x30
};
static_assert(sizeof(AcceptDealMessageLayout) == 0x34);

struct AcceptDealMessage : View<AcceptDealMessage, AcceptDealMessageLayout> {
	using View::View;
	CIV3_FIELDS(head, player)
	static constexpr MessageKind kind = MessageKind::accept_deal;
};

// A change of the diplomacy screen's table (mp_send_offer, 0x004729c0): the
// player who makes it, the offer's index in that side's list, its kind
// (DiplomacyForm::Category), sub and amount, and the change (Change).
struct OfferMessageLayout {
	embed<MessageHead> head;           // 0x00
	int32_t player;                    // 0x30
	int32_t index;                     // 0x34
	int32_t category;                  // 0x38
	int32_t sub;                       // 0x3c
	int32_t amount;                    // 0x40
	int32_t change;                    // 0x44
};
static_assert(sizeof(OfferMessageLayout) == 0x48);

struct OfferMessage : View<OfferMessage, OfferMessageLayout> {
	using View::View;
	CIV3_FIELDS(head, player, index, category, sub, amount, change)
	static constexpr MessageKind kind = MessageKind::offer;
	// The changes: an offer put on the table, one taken off, or the table
	// cleared.
	enum Change : int32_t { put = 0, withdraw = 1, clear = 2 };
};

// The steps' interval, the host's at its step (0x00476330): the step's
// interval (MpObject::interval), which the handler sets.
struct IntervalMessageLayout {
	embed<MessageHead> head;           // 0x00
	int32_t interval;                  // 0x30
};
static_assert(sizeof(IntervalMessageLayout) == 0x34);

struct IntervalMessage : View<IntervalMessage, IntervalMessageLayout> {
	using View::View;
	CIV3_FIELDS(head, interval)
	static constexpr MessageKind kind = MessageKind::interval;
};

// A person's vote in it (0x00478fe0): the voter, the screen player of its
// machine, and its choice, a candidate or 0 to abstain.
struct UnVoteMessageLayout {
	embed<MessageHead> head;           // 0x00
	int32_t voter;                     // 0x30
	int32_t choice;                    // 0x34
};
static_assert(sizeof(UnVoteMessageLayout) == 0x38);

struct UnVoteMessage : View<UnVoteMessage, UnVoteMessageLayout> {
	using View::View;
	CIV3_FIELDS(head, voter, choice)
	static constexpr MessageKind kind = MessageKind::un_vote;
};

// The kinds that the held messages' switch (0x0046f8b0) handles itself,
// by their senders.

// A city's tile worked or let go (mp_send_work_tile, 0x00471940): the
// city's area's tile and the city.
struct WorkTileMessageLayout {
	embed<MessageHead> head;           // 0x00
	uint8_t pad0[4];                   // 0x30
	int32_t tile;                      // 0x34
	int32_t city;                      // 0x38
};
static_assert(sizeof(WorkTileMessageLayout) == 0x3c);

struct WorkTileMessage : View<WorkTileMessage, WorkTileMessageLayout> {
	using View::View;
	CIV3_FIELDS(head, tile, city)
	static constexpr MessageKind kind = MessageKind::work_tile;
};

// The trespassers bounced (mp_send_bounce_trespassers, 0x00473dd0): the
// player and the other, whose units it bounces.
struct BounceTrespassersMessageLayout {
	embed<MessageHead> head;           // 0x00
	int32_t player;                    // 0x30
	int32_t other;                     // 0x34
};
static_assert(sizeof(BounceTrespassersMessageLayout) == 0x38);

struct BounceTrespassersMessage : View<BounceTrespassersMessage, BounceTrespassersMessageLayout> {
	using View::View;
	CIV3_FIELDS(head, player, other)
	static constexpr MessageKind kind = MessageKind::bounce_trespassers;
};

// A city's order restored (0x0046cf40, DISORDER_REPORT): the city.
struct CityRestoreOrderMessageLayout {
	embed<MessageHead> head;           // 0x00
	int32_t city;                      // 0x30
};
static_assert(sizeof(CityRestoreOrderMessageLayout) == 0x34);

struct CityRestoreOrderMessage : View<CityRestoreOrderMessage, CityRestoreOrderMessageLayout> {
	using View::View;
	CIV3_FIELDS(head, city)
	static constexpr MessageKind kind = MessageKind::city_restore_order;
};

// An improvement sold (mp_send_sell_improvement, 0x004747f0): the city, the
// improvement and city_sell_improvement's flag.
struct SellImprovementMessageLayout {
	embed<MessageHead> head;           // 0x00
	int32_t city;                      // 0x30
	int32_t building;                  // 0x34
	uint8_t set_status;                // 0x38
	uint8_t pad0[3];
};
static_assert(sizeof(SellImprovementMessageLayout) == 0x3c);

struct SellImprovementMessage : View<SellImprovementMessage, SellImprovementMessageLayout> {
	using View::View;
	CIV3_FIELDS(head, city, building, set_status)
	static constexpr MessageKind kind = MessageKind::sell_improvement;
};

// (0x00478e80, mp_receive_preferences) Sets whether the sending player's
// cities build the previous unit again.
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
// its attack_direction set, its network flag cleared and its id added to the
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

// (0x004768c0, mp_receive_battle) Of a unit the list holds and no battle
// holds, where none is fought at either tile and a city there has its flag
// of mp_city_flags: a war with the tile's holder declared first where the
// step needs one and their treaty (bit 4) allows it, then the unit's step
// where it may take it; its move sent on where it has no moves left, and
// then the selected unit's wait.
void receive_battle(rc::Cpu& c, MpObject self, BattleMessage message);
// (0x00476a90, mp_receive_capture) The same of a step that may capture:
// the tile's city flagged where units are there, the holder's war declared
// (none's too) unless their treaty forbids it; a step that only blitz
// limits (8) taken where no battle and no unit is there; a city of another
// captured by the unit, or else the step taken and the unit's moves left
// cut to whole moves.
void receive_capture(rc::Cpu& c, MpObject self, CaptureMessage message);
// (0x004761e0, mp_receive_found_city) The unit's city founded where the
// sender had it, unless the site is blocked (the unit's flag of its sent
// founding, 0x200, cleared then, or where the founding fails), with the
// governor's settings, the AI's choice of its production, the trade net's
// roads, the screen player's notice and the city sent on.
void receive_found_city(rc::Cpu& c, MpObject self, FoundCityMessage message);
// (0x004785c0, mp_receive_air_action) The unit moved where the sender had
// it and its mission carried out; then the selected unit's wait.
void receive_air_action(rc::Cpu& c, MpObject self, AirActionMessage message);
// (0x00478b30, mp_receive_airdrop) The airdrop's end: the passengers
// dropped or the unit landed, where the list holds it.
void receive_airdrop(rc::Cpu& c, MpObject self, AirdropMessage message);
// (0x00478890, mp_receive_defensive_bombard) The bombarder's damage of the
// attacker, and the attacker's unknown_244 cleared, where the list holds
// both.
void receive_defensive_bombard(rc::Cpu& c, MpObject self, DefensiveBombardMessage message);
// (0x00478970, mp_receive_missile_tile) The missile's strike of the tile,
// then the missile gone.
void receive_missile_tile(rc::Cpu& c, MpObject self, MissileTileMessage message);
// (0x004789d0, mp_receive_interception) The air combat of the two, where
// the list holds both.
void receive_interception(rc::Cpu& c, MpObject self, InterceptionMessage message);
// (0x00478a40, mp_receive_intercepted) Its end, by the outcome the sender
// had.
void receive_intercepted(rc::Cpu& c, MpObject self, InterceptedMessage message);
// (0x00479e50, mp_receive_unit_experience) The unit moved where the sender
// had it and promoted; for the screen player's, the promotion's notice and,
// where its art is held and the preferences of its class (0x400) show it,
// the promotion's animation (9) queued, of land and sea units.
void receive_unit_experience(rc::Cpu& c, MpObject self, UnitExperienceMessage message);
// (0x00476d80, mp_receive_production) The city's production set where it
// can build it; then the city screen's list, art and window redrawn where
// it is shown, else the map marked for its redraw.
void receive_production(rc::Cpu& c, MpObject self, ProductionMessage message);
// (0x00477500, mp_receive_queue_set) The change of the city's queue made,
// and the city screen's list changed where the city is the screen
// player's and the screen is shown. The owner is read of a city the list
// no longer holds too, at address 0x28 (0x00477550), as the original does
// (a bug kept: a city lost before the message's step would reach it).
void receive_queue_set(rc::Cpu& c, MpObject self, QueueSetMessage message);
// (0x00478350, mp_receive_city_citizens) Of a city the list holds: a draft
// for no citizen; the other made a specialist of the kind where only it is
// given; the citizen's worker type set where only it is, its mood a
// specialist's for another than the default citizen, and the city's food
// and yields recomputed; or for both, the citizen's tile left, the citizen
// made a specialist, the other's tile left and the citizen's taken
// instead. A citizen the list does not hold is read and written at
// address 0, as the original does.
void receive_city_citizens(rc::Cpu& c, MpObject self, CityCitizensMessage message);
// (0x00478c00, mp_receive_clear_queue) The city's queue emptied.
void receive_clear_queue(rc::Cpu& c, MpObject self, ClearQueueMessage message);
// (0x0047a230, mp_receive_spaceship_choice) The choice of the spaceship
// screen of a city the list holds: for the screen player, the screen
// closed and the city shown; or the part taken out of the other city's
// queue (or its production, which the AI chooses anew where its queue is
// empty) and built in this one now, next or last.
void receive_spaceship_choice(rc::Cpu& c, MpObject self, SpaceshipChoiceMessage message);
// (0x0047a530, mp_receive_capture_city) The city taken by the player as a
// culture flip (player_do_capture_city's converted, not involuntary).
void receive_capture_city(rc::Cpu& c, MpObject self, CaptureCityMessage message);
// (0x00477090, mp_receive_goals) The player's research goals set to the
// message's, then its research the first of them.
void receive_goals(rc::Cpu& c, MpObject self, GoalsMessage message);
// (0x0047a920, mp_goals_message_ring) The message's ring of goals copied
// into `out`, which it returns.
Ring goals_message_ring(rc::Cpu& c, GoalsMessage self, Ring out);
// (0x00479c70, mp_receive_unlock_technology) The tech unlocked for the
// player; for the screen player, the mark of its own sending cleared first.
void receive_unlock_technology(rc::Cpu& c, MpObject self, UnlockTechnologyMessage message);
// (0x0047a640, mp_receive_alliance_peace) The player's peace with the other's
// alliance (player_make_alliance_peace).
void receive_alliance_peace(rc::Cpu& c, MpObject self, AlliancePeaceMessage message);
// (0x0047a4c0, mp_receive_end_deal_item) The item of the player's deal with
// the other ended.
void receive_end_deal_item(rc::Cpu& c, MpObject self, EndDealItemMessage message);
// (0x00478710, mp_receive_end_deals) Each one's deals with the other ended;
// where the diplomacy screen is shown and either is the screen player, the
// screen left and the meeting over.
void receive_end_deals(rc::Cpu& c, MpObject self, EndDealsMessage message);
// (0x00478110, mp_receive_espionage) The mission carried out; then, where
// the espionage screen is to open anew (EspionageState::restart) and the
// screens let it, it opens on the row selected, else it is marked closed.
void receive_espionage(rc::Cpu& c, MpObject self, EspionageMessage message);
// (0x00477c70, mp_receive_accept_deal) The acceptance noted, of the screen
// player (they_have_not_accepted) or the other (we_have_not_accepted): the
// first marks it, the second, where the other side has accepted too,
// completes the deal: sent by the lower of the two players, both marks set
// anew, the message log's word of it, the screen left and the meeting
// over. Then the screen redrawn where it is open.
void receive_accept_deal(rc::Cpu& c, MpObject self, AcceptDealMessage message);
// (0x00477df0, mp_receive_offer) Where the diplomacy screen is open, the
// table's change made, and both marks of the acceptance set anew.
void receive_offer(rc::Cpu& c, MpObject self, OfferMessage message);
// (0x00477e90, mp_receive_deal) The deal applied to both players, each with
// lists of the offers made in its frame (player_apply_trade), which it then
// deletes.
void receive_deal(rc::Cpu& c, MpObject self, DealMessage message);
// (0x004780f0, mp_receive_clear_deal) The diplomacy screen's table cleared,
// where it is open.
void receive_clear_deal(rc::Cpu& c, MpObject self, MessageHead message);
// (0x0056aa40, player_carry_out_espionage) A mission of the agent of a kind
// (1 or 2) set up and carried out, where the city list holds the city.
void player_carry_out_espionage(rc::Cpu& c, Player self, int32_t chance, int32_t city, int32_t unknown_34,
                                int32_t cost, int32_t mission, int32_t agent);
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
void receive_step(rc::Cpu& c, MpObject self, MessageHead message);
// (0x00476840, mp_step_interval_of) The steps' interval: the GAME record's
// mp_base_time with mp_unit_time and mp_city_time of the most units and
// cities a player has (mp_weigh_players), doubled for the turn timer 0 and
// three quarters for 2, doubled, halved in a game of type 2; kept as the
// interval where `set`.
int32_t step_interval_of(rc::Cpu& c, MpObject self, bool set);
// (0x004699d0, mp_take_occupied_cities) Each city on whose tile a player's
// units stand but none of its owner's: taken by the last of them, the
// barbarians' units aside.
void take_occupied_cities(rc::Cpu& c, MpObject self);
// (0x004f5160, mp_world_turn) The world's part of a network game's turn,
// which the host's step runs in a game of type 2: the plague, the climate,
// the resources' upkeep and the culture's leaders; outside a network game
// the history book where its years have come (1000 before the era 2, 500
// from it); the cities' trade connections, the power ranking, the scores'
// averages, the turn counted, the history's record of it, the main
// interface and the map redrawn, the units' art refreshed and the deferred
// deletions flushed.
void world_turn(rc::Cpu& c);
// (0x0046f8b0, mp_handle_message) A held message handed to its kind's
// handler, once its step has come: the handlers of received*.cpp, and the
// kinds the switch handles itself.
void handle_message(rc::Cpu& c, MpObject self, MessageHead message);
// (0x00478fe0, mp_receive_un_election) The election's candidates kept,
// and this machine's person's ballot on a popup of the frame (abstain or a
// candidate in the game, by the leaders' names), whose choice is sent to
// all as its vote (un_vote).
void receive_un_election(rc::Cpu& c, MpObject self, UnElectionMessage message);
// (0x00479370, mp_receive_un_vote) The voter's vote kept; once as many have
// voted as people play, the AIs' votes, the results on a popup of the frame
// (each player in the game's vote), and the winner: the first candidate
// with more votes than half of the players in the game but one, whose
// diplomatic victory ends the game (game_end), and outside a network game
// asks the person on a second popup whether to go back to the menu; else
// the popup form's word that no one won.
void receive_un_vote(rc::Cpu& c, MpObject self, UnVoteMessage message);
} // namespace civ3::net

namespace civ3::ui {

// (0x0047a8f0, main_screen_set_debug_unit) The player, the type and the
// experience of the units that the debug mode's command makes, which the
// handler of a received create_unit sets before it makes the unit.
void main_screen_set_debug_unit(rc::Cpu& c, MainScreen self, int32_t player, int32_t type, int32_t experience);
// (0x0051c550, diplomacy_form_set_expression) The other party's leader's
// mood by a received expression: 10 for 2, 50 for 1, else 90.
void diplomacy_form_set_expression(rc::Cpu& c, DiplomacyForm self, int32_t expression);

// (0x004da000, main_screen_city_founded) A city's founding noticed on the
// map, with its name and today's date, and the map zoomed to it where
// `zoom`.
void main_screen_city_founded(rc::Cpu& c, MainScreen self, City city, bool zoom);

// The diplomacy screen's table in a network game (civ3/ui/diplomacy_network.cpp),
// as the received offers change it. An offer is of a category, a sub (an
// item's index in the category's items, `items`) and an amount.
// (0x0051b730, diplomacy_form_offer_mutual) A mutual offer (a treaty, an
// alliance, an embargo) put on both sides of the table, unless either side
// has it: its item offered by both and counted out of both; for a treaty,
// what can be traded assembled anew.
void diplomacy_form_offer_mutual(rc::Cpu& c, DiplomacyForm self, int32_t category, int32_t sub, int32_t amount,
                                 gaddr<TradableItem> items);
// (0x0051b820, diplomacy_form_offer_one) An offer put on the side of `from`'s
// party, ours for the screen player, unless it has it already.
void diplomacy_form_offer_one(rc::Cpu& c, DiplomacyForm self, int32_t category, int32_t sub, int32_t amount,
                              gaddr<TradableItem> items, int32_t from);
// (0x0051b930, diplomacy_form_withdraw_mutual) A mutual offer taken off: its
// item no longer offered and counted back on both sides; peace (category 0,
// sub 0) ends the two parties' deals instead (mp_send_end_deals); else the
// other side's offers like it and the offer itself, on `from`'s side,
// deleted.
void diplomacy_form_withdraw_mutual(rc::Cpu& c, DiplomacyForm self, int32_t category, int32_t sub, int32_t amount,
                                    gaddr<TradableItem> items, TripleNode offer, int32_t from);
// (0x0051bb60, diplomacy_form_receive_put) A received offer of `from` put on
// the table, then the screen drawn.
void diplomacy_form_receive_put(rc::Cpu& c, DiplomacyForm self, int32_t from, int32_t category, int32_t sub,
                                int32_t amount);
// (0x0051bc80, diplomacy_form_receive_clear) The side of `from`'s party
// cleared: the other side's offers that it has too deleted and counted back,
// its own deleted, its first row reset; then what can be traded assembled,
// the choices of what to say reset and the screen drawn.
void diplomacy_form_receive_clear(rc::Cpu& c, DiplomacyForm self, int32_t from);
// (0x0051c060, diplomacy_form_receive_withdraw) The offer at `index` of the
// side of `from`'s party taken off, where its item is offered: a mutual one
// on both sides, else its item's mark of that side cleared and counted back.
void diplomacy_form_receive_withdraw(rc::Cpu& c, DiplomacyForm self, int32_t from, int32_t category, int32_t sub,
                                     int32_t amount, int32_t index);
// (0x0051c300, diplomacy_form_send_deal) The table sent as the deal
// (mp_send_deal, each side's offers in arrays of the frame) and the other's
// machine told to clear it (mp_send_clear_deal).
void diplomacy_form_send_deal(rc::Cpu& c, DiplomacyForm self);
// (0x0051c6b0, diplomacy_form_clear_deal) The table cleared: the AI's
// proposal over, both sides' offers deleted; a meeting ended, its deals with
// it (sent to the others in a network game); the first rows reset, what can
// be traded assembled and the screen marked drawn.
void diplomacy_form_clear_deal(rc::Cpu& c, DiplomacyForm self);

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
CIV3_NATIVE(thiscall, civ3::net::receive_battle, mp_receive_battle);
CIV3_NATIVE(thiscall, civ3::net::receive_capture, mp_receive_capture);
CIV3_NATIVE(thiscall, civ3::net::receive_found_city, mp_receive_found_city);
CIV3_NATIVE(thiscall, civ3::net::receive_air_action, mp_receive_air_action);
CIV3_NATIVE(thiscall, civ3::net::receive_airdrop, mp_receive_airdrop);
CIV3_NATIVE(thiscall, civ3::net::receive_defensive_bombard, mp_receive_defensive_bombard);
CIV3_NATIVE(thiscall, civ3::net::receive_missile_tile, mp_receive_missile_tile);
CIV3_NATIVE(thiscall, civ3::net::receive_interception, mp_receive_interception);
CIV3_NATIVE(thiscall, civ3::net::receive_intercepted, mp_receive_intercepted);
CIV3_NATIVE(thiscall, civ3::net::receive_unit_experience, mp_receive_unit_experience);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_city_founded, main_screen_city_founded);
CIV3_NATIVE(thiscall, civ3::net::receive_production, mp_receive_production);
CIV3_NATIVE(thiscall, civ3::net::receive_queue_set, mp_receive_queue_set);
CIV3_NATIVE(thiscall, civ3::net::receive_city_citizens, mp_receive_city_citizens);
CIV3_NATIVE(thiscall, civ3::net::receive_clear_queue, mp_receive_clear_queue);
CIV3_NATIVE(thiscall, civ3::net::receive_spaceship_choice, mp_receive_spaceship_choice);
CIV3_NATIVE(thiscall, civ3::net::receive_capture_city, mp_receive_capture_city);
CIV3_NATIVE(thiscall, civ3::net::receive_goals, mp_receive_goals);
CIV3_NATIVE(thiscall, civ3::net::goals_message_ring, mp_goals_message_ring);
CIV3_NATIVE(thiscall, civ3::net::receive_unlock_technology, mp_receive_unlock_technology);
CIV3_NATIVE(thiscall, civ3::net::receive_alliance_peace, mp_receive_alliance_peace);
CIV3_NATIVE(thiscall, civ3::net::receive_end_deal_item, mp_receive_end_deal_item);
CIV3_NATIVE(thiscall, civ3::net::receive_end_deals, mp_receive_end_deals);
CIV3_NATIVE(thiscall, civ3::net::receive_espionage, mp_receive_espionage);
CIV3_NATIVE(thiscall, civ3::net::receive_accept_deal, mp_receive_accept_deal);
CIV3_NATIVE(thiscall, civ3::net::receive_offer, mp_receive_offer);
CIV3_NATIVE(thiscall, civ3::net::receive_deal, mp_receive_deal);
CIV3_NATIVE(thiscall, civ3::net::receive_clear_deal, mp_receive_clear_deal);
CIV3_NATIVE(thiscall, civ3::net::player_carry_out_espionage, player_carry_out_espionage);
CIV3_NATIVE(thiscall, civ3::ui::diplomacy_form_offer_mutual, diplomacy_form_offer_mutual);
CIV3_NATIVE(thiscall, civ3::ui::diplomacy_form_offer_one, diplomacy_form_offer_one);
CIV3_NATIVE(thiscall, civ3::ui::diplomacy_form_withdraw_mutual, diplomacy_form_withdraw_mutual);
CIV3_NATIVE(thiscall, civ3::ui::diplomacy_form_receive_put, diplomacy_form_receive_put);
CIV3_NATIVE(thiscall, civ3::ui::diplomacy_form_receive_clear, diplomacy_form_receive_clear);
CIV3_NATIVE(thiscall, civ3::ui::diplomacy_form_receive_withdraw, diplomacy_form_receive_withdraw);
CIV3_NATIVE(thiscall, civ3::ui::diplomacy_form_send_deal, diplomacy_form_send_deal);
CIV3_NATIVE(thiscall, civ3::ui::diplomacy_form_clear_deal, diplomacy_form_clear_deal);
CIV3_NATIVE(thiscall, civ3::net::receive_step, mp_receive_step);
CIV3_NATIVE(thiscall, civ3::net::step_interval_of, mp_step_interval_of);
CIV3_NATIVE(thiscall, civ3::net::take_occupied_cities, mp_take_occupied_cities);
CIV3_NATIVE(cdecl, civ3::net::world_turn, mp_world_turn);
CIV3_NATIVE(thiscall, civ3::net::handle_message, mp_handle_message);
CIV3_NATIVE(thiscall, civ3::net::receive_un_election, mp_receive_un_election);
CIV3_NATIVE(thiscall, civ3::net::receive_un_vote, mp_receive_un_vote);
