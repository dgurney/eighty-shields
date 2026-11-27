// The launch, missile flight and SDI interception.

#include "civ3/engine/unit_art.h"
#include "civ3/guest/frame.h"
#include "civ3/engine/unit_art.h"
#include "civ3/game/int_vector.h"
#include "civ3/game/map_queries.h"
#include "civ3/engine/native/animation.h"
#include "civ3/engine/native/animation_ends.h"
#include "civ3/engine/native/message_pump.h"
#include "civ3/net/multiplayer.h"
#include "civ3/game/scenario.h"
#include "civ3/crt/runtime.h"
#include "civ3/ui/main_screen.h"
#include "civ3/guest/override.h"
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
#include "civ3/ui/animator.h"

#include <cstdlib>

namespace {
namespace source_literals {

CIV3_STRING(str_sam_animation, "Art\\Animations\\SAM\\SAM.ini");
CIV3_STRING(str_sdi_animation, "Art\\Animations\\SDI\\SDI.ini");

} // namespace source_literals
} // namespace


namespace {

using civ3::Animation;
using civ3::Field;
using civ3::Map;
using civ3::Player;
using civ3::Unit;
using civ3::PointerVector;
using rc::Cpu;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t plus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) + u32(b)); }
int32_t minus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) - u32(b)); }
bool multiplayer(Cpu& c, uint32_t depth) { return static_cast<uint8_t>(civ3::direct_at<civ3::net::is_multiplayer>(c,
	depth)) != 0; }
uint32_t preferences(Cpu& c, uint32_t depth, Unit u) {
	const civ3::biq::UnitType type = civ3::the_scenario(c).unit_types()[u32(u.type())];
	return civ3::direct_at<civ3::game::preferences_for>(c, depth, civ3::the_game(c),
		type.unit_class());
}
void running(const Cpu& c, bool value) { civ3::the_animator(c).animating() = value; }
void show(Cpu& c, uint32_t depth, int32_t x, int32_t y) {
	if (!multiplayer(c, depth))
		civ3::direct_at<civ3::ui::main_screen_show_tile>(c, depth, civ3::the_main_screen(c),
			x, y);
}
void run(Cpu& c, uint32_t depth) { civ3::direct_at<civ3::ui::animator_run>(c, depth,
	civ3::the_animator(c)); }
void wait(Cpu& c, uint32_t depth, uint32_t ms) {
	if (!multiplayer(c, depth)) civ3::direct_at<civ3::ui::animator_wait>(c, depth,
		civ3::the_animator(c), static_cast<int32_t>(ms), 0);
}
void play(Cpu& c, uint32_t depth, Unit u, uint32_t kind) {
	civ3::direct_at<civ3::ui::animator_play_unit>(c, depth, civ3::the_animator(c),
		u, static_cast<int32_t>(kind), 0);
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
// A battle's list of objects, a vector of ints that holds their addresses:
// the object put after the last, by way of the original's local `local`.
// A struct's member, so that its calls' lookup does not take the local's
// type's namespaces, which a pointer field's of void cannot give.
struct Battle {
	static void insert(Cpu& c, uint32_t, PointerVector list, const civ3::proxy_t<civ3::gaddr<void>>& local,
	                   civ3::gaddr<void> value) {
		local.set(value);
		list.append(c, value);
	}
};
void finish_motion(Cpu& c, uint32_t depth, Unit u) {
	while (!civ3::direct_at<civ3::engine::animation_complete>(c, depth,
		u.animation().summary())) {
		const int32_t hp = static_cast<int32_t>(u32(civ3::direct_at<civ3::units::max_hit_points>(c, depth, u)) - u32(u.damage()));
		if (hp <= 0) break;
		run(c, depth);
	}
}
void reveal(Cpu& c, uint32_t depth, Unit u, int32_t x, int32_t y, civ3::Local<int32_t> dx, civ3::Local<int32_t> dy) {
	for (int32_t i = 0; i < 9; ++i) {
		civ3::direct_at<civ3::map::neighbor_offset>(c, depth, i, dx.ptr(), dy.ptr());
		const int32_t nx = civ3::direct_at<civ3::map::wrap_x>(c, depth, civ3::the_map(c), plus(x, dx.get()));
		const int32_t ny = civ3::direct_at<civ3::map::wrap_y>(c, depth, civ3::the_map(c), plus(y, dy.get()));
		if (civ3::direct_at<civ3::map::in_bounds>(c, depth, civ3::the_map(c), nx, ny))
			civ3::direct_at<civ3::players::see_by_units>(c, depth, civ3::player(c, u32(u.owner())), nx, ny);
	}
	civ3::the_animator(c).sight_redraw() = 1;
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
	civ3::direct_at<civ3::engine::animation_set_position>(c, depth, a, px, py);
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
	const PointerVector units = civ3::the_animator(c).battle_units();
	units.last() = units.first();
	civ3::the_animator(c).battle_shown() &= ~1u;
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
	civ3::storage_t<int32_t> dx_storage{};
	const civ3::Local<int32_t> dx = civ3::local_view<int32_t>(dx_storage);
	civ3::storage_t<int32_t> dy_storage{};
	const civ3::Local<int32_t> dy = civ3::local_view<int32_t>(dy_storage);
	civ3::storage_t<int32_t> next_storage{};
	civ3::Local<int32_t> next = civ3::local_view<int32_t>(next_storage);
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
			direct_at<map::neighbor_offset>(c, depth, k, dx.ptr(), dy.ptr());
			const int32_t mx = direct_at<map::wrap_x>(c, depth, map, plus(tx, dx));
			const int32_t my = direct_at<map::wrap_y>(c, depth, map, plus(ty, dy));
			if (!on_map(mx, my) || !direct_at<map::in_bounds>(c, depth, map, mx, my)) continue;
			const Tile t = direct_at<map::tile>(c, depth, map, index(mx, my));
			int32_t id = direct_at<tile_units::get>(c, depth, list, static_cast<int32_t>(t.get_unit_at(c, depth)),
			                                        next.ptr());
			while (id != -1) {
				const Unit other(c, units.object(id).as<Unit>());
				if (other && other.owner() == u.owner() && other != u && direct_at<can_see_tile>(c, depth, other, tx, ty)) return true;
				const int32_t slot = next;
				if (list.slots().get() && slot >= 0 && slot <= list.last()) {
					const TileUnitSlot s = list.slots()[u32(slot)];
					next = s.next();
					id = s.unit();
				} else {
					next = -1;
					id = list.no_unit();
				}
			}
		}
		return false;
	};
	for (int32_t i = 0; i < 9; ++i) {
		direct_at<map::neighbor_offset>(c, depth, i, dx.ptr(), dy.ptr());
		const int32_t nx = direct_at<map::wrap_x>(c, depth, map, plus(x, dx));
		const int32_t ny = direct_at<map::wrap_y>(c, depth, map, plus(y, dy));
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
	civ3::the_animator(c).sight_redraw() = 1;
}

