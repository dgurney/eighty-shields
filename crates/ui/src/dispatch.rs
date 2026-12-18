//! The windows' virtual calls: one function per virtual slot of `Window`, of
//! a form's `Buffer`, of a window's list part, and of the classes that add
//! slots (`AdvisorChild`, `DiplomacyWindow`, `ListBox`, `BasePopup`). Each matches the
//! window's class and calls the definition that the class's original vtable
//! holds in the slot: the class's own, or the nearest base's. A definition is
//! an associated function of its class's data struct
//! (`Console::on_redraw(cx, id)`), in the module that defines it, so calling
//! it by name is the original's qualified call (`GraphicWindow::paint()`) and
//! calling the slot here is the virtual one (`window->on_redraw()`).
//!
//! A class's override is written in the class's module and routed here, in
//! the slot's match, to the classes whose vtables hold it.

use civ3_engine::pcx::Buffer;
use civ3_engine::regions::{UiRect, WindowId};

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
use crate::city_form::{
	CityManagementWindow, CityWindowListBox, ImprovementList, ProductionButton,
};
use crate::civilopedia::Civilopedia;
use crate::context_menu::PullDown;
use crate::controls::{BaseButton, FlatButton};
use crate::credits::Credits;
use crate::diplomacy_form::DiplomacyWindow;
use crate::drop_list::ComboBoxListBox;
use crate::edit_group::EditGroup;
use crate::end_screens::{RankView, VictoryScreen};
use crate::engine::form::{GraphicWindow, ModalPoll, SurfaceAt, Window};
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
use crate::main_screen::{Console, GameInterface};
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
use crate::state::UiCx;
use crate::text_field::EditBox;
use crate::victory_status::HistographView;
use crate::windows::{ClassId, not_derived};
use crate::wonder_splash::WonderSplash;

/// `void delete_instance(uint32_t)` (slot 0x0).
pub fn delete_instance(cx: &mut UiCx<'_>, id: WindowId, free: bool) {
	match cx.ui.windows.class(id) {
		ClassId::Window => Window::delete_instance(cx, id, free),
		ClassId::GraphicWindow | ClassId::RemasterSettingsDialog => {
			GraphicWindow::delete_instance(cx, id, free)
		}
		ClassId::AdvisorChild => AdvisorChild::delete_instance(cx, id, free),
		ClassId::CultureAdvisor => CultureAdvisor::delete_instance(cx, id, free),
		ClassId::DomesticAdvisor => DomesticAdvisor::delete_instance(cx, id, free),
		ClassId::ForeignAdvisor => ForeignAdvisor::delete_instance(cx, id, free),
		ClassId::MilitaryAdvisor => MilitaryAdvisor::delete_instance(cx, id, free),
		ClassId::SorenAdvisor => SorenAdvisor::delete_instance(cx, id, free),
		ClassId::TechChooser => TechChooser::delete_instance(cx, id, free),
		ClassId::TradeAdvisor => TradeAdvisor::delete_instance(cx, id, free),
		ClassId::AdvisorWindow => AdvisorWindow::delete_instance(cx, id, free),
		ClassId::CityView => CityView::delete_instance(cx, id, free),
		ClassId::PreferencesWindow => PreferencesWindow::delete_instance(cx, id, free),
		ClassId::CampaignRecordWindow => CampaignRecordWindow::delete_instance(cx, id, free),
		ClassId::CheckBox => CheckBox::delete_instance(cx, id, free),
		ClassId::SpriteBox => SpriteBox::delete_instance(),
		ClassId::CityManagementWindow => CityManagementWindow::delete_instance(cx, id, free),
		ClassId::Civilopedia => Civilopedia::delete_instance(cx, id, free),
		ClassId::PullDown => PullDown::delete_instance(cx, id, free),
		ClassId::Civ3PullDown => Civ3PullDown::delete_instance(cx, id, free),
		ClassId::BaseButton => BaseButton::delete_instance(cx, id, free),
		ClassId::FlatButton | ClassId::CommandButton => FlatButton::delete_instance(cx, id, free),
		ClassId::ProductionButton => ProductionButton::delete_instance(cx, id, free),
		ClassId::Credits => Credits::delete_instance(cx, id, free),
		ClassId::MultiDebug => MultiDebug::delete_instance(cx, id, free),
		ClassId::Demographics => Demographics::delete_instance(cx, id, free),
		ClassId::DiplomacyWindow => DiplomacyWindow::delete_instance(cx, id, free),
		ClassId::EraSplash => EraSplash::delete_instance(cx, id, free),
		ClassId::EspionageWindow => EspionageWindow::delete_instance(cx, id, free),
		ClassId::AlphaSave => AlphaSave::delete_instance(cx, id, free),
		ClassId::GameSpyWindow => GameSpyWindow::delete_instance(cx, id, free),
		ClassId::NetStagingWindow => NetStagingWindow::delete_instance(cx, id, free),
		ClassId::Governor => Governor::delete_instance(cx, id, free),
		ClassId::HallOfFame => HallOfFame::delete_instance(cx, id, free),
		ClassId::ListBox => ListBox::delete_instance(cx, id, free),
		ClassId::ComboBoxListBox => ComboBoxListBox::delete_instance(cx, id, free),
		ClassId::Dialogs => Dialogs::delete_instance(cx, id, free),
		ClassId::ClickOnlyListBox => ClickOnlyListBox::delete_instance(cx, id, free),
		ClassId::CityWindowListBox | ClassId::ImprovementList | ClassId::ProductionList => {
			CityWindowListBox::delete_instance(cx, id, free)
		}
		ClassId::GameInterface => GameInterface::delete_instance(cx, id, free),
		ClassId::Console => Console::delete_instance(cx, id, free),
		ClassId::FiltersWindow => FiltersWindow::delete_instance(cx, id, free),
		ClassId::ConnectionWindow => ConnectionWindow::delete_instance(cx, id, free),
		ClassId::NetLobbyWindow => NetLobbyWindow::delete_instance(cx, id, free),
		ClassId::NetSetupWindow => NetSetupWindow::delete_instance(cx, id, free),
		ClassId::LinkLossWindow => LinkLossWindow::delete_instance(cx, id, free),
		ClassId::PalaceView => PalaceView::delete_instance(cx, id, free),
		ClassId::ComboBoxTopBar => ComboBoxTopBar::delete_instance(cx, id, free),
		ClassId::PlayerSetup => PlayerSetup::delete_instance(cx, id, free),
		ClassId::BasePopup => BasePopup::delete_instance(cx, id, free),
		ClassId::GamePopup => GamePopup::delete_instance(cx, id, free),
		ClassId::MainMenu => MainMenu::delete_instance(cx, id, free),
		ClassId::GreatBooksPopup => GreatBooksPopup::delete_instance(cx, id, free),
		ClassId::SessionBeginWaitPopup => SessionBeginWaitPopup::delete_instance(cx, id, free),
		ClassId::AdvisorMessagePopup => AdvisorMessagePopup::delete_instance(cx, id, free),
		ClassId::TutorialPopup => TutorialPopup::delete_instance(cx, id, free),
		ClassId::ComboBoxListPopup => ComboBoxListPopup::delete_instance(cx, id, free),
		ClassId::ProgressBar => ProgressBar::delete_instance(cx, id, free),
		ClassId::RadioButton => RadioButton::delete_instance(cx, id, free),
		ClassId::RankView => RankView::delete_instance(cx, id, free),
		ClassId::ReplayScreen => ReplayScreen::delete_instance(cx, id, free),
		ClassId::ScenarioScreen => ScenarioScreen::delete_instance(cx, id, free),
		ClassId::ScrollBar => ScrollBar::delete_instance(cx, id, free),
		ClassId::SpaceShipView => SpaceShipView::delete_instance(cx, id, free),
		ClassId::EditBox => EditBox::delete_instance(cx, id, free),
		ClassId::EditGroup => EditGroup::delete_instance(cx, id, free),
		ClassId::TileStatsWindow => TileStatsWindow::delete_instance(cx, id, free),
		ClassId::FinancesAdvisor => FinancesAdvisor::delete_instance(cx, id, free),
		ClassId::VictoryScreen => VictoryScreen::delete_instance(cx, id, free),
		ClassId::HistographView => HistographView::delete_instance(cx, id, free),
		ClassId::WonderSplash => WonderSplash::delete_instance(cx, id, free),
		ClassId::WonderWindow => WonderWindow::delete_instance(cx, id, free),
		ClassId::WorldSetup => WorldSetup::delete_instance(cx, id, free),
	}
}

/// `uint32_t attach_window(Window*)`.
pub fn attach_window(cx: &mut UiCx<'_>, id: WindowId, window: Option<WindowId>) -> u32 {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::GraphicWindow
		| ClassId::AdvisorWindow
		| ClassId::CityView
		| ClassId::PreferencesWindow
		| ClassId::CampaignRecordWindow
		| ClassId::CheckBox
		| ClassId::SpriteBox
		| ClassId::CityManagementWindow
		| ClassId::Civilopedia
		| ClassId::PullDown
		| ClassId::Civ3PullDown
		| ClassId::Credits
		| ClassId::MultiDebug
		| ClassId::Demographics
		| ClassId::EraSplash
		| ClassId::EspionageWindow
		| ClassId::AlphaSave
		| ClassId::GameSpyWindow
		| ClassId::NetStagingWindow
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::ComboBoxListBox
		| ClassId::ClickOnlyListBox
		| ClassId::CityWindowListBox
		| ClassId::ImprovementList
		| ClassId::ProductionList
		| ClassId::GameInterface
		| ClassId::Console
		| ClassId::FiltersWindow
		| ClassId::ConnectionWindow
		| ClassId::NetLobbyWindow
		| ClassId::NetSetupWindow
		| ClassId::LinkLossWindow
		| ClassId::PalaceView
		| ClassId::ComboBoxTopBar
		| ClassId::PlayerSetup
		| ClassId::ProgressBar
		| ClassId::RadioButton
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::SpaceShipView
		| ClassId::EditBox
		| ClassId::EditGroup
		| ClassId::TileStatsWindow
		| ClassId::VictoryScreen
		| ClassId::HistographView
		| ClassId::WonderSplash
		| ClassId::WonderWindow
		| ClassId::WorldSetup => Window::attach_window(),
		ClassId::AdvisorChild => AdvisorChild::attach_window(),
		ClassId::CultureAdvisor => CultureAdvisor::attach_window(cx, id),
		ClassId::DomesticAdvisor => DomesticAdvisor::attach_window(),
		ClassId::ForeignAdvisor => ForeignAdvisor::attach_window(),
		ClassId::MilitaryAdvisor => MilitaryAdvisor::attach_window(),
		ClassId::SorenAdvisor => SorenAdvisor::attach_window(),
		ClassId::TechChooser => TechChooser::attach_window(),
		ClassId::TradeAdvisor => TradeAdvisor::attach_window(),
		ClassId::BaseButton => BaseButton::attach_window(cx, id),
		ClassId::FlatButton | ClassId::ProductionButton | ClassId::CommandButton => {
			FlatButton::attach_window(cx, id)
		}
		ClassId::DiplomacyWindow => DiplomacyWindow::attach_window(cx, id, window),
		ClassId::Dialogs => Dialogs::attach_window(),
		ClassId::BasePopup | ClassId::ComboBoxListPopup => BasePopup::attach_window(),
		ClassId::GamePopup
		| ClassId::MainMenu
		| ClassId::GreatBooksPopup
		| ClassId::SessionBeginWaitPopup
		| ClassId::AdvisorMessagePopup
		| ClassId::TutorialPopup => GamePopup::attach_window(),
		ClassId::FinancesAdvisor => FinancesAdvisor::attach_window(),
	}
}

/// `Window* on_scroll_create()` (slot 0x18).
pub fn on_scroll_create(cx: &mut UiCx<'_>, id: WindowId) -> Option<WindowId> {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::GraphicWindow
		| ClassId::AdvisorChild
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::SorenAdvisor
		| ClassId::TechChooser
		| ClassId::TradeAdvisor
		| ClassId::AdvisorWindow
		| ClassId::CityView
		| ClassId::PreferencesWindow
		| ClassId::CampaignRecordWindow
		| ClassId::CheckBox
		| ClassId::SpriteBox
		| ClassId::CityManagementWindow
		| ClassId::Civilopedia
		| ClassId::PullDown
		| ClassId::Civ3PullDown
		| ClassId::BaseButton
		| ClassId::FlatButton
		| ClassId::ProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::MultiDebug
		| ClassId::Demographics
		| ClassId::DiplomacyWindow
		| ClassId::EraSplash
		| ClassId::EspionageWindow
		| ClassId::AlphaSave
		| ClassId::GameSpyWindow
		| ClassId::NetStagingWindow
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::GameInterface
		| ClassId::Console
		| ClassId::FiltersWindow
		| ClassId::ConnectionWindow
		| ClassId::NetLobbyWindow
		| ClassId::NetSetupWindow
		| ClassId::LinkLossWindow
		| ClassId::PalaceView
		| ClassId::ComboBoxTopBar
		| ClassId::PlayerSetup
		| ClassId::BasePopup
		| ClassId::GamePopup
		| ClassId::MainMenu
		| ClassId::GreatBooksPopup
		| ClassId::SessionBeginWaitPopup
		| ClassId::AdvisorMessagePopup
		| ClassId::TutorialPopup
		| ClassId::ComboBoxListPopup
		| ClassId::ProgressBar
		| ClassId::RadioButton
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::SpaceShipView
		| ClassId::EditBox
		| ClassId::EditGroup
		| ClassId::TileStatsWindow
		| ClassId::FinancesAdvisor
		| ClassId::VictoryScreen
		| ClassId::HistographView
		| ClassId::WonderSplash
		| ClassId::WonderWindow
		| ClassId::WorldSetup => Window::on_scroll_create(),
		ClassId::ListBox => ListBox::on_scroll_create(cx, id),
		ClassId::ComboBoxListBox => ComboBoxListBox::on_scroll_create(cx, id),
		ClassId::Dialogs => Dialogs::on_scroll_create(cx, id),
		ClassId::ClickOnlyListBox
		| ClassId::CityWindowListBox
		| ClassId::ImprovementList
		| ClassId::ProductionList => ClickOnlyListBox::on_scroll_create(cx, id),
	}
}

/// `Window* on_scroll_delete(Window*)` (slot 0x1c).
pub fn on_scroll_delete(
	cx: &mut UiCx<'_>,
	id: WindowId,
	scroll_bar: Option<WindowId>,
) -> Option<WindowId> {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::GraphicWindow
		| ClassId::AdvisorChild
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::SorenAdvisor
		| ClassId::TechChooser
		| ClassId::TradeAdvisor
		| ClassId::AdvisorWindow
		| ClassId::CityView
		| ClassId::PreferencesWindow
		| ClassId::CampaignRecordWindow
		| ClassId::CheckBox
		| ClassId::SpriteBox
		| ClassId::CityManagementWindow
		| ClassId::Civilopedia
		| ClassId::PullDown
		| ClassId::Civ3PullDown
		| ClassId::BaseButton
		| ClassId::FlatButton
		| ClassId::ProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::MultiDebug
		| ClassId::Demographics
		| ClassId::DiplomacyWindow
		| ClassId::EraSplash
		| ClassId::EspionageWindow
		| ClassId::AlphaSave
		| ClassId::GameSpyWindow
		| ClassId::NetStagingWindow
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::GameInterface
		| ClassId::Console
		| ClassId::FiltersWindow
		| ClassId::ConnectionWindow
		| ClassId::NetLobbyWindow
		| ClassId::NetSetupWindow
		| ClassId::LinkLossWindow
		| ClassId::PalaceView
		| ClassId::ComboBoxTopBar
		| ClassId::PlayerSetup
		| ClassId::BasePopup
		| ClassId::GamePopup
		| ClassId::MainMenu
		| ClassId::GreatBooksPopup
		| ClassId::SessionBeginWaitPopup
		| ClassId::AdvisorMessagePopup
		| ClassId::TutorialPopup
		| ClassId::ComboBoxListPopup
		| ClassId::ProgressBar
		| ClassId::RadioButton
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::SpaceShipView
		| ClassId::EditBox
		| ClassId::EditGroup
		| ClassId::TileStatsWindow
		| ClassId::FinancesAdvisor
		| ClassId::VictoryScreen
		| ClassId::HistographView
		| ClassId::WonderSplash
		| ClassId::WonderWindow
		| ClassId::WorldSetup => Window::on_scroll_delete(scroll_bar),
		ClassId::ListBox => ListBox::on_scroll_delete(cx, id, scroll_bar),
		ClassId::ComboBoxListBox => ComboBoxListBox::on_scroll_delete(cx, id, scroll_bar),
		ClassId::Dialogs => Dialogs::on_scroll_delete(cx, id, scroll_bar),
		ClassId::ClickOnlyListBox
		| ClassId::CityWindowListBox
		| ClassId::ImprovementList
		| ClassId::ProductionList => ClickOnlyListBox::on_scroll_delete(cx, id, scroll_bar),
	}
}

/// `uint32_t on_modal()` (slot 0x118).
pub fn on_modal(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::GraphicWindow
		| ClassId::CheckBox
		| ClassId::SpriteBox
		| ClassId::PullDown
		| ClassId::BaseButton
		| ClassId::FlatButton
		| ClassId::ProductionButton
		| ClassId::CommandButton
		| ClassId::MultiDebug
		| ClassId::AlphaSave
		| ClassId::ListBox
		| ClassId::ComboBoxListBox
		| ClassId::ClickOnlyListBox
		| ClassId::CityWindowListBox
		| ClassId::ImprovementList
		| ClassId::ProductionList
		| ClassId::GameInterface
		| ClassId::Console
		| ClassId::ComboBoxTopBar
		| ClassId::PlayerSetup
		| ClassId::ProgressBar
		| ClassId::RadioButton
		| ClassId::RankView
		| ClassId::ScrollBar
		| ClassId::EditBox
		| ClassId::EditGroup
		| ClassId::VictoryScreen
		| ClassId::WorldSetup => Window::on_modal(),
		ClassId::AdvisorChild | ClassId::SorenAdvisor | ClassId::TradeAdvisor => {
			AdvisorChild::on_modal(cx, id)
		}
		ClassId::CultureAdvisor => CultureAdvisor::on_modal(cx, id),
		ClassId::DomesticAdvisor => DomesticAdvisor::on_modal(cx, id),
		ClassId::ForeignAdvisor => ForeignAdvisor::on_modal(cx, id),
		ClassId::MilitaryAdvisor => MilitaryAdvisor::on_modal(cx, id),
		ClassId::TechChooser => TechChooser::on_modal(cx, id),
		ClassId::AdvisorWindow => AdvisorWindow::on_modal(cx, id),
		ClassId::CityView => CityView::on_modal(cx),
		ClassId::PreferencesWindow => PreferencesWindow::on_modal(cx, id),
		ClassId::CampaignRecordWindow => CampaignRecordWindow::on_modal(),
		ClassId::CityManagementWindow => CityManagementWindow::on_modal(cx, id),
		ClassId::Civilopedia => Civilopedia::on_modal(cx),
		ClassId::Civ3PullDown => Civ3PullDown::on_modal(cx),
		ClassId::Credits => Credits::on_modal(),
		ClassId::Demographics => Demographics::on_modal(cx),
		ClassId::DiplomacyWindow => DiplomacyWindow::on_modal(cx, id),
		ClassId::EraSplash => EraSplash::on_modal(cx, id),
		ClassId::EspionageWindow => EspionageWindow::on_modal(cx),
		ClassId::GameSpyWindow => GameSpyWindow::on_modal(cx, id),
		ClassId::NetStagingWindow => NetStagingWindow::on_modal(),
		ClassId::Governor => Governor::on_modal(cx),
		ClassId::HallOfFame => HallOfFame::on_modal(cx, id),
		ClassId::Dialogs => Dialogs::on_modal(),
		ClassId::FiltersWindow => FiltersWindow::on_modal(cx),
		ClassId::ConnectionWindow => ConnectionWindow::on_modal(cx, id),
		ClassId::NetLobbyWindow => NetLobbyWindow::on_modal(cx, id),
		ClassId::NetSetupWindow => NetSetupWindow::on_modal(cx, id),
		ClassId::LinkLossWindow => LinkLossWindow::on_modal(cx, id),
		ClassId::PalaceView => PalaceView::on_modal(cx),
		ClassId::BasePopup | ClassId::ComboBoxListPopup => BasePopup::on_modal(cx, id),
		ClassId::GamePopup
		| ClassId::MainMenu
		| ClassId::GreatBooksPopup
		| ClassId::SessionBeginWaitPopup
		| ClassId::AdvisorMessagePopup
		| ClassId::TutorialPopup => GamePopup::on_modal(cx, id),
		ClassId::RemasterSettingsDialog => RemasterSettingsDialog::on_modal(cx),
		ClassId::ReplayScreen => ReplayScreen::on_modal(cx, id),
		ClassId::ScenarioScreen => ScenarioScreen::on_modal(),
		ClassId::SpaceShipView => SpaceShipView::on_modal(cx),
		ClassId::TileStatsWindow => TileStatsWindow::on_modal(cx),
		ClassId::FinancesAdvisor => FinancesAdvisor::on_modal(),
		ClassId::HistographView => HistographView::on_modal(cx),
		ClassId::WonderSplash => WonderSplash::on_modal(cx, id),
		ClassId::WonderWindow => WonderWindow::on_modal(cx),
	}
}

/// `uint32_t on_mouse_wheel(int32_t, int32_t, int32_t)` (slot 0x64).
pub fn on_mouse_wheel(cx: &mut UiCx<'_>, id: WindowId, delta: i32, x: i32, y: i32) -> u32 {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::GraphicWindow
		| ClassId::AdvisorChild
		| ClassId::ForeignAdvisor
		| ClassId::SorenAdvisor
		| ClassId::TechChooser
		| ClassId::CityView
		| ClassId::PreferencesWindow
		| ClassId::CampaignRecordWindow
		| ClassId::CheckBox
		| ClassId::SpriteBox
		| ClassId::Civilopedia
		| ClassId::PullDown
		| ClassId::BaseButton
		| ClassId::FlatButton
		| ClassId::ProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::MultiDebug
		| ClassId::Demographics
		| ClassId::DiplomacyWindow
		| ClassId::EraSplash
		| ClassId::AlphaSave
		| ClassId::GameSpyWindow
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::GameInterface
		| ClassId::FiltersWindow
		| ClassId::ConnectionWindow
		| ClassId::LinkLossWindow
		| ClassId::PalaceView
		| ClassId::ComboBoxTopBar
		| ClassId::PlayerSetup
		| ClassId::BasePopup
		| ClassId::GamePopup
		| ClassId::MainMenu
		| ClassId::GreatBooksPopup
		| ClassId::SessionBeginWaitPopup
		| ClassId::AdvisorMessagePopup
		| ClassId::TutorialPopup
		| ClassId::ComboBoxListPopup
		| ClassId::ProgressBar
		| ClassId::RadioButton
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::SpaceShipView
		| ClassId::EditBox
		| ClassId::EditGroup
		| ClassId::TileStatsWindow
		| ClassId::FinancesAdvisor
		| ClassId::VictoryScreen
		| ClassId::WonderSplash => Window::on_mouse_wheel(),
		ClassId::WorldSetup => WorldSetup::on_mouse_wheel(cx, id, delta, x, y),
		ClassId::CultureAdvisor => CultureAdvisor::on_mouse_wheel(cx, id, delta, x),
		ClassId::DomesticAdvisor => DomesticAdvisor::on_mouse_wheel(cx, id, delta),
		ClassId::MilitaryAdvisor => MilitaryAdvisor::on_mouse_wheel(cx, id, delta, x, y),
		ClassId::TradeAdvisor => TradeAdvisor::on_mouse_wheel(cx, id, delta, x, y),
		ClassId::AdvisorWindow => AdvisorWindow::on_mouse_wheel(cx, id, delta, x, y),
		ClassId::CityManagementWindow => CityManagementWindow::on_mouse_wheel(cx, id, delta, x, y),
		ClassId::Civ3PullDown => Civ3PullDown::on_mouse_wheel(cx, id, delta),
		ClassId::EspionageWindow => EspionageWindow::on_mouse_wheel(cx, id, delta, x, y),
		ClassId::NetStagingWindow => NetStagingWindow::on_mouse_wheel(),
		ClassId::ListBox => ListBox::on_mouse_wheel(cx, id, delta, x, y),
		ClassId::ComboBoxListBox => ComboBoxListBox::on_mouse_wheel(cx, id, delta, x, y),
		ClassId::Dialogs => Dialogs::on_mouse_wheel(cx, id, delta, x, y),
		ClassId::ClickOnlyListBox
		| ClassId::CityWindowListBox
		| ClassId::ImprovementList
		| ClassId::ProductionList => ClickOnlyListBox::on_mouse_wheel(cx, id, delta, x, y),
		ClassId::Console => Console::on_mouse_wheel(cx, id, delta),
		ClassId::NetLobbyWindow => NetLobbyWindow::on_mouse_wheel(cx, id, delta, x, y),
		ClassId::NetSetupWindow => NetSetupWindow::on_mouse_wheel(cx, id, delta, x, y),
		ClassId::HistographView => HistographView::on_mouse_wheel(cx, id, delta, x, y),
		ClassId::WonderWindow => WonderWindow::on_mouse_wheel(cx, id, delta, x, y),
	}
}

/// `uint32_t on_mouse_move_with_flags(int32_t, int32_t, uint32_t)`.
pub fn on_mouse_move_with_flags(
	cx: &mut UiCx<'_>,
	id: WindowId,
	x: i32,
	y: i32,
	in_frame: u32,
) -> u32 {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::GraphicWindow
		| ClassId::AdvisorChild
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::SorenAdvisor
		| ClassId::TechChooser
		| ClassId::TradeAdvisor
		| ClassId::AdvisorWindow
		| ClassId::CityView
		| ClassId::PreferencesWindow
		| ClassId::CampaignRecordWindow
		| ClassId::CheckBox
		| ClassId::SpriteBox
		| ClassId::CityManagementWindow
		| ClassId::Civilopedia
		| ClassId::PullDown
		| ClassId::Civ3PullDown
		| ClassId::BaseButton
		| ClassId::FlatButton
		| ClassId::ProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::MultiDebug
		| ClassId::Demographics
		| ClassId::DiplomacyWindow
		| ClassId::EraSplash
		| ClassId::EspionageWindow
		| ClassId::AlphaSave
		| ClassId::GameSpyWindow
		| ClassId::NetStagingWindow
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::ComboBoxListBox
		| ClassId::ClickOnlyListBox
		| ClassId::CityWindowListBox
		| ClassId::ImprovementList
		| ClassId::ProductionList
		| ClassId::GameInterface
		| ClassId::Console
		| ClassId::FiltersWindow
		| ClassId::ConnectionWindow
		| ClassId::NetLobbyWindow
		| ClassId::NetSetupWindow
		| ClassId::LinkLossWindow
		| ClassId::PalaceView
		| ClassId::PlayerSetup
		| ClassId::BasePopup
		| ClassId::GamePopup
		| ClassId::MainMenu
		| ClassId::GreatBooksPopup
		| ClassId::SessionBeginWaitPopup
		| ClassId::AdvisorMessagePopup
		| ClassId::TutorialPopup
		| ClassId::ComboBoxListPopup
		| ClassId::ProgressBar
		| ClassId::RadioButton
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::SpaceShipView
		| ClassId::EditBox
		| ClassId::EditGroup
		| ClassId::TileStatsWindow
		| ClassId::FinancesAdvisor
		| ClassId::VictoryScreen
		| ClassId::HistographView
		| ClassId::WonderSplash
		| ClassId::WonderWindow
		| ClassId::WorldSetup => Window::on_mouse_move_with_flags(cx, id, x, y, in_frame),
		ClassId::Dialogs => Dialogs::on_mouse_move_with_flags(cx, id, x, y, in_frame),
		ClassId::ComboBoxTopBar => ComboBoxTopBar::on_mouse_move_with_flags(cx, id),
	}
}

/// `void on_mouse_leave(int32_t, int32_t)` (slot 0x70).
pub fn on_mouse_leave(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::GraphicWindow
		| ClassId::AdvisorChild
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::SorenAdvisor
		| ClassId::TechChooser
		| ClassId::TradeAdvisor
		| ClassId::AdvisorWindow
		| ClassId::CityView
		| ClassId::CampaignRecordWindow
		| ClassId::CityManagementWindow
		| ClassId::Civilopedia
		| ClassId::Credits
		| ClassId::MultiDebug
		| ClassId::Demographics
		| ClassId::DiplomacyWindow
		| ClassId::EraSplash
		| ClassId::EspionageWindow
		| ClassId::AlphaSave
		| ClassId::GameSpyWindow
		| ClassId::NetStagingWindow
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::Console
		| ClassId::FiltersWindow
		| ClassId::ConnectionWindow
		| ClassId::NetLobbyWindow
		| ClassId::LinkLossWindow
		| ClassId::PalaceView
		| ClassId::ComboBoxTopBar
		| ClassId::PlayerSetup
		| ClassId::BasePopup
		| ClassId::GamePopup
		| ClassId::MainMenu
		| ClassId::GreatBooksPopup
		| ClassId::SessionBeginWaitPopup
		| ClassId::AdvisorMessagePopup
		| ClassId::TutorialPopup
		| ClassId::ProgressBar
		| ClassId::RankView
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::SpaceShipView
		| ClassId::EditBox
		| ClassId::EditGroup
		| ClassId::TileStatsWindow
		| ClassId::FinancesAdvisor
		| ClassId::VictoryScreen
		| ClassId::HistographView
		| ClassId::WonderSplash
		| ClassId::WonderWindow
		| ClassId::WorldSetup => Window::on_mouse_leave(),
		ClassId::PreferencesWindow => PreferencesWindow::on_mouse_leave(cx, id),
		ClassId::CheckBox => CheckBox::on_mouse_leave(cx, id, x, y),
		ClassId::SpriteBox => SpriteBox::on_mouse_leave(),
		ClassId::PullDown | ClassId::Civ3PullDown => PullDown::on_mouse_leave(),
		ClassId::BaseButton => BaseButton::on_mouse_leave(cx, id, x, y),
		ClassId::FlatButton | ClassId::ProductionButton | ClassId::CommandButton => {
			FlatButton::on_mouse_leave(cx, id, x, y)
		}
		ClassId::ListBox => ListBox::on_mouse_leave(cx, id, x, y),
		ClassId::ComboBoxListBox => ComboBoxListBox::on_mouse_leave(cx, id, x, y),
		ClassId::Dialogs => Dialogs::on_mouse_leave(cx, id, x, y),
		ClassId::ClickOnlyListBox
		| ClassId::CityWindowListBox
		| ClassId::ImprovementList
		| ClassId::ProductionList => ClickOnlyListBox::on_mouse_leave(cx, id, x, y),
		ClassId::GameInterface => GameInterface::on_mouse_leave(cx, id),
		ClassId::NetSetupWindow => NetSetupWindow::on_mouse_leave(cx, id),
		ClassId::ComboBoxListPopup => ComboBoxListPopup::on_mouse_leave(),
		ClassId::RadioButton => RadioButton::on_mouse_leave(cx, id, x, y),
		ClassId::RemasterSettingsDialog => RemasterSettingsDialog::on_mouse_leave(cx, id),
		ClassId::ScrollBar => ScrollBar::on_mouse_leave(cx, id),
	}
}

/// `void on_key(uint32_t, uint32_t)`.
pub fn on_key(cx: &mut UiCx<'_>, id: WindowId, key: u32, down: u32) {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::GraphicWindow
		| ClassId::AdvisorChild
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::SorenAdvisor
		| ClassId::TechChooser
		| ClassId::TradeAdvisor
		| ClassId::AdvisorWindow
		| ClassId::CityView
		| ClassId::PreferencesWindow
		| ClassId::CampaignRecordWindow
		| ClassId::CheckBox
		| ClassId::SpriteBox
		| ClassId::Civilopedia
		| ClassId::PullDown
		| ClassId::Civ3PullDown
		| ClassId::BaseButton
		| ClassId::FlatButton
		| ClassId::ProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::MultiDebug
		| ClassId::Demographics
		| ClassId::EraSplash
		| ClassId::EspionageWindow
		| ClassId::AlphaSave
		| ClassId::GameSpyWindow
		| ClassId::NetStagingWindow
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::ComboBoxListBox
		| ClassId::ClickOnlyListBox
		| ClassId::CityWindowListBox
		| ClassId::ImprovementList
		| ClassId::ProductionList
		| ClassId::GameInterface
		| ClassId::FiltersWindow
		| ClassId::ConnectionWindow
		| ClassId::NetLobbyWindow
		| ClassId::NetSetupWindow
		| ClassId::LinkLossWindow
		| ClassId::PalaceView
		| ClassId::ComboBoxTopBar
		| ClassId::PlayerSetup
		| ClassId::BasePopup
		| ClassId::GamePopup
		| ClassId::MainMenu
		| ClassId::GreatBooksPopup
		| ClassId::SessionBeginWaitPopup
		| ClassId::AdvisorMessagePopup
		| ClassId::TutorialPopup
		| ClassId::ComboBoxListPopup
		| ClassId::ProgressBar
		| ClassId::RadioButton
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::SpaceShipView
		| ClassId::EditBox
		| ClassId::EditGroup
		| ClassId::TileStatsWindow
		| ClassId::FinancesAdvisor
		| ClassId::VictoryScreen
		| ClassId::HistographView
		| ClassId::WonderSplash
		| ClassId::WonderWindow
		| ClassId::WorldSetup => Window::on_key(cx, id, key, down),
		ClassId::CityManagementWindow => CityManagementWindow::on_key(cx, id, key, down),
		ClassId::DiplomacyWindow => DiplomacyWindow::on_key(cx, id, key, down),
		ClassId::Dialogs => Dialogs::on_key(cx, id, key, down),
		ClassId::Console => Console::on_key(cx, id, key, down),
	}
}

/// `uint32_t on_char(uint32_t)`.
pub fn on_char(cx: &mut UiCx<'_>, id: WindowId, character: u32) -> u32 {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::GraphicWindow
		| ClassId::AdvisorChild
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::SorenAdvisor
		| ClassId::TechChooser
		| ClassId::TradeAdvisor
		| ClassId::AdvisorWindow
		| ClassId::CityView
		| ClassId::PreferencesWindow
		| ClassId::CampaignRecordWindow
		| ClassId::CheckBox
		| ClassId::SpriteBox
		| ClassId::CityManagementWindow
		| ClassId::Civilopedia
		| ClassId::PullDown
		| ClassId::Civ3PullDown
		| ClassId::BaseButton
		| ClassId::FlatButton
		| ClassId::ProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::MultiDebug
		| ClassId::Demographics
		| ClassId::DiplomacyWindow
		| ClassId::EraSplash
		| ClassId::EspionageWindow
		| ClassId::AlphaSave
		| ClassId::GameSpyWindow
		| ClassId::NetStagingWindow
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::ComboBoxListBox
		| ClassId::ClickOnlyListBox
		| ClassId::CityWindowListBox
		| ClassId::ImprovementList
		| ClassId::ProductionList
		| ClassId::GameInterface
		| ClassId::Console
		| ClassId::FiltersWindow
		| ClassId::ConnectionWindow
		| ClassId::NetLobbyWindow
		| ClassId::NetSetupWindow
		| ClassId::LinkLossWindow
		| ClassId::PalaceView
		| ClassId::ComboBoxTopBar
		| ClassId::PlayerSetup
		| ClassId::BasePopup
		| ClassId::GamePopup
		| ClassId::MainMenu
		| ClassId::GreatBooksPopup
		| ClassId::SessionBeginWaitPopup
		| ClassId::AdvisorMessagePopup
		| ClassId::TutorialPopup
		| ClassId::ComboBoxListPopup
		| ClassId::ProgressBar
		| ClassId::RadioButton
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::SpaceShipView
		| ClassId::EditBox
		| ClassId::EditGroup
		| ClassId::TileStatsWindow
		| ClassId::FinancesAdvisor
		| ClassId::VictoryScreen
		| ClassId::HistographView
		| ClassId::WonderSplash
		| ClassId::WonderWindow
		| ClassId::WorldSetup => Window::on_char(cx, id, character),
		ClassId::Dialogs => Dialogs::on_char(cx, id, character),
	}
}

