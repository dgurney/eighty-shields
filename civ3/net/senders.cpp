// The network game's senders (civ3/include/civ3/net/senders.h).

#include "civ3/game/unit_state.h"
#include "civ3/net/state.h"
#include "civ3/raw.h"
#include "civ3/text.h"
#include "civ3/game/city.h"
#include "civ3/engine/snippets.h"
#include "civ3/game/clamp.h"
#include "civ3/net/layer_globals.h"
#include "civ3/globals.h"
#include "civ3/net/multiplayer.h"
#include "civ3/net/source_literals.h"
#include "civ3/source_literals.h"
#include "civ3/exe_names.h"

namespace {
namespace source_literals {

CIV3_STRING(str_faction_upkeep, "Faction Upkeep -- m_iTurnSlice == %d, GetTurnSlicesBetweenFactionUpkeep() == %d, Turn for upkeep == %d\n");

} // namespace source_literals
} // namespace

#include "civ3/net/senders.h"
#include "civ3/net/layer.h"

#include "civ3/crt/format.h"
#include "civ3/crt/runtime.h"
#include "civ3/game/biq/game_rules.h"
#include "civ3/game/biq/government.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/game.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/prefs.h"
#include "civ3/game/save.h"
#include "civ3/game/scenario.h"
#include "civ3/game/tile.h"
#include "civ3/game/unit.h"
#include "civ3/net/mp_queries.h"
#include "civ3/net/mp_screens.h"
#include "civ3/ui/main_screen.h"
#include "civ3/ui/popup.h"
#include "civ3/ui/game_popup.h"
#include "platform/file.h"
#include "platform/process.h"
#include "civ3/net/mp_player.h"
#include "civ3/net/poll.h"
#include "platform/timer.h"
#include "civ3/engine/state.h"
#include "civ3/game/state.h"
#include "civ3/ui/state.h"

namespace civ3::net {

namespace {

// `n` dwords copied from `from` to `to`.
void copy_dwords(int32_t* to, const int32_t* from, uint32_t n) {
	const uint8_t* source = civ3::raw_bytes(from);
	uint8_t* destination = civ3::raw_bytes(to);
	for (uint32_t k = 0; k < n; ++k)
		civ3::store<uint32_t>(destination + 4 * k, civ3::load<uint32_t>(source + 4 * k));
}

// The unit with id `unit` and its tile into a message whose fields `unit`,
// `x` and `y` follow one another.
template <class M> void unit_and_tile(M* message, int32_t unit) {
	Unit* u = civ3::find_unit(civ3::game_state, unit);
	message->unit = unit;
	message->x = u->x;
	message->y = u->y;
}

// The units of a unit's tile fortified or woken: where the list holds the
// unit (its slot not the item base alone, 0x004743f4), its id and tile.
template <class M> void tile_units(MpObject* self, int32_t unit) {
	IdList* units = &the_unit_list();
	if (!units->slots || unit < 0 || unit > units->last) return;
	// Null or the item base alone, the object at 0.
	if (!units->slots[unit].object_address()) return;
	M message_storage{};
	M* message = make_message<M>(message_storage);
	unit_and_tile(message, unit);
	send(self, message);
}

} // namespace

} // namespace civ3::net

void civ3::MpObject::request_end() {
	MpObject* self = this;
	constexpr uint32_t size = net::head_size;
	net::MessageHead message_storage{};
	net::MessageHead* message = &message_storage;
	message->MessageHead::make(net::MessageKind::request_end, size, 0u, int32_t{net::to_all});
	send_to_all(self, message);
}

void civ3::MpObject::send_hurry(int32_t city, int32_t reason) {
	MpObject* self = this;
	net::HurryMessage message_storage{};
	net::HurryMessage* message = make_message<net::HurryMessage>(message_storage);
	message->city = city;
	message->player = civ3::the_main_screen().screen_player;
	message->reason = reason;
	send_to_all(self, &message->head);
}

void civ3::MpObject::send_unit_name(int32_t unit, const char* name) {
	MpObject* self = this;
	net::UnitNameMessage message_storage{};
	net::UnitNameMessage* message = make_message<net::UnitNameMessage>(message_storage);
	message->unit = unit;
	// The rename's field takes 0x38 characters (main_screen_reports.cpp).
	message->name.assign(name);
	send_to_all(self, &message->head);
}

void civ3::MpObject::send_clear_deal(int32_t player) {
	constexpr uint32_t size = net::head_size;
	net::MessageHead message_storage{};
	net::MessageHead* message = &message_storage;
	message->MessageHead::make(net::MessageKind::clear_deal, size, 0u, int32_t{net::to_all});
	civ3::net::message_send(static_cast<int32_t>(static_cast<uint32_t>(mp_player::machine_of(player))), message, static_cast<uint32_t>(net::guaranteed));
	message->MessageHead::make(net::MessageKind::clear_deal, size, 0u, int32_t{net::to_all});
	civ3::net::message_send(static_cast<int32_t>(static_cast<uint32_t>(net::to_self)), message, static_cast<uint32_t>(net::guaranteed));
}

void civ3::MpObject::unit_wake(Unit* unit) {
	MpObject* self = this;
	if (!net::may_act(self)) return;
	net::UnitWakeMessage message_storage{};
	net::UnitWakeMessage* message = make_message<net::UnitWakeMessage>(message_storage);
	message->owner = unit->owner;
	message->unit = unit->id;
	message->x = unit->x;
	message->y = unit->y;
	send(self, message);
}

void civ3::MpObject::send_goto(Unit* unit, int32_t x, int32_t y) {
	MpObject* self = this;
	if (!net::may_act(self) || !unit) return;
	net::GoToMessage message_storage{};
	net::GoToMessage* message = make_message<net::GoToMessage>(message_storage);
	message->player = civ3::screen_player();
	message->unit = unit->id;
	message->goto_x = x;
	message->goto_y = y;
	message->x = unit->x;
	message->y = unit->y;
	send(self, message);
}

void civ3::MpObject::send_teleport(Unit* unit, Unit* by, int32_t x, int32_t y) {
	MpObject* self = this;
	if (!net::may_act(self) || !unit) return;
	net::TeleportMessage message_storage{};
	net::TeleportMessage* message = make_message<net::TeleportMessage>(message_storage);
	message->player = civ3::screen_player();
	message->unit = unit->id;
	message->x = x;
	message->y = y;
	message->by = by ? by->id : -1;
	send(self, message);
}

void civ3::MpObject::send_rate_change(int32_t change, uint8_t science) {
	MpObject* self = this;
	net::RateChangeMessage message_storage{};
	net::RateChangeMessage* message = make_message<net::RateChangeMessage>(message_storage);
	message->player = civ3::screen_player();
	message->change = change;
	message->science = science;
	send(self, message);
}

void civ3::MpObject::send_queue_set(City* city, int32_t type, int32_t id, int32_t row, int32_t add, int32_t selected) {
	MpObject* self = this;
	net::QueueSetMessage message_storage{};
	net::QueueSetMessage* message = make_message<net::QueueSetMessage>(message_storage);
	message->owner = city->owner;
	message->city = city->id;
	message->type = type;
	message->id = id;
	message->row = row;
	message->add = add;
	message->selected = selected;
	send(self, message);
}

