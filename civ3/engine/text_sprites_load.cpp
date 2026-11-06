// The text sprites' load at the engine's start-up (0x0061dbf0) and their
// release at its shutdown (0x0061dcf0), docs/re/engine-text.md, "Static
// text sprites": three pictures cut from jackal.pcx, read into a surface
// on the stack, at the original's place in the frame.

#include "civ3/engine/flc.h"
#include "civ3/override.h"

CIV3_HAND_WRITTEN(surface_construct);
CIV3_HAND_WRITTEN(surface_destruct);
CIV3_HAND_WRITTEN(pcx_read);
CIV3_HAND_WRITTEN(sprite_from_surface);
CIV3_HAND_WRITTEN(sprite_release);

namespace {
// The surface local: 0x2c4 bytes below the entry esp, below the
// exception frame's three words.
constexpr uint32_t depth = 0x2c4;
uint32_t sprite(uint32_t index) { return civ3::globals::text_sprites + index * civ3::Sprite::size; }
}

// 0, or pcx_read's error.
CIV3_CDECL(text_sprites_load) {
	const uint32_t surface = c.esp - depth;
	civ3::method_at(c, depth, civ3_surface_construct, surface);
	if (const uint32_t error = civ3::method_at(c, depth, civ3_pcx_read, surface,
	                                           {civ3::globals::str_jackal_pcx, 0, 0, 0x100, 2})) {
		civ3::method_at(c, depth, civ3_surface_destruct, surface);
		return error;
	}
	// The first and third at (1, 0x23), the second at (0x22, 0x23), 32 by 32.
	civ3::method_at(c, depth, civ3_sprite_from_surface, sprite(0), {surface, 1, 0x23, 0x20, 0x20, 1, 1});
	civ3::method_at(c, depth, civ3_sprite_from_surface, sprite(2), {surface, 1, 0x23, 0x20, 0x20, 1, 1});
	civ3::method_at(c, depth, civ3_sprite_from_surface, sprite(1), {surface, 0x22, 0x23, 0x20, 0x20, 1, 1});
	civ3::method_at(c, depth, civ3_surface_destruct, surface);
	return 0;
}

CIV3_CDECL(text_sprites_release) {
	civ3::call_method(c, civ3_sprite_release, sprite(1));
	civ3::call_method(c, civ3_sprite_release, sprite(2));
	return civ3::call_method(c, civ3_sprite_release, sprite(0));
}