/// `void on_left_button_down(uint32_t, int32_t, int32_t, uint32_t)`.
pub fn on_left_button_down(
	cx: &mut UiCx<'_>,
	id: WindowId,
	twice: u32,
	x: i32,
	y: i32,
	in_frame: u32,
) {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::GraphicWindow
		| ClassId::AdvisorChild
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::SorenAdvisor
		| ClassId::TechChooser
		| ClassId::TradeAdvisor
		| ClassId::AdvisorWindow
		| ClassId::CityView
		| ClassId::PreferencesWindow
		| ClassId::CampaignRecordWindow
		| ClassId::CheckBox
		| ClassId::SpriteBox
		| ClassId::CityManagementWindow
		| ClassId::Civilopedia
		| ClassId::PullDown
		| ClassId::Civ3PullDown
		| ClassId::BaseButton
		| ClassId::FlatButton
		| ClassId::ProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::MultiDebug
		| ClassId::Demographics
		| ClassId::DiplomacyWindow
		| ClassId::EraSplash
		| ClassId::EspionageWindow
		| ClassId::AlphaSave
		| ClassId::GameSpyWindow
		| ClassId::NetStagingWindow
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::ComboBoxListBox
		| ClassId::ClickOnlyListBox
		| ClassId::CityWindowListBox
		| ClassId::ImprovementList
		| ClassId::ProductionList
		| ClassId::GameInterface
		| ClassId::Console
		| ClassId::FiltersWindow
		| ClassId::ConnectionWindow
		| ClassId::NetLobbyWindow
		| ClassId::NetSetupWindow
		| ClassId::LinkLossWindow
		| ClassId::PalaceView
		| ClassId::ComboBoxTopBar
		| ClassId::PlayerSetup
		| ClassId::BasePopup
		| ClassId::GamePopup
		| ClassId::MainMenu
		| ClassId::GreatBooksPopup
		| ClassId::SessionBeginWaitPopup
		| ClassId::AdvisorMessagePopup
		| ClassId::TutorialPopup
		| ClassId::ComboBoxListPopup
		| ClassId::ProgressBar
		| ClassId::RadioButton
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::SpaceShipView
		| ClassId::EditBox
		| ClassId::EditGroup
		| ClassId::TileStatsWindow
		| ClassId::FinancesAdvisor
		| ClassId::VictoryScreen
		| ClassId::HistographView
		| ClassId::WonderSplash
		| ClassId::WonderWindow
		| ClassId::WorldSetup => Window::on_left_button_down(cx, id, twice, x, y, in_frame),
		ClassId::Dialogs => Dialogs::on_left_button_down(cx, id, twice, x, y, in_frame),
	}
}

/// `uint32_t on_left_button_up(int32_t, int32_t, uint32_t)`.
pub fn on_left_button_up(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32, in_frame: u32) -> u32 {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::GraphicWindow
		| ClassId::AdvisorChild
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::SorenAdvisor
		| ClassId::TechChooser
		| ClassId::TradeAdvisor
		| ClassId::AdvisorWindow
		| ClassId::CityView
		| ClassId::PreferencesWindow
		| ClassId::CampaignRecordWindow
		| ClassId::CheckBox
		| ClassId::SpriteBox
		| ClassId::CityManagementWindow
		| ClassId::Civilopedia
		| ClassId::PullDown
		| ClassId::Civ3PullDown
		| ClassId::BaseButton
		| ClassId::FlatButton
		| ClassId::ProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::MultiDebug
		| ClassId::Demographics
		| ClassId::DiplomacyWindow
		| ClassId::EraSplash
		| ClassId::EspionageWindow
		| ClassId::AlphaSave
		| ClassId::GameSpyWindow
		| ClassId::NetStagingWindow
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::ComboBoxListBox
		| ClassId::ClickOnlyListBox
		| ClassId::CityWindowListBox
		| ClassId::ImprovementList
		| ClassId::ProductionList
		| ClassId::GameInterface
		| ClassId::Console
		| ClassId::FiltersWindow
		| ClassId::ConnectionWindow
		| ClassId::NetLobbyWindow
		| ClassId::NetSetupWindow
		| ClassId::LinkLossWindow
		| ClassId::PalaceView
		| ClassId::ComboBoxTopBar
		| ClassId::PlayerSetup
		| ClassId::BasePopup
		| ClassId::GamePopup
		| ClassId::MainMenu
		| ClassId::GreatBooksPopup
		| ClassId::SessionBeginWaitPopup
		| ClassId::AdvisorMessagePopup
		| ClassId::TutorialPopup
		| ClassId::ComboBoxListPopup
		| ClassId::ProgressBar
		| ClassId::RadioButton
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::SpaceShipView
		| ClassId::EditBox
		| ClassId::EditGroup
		| ClassId::TileStatsWindow
		| ClassId::FinancesAdvisor
		| ClassId::VictoryScreen
		| ClassId::HistographView
		| ClassId::WonderSplash
		| ClassId::WonderWindow
		| ClassId::WorldSetup => Window::on_left_button_up(cx, id, x, y, in_frame),
		ClassId::Dialogs => Dialogs::on_left_button_up(cx, id, x, y, in_frame),
	}
}

/// `void on_right_button_down(uint32_t, int32_t, int32_t, uint32_t)`.
pub fn on_right_button_down(
	cx: &mut UiCx<'_>,
	id: WindowId,
	twice: u32,
	x: i32,
	y: i32,
	in_frame: u32,
) {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::GraphicWindow
		| ClassId::AdvisorChild
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::SorenAdvisor
		| ClassId::TechChooser
		| ClassId::TradeAdvisor
		| ClassId::AdvisorWindow
		| ClassId::CityView
		| ClassId::PreferencesWindow
		| ClassId::CampaignRecordWindow
		| ClassId::CheckBox
		| ClassId::SpriteBox
		| ClassId::CityManagementWindow
		| ClassId::Civilopedia
		| ClassId::PullDown
		| ClassId::Civ3PullDown
		| ClassId::BaseButton
		| ClassId::FlatButton
		| ClassId::ProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::MultiDebug
		| ClassId::Demographics
		| ClassId::DiplomacyWindow
		| ClassId::EraSplash
		| ClassId::EspionageWindow
		| ClassId::AlphaSave
		| ClassId::GameSpyWindow
		| ClassId::NetStagingWindow
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::ComboBoxListBox
		| ClassId::ClickOnlyListBox
		| ClassId::CityWindowListBox
		| ClassId::ImprovementList
		| ClassId::ProductionList
		| ClassId::GameInterface
		| ClassId::Console
		| ClassId::FiltersWindow
		| ClassId::ConnectionWindow
		| ClassId::NetLobbyWindow
		| ClassId::NetSetupWindow
		| ClassId::LinkLossWindow
		| ClassId::PalaceView
		| ClassId::ComboBoxTopBar
		| ClassId::PlayerSetup
		| ClassId::BasePopup
		| ClassId::GamePopup
		| ClassId::MainMenu
		| ClassId::GreatBooksPopup
		| ClassId::SessionBeginWaitPopup
		| ClassId::AdvisorMessagePopup
		| ClassId::TutorialPopup
		| ClassId::ComboBoxListPopup
		| ClassId::ProgressBar
		| ClassId::RadioButton
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::SpaceShipView
		| ClassId::EditBox
		| ClassId::EditGroup
		| ClassId::TileStatsWindow
		| ClassId::FinancesAdvisor
		| ClassId::VictoryScreen
		| ClassId::HistographView
		| ClassId::WonderSplash
		| ClassId::WonderWindow
		| ClassId::WorldSetup => Window::on_right_button_down(cx, id, twice, x, y, in_frame),
		ClassId::Dialogs => Dialogs::on_right_button_down(cx, id, twice, x, y, in_frame),
	}
}

/// `uint32_t on_right_button_up(int32_t, int32_t, uint32_t)`.
pub fn on_right_button_up(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32, in_frame: u32) -> u32 {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::GraphicWindow
		| ClassId::AdvisorChild
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::SorenAdvisor
		| ClassId::TechChooser
		| ClassId::TradeAdvisor
		| ClassId::AdvisorWindow
		| ClassId::CityView
		| ClassId::PreferencesWindow
		| ClassId::CampaignRecordWindow
		| ClassId::CheckBox
		| ClassId::SpriteBox
		| ClassId::CityManagementWindow
		| ClassId::Civilopedia
		| ClassId::PullDown
		| ClassId::Civ3PullDown
		| ClassId::BaseButton
		| ClassId::FlatButton
		| ClassId::ProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::MultiDebug
		| ClassId::Demographics
		| ClassId::DiplomacyWindow
		| ClassId::EraSplash
		| ClassId::EspionageWindow
		| ClassId::AlphaSave
		| ClassId::GameSpyWindow
		| ClassId::NetStagingWindow
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::ComboBoxListBox
		| ClassId::ClickOnlyListBox
		| ClassId::CityWindowListBox
		| ClassId::ImprovementList
		| ClassId::ProductionList
		| ClassId::GameInterface
		| ClassId::Console
		| ClassId::FiltersWindow
		| ClassId::ConnectionWindow
		| ClassId::NetLobbyWindow
		| ClassId::NetSetupWindow
		| ClassId::LinkLossWindow
		| ClassId::PalaceView
		| ClassId::ComboBoxTopBar
		| ClassId::PlayerSetup
		| ClassId::BasePopup
		| ClassId::GamePopup
		| ClassId::MainMenu
		| ClassId::GreatBooksPopup
		| ClassId::SessionBeginWaitPopup
		| ClassId::AdvisorMessagePopup
		| ClassId::TutorialPopup
		| ClassId::ComboBoxListPopup
		| ClassId::ProgressBar
		| ClassId::RadioButton
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::SpaceShipView
		| ClassId::EditBox
		| ClassId::EditGroup
		| ClassId::TileStatsWindow
		| ClassId::FinancesAdvisor
		| ClassId::VictoryScreen
		| ClassId::HistographView
		| ClassId::WonderSplash
		| ClassId::WonderWindow
		| ClassId::WorldSetup => Window::on_right_button_up(cx, id, x, y, in_frame),
		ClassId::Dialogs => Dialogs::on_right_button_up(cx, id, x, y, in_frame),
	}
}

/// `int32_t on_nc_hit_test(int32_t, int32_t)`.
pub fn on_nc_hit_test(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) -> i32 {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::GraphicWindow
		| ClassId::AdvisorChild
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::SorenAdvisor
		| ClassId::TechChooser
		| ClassId::TradeAdvisor
		| ClassId::AdvisorWindow
		| ClassId::CityView
		| ClassId::PreferencesWindow
		| ClassId::CampaignRecordWindow
		| ClassId::CheckBox
		| ClassId::SpriteBox
		| ClassId::CityManagementWindow
		| ClassId::Civilopedia
		| ClassId::PullDown
		| ClassId::Civ3PullDown
		| ClassId::BaseButton
		| ClassId::FlatButton
		| ClassId::ProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::MultiDebug
		| ClassId::Demographics
		| ClassId::DiplomacyWindow
		| ClassId::EraSplash
		| ClassId::EspionageWindow
		| ClassId::AlphaSave
		| ClassId::GameSpyWindow
		| ClassId::NetStagingWindow
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::ComboBoxListBox
		| ClassId::ClickOnlyListBox
		| ClassId::CityWindowListBox
		| ClassId::ImprovementList
		| ClassId::ProductionList
		| ClassId::GameInterface
		| ClassId::Console
		| ClassId::FiltersWindow
		| ClassId::ConnectionWindow
		| ClassId::NetLobbyWindow
		| ClassId::NetSetupWindow
		| ClassId::LinkLossWindow
		| ClassId::PalaceView
		| ClassId::ComboBoxTopBar
		| ClassId::PlayerSetup
		| ClassId::ProgressBar
		| ClassId::RadioButton
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::SpaceShipView
		| ClassId::EditBox
		| ClassId::EditGroup
		| ClassId::TileStatsWindow
		| ClassId::FinancesAdvisor
		| ClassId::VictoryScreen
		| ClassId::HistographView
		| ClassId::WonderSplash
		| ClassId::WonderWindow
		| ClassId::WorldSetup => Window::on_nc_hit_test(cx, id, x, y),
		ClassId::Dialogs => Dialogs::on_nc_hit_test(cx, id, x, y),
		ClassId::BasePopup
		| ClassId::GamePopup
		| ClassId::MainMenu
		| ClassId::GreatBooksPopup
		| ClassId::SessionBeginWaitPopup
		| ClassId::AdvisorMessagePopup
		| ClassId::TutorialPopup
		| ClassId::ComboBoxListPopup => BasePopup::on_nc_hit_test(cx, id, x, y),
	}
}

/// `void on_button_passover(int32_t, uint32_t)`.
pub fn on_button_passover(cx: &mut UiCx<'_>, id: WindowId) {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::GraphicWindow
		| ClassId::AdvisorChild
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::SorenAdvisor
		| ClassId::TechChooser
		| ClassId::TradeAdvisor
		| ClassId::AdvisorWindow
		| ClassId::CityView
		| ClassId::PreferencesWindow
		| ClassId::CampaignRecordWindow
		| ClassId::CheckBox
		| ClassId::SpriteBox
		| ClassId::CityManagementWindow
		| ClassId::Civilopedia
		| ClassId::PullDown
		| ClassId::Civ3PullDown
		| ClassId::BaseButton
		| ClassId::FlatButton
		| ClassId::ProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::MultiDebug
		| ClassId::Demographics
		| ClassId::DiplomacyWindow
		| ClassId::EraSplash
		| ClassId::EspionageWindow
		| ClassId::AlphaSave
		| ClassId::GameSpyWindow
		| ClassId::NetStagingWindow
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::ComboBoxListBox
		| ClassId::ClickOnlyListBox
		| ClassId::CityWindowListBox
		| ClassId::ImprovementList
		| ClassId::ProductionList
		| ClassId::GameInterface
		| ClassId::Console
		| ClassId::FiltersWindow
		| ClassId::ConnectionWindow
		| ClassId::NetLobbyWindow
		| ClassId::NetSetupWindow
		| ClassId::LinkLossWindow
		| ClassId::PalaceView
		| ClassId::ComboBoxTopBar
		| ClassId::PlayerSetup
		| ClassId::BasePopup
		| ClassId::GamePopup
		| ClassId::MainMenu
		| ClassId::GreatBooksPopup
		| ClassId::SessionBeginWaitPopup
		| ClassId::AdvisorMessagePopup
		| ClassId::TutorialPopup
		| ClassId::ComboBoxListPopup
		| ClassId::ProgressBar
		| ClassId::RadioButton
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::SpaceShipView
		| ClassId::EditBox
		| ClassId::EditGroup
		| ClassId::TileStatsWindow
		| ClassId::FinancesAdvisor
		| ClassId::VictoryScreen
		| ClassId::HistographView
		| ClassId::WonderSplash
		| ClassId::WonderWindow
		| ClassId::WorldSetup => Window::on_button_passover(),
		ClassId::Dialogs => Dialogs::on_button_passover(),
	}
}

/// `uint32_t on_button_pressed(int32_t)`.
pub fn on_button_pressed(cx: &mut UiCx<'_>, id: WindowId, button: i32) -> u32 {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::GraphicWindow
		| ClassId::AdvisorChild
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::SorenAdvisor
		| ClassId::TechChooser
		| ClassId::TradeAdvisor
		| ClassId::AdvisorWindow
		| ClassId::CityView
		| ClassId::PreferencesWindow
		| ClassId::CampaignRecordWindow
		| ClassId::CheckBox
		| ClassId::SpriteBox
		| ClassId::CityManagementWindow
		| ClassId::Civilopedia
		| ClassId::PullDown
		| ClassId::Civ3PullDown
		| ClassId::BaseButton
		| ClassId::FlatButton
		| ClassId::ProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::MultiDebug
		| ClassId::Demographics
		| ClassId::DiplomacyWindow
		| ClassId::EraSplash
		| ClassId::EspionageWindow
		| ClassId::AlphaSave
		| ClassId::GameSpyWindow
		| ClassId::NetStagingWindow
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::ComboBoxListBox
		| ClassId::ClickOnlyListBox
		| ClassId::CityWindowListBox
		| ClassId::ImprovementList
		| ClassId::ProductionList
		| ClassId::GameInterface
		| ClassId::Console
		| ClassId::FiltersWindow
		| ClassId::ConnectionWindow
		| ClassId::NetLobbyWindow
		| ClassId::NetSetupWindow
		| ClassId::LinkLossWindow
		| ClassId::PalaceView
		| ClassId::ComboBoxTopBar
		| ClassId::PlayerSetup
		| ClassId::BasePopup
		| ClassId::GamePopup
		| ClassId::MainMenu
		| ClassId::GreatBooksPopup
		| ClassId::SessionBeginWaitPopup
		| ClassId::AdvisorMessagePopup
		| ClassId::TutorialPopup
		| ClassId::ComboBoxListPopup
		| ClassId::ProgressBar
		| ClassId::RadioButton
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::SpaceShipView
		| ClassId::EditBox
		| ClassId::EditGroup
		| ClassId::TileStatsWindow
		| ClassId::FinancesAdvisor
		| ClassId::VictoryScreen
		| ClassId::HistographView
		| ClassId::WonderSplash
		| ClassId::WonderWindow
		| ClassId::WorldSetup => Window::on_button_pressed(),
		ClassId::Dialogs => Dialogs::on_button_pressed(),
		ClassId::ScrollBar => ScrollBar::on_button_pressed(cx, id, button),
	}
}

/// `void on_button_up(int32_t)`.
pub fn on_button_up(cx: &mut UiCx<'_>, id: WindowId) {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::GraphicWindow
		| ClassId::AdvisorChild
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::SorenAdvisor
		| ClassId::TechChooser
		| ClassId::TradeAdvisor
		| ClassId::AdvisorWindow
		| ClassId::CityView
		| ClassId::PreferencesWindow
		| ClassId::CampaignRecordWindow
		| ClassId::CheckBox
		| ClassId::SpriteBox
		| ClassId::CityManagementWindow
		| ClassId::Civilopedia
		| ClassId::PullDown
		| ClassId::Civ3PullDown
		| ClassId::BaseButton
		| ClassId::FlatButton
		| ClassId::ProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::MultiDebug
		| ClassId::Demographics
		| ClassId::DiplomacyWindow
		| ClassId::EraSplash
		| ClassId::EspionageWindow
		| ClassId::AlphaSave
		| ClassId::GameSpyWindow
		| ClassId::NetStagingWindow
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::ComboBoxListBox
		| ClassId::ClickOnlyListBox
		| ClassId::CityWindowListBox
		| ClassId::ImprovementList
		| ClassId::ProductionList
		| ClassId::GameInterface
		| ClassId::Console
		| ClassId::FiltersWindow
		| ClassId::ConnectionWindow
		| ClassId::NetLobbyWindow
		| ClassId::NetSetupWindow
		| ClassId::LinkLossWindow
		| ClassId::PalaceView
		| ClassId::ComboBoxTopBar
		| ClassId::PlayerSetup
		| ClassId::BasePopup
		| ClassId::GamePopup
		| ClassId::MainMenu
		| ClassId::GreatBooksPopup
		| ClassId::SessionBeginWaitPopup
		| ClassId::AdvisorMessagePopup
		| ClassId::TutorialPopup
		| ClassId::ComboBoxListPopup
		| ClassId::ProgressBar
		| ClassId::RadioButton
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::SpaceShipView
		| ClassId::EditBox
		| ClassId::EditGroup
		| ClassId::TileStatsWindow
		| ClassId::FinancesAdvisor
		| ClassId::VictoryScreen
		| ClassId::HistographView
		| ClassId::WonderSplash
		| ClassId::WonderWindow
		| ClassId::WorldSetup => Window::on_button_up(),
		ClassId::Dialogs => Dialogs::on_button_up(),
	}
}

/// `void on_button_down(int32_t)`.
pub fn on_button_down(cx: &mut UiCx<'_>, id: WindowId) {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::GraphicWindow
		| ClassId::AdvisorChild
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::SorenAdvisor
		| ClassId::TechChooser
		| ClassId::TradeAdvisor
		| ClassId::AdvisorWindow
		| ClassId::CityView
		| ClassId::PreferencesWindow
		| ClassId::CampaignRecordWindow
		| ClassId::CheckBox
		| ClassId::SpriteBox
		| ClassId::CityManagementWindow
		| ClassId::Civilopedia
		| ClassId::PullDown
		| ClassId::Civ3PullDown
		| ClassId::BaseButton
		| ClassId::FlatButton
		| ClassId::ProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::MultiDebug
		| ClassId::Demographics
		| ClassId::DiplomacyWindow
		| ClassId::EraSplash
		| ClassId::EspionageWindow
		| ClassId::AlphaSave
		| ClassId::GameSpyWindow
		| ClassId::NetStagingWindow
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::ComboBoxListBox
		| ClassId::ClickOnlyListBox
		| ClassId::CityWindowListBox
		| ClassId::ImprovementList
		| ClassId::ProductionList
		| ClassId::GameInterface
		| ClassId::Console
		| ClassId::FiltersWindow
		| ClassId::ConnectionWindow
		| ClassId::NetLobbyWindow
		| ClassId::NetSetupWindow
		| ClassId::LinkLossWindow
		| ClassId::PalaceView
		| ClassId::ComboBoxTopBar
		| ClassId::PlayerSetup
		| ClassId::BasePopup
		| ClassId::GamePopup
		| ClassId::MainMenu
		| ClassId::GreatBooksPopup
		| ClassId::SessionBeginWaitPopup
		| ClassId::AdvisorMessagePopup
		| ClassId::TutorialPopup
		| ClassId::ComboBoxListPopup
		| ClassId::ProgressBar
		| ClassId::RadioButton
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::SpaceShipView
		| ClassId::EditBox
		| ClassId::EditGroup
		| ClassId::TileStatsWindow
		| ClassId::FinancesAdvisor
		| ClassId::VictoryScreen
		| ClassId::HistographView
		| ClassId::WonderSplash
		| ClassId::WonderWindow
		| ClassId::WorldSetup => Window::on_button_down(),
		ClassId::Dialogs => Dialogs::on_button_down(),
	}
}

/// `void on_button_toggled(int32_t, int32_t)`.
pub fn on_button_toggled(cx: &mut UiCx<'_>, id: WindowId) {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::GraphicWindow
		| ClassId::AdvisorChild
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::SorenAdvisor
		| ClassId::TechChooser
		| ClassId::TradeAdvisor
		| ClassId::AdvisorWindow
		| ClassId::CityView
		| ClassId::PreferencesWindow
		| ClassId::CampaignRecordWindow
		| ClassId::CheckBox
		| ClassId::SpriteBox
		| ClassId::CityManagementWindow
		| ClassId::Civilopedia
		| ClassId::PullDown
		| ClassId::Civ3PullDown
		| ClassId::BaseButton
		| ClassId::FlatButton
		| ClassId::ProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::MultiDebug
		| ClassId::Demographics
		| ClassId::DiplomacyWindow
		| ClassId::EraSplash
		| ClassId::EspionageWindow
		| ClassId::AlphaSave
		| ClassId::GameSpyWindow
		| ClassId::NetStagingWindow
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::ComboBoxListBox
		| ClassId::ClickOnlyListBox
		| ClassId::CityWindowListBox
		| ClassId::ImprovementList
		| ClassId::ProductionList
		| ClassId::GameInterface
		| ClassId::Console
		| ClassId::FiltersWindow
		| ClassId::ConnectionWindow
		| ClassId::NetLobbyWindow
		| ClassId::NetSetupWindow
		| ClassId::LinkLossWindow
		| ClassId::PalaceView
		| ClassId::ComboBoxTopBar
		| ClassId::PlayerSetup
		| ClassId::BasePopup
		| ClassId::GamePopup
		| ClassId::MainMenu
		| ClassId::GreatBooksPopup
		| ClassId::SessionBeginWaitPopup
		| ClassId::AdvisorMessagePopup
		| ClassId::TutorialPopup
		| ClassId::ComboBoxListPopup
		| ClassId::ProgressBar
		| ClassId::RadioButton
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::SpaceShipView
		| ClassId::EditBox
		| ClassId::EditGroup
		| ClassId::TileStatsWindow
		| ClassId::FinancesAdvisor
		| ClassId::VictoryScreen
		| ClassId::HistographView
		| ClassId::WonderSplash
		| ClassId::WonderWindow
		| ClassId::WorldSetup => Window::on_button_toggled(),
		ClassId::Dialogs => Dialogs::on_button_toggled(),
	}
}

/// `uint32_t on_button_text_draw(Window*, const char*, int32_t)`.
pub fn on_button_text_draw(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::GraphicWindow
		| ClassId::AdvisorChild
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::SorenAdvisor
		| ClassId::TechChooser
		| ClassId::TradeAdvisor
		| ClassId::AdvisorWindow
		| ClassId::CityView
		| ClassId::PreferencesWindow
		| ClassId::CampaignRecordWindow
		| ClassId::CheckBox
		| ClassId::SpriteBox
		| ClassId::CityManagementWindow
		| ClassId::Civilopedia
		| ClassId::PullDown
		| ClassId::Civ3PullDown
		| ClassId::BaseButton
		| ClassId::FlatButton
		| ClassId::ProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::MultiDebug
		| ClassId::Demographics
		| ClassId::DiplomacyWindow
		| ClassId::EraSplash
		| ClassId::EspionageWindow
		| ClassId::AlphaSave
		| ClassId::GameSpyWindow
		| ClassId::NetStagingWindow
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::ComboBoxListBox
		| ClassId::ClickOnlyListBox
		| ClassId::CityWindowListBox
		| ClassId::ImprovementList
		| ClassId::ProductionList
		| ClassId::GameInterface
		| ClassId::Console
		| ClassId::FiltersWindow
		| ClassId::ConnectionWindow
		| ClassId::NetLobbyWindow
		| ClassId::NetSetupWindow
		| ClassId::LinkLossWindow
		| ClassId::PalaceView
		| ClassId::ComboBoxTopBar
		| ClassId::PlayerSetup
		| ClassId::BasePopup
		| ClassId::GamePopup
		| ClassId::MainMenu
		| ClassId::GreatBooksPopup
		| ClassId::SessionBeginWaitPopup
		| ClassId::AdvisorMessagePopup
		| ClassId::TutorialPopup
		| ClassId::ComboBoxListPopup
		| ClassId::ProgressBar
		| ClassId::RadioButton
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::SpaceShipView
		| ClassId::EditBox
		| ClassId::EditGroup
		| ClassId::TileStatsWindow
		| ClassId::FinancesAdvisor
		| ClassId::VictoryScreen
		| ClassId::HistographView
		| ClassId::WonderSplash
		| ClassId::WonderWindow
		| ClassId::WorldSetup => Window::on_button_text_draw(),
		ClassId::Dialogs => Dialogs::on_button_text_draw(),
	}
}

/// `void menu_to_screen(int32_t*, int32_t*)` (slot 0x180).
pub fn menu_to_screen(cx: &mut UiCx<'_>, id: WindowId, x: &mut i32, _y: &mut i32) {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::GraphicWindow
		| ClassId::AdvisorWindow
		| ClassId::CityView
		| ClassId::PreferencesWindow
		| ClassId::CampaignRecordWindow
		| ClassId::CheckBox
		| ClassId::SpriteBox
		| ClassId::CityManagementWindow
		| ClassId::Civilopedia
		| ClassId::PullDown
		| ClassId::Civ3PullDown
		| ClassId::BaseButton
		| ClassId::FlatButton
		| ClassId::ProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::MultiDebug
		| ClassId::Demographics
		| ClassId::DiplomacyWindow
		| ClassId::EraSplash
		| ClassId::EspionageWindow
		| ClassId::AlphaSave
		| ClassId::GameSpyWindow
		| ClassId::NetStagingWindow
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::ComboBoxListBox
		| ClassId::ClickOnlyListBox
		| ClassId::CityWindowListBox
		| ClassId::ImprovementList
		| ClassId::ProductionList
		| ClassId::GameInterface
		| ClassId::Console
		| ClassId::FiltersWindow
		| ClassId::ConnectionWindow
		| ClassId::NetLobbyWindow
		| ClassId::NetSetupWindow
		| ClassId::LinkLossWindow
		| ClassId::PalaceView
		| ClassId::ComboBoxTopBar
		| ClassId::PlayerSetup
		| ClassId::ProgressBar
		| ClassId::RadioButton
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::SpaceShipView
		| ClassId::EditBox
		| ClassId::EditGroup
		| ClassId::TileStatsWindow
		| ClassId::VictoryScreen
		| ClassId::HistographView
		| ClassId::WonderSplash
		| ClassId::WonderWindow
		| ClassId::WorldSetup => Window::menu_to_screen(),
		ClassId::AdvisorChild
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::SorenAdvisor
		| ClassId::TradeAdvisor => AdvisorChild::menu_to_screen(),
		ClassId::TechChooser => TechChooser::menu_to_screen(cx, id),
		ClassId::Dialogs => Dialogs::menu_to_screen(),
		ClassId::BasePopup
		| ClassId::GamePopup
		| ClassId::MainMenu
		| ClassId::GreatBooksPopup
		| ClassId::SessionBeginWaitPopup
		| ClassId::AdvisorMessagePopup
		| ClassId::TutorialPopup
		| ClassId::ComboBoxListPopup => BasePopup::menu_to_screen(cx, id, x),
		ClassId::FinancesAdvisor => FinancesAdvisor::menu_to_screen(),
	}
}

/// `void on_advisor_init()` (slot 0x184).
pub fn on_advisor_init(cx: &mut UiCx<'_>, id: WindowId) {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::GraphicWindow
		| ClassId::AdvisorWindow
		| ClassId::CityView
		| ClassId::PreferencesWindow
		| ClassId::CampaignRecordWindow
		| ClassId::CheckBox
		| ClassId::SpriteBox
		| ClassId::CityManagementWindow
		| ClassId::Civilopedia
		| ClassId::PullDown
		| ClassId::Civ3PullDown
		| ClassId::BaseButton
		| ClassId::FlatButton
		| ClassId::ProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::MultiDebug
		| ClassId::Demographics
		| ClassId::DiplomacyWindow
		| ClassId::EraSplash
		| ClassId::EspionageWindow
		| ClassId::AlphaSave
		| ClassId::GameSpyWindow
		| ClassId::NetStagingWindow
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::ComboBoxListBox
		| ClassId::ClickOnlyListBox
		| ClassId::CityWindowListBox
		| ClassId::ImprovementList
		| ClassId::ProductionList
		| ClassId::GameInterface
		| ClassId::Console
		| ClassId::FiltersWindow
		| ClassId::ConnectionWindow
		| ClassId::NetLobbyWindow
		| ClassId::NetSetupWindow
		| ClassId::LinkLossWindow
		| ClassId::PalaceView
		| ClassId::ComboBoxTopBar
		| ClassId::PlayerSetup
		| ClassId::ProgressBar
		| ClassId::RadioButton
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::SpaceShipView
		| ClassId::EditBox
		| ClassId::EditGroup
		| ClassId::TileStatsWindow
		| ClassId::VictoryScreen
		| ClassId::HistographView
		| ClassId::WonderSplash
		| ClassId::WonderWindow
		| ClassId::WorldSetup => Window::on_advisor_init(),
		ClassId::AdvisorChild => AdvisorChild::on_advisor_init(cx, id),
		ClassId::CultureAdvisor => CultureAdvisor::on_advisor_init(cx, id),
		ClassId::DomesticAdvisor => DomesticAdvisor::on_advisor_init(cx, id),
		ClassId::ForeignAdvisor => ForeignAdvisor::on_advisor_init(cx, id),
		ClassId::MilitaryAdvisor => MilitaryAdvisor::on_advisor_init(cx, id),
		ClassId::SorenAdvisor => SorenAdvisor::on_advisor_init(cx, id),
		ClassId::TechChooser => TechChooser::on_advisor_init(cx, id),
		ClassId::TradeAdvisor => TradeAdvisor::on_advisor_init(cx, id),
		ClassId::Dialogs => Dialogs::on_advisor_init(),
		ClassId::BasePopup
		| ClassId::GamePopup
		| ClassId::MainMenu
		| ClassId::GreatBooksPopup
		| ClassId::SessionBeginWaitPopup
		| ClassId::AdvisorMessagePopup
		| ClassId::TutorialPopup
		| ClassId::ComboBoxListPopup => BasePopup::on_advisor_init(cx, id),
		ClassId::FinancesAdvisor => FinancesAdvisor::on_advisor_init(),
	}
}

/// `uint32_t on_button_clicked(int32_t)` (slot 0xd4).
pub fn on_button_clicked(cx: &mut UiCx<'_>, id: WindowId, button: i32) -> u32 {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::GraphicWindow
		| ClassId::AdvisorChild
		| ClassId::CheckBox
		| ClassId::SpriteBox
		| ClassId::PullDown
		| ClassId::Civ3PullDown
		| ClassId::BaseButton
		| ClassId::FlatButton
		| ClassId::ProductionButton
		| ClassId::CommandButton
		| ClassId::MultiDebug
		| ClassId::DiplomacyWindow
		| ClassId::Governor
		| ClassId::ListBox
		| ClassId::ComboBoxListBox
		| ClassId::ClickOnlyListBox
		| ClassId::CityWindowListBox
		| ClassId::ImprovementList
		| ClassId::ProductionList
		| ClassId::Console
		| ClassId::ProgressBar
		| ClassId::RadioButton
		| ClassId::RankView
		| ClassId::EditBox
		| ClassId::EditGroup
		| ClassId::FinancesAdvisor
		| ClassId::VictoryScreen => Window::on_button_clicked(),
		ClassId::CultureAdvisor => CultureAdvisor::on_button_clicked(cx, id, button),
		ClassId::DomesticAdvisor => DomesticAdvisor::on_button_clicked(cx, id, button),
		ClassId::ForeignAdvisor => ForeignAdvisor::on_button_clicked(cx, id, button),
		ClassId::MilitaryAdvisor => MilitaryAdvisor::on_button_clicked(cx, id, button),
		ClassId::SorenAdvisor => SorenAdvisor::on_button_clicked(cx, id, button),
		ClassId::TechChooser => TechChooser::on_button_clicked(cx, id, button),
		ClassId::TradeAdvisor => TradeAdvisor::on_button_clicked(cx, id, button),
		ClassId::AdvisorWindow => AdvisorWindow::on_button_clicked(cx, id, button),
		ClassId::CityView => CityView::on_button_clicked(cx, id, button),
		ClassId::PreferencesWindow => PreferencesWindow::on_button_clicked(cx, id, button),
		ClassId::CampaignRecordWindow => CampaignRecordWindow::on_button_clicked(cx, id, button),
		ClassId::CityManagementWindow => CityManagementWindow::on_button_clicked(cx, id, button),
		ClassId::Civilopedia => Civilopedia::on_button_clicked(cx, id, button),
		ClassId::Credits => Credits::on_button_clicked(cx, id, button),
		ClassId::Demographics => Demographics::on_button_clicked(cx, id, button),
		ClassId::EraSplash => EraSplash::on_button_clicked(cx, id, button),
		ClassId::EspionageWindow => EspionageWindow::on_button_clicked(cx, id, button),
		ClassId::AlphaSave => AlphaSave::on_button_clicked(cx, id, button),
		ClassId::GameSpyWindow => GameSpyWindow::on_button_clicked(cx, id, button),
		ClassId::NetStagingWindow => NetStagingWindow::on_button_clicked(),
		ClassId::HallOfFame => HallOfFame::on_button_clicked(cx, id, button),
		ClassId::Dialogs => Dialogs::on_button_clicked(),
		ClassId::GameInterface => GameInterface::on_button_clicked(cx, id, button),
		ClassId::FiltersWindow => FiltersWindow::on_button_clicked(cx, id, button),
		ClassId::ConnectionWindow => ConnectionWindow::on_button_clicked(cx, id, button),
		ClassId::NetLobbyWindow => NetLobbyWindow::on_button_clicked(cx, id, button),
		ClassId::NetSetupWindow => NetSetupWindow::on_button_clicked(cx, id, button),
		ClassId::LinkLossWindow => LinkLossWindow::on_button_clicked(cx, id, button),
		ClassId::PalaceView => PalaceView::on_button_clicked(cx, id, button),
		ClassId::ComboBoxTopBar => ComboBoxTopBar::on_button_clicked(cx, id, button),
		ClassId::PlayerSetup => PlayerSetup::on_button_clicked(cx, id, button),
		ClassId::BasePopup | ClassId::ComboBoxListPopup => {
			BasePopup::on_button_clicked(cx, id, button)
		}
		ClassId::GamePopup
		| ClassId::MainMenu
		| ClassId::GreatBooksPopup
		| ClassId::SessionBeginWaitPopup
		| ClassId::AdvisorMessagePopup
		| ClassId::TutorialPopup => GamePopup::on_button_clicked(cx, id, button),
		ClassId::RemasterSettingsDialog => {
			RemasterSettingsDialog::on_button_clicked(cx, id, button);
			0
		}
		ClassId::ReplayScreen => ReplayScreen::on_button_clicked(cx, id, button),
		ClassId::ScenarioScreen => ScenarioScreen::on_button_clicked(cx, id, button),
		ClassId::ScrollBar => ScrollBar::on_button_clicked(cx, id, button),
		ClassId::SpaceShipView => SpaceShipView::on_button_clicked(cx, id, button),
		ClassId::TileStatsWindow => TileStatsWindow::on_button_clicked(cx, id, button),
		ClassId::HistographView => HistographView::on_button_clicked(cx, id, button),
		ClassId::WonderSplash => WonderSplash::on_button_clicked(cx, id, button),
		ClassId::WonderWindow => WonderWindow::on_button_clicked(cx, id, button),
		ClassId::WorldSetup => WorldSetup::on_button_clicked(cx, id, button),
	}
}

