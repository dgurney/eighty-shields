// The engine's three static check box sprites (engine_check_box_sprites,
// docs/re/engine-controls.md, "The engine's check box sprites"): released at
// shutdown (0x0061f330) in the order the original releases them, the first,
// the third and the second. The start's step that would cut them from
// jackal.pcx (0x0061f230) never runs (docs/re/engine-legacy.md).
#include "civ3/engine/flc.h"
#include "civ3/override.h"

CIV3_HAND_WRITTEN(sprite_release);

CIV3_CDECL(engine_radio_sprites_shutdown) {
	const uint32_t sprites = civ3::globals::engine_check_box_sprites;
	civ3::call_method(c, civ3_sprite_release, sprites);
	civ3::call_method(c, civ3_sprite_release, sprites + 2 * civ3::Sprite::size);
	return civ3::call_method(c, civ3_sprite_release, sprites + civ3::Sprite::size);
}
