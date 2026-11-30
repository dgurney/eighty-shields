// Nuclear strikes, their diplomatic consequences and SDI.

#include "civ3/game/interface.h"
#include "civ3/net/state.h"
#include "civ3/guest/global.h"
#include "civ3/engine/snippets.h"
#include "civ3/net/multiplayer.h"
#include "civ3/game/scenario.h"
#include "civ3/game/attitude.h"
#include "civ3/game/sight.h"
#include "civ3/guest/override.h"
#include "civ3/game/city.h"
#include "civ3/game/game.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/random.h"
#include "civ3/game/tile.h"
#include "civ3/game/unit.h"
#include "civ3/net/senders.h"
#include "civ3/game/state.h"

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

uint32_t player_id(int32_t p) {
	return static_cast<uint32_t>(player(p)->id);
}
bool alive(int32_t p) { return civ3::the_game().player_bits & (1u << (player_id(p) & 31)); }
bool human(int32_t p) { return civ3::the_game().human_players & (1u << (player_id(p) & 31)); }
bool ours_to_send(Unit* u) {
	return u->owner == civ3::game::the_interface().screen_player() || (static_cast<uint8_t>(civ3::net::is_multiplayer_host()) && !human(u->owner));
}
bool allied(int32_t p, int32_t q) {
	return player(p)->treaties[q] & 4;
}
bool at_war(int32_t p, int32_t q) {
	return player(p)->is_at_war_with(static_cast<uint32_t>(q));
}
void declare(int32_t p, int32_t q, uint32_t reason) {
	player(p)->declare_war(q, static_cast<int32_t>(reason));
}
void detach(Unit* u) {
	if (u->container != -1) u->disembark(-1, -1);
}
void remove_unit(Unit* u) {
	if (civ3::net::is_multiplayer())
		civ3::the_mp_object().MpObject::despawn(u->id, 0, 0, 0, 0, 0);
	else
		u->despawn(0, false, false, false, false, false, false);
}
bool watches(Unit* u, int32_t x, int32_t y) {
	return civ3::game::the_interface().watches(x, y, u) != 0;
}
int32_t draw(uint32_t n) { return civ3::the_game().random.draw(n); }
int32_t hit_points(Unit* u) {
	return std::clamp(u->max_hit_points() - u->damage, 0, 9999);
}
int32_t building(Tile* t) {
	return static_cast<int16_t>(t->get_building());
}
template <class Visit>
void blast_area(int32_t x, int32_t y, Visit visit) {

	int32_t dy_storage{};
	int32_t dx_storage{};
	int32_t& dx = dx_storage, &dy = dy_storage;
	for (int32_t n = 0; n < 9; ++n) {
		civ3::map::neighbor_offset(n, &dx, &dy);
		const int32_t nx = civ3::the_map().wrap_x(x + dx);
		const int32_t ny = civ3::the_map().wrap_y(y + dy);
		if (civ3::the_map().in_bounds(nx, ny)) visit(nx, ny);
	}
}

} // namespace

bool civ3::Unit::prepare_nuke(int32_t x, int32_t y) {
	Unit* u = this;
	for (uint32_t p = 0; p < 32; ++p) nuclear_victims()[p] = 0;
	blast_area(x, y, [&](int32_t nx, int32_t ny) {
		Tile* t = map::tile_at(nx, ny);
		const uint32_t territory = static_cast<uint8_t>(t->get_territory());
		if (territory != 0 && territory != static_cast<uint32_t>(u->owner)) nuclear_victims()[static_cast<int32_t>(territory)] = 1;
		const int32_t holder = map::holder_at(nx, ny, u->owner, false);
		if (holder > 0 && holder != u->owner) nuclear_victims()[holder] = 1;
	});
	for (int32_t p = 1; p < 32; ++p)
		if (alive(p) && nuclear_victims()[p] && !civ3::net::is_multiplayer() &&
		    !u->confirm_war(p, true)) return false;
	return true;
}