/// `void pass_dialog_focus()`.
pub fn pass_dialog_focus(cx: &mut UiCx<'_>, id: WindowId) {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::GraphicWindow
		| ClassId::AdvisorChild
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::SorenAdvisor
		| ClassId::TechChooser
		| ClassId::TradeAdvisor
		| ClassId::AdvisorWindow
		| ClassId::CityView
		| ClassId::PreferencesWindow
		| ClassId::CampaignRecordWindow
		| ClassId::CheckBox
		| ClassId::SpriteBox
		| ClassId::CityManagementWindow
		| ClassId::Civilopedia
		| ClassId::PullDown
		| ClassId::Civ3PullDown
		| ClassId::BaseButton
		| ClassId::FlatButton
		| ClassId::ProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::MultiDebug
		| ClassId::Demographics
		| ClassId::DiplomacyWindow
		| ClassId::EraSplash
		| ClassId::EspionageWindow
		| ClassId::AlphaSave
		| ClassId::GameSpyWindow
		| ClassId::NetStagingWindow
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::ComboBoxListBox
		| ClassId::ClickOnlyListBox
		| ClassId::CityWindowListBox
		| ClassId::ImprovementList
		| ClassId::ProductionList
		| ClassId::GameInterface
		| ClassId::Console
		| ClassId::FiltersWindow
		| ClassId::ConnectionWindow
		| ClassId::NetLobbyWindow
		| ClassId::NetSetupWindow
		| ClassId::LinkLossWindow
		| ClassId::PalaceView
		| ClassId::ComboBoxTopBar
		| ClassId::PlayerSetup
		| ClassId::BasePopup
		| ClassId::GamePopup
		| ClassId::MainMenu
		| ClassId::GreatBooksPopup
		| ClassId::SessionBeginWaitPopup
		| ClassId::AdvisorMessagePopup
		| ClassId::TutorialPopup
		| ClassId::ComboBoxListPopup
		| ClassId::ProgressBar
		| ClassId::RadioButton
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::SpaceShipView
		| ClassId::TileStatsWindow
		| ClassId::FinancesAdvisor
		| ClassId::VictoryScreen
		| ClassId::HistographView
		| ClassId::WonderSplash
		| ClassId::WonderWindow
		| ClassId::WorldSetup => Window::pass_dialog_focus(cx, id),
		ClassId::Dialogs => Dialogs::pass_dialog_focus(cx, id),
		ClassId::EditBox => EditBox::pass_dialog_focus(cx, id),
		ClassId::EditGroup => EditGroup::pass_dialog_focus(cx, id),
	}
}

/// `uint32_t on_spot_move(uint32_t, uint32_t, UiRect*)`.
pub fn on_spot_move(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::GraphicWindow
		| ClassId::AdvisorChild
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::SorenAdvisor
		| ClassId::TechChooser
		| ClassId::TradeAdvisor
		| ClassId::AdvisorWindow
		| ClassId::CityView
		| ClassId::PreferencesWindow
		| ClassId::CampaignRecordWindow
		| ClassId::CheckBox
		| ClassId::SpriteBox
		| ClassId::CityManagementWindow
		| ClassId::Civilopedia
		| ClassId::PullDown
		| ClassId::Civ3PullDown
		| ClassId::BaseButton
		| ClassId::FlatButton
		| ClassId::ProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::MultiDebug
		| ClassId::Demographics
		| ClassId::DiplomacyWindow
		| ClassId::EraSplash
		| ClassId::EspionageWindow
		| ClassId::AlphaSave
		| ClassId::GameSpyWindow
		| ClassId::NetStagingWindow
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::ComboBoxListBox
		| ClassId::ClickOnlyListBox
		| ClassId::CityWindowListBox
		| ClassId::ImprovementList
		| ClassId::ProductionList
		| ClassId::GameInterface
		| ClassId::Console
		| ClassId::FiltersWindow
		| ClassId::ConnectionWindow
		| ClassId::NetLobbyWindow
		| ClassId::NetSetupWindow
		| ClassId::LinkLossWindow
		| ClassId::PalaceView
		| ClassId::ComboBoxTopBar
		| ClassId::PlayerSetup
		| ClassId::BasePopup
		| ClassId::GamePopup
		| ClassId::MainMenu
		| ClassId::GreatBooksPopup
		| ClassId::SessionBeginWaitPopup
		| ClassId::AdvisorMessagePopup
		| ClassId::TutorialPopup
		| ClassId::ComboBoxListPopup
		| ClassId::ProgressBar
		| ClassId::RadioButton
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::SpaceShipView
		| ClassId::EditBox
		| ClassId::EditGroup
		| ClassId::TileStatsWindow
		| ClassId::FinancesAdvisor
		| ClassId::VictoryScreen
		| ClassId::HistographView
		| ClassId::WonderSplash
		| ClassId::WonderWindow
		| ClassId::WorldSetup => Window::on_spot_move(),
		ClassId::Dialogs => Dialogs::on_spot_move(),
	}
}

/// `void on_mouse_move(uint32_t, uint32_t)` (slot 0x6c).
pub fn on_mouse_move(cx: &mut UiCx<'_>, id: WindowId, x: u32, y: u32) {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::GraphicWindow
		| ClassId::CampaignRecordWindow
		| ClassId::MultiDebug
		| ClassId::Demographics
		| ClassId::EraSplash
		| ClassId::AlphaSave
		| ClassId::GameSpyWindow
		| ClassId::ConnectionWindow
		| ClassId::LinkLossWindow
		| ClassId::ComboBoxTopBar
		| ClassId::BasePopup
		| ClassId::ProgressBar
		| ClassId::ScenarioScreen
		| ClassId::EditGroup
		| ClassId::TileStatsWindow
		| ClassId::HistographView => Window::on_mouse_move(),
		ClassId::AdvisorChild | ClassId::SorenAdvisor => AdvisorChild::on_mouse_move(cx, id, x, y),
		ClassId::CultureAdvisor => CultureAdvisor::on_mouse_move(cx, id, x, y),
		ClassId::DomesticAdvisor => DomesticAdvisor::on_mouse_move(cx, id, x, y),
		ClassId::ForeignAdvisor => ForeignAdvisor::on_mouse_move(cx, id, x, y),
		ClassId::MilitaryAdvisor => MilitaryAdvisor::on_mouse_move(cx, id, x, y),
		ClassId::TechChooser => TechChooser::on_mouse_move(cx, id, x, y),
		ClassId::TradeAdvisor => TradeAdvisor::on_mouse_move(cx, id, x, y),
		ClassId::AdvisorWindow => AdvisorWindow::on_mouse_move(cx, id, x, y),
		ClassId::CityView => CityView::on_mouse_move(cx, id, x, y),
		ClassId::PreferencesWindow => PreferencesWindow::on_mouse_move(cx, id, x, y),
		ClassId::CheckBox => CheckBox::on_mouse_move(cx, id, x, y),
		ClassId::SpriteBox => SpriteBox::on_mouse_move(),
		ClassId::CityManagementWindow => CityManagementWindow::on_mouse_move(cx, id, x, y),
		ClassId::Civilopedia => Civilopedia::on_mouse_move(cx, id, x, y),
		ClassId::PullDown | ClassId::Civ3PullDown => PullDown::on_mouse_move(cx, id, x, y),
		ClassId::BaseButton => BaseButton::on_mouse_move(cx, id, x, y),
		ClassId::FlatButton | ClassId::ProductionButton | ClassId::CommandButton => {
			FlatButton::on_mouse_move(cx, id, x, y)
		}
		ClassId::Credits => Credits::on_mouse_move(),
		ClassId::DiplomacyWindow => DiplomacyWindow::on_mouse_move(cx, id, x, y),
		ClassId::EspionageWindow => EspionageWindow::on_mouse_move(cx, id, x, y),
		ClassId::NetStagingWindow => NetStagingWindow::on_mouse_move(),
		ClassId::Governor => Governor::on_mouse_move(cx, id, x, y),
		ClassId::HallOfFame => HallOfFame::on_mouse_move(cx, id, x, y),
		ClassId::ListBox => ListBox::on_mouse_move(cx, id, x, y),
		ClassId::ComboBoxListBox => ComboBoxListBox::on_mouse_move(cx, id, x, y),
		ClassId::Dialogs => Dialogs::on_mouse_move(cx, id, x, y),
		ClassId::ClickOnlyListBox
		| ClassId::CityWindowListBox
		| ClassId::ImprovementList
		| ClassId::ProductionList => ClickOnlyListBox::on_mouse_move(cx, id, x, y),
		ClassId::GameInterface => GameInterface::on_mouse_move(cx, id, x, y),
		ClassId::Console => Console::on_mouse_move(cx, id, x, y),
		ClassId::FiltersWindow => FiltersWindow::on_mouse_move(cx, id, x, y),
		ClassId::NetLobbyWindow => NetLobbyWindow::on_mouse_move(cx, id, x, y),
		ClassId::NetSetupWindow => NetSetupWindow::on_mouse_move(cx, id, x, y),
		ClassId::PalaceView => PalaceView::on_mouse_move(cx, id, x, y),
		ClassId::PlayerSetup => PlayerSetup::on_mouse_move(cx, id, x, y),
		ClassId::GamePopup
		| ClassId::MainMenu
		| ClassId::GreatBooksPopup
		| ClassId::SessionBeginWaitPopup
		| ClassId::AdvisorMessagePopup
		| ClassId::TutorialPopup => GamePopup::on_mouse_move(cx, id, x, y),
		ClassId::ComboBoxListPopup => ComboBoxListPopup::on_mouse_move(),
		ClassId::RadioButton => RadioButton::on_mouse_move(cx, id, x, y),
		ClassId::RankView => RankView::on_mouse_move(cx, id, x, y),
		ClassId::RemasterSettingsDialog => RemasterSettingsDialog::on_mouse_move(cx, id, x, y),
		ClassId::ReplayScreen => ReplayScreen::on_mouse_move(cx, id, x, y),
		ClassId::ScrollBar => ScrollBar::on_mouse_move(cx, id, x, y),
		ClassId::SpaceShipView => SpaceShipView::on_mouse_move(cx, id, x, y),
		ClassId::EditBox => EditBox::on_mouse_move(cx, id, x, y),
		ClassId::FinancesAdvisor => FinancesAdvisor::on_mouse_move(),
		ClassId::VictoryScreen => VictoryScreen::on_mouse_move(cx, id, x, y),
		ClassId::WonderSplash => WonderSplash::on_mouse_move(cx, id, x, y),
		ClassId::WonderWindow => WonderWindow::on_mouse_move(cx, id, x, y),
		ClassId::WorldSetup => WorldSetup::on_mouse_move(cx, id, x, y),
	}
}

/// `void on_nc_mouse_move(uint32_t, uint32_t)`.
pub fn on_nc_mouse_move(cx: &mut UiCx<'_>, id: WindowId) {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::GraphicWindow
		| ClassId::AdvisorChild
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::SorenAdvisor
		| ClassId::TechChooser
		| ClassId::TradeAdvisor
		| ClassId::AdvisorWindow
		| ClassId::CityView
		| ClassId::PreferencesWindow
		| ClassId::CampaignRecordWindow
		| ClassId::CheckBox
		| ClassId::SpriteBox
		| ClassId::CityManagementWindow
		| ClassId::Civilopedia
		| ClassId::PullDown
		| ClassId::Civ3PullDown
		| ClassId::BaseButton
		| ClassId::FlatButton
		| ClassId::ProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::MultiDebug
		| ClassId::Demographics
		| ClassId::DiplomacyWindow
		| ClassId::EraSplash
		| ClassId::EspionageWindow
		| ClassId::AlphaSave
		| ClassId::GameSpyWindow
		| ClassId::NetStagingWindow
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::ComboBoxListBox
		| ClassId::ClickOnlyListBox
		| ClassId::CityWindowListBox
		| ClassId::ImprovementList
		| ClassId::ProductionList
		| ClassId::GameInterface
		| ClassId::Console
		| ClassId::FiltersWindow
		| ClassId::ConnectionWindow
		| ClassId::NetLobbyWindow
		| ClassId::NetSetupWindow
		| ClassId::LinkLossWindow
		| ClassId::PalaceView
		| ClassId::ComboBoxTopBar
		| ClassId::PlayerSetup
		| ClassId::BasePopup
		| ClassId::GamePopup
		| ClassId::MainMenu
		| ClassId::GreatBooksPopup
		| ClassId::SessionBeginWaitPopup
		| ClassId::AdvisorMessagePopup
		| ClassId::TutorialPopup
		| ClassId::ComboBoxListPopup
		| ClassId::ProgressBar
		| ClassId::RadioButton
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::SpaceShipView
		| ClassId::EditBox
		| ClassId::EditGroup
		| ClassId::TileStatsWindow
		| ClassId::FinancesAdvisor
		| ClassId::VictoryScreen
		| ClassId::HistographView
		| ClassId::WonderSplash
		| ClassId::WonderWindow
		| ClassId::WorldSetup => Window::on_nc_mouse_move(),
		ClassId::Dialogs => Dialogs::on_nc_mouse_move(),
	}
}

/// `uint32_t on_number_link_clicked(uint32_t, int32_t)` (slot 0x160).
pub fn on_number_link_clicked(
	cx: &mut UiCx<'_>,
	id: WindowId,
	link_index: u32,
	target: i32,
) -> u32 {
	match cx.ui.windows.class(id) {
		ClassId::Window => Window::on_number_link_clicked(),
		ClassId::GraphicWindow
		| ClassId::AdvisorChild
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::SorenAdvisor
		| ClassId::TechChooser
		| ClassId::TradeAdvisor
		| ClassId::AdvisorWindow
		| ClassId::CityView
		| ClassId::PreferencesWindow
		| ClassId::CampaignRecordWindow
		| ClassId::CheckBox
		| ClassId::SpriteBox
		| ClassId::CityManagementWindow
		| ClassId::PullDown
		| ClassId::Civ3PullDown
		| ClassId::BaseButton
		| ClassId::FlatButton
		| ClassId::ProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::MultiDebug
		| ClassId::Demographics
		| ClassId::DiplomacyWindow
		| ClassId::EraSplash
		| ClassId::EspionageWindow
		| ClassId::AlphaSave
		| ClassId::GameSpyWindow
		| ClassId::NetStagingWindow
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::ComboBoxListBox
		| ClassId::ClickOnlyListBox
		| ClassId::CityWindowListBox
		| ClassId::ImprovementList
		| ClassId::ProductionList
		| ClassId::GameInterface
		| ClassId::Console
		| ClassId::FiltersWindow
		| ClassId::ConnectionWindow
		| ClassId::NetLobbyWindow
		| ClassId::NetSetupWindow
		| ClassId::LinkLossWindow
		| ClassId::PalaceView
		| ClassId::ComboBoxTopBar
		| ClassId::PlayerSetup
		| ClassId::BasePopup
		| ClassId::ComboBoxListPopup
		| ClassId::ProgressBar
		| ClassId::RadioButton
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::EditBox
		| ClassId::EditGroup
		| ClassId::TileStatsWindow
		| ClassId::FinancesAdvisor
		| ClassId::VictoryScreen
		| ClassId::HistographView
		| ClassId::WonderSplash
		| ClassId::WonderWindow
		| ClassId::WorldSetup => GraphicWindow::on_number_link_clicked(link_index, target),
		ClassId::Civilopedia => Civilopedia::on_number_link_clicked(cx, id, target),
		ClassId::Dialogs => Dialogs::on_number_link_clicked(),
		ClassId::GamePopup
		| ClassId::MainMenu
		| ClassId::GreatBooksPopup
		| ClassId::SessionBeginWaitPopup
		| ClassId::AdvisorMessagePopup
		| ClassId::TutorialPopup => GamePopup::on_number_link_clicked(cx, id, link_index, target),
		ClassId::SpaceShipView => SpaceShipView::on_number_link_clicked(cx, target),
	}
}

/// `uint32_t on_name_link_clicked(uint32_t, const char*)` (slot 0x164).
pub fn on_name_link_clicked(cx: &mut UiCx<'_>, id: WindowId, link_index: u32, name: &[u8]) -> u32 {
	match cx.ui.windows.class(id) {
		ClassId::Window => Window::on_name_link_clicked(),
		ClassId::GraphicWindow
		| ClassId::AdvisorChild
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::SorenAdvisor
		| ClassId::TechChooser
		| ClassId::TradeAdvisor
		| ClassId::AdvisorWindow
		| ClassId::CityView
		| ClassId::PreferencesWindow
		| ClassId::CampaignRecordWindow
		| ClassId::CheckBox
		| ClassId::SpriteBox
		| ClassId::CityManagementWindow
		| ClassId::PullDown
		| ClassId::Civ3PullDown
		| ClassId::BaseButton
		| ClassId::FlatButton
		| ClassId::ProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::MultiDebug
		| ClassId::Demographics
		| ClassId::DiplomacyWindow
		| ClassId::EraSplash
		| ClassId::EspionageWindow
		| ClassId::AlphaSave
		| ClassId::GameSpyWindow
		| ClassId::NetStagingWindow
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::ComboBoxListBox
		| ClassId::ClickOnlyListBox
		| ClassId::CityWindowListBox
		| ClassId::ImprovementList
		| ClassId::ProductionList
		| ClassId::GameInterface
		| ClassId::Console
		| ClassId::FiltersWindow
		| ClassId::ConnectionWindow
		| ClassId::NetLobbyWindow
		| ClassId::NetSetupWindow
		| ClassId::LinkLossWindow
		| ClassId::PalaceView
		| ClassId::ComboBoxTopBar
		| ClassId::PlayerSetup
		| ClassId::BasePopup
		| ClassId::ComboBoxListPopup
		| ClassId::ProgressBar
		| ClassId::RadioButton
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::EditBox
		| ClassId::EditGroup
		| ClassId::TileStatsWindow
		| ClassId::FinancesAdvisor
		| ClassId::VictoryScreen
		| ClassId::HistographView
		| ClassId::WonderSplash
		| ClassId::WonderWindow
		| ClassId::WorldSetup => GraphicWindow::on_name_link_clicked(link_index),
		ClassId::Civilopedia => Civilopedia::on_name_link_clicked(cx, id, name),
		ClassId::Dialogs => Dialogs::on_name_link_clicked(),
		ClassId::GamePopup
		| ClassId::MainMenu
		| ClassId::GreatBooksPopup
		| ClassId::SessionBeginWaitPopup
		| ClassId::AdvisorMessagePopup
		| ClassId::TutorialPopup => GamePopup::on_name_link_clicked(cx, id, link_index, name),
		ClassId::SpaceShipView => SpaceShipView::on_name_link_clicked(cx, name),
	}
}

/// `uint32_t on_key_up(uint32_t)`.
pub fn on_key_up(cx: &mut UiCx<'_>, id: WindowId, key: u32) -> u32 {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::GraphicWindow
		| ClassId::AdvisorChild
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::SorenAdvisor
		| ClassId::TechChooser
		| ClassId::TradeAdvisor
		| ClassId::AdvisorWindow
		| ClassId::CityView
		| ClassId::PreferencesWindow
		| ClassId::CampaignRecordWindow
		| ClassId::CheckBox
		| ClassId::SpriteBox
		| ClassId::CityManagementWindow
		| ClassId::Civilopedia
		| ClassId::PullDown
		| ClassId::Civ3PullDown
		| ClassId::Credits
		| ClassId::MultiDebug
		| ClassId::Demographics
		| ClassId::DiplomacyWindow
		| ClassId::EraSplash
		| ClassId::EspionageWindow
		| ClassId::AlphaSave
		| ClassId::GameSpyWindow
		| ClassId::NetStagingWindow
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::ComboBoxListBox
		| ClassId::ClickOnlyListBox
		| ClassId::CityWindowListBox
		| ClassId::ImprovementList
		| ClassId::ProductionList
		| ClassId::GameInterface
		| ClassId::Console
		| ClassId::FiltersWindow
		| ClassId::ConnectionWindow
		| ClassId::NetLobbyWindow
		| ClassId::NetSetupWindow
		| ClassId::LinkLossWindow
		| ClassId::PalaceView
		| ClassId::ComboBoxTopBar
		| ClassId::PlayerSetup
		| ClassId::ProgressBar
		| ClassId::RadioButton
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::SpaceShipView
		| ClassId::EditBox
		| ClassId::EditGroup
		| ClassId::TileStatsWindow
		| ClassId::FinancesAdvisor
		| ClassId::VictoryScreen
		| ClassId::HistographView
		| ClassId::WonderSplash
		| ClassId::WonderWindow
		| ClassId::WorldSetup => Window::on_key_up(),
		ClassId::BaseButton
		| ClassId::FlatButton
		| ClassId::ProductionButton
		| ClassId::CommandButton => BaseButton::on_key_up(),
		ClassId::Dialogs => Dialogs::on_key_up(),
		ClassId::BasePopup
		| ClassId::GamePopup
		| ClassId::MainMenu
		| ClassId::GreatBooksPopup
		| ClassId::SessionBeginWaitPopup
		| ClassId::AdvisorMessagePopup
		| ClassId::TutorialPopup
		| ClassId::ComboBoxListPopup => BasePopup::on_key_up(cx, id, key),
	}
}

/// `uint32_t on_key_down(uint32_t)` (slot 0x90).
pub fn on_key_down(cx: &mut UiCx<'_>, id: WindowId, key: u32) -> u32 {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::GraphicWindow
		| ClassId::AdvisorChild
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::SorenAdvisor
		| ClassId::TechChooser
		| ClassId::TradeAdvisor
		| ClassId::AdvisorWindow
		| ClassId::CityView
		| ClassId::PreferencesWindow
		| ClassId::CampaignRecordWindow
		| ClassId::CityManagementWindow
		| ClassId::Civilopedia
		| ClassId::PullDown
		| ClassId::Civ3PullDown
		| ClassId::Credits
		| ClassId::MultiDebug
		| ClassId::Demographics
		| ClassId::DiplomacyWindow
		| ClassId::EraSplash
		| ClassId::EspionageWindow
		| ClassId::AlphaSave
		| ClassId::GameSpyWindow
		| ClassId::NetStagingWindow
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::GameInterface
		| ClassId::Console
		| ClassId::FiltersWindow
		| ClassId::ConnectionWindow
		| ClassId::NetLobbyWindow
		| ClassId::NetSetupWindow
		| ClassId::LinkLossWindow
		| ClassId::PalaceView
		| ClassId::ComboBoxTopBar
		| ClassId::PlayerSetup
		| ClassId::ProgressBar
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::SpaceShipView
		| ClassId::EditGroup
		| ClassId::TileStatsWindow
		| ClassId::FinancesAdvisor
		| ClassId::VictoryScreen
		| ClassId::WonderSplash
		| ClassId::WonderWindow
		| ClassId::WorldSetup => Window::on_key_down(),
		ClassId::CheckBox => CheckBox::on_key_down(cx, id, key),
		ClassId::SpriteBox => SpriteBox::on_key_down(cx, id, key),
		ClassId::BaseButton
		| ClassId::FlatButton
		| ClassId::ProductionButton
		| ClassId::CommandButton => BaseButton::on_key_down(),
		ClassId::ListBox => ListBox::on_key_down(cx, id, key),
		ClassId::ComboBoxListBox => ComboBoxListBox::on_key_down(cx, id, key),
		ClassId::Dialogs => Dialogs::on_key_down(cx, id, key),
		ClassId::ClickOnlyListBox
		| ClassId::CityWindowListBox
		| ClassId::ImprovementList
		| ClassId::ProductionList => ClickOnlyListBox::on_key_down(cx, id, key),
		ClassId::BasePopup
		| ClassId::GamePopup
		| ClassId::MainMenu
		| ClassId::GreatBooksPopup
		| ClassId::SessionBeginWaitPopup
		| ClassId::AdvisorMessagePopup
		| ClassId::TutorialPopup
		| ClassId::ComboBoxListPopup => BasePopup::on_key_down(cx, id, key),
		ClassId::RadioButton => RadioButton::on_key_down(cx, id, key),
		ClassId::EditBox => EditBox::on_key_down(cx, id, key),
		ClassId::HistographView => HistographView::on_key_down(cx, id, key),
	}
}

/// `ScrollBar* on_listbox_scroll_create()`.
pub fn on_listbox_scroll_create(cx: &mut UiCx<'_>, id: WindowId) -> Option<WindowId> {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::GraphicWindow
		| ClassId::AdvisorChild
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::SorenAdvisor
		| ClassId::TechChooser
		| ClassId::TradeAdvisor
		| ClassId::AdvisorWindow
		| ClassId::CityView
		| ClassId::PreferencesWindow
		| ClassId::CampaignRecordWindow
		| ClassId::CheckBox
		| ClassId::SpriteBox
		| ClassId::CityManagementWindow
		| ClassId::Civilopedia
		| ClassId::PullDown
		| ClassId::Civ3PullDown
		| ClassId::BaseButton
		| ClassId::FlatButton
		| ClassId::ProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::MultiDebug
		| ClassId::Demographics
		| ClassId::DiplomacyWindow
		| ClassId::EraSplash
		| ClassId::EspionageWindow
		| ClassId::GameSpyWindow
		| ClassId::NetStagingWindow
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::ComboBoxListBox
		| ClassId::ClickOnlyListBox
		| ClassId::CityWindowListBox
		| ClassId::ImprovementList
		| ClassId::ProductionList
		| ClassId::GameInterface
		| ClassId::Console
		| ClassId::FiltersWindow
		| ClassId::ConnectionWindow
		| ClassId::NetLobbyWindow
		| ClassId::NetSetupWindow
		| ClassId::LinkLossWindow
		| ClassId::PalaceView
		| ClassId::ComboBoxTopBar
		| ClassId::PlayerSetup
		| ClassId::BasePopup
		| ClassId::GamePopup
		| ClassId::MainMenu
		| ClassId::GreatBooksPopup
		| ClassId::SessionBeginWaitPopup
		| ClassId::AdvisorMessagePopup
		| ClassId::TutorialPopup
		| ClassId::ComboBoxListPopup
		| ClassId::ProgressBar
		| ClassId::RadioButton
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::SpaceShipView
		| ClassId::EditBox
		| ClassId::EditGroup
		| ClassId::TileStatsWindow
		| ClassId::FinancesAdvisor
		| ClassId::VictoryScreen
		| ClassId::HistographView
		| ClassId::WonderSplash
		| ClassId::WonderWindow
		| ClassId::WorldSetup => Window::on_listbox_scroll_create(),
		ClassId::AlphaSave => AlphaSave::on_listbox_scroll_create(cx, id),
		ClassId::Dialogs => Dialogs::on_listbox_scroll_create(),
	}
}

/// `Window* on_listbox_scroll_delete(Window*)`.
pub fn on_listbox_scroll_delete(
	cx: &mut UiCx<'_>,
	id: WindowId,
	scroll_bar: Option<WindowId>,
) -> Option<WindowId> {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::GraphicWindow
		| ClassId::AdvisorChild
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::SorenAdvisor
		| ClassId::TechChooser
		| ClassId::TradeAdvisor
		| ClassId::AdvisorWindow
		| ClassId::CityView
		| ClassId::PreferencesWindow
		| ClassId::CampaignRecordWindow
		| ClassId::CheckBox
		| ClassId::SpriteBox
		| ClassId::CityManagementWindow
		| ClassId::Civilopedia
		| ClassId::PullDown
		| ClassId::Civ3PullDown
		| ClassId::BaseButton
		| ClassId::FlatButton
		| ClassId::ProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::MultiDebug
		| ClassId::Demographics
		| ClassId::DiplomacyWindow
		| ClassId::EraSplash
		| ClassId::EspionageWindow
		| ClassId::GameSpyWindow
		| ClassId::NetStagingWindow
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::ComboBoxListBox
		| ClassId::ClickOnlyListBox
		| ClassId::CityWindowListBox
		| ClassId::ImprovementList
		| ClassId::ProductionList
		| ClassId::GameInterface
		| ClassId::Console
		| ClassId::FiltersWindow
		| ClassId::ConnectionWindow
		| ClassId::NetLobbyWindow
		| ClassId::NetSetupWindow
		| ClassId::LinkLossWindow
		| ClassId::PalaceView
		| ClassId::ComboBoxTopBar
		| ClassId::PlayerSetup
		| ClassId::BasePopup
		| ClassId::GamePopup
		| ClassId::MainMenu
		| ClassId::GreatBooksPopup
		| ClassId::SessionBeginWaitPopup
		| ClassId::AdvisorMessagePopup
		| ClassId::TutorialPopup
		| ClassId::ComboBoxListPopup
		| ClassId::ProgressBar
		| ClassId::RadioButton
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::SpaceShipView
		| ClassId::EditBox
		| ClassId::EditGroup
		| ClassId::TileStatsWindow
		| ClassId::FinancesAdvisor
		| ClassId::VictoryScreen
		| ClassId::HistographView
		| ClassId::WonderSplash
		| ClassId::WonderWindow
		| ClassId::WorldSetup => Window::on_listbox_scroll_delete(scroll_bar),
		ClassId::AlphaSave => AlphaSave::on_listbox_scroll_delete(),
		ClassId::Dialogs => Dialogs::on_listbox_scroll_delete(scroll_bar),
	}
}

/// `uint32_t on_dialog_back_draw(Window*)`.
pub fn on_dialog_back_draw(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::GraphicWindow
		| ClassId::AdvisorChild
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::SorenAdvisor
		| ClassId::TechChooser
		| ClassId::TradeAdvisor
		| ClassId::AdvisorWindow
		| ClassId::CityView
		| ClassId::PreferencesWindow
		| ClassId::CampaignRecordWindow
		| ClassId::CheckBox
		| ClassId::SpriteBox
		| ClassId::CityManagementWindow
		| ClassId::Civilopedia
		| ClassId::PullDown
		| ClassId::Civ3PullDown
		| ClassId::BaseButton
		| ClassId::FlatButton
		| ClassId::ProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::MultiDebug
		| ClassId::Demographics
		| ClassId::DiplomacyWindow
		| ClassId::EraSplash
		| ClassId::EspionageWindow
		| ClassId::AlphaSave
		| ClassId::GameSpyWindow
		| ClassId::NetStagingWindow
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::ComboBoxListBox
		| ClassId::ClickOnlyListBox
		| ClassId::CityWindowListBox
		| ClassId::ImprovementList
		| ClassId::ProductionList
		| ClassId::GameInterface
		| ClassId::Console
		| ClassId::FiltersWindow
		| ClassId::ConnectionWindow
		| ClassId::NetLobbyWindow
		| ClassId::NetSetupWindow
		| ClassId::LinkLossWindow
		| ClassId::PalaceView
		| ClassId::ComboBoxTopBar
		| ClassId::PlayerSetup
		| ClassId::BasePopup
		| ClassId::GamePopup
		| ClassId::MainMenu
		| ClassId::GreatBooksPopup
		| ClassId::SessionBeginWaitPopup
		| ClassId::AdvisorMessagePopup
		| ClassId::TutorialPopup
		| ClassId::ComboBoxListPopup
		| ClassId::ProgressBar
		| ClassId::RadioButton
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::SpaceShipView
		| ClassId::EditBox
		| ClassId::EditGroup
		| ClassId::TileStatsWindow
		| ClassId::FinancesAdvisor
		| ClassId::VictoryScreen
		| ClassId::HistographView
		| ClassId::WonderSplash
		| ClassId::WonderWindow
		| ClassId::WorldSetup => Window::on_dialog_back_draw(),
		ClassId::Dialogs => Dialogs::on_dialog_back_draw(),
	}
}

/// `uint32_t on_dialog_item_back_draw(Window*, int32_t, uint32_t, UiRect*)`.
pub fn on_dialog_item_back_draw(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::GraphicWindow
		| ClassId::AdvisorChild
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::SorenAdvisor
		| ClassId::TechChooser
		| ClassId::TradeAdvisor
		| ClassId::AdvisorWindow
		| ClassId::CityView
		| ClassId::PreferencesWindow
		| ClassId::CampaignRecordWindow
		| ClassId::CheckBox
		| ClassId::SpriteBox
		| ClassId::CityManagementWindow
		| ClassId::Civilopedia
		| ClassId::PullDown
		| ClassId::Civ3PullDown
		| ClassId::BaseButton
		| ClassId::FlatButton
		| ClassId::ProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::MultiDebug
		| ClassId::Demographics
		| ClassId::DiplomacyWindow
		| ClassId::EraSplash
		| ClassId::EspionageWindow
		| ClassId::AlphaSave
		| ClassId::GameSpyWindow
		| ClassId::NetStagingWindow
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::ComboBoxListBox
		| ClassId::ClickOnlyListBox
		| ClassId::CityWindowListBox
		| ClassId::ImprovementList
		| ClassId::ProductionList
		| ClassId::GameInterface
		| ClassId::Console
		| ClassId::FiltersWindow
		| ClassId::ConnectionWindow
		| ClassId::NetLobbyWindow
		| ClassId::NetSetupWindow
		| ClassId::LinkLossWindow
		| ClassId::PalaceView
		| ClassId::ComboBoxTopBar
		| ClassId::PlayerSetup
		| ClassId::BasePopup
		| ClassId::GamePopup
		| ClassId::MainMenu
		| ClassId::GreatBooksPopup
		| ClassId::SessionBeginWaitPopup
		| ClassId::AdvisorMessagePopup
		| ClassId::TutorialPopup
		| ClassId::ComboBoxListPopup
		| ClassId::ProgressBar
		| ClassId::RadioButton
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::SpaceShipView
		| ClassId::EditBox
		| ClassId::EditGroup
		| ClassId::TileStatsWindow
		| ClassId::FinancesAdvisor
		| ClassId::VictoryScreen
		| ClassId::HistographView
		| ClassId::WonderSplash
		| ClassId::WonderWindow
		| ClassId::WorldSetup => Window::on_dialog_item_back_draw(),
		ClassId::Dialogs => Dialogs::on_dialog_item_back_draw(),
	}
}

