// The launch, missile flight and SDI interception.

#include "civ3/net/poll.h"
#include "civ3/engine/animation.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/game.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/sight.h"
#include "civ3/game/tile.h"
#include "civ3/game/tile_effect.h"
#include "civ3/game/unit.h"
#include "civ3/guest/override.h"
#include "civ3/ui/animator.h"

#include <cstdlib>

CIV3_HAND_WRITTEN(is_multiplayer);
CIV3_HAND_WRITTEN(game_preferences_for);
CIV3_HAND_WRITTEN(main_screen_show_tile);
CIV3_HAND_WRITTEN(animator_collect_units);
CIV3_HAND_WRITTEN(animator_run);
CIV3_HAND_WRITTEN(animator_wait);
CIV3_HAND_WRITTEN(animator_play_unit);
CIV3_HAND_WRITTEN(animator_forget_unit);
CIV3_HAND_WRITTEN(sight_see_by_units);
CIV3_HAND_WRITTEN(map_direction);
CIV3_HAND_WRITTEN(int_vector_insert);
CIV3_HAND_WRITTEN(animation_construct);
CIV3_HAND_WRITTEN(animation_destruct);
CIV3_HAND_WRITTEN(animation_has_launch);
CIV3_HAND_WRITTEN(animation_has_drop);
CIV3_HAND_WRITTEN(animation_show_attack_once);
CIV3_HAND_WRITTEN(animation_complete);
CIV3_HAND_WRITTEN(unit_art_load_animation);
CIV3_HAND_WRITTEN(unit_type_art_stop_sound);
CIV3_HAND_WRITTEN(unit_animation_release);
CIV3_HAND_WRITTEN(animation_set_position);
CIV3_HAND_WRITTEN(animator_add_moving);
CIV3_HAND_WRITTEN(neighbor_direction);
CIV3_HAND_WRITTEN(operator_new);
CIV3_HAND_WRITTEN(rand);
CIV3_HAND_WRITTEN(effect_animation_load);
CIV3_HAND_WRITTEN(unit_animation_path);
CIV3_HAND_WRITTEN(pump_mouse);
CIV3_HAND_WRITTEN(pump_keyboard);

namespace {

using civ3::Animation;
using civ3::Field;
using civ3::Map;
using civ3::Player;
using civ3::Unit;
using civ3::biq::IntVector;
using rc::Cpu;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t plus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) + u32(b)); }
bool multiplayer(Cpu& c, uint32_t depth) { return static_cast<uint8_t>(civ3::call_at(c, depth, civ3_is_multiplayer)) != 0; }
uint32_t preferences(Cpu& c, uint32_t depth, Unit u) {
	const civ3::biq::UnitType type = civ3::Ptr<civ3::biq::UnitType>(c.mem, civ3::globals::scenario_unit_types)[u32(u.type())];
	return civ3::method_at(c, depth, civ3_game_preferences_for, civ3::globals::game, {u32(type.unit_class())});
}
void running(const Cpu& c, bool value) { Field<uint8_t>(c.mem, civ3::globals::animating) = value; }
void show(Cpu& c, uint32_t depth, int32_t x, int32_t y) {
	if (!multiplayer(c, depth))
		civ3::method_at(c, depth, civ3_main_screen_show_tile, civ3::globals::main_screen, {u32(x), u32(y)});
}
void run(Cpu& c, uint32_t depth) { civ3::method_at(c, depth, civ3_animator_run, civ3::globals::animator); }
void wait(Cpu& c, uint32_t depth, uint32_t ms) {
	if (!multiplayer(c, depth)) civ3::method_at(c, depth, civ3_animator_wait, civ3::globals::animator, {ms, 0});
}
void play(Cpu& c, uint32_t depth, Unit u, uint32_t kind) {
	civ3::method_at(c, depth, civ3_animator_play_unit, civ3::globals::animator, {u.addr, kind, 0});
}
// The animation setters add the half-tile after the original's signed
// division. Keep its shifts in 32 bits, including across a map's seam.
int32_t pixel(int32_t coordinate, uint32_t shift) { return static_cast<int32_t>(u32(coordinate) << shift) / 2; }
void position(Animation a, int32_t x, int32_t y) {
	a.x() = plus(pixel(x, 7), 64);
	a.y() = plus(pixel(y, 6), 32);
}
void destination(Animation a, int32_t x, int32_t y) {
	a.to_x() = plus(pixel(x, 7), 64);
	a.to_y() = plus(pixel(y, 6), 32);
}
void insert(Cpu& c, uint32_t depth, uint32_t vector, uint32_t local, uint32_t value) {
	Field<uint32_t>(c.mem, local) = value;
	const IntVector list(c, vector);
	civ3::method_at(c, depth, civ3_int_vector_insert, vector, {list.last().get(), 1, local});
}
void finish_motion(Cpu& c, uint32_t depth, Unit u) {
	while (!static_cast<uint8_t>(civ3::method_at(c, depth, civ3_animation_complete, u.animation().summary_vtable().addr))) {
		const int32_t hp = static_cast<int32_t>(u32(civ3::direct_at<civ3::units::max_hit_points>(c, depth, u)) - u32(u.damage()));
		if (hp <= 0) break;
		run(c, depth);
	}
}
void reveal(Cpu& c, uint32_t depth, Unit u, int32_t x, int32_t y, uint32_t dx, uint32_t dy) {
	for (int32_t i = 0; i < 9; ++i) {
		civ3::direct_at<civ3::map::neighbor_offset>(c, depth, i, civ3::gaddr<int32_t>{dx}, civ3::gaddr<int32_t>{dy});
		const int32_t nx = civ3::direct_at<civ3::map::wrap_x>(c, depth, civ3::the_map(c), plus(x, Field<int32_t>(c.mem, dx)));
		const int32_t ny = civ3::direct_at<civ3::map::wrap_y>(c, depth, civ3::the_map(c), plus(y, Field<int32_t>(c.mem, dy)));
		if (civ3::direct_at<civ3::map::in_bounds>(c, depth, civ3::the_map(c), nx, ny))
			civ3::method_at(c, depth, civ3_sight_see_by_units, civ3::globals::players + u32(u.owner()) * sizeof(civ3::PlayerLayout), {u32(nx), u32(ny)});
	}
	Field<uint8_t>(c.mem, civ3::globals::sight_redraw) = 1;
}
int32_t centered(int32_t value, int32_t dimension) {
	return value > dimension / 2 ? plus(value, -dimension) : value < -(dimension / 2) ? plus(value, dimension) : value;
}
int32_t approach_y(const Cpu& c, int32_t from, int32_t to) {
	const int32_t height = civ3::the_map(c).height();
	return to < height / 2 && from >= height / 2 && from - to > 2 ? plus(to, height) : to;
}


// The animation's place and target of the map's pixels (px, py), as the
// original calls them, and the tile's pixels that it passes them.
void place(Cpu& c, uint32_t depth, Animation a, int32_t px, int32_t py) {
	civ3::method_at(c, depth, civ3_animation_set_position, a.addr, {u32(px), u32(py)});
}
void aim(Cpu& c, uint32_t depth, Animation a, int32_t px, int32_t py) {
	civ3::direct_at<civ3::animations::set_target>(c, depth, a, px, py);
}
// The kinds a strike's animations queue (animation 4's folded setter of
// its dword at 8, method_set_dword_at_8, on the summary): the unit's walk
// and its effect's hit.
constexpr int32_t walk = 1, hit = 9;
// The distance of a moving animation from its target, in the map's pixels
// along x and y.
int32_t distance(Animation a) {
	return std::abs(a.to_y() - a.y()) + std::abs(a.to_x() - a.x());
}

