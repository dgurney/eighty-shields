//! The scenario's load and what goes with it (`scenario_load`): the BIQ
//! data emptied, a scenario or the default rules loaded through the load
//! sequence (`biq::scenario_file`), the interface's art and texts read anew
//! after it, and the "BIC " record's size. The section masks that the load
//! sequence and the BIQ file's write take are the functions' own arrays.

use civ3_base::crt::string::strncpy;
use civ3_base::literals::image_strings::ansi_empty;
use civ3_base::literals::source::{str_civ3f_bix, str_conquests_biq};
use civ3_base::symbols::globals;

use crate::audio_policy::interface_sound_load;
use crate::biq::flavor::Flavors;
use crate::biq::leader::Leader;
use crate::biq::records::record_at;
use crate::engine::dataio::BlockOwner;
use crate::engine::text::text_fields::labels_load;
use crate::prefs;
use crate::scenario::{Scenario, scenario_block};
use crate::scenario_load::RulesHeader;
use crate::source_literals::str_latest_scenario;
use crate::state::{Cx, GameState};

mod source_literals {
	civ3_base::string!(pub str_fdt_prefs = b"FDTPrefs");
}

const none: u32 = 0xffff_ffff;
// The cursor while the scenario loads (IDC_WAIT).
const idc_wait: u32 = 32514;
// The steps of the load's progress bar, which the art's read advances.
const load_steps: u32 = 0xd;
// The masks' words (the load sequence's and the BIQ file's write's).
const mask_words: usize = 5;

/// The scenario's sections emptied, in the original's order, each by its
/// resize to 0.
fn empty_rules_sections(s: &mut Scenario) {
	s.resize_buildings(0);
	s.resize_citizens(0);
	s.resize_cultures(0);
	s.resize_difficulties(0);
	s.resize_eras(0);
	s.resize_espionage(0);
	s.resize_experience(0);
	s.resources_resize(0);
	s.resize_governments(0);
	s.unit_types_resize(0);
	s.resize_civilizations(0);
	s.resize_techs(0);
	s.resize_worker_jobs(0);
	s.terrains_resize(0);
	s.resize_world_sizes(0);
}

fn empty_map_sections(s: &mut Scenario) {
	s.resize_start_locations(0);
	s.resize_cities(0);
	s.resize_units(0);
	s.resize_colonies(0);
}

/// The default rules that the scenario has are those it loaded last.
fn rules_current(s: &Scenario) -> bool {
	s.loaded != 0 && s.rules_kind != 0 && s.default_rules_kind == s.rules_kind
}

/// The BIQ file's write's mask of the sections to write: all but the second
/// word's (the map's), and none of the first where the rules are current.
fn write_mask(s: &Scenario, mask: &mut [u32; mask_words]) {
	for word in mask.iter_mut() {
		*word = none;
	}
	mask[1] = 0;
	if rules_current(s) {
		mask[0] = 0;
	}
}

fn write_biq(cx: &mut Cx<'_>, mask: &mut [u32; mask_words]) {
	let path = cx.es.bic_out_tmp_name.get();
	Scenario::write_file(cx.gs, path, mask);
}

fn progress(cx: &mut Cx<'_>, step: u32) {
	cx.ui.progress(cx.gs, cx.es, step, b"");
}

/// The leaders, the setup and the map's sections emptied, as both the
/// set-up and the default rules' load do.
fn empty_players(s: &mut Scenario) {
	s.resize_leaders(0);
	s.first_human_player = -1;
	s.game_setup.reset();
	empty_map_sections(s);
}

/// How the loads end, where the rules were current before them and still
/// are (`current`): the BIQ file written where the folder is the same, else
/// the art read again (0x0059a760) keeping what it can; where they were
/// not, the art read anew.
fn after_load(cx: &mut Cx<'_>, current: bool, mask: &mut [u32; mask_words]) {
	if current && cx.gs.scenario.path_changed == 0 {
		if cx.ui.busy() {
			progress(cx, load_steps);
		}
		write_mask(&cx.gs.scenario, mask);
		write_biq(cx, mask);
		return;
	}
	Scenario::load_art(cx, current);
}

impl Scenario {
	/// The "BIC " record's size (0x0059a270): its block from biq_size to the
	/// file's name, with its header, and the BIQ data's bytes.
	pub fn record_size(cx: &mut Cx<'_>) -> u32 {
		let s = &mut cx.gs.scenario;
		s.io.set_block_of(BlockOwner::Global(globals::scenario), &scenario_block);
		s.io.block_record_size().wrapping_add(s.biq_size)
	}

	/// FLAV's object deleted and made anew (0x00595a70).
	pub fn renew_flavors(cx: &mut Cx<'_>) {
		if cx.gs.scenario.flavors.is_some() {
			Flavors::delete_with(cx, 1);
		}
		cx.gs.scenario.flavors = Some(Flavors::new(cx));
	}

	/// The BIQ data emptied (0x005940f0): no folder, every section's array and
	/// count none, FLAV's object made anew, GAME and RULE reset, VER# 12.8
	/// without a description or title, no section loaded, and no default rules.
	pub fn set_up(cx: &mut Cx<'_>) {
		let s = &mut cx.gs.scenario;
		s.old_format = 0;
		s.set_folder(ansi_empty.get());
		s.biq_size = 0;
		empty_rules_sections(s);
		Scenario::renew_flavors(cx);
		let s = &mut cx.gs.scenario;
		s.dated_tech_count = 0;
		s.base_unit_type_count = 0;
		s.default_citizen = 0;
		s.lowest_culture_ratio = 0;
		s.lowest_culture_ratio_index = -1;
		s.game_setup.reset();
		s.default_government = 0;
		s.transition_government = -1;
		s.rules.reset();
		let version = &mut s.version;
		version.unread = 0;
		version.unknown_8 = 0;
		version.major = 12;
		version.minor = 8;
		let description = version.description.data_mut();
		let last = description.len() - 1;
		strncpy(description, ansi_empty.get(), last as u32);
		description[last] = 0;
		let title = version.title.data_mut();
		let last = title.len() - 1;
		strncpy(title, ansi_empty.get(), last as u32);
		title[last] = 0;
		for loaded in s.sections_loaded.iter_mut() {
			*loaded = 0;
		}
		s.resize_leaders(0);
		s.first_human_player = -1;
		s.game_setup.reset();
		empty_map_sections(s);
		s.rules_kind = 0;
	}

