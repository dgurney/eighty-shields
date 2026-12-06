//! An interface for the tests, which ask nothing of it but the error boxes of
//! the counts a loader does not expect, which it keeps, the progress dialog's
//! steps of the map's generation, which it drops, and what the game's interface
//! (`civ3-ui`) does in a game's start-up and load, and in the rules the rule
//! tests run, that the game's state, the save, the value hash or the clock can
//! see, which it stands in for:
//!
//! - the main screen's CNSL record and the foreign advisor's FAXX, kept as
//! the bytes read and written back as kept, the screen player read from
//! CNSL's first dword, and the fields of both that the interface changes in
//! a load (`select_unit`'s, the foreign advisor's `reset_for_game`'s);
//! - the main screen's selected unit (`select_unit`, `selected_unit`),
//! which sets the units' `selected` flags, and its reset at a load;
//! - the flags of a turn's wait, of a load and of the turns' start;
//! - the vtable that the map renderer's constructor writes, which the value
//! hash reads;
//! - of the scenario's art that a load of a scenario reads anew, the
//! explosions' shade tables, which the scenario holds and the value hash
//! sees;
//! - the main screen's view (`screen`): its scroll and the tiles it shows
//! in CNSL's fields, the map renderer's area of the whole 1024x768 screen
//! that the screens' start-up sets, and the view's moves (`center_on`,
//! `show_tile`, `scroll_back`, the turns' start), which decide which units
//! it watches and which moves it animates;
//! - the main screen's animator (`screen`, `animation`): the units it
//! moves, collects and shows in battle, the ends of their moves, and its
//! frames, which step the units' animations as the engine does and present
//! the window at the update rate the presenter charges to the virtual
//! clock, so that its plays and waits take the clock's time as the
//! interface's do;
//! - the units a human player who sits out the first turns skips, the map
//! message's sound and a hut's map message for the screen's player, and the
//! network despawn message, which the tests never send;
//! - the popups' handles, opened and released, and the AI's audience popup
//! of the diplomacy screen, which the tests' queued input declines;
//! - the history book's start, whose book no rule test reaches, and the
//! window messages, of which none is pending.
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
use civ3_engine::graphics::shade_tables::shade_tables_make;
use civ3_engine::pcx::Surface;
use civ3_engine::state::EngineState;
use civ3_engine::timer::Statics;

use crate::city::CityRef;
use crate::engine::dataio::{BlockBound, BlockOwner, DataIO, DataIOBase, Transfer};
use crate::interface::*;
use crate::net::mp_player::Record;
use crate::net::multiplayer::is_multiplayer;
use crate::new_game::CustomLeader;
use crate::player::TripleList;
use crate::scenario::Scenario;
use crate::state::{Cx, GameState};
use crate::tile_effect::TileEffectRef;
use crate::unit::UnitRef;

mod animation;
mod screen;

pub use screen::Animator;

mod source_literals {
	civ3_base::string!(pub str_explosion_palette = b"Art\\ExplosionPalette.pcx");
}

pub struct Headless {
	/// The keys of the error boxes shown.
	pub errors: Vec<Vec<u8>>,
	/// The main screen's CNSL record (MainScreen+0x4dbc to 0x4e9f).
	pub console: RecordBytes,
	/// The foreign advisor's FAXX record (ForeignRecord+0x1c to 0x73).
	pub foreign: RecordBytes,
	/// The main screen's selected unit (its unit holder's current_unit).
	pub current_unit: Option<UnitRef>,
	/// MainScreen::turn_waiting.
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
	pub animator: Animator,
	/// The popup forms the rules have open, which no rule test shows.
	pub popups: Arena<PopupFormObject>,
	/// Whether the history book has started (HistoryBook::started).
	pub history_book_started: bool,
	/// Whether what no rule test asks answers as a screen that shows
	/// nothing and takes its first choice, for a test that plays whole
	/// turns (the crafted saves'), rather than failing the test.
	pub plays: bool,
}

impl Default for Headless {
	fn default() -> Self {
		let mut console = RecordBytes::new(b"CNSL", console::size);
		// MainScreen::MainScreen's values of the record's fields: no site,
		// no drag, no dirty area.
		for at in [console::site_unit, console::site_x, console::site_y] {
			console.set_dword(at, -1);
		}
		for k in 0..4 {
			console.set_dword(console::drag + 4 * k, -1);
			console.set_dword(console::dirty_area + 4 * k, -1);
		}
		Headless {
			errors: Vec::new(),
			console,
			foreign: RecordBytes::new(b"FAXX", foreign::size),
			current_unit: None,
			turn_waiting: false,
			loading: false,
			turns_started: false,
			input: VecDeque::new(),
			animator: Animator::default(),
			popups: Arena::new(),
			history_book_started: false,
			plays: false,
		}
	}
}

impl Headless {
	/// What no rule test asks of the interface: where the test plays whole
	/// turns, a screen's nothing (no choice but the first, no text, no
	/// object); else the test fails.
	fn unasked<T: Default>(&self, what: &str) -> T {
		assert!(self.plays, "the tests ask nothing of the interface: {what}");
		T::default()
	}
}

