//! What the game's rules ask of the interface, and the only way they reach it.
//! The interface (the interface's crate) implements it once and the
//! application installs it at start-up, before any rule runs; a rule test may
//! use its own.
//!
//! Each entry stands for the calls the original makes at that point, made
//! in the same order and blocking as they do: a popup or screen pumps
//! events and can re-enter the rules before it returns, an animation plays
//! all its passes, and a progress step draws before the rule goes on. An
//! entry that may pump events, show a popup or receive messages, or that
//! draws or reads the game, takes the game's and the engine's state after
//! `&mut self`, so that it can lend them on to the rules (`Cx { gs, es, ui:
//! self }`); pure queries take only `&self`.

use std::any::Any;

use civ3_base::Handle;
use civ3_engine::animation::AnimationRef;
use civ3_engine::flc::SpriteRef;
use civ3_engine::pcx::Buffer;
use civ3_engine::state::EngineState;

use crate::city::CityRef;
use crate::engine::dataio::DataIO;
use crate::net::mp_player::PlayerData;
use crate::new_game::CustomLeaderInfo;
use crate::player::OfferList;
use crate::state::{Cx, GameState};
use crate::tile_effect::TileEffectRef;
use crate::unit::UnitRef;

/// The interface's screens and windows that the rules open, refresh or ask
/// about.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
#[repr(u8)]
pub enum Screen {
	/// The map and its controls.
	Console,
	/// The console's buttons, log, and notices.
	GameInterface,
	/// The city screen (city_form).
	City,
	/// The diplomacy screen (diplomacy_form).
	Diplomacy,
	/// The advisors' screens (advisors_form).
	Advisors,
	/// The city view (aerial_view).
	CityView,
	/// The spaceship advisor's screen.
	SpaceShipView,
	/// The game's popup (popup_form).
	Popup,
	/// The long tasks' busy cursor's form.
	BusyCursor,
}

/// A goody hut's message's value (the original's Word): the gold it gave,
/// or the name it shows (a unit type's, a tech's).
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum HutValue<'a> {
	Count(u32),
	Text(&'a [u8]),
}

/// What a notice's click opens (GameInterface::show_advisor_message's action).
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
#[repr(u8)]
pub enum NoticeAction {
	None,
	CultureAdvisor,
	ForeignAdvisor,
}

/// The map tiles that the main screen shows.
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub struct ScreenTiles {
	pub left: i32,
	pub top: i32,
	pub right: i32,
	pub bottom: i32,
}

/// Which popup form a rule builds: the game's one popup (popup_form),
/// one of its own (a GamePopup it constructs), which it closes by its
/// destructor or by its deleting destructor as the rule's original does,
/// or one of the interface's lasting ones: the unit lists of a teleport, a
/// stealth attack's target and a stack's selection, and the tutorial's
/// lesson. A frame slot (own_slot) is the storage of a rule's own popup
/// that open() constructs, and constructs again after its end, over what
/// the last one left, as a rule whose original builds two popups in one
/// frame slot does.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
#[repr(u8)]
pub enum PopupKind {
	Shared,
	Own,
	OwnSlot,
	Telepad,
	StealthTarget,
	UnitSelection,
	TutorialLesson,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
#[repr(u8)]
pub enum PopupEnd {
	Destruct,
	Destroy,
}

/// The pictures a popup's picture grid shows: the embassy's.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
#[repr(u8)]
pub enum PopupPicture {
	Embassy,
}

/// The interface's popup form that a Popup builds; only the interface sees
/// inside it, and it names one by this handle, which its own forms' store
/// issues.
pub struct PopupFormObject;
pub type PopupForm = Handle<PopupFormObject>;

/// How the Save and Load dialogs end their file window, each inlining its
/// destructor differently: the load cancelled, the save, the load.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
#[repr(u8)]
pub enum FileWindowEnd {
	Cancelled,
	Saved,
	Loaded,
}

/// What choose_build answers: the popup's answer and the build chosen.
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub struct BuildChoice {
	pub answer: i32,
	pub r#type: i32,
	pub id: i32,
}

/// A popup that a rule builds in steps. Each step reaches the interface as
/// it is made; nothing is held back for the show. The original's popup
/// holds the interface; here each step is given the rule's context, and
/// the record of the form ends with `release`, where the original's
/// destructor ends it.
pub struct Popup {
	form: PopupForm,
}

impl Popup {
	// What a popup's flags ask of it.
	/// A Cancel button.
	pub const CANCEL: u32 = 0x40;
	/// Lay out the dialog without entering the modal loop.
	pub const HIDDEN: u32 = 0x100;
	/// Leave the popup open when its modal loop ends.
	pub const STAYS_OPEN: u32 = 0x200;
	/// Its line heights not scaled up on a large screen.
	pub const BIG: u32 = 0x400;
	/// Skip the blocking modal loop. Multiplayer can send the text to the
	/// message log when the screen is busy.
	pub const NONBLOCKING: u32 = 0x4000;
	/// Not shown at all: the show returns 0.
	pub const QUIET: u32 = 0x8000;
	/// No OK button.
	pub const NO_OK: u32 = 0x10000;
	/// Use the same unframed window style as an owned popup.
	pub const NO_FRAME: u32 = 0x20000;
	/// Its buttons neither made nor drawn.
	pub const BUTTONS_HIDDEN: u32 = 0x80000;
	/// Shown in its owner, while it has one.
	pub const IN_OWNER: u32 = 0x100000;
	/// Pass the low bit to the window's modal loop, which ignores it.
	pub const MODAL_FLAGS: u32 = 0x200000;
	/// The choices' hook not called.
	pub const NO_HOOK: u32 = 0x400000;
	/// Display each character in the popup's edit boxes as an asterisk.
	pub const MASK_INPUT: u32 = 0x800000;
	/// No text on its OK and Cancel buttons.
	pub const NO_TEXTS: u32 = 0x1000000;

