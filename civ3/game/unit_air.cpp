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
#include "civ3/game/int_vector.h"
#include "civ3/engine/native/snippets.h"
#include "civ3/guest/bytes.h"
#include "civ3/guest/frame.h"
#include "civ3/engine/files.h"
#include "civ3/game/scenario.h"
#include "civ3/net/multiplayer.h"
#include "civ3/game/clamp.h"
#include "civ3/game/native/int_vector.h"
#include "civ3/game/path_finder.h"
#include "civ3/ui/animator.h"
#include "civ3/ui/main_screen.h"
#include "civ3/source_literals.h"
#include "civ3/guest/override.h"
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
#include "civ3/ui/popup.h"

namespace {
namespace source_literals {

CIV3_STRING(str_airdrop_failed, "AIRDROPFAILED");
CIV3_STRING(str_disembark, "DISEMBARK");
CIV3_STRING(str_made_airdrop, "MADEAIRDROP");

} // namespace source_literals
} // namespace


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
// The labels' numbers: hit points up to 9999.
constexpr int32_t most_hp = 9999;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t plus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) + u32(b)); }
int32_t minus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) - u32(b)); }
int32_t times(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) * u32(b)); }
uint32_t bit(int32_t id) { return 1u << (u32(id) & 31); }

Player player_of(const Cpu& c, int32_t p) { return civ3::player(c, u32(p)); }
int32_t screen_player(const Cpu& c) { return civ3::the_main_screen(c).screen_player(); }
int32_t screen_id(const Cpu& c) { return civ3::player(c, screen_player(c)).id(); }
bool multiplayer(Cpu& c, uint32_t depth) { return static_cast<uint8_t>(civ3::direct_at<civ3::net::is_multiplayer>(c,
	depth)) != 0; }
bool host(Cpu& c, uint32_t depth) {
	return static_cast<uint8_t>(civ3::direct_at<civ3::net::is_multiplayer_host>(c, depth)) != 0;
}
bool human(const Cpu& c, int32_t player) {
	return (civ3::the_game(c).human_players() & bit(civ3::player(c, player).id())) != 0;
}
UnitType type_of(const Cpu& c, int32_t t) { return civ3::the_scenario(c).unit_types()[u32(t)]; }
int32_t road_rate(const Cpu& c) { return civ3::the_scenario(c).rules().road_movement_rate(); }

int32_t tile_index(const Map& map, int32_t x, int32_t y) {
	return static_cast<int32_t>((u32(map.width() >> 1) * u32(y) + ((u32(x) & 0xFFFF) >> 1)) & 0xFFFF);
}
Tile tile_there(Cpu& c, uint32_t depth, int32_t x, int32_t y) {
	const Map map = civ3::the_map(c);
	return civ3::direct_at<civ3::map::tile>(c, depth, map, tile_index(map, x, y));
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
bool inlined_moves_left(Cpu& c, uint32_t depth, const Unit& u) {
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
	civ3::direct_at<civ3::net::send_unit_action>(c, depth, civ3::the_mp_object(c), u.id(), 0, none, 0, kind, x, y, 0,
	                                             none);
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
	uint32_t end = civ3::temp_str(c).addr;
	while (civ3::deref(c, civ3::gaddr<uint8_t>(end)).get()) ++end;
	uint8_t b;
	do {
		b = civ3::deref(c, civ3::gaddr<uint8_t>(s++)).get();
		civ3::deref(c, civ3::gaddr<uint8_t>(end++)) = b;
	} while (b);
}

} // namespace

