// A tile's animated effect, its start and stop (the volcano's smoke and
// lava: civ3/game/world_turn.cpp), and the lava's list of tiles.
#include "civ3/crt/runtime.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/map.h"
#include "civ3/game/tile.h"
#include "civ3/game/tile_effect.h"
#include "civ3/guest/override.h"

CIV3_HAND_WRITTEN(operator_new);

CIV3_HAND_WRITTEN(animator_remove_animation);
CIV3_HAND_WRITTEN(animation_construct);
CIV3_HAND_WRITTEN(animation_set_position);
CIV3_HAND_WRITTEN(animation_set_target);
CIV3_HAND_WRITTEN(unit_type_art_frame_count);
CIV3_HAND_WRITTEN(effect_animation_load);
CIV3_HAND_WRITTEN(lava_out_of_range);
CIV3_HAND_WRITTEN(method_set_dword_at_8);
CIV3_HAND_WRITTEN(rand);

namespace {

using civ3::Animation;
using civ3::Tile;
using civ3::TileEffect;
using rc::Cpu;
namespace globals = civ3::globals;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

// The kind of animation of a random start, whose frames it draws from.
constexpr uint32_t random_start_kind = 3;
// The direction the effect's animation faces.
constexpr int32_t effect_direction = 5;

void remove(Cpu& c, uint32_t depth, const Tile& t) {
	if (const uint32_t effect = t.effect())
		civ3::method_at(c, depth, civ3_animator_remove_animation, globals::animator, {effect, 1});
	t.effect() = 0;
}

} // namespace

namespace civ3::tile {

// The original keeps the new object in a local at 0x10 below the entry esp
// (its exception frame's), which nothing reads after.
void start_effect(rc::Cpu& c, Tile t, int32_t kind, int32_t x, int32_t y, uint8_t random_start, int32_t) {
	constexpr uint32_t depth = 0x1c, deeper = 0x20;
	remove(c, depth, t);
	const uint32_t at = call_at(c, depth, civ3_operator_new, {uint32_t{sizeof(TileEffect::Layout)}});
	rc::wr32(c.mem, c.esp - 0x10, at);
	if (at) method_at(c, depth, civ3_animation_construct, at + uint32_t{offsetof(TileEffect::Layout, animation)});
	t.effect() = at;
	const TileEffect e(c.mem, at);
	e.x() = x;
	e.y() = y;
	e.unknown_194() = 0;
	e.random_start() = random_start;
	e.kind() = kind;
	e.next() = 0;
	e.prev() = 0;
	const Animation a = e.animation();
	method_at(c, deeper, civ3_effect_animation_load, globals::unit_art, {a.addr, u32(kind)});
	a.tile_y() = y;
	a.tile_x() = x;
	// x * 64 and y * 32, each halved toward zero from twice that.
	const auto halved = [](int32_t v) { return static_cast<int32_t>(u32(v) - u32(v >> 31)) >> 1; };
	const int32_t px = halved(static_cast<int32_t>(u32(x) << 7)), py = halved(static_cast<int32_t>(u32(y) << 6));
	method_at(c, deeper, civ3_animation_set_position, a.addr, {u32(px), u32(py)});
	method_at(c, deeper, civ3_animation_set_target, a.addr, {u32(px), u32(py)});
	a.direction() = effect_direction;
	if (random_start) {
		a.kind() = static_cast<int32_t>(random_start_kind);
		const auto frames = static_cast<int32_t>(method_at(c, depth, civ3_unit_type_art_frame_count, a.info().get(), {random_start_kind}));
		const auto r = static_cast<int32_t>(call_at(c, depth, civ3_rand));
		if (frames == 0) divide_error(c, "tile_start_effect");
		a.frame() = r % frames;
		method_at(c, depth, civ3_method_set_dword_at_8, a.addr + uint32_t{offsetof(Animation::Layout, summary_vtable)}, {0});
	}
	// Linked at the end of the effects' list.
	uint32_t last = rc::rd32(c.mem, globals::tile_effects);
	if (!last) {
		rc::wr32(c.mem, globals::tile_effects, at);
		return;
	}
	while (const uint32_t next = TileEffect(c.mem, last).next()) last = next;
	TileEffect(c.mem, last).next() = at;
	e.prev() = last;
}

void stop_effect(rc::Cpu& c, Tile t) { remove(c, 0x4, t); }

bool is_volcano(rc::Cpu& c, Tile t) { return t.call_virtual(c, Tile::terrain_type_slot) == Tile::volcano; }

void volcano_offset(rc::Cpu& c, Tile t, gaddr<int32_t> x, gaddr<int32_t>) {
	// The effects' arts of the volcano's smoke and lava (effect_animation_load's kinds).
	constexpr int32_t smoke = 9, lava = 10;
	const uint32_t effect = t.effect();
	if (!effect) return;
	const int32_t kind = TileEffect(c, effect).kind();
	if (kind != smoke && kind != lava) return;
	if (t.call_virtual(c, Tile::terrain_type_slot) != Tile::volcano) return;
	const int32_t shake = static_cast<int32_t>(rc::rd32(c.mem, globals::volcano_shake + 4 * u32(t.shake())));
	rc::wr32(c.mem, x.addr, rc::rd32(c.mem, x.addr) + u32(shake));
}

} // namespace civ3::tile

// The lava's list of (x, y) pairs (globals::lava, a std::vector): its i-th
// pair, by the vector's checked subscript, whose failure throws the range
// error (lava_out_of_range, the list's copy of vector_out_of_range).
CIV3_THISCALL(lava_at, 1) {
	const civ3::biq::IntVector v(c, c.ecx);
	const uint32_t i = A(0);
	const uint32_t first = v.first().get();
	if (!first || static_cast<uint32_t>(static_cast<int32_t>(v.last().get() - first) >> 3) <= i)
		civ3::method_at(c, 8, civ3_lava_out_of_range, v.addr);
	return v.first().get() + i * 8;
}

CIV3_ADAPTER(tile_start_effect, civ3::tile::start_effect);
CIV3_ADAPTER(tile_stop_effect, civ3::tile::stop_effect);
CIV3_ADAPTER(tile_is_volcano, civ3::tile::is_volcano);
CIV3_ADAPTER(volcano_offset, civ3::tile::volcano_offset);
