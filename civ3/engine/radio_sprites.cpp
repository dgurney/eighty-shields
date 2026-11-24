// The engine's three static check box sprites (engine_check_box_sprites):
// released at shutdown (0x0061f330) in the order the original releases them,
// the first, the third and the second. The start's step that would cut them
// from jackal.pcx (0x0061f230) never runs.
#include "civ3/engine/native/radio_sprites.h"
#include "civ3/engine/native/engine_check_box_sprites.h"
#include "civ3/engine/native/sprites.h"
#include "civ3/engine/flc.h"
#include "civ3/guest/override.h"

uint32_t civ3::engine::engine_radio_sprites_shutdown(rc::Cpu& c) {
	const civ3::Array<civ3::Sprite, 3> sprites = engine_check_box_sprites(c);
	civ3::direct<civ3::engine::sprite_release>(c, sprites[0]);
	civ3::direct<civ3::engine::sprite_release>(c, sprites[2]);
	return (civ3::direct<civ3::engine::sprite_release>(c, sprites[1]), civ3::previous_result(c));
}
CIV3_ADAPTER(engine_radio_sprites_shutdown, civ3::engine::engine_radio_sprites_shutdown);
