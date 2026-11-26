// The three sprites used by text controls have independent atexit guards.
#include "civ3/crt/host.h"
#include "civ3/engine/native/snippet_sprites.h"
#include "civ3/engine/native/sprites.h"
#include "civ3/guest/override.h"

namespace {
CIV3_GLOBAL(text_sprites, text_sprites, civ3::embed<civ3::Sprite>[3]);
CIV3_GLOBAL(destructed_sprites, text_sprite_destructed, uint8_t);

civ3::Sprite construct(rc::Cpu& c, uint32_t index) {
	return civ3::direct<civ3::engine::sprite_construct>(c, text_sprites(c)[index]);
}

void destroy(rc::Cpu& c, uint32_t index, uint8_t bit) {
	const uint8_t old = destructed_sprites(c);
	if (old & bit) return;
	destructed_sprites(c) = old | bit;
	const civ3::Sprite sprite = text_sprites(c)[index];
	sprite.vtable() = CIV3_VTABLE(sprite_vtable);
	civ3::direct<civ3::engine::sprite_release>(c, sprite);
}
}
uint32_t civ3::engine::text_sprite_first_initialize(rc::Cpu& c) {
	construct(c, 0);
	return civ3::direct<civ3::crt::atexit>(c, civ3::code_of<&civ3::engine::text_sprite_first_destroy>());
}
CIV3_ADAPTER(text_sprite_first_initialize, civ3::engine::text_sprite_first_initialize);
civ3::Sprite civ3::engine::text_sprite_first_construct(rc::Cpu& c) { return construct(c, 0); }
CIV3_ADAPTER(text_sprite_first_construct, civ3::engine::text_sprite_first_construct);
uint32_t civ3::engine::text_sprite_first_register(rc::Cpu& c) {
	return civ3::direct<civ3::crt::atexit>(c, civ3::code_of<&civ3::engine::text_sprite_first_destroy>());
}
CIV3_ADAPTER(text_sprite_first_register, civ3::engine::text_sprite_first_register);
void civ3::engine::text_sprite_first_destroy(rc::Cpu& c) { destroy(c, 0, 1); }
CIV3_ADAPTER(text_sprite_first_destroy, civ3::engine::text_sprite_first_destroy);
uint32_t civ3::engine::text_sprite_third_initialize(rc::Cpu& c) {
	construct(c, 2);
	return civ3::direct<civ3::crt::atexit>(c, civ3::code_of<&civ3::engine::text_sprite_third_destroy>());
}
CIV3_ADAPTER(text_sprite_third_initialize, civ3::engine::text_sprite_third_initialize);
civ3::Sprite civ3::engine::text_sprite_third_construct(rc::Cpu& c) { return construct(c, 2); }
CIV3_ADAPTER(text_sprite_third_construct, civ3::engine::text_sprite_third_construct);
uint32_t civ3::engine::text_sprite_third_register(rc::Cpu& c) {
	return civ3::direct<civ3::crt::atexit>(c, civ3::code_of<&civ3::engine::text_sprite_third_destroy>());
}
CIV3_ADAPTER(text_sprite_third_register, civ3::engine::text_sprite_third_register);
void civ3::engine::text_sprite_third_destroy(rc::Cpu& c) { destroy(c, 2, 2); }
CIV3_ADAPTER(text_sprite_third_destroy, civ3::engine::text_sprite_third_destroy);
uint32_t civ3::engine::text_sprite_second_initialize(rc::Cpu& c) {
	construct(c, 1);
	return civ3::direct<civ3::crt::atexit>(c, civ3::code_of<&civ3::engine::text_sprite_second_destroy>());
}
CIV3_ADAPTER(text_sprite_second_initialize, civ3::engine::text_sprite_second_initialize);
civ3::Sprite civ3::engine::text_sprite_second_construct(rc::Cpu& c) { return construct(c, 1); }
CIV3_ADAPTER(text_sprite_second_construct, civ3::engine::text_sprite_second_construct);
uint32_t civ3::engine::text_sprite_second_register(rc::Cpu& c) {
	return civ3::direct<civ3::crt::atexit>(c, civ3::code_of<&civ3::engine::text_sprite_second_destroy>());
}
CIV3_ADAPTER(text_sprite_second_register, civ3::engine::text_sprite_second_register);
void civ3::engine::text_sprite_second_destroy(rc::Cpu& c) { destroy(c, 1, 4); }
CIV3_ADAPTER(text_sprite_second_destroy, civ3::engine::text_sprite_second_destroy);
