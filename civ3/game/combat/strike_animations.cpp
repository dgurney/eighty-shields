// The launch, missile flight and SDI interception.

#include "civ3/engine/unit_art.h"
#include "civ3/game/interface.h"
#include "civ3/engine/state.h"
#include "civ3/globals.h"
#include "civ3/game/int_vector.h"
#include "civ3/game/map_queries.h"
#include "civ3/engine/animation.h"
#include "civ3/engine/files.h"
#include "civ3/engine/window.h"
#include "civ3/net/multiplayer.h"
#include "civ3/game/scenario.h"
#include "civ3/crt/runtime.h"
#include "civ3/exe_names.h"
#include "civ3/net/poll.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/game.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/sight.h"
#include "civ3/game/tile.h"
#include "civ3/game/tile_effect.h"
#include "civ3/game/unit.h"
#include "civ3/game/state.h"

#include <cstdlib>

namespace {
namespace source_literals {

CIV3_STRING(str_sam_animation, "Art\\Animations\\SAM\\SAM.ini");
CIV3_STRING(str_sdi_animation, "Art\\Animations\\SDI\\SDI.ini");

} // namespace source_literals
} // namespace

namespace {

using civ3::Animation;
using civ3::Map;
using civ3::Player;
using civ3::Unit;
using civ3::PointerVector;
uint32_t preferences(civ3::GameState& rules_state, Unit* u) {
	civ3::biq::UnitType* type = &rules_state.scenario.unit_types[u->type];
	return rules_state.game.preferences_for(type->unit_class);
}
void running(bool value) { civ3::game::the_interface().set_animating(value); }
void show(int32_t x, int32_t y) {
	if (!civ3::net::is_multiplayer())
		civ3::game::the_interface().show_tile(x, y);
}
void wait(uint32_t ms) {
	if (!civ3::net::is_multiplayer()) civ3::game::the_interface().wait(static_cast<int32_t>(ms), 0);
}
void play(Unit* u, uint32_t kind) {
	civ3::game::the_interface().play_unit(u, static_cast<int32_t>(kind), 0);
}
// The animation setters add the half-tile after the original's signed
// division. Keep its shifts in 32 bits, including across a map's seam.
int32_t pixel(int32_t coordinate, uint32_t shift) { return static_cast<int32_t>(static_cast<uint32_t>(coordinate) << shift) / 2; }
void position(Animation* a, int32_t x, int32_t y) {
	a->x = pixel(x, 7) + 64;
	a->y = pixel(y, 6) + 32;
}
void destination(Animation* a, int32_t x, int32_t y) {
	a->to_x = pixel(x, 7) + 64;
	a->to_y = pixel(y, 6) + 32;
}
void finish_motion(civ3::GameState& rules_state, Unit* u) {
	while (!u->animation.summary()->AnimationSummary::complete()) {
		const int32_t hp = static_cast<int32_t>(static_cast<uint32_t>(u->max_hit_points(rules_state)) - static_cast<uint32_t>(u->damage));
		if (hp <= 0) break;
		civ3::game::the_interface().run_animations();
	}
}
void reveal(civ3::GameState& rules_state, Unit* u, int32_t x, int32_t y) {
	int32_t dx{}, dy_storage{};
	int32_t& dy = dy_storage;
	for (int32_t i = 0; i < 9; ++i) {
		civ3::map::neighbor_offset(i, &dx, &dy);
		const int32_t nx = rules_state.scenario.map.wrap_x(x + dx);
		const int32_t ny = rules_state.scenario.map.wrap_y(y + dy);
		if (rules_state.scenario.map.in_bounds(nx, ny))
			civ3::player(rules_state, u->owner)->see_by_units(rules_state, nx, ny);
	}
	civ3::game::the_interface().redraw_sight();
}
int32_t centered(int32_t value, int32_t dimension) {
	return value > dimension / 2 ? value - dimension : value < -(dimension / 2) ? value + dimension : value;
}
int32_t approach_y(civ3::GameState& rules_state, int32_t from, int32_t to) {
	const int32_t height = rules_state.scenario.map.height;
	return to < height / 2 && from >= height / 2 && from - to > 2 ? to + height : to;
}

// The animation's place and target of the map's pixels (px, py), as the
// original calls them, and the tile's pixels that it passes them.
void place(Animation* a, int32_t px, int32_t py) {
	a->set_position(px, py);
}
void aim(Animation* a, int32_t px, int32_t py) {
	a->set_target(px, py);
}
constexpr int32_t walk = 1, hit = 9;
int32_t distance(Animation* a) {
	return std::abs(a->to_y - a->y) + std::abs(a->to_x - a->x);
}

void end_drop(Unit* u) {
	u->animation.kind = 0;
	u->animation.queued_kind = Animation::idle;
}
void forget_drop(civ3::GameState& rules_state, Unit* u, int32_t x, int32_t y) {
	u->unknown_24e = 0;
	civ3::game::the_interface().clear_battle_units();
	civ3::game::the_interface().show_battle(false);
	u->update_strike_sight(rules_state, x, y);
}
} // namespace