/// The CNSL record's fields that the stand-ins read or write, by their
/// offsets in its payload (from MainScreen+0x4dbc).
pub mod console {
	pub const size: usize = 0xe4;
	pub const screen_player: usize = 0x00;
	pub const site_unit: usize = 0x04;
	pub const site_x: usize = 0x08;
	pub const site_y: usize = 0x0c;
	pub const dirty_area: usize = 0xa0;
	pub const screen_tile_left: usize = 0xb4;
	pub const screen_tile_right: usize = 0xb8;
	pub const screen_tile_top: usize = 0xbc;
	pub const screen_tile_bottom: usize = 0xc0;
	pub const dragging: usize = 0xc4;
	pub const drag: usize = 0xc8;
	pub const unknown_4e94: usize = 0xd8;
	pub const scroll_x: usize = 0xdc;
	pub const scroll_y: usize = 0xe0;
}

/// The FAXX record's fields that the stand-ins write, by their offsets in
/// its payload (from ForeignRecord+0x1c).
pub mod foreign {
	pub const size: usize = 0x58;
	pub const mode: usize = 0x00;
	pub const mode_0_boxes: usize = 0x2c;
	pub const mode_1_boxes: usize = 0x32;
}

/// An interface's record as the bytes of its payload, with its DataIO base:
/// read, it keeps what the file holds; written, it gives that back.
pub struct RecordBytes {
	pub io: DataIOBase,
	pub bytes: Vec<u8>,
}

