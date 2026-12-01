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
#include "civ3/game/interface.h"
#include "civ3/net/state.h"
#include "civ3/engine/state.h"
#include "civ3/game/int_vector.h"
#include "civ3/engine/snippets.h"
#include "civ3/engine/text.h"
#include "civ3/globals.h"
#include "civ3/game/replay.h"
#include "civ3/engine/files.h"
#include "civ3/game/scenario.h"
#include "civ3/net/multiplayer.h"
#include "civ3/game/map_queries.h"
#include "civ3/game/palace.h"
#include "civ3/game/source_literals.h"
#include "civ3/exe_names.h"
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
#include "civ3/game/state.h"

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
constexpr int32_t fortify = 1, turn_done = Unit::exhausted;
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
// (Unit::ai_pillage).
// The worker job (TFRM) whose tech lets a unit take an enemy's airfield.
constexpr uint32_t airfield_job = 9;

// The tile's index, as the original inlines tile_at's: unchecked.
int32_t building_owner(civ3::GameState& rules_state, Tile* t) {
	return static_cast<int32_t>(t->building_owner(rules_state));
}
int16_t building_id(Tile* t) {
	return static_cast<int16_t>(t->get_building());
}

// Whether a player sees (x, y) now, by the tile's bits of its units', its
// buildings', its territory's and its air reconnaissance's sight.
bool sees(civ3::GameState& rules_state, int32_t player, int32_t x, int32_t y) {
	Tile* t = civ3::map::tile_at(rules_state, x, y);
	const uint32_t id = static_cast<uint32_t>(civ3::player(rules_state, player)->id);
	return ((t->visible[0] | t->visible[1] | t->visible[2] | t->visible_by_recon) & civ3::bit(static_cast<int32_t>(id))) != 0;
}

bool type_has(civ3::GameState& rules_state, int32_t type, uint32_t ability) {
	return civ3::scenario::unit_type(rules_state, type)->has_ability(static_cast<int32_t>(ability));
}
// What the original inlines of has_ability for every ability: the unit's
// type's, or the type of its army's units.
bool type_or_army_has(civ3::GameState& rules_state, Unit* u, uint32_t ability) {
	const int32_t of_army = u->army_type(rules_state);
	if (type_has(rules_state, u->type, ability)) return true;
	return of_army != no_type && type_has(rules_state, of_army, ability);
}
bool has(civ3::GameState& rules_state, Unit* u, uint32_t ability) {
	return u->has_ability(rules_state, static_cast<int32_t>(ability));
}
int32_t inlined_moves_left(civ3::GameState& rules_state, Unit* u) {
	const int32_t left = u->max_move_points(rules_state) - u->moves_used;
	return left < 0 ? 0 : left > most_points ? most_points : left;
}

void text_param(uint32_t index, char* text) {
	civ3::engine::text_param_string(index, text, static_cast<int32_t>(none), static_cast<int32_t>(none));
}
uint32_t popup_flags() { return civ3::net::is_multiplayer() ? civ3::game::Popup::not_now : 0u; }

// The barbarians' tribe names (the first RACE record's city names, 0x18
// bytes each), and a unit type's name.
char* tribe_name(civ3::GameState& rules_state, int32_t tribe) {
	return rules_state.scenario.civilizations[0].city_names[tribe].text.ptr();
}
char* type_name(civ3::GameState& rules_state, int32_t type) { return civ3::scenario::unit_type(rules_state, type)->name.ptr(); }

// The player whose civilization a unit's flag belongs to (its captive's
// race), or -1.
int32_t flag_player(civ3::GameState& rules_state, Unit* u) {
	if (u->captive_race == -1) return -1;
	civ3::biq::Civilization* race = &rules_state.scenario.civilizations[int32_t{u->captive_race}];
	return static_cast<int8_t>(race->player(rules_state));
}

// The treasury of player p, at its fields' players_ globals, anew.
void set_gold(civ3::GameState& rules_state, int32_t p, int32_t total) {
	civ3::players::split_treasury(civ3::player(rules_state, p)->gold_key, civ3::player(rules_state, p)->gold_rest, total);
}

// The flag's reward to the unit's owner and its end: the game's gold and
// score for a flag (Game's gold_for_capture and unknown_340[10]), and the flag
// unit back at its civilization's capital where the setup's rule asks it.
void flag_home(civ3::GameState& rules_state, Unit* u) {
	Game* game = &rules_state.game;
	const int32_t owner = u->owner;
	set_gold(rules_state, owner, civ3::player(rules_state, owner)->gold_rest + civ3::player(rules_state, owner)->gold_key + game->gold_for_capture);
	const int32_t score = game->unknown_340[10];
	civ3::player(rules_state, u->owner)->victory_points[0] += score;
	civ3::player(rules_state, u->owner)->victory_points[3] += score;
	if (rules_state.scenario.game_setup.respawn_flag_units == 1) {
		const int16_t type = u->captive_type;
		civ3::player(rules_state, flag_player(rules_state, u))->spawn_at_capital(rules_state, int32_t{type});
	}
	u->captive_race = -1;
	u->captive_type = -1;
}

// The unit taken off its tile's list of units (the tile list's slots, by
// the tile's `unit`), its slot freed; a unit not in the list empties it.
void leave_tile(civ3::GameState& rules_state, Unit* u, Tile* t) {
	TileUnits* list = &rules_state.tile_units;
	const int32_t id = u->id;
	const auto first = static_cast<int32_t>(t->get_unit());
	if (!list->slots || first == -1 || first > list->last) {
		t->unit = -1;
		return;
	}
	int32_t at = first, before = -1;
	while (list->slots[at].unit != id) {
		before = at;
		at = list->slots[at].next;
		if (at == -1) {
			t->unit = -1;
			return;
		}
	}
	if (before == -1)
		t->unit = list->slots[at].next;
	else
		list->slots[before].next = list->slots[at].next;
	list->slots[at].next = list->free_head;
	list->free_head = at;
	list->free_count += 1;
}

