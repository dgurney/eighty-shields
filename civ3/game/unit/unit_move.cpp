// A unit's moves (civ3/include/civ3/game/unit.h): its orders set, the next
// step of its path, its step to a neighbouring tile and its move onto a tile,
// with what the move takes (a colony, an airbase, a camp, a hut, a flag
// carried home) and its sight; and an attack's war, the declaration it may
// bring and the battle.
//
// The original reads the players' fields through the players_ globals
// where it indexes them by a player, and through the player's address
// where it has one; the hand-written code does the same, as the tester
// keeps the two apart. Where it passes the address of a local or of an
// argument slot (neighbor_offset's offsets, the walks' next slots, the
// attack's defender, the popup of a declaration of war), it stays where the
// original has it, and the calls are below it. The originals ask some
// queries again (whether the game is a network one, the screen player's
// sight of a tile, a unit's strengths); those are asked once.

#include "civ3/game/unit_state.h"
#include "civ3/game/int_vector.h"
#include "civ3/engine/snippets.h"
#include "civ3/engine/text.h"
#include "civ3/guest/frame.h"
#include "civ3/game/replay.h"
#include "civ3/engine/files.h"
#include "civ3/game/scenario.h"
#include "civ3/net/multiplayer.h"
#include "civ3/game/map_queries.h"
#include "civ3/game/palace.h"
#include "civ3/ui/animator.h"
#include "civ3/ui/main_screen.h"
#include "civ3/ui/popup.h"
#include "civ3/game/source_literals.h"
#include "civ3/guest/override.h"
#include "platform/process.h"
#include "platform/timer.h"
#include "platform/input.h"
#include "civ3/engine/animation.h"
#include "civ3/game/animation_queue.h"
#include "civ3/game/biq/civilization.h"
#include "civ3/game/biq/game_rules.h"
#include "civ3/game/biq/government.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/biq/worker_job.h"
#include "civ3/game/city.h"
#include "civ3/game/fighter.h"
#include "civ3/game/game.h"
#include "civ3/game/labels.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/sight.h"
#include "civ3/game/tile.h"
#include "civ3/game/trade_net.h"
#include "civ3/net/battles.h"
#include "civ3/game/unit.h"
#include "civ3/net/senders.h"
#include "civ3/ui/game_popup.h"

namespace {
namespace source_literals {

CIV3_STRING(str_assassin_target, "*** ASSASSIN TARGET ** : chosen during combat\n");
CIV3_STRING(str_barbarian_attack, "BARBARIAN_ATTACK");
CIV3_STRING(str_colony_barbs, "COLONY_BARBS");
CIV3_STRING(str_colony_civ, "COLONY_CIV");
CIV3_STRING(str_declare_war, "DECLARE_WAR");
CIV3_STRING(str_they_capture_flag, "THEY_CAPTURE_FLAG");
CIV3_STRING(str_they_returned_flag, "THEY_RETURNED_FLAG");
CIV3_STRING(str_we_capture_flag, "WE_CAPTURE_FLAG");
CIV3_STRING(str_we_returned_flag, "WE_RETURNED_FLAG");

} // namespace source_literals
} // namespace

