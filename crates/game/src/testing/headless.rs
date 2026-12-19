//! An interface for the tests, which ask nothing of it but the error boxes of
//! the counts a loader does not expect, which it keeps, the progress dialog's
//! steps of the map's generation, which it drops, and what the game's interface
//! (`civ3-ui`) does in a game's start-up and load, and in the rules the rule
//! tests run, that the game's state, the save, the value hash or the clock can
//! see, which it stands in for:
//!
//! - the main screen's CNSL record and the foreign advisor's FAXX, kept as
//!   the bytes read and written back as kept, the screen player read from
//!   CNSL's first dword, and the fields of both that the interface changes in
//!   a load (`select_unit`'s, the foreign advisor's `reset_for_game`'s);
//! - the main screen's selected unit (`select_unit`, `selected_unit`),
//!   which sets the units' `selected` flags, and its reset at a load;
//! - the flags of a turn's wait, of a load and of the turns' start;
//! - the vtable that the map renderer's constructor writes, which the value
//!   hash reads;
//! - of the scenario's art that a load of a scenario reads anew, the
//!   explosions' shade tables, which the scenario holds and the value hash
//!   sees;
//! - the main screen's view (`screen`): its scroll and the tiles it shows
//!   in CNSL's fields, the map renderer's area of the whole 1024x768 screen
//!   that the screens' start-up sets, and the view's moves (`center_on`,
//!   `show_tile`, `scroll_back`, the turns' start), which decide which units
//!   it watches and which moves it animates;
//! - the main screen's animator (`screen`, `animation`): the units it
//!   moves, collects and shows in battle, the ends of their moves, and its
//!   frames, which step the units' animations as the engine does and present
//!   the window at 60 Hz, charged to the virtual clock, so that its plays and
//!   waits take the clock's time as the interface's do;
//! - the units a human player who sits out the first turns skips, the map
//!   message's sound and a hut's map message for the screen's player, and the
//!   network KillUnit message, which the tests never send;
//! - the popups' handles, opened and released, and the AI's audience popup
//!   of the diplomacy screen, which the tests' queued input declines;
//! - the history book's start, whose book no rule test reaches, and the
//!   window messages, of which none is pending.
//!
//! The rest of what those calls do (the screens and their art, the
//! scenario screen, the fonts, the progress bar, the redraws, the
//! drawing, the sounds) is the interface's own, which neither reads (a
//! test that plays whole turns sets `plays`, and what no rule test asks
//! then answers as a screen that shows nothing); a
//! save made before any load would write the records' bytes as the
//! screens' constructors leave them only in the fields above. The
//! screens a rule test drives (the city screen, the diplomacy screen, the
//! file dialog, the Civilopedia) are the app's rule tests'.

use std::collections::VecDeque;

use civ3_base::raw::{load, store};
use civ3_base::{Arena, vtable};
use civ3_engine::animation::AnimationRef;
use civ3_engine::flc::SpriteRef;
use civ3_engine::graphics::shade_tables::load_civ3_color_tables;
use civ3_engine::pcx::Buffer;
use civ3_engine::state::EngineState;
use civ3_engine::timer::Statics;

use crate::city::CityRef;
use crate::engine::dataio::{BlockBound, BlockOwner, DataIO, DataIOBase, Transfer};
use crate::interface::*;
use crate::net::mp_player::PlayerData;
use crate::net::multiplayer::is_multiplayer;
use crate::new_game::CustomLeaderInfo;
use crate::player::OfferList;
use crate::scenario::Scenario;
use crate::state::{Cx, GameState};
use crate::tile_effect::TileEffectRef;
use crate::unit::UnitRef;

mod animation;
mod screen;

pub use screen::ConsoleRender;

mod source_literals {
	pub const STR_EXPLOSION_PALETTE: &[u8] = b"Art\\ExplosionPalette.pcx";
}

pub struct Headless {
	/// The keys of the error boxes shown.
	pub errors: Vec<Vec<u8>>,
	/// The main screen's CNSL record (Console+0x4dbc to 0x4e9f).
	pub console: RecordBytes,
	/// The foreign advisor's FAXX record (ForeignRecord+0x1c to 0x73).
	pub foreign: RecordBytes,
	/// The main screen's selected unit (its unit holder's current_unit).
	pub current_unit: Option<UnitRef>,
	/// Console::turn_waiting.
	pub turn_waiting: bool,
	/// loading_game, set while a game loads.
	pub loading: bool,
	/// Whether the main screen's turns have started (its city font made).
	pub turns_started: bool,
	/// The input steps a rule test queued for the next modal loop, each
	/// call's steps one entry, which the stand-ins of the screens that run
	/// modal loops take as the interface's screens take them.
	pub input: VecDeque<String>,
	/// The main screen's animator's lists and flags (`screen`).
	pub animator: ConsoleRender,
	/// The popup forms the rules have open, which no rule test shows.
	pub popups: Arena<PopupFormObject>,
	/// Whether the history book has started (GreatBooksPopup::started).
	pub history_book_started: bool,
}

impl Default for Headless {
	fn default() -> Self {
		let mut console = RecordBytes::new(*b"CNSL", console::SIZE);
		// Console::Console's values of the record's fields: no site,
		// no drag, no dirty area.
		for at in [console::SITE_UNIT, console::SITE_X, console::SITE_Y] {
			console.set_dword(at, -1);
		}
		for k in 0..4 {
			console.set_dword(console::DRAG + 4 * k, -1);
			console.set_dword(console::DIRTY_AREA + 4 * k, -1);
		}
		Headless {
			errors: Vec::new(),
			console,
			foreign: RecordBytes::new(*b"FAXX", foreign::SIZE),
			current_unit: None,
			turn_waiting: false,
			loading: false,
			turns_started: false,
			input: VecDeque::new(),
			animator: ConsoleRender::default(),
			popups: Arena::new(),
			history_book_started: false,
		}
	}
}

/// What no rule test asks of the interface: the test fails.
fn unasked<T>(what: &str) -> T {
	panic!("the tests ask nothing of the interface: {what}")
}

/// The CNSL record's fields that the stand-ins read or write, by their
/// offsets in its payload (from Console+0x4dbc).
pub mod console {
	pub const SIZE: usize = 0xe4;
	pub const SCREEN_PLAYER: usize = 0x00;
	pub const SITE_UNIT: usize = 0x04;
	pub const SITE_X: usize = 0x08;
	pub const SITE_Y: usize = 0x0c;
	pub const DIRTY_AREA: usize = 0xa0;
	pub const SCREEN_TILE_LEFT: usize = 0xb4;
	pub const SCREEN_TILE_RIGHT: usize = 0xb8;
	pub const SCREEN_TILE_TOP: usize = 0xbc;
	pub const SCREEN_TILE_BOTTOM: usize = 0xc0;
	pub const DRAGGING: usize = 0xc4;
	pub const DRAG: usize = 0xc8;
	pub const BATTLE_JUST_ENDED: usize = 0xd8;
	pub const SCROLL_X: usize = 0xdc;
	pub const SCROLL_Y: usize = 0xe0;
}

