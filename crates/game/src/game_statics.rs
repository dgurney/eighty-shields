//! The static constructors of the game's global lists, tables and constants,
//! which the C runtime's table of initialisers (0x00680004) runs once before
//! WinMain, and the destructors that they give atexit, which its exit calls
//! on each walk of its callbacks, last registered first. What a constructor
//! that writes no more than its globals returns no caller reads.
//!
//! A destructor of the game's needs the game's state, so atexit's list of
//! them is the state's (`GameState::exit_destroyers`), and the exit runs it
//! before the platform's own (`run_exit_destroyers`).

use civ3_base::crt::format::{Arg, Arguments, vsnprintf};
use civ3_base::literals::Text;
use civ3_base::text::{cstr, until_nul};
use civ3_base::{literal, record_code, string, vtable};
use civ3_engine::drawing::LineRenderer;
use civ3_engine::flc::Palette;
use civ3_engine::state::EngineState;
use civ3_engine::timer::EngineTimer;
use civ3_engine::timer::TimerSink;
use civ3_engine::unit_art::UnitArt;

use crate::audio_policy;
use crate::engine::dataio::DataIOBase;
use crate::game::{Date, Game, Plague};
use crate::hall_of_fame::CampaignRecord;
use crate::id_list::{
	AirbaseIdList, CityIdList, ColonyIdList, DeferredDeletions, OutpostIdList, RadarTowerIdList,
	UnitList, VictoryLocationIdList,
};
use crate::interface::Interface;
use crate::list_classes::{NodeStore, history_turn_vtable};
use crate::map::{Tile, TileRef};
use crate::object_lifetimes::{self, destruct_dataio, global_place, member_place, set_block_at};
use crate::palace::{Palace, palace_block};
use crate::path_finder::PathFinder;
use crate::player::Player;
use crate::replay::Replay;
use crate::score::{History, HistoryTurn, HistoryTurnRef};
use crate::state::{Cx, GameState};
use crate::trade_net::TradeNet;
use crate::unit::TileUnits;

literal!(guid_null: [u8; 16] = [0; 16]);
string!(str_game_fourcc = b"GAME");
string!(str_hist = b"HIST");
string!(str_palv = b"PalV");
string!(str_plgi = b"PLGI");
string!(str_remark_group_not_found = b"Remark Group \"%s\" *** NOT FOUND ***\n");

/// A destructor that a static constructor of the game's gives atexit, by
/// its function.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Destroyer {
	unit_art_destroy,
	trivial_static_destroy,
	mp_object_end,
	campaign_record_destroy,
	input_timer_destroy,
	lava_destroy,
	path_finder_destroy,
	city_list_destroy,
	colony_list_destroy,
	airbase_list_destroy,
	radar_tower_list_destroy,
	outpost_list_destroy,
	victory_location_list_destroy,
	unit_list_destroy,
	tile_units_destroy,
	players_destroy,
	game_destroy,
	opengl_renderer_destroy,
	history_destroy,
	static_palette_destroy,
	palaces_destroy,
	trade_net_destroy,
	replay_city_tiles_destroy,
	replay_destroy,
	deferred_deletions_destroy,
	flak_units_destroy,
	stealth_target_candidates_destroy,
	dummy_tile_destroy,
	unused_playlist_destroy,
	menu_sound_destroy,
	credits_sound_destroy,
	unit_sounds_destroy,
	interface_sounds_destroy,
	diplomacy_sounds_destroy,
	button_hover_sound_destroy,
	ok_click_sound_destroy,
	diplomacy_sound_destroy,
	title_sound_destroy,
}

/// atexit(destroy): its 0.
pub fn at_exit(gs: &mut GameState, destroy: Destroyer) -> u32 {
	gs.exit_destroyers.push(destroy);
	0
}

/// The exit's walk of the game's destroyers, last given first. The input
/// timer's flushes its messages through the interface's event sink, which
/// `ui` is as well.
pub fn run_exit_destroyers<U: Interface + TimerSink>(
	gs: &mut GameState,
	es: &mut EngineState,
	ui: &mut U,
) {
	while let Some(destroy) = gs.exit_destroyers.pop() {
		if destroy == Destroyer::input_timer_destroy {
			input_timer_destroy(gs, es, ui);
		} else {
			run_exit_destroyer(&mut Cx { gs, es, ui }, destroy);
		}
	}
}