// The city whose area a tile is in, or none.
City* area_city(civ3::GameState& rules_state, Tile* t) {
	return static_cast<City*>(rules_state.city_list.object(t->city_area));
}
bool is_enemy(civ3::GameState& rules_state, City* city, Unit* u) {
	return static_cast<uint8_t>(
		       static_cast<uint32_t>(civ3::player(rules_state, city->owner)->is_enemy_unit(rules_state, u))) != 0;
}

// What a military unit's arrival or departure changes in the city on the
// tile (x, y), under a government whose military police count
// (Government+0x1ac): its happiness.
void police(civ3::GameState& rules_state, Unit* u, int32_t x, int32_t y) {
	if (u->attack_strength(rules_state) <= 0 && u->defence_strength(rules_state) <= 0)
		return;
	const int32_t government = civ3::player(rules_state, u->owner)->government;
	auto& g = rules_state.scenario.governments[government];
	if (g.military_police_limit <= 0) return;
	City* city = civ3::map::city_at(rules_state, x, y);
	if (!city) return;
	city->recompute_happiness(rules_state);
	city->assign_citizens(rules_state, 0);
}

// The popup's destructor as confirm_war inlines it: its choices' members'
// and its text's list's arena part's inlined.

} // namespace

// The escortees' chain is walked to its end, and the group's units from
// there, by the escorters' walk, whose index is the local the original
// keeps below its frame's top.
void civ3::Unit::set_state(civ3::GameState& rules_state, int32_t state) {
	Unit* u = this;
	int32_t at{};
	if (u->state == state) return;
	// The moves left are asked twice, as the original asks them.
	if (!civ3::net::is_multiplayer() && state != no_orders && inlined_moves_left(rules_state, u) <= 0 && u->container == -1 &&
	    state != Unit::auto_bombard && state != Unit::auto_air_bombard && state != Unit::auto_precision_strike && inlined_moves_left(rules_state, u) <= 0) {
		u->state = turn_done;
		return;
	}
	u->goto_x = -1;
	u->goto_y = -1;
	u->path_length = 0;
	if (state == no_orders) {
		if (u->state == Unit::go_to && u->owner == civ3::game::the_interface().screen_player()) {
			if (u->group_move) {
				Unit* top = u;
				while (top->escortee != -1) top = civ3::find_unit(rules_state, top->escortee);
				while (top) {
					const auto next = static_cast<int32_t>(
						static_cast<uint32_t>(top->escorters.next(&at, true)));
					if (civ3::net::is_multiplayer())
						the_mp_object().MpObject::send_leave_group(top->id);
					else
						top->leave_group(rules_state);
					top = next == -1 ? nullptr : civ3::find_unit(rules_state, next);
				}
			}
			civ3::game::the_interface().set_animating(true);
			if (!civ3::net::is_multiplayer())
				civ3::game::the_interface().show_tile(u->x, u->y);
			civ3::game::the_interface().run_animations();
			civ3::game::the_interface().set_animating(false);
			u->job = -1;
			u->state = no_orders;
			u->job_progress = 0;
			return;
		}
		if (u->unknown_24d) {
			u->animation.queued_kind = kind_idle;
		} else {
			u->animation.kind = Animation::idle;
			u->animation.queued_kind = kind_none;
		}
	}
	u->job_progress = 0;
	u->job = -1;
	u->state = state;
}

// The step's offsets are the locals at the top of the frame (the original's
// are 4 lower).
uint8_t civ3::Unit::pop_next_move(civ3::GameState& rules_state) {
	Unit* u = this;
	int32_t dx{};
	int32_t dy{};
	if (u->path_length <= 0) return 0;
	const int32_t direction = u->path[u->path_length - 1];
	if (civ3::game::player_is_human(rules_state, civ3::player(rules_state, u->owner)->id)) {
		Map* map = &rules_state.scenario.map;
		map::neighbor_offset(direction, &dx, &dy);
		const int32_t to_y = map->wrap_y(u->y + dy);
		const int32_t to_x = map->wrap_x(u->x + dx);
		if (rules_state.trade_net.movement_cost(rules_state, u->x, u->y, to_x, to_y, u, u->owner, path_cost_flags, direction, static_cast<PathStep*>(nullptr)) == -1)
			return 0;
	}
	map::neighbor_offset(direction, &dx, &dy);
	u->path_length = u->path_length - 1;
	return static_cast<uint8_t>(u->path[u->path_length]);
}

void civ3::Unit::may_declare_war(civ3::GameState& rules_state, int32_t player, bool in_territory) {
	Unit* u = this;
	if (player <= 0 || player == u->owner) return;
	if (!type_or_army_has(rules_state, u, UnitType::hidden_nationality)) {
		if (!civ3::net::is_multiplayer() || !civ3::game::player_is_human(rules_state, civ3::player(rules_state, u->owner)->id))
			civ3::player(rules_state, u->owner)->declare_war(rules_state, player, 0);
		if (in_territory) {
			for (int32_t p = 1; p < int32_t{Player::count}; ++p) {
				if (p == u->owner || p == player) continue;
				if (!(rules_state.game.player_bits & civ3::bit(civ3::player(rules_state, p)->id))) continue;
				const uint32_t treaty = civ3::player(rules_state, player)->treaties[p];
				if (treaty & 4 || treaty & 1)
					civ3::player(rules_state, p)->declare_war(rules_state, u->owner, player + 2);
			}
		}
	}
	civ3::player(rules_state, player)->relations[u->owner][Player::incidents] += 1;
}

