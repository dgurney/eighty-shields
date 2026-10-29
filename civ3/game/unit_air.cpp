// A unit's transport and air missions (civ3/include/civ3/game/unit.h,
// docs/re/units.md, "Transport and air missions"): boarding a transport or
// an army and leaving it, a transport's passengers set down, an airdrop and
// its landing, an airlift, a rebase, an air recon and its end, a precision
// strike, and an aircraft's flight over a tile, where SAMs, flak and
// interceptors may bring it down. The code is the same in both releases
// but for the frames below.
//
// The original reads the players' fields through the players_ globals where
// it indexes them by a player, and through the player's address where it has
// one; the hand-written code does the same, as the tester keeps the two
// apart. The locals whose addresses the original passes on (the walks' next
// slot, neighbor_offset's offsets, the labels' numbers, a fill value) stay
// where its frame has them, and the calls are below them.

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
#include "civ3/override.h"

CIV3_RECOMPILED(get_popup_form);
CIV3_RECOMPILED(popup_form_set_text);
CIV3_RECOMPILED(popup_add_choice);
CIV3_RECOMPILED(popup_show);
CIV3_RECOMPILED(tile_first_unit_at);
CIV3_RECOMPILED(unit_moves_left);
CIV3_RECOMPILED(unit_is_at);
CIV3_RECOMPILED(unit_terrain_impassable);
CIV3_RECOMPILED(unit_can_attack_ashore);
CIV3_HAND_WRITTEN(unit_add_to_army);
CIV3_HAND_WRITTEN(unit_despawn);
CIV3_RECOMPILED(map_neighbor_index);
CIV3_HAND_WRITTEN(main_screen_map_message);
CIV3_RECOMPILED(main_screen_watches_unit_at);
CIV3_RECOMPILED(animator_wait);
CIV3_RECOMPILED(player_is_enemy_unit);
CIV3_RECOMPILED(player_civ_adjective);
CIV3_RECOMPILED(text_param_string);
CIV3_RECOMPILED(city_air_defence);
CIV3_RECOMPILED(city_has_improvements);
CIV3_RECOMPILED(path_finder_in_range);
CIV3_RECOMPILED(fighter_air_combat);
CIV3_RECOMPILED(unit_animate_interception);
CIV3_RECOMPILED(unit_animate_strike);
CIV3_RECOMPILED(unit_animate_air_drop);
CIV3_RECOMPILED(unit_animate_paradrop);
CIV3_RECOMPILED(int_vector_resize);
CIV3_RECOMPILED(int_vector_size);
CIV3_RECOMPILED(int_vector_at);
CIV3_RECOMPILED(vector_out_of_range);
CIV3_RECOMPILED(mp_despawn);
CIV3_RECOMPILED(mp_send_unit_action);
CIV3_RECOMPILED(mp_send_rebase);
CIV3_RECOMPILED(mp_send_interception);
CIV3_RECOMPILED(mp_send_unit_moved);
CIV3_RECOMPILED(mp_unit_busy);
CIV3_HAND_WRITTEN(is_multiplayer);
CIV3_HAND_WRITTEN(is_multiplayer_host);
CIV3_HAND_WRITTEN(unit_set_state);
CIV3_HAND_WRITTEN(unit_move);
CIV3_HAND_WRITTEN(unit_disembark);
CIV3_HAND_WRITTEN(clamp_int);
CIV3_HAND_WRITTEN(_itoa);

namespace {

using civ3::City;
using civ3::Field;
using civ3::Game;
using civ3::gaddr;
using civ3::IdList;
using civ3::Map;
using civ3::Player;
using civ3::Ptr;
using civ3::Tile;
using civ3::Unit;
using civ3::biq::UnitType;
using civ3::units::Stack;
using rc::Cpu;

constexpr uint32_t none = 0xFFFFFFFFu;
constexpr uint32_t player_size = sizeof(Player::Layout);
// The type abilities the missions ask: an army's, which a passenger boards
// as one of its units, and stealth's, which the interceptions' odds treat
// apart [guess: what 0x15 is].
constexpr int32_t army_ability = 0x12, stealth = 0x15;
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
constexpr uint32_t flak_units = 4;
// The network game's unit actions (mp_send_unit_action's kind): an SAM's
// interception, an airdrop of an aircraft, of a paratrooper, and flak's.
constexpr uint32_t action_sam = 5, action_air_drop = 7, action_paradrop = 8, action_flak = 9;
// The main screen's wait after an aircraft's airdrop, and the game's
// debug bits that show other players' fights (Game::debug_bits), cleared in
// a network game.
constexpr uint32_t drop_pause = 500, debug_show = 8, debug_network = 0xc;
// The popup's choices: none, all, then each unit by its id plus 2.
constexpr int32_t choose_none = 0, choose_all = 1, choice_ids = 2;
constexpr uint32_t popup_choices = 0x1468;
// The labels' numbers: hit points up to 9999.
constexpr int32_t most_hp = 9999;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t plus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) + u32(b)); }
int32_t minus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) - u32(b)); }
int32_t times(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) * u32(b)); }
uint32_t bit(int32_t id) { return 1u << (u32(id) & 31); }

