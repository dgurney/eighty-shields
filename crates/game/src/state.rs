//! The game's shared state, the original globals that more than one file
//! uses whose home is the rules, with the network globals that the rules
//! read and saves hold, the arenas of the objects the game allocates on
//! its own, and the context the rules take where they reach the engine or
//! the interface.

pub mod debug_probe;
pub mod original_offsets;
pub mod value_hash;

#[cfg(test)]
mod layout_tests;

use std::ops::{Deref, DerefMut};

use civ3_base::hash::{Hasher, Visit};
use civ3_base::layout::{Layout, OriginalLayout, SaveBytes};
use civ3_base::literals::Text;
use civ3_base::{Arena, F32, FixedString};
use civ3_engine::arena::ArenaAt;
use civ3_engine::audio::{Sound, SoundPlaylistProxy, SoundProxy, SoundRef};
use civ3_engine::state::EngineState;
use civ3_engine::timer::EngineTimer;

use crate::city::{Citizen, City, CityRef};
use crate::combat::enemy_scan::EnemyScans;
use crate::game::{Game, NewGame};
use crate::game_statics::{Destroyer, RemarkOutput};
use crate::hall_of_fame::CampaignRecord;
use crate::id_list::{
	AirbaseIdList, CityIdList, ColonyIdList, DeferredDeletions, OutpostIdList, RadarTowerIdList,
	UnitList, VictoryLocationIdList,
};
use crate::image_strings;
use crate::interface::Interface;
use crate::map::path_search::PathTileMemos;
use crate::map::{Continent, Tile, TileRef};
use crate::net::mp_object::MpObject;
use crate::net::multiplayer::LayerState;
use crate::palace::Palace;
use crate::path_finder::PathFinder;
use crate::player::Player;
use crate::replay::{ListNode, Replay, ReplayEntry, ReplayTurn};
use crate::scenario::Scenario;
use crate::score::History;
use crate::tile::MapBuilding;
use crate::tile_effect::{TileEffect, TileEffectRef};
use crate::trade_net::TradeNet;
use crate::tutorial::Tutorial;
use crate::unit::{TileUnits, Unit, UnitRef};
use crate::unit_state::flak_slots;

/// A `T[N]` field of any length: the array, with `Default` (the zeroed heap
/// and frames) for lengths past the standard library's 32, and the array's
/// layout, walk and save transfer.
#[derive(Clone, Copy, PartialEq, Eq)]
pub struct Array<T, const N: usize>(pub [T; N]);

impl<T: Default, const N: usize> Default for Array<T, N> {
	fn default() -> Self {
		Self(std::array::from_fn(|_| T::default()))
	}
}
impl<T, const N: usize> Deref for Array<T, N> {
	type Target = [T; N];
	fn deref(&self) -> &[T; N] {
		&self.0
	}
}
impl<T, const N: usize> DerefMut for Array<T, N> {
	fn deref_mut(&mut self) -> &mut [T; N] {
		&mut self.0
	}
}
impl<T: OriginalLayout, const N: usize> OriginalLayout for Array<T, N> {
	const LAYOUT: Layout = <[T; N] as OriginalLayout>::LAYOUT;
}
impl<T: Visit, const N: usize> Visit for Array<T, N> {
	fn visit(&self, h: &mut Hasher<'_>) {
		self.0.visit(h);
	}
}
impl<T: SaveBytes, const N: usize> SaveBytes for Array<T, N> {
	fn save_bytes(&self, from: u32, to: u32, out: &mut [u8]) {
		self.0.save_bytes(from, to, out);
	}
	fn load_bytes(&mut self, from: u32, to: u32, input: &[u8]) {
		self.0.load_bytes(from, to, input);
	}
}

/// A `T[N]` field too large for a frame (the network object's queues):
/// the array kept on the heap, made there without passing through the
/// stack, with the array's layout, walk and save transfer as if it were in
/// place.
#[derive(Clone, PartialEq, Eq)]
pub struct HeapArray<T, const N: usize>(pub Box<[T; N]>);

