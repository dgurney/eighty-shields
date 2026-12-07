//! The interface as the rules reach it, `civ3_game::interface::Interface`
//! implemented on the interface's state, each entry the calls that the rules
//! made of the interface where the original makes them. A method that may
//! pump events, show a popup or re-enter the rules makes the interface's
//! context of the states it is given and itself (`UiCx::new(gs, es, self)`),
//! whose `rules()` lends them back to the rules. The window system's pumps
//! and the engine's and rules' functions that the interface holds
//! (`process_text_snippet`, `save_file_dialog`, `sound_set_up`) are their
//! modules'.

use civ3_base::arena::Arena;
use civ3_engine::animation::AnimationRef;
use civ3_engine::flc::SpriteRef;
use civ3_engine::pcx::Surface;
use civ3_engine::regions::WindowId;
use civ3_engine::state::EngineState;
use civ3_engine::timer::{TimerCallback, Word};
use civ3_game::city::CityRef;
use civ3_game::engine::dataio::DataIO;
use civ3_game::new_game::CustomLeader;
use civ3_game::player::TripleList;
use civ3_game::state::GameState;
use civ3_game::tile_effect::TileEffectRef;
use civ3_game::unit::UnitRef;

use crate::advisor_culture::CultureAdvisor;
use crate::advisor_domestic::DomesticAdvisor;
use crate::advisor_espionage::EspionageState;
use crate::advisor_foreign::ForeignAdvisor;
use crate::advisor_military::MilitaryAdvisor;
use crate::advisor_spaceship::Spaceship;
use crate::advisor_trade::TradeAdvisor;
use crate::advisor_tree::TechTree;
use crate::advisors_form::AdvisorsForm;
use crate::aerial_view::AerialView;
use crate::animator_state::Animator;
use crate::choice_grid::ChoiceGridState;
use crate::city_form::CityForm;
use crate::civilopedia::Civilopedia;
use crate::context_menu::ContextMenu;
use crate::controls::scroll_bar::{scroll_bar_defaults_large, scroll_bar_defaults_small};
use crate::controls::window::{window_close, window_open, window_refresh};
use crate::diplomacy_form::DiplomacyForm;
use crate::engine::dataio_classes::{TheConsoleRecord, TheForeignRecord};
use crate::engine::form::{Form, Window};
use crate::engine::window::window_helpers::jgl_surface_of;
use crate::era_splash::EraSplash;
use crate::file_browser::FileBrowser;
use crate::file_window::FileWindow;
use crate::history_book::HistoryBook;
use crate::main_screen::{MainGui, MainScreen, NoticeAction};
use crate::map_view::MapView;
use crate::mp_setup_screen::MpSession;
use crate::palace_view::PalaceView;
use crate::picker::{Picker, PickerClass, PickerRef};
use crate::player_setup::PlayerSetup;
use crate::popup::{GamePopup, Popup, PopupChoices};
use crate::scenario_list::ScenarioScreen;
use crate::state::{InterfaceState, UiCx};
use crate::text_field_group::TextFieldGroupState;
use crate::wonder_splash::WonderSplash;

use civ3_game::interface::{
	BuildChoice, FileWindowEnd, HutValue, Interface, NoticeAction as RulesNoticeAction, PopupEnd,
	PopupForm, PopupKind, PopupPicture, Screen, ScreenTiles,
};

/// The main screen's and the turn window's state while a person of a
/// hotseat game gives a password [guess]. The original asks jgl's IsRGB565
/// (slot 0xb4) before each window's state and doesn't use the answer,
/// which is 0.
const window_hidden: u32 = 0x8000_0000;

/// A popup form that a rule builds (`PopupForm`): the game's own popup or a
/// lasting one of the interface's, or one of the rule's own, made in its
/// storage here (zeroed, as the original's frame is where it is
/// constructed), where the rule opens it again over what the last one
/// left.
#[derive(Clone, Copy, Debug, Default)]
pub struct PopupFormEntry {
	/// The storage of the rule's own popup, a window made zero-filled.
	pub own: Option<WindowId>,
	/// The popup the form builds; none for a frame slot until it is opened.
	pub popup: Option<WindowId>,
}

/// The interface's store of the popup forms that the rules build, by the
/// handles they keep.
pub type PopupForms = Arena<PopupFormEntry>;

impl InterfaceState {
	fn popup_form_entry(&self, form: PopupForm) -> PopupFormEntry {
		self.popup_forms[form.cast()]
	}

	/// The popup a form builds.
	fn popup_of(&self, form: PopupForm) -> WindowId {
		self.popup_form_entry(form)
			.popup
			.expect("a rule's popup is opened before it is built")
	}

	/// The choices of a form's popup.
	fn choices_of(&self, form: PopupForm) -> WindowId {
		self.windows
			.part::<Popup>(self.popup_of(form))
			.choices_storage
			.id
	}

	fn screen(&self) -> &MainScreen {
		self.windows.part::<MainScreen>(self.main_screen.id)
	}

	fn screen_mut(&mut self) -> &mut MainScreen {
		self.windows.part_mut::<MainScreen>(self.main_screen.id)
	}

	/// Each screen's form, whose window is its first part.
	fn form(&self, screen: Screen) -> WindowId {
		match screen {
			Screen::main => self.main_screen.id,
			Screen::main_gui => self.main_gui(),
			Screen::city => self.city_form.id,
			Screen::diplomacy => self.diplomacy_form.id,
			Screen::advisors => self.advisors.id,
			Screen::aerial => self.aerial_view.id,
			Screen::spaceship => self.spaceship_screen.id,
			// get_popup_form's, which gives the game's popup form.
			Screen::popup => self.popup_form.id,
			Screen::busy_cursor => self.windows.part::<MainGui>(self.main_gui()).progress.id,
		}
	}
}

/// The research's list of techs.
fn research_list(cx: &UiCx<'_>) -> PickerRef {
	cx.ui
		.research_list
		.expect("the research's list is open while it chooses")
}

/// The file window while a Save or Load dialog has it open.
fn file_window(cx: &UiCx<'_>) -> WindowId {
	cx.ui
		.file_window
		.expect("the file window is open while a dialog runs")
}

/// An owned window's end (OwnedWindow's reset): its destructor, then its
/// storage freed.
fn end_owned(cx: &mut UiCx<'_>, window: Option<WindowId>, destruct: fn(&mut UiCx<'_>, WindowId)) {
	if let Some(id) = window {
		destruct(cx, id);
		cx.ui.windows.free(cx.es, id);
	}
}

/// The step of a long task's progress, each load followed by its step.
fn step(cx: &mut UiCx<'_>) {
	let gui = cx.ui.main_gui();
	MainGui::log_progress(cx, gui, 1, None);
}

impl Interface for InterfaceState {
	// ---------------------------------------------------------------- queries

	fn screen_player(&self) -> i32 {
		self.screen().screen_player
	}

	fn set_screen_player(&mut self, player: i32) {
		self.screen_mut().screen_player = player;
	}

