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
civ3::CivilopediaEntry* civ3::CivilopediaConcept::delete_entry(uint32_t a0) { return civ3::ui::civilopedia_concept_delete(static_cast<civ3::CivilopediaEntry*>(this), a0); }
void civ3::CivilopediaConcept::draw_page() { return civ3::ui::civilopedia_concept_page(static_cast<civ3::CivilopediaEntry*>(this)); }
void civ3::CivilopediaConcept::link_entry() { civ3::engine::debug_trace(); }
void civ3::CivilopediaConcept::draw_picture(int32_t a0, int32_t a1) { return civ3::ui::civilopedia_concept_picture(static_cast<civ3::CivilopediaEntry*>(this), a0, a1); }
void civ3::CivilopediaConcept::draw_icon(int32_t a0, int32_t a1, Form* a2) { return civ3::ui::civilopedia_concept_icon(static_cast<civ3::CivilopediaEntry*>(this), a0, a1, a2); }

// civilopedia_invalid_vtable, 0x0066afd4
civ3::Vtable civ3::CivilopediaInvalid::class_vtable() const { return CIV3_VTABLE(civilopedia_invalid_vtable); }
civ3::CivilopediaEntry* civ3::CivilopediaInvalid::delete_entry(uint32_t a0) { return civ3::ui::civilopedia_invalid_delete(static_cast<civ3::CivilopediaEntry*>(this), a0); }
void civ3::CivilopediaInvalid::draw_page() { return civ3::ui::civilopedia_invalid_page(static_cast<civ3::CivilopediaEntry*>(this)); }
void civ3::CivilopediaInvalid::link_entry() { civ3::engine::debug_trace(); }
void civ3::CivilopediaInvalid::draw_picture(int32_t a0, int32_t a1) { return civ3::ui::civilopedia_invalid_picture(static_cast<civ3::CivilopediaEntry*>(this), a0, a1); }
void civ3::CivilopediaInvalid::draw_icon(int32_t a0, int32_t a1, Form* a2) { return civ3::ui::civilopedia_invalid_icon(static_cast<civ3::CivilopediaEntry*>(this), a0, a1, a2); }

// civilopedia_government_vtable, 0x0066af8c
civ3::Vtable civ3::CivilopediaGovernment::class_vtable() const { return CIV3_VTABLE(civilopedia_government_vtable); }
civ3::CivilopediaEntry* civ3::CivilopediaGovernment::delete_entry(uint32_t a0) { return civ3::ui::civilopedia_government_delete(static_cast<civ3::CivilopediaEntry*>(this), a0); }
void civ3::CivilopediaGovernment::draw_page() { return civ3::ui::civilopedia_government_page(static_cast<civ3::CivilopediaEntry*>(this)); }
void civ3::CivilopediaGovernment::link_entry() { return civ3::ui::civilopedia_government_link(static_cast<civ3::CivilopediaEntry*>(this)); }
void civ3::CivilopediaGovernment::draw_picture(int32_t a0, int32_t a1) { return civ3::ui::civilopedia_government_picture(static_cast<civ3::CivilopediaEntry*>(this), a0, a1); }
void civ3::CivilopediaGovernment::draw_icon(int32_t a0, int32_t a1, Form* a2) { return civ3::ui::civilopedia_government_icon(static_cast<civ3::CivilopediaEntry*>(this), a0, a1, a2); }

// civilopedia_unit_vtable, 0x0066afa4
civ3::Vtable civ3::CivilopediaUnit::class_vtable() const { return CIV3_VTABLE(civilopedia_unit_vtable); }
civ3::CivilopediaEntry* civ3::CivilopediaUnit::delete_entry(uint32_t a0) { return civ3::ui::civilopedia_unit_delete(static_cast<civ3::CivilopediaEntry*>(this), a0); }
void civ3::CivilopediaUnit::draw_page() { return civ3::ui::civilopedia_unit_page(static_cast<civ3::CivilopediaEntry*>(this)); }
void civ3::CivilopediaUnit::link_entry() { return civ3::ui::civilopedia_unit_link(static_cast<civ3::CivilopediaEntry*>(this)); }
void civ3::CivilopediaUnit::draw_picture(int32_t a0, int32_t a1) { return civ3::ui::civilopedia_unit_picture(static_cast<civ3::CivilopediaEntry*>(this), a0, a1); }
void civ3::CivilopediaUnit::draw_icon(int32_t a0, int32_t a1, Form* a2) { return civ3::ui::civilopedia_unit_icon(static_cast<civ3::CivilopediaEntry*>(this), a0, a1, a2); }

