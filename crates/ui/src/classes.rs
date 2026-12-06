//! The window classes: one variant per class derived from `Window` (the
//! original's, and the remaster's settings dialog), each with its data's
//! struct in its own module, and each base class's part of the classes
//! derived from it. A class's own fields live in its module; a new class
//! gets its variant here, and its overrides are routed in `dispatch`.

use civ3_engine::regions::WindowId;
use civ3_engine::state::EngineState;

use crate::advisor_base::Advisor;
use crate::advisor_culture::CultureAdvisor;
use crate::advisor_demographics::Demographics;
use crate::advisor_domestic::DomesticAdvisor;
use crate::advisor_espionage::EspionageState;
use crate::advisor_foreign::ForeignAdvisor;
use crate::advisor_military::MilitaryAdvisor;
use crate::advisor_science::ScienceAdvisor;
use crate::advisor_spaceship::Spaceship;
use crate::advisor_trade::TradeAdvisor;
use crate::advisor_tree::TechTree;
use crate::advisor_wonders::WondersScreen;
use crate::advisors_form::AdvisorsForm;
use crate::aerial_view::AerialView;
use crate::check_box::CheckBox;
use crate::choice_grid::ChoiceGrid;
use crate::civilopedia::Civilopedia;
use crate::context_menu::ContextMenu;
use crate::controls::{Button, Control};
use crate::credits::Credits;
use crate::diplomacy_form::DiplomacyForm;
use crate::drop_list::DropList;
use crate::end_screens::{RankView, VictoryScreen};
use crate::engine::form::Form;
use crate::engine::window::{DebugWindow, ProgressWindow};
use crate::era_splash::EraSplash;
use crate::file_window::FileWindow;
use crate::front_end::WorldSetup;
use crate::game_menu::GameMenu;
use crate::game_popup::{MpWaitingPopup, NoticePopup, TutorialPopup};
use crate::gamespy_connecting::GamespyConnecting;
use crate::gamespy_staging::GamespyStaging;
use crate::governor::Governor;
use crate::hall_of_fame_screen::{CampaignScreen, HallOfFame};
use crate::history_book::HistoryBook;
use crate::list_box::{ListBox, TaggedListBox};
use crate::main_screen::{CommandButton, MainGui, MainScreen};
use crate::mp_filters::MpFilters;
use crate::mp_joining::MpJoining;
use crate::mp_lobby::MpLobby;
use crate::mp_setup_screen::MpSession;
use crate::mp_waiting::MpWaiting;
use crate::palace_view::PalaceView;
use crate::picker::{PickerField, PickerPopup};
use crate::player_setup::PlayerSetup;
use crate::popup::{GamePopup, Popup, PopupChoices};
use crate::preferences_screen::AudioPreferences;
use crate::radio_list::RadioList;
use crate::replay_screen::ReplayScreen;
use crate::scenario_list::ScenarioScreen;
use crate::screen_statics::{RightClickMenu, TileInfo, UnusedForm};
use crate::screens::remaster_settings::RemasterSettingsDialog;
use crate::scroll_bar::ScrollBar;
use crate::text_field::TextField;
use crate::text_field_group::TextFieldGroup;
use crate::victory_status::VictoryStatus;
use crate::windows::{Part, WindowClass};
use crate::wonder_splash::WonderSplash;

use crate::city_form::{
	CityForm, CityList, CityProductionButton, ImprovementsList, ProductionList,
};

/// Every window class (the closed set of the original's window classes and
/// the remaster's own), without its data: what dispatch matches.
#[derive(Clone, Copy, Debug, PartialEq, Eq, Hash)]
pub enum ClassId {
	Window,
	Form,
	Advisor,
	CultureAdvisor,
	DomesticAdvisor,
	ForeignAdvisor,
	MilitaryAdvisor,
	ScienceAdvisor,
	TechTree,
	TradeAdvisor,
	AdvisorsForm,
	AerialView,
	AudioPreferences,
	CampaignScreen,
	CheckBox,
	ChoiceGrid,
	CityForm,
	Civilopedia,
	ContextMenu,
	RightClickMenu,
	Control,
	Button,
	CityProductionButton,
	CommandButton,
	Credits,
	DebugWindow,
	Demographics,
	DiplomacyForm,
	EraSplash,
	EspionageState,
	FileWindow,
	GamespyConnecting,
	GamespyStaging,
	Governor,
	HallOfFame,
	ListBox,
	DropList,
	PopupChoices,
	TaggedListBox,
	CityList,
	ImprovementsList,
	ProductionList,
	MainGui,
	MainScreen,
	MpFilters,
	MpJoining,
	MpLobby,
	MpSession,
	MpWaiting,
	PalaceView,
	PickerField,
	PlayerSetup,
	Popup,
	GamePopup,
	GameMenu,
	HistoryBook,
	MpWaitingPopup,
	NoticePopup,
	TutorialPopup,
	PickerPopup,
	ProgressWindow,
	RadioList,
	RankView,
	RemasterSettingsDialog,
	ReplayScreen,
	ScenarioScreen,
	ScrollBar,
	Spaceship,
	TextField,
	TextFieldGroup,
	TileInfo,
	UnusedForm,
	VictoryScreen,
	VictoryStatus,
	WonderSplash,
	WondersScreen,
	WorldSetup,
}

/// A window's class and the class's data past the `Window` base: one variant
/// per class, whose struct holds its bases' parts and its own fields.
#[derive(Clone, Debug)]
pub enum Class {
	Window,
	Form(Box<Form>),
	Advisor(Box<Advisor>),
	CultureAdvisor(Box<CultureAdvisor>),
	DomesticAdvisor(Box<DomesticAdvisor>),
	ForeignAdvisor(Box<ForeignAdvisor>),
	MilitaryAdvisor(Box<MilitaryAdvisor>),
	ScienceAdvisor(Box<ScienceAdvisor>),
	TechTree(Box<TechTree>),
	TradeAdvisor(Box<TradeAdvisor>),
	AdvisorsForm(Box<AdvisorsForm>),
	AerialView(Box<AerialView>),
	AudioPreferences(Box<AudioPreferences>),
	CampaignScreen(Box<CampaignScreen>),
	CheckBox(Box<CheckBox>),
	ChoiceGrid(Box<ChoiceGrid>),
	CityForm(Box<CityForm>),
	Civilopedia(Box<Civilopedia>),
	ContextMenu(Box<ContextMenu>),
	RightClickMenu(Box<RightClickMenu>),
	Control(Box<Control>),
	Button(Box<Button>),
	CityProductionButton(Box<CityProductionButton>),
	CommandButton(Box<CommandButton>),
	Credits(Box<Credits>),
	DebugWindow(Box<DebugWindow>),
	Demographics(Box<Demographics>),
	DiplomacyForm(Box<DiplomacyForm>),
	EraSplash(Box<EraSplash>),
	EspionageState(Box<EspionageState>),
	FileWindow(Box<FileWindow>),
	GamespyConnecting(Box<GamespyConnecting>),
	GamespyStaging(Box<GamespyStaging>),
	Governor(Box<Governor>),
	HallOfFame(Box<HallOfFame>),
	ListBox(Box<ListBox>),
	DropList(Box<DropList>),
	PopupChoices(Box<PopupChoices>),
	TaggedListBox(Box<TaggedListBox>),
	CityList(Box<CityList>),
	ImprovementsList(Box<ImprovementsList>),
	ProductionList(Box<ProductionList>),
	MainGui(Box<MainGui>),
	MainScreen(Box<MainScreen>),
	MpFilters(Box<MpFilters>),
	MpJoining(Box<MpJoining>),
	MpLobby(Box<MpLobby>),
	MpSession(Box<MpSession>),
	MpWaiting(Box<MpWaiting>),
	PalaceView(Box<PalaceView>),
	PickerField(Box<PickerField>),
	PlayerSetup(Box<PlayerSetup>),
	Popup(Box<Popup>),
	GamePopup(Box<GamePopup>),
	GameMenu(Box<GameMenu>),
	HistoryBook(Box<HistoryBook>),
	MpWaitingPopup(Box<MpWaitingPopup>),
	NoticePopup(Box<NoticePopup>),
	TutorialPopup(Box<TutorialPopup>),
	PickerPopup(Box<PickerPopup>),
	ProgressWindow(Box<ProgressWindow>),
	RadioList(Box<RadioList>),
	RankView(Box<RankView>),
	RemasterSettingsDialog(Box<RemasterSettingsDialog>),
	ReplayScreen(Box<ReplayScreen>),
	ScenarioScreen(Box<ScenarioScreen>),
	ScrollBar(Box<ScrollBar>),
	Spaceship(Box<Spaceship>),
	TextField(Box<TextField>),
	TextFieldGroup(Box<TextFieldGroup>),
	TileInfo(Box<TileInfo>),
	UnusedForm(Box<UnusedForm>),
	VictoryScreen(Box<VictoryScreen>),
	VictoryStatus(Box<VictoryStatus>),
	WonderSplash(Box<WonderSplash>),
	WondersScreen(Box<WondersScreen>),
	WorldSetup(Box<WorldSetup>),
}