	/// The form opened (popup_form, or a GamePopup constructed) where
	/// the original opens it.
	pub fn new(cx: &mut Cx<'_>, kind: PopupKind) -> Popup {
		Popup {
			form: cx.ui.popup_open(cx.gs, cx.es, kind),
		}
	}

	/// The form the popup builds.
	pub fn form(&self) -> PopupForm {
		self.form
	}

	/// Only the host's record of the form goes (the original's destructor):
	/// a form of the rule's own is closed by end, where the original closes
	/// it.
	pub fn release(self, cx: &mut Cx<'_>) {
		cx.ui.popup_release(cx.gs, cx.es, self.form);
	}

	/// Its text from a script's entry (the popup's text slot, 0x170):
	/// `script`'s section `key`, the default choice, a text field's default
	/// and the popup's flags.
	pub fn text_from(
		&mut self,
		cx: &mut Cx<'_>,
		script: &[u8],
		key: &[u8],
		choice: i32,
		field: Option<&[u8]>,
		flags: u32,
	) -> i32 {
		cx.ui
			.popup_text(cx.gs, cx.es, self.form, script, key, choice, field, flags)
	}
	/// The same from the game's own script (script_path, game.txt's).
	pub fn text(
		&mut self,
		cx: &mut Cx<'_>,
		key: &[u8],
		choice: i32,
		field: Option<&[u8]>,
		flags: u32,
	) -> i32 {
		let script = cx.ui.popup_script().to_vec();
		cx.ui
			.popup_text(cx.gs, cx.es, self.form, &script, key, choice, field, flags)
	}
	/// The same through the base popup's text reader rather than its form's
	/// own, as the original calls it explicitly at some sites.
	pub fn base_text(&mut self, cx: &mut Cx<'_>, key: &[u8], flags: u32) {
		cx.ui.popup_base_text(cx.gs, cx.es, self.form, key, flags);
	}
	pub fn add_text(&mut self, cx: &mut Cx<'_>, text: &[u8], first: bool) -> i32 {
		cx.ui.popup_add_text(cx.gs, cx.es, self.form, text, first)
	}
	pub fn add_choice(&mut self, cx: &mut Cx<'_>, text: &[u8], value: i32) -> i32 {
		cx.ui.popup_add_choice(cx.gs, cx.es, self.form, text, value)
	}
	/// A text field of `size` bytes under `label`, `text` in it.
	pub fn add_field(&mut self, cx: &mut Cx<'_>, label: &[u8], text: &[u8], size: i32) {
		cx.ui
			.popup_add_field(cx.gs, cx.es, self.form, label, text, size);
	}
	/// What was entered in its text field once shown.
	pub fn entered(&mut self, cx: &mut Cx<'_>) -> Vec<u8> {
		cx.ui.popup_entered(cx.gs, cx.es, self.form)
	}
	pub fn title(&mut self, cx: &mut Cx<'_>, text: &[u8]) {
		cx.ui.popup_title(cx.gs, cx.es, self.form, text);
	}
	/// A sprite of the rule's own as its grid's picture under `id`, kept as
	/// the popup's picture where it has none yet.
	pub fn sprite_picture(&mut self, cx: &mut Cx<'_>, picture: SpriteRef, id: i32) {
		cx.ui
			.popup_sprite_picture(cx.gs, cx.es, self.form, picture, id);
	}
	/// That picture dropped where it is the sprite, before the sprite goes.
	pub fn drop_picture(&mut self, cx: &mut Cx<'_>, picture: SpriteRef) {
		cx.ui.popup_drop_picture(cx.gs, cx.es, self.form, picture);
	}
	/// Its flags joined by `flags`.
	pub fn add_flags(&mut self, cx: &mut Cx<'_>, flags: u32) {
		cx.ui.popup_add_flags(self.form, flags);
	}
	/// Its advisor's head moved to where the popup wants to be.
	pub fn place(&mut self, cx: &mut Cx<'_>) {
		cx.ui.popup_place(cx.gs, cx.es, self.form);
	}
	/// A picture of its picture grid, under `kind`.
	pub fn picture(&mut self, cx: &mut Cx<'_>, picture: PopupPicture, id: i32, kind: i32) {
		cx.ui
			.popup_picture(cx.gs, cx.es, self.form, picture, id, kind);
	}
	/// Shown until answered: the choice, or -1 where cancelled.
	pub fn show(&mut self, cx: &mut Cx<'_>) -> i32 {
		cx.ui.popup_show(cx.gs, cx.es, self.form)
	}
	/// An own_slot's popup constructed in its storage.
	pub fn open(&mut self, cx: &mut Cx<'_>) {
		cx.ui.popup_reopen(cx.gs, cx.es, self.form);
	}
	/// Its own form closed as the rule's original closes it.
	pub fn end(&mut self, cx: &mut Cx<'_>, how: PopupEnd) {
		cx.ui.popup_end(cx.gs, cx.es, self.form, how);
	}
}

/// What the rules ask of the interface. A rule test's interface implements
/// it too; the rules reach it through their context (`cx.ui`), which takes
/// the place of the original's `the_interface()` and `set_interface`. It is
/// `Any` so that the interface's own records, which the save reaches through
/// it, can find their state again in the context they are given (`cx.ui`).
pub trait Interface: Network + Any {
	// ---------------------------------------------------------------- queries