namespace {

using civ3::Animation;
using civ3::City;
using civ3::Field;
using civ3::Game;
using civ3::IdList;
using civ3::Map;
using civ3::MapBuilding;
using civ3::Player;
using civ3::Tile;
using civ3::TileUnits;
using civ3::Unit;
using civ3::biq::UnitType;
constexpr uint32_t none = 0xFFFFFFFFu;
constexpr int32_t no_type = -1;
// The orders (Unit::State) that set_state treats apart: a go-to the screen
// player watches, a sentry, the automatic bombardments and strike it keeps
// without moves left, and the one it gives instead (no orders, its turn
// done [guess]).
constexpr int32_t no_orders = 0, fortify = 1, sentry = Unit::sentry, turn_done = Unit::exhausted;
// The animations' kinds the moves queue (Animation::Kind): none, the idle
// one, and the camp's capture [guess: a victory].
constexpr int32_t kind_none = 0, kind_idle = Animation::idle, kind_9 = 9;
constexpr int32_t most_points = 9999;
// The flags of the step's cost (trade_net::movement_cost) and of the path's
// check of the next step: the terrain's cost alone, with the zone's rules.
constexpr uint32_t step_cost_flags = 0x80000080, path_cost_flags = 0x80000000;
// The game's flags of the scenario's flags (capture the flag) and of the
// flags' return to a victory location (Game::flags) [guess: the names].
constexpr uint32_t capture_the_flag = 0x4000, return_the_flag = 0x20000;
// The small wonder flag that lets an army carry one more unit.
constexpr int32_t carries_one_more = 4;
// The palace's upgrades that a taken camp and a battle earn its owner
// (palace_earn_upgrade) [guess: what they mark].
constexpr uint32_t palace_camp = 0x4000000, palace_city_battle = 0x10000000;
// The difficulties up to which they do.
constexpr int32_t camp_upgrade_difficulty = 4, battle_upgrade_difficulty = 1;
// The command a unit that stepped onto the main screen's view may be given
// (UnitType::Actions), for which the map redraws [guess: what it is].
constexpr uint32_t command_redraw = 0x20000002;
// The debug bits (Game::debug_bits) that a network game clears, and the one
// that shows everything.
constexpr uint32_t network_cleared = 0x0c, reveal_all = 0x08;
// The kinds of aggression a move counts against an owner
// (player_count_aggression) [guess: taking what is theirs].
constexpr uint32_t aggression_taken = 2;
// The replay's kind of a flag brought home.
constexpr uint32_t replay_flag = 8;
// The neighbour index's ring of a city's area (map_neighbor_index's last
// argument).
constexpr uint32_t city_ring = 0x15;
// The tiles a unit's sight changes on: the 49 within 3 of it.
constexpr int32_t sight_tiles = 0x31;
// The keys that swap the preference of following a unit's move: caps lock
// on, shift down (Win32's VK_CAPITAL, VK_SHIFT).
constexpr platform::input::Key vk_capital = platform::input::Key::capital, vk_shift = platform::input::Key::shift;
// The status bit of a unit that has attacked this turn.
constexpr uint32_t has_attacked = 4;
// The city's virtual method that its moves ask after its tiles change
// [what: not known].
// The unit's virtual method at a step's end: its AI's pillage of the tile
// (Unit::ai_pillage_at).
// The worker job (TFRM) whose tech lets a unit take an enemy's airfield.
constexpr uint32_t airfield_job = 9;





// The tile's index, as the original inlines tile_at's: unchecked.
int32_t building_owner(const Tile& t) {
	return static_cast<int32_t>(t.building_owner());
}
int16_t building_id(const Tile& t) {
	return static_cast<int16_t>(t.get_building());
}

// Whether a player sees (x, y) now, by the tile's bits of its units', its
// buildings', its territory's and its air reconnaissance's sight.
bool sees(int32_t player, int32_t x, int32_t y) {
	const Tile t = civ3::map::tile_at(x, y);
	const uint32_t id = static_cast<uint32_t>(civ3::player(player).id());
	return ((t.visible()[0] | t.visible()[1] | t.visible()[2] | t.visible_by_recon()) & civ3::bit(static_cast<int32_t>(id))) != 0;
}

bool type_has(int32_t type, uint32_t ability) {
	return civ3::biq::unit_type::has_ability(civ3::scenario::unit_type(type), static_cast<int32_t>(ability));
}
// What the original inlines of has_ability for every ability: the unit's
// type's, or the type of its army's units.
bool type_or_army_has(const Unit& u, uint32_t ability) {
	const int32_t of_army = civ3::units::army_type(u);
	if (type_has(u.type(), ability)) return true;
	return of_army != no_type && type_has(of_army, ability);
}
bool has(const Unit& u, uint32_t ability) {
	return civ3::units::has_ability(u, static_cast<int32_t>(ability));
}
int32_t inlined_moves_left(const Unit& u) {
	const int32_t left = civ3::units::max_move_points(u) - u.moves_used();
	return left < 0 ? 0 : left > most_points ? most_points : left;
}

void text_param(uint32_t index, civ3::gaddr<char> text) {
	civ3::engine::text_param_string(index, text, static_cast<int32_t>(none), static_cast<int32_t>(none));
}
uint32_t popup_flags() { return civ3::net::is_multiplayer() ? civ3::Popup::not_now : 0u; }

// The barbarians' tribe names (the first RACE record's city names, 0x18
// bytes each), and a unit type's name.
civ3::gaddr<char> tribe_name(int32_t tribe) {
	return civ3::the_scenario().civilizations()[0].city_names()[tribe].text().ptr();
}
civ3::gaddr<char> type_name(int32_t type) { return civ3::scenario::unit_type(type).name().ptr(); }

// The player whose civilization a unit's flag belongs to (its captive's
// race), or -1.
int32_t flag_player(const Unit& u) {
	if (u.captive_race() == -1) return -1;
	const civ3::biq::Civilization race = civ3::the_scenario().civilizations()[int32_t{u.captive_race()}];
	return static_cast<int8_t>(civ3::biq::civilization::player(race));
}

// The treasury of player p, at its fields' players_ globals, anew.
void set_gold(int32_t p, int32_t total) {
	civ3::players::split_treasury(civ3::player(p).gold_key(), civ3::player(p).gold_rest(), total);
}

// The flag's reward to the unit's owner and its end: the game's gold and
// score for a flag (Game's gold_for_capture and unknown_340[10]), and the flag
// unit back at its civilization's capital where the setup's rule asks it.
void flag_home(const Unit& u) {
	const Game game = civ3::the_game();
	const int32_t owner = u.owner();
	set_gold(owner, civ3::player(owner).gold_rest() + civ3::player(owner).gold_key() + game.gold_for_capture());
	const int32_t score = game.unknown_340()[10];
	civ3::player(u.owner()).victory_points()[0] += score;
	civ3::player(u.owner()).victory_points()[3] += score;
	if (civ3::the_scenario().game_setup().respawn_flag_units() == 1) {
		const int16_t type = u.captive_type();
		civ3::players::spawn_at_capital(civ3::player(flag_player(u)), int32_t{type});
	}
	u.captive_race() = -1;
	u.captive_type() = -1;
}

// The unit taken off its tile's list of units (the tile list's slots, by
// the tile's `unit`), its slot freed; a unit not in the list empties it.
void leave_tile(const Unit& u, const Tile& t) {
	const TileUnits list = civ3::the_tile_units();
	const int32_t id = u.id();
	const auto first = static_cast<int32_t>(t.get_unit());
	if (!list.slots().get() || first == -1 || first > list.last()) {
		t.unit() = -1;
		return;
	}
	int32_t at = first, before = -1;
	while (list.slots()[at].unit() != id) {
		before = at;
		at = list.slots()[at].next();
		if (at == -1) {
			t.unit() = -1;
			return;
		}
	}
	if (before == -1)
		t.unit() = list.slots()[at].next();
	else
		list.slots()[before].next() = list.slots()[at].next();
	list.slots()[at].next() = list.free_head();
	list.free_head() = at;
	list.free_count() += 1;
}

// The city whose area a tile is in, or none.
City area_city(const Tile& t) {
	return {civ3::the_city_list().object(t.city_area()).as<City>()};
}
bool is_enemy(const City& city, const Unit& u) {
	return static_cast<uint8_t>(
		       static_cast<uint32_t>(civ3::players::is_enemy_unit(civ3::player(city.owner()), u))) != 0;
}

// What a military unit's arrival or departure changes in the city on the
// tile (x, y), under a government whose military police count
// (Government+0x1ac): its happiness.
void police(const Unit& u, int32_t x, int32_t y) {
	if (civ3::units::attack_strength(u) <= 0 && civ3::units::defence_strength(u) <= 0)
		return;
	const int32_t government = civ3::player(u.owner()).government();
	const auto g = civ3::the_scenario().governments()[government];
	if (g.military_police_limit() <= 0) return;
	const City city = civ3::map::city_at(x, y);
	if (!city) return;
	civ3::cities::recompute_happiness(city);
	city.assign_citizens(0);
}

// The popup's destructor as confirm_war inlines it: its choices' members'
// and its text's list's arena part's inlined.

} // namespace