// 0x005c7e90: Revoke temporary strike visibility around (x, y) if no friendly unit still sees each tile.
void civ3::Unit::update_strike_sight(civ3::GameState& rules_state, int32_t x, int32_t y) {
	Unit* u = this;
	int32_t dx{};
	int32_t dy{};
	int32_t next{};
	Map* map = &rules_state.scenario.map;
	IdList* units = &rules_state.unit_list;
	TileUnits* list = &rules_state.tile_units;
	const auto on_map = [&](int32_t tx, int32_t ty) { return tx >= 0 && tx < map->width && ty >= 0 && ty < map->height; };
	const auto index = [&](int32_t tx, int32_t ty) {
		return (static_cast<uint32_t>(map->width >> 1) * static_cast<uint32_t>(ty) + ((static_cast<uint32_t>(tx) & 0xFFFF) >> 1)) & 0xFFFF;
	};
	// Whether a unit of the owner's other than u near (tx, ty) sees the tile.
	const auto seen_by_another = [&](int32_t tx, int32_t ty) {
		for (int32_t k = 0; k < 0x31; ++k) {
			map::neighbor_offset(k, &dx, &dy);
			const int32_t mx = map->wrap_x(tx + dx);
			const int32_t my = map->wrap_y(ty + dy);
			if (!on_map(mx, my) || !map->in_bounds(mx, my)) continue;
			Tile* t = map->tile(rules_state, index(mx, my));
			int32_t id = list->get(static_cast<int32_t>(t->get_unit()), &next);
			while (id != -1) {
				Unit* other(static_cast<Unit*>(units->object(id)));
				if (other && other->owner == u->owner && other != u && other->can_see_tile(rules_state, tx, ty)) return true;
				const int32_t slot = next;
				if (list->slots && slot >= 0 && slot <= list->last) {
					TileUnitSlot* s = &list->slots[slot];
					next = s->next;
					id = s->unit;
				} else {
					next = -1;
					id = list->no_unit;
				}
			}
		}
		return false;
	};
	for (int32_t i = 0; i < 9; ++i) {
		map::neighbor_offset(i, &dx, &dy);
		const int32_t nx = map->wrap_x(x + dx);
		const int32_t ny = map->wrap_y(y + dy);
		if (!on_map(nx, ny)) continue;
		const int32_t owner = u->owner;
		uint32_t seen = map->tile(rules_state, index(nx, ny))->visible[0];
		seen |= map::tile_at(rules_state, nx, ny)->visible[1];
		seen |= map::tile_at(rules_state, nx, ny)->visible[2];
		seen |= map::tile_at(rules_state, nx, ny)->visible_by_recon;
		if (!(seen & (1u << (static_cast<uint32_t>(civ3::player(rules_state, owner)->id) & 31)))) continue;
		if (u->can_see_tile(rules_state, nx, ny) || seen_by_another(nx, ny)) continue;
		civ3::player(rules_state, u->owner)->unsee_by_units(rules_state, nx, ny);
	}
	civ3::game::the_interface().redraw_sight();
}

void civ3::Unit::animate_nuke_launch(civ3::GameState& rules_state) {
	Unit* u = this;
	Animation* a = &u->animation;
	if (!(preferences(rules_state, u) & 0x400) || !static_cast<uint8_t>(a->has_launch())) return;
	if (a->holds_art) {
		a->direction = 5;
		play(u, 10);
	}
	running(false);
	civ3::game::the_interface().show_battle(true);
	u->unknown_24e = 1;
	civ3::game::the_interface().add_battle_unit(u);
	running(true);
	const int32_t y = u->y - 2;
	int32_t top = civ3::game::the_interface().screen_tiles().top;
	const int32_t height = rules_state.scenario.map.height;
	if (top >= height / 2 && y < height / 2 && top - y > 2) top -= height;
	position(a, u->x, y);
	destination(a, u->x, top);
	a->direction = 5;
	finish_motion(rules_state, u);
}

void civ3::Unit::animate_cruise_missile(civ3::GameState& rules_state, int32_t x, int32_t y) {
	Unit* u = this;
	int32_t dx{};
	int32_t dy{};
	if (!(preferences(rules_state, u) & 0x400)) {
		show(x, y);
		reveal(rules_state, u, x, y);
		u->update_strike_sight(rules_state, x, y);
		running(true);
		wait(200);
		running(false);
		return;
	}
	const int32_t direction = map::direction(rules_state, x - u->x, y - u->y);
	map::neighbor_offset(direction, &dx, &dy);
	const int32_t step_x = dx, step_y = dy;
	int32_t from_x = rules_state.scenario.map.wrap_x(x - 2 * step_x);
	int32_t from_y = rules_state.scenario.map.wrap_y(y - 2 * step_y);
	Map* map = &rules_state.scenario.map;
	const bool near = std::abs(centered(x, map->width) - centered(u->x, map->width)) < 3 &&
	                  std::abs(centered(y, map->height) - centered(u->y, map->height)) < 3;
	if (near) {
		from_x = map->wrap_x(from_x + step_x);
		from_y = map->wrap_y(from_y + step_y);
	}
	running(true);
	show(x, y);
	civ3::game::the_interface().run_animations();
	reveal(rules_state, u, x, y);
	const int32_t old_x = u->x, old_y = u->y;
	u->x = from_x;
	u->y = from_y;
	Animation* a = &u->animation;
	if (a->holds_art) position(a, from_x, from_y);
	civ3::game::the_interface().show_battle(true);
	u->unknown_24e = 1;
	civ3::game::the_interface().add_battle_unit(u);
	const auto step = [&] {
		const int32_t nx = map->wrap_x(from_x + step_x);
		const int32_t ny = map->wrap_y(from_y + step_y);
		u->animate_move(rules_state, from_x, from_y, direction, a->holds_art != 0, false);
		from_x = nx;
		from_y = ny;
		u->x = nx;
		u->y = ny;
	};
	if (!near) step();
	step();
	if (a->holds_art) {
		play(u, 3);
		a->direction = 5;
		if (!static_cast<uint8_t>(a->show_attack_once())) play(u, 6);
	}
	u->unknown_24e = 0;
	// int_copy(end, end, first) copies nothing; the ints' destroy is empty.
	civ3::game::the_interface().clear_battle_units();
	civ3::game::the_interface().show_battle(false);
	if (static_cast<uint8_t>(a->show_attack_once())) {
		u->spent = 1;
		civ3::game::the_interface().forget_unit(u);
	} else {
		wait(250);
	}
	u->x = old_x;
	u->y = old_y;
	u->update_strike_sight(rules_state, x, y);
	running(false);
}

