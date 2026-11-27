// The network game's senders (civ3/include/civ3/net/senders.h).

#include "civ3/game/unit_state.h"
#include "civ3/guest/bytes.h"
#include "civ3/game/native/city_governor_settings.h"
#include "civ3/engine/native/snippets.h"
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
#include "civ3/game/city.h"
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

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

// strcpy's copy, to the NUL and no further: the text's bytes past it stay
// what the frame held.
void copy_text(rc::Cpu& c, gaddr<char> to, gaddr<const char> from) {
	const Bytes source(c, from), destination(c, to);
	for (uint32_t k = 0;; ++k) {
		const uint8_t byte = source.at<uint8_t>(k);
		destination.at<uint8_t>(k) = byte;
		if (!byte) break;
	}
}

// `text` and its terminator written at `to`.
void put_text(rc::Cpu& c, gaddr<char> to, const std::string& text) {
	const Bytes dest(c, to);
	if (!text.empty()) dest.copy(text.data(), text.size());
	dest.at<uint8_t>(static_cast<uint32_t>(text.size())) = 0;
}

// `n` dwords copied from `from` to `to`.
void copy_dwords(rc::Cpu& c, gaddr<int32_t> to, gaddr<const int32_t> from, uint32_t n) {
	const Bytes source(c, from), destination(c, to);
	for (uint32_t k = 0; k < n; ++k)
		destination.at<uint32_t>(4 * k) = source.at<uint32_t>(4 * k).get();
}

Unit unit_of(const rc::Cpu& c, int32_t id) { return find_unit(the_unit_list(c), id); }

// The unit with id `unit` and its tile into a message whose fields `unit`,
// `x` and `y` follow one another.
template <class M> void unit_and_tile(rc::Cpu& c, M message, int32_t unit) {
	const Unit u = unit_of(c, unit);
	message.unit() = unit;
	message.x() = u.x().get();
	message.y() = u.y().get();
}

// The units of a unit's tile fortified or woken: where the list holds the
// unit (its slot not the item base alone, 0x004743f4), its id and tile.
template <class M> void tile_units(rc::Cpu& c, MpObject self, int32_t unit) {
	const IdList units = the_unit_list(c);
	if (!units.slots().get() || unit < 0 || unit > units.last()) return;
	// Null or the item base alone, the object at 0.
	if (!units.slots()[u32(unit)].object_address()) return;
	typename M::Layout message_storage{};
	const M message = make_message<M>(c, message_storage);
	unit_and_tile(c, message, unit);
	send(c, self, message);
}

} // namespace

void request_end(rc::Cpu& c, MpObject self) {
	constexpr uint32_t size = head_size;
	MessageHead::Layout message_storage{};
	const MessageHead message = local_view<MessageHead>(message_storage);
	direct_at<message_make>(c, size, message, MessageKind::request_end, size, 0u, int32_t{to_all});
	send_to_all(c, size, self, message);
}

void send_hurry(rc::Cpu& c, MpObject self, int32_t city, int32_t reason) {
	HurryMessage::Layout message_storage{};
	const HurryMessage message = make_message<HurryMessage>(c, message_storage);
	message.city() = city;
	message.player() = civ3::the_main_screen(c).screen_player().get();
	message.reason() = reason;
	send_to_all(c, sizeof(HurryMessageLayout), self, message.head());
}

void send_unit_name(rc::Cpu& c, MpObject self, int32_t unit, gaddr<const char> name) {
	UnitNameMessage::Layout message_storage{};
	const UnitNameMessage message = make_message<UnitNameMessage>(c, message_storage);
	message.unit() = unit;
	copy_text(c, message.name().ptr(), name);
	send_to_all(c, sizeof(UnitNameMessageLayout), self, message.head());
}

void send_clear_deal(rc::Cpu& c, MpObject, int32_t player) {
	constexpr uint32_t size = head_size;
	MessageHead::Layout message_storage{};
	const MessageHead message = local_view<MessageHead>(message_storage);
	direct_at<message_make>(c, size, message, MessageKind::clear_deal, size, 0u, int32_t{to_all});
	direct_at<civ3::net::message_send>(c, size, static_cast<int32_t>(u32(mp_player::machine_of(c, player))), message, static_cast<uint32_t>(guaranteed));
	direct_at<message_make>(c, size, message, MessageKind::clear_deal, size, 0u, int32_t{to_all});
	direct_at<civ3::net::message_send>(c, size, static_cast<int32_t>(u32(to_self)), message, static_cast<uint32_t>(guaranteed));
}

void unit_wake(rc::Cpu& c, MpObject self, Unit unit) {
	if (!may_act(c, self)) return;
	UnitWakeMessage::Layout message_storage{};
	const UnitWakeMessage message = make_message<UnitWakeMessage>(c, message_storage);
	message.owner() = unit.owner().get();
	message.unit() = unit.id().get();
	message.x() = unit.x().get();
	message.y() = unit.y().get();
	send(c, self, message);
}

void send_goto(rc::Cpu& c, MpObject self, Unit unit, int32_t x, int32_t y) {
	if (!may_act(c, self) || !unit) return;
	GoToMessage::Layout message_storage{};
	const GoToMessage message = make_message<GoToMessage>(c, message_storage);
	message.player() = screen_player(c);
	message.unit() = unit.id().get();
	message.goto_x() = x;
	message.goto_y() = y;
	message.x() = unit.x().get();
	message.y() = unit.y().get();
	send(c, self, message);
}

void send_teleport(rc::Cpu& c, MpObject self, Unit unit, Unit by, int32_t x, int32_t y) {
	if (!may_act(c, self) || !unit) return;
	TeleportMessage::Layout message_storage{};
	const TeleportMessage message = make_message<TeleportMessage>(c, message_storage);
	message.player() = screen_player(c);
	message.unit() = unit.id().get();
	message.x() = x;
	message.y() = y;
	message.by() = by ? by.id().get() : -1;
	send(c, self, message);
}

void send_rate_change(rc::Cpu& c, MpObject self, int32_t change, uint8_t science) {
	RateChangeMessage::Layout message_storage{};
	const RateChangeMessage message = make_message<RateChangeMessage>(c, message_storage);
	message.player() = screen_player(c);
	message.change() = change;
	message.science() = science;
	send(c, self, message);
}

void send_queue_set(rc::Cpu& c, MpObject self, City city, int32_t type, int32_t id, int32_t row, int32_t add,
                    int32_t selected) {
	QueueSetMessage::Layout message_storage{};
	const QueueSetMessage message = make_message<QueueSetMessage>(c, message_storage);
	message.owner() = city.owner().get();
	message.city() = city.id().get();
	message.type() = type;
	message.id() = id;
	message.row() = row;
	message.add() = add;
	message.selected() = selected;
	send(c, self, message);
}

void send_city_name(rc::Cpu& c, MpObject self, City city, gaddr<const char> name) {
	CityNameMessage::Layout message_storage{};
	const CityNameMessage message = make_message<CityNameMessage>(c, message_storage);
	message.city() = city.id().get();
	copy_text(c, message.name().ptr(), name);
	send(c, self, message);
}

void unit_set_state(rc::Cpu& c, MpObject self, int32_t unit, int32_t state) {
	if (!may_act(c, self)) return;
	UnitSetStateMessage::Layout message_storage{};
	const UnitSetStateMessage message = make_message<UnitSetStateMessage>(c, message_storage);
	message.unit() = unit;
	message.state() = state;
	message.player() = screen_player(c);
	send(c, self, message);
}

void send_specialist_type(rc::Cpu& c, MpObject self, int32_t citizen, int32_t city, int32_t type) {
	SpecialistTypeMessage::Layout message_storage{};
	const SpecialistTypeMessage message = make_message<SpecialistTypeMessage>(c, message_storage);
	message.citizen() = citizen;
	message.city() = city;
	message.worker_type() = type;
	send(c, self, message);
}