bool civ3::Unit::confirm_war(civ3::GameState& rules_state, int32_t player, bool tell) {
	Unit* u = this;
	const int32_t owner = u->owner;
	if (civ3::player(rules_state, owner)->treaties[player] & 4) {
		const int32_t screen = civ3::game::the_interface().screen_player();
		if (tell && (screen == owner || screen == player)) {
			civ3::game::the_interface().redraw_explored_tile(u->x, u->y);
			civ3::game::the_interface().map_message(u->x, u->y, ::civ3::source_literals::str_noalliance_aggression.ptr(), 0);
		}
		return false;
	}
	if (u->has_ability(rules_state, static_cast<int32_t>(UnitType::hidden_nationality))) return true;
	if (player <= 0 || player == u->owner || civ3::player(rules_state, u->owner)->is_at_war_with(player) || u->owner != civ3::game::the_interface().screen_player()) return true;
	civ3::game::Popup popup(civ3::game::PopupKind::own);
	text_param(0, civ3::player(rules_state, player)->civ_adjective(rules_state));
	const int32_t government = civ3::player(rules_state, u->owner)->government;
	const uint32_t gender = static_cast<uint32_t>(civ3::player(rules_state, u->owner)->leader_gender(rules_state));
	text_param(1, civ3::biq::government::leader_title(rules_state, &rules_state.leader_titles, government, static_cast<int32_t>(gender)));
	popup.text(::source_literals::str_declare_war.ptr(), -1, nullptr, 0);
	if (static_cast<uint32_t>(popup.show()) != 0) {
		popup.end(civ3::game::PopupEnd::destruct);
		return false;
	}
	if (civ3::net::is_multiplayer()) the_mp_object().MpObject::send_war(u->owner, player);
	popup.end(civ3::game::PopupEnd::destruct);
	return true;
}

// The offsets and the walk's next slot are locals of the frame (the
// original's are 4 lower).
void civ3::Unit::update_sight(civ3::GameState& rules_state, bool hiding, bool from_previous, bool redraw) {
	Unit* u = this;
	int32_t dx{};
	int32_t dy{};
	int32_t next{};
	Map* map = &rules_state.scenario.map;
	const auto neighbour = [&](int32_t k, int32_t x, int32_t y) {
		map::neighbor_offset(k, &dx, &dy);
		const int32_t nx = map->wrap_x(x + dx);
		const int32_t ny = map->wrap_y(y + dy);
		return std::pair{nx, ny};
	};
	const auto on_map = [&](int32_t x, int32_t y) { return x >= 0 && x < map->width && y >= 0 && y < map->height; };
	const auto can_see = [&](Unit* v, int32_t x, int32_t y) { return v->can_see_tile(rules_state, x, y); };
	if (!hiding) {
		if (u->container != -1) return;
		for (int32_t k = 0; k < sight_tiles; ++k) {
			const auto [x, y] = neighbour(k, u->x, u->y);
			if (on_map(x, y) && can_see(u, x, y))
				civ3::player(rules_state, u->owner)->see_by_units(rules_state, x, y);
		}
	}
	for (int32_t k = 0; k < sight_tiles; ++k) {
		const bool previous = !hiding && from_previous;
		const auto [x, y] = neighbour(k, previous ? u->previous_x : u->x, previous ? u->previous_y : u->y);
		if (!on_map(x, y)) continue;
		if (hiding) {
			if (!can_see(u, x, y)) continue;
		} else if (!sees(rules_state, u->owner, x, y) || can_see(u, x, y)) {
			continue;
		}
		// The tile stays seen where another of the owner's units within 3
		// of it sees it.
		bool seen = false;
		for (int32_t n = 0; n < sight_tiles && !seen; ++n) {
			map::neighbor_offset(n & 0xffff, &dx, &dy);
			const int32_t sx = map->wrap_x(x + dx);
			const int32_t sy = map->wrap_y(y + dy);
			if (!on_map(sx, sy) || !rules_state.scenario.map.in_bounds(sx, sy)) continue;
			const units::Stack walk{&next};
			for (int32_t id = walk.first(rules_state, civ3::map::tile_at(rules_state, sx, sy)); id != -1; id = walk.after(rules_state)) {
				Unit* v = civ3::find_unit(rules_state, id);
				if (v && v->owner == u->owner && v != u && can_see(v, x, y)) {
					seen = true;
					break;
				}
			}
		}
		if (!seen) civ3::player(rules_state, u->owner)->unsee_by_units(rules_state, x, y);
	}
	if (redraw && u->owner == civ3::game::the_interface().screen_player()) civ3::game::the_interface().redraw_sight();
}

// The defender the stealth attack picks is in a local at the top of the
// frame, as the original keeps it. The calls are below the frame and the
// registers it saves, 0x14 bytes: the battle reads a local of its own frame
// that it may
// leave unset (fight.cpp's kind_at).
int32_t civ3::Unit::attack(civ3::GameState& rules_state, int32_t x, int32_t y, int32_t player, int32_t direction) {
	Unit* u = this;
	Unit* target_storage{};
	Unit*& target = target_storage;
	Tile* t = civ3::map::tile_at(rules_state, x, y);
	const auto territory = static_cast<uint8_t>(t->get_territory());
	u->may_declare_war(rules_state, player, (static_cast<uint8_t>(int32_t{territory} == player) != 0));
	if (u->owner == 0 && player == civ3::game::the_interface().screen_player()) {
		const auto reported =
			civ3::player(rules_state, civ3::game::the_interface().screen_player())->unknown_50[u->barbarian_tribe];
		if (!reported) {
			text_param(0, tribe_name(rules_state, u->barbarian_tribe));
			civ3::game::the_interface().map_message(u->x, u->y, ::source_literals::str_barbarian_attack.ptr(), 0);
			civ3::player(rules_state, civ3::game::the_interface().screen_player())->unknown_50[u->barbarian_tribe] = 1;
		}
	}
	if (civ3::net::is_multiplayer()) {
		u->attack_direction = direction;
		u->attack_target_x = x;
		u->attack_target_y = y;
		u->attack_target_holder = player;
		u->set_network_ready(false);
		if (civ3::game::player_is_human(rules_state, civ3::player(rules_state, u->owner)->id))
			the_mp_object().attacks.append(u->id);
		else if (civ3::net::is_multiplayer_host())
			the_mp_object().MpObject::send_attack(u->id, u->x, u->y, u->attack_direction);
		if (civ3::game::player_is_human(rules_state, civ3::player(rules_state, u->owner)->id)) the_mp_object().MpObject::fight_attacks(false);
		return 1;
	}
	target = nullptr;
	u->choose_stealth_target(rules_state, player, x, y, true, &target);
	if (target) platform::process::debug_output(civ3::host_text(::source_literals::str_assassin_target.ptr()));
	if (rules_state.scenario.fighter.fight(rules_state, u, direction, target))
		return u->after_win(rules_state, x, y, player);
	if (u->max_hit_points(rules_state) - u->damage <= 0) {
		if (civ3::map::tile_at(rules_state, x, y)->has_city())
			rules_state.palaces[player].earn_upgrade(palace_city_battle);
		return 0;
	}
	const int32_t owner = u->owner;
	if (owner != 0 && civ3::player(rules_state, owner)->difficulty <= battle_upgrade_difficulty)
		rules_state.palaces[owner].earn_upgrade(palace_camp);
	return 3;
}

