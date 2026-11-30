// The engine's three static check box sprites (engine_check_box_sprites):
// released at shutdown (0x0061f330) in the order the original releases them,
// the first, the third and the second. The start's step that would cut them
// from jackal.pcx (0x0061f230) never runs.
#include "civ3/engine/sprites.h"
#include "civ3/engine/state.h"
#include "civ3/engine/flc.h"
#include "civ3/guest/override.h"

uint32_t civ3::engine::engine_radio_sprites_shutdown() {
	auto& sprites = engine_check_box_sprites();
	sprites[0].release();
	sprites[2].release();
	return (sprites[1].release(), 0u);
}
