// The engine's sprites', FLC players' and palettes' classes: each class's
// identity, its original vtable, and the methods called through it, each the
// function its vtable's slot holds.
#include "civ3/engine/flc.h"
#include "civ3/engine/sprites.h"
#include "civ3/guest/override.h"
#include "civ3/guest/vtable.h"

// sprite_vtable, 0x0066544c
civ3::Vtable civ3::Sprite::class_vtable() const { return CIV3_VTABLE(sprite_vtable); }
void civ3::Sprite::delete_with(uint32_t a0) { vector_deleting_destructor(a0); }

// flc_player_vtable, 0x00665450
civ3::Vtable civ3::FlcPlayer::class_vtable() const { return CIV3_VTABLE(flc_player_vtable); }

// palette_vtable, 0x006711c8
civ3::Vtable civ3::Palette::class_vtable() const { return CIV3_VTABLE(palette_vtable); }

// flc_vtable, 0x0066a634
civ3::Vtable civ3::Flc::class_vtable() const { return CIV3_VTABLE(flc_vtable); }
