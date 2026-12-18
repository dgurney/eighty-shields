//! The scenario's load and what goes with it (`scenario_load`): the BIQ
//! data emptied, a scenario or the default rules loaded through the load
//! sequence (`biq::scenario_file`), the interface's art and texts read anew
//! after it, and the "BIC " record's size. The section masks that the load
//! sequence and the BIQ file's write take are the functions' own arrays.

use civ3_base::literals::image_strings::ANSI_EMPTY;
use civ3_base::literals::source::{STR_CIV3F_BIX, STR_CONQUESTS_BIQ};
use civ3_base::symbols::globals;

use crate::audio_policy::interface_sound_load;
use crate::biq::flavor::GameFlavor;
use crate::biq::leader::LeaderInfo;
use crate::biq::records::record_at;
use crate::engine::dataio::BlockOwner;
use crate::engine::text::text_fields::init_new_labels;
use crate::prefs;
use crate::scenario::{SCENARIO_BLOCK, Scenario};
use crate::scenario_load::RulesHeader;
use crate::source_literals::STR_LATEST_SCENARIO;
use crate::state::{Cx, GameState};

mod source_literals {
	pub const STR_FDT_PREFS: &[u8] = b"FDTPrefs";
}

const NONE: u32 = 0xffff_ffff;
// The cursor while the scenario loads (IDC_WAIT).
const IDC_WAIT: u32 = 32514;
// The steps of the load's progress bar, which the art's read advances.
const LOAD_STEPS: u32 = 0xd;
// The masks' words (the load sequence's and the BIQ file's write's).
const MASK_WORDS: usize = 5;

/// The scenario's sections emptied, in the original's order, each by its
/// resize to 0.
fn empty_rules_sections(scenario: &mut Scenario) {
	scenario.resize_buildings(0);
	scenario.resize_citizens(0);
	scenario.resize_cultures(0);
	scenario.resize_difficulties(0);
	scenario.resize_eras(0);
	scenario.resize_espionage(0);
	scenario.resize_experience(0);
	scenario.resources_resize(0);
	scenario.resize_governments(0);
	scenario.unit_types_resize(0);
	scenario.resize_civilizations(0);
	scenario.resize_techs(0);
	scenario.resize_worker_jobs(0);
	scenario.terrains_resize(0);
	scenario.resize_world_sizes(0);
}

fn empty_map_sections(scenario: &mut Scenario) {
	scenario.resize_start_locations(0);
	scenario.resize_cities(0);
	scenario.resize_units(0);
	scenario.resize_colonies(0);
}

/// The default rules that the scenario has are those it loaded last.
fn rules_current(scenario: &Scenario) -> bool {
	scenario.loaded != 0
		&& scenario.rules_kind != 0
		&& scenario.default_rules_kind == scenario.rules_kind
}

/// The BIQ file's write's mask of the sections to write: all but the second
/// word's (the map's), and none of the first where the rules are current.
fn write_mask(scenario: &Scenario, mask: &mut [u32; MASK_WORDS]) {
	for word in mask.iter_mut() {
		*word = NONE;
	}
	mask[1] = 0;
	if rules_current(scenario) {
		mask[0] = 0;
	}
}

fn write_biq(cx: &mut Cx<'_>, mask: &mut [u32; MASK_WORDS]) {
	let path = cx.es.bic_out_tmp_name.get();
	Scenario::write_file(cx.gs, path, *mask);
}

fn progress(cx: &mut Cx<'_>, step: u32) {
	cx.ui.progress(cx.gs, cx.es, step, b"");
}

/// The leaders, the setup and the map's sections emptied, as both the
/// set-up and the default rules' load do.
fn empty_players(scenario: &mut Scenario) {
	scenario.resize_leaders(0);
	scenario.first_human_player = -1;
	scenario.game_setup.reset();
	empty_map_sections(scenario);
}

/// How the loads end, where the rules were current before them and still
/// are (`current`): the BIQ file written where the folder is the same, else
/// the art read again (0x0059a760) keeping what it can; where they were
/// not, the art read anew.
fn after_load(cx: &mut Cx<'_>, current: bool, mask: &mut [u32; MASK_WORDS]) {
	if current && cx.gs.scenario.path_changed == 0 {
		if cx.ui.busy() {
			progress(cx, LOAD_STEPS);
		}
		write_mask(&cx.gs.scenario, mask);
		write_biq(cx, mask);
		return;
	}
	Scenario::init_scenario(cx, current);
}

