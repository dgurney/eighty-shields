//! The scenario's readers of the other sections that the loader calls:
//! DIFF, ESPN, LEAD, RULE, TFRM, UNIT and WSIZ. Each reads its section's tag
//! and count, resizes its array to the count (TFRM's to 13), reads each
//! record, and sets up what files before some version lack, writing
//! records by their index without checking how many there are, as the
//! original does; here a record that the array does not have takes no
//! write, and one the file has past the array is read into a record of its
//! own (records::read_record).
//!
//! A count that the loader does not expect only shows an error: the popup's
//! parameters (the count expected and the scenario's path), then the error
//! box of its key.
//!
//! The version is computed as the originals do (version.rs) and compared
//! with each threshold; some keep it as a float first (`fst`) and compare
//! that after their first comparison.

use civ3_base::crt::CrtFile;
use civ3_core::process::debug_output;
use civ3_engine::graphics::snippets::{text_param_int, text_param_string};

use crate::biq::difficulty::DifficultyLevel;
use crate::biq::espionage::EspionageMission;
use crate::biq::reader::read_header;
use crate::biq::records::{read_record, record_at};
use crate::biq::version::ScenarioVersionInfo;
use crate::biq::worker_job::TerraformImprovement;
use crate::biq::world_size::WorldSize;
use crate::game::clamp_int;
use crate::labels;
use crate::scenario::Scenario;
use crate::state::Cx;

const STR_BIC_ERROR_ESPN: &[u8] = b"BIC_ERROR_ESPN";
const STR_BIC_ERROR_TFRM: &[u8] = b"BIC_ERROR_TFRM";
const STR_BIC_ERROR_WSIZ: &[u8] = b"BIC_ERROR_WSIZ";
const STR_DIFF_2_06: &[u8] = b"[Scenario::loadDIFF()]: Setting up data added in v2.06\n";
const STR_DIFF_2_07: &[u8] = b"[Scenario::loadDIFF()]: Setting up data added in v2.07\n";
const STR_DIFF_3_06: &[u8] = b"[Scenario::loadDIFF()]: Setting up data added in v3.06\n";
const STR_ESPN_2_10: &[u8] = b"[Scenario::loadESPN()]: Setting up data added in v2.10\n";
const STR_RULE_12_05: &[u8] = b"[Scenario::loadRULE()]: Setting up data added in v.12.05\n";
const STR_RULE_2_09: &[u8] = b"[Scenario::loadRULE()]: Setting up data added in v2.09\n";
const STR_TFRM_11_15: &[u8] = b"[Scenario::loadTFRM()]: Setting up data added in v11.15\n";
const STR_TFRM_AIRFIELD: &[u8] = b"TFRM_Airfield";
const STR_TFRM_OUTPOST: &[u8] = b"TFRM_Outpost";
const STR_TFRM_RADAR_TOWER: &[u8] = b"TFRM_Radar_Tower";
const STR_UNIT_11_07: &[u8] = b"[Scenario::loadUNIT()]: Setting up data added in v11.07\n";

/// The error of a count other than `expected`: the popup's parameters (the
/// count expected and the scenario's path), then the error box of `key`.
pub(crate) fn count_error(cx: &mut Cx<'_>, expected: i32, key: &[u8]) {
	text_param_int(cx.es, 0, expected);
	let path = cx.gs.scenario.load_path;
	text_param_string(cx.es, 0, path.view(), -1, -1);
	cx.ui.error(cx.gs, cx.es, key, 1);
}

/// A DIFF fix-up's value, clamped as the editor's setters do [guess].
struct Clamped {
	record: u32,
	field: fn(&mut DifficultyLevel) -> &mut i32,
	value: i32,
}

/// The DIFF records that the fix-ups of files before 2.06, 2.07 and 3.06
/// set: the levels of a game of six (Chieftain to Emperor, then Deity) at
/// their indices in Conquests' eight, which leaves Demigod's alone.
const OLD_LEVELS: [u32; 6] = [0, 1, 2, 3, 4, 6];

