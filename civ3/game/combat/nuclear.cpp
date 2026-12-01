// Nuclear strikes, their diplomatic consequences and SDI.

#include "civ3/game/interface.h"
#include "civ3/net/state.h"
#include "civ3/globals.h"
#include "civ3/engine/snippets.h"
#include "civ3/net/multiplayer.h"
#include "civ3/game/scenario.h"
#include "civ3/game/attitude.h"
#include "civ3/game/sight.h"
#include "civ3/exe_names.h"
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

// Victim and witness counters updated by unit_nuke (0x005b3d10), toward the attacker.
constexpr uint32_t nuked_by = 11;
constexpr uint32_t witnessed_nuke_by = 12;

uint32_t player_id(civ3::GameState& rules_state, int32_t p) {
	return static_cast<uint32_t>(player(rules_state, p)->id);
}
bool alive(civ3::GameState& rules_state, int32_t p) { return rules_state.game.player_bits & (1u << (player_id(rules_state, p) & 31)); }
bool human(civ3::GameState& rules_state, int32_t p) { return rules_state.game.human_players & (1u << (player_id(rules_state, p) & 31)); }
bool ours_to_send(civ3::GameState& rules_state, Unit* u) {
	return u->owner == civ3::game::the_interface().screen_player() || (static_cast<uint8_t>(civ3::net::is_multiplayer_host()) && !human(rules_state, u->owner));
}
bool allied(civ3::GameState& rules_state, int32_t p, int32_t q) {
	return player(rules_state, p)->treaties[q] & 4;
}
bool at_war(civ3::GameState& rules_state, int32_t p, int32_t q) {
	return player(rules_state, p)->is_at_war_with(static_cast<uint32_t>(q));
}
void declare(civ3::GameState& rules_state, int32_t p, int32_t q, uint32_t reason) {
	player(rules_state, p)->declare_war(rules_state, q, static_cast<int32_t>(reason));
}
void detach(civ3::GameState& rules_state, Unit* u) {
	if (u->container != -1) u->disembark(rules_state, -1, -1);
}
void remove_unit(civ3::GameState& rules_state, Unit* u) {
	if (civ3::net::is_multiplayer())
		civ3::the_mp_object().MpObject::despawn(u->id, 0, 0, 0, 0, 0);
	else
		u->despawn(rules_state, 0, false, false, false, false, false, false);
}
bool watches(Unit* u, int32_t x, int32_t y) {
	return civ3::game::the_interface().watches(x, y, u) != 0;
}
int32_t draw(civ3::GameState& rules_state, uint32_t n) { return rules_state.game.random.draw(n); }
int32_t hit_points(civ3::GameState& rules_state, Unit* u) {
	return std::clamp(u->max_hit_points(rules_state) - u->damage, 0, 9999);
}
int32_t building(Tile* t) {
	return static_cast<int16_t>(t->get_building());
}
template <class Visit>
void blast_area(civ3::GameState& rules_state, int32_t x, int32_t y, Visit visit) {

	int32_t dy_storage{};
	int32_t dx_storage{};
	int32_t& dx = dx_storage, &dy = dy_storage;
	for (int32_t n = 0; n < 9; ++n) {
		civ3::map::neighbor_offset(n, &dx, &dy);
		const int32_t nx = rules_state.scenario.map.wrap_x(x + dx);
		const int32_t ny = rules_state.scenario.map.wrap_y(y + dy);
		if (rules_state.scenario.map.in_bounds(nx, ny)) visit(nx, ny);
	}
}

} // namespace

bool civ3::Unit::prepare_nuke(civ3::GameState& rules_state, int32_t x, int32_t y) {
	Unit* u = this;
	for (uint32_t p = 0; p < 32; ++p) rules_state.nuke_victims[p] = 0;
	blast_area(rules_state, x, y, [&](int32_t nx, int32_t ny) {
		Tile* t = map::tile_at(rules_state, nx, ny);
		const uint32_t territory = static_cast<uint8_t>(t->get_territory());
		if (territory != 0 && territory != static_cast<uint32_t>(u->owner)) rules_state.nuke_victims[static_cast<int32_t>(territory)] = 1;
		const int32_t holder = map::holder_at(rules_state, nx, ny, u->owner, false);
		if (holder > 0 && holder != u->owner) rules_state.nuke_victims[holder] = 1;
	});
	for (int32_t p = 1; p < 32; ++p)
		if (alive(rules_state, p) && rules_state.nuke_victims[p] && !civ3::net::is_multiplayer() &&
		    !u->confirm_war(rules_state, p, true)) return false;
	return true;
}