void civ3::Unit::animate_sdi(civ3::GameState& rules_state, int32_t x, int32_t y) {
	Unit* u = this;
	int32_t center_x = (civ3::game::the_interface().screen_tiles().left + civ3::game::the_interface().screen_tiles().right) / 2;
	const int32_t center_y = (civ3::game::the_interface().screen_tiles().top + civ3::game::the_interface().screen_tiles().bottom) / 2;
	if ((center_x & 1) != (center_y & 1)) center_x += (center_y & 1) ? 1 : -1;
	// The effect's animation, a local of the frame made here.
	ZeroFilled<Animation> effect_storage;
	Animation* effect = effect_storage.get();
	if (!(preferences(rules_state, u) & 0x400)) {
		show(x, y);
		reveal(rules_state, u, x, y);
		u->update_strike_sight(rules_state, x, y);
		running(true);
		wait(200);
		running(false);
	} else {
		civ3::the_unit_art().load_animation(::source_literals::str_sdi_animation.ptr(), effect, 0, ~0u, 1, true);
		position(effect, x, y - 2);
		destination(effect, x, y - 2);
		effect->direction = 5;
		effect->tile_x = x;
		effect->tile_y = y;
		civ3::game::the_interface().add_battle_effect(effect);
		show(x, y);
		running(true);
		civ3::game::the_interface().run_animations();
		running(false);
		reveal(rules_state, u, x, y);
		u->unknown_24e = 1;
		civ3::game::the_interface().add_battle_unit(u);
		civ3::game::the_interface().show_battle(true);
		running(true);
		int32_t from_y = y < 0 ? 0 : civ3::game::the_interface().screen_tiles().top;
		if ((static_cast<uint32_t>(x) + static_cast<uint32_t>(y)) & 1) from_y = y + 1;
		Animation* a = &u->animation;
		position(a, x, from_y);
		destination(a, x, approach_y(rules_state, from_y, y - 3));
		const int32_t old_x = u->x, old_y = u->y;
		u->x = x;
		u->y = from_y;
		a->direction = 4;
		finish_motion(rules_state, u);
		effect->queued_kind = 6;
		destination(a, x, approach_y(rules_state, from_y, y - 2));
		finish_motion(rules_state, u);
		static_cast<civ3::UnitTypeArt*>(a->info)->stop_sound(2, a);
		a->queued_kind = 9;
		destination(a, x, approach_y(rules_state, from_y, y));
		a->direction = 5;
		a->unknown_186 = 1;
		play(u, 9);
		a->unknown_186 = 0;
		a->unknown_184 = 0;
		u->x = old_x;
		u->y = old_y;
		civ3::game::the_interface().clear_battle_units();
		u->unknown_24e = 0;
		civ3::game::the_interface().show_battle(false);
		show(center_x, center_y);
		civ3::game::the_interface().run_animations();
		running(false);
		u->update_strike_sight(rules_state, x, y);
		civ3::game::the_interface().clear_battle_effects();
		civ3::the_unit_art().release_animation(effect);
	}
}