void civ3::Unit::nuke(int32_t x, int32_t y) {
	Unit* u = this;
	if (!u->prepare_nuke(x, y)) return;
	const int32_t roll = draw(4);
	if (civ3::net::is_multiplayer()) u->status |= 4;
	int32_t sdi = -1;
	for (int32_t p = 1; p < 32; ++p) {
		if (!alive(p) || !nuclear_victims()[p]) continue;
		if (civ3::net::is_multiplayer() && !allied(p, u->owner)) declare(u->owner, p, 0);
		u->may_declare_war(p, true);
		if (player(p)->count_wonders_with_small_flag(0x40, nullptr) > 0) {
			sdi = p;
			// The first SDI owner ends this loop, including the war handling.
			break;
		}
	}
	for (int32_t p = 1; p < 32; ++p) {
		if (!alive(p)) continue;
		if (nuclear_victims()[p]) {
			player(p)->relations[u->owner][static_cast<int32_t>(nuked_by)] += 1;
			continue;
		}
		for (int32_t q = 1; q < 32; ++q) {
			if (!alive(q) || !nuclear_victims()[q] || at_war(p, q)) continue;
			player(p)->relations[u->owner][static_cast<int32_t>(witnessed_nuke_by)] += 1;
			if (!human(p) && (player(p)->contact[u->owner] & Player::has_contact) &&
			    static_cast<uint8_t>(static_cast<bool>(player(p)->roll_to_declare_war(u->owner))) &&
			    !allied(p, u->owner)) declare(p, u->owner, 1);
			break;
		}
	}
	u->animate_nuke_launch();
	const bool intercepted = sdi != -1 && roll != 0;
	if (!civ3::net::is_multiplayer()) {
		if (intercepted) u->nuke_intercepted(x, y, sdi, nuclear_victims());
		else u->nuke_blast(x, y, nuclear_victims());
		return;
	}
	detach(u);
	if (watches(u, x, y)) {
		if (intercepted) u->animate_sdi(x, y);
		else u->animate_nuke_blast(x, y);
	}
	if (ours_to_send(u))
		the_mp_object().MpObject::send_nuke(u->id, x, y, sdi, reinterpret_cast<const int32_t*>(nuclear_victims()), roll);
}

void civ3::Unit::nuke_intercepted(int32_t x, int32_t y, int32_t sdi, uint8_t* victims) {
	Unit* u = this;
	civ3::game::Popup popup(civ3::game::PopupKind::shared);
	if (!civ3::net::is_multiplayer()) {
		detach(u);
		if (watches(u, x, y)) u->animate_sdi(x, y);
		remove_unit(u);
	} else {
		the_mp_object().MpObject::despawn(u->id, 0, 0, 0, 0, 0);
	}
	const char* key;
	if (u->owner == civ3::game::the_interface().screen_player()) {
		key = ::source_literals::str_our_nuke_failed.ptr();
	} else {
		if (!victims[civ3::game::the_interface().screen_player()]) return;
		const bool defended = player(civ3::game::the_interface().screen_player())->count_wonders_with_small_flag(0x40, nullptr) > 0;
		char* const attacker = player(u->owner)->civ_adjective();
		civ3::engine::text_param_string(0, static_cast<const char*>(attacker), -1, -1);
		if (!defended) {
			char* const protector = player(sdi)->civ_adjective();
			civ3::engine::text_param_string(1, static_cast<const char*>(protector), -1, -1);
		}
		key = defended ? ::source_literals::str_their_nuke_failed_by_us.ptr() : ::source_literals::str_their_nuke_failed_by_others.ptr();
	}
	popup.text(key, -1, nullptr, civ3::net::is_multiplayer() ? 0x4000u : 0u);
	popup.show();
}

