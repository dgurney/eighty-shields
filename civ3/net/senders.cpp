// The network game's senders (civ3/include/civ3/net/senders.h).

#include "civ3/game/unit_state.h"
#include "civ3/guest/bytes.h"
#include "civ3/game/city.h"
#include "civ3/engine/snippets.h"
#include "civ3/game/clamp.h"
#include "civ3/net/layer_globals.h"
#include "civ3/guest/frame.h"
#include "civ3/net/multiplayer.h"
#include "civ3/net/source_literals.h"
#include "civ3/source_literals.h"
#include "civ3/guest/override.h"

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

namespace civ3::net {

namespace {


// strcpy's copy, to the NUL and no further: the text's bytes past it stay
// what the frame held.
void copy_text(gaddr<char> to, gaddr<const char> from) {
	const Bytes source(from), destination(to);
	for (uint32_t k = 0;; ++k) {
		const uint8_t byte = source.at<uint8_t>(k);
		destination.at<uint8_t>(k) = byte;
		if (!byte) break;
	}
}

// `text` and its terminator written at `to`.
void put_text(gaddr<char> to, const std::string& text) {
	const Bytes dest(to);
	if (!text.empty()) dest.copy(text.data(), text.size());
	dest.at<uint8_t>(static_cast<uint32_t>(text.size())) = 0;
}

// `n` dwords copied from `from` to `to`.
void copy_dwords(gaddr<int32_t> to, gaddr<const int32_t> from, uint32_t n) {
	const Bytes source(from), destination(to);
	for (uint32_t k = 0; k < n; ++k)
		destination.at<uint32_t>(4 * k) = source.at<uint32_t>(4 * k).get();
}


// The unit with id `unit` and its tile into a message whose fields `unit`,
// `x` and `y` follow one another.
template <class M> void unit_and_tile(M message, int32_t unit) {
	const Unit u = civ3::find_unit(unit);
	message.unit() = unit;
	message.x() = u.x().get();
	message.y() = u.y().get();
}

// The units of a unit's tile fortified or woken: where the list holds the
// unit (its slot not the item base alone, 0x004743f4), its id and tile.
template <class M> void tile_units(MpObject self, int32_t unit) {
	const IdList units = the_unit_list();
	if (!units.slots().get() || unit < 0 || unit > units.last()) return;
	// Null or the item base alone, the object at 0.
	if (!units.slots()[unit].object_address()) return;
	typename M::Layout message_storage{};
	const M message = make_message<M>(message_storage);
	unit_and_tile(message, unit);
	send(self, message);
}

} // namespace

void request_end(MpObject self) {
	constexpr uint32_t size = head_size;
	MessageHead::Layout message_storage{};
	const MessageHead message = local_view<MessageHead>(message_storage);
	message_make(message, MessageKind::request_end, size, 0u, int32_t{to_all});
	send_to_all(self, message);
}

void send_hurry(MpObject self, int32_t city, int32_t reason) {
	HurryMessage::Layout message_storage{};
	const HurryMessage message = make_message<HurryMessage>(message_storage);
	message.city() = city;
	message.player() = civ3::the_main_screen().screen_player().get();
	message.reason() = reason;
	send_to_all(self, message.head());
}

void send_unit_name(MpObject self, int32_t unit, gaddr<const char> name) {
	UnitNameMessage::Layout message_storage{};
	const UnitNameMessage message = make_message<UnitNameMessage>(message_storage);
	message.unit() = unit;
	copy_text(message.name().ptr(), name);
	send_to_all(self, message.head());
}

void send_clear_deal(MpObject, int32_t player) {
	constexpr uint32_t size = head_size;
	MessageHead::Layout message_storage{};
	const MessageHead message = local_view<MessageHead>(message_storage);
	message_make(message, MessageKind::clear_deal, size, 0u, int32_t{to_all});
	civ3::net::message_send(static_cast<int32_t>(static_cast<uint32_t>(mp_player::machine_of(player))), message, static_cast<uint32_t>(guaranteed));
	message_make(message, MessageKind::clear_deal, size, 0u, int32_t{to_all});
	civ3::net::message_send(static_cast<int32_t>(static_cast<uint32_t>(to_self)), message, static_cast<uint32_t>(guaranteed));
}

void unit_wake(MpObject self, Unit unit) {
	if (!may_act(self)) return;
	UnitWakeMessage::Layout message_storage{};
	const UnitWakeMessage message = make_message<UnitWakeMessage>(message_storage);
	message.owner() = unit.owner().get();
	message.unit() = unit.id().get();
	message.x() = unit.x().get();
	message.y() = unit.y().get();
	send(self, message);
}

void send_goto(MpObject self, Unit unit, int32_t x, int32_t y) {
	if (!may_act(self) || !unit) return;
	GoToMessage::Layout message_storage{};
	const GoToMessage message = make_message<GoToMessage>(message_storage);
	message.player() = civ3::ui::screen_player();
	message.unit() = unit.id().get();
	message.goto_x() = x;
	message.goto_y() = y;
	message.x() = unit.x().get();
	message.y() = unit.y().get();
	send(self, message);
}

void send_teleport(MpObject self, Unit unit, Unit by, int32_t x, int32_t y) {
	if (!may_act(self) || !unit) return;
	TeleportMessage::Layout message_storage{};
	const TeleportMessage message = make_message<TeleportMessage>(message_storage);
	message.player() = civ3::ui::screen_player();
	message.unit() = unit.id().get();
	message.x() = x;
	message.y() = y;
	message.by() = by ? by.id().get() : -1;
	send(self, message);
}

void send_rate_change(MpObject self, int32_t change, uint8_t science) {
	RateChangeMessage::Layout message_storage{};
	const RateChangeMessage message = make_message<RateChangeMessage>(message_storage);
	message.player() = civ3::ui::screen_player();
	message.change() = change;
	message.science() = science;
	send(self, message);
}

void send_queue_set(MpObject self, City city, int32_t type, int32_t id, int32_t row, int32_t add, int32_t selected) {
	QueueSetMessage::Layout message_storage{};
	const QueueSetMessage message = make_message<QueueSetMessage>(message_storage);
	message.owner() = city.owner().get();
	message.city() = city.id().get();
	message.type() = type;
	message.id() = id;
	message.row() = row;
	message.add() = add;
	message.selected() = selected;
	send(self, message);
}

void send_city_name(MpObject self, City city, gaddr<const char> name) {
	CityNameMessage::Layout message_storage{};
	const CityNameMessage message = make_message<CityNameMessage>(message_storage);
	message.city() = city.id().get();
	copy_text(message.name().ptr(), name);
	send(self, message);
}

void unit_set_state(MpObject self, int32_t unit, int32_t state) {
	if (!may_act(self)) return;
	UnitSetStateMessage::Layout message_storage{};
	const UnitSetStateMessage message = make_message<UnitSetStateMessage>(message_storage);
	message.unit() = unit;
	message.state() = state;
	message.player() = civ3::ui::screen_player();
	send(self, message);
}

void send_specialist_type(MpObject self, int32_t citizen, int32_t city, int32_t type) {
	SpecialistTypeMessage::Layout message_storage{};
	const SpecialistTypeMessage message = make_message<SpecialistTypeMessage>(message_storage);
	message.citizen() = citizen;
	message.city() = city;
	message.worker_type() = type;
	send(self, message);
}

void send_end_audience(MpObject, int32_t player, bool here) {
	constexpr uint32_t size = sizeof(EndAudienceMessageLayout);
	EndAudienceMessage::Layout message_storage{};
	const EndAudienceMessage message = make_message<EndAudienceMessage>(message_storage);
	message.player() = player;
	civ3::net::message_send(static_cast<int32_t>(static_cast<uint32_t>(mp_player::machine_of(player))), message.template as<civ3::net::MessageHead>(), static_cast<uint32_t>(guaranteed));
	if (!here) return;
	message_make(message.head(), EndAudienceMessage::kind, size, 0u, int32_t{to_all});
	message.player() = player;
	civ3::net::message_send(static_cast<int32_t>(static_cast<uint32_t>(to_self)), message.template as<civ3::net::MessageHead>(), static_cast<uint32_t>(guaranteed));
}

void send_espionage(MpObject self, int32_t chance, int32_t city, int32_t unknown_3c, int32_t cost, int32_t mission, int32_t spy_kind) {
	EspionageMessage::Layout message_storage{};
	const EspionageMessage message = make_message<EspionageMessage>(message_storage);
	message.player() = civ3::ui::screen_player();
	message.chance() = chance;
	message.city() = city;
	message.unknown_3c() = unknown_3c;
	message.cost() = cost;
	message.mission() = mission;
	message.spy_kind() = spy_kind;
	send(self, message);
}

void send_unit_target(MpObject self, int32_t unit, int32_t x, int32_t y, int32_t target) {
	if (!may_act(self)) return;
	const Unit u = civ3::find_unit(unit);
	const int32_t uy = u.y(), ux = u.x();
	UnitTargetMessage::Layout message_storage{};
	const UnitTargetMessage message = make_message<UnitTargetMessage>(message_storage);
	message.unit() = unit;
	message.target_x() = x;
	message.target_y() = y;
	message.mode() = target;
	message.x() = ux;
	message.y() = uy;
	send(self, message);
}

void start_revolution(MpObject self, int32_t player) {
	StartRevolutionMessage::Layout message_storage{};
	const StartRevolutionMessage message = make_message<StartRevolutionMessage>(message_storage);
	message.player() = player;
	send(self, message);
}

void send_city_citizens(MpObject self, int32_t city, int32_t specialist, int32_t citizen, int32_t worker, uint8_t flag) {
	CityCitizensMessage::Layout message_storage{};
	const CityCitizensMessage message = make_message<CityCitizensMessage>(message_storage);
	message.city() = city;
	message.specialist() = specialist;
	message.citizen() = citizen;
	message.worker() = worker;
	message.flag() = flag;
	send(self, message);
}

void send_upgrade_all(MpObject self, int32_t player, int32_t unit_type) {
	UpgradeAllMessage::Layout message_storage{};
	const UpgradeAllMessage message = make_message<UpgradeAllMessage>(message_storage);
	message.player() = player;
	message.unit_type() = unit_type;
	send(self, message);
}

void send_mobilization(MpObject self, int32_t player, int32_t mobilized) {
	MobilizationMessage::Layout message_storage{};
	const MobilizationMessage message = make_message<MobilizationMessage>(message_storage);
	message.player() = player;
	message.mobilized() = mobilized;
	send(self, message);
}

void send_leave_group(MpObject self, int32_t unit) {
	const Unit u = civ3::find_unit(unit);
	const int32_t uy = u.y(), ux = u.x();
	LeaveGroupMessage::Layout message_storage{};
	const LeaveGroupMessage message = make_message<LeaveGroupMessage>(message_storage);
	message.unit() = unit;
	message.x() = ux;
	message.y() = uy;
	send(self, message);
}

void send_governor(MpObject self, int32_t city, int32_t player, gaddr<const int32_t> general, gaddr<const int32_t> production) {
	GovernorMessage::Layout message_storage{};
	const GovernorMessage message = make_message<GovernorMessage>(message_storage);
	message.city() = city;
	message.player() = player;
	copy_dwords(message.general().ptr(), general, decltype(message.general())::count);
	copy_dwords(message.production().ptr(), production, decltype(message.production())::count);
	send(self, message);
}

void send_relation(MpObject self, int32_t from, int32_t to, int32_t which, int32_t value) {
	RelationMessage::Layout message_storage{};
	const RelationMessage message = make_message<RelationMessage>(message_storage);
	message.from() = from;
	message.to() = to;
	message.which() = which;
	message.value() = value;
	send(self, message);
}

void send_end_deals(MpObject self, int32_t player, int32_t other) {
	EndDealsMessage::Layout message_storage{};
	const EndDealsMessage message = make_message<EndDealsMessage>(message_storage);
	message.player() = player;
	message.other() = other;
	send(self, message);
}

void send_war(MpObject self, int32_t player, int32_t other) {
	WarMessage::Layout message_storage{};
	const WarMessage message = make_message<WarMessage>(message_storage);
	message.player() = player;
	message.other() = other;
	send(self, message);
}

void send_create_unit(MpObject self, int32_t owner, int32_t type, int32_t experience, int32_t x, int32_t y) {
	CreateUnitMessage::Layout message_storage{};
	const CreateUnitMessage message = make_message<CreateUnitMessage>(message_storage);
	message.x() = x;
	message.y() = y;
	message.player() = owner;
	message.type() = type;
	message.experience() = experience;
	send(self, message);
}

void send_unit_action(MpObject self, int32_t unit, int32_t unknown_34, int32_t other, uint8_t flag, int32_t action, int32_t x, int32_t y, uint8_t flag_b, int32_t target) {
	UnitActionMessage::Layout message_storage{};
	const UnitActionMessage message = make_message<UnitActionMessage>(message_storage);
	message.unit() = unit;
	message.unknown_34() = unknown_34;
	message.other() = other;
	message.action() = action;
	message.flag() = flag;
	message.x() = x;
	message.y() = y;
	message.flag_b() = flag_b;
	message.target() = target;
	send(self, message);
}

void send_step_delay(MpObject self, int32_t player) {
	StepDelayMessage::Layout message_storage{};
	const StepDelayMessage message = make_message<StepDelayMessage>(message_storage);
	message.player() = player;
	send(self, message);
}

void send_fortify_all(MpObject self, int32_t unit) { tile_units<FortifyAllMessage>(self, unit); }

void send_wake_all(MpObject self, int32_t unit) { tile_units<WakeAllMessage>(self, unit); }

void send_city_rally(MpObject self, int32_t city, int32_t x, int32_t y) {
	CityRallyMessage::Layout message_storage{};
	const CityRallyMessage message = make_message<CityRallyMessage>(message_storage);
	message.city() = city;
	message.x() = x;
	message.y() = y;
	send(self, message);
}

void send_defensive_bombard(MpObject self, int32_t bombarder, int32_t attacker) {
	DefensiveBombardMessage::Layout message_storage{};
	const DefensiveBombardMessage message = make_message<DefensiveBombardMessage>(message_storage);
	message.bombarder() = bombarder;
	message.attacker() = attacker;
	send(self, message);
}

void send_nuke(MpObject self, int32_t unit, int32_t x, int32_t y, int32_t sdi, gaddr<const int32_t> victims, int32_t roll) {
	NukeMessage::Layout message_storage{};
	const NukeMessage message = make_message<NukeMessage>(message_storage);
	message.unit() = unit;
	message.x() = x;
	message.y() = y;
	message.sdi() = sdi;
	message.intercepted() = roll;
	copy_dwords(message.victims().ptr().as<int32_t>(), victims, sizeof(NukeMessageLayout::victims) / 4);
	send(self, message);
}

void send_missile_tile(MpObject self, int32_t unit, int32_t x, int32_t y) {
	MissileTileMessage::Layout message_storage{};
	const MissileTileMessage message = make_message<MissileTileMessage>(message_storage);
	message.unit() = unit;
	message.x() = x;
	message.y() = y;
	send(self, message);
}

void send_missile_bombard(MpObject self, int32_t unit, int32_t direction) {
	MissileBombardMessage::Layout message_storage{};
	const MissileBombardMessage message = make_message<MissileBombardMessage>(message_storage);
	message.unit() = unit;
	message.direction() = direction;
	send(self, message);
}

void send_interception(MpObject self, int32_t interceptor, int32_t unit, int32_t x, int32_t y) {
	InterceptionMessage::Layout message_storage{};
	const InterceptionMessage message = make_message<InterceptionMessage>(message_storage);
	message.interceptor() = interceptor;
	message.unit() = unit;
	message.x() = x;
	message.y() = y;
	send(self, message);
}

void send_air_bombard(MpObject self, int32_t unit, int32_t x, int32_t y, int32_t direction) {
	AirBombardMessage::Layout message_storage{};
	const AirBombardMessage message = make_message<AirBombardMessage>(message_storage);
	message.unit() = unit;
	message.x() = x;
	message.y() = y;
	message.direction() = direction;
	send(self, message);
}

void send_expression(MpObject, int32_t player, int32_t other, int32_t expression) {
	ExpressionMessage::Layout message_storage{};
	const ExpressionMessage message = make_message<ExpressionMessage>(message_storage);
	message.player() = player;
	message.other() = other;
	message.expression() = expression;
	civ3::net::message_send(static_cast<int32_t>(static_cast<uint32_t>(mp_player::machine_of(other))), message.template as<civ3::net::MessageHead>(), static_cast<uint32_t>(guaranteed));
}

void send_preferences(MpObject self, int32_t player, uint8_t checked) {
	PreferencesMessage::Layout message_storage{};
	const PreferencesMessage message = make_message<PreferencesMessage>(message_storage);
	message.player() = player;
	message.set() = checked;
	send(self, message);
}

void send_wake_transported(MpObject self, int32_t unit) {
	WakeTransportedMessage::Layout message_storage{};
	const WakeTransportedMessage message = make_message<WakeTransportedMessage>(message_storage);
	message.transport() = unit;
	send(self, message);
}

void send_research(MpObject self, int32_t bulbs) {
	ResearchMessage::Layout message_storage{};
	const ResearchMessage message = make_message<ResearchMessage>(message_storage);
	message.player() = civ3::ui::screen_player();
	message.bulbs() = bulbs;
	send(self, message);
}

void send_check_elimination(MpObject self, int32_t player) {
	const uint32_t id = static_cast<uint32_t>(civ3::player(player).id().get());
	if (!(the_game().player_bits() & 1u << (id & 0x1f))) return;
	CheckEliminationMessage::Layout message_storage{};
	const CheckEliminationMessage message = make_message<CheckEliminationMessage>(message_storage);
	message.player() = player;
	send(self, message);
}

void send_diplomacy(MpObject self, int32_t player, int32_t other, int32_t bits, uint8_t clear) {
	DiplomacyMessage::Layout message_storage{};
	const DiplomacyMessage message = make_message<DiplomacyMessage>(message_storage);
	message.player() = player;
	message.other() = other;
	message.bits() = bits;
	message.clear() = clear;
	send(self, message);
}

void send_pillage(MpObject self, int32_t unit, uint8_t bombard, int32_t x, int32_t y, int32_t territory) {
	PillageMessage::Layout message_storage{};
	const PillageMessage message = make_message<PillageMessage>(message_storage);
	message.bombard() = bombard;
	message.x() = x;
	message.y() = y;
	message.player() = territory;
	message.unit() = unit;
	send(self, message);
}

void send_unit_experience(MpObject self, int32_t unit, int32_t experience) {
	const Unit u = civ3::find_unit(unit);
	const int32_t uy = u.y(), ux = u.x();
	UnitExperienceMessage::Layout message_storage{};
	const UnitExperienceMessage message = make_message<UnitExperienceMessage>(message_storage);
	message.unit() = unit;
	message.experience() = experience;
	message.x() = ux;
	message.y() = uy;
	send(self, message);
}

void send_unit_status(MpObject self, int32_t unit, int32_t flag) {
	UnitStatusMessage::Layout message_storage{};
	const UnitStatusMessage message = make_message<UnitStatusMessage>(message_storage);
	message.unit() = unit;
	message.bits() = flag;
	send(self, message);
}

void send_attack(MpObject self, int32_t unit, int32_t x, int32_t y, int32_t attack_direction) {
	AttackMessage::Layout message_storage{};
	const AttackMessage message = make_message<AttackMessage>(message_storage);
	message.unit() = unit;
	message.x() = x;
	message.y() = y;
	message.attack_direction() = attack_direction;
	send(self, message);
}

void send_end_deal_item(MpObject self, int32_t player, int32_t other, int32_t item_kind, int32_t id, int32_t amount) {
	EndDealItemMessage::Layout message_storage{};
	const EndDealItemMessage message = make_message<EndDealItemMessage>(message_storage);
	message.player() = player;
	message.other() = other;
	message.item_kind() = item_kind;
	message.id() = id;
	message.amount() = amount;
	send(self, message);
}

void send_drop_player(MpObject self, int32_t player) {
	// The step 97 on, modulo 100 as idiv takes it: below 0 for a step whose
	// sum wraps (0x00475e01).
	const int32_t at = static_cast<int32_t>(static_cast<uint32_t>(self.step()) + 0x61) % 100;
	self.go_replied_at()[player + at * 9] = platform::timer::milliseconds();
	SlotJoinedMessage::Layout message_storage{};
	const SlotJoinedMessage message = make_message<SlotJoinedMessage>(message_storage);
	message.slot() = player;
	send(self, message);
}

void send_landmass_rally(MpObject self, int32_t city, int32_t x, int32_t y) {
	LandmassRallyMessage::Layout message_storage{};
	const LandmassRallyMessage message = make_message<LandmassRallyMessage>(message_storage);
	message.city() = city;
	message.x() = x;
	message.y() = y;
	send(self, message);
}

void send_rebase(MpObject self, int32_t unit, int32_t carrier) {
	RebaseMessage::Layout message_storage{};
	const RebaseMessage message = make_message<RebaseMessage>(message_storage);
	message.unit() = unit;
	message.carrier() = carrier;
	send(self, message);
}

template <class M> M made(M m) {
	message_make(m.head(), M::kind, static_cast<uint32_t>(sizeof(typename M::Layout)), 0u, int32_t{to_all});
	return m;
}

BombardTileMessage make_bombard_tile(BombardTileMessage m, int32_t unit, int32_t x, int32_t y, uint8_t shown, int32_t from_x, int32_t from_y) {
	made(m);
	m.unit() = unit;
	m.target_x() = x;
	m.target_y() = y;
	m.by_command() = shown;
	m.x() = from_x;
	m.y() = from_y;
	return m;
}

GovernmentMessage make_government(GovernmentMessage m, int32_t player, int32_t government) {
	made(m);
	m.player() = player;
	m.government() = government;
	return m;
}

UnitActionMessage make_unit_action(UnitActionMessage m, int32_t unit, int32_t unknown_34, int32_t other, uint8_t flag, int32_t action, int32_t x, int32_t y, uint8_t flag_b, int32_t target) {
	made(m);
	m.unit() = unit;
	m.unknown_34() = unknown_34;
	m.other() = other;
	m.flag() = flag;
	m.action() = action;
	m.x() = x;
	m.y() = y;
	m.flag_b() = flag_b;
	m.target() = target;
	return m;
}

DespawnMessage make_despawn(DespawnMessage m, int32_t unit, int32_t killer, uint8_t count_loss, uint8_t lose_aircraft_passengers, uint8_t keep_landmass, uint8_t keep_landmass_too) {
	made(m);
	m.unit() = unit;
	m.player() = killer;
	m.count_loss() = count_loss;
	m.lose_aircraft_passengers() = lose_aircraft_passengers;
	m.keep_landmass() = keep_landmass;
	m.keep_landmass_too() = keep_landmass_too;
	return m;
}

CaptureMessage make_capture(CaptureMessage m, int32_t player, int32_t unit, int32_t direction, int32_t x, int32_t y) {
	made(m);
	m.player() = player;
	m.unit() = unit;
	m.direction() = direction;
	m.x() = x;
	m.y() = y;
	return m;
}

bool speaks_for(int32_t player) {
	if (player == civ3::ui::screen_player()) return true;
	if (!civ3::net::is_multiplayer_host()) return false;
	const uint32_t id = static_cast<uint32_t>(civ3::player(player).id().get());
	return !(the_game().human_players() & 1u << (id & 0x1f));
}

void despawn(MpObject self, int32_t unit, int32_t killer, uint8_t count_loss, uint8_t lose_aircraft_passengers, uint8_t keep_landmass, uint8_t keep_landmass_too) {
	const IdList units = the_unit_list();
	if (!units.slots().get() || unit < 0 || unit > units.last()) return;
	// Null or the item base alone, the object at 0.
	const Unit u(units.slots()[unit].object_address().as<Unit>());
	if (!u) return;
	if (!speaks_for(u.owner())) return;
	DespawnMessage::Layout message_storage{};
	const DespawnMessage message = make_message<DespawnMessage>(message_storage);
	message.unit() = unit;
	message.player() = killer;
	message.count_loss() = count_loss;
	message.lose_aircraft_passengers() = lose_aircraft_passengers;
	message.keep_landmass() = keep_landmass;
	message.keep_landmass_too() = keep_landmass_too;
	send(self, message);
}

void unlock_technology(MpObject self, int32_t player, int32_t tech, uint8_t researched, uint8_t silent, uint8_t era_check) {
	if (!speaks_for(player)) return;
	net_globals::tech_flags()[tech] = 1;
	UnlockTechnologyMessage::Layout message_storage{};
	const UnlockTechnologyMessage message = make_message<UnlockTechnologyMessage>(message_storage);
	message.player() = player;
	message.tech() = tech;
	message.flags()[0] = researched;
	message.flags()[1] = silent;
	message.flags()[2] = era_check;
	send(self, message);
}

void send_abandon_city(MpObject self, int32_t city, int32_t player, int32_t delay) {
	constexpr uint32_t size = sizeof(AbandonCityMessageLayout);
	// The allocation is unchecked: the head's due step is written whatever
	// it gave (0x0047431d).
	const AbandonCityMessage message = AbandonCityMessage(crt::operator_new(size).as<AbandonCityMessage>());
	if (message) {
		message_make(message.head(), AbandonCityMessage::kind, size, 0u, int32_t{to_all});
		message.city() = city;
		message.player() = player;
	}
	message.head().due_step() = static_cast<uint32_t>(self.step()) + 2 + static_cast<uint32_t>(delay);
	if (self.started() || sent_before_start(message.head().kind()))
		civ3::net::message_send(static_cast<int32_t>(static_cast<uint32_t>(to_all)), message.template as<civ3::net::MessageHead>(), static_cast<uint32_t>(guaranteed));
	crt::operator_delete(message.ptr());
}

void send_pause(MpObject self, int32_t player) {
	const Game game = the_game();
	int32_t people = 0;
	for (uint32_t k = 0; k < Player::count; ++k) {
		const uint32_t bit = 1u << (static_cast<uint32_t>(civ3::player(k).id().get()) & 0x1f);
		if ((game.player_bits() & bit) && (game.human_players() & bit)) ++people;
	}
	const auto left = [&] { return self.pauses()[civ3::player(player).era().get()]; };
	if (!self.paused() && player != -1) {
		if (left() < 1) return;
		if (people > 1) left() -= 1;
	}
	const int32_t pauses_left = player == -1 ? 0 : left().get();
	PauseMessage::Layout message_storage{};
	const PauseMessage message = make_message<PauseMessage>(message_storage);
	message.player() = player;
	message.pauses_left() = pauses_left;
	send(self, message);
}

namespace {

// The governor's settings a new city of the screen player's starts with
// (cities::set_default_governor's): its capital's where the preferences
// say so and it has one, else the setup's.
template <class M> void set_governor(M message) {
	const City capital = (the_game().preferences() & Game::capital_governor)
	                         ? find_city(the_city_list(), civ3::player(civ3::ui::screen_player()).capital())
	                         : City::none();
	if (capital) {
		message.governor() = game::city_get_governor(capital);
		message.build_never() = game::city_get_build_never(capital);
		message.build_often() = game::city_get_build_often(capital);
	} else {
		const NewGame setup = the_new_game();
		message.governor() = setup.governor().get();
		message.build_never() = setup.governor_never().get();
		message.build_often() = setup.governor_often().get();
	}
}

// The territory of the unit's tile (Tile::get_territory_slot, in al), called
// with `depth` bytes of the frame kept.
int32_t territory_under(Unit unit) {
	const Map map = the_map();
	const int32_t index = static_cast<int32_t>((static_cast<uint32_t>((map.width() >> 1) * unit.y()) + ((static_cast<uint32_t>(unit.x()) & 0xffff) >> 1)) & 0xffff);
	return static_cast<uint8_t>(map::tile(map, index).get_territory());
}

} // namespace

void send_build_city(MpObject self, Unit unit) {
	// Build city's action (UnitType::actions' third word's second bit,
	// units::can_perform_command's 0x20000002), which the original reads
	// from the type itself (0x00470f3d).
	constexpr uint32_t build_city_bit = 1u << 1;
	BuildCityMessage::Layout message_storage{};
	const BuildCityMessage message = make_message<BuildCityMessage>(message_storage);
	message.player() = civ3::ui::screen_player();
	if (!may_act(self) || !unit) return;
	if (!(the_scenario().unit_types()[unit.type()].actions()[2] & build_city_bit)) return;
	if (unit_needs_war(unit, territory_under(unit), false) &&
	    !units::confirm_war(unit, territory_under(unit), true))
		return;
	if (unit.status() & Unit::founding_sent) return;
	if (!ask_city_name(the_main_screen())) return;
	copy_text(message.name().ptr(), civ3::entered_text().ptr());
	message.unit() = unit.id().get();
	message.x() = unit.x().get();
	message.y() = unit.y().get();
	prefs::read_setup(0);
	set_governor(message);
	unit.status() |= Unit::founding_sent;
	message.head().due_step() = static_cast<uint32_t>(self.step()) + 2;
	send(self, message);
}

void un_election(MpObject self) {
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
	const Map map = the_map();
	for (uint32_t i = 0; i < map.tile_count(); ++i) {
		const Tile t = map::tile(map, static_cast<int32_t>(i));
		if (static_cast<uint8_t>(t.is_water()) &&
		    static_cast<int32_t>(t.terrain_type()) != lake)
			continue;
		++land[t.get_territory()];
		++total_land;
	}
	const IdList cities = the_city_list();
	for (int32_t id = 0; id <= cities.last(); ++id) {
		const City city{cities.object(id).as<City>()};
		if (!city) continue;
		const int32_t citizens = city.population().size();
		people[city.owner()] = static_cast<int32_t>(static_cast<uint32_t>(people[city.owner()]) + static_cast<uint32_t>(citizens));
		total_people += static_cast<uint32_t>(citizens);
	}
	const auto in_game = [&](int32_t p) {
		return (the_game().player_bits() & (1u << (static_cast<uint32_t>(civ3::player(p).id()) & 0x1f))) != 0;
	};
	const auto quarter = [](uint32_t total) { return static_cast<int32_t>(total) / 4; };
	uint8_t candidates[Player::count] = {};
	int32_t count = 0;
	for (int32_t p = 1; p < static_cast<int32_t>(Player::count); ++p) {
		if (!in_game(p)) continue;
		if (players::count_wonders_with_flag(civ3::player(p), united_nations_flag, City(0)) ||
		    land[p] > quarter(total_land) || people[p] > quarter(total_people)) {
			++count;
			candidates[p] = 1;
		}
	}
	// The popup the original makes and destroys around the message, which
	// it never shows.
	civ3::storage_t<GamePopup> popup_storage{};
	const GamePopup popup = civ3::local_view<GamePopup>(popup_storage);
	ui::construct_game_popup(popup);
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
	civ3::storage_t<UnElectionMessage> message_storage{};
	const UnElectionMessage message = civ3::local_view<UnElectionMessage>(message_storage);
	message_make(message.head(), UnElectionMessage::kind, sizeof(UnElectionMessageLayout), 0u, int32_t{to_all});
	for (uint32_t p = 0; p < Player::count; ++p) message.candidates()[p] = candidates[p];
	send_to_all(self, message.head());
	ui::game_popup_destruct(popup);
}

void save_game(MpObject self) {
	uint8_t path_storage[0x104]{};
	// The original's frame (0x00473040): the GUID at its bottom, the
	// message above it and the dialog's path above that, which the calls
	// keep.
	constexpr uint32_t path_room = 0xfe, head_time = 0x4c80;
	if (!civ3::net::is_multiplayer_host()) return;
	const gaddr<char> path = civ3::local_view<uint8_t[0x104]>(path_storage).ptr().as<char>();
	if (save::save_file_dialog(path, path_room) != 0) return;
	// strrchr's '\\': the name moved to the path's start.
	gaddr<char> name = path;
	for (gaddr<char> at = path; Bytes(at).at<uint8_t>(0); at += 1)
		if (Bytes(at).at<uint8_t>(0) == '\\') name = at + 1;
	copy_text(path, name);
	const platform::file::Found found = platform::file::find_first(Bytes(path).str());
	if (found.error == platform::file::Error::none) {
		put_text(path, found.entry.name);
		platform::file::find_close(found.search);
	}
	uint8_t guid[sizeof(SaveGameMessageLayout::guid)];
	platform::process::make_guid(guid);
	civ3::storage_t<SaveGameMessage> message_storage{};
	const SaveGameMessage message = civ3::local_view<SaveGameMessage>(message_storage);
	message_make(message.head(), SaveGameMessage::kind, sizeof(SaveGameMessageLayout), 0u, int32_t{to_all});
	copy_text(message.name().ptr(), path);
	for (uint32_t k = 0; k < sizeof(SaveGameMessageLayout::guid); ++k)
		message.guid()[k] = guid[k];
	message.head().time() = head_time;
	send_to_all(self, message.head());
}

void send_city_owner(MpObject self, int32_t city, int32_t player) {
	CityOwnerMessage::Layout message_storage{};
	const CityOwnerMessage message = make_message<CityOwnerMessage>(message_storage);
	message.city() = city;
	message.owner() = player;
	set_governor(message);
	send(self, message);
}

void send_end_turn(MpObject self) {
	const int32_t type = game_type();
	if (!((type != game_type_2 && self.turn_begun()) || type == 0)) return;
	if (self.waiting() || self.step() - self.end_turn_step() <= 2) return;
	self.turn_begun() = 0;
	EndTurnMessage::Layout message_storage{};
	const EndTurnMessage message = make_message<EndTurnMessage>(message_storage);
	message.player() = civ3::ui::screen_player();
	civ3::net::message_send(static_cast<int32_t>(static_cast<uint32_t>(to_host)), message.template as<civ3::net::MessageHead>(), static_cast<uint32_t>(guaranteed));
	self.end_turn_step() = self.step().get();
	if (game_type() == game_type_1) ui::main_screen_select_unit(the_main_screen(), Unit::none(), 0u);
}

void send_production(MpObject self, City city, int32_t type, int32_t id) {
	if (!cities::confirm_production_switch(city, type, id)) return;
	ProductionMessage::Layout message_storage{};
	const ProductionMessage message = make_message<ProductionMessage>(message_storage);
	message.owner() = city.owner().get();
	message.id() = id;
	message.city() = city.id().get();
	message.type() = type;
	send(self, message);
}

// Whether the move in `direction` that starts a war is confirmed, or starts
// none: the battle's and the capture's test (0x004711e2..0x00471207). The
// holders of the tile there are a local of the original's frame, `depth`
// deep, which holders_toward fills.
bool war_confirmed(Unit unit, int32_t direction) {
	// Into the territory of a player it is at peace with
	// (can_move_to_adjacent_tile's 9).
	constexpr int32_t peace_territory = 9;
	if (units::can_move_to_adjacent_tile(unit, direction, false) != peace_territory) return true;
	civ3::storage_t<TileHolders> holders_storage{};
	const TileHolders holders = civ3::local_view<TileHolders>(holders_storage);
	units::holders_toward(unit, direction, holders.ptr().as<TileHolders>());
	return units::confirm_war(unit, holders.holder(), true);
}

void send_battle(MpObject self, Unit unit, int32_t direction) {
	// The holders' place in the original's frame (0x004711ec).
	if (!may_act(self) || !unit || unit.moving()) return;
	const int32_t used = unit.moves_used();
	const int32_t max = units::max_move_points(unit);
	if (!static_cast<uint32_t>(civ3::clamp_int(static_cast<int32_t>(static_cast<uint32_t>(max) - static_cast<uint32_t>(used)), 0, 9999))) return;
	if (!war_confirmed(unit, direction)) return;
	// Why the step fails, which the main screen shows on the unit's tile
	// (can_move_to_adjacent_tile's 3 to 8, the switch at 0x00471221).
	gaddr<const char> why = nullptr;
	switch (units::can_move_to_adjacent_tile(unit, direction, false)) {
	case 3: why = ::civ3::source_literals::str_combatconquer.ptr(); break;
	case 4: why = ::civ3::source_literals::str_landconquer.ptr(); break;
	case 5: case 6: why = ::civ3::source_literals::str_notamphib.ptr(); break;
	case 7: why = ::civ3::source_literals::str_noncombatant.ptr(); break;
	case 8: why = ::civ3::source_literals::str_blitzlimit.ptr(); break;
	default: break;
	}
	if (why)
		ui::main_screen_map_message(the_main_screen(), unit.x(), unit.y(), why, 0);
	BattleMessage::Layout message_storage{};
	const BattleMessage message = make_message<BattleMessage>(message_storage);
	message.player() = civ3::ui::screen_player();
	message.unit() = unit.id().get();
	message.direction() = direction;
	message.x() = unit.x().get();
	message.y() = unit.y().get();
	send(self, message);
}

void send_capture(MpObject self, Unit unit, int32_t direction) {
	if (!unit) return;
	const int32_t used = unit.moves_used();
	// clamp_int's test inlined: moves left above none (0x0047138f..0x0047139e).
	const auto left = static_cast<int32_t>(static_cast<uint32_t>(units::max_move_points(unit)) - static_cast<uint32_t>(used));
	if (left <= 0) return;
	if (!war_confirmed(unit, direction)) return;
	CaptureMessage::Layout message_storage{};
	const CaptureMessage message = make_message<CaptureMessage>(message_storage);
	message.player() = civ3::ui::screen_player();
	message.unit() = unit.id().get();
	message.direction() = direction;
	message.x() = unit.x().get();
	message.y() = unit.y().get();
	send(self, message);
}

namespace {

// The heap's message of `M`, made where its allocation gives one: the
// allocation is unchecked, and the head's due step and time are written
// whatever it gave (0x004707ab).
template <class M> M heap_message() {
	constexpr uint32_t size = sizeof(typename M::Layout);
	const M message = M(crt::operator_new(size).as<M>());
	if (message) message_make(message.head(), M::kind, size, 0u, int32_t{to_all});
	return message;
}

// The move's and the unit's: their fields, due step and time, and their
// send where this machine speaks for the unit's owner, as their senders
// test it (0x004707ba..0x004707ff, the human players first).
template <class M> void send_unit_message(MpObject self, Unit unit, uint32_t time) {
	if (game_type() != game_type_2) return;
	const M message = heap_message<M>();
	if (message) {
		message.x() = unit.x().get();
		message.unit() = unit.id().get();
		message.y() = unit.y().get();
		message.player() = civ3::ui::screen_player();
	}
	message.head().due_step() = static_cast<uint32_t>(self.step()) + static_cast<uint32_t>(due_after(self));
	message.head().time() = static_cast<uint32_t>(unit.id()) + time;
	if (moves_held(self, unit.id())) return;
	const int32_t owner = unit.owner();
	if (owner != civ3::ui::screen_player()) {
		const uint32_t id = static_cast<uint32_t>(civ3::player(owner).id().get());
		if (the_game().human_players() & 1u << (id & 0x1f)) return;
		if (!civ3::net::is_multiplayer_host()) return;
	}
	if (self.started() || sent_before_start(message.head().kind()))
		civ3::net::message_send(static_cast<int32_t>(static_cast<uint32_t>(to_all)), message.template as<civ3::net::MessageHead>(), static_cast<uint32_t>(guaranteed));
}

} // namespace

void send_unit_moved(MpObject self, Unit unit, int32_t mark) {
	send_unit_message<UnitMovedMessage>(self, unit, static_cast<uint32_t>(mark));
}

void send_unit(MpObject self, Unit unit, int32_t mark) {
	send_unit_message<UnitMessage>(self, unit, static_cast<uint32_t>(mark) + 10000);
}

void send_city(MpObject self, int32_t city, int32_t) {
	if (!civ3::net::is_multiplayer_host() || game_type() != game_type_2) return;
	const CityMessage message = heap_message<CityMessage>();
	if (message) message.city() = city;
	message.head().due_step() = static_cast<uint32_t>(self.step()) + static_cast<uint32_t>(due_after(self));
	message.head().time() = static_cast<uint32_t>(city) + 50000;
	civ3::net::message_send(static_cast<int32_t>(static_cast<uint32_t>(to_all)), message.template as<civ3::net::MessageHead>(), static_cast<uint32_t>(guaranteed));
}

void send_step(MpObject self, int32_t time) {
	uint8_t line_storage[0x104]{};
	if (!civ3::net::is_multiplayer_host() || game_type() != game_type_2) return;
	const MessageHead message = heap_message<StepMessage>().head();
	message.due_step() = static_cast<uint32_t>(self.step()) + static_cast<uint32_t>(due_after(self));
	message.time() = static_cast<uint32_t>(time) + 999999;
	const NetQueue queue = self.queue();
	queue.cursor().set(queue.head().get());
	bool held_one = false;
	for (MessageHead at = MessageHead(queue_current(queue)); at;) {
		if (held_one) break;
		if (at.kind() == MessageKind::step) held_one = true;
		queue_next_of_kind(queue, MessageKind::step);
		at = MessageHead(queue_current(queue));
	}
	if (!held_one) civ3::net::message_send(static_cast<int32_t>(static_cast<uint32_t>(to_all)), message, static_cast<uint32_t>(guaranteed));
	// The debugger's line, in the original's frame (0x00470b6e).
	const gaddr<char> line = civ3::local_view<uint8_t[0x104]>(line_storage).ptr().as<char>();
	const int32_t interval = due_after(self);
	crt::format(line, ::source_literals::str_faction_upkeep.ptr(), self.step().get(), interval, self.step() + interval);
	self.progress_from() = self.step().get();
	self.progress_to() = self.step() + due_after(self);
	platform::process::debug_output(civ3::host_text(line));
}

bool unit_needs_war(Unit unit, int32_t player, bool hidden_too) {
	const int32_t army = units::army_type(unit);
	const auto hidden = [&](int32_t type) {
		return biq::unit_type::has_ability(the_scenario().unit_types()[type], biq::UnitType::hidden_nationality);
	};
	const bool hidden_unit = army != -1 ? (hidden(unit.type()) || hidden(army)) : hidden(unit.type());
	if (hidden_unit && !hidden_too) return false;
	const int32_t owner = unit.owner();
	return player > 0 && player != owner && !civ3::player(owner).at_war()[player];
}

namespace {

// Whether the move onto what `holder` holds starts no war, or the war it
// starts is confirmed: the senders' test (mp_send_bombard's at 0x00472f38).
bool holder_war_confirmed(Unit unit, int32_t holder) {
	if (!unit_needs_war(unit, holder, false)) return true;
	return units::confirm_war(unit, holder, true);
}

// The holder of (x, y) for a strike: its city's owner, or the occupier as the
// unit's owner sees it, -1 for neither.
int32_t strike_holder(Unit unit, int32_t x, int32_t y) {
	const int32_t owner = map::city_owner_at(x, y);
	return owner != -1 ? owner : map::occupier_at(x, y, unit.owner(), false);
}

// The unit with id `unit` where the list holds it, and not the item base
// alone (0x004714f8..0x00471513).
Unit held_unit(int32_t unit) {
	const IdList units = the_unit_list();
	if (!units.slots().get() || unit < 0 || unit > units.last()) return Unit::none();
	return Unit(units.slots()[unit].object_address().as<Unit>());
}

// The commands that mp_send_unit_command tells apart (units::can_perform_command's).
constexpr uint32_t pillage_command = 0x10000008, upgrade_command = 0x10000100;

} // namespace

void send_unit_command(MpObject self, int32_t unit, uint32_t command) {
	// The unit's action's place in the original's frame (0x004715d7), the
	// frame's top.
	if (!may_act(self)) return;
	const Unit u = held_unit(unit);
	if (!u || !units::can_perform_command(u, command)) return;
	if (command == pillage_command) {
		if (unit_needs_war(u, territory_under(u), false) &&
		    !units::confirm_war(u, territory_under(u), true))
			return;
		civ3::storage_t<UnitActionMessage> action_storage{};
		const UnitActionMessage action = civ3::local_view<UnitActionMessage>(action_storage);
		make_unit_action(action, u.id().get(), 3, -1, uint8_t{0}, 4, -1, -1, uint8_t{0}, -1);
		send_message_to_all(self, action.head());
		return;
	}
	if (command == upgrade_command &&
	    !ui::main_screen_confirm_upgrade(the_main_screen(), find_unit(the_unit_list(), unit)))
		return;
	const int32_t y = u.y(), x = u.x();
	UnitCommandMessage::Layout message_storage{};
	const UnitCommandMessage message = make_message<UnitCommandMessage>(message_storage);
	message.command() = command;
	message.player() = civ3::ui::screen_player();
	message.unit() = unit;
	message.x() = x;
	message.y() = y;
	send(self, message);
}

void send_bombard(MpObject self, int32_t unit, int32_t x, int32_t y, uint8_t flag_b) {
	if (!may_act(self)) return;
	if (const Unit u = held_unit(unit)) {
		const int32_t holder = strike_holder(u, x, y);
		if (holder != -1 && !holder_war_confirmed(u, holder)) return;
	}
	UnitActionMessage::Layout message_storage{};
	const UnitActionMessage message = make_message<UnitActionMessage>(message_storage);
	message.unit() = unit;
	message.unknown_34() = 3;
	message.other() = -1;
	message.action() = 1;
	message.flag() = 0;
	message.x() = x;
	message.y() = y;
	message.flag_b() = flag_b;
	message.target() = -1;
	// The test of the global's steps (0x00472fc4), the same object.
	send(the_mp_object(), message);
}

void send_join(MpObject self, int32_t unit, int32_t x, int32_t y, uint8_t kind_of_join, uint8_t control) {
	// The holders' place in the original's frame (0x0047359f).
	if (!may_act(self)) return;
	const Unit u = held_unit(unit);
	if (!u) return;
	const int32_t direction = map::neighbor_index(the_map(), u.x(), u.y(), x, y, 9);
	if (direction != -1) {
		civ3::storage_t<TileHolders> holders_storage{};
		const TileHolders holders = civ3::local_view<TileHolders>(holders_storage);
		units::holders_toward(u, direction, holders.ptr().as<TileHolders>());
		if (!units::confirm_war(u, holders.holder(), true)) return;
	}
	const int32_t from_y = u.y(), from_x = u.x();
	JoinMessage::Layout message_storage{};
	const JoinMessage message = make_message<JoinMessage>(message_storage);
	message.unit() = unit;
	message.air() = kind_of_join;
	message.y() = from_y;
	message.target_x() = x;
	message.target_y() = y;
	message.like() = control;
	message.x() = from_x;
	send(self, message);
}

void send_air_action(MpObject self, int32_t unit, int32_t x, int32_t y, int32_t action) {
	if (!may_act(self)) return;
	if (const Unit u = held_unit(unit)) {
		switch (action) {
		case 1: case 6: {
			const int32_t holder = strike_holder(u, x, y);
			if (holder != -1 && !holder_war_confirmed(u, holder)) return;
			if (units::has_ability(u, biq::UnitType::nuclear) && !units::prepare_nuke(u, x, y))
				return;
			break;
		}
		case 5: case 7: {
			const int32_t owner = map::city_owner_at(x, y);
			if (owner != -1 && !holder_war_confirmed(u, owner)) return;
			break;
		}
		default: break;
		}
	}
	// The unit looked up anew, as none where the list lacks it (0x00473a25).
	const Unit u = find_unit(the_unit_list(), unit);
	const int32_t from_y = u.y(), from_x = u.x();
	AirActionMessage::Layout message_storage{};
	const AirActionMessage message = make_message<AirActionMessage>(message_storage);
	message.x() = x;
	message.unit() = unit;
	message.y() = y;
	message.action() = action;
	message.from_x() = from_x;
	message.from_y() = from_y;
	send(self, message);
}

void send_deal(MpObject self, int32_t player, int32_t other, gaddr<const int32_t> theirs, gaddr<const int32_t> ours) {
	DealMessage::Layout message_storage{};
	const DealMessage message = make_message<DealMessage>(message_storage);
	message.player() = player;
	message.other() = other;
	copy_dwords(message.ours().ptr(), ours, decltype(message.ours())::count);
	copy_dwords(message.theirs().ptr(), theirs, decltype(message.theirs())::count);
	send(self, message);
}

namespace {

// Whether the scenario's alliances put the screen player's and `other`'s
// civilizations at war (biq::GameSetup::alliance_wars, by each one's
// alliance), which keeps their leaders from meeting.
bool alliances_at_war(int32_t other) {
	const biq::GameSetup setup = civ3::the_scenario().game_setup();
	const auto alliance = [&](int32_t player) {
		return biq::game_setup::civ_alliance(setup, civ3::player(player).race().get());
	};
	const int32_t mine = alliance(civ3::ui::screen_player());
	const int32_t theirs = alliance(other);
	return setup.alliance_wars()[mine][theirs] != 0;
}

} // namespace

void send_audience(MpObject self, int32_t asker, int32_t asked) {
	if (self.step() - self.progress_from() <= 2) return;
	const biq::GameSetup setup = civ3::the_scenario().game_setup();
	if (!self.in_audience() && (!biq::game_setup::has_alliances(setup) || !alliances_at_war(asked))) {
		AudienceMessage::Layout message_storage{};
		const AudienceMessage message = make_message<AudienceMessage>(message_storage);
		message.asked() = asked;
		message.asker() = asker;
		civ3::net::message_send(static_cast<int32_t>(static_cast<uint32_t>(mp_player::machine_of(asked))), message.template as<civ3::net::MessageHead>(), static_cast<uint32_t>(guaranteed));
		self.in_audience() = 1;
		return;
	}
	if (!biq::game_setup::has_alliances(setup) || !alliances_at_war(asked)) return;
	// The refusal: the screen player's leader's title and the asked's formal
	// name, in the game's popup (MP_DIPLOREJECT).
	const Player me = civ3::player(civ3::ui::screen_player());
	const int32_t government = me.government();
	const gaddr<char> title = biq::government::leader_title(civ3::leader_titles().ptr(), government, players::leader_gender(me));
	civ3::engine::text_param_string(0, title, -1, -1);
	const gaddr<char> name = players::civ_formal_name(civ3::player(asked));
	civ3::engine::text_param_string(1, name, -1, -1);
	const Popup popup = Popup(ui::get_popup_form());
	popup.set_script_text(civ3::script_path().ptr(), ::civ3::source_literals::str_mp_diploreject.ptr(), -1, 0, 0x4000, 0);
	ui::popup_show(popup, 0, 0);
}

} // namespace civ3::net