	fn tile_on_screen(&self, gs: &GameState, x: i32, y: i32, margin_x: i32, margin_y: i32) -> bool {
		self.screen().tile_on_screen(gs, x, y, margin_x, margin_y) != 0
	}

	fn unit_on_screen(&self, gs: &GameState, u: UnitRef, margin_x: i32, margin_y: i32) -> bool {
		self.screen().unit_on_screen(gs, u, margin_x, margin_y) != 0
	}

	fn watches(&self, gs: &GameState, x: i32, y: i32, u: UnitRef) -> bool {
		self.screen().watches_unit_at(gs, x, y, u) != 0
	}

	fn screen_tiles(&self) -> ScreenTiles {
		let s = self.screen();
		ScreenTiles {
			left: s.screen_tile_left,
			top: s.screen_tile_top,
			right: s.screen_tile_right,
			bottom: s.screen_tile_bottom,
		}
	}

	fn selected_unit(&self) -> Option<UnitRef> {
		self.screen().current_unit_holder.current_unit
	}

	fn shown(&self, screen: Screen) -> bool {
		Window::shown_in(&self.windows, self.form(screen)) != 0
	}

	fn aerial_city(&self) -> Option<CityRef> {
		self.windows.part::<AerialView>(self.aerial_view.id).city
	}

	// ---------------------------------------------------- popups and screens

	fn popup_script(&self) -> &[u8] {
		self.script_path.view()
	}

	fn popup_open(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		kind: PopupKind,
	) -> PopupForm {
		let cx = &mut UiCx::new(gs, es, self);
		let entry = match kind {
			PopupKind::shared => PopupFormEntry {
				own: None,
				popup: Some(crate::popup::popup::get_popup_form(cx)),
			},
			PopupKind::own | PopupKind::own_slot => {
				let storage = cx.ui.windows.make::<GamePopup>(cx.es).id;
				let popup = if kind == PopupKind::own {
					GamePopup::construct(cx, storage);
					Some(storage)
				} else {
					None
				};
				PopupFormEntry {
					own: Some(storage),
					popup,
				}
			}
			PopupKind::telepad => PopupFormEntry {
				own: None,
				popup: Some(cx.ui.telepad_popup.id),
			},
			PopupKind::stealth_target => PopupFormEntry {
				own: None,
				popup: Some(cx.ui.stealth_target_popup.id),
			},
			PopupKind::unit_selection => PopupFormEntry {
				own: None,
				popup: Some(cx.ui.popup.id),
			},
			PopupKind::tutorial_lesson => PopupFormEntry {
				own: None,
				popup: Some(cx.ui.tutorial_screen.lesson_popup.id),
			},
		};
		cx.ui.popup_forms.insert(entry).cast()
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
		let popup = self.popup_of(form);
		let cx = &mut UiCx::new(gs, es, self);
		Popup::form_set_text(cx, popup, script, key, choice, field, flags, None)
	}

	fn popup_base_text(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		form: PopupForm,
		key: &[u8],
		flags: u32,
	) {
		let popup = self.popup_of(form);
		let cx = &mut UiCx::new(gs, es, self);
		crate::net::popup_text::set_base_script_text(cx, popup, key, flags);
	}

	fn popup_add_text(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		form: PopupForm,
		text: &[u8],
		first: bool,
	) -> i32 {
		let popup = self.popup_of(form);
		let cx = &mut UiCx::new(gs, es, self);
		Popup::add_text(cx, popup, Some(text), first)
	}

	fn popup_add_choice(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		form: PopupForm,
		text: &[u8],
		value: i32,
	) -> i32 {
		let choices = self.choices_of(form);
		let cx = &mut UiCx::new(gs, es, self);
		PopupChoices::add_choice(cx, choices, Some(text), value)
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
		let choices = self.choices_of(form);
		let cx = &mut UiCx::new(gs, es, self);
		TextFieldGroupState::add(cx, choices, Some(label), Some(text), size as u32);
	}

	fn popup_entered(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		form: PopupForm,
	) -> Vec<u8> {
		es.entered_text[0].view().to_vec()
	}

	fn popup_title(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		form: PopupForm,
		text: &[u8],
	) {
		let popup = self.popup_of(form);
		Popup::set_title(&mut UiCx::new(gs, es, self), popup, Some(text));
	}

	fn popup_add_flags(&mut self, form: PopupForm, flags: u32) {
		let popup = self.popup_of(form);
		self.windows.part_mut::<Popup>(popup).flags |= flags;
	}

	fn popup_sprite_picture(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		form: PopupForm,
		picture: SpriteRef,
		id: i32,
	) {
		let popup = self.popup_of(form);
		let grid = self.choices_of(form);
		let cx = &mut UiCx::new(gs, es, self);
		let count = ChoiceGridState::of(&cx.ui.windows, grid)
			.pictures
			.list
			.count;
		cx.ui.windows.part_mut::<Popup>(popup).unknown_13d8 =
			if count == 0 { Some(picture) } else { None };
		crate::controls::choice_grid::popup_picture_set(cx, grid, Some(picture), None, id);
	}

	fn popup_drop_picture(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		form: PopupForm,
		picture: SpriteRef,
	) {
		let popup = self.popup_of(form);
		Popup::drop_picture(&mut UiCx::new(gs, es, self), popup, picture);
	}

	fn tech_picture(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		tech: i32,
		sprite: SpriteRef,
	) {
		let tree = self.tech_tree.id;
		let cx = &mut UiCx::new(gs, es, self);
		crate::civilopedia::civilopedia_techs::tech_picture(cx, tree, tech, Some(sprite));
	}

	fn large_scroll_bars(&mut self, gs: &mut GameState, es: &mut EngineState) {
		scroll_bar_defaults_large(&mut UiCx::new(gs, es, self));
	}

	fn research_menu_open(&mut self, gs: &mut GameState, es: &mut EngineState) {
		let cx = &mut UiCx::new(gs, es, self);
		let menu = cx.ui.windows.make::<ContextMenu>(cx.es).id;
		ContextMenu::construct(cx, menu);
		cx.ui.research_menu = Some(menu);
	}

	fn research_list_open(&mut self, gs: &mut GameState, es: &mut EngineState) {
		let cx = &mut UiCx::new(gs, es, self);
		let list = cx
			.ui
			.windows
			.make_picker(cx.es, PickerClass::CivilopediaPicker);
		Picker::construct(cx, list);
		cx.ui.research_list = Some(list);
	}

	fn research_menu_create(&mut self, gs: &mut GameState, es: &mut EngineState) {
		let menu = self
			.research_menu
			.expect("the research's menu is open while it chooses");
		ContextMenu::create_menu(&mut UiCx::new(gs, es, self), menu, None);
	}

	fn research_list_first(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		text: &[u8],
		link: i32,
	) {
		let cx = &mut UiCx::new(gs, es, self);
		let list = research_list(cx);
		let screen = cx.ui.main_screen.id;
		Picker::set_parent(cx, list, Some(screen));
		Picker::add(cx, list, Some(text), link);
		Picker::select(cx, list, link);
		scroll_bar_defaults_small(cx);
		civ3_engine::graphics::snippets::text_param_list(cx.es, 0, Some(list), link);
	}