void civ3::MpObject::send_city_name(City* city, const char* name) {
	MpObject* self = this;
	net::CityNameMessage message_storage{};
	net::CityNameMessage* message = make_message<net::CityNameMessage>(message_storage);
	message->city = city->id;
	// A city's name, or the rename's field of 0x17 characters.
	message->name.assign(name);
	send(self, message);
}

void civ3::MpObject::unit_set_state(int32_t unit, int32_t state) {
	MpObject* self = this;
	if (!net::may_act(self)) return;
	net::UnitSetStateMessage message_storage{};
	net::UnitSetStateMessage* message = make_message<net::UnitSetStateMessage>(message_storage);
	message->unit = unit;
	message->state = state;
	message->player = civ3::screen_player();
	send(self, message);
}

void civ3::MpObject::send_specialist_type(int32_t citizen, int32_t city, int32_t type) {
	MpObject* self = this;
	net::SpecialistTypeMessage message_storage{};
	net::SpecialistTypeMessage* message = make_message<net::SpecialistTypeMessage>(message_storage);
	message->citizen = citizen;
	message->city = city;
	message->worker_type = type;
	send(self, message);
}

void civ3::MpObject::send_end_audience(int32_t player, bool here) {
	constexpr uint32_t size = sizeof(net::EndAudienceMessage);
	net::EndAudienceMessage message_storage{};
	net::EndAudienceMessage* message = make_message<net::EndAudienceMessage>(message_storage);
	message->player = player;
	civ3::net::message_send(static_cast<int32_t>(static_cast<uint32_t>(mp_player::machine_of(player))), reinterpret_cast<civ3::net::MessageHead*>(message), static_cast<uint32_t>(net::guaranteed));
	if (!here) return;
	message->head.MessageHead::make(net::EndAudienceMessage::kind, size, 0u, int32_t{net::to_all});
	message->player = player;
	civ3::net::message_send(static_cast<int32_t>(static_cast<uint32_t>(net::to_self)), reinterpret_cast<civ3::net::MessageHead*>(message), static_cast<uint32_t>(net::guaranteed));
}

void civ3::MpObject::send_espionage(int32_t chance, int32_t city, int32_t unknown_3c, int32_t cost, int32_t mission, int32_t spy_kind) {
	MpObject* self = this;
	net::EspionageMessage message_storage{};
	net::EspionageMessage* message = make_message<net::EspionageMessage>(message_storage);
	message->player = civ3::screen_player();
	message->chance = chance;
	message->city = city;
	message->unknown_3c = unknown_3c;
	message->cost = cost;
	message->mission = mission;
	message->spy_kind = spy_kind;
	send(self, message);
}

void civ3::MpObject::send_unit_target(int32_t unit, int32_t x, int32_t y, int32_t target) {
	MpObject* self = this;
	if (!net::may_act(self)) return;
	Unit* u = civ3::find_unit(civ3::game_state, unit);
	const int32_t uy = u->y, ux = u->x;
	net::UnitTargetMessage message_storage{};
	net::UnitTargetMessage* message = make_message<net::UnitTargetMessage>(message_storage);
	message->unit = unit;
	message->target_x = x;
	message->target_y = y;
	message->mode = target;
	message->x = ux;
	message->y = uy;
	send(self, message);
}

void civ3::MpObject::start_revolution(int32_t player) {
	MpObject* self = this;
	net::StartRevolutionMessage message_storage{};
	net::StartRevolutionMessage* message = make_message<net::StartRevolutionMessage>(message_storage);
	message->player = player;
	send(self, message);
}

void civ3::MpObject::send_city_citizens(int32_t city, int32_t specialist, int32_t citizen, int32_t worker, uint8_t flag) {
	MpObject* self = this;
	net::CityCitizensMessage message_storage{};
	net::CityCitizensMessage* message = make_message<net::CityCitizensMessage>(message_storage);
	message->city = city;
	message->specialist = specialist;
	message->citizen = citizen;
	message->worker = worker;
	message->flag = flag;
	send(self, message);
}

void civ3::MpObject::send_upgrade_all(int32_t player, int32_t unit_type) {
	MpObject* self = this;
	net::UpgradeAllMessage message_storage{};
	net::UpgradeAllMessage* message = make_message<net::UpgradeAllMessage>(message_storage);
	message->player = player;
	message->unit_type = unit_type;
	send(self, message);
}

void civ3::MpObject::send_mobilization(int32_t player, int32_t mobilized) {
	MpObject* self = this;
	net::MobilizationMessage message_storage{};
	net::MobilizationMessage* message = make_message<net::MobilizationMessage>(message_storage);
	message->player = player;
	message->mobilized = mobilized;
	send(self, message);
}

void civ3::MpObject::send_leave_group(int32_t unit) {
	MpObject* self = this;
	Unit* u = civ3::find_unit(civ3::game_state, unit);
	const int32_t uy = u->y, ux = u->x;
	net::LeaveGroupMessage message_storage{};
	net::LeaveGroupMessage* message = make_message<net::LeaveGroupMessage>(message_storage);
	message->unit = unit;
	message->x = ux;
	message->y = uy;
	send(self, message);
}

void civ3::MpObject::send_governor(int32_t city, int32_t player, const int32_t* general, const int32_t* production) {
	MpObject* self = this;
	net::GovernorMessage message_storage{};
	net::GovernorMessage* message = make_message<net::GovernorMessage>(message_storage);
	message->city = city;
	message->player = player;
	net::copy_dwords(message->general, general, std::size(message->general));
	net::copy_dwords(message->production, production, std::size(message->production));
	send(self, message);
}

void civ3::MpObject::send_relation(int32_t from, int32_t to, int32_t which, int32_t value) {
	MpObject* self = this;
	net::RelationMessage message_storage{};
	net::RelationMessage* message = make_message<net::RelationMessage>(message_storage);
	message->from = from;
	message->to = to;
	message->which = which;
	message->value = value;
	send(self, message);
}

void civ3::MpObject::send_end_deals(int32_t player, int32_t other) {
	MpObject* self = this;
	net::EndDealsMessage message_storage{};
	net::EndDealsMessage* message = make_message<net::EndDealsMessage>(message_storage);
	message->player = player;
	message->other = other;
	send(self, message);
}

void civ3::MpObject::send_war(int32_t player, int32_t other) {
	MpObject* self = this;
	net::WarMessage message_storage{};
	net::WarMessage* message = make_message<net::WarMessage>(message_storage);
	message->player = player;
	message->other = other;
	send(self, message);
}

void civ3::MpObject::send_create_unit(int32_t owner, int32_t type, int32_t experience, int32_t x, int32_t y) {
	MpObject* self = this;
	net::CreateUnitMessage message_storage{};
	net::CreateUnitMessage* message = make_message<net::CreateUnitMessage>(message_storage);
	message->x = x;
	message->y = y;
	message->player = owner;
	message->type = type;
	message->experience = experience;
	send(self, message);
}