impl Class {
	pub fn id(&self) -> ClassId {
		match self {
			Class::Window => ClassId::Window,
			Class::Form(_) => ClassId::Form,
			Class::Advisor(_) => ClassId::Advisor,
			Class::CultureAdvisor(_) => ClassId::CultureAdvisor,
			Class::DomesticAdvisor(_) => ClassId::DomesticAdvisor,
			Class::ForeignAdvisor(_) => ClassId::ForeignAdvisor,
			Class::MilitaryAdvisor(_) => ClassId::MilitaryAdvisor,
			Class::ScienceAdvisor(_) => ClassId::ScienceAdvisor,
			Class::TechTree(_) => ClassId::TechTree,
			Class::TradeAdvisor(_) => ClassId::TradeAdvisor,
			Class::AdvisorsForm(_) => ClassId::AdvisorsForm,
			Class::AerialView(_) => ClassId::AerialView,
			Class::AudioPreferences(_) => ClassId::AudioPreferences,
			Class::CampaignScreen(_) => ClassId::CampaignScreen,
			Class::CheckBox(_) => ClassId::CheckBox,
			Class::ChoiceGrid(_) => ClassId::ChoiceGrid,
			Class::CityForm(_) => ClassId::CityForm,
			Class::Civilopedia(_) => ClassId::Civilopedia,
			Class::ContextMenu(_) => ClassId::ContextMenu,
			Class::RightClickMenu(_) => ClassId::RightClickMenu,
			Class::Control(_) => ClassId::Control,
			Class::Button(_) => ClassId::Button,
			Class::CityProductionButton(_) => ClassId::CityProductionButton,
			Class::CommandButton(_) => ClassId::CommandButton,
			Class::Credits(_) => ClassId::Credits,
			Class::DebugWindow(_) => ClassId::DebugWindow,
			Class::Demographics(_) => ClassId::Demographics,
			Class::DiplomacyForm(_) => ClassId::DiplomacyForm,
			Class::EraSplash(_) => ClassId::EraSplash,
			Class::EspionageState(_) => ClassId::EspionageState,
			Class::FileWindow(_) => ClassId::FileWindow,
			Class::GamespyConnecting(_) => ClassId::GamespyConnecting,
			Class::GamespyStaging(_) => ClassId::GamespyStaging,
			Class::Governor(_) => ClassId::Governor,
			Class::HallOfFame(_) => ClassId::HallOfFame,
			Class::ListBox(_) => ClassId::ListBox,
			Class::DropList(_) => ClassId::DropList,
			Class::PopupChoices(_) => ClassId::PopupChoices,
			Class::TaggedListBox(_) => ClassId::TaggedListBox,
			Class::CityList(_) => ClassId::CityList,
			Class::ImprovementsList(_) => ClassId::ImprovementsList,
			Class::ProductionList(_) => ClassId::ProductionList,
			Class::MainGui(_) => ClassId::MainGui,
			Class::MainScreen(_) => ClassId::MainScreen,
			Class::MpFilters(_) => ClassId::MpFilters,
			Class::MpJoining(_) => ClassId::MpJoining,
			Class::MpLobby(_) => ClassId::MpLobby,
			Class::MpSession(_) => ClassId::MpSession,
			Class::MpWaiting(_) => ClassId::MpWaiting,
			Class::PalaceView(_) => ClassId::PalaceView,
			Class::PickerField(_) => ClassId::PickerField,
			Class::PlayerSetup(_) => ClassId::PlayerSetup,
			Class::Popup(_) => ClassId::Popup,
			Class::GamePopup(_) => ClassId::GamePopup,
			Class::GameMenu(_) => ClassId::GameMenu,
			Class::HistoryBook(_) => ClassId::HistoryBook,
			Class::MpWaitingPopup(_) => ClassId::MpWaitingPopup,
			Class::NoticePopup(_) => ClassId::NoticePopup,
			Class::TutorialPopup(_) => ClassId::TutorialPopup,
			Class::PickerPopup(_) => ClassId::PickerPopup,
			Class::ProgressWindow(_) => ClassId::ProgressWindow,
			Class::RadioList(_) => ClassId::RadioList,
			Class::RankView(_) => ClassId::RankView,
			Class::RemasterSettingsDialog(_) => ClassId::RemasterSettingsDialog,
			Class::ReplayScreen(_) => ClassId::ReplayScreen,
			Class::ScenarioScreen(_) => ClassId::ScenarioScreen,
			Class::ScrollBar(_) => ClassId::ScrollBar,
			Class::Spaceship(_) => ClassId::Spaceship,
			Class::TextField(_) => ClassId::TextField,
			Class::TextFieldGroup(_) => ClassId::TextFieldGroup,
			Class::TileInfo(_) => ClassId::TileInfo,
			Class::UnusedForm(_) => ClassId::UnusedForm,
			Class::VictoryScreen(_) => ClassId::VictoryScreen,
			Class::VictoryStatus(_) => ClassId::VictoryStatus,
			Class::WonderSplash(_) => ClassId::WonderSplash,
			Class::WondersScreen(_) => ClassId::WondersScreen,
			Class::WorldSetup(_) => ClassId::WorldSetup,
		}
	}

	/// The engine objects held by value in the data, taken out of the engine's arenas.
	pub fn dropped(&self, es: &mut EngineState) {
		match self {
			Class::Window => {}
			Class::Form(part) => part.dropped(es),
			Class::Advisor(part) => part.dropped(es),
			Class::CultureAdvisor(part) => part.dropped(es),
			Class::DomesticAdvisor(part) => part.dropped(es),
			Class::ForeignAdvisor(part) => part.dropped(es),
			Class::MilitaryAdvisor(part) => part.dropped(es),
			Class::ScienceAdvisor(part) => part.dropped(es),
			Class::TechTree(part) => part.dropped(es),
			Class::TradeAdvisor(part) => part.dropped(es),
			Class::AdvisorsForm(part) => part.dropped(es),
			Class::AerialView(part) => part.dropped(es),
			Class::AudioPreferences(part) => part.dropped(es),
			Class::CampaignScreen(part) => part.dropped(es),
			Class::CheckBox(part) => part.dropped(es),
			Class::ChoiceGrid(part) => part.dropped(es),
			Class::CityForm(part) => part.dropped(es),
			Class::Civilopedia(part) => part.dropped(es),
			Class::ContextMenu(part) => part.dropped(es),
			Class::RightClickMenu(part) => part.dropped(es),
			Class::Control(part) => part.dropped(es),
			Class::Button(part) => part.dropped(es),
			Class::CityProductionButton(part) => part.dropped(es),
			Class::CommandButton(part) => part.dropped(es),
			Class::Credits(part) => part.dropped(es),
			Class::DebugWindow(part) => part.dropped(es),
			Class::Demographics(part) => part.dropped(es),
			Class::DiplomacyForm(part) => part.dropped(es),
			Class::EraSplash(part) => part.dropped(es),
			Class::EspionageState(part) => part.dropped(es),
			Class::FileWindow(part) => part.dropped(es),
			Class::GamespyConnecting(part) => part.dropped(es),
			Class::GamespyStaging(part) => part.dropped(es),
			Class::Governor(part) => part.dropped(es),
			Class::HallOfFame(part) => part.dropped(es),
			Class::ListBox(part) => part.dropped(es),
			Class::DropList(part) => part.dropped(es),
			Class::PopupChoices(part) => part.dropped(es),
			Class::TaggedListBox(part) => part.dropped(es),
			Class::CityList(part) => part.dropped(es),
			Class::ImprovementsList(part) => part.dropped(es),
			Class::ProductionList(part) => part.dropped(es),
			Class::MainGui(part) => part.dropped(es),
			Class::MainScreen(part) => part.dropped(es),
			Class::MpFilters(part) => part.dropped(es),
			Class::MpJoining(part) => part.dropped(es),
			Class::MpLobby(part) => part.dropped(es),
			Class::MpSession(part) => part.dropped(es),
			Class::MpWaiting(part) => part.dropped(es),
			Class::PalaceView(part) => part.dropped(es),
			Class::PickerField(part) => part.dropped(es),
			Class::PlayerSetup(part) => part.dropped(es),
			Class::Popup(part) => part.dropped(es),
			Class::GamePopup(part) => part.dropped(es),
			Class::GameMenu(part) => part.dropped(es),
			Class::HistoryBook(part) => part.dropped(es),
			Class::MpWaitingPopup(part) => part.dropped(es),
			Class::NoticePopup(part) => part.dropped(es),
			Class::TutorialPopup(part) => part.dropped(es),
			Class::PickerPopup(part) => part.dropped(es),
			Class::ProgressWindow(part) => part.dropped(es),
			Class::RadioList(part) => part.dropped(es),
			Class::RankView(part) => part.dropped(es),
			Class::RemasterSettingsDialog(part) => part.dropped(es),
			Class::ReplayScreen(part) => part.dropped(es),
			Class::ScenarioScreen(part) => part.dropped(es),
			Class::ScrollBar(part) => part.dropped(es),
			Class::Spaceship(part) => part.dropped(es),
			Class::TextField(part) => part.dropped(es),
			Class::TextFieldGroup(part) => part.dropped(es),
			Class::TileInfo(part) => part.dropped(es),
			Class::UnusedForm(part) => part.dropped(es),
			Class::VictoryScreen(part) => part.dropped(es),
			Class::VictoryStatus(part) => part.dropped(es),
			Class::WonderSplash(part) => part.dropped(es),
			Class::WondersScreen(part) => part.dropped(es),
			Class::WorldSetup(part) => part.dropped(es),
		}
	}