void send_end_audience(rc::Cpu& c, MpObject, int32_t player, bool here) {
	constexpr uint32_t size = sizeof(EndAudienceMessageLayout);
	EndAudienceMessage::Layout message_storage{};
	const EndAudienceMessage message = make_message<EndAudienceMessage>(c, message_storage);
	message.player() = player;
	direct_at<civ3::net::message_send>(c, size, static_cast<int32_t>(u32(mp_player::machine_of(c, player))), message.template as<civ3::net::MessageHead>(), static_cast<uint32_t>(guaranteed));
	if (!here) return;
	direct_at<message_make>(c, size, message.head(), EndAudienceMessage::kind, size, 0u, int32_t{to_all});
	message.player() = player;
	direct_at<civ3::net::message_send>(c, size, static_cast<int32_t>(u32(to_self)), message.template as<civ3::net::MessageHead>(), static_cast<uint32_t>(guaranteed));
}

void send_espionage(rc::Cpu& c, MpObject self, int32_t chance, int32_t city, int32_t unknown_3c, int32_t cost,
                    int32_t mission, int32_t spy_kind) {
	EspionageMessage::Layout message_storage{};
	const EspionageMessage message = make_message<EspionageMessage>(c, message_storage);
	message.player() = screen_player(c);
	message.chance() = chance;
	message.city() = city;
	message.unknown_3c() = unknown_3c;
	message.cost() = cost;
	message.mission() = mission;
	message.spy_kind() = spy_kind;
	send(c, self, message);
}

void send_unit_target(rc::Cpu& c, MpObject self, int32_t unit, int32_t x, int32_t y, int32_t target) {
	if (!may_act(c, self)) return;
	const Unit u = unit_of(c, unit);
	const int32_t uy = u.y(), ux = u.x();
	UnitTargetMessage::Layout message_storage{};
	const UnitTargetMessage message = make_message<UnitTargetMessage>(c, message_storage);
	message.unit() = unit;
	message.target_x() = x;
	message.target_y() = y;
	message.mode() = target;
	message.x() = ux;
	message.y() = uy;
	send(c, self, message);
}

void start_revolution(rc::Cpu& c, MpObject self, int32_t player) {
	StartRevolutionMessage::Layout message_storage{};
	const StartRevolutionMessage message = make_message<StartRevolutionMessage>(c, message_storage);
	message.player() = player;
	send(c, self, message);
}

void send_city_citizens(rc::Cpu& c, MpObject self, int32_t city, int32_t specialist, int32_t citizen, int32_t worker,
                        uint8_t flag) {
	CityCitizensMessage::Layout message_storage{};
	const CityCitizensMessage message = make_message<CityCitizensMessage>(c, message_storage);
	message.city() = city;
	message.specialist() = specialist;
	message.citizen() = citizen;
	message.worker() = worker;
	message.flag() = flag;
	send(c, self, message);
}

void send_upgrade_all(rc::Cpu& c, MpObject self, int32_t player, int32_t unit_type) {
	UpgradeAllMessage::Layout message_storage{};
	const UpgradeAllMessage message = make_message<UpgradeAllMessage>(c, message_storage);
	message.player() = player;
	message.unit_type() = unit_type;
	send(c, self, message);
}

void send_mobilization(rc::Cpu& c, MpObject self, int32_t player, int32_t mobilized) {
	MobilizationMessage::Layout message_storage{};
	const MobilizationMessage message = make_message<MobilizationMessage>(c, message_storage);
	message.player() = player;
	message.mobilized() = mobilized;
	send(c, self, message);
}

void send_leave_group(rc::Cpu& c, MpObject self, int32_t unit) {
	const Unit u = unit_of(c, unit);
	const int32_t uy = u.y(), ux = u.x();
	LeaveGroupMessage::Layout message_storage{};
	const LeaveGroupMessage message = make_message<LeaveGroupMessage>(c, message_storage);
	message.unit() = unit;
	message.x() = ux;
	message.y() = uy;
	send(c, self, message);
}

void send_governor(rc::Cpu& c, MpObject self, int32_t city, int32_t player, gaddr<const int32_t> general,
                   gaddr<const int32_t> production) {
	GovernorMessage::Layout message_storage{};
	const GovernorMessage message = make_message<GovernorMessage>(c, message_storage);
	message.city() = city;
	message.player() = player;
	copy_dwords(c, message.general().ptr(), general, decltype(message.general())::count);
	copy_dwords(c, message.production().ptr(), production, decltype(message.production())::count);
	send(c, self, message);
}

void send_relation(rc::Cpu& c, MpObject self, int32_t from, int32_t to, int32_t which, int32_t value) {
	RelationMessage::Layout message_storage{};
	const RelationMessage message = make_message<RelationMessage>(c, message_storage);
	message.from() = from;
	message.to() = to;
	message.which() = which;
	message.value() = value;
	send(c, self, message);
}

void send_end_deals(rc::Cpu& c, MpObject self, int32_t player, int32_t other) {
	EndDealsMessage::Layout message_storage{};
	const EndDealsMessage message = make_message<EndDealsMessage>(c, message_storage);
	message.player() = player;
	message.other() = other;
	send(c, self, message);
}

void send_war(rc::Cpu& c, MpObject self, int32_t player, int32_t other) {
	WarMessage::Layout message_storage{};
	const WarMessage message = make_message<WarMessage>(c, message_storage);
	message.player() = player;
	message.other() = other;
	send(c, self, message);
}

void send_create_unit(rc::Cpu& c, MpObject self, int32_t owner, int32_t type, int32_t experience, int32_t x,
                      int32_t y) {
	CreateUnitMessage::Layout message_storage{};
	const CreateUnitMessage message = make_message<CreateUnitMessage>(c, message_storage);
	message.x() = x;
	message.y() = y;
	message.player() = owner;
	message.type() = type;
	message.experience() = experience;
	send(c, self, message);
}

void send_unit_action(rc::Cpu& c, MpObject self, int32_t unit, int32_t unknown_34, int32_t other, uint8_t flag,
                      int32_t action, int32_t x, int32_t y, uint8_t flag_b, int32_t target) {
	UnitActionMessage::Layout message_storage{};
	const UnitActionMessage message = make_message<UnitActionMessage>(c, message_storage);
	message.unit() = unit;
	message.unknown_34() = unknown_34;
	message.other() = other;
	message.action() = action;
	message.flag() = flag;
	message.x() = x;
	message.y() = y;
	message.flag_b() = flag_b;
	message.target() = target;
	send(c, self, message);
}

void send_step_delay(rc::Cpu& c, MpObject self, int32_t player) {
	StepDelayMessage::Layout message_storage{};
	const StepDelayMessage message = make_message<StepDelayMessage>(c, message_storage);
	message.player() = player;
	send(c, self, message);
}

void send_fortify_all(rc::Cpu& c, MpObject self, int32_t unit) { tile_units<FortifyAllMessage>(c, self, unit); }

void send_wake_all(rc::Cpu& c, MpObject self, int32_t unit) { tile_units<WakeAllMessage>(c, self, unit); }

void send_city_rally(rc::Cpu& c, MpObject self, int32_t city, int32_t x, int32_t y) {
	CityRallyMessage::Layout message_storage{};
	const CityRallyMessage message = make_message<CityRallyMessage>(c, message_storage);
	message.city() = city;
	message.x() = x;
	message.y() = y;
	send(c, self, message);
}

void send_defensive_bombard(rc::Cpu& c, MpObject self, int32_t bombarder, int32_t attacker) {
	DefensiveBombardMessage::Layout message_storage{};
	const DefensiveBombardMessage message = make_message<DefensiveBombardMessage>(c, message_storage);
	message.bombarder() = bombarder;
	message.attacker() = attacker;
	send(c, self, message);
}