/// `uint32_t on_left_click(int32_t, int32_t)` (slot 0x74).
pub fn on_left_click(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) -> u32 {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::GraphicWindow
		| ClassId::CheckBox
		| ClassId::PullDown
		| ClassId::Civ3PullDown
		| ClassId::MultiDebug
		| ClassId::EraSplash
		| ClassId::AlphaSave
		| ClassId::GameSpyWindow
		| ClassId::ConnectionWindow
		| ClassId::LinkLossWindow
		| ClassId::ProgressBar
		| ClassId::RadioButton
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ScenarioScreen
		| ClassId::SpaceShipView
		| ClassId::EditBox
		| ClassId::EditGroup
		| ClassId::TileStatsWindow
		| ClassId::VictoryScreen => Window::on_left_click(),
		ClassId::AdvisorChild => AdvisorChild::on_left_click(cx, id, x, y),
		ClassId::CultureAdvisor => CultureAdvisor::on_left_click(cx, id, x, y),
		ClassId::DomesticAdvisor => DomesticAdvisor::on_left_click(cx, id, x, y),
		ClassId::ForeignAdvisor => ForeignAdvisor::on_left_click(cx, id, x, y),
		ClassId::MilitaryAdvisor => MilitaryAdvisor::on_left_click(cx, id, x, y),
		ClassId::SorenAdvisor => SorenAdvisor::on_left_click(cx, id, x, y),
		ClassId::TechChooser => TechChooser::on_left_click(cx, id, x, y),
		ClassId::TradeAdvisor => TradeAdvisor::on_left_click(cx, id, x, y),
		ClassId::AdvisorWindow => AdvisorWindow::on_left_click(cx, id, x, y),
		ClassId::CityView => CityView::on_left_click(cx, id, x, y),
		ClassId::PreferencesWindow => {
			PreferencesWindow::on_left_click(cx, id, x, y);
			0
		}
		ClassId::CampaignRecordWindow => CampaignRecordWindow::on_left_click(),
		ClassId::SpriteBox => SpriteBox::on_left_click(cx, id, x, y),
		ClassId::CityManagementWindow => CityManagementWindow::on_left_click(cx, id, x, y),
		ClassId::Civilopedia => Civilopedia::on_left_click(cx, id, x, y),
		ClassId::BaseButton
		| ClassId::FlatButton
		| ClassId::ProductionButton
		| ClassId::CommandButton => BaseButton::on_left_click(cx, id, x, y),
		ClassId::Credits => Credits::on_left_click(),
		ClassId::Demographics => Demographics::on_left_click(),
		ClassId::DiplomacyWindow => DiplomacyWindow::on_left_click(cx, id, x, y),
		ClassId::EspionageWindow => EspionageWindow::on_left_click(cx, id, x, y),
		ClassId::NetStagingWindow => NetStagingWindow::on_left_click(),
		ClassId::Governor => Governor::on_left_click(cx, id, x, y),
		ClassId::HallOfFame => HallOfFame::on_left_click(cx, id, x, y),
		ClassId::ListBox => ListBox::on_left_click(cx, id, x, y),
		ClassId::ComboBoxListBox => ComboBoxListBox::on_left_click(cx, id),
		ClassId::Dialogs => Dialogs::on_left_click(cx, id, x, y),
		ClassId::ClickOnlyListBox | ClassId::CityWindowListBox | ClassId::ProductionList => {
			ClickOnlyListBox::on_left_click(cx, id, x, y)
		}
		ClassId::ImprovementList => ImprovementList::on_left_click(cx, id, x, y),
		ClassId::GameInterface => GameInterface::on_left_click(cx, id, x, y),
		ClassId::Console => Console::on_left_click(cx, id, x, y),
		ClassId::FiltersWindow => FiltersWindow::on_left_click(cx, id, x, y),
		ClassId::NetLobbyWindow => NetLobbyWindow::on_left_click(cx, id, x, y),
		ClassId::NetSetupWindow => NetSetupWindow::on_left_click(cx, id, x, y),
		ClassId::PalaceView => PalaceView::on_left_click(cx, id, x, y),
		ClassId::ComboBoxTopBar => ComboBoxTopBar::on_left_click(cx, id, x, y),
		ClassId::PlayerSetup => PlayerSetup::on_left_click(cx, id, x, y),
		ClassId::BasePopup => BasePopup::on_left_click(),
		ClassId::GamePopup
		| ClassId::MainMenu
		| ClassId::GreatBooksPopup
		| ClassId::SessionBeginWaitPopup
		| ClassId::AdvisorMessagePopup
		| ClassId::TutorialPopup => GamePopup::on_left_click(cx, id, x, y),
		ClassId::ComboBoxListPopup => ComboBoxListPopup::on_left_click(cx, id),
		ClassId::ReplayScreen => ReplayScreen::on_left_click(cx, id, x, y),
		ClassId::ScrollBar => ScrollBar::on_left_click(cx, id),
		ClassId::FinancesAdvisor => FinancesAdvisor::on_left_click(),
		ClassId::HistographView => HistographView::on_left_click(),
		ClassId::WonderSplash => WonderSplash::on_left_click(cx, id, x, y),
		ClassId::WonderWindow => WonderWindow::on_left_click(cx, id, x, y),
		ClassId::WorldSetup => WorldSetup::on_left_click(cx, id, x, y),
	}
}

/// `uint32_t on_left_down(int32_t, int32_t)` (slot 0x78).
pub fn on_left_down(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) -> u32 {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::GraphicWindow
		| ClassId::AdvisorChild
		| ClassId::CultureAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::SorenAdvisor
		| ClassId::TechChooser
		| ClassId::TradeAdvisor
		| ClassId::AdvisorWindow
		| ClassId::CampaignRecordWindow
		| ClassId::CityManagementWindow
		| ClassId::Civilopedia
		| ClassId::MultiDebug
		| ClassId::Demographics
		| ClassId::DiplomacyWindow
		| ClassId::EraSplash
		| ClassId::EspionageWindow
		| ClassId::AlphaSave
		| ClassId::GameSpyWindow
		| ClassId::NetStagingWindow
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::FiltersWindow
		| ClassId::ConnectionWindow
		| ClassId::NetLobbyWindow
		| ClassId::NetSetupWindow
		| ClassId::LinkLossWindow
		| ClassId::PalaceView
		| ClassId::ComboBoxTopBar
		| ClassId::PlayerSetup
		| ClassId::ProgressBar
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::EditGroup
		| ClassId::FinancesAdvisor
		| ClassId::HistographView
		| ClassId::WonderSplash
		| ClassId::WonderWindow
		| ClassId::WorldSetup => Window::on_left_down(),
		ClassId::DomesticAdvisor => DomesticAdvisor::on_left_down(cx, id, x, y),
		ClassId::CityView => CityView::on_left_down(),
		ClassId::PreferencesWindow => {
			PreferencesWindow::on_left_down(cx, id, x, y);
			0
		}
		ClassId::CheckBox => CheckBox::on_left_down(cx, id, x, y),
		ClassId::SpriteBox => SpriteBox::on_left_down(cx, id, x, y),
		ClassId::PullDown | ClassId::Civ3PullDown => PullDown::on_left_down(cx, id, x, y),
		ClassId::BaseButton
		| ClassId::FlatButton
		| ClassId::ProductionButton
		| ClassId::CommandButton => BaseButton::on_left_down(cx, id, x, y),
		ClassId::Credits => Credits::on_left_down(),
		ClassId::ListBox => ListBox::on_left_down(cx, id, x, y),
		ClassId::ComboBoxListBox => ComboBoxListBox::on_left_down(cx, id, x, y),
		ClassId::Dialogs => Dialogs::on_left_down(cx, id, x, y),
		ClassId::ClickOnlyListBox
		| ClassId::CityWindowListBox
		| ClassId::ImprovementList
		| ClassId::ProductionList => ClickOnlyListBox::on_left_down(cx, id, x, y),
		ClassId::GameInterface => GameInterface::on_left_down(cx, id, x, y),
		ClassId::Console => Console::on_left_down(cx, id, x, y),
		ClassId::BasePopup
		| ClassId::GamePopup
		| ClassId::MainMenu
		| ClassId::GreatBooksPopup
		| ClassId::SessionBeginWaitPopup
		| ClassId::AdvisorMessagePopup
		| ClassId::TutorialPopup
		| ClassId::ComboBoxListPopup => BasePopup::on_left_down(cx, id, x, y),
		ClassId::RadioButton => RadioButton::on_left_down(cx, id, x, y),
		ClassId::RankView => RankView::on_left_down(cx, id, x, y),
		ClassId::RemasterSettingsDialog => {
			RemasterSettingsDialog::on_left_down(cx, id, x, y);
			0
		}
		ClassId::ScrollBar => ScrollBar::on_left_down(cx, id, x, y),
		ClassId::SpaceShipView => SpaceShipView::on_left_down(cx, id, x, y),
		ClassId::EditBox => EditBox::on_left_down(cx, id, x, y),
		ClassId::TileStatsWindow => TileStatsWindow::on_left_down(cx, id, x, y),
		ClassId::VictoryScreen => VictoryScreen::on_left_down(cx, id, x, y),
	}
}

/// `uint32_t on_left_double_click(int32_t, int32_t)` (slot 0x98).
pub fn on_left_double_click(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) -> u32 {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::GraphicWindow
		| ClassId::AdvisorChild
		| ClassId::DomesticAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::SorenAdvisor
		| ClassId::TechChooser
		| ClassId::AdvisorWindow
		| ClassId::CityView
		| ClassId::PreferencesWindow
		| ClassId::CampaignRecordWindow
		| ClassId::CityManagementWindow
		| ClassId::Civilopedia
		| ClassId::PullDown
		| ClassId::Civ3PullDown
		| ClassId::BaseButton
		| ClassId::FlatButton
		| ClassId::ProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::MultiDebug
		| ClassId::Demographics
		| ClassId::DiplomacyWindow
		| ClassId::EraSplash
		| ClassId::EspionageWindow
		| ClassId::AlphaSave
		| ClassId::GameSpyWindow
		| ClassId::NetStagingWindow
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::GameInterface
		| ClassId::FiltersWindow
		| ClassId::ConnectionWindow
		| ClassId::NetSetupWindow
		| ClassId::LinkLossWindow
		| ClassId::PalaceView
		| ClassId::ComboBoxTopBar
		| ClassId::PlayerSetup
		| ClassId::BasePopup
		| ClassId::GamePopup
		| ClassId::MainMenu
		| ClassId::GreatBooksPopup
		| ClassId::SessionBeginWaitPopup
		| ClassId::AdvisorMessagePopup
		| ClassId::TutorialPopup
		| ClassId::ComboBoxListPopup
		| ClassId::ProgressBar
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::SpaceShipView
		| ClassId::EditBox
		| ClassId::EditGroup
		| ClassId::TileStatsWindow
		| ClassId::FinancesAdvisor
		| ClassId::VictoryScreen
		| ClassId::HistographView
		| ClassId::WonderSplash
		| ClassId::WonderWindow
		| ClassId::WorldSetup => Window::on_left_double_click(),
		ClassId::CultureAdvisor => CultureAdvisor::on_left_double_click(cx, id, x, y),
		ClassId::ForeignAdvisor => ForeignAdvisor::on_left_double_click(cx, id, x, y),
		ClassId::TradeAdvisor => TradeAdvisor::on_left_double_click(cx, id, x, y),
		ClassId::CheckBox => CheckBox::on_left_double_click(cx, id, x, y),
		ClassId::SpriteBox => SpriteBox::on_left_double_click(cx, id, x, y),
		ClassId::ListBox => ListBox::on_left_double_click(cx, id, x, y),
		ClassId::ComboBoxListBox => ComboBoxListBox::on_left_double_click(cx, id, x, y),
		ClassId::Dialogs => Dialogs::on_left_double_click(cx, id, x, y),
		ClassId::ClickOnlyListBox
		| ClassId::CityWindowListBox
		| ClassId::ImprovementList
		| ClassId::ProductionList => ClickOnlyListBox::on_left_double_click(cx, id, x, y),
		ClassId::Console => Console::on_left_double_click(cx, id, x, y),
		ClassId::NetLobbyWindow => NetLobbyWindow::on_left_double_click(cx, id, x, y),
		ClassId::RadioButton => RadioButton::on_left_double_click(cx, id, x, y),
	}
}

/// `uint32_t on_scrolled(int32_t, int32_t)` (slot 0xe4).
pub fn on_scrolled(cx: &mut UiCx<'_>, id: WindowId, bar: i32, position: i32) -> u32 {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::GraphicWindow
		| ClassId::AdvisorChild
		| ClassId::SorenAdvisor
		| ClassId::TechChooser
		| ClassId::AdvisorWindow
		| ClassId::CityView
		| ClassId::CampaignRecordWindow
		| ClassId::CheckBox
		| ClassId::SpriteBox
		| ClassId::PullDown
		| ClassId::Civ3PullDown
		| ClassId::BaseButton
		| ClassId::FlatButton
		| ClassId::ProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::MultiDebug
		| ClassId::Demographics
		| ClassId::DiplomacyWindow
		| ClassId::EraSplash
		| ClassId::GameSpyWindow
		| ClassId::Governor
		| ClassId::GameInterface
		| ClassId::Console
		| ClassId::FiltersWindow
		| ClassId::ConnectionWindow
		| ClassId::LinkLossWindow
		| ClassId::PalaceView
		| ClassId::ComboBoxTopBar
		| ClassId::PlayerSetup
		| ClassId::BasePopup
		| ClassId::GamePopup
		| ClassId::MainMenu
		| ClassId::GreatBooksPopup
		| ClassId::SessionBeginWaitPopup
		| ClassId::AdvisorMessagePopup
		| ClassId::TutorialPopup
		| ClassId::ComboBoxListPopup
		| ClassId::ProgressBar
		| ClassId::RadioButton
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::SpaceShipView
		| ClassId::EditGroup
		| ClassId::TileStatsWindow
		| ClassId::FinancesAdvisor
		| ClassId::VictoryScreen
		| ClassId::WonderSplash
		| ClassId::WorldSetup => Window::on_scrolled(),
		ClassId::CultureAdvisor => CultureAdvisor::on_scrolled(cx, id, bar, position),
		ClassId::DomesticAdvisor => DomesticAdvisor::on_scrolled(cx, id, position),
		ClassId::ForeignAdvisor => ForeignAdvisor::on_scrolled(cx, id, bar, position),
		ClassId::MilitaryAdvisor => MilitaryAdvisor::on_scrolled(cx, id, bar, position),
		ClassId::TradeAdvisor => TradeAdvisor::on_scrolled(cx, id, bar, position),
		ClassId::PreferencesWindow => PreferencesWindow::on_scrolled(cx, id, bar, position),
		ClassId::CityManagementWindow => CityManagementWindow::on_scrolled(cx, id, bar, position),
		ClassId::Civilopedia => Civilopedia::on_scrolled(cx, id, bar, position),
		ClassId::EspionageWindow => EspionageWindow::on_scrolled(cx, id, bar, position),
		ClassId::AlphaSave => AlphaSave::on_scrolled(cx, id, bar, position),
		ClassId::NetStagingWindow => NetStagingWindow::on_scrolled(cx, id, bar, position),
		ClassId::HallOfFame => HallOfFame::on_scrolled(),
		ClassId::ListBox => ListBox::on_scrolled(cx, id, bar, position),
		ClassId::ComboBoxListBox => ComboBoxListBox::on_scrolled(cx, id, bar, position),
		ClassId::Dialogs => Dialogs::on_scrolled(cx, id, bar, position),
		ClassId::ClickOnlyListBox
		| ClassId::CityWindowListBox
		| ClassId::ImprovementList
		| ClassId::ProductionList => ClickOnlyListBox::on_scrolled(cx, id, bar, position),
		ClassId::NetLobbyWindow => NetLobbyWindow::on_scrolled(cx, id, bar, position),
		ClassId::NetSetupWindow => NetSetupWindow::on_scrolled(cx, id, bar, position),
		ClassId::EditBox => EditBox::on_scrolled(cx, id),
		ClassId::HistographView => HistographView::on_scrolled(cx, id, bar, position),
		ClassId::WonderWindow => WonderWindow::on_scrolled(cx, id, bar, position),
	}
}

/// `uint32_t on_scrolling(int32_t, int32_t)` (slot 0xe8).
pub fn on_scrolling(cx: &mut UiCx<'_>, id: WindowId, bar: i32, position: i32) -> u32 {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::GraphicWindow
		| ClassId::AdvisorChild
		| ClassId::SorenAdvisor
		| ClassId::TechChooser
		| ClassId::AdvisorWindow
		| ClassId::CityView
		| ClassId::CampaignRecordWindow
		| ClassId::CheckBox
		| ClassId::SpriteBox
		| ClassId::PullDown
		| ClassId::Civ3PullDown
		| ClassId::BaseButton
		| ClassId::FlatButton
		| ClassId::ProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::MultiDebug
		| ClassId::Demographics
		| ClassId::DiplomacyWindow
		| ClassId::EraSplash
		| ClassId::GameSpyWindow
		| ClassId::Governor
		| ClassId::GameInterface
		| ClassId::Console
		| ClassId::FiltersWindow
		| ClassId::ConnectionWindow
		| ClassId::LinkLossWindow
		| ClassId::PalaceView
		| ClassId::ComboBoxTopBar
		| ClassId::PlayerSetup
		| ClassId::BasePopup
		| ClassId::GamePopup
		| ClassId::MainMenu
		| ClassId::GreatBooksPopup
		| ClassId::SessionBeginWaitPopup
		| ClassId::AdvisorMessagePopup
		| ClassId::TutorialPopup
		| ClassId::ComboBoxListPopup
		| ClassId::ProgressBar
		| ClassId::RadioButton
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::SpaceShipView
		| ClassId::EditGroup
		| ClassId::TileStatsWindow
		| ClassId::FinancesAdvisor
		| ClassId::VictoryScreen
		| ClassId::WonderSplash
		| ClassId::WorldSetup => Window::on_scrolling(),
		ClassId::CultureAdvisor => CultureAdvisor::on_scrolling(cx, id, bar, position),
		ClassId::DomesticAdvisor => DomesticAdvisor::on_scrolling(cx, id, position),
		ClassId::ForeignAdvisor => ForeignAdvisor::on_scrolling(cx, id, position),
		ClassId::MilitaryAdvisor => MilitaryAdvisor::on_scrolling(cx, id, bar, position),
		ClassId::TradeAdvisor => TradeAdvisor::on_scrolling(cx, id, bar, position),
		ClassId::PreferencesWindow => PreferencesWindow::on_scrolling(cx, id, bar, position),
		ClassId::CityManagementWindow => CityManagementWindow::on_scrolling(cx, id, bar, position),
		ClassId::Civilopedia => Civilopedia::on_scrolling(cx, id, bar, position),
		ClassId::EspionageWindow => EspionageWindow::on_scrolling(cx, id, bar, position),
		ClassId::AlphaSave => AlphaSave::on_scrolling(cx, id, bar, position),
		ClassId::NetStagingWindow => NetStagingWindow::on_scrolling(),
		ClassId::HallOfFame => HallOfFame::on_scrolling(),
		ClassId::ListBox => ListBox::on_scrolling(cx, id, bar, position),
		ClassId::ComboBoxListBox => ComboBoxListBox::on_scrolling(cx, id, bar, position),
		ClassId::Dialogs => Dialogs::on_scrolling(cx, id, bar, position),
		ClassId::ClickOnlyListBox
		| ClassId::CityWindowListBox
		| ClassId::ImprovementList
		| ClassId::ProductionList => ClickOnlyListBox::on_scrolling(cx, id, bar, position),
		ClassId::NetLobbyWindow => NetLobbyWindow::on_scrolling(cx, id, bar, position),
		ClassId::NetSetupWindow => NetSetupWindow::on_scrolling(cx, id, bar, position),
		ClassId::EditBox => EditBox::on_scrolling(cx, id, bar, position),
		ClassId::HistographView => HistographView::on_scrolling(cx, id, bar, position),
		ClassId::WonderWindow => WonderWindow::on_scrolling(cx, id, bar, position),
	}
}

/// `void on_selected_with_id(int32_t, uint32_t)`.
pub fn on_selected_with_id(cx: &mut UiCx<'_>, id: WindowId) {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::GraphicWindow
		| ClassId::AdvisorChild
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::SorenAdvisor
		| ClassId::TechChooser
		| ClassId::TradeAdvisor
		| ClassId::AdvisorWindow
		| ClassId::CityView
		| ClassId::PreferencesWindow
		| ClassId::CampaignRecordWindow
		| ClassId::CheckBox
		| ClassId::SpriteBox
		| ClassId::CityManagementWindow
		| ClassId::Civilopedia
		| ClassId::PullDown
		| ClassId::Civ3PullDown
		| ClassId::BaseButton
		| ClassId::FlatButton
		| ClassId::ProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::MultiDebug
		| ClassId::Demographics
		| ClassId::DiplomacyWindow
		| ClassId::EraSplash
		| ClassId::EspionageWindow
		| ClassId::AlphaSave
		| ClassId::GameSpyWindow
		| ClassId::NetStagingWindow
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::ComboBoxListBox
		| ClassId::ClickOnlyListBox
		| ClassId::CityWindowListBox
		| ClassId::ImprovementList
		| ClassId::ProductionList
		| ClassId::GameInterface
		| ClassId::Console
		| ClassId::FiltersWindow
		| ClassId::ConnectionWindow
		| ClassId::NetLobbyWindow
		| ClassId::NetSetupWindow
		| ClassId::LinkLossWindow
		| ClassId::PalaceView
		| ClassId::ComboBoxTopBar
		| ClassId::PlayerSetup
		| ClassId::BasePopup
		| ClassId::GamePopup
		| ClassId::MainMenu
		| ClassId::GreatBooksPopup
		| ClassId::SessionBeginWaitPopup
		| ClassId::AdvisorMessagePopup
		| ClassId::TutorialPopup
		| ClassId::ComboBoxListPopup
		| ClassId::ProgressBar
		| ClassId::RadioButton
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::SpaceShipView
		| ClassId::EditBox
		| ClassId::EditGroup
		| ClassId::TileStatsWindow
		| ClassId::FinancesAdvisor
		| ClassId::VictoryScreen
		| ClassId::HistographView
		| ClassId::WonderSplash
		| ClassId::WonderWindow
		| ClassId::WorldSetup => Window::on_selected_with_id(),
		ClassId::Dialogs => Dialogs::on_selected_with_id(),
	}
}

/// `void on_selected(int32_t)`.
pub fn on_selected(cx: &mut UiCx<'_>, id: WindowId, row_id: i32) {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::GraphicWindow
		| ClassId::AdvisorChild
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::SorenAdvisor
		| ClassId::TechChooser
		| ClassId::TradeAdvisor
		| ClassId::AdvisorWindow
		| ClassId::CityView
		| ClassId::PreferencesWindow
		| ClassId::CampaignRecordWindow
		| ClassId::CheckBox
		| ClassId::SpriteBox
		| ClassId::CityManagementWindow
		| ClassId::Civilopedia
		| ClassId::PullDown
		| ClassId::Civ3PullDown
		| ClassId::BaseButton
		| ClassId::FlatButton
		| ClassId::ProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::MultiDebug
		| ClassId::Demographics
		| ClassId::DiplomacyWindow
		| ClassId::EraSplash
		| ClassId::EspionageWindow
		| ClassId::GameSpyWindow
		| ClassId::NetStagingWindow
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::ComboBoxListBox
		| ClassId::ClickOnlyListBox
		| ClassId::CityWindowListBox
		| ClassId::ImprovementList
		| ClassId::ProductionList
		| ClassId::GameInterface
		| ClassId::Console
		| ClassId::FiltersWindow
		| ClassId::ConnectionWindow
		| ClassId::NetLobbyWindow
		| ClassId::NetSetupWindow
		| ClassId::LinkLossWindow
		| ClassId::PalaceView
		| ClassId::ComboBoxTopBar
		| ClassId::PlayerSetup
		| ClassId::BasePopup
		| ClassId::GamePopup
		| ClassId::MainMenu
		| ClassId::GreatBooksPopup
		| ClassId::SessionBeginWaitPopup
		| ClassId::AdvisorMessagePopup
		| ClassId::TutorialPopup
		| ClassId::ComboBoxListPopup
		| ClassId::ProgressBar
		| ClassId::RadioButton
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScrollBar
		| ClassId::SpaceShipView
		| ClassId::EditBox
		| ClassId::EditGroup
		| ClassId::TileStatsWindow
		| ClassId::FinancesAdvisor
		| ClassId::VictoryScreen
		| ClassId::HistographView
		| ClassId::WonderSplash
		| ClassId::WonderWindow
		| ClassId::WorldSetup => Window::on_selected(),
		ClassId::AlphaSave => AlphaSave::on_selected(cx, id),
		ClassId::Dialogs => Dialogs::on_selected(),
		ClassId::ScenarioScreen => ScenarioScreen::on_selected(cx, id, row_id),
	}
}

/// `void on_double_clicked_with_id(int32_t, uint32_t)`.
pub fn on_double_clicked_with_id(cx: &mut UiCx<'_>, id: WindowId) {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::GraphicWindow
		| ClassId::AdvisorChild
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::SorenAdvisor
		| ClassId::TechChooser
		| ClassId::TradeAdvisor
		| ClassId::AdvisorWindow
		| ClassId::CityView
		| ClassId::PreferencesWindow
		| ClassId::CampaignRecordWindow
		| ClassId::CheckBox
		| ClassId::SpriteBox
		| ClassId::CityManagementWindow
		| ClassId::Civilopedia
		| ClassId::PullDown
		| ClassId::Civ3PullDown
		| ClassId::BaseButton
		| ClassId::FlatButton
		| ClassId::ProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::MultiDebug
		| ClassId::Demographics
		| ClassId::DiplomacyWindow
		| ClassId::EraSplash
		| ClassId::EspionageWindow
		| ClassId::AlphaSave
		| ClassId::GameSpyWindow
		| ClassId::NetStagingWindow
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::ComboBoxListBox
		| ClassId::ClickOnlyListBox
		| ClassId::CityWindowListBox
		| ClassId::ImprovementList
		| ClassId::ProductionList
		| ClassId::GameInterface
		| ClassId::Console
		| ClassId::FiltersWindow
		| ClassId::ConnectionWindow
		| ClassId::NetLobbyWindow
		| ClassId::NetSetupWindow
		| ClassId::LinkLossWindow
		| ClassId::PalaceView
		| ClassId::ComboBoxTopBar
		| ClassId::PlayerSetup
		| ClassId::BasePopup
		| ClassId::GamePopup
		| ClassId::MainMenu
		| ClassId::GreatBooksPopup
		| ClassId::SessionBeginWaitPopup
		| ClassId::AdvisorMessagePopup
		| ClassId::TutorialPopup
		| ClassId::ComboBoxListPopup
		| ClassId::ProgressBar
		| ClassId::RadioButton
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::SpaceShipView
		| ClassId::EditBox
		| ClassId::EditGroup
		| ClassId::TileStatsWindow
		| ClassId::FinancesAdvisor
		| ClassId::VictoryScreen
		| ClassId::HistographView
		| ClassId::WonderSplash
		| ClassId::WonderWindow
		| ClassId::WorldSetup => Window::on_double_clicked_with_id(),
		ClassId::Dialogs => Dialogs::on_double_clicked_with_id(),
	}
}

/// `void on_double_clicked(int32_t)`.
pub fn on_double_clicked(cx: &mut UiCx<'_>, id: WindowId, row_id: i32) {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::GraphicWindow
		| ClassId::AdvisorChild
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::SorenAdvisor
		| ClassId::TechChooser
		| ClassId::TradeAdvisor
		| ClassId::AdvisorWindow
		| ClassId::CityView
		| ClassId::PreferencesWindow
		| ClassId::CheckBox
		| ClassId::SpriteBox
		| ClassId::CityManagementWindow
		| ClassId::Civilopedia
		| ClassId::PullDown
		| ClassId::Civ3PullDown
		| ClassId::BaseButton
		| ClassId::FlatButton
		| ClassId::ProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::MultiDebug
		| ClassId::Demographics
		| ClassId::DiplomacyWindow
		| ClassId::EraSplash
		| ClassId::EspionageWindow
		| ClassId::GameSpyWindow
		| ClassId::NetStagingWindow
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::ComboBoxListBox
		| ClassId::ClickOnlyListBox
		| ClassId::CityWindowListBox
		| ClassId::ImprovementList
		| ClassId::ProductionList
		| ClassId::GameInterface
		| ClassId::Console
		| ClassId::FiltersWindow
		| ClassId::ConnectionWindow
		| ClassId::NetLobbyWindow
		| ClassId::NetSetupWindow
		| ClassId::LinkLossWindow
		| ClassId::PalaceView
		| ClassId::ComboBoxTopBar
		| ClassId::PlayerSetup
		| ClassId::BasePopup
		| ClassId::GamePopup
		| ClassId::MainMenu
		| ClassId::GreatBooksPopup
		| ClassId::SessionBeginWaitPopup
		| ClassId::AdvisorMessagePopup
		| ClassId::TutorialPopup
		| ClassId::ComboBoxListPopup
		| ClassId::ProgressBar
		| ClassId::RadioButton
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScrollBar
		| ClassId::SpaceShipView
		| ClassId::EditBox
		| ClassId::EditGroup
		| ClassId::TileStatsWindow
		| ClassId::FinancesAdvisor
		| ClassId::VictoryScreen
		| ClassId::HistographView
		| ClassId::WonderSplash
		| ClassId::WonderWindow
		| ClassId::WorldSetup => Window::on_double_clicked(),
		ClassId::CampaignRecordWindow => CampaignRecordWindow::on_double_clicked(cx, id, row_id),
		ClassId::AlphaSave => AlphaSave::on_double_clicked(cx, id),
		ClassId::Dialogs => Dialogs::on_double_clicked(),
		ClassId::ScenarioScreen => ScenarioScreen::on_double_clicked(cx, id, row_id),
	}
}

/// `void on_check_size(int32_t*, int32_t*, uint32_t*)`.
pub fn on_check_size(cx: &mut UiCx<'_>, id: WindowId) {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::GraphicWindow
		| ClassId::AdvisorChild
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::SorenAdvisor
		| ClassId::TechChooser
		| ClassId::TradeAdvisor
		| ClassId::AdvisorWindow
		| ClassId::CityView
		| ClassId::PreferencesWindow
		| ClassId::CampaignRecordWindow
		| ClassId::CheckBox
		| ClassId::SpriteBox
		| ClassId::CityManagementWindow
		| ClassId::Civilopedia
		| ClassId::PullDown
		| ClassId::Civ3PullDown
		| ClassId::BaseButton
		| ClassId::FlatButton
		| ClassId::ProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::MultiDebug
		| ClassId::Demographics
		| ClassId::DiplomacyWindow
		| ClassId::EraSplash
		| ClassId::EspionageWindow
		| ClassId::AlphaSave
		| ClassId::GameSpyWindow
		| ClassId::NetStagingWindow
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::ComboBoxListBox
		| ClassId::ClickOnlyListBox
		| ClassId::CityWindowListBox
		| ClassId::ImprovementList
		| ClassId::ProductionList
		| ClassId::GameInterface
		| ClassId::Console
		| ClassId::FiltersWindow
		| ClassId::ConnectionWindow
		| ClassId::NetLobbyWindow
		| ClassId::NetSetupWindow
		| ClassId::LinkLossWindow
		| ClassId::PalaceView
		| ClassId::ComboBoxTopBar
		| ClassId::PlayerSetup
		| ClassId::BasePopup
		| ClassId::GamePopup
		| ClassId::MainMenu
		| ClassId::GreatBooksPopup
		| ClassId::SessionBeginWaitPopup
		| ClassId::AdvisorMessagePopup
		| ClassId::TutorialPopup
		| ClassId::ComboBoxListPopup
		| ClassId::ProgressBar
		| ClassId::RadioButton
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::SpaceShipView
		| ClassId::EditBox
		| ClassId::EditGroup
		| ClassId::TileStatsWindow
		| ClassId::FinancesAdvisor
		| ClassId::VictoryScreen
		| ClassId::HistographView
		| ClassId::WonderSplash
		| ClassId::WonderWindow
		| ClassId::WorldSetup => Window::on_check_size(),
		ClassId::Dialogs => Dialogs::on_check_size(),
	}
}

/// `void on_resize(uint32_t, uint32_t)`.
pub fn on_resize(cx: &mut UiCx<'_>, id: WindowId, width: u32, height: u32) {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::GraphicWindow
		| ClassId::AdvisorChild
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::SorenAdvisor
		| ClassId::TechChooser
		| ClassId::TradeAdvisor
		| ClassId::AdvisorWindow
		| ClassId::CityView
		| ClassId::PreferencesWindow
		| ClassId::CampaignRecordWindow
		| ClassId::CheckBox
		| ClassId::SpriteBox
		| ClassId::CityManagementWindow
		| ClassId::Civilopedia
		| ClassId::PullDown
		| ClassId::Civ3PullDown
		| ClassId::BaseButton
		| ClassId::FlatButton
		| ClassId::ProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::MultiDebug
		| ClassId::Demographics
		| ClassId::DiplomacyWindow
		| ClassId::EraSplash
		| ClassId::EspionageWindow
		| ClassId::AlphaSave
		| ClassId::GameSpyWindow
		| ClassId::NetStagingWindow
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::ComboBoxListBox
		| ClassId::ClickOnlyListBox
		| ClassId::CityWindowListBox
		| ClassId::ImprovementList
		| ClassId::ProductionList
		| ClassId::GameInterface
		| ClassId::Console
		| ClassId::FiltersWindow
		| ClassId::ConnectionWindow
		| ClassId::NetLobbyWindow
		| ClassId::NetSetupWindow
		| ClassId::LinkLossWindow
		| ClassId::PalaceView
		| ClassId::ComboBoxTopBar
		| ClassId::PlayerSetup
		| ClassId::BasePopup
		| ClassId::GamePopup
		| ClassId::MainMenu
		| ClassId::GreatBooksPopup
		| ClassId::SessionBeginWaitPopup
		| ClassId::AdvisorMessagePopup
		| ClassId::TutorialPopup
		| ClassId::ComboBoxListPopup
		| ClassId::ProgressBar
		| ClassId::RadioButton
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::SpaceShipView
		| ClassId::EditBox
		| ClassId::EditGroup
		| ClassId::TileStatsWindow
		| ClassId::FinancesAdvisor
		| ClassId::VictoryScreen
		| ClassId::HistographView
		| ClassId::WonderSplash
		| ClassId::WonderWindow
		| ClassId::WorldSetup => Window::on_resize(),
		ClassId::Dialogs => Dialogs::on_resize(),
		ClassId::ScrollBar => ScrollBar::on_resize(cx, id, width, height),
	}
}

