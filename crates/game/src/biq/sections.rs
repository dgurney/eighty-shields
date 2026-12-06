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
use civ3_base::crt::streams::fread;
use civ3_core::process::debug_output;
use civ3_engine::graphics::snippets::{text_param_int, text_param_string};

use crate::biq::difficulty::Difficulty;
use crate::biq::espionage::Espionage;
use crate::biq::records::{read_record, record_at};
use crate::biq::version::Version;
use crate::biq::worker_job::WorkerJob;
use crate::biq::world_size::WorldSize;
use crate::game::clamp_int;
use crate::labels;
use crate::scenario::Scenario;
use crate::state::Cx;

civ3_base::string!(str_bic_error_espn = b"BIC_ERROR_ESPN");
civ3_base::string!(str_bic_error_tfrm = b"BIC_ERROR_TFRM");
civ3_base::string!(str_bic_error_wsiz = b"BIC_ERROR_WSIZ");
civ3_base::string!(str_diff_2_06 = b"[Scenario::loadDIFF()]: Setting up data added in v2.06\n");
civ3_base::string!(str_diff_2_07 = b"[Scenario::loadDIFF()]: Setting up data added in v2.07\n");
civ3_base::string!(str_diff_3_06 = b"[Scenario::loadDIFF()]: Setting up data added in v3.06\n");
civ3_base::string!(str_espn_2_10 = b"[Scenario::loadESPN()]: Setting up data added in v2.10\n");
civ3_base::string!(str_rule_12_05 = b"[Scenario::loadRULE()]: Setting up data added in v.12.05\n");
civ3_base::string!(str_rule_2_09 = b"[Scenario::loadRULE()]: Setting up data added in v2.09\n");
civ3_base::string!(str_tfrm_11_15 = b"[Scenario::loadTFRM()]: Setting up data added in v11.15\n");
civ3_base::string!(str_tfrm_airfield = b"TFRM_Airfield");
civ3_base::string!(str_tfrm_outpost = b"TFRM_Outpost");
civ3_base::string!(str_tfrm_radar_tower = b"TFRM_Radar_Tower");
civ3_base::string!(str_unit_11_07 = b"[Scenario::loadUNIT()]: Setting up data added in v11.07\n");

/// The section's tag and count, `fread(&x, 4, 1, f)` each into a local of
/// 0, which a file that ends first leaves. Returns the count.
pub(crate) fn read_header(file: &mut CrtFile) -> u32 {
	let mut tag = [0u8; 4];
	let mut count = [0u8; 4];
	fread(&mut tag, 4, 1, file);
	fread(&mut count, 4, 1, file);
	u32::from_le_bytes(count)
}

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
	field: fn(&mut Difficulty) -> &mut i32,
	value: i32,
}

/// The DIFF records that the fix-ups of files before 2.06, 2.07 and 3.06
/// set: the levels of a game of six (Chieftain to Emperor, then Deity) at
/// their indices in Conquests' eight, which leaves Demigod's alone.
const old_levels: [u32; 6] = [0, 1, 2, 3, 4, 6];

fn max_government_transition(d: &mut Difficulty) -> &mut i32 {
	&mut d.max_government_transition
}
fn ai_defensive_start_units(d: &mut Difficulty) -> &mut i32 {
	&mut d.ai_defensive_start_units
}
fn ai_offensive_start_units(d: &mut Difficulty) -> &mut i32 {
	&mut d.ai_offensive_start_units
}
fn extra_start_unit_1(d: &mut Difficulty) -> &mut i32 {
	&mut d.extra_start_unit_1
}
fn extra_start_unit_2(d: &mut Difficulty) -> &mut i32 {
	&mut d.extra_start_unit_2
}
fn additional_free_support(d: &mut Difficulty) -> &mut i32 {
	&mut d.additional_free_support
}
fn bonus_per_city(d: &mut Difficulty) -> &mut i32 {
	&mut d.bonus_per_city
}

const fn clamped(record: u32, field: fn(&mut Difficulty) -> &mut i32, value: i32) -> Clamped {
	Clamped {
		record,
		field,
		value,
	}
}