void send_nuke(rc::Cpu& c, MpObject self, int32_t unit, int32_t x, int32_t y, int32_t sdi, gaddr<const int32_t> victims,
               int32_t roll) {
	NukeMessage::Layout message_storage{};
	const NukeMessage message = make_message<NukeMessage>(c, message_storage);
	message.unit() = unit;
	message.x() = x;
	message.y() = y;
	message.sdi() = sdi;
	message.intercepted() = roll;
	copy_dwords(c, message.victims().ptr().as<int32_t>(), victims, sizeof(NukeMessageLayout::victims) / 4);
	send(c, self, message);
}

void send_missile_tile(rc::Cpu& c, MpObject self, int32_t unit, int32_t x, int32_t y) {
	MissileTileMessage::Layout message_storage{};
	const MissileTileMessage message = make_message<MissileTileMessage>(c, message_storage);
	message.unit() = unit;
	message.x() = x;
	message.y() = y;
	send(c, self, message);
}

void send_missile_bombard(rc::Cpu& c, MpObject self, int32_t unit, int32_t direction) {
	MissileBombardMessage::Layout message_storage{};
	const MissileBombardMessage message = make_message<MissileBombardMessage>(c, message_storage);
	message.unit() = unit;
	message.direction() = direction;
	send(c, self, message);
}

void send_interception(rc::Cpu& c, MpObject self, int32_t interceptor, int32_t unit, int32_t x, int32_t y) {
	InterceptionMessage::Layout message_storage{};
	const InterceptionMessage message = make_message<InterceptionMessage>(c, message_storage);
	message.interceptor() = interceptor;
	message.unit() = unit;
	message.x() = x;
	message.y() = y;
	send(c, self, message);
}

void send_air_bombard(rc::Cpu& c, MpObject self, int32_t unit, int32_t x, int32_t y, int32_t direction) {
	AirBombardMessage::Layout message_storage{};
	const AirBombardMessage message = make_message<AirBombardMessage>(c, message_storage);
	message.unit() = unit;
	message.x() = x;
	message.y() = y;
	message.direction() = direction;
	send(c, self, message);
}

void send_expression(rc::Cpu& c, MpObject, int32_t player, int32_t other, int32_t expression) {
	ExpressionMessage::Layout message_storage{};
	const ExpressionMessage message = make_message<ExpressionMessage>(c, message_storage);
	message.player() = player;
	message.other() = other;
	message.expression() = expression;
	direct_at<civ3::net::message_send>(c, sizeof(ExpressionMessageLayout), static_cast<int32_t>(u32(mp_player::machine_of(c, other))), message.template as<civ3::net::MessageHead>(), static_cast<uint32_t>(guaranteed));
}

void send_preferences(rc::Cpu& c, MpObject self, int32_t player, uint8_t checked) {
	PreferencesMessage::Layout message_storage{};
	const PreferencesMessage message = make_message<PreferencesMessage>(c, message_storage);
	message.player() = player;
	message.set() = checked;
	send(c, self, message);
}

void send_wake_transported(rc::Cpu& c, MpObject self, int32_t unit) {
	WakeTransportedMessage::Layout message_storage{};
	const WakeTransportedMessage message = make_message<WakeTransportedMessage>(c, message_storage);
	message.transport() = unit;
	send(c, self, message);
}

void send_research(rc::Cpu& c, MpObject self, int32_t bulbs) {
	ResearchMessage::Layout message_storage{};
	const ResearchMessage message = make_message<ResearchMessage>(c, message_storage);
	message.player() = screen_player(c);
	message.bulbs() = bulbs;
	send(c, self, message);
}

void send_check_elimination(rc::Cpu& c, MpObject self, int32_t player) {
	const uint32_t id = static_cast<uint32_t>(civ3::player(c, u32(player)).id().get());
	if (!(the_game(c).player_bits() & 1u << (id & 0x1f))) return;
	CheckEliminationMessage::Layout message_storage{};
	const CheckEliminationMessage message = make_message<CheckEliminationMessage>(c, message_storage);
	message.player() = player;
	send(c, self, message);
}

void send_diplomacy(rc::Cpu& c, MpObject self, int32_t player, int32_t other, int32_t bits, uint8_t clear) {
	DiplomacyMessage::Layout message_storage{};
	const DiplomacyMessage message = make_message<DiplomacyMessage>(c, message_storage);
	message.player() = player;
	message.other() = other;
	message.bits() = bits;
	message.clear() = clear;
	send(c, self, message);
}

void send_pillage(rc::Cpu& c, MpObject self, int32_t unit, uint8_t bombard, int32_t x, int32_t y, int32_t territory) {
	PillageMessage::Layout message_storage{};
	const PillageMessage message = make_message<PillageMessage>(c, message_storage);
	message.bombard() = bombard;
	message.x() = x;
	message.y() = y;
	message.player() = territory;
	message.unit() = unit;
	send(c, self, message);
}

void send_unit_experience(rc::Cpu& c, MpObject self, int32_t unit, int32_t experience) {
	const Unit u = unit_of(c, unit);
	const int32_t uy = u.y(), ux = u.x();
	UnitExperienceMessage::Layout message_storage{};
	const UnitExperienceMessage message = make_message<UnitExperienceMessage>(c, message_storage);
	message.unit() = unit;
	message.experience() = experience;
	message.x() = ux;
	message.y() = uy;
	send(c, self, message);
}

void send_unit_status(rc::Cpu& c, MpObject self, int32_t unit, int32_t flag) {
	UnitStatusMessage::Layout message_storage{};
	const UnitStatusMessage message = make_message<UnitStatusMessage>(c, message_storage);
	message.unit() = unit;
	message.bits() = flag;
	send(c, self, message);
}

void send_attack(rc::Cpu& c, MpObject self, int32_t unit, int32_t x, int32_t y, int32_t attack_direction) {
	AttackMessage::Layout message_storage{};
	const AttackMessage message = make_message<AttackMessage>(c, message_storage);
	message.unit() = unit;
	message.x() = x;
	message.y() = y;
	message.attack_direction() = attack_direction;
	send(c, self, message);
}

void send_end_deal_item(rc::Cpu& c, MpObject self, int32_t player, int32_t other, int32_t item_kind, int32_t id,
                        int32_t amount) {
	EndDealItemMessage::Layout message_storage{};
	const EndDealItemMessage message = make_message<EndDealItemMessage>(c, message_storage);
	message.player() = player;
	message.other() = other;
	message.item_kind() = item_kind;
	message.id() = id;
	message.amount() = amount;
	send(c, self, message);
}

void send_drop_player(rc::Cpu& c, MpObject self, int32_t player) {
	// The step 97 on, modulo 100 as idiv takes it: below 0 for a step whose
	// sum wraps (0x00475e01).
	const int32_t at = static_cast<int32_t>(u32(self.step()) + 0x61) % 100;
	self.go_replied_at()[u32(player + at * 9)] = platform::timer::milliseconds(c);
	SlotJoinedMessage::Layout message_storage{};
	const SlotJoinedMessage message = make_message<SlotJoinedMessage>(c, message_storage);
	message.slot() = player;
	send(c, self, message);
}

void send_landmass_rally(rc::Cpu& c, MpObject self, int32_t city, int32_t x, int32_t y) {
	LandmassRallyMessage::Layout message_storage{};
	const LandmassRallyMessage message = make_message<LandmassRallyMessage>(c, message_storage);
	message.city() = city;
	message.x() = x;
	message.y() = y;
	send(c, self, message);
}

void send_rebase(rc::Cpu& c, MpObject self, int32_t unit, int32_t carrier) {
	RebaseMessage::Layout message_storage{};
	const RebaseMessage message = make_message<RebaseMessage>(c, message_storage);
	message.unit() = unit;
	message.carrier() = carrier;
	send(c, self, message);
}

template <class M> M made(rc::Cpu& c, M m) {
	direct<message_make>(c, m.head(), M::kind, static_cast<uint32_t>(sizeof(typename M::Layout)), 0u, int32_t{to_all});
	return m;
}

