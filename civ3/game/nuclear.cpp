// Nuclear strikes, their diplomatic consequences and SDI.

#include "civ3/game/city.h"
#include "civ3/game/game.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/random.h"
#include "civ3/game/tile.h"
#include "civ3/game/unit.h"
#include "civ3/override.h"

#include <algorithm>

CIV3_HAND_WRITTEN(is_multiplayer);
CIV3_HAND_WRITTEN(is_multiplayer_host);
CIV3_HAND_WRITTEN(player_declare_war);
CIV3_HAND_WRITTEN(player_roll_to_declare_war);
CIV3_HAND_WRITTEN(player_count_aggression);
CIV3_HAND_WRITTEN(player_civ_adjective);
CIV3_HAND_WRITTEN(text_param_string);
CIV3_HAND_WRITTEN(get_popup_form);
CIV3_HAND_WRITTEN(popup_show);
CIV3_RECOMPILED(unit_animate_nuke_blast);
CIV3_HAND_WRITTEN(main_screen_watches_unit_at);
CIV3_HAND_WRITTEN(main_screen_tile_on_screen);
CIV3_HAND_WRITTEN(unit_despawn);
CIV3_HAND_WRITTEN(unit_disembark);
CIV3_RECOMPILED(mp_despawn);
CIV3_RECOMPILED(mp_send_nuke);
CIV3_HAND_WRITTEN(city_has_unprotected_improvement);
CIV3_HAND_WRITTEN(city_add_or_remove_improvement);
CIV3_HAND_WRITTEN(city_remove_population);
CIV3_HAND_WRITTEN(colony_remove);
CIV3_HAND_WRITTEN(airfield_remove);
CIV3_HAND_WRITTEN(map_remove_radar_tower);
CIV3_HAND_WRITTEN(map_remove_outpost);
CIV3_HAND_WRITTEN(map_change_tile_terrain);
CIV3_HAND_WRITTEN(sight_reveal_tile);

namespace {

using civ3::Field;
using civ3::Player;
using civ3::Tile;
using civ3::Unit;
using civ3::biq::UnitType;
using rc::Cpu;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t plus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) + u32(b)); }
bool multiplayer(Cpu& c) { return static_cast<uint8_t>(civ3::call(c, civ3_is_multiplayer)) != 0; }
int32_t screen(const Cpu& c) { return Field<int32_t>(c.mem, civ3::globals::screen_player); }
uint32_t player_id(const Cpu& c, int32_t p) {
	return Field<uint32_t>(c.mem, civ3::globals::players_id + u32(p) * sizeof(civ3::PlayerLayout));
}
bool alive(const Cpu& c, int32_t p) { return civ3::the_game(c).player_bits() & (1u << (player_id(c, p) & 31)); }
bool human(const Cpu& c, int32_t p) { return civ3::the_game(c).human_players() & (1u << (player_id(c, p) & 31)); }
bool ours_to_send(Cpu& c, Unit u) {
	return u.owner() == screen(c) || (static_cast<uint8_t>(civ3::call(c, civ3_is_multiplayer_host)) && !human(c, u.owner()));
}
bool allied(const Cpu& c, int32_t p, int32_t q) {
	return Field<uint32_t>(c.mem, civ3::globals::players_treaties + u32(p) * sizeof(civ3::PlayerLayout) + u32(q) * 4) & 4;
}
bool at_war(const Cpu& c, int32_t p, int32_t q) {
	return Field<uint8_t>(c.mem, civ3::globals::players_at_war + u32(p) * sizeof(civ3::PlayerLayout) + u32(q)) != 0;
}
void declare(Cpu& c, int32_t p, int32_t q, uint32_t reason) {
	civ3::call_method(c, civ3_player_declare_war, civ3::player(c, u32(p)).addr, {u32(q), reason});
}
void detach(Cpu& c, Unit u) {
	if (u.container() != -1) civ3::call_method(c, civ3_unit_disembark, u.addr, {~0u, ~0u});
}
void remove_unit(Cpu& c, Unit u) {
	if (multiplayer(c))
		civ3::call_method(c, civ3_mp_despawn, civ3::globals::mp_object, {u32(u.id()), 0, 0, 0, 0, 0});
	else
		civ3::call_method(c, civ3_unit_despawn, u.addr, {0, 0, 0, 0, 0, 0, 0});
}
bool watches(Cpu& c, Unit u, int32_t x, int32_t y) {
	return static_cast<uint8_t>(civ3::call_method(c, civ3_main_screen_watches_unit_at, civ3::globals::main_screen, {u32(x), u32(y), u.addr})) != 0;
}
int32_t draw(Cpu& c, uint32_t n) { return civ3::direct<civ3::random::draw>(c, civ3::the_game(c).random(), n); }
UnitType type_of(const Cpu& c, Unit u) {
	return civ3::Ptr<UnitType>(c.mem, civ3::globals::scenario_unit_types)[u32(u.type())];
}
int32_t hit_points(Cpu& c, Unit u) {
	return std::clamp(plus(civ3::direct<civ3::units::max_hit_points>(c, u), -u.damage()), 0, 9999);
}
bool has(Cpu& c, Tile t, uint32_t slot) {
	return static_cast<uint8_t>(civ3::call_virtual(c, t.addr, slot, {0})) != 0;
}
void flags(Cpu& c, Tile t, uint32_t slot, uint32_t mask, int32_t x = -1, int32_t y = -1) {
	civ3::call_virtual(c, t.addr, slot, {0, mask, u32(x), u32(y)});
}
int32_t building(Cpu& c, Tile t) {
	return static_cast<int16_t>(civ3::call_virtual(c, t.addr, Tile::get_building));
}
// Both callers pass addresses of these offsets; the rest of their local
// frames is dead. Calls under the two live slots cannot overwrite them.
template <class Visit>
void blast_area(Cpu& c, int32_t x, int32_t y, Visit visit) {
	constexpr uint32_t depth = 8;
	const civ3::gaddr<int32_t> dx{c.esp - 8}, dy{c.esp - 4};
	for (int32_t n = 0; n < 9; ++n) {
		civ3::direct_at<civ3::map::neighbor_offset>(c, depth, n, dx, dy);
		const int32_t nx = civ3::direct_at<civ3::map::wrap_x>(c, depth, civ3::the_map(c), plus(x, Field<int32_t>(c.mem, dx.addr)));
		const int32_t ny = civ3::direct_at<civ3::map::wrap_y>(c, depth, civ3::the_map(c), plus(y, Field<int32_t>(c.mem, dy.addr)));
		if (civ3::direct<civ3::map::in_bounds>(c, civ3::the_map(c), nx, ny)) visit(nx, ny);
	}
}

} // namespace

