//! The Civilopedia's entries' classes, each class's identity (its original
//! vtable, written as the entry's `vtable`), and the methods called through
//! it: each slot a match on the entry's class that calls the function its
//! vtable holds.
//!
//! The classes' vtables: civilopedia_entry_vtable (0x0066b004, the base's,
//! whose slots 4 to 0x10 are _purecall), civilopedia_concept_vtable
//! (0x0066afec), civilopedia_invalid_vtable (0x0066afd4),
//! civilopedia_government_vtable (0x0066af8c), civilopedia_unit_vtable
//! (0x0066afa4), civilopedia_tech_vtable (0x0066afbc),
//! civilopedia_good_vtable (0x0066b01c), civilopedia_building_vtable
//! (0x0066b034), civilopedia_terrain_vtable (0x0066b04c),
//! civilopedia_worker_job_vtable (0x0066b064) and civilopedia_section_vtable
//! (0x0066b07c).

use civ3_engine::regions::WindowId;

use crate::civilopedia::civilopedia_entry::concept_destruct;
use crate::civilopedia::{CivilopediaMadeEntry, CivilopediaRecordEntry, Entry};
use crate::civilopedia_section::CivilopediaSection;
use crate::state::UiCx;

impl Entry {
	/// Slot 0, (flags): the scalar deleting destructor: the class's
	/// destructor, and the entry freed where `flags`' bit 0 says so (its
	/// value dropped).
	pub fn delete_entry(cx: &mut UiCx<'_>, entry: Entry, flags: u32) {
		match entry {
			Entry::CivilopediaConcept(mut e) | Entry::CivilopediaInvalid(mut e) => {
				concept_destruct(&mut e);
			}
			Entry::CivilopediaGovernment(mut r)
			| Entry::CivilopediaUnit(mut r)
			| Entry::CivilopediaTech(mut r)
			| Entry::CivilopediaGood(mut r)
			| Entry::CivilopediaBuilding(mut r) => CivilopediaRecordEntry::destruct(&mut r),
			Entry::CivilopediaTerrain(mut m) => CivilopediaMadeEntry::terrain_destruct(&mut m),
			Entry::CivilopediaWorkerJob(mut m) => CivilopediaMadeEntry::worker_job_destruct(&mut m),
			Entry::CivilopediaSection(section) => {
				CivilopediaSection::delete_entry(cx, section, flags)
			}
		}
	}

	/// Slot 4: its page drawn on the Civilopedia's surface.
	pub fn draw_page(cx: &mut UiCx<'_>, place: i32) {
		match crate::civilopedia_page::entry_at(cx, place) {
			Entry::CivilopediaConcept(_) => Entry::concept_draw_page(cx, place),
			Entry::CivilopediaInvalid(_) => Entry::invalid_draw_page(cx, place),
			Entry::CivilopediaGovernment(_) => Entry::government_draw_page(cx, place),
			Entry::CivilopediaUnit(_) => Entry::unit_draw_page(cx, place),
			Entry::CivilopediaTech(_) => Entry::tech_draw_page(cx, place),
			Entry::CivilopediaGood(_) => Entry::good_draw_page(cx, place),
			Entry::CivilopediaBuilding(_) => Entry::building_draw_page(cx, place),
			Entry::CivilopediaTerrain(_) => Entry::terrain_draw_page(cx, place),
			Entry::CivilopediaWorkerJob(_) => Entry::worker_job_draw_page(cx, place),
			Entry::CivilopediaSection(_) => CivilopediaSection::draw_page(cx, place),
		}
	}

	/// Slot 8: itself added to the lists of the entries its record needs;
	/// the concepts', the invalid entry's, the terrains' and the sections'
	/// slot holds debug_trace.
	pub fn link_entry(cx: &mut UiCx<'_>, place: i32) {
		match crate::civilopedia_page::entry_at(cx, place) {
			Entry::CivilopediaConcept(_)
			| Entry::CivilopediaInvalid(_)
			| Entry::CivilopediaTerrain(_)
			| Entry::CivilopediaSection(_) => {
				civ3_engine::audio_helpers::debug_trace();
			}
			Entry::CivilopediaGovernment(_) => Entry::government_link_entry(cx, place),
			Entry::CivilopediaUnit(_) => Entry::unit_link_entry(cx, place),
			Entry::CivilopediaTech(_) => Entry::tech_link_entry(cx, place),
			Entry::CivilopediaGood(_) => Entry::good_link_entry(cx, place),
			Entry::CivilopediaBuilding(_) => Entry::building_link_entry(cx, place),
			Entry::CivilopediaWorkerJob(_) => Entry::worker_job_link_entry(cx, place),
		}
	}