/// `bool is_graphic_window()`.
pub fn is_graphic_window(cx: &mut UiCx<'_>, id: WindowId) -> bool {
	match cx.ui.windows.class(id) {
		ClassId::Window => Window::is_graphic_window(),
		ClassId::GraphicWindow
		| ClassId::AdvisorChild
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::SorenAdvisor
		| ClassId::TechChooser
		| ClassId::TradeAdvisor
		| ClassId::AdvisorWindow
		| ClassId::CityView
		| ClassId::PreferencesWindow
		| ClassId::CampaignRecordWindow
		| ClassId::CheckBox
		| ClassId::SpriteBox
		| ClassId::CityManagementWindow
		| ClassId::Civilopedia
		| ClassId::PullDown
		| ClassId::Civ3PullDown
		| ClassId::BaseButton
		| ClassId::FlatButton
		| ClassId::ProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::MultiDebug
		| ClassId::Demographics
		| ClassId::DiplomacyWindow
		| ClassId::EraSplash
		| ClassId::EspionageWindow
		| ClassId::AlphaSave
		| ClassId::GameSpyWindow
		| ClassId::NetStagingWindow
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::ComboBoxListBox
		| ClassId::ClickOnlyListBox
		| ClassId::CityWindowListBox
		| ClassId::ImprovementList
		| ClassId::ProductionList
		| ClassId::GameInterface
		| ClassId::Console
		| ClassId::FiltersWindow
		| ClassId::ConnectionWindow
		| ClassId::NetLobbyWindow
		| ClassId::NetSetupWindow
		| ClassId::LinkLossWindow
		| ClassId::PalaceView
		| ClassId::ComboBoxTopBar
		| ClassId::PlayerSetup
		| ClassId::BasePopup
		| ClassId::GamePopup
		| ClassId::MainMenu
		| ClassId::GreatBooksPopup
		| ClassId::SessionBeginWaitPopup
		| ClassId::AdvisorMessagePopup
		| ClassId::TutorialPopup
		| ClassId::ComboBoxListPopup
		| ClassId::ProgressBar
		| ClassId::RadioButton
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::SpaceShipView
		| ClassId::EditBox
		| ClassId::EditGroup
		| ClassId::TileStatsWindow
		| ClassId::FinancesAdvisor
		| ClassId::VictoryScreen
		| ClassId::HistographView
		| ClassId::WonderSplash
		| ClassId::WonderWindow
		| ClassId::WorldSetup => GraphicWindow::is_graphic_window(),
		ClassId::Dialogs => Dialogs::is_graphic_window(),
	}
}

/// `void set_rects()`.
pub fn set_rects(cx: &mut UiCx<'_>, id: WindowId) {
	match cx.ui.windows.class(id) {
		ClassId::Window => Window::set_rects(cx, id),
		ClassId::GraphicWindow
		| ClassId::AdvisorChild
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::SorenAdvisor
		| ClassId::TechChooser
		| ClassId::TradeAdvisor
		| ClassId::AdvisorWindow
		| ClassId::CityView
		| ClassId::PreferencesWindow
		| ClassId::CampaignRecordWindow
		| ClassId::CheckBox
		| ClassId::SpriteBox
		| ClassId::CityManagementWindow
		| ClassId::Civilopedia
		| ClassId::PullDown
		| ClassId::Civ3PullDown
		| ClassId::BaseButton
		| ClassId::FlatButton
		| ClassId::ProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::MultiDebug
		| ClassId::Demographics
		| ClassId::DiplomacyWindow
		| ClassId::EraSplash
		| ClassId::EspionageWindow
		| ClassId::AlphaSave
		| ClassId::GameSpyWindow
		| ClassId::NetStagingWindow
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::ComboBoxListBox
		| ClassId::ClickOnlyListBox
		| ClassId::CityWindowListBox
		| ClassId::ImprovementList
		| ClassId::ProductionList
		| ClassId::GameInterface
		| ClassId::Console
		| ClassId::FiltersWindow
		| ClassId::ConnectionWindow
		| ClassId::NetLobbyWindow
		| ClassId::NetSetupWindow
		| ClassId::LinkLossWindow
		| ClassId::PalaceView
		| ClassId::ComboBoxTopBar
		| ClassId::PlayerSetup
		| ClassId::BasePopup
		| ClassId::GamePopup
		| ClassId::MainMenu
		| ClassId::GreatBooksPopup
		| ClassId::SessionBeginWaitPopup
		| ClassId::AdvisorMessagePopup
		| ClassId::TutorialPopup
		| ClassId::ComboBoxListPopup
		| ClassId::ProgressBar
		| ClassId::RadioButton
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::SpaceShipView
		| ClassId::EditBox
		| ClassId::EditGroup
		| ClassId::TileStatsWindow
		| ClassId::FinancesAdvisor
		| ClassId::VictoryScreen
		| ClassId::HistographView
		| ClassId::WonderSplash
		| ClassId::WonderWindow
		| ClassId::WorldSetup => GraphicWindow::set_rects(cx, id),
		ClassId::Dialogs => Dialogs::set_rects(cx, id),
	}
}

/// `void on_redraw_nc(int32_t)`.
pub fn on_redraw_nc(cx: &mut UiCx<'_>, id: WindowId, frame_part: i32) {
	match cx.ui.windows.class(id) {
		ClassId::Window => Window::on_redraw_nc(cx, id, frame_part),
		ClassId::GraphicWindow
		| ClassId::AdvisorChild
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::SorenAdvisor
		| ClassId::TechChooser
		| ClassId::TradeAdvisor
		| ClassId::AdvisorWindow
		| ClassId::CityView
		| ClassId::PreferencesWindow
		| ClassId::CampaignRecordWindow
		| ClassId::CheckBox
		| ClassId::SpriteBox
		| ClassId::CityManagementWindow
		| ClassId::Civilopedia
		| ClassId::PullDown
		| ClassId::Civ3PullDown
		| ClassId::BaseButton
		| ClassId::FlatButton
		| ClassId::ProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::MultiDebug
		| ClassId::Demographics
		| ClassId::DiplomacyWindow
		| ClassId::EraSplash
		| ClassId::EspionageWindow
		| ClassId::AlphaSave
		| ClassId::GameSpyWindow
		| ClassId::NetStagingWindow
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::ComboBoxListBox
		| ClassId::ClickOnlyListBox
		| ClassId::CityWindowListBox
		| ClassId::ImprovementList
		| ClassId::ProductionList
		| ClassId::GameInterface
		| ClassId::Console
		| ClassId::FiltersWindow
		| ClassId::ConnectionWindow
		| ClassId::NetLobbyWindow
		| ClassId::NetSetupWindow
		| ClassId::LinkLossWindow
		| ClassId::PalaceView
		| ClassId::ComboBoxTopBar
		| ClassId::PlayerSetup
		| ClassId::RadioButton
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::SpaceShipView
		| ClassId::EditBox
		| ClassId::EditGroup
		| ClassId::TileStatsWindow
		| ClassId::FinancesAdvisor
		| ClassId::VictoryScreen
		| ClassId::HistographView
		| ClassId::WonderSplash
		| ClassId::WonderWindow
		| ClassId::WorldSetup => GraphicWindow::on_redraw_nc(cx, id, frame_part),
		ClassId::Dialogs => Dialogs::on_redraw_nc(cx, id, frame_part),
		ClassId::BasePopup
		| ClassId::GamePopup
		| ClassId::MainMenu
		| ClassId::GreatBooksPopup
		| ClassId::SessionBeginWaitPopup
		| ClassId::AdvisorMessagePopup
		| ClassId::TutorialPopup
		| ClassId::ComboBoxListPopup => BasePopup::on_redraw_nc(cx, id, frame_part),
		ClassId::ProgressBar => ProgressBar::on_redraw_nc(cx, id, frame_part),
	}
}

/// `void on_post_redraw_nc_buffer(Surface*, int32_t)`.
pub fn on_post_redraw_nc_buffer(cx: &mut UiCx<'_>, id: WindowId) {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::GraphicWindow
		| ClassId::AdvisorChild
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::SorenAdvisor
		| ClassId::TechChooser
		| ClassId::TradeAdvisor
		| ClassId::AdvisorWindow
		| ClassId::CityView
		| ClassId::PreferencesWindow
		| ClassId::CampaignRecordWindow
		| ClassId::CheckBox
		| ClassId::SpriteBox
		| ClassId::CityManagementWindow
		| ClassId::Civilopedia
		| ClassId::PullDown
		| ClassId::Civ3PullDown
		| ClassId::BaseButton
		| ClassId::FlatButton
		| ClassId::ProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::MultiDebug
		| ClassId::Demographics
		| ClassId::DiplomacyWindow
		| ClassId::EraSplash
		| ClassId::EspionageWindow
		| ClassId::AlphaSave
		| ClassId::GameSpyWindow
		| ClassId::NetStagingWindow
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::ComboBoxListBox
		| ClassId::ClickOnlyListBox
		| ClassId::CityWindowListBox
		| ClassId::ImprovementList
		| ClassId::ProductionList
		| ClassId::GameInterface
		| ClassId::Console
		| ClassId::FiltersWindow
		| ClassId::ConnectionWindow
		| ClassId::NetLobbyWindow
		| ClassId::NetSetupWindow
		| ClassId::LinkLossWindow
		| ClassId::PalaceView
		| ClassId::ComboBoxTopBar
		| ClassId::PlayerSetup
		| ClassId::BasePopup
		| ClassId::GamePopup
		| ClassId::MainMenu
		| ClassId::GreatBooksPopup
		| ClassId::SessionBeginWaitPopup
		| ClassId::AdvisorMessagePopup
		| ClassId::TutorialPopup
		| ClassId::ComboBoxListPopup
		| ClassId::ProgressBar
		| ClassId::RadioButton
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::SpaceShipView
		| ClassId::EditBox
		| ClassId::EditGroup
		| ClassId::TileStatsWindow
		| ClassId::FinancesAdvisor
		| ClassId::VictoryScreen
		| ClassId::HistographView
		| ClassId::WonderSplash
		| ClassId::WonderWindow
		| ClassId::WorldSetup => Window::on_post_redraw_nc_buffer(),
		ClassId::Dialogs => Dialogs::on_post_redraw_nc_buffer(),
	}
}

/// `void on_paint(UiRect*)`.
pub fn on_paint(cx: &mut UiCx<'_>, id: WindowId, rect: Option<&mut UiRect>) {
	match cx.ui.windows.class(id) {
		ClassId::Window => Window::on_paint(cx, id, rect),
		ClassId::GraphicWindow
		| ClassId::AdvisorChild
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::SorenAdvisor
		| ClassId::TechChooser
		| ClassId::TradeAdvisor
		| ClassId::AdvisorWindow
		| ClassId::CityView
		| ClassId::PreferencesWindow
		| ClassId::CampaignRecordWindow
		| ClassId::CheckBox
		| ClassId::SpriteBox
		| ClassId::CityManagementWindow
		| ClassId::Civilopedia
		| ClassId::PullDown
		| ClassId::Civ3PullDown
		| ClassId::BaseButton
		| ClassId::FlatButton
		| ClassId::ProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::MultiDebug
		| ClassId::Demographics
		| ClassId::DiplomacyWindow
		| ClassId::EraSplash
		| ClassId::EspionageWindow
		| ClassId::AlphaSave
		| ClassId::GameSpyWindow
		| ClassId::NetStagingWindow
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::ComboBoxListBox
		| ClassId::ClickOnlyListBox
		| ClassId::CityWindowListBox
		| ClassId::ImprovementList
		| ClassId::ProductionList
		| ClassId::GameInterface
		| ClassId::Console
		| ClassId::FiltersWindow
		| ClassId::ConnectionWindow
		| ClassId::NetLobbyWindow
		| ClassId::NetSetupWindow
		| ClassId::LinkLossWindow
		| ClassId::PalaceView
		| ClassId::ComboBoxTopBar
		| ClassId::PlayerSetup
		| ClassId::BasePopup
		| ClassId::GamePopup
		| ClassId::MainMenu
		| ClassId::GreatBooksPopup
		| ClassId::SessionBeginWaitPopup
		| ClassId::AdvisorMessagePopup
		| ClassId::TutorialPopup
		| ClassId::ComboBoxListPopup
		| ClassId::ProgressBar
		| ClassId::RadioButton
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::SpaceShipView
		| ClassId::EditBox
		| ClassId::EditGroup
		| ClassId::TileStatsWindow
		| ClassId::FinancesAdvisor
		| ClassId::VictoryScreen
		| ClassId::HistographView
		| ClassId::WonderSplash
		| ClassId::WonderWindow
		| ClassId::WorldSetup => GraphicWindow::on_paint(cx, id),
		ClassId::Dialogs => Dialogs::on_paint(cx, id, rect),
	}
}

/// `void on_nc_paint(UiRect*, int32_t)`.
pub fn on_nc_paint(cx: &mut UiCx<'_>, id: WindowId, rect: Option<&mut UiRect>, frame_part: i32) {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::GraphicWindow
		| ClassId::AdvisorChild
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::SorenAdvisor
		| ClassId::TechChooser
		| ClassId::TradeAdvisor
		| ClassId::AdvisorWindow
		| ClassId::CityView
		| ClassId::PreferencesWindow
		| ClassId::CampaignRecordWindow
		| ClassId::CheckBox
		| ClassId::SpriteBox
		| ClassId::CityManagementWindow
		| ClassId::Civilopedia
		| ClassId::PullDown
		| ClassId::Civ3PullDown
		| ClassId::BaseButton
		| ClassId::FlatButton
		| ClassId::ProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::MultiDebug
		| ClassId::Demographics
		| ClassId::DiplomacyWindow
		| ClassId::EraSplash
		| ClassId::EspionageWindow
		| ClassId::AlphaSave
		| ClassId::GameSpyWindow
		| ClassId::NetStagingWindow
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::ComboBoxListBox
		| ClassId::ClickOnlyListBox
		| ClassId::CityWindowListBox
		| ClassId::ImprovementList
		| ClassId::ProductionList
		| ClassId::GameInterface
		| ClassId::Console
		| ClassId::FiltersWindow
		| ClassId::ConnectionWindow
		| ClassId::NetLobbyWindow
		| ClassId::NetSetupWindow
		| ClassId::LinkLossWindow
		| ClassId::PalaceView
		| ClassId::ComboBoxTopBar
		| ClassId::PlayerSetup
		| ClassId::BasePopup
		| ClassId::GamePopup
		| ClassId::MainMenu
		| ClassId::GreatBooksPopup
		| ClassId::SessionBeginWaitPopup
		| ClassId::AdvisorMessagePopup
		| ClassId::TutorialPopup
		| ClassId::ComboBoxListPopup
		| ClassId::ProgressBar
		| ClassId::RadioButton
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::SpaceShipView
		| ClassId::EditBox
		| ClassId::EditGroup
		| ClassId::TileStatsWindow
		| ClassId::FinancesAdvisor
		| ClassId::VictoryScreen
		| ClassId::HistographView
		| ClassId::WonderSplash
		| ClassId::WonderWindow
		| ClassId::WorldSetup => Window::on_nc_paint(cx, id, rect, frame_part),
		ClassId::Dialogs => Dialogs::on_nc_paint(cx, id, rect, frame_part),
	}
}

/// `uint32_t hide()` (slot 0x8).
pub fn hide(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::GraphicWindow
		| ClassId::AdvisorChild
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::SorenAdvisor
		| ClassId::TechChooser
		| ClassId::TradeAdvisor
		| ClassId::CityView
		| ClassId::CampaignRecordWindow
		| ClassId::CheckBox
		| ClassId::SpriteBox
		| ClassId::CityManagementWindow
		| ClassId::Civilopedia
		| ClassId::Credits
		| ClassId::MultiDebug
		| ClassId::Demographics
		| ClassId::DiplomacyWindow
		| ClassId::EraSplash
		| ClassId::GameSpyWindow
		| ClassId::NetStagingWindow
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::ComboBoxListBox
		| ClassId::ClickOnlyListBox
		| ClassId::CityWindowListBox
		| ClassId::ImprovementList
		| ClassId::ProductionList
		| ClassId::GameInterface
		| ClassId::Console
		| ClassId::FiltersWindow
		| ClassId::ConnectionWindow
		| ClassId::NetLobbyWindow
		| ClassId::NetSetupWindow
		| ClassId::LinkLossWindow
		| ClassId::PalaceView
		| ClassId::ComboBoxTopBar
		| ClassId::PlayerSetup
		| ClassId::BasePopup
		| ClassId::GamePopup
		| ClassId::MainMenu
		| ClassId::GreatBooksPopup
		| ClassId::SessionBeginWaitPopup
		| ClassId::AdvisorMessagePopup
		| ClassId::TutorialPopup
		| ClassId::ComboBoxListPopup
		| ClassId::ProgressBar
		| ClassId::RadioButton
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::SpaceShipView
		| ClassId::EditBox
		| ClassId::EditGroup
		| ClassId::TileStatsWindow
		| ClassId::FinancesAdvisor
		| ClassId::VictoryScreen
		| ClassId::HistographView
		| ClassId::WonderSplash
		| ClassId::WonderWindow
		| ClassId::WorldSetup => Window::hide(cx, id),
		ClassId::AdvisorWindow => AdvisorWindow::hide(cx, id),
		ClassId::PreferencesWindow => PreferencesWindow::hide(cx, id),
		ClassId::PullDown | ClassId::Civ3PullDown => PullDown::hide(cx, id),
		ClassId::BaseButton
		| ClassId::FlatButton
		| ClassId::ProductionButton
		| ClassId::CommandButton => {
			BaseButton::hide(cx, id);
			0
		}
		ClassId::EspionageWindow => EspionageWindow::hide(cx, id),
		ClassId::AlphaSave => AlphaSave::hide(cx, id),
		ClassId::Dialogs => Dialogs::hide(cx, id),
	}
}

/// `void on_hide()` (slot 0xf8).
pub fn on_hide(cx: &mut UiCx<'_>, id: WindowId) {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::GraphicWindow
		| ClassId::AdvisorChild
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::SorenAdvisor
		| ClassId::TechChooser
		| ClassId::TradeAdvisor
		| ClassId::AdvisorWindow
		| ClassId::CityView
		| ClassId::PreferencesWindow
		| ClassId::CampaignRecordWindow
		| ClassId::CheckBox
		| ClassId::SpriteBox
		| ClassId::CityManagementWindow
		| ClassId::Civilopedia
		| ClassId::PullDown
		| ClassId::Civ3PullDown
		| ClassId::BaseButton
		| ClassId::FlatButton
		| ClassId::ProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::MultiDebug
		| ClassId::Demographics
		| ClassId::DiplomacyWindow
		| ClassId::EraSplash
		| ClassId::EspionageWindow
		| ClassId::AlphaSave
		| ClassId::GameSpyWindow
		| ClassId::NetStagingWindow
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::ComboBoxListBox
		| ClassId::ClickOnlyListBox
		| ClassId::CityWindowListBox
		| ClassId::ImprovementList
		| ClassId::ProductionList
		| ClassId::GameInterface
		| ClassId::Console
		| ClassId::FiltersWindow
		| ClassId::ConnectionWindow
		| ClassId::NetLobbyWindow
		| ClassId::NetSetupWindow
		| ClassId::LinkLossWindow
		| ClassId::PalaceView
		| ClassId::ComboBoxTopBar
		| ClassId::PlayerSetup
		| ClassId::BasePopup
		| ClassId::ComboBoxListPopup
		| ClassId::ProgressBar
		| ClassId::RadioButton
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::SpaceShipView
		| ClassId::EditBox
		| ClassId::EditGroup
		| ClassId::TileStatsWindow
		| ClassId::FinancesAdvisor
		| ClassId::VictoryScreen
		| ClassId::HistographView
		| ClassId::WonderSplash
		| ClassId::WonderWindow
		| ClassId::WorldSetup => Window::on_hide(),
		ClassId::Dialogs => Dialogs::on_hide(),
		ClassId::GamePopup
		| ClassId::MainMenu
		| ClassId::GreatBooksPopup
		| ClassId::SessionBeginWaitPopup
		| ClassId::TutorialPopup => GamePopup::on_hide(cx, id),
		ClassId::AdvisorMessagePopup => AdvisorMessagePopup::on_hide(cx, id),
	}
}

/// `uint32_t release_modal()` (slot 0x114).
pub fn release_modal(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::GraphicWindow
		| ClassId::AdvisorChild
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::SorenAdvisor
		| ClassId::TechChooser
		| ClassId::TradeAdvisor
		| ClassId::AdvisorWindow
		| ClassId::CityView
		| ClassId::PreferencesWindow
		| ClassId::CampaignRecordWindow
		| ClassId::CheckBox
		| ClassId::SpriteBox
		| ClassId::CityManagementWindow
		| ClassId::Civilopedia
		| ClassId::PullDown
		| ClassId::Civ3PullDown
		| ClassId::BaseButton
		| ClassId::FlatButton
		| ClassId::ProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::MultiDebug
		| ClassId::Demographics
		| ClassId::DiplomacyWindow
		| ClassId::EraSplash
		| ClassId::EspionageWindow
		| ClassId::AlphaSave
		| ClassId::GameSpyWindow
		| ClassId::NetStagingWindow
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::ComboBoxListBox
		| ClassId::ClickOnlyListBox
		| ClassId::CityWindowListBox
		| ClassId::ImprovementList
		| ClassId::ProductionList
		| ClassId::GameInterface
		| ClassId::Console
		| ClassId::FiltersWindow
		| ClassId::ConnectionWindow
		| ClassId::NetLobbyWindow
		| ClassId::NetSetupWindow
		| ClassId::LinkLossWindow
		| ClassId::PalaceView
		| ClassId::ComboBoxTopBar
		| ClassId::PlayerSetup
		| ClassId::BasePopup
		| ClassId::GamePopup
		| ClassId::MainMenu
		| ClassId::GreatBooksPopup
		| ClassId::SessionBeginWaitPopup
		| ClassId::AdvisorMessagePopup
		| ClassId::TutorialPopup
		| ClassId::ComboBoxListPopup
		| ClassId::ProgressBar
		| ClassId::RadioButton
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::SpaceShipView
		| ClassId::EditBox
		| ClassId::EditGroup
		| ClassId::TileStatsWindow
		| ClassId::FinancesAdvisor
		| ClassId::VictoryScreen
		| ClassId::HistographView
		| ClassId::WonderSplash
		| ClassId::WonderWindow
		| ClassId::WorldSetup => Window::release_modal(cx, id),
		ClassId::Dialogs => Dialogs::release_modal(cx, id),
	}
}

/// `void set_dialog_focus(Window*)` (slot 0x130).
pub fn set_dialog_focus(cx: &mut UiCx<'_>, id: WindowId, target: Option<WindowId>) {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::GraphicWindow
		| ClassId::AdvisorChild
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::SorenAdvisor
		| ClassId::TechChooser
		| ClassId::TradeAdvisor
		| ClassId::AdvisorWindow
		| ClassId::CityView
		| ClassId::PreferencesWindow
		| ClassId::CampaignRecordWindow
		| ClassId::CheckBox
		| ClassId::SpriteBox
		| ClassId::CityManagementWindow
		| ClassId::Civilopedia
		| ClassId::PullDown
		| ClassId::Civ3PullDown
		| ClassId::BaseButton
		| ClassId::FlatButton
		| ClassId::ProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::MultiDebug
		| ClassId::Demographics
		| ClassId::DiplomacyWindow
		| ClassId::EraSplash
		| ClassId::EspionageWindow
		| ClassId::AlphaSave
		| ClassId::GameSpyWindow
		| ClassId::NetStagingWindow
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::ComboBoxListBox
		| ClassId::ClickOnlyListBox
		| ClassId::CityWindowListBox
		| ClassId::ImprovementList
		| ClassId::ProductionList
		| ClassId::GameInterface
		| ClassId::Console
		| ClassId::FiltersWindow
		| ClassId::ConnectionWindow
		| ClassId::NetLobbyWindow
		| ClassId::NetSetupWindow
		| ClassId::LinkLossWindow
		| ClassId::PalaceView
		| ClassId::ComboBoxTopBar
		| ClassId::PlayerSetup
		| ClassId::BasePopup
		| ClassId::GamePopup
		| ClassId::MainMenu
		| ClassId::GreatBooksPopup
		| ClassId::SessionBeginWaitPopup
		| ClassId::AdvisorMessagePopup
		| ClassId::TutorialPopup
		| ClassId::ComboBoxListPopup
		| ClassId::ProgressBar
		| ClassId::RadioButton
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::SpaceShipView
		| ClassId::EditBox
		| ClassId::EditGroup
		| ClassId::TileStatsWindow
		| ClassId::FinancesAdvisor
		| ClassId::VictoryScreen
		| ClassId::HistographView
		| ClassId::WonderSplash
		| ClassId::WonderWindow
		| ClassId::WorldSetup => Window::set_dialog_focus(cx, id, target),
		ClassId::Dialogs => Dialogs::set_dialog_focus(cx, id, target),
	}
}

/// `uint32_t on_key_click(uint32_t, int32_t)` (slot 0x8c).
pub fn on_key_click(cx: &mut UiCx<'_>, id: WindowId, character: u32, key: i32) -> u32 {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::GraphicWindow
		| ClassId::AdvisorChild
		| ClassId::CultureAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::TradeAdvisor
		| ClassId::CheckBox
		| ClassId::SpriteBox
		| ClassId::MultiDebug
		| ClassId::ListBox
		| ClassId::ComboBoxListBox
		| ClassId::ClickOnlyListBox
		| ClassId::CityWindowListBox
		| ClassId::ImprovementList
		| ClassId::ProductionList
		| ClassId::GameInterface
		| ClassId::ComboBoxTopBar
		| ClassId::ProgressBar
		| ClassId::RadioButton
		| ClassId::ScenarioScreen
		| ClassId::EditGroup
		| ClassId::FinancesAdvisor => Window::on_key_click(),
		ClassId::DomesticAdvisor => DomesticAdvisor::on_key_click(cx, id, key),
		ClassId::ForeignAdvisor => ForeignAdvisor::on_key_click(id, character, key),
		ClassId::SorenAdvisor => SorenAdvisor::on_key_click(cx, id, key),
		ClassId::TechChooser => TechChooser::on_key_click(cx, id, character, key),
		ClassId::AdvisorWindow => AdvisorWindow::on_key_click(cx, id, character, key),
		ClassId::CityView => CityView::on_key_click(cx, id, key),
		ClassId::PreferencesWindow => PreferencesWindow::on_key_click(cx, id, key),
		ClassId::CampaignRecordWindow => CampaignRecordWindow::on_key_click(cx, id, character, key),
		ClassId::CityManagementWindow => CityManagementWindow::on_key_click(cx, id, key),
		ClassId::Civilopedia => Civilopedia::on_key_click(cx, id, key),
		ClassId::PullDown | ClassId::Civ3PullDown => PullDown::on_key_click(cx, id, character, key),
		ClassId::BaseButton
		| ClassId::FlatButton
		| ClassId::ProductionButton
		| ClassId::CommandButton => BaseButton::on_key_click(),
		ClassId::Credits => Credits::on_key_click(cx, id, key),
		ClassId::Demographics => Demographics::on_key_click(cx, id, key),
		ClassId::DiplomacyWindow => DiplomacyWindow::on_key_click(cx, id, character, key),
		ClassId::EraSplash => EraSplash::on_key_click(cx, id, character, key),
		ClassId::EspionageWindow => EspionageWindow::on_key_click(cx, id, key),
		ClassId::AlphaSave => AlphaSave::on_key_click(cx, id, character, key),
		ClassId::GameSpyWindow => GameSpyWindow::on_key_click(cx, id, key),
		ClassId::NetStagingWindow => NetStagingWindow::on_key_click(),
		ClassId::Governor => Governor::on_key_click(cx, id, key),
		ClassId::HallOfFame => HallOfFame::on_key_click(cx, id, character, key),
		ClassId::Dialogs => Dialogs::on_key_click(),
		ClassId::Console => Console::on_key_click(cx, id, character, key),
		ClassId::FiltersWindow => FiltersWindow::on_key_click(cx, id, key),
		ClassId::ConnectionWindow => ConnectionWindow::on_key_click(cx, id, key),
		ClassId::NetLobbyWindow => NetLobbyWindow::on_key_click(cx, id, key),
		ClassId::NetSetupWindow => NetSetupWindow::on_key_click(cx, id, key),
		ClassId::LinkLossWindow => LinkLossWindow::on_key_click(),
		ClassId::PalaceView => PalaceView::on_key_click(cx, id, character, key),
		ClassId::PlayerSetup => PlayerSetup::on_key_click(cx, id, character, key),
		ClassId::BasePopup
		| ClassId::GamePopup
		| ClassId::GreatBooksPopup
		| ClassId::SessionBeginWaitPopup
		| ClassId::AdvisorMessagePopup
		| ClassId::TutorialPopup
		| ClassId::ComboBoxListPopup => BasePopup::on_key_click(cx, id, character, key),
		ClassId::MainMenu => MainMenu::on_key_click(cx, id, character, key),
		ClassId::RankView => RankView::on_key_click(cx, id, character, key),
		ClassId::RemasterSettingsDialog => RemasterSettingsDialog::on_key_click(cx, id, key),
		ClassId::ReplayScreen => ReplayScreen::on_key_click(cx, id, character, key),
		ClassId::ScrollBar => ScrollBar::on_key_click(cx, id, key),
		ClassId::SpaceShipView => SpaceShipView::on_key_click(cx, id, key),
		ClassId::EditBox => EditBox::on_key_click(cx, id, character, key),
		ClassId::TileStatsWindow => TileStatsWindow::on_key_click(cx, id, character, key),
		ClassId::VictoryScreen => VictoryScreen::on_key_click(cx, id, character, key),
		ClassId::HistographView => HistographView::on_key_click(cx, id, character, key),
		ClassId::WonderSplash => WonderSplash::on_key_click(cx, id, key),
		ClassId::WonderWindow => WonderWindow::on_key_click(cx, id, key),
		ClassId::WorldSetup => WorldSetup::on_key_click(cx, id, character, key),
	}
}

/// `uint32_t show(uint32_t)` (slot 0x4).
pub fn show(cx: &mut UiCx<'_>, id: WindowId, flags: u32) -> u32 {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::GraphicWindow
		| ClassId::AdvisorChild
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::SorenAdvisor
		| ClassId::TechChooser
		| ClassId::TradeAdvisor
		| ClassId::AdvisorWindow
		| ClassId::CityView
		| ClassId::PreferencesWindow
		| ClassId::CampaignRecordWindow
		| ClassId::CheckBox
		| ClassId::SpriteBox
		| ClassId::CityManagementWindow
		| ClassId::Civilopedia
		| ClassId::PullDown
		| ClassId::Civ3PullDown
		| ClassId::BaseButton
		| ClassId::FlatButton
		| ClassId::ProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::MultiDebug
		| ClassId::Demographics
		| ClassId::EraSplash
		| ClassId::EspionageWindow
		| ClassId::GameSpyWindow
		| ClassId::NetStagingWindow
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::ComboBoxListBox
		| ClassId::ClickOnlyListBox
		| ClassId::CityWindowListBox
		| ClassId::ImprovementList
		| ClassId::ProductionList
		| ClassId::GameInterface
		| ClassId::Console
		| ClassId::FiltersWindow
		| ClassId::ConnectionWindow
		| ClassId::NetLobbyWindow
		| ClassId::NetSetupWindow
		| ClassId::LinkLossWindow
		| ClassId::PalaceView
		| ClassId::ComboBoxTopBar
		| ClassId::PlayerSetup
		| ClassId::BasePopup
		| ClassId::GamePopup
		| ClassId::MainMenu
		| ClassId::GreatBooksPopup
		| ClassId::SessionBeginWaitPopup
		| ClassId::AdvisorMessagePopup
		| ClassId::TutorialPopup
		| ClassId::ComboBoxListPopup
		| ClassId::ProgressBar
		| ClassId::RadioButton
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::SpaceShipView
		| ClassId::EditBox
		| ClassId::EditGroup
		| ClassId::TileStatsWindow
		| ClassId::FinancesAdvisor
		| ClassId::VictoryScreen
		| ClassId::HistographView
		| ClassId::WonderSplash
		| ClassId::WonderWindow
		| ClassId::WorldSetup => Window::show(cx, id, flags),
		ClassId::DiplomacyWindow => DiplomacyWindow::show(cx, id, flags),
		ClassId::AlphaSave => AlphaSave::show(cx, id),
		ClassId::Dialogs => Dialogs::show(cx, id, flags),
	}
}

/// `void on_show()` (slot 0xfc).
pub fn on_show(cx: &mut UiCx<'_>, id: WindowId) {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::GraphicWindow
		| ClassId::AdvisorChild
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::SorenAdvisor
		| ClassId::TechChooser
		| ClassId::TradeAdvisor
		| ClassId::AdvisorWindow
		| ClassId::CityView
		| ClassId::PreferencesWindow
		| ClassId::CampaignRecordWindow
		| ClassId::CheckBox
		| ClassId::SpriteBox
		| ClassId::CityManagementWindow
		| ClassId::Civilopedia
		| ClassId::PullDown
		| ClassId::Civ3PullDown
		| ClassId::BaseButton
		| ClassId::FlatButton
		| ClassId::ProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::MultiDebug
		| ClassId::Demographics
		| ClassId::DiplomacyWindow
		| ClassId::EraSplash
		| ClassId::EspionageWindow
		| ClassId::AlphaSave
		| ClassId::GameSpyWindow
		| ClassId::NetStagingWindow
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::ComboBoxListBox
		| ClassId::ClickOnlyListBox
		| ClassId::CityWindowListBox
		| ClassId::ImprovementList
		| ClassId::ProductionList
		| ClassId::GameInterface
		| ClassId::Console
		| ClassId::FiltersWindow
		| ClassId::ConnectionWindow
		| ClassId::NetLobbyWindow
		| ClassId::NetSetupWindow
		| ClassId::LinkLossWindow
		| ClassId::PalaceView
		| ClassId::ComboBoxTopBar
		| ClassId::PlayerSetup
		| ClassId::BasePopup
		| ClassId::ComboBoxListPopup
		| ClassId::ProgressBar
		| ClassId::RadioButton
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::SpaceShipView
		| ClassId::EditBox
		| ClassId::EditGroup
		| ClassId::TileStatsWindow
		| ClassId::FinancesAdvisor
		| ClassId::VictoryScreen
		| ClassId::HistographView
		| ClassId::WonderSplash
		| ClassId::WonderWindow
		| ClassId::WorldSetup => Window::on_show(),
		ClassId::Dialogs => Dialogs::on_show(),
		ClassId::GamePopup
		| ClassId::MainMenu
		| ClassId::GreatBooksPopup
		| ClassId::SessionBeginWaitPopup
		| ClassId::AdvisorMessagePopup
		| ClassId::TutorialPopup => GamePopup::on_show(cx, id),
	}
}

