// A player's new unit (player_spawn_unit): its place in the unit list, its
// fields set as a new unit's (unit_init), the player's counts of it, its
// animation, a great leader's name, and its move onto its tile.
//
// The spawn's arguments' slots, which its `ret` pops, hold what the
// original leaves in them: its type after a person's choice of its base
// type's strategy, and the cursor it puts back.
#include "platform/input.h"
#include "civ3/crt/runtime.h"
#include "civ3/game/biq/civilization.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/game.h"
#include "civ3/game/id_list.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/scenario.h"
#include "civ3/game/unit.h"
#include "civ3/net/mp_queries.h"
#include "civ3/guest/override.h"

CIV3_HAND_WRITTEN(operator_new);
#include "civ3/ui/main_screen.h"

#include <cstring>

CIV3_HAND_WRITTEN(unit_base_construct);
CIV3_HAND_WRITTEN(unit_construct);
CIV3_HAND_WRITTEN(unit_animation_path);
CIV3_HAND_WRITTEN(unit_art_load_animation);
CIV3_HAND_WRITTEN(animation_set_position);
CIV3_HAND_WRITTEN(animation_hold_position);
CIV3_HAND_WRITTEN(is_multiplayer);

namespace {

using civ3::Field;
using civ3::IdList;
using civ3::Player;
using civ3::Unit;
using civ3::UnitIdList;
using civ3::UnitIdNode;
using civ3::biq::Civilization;
using civ3::biq::UnitType;
using rc::Cpu;
namespace globals = civ3::globals;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

UnitType type_of(const Cpu& c, int32_t t) { return civ3::Ptr<UnitType>(c.mem, globals::scenario_unit_types)[u32(t)]; }
Civilization race_of(const Cpu& c, const Player& p) {
	return civ3::Ptr<Civilization>(c.mem, globals::scenario_civilizations)[u32(p.race())];
}

// The units the list may hold, and the size of a unit.
constexpr int32_t most_units = 0x2000;
constexpr uint32_t unit_size = 0x404;
// The strategies whose variant of a type a person's new unit takes:
// defence, air defence and naval missile transport (bits 1, 7 and 17).
constexpr uint32_t person_strategies = 0x82, person_strategies_high = 0x20000;
// The strategies the player counts its units by.
constexpr int32_t counted_strategies = 20;
// IDC_WAIT.
constexpr uint32_t idc_wait = 0x7f02;
// A barbarian's tribe where it is spawned with none.
constexpr int32_t barbarian_tribe = 0x4b;

// A string appended to the temporary text, as the original's strcat.
void append(Cpu& c, uint32_t s) {
	civ3::guest_strcat(c, globals::temp_str, s);
}

} // namespace

namespace civ3::units {

void init(rc::Cpu& c, Unit u, int32_t id, int32_t type, int32_t owner, int32_t tribe) {
	constexpr uint32_t depth = 0x10;
	if (owner == 0 && tribe == -1) tribe = barbarian_tribe;
	u.id() = id;
	u.x() = -1;
	u.y() = -1;
	u.previous_x() = -1;
	u.previous_y() = -1;
	u.spent() = 0;
	u.owner() = owner;
	u.barbarian_tribe() = tribe;
	u.race() = Field<int32_t>(c.mem, globals::players_race + u32(owner) * uint32_t{sizeof(Player::Layout)});
	u.type() = type;
	u.experience() = 1;
	u.status() = 0;
	u.damage() = 0;
	u.moves_used() = 0;
	u.job_progress() = 0;
	u.job() = -1;
	u.container() = -1;
	u.selected() = 0;
	u.automated() = 0;
	u.unknown_24d() = 0;
	u.unknown_24e() = 0;
	u.unknown_1dc() = 0;
	u.group_move() = 0;
	u.unknown_24f() = 0;
	u.unknown_250() = 0;
	u.moving() = 0;
	u.captive_race() = -1;
	u.captive_type() = -1;
	u.unknown_1ed() = 0;
	u.recon_x() = -1;
	u.recon_y() = -1;
	u.bombard_x() = -1;
	u.bombard_y() = -1;
	rc::wr8(c.mem, u.name().addr, 0);
	u.goto_x() = -1;
	u.goto_y() = -1;
	u.target_x() = -1;
	u.target_y() = -1;
	u.path_length() = 0;
	u.escortee() = -1;
	u.ai_city() = -1;
	u.army_top_defender() = -1;
	u.army_size() = 0;
	u.old_escorter() = -1;
	// Its escorters let go of it, and its list reset. The original keeps
	// the index in the `tribe` argument's slot.
	const UnitEscorters e = u.escorters();
	const IdList units = the_unit_list(c);
	const auto size = [&] { return u32(static_cast<int32_t>(e.last().get() - e.first().get()) >> 2); };
	uint32_t i = 0;
	for (; rc::wr32(c.mem, c.esp + 0x10, i), e.first().get() && i < size(); ++i) {
		const int32_t escorter = e.first()[i];
		if (escorter == -1) continue;
		if (const Unit v = find_unit(units, escorter)) direct_at<set_escortee>(c, depth, v, -1);
	}
	direct_at<escorters_reset>(c, depth, e);
	rc::wr8(c.mem, u.name().addr, 0);
	u.record_version() = Unit::current_record_version;
	u.unknown_26c()[0] = Field<int32_t>(c.mem, globals::screen_width);
	u.unknown_26c()[1] = Field<int32_t>(c.mem, globals::screen_height);
	u.unknown_26c()[2] = 0;
	u.unknown_26c()[3] = 0;
	direct_at<set_state>(c, depth, u, 0);
	const MainScreen screen = the_main_screen(c);
	if (screen.turn_waiting() && owner == Field<int32_t>(c.mem, globals::screen_player))
		direct_at<ui::unit_id_list_insert_after>(c, depth, screen.selectable(), id, screen.cycle_cursor().get());
}

void set_leader_kind(rc::Cpu&, Unit u, int32_t kind) { u.leader_kind() = kind; }

// Whether it is a scientific leader: its type of ability 0x13 (or its
// army's units' type, asked after its own's), and its leader kind's bit.
bool is_scientific_leader(rc::Cpu& c, Unit u) {
	constexpr uint32_t depth = 8;
	const int32_t army = direct_at<army_type>(c, depth, u);
	const auto has = [&](int32_t type) { return direct_at<biq::unit_type::has_ability>(c, depth, type_of(c, type), UnitType::great_leader); };
	const bool kind = has(u.type()) || (army != -1 && has(army));
	return kind && (u.leader_kind() & Unit::scientific_leader) != 0;
}

} // namespace civ3::units

