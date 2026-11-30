// The regions' and region maps' classes: each class's identity, its original
// vtable, and the methods called through it, each the function its vtable's
// slot holds.
#include "civ3/engine/regions.h"
#include "civ3/ui/regions.h"
#include "civ3/guest/override.h"
#include "civ3/guest/vtable.h"

// region_entry_vtable, 0x006716f0
civ3::Vtable civ3::RegionEntry::class_vtable() const { return CIV3_VTABLE(region_entry_vtable); }
void civ3::RegionEntry::delete_with(uint32_t a0) { return civ3::detail::call_slot<&civ3::ui::region_entry_delete, void>(this, a0); }

// region_map_vtable, 0x006716f4
civ3::Vtable civ3::RegionMap::class_vtable() const { return CIV3_VTABLE(region_map_vtable); }
