//! The Civilopedia's entries' classes, each class's identity (its original
//! vtable, written as the entry's `vtable`), and the methods called through
//! it: each slot a match on the entry's class that calls the function its
//! vtable holds.
//!
//! The classes' vtables: civilopedia_entry_vtable (0x0066b004, the base's,
//! whose slots 4 to 0x10 are _purecall), pedia_game_concept_vtable
//! (0x0066afec), pedia_invalid_vtable (0x0066afd4),
//! pedia_government_vtable (0x0066af8c), pedia_unit_vtable
//! (0x0066afa4), pedia_technology_vtable (0x0066afbc),
//! pedia_good_vtable (0x0066b01c), pedia_improvement_vtable
//! (0x0066b034), pedia_terrain_vtable (0x0066b04c),
//! pedia_terraform_imp_vtable (0x0066b064) and pedia_menu_vtable
//! (0x0066b07c).

use civ3_engine::regions::WindowId;

use crate::civilopedia::Entry;
use crate::civilopedia_page::free_entry;
use crate::civilopedia_section::PediaMenu;
use crate::state::UiCx;

impl Entry {
	/// Slot 0, the scalar deleting destructor: the class's destructor, then
	/// the entry freed. The concepts', the invalid entry's (0x004ce060,
	/// 0x004d6d70), the records', the terrains' and the worker jobs' free its
	/// texts and links (and a terrain's or a worker job's own record).
	pub fn destroy(cx: &mut UiCx<'_>, entry: Entry) {
		match entry {
			Entry::PediaGameConcept(mut e) | Entry::PediaInvalid(mut e) => {
				free_entry(&mut e);
			}
			Entry::PediaGovernment(mut r)
			| Entry::PediaUnit(mut r)
			| Entry::PediaTechnology(mut r)
			| Entry::PediaGood(mut r)
			| Entry::PediaImprovement(mut r) => free_entry(&mut r.entry),
			Entry::PediaTerrain(mut m) | Entry::PediaTerraformImp(mut m) => {
				free_entry(&mut m.entry);
			}
			Entry::PediaMenu(section) => PediaMenu::destroy(cx, section),
		}
	}

	/// Slot 4: its page drawn on the Civilopedia's surface.
	pub fn display(cx: &mut UiCx<'_>, place: i32) {
		match crate::civilopedia_page::entry_at(cx, place) {
			Entry::PediaGameConcept(_) => Entry::concept_display(cx, place),
			Entry::PediaInvalid(_) => Entry::invalid_display(cx, place),
			Entry::PediaGovernment(_) => Entry::government_display(cx, place),
			Entry::PediaUnit(_) => Entry::unit_display(cx, place),
			Entry::PediaTechnology(_) => Entry::tech_display(cx, place),
			Entry::PediaGood(_) => Entry::good_display(cx, place),
			Entry::PediaImprovement(_) => Entry::building_display(cx, place),
			Entry::PediaTerrain(_) => Entry::terrain_display(cx, place),
			Entry::PediaTerraformImp(_) => Entry::worker_job_display(cx, place),
			Entry::PediaMenu(_) => PediaMenu::display(cx, place),
		}
	}

	/// Slot 8: itself added to the lists of the entries its record needs;
	/// the concepts', the invalid entry's, the terrains' and the sections'
	/// slot holds debug_trace, which does nothing.
	pub fn process_prerequisites(cx: &mut UiCx<'_>, place: i32) {
		match crate::civilopedia_page::entry_at(cx, place) {
			Entry::PediaGameConcept(_)
			| Entry::PediaInvalid(_)
			| Entry::PediaTerrain(_)
			| Entry::PediaMenu(_) => {}
			Entry::PediaGovernment(_) => Entry::government_process_prerequisites(cx, place),
			Entry::PediaUnit(_) => Entry::unit_process_prerequisites(cx, place),
			Entry::PediaTechnology(_) => Entry::tech_process_prerequisites(cx, place),
			Entry::PediaGood(_) => Entry::good_process_prerequisites(cx, place),
			Entry::PediaImprovement(_) => Entry::building_process_prerequisites(cx, place),
			Entry::PediaTerraformImp(_) => Entry::worker_job_process_prerequisites(cx, place),
		}
	}

	/// Slot 0xc, (x, y): its large picture drawn on the page.
	pub fn display_large_icon(cx: &mut UiCx<'_>, place: i32, x: i32, y: i32) {
		match crate::civilopedia_page::entry_at(cx, place) {
			Entry::PediaGameConcept(_) => Entry::concept_display_large_icon(cx, place, x, y),
			Entry::PediaInvalid(_) => Entry::invalid_display_large_icon(cx, x, y),
			Entry::PediaGovernment(_) => Entry::government_display_large_icon(cx, place, x, y),
			Entry::PediaUnit(_) => Entry::unit_display_large_icon(cx, place, x, y),
			Entry::PediaTechnology(_) => Entry::tech_display_large_icon(cx, place, x, y),
			Entry::PediaGood(_) => Entry::good_display_large_icon(cx, place, x, y),
			Entry::PediaImprovement(_) => Entry::building_display_large_icon(cx, place, x, y),
			Entry::PediaTerrain(_) => Entry::terrain_display_large_icon(cx, place, x, y),
			Entry::PediaTerraformImp(_) => Entry::worker_job_display_large_icon(cx, place, x, y),
			Entry::PediaMenu(_) => PediaMenu::display_large_icon(cx, place, x, y),
		}
	}

	/// Slot 0x10, (x, y, form): its small picture drawn on a form, in a box
	/// of 0x24 a side.
	pub fn display_small_icon(cx: &mut UiCx<'_>, place: i32, x: i32, y: i32, form: WindowId) {
		match crate::civilopedia_page::entry_at(cx, place) {
			Entry::PediaGameConcept(_) => Entry::concept_display_small_icon(cx, place, x, y, form),
			Entry::PediaInvalid(_) => Entry::invalid_display_small_icon(cx, x, y, form),
			Entry::PediaGovernment(_) => {
				Entry::government_display_small_icon(cx, place, x, y, form)
			}
			Entry::PediaUnit(_) => Entry::unit_display_small_icon(cx, place, x, y, form),
			Entry::PediaTechnology(_) => Entry::tech_display_small_icon(cx, place, x, y, form),
			Entry::PediaGood(_) => Entry::good_display_small_icon(cx, place, x, y, form),
			Entry::PediaImprovement(_) => Entry::building_display_small_icon(cx, place, x, y, form),
			Entry::PediaTerrain(_) => Entry::terrain_display_small_icon(cx, place, x, y, form),
			Entry::PediaTerraformImp(_) => {
				Entry::worker_job_display_small_icon(cx, place, x, y, form)
			}
			Entry::PediaMenu(_) => PediaMenu::display_small_icon(cx, place, x, y, form),
		}
	}

	/// Slot 0x14: its page left, before another opens: the base's
	/// (biq_record_destruct, which does nothing) but for a tech's and a
	/// section's.
	pub fn hide(cx: &mut UiCx<'_>, place: i32) {
		match crate::civilopedia_page::entry_at(cx, place) {
			Entry::PediaTechnology(_) => Entry::tech_hide(cx),
			Entry::PediaMenu(_) => PediaMenu::hide(cx, place),
			_ => {}
		}
	}
}
