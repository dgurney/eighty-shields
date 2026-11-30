// The engine's three static check box sprites (check_box_images points to
// them until the front end cuts its own),
// cut from jackal.pcx at start-up (0x0061f230) and released at shutdown
// (0x0061f330), each with its CRT startup initializer, constructor, atexit
// registration and guarded exit destructor.
#include "platform/lifetime.h"
#include "civ3/engine/state.h"
#include "civ3/crt/host.h"
#include "civ3/engine/sprites.h"
#include "civ3/engine/flc.h"
#include "civ3/guest/override.h"

namespace {
CIV3_GLOBAL(destructed_sprites, engine_check_box_sprite_destructed, uint8_t);
civ3::Sprite* construct(uint32_t index) {
	return civ3::engine::sprite_construct(&civ3::engine::engine_check_box_sprites()[static_cast<int32_t>(index)]);
}
uint32_t destroy(uint32_t index, uint8_t bit) {
	const uint8_t old = destructed_sprites();
	if (old & bit) return 0;
	destructed_sprites() = old | bit;
	civ3::Sprite* sprite = &civ3::engine::engine_check_box_sprites()[static_cast<int32_t>(index)];
	sprite->vtable = CIV3_VTABLE(sprite_vtable);
	return (civ3::engine::sprite_release(sprite), 0u);
}
}
uint32_t civ3::engine::engine_check_box_sprite_first_initialize() {
	construct(0);
	return platform::lifetime::on_exit(&civ3::engine::engine_check_box_sprite_first_destroy);
}
civ3::Sprite* civ3::engine::engine_check_box_sprite_first_construct() { return construct(0); }
uint32_t civ3::engine::engine_check_box_sprite_first_register() {
	return platform::lifetime::on_exit(&civ3::engine::engine_check_box_sprite_first_destroy);
}
uint32_t civ3::engine::engine_check_box_sprite_first_destroy() { return destroy(0, 1); }
uint32_t civ3::engine::engine_check_box_sprite_second_initialize() {
	construct(1);
	return platform::lifetime::on_exit(&civ3::engine::engine_check_box_sprite_second_destroy);
}
civ3::Sprite* civ3::engine::engine_check_box_sprite_second_construct() { return construct(1); }
uint32_t civ3::engine::engine_check_box_sprite_second_register() {
	return platform::lifetime::on_exit(&civ3::engine::engine_check_box_sprite_second_destroy);
}
uint32_t civ3::engine::engine_check_box_sprite_second_destroy() { return destroy(1, 2); }
uint32_t civ3::engine::engine_check_box_sprite_third_initialize() {
	construct(2);
	return platform::lifetime::on_exit(&civ3::engine::engine_check_box_sprite_third_destroy);
}
civ3::Sprite* civ3::engine::engine_check_box_sprite_third_construct() { return construct(2); }
uint32_t civ3::engine::engine_check_box_sprite_third_register() {
	return platform::lifetime::on_exit(&civ3::engine::engine_check_box_sprite_third_destroy);
}
uint32_t civ3::engine::engine_check_box_sprite_third_destroy() { return destroy(2, 4); }