	fn research_list_add(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		text: &[u8],
		link: i32,
	) {
		let cx = &mut UiCx::new(gs, es, self);
		let list = research_list(cx);
		Picker::add(cx, list, Some(text), link);
	}

	fn research_list_chosen(&mut self, gs: &mut GameState, es: &mut EngineState) -> i32 {
		let cx = &mut UiCx::new(gs, es, self);
		let chosen = cx.ui.windows.pickers[research_list(cx)].picker.chosen;
		let civilopedia = cx.ui.civilopedia.id;
		Civilopedia::link_record(cx, civilopedia, chosen)
	}

	fn research_list_close(&mut self, gs: &mut GameState, es: &mut EngineState) {
		let cx = &mut UiCx::new(gs, es, self);
		if let Some(list) = cx.ui.research_list.take() {
			Picker::destruct(cx, list);
			cx.ui.windows.free_picker(cx.es, list);
		}
	}

	fn research_menu_close(&mut self, gs: &mut GameState, es: &mut EngineState) {
		let cx = &mut UiCx::new(gs, es, self);
		let menu = cx.ui.research_menu.take();
		end_owned(cx, menu, ContextMenu::destruct);
	}

	fn popup_place(&mut self, gs: &mut GameState, es: &mut EngineState, form: PopupForm) {
		let popup = self.popup_of(form);
		let cx = &mut UiCx::new(gs, es, self);
		let (head, x, y) = {
			let game_popup = cx.ui.windows.part::<GamePopup>(popup);
			let p = &game_popup.popup;
			(game_popup.head.id, p.want_x, p.want_y)
		};
		Window::r#move(cx, head, x as u32, y as u32);
	}

	fn take_down_lesson(&mut self, gs: &mut GameState, es: &mut EngineState) {
		crate::popup::tutorial_popup::tutorial_key_check(&mut UiCx::new(gs, es, self));
	}

	fn lesson_popup_end(&mut self, gs: &mut GameState, es: &mut EngineState) {
		// TutorialPopup's destructor is the game popup's.
		let popup = self.tutorial_screen.lesson_popup.id;
		crate::popup::GamePopup::destruct(&mut UiCx::new(gs, es, self), popup);
	}

	/// A picture of the popup's grid under `kind`, kept as the popup's own
	/// where it has none yet: the embassy's (the third of the cities'
	/// icons).
	fn popup_picture(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		form: PopupForm,
		picture: PopupPicture,
		id: i32,
		kind: i32,
	) {
		let sprite = match picture {
			PopupPicture::embassy => self.city_icon_sprites[2],
		};
		let popup = self.popup_of(form);
		let grid = self.choices_of(form);
		let cx = &mut UiCx::new(gs, es, self);
		let count = ChoiceGridState::of(&cx.ui.windows, grid)
			.pictures
			.list
			.count;
		cx.ui.windows.part_mut::<Popup>(popup).unknown_13d8 =
			if count == 0 { Some(sprite) } else { None };
		crate::controls::choice_grid::popup_picture_set(cx, grid, Some(sprite), None, kind);
	}

	fn popup_show(&mut self, gs: &mut GameState, es: &mut EngineState, form: PopupForm) -> i32 {
		let popup = self.popup_of(form);
		Popup::show(&mut UiCx::new(gs, es, self), popup, 0, None)
	}

	/// Either end is the popup's destructor, which the original calls or
	/// inlines.
	fn popup_end(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		form: PopupForm,
		how: PopupEnd,
	) {
		let popup = self.popup_of(form);
		GamePopup::destruct(&mut UiCx::new(gs, es, self), popup);
	}

	fn popup_reopen(&mut self, gs: &mut GameState, es: &mut EngineState, form: PopupForm) {
		let own = self
			.popup_form_entry(form)
			.own
			.expect("a frame slot's form has its storage");
		GamePopup::construct(&mut UiCx::new(gs, es, self), own);
		self.popup_forms[form.cast()].popup = Some(own);
	}

	/// The record of the form freed, with its storage where it is the
	/// rule's own; nothing else, as the original's destructor of the
	/// storage runs no window's destructor.
	fn popup_release(&mut self, gs: &mut GameState, es: &mut EngineState, form: PopupForm) {
		let entry = self
			.popup_forms
			.remove(form.cast())
			.expect("a popup form released once");
		if let Some(own) = entry.own {
			self.windows.free(es, own);
		}
	}

	fn close_popups(&mut self, gs: &mut GameState, es: &mut EngineState, force: bool) {
		crate::popup::popup_reset::close_popups(&mut UiCx::new(gs, es, self), force);
	}

	fn error(&mut self, gs: &mut GameState, es: &mut EngineState, key: &[u8], code: i32) -> u32 {
		crate::popup::error_message::error_message(&mut UiCx::new(gs, es, self), key, code)
	}

	fn civilopedia_link(&self, record: i32, kind: i32) -> i32 {
		Civilopedia::linked_entry(self, self.civilopedia.id, record, kind)
	}

	fn open_civilopedia(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		key: &[u8],
		remember: bool,
	) {
		let civilopedia = self.civilopedia.id;
		Civilopedia::open_entry(
			&mut UiCx::new(gs, es, self),
			civilopedia,
			key,
			u8::from(remember),
		);
	}

	fn open_city(&mut self, gs: &mut GameState, es: &mut EngineState, city: CityRef, opener: i32) {
		let form = self.city_form.id;
		CityForm::show(&mut UiCx::new(gs, es, self), form, Some(city), opener);
	}

	fn open_advisor(&mut self, gs: &mut GameState, es: &mut EngineState, advisor: i32) {
		let advisors = self.advisors.id;
		AdvisorsForm::open_advisor(&mut UiCx::new(gs, es, self), advisors, advisor);
	}

	fn open_espionage(&mut self, gs: &mut GameState, es: &mut EngineState, row: i32) {
		let screen = self.espionage_screen.id;
		EspionageState::open_on(&mut UiCx::new(gs, es, self), screen, row);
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
		let form = self.diplomacy_form.id;
		DiplomacyForm::do_diplomacy(
			&mut UiCx::new(gs, es, self),
			form,
			message,
			arg,
			civ,
			no_audience,
			meeting,
			their_proposal,
			our_offers,
			their_offers,
		);
	}

	fn name_unit(&mut self, gs: &mut GameState, es: &mut EngineState, u: UnitRef, leader: bool) {
		let screen = self.main_screen.id;
		MainScreen::name_unit(&mut UiCx::new(gs, es, self), screen, u, u8::from(leader));
	}

