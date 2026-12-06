//! The scenario's resize functions of the other sections: each frees its
//! section's array and allocates `count` records again, constructing them,
//! and stores the count as given, even when it is not positive or the
//! allocation fails. The compiler folds the CULT records' ratio to 100.
//!
//! Their records are constructed inline (TFRM's by its constructor). Those
//! of LEAD and the map's sections, whose records have destructors, make
//! their arrays with the C runtime's array iterators (records.rs). What the
//! originals leave in eax no caller reads but the array iterators' count,
//! which those of the map's sections and LEAD return.

use crate::biq::culture::Culture;
use crate::biq::difficulty::Difficulty;
use crate::biq::era::Era;
use crate::biq::espionage::Espionage;
use crate::biq::experience::Experience;
use crate::biq::leader::Leader;
use crate::biq::map_objects::{City, Colony, StartLocation, Unit};
use crate::biq::records::{resize_array, resize_records};
use crate::biq::worker_job::WorkerJob;
use crate::biq::world_size::WorldSize;
use crate::scenario::Scenario;

impl Scenario {
	/// CITY: the records destroyed and constructed by the array iterators.
	pub fn resize_cities(&mut self, count: i32) -> u32 {
		resize_array(&mut self.cities, &mut self.city_count, count, City::new)
	}

	/// CLNY: as CITY's; its destructor does nothing (the original's
	/// iterator calls an empty function, 0x005f9920, for each).
	pub fn resize_colonies(&mut self, count: i32) -> u32 {
		resize_array(
			&mut self.colonies,
			&mut self.colony_count,
			count,
			Colony::new,
		)
	}

	/// CULT: each record nameless, a ratio of 1 to 1, 100 percent.
	pub fn resize_cultures(&mut self, count: i32) {
		resize_records(&mut self.cultures, &mut self.culture_count, count, || {
			let mut r = Culture::default();
			r.unread = 0;
			r.name.assign_padded(b"");
			r.propaganda_chance = 0;
			r.ratio_numerator = 1;
			r.ratio_denominator = 1;
			r.ratio_percent = 100;
			r.initial_resistance_chance = 0;
			r.continued_resistance_chance = 0;
			r
		});
	}

	/// DIFF: each record nameless and of no effect but a cost factor,
	/// quelled citizens of 1 and the percentages 100.
	pub fn resize_difficulties(&mut self, count: i32) {
		resize_records(
			&mut self.difficulties,
			&mut self.difficulty_count,
			count,
			|| {
				let mut r = Difficulty::default();
				r.unread = 0;
				r.name.assign_padded(b"");
				r.content_citizens = 0;
				r.max_government_transition = 0;
				r.ai_defensive_start_units = 0;
				r.ai_offensive_start_units = 0;
				r.extra_start_unit_1 = 0;
				r.extra_start_unit_2 = 0;
				r.additional_free_support = 0;
				r.bonus_per_city = 0;
				r.barbarian_attack_bonus = 0;
				r.cost_factor = 1;
				r.optimal_cities_percent = 100;
				r.ai_trade_rate = 100;
				r.corruption_percent = 100;
				r.quelled_citizens = 1;
				r
			},
		);
	}

	/// ERAS: each record nameless, its researchers cleared, and unknown_108
	/// 1.
	pub fn resize_eras(&mut self, count: i32) {
		resize_records(&mut self.eras, &mut self.era_count, count, || {
			let mut r = Era::default();
			r.unread = 0;
			r.unknown_108 = 1;
			r.name.assign_padded(b"");
			r.civilopedia_entry.assign_padded(b"");
			r.clear_researchers();
			r
		});
	}

	/// ESPN: each record without text, performed by none and free.
	pub fn resize_espionage(&mut self, count: i32) {
		resize_records(
			&mut self.espionage,
			&mut self.espionage_count,
			count,
			|| {
				let mut r = Espionage::default();
				r.unread = 0;
				r.description.assign_padded(b"");
				r.name.assign_padded(b"");
				r.civilopedia_entry.assign_padded(b"");
				r.performed_by = 0;
				r.base_cost = 0;
				r
			},
		);
	}

	/// EXPR: each record nameless, of 1 hit point and no retreat bonus.
	pub fn resize_experience(&mut self, count: i32) {
		resize_records(
			&mut self.experience,
			&mut self.experience_count,
			count,
			|| {
				let mut r = Experience::default();
				r.unread = 0;
				r.name.assign_padded(b"");
				r.base_hit_points = 1;
				r.retreat_bonus = 0;
				r
			},
		);
	}

	/// LEAD: as CITY's.
	pub fn resize_leaders(&mut self, count: i32) -> u32 {
		resize_array(
			&mut self.leaders,
			&mut self.leader_count,
			count,
			Leader::new,
		)
	}

	/// SLOC: as CLNY's.
	pub fn resize_start_locations(&mut self, count: i32) -> u32 {
		resize_array(
			&mut self.start_locations,
			&mut self.start_location_count,
			count,
			StartLocation::new,
		)
	}

	/// UNIT: as CLNY's.
	pub fn resize_units(&mut self, count: i32) -> u32 {
		resize_array(&mut self.units, &mut self.unit_count, count, Unit::new)
	}

	/// TFRM: each record by its constructor.
	pub fn resize_worker_jobs(&mut self, count: i32) {
		resize_records(
			&mut self.worker_jobs,
			&mut self.worker_job_count,
			count,
			WorkerJob::new,
		);
	}

	/// WSIZ: each record nameless, 100 by 100 for 8 civilizations 1 apart,
	/// 16 cities and a tech rate of 1000.
	pub fn resize_world_sizes(&mut self, count: i32) {
		resize_records(
			&mut self.world_sizes,
			&mut self.world_size_count,
			count,
			|| {
				let mut r = WorldSize::default();
				r.unread = 0;
				r.optimal_cities = 16;
				r.tech_rate = 1000;
				r.name.assign_padded(b"");
				r.height = 100;
				r.civ_distance = 1;
				r.civ_count = 8;
				r.width = 100;
				r
			},
		);
	}
}

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn resizes() {
		let mut s = Scenario::default();
		s.resize_difficulties(2);
		let d = &s.difficulties.as_ref().unwrap()[1];
		assert_eq!(
			(d.cost_factor, d.ai_trade_rate, d.quelled_citizens),
			(1, 100, 1)
		);
		assert_eq!(s.resize_cities(2), 2);
		let c = &s.cities.as_ref().unwrap()[0];
		assert_eq!((c.owner_type, c.size, c.x, c.border_level), (2, 1, -1, 1));
		assert_eq!(s.resize_units(0), 0);
		assert!(s.units.is_none());
		s.resize_world_sizes(-1);
		assert_eq!((s.world_sizes.is_none(), s.world_size_count), (true, -1));
	}
}