void civ3::MpObject::send_unit_action(int32_t unit, int32_t unknown_34, int32_t other, uint8_t flag, int32_t action, int32_t x, int32_t y, uint8_t flag_b, int32_t target) {
	MpObject* self = this;
	net::UnitActionMessage message_storage{};
	net::UnitActionMessage* message = make_message<net::UnitActionMessage>(message_storage);
	message->unit = unit;
	message->unknown_34 = unknown_34;
	message->other = other;
	message->action = action;
	message->flag = flag;
	message->x = x;
	message->y = y;
	message->flag_b = flag_b;
	message->target = target;
	send(self, message);
}

void civ3::MpObject::send_step_delay(int32_t player) {
	MpObject* self = this;
	net::StepDelayMessage message_storage{};
	net::StepDelayMessage* message = make_message<net::StepDelayMessage>(message_storage);
	message->player = player;
	send(self, message);
}

void civ3::MpObject::send_fortify_all(int32_t unit) {
	MpObject* self = this;
	net::tile_units<net::FortifyAllMessage>(self, unit);
}

void civ3::MpObject::send_wake_all(int32_t unit) {
	MpObject* self = this;
	net::tile_units<net::WakeAllMessage>(self, unit);
}

void civ3::MpObject::send_city_rally(int32_t city, int32_t x, int32_t y) {
	MpObject* self = this;
	net::CityRallyMessage message_storage{};
	net::CityRallyMessage* message = make_message<net::CityRallyMessage>(message_storage);
	message->city = city;
	message->x = x;
	message->y = y;
	send(self, message);
}

void civ3::MpObject::send_defensive_bombard(int32_t bombarder, int32_t attacker) {
	MpObject* self = this;
	net::DefensiveBombardMessage message_storage{};
	net::DefensiveBombardMessage* message = make_message<net::DefensiveBombardMessage>(message_storage);
	message->bombarder = bombarder;
	message->attacker = attacker;
	send(self, message);
}

void civ3::MpObject::send_nuke(int32_t unit, int32_t x, int32_t y, int32_t sdi, const int32_t* victims, int32_t roll) {
	MpObject* self = this;
	net::NukeMessage message_storage{};
	net::NukeMessage* message = make_message<net::NukeMessage>(message_storage);
	message->unit = unit;
	message->x = x;
	message->y = y;
	message->sdi = sdi;
	message->intercepted = roll;
	net::copy_dwords(reinterpret_cast<int32_t*>(&message->victims), victims, sizeof(net::NukeMessage::victims) / 4);
	send(self, message);
}

void civ3::MpObject::send_missile_tile(int32_t unit, int32_t x, int32_t y) {
	MpObject* self = this;
	net::MissileTileMessage message_storage{};
	net::MissileTileMessage* message = make_message<net::MissileTileMessage>(message_storage);
	message->unit = unit;
	message->x = x;
	message->y = y;
	send(self, message);
}

void civ3::MpObject::send_missile_bombard(int32_t unit, int32_t direction) {
	MpObject* self = this;
	net::MissileBombardMessage message_storage{};
	net::MissileBombardMessage* message = make_message<net::MissileBombardMessage>(message_storage);
	message->unit = unit;
	message->direction = direction;
	send(self, message);
}

void civ3::MpObject::send_interception(int32_t interceptor, int32_t unit, int32_t x, int32_t y) {
	MpObject* self = this;
	net::InterceptionMessage message_storage{};
	net::InterceptionMessage* message = make_message<net::InterceptionMessage>(message_storage);
	message->interceptor = interceptor;
	message->unit = unit;
	message->x = x;
	message->y = y;
	send(self, message);
}

void civ3::MpObject::send_air_bombard(int32_t unit, int32_t x, int32_t y, int32_t direction) {
	MpObject* self = this;
	net::AirBombardMessage message_storage{};
	net::AirBombardMessage* message = make_message<net::AirBombardMessage>(message_storage);
	message->unit = unit;
	message->x = x;
	message->y = y;
	message->direction = direction;
	send(self, message);
}

void civ3::MpObject::send_expression(int32_t player, int32_t other, int32_t expression) {
	net::ExpressionMessage message_storage{};
	net::ExpressionMessage* message = make_message<net::ExpressionMessage>(message_storage);
	message->player = player;
	message->other = other;
	message->expression = expression;
	civ3::net::message_send(static_cast<int32_t>(static_cast<uint32_t>(mp_player::machine_of(other))), reinterpret_cast<civ3::net::MessageHead*>(message), static_cast<uint32_t>(net::guaranteed));
}

void civ3::MpObject::send_preferences(int32_t player, uint8_t checked) {
	MpObject* self = this;
	net::PreferencesMessage message_storage{};
	net::PreferencesMessage* message = make_message<net::PreferencesMessage>(message_storage);
	message->player = player;
	message->set = checked;
	send(self, message);
}

void civ3::MpObject::send_wake_transported(int32_t unit) {
	MpObject* self = this;
	net::WakeTransportedMessage message_storage{};
	net::WakeTransportedMessage* message = make_message<net::WakeTransportedMessage>(message_storage);
	message->transport = unit;
	send(self, message);
}

void civ3::MpObject::send_research(int32_t bulbs) {
	MpObject* self = this;
	net::ResearchMessage message_storage{};
	net::ResearchMessage* message = make_message<net::ResearchMessage>(message_storage);
	message->player = civ3::screen_player();
	message->bulbs = bulbs;
	send(self, message);
}

void civ3::MpObject::send_check_elimination(int32_t player) {
	MpObject* self = this;
	const uint32_t id = static_cast<uint32_t>(civ3::player(civ3::game_state, player)->id);
	if (!(the_game().player_bits & 1u << (id & 0x1f))) return;
	net::CheckEliminationMessage message_storage{};
	net::CheckEliminationMessage* message = make_message<net::CheckEliminationMessage>(message_storage);
	message->player = player;
	send(self, message);
}

void civ3::MpObject::send_diplomacy(int32_t player, int32_t other, int32_t bits, uint8_t clear) {
	MpObject* self = this;
	net::DiplomacyMessage message_storage{};
	net::DiplomacyMessage* message = make_message<net::DiplomacyMessage>(message_storage);
	message->player = player;
	message->other = other;
	message->bits = bits;
	message->clear = clear;
	send(self, message);
}

void civ3::MpObject::send_pillage(int32_t unit, uint8_t bombard, int32_t x, int32_t y, int32_t territory) {
	MpObject* self = this;
	net::PillageMessage message_storage{};
	net::PillageMessage* message = make_message<net::PillageMessage>(message_storage);
	message->bombard = bombard;
	message->x = x;
	message->y = y;
	message->player = territory;
	message->unit = unit;
	send(self, message);
}