impl<T: Default + Clone, const N: usize> Default for HeapArray<T, N> {
	fn default() -> Self {
		let items = vec![T::default(); N].into_boxed_slice();
		match items.try_into() {
			Ok(array) => Self(array),
			Err(_) => unreachable!("a vector of N items is an array of N"),
		}
	}
}
impl<T: std::fmt::Debug, const N: usize> std::fmt::Debug for HeapArray<T, N> {
	fn fmt(&self, f: &mut std::fmt::Formatter<'_>) -> std::fmt::Result {
		self.0.fmt(f)
	}
}
impl<T, const N: usize> Deref for HeapArray<T, N> {
	type Target = [T; N];
	fn deref(&self) -> &[T; N] {
		&self.0
	}
}
impl<T, const N: usize> DerefMut for HeapArray<T, N> {
	fn deref_mut(&mut self) -> &mut [T; N] {
		&mut self.0
	}
}
impl<T: OriginalLayout, const N: usize> OriginalLayout for HeapArray<T, N> {
	const LAYOUT: Layout = <[T; N] as OriginalLayout>::LAYOUT;
}
impl<T: Visit, const N: usize> Visit for HeapArray<T, N> {
	fn visit(&self, h: &mut Hasher<'_>) {
		self.0.visit(h);
	}
}
impl<T: SaveBytes, const N: usize> SaveBytes for HeapArray<T, N> {
	fn save_bytes(&self, from: u32, to: u32, out: &mut [u8]) {
		self.0.save_bytes(from, to, out);
	}
	fn load_bytes(&mut self, from: u32, to: u32, input: &[u8]) {
		self.0.load_bytes(from, to, input);
	}
}

/// The scenario's counts that bound the game's arrays in the value hash's
/// walk, which the walk's
/// entry sets with `h.set_context` before it walks the game.
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub struct WalkCounts {
	pub building_count: i32,
	pub unit_type_count: i32,
	pub resource_count: i32,
	pub spaceship_part_count: i32,
	pub tech_count: i32,
	pub tile_count: u32,
}

/// A tile's place: the pair of ints that the lava's and the replay's
/// vectors hold (std::pair<int, int> in the original).
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub struct TilePlace {
	pub x: i32,
	pub y: i32,
}

/// The maps that the tiles' methods ask (`tile_map`, 0x00caa830): the map
/// constructor sets it to the map it builds, and the game builds only the
/// scenario's.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum MapPlace {
	scenario,
}

/// The popups' hook of their choices' sounds (`popup_choices_hook`), by the
/// function's original address: the one the sound set-up installs.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum PopupChoicesHook {
	unit_sound_event,
}
civ3_base::pointer_layout!(PopupChoicesHook);

impl PopupChoicesHook {
	pub const fn address(self) -> u32 {
		match self {
			PopupChoicesHook::unit_sound_event => civ3_base::symbols::functions::unit_sound_event,
		}
	}
}

