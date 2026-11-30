#pragma once

#include <bit>

#include "civ3/engine/flc.h"
#include "civ3/game/replay.h"
#include "civ3/guest/native.h"
#include "civ3/guest/view.h"
#include "civ3/engine/animation.h"
#include "civ3/game/unit.h"

// Global unit art manager (0x0073da40): player palettes, animation step timing, and
// loaded unit type arts (freed after ten refreshes with zero active animation users).
namespace civ3 {
struct PointerVector;

struct UnitArt {
	// Its vtable (0x0066550c), whose one slot nothing calls.
	virtual Vtable class_vtable() const;
	Vtable vtable() const { return class_vtable(); }
	Palette* palettes[32];       // 0x04, by colour scheme, which unit_art_load_palettes makes
	Float<float> step;                 // 0x84, the seconds of the last step (UnitArt::step_animations), at most 0.5
	Float<float> default_step;         // 0x88, 0.033, for a longer one [guess: a frame's time, a 30th of a second]
	uint8_t released_allocator;        // 0x8c, an empty class's byte (std::list's allocator), which nothing reads
	uint8_t pad8c[3];
	ListNode* released;          // 0x90, the list's head: the arts no animation holds
	uint32_t released_count;           // 0x94
	uint8_t loaded_allocator;          // 0x98
	uint8_t pad98[3];
	ListNode* loaded;            // 0x9c, the arts loaded, which it owns
	uint32_t loaded_count;             // 0xa0
	CIV3_FIELDS(vtable, palettes, step, default_step, released_allocator, released, released_count, loaded_allocator,
	            loaded, loaded_count)
	uint32_t step_bits() const { return std::bit_cast<uint32_t>(step.stored); }
	void set_step_bits(uint32_t bits) { step.stored = std::bit_cast<float>(bits); }
	uint32_t default_step_bits() const { return std::bit_cast<uint32_t>(default_step.stored); }

	// The units' art's load (UnitArt::load_animation) of an effect's animation
	// of `kind` into `animation` (0x004069e0), a city's or a tile's effect's:
	// 1 disorder, 2 fireworks, 3 to 6 the hits, 7 a miss, 8 a miss on water,
	// 9 smoulder, 10 an eruption, 11 plague; nothing for another, which
	// returns kind - 1.
	uint32_t load_effect(Animation* animation, int32_t kind);

	void release_animation(Animation* animation);
	void load_animation(const char* path, Animation* animation, int32_t player, uint32_t flags, uint32_t unused, bool sounds);
	uint32_t set_worker_animation(Unit* unit, uint32_t job);
	void clear_worker_animation(Unit* unit);
	void destruct();
	UnitArt* scalar_deleting_destructor(uint32_t flags);
	void refresh();
	void refresh_unit(civ3::Unit* u);
	void step_animations(uint32_t seconds_bits, Unit** list, int32_t count, PointerVector* animations);
};

struct Animation;
struct Unit;

namespace engine {
void unit_art_destroy();

void units_set_animations();

} // namespace engine
} // namespace civ3


namespace civ3::engine {

civ3::AnimationInfo* animation_info_construct(civ3::AnimationInfo* info);
UnitTypeArt* unit_type_art_construct(UnitTypeArt* art);
civ3::UnitArt* unit_art_construct(civ3::UnitArt* art);
uint32_t unit_art_release_lists();
uint32_t unit_art_free_shades();
void player_fortify_unit_animations(int32_t player);
void player_reset_unit_animations(int32_t player);

} // namespace civ3::engine