/// The 2.06 fix-up's additional free support and bonus per city of the
/// levels at 4 and 6 (Emperor and Deity).
const SUPPORT_2_06: [[i32; 2]; 2] = [[8, 2], [16, 4]];
/// The old levels' barbarian attack bonus and cost factor from 2.06,
/// optimal cities' percentage from 2.07.
const BARBARIANS_2_06: [i32; 6] = [800, 400, 200, 100, 50, 0];
const COST_2_06: [i32; 6] = [20, 12, 10, 9, 8, 6];
const OPTIMAL_2_07: [i32; 6] = [100, 94, 88, 81, 75, 69];
/// The missions' base costs from 2.10.
const ESPIONAGE_COSTS_2_10: [i32; 9] = [20, 10, 10, 1, 60, 10, 100, 10, 80];

fn max_government_transition(difficulty: &mut DifficultyLevel) -> &mut i32 {
	&mut difficulty.max_government_transition
}
fn ai_defensive_start_units(difficulty: &mut DifficultyLevel) -> &mut i32 {
	&mut difficulty.ai_defensive_start_units
}
fn ai_offensive_start_units(difficulty: &mut DifficultyLevel) -> &mut i32 {
	&mut difficulty.ai_offensive_start_units
}
fn extra_start_unit_1(difficulty: &mut DifficultyLevel) -> &mut i32 {
	&mut difficulty.extra_start_unit_1
}
fn extra_start_unit_2(difficulty: &mut DifficultyLevel) -> &mut i32 {
	&mut difficulty.extra_start_unit_2
}
fn additional_free_support(difficulty: &mut DifficultyLevel) -> &mut i32 {
	&mut difficulty.additional_free_support
}
fn bonus_per_city(difficulty: &mut DifficultyLevel) -> &mut i32 {
	&mut difficulty.bonus_per_city
}

const fn clamped(record: u32, field: fn(&mut DifficultyLevel) -> &mut i32, value: i32) -> Clamped {
	Clamped {
		record,
		field,
		value,
	}
}

/// The clamped fields of the 2.06 fix-up, in the original's order.
const CLAMPED_2_06: [Clamped; 38] = [
	clamped(0, max_government_transition, 0),
	clamped(1, max_government_transition, 0),
	clamped(2, max_government_transition, 0),
	clamped(3, max_government_transition, 4),
	clamped(4, max_government_transition, 3),
	clamped(6, max_government_transition, 2),
	clamped(0, ai_defensive_start_units, 0),
	clamped(0, ai_offensive_start_units, 0),
	clamped(0, extra_start_unit_1, 0),
	clamped(0, extra_start_unit_2, 0),
	clamped(1, ai_defensive_start_units, 0),
	clamped(1, ai_offensive_start_units, 0),
	clamped(1, extra_start_unit_1, 0),
	clamped(1, extra_start_unit_2, 0),
	clamped(2, ai_defensive_start_units, 0),
	clamped(2, ai_offensive_start_units, 0),
	clamped(2, extra_start_unit_1, 0),
	clamped(2, extra_start_unit_2, 0),
	clamped(3, ai_defensive_start_units, 1),
	clamped(3, ai_offensive_start_units, 0),
	clamped(3, extra_start_unit_1, 0),
	clamped(3, extra_start_unit_2, 0),
	clamped(4, ai_defensive_start_units, 2),
	clamped(4, ai_offensive_start_units, 1),
	clamped(4, extra_start_unit_1, 0),
	clamped(4, extra_start_unit_2, 0),
	clamped(6, ai_defensive_start_units, 3),
	clamped(6, ai_offensive_start_units, 2),
	clamped(6, extra_start_unit_1, 1),
	clamped(6, extra_start_unit_2, 1),
	clamped(0, additional_free_support, 0),
	clamped(0, bonus_per_city, 0),
	clamped(1, additional_free_support, 0),
	clamped(1, bonus_per_city, 0),
	clamped(2, additional_free_support, 0),
	clamped(2, bonus_per_city, 0),
	clamped(3, additional_free_support, 4),
	clamped(3, bonus_per_city, 1),
];