/// `void on_redraw()` (slot 0x58).
pub fn on_redraw(cx: &mut UiCx<'_>, id: WindowId) {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::GraphicWindow
		| ClassId::BaseButton
		| ClassId::ComboBoxTopBar
		| ClassId::TileStatsWindow => Window::on_redraw(),
		ClassId::AdvisorChild => AdvisorChild::on_redraw(cx, id),
		ClassId::CultureAdvisor => CultureAdvisor::on_redraw(cx, id),
		ClassId::DomesticAdvisor => DomesticAdvisor::on_redraw(cx, id),
		ClassId::ForeignAdvisor => ForeignAdvisor::on_redraw(cx, id),
		ClassId::MilitaryAdvisor => MilitaryAdvisor::on_redraw(cx, id),
		ClassId::SorenAdvisor => SorenAdvisor::on_redraw(cx, id),
		ClassId::TechChooser => TechChooser::on_redraw(cx, id),
		ClassId::TradeAdvisor => TradeAdvisor::on_redraw(cx, id),
		ClassId::AdvisorWindow => AdvisorWindow::on_redraw(cx, id),
		ClassId::CityView => CityView::on_redraw(cx, id),
		ClassId::PreferencesWindow => PreferencesWindow::on_redraw(cx, id),
		ClassId::CampaignRecordWindow => CampaignRecordWindow::on_redraw(cx, id),
		ClassId::CheckBox => CheckBox::on_redraw(cx, id),
		ClassId::SpriteBox => SpriteBox::on_redraw(cx, id),
		ClassId::CityManagementWindow => CityManagementWindow::on_redraw(cx, id),
		ClassId::Civilopedia => Civilopedia::on_redraw(cx, id),
		ClassId::PullDown | ClassId::Civ3PullDown => PullDown::on_redraw(cx, id),
		ClassId::FlatButton | ClassId::CommandButton => FlatButton::on_redraw(cx, id),
		ClassId::ProductionButton => ProductionButton::on_redraw(cx, id),
		ClassId::Credits => Credits::on_redraw(cx, id),
		ClassId::MultiDebug => MultiDebug::on_redraw(),
		ClassId::Demographics => Demographics::on_redraw(cx, id),
		ClassId::DiplomacyWindow => DiplomacyWindow::on_redraw(cx, id),
		ClassId::EraSplash => EraSplash::on_redraw(cx, id),
		ClassId::EspionageWindow => EspionageWindow::on_redraw(cx, id),
		ClassId::AlphaSave => AlphaSave::on_redraw(cx, id),
		ClassId::GameSpyWindow => GameSpyWindow::on_redraw(cx, id),
		ClassId::NetStagingWindow => NetStagingWindow::on_redraw(),
		ClassId::Governor => Governor::on_redraw(cx, id),
		ClassId::HallOfFame => HallOfFame::on_redraw(cx, id),
		ClassId::ListBox => ListBox::on_redraw(cx, id),
		ClassId::ComboBoxListBox => ComboBoxListBox::on_redraw(cx, id),
		ClassId::Dialogs => Dialogs::on_redraw(cx, id),
		ClassId::ClickOnlyListBox
		| ClassId::CityWindowListBox
		| ClassId::ImprovementList
		| ClassId::ProductionList => ClickOnlyListBox::on_redraw(cx, id),
		ClassId::GameInterface => GameInterface::on_redraw(cx, id),
		ClassId::Console => Console::on_redraw(cx, id),
		ClassId::FiltersWindow => FiltersWindow::on_redraw(cx, id),
		ClassId::ConnectionWindow => ConnectionWindow::on_redraw(cx, id),
		ClassId::NetLobbyWindow => NetLobbyWindow::on_redraw(cx, id),
		ClassId::NetSetupWindow => NetSetupWindow::on_redraw(cx, id),
		ClassId::LinkLossWindow => LinkLossWindow::on_redraw(cx, id),
		ClassId::PalaceView => PalaceView::on_redraw(cx, id),
		ClassId::PlayerSetup => PlayerSetup::on_redraw(cx, id),
		ClassId::BasePopup
		| ClassId::GamePopup
		| ClassId::MainMenu
		| ClassId::GreatBooksPopup
		| ClassId::SessionBeginWaitPopup
		| ClassId::AdvisorMessagePopup
		| ClassId::ComboBoxListPopup => BasePopup::on_redraw(cx, id),
		ClassId::TutorialPopup => TutorialPopup::on_redraw(cx, id),
		ClassId::ProgressBar => ProgressBar::on_redraw(cx, id),
		ClassId::RadioButton => RadioButton::on_redraw(cx, id),
		ClassId::RankView => RankView::on_redraw(cx, id),
		ClassId::RemasterSettingsDialog => RemasterSettingsDialog::on_redraw(cx, id),
		ClassId::ReplayScreen => ReplayScreen::on_redraw(cx, id),
		ClassId::ScenarioScreen => ScenarioScreen::on_redraw(cx, id),
		ClassId::ScrollBar => ScrollBar::on_redraw(cx, id),
		ClassId::SpaceShipView => SpaceShipView::on_redraw(cx, id),
		ClassId::EditBox => EditBox::on_redraw(cx, id),
		ClassId::EditGroup => EditGroup::on_redraw(cx, id),
		ClassId::FinancesAdvisor => FinancesAdvisor::on_redraw(cx, id),
		ClassId::VictoryScreen => VictoryScreen::on_redraw(cx, id),
		ClassId::HistographView => HistographView::on_redraw(cx, id),
		ClassId::WonderSplash => WonderSplash::on_redraw(cx, id),
		ClassId::WonderWindow => WonderWindow::on_redraw(cx, id),
		ClassId::WorldSetup => WorldSetup::on_redraw(cx, id),
	}
}

/// `uint32_t update()` (slot 0x128).
pub fn update(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
	match cx.ui.windows.class(id) {
		ClassId::Window => Window::update(),
		ClassId::GraphicWindow
		| ClassId::AdvisorChild
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::SorenAdvisor
		| ClassId::TechChooser
		| ClassId::TradeAdvisor
		| ClassId::AdvisorWindow
		| ClassId::CityView
		| ClassId::PreferencesWindow
		| ClassId::CampaignRecordWindow
		| ClassId::CheckBox
		| ClassId::SpriteBox
		| ClassId::CityManagementWindow
		| ClassId::Civilopedia
		| ClassId::PullDown
		| ClassId::Civ3PullDown
		| ClassId::BaseButton
		| ClassId::FlatButton
		| ClassId::ProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::MultiDebug
		| ClassId::Demographics
		| ClassId::DiplomacyWindow
		| ClassId::EraSplash
		| ClassId::EspionageWindow
		| ClassId::AlphaSave
		| ClassId::GameSpyWindow
		| ClassId::NetStagingWindow
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::ComboBoxListBox
		| ClassId::ClickOnlyListBox
		| ClassId::CityWindowListBox
		| ClassId::ImprovementList
		| ClassId::ProductionList
		| ClassId::GameInterface
		| ClassId::Console
		| ClassId::FiltersWindow
		| ClassId::ConnectionWindow
		| ClassId::NetLobbyWindow
		| ClassId::NetSetupWindow
		| ClassId::LinkLossWindow
		| ClassId::PalaceView
		| ClassId::ComboBoxTopBar
		| ClassId::PlayerSetup
		| ClassId::BasePopup
		| ClassId::GamePopup
		| ClassId::MainMenu
		| ClassId::GreatBooksPopup
		| ClassId::SessionBeginWaitPopup
		| ClassId::AdvisorMessagePopup
		| ClassId::TutorialPopup
		| ClassId::ComboBoxListPopup
		| ClassId::ProgressBar
		| ClassId::RadioButton
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::SpaceShipView
		| ClassId::EditBox
		| ClassId::EditGroup
		| ClassId::TileStatsWindow
		| ClassId::FinancesAdvisor
		| ClassId::VictoryScreen
		| ClassId::HistographView
		| ClassId::WonderSplash
		| ClassId::WonderWindow
		| ClassId::WorldSetup => GraphicWindow::update(cx, id),
		ClassId::Dialogs => Dialogs::update(cx, id),
	}
}

/// `uint32_t redraw()` (slot 0x124).
pub fn redraw(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
	match cx.ui.windows.class(id) {
		ClassId::Window => Window::redraw(),
		ClassId::GraphicWindow
		| ClassId::AdvisorChild
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::SorenAdvisor
		| ClassId::TechChooser
		| ClassId::TradeAdvisor
		| ClassId::AdvisorWindow
		| ClassId::CityView
		| ClassId::PreferencesWindow
		| ClassId::CampaignRecordWindow
		| ClassId::CheckBox
		| ClassId::SpriteBox
		| ClassId::CityManagementWindow
		| ClassId::Civilopedia
		| ClassId::PullDown
		| ClassId::Civ3PullDown
		| ClassId::BaseButton
		| ClassId::FlatButton
		| ClassId::ProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::MultiDebug
		| ClassId::Demographics
		| ClassId::DiplomacyWindow
		| ClassId::EraSplash
		| ClassId::EspionageWindow
		| ClassId::AlphaSave
		| ClassId::GameSpyWindow
		| ClassId::NetStagingWindow
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::ComboBoxListBox
		| ClassId::ClickOnlyListBox
		| ClassId::CityWindowListBox
		| ClassId::ImprovementList
		| ClassId::ProductionList
		| ClassId::GameInterface
		| ClassId::Console
		| ClassId::FiltersWindow
		| ClassId::ConnectionWindow
		| ClassId::NetLobbyWindow
		| ClassId::NetSetupWindow
		| ClassId::LinkLossWindow
		| ClassId::PalaceView
		| ClassId::ComboBoxTopBar
		| ClassId::PlayerSetup
		| ClassId::BasePopup
		| ClassId::GamePopup
		| ClassId::MainMenu
		| ClassId::GreatBooksPopup
		| ClassId::SessionBeginWaitPopup
		| ClassId::AdvisorMessagePopup
		| ClassId::TutorialPopup
		| ClassId::ComboBoxListPopup
		| ClassId::ProgressBar
		| ClassId::RadioButton
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::SpaceShipView
		| ClassId::EditBox
		| ClassId::EditGroup
		| ClassId::TileStatsWindow
		| ClassId::FinancesAdvisor
		| ClassId::VictoryScreen
		| ClassId::HistographView
		| ClassId::WonderSplash
		| ClassId::WonderWindow
		| ClassId::WorldSetup => GraphicWindow::redraw(cx, id),
		ClassId::Dialogs => Dialogs::redraw(cx, id),
	}
}

/// `void on_lose_mouse_capture()` (slot 0x10).
pub fn on_lose_mouse_capture(cx: &mut UiCx<'_>, id: WindowId) {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::GraphicWindow
		| ClassId::AdvisorChild
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::SorenAdvisor
		| ClassId::TechChooser
		| ClassId::TradeAdvisor
		| ClassId::AdvisorWindow
		| ClassId::CityView
		| ClassId::PreferencesWindow
		| ClassId::CampaignRecordWindow
		| ClassId::CheckBox
		| ClassId::SpriteBox
		| ClassId::CityManagementWindow
		| ClassId::Civilopedia
		| ClassId::PullDown
		| ClassId::Civ3PullDown
		| ClassId::BaseButton
		| ClassId::FlatButton
		| ClassId::ProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::MultiDebug
		| ClassId::Demographics
		| ClassId::DiplomacyWindow
		| ClassId::EraSplash
		| ClassId::EspionageWindow
		| ClassId::AlphaSave
		| ClassId::GameSpyWindow
		| ClassId::NetStagingWindow
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::ComboBoxListBox
		| ClassId::ClickOnlyListBox
		| ClassId::CityWindowListBox
		| ClassId::ImprovementList
		| ClassId::ProductionList
		| ClassId::GameInterface
		| ClassId::Console
		| ClassId::FiltersWindow
		| ClassId::ConnectionWindow
		| ClassId::NetLobbyWindow
		| ClassId::NetSetupWindow
		| ClassId::LinkLossWindow
		| ClassId::PalaceView
		| ClassId::ComboBoxTopBar
		| ClassId::PlayerSetup
		| ClassId::BasePopup
		| ClassId::GamePopup
		| ClassId::MainMenu
		| ClassId::GreatBooksPopup
		| ClassId::SessionBeginWaitPopup
		| ClassId::AdvisorMessagePopup
		| ClassId::TutorialPopup
		| ClassId::ComboBoxListPopup
		| ClassId::ProgressBar
		| ClassId::RadioButton
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::SpaceShipView
		| ClassId::EditBox
		| ClassId::EditGroup
		| ClassId::TileStatsWindow
		| ClassId::FinancesAdvisor
		| ClassId::VictoryScreen
		| ClassId::HistographView
		| ClassId::WonderSplash
		| ClassId::WonderWindow
		| ClassId::WorldSetup => Window::on_lose_mouse_capture(),
		ClassId::Dialogs => Dialogs::on_lose_mouse_capture(),
	}
}

/// `void reset()` (slot 0x170).
pub fn reset(cx: &mut UiCx<'_>, id: WindowId) {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::GraphicWindow
		| ClassId::AdvisorWindow
		| ClassId::CityView
		| ClassId::PreferencesWindow
		| ClassId::CampaignRecordWindow
		| ClassId::CheckBox
		| ClassId::SpriteBox
		| ClassId::CityManagementWindow
		| ClassId::Civilopedia
		| ClassId::PullDown
		| ClassId::Civ3PullDown
		| ClassId::Credits
		| ClassId::MultiDebug
		| ClassId::Demographics
		| ClassId::EraSplash
		| ClassId::EspionageWindow
		| ClassId::AlphaSave
		| ClassId::GameSpyWindow
		| ClassId::NetStagingWindow
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::ComboBoxListBox
		| ClassId::ClickOnlyListBox
		| ClassId::CityWindowListBox
		| ClassId::ImprovementList
		| ClassId::ProductionList
		| ClassId::GameInterface
		| ClassId::Console
		| ClassId::FiltersWindow
		| ClassId::ConnectionWindow
		| ClassId::NetLobbyWindow
		| ClassId::NetSetupWindow
		| ClassId::LinkLossWindow
		| ClassId::PalaceView
		| ClassId::ComboBoxTopBar
		| ClassId::PlayerSetup
		| ClassId::ProgressBar
		| ClassId::RadioButton
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::SpaceShipView
		| ClassId::EditBox
		| ClassId::EditGroup
		| ClassId::TileStatsWindow
		| ClassId::VictoryScreen
		| ClassId::HistographView
		| ClassId::WonderSplash
		| ClassId::WonderWindow
		| ClassId::WorldSetup => Window::reset(),
		ClassId::AdvisorChild => AdvisorChild::reset(),
		ClassId::CultureAdvisor => CultureAdvisor::reset(cx, id),
		ClassId::DomesticAdvisor => DomesticAdvisor::reset(),
		ClassId::ForeignAdvisor => ForeignAdvisor::reset(),
		ClassId::MilitaryAdvisor => MilitaryAdvisor::reset(),
		ClassId::SorenAdvisor => SorenAdvisor::reset(),
		ClassId::TechChooser => TechChooser::reset(),
		ClassId::TradeAdvisor => TradeAdvisor::reset(),
		ClassId::BaseButton => BaseButton::close(cx, id),
		ClassId::FlatButton | ClassId::ProductionButton | ClassId::CommandButton => {
			FlatButton::reset(cx, id)
		}
		ClassId::DiplomacyWindow => DiplomacyWindow::reset(),
		ClassId::Dialogs => Dialogs::reset(),
		ClassId::BasePopup | ClassId::ComboBoxListPopup => BasePopup::reset(),
		ClassId::GamePopup
		| ClassId::MainMenu
		| ClassId::GreatBooksPopup
		| ClassId::SessionBeginWaitPopup
		| ClassId::AdvisorMessagePopup
		| ClassId::TutorialPopup => GamePopup::reset(),
		ClassId::FinancesAdvisor => FinancesAdvisor::reset(),
	}
}

/// `uint32_t resize(int32_t, int32_t, uint32_t, uint32_t)` (slot 0xc).
pub fn resize(
	cx: &mut UiCx<'_>,
	id: WindowId,
	width: i32,
	height: i32,
	client: u32,
	bits: u32,
) -> u32 {
	match cx.ui.windows.class(id) {
		ClassId::Window => {
			Window::resize(cx, id, width, height, client);
			0
		}
		ClassId::GraphicWindow
		| ClassId::AdvisorChild
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::SorenAdvisor
		| ClassId::TechChooser
		| ClassId::TradeAdvisor
		| ClassId::AdvisorWindow
		| ClassId::CityView
		| ClassId::PreferencesWindow
		| ClassId::CampaignRecordWindow
		| ClassId::CheckBox
		| ClassId::SpriteBox
		| ClassId::CityManagementWindow
		| ClassId::Civilopedia
		| ClassId::PullDown
		| ClassId::Civ3PullDown
		| ClassId::BaseButton
		| ClassId::FlatButton
		| ClassId::ProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::MultiDebug
		| ClassId::Demographics
		| ClassId::DiplomacyWindow
		| ClassId::EraSplash
		| ClassId::EspionageWindow
		| ClassId::AlphaSave
		| ClassId::GameSpyWindow
		| ClassId::NetStagingWindow
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::ComboBoxListBox
		| ClassId::ClickOnlyListBox
		| ClassId::CityWindowListBox
		| ClassId::ImprovementList
		| ClassId::ProductionList
		| ClassId::GameInterface
		| ClassId::Console
		| ClassId::FiltersWindow
		| ClassId::ConnectionWindow
		| ClassId::NetLobbyWindow
		| ClassId::NetSetupWindow
		| ClassId::LinkLossWindow
		| ClassId::PalaceView
		| ClassId::ComboBoxTopBar
		| ClassId::PlayerSetup
		| ClassId::BasePopup
		| ClassId::GamePopup
		| ClassId::MainMenu
		| ClassId::GreatBooksPopup
		| ClassId::SessionBeginWaitPopup
		| ClassId::AdvisorMessagePopup
		| ClassId::TutorialPopup
		| ClassId::ComboBoxListPopup
		| ClassId::ProgressBar
		| ClassId::RadioButton
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::SpaceShipView
		| ClassId::EditBox
		| ClassId::EditGroup
		| ClassId::TileStatsWindow
		| ClassId::FinancesAdvisor
		| ClassId::VictoryScreen
		| ClassId::HistographView
		| ClassId::WonderSplash
		| ClassId::WonderWindow
		| ClassId::WorldSetup => GraphicWindow::resize(cx, id, width, height, client, bits),
		ClassId::Dialogs => Dialogs::resize(cx, id, width, height, client, bits),
	}
}

/// `int32_t set_modal(uint32_t, uint32_t (*)(), Window*)` (slot 0x110).
pub fn set_modal(
	cx: &mut UiCx<'_>,
	id: WindowId,
	flags: u32,
	poll: Option<ModalPoll>,
	other: Option<WindowId>,
) -> i32 {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::GraphicWindow
		| ClassId::AdvisorChild
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::SorenAdvisor
		| ClassId::TechChooser
		| ClassId::TradeAdvisor
		| ClassId::AdvisorWindow
		| ClassId::CityView
		| ClassId::PreferencesWindow
		| ClassId::CampaignRecordWindow
		| ClassId::CheckBox
		| ClassId::SpriteBox
		| ClassId::CityManagementWindow
		| ClassId::Civilopedia
		| ClassId::PullDown
		| ClassId::Civ3PullDown
		| ClassId::BaseButton
		| ClassId::FlatButton
		| ClassId::ProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::MultiDebug
		| ClassId::Demographics
		| ClassId::DiplomacyWindow
		| ClassId::EraSplash
		| ClassId::EspionageWindow
		| ClassId::AlphaSave
		| ClassId::GameSpyWindow
		| ClassId::NetStagingWindow
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::ComboBoxListBox
		| ClassId::ClickOnlyListBox
		| ClassId::CityWindowListBox
		| ClassId::ImprovementList
		| ClassId::ProductionList
		| ClassId::GameInterface
		| ClassId::Console
		| ClassId::FiltersWindow
		| ClassId::ConnectionWindow
		| ClassId::NetLobbyWindow
		| ClassId::NetSetupWindow
		| ClassId::LinkLossWindow
		| ClassId::PalaceView
		| ClassId::ComboBoxTopBar
		| ClassId::PlayerSetup
		| ClassId::BasePopup
		| ClassId::GamePopup
		| ClassId::MainMenu
		| ClassId::GreatBooksPopup
		| ClassId::SessionBeginWaitPopup
		| ClassId::AdvisorMessagePopup
		| ClassId::TutorialPopup
		| ClassId::ComboBoxListPopup
		| ClassId::ProgressBar
		| ClassId::RadioButton
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::SpaceShipView
		| ClassId::EditBox
		| ClassId::EditGroup
		| ClassId::TileStatsWindow
		| ClassId::FinancesAdvisor
		| ClassId::VictoryScreen
		| ClassId::HistographView
		| ClassId::WonderSplash
		| ClassId::WonderWindow
		| ClassId::WorldSetup => Window::set_modal(cx, id, flags, poll, other),
		ClassId::Dialogs => Dialogs::set_modal(cx, id, flags, poll, other),
	}
}

/// `void on_dialog_focus(uint32_t)` (slot 0xf0).
pub fn on_dialog_focus(cx: &mut UiCx<'_>, id: WindowId, has_focus: u32) {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::GraphicWindow
		| ClassId::AdvisorChild
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::SorenAdvisor
		| ClassId::TechChooser
		| ClassId::TradeAdvisor
		| ClassId::AdvisorWindow
		| ClassId::CityView
		| ClassId::PreferencesWindow
		| ClassId::CampaignRecordWindow
		| ClassId::CityManagementWindow
		| ClassId::Civilopedia
		| ClassId::PullDown
		| ClassId::Civ3PullDown
		| ClassId::Credits
		| ClassId::MultiDebug
		| ClassId::Demographics
		| ClassId::DiplomacyWindow
		| ClassId::EraSplash
		| ClassId::EspionageWindow
		| ClassId::AlphaSave
		| ClassId::GameSpyWindow
		| ClassId::NetStagingWindow
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::GameInterface
		| ClassId::Console
		| ClassId::FiltersWindow
		| ClassId::ConnectionWindow
		| ClassId::NetLobbyWindow
		| ClassId::NetSetupWindow
		| ClassId::LinkLossWindow
		| ClassId::PalaceView
		| ClassId::ComboBoxTopBar
		| ClassId::PlayerSetup
		| ClassId::BasePopup
		| ClassId::GamePopup
		| ClassId::MainMenu
		| ClassId::GreatBooksPopup
		| ClassId::SessionBeginWaitPopup
		| ClassId::AdvisorMessagePopup
		| ClassId::TutorialPopup
		| ClassId::ComboBoxListPopup
		| ClassId::ProgressBar
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::SpaceShipView
		| ClassId::TileStatsWindow
		| ClassId::FinancesAdvisor
		| ClassId::VictoryScreen
		| ClassId::HistographView
		| ClassId::WonderSplash
		| ClassId::WonderWindow
		| ClassId::WorldSetup => Window::on_dialog_focus(),
		ClassId::CheckBox => CheckBox::on_dialog_focus(cx, id, has_focus),
		ClassId::SpriteBox => SpriteBox::on_dialog_focus(cx, id, has_focus),
		ClassId::BaseButton
		| ClassId::FlatButton
		| ClassId::ProductionButton
		| ClassId::CommandButton => BaseButton::on_dialog_focus(cx, id),
		ClassId::ListBox => ListBox::on_dialog_focus(),
		ClassId::ComboBoxListBox => ComboBoxListBox::on_dialog_focus(),
		ClassId::Dialogs => Dialogs::on_dialog_focus(cx, id, has_focus),
		ClassId::ClickOnlyListBox
		| ClassId::CityWindowListBox
		| ClassId::ImprovementList
		| ClassId::ProductionList => ClickOnlyListBox::on_dialog_focus(cx, id, has_focus),
		ClassId::RadioButton => RadioButton::on_dialog_focus(cx, id, has_focus),
		ClassId::EditBox => EditBox::on_dialog_focus(cx, id, has_focus),
		ClassId::EditGroup => EditGroup::on_dialog_focus(cx, id, has_focus),
	}
}

/// `uint32_t frame_extent()` (slot 0x174).
pub fn frame_extent(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::GraphicWindow
		| ClassId::AdvisorWindow
		| ClassId::CityView
		| ClassId::PreferencesWindow
		| ClassId::CampaignRecordWindow
		| ClassId::CheckBox
		| ClassId::SpriteBox
		| ClassId::CityManagementWindow
		| ClassId::Civilopedia
		| ClassId::PullDown
		| ClassId::Civ3PullDown
		| ClassId::BaseButton
		| ClassId::FlatButton
		| ClassId::ProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::MultiDebug
		| ClassId::Demographics
		| ClassId::DiplomacyWindow
		| ClassId::EraSplash
		| ClassId::EspionageWindow
		| ClassId::AlphaSave
		| ClassId::GameSpyWindow
		| ClassId::NetStagingWindow
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::ComboBoxListBox
		| ClassId::ClickOnlyListBox
		| ClassId::CityWindowListBox
		| ClassId::ImprovementList
		| ClassId::ProductionList
		| ClassId::GameInterface
		| ClassId::Console
		| ClassId::FiltersWindow
		| ClassId::ConnectionWindow
		| ClassId::NetLobbyWindow
		| ClassId::NetSetupWindow
		| ClassId::LinkLossWindow
		| ClassId::PalaceView
		| ClassId::ComboBoxTopBar
		| ClassId::PlayerSetup
		| ClassId::ProgressBar
		| ClassId::RadioButton
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::SpaceShipView
		| ClassId::EditBox
		| ClassId::EditGroup
		| ClassId::TileStatsWindow
		| ClassId::VictoryScreen
		| ClassId::HistographView
		| ClassId::WonderSplash
		| ClassId::WonderWindow
		| ClassId::WorldSetup => Window::frame_extent(),
		ClassId::AdvisorChild | ClassId::SorenAdvisor | ClassId::TechChooser => {
			AdvisorChild::frame_extent()
		}
		ClassId::CultureAdvisor => CultureAdvisor::frame_extent(cx, id),
		ClassId::DomesticAdvisor => DomesticAdvisor::frame_extent(cx, id),
		ClassId::ForeignAdvisor => ForeignAdvisor::frame_extent(cx, id),
		ClassId::MilitaryAdvisor => MilitaryAdvisor::frame_extent(cx, id),
		ClassId::TradeAdvisor => TradeAdvisor::frame_extent(cx, id),
		ClassId::Dialogs => Dialogs::frame_extent(),
		ClassId::BasePopup | ClassId::ComboBoxListPopup => BasePopup::frame_extent(),
		ClassId::GamePopup
		| ClassId::MainMenu
		| ClassId::GreatBooksPopup
		| ClassId::SessionBeginWaitPopup
		| ClassId::AdvisorMessagePopup
		| ClassId::TutorialPopup => GamePopup::frame_extent(cx, id),
		ClassId::FinancesAdvisor => FinancesAdvisor::frame_extent(),
	}
}

/// `uint32_t on_spot_left_double_click(uint32_t, uint32_t, UiRect*)`.
pub fn on_spot_left_double_click(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::GraphicWindow
		| ClassId::AdvisorChild
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::SorenAdvisor
		| ClassId::TechChooser
		| ClassId::TradeAdvisor
		| ClassId::AdvisorWindow
		| ClassId::CityView
		| ClassId::PreferencesWindow
		| ClassId::CampaignRecordWindow
		| ClassId::CheckBox
		| ClassId::SpriteBox
		| ClassId::CityManagementWindow
		| ClassId::Civilopedia
		| ClassId::PullDown
		| ClassId::Civ3PullDown
		| ClassId::BaseButton
		| ClassId::FlatButton
		| ClassId::ProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::MultiDebug
		| ClassId::Demographics
		| ClassId::DiplomacyWindow
		| ClassId::EraSplash
		| ClassId::EspionageWindow
		| ClassId::AlphaSave
		| ClassId::GameSpyWindow
		| ClassId::NetStagingWindow
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::ComboBoxListBox
		| ClassId::ClickOnlyListBox
		| ClassId::CityWindowListBox
		| ClassId::ImprovementList
		| ClassId::ProductionList
		| ClassId::GameInterface
		| ClassId::Console
		| ClassId::FiltersWindow
		| ClassId::ConnectionWindow
		| ClassId::NetLobbyWindow
		| ClassId::NetSetupWindow
		| ClassId::LinkLossWindow
		| ClassId::PalaceView
		| ClassId::ComboBoxTopBar
		| ClassId::PlayerSetup
		| ClassId::BasePopup
		| ClassId::GamePopup
		| ClassId::MainMenu
		| ClassId::GreatBooksPopup
		| ClassId::SessionBeginWaitPopup
		| ClassId::AdvisorMessagePopup
		| ClassId::TutorialPopup
		| ClassId::ComboBoxListPopup
		| ClassId::ProgressBar
		| ClassId::RadioButton
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::SpaceShipView
		| ClassId::EditBox
		| ClassId::EditGroup
		| ClassId::TileStatsWindow
		| ClassId::FinancesAdvisor
		| ClassId::VictoryScreen
		| ClassId::HistographView
		| ClassId::WonderSplash
		| ClassId::WonderWindow
		| ClassId::WorldSetup => Window::on_spot_left_double_click(),
		ClassId::Dialogs => Dialogs::on_spot_left_double_click(),
	}
}

/// `void on_nc_left_double_click(uint32_t, uint32_t)`.
pub fn on_nc_left_double_click(cx: &mut UiCx<'_>, id: WindowId) {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::GraphicWindow
		| ClassId::AdvisorChild
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::SorenAdvisor
		| ClassId::TechChooser
		| ClassId::TradeAdvisor
		| ClassId::AdvisorWindow
		| ClassId::CityView
		| ClassId::PreferencesWindow
		| ClassId::CampaignRecordWindow
		| ClassId::CheckBox
		| ClassId::SpriteBox
		| ClassId::CityManagementWindow
		| ClassId::Civilopedia
		| ClassId::PullDown
		| ClassId::Civ3PullDown
		| ClassId::BaseButton
		| ClassId::FlatButton
		| ClassId::ProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::MultiDebug
		| ClassId::Demographics
		| ClassId::DiplomacyWindow
		| ClassId::EraSplash
		| ClassId::EspionageWindow
		| ClassId::AlphaSave
		| ClassId::GameSpyWindow
		| ClassId::NetStagingWindow
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::ComboBoxListBox
		| ClassId::ClickOnlyListBox
		| ClassId::CityWindowListBox
		| ClassId::ImprovementList
		| ClassId::ProductionList
		| ClassId::GameInterface
		| ClassId::Console
		| ClassId::FiltersWindow
		| ClassId::ConnectionWindow
		| ClassId::NetLobbyWindow
		| ClassId::NetSetupWindow
		| ClassId::LinkLossWindow
		| ClassId::PalaceView
		| ClassId::ComboBoxTopBar
		| ClassId::PlayerSetup
		| ClassId::BasePopup
		| ClassId::GamePopup
		| ClassId::MainMenu
		| ClassId::GreatBooksPopup
		| ClassId::SessionBeginWaitPopup
		| ClassId::AdvisorMessagePopup
		| ClassId::TutorialPopup
		| ClassId::ComboBoxListPopup
		| ClassId::ProgressBar
		| ClassId::RadioButton
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::SpaceShipView
		| ClassId::EditBox
		| ClassId::EditGroup
		| ClassId::TileStatsWindow
		| ClassId::FinancesAdvisor
		| ClassId::VictoryScreen
		| ClassId::HistographView
		| ClassId::WonderSplash
		| ClassId::WonderWindow
		| ClassId::WorldSetup => Window::on_nc_left_double_click(),
		ClassId::Dialogs => Dialogs::on_nc_left_double_click(),
	}
}

/// `uint32_t on_spot_left_click(uint32_t, uint32_t, UiRect*)`.
pub fn on_spot_left_click(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::GraphicWindow
		| ClassId::AdvisorChild
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::SorenAdvisor
		| ClassId::TechChooser
		| ClassId::TradeAdvisor
		| ClassId::AdvisorWindow
		| ClassId::CityView
		| ClassId::PreferencesWindow
		| ClassId::CampaignRecordWindow
		| ClassId::CheckBox
		| ClassId::SpriteBox
		| ClassId::CityManagementWindow
		| ClassId::Civilopedia
		| ClassId::PullDown
		| ClassId::Civ3PullDown
		| ClassId::BaseButton
		| ClassId::FlatButton
		| ClassId::ProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::MultiDebug
		| ClassId::Demographics
		| ClassId::DiplomacyWindow
		| ClassId::EraSplash
		| ClassId::EspionageWindow
		| ClassId::AlphaSave
		| ClassId::GameSpyWindow
		| ClassId::NetStagingWindow
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::ComboBoxListBox
		| ClassId::ClickOnlyListBox
		| ClassId::CityWindowListBox
		| ClassId::ImprovementList
		| ClassId::ProductionList
		| ClassId::GameInterface
		| ClassId::Console
		| ClassId::FiltersWindow
		| ClassId::ConnectionWindow
		| ClassId::NetLobbyWindow
		| ClassId::NetSetupWindow
		| ClassId::LinkLossWindow
		| ClassId::PalaceView
		| ClassId::ComboBoxTopBar
		| ClassId::PlayerSetup
		| ClassId::BasePopup
		| ClassId::GamePopup
		| ClassId::MainMenu
		| ClassId::GreatBooksPopup
		| ClassId::SessionBeginWaitPopup
		| ClassId::AdvisorMessagePopup
		| ClassId::TutorialPopup
		| ClassId::ComboBoxListPopup
		| ClassId::ProgressBar
		| ClassId::RadioButton
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::SpaceShipView
		| ClassId::EditBox
		| ClassId::EditGroup
		| ClassId::TileStatsWindow
		| ClassId::FinancesAdvisor
		| ClassId::VictoryScreen
		| ClassId::HistographView
		| ClassId::WonderSplash
		| ClassId::WonderWindow
		| ClassId::WorldSetup => Window::on_spot_left_click(),
		ClassId::Dialogs => Dialogs::on_spot_left_click(),
	}
}

/// `void on_nc_left_click(uint32_t, uint32_t)`.
pub fn on_nc_left_click(cx: &mut UiCx<'_>, id: WindowId) {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::GraphicWindow
		| ClassId::AdvisorChild
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::SorenAdvisor
		| ClassId::TechChooser
		| ClassId::TradeAdvisor
		| ClassId::AdvisorWindow
		| ClassId::CityView
		| ClassId::PreferencesWindow
		| ClassId::CampaignRecordWindow
		| ClassId::CheckBox
		| ClassId::SpriteBox
		| ClassId::CityManagementWindow
		| ClassId::Civilopedia
		| ClassId::PullDown
		| ClassId::Civ3PullDown
		| ClassId::BaseButton
		| ClassId::FlatButton
		| ClassId::ProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::MultiDebug
		| ClassId::Demographics
		| ClassId::DiplomacyWindow
		| ClassId::EraSplash
		| ClassId::EspionageWindow
		| ClassId::AlphaSave
		| ClassId::GameSpyWindow
		| ClassId::NetStagingWindow
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::ComboBoxListBox
		| ClassId::ClickOnlyListBox
		| ClassId::CityWindowListBox
		| ClassId::ImprovementList
		| ClassId::ProductionList
		| ClassId::GameInterface
		| ClassId::Console
		| ClassId::FiltersWindow
		| ClassId::ConnectionWindow
		| ClassId::NetLobbyWindow
		| ClassId::NetSetupWindow
		| ClassId::LinkLossWindow
		| ClassId::PalaceView
		| ClassId::ComboBoxTopBar
		| ClassId::PlayerSetup
		| ClassId::BasePopup
		| ClassId::GamePopup
		| ClassId::MainMenu
		| ClassId::GreatBooksPopup
		| ClassId::SessionBeginWaitPopup
		| ClassId::AdvisorMessagePopup
		| ClassId::TutorialPopup
		| ClassId::ComboBoxListPopup
		| ClassId::ProgressBar
		| ClassId::RadioButton
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::SpaceShipView
		| ClassId::EditBox
		| ClassId::EditGroup
		| ClassId::TileStatsWindow
		| ClassId::FinancesAdvisor
		| ClassId::VictoryScreen
		| ClassId::HistographView
		| ClassId::WonderSplash
		| ClassId::WonderWindow
		| ClassId::WorldSetup => Window::on_nc_left_click(),
		ClassId::Dialogs => Dialogs::on_nc_left_click(),
	}
}

/// `uint32_t on_spot_left_down(uint32_t, uint32_t, UiRect*)`.
pub fn on_spot_left_down(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::GraphicWindow
		| ClassId::AdvisorChild
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::SorenAdvisor
		| ClassId::TechChooser
		| ClassId::TradeAdvisor
		| ClassId::AdvisorWindow
		| ClassId::CityView
		| ClassId::PreferencesWindow
		| ClassId::CampaignRecordWindow
		| ClassId::CheckBox
		| ClassId::SpriteBox
		| ClassId::CityManagementWindow
		| ClassId::Civilopedia
		| ClassId::PullDown
		| ClassId::Civ3PullDown
		| ClassId::BaseButton
		| ClassId::FlatButton
		| ClassId::ProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::MultiDebug
		| ClassId::Demographics
		| ClassId::DiplomacyWindow
		| ClassId::EraSplash
		| ClassId::EspionageWindow
		| ClassId::AlphaSave
		| ClassId::GameSpyWindow
		| ClassId::NetStagingWindow
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::ComboBoxListBox
		| ClassId::ClickOnlyListBox
		| ClassId::CityWindowListBox
		| ClassId::ImprovementList
		| ClassId::ProductionList
		| ClassId::GameInterface
		| ClassId::Console
		| ClassId::FiltersWindow
		| ClassId::ConnectionWindow
		| ClassId::NetLobbyWindow
		| ClassId::NetSetupWindow
		| ClassId::LinkLossWindow
		| ClassId::PalaceView
		| ClassId::ComboBoxTopBar
		| ClassId::PlayerSetup
		| ClassId::BasePopup
		| ClassId::GamePopup
		| ClassId::MainMenu
		| ClassId::GreatBooksPopup
		| ClassId::SessionBeginWaitPopup
		| ClassId::AdvisorMessagePopup
		| ClassId::TutorialPopup
		| ClassId::ComboBoxListPopup
		| ClassId::ProgressBar
		| ClassId::RadioButton
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::SpaceShipView
		| ClassId::EditBox
		| ClassId::EditGroup
		| ClassId::TileStatsWindow
		| ClassId::FinancesAdvisor
		| ClassId::VictoryScreen
		| ClassId::HistographView
		| ClassId::WonderSplash
		| ClassId::WonderWindow
		| ClassId::WorldSetup => Window::on_spot_left_down(),
		ClassId::Dialogs => Dialogs::on_spot_left_down(),
	}
}

