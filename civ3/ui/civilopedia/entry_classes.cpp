// The Civilopedia's entries' classes: each class's identity, its original
// vtable, and the methods called through it, each the function its vtable's
// slot holds.
#include "civ3/engine/biq_record_destruct.h"
#include "civ3/engine/debug_trace.h"
#include "civ3/guest/override.h"
#include "civ3/guest/vtable.h"
#include "civ3/ui/civilopedia.h"
#include "civ3/ui/civilopedia_entry.h"
#include "civ3/ui/civilopedia_records.h"
#include "civ3/ui/civilopedia_page.h"
#include "civ3/ui/civilopedia_section.h"

// civilopedia_entry_vtable, 0x0066b004
civ3::Vtable civ3::CivilopediaEntry::class_vtable() const { return CIV3_VTABLE(civilopedia_entry_vtable); }
civ3::CivilopediaEntry* civ3::CivilopediaEntry::delete_entry(uint32_t) { civ3::detail::vtable_dropped_trap("civilopedia_entry_vtable", 0x0, "civilopedia_base_delete"); }
void civ3::CivilopediaEntry::draw_page() { civ3::detail::vtable_purecall_trap("civilopedia_entry_vtable", 0x4, "_purecall"); }
void civ3::CivilopediaEntry::link_entry() { civ3::detail::vtable_purecall_trap("civilopedia_entry_vtable", 0x8, "_purecall"); }
void civ3::CivilopediaEntry::draw_picture(int32_t, int32_t) { civ3::detail::vtable_purecall_trap("civilopedia_entry_vtable", 0xc, "_purecall"); }
void civ3::CivilopediaEntry::draw_icon(int32_t, int32_t, Form*) { civ3::detail::vtable_purecall_trap("civilopedia_entry_vtable", 0x10, "_purecall"); }
void civ3::CivilopediaEntry::leave_page() { civ3::engine::biq_record_destruct(); }

// civilopedia_concept_vtable, 0x0066afec
civ3::Vtable civ3::CivilopediaConcept::class_vtable() const { return CIV3_VTABLE(civilopedia_concept_vtable); }
void civ3::CivilopediaConcept::link_entry() { civ3::engine::debug_trace(); }

// civilopedia_invalid_vtable, 0x0066afd4
civ3::Vtable civ3::CivilopediaInvalid::class_vtable() const { return CIV3_VTABLE(civilopedia_invalid_vtable); }
void civ3::CivilopediaInvalid::link_entry() { civ3::engine::debug_trace(); }

// civilopedia_government_vtable, 0x0066af8c
civ3::Vtable civ3::CivilopediaGovernment::class_vtable() const { return CIV3_VTABLE(civilopedia_government_vtable); }

// civilopedia_unit_vtable, 0x0066afa4
civ3::Vtable civ3::CivilopediaUnit::class_vtable() const { return CIV3_VTABLE(civilopedia_unit_vtable); }

// civilopedia_tech_vtable, 0x0066afbc
civ3::Vtable civ3::CivilopediaTech::class_vtable() const { return CIV3_VTABLE(civilopedia_tech_vtable); }

// civilopedia_good_vtable, 0x0066b01c
civ3::Vtable civ3::CivilopediaGood::class_vtable() const { return CIV3_VTABLE(civilopedia_good_vtable); }

// civilopedia_building_vtable, 0x0066b034
civ3::Vtable civ3::CivilopediaBuilding::class_vtable() const { return CIV3_VTABLE(civilopedia_building_vtable); }

// civilopedia_terrain_vtable, 0x0066b04c
civ3::Vtable civ3::CivilopediaTerrain::class_vtable() const { return CIV3_VTABLE(civilopedia_terrain_vtable); }
void civ3::CivilopediaTerrain::link_entry() { civ3::engine::debug_trace(); }

// civilopedia_worker_job_vtable, 0x0066b064
civ3::Vtable civ3::CivilopediaWorkerJob::class_vtable() const { return CIV3_VTABLE(civilopedia_worker_job_vtable); }

// civilopedia_section_vtable, 0x0066b07c
civ3::Vtable civ3::CivilopediaSection::class_vtable() const { return CIV3_VTABLE(civilopedia_section_vtable); }
void civ3::CivilopediaSection::link_entry() { civ3::engine::debug_trace(); }