void animate_nuke_launch(Cpu& c, Unit u) {
	civ3::storage_t<civ3::gaddr<void>> result_storage{};
	constexpr uint32_t depth = 4;
	const Animation a = u.animation();
	if (!(preferences(c, depth, u) & 0x400) || !static_cast<uint8_t>(civ3::direct_at<civ3::engine::animation_has_launch>(c,
		depth, a))) return;
	if (a.holds_art()) {
		a.direction() = 5;
		play(c, depth, u, 10);
	}
	running(c, false);
	civ3::the_animator(c).battle_shown() |= 1;
	u.unknown_24e() = 1;
	Battle::insert(c, depth, civ3::the_animator(c).battle_units(), civ3::local_view<civ3::gaddr<void>>(result_storage), u.ptr());
	running(c, true);
	const int32_t y = plus(u.y(), -2);
	int32_t top = civ3::the_main_screen(c).screen_tile_top();
	const int32_t height = the_map(c).height();
	if (top >= height / 2 && y < height / 2 && top - y > 2) top -= height;
	position(a, u.x(), y);
	destination(a, u.x(), top);
	a.direction() = 5;
	finish_motion(c, depth, u);
}

void animate_cruise_missile(Cpu& c, Unit u, int32_t x, int32_t y) {
	civ3::storage_t<civ3::gaddr<void>> result_storage{};
	constexpr uint32_t depth = 0x38;
	civ3::storage_t<int32_t> dx_storage{};
	const civ3::Local<int32_t> dx = civ3::local_view<int32_t>(dx_storage);
	civ3::storage_t<int32_t> dy_storage{};
	const civ3::Local<int32_t> dy = civ3::local_view<int32_t>(dy_storage);
	if (!(preferences(c, depth, u) & 0x400)) {
		show(c, depth, x, y);
		reveal(c, depth, u, x, y, dx, dy);
		direct_at<update_strike_sight>(c, depth, u, x, y);
		running(c, true);
		wait(c, depth, 200);
		running(c, false);
		return;
	}
	const int32_t direction = direct_at<map::direction>(c, depth, minus(x, u.x()), minus(y, u.y()));
	direct_at<map::neighbor_offset>(c, depth, direction, dx.ptr(), dy.ptr());
	const int32_t step_x = dx, step_y = dy;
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
	civ3::the_animator(c).battle_shown() |= 1;
	u.unknown_24e() = 1;
	Battle::insert(c, depth, civ3::the_animator(c).battle_units(), civ3::local_view<civ3::gaddr<void>>(result_storage), u.ptr());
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
		if (!static_cast<uint8_t>(civ3::direct_at<civ3::engine::animation_show_attack_once>(c, depth,
			a))) play(c, depth, u, 6);
	}
	u.unknown_24e() = 0;
	// int_copy(end, end, first) copies nothing; the ints' destroy is empty.
	const PointerVector units = civ3::the_animator(c).battle_units();
	units.last() = units.first();
	civ3::the_animator(c).battle_shown() &= ~1u;
	if (static_cast<uint8_t>(civ3::direct_at<civ3::engine::animation_show_attack_once>(c, depth,
		a))) {
		u.spent() = 1;
		civ3::direct_at<civ3::ui::animator_forget_unit>(c, depth, civ3::the_animator(c),
			u);
	} else {
		wait(c, depth, 250);
	}
	u.x() = old_x;
	u.y() = old_y;
	direct_at<update_strike_sight>(c, depth, u, x, y);
	running(c, false);
}

