// The engine's three static check box sprites (check_box_images points to
// them until the front end cuts its own),
// cut from jackal.pcx at start-up (0x0061f230) and released at shutdown
// (0x0061f330), each with its CRT startup initializer, constructor, atexit
// registration and guarded exit destructor (docs/re/engine-text.md, "Static
// text sprites").
#include "civ3/engine/flc.h"
#include "civ3/override.h"

CIV3_HAND_WRITTEN(atexit);
CIV3_HAND_WRITTEN(sprite_construct);
CIV3_HAND_WRITTEN(sprite_release);

namespace {
uint32_t construct(rc::Cpu& c, uint32_t index) {
	return civ3::call_method(c, civ3_sprite_construct,
	                         civ3::globals::engine_check_box_sprites + index * civ3::Sprite::size);
}
uint32_t destroy(rc::Cpu& c, uint32_t index, uint8_t bit) {
	const uint32_t flags = civ3::globals::engine_check_box_sprite_destructed;
	const uint8_t old = rc::rd8(c.mem, flags);
	if (old & bit) return 0;
	rc::wr8(c.mem, flags, old | bit);
	const civ3::Sprite sprite(c, civ3::globals::engine_check_box_sprites + index * civ3::Sprite::size);
	sprite.vtable() = civ3::globals::sprite_vtable;
	return civ3::call_method(c, civ3_sprite_release, sprite.addr);
}
}
CIV3_CDECL(engine_check_box_sprite_first_initialize) {
	construct(c, 0);
	return civ3::call(c, civ3_atexit, {civ3::entries::engine_check_box_sprite_first_destroy});
}
CIV3_CDECL(engine_check_box_sprite_first_construct) { return construct(c, 0); }
CIV3_CDECL(engine_check_box_sprite_first_register) {
	return civ3::call(c, civ3_atexit, {civ3::entries::engine_check_box_sprite_first_destroy});
}
CIV3_CDECL(engine_check_box_sprite_first_destroy) { return destroy(c, 0, 1); }
CIV3_CDECL(engine_check_box_sprite_second_initialize) {
	construct(c, 1);
	return civ3::call(c, civ3_atexit, {civ3::entries::engine_check_box_sprite_second_destroy});
}
CIV3_CDECL(engine_check_box_sprite_second_construct) { return construct(c, 1); }
CIV3_CDECL(engine_check_box_sprite_second_register) {
	return civ3::call(c, civ3_atexit, {civ3::entries::engine_check_box_sprite_second_destroy});
}
CIV3_CDECL(engine_check_box_sprite_second_destroy) { return destroy(c, 1, 2); }
CIV3_CDECL(engine_check_box_sprite_third_initialize) {
	construct(c, 2);
	return civ3::call(c, civ3_atexit, {civ3::entries::engine_check_box_sprite_third_destroy});
}
CIV3_CDECL(engine_check_box_sprite_third_construct) { return construct(c, 2); }
CIV3_CDECL(engine_check_box_sprite_third_register) {
	return civ3::call(c, civ3_atexit, {civ3::entries::engine_check_box_sprite_third_destroy});
}
CIV3_CDECL(engine_check_box_sprite_third_destroy) { return destroy(c, 2, 4); }