/// The FAXX record's fields that the stand-ins write, by their offsets in
/// its payload (from ForeignRecord+0x1c).
pub mod foreign {
	pub const SIZE: usize = 0x58;
	pub const MODE: usize = 0x00;
	pub const MODE_0_BOXES: usize = 0x2c;
	pub const MODE_1_BOXES: usize = 0x32;
}

/// An interface's record as the bytes of its payload, with its DataIO base:
/// read, it keeps what the file holds; written, it gives that back.
pub struct RecordBytes {
	pub io: DataIOBase,
	pub bytes: Vec<u8>,
}

impl RecordBytes {
	fn new(tag: [u8; 4], size: usize) -> Self {
		let mut io = DataIOBase::new();
		io.fourcc = civ3_base::fourcc(&tag);
		io.size = size as i32;
		let bound = |offset| {
			Some(BlockBound {
				owner: BlockOwner::Frame,
				offset,
			})
		};
		io.block_begin = bound(0);
		io.block_end = bound(size as u32 - 4);
		RecordBytes {
			io,
			bytes: vec![0; size],
		}
	}

	pub fn dword(&self, at: usize) -> i32 {
		load(&self.bytes, at)
	}

	pub fn set_dword(&mut self, at: usize, value: i32) {
		store(&mut self.bytes, at, value);
	}
}

/// The interface's records that the save reaches through `Interface`.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum HeadlessRecord {
	Console,
	Foreign,
}

impl HeadlessRecord {
	fn of<'a>(self, cx: &'a mut Cx<'_>) -> &'a mut RecordBytes {
		let ui: &mut dyn std::any::Any = cx.ui;
		let ui = ui
			.downcast_mut::<Headless>()
			.expect("the interface is the headless one");
		match self {
			HeadlessRecord::Console => &mut ui.console,
			HeadlessRecord::Foreign => &mut ui.foreign,
		}
	}
}

impl DataIO for HeadlessRecord {
	fn io<'a>(&'a mut self, cx: &'a mut Cx<'_>) -> &'a mut DataIOBase {
		&mut self.of(cx).io
	}
	fn delete_this(&mut self, _cx: &mut Cx<'_>, _free: bool) {
		unreachable!("the interface's records are static")
	}
	fn record_size(&mut self, cx: &mut Cx<'_>) -> u32 {
		self.io(cx).block_record_size()
	}
	fn transfer_object_fields(&mut self, cx: &mut Cx<'_>, transfer: Transfer<'_>) -> bool {
		let record = self.of(cx);
		match transfer {
			Transfer::Write(payload) => {
				payload.copy_from_slice(&record.bytes[..payload.len()]);
			}
			Transfer::Read(payload) => {
				record.bytes[..payload.len()].copy_from_slice(payload);
			}
		}
		true
	}
}

impl Headless {
	/// Queues a rule test's input steps for the next modal loop.
	pub fn queue_input(&mut self, steps: &str) {
		self.input.push_back(steps.to_owned());
	}

	/// Drops the queued input that no modal loop took: whether there was
	/// any.
	pub fn discard_input(&mut self) -> bool {
		let left = !self.input.is_empty();
		self.input.clear();
		left
	}

	/// Console::set_active_unit's part that the save and the hash see: the
	/// unit selected, unless it is already or is moving with its group in
	/// a network game; the old one's `selected` cleared and the new one's
	/// set; no site, no drag, and the flag at 0x4e94 cleared.
	fn select(&mut self, gs: &mut GameState, unit: Option<UnitRef>) {
		if self.current_unit == unit {
			return;
		}
		if let Some(unit_ref) = unit
			&& gs.units[unit_ref].stack_move != 0
			&& is_multiplayer(gs)
		{
			return;
		}
		if let Some(old) = self.current_unit
			&& let Some(old) = gs.units.get_mut(old)
		{
			old.selected = 0;
		}
		if let Some(unit_ref) = unit {
			gs.units[unit_ref].selected = 1;
		}
		self.current_unit = unit;
		let c = &mut self.console;
		c.set_dword(console::SITE_UNIT, -1);
		c.bytes[console::DRAGGING] = 0;
		for k in 0..4 {
			c.set_dword(console::DRAG + 4 * k, -1);
		}
		c.bytes[console::BATTLE_JUST_ENDED] = 0;
	}
}