impl RecordBytes {
	fn new(tag: &[u8; 4], size: usize) -> Self {
		let mut io = DataIOBase::new();
		io.fourcc = civ3_base::fourcc(tag);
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
	fn delete_this(&mut self, cx: &mut Cx<'_>, flags: u32) {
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

	/// MainScreen::select_unit's part that the save and the hash see: the
	/// unit selected, unless it is already or is moving with its group in
	/// a network game; the old one's `selected` cleared and the new one's
	/// set; no site, no drag, and the flag at 0x4e94 cleared.
	fn select(&mut self, gs: &mut GameState, unit: Option<UnitRef>) {
		if self.current_unit == unit {
			return;
		}
		if let Some(u) = unit
			&& gs.units[u].group_move != 0
			&& is_multiplayer(gs)
		{
			return;
		}
		if let Some(old) = self.current_unit
			&& let Some(old) = gs.units.get_mut(old)
		{
			old.selected = 0;
		}
		if let Some(u) = unit {
			gs.units[u].selected = 1;
		}
		self.current_unit = unit;
		let c = &mut self.console;
		c.set_dword(console::site_unit, -1);
		if c.bytes[console::dragging] != 0 {
			c.bytes[console::dragging] = 0;
		}
		for k in 0..4 {
			c.set_dword(console::drag + 4 * k, -1);
		}
		if c.bytes[console::unknown_4e94] != 0 {
			c.bytes[console::unknown_4e94] = 0;
		}
	}
}

impl Network for Headless {
	fn mp_player_record(&mut self, k: u32) -> &mut Record {
		unreachable!("the tests ask nothing of the interface: mp_player_record")
	}
	fn close(&mut self, gs: &mut GameState, es: &mut EngineState) -> u32 {
		self.unasked("close")
	}
	fn host_end(&mut self, gs: &mut GameState, es: &mut EngineState) -> u32 {
		self.unasked("host_end")
	}
	fn poll(&mut self, gs: &mut GameState, es: &mut EngineState) {
		self.unasked("poll")
	}
	fn fight_attacks(&mut self, gs: &mut GameState, es: &mut EngineState, again: bool) -> bool {
		self.unasked("fight_attacks")
	}
	fn forget_city(&mut self, gs: &mut GameState, es: &mut EngineState, city: i32) {
		self.unasked("forget_city")
	}
	fn drop_player(&mut self, gs: &mut GameState, es: &mut EngineState, record: i32) {
		self.unasked("drop_player")
	}
	fn check_current_combat(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		x: i32,
		y: i32,
	) -> bool {
		self.unasked("check_current_combat")
	}
	fn run_game(&mut self, gs: &mut GameState, es: &mut EngineState) {
		self.unasked("run_game")
	}
	fn despawn(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		unit: i32,
		killer: i32,
		count_loss: u8,
		lose_aircraft_passengers: u8,
		keep_landmass: u8,
		keep_landmass_too: u8,
	) {
		// MpObject::despawn: the network game's message of a unit's despawn,
		// sent only where the game is a network one.
		assert!(
			!is_multiplayer(gs),
			"a rule test despawns in a network game"
		);
	}
	fn send_diplomacy(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		player: i32,
		other: i32,
		bits: i32,
		clear: u8,
	) {
		self.unasked("send_diplomacy")
	}
	fn unlock_technology(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		player: i32,
		tech: i32,
		researched: u8,
		silent: u8,
		era_check: u8,
	) {
		self.unasked("unlock_technology")
	}
	fn send_city(&mut self, gs: &mut GameState, es: &mut EngineState, city: i32, unused: i32) {
		self.unasked("send_city")
	}
	fn send_unit_action(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		unit: i32,
		unknown_34: i32,
		other: i32,
		flag: u8,
		action: i32,
		x: i32,
		y: i32,
		flag_b: u8,
		target: i32,
	) {
		self.unasked("send_unit_action")
	}
	fn send_city_owner(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		city: i32,
		player: i32,
	) {
		self.unasked("send_city_owner")
	}
	fn unit_wake(&mut self, gs: &mut GameState, es: &mut EngineState, unit: UnitRef) {
		self.unasked("unit_wake")
	}
	fn send_research(&mut self, gs: &mut GameState, es: &mut EngineState, bulbs: i32) {
		self.unasked("send_research")
	}
	fn send_unit_moved(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		unit: UnitRef,
		mark: i32,
	) {
		self.unasked("send_unit_moved")
	}
	fn send_relation(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		from: i32,
		to: i32,
		which: i32,
		value: i32,
	) {
		self.unasked("send_relation")
	}
	fn send_end_deal_item(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		player: i32,
		other: i32,
		item_kind: i32,
		id: i32,
		amount: i32,
	) {
		self.unasked("send_end_deal_item")
	}
	fn send_unit(&mut self, gs: &mut GameState, es: &mut EngineState, unit: UnitRef, mark: i32) {
		self.unasked("send_unit")
	}
	fn send_hurry(&mut self, gs: &mut GameState, es: &mut EngineState, city: i32, reason: i32) {
		self.unasked("send_hurry")
	}
	fn send_battle(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		unit: UnitRef,
		direction: i32,
	) {
		self.unasked("send_battle")
	}
	fn send_defensive_bombard(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		bombarder: i32,
		attacker: i32,
	) {
		self.unasked("send_defensive_bombard")
	}
	fn send_nuke(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		unit: i32,
		x: i32,
		y: i32,
		sdi: i32,
		victims: &[i32],
		roll: i32,
	) {
		self.unasked("send_nuke")
	}
	fn send_unit_status(&mut self, gs: &mut GameState, es: &mut EngineState, unit: i32, flag: i32) {
		self.unasked("send_unit_status")
	}
	fn send_unit_experience(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		unit: i32,
		experience: i32,
	) {
		self.unasked("send_unit_experience")
	}
	fn send_espionage(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		chance: i32,
		city: i32,
		unknown_3c: i32,
		cost: i32,
		mission: i32,
		spy_kind: i32,
	) {
		self.unasked("send_espionage")
	}
	fn unit_set_state(&mut self, gs: &mut GameState, es: &mut EngineState, unit: i32, state: i32) {
		self.unasked("unit_set_state")
	}
	fn send_rebase(&mut self, gs: &mut GameState, es: &mut EngineState, unit: i32, carrier: i32) {
		self.unasked("send_rebase")
	}
	fn send_interception(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		interceptor: i32,
		unit: i32,
		x: i32,
		y: i32,
	) {
		self.unasked("send_interception")
	}
	fn send_city_name(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		city: CityRef,
		name: &[u8],
	) {
		self.unasked("send_city_name")
	}
	fn send_pillage(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		unit: i32,
		bombard: u8,
		x: i32,
		y: i32,
		territory: i32,
	) {
		self.unasked("send_pillage")
	}
	fn send_capture(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		unit: UnitRef,
		direction: i32,
	) {
		self.unasked("send_capture")
	}
	fn send_leave_group(&mut self, gs: &mut GameState, es: &mut EngineState, unit: i32) {
		self.unasked("send_leave_group")
	}
	fn send_war(&mut self, gs: &mut GameState, es: &mut EngineState, player: i32, other: i32) {
		self.unasked("send_war")
	}
	fn send_attack(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		unit: i32,
		x: i32,
		y: i32,
		attack_direction: i32,
	) {
		self.unasked("send_attack")
	}
	fn send_air_bombard(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		unit: i32,
		x: i32,
		y: i32,
		direction: i32,
	) {
		self.unasked("send_air_bombard")
	}
	fn send_missile_tile(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		unit: i32,
		x: i32,
		y: i32,
	) {
		self.unasked("send_missile_tile")
	}
	fn send_missile_bombard(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		unit: i32,
		direction: i32,
	) {
		self.unasked("send_missile_bombard")
	}
	fn un_election(&mut self, gs: &mut GameState, es: &mut EngineState) {
		self.unasked("un_election")
	}
	fn request_end(&mut self, gs: &mut GameState, es: &mut EngineState) {
		self.unasked("request_end")
	}
	fn game_type(&self) -> i32 {
		self.unasked("game_type")
	}
}

impl Interface for Headless {
	fn screen_player(&self) -> i32 {
		self.console.dword(console::screen_player)
	}
	fn set_screen_player(&mut self, player: i32) {
		self.console.set_dword(console::screen_player, player)
	}
	fn tile_on_screen(&self, gs: &GameState, x: i32, y: i32, margin_x: i32, margin_y: i32) -> bool {
		self.view_tile_on_screen(gs, x, y, margin_x, margin_y)
	}
	fn unit_on_screen(&self, gs: &GameState, u: UnitRef, margin_x: i32, margin_y: i32) -> bool {
		let (x, y) = (gs.units[u].x, gs.units[u].y);
		self.view_tile_on_screen(gs, x, y, margin_x, margin_y)
	}
	fn watches(&self, gs: &GameState, x: i32, y: i32, u: UnitRef) -> bool {
		self.view_watches(gs, x, y, u)
	}
	fn screen_tiles(&self) -> ScreenTiles {
		ScreenTiles {
			left: self.console.dword(console::screen_tile_left),
			top: self.console.dword(console::screen_tile_top),
			right: self.console.dword(console::screen_tile_right),
			bottom: self.console.dword(console::screen_tile_bottom),
		}
	}
	fn selected_unit(&self) -> Option<UnitRef> {
		self.current_unit
	}
	fn shown(&self, screen: Screen) -> bool {
		self.unasked("shown")
	}
	fn aerial_city(&self) -> Option<CityRef> {
		// No city view is open.
		Self::no_aerial_city()
	}
	fn popup_script(&self) -> &[u8] {
		self.unasked::<()>("popup_script");
		b""
	}
	fn popup_open(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		kind: PopupKind,
	) -> PopupForm {
		self.popups.insert(PopupFormObject)
	}
	fn popup_text(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		form: PopupForm,
		script: &[u8],
		key: &[u8],
		choice: i32,
		field: Option<&[u8]>,
		flags: u32,
	) -> i32 {
		self.unasked("popup_text")
	}
	fn popup_base_text(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		form: PopupForm,
		key: &[u8],
		flags: u32,
	) {
		self.unasked("popup_base_text")
	}
	fn popup_add_text(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		form: PopupForm,
		text: &[u8],
		first: bool,
	) -> i32 {
		self.unasked("popup_add_text")
	}
	fn popup_add_choice(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		form: PopupForm,
		text: &[u8],
		value: i32,
	) -> i32 {
		self.unasked("popup_add_choice")
	}
	fn popup_add_field(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		form: PopupForm,
		label: &[u8],
		text: &[u8],
		size: i32,
	) {
		self.unasked("popup_add_field")
	}
	fn popup_entered(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		form: PopupForm,
	) -> Vec<u8> {
		self.unasked("popup_entered")
	}
	fn popup_title(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		form: PopupForm,
		text: &[u8],
	) {
		self.unasked("popup_title")
	}
	fn popup_add_flags(&mut self, form: PopupForm, flags: u32) {
		self.unasked("popup_add_flags")
	}
	fn popup_sprite_picture(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		form: PopupForm,
		picture: SpriteRef,
		id: i32,
	) {
		self.unasked("popup_sprite_picture")
	}
	fn popup_drop_picture(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		form: PopupForm,
		picture: SpriteRef,
	) {
		// The picture out of the popup's grid, which only its showing draws.
	}
	fn tech_picture(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		tech: i32,
		sprite: SpriteRef,
	) {
		self.unasked("tech_picture")
	}
	fn large_scroll_bars(&mut self, gs: &mut GameState, es: &mut EngineState) {
		self.unasked("large_scroll_bars")
	}
	fn research_menu_open(&mut self, gs: &mut GameState, es: &mut EngineState) {
		// The research's context menu, which the rules choose from only for
		// a person.
	}
	fn research_list_open(&mut self, gs: &mut GameState, es: &mut EngineState) {
		// The research's list of techs, which the rules fill only for a
		// person.
	}
	fn research_menu_create(&mut self, gs: &mut GameState, es: &mut EngineState) {
		self.unasked("research_menu_create")
	}
	fn research_list_first(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		text: &[u8],
		link: i32,
	) {
		self.unasked("research_list_first")
	}
	fn research_list_add(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		text: &[u8],
		link: i32,
	) {
		self.unasked("research_list_add")
	}
	fn research_list_chosen(&mut self, gs: &mut GameState, es: &mut EngineState) -> i32 {
		self.unasked("research_list_chosen")
	}
	fn research_list_close(&mut self, gs: &mut GameState, es: &mut EngineState) {}
	fn research_menu_close(&mut self, gs: &mut GameState, es: &mut EngineState) {}
	fn popup_place(&mut self, gs: &mut GameState, es: &mut EngineState, form: PopupForm) {
		self.unasked("popup_place")
	}
	fn take_down_lesson(&mut self, gs: &mut GameState, es: &mut EngineState) {
		self.unasked("take_down_lesson")
	}
	fn lesson_popup_end(&mut self, gs: &mut GameState, es: &mut EngineState) {
		// The headless interface has no lessons' popup.
	}
	fn popup_picture(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		form: PopupForm,
		picture: PopupPicture,
		id: i32,
		kind: i32,
	) {
		self.unasked("popup_picture")
	}
	fn popup_show(&mut self, gs: &mut GameState, es: &mut EngineState, form: PopupForm) -> i32 {
		self.unasked("popup_show")
	}
	fn popup_end(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		form: PopupForm,
		how: PopupEnd,
	) {
		self.unasked("popup_end")
	}
	fn popup_reopen(&mut self, gs: &mut GameState, es: &mut EngineState, form: PopupForm) {
		self.unasked("popup_reopen")
	}
	fn popup_release(&mut self, gs: &mut GameState, es: &mut EngineState, form: PopupForm) {
		self.popups.remove(form);
	}
	fn close_popups(&mut self, gs: &mut GameState, es: &mut EngineState, force: bool) {
		self.unasked("close_popups")
	}
	fn error(&mut self, gs: &mut GameState, es: &mut EngineState, key: &[u8], code: i32) -> u32 {
		self.errors.push(key.to_vec());
		0
	}
	fn civilopedia_link(&self, record: i32, kind: i32) -> i32 {
		self.unasked("civilopedia_link")
	}
	fn open_civilopedia(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		key: &[u8],
		remember: bool,
	) {
		self.unasked("open_civilopedia")
	}
	fn open_city(&mut self, gs: &mut GameState, es: &mut EngineState, city: CityRef, opener: i32) {
		self.unasked("open_city")
	}
	fn open_advisor(&mut self, gs: &mut GameState, es: &mut EngineState, advisor: i32) {
		self.unasked("open_advisor")
	}
	fn open_espionage(&mut self, gs: &mut GameState, es: &mut EngineState, row: i32) {
		self.unasked("open_espionage")
	}
	fn diplomacy(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		message: i32,
		arg: i32,
		civ: i32,
		no_audience: u8,
		meeting: u8,
		their_proposal: u8,
		our_offers: Option<&mut TripleList>,
		their_offers: Option<&mut TripleList>,
	) {
		// DiplomacyForm::do_diplomacy as far as the AI's audience: an AI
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
	fn name_unit(&mut self, gs: &mut GameState, es: &mut EngineState, u: UnitRef, leader: bool) {
		self.unasked("name_unit")
	}
	fn confirm_population_unit(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		r#type: i32,
		city: CityRef,
	) -> i32 {
		self.unasked("confirm_population_unit")
	}
	fn choose_build(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		city: CityRef,
		r#type: i32,
		id: i32,
	) -> BuildChoice {
		self.unasked("choose_build")
	}
	fn choose_build_end(&mut self, gs: &mut GameState, es: &mut EngineState) {
		self.unasked("choose_build_end")
	}
	fn wonder_movie(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		building: i32,
		city: CityRef,
	) {
		self.unasked("wonder_movie")
	}
	fn needs_improvement(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		city: CityRef,
		building: i32,
	) {
		self.unasked("needs_improvement")
	}
	fn in_diplomacy(&self) -> bool {
		// The diplomacy screen is open only while diplomacy() runs it.
		false
	}
	fn era_splash(&mut self, gs: &mut GameState, es: &mut EngineState, era: i32) {
		self.unasked("era_splash")
	}
	fn new_government_available(&mut self, gs: &mut GameState, es: &mut EngineState, tech: i32) {
		self.unasked("new_government_available")
	}
	fn palace_view(&mut self, gs: &mut GameState, es: &mut EngineState, palace: i32) {
		self.unasked("palace_view")
	}
	fn palace_view_parts(&self) -> i32 {
		self.unasked("palace_view_parts")
	}
	fn end_screens(&mut self, gs: &mut GameState, es: &mut EngineState, kind: i32, winner: i32) {
		self.unasked("end_screens")
	}
	fn player_setup_open(&mut self, gs: &mut GameState, es: &mut EngineState) {
		self.unasked("player_setup_open")
	}
	fn player_setup_run(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		civ_out: &mut i32,
		civs: &mut [i32],
		leader: &mut CustomLeader,
		new_game: bool,
	) -> i32 {
		self.unasked("player_setup_run")
	}
	fn player_setup_close(&mut self, gs: &mut GameState, es: &mut EngineState) {
		self.unasked("player_setup_close")
	}
	fn file_window_open(&mut self, gs: &mut GameState, es: &mut EngineState) {
		self.unasked("file_window_open")
	}
	fn file_window_create(&mut self, gs: &mut GameState, es: &mut EngineState, caption: u32) {
		self.unasked("file_window_create")
	}
	fn file_window_set_file(&mut self, gs: &mut GameState, es: &mut EngineState, path: &[u8]) {
		self.unasked("file_window_set_file")
	}
	fn file_window_add_extension(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		extension: &[u8],
	) {
		self.unasked("file_window_add_extension")
	}
	fn file_window_choose(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		save: bool,
	) -> Option<Vec<u8>> {
		self.unasked("file_window_choose")
	}
	fn file_window_reset(&mut self, gs: &mut GameState, es: &mut EngineState) {
		self.unasked("file_window_reset")
	}
	fn file_window_close(&mut self, gs: &mut GameState, es: &mut EngineState, how: FileWindowEnd) {
		self.unasked("file_window_close")
	}
	fn in_game(&self, gs: &GameState) -> bool {
		self.unasked("in_game")
	}
	fn lay_out_loaded_views(&mut self, gs: &mut GameState, es: &mut EngineState) {
		self.unasked("lay_out_loaded_views")
	}
	fn victory_movie(&mut self, gs: &mut GameState, es: &mut EngineState, race: bool) {
		self.unasked("victory_movie")
	}
	fn popup_player_list(&mut self, list: i32) {
		self.unasked("popup_player_list")
	}
	fn map_message(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		x: i32,
		y: i32,
		key: &[u8],
		pause: i32,
	) {
		// MainScreen::map_message: its sound, then the message shown on the
		// map, which is the interface's own.
		crate::audio_policy::play_sound_effect(&mut Cx { gs, es, ui: self }, 0x17);
	}
	fn notice(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		key: &[u8],
		action: NoticeAction,
	) {
		self.unasked("notice")
	}
	fn wonder_started(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		player: i32,
		building: i32,
	) {
		// The travelers' report: the popup's text and the log's notice.
	}
	fn log(&mut self, gs: &mut GameState, es: &mut EngineState, text: &[u8], x: i32, y: i32) {
		// The main GUI's log.
	}
	fn hut_message(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		player: i32,
		x: i32,
		y: i32,
		tribe: i32,
		kind: i32,
		value: HutValue<'_>,
		extra: i32,
	) {
		// MainScreen::hut_message: for the screen's player alone, the
		// outcome's text and its map message, or for a tech the game's
		// popup shown, which no rule test reaches.
		const tech: i32 = 6;
		const barbarians: i32 = 7;
		if player != self.screen_player() || kind as u32 > barbarians as u32 {
			return;
		}
		assert!(
			kind != tech,
			"a rule test's person learns a tech from a hut"
		);
		self.map_message(gs, es, x, y, b"", 1);
	}
	fn disorder_report(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		city: CityRef,
		deferred: bool,
	) {
		self.unasked("disorder_report")
	}
	fn civ_destroyed(&mut self, gs: &mut GameState, es: &mut EngineState, dead: i32, killer: i32) {
		self.unasked("civ_destroyed")
	}
	fn busy(&self) -> bool {
		false
	}
	fn progress_begin(&mut self, gs: &mut GameState, es: &mut EngineState, steps: u32) {}
	fn progress(&mut self, gs: &mut GameState, es: &mut EngineState, step: u32, text: &[u8]) {}
	fn end_busy(&mut self, gs: &mut GameState, es: &mut EngineState) {}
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
		gs: &mut GameState,
		es: &mut EngineState,
		x: i32,
		y: i32,
		level: i32,
	) {
		// The map view\'s tiles around (x, y) drawn anew.
	}
	fn redraw_all_tiles(&mut self, gs: &mut GameState, es: &mut EngineState) {
		// The map view's tiles drawn anew.
	}
	fn refresh_map_view(&mut self, bits: u32) {
		// The main screen's flags of what of the map to draw anew.
	}
	fn remove_tile_effect(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		effect: TileEffectRef,
	) {
		self.unasked("remove_tile_effect")
	}
	fn redraw_tile(&mut self, x: i32, y: i32) {
		// The main screen's list of tiles to redraw, which only its paint
		// reads.
	}
	fn redraw_explored_tile(&mut self, gs: &mut GameState, es: &mut EngineState, x: i32, y: i32) {
		// The main screen's drawing of a tile anew.
	}
	fn draw_tile(&mut self, gs: &mut GameState, es: &mut EngineState, x: i32, y: i32) {
		// The main screen's drawing of a tile.
	}
	fn extend_dirty(&mut self, x: i32, y: i32) {
		self.view_extend_dirty(x, y);
	}
	fn refresh(&mut self, gs: &mut GameState, es: &mut EngineState, screen: Screen) {
		// A screen's window drawn anew.
	}
	fn city_changed(&mut self, gs: &mut GameState, es: &mut EngineState) {
		// The city screen, never open here, drawn anew.
	}
	fn city_drafted(&mut self, gs: &mut GameState, es: &mut EngineState) {
		// The city screen, never shown here, after a draft.
	}
	fn spaceship_changed(&mut self, gs: &mut GameState, es: &mut EngineState, locked: bool) {
		self.unasked("spaceship_changed")
	}
	fn show_tile(&mut self, gs: &mut GameState, es: &mut EngineState, x: i32, y: i32) -> bool {
		// MainScreen::show_tile: the view centred on a tile not well within
		// it (whose pump of the pending keys is the interface's), and
		// whether it moved.
		let shown = self.view_tile_on_screen(gs, x, y, 4, 6);
		if !shown {
			self.view_center_on(gs, x, y, 0);
		}
		!shown
	}
	fn center_on(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		x: i32,
		y: i32,
		force: i32,
		always: bool,
	) {
		self.view_center_on(gs, x, y, force);
	}
	fn scroll_back(&mut self, gs: &mut GameState, es: &mut EngineState) {
		let (x, y) = (
			self.console.dword(console::scroll_x),
			self.console.dword(console::scroll_y),
		);
		self.view_scroll_to(gs, x, y, true);
	}
	fn select_unit(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		unit: Option<UnitRef>,
		regroup: u32,
	) {
		self.select(gs, unit)
	}
	fn new_selectable_unit(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		owner: i32,
		id: i32,
	) {
		// The main screen's list of the units its player cycles through,
		// which only its turn's input reads.
	}
	fn play_unit(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		u: UnitRef,
		kind: i32,
		pump: bool,
	) {
		self.play_unit_now(gs, es, u, kind);
	}
	fn run_animations(&mut self, gs: &mut GameState, es: &mut EngineState) {
		self.run_frame(gs, es);
	}
	fn wait(&mut self, gs: &mut GameState, es: &mut EngineState, ms: i32, pump: bool) {
		self.wait_now(gs, es, ms);
	}
	fn collect_units(&mut self, gs: &mut GameState, es: &mut EngineState) {
		self.collect_units_now(gs);
	}
	fn add_moving(&mut self, u: UnitRef) -> i32 {
		self.animator.add_moving(u)
	}
	fn drop_moving(&mut self, u: UnitRef) {
		self.animator.drop_moving(u);
	}
	fn forget_unit(&mut self, gs: &mut GameState, u: UnitRef) {
		// Animator::forget_unit, as the unit ends: its marks of the
		// animation cleared, and out of the units it draws and the
		// battle's.
		if let Some(i) = self.animator.timers.iter().position(|&t| t == u) {
			gs.units[u].unknown_24d = 0;
			gs.units[u].animation.unknown_12c = 0;
			self.animator.timers.remove(i);
			if let Some(j) = self.animator.battle_units.iter().position(|&b| b == u) {
				self.animator.battle_units.remove(j);
			}
		}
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
		self.console.bytes[console::unknown_4e94] = 1;
		self.animator.battle_shown &= !1;
	}
	fn add_battle_unit(&mut self, u: UnitRef) {
		self.animator.battle_units.push(u);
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
	fn frame_surface(&mut self, gs: &mut GameState, es: &mut EngineState) -> Surface {
		Surface::new(&mut Statics(es))
	}
	fn end_frame_surface(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		mut surface: Surface,
	) {
		surface.destruct(&mut Statics(es));
	}
	fn front_end(&mut self, gs: &mut GameState, es: &mut EngineState, loaded: bool) -> i32 {
		self.unasked("front_end")
	}
	fn game_running(&mut self, gs: &mut GameState, es: &mut EngineState) {
		self.unasked("game_running")
	}
	fn start_turns(&mut self, gs: &mut GameState, es: &mut EngineState) {
		// MainScreen::start_turns: the view scrolled to the map's corner,
		// then its fonts made.
		self.view_scroll_to(gs, 0, 0, false);
		self.turns_started = true;
	}
	fn lay_out_advisor_map(&mut self, gs: &mut GameState, es: &mut EngineState) {
		self.unasked("lay_out_advisor_map")
	}
	fn history_book_start(&mut self, gs: &mut GameState, es: &mut EngineState) {
		// HistoryBook::start: the book's start, its year the interface's.
		self.history_book_started = true;
	}
	fn show_main_screen(&mut self, gs: &mut GameState, es: &mut EngineState, x: i32, y: i32) {
		self.unasked("show_main_screen")
	}
	fn debug_start(&mut self, gs: &mut GameState, es: &mut EngineState) {
		self.unasked("debug_start")
	}
	fn start_turn_timer(&mut self, gs: &mut GameState, es: &mut EngineState) {
		self.unasked("start_turn_timer")
	}
	fn stop_turn_timer(&mut self, gs: &mut GameState, es: &mut EngineState) {
		self.unasked("stop_turn_timer")
	}
	fn turn_waiting(&self) -> bool {
		self.turn_waiting
	}
	fn set_turn_waiting(&mut self, waiting: bool) {
		self.turn_waiting = waiting;
	}
	fn history_book(&mut self, gs: &mut GameState, es: &mut EngineState, era: i32) {
		// HistoryBook::turn: the book shown, a modal popup that no rule test
		// reaches, where it has been started and enough years have passed;
		// an unstarted book shows nothing.
		assert!(
			!self.history_book_started,
			"a rule test reaches the history book (era {era})"
		);
	}
	fn hide_main(&mut self, gs: &mut GameState, es: &mut EngineState) {
		self.unasked("hide_main")
	}
	fn end_messages(&mut self) {
		self.unasked("end_messages")
	}
	fn show_turn_screens(&mut self, gs: &mut GameState, es: &mut EngineState) {
		self.unasked("show_turn_screens")
	}
	fn end_human_turn(&mut self, gs: &mut GameState, es: &mut EngineState) {
		self.unasked("end_human_turn")
	}
	fn skip_if_sitting_out(&mut self, gs: &mut GameState, es: &mut EngineState, player: i32) {
		// MainScreen::player_sits_out and skip_units: a human player whose
		// leader skips the first turns has its units skip their turn.
		let id = crate::state::player(gs, player as u32).id;
		if gs.game.human_players & civ3_base::x86::bit(id) == 0
			|| gs.scenario.leader_count <= 0
			|| gs.scenario.first_human_player <= -1
			|| id == 0
		{
			return;
		}
		let leader =
			crate::state::scenario::record(&gs.scenario.leaders, if id > 0 { id - 1 } else { id });
		if leader.skip_first_turn <= gs.game.turn {
			return;
		}
		for unit_id in 0..=gs.unit_list.last {
			if let Some(u) = crate::state::find_unit(gs, unit_id)
				&& gs.units[u].owner == player
			{
				crate::unit::Unit::skip_turn(gs, u);
			}
		}
	}
	fn pause_input(&mut self, gs: &mut GameState, es: &mut EngineState) {
		self.unasked("pause_input")
	}
	fn resume_input(&mut self, gs: &mut GameState, es: &mut EngineState) {}
	fn leave_main(&mut self, gs: &mut GameState, es: &mut EngineState) {
		self.unasked("leave_main")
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
	fn set_tech_tree_theft(&mut self, thief: i32, victim: i32) {
		self.unasked("set_tech_tree_theft")
	}
	fn add_list_defaults_flags(&mut self, bits: u32) {
		self.unasked("add_list_defaults_flags")
	}
	fn send_session_setup(&mut self, gs: &mut GameState, es: &mut EngineState) {
		self.unasked("send_session_setup")
	}
	fn start_fonts(&mut self, gs: &mut GameState, es: &mut EngineState) {}
	fn start_up_screens(&mut self, gs: &mut GameState, es: &mut EngineState) {
		// screens_start_up's MapRenderer::init of the scenario's map's
		// renderer: its place on the screen, the whole screen, which the
		// main screen's view centres in; no city shown on it. Its surface
		// and the other screens are the interface's own.
		let (width, height) = (gs.scenario.screen_width, gs.scenario.screen_height);
		let r = &mut gs.scenario.map.renderer;
		r.area_left = 0;
		r.area_top = 0;
		r.area_right = width;
		r.area_bottom = height;
		r.city = None;
	}
	fn start_up_advisor_words(&mut self) {}
	fn load_scenario_art(&mut self, gs: &mut GameState, es: &mut EngineState, keep: bool) {
		// interface_load_art's startup_load_art: the explosions' shade
		// tables made anew from Art\ExplosionPalette.pcx, which the scenario
		// holds and the hash sees.
		gs.scenario.explosion_palette = None;
		let path = {
			let mut cx = Cx { gs, es, ui: self };
			Scenario::resolve(&mut cx, source_literals::str_explosion_palette.get(), true).to_vec()
		};
		let mut tables = None;
		shade_tables_make(&mut Statics(es), &mut tables, &path);
		gs.scenario.explosion_palette = tables;
	}
	fn free_scenario_art(&mut self, gs: &mut GameState, es: &mut EngineState) {
		self.unasked("free_scenario_art")
	}
	fn construct_map_renderer(
		&mut self,
		es: &mut EngineState,
		renderer: &mut crate::engine::map_renderer::MapRenderer,
	) {
		renderer.surface.surface_vtable.vtable = vtable!(map_renderer_vtable);
	}
	fn map_renderer_end(&mut self, gs: &mut GameState, es: &mut EngineState) {
		self.unasked("map_renderer_end")
	}
	fn reset_palace_view(&mut self) {}
	fn reset_screens(&mut self, gs: &mut GameState, es: &mut EngineState) {
		// The foreign advisor's reset_for_game: its mode 0; its boxes
		// stay while a game loads.
		self.foreign.set_dword(foreign::mode, 0);
		if !self.loading {
			for i in 0..6 {
				self.foreign.bytes[foreign::mode_0_boxes + i] = u8::from(i < 2);
			}
			for i in 0..3 {
				self.foreign.bytes[foreign::mode_1_boxes + i] = u8::from(i < 2);
			}
		}
	}
	fn set_popup_script(&mut self, gs: &mut GameState, es: &mut EngineState, path: &[u8]) {}
	fn scenario_screen_open(&mut self, gs: &mut GameState, es: &mut EngineState, scenarios: i32) {}
	fn scenario_screen_run(&mut self, gs: &mut GameState, es: &mut EngineState) -> Vec<u8> {
		self.unasked("scenario_screen_run")
	}
	fn scenario_screen_close(&mut self, gs: &mut GameState, es: &mut EngineState) {}
	fn reset_animations(&mut self, gs: &mut GameState) {
		self.reset_animator();
	}
	fn turns_started(&self) -> bool {
		self.turns_started
	}
	fn new_game(&mut self, gs: &mut GameState, es: &mut EngineState) {
		self.unasked("new_game")
	}
	fn reset_main_screen(&mut self, gs: &mut GameState, es: &mut EngineState) {
		// MainScreen's reset: no site, the units' 0x24c cleared and the list
		// it cycles through emptied, and no dirty area.
		self.console.set_dword(console::site_unit, -1);
		for id in 0..=gs.unit_list.last {
			if let Some(u) = crate::state::find_unit(gs, id) {
				gs.units[u].unknown_24c = 0;
			}
		}
		for k in 0..4 {
			self.console.set_dword(console::dirty_area + 4 * k, -1);
		}
	}
	fn show_grid(&mut self, gs: &mut GameState, es: &mut EngineState) {
		self.unasked("show_grid")
	}
	fn pump_messages(&mut self, gs: &mut GameState, es: &mut EngineState) -> u32 {
		// The headless interface has no windows, so no message is pending.
		0
	}
	fn pump_messages_idle(&mut self, gs: &mut GameState, es: &mut EngineState) -> u32 {
		// The headless interface has no windows, so no message is pending.
		0
	}
	fn pump_keyboard(&mut self, gs: &mut GameState, es: &mut EngineState) -> u32 {
		// The headless interface has no windows, so no message is pending.
		0
	}
	fn pump_mouse(&mut self, gs: &mut GameState, es: &mut EngineState) -> u32 {
		// The headless interface has no windows, so no message is pending.
		0
	}
	fn pump_mouse_step(&mut self, gs: &mut GameState, es: &mut EngineState) -> u32 {
		// The headless interface has no windows, so no message is pending.
		0
	}
	fn flush_paint_messages(&mut self, gs: &mut GameState, es: &mut EngineState) -> u32 {
		0
	}
	fn game_prepare_screens(&mut self, gs: &mut GameState, es: &mut EngineState) -> u32 {
		// The headless interface has no windows, so no message is pending.
		0
	}
	fn process_text_snippet(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		input: &[u8],
		output: &mut [u8],
	) -> u32 {
		self.unasked("process_text_snippet")
	}
	fn save_file_dialog(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		out: &mut [u8],
		unread: u32,
	) -> i32 {
		self.unasked("save_file_dialog")
	}
	fn sound_set_up(&mut self, gs: &mut GameState, es: &mut EngineState, system: &mut u16) -> u32 {
		self.unasked("sound_set_up")
	}
	fn is_key_down(&mut self, gs: &mut GameState, es: &mut EngineState, key: u32) -> bool {
		false
	}
}