void civ3::MpObject::send_unit_experience(int32_t unit, int32_t experience) {
	MpObject* self = this;
	Unit* u = civ3::find_unit(civ3::game_state, unit);
	const int32_t uy = u->y, ux = u->x;
	net::UnitExperienceMessage message_storage{};
	net::UnitExperienceMessage* message = make_message<net::UnitExperienceMessage>(message_storage);
	message->unit = unit;
	message->experience = experience;
	message->x = ux;
	message->y = uy;
	send(self, message);
}

void civ3::MpObject::send_unit_status(int32_t unit, int32_t flag) {
	MpObject* self = this;
	net::UnitStatusMessage message_storage{};
	net::UnitStatusMessage* message = make_message<net::UnitStatusMessage>(message_storage);
	message->unit = unit;
	message->bits = flag;
	send(self, message);
}

void civ3::MpObject::send_attack(int32_t unit, int32_t x, int32_t y, int32_t attack_direction) {
	MpObject* self = this;
	net::AttackMessage message_storage{};
	net::AttackMessage* message = make_message<net::AttackMessage>(message_storage);
	message->unit = unit;
	message->x = x;
	message->y = y;
	message->attack_direction = attack_direction;
	send(self, message);
}

void civ3::MpObject::send_end_deal_item(int32_t player, int32_t other, int32_t item_kind, int32_t id, int32_t amount) {
	MpObject* self = this;
	net::EndDealItemMessage message_storage{};
	net::EndDealItemMessage* message = make_message<net::EndDealItemMessage>(message_storage);
	message->player = player;
	message->other = other;
	message->item_kind = item_kind;
	message->id = id;
	message->amount = amount;
	send(self, message);
}

void civ3::MpObject::send_drop_player(int32_t player) {
	MpObject* self = this;
	// The step 97 on, modulo 100 as idiv takes it: below 0 for a step whose
	// sum wraps (0x00475e01).
	const int32_t at = static_cast<int32_t>(static_cast<uint32_t>(self->step) + 0x61) % 100;
	self->go_replied_at[player + at * 9] = platform::timer::milliseconds();
	net::SlotJoinedMessage message_storage{};
	net::SlotJoinedMessage* message = make_message<net::SlotJoinedMessage>(message_storage);
	message->slot = player;
	send(self, message);
}

void civ3::MpObject::send_landmass_rally(int32_t city, int32_t x, int32_t y) {
	MpObject* self = this;
	net::LandmassRallyMessage message_storage{};
	net::LandmassRallyMessage* message = make_message<net::LandmassRallyMessage>(message_storage);
	message->city = city;
	message->x = x;
	message->y = y;
	send(self, message);
}

void civ3::MpObject::send_rebase(int32_t unit, int32_t carrier) {
	MpObject* self = this;
	net::RebaseMessage message_storage{};
	net::RebaseMessage* message = make_message<net::RebaseMessage>(message_storage);
	message->unit = unit;
	message->carrier = carrier;
	send(self, message);
}

namespace civ3::net {

template <class M> M* made(M* m) {
	m->head.MessageHead::make(M::kind, static_cast<uint32_t>(sizeof(M)), 0u, int32_t{to_all});
	return m;
}

} // namespace civ3::net

civ3::net::BombardTileMessage* civ3::net::BombardTileMessage::make(int32_t unit, int32_t x, int32_t y, uint8_t shown, int32_t from_x, int32_t from_y) {
	BombardTileMessage* m = this;
	made(m);
	m->unit = unit;
	m->target_x = x;
	m->target_y = y;
	m->by_command = shown;
	m->x = from_x;
	m->y = from_y;
	return m;
}

civ3::net::GovernmentMessage* civ3::net::GovernmentMessage::make(int32_t player, int32_t government) {
	GovernmentMessage* m = this;
	made(m);
	m->player = player;
	m->government = government;
	return m;
}

civ3::net::UnitActionMessage* civ3::net::UnitActionMessage::make(int32_t unit, int32_t unknown_34, int32_t other, uint8_t flag, int32_t action, int32_t x, int32_t y, uint8_t flag_b, int32_t target) {
	UnitActionMessage* m = this;
	made(m);
	m->unit = unit;
	m->unknown_34 = unknown_34;
	m->other = other;
	m->flag = flag;
	m->action = action;
	m->x = x;
	m->y = y;
	m->flag_b = flag_b;
	m->target = target;
	return m;
}

civ3::net::DespawnMessage* civ3::net::DespawnMessage::make(int32_t unit, int32_t killer, uint8_t count_loss, uint8_t lose_aircraft_passengers, uint8_t keep_landmass, uint8_t keep_landmass_too) {
	DespawnMessage* m = this;
	made(m);
	m->unit = unit;
	m->player = killer;
	m->count_loss = count_loss;
	m->lose_aircraft_passengers = lose_aircraft_passengers;
	m->keep_landmass = keep_landmass;
	m->keep_landmass_too = keep_landmass_too;
	return m;
}

civ3::net::CaptureMessage* civ3::net::CaptureMessage::make(int32_t player, int32_t unit, int32_t direction, int32_t x, int32_t y) {
	CaptureMessage* m = this;
	made(m);
	m->player = player;
	m->unit = unit;
	m->direction = direction;
	m->x = x;
	m->y = y;
	return m;
}

namespace civ3::net {

bool speaks_for(int32_t player) {
	if (player == civ3::screen_player()) return true;
	if (!civ3::net::is_multiplayer_host()) return false;
	const uint32_t id = static_cast<uint32_t>(civ3::player(civ3::game_state, player)->id);
	return !(the_game().human_players & 1u << (id & 0x1f));
}

} // namespace civ3::net

void civ3::MpObject::despawn(int32_t unit, int32_t killer, uint8_t count_loss, uint8_t lose_aircraft_passengers, uint8_t keep_landmass, uint8_t keep_landmass_too) {
	MpObject* self = this;
	IdList* units = &the_unit_list();
	if (!units->slots || unit < 0 || unit > units->last) return;
	// Null or the item base alone, the object at 0.
	Unit* u(static_cast<Unit*>(units->slots[unit].object_address()));
	if (!u) return;
	if (!net::speaks_for(u->owner)) return;
	net::DespawnMessage message_storage{};
	net::DespawnMessage* message = make_message<net::DespawnMessage>(message_storage);
	message->unit = unit;
	message->player = killer;
	message->count_loss = count_loss;
	message->lose_aircraft_passengers = lose_aircraft_passengers;
	message->keep_landmass = keep_landmass;
	message->keep_landmass_too = keep_landmass_too;
	send(self, message);
}

void civ3::MpObject::unlock_technology(int32_t player, int32_t tech, uint8_t researched, uint8_t silent, uint8_t era_check) {
	MpObject* self = this;
	if (!net::speaks_for(player)) return;
	net::mp_tech_flags()[tech] = 1;
	net::UnlockTechnologyMessage message_storage{};
	net::UnlockTechnologyMessage* message = make_message<net::UnlockTechnologyMessage>(message_storage);
	message->player = player;
	message->tech = tech;
	message->flags[0] = researched;
	message->flags[1] = silent;
	message->flags[2] = era_check;
	send(self, message);
}