/// One object, zero-filled before the game starts and never constructed as
/// a whole (the start-up constructs its members where the original does);
/// each member is named after its original symbol. The arenas at its end
/// hold the objects the game allocates on its own and points to from
/// elsewhere.
pub struct GameState {
	pub flavor_tech_base_portion: F32,
	pub date_calendar: i32,
	pub flavor_relation_portion: F32,
	pub flavor_relation_type: i32,
	pub deferred_deletions: DeferredDeletions,
	/// The object leader_title is called on, which it never reads; its users
	/// take it as a byte or as a dword, so it spans the dword.
	pub leader_titles: u32,
	/// The lava flows of the world's turn, which nothing hashes or saves.
	pub lava: Vec<TilePlace>,
	pub tech_trade_flavor_min: i32,
	/// A sound of the engine's, which plays the map's music.
	pub map_music: Option<SoundRef>,
	/// The game's cities by id (a static object, not the game's).
	pub city_list: CityIdList,
	pub zoom_to_city: u8,
	pub game: Game,
	pub new_game: NewGame,
	pub campaign_record: CampaignRecord,
	/// The labels' table, each a line of the engine's text buffer.
	pub text_labels: Option<Vec<Option<ArenaAt>>>,
	/// The tile the map lookups return for an index outside the map, kept
	/// in the tiles' arena so that a lookup always names a tile.
	pub dummy_tile: TileRef,
	pub tile_map: Option<MapPlace>,
	pub palaces: [Palace; Palace::count as usize],
	pub path_finder: PathFinder,
	/// The 32 players, constructed in place by a static initialiser.
	pub players: Box<[Player; Player::count as usize]>,
	pub replay: Replay,
	/// Where the loader keeps the header's fields: the format of the saved
	/// game last loaded (the writer sets the current one), and the game's
	/// GUID.
	pub save_major: i32,
	pub save_minor: i32,
	pub save_guid: [u8; 16],
	pub scenario: Box<Scenario>,
	pub history: History,
	pub tile_record_version: i32,
	pub airbase_list: AirbaseIdList,
	pub colony_list: ColonyIdList,
	pub radar_tower_list: RadarTowerIdList,
	pub victory_location_list: VictoryLocationIdList,
	pub outpost_list: OutpostIdList,
	/// 0x00caa40c, the first of the tiles' animated effects; the effects
	/// themselves are in `tile_effect_arena`.
	pub tile_effects: Option<TileEffectRef>,
	pub trade_net: TradeNet,
	pub tutorial: Tutorial,
	/// The unit list, a static object (`Game+0x828`): an IdList of the units
	/// by id.
	pub unit_list: UnitList,
	pub tile_units: TileUnits,
	pub flak_units: [Option<UnitRef>; flak_slots as usize],
	pub stealth_target_candidates: Vec<i32>,
	pub sound_system: u16,
	pub remarks_on: u32,
	pub remark_groups_enabled: u64,
	pub remark_group_count: u32,
	pub remark_group_names: [Option<Text>; 32],
	pub remark_group_main: Text,
	pub save_extension: Text,
	pub tutorial_file: Text,
	pub nearest_city_distance: i32,
	pub nearest_city_steps: i32,
	/// The receiver citizens, espionage and the advisors call 0x004f8c50
	/// with, which it never reads; its users take it as a byte or a dword,
	/// so it spans the dword.
	pub unknown_00a2a7e8: u32,
	pub prefs_file: Text,
	// The sounds at fixed places, which the engine links into its loaded
	// sounds' list: the engine's arena holds them, made with the state.
	pub interface_sounds: Box<[SoundRef; 63]>,
	pub menu_music: SoundRef,
	pub credits_music: SoundRef,
	pub diplomacy_music: SoundRef,
	pub button_hover_sound: SoundRef,
	// `crate::audio_policy`'s globals: the map music's playlist that fades
	// out, its tracks' places and counts, and its own sounds at fixed
	// places.
	/// The playlist that the last map music's start left fading.
	pub map_music_previous: Option<SoundRef>,
	pub map_music_changed: u8,
	pub map_music_poll_count: i32,
	pub map_music_track_count: i32,
	/// -1 from the start.
	pub map_music_custom_tracks: i32,
	/// 0xffffffff from the start.
	pub map_music_custom_previous: u32,
	/// -1 from the start.
	pub map_music_previous_track: i32,
	/// 0xffffffff from the start.
	pub map_music_era: u32,
	pub map_music_scenario: FixedString<0x104>,
	pub title_music: SoundRef,
	pub unused_playlist_proxy: SoundRef,
	pub diplomacy_sounds: [SoundRef; 3],
	pub ok_click_sound: SoundRef,
	pub unit_sounds: [SoundRef; 5],
	pub current_unit_sound: u32,
	pub ok_click_pitch: i32,
	pub popup_choices_hook: Option<PopupChoicesHook>,
	pub input_timer: EngineTimer,
	pub replay_city_tiles: Vec<TilePlace>,
	pub no_game_running: u32,
	pub quit_game: i32,
	pub campaign_labels: [FixedString<0x104>; 19],
	/// The campaign record's: its labels have been read.
	pub campaign_labels_loaded: u8,
	pub saved_search_folder: FixedString<0x100>,
	pub start_pending: i32,
	pub nuke_victims: [u8; Player::count as usize],
	pub advisor_city: Option<CityRef>,
	pub teleport_x: i32,
	pub teleport_y: i32,
	pub un_last_turn: i32,
	pub turn_limit_warned: u8,
	pub popup_choices_shown: Array<u8, 0x118>,
	// `civ3_engine::text::text_fields`'s, which follow the labels' load to
	// the rules: the labels' count and the path of the file they were last
	// loaded from.
	pub text_label_count: u32,
	pub loaded_labels_path: FixedString<0x104>,
	// `crate::game_statics`'s: the bit that guards the deferred deletions'
	// destructor at the exit, the remarks' return address and their output.
	pub deferred_deletions_destroyed: u8,
	pub remark_return_address: u32,
	pub remark_output: RemarkOutput,
	/// `crate::city::city`'s: the slots a city's citizens' list is made with.
	pub citizen_list_capacity: i32,
	/// `crate::city::city_disorder`'s: the tutorial's key of its lesson of
	/// a city in disorder.
	pub tutorial_key_civil_disorder: Text,
	/// `crate::ai::ai_units`'s (0x00684a48): the most turns a unit goes to
	/// the unit it would escort.
	pub escort_turns: i32,
	/// The game's destroyers that its static constructors give atexit, in
	/// the order given; the exit runs them last first
	/// (`game_statics::run_exit_destroyers`).
	pub exit_destroyers: Vec<Destroyer>,
	/// The path that paths::resolve_before_scenario found, a buffer of its
	/// own (the original's lands in the scenario's zero storage).
	pub resolved_before_scenario: FixedString<0x104>,