	fn confirm_population_unit(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		r#type: i32,
		city: CityRef,
	) -> i32 {
		let screen = self.main_screen.id;
		MainScreen::confirm_population_unit(&mut UiCx::new(gs, es, self), screen, r#type, city)
	}

	fn choose_build(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		city: CityRef,
		r#type: i32,
		id: i32,
	) -> BuildChoice {
		crate::city::production_done::production_done_popup(
			&mut UiCx::new(gs, es, self),
			city,
			r#type,
			id,
		)
	}

	fn choose_build_end(&mut self, gs: &mut GameState, es: &mut EngineState) {
		crate::city::production_done::production_done_end(&mut UiCx::new(gs, es, self));
	}

	fn wonder_movie(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		building: i32,
		city: CityRef,
	) {
		let splash = self.wonder_movie.id;
		WonderSplash::play(&mut UiCx::new(gs, es, self), splash, building, Some(city));
	}

	fn needs_improvement(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		city: CityRef,
		building: i32,
	) {
		let screen = self.main_screen.id;
		MainScreen::needs_improvement(&mut UiCx::new(gs, es, self), screen, city, building);
	}

	fn in_diplomacy(&self) -> bool {
		self.windows
			.part::<DiplomacyForm>(self.diplomacy_form.id)
			.is_open
			!= 0
	}

	fn era_splash(&mut self, gs: &mut GameState, es: &mut EngineState, era: i32) {
		let splash = self.era_splash.id;
		EraSplash::show(&mut UiCx::new(gs, es, self), splash, era);
	}

	fn new_government_available(&mut self, gs: &mut GameState, es: &mut EngineState, tech: i32) {
		let screen = self.main_screen.id;
		MainScreen::new_government_available(&mut UiCx::new(gs, es, self), screen, tech);
	}

	fn palace_view(&mut self, gs: &mut GameState, es: &mut EngineState, palace: i32) {
		let view = self.palace_view.id;
		PalaceView::show(&mut UiCx::new(gs, es, self), view, palace);
	}

	fn palace_view_parts(&self) -> i32 {
		self.windows
			.part::<PalaceView>(self.palace_view.id)
			.most_parts
	}

	fn end_screens(&mut self, gs: &mut GameState, es: &mut EngineState, kind: i32, winner: i32) {
		crate::screens::end_screens::end_screens_show(&mut UiCx::new(gs, es, self), kind, winner);
	}

	fn player_setup_open(&mut self, gs: &mut GameState, es: &mut EngineState) {
		let cx = &mut UiCx::new(gs, es, self);
		let setup = cx.ui.windows.make::<PlayerSetup>(cx.es).id;
		PlayerSetup::construct(cx, setup);
		cx.ui.player_setup_screen = Some(setup);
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
		let setup = self
			.player_setup_screen
			.expect("the player setup is open while it runs");
		PlayerSetup::run_setup(
			&mut UiCx::new(gs, es, self),
			setup,
			civ_out,
			civs,
			leader,
			u8::from(new_game),
		)
	}

	fn player_setup_close(&mut self, gs: &mut GameState, es: &mut EngineState) {
		let cx = &mut UiCx::new(gs, es, self);
		let setup = cx.ui.player_setup_screen.take();
		end_owned(cx, setup, PlayerSetup::destruct);
	}

	fn file_window_open(&mut self, gs: &mut GameState, es: &mut EngineState) {
		let cx = &mut UiCx::new(gs, es, self);
		let window = cx.ui.windows.make::<FileWindow>(cx.es).id;
		FileWindow::construct(cx, window);
		cx.ui.file_window = Some(window);
	}

	fn file_window_create(&mut self, gs: &mut GameState, es: &mut EngineState, caption: u32) {
		let cx = &mut UiCx::new(gs, es, self);
		let window = file_window(cx);
		FileWindow::create_titled(cx, window, caption);
	}

	fn file_window_set_file(&mut self, gs: &mut GameState, es: &mut EngineState, path: &[u8]) {
		let cx = &mut UiCx::new(gs, es, self);
		let window = file_window(cx);
		FileBrowser::set_file(cx, window, Some(path));
	}

	fn file_window_add_extension(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		extension: &[u8],
	) {
		let cx = &mut UiCx::new(gs, es, self);
		let window = file_window(cx);
		FileBrowser::add_extension(cx, window, Some(extension));
	}

	fn file_window_choose(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		save: bool,
	) -> Option<Vec<u8>> {
		let cx = &mut UiCx::new(gs, es, self);
		let window = file_window(cx);
		if save {
			FileWindow::save(cx, window)
		} else {
			FileWindow::load(cx, window)
		}
	}

	fn file_window_reset(&mut self, gs: &mut GameState, es: &mut EngineState) {
		let cx = &mut UiCx::new(gs, es, self);
		let window = file_window(cx);
		Form::reset_form(cx, window);
	}

	/// Each end is the window's destructor, which the load's cancel, the
	/// save and the load inline as far as differing parts of it.
	fn file_window_close(&mut self, gs: &mut GameState, es: &mut EngineState, how: FileWindowEnd) {
		let cx = &mut UiCx::new(gs, es, self);
		let window = cx.ui.file_window.take();
		end_owned(cx, window, FileWindow::destruct);
	}

	fn in_game(&self, gs: &GameState) -> bool {
		gs.no_game_running == 0
	}

	fn lay_out_loaded_views(&mut self, gs: &mut GameState, es: &mut EngineState) {
		let cx = &mut UiCx::new(gs, es, self);
		let gui = cx.ui.main_gui();
		let advisors = cx.ui.advisors.id;
		MapView::lay_out(cx, gui, -1, -1, 1);
		MainGui::log_progress(cx, gui, 1, None);
		MapView::update(cx, gui);
		MainGui::log_progress(cx, gui, 1, None);
		MapView::lay_out(cx, advisors, 0x12c, 0x91, 1);
		MainGui::log_progress(cx, gui, 1, None);
		MapView::update(cx, advisors);
		MainGui::log_progress(cx, gui, 1, None);
	}

	fn victory_movie(&mut self, gs: &mut GameState, es: &mut EngineState, race: bool) {
		let screen = self.main_screen.id;
		MainScreen::victory_movie(&mut UiCx::new(gs, es, self), screen, u8::from(race));
	}

	fn popup_player_list(&mut self, list: i32) {
		self.popup_player_list = list as u32;
	}

	// ------------------------------------------------------------- messages

	fn map_message(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		x: i32,
		y: i32,
		key: &[u8],
		pause: i32,
	) {
		let screen = self.main_screen.id;
		MainScreen::map_message(&mut UiCx::new(gs, es, self), screen, x, y, key, pause);
	}

	/// A notice's click: the advisor that the summary opens, or nothing.
	fn notice(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		key: &[u8],
		action: RulesNoticeAction,
	) {
		let call = match action {
			RulesNoticeAction::none => None,
			RulesNoticeAction::culture_advisor => Some(NoticeAction::summary_open_culture_advisor),
			RulesNoticeAction::foreign_advisor => Some(NoticeAction::summary_open_foreign_advisor),
		};
		let gui = self.main_gui();
		MainGui::show_notice(&mut UiCx::new(gs, es, self), gui, key, call);
	}

	fn wonder_started(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		player: i32,
		building: i32,
	) {
		let screen = self.main_screen.id;
		MainScreen::wonder_started(&mut UiCx::new(gs, es, self), screen, player, building);
	}

	fn log(&mut self, gs: &mut GameState, es: &mut EngineState, text: &[u8], x: i32, y: i32) {
		let gui = self.main_gui();
		MainGui::log_add(&mut UiCx::new(gs, es, self), gui, text, x, y);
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
		let screen = self.main_screen.id;
		MainScreen::hut_message(
			&mut UiCx::new(gs, es, self),
			screen,
			player,
			x,
			y,
			tribe,
			kind,
			value,
			extra,
		);
	}

	fn disorder_report(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		city: CityRef,
		deferred: bool,
	) {
		let screen = self.main_screen.id;
		MainScreen::disorder_report(
			&mut UiCx::new(gs, es, self),
			screen,
			city,
			u8::from(deferred),
		);
	}

	fn civ_destroyed(&mut self, gs: &mut GameState, es: &mut EngineState, dead: i32, killer: i32) {
		let screen = self.main_screen.id;
		MainScreen::civ_destroyed(&mut UiCx::new(gs, es, self), screen, dead, killer);
	}

	fn busy(&self) -> bool {
		self.windows.part::<MainGui>(self.main_gui()).progress_open != 0
	}

	fn progress_begin(&mut self, gs: &mut GameState, es: &mut EngineState, steps: u32) {
		let gui = self.main_gui();
		MainGui::log_begin_progress(&mut UiCx::new(gs, es, self), gui, steps, 1, None);
	}

	/// The rules give the original's null text as an empty one.
	fn progress(&mut self, gs: &mut GameState, es: &mut EngineState, step: u32, text: &[u8]) {
		let gui = self.main_gui();
		let text = (!text.is_empty()).then_some(text);
		MainGui::log_progress(&mut UiCx::new(gs, es, self), gui, step, text);
	}

	/// As the original inlines it: the cursor of the busy cursor's form put
	/// back where it is up or shown, then the form reset.
	fn end_busy(&mut self, gs: &mut GameState, es: &mut EngineState) {
		let cx = &mut UiCx::new(gs, es, self);
		let gui = cx.ui.main_gui();
		let progress = cx.ui.windows.part::<MainGui>(gui).progress.id;
		let busy = cx.ui.windows.part::<MainGui>(gui).progress_open;
		if busy != 0 || Window::shown(cx, progress) != 0 {
			let cursor = cx.ui.windows.part::<MainGui>(gui).saved_cursor;
			civ3_window::input::set_cursor(cursor);
			cx.ui.windows.part_mut::<MainGui>(gui).progress_open = 0;
		}
		Form::reset_form(cx, progress);
	}

	// -------------------------------------------------------------- redraws

	fn redraw_screen(&mut self) {
		crate::main::main_screen_view::request_redraw(self);
	}

	fn redraw_map(&mut self) {
		self.animator_mut().map_redraw = 1;
	}

	fn redraw_sight(&mut self) {
		self.animator_mut().sight_redraw = 1;
	}

	fn refresh_map(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		x: i32,
		y: i32,
		level: i32,
	) {
		let gui = self.main_gui();
		MapView::refresh_at(&mut UiCx::new(gs, es, self), gui, x, y, level);
	}

	fn redraw_all_tiles(&mut self, gs: &mut GameState, es: &mut EngineState) {
		let gui = self.main_gui();
		MapView::redraw_tiles(&mut UiCx::new(gs, es, self), gui, 1);
	}

	fn refresh_map_view(&mut self, bits: u32) {
		let gui = self.main_gui();
		self.windows.part_mut::<MainGui>(gui).navigator.laid_out |= bits;
	}

	fn remove_tile_effect(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		effect: TileEffectRef,
	) {
		Animator::remove_animation(&mut UiCx::new(gs, es, self), effect, true);
	}

	fn redraw_tile(&mut self, x: i32, y: i32) {
		self.screen_mut().redraw_tile(x, y);
	}

	fn redraw_explored_tile(&mut self, gs: &mut GameState, es: &mut EngineState, x: i32, y: i32) {
		let screen = self.main_screen.id;
		MainScreen::redraw_explored_tile(&mut UiCx::new(gs, es, self), screen, x, y);
	}

	fn draw_tile(&mut self, gs: &mut GameState, es: &mut EngineState, x: i32, y: i32) {
		let screen = self.main_screen.id;
		MainScreen::draw_tile(&mut UiCx::new(gs, es, self), screen, x, y, 0, 0);
	}

	fn extend_dirty(&mut self, x: i32, y: i32) {
		self.screen_mut().extend_dirty(x, y);
	}

	fn refresh(&mut self, gs: &mut GameState, es: &mut EngineState, screen: Screen) {
		let form = self.form(screen);
		window_refresh(&mut UiCx::new(gs, es, self), form);
	}

	fn city_changed(&mut self, gs: &mut GameState, es: &mut EngineState) {
		let cx = &mut UiCx::new(gs, es, self);
		if cx.ui.windows.part::<CityForm>(cx.ui.city_form.id).is_open != 0 {
			let form = cx.ui.city_form.id;
			CityForm::redraw(cx, form);
		}
	}

	fn city_drafted(&mut self, gs: &mut GameState, es: &mut EngineState) {
		let cx = &mut UiCx::new(gs, es, self);
		let form = cx.ui.city_form.id;
		if Window::shown(cx, form) != 0 {
			CityForm::after_draft(cx, form);
		}
	}

	fn spaceship_changed(&mut self, gs: &mut GameState, es: &mut EngineState, locked: bool) {
		let screen = self.spaceship_screen.id;
		Spaceship::update(&mut UiCx::new(gs, es, self), screen, u8::from(locked));
	}

	fn show_tile(&mut self, gs: &mut GameState, es: &mut EngineState, x: i32, y: i32) -> bool {
		let screen = self.main_screen.id;
		MainScreen::show_tile(&mut UiCx::new(gs, es, self), screen, x, y) != 0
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
		let screen = self.main_screen.id;
		MainScreen::center_on(
			&mut UiCx::new(gs, es, self),
			screen,
			x,
			y,
			0,
			force,
			u8::from(always),
		);
	}

	fn scroll_back(&mut self, gs: &mut GameState, es: &mut EngineState) {
		let screen = self.main_screen.id;
		let (x, y) = (self.screen().scroll_x, self.screen().scroll_y);
		MainScreen::scroll_to(&mut UiCx::new(gs, es, self), screen, x, y, 0, 1);
	}

	fn select_unit(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		unit: Option<UnitRef>,
		regroup: u32,
	) {
		let screen = self.main_screen.id;
		MainScreen::select_unit(&mut UiCx::new(gs, es, self), screen, unit, regroup);
	}

	fn new_selectable_unit(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		owner: i32,
		id: i32,
	) {
		let screen = self.screen_mut();
		if screen.turn_waiting != 0 && owner == screen.screen_player {
			let cursor = screen.cycle_cursor;
			screen.selectable.insert_after(id, cursor);
		}
	}

	// ----------------------------------------------------------- animations

	fn play_unit(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		u: UnitRef,
		kind: i32,
		pump: bool,
	) {
		Animator::play_unit(&mut UiCx::new(gs, es, self), u, kind, u8::from(pump));
	}

	fn run_animations(&mut self, gs: &mut GameState, es: &mut EngineState) {
		Animator::run(&mut UiCx::new(gs, es, self));
	}

	fn wait(&mut self, gs: &mut GameState, es: &mut EngineState, ms: i32, pump: bool) {
		Animator::wait(&mut UiCx::new(gs, es, self), ms, u8::from(pump));
	}

	fn collect_units(&mut self, gs: &mut GameState, es: &mut EngineState) {
		Animator::collect_units(&mut UiCx::new(gs, es, self));
	}

	fn add_moving(&mut self, u: UnitRef) -> i32 {
		self.animator_mut().add_moving(u)
	}

	fn drop_moving(&mut self, u: UnitRef) {
		self.animator_mut().drop_unit(u);
	}

	fn forget_unit(&mut self, gs: &mut GameState, u: UnitRef) {
		self.animator_mut().forget_unit(gs, u);
	}

	fn set_animating(&mut self, on: bool) {
		self.animator_mut().animating = u8::from(on);
	}

	fn animating(&self) -> bool {
		self.animator().animating != 0
	}

	fn show_battle(&mut self, on: bool) {
		let animator = self.animator_mut();
		if on {
			animator.battle_shown |= 1;
		} else {
			animator.battle_shown &= !1;
		}
	}

	fn end_shown_battle(&mut self) {
		self.screen_mut().unknown_4e94 = 1;
		self.show_battle(false);
	}

	fn add_battle_unit(&mut self, u: UnitRef) {
		self.animator_mut().battle_units.append(u);
	}

	fn add_battle_effect(&mut self, effect: AnimationRef) {
		self.animator_mut().battle_effects.append(effect);
	}

	/// Emptied as int_copy(end, end, first) leaves a vector.
	fn clear_battle_units(&mut self) {
		self.animator_mut().battle_units.items.clear();
	}

	fn clear_battle_effects(&mut self) {
		self.animator_mut().battle_effects.items.clear();
	}

	fn moving_count(&self) -> i32 {
		self.animator().moving_count
	}

	fn update_animations(&mut self, gs: &mut GameState, es: &mut EngineState) {
		Animator::update(&mut UiCx::new(gs, es, self));
	}

	fn end_moves(&mut self, gs: &mut GameState, es: &mut EngineState) {
		Animator::end_moves(&mut UiCx::new(gs, es, self));
	}

	fn toggle_shaking(&mut self) {
		let animator = self.animator_mut();
		animator.shaking = u8::from(animator.shaking == 0);
	}

	fn keep_cursor(&mut self) {
		self.animator_mut().keep_cursor = 1;
	}

	/// The battle's frame surface, made with the window system's event sink
	/// (`UiCx`), which its tables' timers pump.
	fn frame_surface(&mut self, gs: &mut GameState, es: &mut EngineState) -> Surface {
		Surface::new(&mut UiCx::new(gs, es, self))
	}

	fn end_frame_surface(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		mut surface: Surface,
	) {
		surface.destruct(&mut UiCx::new(gs, es, self));
	}

	// ------------------------------------------------------------ the turns

	fn front_end(&mut self, gs: &mut GameState, es: &mut EngineState, loaded: bool) -> i32 {
		gs.no_game_running = 1;
		crate::screens::front_end::game_start(&mut UiCx::new(gs, es, self), u8::from(loaded))
	}

	fn game_running(&mut self, gs: &mut GameState, es: &mut EngineState) {
		gs.no_game_running = 0;
	}

	fn start_turns(&mut self, gs: &mut GameState, es: &mut EngineState) {
		let screen = self.main_screen.id;
		MainScreen::start_turns(&mut UiCx::new(gs, es, self), screen);
	}

	fn lay_out_advisor_map(&mut self, gs: &mut GameState, es: &mut EngineState) {
		let advisors = self.advisors.id;
		MapView::lay_out(&mut UiCx::new(gs, es, self), advisors, 0x12c, 0x91, 1);
	}

	fn history_book_start(&mut self, gs: &mut GameState, es: &mut EngineState) {
		let book = self.history_book.id;
		HistoryBook::start(&mut UiCx::new(gs, es, self), book);
	}

	fn show_main_screen(&mut self, gs: &mut GameState, es: &mut EngineState, x: i32, y: i32) {
		let cx = &mut UiCx::new(gs, es, self);
		let screen = cx.ui.main_screen.id;
		let turn_window = cx.ui.turn_window();
		let gui = cx.ui.main_gui();
		window_open(cx, turn_window, 0);
		Form::clear(cx, screen, window_hidden);
		MainGui::start(cx, gui);
		let selected = cx.ui.screen().current_unit_holder.current_unit;
		if let Some(selected) = selected {
			let (ux, uy) = (cx.gs.units[selected].x, cx.gs.units[selected].y);
			MainScreen::center_on(cx, screen, ux, uy, 0, 0, 0);
		} else {
			MainScreen::center_on(cx, screen, x, y, 0, 0, 0);
		}
	}

	fn debug_start(&mut self, gs: &mut GameState, es: &mut EngineState) {
		let screen = self.main_screen.id;
		MainScreen::debug_start(&mut UiCx::new(gs, es, self), screen);
	}

	fn start_turn_timer(&mut self, gs: &mut GameState, es: &mut EngineState) {
		let cx = &mut UiCx::new(gs, es, self);
		let screen = cx.ui.main_screen.id;
		crate::engine::window::event_sink::set_timer(
			cx,
			crate::engine::window::event_sink::TimerAt::Window(
				screen,
				MainScreen::turn_timer_offset,
			),
			TimerCallback::main_screen_timer_tick,
			Word::Window(screen),
			30000,
			5,
		);
	}

	fn stop_turn_timer(&mut self, gs: &mut GameState, es: &mut EngineState) {
		let cx = &mut UiCx::new(gs, es, self);
		let screen = cx.ui.main_screen.id;
		cx.engine(|calls, ui| {
			let graphics = civ3_engine::pcx::SurfaceOwner::es(calls).jgl;
			ui.windows
				.part_mut::<MainScreen>(screen)
				.turn_timer
				.stop(graphics, calls);
		});
	}

	fn turn_waiting(&self) -> bool {
		self.screen().turn_waiting != 0
	}

	fn set_turn_waiting(&mut self, waiting: bool) {
		self.screen_mut().turn_waiting = u8::from(waiting);
	}

	fn history_book(&mut self, gs: &mut GameState, es: &mut EngineState, era: i32) {
		let book = self.history_book.id;
		HistoryBook::turn(&mut UiCx::new(gs, es, self), book, era);
	}

	fn hide_main(&mut self, gs: &mut GameState, es: &mut EngineState) {
		let cx = &mut UiCx::new(gs, es, self);
		let screen = cx.ui.main_screen.id;
		let turn_window = cx.ui.turn_window();
		let gui = cx.ui.main_gui();
		Form::clear(cx, screen, window_hidden);
		Form::clear(cx, turn_window, window_hidden);
		MainGui::close_gui(cx, gui, 0);
	}

	fn end_messages(&mut self) {
		Animator::end_messages(self.screen_mut());
	}

	/// The person's screens: the map's view, the main screen, the turn's
	/// panels, and the log, opened or (the first time) refreshed.
	fn show_turn_screens(&mut self, gs: &mut GameState, es: &mut EngineState) {
		let cx = &mut UiCx::new(gs, es, self);
		let screen = cx.ui.main_screen.id;
		let gui = cx.ui.main_gui();
		MapView::update(cx, gui);
		window_refresh(cx, screen);
		let panels = {
			let g = cx.ui.windows.part::<MainGui>(gui);
			[
				g.civilopedia_button.id,
				g.menu_button.id,
				g.advisors_button.id,
			]
		};
		for panel in panels {
			crate::dispatch::open(cx, panel, 0);
		}
		if cx.ui.windows.part::<MainGui>(gui).open == 0 {
			cx.ui.windows.part_mut::<MainGui>(gui).open = 1;
			crate::dispatch::refresh(cx, gui);
		} else {
			window_open(cx, gui, 0);
		}
	}

	fn end_human_turn(&mut self, gs: &mut GameState, es: &mut EngineState) {
		let screen = self.main_screen.id;
		MainScreen::end_human_turn(&mut UiCx::new(gs, es, self), screen);
	}

	fn skip_if_sitting_out(&mut self, gs: &mut GameState, es: &mut EngineState, player: i32) {
		let cx = &mut UiCx::new(gs, es, self);
		let screen = cx.ui.main_screen.id;
		if MainScreen::player_sits_out(cx, screen, player) != 0 {
			MainScreen::skip_units(cx, screen, player);
		}
	}

	fn pause_input(&mut self, gs: &mut GameState, es: &mut EngineState) {
		crate::main::main_screen_view::input_pause(&mut UiCx::new(gs, es, self));
	}

	fn resume_input(&mut self, gs: &mut GameState, es: &mut EngineState) {
		crate::main::main_screen_view::input_resume(&mut UiCx::new(gs, es, self));
	}

	/// The log closed whole, then the turn's window cleared to its
	/// surface's colour (0xff without one) and closed.
	fn leave_main(&mut self, gs: &mut GameState, es: &mut EngineState) {
		let cx = &mut UiCx::new(gs, es, self);
		let gui = cx.ui.main_gui();
		MainGui::close_gui(cx, gui, 1);
		let turn_window = cx.ui.turn_window();
		let state = match jgl_surface_of(cx, crate::engine::form::SurfaceAt::Form(turn_window)) {
			Some(jgl) => cx.es.jgl_state.surfaces[jgl].get_clear_colour(),
			None => 0xff,
		};
		Form::clear(cx, turn_window, state);
		window_close(cx, turn_window);
	}

	fn console_record(&mut self) -> Box<dyn DataIO> {
		Box::new(TheConsoleRecord)
	}

	fn foreign_advisor_record(&mut self) -> Box<dyn DataIO> {
		Box::new(TheForeignRecord)
	}

	fn loading(&self) -> bool {
		self.screen().loading != 0
	}

	fn set_loading(&mut self, loading: bool) {
		self.screen_mut().loading = u8::from(loading);
	}

	fn set_start_rates_pending(&mut self, players: u32) {
		self.start_rates_pending = players;
	}

	fn take_start_rates(&mut self, gs: &mut GameState, es: &mut EngineState) {
		crate::advisors::advisor_domestic::take_start_rates(&mut UiCx::new(gs, es, self));
	}

	fn set_tech_tree_theft(&mut self, thief: i32, victim: i32) {
		let tree = self.windows.part_mut::<TechTree>(self.tech_tree.id);
		tree.thief = thief;
		tree.shown_player = victim as u32;
	}

	fn add_list_defaults_flags(&mut self, bits: u32) {
		self.list_part_image_defaults.flags |= bits;
	}

	// ------------------------------------------------- the game's lifecycle

	fn send_session_setup(&mut self, gs: &mut GameState, es: &mut EngineState) {
		let session = self.mp_session.id;
		MpSession::send_game_setup(&mut UiCx::new(gs, es, self), session, 0);
	}

	fn start_fonts(&mut self, gs: &mut GameState, es: &mut EngineState) {
		crate::controls::interface_start_up::interface_start_up(&mut UiCx::new(gs, es, self));
	}

	fn start_up_screens(&mut self, gs: &mut GameState, es: &mut EngineState) {
		crate::screens::screens_start_up::screens_start_up(&mut UiCx::new(gs, es, self));
	}

	fn start_up_advisor_words(&mut self) {
		crate::screens::screens_start_up::advisor_words_start_up(self);
	}

	/// Each load followed by its step of the load's progress.
	fn load_scenario_art(&mut self, gs: &mut GameState, es: &mut EngineState, keep: bool) {
		let cx = &mut UiCx::new(gs, es, self);
		crate::art::scenario_art::unit_art_load_palettes(cx);
		step(cx);
		crate::art::interface_art::interface_load_art(cx);
		step(cx);
		crate::art::scenario_art::CitizenArts::load(cx);
		step(cx);
		let screen = cx.ui.main_screen.id;
		MainScreen::load_leaders(cx, screen);
		step(cx);
		let city_form = cx.ui.city_form.id;
		CityForm::load_art(cx, city_form);
		step(cx);
		let advisors = cx.ui.advisors.id;
		AdvisorsForm::load_all(cx, advisors);
		step(cx);
		let diplomacy = cx.ui.diplomacy_form.id;
		DiplomacyForm::load_tables(cx, diplomacy);
		step(cx);
		let civilopedia = cx.ui.civilopedia.id;
		Civilopedia::read(
			cx,
			civilopedia,
			civ3_base::literals::source::str_civilopedia_file.get(),
			civ3_base::literals::source::str_pedia_icons.get(),
			u8::from(keep),
		);
		step(cx);
		let book = cx.ui.history_book.id;
		HistoryBook::load_art(cx, book);
		step(cx);
		let gui = cx.ui.main_gui();
		MainGui::load_art(cx, gui);
		step(cx);
	}

	/// The engine's texts and sound go between the screens' art and the
	/// interface's, as the original lets go of them.
	fn free_scenario_art(&mut self, gs: &mut GameState, es: &mut EngineState) {
		let cx = &mut UiCx::new(gs, es, self);
		let advisors = cx.ui.advisors.id;
		AdvisorsForm::free_art(cx, advisors);
		let palace = cx.ui.palace_view.id;
		Form::reset_form(cx, palace);
		let civilopedia = cx.ui.civilopedia.id;
		Civilopedia::clear(cx, civilopedia);
		civ3_game::engine::text::text_fields::text_labels_free(cx.gs);
		cx.es.text_buffer.clear();
		let aerial = cx.ui.aerial_view.id;
		AerialView::free_art(cx, aerial);
		civ3_engine::audio_helpers::engine_zero();
		crate::art::scenario_art_free::interface_art_free(cx);
		crate::art::interface_art::improvement_art_free(cx);
		crate::art::scenario_art_free::combo_art_free(cx);
		let screen = cx.ui.main_screen.id;
		MainScreen::save_scroll_speed(cx, screen);
	}

	fn map_renderer_end(&mut self, gs: &mut GameState, es: &mut EngineState) {
		crate::map::map_renderer::destruct(&mut UiCx::new(gs, es, self));
	}

	fn construct_map_renderer(
		&mut self,
		es: &mut EngineState,
		renderer: &mut civ3_game::engine::map_renderer::MapRenderer,
	) {
		crate::map::map_renderer::construct(es, renderer);
	}

	fn reset_palace_view(&mut self) {
		let view = self.palace_view.id;
		self.windows.part_mut::<PalaceView>(view).reset_style();
	}

	fn reset_screens(&mut self, gs: &mut GameState, es: &mut EngineState) {
		let cx = &mut UiCx::new(gs, es, self);
		let diplomacy = cx.ui.diplomacy_form.id;
		DiplomacyForm::reset_form(cx, diplomacy);
		let domestic = cx.ui.domestic_advisor.id;
		DomesticAdvisor::reset_for_game(cx, domestic);
		let trade = cx.ui.trade_advisor.id;
		TradeAdvisor::reset_for_game(cx, trade);
		let military = cx.ui.military_advisor.id;
		MilitaryAdvisor::reset_for_game(cx, military);
		let foreign = cx.ui.foreign_advisor.id;
		ForeignAdvisor::reset_for_game(cx, foreign);
		let culture = cx.ui.culture_advisor.id;
		CultureAdvisor::reset_for_game(cx, culture);
	}

	fn set_popup_script(&mut self, gs: &mut GameState, es: &mut EngineState, path: &[u8]) {
		crate::popup::popup_setters::script_set_path(&mut UiCx::new(gs, es, self), Some(path));
	}

	fn scenario_screen_open(&mut self, gs: &mut GameState, es: &mut EngineState, scenarios: i32) {
		let cx = &mut UiCx::new(gs, es, self);
		let screen = cx.ui.windows.make::<ScenarioScreen>(cx.es).id;
		ScenarioScreen::construct(cx, screen, scenarios);
		cx.ui.scenario_screen = Some(screen);
	}

	fn scenario_screen_run(&mut self, gs: &mut GameState, es: &mut EngineState) -> Vec<u8> {
		let cx = &mut UiCx::new(gs, es, self);
		let screen = cx
			.ui
			.scenario_screen
			.expect("the scenario screen is open while a load runs it");
		ScenarioScreen::run_screen(cx, screen);
		cx.ui
			.windows
			.part::<ScenarioScreen>(screen)
			.path
			.view()
			.to_vec()
	}

	fn scenario_screen_close(&mut self, gs: &mut GameState, es: &mut EngineState) {
		let cx = &mut UiCx::new(gs, es, self);
		let screen = cx.ui.scenario_screen.take();
		end_owned(cx, screen, ScenarioScreen::destruct);
	}

	fn reset_animations(&mut self, gs: &mut GameState) {
		self.animator_mut().reset(gs);
	}

	fn turns_started(&self) -> bool {
		self.screen().city_font.is_some()
	}

	fn new_game(&mut self, gs: &mut GameState, es: &mut EngineState) {
		let screen = self.main_screen.id;
		MainScreen::new_game(&mut UiCx::new(gs, es, self), screen);
	}

	fn reset_main_screen(&mut self, gs: &mut GameState, es: &mut EngineState) {
		let cx = &mut UiCx::new(gs, es, self);
		let screen = cx.ui.main_screen.id;
		cx.ui.screen_mut().site_unit = -1;
		MainScreen::reset_units(cx, screen);
		cx.ui.screen_mut().dirty_area = [-1; 4];
	}

	fn show_grid(&mut self, gs: &mut GameState, es: &mut EngineState) {
		if gs.scenario.map.renderer.grid == 0 {
			crate::map::map_renderer::toggle_grid(&mut UiCx::new(gs, es, self));
		}
	}

	fn pump_messages(&mut self, gs: &mut GameState, es: &mut EngineState) -> u32 {
		crate::engine::window::message_pump::pump_messages(&mut UiCx::new(gs, es, self))
	}

	fn pump_messages_idle(&mut self, gs: &mut GameState, es: &mut EngineState) -> u32 {
		crate::engine::window::message_pump::pump_messages_idle(&mut UiCx::new(gs, es, self))
	}

	fn pump_keyboard(&mut self, gs: &mut GameState, es: &mut EngineState) -> u32 {
		crate::engine::window::message_pump::pump_keyboard(&mut UiCx::new(gs, es, self))
	}

	fn pump_mouse(&mut self, gs: &mut GameState, es: &mut EngineState) -> u32 {
		crate::engine::window::message_pump::pump_mouse(&mut UiCx::new(gs, es, self))
	}

	fn pump_mouse_step(&mut self, gs: &mut GameState, es: &mut EngineState) -> u32 {
		crate::engine::window::message_pump::pump_mouse_step(&mut UiCx::new(gs, es, self))
	}

	fn flush_paint_messages(&mut self, gs: &mut GameState, es: &mut EngineState) -> u32 {
		crate::engine::window::message_pump::flush_paint_messages(&mut UiCx::new(gs, es, self))
	}

	fn game_prepare_screens(&mut self, gs: &mut GameState, es: &mut EngineState) -> u32 {
		crate::engine::window::message_pump::game_prepare_screens(&mut UiCx::new(gs, es, self))
	}

	fn process_text_snippet(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		input: &[u8],
		output: &mut [u8],
	) -> u32 {
		crate::engine::graphics::snippets::process_text_snippet(
			&mut UiCx::new(gs, es, self),
			input,
			output,
		)
	}

	fn save_file_dialog(
		&mut self,
		gs: &mut GameState,
		es: &mut EngineState,
		out: &mut [u8],
		unread: u32,
	) -> i32 {
		crate::game::save::save_dialogs::save_file_dialog(&mut UiCx::new(gs, es, self), out, unread)
	}

	fn sound_set_up(&mut self, gs: &mut GameState, es: &mut EngineState, system: &mut u16) -> u32 {
		crate::game::audio_policy::sound_set_up(&mut UiCx::new(gs, es, self), system)
	}

	/// The host's events taken in through the interface's context, the
	/// platform's `Game`.
	fn is_key_down(&mut self, gs: &mut GameState, es: &mut EngineState, key: u32) -> bool {
		civ3_window::input::is_key_down(&mut UiCx::new(gs, es, self), key)
	}
}
