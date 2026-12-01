// A unit's transport and air missions (civ3/include/civ3/game/unit.h):
// boarding a transport or
// an army and leaving it, a transport's passengers set down, an airdrop and
// its landing, an airlift, a rebase, an air recon and its end, a precision
// strike, and an aircraft's flight over a tile, where SAMs, flak and
// interceptors may bring it down.
//
// The original reads the players' fields through the players_ globals where
// it indexes them by a player, and through the player's address where it has
// one; the hand-written code does the same, as the tester keeps the two
// apart. The locals whose addresses the original passes on (the walks' next
// slot, neighbor_offset's offsets, the labels' numbers, a fill value) stay
// where its frame has them, and the calls are below them.

#include "civ3/game/unit_state.h"
#include "civ3/game/interface.h"
#include "civ3/net/state.h"
#include "civ3/engine/state.h"
#include "civ3/game/int_vector.h"
#include "civ3/engine/snippets.h"
#include "civ3/globals.h"
#include "civ3/engine/files.h"
#include "civ3/game/scenario.h"
#include "civ3/net/multiplayer.h"
#include "civ3/game/clamp.h"
#include "civ3/game/path_finder.h"
#include "civ3/source_literals.h"
#include "civ3/exe_names.h"
#include "civ3/crt/strings.h"
#include "civ3/game/biq/game_rules.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/city.h"
#include "civ3/game/fighter.h"
#include "civ3/game/game.h"
#include "civ3/game/id_list.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/random.h"
#include "civ3/game/sight.h"
#include "civ3/game/tile.h"
#include "civ3/game/unit.h"
#include "civ3/net/mp_queries.h"
#include "civ3/net/senders.h"
#include "civ3/game/state.h"

namespace {
namespace source_literals {

CIV3_STRING(str_airdrop_failed, "AIRDROPFAILED");
CIV3_STRING(str_disembark, "DISEMBARK");
CIV3_STRING(str_made_airdrop, "MADEAIRDROP");

} // namespace source_literals
} // namespace