// A drop's end: its idle animation queued (the original's folded setter of
// +8 on the animation's +4), then the unit out of the battle's units and
// what it sees from where it lands.
void end_drop(Unit u) {
	u.animation().kind() = 0;
	u.animation().queued_kind() = Animation::idle;
}
void forget_drop(Cpu& c, uint32_t depth, Unit u, int32_t x, int32_t y) {
	u.unknown_24e() = 0;
	const IntVector units(c, civ3::globals::battle_units);
	units.last() = units.first();
	Field<uint32_t>(c.mem, civ3::globals::battle_shown) &= ~1u;
	civ3::direct_at<civ3::units::update_strike_sight>(c, depth, u, x, y);
}
} // namespace

namespace civ3::units {

// The sight of the strike's unit taken back from the tiles around (x, y)
// (0x005c7e90): of each of the nine on the map that its owner sees, where
// neither it nor another unit of its owner's within three tiles of that
// tile sees it any more, the owner's sight of it by units; and the
// animator's sight redrawn.
void update_strike_sight(Cpu& c, Unit u, int32_t x, int32_t y) {
	// The neighbours' offsets and the tile's next unit, where the original's
	// frame has them, as their addresses are passed on.
	constexpr uint32_t depth = 0x1c;
	const uint32_t dx = c.esp - 0x14, dy = c.esp - 0x10, next = c.esp - 0x1c;
	const Map map = the_map(c);
	const IdList units = the_unit_list(c);
	const TileUnits list = the_tile_units(c);
	const auto on_map = [&](int32_t tx, int32_t ty) { return tx >= 0 && tx < map.width() && ty >= 0 && ty < map.height(); };
	const auto index = [&](int32_t tx, int32_t ty) {
		return (u32(map.width() >> 1) * u32(ty) + ((u32(tx) & 0xFFFF) >> 1)) & 0xFFFF;
	};
	// Whether a unit of the owner's other than u near (tx, ty) sees the tile.
	const auto seen_by_another = [&](int32_t tx, int32_t ty) {
		for (int32_t k = 0; k < 0x31; ++k) {
			direct_at<map::neighbor_offset>(c, depth, k, gaddr<int32_t>{dx}, gaddr<int32_t>{dy});
			const int32_t mx = direct_at<map::wrap_x>(c, depth, map, plus(tx, Field<int32_t>(c.mem, dx)));
			const int32_t my = direct_at<map::wrap_y>(c, depth, map, plus(ty, Field<int32_t>(c.mem, dy)));
			if (!on_map(mx, my) || !direct_at<map::in_bounds>(c, depth, map, mx, my)) continue;
			const Tile t = direct_at<map::tile>(c, depth, map, index(mx, my));
			int32_t id = direct_at<tile_units::get>(c, depth, list, static_cast<int32_t>(virtual_at(c, depth, t.addr, Tile::get_unit_slot)),
			                                        gaddr<int32_t>{next});
			while (id != -1) {
				const Unit other(c, units.object(id));
				if (other && other.owner() == u.owner() && other != u && direct_at<can_see_tile>(c, depth, other, tx, ty)) return true;
				const int32_t slot = Field<int32_t>(c.mem, next);
				if (list.slots().get() && slot >= 0 && slot <= list.last()) {
					const TileUnitSlot s = list.slots()[u32(slot)];
					Field<int32_t>(c.mem, next) = s.next();
					id = s.unit();
				} else {
					Field<int32_t>(c.mem, next) = -1;
					id = list.no_unit();
				}
			}
		}
		return false;
	};
	for (int32_t i = 0; i < 9; ++i) {
		direct_at<map::neighbor_offset>(c, depth, i, gaddr<int32_t>{dx}, gaddr<int32_t>{dy});
		const int32_t nx = direct_at<map::wrap_x>(c, depth, map, plus(x, Field<int32_t>(c.mem, dx)));
		const int32_t ny = direct_at<map::wrap_y>(c, depth, map, plus(y, Field<int32_t>(c.mem, dy)));
		if (!on_map(nx, ny)) continue;
		const int32_t owner = u.owner();
		uint32_t seen = direct_at<map::tile>(c, depth, map, index(nx, ny)).visible()[0];
		seen |= direct_at<map::tile_at>(c, depth, nx, ny).visible()[1];
		seen |= direct_at<map::tile_at>(c, depth, nx, ny).visible()[2];
		seen |= direct_at<map::tile_at>(c, depth, nx, ny).visible_by_recon();
		if (!(seen & (1u << (u32(civ3::player(c, u32(owner)).id()) & 31)))) continue;
		if (direct_at<can_see_tile>(c, depth, u, nx, ny) || seen_by_another(nx, ny)) continue;
		direct_at<players::unsee_by_units>(c, depth, civ3::player(c, u32(u.owner())), nx, ny);
	}
	Field<uint8_t>(c.mem, globals::sight_redraw) = 1;
}

void animate_nuke_launch(Cpu& c, Unit u) {
	constexpr uint32_t depth = 4;
	const Animation a = u.animation();
	if (!(preferences(c, depth, u) & 0x400) || !static_cast<uint8_t>(method_at(c, depth, civ3_animation_has_launch, a.addr))) return;
	if (a.holds_art()) {
		a.direction() = 5;
		play(c, depth, u, 10);
	}
	running(c, false);
	Field<uint32_t>(c.mem, globals::battle_shown) |= 1;
	u.unknown_24e() = 1;
	insert(c, depth, globals::battle_units, c.esp - 4, u.addr);
	running(c, true);
	const int32_t y = plus(u.y(), -2);
	int32_t top = Field<int32_t>(c.mem, globals::screen_tile_top);
	const int32_t height = the_map(c).height();
	if (top >= height / 2 && y < height / 2 && top - y > 2) top -= height;
	position(a, u.x(), y);
	destination(a, u.x(), top);
	a.direction() = 5;
	finish_motion(c, depth, u);
}

void animate_cruise_missile(Cpu& c, Unit u, int32_t x, int32_t y) {
	constexpr uint32_t depth = 0x38;
	const uint32_t dx = c.esp - 0x38, dy = c.esp - 0x28;
	if (!(preferences(c, depth, u) & 0x400)) {
		show(c, depth, x, y);
		reveal(c, depth, u, x, y, dx, dy);
		direct_at<update_strike_sight>(c, depth, u, x, y);
		running(c, true);
		wait(c, depth, 200);
		running(c, false);
		return;
	}
	const int32_t direction = static_cast<int32_t>(method_at(c, depth, civ3_map_direction, globals::unit_art,
	                                                       {u32(x) - u32(u.x()), u32(y) - u32(u.y())}));
	direct_at<map::neighbor_offset>(c, depth, direction, gaddr<int32_t>{dx}, gaddr<int32_t>{dy});
	const int32_t step_x = Field<int32_t>(c.mem, dx), step_y = Field<int32_t>(c.mem, dy);
	int32_t from_x = direct_at<map::wrap_x>(c, depth, the_map(c), plus(x, -2 * step_x));
	int32_t from_y = direct_at<map::wrap_y>(c, depth, the_map(c), plus(y, -2 * step_y));
	const Map map = the_map(c);
	const bool near = std::abs(centered(x, map.width()) - centered(u.x(), map.width())) < 3 &&
	                  std::abs(centered(y, map.height()) - centered(u.y(), map.height())) < 3;
	if (near) {
		from_x = direct_at<map::wrap_x>(c, depth, map, plus(from_x, step_x));
		from_y = direct_at<map::wrap_y>(c, depth, map, plus(from_y, step_y));
	}
	running(c, true);
	show(c, depth, x, y);
	run(c, depth);
	reveal(c, depth, u, x, y, dx, dy);
	const int32_t old_x = u.x(), old_y = u.y();
	u.x() = from_x;
	u.y() = from_y;
	const Animation a = u.animation();
	if (a.holds_art()) position(a, from_x, from_y);
	Field<uint32_t>(c.mem, globals::battle_shown) |= 1;
	u.unknown_24e() = 1;
	insert(c, depth, globals::battle_units, c.esp - 0x20, u.addr);
	const auto step = [&] {
		const int32_t nx = direct_at<map::wrap_x>(c, depth, map, plus(from_x, step_x));
		const int32_t ny = direct_at<map::wrap_y>(c, depth, map, plus(from_y, step_y));
		direct_at<animate_move>(c, depth, u, from_x, from_y, direction, a.holds_art() != 0, false);
		from_x = nx;
		from_y = ny;
		u.x() = nx;
		u.y() = ny;
	};
	if (!near) step();
	step();
	if (a.holds_art()) {
		play(c, depth, u, 3);
		a.direction() = 5;
		if (!static_cast<uint8_t>(method_at(c, depth, civ3_animation_show_attack_once, a.addr))) play(c, depth, u, 6);
	}
	u.unknown_24e() = 0;
	// int_copy(end, end, first) copies nothing; the ints' destroy is empty.
	const IntVector units(c, globals::battle_units);
	units.last() = units.first();
	Field<uint32_t>(c.mem, globals::battle_shown) &= ~1u;
	if (static_cast<uint8_t>(method_at(c, depth, civ3_animation_show_attack_once, a.addr))) {
		u.spent() = 1;
		method_at(c, depth, civ3_animator_forget_unit, globals::animator, {u.addr});
	} else {
		wait(c, depth, 250);
	}
	u.x() = old_x;
	u.y() = old_y;
	direct_at<update_strike_sight>(c, depth, u, x, y);
	running(c, false);
}

void animate_sdi(Cpu& c, Unit u, int32_t x, int32_t y) {
	constexpr uint32_t depth = 0x1ac;
	const Animation effect(c, c.esp - 0x194);
	int32_t center_x = plus(Field<int32_t>(c.mem, globals::screen_tile_left), Field<int32_t>(c.mem, globals::screen_tile_right)) / 2;
	const int32_t center_y = plus(Field<int32_t>(c.mem, globals::screen_tile_top), Field<int32_t>(c.mem, globals::screen_tile_bottom)) / 2;
	if ((center_x & 1) != (center_y & 1)) center_x += (center_y & 1) ? 1 : -1;
	method_at(c, depth, civ3_animation_construct, effect.addr);
	if (!(preferences(c, depth, u) & 0x400)) {
		show(c, depth, x, y);
		reveal(c, depth, u, x, y, c.esp - 0x1ac, c.esp - 0x1a4);
		direct_at<update_strike_sight>(c, depth, u, x, y);
		running(c, true);
		wait(c, depth, 200);
		running(c, false);
	} else {
		method_at(c, depth, civ3_unit_art_load_animation, globals::unit_art, {globals::str_sdi_animation, effect.addr, 0, ~0u, 1, 1});
		position(effect, x, plus(y, -2));
		destination(effect, x, plus(y, -2));
		effect.direction() = 5;
		effect.tile_x() = x;
		effect.tile_y() = y;
		insert(c, depth, globals::battle_effects, c.esp - 0x1ac, effect.addr);
		show(c, depth, x, y);
		running(c, true);
		run(c, depth);
		running(c, false);
		reveal(c, depth, u, x, y, c.esp - 0x1a0, c.esp - 0x19c);
		u.unknown_24e() = 1;
		insert(c, depth, globals::battle_units, c.esp - 0x19c, u.addr);
		Field<uint32_t>(c.mem, globals::battle_shown) |= 1;
		running(c, true);
		int32_t from_y = y < 0 ? 0 : Field<int32_t>(c.mem, globals::screen_tile_top).get();
		if ((u32(x) + u32(y)) & 1) from_y = plus(y, 1);
		const Animation a = u.animation();
		position(a, x, from_y);
		destination(a, x, approach_y(c, from_y, plus(y, -3)));
		const int32_t old_x = u.x(), old_y = u.y();
		u.x() = x;
		u.y() = from_y;
		a.direction() = 4;
		finish_motion(c, depth, u);
		effect.queued_kind() = 6;
		destination(a, x, approach_y(c, from_y, plus(y, -2)));
		finish_motion(c, depth, u);
		method_at(c, depth, civ3_unit_type_art_stop_sound, a.info().get(), {2, a.addr});
		a.queued_kind() = 9;
		destination(a, x, approach_y(c, from_y, y));
		a.direction() = 5;
		a.unknown_186() = 1;
		play(c, depth, u, 9);
		a.unknown_186() = 0;
		a.unknown_184() = 0;
		u.x() = old_x;
		u.y() = old_y;
		const IntVector units(c, globals::battle_units);
		units.last() = units.first();
		u.unknown_24e() = 0;
		Field<uint32_t>(c.mem, globals::battle_shown) &= ~1u;
		show(c, depth, center_x, center_y);
		run(c, depth);
		running(c, false);
		direct_at<update_strike_sight>(c, depth, u, x, y);
		const IntVector effects(c, globals::battle_effects);
		effects.last() = effects.first();
		method_at(c, depth, civ3_unit_animation_release, globals::unit_art, {effect.addr});
	}
	method_at(c, depth, civ3_animation_destruct, effect.addr);
}


// The frame: the neighbours' offsets 0x40, 0x3c, 0x38, 0x34 and 0x2c below
// the entry esp, the battle's unit 0x24; the screen's centre is shown
// again with the registers popped. A paratrooper's or an air drop's
// flight onto (x, y) from the direction of the unit's tile (map_direction):
// from two tiles back, or one where the unit is within two tiles of it in
// x and y, a step's animation of each tile (unit_animate_move), the screen
// on the target and its sight around it first; the unit is put back where
// it was, and the screen on its centre again.
void animate_air_drop(Cpu& c, Unit u, int32_t x, int32_t y) {
	constexpr uint32_t outer = 0x50, depth = 0x54;
	const uint32_t entry = c.esp;
	const uint32_t step_dy = entry - 0x40, near_dx = entry - 0x3c, near_dy = entry - 0x38, step_dx = entry - 0x34,
	               sight_dy = entry - 0x2c, battle_unit = entry - 0x24;
	const Map map = the_map(c);
	const int32_t top = Field<int32_t>(c.mem, globals::screen_tile_top), bottom = Field<int32_t>(c.mem, globals::screen_tile_bottom);
	int32_t centre_x = plus(Field<int32_t>(c.mem, globals::screen_tile_right), Field<int32_t>(c.mem, globals::screen_tile_left)) / 2;
	const int32_t centre_y = plus(top, bottom) / 2;
	if ((centre_x & 1) != (centre_y & 1)) {
		if (centre_x & 1) --centre_x;
		if (centre_y & 1) ++centre_x;
	}
	const int32_t direction = static_cast<int32_t>(
		method_at(c, depth, civ3_map_direction, globals::unit_art, {u32(x) - u32(u.x()), u32(y) - u32(u.y())}));
	const auto offset = [&](int32_t n, uint32_t dx, uint32_t dy) {
		direct_at<map::neighbor_offset>(c, depth, n, gaddr<int32_t>(dx), gaddr<int32_t>(dy));
		return std::pair{Field<int32_t>(c.mem, dx).get(), Field<int32_t>(c.mem, dy).get()};
	};
	auto [dx, dy] = offset(direction, step_dx, step_dy);
	int32_t from_x = direct_at<map::wrap_x>(c, depth, map, static_cast<int32_t>(u32(x) - u32(dx) * 2));
	int32_t from_y = direct_at<map::wrap_y>(c, depth, map, static_cast<int32_t>(u32(y) - u32(dy) * 2));
	bool near = false;
	if (std::abs(centered(x, map.width()) - centered(u.x(), map.width())) <= 2 &&
	    std::abs(centered(y, map.height()) - centered(u.y(), map.height())) <= 2) {
		const auto [nx, ny] = offset(direction, near_dx, near_dy);
		from_x = direct_at<map::wrap_x>(c, depth, map, plus(from_x, nx));
		from_y = direct_at<map::wrap_y>(c, depth, map, plus(from_y, ny));
		near = true;
	}
	running(c, true);
	show(c, depth, x, y);
	run(c, depth);
	reveal(c, depth, u, x, y, step_dy, sight_dy);
	const int32_t home_x = u.x(), home_y = u.y();
	u.x() = from_x;
	u.y() = from_y;
	const Animation a = u.animation();
	if (a.holds_art()) civ3::method_at(c, depth, civ3_animation_set_position, a.addr, {u32(pixel(from_x, 7)), u32(pixel(from_y, 6))});
	Field<uint32_t>(c.mem, globals::battle_shown) |= 1;
	u.unknown_24e() = 1;
	insert(c, depth, globals::battle_units, battle_unit, u.addr);
	// A step's animation from the unit's place, and its next place; the
	// original reads the next tile's three where the screen's player sees
	// the unit's, and keeps none of it.
	const auto step = [&] {
		const auto [sx, sy] = offset(direction, near_dx, near_dy);
		const int32_t to_x = direct_at<map::wrap_x>(c, depth, map, plus(u.x(), sx));
		const int32_t to_y = direct_at<map::wrap_y>(c, depth, map, plus(u.y(), sy));
		const int32_t ux = u.x(), uy = u.y();
		const auto index = [&](int32_t tx, int32_t ty) {
			return static_cast<int32_t>((u32(map.width() >> 1) * u32(ty) + ((u32(tx) & 0xFFFF) >> 1)) & 0xFFFF);
		};
		const Player screen = civ3::player(c, Field<uint32_t>(c.mem, globals::screen_player));
		uint32_t seen = direct_at<map::tile>(c, depth, map, index(ux, uy)).visible()[0];
		seen |= direct_at<map::tile_at>(c, depth, ux, uy).visible()[1];
		seen |= direct_at<map::tile_at>(c, depth, ux, uy).visible()[2];
		seen |= direct_at<map::tile_at>(c, depth, ux, uy).visible_by_recon();
		if (seen & (1u << (u32(screen.id()) & 31))) {
			direct_at<map::tile>(c, depth, map, index(to_x, to_y));
			for (int k = 0; k < 3; ++k) direct_at<map::tile_at>(c, depth, to_x, to_y);
		}
		direct_at<animate_move>(c, depth, u, ux, uy, direction, a.holds_art() != 0, false);
		u.x() = to_x;
		u.y() = to_y;
	};
	if (!near) step();
	step();
	if (a.holds_art()) play(c, outer, u, 0xc);
	u.x() = home_x;
	u.y() = home_y;
	if (a.holds_art()) {
		civ3::method_at(c, outer, civ3_animation_set_position, a.addr, {u32(pixel(home_x, 7)), u32(pixel(home_y, 6))});
		destination(a, u.x(), u.y());
		end_drop(u);
	}
	forget_drop(c, outer, u, x, y);
	show(c, outer - 0xc, centre_x, centre_y);
	running(c, false);
}

// The frame: the neighbours' offsets 8 and 4 below the entry esp, the
// battle's unit 4. A paradrop onto (x, y): the screen on it, its sight
// around it, the unit's animation there (facing 5), its drop's animation,
// a pause outside a network game; then as the air drop's end.
void animate_paradrop(Cpu& c, Unit u, int32_t x, int32_t y) {
	constexpr uint32_t outer = 0x14, depth = 0x1c;
	const uint32_t entry = c.esp;
	running(c, true);
	show(c, outer, x, y);
	run(c, depth);
	reveal(c, depth, u, x, y, entry - 8, entry - 4);
	const int32_t home_x = u.x(), home_y = u.y();
	const Animation a = u.animation();
	if (a.holds_art()) {
		civ3::method_at(c, depth, civ3_animation_set_position, a.addr, {u32(pixel(x, 7)), u32(pixel(y, 6))});
		destination(a, x, y);
	}
	Field<uint32_t>(c.mem, globals::battle_shown) |= 1;
	u.unknown_24e() = 1;
	insert(c, depth, globals::battle_units, entry - 4, u.addr);
	if (a.holds_art()) {
		a.direction() = 5;
		play(c, outer, u, 0xc);
	}
	end_drop(u);
	wait(c, outer, 0xc8);
	u.x() = home_x;
	u.y() = home_y;
	forget_drop(c, outer, u, x, y);
	running(c, false);
}
// A strike's flight's step (0x005cb990) from (x, y) toward the tile in
// `direction`, with `follow` only: the unit among the animator's moving
// units, facing the tile (beyond the map's seam where the step is more than
// two tiles the other way), and the animator run until no unit moves (at
// most 400 times in a network game, which polls the network and pumps the
// input each time); its effect's hit queued at the tile once the unit is a
// quarter of the way there, and the unit put at the real tile after a step
// across the seam.
void animate_strike_flight(Cpu& c, Unit u, int32_t x, int32_t y, int32_t direction, Animation effect, bool follow) {
	// The neighbour's offsets, where the original's frame has them, as their
	// addresses are passed on.
	constexpr uint32_t depth = 8;
	const uint32_t dx = c.esp - 8, dy = c.esp - 4;
	direct_at<map::neighbor_offset>(c, depth, direction, gaddr<int32_t>{dx}, gaddr<int32_t>{dy});
	const Map map = the_map(c);
	int32_t to_x = direct_at<map::wrap_x>(c, depth, map, plus(Field<int32_t>(c.mem, dx), x));
	int32_t to_y = direct_at<map::wrap_y>(c, depth, map, plus(Field<int32_t>(c.mem, dy), y));
	if (!follow) return;
	const int32_t real_x = to_x, real_y = to_y;
	if (!u.moving()) method_at(c, depth, civ3_animator_add_moving, globals::animator, {u.addr});
	u.moving() = 1;
	bool wrapped = false;
	const int32_t width = map.width(), half_width = width / 2;
	if (to_x >= half_width ? x < half_width && to_x - x > 2 : x >= half_width && x - to_x > 2) {
		to_x = to_x >= half_width ? to_x - width : to_x + width;
		wrapped = true;
	}
	const int32_t height = map.height(), half_height = height / 2;
	if (to_y >= half_height ? y < half_height && to_y - y > 2 : y >= half_height && y - to_y > 2) {
		to_y = to_y >= half_height ? to_y - height : to_y + height;
		wrapped = true;
	}
	const Animation a = u.animation();
	aim(c, depth, a, pixel(to_x, 7), pixel(to_y, 6));
	a.queued_kind() = walk;
	a.direction() = static_cast<int32_t>(method_at(c, depth, civ3_map_direction, globals::unit_art, {u32(to_x) - u32(x), u32(to_y) - u32(y)}));
	const int32_t start = distance(a);
	bool hit_queued = false;
	const Animator animator(c, globals::animator);
	for (int32_t turns = 0; animator.moving_count() > 0;) {
		if (multiplayer(c, depth) && turns >= 400) break;
		++turns;
		if (distance(a) <= start * 3 / 4 && !hit_queued) {
			effect.unknown_184() = 1;
			effect.tile_x() = real_x;
			effect.tile_y() = real_y;
			effect.queued_kind() = hit;
			hit_queued = true;
		}
		run(c, depth);
		if (multiplayer(c, depth)) {
			civ3::direct_at<civ3::net::poll>(c, depth);
			call_at(c, depth, civ3_pump_mouse);
			call_at(c, depth, civ3_pump_keyboard);
		}
	}
	if (!wrapped) return;
	aim(c, depth, a, pixel(real_x, 7), pixel(real_y, 6));
	place(c, depth, a, pixel(real_x, 7), pixel(real_y, 6));
}

// A strike's animation on (x, y) (0x005ca860), where the preferences of the
// unit's class animate strikes: its effect, the unit type's art of its
// owner's era, loaded and put on the tile facing it among the battle's
// effects, the screen on the tile and its sight around it; the unit among
// the battle's units, flown in from two tiles back (a step, the flight's
// step that queues the effect's hit, and two more), put back after, a
// pause outside a network game, the screen back on its centre for the
// screen player's unit, the strike's sight taken back and the effect
// released. Without the preferences: the screen on the tile and its sight,
// taken back, and a pause.
void animate_strike(Cpu& c, Unit u, int32_t x, int32_t y) {
	// The effect, its art's path, the neighbours' offsets and the vectors'
	// inserted values, where the original's frame has them, as their
	// addresses are passed on.
	constexpr uint32_t depth = 0x2cc;
	const Animation effect(c, c.esp - 0x298);
	const uint32_t path = c.esp - 0x110, offset_a = c.esp - 0x2cc, offset_b = c.esp - 0x2c8, offset_c = c.esp - 0x2b8,
	               step_dx = c.esp - 0x2bc, step_dy = c.esp - 0x2c4, effect_slot = c.esp - 0x2c8, unit_slot = c.esp - 0x2b4;
	int32_t centre_x = plus(Field<int32_t>(c.mem, globals::screen_tile_right), Field<int32_t>(c.mem, globals::screen_tile_left)) / 2;
	const int32_t centre_y =
	    plus(Field<int32_t>(c.mem, globals::screen_tile_top), Field<int32_t>(c.mem, globals::screen_tile_bottom)) / 2;
	if ((centre_x & 1) != (centre_y & 1)) {
		if (centre_x & 1) --centre_x;
		if (centre_y & 1) ++centre_x;
	}
	method_at(c, depth, civ3_animation_construct, effect.addr);
	if (!(preferences(c, depth, u) & 0x400)) {
		show(c, depth, x, y);
		reveal(c, depth, u, x, y, offset_a, offset_b);
		direct_at<update_strike_sight>(c, depth, u, x, y);
		running(c, true);
		wait(c, depth, 200);
		running(c, false);
		method_at(c, depth, civ3_animation_destruct, effect.addr);
		return;
	}
	const int32_t direction =
	    static_cast<int32_t>(method_at(c, depth, civ3_map_direction, globals::unit_art, {u32(x) - u32(u.x()), u32(y) - u32(u.y())}));
	direct_at<map::neighbor_offset>(c, depth, direction, gaddr<int32_t>{offset_b}, gaddr<int32_t>{offset_a});
	const Map map = the_map(c);
	const int32_t from_x = direct_at<map::wrap_x>(c, depth, map, plus(x, -2 * Field<int32_t>(c.mem, offset_b)));
	const int32_t from_y = direct_at<map::wrap_y>(c, depth, map, plus(y, -2 * Field<int32_t>(c.mem, offset_a)));
	const int32_t owner = u.owner();
	method_at(c, depth, civ3_unit_animation_path, globals::scenario, {u.addr, u32(civ3::player(c, u32(owner)).era()), path, u32(owner)});
	method_at(c, depth, civ3_unit_art_load_animation, globals::unit_art, {path, effect.addr, 0, ~0u, 1, 1});
	effect.unknown_184() = 0;
	place(c, depth, effect, pixel(x, 7), pixel(y, 6));
	aim(c, depth, effect, pixel(x, 7), pixel(y, 6));
	effect.direction() = direction;
	insert(c, depth, globals::battle_effects, effect_slot, effect.addr);
	show(c, depth, x, y);
	running(c, true);
	run(c, depth);
	running(c, false);
	reveal(c, depth, u, x, y, offset_b, offset_c);
	u.unknown_24e() = 1;
	insert(c, depth, globals::battle_units, unit_slot, u.addr);
	Field<uint32_t>(c.mem, globals::battle_shown) |= 1;
	const Animation a = u.animation();
	place(c, depth, a, pixel(from_x, 7), pixel(from_y, 6));
	const int32_t old_x = u.x(), old_y = u.y();
	u.x() = from_x;
	u.y() = from_y;
	// Each step's tile, from where the unit is, by the original's inlined
	// wraps; the step's offsets asked anew each time.
	const auto next = [&] {
		direct_at<map::neighbor_offset>(c, depth, direction, gaddr<int32_t>{step_dx}, gaddr<int32_t>{step_dy});
		return std::pair{direct_at<map::wrap_x>(c, depth, map, plus(u.x(), Field<int32_t>(c.mem, step_dx))),
		                 direct_at<map::wrap_y>(c, depth, map, plus(u.y(), Field<int32_t>(c.mem, step_dy)))};
	};
	const auto [x1, y1] = next();
	direct_at<animate_move>(c, depth, u, from_x, from_y, direction, a.holds_art() != 0, false);
	u.x() = x1;
	u.y() = y1;
	direct_at<animate_strike_flight>(c, depth, u, x1, y1, direction, effect, a.holds_art() != 0);
	const auto [x2, y2] = next();
	u.x() = x2;
	u.y() = y2;
	direct_at<animate_move>(c, depth, u, x2, y2, direction, a.holds_art() != 0, false);
	const auto [x3, y3] = next();
	u.x() = x3;
	u.y() = y3;
	direct_at<map::neighbor_offset>(c, depth, direction, gaddr<int32_t>{step_dx}, gaddr<int32_t>{step_dy});
	direct_at<animate_move>(c, depth, u, x3, y3, direction, a.holds_art() != 0, false);
	u.unknown_24e() = 0;
	// int_copy(end, end, first) copies nothing; the ints' destroy is empty.
	const IntVector units(c, globals::battle_units);
	units.last() = units.first();
	Field<uint32_t>(c.mem, globals::battle_shown) &= ~1u;
	u.y() = old_y;
	u.x() = old_x;
	place(c, depth, a, pixel(old_x, 7), pixel(old_y, 6));
	aim(c, depth, a, pixel(u.x(), 7), pixel(u.y(), 6));
	running(c, true);
	wait(c, depth, 250);
	if (u.owner() == static_cast<int32_t>(rc::rd32(c.mem, globals::screen_player))) {
		show(c, depth, centre_x, centre_y);
		run(c, depth);
	}
	running(c, false);
	direct_at<update_strike_sight>(c, depth, u, x, y);
	const IntVector effects(c, globals::battle_effects);
	effects.last() = effects.first();
	method_at(c, depth, civ3_unit_animation_release, globals::unit_art, {effect.addr});
	method_at(c, depth, civ3_animation_destruct, effect.addr);
}

// A bombardment's effect on (x, y) (0x005caf80), where the preferences of
// the unit's class animate strikes, its attack is not shown only once and
// its type has bombardment effects, on a tile that the screen's player sees:
// a tile effect made and linked at the end of the effects' list, of a hit
// (one of the four kinds, by a draw) 20 pixels above the tile, or of a miss
// on land or water within ten pixels of it either way (two draws), and a
// pause outside a network game.
void bombard_animation(Cpu& c, Unit u, int32_t x, int32_t y, bool hit) {
	constexpr uint32_t depth = 0;
	if (!(preferences(c, depth, u) & 0x400)) return;
	const Animation a = u.animation();
	if (static_cast<uint8_t>(method_at(c, depth, civ3_animation_show_attack_once, a.addr))) return;
	const biq::UnitType type = Ptr<biq::UnitType>(c.mem, globals::scenario_unit_types)[u32(u.type())];
	if (!type.bombard_effects()) return;
	const Map map = the_map(c);
	const int32_t screen = static_cast<int32_t>(rc::rd32(c.mem, globals::screen_player));
	const auto index = [&] { return (u32(map.width() >> 1) * u32(y) + ((u32(x) & 0xFFFF) >> 1)) & 0xFFFF; };
	uint32_t seen = direct_at<map::tile>(c, depth, map, index()).visible()[0];
	seen |= direct_at<map::tile>(c, depth, map, index()).visible()[1];
	seen |= direct_at<map::tile_at>(c, depth, x, y).visible()[2];
	seen |= direct_at<map::tile_at>(c, depth, x, y).visible_by_recon();
	if (!(seen & (1u << (u32(civ3::player(c, u32(screen)).id()) & 31)))) return;
	const uint32_t at = call_at(c, depth, civ3_operator_new, {uint32_t{sizeof(TileEffect::Layout)}});
	if (at) method_at(c, depth, civ3_animation_construct, at + uint32_t{offsetof(TileEffect::Layout, animation)});
	const auto draw = [&] { return static_cast<int32_t>(call_at(c, depth, civ3_rand)); };
	const int32_t across = draw() % 21, up = draw() % 21, which = draw() % 4;
	const TileEffect e(c.mem, at);
	e.x() = x;
	e.y() = y;
	e.unknown_194() = 0;
	e.random_start() = 0;
	// The hits' kinds by the third draw, and the misses' on land and water
	// (effect_animation_load's).
	constexpr int32_t hits[4] = {6, 4, 3, 5};
	constexpr int32_t miss = 7, miss_on_water = 8;
	const int32_t kind = hit ? hits[which]
	                     : static_cast<uint8_t>(virtual_at(c, depth, direct_at<map::tile>(c, depth, map, index()).addr, Tile::is_water_slot))
	                         ? miss_on_water
	                         : miss;
	e.kind() = kind;
	e.next() = 0;
	e.prev() = 0;
	const Animation effect = e.animation();
	direct_at<animations::load_effect>(c, depth, globals::unit_art, effect, kind);
	effect.tile_x() = x;
	effect.tile_y() = y;
	const int32_t dx = hit ? 0 : across - 10, dy = hit ? 0x14 : up - 10;
	place(c, depth, effect, pixel(x, 7) + dx, pixel(y, 6) - dy);
	aim(c, depth, effect, pixel(x, 7) + dx, pixel(y, 6) - dy);
	effect.direction() = 5;
	effect.queued_kind() = Animation::death;
	// Linked at the end of the effects' list.
	if (const uint32_t first = rc::rd32(c.mem, globals::tile_effects)) {
		uint32_t last = first;
		while (const uint32_t next = TileEffect(c.mem, last).next()) last = next;
		TileEffect(c.mem, last).next() = at;
		e.prev() = last;
	} else {
		rc::wr32(c.mem, globals::tile_effects, at);
	}
	wait(c, depth, 500);
}

// A nuke's blast on (x, y) (0x005c9460): a strike's animation for a unit
// whose art has no drop; else where the preferences of the unit's class
// animate strikes, the screen on the tile and its sight around it, the unit
// among the battle's units dropped from the screen's top (or the tile below
// on a tile of odd x plus y) onto the tile, facing 4, until its animation
// is complete or it has no hit points left, its death played facing 5 with
// the screen shaking (art only), a pause outside a network game, the unit
// put back, the screen back on its centre and the strike's sight taken
// back. Without the preferences: the screen on the tile and its sight,
// taken back, and a pause.
void animate_nuke_blast(Cpu& c, Unit u, int32_t x, int32_t y) {
	// The neighbours' offsets and the battle's unit, where the original's
	// frame has them, as their addresses are passed on.
	constexpr uint32_t depth = 0x10;
	const uint32_t offset_a = c.esp - 0x10, offset_b = c.esp - 0xc, offset_c = c.esp - 8, unit_slot = c.esp - 8;
	int32_t centre_x = plus(Field<int32_t>(c.mem, globals::screen_tile_right), Field<int32_t>(c.mem, globals::screen_tile_left)) / 2;
	const int32_t centre_y =
	    plus(Field<int32_t>(c.mem, globals::screen_tile_top), Field<int32_t>(c.mem, globals::screen_tile_bottom)) / 2;
	if ((centre_x & 1) != (centre_y & 1)) {
		if (centre_x & 1) --centre_x;
		if (centre_y & 1) ++centre_x;
	}
	const Animation a = u.animation();
	if (!static_cast<uint8_t>(method_at(c, depth, civ3_animation_has_drop, a.addr))) {
		direct_at<animate_strike>(c, depth, u, x, y);
		return;
	}
	if (!(preferences(c, depth, u) & 0x400)) {
		show(c, depth, x, y);
		reveal(c, depth, u, x, y, offset_a, offset_b);
		direct_at<update_strike_sight>(c, depth, u, x, y);
		running(c, true);
		wait(c, depth, 200);
		running(c, false);
		return;
	}
	show(c, depth, x, y);
	running(c, true);
	run(c, depth);
	running(c, false);
	reveal(c, depth, u, x, y, offset_b, offset_c);
	Field<uint32_t>(c.mem, globals::battle_shown) |= 1;
	u.unknown_24e() = 1;
	insert(c, depth, globals::battle_units, unit_slot, u.addr);
	running(c, true);
	const int32_t top = Field<int32_t>(c.mem, globals::screen_tile_top);
	int32_t from_y = top < 0 ? 0 : top;
	if (y < 0) from_y = 0;
	if ((u32(x) + u32(y)) & 1) from_y = plus(y, 1);
	const int32_t old_x = u.x(), old_y = u.y();
	u.x() = x;
	u.y() = from_y;
	place(c, depth, a, pixel(x, 7), pixel(from_y, 6));
	aim(c, depth, a, pixel(x, 7), pixel(approach_y(c, from_y, y), 6));
	a.direction() = 4;
	finish_motion(c, depth, u);
	if (a.holds_art()) {
		const Animator animator(c, globals::animator);
		animator.shaking() = !animator.shaking();
		a.direction() = 5;
		play(c, depth, u, Animation::death);
		animator.shaking() = !animator.shaking();
		Field<uint8_t>(c.mem, globals::map_redraw) = 1;
		Field<uint8_t>(c.mem, globals::keep_cursor) = 1;
	}
	wait(c, depth, 250);
	u.x() = old_x;
	u.y() = old_y;
	const IntVector units(c, globals::battle_units);
	units.last() = units.first();
	u.unknown_24e() = 0;
	Field<uint32_t>(c.mem, globals::battle_shown) &= ~1u;
	show(c, depth, centre_x, centre_y);
	run(c, depth);
	running(c, false);
	direct_at<update_strike_sight>(c, depth, u, x, y);
}

// An interception's animation on (x, y) (0x005cb2a0), where the
// preferences of the unit's class animate strikes: the SAM's effect loaded
// and put on the tile among the battle's effects, facing back toward the
// unit, the screen on the tile and its sight around it; the unit among the
// battle's units, flown in from two tiles back (three steps, its death
// queued after the first) and put back after, a pause outside a network
// game, the screen back on its centre, the strike's sight taken back and
// the effect released. Without the preferences: the screen on the tile and
// its sight, taken back, and a pause.
void animate_interception(Cpu& c, Unit u, int32_t x, int32_t y) {
	// The effect, the neighbours' offsets and the vectors' inserted values,
	// where the original's frame has them, as their addresses are passed on.
	constexpr uint32_t depth = 0x1cc;
	const Animation effect(c, c.esp - 0x194);
	const uint32_t offset_a = c.esp - 0x1cc, offset_b = c.esp - 0x1c8, offset_c = c.esp - 0x1b8, step_dx = c.esp - 0x1c0,
	               step_dy = c.esp - 0x1bc, effect_slot = c.esp - 0x1cc, unit_slot = c.esp - 0x1b4;
	int32_t centre_x = plus(Field<int32_t>(c.mem, globals::screen_tile_right), Field<int32_t>(c.mem, globals::screen_tile_left)) / 2;
	const int32_t centre_y =
	    plus(Field<int32_t>(c.mem, globals::screen_tile_top), Field<int32_t>(c.mem, globals::screen_tile_bottom)) / 2;
	if ((centre_x & 1) != (centre_y & 1)) {
		if (centre_x & 1) --centre_x;
		if (centre_y & 1) ++centre_x;
	}
	method_at(c, depth, civ3_animation_construct, effect.addr);
	if (!(preferences(c, depth, u) & 0x400)) {
		show(c, depth, x, y);
		reveal(c, depth, u, x, y, offset_a, offset_b);
		direct_at<update_strike_sight>(c, depth, u, x, y);
		running(c, true);
		wait(c, depth, 200);
		running(c, false);
		method_at(c, depth, civ3_animation_destruct, effect.addr);
		return;
	}
	const int32_t direction =
	    static_cast<int32_t>(method_at(c, depth, civ3_map_direction, globals::unit_art, {u32(x) - u32(u.x()), u32(y) - u32(u.y())}));
	direct_at<map::neighbor_offset>(c, depth, direction, gaddr<int32_t>{offset_a}, gaddr<int32_t>{offset_b});
	const Map map = the_map(c);
	const int32_t from_x = direct_at<map::wrap_x>(c, depth, map, plus(x, -2 * Field<int32_t>(c.mem, offset_a)));
	const int32_t from_y = direct_at<map::wrap_y>(c, depth, map, plus(y, -2 * Field<int32_t>(c.mem, offset_b)));
	method_at(c, depth, civ3_unit_art_load_animation, globals::unit_art, {globals::str_sam_animation, effect.addr, 0, ~0u, 1, 1});
	insert(c, depth, globals::battle_effects, effect_slot, effect.addr);
	place(c, depth, effect, pixel(x, 7), pixel(y, 6));
	aim(c, depth, effect, pixel(x, 7), pixel(y, 6));
	effect.tile_x() = x;
	effect.tile_y() = y;
	effect.direction() = static_cast<int32_t>(call_at(c, depth, civ3_neighbor_direction, {u32(direction) + 4}));
	show(c, depth, x, y);
	running(c, true);
	run(c, depth);
	running(c, false);
	reveal(c, depth, u, x, y, offset_b, offset_c);
	const Animation a = u.animation();
	place(c, depth, a, pixel(from_x, 7), pixel(from_y, 6));
	u.unknown_24e() = 1;
	insert(c, depth, globals::battle_units, unit_slot, u.addr);
	Field<uint32_t>(c.mem, globals::battle_shown) |= 1;
	effect.queued_kind() = Animation::death;
	const int32_t old_x = u.x(), old_y = u.y();
	u.x() = from_x;
	u.y() = from_y;
	// Each step's tile, from where the unit is, by the original's inlined
	// wraps; the step's offsets asked anew each time.
	const auto next = [&] {
		direct_at<map::neighbor_offset>(c, depth, direction, gaddr<int32_t>{step_dx}, gaddr<int32_t>{step_dy});
		return std::pair{direct_at<map::wrap_x>(c, depth, map, plus(u.x(), Field<int32_t>(c.mem, step_dx))),
		                 direct_at<map::wrap_y>(c, depth, map, plus(u.y(), Field<int32_t>(c.mem, step_dy)))};
	};
	const auto [x1, y1] = next();
	direct_at<animate_move>(c, depth, u, from_x, from_y, direction, a.holds_art() != 0, false);
	u.x() = x1;
	u.y() = y1;
	const auto [x2, y2] = next();
	direct_at<animate_move>(c, depth, u, x1, y1, direction, a.holds_art() != 0, false);
	u.x() = x2;
	u.y() = y2;
	a.queued_kind() = Animation::death;
	direct_at<animate_move>(c, depth, u, x2, y2, direction, a.holds_art() != 0, false);
	const auto [x3, y3] = next();
	u.x() = x3;
	u.y() = y3;
	u.unknown_24e() = 0;
	// int_copy(end, end, first) copies nothing; the ints' destroy is empty.
	const IntVector units(c, globals::battle_units);
	units.last() = units.first();
	Field<uint32_t>(c.mem, globals::battle_shown) &= ~1u;
	u.y() = old_y;
	u.x() = old_x;
	place(c, depth, a, pixel(old_x, 7), pixel(old_y, 6));
	aim(c, depth, a, pixel(u.x(), 7), pixel(u.y(), 6));
	running(c, true);
	wait(c, depth, 250);
	show(c, depth, centre_x, centre_y);
	run(c, depth);
	running(c, false);
	direct_at<update_strike_sight>(c, depth, u, x, y);
	const IntVector effects(c, globals::battle_effects);
	effects.last() = effects.first();
	method_at(c, depth, civ3_unit_animation_release, globals::unit_art, {effect.addr});
	method_at(c, depth, civ3_animation_destruct, effect.addr);
}

// Air combat's animation on (x, y) (0x005c9f10) of the unit and the
// interceptor that met it there, `won` where the interceptor won. Where the
// preferences of the unit's class animate strikes: the unit coming from two
// tiles back toward the tile and the interceptor from two tiles back a
// quarter turn to the side (the arts of both quicker along a north-south
// line, by the first of the two that flies it), the screen on the tile and
// its sight around it, both among the battle's units: the loser takes a
// step, both fly a step together, the winner attacking, and another, the
// loser dying, and the winner a last step; both are put back, a pause
// outside a network game and the screen back on its centre, and the
// strike's sight taken back. Without the preferences: the screen on the
// tile and its sight, taken back, and a pause in a network game only.
void animate_air_combat(Cpu& c, Unit u, int32_t x, int32_t y, Unit interceptor, bool won) {
	// The neighbours' offsets and the vectors' inserted value, where the
	// original's frame has them, as their addresses are passed on: without
	// the preferences, the dx of the sight's is the interceptor's argument
	// slot, and the inserted value the slot of `won`.
	constexpr uint32_t depth = 0x50;
	const uint32_t step_dx = c.esp - 0x4c, step_dy = c.esp - 0x50, sight_dx = c.esp - 0x3c, sight_dy = c.esp - 0x38,
	               start_dx = c.esp - 0x44, start_dy = c.esp - 0x3c, unit_slot = c.esp + 0x10;
	int32_t centre_x = plus(Field<int32_t>(c.mem, globals::screen_tile_right), Field<int32_t>(c.mem, globals::screen_tile_left)) / 2;
	const int32_t centre_y =
	    plus(Field<int32_t>(c.mem, globals::screen_tile_top), Field<int32_t>(c.mem, globals::screen_tile_bottom)) / 2;
	if ((centre_x & 1) != (centre_y & 1)) {
		if (centre_x & 1) --centre_x;
		if (centre_y & 1) ++centre_x;
	}
	if (!(preferences(c, depth, u) & 0x400)) {
		show(c, depth, x, y);
		reveal(c, depth, u, x, y, c.esp + 0xc, c.esp - 0x40);
		direct_at<update_strike_sight>(c, depth, u, x, y);
		running(c, true);
		if (multiplayer(c, depth)) method_at(c, depth, civ3_animator_wait, globals::animator, {200, 0});
		running(c, false);
		return;
	}
	// Each flier's way: its direction and its tile.
	struct Flight {
		int32_t direction, x, y;
	};
	const Map map = the_map(c);
	Flight mine{}, theirs{};
	mine.direction =
	    static_cast<int32_t>(method_at(c, depth, civ3_map_direction, globals::unit_art, {u32(x) - u32(u.x()), u32(y) - u32(u.y())}));
	direct_at<map::neighbor_offset>(c, depth, mine.direction, gaddr<int32_t>{start_dx}, gaddr<int32_t>{start_dy});
	mine.x = direct_at<map::wrap_x>(c, depth, map, plus(x, -2 * Field<int32_t>(c.mem, start_dx)));
	mine.y = direct_at<map::wrap_y>(c, depth, map, plus(y, -2 * Field<int32_t>(c.mem, start_dy)));
	theirs.direction = mine.direction - 2 < 1 ? mine.direction + 6 : mine.direction - 2;
	direct_at<map::neighbor_offset>(c, depth, theirs.direction, gaddr<int32_t>{step_dx}, gaddr<int32_t>{step_dy});
	theirs.x = direct_at<map::wrap_x>(c, depth, map, plus(x, -2 * Field<int32_t>(c.mem, step_dx)));
	theirs.y = direct_at<map::wrap_y>(c, depth, map, plus(y, -2 * Field<int32_t>(c.mem, step_dy)));
	method_at(c, depth, civ3_main_screen_show_tile, globals::main_screen, {u32(x), u32(y)});
	running(c, true);
	run(c, depth);
	running(c, false);
	reveal(c, depth, u, x, y, sight_dx, sight_dy);
	// The art of the first flier along a north-south line, faster by 10.
	const auto north_south = [](int32_t d) { return d == 8 || d == 4; };
	const auto quicken = [&](int32_t by) {
		const Unit flier = north_south(theirs.direction) ? interceptor : north_south(mine.direction) ? u : Unit(c, 0);
		if (flier && flier.animation().holds_art()) UnitTypeArt(c, flier.animation().info().get()).fast_speed() += by;
	};
	quicken(10);
	place(c, depth, u.animation(), pixel(mine.x, 7), pixel(mine.y, 6));
	aim(c, depth, u.animation(), pixel(mine.x, 7), pixel(mine.y, 6));
	place(c, depth, interceptor.animation(), pixel(theirs.x, 7), pixel(theirs.y, 6));
	aim(c, depth, interceptor.animation(), pixel(theirs.x, 7), pixel(theirs.y, 6));
	// The winner, and the loser, with their ways.
	const Unit winner = won ? interceptor : u, loser = won ? u : interceptor;
	Flight& ahead = won ? theirs : mine;
	Flight& behind = won ? mine : theirs;
	winner.unknown_24e() = 1;
	loser.unknown_24e() = 1;
	insert(c, depth, globals::battle_units, unit_slot, winner.addr);
	insert(c, depth, globals::battle_units, unit_slot, loser.addr);
	winner.animation().unknown_184() = 0;
	direct_at<ui::animator_collect_units>(c, depth, Animator(c, globals::animator));
	Field<uint32_t>(c.mem, globals::battle_shown) |= 1;
	const int32_t loser_x = loser.x(), winner_x = winner.x(), winner_y = winner.y(), loser_y = loser.y();
	winner.y() = ahead.y;
	winner.x() = ahead.x;
	loser.x() = behind.x;
	loser.y() = behind.y;
	// A way's next tile, by the original's inlined wraps.
	const auto step = [&](const Flight& f) {
		direct_at<map::neighbor_offset>(c, depth, f.direction, gaddr<int32_t>{step_dx}, gaddr<int32_t>{step_dy});
		return std::pair{direct_at<map::wrap_x>(c, depth, map, plus(f.x, Field<int32_t>(c.mem, step_dx))),
		                 direct_at<map::wrap_y>(c, depth, map, plus(f.y, Field<int32_t>(c.mem, step_dy)))};
	};
	const auto together = [&] {
		direct_at<animate_moves_together>(c, depth, loser, winner, behind.x, behind.y, ahead.x, ahead.y, behind.direction,
		                                  ahead.direction, loser.animation().holds_art() != 0,
		                                  winner.animation().holds_art() != 0);
	};
	{
		const auto [nx, ny] = step(behind);
		direct_at<animate_move>(c, depth, loser, behind.x, behind.y, behind.direction, true, false);
		behind.x = nx;
		loser.x() = nx;
		loser.y() = ny;
		behind.y = ny;
	}
	winner.animation().unknown_184() = 1;
	winner.animation().queued_kind() = Animation::attack;
	together();
	{
		const auto [nx, ny] = step(behind);
		behind.x = nx;
		behind.y = ny;
		loser.y() = ny;
		loser.x() = nx;
	}
	{
		const auto [nx, ny] = step(ahead);
		ahead.x = nx;
		ahead.y = ny;
		winner.y() = ny;
		winner.x() = nx;
	}
	winner.animation().queued_kind() = walk;
	loser.animation().queued_kind() = Animation::death;
	together();
	{
		const auto [nx, ny] = step(behind);
		behind.x = nx;
		behind.y = ny;
		loser.y() = ny;
		loser.x() = nx;
	}
	{
		const auto [nx, ny] = step(ahead);
		ahead.x = nx;
		winner.x() = nx;
		ahead.y = ny;
		winner.y() = ny;
		direct_at<map::neighbor_offset>(c, depth, ahead.direction, gaddr<int32_t>{step_dx}, gaddr<int32_t>{step_dy});
		direct_at<animate_move>(c, depth, winner, nx, ny, ahead.direction, winner.animation().holds_art() != 0, false);
	}
	winner.x() = winner_x;
	winner.y() = winner_y;
	loser.x() = loser_x;
	loser.y() = loser_y;
	for (const Unit flier : {winner, loser}) {
		place(c, depth, flier.animation(), pixel(flier.x(), 7), pixel(flier.y(), 6));
		aim(c, depth, flier.animation(), pixel(flier.x(), 7), pixel(flier.y(), 6));
	}
	winner.unknown_24e() = 0;
	loser.unknown_24e() = 0;
	// The units' vector emptied, as int_copy(end, end, first) leaves it.
	const IntVector units(c, globals::battle_units);
	units.last() = units.first();
	Field<uint32_t>(c.mem, globals::battle_shown) &= ~1u;
	quicken(-10);
	running(c, true);
	direct_at<ui::animator_collect_units>(c, depth, Animator(c, globals::animator));
	wait(c, depth, 250);
	show(c, depth, centre_x, centre_y);
	run(c, depth);
	running(c, false);
	direct_at<update_strike_sight>(c, depth, u, x, y);
}

} // namespace civ3::units

CIV3_ADAPTER(unit_animate_air_combat, civ3::units::animate_air_combat);
CIV3_ADAPTER(unit_animate_interception, civ3::units::animate_interception);
CIV3_ADAPTER(unit_animate_nuke_blast, civ3::units::animate_nuke_blast);
CIV3_ADAPTER(unit_bombard_animation, civ3::units::bombard_animation);
CIV3_ADAPTER(unit_animate_strike_flight, civ3::units::animate_strike_flight);
CIV3_ADAPTER(unit_animate_strike, civ3::units::animate_strike);
CIV3_ADAPTER(unit_update_strike_sight, civ3::units::update_strike_sight);
CIV3_ADAPTER(unit_animate_air_drop, civ3::units::animate_air_drop);
CIV3_ADAPTER(unit_animate_paradrop, civ3::units::animate_paradrop);
CIV3_ADAPTER(unit_animate_nuke_launch, civ3::units::animate_nuke_launch);
CIV3_ADAPTER(unit_animate_cruise_missile, civ3::units::animate_cruise_missile);
CIV3_ADAPTER(unit_animate_sdi, civ3::units::animate_sdi);