void civ3::Unit::move(civ3::GameState& rules_state, int32_t x, int32_t y) {
	Unit* u = this;
	if (u->x == x && u->y == y) return;
	if (!rules_state.scenario.map.in_bounds(x, y)) u->update_sight(rules_state, true, false, true);
	u->previous_x = u->x;
	u->x = x;
	u->previous_y = u->y;
	u->y = y;
	u->job_progress = 0;
	u->job = -1;
	// Where it is drawn, in the map's pixels, unless the network game's
	// queue of moves holds it.
	Animation* a = &u->animation;
	const bool mp = civ3::net::is_multiplayer();
	if (mp ? !mp::move_queued(u->id) : a->holds_art != 0) {
		const int32_t px = static_cast<int32_t>(static_cast<uint32_t>(x) << 7) / 2, py = static_cast<int32_t>(static_cast<uint32_t>(y) << 6) / 2;
		a->x = px + 0x40;
		a->y = py + 0x20;
		a->to_x = px + 0x40;
		a->to_y = py + 0x20;
	}
	if (has(rules_state, u, UnitType::army)) {
		Unit* top = civ3::find_unit(rules_state, u->army_top_defender);
		if (top) top->animation.queued_kind = kind_idle;
	}
	if (rules_state.scenario.map.in_bounds(u->previous_x, u->previous_y)) {
		Tile* from = civ3::map::tile_at(rules_state, u->previous_x, u->previous_y);
		leave_tile(rules_state, u, from);
		if (from->city_area != -1) {
			City* city = area_city(rules_state, from);
			if (city && is_enemy(rules_state, city, u)) city->assign_citizens(rules_state, 0);
		}
		int32_t carried = civ3::scenario::unit_type(rules_state, u->type)->capacity;
		if (has(rules_state, u, UnitType::army) &&
		    civ3::player(rules_state, u->owner)->count_wonders_with_small_flag(rules_state, carries_one_more, nullptr) > 0)
			carried = carried + 1;
		if (carried > 0) {
			IdList* units = &rules_state.unit_list;
			for (int32_t id = 0; id <= units->last; ++id) {
				Unit* in = find_unit(units, id);
				if (!in || in->container != u->id) continue;
				if (in->state != sentry) in->set_state(rules_state, fortify);
				in->move(rules_state, x, y);
			}
		}
		Unit* holder = civ3::find_unit(rules_state, u->container);
		if (u->container != -1 && holder && (u->x != holder->x || u->y != holder->y))
			u->disembark(rules_state, static_cast<int32_t>(none), static_cast<int32_t>(none));
		police(rules_state, u, u->previous_x, u->previous_y);
	}
	if (!rules_state.scenario.map.in_bounds(u->x, u->y)) return;
	Tile* to = civ3::map::tile_at(rules_state, u->x, u->y);
	u->enter(rules_state, to);
	if (to->city_area != -1) {
		City* city = area_city(rules_state, to);
		if (city && is_enemy(rules_state, city, u)) {
			const uint32_t n = static_cast<uint32_t>(rules_state.scenario.map.neighbor_index(int32_t{city->x}, int32_t{city->y}, u->x, u->y, static_cast<int32_t>(city_ring)));
			city->stop_working_tile(rules_state, static_cast<int32_t>(n));
			city->assign_citizens(rules_state, 0);
		}
	}
	police(rules_state, u, u->x, u->y);
	if (to->has_colony()) {
		MapBuilding* colony{static_cast<MapBuilding*>(rules_state.colony_list.object(building_id(to)))};
		if (colony && u->owner != colony->owner) {
			civ3::player(rules_state, u->owner)->count_aggression(rules_state, static_cast<int32_t>(colony->owner), static_cast<int32_t>(aggression_taken));
			if (colony->owner == static_cast<uint32_t>(civ3::game::the_interface().screen_player())) {
				civ3::game::Popup form(civ3::game::PopupKind::shared);
				const auto resource = static_cast<int32_t>(to->get_resource());
				text_param(0, rules_state.scenario.resources[resource].name.ptr());
				const char* key = nullptr;
				if (civ3::player(rules_state, u->owner)->id == 0) {
					text_param(1, tribe_name(rules_state, u->barbarian_tribe));
					key = ::source_literals::str_colony_barbs.ptr();
				} else {
					Tile* here = map::tile_at(rules_state, u->x, u->y);
					const auto landmass = static_cast<int16_t>(here->get_landmass());
					City* near = civ3::map::nearest_city(rules_state, u->x, u->y, static_cast<int32_t>(colony->owner), int32_t{landmass}, static_cast<int32_t>(none), static_cast<int32_t>(none), nullptr);
					char* const name = near ? near->name.ptr()
					                           : civ3::the_text_buffer().check_ptr(rules_state.text_labels[static_cast<int32_t>(civ3::labels::no_city / 4)]);
					text_param(2, name);
					text_param(1, civ3::player(rules_state, u->owner)->civ_noun(rules_state));
					key = ::source_literals::str_colony_civ.ptr();
				}
				form.text(key, static_cast<int32_t>(none), nullptr, popup_flags());
				form.show();
			}
			colony->remove_colony(rules_state, true);
		}
	}
	// The airfield, the radar tower and the outpost of the tile at the
	// arguments' place.
	Tile* at = civ3::map::tile_at(rules_state, x, y);
	if (at->has_airfield(0)) {
		const int32_t owner = building_owner(rules_state, at);
		if (owner != u->owner) {
			civ3::player(rules_state, u->owner)->count_aggression(rules_state, owner, static_cast<int32_t>(aggression_taken));
			MapBuilding* base = static_cast<MapBuilding*>(rules_state.airbase_list.object(building_id(at)));
			if (base) {
				auto& j = rules_state.scenario.worker_jobs[airfield_job];
				if (civ3::player(rules_state, u->owner)->has_tech(rules_state, j.required_tech))
					base->transfer_airbase(rules_state, u->owner);
				else
					base->remove_airbase(rules_state, true);
			}
		}
	}
	if (at->has_radar(0)) {
		const int32_t owner = building_owner(rules_state, at);
		if (owner != u->owner) {
			civ3::player(rules_state, u->owner)->count_aggression(rules_state, owner, static_cast<int32_t>(aggression_taken));
			rules_state.scenario.map.remove_radar_tower(rules_state, x, y);
		}
	}
	if (at->has_outpost(0)) {
		const int32_t owner = building_owner(rules_state, at);
		if (owner != u->owner) {
			civ3::player(rules_state, u->owner)->count_aggression(rules_state, owner, static_cast<int32_t>(aggression_taken));
			rules_state.scenario.map.remove_outpost(rules_state, x, y);
		}
	}
	if (civ3::map::tile_at(rules_state, u->x, u->y)->has_camp(0) && u->owner != 0) {
		civ3::player(rules_state, u->owner)->capture_camp(rules_state, u->x, u->y);
		if (civ3::player(rules_state, u->owner)->difficulty <= camp_upgrade_difficulty)
			rules_state.palaces[u->owner].earn_upgrade(palace_camp);
		if (civ3::game::the_interface().screen_player() == u->owner && a->holds_art) {
			a->queued_kind = kind_9;
			a->direction = a->playing_direction;
		}
	}
	if (civ3::map::tile_at(rules_state, u->x, u->y)->has_goody_hut(0) && u->owner != 0)
		civ3::player(rules_state, u->owner)->take_goody_hut(rules_state, u->x, u->y, u);
	// A flag brought to its owner's capital.
	const uint32_t flags = rules_state.game.flags;
	if (u->captive_race != -1 && flags & capture_the_flag) {
		City* city = map::city_at(rules_state, u->x, u->y);
		if (city && city->id == civ3::player(rules_state, u->owner)->capital) {
			// The flag records push owner and coordinates as dwords (0x005bdf05, 0x005be1f8).
			rules_state.replay.add(rules_state, static_cast<uint8_t>(replay_flag), u->owner, u->x, u->y, nullptr, 0);
			if (u->owner == civ3::game::the_interface().screen_player()) {
				civ3::game::Popup form(civ3::game::PopupKind::shared);
				text_param(0, civ3::player(rules_state, flag_player(rules_state, u))->leader_name(rules_state));
				form.text(::source_literals::str_we_capture_flag.ptr(), static_cast<int32_t>(none), nullptr, popup_flags());
				form.show();
			} else if (flag_player(rules_state, u) == civ3::game::the_interface().screen_player() && !rules_state.scenario.game_setup.capture_any_flag) {
				civ3::game::Popup form(civ3::game::PopupKind::shared);
				text_param(0, civ3::player(rules_state, u->owner)->leader_name(rules_state));
				form.text(::source_literals::str_they_capture_flag.ptr(), static_cast<int32_t>(none), nullptr, popup_flags());
				form.show();
			}
			flag_home(rules_state, u);
		}
	}
	// A flag brought to a victory location.
	if (u->captive_race != -1 && rules_state.game.flags & return_the_flag) {
		IdList* places = &rules_state.victory_location_list;
		for (int32_t k = 0; k <= places->last; ++k) {
			MapBuilding* place(static_cast<MapBuilding*>(places->object(k)));
			if (!place || u->x != int32_t{place->x} ||
			    u->y != int32_t{place->y})
				continue;
			rules_state.replay.add(rules_state, static_cast<uint8_t>(replay_flag), u->owner, u->x, u->y, nullptr, 0);
			if (u->owner == civ3::game::the_interface().screen_player()) {
				civ3::game::Popup form(civ3::game::PopupKind::shared);
				text_param(0, type_name(rules_state, u->captive_type));
				form.text(::source_literals::str_we_returned_flag.ptr(), none, nullptr, popup_flags());
				form.show();
			} else if (flag_player(rules_state, u) == civ3::game::the_interface().screen_player()) {
				civ3::game::Popup form(civ3::game::PopupKind::shared);
				text_param(0, civ3::player(rules_state, u->owner)->leader_name(rules_state));
				text_param(1, type_name(rules_state, u->captive_type));
				form.text(::source_literals::str_they_returned_flag.ptr(), none, nullptr, popup_flags());
				form.show();
			}
			flag_home(rules_state, u);
			break;
		}
	}
	u->update_sight(rules_state, false, true, true);
}