impl Scenario {
	/// The "BIC " record's size (0x0059a270): its block from biq_size to the
	/// file's name, with its header, and the BIQ data's bytes.
	pub fn total_data_size(cx: &mut Cx<'_>) -> u32 {
		let scenario = &mut cx.gs.scenario;
		scenario
			.io
			.set_block_of(BlockOwner::Global(globals::SCENARIO), &SCENARIO_BLOCK);
		scenario
			.io
			.block_record_size()
			.wrapping_add(scenario.biq_size)
	}

	/// FLAV's object deleted and made anew (0x00595a70).
	pub fn init_flavors(cx: &mut Cx<'_>) {
		if cx.gs.scenario.flavors.is_some() {
			GameFlavor::delete_with(cx, true);
		}
		cx.gs.scenario.flavors = Some(GameFlavor::new(cx));
	}

	/// The BIQ data emptied (0x005940f0): no folder, every section's array and
	/// count none, FLAV's object made anew, GAME and RULE reset, VER# 12.8
	/// without a description or title, no section loaded, and no default rules.
	pub fn reset(cx: &mut Cx<'_>) {
		let scenario = &mut cx.gs.scenario;
		scenario.old_format = 0;
		scenario.set_scenario_folder(ANSI_EMPTY.get());
		scenario.biq_size = 0;
		empty_rules_sections(scenario);
		cx.gs.expanded_civs = None;
		cx.gs.map_options = 0;
		Scenario::init_flavors(cx);
		let scenario = &mut cx.gs.scenario;
		scenario.dated_tech_count = 0;
		scenario.base_unit_type_count = 0;
		scenario.default_citizen = 0;
		scenario.lowest_culture_ratio = 0;
		scenario.lowest_culture_ratio_index = -1;
		scenario.game_setup.reset();
		scenario.default_government = 0;
		scenario.transition_government = -1;
		scenario.rules.reset();
		let version = &mut scenario.version;
		version.unread = 0;
		version.reserved = 0;
		version.major = 12;
		version.minor = 8;
		version.description.assign_padded(ANSI_EMPTY.get());
		version.title.assign_padded(ANSI_EMPTY.get());
		for loaded in scenario.sections_loaded.iter_mut() {
			*loaded = 0;
		}
		scenario.resize_leaders(0);
		scenario.first_human_player = -1;
		scenario.game_setup.reset();
		empty_map_sections(scenario);
		scenario.rules_kind = 0;
	}

	/// Reset the scenario before loading `path` and `mask` (0x0059b480).
	pub fn preview(cx: &mut Cx<'_>, path: &[u8], mask: &[u32; 5]) -> i32 {
		Scenario::reset(cx);
		Scenario::load_scenario(cx, path, mask)
	}

	/// The interface's art and texts read anew after a load (0x0059a760), under
	/// the wait cursor and the progress bar's thirteen steps, after the BIQ
	/// file is written; `keep`, the Civilopedia's read's last argument.
	pub fn init_scenario(cx: &mut Cx<'_>, keep: bool) {
		let mut mask = [0u32; MASK_WORDS];
		let old_cursor = civ3_window::input::cursor();
		civ3_window::input::set_cursor(IDC_WAIT);
		let shown = !cx.ui.busy();
		if shown {
			cx.ui.progress_begin(cx.gs, cx.es, LOAD_STEPS);
		}
		write_mask(&cx.gs.scenario, &mut mask);
		write_biq(cx, &mut mask);
		init_new_labels(cx);
		progress(cx, 1);
		set_script_path(cx);
		progress(cx, 1);
		let system = cx.gs.sound_system;
		interface_sound_load(cx);
		cx.gs.sound_system = system;
		progress(cx, 1);
		cx.with_asset_indexes(|cx| cx.ui.load_scenario_art(cx.gs, cx.es, keep));
		if shown {
			cx.ui.end_busy(cx.gs, cx.es);
		}
		civ3_window::input::set_cursor(old_cursor);
	}