namespace {

using civ3::City;
using civ3::Game;
using civ3::IdList;
using civ3::Map;
using civ3::Player;
using civ3::Tile;
using civ3::Unit;
using civ3::biq::UnitType;
using civ3::units::Stack;
constexpr uint32_t none = 0xFFFFFFFFu;
// The unit's status bits: has attacked (or struck), and has an air recon
// out.
constexpr uint32_t has_attacked = 4, recon_out = 8;
// The city's status bit of an airlift out of it this turn.
constexpr uint32_t airlifted = 4;
// The orders (Unit::State) of a passenger and of air superiority.
constexpr int32_t loaded = 1, air_superiority = 0xf;
// The air class (UnitType::unit_class), and the type's action of an
// airdrop (actions[1] bit 5), whose units show theirs.
constexpr int32_t air = 2;
constexpr uint32_t airdrop_action = 0x20;
// The tiles an air recon sees: neighbor_offset's 0 to 24.
constexpr int32_t recon_tiles = 25;
// The interceptions' draws: of 100 against the RULE's chance, and a
// precision strike's second bombard, by 32, on a draw of 0.
constexpr uint32_t percent = 100, second_strike = 0x20;
// The defenders of a tile an aircraft flies over that the flak takes: the
// four with the best air defence.
// The network game's unit actions (mp_send_unit_action's kind): an SAM's
// interception, an airdrop of an aircraft, of a paratrooper, and flak's.
constexpr uint32_t action_sam = 5, action_air_drop = 7, action_paradrop = 8, action_flak = 9;
// The main screen's wait after an aircraft's airdrop, and the game's
// debug bits that show other players' fights (Game::debug_bits), cleared in
// a network game.
constexpr uint32_t drop_pause = 500, debug_show = 8, debug_network = 0xc;
// The popup's choices: none, all, then each unit by its id plus 2.
constexpr int32_t choose_none = 0, choose_all = 1, choice_ids = 2;
// The labels' numbers: hit points up to 9999.
constexpr int32_t most_hp = 9999;

int32_t screen_id(civ3::GameState& rules_state) { return civ3::player(rules_state, civ3::game::the_interface().screen_player())->id; }
int32_t road_rate(civ3::GameState& rules_state) { return rules_state.scenario.rules.road_movement_rate; }

bool type_has(civ3::GameState& rules_state, int32_t type, int32_t ability) {
	return civ3::scenario::unit_type(rules_state, type)->has_ability(ability);
}
// What the original inlines of has_ability: the unit's army's type's
// ability looked up first, then its own type's, then the army's.
bool type_or_army_has(civ3::GameState& rules_state, Unit* u, int32_t ability) {
	const int32_t of_army = u->army_type(rules_state);
	if (type_has(rules_state, u->type, ability)) return true;
	return of_army != -1 && type_has(rules_state, of_army, ability);
}
int32_t draw(civ3::GameState& rules_state, uint32_t limit) {
	return rules_state.game.random.draw(limit) & 0xffff;
}
// Whether it has moves left: its moves less those used, above 0.
bool inlined_moves_left(civ3::GameState& rules_state, Unit* u) {
	const int32_t used = u->moves_used;
	return u->max_move_points(rules_state) - used > 0;
}
// Whether the screen player sees (x, y) now: the first of the tile's bits by
// its index, the others by tile_at.
bool screen_sees(civ3::GameState& rules_state, int32_t x, int32_t y) {
	const uint32_t first = civ3::map::tile_at(rules_state, x, y)->visible[0];
	Tile* t1 = civ3::map::tile_at(rules_state, x, y);
	const uint32_t second = t1->visible[1];
	Tile* t2 = civ3::map::tile_at(rules_state, x, y);
	const uint32_t third = t2->visible[2];
	Tile* t3 = civ3::map::tile_at(rules_state, x, y);
	return ((first | t3->visible_by_recon | third | second) & civ3::bit(screen_id(rules_state))) != 0;
}
// Whether a network game's message of another player's unit is this
// machine's to send: the host's, of a computer's unit.
bool sends_for(civ3::GameState& rules_state, Unit* u) {
	if (u->owner == civ3::game::the_interface().screen_player()) return true;
	return civ3::net::is_multiplayer_host() && !civ3::game::player_is_human(rules_state, civ3::player(rules_state, u->owner)->id);
}
void unit_action(Unit* u, uint32_t kind, int32_t x, int32_t y) {
	civ3::the_mp_object().MpObject::send_unit_action(u->id, 0, none, 0, kind, x, y, 0, none);
}
// The game's debug bit of showing others' fights, which a network game
// clears first.
bool shows_all(civ3::GameState& rules_state) {
	Game* game = &rules_state.game;
	if (civ3::net::is_multiplayer()) game->debug_bits &= ~debug_network;
	return (game->debug_bits & debug_show) != 0;
}

// The game's temporary string, appended to as the original inlines strcat.
void append(const char* s) {
	char* end = civ3::temp_str().ptr();
	while ((*reinterpret_cast<uint8_t*>(end))) end += 1;
	uint8_t b;
	do {
		b = (*reinterpret_cast<const uint8_t*>(s));
		s += 1;
		(*reinterpret_cast<uint8_t*>(end)) = b;
		end += 1;
	} while (b);
}

} // namespace

void civ3::Unit::load(civ3::GameState& rules_state, Unit* transport) {
	Unit* u = this;
	u->container = transport->id;
	u->set_state(rules_state, loaded);
	if (type_has(rules_state, transport->type, UnitType::army)) transport->load_into_army(rules_state, u);
}

// The checks of the destination are can_disembark_anything's, but the
// terrain's, the moves' and the attack's as calls.
void civ3::Unit::disembark(civ3::GameState& rules_state, int32_t x, int32_t y) {
	Unit* u = this;
	const auto moves_on = [&] {
		if (!rules_state.scenario.map.in_bounds(x, y)) return true;
		if (u->x == x && u->y == y) return true;
		const uint32_t terrain = civ3::map::tile_at(rules_state, x, y)->terrain_type();
		if (u->terrain_impassable(rules_state, static_cast<int32_t>(terrain))) return false;
		if (u->moves_left(rules_state) <= 0) return false;
		const int32_t holder = map::holder_at(rules_state, x, y, -1, true);
		if (holder == -1 || holder == u->owner) return true;
		return static_cast<uint8_t>(u->can_attack_ashore(rules_state, false)) != 0;
	};
	if (moves_on()) {
		Map* map = &rules_state.scenario.map;
		if (map->in_bounds(x, y) && !(u->x == x && u->y == y)) {
			const uint32_t direction = static_cast<uint32_t>(rules_state.scenario.map.neighbor_index(u->x, u->y, x, y, 9));
			u->step(rules_state, static_cast<int32_t>(direction), false);
		} else {
			u->container = -1;
			u->set_state(rules_state, 0);
			u->set_target(rules_state, u->x, u->y);
		}
	}
	if (u->max_hit_points(rules_state) - u->damage > 0) u->animation.queued_kind = 1;
}