namespace civ3::units {

bool prepare_nuke(Cpu& c, Unit u, int32_t x, int32_t y) {
	for (uint32_t p = 0; p < 32; ++p) Field<uint8_t>(c.mem, globals::nuke_victims + p) = 0;
	blast_area(c, x, y, [&](int32_t nx, int32_t ny) {
		const Tile t = direct<map::tile_at>(c, nx, ny);
		const uint32_t territory = static_cast<uint8_t>(call_virtual(c, t.addr, Tile::get_territory));
		if (territory != 0 && territory != u32(u.owner())) Field<uint8_t>(c.mem, globals::nuke_victims + territory) = 1;
		const int32_t holder = direct<map::holder_at>(c, nx, ny, u.owner(), false);
		if (holder > 0 && holder != u.owner()) Field<uint8_t>(c.mem, globals::nuke_victims + u32(holder)) = 1;
	});
	for (int32_t p = 1; p < 32; ++p)
		if (alive(c, p) && Field<uint8_t>(c.mem, globals::nuke_victims + u32(p)) && !multiplayer(c) &&
		    !direct<confirm_war>(c, u, p, true)) return false;
	return true;
}

void nuke(Cpu& c, Unit u, int32_t x, int32_t y) {
	if (!direct<prepare_nuke>(c, u, x, y)) return;
	call(c, civ3_get_popup_form);
	const int32_t roll = draw(c, 4);
	if (multiplayer(c)) u.status() |= 4;
	int32_t sdi = -1;
	for (int32_t p = 1; p < 32; ++p) {
		if (!alive(c, p) || !Field<uint8_t>(c.mem, globals::nuke_victims + u32(p))) continue;
		if (multiplayer(c) && !allied(c, p, u.owner())) declare(c, u.owner(), p, 0);
		direct<may_declare_war>(c, u, p, true);
		if (direct<players::count_wonders_with_small_flag>(c, player(c, u32(p)), 0x40, City{c, 0}) > 0) {
			sdi = p;
			// The first SDI owner ends this loop, including the war handling.
			break;
		}
	}
	for (int32_t p = 1; p < 32; ++p) {
		if (!alive(c, p)) continue;
		if (Field<uint8_t>(c.mem, globals::nuke_victims + u32(p))) {
			Field<int32_t>(c.mem, (globals::players_relations + 4 * 11) + u32(p) * sizeof(PlayerLayout) + u32(u.owner()) * 19 * 4) += 1;
			continue;
		}
		for (int32_t q = 1; q < 32; ++q) {
			if (!alive(c, q) || !Field<uint8_t>(c.mem, globals::nuke_victims + u32(q)) || at_war(c, p, q)) continue;
			Field<int32_t>(c.mem, (globals::players_relations + 4 * 12) + u32(p) * sizeof(PlayerLayout) + u32(u.owner()) * 19 * 4) += 1;
			if (!human(c, p) && (Field<uint32_t>(c.mem, globals::players_contact + u32(p) * sizeof(PlayerLayout) + u32(u.owner()) * 4) & 1) &&
			    static_cast<uint8_t>(call_method(c, civ3_player_roll_to_declare_war, player(c, u32(p)).addr, {u32(u.owner())})) &&
			    !allied(c, p, u.owner())) declare(c, p, u.owner(), 1);
			break;
		}
	}
	direct<animate_nuke_launch>(c, u);
	const bool intercepted = sdi != -1 && roll != 0;
	if (!multiplayer(c)) {
		if (intercepted) direct<nuke_intercepted>(c, u, x, y, sdi, gaddr<uint8_t>{globals::nuke_victims});
		else direct<nuke_blast>(c, u, x, y, gaddr<uint8_t>{globals::nuke_victims});
		return;
	}
	detach(c, u);
	if (watches(c, u, x, y)) {
		if (intercepted) direct<animate_sdi>(c, u, x, y);
		else call_method(c, civ3_unit_animate_nuke_blast, u.addr, {u32(x), u32(y)});
	}
	if (ours_to_send(c, u))
		call_method(c, civ3_mp_send_nuke, globals::mp_object, {u32(u.id()), u32(x), u32(y), u32(sdi), globals::nuke_victims, u32(roll)});
}

void nuke_intercepted(Cpu& c, Unit u, int32_t x, int32_t y, int32_t sdi, gaddr<uint8_t> victims) {
	const uint32_t popup = call(c, civ3_get_popup_form);
	if (!multiplayer(c)) {
		detach(c, u);
		if (watches(c, u, x, y)) direct<animate_sdi>(c, u, x, y);
		remove_unit(c, u);
	} else {
		call_method(c, civ3_mp_despawn, globals::mp_object, {u32(u.id()), 0, 0, 0, 0, 0});
	}
	uint32_t key;
	if (u.owner() == screen(c)) {
		key = globals::str_our_nuke_failed;
	} else {
		if (!Field<uint8_t>(c.mem, victims.addr + u32(screen(c)))) return;
		const bool defended = direct<players::count_wonders_with_small_flag>(c, player(c, u32(screen(c))), 0x40, City{c, 0}) > 0;
		const uint32_t attacker = call_method(c, civ3_player_civ_adjective, player(c, u32(u.owner())).addr, {~0u, ~0u});
		call(c, civ3_text_param_string, {0, attacker, ~0u, ~0u});
		if (!defended) {
			const uint32_t protector = call_method(c, civ3_player_civ_adjective, player(c, u32(sdi)).addr, {~0u, ~0u});
			call(c, civ3_text_param_string, {1, protector, ~0u, ~0u});
		}
		key = defended ? globals::str_their_nuke_failed_by_us : globals::str_their_nuke_failed_by_others;
	}
	call_virtual(c, popup, 0x170, {globals::script_path, key, ~0u, 0, multiplayer(c) ? 0x4000u : 0u, 0});
	call_method(c, civ3_popup_show, popup, {0, 0});
}

void nuke_blast(Cpu& c, Unit u, int32_t x, int32_t y, gaddr<uint8_t> victims) {
	if (!multiplayer(c)) {
		detach(c, u);
		if (watches(c, u, x, y)) call_method(c, civ3_unit_animate_nuke_blast, u.addr, {u32(x), u32(y)});
		remove_unit(c, u);
	} else if (ours_to_send(c, u)) {
		remove_unit(c, u);
	}
	the_game(c).nuclear_events() += 1;
	if (const City city = direct<map::city_at>(c, x, y)) {
		for (int32_t b = 0; b < Field<int32_t>(c.mem, globals::scenario_building_count); ++b)
			if (static_cast<uint8_t>(call_method(c, civ3_city_has_unprotected_improvement, city.addr, {u32(b)})) && draw(c, 2) == 0)
				call_method(c, civ3_city_add_or_remove_improvement, city.addr, {u32(b), 0, 0});
	}
	blast_area(c, x, y, [&](int32_t nx, int32_t ny) {
		if (const City city = direct<map::city_at>(c, nx, ny); city && city.population().size() > 1)
			call_method(c, civ3_city_remove_population, city.addr, {u32(nx == x && ny == y ? city.population().size() / 2 : 1), ~0u, 0});
		const Tile t = direct<map::tile_at>(c, nx, ny);
		if (direct<tile::has_colony>(c, t)) {
			const uint32_t colony = IdList(c, globals::colony_list).object(building(c, t));
			if (colony) call_method(c, civ3_colony_remove, colony, {1});
		}
		if (has(c, t, Tile::has_airfield)) {
			for (int32_t id = 0; id <= the_unit_list(c).last(); ++id) {
				const Unit aircraft = find_unit(the_unit_list(c), id);
				if (aircraft && aircraft.x() == nx && aircraft.y() == ny && type_of(c, aircraft).unit_class() == UnitType::air)
					remove_unit(c, aircraft);
			}
			const uint32_t base = IdList(c, globals::airbase_list).object(building(c, t));
			if (base) call_method(c, civ3_airfield_remove, base, {1});
		}
		if (has(c, t, Tile::has_radar)) call_method(c, civ3_map_remove_radar_tower, globals::map, {u32(nx), u32(ny)});
		if (has(c, t, Tile::has_outpost)) call_method(c, civ3_map_remove_outpost, globals::map, {u32(nx), u32(ny)});
		if (has(c, t, Tile::has_camp)) {
			flags(c, t, Tile::clear_flags, 0x80);
			const int16_t tribe = static_cast<int16_t>(call_virtual(c, t.addr, Tile::get_barbarian_tribe));
			the_game(c).unknown_070()[u32(tribe)] = 0;
			call_virtual(c, t.addr, Tile::set_barbarian_tribe, {~0u});
		}
		if (!direct<tile::has_city>(c, t)) flags(c, t, Tile::clear_flags, 3, nx, ny);
		flags(c, t, Tile::clear_flags, 0x3c);
		if (!direct<tile::has_city>(c, t) && !direct<tile::is_water>(c, t)) flags(c, t, Tile::set_flags, 0x40, nx, ny);
		for (int32_t id = 0; id <= the_unit_list(c).last(); ++id) {
			const Unit target = find_unit(the_unit_list(c), id);
			if (!target || target.x() != nx || target.y() != ny || direct<has_ability>(c, target, 0x10)) continue;
			const Unit container = find_unit(the_unit_list(c), target.container());
			if (container && direct<has_ability>(c, container, 0x12)) continue;
			const int32_t kind = type_of(c, target).unit_class();
			if (direct<defence_strength>(c, target) > 0 &&
			    !((kind == UnitType::land || kind == UnitType::sea) && hit_points(c, target) < 2) && draw(c, 3) == 0) {
				if (target.state() != Unit::fortified && target.state() != 0xf) direct<set_state>(c, target, 0);
				const int32_t left = std::max(hit_points(c, target) / 2, 1);
				target.damage() = std::max(plus(direct<max_hit_points>(c, target), -left), 0);
			} else {
				remove_unit(c, target);
			}
		}
		const int32_t terrain = static_cast<int32_t>(call_virtual(c, t.addr, Tile::terrain_rule_74));
		if (terrain != -1 && terrain < 4)
			call_method(c, civ3_map_change_tile_terrain, globals::map, {u32(terrain), u32(nx), u32(ny)});
		call_method(c, civ3_sight_reveal_tile, player(c, u32(u.owner())).addr, {u32(nx), u32(ny)});
	});
	for (int32_t p = 1; p < 32; ++p)
		if (alive(c, p) && Field<uint8_t>(c.mem, victims.addr + u32(p)))
			call_method(c, civ3_player_count_aggression, player(c, u32(u.owner())).addr, {u32(p), 8});
	if (static_cast<uint8_t>(call_method(c, civ3_main_screen_tile_on_screen, globals::main_screen, {u32(x), u32(y), 0, 0})) &&
	    (direct<map::tile_at>(c, x, y).explored() & (1u << (player_id(c, screen(c)) & 31))))
		Field<uint8_t>(c.mem, globals::map_redraw) = 1;
}

} // namespace civ3::units

CIV3_ADAPTER(unit_prepare_nuke, civ3::units::prepare_nuke);
CIV3_ADAPTER(unit_nuke, civ3::units::nuke);
CIV3_ADAPTER(unit_nuke_intercepted, civ3::units::nuke_intercepted);
CIV3_ADAPTER(unit_nuke_blast, civ3::units::nuke_blast);
