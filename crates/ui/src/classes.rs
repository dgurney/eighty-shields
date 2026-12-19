//! The window classes: one variant per class derived from `Window` (the
//! original's, and the remaster's settings dialog), each with its data's
//! struct in its own module, and each base class's part of the classes
//! derived from it. A class's own fields live in its module; a new class
//! gets its variant here, and its overrides are routed in `dispatch`.

use civ3_engine::regions::WindowId;
use civ3_engine::state::EngineState;

use crate::advisor_base::AdvisorChild;
use crate::advisor_culture::CultureAdvisor;
use crate::advisor_demographics::Demographics;
use crate::advisor_domestic::DomesticAdvisor;
use crate::advisor_espionage::EspionageWindow;
use crate::advisor_foreign::ForeignAdvisor;
use crate::advisor_military::MilitaryAdvisor;
use crate::advisor_soren::SorenAdvisor;
use crate::advisor_spaceship::SpaceShipView;
use crate::advisor_trade::TradeAdvisor;
use crate::advisor_tree::TechChooser;
use crate::advisor_wonders::WonderWindow;
use crate::advisors_form::AdvisorWindow;
use crate::aerial_view::CityView;
use crate::check_box::CheckBox;
use crate::choice_grid::SpriteBox;
use crate::civilopedia::Civilopedia;
use crate::context_menu::PullDown;
use crate::controls::{BaseButton, FlatButton};
use crate::credits::Credits;
use crate::diplomacy_form::DiplomacyWindow;
use crate::drop_list::ComboBoxListBox;
use crate::edit_group::EditGroup;
use crate::end_screens::{RankView, VictoryScreen};
use crate::engine::form::GraphicWindow;
use crate::engine::window::{MultiDebug, ProgressBar};
use crate::era_splash::EraSplash;
use crate::file_window::AlphaSave;
use crate::front_end::WorldSetup;
use crate::game_menu::MainMenu;
use crate::game_popup::{AdvisorMessagePopup, SessionBeginWaitPopup, TutorialPopup};
use crate::gamespy_connecting::GameSpyWindow;
use crate::gamespy_staging::NetStagingWindow;
use crate::governor::Governor;
use crate::hall_of_fame_screen::{CampaignRecordWindow, HallOfFame};
use crate::history_book::GreatBooksPopup;
use crate::list_box::{ClickOnlyListBox, ListBox};
use crate::main_screen::{CommandButton, Console, GameInterface};
use crate::mp_filters::FiltersWindow;
use crate::mp_joining::ConnectionWindow;
use crate::mp_lobby::NetLobbyWindow;
use crate::mp_setup_screen::NetSetupWindow;
use crate::mp_waiting::LinkLossWindow;
use crate::palace_view::PalaceView;
use crate::picker::{ComboBoxListPopup, ComboBoxTopBar};
use crate::player_setup::PlayerSetup;
use crate::popup::{BasePopup, Dialogs, GamePopup};
use crate::preferences_screen::PreferencesWindow;
use crate::radio_list::RadioButton;
use crate::replay_screen::ReplayScreen;
use crate::scenario_list::ScenarioScreen;
use crate::screen_statics::{Civ3PullDown, FinancesAdvisor, TileStatsWindow};
use crate::screens::remaster_settings::RemasterSettingsDialog;
use crate::scroll_bar::ScrollBar;
use crate::text_field::EditBox;
use crate::victory_status::HistographView;
use crate::windows::{Part, WindowClass};
use crate::wonder_splash::WonderSplash;

use crate::city_form::{
	CityManagementWindow, CityWindowListBox, ImprovementList, ProductionButton, ProductionList,
};

/// Every window class (the closed set of the original's window classes and
/// the remaster's own), without its data: what dispatch matches.
#[derive(Clone, Copy, Debug, PartialEq, Eq, Hash)]
pub enum ClassId {
	Window,
	GraphicWindow,
	AdvisorChild,
	CultureAdvisor,
	DomesticAdvisor,
	ForeignAdvisor,
	MilitaryAdvisor,
	SorenAdvisor,
	TechChooser,
	TradeAdvisor,
	AdvisorWindow,
	CityView,
	PreferencesWindow,
	CampaignRecordWindow,
	CheckBox,
	SpriteBox,
	CityManagementWindow,
	Civilopedia,
	PullDown,
	Civ3PullDown,
	BaseButton,
	FlatButton,
	ProductionButton,
	CommandButton,
	Credits,
	MultiDebug,
	Demographics,
	DiplomacyWindow,
	EraSplash,
	EspionageWindow,
	AlphaSave,
	GameSpyWindow,
	NetStagingWindow,
	Governor,
	HallOfFame,
	ListBox,
	ComboBoxListBox,
	Dialogs,
	ClickOnlyListBox,
	CityWindowListBox,
	ImprovementList,
	ProductionList,
	GameInterface,
	Console,
	FiltersWindow,
	ConnectionWindow,
	NetLobbyWindow,
	NetSetupWindow,
	LinkLossWindow,
	PalaceView,
	ComboBoxTopBar,
	PlayerSetup,
	BasePopup,
	GamePopup,
	MainMenu,
	GreatBooksPopup,
	SessionBeginWaitPopup,
	AdvisorMessagePopup,
	TutorialPopup,
	ComboBoxListPopup,
	ProgressBar,
	RadioButton,
	RankView,
	RemasterSettingsDialog,
	ReplayScreen,
	ScenarioScreen,
	ScrollBar,
	SpaceShipView,
	EditBox,
	EditGroup,
	TileStatsWindow,
	FinancesAdvisor,
	VictoryScreen,
	HistographView,
	WonderSplash,
	WonderWindow,
	WorldSetup,
}

impl ClassId {
	pub(crate) fn is_control(self) -> bool {
		use ClassId::*;
		matches!(
			self,
			FlatButton
				| CheckBox
				| SpriteBox
				| CityWindowListBox
				| ProductionButton
				| CommandButton
				| BaseButton
				| ComboBoxListBox
				| ImprovementList
				| ListBox
				| ComboBoxTopBar
				| Dialogs
				| ProductionList
				| RadioButton
				| ScrollBar
				| ClickOnlyListBox
				| EditBox
				| EditGroup
		)
	}
}