// The frame: the walk's next slot at 0xac below the entry esp, the labels'
// numbers at 0xa0 and 0x50 below it.
int32_t civ3::Unit::disembark_passengers(civ3::GameState& rules_state, int32_t x, int32_t y) {
	Unit* t = this;
	int32_t next{};
	int32_t hp_storage[20]{};
	auto&& hp = hp_storage;
	int32_t max_hp_storage[20]{};
	auto&& max_hp = max_hp_storage;
	civ3::game::Popup form(civ3::game::PopupKind::shared);
	IdList* units = &rules_state.unit_list;
	const auto all = [&] {
		bool stop = false;
		while (t->can_disembark_anything(rules_state, x, y)) {
			if (stop) return;
			if (!rules_state.scenario.map.in_bounds(t->x, t->y)) continue;
			const Stack s{&next};
			for (int32_t id = s.first(rules_state, map::tile_at(rules_state, t->x, t->y)); id != -1; id = s.after(rules_state)) {
				Unit* v = find_unit(units, id);
				if (!v || v->container != t->id) continue;
				if (civ3::net::is_multiplayer() &&
				    static_cast<uint8_t>(the_mp_object().MpObject::unit_busy(v->id)))
					stop = true;
				else
					v->disembark(rules_state, x, y);
				if (civ3::net::is_multiplayer()) the_mp_object().MpObject::send_unit_moved(v, 0);
			}
		}
	};
	if (t->owner != civ3::game::the_interface().screen_player() || civ3::net::is_multiplayer()) {
		all();
		return 0;
	}

	// The screen player chooses: none, all, or one by its label.
	form.text(::source_literals::str_disembark.ptr(), static_cast<int32_t>(none), nullptr, 0);
	bool found = false;
	for (int32_t id = civ3::map::first_unit_at(rules_state, t->x, t->y, &next);
	     id != -1;) {
		Unit* v = find_unit(units, id);
		if (v && v->container == t->id) [&] {
			if (rules_state.scenario.map.in_bounds(x, y) &&
			    !static_cast<uint8_t>(v->is_at(x, y))) {
				const uint32_t terrain = map::tile_at(rules_state, x, y)->terrain_type();
				if (v->terrain_impassable(rules_state, static_cast<int32_t>(terrain))) return;
				if (v->moves_left(rules_state) <= 0) return;
				const int32_t holder = map::holder_at(rules_state, x, y, -1, true);
				if (holder != -1 && holder != v->owner &&
				    !static_cast<uint8_t>(v->can_attack_ashore(rules_state, false)))
					return;
			}
			found = true;
			civ3::temp_str()[0] = 0;
			// A fighting unit's experience and, outside an army, its hit
			// points: "Veteran (3/4) ".
			if (v->attack_strength(rules_state) > 0 || v->defence_strength(rules_state) > 0) [&] {
				append(rules_state.scenario.experience[v->experience].name.ptr());
				append(::civ3::source_literals::str_space.ptr());
				Unit* army{static_cast<Unit*>((id_list::object(units, v->container)))};
				if (army && army->has_ability(rules_state, UnitType::army)) return;
				append(::civ3::source_literals::str_open_paren.ptr());
				const int32_t left = v->max_hit_points(rules_state) - v->damage;
				const uint32_t clamped = static_cast<uint32_t>(civ3::clamp_int(left, 0, most_hp));
				civ3::crt::write_decimal(reinterpret_cast<char*>(hp), static_cast<int32_t>(clamped));
				append(reinterpret_cast<const char*>(hp));
				append(::civ3::source_literals::str_slash.ptr());
				civ3::crt::write_decimal(reinterpret_cast<char*>(max_hp), v->max_hit_points(rules_state));
				append(reinterpret_cast<const char*>(max_hp));
				append(::civ3::source_literals::str_close_paren.ptr());
				append(::civ3::source_literals::str_space.ptr());
			}();
			append(v->name[0] ? v->name.ptr() : civ3::scenario::unit_type(rules_state, v->type)->name.ptr());
			append(::civ3::source_literals::str_dot.ptr());
			form.add_choice(civ3::temp_str().ptr(), v->id + choice_ids);
		}();
		id = Stack{&next}.after(rules_state);
	}
	if (!found) return 0;
	const auto choice = form.show();
	if (choice == choose_none) return 0;
	if (choice <= choose_all) {
		all();
		return 0;
	}
	if (Unit* v = find_unit(units, choice - choice_ids))
		v->disembark(rules_state, x, y);
	return 0;
}

