// The animations' and the units' art's classes: each class's identity, its
// original vtable, and the methods called through it, each the function its
// vtable's slot holds.
#include "civ3/engine/animation.h"
#include "civ3/engine/unit_art.h"
#include "civ3/game/folded_methods.h"
#include "civ3/guest/override.h"
#include "civ3/guest/vtable.h"

// animation_list_vtable, 0x00665484
civ3::Vtable civ3::AnimationList::class_vtable() const { return CIV3_VTABLE(animation_list_vtable); }

// unit_art_flcs_vtable, 0x006654d8
civ3::Vtable civ3::UnitArtFlcs::class_vtable() const { return CIV3_VTABLE(unit_art_flcs_vtable); }

// unit_art_sounds_vtable, 0x006654d4
civ3::Vtable civ3::UnitArtSounds::class_vtable() const { return CIV3_VTABLE(unit_art_sounds_vtable); }

// unit_art_lengths_vtable, 0x006654d0
civ3::Vtable civ3::UnitArtLengths::class_vtable() const { return CIV3_VTABLE(unit_art_lengths_vtable); }

// unit_art_counts_vtable, 0x006654cc
civ3::Vtable civ3::UnitArtCounts::class_vtable() const { return CIV3_VTABLE(unit_art_counts_vtable); }

// unit_art_names_vtable, 0x006654e0
civ3::Vtable civ3::UnitArtNames::class_vtable() const { return CIV3_VTABLE(unit_art_names_vtable); }

// unit_art_sheets_vtable, 0x00665488
civ3::Vtable civ3::UnitArtSheets::class_vtable() const { return CIV3_VTABLE(unit_art_sheets_vtable); }

// unit_art_palettes_vtable, 0x0066548c
civ3::Vtable civ3::UnitArtPalettes::class_vtable() const { return CIV3_VTABLE(unit_art_palettes_vtable); }

// animation_summary_vtable, 0x00665494
civ3::Vtable civ3::AnimationSummary::summary_class() const { return CIV3_VTABLE(animation_summary_vtable); }

// animation_base_vtable, 0x0066547c
civ3::Vtable civ3::AnimationBase::class_vtable() const { return CIV3_VTABLE(animation_base_vtable); }
// The base's update is the engine's function that answers 0 (engine_zero_argument).
uint32_t civ3::AnimationBase::update(uint32_t) { return 0; }

// animation_vtable, 0x00665444
civ3::Vtable civ3::Animation::class_vtable() const { return CIV3_VTABLE(animation_vtable); }

// animation_info_base_vtable, 0x006654a0
civ3::Vtable civ3::AnimationInfoBase::class_vtable() const { return CIV3_VTABLE(animation_info_base_vtable); }

// animation_info_vtable, 0x006654e8
civ3::Vtable civ3::AnimationInfo::class_vtable() const { return CIV3_VTABLE(animation_info_vtable); }
uint32_t civ3::AnimationInfo::read_ini(const char*, uint32_t) { civ3::detail::vtable_purecall_trap("animation_info_vtable", 0x8, "_purecall"); }
// The slot is a function folded with others that give the dword at 4 (method_dword_at_4).
const char* civ3::AnimationInfo::ini_path() { return reinterpret_cast<const char*>(civ3::game::method_dword_at_4(this)); }

// unit_type_art_vtable, 0x006654ac
civ3::Vtable civ3::UnitTypeArt::class_vtable() const { return CIV3_VTABLE(unit_type_art_vtable); }

// unit_art_vtable, 0x0066550c
civ3::Vtable civ3::UnitArt::class_vtable() const { return CIV3_VTABLE(unit_art_vtable); }