void civ3::MpObject::send_abandon_city(int32_t city, int32_t player, int32_t delay) {
	MpObject* self = this;
	constexpr uint32_t size = sizeof(net::AbandonCityMessage);
	// The allocation is unchecked: the head's due step is written whatever
	// it gave (0x0047431d).
	net::AbandonCityMessage* message = static_cast<net::AbandonCityMessage*>(crt::operator_new(size));
	if (message) {
		message->head.MessageHead::make(net::AbandonCityMessage::kind, size, 0u, int32_t{net::to_all});
		message->city = city;
		message->player = player;
	}
	message->head.due_step = static_cast<uint32_t>(self->step) + 2 + static_cast<uint32_t>(delay);
	if (self->started() || sent_before_start(message->head.kind))
		civ3::net::message_send(static_cast<int32_t>(static_cast<uint32_t>(net::to_all)), reinterpret_cast<civ3::net::MessageHead*>(message), static_cast<uint32_t>(net::guaranteed));
	crt::operator_delete(message);
}

void civ3::MpObject::send_pause(int32_t player) {
	MpObject* self = this;
	Game* game = &the_game();
	int32_t people = 0;
	for (uint32_t k = 0; k < Player::count; ++k) {
		const uint32_t bit = 1u << (static_cast<uint32_t>(civ3::player(civ3::game_state, k)->id) & 0x1f);
		if ((game->player_bits & bit) && (game->human_players & bit)) ++people;
	}
	const auto left = [&]() -> auto& { return self->pauses[civ3::player(civ3::game_state, player)->era]; };
	if (!self->paused && player != -1) {
		if (left() < 1) return;
		if (people > 1) left() -= 1;
	}
	const int32_t pauses_left = player == -1 ? 0 : left();
	net::PauseMessage message_storage{};
	net::PauseMessage* message = make_message<net::PauseMessage>(message_storage);
	message->player = player;
	message->pauses_left = pauses_left;
	send(self, message);
}

namespace civ3::net {

namespace {

// The governor's settings a new city of the screen player's starts with
// (cities::set_default_governor's): its capital's where the preferences
// say so and it has one, else the setup's.
template <class M> void set_governor(M* message) {
	City* capital = (the_game().preferences & Game::capital_governor)
	                         ? find_city(&the_city_list(), civ3::player(civ3::game_state, civ3::screen_player())->capital)
	                         : nullptr;
	if (capital) {
		message->governor = capital->get_governor();
		message->build_never = capital->get_build_never();
		message->build_often = capital->get_build_often();
	} else {
		NewGame* setup = &the_new_game();
		message->governor = setup->governor;
		message->build_never = setup->governor_never;
		message->build_often = setup->governor_often;
	}
}

// The territory of the unit's tile (Tile::get_territory_slot, in al), called
// with `depth` bytes of the frame kept.
int32_t territory_under(Unit* unit) {
	Map* map = &the_map();
	const int32_t index = static_cast<int32_t>((static_cast<uint32_t>((map->width >> 1) * unit->y) + ((static_cast<uint32_t>(unit->x) & 0xffff) >> 1)) & 0xffff);
	return static_cast<uint8_t>(map->tile(civ3::game_state, index)->get_territory());
}

} // namespace

} // namespace civ3::net

void civ3::MpObject::send_build_city(Unit* unit) {
	MpObject* self = this;
	// Build city's action (UnitType::actions' third word's second bit,
	// units::can_perform_command's 0x20000002), which the original reads
	// from the type itself (0x00470f3d).
	constexpr uint32_t build_city_bit = 1u << 1;
	net::BuildCityMessage message_storage{};
	net::BuildCityMessage* message = make_message<net::BuildCityMessage>(message_storage);
	message->player = civ3::screen_player();
	if (!net::may_act(self) || !unit) return;
	if (!(the_scenario().unit_types[unit->type].actions[2] & build_city_bit)) return;
	if (net::unit_needs_war(unit, net::territory_under(unit), false) &&
	    !unit->confirm_war(civ3::game_state, net::territory_under(unit), true))
		return;
	if (unit->status & Unit::founding_sent) return;
	if (!the_main_screen().ask_city_name()) return;
	message->name.assign(snippet_state::entered_text()[0].view());
	message->unit = unit->id;
	message->x = unit->x;
	message->y = unit->y;
	prefs::read_setup(civ3::game_state, 0);
	net::set_governor(message);
	unit->status |= Unit::founding_sent;
	message->head.due_step = static_cast<uint32_t>(self->step) + 2;
	send(self, message);
}

void civ3::MpObject::un_election() {
	MpObject* self = this;
	// The original's frame (0x0046e3c0, 0x27f8 below its entry's esp): the
	// message 0x38 above its bottom and the popup at its top.
	// The wonder that makes its owner a candidate (BuildingCharacteristics'
	// 0x2000, the United Nations, as victory.cpp's election takes it) and
	// the terrain of a lake, which counts as land.
	constexpr uint32_t united_nations_flag = 0x2000;
	constexpr int32_t lake = 0xb;
	// The owners' citizens and land, two arrays of 32 one after the other on
	// the original's frame (0x38 and 0xb8): an owner past the 32 players,
	// which the game never has, counts past its array where the original's
	// does, an owner's citizens from 32 on in the land, and past both into
	// what the popup's constructor writes over.
	int32_t counts[0x20 + 0x100] = {};
	int32_t* const people = counts;
	int32_t* const land = counts + 0x20;
	uint32_t total_land = 0, total_people = 0;
	Map* map = &the_map();
	for (uint32_t i = 0; i < map->tile_count; ++i) {
		Tile* t = map->tile(civ3::game_state, static_cast<int32_t>(i));
		if (static_cast<uint8_t>(t->is_water()) &&
		    static_cast<int32_t>(t->terrain_type()) != lake)
			continue;
		++land[t->get_territory()];
		++total_land;
	}
	IdList* cities = &the_city_list();
	for (int32_t id = 0; id <= cities->last; ++id) {
		City* city{static_cast<City*>(cities->object(id))};
		if (!city) continue;
		const int32_t citizens = city->population.size;
		people[city->owner] = static_cast<int32_t>(static_cast<uint32_t>(people[city->owner]) + static_cast<uint32_t>(citizens));
		total_people += static_cast<uint32_t>(citizens);
	}
	const auto in_game = [&](int32_t p) {
		return (the_game().player_bits & (1u << (static_cast<uint32_t>(civ3::player(civ3::game_state, p)->id) & 0x1f))) != 0;
	};
	const auto quarter = [](uint32_t total) { return static_cast<int32_t>(total) / 4; };
	uint8_t candidates[Player::count] = {};
	int32_t count = 0;
	for (int32_t p = 1; p < static_cast<int32_t>(Player::count); ++p) {
		if (!in_game(p)) continue;
		if (civ3::player(civ3::game_state, p)->count_wonders_with_flag(civ3::game_state, united_nations_flag, nullptr) ||
		    land[p] > quarter(total_land) || people[p] > quarter(total_people)) {
			++count;
			candidates[p] = 1;
		}
	}
	// The popup the original makes and destroys around the message, which
	// it never shows.
	ZeroFilled<GamePopup> popup_storage;
	if (count == 1) {
		// The most populous other player in the game, where there is one.
		int32_t most = 0, other = -1;
		for (int32_t p = 1; p < static_cast<int32_t>(Player::count); ++p) {
			if (!in_game(p) || candidates[p] || people[p] <= most) continue;
			most = people[p];
			other = p;
		}
		if (other != -1) candidates[other] = 1;
	}
	net::UnElectionMessage message_storage{};
	net::UnElectionMessage* message = &message_storage;
	message->head.MessageHead::make(net::UnElectionMessage::kind, sizeof(net::UnElectionMessage), 0u, int32_t{net::to_all});
	for (uint32_t p = 0; p < Player::count; ++p) message->candidates[p] = candidates[p];
	send_to_all(self, &message->head);
}