	/// The default rules loaded (0x0059b200), where they are not the current
	/// ones or the scenario names a rules file; `with_third`, the mask's third
	/// word. The load sequence's result, 0 without a load. The default rules'
	/// file: the scenario's rules file where it names one, else its rules
	/// kind's (scenario_rules_file_name, 0x0059b650, with its argument set).
	pub fn load_default(cx: &mut Cx<'_>, with_third: bool) -> i32 {
		cx.gs.map_options = 0;
		let mut mask = [0u32; MASK_WORDS];
		let scenario = &mut cx.gs.scenario;
		scenario.set_scenario_folder(ANSI_EMPTY.get());
		empty_players(scenario);
		// The original's loop skips the first word.
		for loaded in scenario.sections_loaded[1..].iter_mut() {
			*loaded = 0;
		}
		let was_current = rules_current(scenario);
		let mut r = 0;
		if !rules_current(scenario) || scenario.rules_file[0] != 0 {
			scenario.default_rules_kind = scenario.rules_kind;
			mask = [0; MASK_WORDS];
			mask[0] = NONE;
			if with_third {
				mask[2] = 1;
			}
			let file = if scenario.rules_file[0] != 0 {
				scenario.rules_file.view().to_vec()
			} else if scenario.rules_kind == 2 {
				STR_CIV3F_BIX.to_vec()
			} else {
				STR_CONQUESTS_BIQ.to_vec()
			};
			r = Scenario::load_scenario(cx, &file, &mask);
			let scenario = &mut cx.gs.scenario;
			scenario.default_rules_kind = scenario.rules_kind;
		}
		// Whatever the load did, by the rules before it.
		after_load(cx, was_current, &mut mask);
		r
	}

	/// A scenario loaded (0x0059b030): `path`, or the one the scenario screen
	/// chooses where it is none or empty (which Latest Scenario* keeps), in its
	/// folder unless a saved game's record gave it (found from `folder` where
	/// that is given); `screen_arg` is the screen's constructor's argument. The
	/// load sequence's result, 1 where nothing was chosen.
	pub fn load_custom(
		cx: &mut Cx<'_>,
		path: Option<&[u8]>,
		folder: Option<&[u8]>,
		mask: &[u32; 5],
		screen_arg: u32,
	) -> i32 {
		let mut write = [0u32; MASK_WORDS];
		cx.ui.scenario_screen_open(cx.gs, cx.es, screen_arg as i32);
		let mut r = 1;
		let mut file: Vec<u8> = path
			.map(|p| civ3_base::text::cstr::view(p).to_vec())
			.unwrap_or_default();
		let mut chosen = !file.is_empty();
		if !chosen {
			file = civ3_base::text::cstr::view(&cx.ui.scenario_screen_run(cx.gs, cx.es)).to_vec();
			if !file.is_empty() {
				prefs::write_string(cx.gs, STR_LATEST_SCENARIO, &file);
				chosen = !file.is_empty();
			}
		}
		if chosen {
			if cx.gs.scenario.from_saved_game == 0 {
				match folder {
					Some(folder) => Scenario::find_scenario_folder(cx, folder),
					None => cx.gs.scenario.set_scenario_folder(&file),
				}
			}
			let s = &mut cx.gs.scenario;
			let was_current = rules_current(s);
			r = Scenario::load_scenario(cx, &file, mask);
			if cx.gs.scenario.loaded != 0 {
				let current = was_current && rules_current(&cx.gs.scenario);
				after_load(cx, current, &mut write);
			}
		}
		cx.ui.scenario_screen_close(cx.gs, cx.es);
		r
	}

	/// The LEAD records of players `a` and `b` swapped through a copy of the
	/// frame (0x00599cf0's), where the scenario has leaders and a human one;
	/// then every start location, city, unit and colony of either player's
	/// (owner type 3) the other's.
	pub fn swap_players(&mut self, a: i32, b: i32) {
		// The records the arrays have: an array that the heap refused, its
		// count kept, has none (biq::records::record_at).
		let mut temp = LeaderInfo::new();
		if self.leader_count > 0 && self.first_human_player > -1 {
			let (a, b) = (a as u32 as usize, b as u32 as usize);
			if let Some(other) = record_at(&mut self.leaders, b).cloned() {
				if let Some(first) = record_at(&mut self.leaders, a) {
					temp.assign(first);
					first.assign(&other);
				}
				if let Some(second) = record_at(&mut self.leaders, b) {
					second.assign(&temp);
				}
			}
		}
		const PLAYER_OWNER: i32 = 3;
		let swap = |owner_type: i32, owner: &mut i32| {
			if owner_type != PLAYER_OWNER {
				return;
			}
			if *owner == a {
				*owner = b;
			} else if *owner == b {
				*owner = a;
			}
		};
		for i in 0..self.start_location_count {
			if let Some(l) = record_at(&mut self.start_locations, i as usize) {
				swap(l.owner_type, &mut l.owner);
			}
		}
		for i in 0..self.city_count {
			if let Some(city) = record_at(&mut self.cities, i as usize) {
				swap(city.owner_type, &mut city.owner);
			}
		}
		for i in 0..self.unit_count {
			if let Some(u) = record_at(&mut self.units, i as usize) {
				swap(u.owner_type, &mut u.owner);
			}
		}
		for i in 0..self.colony_count {
			if let Some(col) = record_at(&mut self.colonies, i as usize) {
				swap(col.owner_type, &mut col.owner);
			}
		}
		temp.set_start_tech_count(0);
		temp.set_start_unit_count(0);
	}