/// A window's class and the class's data past the `Window` base: one variant
/// per class, whose struct holds its bases' parts and its own fields.
#[derive(Clone, Debug, Default)]
pub enum Class {
	#[default]
	Window,
	GraphicWindow(Box<GraphicWindow>),
	AdvisorChild(Box<AdvisorChild>),
	CultureAdvisor(Box<CultureAdvisor>),
	DomesticAdvisor(Box<DomesticAdvisor>),
	ForeignAdvisor(Box<ForeignAdvisor>),
	MilitaryAdvisor(Box<MilitaryAdvisor>),
	SorenAdvisor(Box<SorenAdvisor>),
	TechChooser(Box<TechChooser>),
	TradeAdvisor(Box<TradeAdvisor>),
	AdvisorWindow(Box<AdvisorWindow>),
	CityView(Box<CityView>),
	PreferencesWindow(Box<PreferencesWindow>),
	CampaignRecordWindow(Box<CampaignRecordWindow>),
	CheckBox(Box<CheckBox>),
	SpriteBox(Box<SpriteBox>),
	CityManagementWindow(Box<CityManagementWindow>),
	Civilopedia(Box<Civilopedia>),
	PullDown(Box<PullDown>),
	Civ3PullDown(Box<Civ3PullDown>),
	BaseButton(Box<BaseButton>),
	FlatButton(Box<FlatButton>),
	ProductionButton(Box<ProductionButton>),
	CommandButton(Box<CommandButton>),
	Credits(Box<Credits>),
	MultiDebug(Box<MultiDebug>),
	Demographics(Box<Demographics>),
	DiplomacyWindow(Box<DiplomacyWindow>),
	EraSplash(Box<EraSplash>),
	EspionageWindow(Box<EspionageWindow>),
	AlphaSave(Box<AlphaSave>),
	GameSpyWindow(Box<GameSpyWindow>),
	NetStagingWindow(Box<NetStagingWindow>),
	Governor(Box<Governor>),
	HallOfFame(Box<HallOfFame>),
	ListBox(Box<ListBox>),
	ComboBoxListBox(Box<ComboBoxListBox>),
	Dialogs(Box<Dialogs>),
	ClickOnlyListBox(Box<ClickOnlyListBox>),
	CityWindowListBox(Box<CityWindowListBox>),
	ImprovementList(Box<ImprovementList>),
	ProductionList(Box<ProductionList>),
	GameInterface(Box<GameInterface>),
	Console(Box<Console>),
	FiltersWindow(Box<FiltersWindow>),
	ConnectionWindow(Box<ConnectionWindow>),
	NetLobbyWindow(Box<NetLobbyWindow>),
	NetSetupWindow(Box<NetSetupWindow>),
	LinkLossWindow(Box<LinkLossWindow>),
	PalaceView(Box<PalaceView>),
	ComboBoxTopBar(Box<ComboBoxTopBar>),
	PlayerSetup(Box<PlayerSetup>),
	BasePopup(Box<BasePopup>),
	GamePopup(Box<GamePopup>),
	MainMenu(Box<MainMenu>),
	GreatBooksPopup(Box<GreatBooksPopup>),
	SessionBeginWaitPopup(Box<SessionBeginWaitPopup>),
	AdvisorMessagePopup(Box<AdvisorMessagePopup>),
	TutorialPopup(Box<TutorialPopup>),
	ComboBoxListPopup(Box<ComboBoxListPopup>),
	ProgressBar(Box<ProgressBar>),
	RadioButton(Box<RadioButton>),
	RankView(Box<RankView>),
	RemasterSettingsDialog(Box<RemasterSettingsDialog>),
	ReplayScreen(Box<ReplayScreen>),
	ScenarioScreen(Box<ScenarioScreen>),
	ScrollBar(Box<ScrollBar>),
	SpaceShipView(Box<SpaceShipView>),
	EditBox(Box<EditBox>),
	EditGroup(Box<EditGroup>),
	TileStatsWindow(Box<TileStatsWindow>),
	FinancesAdvisor(Box<FinancesAdvisor>),
	VictoryScreen(Box<VictoryScreen>),
	HistographView(Box<HistographView>),
	WonderSplash(Box<WonderSplash>),
	WonderWindow(Box<WonderWindow>),
	WorldSetup(Box<WorldSetup>),
}

impl Class {
	pub fn id(&self) -> ClassId {
		match self {
			Class::Window => ClassId::Window,
			Class::GraphicWindow(_) => ClassId::GraphicWindow,
			Class::AdvisorChild(_) => ClassId::AdvisorChild,
			Class::CultureAdvisor(_) => ClassId::CultureAdvisor,
			Class::DomesticAdvisor(_) => ClassId::DomesticAdvisor,
			Class::ForeignAdvisor(_) => ClassId::ForeignAdvisor,
			Class::MilitaryAdvisor(_) => ClassId::MilitaryAdvisor,
			Class::SorenAdvisor(_) => ClassId::SorenAdvisor,
			Class::TechChooser(_) => ClassId::TechChooser,
			Class::TradeAdvisor(_) => ClassId::TradeAdvisor,
			Class::AdvisorWindow(_) => ClassId::AdvisorWindow,
			Class::CityView(_) => ClassId::CityView,
			Class::PreferencesWindow(_) => ClassId::PreferencesWindow,
			Class::CampaignRecordWindow(_) => ClassId::CampaignRecordWindow,
			Class::CheckBox(_) => ClassId::CheckBox,
			Class::SpriteBox(_) => ClassId::SpriteBox,
			Class::CityManagementWindow(_) => ClassId::CityManagementWindow,
			Class::Civilopedia(_) => ClassId::Civilopedia,
			Class::PullDown(_) => ClassId::PullDown,
			Class::Civ3PullDown(_) => ClassId::Civ3PullDown,
			Class::BaseButton(_) => ClassId::BaseButton,
			Class::FlatButton(_) => ClassId::FlatButton,
			Class::ProductionButton(_) => ClassId::ProductionButton,
			Class::CommandButton(_) => ClassId::CommandButton,
			Class::Credits(_) => ClassId::Credits,
			Class::MultiDebug(_) => ClassId::MultiDebug,
			Class::Demographics(_) => ClassId::Demographics,
			Class::DiplomacyWindow(_) => ClassId::DiplomacyWindow,
			Class::EraSplash(_) => ClassId::EraSplash,
			Class::EspionageWindow(_) => ClassId::EspionageWindow,
			Class::AlphaSave(_) => ClassId::AlphaSave,
			Class::GameSpyWindow(_) => ClassId::GameSpyWindow,
			Class::NetStagingWindow(_) => ClassId::NetStagingWindow,
			Class::Governor(_) => ClassId::Governor,
			Class::HallOfFame(_) => ClassId::HallOfFame,
			Class::ListBox(_) => ClassId::ListBox,
			Class::ComboBoxListBox(_) => ClassId::ComboBoxListBox,
			Class::Dialogs(_) => ClassId::Dialogs,
			Class::ClickOnlyListBox(_) => ClassId::ClickOnlyListBox,
			Class::CityWindowListBox(_) => ClassId::CityWindowListBox,
			Class::ImprovementList(_) => ClassId::ImprovementList,
			Class::ProductionList(_) => ClassId::ProductionList,
			Class::GameInterface(_) => ClassId::GameInterface,
			Class::Console(_) => ClassId::Console,
			Class::FiltersWindow(_) => ClassId::FiltersWindow,
			Class::ConnectionWindow(_) => ClassId::ConnectionWindow,
			Class::NetLobbyWindow(_) => ClassId::NetLobbyWindow,
			Class::NetSetupWindow(_) => ClassId::NetSetupWindow,
			Class::LinkLossWindow(_) => ClassId::LinkLossWindow,
			Class::PalaceView(_) => ClassId::PalaceView,
			Class::ComboBoxTopBar(_) => ClassId::ComboBoxTopBar,
			Class::PlayerSetup(_) => ClassId::PlayerSetup,
			Class::BasePopup(_) => ClassId::BasePopup,
			Class::GamePopup(_) => ClassId::GamePopup,
			Class::MainMenu(_) => ClassId::MainMenu,
			Class::GreatBooksPopup(_) => ClassId::GreatBooksPopup,
			Class::SessionBeginWaitPopup(_) => ClassId::SessionBeginWaitPopup,
			Class::AdvisorMessagePopup(_) => ClassId::AdvisorMessagePopup,
			Class::TutorialPopup(_) => ClassId::TutorialPopup,
			Class::ComboBoxListPopup(_) => ClassId::ComboBoxListPopup,
			Class::ProgressBar(_) => ClassId::ProgressBar,
			Class::RadioButton(_) => ClassId::RadioButton,
			Class::RankView(_) => ClassId::RankView,
			Class::RemasterSettingsDialog(_) => ClassId::RemasterSettingsDialog,
			Class::ReplayScreen(_) => ClassId::ReplayScreen,
			Class::ScenarioScreen(_) => ClassId::ScenarioScreen,
			Class::ScrollBar(_) => ClassId::ScrollBar,
			Class::SpaceShipView(_) => ClassId::SpaceShipView,
			Class::EditBox(_) => ClassId::EditBox,
			Class::EditGroup(_) => ClassId::EditGroup,
			Class::TileStatsWindow(_) => ClassId::TileStatsWindow,
			Class::FinancesAdvisor(_) => ClassId::FinancesAdvisor,
			Class::VictoryScreen(_) => ClassId::VictoryScreen,
			Class::HistographView(_) => ClassId::HistographView,
			Class::WonderSplash(_) => ClassId::WonderSplash,
			Class::WonderWindow(_) => ClassId::WonderWindow,
			Class::WorldSetup(_) => ClassId::WorldSetup,
		}
	}

