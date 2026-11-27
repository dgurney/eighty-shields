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
#include "civ3/engine/native/snippets.h"
#include "civ3/engine/native/text_fields.h"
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
using rc::Cpu;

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
constexpr uint32_t vk_capital = 0x14, vk_shift = 0x10;
// The status bit of a unit that has attacked this turn.
constexpr uint32_t has_attacked = 4;
// The city's virtual method that its moves ask after its tiles change
// [what: not known].
// The unit's virtual method at a step's end: its AI's pillage of the tile
// (Unit::ai_pillage_at).
// The worker job (TFRM) whose tech lets a unit take an enemy's airfield.
constexpr uint32_t airfield_job = 9;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t plus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) + u32(b)); }
int32_t minus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) - u32(b)); }
uint32_t bit(int32_t id) { return 1u << (u32(id) & 31); }

UnitType type_of(const Cpu& c, int32_t type) {
	return civ3::the_scenario(c).unit_types()[u32(type)];
}
Player player_of(const Cpu& c, int32_t p) { return civ3::player(c, u32(p)); }

int32_t screen_player(const Cpu& c) { return civ3::the_main_screen(c).screen_player(); }
bool human(const Cpu& c, int32_t p) {
	return (civ3::the_game(c).human_players() & bit(civ3::player(c, p).id())) != 0;
}
bool at_war(const Cpu& c, int32_t p, int32_t other) {
	return civ3::player(c, u32(p)).at_war()[u32(other)] != 0;
}
bool multiplayer(Cpu& c, uint32_t depth) { return static_cast<uint8_t>(civ3::direct_at<civ3::net::is_multiplayer>(c,
	depth)) != 0; }

Unit unit_by_id(const Cpu& c, int32_t id) { return civ3::find_unit(civ3::the_unit_list(c), id); }

// The tile's index, as the original inlines tile_at's: unchecked.
int32_t tile_index(const Map& map, int32_t x, int32_t y) {
	return static_cast<int32_t>((u32(map.width() >> 1) * u32(y) + ((u32(x) & 0xFFFF) >> 1)) & 0xFFFF);
}
Tile tile_there(Cpu& c, uint32_t depth, int32_t x, int32_t y) {
	const Map map = civ3::the_map(c);
	return civ3::direct_at<civ3::map::tile>(c, depth, map, tile_index(map, x, y));
}
bool in_bounds(Cpu& c, uint32_t depth, int32_t x, int32_t y) {
	return civ3::direct_at<civ3::map::in_bounds>(c, depth, civ3::the_map(c), x, y);
}
bool is_water(Cpu& c, uint32_t depth, const Tile& t) {
	return static_cast<uint8_t>(t.is_water_at(c, depth)) != 0;
}
int32_t building_owner(Cpu& c, uint32_t depth, const Tile& t) {
	return static_cast<int32_t>(t.building_owner_at(c, depth));
}
int16_t building_id(Cpu& c, uint32_t depth, const Tile& t) {
	return static_cast<int16_t>(t.get_building_at(c, depth));
}

// Whether a player sees (x, y) now, by the tile's bits of its units', its
// buildings', its territory's and its air reconnaissance's sight.
bool sees(Cpu& c, uint32_t depth, int32_t player, int32_t x, int32_t y) {
	const Tile t = civ3::direct_at<civ3::map::tile_at>(c, depth, x, y);
	const uint32_t id = u32(civ3::player(c, player).id());
	return ((t.visible()[0] | t.visible()[1] | t.visible()[2] | t.visible_by_recon()) & bit(static_cast<int32_t>(id))) != 0;
}

bool type_has(Cpu& c, uint32_t depth, int32_t type, uint32_t ability) {
	return civ3::direct_at<civ3::biq::unit_type::has_ability>(c, depth, type_of(c, type), static_cast<int32_t>(ability));
}
// What the original inlines of has_ability for every ability: the unit's
// type's, or the type of its army's units.
bool type_or_army_has(Cpu& c, uint32_t depth, const Unit& u, uint32_t ability) {
	const int32_t of_army = civ3::direct_at<civ3::units::army_type>(c, depth, u);
	if (type_has(c, depth, u.type(), ability)) return true;
	return of_army != no_type && type_has(c, depth, of_army, ability);
}
bool has(Cpu& c, uint32_t depth, const Unit& u, uint32_t ability) {
	return civ3::direct_at<civ3::units::has_ability>(c, depth, u, static_cast<int32_t>(ability));
}
int32_t inlined_moves_left(Cpu& c, uint32_t depth, const Unit& u) {
	const int32_t left = minus(civ3::direct_at<civ3::units::max_move_points>(c, depth, u), u.moves_used());
	return left < 0 ? 0 : left > most_points ? most_points : left;
}

void text_param(Cpu& c, uint32_t depth, uint32_t index, civ3::gaddr<char> text) {
	civ3::direct_at<civ3::engine::text_param_string>(c, depth, index, text, static_cast<int32_t>(none),
		static_cast<int32_t>(none));
}
uint32_t popup_flags(Cpu& c, uint32_t depth) { return multiplayer(c, depth) ? civ3::Popup::not_now : 0u; }

// The barbarians' tribe names (the first RACE record's city names, 0x18
// bytes each), and a unit type's name.
civ3::gaddr<char> tribe_name(const Cpu& c, int32_t tribe) {
	return civ3::the_scenario(c).civilizations()[0].city_names()[u32(tribe)].text().ptr();
}
civ3::gaddr<char> type_name(const Cpu& c, int32_t type) { return type_of(c, type).name().ptr(); }

// The player whose civilization a unit's flag belongs to (its captive's
// race), or -1.
int32_t flag_player(Cpu& c, const Unit& u) {
	if (u.captive_race() == -1) return -1;
	const civ3::biq::Civilization race = civ3::the_scenario(c).civilizations()[u32(int32_t{u.captive_race()})];
	return static_cast<int8_t>(civ3::direct<civ3::biq::civilization::player>(c, race));
}

// The treasury of player p, at its fields' players_ globals, anew.
void set_gold(Cpu& c, int32_t p, int32_t total) {
	civ3::players::split_treasury(c, 0, civ3::player(c, p).gold_key(),
	                              civ3::player(c, p).gold_rest(), total);
}

// The flag's reward to the unit's owner and its end: the game's gold and
// score for a flag (Game's gold_for_capture and unknown_340[10]), and the flag
// unit back at its civilization's capital where the setup's rule asks it.
void flag_home(Cpu& c, const Unit& u) {
	const Game game = civ3::the_game(c);
	const int32_t owner = u.owner();
	set_gold(c, owner,
	         plus(plus(civ3::player(c, owner).gold_rest(),
	                   civ3::player(c, owner).gold_key()),
	              game.gold_for_capture()));
	const int32_t score = game.unknown_340()[10];
	civ3::player(c, u.owner()).victory_points()[0] += score;
	player_of(c, u.owner()).victory_points()[3] += score;
	if (civ3::the_scenario(c).game_setup().respawn_flag_units() == 1) {
		const int16_t type = u.captive_type();
		civ3::direct<civ3::players::spawn_at_capital>(c, player_of(c, flag_player(c, u)),
			int32_t{type});
	}
	u.captive_race() = -1;
	u.captive_type() = -1;
}