BombardTileMessage make_bombard_tile(rc::Cpu& c, BombardTileMessage m, int32_t unit, int32_t x, int32_t y,
                                     uint8_t shown, int32_t from_x, int32_t from_y) {
	made(c, m);
	m.unit() = unit;
	m.target_x() = x;
	m.target_y() = y;
	m.by_command() = shown;
	m.x() = from_x;
	m.y() = from_y;
	return m;
}

GovernmentMessage make_government(rc::Cpu& c, GovernmentMessage m, int32_t player, int32_t government) {
	made(c, m);
	m.player() = player;
	m.government() = government;
	return m;
}

UnitActionMessage make_unit_action(rc::Cpu& c, UnitActionMessage m, int32_t unit, int32_t unknown_34, int32_t other,
                                   uint8_t flag, int32_t action, int32_t x, int32_t y, uint8_t flag_b, int32_t target) {
	made(c, m);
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

DespawnMessage make_despawn(rc::Cpu& c, DespawnMessage m, int32_t unit, int32_t killer, uint8_t count_loss,
                            uint8_t lose_aircraft_passengers, uint8_t keep_landmass, uint8_t keep_landmass_too) {
	made(c, m);
	m.unit() = unit;
	m.player() = killer;
	m.count_loss() = count_loss;
	m.lose_aircraft_passengers() = lose_aircraft_passengers;
	m.keep_landmass() = keep_landmass;
	m.keep_landmass_too() = keep_landmass_too;
	return m;
}

CaptureMessage make_capture(rc::Cpu& c, CaptureMessage m, int32_t player, int32_t unit, int32_t direction, int32_t x,
                            int32_t y) {
	made(c, m);
	m.player() = player;
	m.unit() = unit;
	m.direction() = direction;
	m.x() = x;
	m.y() = y;
	return m;
}

bool speaks_for(rc::Cpu& c, int32_t player) {
	if (player == screen_player(c)) return true;
	if (!civ3::direct<civ3::net::is_multiplayer_host>(c)) return false;
	const uint32_t id = static_cast<uint32_t>(civ3::player(c, u32(player)).id().get());
	return !(the_game(c).human_players() & 1u << (id & 0x1f));
}

void despawn(rc::Cpu& c, MpObject self, int32_t unit, int32_t killer, uint8_t count_loss,
             uint8_t lose_aircraft_passengers, uint8_t keep_landmass, uint8_t keep_landmass_too) {
	const IdList units = the_unit_list(c);
	if (!units.slots().get() || unit < 0 || unit > units.last()) return;
	// Null or the item base alone, the object at 0.
	const Unit u(c, units.slots()[u32(unit)].object_address().as<Unit>());
	if (!u) return;
	if (!speaks_for(c, u.owner())) return;
	DespawnMessage::Layout message_storage{};
	const DespawnMessage message = make_message<DespawnMessage>(c, message_storage);
	message.unit() = unit;
	message.player() = killer;
	message.count_loss() = count_loss;
	message.lose_aircraft_passengers() = lose_aircraft_passengers;
	message.keep_landmass() = keep_landmass;
	message.keep_landmass_too() = keep_landmass_too;
	send(c, self, message);
}

void unlock_technology(rc::Cpu& c, MpObject self, int32_t player, int32_t tech, uint8_t researched, uint8_t silent,
                       uint8_t era_check) {
	if (!speaks_for(c, player)) return;
	net_globals::tech_flags(c)[u32(tech)] = 1;
	UnlockTechnologyMessage::Layout message_storage{};
	const UnlockTechnologyMessage message = make_message<UnlockTechnologyMessage>(c, message_storage);
	message.player() = player;
	message.tech() = tech;
	message.flags()[0] = researched;
	message.flags()[1] = silent;
	message.flags()[2] = era_check;
	send(c, self, message);
}

void send_abandon_city(rc::Cpu& c, MpObject self, int32_t city, int32_t player, int32_t delay) {
	constexpr uint32_t size = sizeof(AbandonCityMessageLayout);
	// The allocation is unchecked: the head's due step is written whatever
	// it gave (0x0047431d).
	const AbandonCityMessage message = AbandonCityMessage(c, direct<crt::operator_new>(c, size).as<AbandonCityMessage>());
	if (message) {
		direct<message_make>(c, message.head(), AbandonCityMessage::kind, size, 0u, int32_t{to_all});
		message.city() = city;
		message.player() = player;
	}
	message.head().due_step() = u32(self.step()) + 2 + u32(delay);
	if (self.started() || sent_before_start(message.head().kind()))
		direct<civ3::net::message_send>(c, static_cast<int32_t>(u32(to_all)), message.template as<civ3::net::MessageHead>(), static_cast<uint32_t>(guaranteed));
	direct<crt::operator_delete>(c, message.ptr());
}

void send_pause(rc::Cpu& c, MpObject self, int32_t player) {
	const Game game = the_game(c);
	int32_t people = 0;
	for (uint32_t k = 0; k < Player::count; ++k) {
		const uint32_t bit = 1u << (static_cast<uint32_t>(civ3::player(c, k).id().get()) & 0x1f);
		if ((game.player_bits() & bit) && (game.human_players() & bit)) ++people;
	}
	const auto left = [&] { return self.pauses()[u32(civ3::player(c, u32(player)).era().get())]; };
	if (!self.paused() && player != -1) {
		if (left() < 1) return;
		if (people > 1) left() -= 1;
	}
	const int32_t pauses_left = player == -1 ? 0 : left().get();
	PauseMessage::Layout message_storage{};
	const PauseMessage message = make_message<PauseMessage>(c, message_storage);
	message.player() = player;
	message.pauses_left() = pauses_left;
	send(c, self, message);
}

namespace {

// The governor's settings a new city of the screen player's starts with
// (cities::set_default_governor's): its capital's where the preferences
// say so and it has one, else the setup's.
template <class M> void set_governor(rc::Cpu& c, uint32_t depth, M message) {
	const City capital = (the_game(c).preferences() & Game::capital_governor)
	                         ? find_city(the_city_list(c), civ3::player(c, u32(screen_player(c))).capital())
	                         : City::none(c);
	if (capital) {
		message.governor() = direct_at<game::city_get_governor>(c, depth, capital);
		message.build_never() = direct_at<game::city_get_build_never>(c, depth, capital);
		message.build_often() = direct_at<game::city_get_build_often>(c, depth, capital);
	} else {
		const NewGame setup = the_new_game(c);
		message.governor() = setup.governor().get();
		message.build_never() = setup.governor_never().get();
		message.build_often() = setup.governor_often().get();
	}
}

// The territory of the unit's tile (Tile::get_territory_slot, in al), called
// with `depth` bytes of the frame kept.
int32_t territory_under(rc::Cpu& c, uint32_t depth, Unit unit) {
	const Map map = the_map(c);
	const int32_t index = static_cast<int32_t>((u32((map.width() >> 1) * unit.y()) + ((u32(unit.x()) & 0xffff) >> 1)) & 0xffff);
	return static_cast<uint8_t>(direct_at<map::tile>(c, depth, map, index).get_territory_at(c, depth));
}

} // namespace

void send_build_city(rc::Cpu& c, MpObject self, Unit unit) {
	// Build city's action (UnitType::actions' third word's second bit,
	// units::can_perform_command's 0x20000002), which the original reads
	// from the type itself (0x00470f3d).
	constexpr uint32_t build_city_bit = 1u << 1;
	constexpr uint32_t depth = sizeof(BuildCityMessageLayout);
	BuildCityMessage::Layout message_storage{};
	const BuildCityMessage message = make_message<BuildCityMessage>(c, message_storage);
	message.player() = screen_player(c);
	if (!may_act(c, self) || !unit) return;
	if (!(the_scenario(c).unit_types()[u32(unit.type())].actions()[2] & build_city_bit)) return;
	if (direct_at<unit_needs_war>(c, depth, unit, territory_under(c, depth, unit), false) &&
	    !direct_at<units::confirm_war>(c, depth, unit, territory_under(c, depth, unit), true))
		return;
	if (unit.status() & Unit::founding_sent) return;
	if (!direct_at<ask_city_name>(c, depth, the_main_screen(c))) return;
	copy_text(c, message.name().ptr(), civ3::entered_text(c).ptr());
	message.unit() = unit.id().get();
	message.x() = unit.x().get();
	message.y() = unit.y().get();
	direct_at<prefs::read_setup>(c, depth, 0);
	set_governor(c, depth, message);
	unit.status() |= Unit::founding_sent;
	message.head().due_step() = u32(self.step()) + 2;
	send(c, self, message);
}

void un_election(rc::Cpu& c, MpObject self) {
	// The original's frame (0x0046e3c0, 0x27f8 below its entry's esp): the
	// message 0x38 above its bottom and the popup at its top.
	constexpr uint32_t depth = 0x27f8;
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
	const Map map = the_map(c);
	for (uint32_t i = 0; i < map.tile_count(); ++i) {
		const Tile t = direct_at<map::tile>(c, depth, map, static_cast<int32_t>(i));
		if (static_cast<uint8_t>(t.is_water(c)) &&
		    static_cast<int32_t>(t.terrain_type(c)) != lake)
			continue;
		++land[t.get_territory(c)];
		++total_land;
	}
	const IdList cities = the_city_list(c);
	for (int32_t id = 0; id <= cities.last(); ++id) {
		const City city{c, cities.object(id).as<City>()};
		if (!city) continue;
		const int32_t citizens = city.population().size();
		people[city.owner()] = static_cast<int32_t>(u32(people[city.owner()]) + u32(citizens));
		total_people += u32(citizens);
	}
	const auto in_game = [&](int32_t p) {
		return (the_game(c).player_bits() & (1u << (u32(civ3::player(c, u32(p)).id()) & 0x1f))) != 0;
	};
	const auto quarter = [](uint32_t total) { return static_cast<int32_t>(total) / 4; };
	uint8_t candidates[Player::count] = {};
	int32_t count = 0;
	for (int32_t p = 1; p < static_cast<int32_t>(Player::count); ++p) {
		if (!in_game(p)) continue;
		if (direct_at<players::count_wonders_with_flag>(c, depth, civ3::player(c, u32(p)), united_nations_flag,
		                                                 City(c, 0)) ||
		    land[p] > quarter(total_land) || people[p] > quarter(total_people)) {
			++count;
			candidates[p] = 1;
		}
	}
	// The popup the original makes and destroys around the message, which
	// it never shows.
	civ3::storage_t<GamePopup> popup_storage{};
	const GamePopup popup = civ3::local_view<GamePopup>(popup_storage);
	ui::construct_game_popup(c, depth, popup);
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
	direct_at<message_make>(c, depth, message.head(), UnElectionMessage::kind, sizeof(UnElectionMessageLayout), 0u,
	                        int32_t{to_all});
	for (uint32_t p = 0; p < Player::count; ++p) message.candidates()[p] = candidates[p];
	send_to_all(c, depth, self, message.head());
	ui::destruct_game_popup<ui::popup_destruct_inlines>(c, depth, popup);
}

void save_game(rc::Cpu& c, MpObject self) {
	uint8_t path_storage[0x104]{};
	// The original's frame (0x00473040): the GUID at its bottom, the
	// message above it and the dialog's path above that, which the calls
	// keep.
	constexpr uint32_t frame = 0x390;
	constexpr uint32_t path_room = 0xfe, head_time = 0x4c80;
	if (!civ3::direct<civ3::net::is_multiplayer_host>(c)) return;
	const gaddr<char> path = civ3::local_view<uint8_t[0x104]>(path_storage).ptr().as<char>();
	if (direct_at<save::save_file_dialog>(c, frame, path, path_room) != 0) return;
	// strrchr's '\\': the name moved to the path's start.
	gaddr<char> name = path;
	for (gaddr<char> at = path; Bytes(c, at).at<uint8_t>(0); at += 1)
		if (Bytes(c, at).at<uint8_t>(0) == '\\') name = at + 1;
	copy_text(c, path, name);
	const platform::file::Found found = platform::file::find_first(Bytes(c, path).str());
	if (found.error == platform::file::Error::none) {
		put_text(c, path, found.entry.name);
		platform_at<platform::file::find_close>(c, frame, found.search);
	}
	uint8_t guid[sizeof(SaveGameMessageLayout::guid)];
	platform::process::make_guid(guid);
	civ3::storage_t<SaveGameMessage> message_storage{};
	const SaveGameMessage message = civ3::local_view<SaveGameMessage>(message_storage);
	direct_at<message_make>(c, frame, message.head(), SaveGameMessage::kind, sizeof(SaveGameMessageLayout), 0u,
	                        int32_t{to_all});
	copy_text(c, message.name().ptr(), path);
	for (uint32_t k = 0; k < sizeof(SaveGameMessageLayout::guid); ++k)
		message.guid()[k] = guid[k];
	message.head().time() = head_time;
	send_to_all(c, frame, self, message.head());
}

void send_city_owner(rc::Cpu& c, MpObject self, int32_t city, int32_t player) {
	CityOwnerMessage::Layout message_storage{};
	const CityOwnerMessage message = make_message<CityOwnerMessage>(c, message_storage);
	message.city() = city;
	message.owner() = player;
	set_governor(c, sizeof(CityOwnerMessageLayout), message);
	send(c, self, message);
}

void send_end_turn(rc::Cpu& c, MpObject self) {
	const int32_t type = game_type(c);
	if (!((type != game_type_2 && self.turn_begun()) || type == 0)) return;
	if (self.waiting() || self.step() - self.end_turn_step() <= 2) return;
	self.turn_begun() = 0;
	EndTurnMessage::Layout message_storage{};
	const EndTurnMessage message = make_message<EndTurnMessage>(c, message_storage);
	message.player() = screen_player(c);
	direct_at<civ3::net::message_send>(c, sizeof(EndTurnMessageLayout), static_cast<int32_t>(u32(to_host)), message.template as<civ3::net::MessageHead>(), static_cast<uint32_t>(guaranteed));
	self.end_turn_step() = self.step().get();
	if (game_type(c) == game_type_1) direct<ui::main_screen_select_unit>(c, the_main_screen(c), Unit::none(c), 0u);
}

void send_production(rc::Cpu& c, MpObject self, City city, int32_t type, int32_t id) {
	if (!direct<cities::confirm_production_switch>(c, city, type, id)) return;
	ProductionMessage::Layout message_storage{};
	const ProductionMessage message = make_message<ProductionMessage>(c, message_storage);
	message.owner() = city.owner().get();
	message.id() = id;
	message.city() = city.id().get();
	message.type() = type;
	send(c, self, message);
}

// Whether the move in `direction` that starts a war is confirmed, or starts
// none: the battle's and the capture's test (0x004711e2..0x00471207). The
// holders of the tile there are a local of the original's frame, `depth`
// deep, which holders_toward fills.
bool war_confirmed(rc::Cpu& c, Unit unit, int32_t direction, uint32_t depth) {
	// Into the territory of a player it is at peace with
	// (can_move_to_adjacent_tile's 9).
	constexpr int32_t peace_territory = 9;
	if (direct_at<units::can_move_to_adjacent_tile>(c, depth, unit, direction, false) != peace_territory) return true;
	civ3::storage_t<TileHolders> holders_storage{};
	const TileHolders holders = civ3::local_view<TileHolders>(holders_storage);
	direct_at<units::holders_toward>(c, depth, unit, direction, holders.ptr().as<TileHolders>());
	return direct_at<units::confirm_war>(c, depth, unit, holders.holder(), true);
}

void send_battle(rc::Cpu& c, MpObject self, Unit unit, int32_t direction) {
	// The holders' place in the original's frame (0x004711ec).
	constexpr uint32_t depth = 0x58;
	if (!may_act(c, self) || !unit || unit.moving()) return;
	const int32_t used = unit.moves_used();
	const int32_t max = direct_at<units::max_move_points>(c, depth, unit);
	if (!static_cast<uint32_t>(civ3::direct_at<civ3::clamp_int>(c, depth, static_cast<int32_t>(u32(max) - u32(used)), 0, 9999))) return;
	if (!war_confirmed(c, unit, direction, depth)) return;
	// Why the step fails, which the main screen shows on the unit's tile
	// (can_move_to_adjacent_tile's 3 to 8, the switch at 0x00471221).
	gaddr<const char> why = nullptr;
	switch (direct_at<units::can_move_to_adjacent_tile>(c, depth, unit, direction, false)) {
	case 3: why = ::civ3::source_literals::str_combatconquer.ptr(); break;
	case 4: why = ::civ3::source_literals::str_landconquer.ptr(); break;
	case 5: case 6: why = ::civ3::source_literals::str_notamphib.ptr(); break;
	case 7: why = ::civ3::source_literals::str_noncombatant.ptr(); break;
	case 8: why = ::civ3::source_literals::str_blitzlimit.ptr(); break;
	default: break;
	}
	if (why)
		direct_at<ui::main_screen_map_message>(c, depth, the_main_screen(c), unit.x(), unit.y(),
		                                       why, 0);
	BattleMessage::Layout message_storage{};
	const BattleMessage message = make_message<BattleMessage>(c, message_storage);
	message.player() = screen_player(c);
	message.unit() = unit.id().get();
	message.direction() = direction;
	message.x() = unit.x().get();
	message.y() = unit.y().get();
	send(c, self, message);
}

void send_capture(rc::Cpu& c, MpObject self, Unit unit, int32_t direction) {
	constexpr uint32_t depth = 0x58;
	if (!unit) return;
	const int32_t used = unit.moves_used();
	// clamp_int's test inlined: moves left above none (0x0047138f..0x0047139e).
	const auto left = static_cast<int32_t>(u32(direct_at<units::max_move_points>(c, depth, unit)) - u32(used));
	if (left <= 0) return;
	if (!war_confirmed(c, unit, direction, depth)) return;
	CaptureMessage::Layout message_storage{};
	const CaptureMessage message = make_message<CaptureMessage>(c, message_storage);
	message.player() = screen_player(c);
	message.unit() = unit.id().get();
	message.direction() = direction;
	message.x() = unit.x().get();
	message.y() = unit.y().get();
	send(c, self, message);
}

namespace {

// The heap's message of `M`, made where its allocation gives one: the
// allocation is unchecked, and the head's due step and time are written
// whatever it gave (0x004707ab).
template <class M> M heap_message(rc::Cpu& c) {
	constexpr uint32_t size = sizeof(typename M::Layout);
	const M message = M(c, direct<crt::operator_new>(c, size).as<M>());
	if (message) direct<message_make>(c, message.head(), M::kind, size, 0u, int32_t{to_all});
	return message;
}

// The move's and the unit's: their fields, due step and time, and their
// send where this machine speaks for the unit's owner, as their senders
// test it (0x004707ba..0x004707ff, the human players first).
template <class M> void send_unit_message(rc::Cpu& c, MpObject self, Unit unit, uint32_t time) {
	if (game_type(c) != game_type_2) return;
	const M message = heap_message<M>(c);
	if (message) {
		message.x() = unit.x().get();
		message.unit() = unit.id().get();
		message.y() = unit.y().get();
		message.player() = screen_player(c);
	}
	message.head().due_step() = u32(self.step()) + u32(due_after(c, self));
	message.head().time() = u32(unit.id()) + time;
	if (direct<moves_held>(c, self, unit.id())) return;
	const int32_t owner = unit.owner();
	if (owner != screen_player(c)) {
		const uint32_t id = static_cast<uint32_t>(civ3::player(c, u32(owner)).id().get());
		if (the_game(c).human_players() & 1u << (id & 0x1f)) return;
		if (!civ3::direct<civ3::net::is_multiplayer_host>(c)) return;
	}
	if (self.started() || sent_before_start(message.head().kind()))
		direct<civ3::net::message_send>(c, static_cast<int32_t>(u32(to_all)), message.template as<civ3::net::MessageHead>(), static_cast<uint32_t>(guaranteed));
}

} // namespace

void send_unit_moved(rc::Cpu& c, MpObject self, Unit unit, int32_t mark) {
	send_unit_message<UnitMovedMessage>(c, self, unit, u32(mark));
}

void send_unit(rc::Cpu& c, MpObject self, Unit unit, int32_t mark) {
	send_unit_message<UnitMessage>(c, self, unit, u32(mark) + 10000);
}

void send_city(rc::Cpu& c, MpObject self, int32_t city, int32_t) {
	if (!civ3::direct<civ3::net::is_multiplayer_host>(c) || game_type(c) != game_type_2) return;
	const CityMessage message = heap_message<CityMessage>(c);
	if (message) message.city() = city;
	message.head().due_step() = u32(self.step()) + u32(due_after(c, self));
	message.head().time() = u32(city) + 50000;
	direct<civ3::net::message_send>(c, static_cast<int32_t>(u32(to_all)), message.template as<civ3::net::MessageHead>(), static_cast<uint32_t>(guaranteed));
}

void send_step(rc::Cpu& c, MpObject self, int32_t time) {
	uint8_t line_storage[0x104]{};
	if (!civ3::direct<civ3::net::is_multiplayer_host>(c) || game_type(c) != game_type_2) return;
	const MessageHead message = heap_message<StepMessage>(c).head();
	message.due_step() = u32(self.step()) + u32(due_after(c, self));
	message.time() = u32(time) + 999999;
	const NetQueue queue = self.queue();
	queue.cursor().set(queue.head().get());
	bool held_one = false;
	for (MessageHead at = MessageHead(c, direct<queue_current>(c, queue)); at;) {
		if (held_one) break;
		if (at.kind() == MessageKind::step) held_one = true;
		direct<queue_next_of_kind>(c, queue, MessageKind::step);
		at = MessageHead(c, direct<queue_current>(c, queue));
	}
	if (!held_one) direct<civ3::net::message_send>(c, static_cast<int32_t>(u32(to_all)), message, static_cast<uint32_t>(guaranteed));
	// The debugger's line, in the original's frame (0x00470b6e).
	const gaddr<char> line = civ3::local_view<uint8_t[0x104]>(line_storage).ptr().as<char>();
	const int32_t interval = due_after(c, self);
	crt::format(c, line, ::source_literals::str_faction_upkeep.ptr(), self.step().get(), interval, self.step() + interval);
	self.progress_from() = self.step().get();
	self.progress_to() = self.step() + due_after(c, self);
	platform::process::debug_output(c, civ3::host_text(c, line));
}

bool unit_needs_war(rc::Cpu& c, Unit unit, int32_t player, bool hidden_too) {
	const int32_t army = direct<units::army_type>(c, unit);
	const auto hidden = [&](int32_t type) {
		return direct<biq::unit_type::has_ability>(c, the_scenario(c).unit_types()[u32(type)], biq::UnitType::hidden_nationality);
	};
	const bool hidden_unit = army != -1 ? (hidden(unit.type()) || hidden(army)) : hidden(unit.type());
	if (hidden_unit && !hidden_too) return false;
	const int32_t owner = unit.owner();
	return player > 0 && player != owner && !civ3::player(c, u32(owner)).at_war()[u32(player)];
}

namespace {

// Whether the move onto what `holder` holds starts no war, or the war it
// starts is confirmed: the senders' test (mp_send_bombard's at 0x00472f38).
bool holder_war_confirmed(rc::Cpu& c, Unit unit, int32_t holder) {
	if (!direct<unit_needs_war>(c, unit, holder, false)) return true;
	return direct<units::confirm_war>(c, unit, holder, true);
}

// The holder of (x, y) for a strike: its city's owner, or the occupier as the
// unit's owner sees it, -1 for neither.
int32_t strike_holder(rc::Cpu& c, Unit unit, int32_t x, int32_t y) {
	const int32_t owner = direct<map::city_owner_at>(c, x, y);
	return owner != -1 ? owner : direct<map::occupier_at>(c, x, y, unit.owner(), false);
}

// The unit with id `unit` where the list holds it, and not the item base
// alone (0x004714f8..0x00471513).
Unit held_unit(const rc::Cpu& c, int32_t unit) {
	const IdList units = the_unit_list(c);
	if (!units.slots().get() || unit < 0 || unit > units.last()) return Unit::none(c);
	return Unit(c, units.slots()[u32(unit)].object_address().as<Unit>());
}

// The commands that mp_send_unit_command tells apart (units::can_perform_command's).
constexpr uint32_t pillage_command = 0x10000008, upgrade_command = 0x10000100;

} // namespace

void send_unit_command(rc::Cpu& c, MpObject self, int32_t unit, uint32_t command) {
	// The unit's action's place in the original's frame (0x004715d7), the
	// frame's top.
	constexpr uint32_t depth = sizeof(UnitActionMessageLayout);
	if (!may_act(c, self)) return;
	const Unit u = held_unit(c, unit);
	if (!u || !direct<units::can_perform_command>(c, u, command)) return;
	if (command == pillage_command) {
		if (direct<unit_needs_war>(c, u, territory_under(c, 0, u), false) &&
		    !direct<units::confirm_war>(c, u, territory_under(c, 0, u), true))
			return;
		civ3::storage_t<UnitActionMessage> action_storage{};
		const UnitActionMessage action = civ3::local_view<UnitActionMessage>(action_storage);
		direct_at<make_unit_action>(c, depth, action, u.id().get(), 3, -1, uint8_t{0}, 4, -1, -1, uint8_t{0}, -1);
		direct_at<send_message_to_all>(c, depth, self, action.head());
		return;
	}
	if (command == upgrade_command &&
	    !direct<ui::main_screen_confirm_upgrade>(c, the_main_screen(c), find_unit(the_unit_list(c), unit)))
		return;
	const int32_t y = u.y(), x = u.x();
	UnitCommandMessage::Layout message_storage{};
	const UnitCommandMessage message = make_message<UnitCommandMessage>(c, message_storage);
	message.command() = command;
	message.player() = screen_player(c);
	message.unit() = unit;
	message.x() = x;
	message.y() = y;
	send(c, self, message);
}

void send_bombard(rc::Cpu& c, MpObject self, int32_t unit, int32_t x, int32_t y, uint8_t flag_b) {
	if (!may_act(c, self)) return;
	if (const Unit u = held_unit(c, unit)) {
		const int32_t holder = strike_holder(c, u, x, y);
		if (holder != -1 && !holder_war_confirmed(c, u, holder)) return;
	}
	UnitActionMessage::Layout message_storage{};
	const UnitActionMessage message = make_message<UnitActionMessage>(c, message_storage);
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
	send(c, the_mp_object(c), message);
}

void send_join(rc::Cpu& c, MpObject self, int32_t unit, int32_t x, int32_t y, uint8_t kind_of_join, uint8_t control) {
	// The holders' place in the original's frame (0x0047359f).
	constexpr uint32_t depth = 0x6c;
	if (!may_act(c, self)) return;
	const Unit u = held_unit(c, unit);
	if (!u) return;
	const int32_t direction = direct_at<map::neighbor_index>(c, depth, the_map(c), u.x(), u.y(), x, y, 9);
	if (direction != -1) {
		civ3::storage_t<TileHolders> holders_storage{};
		const TileHolders holders = civ3::local_view<TileHolders>(holders_storage);
		direct_at<units::holders_toward>(c, depth, u, direction, holders.ptr().as<TileHolders>());
		if (!direct_at<units::confirm_war>(c, depth, u, holders.holder(), true)) return;
	}
	const int32_t from_y = u.y(), from_x = u.x();
	JoinMessage::Layout message_storage{};
	const JoinMessage message = make_message<JoinMessage>(c, message_storage);
	message.unit() = unit;
	message.air() = kind_of_join;
	message.y() = from_y;
	message.target_x() = x;
	message.target_y() = y;
	message.like() = control;
	message.x() = from_x;
	send(c, self, message);
}

void send_air_action(rc::Cpu& c, MpObject self, int32_t unit, int32_t x, int32_t y, int32_t action) {
	if (!may_act(c, self)) return;
	if (const Unit u = held_unit(c, unit)) {
		switch (action) {
		case 1: case 6: {
			const int32_t holder = strike_holder(c, u, x, y);
			if (holder != -1 && !holder_war_confirmed(c, u, holder)) return;
			if (direct<units::has_ability>(c, u, biq::UnitType::nuclear) && !direct<units::prepare_nuke>(c, u, x, y))
				return;
			break;
		}
		case 5: case 7: {
			const int32_t owner = direct<map::city_owner_at>(c, x, y);
			if (owner != -1 && !holder_war_confirmed(c, u, owner)) return;
			break;
		}
		default: break;
		}
	}
	// The unit looked up anew, as none where the list lacks it (0x00473a25).
	const Unit u = find_unit(the_unit_list(c), unit);
	const int32_t from_y = u.y(), from_x = u.x();
	AirActionMessage::Layout message_storage{};
	const AirActionMessage message = make_message<AirActionMessage>(c, message_storage);
	message.x() = x;
	message.unit() = unit;
	message.y() = y;
	message.action() = action;
	message.from_x() = from_x;
	message.from_y() = from_y;
	send(c, self, message);
}

void send_deal(rc::Cpu& c, MpObject self, int32_t player, int32_t other, gaddr<const int32_t> theirs,
               gaddr<const int32_t> ours) {
	DealMessage::Layout message_storage{};
	const DealMessage message = make_message<DealMessage>(c, message_storage);
	message.player() = player;
	message.other() = other;
	copy_dwords(c, message.ours().ptr(), ours, decltype(message.ours())::count);
	copy_dwords(c, message.theirs().ptr(), theirs, decltype(message.theirs())::count);
	send(c, self, message);
}

namespace {

// Whether the scenario's alliances put the screen player's and `other`'s
// civilizations at war (biq::GameSetup::alliance_wars, by each one's
// alliance), which keeps their leaders from meeting.
bool alliances_at_war(rc::Cpu& c, int32_t other) {
	const biq::GameSetup setup = civ3::the_scenario(c).game_setup();
	const auto alliance = [&](int32_t player) {
		return direct<biq::game_setup::civ_alliance>(c, setup, civ3::player(c, u32(player)).race().get());
	};
	const int32_t mine = alliance(screen_player(c));
	const int32_t theirs = alliance(other);
	return setup.alliance_wars()[u32(mine)][u32(theirs)] != 0;
}

} // namespace

void send_audience(rc::Cpu& c, MpObject self, int32_t asker, int32_t asked) {
	if (self.step() - self.progress_from() <= 2) return;
	const biq::GameSetup setup = civ3::the_scenario(c).game_setup();
	if (!self.in_audience() && (!direct<biq::game_setup::has_alliances>(c, setup) || !alliances_at_war(c, asked))) {
		AudienceMessage::Layout message_storage{};
		const AudienceMessage message = make_message<AudienceMessage>(c, message_storage);
		message.asked() = asked;
		message.asker() = asker;
		direct_at<civ3::net::message_send>(c, sizeof(AudienceMessageLayout), static_cast<int32_t>(u32(mp_player::machine_of(c, asked))), message.template as<civ3::net::MessageHead>(), static_cast<uint32_t>(guaranteed));
		self.in_audience() = 1;
		return;
	}
	if (!direct<biq::game_setup::has_alliances>(c, setup) || !alliances_at_war(c, asked)) return;
	// The refusal: the screen player's leader's title and the asked's formal
	// name, in the game's popup (MP_DIPLOREJECT).
	const Player me = civ3::player(c, u32(screen_player(c)));
	const int32_t government = me.government();
	const gaddr<char> title = direct<biq::government::leader_title>(c, civ3::leader_titles(c).ptr(), government,
	                                                                 direct<players::leader_gender>(c, me));
	civ3::direct<civ3::engine::text_param_string>(c, 0, title, -1, -1);
	const gaddr<char> name = direct<players::civ_formal_name>(c, civ3::player(c, u32(asked)));
	civ3::direct<civ3::engine::text_param_string>(c, 1, name, -1, -1);
	const Popup popup = Popup(c, direct<ui::get_popup_form>(c));
	popup.set_script_text(c, civ3::script_path(c).ptr(), ::civ3::source_literals::str_mp_diploreject.ptr(), -1, 0, 0x4000, 0);
	direct<ui::popup_show>(c, popup, 0, 0);
}

} // namespace civ3::net