impl Scenario {
	/// DIFF: the records, then the fix-ups of files before 2.06, 2.07 and
	/// 3.06, which set the old levels' unit and support numbers, barbarian
	/// bonus and cost factor, their optimal cities and their AI's trade rate.
	pub fn read_difficulties(&mut self, file: &mut CrtFile) {
		let count = read_header(file);
		self.resize_difficulties(count as i32);
		for i in 0..self.difficulty_count {
			read_record(&mut self.difficulties, i as usize, |r| r.read(file));
		}
		let version = ScenarioVersionInfo::of(self);
		let difficulties = &mut self.difficulties;
		let mut set = |record: u32, value: &dyn Fn(&mut DifficultyLevel)| {
			if let Some(r) = record_at(difficulties, record as usize) {
				value(r);
			}
		};
		if version.unrounded_below(2.06) {
			debug_output(STR_DIFF_2_06);
			for k in &CLAMPED_2_06 {
				let value = clamp_int(k.value, 0, 100);
				set(k.record, &|r| *(k.field)(r) = value);
			}
			for (record, [support, per_city]) in [4, 6].into_iter().zip(SUPPORT_2_06) {
				set(record, &|r| r.additional_free_support = support);
				set(record, &|r| r.bonus_per_city = per_city);
			}
			for (record, bonus) in OLD_LEVELS.into_iter().zip(BARBARIANS_2_06) {
				set(record, &|r| r.barbarian_attack_bonus = bonus);
			}
			for (record, cost) in OLD_LEVELS.into_iter().zip(COST_2_06) {
				set(record, &|r| r.cost_factor = cost);
			}
		}
		if version.below(2.07) {
			debug_output(STR_DIFF_2_07);
			for (record, percent) in OLD_LEVELS.into_iter().zip(OPTIMAL_2_07) {
				set(record, &|r| r.optimal_cities_percent = percent);
			}
		}
		if version.below(3.06) {
			debug_output(STR_DIFF_3_06);
			for (record, rate) in OLD_LEVELS.into_iter().zip((110..).step_by(10)) {
				set(record, &|r| r.ai_trade_rate = rate);
			}
		}
	}

	/// ESPN: the records, then for a file before 2.10 the base costs of the
	/// nine missions.
	pub fn read_espionage(cx: &mut Cx<'_>, file: &mut CrtFile) {
		let count = read_header(file);
		if count != EspionageMission::EXPECTED_COUNT as u32 {
			count_error(cx, EspionageMission::EXPECTED_COUNT, STR_BIC_ERROR_ESPN);
		}
		let scenario = &mut *cx.gs.scenario;
		scenario.resize_espionage(count as i32);
		for i in 0..scenario.espionage_count {
			read_record(&mut scenario.espionage, i as usize, |r| r.read(file));
		}
		if ScenarioVersionInfo::of(scenario).unrounded_below(2.10) {
			debug_output(STR_ESPN_2_10);
			for (k, cost) in ESPIONAGE_COSTS_2_10.into_iter().enumerate() {
				if let Some(r) = record_at(&mut scenario.espionage, k) {
					r.base_cost = cost;
				}
			}
		}
	}

	/// RULE: the object reset and its record read, then the fix-ups of files
	/// before 2.09 (the culture and research numbers) and before 12.05 (the
	/// upgrade cost).
	pub fn read_rules(&mut self, file: &mut CrtFile) {
		read_header(file);
		self.rules.reset();
		self.rules.read(file);
		let version = ScenarioVersionInfo::of(self);
		let r = &mut self.rules;
		if version.unrounded_below(2.09) {
			debug_output(STR_RULE_2_09);
			r.future_tech_cost = 400;
			r.min_research_turns = 4;
			r.max_research_turns = 40;
			r.golden_age_turns = 20;
			r.border_factor = 10;
		}
		if version.below(12.05) {
			debug_output(STR_RULE_12_05);
			r.upgrade_cost = 4;
		}
	}