// The unit taken off its tile's list of units (the tile list's slots, by
// the tile's `unit`), its slot freed; a unit not in the list empties it.
void leave_tile(Cpu& c, const Unit& u, const Tile& t) {
	const TileUnits list = civ3::the_tile_units(c);
	const int32_t id = u.id();
	const auto first = static_cast<int32_t>(t.get_unit(c));
	if (!list.slots().get() || first == -1 || first > list.last()) {
		t.unit() = -1;
		return;
	}
	int32_t at = first, before = -1;
	while (list.slots()[u32(at)].unit() != id) {
		before = at;
		at = list.slots()[u32(at)].next();
		if (at == -1) {
			t.unit() = -1;
			return;
		}
	}
	if (before == -1)
		t.unit() = list.slots()[u32(at)].next();
	else
		list.slots()[u32(before)].next() = list.slots()[u32(at)].next();
	list.slots()[u32(at)].next() = list.free_head();
	list.free_head() = at;
	list.free_count() += 1;
}

// The city whose area a tile is in, or none.
City area_city(const Cpu& c, const Tile& t) {
	return {c, civ3::the_city_list(c).object(t.city_area()).as<City>()};
}
bool is_enemy(Cpu& c, const City& city, const Unit& u) {
	return static_cast<uint8_t>(
		       static_cast<uint32_t>(civ3::direct<civ3::players::is_enemy_unit>(c, player_of(c, city.owner()),
				u))) != 0;
}

// What a military unit's arrival or departure changes in the city on the
// tile (x, y), under a government whose military police count
// (Government+0x1ac): its happiness.
void police(Cpu& c, const Unit& u, int32_t x, int32_t y) {
	if (civ3::direct<civ3::units::attack_strength>(c, u) <= 0 && civ3::direct<civ3::units::defence_strength>(c, u) <= 0)
		return;
	const int32_t government = civ3::player(c, u.owner()).government();
	const auto g = civ3::the_scenario(c).governments()[u32(government)];
	if (g.military_police_limit() <= 0) return;
	const City city = civ3::direct<civ3::map::city_at>(c, x, y);
	if (!city) return;
	civ3::direct<civ3::cities::recompute_happiness>(c, city);
	city.assign_citizens(c, 0);
}

// The popup's destructor as confirm_war inlines it: its choices' members'
// and its text's list's arena part's inlined.
void destruct_popup(Cpu& c, uint32_t depth, civ3::GamePopup popup) {
	using civ3::ui::Inline;
	constexpr civ3::ui::GamePopupInlines inlines{Inline::once, Inline::once, Inline::none, Inline::none, Inline::none};
	civ3::ui::destruct_game_popup<inlines>(c, depth, popup);
}

} // namespace

