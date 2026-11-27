// The text sprites' load at the engine's start-up (0x0061dbf0) and their
// release at its shutdown (0x0061dcf0): three pictures cut from
// jackal.pcx, read into a surface on the stack, at the original's place in
// the frame.

#include "civ3/engine/native/text_sprites_load.h"
#include "civ3/engine/native/sprites.h"
#include "civ3/engine/native/surface.h"
#include "civ3/guest/frame.h"
#include "civ3/source_literals.h"
#include "civ3/engine/flc.h"
#include "civ3/guest/override.h"

namespace {
// The surface local: 0x2c4 bytes below the entry esp, below the
// exception frame's three words.
}

// 0, or pcx_read's error.
uint32_t civ3::engine::text_sprites_load() {
	civ3::storage_t<Surface> surface_storage{};
	const Surface surface = civ3::local_view<Surface>(surface_storage);
	surface_construct(surface);
	if (const uint32_t error = pcx_read(surface, ::civ3::source_literals::str_jackal_pcx.ptr(), Palette::none(), 0, 0x100, 2)) {
		surface_destruct(surface);
		return error;
	}
	// The first and third at (1, 0x23), the second at (0x22, 0x23), 32 by 32.
	sprite_from_surface(text_sprites()[0], surface, 1, 0x23, 0x20, 0x20, 1, 1);
	sprite_from_surface(text_sprites()[2], surface, 1, 0x23, 0x20, 0x20, 1, 1);
	sprite_from_surface(text_sprites()[1], surface, 0x22, 0x23, 0x20, 0x20, 1, 1);
	surface_destruct(surface);
	return 0;
}
uint32_t civ3::engine::text_sprites_release() {
	civ3::engine::sprite_release(text_sprites()[1]);
	civ3::engine::sprite_release(text_sprites()[2]);
	return (civ3::engine::sprite_release(text_sprites()[0]), 0u);
}
