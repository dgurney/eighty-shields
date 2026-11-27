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
CIV3_GLOBAL(nuclear_victims, nuke_victims, uint8_t[Player::count]);

// Victim and witness counters updated by unit_nuke (0x005b3d10), toward the attacker.
constexpr uint32_t nuked_by = 11;
constexpr uint32_t witnessed_nuke_by = 12;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t plus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) + u32(b)); }
bool multiplayer() { return static_cast<uint8_t>(civ3::net::is_multiplayer()) != 0; }
int32_t screen() { return civ3::the_main_screen().screen_player(); }
uint32_t player_id(int32_t p) {
	return u32(player(u32(p)).id());
}
bool alive(int32_t p) { return civ3::the_game().player_bits() & (1u << (player_id(p) & 31)); }
bool human(int32_t p) { return civ3::the_game().human_players() & (1u << (player_id(p) & 31)); }
bool ours_to_send(Unit u) {
	return u.owner() == screen() || (static_cast<uint8_t>(civ3::net::is_multiplayer_host()) && !human(u.owner()));
}
bool allied(int32_t p, int32_t q) {
	return player(u32(p)).treaties()[u32(q)] & 4;
}
bool at_war(int32_t p, int32_t q) {
	return player(u32(p)).is_at_war_with(u32(q));
}
void declare(int32_t p, int32_t q, uint32_t reason) {
	civ3::players::declare_war(player(u32(p)), q, static_cast<int32_t>(reason));
}
void detach(Unit u) {
	if (u.container() != -1) civ3::units::disembark(u, -1, -1);
}
void remove_unit(Unit u) {
	if (multiplayer())
		civ3::net::despawn(civ3::the_mp_object(), u.id(), 0, 0, 0, 0, 0);
	else
		civ3::units::despawn(u, 0, false, false, false, false, false, false);
}
bool watches(Unit u, int32_t x, int32_t y) {
	return civ3::ui::main_screen_watches_unit_at(civ3::the_main_screen(), x, y, u) != 0;
}
int32_t draw(uint32_t n) { return civ3::random::draw(civ3::the_game().random(), n); }
UnitType type_of(Unit u) {
	return civ3::the_scenario().unit_types()[u32(u.type())];
}
int32_t hit_points(Unit u) {
	return std::clamp(plus(civ3::units::max_hit_points(u), -u.damage()), 0, 9999);
}
int32_t building(Tile t) {
	return static_cast<int16_t>(t.get_building());
}
// Both callers pass addresses of these offsets; the rest of their local
// frames is dead. Calls under the two live slots cannot overwrite them.
template <class Visit>
void blast_area(int32_t x, int32_t y, Visit visit) {

	civ3::storage_t<int32_t> dy_storage{};
	civ3::storage_t<int32_t> dx_storage{};
	const Local<int32_t> dx = civ3::local_view<int32_t>(dx_storage), dy = civ3::local_view<int32_t>(dy_storage);
	for (int32_t n = 0; n < 9; ++n) {
		civ3::map::neighbor_offset(n, dx.ptr(), dy.ptr());
		const int32_t nx = civ3::map::wrap_x(civ3::the_map(), plus(x, dx));
		const int32_t ny = civ3::map::wrap_y(civ3::the_map(), plus(y, dy));
		if (civ3::map::in_bounds(civ3::the_map(), nx, ny)) visit(nx, ny);
	}
}

} // namespace