// Animate an air drop flight onto (x, y) and restore camera and unit position.
void civ3::Unit::animate_air_drop(civ3::GameState& rules_state, int32_t x, int32_t y) {
	Unit* u = this;
	int32_t step_dy{};
	int32_t near_dx{};
	int32_t near_dy{};
	int32_t step_dx{};
	Map* map = &rules_state.scenario.map;
	const int32_t top = civ3::game::the_interface().screen_tiles().top, bottom = civ3::game::the_interface().screen_tiles().bottom;
	int32_t centre_x = (civ3::game::the_interface().screen_tiles().right + civ3::game::the_interface().screen_tiles().left) / 2;
	const int32_t centre_y = (top + bottom) / 2;
	if ((centre_x & 1) != (centre_y & 1)) {
		if (centre_x & 1) --centre_x;
		if (centre_y & 1) ++centre_x;
	}
	const int32_t direction = static_cast<int32_t>(
		static_cast<uint32_t>(map::direction(rules_state, x - u->x, y - u->y)));
	const auto offset = [&](int32_t n, int32_t& dx, int32_t& dy) {
		map::neighbor_offset(n, &dx, &dy);
		return std::pair{dx, dy};
	};
	auto [dx, dy] = offset(direction, step_dx, step_dy);
	int32_t from_x = map->wrap_x(static_cast<int32_t>(static_cast<uint32_t>(x) - static_cast<uint32_t>(dx) * 2));
	int32_t from_y = map->wrap_y(static_cast<int32_t>(static_cast<uint32_t>(y) - static_cast<uint32_t>(dy) * 2));
	bool near = false;
	if (std::abs(centered(x, map->width) - centered(u->x, map->width)) <= 2 &&
	    std::abs(centered(y, map->height) - centered(u->y, map->height)) <= 2) {
		const auto [nx, ny] = offset(direction, near_dx, near_dy);
		from_x = map->wrap_x(from_x + nx);
		from_y = map->wrap_y(from_y + ny);
		near = true;
	}
	running(true);
	show(x, y);
	civ3::game::the_interface().run_animations();
	reveal(rules_state, u, x, y);
	const int32_t home_x = u->x, home_y = u->y;
	u->x = from_x;
	u->y = from_y;
	Animation* a = &u->animation;
	if (a->holds_art) a->set_position(pixel(from_x, 7), pixel(from_y, 6));
	civ3::game::the_interface().show_battle(true);
	u->unknown_24e = 1;
	civ3::game::the_interface().add_battle_unit(u);
	// A step's animation from the unit's place, and its next place; the
	// original reads the next tile's three where the screen's player sees
	// the unit's, and keeps none of it.
	const auto step = [&] {
		const auto [sx, sy] = offset(direction, near_dx, near_dy);
		const int32_t to_x = map->wrap_x(u->x + sx);
		const int32_t to_y = map->wrap_y(u->y + sy);
		const int32_t ux = u->x, uy = u->y;
		const auto index = [&](int32_t tx, int32_t ty) {
			return static_cast<int32_t>((static_cast<uint32_t>(map->width >> 1) * static_cast<uint32_t>(ty) + ((static_cast<uint32_t>(tx) & 0xFFFF) >> 1)) & 0xFFFF);
		};
		Player* screen = civ3::player(rules_state, static_cast<uint32_t>(civ3::game::the_interface().screen_player()));
		uint32_t seen = map->tile(rules_state, index(ux, uy))->visible[0];
		seen |= map::tile_at(rules_state, ux, uy)->visible[1];
		seen |= map::tile_at(rules_state, ux, uy)->visible[2];
		seen |= map::tile_at(rules_state, ux, uy)->visible_by_recon;
		if (seen & (1u << (static_cast<uint32_t>(screen->id) & 31))) {
			map->tile(rules_state, index(to_x, to_y));
			for (int k = 0; k < 3; ++k) map::tile_at(rules_state, to_x, to_y);
		}
		u->animate_move(rules_state, ux, uy, direction, a->holds_art != 0, false);
		u->x = to_x;
		u->y = to_y;
	};
	if (!near) step();
	step();
	if (a->holds_art) play(u, 0xc);
	u->x = home_x;
	u->y = home_y;
	if (a->holds_art) {
		a->set_position(pixel(home_x, 7), pixel(home_y, 6));
		destination(a, u->x, u->y);
		end_drop(u);
	}
	forget_drop(rules_state, u, x, y);
	show(centre_x, centre_y);
	running(false);
}

// Animate a paradrop onto (x, y).
void civ3::Unit::animate_paradrop(civ3::GameState& rules_state, int32_t x, int32_t y) {
	Unit* u = this;
	running(true);
	show(x, y);
	civ3::game::the_interface().run_animations();
	reveal(rules_state, u, x, y);
	const int32_t home_x = u->x, home_y = u->y;
	Animation* a = &u->animation;
	if (a->holds_art) {
		a->set_position(pixel(x, 7), pixel(y, 6));
		destination(a, x, y);
	}
	civ3::game::the_interface().show_battle(true);
	u->unknown_24e = 1;
	civ3::game::the_interface().add_battle_unit(u);
	if (a->holds_art) {
		a->direction = 5;
		play(u, 0xc);
	}
	end_drop(u);
	wait(0xc8);
	u->x = home_x;
	u->y = home_y;
	forget_drop(rules_state, u, x, y);
	running(false);
}

// 0x005cb990: Fly a strike unit one step and trigger `effect`'s hit animation partway across.
void civ3::Unit::animate_strike_flight(civ3::GameState& rules_state, int32_t x, int32_t y, int32_t direction, Animation* effect, bool follow) {
	Unit* u = this;
	int32_t dx{};
	int32_t dy{};
	map::neighbor_offset(direction, &dx, &dy);
	Map* map = &rules_state.scenario.map;
	int32_t to_x = map->wrap_x(dx + x);
	int32_t to_y = map->wrap_y(dy + y);
	if (!follow) return;
	const int32_t real_x = to_x, real_y = to_y;
	if (!u->moving) civ3::game::the_interface().add_moving(u);
	u->moving = 1;
	bool wrapped = false;
	const int32_t width = map->width, half_width = width / 2;
	if (to_x >= half_width ? x < half_width && to_x - x > 2 : x >= half_width && x - to_x > 2) {
		to_x = to_x >= half_width ? to_x - width : to_x + width;
		wrapped = true;
	}
	const int32_t height = map->height, half_height = height / 2;
	if (to_y >= half_height ? y < half_height && to_y - y > 2 : y >= half_height && y - to_y > 2) {
		to_y = to_y >= half_height ? to_y - height : to_y + height;
		wrapped = true;
	}
	Animation* a = &u->animation;
	aim(a, pixel(to_x, 7), pixel(to_y, 6));
	a->queued_kind = walk;
	a->direction = map::direction(rules_state, to_x - x, to_y - y);
	const int32_t start = distance(a);
	bool hit_queued = false;
	for (int32_t turns = 0; civ3::game::the_interface().moving_count() > 0;) {
		if (civ3::net::is_multiplayer() && turns >= 400) break;
		++turns;
		if (distance(a) <= start * 3 / 4 && !hit_queued) {
			effect->unknown_184 = 1;
			effect->tile_x = real_x;
			effect->tile_y = real_y;
			effect->queued_kind = hit;
			hit_queued = true;
		}
		civ3::game::the_interface().run_animations();
		if (civ3::net::is_multiplayer()) {
			civ3::net::poll();
			civ3::engine::pump_mouse();
			civ3::engine::pump_keyboard();
		}
	}
	if (!wrapped) return;
	aim(a, pixel(real_x, 7), pixel(real_y, 6));
	place(a, pixel(real_x, 7), pixel(real_y, 6));
}