	/// The windows held by value in this one's data, which end with it.
	pub fn embedded(&self, out: &mut Vec<WindowId>) {
		match self {
			Class::Window => {}
			Class::Form(part) => part.embedded(out),
			Class::Advisor(part) => part.embedded(out),
			Class::CultureAdvisor(part) => part.embedded(out),
			Class::DomesticAdvisor(part) => part.embedded(out),
			Class::ForeignAdvisor(part) => part.embedded(out),
			Class::MilitaryAdvisor(part) => part.embedded(out),
			Class::ScienceAdvisor(part) => part.embedded(out),
			Class::TechTree(part) => part.embedded(out),
			Class::TradeAdvisor(part) => part.embedded(out),
			Class::AdvisorsForm(part) => part.embedded(out),
			Class::AerialView(part) => part.embedded(out),
			Class::AudioPreferences(part) => part.embedded(out),
			Class::CampaignScreen(part) => part.embedded(out),
			Class::CheckBox(part) => part.embedded(out),
			Class::ChoiceGrid(part) => part.embedded(out),
			Class::CityForm(part) => part.embedded(out),
			Class::Civilopedia(part) => part.embedded(out),
			Class::ContextMenu(part) => part.embedded(out),
			Class::RightClickMenu(part) => part.embedded(out),
			Class::Control(part) => part.embedded(out),
			Class::Button(part) => part.embedded(out),
			Class::CityProductionButton(part) => part.embedded(out),
			Class::CommandButton(part) => part.embedded(out),
			Class::Credits(part) => part.embedded(out),
			Class::DebugWindow(part) => part.embedded(out),
			Class::Demographics(part) => part.embedded(out),
			Class::DiplomacyForm(part) => part.embedded(out),
			Class::EraSplash(part) => part.embedded(out),
			Class::EspionageState(part) => part.embedded(out),
			Class::FileWindow(part) => part.embedded(out),
			Class::GamespyConnecting(part) => part.embedded(out),
			Class::GamespyStaging(part) => part.embedded(out),
			Class::Governor(part) => part.embedded(out),
			Class::HallOfFame(part) => part.embedded(out),
			Class::ListBox(part) => part.embedded(out),
			Class::DropList(part) => part.embedded(out),
			Class::PopupChoices(part) => part.embedded(out),
			Class::TaggedListBox(part) => part.embedded(out),
			Class::CityList(part) => part.embedded(out),
			Class::ImprovementsList(part) => part.embedded(out),
			Class::ProductionList(part) => part.embedded(out),
			Class::MainGui(part) => part.embedded(out),
			Class::MainScreen(part) => part.embedded(out),
			Class::MpFilters(part) => part.embedded(out),
			Class::MpJoining(part) => part.embedded(out),
			Class::MpLobby(part) => part.embedded(out),
			Class::MpSession(part) => part.embedded(out),
			Class::MpWaiting(part) => part.embedded(out),
			Class::PalaceView(part) => part.embedded(out),
			Class::PickerField(part) => part.embedded(out),
			Class::PlayerSetup(part) => part.embedded(out),
			Class::Popup(part) => part.embedded(out),
			Class::GamePopup(part) => part.embedded(out),
			Class::GameMenu(part) => part.embedded(out),
			Class::HistoryBook(part) => part.embedded(out),
			Class::MpWaitingPopup(part) => part.embedded(out),
			Class::NoticePopup(part) => part.embedded(out),
			Class::TutorialPopup(part) => part.embedded(out),
			Class::PickerPopup(part) => part.embedded(out),
			Class::ProgressWindow(part) => part.embedded(out),
			Class::RadioList(part) => part.embedded(out),
			Class::RankView(part) => part.embedded(out),
			Class::RemasterSettingsDialog(part) => part.embedded(out),
			Class::ReplayScreen(part) => part.embedded(out),
			Class::ScenarioScreen(part) => part.embedded(out),
			Class::ScrollBar(part) => part.embedded(out),
			Class::Spaceship(part) => part.embedded(out),
			Class::TextField(part) => part.embedded(out),
			Class::TextFieldGroup(part) => part.embedded(out),
			Class::TileInfo(part) => part.embedded(out),
			Class::UnusedForm(part) => part.embedded(out),
			Class::VictoryScreen(part) => part.embedded(out),
			Class::VictoryStatus(part) => part.embedded(out),
			Class::WonderSplash(part) => part.embedded(out),
			Class::WondersScreen(part) => part.embedded(out),
			Class::WorldSetup(part) => part.embedded(out),
		}
	}
}