	/// Slot 0xc, (x, y): its large picture drawn on the page.
	pub fn draw_picture(cx: &mut UiCx<'_>, place: i32, x: i32, y: i32) {
		match crate::civilopedia_page::entry_at(cx, place) {
			Entry::CivilopediaConcept(_) => Entry::concept_draw_picture(cx, place, x, y),
			Entry::CivilopediaInvalid(_) => Entry::invalid_draw_picture(cx, x, y),
			Entry::CivilopediaGovernment(_) => Entry::government_draw_picture(cx, place, x, y),
			Entry::CivilopediaUnit(_) => Entry::unit_draw_picture(cx, place, x, y),
			Entry::CivilopediaTech(_) => Entry::tech_draw_picture(cx, place, x, y),
			Entry::CivilopediaGood(_) => Entry::good_draw_picture(cx, place, x, y),
			Entry::CivilopediaBuilding(_) => Entry::building_draw_picture(cx, place, x, y),
			Entry::CivilopediaTerrain(_) => Entry::terrain_draw_picture(cx, place, x, y),
			Entry::CivilopediaWorkerJob(_) => Entry::worker_job_draw_picture(cx, place, x, y),
			Entry::CivilopediaSection(_) => CivilopediaSection::draw_picture(cx, place, x, y),
		}
	}

	/// Slot 0x10, (x, y, form): its small picture drawn on a form, in a box
	/// of 0x24 a side.
	pub fn draw_icon(cx: &mut UiCx<'_>, place: i32, x: i32, y: i32, form: WindowId) {
		match crate::civilopedia_page::entry_at(cx, place) {
			Entry::CivilopediaConcept(_) => Entry::concept_draw_icon(cx, place, x, y, form),
			Entry::CivilopediaInvalid(_) => Entry::invalid_draw_icon(cx, x, y, form),
			Entry::CivilopediaGovernment(_) => Entry::government_draw_icon(cx, place, x, y, form),
			Entry::CivilopediaUnit(_) => Entry::unit_draw_icon(cx, place, x, y, form),
			Entry::CivilopediaTech(_) => Entry::tech_draw_icon(cx, place, x, y, form),
			Entry::CivilopediaGood(_) => Entry::good_draw_icon(cx, place, x, y, form),
			Entry::CivilopediaBuilding(_) => Entry::building_draw_icon(cx, place, x, y, form),
			Entry::CivilopediaTerrain(_) => Entry::terrain_draw_icon(cx, place, x, y, form),
			Entry::CivilopediaWorkerJob(_) => Entry::worker_job_draw_icon(cx, place, x, y, form),
			Entry::CivilopediaSection(_) => CivilopediaSection::draw_icon(cx, place, x, y, form),
		}
	}

	/// Slot 0x14: its page left, before another opens: the base's
	/// (biq_record_destruct, which does nothing) but for a tech's and a
	/// section's.
	pub fn leave_page(cx: &mut UiCx<'_>, place: i32) {
		match crate::civilopedia_page::entry_at(cx, place) {
			Entry::CivilopediaTech(_) => Entry::tech_leave_page(cx),
			Entry::CivilopediaSection(_) => CivilopediaSection::leave_page(cx, place),
			_ => {
				civ3_engine::audio_helpers::biq_record_destruct();
			}
		}
	}
}

impl CivilopediaRecordEntry {
	/// The destructor of a resource's, government's, building's, tech's and
	/// unit type's entry: its texts and links freed.
	pub fn destruct(r: &mut CivilopediaRecordEntry) {
		crate::civilopedia_page::free_entry(&mut r.entry);
	}
}