CIV3_ADAPTER(mp_request_end, civ3::net::request_end);
CIV3_ADAPTER(mp_send_hurry, civ3::net::send_hurry);
CIV3_ADAPTER(mp_send_unit_name, civ3::net::send_unit_name);
CIV3_ADAPTER(mp_send_clear_deal, civ3::net::send_clear_deal);
CIV3_ADAPTER(mp_unit_wake, civ3::net::unit_wake);
CIV3_ADAPTER(mp_send_goto, civ3::net::send_goto);
CIV3_ADAPTER(mp_send_teleport, civ3::net::send_teleport);
CIV3_ADAPTER(mp_send_rate_change, civ3::net::send_rate_change);
CIV3_ADAPTER(mp_send_queue_set, civ3::net::send_queue_set);
CIV3_ADAPTER(mp_send_city_name, civ3::net::send_city_name);
CIV3_ADAPTER(mp_unit_set_state, civ3::net::unit_set_state);
CIV3_ADAPTER(mp_send_specialist_type, civ3::net::send_specialist_type);
CIV3_ADAPTER(mp_send_end_audience, civ3::net::send_end_audience);
CIV3_ADAPTER(mp_send_espionage, civ3::net::send_espionage);
CIV3_ADAPTER(mp_send_unit_target, civ3::net::send_unit_target);
CIV3_ADAPTER(mp_start_revolution, civ3::net::start_revolution);
CIV3_ADAPTER(mp_send_city_citizens, civ3::net::send_city_citizens);
CIV3_ADAPTER(mp_send_upgrade_all, civ3::net::send_upgrade_all);
CIV3_ADAPTER(mp_send_mobilization, civ3::net::send_mobilization);
CIV3_ADAPTER(mp_send_leave_group, civ3::net::send_leave_group);
CIV3_ADAPTER(mp_send_governor, civ3::net::send_governor);
CIV3_ADAPTER(mp_send_relation, civ3::net::send_relation);
CIV3_ADAPTER(mp_send_end_deals, civ3::net::send_end_deals);
CIV3_ADAPTER(mp_send_war, civ3::net::send_war);
CIV3_ADAPTER(mp_send_create_unit, civ3::net::send_create_unit);
CIV3_ADAPTER(mp_send_unit_action, civ3::net::send_unit_action);
CIV3_ADAPTER(mp_send_step_delay, civ3::net::send_step_delay);
CIV3_ADAPTER(mp_send_fortify_all, civ3::net::send_fortify_all);
CIV3_ADAPTER(mp_send_wake_all, civ3::net::send_wake_all);
CIV3_ADAPTER(mp_send_city_rally, civ3::net::send_city_rally);
CIV3_ADAPTER(mp_send_defensive_bombard, civ3::net::send_defensive_bombard);
CIV3_ADAPTER(mp_send_nuke, civ3::net::send_nuke);
CIV3_ADAPTER(mp_send_missile_tile, civ3::net::send_missile_tile);
CIV3_ADAPTER(mp_send_missile_bombard, civ3::net::send_missile_bombard);
CIV3_ADAPTER(mp_send_interception, civ3::net::send_interception);
CIV3_ADAPTER(mp_send_air_bombard, civ3::net::send_air_bombard);
CIV3_ADAPTER(mp_send_expression, civ3::net::send_expression);
CIV3_ADAPTER(mp_send_preferences, civ3::net::send_preferences);
CIV3_ADAPTER(mp_send_wake_transported, civ3::net::send_wake_transported);
CIV3_ADAPTER(mp_send_research, civ3::net::send_research);
CIV3_ADAPTER(mp_send_check_elimination, civ3::net::send_check_elimination);
CIV3_ADAPTER(mp_send_diplomacy, civ3::net::send_diplomacy);
CIV3_ADAPTER(mp_send_pillage, civ3::net::send_pillage);
CIV3_ADAPTER(mp_send_unit_experience, civ3::net::send_unit_experience);
CIV3_ADAPTER(mp_send_unit_status, civ3::net::send_unit_status);
CIV3_ADAPTER(mp_send_attack, civ3::net::send_attack);
CIV3_ADAPTER(mp_send_end_deal_item, civ3::net::send_end_deal_item);
CIV3_ADAPTER(mp_send_drop_player, civ3::net::send_drop_player);
CIV3_ADAPTER(mp_send_landmass_rally, civ3::net::send_landmass_rally);
CIV3_ADAPTER(mp_send_rebase, civ3::net::send_rebase);
CIV3_ADAPTER(mp_make_bombard_tile, civ3::net::make_bombard_tile);
CIV3_ADAPTER(mp_make_government, civ3::net::make_government);
CIV3_ADAPTER(mp_make_unit_action, civ3::net::make_unit_action);
CIV3_ADAPTER(mp_make_despawn, civ3::net::make_despawn);
CIV3_ADAPTER(mp_make_capture, civ3::net::make_capture);
CIV3_ADAPTER(mp_despawn, civ3::net::despawn);
CIV3_ADAPTER(mp_unlock_technology, civ3::net::unlock_technology);
CIV3_ADAPTER(mp_send_abandon_city, civ3::net::send_abandon_city);
CIV3_ADAPTER(mp_send_pause, civ3::net::send_pause);
CIV3_ADAPTER(mp_un_election, civ3::net::un_election);
CIV3_ADAPTER(mp_save_game, civ3::net::save_game);
CIV3_ADAPTER(mp_send_build_city, civ3::net::send_build_city);
CIV3_ADAPTER(mp_send_city_owner, civ3::net::send_city_owner);
CIV3_ADAPTER(mp_send_end_turn, civ3::net::send_end_turn);
CIV3_ADAPTER(mp_send_production, civ3::net::send_production);
CIV3_ADAPTER(mp_send_battle, civ3::net::send_battle);
CIV3_ADAPTER(mp_send_capture, civ3::net::send_capture);
CIV3_ADAPTER(mp_send_unit_moved, civ3::net::send_unit_moved);
CIV3_ADAPTER(mp_send_unit, civ3::net::send_unit);
CIV3_ADAPTER(mp_send_city, civ3::net::send_city);
CIV3_ADAPTER(mp_send_step, civ3::net::send_step);
CIV3_ADAPTER(unit_needs_war, civ3::net::unit_needs_war);
CIV3_ADAPTER(mp_send_unit_command, civ3::net::send_unit_command);
CIV3_ADAPTER(mp_send_bombard, civ3::net::send_bombard);
CIV3_ADAPTER(mp_send_join, civ3::net::send_join);
CIV3_ADAPTER(mp_send_air_action, civ3::net::send_air_action);
CIV3_ADAPTER(mp_send_deal, civ3::net::send_deal);
CIV3_ADAPTER(mp_send_audience, civ3::net::send_audience);
