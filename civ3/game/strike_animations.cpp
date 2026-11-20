// The launch, missile flight and SDI interception.

#include "civ3/engine/animation.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/game.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/unit.h"
#include "civ3/override.h"

#include <cstdlib>

CIV3_HAND_WRITTEN(is_multiplayer);
CIV3_HAND_WRITTEN(game_preferences_for);
CIV3_HAND_WRITTEN(main_screen_show_tile);
CIV3_HAND_WRITTEN(animator_collect_units);
CIV3_RECOMPILED(animator_run);
CIV3_RECOMPILED(animator_wait);
CIV3_RECOMPILED(animator_play_unit);
CIV3_HAND_WRITTEN(animator_forget_unit);
CIV3_HAND_WRITTEN(sight_see_by_units);
CIV3_RECOMPILED(unit_update_strike_sight);
CIV3_RECOMPILED(unit_animate_move);
CIV3_HAND_WRITTEN(map_direction);
CIV3_HAND_WRITTEN(int_vector_insert);
CIV3_HAND_WRITTEN(animation_construct);
CIV3_HAND_WRITTEN(animation_destruct);
CIV3_HAND_WRITTEN(animation_has_launch);
CIV3_HAND_WRITTEN(animation_show_attack_once);
CIV3_HAND_WRITTEN(animation_complete);
CIV3_HAND_WRITTEN(unit_art_load_animation);
CIV3_HAND_WRITTEN(unit_type_art_stop_sound);
CIV3_HAND_WRITTEN(unit_animation_release);
CIV3_HAND_WRITTEN(animation_set_position);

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
	civ3::method_at(c, depth, civ3_unit_update_strike_sight, u.addr, {u32(x), u32(y)});
}
} // namespace

namespace civ3::units {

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
		method_at(c, depth, civ3_unit_update_strike_sight, u.addr, {u32(x), u32(y)});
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
		method_at(c, depth, civ3_unit_animate_move, u.addr, {u32(from_x), u32(from_y), u32(direction), a.holds_art(), 0});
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
	method_at(c, depth, civ3_unit_update_strike_sight, u.addr, {u32(x), u32(y)});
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
		method_at(c, depth, civ3_unit_update_strike_sight, u.addr, {u32(x), u32(y)});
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
		method_at(c, depth, civ3_unit_update_strike_sight, u.addr, {u32(x), u32(y)});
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
		method_at(c, depth, civ3_unit_animate_move, u.addr, {u32(ux), u32(uy), u32(direction), a.holds_art(), 0});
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
} // namespace civ3::units

CIV3_ADAPTER(unit_animate_air_drop, civ3::units::animate_air_drop);
CIV3_ADAPTER(unit_animate_paradrop, civ3::units::animate_paradrop);
CIV3_ADAPTER(unit_animate_nuke_launch, civ3::units::animate_nuke_launch);
CIV3_ADAPTER(unit_animate_cruise_missile, civ3::units::animate_cruise_missile);
CIV3_ADAPTER(unit_animate_sdi, civ3::units::animate_sdi);
