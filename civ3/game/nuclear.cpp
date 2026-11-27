// Nuclear strikes, their diplomatic consequences and SDI.

#include "civ3/ui/animator.h"
#include "civ3/guest/frame.h"
#include "civ3/engine/native/snippets.h"
#include "civ3/net/multiplayer.h"
#include "civ3/game/scenario.h"
#include "civ3/game/attitude.h"
#include "civ3/game/sight.h"
#include "civ3/ui/main_screen.h"
#include "civ3/ui/popup.h"
#include "civ3/guest/override.h"
#include "civ3/game/city.h"
#include "civ3/game/game.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/random.h"
#include "civ3/game/tile.h"
#include "civ3/game/unit.h"
#include "civ3/net/senders.h"

#include <algorithm>

namespace {
namespace source_literals {

CIV3_STRING(str_our_nuke_failed, "OURNUKEFAILED");
CIV3_STRING(str_their_nuke_failed_by_others, "THEIRNUKEFAILEDBYOTHERS");
CIV3_STRING(str_their_nuke_failed_by_us, "THEIRNUKEFAILEDBYUS");

} // namespace source_literals
} // namespace

namespace {

using namespace civ3;
using civ3::Player;
using civ3::Tile;
using civ3::Unit;
using civ3::biq::UnitType;
using rc::Cpu;

CIV3_GLOBAL(nuclear_victims, nuke_victims, uint8_t[Player::count]);

// Victim and witness counters updated by unit_nuke (0x005b3d10), toward the attacker.
constexpr uint32_t nuked_by = 11;
constexpr uint32_t witnessed_nuke_by = 12;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t plus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) + u32(b)); }
bool multiplayer(Cpu& c) { return static_cast<uint8_t>(civ3::direct<civ3::net::is_multiplayer>(c)) != 0; }
int32_t screen(const Cpu& c) { return civ3::the_main_screen(c).screen_player(); }
uint32_t player_id(const Cpu& c, int32_t p) {
	return u32(player(c, u32(p)).id());
}
bool alive(const Cpu& c, int32_t p) { return civ3::the_game(c).player_bits() & (1u << (player_id(c, p) & 31)); }
bool human(const Cpu& c, int32_t p) { return civ3::the_game(c).human_players() & (1u << (player_id(c, p) & 31)); }
bool ours_to_send(Cpu& c, Unit u) {
	return u.owner() == screen(c) || (static_cast<uint8_t>(civ3::direct<civ3::net::is_multiplayer_host>(c)) && !human(c, u.owner()));
}
bool allied(const Cpu& c, int32_t p, int32_t q) {
	return player(c, u32(p)).treaties()[u32(q)] & 4;
}
bool at_war(const Cpu& c, int32_t p, int32_t q) {
	return player(c, u32(p)).is_at_war_with(u32(q));
}
void declare(Cpu& c, int32_t p, int32_t q, uint32_t reason) {
	civ3::direct<civ3::players::declare_war>(c, player(c, u32(p)), q,
		static_cast<int32_t>(reason));
}
void detach(Cpu& c, Unit u) {
	if (u.container() != -1) civ3::direct<civ3::units::disembark>(c, u, -1, -1);
}
void remove_unit(Cpu& c, Unit u) {
	if (multiplayer(c))
		civ3::direct<civ3::net::despawn>(c, civ3::the_mp_object(c), u.id(), 0, 0, 0, 0, 0);
	else
		civ3::direct<civ3::units::despawn>(c, u, 0, false, false, false, false, false, false);
}
bool watches(Cpu& c, Unit u, int32_t x, int32_t y) {
	return civ3::direct<civ3::ui::main_screen_watches_unit_at>(c,
		civ3::the_main_screen(c), x, y, u) != 0;
}
int32_t draw(Cpu& c, uint32_t n) { return civ3::direct<civ3::random::draw>(c, civ3::the_game(c).random(), n); }
UnitType type_of(const Cpu& c, Unit u) {
	return civ3::the_scenario(c).unit_types()[u32(u.type())];
}
int32_t hit_points(Cpu& c, Unit u) {
	return std::clamp(plus(civ3::direct<civ3::units::max_hit_points>(c, u), -u.damage()), 0, 9999);
}
int32_t building(Cpu& c, Tile t) {
	return static_cast<int16_t>(t.get_building(c));
}
// Both callers pass addresses of these offsets; the rest of their local
// frames is dead. Calls under the two live slots cannot overwrite them.
template <class Visit>
void blast_area(Cpu& c, int32_t x, int32_t y, Visit visit) {
	constexpr uint32_t depth = 8;

	civ3::storage_t<int32_t> dy_storage{};
	civ3::storage_t<int32_t> dx_storage{};
	const Local<int32_t> dx = civ3::local_view<int32_t>(dx_storage), dy = civ3::local_view<int32_t>(dy_storage);
	for (int32_t n = 0; n < 9; ++n) {
		civ3::direct_at<civ3::map::neighbor_offset>(c, depth, n, dx.ptr(), dy.ptr());
		const int32_t nx = civ3::direct_at<civ3::map::wrap_x>(c, depth, civ3::the_map(c), plus(x, dx));
		const int32_t ny = civ3::direct_at<civ3::map::wrap_y>(c, depth, civ3::the_map(c), plus(y, dy));
		if (civ3::direct<civ3::map::in_bounds>(c, civ3::the_map(c), nx, ny)) visit(nx, ny);
	}
}

} // namespace