namespace civ3::units {

bool prepare_nuke(Unit u, int32_t x, int32_t y) {
	for (uint32_t p = 0; p < 32; ++p) nuclear_victims()[p] = 0;
	blast_area(x, y, [&](int32_t nx, int32_t ny) {
		const Tile t = map::tile_at(nx, ny);
		const uint32_t territory = static_cast<uint8_t>(t.get_territory());
		if (territory != 0 && territory != u32(u.owner())) nuclear_victims()[territory] = 1;
		const int32_t holder = map::holder_at(nx, ny, u.owner(), false);
		if (holder > 0 && holder != u.owner()) nuclear_victims()[u32(holder)] = 1;
	});
	for (int32_t p = 1; p < 32; ++p)
		if (alive(p) && nuclear_victims()[u32(p)] && !multiplayer() &&
		    !confirm_war(u, p, true)) return false;
	return true;
}

void nuke(Unit u, int32_t x, int32_t y) {
	if (!prepare_nuke(u, x, y)) return;
	civ3::ui::get_popup_form();
	const int32_t roll = draw(4);
	if (multiplayer()) u.status() |= 4;
	int32_t sdi = -1;
	for (int32_t p = 1; p < 32; ++p) {
		if (!alive(p) || !nuclear_victims()[u32(p)]) continue;
		if (multiplayer() && !allied(p, u.owner())) declare(u.owner(), p, 0);
		may_declare_war(u, p, true);
		if (players::count_wonders_with_small_flag(player(u32(p)), 0x40, City{0}) > 0) {
			sdi = p;
			// The first SDI owner ends this loop, including the war handling.
			break;
		}
	}
	for (int32_t p = 1; p < 32; ++p) {
		if (!alive(p)) continue;
		if (nuclear_victims()[u32(p)]) {
			player(u32(p)).relations()[u32(u.owner())][nuked_by] += 1;
			continue;
		}
		for (int32_t q = 1; q < 32; ++q) {
			if (!alive(q) || !nuclear_victims()[u32(q)] || at_war(p, q)) continue;
			player(u32(p)).relations()[u32(u.owner())][witnessed_nuke_by] += 1;
			if (!human(p) && (player(u32(p)).contact()[u32(u.owner())] & Player::has_contact) &&
			    static_cast<uint8_t>(civ3::players::roll_to_declare_war(player(u32(p)), u.owner())) &&
			    !allied(p, u.owner())) declare(p, u.owner(), 1);
			break;
		}
	}
	animate_nuke_launch(u);
	const bool intercepted = sdi != -1 && roll != 0;
	if (!multiplayer()) {
		if (intercepted) nuke_intercepted(u, x, y, sdi, gaddr<uint8_t>{nuclear_victims().ptr()});
		else nuke_blast(u, x, y, gaddr<uint8_t>{nuclear_victims().ptr()});
		return;
	}
	detach(u);
	if (watches(u, x, y)) {
		if (intercepted) animate_sdi(u, x, y);
		else animate_nuke_blast(u, x, y);
	}
	if (ours_to_send(u))
		net::send_nuke(the_mp_object(), u.id(), x, y, sdi, nuclear_victims().ptr().as<const int32_t>(), roll);
}

void nuke_intercepted(Unit u, int32_t x, int32_t y, int32_t sdi, gaddr<uint8_t> victims) {
	const Popup popup = Popup(ui::get_popup_form());
	if (!multiplayer()) {
		detach(u);
		if (watches(u, x, y)) animate_sdi(u, x, y);
		remove_unit(u);
	} else {
		net::despawn(the_mp_object(), u.id(), 0, 0, 0, 0, 0);
	}
	gaddr<const char> key;
	if (u.owner() == screen()) {
		key = ::source_literals::str_our_nuke_failed.ptr();
	} else {
		if (!elements(victims)[u32(screen())]) return;
		const bool defended = players::count_wonders_with_small_flag(player(u32(screen())), 0x40, City{0}) > 0;
		const gaddr<char> attacker = players::civ_adjective(player(u32(u.owner())));
		civ3::engine::text_param_string(0, attacker.as<const char>(), -1, -1);
		if (!defended) {
			const gaddr<char> protector = players::civ_adjective(player(u32(sdi)));
			civ3::engine::text_param_string(1, protector.as<const char>(), -1, -1);
		}
		key = defended ? ::source_literals::str_their_nuke_failed_by_us.ptr() : ::source_literals::str_their_nuke_failed_by_others.ptr();
	}
	popup.set_script_text(script_path().ptr(), key, -1, 0, multiplayer() ? 0x4000u : 0u, 0);
	civ3::ui::popup_show(popup, 0, 0);
}

void nuke_blast(Unit u, int32_t x, int32_t y, gaddr<uint8_t> victims) {
	if (!multiplayer()) {
		detach(u);
		if (watches(u, x, y)) animate_nuke_blast(u, x, y);
		remove_unit(u);
	} else if (ours_to_send(u)) {
		remove_unit(u);
	}
	the_game().nuclear_events() += 1;
	if (const City city = map::city_at(x, y)) {
		for (int32_t b = 0; b < civ3::the_scenario().building_count(); ++b)
			if (civ3::cities::has_unprotected_improvement(city, b) && draw(2) == 0)
				civ3::cities::add_or_remove_improvement(city, b, 0, 0);
	}
	blast_area(x, y, [&](int32_t nx, int32_t ny) {
		if (const City city = map::city_at(nx, ny); city && city.population().size() > 1)
			civ3::cities::remove_population(city, nx == x && ny == y ? city.population().size() / 2 : 1, -1, false);
		const Tile t = map::tile_at(nx, ny);
		if (tile::has_colony(t)) {
			const MapBuilding colony = colonies().at_address<MapBuilding>(colonies().object(building(t)));
			if (colony) civ3::buildings::remove_colony(colony, true);
		}
		if (t.has_airfield(0)) {
			for (int32_t id = 0; id <= the_unit_list().last(); ++id) {
				const Unit aircraft = find_unit(the_unit_list(), id);
				if (aircraft && aircraft.x() == nx && aircraft.y() == ny && type_of(aircraft).unit_class() == UnitType::air)
					remove_unit(aircraft);
			}
			const MapBuilding base = airbases().at_address<MapBuilding>(airbases().object(building(t)));
			if (base) civ3::buildings::remove_airbase(base, true);
		}
		if (t.has_radar(0)) civ3::map::remove_radar_tower(the_map(), nx, ny);
		if (t.has_outpost(0)) civ3::map::remove_outpost(the_map(), nx, ny);
		if (t.has_camp(0)) {
			t.clear_flags(0, 0x80, -1, -1);
			const int16_t tribe = static_cast<int16_t>(t.get_barbarian_tribe());
			the_game().barbarian_tribes_in_use()[u32(tribe)] = 0;
			t.set_barbarian_tribe(-1);
		}
		if (!tile::has_city(t)) t.clear_flags(0, 3, nx, ny);
		t.clear_flags(0, 0x3c, -1, -1);
		if (!tile::has_city(t) && !tile::is_water(t)) t.set_flags(0, 0x40, nx, ny);
		for (int32_t id = 0; id <= the_unit_list().last(); ++id) {
			const Unit target = find_unit(the_unit_list(), id);
			if (!target || target.x() != nx || target.y() != ny || has_ability(target, 0x10)) continue;
			const Unit container = find_unit(the_unit_list(), target.container());
			if (container && has_ability(container, 0x12)) continue;
			const int32_t kind = type_of(target).unit_class();
			if (defence_strength(target) > 0 &&
			    !((kind == UnitType::land || kind == UnitType::sea) && hit_points(target) < 2) && draw(3) == 0) {
				if (target.state() != Unit::fortified && target.state() != 0xf) set_state(target, 0);
				const int32_t left = std::max(hit_points(target) / 2, 1);
				target.damage() = std::max(plus(max_hit_points(target), -left), 0);
			} else {
				remove_unit(target);
			}
		}
		const int32_t terrain = static_cast<int32_t>(t.terrain_rule_74());
		if (terrain != -1 && terrain < 4)
			civ3::map::change_tile_terrain(the_map(), terrain, nx, ny);
		civ3::players::reveal_tile(player(u32(u.owner())), nx, ny);
	});
	for (int32_t p = 1; p < 32; ++p)
		if (alive(p) && elements(victims)[u32(p)])
			civ3::players::count_aggression(player(u32(u.owner())), p, 8);
	if (civ3::ui::main_screen_tile_on_screen(civ3::the_main_screen(), x, y, 0, 0) &&
	    (map::tile_at(x, y).explored() & (1u << (player_id(screen()) & 31))))
		civ3::the_animator().map_redraw() = 1;
}

} // namespace civ3::units