impl Part for Form {
	fn of(class: &Class) -> Option<&Self> {
		match class {
			Class::Form(part) => Some(&**part),
			Class::Advisor(part) => Some(&part.form),
			Class::CultureAdvisor(part) => Some(&part.advisor.form),
			Class::DomesticAdvisor(part) => Some(&part.advisor.form),
			Class::ForeignAdvisor(part) => Some(&part.advisor.form),
			Class::MilitaryAdvisor(part) => Some(&part.advisor.form),
			Class::ScienceAdvisor(part) => Some(&part.advisor.form),
			Class::TechTree(part) => Some(&part.advisor.form),
			Class::TradeAdvisor(part) => Some(&part.advisor.form),
			Class::AdvisorsForm(part) => Some(&part.form),
			Class::AerialView(part) => Some(&part.form),
			Class::AudioPreferences(part) => Some(&part.form),
			Class::CampaignScreen(part) => Some(&part.form),
			Class::CheckBox(part) => Some(&part.form),
			Class::ChoiceGrid(part) => Some(&part.form),
			Class::CityForm(part) => Some(&part.form),
			Class::Civilopedia(part) => Some(&part.form),
			Class::ContextMenu(part) => Some(&part.form),
			Class::RightClickMenu(part) => Some(&part.context_menu.form),
			Class::Control(part) => Some(&part.form),
			Class::Button(part) => Some(&part.control.form),
			Class::CityProductionButton(part) => Some(&part.button.control.form),
			Class::CommandButton(part) => Some(&part.button.control.form),
			Class::Credits(part) => Some(&part.form),
			Class::DebugWindow(part) => Some(&part.form),
			Class::Demographics(part) => Some(&part.form),
			Class::DiplomacyForm(part) => Some(&part.form),
			Class::EraSplash(part) => Some(&part.form),
			Class::EspionageState(part) => Some(&part.form),
			Class::FileWindow(part) => Some(&part.form),
			Class::GamespyConnecting(part) => Some(&part.form),
			Class::GamespyStaging(part) => Some(&part.form),
			Class::Governor(part) => Some(&part.form),
			Class::HallOfFame(part) => Some(&part.form),
			Class::ListBox(part) => Some(&part.form),
			Class::DropList(part) => Some(&part.list_box.form),
			Class::PopupChoices(part) => Some(&part.list_box.form),
			Class::TaggedListBox(part) => Some(&part.list_box.form),
			Class::CityList(part) => Some(&part.tagged_list_box.list_box.form),
			Class::ImprovementsList(part) => Some(&part.city_list.tagged_list_box.list_box.form),
			Class::ProductionList(part) => Some(&part.city_list.tagged_list_box.list_box.form),
			Class::MainGui(part) => Some(&part.form),
			Class::MainScreen(part) => Some(&part.form),
			Class::MpFilters(part) => Some(&part.form),
			Class::MpJoining(part) => Some(&part.form),
			Class::MpLobby(part) => Some(&part.form),
			Class::MpSession(part) => Some(&part.form),
			Class::MpWaiting(part) => Some(&part.form),
			Class::PalaceView(part) => Some(&part.form),
			Class::PickerField(part) => Some(&part.form),
			Class::PlayerSetup(part) => Some(&part.form),
			Class::Popup(part) => Some(&part.form),
			Class::GamePopup(part) => Some(&part.popup.form),
			Class::GameMenu(part) => Some(&part.game_popup.popup.form),
			Class::HistoryBook(part) => Some(&part.game_popup.popup.form),
			Class::MpWaitingPopup(part) => Some(&part.game_popup.popup.form),
			Class::NoticePopup(part) => Some(&part.game_popup.popup.form),
			Class::TutorialPopup(part) => Some(&part.game_popup.popup.form),
			Class::PickerPopup(part) => Some(&part.popup.form),
			Class::ProgressWindow(part) => Some(&part.form),
			Class::RadioList(part) => Some(&part.form),
			Class::RankView(part) => Some(&part.form),
			Class::RemasterSettingsDialog(part) => Some(&part.form),
			Class::ReplayScreen(part) => Some(&part.form),
			Class::ScenarioScreen(part) => Some(&part.form),
			Class::ScrollBar(part) => Some(&part.form),
			Class::Spaceship(part) => Some(&part.form),
			Class::TextField(part) => Some(&part.form),
			Class::TextFieldGroup(part) => Some(&part.form),
			Class::TileInfo(part) => Some(&part.form),
			Class::UnusedForm(part) => Some(&part.form),
			Class::VictoryScreen(part) => Some(&part.form),
			Class::VictoryStatus(part) => Some(&part.form),
			Class::WonderSplash(part) => Some(&part.form),
			Class::WondersScreen(part) => Some(&part.form),
			Class::WorldSetup(part) => Some(&part.form),
			_ => None,
		}
	}
	fn of_mut(class: &mut Class) -> Option<&mut Self> {
		match class {
			Class::Form(part) => Some(&mut **part),
			Class::Advisor(part) => Some(&mut part.form),
			Class::CultureAdvisor(part) => Some(&mut part.advisor.form),
			Class::DomesticAdvisor(part) => Some(&mut part.advisor.form),
			Class::ForeignAdvisor(part) => Some(&mut part.advisor.form),
			Class::MilitaryAdvisor(part) => Some(&mut part.advisor.form),
			Class::ScienceAdvisor(part) => Some(&mut part.advisor.form),
			Class::TechTree(part) => Some(&mut part.advisor.form),
			Class::TradeAdvisor(part) => Some(&mut part.advisor.form),
			Class::AdvisorsForm(part) => Some(&mut part.form),
			Class::AerialView(part) => Some(&mut part.form),
			Class::AudioPreferences(part) => Some(&mut part.form),
			Class::CampaignScreen(part) => Some(&mut part.form),
			Class::CheckBox(part) => Some(&mut part.form),
			Class::ChoiceGrid(part) => Some(&mut part.form),
			Class::CityForm(part) => Some(&mut part.form),
			Class::Civilopedia(part) => Some(&mut part.form),
			Class::ContextMenu(part) => Some(&mut part.form),
			Class::RightClickMenu(part) => Some(&mut part.context_menu.form),
			Class::Control(part) => Some(&mut part.form),
			Class::Button(part) => Some(&mut part.control.form),
			Class::CityProductionButton(part) => Some(&mut part.button.control.form),
			Class::CommandButton(part) => Some(&mut part.button.control.form),
			Class::Credits(part) => Some(&mut part.form),
			Class::DebugWindow(part) => Some(&mut part.form),
			Class::Demographics(part) => Some(&mut part.form),
			Class::DiplomacyForm(part) => Some(&mut part.form),
			Class::EraSplash(part) => Some(&mut part.form),
			Class::EspionageState(part) => Some(&mut part.form),
			Class::FileWindow(part) => Some(&mut part.form),
			Class::GamespyConnecting(part) => Some(&mut part.form),
			Class::GamespyStaging(part) => Some(&mut part.form),
			Class::Governor(part) => Some(&mut part.form),
			Class::HallOfFame(part) => Some(&mut part.form),
			Class::ListBox(part) => Some(&mut part.form),
			Class::DropList(part) => Some(&mut part.list_box.form),
			Class::PopupChoices(part) => Some(&mut part.list_box.form),
			Class::TaggedListBox(part) => Some(&mut part.list_box.form),
			Class::CityList(part) => Some(&mut part.tagged_list_box.list_box.form),
			Class::ImprovementsList(part) => {
				Some(&mut part.city_list.tagged_list_box.list_box.form)
			}
			Class::ProductionList(part) => Some(&mut part.city_list.tagged_list_box.list_box.form),
			Class::MainGui(part) => Some(&mut part.form),
			Class::MainScreen(part) => Some(&mut part.form),
			Class::MpFilters(part) => Some(&mut part.form),
			Class::MpJoining(part) => Some(&mut part.form),
			Class::MpLobby(part) => Some(&mut part.form),
			Class::MpSession(part) => Some(&mut part.form),
			Class::MpWaiting(part) => Some(&mut part.form),
			Class::PalaceView(part) => Some(&mut part.form),
			Class::PickerField(part) => Some(&mut part.form),
			Class::PlayerSetup(part) => Some(&mut part.form),
			Class::Popup(part) => Some(&mut part.form),
			Class::GamePopup(part) => Some(&mut part.popup.form),
			Class::GameMenu(part) => Some(&mut part.game_popup.popup.form),
			Class::HistoryBook(part) => Some(&mut part.game_popup.popup.form),
			Class::MpWaitingPopup(part) => Some(&mut part.game_popup.popup.form),
			Class::NoticePopup(part) => Some(&mut part.game_popup.popup.form),
			Class::TutorialPopup(part) => Some(&mut part.game_popup.popup.form),
			Class::PickerPopup(part) => Some(&mut part.popup.form),
			Class::ProgressWindow(part) => Some(&mut part.form),
			Class::RadioList(part) => Some(&mut part.form),
			Class::RankView(part) => Some(&mut part.form),
			Class::RemasterSettingsDialog(part) => Some(&mut part.form),
			Class::ReplayScreen(part) => Some(&mut part.form),
			Class::ScenarioScreen(part) => Some(&mut part.form),
			Class::ScrollBar(part) => Some(&mut part.form),
			Class::Spaceship(part) => Some(&mut part.form),
			Class::TextField(part) => Some(&mut part.form),
			Class::TextFieldGroup(part) => Some(&mut part.form),
			Class::TileInfo(part) => Some(&mut part.form),
			Class::UnusedForm(part) => Some(&mut part.form),
			Class::VictoryScreen(part) => Some(&mut part.form),
			Class::VictoryStatus(part) => Some(&mut part.form),
			Class::WonderSplash(part) => Some(&mut part.form),
			Class::WondersScreen(part) => Some(&mut part.form),
			Class::WorldSetup(part) => Some(&mut part.form),
			_ => None,
		}
	}
	fn boxed(self) -> Class {
		Class::Form(Box::new(self))
	}
}

impl Part for Advisor {
	fn of(class: &Class) -> Option<&Self> {
		match class {
			Class::Advisor(part) => Some(&**part),
			Class::CultureAdvisor(part) => Some(&part.advisor),
			Class::DomesticAdvisor(part) => Some(&part.advisor),
			Class::ForeignAdvisor(part) => Some(&part.advisor),
			Class::MilitaryAdvisor(part) => Some(&part.advisor),
			Class::ScienceAdvisor(part) => Some(&part.advisor),
			Class::TechTree(part) => Some(&part.advisor),
			Class::TradeAdvisor(part) => Some(&part.advisor),
			_ => None,
		}
	}
	fn of_mut(class: &mut Class) -> Option<&mut Self> {
		match class {
			Class::Advisor(part) => Some(&mut **part),
			Class::CultureAdvisor(part) => Some(&mut part.advisor),
			Class::DomesticAdvisor(part) => Some(&mut part.advisor),
			Class::ForeignAdvisor(part) => Some(&mut part.advisor),
			Class::MilitaryAdvisor(part) => Some(&mut part.advisor),
			Class::ScienceAdvisor(part) => Some(&mut part.advisor),
			Class::TechTree(part) => Some(&mut part.advisor),
			Class::TradeAdvisor(part) => Some(&mut part.advisor),
			_ => None,
		}
	}
	fn boxed(self) -> Class {
		Class::Advisor(Box::new(self))
	}
}

impl Part for CultureAdvisor {
	fn of(class: &Class) -> Option<&Self> {
		match class {
			Class::CultureAdvisor(part) => Some(&**part),
			_ => None,
		}
	}
	fn of_mut(class: &mut Class) -> Option<&mut Self> {
		match class {
			Class::CultureAdvisor(part) => Some(&mut **part),
			_ => None,
		}
	}
	fn boxed(self) -> Class {
		Class::CultureAdvisor(Box::new(self))
	}
}

impl Part for DomesticAdvisor {
	fn of(class: &Class) -> Option<&Self> {
		match class {
			Class::DomesticAdvisor(part) => Some(&**part),
			_ => None,
		}
	}
	fn of_mut(class: &mut Class) -> Option<&mut Self> {
		match class {
			Class::DomesticAdvisor(part) => Some(&mut **part),
			_ => None,
		}
	}
	fn boxed(self) -> Class {
		Class::DomesticAdvisor(Box::new(self))
	}
}

impl Part for ForeignAdvisor {
	fn of(class: &Class) -> Option<&Self> {
		match class {
			Class::ForeignAdvisor(part) => Some(&**part),
			_ => None,
		}
	}
	fn of_mut(class: &mut Class) -> Option<&mut Self> {
		match class {
			Class::ForeignAdvisor(part) => Some(&mut **part),
			_ => None,
		}
	}
	fn boxed(self) -> Class {
		Class::ForeignAdvisor(Box::new(self))
	}
}