	// The network layer's state that the rules read and network saves hold,
	// which the network game in the interface's crate writes.
	/// 0x009afd74, the session's state, which `is_multiplayer` reads.
	pub multiplayer_state: LayerState,
	/// 0x0074af60, the multiplayer object, a record of network saves.
	pub mp_object: Box<MpObject>,
	/// 0x00a283dc
	pub back_to_menu: u8,

	/// The memos of the enemy scans of the path searches, the host's, which
	/// no walk or save reads.
	pub enemy_scans: EnemyScans,

	// The objects the game allocates on its own and points to from
	// elsewhere.
	pub units: Arena<Unit>,
	pub cities: Arena<City>,
	pub citizens: Arena<Citizen>,
	pub tiles: Arena<Tile>,
	pub continents: Arena<Continent>,
	/// The tiles' effects (named apart from the global `tile_effects`, the
	/// first of them).
	pub tile_effect_arena: Arena<TileEffect>,
	pub map_buildings: Arena<MapBuilding>,
	/// The replay's turns and entries, and the nodes of its lists of them.
	pub replay_turns: Arena<ReplayTurn>,
	pub replay_entries: Arena<ReplayEntry>,
	pub replay_turn_nodes: Arena<ListNode<ReplayTurn>>,
	pub replay_entry_nodes: Arena<ListNode<ReplayEntry>>,

	/// The path search's memos of its tiles (path_tile_memos and
	/// path_memo_depth), the host's, which no walk or save reads.
	pub path_tile_memos: PathTileMemos,
}