	/// The player whose screen it is: the human of a single-player game, the
	/// one at the screen of a hot-seat game. The main screen keeps it, the
	/// first word of its saved CNSL record.
	fn screen_player(&self) -> i32;
	fn set_screen_player(&mut self, player: i32);
	/// Whether the main screen shows a tile, a unit, within a margin of
	/// tiles.
	fn tile_on_screen(&self, gs: &GameState, x: i32, y: i32, margin_x: i32, margin_y: i32) -> bool;
	fn unit_on_screen(&self, gs: &GameState, unit: UnitRef, margin_x: i32, margin_y: i32) -> bool;
	/// Whether the screen player would see `unit` at (x, y).
	fn watches(&self, gs: &GameState, x: i32, y: i32, unit: UnitRef) -> bool;
	fn screen_tiles(&self) -> ScreenTiles;
	fn selected_unit(&self) -> Option<UnitRef>;
	fn shown(&self, screen: Screen) -> bool;
	/// The city that the city view shows.
	fn aerial_city(&self) -> Option<CityRef>;

	// ---------------------------------------------------- popups and screens

	/// The steps of a Popup; popup_script is the game's own script.
	fn popup_script(&self) -> &[u8];
	fn popup_open(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		kind: PopupKind,
	) -> PopupForm;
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
	) -> i32;
	fn popup_base_text(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		form: PopupForm,
		key: &[u8],
		flags: u32,
	);
	fn popup_add_text(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		form: PopupForm,
		text: &[u8],
		first: bool,
	) -> i32;
	fn popup_add_choice(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		form: PopupForm,
		text: &[u8],
		value: i32,
	) -> i32;
	fn popup_add_field(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		form: PopupForm,
		label: &[u8],
		text: &[u8],
		size: i32,
	);
	fn popup_entered(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		form: PopupForm,
	) -> Vec<u8>;
	fn popup_title(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		form: PopupForm,
		text: &[u8],
	);
	fn popup_add_flags(&mut self, form: PopupForm, flags: u32);
	fn popup_sprite_picture(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		form: PopupForm,
		picture: SpriteRef,
		id: i32,
	);
	fn popup_drop_picture(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		form: PopupForm,
		picture: SpriteRef,
	);
	/// A tech's picture drawn into a sprite of the rule's own, as the tech
	/// tree draws it.
	fn tech_picture(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		tech: i32,
		sprite: SpriteRef,
	);
	/// The scroll bars' default size, large, as a popup with a list sets it.
	fn large_scroll_bars(&mut self, gs: &mut GameState, es: &mut EngineState);
	/// The research's choice of the next tech, on the research's stack: its
	/// context menu made; its list of techs made; the menu created; the list
	/// over the main screen with its first tech (a civilopedia link), which
	/// it selects, the scroll bars small, and the list as the first text
	/// parameter's; the other techs added; the tech chosen; the list and the
	/// menu ended.
	fn research_menu_open(&mut self, gs: &mut GameState, es: &mut EngineState);
	fn research_list_open(&mut self, gs: &mut GameState, es: &mut EngineState);
	fn research_menu_create(&mut self, gs: &mut GameState, es: &mut EngineState);
	fn research_list_first(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		text: &[u8],
		link: i32,
	);
	fn research_list_add(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		text: &[u8],
		link: i32,
	);
	fn research_list_chosen(&mut self, gs: &mut GameState, es: &mut EngineState) -> i32;
	fn research_list_close(&mut self, gs: &mut GameState, es: &mut EngineState);
	fn research_menu_close(&mut self, gs: &mut GameState, es: &mut EngineState);
	fn popup_place(&mut self, gs: &mut GameState, es: &mut EngineState, form: PopupForm);
	/// The tutorial's lesson taken down where it shows.
	fn take_down_lesson(&mut self, gs: &mut GameState, es: &mut EngineState);
	/// The tutorial's lessons' popup's destructor (TutorialPopup's, the
	/// interface's), which the tutorial's destructor (Civ3Tutorial::~Civ3Tutorial)
	/// runs on the popup that the original keeps in the tutorial
	/// (Civ3Tutorial+0xd0).
	fn lesson_popup_end(&mut self, gs: &mut GameState, es: &mut EngineState);
	fn popup_picture(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		form: PopupForm,
		picture: PopupPicture,
		id: i32,
		kind: i32,
	);
	fn popup_show(&mut self, gs: &mut GameState, es: &mut EngineState, form: PopupForm) -> i32;
	fn popup_end(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		form: PopupForm,
		how: PopupEnd,
	);
	fn popup_reopen(&mut self, gs: &mut GameState, es: &mut EngineState, form: PopupForm);
	fn popup_release(&mut self, gs: &mut GameState, es: &mut EngineState, form: PopupForm);
	fn close_popups(&mut self, gs: &mut GameState, es: &mut EngineState, force: bool);
	/// The game's fatal and other error boxes (error_message).
	fn error(&mut self, gs: &mut GameState, es: &mut EngineState, key: &[u8], code: i32) -> u32;