impl Network for Headless {
	fn mp_player_record(&mut self, _k: u32) -> &mut PlayerData {
		unasked("mp_player_record")
	}
	fn close(&mut self, _gs: &mut GameState, _es: &mut EngineState) -> u32 {
		unasked("close")
	}
	fn host_end(&mut self, _gs: &mut GameState, _es: &mut EngineState) -> u32 {
		unasked("host_end")
	}
	fn poll(&mut self, _gs: &mut GameState, _es: &mut EngineState) {
		unasked("poll")
	}
	fn fight_attacks(&mut self, _gs: &mut GameState, _es: &mut EngineState, _again: bool) -> bool {
		unasked("fight_attacks")
	}
	fn forget_city(&mut self, _gs: &mut GameState, _es: &mut EngineState, _city: i32) {
		unasked("forget_city")
	}
	fn drop_player(&mut self, _gs: &mut GameState, _es: &mut EngineState, _record: i32) {
		unasked("drop_player")
	}
	fn check_for_battles_in_tile(
		&mut self,
		_gs: &mut GameState,
		_es: &mut EngineState,
		_x: i32,
		_y: i32,
	) -> bool {
		unasked("check_for_battles_in_tile")
	}
	fn control_turn(&mut self, _gs: &mut GameState, _es: &mut EngineState) {
		unasked("control_turn")
	}
	fn send_kill_unit(
		&mut self,
		gs: &mut GameState,
		_es: &mut EngineState,
		_unit: i32,
		_killer: i32,
		_count_loss: u8,
		_lose_aircraft_passengers: u8,
		_keep_landmass: u8,
		_keep_landmass_too: u8,
	) {
		// Civ3Peer::send_kill_unit: the network game's message of a unit's despawn,
		// sent only where the game is a network one.
		assert!(
			!is_multiplayer(gs),
			"a rule test despawns in a network game"
		);
	}
	fn send_set_history(
		&mut self,
		_gs: &mut GameState,
		_es: &mut EngineState,
		_player: i32,
		_other: i32,
		_bits: i32,
		_clear: u8,
	) {
		unasked("send_set_history")
	}
	fn send_tech_achieved(
		&mut self,
		_gs: &mut GameState,
		_es: &mut EngineState,
		_player: i32,
		_tech: i32,
		_from_research: u8,
		_quiet: u8,
		_check_advancement: u8,
	) {
		unasked("send_tech_achieved")
	}
	fn send_city_upkeep(
		&mut self,
		_gs: &mut GameState,
		_es: &mut EngineState,
		_city: i32,
		_unused: i32,
	) {
		unasked("send_city_upkeep")
	}
	fn send_animation(
		&mut self,
		_gs: &mut GameState,
		_es: &mut EngineState,
		_unit: i32,
		_animation_kind: i32,
		_despawn_player: i32,
		_interceptor_won: u8,
		_action: i32,
		_x: i32,
		_y: i32,
		_auto_bombard: u8,
		_bomber: i32,
	) {
		unasked("send_animation")
	}
	fn send_governor_settings(
		&mut self,
		_gs: &mut GameState,
		_es: &mut EngineState,
		_city: i32,
		_player: i32,
	) {
		unasked("send_governor_settings")
	}
	fn send_unit_activate(&mut self, _gs: &mut GameState, _es: &mut EngineState, _unit: UnitRef) {
		unasked("send_unit_activate")
	}
	fn send_set_researching(&mut self, _gs: &mut GameState, _es: &mut EngineState, _bulbs: i32) {
		unasked("send_set_researching")
	}
	fn send_unit_upkeep(
		&mut self,
		_gs: &mut GameState,
		_es: &mut EngineState,
		_unit: UnitRef,
		_mark: i32,
	) {
		unasked("send_unit_upkeep")
	}
	fn send_set_memory(
		&mut self,
		_gs: &mut GameState,
		_es: &mut EngineState,
		_from: i32,
		_to: i32,
		_which: i32,
		_value: i32,
	) {
		unasked("send_set_memory")
	}
	fn send_stop_deal(
		&mut self,
		_gs: &mut GameState,
		_es: &mut EngineState,
		_player: i32,
		_other: i32,
		_item_kind: i32,
		_id: i32,
		_amount: i32,
	) {
		unasked("send_stop_deal")
	}
	fn send_ai_action(
		&mut self,
		_gs: &mut GameState,
		_es: &mut EngineState,
		_unit: UnitRef,
		_mark: i32,
	) {
		unasked("send_ai_action")
	}
	fn send_hurry_production(
		&mut self,
		_gs: &mut GameState,
		_es: &mut EngineState,
		_city: i32,
		_reason: i32,
	) {
		unasked("send_hurry_production")
	}
	fn send_move_unit(
		&mut self,
		_gs: &mut GameState,
		_es: &mut EngineState,
		_unit: UnitRef,
		_direction: i32,
	) {
		unasked("send_move_unit")
	}
	fn send_bombard_defend(
		&mut self,
		_gs: &mut GameState,
		_es: &mut EngineState,
		_bombarder: i32,
		_attacker: i32,
	) {
		unasked("send_bombard_defend")
	}
	fn send_nuke_detonate(
		&mut self,
		_gs: &mut GameState,
		_es: &mut EngineState,
		_unit: i32,
		_x: i32,
		_y: i32,
		_sdi: i32,
		_victims: &[i32],
		_roll: i32,
	) {
		unasked("send_nuke_detonate")
	}
	fn send_set_flags(
		&mut self,
		_gs: &mut GameState,
		_es: &mut EngineState,
		_unit: i32,
		_flag: i32,
	) {
		unasked("send_set_flags")
	}
	fn send_promote(
		&mut self,
		_gs: &mut GameState,
		_es: &mut EngineState,
		_unit: i32,
		_experience: i32,
	) {
		unasked("send_promote")
	}
	fn send_espionage_mission(
		&mut self,
		_gs: &mut GameState,
		_es: &mut EngineState,
		_chance: i32,
		_city: i32,
		_reserved_mission_arg: i32,
		_cost: i32,
		_mission: i32,
		_spy_kind: i32,
	) {
		unasked("send_espionage_mission")
	}
	fn send_change_order(
		&mut self,
		_gs: &mut GameState,
		_es: &mut EngineState,
		_unit: i32,
		_orders: i32,
	) {
		unasked("send_change_order")
	}
	fn send_load_transport(
		&mut self,
		_gs: &mut GameState,
		_es: &mut EngineState,
		_unit: i32,
		_carrier: i32,
	) {
		unasked("send_load_transport")
	}
	fn send_interception(
		&mut self,
		_gs: &mut GameState,
		_es: &mut EngineState,
		_interceptor: i32,
		_unit: i32,
		_x: i32,
		_y: i32,
	) {
		unasked("send_interception")
	}
	fn send_city_rename(
		&mut self,
		_gs: &mut GameState,
		_es: &mut EngineState,
		_city: CityRef,
		_name: &[u8],
	) {
		unasked("send_city_rename")
	}
	fn send_complete_bombard(
		&mut self,
		_gs: &mut GameState,
		_es: &mut EngineState,
		_unit: i32,
		_bombard: u8,
		_x: i32,
		_y: i32,
		_territory: i32,
	) {
		unasked("send_complete_bombard")
	}
	fn send_move_ignore_blitz(
		&mut self,
		_gs: &mut GameState,
		_es: &mut EngineState,
		_unit: UnitRef,
		_direction: i32,
	) {
		unasked("send_move_ignore_blitz")
	}
	fn send_stack_remove(&mut self, _gs: &mut GameState, _es: &mut EngineState, _unit: i32) {
		unasked("send_stack_remove")
	}
	fn send_declare_war(
		&mut self,
		_gs: &mut GameState,
		_es: &mut EngineState,
		_player: i32,
		_other: i32,
	) {
		unasked("send_declare_war")
	}
	fn send_add_unit_battle(
		&mut self,
		_gs: &mut GameState,
		_es: &mut EngineState,
		_unit: i32,
		_x: i32,
		_y: i32,
		_attack_direction: i32,
	) {
		unasked("send_add_unit_battle")
	}
	fn send_bombing_run(
		&mut self,
		_gs: &mut GameState,
		_es: &mut EngineState,
		_unit: i32,
		_x: i32,
		_y: i32,
		_direction: i32,
	) {
		unasked("send_bombing_run")
	}
	fn send_cruise_cleanup(
		&mut self,
		_gs: &mut GameState,
		_es: &mut EngineState,
		_unit: i32,
		_x: i32,
		_y: i32,
	) {
		unasked("send_cruise_cleanup")
	}
	fn send_cruise_detonate(
		&mut self,
		_gs: &mut GameState,
		_es: &mut EngineState,
		_unit: i32,
		_direction: i32,
	) {
		unasked("send_cruise_detonate")
	}
	fn send_call_diplo_vote(&mut self, _gs: &mut GameState, _es: &mut EngineState) {
		unasked("send_call_diplo_vote")
	}
	fn send_end_of_game(&mut self, _gs: &mut GameState, _es: &mut EngineState) {
		unasked("send_end_of_game")
	}
	fn game_type(&self) -> i32 {
		unasked("game_type")
	}
}