namespace civ3::units {

void load(rc::Cpu& c, Unit u, Unit transport) {
	constexpr uint32_t depth = 8;
	u.container() = transport.id();
	civ3::direct_at<civ3::units::set_state>(c, depth, u, loaded);
	if (type_has(c, depth, transport.type(), UnitType::army)) civ3::direct_at<civ3::units::load_into_army>(c, depth,
		transport, u);
}

// The checks of the destination are can_disembark_anything's, but the
// terrain's, the moves' and the attack's as calls.
void disembark(rc::Cpu& c, Unit u, int32_t x, int32_t y) {
	constexpr uint32_t depth = 0xc;
	const auto moves_on = [&] {
		if (!direct_at<map::in_bounds>(c, depth, the_map(c), x, y)) return true;
		if (u.x() == x && u.y() == y) return true;
		const uint32_t terrain = tile_there(c, depth, x, y).terrain_type_at(c, depth);
		if (civ3::direct_at<civ3::units::terrain_impassable>(c, depth, u,
			static_cast<int32_t>(terrain))) return false;
		if (civ3::direct_at<civ3::units::moves_left>(c, depth, u) <= 0) return false;
		const int32_t holder = direct_at<map::holder_at>(c, depth, x, y, -1, true);
		if (holder == -1 || holder == u.owner()) return true;
		return static_cast<uint8_t>(civ3::direct_at<civ3::units::can_attack_ashore>(c, depth, u,
			false)) != 0;
	};
	if (moves_on()) {
		const Map map = the_map(c);
		if (on_map(map, x, y) && !(u.x() == x && u.y() == y)) {
			const uint32_t direction = static_cast<uint32_t>(civ3::direct_at<civ3::map::neighbor_index>(c, depth,
				civ3::the_map(c), u.x(), u.y(), x, y, 9));
			u.step_at(c, depth, static_cast<int32_t>(direction), false);
		} else {
			u.container() = -1;
			civ3::direct_at<civ3::units::set_state>(c, depth, u, 0);
			u.set_target_at(c, depth, u.x(), u.y());
		}
	}
	if (minus(direct_at<max_hit_points>(c, depth, u), u.damage()) > 0) u.animation().queued_kind() = 1;
}

// The frame: the walk's next slot at 0xac below the entry esp, the labels'
// numbers at 0xa0 and 0x50 below it.
int32_t disembark_passengers(rc::Cpu& c, Unit t, int32_t x, int32_t y) {
	constexpr uint32_t depth = 0xbc;
	const civ3::Local<int32_t> next = civ3::Frame(c).local<int32_t>(0xac);
	const civ3::Array<civ3::Field<int32_t>, 20> hp = civ3::Frame(c).local<int32_t[20]>(0xa0);
	const civ3::Array<civ3::Field<int32_t>, 20> max_hp = civ3::Frame(c).local<int32_t[20]>(0x50);
	const uint32_t form = civ3::direct_at<civ3::ui::get_popup_form>(c, depth).addr;
	const IdList units = the_unit_list(c);
	const auto all = [&] {
		bool stop = false;
		while (direct_at<can_disembark_anything>(c, depth, t, x, y)) {
			if (stop) return;
			if (!direct_at<map::in_bounds>(c, depth, the_map(c), t.x(), t.y())) continue;
			const Stack s{c, next.ptr()};
			for (int32_t id = s.first(direct_at<map::tile_at>(c, depth, t.x(), t.y()), depth); id != -1; id = s.after()) {
				const Unit v = find_unit(units, id);
				if (!v || v.container() != t.id()) continue;
				if (multiplayer(c, depth) &&
				    static_cast<uint8_t>(direct_at<net::unit_busy>(c, depth, the_mp_object(c), v.id())))
					stop = true;
				else
					civ3::direct_at<civ3::units::disembark>(c, depth, v, x, y);
				if (multiplayer(c, depth)) direct_at<net::send_unit_moved>(c, depth, the_mp_object(c), v, 0);
			}
		}
	};
	if (t.owner() != screen_player(c) || multiplayer(c, depth)) {
		all();
		return 0;
	}

	// The screen player chooses: none, all, or one by its label.
	civ3::direct_at<civ3::ui::popup_form_set_text>(c, depth, civ3::Popup(c, form), civ3::script_path(c).addr,
		::source_literals::str_disembark.ptr().addr, static_cast<int32_t>(none), 0, 0, 0);
	bool found = false;
	for (int32_t id = civ3::direct_at<civ3::map::first_unit_at>(c, depth, t.x(), t.y(), next.addr);
	     id != -1;) {
		const Unit v = find_unit(units, id);
		if (v && v.container() == t.id()) [&] {
			if (direct_at<map::in_bounds>(c, depth, the_map(c), x, y) &&
			    !static_cast<uint8_t>(civ3::direct_at<civ3::units::is_at>(c, depth, v, x, y))) {
				const uint32_t terrain = direct_at<map::tile_at>(c, depth, x, y).terrain_type_at(c, depth);
				if (civ3::direct_at<civ3::units::terrain_impassable>(c, depth,
					v, static_cast<int32_t>(terrain))) return;
				if (civ3::direct_at<civ3::units::moves_left>(c, depth, v) <= 0) return;
				const int32_t holder = direct_at<map::holder_at>(c, depth, x, y, -1, true);
				if (holder != -1 && holder != v.owner() &&
				    !static_cast<uint8_t>(civ3::direct_at<civ3::units::can_attack_ashore>(c, depth,
						v, false)))
					return;
			}
			found = true;
			civ3::temp_str(c).bytes()[0] = 0;
			// A fighting unit's experience and, outside an army, its hit
			// points: "Veteran (3/4) ".
			if (direct_at<attack_strength>(c, depth, v) > 0 || direct_at<defence_strength>(c, depth, v) > 0) [&] {
				append(c, civ3::the_scenario(c).experience()[u32(v.experience())].name().addr);
				append(c, ::civ3::source_literals::str_space.ptr().addr);
				const Unit army{c, direct_at<id_list::object>(c, depth, units, v.container())};
				if (army && direct_at<has_ability>(c, depth, army, UnitType::army)) return;
				append(c, ::civ3::source_literals::str_open_paren.ptr().addr);
				const int32_t left = minus(direct_at<max_hit_points>(c, depth, v), v.damage());
				const uint32_t clamped = static_cast<uint32_t>(civ3::direct_at<civ3::clamp_int>(c, depth, left, 0, most_hp));
				civ3::crt::write_decimal(c, hp.addr, static_cast<int32_t>(clamped));
				append(c, hp.addr);
				append(c, ::civ3::source_literals::str_slash.ptr().addr);
				civ3::crt::write_decimal(c, max_hp.addr, direct_at<max_hit_points>(c, depth, v));
				append(c, max_hp.addr);
				append(c, ::civ3::source_literals::str_close_paren.ptr().addr);
				append(c, ::civ3::source_literals::str_space.ptr().addr);
			}();
			append(c, v.name().bytes()[0] ? v.name().addr : type_of(c, v.type()).name().addr);
			append(c, ::civ3::source_literals::str_dot.ptr().addr);
			civ3::direct_at<civ3::ui::popup_add_choice>(c, depth, civ3::Popup(c, form).choices().addr,
				civ3::temp_str(c).addr, plus(v.id(), choice_ids));
		}();
		id = Stack{c, next.addr}.after();
	}
	if (!found) return 0;
	const auto choice = civ3::direct_at<civ3::ui::popup_show>(c, depth, civ3::Popup(c, form),
		0, 0);
	if (choice == choose_none) return 0;
	if (choice <= choose_all) {
		all();
		return 0;
	}
	if (const Unit v = find_unit(units, minus(choice, choice_ids)))
		civ3::direct_at<civ3::units::disembark>(c, depth, v, x, y);
	return 0;
}

// The units it carries dropped at (x, y), each by its own airdrop, then
// the aircraft's pause where the screen shows it, and its moves.
void airdrop_passengers(rc::Cpu& c, Unit u, int32_t x, int32_t y) {
	constexpr uint32_t depth = 0x10;
	const IdList units = the_unit_list(c);
	for (int32_t i = 0; i <= units.last(); ++i) {
		const Unit v{c, units.object(i)};
		if (v && v.container() == u.id()) direct_at<airdrop>(c, depth, v, x, y);
	}
	if (civ3::direct_at<civ3::ui::main_screen_watches_unit_at>(c, depth,
		civ3::the_main_screen(c), x, y, u) &&
	    !multiplayer(c, depth))
		civ3::direct_at<civ3::ui::animator_wait>(c, depth, civ3::the_animator(c),
			static_cast<int32_t>(drop_pause), 0);
	u.moves_used() = plus(u.moves_used(), road_rate(c));
}

// An aircraft drops its passengers after its flight over the tile; a unit
// that shows its drop lands with its animation; a network game sends the
// drop instead, where it is this machine's.
void airdrop(rc::Cpu& c, Unit u, int32_t x, int32_t y) {
	constexpr uint32_t depth = 0xc;
	const auto watched = [&] {
		return civ3::direct_at<civ3::ui::main_screen_watches_unit_at>(c, depth,
			civ3::the_main_screen(c), x, y, u) ||
		       multiplayer(c, depth);
	};
	if (type_of(c, u.type()).unit_class() == air) {
		if (direct_at<try_flying_over_tile>(c, depth, u, x, y)) return;
		if (watched()) {
			if (multiplayer(c, depth)) {
				if (sends_for(c, depth, u)) unit_action(c, depth, u, action_air_drop, x, y);
				return;
			}
			civ3::direct_at<civ3::units::animate_air_drop>(c, depth, u, x, y);
		}
		direct_at<airdrop_passengers>(c, depth, u, x, y);
		return;
	}
	if (watched() && (type_of(c, u.type()).actions()[1] & airdrop_action) && u.container() == -1) {
		if (multiplayer(c, depth)) {
			if (sends_for(c, depth, u)) unit_action(c, depth, u, action_paradrop, x, y);
			return;
		}
		civ3::direct_at<civ3::units::animate_paradrop>(c, depth, u, x, y);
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
		civ3::direct_at<civ3::ui::main_screen_map_message>(c, depth, civ3::the_main_screen(c), x,
			y, key, 1);
	};
	const auto fail = [&] {
		if (u.owner() == screen_player(c)) message(::source_literals::str_airdrop_failed.ptr().addr);
		if (multiplayer(c, depth))
			direct_at<net::despawn>(c, depth, the_mp_object(c), u.id(), 0, 1, 0, 0, 0);
		else
			civ3::direct_at<civ3::units::despawn>(c, depth, u, 0, true, false, false, false,
				false, false);
	};
	if (static_cast<uint8_t>(tile_there(c, depth, x, y).is_water_at(c, depth))) {
		fail();
		return;
	}
	const int32_t holder = direct_at<map::holder_at>(c, depth, x, y, -1, true);
	if (holder != -1 && holder != u.owner()) {
		fail();
		return;
	}
	if (u.owner() != screen_player(c) && (screen_sees(c, depth, x, y) || shows_all(c, depth))) {
		const uint32_t adjective = civ3::direct_at<civ3::players::civ_adjective>(c, depth,
			player_of(c, u.owner())).addr;
		civ3::direct_at<civ3::engine::text_param_string>(c, depth, 0, adjective, static_cast<int32_t>(none),
			static_cast<int32_t>(none));
		message(::source_literals::str_made_airdrop.ptr().addr);
	}
	civ3::direct_at<civ3::units::move>(c, depth, u, x, y);
	u.moves_used() = direct_at<max_move_points>(c, depth, u);
}

// The city or airbase it leaves marked as airlifted from this turn, then
// the move, which spends its moves.
void airlift(rc::Cpu& c, Unit u, int32_t x, int32_t y) {
	constexpr uint32_t depth = 4;
	if (const City city = direct_at<map::city_at>(c, depth, u.x(), u.y())) {
		city.status() |= airlifted;
	} else if (static_cast<uint8_t>(tile_there(c, depth, u.x(), u.y()).has_airfield_at(c, depth, 0))) {
		const auto id = static_cast<int16_t>(tile_there(c, depth, u.x(), u.y()).get_building_at(c, depth));
		if (const uint32_t base = civ3::airbases(c).object(id)) civ3::MapBuilding(c, base).airlifted() = 1;
	}
	civ3::direct_at<civ3::units::move>(c, depth, u, x, y);
	u.moves_used() = direct_at<max_move_points>(c, depth, u);
}

// The move, a road move's cost, and outside a city or its owner's airbase
// the carrier it lands on (a network game sends it, where it is this
// machine's), as a passenger, or a unit of an army.
void rebase(rc::Cpu& c, Unit u, int32_t x, int32_t y) {
	// At each original's depth, as confirm_war's callers (ai_units.cpp).
	constexpr uint32_t depth = 0xc;
	civ3::direct_at<civ3::units::move>(c, depth, u, x, y);
	u.moves_used() = plus(u.moves_used(), road_rate(c));
	if (direct_at<tile::has_city>(c, depth, tile_there(c, depth, x, y))) return;
	if (static_cast<uint8_t>(tile_there(c, depth, x, y).has_airfield_at(c, depth, 0)) &&
	    static_cast<int32_t>(tile_there(c, depth, x, y).building_owner_at(c, depth)) == u.owner())
		return;
	const Unit carrier = direct_at<select_transport>(c, depth, u, x, y, true);
	if (!carrier) return;
	if (multiplayer(c, depth)) {
		if (u.owner() != screen_player(c) && (human(c, u.owner()) || !host(c, depth))) return;
		direct_at<net::send_rebase>(c, depth, the_mp_object(c), u.id(), carrier.id());
		return;
	}
	u.container() = carrier.id();
	civ3::direct_at<civ3::units::set_state>(c, depth, u, loaded);
	if (type_has(c, depth, carrier.type(), UnitType::army)) civ3::direct_at<civ3::units::load_into_army>(c, depth,
		carrier, u);
}

// The recon's tiles, neighbor_offset's 0 to 24 around (x, y), seen by the
// owner; its dx is y's argument slot and its dy a local.
void air_recon(rc::Cpu& c, Unit u, int32_t x, int32_t y) {
	constexpr uint32_t depth = 0x14;
	const civ3::Local<int32_t> dx = civ3::Frame(c).arg<int32_t>(1);
	const civ3::Local<int32_t> dy = civ3::Frame(c).local<int32_t>(4);
	u.status() |= recon_out;
	u.recon_x() = x;
	u.recon_y() = y;
	const Map map = the_map(c);
	for (int32_t k = 0; k < recon_tiles; ++k) {
		direct_at<map::neighbor_offset>(c, depth, k, dx.ptr(), dy.ptr());
		const int32_t nx = wrapped(plus(dx.get(), x), map.width(),
		                           map.wrap_flags() & Map::wraps_x);
		const int32_t ny = wrapped(plus(dy.get(), y), map.height(),
		                           map.wrap_flags() & Map::wraps_y);
		if (on_map(map, nx, ny)) direct_at<players::see_by_air_recon>(c, depth, player_of(c, u.owner()), nx, ny);
	}
	u.moves_used() = direct_at<max_move_points>(c, depth, u);
}

// The recon's tiles unseen by the owner but where another of its units with
// a recon out stands. The frame's locals are at the original's places.
void clear_air_recon(rc::Cpu& c, Unit u) {
	constexpr uint32_t depth = 0x20;
	const civ3::Local<int32_t> next = civ3::Frame(c).local<int32_t>(0x10);
	const civ3::Local<int32_t> dx = civ3::Frame(c).local<int32_t>(8);
	const civ3::Local<int32_t> dy = civ3::Frame(c).local<int32_t>(0x4);
	u.status() &= ~recon_out;
	const Map map = the_map(c);
	const IdList units = the_unit_list(c);
	for (int32_t k = 0; k < recon_tiles; ++k) {
		direct_at<map::neighbor_offset>(c, depth, k, dx.ptr(), dy.ptr());
		const int32_t nx = direct_at<map::wrap_x>(c, depth, map, plus(u.recon_x(), dx.get()));
		const int32_t ny = direct_at<map::wrap_y>(c, depth, map, plus(u.recon_y(), dy.get()));
		if (!on_map(map, nx, ny)) continue;
		bool other = false;
		if (direct_at<map::in_bounds>(c, depth, map, nx, ny)) {
			const Stack s{c, next.ptr()};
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
	constexpr uint32_t depth = 0xc;
	civ3::direct_at<civ3::ui::get_popup_form>(c, depth);
	const City city = direct_at<map::city_at>(c, depth, x, y);
	if (!city) return;
	const int32_t owner = city.owner();
	if (!multiplayer(c, depth) && !direct_at<confirm_war>(c, depth, u, owner, true)) return;
	if (multiplayer(c, depth) && !human(c, u.owner()))
		direct_at<players::declare_war>(c, depth, player_of(c, u.owner()), int32_t{city.owner()}, 0);
	direct_at<may_declare_war>(c, depth, u, int32_t{city.owner()}, true);
	if (direct_at<try_flying_over_tile>(c, depth, u, x, y)) return;
	if (civ3::direct_at<civ3::ui::main_screen_watches_unit_at>(c, depth,
		civ3::the_main_screen(c), x, y, u))
		direct_at<animate_strike>(c, depth, u, x, y);
	const auto bombard = [&] {
		const bool buildings = static_cast<uint8_t>(civ3::direct_at<civ3::cities::has_improvements>(c, depth,
			civ3::City(c, city.addr))) != 0;
		direct_at<fighter::bombard_city>(c, depth, the_fighter(c), u, city, buildings ? 1 : 0, 0);
	};
	bombard();
	if (draw(c, depth, second_strike) == 0) bombard();
	u.status() |= has_attacked;
	u.moves_used() = plus(u.moves_used(), road_rate(c));
}

// The frame: the walk's next slot, 8 below the entry esp,
// and the fill value of the flak's vector 4 below it.
bool try_flying_over_tile(rc::Cpu& c, Unit u, int32_t x, int32_t y) {
	constexpr uint32_t depth = 0x1c;
	const civ3::Local<int32_t> next = civ3::Frame(c).local<int32_t>(8);
	civ3::Local<int32_t> fill = civ3::Frame(c).local<int32_t>(4);
	const IdList units = the_unit_list(c);
	const auto enemy_of = [&](const Unit& v) {
		return civ3::direct_at<civ3::players::is_enemy_unit>(c, depth,
			civ3::Player(c, player_of(c, v.owner()).addr), u) != 0;
	};
	// The RULE's chance of an interception, of a stealth aircraft's apart.
	const auto intercepted = [&] {
		return draw(c, depth, percent) <
		       (type_or_army_has(c, depth, u, UnitType::stealth) ? civ3::the_scenario(c).rules().stealth_intercept_chance().get()
		                                                   : civ3::the_scenario(c).rules().air_intercept_chance().get());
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
		if (seen || shows_all(c, depth)) direct_at<animate_interception>(c, depth, u, x, y);
		if (u.owner() == screen_player(c))
			civ3::direct_at<civ3::ui::main_screen_map_message>(c, depth, civ3::the_main_screen(c),
				x, y, key, 0);
		if (multiplayer(c, depth))
			direct_at<net::despawn>(c, depth, the_mp_object(c), u.id(), 0, 0, 1, 0, 0);
		else
			civ3::direct_at<civ3::units::despawn>(c, depth, u, 0, false, true, false, false,
				false, false);
		return true;
	};

	// The city's SAMs: a chance, a road move's cost, then a draw against the
	// aircraft's defence.
	if (const City city = direct_at<map::city_at>(c, depth, x, y);
	    city && civ3::direct_at<civ3::players::is_enemy_unit>(c, depth,
			civ3::Player(c, player_of(c, int32_t{city.owner()}).addr), u)) {
		const auto sam = civ3::direct_at<civ3::cities::air_defence>(c, depth,
			civ3::City(c, city.addr));
		if (sam > 0 && intercepted()) {
			u.moves_used() = plus(u.moves_used(), road_rate(c));
			const int32_t roll = draw(c, depth, u32(plus(direct_at<defence_strength>(c, depth, u), sam)));
			if (roll < direct_at<defence_strength>(c, depth, u)) return true;
			return shot_down(action_sam, ::civ3::source_literals::str_air_sam_intercepted.ptr().addr);
		}
	}

	// The flak of the four enemy units on the tile with the best air
	// defence, in a vector of the game's: each an aircraft's draw against
	// its experience and defence.
	const biq::IntVector flak = civ3::flak_candidates(c);
	fill = 0;
	civ3::direct_at<civ3::int_vector::resize_entry>(c, depth, civ3::biq::IntVector(c, flak.addr), flak_units,
		fill.addr);
	const auto slot = [&](uint32_t i) {
		if (!flak.first().get() || (flak.last().get() - flak.first().get()) / 4 <= i)
			civ3::direct_at<civ3::game::vector_out_of_range>(c, depth, flak.addr);
		return flak.first()[i];
	};
	for (uint32_t i = 0; i < flak_units; ++i) {
		if (civ3::direct_at<civ3::int_vector::size>(c, depth, civ3::biq::IntVector(c, flak.addr)) <= i) civ3::direct_at<civ3::game::vector_out_of_range>(c,
			depth, flak.addr);
		flak.first()[i] = 0;
	}
	if (direct_at<map::in_bounds>(c, depth, the_map(c), x, y)) {
		const Stack s{c, next.ptr()};
		for (int32_t id = s.first(tile_there(c, depth, x, y), depth); id != -1; id = s.after()) {
			const Unit v = find_unit(units, id);
			if (!v || !enemy_of(v) || type_of(c, v.type()).air_defence() <= 0) continue;
			const auto at = [&](uint32_t i) { return civ3::direct_at<civ3::game::int_vector_at>(c, depth,
				flak, i); };
			uint32_t i = 0;
			while (i < flak_units && civ3::deref(c, civ3::gaddr<int32_t>(at(i))).get()) ++i;
			if (i == flak_units) {
				for (i = 0; i < flak_units; ++i) {
					const Unit held{c, static_cast<uint32_t>( civ3::deref(c, civ3::gaddr<int32_t>(at(i))).get())};
					if (type_of(c, held.type()).air_defence() < type_of(c, v.type()).air_defence()) break;
				}
				if (i == flak_units) continue;
			}
			civ3::deref(c, civ3::gaddr<int32_t>(at(i))) = static_cast<int32_t>(v.addr);
		}
	}
	for (uint32_t i = 0; i < flak_units; ++i) {
		const Unit gun{c, static_cast<uint32_t>(slot(i).get())};
		if (!gun) continue;
		const int32_t experience = plus(u.experience(), 1);
		const int32_t odds = times(times(direct_at<defence_strength>(c, depth, u), experience), 5);
		if (draw(c, depth, u32(plus(type_of(c, gun.type()).air_defence(), odds))) >= odds)
			return shot_down(action_flak, ::civ3::source_literals::str_air_flak_intercepted.ptr().addr);
	}

	// The interceptors: an enemy aircraft on air superiority with moves left
	// within half its range (at least 1, none for no range) of (x, y), on a
	// chance; it spends its moves and fights the aircraft.
	for (int32_t i = 0; i <= units.last(); ++i) {
		const Unit v{c, units.object(i)};
		if (!v || !enemy_of(v)) continue;
		const UnitType vt = type_of(c, v.type());
		if (vt.unit_class() != air || v.state() != air_superiority || !inlined_moves_left(c, depth, v)) continue;
		const int32_t range = type_of(c, v.type()).operational_range();
		const int32_t reach = range ? (range / 2 > 1 ? range / 2 : 1) : 0;
		if (!civ3::direct_at<civ3::path_finder::in_range>(c, depth,
			civ3::the_path_finder(c), v.x(), v.y(), x, y, reach))
			continue;
		if (!intercepted()) continue;
		u.moves_used() = plus(u.moves_used(), road_rate(c));
		v.moves_used() = direct_at<max_move_points>(c, depth, v);
		civ3::direct_at<civ3::units::set_state>(c, depth, v, 0);
		if (multiplayer(c, depth)) {
			if (sends_for(c, depth, u))
				direct_at<net::send_interception>(c, depth, the_mp_object(c), v.id(), u.id(), x, y);
			return true;
		}
		direct_at<fighter::air_combat>(c, depth, the_fighter(c), v, u, x, y);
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