	/// The engine objects held by value in the data, taken out of the engine's arenas.
	pub fn dropped(&self, es: &mut EngineState) {
		match self {
			Class::Window => {}
			Class::GraphicWindow(part) => part.dropped(es),
			Class::AdvisorChild(part) => part.dropped(es),
			Class::CultureAdvisor(part) => part.dropped(es),
			Class::DomesticAdvisor(part) => part.dropped(es),
			Class::ForeignAdvisor(part) => part.dropped(es),
			Class::MilitaryAdvisor(part) => part.dropped(es),
			Class::SorenAdvisor(part) => part.dropped(es),
			Class::TechChooser(part) => part.dropped(es),
			Class::TradeAdvisor(part) => part.dropped(es),
			Class::AdvisorWindow(part) => part.dropped(es),
			Class::CityView(part) => part.dropped(es),
			Class::PreferencesWindow(part) => part.dropped(es),
			Class::CampaignRecordWindow(part) => part.dropped(es),
			Class::CheckBox(part) => part.dropped(es),
			Class::SpriteBox(part) => part.dropped(es),
			Class::CityManagementWindow(part) => part.dropped(es),
			Class::Civilopedia(part) => part.dropped(es),
			Class::PullDown(part) => part.dropped(es),
			Class::Civ3PullDown(part) => part.dropped(es),
			Class::BaseButton(part) => part.dropped(es),
			Class::FlatButton(part) => part.dropped(es),
			Class::ProductionButton(part) => part.dropped(es),
			Class::CommandButton(part) => part.dropped(es),
			Class::Credits(part) => part.dropped(es),
			Class::MultiDebug(part) => part.dropped(es),
			Class::Demographics(part) => part.dropped(es),
			Class::DiplomacyWindow(part) => part.dropped(es),
			Class::EraSplash(part) => part.dropped(es),
			Class::EspionageWindow(part) => part.dropped(es),
			Class::AlphaSave(part) => part.dropped(es),
			Class::GameSpyWindow(part) => part.dropped(es),
			Class::NetStagingWindow(part) => part.dropped(es),
			Class::Governor(part) => part.dropped(es),
			Class::HallOfFame(part) => part.dropped(es),
			Class::ListBox(part) => part.dropped(es),
			Class::ComboBoxListBox(part) => part.dropped(es),
			Class::Dialogs(part) => part.dropped(es),
			Class::ClickOnlyListBox(part) => part.dropped(es),
			Class::CityWindowListBox(part) => part.dropped(es),
			Class::ImprovementList(part) => part.dropped(es),
			Class::ProductionList(part) => part.dropped(es),
			Class::GameInterface(part) => part.dropped(es),
			Class::Console(part) => part.dropped(es),
			Class::FiltersWindow(part) => part.dropped(es),
			Class::ConnectionWindow(part) => part.dropped(es),
			Class::NetLobbyWindow(part) => part.dropped(es),
			Class::NetSetupWindow(part) => part.dropped(es),
			Class::LinkLossWindow(part) => part.dropped(es),
			Class::PalaceView(part) => part.dropped(es),
			Class::ComboBoxTopBar(part) => part.dropped(es),
			Class::PlayerSetup(part) => part.dropped(es),
			Class::BasePopup(part) => part.dropped(es),
			Class::GamePopup(part) => part.dropped(es),
			Class::MainMenu(part) => part.dropped(es),
			Class::GreatBooksPopup(part) => part.dropped(es),
			Class::SessionBeginWaitPopup(part) => part.dropped(es),
			Class::AdvisorMessagePopup(part) => part.dropped(es),
			Class::TutorialPopup(part) => part.dropped(es),
			Class::ComboBoxListPopup(part) => part.dropped(es),
			Class::ProgressBar(part) => part.dropped(es),
			Class::RadioButton(part) => part.dropped(es),
			Class::RankView(part) => part.dropped(es),
			Class::RemasterSettingsDialog(part) => part.dropped(es),
			Class::ReplayScreen(part) => part.dropped(es),
			Class::ScenarioScreen(part) => part.dropped(es),
			Class::ScrollBar(part) => part.dropped(es),
			Class::SpaceShipView(part) => part.dropped(es),
			Class::EditBox(part) => part.dropped(es),
			Class::EditGroup(part) => part.dropped(es),
			Class::TileStatsWindow(part) => part.dropped(es),
			Class::FinancesAdvisor(part) => part.dropped(es),
			Class::VictoryScreen(part) => part.dropped(es),
			Class::HistographView(part) => part.dropped(es),
			Class::WonderSplash(part) => part.dropped(es),
			Class::WonderWindow(part) => part.dropped(es),
			Class::WorldSetup(part) => part.dropped(es),
		}
	}

	/// The windows held by value in this one's data, which end with it.
	pub fn embedded(&self, out: &mut Vec<WindowId>) {
		match self {
			Class::Window => {}
			Class::GraphicWindow(part) => part.embedded(out),
			Class::AdvisorChild(part) => part.embedded(out),
			Class::CultureAdvisor(part) => part.embedded(out),
			Class::DomesticAdvisor(part) => part.embedded(out),
			Class::ForeignAdvisor(part) => part.embedded(out),
			Class::MilitaryAdvisor(part) => part.embedded(out),
			Class::SorenAdvisor(part) => part.embedded(out),
			Class::TechChooser(part) => part.embedded(out),
			Class::TradeAdvisor(part) => part.embedded(out),
			Class::AdvisorWindow(part) => part.embedded(out),
			Class::CityView(part) => part.embedded(out),
			Class::PreferencesWindow(part) => part.embedded(out),
			Class::CampaignRecordWindow(part) => part.embedded(out),
			Class::CheckBox(part) => part.embedded(out),
			Class::SpriteBox(part) => part.embedded(out),
			Class::CityManagementWindow(part) => part.embedded(out),
			Class::Civilopedia(part) => part.embedded(out),
			Class::PullDown(part) => part.embedded(out),
			Class::Civ3PullDown(part) => part.embedded(out),
			Class::BaseButton(part) => part.embedded(out),
			Class::FlatButton(part) => part.embedded(out),
			Class::ProductionButton(part) => part.embedded(out),
			Class::CommandButton(part) => part.embedded(out),
			Class::Credits(part) => part.embedded(out),
			Class::MultiDebug(part) => part.embedded(out),
			Class::Demographics(part) => part.embedded(out),
			Class::DiplomacyWindow(part) => part.embedded(out),
			Class::EraSplash(part) => part.embedded(out),
			Class::EspionageWindow(part) => part.embedded(out),
			Class::AlphaSave(part) => part.embedded(out),
			Class::GameSpyWindow(part) => part.embedded(out),
			Class::NetStagingWindow(part) => part.embedded(out),
			Class::Governor(part) => part.embedded(out),
			Class::HallOfFame(part) => part.embedded(out),
			Class::ListBox(part) => part.embedded(out),
			Class::ComboBoxListBox(part) => part.embedded(out),
			Class::Dialogs(part) => part.embedded(out),
			Class::ClickOnlyListBox(part) => part.embedded(out),
			Class::CityWindowListBox(part) => part.embedded(out),
			Class::ImprovementList(part) => part.embedded(out),
			Class::ProductionList(part) => part.embedded(out),
			Class::GameInterface(part) => part.embedded(out),
			Class::Console(part) => part.embedded(out),
			Class::FiltersWindow(part) => part.embedded(out),
			Class::ConnectionWindow(part) => part.embedded(out),
			Class::NetLobbyWindow(part) => part.embedded(out),
			Class::NetSetupWindow(part) => part.embedded(out),
			Class::LinkLossWindow(part) => part.embedded(out),
			Class::PalaceView(part) => part.embedded(out),
			Class::ComboBoxTopBar(part) => part.embedded(out),
			Class::PlayerSetup(part) => part.embedded(out),
			Class::BasePopup(part) => part.embedded(out),
			Class::GamePopup(part) => part.embedded(out),
			Class::MainMenu(part) => part.embedded(out),
			Class::GreatBooksPopup(part) => part.embedded(out),
			Class::SessionBeginWaitPopup(part) => part.embedded(out),
			Class::AdvisorMessagePopup(part) => part.embedded(out),
			Class::TutorialPopup(part) => part.embedded(out),
			Class::ComboBoxListPopup(part) => part.embedded(out),
			Class::ProgressBar(part) => part.embedded(out),
			Class::RadioButton(part) => part.embedded(out),
			Class::RankView(part) => part.embedded(out),
			Class::RemasterSettingsDialog(part) => part.embedded(out),
			Class::ReplayScreen(part) => part.embedded(out),
			Class::ScenarioScreen(part) => part.embedded(out),
			Class::ScrollBar(part) => part.embedded(out),
			Class::SpaceShipView(part) => part.embedded(out),
			Class::EditBox(part) => part.embedded(out),
			Class::EditGroup(part) => part.embedded(out),
			Class::TileStatsWindow(part) => part.embedded(out),
			Class::FinancesAdvisor(part) => part.embedded(out),
			Class::VictoryScreen(part) => part.embedded(out),
			Class::HistographView(part) => part.embedded(out),
			Class::WonderSplash(part) => part.embedded(out),
			Class::WonderWindow(part) => part.embedded(out),
			Class::WorldSetup(part) => part.embedded(out),
		}
	}
}