/// One of the game's destroyers run, which the exit has taken off the list:
/// the game's exit interleaves them with the engine's and the interface's
/// in the one order the C runtime registered them. The input timer's is
/// `input_timer_destroy`, which takes the event sink that its flush needs.
pub fn run_exit_destroyer(cx: &mut Cx<'_>, destroy: Destroyer) {
	match destroy {
		Destroyer::unit_art_destroy => civ3_engine::graphics::unit_art::unit_art_destroy(cx.es),
		Destroyer::trivial_static_destroy => trivial_static_destroy(),
		Destroyer::mp_object_end => crate::net::mp_object::end(cx.gs),
		Destroyer::campaign_record_destroy => campaign_record_destroy(cx.gs),
		Destroyer::input_timer_destroy => {
			unreachable!("the input timer's destroyer is run with its event sink")
		}
		Destroyer::lava_destroy => {
			lava_destroy(cx.gs);
		}
		Destroyer::path_finder_destroy => path_finder_destroy(cx.gs),
		Destroyer::city_list_destroy => object_lifetimes::city_list_destroy(cx),
		Destroyer::colony_list_destroy => object_lifetimes::colony_list_destroy(cx),
		Destroyer::airbase_list_destroy => object_lifetimes::airbase_list_destroy(cx),
		Destroyer::radar_tower_list_destroy => object_lifetimes::radar_tower_list_destroy(cx),
		Destroyer::outpost_list_destroy => object_lifetimes::outpost_list_destroy(cx),
		Destroyer::victory_location_list_destroy => {
			object_lifetimes::victory_location_list_destroy(cx)
		}
		Destroyer::unit_list_destroy => object_lifetimes::unit_list_destroy(cx),
		Destroyer::tile_units_destroy => object_lifetimes::tile_units_destroy(cx.gs),
		Destroyer::players_destroy => object_lifetimes::players_destroy(cx.gs),
		Destroyer::game_destroy => object_lifetimes::game_destroy(cx.gs),
		Destroyer::opengl_renderer_destroy => object_lifetimes::opengl_renderer_destroy(cx),
		Destroyer::history_destroy => history_destroy(cx.gs),
		Destroyer::static_palette_destroy => static_palette_destroy(cx),
		Destroyer::palaces_destroy => palaces_destroy(cx.gs),
		Destroyer::trade_net_destroy => trade_net_destroy(cx.gs),
		Destroyer::replay_city_tiles_destroy => {
			replay_city_tiles_destroy(cx.gs);
		}
		Destroyer::replay_destroy => replay_destroy(cx.gs),
		Destroyer::deferred_deletions_destroy => deferred_deletions_destroy(cx.gs),
		Destroyer::flak_units_destroy => {
			crate::unit::unit_life::flak_units_destroy(cx.gs);
		}
		Destroyer::stealth_target_candidates_destroy => {
			crate::unit::unit_life::stealth_target_candidates_destroy(cx.gs);
		}
		Destroyer::dummy_tile_destroy => dummy_tile_destroy(cx),
		Destroyer::unused_playlist_destroy => audio_policy::unused_playlist_destroy(cx.gs, cx.es),
		Destroyer::menu_sound_destroy => audio_policy::menu_sound_destroy(cx.gs, cx.es),
		Destroyer::credits_sound_destroy => audio_policy::credits_sound_destroy(cx.gs, cx.es),
		Destroyer::unit_sounds_destroy => audio_policy::unit_sounds_destroy(cx.gs, cx.es),
		Destroyer::interface_sounds_destroy => audio_policy::interface_sounds_destroy(cx.gs, cx.es),
		Destroyer::diplomacy_sounds_destroy => audio_policy::diplomacy_sounds_destroy(cx.gs, cx.es),
		Destroyer::button_hover_sound_destroy => {
			audio_policy::button_hover_sound_destroy(cx.gs, cx.es)
		}
		Destroyer::ok_click_sound_destroy => audio_policy::ok_click_sound_destroy(cx.gs, cx.es),
		Destroyer::diplomacy_sound_destroy => audio_policy::diplomacy_sound_destroy(cx.gs, cx.es),
		Destroyer::title_sound_destroy => audio_policy::title_sound_destroy(cx.gs, cx.es),
	}
}

/// The remarks' output, by its function (`remark_output`, 0x0072d6b8, whose
/// image value is remark_output_debug_string).
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum RemarkOutput {
	remark_output_debug_string,
}

