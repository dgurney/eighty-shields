// The animations' small methods that a city's animation uses
// (civ3/include/civ3/engine/animation.h).

#include "civ3/engine/animation.h"
#include "civ3/override.h"

CIV3_RECOMPILED(unit_art_load_animation);

namespace civ3::animations {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

} // namespace

void set_target(rc::Cpu&, Animation self, int32_t x, int32_t y) {
	self.to_x() = static_cast<int32_t>(u32(x) + 0x40);
	self.to_y() = static_cast<int32_t>(u32(y) + 0x20);
}

int32_t info_frame_count(rc::Cpu& c, uint32_t info, int32_t kind) {
	return static_cast<int32_t>(rc::rd32(c.mem, rc::rd32(c.mem, info + 0x1e8) + u32(kind) * 4));
}

uint32_t load_effect(rc::Cpu& c, uint32_t art, Animation animation, int32_t kind) {
	static constexpr uint32_t paths[] = {
		globals::str_animation_disorder,   globals::str_animation_fireworks, globals::str_animation_hit,
		globals::str_animation_hit2,       globals::str_animation_hit3,      globals::str_animation_hit5,
		globals::str_animation_miss,       globals::str_animation_water_miss, globals::str_animation_smolder,
		globals::str_animation_eruption,   globals::str_animation_plague,
	};
	const uint32_t k = u32(kind) - 1;
	if (k >= std::size(paths)) return k;
	return call_method(c, civ3_unit_art_load_animation, art, {paths[k], animation.addr, 0, 0xffffffffu, 1, 1});
}

} // namespace civ3::animations

CIV3_ADAPTER(animation_set_target, civ3::animations::set_target);
CIV3_ADAPTER(animation_info_frame_count, civ3::animations::info_frame_count);
CIV3_ADAPTER(effect_animation_load, civ3::animations::load_effect);