impl Part for GraphicWindow {
	fn of(class: &Class) -> Option<&Self> {
		match class {
			Class::GraphicWindow(part) => Some(&**part),
			Class::AdvisorChild(part) => Some(&part.form),
			Class::CultureAdvisor(part) => Some(&part.advisor.form),
			Class::DomesticAdvisor(part) => Some(&part.advisor.form),
			Class::ForeignAdvisor(part) => Some(&part.advisor.form),
			Class::MilitaryAdvisor(part) => Some(&part.advisor.form),
			Class::SorenAdvisor(part) => Some(&part.advisor.form),
			Class::TechChooser(part) => Some(&part.advisor.form),
			Class::TradeAdvisor(part) => Some(&part.advisor.form),
			Class::AdvisorWindow(part) => Some(&part.form),
			Class::CityView(part) => Some(&part.form),
			Class::PreferencesWindow(part) => Some(&part.form),
			Class::CampaignRecordWindow(part) => Some(&part.form),
			Class::CheckBox(part) => Some(&part.form),
			Class::SpriteBox(part) => Some(&part.form),
			Class::CityManagementWindow(part) => Some(&part.form),
			Class::Civilopedia(part) => Some(&part.form),
			Class::PullDown(part) => Some(&part.form),
			Class::Civ3PullDown(part) => Some(&part.context_menu.form),
			Class::BaseButton(part) => Some(&part.form),
			Class::FlatButton(part) => Some(&part.control.form),
			Class::ProductionButton(part) => Some(&part.button.control.form),
			Class::CommandButton(part) => Some(&part.button.control.form),
			Class::Credits(part) => Some(&part.form),
			Class::MultiDebug(part) => Some(&part.form),
			Class::Demographics(part) => Some(&part.form),
			Class::DiplomacyWindow(part) => Some(&part.form),
			Class::EraSplash(part) => Some(&part.form),
			Class::EspionageWindow(part) => Some(&part.form),
			Class::AlphaSave(part) => Some(&part.form),
			Class::GameSpyWindow(part) => Some(&part.form),
			Class::NetStagingWindow(part) => Some(&part.form),
			Class::Governor(part) => Some(&part.form),
			Class::HallOfFame(part) => Some(&part.form),
			Class::ListBox(part) => Some(&part.form),
			Class::ComboBoxListBox(part) => Some(&part.list_box.form),
			Class::Dialogs(part) => Some(&part.list_box.form),
			Class::ClickOnlyListBox(part) => Some(&part.list_box.form),
			Class::CityWindowListBox(part) => Some(&part.tagged_list_box.list_box.form),
			Class::ImprovementList(part) => Some(&part.city_list.tagged_list_box.list_box.form),
			Class::ProductionList(part) => Some(&part.city_list.tagged_list_box.list_box.form),
			Class::GameInterface(part) => Some(&part.form),
			Class::Console(part) => Some(&part.form),
			Class::FiltersWindow(part) => Some(&part.form),
			Class::ConnectionWindow(part) => Some(&part.form),
			Class::NetLobbyWindow(part) => Some(&part.form),
			Class::NetSetupWindow(part) => Some(&part.form),
			Class::LinkLossWindow(part) => Some(&part.form),
			Class::PalaceView(part) => Some(&part.form),
			Class::ComboBoxTopBar(part) => Some(&part.form),
			Class::PlayerSetup(part) => Some(&part.form),
			Class::BasePopup(part) => Some(&part.form),
			Class::GamePopup(part) => Some(&part.popup.form),
			Class::MainMenu(part) => Some(&part.game_popup.popup.form),
			Class::GreatBooksPopup(part) => Some(&part.game_popup.popup.form),
			Class::SessionBeginWaitPopup(part) => Some(&part.game_popup.popup.form),
			Class::AdvisorMessagePopup(part) => Some(&part.game_popup.popup.form),
			Class::TutorialPopup(part) => Some(&part.game_popup.popup.form),
			Class::ComboBoxListPopup(part) => Some(&part.popup.form),
			Class::ProgressBar(part) => Some(&part.form),
			Class::RadioButton(part) => Some(&part.form),
			Class::RankView(part) => Some(&part.form),
			Class::RemasterSettingsDialog(part) => Some(&part.form),
			Class::ReplayScreen(part) => Some(&part.form),
			Class::ScenarioScreen(part) => Some(&part.form),
			Class::ScrollBar(part) => Some(&part.form),
			Class::SpaceShipView(part) => Some(&part.form),
			Class::EditBox(part) => Some(&part.form),
			Class::EditGroup(part) => Some(&part.form),
			Class::TileStatsWindow(part) => Some(&part.form),
			Class::FinancesAdvisor(part) => Some(&part.form),
			Class::VictoryScreen(part) => Some(&part.form),
			Class::HistographView(part) => Some(&part.form),
			Class::WonderSplash(part) => Some(&part.form),
			Class::WonderWindow(part) => Some(&part.form),
			Class::WorldSetup(part) => Some(&part.form),
			_ => None,
		}
	}
	fn of_mut(class: &mut Class) -> Option<&mut Self> {
		match class {
			Class::GraphicWindow(part) => Some(&mut **part),
			Class::AdvisorChild(part) => Some(&mut part.form),
			Class::CultureAdvisor(part) => Some(&mut part.advisor.form),
			Class::DomesticAdvisor(part) => Some(&mut part.advisor.form),
			Class::ForeignAdvisor(part) => Some(&mut part.advisor.form),
			Class::MilitaryAdvisor(part) => Some(&mut part.advisor.form),
			Class::SorenAdvisor(part) => Some(&mut part.advisor.form),
			Class::TechChooser(part) => Some(&mut part.advisor.form),
			Class::TradeAdvisor(part) => Some(&mut part.advisor.form),
			Class::AdvisorWindow(part) => Some(&mut part.form),
			Class::CityView(part) => Some(&mut part.form),
			Class::PreferencesWindow(part) => Some(&mut part.form),
			Class::CampaignRecordWindow(part) => Some(&mut part.form),
			Class::CheckBox(part) => Some(&mut part.form),
			Class::SpriteBox(part) => Some(&mut part.form),
			Class::CityManagementWindow(part) => Some(&mut part.form),
			Class::Civilopedia(part) => Some(&mut part.form),
			Class::PullDown(part) => Some(&mut part.form),
			Class::Civ3PullDown(part) => Some(&mut part.context_menu.form),
			Class::BaseButton(part) => Some(&mut part.form),
			Class::FlatButton(part) => Some(&mut part.control.form),
			Class::ProductionButton(part) => Some(&mut part.button.control.form),
			Class::CommandButton(part) => Some(&mut part.button.control.form),
			Class::Credits(part) => Some(&mut part.form),
			Class::MultiDebug(part) => Some(&mut part.form),
			Class::Demographics(part) => Some(&mut part.form),
			Class::DiplomacyWindow(part) => Some(&mut part.form),
			Class::EraSplash(part) => Some(&mut part.form),
			Class::EspionageWindow(part) => Some(&mut part.form),
			Class::AlphaSave(part) => Some(&mut part.form),
			Class::GameSpyWindow(part) => Some(&mut part.form),
			Class::NetStagingWindow(part) => Some(&mut part.form),
			Class::Governor(part) => Some(&mut part.form),
			Class::HallOfFame(part) => Some(&mut part.form),
			Class::ListBox(part) => Some(&mut part.form),
			Class::ComboBoxListBox(part) => Some(&mut part.list_box.form),
			Class::Dialogs(part) => Some(&mut part.list_box.form),
			Class::ClickOnlyListBox(part) => Some(&mut part.list_box.form),
			Class::CityWindowListBox(part) => Some(&mut part.tagged_list_box.list_box.form),
			Class::ImprovementList(part) => Some(&mut part.city_list.tagged_list_box.list_box.form),
			Class::ProductionList(part) => Some(&mut part.city_list.tagged_list_box.list_box.form),
			Class::GameInterface(part) => Some(&mut part.form),
			Class::Console(part) => Some(&mut part.form),
			Class::FiltersWindow(part) => Some(&mut part.form),
			Class::ConnectionWindow(part) => Some(&mut part.form),
			Class::NetLobbyWindow(part) => Some(&mut part.form),
			Class::NetSetupWindow(part) => Some(&mut part.form),
			Class::LinkLossWindow(part) => Some(&mut part.form),
			Class::PalaceView(part) => Some(&mut part.form),
			Class::ComboBoxTopBar(part) => Some(&mut part.form),
			Class::PlayerSetup(part) => Some(&mut part.form),
			Class::BasePopup(part) => Some(&mut part.form),
			Class::GamePopup(part) => Some(&mut part.popup.form),
			Class::MainMenu(part) => Some(&mut part.game_popup.popup.form),
			Class::GreatBooksPopup(part) => Some(&mut part.game_popup.popup.form),
			Class::SessionBeginWaitPopup(part) => Some(&mut part.game_popup.popup.form),
			Class::AdvisorMessagePopup(part) => Some(&mut part.game_popup.popup.form),
			Class::TutorialPopup(part) => Some(&mut part.game_popup.popup.form),
			Class::ComboBoxListPopup(part) => Some(&mut part.popup.form),
			Class::ProgressBar(part) => Some(&mut part.form),
			Class::RadioButton(part) => Some(&mut part.form),
			Class::RankView(part) => Some(&mut part.form),
			Class::RemasterSettingsDialog(part) => Some(&mut part.form),
			Class::ReplayScreen(part) => Some(&mut part.form),
			Class::ScenarioScreen(part) => Some(&mut part.form),
			Class::ScrollBar(part) => Some(&mut part.form),
			Class::SpaceShipView(part) => Some(&mut part.form),
			Class::EditBox(part) => Some(&mut part.form),
			Class::EditGroup(part) => Some(&mut part.form),
			Class::TileStatsWindow(part) => Some(&mut part.form),
			Class::FinancesAdvisor(part) => Some(&mut part.form),
			Class::VictoryScreen(part) => Some(&mut part.form),
			Class::HistographView(part) => Some(&mut part.form),
			Class::WonderSplash(part) => Some(&mut part.form),
			Class::WonderWindow(part) => Some(&mut part.form),
			Class::WorldSetup(part) => Some(&mut part.form),
			_ => None,
		}
	}
	fn boxed(self) -> Class {
		Class::GraphicWindow(Box::new(self))
	}
}