impl GameState {
	/// The state as the game finds it before its start: every member zero
	/// but those the original initialises (bind_globals' `_INIT` values),
	/// the dummy tile's place in the tiles' arena, and the sounds at fixed
	/// places in the engine's, zero, for their static constructors to
	/// construct. Boxed, as the state is too large for a frame.
	pub fn new(es: &mut EngineState) -> Box<GameState> {
		let mut sound = || es.sounds.insert(Sound::Proxy(SoundProxy::default()));
		let interface_sounds = boxed_array(&mut sound);
		let menu_music = sound();
		let credits_music = sound();
		let diplomacy_music = sound();
		let button_hover_sound = sound();
		let unit_sounds = std::array::from_fn(|_| sound());
		let diplomacy_sounds = std::array::from_fn(|_| sound());
		let ok_click_sound = sound();
		let title_music = sound();
		let unused_playlist_proxy = es
			.sounds
			.insert(Sound::PlaylistProxy(SoundPlaylistProxy::default()));
		let mut tiles = Arena::new();
		let dummy_tile = tiles.insert(Tile::default());
		Box::new(GameState {
			// 0x3e99999a, 0.3f
			flavor_tech_base_portion: F32::from_stored(0x3e99_999a),
			date_calendar: 0,
			// 0x3f666666, 0.9f
			flavor_relation_portion: F32::from_stored(0x3f66_6666),
			flavor_relation_type: 0,
			deferred_deletions: DeferredDeletions::default(),
			leader_titles: 0,
			lava: Vec::new(),
			tech_trade_flavor_min: 25,
			map_music: None,
			city_list: CityIdList::default(),
			zoom_to_city: 0,
			game: Game::default(),
			new_game: NewGame::default(),
			campaign_record: CampaignRecord::default(),
			text_labels: None,
			dummy_tile,
			tile_map: None,
			palaces: std::array::from_fn(|_| Palace::default()),
			path_finder: PathFinder::default(),
			players: boxed_array(Player::default),
			replay: Replay::default(),
			save_major: 0,
			save_minor: 0,
			save_guid: [0; 16],
			scenario: Box::default(),
			history: History::default(),
			tile_record_version: 0,
			airbase_list: AirbaseIdList::default(),
			colony_list: ColonyIdList::default(),
			radar_tower_list: RadarTowerIdList::default(),
			victory_location_list: VictoryLocationIdList::default(),
			outpost_list: OutpostIdList::default(),
			tile_effects: None,
			trade_net: TradeNet::default(),
			tutorial: Tutorial::default(),
			unit_list: UnitList::default(),
			tile_units: TileUnits::default(),
			flak_units: [None; flak_slots as usize],
			stealth_target_candidates: Vec::new(),
			sound_system: 0,
			remarks_on: 1,
			remark_groups_enabled: 0,
			remark_group_count: 1,
			remark_group_names: std::array::from_fn(|i| {
				(i == 0).then_some(image_strings::str_remark_group_main_text)
			}),
			remark_group_main: image_strings::str_remark_group_main_text,
			save_extension: image_strings::str_save_extension_text,
			tutorial_file: image_strings::str_tutorial_txt,
			nearest_city_distance: 0,
			nearest_city_steps: 0,
			unknown_00a2a7e8: 0,
			prefs_file: image_strings::str_prefs_file_text,
			interface_sounds,
			menu_music,
			credits_music,
			diplomacy_music,
			button_hover_sound,
			map_music_previous: None,
			map_music_changed: 0,
			map_music_poll_count: 0,
			map_music_track_count: 0,
			map_music_custom_tracks: -1,
			map_music_custom_previous: 0xffff_ffff,
			map_music_previous_track: -1,
			map_music_era: 0xffff_ffff,
			map_music_scenario: FixedString::new(),
			title_music,
			unused_playlist_proxy,
			diplomacy_sounds,
			ok_click_sound,
			unit_sounds,
			current_unit_sound: 0,
			ok_click_pitch: 0,
			popup_choices_hook: None,
			input_timer: EngineTimer::default(),
			replay_city_tiles: Vec::new(),
			no_game_running: 1,
			quit_game: 0,
			campaign_labels: Default::default(),
			campaign_labels_loaded: 0,
			saved_search_folder: FixedString::new(),
			start_pending: 0,
			nuke_victims: [0; Player::count as usize],
			advisor_city: None,
			teleport_x: 0,
			teleport_y: 0,
			un_last_turn: 0,
			turn_limit_warned: 0,
			popup_choices_shown: Array::default(),
			text_label_count: 0,
			loaded_labels_path: FixedString::new(),
			deferred_deletions_destroyed: 0,
			remark_return_address: 0,
			remark_output: RemarkOutput::remark_output_debug_string,
			citizen_list_capacity: 8,
			tutorial_key_civil_disorder: image_strings::str_tutorial_keys_15,
			escort_turns: 4,
			exit_destroyers: Vec::new(),
			resolved_before_scenario: FixedString::new(),
			multiplayer_state: LayerState::layer_none,
			mp_object: Box::default(),
			back_to_menu: 0,
			enemy_scans: EnemyScans::default(),
			units: Arena::new(),
			cities: Arena::new(),
			citizens: Arena::new(),
			tiles,
			continents: Arena::new(),
			tile_effect_arena: Arena::new(),
			map_buildings: Arena::new(),
			replay_turns: Arena::new(),
			replay_entries: Arena::new(),
			replay_turn_nodes: Arena::new(),
			replay_entry_nodes: Arena::new(),
			path_tile_memos: PathTileMemos::default(),
		})
	}
}