impl RemarkOutput {
	pub fn call(self, text: &[u8], arg: i32) -> u32 {
		match self {
			RemarkOutput::remark_output_debug_string => remark_output_debug_string(text, arg),
		}
	}
}

// ------------------------------------------------------- the deferred list

impl DeferredDeletions {
	/// The deferred deletions' list's destructor: its slots freed, not the
	/// objects they hold.
	pub fn destruct(&mut self) {
		if self.slots.is_some() {
			self.slots = None;
		}
	}

	/// Its scalar deleting destructor, slot 0 of its vtable; the list is a
	/// global, freed with the game.
	pub fn delete_with(&mut self, flags: u32) {
		self.destruct();
	}
}

// --------------------------------------------------------------- the game

/// The plague's fields as its reset leaves them: its dates at the start and
/// no plague yet.
fn plague_reset(p: &mut Plague, gs: &GameState) {
	// The game's only plague, at the game's place.
	let game = global_place(civ3_base::symbols::globals::game);
	let checked = member_place(game, civ3_base::original_offset!(Game, "plague.checked"));
	let start = member_place(game, civ3_base::original_offset!(Game, "plague.start"));
	p.checked.reset_to_start(gs, checked.owner, checked.offset);
	p.start.reset_to_start(gs, start.owner, start.offset);
	p.occurrences = 0;
	p.unknown_1c = 0;
}

impl Plague {
	/// The plague: its DataIO and its two dates, then "PLGI" and its reset.
	/// The game's only, so its place is the game's.
	pub fn new(gs: &mut GameState) -> Self {
		let game = global_place(civ3_base::symbols::globals::game);
		let mut p = Plague {
			io: DataIOBase::new(),
			start: Date::at(
				gs,
				member_place(game, civ3_base::original_offset!(Game, "plague.start")),
			),
			checked: Date::at(
				gs,
				member_place(game, civ3_base::original_offset!(Game, "plague.checked")),
			),
			..Plague::default()
		};
		p.io.vtable = vtable!(plague_vtable);
		p.io.fourcc = record_code(str_plgi.get(), true);
		plague_reset(&mut p, gs);
		p
	}

	/// Its dates at the start and no plague yet (the original inlines it).
	pub fn reset(gs: &mut GameState) {
		let mut plague = std::mem::take(&mut gs.game.plague);
		plague_reset(&mut plague, gs);
		gs.game.plague = plague;
	}
}

impl Game {
	/// The game's base: its DataIO, its date and its plague with the
	/// plague's two dates, then its FOURCCs, the arrays none, the rules'
	/// defaults of a new game's set-up and the United Nations' election
	/// none. The original resets the dates and clears the plague's two
	/// dwords twice.
	pub fn new_base(gs: &mut GameState) -> Self {
		let game = global_place(civ3_base::symbols::globals::game);
		let mut g = Game {
			io: DataIOBase::new(),
			date: Date::at(
				gs,
				member_place(game, civ3_base::original_offset!(Game, "date")),
			),
			plague: Plague::new(gs),
			..Game::default()
		};
		g.io.vtable = vtable!(game_base_vtable);
		g.random.state = 0;
		g.io.fourcc = record_code(str_game_fourcc.get(), true);
		g.ai_patrol = 1;
		g.per_continent = None;
		g.per_tech_1 = None;
		g.wonder_cities = None;
		g.wonders_built = None;
		g.building_kinds = None;
		g.building_kinds_often = None;
		g.unit_type_kinds = None;
		g.unit_type_kinds_often = None;
		g.tech_kinds = None;
		g.last_player = 0;
		g.continent_count = 0;
		g.airbase_count = 0;
		g.victory_location_count = 0;
		g.unknown_340[3] = 0x42;
		g.unknown_340[4] = 0x42;
		g.record_version = 5;
		g.unknown_340[7] = 5;
		g.radar_tower_count = 0;
		g.outpost_count = 0;
		g.unknown_158 = 0;
		g.is_offline_mp = 0;
		g.is_pbem = 0;
		g.password.data_mut()[0] = 0;
		g.time_limit = 0;
		g.victory_point_limit = 50000;
		g.turn_limit = 540;
		g.play_time = 0;
		g.unknown_340[0] = 1;
		g.unknown_340[1] = 20000;
		g.unknown_340[2] = 100000;
		g.unknown_340[5] = 10;
		g.unknown_340[6] = 10;
		g.unknown_340[8] = 100;
		g.unknown_340[9] = 25;
		g.unknown_340[10] = 1000;
		g.gold_for_capture = 0;
		g.aggression = 2;
		let date = member_place(
			global_place(civ3_base::symbols::globals::game),
			civ3_base::original_offset!(Game, "date"),
		);
		g.date.reset_to_start(gs, date.owner, date.offset);
		plague_reset(&mut g.plague, gs);
		g.un_owner = -1;
		g.un_accepted = 0;
		for i in 0..32 {
			g.un_voted[i] = 0;
			g.un_votes[i] = 0;
			g.un_candidates[i] = 0;
		}
		g
	}

