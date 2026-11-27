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

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t plus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) + u32(b)); }
int32_t minus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) - u32(b)); }
int32_t times(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) * u32(b)); }
uint32_t bit(int32_t id) { return 1u << (u32(id) & 31); }

Player player_of(int32_t p) { return civ3::player(u32(p)); }
int32_t screen_player() { return civ3::the_main_screen().screen_player(); }
int32_t screen_id() { return civ3::player(screen_player()).id(); }
bool multiplayer() { return static_cast<uint8_t>(civ3::net::is_multiplayer()) != 0; }
bool host() {
	return static_cast<uint8_t>(civ3::net::is_multiplayer_host()) != 0;
}
bool human(int32_t player) {
	return (civ3::the_game().human_players() & bit(civ3::player(player).id())) != 0;
}
UnitType type_of(int32_t t) { return civ3::the_scenario().unit_types()[u32(t)]; }
int32_t road_rate() { return civ3::the_scenario().rules().road_movement_rate(); }

int32_t tile_index(const Map& map, int32_t x, int32_t y) {
	return static_cast<int32_t>((u32(map.width() >> 1) * u32(y) + ((u32(x) & 0xFFFF) >> 1)) & 0xFFFF);
}
Tile tile_there(int32_t x, int32_t y) {
	const Map map = civ3::the_map();
	return civ3::map::tile(map, tile_index(map, x, y));
}
bool on_map(const Map& m, int32_t x, int32_t y) { return x >= 0 && x < m.width() && y >= 0 && y < m.height(); }
int32_t wrapped(int32_t v, int32_t size, bool wraps) {
	if (!wraps) return v;
	if (v < 0) return plus(v, size);
	return v >= size ? minus(v, size) : v;
}
bool type_has(int32_t type, int32_t ability) {
	return civ3::biq::unit_type::has_ability(type_of(type), ability);
}
// What the original inlines of has_ability: the unit's army's type's
// ability looked up first, then its own type's, then the army's.
bool type_or_army_has(const Unit& u, int32_t ability) {
	const int32_t of_army = civ3::units::army_type(u);
	if (type_has(u.type(), ability)) return true;
	return of_army != -1 && type_has(of_army, ability);
}
int32_t draw(uint32_t limit) {
	return civ3::random::draw(civ3::the_game().random(), limit) & 0xffff;
}
// Whether it has moves left: its moves less those used, above 0.
bool inlined_moves_left(const Unit& u) {
	const int32_t used = u.moves_used();
	return minus(civ3::units::max_move_points(u), used) > 0;
}
// Whether the screen player sees (x, y) now: the first of the tile's bits by
// its index, the others by tile_at.
bool screen_sees(int32_t x, int32_t y) {
	const uint32_t first = tile_there(x, y).visible()[0];
	const Tile t1 = civ3::map::tile_at(x, y);
	const uint32_t second = t1.visible()[1];
	const Tile t2 = civ3::map::tile_at(x, y);
	const uint32_t third = t2.visible()[2];
	const Tile t3 = civ3::map::tile_at(x, y);
	return ((first | t3.visible_by_recon() | third | second) & bit(screen_id())) != 0;
}
// Whether a network game's message of another player's unit is this
// machine's to send: the host's, of a computer's unit.
bool sends_for(const Unit& u) {
	if (u.owner() == screen_player()) return true;
	return host() && !human(u.owner());
}
void unit_action(const Unit& u, uint32_t kind, int32_t x, int32_t y) {
	civ3::net::send_unit_action(civ3::the_mp_object(), u.id(), 0, none, 0, kind, x, y, 0, none);
}
// The game's debug bit of showing others' fights, which a network game
// clears first.
bool shows_all() {
	const Game game = civ3::the_game();
	if (multiplayer()) game.debug_bits() &= ~debug_network;
	return (game.debug_bits() & debug_show) != 0;
}

// The game's temporary string, appended to as the original inlines strcat.
void append(gaddr<const char> s) {
	gaddr<char> end = civ3::temp_str().ptr();
	while (civ3::deref(end.as<uint8_t>()).get()) end += 1;
	uint8_t b;
	do {
		b = civ3::deref(s.as<const uint8_t>()).get();
		s += 1;
		civ3::deref(end.as<uint8_t>()) = b;
		end += 1;
	} while (b);
}

} // namespace

