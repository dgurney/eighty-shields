// The engine's sprites', FLC players' and palettes' classes: each class's
// identity, its original vtable, and the methods called through it, each the
// function its vtable's slot holds.
#include "civ3/engine/flc.h"
#include "civ3/engine/sprites.h"
#include "civ3/guest/override.h"
#include "civ3/guest/vtable.h"

// sprite_vtable, 0x0066544c
civ3::Vtable civ3::Sprite::class_vtable() const { return CIV3_VTABLE(sprite_vtable); }
void civ3::Sprite::delete_with(uint32_t a0) { return civ3::detail::call_slot<&civ3::engine::sprite_vector_delete, void>(this, a0); }

// flc_player_vtable, 0x00665450
civ3::Vtable civ3::FlcPlayer::class_vtable() const { return CIV3_VTABLE(flc_player_vtable); }
void civ3::FlcPlayer::delete_with(uint32_t a0) { return civ3::detail::call_slot<&civ3::engine::flc_player_delete, void>(this, a0); }

// palette_vtable, 0x006711c8
civ3::Vtable civ3::Palette::class_vtable() const { return CIV3_VTABLE(palette_vtable); }
uint32_t civ3::Palette::make_palette() { return civ3::detail::call_slot<&civ3::engine::palette_make, uint32_t>(this); }

// flc_vtable, 0x0066a634
civ3::Vtable civ3::Flc::class_vtable() const { return CIV3_VTABLE(flc_vtable); }
void civ3::Flc::delete_with(uint32_t flags) { civ3::engine::flc_delete(this, flags); }