void civ3::Unit::nuke(civ3::GameState& rules_state, int32_t x, int32_t y) {
	Unit* u = this;
	if (!u->prepare_nuke(rules_state, x, y)) return;
	const int32_t roll = draw(rules_state, 4);
	if (civ3::net::is_multiplayer()) u->status |= 4;
	int32_t sdi = -1;
	for (int32_t p = 1; p < 32; ++p) {
		if (!alive(rules_state, p) || !rules_state.nuke_victims[p]) continue;
		if (civ3::net::is_multiplayer() && !allied(rules_state, p, u->owner)) declare(rules_state, u->owner, p, 0);
		u->may_declare_war(rules_state, p, true);
		if (player(rules_state, p)->count_wonders_with_small_flag(rules_state, 0x40, nullptr) > 0) {
			sdi = p;
			// The first SDI owner ends this loop, including the war handling.
			break;
		}
	}
	for (int32_t p = 1; p < 32; ++p) {
		if (!alive(rules_state, p)) continue;
		if (rules_state.nuke_victims[p]) {
			player(rules_state, p)->relations[u->owner][static_cast<int32_t>(nuked_by)] += 1;
			continue;
		}
		for (int32_t q = 1; q < 32; ++q) {
			if (!alive(rules_state, q) || !rules_state.nuke_victims[q] || at_war(rules_state, p, q)) continue;
			player(rules_state, p)->relations[u->owner][static_cast<int32_t>(witnessed_nuke_by)] += 1;
			if (!human(rules_state, p) && (player(rules_state, p)->contact[u->owner] & Player::has_contact) &&
			    static_cast<uint8_t>(static_cast<bool>(player(rules_state, p)->roll_to_declare_war(rules_state, u->owner))) &&
			    !allied(rules_state, p, u->owner)) declare(rules_state, p, u->owner, 1);
			break;
		}
	}
	u->animate_nuke_launch(rules_state);
	const bool intercepted = sdi != -1 && roll != 0;
	if (!civ3::net::is_multiplayer()) {
		if (intercepted) u->nuke_intercepted(rules_state, x, y, sdi, rules_state.nuke_victims);
		else u->nuke_blast(rules_state, x, y, rules_state.nuke_victims);
		return;
	}
	detach(rules_state, u);
	if (watches(u, x, y)) {
		if (intercepted) u->animate_sdi(rules_state, x, y);
		else u->animate_nuke_blast(rules_state, x, y);
	}
	if (ours_to_send(rules_state, u))
		the_mp_object().MpObject::send_nuke(u->id, x, y, sdi, reinterpret_cast<const int32_t*>(rules_state.nuke_victims), roll);
}

void civ3::Unit::nuke_intercepted(civ3::GameState& rules_state, int32_t x, int32_t y, int32_t sdi, uint8_t* victims) {
	Unit* u = this;
	civ3::game::Popup popup(civ3::game::PopupKind::shared);
	if (!civ3::net::is_multiplayer()) {
		detach(rules_state, u);
		if (watches(u, x, y)) u->animate_sdi(rules_state, x, y);
		remove_unit(rules_state, u);
	} else {
		the_mp_object().MpObject::despawn(u->id, 0, 0, 0, 0, 0);
	}
	const char* key;
	if (u->owner == civ3::game::the_interface().screen_player()) {
		key = ::source_literals::str_our_nuke_failed.ptr();
	} else {
		if (!victims[civ3::game::the_interface().screen_player()]) return;
		const bool defended = player(rules_state, civ3::game::the_interface().screen_player())->count_wonders_with_small_flag(rules_state, 0x40, nullptr) > 0;
		char* const attacker = player(rules_state, u->owner)->civ_adjective(rules_state);
		civ3::engine::text_param_string(0, static_cast<const char*>(attacker), -1, -1);
		if (!defended) {
			char* const protector = player(rules_state, sdi)->civ_adjective(rules_state);
			civ3::engine::text_param_string(1, static_cast<const char*>(protector), -1, -1);
		}
		key = defended ? ::source_literals::str_their_nuke_failed_by_us.ptr() : ::source_literals::str_their_nuke_failed_by_others.ptr();
	}
	popup.text(key, -1, nullptr, civ3::net::is_multiplayer() ? 0x4000u : 0u);
	popup.show();
}