// The step's offsets are locals near the top of the frame (the original's
// are 4 lower), and the calls below the original's frame. The argument slot
// of `fast` and of
// `no_ask` hold, once read, the caps lock key's state and whether the step
// animates, which nothing reads after the original.
int32_t civ3::Unit::step_toward(civ3::GameState& rules_state, int32_t direction, bool fast, uint32_t unused, bool no_ask) {
	Unit* u = this;
	(void)unused;
	int32_t dx{};
	int32_t dy{};
	if (fast && !rules_state.game.ai_patrol) return 0;
	if (civ3::net::is_multiplayer() && u->unknown_22c != 0) return 10;
	if (type_or_army_has(rules_state, u, UnitType::immobile) || direction == 0) return 1;
	const int32_t x = u->x, y = u->y;
	Map* map = &rules_state.scenario.map;
	map::neighbor_offset(direction, &dx, &dy);
	const int32_t nx = map->wrap_x(dx + x);
	const int32_t ny = map->wrap_y(dy + y);
	bool moved = false;
	if (!rules_state.scenario.map.in_bounds(nx, ny)) return 1;
	Tile* to = civ3::map::tile_at(rules_state, nx, ny);
	to->get_landmass();
	const int32_t occupier = map::occupier_at(rules_state, nx, ny, u->owner, false);
	const int32_t holder = map::holder_at(rules_state, nx, ny, u->owner, false);
	City* city = map::city_at(rules_state, nx, ny);
	const bool from_water = (civ3::map::tile_at(rules_state, x, y)->is_water() != 0);
	const bool to_water = (civ3::map::tile_at(rules_state, nx, ny)->is_water() != 0);
	const int32_t cls = civ3::scenario::unit_type(rules_state, u->type)->unit_class;
	Unit* transport = nullptr;
	if (!to_water) {
		if (!city && cls == UnitType::sea)
			return u->disembark_passengers(rules_state, nx, ny);
	} else if (cls == UnitType::land) {
		transport = u->select_transport(rules_state, nx, ny, !civ3::net::is_multiplayer() && !no_ask);
		if (!transport) return 1;
	}
	// Whether a player's units are allies of the unit's owner by the
	// scenario's alliances.
	const auto allied = [&](int32_t p) {
		biq::GameSetup* setup = &rules_state.scenario.game_setup;
		const auto alliance = [&](int32_t q) {
			return setup->civ_alliance(civ3::player(rules_state, q)->race);
		};
		if (!alliance(u->owner)) return false;
		const int32_t theirs = civ3::player(rules_state, p)->race;
		const int32_t ours = alliance(u->owner);
		return setup->civ_alliance(theirs) == ours;
	};
	bool attacked = false;
	bool walk = true;
	if (occupier != -1 && occupier != u->owner) {
		if (allied(occupier)) return 10;
		const auto r = static_cast<int32_t>(
			static_cast<uint32_t>(u->attack(rules_state, nx, ny, holder, direction)));
		attacked = true;
		if (civ3::net::is_multiplayer()) moved = true;
		if (r == 3) {
			u->moves_used = u->moves_used + rules_state.scenario.rules.road_movement_rate;
			walk = false;
		} else if (r != 2) {
			return moved ? 0 : 1;
		}
	} else if (holder != -1 && holder != u->owner) {
		if (allied(holder)) return 10;
		const auto territory = static_cast<uint8_t>(to->get_territory());
		u->may_declare_war(rules_state, holder, (static_cast<uint8_t>(int32_t{territory} == holder) != 0));
	}
	if (walk) {
		if (from_water == to_water)
			rules_state.scenario.fighter.apply_zone_of_control(rules_state, u, x, y, nx, ny);
		int32_t cost = rules_state.trade_net.movement_cost(rules_state, x, y, nx, ny, u, u->owner, step_cost_flags, direction, static_cast<PathStep*>(nullptr));
		const bool free = cost == 0;
		if (cost == -1) {
			if (u->can_move_to_adjacent_tile(rules_state, direction, false) != 0) return 1;
			cost = u->max_move_points(rules_state);
		}
		const int32_t road = rules_state.scenario.rules.road_movement_rate;
		if (attacked && cost <= road) cost = road;
		if (fast && cost == 0) cost = 1;
		moved = true;
		u->moves_used = u->moves_used + cost;
		if (from_water && !to_water && cls == UnitType::land) u->moves_used = u->max_move_points(rules_state);
		// Whether the screen player watches the step, and follows the unit,
		// by the game's preferences for its class: of its own units moved
		// by hand or not, of its enemies' and of the others'.
		const int32_t screen = civ3::game::the_interface().screen_player();
		bool animate = false;
		uint32_t follow = static_cast<uint32_t>(holder) & ~0xffu;
		if (u->is_visible_to(rules_state, screen, 1)) {
			Game* game = &rules_state.game;
			if (civ3::net::is_multiplayer()) game->debug_bits = game->debug_bits & ~network_cleared;
			const bool watched = (game->debug_bits & reveal_all) == reveal_all ||
			                     civ3::player(rules_state, screen)->sees_tile(rules_state, u->x, u->y) ||
			                     static_cast<uint8_t>(u->owner_on_military_map_of(rules_state, screen)) ||
			                     sees(rules_state, screen, nx, ny);
			if (watched) {
				const auto prefs = [&] {
					return rules_state.game.preferences_for(civ3::scenario::unit_type(rules_state, u->type)->unit_class);
				};
				uint32_t animate_bit, follow_bit;
				if (u->owner == civ3::game::the_interface().screen_player()) {
					const bool by_hand = u->state == no_orders && !fast;
					animate_bit = by_hand ? 8 : 9;
					follow_bit = by_hand ? 4 : 5;
				} else if (static_cast<uint8_t>(
							   static_cast<uint32_t>(civ3::player(rules_state, civ3::game::the_interface().screen_player())->is_enemy_unit(rules_state, u)))) {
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
		if (u->group_move) {
			biq::IntVector* ids = &u->escorters.ids;
			for (uint32_t k = 0; k < ids->size(); ++k) {
				if (u->escorters.first()[static_cast<int32_t>(k)] != -1) {
					animate = false;
					break;
				}
			}
		}
		if (animate) {
			Animation* a = &u->animation;
			a->queued_kind = kind_none;
			a->unknown_186 = 1;
			if (!free && !civ3::net::is_multiplayer() &&
			    civ3::game::the_interface().show_tile(x, y))
				civ3::game::the_interface().run_animations();
			if (sees(rules_state, civ3::game::the_interface().screen_player(), nx, ny)) {
				if (!sees(rules_state, civ3::game::the_interface().screen_player(), x, y)) u->unknown_24f = 1;
			} else if (sees(rules_state, civ3::game::the_interface().screen_player(), x, y)) {
				u->unknown_250 = 1;
			}
			u->unknown_1dc = 1;
			civ3::game::the_interface().collect_units();
			if (!free) {
				if (!civ3::net::is_multiplayer())
					u->animate_move(rules_state, x, y, direction, (follow & 0xff) != 0, false);
				else
					mp::queue_move(u->id, x, y, direction, static_cast<uint8_t>(follow), platform::timer::milliseconds());
			}
			u->unknown_1dc = 0;
			u->unknown_24f = 0;
			u->unknown_250 = 0;
			a->unknown_186 = 0;
			a->queued_kind = kind_idle;
		}
		City* taken = map::city_at(rules_state, nx, ny);
		if (taken && int32_t{taken->owner} != u->owner &&
		    civ3::player(rules_state, u->owner)->capture_city(rules_state, taken, u, true, false))
			return 0;
		u->move(rules_state, nx, ny);
		if (animate) {
			const bool own = civ3::game::player_is_human(rules_state, civ3::player(rules_state, u->owner)->id);
			bool run = false;
			if (own || free) {
				if (u->owner == civ3::game::the_interface().screen_player() && free && u->state != Unit::go_to && own && !u->automated) {
					if (!civ3::net::is_multiplayer())
						civ3::game::the_interface().show_tile(u->x, u->y);
					civ3::game::the_interface().set_animating(true);
					run = true;
				}
			} else {
				const int32_t left = u->max_move_points(rules_state) - u->moves_used;
				bool start = left <= 0;
				if (!start) {
					if (civ3::map::tile_at(rules_state, nx, ny)->has_units()) {
						start = true;
					} else if (!sees(rules_state, civ3::game::the_interface().screen_player(), nx, ny)) {
						Game* game = &rules_state.game;
						if (civ3::net::is_multiplayer()) game->debug_bits = game->debug_bits & ~network_cleared;
						start = (game->debug_bits & reveal_all) != reveal_all;
					}
				}
				if (start) {
					civ3::game::the_interface().set_animating(true);
					civ3::game::the_interface().collect_units();
					run = true;
				}
			}
			if (run) {
				civ3::game::the_interface().run_animations();
				civ3::game::the_interface().set_animating(false);
			}
		}
		u->ai_pillage(rules_state, nx, ny);
		if (u->can_perform_command(rules_state, command_redraw) &&
		    civ3::game::the_interface().unit_on_screen(u, 0, 0))
			civ3::game::the_interface().redraw_map();
	}
	if (transport) {
		u->container = transport->id;
		u->set_state(rules_state, fortify);
		if (type_has(rules_state, transport->type, UnitType::army)) transport->load_into_army(rules_state, u);
	}
	return moved ? 0 : 1;
}

namespace {

// The hit points left, from 0 to 9999, by which an escorter's attack is
// weighed.
int32_t hp_left(civ3::GameState& rules_state, Unit* u) {
	const int32_t left = u->max_hit_points(rules_state) - u->damage;
	return left < 0 ? 0 : left > most_points ? most_points : left;
}
// Whether an escorter on the unit's tile goes first: its attack by its hit
// points above the unit's, with moves left (more than none, or more than
// 9999 unclamped).
bool goes_first(civ3::GameState& rules_state, Unit* v, Unit* u) {
	if (v->x != u->x || v->y != u->y) return false;
	const int32_t mine = hp_left(rules_state, v), theirs = hp_left(rules_state, u);
	const auto ours = static_cast<int32_t>(static_cast<uint32_t>(u->attack_strength(rules_state)) * static_cast<uint32_t>(theirs));
	const auto its = static_cast<int32_t>(static_cast<uint32_t>(v->attack_strength(rules_state)) * static_cast<uint32_t>(mine));
	if (its <= ours) return false;
	const int32_t left = v->max_move_points(rules_state) - v->moves_used;
	return left >= 0 && (left > most_points || left > 0);
}

} // namespace

// The frame: what unit_holders_at finds of the tile, 0x14 below the entry
// esp, and the escorters' walk's cursor 0x18.
int32_t civ3::Unit::step(civ3::GameState& rules_state, int32_t direction, bool fast) {
	Unit* u = this;
	int32_t cursor{};
	TileHolders found_storage{};
	TileHolders* found = &found_storage;
	if (fast && !rules_state.game.ai_patrol) return 0;
	if (!civ3::net::is_multiplayer() && u->owner == civ3::game::the_interface().screen_player()) {
		const int32_t r = u->can_move_to_adjacent_tile(rules_state, direction, false);
		if (r == 9) {
			u->holders_toward(rules_state, direction, found);
			if (!u->confirm_war(rules_state, found->holder, true)) return 1;
		} else if (r != 0) {
			return 1;
		}
	}
	if (!u->group_move) {
		IdList* units = &rules_state.unit_list;
		for (auto id = u->next_escorter(&cursor, true); id != -1;
		     id = u->next_escorter(&cursor, false)) {
			Unit* v = find_unit(units, id);
			if (!v || !goes_first(rules_state, v, u)) continue;
			if (v->step_toward(rules_state, direction, fast, 0, false) != 0) return 1;
			return u->step_toward(rules_state, direction, fast, 0, false);
		}
	}
	return u->step_toward(rules_state, direction, fast, 0, false);
}

// The frame: what unit_holders_at finds of (x, y), 0x14 below the entry
// esp, and the escorters' walk's cursor 0x18. The city's teleport is asked
// of the unit, not of the escorter.
int32_t civ3::Unit::teleport(civ3::GameState& rules_state, int32_t x, int32_t y, Unit* telepad) {
	Unit* u = this;
	int32_t cursor{};
	TileHolders found_storage{};
	TileHolders* found = &found_storage;
	City* city = map::city_at(rules_state, x, y);
	if (!civ3::net::is_multiplayer() && u->owner == civ3::game::the_interface().screen_player()) {
		const int32_t r = u->can_teleport_to(rules_state, x, y);
		if (r == 9) {
			u->holders_at(rules_state, found, x, y);
			if (!u->confirm_war(rules_state, found->holder, true)) return 1;
		} else if (r != 0) {
			return 1;
		}
	}
	if (!u->group_move) {
		IdList* units = &rules_state.unit_list;
		for (auto id = u->next_escorter(&cursor, true); id != -1;
		     id = u->next_escorter(&cursor, false)) {
			Unit* v = find_unit(units, id);
			if (!v || !goes_first(rules_state, v, u)) continue;
			if (!(city && city->can_teleport(rules_state, u)) &&
			    !(telepad && telepad->can_carry_by_telepad(rules_state, v)))
				continue;
			if (v->teleport_to(rules_state, x, y, telepad) != 0) return 1;
			return u->teleport_to(rules_state, x, y, telepad);
		}
	}
	return u->teleport_to(rules_state, x, y, telepad);
}

// As the step's, where the teleport's differ: none onto water, no attack
// (onto another's units it counts as having attacked), the zone of control
// only from land, all its moves spent, the screen's start of a battle
// without a move's animation, and its turn done after. The calls are
// 0x30 deep, 0x34 from the war's declaration to the city's look-up.
int32_t civ3::Unit::teleport_to(civ3::GameState& rules_state, int32_t x, int32_t y, Unit* telepad) {
	Unit* u = this;
	if (civ3::net::is_multiplayer() && u->unknown_22c != 0) return 10;
	if (type_or_army_has(rules_state, u, UnitType::immobile)) return 1;
	bool moved = false;
	const int32_t from_x = u->x, from_y = u->y;
	City* to_city = map::city_at(rules_state, x, y);
	if (!rules_state.scenario.map.in_bounds(x, y)) return 1;
	if (telepad ? !telepad->can_carry_by_telepad(rules_state, u)
	            : !to_city || !to_city->can_teleport(rules_state, u))
		return 1;
	civ3::map::tile_at(rules_state, x, y)->get_landmass();
	const int32_t occupier = map::occupier_at(rules_state, x, y, u->owner, false);
	const int32_t holder = map::holder_at(rules_state, x, y, u->owner, false);
	City* city = map::city_at(rules_state, x, y);
	const bool from_water = (civ3::map::tile_at(rules_state, from_x, from_y)->is_water() != 0);
	if ((civ3::map::tile_at(rules_state, x, y)->is_water() != 0)) return 1;
	const int32_t cls = civ3::scenario::unit_type(rules_state, u->type)->unit_class;
	if (!city && cls == UnitType::sea)
		return u->disembark_passengers(rules_state, x, y);
	if (occupier != -1 && occupier != u->owner) {
		u->status |= has_attacked;
		civ3::net::is_multiplayer();
	} else if (holder != -1 && holder != u->owner) {
		const auto territory = static_cast<uint8_t>(civ3::map::tile_at(rules_state, x, y)->get_territory());
		u->may_declare_war(rules_state, holder, (static_cast<uint8_t>(int32_t{territory} == holder) != 0));
	}
	if (!from_water) rules_state.scenario.fighter.apply_zone_of_control(rules_state, u, from_x, from_y, x, y);
	u->moves_used = u->moves_used + u->max_move_points(rules_state);
	moved = true;
	if (from_water && civ3::scenario::unit_type(rules_state, u->type)->unit_class == UnitType::land) u->moves_used = u->max_move_points(rules_state);
	// Whether the screen player watches it, by the game's preferences for
	// its class: of its own units with no orders or not, of its enemies'
	// and of the others'. The original asks the preferences once more, for
	// the step's following of a unit, and drops the answer.
	bool animate = false;
	if (u->is_visible_to(rules_state, civ3::game::the_interface().screen_player(), 1)) {
		const int32_t screen = civ3::game::the_interface().screen_player();
		Game* game = &rules_state.game;
		if (civ3::net::is_multiplayer()) game->debug_bits = game->debug_bits & ~network_cleared;
		const bool watched = (game->debug_bits & reveal_all) == reveal_all ||
		                     civ3::player(rules_state, screen)->sees_tile(rules_state, u->x, u->y) ||
		                     static_cast<uint8_t>(u->owner_on_military_map_of(rules_state, screen)) ||
		                     sees(rules_state, civ3::game::the_interface().screen_player(), x, y);
		if (watched) {
			const auto prefs = [&] {
				return rules_state.game.preferences_for(civ3::scenario::unit_type(rules_state, u->type)->unit_class);
			};
			uint32_t bit;
			if (u->owner == civ3::game::the_interface().screen_player())
				bit = u->state == no_orders ? 8 : 9;
			else
				bit = civ3::player(rules_state, civ3::game::the_interface().screen_player())->is_enemy_unit(rules_state, u)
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
	if (u->group_move) {
		biq::IntVector* ids = &u->escorters.ids;
		for (uint32_t k = 0; k < ids->size(); ++k) {
			if (u->escorters.first()[static_cast<int32_t>(k)] != -1) {
				animate = false;
				break;
			}
		}
	}
	if (animate) {
		Animation* a = &u->animation;
		a->queued_kind = kind_none;
		a->unknown_186 = 1;
		if (sees(rules_state, civ3::game::the_interface().screen_player(), x, y)) {
			if (!sees(rules_state, civ3::game::the_interface().screen_player(), from_x, from_y)) u->unknown_24f = 1;
		} else if (sees(rules_state, civ3::game::the_interface().screen_player(), from_x, from_y)) {
			u->unknown_250 = 1;
		}
		u->unknown_1dc = 1;
		civ3::game::the_interface().collect_units();
		u->unknown_1dc = 0;
		u->unknown_24f = 0;
		u->unknown_250 = 0;
		a->unknown_186 = 0;
		a->queued_kind = kind_idle;
	}
	City* taken = map::city_at(rules_state, x, y);
	if (taken && int32_t{taken->owner} != u->owner &&
	    civ3::player(rules_state, u->owner)->capture_city(rules_state, taken, u, true, false))
		return 0;
	u->move(rules_state, x, y);
	if (animate && u->owner == civ3::game::the_interface().screen_player() && u->state != Unit::go_to && civ3::game::player_is_human(rules_state, civ3::player(rules_state, u->owner)->id) && !u->automated) {
		if (!civ3::net::is_multiplayer())
			civ3::game::the_interface().show_tile(u->x, u->y);
		civ3::game::the_interface().set_animating(true);
		civ3::game::the_interface().run_animations();
		civ3::game::the_interface().set_animating(false);
	}
	if (u->can_perform_command(rules_state, command_redraw) &&
	    civ3::game::the_interface().unit_on_screen(u, 0, 0))
		civ3::game::the_interface().redraw_map();
	u->set_state(rules_state, turn_done);
	if (telepad) {
		const int32_t worn = telepad->damage + 1;
		telepad->damage = worn < 0 ? 0 : worn;
	} else if (to_city) {
		to_city->count_teleport(u);
	}
	return moved ? 0 : 1;
}