Player player_of(const Cpu& c, int32_t p) { return civ3::player(c, u32(p)); }
template <class T> Field<T> of_player(const Cpu& c, uint32_t first, int32_t p) {
	return {c.mem, first + u32(p) * player_size};
}
int32_t screen_player(const Cpu& c) { return Field<int32_t>(c.mem, civ3::globals::screen_player); }
int32_t screen_id(const Cpu& c) { return of_player<int32_t>(c, civ3::globals::players_id, screen_player(c)); }
bool multiplayer(Cpu& c, uint32_t depth) { return static_cast<uint8_t>(civ3::call_at(c, depth, civ3_is_multiplayer)) != 0; }
bool host(Cpu& c, uint32_t depth) {
	return static_cast<uint8_t>(civ3::method_at(c, depth, civ3_is_multiplayer_host, civ3::globals::mp_host)) != 0;
}
bool human(const Cpu& c, int32_t player) {
	return (civ3::the_game(c).human_players() & bit(of_player<int32_t>(c, civ3::globals::players_id, player))) != 0;
}
UnitType type_of(const Cpu& c, int32_t t) { return Ptr<UnitType>(c.mem, civ3::globals::scenario_unit_types)[u32(t)]; }
int32_t road_rate(const Cpu& c) { return Field<int32_t>(c.mem, civ3::globals::scenario_road_movement_rate); }

int32_t tile_index(const Map& map, int32_t x, int32_t y) {
	return static_cast<int32_t>((u32(map.width() >> 1) * u32(y) + ((u32(x) & 0xFFFF) >> 1)) & 0xFFFF);
}
Tile tile_there(Cpu& c, uint32_t depth, int32_t x, int32_t y) {
	const Map map = civ3::the_map(c);
	return civ3::direct_at<civ3::map::tile>(c, depth, map, tile_index(map, x, y));
}
uint32_t tile_call(Cpu& c, uint32_t depth, const Tile& t, uint32_t slot, std::initializer_list<uint32_t> args = {}) {
	return civ3::virtual_at(c, depth, t.addr, slot, args);
}
bool on_map(const Map& m, int32_t x, int32_t y) { return x >= 0 && x < m.width() && y >= 0 && y < m.height(); }
int32_t wrapped(int32_t v, int32_t size, bool wraps) {
	if (!wraps) return v;
	if (v < 0) return plus(v, size);
	return v >= size ? minus(v, size) : v;
}
bool type_has(Cpu& c, uint32_t depth, int32_t type, int32_t ability) {
	return civ3::direct_at<civ3::biq::unit_type::has_ability>(c, depth, type_of(c, type), ability);
}
// What the original inlines of has_ability: the unit's army's type's
// ability looked up first, then its own type's, then the army's.
bool type_or_army_has(Cpu& c, uint32_t depth, const Unit& u, int32_t ability) {
	const int32_t of_army = civ3::direct_at<civ3::units::army_type>(c, depth, u);
	if (type_has(c, depth, u.type(), ability)) return true;
	return of_army != -1 && type_has(c, depth, of_army, ability);
}
int32_t draw(Cpu& c, uint32_t depth, uint32_t limit) {
	return civ3::direct_at<civ3::random::draw>(c, depth, civ3::the_game(c).random(), limit) & 0xffff;
}
// Whether it has moves left: its moves less those used, above 0.
bool moves_left(Cpu& c, uint32_t depth, const Unit& u) {
	const int32_t used = u.moves_used();
	return minus(civ3::direct_at<civ3::units::max_move_points>(c, depth, u), used) > 0;
}
// Whether the screen player sees (x, y) now: the first of the tile's bits by
// its index, the others by tile_at.
bool screen_sees(Cpu& c, uint32_t depth, int32_t x, int32_t y) {
	const uint32_t first = tile_there(c, depth, x, y).visible()[0];
	const Tile t1 = civ3::direct_at<civ3::map::tile_at>(c, depth, x, y);
	const uint32_t second = t1.visible()[1];
	const Tile t2 = civ3::direct_at<civ3::map::tile_at>(c, depth, x, y);
	const uint32_t third = t2.visible()[2];
	const Tile t3 = civ3::direct_at<civ3::map::tile_at>(c, depth, x, y);
	return ((first | t3.visible_by_recon() | third | second) & bit(screen_id(c))) != 0;
}
// Whether a network game's message of another player's unit is this
// machine's to send: the host's, of a computer's unit.
bool sends_for(Cpu& c, uint32_t depth, const Unit& u) {
	if (u.owner() == screen_player(c)) return true;
	return host(c, depth) && !human(c, u.owner());
}
void unit_action(Cpu& c, uint32_t depth, const Unit& u, uint32_t kind, int32_t x, int32_t y) {
	civ3::method_at(c, depth, civ3_mp_send_unit_action, civ3::globals::mp_object,
	                {u32(u.id()), 0, none, 0, kind, u32(x), u32(y), 0, none});
}
// The game's debug bit of showing others' fights, which a network game
// clears first.
bool shows_all(Cpu& c, uint32_t depth) {
	const Game game = civ3::the_game(c);
	if (multiplayer(c, depth)) game.debug_bits() &= ~debug_network;
	return (game.debug_bits() & debug_show) != 0;
}