// civilopedia_tech_vtable, 0x0066afbc
civ3::Vtable civ3::CivilopediaTech::class_vtable() const { return CIV3_VTABLE(civilopedia_tech_vtable); }
civ3::CivilopediaEntry* civ3::CivilopediaTech::delete_entry(uint32_t a0) { return civ3::ui::civilopedia_tech_delete(static_cast<civ3::CivilopediaEntry*>(this), a0); }
void civ3::CivilopediaTech::draw_page() { return civ3::ui::civilopedia_tech_page(static_cast<civ3::CivilopediaEntry*>(this)); }
void civ3::CivilopediaTech::link_entry() { return civ3::ui::civilopedia_tech_link(static_cast<civ3::CivilopediaEntry*>(this)); }
void civ3::CivilopediaTech::draw_picture(int32_t a0, int32_t a1) { return civ3::ui::civilopedia_tech_picture(static_cast<civ3::CivilopediaEntry*>(this), a0, a1); }
void civ3::CivilopediaTech::draw_icon(int32_t a0, int32_t a1, Form* a2) { return civ3::ui::civilopedia_tech_icon(static_cast<civ3::CivilopediaEntry*>(this), a0, a1, a2); }
void civ3::CivilopediaTech::leave_page() { return civ3::ui::civilopedia_tech_leave(static_cast<civ3::CivilopediaEntry*>(this)); }

// civilopedia_good_vtable, 0x0066b01c
civ3::Vtable civ3::CivilopediaGood::class_vtable() const { return CIV3_VTABLE(civilopedia_good_vtable); }
civ3::CivilopediaEntry* civ3::CivilopediaGood::delete_entry(uint32_t a0) { return civ3::ui::civilopedia_good_delete(static_cast<civ3::CivilopediaEntry*>(this), a0); }
void civ3::CivilopediaGood::draw_page() { return civ3::ui::civilopedia_good_page(static_cast<civ3::CivilopediaEntry*>(this)); }
void civ3::CivilopediaGood::link_entry() { return civ3::ui::civilopedia_good_link(static_cast<civ3::CivilopediaEntry*>(this)); }
void civ3::CivilopediaGood::draw_picture(int32_t a0, int32_t a1) { return civ3::ui::civilopedia_good_picture(static_cast<civ3::CivilopediaEntry*>(this), a0, a1); }
void civ3::CivilopediaGood::draw_icon(int32_t a0, int32_t a1, Form* a2) { return civ3::ui::civilopedia_good_icon(static_cast<civ3::CivilopediaEntry*>(this), a0, a1, a2); }

// civilopedia_building_vtable, 0x0066b034
civ3::Vtable civ3::CivilopediaBuilding::class_vtable() const { return CIV3_VTABLE(civilopedia_building_vtable); }
civ3::CivilopediaEntry* civ3::CivilopediaBuilding::delete_entry(uint32_t a0) { return civ3::ui::civilopedia_building_delete(static_cast<civ3::CivilopediaEntry*>(this), a0); }
void civ3::CivilopediaBuilding::draw_page() { return civ3::ui::civilopedia_building_page(static_cast<civ3::CivilopediaEntry*>(this)); }
void civ3::CivilopediaBuilding::link_entry() { return civ3::ui::civilopedia_building_link(static_cast<civ3::CivilopediaEntry*>(this)); }
void civ3::CivilopediaBuilding::draw_picture(int32_t a0, int32_t a1) { return civ3::ui::civilopedia_building_picture(static_cast<civ3::CivilopediaEntry*>(this), a0, a1); }
void civ3::CivilopediaBuilding::draw_icon(int32_t a0, int32_t a1, Form* a2) { return civ3::ui::civilopedia_building_icon(static_cast<civ3::CivilopediaEntry*>(this), a0, a1, a2); }