void civ3::MpObject::save_game() {
	MpObject* self = this;
	civ3::FixedString<0x104> path{};
	// The original's frame (0x00473040): the GUID at its bottom, the
	// message above it and the dialog's path above that, which the calls
	// keep.
	constexpr uint32_t path_room = 0xfe, head_time = 0x4c80;
	if (!civ3::net::is_multiplayer_host()) return;
	if (save::save_file_dialog(civ3::game_state, path.ptr(), path_room) != 0) return;
	// strrchr's '\\': the name moved to the path's start, its bytes past
	// the NUL left as the frame held them.
	const char* name = path.data();
	for (const char* at = path.data(); *at; ++at)
		if (*at == '\\') name = at + 1;
	path.assign(name);
	// The name found matches the one asked for, so it is at most a file
	// name's 255 bytes.
	const platform::file::Found found = platform::file::find_first(path.view());
	if (found.error == platform::file::Error::none) path.assign(found.entry.name);
	uint8_t guid[sizeof(net::SaveGameMessage::guid)];
	platform::process::make_guid(guid);
	net::SaveGameMessage message_storage{};
	net::SaveGameMessage* message = &message_storage;
	message->head.MessageHead::make(net::SaveGameMessage::kind, sizeof(net::SaveGameMessage), 0u, int32_t{net::to_all});
	message->name.assign(path.view());
	for (uint32_t k = 0; k < sizeof(net::SaveGameMessage::guid); ++k)
		message->guid[k] = guid[k];
	message->head.time = head_time;
	send_to_all(self, &message->head);
}

void civ3::MpObject::send_city_owner(int32_t city, int32_t player) {
	MpObject* self = this;
	net::CityOwnerMessage message_storage{};
	net::CityOwnerMessage* message = make_message<net::CityOwnerMessage>(message_storage);
	message->city = city;
	message->owner = player;
	net::set_governor(message);
	send(self, message);
}

void civ3::MpObject::send_end_turn() {
	MpObject* self = this;
	const int32_t type = net::game_type();
	if (!((type != net::game_type_2 && self->turn_begun) || type == 0)) return;
	if (self->waiting || self->step - self->end_turn_step <= 2) return;
	self->turn_begun = 0;
	net::EndTurnMessage message_storage{};
	net::EndTurnMessage* message = make_message<net::EndTurnMessage>(message_storage);
	message->player = civ3::screen_player();
	civ3::net::message_send(static_cast<int32_t>(static_cast<uint32_t>(net::to_host)), reinterpret_cast<civ3::net::MessageHead*>(message), static_cast<uint32_t>(net::guaranteed));
	self->end_turn_step = self->step;
	if (net::game_type() == net::game_type_1) the_main_screen().select_unit(nullptr, 0u);
}

void civ3::MpObject::send_production(City* city, int32_t type, int32_t id) {
	MpObject* self = this;
	if (!city->confirm_production_switch(civ3::game_state, type, id)) return;
	net::ProductionMessage message_storage{};
	net::ProductionMessage* message = make_message<net::ProductionMessage>(message_storage);
	message->owner = city->owner;
	message->id = id;
	message->city = city->id;
	message->type = type;
	send(self, message);
}

namespace civ3::net {

// Whether the move in `direction` that starts a war is confirmed, or starts
// none: the battle's and the capture's test (0x004711e2..0x00471207). The
// holders of the tile there are a local of the original's frame, `depth`
// deep, which holders_toward fills.
bool war_confirmed(Unit* unit, int32_t direction) {
	// Into the territory of a player it is at peace with
	// (can_move_to_adjacent_tile's 9).
	constexpr int32_t peace_territory = 9;
	if (unit->can_move_to_adjacent_tile(civ3::game_state, direction, false) != peace_territory) return true;
	TileHolders holders_storage{};
	TileHolders* holders = &holders_storage;
	unit->holders_toward(civ3::game_state, direction, static_cast<TileHolders*>(holders));
	return unit->confirm_war(civ3::game_state, holders->holder, true);
}

} // namespace civ3::net

void civ3::MpObject::send_battle(Unit* unit, int32_t direction) {
	MpObject* self = this;
	// The holders' place in the original's frame (0x004711ec).
	if (!net::may_act(self) || !unit || unit->moving) return;
	const int32_t used = unit->moves_used;
	const int32_t max = unit->max_move_points(civ3::game_state);
	if (!static_cast<uint32_t>(civ3::clamp_int(static_cast<int32_t>(static_cast<uint32_t>(max) - static_cast<uint32_t>(used)), 0, 9999))) return;
	if (!net::war_confirmed(unit, direction)) return;
	// Why the step fails, which the main screen shows on the unit's tile
	// (can_move_to_adjacent_tile's 3 to 8, the switch at 0x00471221).
	const char* why = nullptr;
	switch (unit->can_move_to_adjacent_tile(civ3::game_state, direction, false)) {
	case 3: why = ::civ3::source_literals::str_combatconquer.ptr(); break;
	case 4: why = ::civ3::source_literals::str_landconquer.ptr(); break;
	case 5: case 6: why = ::civ3::source_literals::str_notamphib.ptr(); break;
	case 7: why = ::civ3::source_literals::str_noncombatant.ptr(); break;
	case 8: why = ::civ3::source_literals::str_blitzlimit.ptr(); break;
	default: break;
	}
	if (why)
		the_main_screen().map_message(unit->x, unit->y, why, 0);
	net::BattleMessage message_storage{};
	net::BattleMessage* message = make_message<net::BattleMessage>(message_storage);
	message->player = civ3::screen_player();
	message->unit = unit->id;
	message->direction = direction;
	message->x = unit->x;
	message->y = unit->y;
	send(self, message);
}

void civ3::MpObject::send_capture(Unit* unit, int32_t direction) {
	MpObject* self = this;
	if (!unit) return;
	const int32_t used = unit->moves_used;
	// clamp_int's test inlined: moves left above none (0x0047138f..0x0047139e).
	const auto left = static_cast<int32_t>(static_cast<uint32_t>(unit->max_move_points(civ3::game_state)) - static_cast<uint32_t>(used));
	if (left <= 0) return;
	if (!net::war_confirmed(unit, direction)) return;
	net::CaptureMessage message_storage{};
	net::CaptureMessage* message = make_message<net::CaptureMessage>(message_storage);
	message->player = civ3::screen_player();
	message->unit = unit->id;
	message->direction = direction;
	message->x = unit->x;
	message->y = unit->y;
	send(self, message);
}