impl Part for MilitaryAdvisor {
	fn of(class: &Class) -> Option<&Self> {
		match class {
			Class::MilitaryAdvisor(part) => Some(&**part),
			_ => None,
		}
	}
	fn of_mut(class: &mut Class) -> Option<&mut Self> {
		match class {
			Class::MilitaryAdvisor(part) => Some(&mut **part),
			_ => None,
		}
	}
	fn boxed(self) -> Class {
		Class::MilitaryAdvisor(Box::new(self))
	}
}

impl Part for ScienceAdvisor {
	fn of(class: &Class) -> Option<&Self> {
		match class {
			Class::ScienceAdvisor(part) => Some(&**part),
			_ => None,
		}
	}
	fn of_mut(class: &mut Class) -> Option<&mut Self> {
		match class {
			Class::ScienceAdvisor(part) => Some(&mut **part),
			_ => None,
		}
	}
	fn boxed(self) -> Class {
		Class::ScienceAdvisor(Box::new(self))
	}
}

impl Part for TechTree {
	fn of(class: &Class) -> Option<&Self> {
		match class {
			Class::TechTree(part) => Some(&**part),
			_ => None,
		}
	}
	fn of_mut(class: &mut Class) -> Option<&mut Self> {
		match class {
			Class::TechTree(part) => Some(&mut **part),
			_ => None,
		}
	}
	fn boxed(self) -> Class {
		Class::TechTree(Box::new(self))
	}
}

impl Part for TradeAdvisor {
	fn of(class: &Class) -> Option<&Self> {
		match class {
			Class::TradeAdvisor(part) => Some(&**part),
			_ => None,
		}
	}
	fn of_mut(class: &mut Class) -> Option<&mut Self> {
		match class {
			Class::TradeAdvisor(part) => Some(&mut **part),
			_ => None,
		}
	}
	fn boxed(self) -> Class {
		Class::TradeAdvisor(Box::new(self))
	}
}

impl Part for AdvisorsForm {
	fn of(class: &Class) -> Option<&Self> {
		match class {
			Class::AdvisorsForm(part) => Some(&**part),
			_ => None,
		}
	}
	fn of_mut(class: &mut Class) -> Option<&mut Self> {
		match class {
			Class::AdvisorsForm(part) => Some(&mut **part),
			_ => None,
		}
	}
	fn boxed(self) -> Class {
		Class::AdvisorsForm(Box::new(self))
	}
}

impl Part for AerialView {
	fn of(class: &Class) -> Option<&Self> {
		match class {
			Class::AerialView(part) => Some(&**part),
			_ => None,
		}
	}
	fn of_mut(class: &mut Class) -> Option<&mut Self> {
		match class {
			Class::AerialView(part) => Some(&mut **part),
			_ => None,
		}
	}
	fn boxed(self) -> Class {
		Class::AerialView(Box::new(self))
	}
}

impl Part for AudioPreferences {
	fn of(class: &Class) -> Option<&Self> {
		match class {
			Class::AudioPreferences(part) => Some(&**part),
			_ => None,
		}
	}
	fn of_mut(class: &mut Class) -> Option<&mut Self> {
		match class {
			Class::AudioPreferences(part) => Some(&mut **part),
			_ => None,
		}
	}
	fn boxed(self) -> Class {
		Class::AudioPreferences(Box::new(self))
	}
}

impl Part for CampaignScreen {
	fn of(class: &Class) -> Option<&Self> {
		match class {
			Class::CampaignScreen(part) => Some(&**part),
			_ => None,
		}
	}
	fn of_mut(class: &mut Class) -> Option<&mut Self> {
		match class {
			Class::CampaignScreen(part) => Some(&mut **part),
			_ => None,
		}
	}
	fn boxed(self) -> Class {
		Class::CampaignScreen(Box::new(self))
	}
}

impl Part for CheckBox {
	fn of(class: &Class) -> Option<&Self> {
		match class {
			Class::CheckBox(part) => Some(&**part),
			_ => None,
		}
	}
	fn of_mut(class: &mut Class) -> Option<&mut Self> {
		match class {
			Class::CheckBox(part) => Some(&mut **part),
			_ => None,
		}
	}
	fn boxed(self) -> Class {
		Class::CheckBox(Box::new(self))
	}
}

impl Part for ChoiceGrid {
	fn of(class: &Class) -> Option<&Self> {
		match class {
			Class::ChoiceGrid(part) => Some(&**part),
			_ => None,
		}
	}
	fn of_mut(class: &mut Class) -> Option<&mut Self> {
		match class {
			Class::ChoiceGrid(part) => Some(&mut **part),
			_ => None,
		}
	}
	fn boxed(self) -> Class {
		Class::ChoiceGrid(Box::new(self))
	}
}

impl Part for CityForm {
	fn of(class: &Class) -> Option<&Self> {
		match class {
			Class::CityForm(part) => Some(&**part),
			_ => None,
		}
	}
	fn of_mut(class: &mut Class) -> Option<&mut Self> {
		match class {
			Class::CityForm(part) => Some(&mut **part),
			_ => None,
		}
	}
	fn boxed(self) -> Class {
		Class::CityForm(Box::new(self))
	}
}

impl Part for Civilopedia {
	fn of(class: &Class) -> Option<&Self> {
		match class {
			Class::Civilopedia(part) => Some(&**part),
			_ => None,
		}
	}
	fn of_mut(class: &mut Class) -> Option<&mut Self> {
		match class {
			Class::Civilopedia(part) => Some(&mut **part),
			_ => None,
		}
	}
	fn boxed(self) -> Class {
		Class::Civilopedia(Box::new(self))
	}
}

impl Part for ContextMenu {
	fn of(class: &Class) -> Option<&Self> {
		match class {
			Class::ContextMenu(part) => Some(&**part),
			Class::RightClickMenu(part) => Some(&part.context_menu),
			_ => None,
		}
	}
	fn of_mut(class: &mut Class) -> Option<&mut Self> {
		match class {
			Class::ContextMenu(part) => Some(&mut **part),
			Class::RightClickMenu(part) => Some(&mut part.context_menu),
			_ => None,
		}
	}
	fn boxed(self) -> Class {
		Class::ContextMenu(Box::new(self))
	}
}

impl Part for RightClickMenu {
	fn of(class: &Class) -> Option<&Self> {
		match class {
			Class::RightClickMenu(part) => Some(&**part),
			_ => None,
		}
	}
	fn of_mut(class: &mut Class) -> Option<&mut Self> {
		match class {
			Class::RightClickMenu(part) => Some(&mut **part),
			_ => None,
		}
	}
	fn boxed(self) -> Class {
		Class::RightClickMenu(Box::new(self))
	}
}

impl Part for Control {
	fn of(class: &Class) -> Option<&Self> {
		match class {
			Class::Control(part) => Some(&**part),
			Class::Button(part) => Some(&part.control),
			Class::CityProductionButton(part) => Some(&part.button.control),
			Class::CommandButton(part) => Some(&part.button.control),
			_ => None,
		}
	}
	fn of_mut(class: &mut Class) -> Option<&mut Self> {
		match class {
			Class::Control(part) => Some(&mut **part),
			Class::Button(part) => Some(&mut part.control),
			Class::CityProductionButton(part) => Some(&mut part.button.control),
			Class::CommandButton(part) => Some(&mut part.button.control),
			_ => None,
		}
	}
	fn boxed(self) -> Class {
		Class::Control(Box::new(self))
	}
}

impl Part for Button {
	fn of(class: &Class) -> Option<&Self> {
		match class {
			Class::Button(part) => Some(&**part),
			Class::CityProductionButton(part) => Some(&part.button),
			Class::CommandButton(part) => Some(&part.button),
			_ => None,
		}
	}
	fn of_mut(class: &mut Class) -> Option<&mut Self> {
		match class {
			Class::Button(part) => Some(&mut **part),
			Class::CityProductionButton(part) => Some(&mut part.button),
			Class::CommandButton(part) => Some(&mut part.button),
			_ => None,
		}
	}
	fn boxed(self) -> Class {
		Class::Button(Box::new(self))
	}
}

impl Part for CityProductionButton {
	fn of(class: &Class) -> Option<&Self> {
		match class {
			Class::CityProductionButton(part) => Some(&**part),
			_ => None,
		}
	}
	fn of_mut(class: &mut Class) -> Option<&mut Self> {
		match class {
			Class::CityProductionButton(part) => Some(&mut **part),
			_ => None,
		}
	}
	fn boxed(self) -> Class {
		Class::CityProductionButton(Box::new(self))
	}
}

impl Part for CommandButton {
	fn of(class: &Class) -> Option<&Self> {
		match class {
			Class::CommandButton(part) => Some(&**part),
			_ => None,
		}
	}
	fn of_mut(class: &mut Class) -> Option<&mut Self> {
		match class {
			Class::CommandButton(part) => Some(&mut **part),
			_ => None,
		}
	}
	fn boxed(self) -> Class {
		Class::CommandButton(Box::new(self))
	}
}

impl Part for Credits {
	fn of(class: &Class) -> Option<&Self> {
		match class {
			Class::Credits(part) => Some(&**part),
			_ => None,
		}
	}
	fn of_mut(class: &mut Class) -> Option<&mut Self> {
		match class {
			Class::Credits(part) => Some(&mut **part),
			_ => None,
		}
	}
	fn boxed(self) -> Class {
		Class::Credits(Box::new(self))
	}
}