// 0x005ca860: Animate an air strike flyover and hit effect on (x, y).
void civ3::Unit::animate_strike(civ3::GameState& rules_state, int32_t x, int32_t y) {
	Unit* u = this;
	// The original's path is MAX_PATH bytes. The INI's path names the unit
	// icons' folder line twice, and a line is up to TextReader::line_max - 1
	// bytes, so this one holds Art\Units\, both, \, .INI and the NUL.
	civ3::FixedString<sizeof("Art\\Units\\\\.INI") + 2 * (civ3::TextReader::line_max - 1)> path{};
	int32_t offset_a{}, offset_b_storage{};
	int32_t& offset_b = offset_b_storage;
	int32_t step_dx{}, step_dy_storage{};
	int32_t& step_dy = step_dy_storage;
	int32_t centre_x = (civ3::game::the_interface().screen_tiles().right + civ3::game::the_interface().screen_tiles().left) / 2;
	const int32_t centre_y =
	    (civ3::game::the_interface().screen_tiles().top + civ3::game::the_interface().screen_tiles().bottom) / 2;
	if ((centre_x & 1) != (centre_y & 1)) {
		if (centre_x & 1) --centre_x;
		if (centre_y & 1) ++centre_x;
	}
	// The effect's animation, a local of the frame made here.
	ZeroFilled<Animation> effect_storage;
	Animation* effect = effect_storage.get();
	if (!(preferences(rules_state, u) & 0x400)) {
		show(x, y);
		reveal(rules_state, u, x, y);
		u->update_strike_sight(rules_state, x, y);
		running(true);
		wait(200);
		running(false);
		return;
	}
	const int32_t direction =
	    map::direction(rules_state, x - u->x, y - u->y);
	map::neighbor_offset(direction, &offset_b, &offset_a);
	Map* map = &rules_state.scenario.map;
	const int32_t from_x = map->wrap_x(x - 2 * offset_b);
	const int32_t from_y = map->wrap_y(y - 2 * offset_a);
	const int32_t owner = u->owner;
	rules_state.scenario.animation_path(rules_state, u, civ3::player(rules_state, owner)->era, path.ptr(), owner);
	civ3::the_unit_art().load_animation(path.ptr(), effect, 0, ~0u, 1, true);
	effect->unknown_184 = 0;
	place(effect, pixel(x, 7), pixel(y, 6));
	aim(effect, pixel(x, 7), pixel(y, 6));
	effect->direction = direction;
	civ3::game::the_interface().add_battle_effect(effect);
	show(x, y);
	running(true);
	civ3::game::the_interface().run_animations();
	running(false);
	reveal(rules_state, u, x, y);
	u->unknown_24e = 1;
	civ3::game::the_interface().add_battle_unit(u);
	civ3::game::the_interface().show_battle(true);
	Animation* a = &u->animation;
	place(a, pixel(from_x, 7), pixel(from_y, 6));
	const int32_t old_x = u->x, old_y = u->y;
	u->x = from_x;
	u->y = from_y;
	// Each step's tile, from where the unit is, by the original's inlined
	// wraps; the step's offsets asked anew each time.
	const auto next = [&] {
		map::neighbor_offset(direction, &step_dx, &step_dy);
		return std::pair{map->wrap_x(u->x + step_dx),
		                 map->wrap_y(u->y + step_dy)};
	};
	const auto [x1, y1] = next();
	u->animate_move(rules_state, from_x, from_y, direction, a->holds_art != 0, false);
	u->x = x1;
	u->y = y1;
	u->animate_strike_flight(rules_state, x1, y1, direction, effect, a->holds_art != 0);
	const auto [x2, y2] = next();
	u->x = x2;
	u->y = y2;
	u->animate_move(rules_state, x2, y2, direction, a->holds_art != 0, false);
	const auto [x3, y3] = next();
	u->x = x3;
	u->y = y3;
	map::neighbor_offset(direction, &step_dx, &step_dy);
	u->animate_move(rules_state, x3, y3, direction, a->holds_art != 0, false);
	u->unknown_24e = 0;
	// int_copy(end, end, first) copies nothing; the ints' destroy is empty.
	civ3::game::the_interface().clear_battle_units();
	civ3::game::the_interface().show_battle(false);
	u->y = old_y;
	u->x = old_x;
	place(a, pixel(old_x, 7), pixel(old_y, 6));
	aim(a, pixel(u->x, 7), pixel(u->y, 6));
	running(true);
	wait(250);
	if (u->owner == civ3::game::the_interface().screen_player()) {
		show(centre_x, centre_y);
		civ3::game::the_interface().run_animations();
	}
	running(false);
	u->update_strike_sight(rules_state, x, y);
	civ3::game::the_interface().clear_battle_effects();
	civ3::the_unit_art().release_animation(effect);
}

