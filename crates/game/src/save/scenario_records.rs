//! The scenario's look-up of a section's record by its tag and index, which
//! the map's slot query_scenario_data hands on to the game's scenario; and its
//! addition of a start location (SLOC). A record is named by its index in
//! its section, the original's pointer to it.

use civ3_base::fourcc;

use crate::biq::map_objects::StartLocationInfo;
use crate::biq::records::{new_block, record_at};
use crate::scenario::Scenario;

/// A section's tag and its count of records, selected by its BIQ tag.
fn sections(scenario: &Scenario) -> [(u32, i32); 20] {
	[
		(fourcc(b"BLDG"), scenario.building_count),
		(fourcc(b"CITY"), scenario.city_count),
		(fourcc(b"CLNY"), scenario.colony_count),
		(fourcc(b"CTZN"), scenario.citizen_count),
		(fourcc(b"CULT"), scenario.culture_count),
		(fourcc(b"DIFF"), scenario.difficulty_count),
		(fourcc(b"ERAS"), scenario.era_count),
		(fourcc(b"ESPN"), scenario.espionage_count),
		(fourcc(b"EXPR"), scenario.experience_count),
		(fourcc(b"GOOD"), scenario.resource_count),
		(fourcc(b"GOVT"), scenario.government_count),
		(fourcc(b"LEAD"), scenario.leader_count),
		(fourcc(b"PRTO"), scenario.unit_type_count),
		(fourcc(b"RACE"), scenario.civilization_count),
		(fourcc(b"SLOC"), scenario.start_location_count),
		(fourcc(b"TECH"), scenario.tech_count),
		(fourcc(b"TFRM"), scenario.worker_job_count),
		(fourcc(b"TERR"), scenario.terrain_count),
		(fourcc(b"UNIT"), scenario.unit_count),
		(fourcc(b"WSIZ"), scenario.world_size_count),
	]
}

/// The one record of the sections of one: VER#, GAME and RULE in the
/// scenario, WCHR and WMAP the map's.
const SINGLES: [u32; 5] = [
	fourcc(b"VER#"),
	fourcc(b"GAME"),
	fourcc(b"RULE"),
	fourcc(b"WCHR"),
	fourcc(b"WMAP"),
];

impl Scenario {
	/// A section's record by its tag and index: its index to `out` (none past
	/// the count, and none for any index below 0, a count's ask, the single
	/// records' too; a single record's for any other index), and the
	/// section's count (1 for a section of one record, -1 for an unknown
	/// tag). TILE's are the map's tiles, CONT's its landmasses, of the map's
	/// count of them.
	pub fn query_scenario_data(&self, tag: u32, index: i32, out: Option<&mut Option<i32>>) -> i32 {
		let mut count = -1;
		let mut found = None;
		let asks = out.is_some();
		let mut pick = |n: i32| {
			count = n;
			if index <= -1 || !asks {
				return;
			}
			found = if index >= n { None } else { Some(index) };
		};
		for (section, n) in sections(self) {
			if tag == section {
				pick(n);
			}
		}
		if tag == fourcc(b"TILE") {
			pick(i32::from(self.map.tile_count));
		}
		if tag == fourcc(b"CONT") {
			pick(self.map.continent_count());
		}
		if SINGLES.contains(&tag) {
			count = 1;
			found = Some(0);
		}
		if let Some(out) = out {
			*out = if index <= -1 { None } else { found };
		}
		count
	}

	/// The array made anew of one more record (new[], each constructed), the
	/// old records copied into it and the old array destroyed and deleted,
	/// then `from` copied last.
	pub fn add_start_location(&mut self, from: &StartLocationInfo) {
		let n = self.start_location_count + 1;
		// An array the heap refuses is none, its count kept, where the
		// original copies through null (biq::records::new_block).
		let Some(mut array) = new_block(n.max(0) as u32, StartLocationInfo::new()) else {
			self.start_locations = None;
			self.start_location_count += 1;
			return;
		};
		// The old records the array has (none of an array the heap refused,
		// its count kept: biq::records::record_at).
		for i in 0..self.start_location_count.max(0) as usize {
			if let (Some(to), Some(old)) =
				(array.get_mut(i), record_at(&mut self.start_locations, i))
			{
				*to = *old;
			}
		}
		self.start_locations = None;
		if let Some(last) = array.get_mut(self.start_location_count as usize) {
			*last = *from;
		}
		self.start_locations = Some(array);
		self.start_location_count += 1;
	}
}