namespace civ3::units {

// The escortees' chain is walked to its end, and the group's units from
// there, by the escorters' walk, whose index is the local the original
// keeps below its frame's top.
void set_state(rc::Cpu& c, Unit u, int32_t state) {
	constexpr uint32_t depth = 4;
	civ3::storage_t<int32_t> at_storage{};
	const civ3::Local<int32_t> at = civ3::local_view<int32_t>(at_storage);
	if (u.state() == state) return;
	// The moves left are asked twice, as the original asks them.
	if (!multiplayer(c, depth) && state != no_orders && inlined_moves_left(c, depth, u) <= 0 && u.container() == -1 &&
	    state != Unit::auto_bombard && state != Unit::auto_air_bombard && state != Unit::auto_precision_strike && inlined_moves_left(c, depth, u) <= 0) {
		u.state() = turn_done;
		return;
	}
	u.goto_x() = -1;
	u.goto_y() = -1;
	u.path_length() = 0;
	if (state == no_orders) {
		if (u.state() == Unit::go_to && u.owner() == screen_player(c)) {
			if (u.group_move()) {
				Unit top = u;
				while (top.escortee() != -1) top = unit_by_id(c, top.escortee());
				while (top) {
					const auto next = static_cast<int32_t>(
						static_cast<uint32_t>(civ3::direct_at<civ3::units::escorters_next>(c, depth,
							top.escorters(), at.ptr(), true)));
					if (multiplayer(c, depth))
						direct_at<net::send_leave_group>(c, depth, the_mp_object(c), top.id());
					else
						civ3::direct_at<civ3::units::leave_group>(c, depth, top);
					top = next == -1 ? Unit{c, 0} : unit_by_id(c, next);
				}
			}
			civ3::the_animator(c).animating() = 1;
			if (!multiplayer(c, depth))
				civ3::direct_at<civ3::ui::main_screen_show_tile>(c, depth,
					civ3::the_main_screen(c), u.x(), u.y());
			civ3::direct_at<civ3::ui::animator_run>(c, depth, civ3::the_animator(c));
			civ3::the_animator(c).animating() = 0;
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
uint8_t pop_next_move(rc::Cpu& c, Unit u) {
	constexpr uint32_t depth = 8;
	civ3::storage_t<int32_t> dx_storage{};
	const civ3::Local<int32_t> dx = civ3::local_view<int32_t>(dx_storage);
	civ3::storage_t<int32_t> dy_storage{};
	const civ3::Local<int32_t> dy = civ3::local_view<int32_t>(dy_storage);
	if (u.path_length() <= 0) return 0;
	const int32_t direction = u.path()[u32(minus(u.path_length(), 1))];
	if (human(c, u.owner())) {
		const Map map = the_map(c);
		direct_at<map::neighbor_offset>(c, depth, direction, dx.ptr(), dy.ptr());
		const int32_t to_y = direct_at<map::wrap_y>(c, depth, map, plus(u.y(), dy.get()));
		const int32_t to_x = direct_at<map::wrap_x>(c, depth, map, plus(u.x(), dx.get()));
		if (direct_at<trade_net::movement_cost>(c, depth, civ3::the_trade_net(c), u.x(), u.y(), to_x, to_y, u,
		                                        u.owner(), path_cost_flags, direction, gaddr<PathStep>(nullptr)) == -1)
			return 0;
	}
	direct_at<map::neighbor_offset>(c, depth, direction, dx.ptr(), dy.ptr());
	u.path_length() = minus(u.path_length(), 1);
	return static_cast<uint8_t>(u.path()[u32(u.path_length().get())]);
}

void may_declare_war(rc::Cpu& c, Unit u, int32_t player, bool in_territory) {
	if (player <= 0 || player == u.owner()) return;
	if (!type_or_army_has(c, 0, u, UnitType::hidden_nationality)) {
		if (!multiplayer(c, 0) || !human(c, u.owner()))
			direct<players::declare_war>(c, player_of(c, u.owner()), player, 0);
		if (in_territory) {
			for (int32_t p = 1; p < int32_t{Player::count}; ++p) {
				if (p == u.owner() || p == player) continue;
				if (!(the_game(c).player_bits() & bit(player_of(c, p).id()))) continue;
				const uint32_t treaty = player_of(c, player).treaties()[u32(p)];
				if (treaty & 4 || treaty & 1)
					direct<players::declare_war>(c, player_of(c, p), u.owner(), plus(player, 2));
			}
		}
	}
	player_of(c, player).relations()[u32(u.owner())][Player::incidents] += 1;
}

// The popup is on the original's stack, at the top of its frame.
bool confirm_war(rc::Cpu& c, Unit u, int32_t player, bool tell) {
	// The calls are below the frame and its saved registers, with ebp's
	// too while the popup is set up and shown.
	constexpr uint32_t depth = 0x26c8, showing = 0x26cc;
	civ3::storage_t<civ3::GamePopup> popup_storage{};
	const civ3::GamePopup popup = civ3::local_view<civ3::GamePopup>(popup_storage);
	const int32_t owner = u.owner();
	if (player_of(c, owner).treaties()[u32(player)] & 4) {
		const int32_t screen = screen_player(c);
		if (tell && (screen == owner || screen == player)) {
			civ3::direct_at<civ3::ui::main_screen_redraw_explored_tile>(c, depth,
				civ3::the_main_screen(c), u.x(), u.y());
			civ3::direct_at<civ3::ui::main_screen_map_message>(c, depth, civ3::the_main_screen(c),
				u.x(), u.y(), ::civ3::source_literals::str_noalliance_aggression.ptr(), 0);
		}
		return false;
	}
	if (direct_at<has_ability>(c, depth, u, static_cast<int32_t>(UnitType::hidden_nationality))) return true;
	if (player <= 0 || player == u.owner() || at_war(c, u.owner(), player) || u.owner() != screen_player(c)) return true;
	civ3::ui::construct_game_popup(c, showing, popup);
	text_param(c, showing, 0, civ3::direct_at<civ3::players::civ_adjective>(c, showing,
		player_of(c, player)));
	const int32_t government = civ3::player(c, u.owner()).government();
	const uint32_t gender = static_cast<uint32_t>(civ3::direct_at<civ3::players::leader_gender>(c, showing,
		player_of(c, u.owner())));
	text_param(c, showing, 1,
	           civ3::direct_at<civ3::biq::government::leader_title>(c, showing, civ3::leader_titles(c).ptr(), government,
				static_cast<int32_t>(gender)));
	popup.as<civ3::Popup>().set_script_text_at(c, showing, civ3::script_path(c).ptr(), ::source_literals::str_declare_war.ptr(), -1, 0, 0, 0);
	if (static_cast<uint32_t>(civ3::direct_at<civ3::ui::popup_show>(c, showing, popup.as<civ3::Popup>(), 0, 0)) != 0) {
		destruct_popup(c, depth, popup);
		return false;
	}
	if (multiplayer(c, depth)) direct_at<net::send_war>(c, depth, the_mp_object(c), u.owner(), player);
	destruct_popup(c, depth, popup);
	return true;
}

// The offsets and the walk's next slot are locals of the frame (the
// original's are 4 lower).
void update_sight(rc::Cpu& c, Unit u, bool hiding, bool from_previous, bool redraw) {
	constexpr uint32_t depth = 0x30;
	civ3::storage_t<int32_t> dx_storage{};
	const civ3::Local<int32_t> dx = civ3::local_view<int32_t>(dx_storage);
	civ3::storage_t<int32_t> dy_storage{};
	const civ3::Local<int32_t> dy = civ3::local_view<int32_t>(dy_storage);
	civ3::storage_t<int32_t> next_storage{};
	const civ3::Local<int32_t> next = civ3::local_view<int32_t>(next_storage);
	const Map map = the_map(c);
	const auto neighbour = [&](int32_t k, int32_t x, int32_t y) {
		direct_at<map::neighbor_offset>(c, depth, k, dx.ptr(), dy.ptr());
		const int32_t nx = direct_at<map::wrap_x>(c, depth, map, plus(x, dx.get()));
		const int32_t ny = direct_at<map::wrap_y>(c, depth, map, plus(y, dy.get()));
		return std::pair{nx, ny};
	};
	const auto on_map = [&](int32_t x, int32_t y) { return x >= 0 && x < map.width() && y >= 0 && y < map.height(); };
	const auto can_see = [&](const Unit& v, int32_t x, int32_t y) { return direct_at<can_see_tile>(c, depth, v, x, y); };
	if (!hiding) {
		if (u.container() != -1) return;
		for (int32_t k = 0; k < sight_tiles; ++k) {
			const auto [x, y] = neighbour(k, u.x(), u.y());
			if (on_map(x, y) && can_see(u, x, y))
				direct_at<players::see_by_units>(c, depth, player_of(c, u.owner()), x, y);
		}
	}
	for (int32_t k = 0; k < sight_tiles; ++k) {
		const bool previous = !hiding && from_previous;
		const auto [x, y] = neighbour(k, previous ? u.previous_x() : u.x(), previous ? u.previous_y() : u.y());
		if (!on_map(x, y)) continue;
		if (hiding) {
			if (!can_see(u, x, y)) continue;
		} else if (!sees(c, depth, u.owner(), x, y) || can_see(u, x, y)) {
			continue;
		}
		// The tile stays seen where another of the owner's units within 3
		// of it sees it.
		bool seen = false;
		for (int32_t n = 0; n < sight_tiles && !seen; ++n) {
			direct_at<map::neighbor_offset>(c, depth, n & 0xffff, dx.ptr(), dy.ptr());
			const int32_t sx = direct_at<map::wrap_x>(c, depth, map, plus(x, dx.get()));
			const int32_t sy = direct_at<map::wrap_y>(c, depth, map, plus(y, dy.get()));
			if (!on_map(sx, sy) || !in_bounds(c, depth, sx, sy)) continue;
			const Stack walk{c, next.ptr()};
			for (int32_t id = walk.first(tile_there(c, depth, sx, sy), depth); id != -1; id = walk.after()) {
				const Unit v = unit_by_id(c, id);
				if (v && v.owner() == u.owner() && v != u && can_see(v, x, y)) {
					seen = true;
					break;
				}
			}
		}
		if (!seen) direct_at<players::unsee_by_units>(c, depth, player_of(c, u.owner()), x, y);
	}
	if (redraw && u.owner() == screen_player(c)) civ3::the_animator(c).sight_redraw() = 1;
}

// The defender the stealth attack picks is in a local at the top of the
// frame, as the original keeps it. The calls are below the frame and the
// registers it saves, 0x14 bytes: the battle reads a local of its own frame
// that it may
// leave unset (fight.cpp's kind_at).
int32_t attack(rc::Cpu& c, Unit u, int32_t x, int32_t y, int32_t player, int32_t direction) {
	constexpr uint32_t depth = 0x14;
	civ3::storage_t<civ3::gaddr<Unit>> target_storage{};
	civ3::proxy_t<civ3::gaddr<Unit>> target = civ3::local_view<civ3::gaddr<Unit>>(target_storage);
	const Tile t = tile_there(c, depth, x, y);
	const auto territory = static_cast<uint8_t>(t.get_territory_at(c, depth));
	civ3::direct_at<civ3::units::may_declare_war>(c, depth, u, player,
		(static_cast<uint8_t>(int32_t{territory} == player) != 0));
	if (u.owner() == 0 && player == screen_player(c)) {
		const auto reported =
			player_of(c, screen_player(c)).unknown_50()[u32(u.barbarian_tribe())];
		if (!reported) {
			text_param(c, depth, 0, tribe_name(c, u.barbarian_tribe()));
			civ3::direct_at<civ3::ui::main_screen_map_message>(c, depth, civ3::the_main_screen(c),
				u.x(), u.y(), ::source_literals::str_barbarian_attack.ptr(), 0);
			player_of(c, screen_player(c)).unknown_50()[u32(u.barbarian_tribe())] = 1;
		}
	}
	if (multiplayer(c, depth)) {
		u.attack_direction() = direction;
		u.attack_target_x() = x;
		u.attack_target_y() = y;
		u.attack_target_holder() = player;
		direct_at<set_network_ready>(c, depth, u, false);
		if (human(c, u.owner()))
			civ3::direct_at<civ3::ui::unit_id_list_append>(c, depth, the_mp_object(c).attacks(), u.id());
		else if (civ3::direct_at<civ3::net::is_multiplayer_host>(c, depth))
			direct_at<net::send_attack>(c, depth, the_mp_object(c), u.id(), u.x(), u.y(), u.attack_direction());
		if (human(c, u.owner())) direct_at<net::fight_attacks>(c, depth, the_mp_object(c), false);
		return 1;
	}
	target = nullptr;
	civ3::direct_at<civ3::units::choose_stealth_target>(c, depth, u, player, x, y, true, target.ptr());
	if (target) civ3::platform_at<platform::process::debug_output>(c, depth, civ3::host_text(c, ::source_literals::str_assassin_target.ptr()));
	if (direct_at<fighter::fight>(c, depth, the_fighter(c), u, direction, *target))
		return direct_at<after_win>(c, depth, u, x, y, player);
	if (minus(direct_at<max_hit_points>(c, depth, u), u.damage()) <= 0) {
		if (direct_at<tile::has_city>(c, depth, tile_there(c, depth, x, y)))
			civ3::direct_at<civ3::palaces::earn_upgrade>(c, depth,
				civ3::the_palaces(c)[u32(player)], palace_city_battle);
		return 0;
	}
	const int32_t owner = u.owner();
	if (owner != 0 && civ3::player(c, owner).difficulty() <= battle_upgrade_difficulty)
		civ3::direct_at<civ3::palaces::earn_upgrade>(c, depth,
			civ3::the_palaces(c)[u32(owner)], palace_camp);
	return 3;
}

void move(rc::Cpu& c, Unit u, int32_t x, int32_t y) {
	if (u.x() == x && u.y() == y) return;
	if (!in_bounds(c, 0, x, y)) civ3::direct<civ3::units::update_sight>(c, u, true, false, true);
	u.previous_x() = u.x();
	u.x() = x;
	u.previous_y() = u.y();
	u.y() = y;
	u.job_progress() = 0;
	u.job() = -1;
	// Where it is drawn, in the map's pixels, unless the network game's
	// queue of moves holds it.
	const Animation a = u.animation();
	const bool mp = multiplayer(c, 0);
	if (mp ? !mp::move_queued(c, u.id()) : a.holds_art() != 0) {
		const int32_t px = static_cast<int32_t>(u32(x) << 7) / 2, py = static_cast<int32_t>(u32(y) << 6) / 2;
		a.x() = plus(px, 0x40);
		a.y() = plus(py, 0x20);
		a.to_x() = plus(px, 0x40);
		a.to_y() = plus(py, 0x20);
	}
	if (has(c, 0, u, UnitType::army)) {
		const Unit top = unit_by_id(c, u.army_top_defender());
		if (top) top.animation().queued_kind() = kind_idle;
	}
	if (in_bounds(c, 0, u.previous_x(), u.previous_y())) {
		const Tile from = tile_there(c, 0, u.previous_x(), u.previous_y());
		leave_tile(c, u, from);
		if (from.city_area() != -1) {
			const City city = area_city(c, from);
			if (city && is_enemy(c, city, u)) city.assign_citizens(c, 0);
		}
		int32_t carried = type_of(c, u.type()).capacity();
		if (has(c, 0, u, UnitType::army) &&
		    direct<players::count_wonders_with_small_flag>(c, player_of(c, u.owner()), carries_one_more, City{c, 0}) > 0)
			carried = plus(carried, 1);
		if (carried > 0) {
			const IdList units = the_unit_list(c);
			for (int32_t id = 0; id <= units.last(); ++id) {
				const Unit in = find_unit(units, id);
				if (!in || in.container() != u.id()) continue;
				if (in.state() != sentry) civ3::direct<civ3::units::set_state>(c, in, fortify);
				civ3::direct<civ3::units::move>(c, in, x, y);
			}
		}
		const Unit holder = unit_by_id(c, u.container());
		if (u.container() != -1 && holder && (u.x() != holder.x() || u.y() != holder.y()))
			civ3::direct<civ3::units::disembark>(c, u, static_cast<int32_t>(none),
				static_cast<int32_t>(none));
		police(c, u, u.previous_x(), u.previous_y());
	}
	if (!in_bounds(c, 0, u.x(), u.y())) return;
	const Tile to = tile_there(c, 0, u.x(), u.y());
	civ3::tile_units::enter(c, u, to);
	if (to.city_area() != -1) {
		const City city = area_city(c, to);
		if (city && is_enemy(c, city, u)) {
			const uint32_t n = static_cast<uint32_t>(civ3::direct<civ3::map::neighbor_index>(c, civ3::the_map(c),
				int32_t{city.x()}, int32_t{city.y()}, u.x(), u.y(), static_cast<int32_t>(city_ring)));
			civ3::direct<civ3::cities::stop_working_tile>(c, city, static_cast<int32_t>(n));
			city.assign_citizens(c, 0);
		}
	}
	police(c, u, u.x(), u.y());
	if (direct<tile::has_colony>(c, to)) {
		const MapBuilding colony{c, civ3::colonies(c).object(building_id(c, 0, to)).as<MapBuilding>()};
		if (colony && u.owner() != colony.owner()) {
			civ3::direct<civ3::players::count_aggression>(c, player_of(c, u.owner()),
				static_cast<int32_t>(colony.owner()), static_cast<int32_t>(aggression_taken));
			if (colony.owner() == u32(screen_player(c))) {
				const Popup form(c, civ3::direct<civ3::ui::get_popup_form>(c));
				const auto resource = static_cast<int32_t>(to.get_resource_at(c, 0));
				text_param(c, 0, 0, the_scenario(c).resources()[u32(resource)].name().ptr());
				gaddr<const char> key = nullptr;
				if (civ3::player(c, u.owner()).id() == 0) {
					text_param(c, 0, 1, tribe_name(c, u.barbarian_tribe()));
					key = ::source_literals::str_colony_barbs.ptr();
				} else {
					const Tile here = direct<map::tile_at>(c, u.x(), u.y());
					const auto landmass = static_cast<int16_t>(here.get_landmass_at(c, 0));
					const City near = civ3::direct<civ3::map::nearest_city>(c, u.x(), u.y(),
						static_cast<int32_t>(colony.owner()), int32_t{landmass}, static_cast<int32_t>(none),
						static_cast<int32_t>(none), civ3::City::none(c));
					const gaddr<char> name = near ? near.name().ptr()
					                           : civ3::direct<civ3::engine::text_buffer_check_ptr>(c,
								                   civ3::the_text_buffer(c),
								                   civ3::text_labels(c)[civ3::labels::no_city / 4].get());
					text_param(c, 0, 2, name);
					text_param(c, 0, 1, civ3::direct<civ3::players::civ_noun>(c,
						player_of(c, u.owner())));
					key = ::source_literals::str_colony_civ.ptr();
				}
				civ3::direct<civ3::ui::popup_set_text_key>(c, form, civ3::script_path(c).ptr(), key,
					static_cast<int32_t>(none), nullptr, popup_flags(c, 0));
				civ3::direct<civ3::ui::popup_show>(c, form, 0, 0);
			}
			civ3::direct<civ3::buildings::remove_colony>(c, colony, true);
		}
	}
	// The airfield, the radar tower and the outpost of the tile at the
	// arguments' place.
	const Tile at = tile_there(c, 0, x, y);
	if (at.has_airfield_at(c, 0, 0)) {
		const int32_t owner = building_owner(c, 0, at);
		if (owner != u.owner()) {
			civ3::direct<civ3::players::count_aggression>(c, player_of(c, u.owner()), owner,
				static_cast<int32_t>(aggression_taken));
			const MapBuilding base = civ3::airbases(c).at_address<MapBuilding>(civ3::airbases(c).object(building_id(c, 0, at)));
			if (base) {
				const auto j = civ3::the_scenario(c).worker_jobs()[airfield_job];
				if (direct<players::has_tech>(c, player_of(c, u.owner()), j.required_tech()))
					civ3::direct<civ3::buildings::transfer_airbase>(c, base, u.owner());
				else
					civ3::direct<civ3::buildings::remove_airbase>(c, base, true);
			}
		}
	}
	if (at.has_radar_at(c, 0, 0)) {
		const int32_t owner = building_owner(c, 0, at);
		if (owner != u.owner()) {
			civ3::direct<civ3::players::count_aggression>(c, player_of(c, u.owner()), owner,
				static_cast<int32_t>(aggression_taken));
			civ3::direct<civ3::map::remove_radar_tower>(c, civ3::the_map(c), x, y);
		}
	}
	if (at.has_outpost_at(c, 0, 0)) {
		const int32_t owner = building_owner(c, 0, at);
		if (owner != u.owner()) {
			civ3::direct<civ3::players::count_aggression>(c, player_of(c, u.owner()), owner,
				static_cast<int32_t>(aggression_taken));
			civ3::direct<civ3::map::remove_outpost>(c, civ3::the_map(c), x, y);
		}
	}
	if (tile_there(c, 0, u.x(), u.y()).has_camp_at(c, 0, 0) && u.owner() != 0) {
		civ3::direct<civ3::players::capture_camp>(c, player_of(c, u.owner()), u.x(), u.y());
		if (civ3::player(c, u.owner()).difficulty() <= camp_upgrade_difficulty)
			civ3::direct<civ3::palaces::earn_upgrade>(c, civ3::the_palaces(c)[u32(u.owner())],
				palace_camp);
		if (screen_player(c) == u.owner() && a.holds_art()) {
			a.queued_kind() = kind_9;
			a.direction() = a.unknown_20();
		}
	}
	if (tile_there(c, 0, u.x(), u.y()).has_goody_hut_at(c, 0, 0) && u.owner() != 0)
		civ3::direct<civ3::players::take_goody_hut>(c, player_of(c, u.owner()), u.x(), u.y(),
			u);
	// A flag brought to its owner's capital.
	const uint32_t flags = the_game(c).flags();
	if (u.captive_race() != -1 && flags & capture_the_flag) {
		const City city = direct<map::city_at>(c, u.x(), u.y());
		if (city && city.id() == civ3::player(c, u.owner()).capital()) {
			// The flag records push owner and coordinates as dwords (0x005bdf05, 0x005be1f8).
			civ3::direct<civ3::replay::add>(c, civ3::the_replay(c), static_cast<uint8_t>(replay_flag),
				u.owner(), u.x(), u.y(), nullptr, 0);
			if (u.owner() == screen_player(c)) {
				const Popup form(c, civ3::direct<civ3::ui::get_popup_form>(c));
				text_param(c, 0, 0, civ3::direct<civ3::players::leader_name>(c,
					player_of(c, flag_player(c, u))));
				civ3::direct<civ3::ui::popup_form_set_text>(c, form, civ3::script_path(c).ptr(),
					::source_literals::str_we_capture_flag.ptr(), static_cast<int32_t>(none), nullptr,
					popup_flags(c, 0), nullptr);
				civ3::direct<civ3::ui::popup_show>(c, form, 0, 0);
			} else if (flag_player(c, u) == screen_player(c) && !civ3::the_scenario(c).game_setup().capture_any_flag()) {
				const Popup form(c, civ3::direct<civ3::ui::get_popup_form>(c));
				text_param(c, 0, 0, civ3::direct<civ3::players::leader_name>(c,
					player_of(c, u.owner())));
				civ3::direct<civ3::ui::popup_form_set_text>(c, form, civ3::script_path(c).ptr(),
					::source_literals::str_they_capture_flag.ptr(), static_cast<int32_t>(none), nullptr,
					popup_flags(c, 0), nullptr);
				civ3::direct<civ3::ui::popup_show>(c, form, 0, 0);
			}
			flag_home(c, u);
		}
	}
	// A flag brought to a victory location.
	if (u.captive_race() != -1 && the_game(c).flags() & return_the_flag) {
		const IdList places = civ3::victory_locations(c);
		for (int32_t k = 0; k <= places.last(); ++k) {
			const MapBuilding place(c, places.object(k).as<MapBuilding>());
			if (!place || u.x() != int32_t{place.x()} ||
			    u.y() != int32_t{place.y()})
				continue;
			civ3::direct<civ3::replay::add>(c, civ3::the_replay(c), static_cast<uint8_t>(replay_flag),
				u.owner(), u.x(), u.y(), nullptr, 0);
			if (u.owner() == screen_player(c)) {
				const Popup form(c, civ3::direct<civ3::ui::get_popup_form>(c));
				text_param(c, 0, 0, type_name(c, u.captive_type()));
				form.set_script_text(c, civ3::script_path(c).ptr(), ::source_literals::str_we_returned_flag.ptr(), none, 0, popup_flags(c, 0), 0);
				civ3::direct<civ3::ui::popup_show>(c, form, 0, 0);
			} else if (flag_player(c, u) == screen_player(c)) {
				const Popup form(c, civ3::direct<civ3::ui::get_popup_form>(c));
				text_param(c, 0, 0, civ3::direct<civ3::players::leader_name>(c,
					player_of(c, u.owner())));
				text_param(c, 0, 1, type_name(c, u.captive_type()));
				form.set_script_text(c, civ3::script_path(c).ptr(), ::source_literals::str_they_returned_flag.ptr(), none, 0, popup_flags(c, 0), 0);
				civ3::direct<civ3::ui::popup_show>(c, form, 0, 0);
			}
			flag_home(c, u);
			break;
		}
	}
	civ3::direct<civ3::units::update_sight>(c, u, false, true, true);
}

// The step's offsets are locals near the top of the frame (the original's
// are 4 lower), and the calls below the original's frame. The argument slot
// of `fast` and of
// `no_ask` hold, once read, the caps lock key's state and whether the step
// animates, which nothing reads after the original.
int32_t step(rc::Cpu& c, Unit u, int32_t direction, bool fast, uint32_t unused, bool no_ask) {
	(void)unused;
	constexpr uint32_t depth = 0x48;
	civ3::storage_t<int32_t> dx_storage{};
	const civ3::Local<int32_t> dx = civ3::local_view<int32_t>(dx_storage);
	civ3::storage_t<int32_t> dy_storage{};
	const civ3::Local<int32_t> dy = civ3::local_view<int32_t>(dy_storage);
	if (fast && !the_game(c).ai_patrol()) return 0;
	if (multiplayer(c, depth) && u.unknown_22c() != 0) return 10;
	if (type_or_army_has(c, depth, u, UnitType::immobile) || direction == 0) return 1;
	const int32_t x = u.x(), y = u.y();
	const Map map = the_map(c);
	direct_at<map::neighbor_offset>(c, depth, direction, dx.ptr(), dy.ptr());
	const int32_t nx = direct_at<map::wrap_x>(c, depth, map, plus(dx.get(), x));
	const int32_t ny = direct_at<map::wrap_y>(c, depth, map, plus(dy.get(), y));
	bool moved = false;
	if (!in_bounds(c, depth, nx, ny)) return 1;
	const Tile to = tile_there(c, depth, nx, ny);
	to.get_landmass_at(c, depth);
	const int32_t occupier = direct_at<map::occupier_at>(c, depth, nx, ny, u.owner(), false);
	const int32_t holder = direct_at<map::holder_at>(c, depth, nx, ny, u.owner(), false);
	const City city = direct_at<map::city_at>(c, depth, nx, ny);
	const bool from_water = is_water(c, depth, tile_there(c, depth, x, y));
	const bool to_water = is_water(c, depth, tile_there(c, depth, nx, ny));
	const int32_t cls = type_of(c, u.type()).unit_class();
	Unit transport{c, 0};
	if (!to_water) {
		if (!city && cls == UnitType::sea)
			return civ3::direct_at<civ3::units::disembark_passengers>(c, depth,
				u, nx, ny);
	} else if (cls == UnitType::land) {
		transport = direct_at<select_transport>(c, depth, u, nx, ny, !multiplayer(c, depth) && !no_ask);
		if (!transport) return 1;
	}
	// Whether a player's units are allies of the unit's owner by the
	// scenario's alliances.
	const auto allied = [&](int32_t p) {
		const biq::GameSetup setup = civ3::the_scenario(c).game_setup();
		const auto alliance = [&](int32_t q) {
			return direct_at<biq::game_setup::civ_alliance>(c, depth, setup, civ3::player(c, q).race());
		};
		if (!alliance(u.owner())) return false;
		const int32_t theirs = civ3::player(c, p).race();
		const int32_t ours = alliance(u.owner());
		return direct_at<biq::game_setup::civ_alliance>(c, depth, setup, theirs) == ours;
	};
	bool attacked = false;
	bool walk = true;
	if (occupier != -1 && occupier != u.owner()) {
		if (allied(occupier)) return 10;
		const auto r = static_cast<int32_t>(
			static_cast<uint32_t>(civ3::direct_at<civ3::units::attack>(c, depth, u, nx, ny, holder, direction)));
		attacked = true;
		if (multiplayer(c, depth)) moved = true;
		if (r == 3) {
			u.moves_used() = plus(u.moves_used(), civ3::the_scenario(c).rules().road_movement_rate());
			walk = false;
		} else if (r != 2) {
			return moved ? 0 : 1;
		}
	} else if (holder != -1 && holder != u.owner()) {
		if (allied(holder)) return 10;
		const auto territory = static_cast<uint8_t>(to.get_territory_at(c, depth));
		civ3::direct_at<civ3::units::may_declare_war>(c, depth, u, holder,
			(static_cast<uint8_t>(int32_t{territory} == holder) != 0));
	}
	if (walk) {
		if (from_water == to_water)
			direct_at<fighter::apply_zone_of_control>(c, depth, the_fighter(c), u, x, y, nx, ny);
		int32_t cost = direct_at<trade_net::movement_cost>(c, depth, civ3::the_trade_net(c), x, y, nx, ny, u,
		                                                   u.owner(), step_cost_flags, direction, gaddr<PathStep>(nullptr));
		const bool free = cost == 0;
		if (cost == -1) {
			if (direct_at<can_move_to_adjacent_tile>(c, depth, u, direction, false) != 0) return 1;
			cost = direct_at<max_move_points>(c, depth, u);
		}
		const int32_t road = civ3::the_scenario(c).rules().road_movement_rate();
		if (attacked && cost <= road) cost = road;
		if (fast && cost == 0) cost = 1;
		moved = true;
		u.moves_used() = plus(u.moves_used(), cost);
		if (from_water && !to_water && cls == UnitType::land) u.moves_used() = direct_at<max_move_points>(c, depth, u);
		// Whether the screen player watches the step, and follows the unit,
		// by the game's preferences for its class: of its own units moved
		// by hand or not, of its enemies' and of the others'.
		const int32_t screen = screen_player(c);
		bool animate = false;
		uint32_t follow = u32(holder) & ~0xffu;
		if (direct_at<is_visible_to>(c, depth, u, screen, 1)) {
			const Game game = the_game(c);
			if (multiplayer(c, depth)) game.debug_bits() = game.debug_bits() & ~network_cleared;
			const bool watched = (game.debug_bits() & reveal_all) == reveal_all ||
			                     direct_at<players::sees_tile>(c, depth, player_of(c, screen), u.x(), u.y()) ||
			                     static_cast<uint8_t>(civ3::direct_at<civ3::units::owner_on_military_map_of>(c,
									depth, u, screen)) ||
			                     sees(c, depth, screen, nx, ny);
			if (watched) {
				const auto prefs = [&] {
					return civ3::direct_at<civ3::game::preferences_for>(c, depth, civ3::the_game(c),
						type_of(c, u.type()).unit_class());
				};
				uint32_t animate_bit, follow_bit;
				if (u.owner() == screen_player(c)) {
					const bool by_hand = u.state() == no_orders && !fast;
					animate_bit = by_hand ? 8 : 9;
					follow_bit = by_hand ? 4 : 5;
				} else if (static_cast<uint8_t>(
							   static_cast<uint32_t>(civ3::direct_at<civ3::players::is_enemy_unit>(c, depth,
								player_of(c, screen_player(c)), u)))) {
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
		const bool caps = (civ3::platform_at<platform::input::key_state>(c, depth, vk_capital) & 1) != 0;
		const bool shift = (civ3::platform_at<platform::input::asynchronous_key_state>(c, depth, vk_shift) >> 8 & 0xff) != 0;
		if (shift != caps) follow &= ~0xffu;
		if (u.group_move()) {
			const biq::IntVector ids = u.escorters().ids();
			for (uint32_t k = 0; k < civ3::direct_at<civ3::int_vector::size>(c, depth,
				ids); ++k) {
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
			if (!free && !multiplayer(c, depth) &&
			    civ3::direct_at<civ3::ui::main_screen_show_tile>(c, depth,
					civ3::the_main_screen(c), x, y))
				civ3::direct_at<civ3::ui::animator_run>(c, depth, civ3::the_animator(c));
			if (sees(c, depth, screen_player(c), nx, ny)) {
				if (!sees(c, depth, screen_player(c), x, y)) u.unknown_24f() = 1;
			} else if (sees(c, depth, screen_player(c), x, y)) {
				u.unknown_250() = 1;
			}
			u.unknown_1dc() = 1;
			civ3::direct_at<civ3::ui::animator_collect_units>(c, depth, civ3::the_animator(c));
			if (!free) {
				if (!multiplayer(c, depth))
					direct_at<units::animate_move>(c, depth, u, x, y, direction, (follow & 0xff) != 0, false);
				else
					mp::queue_move(c, u.id(), x, y, direction, static_cast<uint8_t>(follow),
					               civ3::platform_at<platform::timer::milliseconds>(c, depth));
			}
			u.unknown_1dc() = 0;
			u.unknown_24f() = 0;
			u.unknown_250() = 0;
			a.unknown_186() = 0;
			a.queued_kind() = kind_idle;
		}
		const City taken = direct_at<map::city_at>(c, depth, nx, ny);
		if (taken && int32_t{taken.owner()} != u.owner() &&
		    direct_at<players::capture_city>(c, depth, player_of(c, u.owner()), taken, u, true, false))
			return 0;
		civ3::direct_at<civ3::units::move>(c, depth, u, nx, ny);
		if (animate) {
			const bool own = human(c, u.owner());
			bool run = false;
			if (own || free) {
				if (u.owner() == screen_player(c) && free && u.state() != Unit::go_to && own && !u.automated()) {
					if (!multiplayer(c, depth))
						civ3::direct_at<civ3::ui::main_screen_show_tile>(c, depth,
							civ3::the_main_screen(c), u.x(), u.y());
					civ3::the_animator(c).animating() = 1;
					run = true;
				}
			} else {
				const int32_t left = minus(direct_at<max_move_points>(c, depth, u), u.moves_used());
				bool start = left <= 0;
				if (!start) {
					if (direct_at<civ3::tile::has_units>(c, depth, tile_there(c, depth, nx, ny))) {
						start = true;
					} else if (!sees(c, depth, screen_player(c), nx, ny)) {
						const Game game = the_game(c);
						if (multiplayer(c, depth)) game.debug_bits() = game.debug_bits() & ~network_cleared;
						start = (game.debug_bits() & reveal_all) != reveal_all;
					}
				}
				if (start) {
					civ3::the_animator(c).animating() = 1;
					civ3::direct_at<civ3::ui::animator_collect_units>(c, depth,
						civ3::the_animator(c));
					run = true;
				}
			}
			if (run) {
				civ3::direct_at<civ3::ui::animator_run>(c, depth, civ3::the_animator(c));
				civ3::the_animator(c).animating() = 0;
			}
		}
		u.ai_pillage_at(c, depth, nx, ny);
		if (direct_at<can_perform_command>(c, depth, u, command_redraw) &&
		    civ3::direct_at<civ3::ui::main_screen_unit_on_screen>(c, depth,
				civ3::the_main_screen(c), u, 0, 0))
			civ3::the_animator(c).map_redraw() = 1;
	}
	if (transport) {
		u.container() = transport.id();
		civ3::direct_at<civ3::units::set_state>(c, depth, u, fortify);
		if (type_has(c, depth, transport.type(), UnitType::army)) civ3::direct_at<civ3::units::load_into_army>(c,
			depth, transport, u);
	}
	return moved ? 0 : 1;
}


} // namespace civ3::units

namespace {

// The hit points left, from 0 to 9999, by which an escorter's attack is
// weighed.
int32_t hp_left(Cpu& c, uint32_t depth, const Unit& u) {
	const int32_t left = minus(civ3::direct_at<civ3::units::max_hit_points>(c, depth, u), u.damage());
	return left < 0 ? 0 : left > most_points ? most_points : left;
}
// Whether an escorter on the unit's tile goes first: its attack by its hit
// points above the unit's, with moves left (more than none, or more than
// 9999 unclamped).
bool goes_first(Cpu& c, uint32_t depth, const Unit& v, const Unit& u) {
	if (v.x() != u.x() || v.y() != u.y()) return false;
	const int32_t mine = hp_left(c, depth, v), theirs = hp_left(c, depth, u);
	const auto ours = static_cast<int32_t>(u32(civ3::direct_at<civ3::units::attack_strength>(c, depth, u)) * u32(theirs));
	const auto its = static_cast<int32_t>(u32(civ3::direct_at<civ3::units::attack_strength>(c, depth, v)) * u32(mine));
	if (its <= ours) return false;
	const int32_t left = minus(civ3::direct_at<civ3::units::max_move_points>(c, depth, v), v.moves_used());
	return left >= 0 && (left > most_points || left > 0);
}

} // namespace

namespace civ3::units {

// The frame: what unit_holders_at finds of the tile, 0x14 below the entry
// esp, and the escorters' walk's cursor 0x18.
int32_t escorted_step(rc::Cpu& c, Unit u, int32_t direction, bool fast) {
	constexpr uint32_t depth = 0x2c;
	civ3::storage_t<int32_t> cursor_storage{};
	const civ3::Local<int32_t> cursor = civ3::local_view<int32_t>(cursor_storage);
	civ3::storage_t<TileHolders> found_storage{};
	const TileHolders found = civ3::local_view<TileHolders>(found_storage);
	if (fast && !the_game(c).ai_patrol()) return 0;
	if (!multiplayer(c, depth) && u.owner() == screen_player(c)) {
		const int32_t r = direct_at<can_move_to_adjacent_tile>(c, depth, u, direction, false);
		if (r == 9) {
			civ3::direct_at<civ3::units::holders_toward>(c, depth, u, direction, found.ptr());
			if (!direct_at<confirm_war>(c, depth, u, found.holder(), true)) return 1;
		} else if (r != 0) {
			return 1;
		}
	}
	if (!u.group_move()) {
		const IdList units = the_unit_list(c);
		for (auto id = civ3::direct_at<civ3::units::next_escorter>(c, depth,
			u, cursor.ptr(), true); id != -1;
		     id = civ3::direct_at<civ3::units::next_escorter>(c, depth, u,
				cursor.ptr(), false)) {
			const Unit v = find_unit(units, id);
			if (!v || !goes_first(c, depth, v, u)) continue;
			if (direct_at<step>(c, depth, v, direction, fast, 0, false) != 0) return 1;
			return direct_at<step>(c, depth, u, direction, fast, 0, false);
		}
	}
	return direct_at<step>(c, depth, u, direction, fast, 0, false);
}

// The frame: what unit_holders_at finds of (x, y), 0x14 below the entry
// esp, and the escorters' walk's cursor 0x18. The city's teleport is asked
// of the unit, not of the escorter.
int32_t escorted_teleport(rc::Cpu& c, Unit u, int32_t x, int32_t y, Unit telepad) {
	constexpr uint32_t depth = 0x30;
	civ3::storage_t<int32_t> cursor_storage{};
	const civ3::Local<int32_t> cursor = civ3::local_view<int32_t>(cursor_storage);
	civ3::storage_t<TileHolders> found_storage{};
	const TileHolders found = civ3::local_view<TileHolders>(found_storage);
	const City city = direct_at<map::city_at>(c, depth, x, y);
	if (!multiplayer(c, depth) && u.owner() == screen_player(c)) {
		const int32_t r = direct_at<can_teleport_to>(c, depth, u, x, y);
		if (r == 9) {
			direct_at<holders_at>(c, depth, u, found.ptr(), x, y);
			if (!direct_at<confirm_war>(c, depth, u, found.holder(), true)) return 1;
		} else if (r != 0) {
			return 1;
		}
	}
	if (!u.group_move()) {
		const IdList units = the_unit_list(c);
		for (auto id = civ3::direct_at<civ3::units::next_escorter>(c, depth,
			u, cursor.ptr(), true); id != -1;
		     id = civ3::direct_at<civ3::units::next_escorter>(c, depth, u,
				cursor.ptr(), false)) {
			const Unit v = find_unit(units, id);
			if (!v || !goes_first(c, depth, v, u)) continue;
			if (!(city && direct_at<cities::can_teleport>(c, depth, city, u)) &&
			    !(telepad && direct_at<can_carry_by_telepad>(c, depth, telepad, v)))
				continue;
			if (direct_at<teleport>(c, depth, v, x, y, telepad) != 0) return 1;
			return direct_at<teleport>(c, depth, u, x, y, telepad);
		}
	}
	return direct_at<teleport>(c, depth, u, x, y, telepad);
}

// As the step's, where the teleport's differ: none onto water, no attack
// (onto another's units it counts as having attacked), the zone of control
// only from land, all its moves spent, the screen's start of a battle
// without a move's animation, and its turn done after. The calls are
// 0x30 deep, 0x34 from the war's declaration to the city's look-up.
int32_t teleport(rc::Cpu& c, Unit u, int32_t x, int32_t y, Unit telepad) {
	constexpr uint32_t depth = 0x30, inner = 0x34;
	if (multiplayer(c, depth) && u.unknown_22c() != 0) return 10;
	if (type_or_army_has(c, depth, u, UnitType::immobile)) return 1;
	bool moved = false;
	const int32_t from_x = u.x(), from_y = u.y();
	const City to_city = direct_at<map::city_at>(c, depth, x, y);
	if (!in_bounds(c, depth, x, y)) return 1;
	if (telepad ? !direct_at<can_carry_by_telepad>(c, depth, telepad, u)
	            : !to_city || !direct_at<cities::can_teleport>(c, depth, to_city, u))
		return 1;
	tile_there(c, depth, x, y).get_landmass_at(c, depth);
	const int32_t occupier = direct_at<map::occupier_at>(c, depth, x, y, u.owner(), false);
	const int32_t holder = direct_at<map::holder_at>(c, depth, x, y, u.owner(), false);
	const City city = direct_at<map::city_at>(c, depth, x, y);
	const bool from_water = is_water(c, depth, tile_there(c, depth, from_x, from_y));
	if (is_water(c, depth, tile_there(c, depth, x, y))) return 1;
	const int32_t cls = type_of(c, u.type()).unit_class();
	if (!city && cls == UnitType::sea)
		return civ3::direct_at<civ3::units::disembark_passengers>(c, depth,
			u, x, y);
	if (occupier != -1 && occupier != u.owner()) {
		u.status() |= has_attacked;
		multiplayer(c, inner);
	} else if (holder != -1 && holder != u.owner()) {
		const auto territory = static_cast<uint8_t>(tile_there(c, inner, x, y).get_territory_at(c, inner));
		civ3::direct_at<civ3::units::may_declare_war>(c, inner, u, holder,
			(static_cast<uint8_t>(int32_t{territory} == holder) != 0));
	}
	if (!from_water) direct_at<fighter::apply_zone_of_control>(c, inner, the_fighter(c), u, from_x, from_y, x, y);
	u.moves_used() = plus(u.moves_used(), direct_at<max_move_points>(c, inner, u));
	moved = true;
	if (from_water && type_of(c, u.type()).unit_class() == UnitType::land) u.moves_used() = direct_at<max_move_points>(c, inner, u);
	// Whether the screen player watches it, by the game's preferences for
	// its class: of its own units with no orders or not, of its enemies'
	// and of the others'. The original asks the preferences once more, for
	// the step's following of a unit, and drops the answer.
	bool animate = false;
	if (direct_at<is_visible_to>(c, inner, u, screen_player(c), 1)) {
		const int32_t screen = screen_player(c);
		const Game game = the_game(c);
		if (multiplayer(c, inner)) game.debug_bits() = game.debug_bits() & ~network_cleared;
		const bool watched = (game.debug_bits() & reveal_all) == reveal_all ||
		                     direct_at<players::sees_tile>(c, inner, player_of(c, screen), u.x(), u.y()) ||
		                     static_cast<uint8_t>(civ3::direct_at<civ3::units::owner_on_military_map_of>(c, inner,
								u, screen)) ||
		                     sees(c, inner, screen_player(c), x, y);
		if (watched) {
			const auto prefs = [&] {
				return civ3::direct_at<civ3::game::preferences_for>(c, inner, civ3::the_game(c),
					type_of(c, u.type()).unit_class());
			};
			uint32_t bit;
			if (u.owner() == screen_player(c))
				bit = u.state() == no_orders ? 8 : 9;
			else
				bit = civ3::direct_at<civ3::players::is_enemy_unit>(c, inner,
					player_of(c, screen_player(c)), u)
				          ? 0x18
				          : 0x17;
			animate = (prefs() >> bit & 1) != 0;
			prefs();
		}
	}
	civ3::platform_at<platform::input::key_state>(c, inner, vk_capital);
	civ3::platform_at<platform::input::asynchronous_key_state>(c, inner, vk_shift);
	if (u.group_move()) {
		const biq::IntVector ids = u.escorters().ids();
		for (uint32_t k = 0; k < civ3::direct_at<civ3::int_vector::size>(c, inner, ids); ++k) {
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
		if (sees(c, inner, screen_player(c), x, y)) {
			if (!sees(c, inner, screen_player(c), from_x, from_y)) u.unknown_24f() = 1;
		} else if (sees(c, inner, screen_player(c), from_x, from_y)) {
			u.unknown_250() = 1;
		}
		u.unknown_1dc() = 1;
		civ3::direct_at<civ3::ui::animator_collect_units>(c, inner, civ3::the_animator(c));
		u.unknown_1dc() = 0;
		u.unknown_24f() = 0;
		u.unknown_250() = 0;
		a.unknown_186() = 0;
		a.queued_kind() = kind_idle;
	}
	const City taken = direct_at<map::city_at>(c, inner, x, y);
	if (taken && int32_t{taken.owner()} != u.owner() &&
	    direct_at<players::capture_city>(c, depth, player_of(c, u.owner()), taken, u, true, false))
		return 0;
	civ3::direct_at<civ3::units::move>(c, depth, u, x, y);
	if (animate && u.owner() == screen_player(c) && u.state() != Unit::go_to && human(c, u.owner()) && !u.automated()) {
		if (!multiplayer(c, depth))
			civ3::direct_at<civ3::ui::main_screen_show_tile>(c, depth, civ3::the_main_screen(c),
				u.x(), u.y());
		civ3::the_animator(c).animating() = 1;
		civ3::direct_at<civ3::ui::animator_run>(c, depth, civ3::the_animator(c));
		civ3::the_animator(c).animating() = 0;
	}
	if (direct_at<can_perform_command>(c, depth, u, command_redraw) &&
	    civ3::direct_at<civ3::ui::main_screen_unit_on_screen>(c, depth,
			civ3::the_main_screen(c), u, 0, 0))
		civ3::the_animator(c).map_redraw() = 1;
	civ3::direct_at<civ3::units::set_state>(c, depth, u, turn_done);
	if (telepad) {
		const int32_t worn = plus(telepad.damage(), 1);
		telepad.damage() = worn < 0 ? 0 : worn;
	} else if (to_city) {
		direct_at<cities::count_teleport>(c, depth, to_city, u);
	}
	return moved ? 0 : 1;
}

} // namespace civ3::units

CIV3_ADAPTER(unit_set_state, civ3::units::set_state);
CIV3_ADAPTER(unit_pop_next_move, civ3::units::pop_next_move);
CIV3_ADAPTER(unit_may_declare_war, civ3::units::may_declare_war);
CIV3_ADAPTER(unit_confirm_war, civ3::units::confirm_war);
CIV3_ADAPTER(unit_update_sight, civ3::units::update_sight);
CIV3_ADAPTER(unit_attack, civ3::units::attack);
CIV3_ADAPTER(unit_move, civ3::units::move);
CIV3_ADAPTER(unit_step, civ3::units::step);
CIV3_ADAPTER(unit_escorted_step, civ3::units::escorted_step);
CIV3_ADAPTER(unit_escorted_teleport, civ3::units::escorted_teleport);
CIV3_ADAPTER(unit_teleport, civ3::units::teleport);