	/// The game: its base, then the game's vtable.
	pub fn new(gs: &mut GameState) -> Self {
		let mut g = Game::new_base(gs);
		g.io.vtable = vtable!(game_vtable);
		g
	}
}

impl Palace {
	/// A palace (an element of the palaces' array, `palace` its index): its
	/// DataIO, no levels to build, "PalV", its block from its achievements to
	/// those levels.
	pub fn new(palace: i32) -> Self {
		let size = <Palace as civ3_base::layout::OriginalLayout>::LAYOUT.size;
		let place = global_place(
			civ3_base::symbols::globals::palaces.wrapping_add((palace as u32).wrapping_mul(size)),
		);
		let mut p = Palace {
			io: DataIOBase::new(),
			..Palace::default()
		};
		p.io.vtable = vtable!(palace_vtable);
		p.levels_to_build = 0;
		p.io.fourcc = record_code(str_palv.get(), true);
		set_block_at(&mut p.io, place, &palace_block);
		p
	}
}

impl HistoryTurn {
	/// Its five arrays freed.
	pub fn destruct(&mut self) {
		self.players = None;
		self.power = None;
		self.scores = None;
		self.cultures = None;
		self.victory_points = None;
	}

	/// Slot 0, its scalar deleting destructor (0x00541d10): the destructor,
	/// and with bit 0 the turn freed from the history's turns.
	pub fn delete_with(turns: &mut NodeStore<HistoryTurn>, turn: HistoryTurnRef, flags: u32) {
		let t = &mut turns[turn];
		t.vtable = history_turn_vtable;
		t.destruct();
		if flags & 1 != 0 {
			turns.remove(turn);
		}
	}
}

impl History {
	/// The history: its DataIO, no turns, no players, "HIST".
	pub fn new() -> Self {
		let mut h = History {
			io: DataIOBase::new(),
			..History::default()
		};
		h.io.vtable = vtable!(history_vtable);
		h.first = None;
		h.last = None;
		h.turn_count = 0;
		h.players = 0;
		h.io.fourcc = record_code(str_hist.get(), true);
		h
	}

	/// Its scalar deleting destructor (slot 0); the history is a global,
	/// freed with the game.
	pub fn delete_this(&mut self, flags: u32) {
		self.destruct();
	}

	/// No turns and no players, each turn deleted (slot 0 with 1) from the
	/// first.
	pub fn clear(&mut self) {
		let h = self;
		h.turn_count = 0;
		h.players = 0;
		while let Some(first) = h.first {
			let next = h.turns[first].next;
			HistoryTurn::delete_with(&mut h.turns, first, 1);
			h.first = next;
		}
		h.last = None;
	}

	/// Its turns cleared, then its DataIO's destructor.
	pub fn destruct(&mut self) {
		self.clear();
		destruct_dataio(&mut self.io);
	}
}

// ------------------------------------------------------------ the remarks

/// GetCommandLineA's line, which the remarks' and WinMain's switches are read
/// from: the remaster starts the game without one, so it is empty.
pub fn command_line() -> Vec<u8> {
	Vec::new()
}

/// The remarks' output (0x0072d6b8's function): the text to the debugger.
pub fn remark_output_debug_string(text: &[u8], arg: i32) -> u32 {
	civ3_core::process::debug_output(text);
	0
}

