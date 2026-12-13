//! The scenario's resize functions of the other sections: each frees its
//! section's array and allocates `count` records again, constructing them,
//! and stores the count as given, even when it is not positive or the
//! allocation fails. The compiler folds the CULT records' ratio to 100.
//!
//! Their records are constructed inline (TFRM's by its constructor). Those
//! of LEAD and the map's sections, whose records have destructors, make
//! their arrays with the C runtime's array iterators (records.rs).

use crate::biq::culture::CulturalOpinion;
use crate::biq::difficulty::DifficultyLevel;
use crate::biq::era::Era;
use crate::biq::espionage::EspionageMission;
use crate::biq::experience::ExperienceLevel;
use crate::biq::leader::LeaderInfo;
use crate::biq::map_objects::{CityInfo, ColonyInfo, StartLocationInfo, UnitInfo};
use crate::biq::records::{resize_array, resize_records};
use crate::biq::worker_job::TerraformImprovement;
use crate::biq::world_size::WorldSize;
use crate::scenario::Scenario;

impl Scenario {
	/// CITY: the records destroyed and constructed by the array iterators.
	pub fn resize_cities(&mut self, count: i32) {
		resize_array(&mut self.cities, &mut self.city_count, count, CityInfo::new);
	}

	/// CLNY: as CITY's; its destructor does nothing (the original's
	/// iterator calls an empty function, 0x005f9920, for each).
	pub fn resize_colonies(&mut self, count: i32) {
		resize_array(
			&mut self.colonies,
			&mut self.colony_count,
			count,
			ColonyInfo::new,
		);
	}

	/// CULT: each record nameless, a ratio of 1 to 1, 100 percent.
	pub fn resize_cultures(&mut self, count: i32) {
		resize_records(&mut self.cultures, &mut self.culture_count, count, || {
			CulturalOpinion {
				ratio_numerator: 1,
				ratio_denominator: 1,
				ratio_percent: 100,
				..CulturalOpinion::default()
			}
		});
	}

	/// DIFF: each record nameless and of no effect but a cost factor,
	/// quelled citizens of 1 and the percentages 100.
	pub fn resize_difficulties(&mut self, count: i32) {
		resize_records(
			&mut self.difficulties,
			&mut self.difficulty_count,
			count,
			|| DifficultyLevel {
				cost_factor: 1,
				optimal_cities_percent: 100,
				ai_trade_rate: 100,
				corruption_percent: 100,
				quelled_citizens: 1,
				..DifficultyLevel::default()
			},
		);
	}

	/// Older ERAS records leave the Conquests marker at its constructor value.
	pub fn resize_eras(&mut self, count: i32) {
		resize_records(&mut self.eras, &mut self.era_count, count, || Era {
			conquests_marker: 1,
			..Era::default()
		});
	}

	/// ESPN: each record without text, performed by none and free.
	pub fn resize_espionage(&mut self, count: i32) {
		resize_records(
			&mut self.espionage,
			&mut self.espionage_count,
			count,
			EspionageMission::default,
		);
	}

	/// EXPR: each record nameless, of 1 hit point and no retreat bonus.
	pub fn resize_experience(&mut self, count: i32) {
		resize_records(
			&mut self.experience,
			&mut self.experience_count,
			count,
			|| ExperienceLevel {
				base_hit_points: 1,
				..ExperienceLevel::default()
			},
		);
	}

	/// LEAD: as CITY's.
	pub fn resize_leaders(&mut self, count: i32) {
		resize_array(
			&mut self.leaders,
			&mut self.leader_count,
			count,
			LeaderInfo::new,
		);
	}

	/// SLOC: as CLNY's.
	pub fn resize_start_locations(&mut self, count: i32) {
		resize_array(
			&mut self.start_locations,
			&mut self.start_location_count,
			count,
			StartLocationInfo::new,
		);
	}

	/// UNIT: as CLNY's.
	pub fn resize_units(&mut self, count: i32) {
		resize_array(&mut self.units, &mut self.unit_count, count, UnitInfo::new);
	}

	/// TFRM: each record by its constructor.
	pub fn resize_worker_jobs(&mut self, count: i32) {
		resize_records(
			&mut self.worker_jobs,
			&mut self.worker_job_count,
			count,
			TerraformImprovement::new,
		);
	}

	/// WSIZ: each record nameless, 100 by 100 for 8 civilizations 1 apart,
	/// 16 cities and a tech rate of 1000.
	pub fn resize_world_sizes(&mut self, count: i32) {
		resize_records(
			&mut self.world_sizes,
			&mut self.world_size_count,
			count,
			|| WorldSize {
				optimal_cities: 16,
				tech_rate: 1000,
				height: 100,
				civ_distance: 1,
				civ_count: 8,
				width: 100,
				..WorldSize::default()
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
		s.resize_cities(2);
		let c = &s.cities.as_ref().unwrap()[0];
		assert_eq!((c.owner_type, c.size, c.x, c.border_level), (2, 1, -1, 1));
		s.resize_units(0);
		assert!(s.units.is_none());
		s.resize_world_sizes(-1);
		assert_eq!((s.world_sizes.is_none(), s.world_size_count), (true, -1));
	}
}