// civilopedia_terrain_vtable, 0x0066b04c
civ3::Vtable civ3::CivilopediaTerrain::class_vtable() const { return CIV3_VTABLE(civilopedia_terrain_vtable); }
civ3::CivilopediaEntry* civ3::CivilopediaTerrain::delete_entry(uint32_t a0) { return static_cast<civ3::CivilopediaEntry*>(civ3::ui::civilopedia_terrain_delete(static_cast<civ3::CivilopediaMadeEntry*>(this), a0)); }
void civ3::CivilopediaTerrain::draw_page() { return civ3::ui::civilopedia_terrain_page(static_cast<civ3::CivilopediaMadeEntry*>(this)); }
void civ3::CivilopediaTerrain::link_entry() { civ3::engine::debug_trace(); }
void civ3::CivilopediaTerrain::draw_picture(int32_t a0, int32_t a1) { return civ3::ui::civilopedia_terrain_picture(static_cast<civ3::CivilopediaMadeEntry*>(this), a0, a1); }
void civ3::CivilopediaTerrain::draw_icon(int32_t a0, int32_t a1, Form* a2) { return civ3::ui::civilopedia_terrain_icon(static_cast<civ3::CivilopediaMadeEntry*>(this), a0, a1, a2); }

// civilopedia_worker_job_vtable, 0x0066b064
civ3::Vtable civ3::CivilopediaWorkerJob::class_vtable() const { return CIV3_VTABLE(civilopedia_worker_job_vtable); }
civ3::CivilopediaEntry* civ3::CivilopediaWorkerJob::delete_entry(uint32_t a0) { return static_cast<civ3::CivilopediaEntry*>(civ3::ui::civilopedia_worker_job_delete(static_cast<civ3::CivilopediaMadeEntry*>(this), a0)); }
void civ3::CivilopediaWorkerJob::draw_page() { return civ3::ui::civilopedia_worker_job_page(static_cast<civ3::CivilopediaMadeEntry*>(this)); }
void civ3::CivilopediaWorkerJob::link_entry() { return civ3::ui::civilopedia_worker_job_link(static_cast<civ3::CivilopediaMadeEntry*>(this)); }
void civ3::CivilopediaWorkerJob::draw_picture(int32_t a0, int32_t a1) { return civ3::ui::civilopedia_worker_job_picture(static_cast<civ3::CivilopediaMadeEntry*>(this), a0, a1); }
void civ3::CivilopediaWorkerJob::draw_icon(int32_t a0, int32_t a1, Form* a2) { return civ3::ui::civilopedia_worker_job_icon(static_cast<civ3::CivilopediaMadeEntry*>(this), a0, a1, a2); }

// civilopedia_section_vtable, 0x0066b07c
civ3::Vtable civ3::CivilopediaSection::class_vtable() const { return CIV3_VTABLE(civilopedia_section_vtable); }
civ3::CivilopediaEntry* civ3::CivilopediaSection::delete_entry(uint32_t a0) { return static_cast<civ3::CivilopediaEntry*>(civ3::ui::civilopedia_section_delete(this, a0)); }
void civ3::CivilopediaSection::draw_page() { return civ3::ui::civilopedia_section_page(this); }
void civ3::CivilopediaSection::link_entry() { civ3::engine::debug_trace(); }
void civ3::CivilopediaSection::draw_picture(int32_t a0, int32_t a1) { return civ3::ui::civilopedia_section_picture(this, a0, a1); }
void civ3::CivilopediaSection::draw_icon(int32_t a0, int32_t a1, Form* a2) { return civ3::ui::civilopedia_section_icon(this, a0, a1, a2); }
void civ3::CivilopediaSection::leave_page() { return civ3::ui::civilopedia_section_leave(this); }