/// `void on_nc_left_down(uint32_t, uint32_t)`.
pub fn on_nc_left_down(cx: &mut UiCx<'_>, id: WindowId) {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::GraphicWindow
		| ClassId::AdvisorChild
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::SorenAdvisor
		| ClassId::TechChooser
		| ClassId::TradeAdvisor
		| ClassId::AdvisorWindow
		| ClassId::CityView
		| ClassId::PreferencesWindow
		| ClassId::CampaignRecordWindow
		| ClassId::CheckBox
		| ClassId::SpriteBox
		| ClassId::CityManagementWindow
		| ClassId::Civilopedia
		| ClassId::PullDown
		| ClassId::Civ3PullDown
		| ClassId::BaseButton
		| ClassId::FlatButton
		| ClassId::ProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::MultiDebug
		| ClassId::Demographics
		| ClassId::DiplomacyWindow
		| ClassId::EraSplash
		| ClassId::EspionageWindow
		| ClassId::AlphaSave
		| ClassId::GameSpyWindow
		| ClassId::NetStagingWindow
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::ComboBoxListBox
		| ClassId::ClickOnlyListBox
		| ClassId::CityWindowListBox
		| ClassId::ImprovementList
		| ClassId::ProductionList
		| ClassId::GameInterface
		| ClassId::Console
		| ClassId::FiltersWindow
		| ClassId::ConnectionWindow
		| ClassId::NetLobbyWindow
		| ClassId::NetSetupWindow
		| ClassId::LinkLossWindow
		| ClassId::PalaceView
		| ClassId::ComboBoxTopBar
		| ClassId::PlayerSetup
		| ClassId::BasePopup
		| ClassId::GamePopup
		| ClassId::MainMenu
		| ClassId::GreatBooksPopup
		| ClassId::SessionBeginWaitPopup
		| ClassId::AdvisorMessagePopup
		| ClassId::TutorialPopup
		| ClassId::ComboBoxListPopup
		| ClassId::ProgressBar
		| ClassId::RadioButton
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::SpaceShipView
		| ClassId::EditBox
		| ClassId::EditGroup
		| ClassId::TileStatsWindow
		| ClassId::FinancesAdvisor
		| ClassId::VictoryScreen
		| ClassId::HistographView
		| ClassId::WonderSplash
		| ClassId::WonderWindow
		| ClassId::WorldSetup => Window::on_nc_left_down(),
		ClassId::Dialogs => Dialogs::on_nc_left_down(),
	}
}

/// `uint32_t on_spot_left_up(uint32_t, uint32_t, UiRect*)`.
pub fn on_spot_left_up(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::GraphicWindow
		| ClassId::AdvisorChild
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::SorenAdvisor
		| ClassId::TechChooser
		| ClassId::TradeAdvisor
		| ClassId::AdvisorWindow
		| ClassId::CityView
		| ClassId::PreferencesWindow
		| ClassId::CampaignRecordWindow
		| ClassId::CheckBox
		| ClassId::SpriteBox
		| ClassId::CityManagementWindow
		| ClassId::Civilopedia
		| ClassId::PullDown
		| ClassId::Civ3PullDown
		| ClassId::BaseButton
		| ClassId::FlatButton
		| ClassId::ProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::MultiDebug
		| ClassId::Demographics
		| ClassId::DiplomacyWindow
		| ClassId::EraSplash
		| ClassId::EspionageWindow
		| ClassId::AlphaSave
		| ClassId::GameSpyWindow
		| ClassId::NetStagingWindow
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::ComboBoxListBox
		| ClassId::ClickOnlyListBox
		| ClassId::CityWindowListBox
		| ClassId::ImprovementList
		| ClassId::ProductionList
		| ClassId::GameInterface
		| ClassId::Console
		| ClassId::FiltersWindow
		| ClassId::ConnectionWindow
		| ClassId::NetLobbyWindow
		| ClassId::NetSetupWindow
		| ClassId::LinkLossWindow
		| ClassId::PalaceView
		| ClassId::ComboBoxTopBar
		| ClassId::PlayerSetup
		| ClassId::BasePopup
		| ClassId::GamePopup
		| ClassId::MainMenu
		| ClassId::GreatBooksPopup
		| ClassId::SessionBeginWaitPopup
		| ClassId::AdvisorMessagePopup
		| ClassId::TutorialPopup
		| ClassId::ComboBoxListPopup
		| ClassId::ProgressBar
		| ClassId::RadioButton
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::SpaceShipView
		| ClassId::EditBox
		| ClassId::EditGroup
		| ClassId::TileStatsWindow
		| ClassId::FinancesAdvisor
		| ClassId::VictoryScreen
		| ClassId::HistographView
		| ClassId::WonderSplash
		| ClassId::WonderWindow
		| ClassId::WorldSetup => Window::on_spot_left_up(),
		ClassId::Dialogs => Dialogs::on_spot_left_up(),
	}
}

/// `uint32_t on_left_up(int32_t, int32_t)`.
pub fn on_left_up(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) -> u32 {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::GraphicWindow
		| ClassId::AdvisorChild
		| ClassId::CultureAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::SorenAdvisor
		| ClassId::TechChooser
		| ClassId::TradeAdvisor
		| ClassId::AdvisorWindow
		| ClassId::PreferencesWindow
		| ClassId::CampaignRecordWindow
		| ClassId::CheckBox
		| ClassId::CityManagementWindow
		| ClassId::Civilopedia
		| ClassId::Credits
		| ClassId::MultiDebug
		| ClassId::Demographics
		| ClassId::DiplomacyWindow
		| ClassId::EraSplash
		| ClassId::EspionageWindow
		| ClassId::AlphaSave
		| ClassId::GameSpyWindow
		| ClassId::NetStagingWindow
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::ComboBoxListBox
		| ClassId::ClickOnlyListBox
		| ClassId::CityWindowListBox
		| ClassId::ImprovementList
		| ClassId::ProductionList
		| ClassId::FiltersWindow
		| ClassId::ConnectionWindow
		| ClassId::NetLobbyWindow
		| ClassId::NetSetupWindow
		| ClassId::LinkLossWindow
		| ClassId::PalaceView
		| ClassId::ComboBoxTopBar
		| ClassId::PlayerSetup
		| ClassId::BasePopup
		| ClassId::GamePopup
		| ClassId::MainMenu
		| ClassId::GreatBooksPopup
		| ClassId::SessionBeginWaitPopup
		| ClassId::AdvisorMessagePopup
		| ClassId::TutorialPopup
		| ClassId::ComboBoxListPopup
		| ClassId::ProgressBar
		| ClassId::RadioButton
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::SpaceShipView
		| ClassId::EditGroup
		| ClassId::TileStatsWindow
		| ClassId::FinancesAdvisor
		| ClassId::VictoryScreen
		| ClassId::HistographView
		| ClassId::WonderSplash
		| ClassId::WonderWindow
		| ClassId::WorldSetup => Window::on_left_up(),
		ClassId::DomesticAdvisor => DomesticAdvisor::on_left_up(cx, id),
		ClassId::CityView => CityView::on_left_up(),
		ClassId::SpriteBox => SpriteBox::on_left_up(cx, id, x, y),
		ClassId::PullDown | ClassId::Civ3PullDown => PullDown::on_left_up(cx, id, x, y),
		ClassId::BaseButton
		| ClassId::FlatButton
		| ClassId::ProductionButton
		| ClassId::CommandButton => BaseButton::on_left_up(cx, id, x, y),
		ClassId::Dialogs => Dialogs::on_left_up(cx, id, x, y),
		ClassId::GameInterface => GameInterface::on_left_up(cx, id),
		ClassId::Console => Console::on_left_up(cx, id, x, y),
		ClassId::ScrollBar => ScrollBar::on_left_up(cx, id),
		ClassId::EditBox => EditBox::on_left_up(cx, id, x, y),
	}
}

/// `void on_nc_left_up(uint32_t, uint32_t)`.
pub fn on_nc_left_up(cx: &mut UiCx<'_>, id: WindowId) {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::GraphicWindow
		| ClassId::AdvisorChild
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::SorenAdvisor
		| ClassId::TechChooser
		| ClassId::TradeAdvisor
		| ClassId::AdvisorWindow
		| ClassId::CityView
		| ClassId::PreferencesWindow
		| ClassId::CampaignRecordWindow
		| ClassId::CheckBox
		| ClassId::SpriteBox
		| ClassId::CityManagementWindow
		| ClassId::Civilopedia
		| ClassId::PullDown
		| ClassId::Civ3PullDown
		| ClassId::BaseButton
		| ClassId::FlatButton
		| ClassId::ProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::MultiDebug
		| ClassId::Demographics
		| ClassId::DiplomacyWindow
		| ClassId::EraSplash
		| ClassId::EspionageWindow
		| ClassId::AlphaSave
		| ClassId::GameSpyWindow
		| ClassId::NetStagingWindow
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::ComboBoxListBox
		| ClassId::ClickOnlyListBox
		| ClassId::CityWindowListBox
		| ClassId::ImprovementList
		| ClassId::ProductionList
		| ClassId::GameInterface
		| ClassId::Console
		| ClassId::FiltersWindow
		| ClassId::ConnectionWindow
		| ClassId::NetLobbyWindow
		| ClassId::NetSetupWindow
		| ClassId::LinkLossWindow
		| ClassId::PalaceView
		| ClassId::ComboBoxTopBar
		| ClassId::PlayerSetup
		| ClassId::BasePopup
		| ClassId::GamePopup
		| ClassId::MainMenu
		| ClassId::GreatBooksPopup
		| ClassId::SessionBeginWaitPopup
		| ClassId::AdvisorMessagePopup
		| ClassId::TutorialPopup
		| ClassId::ComboBoxListPopup
		| ClassId::ProgressBar
		| ClassId::RadioButton
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::SpaceShipView
		| ClassId::EditBox
		| ClassId::EditGroup
		| ClassId::TileStatsWindow
		| ClassId::FinancesAdvisor
		| ClassId::VictoryScreen
		| ClassId::HistographView
		| ClassId::WonderSplash
		| ClassId::WonderWindow
		| ClassId::WorldSetup => Window::on_nc_left_up(),
		ClassId::Dialogs => Dialogs::on_nc_left_up(),
	}
}

/// `uint32_t on_spot_right_double_click(uint32_t, uint32_t, UiRect*)`.
pub fn on_spot_right_double_click(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::GraphicWindow
		| ClassId::AdvisorChild
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::SorenAdvisor
		| ClassId::TechChooser
		| ClassId::TradeAdvisor
		| ClassId::AdvisorWindow
		| ClassId::CityView
		| ClassId::PreferencesWindow
		| ClassId::CampaignRecordWindow
		| ClassId::CheckBox
		| ClassId::SpriteBox
		| ClassId::CityManagementWindow
		| ClassId::Civilopedia
		| ClassId::PullDown
		| ClassId::Civ3PullDown
		| ClassId::BaseButton
		| ClassId::FlatButton
		| ClassId::ProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::MultiDebug
		| ClassId::Demographics
		| ClassId::DiplomacyWindow
		| ClassId::EraSplash
		| ClassId::EspionageWindow
		| ClassId::AlphaSave
		| ClassId::GameSpyWindow
		| ClassId::NetStagingWindow
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::ComboBoxListBox
		| ClassId::ClickOnlyListBox
		| ClassId::CityWindowListBox
		| ClassId::ImprovementList
		| ClassId::ProductionList
		| ClassId::GameInterface
		| ClassId::Console
		| ClassId::FiltersWindow
		| ClassId::ConnectionWindow
		| ClassId::NetLobbyWindow
		| ClassId::NetSetupWindow
		| ClassId::LinkLossWindow
		| ClassId::PalaceView
		| ClassId::ComboBoxTopBar
		| ClassId::PlayerSetup
		| ClassId::BasePopup
		| ClassId::GamePopup
		| ClassId::MainMenu
		| ClassId::GreatBooksPopup
		| ClassId::SessionBeginWaitPopup
		| ClassId::AdvisorMessagePopup
		| ClassId::TutorialPopup
		| ClassId::ComboBoxListPopup
		| ClassId::ProgressBar
		| ClassId::RadioButton
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::SpaceShipView
		| ClassId::EditBox
		| ClassId::EditGroup
		| ClassId::TileStatsWindow
		| ClassId::FinancesAdvisor
		| ClassId::VictoryScreen
		| ClassId::HistographView
		| ClassId::WonderSplash
		| ClassId::WonderWindow
		| ClassId::WorldSetup => Window::on_spot_right_double_click(),
		ClassId::Dialogs => Dialogs::on_spot_right_double_click(),
	}
}

/// `void on_right_double_click(uint32_t, uint32_t)` (slot 0x9c).
pub fn on_right_double_click(cx: &mut UiCx<'_>, id: WindowId, x: u32, y: u32) {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::GraphicWindow
		| ClassId::AdvisorChild
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::SorenAdvisor
		| ClassId::TechChooser
		| ClassId::TradeAdvisor
		| ClassId::AdvisorWindow
		| ClassId::CityView
		| ClassId::PreferencesWindow
		| ClassId::CampaignRecordWindow
		| ClassId::CheckBox
		| ClassId::CityManagementWindow
		| ClassId::Civilopedia
		| ClassId::PullDown
		| ClassId::Civ3PullDown
		| ClassId::BaseButton
		| ClassId::FlatButton
		| ClassId::ProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::MultiDebug
		| ClassId::Demographics
		| ClassId::DiplomacyWindow
		| ClassId::EraSplash
		| ClassId::EspionageWindow
		| ClassId::AlphaSave
		| ClassId::GameSpyWindow
		| ClassId::NetStagingWindow
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::GameInterface
		| ClassId::Console
		| ClassId::FiltersWindow
		| ClassId::ConnectionWindow
		| ClassId::NetLobbyWindow
		| ClassId::NetSetupWindow
		| ClassId::LinkLossWindow
		| ClassId::PalaceView
		| ClassId::ComboBoxTopBar
		| ClassId::PlayerSetup
		| ClassId::BasePopup
		| ClassId::GamePopup
		| ClassId::MainMenu
		| ClassId::GreatBooksPopup
		| ClassId::SessionBeginWaitPopup
		| ClassId::AdvisorMessagePopup
		| ClassId::TutorialPopup
		| ClassId::ComboBoxListPopup
		| ClassId::ProgressBar
		| ClassId::RadioButton
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::SpaceShipView
		| ClassId::EditBox
		| ClassId::EditGroup
		| ClassId::TileStatsWindow
		| ClassId::FinancesAdvisor
		| ClassId::VictoryScreen
		| ClassId::HistographView
		| ClassId::WonderSplash
		| ClassId::WonderWindow
		| ClassId::WorldSetup => Window::on_right_double_click(),
		ClassId::SpriteBox => SpriteBox::on_right_double_click(cx, id, x, y),
		ClassId::ListBox => ListBox::on_right_double_click(cx, id, x, y),
		ClassId::ComboBoxListBox => ComboBoxListBox::on_right_double_click(cx, id, x, y),
		ClassId::Dialogs => Dialogs::on_right_double_click(cx, id, x, y),
		ClassId::ClickOnlyListBox
		| ClassId::CityWindowListBox
		| ClassId::ImprovementList
		| ClassId::ProductionList => ClickOnlyListBox::on_right_double_click(cx, id, x, y),
	}
}

/// `void on_nc_right_double_click(uint32_t, uint32_t)`.
pub fn on_nc_right_double_click(cx: &mut UiCx<'_>, id: WindowId) {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::GraphicWindow
		| ClassId::AdvisorChild
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::SorenAdvisor
		| ClassId::TechChooser
		| ClassId::TradeAdvisor
		| ClassId::AdvisorWindow
		| ClassId::CityView
		| ClassId::PreferencesWindow
		| ClassId::CampaignRecordWindow
		| ClassId::CheckBox
		| ClassId::SpriteBox
		| ClassId::CityManagementWindow
		| ClassId::Civilopedia
		| ClassId::PullDown
		| ClassId::Civ3PullDown
		| ClassId::BaseButton
		| ClassId::FlatButton
		| ClassId::ProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::MultiDebug
		| ClassId::Demographics
		| ClassId::DiplomacyWindow
		| ClassId::EraSplash
		| ClassId::EspionageWindow
		| ClassId::AlphaSave
		| ClassId::GameSpyWindow
		| ClassId::NetStagingWindow
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::ComboBoxListBox
		| ClassId::ClickOnlyListBox
		| ClassId::CityWindowListBox
		| ClassId::ImprovementList
		| ClassId::ProductionList
		| ClassId::GameInterface
		| ClassId::Console
		| ClassId::FiltersWindow
		| ClassId::ConnectionWindow
		| ClassId::NetLobbyWindow
		| ClassId::NetSetupWindow
		| ClassId::LinkLossWindow
		| ClassId::PalaceView
		| ClassId::ComboBoxTopBar
		| ClassId::PlayerSetup
		| ClassId::BasePopup
		| ClassId::GamePopup
		| ClassId::MainMenu
		| ClassId::GreatBooksPopup
		| ClassId::SessionBeginWaitPopup
		| ClassId::AdvisorMessagePopup
		| ClassId::TutorialPopup
		| ClassId::ComboBoxListPopup
		| ClassId::ProgressBar
		| ClassId::RadioButton
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::SpaceShipView
		| ClassId::EditBox
		| ClassId::EditGroup
		| ClassId::TileStatsWindow
		| ClassId::FinancesAdvisor
		| ClassId::VictoryScreen
		| ClassId::HistographView
		| ClassId::WonderSplash
		| ClassId::WonderWindow
		| ClassId::WorldSetup => Window::on_nc_right_double_click(),
		ClassId::Dialogs => Dialogs::on_nc_right_double_click(),
	}
}

/// `uint32_t on_spot_right_click(uint32_t, uint32_t, UiRect*)`.
pub fn on_spot_right_click(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::GraphicWindow
		| ClassId::AdvisorChild
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::SorenAdvisor
		| ClassId::TechChooser
		| ClassId::TradeAdvisor
		| ClassId::AdvisorWindow
		| ClassId::CityView
		| ClassId::PreferencesWindow
		| ClassId::CampaignRecordWindow
		| ClassId::CheckBox
		| ClassId::SpriteBox
		| ClassId::CityManagementWindow
		| ClassId::Civilopedia
		| ClassId::PullDown
		| ClassId::Civ3PullDown
		| ClassId::BaseButton
		| ClassId::FlatButton
		| ClassId::ProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::MultiDebug
		| ClassId::Demographics
		| ClassId::DiplomacyWindow
		| ClassId::EraSplash
		| ClassId::EspionageWindow
		| ClassId::AlphaSave
		| ClassId::GameSpyWindow
		| ClassId::NetStagingWindow
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::ComboBoxListBox
		| ClassId::ClickOnlyListBox
		| ClassId::CityWindowListBox
		| ClassId::ImprovementList
		| ClassId::ProductionList
		| ClassId::GameInterface
		| ClassId::Console
		| ClassId::FiltersWindow
		| ClassId::ConnectionWindow
		| ClassId::NetLobbyWindow
		| ClassId::NetSetupWindow
		| ClassId::LinkLossWindow
		| ClassId::PalaceView
		| ClassId::ComboBoxTopBar
		| ClassId::PlayerSetup
		| ClassId::BasePopup
		| ClassId::GamePopup
		| ClassId::MainMenu
		| ClassId::GreatBooksPopup
		| ClassId::SessionBeginWaitPopup
		| ClassId::AdvisorMessagePopup
		| ClassId::TutorialPopup
		| ClassId::ComboBoxListPopup
		| ClassId::ProgressBar
		| ClassId::RadioButton
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::SpaceShipView
		| ClassId::EditBox
		| ClassId::EditGroup
		| ClassId::TileStatsWindow
		| ClassId::FinancesAdvisor
		| ClassId::VictoryScreen
		| ClassId::HistographView
		| ClassId::WonderSplash
		| ClassId::WonderWindow
		| ClassId::WorldSetup => Window::on_spot_right_click(),
		ClassId::Dialogs => Dialogs::on_spot_right_click(),
	}
}

/// `void on_right_click(uint32_t, uint32_t)`.
pub fn on_right_click(cx: &mut UiCx<'_>, id: WindowId, x: u32, y: u32) {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::GraphicWindow
		| ClassId::AdvisorChild
		| ClassId::SorenAdvisor
		| ClassId::PreferencesWindow
		| ClassId::CampaignRecordWindow
		| ClassId::CheckBox
		| ClassId::Civilopedia
		| ClassId::PullDown
		| ClassId::Civ3PullDown
		| ClassId::Credits
		| ClassId::MultiDebug
		| ClassId::Demographics
		| ClassId::EraSplash
		| ClassId::AlphaSave
		| ClassId::GameSpyWindow
		| ClassId::NetStagingWindow
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::ComboBoxListBox
		| ClassId::ClickOnlyListBox
		| ClassId::CityWindowListBox
		| ClassId::ProductionList
		| ClassId::FiltersWindow
		| ClassId::ConnectionWindow
		| ClassId::NetLobbyWindow
		| ClassId::LinkLossWindow
		| ClassId::ComboBoxTopBar
		| ClassId::BasePopup
		| ClassId::GamePopup
		| ClassId::MainMenu
		| ClassId::GreatBooksPopup
		| ClassId::SessionBeginWaitPopup
		| ClassId::AdvisorMessagePopup
		| ClassId::TutorialPopup
		| ClassId::ComboBoxListPopup
		| ClassId::ProgressBar
		| ClassId::RadioButton
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::SpaceShipView
		| ClassId::EditBox
		| ClassId::EditGroup
		| ClassId::TileStatsWindow
		| ClassId::FinancesAdvisor
		| ClassId::VictoryScreen
		| ClassId::HistographView
		| ClassId::WonderWindow
		| ClassId::WorldSetup => Window::on_right_click(),
		ClassId::CultureAdvisor => CultureAdvisor::on_right_click(cx, id, x, y),
		ClassId::DomesticAdvisor => DomesticAdvisor::on_right_click(cx, id, x, y),
		ClassId::ForeignAdvisor => ForeignAdvisor::on_right_click(cx, id, x, y),
		ClassId::MilitaryAdvisor => MilitaryAdvisor::on_right_click(cx, id, x, y),
		ClassId::TechChooser => TechChooser::on_right_click(cx, id, x, y),
		ClassId::TradeAdvisor => TradeAdvisor::on_right_click(cx, id, x, y),
		ClassId::AdvisorWindow => AdvisorWindow::on_right_click(cx, id, x, y),
		ClassId::CityView => CityView::on_right_click(cx, id, x, y),
		ClassId::SpriteBox => SpriteBox::on_right_click(cx, id, x, y),
		ClassId::CityManagementWindow => CityManagementWindow::on_right_click(cx, id, x, y),
		ClassId::BaseButton | ClassId::FlatButton | ClassId::CommandButton => {
			BaseButton::on_right_click(cx, id)
		}
		ClassId::ProductionButton => ProductionButton::on_right_click(cx, id, x, y),
		ClassId::DiplomacyWindow => DiplomacyWindow::on_right_click(cx, id, x, y),
		ClassId::EspionageWindow => EspionageWindow::on_right_click(cx, id, x, y),
		ClassId::Dialogs => Dialogs::on_right_click(cx, id, x, y),
		ClassId::ImprovementList => ImprovementList::on_right_click(cx, id, x, y),
		ClassId::GameInterface => GameInterface::on_right_click(cx, id),
		ClassId::Console => Console::on_right_click(cx, id, x, y),
		ClassId::NetSetupWindow => NetSetupWindow::on_right_click(cx, id, x, y),
		ClassId::PalaceView => PalaceView::on_right_click(),
		ClassId::PlayerSetup => PlayerSetup::on_right_click(cx, id, x, y),
		ClassId::WonderSplash => WonderSplash::on_right_click(cx, id, x, y),
	}
}

/// `void on_nc_right_click(uint32_t, uint32_t)`.
pub fn on_nc_right_click(cx: &mut UiCx<'_>, id: WindowId) {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::GraphicWindow
		| ClassId::AdvisorChild
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::SorenAdvisor
		| ClassId::TechChooser
		| ClassId::TradeAdvisor
		| ClassId::AdvisorWindow
		| ClassId::CityView
		| ClassId::PreferencesWindow
		| ClassId::CampaignRecordWindow
		| ClassId::CheckBox
		| ClassId::SpriteBox
		| ClassId::CityManagementWindow
		| ClassId::Civilopedia
		| ClassId::PullDown
		| ClassId::Civ3PullDown
		| ClassId::BaseButton
		| ClassId::FlatButton
		| ClassId::ProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::MultiDebug
		| ClassId::Demographics
		| ClassId::DiplomacyWindow
		| ClassId::EraSplash
		| ClassId::EspionageWindow
		| ClassId::AlphaSave
		| ClassId::GameSpyWindow
		| ClassId::NetStagingWindow
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::ComboBoxListBox
		| ClassId::ClickOnlyListBox
		| ClassId::CityWindowListBox
		| ClassId::ImprovementList
		| ClassId::ProductionList
		| ClassId::GameInterface
		| ClassId::Console
		| ClassId::FiltersWindow
		| ClassId::ConnectionWindow
		| ClassId::NetLobbyWindow
		| ClassId::NetSetupWindow
		| ClassId::LinkLossWindow
		| ClassId::PalaceView
		| ClassId::ComboBoxTopBar
		| ClassId::PlayerSetup
		| ClassId::BasePopup
		| ClassId::GamePopup
		| ClassId::MainMenu
		| ClassId::GreatBooksPopup
		| ClassId::SessionBeginWaitPopup
		| ClassId::AdvisorMessagePopup
		| ClassId::TutorialPopup
		| ClassId::ComboBoxListPopup
		| ClassId::ProgressBar
		| ClassId::RadioButton
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::SpaceShipView
		| ClassId::EditBox
		| ClassId::EditGroup
		| ClassId::TileStatsWindow
		| ClassId::FinancesAdvisor
		| ClassId::VictoryScreen
		| ClassId::HistographView
		| ClassId::WonderSplash
		| ClassId::WonderWindow
		| ClassId::WorldSetup => Window::on_nc_right_click(),
		ClassId::Dialogs => Dialogs::on_nc_right_click(),
	}
}

/// `uint32_t on_spot_right_down(uint32_t, uint32_t, UiRect*)`.
pub fn on_spot_right_down(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::GraphicWindow
		| ClassId::AdvisorChild
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::SorenAdvisor
		| ClassId::TechChooser
		| ClassId::TradeAdvisor
		| ClassId::AdvisorWindow
		| ClassId::CityView
		| ClassId::PreferencesWindow
		| ClassId::CampaignRecordWindow
		| ClassId::CheckBox
		| ClassId::SpriteBox
		| ClassId::CityManagementWindow
		| ClassId::Civilopedia
		| ClassId::PullDown
		| ClassId::Civ3PullDown
		| ClassId::BaseButton
		| ClassId::FlatButton
		| ClassId::ProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::MultiDebug
		| ClassId::Demographics
		| ClassId::DiplomacyWindow
		| ClassId::EraSplash
		| ClassId::EspionageWindow
		| ClassId::AlphaSave
		| ClassId::GameSpyWindow
		| ClassId::NetStagingWindow
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::ComboBoxListBox
		| ClassId::ClickOnlyListBox
		| ClassId::CityWindowListBox
		| ClassId::ImprovementList
		| ClassId::ProductionList
		| ClassId::GameInterface
		| ClassId::Console
		| ClassId::FiltersWindow
		| ClassId::ConnectionWindow
		| ClassId::NetLobbyWindow
		| ClassId::NetSetupWindow
		| ClassId::LinkLossWindow
		| ClassId::PalaceView
		| ClassId::ComboBoxTopBar
		| ClassId::PlayerSetup
		| ClassId::BasePopup
		| ClassId::GamePopup
		| ClassId::MainMenu
		| ClassId::GreatBooksPopup
		| ClassId::SessionBeginWaitPopup
		| ClassId::AdvisorMessagePopup
		| ClassId::TutorialPopup
		| ClassId::ComboBoxListPopup
		| ClassId::ProgressBar
		| ClassId::RadioButton
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::SpaceShipView
		| ClassId::EditBox
		| ClassId::EditGroup
		| ClassId::TileStatsWindow
		| ClassId::FinancesAdvisor
		| ClassId::VictoryScreen
		| ClassId::HistographView
		| ClassId::WonderSplash
		| ClassId::WonderWindow
		| ClassId::WorldSetup => Window::on_spot_right_down(),
		ClassId::Dialogs => Dialogs::on_spot_right_down(),
	}
}

/// `void on_right_down(uint32_t, uint32_t)` (slot 0x84).
pub fn on_right_down(cx: &mut UiCx<'_>, id: WindowId, x: u32, y: u32) {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::GraphicWindow
		| ClassId::AdvisorChild
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::SorenAdvisor
		| ClassId::TechChooser
		| ClassId::TradeAdvisor
		| ClassId::AdvisorWindow
		| ClassId::CityView
		| ClassId::PreferencesWindow
		| ClassId::CampaignRecordWindow
		| ClassId::CheckBox
		| ClassId::CityManagementWindow
		| ClassId::Civilopedia
		| ClassId::BaseButton
		| ClassId::FlatButton
		| ClassId::ProductionButton
		| ClassId::CommandButton
		| ClassId::MultiDebug
		| ClassId::Demographics
		| ClassId::DiplomacyWindow
		| ClassId::EraSplash
		| ClassId::EspionageWindow
		| ClassId::AlphaSave
		| ClassId::GameSpyWindow
		| ClassId::NetStagingWindow
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::GameInterface
		| ClassId::FiltersWindow
		| ClassId::ConnectionWindow
		| ClassId::NetLobbyWindow
		| ClassId::NetSetupWindow
		| ClassId::LinkLossWindow
		| ClassId::PalaceView
		| ClassId::ComboBoxTopBar
		| ClassId::PlayerSetup
		| ClassId::BasePopup
		| ClassId::GamePopup
		| ClassId::MainMenu
		| ClassId::GreatBooksPopup
		| ClassId::SessionBeginWaitPopup
		| ClassId::AdvisorMessagePopup
		| ClassId::TutorialPopup
		| ClassId::ComboBoxListPopup
		| ClassId::ProgressBar
		| ClassId::RadioButton
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::EditBox
		| ClassId::EditGroup
		| ClassId::FinancesAdvisor
		| ClassId::VictoryScreen
		| ClassId::HistographView
		| ClassId::WonderSplash
		| ClassId::WonderWindow
		| ClassId::WorldSetup => Window::on_right_down(),
		ClassId::SpriteBox => SpriteBox::on_right_down(cx, id, x, y),
		ClassId::PullDown | ClassId::Civ3PullDown => PullDown::on_right_down(cx, id, x, y),
		ClassId::Credits => Credits::on_right_down(),
		ClassId::ListBox => ListBox::on_right_down(cx, id, x, y),
		ClassId::ComboBoxListBox => ComboBoxListBox::on_right_down(cx, id, x, y),
		ClassId::Dialogs => Dialogs::on_right_down(cx, id, x, y),
		ClassId::ClickOnlyListBox => ClickOnlyListBox::on_right_down(cx, id, x, y),
		ClassId::CityWindowListBox | ClassId::ProductionList => {
			CityWindowListBox::on_right_down(cx, id, x, y)
		}
		ClassId::ImprovementList => ImprovementList::on_right_down(cx, id, x, y),
		ClassId::Console => Console::on_right_down(),
		ClassId::SpaceShipView => SpaceShipView::on_right_down(cx, id, x, y),
		ClassId::TileStatsWindow => TileStatsWindow::on_right_down(cx, id, x, y),
	}
}

/// `void on_nc_right_down(uint32_t, uint32_t)`.
pub fn on_nc_right_down(cx: &mut UiCx<'_>, id: WindowId) {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::GraphicWindow
		| ClassId::AdvisorChild
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::SorenAdvisor
		| ClassId::TechChooser
		| ClassId::TradeAdvisor
		| ClassId::AdvisorWindow
		| ClassId::CityView
		| ClassId::PreferencesWindow
		| ClassId::CampaignRecordWindow
		| ClassId::CheckBox
		| ClassId::SpriteBox
		| ClassId::CityManagementWindow
		| ClassId::Civilopedia
		| ClassId::PullDown
		| ClassId::Civ3PullDown
		| ClassId::BaseButton
		| ClassId::FlatButton
		| ClassId::ProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::MultiDebug
		| ClassId::Demographics
		| ClassId::DiplomacyWindow
		| ClassId::EraSplash
		| ClassId::EspionageWindow
		| ClassId::AlphaSave
		| ClassId::GameSpyWindow
		| ClassId::NetStagingWindow
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::ComboBoxListBox
		| ClassId::ClickOnlyListBox
		| ClassId::CityWindowListBox
		| ClassId::ImprovementList
		| ClassId::ProductionList
		| ClassId::GameInterface
		| ClassId::Console
		| ClassId::FiltersWindow
		| ClassId::ConnectionWindow
		| ClassId::NetLobbyWindow
		| ClassId::NetSetupWindow
		| ClassId::LinkLossWindow
		| ClassId::PalaceView
		| ClassId::ComboBoxTopBar
		| ClassId::PlayerSetup
		| ClassId::BasePopup
		| ClassId::GamePopup
		| ClassId::MainMenu
		| ClassId::GreatBooksPopup
		| ClassId::SessionBeginWaitPopup
		| ClassId::AdvisorMessagePopup
		| ClassId::TutorialPopup
		| ClassId::ComboBoxListPopup
		| ClassId::ProgressBar
		| ClassId::RadioButton
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::SpaceShipView
		| ClassId::EditBox
		| ClassId::EditGroup
		| ClassId::TileStatsWindow
		| ClassId::FinancesAdvisor
		| ClassId::VictoryScreen
		| ClassId::HistographView
		| ClassId::WonderSplash
		| ClassId::WonderWindow
		| ClassId::WorldSetup => Window::on_nc_right_down(),
		ClassId::Dialogs => Dialogs::on_nc_right_down(),
	}
}