// The units it carries dropped at (x, y), each by its own airdrop, then
// the aircraft's pause where the screen shows it, and its moves.
void civ3::Unit::airdrop_passengers(civ3::GameState& rules_state, int32_t x, int32_t y) {
	Unit* u = this;
	IdList* units = &rules_state.unit_list;
	for (int32_t i = 0; i <= units->last; ++i) {
		Unit* v{static_cast<Unit*>(units->object(i))};
		if (v && v->container == u->id) v->airdrop(rules_state, x, y);
	}
	if (civ3::game::the_interface().watches(x, y, u) &&
	    !civ3::net::is_multiplayer())
		civ3::game::the_interface().wait(static_cast<int32_t>(drop_pause), 0);
	u->moves_used = u->moves_used + road_rate(rules_state);
}

// An aircraft drops its passengers after its flight over the tile; a unit
// that shows its drop lands with its animation; a network game sends the
// drop instead, where it is this machine's.
void civ3::Unit::airdrop(civ3::GameState& rules_state, int32_t x, int32_t y) {
	Unit* u = this;
	const auto watched = [&] {
		return civ3::game::the_interface().watches(x, y, u) ||
		       civ3::net::is_multiplayer();
	};
	if (civ3::scenario::unit_type(rules_state, u->type)->unit_class == air) {
		if (u->try_flying_over_tile(rules_state, x, y)) return;
		if (watched()) {
			if (civ3::net::is_multiplayer()) {
				if (sends_for(rules_state, u)) unit_action(u, action_air_drop, x, y);
				return;
			}
			u->animate_air_drop(rules_state, x, y);
		}
		u->airdrop_passengers(rules_state, x, y);
		return;
	}
	if (watched() && (civ3::scenario::unit_type(rules_state, u->type)->actions[1] & airdrop_action) && u->container == -1) {
		if (civ3::net::is_multiplayer()) {
			if (sends_for(rules_state, u)) unit_action(u, action_paradrop, x, y);
			return;
		}
		u->animate_paradrop(rules_state, x, y);
	}
	u->land_airdrop(rules_state, x, y);
}

// A drop onto water or another's held tile fails (AIRDROPFAILED to its
// owner at the screen) and the unit is gone; else it moves there, told
// (MADEAIRDROP) to the screen player where it sees the tile, or every drop
// with the game's debug bit, and spends its moves.
void civ3::Unit::land_airdrop(civ3::GameState& rules_state, int32_t x, int32_t y) {
	Unit* u = this;
	const auto message = [&](const char* key) {
		civ3::game::the_interface().map_message(x, y, key, 1);
	};
	const auto fail = [&] {
		if (u->owner == civ3::game::the_interface().screen_player()) message(::source_literals::str_airdrop_failed.ptr());
		if (civ3::net::is_multiplayer())
			the_mp_object().MpObject::despawn(u->id, 0, 1, 0, 0, 0);
		else
			u->despawn(rules_state, 0, true, false, false, false, false, false);
	};
	if (static_cast<uint8_t>(civ3::map::tile_at(rules_state, x, y)->is_water())) {
		fail();
		return;
	}
	const int32_t holder = map::holder_at(rules_state, x, y, -1, true);
	if (holder != -1 && holder != u->owner) {
		fail();
		return;
	}
	if (u->owner != civ3::game::the_interface().screen_player() && (screen_sees(rules_state, x, y) || shows_all(rules_state))) {
		char* const adjective = civ3::player(rules_state, u->owner)->civ_adjective(rules_state);
		civ3::engine::text_param_string(0, adjective, static_cast<int32_t>(none), static_cast<int32_t>(none));
		message(::source_literals::str_made_airdrop.ptr());
	}
	u->move(rules_state, x, y);
	u->moves_used = u->max_move_points(rules_state);
}