namespace civ3::units {

// The escortees' chain is walked to its end, and the group's units from
// there, by the escorters' walk, whose index is the local the original
// keeps below its frame's top.
void set_state(Unit u, int32_t state) {
	civ3::storage_t<int32_t> at_storage{};
	const civ3::Local<int32_t> at = civ3::local_view<int32_t>(at_storage);
	if (u.state() == state) return;
	// The moves left are asked twice, as the original asks them.
	if (!civ3::net::is_multiplayer() && state != no_orders && inlined_moves_left(u) <= 0 && u.container() == -1 &&
	    state != Unit::auto_bombard && state != Unit::auto_air_bombard && state != Unit::auto_precision_strike && inlined_moves_left(u) <= 0) {
		u.state() = turn_done;
		return;
	}
	u.goto_x() = -1;
	u.goto_y() = -1;
	u.path_length() = 0;
	if (state == no_orders) {
		if (u.state() == Unit::go_to && u.owner() == civ3::ui::screen_player().get()) {
			if (u.group_move()) {
				Unit top = u;
				while (top.escortee() != -1) top = civ3::find_unit(top.escortee());
				while (top) {
					const auto next = static_cast<int32_t>(
						static_cast<uint32_t>(civ3::units::escorters_next(top.escorters(), at.ptr(), true)));
					if (civ3::net::is_multiplayer())
						net::send_leave_group(the_mp_object(), top.id());
					else
						civ3::units::leave_group(top);
					top = next == -1 ? Unit{0} : civ3::find_unit(next);
				}
			}
			civ3::the_animator().animating() = 1;
			if (!civ3::net::is_multiplayer())
				civ3::ui::main_screen_show_tile(civ3::the_main_screen(), u.x(), u.y());
			civ3::ui::animator_run(civ3::the_animator());
			civ3::the_animator().animating() = 0;
			u.job() = -1;
			u.state() = no_orders;
			u.job_progress() = 0;
			return;
		}
		if (u.unknown_24d()) {
			u.animation().queued_kind() = kind_idle;
		} else {
			u.animation().kind() = Animation::idle;
			u.animation().queued_kind() = kind_none;
		}
	}
	u.job_progress() = 0;
	u.job() = -1;
	u.state() = state;
}

// The step's offsets are the locals at the top of the frame (the original's
// are 4 lower).
uint8_t pop_next_move(Unit u) {
	civ3::storage_t<int32_t> dx_storage{};
	const civ3::Local<int32_t> dx = civ3::local_view<int32_t>(dx_storage);
	civ3::storage_t<int32_t> dy_storage{};
	const civ3::Local<int32_t> dy = civ3::local_view<int32_t>(dy_storage);
	if (u.path_length() <= 0) return 0;
	const int32_t direction = u.path()[u.path_length() - 1];
	if (civ3::game::player_is_human(civ3::player(u.owner()).id())) {
		const Map map = the_map();
		map::neighbor_offset(direction, dx.ptr(), dy.ptr());
		const int32_t to_y = map::wrap_y(map, u.y() + dy.get());
		const int32_t to_x = map::wrap_x(map, u.x() + dx.get());
		if (trade_net::movement_cost(civ3::the_trade_net(), u.x(), u.y(), to_x, to_y, u, u.owner(), path_cost_flags, direction, gaddr<PathStep>(nullptr)) == -1)
			return 0;
	}
	map::neighbor_offset(direction, dx.ptr(), dy.ptr());
	u.path_length() = u.path_length() - 1;
	return static_cast<uint8_t>(u.path()[u.path_length().get()]);
}

void may_declare_war(Unit u, int32_t player, bool in_territory) {
	if (player <= 0 || player == u.owner()) return;
	if (!type_or_army_has(u, UnitType::hidden_nationality)) {
		if (!civ3::net::is_multiplayer() || !civ3::game::player_is_human(civ3::player(u.owner()).id()))
			players::declare_war(civ3::player(u.owner()), player, 0);
		if (in_territory) {
			for (int32_t p = 1; p < int32_t{Player::count}; ++p) {
				if (p == u.owner() || p == player) continue;
				if (!(the_game().player_bits() & civ3::bit(civ3::player(p).id()))) continue;
				const uint32_t treaty = civ3::player(player).treaties()[p];
				if (treaty & 4 || treaty & 1)
					players::declare_war(civ3::player(p), u.owner(), player + 2);
			}
		}
	}
	civ3::player(player).relations()[u.owner()][Player::incidents] += 1;
}

// The popup is on the original's stack, at the top of its frame.
bool confirm_war(Unit u, int32_t player, bool tell) {
	// The calls are below the frame and its saved registers, with ebp's
	// too while the popup is set up and shown.
	civ3::storage_t<civ3::GamePopup> popup_storage{};
	const civ3::GamePopup popup = civ3::local_view<civ3::GamePopup>(popup_storage);
	const int32_t owner = u.owner();
	if (civ3::player(owner).treaties()[player] & 4) {
		const int32_t screen = civ3::ui::screen_player().get();
		if (tell && (screen == owner || screen == player)) {
			civ3::ui::main_screen_redraw_explored_tile(civ3::the_main_screen(), u.x(), u.y());
			civ3::ui::main_screen_map_message(civ3::the_main_screen(), u.x(), u.y(), ::civ3::source_literals::str_noalliance_aggression.ptr(), 0);
		}
		return false;
	}
	if (has_ability(u, static_cast<int32_t>(UnitType::hidden_nationality))) return true;
	if (player <= 0 || player == u.owner() || civ3::player(u.owner()).is_at_war_with(player) || u.owner() != civ3::ui::screen_player().get()) return true;
	civ3::ui::construct_game_popup(popup);
	text_param(0, civ3::players::civ_adjective(civ3::player(player)));
	const int32_t government = civ3::player(u.owner()).government();
	const uint32_t gender = static_cast<uint32_t>(civ3::players::leader_gender(civ3::player(u.owner())));
	text_param(1, civ3::biq::government::leader_title(civ3::leader_titles().ptr(), government, static_cast<int32_t>(gender)));
	popup.as<civ3::Popup>().set_script_text(civ3::script_path().ptr(), ::source_literals::str_declare_war.ptr(), -1, 0, 0, 0);
	if (static_cast<uint32_t>(civ3::ui::popup_show(popup.as<civ3::Popup>(), 0, 0)) != 0) {
		civ3::ui::game_popup_destruct(popup);
		return false;
	}
	if (civ3::net::is_multiplayer()) net::send_war(the_mp_object(), u.owner(), player);
	civ3::ui::game_popup_destruct(popup);
	return true;
}

// The offsets and the walk's next slot are locals of the frame (the
// original's are 4 lower).
void update_sight(Unit u, bool hiding, bool from_previous, bool redraw) {
	civ3::storage_t<int32_t> dx_storage{};
	const civ3::Local<int32_t> dx = civ3::local_view<int32_t>(dx_storage);
	civ3::storage_t<int32_t> dy_storage{};
	const civ3::Local<int32_t> dy = civ3::local_view<int32_t>(dy_storage);
	civ3::storage_t<int32_t> next_storage{};
	const civ3::Local<int32_t> next = civ3::local_view<int32_t>(next_storage);
	const Map map = the_map();
	const auto neighbour = [&](int32_t k, int32_t x, int32_t y) {
		map::neighbor_offset(k, dx.ptr(), dy.ptr());
		const int32_t nx = map::wrap_x(map, x + dx.get());
		const int32_t ny = map::wrap_y(map, y + dy.get());
		return std::pair{nx, ny};
	};
	const auto on_map = [&](int32_t x, int32_t y) { return x >= 0 && x < map.width() && y >= 0 && y < map.height(); };
	const auto can_see = [&](const Unit& v, int32_t x, int32_t y) { return can_see_tile(v, x, y); };
	if (!hiding) {
		if (u.container() != -1) return;
		for (int32_t k = 0; k < sight_tiles; ++k) {
			const auto [x, y] = neighbour(k, u.x(), u.y());
			if (on_map(x, y) && can_see(u, x, y))
				players::see_by_units(civ3::player(u.owner()), x, y);
		}
	}
	for (int32_t k = 0; k < sight_tiles; ++k) {
		const bool previous = !hiding && from_previous;
		const auto [x, y] = neighbour(k, previous ? u.previous_x() : u.x(), previous ? u.previous_y() : u.y());
		if (!on_map(x, y)) continue;
		if (hiding) {
			if (!can_see(u, x, y)) continue;
		} else if (!sees(u.owner(), x, y) || can_see(u, x, y)) {
			continue;
		}
		// The tile stays seen where another of the owner's units within 3
		// of it sees it.
		bool seen = false;
		for (int32_t n = 0; n < sight_tiles && !seen; ++n) {
			map::neighbor_offset(n & 0xffff, dx.ptr(), dy.ptr());
			const int32_t sx = map::wrap_x(map, x + dx.get());
			const int32_t sy = map::wrap_y(map, y + dy.get());
			if (!on_map(sx, sy) || !civ3::map::in_bounds(civ3::the_map(), sx, sy)) continue;
			const Stack walk{next.ptr()};
			for (int32_t id = walk.first(civ3::map::tile_at(sx, sy)); id != -1; id = walk.after()) {
				const Unit v = civ3::find_unit(id);
				if (v && v.owner() == u.owner() && v != u && can_see(v, x, y)) {
					seen = true;
					break;
				}
			}
		}
		if (!seen) players::unsee_by_units(civ3::player(u.owner()), x, y);
	}
	if (redraw && u.owner() == civ3::ui::screen_player().get()) civ3::the_animator().sight_redraw() = 1;
}

// The defender the stealth attack picks is in a local at the top of the
// frame, as the original keeps it. The calls are below the frame and the
// registers it saves, 0x14 bytes: the battle reads a local of its own frame
// that it may
// leave unset (fight.cpp's kind_at).
int32_t attack(Unit u, int32_t x, int32_t y, int32_t player, int32_t direction) {
	civ3::storage_t<civ3::gaddr<Unit>> target_storage{};
	civ3::proxy_t<civ3::gaddr<Unit>> target = civ3::local_view<civ3::gaddr<Unit>>(target_storage);
	const Tile t = civ3::map::tile_at(x, y);
	const auto territory = static_cast<uint8_t>(t.get_territory());
	civ3::units::may_declare_war(u, player, (static_cast<uint8_t>(int32_t{territory} == player) != 0));
	if (u.owner() == 0 && player == civ3::ui::screen_player().get()) {
		const auto reported =
			civ3::player(civ3::ui::screen_player().get()).unknown_50()[u.barbarian_tribe()];
		if (!reported) {
			text_param(0, tribe_name(u.barbarian_tribe()));
			civ3::ui::main_screen_map_message(civ3::the_main_screen(), u.x(), u.y(), ::source_literals::str_barbarian_attack.ptr(), 0);
			civ3::player(civ3::ui::screen_player().get()).unknown_50()[u.barbarian_tribe()] = 1;
		}
	}
	if (civ3::net::is_multiplayer()) {
		u.attack_direction() = direction;
		u.attack_target_x() = x;
		u.attack_target_y() = y;
		u.attack_target_holder() = player;
		set_network_ready(u, false);
		if (civ3::game::player_is_human(civ3::player(u.owner()).id()))
			civ3::ui::unit_id_list_append(the_mp_object().attacks(), u.id());
		else if (civ3::net::is_multiplayer_host())
			net::send_attack(the_mp_object(), u.id(), u.x(), u.y(), u.attack_direction());
		if (civ3::game::player_is_human(civ3::player(u.owner()).id())) net::fight_attacks(the_mp_object(), false);
		return 1;
	}
	target = nullptr;
	civ3::units::choose_stealth_target(u, player, x, y, true, target.ptr());
	if (target) platform::process::debug_output(civ3::host_text(::source_literals::str_assassin_target.ptr()));
	if (fighter::fight(the_fighter(), u, direction, *target))
		return after_win(u, x, y, player);
	if (max_hit_points(u) - u.damage() <= 0) {
		if (tile::has_city(civ3::map::tile_at(x, y)))
			civ3::palaces::earn_upgrade(civ3::the_palaces()[player], palace_city_battle);
		return 0;
	}
	const int32_t owner = u.owner();
	if (owner != 0 && civ3::player(owner).difficulty() <= battle_upgrade_difficulty)
		civ3::palaces::earn_upgrade(civ3::the_palaces()[owner], palace_camp);
	return 3;
}

void move(Unit u, int32_t x, int32_t y) {
	if (u.x() == x && u.y() == y) return;
	if (!civ3::map::in_bounds(civ3::the_map(), x, y)) civ3::units::update_sight(u, true, false, true);
	u.previous_x() = u.x();
	u.x() = x;
	u.previous_y() = u.y();
	u.y() = y;
	u.job_progress() = 0;
	u.job() = -1;
	// Where it is drawn, in the map's pixels, unless the network game's
	// queue of moves holds it.
	const Animation a = u.animation();
	const bool mp = civ3::net::is_multiplayer();
	if (mp ? !mp::move_queued(u.id()) : a.holds_art() != 0) {
		const int32_t px = static_cast<int32_t>(static_cast<uint32_t>(x) << 7) / 2, py = static_cast<int32_t>(static_cast<uint32_t>(y) << 6) / 2;
		a.x() = px + 0x40;
		a.y() = py + 0x20;
		a.to_x() = px + 0x40;
		a.to_y() = py + 0x20;
	}
	if (has(u, UnitType::army)) {
		const Unit top = civ3::find_unit(u.army_top_defender());
		if (top) top.animation().queued_kind() = kind_idle;
	}
	if (civ3::map::in_bounds(civ3::the_map(), u.previous_x(), u.previous_y())) {
		const Tile from = civ3::map::tile_at(u.previous_x(), u.previous_y());
		leave_tile(u, from);
		if (from.city_area() != -1) {
			const City city = area_city(from);
			if (city && is_enemy(city, u)) city.assign_citizens(0);
		}
		int32_t carried = civ3::scenario::unit_type(u.type()).capacity();
		if (has(u, UnitType::army) &&
		    players::count_wonders_with_small_flag(civ3::player(u.owner()), carries_one_more, City{0}) > 0)
			carried = carried + 1;
		if (carried > 0) {
			const IdList units = the_unit_list();
			for (int32_t id = 0; id <= units.last(); ++id) {
				const Unit in = find_unit(units, id);
				if (!in || in.container() != u.id()) continue;
				if (in.state() != sentry) civ3::units::set_state(in, fortify);
				civ3::units::move(in, x, y);
			}
		}
		const Unit holder = civ3::find_unit(u.container());
		if (u.container() != -1 && holder && (u.x() != holder.x() || u.y() != holder.y()))
			civ3::units::disembark(u, static_cast<int32_t>(none), static_cast<int32_t>(none));
		police(u, u.previous_x(), u.previous_y());
	}
	if (!civ3::map::in_bounds(civ3::the_map(), u.x(), u.y())) return;
	const Tile to = civ3::map::tile_at(u.x(), u.y());
	civ3::tile_units::enter(u, to);
	if (to.city_area() != -1) {
		const City city = area_city(to);
		if (city && is_enemy(city, u)) {
			const uint32_t n = static_cast<uint32_t>(civ3::map::neighbor_index(civ3::the_map(), int32_t{city.x()}, int32_t{city.y()}, u.x(), u.y(), static_cast<int32_t>(city_ring)));
			civ3::cities::stop_working_tile(city, static_cast<int32_t>(n));
			city.assign_citizens(0);
		}
	}
	police(u, u.x(), u.y());
	if (tile::has_colony(to)) {
		const MapBuilding colony{civ3::colonies().object(building_id(to)).as<MapBuilding>()};
		if (colony && u.owner() != colony.owner()) {
			civ3::players::count_aggression(civ3::player(u.owner()), static_cast<int32_t>(colony.owner()), static_cast<int32_t>(aggression_taken));
			if (colony.owner() == static_cast<uint32_t>(civ3::ui::screen_player().get())) {
				const Popup form(civ3::ui::get_popup_form());
				const auto resource = static_cast<int32_t>(to.get_resource());
				text_param(0, the_scenario().resources()[resource].name().ptr());
				gaddr<const char> key = nullptr;
				if (civ3::player(u.owner()).id() == 0) {
					text_param(1, tribe_name(u.barbarian_tribe()));
					key = ::source_literals::str_colony_barbs.ptr();
				} else {
					const Tile here = map::tile_at(u.x(), u.y());
					const auto landmass = static_cast<int16_t>(here.get_landmass());
					const City near = civ3::map::nearest_city(u.x(), u.y(), static_cast<int32_t>(colony.owner()), int32_t{landmass}, static_cast<int32_t>(none), static_cast<int32_t>(none), civ3::City::none());
					const gaddr<char> name = near ? near.name().ptr()
					                           : civ3::engine::text_buffer_check_ptr(civ3::the_text_buffer(), civ3::text_labels()[civ3::labels::no_city / 4].get());
					text_param(2, name);
					text_param(1, civ3::players::civ_noun(civ3::player(u.owner())));
					key = ::source_literals::str_colony_civ.ptr();
				}
				civ3::ui::popup_set_text_key(form, civ3::script_path().ptr(), key, static_cast<int32_t>(none), nullptr, popup_flags());
				civ3::ui::popup_show(form, 0, 0);
			}
			civ3::buildings::remove_colony(colony, true);
		}
	}
	// The airfield, the radar tower and the outpost of the tile at the
	// arguments' place.
	const Tile at = civ3::map::tile_at(x, y);
	if (at.has_airfield(0)) {
		const int32_t owner = building_owner(at);
		if (owner != u.owner()) {
			civ3::players::count_aggression(civ3::player(u.owner()), owner, static_cast<int32_t>(aggression_taken));
			const MapBuilding base = civ3::airbases().at_address<MapBuilding>(civ3::airbases().object(building_id(at)));
			if (base) {
				const auto j = civ3::the_scenario().worker_jobs()[airfield_job];
				if (players::has_tech(civ3::player(u.owner()), j.required_tech()))
					civ3::buildings::transfer_airbase(base, u.owner());
				else
					civ3::buildings::remove_airbase(base, true);
			}
		}
	}
	if (at.has_radar(0)) {
		const int32_t owner = building_owner(at);
		if (owner != u.owner()) {
			civ3::players::count_aggression(civ3::player(u.owner()), owner, static_cast<int32_t>(aggression_taken));
			civ3::map::remove_radar_tower(civ3::the_map(), x, y);
		}
	}
	if (at.has_outpost(0)) {
		const int32_t owner = building_owner(at);
		if (owner != u.owner()) {
			civ3::players::count_aggression(civ3::player(u.owner()), owner, static_cast<int32_t>(aggression_taken));
			civ3::map::remove_outpost(civ3::the_map(), x, y);
		}
	}
	if (civ3::map::tile_at(u.x(), u.y()).has_camp(0) && u.owner() != 0) {
		civ3::players::capture_camp(civ3::player(u.owner()), u.x(), u.y());
		if (civ3::player(u.owner()).difficulty() <= camp_upgrade_difficulty)
			civ3::palaces::earn_upgrade(civ3::the_palaces()[u.owner()], palace_camp);
		if (civ3::ui::screen_player().get() == u.owner() && a.holds_art()) {
			a.queued_kind() = kind_9;
			a.direction() = a.unknown_20();
		}
	}
	if (civ3::map::tile_at(u.x(), u.y()).has_goody_hut(0) && u.owner() != 0)
		civ3::players::take_goody_hut(civ3::player(u.owner()), u.x(), u.y(), u);
	// A flag brought to its owner's capital.
	const uint32_t flags = the_game().flags();
	if (u.captive_race() != -1 && flags & capture_the_flag) {
		const City city = map::city_at(u.x(), u.y());
		if (city && city.id() == civ3::player(u.owner()).capital()) {
			// The flag records push owner and coordinates as dwords (0x005bdf05, 0x005be1f8).
			civ3::replay::add(civ3::the_replay(), static_cast<uint8_t>(replay_flag), u.owner(), u.x(), u.y(), nullptr, 0);
			if (u.owner() == civ3::ui::screen_player().get()) {
				const Popup form(civ3::ui::get_popup_form());
				text_param(0, civ3::players::leader_name(civ3::player(flag_player(u))));
				civ3::ui::popup_form_set_text(form, civ3::script_path().ptr(), ::source_literals::str_we_capture_flag.ptr(), static_cast<int32_t>(none), nullptr, popup_flags(), nullptr);
				civ3::ui::popup_show(form, 0, 0);
			} else if (flag_player(u) == civ3::ui::screen_player().get() && !civ3::the_scenario().game_setup().capture_any_flag()) {
				const Popup form(civ3::ui::get_popup_form());
				text_param(0, civ3::players::leader_name(civ3::player(u.owner())));
				civ3::ui::popup_form_set_text(form, civ3::script_path().ptr(), ::source_literals::str_they_capture_flag.ptr(), static_cast<int32_t>(none), nullptr, popup_flags(), nullptr);
				civ3::ui::popup_show(form, 0, 0);
			}
			flag_home(u);
		}
	}
	// A flag brought to a victory location.
	if (u.captive_race() != -1 && the_game().flags() & return_the_flag) {
		const IdList places = civ3::victory_locations();
		for (int32_t k = 0; k <= places.last(); ++k) {
			const MapBuilding place(places.object(k).as<MapBuilding>());
			if (!place || u.x() != int32_t{place.x()} ||
			    u.y() != int32_t{place.y()})
				continue;
			civ3::replay::add(civ3::the_replay(), static_cast<uint8_t>(replay_flag), u.owner(), u.x(), u.y(), nullptr, 0);
			if (u.owner() == civ3::ui::screen_player().get()) {
				const Popup form(civ3::ui::get_popup_form());
				text_param(0, type_name(u.captive_type()));
				form.set_script_text(civ3::script_path().ptr(), ::source_literals::str_we_returned_flag.ptr(), none, 0, popup_flags(), 0);
				civ3::ui::popup_show(form, 0, 0);
			} else if (flag_player(u) == civ3::ui::screen_player().get()) {
				const Popup form(civ3::ui::get_popup_form());
				text_param(0, civ3::players::leader_name(civ3::player(u.owner())));
				text_param(1, type_name(u.captive_type()));
				form.set_script_text(civ3::script_path().ptr(), ::source_literals::str_they_returned_flag.ptr(), none, 0, popup_flags(), 0);
				civ3::ui::popup_show(form, 0, 0);
			}
			flag_home(u);
			break;
		}
	}
	civ3::units::update_sight(u, false, true, true);
}

// The step's offsets are locals near the top of the frame (the original's
// are 4 lower), and the calls below the original's frame. The argument slot
// of `fast` and of
// `no_ask` hold, once read, the caps lock key's state and whether the step
// animates, which nothing reads after the original.
int32_t step(Unit u, int32_t direction, bool fast, uint32_t unused, bool no_ask) {
	(void)unused;
	civ3::storage_t<int32_t> dx_storage{};
	const civ3::Local<int32_t> dx = civ3::local_view<int32_t>(dx_storage);
	civ3::storage_t<int32_t> dy_storage{};
	const civ3::Local<int32_t> dy = civ3::local_view<int32_t>(dy_storage);
	if (fast && !the_game().ai_patrol()) return 0;
	if (civ3::net::is_multiplayer() && u.unknown_22c() != 0) return 10;
	if (type_or_army_has(u, UnitType::immobile) || direction == 0) return 1;
	const int32_t x = u.x(), y = u.y();
	const Map map = the_map();
	map::neighbor_offset(direction, dx.ptr(), dy.ptr());
	const int32_t nx = map::wrap_x(map, dx.get() + x);
	const int32_t ny = map::wrap_y(map, dy.get() + y);
	bool moved = false;
	if (!civ3::map::in_bounds(civ3::the_map(), nx, ny)) return 1;
	const Tile to = civ3::map::tile_at(nx, ny);
	to.get_landmass();
	const int32_t occupier = map::occupier_at(nx, ny, u.owner(), false);
	const int32_t holder = map::holder_at(nx, ny, u.owner(), false);
	const City city = map::city_at(nx, ny);
	const bool from_water = (civ3::map::tile_at(x, y).is_water() != 0);
	const bool to_water = (civ3::map::tile_at(nx, ny).is_water() != 0);
	const int32_t cls = civ3::scenario::unit_type(u.type()).unit_class();
	Unit transport{0};
	if (!to_water) {
		if (!city && cls == UnitType::sea)
			return civ3::units::disembark_passengers(u, nx, ny);
	} else if (cls == UnitType::land) {
		transport = select_transport(u, nx, ny, !civ3::net::is_multiplayer() && !no_ask);
		if (!transport) return 1;
	}
	// Whether a player's units are allies of the unit's owner by the
	// scenario's alliances.
	const auto allied = [&](int32_t p) {
		const biq::GameSetup setup = civ3::the_scenario().game_setup();
		const auto alliance = [&](int32_t q) {
			return biq::game_setup::civ_alliance(setup, civ3::player(q).race());
		};
		if (!alliance(u.owner())) return false;
		const int32_t theirs = civ3::player(p).race();
		const int32_t ours = alliance(u.owner());
		return biq::game_setup::civ_alliance(setup, theirs) == ours;
	};
	bool attacked = false;
	bool walk = true;
	if (occupier != -1 && occupier != u.owner()) {
		if (allied(occupier)) return 10;
		const auto r = static_cast<int32_t>(
			static_cast<uint32_t>(civ3::units::attack(u, nx, ny, holder, direction)));
		attacked = true;
		if (civ3::net::is_multiplayer()) moved = true;
		if (r == 3) {
			u.moves_used() = u.moves_used() + civ3::the_scenario().rules().road_movement_rate();
			walk = false;
		} else if (r != 2) {
			return moved ? 0 : 1;
		}
	} else if (holder != -1 && holder != u.owner()) {
		if (allied(holder)) return 10;
		const auto territory = static_cast<uint8_t>(to.get_territory());
		civ3::units::may_declare_war(u, holder, (static_cast<uint8_t>(int32_t{territory} == holder) != 0));
	}
	if (walk) {
		if (from_water == to_water)
			fighter::apply_zone_of_control(the_fighter(), u, x, y, nx, ny);
		int32_t cost = trade_net::movement_cost(civ3::the_trade_net(), x, y, nx, ny, u, u.owner(), step_cost_flags, direction, gaddr<PathStep>(nullptr));
		const bool free = cost == 0;
		if (cost == -1) {
			if (can_move_to_adjacent_tile(u, direction, false) != 0) return 1;
			cost = max_move_points(u);
		}
		const int32_t road = civ3::the_scenario().rules().road_movement_rate();
		if (attacked && cost <= road) cost = road;
		if (fast && cost == 0) cost = 1;
		moved = true;
		u.moves_used() = u.moves_used() + cost;
		if (from_water && !to_water && cls == UnitType::land) u.moves_used() = max_move_points(u);
		// Whether the screen player watches the step, and follows the unit,
		// by the game's preferences for its class: of its own units moved
		// by hand or not, of its enemies' and of the others'.
		const int32_t screen = civ3::ui::screen_player().get();
		bool animate = false;
		uint32_t follow = static_cast<uint32_t>(holder) & ~0xffu;
		if (is_visible_to(u, screen, 1)) {
			const Game game = the_game();
			if (civ3::net::is_multiplayer()) game.debug_bits() = game.debug_bits() & ~network_cleared;
			const bool watched = (game.debug_bits() & reveal_all) == reveal_all ||
			                     players::sees_tile(civ3::player(screen), u.x(), u.y()) ||
			                     static_cast<uint8_t>(civ3::units::owner_on_military_map_of(u, screen)) ||
			                     sees(screen, nx, ny);
			if (watched) {
				const auto prefs = [&] {
					return civ3::game::preferences_for(civ3::the_game(), civ3::scenario::unit_type(u.type()).unit_class());
				};
				uint32_t animate_bit, follow_bit;
				if (u.owner() == civ3::ui::screen_player().get()) {
					const bool by_hand = u.state() == no_orders && !fast;
					animate_bit = by_hand ? 8 : 9;
					follow_bit = by_hand ? 4 : 5;
				} else if (static_cast<uint8_t>(
							   static_cast<uint32_t>(civ3::players::is_enemy_unit(civ3::player(civ3::ui::screen_player().get()), u)))) {
					animate_bit = 0x18;
					follow_bit = 7;
				} else {
					animate_bit = 0x17;
					follow_bit = 6;
				}
				animate = (prefs() >> animate_bit & 1) != 0;
				follow |= prefs() >> follow_bit & 1;
			}
		}
		const bool caps = platform::input::is_key_toggled(vk_capital);
		const bool shift = platform::input::is_key_down(vk_shift);
		if (shift != caps) follow &= ~0xffu;
		if (u.group_move()) {
			const biq::IntVector ids = u.escorters().ids();
			for (uint32_t k = 0; k < civ3::int_vector::size(ids); ++k) {
				if (u.escorters().first()[k] != -1) {
					animate = false;
					break;
				}
			}
		}
		if (animate) {
			const Animation a = u.animation();
			a.queued_kind() = kind_none;
			a.unknown_186() = 1;
			if (!free && !civ3::net::is_multiplayer() &&
			    civ3::ui::main_screen_show_tile(civ3::the_main_screen(), x, y))
				civ3::ui::animator_run(civ3::the_animator());
			if (sees(civ3::ui::screen_player().get(), nx, ny)) {
				if (!sees(civ3::ui::screen_player().get(), x, y)) u.unknown_24f() = 1;
			} else if (sees(civ3::ui::screen_player().get(), x, y)) {
				u.unknown_250() = 1;
			}
			u.unknown_1dc() = 1;
			civ3::ui::animator_collect_units(civ3::the_animator());
			if (!free) {
				if (!civ3::net::is_multiplayer())
					units::animate_move(u, x, y, direction, (follow & 0xff) != 0, false);
				else
					mp::queue_move(u.id(), x, y, direction, static_cast<uint8_t>(follow), platform::timer::milliseconds());
			}
			u.unknown_1dc() = 0;
			u.unknown_24f() = 0;
			u.unknown_250() = 0;
			a.unknown_186() = 0;
			a.queued_kind() = kind_idle;
		}
		const City taken = map::city_at(nx, ny);
		if (taken && int32_t{taken.owner()} != u.owner() &&
		    players::capture_city(civ3::player(u.owner()), taken, u, true, false))
			return 0;
		civ3::units::move(u, nx, ny);
		if (animate) {
			const bool own = civ3::game::player_is_human(civ3::player(u.owner()).id());
			bool run = false;
			if (own || free) {
				if (u.owner() == civ3::ui::screen_player().get() && free && u.state() != Unit::go_to && own && !u.automated()) {
					if (!civ3::net::is_multiplayer())
						civ3::ui::main_screen_show_tile(civ3::the_main_screen(), u.x(), u.y());
					civ3::the_animator().animating() = 1;
					run = true;
				}
			} else {
				const int32_t left = max_move_points(u) - u.moves_used();
				bool start = left <= 0;
				if (!start) {
					if (civ3::tile::has_units(civ3::map::tile_at(nx, ny))) {
						start = true;
					} else if (!sees(civ3::ui::screen_player().get(), nx, ny)) {
						const Game game = the_game();
						if (civ3::net::is_multiplayer()) game.debug_bits() = game.debug_bits() & ~network_cleared;
						start = (game.debug_bits() & reveal_all) != reveal_all;
					}
				}
				if (start) {
					civ3::the_animator().animating() = 1;
					civ3::ui::animator_collect_units(civ3::the_animator());
					run = true;
				}
			}
			if (run) {
				civ3::ui::animator_run(civ3::the_animator());
				civ3::the_animator().animating() = 0;
			}
		}
		u.ai_pillage(nx, ny);
		if (can_perform_command(u, command_redraw) &&
		    civ3::ui::main_screen_unit_on_screen(civ3::the_main_screen(), u, 0, 0))
			civ3::the_animator().map_redraw() = 1;
	}
	if (transport) {
		u.container() = transport.id();
		civ3::units::set_state(u, fortify);
		if (type_has(transport.type(), UnitType::army)) civ3::units::load_into_army(transport, u);
	}
	return moved ? 0 : 1;
}

} // namespace civ3::units