namespace civ3::ui {

int32_t unit_id_list_insert(rc::Cpu& c, UnitIdList list, int32_t id, uint32_t before) {
	// A node of `id` before `before`, or at the front where `before` is none
	// or the first.
	const auto node = [&] {
		const uint32_t at = call_at(c, 0xc, civ3_operator_new, {uint32_t{sizeof(UnitIdNode::Layout)}});
		if (!at) return at;
		const UnitIdNode n(c.mem, at);
		n.vtable() = globals::unit_id_node_vtable;
		n.id() = id;
		n.next() = 0;
		n.prev() = 0;
		return at;
	};
	if (before && UnitIdNode(c.mem, before).prev()) {
		const UnitIdNode after(c.mem, before);
		const uint32_t at = node();
		const UnitIdNode n(c.mem, at);
		UnitIdNode(c.mem, after.prev()).next() = at;
		n.prev() = after.prev();
		after.prev() = at;
		n.next() = before;
	} else {
		const uint32_t at = node();
		if (const uint32_t first = list.first()) {
			UnitIdNode(c.mem, first).prev() = at;
			UnitIdNode(c.mem, at).next() = list.first();
			list.first() = at;
		} else {
			list.last() = at;
			list.first() = at;
		}
	}
	return list.count() += 1;
}

int32_t unit_id_list_insert_after(rc::Cpu& c, UnitIdList list, int32_t id, uint32_t after) {
	const auto node = [&] {
		const uint32_t at = call_at(c, 0xc, civ3_operator_new, {uint32_t{sizeof(UnitIdNode::Layout)}});
		if (!at) return at;
		const UnitIdNode n(c.mem, at);
		n.vtable() = globals::unit_id_node_vtable;
		n.id() = id;
		n.next() = 0;
		n.prev() = 0;
		return at;
	};
	if (after && UnitIdNode(c.mem, after).next()) {
		const UnitIdNode before(c.mem, after);
		const uint32_t at = node();
		const UnitIdNode n(c.mem, at);
		UnitIdNode(c.mem, before.next()).prev() = at;
		n.next() = before.next();
		before.next() = at;
		n.prev() = after;
	} else {
		const uint32_t at = node();
		if (const uint32_t last = list.last()) {
			UnitIdNode(c.mem, last).next() = at;
			UnitIdNode(c.mem, at).prev() = list.last();
			list.last() = at;
		} else {
			list.first() = at;
			list.last() = at;
		}
	}
	return list.count() += 1;
}

} // namespace civ3::ui