namespace civ3::units {

void load(Unit u, Unit transport) {
	u.container() = transport.id();
	civ3::units::set_state(u, loaded);
	if (type_has(transport.type(), UnitType::army)) civ3::units::load_into_army(transport, u);
}

// The checks of the destination are can_disembark_anything's, but the
// terrain's, the moves' and the attack's as calls.
void disembark(Unit u, int32_t x, int32_t y) {
	const auto moves_on = [&] {
		if (!map::in_bounds(the_map(), x, y)) return true;
		if (u.x() == x && u.y() == y) return true;
		const uint32_t terrain = tile_there(x, y).terrain_type();
		if (civ3::units::terrain_impassable(u, static_cast<int32_t>(terrain))) return false;
		if (civ3::units::moves_left(u) <= 0) return false;
		const int32_t holder = map::holder_at(x, y, -1, true);
		if (holder == -1 || holder == u.owner()) return true;
		return static_cast<uint8_t>(civ3::units::can_attack_ashore(u, false)) != 0;
	};
	if (moves_on()) {
		const Map map = the_map();
		if (on_map(map, x, y) && !(u.x() == x && u.y() == y)) {
			const uint32_t direction = static_cast<uint32_t>(civ3::map::neighbor_index(civ3::the_map(), u.x(), u.y(), x, y, 9));
			u.step(static_cast<int32_t>(direction), false);
		} else {
			u.container() = -1;
			civ3::units::set_state(u, 0);
			u.set_target(u.x(), u.y());
		}
	}
	if (minus(max_hit_points(u), u.damage()) > 0) u.animation().queued_kind() = 1;
}

// The frame: the walk's next slot at 0xac below the entry esp, the labels'
// numbers at 0xa0 and 0x50 below it.
int32_t disembark_passengers(Unit t, int32_t x, int32_t y) {
	civ3::storage_t<int32_t> next_storage{};
	const civ3::Local<int32_t> next = civ3::local_view<int32_t>(next_storage);
	civ3::storage_t<int32_t[20]> hp_storage{};
	const civ3::Array<civ3::Field<int32_t>, 20> hp = civ3::local_view<int32_t[20]>(hp_storage);
	civ3::storage_t<int32_t[20]> max_hp_storage{};
	const civ3::Array<civ3::Field<int32_t>, 20> max_hp = civ3::local_view<int32_t[20]>(max_hp_storage);
	const Popup form(civ3::ui::get_popup_form());
	const IdList units = the_unit_list();
	const auto all = [&] {
		bool stop = false;
		while (can_disembark_anything(t, x, y)) {
			if (stop) return;
			if (!map::in_bounds(the_map(), t.x(), t.y())) continue;
			const Stack s{next.ptr()};
			for (int32_t id = s.first(map::tile_at(t.x(), t.y())); id != -1; id = s.after()) {
				const Unit v = find_unit(units, id);
				if (!v || v.container() != t.id()) continue;
				if (multiplayer() &&
				    static_cast<uint8_t>(net::unit_busy(the_mp_object(), v.id())))
					stop = true;
				else
					civ3::units::disembark(v, x, y);
				if (multiplayer()) net::send_unit_moved(the_mp_object(), v, 0);
			}
		}
	};
	if (t.owner() != screen_player() || multiplayer()) {
		all();
		return 0;
	}

	// The screen player chooses: none, all, or one by its label.
	civ3::ui::popup_form_set_text(form, civ3::script_path().ptr(), ::source_literals::str_disembark.ptr(), static_cast<int32_t>(none), nullptr, 0, nullptr);
	bool found = false;
	for (int32_t id = civ3::map::first_unit_at(t.x(), t.y(), next.ptr());
	     id != -1;) {
		const Unit v = find_unit(units, id);
		if (v && v.container() == t.id()) [&] {
			if (map::in_bounds(the_map(), x, y) &&
			    !static_cast<uint8_t>(civ3::units::is_at(v, x, y))) {
				const uint32_t terrain = map::tile_at(x, y).terrain_type();
				if (civ3::units::terrain_impassable(v, static_cast<int32_t>(terrain))) return;
				if (civ3::units::moves_left(v) <= 0) return;
				const int32_t holder = map::holder_at(x, y, -1, true);
				if (holder != -1 && holder != v.owner() &&
				    !static_cast<uint8_t>(civ3::units::can_attack_ashore(v, false)))
					return;
			}
			found = true;
			civ3::temp_str().bytes()[0] = 0;
			// A fighting unit's experience and, outside an army, its hit
			// points: "Veteran (3/4) ".
			if (attack_strength(v) > 0 || defence_strength(v) > 0) [&] {
				append(civ3::the_scenario().experience()[u32(v.experience())].name().ptr());
				append(::civ3::source_literals::str_space.ptr());
				const Unit army{(id_list::object(units, v.container())).as<Unit>()};
				if (army && has_ability(army, UnitType::army)) return;
				append(::civ3::source_literals::str_open_paren.ptr());
				const int32_t left = minus(max_hit_points(v), v.damage());
				const uint32_t clamped = static_cast<uint32_t>(civ3::clamp_int(left, 0, most_hp));
				civ3::crt::write_decimal(hp.ptr().as<char>(), static_cast<int32_t>(clamped));
				append(hp.ptr().as<const char>());
				append(::civ3::source_literals::str_slash.ptr());
				civ3::crt::write_decimal(max_hp.ptr().as<char>(), max_hit_points(v));
				append(max_hp.ptr().as<const char>());
				append(::civ3::source_literals::str_close_paren.ptr());
				append(::civ3::source_literals::str_space.ptr());
			}();
			append(v.name().bytes()[0] ? v.name().ptr() : type_of(v.type()).name().ptr());
			append(::civ3::source_literals::str_dot.ptr());
			civ3::ui::popup_add_choice(form.choices(), civ3::temp_str().ptr(), plus(v.id(), choice_ids));
		}();
		id = Stack{next.ptr()}.after();
	}
	if (!found) return 0;
	const auto choice = civ3::ui::popup_show(form, 0, 0);
	if (choice == choose_none) return 0;
	if (choice <= choose_all) {
		all();
		return 0;
	}
	if (const Unit v = find_unit(units, minus(choice, choice_ids)))
		civ3::units::disembark(v, x, y);
	return 0;
}

// The units it carries dropped at (x, y), each by its own airdrop, then
// the aircraft's pause where the screen shows it, and its moves.
void airdrop_passengers(Unit u, int32_t x, int32_t y) {
	const IdList units = the_unit_list();
	for (int32_t i = 0; i <= units.last(); ++i) {
		const Unit v{units.object(i).as<Unit>()};
		if (v && v.container() == u.id()) airdrop(v, x, y);
	}
	if (civ3::ui::main_screen_watches_unit_at(civ3::the_main_screen(), x, y, u) &&
	    !multiplayer())
		civ3::ui::animator_wait(civ3::the_animator(), static_cast<int32_t>(drop_pause), 0);
	u.moves_used() = plus(u.moves_used(), road_rate());
}

// An aircraft drops its passengers after its flight over the tile; a unit
// that shows its drop lands with its animation; a network game sends the
// drop instead, where it is this machine's.
void airdrop(Unit u, int32_t x, int32_t y) {
	const auto watched = [&] {
		return civ3::ui::main_screen_watches_unit_at(civ3::the_main_screen(), x, y, u) ||
		       multiplayer();
	};
	if (type_of(u.type()).unit_class() == air) {
		if (try_flying_over_tile(u, x, y)) return;
		if (watched()) {
			if (multiplayer()) {
				if (sends_for(u)) unit_action(u, action_air_drop, x, y);
				return;
			}
			civ3::units::animate_air_drop(u, x, y);
		}
		airdrop_passengers(u, x, y);
		return;
	}
	if (watched() && (type_of(u.type()).actions()[1] & airdrop_action) && u.container() == -1) {
		if (multiplayer()) {
			if (sends_for(u)) unit_action(u, action_paradrop, x, y);
			return;
		}
		civ3::units::animate_paradrop(u, x, y);
	}
	land_airdrop(u, x, y);
}

// A drop onto water or another's held tile fails (AIRDROPFAILED to its
// owner at the screen) and the unit is gone; else it moves there, told
// (MADEAIRDROP) to the screen player where it sees the tile, or every drop
// with the game's debug bit, and spends its moves.
void land_airdrop(Unit u, int32_t x, int32_t y) {
	const auto message = [&](gaddr<const char> key) {
		civ3::ui::main_screen_map_message(civ3::the_main_screen(), x, y, key, 1);
	};
	const auto fail = [&] {
		if (u.owner() == screen_player()) message(::source_literals::str_airdrop_failed.ptr());
		if (multiplayer())
			net::despawn(the_mp_object(), u.id(), 0, 1, 0, 0, 0);
		else
			civ3::units::despawn(u, 0, true, false, false, false, false, false);
	};
	if (static_cast<uint8_t>(tile_there(x, y).is_water())) {
		fail();
		return;
	}
	const int32_t holder = map::holder_at(x, y, -1, true);
	if (holder != -1 && holder != u.owner()) {
		fail();
		return;
	}
	if (u.owner() != screen_player() && (screen_sees(x, y) || shows_all())) {
		const gaddr<char> adjective = civ3::players::civ_adjective(player_of(u.owner()));
		civ3::engine::text_param_string(0, adjective, static_cast<int32_t>(none), static_cast<int32_t>(none));
		message(::source_literals::str_made_airdrop.ptr());
	}
	civ3::units::move(u, x, y);
	u.moves_used() = max_move_points(u);
}

// The city or airbase it leaves marked as airlifted from this turn, then
// the move, which spends its moves.
void airlift(Unit u, int32_t x, int32_t y) {
	if (const City city = map::city_at(u.x(), u.y())) {
		city.status() |= airlifted;
	} else if (static_cast<uint8_t>(tile_there(u.x(), u.y()).has_airfield(0))) {
		const auto id = static_cast<int16_t>(tile_there(u.x(), u.y()).get_building());
		if (const MapBuilding base = civ3::airbases().at_address<MapBuilding>(civ3::airbases().object(id))) base.airlifted() = 1;
	}
	civ3::units::move(u, x, y);
	u.moves_used() = max_move_points(u);
}

// The move, a road move's cost, and outside a city or its owner's airbase
// the carrier it lands on (a network game sends it, where it is this
// machine's), as a passenger, or a unit of an army.
void rebase(Unit u, int32_t x, int32_t y) {
	// At each original's depth, as confirm_war's callers (ai_units.cpp).
	civ3::units::move(u, x, y);
	u.moves_used() = plus(u.moves_used(), road_rate());
	if (tile::has_city(tile_there(x, y))) return;
	if (static_cast<uint8_t>(tile_there(x, y).has_airfield(0)) &&
	    static_cast<int32_t>(tile_there(x, y).building_owner()) == u.owner())
		return;
	const Unit carrier = select_transport(u, x, y, true);
	if (!carrier) return;
	if (multiplayer()) {
		if (u.owner() != screen_player() && (human(u.owner()) || !host())) return;
		net::send_rebase(the_mp_object(), u.id(), carrier.id());
		return;
	}
	u.container() = carrier.id();
	civ3::units::set_state(u, loaded);
	if (type_has(carrier.type(), UnitType::army)) civ3::units::load_into_army(carrier, u);
}

// The recon's tiles, neighbor_offset's 0 to 24 around (x, y), seen by the
// owner; its dx is y's argument slot and its dy a local.
void air_recon(Unit u, int32_t x, int32_t y) {
	int32_t y_slot_storage = y;
	const civ3::Local<int32_t> dx = civ3::local_view<int32_t>(y_slot_storage);
	civ3::storage_t<int32_t> dy_storage{};
	const civ3::Local<int32_t> dy = civ3::local_view<int32_t>(dy_storage);
	u.status() |= recon_out;
	u.recon_x() = x;
	u.recon_y() = y;
	const Map map = the_map();
	for (int32_t k = 0; k < recon_tiles; ++k) {
		map::neighbor_offset(k, dx.ptr(), dy.ptr());
		const int32_t nx = wrapped(plus(dx.get(), x), map.width(),
		                           map.wrap_flags() & Map::wraps_x);
		const int32_t ny = wrapped(plus(dy.get(), y), map.height(),
		                           map.wrap_flags() & Map::wraps_y);
		if (on_map(map, nx, ny)) players::see_by_air_recon(player_of(u.owner()), nx, ny);
	}
	u.moves_used() = max_move_points(u);
}

// The recon's tiles unseen by the owner but where another of its units with
// a recon out stands. The frame's locals are at the original's places.
void clear_air_recon(Unit u) {
	civ3::storage_t<int32_t> next_storage{};
	const civ3::Local<int32_t> next = civ3::local_view<int32_t>(next_storage);
	civ3::storage_t<int32_t> dx_storage{};
	const civ3::Local<int32_t> dx = civ3::local_view<int32_t>(dx_storage);
	civ3::storage_t<int32_t> dy_storage{};
	const civ3::Local<int32_t> dy = civ3::local_view<int32_t>(dy_storage);
	u.status() &= ~recon_out;
	const Map map = the_map();
	const IdList units = the_unit_list();
	for (int32_t k = 0; k < recon_tiles; ++k) {
		map::neighbor_offset(k, dx.ptr(), dy.ptr());
		const int32_t nx = map::wrap_x(map, plus(u.recon_x(), dx.get()));
		const int32_t ny = map::wrap_y(map, plus(u.recon_y(), dy.get()));
		if (!on_map(map, nx, ny)) continue;
		bool other = false;
		if (map::in_bounds(map, nx, ny)) {
			const Stack s{next.ptr()};
			for (int32_t id = s.first(tile_there(nx, ny)); id != -1; id = s.after()) {
				const Unit v = find_unit(units, id);
				if (v && v.owner() == u.owner() && (v.status() & recon_out)) {
					other = true;
					break;
				}
			}
		}
		if (!other) players::unsee_by_air_recon(player_of(u.owner()), nx, ny);
	}
	u.recon_x() = -1;
	u.recon_y() = -1;
}

// A strike on a city: war on its owner confirmed (and declared on a
// computer's outside a network game), the flight over its tile, the
// animation where the screen shows it, a bombard of its buildings where it
// has any, else of its people, a second one on a draw of 0 in 32, and the
// unit's attack and a road move's cost.
void precision_strike(Unit u, int32_t x, int32_t y) {
	// At each original's depth, as confirm_war's callers (ai_units.cpp).
	civ3::ui::get_popup_form();
	const City city = map::city_at(x, y);
	if (!city) return;
	const int32_t owner = city.owner();
	if (!multiplayer() && !confirm_war(u, owner, true)) return;
	if (multiplayer() && !human(u.owner()))
		players::declare_war(player_of(u.owner()), int32_t{city.owner()}, 0);
	may_declare_war(u, int32_t{city.owner()}, true);
	if (try_flying_over_tile(u, x, y)) return;
	if (civ3::ui::main_screen_watches_unit_at(civ3::the_main_screen(), x, y, u))
		animate_strike(u, x, y);
	const auto bombard = [&] {
		const bool buildings = static_cast<uint8_t>(civ3::cities::has_improvements(city)) != 0;
		fighter::bombard_city(the_fighter(), u, city, buildings ? 1 : 0, 0);
	};
	bombard();
	if (draw(second_strike) == 0) bombard();
	u.status() |= has_attacked;
	u.moves_used() = plus(u.moves_used(), road_rate());
}

// The frame: the walk's next slot, 8 below the entry esp,
// and the fill value of the flak's vector 4 below it.
bool try_flying_over_tile(Unit u, int32_t x, int32_t y) {
	civ3::storage_t<int32_t> next_storage{};
	const civ3::Local<int32_t> next = civ3::local_view<int32_t>(next_storage);
	const IdList units = the_unit_list();
	const auto enemy_of = [&](const Unit& v) {
		return civ3::players::is_enemy_unit(player_of(v.owner()), u) != 0;
	};
	// The RULE's chance of an interception, of a stealth aircraft's apart.
	const auto intercepted = [&] {
		return draw(percent) <
		       (type_or_army_has(u, UnitType::stealth) ? civ3::the_scenario().rules().stealth_intercept_chance().get()
		                                                   : civ3::the_scenario().rules().air_intercept_chance().get());
	};
	// Brought down: shown where the screen sees it, told to its owner at the
	// screen, and gone; a network game sends the action instead, where it is
	// this machine's.
	const auto shot_down = [&](uint32_t action, gaddr<const char> key) {
		if (multiplayer()) {
			if (sends_for(u)) unit_action(u, action, x, y);
			return true;
		}
		const bool seen = screen_sees(x, y) &&
		                  is_visible_to(u, screen_player(), 1);
		if (seen || shows_all()) animate_interception(u, x, y);
		if (u.owner() == screen_player())
			civ3::ui::main_screen_map_message(civ3::the_main_screen(), x, y, key, 0);
		if (multiplayer())
			net::despawn(the_mp_object(), u.id(), 0, 0, 1, 0, 0);
		else
			civ3::units::despawn(u, 0, false, true, false, false, false, false);
		return true;
	};

	// The city's SAMs: a chance, a road move's cost, then a draw against the
	// aircraft's defence.
	if (const City city = map::city_at(x, y);
	    city && civ3::players::is_enemy_unit(player_of(int32_t{city.owner()}), u)) {
		const auto sam = civ3::cities::air_defence(city);
		if (sam > 0 && intercepted()) {
			u.moves_used() = plus(u.moves_used(), road_rate());
			const int32_t roll = draw(u32(plus(defence_strength(u), sam)));
			if (roll < defence_strength(u)) return true;
			return shot_down(action_sam, ::civ3::source_literals::str_air_sam_intercepted.ptr());
		}
	}

	// The flak of the four enemy units on the tile with the best air
	// defence: each an aircraft's draw against
	// its experience and defence.
	const auto flak = civ3::flak_candidates();
	for (uint32_t i = 0; i < flak_slots; ++i) flak[i] = nullptr;
	if (map::in_bounds(the_map(), x, y)) {
		const Stack s{next.ptr()};
		for (int32_t id = s.first(tile_there(x, y)); id != -1; id = s.after()) {
			const Unit v = find_unit(units, id);
			if (!v || !enemy_of(v) || type_of(v.type()).air_defence() <= 0) continue;
			uint32_t i = 0;
			while (i < flak_slots && flak[i]) ++i;
			if (i == flak_slots) {
				for (i = 0; i < flak_slots; ++i) {
					const Unit held = *flak[i];
					if (type_of(held.type()).air_defence() < type_of(v.type()).air_defence()) break;
				}
				if (i == flak_slots) continue;
			}
			flak[i] = v;
		}
	}
	for (uint32_t i = 0; i < flak_slots; ++i) {
		const Unit gun = *flak[i];
		if (!gun) continue;
		const int32_t experience = plus(u.experience(), 1);
		const int32_t odds = times(times(defence_strength(u), experience), 5);
		if (draw(u32(plus(type_of(gun.type()).air_defence(), odds))) >= odds)
			return shot_down(action_flak, ::civ3::source_literals::str_air_flak_intercepted.ptr());
	}

	// The interceptors: an enemy aircraft on air superiority with moves left
	// within half its range (at least 1, none for no range) of (x, y), on a
	// chance; it spends its moves and fights the aircraft.
	for (int32_t i = 0; i <= units.last(); ++i) {
		const Unit v{units.object(i).as<Unit>()};
		if (!v || !enemy_of(v)) continue;
		const UnitType vt = type_of(v.type());
		if (vt.unit_class() != air || v.state() != air_superiority || !inlined_moves_left(v)) continue;
		const int32_t range = type_of(v.type()).operational_range();
		const int32_t reach = range ? (range / 2 > 1 ? range / 2 : 1) : 0;
		if (!civ3::path_finder::in_range(civ3::the_path_finder(), v.x(), v.y(), x, y, reach))
			continue;
		if (!intercepted()) continue;
		u.moves_used() = plus(u.moves_used(), road_rate());
		v.moves_used() = max_move_points(v);
		civ3::units::set_state(v, 0);
		if (multiplayer()) {
			if (sends_for(u))
				net::send_interception(the_mp_object(), v.id(), u.id(), x, y);
			return true;
		}
		fighter::air_combat(the_fighter(), v, u, x, y);
		return true;
	}
	return false;
}

} // namespace civ3::units