/// The bad-group notice (0x0058a820): the original's formatting and the same
/// callback as the group's lines.
fn output_remark(gs: &GameState, format: &[u8], args: &[Arg<'_>]) -> u32 {
	let mut buffer = [0u8; 0x400];
	vsnprintf(&mut buffer, 0x3fc, format, &mut Arguments::new(args));
	gs.remark_output.call(until_nul(&buffer), 0)
}

/// /R<0-3> changes all groups, /R<0-3>:<group> changes the matching groups
/// (0x0058a940). A prefix of a group name matches if its token has ended.
pub fn remark_parse_command_line(gs: &mut GameState, line: &[u8]) {
	let at = |k: usize| line.get(k).copied().unwrap_or(0);
	let mut p = 0usize;
	loop {
		let ch = at(p);
		if ch == 0 {
			break;
		}
		p += 1;
		if ch != b'/' || at(p) != b'R' {
			continue;
		}
		p += 1;
		let level = i32::from(at(p) as i8) - i32::from(b'0');
		if level as u32 > 3 {
			continue;
		}
		p += 1;
		gs.remarks_on = 1;
		let next = at(p);
		if next == b' ' || next == 0 {
			gs.remark_groups_enabled = (level as u64).wrapping_mul(0x5555_5555_5555_5555);
			continue;
		}
		p += 1;
		if next != b':' {
			continue;
		}
		// At most the 32 names, as print_group's.
		let count = gs.remark_group_count;
		for i in 0..count {
			let name = gs.remark_group_names[i as usize].map_or(&[][..], |n| n.get());
			let name_at = |k: usize| name.get(k).copied().unwrap_or(0);
			let (mut s, mut t) = (p, 0usize);
			loop {
				let ch = at(s);
				if ch == 0 {
					break;
				}
				let other = name_at(t);
				if ch.to_ascii_uppercase() != other.to_ascii_uppercase() {
					break;
				}
				s += 1;
				t += 1;
			}
			let end = at(s);
			if end != b' ' && end != 0 {
				continue;
			}
			let shift = (2 * i) & 63;
			let bits = gs.remark_groups_enabled;
			gs.remark_groups_enabled = (bits & !(3u64 << shift)) | ((level as u64) << shift);
		}
	}
}

/// The group's threshold is two bits in the enable mask (0x0058ab60). The
/// group is found by its name's address, as the original compares the
/// pointers.
pub fn print_group(
	gs: &mut GameState,
	group: Text,
	level: i32,
	format: Option<&[u8]>,
	args: &[Arg<'_>],
) -> u32 {
	let mut line = [0u8; 0x400];
	// The groups' count is at most their 32 names: the image's table holds
	// one, and the network layer's add refuses past 0x20.
	let count = gs.remark_group_count;
	let mut index = 0u32;
	while index < count
		&& !gs.remark_group_names[index as i32 as usize]
			.is_some_and(|name| name.address == group.address)
	{
		index += 1;
	}
	if index == count {
		output_remark(
			gs,
			str_remark_group_not_found.get(),
			&[Arg::Text(Some(group.get()))],
		);
		index = 0;
	}
	let enabled = gs.remark_groups_enabled;
	let limit = ((enabled >> ((2 * index) & 63)) & 3) as i32;
	if level > limit {
		return 0;
	}
	let Some(format) = format else {
		return 1;
	};
	let prefix = until_nul(group.get());
	let prefix_len = prefix.len().min(0x40);
	line[..prefix_len].copy_from_slice(&prefix[..prefix_len]);
	line[prefix_len..0x40].fill(0);
	let end = cstr::len(&line) as u32;
	line[end as usize] = b':';
	line[end as usize + 1] = b' ';
	let available = 0x3fc - end - 2;
	let written = vsnprintf(
		&mut line[(end + 2) as usize..],
		available,
		format,
		&mut Arguments::new(args),
	);
	// A truncated format returns -1, which puts the newline over the space.
	let newline = end.wrapping_add(2).wrapping_add(written) as usize;
	cstr::copy(
		&mut line[newline..],
		crate::source_literals::str_newline.get(),
	);
	let output = gs.remark_output;
	output.call(until_nul(&line), level);
	1
}

/// The debug remarks' group MAIN, as the remarks' add of a group adds one,
/// then the groups that the command line's /R switches turn on. MAIN is the
/// first group already: the image's table holds it alone, and the only other
/// add (the network layer's NetWork, 0x00499810, an initialiser before this
/// one) puts its group after it. So the add finds it at 0 and goes on.
pub fn remark_groups_initialize(gs: &mut GameState) -> u32 {
	gs.remark_groups_enabled = 0;
	remark_parse_command_line(gs, &command_line());
	let main = gs.remark_group_main.get();
	let result = crate::state::game::print_main_remark(
		gs,
		1,
		Some(civ3_base::literals::source::str_adding_remark_group.get()),
		&[Arg::Int(0), Arg::Text(Some(main))],
	);
	gs.remark_return_address = 0;
	result
}

// ----------------------------------------------------- the static objects

/// The saved game's GUID starts as GUID_NULL.
pub fn save_guid_initialize(gs: &mut GameState) {
	gs.save_guid = *guid_null.get();
}

// The game's lists by id, empty, each with its destructor.
pub fn city_list_initialize(gs: &mut GameState) -> u32 {
	gs.city_list = CityIdList::new();
	at_exit(gs, Destroyer::city_list_destroy)
}

pub fn colony_list_initialize(gs: &mut GameState) -> u32 {
	gs.colony_list = ColonyIdList::new();
	at_exit(gs, Destroyer::colony_list_destroy)
}

pub fn airbase_list_initialize(gs: &mut GameState) -> u32 {
	gs.airbase_list = AirbaseIdList::new();
	at_exit(gs, Destroyer::airbase_list_destroy)
}

pub fn radar_tower_list_initialize(gs: &mut GameState) -> u32 {
	gs.radar_tower_list = RadarTowerIdList::new();
	at_exit(gs, Destroyer::radar_tower_list_destroy)
}

pub fn outpost_list_initialize(gs: &mut GameState) -> u32 {
	gs.outpost_list = OutpostIdList::new();
	at_exit(gs, Destroyer::outpost_list_destroy)
}

pub fn victory_location_list_initialize(gs: &mut GameState) -> u32 {
	gs.victory_location_list = VictoryLocationIdList::new();
	at_exit(gs, Destroyer::victory_location_list_destroy)
}

pub fn unit_list_initialize(gs: &mut GameState) -> u32 {
	gs.unit_list = UnitList::new();
	at_exit(gs, Destroyer::unit_list_destroy)
}

pub fn deferred_deletions_initialize(gs: &mut GameState) -> u32 {
	gs.deferred_deletions = DeferredDeletions::new();
	at_exit(gs, Destroyer::deferred_deletions_destroy)
}

/// The deferred deletions' destructor at the exit, guarded by a bit of its
/// own as the scenario screen's statics' are.
pub fn deferred_deletions_destroy(gs: &mut GameState) {
	let done = gs.deferred_deletions_destroyed;
	if done & 1 != 0 {
		return;
	}
	gs.deferred_deletions_destroyed = done | 1;
	gs.deferred_deletions.destruct();
}

/// The tiles' chains of units: a list by id too.
pub fn tile_units_initialize(gs: &mut GameState) -> u32 {
	gs.tile_units = TileUnits::new();
	at_exit(gs, Destroyer::tile_units_destroy)
}

/// A global whose destructor is empty, which atexit is given all the same.
pub fn trivial_static_initialize(gs: &mut GameState) -> u32 {
	at_exit(gs, Destroyer::trivial_static_destroy)
}

pub fn trivial_static_destroy() {}

// The path finder's and the trade network's constructors, inlined, and
// their destructors.
pub fn path_finder_initialize(gs: &mut GameState) -> u32 {
	gs.path_finder = PathFinder::new();
	at_exit(gs, Destroyer::path_finder_destroy)
}

/// The path finder's destructor, which holds nothing to release.
pub fn path_finder_destroy(gs: &mut GameState) {}

pub fn trade_net_initialize(gs: &mut GameState) -> u32 {
	gs.trade_net = TradeNet::new();
	at_exit(gs, Destroyer::trade_net_destroy)
}

/// The stealth attack's candidates (unit_choose_stealth_target), an empty
/// vector.
pub fn stealth_target_candidates_initialize(gs: &mut GameState) -> u32 {
	gs.stealth_target_candidates = Vec::new();
	at_exit(gs, Destroyer::stealth_target_candidates_destroy)
}

// The arrays of objects, each element constructed in order, as the C
// runtime's array iterator does.
pub fn players_initialize(gs: &mut GameState) -> u32 {
	for i in 0..Player::count as i32 {
		gs.players[i as usize] = Player::new(i);
	}
	at_exit(gs, Destroyer::players_destroy)
}

pub fn palaces_initialize(gs: &mut GameState) -> u32 {
	for i in 0..Palace::count as i32 {
		gs.palaces[i as usize] = Palace::new(i);
	}
	at_exit(gs, Destroyer::palaces_destroy)
}

/// That destructor, which exit calls: each palace's (its DataIO's), from the
/// last.
pub fn palaces_destroy(gs: &mut GameState) {
	for palace in gs.palaces.iter_mut().rev() {
		destruct_dataio(&mut palace.io);
	}
}

// The objects constructed by their classes' constructors.
pub fn unit_art_initialize(cx: &mut Cx<'_>) -> u32 {
	cx.es.unit_art = UnitArt::new(cx.es);
	at_exit(cx.gs, Destroyer::unit_art_destroy)
}

pub fn input_timer_initialize(gs: &mut GameState) -> u32 {
	gs.input_timer = EngineTimer::new();
	at_exit(gs, Destroyer::input_timer_destroy)
}

pub fn lava_initialize(gs: &mut GameState) -> u32 {
	gs.lava = Vec::new();
	at_exit(gs, Destroyer::lava_destroy)
}

pub fn game_initialize(gs: &mut GameState) -> u32 {
	gs.game = Game::new(gs);
	at_exit(gs, Destroyer::game_destroy)
}

pub fn opengl_renderer_initialize(cx: &mut Cx<'_>) -> u32 {
	cx.es.opengl_renderer = LineRenderer::new();
	at_exit(cx.gs, Destroyer::opengl_renderer_destroy)
}

pub fn history_initialize(gs: &mut GameState) -> u32 {
	gs.history = History::new();
	at_exit(gs, Destroyer::history_destroy)
}

pub fn static_palette_initialize(cx: &mut Cx<'_>) -> u32 {
	let palette = cx.es.static_palette;
	cx.es.palettes[palette] = Palette::new();
	at_exit(cx.gs, Destroyer::static_palette_destroy)
}

pub fn replay_city_tiles_initialize(gs: &mut GameState) -> u32 {
	gs.replay_city_tiles = Vec::new();
	at_exit(gs, Destroyer::replay_city_tiles_destroy)
}

pub fn flak_units_initialize(gs: &mut GameState) -> u32 {
	crate::unit::unit_life::flak_units_clear(gs);
	at_exit(gs, Destroyer::flak_units_destroy)
}

/// The dummy tile constructed in its place in the tiles' arena.
pub fn dummy_tile_initialize(gs: &mut GameState) -> u32 {
	let tile = gs.dummy_tile;
	Tile::construct(gs, tile);
	at_exit(gs, Destroyer::dummy_tile_destroy)
}

pub fn campaign_record_initialize(cx: &mut Cx<'_>) -> u32 {
	CampaignRecord::construct(cx);
	at_exit(cx.gs, Destroyer::campaign_record_destroy)
}

pub fn replay_initialize(gs: &mut GameState) -> u32 {
	Replay::construct(gs);
	at_exit(gs, Destroyer::replay_destroy)
}

// Their destroyers, each its class's destructor on its global.
/// The timer's destructor, its reset, which stops it and flushes its
/// messages through the interface's event sink.
pub fn input_timer_destroy(gs: &mut GameState, es: &mut EngineState, sink: &mut dyn TimerSink) {
	gs.input_timer.destruct(es.window_graphics(), sink);
}

/// The vector's storage freed. 0.
pub fn lava_destroy(gs: &mut GameState) -> u32 {
	gs.lava = Vec::new();
	0
}

/// The record's destructor: its entries', then its DataIO's.
pub fn campaign_record_destroy(gs: &mut GameState) {
	gs.campaign_record.entries.destroy_all();
	destruct_dataio(&mut gs.campaign_record.io);
}

pub fn history_destroy(gs: &mut GameState) {
	gs.history.destruct();
}

pub fn static_palette_destroy(cx: &mut Cx<'_>) {
	let palette = cx.es.static_palette;
	Palette::destruct(cx.es, palette);
}

/// The vector's storage freed. 0.
pub fn replay_city_tiles_destroy(gs: &mut GameState) -> u32 {
	gs.replay_city_tiles = Vec::new();
	0
}

pub fn replay_destroy(gs: &mut GameState) {
	Replay::destroy(gs);
}

/// The dummy tile's destructor: its effect released.
pub fn dummy_tile_destroy(cx: &mut Cx<'_>) {
	let tile: TileRef = cx.gs.dummy_tile;
	Tile::destroy(cx, tile);
}

/// The trade network's destructor, inlined: its own vtable, then its arrays
/// freed.
pub fn trade_net_destroy(gs: &mut GameState) {
	gs.trade_net.destroy();
}