// The city or airbase it leaves marked as airlifted from this turn, then
// the move, which spends its moves.
void civ3::Unit::airlift(civ3::GameState& rules_state, int32_t x, int32_t y) {
	Unit* u = this;
	if (City* city = map::city_at(rules_state, u->x, u->y)) {
		city->status |= airlifted;
	} else if (static_cast<uint8_t>(civ3::map::tile_at(rules_state, u->x, u->y)->has_airfield(0))) {
		const auto id = static_cast<int16_t>(civ3::map::tile_at(rules_state, u->x, u->y)->get_building());
		if (MapBuilding* base = static_cast<MapBuilding*>(rules_state.airbase_list.object(id))) base->airlifted = 1;
	}
	u->move(rules_state, x, y);
	u->moves_used = u->max_move_points(rules_state);
}

// The move, a road move's cost, and outside a city or its owner's airbase
// the carrier it lands on (a network game sends it, where it is this
// machine's), as a passenger, or a unit of an army.
void civ3::Unit::rebase(civ3::GameState& rules_state, int32_t x, int32_t y) {
	Unit* u = this;
	// At each original's depth, as confirm_war's callers (ai_units.cpp).
	u->move(rules_state, x, y);
	u->moves_used = u->moves_used + road_rate(rules_state);
	if (civ3::map::tile_at(rules_state, x, y)->has_city()) return;
	if (static_cast<uint8_t>(civ3::map::tile_at(rules_state, x, y)->has_airfield(0)) &&
	    static_cast<int32_t>(civ3::map::tile_at(rules_state, x, y)->building_owner(rules_state)) == u->owner)
		return;
	Unit* carrier = u->select_transport(rules_state, x, y, true);
	if (!carrier) return;
	if (civ3::net::is_multiplayer()) {
		if (u->owner != civ3::game::the_interface().screen_player() && (civ3::game::player_is_human(rules_state, civ3::player(rules_state, u->owner)->id) || !civ3::net::is_multiplayer_host())) return;
		the_mp_object().MpObject::send_rebase(u->id, carrier->id);
		return;
	}
	u->container = carrier->id;
	u->set_state(rules_state, loaded);
	if (type_has(rules_state, carrier->type, UnitType::army)) carrier->load_into_army(rules_state, u);
}

// The recon's tiles, neighbor_offset's 0 to 24 around (x, y), seen by the
// owner; its dx is y's argument slot and its dy a local.
void civ3::Unit::air_recon(civ3::GameState& rules_state, int32_t x, int32_t y) {
	Unit* u = this;
	int32_t dx = y;
	int32_t dy{};
	u->status |= recon_out;
	u->recon_x = x;
	u->recon_y = y;
	Map* map = &rules_state.scenario.map;
	for (int32_t k = 0; k < recon_tiles; ++k) {
		map::neighbor_offset(k, &dx, &dy);
		const int32_t nx = civ3::map::wrap_coord(dx + x, map->width, map->wrap_flags & Map::wraps_x);
		const int32_t ny = civ3::map::wrap_coord(dy + y, map->height, map->wrap_flags & Map::wraps_y);
		if (map->in_bounds(nx, ny)) civ3::player(rules_state, u->owner)->see_by_air_recon(rules_state, nx, ny);
	}
	u->moves_used = u->max_move_points(rules_state);
}