impl Part for AdvisorChild {
	fn of(class: &Class) -> Option<&Self> {
		match class {
			Class::AdvisorChild(part) => Some(&**part),
			Class::CultureAdvisor(part) => Some(&part.advisor),
			Class::DomesticAdvisor(part) => Some(&part.advisor),
			Class::ForeignAdvisor(part) => Some(&part.advisor),
			Class::MilitaryAdvisor(part) => Some(&part.advisor),
			Class::SorenAdvisor(part) => Some(&part.advisor),
			Class::TechChooser(part) => Some(&part.advisor),
			Class::TradeAdvisor(part) => Some(&part.advisor),
			_ => None,
		}
	}
	fn of_mut(class: &mut Class) -> Option<&mut Self> {
		match class {
			Class::AdvisorChild(part) => Some(&mut **part),
			Class::CultureAdvisor(part) => Some(&mut part.advisor),
			Class::DomesticAdvisor(part) => Some(&mut part.advisor),
			Class::ForeignAdvisor(part) => Some(&mut part.advisor),
			Class::MilitaryAdvisor(part) => Some(&mut part.advisor),
			Class::SorenAdvisor(part) => Some(&mut part.advisor),
			Class::TechChooser(part) => Some(&mut part.advisor),
			Class::TradeAdvisor(part) => Some(&mut part.advisor),
			_ => None,
		}
	}
	fn boxed(self) -> Class {
		Class::AdvisorChild(Box::new(self))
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

impl Part for SorenAdvisor {
	fn of(class: &Class) -> Option<&Self> {
		match class {
			Class::SorenAdvisor(part) => Some(&**part),
			_ => None,
		}
	}
	fn of_mut(class: &mut Class) -> Option<&mut Self> {
		match class {
			Class::SorenAdvisor(part) => Some(&mut **part),
			_ => None,
		}
	}
	fn boxed(self) -> Class {
		Class::SorenAdvisor(Box::new(self))
	}
}

impl Part for TechChooser {
	fn of(class: &Class) -> Option<&Self> {
		match class {
			Class::TechChooser(part) => Some(&**part),
			_ => None,
		}
	}
	fn of_mut(class: &mut Class) -> Option<&mut Self> {
		match class {
			Class::TechChooser(part) => Some(&mut **part),
			_ => None,
		}
	}
	fn boxed(self) -> Class {
		Class::TechChooser(Box::new(self))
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

impl Part for AdvisorWindow {
	fn of(class: &Class) -> Option<&Self> {
		match class {
			Class::AdvisorWindow(part) => Some(&**part),
			_ => None,
		}
	}
	fn of_mut(class: &mut Class) -> Option<&mut Self> {
		match class {
			Class::AdvisorWindow(part) => Some(&mut **part),
			_ => None,
		}
	}
	fn boxed(self) -> Class {
		Class::AdvisorWindow(Box::new(self))
	}
}

impl Part for CityView {
	fn of(class: &Class) -> Option<&Self> {
		match class {
			Class::CityView(part) => Some(&**part),
			_ => None,
		}
	}
	fn of_mut(class: &mut Class) -> Option<&mut Self> {
		match class {
			Class::CityView(part) => Some(&mut **part),
			_ => None,
		}
	}
	fn boxed(self) -> Class {
		Class::CityView(Box::new(self))
	}
}

impl Part for PreferencesWindow {
	fn of(class: &Class) -> Option<&Self> {
		match class {
			Class::PreferencesWindow(part) => Some(&**part),
			_ => None,
		}
	}
	fn of_mut(class: &mut Class) -> Option<&mut Self> {
		match class {
			Class::PreferencesWindow(part) => Some(&mut **part),
			_ => None,
		}
	}
	fn boxed(self) -> Class {
		Class::PreferencesWindow(Box::new(self))
	}
}

impl Part for CampaignRecordWindow {
	fn of(class: &Class) -> Option<&Self> {
		match class {
			Class::CampaignRecordWindow(part) => Some(&**part),
			_ => None,
		}
	}
	fn of_mut(class: &mut Class) -> Option<&mut Self> {
		match class {
			Class::CampaignRecordWindow(part) => Some(&mut **part),
			_ => None,
		}
	}
	fn boxed(self) -> Class {
		Class::CampaignRecordWindow(Box::new(self))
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

impl Part for SpriteBox {
	fn of(class: &Class) -> Option<&Self> {
		match class {
			Class::SpriteBox(part) => Some(&**part),
			_ => None,
		}
	}
	fn of_mut(class: &mut Class) -> Option<&mut Self> {
		match class {
			Class::SpriteBox(part) => Some(&mut **part),
			_ => None,
		}
	}
	fn boxed(self) -> Class {
		Class::SpriteBox(Box::new(self))
	}
}

impl Part for CityManagementWindow {
	fn of(class: &Class) -> Option<&Self> {
		match class {
			Class::CityManagementWindow(part) => Some(&**part),
			_ => None,
		}
	}
	fn of_mut(class: &mut Class) -> Option<&mut Self> {
		match class {
			Class::CityManagementWindow(part) => Some(&mut **part),
			_ => None,
		}
	}
	fn boxed(self) -> Class {
		Class::CityManagementWindow(Box::new(self))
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

impl Part for PullDown {
	fn of(class: &Class) -> Option<&Self> {
		match class {
			Class::PullDown(part) => Some(&**part),
			Class::Civ3PullDown(part) => Some(&part.context_menu),
			_ => None,
		}
	}
	fn of_mut(class: &mut Class) -> Option<&mut Self> {
		match class {
			Class::PullDown(part) => Some(&mut **part),
			Class::Civ3PullDown(part) => Some(&mut part.context_menu),
			_ => None,
		}
	}
	fn boxed(self) -> Class {
		Class::PullDown(Box::new(self))
	}
}

impl Part for Civ3PullDown {
	fn of(class: &Class) -> Option<&Self> {
		match class {
			Class::Civ3PullDown(part) => Some(&**part),
			_ => None,
		}
	}
	fn of_mut(class: &mut Class) -> Option<&mut Self> {
		match class {
			Class::Civ3PullDown(part) => Some(&mut **part),
			_ => None,
		}
	}
	fn boxed(self) -> Class {
		Class::Civ3PullDown(Box::new(self))
	}
}

impl Part for BaseButton {
	fn of(class: &Class) -> Option<&Self> {
		match class {
			Class::BaseButton(part) => Some(&**part),
			Class::FlatButton(part) => Some(&part.control),
			Class::ProductionButton(part) => Some(&part.button.control),
			Class::CommandButton(part) => Some(&part.button.control),
			_ => None,
		}
	}
	fn of_mut(class: &mut Class) -> Option<&mut Self> {
		match class {
			Class::BaseButton(part) => Some(&mut **part),
			Class::FlatButton(part) => Some(&mut part.control),
			Class::ProductionButton(part) => Some(&mut part.button.control),
			Class::CommandButton(part) => Some(&mut part.button.control),
			_ => None,
		}
	}
	fn boxed(self) -> Class {
		Class::BaseButton(Box::new(self))
	}
}

impl Part for FlatButton {
	fn of(class: &Class) -> Option<&Self> {
		match class {
			Class::FlatButton(part) => Some(&**part),
			Class::ProductionButton(part) => Some(&part.button),
			Class::CommandButton(part) => Some(&part.button),
			_ => None,
		}
	}
	fn of_mut(class: &mut Class) -> Option<&mut Self> {
		match class {
			Class::FlatButton(part) => Some(&mut **part),
			Class::ProductionButton(part) => Some(&mut part.button),
			Class::CommandButton(part) => Some(&mut part.button),
			_ => None,
		}
	}
	fn boxed(self) -> Class {
		Class::FlatButton(Box::new(self))
	}
}

impl Part for ProductionButton {
	fn of(class: &Class) -> Option<&Self> {
		match class {
			Class::ProductionButton(part) => Some(&**part),
			_ => None,
		}
	}
	fn of_mut(class: &mut Class) -> Option<&mut Self> {
		match class {
			Class::ProductionButton(part) => Some(&mut **part),
			_ => None,
		}
	}
	fn boxed(self) -> Class {
		Class::ProductionButton(Box::new(self))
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

impl Part for MultiDebug {
	fn of(class: &Class) -> Option<&Self> {
		match class {
			Class::MultiDebug(part) => Some(&**part),
			_ => None,
		}
	}
	fn of_mut(class: &mut Class) -> Option<&mut Self> {
		match class {
			Class::MultiDebug(part) => Some(&mut **part),
			_ => None,
		}
	}
	fn boxed(self) -> Class {
		Class::MultiDebug(Box::new(self))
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

impl Part for DiplomacyWindow {
	fn of(class: &Class) -> Option<&Self> {
		match class {
			Class::DiplomacyWindow(part) => Some(&**part),
			_ => None,
		}
	}
	fn of_mut(class: &mut Class) -> Option<&mut Self> {
		match class {
			Class::DiplomacyWindow(part) => Some(&mut **part),
			_ => None,
		}
	}
	fn boxed(self) -> Class {
		Class::DiplomacyWindow(Box::new(self))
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

impl Part for EspionageWindow {
	fn of(class: &Class) -> Option<&Self> {
		match class {
			Class::EspionageWindow(part) => Some(&**part),
			_ => None,
		}
	}
	fn of_mut(class: &mut Class) -> Option<&mut Self> {
		match class {
			Class::EspionageWindow(part) => Some(&mut **part),
			_ => None,
		}
	}
	fn boxed(self) -> Class {
		Class::EspionageWindow(Box::new(self))
	}
}

impl Part for AlphaSave {
	fn of(class: &Class) -> Option<&Self> {
		match class {
			Class::AlphaSave(part) => Some(&**part),
			_ => None,
		}
	}
	fn of_mut(class: &mut Class) -> Option<&mut Self> {
		match class {
			Class::AlphaSave(part) => Some(&mut **part),
			_ => None,
		}
	}
	fn boxed(self) -> Class {
		Class::AlphaSave(Box::new(self))
	}
}

impl Part for GameSpyWindow {
	fn of(class: &Class) -> Option<&Self> {
		match class {
			Class::GameSpyWindow(part) => Some(&**part),
			_ => None,
		}
	}
	fn of_mut(class: &mut Class) -> Option<&mut Self> {
		match class {
			Class::GameSpyWindow(part) => Some(&mut **part),
			_ => None,
		}
	}
	fn boxed(self) -> Class {
		Class::GameSpyWindow(Box::new(self))
	}
}

impl Part for NetStagingWindow {
	fn of(class: &Class) -> Option<&Self> {
		match class {
			Class::NetStagingWindow(part) => Some(&**part),
			_ => None,
		}
	}
	fn of_mut(class: &mut Class) -> Option<&mut Self> {
		match class {
			Class::NetStagingWindow(part) => Some(&mut **part),
			_ => None,
		}
	}
	fn boxed(self) -> Class {
		Class::NetStagingWindow(Box::new(self))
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
			Class::ComboBoxListBox(part) => Some(&part.list_box),
			Class::Dialogs(part) => Some(&part.list_box),
			Class::ClickOnlyListBox(part) => Some(&part.list_box),
			Class::CityWindowListBox(part) => Some(&part.tagged_list_box.list_box),
			Class::ImprovementList(part) => Some(&part.city_list.tagged_list_box.list_box),
			Class::ProductionList(part) => Some(&part.city_list.tagged_list_box.list_box),
			_ => None,
		}
	}
	fn of_mut(class: &mut Class) -> Option<&mut Self> {
		match class {
			Class::ListBox(part) => Some(&mut **part),
			Class::ComboBoxListBox(part) => Some(&mut part.list_box),
			Class::Dialogs(part) => Some(&mut part.list_box),
			Class::ClickOnlyListBox(part) => Some(&mut part.list_box),
			Class::CityWindowListBox(part) => Some(&mut part.tagged_list_box.list_box),
			Class::ImprovementList(part) => Some(&mut part.city_list.tagged_list_box.list_box),
			Class::ProductionList(part) => Some(&mut part.city_list.tagged_list_box.list_box),
			_ => None,
		}
	}
	fn boxed(self) -> Class {
		Class::ListBox(Box::new(self))
	}
}

impl Part for ComboBoxListBox {
	fn of(class: &Class) -> Option<&Self> {
		match class {
			Class::ComboBoxListBox(part) => Some(&**part),
			_ => None,
		}
	}
	fn of_mut(class: &mut Class) -> Option<&mut Self> {
		match class {
			Class::ComboBoxListBox(part) => Some(&mut **part),
			_ => None,
		}
	}
	fn boxed(self) -> Class {
		Class::ComboBoxListBox(Box::new(self))
	}
}

impl Part for Dialogs {
	fn of(class: &Class) -> Option<&Self> {
		match class {
			Class::Dialogs(part) => Some(&**part),
			_ => None,
		}
	}
	fn of_mut(class: &mut Class) -> Option<&mut Self> {
		match class {
			Class::Dialogs(part) => Some(&mut **part),
			_ => None,
		}
	}
	fn boxed(self) -> Class {
		Class::Dialogs(Box::new(self))
	}
}

impl Part for ClickOnlyListBox {
	fn of(class: &Class) -> Option<&Self> {
		match class {
			Class::ClickOnlyListBox(part) => Some(&**part),
			Class::CityWindowListBox(part) => Some(&part.tagged_list_box),
			Class::ImprovementList(part) => Some(&part.city_list.tagged_list_box),
			Class::ProductionList(part) => Some(&part.city_list.tagged_list_box),
			_ => None,
		}
	}
	fn of_mut(class: &mut Class) -> Option<&mut Self> {
		match class {
			Class::ClickOnlyListBox(part) => Some(&mut **part),
			Class::CityWindowListBox(part) => Some(&mut part.tagged_list_box),
			Class::ImprovementList(part) => Some(&mut part.city_list.tagged_list_box),
			Class::ProductionList(part) => Some(&mut part.city_list.tagged_list_box),
			_ => None,
		}
	}
	fn boxed(self) -> Class {
		Class::ClickOnlyListBox(Box::new(self))
	}
}

impl Part for CityWindowListBox {
	fn of(class: &Class) -> Option<&Self> {
		match class {
			Class::CityWindowListBox(part) => Some(&**part),
			Class::ImprovementList(part) => Some(&part.city_list),
			Class::ProductionList(part) => Some(&part.city_list),
			_ => None,
		}
	}
	fn of_mut(class: &mut Class) -> Option<&mut Self> {
		match class {
			Class::CityWindowListBox(part) => Some(&mut **part),
			Class::ImprovementList(part) => Some(&mut part.city_list),
			Class::ProductionList(part) => Some(&mut part.city_list),
			_ => None,
		}
	}
	fn boxed(self) -> Class {
		Class::CityWindowListBox(Box::new(self))
	}
}

impl Part for ImprovementList {
	fn of(class: &Class) -> Option<&Self> {
		match class {
			Class::ImprovementList(part) => Some(&**part),
			_ => None,
		}
	}
	fn of_mut(class: &mut Class) -> Option<&mut Self> {
		match class {
			Class::ImprovementList(part) => Some(&mut **part),
			_ => None,
		}
	}
	fn boxed(self) -> Class {
		Class::ImprovementList(Box::new(self))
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

impl Part for GameInterface {
	fn of(class: &Class) -> Option<&Self> {
		match class {
			Class::GameInterface(part) => Some(&**part),
			_ => None,
		}
	}
	fn of_mut(class: &mut Class) -> Option<&mut Self> {
		match class {
			Class::GameInterface(part) => Some(&mut **part),
			_ => None,
		}
	}
	fn boxed(self) -> Class {
		Class::GameInterface(Box::new(self))
	}
}

impl Part for Console {
	fn of(class: &Class) -> Option<&Self> {
		match class {
			Class::Console(part) => Some(&**part),
			_ => None,
		}
	}
	fn of_mut(class: &mut Class) -> Option<&mut Self> {
		match class {
			Class::Console(part) => Some(&mut **part),
			_ => None,
		}
	}
	fn boxed(self) -> Class {
		Class::Console(Box::new(self))
	}
}

impl Part for FiltersWindow {
	fn of(class: &Class) -> Option<&Self> {
		match class {
			Class::FiltersWindow(part) => Some(&**part),
			_ => None,
		}
	}
	fn of_mut(class: &mut Class) -> Option<&mut Self> {
		match class {
			Class::FiltersWindow(part) => Some(&mut **part),
			_ => None,
		}
	}
	fn boxed(self) -> Class {
		Class::FiltersWindow(Box::new(self))
	}
}

impl Part for ConnectionWindow {
	fn of(class: &Class) -> Option<&Self> {
		match class {
			Class::ConnectionWindow(part) => Some(&**part),
			_ => None,
		}
	}
	fn of_mut(class: &mut Class) -> Option<&mut Self> {
		match class {
			Class::ConnectionWindow(part) => Some(&mut **part),
			_ => None,
		}
	}
	fn boxed(self) -> Class {
		Class::ConnectionWindow(Box::new(self))
	}
}

impl Part for NetLobbyWindow {
	fn of(class: &Class) -> Option<&Self> {
		match class {
			Class::NetLobbyWindow(part) => Some(&**part),
			_ => None,
		}
	}
	fn of_mut(class: &mut Class) -> Option<&mut Self> {
		match class {
			Class::NetLobbyWindow(part) => Some(&mut **part),
			_ => None,
		}
	}
	fn boxed(self) -> Class {
		Class::NetLobbyWindow(Box::new(self))
	}
}

impl Part for NetSetupWindow {
	fn of(class: &Class) -> Option<&Self> {
		match class {
			Class::NetSetupWindow(part) => Some(&**part),
			_ => None,
		}
	}
	fn of_mut(class: &mut Class) -> Option<&mut Self> {
		match class {
			Class::NetSetupWindow(part) => Some(&mut **part),
			_ => None,
		}
	}
	fn boxed(self) -> Class {
		Class::NetSetupWindow(Box::new(self))
	}
}

impl Part for LinkLossWindow {
	fn of(class: &Class) -> Option<&Self> {
		match class {
			Class::LinkLossWindow(part) => Some(&**part),
			_ => None,
		}
	}
	fn of_mut(class: &mut Class) -> Option<&mut Self> {
		match class {
			Class::LinkLossWindow(part) => Some(&mut **part),
			_ => None,
		}
	}
	fn boxed(self) -> Class {
		Class::LinkLossWindow(Box::new(self))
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

impl Part for ComboBoxTopBar {
	fn of(class: &Class) -> Option<&Self> {
		match class {
			Class::ComboBoxTopBar(part) => Some(&**part),
			_ => None,
		}
	}
	fn of_mut(class: &mut Class) -> Option<&mut Self> {
		match class {
			Class::ComboBoxTopBar(part) => Some(&mut **part),
			_ => None,
		}
	}
	fn boxed(self) -> Class {
		Class::ComboBoxTopBar(Box::new(self))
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

impl Part for BasePopup {
	fn of(class: &Class) -> Option<&Self> {
		match class {
			Class::BasePopup(part) => Some(&**part),
			Class::GamePopup(part) => Some(&part.popup),
			Class::MainMenu(part) => Some(&part.game_popup.popup),
			Class::GreatBooksPopup(part) => Some(&part.game_popup.popup),
			Class::SessionBeginWaitPopup(part) => Some(&part.game_popup.popup),
			Class::AdvisorMessagePopup(part) => Some(&part.game_popup.popup),
			Class::TutorialPopup(part) => Some(&part.game_popup.popup),
			Class::ComboBoxListPopup(part) => Some(&part.popup),
			_ => None,
		}
	}
	fn of_mut(class: &mut Class) -> Option<&mut Self> {
		match class {
			Class::BasePopup(part) => Some(&mut **part),
			Class::GamePopup(part) => Some(&mut part.popup),
			Class::MainMenu(part) => Some(&mut part.game_popup.popup),
			Class::GreatBooksPopup(part) => Some(&mut part.game_popup.popup),
			Class::SessionBeginWaitPopup(part) => Some(&mut part.game_popup.popup),
			Class::AdvisorMessagePopup(part) => Some(&mut part.game_popup.popup),
			Class::TutorialPopup(part) => Some(&mut part.game_popup.popup),
			Class::ComboBoxListPopup(part) => Some(&mut part.popup),
			_ => None,
		}
	}
	fn boxed(self) -> Class {
		Class::BasePopup(Box::new(self))
	}
}

impl Part for GamePopup {
	fn of(class: &Class) -> Option<&Self> {
		match class {
			Class::GamePopup(part) => Some(&**part),
			Class::MainMenu(part) => Some(&part.game_popup),
			Class::GreatBooksPopup(part) => Some(&part.game_popup),
			Class::SessionBeginWaitPopup(part) => Some(&part.game_popup),
			Class::AdvisorMessagePopup(part) => Some(&part.game_popup),
			Class::TutorialPopup(part) => Some(&part.game_popup),
			_ => None,
		}
	}
	fn of_mut(class: &mut Class) -> Option<&mut Self> {
		match class {
			Class::GamePopup(part) => Some(&mut **part),
			Class::MainMenu(part) => Some(&mut part.game_popup),
			Class::GreatBooksPopup(part) => Some(&mut part.game_popup),
			Class::SessionBeginWaitPopup(part) => Some(&mut part.game_popup),
			Class::AdvisorMessagePopup(part) => Some(&mut part.game_popup),
			Class::TutorialPopup(part) => Some(&mut part.game_popup),
			_ => None,
		}
	}
	fn boxed(self) -> Class {
		Class::GamePopup(Box::new(self))
	}
}

impl Part for MainMenu {
	fn of(class: &Class) -> Option<&Self> {
		match class {
			Class::MainMenu(part) => Some(&**part),
			_ => None,
		}
	}
	fn of_mut(class: &mut Class) -> Option<&mut Self> {
		match class {
			Class::MainMenu(part) => Some(&mut **part),
			_ => None,
		}
	}
	fn boxed(self) -> Class {
		Class::MainMenu(Box::new(self))
	}
}

impl Part for GreatBooksPopup {
	fn of(class: &Class) -> Option<&Self> {
		match class {
			Class::GreatBooksPopup(part) => Some(&**part),
			_ => None,
		}
	}
	fn of_mut(class: &mut Class) -> Option<&mut Self> {
		match class {
			Class::GreatBooksPopup(part) => Some(&mut **part),
			_ => None,
		}
	}
	fn boxed(self) -> Class {
		Class::GreatBooksPopup(Box::new(self))
	}
}

impl Part for SessionBeginWaitPopup {
	fn of(class: &Class) -> Option<&Self> {
		match class {
			Class::SessionBeginWaitPopup(part) => Some(&**part),
			_ => None,
		}
	}
	fn of_mut(class: &mut Class) -> Option<&mut Self> {
		match class {
			Class::SessionBeginWaitPopup(part) => Some(&mut **part),
			_ => None,
		}
	}
	fn boxed(self) -> Class {
		Class::SessionBeginWaitPopup(Box::new(self))
	}
}

impl Part for AdvisorMessagePopup {
	fn of(class: &Class) -> Option<&Self> {
		match class {
			Class::AdvisorMessagePopup(part) => Some(&**part),
			_ => None,
		}
	}
	fn of_mut(class: &mut Class) -> Option<&mut Self> {
		match class {
			Class::AdvisorMessagePopup(part) => Some(&mut **part),
			_ => None,
		}
	}
	fn boxed(self) -> Class {
		Class::AdvisorMessagePopup(Box::new(self))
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

impl Part for ComboBoxListPopup {
	fn of(class: &Class) -> Option<&Self> {
		match class {
			Class::ComboBoxListPopup(part) => Some(&**part),
			_ => None,
		}
	}
	fn of_mut(class: &mut Class) -> Option<&mut Self> {
		match class {
			Class::ComboBoxListPopup(part) => Some(&mut **part),
			_ => None,
		}
	}
	fn boxed(self) -> Class {
		Class::ComboBoxListPopup(Box::new(self))
	}
}

impl Part for ProgressBar {
	fn of(class: &Class) -> Option<&Self> {
		match class {
			Class::ProgressBar(part) => Some(&**part),
			_ => None,
		}
	}
	fn of_mut(class: &mut Class) -> Option<&mut Self> {
		match class {
			Class::ProgressBar(part) => Some(&mut **part),
			_ => None,
		}
	}
	fn boxed(self) -> Class {
		Class::ProgressBar(Box::new(self))
	}
}

impl Part for RadioButton {
	fn of(class: &Class) -> Option<&Self> {
		match class {
			Class::RadioButton(part) => Some(&**part),
			_ => None,
		}
	}
	fn of_mut(class: &mut Class) -> Option<&mut Self> {
		match class {
			Class::RadioButton(part) => Some(&mut **part),
			_ => None,
		}
	}
	fn boxed(self) -> Class {
		Class::RadioButton(Box::new(self))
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

impl Part for SpaceShipView {
	fn of(class: &Class) -> Option<&Self> {
		match class {
			Class::SpaceShipView(part) => Some(&**part),
			_ => None,
		}
	}
	fn of_mut(class: &mut Class) -> Option<&mut Self> {
		match class {
			Class::SpaceShipView(part) => Some(&mut **part),
			_ => None,
		}
	}
	fn boxed(self) -> Class {
		Class::SpaceShipView(Box::new(self))
	}
}

impl Part for EditBox {
	fn of(class: &Class) -> Option<&Self> {
		match class {
			Class::EditBox(part) => Some(&**part),
			_ => None,
		}
	}
	fn of_mut(class: &mut Class) -> Option<&mut Self> {
		match class {
			Class::EditBox(part) => Some(&mut **part),
			_ => None,
		}
	}
	fn boxed(self) -> Class {
		Class::EditBox(Box::new(self))
	}
}

impl Part for EditGroup {
	fn of(class: &Class) -> Option<&Self> {
		match class {
			Class::EditGroup(part) => Some(&**part),
			_ => None,
		}
	}
	fn of_mut(class: &mut Class) -> Option<&mut Self> {
		match class {
			Class::EditGroup(part) => Some(&mut **part),
			_ => None,
		}
	}
	fn boxed(self) -> Class {
		Class::EditGroup(Box::new(self))
	}
}

impl Part for TileStatsWindow {
	fn of(class: &Class) -> Option<&Self> {
		match class {
			Class::TileStatsWindow(part) => Some(&**part),
			_ => None,
		}
	}
	fn of_mut(class: &mut Class) -> Option<&mut Self> {
		match class {
			Class::TileStatsWindow(part) => Some(&mut **part),
			_ => None,
		}
	}
	fn boxed(self) -> Class {
		Class::TileStatsWindow(Box::new(self))
	}
}

impl Part for FinancesAdvisor {
	fn of(class: &Class) -> Option<&Self> {
		match class {
			Class::FinancesAdvisor(part) => Some(&**part),
			_ => None,
		}
	}
	fn of_mut(class: &mut Class) -> Option<&mut Self> {
		match class {
			Class::FinancesAdvisor(part) => Some(&mut **part),
			_ => None,
		}
	}
	fn boxed(self) -> Class {
		Class::FinancesAdvisor(Box::new(self))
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

impl Part for HistographView {
	fn of(class: &Class) -> Option<&Self> {
		match class {
			Class::HistographView(part) => Some(&**part),
			_ => None,
		}
	}
	fn of_mut(class: &mut Class) -> Option<&mut Self> {
		match class {
			Class::HistographView(part) => Some(&mut **part),
			_ => None,
		}
	}
	fn boxed(self) -> Class {
		Class::HistographView(Box::new(self))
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

impl Part for WonderWindow {
	fn of(class: &Class) -> Option<&Self> {
		match class {
			Class::WonderWindow(part) => Some(&**part),
			_ => None,
		}
	}
	fn of_mut(class: &mut Class) -> Option<&mut Self> {
		match class {
			Class::WonderWindow(part) => Some(&mut **part),
			_ => None,
		}
	}
	fn boxed(self) -> Class {
		Class::WonderWindow(Box::new(self))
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