	/// TFRM: the array resized to 13 jobs, unless the file has more, which
	/// only shows an error, then the file's count of records (past the array
	/// if it has more), and for a file before 11.15 of ten jobs, the
	/// airfield, radar tower and outpost added at 9 to 11.
	pub fn read_worker_jobs(cx: &mut Cx<'_>, file: &mut CrtFile) {
		let count = read_header(file);
		if count as i32 > TerraformImprovement::COUNT {
			count_error(cx, TerraformImprovement::COUNT, STR_BIC_ERROR_TFRM);
		} else {
			cx.gs
				.scenario
				.resize_worker_jobs(TerraformImprovement::COUNT);
		}
		let scenario = &mut *cx.gs.scenario;
		for i in 0..count as i32 {
			read_record(&mut scenario.worker_jobs, i as usize, |r| r.read(file));
		}
		if ScenarioVersionInfo::of(scenario).unrounded_below(11.15) {
			debug_output(STR_TFRM_11_15);
			if count == TerraformImprovement::COUNT_BEFORE_11_15 as u32 {
				add_job(cx, TerraformImprovement::AIRFIELD, STR_TFRM_AIRFIELD, 58);
				add_job(
					cx,
					TerraformImprovement::RADAR_TOWER,
					STR_TFRM_RADAR_TOWER,
					64,
				);
				add_job(cx, TerraformImprovement::OUTPOST, STR_TFRM_OUTPOST, 1);
			}
		}
	}

	/// The players': the records, the first human one noted, and if there
	/// are records but none is human the first made human (through the
	/// array, as the original does for a negative count too: a count other
	/// than 0; a negative count leaves no array, whose first record the
	/// original writes through null, and here nothing is written).
	pub fn read_leaders(&mut self, file: &mut CrtFile) {
		let count = read_header(file);
		self.resize_leaders(count as i32);
		self.first_human_player = -1;
		for i in 0..self.leader_count {
			let human = read_record(&mut self.leaders, i as usize, |r| {
				r.read(file);
				r.human
			});
			if human != 0 && self.first_human_player == -1 {
				self.first_human_player = i;
			}
		}
		if self.leader_count != 0 && self.first_human_player == -1 {
			if let Some(r) = record_at(&mut self.leaders, 0) {
				r.human = 1;
			}
			self.first_human_player = 0;
		}
	}

	/// The units': the records, then for a file before 11.07 each unit's
	/// name moved to its custom name.
	pub fn read_units(&mut self, file: &mut CrtFile) {
		let count = read_header(file);
		self.resize_units(count as i32);
		for i in 0..self.unit_count {
			read_record(&mut self.units, i as usize, |r| r.read(file));
		}
		if ScenarioVersionInfo::of(self).unrounded_below(11.07) {
			debug_output(STR_UNIT_11_07);
			for i in 0..self.unit_count {
				if let Some(u) = record_at(&mut self.units, i as usize) {
					let name = u.name;
					u.custom_name.assign_padded(name.view());
					u.name.assign_padded(b"");
				}
			}
		}
	}

	pub fn read_world_sizes(cx: &mut Cx<'_>, file: &mut CrtFile) {
		let count = read_header(file);
		let legacy = WorldSize::LEGACY_COUNT as u32;
		if count < legacy || (count > legacy && cx.gs.scenario.version.major != 13) {
			count_error(cx, WorldSize::LEGACY_COUNT, STR_BIC_ERROR_WSIZ);
		}
		let scenario = &mut *cx.gs.scenario;
		scenario.resize_world_sizes(count as i32);
		for i in 0..scenario.world_size_count {
			read_record(&mut scenario.world_sizes, i as usize, |r| r.read(file));
		}
	}
}

/// One of the jobs: its label's name and order, its civilopedia entry, one
/// turn, its required tech and no resources. A label the text buffer does
/// not hold is empty.
fn add_job(cx: &mut Cx<'_>, index: i32, entry: &[u8], tech: i32) {
	let label = |k: i32| -> Vec<u8> {
		let at =
			labels::WORKER_JOBS + 4 * (2 * (index - TerraformImprovement::AIRFIELD) + k) as u32;
		crate::state::labels::get(cx.gs, cx.es, at)
			.unwrap_or_default()
			.to_vec()
	};
	let name = label(0);
	let order = label(1);
	let Some(job) = record_at(&mut cx.gs.scenario.worker_jobs, index as usize) else {
		return;
	};
	job.name.assign_padded(&name);
	job.civilopedia_entry.assign_padded(entry);
	job.turns = 1;
	job.required_tech = tech;
	job.required_resources = [-1; 2];
	job.order.assign_padded(&order);
}