// The recon's tiles unseen by the owner but where another of its units with
// a recon out stands. The frame's locals are at the original's places.
void civ3::Unit::clear_air_recon(civ3::GameState& rules_state) {
	Unit* u = this;
	int32_t next{};
	int32_t dx{};
	int32_t dy{};
	u->status &= ~recon_out;
	Map* map = &rules_state.scenario.map;
	IdList* units = &rules_state.unit_list;
	for (int32_t k = 0; k < recon_tiles; ++k) {
		map::neighbor_offset(k, &dx, &dy);
		const int32_t nx = map->wrap_x(u->recon_x + dx);
		const int32_t ny = map->wrap_y(u->recon_y + dy);
		if (!map->in_bounds(nx, ny)) continue;
		bool other = false;
		if (map->in_bounds(nx, ny)) {
			const Stack s{&next};
			for (int32_t id = s.first(rules_state, civ3::map::tile_at(rules_state, nx, ny)); id != -1; id = s.after(rules_state)) {
				Unit* v = find_unit(units, id);
				if (v && v->owner == u->owner && (v->status & recon_out)) {
					other = true;
					break;
				}
			}
		}
		if (!other) civ3::player(rules_state, u->owner)->unsee_by_air_recon(rules_state, nx, ny);
	}
	u->recon_x = -1;
	u->recon_y = -1;
}

// A strike on a city: war on its owner confirmed (and declared on a
// computer's outside a network game), the flight over its tile, the
// animation where the screen shows it, a bombard of its buildings where it
// has any, else of its people, a second one on a draw of 0 in 32, and the
// unit's attack and a road move's cost.
void civ3::Unit::precision_strike(civ3::GameState& rules_state, int32_t x, int32_t y) {
	Unit* u = this;
	City* city = map::city_at(rules_state, x, y);
	if (!city) return;
	const int32_t owner = city->owner;
	if (!civ3::net::is_multiplayer() && !u->confirm_war(rules_state, owner, true)) return;
	if (civ3::net::is_multiplayer() && !civ3::game::player_is_human(rules_state, civ3::player(rules_state, u->owner)->id))
		civ3::player(rules_state, u->owner)->declare_war(rules_state, int32_t{city->owner}, 0);
	u->may_declare_war(rules_state, int32_t{city->owner}, true);
	if (u->try_flying_over_tile(rules_state, x, y)) return;
	if (civ3::game::the_interface().watches(x, y, u))
		u->animate_strike(rules_state, x, y);
	const auto bombard = [&] {
		const bool buildings = static_cast<uint8_t>(city->has_improvements(rules_state)) != 0;
		rules_state.scenario.fighter.bombard_city(rules_state, u, city, buildings ? 1 : 0, 0);
	};
	bombard();
	if (draw(rules_state, second_strike) == 0) bombard();
	u->status |= has_attacked;
	u->moves_used = u->moves_used + road_rate(rules_state);
}