namespace civ3::players {

void name_leader(rc::Cpu& c, Player p, Unit u) {
	if (!u) return;
	rc::wr8(c.mem, globals::temp_str, 0);
	const Civilization race = race_of(c, p);
	const auto pick = [&](Field<int32_t> next, uint32_t names, int32_t count) {
		append(c, names + u32(next) * uint32_t{sizeof(biq::LeaderName::Layout)});
		if (count == 0) divide_error(c, "player_name_leader");
		next = (next + 1) % count;
	};
	if (static_cast<uint8_t>(call_method(c, civ3_unit_is_scientific_leader, u.addr)) && race.scientific_leader_count() > 0)
		pick(p.next_scientific_leader(), race.scientific_leaders().get(), race.scientific_leader_count());
	else
		pick(p.next_military_leader(), race.military_leaders().get(), race.military_leader_count());
	civ3::guest_copy(c, u.name().addr, globals::temp_str, std::strlen(ptr(c, globals::temp_str)) + 1);
}

Unit spawn_unit(rc::Cpu& c, Player p, int32_t type, int32_t x, int32_t y, int32_t tribe, int32_t id, uint8_t occupied_ok,
                int32_t leader_kind, int32_t race) {
	constexpr uint32_t depth = 0x20;
	Field<int32_t> type_slot(c.mem, c.esp + 4), other_slot(c.mem, c.esp + 0x18);
	const IdList units = the_unit_list(c);
	if (units.last() - units.free_count() + 1 >= most_units) return {c.mem, 0};
	if (type == -1) return {c.mem, 0};
	const int32_t occupier = direct_at<map::occupier_at>(c, depth, x, y, -1, true);
	if (occupier != -1 && occupier != p.id() && !occupied_ok) return {c.mem, 0};
	// The unit list's insert, inlined: at `id`, the new unit constructed
	// with unit_construct inlined; for -1, by unit_construct.
	const bool given = id >= 0;
	const uint32_t obj = id_list::insert(c, depth, units, id, [&]() -> uint32_t {
		const uint32_t at = call_at(c, depth, civ3_operator_new, {unit_size});
		other_slot = static_cast<int32_t>(at);
		if (!at) return 0;
		if (given) {
			const Unit u(c, at);
			method_at(c, depth, civ3_unit_base_construct, u.addr);
			u.io().vtable() = globals::unit_vtable;
			u.item_vtable() = globals::unit_item_vtable;
		} else {
			method_at(c, depth, civ3_unit_construct, at);
		}
		return at;
	});
	const Unit u(c.mem, obj);
	if (!u) return u;
	const int32_t owner = p.id();
	other_slot = owner;
	// A person's unit takes its type's base type, and of the base's
	// strategies the first that defends.
	if ((1u << (u32(owner) & 31)) & the_game(c).human_players()) {
		if (const int32_t base = type_of(c, type).base_type(); base != -1) type = base;
		for (int32_t d = 0; d < Field<int32_t>(c.mem, globals::scenario_unit_type_count); ++d) {
			if (d != type && type_of(c, d).base_type() != type) continue;
			const uint32_t s = type_of(c, d).ai_strategies();
			if ((s & person_strategies) || (s & person_strategies_high)) {
				type = d;
				break;
			}
		}
		type_slot = type;
	}
	direct_at<units::init>(c, depth, u, id, type, owner, tribe);
	direct_at<units::set_leader_kind>(c, depth, u, leader_kind);
	the_game(c).unit_count() += 1;
	p.unit_count() += 1;
	// A military unit: of attack or defence, a bombard's without ability 3,
	// ability 0x10, or a bombard's with ability 3, asked in this order.
	bool military = direct_at<units::attack_strength>(c, depth, u) > 0 || direct_at<units::defence_strength>(c, depth, u) > 0;
	if (!military) {
		const auto bombard = [&] { return type_of(c, u.type()).bombard_strength() > 0; };
		if (bombard() && !direct_at<units::has_ability>(c, depth, u, UnitType::cruise_missile)) military = true;
		else if (direct_at<units::has_ability>(c, depth, u, UnitType::nuclear)) military = true;
		else military = bombard() && direct_at<units::has_ability>(c, depth, u, UnitType::cruise_missile);
	}
	if (military) p.military_unit_count() += 1;
	for (int32_t s = 0; s < counted_strategies; ++s)
		if (type_of(c, type).ai_strategies() & (1u << s)) p.units_by_strategy()[u32(s)] += 1;
	p.unit_type_counts()[u32(type)] += 1;
	if (direct_at<biq::unit_type::has_ability>(c, depth, type_of(c, type), UnitType::army)) p.army_count() += 1;
	const uint32_t cursor = civ3::platform_at<platform::input::cursor>(c, depth);
	other_slot = static_cast<int32_t>(cursor);
	civ3::platform_at<platform::input::set_cursor>(c, depth, civ3::platform_at<platform::input::load_cursor>(c, depth, 0, idc_wait));
	if (race != -1) u.race() = race;
	method_at(c, depth, civ3_unit_animation_path, globals::scenario, {u.addr, u32(p.era()), globals::temp_str, u32(owner)});
	const Animation a = u.animation();
	method_at(c, depth, civ3_unit_art_load_animation, globals::unit_art, {globals::temp_str, a.addr, u32(u.owner()), ~0u, 1, 1});
	if (a.holds_art()) {
		a.tile_y() = y;
		a.tile_x() = x;
		const auto halved = [](uint32_t bits) {
			const auto v = static_cast<int32_t>(bits);
			return static_cast<int32_t>(u32(v) - u32(v >> 31)) >> 1;
		};
		method_at(c, depth, civ3_animation_set_position, a.addr, {u32(halved(u32(x) << 7)), u32(halved(u32(y) << 6))});
		method_at(c, depth, civ3_animation_hold_position, a.addr);
		a.object().set(u.addr);
	}
	if (direct_at<units::has_ability>(c, depth, u, UnitType::king)) {
		// The leader's title, a space and the leader's name, as
		// player_leader_title and player_leader_name give them (inlined).
		rc::wr8(c.mem, globals::temp_str, 0);
		append(c, leader_title_text(c, p).addr);
		rc::wr16(c.mem, globals::temp_str + u32(static_cast<int32_t>(std::strlen(ptr(c, globals::temp_str)))),
		         rc::rd16(c.mem, globals::str_space));
		append(c, leader_name_text(c, p).addr);
		civ3::guest_copy(c, u.name().addr, globals::temp_str, std::strlen(ptr(c, globals::temp_str)) + 1);
	} else if (direct_at<units::is_leader>(c, depth, u)) {
		direct_at<name_leader>(c, depth, p, u);
	}
	direct_at<units::move>(c, depth, u, x, y);
	if (static_cast<uint8_t>(call_at(c, depth, civ3_is_multiplayer)))
		direct_at<net::forget_unit>(c, depth, the_mp_object(c), u.id());
	civ3::platform_at<platform::input::set_cursor>(c, depth, cursor);
	return u;
}

} // namespace civ3::players

