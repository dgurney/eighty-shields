// A player's new unit (player_spawn_unit): its place in the unit list, its
// fields set as a new unit's (unit_init), the player's counts of it, its
// animation, a great leader's name, and its move onto its tile.
//
// The spawn's arguments' slots, which its `ret` pops, hold what the
// original leaves in them: its type after a person's choice of its base
// type's strategy, and the cursor it puts back.
#include "civ3/guest/bytes.h"
#include "civ3/engine/animation.h"
#include "civ3/engine/unit_art.h"
#include "civ3/engine/files.h"
#include "civ3/engine/native/animation.h"
#include "civ3/guest/frame.h"
#include "civ3/net/multiplayer.h"
#include "civ3/source_literals.h"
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

#include "civ3/ui/main_screen.h"

#include <cstring>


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

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

UnitType type_of(const Cpu& c, int32_t t) { return civ3::the_scenario(c).unit_types()[u32(t)]; }
Civilization race_of(const Cpu& c, const Player& p) {
	return civ3::the_scenario(c).civilizations()[u32(p.race())];
}

// The units the list may hold, and the size of a unit.
constexpr int32_t most_units = 0x2000;
constexpr uint32_t unit_size = sizeof(civ3::UnitLayout);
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
void append(Cpu& c, civ3::gaddr<const char> s) {
	civ3::bytes_of(civ3::temp_str(c)).strcat(civ3::Bytes(c, s));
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
	u.race() = civ3::player(c, u32(owner)).race();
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
	u.name().bytes()[0] = 0;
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
	const auto size = [&] { return u32(e.last().get().elements_since(e.first().get())); };
	uint32_t i = 0;
	for (; e.first().get() && i < size(); ++i) {
		const int32_t escorter = e.first()[i];
		if (escorter == -1) continue;
		if (const Unit v = find_unit(units, escorter)) direct_at<set_escortee>(c, depth, v, -1);
	}
	direct_at<escorters_reset>(c, depth, e);
	u.name().bytes()[0] = 0;
	u.record_version() = Unit::current_record_version;
	u.unknown_26c()[0] = civ3::the_scenario(c).screen_width();
	u.unknown_26c()[1] = civ3::the_scenario(c).screen_height();
	u.unknown_26c()[2] = 0;
	u.unknown_26c()[3] = 0;
	// The original calls set_state(0) before anything sets u.state()
	// (Unit+0x64): stale heap bytes of 0 return early (skipping the idle
	// animation reset) and 0x10 (Unit::go_to) takes the go-to branch for
	// the screen player's unit. Start at -1 ("no state yet") so
	// set_state(0) neither returns early nor takes the go-to branch
	// (docs/re/departures.md, "A new unit's state").
	u.state() = -1;
	direct_at<set_state>(c, depth, u, 0);
	const MainScreen screen = the_main_screen(c);
	if (screen.turn_waiting() && owner == civ3::the_main_screen(c).screen_player())
		direct_at<ui::unit_id_list_insert_after>(c, depth, screen.selectable(), id, *screen.cycle_cursor());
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

int32_t unit_id_list_insert(rc::Cpu& c, UnitIdList list, int32_t id, UnitIdNode before) {
	// A node of `id` before `before`, or at the front where `before` is none
	// or the first.
	const auto node = [&] {
		const UnitIdNode at(c, civ3::direct_at<civ3::crt::operator_new>(c, 0xc, uint32_t{sizeof(UnitIdNode::Layout)}).as<UnitIdNode>());
		if (!at) return at;
		const UnitIdNode n = at;
		n.vtable() = CIV3_VTABLE(unit_id_node_vtable);
		n.id() = id;
		n.next() = nullptr;
		n.prev() = nullptr;
		return at;
	};
	if (before && before.prev()) {
		const UnitIdNode after = before;
		const UnitIdNode at = node();
		const UnitIdNode n = at;
		after.prev()->next() = at;
		n.prev() = after.prev();
		after.prev() = at;
		n.next() = before;
	} else {
		const UnitIdNode at = node();
		if (const UnitIdNode first = *list.first()) {
			first.prev() = at;
			at.next() = list.first();
			list.first() = at;
		} else {
			list.last() = at;
			list.first() = at;
		}
	}
	return list.count() += 1;
}

int32_t unit_id_list_insert_after(rc::Cpu& c, UnitIdList list, int32_t id, UnitIdNode after) {
	const auto node = [&] {
		const UnitIdNode at(c, civ3::direct_at<civ3::crt::operator_new>(c, 0xc, uint32_t{sizeof(UnitIdNode::Layout)}).as<UnitIdNode>());
		if (!at) return at;
		const UnitIdNode n = at;
		n.vtable() = CIV3_VTABLE(unit_id_node_vtable);
		n.id() = id;
		n.next() = nullptr;
		n.prev() = nullptr;
		return at;
	};
	if (after && after.next()) {
		const UnitIdNode before = after;
		const UnitIdNode at = node();
		const UnitIdNode n = at;
		before.next()->prev() = at;
		n.next() = before.next();
		before.next() = at;
		n.prev() = after;
	} else {
		const UnitIdNode at = node();
		if (const UnitIdNode last = *list.last()) {
			last.next() = at;
			at.prev() = list.last();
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
	civ3::temp_str(c).bytes()[0] = 0;
	const Civilization race = race_of(c, p);
	const auto pick = [&](Field<int32_t> next, gaddr<biq::LeaderName> names, int32_t count) {
		append(c, names.plus(next).as<const char>());
		if (count == 0) divide_error(c, "player_name_leader");
		next = (next + 1) % count;
	};
	if (civ3::direct<civ3::units::is_scientific_leader>(c, u) && race.scientific_leader_count() > 0)
		pick(p.next_scientific_leader(), race.scientific_leaders().get(), race.scientific_leader_count());
	else
		pick(p.next_military_leader(), race.military_leaders().get(), race.military_leader_count());
	civ3::bytes_of(u.name()).strcpy(civ3::bytes_of(civ3::temp_str(c)));
}

Unit spawn_unit(rc::Cpu& c, Player p, int32_t type, int32_t x, int32_t y, int32_t tribe, int32_t id, uint8_t occupied_ok,
                int32_t leader_kind, int32_t race) {
	civ3::storage_t<int32_t> other_slot_storage = static_cast<int32_t>(occupied_ok);
	int32_t type_slot_storage = type;
	constexpr uint32_t depth = 0x20;
	civ3::Local<int32_t> type_slot = civ3::local_view<int32_t>(type_slot_storage), other_slot = civ3::local_view<int32_t>(other_slot_storage);
	const IdList units = the_unit_list(c);
	if (units.last() - units.free_count() + 1 >= most_units) return Unit::none(c);
	if (type == -1) return Unit::none(c);
	const int32_t occupier = direct_at<map::occupier_at>(c, depth, x, y, -1, true);
	if (occupier != -1 && occupier != p.id() && !occupied_ok) return Unit::none(c);
	// The unit list's insert, inlined: at `id`, the new unit constructed
	// with unit_construct inlined; for -1, by unit_construct.
	const bool given = id >= 0;
	const Unit obj = units.at_address<Unit>(id_list::insert(c, depth, units, id, [&]() -> gaddr<void> {
		const Unit at(c, civ3::direct_at<civ3::crt::operator_new>(c, depth, unit_size).as<Unit>());
		// The original keeps it in the argument's slot, which holds the
		// owner's id later.
		if (!at) return nullptr;
		if (given) {
			const Unit u = at;
			direct_at<units::construct_base>(c, depth, u);
			u.io().vtable() = CIV3_VTABLE(unit_vtable);
			u.item_vtable() = CIV3_VTABLE(unit_item_vtable);
		} else {
			direct_at<units::construct>(c, depth, at);
		}
		return at.ptr();
	}));
	const Unit u = obj;
	if (!u) return u;
	const int32_t owner = p.id();
	other_slot = owner;
	// A person's unit takes its type's base type, and of the base's
	// strategies the first that defends.
	if ((1u << (u32(owner) & 31)) & the_game(c).human_players()) {
		if (const int32_t base = type_of(c, type).base_type(); base != -1) type = base;
		for (int32_t d = 0; d < civ3::the_scenario(c).unit_type_count(); ++d) {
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
	civ3::direct_at<civ3::units::animation_path>(c, depth, civ3::the_scenario(c),
		u, p.era(), civ3::temp_str(c).ptr(), owner);
	const Animation a = u.animation();
	civ3::direct_at<civ3::engine::unit_art_load_animation>(c, depth, civ3::the_unit_art(c),
		civ3::temp_str(c).ptr(), a, u.owner(), ~0u, 1, true);
	if (a.holds_art()) {
		a.tile_y() = y;
		a.tile_x() = x;
		const auto halved = [](uint32_t bits) {
			const auto v = static_cast<int32_t>(bits);
			return static_cast<int32_t>(u32(v) - u32(v >> 31)) >> 1;
		};
		civ3::direct_at<civ3::engine::animation_set_position>(c, depth, a,
			halved(u32(x) << 7), halved(u32(y) << 6));
		civ3::direct_at<civ3::engine::animation_hold_position>(c, depth, a);
		a.object().set(u.ptr());
	}
	if (direct_at<units::has_ability>(c, depth, u, UnitType::king)) {
		// The leader's title, a space and the leader's name, as
		// player_leader_title and player_leader_name give them (inlined).
		civ3::temp_str(c).bytes()[0] = 0;
		append(c, leader_title_text(c, p));
		civ3::bytes_of(civ3::temp_str(c)).strcat(::civ3::source_literals::str_space.get());
		append(c, leader_name_text(c, p));
		civ3::bytes_of(u.name()).strcpy(civ3::bytes_of(civ3::temp_str(c)));
	} else if (direct_at<units::is_leader>(c, depth, u)) {
		direct_at<name_leader>(c, depth, p, u);
	}
	direct_at<units::move>(c, depth, u, x, y);
	if (civ3::direct_at<civ3::net::is_multiplayer>(c, depth))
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
int32_t civ3::ui::unit_id_list_append(rc::Cpu& c, UnitIdList list, int32_t id) {
	const UnitIdNode at(c, civ3::direct<civ3::crt::operator_new>(c, sizeof(UnitIdNode::Layout)).as<UnitIdNode>());
	if (at) {
		const UnitIdNode n = at;
		n.vtable() = CIV3_VTABLE(unit_id_node_vtable);
		n.id() = id;
		n.next() = nullptr;
		n.prev() = nullptr;
	}
	if (const UnitIdNode last = *list.last()) {
		last.next() = at;
		at.prev() = list.last();
		list.last() = at;
	} else {
		list.first() = at;
		list.last() = at;
	}
	return list.count() += 1;
}

// Scalar deleting destructors of a UnitIdNode (0x0047a7e0) and UnitIdList
// (0x0047a800).
civ3::UnitIdNode civ3::ui::unit_id_node_delete(rc::Cpu& c, UnitIdNode node, uint32_t flags) {
	node.vtable() = CIV3_VTABLE(unit_id_node_vtable);
	if (flags & 1) civ3::direct<civ3::crt::operator_delete>(c, node.ptr());
	return node;
}

civ3::UnitIdList civ3::ui::unit_id_list_delete(rc::Cpu& c, UnitIdList list, uint32_t flags) {
	list.vtable() = CIV3_VTABLE(unit_ids_vtable);
	for (UnitIdNode cur = *list.first(); cur;) {
		const UnitIdNode next = *cur.next();
		cur.delete_with(c, 1);
		cur = next;
	}
	list.first() = nullptr;
	list.last() = nullptr;
	list.count() = 0;
	if (flags & 1) civ3::direct<civ3::crt::operator_delete>(c, list.ptr());
	return list;
}

CIV3_ADAPTER(unit_id_list_append, civ3::ui::unit_id_list_append);
CIV3_ADAPTER(unit_id_node_delete, civ3::ui::unit_id_node_delete);
CIV3_ADAPTER(unit_id_list_delete, civ3::ui::unit_id_list_delete);