// 0x005caf80: Spawn a bombardment hit or miss tile effect on (x, y).
void civ3::Unit::bombard_animation(civ3::GameState& rules_state, int32_t x, int32_t y, bool hit) {
	Unit* u = this;
	if (!(preferences(rules_state, u) & 0x400)) return;
	Animation* a = &u->animation;
	if (static_cast<uint8_t>(a->show_attack_once())) return;
	biq::UnitType* type = &rules_state.scenario.unit_types[u->type];
	if (!type->bombard_effects) return;
	Map* map = &rules_state.scenario.map;
	const int32_t screen = civ3::game::the_interface().screen_player();
	const auto index = [&] { return (static_cast<uint32_t>(map->width >> 1) * static_cast<uint32_t>(y) + ((static_cast<uint32_t>(x) & 0xFFFF) >> 1)) & 0xFFFF; };
	uint32_t seen = map->tile(rules_state, index())->visible[0];
	seen |= map->tile(rules_state, index())->visible[1];
	seen |= map::tile_at(rules_state, x, y)->visible[2];
	seen |= map::tile_at(rules_state, x, y)->visible_by_recon;
	if (!(seen & (1u << (static_cast<uint32_t>(civ3::player(rules_state, screen)->id) & 31)))) return;
	void* const block = civ3::crt::operator_new(uint32_t{sizeof(TileEffect)});
	TileEffect* const at = block ? new (block) TileEffect : nullptr;
	TileEffect* e = at;
	const auto draw = [&] { return static_cast<int32_t>(civ3::crt::rand()); };
	const int32_t across = draw() % 21, up = draw() % 21, which = draw() % 4;
	e->x = x;
	e->y = y;
	e->unknown_194 = 0;
	e->random_start = 0;
	// The hits' kinds by the third draw, and the misses' on land and water
	// (effect_animation_load's).
	constexpr int32_t hits[4] = {6, 4, 3, 5};
	constexpr int32_t miss = 7, miss_on_water = 8;
	const int32_t kind = hit ? hits[which]
	                     : static_cast<uint8_t>(map->tile(rules_state, index())->is_water())
	                         ? miss_on_water
	                         : miss;
	e->kind = kind;
	e->next = nullptr;
	e->prev = nullptr;
	Animation* effect = &e->animation;
	the_unit_art().load_effect(effect, kind);
	effect->tile_x = x;
	effect->tile_y = y;
	const int32_t dx = hit ? 0 : across - 10, dy = hit ? 0x14 : up - 10;
	place(effect, pixel(x, 7) + dx, pixel(y, 6) - dy);
	aim(effect, pixel(x, 7) + dx, pixel(y, 6) - dy);
	effect->direction = 5;
	effect->queued_kind = Animation::death;
	// Linked at the end of the effects' list.
	if (TileEffect* first = rules_state.tile_effects) {
		TileEffect* last(first);
		while (last->next) last = last->next;
		last->next = at;
		e->prev = last;
	} else {
		rules_state.tile_effects = at;
	}
	wait(500);
}

// 0x005c9460: Animate a nuclear detonation on (x, y).
void civ3::Unit::animate_nuke_blast(civ3::GameState& rules_state, int32_t x, int32_t y) {
	Unit* u = this;
	int32_t centre_x = (civ3::game::the_interface().screen_tiles().right + civ3::game::the_interface().screen_tiles().left) / 2;
	const int32_t centre_y =
	    (civ3::game::the_interface().screen_tiles().top + civ3::game::the_interface().screen_tiles().bottom) / 2;
	if ((centre_x & 1) != (centre_y & 1)) {
		if (centre_x & 1) --centre_x;
		if (centre_y & 1) ++centre_x;
	}
	Animation* a = &u->animation;
	if (!static_cast<uint8_t>(a->has_drop())) {
		u->animate_strike(rules_state, x, y);
		return;
	}
	if (!(preferences(rules_state, u) & 0x400)) {
		show(x, y);
		reveal(rules_state, u, x, y);
		u->update_strike_sight(rules_state, x, y);
		running(true);
		wait(200);
		running(false);
		return;
	}
	show(x, y);
	running(true);
	civ3::game::the_interface().run_animations();
	running(false);
	reveal(rules_state, u, x, y);
	civ3::game::the_interface().show_battle(true);
	u->unknown_24e = 1;
	civ3::game::the_interface().add_battle_unit(u);
	running(true);
	const int32_t top = civ3::game::the_interface().screen_tiles().top;
	int32_t from_y = top < 0 ? 0 : top;
	if (y < 0) from_y = 0;
	if ((static_cast<uint32_t>(x) + static_cast<uint32_t>(y)) & 1) from_y = y + 1;
	const int32_t old_x = u->x, old_y = u->y;
	u->x = x;
	u->y = from_y;
	place(a, pixel(x, 7), pixel(from_y, 6));
	aim(a, pixel(x, 7), pixel(approach_y(rules_state, from_y, y), 6));
	a->direction = 4;
	finish_motion(rules_state, u);
	if (a->holds_art) {
		civ3::game::the_interface().toggle_shaking();
		a->direction = 5;
		play(u, Animation::death);
		civ3::game::the_interface().toggle_shaking();
		civ3::game::the_interface().redraw_map();
		civ3::game::the_interface().keep_cursor();
	}
	wait(250);
	u->x = old_x;
	u->y = old_y;
	civ3::game::the_interface().clear_battle_units();
	u->unknown_24e = 0;
	civ3::game::the_interface().show_battle(false);
	show(centre_x, centre_y);
	civ3::game::the_interface().run_animations();
	running(false);
	u->update_strike_sight(rules_state, x, y);
}

