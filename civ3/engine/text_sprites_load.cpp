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
constexpr uint32_t depth = 0x2c4;
CIV3_GLOBAL(text_sprites, text_sprites, civ3::embed<civ3::Sprite>[3]);
}

// 0, or pcx_read's error.
uint32_t civ3::engine::text_sprites_load(rc::Cpu& c) {
	const Surface surface = Frame(c).local<Surface>(depth);
	civ3::direct_at<surface_construct>(c, depth, surface);
	if (const uint32_t error = civ3::direct_at<pcx_read>(c, depth, surface,
	                                              ::civ3::source_literals::str_jackal_pcx.ptr(), Palette::none(c), 0, 0x100, 2)) {
		civ3::direct_at<surface_destruct>(c, depth, surface);
		return error;
	}
	// The first and third at (1, 0x23), the second at (0x22, 0x23), 32 by 32.
	civ3::direct_at<sprite_from_surface>(c, depth, text_sprites(c)[0], surface, 1, 0x23, 0x20, 0x20, 1, 1);
	civ3::direct_at<sprite_from_surface>(c, depth, text_sprites(c)[2], surface, 1, 0x23, 0x20, 0x20, 1, 1);
	civ3::direct_at<sprite_from_surface>(c, depth, text_sprites(c)[1], surface, 0x22, 0x23, 0x20, 0x20, 1, 1);
	civ3::direct_at<surface_destruct>(c, depth, surface);
	return 0;
}
CIV3_ADAPTER(text_sprites_load, civ3::engine::text_sprites_load);

uint32_t civ3::engine::text_sprites_release(rc::Cpu& c) {
	civ3::direct<civ3::engine::sprite_release>(c, text_sprites(c)[1]);
	civ3::direct<civ3::engine::sprite_release>(c, text_sprites(c)[2]);
	return (civ3::direct<civ3::engine::sprite_release>(c, text_sprites(c)[0]), civ3::previous_result(c));
}
CIV3_ADAPTER(text_sprites_release, civ3::engine::text_sprites_release);