void civ3::Unit::nuke_blast(int32_t x, int32_t y, uint8_t* victims) {
	Unit* u = this;
	if (!civ3::net::is_multiplayer()) {
		detach(u);
		if (watches(u, x, y)) u->animate_nuke_blast(x, y);
		remove_unit(u);
	} else if (ours_to_send(u)) {
		remove_unit(u);
	}
	the_game().nuclear_events += 1;
	if (City* city = map::city_at(x, y)) {
		for (int32_t b = 0; b < civ3::the_scenario().building_count; ++b)
			if (city->has_unprotected_improvement(b) && draw(2) == 0)
				city->add_or_remove_improvement(b, 0, 0);
	}
	blast_area(x, y, [&](int32_t nx, int32_t ny) {
		if (City* city = map::city_at(nx, ny); city && city->population.size > 1)
			city->remove_population(nx == x && ny == y ? city->population.size / 2 : 1, -1, false);
		Tile* t = map::tile_at(nx, ny);
		if (t->has_colony()) {
			MapBuilding* colony = static_cast<MapBuilding*>(the_colony_list().object(building(t)));
			if (colony) colony->remove_colony(true);
		}
		if (t->has_airfield(0)) {
			for (int32_t id = 0; id <= the_unit_list().last; ++id) {
				Unit* aircraft = find_unit(&the_unit_list(), id);
				if (aircraft && aircraft->x == nx && aircraft->y == ny && civ3::scenario::unit_type(aircraft->type)->unit_class == UnitType::air)
					remove_unit(aircraft);
			}
			MapBuilding* base = static_cast<MapBuilding*>(the_airbase_list().object(building(t)));
			if (base) base->remove_airbase(true);
		}
		if (t->has_radar(0)) the_map().remove_radar_tower(nx, ny);
		if (t->has_outpost(0)) the_map().remove_outpost(nx, ny);
		if (t->has_camp(0)) {
			t->clear_flags(0, 0x80, -1, -1);
			const int16_t tribe = static_cast<int16_t>(t->get_barbarian_tribe());
			the_game().barbarian_tribes_in_use[tribe] = 0;
			t->set_barbarian_tribe(-1);
		}
		if (!t->has_city()) t->clear_flags(0, 3, nx, ny);
		t->clear_flags(0, 0x3c, -1, -1);
		if (!t->has_city() && !t->is_water()) t->set_flags(0, 0x40, nx, ny);
		for (int32_t id = 0; id <= the_unit_list().last; ++id) {
			Unit* target = find_unit(&the_unit_list(), id);
			if (!target || target->x != nx || target->y != ny || target->has_ability(0x10)) continue;
			Unit* container = find_unit(&the_unit_list(), target->container);
			if (container && container->has_ability(0x12)) continue;
			const int32_t kind = civ3::scenario::unit_type(target->type)->unit_class;
			if (target->defence_strength() > 0 &&
			    !((kind == UnitType::land || kind == UnitType::sea) && hit_points(target) < 2) && draw(3) == 0) {
				if (target->state != Unit::fortified && target->state != 0xf) target->set_state(0);
				const int32_t left = std::max(hit_points(target) / 2, 1);
				target->damage = std::max(target->max_hit_points() - left, 0);
			} else {
				remove_unit(target);
			}
		}
		const int32_t terrain = static_cast<int32_t>(t->terrain_rule_74());
		if (terrain != -1 && terrain < 4)
			the_map().change_tile_terrain(terrain, nx, ny);
		player(u->owner)->reveal_tile(nx, ny);
	});
	for (int32_t p = 1; p < 32; ++p)
		if (alive(p) && victims[p])
			player(u->owner)->count_aggression(p, 8);
	if (civ3::game::the_interface().tile_on_screen(x, y, 0, 0) &&
	    (map::tile_at(x, y)->explored & (1u << (player_id(civ3::game::the_interface().screen_player()) & 31))))
		civ3::game::the_interface().redraw_map();
}