/// An array made on the heap an element at a time, so that a large one
/// never passes through a frame.
fn boxed_array<T, const N: usize>(make: impl FnMut() -> T) -> Box<[T; N]> {
	let items: Box<[T]> = std::iter::repeat_with(make).take(N).collect();
	match items.try_into() {
		Ok(array) => array,
		Err(_) => unreachable!("N items are an array of N"),
	}
}

/// What a rule that reaches the engine or the interface takes: the game's
/// state, the engine's and the interface, each lent whole, so that an
/// interface method that pumps events can lend them on to the rules
/// (`Cx { gs, es, ui: self }`).
pub struct Cx<'a> {
	pub gs: &'a mut GameState,
	pub es: &'a mut EngineState,
	pub ui: &'a mut dyn Interface,
}

/// A city by id in the game's city list.
pub fn find_city(gs: &GameState, id: i32) -> Option<CityRef> {
	gs.city_list.object(id)
}

/// A player by index, 0 to 31. Where the original indexes past the array by
/// a known index (-1, 32), its caller reads what the original finds there
/// by name; an owner past the 32 players that only an edited save, scenario
/// or message gives reads a player of zeros, where the original reads past
/// the array.
pub fn player(gs: &GameState, i: u32) -> &Player {
	static zeros: std::sync::LazyLock<Player> = std::sync::LazyLock::new(Player::default);
	gs.players.get(i as usize).unwrap_or(&zeros)
}
pub fn player_mut(gs: &mut GameState, i: u32) -> &mut Player {
	&mut gs.players[i as usize]
}

/// A unit by id in the game's unit list.
pub fn find_unit(gs: &GameState, id: i32) -> Option<UnitRef> {
	gs.unit_list.object(id)
}

pub mod game {
	use civ3_base::crt::format::Arg;
	use civ3_base::x86::bit;

	use super::GameState;

	pub fn player_in_game(gs: &GameState, id: i32) -> bool {
		gs.game.player_bits & bit(id) != 0
	}

	pub fn player_is_human(gs: &GameState, id: i32) -> bool {
		gs.game.human_players & bit(id) != 0
	}

	/// A remark of the main group, where remarks are on and, for a level
	/// past 0, some group is enabled.
	pub fn print_main_remark(
		gs: &mut GameState,
		level: i32,
		format: Option<&[u8]>,
		args: &[Arg<'_>],
	) -> u32 {
		if gs.remarks_on == 0 || (level != 0 && gs.remark_groups_enabled == 0) {
			return 0;
		}
		let group = gs.remark_group_main;
		crate::remarks::print_remark(gs, group, level, format, args)
	}
}

pub mod labels {
	use civ3_engine::state::EngineState;

	use super::GameState;
	use crate::labels::original_pointer_size;

	/// A label's text by its byte offset in the labels' table, as the text
	/// buffer's check_ptr gives it.
	pub fn get<'a>(gs: &GameState, es: &'a EngineState, offset: u32) -> Option<&'a [u8]> {
		let line = gs
			.text_labels
			.as_ref()
			.and_then(|labels| labels[(offset / original_pointer_size) as i32 as usize]);
		es.text_buffer
			.check_ptr(line)
			.map(|text| es.text_buffer.text(text))
	}
}

pub mod map {
	use super::GameState;
	use crate::map::TileRef;

	/// The tile at (x, y) on the game's map.
	pub fn tile_at(gs: &GameState, x: i32, y: i32) -> TileRef {
		gs.scenario.map.tile_at(gs, x, y)
	}
}

/// The scenario's records by index; an index is taken unsigned, as the
/// original's subscripts are.
pub mod scenario {
	use super::GameState;
	use crate::biq;

	/// Record `i` of a table. A table the scenario has not loaded is null
	/// in the original, whose read faults; here it ends the game. An index
	/// past the table, which only an edited save, scenario or message
	/// gives, reads a record of zeros, where the original reads past the
	/// array.
	pub fn record<T: Blank>(table: &Option<Vec<T>>, i: i32) -> &T {
		match table {
			Some(records) => records.get(i as u32 as usize).unwrap_or_else(|| T::blank()),
			None => civ3_core::log::fatal(format_args!("a scenario table read before its load")),
		}
	}