CIV3_ADAPTER(player_spawn_unit, civ3::players::spawn_unit);
CIV3_ADAPTER(player_name_leader, civ3::players::name_leader);
CIV3_ADAPTER(unit_init, civ3::units::init);
CIV3_ADAPTER(unit_set_leader_kind, civ3::units::set_leader_kind);
CIV3_ADAPTER(unit_is_scientific_leader, civ3::units::is_scientific_leader);
CIV3_ADAPTER(unit_id_list_insert_after, civ3::ui::unit_id_list_insert_after);
CIV3_ADAPTER(unit_id_list_insert, civ3::ui::unit_id_list_insert);

// Appends a node holding `id` to the tail of a UnitIdList (0x0047a780) and
// returns its new count.
CIV3_THISCALL(unit_id_list_append, 1) {
	const UnitIdList list(c.mem, c.ecx);
	const uint32_t at = civ3::direct<civ3::crt::operator_new>(c, sizeof(UnitIdNode::Layout)).addr;
	if (at) {
		const UnitIdNode n(c.mem, at);
		n.vtable() = globals::unit_id_node_vtable;
		n.id() = static_cast<int32_t>(A(0));
		n.next() = 0;
		n.prev() = 0;
	}
	if (const uint32_t last = list.last()) {
		UnitIdNode(c.mem, last).next() = at;
		UnitIdNode(c.mem, at).prev() = list.last();
		list.last() = at;
	} else {
		list.first() = at;
		list.last() = at;
	}
	return static_cast<uint32_t>(list.count() += 1);
}

// Scalar deleting destructors of a UnitIdNode (0x0047a7e0) and UnitIdList
// (0x0047a800).
CIV3_THISCALL(unit_id_node_delete, 1) {
	const UnitIdNode node(c.mem, c.ecx);
	node.vtable() = globals::unit_id_node_vtable;
	if (A(0) & 1) civ3::direct<civ3::crt::operator_delete>(c, civ3::gaddr<void>(node.addr));
	return node.addr;
}

CIV3_THISCALL(unit_id_list_delete, 1) {
	const UnitIdList list(c.mem, c.ecx);
	list.vtable() = globals::unit_ids_vtable;
	for (uint32_t cur = list.first(); cur;) {
		const uint32_t next = UnitIdNode(c.mem, cur).next();
		civ3::call_virtual(c, cur, 0, {1});
		cur = next;
	}
	list.first() = 0;
	list.last() = 0;
	list.count() = 0;
	if (A(0) & 1) civ3::direct<civ3::crt::operator_delete>(c, civ3::gaddr<void>(list.addr));
	return list.addr;
}
