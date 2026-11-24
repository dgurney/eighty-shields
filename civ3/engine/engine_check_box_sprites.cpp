// The engine's three static check box sprites (check_box_images points to
// them until the front end cuts its own),
// cut from jackal.pcx at start-up (0x0061f230) and released at shutdown
// (0x0061f330), each with its CRT startup initializer, constructor, atexit
// registration and guarded exit destructor.
#include "civ3/crt/host.h"
#include "civ3/engine/native/engine_check_box_sprites.h"
#include "civ3/engine/native/sprites.h"
#include "civ3/engine/flc.h"
#include "civ3/guest/override.h"

CIV3_HAND_WRITTEN(sprite_construct);
CIV3_HAND_WRITTEN(sprite_release);

namespace {
CIV3_GLOBAL(destructed_sprites, engine_check_box_sprite_destructed, uint8_t);
uint32_t construct(rc::Cpu& c, uint32_t index) {
	return civ3::direct<civ3::engine::sprite_construct>(c,
		civ3::engine::engine_check_box_sprites(c)[index]).addr;
}
uint32_t destroy(rc::Cpu& c, uint32_t index, uint8_t bit) {
	const uint8_t old = destructed_sprites(c);
	if (old & bit) return 0;
	destructed_sprites(c) = old | bit;
	const civ3::Sprite sprite = civ3::engine::engine_check_box_sprites(c)[index];
	sprite.vtable() = CIV3_VTABLE(sprite_vtable);
	return (civ3::direct<civ3::engine::sprite_release>(c, civ3::Sprite(c, sprite.addr)), civ3::previous_result(c));
}
}
uint32_t civ3::engine::engine_check_box_sprite_first_initialize(rc::Cpu& c) {
	construct(c, 0);
	return civ3::direct<civ3::crt::atexit>(c, civ3::Code<void()>(civ3::code_of<&civ3::engine::engine_check_box_sprite_first_destroy>().addr));
}
CIV3_ADAPTER(engine_check_box_sprite_first_initialize, civ3::engine::engine_check_box_sprite_first_initialize);
uint32_t civ3::engine::engine_check_box_sprite_first_construct(rc::Cpu& c) { return construct(c, 0); }
CIV3_ADAPTER(engine_check_box_sprite_first_construct, civ3::engine::engine_check_box_sprite_first_construct);
uint32_t civ3::engine::engine_check_box_sprite_first_register(rc::Cpu& c) {
	return civ3::direct<civ3::crt::atexit>(c, civ3::Code<void()>(civ3::code_of<&civ3::engine::engine_check_box_sprite_first_destroy>().addr));
}
CIV3_ADAPTER(engine_check_box_sprite_first_register, civ3::engine::engine_check_box_sprite_first_register);
uint32_t civ3::engine::engine_check_box_sprite_first_destroy(rc::Cpu& c) { return destroy(c, 0, 1); }
CIV3_ADAPTER(engine_check_box_sprite_first_destroy, civ3::engine::engine_check_box_sprite_first_destroy);
uint32_t civ3::engine::engine_check_box_sprite_second_initialize(rc::Cpu& c) {
	construct(c, 1);
	return civ3::direct<civ3::crt::atexit>(c, civ3::Code<void()>(civ3::code_of<&civ3::engine::engine_check_box_sprite_second_destroy>().addr));
}
CIV3_ADAPTER(engine_check_box_sprite_second_initialize, civ3::engine::engine_check_box_sprite_second_initialize);
uint32_t civ3::engine::engine_check_box_sprite_second_construct(rc::Cpu& c) { return construct(c, 1); }
CIV3_ADAPTER(engine_check_box_sprite_second_construct, civ3::engine::engine_check_box_sprite_second_construct);
uint32_t civ3::engine::engine_check_box_sprite_second_register(rc::Cpu& c) {
	return civ3::direct<civ3::crt::atexit>(c, civ3::Code<void()>(civ3::code_of<&civ3::engine::engine_check_box_sprite_second_destroy>().addr));
}
CIV3_ADAPTER(engine_check_box_sprite_second_register, civ3::engine::engine_check_box_sprite_second_register);
uint32_t civ3::engine::engine_check_box_sprite_second_destroy(rc::Cpu& c) { return destroy(c, 1, 2); }
CIV3_ADAPTER(engine_check_box_sprite_second_destroy, civ3::engine::engine_check_box_sprite_second_destroy);
uint32_t civ3::engine::engine_check_box_sprite_third_initialize(rc::Cpu& c) {
	construct(c, 2);
	return civ3::direct<civ3::crt::atexit>(c, civ3::Code<void()>(civ3::code_of<&civ3::engine::engine_check_box_sprite_third_destroy>().addr));
}
CIV3_ADAPTER(engine_check_box_sprite_third_initialize, civ3::engine::engine_check_box_sprite_third_initialize);
uint32_t civ3::engine::engine_check_box_sprite_third_construct(rc::Cpu& c) { return construct(c, 2); }
CIV3_ADAPTER(engine_check_box_sprite_third_construct, civ3::engine::engine_check_box_sprite_third_construct);
uint32_t civ3::engine::engine_check_box_sprite_third_register(rc::Cpu& c) {
	return civ3::direct<civ3::crt::atexit>(c, civ3::Code<void()>(civ3::code_of<&civ3::engine::engine_check_box_sprite_third_destroy>().addr));
}
CIV3_ADAPTER(engine_check_box_sprite_third_register, civ3::engine::engine_check_box_sprite_third_register);
uint32_t civ3::engine::engine_check_box_sprite_third_destroy(rc::Cpu& c) { return destroy(c, 2, 4); }
CIV3_ADAPTER(engine_check_box_sprite_third_destroy, civ3::engine::engine_check_box_sprite_third_destroy);