// 0x005cb2a0: Animate a SAM interception on (x, y).
void civ3::Unit::animate_interception(civ3::GameState& rules_state, int32_t x, int32_t y) {
	Unit* u = this;
	int32_t offset_a{}, offset_b_storage{};
	int32_t& offset_b = offset_b_storage;
	int32_t step_dx{}, step_dy_storage{};
	int32_t& step_dy = step_dy_storage;
	int32_t centre_x = (civ3::game::the_interface().screen_tiles().right + civ3::game::the_interface().screen_tiles().left) / 2;
	const int32_t centre_y =
	    (civ3::game::the_interface().screen_tiles().top + civ3::game::the_interface().screen_tiles().bottom) / 2;
	if ((centre_x & 1) != (centre_y & 1)) {
		if (centre_x & 1) --centre_x;
		if (centre_y & 1) ++centre_x;
	}
	// The effect's animation, a local of the frame made here.
	ZeroFilled<Animation> effect_storage;
	Animation* effect = effect_storage.get();
	if (!(preferences(rules_state, u) & 0x400)) {
		show(x, y);
		reveal(rules_state, u, x, y);
		u->update_strike_sight(rules_state, x, y);
		running(true);
		wait(200);
		running(false);
		return;
	}
	const int32_t direction =
	    map::direction(rules_state, x - u->x, y - u->y);
	map::neighbor_offset(direction, &offset_a, &offset_b);
	Map* map = &rules_state.scenario.map;
	const int32_t from_x = map->wrap_x(x - 2 * offset_a);
	const int32_t from_y = map->wrap_y(y - 2 * offset_b);
	civ3::the_unit_art().load_animation(::source_literals::str_sam_animation.ptr(), effect, 0, ~0u, 1, true);
	civ3::game::the_interface().add_battle_effect(effect);
	place(effect, pixel(x, 7), pixel(y, 6));
	aim(effect, pixel(x, 7), pixel(y, 6));
	effect->tile_x = x;
	effect->tile_y = y;
	effect->direction = map::neighbor_direction(direction + 4);
	show(x, y);
	running(true);
	civ3::game::the_interface().run_animations();
	running(false);
	reveal(rules_state, u, x, y);
	Animation* a = &u->animation;
	place(a, pixel(from_x, 7), pixel(from_y, 6));
	u->unknown_24e = 1;
	civ3::game::the_interface().add_battle_unit(u);
	civ3::game::the_interface().show_battle(true);
	effect->queued_kind = Animation::death;
	const int32_t old_x = u->x, old_y = u->y;
	u->x = from_x;
	u->y = from_y;
	// Each step's tile, from where the unit is, by the original's inlined
	// wraps; the step's offsets asked anew each time.
	const auto next = [&] {
		map::neighbor_offset(direction, &step_dx, &step_dy);
		return std::pair{map->wrap_x(u->x + step_dx),
		                 map->wrap_y(u->y + step_dy)};
	};
	const auto [x1, y1] = next();
	u->animate_move(rules_state, from_x, from_y, direction, a->holds_art != 0, false);
	u->x = x1;
	u->y = y1;
	const auto [x2, y2] = next();
	u->animate_move(rules_state, x1, y1, direction, a->holds_art != 0, false);
	u->x = x2;
	u->y = y2;
	a->queued_kind = Animation::death;
	u->animate_move(rules_state, x2, y2, direction, a->holds_art != 0, false);
	const auto [x3, y3] = next();
	u->x = x3;
	u->y = y3;
	u->unknown_24e = 0;
	// int_copy(end, end, first) copies nothing; the ints' destroy is empty.
	civ3::game::the_interface().clear_battle_units();
	civ3::game::the_interface().show_battle(false);
	u->y = old_y;
	u->x = old_x;
	place(a, pixel(old_x, 7), pixel(old_y, 6));
	aim(a, pixel(u->x, 7), pixel(u->y, 6));
	running(true);
	wait(250);
	show(centre_x, centre_y);
	civ3::game::the_interface().run_animations();
	running(false);
	u->update_strike_sight(rules_state, x, y);
	civ3::game::the_interface().clear_battle_effects();
	civ3::the_unit_art().release_animation(effect);
}