	/// set_up, then the load sequence of `path` and `mask` (0x0059b480).
	pub fn reload(cx: &mut Cx<'_>, path: &[u8], mask: &[u32; 5]) -> i32 {
		Scenario::set_up(cx);
		Scenario::load_sequence(cx, path, mask)
	}

	/// The interface's art and texts read anew after a load (0x0059a760), under
	/// the wait cursor and the progress bar's thirteen steps, after the BIQ
	/// file is written; `keep`, the Civilopedia's read's last argument.
	pub fn load_art(cx: &mut Cx<'_>, keep: bool) {
		let mut mask = [0u32; mask_words];
		let old_cursor = civ3_window::input::cursor();
		civ3_window::input::set_cursor(idc_wait);
		let shown = !cx.ui.busy();
		if shown {
			cx.ui.progress_begin(cx.gs, cx.es, load_steps);
		}
		write_mask(&cx.gs.scenario, &mut mask);
		write_biq(cx, &mut mask);
		labels_load(cx);
		progress(cx, 1);
		set_script_path(cx);
		progress(cx, 1);
		let mut system = cx.gs.sound_system;
		interface_sound_load(cx, &mut system);
		cx.gs.sound_system = system;
		progress(cx, 1);
		cx.ui.load_scenario_art(cx.gs, cx.es, keep);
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
		let mut mask = [0u32; mask_words];
		let s = &mut cx.gs.scenario;
		s.set_folder(ansi_empty.get());
		empty_players(s);
		// The original's loop skips the first word.
		for loaded in s.sections_loaded[1..].iter_mut() {
			*loaded = 0;
		}
		let was_current = rules_current(s);
		let mut r = 0;
		if !rules_current(s) || s.rules_file[0] != 0 {
			s.default_rules_kind = s.rules_kind;
			mask = [0; mask_words];
			mask[0] = none;
			if with_third {
				mask[2] = 1;
			}
			let file = if s.rules_file[0] != 0 {
				s.rules_file.view().to_vec()
			} else if s.rules_kind == 2 {
				str_civ3f_bix.get().to_vec()
			} else {
				str_conquests_biq.get().to_vec()
			};
			r = Scenario::load_sequence(cx, &file, &mask);
			let s = &mut cx.gs.scenario;
			s.default_rules_kind = s.rules_kind;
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
	pub fn load(
		cx: &mut Cx<'_>,
		path: Option<&[u8]>,
		folder: Option<&[u8]>,
		mask: &[u32; 5],
		screen_arg: u32,
	) -> i32 {
		let mut write = [0u32; mask_words];
		cx.ui.scenario_screen_open(cx.gs, cx.es, screen_arg as i32);
		let mut r = 1;
		let mut file: Vec<u8> = path
			.map(|p| civ3_base::text::cstr::view(p).to_vec())
			.unwrap_or_default();
		let mut chosen = !file.is_empty();
		if !chosen {
			file = civ3_base::text::cstr::view(&cx.ui.scenario_screen_run(cx.gs, cx.es)).to_vec();
			if !file.is_empty() {
				prefs::write_string(cx.gs, str_latest_scenario.get(), &file);
				chosen = !file.is_empty();
			}
		}
		if chosen {
			if cx.gs.scenario.from_saved_game == 0 {
				match folder {
					Some(folder) => Scenario::find_folder(cx, folder),
					None => cx.gs.scenario.set_folder(&file),
				}
			}
			let s = &mut cx.gs.scenario;
			let was_current = rules_current(s);
			r = Scenario::load_sequence(cx, &file, mask);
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
		let mut temp = Leader::new();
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
		const player_owner: i32 = 3;
		let swap = |owner_type: i32, owner: &mut i32| {
			if owner_type != player_owner {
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
	pub fn set_up_leaders(cx: &mut Cx<'_>) {
		let mut mask = [0u32; mask_words];
		let s = &mut cx.gs.scenario;
		let mut civs = s.game_setup.playable_civ_count;
		if civs == 0 {
			civs = s.civilization_count;
		}
		if s.leader_count > 0 && s.first_human_player > -1 && s.leader_count > civs {
			let old = s.leaders.take();
			s.resize_leaders(civs);
			// The records both arrays have (none of one the heap refused).
			if let (Some(old), Some(leaders)) = (&old, &mut s.leaders) {
				let count = s.leader_count.max(0) as usize;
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
			str_civ3f_bix.get()
		} else {
			str_conquests_biq.get()
		}
	}
}

/// A loader's request mask of its five words, every section asked
/// (0x0059b630).
pub fn set_all_sections(mask: &mut [u32; 5]) {
	for word in mask.iter_mut() {
		*word = none;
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

/// The dates' calendar from the preferences' FDTPrefs (0x005dee10): 0 but
/// for its four numbers 3152, 7594, 3 and 9461, which give 1 to 4.
pub fn read_calendar(cx: &mut Cx<'_>) {
	let v = prefs::read_int(cx, source_literals::str_fdt_prefs.get(), 0, 0);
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
	gs.date_calendar = calendar;
}