impl Interface for Headless {
	fn screen_player(&self) -> i32 {
		self.console.dword(console::SCREEN_PLAYER)
	}
	fn set_screen_player(&mut self, player: i32) {
		self.console.set_dword(console::SCREEN_PLAYER, player)
	}
	fn tile_on_screen(&self, gs: &GameState, x: i32, y: i32, margin_x: i32, margin_y: i32) -> bool {
		self.view_tile_on_screen(gs, x, y, margin_x, margin_y)
	}
	fn unit_on_screen(&self, gs: &GameState, unit: UnitRef, margin_x: i32, margin_y: i32) -> bool {
		let (x, y) = (gs.units[unit].x, gs.units[unit].y);
		self.view_tile_on_screen(gs, x, y, margin_x, margin_y)
	}
	fn watches(&self, gs: &GameState, x: i32, y: i32, unit: UnitRef) -> bool {
		self.view_watches(gs, x, y, unit)
	}
	fn screen_tiles(&self) -> ScreenTiles {
		ScreenTiles {
			left: self.console.dword(console::SCREEN_TILE_LEFT),
			top: self.console.dword(console::SCREEN_TILE_TOP),
			right: self.console.dword(console::SCREEN_TILE_RIGHT),
			bottom: self.console.dword(console::SCREEN_TILE_BOTTOM),
		}
	}
	fn selected_unit(&self) -> Option<UnitRef> {
		self.current_unit
	}
	fn shown(&self, _screen: Screen) -> bool {
		unasked("shown")
	}
	fn aerial_city(&self) -> Option<CityRef> {
		// No city view is open.
		Self::no_aerial_city()
	}
	fn popup_script(&self) -> &[u8] {
		unasked("popup_script")
	}
	fn popup_open(
		&mut self,
		_gs: &mut GameState,
		_es: &mut EngineState,
		_kind: PopupKind,
	) -> PopupForm {
		self.popups.insert(PopupFormObject)
	}
	fn popup_text(
		&mut self,
		_gs: &mut GameState,
		_es: &mut EngineState,
		_form: PopupForm,
		_script: &[u8],
		_key: &[u8],
		_choice: i32,
		_field: Option<&[u8]>,
		_flags: u32,
	) -> i32 {
		unasked("popup_text")
	}
	fn popup_base_text(
		&mut self,
		_gs: &mut GameState,
		_es: &mut EngineState,
		_form: PopupForm,
		_key: &[u8],
		_flags: u32,
	) {
		unasked("popup_base_text")
	}
	fn popup_add_text(
		&mut self,
		_gs: &mut GameState,
		_es: &mut EngineState,
		_form: PopupForm,
		_text: &[u8],
		_first: bool,
	) -> i32 {
		unasked("popup_add_text")
	}
	fn popup_add_choice(
		&mut self,
		_gs: &mut GameState,
		_es: &mut EngineState,
		_form: PopupForm,
		_text: &[u8],
		_value: i32,
	) -> i32 {
		unasked("popup_add_choice")
	}
	fn popup_add_field(
		&mut self,
		_gs: &mut GameState,
		_es: &mut EngineState,
		_form: PopupForm,
		_label: &[u8],
		_text: &[u8],
		_size: i32,
	) {
		unasked("popup_add_field")
	}
	fn popup_entered(
		&mut self,
		_gs: &mut GameState,
		_es: &mut EngineState,
		_form: PopupForm,
	) -> Vec<u8> {
		unasked("popup_entered")
	}
	fn popup_title(
		&mut self,
		_gs: &mut GameState,
		_es: &mut EngineState,
		_form: PopupForm,
		_text: &[u8],
	) {
		unasked("popup_title")
	}
	fn popup_add_flags(&mut self, _form: PopupForm, _flags: u32) {
		unasked("popup_add_flags")
	}
	fn popup_sprite_picture(
		&mut self,
		_gs: &mut GameState,
		_es: &mut EngineState,
		_form: PopupForm,
		_picture: SpriteRef,
		_id: i32,
	) {
		unasked("popup_sprite_picture")
	}
	fn popup_drop_picture(
		&mut self,
		_gs: &mut GameState,
		_es: &mut EngineState,
		_form: PopupForm,
		_picture: SpriteRef,
	) {
		// The picture out of the popup's grid, which only its showing draws.
	}
	fn tech_picture(
		&mut self,
		_gs: &mut GameState,
		_es: &mut EngineState,
		_tech: i32,
		_sprite: SpriteRef,
	) {
		unasked("tech_picture")
	}
	fn large_scroll_bars(&mut self, _gs: &mut GameState, _es: &mut EngineState) {
		unasked("large_scroll_bars")
	}
	fn research_menu_open(&mut self, _gs: &mut GameState, _es: &mut EngineState) {
		// The research's context menu, which the rules choose from only for
		// a person.
	}
	fn research_list_open(&mut self, _gs: &mut GameState, _es: &mut EngineState) {
		// The research's list of techs, which the rules fill only for a
		// person.
	}
	fn research_menu_create(&mut self, _gs: &mut GameState, _es: &mut EngineState) {
		unasked("research_menu_create")
	}
	fn research_list_first(
		&mut self,
		_gs: &mut GameState,
		_es: &mut EngineState,
		_text: &[u8],
		_link: i32,
	) {
		unasked("research_list_first")
	}
	fn research_list_add(
		&mut self,
		_gs: &mut GameState,
		_es: &mut EngineState,
		_text: &[u8],
		_link: i32,
	) {
		unasked("research_list_add")
	}
	fn research_list_chosen(&mut self, _gs: &mut GameState, _es: &mut EngineState) -> i32 {
		unasked("research_list_chosen")
	}
	fn research_list_close(&mut self, _gs: &mut GameState, _es: &mut EngineState) {}
	fn research_menu_close(&mut self, _gs: &mut GameState, _es: &mut EngineState) {}
	fn popup_place(&mut self, _gs: &mut GameState, _es: &mut EngineState, _form: PopupForm) {
		unasked("popup_place")
	}
	fn take_down_lesson(&mut self, _gs: &mut GameState, _es: &mut EngineState) {
		unasked("take_down_lesson")
	}
	fn lesson_popup_end(&mut self, _gs: &mut GameState, _es: &mut EngineState) {
		// The headless interface has no lessons' popup.
	}
	fn popup_picture(
		&mut self,
		_gs: &mut GameState,
		_es: &mut EngineState,
		_form: PopupForm,
		_picture: PopupPicture,
		_id: i32,
		_kind: i32,
	) {
		unasked("popup_picture")
	}
	fn popup_show(&mut self, _gs: &mut GameState, _es: &mut EngineState, _form: PopupForm) -> i32 {
		unasked("popup_show")
	}
	fn popup_end(
		&mut self,
		_gs: &mut GameState,
		_es: &mut EngineState,
		_form: PopupForm,
		_how: PopupEnd,
	) {
		unasked("popup_end")
	}
	fn popup_reopen(&mut self, _gs: &mut GameState, _es: &mut EngineState, _form: PopupForm) {
		unasked("popup_reopen")
	}
	fn popup_release(&mut self, _gs: &mut GameState, _es: &mut EngineState, form: PopupForm) {
		self.popups.remove(form);
	}
	fn close_popups(&mut self, _gs: &mut GameState, _es: &mut EngineState, _force: bool) {
		unasked("close_popups")
	}
	fn error(&mut self, _gs: &mut GameState, _es: &mut EngineState, key: &[u8], _code: i32) -> u32 {
		self.errors.push(key.to_vec());
		0
	}
	fn civilopedia_link(&self, _record: i32, _kind: i32) -> i32 {
		unasked("civilopedia_link")
	}
	fn open_civilopedia(
		&mut self,
		_gs: &mut GameState,
		_es: &mut EngineState,
		_key: &[u8],
		_remember: bool,
	) {
		unasked("open_civilopedia")
	}
	fn open_city(
		&mut self,
		_gs: &mut GameState,
		_es: &mut EngineState,
		_city: CityRef,
		_opener: i32,
	) {
		unasked("open_city")
	}
	fn open_advisor(&mut self, _gs: &mut GameState, _es: &mut EngineState, _advisor: i32) {
		unasked("open_advisor")
	}
	fn open_espionage(&mut self, _gs: &mut GameState, _es: &mut EngineState, _row: i32) {
		unasked("open_espionage")
	}
	fn diplomacy(
		&mut self,
		gs: &mut GameState,
		_es: &mut EngineState,
		_message: i32,
		_arg: i32,
		civ: i32,
		no_audience: u8,
		_meeting: u8,
		_their_proposal: u8,
		_our_offers: Option<&mut OfferList>,
		_their_offers: Option<&mut OfferList>,
	) {
		// DiplomacyWindow::start_diplomacy as far as the AI's audience: an AI
		// that asks a single-player game's person for one shows its popup
		// (str_confirm_diplomacy), which the tests' queued click at
		// (730, 252) declines, and the screen does not open. The screen
		// itself (its words, the leader's animation, its clicks) is the
		// app's rule tests'.
		let id = crate::state::player(gs, civ as u32).id;
		assert!(
			no_audience == 0
				&& gs.game.human_players & civ3_base::x86::bit(id) == 0
				&& !is_multiplayer(gs),
			"the diplomacy screen opens: the app's rule tests"
		);
		let answer = self.input.pop_front();
		assert_eq!(
			answer.as_deref(),
			Some("click 730 252"),
			"the AI's audience is declined"
		);
	}
	fn name_unit(
		&mut self,
		_gs: &mut GameState,
		_es: &mut EngineState,
		_u: UnitRef,
		_leader: bool,
	) {
		unasked("name_unit")
	}
	fn confirm_population_unit(
		&mut self,
		_gs: &mut GameState,
		_es: &mut EngineState,
		_type: i32,
		_city: CityRef,
	) -> i32 {
		unasked("confirm_population_unit")
	}
	fn choose_build(
		&mut self,
		_gs: &mut GameState,
		_es: &mut EngineState,
		_city: CityRef,
		_type: i32,
		_id: i32,
	) -> BuildChoice {
		unasked("choose_build")
	}
	fn choose_build_end(&mut self, _gs: &mut GameState, _es: &mut EngineState) {
		unasked("choose_build_end")
	}
	fn wonder_movie(
		&mut self,
		_gs: &mut GameState,
		_es: &mut EngineState,
		_building: i32,
		_city: CityRef,
	) {
		unasked("wonder_movie")
	}
	fn needs_improvement(
		&mut self,
		_gs: &mut GameState,
		_es: &mut EngineState,
		_city: CityRef,
		_building: i32,
	) {
		unasked("needs_improvement")
	}
	fn in_diplomacy(&self) -> bool {
		// The diplomacy screen is open only while diplomacy() runs it.
		false
	}
	fn era_splash(&mut self, _gs: &mut GameState, _es: &mut EngineState, _era: i32) {
		unasked("era_splash")
	}
	fn new_government_available(&mut self, _gs: &mut GameState, _es: &mut EngineState, _tech: i32) {
		unasked("new_government_available")
	}
	fn palace_view(&mut self, _gs: &mut GameState, _es: &mut EngineState, _palace: i32) {
		unasked("palace_view")
	}
	fn palace_view_parts(&self) -> i32 {
		unasked("palace_view_parts")
	}
	fn end_screens(
		&mut self,
		_gs: &mut GameState,
		_es: &mut EngineState,
		_kind: i32,
		_winner: i32,
	) {
		unasked("end_screens")
	}
	fn player_setup_open(&mut self, _gs: &mut GameState, _es: &mut EngineState) {
		unasked("player_setup_open")
	}
	fn player_setup_run(
		&mut self,
		_gs: &mut GameState,
		_es: &mut EngineState,
		_civs: &mut [i32],
		_leader: &mut CustomLeaderInfo,
		_new_game: bool,
	) -> (i32, bool) {
		unasked("player_setup_run")
	}
	fn player_setup_close(&mut self, _gs: &mut GameState, _es: &mut EngineState) {
		unasked("player_setup_close")
	}
	fn file_window_open(&mut self, _gs: &mut GameState, _es: &mut EngineState) {
		unasked("file_window_open")
	}
	fn file_window_create(&mut self, _gs: &mut GameState, _es: &mut EngineState, _caption: u32) {
		unasked("file_window_create")
	}
	fn file_window_set_file(&mut self, _gs: &mut GameState, _es: &mut EngineState, _path: &[u8]) {
		unasked("file_window_set_file")
	}
	fn file_window_add_extension(
		&mut self,
		_gs: &mut GameState,
		_es: &mut EngineState,
		_extension: &[u8],
	) {
		unasked("file_window_add_extension")
	}
	fn file_window_choose(
		&mut self,
		_gs: &mut GameState,
		_es: &mut EngineState,
		_save: bool,
	) -> Option<Vec<u8>> {
		unasked("file_window_choose")
	}
	fn file_window_reset(&mut self, _gs: &mut GameState, _es: &mut EngineState) {
		unasked("file_window_reset")
	}
	fn file_window_close(
		&mut self,
		_gs: &mut GameState,
		_es: &mut EngineState,
		_how: FileWindowEnd,
	) {
		unasked("file_window_close")
	}
	fn in_game(&self, _gs: &GameState) -> bool {
		unasked("in_game")
	}
	fn lay_out_loaded_views(&mut self, _gs: &mut GameState, _es: &mut EngineState) {
		unasked("lay_out_loaded_views")
	}
	fn play_end(&mut self, _gs: &mut GameState, _es: &mut EngineState, _space_race: bool) {
		unasked("play_end")
	}
	fn popup_player_list(&mut self, _list: i32) {
		unasked("popup_player_list")
	}
	fn map_message(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		_x: i32,
		_y: i32,
		_key: &[u8],
		_pause: i32,
	) {
		// Console::set_message: its sound, then the message shown on the
		// map, which is the interface's own.
		crate::audio_policy::play_civ_sound(&mut Cx { gs, es, ui: self }, 0x17);
	}
	fn notice(
		&mut self,
		_gs: &mut GameState,
		_es: &mut EngineState,
		_key: &[u8],
		_action: NoticeAction,
	) {
		unasked("notice")
	}
	fn show_traveler_report(
		&mut self,
		_gs: &mut GameState,
		_es: &mut EngineState,
		_player: i32,
		_building: i32,
	) {
		// The travelers' report: the popup's text and the log's notice.
	}
	fn log(&mut self, _gs: &mut GameState, _es: &mut EngineState, _text: &[u8], _x: i32, _y: i32) {
		// The main GUI's log.
	}
	fn game_saved(&mut self, _autosave: bool) {}
	fn hut_message(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		player: i32,
		x: i32,
		y: i32,
		_tribe: i32,
		kind: i32,
		_value: HutValue<'_>,
		_extra: i32,
	) {
		// Console::hut_message: for the screen's player alone, the
		// outcome's text and its map message, or for a tech the game's
		// popup shown, which no rule test reaches.
		const TECH: i32 = 6;
		const BARBARIANS: i32 = 7;
		if player != self.screen_player() || !(0..=BARBARIANS).contains(&kind) {
			return;
		}
		assert!(
			kind != TECH,
			"a rule test's person learns a tech from a hut"
		);
		self.map_message(gs, es, x, y, b"", 1);
	}
	fn disorder_report(
		&mut self,
		_gs: &mut GameState,
		_es: &mut EngineState,
		_city: CityRef,
		_deferred: bool,
	) {
		unasked("disorder_report")
	}
	fn civ_destroyed(
		&mut self,
		_gs: &mut GameState,
		_es: &mut EngineState,
		_dead: i32,
		_killer: i32,
	) {
		unasked("civ_destroyed")
	}
	fn busy(&self) -> bool {
		false
	}
	fn progress_begin(&mut self, _gs: &mut GameState, _es: &mut EngineState, _steps: u32) {}
	fn progress(&mut self, _gs: &mut GameState, _es: &mut EngineState, _step: u32, _text: &[u8]) {}
	fn end_busy(&mut self, _gs: &mut GameState, _es: &mut EngineState) {}
	fn redraw_screen(&mut self) {
		// A redraw of the whole screen.
	}
	fn redraw_map(&mut self) {
		self.animator.map_redraw = true;
	}
	fn redraw_sight(&mut self) {
		self.animator.sight_redraw = true;
	}
	fn refresh_map(
		&mut self,
		_gs: &mut GameState,
		_es: &mut EngineState,
		_x: i32,
		_y: i32,
		_level: i32,
	) {
		// The map view\'s tiles around (x, y) drawn anew.
	}
	fn redraw_all_tiles(&mut self, _gs: &mut GameState, _es: &mut EngineState) {
		// The map view's tiles drawn anew.
	}
	fn refresh_minimap(&mut self, _bits: u32) {
		// The main screen's flags of what of the map to draw anew.
	}
	fn remove_tile_effect(
		&mut self,
		_gs: &mut GameState,
		_es: &mut EngineState,
		_effect: TileEffectRef,
	) {
		unasked("remove_tile_effect")
	}
	fn redraw_tile(&mut self, _x: i32, _y: i32) {
		// The main screen's list of tiles to redraw, which only its paint
		// reads.
	}
	fn redraw_explored_tile(
		&mut self,
		_gs: &mut GameState,
		_es: &mut EngineState,
		_x: i32,
		_y: i32,
	) {
		// The main screen's drawing of a tile anew.
	}
	fn draw_tile(&mut self, _gs: &mut GameState, _es: &mut EngineState, _x: i32, _y: i32) {
		// The main screen's drawing of a tile.
	}
	fn extend_dirty(&mut self, x: i32, y: i32) {
		self.view_extend_dirty(x, y);
	}
	fn refresh(&mut self, _gs: &mut GameState, _es: &mut EngineState, _screen: Screen) {
		// A screen's window drawn anew.
	}
	fn city_changed(&mut self, _gs: &mut GameState, _es: &mut EngineState) {
		// The city screen, never open here, drawn anew.
	}
	fn city_drafted(&mut self, _gs: &mut GameState, _es: &mut EngineState) {
		// The city screen, never shown here, after a draft.
	}
	fn spaceship_changed(&mut self, _gs: &mut GameState, _es: &mut EngineState, _locked: bool) {
		unasked("spaceship_changed")
	}
	fn show_tile(&mut self, gs: &mut GameState, _es: &mut EngineState, x: i32, y: i32) -> bool {
		// Console::show_tile: the view centred on a tile not well within
		// it (whose pump of the pending keys is the interface's), and
		// whether it moved.
		let shown = self.view_tile_on_screen(gs, x, y, 4, 6);
		if !shown {
			self.view_center_on(gs, x, y, false);
		}
		!shown
	}
	fn center_on(
		&mut self,
		gs: &mut GameState,
		_es: &mut EngineState,
		x: i32,
		y: i32,
		force: i32,
		_always: bool,
	) {
		self.view_center_on(gs, x, y, force != 0);
	}
	fn scroll_back(&mut self, gs: &mut GameState, _es: &mut EngineState) {
		let (x, y) = (
			self.console.dword(console::SCROLL_X),
			self.console.dword(console::SCROLL_Y),
		);
		self.view_scroll_to(gs, x, y, true);
	}
	fn select_unit(
		&mut self,
		gs: &mut GameState,
		_es: &mut EngineState,
		unit: Option<UnitRef>,
		_regroup: u32,
	) {
		self.select(gs, unit)
	}
	fn new_selectable_unit(
		&mut self,
		_gs: &mut GameState,
		_es: &mut EngineState,
		_owner: i32,
		_id: i32,
	) {
		// The main screen's list of the units its player cycles through,
		// which only its turn's input reads.
	}
	fn play_unit(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		unit: UnitRef,
		kind: i32,
		_pump: bool,
	) {
		self.play_unit_now(gs, es, unit, kind);
	}
	fn run_animations(&mut self, gs: &mut GameState, es: &mut EngineState) {
		self.run_frame(gs, es);
	}
	fn wait(&mut self, gs: &mut GameState, es: &mut EngineState, ms: i32, _pump: bool) {
		self.wait_now(gs, es, ms);
	}
	fn collect_units(&mut self, gs: &mut GameState, _es: &mut EngineState) {
		self.collect_units_now(gs);
	}
	fn add_moving(&mut self, unit: UnitRef) -> i32 {
		self.animator.add_moving_unit(unit)
	}
	fn drop_moving(&mut self, unit: UnitRef) {
		self.animator.remove_moving_unit(unit);
	}
	fn forget_unit(&mut self, gs: &mut GameState, unit: UnitRef) {
		self.forget_unit_now(gs, unit);
	}
	fn set_animating(&mut self, on: bool) {
		self.animator.animating = on;
	}
	fn animating(&self) -> bool {
		self.animator.animating
	}
	fn show_battle(&mut self, on: bool) {
		if on {
			self.animator.battle_shown |= 1;
		} else {
			self.animator.battle_shown &= !1;
		}
	}
	fn end_shown_battle(&mut self) {
		self.console.bytes[console::BATTLE_JUST_ENDED] = 1;
		self.animator.battle_shown &= !1;
	}
	fn add_battle_unit(&mut self, unit: UnitRef) {
		self.animator.battle_units.push(unit);
	}
	fn add_battle_effect(&mut self, effect: AnimationRef) {
		self.animator.battle_effects.push(effect);
	}
	fn clear_battle_units(&mut self) {
		self.animator.battle_units.clear();
	}
	fn clear_battle_effects(&mut self) {
		self.animator.battle_effects.clear();
	}
	fn moving_count(&self) -> i32 {
		self.animator.moving.len() as i32
	}
	fn update_animations(&mut self, gs: &mut GameState, es: &mut EngineState) {
		self.update_now(gs, es);
	}
	fn end_moves(&mut self, gs: &mut GameState, es: &mut EngineState) {
		self.end_moves_now(gs, es);
	}
	fn toggle_shaking(&mut self) {
		self.animator.shaking = !self.animator.shaking;
	}
	fn keep_cursor(&mut self) {
		self.animator.keep_cursor = true;
	}
	fn frame_surface(&mut self, _gs: &mut GameState, es: &mut EngineState) -> Buffer {
		Buffer::new(&mut Statics(es))
	}
	fn end_frame_surface(
		&mut self,
		_gs: &mut GameState,
		es: &mut EngineState,
		mut surface: Buffer,
	) {
		surface.destruct(&mut Statics(es));
	}
	fn front_end(&mut self, _gs: &mut GameState, _es: &mut EngineState, _loaded: bool) -> i32 {
		unasked("front_end")
	}
	fn game_running(&mut self, _gs: &mut GameState, _es: &mut EngineState) {
		unasked("game_running")
	}
	fn start_turns(&mut self, gs: &mut GameState, _es: &mut EngineState) {
		// Console::start_turns: the view scrolled to the map's corner,
		// then its fonts made.
		self.view_scroll_to(gs, 0, 0, false);
		self.turns_started = true;
	}
	fn lay_out_advisor_map(&mut self, _gs: &mut GameState, _es: &mut EngineState) {
		unasked("lay_out_advisor_map")
	}
	fn history_book_start(&mut self, _gs: &mut GameState, _es: &mut EngineState) {
		// GreatBooksPopup::start: the book's start, its year the interface's.
		self.history_book_started = true;
	}
	fn show_main_screen(&mut self, _gs: &mut GameState, _es: &mut EngineState, _x: i32, _y: i32) {
		unasked("show_main_screen")
	}
	fn debug_start(&mut self, _gs: &mut GameState, _es: &mut EngineState) {
		unasked("debug_start")
	}
	fn start_turn_timer(&mut self, _gs: &mut GameState, _es: &mut EngineState) {
		unasked("start_turn_timer")
	}
	fn stop_turn_timer(&mut self, _gs: &mut GameState, _es: &mut EngineState) {
		unasked("stop_turn_timer")
	}
	fn turn_waiting(&self) -> bool {
		self.turn_waiting
	}
	fn set_turn_waiting(&mut self, waiting: bool) {
		self.turn_waiting = waiting;
	}
	fn history_book(&mut self, _gs: &mut GameState, _es: &mut EngineState, era: i32) {
		// GreatBooksPopup::turn: the book shown, a modal popup that no rule test
		// reaches, where it has been started and enough years have passed;
		// an unstarted book shows nothing.
		assert!(
			!self.history_book_started,
			"a rule test reaches the history book (era {era})"
		);
	}
	fn hide_main(&mut self, _gs: &mut GameState, _es: &mut EngineState) {
		unasked("hide_main")
	}
	fn end_messages(&mut self) {
		unasked("end_messages")
	}
	fn show_turn_screens(&mut self, _gs: &mut GameState, _es: &mut EngineState) {
		unasked("show_turn_screens")
	}
	fn end_human_turn(&mut self, _gs: &mut GameState, _es: &mut EngineState) {
		unasked("end_human_turn")
	}
	fn skip_if_sitting_out(&mut self, gs: &mut GameState, _es: &mut EngineState, player: i32) {
		// Console::player_sits_out and skip_units: a human player whose
		// leader skips the first turns has its units skip their turn.
		let id = crate::state::player(gs, player as u32).id;
		if gs.game.human_players & civ3_base::x86::bit(id) == 0
			|| gs.scenario.leader_count <= 0
			|| gs.scenario.first_human_player <= -1
			|| id == 0
		{
			return;
		}
		let leader = crate::state::scenario::record(
			gs.scenario.leaders.as_deref(),
			if id > 0 { id - 1 } else { id },
		);
		if leader.skip_first_turn <= gs.game.turn {
			return;
		}
		for unit_id in 0..=gs.unit_list.last {
			if let Some(unit) = crate::state::find_unit(gs, unit_id)
				&& gs.units[unit].owner == player
			{
				crate::unit::Unit::skip_turn(gs, unit);
			}
		}
	}
	fn pause_input(&mut self, _gs: &mut GameState, _es: &mut EngineState) {
		unasked("pause_input")
	}
	fn resume_input(&mut self, _gs: &mut GameState, _es: &mut EngineState) {}
	fn leave_main(&mut self, _gs: &mut GameState, _es: &mut EngineState) {
		unasked("leave_main")
	}
	fn console_record(&mut self) -> Box<dyn DataIO> {
		Box::new(HeadlessRecord::Console)
	}
	fn foreign_advisor_record(&mut self) -> Box<dyn DataIO> {
		Box::new(HeadlessRecord::Foreign)
	}
	fn loading(&self) -> bool {
		self.loading
	}
	fn set_loading(&mut self, loading: bool) {
		self.loading = loading;
	}
	// The tests' settings are the defaults, whose starting rates a new
	// player already has.
	fn set_start_rates_pending(&mut self, _players: u32) {}
	fn take_start_rates(&mut self, _gs: &mut GameState, _es: &mut EngineState) {}
	fn set_tech_tree_theft(&mut self, _thief: i32, _victim: i32) {
		unasked("set_tech_tree_theft")
	}
	fn add_list_defaults_flags(&mut self, _bits: u32) {
		unasked("add_list_defaults_flags")
	}
	fn send_session_setup(&mut self, _gs: &mut GameState, _es: &mut EngineState) {
		unasked("send_session_setup")
	}
	fn start_fonts(&mut self, _gs: &mut GameState, _es: &mut EngineState) {}
	fn start_up_screens(&mut self, gs: &mut GameState, _es: &mut EngineState) {
		// screens_start_up's Civ3Painter::init of the scenario's map's
		// renderer: its place on the screen, the whole screen, which the
		// main screen's view centres in; no city shown on it. Its surface
		// and the other screens are the interface's own.
		let (width, height) = (gs.scenario.screen_width, gs.scenario.screen_height);
		let renderer = &mut gs.scenario.map.renderer;
		renderer.area_left = 0;
		renderer.area_top = 0;
		renderer.area_right = width;
		renderer.area_bottom = height;
		renderer.city = None;
	}
	fn start_up_advisor_ai(&mut self) {}
	fn load_scenario_art(&mut self, gs: &mut GameState, es: &mut EngineState, _keep: bool) {
		// load_misc_sprites's load_necessary_sprites: the explosions' shade
		// tables made anew from Art\ExplosionPalette.pcx, which the scenario
		// holds and the hash sees.
		gs.scenario.explosion_palette = None;
		let path = {
			let mut cx = Cx { gs, es, ui: self };
			Scenario::resolve(&mut cx, source_literals::STR_EXPLOSION_PALETTE, true).to_vec()
		};
		let mut tables = None;
		load_civ3_color_tables(&mut Statics(es), &mut tables, &path);
		gs.scenario.explosion_palette = tables;
	}
	fn free_scenario_art(&mut self, _gs: &mut GameState, _es: &mut EngineState) {
		unasked("free_scenario_art")
	}
	fn construct_map_renderer(
		&mut self,
		_es: &mut EngineState,
		renderer: &mut crate::engine::map_renderer::Civ3Painter,
	) {
		renderer.surface.buffer_vtable.vtable = vtable!(CIV3_PAINTER_VTABLE);
	}
	fn map_renderer_end(&mut self, _gs: &mut GameState, _es: &mut EngineState) {
		unasked("map_renderer_end")
	}
	fn reset_palace_view(&mut self) {}
	fn reset_screens(&mut self, _gs: &mut GameState, _es: &mut EngineState) {
		// The foreign advisor's reset_for_game: its mode 0; its boxes
		// stay while a game loads.
		self.foreign.set_dword(foreign::MODE, 0);
		if !self.loading {
			for i in 0..6 {
				self.foreign.bytes[foreign::MODE_0_BOXES + i] = u8::from(i < 2);
			}
			for i in 0..3 {
				self.foreign.bytes[foreign::MODE_1_BOXES + i] = u8::from(i < 2);
			}
		}
	}
	fn set_popup_script(&mut self, _gs: &mut GameState, _es: &mut EngineState, _path: &[u8]) {}
	fn scenario_screen_open(
		&mut self,
		_gs: &mut GameState,
		_es: &mut EngineState,
		_scenarios: i32,
	) {
	}
	fn scenario_screen_run(&mut self, _gs: &mut GameState, _es: &mut EngineState) -> Vec<u8> {
		unasked("scenario_screen_run")
	}
	fn scenario_screen_close(&mut self, _gs: &mut GameState, _es: &mut EngineState) {}
	fn reset_animations(&mut self, _gs: &mut GameState) {
		self.reset_animator();
	}
	fn turns_started(&self) -> bool {
		self.turns_started
	}
	fn new_game(&mut self, _gs: &mut GameState, _es: &mut EngineState) {
		unasked("new_game")
	}
	fn reset_main_screen(&mut self, gs: &mut GameState, _es: &mut EngineState) {
		// Console's reset: no site, the units' 0x24c cleared and the list
		// it cycles through emptied, and no dirty area.
		self.console.set_dword(console::SITE_UNIT, -1);
		for id in 0..=gs.unit_list.last {
			if let Some(unit) = crate::state::find_unit(gs, id) {
				gs.units[unit].in_selection_cycle = 0;
			}
		}
		for k in 0..4 {
			self.console.set_dword(console::DIRTY_AREA + 4 * k, -1);
		}
	}
	fn show_grid(&mut self, _gs: &mut GameState, _es: &mut EngineState) {
		unasked("show_grid")
	}
	fn pump_messages(&mut self, _gs: &mut GameState, _es: &mut EngineState) {
		// The headless interface has no windows, so no message is pending.
	}
	fn do_all_tasks(&mut self, _gs: &mut GameState, _es: &mut EngineState) {
		// The headless interface has no windows, so no message is pending.
	}
	fn pump_keyboard(&mut self, _gs: &mut GameState, _es: &mut EngineState) {
		// The headless interface has no windows, so no message is pending.
	}
	fn pump_mouse(&mut self, _gs: &mut GameState, _es: &mut EngineState) {
		// The headless interface has no windows, so no message is pending.
	}
	fn pump_mouse_step(&mut self, _gs: &mut GameState, _es: &mut EngineState) {
		// The headless interface has no windows, so no message is pending.
	}
	fn flush_paint_messages(&mut self, _gs: &mut GameState, _es: &mut EngineState) {}
	fn game_prepare_screens(&mut self, _gs: &mut GameState, _es: &mut EngineState) {
		// The headless interface has no windows, so no message is pending.
	}
	fn process_text_snippet(
		&mut self,
		_gs: &mut GameState,
		_es: &mut EngineState,
		_input: &[u8],
		_output: &mut [u8],
	) -> u32 {
		unasked("process_text_snippet")
	}
	fn get_save_name(
		&mut self,
		_gs: &mut GameState,
		_es: &mut EngineState,
		_out: &mut [u8],
		_unread: u32,
	) -> i32 {
		unasked("save_file_dialog")
	}
	fn sound_set_up(&mut self, _gs: &mut GameState, _es: &mut EngineState, _system: &mut u16) {
		unasked("sound_set_up")
	}
	fn is_key_down(&mut self, _gs: &mut GameState, _es: &mut EngineState, _key: u32) -> bool {
		false
	}
}