// The frame: the walk's next slot, 8 below the entry esp,
// and the fill value of the flak's vector 4 below it.
bool civ3::Unit::try_flying_over_tile(civ3::GameState& rules_state, int32_t x, int32_t y) {
	Unit* u = this;
	int32_t next{};
	IdList* units = &rules_state.unit_list;
	const auto enemy_of = [&](Unit* v) {
		return civ3::player(rules_state, v->owner)->is_enemy_unit(rules_state, u) != 0;
	};
	// The RULE's chance of an interception, of a stealth aircraft's apart.
	const auto intercepted = [&] {
		return draw(rules_state, percent) <
		       (type_or_army_has(rules_state, u, UnitType::stealth) ? rules_state.scenario.rules.stealth_intercept_chance
		                                                   : rules_state.scenario.rules.air_intercept_chance);
	};
	// Brought down: shown where the screen sees it, told to its owner at the
	// screen, and gone; a network game sends the action instead, where it is
	// this machine's.
	const auto shot_down = [&](uint32_t action, const char* key) {
		if (civ3::net::is_multiplayer()) {
			if (sends_for(rules_state, u)) unit_action(u, action, x, y);
			return true;
		}
		const bool seen = screen_sees(rules_state, x, y) &&
		                  u->is_visible_to(rules_state, civ3::game::the_interface().screen_player(), 1);
		if (seen || shows_all(rules_state)) u->animate_interception(rules_state, x, y);
		if (u->owner == civ3::game::the_interface().screen_player())
			civ3::game::the_interface().map_message(x, y, key, 0);
		if (civ3::net::is_multiplayer())
			the_mp_object().MpObject::despawn(u->id, 0, 0, 1, 0, 0);
		else
			u->despawn(rules_state, 0, false, true, false, false, false, false);
		return true;
	};

	// The city's SAMs: a chance, a road move's cost, then a draw against the
	// aircraft's defence.
	if (City* city = map::city_at(rules_state, x, y);
	    city && civ3::player(rules_state, int32_t{city->owner})->is_enemy_unit(rules_state, u)) {
		const auto sam = city->air_defence(rules_state);
		if (sam > 0 && intercepted()) {
			u->moves_used = u->moves_used + road_rate(rules_state);
			const int32_t roll = draw(rules_state, static_cast<uint32_t>(u->defence_strength(rules_state) + sam));
			if (roll < u->defence_strength(rules_state)) return true;
			return shot_down(action_sam, ::civ3::source_literals::str_air_sam_intercepted.ptr());
		}
	}

	// The flak of the four enemy units on the tile with the best air
	// defence: each an aircraft's draw against
	// its experience and defence.
	const auto flak = rules_state.flak_units;
	for (uint32_t i = 0; i < flak_slots; ++i) flak[i] = nullptr;
	if (rules_state.scenario.map.in_bounds(x, y)) {
		const Stack s{&next};
		for (int32_t id = s.first(rules_state, civ3::map::tile_at(rules_state, x, y)); id != -1; id = s.after(rules_state)) {
			Unit* v = find_unit(units, id);
			if (!v || !enemy_of(v) || civ3::scenario::unit_type(rules_state, v->type)->air_defence <= 0) continue;
			uint32_t i = 0;
			while (i < flak_slots && flak[static_cast<int32_t>(i)]) ++i;
			if (i == flak_slots) {
				for (i = 0; i < flak_slots; ++i) {
					Unit* held = flak[static_cast<int32_t>(i)];
					if (civ3::scenario::unit_type(rules_state, held->type)->air_defence < civ3::scenario::unit_type(rules_state, v->type)->air_defence) break;
				}
				if (i == flak_slots) continue;
			}
			flak[static_cast<int32_t>(i)] = v;
		}
	}
	for (uint32_t i = 0; i < flak_slots; ++i) {
		Unit* gun = flak[i];
		if (!gun) continue;
		const int32_t experience = u->experience + 1;
		const int32_t odds = u->defence_strength(rules_state) * experience * 5;
		if (draw(rules_state, static_cast<uint32_t>(civ3::scenario::unit_type(rules_state, gun->type)->air_defence + odds)) >= odds)
			return shot_down(action_flak, ::civ3::source_literals::str_air_flak_intercepted.ptr());
	}

	// The interceptors: an enemy aircraft on air superiority with moves left
	// within half its range (at least 1, none for no range) of (x, y), on a
	// chance; it spends its moves and fights the aircraft.
	for (int32_t i = 0; i <= units->last; ++i) {
		Unit* v{static_cast<Unit*>(units->object(i))};
		if (!v || !enemy_of(v)) continue;
		UnitType* vt = civ3::scenario::unit_type(rules_state, v->type);
		if (vt->unit_class != air || v->state != air_superiority || !inlined_moves_left(rules_state, v)) continue;
		const int32_t range = civ3::scenario::unit_type(rules_state, v->type)->operational_range;
		const int32_t reach = range ? (range / 2 > 1 ? range / 2 : 1) : 0;
		if (!rules_state.path_finder.in_range(rules_state, v->x, v->y, x, y, reach))
			continue;
		if (!intercepted()) continue;
		u->moves_used = u->moves_used + road_rate(rules_state);
		v->moves_used = v->max_move_points(rules_state);
		v->set_state(rules_state, 0);
		if (civ3::net::is_multiplayer()) {
			if (sends_for(rules_state, u))
				the_mp_object().MpObject::send_interception(v->id, u->id, x, y);
			return true;
		}
		rules_state.scenario.fighter.air_combat(rules_state, v, u, x, y);
		return true;
	}
	return false;
}

