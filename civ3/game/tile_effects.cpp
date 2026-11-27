// A tile's animated effect, its start and stop (the volcano's smoke and
// lava: civ3/game/world_turn.cpp), and the lava's list of tiles.
#include "civ3/engine/native/animation.h"
#include "civ3/engine/native/animation_ends.h"
#include "civ3/engine/unit_art.h"
#include "civ3/guest/bytes.h"
#include "civ3/game/native/tile_effects.h"
#include "civ3/engine/animation.h"
#include "civ3/game/native/int_vector.h"
#include "civ3/ui/animator.h"
#include "civ3/crt/runtime.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/map.h"
#include "civ3/game/tile.h"
#include "civ3/game/tile_effect.h"
#include "civ3/guest/override.h"

namespace {

using civ3::Animation;
using civ3::Tile;
using civ3::TileEffect;
CIV3_GLOBAL(effect_list, tile_effects, civ3::gaddr<TileEffect>);
CIV3_LITERAL(volcano_shake, int32_t[16], {0, 0, -11, 11, -15, 16, 6, -12, 6, 11, 0, 2, 16, 22, 11, 8});

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

// The kind of animation of a random start, whose frames it draws from.
constexpr uint32_t random_start_kind = 3;
// The direction the effect's animation faces.
constexpr int32_t effect_direction = 5;

void remove(const Tile& t) {
	if (const civ3::TileEffect effect = *t.effect())
		civ3::ui::animator_remove_animation(civ3::the_animator(), effect, 1);
	t.effect() = nullptr;
}

} // namespace

namespace civ3::tile {

// The original keeps the new object in a local at 0x10 below the entry esp
// (its exception frame's), which nothing reads after.
void start_effect(Tile t, int32_t kind, int32_t x, int32_t y, uint8_t random_start, int32_t) {
	remove(t);
	const TileEffect at(civ3::crt::operator_new(uint32_t{sizeof(TileEffect::Layout)}).as<TileEffect>());
	const TileEffect e = at;
	if (e) engine::animation_construct(e.animation());
	t.effect() = at;
	e.x() = x;
	e.y() = y;
	e.unknown_194() = 0;
	e.random_start() = random_start;
	e.kind() = kind;
	e.next() = nullptr;
	e.prev() = nullptr;
	const Animation a = e.animation();
	civ3::animations::load_effect(the_unit_art(), a, kind);
	a.tile_y() = y;
	a.tile_x() = x;
	// x * 64 and y * 32, each halved toward zero from twice that.
	const auto halved = [](int32_t v) { return static_cast<int32_t>(u32(v) - u32(v >> 31)) >> 1; };
	const int32_t px = halved(static_cast<int32_t>(u32(x) << 7)), py = halved(static_cast<int32_t>(u32(y) << 6));
	engine::animation_set_position(a, px, py);
	civ3::animations::set_target(a, px, py);
	a.direction() = effect_direction;
	if (random_start) {
		a.kind() = static_cast<int32_t>(random_start_kind);
		const auto frames = civ3::animations::art_frame_count(a.info().get().as<civ3::UnitTypeArt>(), static_cast<int32_t>(random_start_kind));
		const auto r = static_cast<int32_t>(civ3::crt::rand());
		if (frames == 0) divide_error("tile_start_effect");
		a.frame() = r % frames;
		// The folded setter at 0x00403cc0 clears the next animation kind.
		a.queued_kind() = 0;
	}
	// Linked at the end of the effects' list.
	TileEffect last{effect_list().get()};
	if (!last) {
		effect_list() = e;
		return;
	}
	while (last.next()) last = *last.next();
	last.next() = at;
	e.prev() = last;
}

void stop_effect(Tile t) { remove(t); }

bool is_volcano(Tile t) { return static_cast<uint32_t>(t.terrain_type()) == Tile::volcano; }

void volcano_offset(Tile t, gaddr<int32_t> x, gaddr<int32_t>) {
	// The effects' arts of the volcano's smoke and lava (effect_animation_load's kinds).
	constexpr int32_t smoke = 9, lava = 10;
	const TileEffect effect = *t.effect();
	if (!effect) return;
	const int32_t kind = effect.kind();
	if (kind != smoke && kind != lava) return;
	if (static_cast<uint32_t>(t.terrain_type()) != Tile::volcano) return;
	const int32_t shake = elements(volcano_shake.ptr())[u32(t.shake())];
	civ3::deref(x) = civ3::deref(x).get() + u32(shake);
}

} // namespace civ3::tile

// The lava's list of (x, y) pairs (globals::lava, a std::vector): its i-th
// pair, by the vector's checked subscript, whose failure throws the range
// error (lava_out_of_range, the list's copy of vector_out_of_range).
civ3::gaddr<int32_t> civ3::game::lava_at(const civ3::biq::IntVector v, const uint32_t i) {
	// Pairs of ints: the count is the ints' halved, as the original's shift
	// of the bytes by 3.
	const civ3::gaddr<int32_t> first = v.first().get();
	if (!first || static_cast<uint32_t>(v.last().get().elements_since(first) >> 1) <= i)
		civ3::game::lava_out_of_range(v.ptr());
	return v.first().get().plus(static_cast<int32_t>(i * 2));
}
