// The text sprites' load at the engine's start-up (0x0061dbf0) and their
// release at its shutdown (0x0061dcf0): three pictures cut from
// jackal.pcx, read into a surface on the stack, at the original's place in
// the frame.

#include "civ3/engine/text.h"
#include "civ3/engine/state.h"
#include "civ3/engine/sprites.h"
#include "civ3/engine/drawing.h"
#include "civ3/guest/global.h"
#include "civ3/source_literals.h"
#include "civ3/engine/flc.h"
#include "civ3/guest/override.h"

namespace {
// The surface local: 0x2c4 bytes below the entry esp, below the
// exception frame's three words.
}

// 0, or pcx_read's error.
uint32_t civ3::engine::text_sprites_load() {
	Surface surface_storage{};
	Surface* surface = &surface_storage;
	surface_construct(surface);
	if (const uint32_t error = surface->Surface::read_pcx(::civ3::source_literals::str_jackal_pcx.ptr(), nullptr, 0, 0x100, 2)) {
		surface_destruct(surface);
		return error;
	}
	// The first and third at (1, 0x23), the second at (0x22, 0x23), 32 by 32.
	text_sprites()[0].from_surface(surface, 1, 0x23, 0x20, 0x20, 1, 1);
	text_sprites()[2].from_surface(surface, 1, 0x23, 0x20, 0x20, 1, 1);
	text_sprites()[1].from_surface(surface, 0x22, 0x23, 0x20, 0x20, 1, 1);
	surface_destruct(surface);
	return 0;
}
uint32_t civ3::engine::text_sprites_release() {
	text_sprites()[1].release();
	text_sprites()[2].release();
	return (text_sprites()[0].release(), 0u);
}