impl Part for DebugWindow {
	fn of(class: &Class) -> Option<&Self> {
		match class {
			Class::DebugWindow(part) => Some(&**part),
			_ => None,
		}
	}
	fn of_mut(class: &mut Class) -> Option<&mut Self> {
		match class {
			Class::DebugWindow(part) => Some(&mut **part),
			_ => None,
		}
	}
	fn boxed(self) -> Class {
		Class::DebugWindow(Box::new(self))
	}
}

impl Part for Demographics {
	fn of(class: &Class) -> Option<&Self> {
		match class {
			Class::Demographics(part) => Some(&**part),
			_ => None,
		}
	}
	fn of_mut(class: &mut Class) -> Option<&mut Self> {
		match class {
			Class::Demographics(part) => Some(&mut **part),
			_ => None,
		}
	}
	fn boxed(self) -> Class {
		Class::Demographics(Box::new(self))
	}
}

impl Part for DiplomacyForm {
	fn of(class: &Class) -> Option<&Self> {
		match class {
			Class::DiplomacyForm(part) => Some(&**part),
			_ => None,
		}
	}
	fn of_mut(class: &mut Class) -> Option<&mut Self> {
		match class {
			Class::DiplomacyForm(part) => Some(&mut **part),
			_ => None,
		}
	}
	fn boxed(self) -> Class {
		Class::DiplomacyForm(Box::new(self))
	}
}

impl Part for EraSplash {
	fn of(class: &Class) -> Option<&Self> {
		match class {
			Class::EraSplash(part) => Some(&**part),
			_ => None,
		}
	}
	fn of_mut(class: &mut Class) -> Option<&mut Self> {
		match class {
			Class::EraSplash(part) => Some(&mut **part),
			_ => None,
		}
	}
	fn boxed(self) -> Class {
		Class::EraSplash(Box::new(self))
	}
}

impl Part for EspionageState {
	fn of(class: &Class) -> Option<&Self> {
		match class {
			Class::EspionageState(part) => Some(&**part),
			_ => None,
		}
	}
	fn of_mut(class: &mut Class) -> Option<&mut Self> {
		match class {
			Class::EspionageState(part) => Some(&mut **part),
			_ => None,
		}
	}
	fn boxed(self) -> Class {
		Class::EspionageState(Box::new(self))
	}
}

impl Part for FileWindow {
	fn of(class: &Class) -> Option<&Self> {
		match class {
			Class::FileWindow(part) => Some(&**part),
			_ => None,
		}
	}
	fn of_mut(class: &mut Class) -> Option<&mut Self> {
		match class {
			Class::FileWindow(part) => Some(&mut **part),
			_ => None,
		}
	}
	fn boxed(self) -> Class {
		Class::FileWindow(Box::new(self))
	}
}

impl Part for GamespyConnecting {
	fn of(class: &Class) -> Option<&Self> {
		match class {
			Class::GamespyConnecting(part) => Some(&**part),
			_ => None,
		}
	}
	fn of_mut(class: &mut Class) -> Option<&mut Self> {
		match class {
			Class::GamespyConnecting(part) => Some(&mut **part),
			_ => None,
		}
	}
	fn boxed(self) -> Class {
		Class::GamespyConnecting(Box::new(self))
	}
}

impl Part for GamespyStaging {
	fn of(class: &Class) -> Option<&Self> {
		match class {
			Class::GamespyStaging(part) => Some(&**part),
			_ => None,
		}
	}
	fn of_mut(class: &mut Class) -> Option<&mut Self> {
		match class {
			Class::GamespyStaging(part) => Some(&mut **part),
			_ => None,
		}
	}
	fn boxed(self) -> Class {
		Class::GamespyStaging(Box::new(self))
	}
}

impl Part for Governor {
	fn of(class: &Class) -> Option<&Self> {
		match class {
			Class::Governor(part) => Some(&**part),
			_ => None,
		}
	}
	fn of_mut(class: &mut Class) -> Option<&mut Self> {
		match class {
			Class::Governor(part) => Some(&mut **part),
			_ => None,
		}
	}
	fn boxed(self) -> Class {
		Class::Governor(Box::new(self))
	}
}

impl Part for HallOfFame {
	fn of(class: &Class) -> Option<&Self> {
		match class {
			Class::HallOfFame(part) => Some(&**part),
			_ => None,
		}
	}
	fn of_mut(class: &mut Class) -> Option<&mut Self> {
		match class {
			Class::HallOfFame(part) => Some(&mut **part),
			_ => None,
		}
	}
	fn boxed(self) -> Class {
		Class::HallOfFame(Box::new(self))
	}
}

impl Part for ListBox {
	fn of(class: &Class) -> Option<&Self> {
		match class {
			Class::ListBox(part) => Some(&**part),
			Class::DropList(part) => Some(&part.list_box),
			Class::PopupChoices(part) => Some(&part.list_box),
			Class::TaggedListBox(part) => Some(&part.list_box),
			Class::CityList(part) => Some(&part.tagged_list_box.list_box),
			Class::ImprovementsList(part) => Some(&part.city_list.tagged_list_box.list_box),
			Class::ProductionList(part) => Some(&part.city_list.tagged_list_box.list_box),
			_ => None,
		}
	}
	fn of_mut(class: &mut Class) -> Option<&mut Self> {
		match class {
			Class::ListBox(part) => Some(&mut **part),
			Class::DropList(part) => Some(&mut part.list_box),
			Class::PopupChoices(part) => Some(&mut part.list_box),
			Class::TaggedListBox(part) => Some(&mut part.list_box),
			Class::CityList(part) => Some(&mut part.tagged_list_box.list_box),
			Class::ImprovementsList(part) => Some(&mut part.city_list.tagged_list_box.list_box),
			Class::ProductionList(part) => Some(&mut part.city_list.tagged_list_box.list_box),
			_ => None,
		}
	}
	fn boxed(self) -> Class {
		Class::ListBox(Box::new(self))
	}
}

impl Part for DropList {
	fn of(class: &Class) -> Option<&Self> {
		match class {
			Class::DropList(part) => Some(&**part),
			_ => None,
		}
	}
	fn of_mut(class: &mut Class) -> Option<&mut Self> {
		match class {
			Class::DropList(part) => Some(&mut **part),
			_ => None,
		}
	}
	fn boxed(self) -> Class {
		Class::DropList(Box::new(self))
	}
}

impl Part for PopupChoices {
	fn of(class: &Class) -> Option<&Self> {
		match class {
			Class::PopupChoices(part) => Some(&**part),
			_ => None,
		}
	}
	fn of_mut(class: &mut Class) -> Option<&mut Self> {
		match class {
			Class::PopupChoices(part) => Some(&mut **part),
			_ => None,
		}
	}
	fn boxed(self) -> Class {
		Class::PopupChoices(Box::new(self))
	}
}

impl Part for TaggedListBox {
	fn of(class: &Class) -> Option<&Self> {
		match class {
			Class::TaggedListBox(part) => Some(&**part),
			Class::CityList(part) => Some(&part.tagged_list_box),
			Class::ImprovementsList(part) => Some(&part.city_list.tagged_list_box),
			Class::ProductionList(part) => Some(&part.city_list.tagged_list_box),
			_ => None,
		}
	}
	fn of_mut(class: &mut Class) -> Option<&mut Self> {
		match class {
			Class::TaggedListBox(part) => Some(&mut **part),
			Class::CityList(part) => Some(&mut part.tagged_list_box),
			Class::ImprovementsList(part) => Some(&mut part.city_list.tagged_list_box),
			Class::ProductionList(part) => Some(&mut part.city_list.tagged_list_box),
			_ => None,
		}
	}
	fn boxed(self) -> Class {
		Class::TaggedListBox(Box::new(self))
	}
}

impl Part for CityList {
	fn of(class: &Class) -> Option<&Self> {
		match class {
			Class::CityList(part) => Some(&**part),
			Class::ImprovementsList(part) => Some(&part.city_list),
			Class::ProductionList(part) => Some(&part.city_list),
			_ => None,
		}
	}
	fn of_mut(class: &mut Class) -> Option<&mut Self> {
		match class {
			Class::CityList(part) => Some(&mut **part),
			Class::ImprovementsList(part) => Some(&mut part.city_list),
			Class::ProductionList(part) => Some(&mut part.city_list),
			_ => None,
		}
	}
	fn boxed(self) -> Class {
		Class::CityList(Box::new(self))
	}
}

impl Part for ImprovementsList {
	fn of(class: &Class) -> Option<&Self> {
		match class {
			Class::ImprovementsList(part) => Some(&**part),
			_ => None,
		}
	}
	fn of_mut(class: &mut Class) -> Option<&mut Self> {
		match class {
			Class::ImprovementsList(part) => Some(&mut **part),
			_ => None,
		}
	}
	fn boxed(self) -> Class {
		Class::ImprovementsList(Box::new(self))
	}
}