// 0x005c9f10: Animate air combat between `u` and `interceptor` over (x, y).
void civ3::Unit::animate_air_combat(civ3::GameState& rules_state, int32_t x, int32_t y, Unit* interceptor, bool won) {
	Unit* u = this;
	int32_t step_dx{}, step_dy_storage{};
	int32_t& step_dy = step_dy_storage;
	int32_t start_dx{}, start_dy_storage{};
	int32_t& start_dy = start_dy_storage;
	int32_t centre_x = (civ3::game::the_interface().screen_tiles().right + civ3::game::the_interface().screen_tiles().left) / 2;
	const int32_t centre_y =
	    (civ3::game::the_interface().screen_tiles().top + civ3::game::the_interface().screen_tiles().bottom) / 2;
	if ((centre_x & 1) != (centre_y & 1)) {
		if (centre_x & 1) --centre_x;
		if (centre_y & 1) ++centre_x;
	}
	if (!(preferences(rules_state, u) & 0x400)) {
		show(x, y);
		reveal(rules_state, u, x, y);
		u->update_strike_sight(rules_state, x, y);
		running(true);
		if (civ3::net::is_multiplayer()) civ3::game::the_interface().wait(200, 0);
		running(false);
		return;
	}
	struct Flight {
		int32_t direction, x, y;
	};
	Map* map = &rules_state.scenario.map;
	Flight mine{}, theirs{};
	mine.direction =
	    map::direction(rules_state, x - u->x, y - u->y);
	map::neighbor_offset(mine.direction, &start_dx, &start_dy);
	mine.x = map->wrap_x(x - 2 * start_dx);
	mine.y = map->wrap_y(y - 2 * start_dy);
	theirs.direction = mine.direction - 2 < 1 ? mine.direction + 6 : mine.direction - 2;
	map::neighbor_offset(theirs.direction, &step_dx, &step_dy);
	theirs.x = map->wrap_x(x - 2 * step_dx);
	theirs.y = map->wrap_y(y - 2 * step_dy);
	civ3::game::the_interface().show_tile(x, y);
	running(true);
	civ3::game::the_interface().run_animations();
	running(false);
	reveal(rules_state, u, x, y);
	// Speed up the first flier along a north-south line by 10.
	const auto north_south = [](int32_t d) { return d == 8 || d == 4; };
	const auto quicken = [&](int32_t by) {
		Unit* flier = north_south(theirs.direction) ? interceptor : north_south(mine.direction) ? u : nullptr;
		if (flier && flier->animation.holds_art) static_cast<UnitTypeArt*>(flier->animation.info)->fast_speed += by;
	};
	quicken(10);
	place(&u->animation, pixel(mine.x, 7), pixel(mine.y, 6));
	aim(&u->animation, pixel(mine.x, 7), pixel(mine.y, 6));
	place(&interceptor->animation, pixel(theirs.x, 7), pixel(theirs.y, 6));
	aim(&interceptor->animation, pixel(theirs.x, 7), pixel(theirs.y, 6));
	Unit* winner = won ? interceptor : u, *loser = won ? u : interceptor;
	Flight& ahead = won ? theirs : mine;
	Flight& behind = won ? mine : theirs;
	winner->unknown_24e = 1;
	loser->unknown_24e = 1;
	civ3::game::the_interface().add_battle_unit(winner);
	civ3::game::the_interface().add_battle_unit(loser);
	winner->animation.unknown_184 = 0;
	civ3::game::the_interface().collect_units();
	civ3::game::the_interface().show_battle(true);
	const int32_t loser_x = loser->x, winner_x = winner->x, winner_y = winner->y, loser_y = loser->y;
	winner->y = ahead.y;
	winner->x = ahead.x;
	loser->x = behind.x;
	loser->y = behind.y;
	// A way's next tile, by the original's inlined wraps.
	const auto step = [&](const Flight& f) {
		map::neighbor_offset(f.direction, &step_dx, &step_dy);
		return std::pair{map->wrap_x(f.x + step_dx),
		                 map->wrap_y(f.y + step_dy)};
	};
	const auto together = [&] {
		loser->animate_moves_together(rules_state, winner, behind.x, behind.y, ahead.x, ahead.y, behind.direction, ahead.direction, loser->animation.holds_art != 0, winner->animation.holds_art != 0);
	};
	{
		const auto [nx, ny] = step(behind);
		loser->animate_move(rules_state, behind.x, behind.y, behind.direction, true, false);
		behind.x = nx;
		loser->x = nx;
		loser->y = ny;
		behind.y = ny;
	}
	winner->animation.unknown_184 = 1;
	winner->animation.queued_kind = Animation::attack;
	together();
	{
		const auto [nx, ny] = step(behind);
		behind.x = nx;
		behind.y = ny;
		loser->y = ny;
		loser->x = nx;
	}
	{
		const auto [nx, ny] = step(ahead);
		ahead.x = nx;
		ahead.y = ny;
		winner->y = ny;
		winner->x = nx;
	}
	winner->animation.queued_kind = walk;
	loser->animation.queued_kind = Animation::death;
	together();
	{
		const auto [nx, ny] = step(behind);
		behind.x = nx;
		behind.y = ny;
		loser->y = ny;
		loser->x = nx;
	}
	{
		const auto [nx, ny] = step(ahead);
		ahead.x = nx;
		winner->x = nx;
		ahead.y = ny;
		winner->y = ny;
		map::neighbor_offset(ahead.direction, &step_dx, &step_dy);
		winner->animate_move(rules_state, nx, ny, ahead.direction, winner->animation.holds_art != 0, false);
	}
	winner->x = winner_x;
	winner->y = winner_y;
	loser->x = loser_x;
	loser->y = loser_y;
	for (Unit* flier : {winner, loser}) {
		place(&flier->animation, pixel(flier->x, 7), pixel(flier->y, 6));
		aim(&flier->animation, pixel(flier->x, 7), pixel(flier->y, 6));
	}
	winner->unknown_24e = 0;
	loser->unknown_24e = 0;
	// The units' vector emptied, as int_copy(end, end, first) leaves it.
	civ3::game::the_interface().clear_battle_units();
	civ3::game::the_interface().show_battle(false);
	quicken(-10);
	running(true);
	civ3::game::the_interface().collect_units();
	wait(250);
	show(centre_x, centre_y);
	civ3::game::the_interface().run_animations();
	running(false);
	u->update_strike_sight(rules_state, x, y);
}