// The game's temporary string, appended to as the original inlines strcat.
void append(Cpu& c, uint32_t s) {
	uint32_t end = civ3::globals::temp_str;
	while (rc::rd8(c.mem, end)) ++end;
	uint8_t b;
	do {
		b = rc::rd8(c.mem, s++);
		rc::wr8(c.mem, end++, b);
	} while (b);
}

} // namespace

namespace civ3::units {

void load(rc::Cpu& c, Unit u, Unit transport) {
	constexpr uint32_t depth = 8;
	u.container() = transport.id();
	method_at(c, depth, civ3_unit_set_state, u.addr, {u32(loaded)});
	if (type_has(c, depth, transport.type(), army_ability)) method_at(c, depth, civ3_unit_add_to_army, transport.addr, {u.addr});
}

// The checks of the destination are can_disembark_anything's, but the
// terrain's, the moves' and the attack's as calls.
void disembark(rc::Cpu& c, Unit u, int32_t x, int32_t y) {
	constexpr uint32_t depth = 0xc;
	const auto moves_on = [&] {
		if (!direct_at<map::in_bounds>(c, depth, the_map(c), x, y)) return true;
		if (u.x() == x && u.y() == y) return true;
		const uint32_t terrain = tile_call(c, depth, tile_there(c, depth, x, y), Tile::terrain_type);
		if (static_cast<uint8_t>(method_at(c, depth, civ3_unit_terrain_impassable, u.addr, {terrain}))) return false;
		if (static_cast<int32_t>(method_at(c, depth, civ3_unit_moves_left, u.addr)) <= 0) return false;
		const int32_t holder = direct_at<map::holder_at>(c, depth, x, y, -1, true);
		if (holder == -1 || holder == u.owner()) return true;
		return static_cast<uint8_t>(method_at(c, depth, civ3_unit_can_attack_ashore, u.addr, {0})) != 0;
	};
	if (moves_on()) {
		const Map map = the_map(c);
		if (on_map(map, x, y) && !(u.x() == x && u.y() == y)) {
			const uint32_t direction = method_at(c, depth, civ3_map_neighbor_index, globals::map,
			                                     {u32(u.x()), u32(u.y()), u32(x), u32(y), 9});
			virtual_at(c, depth, u.addr, Unit::step, {direction, 0});
		} else {
			u.container() = -1;
			method_at(c, depth, civ3_unit_set_state, u.addr, {0});
			virtual_at(c, depth, u.addr, Unit::set_target, {u32(u.x()), u32(u.y())});
		}
	}
	if (minus(direct_at<max_hit_points>(c, depth, u), u.damage()) > 0) u.animation().queued_kind() = 1;
}

// The frame: the walk's next slot at 0xac below the entry esp, the labels'
// numbers at 0xa0 and 0x50 below it, in both releases.
int32_t disembark_passengers(rc::Cpu& c, Unit t, int32_t x, int32_t y) {
	constexpr uint32_t depth = 0xbc;
	const uint32_t next = c.esp - 0xac, hp = c.esp - 0xa0, max_hp = c.esp - 0x50;
	const uint32_t form = call_at(c, depth, civ3_get_popup_form);
	const IdList units = the_unit_list(c);
	const auto all = [&] {
		bool stop = false;
		while (direct_at<can_disembark_anything>(c, depth, t, x, y)) {
			if (stop) return;
			if (!direct_at<map::in_bounds>(c, depth, the_map(c), t.x(), t.y())) continue;
			const Stack s{c, next};
			for (int32_t id = s.first(direct_at<map::tile_at>(c, depth, t.x(), t.y()), depth); id != -1; id = s.after()) {
				const Unit v = find_unit(units, id);
				if (!v || v.container() != t.id()) continue;
				if (multiplayer(c, depth) &&
				    static_cast<uint8_t>(method_at(c, depth, civ3_mp_unit_busy, globals::mp_object, {u32(v.id())})))
					stop = true;
				else
					method_at(c, depth, civ3_unit_disembark, v.addr, {u32(x), u32(y)});
				if (multiplayer(c, depth)) method_at(c, depth, civ3_mp_send_unit_moved, globals::mp_object, {v.addr, 0});
			}
		}
	};
	if (t.owner() != screen_player(c) || multiplayer(c, depth)) {
		all();
		return 0;
	}

	// The screen player chooses: none, all, or one by its label.
	method_at(c, depth, civ3_popup_form_set_text, form, {globals::script_path, globals::str_disembark, none, 0, 0, 0});
	bool found = false;
	for (int32_t id = static_cast<int32_t>(call_at(c, depth, civ3_tile_first_unit_at, {u32(t.x()), u32(t.y()), next}));
	     id != -1;) {
		const Unit v = find_unit(units, id);
		if (v && v.container() == t.id()) [&] {
			if (direct_at<map::in_bounds>(c, depth, the_map(c), x, y) &&
			    !static_cast<uint8_t>(method_at(c, depth, civ3_unit_is_at, v.addr, {u32(x), u32(y)}))) {
				const uint32_t terrain = tile_call(c, depth, direct_at<map::tile_at>(c, depth, x, y), Tile::terrain_type);
				if (static_cast<uint8_t>(method_at(c, depth, civ3_unit_terrain_impassable, v.addr, {terrain}))) return;
				if (static_cast<int32_t>(method_at(c, depth, civ3_unit_moves_left, v.addr)) <= 0) return;
				const int32_t holder = direct_at<map::holder_at>(c, depth, x, y, -1, true);
				if (holder != -1 && holder != v.owner() &&
				    !static_cast<uint8_t>(method_at(c, depth, civ3_unit_can_attack_ashore, v.addr, {0})))
					return;
			}
			found = true;
			rc::wr8(c.mem, globals::temp_str, 0);
			// A fighting unit's experience and, outside an army, its hit
			// points: "Veteran (3/4) ".
			if (direct_at<attack_strength>(c, depth, v) > 0 || direct_at<defence_strength>(c, depth, v) > 0) [&] {
				append(c, Field<uint32_t>(c.mem, globals::scenario_experience) + u32(v.experience()) * 0x2c + 4);
				append(c, globals::str_space);
				const Unit army{c.mem, direct_at<id_list::object>(c, depth, units, v.container())};
				if (army && direct_at<has_ability>(c, depth, army, army_ability)) return;
				append(c, globals::str_open_paren);
				const int32_t left = minus(direct_at<max_hit_points>(c, depth, v), v.damage());
				const uint32_t clamped = call_at(c, depth, civ3_clamp_int, {u32(left), 0, u32(most_hp)});
				call_at(c, depth, civ3__itoa, {clamped, hp, 10});
				append(c, hp);
				append(c, globals::str_slash);
				call_at(c, depth, civ3__itoa, {u32(direct_at<max_hit_points>(c, depth, v)), max_hp, 10});
				append(c, max_hp);
				append(c, globals::str_close_paren);
				append(c, globals::str_space);
			}();
			append(c, rc::rd8(c.mem, v.name().addr) ? v.name().addr : type_of(c, v.type()).name().addr);
			append(c, globals::str_dot);
			method_at(c, depth, civ3_popup_add_choice, form + popup_choices,
			          {globals::temp_str, u32(plus(v.id(), choice_ids))});
		}();
		id = Stack{c, next}.after();
	}
	if (!found) return 0;
	const auto choice = static_cast<int32_t>(method_at(c, depth, civ3_popup_show, form, {0, 0}));
	if (choice == choose_none) return 0;
	if (choice <= choose_all) {
		all();
		return 0;
	}
	if (const Unit v = find_unit(units, minus(choice, choice_ids)))
		method_at(c, depth, civ3_unit_disembark, v.addr, {u32(x), u32(y)});
	return 0;
}

// The units it carries dropped at (x, y), each by its own airdrop, then
// the aircraft's pause where the screen shows it, and its moves.
void airdrop_passengers(rc::Cpu& c, Unit u, int32_t x, int32_t y) {
	constexpr uint32_t depth = 0x10;
	const IdList units = the_unit_list(c);
	for (int32_t i = 0; i <= units.last(); ++i) {
		const Unit v{c.mem, units.object(i)};
		if (v && v.container() == u.id()) direct_at<airdrop>(c, depth, v, x, y);
	}
	if (static_cast<uint8_t>(method_at(c, depth, civ3_main_screen_watches_unit_at, globals::main_screen,
	                                  {u32(x), u32(y), u.addr})) &&
	    !multiplayer(c, depth))
		method_at(c, depth, civ3_animator_wait, globals::tile_effects, {drop_pause, 0});
	u.moves_used() = plus(u.moves_used(), road_rate(c));
}

// An aircraft drops its passengers after its flight over the tile; a unit
// that shows its drop lands with its animation; a network game sends the
// drop instead, where it is this machine's.
void airdrop(rc::Cpu& c, Unit u, int32_t x, int32_t y) {
	constexpr uint32_t depth = 0xc;
	const auto watched = [&] {
		return static_cast<uint8_t>(method_at(c, depth, civ3_main_screen_watches_unit_at, globals::main_screen,
		                                      {u32(x), u32(y), u.addr})) ||
		       multiplayer(c, depth);
	};
	if (type_of(c, u.type()).unit_class() == air) {
		if (direct_at<try_flying_over_tile>(c, depth, u, x, y)) return;
		if (watched()) {
			if (multiplayer(c, depth)) {
				if (sends_for(c, depth, u)) unit_action(c, depth, u, action_air_drop, x, y);
				return;
			}
			method_at(c, depth, civ3_unit_animate_air_drop, u.addr, {u32(x), u32(y)});
		}
		direct_at<airdrop_passengers>(c, depth, u, x, y);
		return;
	}
	if (watched() && (type_of(c, u.type()).actions()[1] & airdrop_action) && u.container() == -1) {
		if (multiplayer(c, depth)) {
			if (sends_for(c, depth, u)) unit_action(c, depth, u, action_paradrop, x, y);
			return;
		}
		method_at(c, depth, civ3_unit_animate_paradrop, u.addr, {u32(x), u32(y)});
	}
	direct_at<land_airdrop>(c, depth, u, x, y);
}

// A drop onto water or another's held tile fails (AIRDROPFAILED to its
// owner at the screen) and the unit is gone; else it moves there, told
// (MADEAIRDROP) to the screen player where it sees the tile, or every drop
// with the game's debug bit, and spends its moves.
void land_airdrop(rc::Cpu& c, Unit u, int32_t x, int32_t y) {
	constexpr uint32_t depth = 0x14;
	const auto message = [&](uint32_t key) {
		method_at(c, depth, civ3_main_screen_map_message, globals::main_screen, {u32(x), u32(y), key, 1});
	};
	const auto fail = [&] {
		if (u.owner() == screen_player(c)) message(globals::str_airdrop_failed);
		if (multiplayer(c, depth))
			method_at(c, depth, civ3_mp_despawn, globals::mp_object, {u32(u.id()), 0, 1, 0, 0, 0});
		else
			method_at(c, depth, civ3_unit_despawn, u.addr, {0, 1, 0, 0, 0, 0, 0});
	};
	if (static_cast<uint8_t>(tile_call(c, depth, tile_there(c, depth, x, y), Tile::is_water))) {
		fail();
		return;
	}
	const int32_t holder = direct_at<map::holder_at>(c, depth, x, y, -1, true);
	if (holder != -1 && holder != u.owner()) {
		fail();
		return;
	}
	if (u.owner() != screen_player(c) && (screen_sees(c, depth, x, y) || shows_all(c, depth))) {
		const uint32_t adjective = method_at(c, depth, civ3_player_civ_adjective, player_of(c, u.owner()).addr);
		call_at(c, depth, civ3_text_param_string, {0, adjective, none, none});
		message(globals::str_made_airdrop);
	}
	method_at(c, depth, civ3_unit_move, u.addr, {u32(x), u32(y)});
	u.moves_used() = direct_at<max_move_points>(c, depth, u);
}

// The city or airbase it leaves marked as airlifted from this turn, then
// the move, which spends its moves.
void airlift(rc::Cpu& c, Unit u, int32_t x, int32_t y) {
	constexpr uint32_t depth = 4;
	if (const City city = direct_at<map::city_at>(c, depth, u.x(), u.y())) {
		city.status() |= airlifted;
	} else if (static_cast<uint8_t>(tile_call(c, depth, tile_there(c, depth, u.x(), u.y()), Tile::has_airfield, {0}))) {
		const auto id = static_cast<int16_t>(tile_call(c, depth, tile_there(c, depth, u.x(), u.y()), Tile::get_building));
		if (const uint32_t base = IdList(c, globals::airbase_list).object(id)) Field<uint8_t>(c.mem, base + 0x30) = 1;
	}
	method_at(c, depth, civ3_unit_move, u.addr, {u32(x), u32(y)});
	u.moves_used() = direct_at<max_move_points>(c, depth, u);
}

// The move, a road move's cost, and outside a city or its owner's airbase
// the carrier it lands on (a network game sends it, where it is this
// machine's), as a passenger, or a unit of an army.
void rebase(rc::Cpu& c, Unit u, int32_t x, int32_t y) {
	// At each original's depth, as confirm_war's callers (ai_units.cpp).
	constexpr uint32_t depth = off(0x10, 0xc);
	method_at(c, depth, civ3_unit_move, u.addr, {u32(x), u32(y)});
	u.moves_used() = plus(u.moves_used(), road_rate(c));
	if (direct_at<tile::has_city>(c, depth, tile_there(c, depth, x, y))) return;
	if (static_cast<uint8_t>(tile_call(c, depth, tile_there(c, depth, x, y), Tile::has_airfield, {0})) &&
	    static_cast<int32_t>(tile_call(c, depth, tile_there(c, depth, x, y), Tile::building_owner)) == u.owner())
		return;
	const Unit carrier = direct_at<select_transport>(c, depth, u, x, y, true);
	if (!carrier) return;
	if (multiplayer(c, depth)) {
		if (u.owner() != screen_player(c) && (human(c, u.owner()) || !host(c, depth))) return;
		method_at(c, depth, civ3_mp_send_rebase, globals::mp_object, {u32(u.id()), u32(carrier.id())});
		return;
	}
	u.container() = carrier.id();
	method_at(c, depth, civ3_unit_set_state, u.addr, {u32(loaded)});
	if (type_has(c, depth, carrier.type(), army_ability)) method_at(c, depth, civ3_unit_add_to_army, carrier.addr, {u.addr});
}

// The recon's tiles, neighbor_offset's 0 to 24 around (x, y), seen by the
// owner; its dx is y's argument slot and its dy a local, in both releases.
void air_recon(rc::Cpu& c, Unit u, int32_t x, int32_t y) {
	constexpr uint32_t depth = 0x14;
	const uint32_t dx = c.esp + 8, dy = c.esp - 4;
	u.status() |= recon_out;
	u.recon_x() = x;
	u.recon_y() = y;
	const Map map = the_map(c);
	for (int32_t k = 0; k < recon_tiles; ++k) {
		direct_at<map::neighbor_offset>(c, depth, k, gaddr<int32_t>(dx), gaddr<int32_t>(dy));
		const int32_t nx = wrapped(plus(static_cast<int32_t>(rc::rd32(c.mem, dx)), x), map.width(),
		                           map.wrap_flags() & Map::wraps_x);
		const int32_t ny = wrapped(plus(static_cast<int32_t>(rc::rd32(c.mem, dy)), y), map.height(),
		                           map.wrap_flags() & Map::wraps_y);
		if (on_map(map, nx, ny)) direct_at<players::see_by_air_recon>(c, depth, player_of(c, u.owner()), nx, ny);
	}
	u.moves_used() = direct_at<max_move_points>(c, depth, u);
}

// The recon's tiles unseen by the owner but where another of its units with
// a recon out stands. The frame's locals are at GOG's places (Steam's are
// 4 lower).
void clear_air_recon(rc::Cpu& c, Unit u) {
	constexpr uint32_t depth = 0x20;
	const uint32_t next = c.esp - 0x10, dx = c.esp - 8, dy = dx + 4;
	u.status() &= ~recon_out;
	const Map map = the_map(c);
	const IdList units = the_unit_list(c);
	for (int32_t k = 0; k < recon_tiles; ++k) {
		direct_at<map::neighbor_offset>(c, depth, k, gaddr<int32_t>(dx), gaddr<int32_t>(dy));
		const int32_t nx = direct_at<map::wrap_x>(c, depth, map, plus(u.recon_x(), static_cast<int32_t>(rc::rd32(c.mem, dx))));
		const int32_t ny = direct_at<map::wrap_y>(c, depth, map, plus(u.recon_y(), static_cast<int32_t>(rc::rd32(c.mem, dy))));
		if (!on_map(map, nx, ny)) continue;
		bool other = false;
		if (direct_at<map::in_bounds>(c, depth, map, nx, ny)) {
			const Stack s{c, next};
			for (int32_t id = s.first(tile_there(c, depth, nx, ny), depth); id != -1; id = s.after()) {
				const Unit v = find_unit(units, id);
				if (v && v.owner() == u.owner() && (v.status() & recon_out)) {
					other = true;
					break;
				}
			}
		}
		if (!other) direct_at<players::unsee_by_air_recon>(c, depth, player_of(c, u.owner()), nx, ny);
	}
	u.recon_x() = -1;
	u.recon_y() = -1;
}

// A strike on a city: war on its owner confirmed (and declared on a
// computer's outside a network game), the flight over its tile, the
// animation where the screen shows it, a bombard of its buildings where it
// has any, else of its people, a second one on a draw of 0 in 32, and the
// unit's attack and a road move's cost.
void precision_strike(rc::Cpu& c, Unit u, int32_t x, int32_t y) {
	// At each original's depth, as confirm_war's callers (ai_units.cpp).
	constexpr uint32_t depth = off(0x10, 0xc);
	call_at(c, depth, civ3_get_popup_form);
	const City city = direct_at<map::city_at>(c, depth, x, y);
	if (!city) return;
	const int32_t owner = city.owner();
	if (!multiplayer(c, depth) && !direct_at<confirm_war>(c, depth, u, owner, true)) return;
	if (multiplayer(c, depth) && !human(c, u.owner()))
		direct_at<players::declare_war>(c, depth, player_of(c, u.owner()), int32_t{city.owner()}, 0);
	direct_at<may_declare_war>(c, depth, u, int32_t{city.owner()}, true);
	if (direct_at<try_flying_over_tile>(c, depth, u, x, y)) return;
	if (static_cast<uint8_t>(method_at(c, depth, civ3_main_screen_watches_unit_at, globals::main_screen,
	                                  {u32(x), u32(y), u.addr})))
		method_at(c, depth, civ3_unit_animate_strike, u.addr, {u32(x), u32(y)});
	const auto bombard = [&] {
		const bool buildings = static_cast<uint8_t>(method_at(c, depth, civ3_city_has_improvements, city.addr)) != 0;
		direct_at<fighter::bombard_city>(c, depth, the_fighter(c), u, city, buildings ? 1 : 0, 0);
	};
	bombard();
	if (draw(c, depth, second_strike) == 0) bombard();
	u.status() |= has_attacked;
	u.moves_used() = plus(u.moves_used(), road_rate(c));
}

// The frame: the walk's next slot, 8 below the entry esp (0xc in Steam's),
// and the fill value of the flak's vector 4 below it.
bool try_flying_over_tile(rc::Cpu& c, Unit u, int32_t x, int32_t y) {
	constexpr uint32_t depth = 0x1c;
	const uint32_t next = c.esp - 8, fill = c.esp - 4;
	const IdList units = the_unit_list(c);
	const auto enemy_of = [&](const Unit& v) {
		return static_cast<uint8_t>(method_at(c, depth, civ3_player_is_enemy_unit, player_of(c, v.owner()).addr, {u.addr})) != 0;
	};
	// The RULE's chance of an interception, of a stealth aircraft's apart.
	const auto intercepted = [&] {
		return draw(c, depth, percent) <
		       Field<int32_t>(c.mem, type_or_army_has(c, depth, u, stealth) ? globals::scenario_stealth_intercept_chance
		                                                                  : globals::scenario_air_intercept_chance);
	};
	// Brought down: shown where the screen sees it, told to its owner at the
	// screen, and gone; a network game sends the action instead, where it is
	// this machine's.
	const auto shot_down = [&](uint32_t action, uint32_t key) {
		if (multiplayer(c, depth)) {
			if (sends_for(c, depth, u)) unit_action(c, depth, u, action, x, y);
			return true;
		}
		const bool seen = screen_sees(c, depth, x, y) &&
		                  direct_at<is_visible_to>(c, depth, u, screen_player(c), 1);
		if (seen || shows_all(c, depth)) method_at(c, depth, civ3_unit_animate_interception, u.addr, {u32(x), u32(y)});
		if (u.owner() == screen_player(c))
			method_at(c, depth, civ3_main_screen_map_message, globals::main_screen, {u32(x), u32(y), key, 0});
		if (multiplayer(c, depth))
			method_at(c, depth, civ3_mp_despawn, globals::mp_object, {u32(u.id()), 0, 0, 1, 0, 0});
		else
			method_at(c, depth, civ3_unit_despawn, u.addr, {0, 0, 1, 0, 0, 0, 0});
		return true;
	};

	// The city's SAMs: a chance, a road move's cost, then a draw against the
	// aircraft's defence.
	if (const City city = direct_at<map::city_at>(c, depth, x, y);
	    city && static_cast<uint8_t>(method_at(c, depth, civ3_player_is_enemy_unit,
	                                           player_of(c, int32_t{city.owner()}).addr, {u.addr}))) {
		const auto sam = static_cast<int32_t>(method_at(c, depth, civ3_city_air_defence, city.addr));
		if (sam > 0 && intercepted()) {
			u.moves_used() = plus(u.moves_used(), road_rate(c));
			const int32_t roll = draw(c, depth, u32(plus(direct_at<defence_strength>(c, depth, u), sam)));
			if (roll < direct_at<defence_strength>(c, depth, u)) return true;
			return shot_down(action_sam, globals::str_air_sam_intercepted);
		}
	}

	// The flak of the four enemy units on the tile with the best air
	// defence, in a vector of the game's: each an aircraft's draw against
	// its experience and defence.
	const uint32_t flak = globals::flak_units;
	rc::wr32(c.mem, fill, 0);
	method_at(c, depth, civ3_int_vector_resize, flak, {flak_units, fill});
	const auto slot = [&](uint32_t i) {
		if (!rc::rd32(c.mem, flak + 4) || (rc::rd32(c.mem, flak + 8) - rc::rd32(c.mem, flak + 4)) / 4 <= i)
			method_at(c, depth, civ3_vector_out_of_range, flak);
		return rc::rd32(c.mem, flak + 4) + 4 * i;
	};
	for (uint32_t i = 0; i < flak_units; ++i) {
		if (method_at(c, depth, civ3_int_vector_size, flak) <= i) method_at(c, depth, civ3_vector_out_of_range, flak);
		rc::wr32(c.mem, rc::rd32(c.mem, flak + 4) + 4 * i, 0);
	}
	if (direct_at<map::in_bounds>(c, depth, the_map(c), x, y)) {
		const Stack s{c, next};
		for (int32_t id = s.first(tile_there(c, depth, x, y), depth); id != -1; id = s.after()) {
			const Unit v = find_unit(units, id);
			if (!v || !enemy_of(v) || type_of(c, v.type()).air_defence() <= 0) continue;
			const auto at = [&](uint32_t i) { return method_at(c, depth, civ3_int_vector_at, flak, {i}); };
			uint32_t i = 0;
			while (i < flak_units && rc::rd32(c.mem, at(i))) ++i;
			if (i == flak_units) {
				for (i = 0; i < flak_units; ++i) {
					const Unit held{c.mem, rc::rd32(c.mem, at(i))};
					if (type_of(c, held.type()).air_defence() < type_of(c, v.type()).air_defence()) break;
				}
				if (i == flak_units) continue;
			}
			rc::wr32(c.mem, at(i), v.addr);
		}
	}
	for (uint32_t i = 0; i < flak_units; ++i) {
		const Unit gun{c.mem, rc::rd32(c.mem, slot(i))};
		if (!gun) continue;
		const int32_t experience = plus(u.experience(), 1);
		const int32_t odds = times(times(direct_at<defence_strength>(c, depth, u), experience), 5);
		if (draw(c, depth, u32(plus(type_of(c, gun.type()).air_defence(), odds))) >= odds)
			return shot_down(action_flak, globals::str_air_flak_intercepted);
	}

	// The interceptors: an enemy aircraft on air superiority with moves left
	// within half its range (at least 1, none for no range) of (x, y), on a
	// chance; it spends its moves and fights the aircraft.
	for (int32_t i = 0; i <= units.last(); ++i) {
		const Unit v{c.mem, units.object(i)};
		if (!v || !enemy_of(v)) continue;
		const UnitType vt = type_of(c, v.type());
		if (vt.unit_class() != air || v.state() != air_superiority || !moves_left(c, depth, v)) continue;
		const int32_t range = type_of(c, v.type()).operational_range();
		const int32_t reach = range ? (range / 2 > 1 ? range / 2 : 1) : 0;
		if (!static_cast<uint8_t>(method_at(c, depth, civ3_path_finder_in_range, globals::path_finder,
		                                    {u32(v.x()), u32(v.y()), u32(x), u32(y), u32(reach)})))
			continue;
		if (!intercepted()) continue;
		u.moves_used() = plus(u.moves_used(), road_rate(c));
		v.moves_used() = direct_at<max_move_points>(c, depth, v);
		method_at(c, depth, civ3_unit_set_state, v.addr, {0});
		if (multiplayer(c, depth)) {
			if (sends_for(c, depth, u))
				method_at(c, depth, civ3_mp_send_interception, globals::mp_object,
				          {u32(v.id()), u32(u.id()), u32(x), u32(y)});
			return true;
		}
		method_at(c, depth, civ3_fighter_air_combat, globals::fighter, {v.addr, u.addr, u32(x), u32(y)});
		return true;
	}
	return false;
}

} // namespace civ3::units

CIV3_ADAPTER(unit_load, civ3::units::load);
CIV3_ADAPTER(unit_disembark, civ3::units::disembark);
CIV3_ADAPTER(unit_disembark_passengers, civ3::units::disembark_passengers);
CIV3_ADAPTER(unit_airdrop, civ3::units::airdrop);
CIV3_ADAPTER(unit_airdrop_passengers, civ3::units::airdrop_passengers);
CIV3_ADAPTER(unit_land_airdrop, civ3::units::land_airdrop);
CIV3_ADAPTER(unit_airlift, civ3::units::airlift);
CIV3_ADAPTER(unit_rebase, civ3::units::rebase);
CIV3_ADAPTER(unit_air_recon, civ3::units::air_recon);
CIV3_ADAPTER(unit_clear_air_recon, civ3::units::clear_air_recon);
CIV3_ADAPTER(unit_precision_strike, civ3::units::precision_strike);
CIV3_ADAPTER(unit_try_flying_over_tile, civ3::units::try_flying_over_tile);