void civ3::Unit::nuke_blast(civ3::GameState& rules_state, int32_t x, int32_t y, uint8_t* victims) {
	Unit* u = this;
	if (!civ3::net::is_multiplayer()) {
		detach(rules_state, u);
		if (watches(u, x, y)) u->animate_nuke_blast(rules_state, x, y);
		remove_unit(rules_state, u);
	} else if (ours_to_send(rules_state, u)) {
		remove_unit(rules_state, u);
	}
	rules_state.game.nuclear_events += 1;
	if (City* city = map::city_at(rules_state, x, y)) {
		for (int32_t b = 0; b < rules_state.scenario.building_count; ++b)
			if (city->has_unprotected_improvement(rules_state, b) && draw(rules_state, 2) == 0)
				city->add_or_remove_improvement(rules_state, b, 0, 0);
	}
	blast_area(rules_state, x, y, [&](int32_t nx, int32_t ny) {
		if (City* city = map::city_at(rules_state, nx, ny); city && city->population.size > 1)
			city->remove_population(rules_state, nx == x && ny == y ? city->population.size / 2 : 1, -1, false);
		Tile* t = map::tile_at(rules_state, nx, ny);
		if (t->has_colony()) {
			MapBuilding* colony = static_cast<MapBuilding*>(rules_state.colony_list.object(building(t)));
			if (colony) colony->remove_colony(rules_state, true);
		}
		if (t->has_airfield(0)) {
			for (int32_t id = 0; id <= rules_state.unit_list.last; ++id) {
				Unit* aircraft = find_unit(&rules_state.unit_list, id);
				if (aircraft && aircraft->x == nx && aircraft->y == ny && civ3::scenario::unit_type(rules_state, aircraft->type)->unit_class == UnitType::air)
					remove_unit(rules_state, aircraft);
			}
			MapBuilding* base = static_cast<MapBuilding*>(rules_state.airbase_list.object(building(t)));
			if (base) base->remove_airbase(rules_state, true);
		}
		if (t->has_radar(0)) rules_state.scenario.map.remove_radar_tower(rules_state, nx, ny);
		if (t->has_outpost(0)) rules_state.scenario.map.remove_outpost(rules_state, nx, ny);
		if (t->has_camp(0)) {
			t->clear_flags(rules_state, 0, 0x80, -1, -1);
			const int16_t tribe = static_cast<int16_t>(t->get_barbarian_tribe());
			rules_state.game.barbarian_tribes_in_use[tribe] = 0;
			t->set_barbarian_tribe(-1);
		}
		if (!t->has_city()) t->clear_flags(rules_state, 0, 3, nx, ny);
		t->clear_flags(rules_state, 0, 0x3c, -1, -1);
		if (!t->has_city() && !t->is_water()) t->set_flags(rules_state, 0, 0x40, nx, ny);
		for (int32_t id = 0; id <= rules_state.unit_list.last; ++id) {
			Unit* target = find_unit(&rules_state.unit_list, id);
			if (!target || target->x != nx || target->y != ny || target->has_ability(rules_state, 0x10)) continue;
			Unit* container = find_unit(&rules_state.unit_list, target->container);
			if (container && container->has_ability(rules_state, 0x12)) continue;
			const int32_t kind = civ3::scenario::unit_type(rules_state, target->type)->unit_class;
			if (target->defence_strength(rules_state) > 0 &&
			    !((kind == UnitType::land || kind == UnitType::sea) && hit_points(rules_state, target) < 2) && draw(rules_state, 3) == 0) {
				if (target->state != Unit::fortified && target->state != 0xf) target->set_state(rules_state, 0);
				const int32_t left = std::max(hit_points(rules_state, target) / 2, 1);
				target->damage = std::max(target->max_hit_points(rules_state) - left, 0);
			} else {
				remove_unit(rules_state, target);
			}
		}
		const int32_t terrain = static_cast<int32_t>(t->terrain_rule_74(rules_state));
		if (terrain != -1 && terrain < 4)
			rules_state.scenario.map.change_tile_terrain(rules_state, terrain, nx, ny);
		player(rules_state, u->owner)->reveal_tile(rules_state, nx, ny);
	});
	for (int32_t p = 1; p < 32; ++p)
		if (alive(rules_state, p) && victims[p])
			player(rules_state, u->owner)->count_aggression(rules_state, p, 8);
	if (civ3::game::the_interface().tile_on_screen(x, y, 0, 0) &&
	    (map::tile_at(rules_state, x, y)->explored & (1u << (player_id(rules_state, civ3::game::the_interface().screen_player()) & 31))))
		civ3::game::the_interface().redraw_map();
}