/// The clamped fields of the 2.06 fix-up, in the original's order.
const clamped_2_06: [Clamped; 38] = [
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
			if !read_record(
				&mut self.difficulties,
				i as u32 as usize,
				file,
				|r, file| {
					r.read(file);
				},
			) {
				break;
			}
		}
		let version = Version::of(self);
		let difficulties = &mut self.difficulties;
		let mut set = |record: u32, value: &dyn Fn(&mut Difficulty)| {
			if let Some(r) = record_at(difficulties, record as usize) {
				value(r);
			}
		};
		if version.unrounded_below(2.06) {
			debug_output(str_diff_2_06.get());
			for k in &clamped_2_06 {
				let value = clamp_int(k.value, 0, 100);
				set(k.record, &|r| *(k.field)(r) = value);
			}
			const support: [[i32; 2]; 2] = [[8, 2], [16, 4]];
			set(4, &|r| r.additional_free_support = support[0][0]);
			set(4, &|r| r.bonus_per_city = support[0][1]);
			set(6, &|r| r.additional_free_support = support[1][0]);
			set(6, &|r| r.bonus_per_city = support[1][1]);
			const barbarians: [i32; 6] = [800, 400, 200, 100, 50, 0];
			const cost: [i32; 6] = [20, 12, 10, 9, 8, 6];
			for k in 0..6 {
				set(old_levels[k], &|r| r.barbarian_attack_bonus = barbarians[k]);
			}
			for k in 0..6 {
				set(old_levels[k], &|r| r.cost_factor = cost[k]);
			}
		}
		if version.below(2.07) {
			debug_output(str_diff_2_07.get());
			const optimal: [i32; 6] = [100, 94, 88, 81, 75, 69];
			for k in 0..6 {
				set(old_levels[k], &|r| r.optimal_cities_percent = optimal[k]);
			}
		}
		if version.below(3.06) {
			debug_output(str_diff_3_06.get());
			for k in 0..6 {
				set(old_levels[k], &|r| r.ai_trade_rate = 110 + 10 * k as i32);
			}
		}
	}

	/// ESPN: the records, then for a file before 2.10 the base costs of the
	/// nine missions.
	pub fn read_espionage(cx: &mut Cx<'_>, file: &mut CrtFile) {
		let count = read_header(file);
		if count != Espionage::expected_count as u32 {
			count_error(cx, Espionage::expected_count, str_bic_error_espn.get());
		}
		let s = &mut *cx.gs.scenario;
		s.resize_espionage(count as i32);
		for i in 0..s.espionage_count {
			if !read_record(&mut s.espionage, i as u32 as usize, file, |r, file| {
				r.read(file);
			}) {
				break;
			}
		}
		if Version::of(s).unrounded_below(2.10) {
			debug_output(str_espn_2_10.get());
			const costs: [i32; 9] = [20, 10, 10, 1, 60, 10, 100, 10, 80];
			for (k, &cost) in costs.iter().enumerate() {
				if let Some(r) = record_at(&mut s.espionage, k) {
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
		let version = Version::of(self);
		let r = &mut self.rules;
		if version.unrounded_below(2.09) {
			debug_output(str_rule_2_09.get());
			r.future_tech_cost = 400;
			r.min_research_turns = 4;
			r.max_research_turns = 40;
			r.golden_age_turns = 20;
			r.border_factor = 10;
		}
		if version.below(12.05) {
			debug_output(str_rule_12_05.get());
			r.upgrade_cost = 4;
		}
	}

	/// TFRM: the array resized to 13 jobs, unless the file has more, which
	/// only shows an error, then the file's count of records (past the array
	/// if it has more), and for a file before 11.15 of ten jobs, the
	/// airfield, radar tower and outpost added at 9 to 11.
	pub fn read_worker_jobs(cx: &mut Cx<'_>, file: &mut CrtFile) {
		let count = read_header(file);
		if count as i32 > WorkerJob::count {
			count_error(cx, WorkerJob::count, str_bic_error_tfrm.get());
		} else {
			cx.gs.scenario.resize_worker_jobs(WorkerJob::count);
		}
		let s = &mut *cx.gs.scenario;
		for i in 0..count as i32 {
			if !read_record(&mut s.worker_jobs, i as u32 as usize, file, |r, file| {
				r.read(file);
			}) {
				break;
			}
		}
		if Version::of(s).unrounded_below(11.15) {
			debug_output(str_tfrm_11_15.get());
			if count == WorkerJob::count_before_11_15 as u32 {
				add_job(cx, WorkerJob::airfield, str_tfrm_airfield.get(), 58);
				add_job(cx, WorkerJob::radar_tower, str_tfrm_radar_tower.get(), 64);
				add_job(cx, WorkerJob::outpost, str_tfrm_outpost.get(), 1);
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
			let mut human = 0;
			if !read_record(&mut self.leaders, i as u32 as usize, file, |r, file| {
				r.read(file);
				human = r.human;
			}) {
				break;
			}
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
			if !read_record(&mut self.units, i as u32 as usize, file, |r, file| {
				r.read(file);
			}) {
				break;
			}
		}
		if Version::of(self).unrounded_below(11.07) {
			debug_output(str_unit_11_07.get());
			for i in 0..self.unit_count {
				if let Some(u) = record_at(&mut self.units, i as u32 as usize) {
					let name = u.name;
					u.custom_name.assign_padded(name.view());
					u.name.assign_padded(b"");
				}
			}
		}
	}

	/// WSIZ: the records, after an error for a count other than 5.
	pub fn read_world_sizes(cx: &mut Cx<'_>, file: &mut CrtFile) {
		let count = read_header(file);
		if count != WorldSize::expected_count as u32 {
			count_error(cx, WorldSize::expected_count, str_bic_error_wsiz.get());
		}
		let s = &mut *cx.gs.scenario;
		s.resize_world_sizes(count as i32);
		for i in 0..s.world_size_count {
			if !read_record(&mut s.world_sizes, i as u32 as usize, file, |r, file| {
				r.read(file);
			}) {
				break;
			}
		}
	}
}

/// One of the jobs: its label's name and order, its civilopedia entry, its
/// turns (the airfield's clamped as the editor's setter does [guess]) and
/// required tech. A label the text buffer does not hold is empty.
fn add_job(cx: &mut Cx<'_>, index: i32, entry: &[u8], tech: i32) {
	let label = |k: i32| -> Vec<u8> {
		let at = labels::worker_jobs + 4 * (2 * (index - WorkerJob::airfield) + k) as u32;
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
	job.turns = if index == WorkerJob::airfield {
		clamp_int(1, 1, 1000)
	} else {
		1
	};
	job.required_tech = tech;
	for k in 0..2 {
		job.required_resources[k] = -1;
	}
	job.order.assign_padded(&order);
}