	/// A record of zeros, as a type's `Default` makes it, for an index past
	/// its table.
	pub trait Blank: Sized + 'static {
		fn blank() -> &'static Self;
	}

	macro_rules! blanks {
		($($t:ty),* $(,)?) => {$(
			impl Blank for $t {
				fn blank() -> &'static Self {
					static blank: std::sync::LazyLock<$t> = std::sync::LazyLock::new(<$t>::default);
					&blank
				}
			}
		)*};
	}
	blanks!(
		i32,
		biq::building::Building,
		biq::citizen::Citizen,
		biq::civilization::CityName,
		biq::civilization::Civilization,
		biq::culture::Culture,
		biq::difficulty::Difficulty,
		biq::era::Era,
		biq::espionage::Espionage,
		biq::experience::Experience,
		biq::government::Government,
		biq::government::GovernmentRelation,
		biq::leader::Leader,
		biq::map_objects::City,
		biq::map_objects::Colony,
		biq::map_objects::StartLocation,
		biq::map_objects::Unit,
		biq::resource::Resource,
		biq::tech::Tech,
		biq::terrain::Terrain,
		biq::unit_type::UnitType,
		biq::worker_job::WorkerJob,
		biq::world_size::WorldSize,
	);

	pub fn building(gs: &GameState, i: i32) -> &biq::building::Building {
		record(&gs.scenario.buildings, i)
	}
	pub fn civilization(gs: &GameState, i: i32) -> &biq::civilization::Civilization {
		record(&gs.scenario.civilizations, i)
	}
	pub fn difficulty(gs: &GameState, i: i32) -> &biq::difficulty::Difficulty {
		record(&gs.scenario.difficulties, i)
	}
	pub fn government(gs: &GameState, i: i32) -> &biq::government::Government {
		record(&gs.scenario.governments, i)
	}
	pub fn resource(gs: &GameState, i: i32) -> &biq::resource::Resource {
		record(&gs.scenario.resources, i)
	}
	pub fn tech(gs: &GameState, i: i32) -> &biq::tech::Tech {
		record(&gs.scenario.techs, i)
	}
	pub fn terrain(gs: &GameState, i: i32) -> &biq::terrain::Terrain {
		record(&gs.scenario.terrains, i)
	}
	pub fn unit_type(gs: &GameState, i: i32) -> &biq::unit_type::UnitType {
		record(&gs.scenario.unit_types, i)
	}
}

pub mod units {
	use super::GameState;
	use crate::map::TileRef;

	/// A walk of the units on a tile as the original's: the first through
	/// the tile's get_unit and tile_units_get, with the walk's `next` a
	/// local of the caller's frame, and the others as the original inlines
	/// tile_units_get.
	pub struct Stack<'a> {
		pub next: &'a mut i32,
	}

	impl Stack<'_> {
		pub fn first(&mut self, gs: &GameState, t: TileRef) -> i32 {
			let slot = gs.tiles[t].get_unit();
			gs.tile_units.get(slot, self.next)
		}
		pub fn after(&mut self, gs: &GameState) -> i32 {
			let slot = *self.next;
			gs.tile_units.get(slot, self.next)
		}
	}
}

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn a_new_state_has_the_original_initial_values() {
		let mut es = Box::new(EngineState::new());
		let gs = GameState::new(&mut es);
		assert_eq!(gs.flavor_tech_base_portion.get(), 0.3);
		assert_eq!(gs.flavor_relation_portion.get(), 0.9);
		assert_eq!(gs.tech_trade_flavor_min, 25);
		assert_eq!(gs.remarks_on, 1);
		assert_eq!(gs.remark_group_count, 1);
		assert_eq!(gs.no_game_running, 1);
		assert_eq!(
			gs.remark_group_names[0].map(|t| t.get()),
			Some(&b"MAIN"[..])
		);
		assert!(gs.remark_group_names[1].is_none());
		assert_eq!(gs.save_extension.get(), b"SAV");
		assert_eq!(gs.prefs_file.get(), b".\\conquests.ini");
		assert_eq!(gs.tutorial_file.get(), b"text\\tutorial.txt");
		assert!(gs.tiles.contains(gs.dummy_tile));
		assert_eq!(gs.multiplayer_state, LayerState::layer_none);
	}
}