/// `uint32_t on_spot_right_up(uint32_t, uint32_t, UiRect*)`.
pub fn on_spot_right_up(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::GraphicWindow
		| ClassId::AdvisorChild
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::SorenAdvisor
		| ClassId::TechChooser
		| ClassId::TradeAdvisor
		| ClassId::AdvisorWindow
		| ClassId::CityView
		| ClassId::PreferencesWindow
		| ClassId::CampaignRecordWindow
		| ClassId::CheckBox
		| ClassId::SpriteBox
		| ClassId::CityManagementWindow
		| ClassId::Civilopedia
		| ClassId::PullDown
		| ClassId::Civ3PullDown
		| ClassId::BaseButton
		| ClassId::FlatButton
		| ClassId::ProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::MultiDebug
		| ClassId::Demographics
		| ClassId::DiplomacyWindow
		| ClassId::EraSplash
		| ClassId::EspionageWindow
		| ClassId::AlphaSave
		| ClassId::GameSpyWindow
		| ClassId::NetStagingWindow
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::ComboBoxListBox
		| ClassId::ClickOnlyListBox
		| ClassId::CityWindowListBox
		| ClassId::ImprovementList
		| ClassId::ProductionList
		| ClassId::GameInterface
		| ClassId::Console
		| ClassId::FiltersWindow
		| ClassId::ConnectionWindow
		| ClassId::NetLobbyWindow
		| ClassId::NetSetupWindow
		| ClassId::LinkLossWindow
		| ClassId::PalaceView
		| ClassId::ComboBoxTopBar
		| ClassId::PlayerSetup
		| ClassId::BasePopup
		| ClassId::GamePopup
		| ClassId::MainMenu
		| ClassId::GreatBooksPopup
		| ClassId::SessionBeginWaitPopup
		| ClassId::AdvisorMessagePopup
		| ClassId::TutorialPopup
		| ClassId::ComboBoxListPopup
		| ClassId::ProgressBar
		| ClassId::RadioButton
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::SpaceShipView
		| ClassId::EditBox
		| ClassId::EditGroup
		| ClassId::TileStatsWindow
		| ClassId::FinancesAdvisor
		| ClassId::VictoryScreen
		| ClassId::HistographView
		| ClassId::WonderSplash
		| ClassId::WonderWindow
		| ClassId::WorldSetup => Window::on_spot_right_up(),
		ClassId::Dialogs => Dialogs::on_spot_right_up(),
	}
}

/// `void on_right_up(uint32_t, uint32_t)`.
pub fn on_right_up(cx: &mut UiCx<'_>, id: WindowId, x: u32, y: u32) {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::GraphicWindow
		| ClassId::AdvisorChild
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::SorenAdvisor
		| ClassId::TechChooser
		| ClassId::TradeAdvisor
		| ClassId::AdvisorWindow
		| ClassId::CityView
		| ClassId::PreferencesWindow
		| ClassId::CampaignRecordWindow
		| ClassId::CheckBox
		| ClassId::CityManagementWindow
		| ClassId::Civilopedia
		| ClassId::BaseButton
		| ClassId::FlatButton
		| ClassId::ProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::MultiDebug
		| ClassId::Demographics
		| ClassId::DiplomacyWindow
		| ClassId::EraSplash
		| ClassId::EspionageWindow
		| ClassId::AlphaSave
		| ClassId::GameSpyWindow
		| ClassId::NetStagingWindow
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::ComboBoxListBox
		| ClassId::ClickOnlyListBox
		| ClassId::CityWindowListBox
		| ClassId::ImprovementList
		| ClassId::ProductionList
		| ClassId::GameInterface
		| ClassId::Console
		| ClassId::FiltersWindow
		| ClassId::ConnectionWindow
		| ClassId::NetLobbyWindow
		| ClassId::NetSetupWindow
		| ClassId::LinkLossWindow
		| ClassId::PalaceView
		| ClassId::ComboBoxTopBar
		| ClassId::PlayerSetup
		| ClassId::BasePopup
		| ClassId::GamePopup
		| ClassId::MainMenu
		| ClassId::GreatBooksPopup
		| ClassId::SessionBeginWaitPopup
		| ClassId::AdvisorMessagePopup
		| ClassId::TutorialPopup
		| ClassId::ComboBoxListPopup
		| ClassId::ProgressBar
		| ClassId::RadioButton
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::SpaceShipView
		| ClassId::EditBox
		| ClassId::EditGroup
		| ClassId::TileStatsWindow
		| ClassId::FinancesAdvisor
		| ClassId::VictoryScreen
		| ClassId::HistographView
		| ClassId::WonderSplash
		| ClassId::WonderWindow
		| ClassId::WorldSetup => Window::on_right_up(),
		ClassId::SpriteBox => SpriteBox::on_right_up(cx, id, x, y),
		ClassId::PullDown | ClassId::Civ3PullDown => PullDown::on_right_up(cx, id, x, y),
		ClassId::Dialogs => Dialogs::on_right_up(cx, id, x, y),
	}
}

/// `void on_nc_right_up(uint32_t, uint32_t)`.
pub fn on_nc_right_up(cx: &mut UiCx<'_>, id: WindowId) {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::GraphicWindow
		| ClassId::AdvisorChild
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::SorenAdvisor
		| ClassId::TechChooser
		| ClassId::TradeAdvisor
		| ClassId::AdvisorWindow
		| ClassId::CityView
		| ClassId::PreferencesWindow
		| ClassId::CampaignRecordWindow
		| ClassId::CheckBox
		| ClassId::SpriteBox
		| ClassId::CityManagementWindow
		| ClassId::Civilopedia
		| ClassId::PullDown
		| ClassId::Civ3PullDown
		| ClassId::BaseButton
		| ClassId::FlatButton
		| ClassId::ProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::MultiDebug
		| ClassId::Demographics
		| ClassId::DiplomacyWindow
		| ClassId::EraSplash
		| ClassId::EspionageWindow
		| ClassId::AlphaSave
		| ClassId::GameSpyWindow
		| ClassId::NetStagingWindow
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::ComboBoxListBox
		| ClassId::ClickOnlyListBox
		| ClassId::CityWindowListBox
		| ClassId::ImprovementList
		| ClassId::ProductionList
		| ClassId::GameInterface
		| ClassId::Console
		| ClassId::FiltersWindow
		| ClassId::ConnectionWindow
		| ClassId::NetLobbyWindow
		| ClassId::NetSetupWindow
		| ClassId::LinkLossWindow
		| ClassId::PalaceView
		| ClassId::ComboBoxTopBar
		| ClassId::PlayerSetup
		| ClassId::BasePopup
		| ClassId::GamePopup
		| ClassId::MainMenu
		| ClassId::GreatBooksPopup
		| ClassId::SessionBeginWaitPopup
		| ClassId::AdvisorMessagePopup
		| ClassId::TutorialPopup
		| ClassId::ComboBoxListPopup
		| ClassId::ProgressBar
		| ClassId::RadioButton
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::SpaceShipView
		| ClassId::EditBox
		| ClassId::EditGroup
		| ClassId::TileStatsWindow
		| ClassId::FinancesAdvisor
		| ClassId::VictoryScreen
		| ClassId::HistographView
		| ClassId::WonderSplash
		| ClassId::WonderWindow
		| ClassId::WorldSetup => Window::on_nc_right_up(),
		ClassId::Dialogs => Dialogs::on_nc_right_up(),
	}
}

/// `void delete_owned(uint32_t)` (slot 0xc) of a form's surface.
pub fn delete_owned(cx: &mut UiCx<'_>, id: WindowId, free: bool) {
	match cx.ui.windows.class(id) {
		ClassId::GraphicWindow | ClassId::RemasterSettingsDialog => {
			GraphicWindow::delete_owned(cx, id, free)
		}
		ClassId::AdvisorChild => AdvisorChild::delete_owned(cx, id, free),
		ClassId::CultureAdvisor => CultureAdvisor::delete_owned(cx, id, free),
		ClassId::DomesticAdvisor => DomesticAdvisor::delete_owned(cx, id, free),
		ClassId::ForeignAdvisor => ForeignAdvisor::delete_owned(cx, id, free),
		ClassId::MilitaryAdvisor => MilitaryAdvisor::delete_owned(cx, id, free),
		ClassId::SorenAdvisor => SorenAdvisor::delete_owned(cx, id, free),
		ClassId::TechChooser => TechChooser::delete_owned(cx, id, free),
		ClassId::TradeAdvisor => TradeAdvisor::delete_owned(cx, id, free),
		ClassId::AdvisorWindow => AdvisorWindow::delete_owned(cx, id, free),
		ClassId::CityView => CityView::delete_owned(cx, id, free),
		ClassId::PreferencesWindow => PreferencesWindow::delete_owned(cx, id, free),
		ClassId::CampaignRecordWindow => CampaignRecordWindow::delete_owned(cx, id, free),
		ClassId::CheckBox => CheckBox::delete_owned(cx, id, free),
		ClassId::SpriteBox => SpriteBox::delete_owned(),
		ClassId::CityManagementWindow => CityManagementWindow::delete_owned(cx, id, free),
		ClassId::Civilopedia => Civilopedia::delete_owned(cx, id, free),
		ClassId::PullDown => PullDown::delete_owned(cx, id, free),
		ClassId::Civ3PullDown => Civ3PullDown::delete_owned(cx, id, free),
		ClassId::BaseButton => BaseButton::delete_owned(cx, id, free),
		ClassId::FlatButton | ClassId::CommandButton => FlatButton::delete_owned(cx, id, free),
		ClassId::ProductionButton => ProductionButton::delete_owned(cx, id, free),
		ClassId::Credits => Credits::delete_owned(cx, id, free),
		ClassId::MultiDebug => MultiDebug::delete_owned(cx, id, free),
		ClassId::Demographics => Demographics::delete_owned(cx, id, free),
		ClassId::DiplomacyWindow => DiplomacyWindow::delete_owned(cx, id, free),
		ClassId::EraSplash => EraSplash::delete_owned(cx, id, free),
		ClassId::EspionageWindow => EspionageWindow::delete_owned(cx, id, free),
		ClassId::AlphaSave => AlphaSave::delete_owned(cx, id, free),
		ClassId::GameSpyWindow => GameSpyWindow::delete_owned(cx, id, free),
		ClassId::NetStagingWindow => NetStagingWindow::delete_owned(cx, id, free),
		ClassId::Governor => Governor::delete_owned(cx, id, free),
		ClassId::HallOfFame => HallOfFame::delete_owned(cx, id, free),
		ClassId::ListBox => ListBox::delete_owned(cx, id, free),
		ClassId::ComboBoxListBox => ComboBoxListBox::delete_owned(cx, id, free),
		ClassId::Dialogs => Dialogs::delete_owned(cx, id, free),
		ClassId::ClickOnlyListBox => ClickOnlyListBox::delete_owned(cx, id, free),
		ClassId::CityWindowListBox | ClassId::ImprovementList | ClassId::ProductionList => {
			CityWindowListBox::delete_owned(cx, id, free)
		}
		ClassId::GameInterface => GameInterface::delete_owned(cx, id, free),
		ClassId::Console => Console::delete_owned(cx, id, free),
		ClassId::FiltersWindow => FiltersWindow::delete_owned(cx, id, free),
		ClassId::ConnectionWindow => ConnectionWindow::delete_owned(cx, id, free),
		ClassId::NetLobbyWindow => NetLobbyWindow::delete_owned(cx, id, free),
		ClassId::NetSetupWindow => NetSetupWindow::delete_owned(cx, id, free),
		ClassId::LinkLossWindow => LinkLossWindow::delete_owned(cx, id, free),
		ClassId::PalaceView => PalaceView::delete_owned(cx, id, free),
		ClassId::ComboBoxTopBar => ComboBoxTopBar::delete_owned(cx, id, free),
		ClassId::PlayerSetup => PlayerSetup::delete_owned(cx, id, free),
		ClassId::BasePopup => BasePopup::delete_owned(cx, id, free),
		ClassId::GamePopup => GamePopup::delete_owned(cx, id, free),
		ClassId::MainMenu => MainMenu::delete_owned(cx, id, free),
		ClassId::GreatBooksPopup => GreatBooksPopup::delete_owned(cx, id, free),
		ClassId::SessionBeginWaitPopup => SessionBeginWaitPopup::delete_owned(cx, id, free),
		ClassId::AdvisorMessagePopup => AdvisorMessagePopup::delete_owned(cx, id, free),
		ClassId::TutorialPopup => TutorialPopup::delete_owned(cx, id, free),
		ClassId::ComboBoxListPopup => ComboBoxListPopup::delete_owned(cx, id, free),
		ClassId::ProgressBar => ProgressBar::delete_owned(cx, id, free),
		ClassId::RadioButton => RadioButton::delete_owned(cx, id, free),
		ClassId::RankView => RankView::delete_owned(cx, id, free),
		ClassId::ReplayScreen => ReplayScreen::delete_owned(cx, id, free),
		ClassId::ScenarioScreen => ScenarioScreen::delete_owned(cx, id, free),
		ClassId::ScrollBar => ScrollBar::delete_owned(cx, id, free),
		ClassId::SpaceShipView => SpaceShipView::delete_owned(cx, id, free),
		ClassId::EditBox => EditBox::delete_owned(cx, id, free),
		ClassId::EditGroup => EditGroup::delete_owned(cx, id, free),
		ClassId::TileStatsWindow => TileStatsWindow::delete_owned(cx, id, free),
		ClassId::FinancesAdvisor => FinancesAdvisor::delete_owned(cx, id, free),
		ClassId::VictoryScreen => VictoryScreen::delete_owned(cx, id, free),
		ClassId::HistographView => HistographView::delete_owned(cx, id, free),
		ClassId::WonderSplash => WonderSplash::delete_owned(cx, id, free),
		ClassId::WonderWindow => WonderWindow::delete_owned(cx, id, free),
		ClassId::WorldSetup => WorldSetup::delete_owned(cx, id, free),
		class => not_derived(class, "GraphicWindow"),
	}
}

/// `uint32_t make(int32_t, int32_t, int32_t, uint32_t)` (slot 0x0) of a form's surface.
pub fn make(
	cx: &mut UiCx<'_>,
	id: WindowId,
	width: i32,
	height: i32,
	bits: i32,
	flags: u32,
) -> u32 {
	match cx.ui.windows.class(id) {
		ClassId::GraphicWindow
		| ClassId::AdvisorChild
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::SorenAdvisor
		| ClassId::TechChooser
		| ClassId::TradeAdvisor
		| ClassId::AdvisorWindow
		| ClassId::CityView
		| ClassId::PreferencesWindow
		| ClassId::CampaignRecordWindow
		| ClassId::CheckBox
		| ClassId::SpriteBox
		| ClassId::CityManagementWindow
		| ClassId::Civilopedia
		| ClassId::PullDown
		| ClassId::Civ3PullDown
		| ClassId::BaseButton
		| ClassId::FlatButton
		| ClassId::ProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::MultiDebug
		| ClassId::Demographics
		| ClassId::DiplomacyWindow
		| ClassId::EraSplash
		| ClassId::EspionageWindow
		| ClassId::AlphaSave
		| ClassId::GameSpyWindow
		| ClassId::NetStagingWindow
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::ComboBoxListBox
		| ClassId::ClickOnlyListBox
		| ClassId::CityWindowListBox
		| ClassId::ImprovementList
		| ClassId::ProductionList
		| ClassId::GameInterface
		| ClassId::Console
		| ClassId::FiltersWindow
		| ClassId::ConnectionWindow
		| ClassId::NetLobbyWindow
		| ClassId::NetSetupWindow
		| ClassId::LinkLossWindow
		| ClassId::PalaceView
		| ClassId::ComboBoxTopBar
		| ClassId::PlayerSetup
		| ClassId::BasePopup
		| ClassId::GamePopup
		| ClassId::MainMenu
		| ClassId::GreatBooksPopup
		| ClassId::SessionBeginWaitPopup
		| ClassId::AdvisorMessagePopup
		| ClassId::TutorialPopup
		| ClassId::ComboBoxListPopup
		| ClassId::ProgressBar
		| ClassId::RadioButton
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::SpaceShipView
		| ClassId::EditBox
		| ClassId::EditGroup
		| ClassId::TileStatsWindow
		| ClassId::FinancesAdvisor
		| ClassId::VictoryScreen
		| ClassId::HistographView
		| ClassId::WonderSplash
		| ClassId::WonderWindow
		| ClassId::WorldSetup => surface_make(cx, id, width, height, bits, flags),
		ClassId::Dialogs => Dialogs::make(cx, id, width, height, bits, flags),
		class => not_derived(class, "GraphicWindow"),
	}
}

/// `uint32_t release()` (slot 0x8) of a form's surface.
pub fn release(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
	match cx.ui.windows.class(id) {
		ClassId::GraphicWindow
		| ClassId::AdvisorChild
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::SorenAdvisor
		| ClassId::TechChooser
		| ClassId::TradeAdvisor
		| ClassId::AdvisorWindow
		| ClassId::CityView
		| ClassId::PreferencesWindow
		| ClassId::CampaignRecordWindow
		| ClassId::CheckBox
		| ClassId::SpriteBox
		| ClassId::CityManagementWindow
		| ClassId::Civilopedia
		| ClassId::PullDown
		| ClassId::Civ3PullDown
		| ClassId::BaseButton
		| ClassId::FlatButton
		| ClassId::ProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::MultiDebug
		| ClassId::Demographics
		| ClassId::DiplomacyWindow
		| ClassId::EraSplash
		| ClassId::EspionageWindow
		| ClassId::AlphaSave
		| ClassId::GameSpyWindow
		| ClassId::NetStagingWindow
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::ComboBoxListBox
		| ClassId::ClickOnlyListBox
		| ClassId::CityWindowListBox
		| ClassId::ImprovementList
		| ClassId::ProductionList
		| ClassId::GameInterface
		| ClassId::Console
		| ClassId::FiltersWindow
		| ClassId::ConnectionWindow
		| ClassId::NetLobbyWindow
		| ClassId::NetSetupWindow
		| ClassId::LinkLossWindow
		| ClassId::PalaceView
		| ClassId::ComboBoxTopBar
		| ClassId::PlayerSetup
		| ClassId::BasePopup
		| ClassId::GamePopup
		| ClassId::MainMenu
		| ClassId::GreatBooksPopup
		| ClassId::SessionBeginWaitPopup
		| ClassId::AdvisorMessagePopup
		| ClassId::TutorialPopup
		| ClassId::ComboBoxListPopup
		| ClassId::ProgressBar
		| ClassId::RadioButton
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::SpaceShipView
		| ClassId::EditBox
		| ClassId::EditGroup
		| ClassId::TileStatsWindow
		| ClassId::FinancesAdvisor
		| ClassId::VictoryScreen
		| ClassId::HistographView
		| ClassId::WonderSplash
		| ClassId::WonderWindow
		| ClassId::WorldSetup => surface_release(cx, id),
		ClassId::Dialogs => Dialogs::release(cx, id),
		class => not_derived(class, "GraphicWindow"),
	}
}

/// `void on_caption_draw(const char*, Surface*)` of a form's surface.
pub fn on_caption_draw(cx: &mut UiCx<'_>, id: WindowId, _a0: &[u8], _a1: SurfaceAt) {
	match cx.ui.windows.class(id) {
		ClassId::GraphicWindow
		| ClassId::AdvisorChild
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::SorenAdvisor
		| ClassId::TechChooser
		| ClassId::TradeAdvisor
		| ClassId::AdvisorWindow
		| ClassId::CityView
		| ClassId::PreferencesWindow
		| ClassId::CampaignRecordWindow
		| ClassId::CheckBox
		| ClassId::SpriteBox
		| ClassId::CityManagementWindow
		| ClassId::Civilopedia
		| ClassId::PullDown
		| ClassId::Civ3PullDown
		| ClassId::BaseButton
		| ClassId::FlatButton
		| ClassId::ProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::MultiDebug
		| ClassId::Demographics
		| ClassId::DiplomacyWindow
		| ClassId::EraSplash
		| ClassId::EspionageWindow
		| ClassId::AlphaSave
		| ClassId::GameSpyWindow
		| ClassId::NetStagingWindow
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::ComboBoxListBox
		| ClassId::ClickOnlyListBox
		| ClassId::CityWindowListBox
		| ClassId::ImprovementList
		| ClassId::ProductionList
		| ClassId::GameInterface
		| ClassId::Console
		| ClassId::FiltersWindow
		| ClassId::ConnectionWindow
		| ClassId::NetLobbyWindow
		| ClassId::NetSetupWindow
		| ClassId::LinkLossWindow
		| ClassId::PalaceView
		| ClassId::ComboBoxTopBar
		| ClassId::PlayerSetup
		| ClassId::BasePopup
		| ClassId::GamePopup
		| ClassId::MainMenu
		| ClassId::GreatBooksPopup
		| ClassId::SessionBeginWaitPopup
		| ClassId::AdvisorMessagePopup
		| ClassId::TutorialPopup
		| ClassId::ComboBoxListPopup
		| ClassId::ProgressBar
		| ClassId::RadioButton
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::SpaceShipView
		| ClassId::EditBox
		| ClassId::EditGroup
		| ClassId::TileStatsWindow
		| ClassId::FinancesAdvisor
		| ClassId::VictoryScreen
		| ClassId::HistographView
		| ClassId::WonderSplash
		| ClassId::WonderWindow
		| ClassId::WorldSetup => GraphicWindow::on_caption_draw(),
		ClassId::Dialogs => Dialogs::on_caption_draw(),
		class => not_derived(class, "GraphicWindow"),
	}
}

/// `void on_advisor_close()` of a window derived from `AdvisorChild`.
pub fn on_advisor_close(cx: &mut UiCx<'_>, id: WindowId) {
	match cx.ui.windows.class(id) {
		ClassId::AdvisorChild
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::SorenAdvisor
		| ClassId::TradeAdvisor => AdvisorChild::on_advisor_close(),
		ClassId::TechChooser => TechChooser::on_advisor_close(cx, id),
		class => not_derived(class, "AdvisorChild"),
	}
}

/// `void on_advisor_reload()` of a window derived from `AdvisorChild`.
pub fn on_advisor_reload(cx: &mut UiCx<'_>, id: WindowId) {
	match cx.ui.windows.class(id) {
		ClassId::AdvisorChild
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::SorenAdvisor
		| ClassId::TradeAdvisor => AdvisorChild::on_advisor_reload(),
		ClassId::TechChooser => TechChooser::on_advisor_reload(cx, id),
		class => not_derived(class, "AdvisorChild"),
	}
}

/// `int32_t advisor_type()` of a window derived from `AdvisorChild`.
pub fn advisor_type(cx: &mut UiCx<'_>, id: WindowId) -> i32 {
	match cx.ui.windows.class(id) {
		ClassId::AdvisorChild => AdvisorChild::advisor_type(),
		ClassId::CultureAdvisor => CultureAdvisor::advisor_type(),
		ClassId::DomesticAdvisor => DomesticAdvisor::advisor_type(),
		ClassId::ForeignAdvisor => ForeignAdvisor::advisor_type(),
		ClassId::MilitaryAdvisor => MilitaryAdvisor::advisor_type(),
		ClassId::SorenAdvisor => SorenAdvisor::advisor_type(),
		ClassId::TechChooser => TechChooser::advisor_type(),
		ClassId::TradeAdvisor => TradeAdvisor::advisor_type(),
		class => not_derived(class, "AdvisorChild"),
	}
}

/// `uint8_t on_advisor_hide()` of a window derived from `AdvisorChild`.
pub fn on_advisor_hide(cx: &mut UiCx<'_>, id: WindowId) -> u8 {
	match cx.ui.windows.class(id) {
		ClassId::AdvisorChild | ClassId::SorenAdvisor => AdvisorChild::on_advisor_hide(),
		ClassId::CultureAdvisor => CultureAdvisor::on_advisor_hide(cx, id),
		ClassId::DomesticAdvisor => DomesticAdvisor::on_advisor_hide(cx, id),
		ClassId::ForeignAdvisor => ForeignAdvisor::on_advisor_hide(cx, id),
		ClassId::MilitaryAdvisor => MilitaryAdvisor::on_advisor_hide(),
		ClassId::TechChooser => TechChooser::on_advisor_hide(cx, id),
		ClassId::TradeAdvisor => TradeAdvisor::on_advisor_hide(),
		class => not_derived(class, "AdvisorChild"),
	}
}

/// `uint8_t on_advisor_show()` of a window derived from `AdvisorChild`.
pub fn on_advisor_show(cx: &mut UiCx<'_>, id: WindowId) -> u8 {
	match cx.ui.windows.class(id) {
		ClassId::AdvisorChild => AdvisorChild::on_advisor_show(cx, id),
		ClassId::CultureAdvisor => CultureAdvisor::on_advisor_show(cx, id),
		ClassId::DomesticAdvisor => DomesticAdvisor::on_advisor_show(cx, id),
		ClassId::ForeignAdvisor => ForeignAdvisor::on_advisor_show(cx, id),
		ClassId::MilitaryAdvisor => MilitaryAdvisor::on_advisor_show(cx, id),
		ClassId::SorenAdvisor => SorenAdvisor::on_advisor_show(cx, id),
		ClassId::TechChooser => TechChooser::on_advisor_show(cx, id),
		ClassId::TradeAdvisor => TradeAdvisor::on_advisor_show(cx, id),
		class => not_derived(class, "AdvisorChild"),
	}
}

/// `void leave(uint8_t)` of a window derived from `DiplomacyWindow`.
pub fn leave(cx: &mut UiCx<'_>, id: WindowId, keep_art: u8) {
	match cx.ui.windows.class(id) {
		ClassId::DiplomacyWindow => DiplomacyWindow::leave(cx, id, keep_art != 0),
		class => not_derived(class, "DiplomacyWindow"),
	}
}

/// `void draw_row(int32_t)` of a window derived from `ListBox`.
pub fn draw_row(cx: &mut UiCx<'_>, id: WindowId, row: i32) {
	match cx.ui.windows.class(id) {
		ClassId::ListBox | ClassId::ComboBoxListBox | ClassId::Dialogs => {
			ListBox::draw_row(cx, id, row)
		}
		ClassId::ClickOnlyListBox
		| ClassId::CityWindowListBox
		| ClassId::ImprovementList
		| ClassId::ProductionList => ClickOnlyListBox::draw_row(cx, id, row),
		class => not_derived(class, "ListBox"),
	}
}

/// `void on_release_modal()` of a window derived from `BasePopup`.
pub fn on_release_modal(cx: &mut UiCx<'_>, id: WindowId) {
	match cx.ui.windows.class(id) {
		ClassId::BasePopup | ClassId::ComboBoxListPopup => BasePopup::on_release_modal(),
		ClassId::GamePopup
		| ClassId::MainMenu
		| ClassId::GreatBooksPopup
		| ClassId::SessionBeginWaitPopup
		| ClassId::AdvisorMessagePopup
		| ClassId::TutorialPopup => GamePopup::on_release_modal(cx, id),
		class => not_derived(class, "BasePopup"),
	}
}

/// `uint32_t calculate_dimensions()` of a window derived from `BasePopup`.
pub fn calculate_dimensions(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
	match cx.ui.windows.class(id) {
		ClassId::BasePopup
		| ClassId::GamePopup
		| ClassId::MainMenu
		| ClassId::GreatBooksPopup
		| ClassId::SessionBeginWaitPopup
		| ClassId::AdvisorMessagePopup
		| ClassId::TutorialPopup
		| ClassId::ComboBoxListPopup => BasePopup::calculate_dimensions(cx, id),
		class => not_derived(class, "BasePopup"),
	}
}

/// `void on_pre_window_init()` of a window derived from `BasePopup`.
pub fn on_pre_window_init(cx: &mut UiCx<'_>, id: WindowId) {
	match cx.ui.windows.class(id) {
		ClassId::BasePopup
		| ClassId::GamePopup
		| ClassId::MainMenu
		| ClassId::GreatBooksPopup
		| ClassId::SessionBeginWaitPopup
		| ClassId::AdvisorMessagePopup
		| ClassId::TutorialPopup
		| ClassId::ComboBoxListPopup => BasePopup::on_pre_window_init(),
		class => not_derived(class, "BasePopup"),
	}
}

/// `void on_post_window_init()` of a window derived from `BasePopup`.
pub fn on_post_window_init(cx: &mut UiCx<'_>, id: WindowId) {
	match cx.ui.windows.class(id) {
		ClassId::BasePopup
		| ClassId::GamePopup
		| ClassId::MainMenu
		| ClassId::GreatBooksPopup
		| ClassId::SessionBeginWaitPopup
		| ClassId::AdvisorMessagePopup
		| ClassId::TutorialPopup
		| ClassId::ComboBoxListPopup => BasePopup::on_post_window_init(),
		class => not_derived(class, "BasePopup"),
	}
}

/// `void on_adjust_button_placement(int32_t*, int32_t*, uint32_t*)` of a window derived from `BasePopup`.
pub fn on_adjust_button_placement(cx: &mut UiCx<'_>, id: WindowId, button_x: &mut i32) {
	match cx.ui.windows.class(id) {
		ClassId::BasePopup | ClassId::ComboBoxListPopup => BasePopup::on_adjust_button_placement(),
		ClassId::GamePopup
		| ClassId::MainMenu
		| ClassId::GreatBooksPopup
		| ClassId::SessionBeginWaitPopup
		| ClassId::AdvisorMessagePopup
		| ClassId::TutorialPopup => GamePopup::on_adjust_button_placement(cx, id, button_x),
		class => not_derived(class, "BasePopup"),
	}
}

/// `uint32_t on_exec()` of a window derived from `BasePopup`.
pub fn on_exec(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
	match cx.ui.windows.class(id) {
		ClassId::BasePopup | ClassId::ComboBoxListPopup => BasePopup::on_exec(),
		ClassId::GamePopup
		| ClassId::MainMenu
		| ClassId::GreatBooksPopup
		| ClassId::SessionBeginWaitPopup
		| ClassId::AdvisorMessagePopup
		| ClassId::TutorialPopup => GamePopup::on_exec(cx, id),
		class => not_derived(class, "BasePopup"),
	}
}

/// `uint32_t on_draw_background()` of a window derived from `BasePopup`.
pub fn on_draw_background(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
	match cx.ui.windows.class(id) {
		ClassId::BasePopup
		| ClassId::GamePopup
		| ClassId::MainMenu
		| ClassId::GreatBooksPopup
		| ClassId::SessionBeginWaitPopup
		| ClassId::AdvisorMessagePopup
		| ClassId::TutorialPopup
		| ClassId::ComboBoxListPopup => BasePopup::on_draw_background(),
		class => not_derived(class, "BasePopup"),
	}
}

/// `void on_adjust_button_width()` of a window derived from `BasePopup`.
pub fn on_adjust_button_width(cx: &mut UiCx<'_>, id: WindowId) {
	match cx.ui.windows.class(id) {
		ClassId::BasePopup
		| ClassId::GamePopup
		| ClassId::MainMenu
		| ClassId::GreatBooksPopup
		| ClassId::SessionBeginWaitPopup
		| ClassId::AdvisorMessagePopup
		| ClassId::TutorialPopup
		| ClassId::ComboBoxListPopup => BasePopup::on_adjust_button_width(),
		class => not_derived(class, "BasePopup"),
	}
}

/// `void on_post_calculate_dimensions()` of a window derived from `BasePopup`.
pub fn on_post_calculate_dimensions(cx: &mut UiCx<'_>, id: WindowId) {
	match cx.ui.windows.class(id) {
		ClassId::BasePopup | ClassId::ComboBoxListPopup => {
			BasePopup::on_post_calculate_dimensions()
		}
		ClassId::GamePopup
		| ClassId::MainMenu
		| ClassId::GreatBooksPopup
		| ClassId::SessionBeginWaitPopup
		| ClassId::AdvisorMessagePopup
		| ClassId::TutorialPopup => GamePopup::on_post_calculate_dimensions(cx, id),
		class => not_derived(class, "BasePopup"),
	}
}

/// `void on_close()` of a window derived from `BasePopup`.
pub fn on_close(cx: &mut UiCx<'_>, id: WindowId) {
	match cx.ui.windows.class(id) {
		ClassId::BasePopup | ClassId::ComboBoxListPopup => BasePopup::on_close(),
		ClassId::GamePopup
		| ClassId::MainMenu
		| ClassId::GreatBooksPopup
		| ClassId::SessionBeginWaitPopup => GamePopup::on_close(cx, id),
		ClassId::AdvisorMessagePopup => AdvisorMessagePopup::on_close(cx, id),
		ClassId::TutorialPopup => TutorialPopup::on_close(cx, id),
		class => not_derived(class, "BasePopup"),
	}
}

/// `void on_init()` of a window derived from `BasePopup`.
pub fn on_init(cx: &mut UiCx<'_>, id: WindowId) {
	match cx.ui.windows.class(id) {
		ClassId::BasePopup | ClassId::ComboBoxListPopup => BasePopup::on_init(),
		ClassId::GamePopup
		| ClassId::MainMenu
		| ClassId::GreatBooksPopup
		| ClassId::SessionBeginWaitPopup
		| ClassId::AdvisorMessagePopup
		| ClassId::TutorialPopup => GamePopup::on_init(cx, id),
		class => not_derived(class, "BasePopup"),
	}
}

/// `uint32_t handle_game_specific_control_lines(char*)` (slot 0x1ac) of a window derived from `BasePopup`.
pub fn handle_game_specific_control_lines(cx: &mut UiCx<'_>, id: WindowId, line: &[u8]) -> u32 {
	match cx.ui.windows.class(id) {
		ClassId::BasePopup | ClassId::ComboBoxListPopup => {
			BasePopup::handle_game_specific_control_lines()
		}
		ClassId::GamePopup
		| ClassId::MainMenu
		| ClassId::GreatBooksPopup
		| ClassId::SessionBeginWaitPopup
		| ClassId::AdvisorMessagePopup
		| ClassId::TutorialPopup => GamePopup::handle_game_specific_control_lines(cx, id, line),
		class => not_derived(class, "BasePopup"),
	}
}

/// `int32_t start_popup(const char*, const char*, int32_t, const char*, uint32_t, Window*)` of a window derived from `BasePopup`.
#[expect(clippy::too_many_arguments)]
pub fn start_popup(
	cx: &mut UiCx<'_>,
	id: WindowId,
	script: &[u8],
	key: &[u8],
	choice: i32,
	text: Option<&[u8]>,
	flags: u32,
	owner_frame: Option<WindowId>,
) -> i32 {
	match cx.ui.windows.class(id) {
		ClassId::BasePopup | ClassId::ComboBoxListPopup => {
			BasePopup::start_popup(cx, id, script, key, choice, text, flags, owner_frame)
		}
		ClassId::GamePopup
		| ClassId::MainMenu
		| ClassId::GreatBooksPopup
		| ClassId::SessionBeginWaitPopup
		| ClassId::AdvisorMessagePopup
		| ClassId::TutorialPopup => {
			GamePopup::start_popup(cx, id, script, key, choice, text, flags, owner_frame)
		}
		class => not_derived(class, "BasePopup"),
	}
}

/// `int32_t attach_to(Window*, int32_t, int32_t, uint32_t)` (slot 0x4) of a window's list part.
pub fn attach_to(
	cx: &mut UiCx<'_>,
	id: WindowId,
	parent: Option<WindowId>,
	x: i32,
	y: i32,
	flags: u32,
) -> i32 {
	match cx.ui.windows.class(id) {
		ClassId::CheckBox => CheckBox::attach_to(cx, id, parent, x, y, flags),
		ClassId::SpriteBox => SpriteBox::attach_to(cx, id, parent, x, y, flags),
		ClassId::ListBox => ListBox::attach_to(cx, id, parent, x, y, flags),
		ClassId::ComboBoxListBox => ComboBoxListBox::attach_to(cx, id, parent, x, y, flags),
		ClassId::Dialogs => Dialogs::attach_to(cx, id, parent, x, y, flags),
		ClassId::ClickOnlyListBox
		| ClassId::CityWindowListBox
		| ClassId::ImprovementList
		| ClassId::ProductionList => ClickOnlyListBox::attach_to(cx, id, parent, x, y, flags),
		ClassId::RadioButton => RadioButton::attach_to(cx, id, parent, x, y, flags),
		ClassId::EditGroup => EditGroup::attach_to(cx, id, parent, x, y, flags),
		class => not_derived(class, "ListBoxBase"),
	}
}

/// A form's surface's slot 0 where the class keeps the engine surface's
/// (Buffer::make, `init_buffer` with a kind of 0).
fn surface_make(
	cx: &mut UiCx<'_>,
	id: WindowId,
	width: i32,
	height: i32,
	bits: i32,
	flags: u32,
) -> u32 {
	cx.with_surface(SurfaceAt::Form(id), |calls, surface| {
		Buffer::make(surface, calls, width, height, bits, flags)
	})
}

/// A form's surface's slot 2 where the class keeps the engine surface's
/// (Buffer::close_buffer).
fn surface_release(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
	let surface = &mut cx.ui.windows.part_mut::<GraphicWindow>(id).surface;
	Buffer::close_buffer(surface, cx.es)
}