impl Part for ProductionList {
	fn of(class: &Class) -> Option<&Self> {
		match class {
			Class::ProductionList(part) => Some(&**part),
			_ => None,
		}
	}
	fn of_mut(class: &mut Class) -> Option<&mut Self> {
		match class {
			Class::ProductionList(part) => Some(&mut **part),
			_ => None,
		}
	}
	fn boxed(self) -> Class {
		Class::ProductionList(Box::new(self))
	}
}

impl Part for MainGui {
	fn of(class: &Class) -> Option<&Self> {
		match class {
			Class::MainGui(part) => Some(&**part),
			_ => None,
		}
	}
	fn of_mut(class: &mut Class) -> Option<&mut Self> {
		match class {
			Class::MainGui(part) => Some(&mut **part),
			_ => None,
		}
	}
	fn boxed(self) -> Class {
		Class::MainGui(Box::new(self))
	}
}

impl Part for MainScreen {
	fn of(class: &Class) -> Option<&Self> {
		match class {
			Class::MainScreen(part) => Some(&**part),
			_ => None,
		}
	}
	fn of_mut(class: &mut Class) -> Option<&mut Self> {
		match class {
			Class::MainScreen(part) => Some(&mut **part),
			_ => None,
		}
	}
	fn boxed(self) -> Class {
		Class::MainScreen(Box::new(self))
	}
}

impl Part for MpFilters {
	fn of(class: &Class) -> Option<&Self> {
		match class {
			Class::MpFilters(part) => Some(&**part),
			_ => None,
		}
	}
	fn of_mut(class: &mut Class) -> Option<&mut Self> {
		match class {
			Class::MpFilters(part) => Some(&mut **part),
			_ => None,
		}
	}
	fn boxed(self) -> Class {
		Class::MpFilters(Box::new(self))
	}
}

impl Part for MpJoining {
	fn of(class: &Class) -> Option<&Self> {
		match class {
			Class::MpJoining(part) => Some(&**part),
			_ => None,
		}
	}
	fn of_mut(class: &mut Class) -> Option<&mut Self> {
		match class {
			Class::MpJoining(part) => Some(&mut **part),
			_ => None,
		}
	}
	fn boxed(self) -> Class {
		Class::MpJoining(Box::new(self))
	}
}

impl Part for MpLobby {
	fn of(class: &Class) -> Option<&Self> {
		match class {
			Class::MpLobby(part) => Some(&**part),
			_ => None,
		}
	}
	fn of_mut(class: &mut Class) -> Option<&mut Self> {
		match class {
			Class::MpLobby(part) => Some(&mut **part),
			_ => None,
		}
	}
	fn boxed(self) -> Class {
		Class::MpLobby(Box::new(self))
	}
}

impl Part for MpSession {
	fn of(class: &Class) -> Option<&Self> {
		match class {
			Class::MpSession(part) => Some(&**part),
			_ => None,
		}
	}
	fn of_mut(class: &mut Class) -> Option<&mut Self> {
		match class {
			Class::MpSession(part) => Some(&mut **part),
			_ => None,
		}
	}
	fn boxed(self) -> Class {
		Class::MpSession(Box::new(self))
	}
}

impl Part for MpWaiting {
	fn of(class: &Class) -> Option<&Self> {
		match class {
			Class::MpWaiting(part) => Some(&**part),
			_ => None,
		}
	}
	fn of_mut(class: &mut Class) -> Option<&mut Self> {
		match class {
			Class::MpWaiting(part) => Some(&mut **part),
			_ => None,
		}
	}
	fn boxed(self) -> Class {
		Class::MpWaiting(Box::new(self))
	}
}

impl Part for PalaceView {
	fn of(class: &Class) -> Option<&Self> {
		match class {
			Class::PalaceView(part) => Some(&**part),
			_ => None,
		}
	}
	fn of_mut(class: &mut Class) -> Option<&mut Self> {
		match class {
			Class::PalaceView(part) => Some(&mut **part),
			_ => None,
		}
	}
	fn boxed(self) -> Class {
		Class::PalaceView(Box::new(self))
	}
}

impl Part for PickerField {
	fn of(class: &Class) -> Option<&Self> {
		match class {
			Class::PickerField(part) => Some(&**part),
			_ => None,
		}
	}
	fn of_mut(class: &mut Class) -> Option<&mut Self> {
		match class {
			Class::PickerField(part) => Some(&mut **part),
			_ => None,
		}
	}
	fn boxed(self) -> Class {
		Class::PickerField(Box::new(self))
	}
}

impl Part for PlayerSetup {
	fn of(class: &Class) -> Option<&Self> {
		match class {
			Class::PlayerSetup(part) => Some(&**part),
			_ => None,
		}
	}
	fn of_mut(class: &mut Class) -> Option<&mut Self> {
		match class {
			Class::PlayerSetup(part) => Some(&mut **part),
			_ => None,
		}
	}
	fn boxed(self) -> Class {
		Class::PlayerSetup(Box::new(self))
	}
}

impl Part for Popup {
	fn of(class: &Class) -> Option<&Self> {
		match class {
			Class::Popup(part) => Some(&**part),
			Class::GamePopup(part) => Some(&part.popup),
			Class::GameMenu(part) => Some(&part.game_popup.popup),
			Class::HistoryBook(part) => Some(&part.game_popup.popup),
			Class::MpWaitingPopup(part) => Some(&part.game_popup.popup),
			Class::NoticePopup(part) => Some(&part.game_popup.popup),
			Class::TutorialPopup(part) => Some(&part.game_popup.popup),
			Class::PickerPopup(part) => Some(&part.popup),
			_ => None,
		}
	}
	fn of_mut(class: &mut Class) -> Option<&mut Self> {
		match class {
			Class::Popup(part) => Some(&mut **part),
			Class::GamePopup(part) => Some(&mut part.popup),
			Class::GameMenu(part) => Some(&mut part.game_popup.popup),
			Class::HistoryBook(part) => Some(&mut part.game_popup.popup),
			Class::MpWaitingPopup(part) => Some(&mut part.game_popup.popup),
			Class::NoticePopup(part) => Some(&mut part.game_popup.popup),
			Class::TutorialPopup(part) => Some(&mut part.game_popup.popup),
			Class::PickerPopup(part) => Some(&mut part.popup),
			_ => None,
		}
	}
	fn boxed(self) -> Class {
		Class::Popup(Box::new(self))
	}
}

impl Part for GamePopup {
	fn of(class: &Class) -> Option<&Self> {
		match class {
			Class::GamePopup(part) => Some(&**part),
			Class::GameMenu(part) => Some(&part.game_popup),
			Class::HistoryBook(part) => Some(&part.game_popup),
			Class::MpWaitingPopup(part) => Some(&part.game_popup),
			Class::NoticePopup(part) => Some(&part.game_popup),
			Class::TutorialPopup(part) => Some(&part.game_popup),
			_ => None,
		}
	}
	fn of_mut(class: &mut Class) -> Option<&mut Self> {
		match class {
			Class::GamePopup(part) => Some(&mut **part),
			Class::GameMenu(part) => Some(&mut part.game_popup),
			Class::HistoryBook(part) => Some(&mut part.game_popup),
			Class::MpWaitingPopup(part) => Some(&mut part.game_popup),
			Class::NoticePopup(part) => Some(&mut part.game_popup),
			Class::TutorialPopup(part) => Some(&mut part.game_popup),
			_ => None,
		}
	}
	fn boxed(self) -> Class {
		Class::GamePopup(Box::new(self))
	}
}

impl Part for GameMenu {
	fn of(class: &Class) -> Option<&Self> {
		match class {
			Class::GameMenu(part) => Some(&**part),
			_ => None,
		}
	}
	fn of_mut(class: &mut Class) -> Option<&mut Self> {
		match class {
			Class::GameMenu(part) => Some(&mut **part),
			_ => None,
		}
	}
	fn boxed(self) -> Class {
		Class::GameMenu(Box::new(self))
	}
}

impl Part for HistoryBook {
	fn of(class: &Class) -> Option<&Self> {
		match class {
			Class::HistoryBook(part) => Some(&**part),
			_ => None,
		}
	}
	fn of_mut(class: &mut Class) -> Option<&mut Self> {
		match class {
			Class::HistoryBook(part) => Some(&mut **part),
			_ => None,
		}
	}
	fn boxed(self) -> Class {
		Class::HistoryBook(Box::new(self))
	}
}

impl Part for MpWaitingPopup {
	fn of(class: &Class) -> Option<&Self> {
		match class {
			Class::MpWaitingPopup(part) => Some(&**part),
			_ => None,
		}
	}
	fn of_mut(class: &mut Class) -> Option<&mut Self> {
		match class {
			Class::MpWaitingPopup(part) => Some(&mut **part),
			_ => None,
		}
	}
	fn boxed(self) -> Class {
		Class::MpWaitingPopup(Box::new(self))
	}
}