namespace civ3::net {

namespace {

// The heap's message of `M`, made where its allocation gives one: the
// allocation is unchecked, and the head's due step and time are written
// whatever it gave (0x004707ab).
template <class M> M* heap_message() {
	constexpr uint32_t size = sizeof(M);
	M* message = static_cast<M*>(crt::operator_new(size));
	if (message) message->head.MessageHead::make(M::kind, size, 0u, int32_t{to_all});
	return message;
}

// The move's and the unit's: their fields, due step and time, and their
// send where this machine speaks for the unit's owner, as their senders
// test it (0x004707ba..0x004707ff, the human players first).
template <class M> void send_unit_message(MpObject* self, Unit* unit, uint32_t time) {
	if (game_type() != game_type_2) return;
	M* message = heap_message<M>();
	if (message) {
		message->x = unit->x;
		message->unit = unit->id;
		message->y = unit->y;
		message->player = civ3::screen_player();
	}
	message->head.due_step = static_cast<uint32_t>(self->step) + static_cast<uint32_t>(due_after(self));
	message->head.time = static_cast<uint32_t>(unit->id) + time;
	if (self->MpObject::moves_held(unit->id)) return;
	const int32_t owner = unit->owner;
	if (owner != civ3::screen_player()) {
		const uint32_t id = static_cast<uint32_t>(civ3::player(civ3::game_state, owner)->id);
		if (the_game().human_players & 1u << (id & 0x1f)) return;
		if (!civ3::net::is_multiplayer_host()) return;
	}
	if (self->started() || sent_before_start(message->head.kind))
		civ3::net::message_send(static_cast<int32_t>(static_cast<uint32_t>(to_all)), reinterpret_cast<civ3::net::MessageHead*>(message), static_cast<uint32_t>(guaranteed));
}

} // namespace

} // namespace civ3::net

void civ3::MpObject::send_unit_moved(Unit* unit, int32_t mark) {
	MpObject* self = this;
	net::send_unit_message<net::UnitMovedMessage>(self, unit, static_cast<uint32_t>(mark));
}

void civ3::MpObject::send_unit(Unit* unit, int32_t mark) {
	MpObject* self = this;
	net::send_unit_message<net::UnitMessage>(self, unit, static_cast<uint32_t>(mark) + 10000);
}

void civ3::MpObject::send_city(int32_t city, int32_t) {
	MpObject* self = this;
	if (!civ3::net::is_multiplayer_host() || net::game_type() != net::game_type_2) return;
	net::CityMessage* message = net::heap_message<net::CityMessage>();
	if (message) message->city = city;
	message->head.due_step = static_cast<uint32_t>(self->step) + static_cast<uint32_t>(net::due_after(self));
	message->head.time = static_cast<uint32_t>(city) + 50000;
	civ3::net::message_send(static_cast<int32_t>(static_cast<uint32_t>(net::to_all)), reinterpret_cast<civ3::net::MessageHead*>(message), static_cast<uint32_t>(net::guaranteed));
}

void civ3::MpObject::send_step(int32_t time) {
	MpObject* self = this;
	uint8_t line_storage[0x104]{};
	if (!civ3::net::is_multiplayer_host() || net::game_type() != net::game_type_2) return;
	net::MessageHead* message = &net::heap_message<net::StepMessage>()->head;
	message->due_step = static_cast<uint32_t>(self->step) + static_cast<uint32_t>(net::due_after(self));
	message->time = static_cast<uint32_t>(time) + 999999;
	net::NetQueue* queue = &self->queue;
	queue->cursor = queue->head;
	bool held_one = false;
	for (net::MessageHead* at = queue->NetQueue::current(); at;) {
		if (held_one) break;
		if (at->kind == net::MessageKind::step) held_one = true;
		queue->NetQueue::next_of_kind(net::MessageKind::step);
		at = queue->NetQueue::current();
	}
	if (!held_one) civ3::net::message_send(static_cast<int32_t>(static_cast<uint32_t>(net::to_all)), message, static_cast<uint32_t>(net::guaranteed));
	// The debugger's line, in the original's frame (0x00470b6e).
	char* const line = reinterpret_cast<char*>(line_storage);
	const int32_t interval = net::due_after(self);
	crt::format(line, ::source_literals::str_faction_upkeep.ptr(), self->step, interval, self->step + interval);
	self->progress_from = self->step;
	self->progress_to = self->step + net::due_after(self);
	platform::process::debug_output(civ3::host_text(line));
}

namespace civ3::net {

bool unit_needs_war(Unit* unit, int32_t player, bool hidden_too) {
	const int32_t army = unit->army_type(civ3::game_state);
	const auto hidden = [&](int32_t type) {
		return the_scenario().unit_types[type].has_ability(biq::UnitType::hidden_nationality);
	};
	const bool hidden_unit = army != -1 ? (hidden(unit->type) || hidden(army)) : hidden(unit->type);
	if (hidden_unit && !hidden_too) return false;
	const int32_t owner = unit->owner;
	return player > 0 && player != owner && !civ3::player(civ3::game_state, owner)->at_war[player];
}

namespace {

// Whether the move onto what `holder` holds starts no war, or the war it
// starts is confirmed: the senders' test (mp_send_bombard's at 0x00472f38).
bool holder_war_confirmed(Unit* unit, int32_t holder) {
	if (!unit_needs_war(unit, holder, false)) return true;
	return unit->confirm_war(civ3::game_state, holder, true);
}

// The holder of (x, y) for a strike: its city's owner, or the occupier as the
// unit's owner sees it, -1 for neither.
int32_t strike_holder(Unit* unit, int32_t x, int32_t y) {
	const int32_t owner = map::city_owner_at(civ3::game_state, x, y);
	return owner != -1 ? owner : map::occupier_at(civ3::game_state, x, y, unit->owner, false);
}

// The unit with id `unit` where the list holds it, and not the item base
// alone (0x004714f8..0x00471513).
Unit* held_unit(int32_t unit) {
	IdList* units = &the_unit_list();
	if (!units->slots || unit < 0 || unit > units->last) return nullptr;
	return static_cast<Unit*>(units->slots[unit].object_address());
}

// The commands that mp_send_unit_command tells apart (units::can_perform_command's).
constexpr uint32_t pillage_command = 0x10000008, upgrade_command = 0x10000100;

} // namespace

} // namespace civ3::net

