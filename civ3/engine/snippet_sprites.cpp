// The three sprites used by text controls have independent atexit guards.
#include "platform/lifetime.h"
#include "civ3/crt/host.h"
#include "civ3/engine/native/snippet_sprites.h"
#include "civ3/engine/native/sprites.h"
#include "civ3/guest/override.h"

namespace {
CIV3_GLOBAL(text_sprites, text_sprites, civ3::embed<civ3::Sprite>[3]);
CIV3_GLOBAL(destructed_sprites, text_sprite_destructed, uint8_t);

civ3::Sprite construct(uint32_t index) {
	return civ3::engine::sprite_construct(text_sprites()[index]);
}

void destroy(uint32_t index, uint8_t bit) {
	const uint8_t old = destructed_sprites();
	if (old & bit) return;
	destructed_sprites() = old | bit;
	const civ3::Sprite sprite = text_sprites()[index];
	sprite.vtable() = CIV3_VTABLE(sprite_vtable);
	civ3::engine::sprite_release(sprite);
}
}
uint32_t civ3::engine::text_sprite_first_initialize() {
	construct(0);
	return platform::lifetime::on_exit(&civ3::engine::text_sprite_first_destroy);
}
civ3::Sprite civ3::engine::text_sprite_first_construct() { return construct(0); }
uint32_t civ3::engine::text_sprite_first_register() {
	return platform::lifetime::on_exit(&civ3::engine::text_sprite_first_destroy);
}
void civ3::engine::text_sprite_first_destroy() { destroy(0, 1); }
uint32_t civ3::engine::text_sprite_third_initialize() {
	construct(2);
	return platform::lifetime::on_exit(&civ3::engine::text_sprite_third_destroy);
}
civ3::Sprite civ3::engine::text_sprite_third_construct() { return construct(2); }
uint32_t civ3::engine::text_sprite_third_register() {
	return platform::lifetime::on_exit(&civ3::engine::text_sprite_third_destroy);
}
void civ3::engine::text_sprite_third_destroy() { destroy(2, 2); }
uint32_t civ3::engine::text_sprite_second_initialize() {
	construct(1);
	return platform::lifetime::on_exit(&civ3::engine::text_sprite_second_destroy);
}
civ3::Sprite civ3::engine::text_sprite_second_construct() { return construct(1); }
uint32_t civ3::engine::text_sprite_second_register() {
	return platform::lifetime::on_exit(&civ3::engine::text_sprite_second_destroy);
}
void civ3::engine::text_sprite_second_destroy() { destroy(1, 4); }