	/// The LEAD records cut to the playable civilizations' count (GAME's, else
	/// the RACE records'), where the scenario has more of them and a human one:
	/// the first ones copied into a new array, the old one destroyed, and the
	/// BIQ file written; then the map's count of civilizations kept to it, 1
	/// to 31 (0x00599ef0, a new game's).
	pub fn validate_players(cx: &mut Cx<'_>) {
		let mut mask = [0u32; MASK_WORDS];
		let scenario = &mut cx.gs.scenario;
		let mut civs = scenario.game_setup.playable_civ_count;
		if civs == 0 {
			civs = scenario.civilization_count;
		}
		if scenario.leader_count > 0
			&& scenario.first_human_player > -1
			&& scenario.leader_count > civs
		{
			let old = scenario.leaders.take();
			scenario.resize_leaders(civs);
			// The records both arrays have (none of one the heap refused).
			if let (Some(old), Some(leaders)) = (&old, &mut scenario.leaders) {
				let count = scenario.leader_count.max(0) as usize;
				for (to, from) in leaders.iter_mut().zip(old).take(count) {
					to.assign(from);
				}
			}
			if let Some(mut old) = old {
				for leader in old.iter_mut() {
					leader.set_start_tech_count(0);
					leader.set_start_unit_count(0);
				}
			}
			write_mask(&cx.gs.scenario, &mut mask);
			write_biq(cx, &mut mask);
		}
		let map = &mut cx.gs.scenario.map;
		if map.civ_count > civs {
			map.civ_count = civs.clamp(1, 31);
		}
	}
}

impl RulesHeader {
	/// The file of its default rules (0x0059b650): with `own`, its rules_file
	/// where it names one, else civ3F.bix's for a rules_kind of 2 and
	/// conquests.biq's for any other.
	pub fn file_name(&self, own: bool) -> &[u8] {
		if own && self.file[0] != 0 {
			return self.file.view();
		}
		if self.kind == 2 {
			STR_CIV3F_BIX
		} else {
			STR_CONQUESTS_BIQ
		}
	}
}

/// A loader's request mask of its five words, every section asked
/// (0x0059b630).
pub fn set_all_sections(mask: &mut [u32; 5]) {
	for word in mask.iter_mut() {
		*word = NONE;
	}
}

/// The scripts' path (0x0054d380): Script.txt through the scenario's
/// folders, by way of the game's temporary string.
pub fn set_script_path(cx: &mut Cx<'_>) {
	cx.es.temp_str[0] = 0;
	cx.es.temp_str.assign(cx.es.script_file.get());
	let name = cx.es.temp_str.view().to_vec();
	let path = Scenario::resolve(cx, &name, true).to_vec();
	cx.ui.set_popup_script(cx.gs, cx.es, &path);
}

/// FDateTime::PrefsInit (0x005dee10) recognizes four FDTPrefs codes.
/// Other values select the standard calendar.
pub fn init_calendar_preference(cx: &mut Cx<'_>) {
	let v = prefs::read_int(cx, source_literals::STR_FDT_PREFS, 0, 0);
	let calendar = match v {
		0xc50 => 1,
		0x1daa => 2,
		3 => 3,
		0x24f5 => 4,
		_ => 0,
	};
	set_calendar(cx.gs, calendar);
}

fn set_calendar(gs: &mut GameState, calendar: i32) {
	gs.calendar_preference = calendar;
}