impl Part for NoticePopup {
	fn of(class: &Class) -> Option<&Self> {
		match class {
			Class::NoticePopup(part) => Some(&**part),
			_ => None,
		}
	}
	fn of_mut(class: &mut Class) -> Option<&mut Self> {
		match class {
			Class::NoticePopup(part) => Some(&mut **part),
			_ => None,
		}
	}
	fn boxed(self) -> Class {
		Class::NoticePopup(Box::new(self))
	}
}

impl Part for TutorialPopup {
	fn of(class: &Class) -> Option<&Self> {
		match class {
			Class::TutorialPopup(part) => Some(&**part),
			_ => None,
		}
	}
	fn of_mut(class: &mut Class) -> Option<&mut Self> {
		match class {
			Class::TutorialPopup(part) => Some(&mut **part),
			_ => None,
		}
	}
	fn boxed(self) -> Class {
		Class::TutorialPopup(Box::new(self))
	}
}

impl Part for PickerPopup {
	fn of(class: &Class) -> Option<&Self> {
		match class {
			Class::PickerPopup(part) => Some(&**part),
			_ => None,
		}
	}
	fn of_mut(class: &mut Class) -> Option<&mut Self> {
		match class {
			Class::PickerPopup(part) => Some(&mut **part),
			_ => None,
		}
	}
	fn boxed(self) -> Class {
		Class::PickerPopup(Box::new(self))
	}
}

impl Part for ProgressWindow {
	fn of(class: &Class) -> Option<&Self> {
		match class {
			Class::ProgressWindow(part) => Some(&**part),
			_ => None,
		}
	}
	fn of_mut(class: &mut Class) -> Option<&mut Self> {
		match class {
			Class::ProgressWindow(part) => Some(&mut **part),
			_ => None,
		}
	}
	fn boxed(self) -> Class {
		Class::ProgressWindow(Box::new(self))
	}
}

impl Part for RadioList {
	fn of(class: &Class) -> Option<&Self> {
		match class {
			Class::RadioList(part) => Some(&**part),
			_ => None,
		}
	}
	fn of_mut(class: &mut Class) -> Option<&mut Self> {
		match class {
			Class::RadioList(part) => Some(&mut **part),
			_ => None,
		}
	}
	fn boxed(self) -> Class {
		Class::RadioList(Box::new(self))
	}
}

impl Part for RankView {
	fn of(class: &Class) -> Option<&Self> {
		match class {
			Class::RankView(part) => Some(&**part),
			_ => None,
		}
	}
	fn of_mut(class: &mut Class) -> Option<&mut Self> {
		match class {
			Class::RankView(part) => Some(&mut **part),
			_ => None,
		}
	}
	fn boxed(self) -> Class {
		Class::RankView(Box::new(self))
	}
}

impl Part for RemasterSettingsDialog {
	fn of(class: &Class) -> Option<&Self> {
		match class {
			Class::RemasterSettingsDialog(part) => Some(&**part),
			_ => None,
		}
	}
	fn of_mut(class: &mut Class) -> Option<&mut Self> {
		match class {
			Class::RemasterSettingsDialog(part) => Some(&mut **part),
			_ => None,
		}
	}
	fn boxed(self) -> Class {
		Class::RemasterSettingsDialog(Box::new(self))
	}
}

impl Part for ReplayScreen {
	fn of(class: &Class) -> Option<&Self> {
		match class {
			Class::ReplayScreen(part) => Some(&**part),
			_ => None,
		}
	}
	fn of_mut(class: &mut Class) -> Option<&mut Self> {
		match class {
			Class::ReplayScreen(part) => Some(&mut **part),
			_ => None,
		}
	}
	fn boxed(self) -> Class {
		Class::ReplayScreen(Box::new(self))
	}
}

impl Part for ScenarioScreen {
	fn of(class: &Class) -> Option<&Self> {
		match class {
			Class::ScenarioScreen(part) => Some(&**part),
			_ => None,
		}
	}
	fn of_mut(class: &mut Class) -> Option<&mut Self> {
		match class {
			Class::ScenarioScreen(part) => Some(&mut **part),
			_ => None,
		}
	}
	fn boxed(self) -> Class {
		Class::ScenarioScreen(Box::new(self))
	}
}

impl Part for ScrollBar {
	fn of(class: &Class) -> Option<&Self> {
		match class {
			Class::ScrollBar(part) => Some(&**part),
			_ => None,
		}
	}
	fn of_mut(class: &mut Class) -> Option<&mut Self> {
		match class {
			Class::ScrollBar(part) => Some(&mut **part),
			_ => None,
		}
	}
	fn boxed(self) -> Class {
		Class::ScrollBar(Box::new(self))
	}
}

impl Part for Spaceship {
	fn of(class: &Class) -> Option<&Self> {
		match class {
			Class::Spaceship(part) => Some(&**part),
			_ => None,
		}
	}
	fn of_mut(class: &mut Class) -> Option<&mut Self> {
		match class {
			Class::Spaceship(part) => Some(&mut **part),
			_ => None,
		}
	}
	fn boxed(self) -> Class {
		Class::Spaceship(Box::new(self))
	}
}

impl Part for TextField {
	fn of(class: &Class) -> Option<&Self> {
		match class {
			Class::TextField(part) => Some(&**part),
			_ => None,
		}
	}
	fn of_mut(class: &mut Class) -> Option<&mut Self> {
		match class {
			Class::TextField(part) => Some(&mut **part),
			_ => None,
		}
	}
	fn boxed(self) -> Class {
		Class::TextField(Box::new(self))
	}
}

impl Part for TextFieldGroup {
	fn of(class: &Class) -> Option<&Self> {
		match class {
			Class::TextFieldGroup(part) => Some(&**part),
			_ => None,
		}
	}
	fn of_mut(class: &mut Class) -> Option<&mut Self> {
		match class {
			Class::TextFieldGroup(part) => Some(&mut **part),
			_ => None,
		}
	}
	fn boxed(self) -> Class {
		Class::TextFieldGroup(Box::new(self))
	}
}

impl Part for TileInfo {
	fn of(class: &Class) -> Option<&Self> {
		match class {
			Class::TileInfo(part) => Some(&**part),
			_ => None,
		}
	}
	fn of_mut(class: &mut Class) -> Option<&mut Self> {
		match class {
			Class::TileInfo(part) => Some(&mut **part),
			_ => None,
		}
	}
	fn boxed(self) -> Class {
		Class::TileInfo(Box::new(self))
	}
}

impl Part for UnusedForm {
	fn of(class: &Class) -> Option<&Self> {
		match class {
			Class::UnusedForm(part) => Some(&**part),
			_ => None,
		}
	}
	fn of_mut(class: &mut Class) -> Option<&mut Self> {
		match class {
			Class::UnusedForm(part) => Some(&mut **part),
			_ => None,
		}
	}
	fn boxed(self) -> Class {
		Class::UnusedForm(Box::new(self))
	}
}

impl Part for VictoryScreen {
	fn of(class: &Class) -> Option<&Self> {
		match class {
			Class::VictoryScreen(part) => Some(&**part),
			_ => None,
		}
	}
	fn of_mut(class: &mut Class) -> Option<&mut Self> {
		match class {
			Class::VictoryScreen(part) => Some(&mut **part),
			_ => None,
		}
	}
	fn boxed(self) -> Class {
		Class::VictoryScreen(Box::new(self))
	}
}

impl Part for VictoryStatus {
	fn of(class: &Class) -> Option<&Self> {
		match class {
			Class::VictoryStatus(part) => Some(&**part),
			_ => None,
		}
	}
	fn of_mut(class: &mut Class) -> Option<&mut Self> {
		match class {
			Class::VictoryStatus(part) => Some(&mut **part),
			_ => None,
		}
	}
	fn boxed(self) -> Class {
		Class::VictoryStatus(Box::new(self))
	}
}

impl Part for WonderSplash {
	fn of(class: &Class) -> Option<&Self> {
		match class {
			Class::WonderSplash(part) => Some(&**part),
			_ => None,
		}
	}
	fn of_mut(class: &mut Class) -> Option<&mut Self> {
		match class {
			Class::WonderSplash(part) => Some(&mut **part),
			_ => None,
		}
	}
	fn boxed(self) -> Class {
		Class::WonderSplash(Box::new(self))
	}
}

impl Part for WondersScreen {
	fn of(class: &Class) -> Option<&Self> {
		match class {
			Class::WondersScreen(part) => Some(&**part),
			_ => None,
		}
	}
	fn of_mut(class: &mut Class) -> Option<&mut Self> {
		match class {
			Class::WondersScreen(part) => Some(&mut **part),
			_ => None,
		}
	}
	fn boxed(self) -> Class {
		Class::WondersScreen(Box::new(self))
	}
}

impl Part for WorldSetup {
	fn of(class: &Class) -> Option<&Self> {
		match class {
			Class::WorldSetup(part) => Some(&**part),
			_ => None,
		}
	}
	fn of_mut(class: &mut Class) -> Option<&mut Self> {
		match class {
			Class::WorldSetup(part) => Some(&mut **part),
			_ => None,
		}
	}
	fn boxed(self) -> Class {
		Class::WorldSetup(Box::new(self))
	}
}