namespace {

// The hit points left, from 0 to 9999, by which an escorter's attack is
// weighed.
int32_t hp_left(const Unit& u) {
	const int32_t left = civ3::units::max_hit_points(u) - u.damage();
	return left < 0 ? 0 : left > most_points ? most_points : left;
}
// Whether an escorter on the unit's tile goes first: its attack by its hit
// points above the unit's, with moves left (more than none, or more than
// 9999 unclamped).
bool goes_first(const Unit& v, const Unit& u) {
	if (v.x() != u.x() || v.y() != u.y()) return false;
	const int32_t mine = hp_left(v), theirs = hp_left(u);
	const auto ours = static_cast<int32_t>(static_cast<uint32_t>(civ3::units::attack_strength(u)) * static_cast<uint32_t>(theirs));
	const auto its = static_cast<int32_t>(static_cast<uint32_t>(civ3::units::attack_strength(v)) * static_cast<uint32_t>(mine));
	if (its <= ours) return false;
	const int32_t left = civ3::units::max_move_points(v) - v.moves_used();
	return left >= 0 && (left > most_points || left > 0);
}

} // namespace

namespace civ3::units {

// The frame: what unit_holders_at finds of the tile, 0x14 below the entry
// esp, and the escorters' walk's cursor 0x18.
int32_t escorted_step(Unit u, int32_t direction, bool fast) {
	civ3::storage_t<int32_t> cursor_storage{};
	const civ3::Local<int32_t> cursor = civ3::local_view<int32_t>(cursor_storage);
	civ3::storage_t<TileHolders> found_storage{};
	const TileHolders found = civ3::local_view<TileHolders>(found_storage);
	if (fast && !the_game().ai_patrol()) return 0;
	if (!civ3::net::is_multiplayer() && u.owner() == civ3::ui::screen_player().get()) {
		const int32_t r = can_move_to_adjacent_tile(u, direction, false);
		if (r == 9) {
			civ3::units::holders_toward(u, direction, found.ptr());
			if (!confirm_war(u, found.holder(), true)) return 1;
		} else if (r != 0) {
			return 1;
		}
	}
	if (!u.group_move()) {
		const IdList units = the_unit_list();
		for (auto id = civ3::units::next_escorter(u, cursor.ptr(), true); id != -1;
		     id = civ3::units::next_escorter(u, cursor.ptr(), false)) {
			const Unit v = find_unit(units, id);
			if (!v || !goes_first(v, u)) continue;
			if (step(v, direction, fast, 0, false) != 0) return 1;
			return step(u, direction, fast, 0, false);
		}
	}
	return step(u, direction, fast, 0, false);
}

// The frame: what unit_holders_at finds of (x, y), 0x14 below the entry
// esp, and the escorters' walk's cursor 0x18. The city's teleport is asked
// of the unit, not of the escorter.
int32_t escorted_teleport(Unit u, int32_t x, int32_t y, Unit telepad) {
	civ3::storage_t<int32_t> cursor_storage{};
	const civ3::Local<int32_t> cursor = civ3::local_view<int32_t>(cursor_storage);
	civ3::storage_t<TileHolders> found_storage{};
	const TileHolders found = civ3::local_view<TileHolders>(found_storage);
	const City city = map::city_at(x, y);
	if (!civ3::net::is_multiplayer() && u.owner() == civ3::ui::screen_player().get()) {
		const int32_t r = can_teleport_to(u, x, y);
		if (r == 9) {
			holders_at(u, found.ptr(), x, y);
			if (!confirm_war(u, found.holder(), true)) return 1;
		} else if (r != 0) {
			return 1;
		}
	}
	if (!u.group_move()) {
		const IdList units = the_unit_list();
		for (auto id = civ3::units::next_escorter(u, cursor.ptr(), true); id != -1;
		     id = civ3::units::next_escorter(u, cursor.ptr(), false)) {
			const Unit v = find_unit(units, id);
			if (!v || !goes_first(v, u)) continue;
			if (!(city && cities::can_teleport(city, u)) &&
			    !(telepad && can_carry_by_telepad(telepad, v)))
				continue;
			if (teleport(v, x, y, telepad) != 0) return 1;
			return teleport(u, x, y, telepad);
		}
	}
	return teleport(u, x, y, telepad);
}

// As the step's, where the teleport's differ: none onto water, no attack
// (onto another's units it counts as having attacked), the zone of control
// only from land, all its moves spent, the screen's start of a battle
// without a move's animation, and its turn done after. The calls are
// 0x30 deep, 0x34 from the war's declaration to the city's look-up.
int32_t teleport(Unit u, int32_t x, int32_t y, Unit telepad) {
	if (civ3::net::is_multiplayer() && u.unknown_22c() != 0) return 10;
	if (type_or_army_has(u, UnitType::immobile)) return 1;
	bool moved = false;
	const int32_t from_x = u.x(), from_y = u.y();
	const City to_city = map::city_at(x, y);
	if (!civ3::map::in_bounds(civ3::the_map(), x, y)) return 1;
	if (telepad ? !can_carry_by_telepad(telepad, u)
	            : !to_city || !cities::can_teleport(to_city, u))
		return 1;
	civ3::map::tile_at(x, y).get_landmass();
	const int32_t occupier = map::occupier_at(x, y, u.owner(), false);
	const int32_t holder = map::holder_at(x, y, u.owner(), false);
	const City city = map::city_at(x, y);
	const bool from_water = (civ3::map::tile_at(from_x, from_y).is_water() != 0);
	if ((civ3::map::tile_at(x, y).is_water() != 0)) return 1;
	const int32_t cls = civ3::scenario::unit_type(u.type()).unit_class();
	if (!city && cls == UnitType::sea)
		return civ3::units::disembark_passengers(u, x, y);
	if (occupier != -1 && occupier != u.owner()) {
		u.status() |= has_attacked;
		civ3::net::is_multiplayer();
	} else if (holder != -1 && holder != u.owner()) {
		const auto territory = static_cast<uint8_t>(civ3::map::tile_at(x, y).get_territory());
		civ3::units::may_declare_war(u, holder, (static_cast<uint8_t>(int32_t{territory} == holder) != 0));
	}
	if (!from_water) fighter::apply_zone_of_control(the_fighter(), u, from_x, from_y, x, y);
	u.moves_used() = u.moves_used() + max_move_points(u);
	moved = true;
	if (from_water && civ3::scenario::unit_type(u.type()).unit_class() == UnitType::land) u.moves_used() = max_move_points(u);
	// Whether the screen player watches it, by the game's preferences for
	// its class: of its own units with no orders or not, of its enemies'
	// and of the others'. The original asks the preferences once more, for
	// the step's following of a unit, and drops the answer.
	bool animate = false;
	if (is_visible_to(u, civ3::ui::screen_player().get(), 1)) {
		const int32_t screen = civ3::ui::screen_player().get();
		const Game game = the_game();
		if (civ3::net::is_multiplayer()) game.debug_bits() = game.debug_bits() & ~network_cleared;
		const bool watched = (game.debug_bits() & reveal_all) == reveal_all ||
		                     players::sees_tile(civ3::player(screen), u.x(), u.y()) ||
		                     static_cast<uint8_t>(civ3::units::owner_on_military_map_of(u, screen)) ||
		                     sees(civ3::ui::screen_player().get(), x, y);
		if (watched) {
			const auto prefs = [&] {
				return civ3::game::preferences_for(civ3::the_game(), civ3::scenario::unit_type(u.type()).unit_class());
			};
			uint32_t bit;
			if (u.owner() == civ3::ui::screen_player().get())
				bit = u.state() == no_orders ? 8 : 9;
			else
				bit = civ3::players::is_enemy_unit(civ3::player(civ3::ui::screen_player().get()), u)
				          ? 0x18
				          : 0x17;
			animate = (prefs() >> bit & 1) != 0;
			prefs();
		}
	}
	// The original asks for both keys again and drops the answers; asking
	// whether Shift is held still takes in the host's events.
	platform::input::is_key_toggled(vk_capital);
	platform::input::is_key_down(vk_shift);
	if (u.group_move()) {
		const biq::IntVector ids = u.escorters().ids();
		for (uint32_t k = 0; k < civ3::int_vector::size(ids); ++k) {
			if (u.escorters().first()[k] != -1) {
				animate = false;
				break;
			}
		}
	}
	if (animate) {
		const Animation a = u.animation();
		a.queued_kind() = kind_none;
		a.unknown_186() = 1;
		if (sees(civ3::ui::screen_player().get(), x, y)) {
			if (!sees(civ3::ui::screen_player().get(), from_x, from_y)) u.unknown_24f() = 1;
		} else if (sees(civ3::ui::screen_player().get(), from_x, from_y)) {
			u.unknown_250() = 1;
		}
		u.unknown_1dc() = 1;
		civ3::ui::animator_collect_units(civ3::the_animator());
		u.unknown_1dc() = 0;
		u.unknown_24f() = 0;
		u.unknown_250() = 0;
		a.unknown_186() = 0;
		a.queued_kind() = kind_idle;
	}
	const City taken = map::city_at(x, y);
	if (taken && int32_t{taken.owner()} != u.owner() &&
	    players::capture_city(civ3::player(u.owner()), taken, u, true, false))
		return 0;
	civ3::units::move(u, x, y);
	if (animate && u.owner() == civ3::ui::screen_player().get() && u.state() != Unit::go_to && civ3::game::player_is_human(civ3::player(u.owner()).id()) && !u.automated()) {
		if (!civ3::net::is_multiplayer())
			civ3::ui::main_screen_show_tile(civ3::the_main_screen(), u.x(), u.y());
		civ3::the_animator().animating() = 1;
		civ3::ui::animator_run(civ3::the_animator());
		civ3::the_animator().animating() = 0;
	}
	if (can_perform_command(u, command_redraw) &&
	    civ3::ui::main_screen_unit_on_screen(civ3::the_main_screen(), u, 0, 0))
		civ3::the_animator().map_redraw() = 1;
	civ3::units::set_state(u, turn_done);
	if (telepad) {
		const int32_t worn = telepad.damage() + 1;
		telepad.damage() = worn < 0 ? 0 : worn;
	} else if (to_city) {
		cities::count_teleport(to_city, u);
	}
	return moved ? 0 : 1;
}

} // namespace civ3::units