namespace civ3::units {

bool prepare_nuke(Cpu& c, Unit u, int32_t x, int32_t y) {
	for (uint32_t p = 0; p < 32; ++p) nuclear_victims(c)[p] = 0;
	blast_area(c, x, y, [&](int32_t nx, int32_t ny) {
		const Tile t = direct<map::tile_at>(c, nx, ny);
		const uint32_t territory = static_cast<uint8_t>(t.get_territory(c));
		if (territory != 0 && territory != u32(u.owner())) nuclear_victims(c)[territory] = 1;
		const int32_t holder = direct<map::holder_at>(c, nx, ny, u.owner(), false);
		if (holder > 0 && holder != u.owner()) nuclear_victims(c)[u32(holder)] = 1;
	});
	for (int32_t p = 1; p < 32; ++p)
		if (alive(c, p) && nuclear_victims(c)[u32(p)] && !multiplayer(c) &&
		    !direct<confirm_war>(c, u, p, true)) return false;
	return true;
}

void nuke(Cpu& c, Unit u, int32_t x, int32_t y) {
	if (!direct<prepare_nuke>(c, u, x, y)) return;
	civ3::direct<civ3::ui::get_popup_form>(c);
	const int32_t roll = draw(c, 4);
	if (multiplayer(c)) u.status() |= 4;
	int32_t sdi = -1;
	for (int32_t p = 1; p < 32; ++p) {
		if (!alive(c, p) || !nuclear_victims(c)[u32(p)]) continue;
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
		if (nuclear_victims(c)[u32(p)]) {
			player(c, u32(p)).relations()[u32(u.owner())][nuked_by] += 1;
			continue;
		}
		for (int32_t q = 1; q < 32; ++q) {
			if (!alive(c, q) || !nuclear_victims(c)[u32(q)] || at_war(c, p, q)) continue;
			player(c, u32(p)).relations()[u32(u.owner())][witnessed_nuke_by] += 1;
			if (!human(c, p) && (player(c, u32(p)).contact()[u32(u.owner())] & Player::has_contact) &&
			    static_cast<uint8_t>(civ3::direct<civ3::players::roll_to_declare_war>(c,
					player(c, u32(p)), u.owner())) &&
			    !allied(c, p, u.owner())) declare(c, p, u.owner(), 1);
			break;
		}
	}
	direct<animate_nuke_launch>(c, u);
	const bool intercepted = sdi != -1 && roll != 0;
	if (!multiplayer(c)) {
		if (intercepted) direct<nuke_intercepted>(c, u, x, y, sdi, gaddr<uint8_t>{nuclear_victims(c).ptr()});
		else direct<nuke_blast>(c, u, x, y, gaddr<uint8_t>{nuclear_victims(c).ptr()});
		return;
	}
	detach(c, u);
	if (watches(c, u, x, y)) {
		if (intercepted) direct<animate_sdi>(c, u, x, y);
		else direct<animate_nuke_blast>(c, u, x, y);
	}
	if (ours_to_send(c, u))
		direct<net::send_nuke>(c, the_mp_object(c), u.id(), x, y, sdi, nuclear_victims(c).ptr().as<const int32_t>(), roll);
}

void nuke_intercepted(Cpu& c, Unit u, int32_t x, int32_t y, int32_t sdi, gaddr<uint8_t> victims) {
	const Popup popup = Popup(c, direct<ui::get_popup_form>(c));
	if (!multiplayer(c)) {
		detach(c, u);
		if (watches(c, u, x, y)) direct<animate_sdi>(c, u, x, y);
		remove_unit(c, u);
	} else {
		direct<net::despawn>(c, the_mp_object(c), u.id(), 0, 0, 0, 0, 0);
	}
	gaddr<const char> key;
	if (u.owner() == screen(c)) {
		key = ::source_literals::str_our_nuke_failed.ptr();
	} else {
		if (!elements(c, victims)[u32(screen(c))]) return;
		const bool defended = direct<players::count_wonders_with_small_flag>(c, player(c, u32(screen(c))), 0x40, City{c, 0}) > 0;
		const gaddr<char> attacker = direct_at<players::civ_adjective>(c, 8, player(c, u32(u.owner())));
		civ3::direct<civ3::engine::text_param_string>(c, 0, attacker.as<const char>(), -1, -1);
		if (!defended) {
			const gaddr<char> protector = direct_at<players::civ_adjective>(c, 8, player(c, u32(sdi)));
			civ3::direct<civ3::engine::text_param_string>(c, 1, protector.as<const char>(), -1, -1);
		}
		key = defended ? ::source_literals::str_their_nuke_failed_by_us.ptr() : ::source_literals::str_their_nuke_failed_by_others.ptr();
	}
	popup.set_script_text(c, script_path(c).ptr(), key, -1, 0, multiplayer(c) ? 0x4000u : 0u, 0);
	civ3::direct<civ3::ui::popup_show>(c, popup, 0, 0);
}

void nuke_blast(Cpu& c, Unit u, int32_t x, int32_t y, gaddr<uint8_t> victims) {
	if (!multiplayer(c)) {
		detach(c, u);
		if (watches(c, u, x, y)) direct<animate_nuke_blast>(c, u, x, y);
		remove_unit(c, u);
	} else if (ours_to_send(c, u)) {
		remove_unit(c, u);
	}
	the_game(c).nuclear_events() += 1;
	if (const City city = direct<map::city_at>(c, x, y)) {
		for (int32_t b = 0; b < civ3::the_scenario(c).building_count(); ++b)
			if (civ3::direct<civ3::cities::has_unprotected_improvement>(c,
				city, b) && draw(c, 2) == 0)
				civ3::direct<civ3::cities::add_or_remove_improvement>(c, city, b, 0, 0);
	}
	blast_area(c, x, y, [&](int32_t nx, int32_t ny) {
		if (const City city = direct<map::city_at>(c, nx, ny); city && city.population().size() > 1)
			civ3::direct<civ3::cities::remove_population>(c, city,
				nx == x && ny == y ? city.population().size() / 2 : 1, -1, false);
		const Tile t = direct<map::tile_at>(c, nx, ny);
		if (direct<tile::has_colony>(c, t)) {
			const MapBuilding colony = colonies(c).at_address<MapBuilding>(colonies(c).object(building(c, t)));
			if (colony) civ3::direct<civ3::buildings::remove_colony>(c, colony, true);
		}
		if (t.has_airfield(c, 0)) {
			for (int32_t id = 0; id <= the_unit_list(c).last(); ++id) {
				const Unit aircraft = find_unit(the_unit_list(c), id);
				if (aircraft && aircraft.x() == nx && aircraft.y() == ny && type_of(c, aircraft).unit_class() == UnitType::air)
					remove_unit(c, aircraft);
			}
			const MapBuilding base = airbases(c).at_address<MapBuilding>(airbases(c).object(building(c, t)));
			if (base) civ3::direct<civ3::buildings::remove_airbase>(c, base, true);
		}
		if (t.has_radar(c, 0)) civ3::direct<civ3::map::remove_radar_tower>(c, the_map(c),
			nx, ny);
		if (t.has_outpost(c, 0)) civ3::direct<civ3::map::remove_outpost>(c, the_map(c), nx,
			ny);
		if (t.has_camp(c, 0)) {
			t.clear_flags(c, 0, 0x80, -1, -1);
			const int16_t tribe = static_cast<int16_t>(t.get_barbarian_tribe(c));
			the_game(c).barbarian_tribes_in_use()[u32(tribe)] = 0;
			t.set_barbarian_tribe(c, -1);
		}
		if (!direct<tile::has_city>(c, t)) t.clear_flags(c, 0, 3, nx, ny);
		t.clear_flags(c, 0, 0x3c, -1, -1);
		if (!direct<tile::has_city>(c, t) && !direct<tile::is_water>(c, t)) t.set_flags(c, 0, 0x40, nx, ny);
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
		const int32_t terrain = static_cast<int32_t>(t.terrain_rule_74(c));
		if (terrain != -1 && terrain < 4)
			civ3::direct<civ3::map::change_tile_terrain>(c, the_map(c), terrain, nx, ny);
		civ3::direct<civ3::players::reveal_tile>(c, player(c, u32(u.owner())), nx, ny);
	});
	for (int32_t p = 1; p < 32; ++p)
		if (alive(c, p) && elements(c, victims)[u32(p)])
			civ3::direct<civ3::players::count_aggression>(c, player(c, u32(u.owner())), p, 8);
	if (civ3::direct<civ3::ui::main_screen_tile_on_screen>(c,
		civ3::the_main_screen(c), x, y, 0, 0) &&
	    (direct<map::tile_at>(c, x, y).explored() & (1u << (player_id(c, screen(c)) & 31))))
		civ3::the_animator(c).map_redraw() = 1;
}

} // namespace civ3::units

CIV3_ADAPTER(unit_prepare_nuke, civ3::units::prepare_nuke);
CIV3_ADAPTER(unit_nuke, civ3::units::nuke);
CIV3_ADAPTER(unit_nuke_intercepted, civ3::units::nuke_intercepted);
CIV3_ADAPTER(unit_nuke_blast, civ3::units::nuke_blast);