	/// A civilopedia link that a popup's text shows: its parameter.
	fn civilopedia_link(&self, record: i32, kind: i32) -> i32;
	fn open_civilopedia(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		key: &[u8],
		remember: bool,
	);
	fn open_city(&mut self, gs: &mut GameState, es: &mut EngineState, city: CityRef, opener: i32);
	fn open_advisor(&mut self, gs: &mut GameState, es: &mut EngineState, advisor: i32);
	fn open_espionage(&mut self, gs: &mut GameState, es: &mut EngineState, row: i32);
	/// The audience with `civ` and what it settles on the two offers (none
	/// where the original passes null). The flags go as bytes: an AI's
	/// queued deal keeps whatever it was given. The screen only reads the
	/// offers, so a rule whose offers live in the game's state passes copies
	/// of them, and the state stays as the original's while the screen runs.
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
		our_offers: Option<&mut OfferList>,
		their_offers: Option<&mut OfferList>,
	);
	/// Asks a name of a leader or unit.
	fn name_unit(&mut self, gs: &mut GameState, es: &mut EngineState, unit: UnitRef, leader: bool);
	fn confirm_population_unit(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		r#type: i32,
		city: CityRef,
	) -> i32;
	/// The popup of a city's build (type, id) done and its picker of the
	/// next build: the popup's answer and the build chosen. The popup and
	/// picker last until choose_build_end, after the city takes the choice.
	fn choose_build(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		city: CityRef,
		r#type: i32,
		id: i32,
	) -> BuildChoice;
	fn choose_build_end(&mut self, gs: &mut GameState, es: &mut EngineState);
	fn wonder_movie(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		building: i32,
		city: CityRef,
	);
	/// The popup that a city needs `building` to grow, which may change what
	/// it builds; in a network game the request of it.
	fn needs_improvement(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		city: CityRef,
		building: i32,
	);
	/// Whether the diplomacy screen is open.
	fn in_diplomacy(&self) -> bool;
	fn era_splash(&mut self, gs: &mut GameState, es: &mut EngineState, era: i32);
	/// The person's offer of a revolution to each government that `tech`
	/// allows (NEW_GOVERNMENT_AVAILABLE); in a network game its pending
	/// message.
	fn new_government_available(&mut self, gs: &mut GameState, es: &mut EngineState, tech: i32);
	/// The palace view of a palace (its index in the game's palaces).
	fn palace_view(&mut self, gs: &mut GameState, es: &mut EngineState, palace: i32);
	/// The palace view's places of a style: the most parts its last load
	/// read, 0 until it first loads.
	fn palace_view_parts(&self) -> i32;
	/// The end of a game: the victory or defeat screen, the rankings, the
	/// replay, the demographics and the victory status, in their order.
	fn end_screens(&mut self, gs: &mut GameState, es: &mut EngineState, kind: i32, winner: i32);
	/// The player setup screen of a new game, on its stack: made; run until
	/// done or cancelled, answering its civilization chosen and whether it
	/// was done, with the others' in `civs` and the custom leader in
	/// `leader`; ended.
	fn player_setup_open(&mut self, gs: &mut GameState, es: &mut EngineState);
	fn player_setup_run(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		civs: &mut [i32],
		leader: &mut CustomLeaderInfo,
		new_game: bool,
	) -> (i32, bool);
	fn player_setup_close(&mut self, gs: &mut GameState, es: &mut EngineState);
	/// The file window of the Save and Load dialogs, on their stacks: made;
	/// made over the main screen with a caption label's text; its file and
	/// extension; shown for a save or a load until a file is chosen (its
	/// path, or none where cancelled); its form reset; ended.
	fn file_window_open(&mut self, gs: &mut GameState, es: &mut EngineState);
	fn file_window_create(&mut self, gs: &mut GameState, es: &mut EngineState, caption: u32);
	fn file_window_set_file(&mut self, gs: &mut GameState, es: &mut EngineState, path: &[u8]);
	fn file_window_add_extension(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		extension: &[u8],
	);
	fn file_window_choose(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		save: bool,
	) -> Option<Vec<u8>>;
	fn file_window_reset(&mut self, gs: &mut GameState, es: &mut EngineState);
	fn file_window_close(&mut self, gs: &mut GameState, es: &mut EngineState, how: FileWindowEnd);
	/// Whether a game runs, rather than the front end's menus.
	fn in_game(&self, gs: &GameState) -> bool;
	/// After a load in a game: the main screen's map view and the advisors'
	/// laid out anew and updated, each a step of the progress.
	fn lay_out_loaded_views(&mut self, gs: &mut GameState, es: &mut EngineState);
	/// The victory movie, or with `race` the space race's.
	fn play_end(&mut self, gs: &mut GameState, es: &mut EngineState, space_race: bool);
	/// The popups' list of the players a ballot shows (6), or none (0),
	/// while a vote's popup shows.
	fn popup_player_list(&mut self, list: i32);

	// ------------------------------------------------------------- messages

	/// A message on the map at (x, y), from the script's `key`, pausing
	/// where `pause`.
	fn map_message(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		x: i32,
		y: i32,
		key: &[u8],
		pause: i32,
	);
	fn notice(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		key: &[u8],
		action: NoticeAction,
	);
	/// Another player's wonder begun, as the travelers report it.
	fn show_traveler_report(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		player: i32,
		building: i32,
	);
	fn log(&mut self, gs: &mut GameState, es: &mut EngineState, text: &[u8], x: i32, y: i32);
	fn game_saved(&mut self, autosave: bool);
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
	);
	fn disorder_report(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		city: CityRef,
		deferred: bool,
	);
	fn civ_destroyed(&mut self, gs: &mut GameState, es: &mut EngineState, dead: i32, killer: i32);
	/// The steps of a long task (a load, a map's generation, a game's
	/// start): a task that starts where no busy cursor is up (busy) begins
	/// the progress dialog and puts the busy cursor back at its end.
	fn busy(&self) -> bool;
	fn progress_begin(&mut self, gs: &mut GameState, es: &mut EngineState, steps: u32);
	fn progress(&mut self, gs: &mut GameState, es: &mut EngineState, step: u32, text: &[u8]);
	fn end_busy(&mut self, gs: &mut GameState, es: &mut EngineState);

	// -------------------------------------------------------------- redraws

	/// request_redraw
	fn redraw_screen(&mut self);
	/// The animator's map_redraw.
	fn redraw_map(&mut self);
	/// The animator's sight_redraw.
	fn redraw_sight(&mut self);
	/// The map view's tiles within a city's culture level of (x, y), all its
	/// tiles, or its next draw.
	fn refresh_map(&mut self, gs: &mut GameState, es: &mut EngineState, x: i32, y: i32, level: i32);
	fn redraw_all_tiles(&mut self, gs: &mut GameState, es: &mut EngineState);
	/// The map view's refresh flags or'ed with `bits` (1 its next draw).
	fn refresh_minimap(&mut self, bits: u32);
	/// A tile's animated effect taken off the animator as the tile goes.
	fn remove_tile_effect(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		effect: TileEffectRef,
	);
	fn redraw_tile(&mut self, x: i32, y: i32);
	fn redraw_explored_tile(&mut self, gs: &mut GameState, es: &mut EngineState, x: i32, y: i32);
	fn draw_tile(&mut self, gs: &mut GameState, es: &mut EngineState, x: i32, y: i32);
	fn extend_dirty(&mut self, x: i32, y: i32);
	fn refresh(&mut self, gs: &mut GameState, es: &mut EngineState, screen: Screen);
	/// The city screen refreshed where it is open, and redone after a draft
	/// where it shows.
	fn city_changed(&mut self, gs: &mut GameState, es: &mut EngineState);
	fn city_drafted(&mut self, gs: &mut GameState, es: &mut EngineState);
	fn spaceship_changed(&mut self, gs: &mut GameState, es: &mut EngineState, locked: bool);
	/// The main screen's view moved to a tile.
	fn show_tile(&mut self, gs: &mut GameState, es: &mut EngineState, x: i32, y: i32) -> bool;
	fn center_on(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		x: i32,
		y: i32,
		force: i32,
		always: bool,
	);
	/// The main screen scrolled to where it was kept scrolled (a load's view
	/// where no unit is selected), forced.
	fn scroll_back(&mut self, gs: &mut GameState, es: &mut EngineState);
	fn select_unit(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		unit: Option<UnitRef>,
		regroup: u32,
	);
	/// A new unit of `owner` put in the screen's cycle of units to select,
	/// while the screen player's turn waits and it is the owner.
	fn new_selectable_unit(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		owner: i32,
		id: i32,
	);

	// ----------------------------------------------------------- animations

	fn play_unit(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		unit: UnitRef,
		kind: i32,
		pump: bool,
	);
	fn run_animations(&mut self, gs: &mut GameState, es: &mut EngineState);
	/// An animator update for a change of pose or a completed move.
	/// A covered map can stay behind the current screen.
	fn refresh_unit_poses(&mut self, gs: &mut GameState, es: &mut EngineState) {
		self.run_animations(gs, es);
	}
	fn wait(&mut self, gs: &mut GameState, es: &mut EngineState, ms: i32, pump: bool);
	fn collect_units(&mut self, gs: &mut GameState, es: &mut EngineState);
	fn add_moving(&mut self, unit: UnitRef) -> i32;
	fn drop_moving(&mut self, unit: UnitRef);
	fn forget_unit(&mut self, gs: &mut GameState, unit: UnitRef);
	fn set_animating(&mut self, on: bool);
	fn animating(&self) -> bool;
	fn show_battle(&mut self, on: bool);
	/// A shown battle's end: the main screen told, the battle no longer
	/// shown.
	fn end_shown_battle(&mut self);
	/// The units and effects that a strike's animation draws, and their
	/// lists emptied.
	fn add_battle_unit(&mut self, unit: UnitRef);
	fn add_battle_effect(&mut self, effect: AnimationRef);
	fn clear_battle_units(&mut self);
	fn clear_battle_effects(&mut self);
	/// The animations still moving; one step of them drawn; the moves that
	/// arrived ended.
	fn moving_count(&self) -> i32;
	fn update_animations(&mut self, gs: &mut GameState, es: &mut EngineState);
	/// Unlike a slide, a followed move lets the animator advance the
	/// unit towards its target during this call.
	fn follow_move(&mut self, gs: &mut GameState, es: &mut EngineState, _unit: UnitRef) {
		self.update_animations(gs, es);
	}
	fn end_moves(&mut self, gs: &mut GameState, es: &mut EngineState);
	/// The map's shaking switched, as an explosion does before and after.
	fn toggle_shaking(&mut self);
	/// The cursor kept through the animator's next run.
	fn keep_cursor(&mut self);
	/// A surface of a rule's frame that it never draws on (the battle's), made
	/// and ended as the original's are: its tables' timers' resets pump the
	/// posted timer ticks through the window system's event sink.
	fn frame_surface(&mut self, gs: &mut GameState, es: &mut EngineState) -> Buffer;
	fn end_frame_surface(&mut self, gs: &mut GameState, es: &mut EngineState, surface: Buffer);

	// ------------------------------------------------------------ the turns

	/// A game's start from the front end's menus (game_start): whether the
	/// player left the game; then the game running.
	fn front_end(&mut self, gs: &mut GameState, es: &mut EngineState, loaded: bool) -> i32;
	fn game_running(&mut self, gs: &mut GameState, es: &mut EngineState);
	/// The screens at the start of a game's turns: the main screen's turns,
	/// the advisors' map, the history book, the main screen at the selected
	/// unit or else (x, y), and the debug screen of a scenario.
	fn start_turns(&mut self, gs: &mut GameState, es: &mut EngineState);
	fn lay_out_advisor_map(&mut self, gs: &mut GameState, es: &mut EngineState);
	fn history_book_start(&mut self, gs: &mut GameState, es: &mut EngineState);
	fn show_main_screen(&mut self, gs: &mut GameState, es: &mut EngineState, x: i32, y: i32);
	fn debug_start(&mut self, gs: &mut GameState, es: &mut EngineState);
	/// The turn's timer (console_timer_tick every 30 seconds).
	fn start_turn_timer(&mut self, gs: &mut GameState, es: &mut EngineState);
	fn stop_turn_timer(&mut self, gs: &mut GameState, es: &mut EngineState);
	/// Whether the screen player's turn waits for the person's orders (the
	/// main screen's, which the network layer reads too), and its end.
	fn turn_waiting(&self) -> bool;
	fn set_turn_waiting(&mut self, waiting: bool);
	/// The history book of the turn, where enough years have passed for the
	/// screen player's era.
	fn history_book(&mut self, gs: &mut GameState, es: &mut EngineState, era: i32);
	/// A person's turn of a hotseat game: the main screen hidden for its
	/// password, the map's messages ended, then the main screen, the turn's
	/// panels and the log shown for the person.
	fn hide_main(&mut self, gs: &mut GameState, es: &mut EngineState);
	fn end_messages(&mut self);
	fn show_turn_screens(&mut self, gs: &mut GameState, es: &mut EngineState);
	fn end_human_turn(&mut self, gs: &mut GameState, es: &mut EngineState);
	/// The units of a player who sits out its turn skipped.
	fn skip_if_sitting_out(&mut self, gs: &mut GameState, es: &mut EngineState, player: i32);
	fn pause_input(&mut self, gs: &mut GameState, es: &mut EngineState);
	fn resume_input(&mut self, gs: &mut GameState, es: &mut EngineState);
	/// The main screen and its turn window closed at a game's end.
	fn leave_main(&mut self, gs: &mut GameState, es: &mut EngineState);

	/// The interface's records that a saved game holds (the main screen's
	/// CNSL, the foreign advisor's FAXX), and whether a load is being
	/// resumed (the main screen's loading). A record is a key that names it,
	/// as the game's records' keys do: its slots take the context, and so
	/// reach the interface's state through `cx.ui`.
	fn console_record(&mut self) -> Box<dyn DataIO>;
	fn foreign_advisor_record(&mut self) -> Box<dyn DataIO>;
	fn loading(&self) -> bool;
	fn set_loading(&mut self, loading: bool);
	/// The players, a bit each, whose first turn of the game ahead on this
	/// machine takes eightyshields.ini's starting rates: the screen player at
	/// the start of a new single-player game, none at a hotseat or
	/// play-by-email game's start or at a load. New, with no original
	/// counterpart.
	fn set_start_rates_pending(&mut self, players: u32);
	/// The screen player's starting rates taken, where its first turn of a
	/// new game is still to take them.
	fn take_start_rates(&mut self, gs: &mut GameState, es: &mut EngineState);
	/// The science advisor's tree set to show what a spy stole: the thief
	/// and the player it stole from.
	fn set_tech_tree_theft(&mut self, thief: i32, victim: i32);
	/// Bits joined to the list parts' image defaults' flags (WinMain's 4)
	/// [what: their meaning].
	fn add_list_defaults_flags(&mut self, bits: u32);

	// ------------------------------------------------- the game's lifecycle

	/// A network game's host's setup, its saved game chosen, sent from the
	/// staging screen (mp_send_game_setup) to every machine.
	fn send_session_setup(&mut self, gs: &mut GameState, es: &mut EngineState);

	// Each at its point of the original's start-up, load, new game and exit.
	/// Once the start-up has read the text labels: the popups' OK and
	/// Cancel, the start-up's art and the interface's fonts.
	fn start_fonts(&mut self, gs: &mut GameState, es: &mut EngineState);
	/// The screens made at the scenario's start-up (of the game's
	/// scenario), and later the advisors' words.
	fn start_up_screens(&mut self, gs: &mut GameState, es: &mut EngineState);
	fn start_up_advisor_ai(&mut self);
	/// A scenario's art and texts read, each with its step of the load's
	/// progress; `keep` keeps the civilopedia's entries.
	fn load_scenario_art(&mut self, gs: &mut GameState, es: &mut EngineState, keep: bool);
	/// The art and texts let go of as the scenario's run ends.
	fn free_scenario_art(&mut self, gs: &mut GameState, es: &mut EngineState);
	/// The scenario's map's renderer's destructor (Civ3Painter::~Civ3Painter,
	/// the interface's), as the map's destructor ends its members: its
	/// resource sprites freed, then its sprites and its surface.
	fn map_renderer_end(&mut self, gs: &mut GameState, es: &mut EngineState);

	/// civ3::Civ3Painter::Civ3Painter (`civ3_ui::map::map_renderer`): the
	/// constructor of the renderer that the scenario's map holds, which the
	/// map's constructor runs on it; its surface's is the engine's.
	fn construct_map_renderer(
		&mut self,
		es: &mut EngineState,
		renderer: &mut crate::engine::map_renderer::Civ3Painter,
	);
	/// On a load: the palace view reset, and later the diplomacy screen and
	/// the advisors.
	fn reset_palace_view(&mut self);
	fn reset_screens(&mut self, gs: &mut GameState, es: &mut EngineState);
	/// The popups' script file, as the scenario's folders resolve it.
	fn set_popup_script(&mut self, gs: &mut GameState, es: &mut EngineState, path: &[u8]);
	/// The scenario screen that a scenario's load opens on its stack: made
	/// for Conquests!' folder (`scenarios` 0) or the Scenarios folders, run
	/// until a file is chosen (its path, empty where none is), and ended.
	fn scenario_screen_open(&mut self, gs: &mut GameState, es: &mut EngineState, scenarios: i32);
	fn scenario_screen_run(&mut self, gs: &mut GameState, es: &mut EngineState) -> Vec<u8>;
	fn scenario_screen_close(&mut self, gs: &mut GameState, es: &mut EngineState);
	/// A load's reset of the animator, before the units'.
	fn reset_animations(&mut self, gs: &mut GameState);
	/// Whether the main screen's turns have started: its cities' font,
	/// which start_turns makes.
	fn turns_started(&self) -> bool;
	/// Console::new_game
	fn new_game(&mut self, gs: &mut GameState, es: &mut EngineState);
	/// A new game's reset of the main screen, after its selection's: no
	/// site unit, its units reset, no dirty area.
	fn reset_main_screen(&mut self, gs: &mut GameState, es: &mut EngineState);
	/// The map's grid switched on where it does not show.
	fn show_grid(&mut self, gs: &mut GameState, es: &mut EngineState);

	// ------------------------------- the window system's pumps and dialogs

	/// civ3::engine::pump_messages: every pending message dispatched.
	fn pump_messages(&mut self, gs: &mut GameState, es: &mut EngineState);
	/// civ3::engine::do_all_tasks (0x00626860).
	fn do_all_tasks(&mut self, gs: &mut GameState, es: &mut EngineState);
	/// civ3::engine::pump_keyboard.
	fn pump_keyboard(&mut self, gs: &mut GameState, es: &mut EngineState);
	/// civ3::engine::pump_mouse.
	fn pump_mouse(&mut self, gs: &mut GameState, es: &mut EngineState);
	/// civ3::engine::pump_mouse_step.
	fn pump_mouse_step(&mut self, gs: &mut GameState, es: &mut EngineState);
	/// civ3::engine::flush_paint_messages.
	fn flush_paint_messages(&mut self, gs: &mut GameState, es: &mut EngineState);
	/// civ3::engine::game_prepare_screens.
	fn game_prepare_screens(&mut self, gs: &mut GameState, es: &mut EngineState);
	/// civ3::engine::process_text_snippet (0x0061bca0): a text's snippets
	/// expanded into `output`, its drop-downs given the choices of their
	/// pickers or context menus.
	fn process_text_snippet(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		input: &[u8],
		output: &mut [u8],
	) -> u32;
	/// civ3::save::get_save_name (0x00592380): 0 with the file's path in
	/// `out`, or 1 where the player cancels; the second argument, the
	/// buffer's size, nothing reads.
	fn get_save_name(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		out: &mut [u8],
		unread: u32,
	) -> i32;
	/// civ3::game::sound_set_up: the window system's sound hooks installed,
	/// with the sound system's kind into `system`.
	fn sound_set_up(&mut self, gs: &mut GameState, es: &mut EngineState, system: &mut u16);
	/// civ3_window::input::is_key_down: whether a key (a Win32 virtual key) is
	/// held now, the host's events taken in first, which the window system
	/// dispatches (a unit's step asks it of Shift).
	fn is_key_down(&mut self, gs: &mut GameState, es: &mut EngineState, key: u32) -> bool;
}