void animate_sdi(Cpu& c, Unit u, int32_t x, int32_t y) {
	civ3::storage_t<int32_t> result_storage{};
	civ3::storage_t<int32_t> result_value{};
	civ3::storage_t<civ3::gaddr<void>> result_value_2{};
	civ3::storage_t<int32_t> result_value_3{};
	civ3::storage_t<int32_t> result_value_4{};
	civ3::storage_t<civ3::gaddr<void>> result_value_5{};
	constexpr uint32_t depth = 0x1ac;
	civ3::storage_t<Animation> effect_storage{};
	const Animation effect = civ3::local_view<Animation>(effect_storage);
	int32_t center_x = plus(civ3::the_main_screen(c).screen_tile_left(), civ3::the_main_screen(c).screen_tile_right()) / 2;
	const int32_t center_y = plus(civ3::the_main_screen(c).screen_tile_top(), civ3::the_main_screen(c).screen_tile_bottom()) / 2;
	if ((center_x & 1) != (center_y & 1)) center_x += (center_y & 1) ? 1 : -1;
	civ3::direct_at<civ3::engine::animation_construct>(c, depth, effect);
	if (!(preferences(c, depth, u) & 0x400)) {
		show(c, depth, x, y);
		reveal(c, depth, u, x, y, civ3::local_view<int32_t>(result_storage), civ3::local_view<int32_t>(result_value));
		direct_at<update_strike_sight>(c, depth, u, x, y);
		running(c, true);
		wait(c, depth, 200);
		running(c, false);
	} else {
		civ3::direct_at<civ3::engine::unit_art_load_animation>(c, depth, civ3::the_unit_art(c),
			::source_literals::str_sdi_animation.ptr(), effect, 0, ~0u, 1, true);
		position(effect, x, plus(y, -2));
		destination(effect, x, plus(y, -2));
		effect.direction() = 5;
		effect.tile_x() = x;
		effect.tile_y() = y;
		Battle::insert(c, depth, civ3::the_animator(c).battle_effects(), civ3::local_view<civ3::gaddr<void>>(result_value_2), effect.ptr());
		show(c, depth, x, y);
		running(c, true);
		run(c, depth);
		running(c, false);
		reveal(c, depth, u, x, y, civ3::local_view<int32_t>(result_value_3), civ3::local_view<int32_t>(result_value_4));
		u.unknown_24e() = 1;
		Battle::insert(c, depth, civ3::the_animator(c).battle_units(), civ3::local_view<civ3::gaddr<void>>(result_value_5), u.ptr());
		civ3::the_animator(c).battle_shown() |= 1;
		running(c, true);
		int32_t from_y = y < 0 ? 0 : civ3::the_main_screen(c).screen_tile_top().get();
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
		civ3::direct_at<civ3::engine::unit_type_art_stop_sound>(c, depth, civ3::UnitTypeArt(c, a.info().get().as<civ3::UnitTypeArt>()), 2,
			a);
		a.queued_kind() = 9;
		destination(a, x, approach_y(c, from_y, y));
		a.direction() = 5;
		a.unknown_186() = 1;
		play(c, depth, u, 9);
		a.unknown_186() = 0;
		a.unknown_184() = 0;
		u.x() = old_x;
		u.y() = old_y;
		const PointerVector units = civ3::the_animator(c).battle_units();
		units.last() = units.first();
		u.unknown_24e() = 0;
		civ3::the_animator(c).battle_shown() &= ~1u;
		show(c, depth, center_x, center_y);
		run(c, depth);
		running(c, false);
		direct_at<update_strike_sight>(c, depth, u, x, y);
		const PointerVector effects = civ3::the_animator(c).battle_effects();
		effects.last() = effects.first();
		civ3::direct_at<civ3::engine::unit_animation_release>(c, depth, civ3::the_unit_art(c),
			effect);
	}
	civ3::direct_at<civ3::engine::animation_destruct>(c, depth, effect);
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
	civ3::storage_t<int32_t> step_dy_storage{};
	const civ3::Local<int32_t> step_dy = civ3::local_view<int32_t>(step_dy_storage);
	civ3::storage_t<int32_t> near_dx_storage{};
	const civ3::Local<int32_t> near_dx = civ3::local_view<int32_t>(near_dx_storage);
	civ3::storage_t<int32_t> near_dy_storage{};
	const civ3::Local<int32_t> near_dy = civ3::local_view<int32_t>(near_dy_storage);
	civ3::storage_t<int32_t> step_dx_storage{};
	const civ3::Local<int32_t> step_dx = civ3::local_view<int32_t>(step_dx_storage);
	civ3::storage_t<int32_t> sight_dy_storage{};
	const civ3::Local<int32_t> sight_dy = civ3::local_view<int32_t>(sight_dy_storage);
	civ3::storage_t<civ3::gaddr<void>> battle_unit_storage{};
	const civ3::proxy_t<civ3::gaddr<void>> battle_unit = civ3::local_view<civ3::gaddr<void>>(battle_unit_storage);
	const Map map = the_map(c);
	const int32_t top = civ3::the_main_screen(c).screen_tile_top(), bottom = civ3::the_main_screen(c).screen_tile_bottom();
	int32_t centre_x = plus(civ3::the_main_screen(c).screen_tile_right(), civ3::the_main_screen(c).screen_tile_left()) / 2;
	const int32_t centre_y = plus(top, bottom) / 2;
	if ((centre_x & 1) != (centre_y & 1)) {
		if (centre_x & 1) --centre_x;
		if (centre_y & 1) ++centre_x;
	}
	const int32_t direction = static_cast<int32_t>(
		static_cast<uint32_t>(direct_at<map::direction>(c, depth, minus(x, u.x()), minus(y, u.y()))));
	const auto offset = [&](int32_t n, civ3::Local<int32_t> dx, civ3::Local<int32_t> dy) {
		direct_at<map::neighbor_offset>(c, depth, n, dx.ptr(), dy.ptr());
		return std::pair{dx.get(), dy.get()};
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
	if (a.holds_art()) civ3::direct_at<civ3::engine::animation_set_position>(c, depth, a,
		pixel(from_x, 7), pixel(from_y, 6));
	civ3::the_animator(c).battle_shown() |= 1;
	u.unknown_24e() = 1;
	Battle::insert(c, depth, civ3::the_animator(c).battle_units(), battle_unit, u.ptr());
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
		const Player screen = civ3::player(c, static_cast<uint32_t>(civ3::the_main_screen(c).screen_player().get()));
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
		civ3::direct_at<civ3::engine::animation_set_position>(c, outer, a,
			pixel(home_x, 7), pixel(home_y, 6));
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
	civ3::storage_t<int32_t> result_storage{};
	civ3::storage_t<int32_t> result_value{};
	civ3::storage_t<civ3::gaddr<void>> result_value_2{};
	constexpr uint32_t outer = 0x14, depth = 0x1c;
	running(c, true);
	show(c, outer, x, y);
	run(c, depth);
	reveal(c, depth, u, x, y, civ3::local_view<int32_t>(result_storage), civ3::local_view<int32_t>(result_value));
	const int32_t home_x = u.x(), home_y = u.y();
	const Animation a = u.animation();
	if (a.holds_art()) {
		civ3::direct_at<civ3::engine::animation_set_position>(c, depth, a, pixel(x, 7),
			pixel(y, 6));
		destination(a, x, y);
	}
	civ3::the_animator(c).battle_shown() |= 1;
	u.unknown_24e() = 1;
	Battle::insert(c, depth, civ3::the_animator(c).battle_units(), civ3::local_view<civ3::gaddr<void>>(result_value_2), u.ptr());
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
	civ3::storage_t<int32_t> dx_storage{};
	const civ3::Local<int32_t> dx = civ3::local_view<int32_t>(dx_storage);
	civ3::storage_t<int32_t> dy_storage{};
	const civ3::Local<int32_t> dy = civ3::local_view<int32_t>(dy_storage);
	direct_at<map::neighbor_offset>(c, depth, direction, dx.ptr(), dy.ptr());
	const Map map = the_map(c);
	int32_t to_x = direct_at<map::wrap_x>(c, depth, map, plus(dx, x));
	int32_t to_y = direct_at<map::wrap_y>(c, depth, map, plus(dy, y));
	if (!follow) return;
	const int32_t real_x = to_x, real_y = to_y;
	if (!u.moving()) civ3::direct_at<civ3::ui::animator_add_moving>(c, depth, civ3::the_animator(c),
		u);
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
	a.direction() = direct_at<map::direction>(c, depth, minus(to_x, x), minus(to_y, y));
	const int32_t start = distance(a);
	bool hit_queued = false;
	const Animator animator = civ3::the_animator(c);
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
			civ3::direct_at<civ3::engine::pump_mouse>(c, depth);
			civ3::direct_at<civ3::engine::pump_keyboard>(c, depth);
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
	civ3::storage_t<int32_t> offset_b_storage{};
	civ3::storage_t<civ3::gaddr<void>> effect_slot_storage{};
	// The effect, its art's path, the neighbours' offsets and the vectors'
	// inserted values, where the original's frame has them, as their
	// addresses are passed on.
	constexpr uint32_t depth = 0x2cc;
	civ3::storage_t<Animation> effect_storage{};
	const Animation effect = civ3::local_view<Animation>(effect_storage);
	civ3::storage_t<char[260]> path_storage{};
	const civ3::Text<260> path = civ3::local_view<char[260]>(path_storage);
	civ3::storage_t<int32_t> offset_a_storage{};
	const civ3::Local<int32_t> offset_a = civ3::local_view<int32_t>(offset_a_storage);
	const civ3::Local<int32_t> offset_b = civ3::local_view<int32_t>(offset_b_storage);
	civ3::storage_t<int32_t> offset_c_storage{};
	const civ3::Local<int32_t> offset_c = civ3::local_view<int32_t>(offset_c_storage);
	civ3::storage_t<int32_t> step_dx_storage{};
	const civ3::Local<int32_t> step_dx = civ3::local_view<int32_t>(step_dx_storage);
	civ3::storage_t<int32_t> step_dy_storage{};
	const civ3::Local<int32_t> step_dy = civ3::local_view<int32_t>(step_dy_storage);
	const civ3::proxy_t<civ3::gaddr<void>> effect_slot = civ3::local_view<civ3::gaddr<void>>(effect_slot_storage);
	civ3::storage_t<civ3::gaddr<void>> unit_slot_storage{};
	const civ3::proxy_t<civ3::gaddr<void>> unit_slot = civ3::local_view<civ3::gaddr<void>>(unit_slot_storage);
	int32_t centre_x = plus(civ3::the_main_screen(c).screen_tile_right(), civ3::the_main_screen(c).screen_tile_left()) / 2;
	const int32_t centre_y =
	    plus(civ3::the_main_screen(c).screen_tile_top(), civ3::the_main_screen(c).screen_tile_bottom()) / 2;
	if ((centre_x & 1) != (centre_y & 1)) {
		if (centre_x & 1) --centre_x;
		if (centre_y & 1) ++centre_x;
	}
	civ3::direct_at<civ3::engine::animation_construct>(c, depth, effect);
	if (!(preferences(c, depth, u) & 0x400)) {
		show(c, depth, x, y);
		reveal(c, depth, u, x, y, offset_a, offset_b);
		direct_at<update_strike_sight>(c, depth, u, x, y);
		running(c, true);
		wait(c, depth, 200);
		running(c, false);
		civ3::direct_at<civ3::engine::animation_destruct>(c, depth, effect);
		return;
	}
	const int32_t direction =
	    direct_at<map::direction>(c, depth, minus(x, u.x()), minus(y, u.y()));
	direct_at<map::neighbor_offset>(c, depth, direction, offset_b.ptr(), offset_a.ptr());
	const Map map = the_map(c);
	const int32_t from_x = direct_at<map::wrap_x>(c, depth, map, plus(x, -2 * offset_b));
	const int32_t from_y = direct_at<map::wrap_y>(c, depth, map, plus(y, -2 * offset_a));
	const int32_t owner = u.owner();
	civ3::direct_at<civ3::units::animation_path>(c, depth, civ3::the_scenario(c),
		u, civ3::player(c, u32(owner)).era(), path.ptr(), owner);
	civ3::direct_at<civ3::engine::unit_art_load_animation>(c, depth, civ3::the_unit_art(c), path.ptr(),
		effect, 0, ~0u, 1, true);
	effect.unknown_184() = 0;
	place(c, depth, effect, pixel(x, 7), pixel(y, 6));
	aim(c, depth, effect, pixel(x, 7), pixel(y, 6));
	effect.direction() = direction;
	Battle::insert(c, depth, civ3::the_animator(c).battle_effects(), effect_slot, effect.ptr());
	show(c, depth, x, y);
	running(c, true);
	run(c, depth);
	running(c, false);
	reveal(c, depth, u, x, y, offset_b, offset_c);
	u.unknown_24e() = 1;
	Battle::insert(c, depth, civ3::the_animator(c).battle_units(), unit_slot, u.ptr());
	civ3::the_animator(c).battle_shown() |= 1;
	const Animation a = u.animation();
	place(c, depth, a, pixel(from_x, 7), pixel(from_y, 6));
	const int32_t old_x = u.x(), old_y = u.y();
	u.x() = from_x;
	u.y() = from_y;
	// Each step's tile, from where the unit is, by the original's inlined
	// wraps; the step's offsets asked anew each time.
	const auto next = [&] {
		direct_at<map::neighbor_offset>(c, depth, direction, step_dx.ptr(), step_dy.ptr());
		return std::pair{direct_at<map::wrap_x>(c, depth, map, plus(u.x(), step_dx)),
		                 direct_at<map::wrap_y>(c, depth, map, plus(u.y(), step_dy))};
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
	direct_at<map::neighbor_offset>(c, depth, direction, step_dx.ptr(), step_dy.ptr());
	direct_at<animate_move>(c, depth, u, x3, y3, direction, a.holds_art() != 0, false);
	u.unknown_24e() = 0;
	// int_copy(end, end, first) copies nothing; the ints' destroy is empty.
	const PointerVector units = civ3::the_animator(c).battle_units();
	units.last() = units.first();
	civ3::the_animator(c).battle_shown() &= ~1u;
	u.y() = old_y;
	u.x() = old_x;
	place(c, depth, a, pixel(old_x, 7), pixel(old_y, 6));
	aim(c, depth, a, pixel(u.x(), 7), pixel(u.y(), 6));
	running(c, true);
	wait(c, depth, 250);
	if (u.owner() == civ3::the_main_screen(c).screen_player().get()) {
		show(c, depth, centre_x, centre_y);
		run(c, depth);
	}
	running(c, false);
	direct_at<update_strike_sight>(c, depth, u, x, y);
	const PointerVector effects = civ3::the_animator(c).battle_effects();
	effects.last() = effects.first();
	civ3::direct_at<civ3::engine::unit_animation_release>(c, depth, civ3::the_unit_art(c),
		effect);
	civ3::direct_at<civ3::engine::animation_destruct>(c, depth, effect);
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
	if (static_cast<uint8_t>(civ3::direct_at<civ3::engine::animation_show_attack_once>(c, depth,
		a))) return;
	const biq::UnitType type = civ3::the_scenario(c).unit_types()[u32(u.type())];
	if (!type.bombard_effects()) return;
	const Map map = the_map(c);
	const int32_t screen = civ3::the_main_screen(c).screen_player().get();
	const auto index = [&] { return (u32(map.width() >> 1) * u32(y) + ((u32(x) & 0xFFFF) >> 1)) & 0xFFFF; };
	uint32_t seen = direct_at<map::tile>(c, depth, map, index()).visible()[0];
	seen |= direct_at<map::tile>(c, depth, map, index()).visible()[1];
	seen |= direct_at<map::tile_at>(c, depth, x, y).visible()[2];
	seen |= direct_at<map::tile_at>(c, depth, x, y).visible_by_recon();
	if (!(seen & (1u << (u32(civ3::player(c, u32(screen)).id()) & 31)))) return;
	const TileEffect at(c, civ3::direct_at<civ3::crt::operator_new>(c, depth, uint32_t{sizeof(TileEffect::Layout)}).as<TileEffect>());
	const TileEffect e = at;
	if (e) civ3::direct_at<civ3::engine::animation_construct>(c, depth, e.animation());
	const auto draw = [&] { return static_cast<int32_t>(civ3::direct_at<civ3::crt::rand>(c, depth)); };
	const int32_t across = draw() % 21, up = draw() % 21, which = draw() % 4;
	e.x() = x;
	e.y() = y;
	e.unknown_194() = 0;
	e.random_start() = 0;
	// The hits' kinds by the third draw, and the misses' on land and water
	// (effect_animation_load's).
	constexpr int32_t hits[4] = {6, 4, 3, 5};
	constexpr int32_t miss = 7, miss_on_water = 8;
	const int32_t kind = hit ? hits[which]
	                     : static_cast<uint8_t>(direct_at<map::tile>(c, depth, map, index()).is_water_at(c, depth))
	                         ? miss_on_water
	                         : miss;
	e.kind() = kind;
	e.next() = nullptr;
	e.prev() = nullptr;
	const Animation effect = e.animation();
	direct_at<animations::load_effect>(c, depth, the_unit_art(c), effect, kind);
	effect.tile_x() = x;
	effect.tile_y() = y;
	const int32_t dx = hit ? 0 : across - 10, dy = hit ? 0x14 : up - 10;
	place(c, depth, effect, pixel(x, 7) + dx, pixel(y, 6) - dy);
	aim(c, depth, effect, pixel(x, 7) + dx, pixel(y, 6) - dy);
	effect.direction() = 5;
	effect.queued_kind() = Animation::death;
	// Linked at the end of the effects' list.
	if (const gaddr<TileEffect> first = civ3::first_tile_effect(c).get()) {
		TileEffect last(c, first);
		while (last.next()) last = *last.next();
		last.next() = at;
		e.prev() = last;
	} else {
		civ3::first_tile_effect(c) = at;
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
	civ3::storage_t<int32_t> offset_c_storage{};
	civ3::storage_t<civ3::gaddr<void>> unit_slot_storage{};
	// The neighbours' offsets and the battle's unit, where the original's
	// frame has them, as their addresses are passed on.
	constexpr uint32_t depth = 0x10;
	civ3::storage_t<int32_t> offset_a_storage{};
	const civ3::Local<int32_t> offset_a = civ3::local_view<int32_t>(offset_a_storage);
	civ3::storage_t<int32_t> offset_b_storage{};
	const civ3::Local<int32_t> offset_b = civ3::local_view<int32_t>(offset_b_storage);
	const civ3::Local<int32_t> offset_c = civ3::local_view<int32_t>(offset_c_storage);
	const civ3::proxy_t<civ3::gaddr<void>> unit_slot = civ3::local_view<civ3::gaddr<void>>(unit_slot_storage);
	int32_t centre_x = plus(civ3::the_main_screen(c).screen_tile_right(), civ3::the_main_screen(c).screen_tile_left()) / 2;
	const int32_t centre_y =
	    plus(civ3::the_main_screen(c).screen_tile_top(), civ3::the_main_screen(c).screen_tile_bottom()) / 2;
	if ((centre_x & 1) != (centre_y & 1)) {
		if (centre_x & 1) --centre_x;
		if (centre_y & 1) ++centre_x;
	}
	const Animation a = u.animation();
	if (!static_cast<uint8_t>(civ3::direct_at<civ3::engine::animation_has_drop>(c, depth,
		a))) {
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
	civ3::the_animator(c).battle_shown() |= 1;
	u.unknown_24e() = 1;
	Battle::insert(c, depth, civ3::the_animator(c).battle_units(), unit_slot, u.ptr());
	running(c, true);
	const int32_t top = civ3::the_main_screen(c).screen_tile_top();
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
		const Animator animator = civ3::the_animator(c);
		animator.shaking() = !animator.shaking();
		a.direction() = 5;
		play(c, depth, u, Animation::death);
		animator.shaking() = !animator.shaking();
		civ3::the_animator(c).map_redraw() = 1;
		civ3::the_animator(c).keep_cursor() = 1;
	}
	wait(c, depth, 250);
	u.x() = old_x;
	u.y() = old_y;
	const PointerVector units = civ3::the_animator(c).battle_units();
	units.last() = units.first();
	u.unknown_24e() = 0;
	civ3::the_animator(c).battle_shown() &= ~1u;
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
	civ3::storage_t<int32_t> offset_a_storage{};
	civ3::storage_t<civ3::gaddr<void>> effect_slot_storage{};
	// The effect, the neighbours' offsets and the vectors' inserted values,
	// where the original's frame has them, as their addresses are passed on.
	constexpr uint32_t depth = 0x1cc;
	civ3::storage_t<Animation> effect_storage{};
	const Animation effect = civ3::local_view<Animation>(effect_storage);
	const civ3::Local<int32_t> offset_a = civ3::local_view<int32_t>(offset_a_storage);
	civ3::storage_t<int32_t> offset_b_storage{};
	const civ3::Local<int32_t> offset_b = civ3::local_view<int32_t>(offset_b_storage);
	civ3::storage_t<int32_t> offset_c_storage{};
	const civ3::Local<int32_t> offset_c = civ3::local_view<int32_t>(offset_c_storage);
	civ3::storage_t<int32_t> step_dx_storage{};
	const civ3::Local<int32_t> step_dx = civ3::local_view<int32_t>(step_dx_storage);
	civ3::storage_t<int32_t> step_dy_storage{};
	const civ3::Local<int32_t> step_dy = civ3::local_view<int32_t>(step_dy_storage);
	const civ3::proxy_t<civ3::gaddr<void>> effect_slot = civ3::local_view<civ3::gaddr<void>>(effect_slot_storage);
	civ3::storage_t<civ3::gaddr<void>> unit_slot_storage{};
	const civ3::proxy_t<civ3::gaddr<void>> unit_slot = civ3::local_view<civ3::gaddr<void>>(unit_slot_storage);
	int32_t centre_x = plus(civ3::the_main_screen(c).screen_tile_right(), civ3::the_main_screen(c).screen_tile_left()) / 2;
	const int32_t centre_y =
	    plus(civ3::the_main_screen(c).screen_tile_top(), civ3::the_main_screen(c).screen_tile_bottom()) / 2;
	if ((centre_x & 1) != (centre_y & 1)) {
		if (centre_x & 1) --centre_x;
		if (centre_y & 1) ++centre_x;
	}
	civ3::direct_at<civ3::engine::animation_construct>(c, depth, effect);
	if (!(preferences(c, depth, u) & 0x400)) {
		show(c, depth, x, y);
		reveal(c, depth, u, x, y, offset_a, offset_b);
		direct_at<update_strike_sight>(c, depth, u, x, y);
		running(c, true);
		wait(c, depth, 200);
		running(c, false);
		civ3::direct_at<civ3::engine::animation_destruct>(c, depth, effect);
		return;
	}
	const int32_t direction =
	    direct_at<map::direction>(c, depth, minus(x, u.x()), minus(y, u.y()));
	direct_at<map::neighbor_offset>(c, depth, direction, offset_a.ptr(), offset_b.ptr());
	const Map map = the_map(c);
	const int32_t from_x = direct_at<map::wrap_x>(c, depth, map, plus(x, -2 * offset_a));
	const int32_t from_y = direct_at<map::wrap_y>(c, depth, map, plus(y, -2 * offset_b));
	civ3::direct_at<civ3::engine::unit_art_load_animation>(c, depth, civ3::the_unit_art(c),
		::source_literals::str_sam_animation.ptr(), effect, 0, ~0u, 1, true);
	Battle::insert(c, depth, civ3::the_animator(c).battle_effects(), effect_slot, effect.ptr());
	place(c, depth, effect, pixel(x, 7), pixel(y, 6));
	aim(c, depth, effect, pixel(x, 7), pixel(y, 6));
	effect.tile_x() = x;
	effect.tile_y() = y;
	effect.direction() = direct_at<map::neighbor_direction>(c, depth, plus(direction, 4));
	show(c, depth, x, y);
	running(c, true);
	run(c, depth);
	running(c, false);
	reveal(c, depth, u, x, y, offset_b, offset_c);
	const Animation a = u.animation();
	place(c, depth, a, pixel(from_x, 7), pixel(from_y, 6));
	u.unknown_24e() = 1;
	Battle::insert(c, depth, civ3::the_animator(c).battle_units(), unit_slot, u.ptr());
	civ3::the_animator(c).battle_shown() |= 1;
	effect.queued_kind() = Animation::death;
	const int32_t old_x = u.x(), old_y = u.y();
	u.x() = from_x;
	u.y() = from_y;
	// Each step's tile, from where the unit is, by the original's inlined
	// wraps; the step's offsets asked anew each time.
	const auto next = [&] {
		direct_at<map::neighbor_offset>(c, depth, direction, step_dx.ptr(), step_dy.ptr());
		return std::pair{direct_at<map::wrap_x>(c, depth, map, plus(u.x(), step_dx)),
		                 direct_at<map::wrap_y>(c, depth, map, plus(u.y(), step_dy))};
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
	const PointerVector units = civ3::the_animator(c).battle_units();
	units.last() = units.first();
	civ3::the_animator(c).battle_shown() &= ~1u;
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
	const PointerVector effects = civ3::the_animator(c).battle_effects();
	effects.last() = effects.first();
	civ3::direct_at<civ3::engine::unit_animation_release>(c, depth, civ3::the_unit_art(c),
		effect);
	civ3::direct_at<civ3::engine::animation_destruct>(c, depth, effect);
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
	civ3::storage_t<civ3::gaddr<void>> unit_slot_storage{};
	civ3::storage_t<int32_t> result_storage{};
	civ3::storage_t<int32_t> result_value{};
	// The neighbours' offsets and the vectors' inserted value, where the
	// original's frame has them, as their addresses are passed on: without
	// the preferences, the dx of the sight's is the interceptor's argument
	// slot, and the inserted value the slot of `won`.
	constexpr uint32_t depth = 0x50;
	civ3::storage_t<int32_t> step_dx_storage{};
	const civ3::Local<int32_t> step_dx = civ3::local_view<int32_t>(step_dx_storage);
	civ3::storage_t<int32_t> step_dy_storage{};
	const civ3::Local<int32_t> step_dy = civ3::local_view<int32_t>(step_dy_storage);
	civ3::storage_t<int32_t> sight_dx_storage{};
	const civ3::Local<int32_t> sight_dx = civ3::local_view<int32_t>(sight_dx_storage);
	civ3::storage_t<int32_t> sight_dy_storage{};
	const civ3::Local<int32_t> sight_dy = civ3::local_view<int32_t>(sight_dy_storage);
	civ3::storage_t<int32_t> start_dx_storage{};
	const civ3::Local<int32_t> start_dx = civ3::local_view<int32_t>(start_dx_storage);
	const civ3::Local<int32_t> start_dy = civ3::local_view<int32_t>(sight_dx_storage);
	const civ3::proxy_t<civ3::gaddr<void>> unit_slot = civ3::local_view<civ3::gaddr<void>>(unit_slot_storage);
	int32_t centre_x = plus(civ3::the_main_screen(c).screen_tile_right(), civ3::the_main_screen(c).screen_tile_left()) / 2;
	const int32_t centre_y =
	    plus(civ3::the_main_screen(c).screen_tile_top(), civ3::the_main_screen(c).screen_tile_bottom()) / 2;
	if ((centre_x & 1) != (centre_y & 1)) {
		if (centre_x & 1) --centre_x;
		if (centre_y & 1) ++centre_x;
	}
	if (!(preferences(c, depth, u) & 0x400)) {
		show(c, depth, x, y);
		reveal(c, depth, u, x, y, civ3::local_view<int32_t>(result_storage), civ3::local_view<int32_t>(result_value));
		direct_at<update_strike_sight>(c, depth, u, x, y);
		running(c, true);
		if (multiplayer(c, depth)) civ3::direct_at<civ3::ui::animator_wait>(c, depth,
			civ3::the_animator(c), 200, 0);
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
	    direct_at<map::direction>(c, depth, minus(x, u.x()), minus(y, u.y()));
	direct_at<map::neighbor_offset>(c, depth, mine.direction, start_dx.ptr(), start_dy.ptr());
	mine.x = direct_at<map::wrap_x>(c, depth, map, plus(x, -2 * start_dx));
	mine.y = direct_at<map::wrap_y>(c, depth, map, plus(y, -2 * start_dy));
	theirs.direction = mine.direction - 2 < 1 ? mine.direction + 6 : mine.direction - 2;
	direct_at<map::neighbor_offset>(c, depth, theirs.direction, step_dx.ptr(), step_dy.ptr());
	theirs.x = direct_at<map::wrap_x>(c, depth, map, plus(x, -2 * step_dx));
	theirs.y = direct_at<map::wrap_y>(c, depth, map, plus(y, -2 * step_dy));
	civ3::direct_at<civ3::ui::main_screen_show_tile>(c, depth, civ3::the_main_screen(c), x, y);
	running(c, true);
	run(c, depth);
	running(c, false);
	reveal(c, depth, u, x, y, sight_dx, sight_dy);
	// The art of the first flier along a north-south line, faster by 10.
	const auto north_south = [](int32_t d) { return d == 8 || d == 4; };
	const auto quicken = [&](int32_t by) {
		const Unit flier = north_south(theirs.direction) ? interceptor : north_south(mine.direction) ? u : Unit(c, 0);
		if (flier && flier.animation().holds_art()) UnitTypeArt(c, flier.animation().info().get().as<UnitTypeArt>()).fast_speed() += by;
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
	Battle::insert(c, depth, civ3::the_animator(c).battle_units(), unit_slot, winner.ptr());
	Battle::insert(c, depth, civ3::the_animator(c).battle_units(), unit_slot, loser.ptr());
	winner.animation().unknown_184() = 0;
	direct_at<ui::animator_collect_units>(c, depth, civ3::the_animator(c));
	civ3::the_animator(c).battle_shown() |= 1;
	const int32_t loser_x = loser.x(), winner_x = winner.x(), winner_y = winner.y(), loser_y = loser.y();
	winner.y() = ahead.y;
	winner.x() = ahead.x;
	loser.x() = behind.x;
	loser.y() = behind.y;
	// A way's next tile, by the original's inlined wraps.
	const auto step = [&](const Flight& f) {
		direct_at<map::neighbor_offset>(c, depth, f.direction, step_dx.ptr(), step_dy.ptr());
		return std::pair{direct_at<map::wrap_x>(c, depth, map, plus(f.x, step_dx)),
		                 direct_at<map::wrap_y>(c, depth, map, plus(f.y, step_dy))};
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
		direct_at<map::neighbor_offset>(c, depth, ahead.direction, step_dx.ptr(), step_dy.ptr());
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
	const PointerVector units = civ3::the_animator(c).battle_units();
	units.last() = units.first();
	civ3::the_animator(c).battle_shown() &= ~1u;
	quicken(-10);
	running(c, true);
	direct_at<ui::animator_collect_units>(c, depth, civ3::the_animator(c));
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