void civ3::MpObject::send_unit_command(int32_t unit, uint32_t command) {
	MpObject* self = this;
	// The unit's action's place in the original's frame (0x004715d7), the
	// frame's top.
	if (!net::may_act(self)) return;
	Unit* u = net::held_unit(unit);
	if (!u || !u->can_perform_command(civ3::game_state, command)) return;
	if (command == net::pillage_command) {
		if (net::unit_needs_war(u, net::territory_under(u), false) &&
		    !u->confirm_war(civ3::game_state, net::territory_under(u), true))
			return;
		net::UnitActionMessage action_storage{};
		net::UnitActionMessage* action = &action_storage;
		action->UnitActionMessage::make(u->id, 3, -1, uint8_t{0}, 4, -1, -1, uint8_t{0}, -1);
		self->MpObject::send_message_to_all(&action->head);
		return;
	}
	if (command == net::upgrade_command &&
	    !the_main_screen().confirm_upgrade(find_unit(&the_unit_list(), unit)))
		return;
	const int32_t y = u->y, x = u->x;
	net::UnitCommandMessage message_storage{};
	net::UnitCommandMessage* message = make_message<net::UnitCommandMessage>(message_storage);
	message->command = command;
	message->player = civ3::screen_player();
	message->unit = unit;
	message->x = x;
	message->y = y;
	send(self, message);
}

void civ3::MpObject::send_bombard(int32_t unit, int32_t x, int32_t y, uint8_t flag_b) {
	MpObject* self = this;
	if (!net::may_act(self)) return;
	if (Unit* u = net::held_unit(unit)) {
		const int32_t holder = net::strike_holder(u, x, y);
		if (holder != -1 && !net::holder_war_confirmed(u, holder)) return;
	}
	net::UnitActionMessage message_storage{};
	net::UnitActionMessage* message = make_message<net::UnitActionMessage>(message_storage);
	message->unit = unit;
	message->unknown_34 = 3;
	message->other = -1;
	message->action = 1;
	message->flag = 0;
	message->x = x;
	message->y = y;
	message->flag_b = flag_b;
	message->target = -1;
	// The test of the global's steps (0x00472fc4), the same object.
	send(&the_mp_object(), message);
}

void civ3::MpObject::send_join(int32_t unit, int32_t x, int32_t y, uint8_t kind_of_join, uint8_t control) {
	MpObject* self = this;
	// The holders' place in the original's frame (0x0047359f).
	if (!net::may_act(self)) return;
	Unit* u = net::held_unit(unit);
	if (!u) return;
	const int32_t direction = the_map().neighbor_index(u->x, u->y, x, y, 9);
	if (direction != -1) {
		TileHolders holders_storage{};
		TileHolders* holders = &holders_storage;
		u->holders_toward(civ3::game_state, direction, static_cast<TileHolders*>(holders));
		if (!u->confirm_war(civ3::game_state, holders->holder, true)) return;
	}
	const int32_t from_y = u->y, from_x = u->x;
	net::JoinMessage message_storage{};
	net::JoinMessage* message = make_message<net::JoinMessage>(message_storage);
	message->unit = unit;
	message->air = kind_of_join;
	message->y = from_y;
	message->target_x = x;
	message->target_y = y;
	message->like = control;
	message->x = from_x;
	send(self, message);
}

void civ3::MpObject::send_air_action(int32_t unit, int32_t x, int32_t y, int32_t action) {
	MpObject* self = this;
	if (!net::may_act(self)) return;
	if (Unit* u = net::held_unit(unit)) {
		switch (action) {
		case 1: case 6: {
			const int32_t holder = net::strike_holder(u, x, y);
			if (holder != -1 && !net::holder_war_confirmed(u, holder)) return;
			if (u->has_ability(civ3::game_state, biq::UnitType::nuclear) && !u->prepare_nuke(civ3::game_state, x, y))
				return;
			break;
		}
		case 5: case 7: {
			const int32_t owner = map::city_owner_at(civ3::game_state, x, y);
			if (owner != -1 && !net::holder_war_confirmed(u, owner)) return;
			break;
		}
		default: break;
		}
	}
	// The unit looked up anew, as none where the list lacks it (0x00473a25).
	Unit* u = find_unit(&the_unit_list(), unit);
	const int32_t from_y = u->y, from_x = u->x;
	net::AirActionMessage message_storage{};
	net::AirActionMessage* message = make_message<net::AirActionMessage>(message_storage);
	message->x = x;
	message->unit = unit;
	message->y = y;
	message->action = action;
	message->from_x = from_x;
	message->from_y = from_y;
	send(self, message);
}

void civ3::MpObject::send_deal(int32_t player, int32_t other, const int32_t* theirs, const int32_t* ours) {
	MpObject* self = this;
	net::DealMessage message_storage{};
	net::DealMessage* message = make_message<net::DealMessage>(message_storage);
	message->player = player;
	message->other = other;
	net::copy_dwords(message->ours, ours, std::size(message->ours));
	net::copy_dwords(message->theirs, theirs, std::size(message->theirs));
	send(self, message);
}

namespace civ3::net {

namespace {

// Whether the scenario's alliances put the screen player's and `other`'s
// civilizations at war (biq::GameSetup::alliance_wars, by each one's
// alliance), which keeps their leaders from meeting.
bool alliances_at_war(int32_t other) {
	biq::GameSetup* setup = &civ3::the_scenario().game_setup;
	const auto alliance = [&](int32_t player) {
		return setup->civ_alliance(civ3::player(civ3::game_state, player)->race);
	};
	const int32_t mine = alliance(civ3::screen_player());
	const int32_t theirs = alliance(other);
	return setup->alliance_wars[mine][theirs] != 0;
}

} // namespace

} // namespace civ3::net

void civ3::MpObject::send_audience(int32_t asker, int32_t asked) {
	MpObject* self = this;
	if (self->step - self->progress_from <= 2) return;
	biq::GameSetup* setup = &civ3::the_scenario().game_setup;
	if (!self->in_audience && (!setup->has_alliances() || !net::alliances_at_war(asked))) {
		net::AudienceMessage message_storage{};
		net::AudienceMessage* message = make_message<net::AudienceMessage>(message_storage);
		message->asked = asked;
		message->asker = asker;
		civ3::net::message_send(static_cast<int32_t>(static_cast<uint32_t>(mp_player::machine_of(asked))), reinterpret_cast<civ3::net::MessageHead*>(message), static_cast<uint32_t>(net::guaranteed));
		self->in_audience = 1;
		return;
	}
	if (!setup->has_alliances() || !net::alliances_at_war(asked)) return;
	// The refusal: the screen player's leader's title and the asked's formal
	// name, in the game's popup (MP_DIPLOREJECT).
	Player* me = civ3::player(civ3::game_state, civ3::screen_player());
	const int32_t government = me->government;
	char* const title = biq::government::leader_title(civ3::game_state, &civ3::leader_titles(), government, me->leader_gender(civ3::game_state));
	civ3::engine::text_param_string(0, title, -1, -1);
	char* const name = civ3::player(civ3::game_state, asked)->civ_formal_name(civ3::game_state);
	civ3::engine::text_param_string(1, name, -1, -1);
	Popup* popup = static_cast<Popup*>(ui::get_popup_form());
	popup->set_script_text(civ3::script_path().ptr(), ::civ3::source_literals::str_mp_diploreject.ptr(), -1, 0, 0x4000, 0);
	popup->show(0, 0);
}