/// The multiplayer layer's senders and queries the rules call: the network
/// game in the interface's crate implements them. A supertrait of
/// `Interface`, so that a rule calls them on the one object it already has
/// (`cx.ui.send_city_upkeep(gs, es, …)`).
pub trait Network {
	/// civ3::mp_player::record: a player's record, which the network layer's
	/// state keeps (`mp_player_records`).
	fn mp_player_record(&mut self, k: u32) -> &mut PlayerData;
	/// civ3::net::close (0x00499940).
	fn close(&mut self, gs: &mut GameState, es: &mut EngineState) -> u32;
	/// civ3::net::host_end (0x0047b520).
	fn host_end(&mut self, gs: &mut GameState, es: &mut EngineState) -> u32;
	/// civ3::net::poll (0x00495a70).
	fn poll(&mut self, gs: &mut GameState, es: &mut EngineState);
	/// Civ3Peer::fight_attacks (0x00469b70).
	fn fight_attacks(&mut self, gs: &mut GameState, es: &mut EngineState, again: bool) -> bool;
	/// Civ3Peer::forget_city (0x0046f7e0).
	fn forget_city(&mut self, gs: &mut GameState, es: &mut EngineState, city: i32);
	/// Civ3Peer::drop_player (0x0047b300).
	fn drop_player(&mut self, gs: &mut GameState, es: &mut EngineState, record: i32);
	/// Civ3Peer::check_for_battles_in_tile (0x004697b0).
	fn check_for_battles_in_tile(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		x: i32,
		y: i32,
	) -> bool;
	/// Civ3Peer::control_turn (0x004695f0).
	fn control_turn(&mut self, gs: &mut GameState, es: &mut EngineState);
	/// Civ3Peer::send_kill_unit (0x00474140).
	fn send_kill_unit(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		unit: i32,
		killer: i32,
		count_loss: u8,
		lose_aircraft_passengers: u8,
		keep_landmass: u8,
		keep_landmass_too: u8,
	);
	/// Civ3Peer::send_set_history (0x00475670).
	fn send_set_history(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		player: i32,
		other: i32,
		bits: i32,
		clear: u8,
	);
	/// Civ3Peer::send_tech_achieved (0x00475460).
	fn send_tech_achieved(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		player: i32,
		tech: i32,
		from_research: u8,
		quiet: u8,
		check_advancement: u8,
	);
	/// Civ3Peer::send_city_upkeep (0x00470bd0).
	fn send_city_upkeep(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		city: i32,
		unused: i32,
	);
	/// Civ3Peer::send_animation (0x00473f80).
	fn send_animation(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		unit: i32,
		animation_kind: i32,
		despawn_player: i32,
		interceptor_won: u8,
		action: i32,
		x: i32,
		y: i32,
		auto_bombard: u8,
		bomber: i32,
	);
	/// Civ3Peer::send_governor_settings (0x00475240).
	fn send_governor_settings(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		city: i32,
		player: i32,
	);
	/// Civ3Peer::send_unit_activate (0x00471a20).
	fn send_unit_activate(&mut self, gs: &mut GameState, es: &mut EngineState, unit: UnitRef);
	/// Civ3Peer::send_set_researching (0x00475390).
	fn send_set_researching(&mut self, gs: &mut GameState, es: &mut EngineState, bulbs: i32);
	/// Civ3Peer::send_unit_upkeep (0x00470700).
	fn send_unit_upkeep(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		unit: UnitRef,
		mark: i32,
	);
	/// Civ3Peer::send_set_memory (0x00473b50).
	fn send_set_memory(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		from: i32,
		to: i32,
		which: i32,
		value: i32,
	);
	/// Civ3Peer::send_stop_deal (0x00475d00).
	fn send_stop_deal(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		player: i32,
		other: i32,
		item_kind: i32,
		id: i32,
		amount: i32,
	);
	/// Civ3Peer::send_ai_action (0x004708b0).
	fn send_ai_action(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		unit: UnitRef,
		mark: i32,
	);
	/// Civ3Peer::send_hurry_production (0x00472270).
	fn send_hurry_production(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		city: i32,
		reason: i32,
	);
	/// Civ3Peer::send_move_unit (0x00471180).
	fn send_move_unit(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		unit: UnitRef,
		direction: i32,
	);
	/// Civ3Peer::send_bombard_defend (0x004748c0).
	fn send_bombard_defend(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		bombarder: i32,
		attacker: i32,
	);
	/// Civ3Peer::send_nuke_detonate (0x00474990).
	fn send_nuke_detonate(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		unit: i32,
		x: i32,
		y: i32,
		sdi: i32,
		victims: &[i32],
		roll: i32,
	);
	/// Civ3Peer::send_set_flags (0x00475a60).
	fn send_set_flags(&mut self, gs: &mut GameState, es: &mut EngineState, unit: i32, flag: i32);
	/// Civ3Peer::send_promote (0x00475940).
	fn send_promote(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		unit: i32,
		experience: i32,
	);
	/// Civ3Peer::send_espionage_mission (0x00472c90).
	fn send_espionage_mission(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		chance: i32,
		city: i32,
		reserved_mission_arg: i32,
		cost: i32,
		mission: i32,
		spy_kind: i32,
	);
	/// Civ3Peer::send_change_order (0x00472190).
	fn send_change_order(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		unit: i32,
		orders: i32,
	);
	/// Civ3Peer::send_load_transport (0x00476110).
	fn send_load_transport(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		unit: i32,
		carrier: i32,
	);
	/// Civ3Peer::send_interception (0x00474c30).
	fn send_interception(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		interceptor: i32,
		unit: i32,
		x: i32,
		y: i32,
	);
	/// Civ3Peer::send_city_rename (0x004720b0).
	fn send_city_rename(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		city: CityRef,
		name: &[u8],
	);
	/// Civ3Peer::send_complete_bombard (0x00475750).
	fn send_complete_bombard(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		unit: i32,
		bombard: u8,
		x: i32,
		y: i32,
		territory: i32,
	);
	/// Civ3Peer::send_move_ignore_blitz (0x00471370).
	fn send_move_ignore_blitz(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		unit: UnitRef,
		direction: i32,
	);
	/// Civ3Peer::send_stack_remove (0x004736b0).
	fn send_stack_remove(&mut self, gs: &mut GameState, es: &mut EngineState, unit: i32);
	/// Civ3Peer::send_declare_war (0x00473d00).
	fn send_declare_war(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		player: i32,
		other: i32,
	);
	/// Civ3Peer::send_add_unit_battle (0x00475c20).
	fn send_add_unit_battle(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		unit: i32,
		x: i32,
		y: i32,
		attack_direction: i32,
	);
	/// Civ3Peer::send_bombing_run (0x00474d10).
	fn send_bombing_run(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		unit: i32,
		x: i32,
		y: i32,
		direction: i32,
	);
	/// Civ3Peer::send_cruise_cleanup (0x00474a90).
	fn send_cruise_cleanup(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		unit: i32,
		x: i32,
		y: i32,
	);
	/// Civ3Peer::send_cruise_detonate (0x00474b60).
	fn send_cruise_detonate(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		unit: i32,
		direction: i32,
	);
	/// Civ3Peer::send_call_diplo_vote (0x0046e3c0).
	fn send_call_diplo_vote(&mut self, gs: &mut GameState, es: &mut EngineState);
	/// Civ3Peer::send_end_of_game (0x00475ec0).
	fn send_end_of_game(&mut self, gs: &mut GameState, es: &mut EngineState);
	/// civ3::net::game_type: the setup's game type (`mp_game_type`,
	/// 0x00990390), which the network layer's state keeps.
	fn game_type(&self) -> i32;
}
