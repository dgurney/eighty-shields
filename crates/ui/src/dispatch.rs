//! The windows' virtual calls: one function per virtual slot of `Window`, of
//! a form's `Surface`, of a window's list part, and of the classes that add
//! slots (`Advisor`, `DiplomacyForm`, `ListBox`, `Popup`). Each matches the
//! window's class and calls the definition that the class's original vtable
//! holds in the slot: the class's own, or the nearest base's. A definition is
//! an associated function of its class's data struct
//! (`MainScreen::paint(cx, id)`), in the module that defines it, so calling
//! it by name is the original's qualified call (`Form::paint()`) and
//! calling the slot here is the virtual one (`window->paint()`).
//!
//! A class's override is written in the class's module and routed here, in
//! the slot's match, to the classes whose vtables hold it.

use civ3_engine::pcx::Surface;
use civ3_engine::regions::{UiRect, WindowId};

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
use crate::city_form::{CityForm, CityList, CityProductionButton, ImprovementsList};
use crate::civilopedia::Civilopedia;
use crate::context_menu::ContextMenu;
use crate::controls::{Button, Control};
use crate::credits::Credits;
use crate::diplomacy_form::DiplomacyForm;
use crate::drop_list::DropList;
use crate::end_screens::{RankView, VictoryScreen};
use crate::engine::form::{Form, ModalPoll, SurfaceAt, Window};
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
use crate::main_screen::{MainGui, MainScreen};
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
use crate::state::UiCx;
use crate::text_field::TextField;
use crate::text_field_group::TextFieldGroup;
use crate::victory_status::VictoryStatus;
use crate::windows::{ClassId, not_derived};
use crate::wonder_splash::WonderSplash;

/// `void delete_instance(uint32_t)` (slot 0x0).
pub fn delete_instance(cx: &mut UiCx<'_>, id: WindowId, flags: u32) {
	match cx.ui.windows.class(id) {
		ClassId::Window => Window::delete_instance(cx, id, flags),
		ClassId::Form | ClassId::RemasterSettingsDialog => Form::delete_instance(cx, id, flags),
		ClassId::Advisor => Advisor::delete_instance(cx, id, flags),
		ClassId::CultureAdvisor => CultureAdvisor::delete_instance(cx, id, flags),
		ClassId::DomesticAdvisor => DomesticAdvisor::delete_instance(cx, id, flags),
		ClassId::ForeignAdvisor => ForeignAdvisor::delete_instance(cx, id, flags),
		ClassId::MilitaryAdvisor => MilitaryAdvisor::delete_instance(cx, id, flags),
		ClassId::ScienceAdvisor => ScienceAdvisor::delete_instance(cx, id, flags),
		ClassId::TechTree => TechTree::delete_instance(cx, id, flags),
		ClassId::TradeAdvisor => TradeAdvisor::delete_instance(cx, id, flags),
		ClassId::AdvisorsForm => AdvisorsForm::delete_instance(cx, id, flags),
		ClassId::AerialView => AerialView::delete_instance(cx, id, flags),
		ClassId::AudioPreferences => AudioPreferences::delete_instance(cx, id, flags),
		ClassId::CampaignScreen => CampaignScreen::delete_instance(cx, id, flags),
		ClassId::CheckBox => CheckBox::delete_instance(cx, id, flags),
		ClassId::ChoiceGrid => ChoiceGrid::delete_instance(cx, id, flags),
		ClassId::CityForm => CityForm::delete_instance(cx, id, flags),
		ClassId::Civilopedia => Civilopedia::delete_instance(cx, id, flags),
		ClassId::ContextMenu => ContextMenu::delete_instance(cx, id, flags),
		ClassId::RightClickMenu => RightClickMenu::delete_instance(cx, id, flags),
		ClassId::Control => Control::delete_instance(cx, id, flags),
		ClassId::Button | ClassId::CommandButton => Button::delete_instance(cx, id, flags),
		ClassId::CityProductionButton => CityProductionButton::delete_instance(cx, id, flags),
		ClassId::Credits => Credits::delete_instance(cx, id, flags),
		ClassId::DebugWindow => DebugWindow::delete_instance(cx, id, flags),
		ClassId::Demographics => Demographics::delete_instance(cx, id, flags),
		ClassId::DiplomacyForm => DiplomacyForm::delete_instance(cx, id, flags),
		ClassId::EraSplash => EraSplash::delete_instance(cx, id, flags),
		ClassId::EspionageState => EspionageState::delete_instance(cx, id, flags),
		ClassId::FileWindow => FileWindow::delete_instance(cx, id, flags),
		ClassId::GamespyConnecting => GamespyConnecting::delete_instance(cx, id, flags),
		ClassId::GamespyStaging => GamespyStaging::delete_instance(cx, id, flags),
		ClassId::Governor => Governor::delete_instance(cx, id, flags),
		ClassId::HallOfFame => HallOfFame::delete_instance(cx, id, flags),
		ClassId::ListBox => ListBox::delete_instance(cx, id, flags),
		ClassId::DropList => DropList::delete_instance(cx, id, flags),
		ClassId::PopupChoices => PopupChoices::delete_instance(cx, id, flags),
		ClassId::TaggedListBox => TaggedListBox::delete_instance(cx, id, flags),
		ClassId::CityList | ClassId::ImprovementsList | ClassId::ProductionList => {
			CityList::delete_instance(cx, id, flags)
		}
		ClassId::MainGui => MainGui::delete_instance(cx, id, flags),
		ClassId::MainScreen => MainScreen::delete_instance(cx, id, flags),
		ClassId::MpFilters => MpFilters::delete_instance(cx, id, flags),
		ClassId::MpJoining => MpJoining::delete_instance(cx, id, flags),
		ClassId::MpLobby => MpLobby::delete_instance(cx, id, flags),
		ClassId::MpSession => MpSession::delete_instance(cx, id, flags),
		ClassId::MpWaiting => MpWaiting::delete_instance(cx, id, flags),
		ClassId::PalaceView => PalaceView::delete_instance(cx, id, flags),
		ClassId::PickerField => PickerField::delete_instance(cx, id, flags),
		ClassId::PlayerSetup => PlayerSetup::delete_instance(cx, id, flags),
		ClassId::Popup => Popup::delete_instance(cx, id, flags),
		ClassId::GamePopup => GamePopup::delete_instance(cx, id, flags),
		ClassId::GameMenu => GameMenu::delete_instance(cx, id, flags),
		ClassId::HistoryBook => HistoryBook::delete_instance(cx, id, flags),
		ClassId::MpWaitingPopup => MpWaitingPopup::delete_instance(cx, id, flags),
		ClassId::NoticePopup => NoticePopup::delete_instance(cx, id, flags),
		ClassId::TutorialPopup => TutorialPopup::delete_instance(cx, id, flags),
		ClassId::PickerPopup => PickerPopup::delete_instance(cx, id, flags),
		ClassId::ProgressWindow => ProgressWindow::delete_instance(cx, id, flags),
		ClassId::RadioList => RadioList::delete_instance(cx, id, flags),
		ClassId::RankView => RankView::delete_instance(cx, id, flags),
		ClassId::ReplayScreen => ReplayScreen::delete_instance(cx, id, flags),
		ClassId::ScenarioScreen => ScenarioScreen::delete_instance(cx, id, flags),
		ClassId::ScrollBar => ScrollBar::delete_instance(cx, id, flags),
		ClassId::Spaceship => Spaceship::delete_instance(cx, id, flags),
		ClassId::TextField => TextField::delete_instance(cx, id, flags),
		ClassId::TextFieldGroup => TextFieldGroup::delete_instance(cx, id, flags),
		ClassId::TileInfo => TileInfo::delete_instance(cx, id, flags),
		ClassId::UnusedForm => UnusedForm::delete_instance(cx, id, flags),
		ClassId::VictoryScreen => VictoryScreen::delete_instance(cx, id, flags),
		ClassId::VictoryStatus => VictoryStatus::delete_instance(cx, id, flags),
		ClassId::WonderSplash => WonderSplash::delete_instance(cx, id, flags),
		ClassId::WondersScreen => WondersScreen::delete_instance(cx, id, flags),
		ClassId::WorldSetup => WorldSetup::delete_instance(cx, id, flags),
	}
}

/// `uint32_t attach_window(Window*)`.
pub fn attach_window(cx: &mut UiCx<'_>, id: WindowId, a0: Option<WindowId>) -> u32 {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::Form
		| ClassId::AdvisorsForm
		| ClassId::AerialView
		| ClassId::AudioPreferences
		| ClassId::CampaignScreen
		| ClassId::CheckBox
		| ClassId::ChoiceGrid
		| ClassId::CityForm
		| ClassId::Civilopedia
		| ClassId::ContextMenu
		| ClassId::RightClickMenu
		| ClassId::Credits
		| ClassId::DebugWindow
		| ClassId::Demographics
		| ClassId::EraSplash
		| ClassId::EspionageState
		| ClassId::FileWindow
		| ClassId::GamespyConnecting
		| ClassId::GamespyStaging
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::DropList
		| ClassId::TaggedListBox
		| ClassId::CityList
		| ClassId::ImprovementsList
		| ClassId::ProductionList
		| ClassId::MainGui
		| ClassId::MainScreen
		| ClassId::MpFilters
		| ClassId::MpJoining
		| ClassId::MpLobby
		| ClassId::MpSession
		| ClassId::MpWaiting
		| ClassId::PalaceView
		| ClassId::PickerField
		| ClassId::PlayerSetup
		| ClassId::ProgressWindow
		| ClassId::RadioList
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::Spaceship
		| ClassId::TextField
		| ClassId::TextFieldGroup
		| ClassId::TileInfo
		| ClassId::VictoryScreen
		| ClassId::VictoryStatus
		| ClassId::WonderSplash
		| ClassId::WondersScreen
		| ClassId::WorldSetup => Window::attach_window(cx, id, a0),
		ClassId::Advisor => Advisor::attach_window(cx, id, a0),
		ClassId::CultureAdvisor => CultureAdvisor::attach_window(cx, id, a0),
		ClassId::DomesticAdvisor => DomesticAdvisor::attach_window(cx, id, a0),
		ClassId::ForeignAdvisor => ForeignAdvisor::attach_window(cx, id, a0),
		ClassId::MilitaryAdvisor => MilitaryAdvisor::attach_window(cx, id, a0),
		ClassId::ScienceAdvisor => ScienceAdvisor::attach_window(cx, id, a0),
		ClassId::TechTree => TechTree::attach_window(cx, id, a0),
		ClassId::TradeAdvisor => TradeAdvisor::attach_window(cx, id, a0),
		ClassId::Control => Control::attach_window(cx, id, a0),
		ClassId::Button | ClassId::CityProductionButton | ClassId::CommandButton => {
			Button::attach_window(cx, id, a0)
		}
		ClassId::DiplomacyForm => DiplomacyForm::attach_window(cx, id, a0),
		ClassId::PopupChoices => PopupChoices::attach_window(cx, id, a0),
		ClassId::Popup | ClassId::PickerPopup => Popup::attach_window(cx, id, a0),
		ClassId::GamePopup
		| ClassId::GameMenu
		| ClassId::HistoryBook
		| ClassId::MpWaitingPopup
		| ClassId::NoticePopup
		| ClassId::TutorialPopup => GamePopup::attach_window(cx, id, a0),
		ClassId::UnusedForm => UnusedForm::attach_window(cx, id, a0),
	}
}

/// `Window* inherited_scroll_bar()` (slot 0x18).
pub fn inherited_scroll_bar(cx: &mut UiCx<'_>, id: WindowId) -> Option<WindowId> {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::Form
		| ClassId::Advisor
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::ScienceAdvisor
		| ClassId::TechTree
		| ClassId::TradeAdvisor
		| ClassId::AdvisorsForm
		| ClassId::AerialView
		| ClassId::AudioPreferences
		| ClassId::CampaignScreen
		| ClassId::CheckBox
		| ClassId::ChoiceGrid
		| ClassId::CityForm
		| ClassId::Civilopedia
		| ClassId::ContextMenu
		| ClassId::RightClickMenu
		| ClassId::Control
		| ClassId::Button
		| ClassId::CityProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::DebugWindow
		| ClassId::Demographics
		| ClassId::DiplomacyForm
		| ClassId::EraSplash
		| ClassId::EspionageState
		| ClassId::FileWindow
		| ClassId::GamespyConnecting
		| ClassId::GamespyStaging
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::MainGui
		| ClassId::MainScreen
		| ClassId::MpFilters
		| ClassId::MpJoining
		| ClassId::MpLobby
		| ClassId::MpSession
		| ClassId::MpWaiting
		| ClassId::PalaceView
		| ClassId::PickerField
		| ClassId::PlayerSetup
		| ClassId::Popup
		| ClassId::GamePopup
		| ClassId::GameMenu
		| ClassId::HistoryBook
		| ClassId::MpWaitingPopup
		| ClassId::NoticePopup
		| ClassId::TutorialPopup
		| ClassId::PickerPopup
		| ClassId::ProgressWindow
		| ClassId::RadioList
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::Spaceship
		| ClassId::TextField
		| ClassId::TextFieldGroup
		| ClassId::TileInfo
		| ClassId::UnusedForm
		| ClassId::VictoryScreen
		| ClassId::VictoryStatus
		| ClassId::WonderSplash
		| ClassId::WondersScreen
		| ClassId::WorldSetup => Window::inherited_scroll_bar(cx, id),
		ClassId::ListBox => ListBox::inherited_scroll_bar(cx, id),
		ClassId::DropList => DropList::inherited_scroll_bar(cx, id),
		ClassId::PopupChoices => PopupChoices::inherited_scroll_bar(cx, id),
		ClassId::TaggedListBox
		| ClassId::CityList
		| ClassId::ImprovementsList
		| ClassId::ProductionList => TaggedListBox::inherited_scroll_bar(cx, id),
	}
}

/// `Window* detach_scroll_bar(Window*)` (slot 0x1c).
pub fn detach_scroll_bar(
	cx: &mut UiCx<'_>,
	id: WindowId,
	a0: Option<WindowId>,
) -> Option<WindowId> {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::Form
		| ClassId::Advisor
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::ScienceAdvisor
		| ClassId::TechTree
		| ClassId::TradeAdvisor
		| ClassId::AdvisorsForm
		| ClassId::AerialView
		| ClassId::AudioPreferences
		| ClassId::CampaignScreen
		| ClassId::CheckBox
		| ClassId::ChoiceGrid
		| ClassId::CityForm
		| ClassId::Civilopedia
		| ClassId::ContextMenu
		| ClassId::RightClickMenu
		| ClassId::Control
		| ClassId::Button
		| ClassId::CityProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::DebugWindow
		| ClassId::Demographics
		| ClassId::DiplomacyForm
		| ClassId::EraSplash
		| ClassId::EspionageState
		| ClassId::FileWindow
		| ClassId::GamespyConnecting
		| ClassId::GamespyStaging
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::MainGui
		| ClassId::MainScreen
		| ClassId::MpFilters
		| ClassId::MpJoining
		| ClassId::MpLobby
		| ClassId::MpSession
		| ClassId::MpWaiting
		| ClassId::PalaceView
		| ClassId::PickerField
		| ClassId::PlayerSetup
		| ClassId::Popup
		| ClassId::GamePopup
		| ClassId::GameMenu
		| ClassId::HistoryBook
		| ClassId::MpWaitingPopup
		| ClassId::NoticePopup
		| ClassId::TutorialPopup
		| ClassId::PickerPopup
		| ClassId::ProgressWindow
		| ClassId::RadioList
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::Spaceship
		| ClassId::TextField
		| ClassId::TextFieldGroup
		| ClassId::TileInfo
		| ClassId::UnusedForm
		| ClassId::VictoryScreen
		| ClassId::VictoryStatus
		| ClassId::WonderSplash
		| ClassId::WondersScreen
		| ClassId::WorldSetup => Window::detach_scroll_bar(cx, id, a0),
		ClassId::ListBox => ListBox::detach_scroll_bar(cx, id, a0),
		ClassId::DropList => DropList::detach_scroll_bar(cx, id, a0),
		ClassId::PopupChoices => PopupChoices::detach_scroll_bar(cx, id, a0),
		ClassId::TaggedListBox
		| ClassId::CityList
		| ClassId::ImprovementsList
		| ClassId::ProductionList => TaggedListBox::detach_scroll_bar(cx, id, a0),
	}
}

/// `uint32_t is_running_modal()` (slot 0x118).
pub fn is_running_modal(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::Form
		| ClassId::CheckBox
		| ClassId::ChoiceGrid
		| ClassId::ContextMenu
		| ClassId::Control
		| ClassId::Button
		| ClassId::CityProductionButton
		| ClassId::CommandButton
		| ClassId::DebugWindow
		| ClassId::FileWindow
		| ClassId::ListBox
		| ClassId::DropList
		| ClassId::TaggedListBox
		| ClassId::CityList
		| ClassId::ImprovementsList
		| ClassId::ProductionList
		| ClassId::MainGui
		| ClassId::MainScreen
		| ClassId::PickerField
		| ClassId::PlayerSetup
		| ClassId::ProgressWindow
		| ClassId::RadioList
		| ClassId::RankView
		| ClassId::ScrollBar
		| ClassId::TextField
		| ClassId::TextFieldGroup
		| ClassId::VictoryScreen
		| ClassId::WorldSetup => Window::is_running_modal(cx, id),
		ClassId::Advisor | ClassId::ScienceAdvisor | ClassId::TradeAdvisor => {
			Advisor::is_running_modal(cx, id)
		}
		ClassId::CultureAdvisor => CultureAdvisor::is_running_modal(cx, id),
		ClassId::DomesticAdvisor => DomesticAdvisor::is_running_modal(cx, id),
		ClassId::ForeignAdvisor => ForeignAdvisor::is_running_modal(cx, id),
		ClassId::MilitaryAdvisor => MilitaryAdvisor::is_running_modal(cx, id),
		ClassId::TechTree => TechTree::is_running_modal(cx, id),
		ClassId::AdvisorsForm => AdvisorsForm::is_running_modal(cx, id),
		ClassId::AerialView => AerialView::is_running_modal(cx, id),
		ClassId::AudioPreferences => AudioPreferences::is_running_modal(cx, id),
		ClassId::CampaignScreen => CampaignScreen::is_running_modal(cx, id),
		ClassId::CityForm => CityForm::is_running_modal(cx, id),
		ClassId::Civilopedia => Civilopedia::is_running_modal(cx, id),
		ClassId::RightClickMenu => RightClickMenu::is_running_modal(cx, id),
		ClassId::Credits => Credits::is_running_modal(cx, id),
		ClassId::Demographics => Demographics::is_running_modal(cx, id),
		ClassId::DiplomacyForm => DiplomacyForm::is_running_modal(cx, id),
		ClassId::EraSplash => EraSplash::is_running_modal(cx, id),
		ClassId::EspionageState => EspionageState::is_running_modal(cx, id),
		ClassId::GamespyConnecting => GamespyConnecting::is_running_modal(cx, id),
		ClassId::GamespyStaging => GamespyStaging::is_running_modal(cx, id),
		ClassId::Governor => Governor::is_running_modal(cx, id),
		ClassId::HallOfFame => HallOfFame::is_running_modal(cx, id),
		ClassId::PopupChoices => PopupChoices::is_running_modal(cx, id),
		ClassId::MpFilters => MpFilters::is_running_modal(cx, id),
		ClassId::MpJoining => MpJoining::is_running_modal(cx, id),
		ClassId::MpLobby => MpLobby::is_running_modal(cx, id),
		ClassId::MpSession => MpSession::is_running_modal(cx, id),
		ClassId::MpWaiting => MpWaiting::is_running_modal(cx, id),
		ClassId::PalaceView => PalaceView::is_running_modal(cx, id),
		ClassId::Popup | ClassId::PickerPopup => Popup::is_running_modal(cx, id),
		ClassId::GamePopup
		| ClassId::GameMenu
		| ClassId::HistoryBook
		| ClassId::MpWaitingPopup
		| ClassId::NoticePopup
		| ClassId::TutorialPopup => GamePopup::is_running_modal(cx, id),
		ClassId::RemasterSettingsDialog => RemasterSettingsDialog::is_running_modal(cx, id),
		ClassId::ReplayScreen => ReplayScreen::is_running_modal(cx, id),
		ClassId::ScenarioScreen => ScenarioScreen::is_running_modal(cx, id),
		ClassId::Spaceship => Spaceship::is_running_modal(cx, id),
		ClassId::TileInfo => TileInfo::is_running_modal(cx, id),
		ClassId::UnusedForm => UnusedForm::is_running_modal(cx, id),
		ClassId::VictoryStatus => VictoryStatus::is_running_modal(cx, id),
		ClassId::WonderSplash => WonderSplash::is_running_modal(cx, id),
		ClassId::WondersScreen => WondersScreen::is_running_modal(cx, id),
	}
}

/// `uint32_t input_wheel(int32_t, int32_t, int32_t)` (slot 0x64).
pub fn input_wheel(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32, a2: i32) -> u32 {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::Form
		| ClassId::Advisor
		| ClassId::ForeignAdvisor
		| ClassId::ScienceAdvisor
		| ClassId::TechTree
		| ClassId::AerialView
		| ClassId::AudioPreferences
		| ClassId::CampaignScreen
		| ClassId::CheckBox
		| ClassId::ChoiceGrid
		| ClassId::Civilopedia
		| ClassId::ContextMenu
		| ClassId::Control
		| ClassId::Button
		| ClassId::CityProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::DebugWindow
		| ClassId::Demographics
		| ClassId::DiplomacyForm
		| ClassId::EraSplash
		| ClassId::FileWindow
		| ClassId::GamespyConnecting
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::MainGui
		| ClassId::MpFilters
		| ClassId::MpJoining
		| ClassId::MpWaiting
		| ClassId::PalaceView
		| ClassId::PickerField
		| ClassId::PlayerSetup
		| ClassId::Popup
		| ClassId::GamePopup
		| ClassId::GameMenu
		| ClassId::HistoryBook
		| ClassId::MpWaitingPopup
		| ClassId::NoticePopup
		| ClassId::TutorialPopup
		| ClassId::PickerPopup
		| ClassId::ProgressWindow
		| ClassId::RadioList
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::Spaceship
		| ClassId::TextField
		| ClassId::TextFieldGroup
		| ClassId::TileInfo
		| ClassId::UnusedForm
		| ClassId::VictoryScreen
		| ClassId::WonderSplash
		| ClassId::WorldSetup => Window::input_wheel(cx, id, a0, a1, a2),
		ClassId::CultureAdvisor => CultureAdvisor::input_wheel(cx, id, a0, a1, a2),
		ClassId::DomesticAdvisor => DomesticAdvisor::input_wheel(cx, id, a0, a1, a2),
		ClassId::MilitaryAdvisor => MilitaryAdvisor::input_wheel(cx, id, a0, a1, a2),
		ClassId::TradeAdvisor => TradeAdvisor::input_wheel(cx, id, a0, a1, a2),
		ClassId::AdvisorsForm => AdvisorsForm::input_wheel(cx, id, a0, a1, a2),
		ClassId::CityForm => CityForm::input_wheel(cx, id, a0, a1, a2),
		ClassId::RightClickMenu => RightClickMenu::input_wheel(cx, id, a0, a1, a2),
		ClassId::EspionageState => EspionageState::input_wheel(cx, id, a0, a1, a2),
		ClassId::GamespyStaging => GamespyStaging::input_wheel(cx, id, a0, a1, a2),
		ClassId::ListBox => ListBox::input_wheel(cx, id, a0, a1, a2),
		ClassId::DropList => DropList::input_wheel(cx, id, a0, a1, a2),
		ClassId::PopupChoices => PopupChoices::input_wheel(cx, id, a0, a1, a2),
		ClassId::TaggedListBox
		| ClassId::CityList
		| ClassId::ImprovementsList
		| ClassId::ProductionList => TaggedListBox::input_wheel(cx, id, a0, a1, a2),
		ClassId::MainScreen => MainScreen::input_wheel(cx, id, a0, a1, a2),
		ClassId::MpLobby => MpLobby::input_wheel(cx, id, a0, a1, a2),
		ClassId::MpSession => MpSession::input_wheel(cx, id, a0, a1, a2),
		ClassId::VictoryStatus => VictoryStatus::input_wheel(cx, id, a0, a1, a2),
		ClassId::WondersScreen => WondersScreen::input_wheel(cx, id, a0, a1, a2),
	}
}

/// `uint32_t input_move(int32_t, int32_t, uint32_t)`.
pub fn input_move(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32, a2: u32) -> u32 {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::Form
		| ClassId::Advisor
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::ScienceAdvisor
		| ClassId::TechTree
		| ClassId::TradeAdvisor
		| ClassId::AdvisorsForm
		| ClassId::AerialView
		| ClassId::AudioPreferences
		| ClassId::CampaignScreen
		| ClassId::CheckBox
		| ClassId::ChoiceGrid
		| ClassId::CityForm
		| ClassId::Civilopedia
		| ClassId::ContextMenu
		| ClassId::RightClickMenu
		| ClassId::Control
		| ClassId::Button
		| ClassId::CityProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::DebugWindow
		| ClassId::Demographics
		| ClassId::DiplomacyForm
		| ClassId::EraSplash
		| ClassId::EspionageState
		| ClassId::FileWindow
		| ClassId::GamespyConnecting
		| ClassId::GamespyStaging
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::DropList
		| ClassId::TaggedListBox
		| ClassId::CityList
		| ClassId::ImprovementsList
		| ClassId::ProductionList
		| ClassId::MainGui
		| ClassId::MainScreen
		| ClassId::MpFilters
		| ClassId::MpJoining
		| ClassId::MpLobby
		| ClassId::MpSession
		| ClassId::MpWaiting
		| ClassId::PalaceView
		| ClassId::PlayerSetup
		| ClassId::Popup
		| ClassId::GamePopup
		| ClassId::GameMenu
		| ClassId::HistoryBook
		| ClassId::MpWaitingPopup
		| ClassId::NoticePopup
		| ClassId::TutorialPopup
		| ClassId::PickerPopup
		| ClassId::ProgressWindow
		| ClassId::RadioList
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::Spaceship
		| ClassId::TextField
		| ClassId::TextFieldGroup
		| ClassId::TileInfo
		| ClassId::UnusedForm
		| ClassId::VictoryScreen
		| ClassId::VictoryStatus
		| ClassId::WonderSplash
		| ClassId::WondersScreen
		| ClassId::WorldSetup => Window::input_move(cx, id, a0, a1, a2),
		ClassId::PopupChoices => PopupChoices::input_move(cx, id, a0, a1, a2),
		ClassId::PickerField => PickerField::input_move(cx, id, a0, a1, a2),
	}
}

/// `void input_leave(int32_t, int32_t)` (slot 0x70).
pub fn input_leave(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::Form
		| ClassId::Advisor
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::ScienceAdvisor
		| ClassId::TechTree
		| ClassId::TradeAdvisor
		| ClassId::AdvisorsForm
		| ClassId::AerialView
		| ClassId::CampaignScreen
		| ClassId::CityForm
		| ClassId::Civilopedia
		| ClassId::Credits
		| ClassId::DebugWindow
		| ClassId::Demographics
		| ClassId::DiplomacyForm
		| ClassId::EraSplash
		| ClassId::EspionageState
		| ClassId::FileWindow
		| ClassId::GamespyConnecting
		| ClassId::GamespyStaging
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::MainScreen
		| ClassId::MpFilters
		| ClassId::MpJoining
		| ClassId::MpLobby
		| ClassId::MpWaiting
		| ClassId::PalaceView
		| ClassId::PickerField
		| ClassId::PlayerSetup
		| ClassId::Popup
		| ClassId::GamePopup
		| ClassId::GameMenu
		| ClassId::HistoryBook
		| ClassId::MpWaitingPopup
		| ClassId::NoticePopup
		| ClassId::TutorialPopup
		| ClassId::ProgressWindow
		| ClassId::RankView
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::Spaceship
		| ClassId::TextField
		| ClassId::TextFieldGroup
		| ClassId::TileInfo
		| ClassId::UnusedForm
		| ClassId::VictoryScreen
		| ClassId::VictoryStatus
		| ClassId::WonderSplash
		| ClassId::WondersScreen
		| ClassId::WorldSetup => Window::input_leave(cx, id, a0, a1),
		ClassId::AudioPreferences => AudioPreferences::input_leave(cx, id, a0, a1),
		ClassId::CheckBox => CheckBox::input_leave(cx, id, a0, a1),
		ClassId::ChoiceGrid => ChoiceGrid::input_leave(cx, id, a0, a1),
		ClassId::ContextMenu | ClassId::RightClickMenu => ContextMenu::input_leave(cx, id, a0, a1),
		ClassId::Control => Control::input_leave(cx, id, a0, a1),
		ClassId::Button | ClassId::CityProductionButton | ClassId::CommandButton => {
			Button::input_leave(cx, id, a0, a1)
		}
		ClassId::ListBox => ListBox::input_leave(cx, id, a0, a1),
		ClassId::DropList => DropList::input_leave(cx, id, a0, a1),
		ClassId::PopupChoices => PopupChoices::input_leave(cx, id, a0, a1),
		ClassId::TaggedListBox
		| ClassId::CityList
		| ClassId::ImprovementsList
		| ClassId::ProductionList => TaggedListBox::input_leave(cx, id, a0, a1),
		ClassId::MainGui => MainGui::input_leave(cx, id, a0, a1),
		ClassId::MpSession => MpSession::input_leave(cx, id, a0, a1),
		ClassId::PickerPopup => PickerPopup::input_leave(cx, id, a0, a1),
		ClassId::RadioList => RadioList::input_leave(cx, id, a0, a1),
		ClassId::RemasterSettingsDialog => RemasterSettingsDialog::input_leave(cx, id, a0, a1),
		ClassId::ScrollBar => ScrollBar::input_leave(cx, id, a0, a1),
	}
}

/// `void input_key(uint32_t, uint32_t)`.
pub fn input_key(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: u32) {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::Form
		| ClassId::Advisor
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::ScienceAdvisor
		| ClassId::TechTree
		| ClassId::TradeAdvisor
		| ClassId::AdvisorsForm
		| ClassId::AerialView
		| ClassId::AudioPreferences
		| ClassId::CampaignScreen
		| ClassId::CheckBox
		| ClassId::ChoiceGrid
		| ClassId::Civilopedia
		| ClassId::ContextMenu
		| ClassId::RightClickMenu
		| ClassId::Control
		| ClassId::Button
		| ClassId::CityProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::DebugWindow
		| ClassId::Demographics
		| ClassId::EraSplash
		| ClassId::EspionageState
		| ClassId::FileWindow
		| ClassId::GamespyConnecting
		| ClassId::GamespyStaging
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::DropList
		| ClassId::TaggedListBox
		| ClassId::CityList
		| ClassId::ImprovementsList
		| ClassId::ProductionList
		| ClassId::MainGui
		| ClassId::MpFilters
		| ClassId::MpJoining
		| ClassId::MpLobby
		| ClassId::MpSession
		| ClassId::MpWaiting
		| ClassId::PalaceView
		| ClassId::PickerField
		| ClassId::PlayerSetup
		| ClassId::Popup
		| ClassId::GamePopup
		| ClassId::GameMenu
		| ClassId::HistoryBook
		| ClassId::MpWaitingPopup
		| ClassId::NoticePopup
		| ClassId::TutorialPopup
		| ClassId::PickerPopup
		| ClassId::ProgressWindow
		| ClassId::RadioList
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::Spaceship
		| ClassId::TextField
		| ClassId::TextFieldGroup
		| ClassId::TileInfo
		| ClassId::UnusedForm
		| ClassId::VictoryScreen
		| ClassId::VictoryStatus
		| ClassId::WonderSplash
		| ClassId::WondersScreen
		| ClassId::WorldSetup => Window::input_key(cx, id, a0, a1),
		ClassId::CityForm => CityForm::input_key(cx, id, a0, a1),
		ClassId::DiplomacyForm => DiplomacyForm::input_key(cx, id, a0, a1),
		ClassId::PopupChoices => PopupChoices::input_key(cx, id, a0, a1),
		ClassId::MainScreen => MainScreen::input_key(cx, id, a0, a1),
	}
}

/// `uint32_t input_character(uint32_t)`.
pub fn input_character(cx: &mut UiCx<'_>, id: WindowId, a0: u32) -> u32 {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::Form
		| ClassId::Advisor
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::ScienceAdvisor
		| ClassId::TechTree
		| ClassId::TradeAdvisor
		| ClassId::AdvisorsForm
		| ClassId::AerialView
		| ClassId::AudioPreferences
		| ClassId::CampaignScreen
		| ClassId::CheckBox
		| ClassId::ChoiceGrid
		| ClassId::CityForm
		| ClassId::Civilopedia
		| ClassId::ContextMenu
		| ClassId::RightClickMenu
		| ClassId::Control
		| ClassId::Button
		| ClassId::CityProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::DebugWindow
		| ClassId::Demographics
		| ClassId::DiplomacyForm
		| ClassId::EraSplash
		| ClassId::EspionageState
		| ClassId::FileWindow
		| ClassId::GamespyConnecting
		| ClassId::GamespyStaging
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::DropList
		| ClassId::TaggedListBox
		| ClassId::CityList
		| ClassId::ImprovementsList
		| ClassId::ProductionList
		| ClassId::MainGui
		| ClassId::MainScreen
		| ClassId::MpFilters
		| ClassId::MpJoining
		| ClassId::MpLobby
		| ClassId::MpSession
		| ClassId::MpWaiting
		| ClassId::PalaceView
		| ClassId::PickerField
		| ClassId::PlayerSetup
		| ClassId::Popup
		| ClassId::GamePopup
		| ClassId::GameMenu
		| ClassId::HistoryBook
		| ClassId::MpWaitingPopup
		| ClassId::NoticePopup
		| ClassId::TutorialPopup
		| ClassId::PickerPopup
		| ClassId::ProgressWindow
		| ClassId::RadioList
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::Spaceship
		| ClassId::TextField
		| ClassId::TextFieldGroup
		| ClassId::TileInfo
		| ClassId::UnusedForm
		| ClassId::VictoryScreen
		| ClassId::VictoryStatus
		| ClassId::WonderSplash
		| ClassId::WondersScreen
		| ClassId::WorldSetup => Window::input_character(cx, id, a0),
		ClassId::PopupChoices => PopupChoices::input_character(cx, id, a0),
	}
}

/// `void input_left_down(uint32_t, int32_t, int32_t, uint32_t)`.
pub fn input_left_down(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: i32, a2: i32, a3: u32) {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::Form
		| ClassId::Advisor
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::ScienceAdvisor
		| ClassId::TechTree
		| ClassId::TradeAdvisor
		| ClassId::AdvisorsForm
		| ClassId::AerialView
		| ClassId::AudioPreferences
		| ClassId::CampaignScreen
		| ClassId::CheckBox
		| ClassId::ChoiceGrid
		| ClassId::CityForm
		| ClassId::Civilopedia
		| ClassId::ContextMenu
		| ClassId::RightClickMenu
		| ClassId::Control
		| ClassId::Button
		| ClassId::CityProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::DebugWindow
		| ClassId::Demographics
		| ClassId::DiplomacyForm
		| ClassId::EraSplash
		| ClassId::EspionageState
		| ClassId::FileWindow
		| ClassId::GamespyConnecting
		| ClassId::GamespyStaging
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::DropList
		| ClassId::TaggedListBox
		| ClassId::CityList
		| ClassId::ImprovementsList
		| ClassId::ProductionList
		| ClassId::MainGui
		| ClassId::MainScreen
		| ClassId::MpFilters
		| ClassId::MpJoining
		| ClassId::MpLobby
		| ClassId::MpSession
		| ClassId::MpWaiting
		| ClassId::PalaceView
		| ClassId::PickerField
		| ClassId::PlayerSetup
		| ClassId::Popup
		| ClassId::GamePopup
		| ClassId::GameMenu
		| ClassId::HistoryBook
		| ClassId::MpWaitingPopup
		| ClassId::NoticePopup
		| ClassId::TutorialPopup
		| ClassId::PickerPopup
		| ClassId::ProgressWindow
		| ClassId::RadioList
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::Spaceship
		| ClassId::TextField
		| ClassId::TextFieldGroup
		| ClassId::TileInfo
		| ClassId::UnusedForm
		| ClassId::VictoryScreen
		| ClassId::VictoryStatus
		| ClassId::WonderSplash
		| ClassId::WondersScreen
		| ClassId::WorldSetup => Window::input_left_down(cx, id, a0, a1, a2, a3),
		ClassId::PopupChoices => PopupChoices::input_left_down(cx, id, a0, a1, a2, a3),
	}
}

/// `uint32_t input_left_up(int32_t, int32_t, uint32_t)`.
pub fn input_left_up(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32, a2: u32) -> u32 {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::Form
		| ClassId::Advisor
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::ScienceAdvisor
		| ClassId::TechTree
		| ClassId::TradeAdvisor
		| ClassId::AdvisorsForm
		| ClassId::AerialView
		| ClassId::AudioPreferences
		| ClassId::CampaignScreen
		| ClassId::CheckBox
		| ClassId::ChoiceGrid
		| ClassId::CityForm
		| ClassId::Civilopedia
		| ClassId::ContextMenu
		| ClassId::RightClickMenu
		| ClassId::Control
		| ClassId::Button
		| ClassId::CityProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::DebugWindow
		| ClassId::Demographics
		| ClassId::DiplomacyForm
		| ClassId::EraSplash
		| ClassId::EspionageState
		| ClassId::FileWindow
		| ClassId::GamespyConnecting
		| ClassId::GamespyStaging
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::DropList
		| ClassId::TaggedListBox
		| ClassId::CityList
		| ClassId::ImprovementsList
		| ClassId::ProductionList
		| ClassId::MainGui
		| ClassId::MainScreen
		| ClassId::MpFilters
		| ClassId::MpJoining
		| ClassId::MpLobby
		| ClassId::MpSession
		| ClassId::MpWaiting
		| ClassId::PalaceView
		| ClassId::PickerField
		| ClassId::PlayerSetup
		| ClassId::Popup
		| ClassId::GamePopup
		| ClassId::GameMenu
		| ClassId::HistoryBook
		| ClassId::MpWaitingPopup
		| ClassId::NoticePopup
		| ClassId::TutorialPopup
		| ClassId::PickerPopup
		| ClassId::ProgressWindow
		| ClassId::RadioList
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::Spaceship
		| ClassId::TextField
		| ClassId::TextFieldGroup
		| ClassId::TileInfo
		| ClassId::UnusedForm
		| ClassId::VictoryScreen
		| ClassId::VictoryStatus
		| ClassId::WonderSplash
		| ClassId::WondersScreen
		| ClassId::WorldSetup => Window::input_left_up(cx, id, a0, a1, a2),
		ClassId::PopupChoices => PopupChoices::input_left_up(cx, id, a0, a1, a2),
	}
}

/// `void input_right_down(uint32_t, int32_t, int32_t, uint32_t)`.
pub fn input_right_down(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: i32, a2: i32, a3: u32) {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::Form
		| ClassId::Advisor
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::ScienceAdvisor
		| ClassId::TechTree
		| ClassId::TradeAdvisor
		| ClassId::AdvisorsForm
		| ClassId::AerialView
		| ClassId::AudioPreferences
		| ClassId::CampaignScreen
		| ClassId::CheckBox
		| ClassId::ChoiceGrid
		| ClassId::CityForm
		| ClassId::Civilopedia
		| ClassId::ContextMenu
		| ClassId::RightClickMenu
		| ClassId::Control
		| ClassId::Button
		| ClassId::CityProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::DebugWindow
		| ClassId::Demographics
		| ClassId::DiplomacyForm
		| ClassId::EraSplash
		| ClassId::EspionageState
		| ClassId::FileWindow
		| ClassId::GamespyConnecting
		| ClassId::GamespyStaging
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::DropList
		| ClassId::TaggedListBox
		| ClassId::CityList
		| ClassId::ImprovementsList
		| ClassId::ProductionList
		| ClassId::MainGui
		| ClassId::MainScreen
		| ClassId::MpFilters
		| ClassId::MpJoining
		| ClassId::MpLobby
		| ClassId::MpSession
		| ClassId::MpWaiting
		| ClassId::PalaceView
		| ClassId::PickerField
		| ClassId::PlayerSetup
		| ClassId::Popup
		| ClassId::GamePopup
		| ClassId::GameMenu
		| ClassId::HistoryBook
		| ClassId::MpWaitingPopup
		| ClassId::NoticePopup
		| ClassId::TutorialPopup
		| ClassId::PickerPopup
		| ClassId::ProgressWindow
		| ClassId::RadioList
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::Spaceship
		| ClassId::TextField
		| ClassId::TextFieldGroup
		| ClassId::TileInfo
		| ClassId::UnusedForm
		| ClassId::VictoryScreen
		| ClassId::VictoryStatus
		| ClassId::WonderSplash
		| ClassId::WondersScreen
		| ClassId::WorldSetup => Window::input_right_down(cx, id, a0, a1, a2, a3),
		ClassId::PopupChoices => PopupChoices::input_right_down(cx, id, a0, a1, a2, a3),
	}
}

/// `uint32_t input_right_up(int32_t, int32_t, uint32_t)`.
pub fn input_right_up(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32, a2: u32) -> u32 {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::Form
		| ClassId::Advisor
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::ScienceAdvisor
		| ClassId::TechTree
		| ClassId::TradeAdvisor
		| ClassId::AdvisorsForm
		| ClassId::AerialView
		| ClassId::AudioPreferences
		| ClassId::CampaignScreen
		| ClassId::CheckBox
		| ClassId::ChoiceGrid
		| ClassId::CityForm
		| ClassId::Civilopedia
		| ClassId::ContextMenu
		| ClassId::RightClickMenu
		| ClassId::Control
		| ClassId::Button
		| ClassId::CityProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::DebugWindow
		| ClassId::Demographics
		| ClassId::DiplomacyForm
		| ClassId::EraSplash
		| ClassId::EspionageState
		| ClassId::FileWindow
		| ClassId::GamespyConnecting
		| ClassId::GamespyStaging
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::DropList
		| ClassId::TaggedListBox
		| ClassId::CityList
		| ClassId::ImprovementsList
		| ClassId::ProductionList
		| ClassId::MainGui
		| ClassId::MainScreen
		| ClassId::MpFilters
		| ClassId::MpJoining
		| ClassId::MpLobby
		| ClassId::MpSession
		| ClassId::MpWaiting
		| ClassId::PalaceView
		| ClassId::PickerField
		| ClassId::PlayerSetup
		| ClassId::Popup
		| ClassId::GamePopup
		| ClassId::GameMenu
		| ClassId::HistoryBook
		| ClassId::MpWaitingPopup
		| ClassId::NoticePopup
		| ClassId::TutorialPopup
		| ClassId::PickerPopup
		| ClassId::ProgressWindow
		| ClassId::RadioList
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::Spaceship
		| ClassId::TextField
		| ClassId::TextFieldGroup
		| ClassId::TileInfo
		| ClassId::UnusedForm
		| ClassId::VictoryScreen
		| ClassId::VictoryStatus
		| ClassId::WonderSplash
		| ClassId::WondersScreen
		| ClassId::WorldSetup => Window::input_right_up(cx, id, a0, a1, a2),
		ClassId::PopupChoices => PopupChoices::input_right_up(cx, id, a0, a1, a2),
	}
}

/// `int32_t hit_frame(int32_t, int32_t)`.
pub fn hit_frame(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) -> i32 {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::Form
		| ClassId::Advisor
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::ScienceAdvisor
		| ClassId::TechTree
		| ClassId::TradeAdvisor
		| ClassId::AdvisorsForm
		| ClassId::AerialView
		| ClassId::AudioPreferences
		| ClassId::CampaignScreen
		| ClassId::CheckBox
		| ClassId::ChoiceGrid
		| ClassId::CityForm
		| ClassId::Civilopedia
		| ClassId::ContextMenu
		| ClassId::RightClickMenu
		| ClassId::Control
		| ClassId::Button
		| ClassId::CityProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::DebugWindow
		| ClassId::Demographics
		| ClassId::DiplomacyForm
		| ClassId::EraSplash
		| ClassId::EspionageState
		| ClassId::FileWindow
		| ClassId::GamespyConnecting
		| ClassId::GamespyStaging
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::DropList
		| ClassId::TaggedListBox
		| ClassId::CityList
		| ClassId::ImprovementsList
		| ClassId::ProductionList
		| ClassId::MainGui
		| ClassId::MainScreen
		| ClassId::MpFilters
		| ClassId::MpJoining
		| ClassId::MpLobby
		| ClassId::MpSession
		| ClassId::MpWaiting
		| ClassId::PalaceView
		| ClassId::PickerField
		| ClassId::PlayerSetup
		| ClassId::ProgressWindow
		| ClassId::RadioList
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::Spaceship
		| ClassId::TextField
		| ClassId::TextFieldGroup
		| ClassId::TileInfo
		| ClassId::UnusedForm
		| ClassId::VictoryScreen
		| ClassId::VictoryStatus
		| ClassId::WonderSplash
		| ClassId::WondersScreen
		| ClassId::WorldSetup => Window::hit_frame(cx, id, a0, a1),
		ClassId::PopupChoices => PopupChoices::hit_frame(cx, id, a0, a1),
		ClassId::Popup
		| ClassId::GamePopup
		| ClassId::GameMenu
		| ClassId::HistoryBook
		| ClassId::MpWaitingPopup
		| ClassId::NoticePopup
		| ClassId::TutorialPopup
		| ClassId::PickerPopup => Popup::hit_frame(cx, id, a0, a1),
	}
}

/// `void button_hovered(int32_t, uint32_t)`.
pub fn button_hovered(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: u32) {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::Form
		| ClassId::Advisor
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::ScienceAdvisor
		| ClassId::TechTree
		| ClassId::TradeAdvisor
		| ClassId::AdvisorsForm
		| ClassId::AerialView
		| ClassId::AudioPreferences
		| ClassId::CampaignScreen
		| ClassId::CheckBox
		| ClassId::ChoiceGrid
		| ClassId::CityForm
		| ClassId::Civilopedia
		| ClassId::ContextMenu
		| ClassId::RightClickMenu
		| ClassId::Control
		| ClassId::Button
		| ClassId::CityProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::DebugWindow
		| ClassId::Demographics
		| ClassId::DiplomacyForm
		| ClassId::EraSplash
		| ClassId::EspionageState
		| ClassId::FileWindow
		| ClassId::GamespyConnecting
		| ClassId::GamespyStaging
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::DropList
		| ClassId::TaggedListBox
		| ClassId::CityList
		| ClassId::ImprovementsList
		| ClassId::ProductionList
		| ClassId::MainGui
		| ClassId::MainScreen
		| ClassId::MpFilters
		| ClassId::MpJoining
		| ClassId::MpLobby
		| ClassId::MpSession
		| ClassId::MpWaiting
		| ClassId::PalaceView
		| ClassId::PickerField
		| ClassId::PlayerSetup
		| ClassId::Popup
		| ClassId::GamePopup
		| ClassId::GameMenu
		| ClassId::HistoryBook
		| ClassId::MpWaitingPopup
		| ClassId::NoticePopup
		| ClassId::TutorialPopup
		| ClassId::PickerPopup
		| ClassId::ProgressWindow
		| ClassId::RadioList
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::Spaceship
		| ClassId::TextField
		| ClassId::TextFieldGroup
		| ClassId::TileInfo
		| ClassId::UnusedForm
		| ClassId::VictoryScreen
		| ClassId::VictoryStatus
		| ClassId::WonderSplash
		| ClassId::WondersScreen
		| ClassId::WorldSetup => Window::button_hovered(cx, id, a0, a1),
		ClassId::PopupChoices => PopupChoices::button_hovered(cx, id, a0, a1),
	}
}

/// `uint32_t button_repeated(int32_t)`.
pub fn button_repeated(cx: &mut UiCx<'_>, id: WindowId, a0: i32) -> u32 {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::Form
		| ClassId::Advisor
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::ScienceAdvisor
		| ClassId::TechTree
		| ClassId::TradeAdvisor
		| ClassId::AdvisorsForm
		| ClassId::AerialView
		| ClassId::AudioPreferences
		| ClassId::CampaignScreen
		| ClassId::CheckBox
		| ClassId::ChoiceGrid
		| ClassId::CityForm
		| ClassId::Civilopedia
		| ClassId::ContextMenu
		| ClassId::RightClickMenu
		| ClassId::Control
		| ClassId::Button
		| ClassId::CityProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::DebugWindow
		| ClassId::Demographics
		| ClassId::DiplomacyForm
		| ClassId::EraSplash
		| ClassId::EspionageState
		| ClassId::FileWindow
		| ClassId::GamespyConnecting
		| ClassId::GamespyStaging
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::DropList
		| ClassId::TaggedListBox
		| ClassId::CityList
		| ClassId::ImprovementsList
		| ClassId::ProductionList
		| ClassId::MainGui
		| ClassId::MainScreen
		| ClassId::MpFilters
		| ClassId::MpJoining
		| ClassId::MpLobby
		| ClassId::MpSession
		| ClassId::MpWaiting
		| ClassId::PalaceView
		| ClassId::PickerField
		| ClassId::PlayerSetup
		| ClassId::Popup
		| ClassId::GamePopup
		| ClassId::GameMenu
		| ClassId::HistoryBook
		| ClassId::MpWaitingPopup
		| ClassId::NoticePopup
		| ClassId::TutorialPopup
		| ClassId::PickerPopup
		| ClassId::ProgressWindow
		| ClassId::RadioList
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::Spaceship
		| ClassId::TextField
		| ClassId::TextFieldGroup
		| ClassId::TileInfo
		| ClassId::UnusedForm
		| ClassId::VictoryScreen
		| ClassId::VictoryStatus
		| ClassId::WonderSplash
		| ClassId::WondersScreen
		| ClassId::WorldSetup => Window::button_repeated(cx, id, a0),
		ClassId::PopupChoices => PopupChoices::button_repeated(cx, id, a0),
		ClassId::ScrollBar => ScrollBar::button_repeated(cx, id, a0),
	}
}

/// `void button_released(int32_t)`.
pub fn button_released(cx: &mut UiCx<'_>, id: WindowId, a0: i32) {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::Form
		| ClassId::Advisor
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::ScienceAdvisor
		| ClassId::TechTree
		| ClassId::TradeAdvisor
		| ClassId::AdvisorsForm
		| ClassId::AerialView
		| ClassId::AudioPreferences
		| ClassId::CampaignScreen
		| ClassId::CheckBox
		| ClassId::ChoiceGrid
		| ClassId::CityForm
		| ClassId::Civilopedia
		| ClassId::ContextMenu
		| ClassId::RightClickMenu
		| ClassId::Control
		| ClassId::Button
		| ClassId::CityProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::DebugWindow
		| ClassId::Demographics
		| ClassId::DiplomacyForm
		| ClassId::EraSplash
		| ClassId::EspionageState
		| ClassId::FileWindow
		| ClassId::GamespyConnecting
		| ClassId::GamespyStaging
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::DropList
		| ClassId::TaggedListBox
		| ClassId::CityList
		| ClassId::ImprovementsList
		| ClassId::ProductionList
		| ClassId::MainGui
		| ClassId::MainScreen
		| ClassId::MpFilters
		| ClassId::MpJoining
		| ClassId::MpLobby
		| ClassId::MpSession
		| ClassId::MpWaiting
		| ClassId::PalaceView
		| ClassId::PickerField
		| ClassId::PlayerSetup
		| ClassId::Popup
		| ClassId::GamePopup
		| ClassId::GameMenu
		| ClassId::HistoryBook
		| ClassId::MpWaitingPopup
		| ClassId::NoticePopup
		| ClassId::TutorialPopup
		| ClassId::PickerPopup
		| ClassId::ProgressWindow
		| ClassId::RadioList
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::Spaceship
		| ClassId::TextField
		| ClassId::TextFieldGroup
		| ClassId::TileInfo
		| ClassId::UnusedForm
		| ClassId::VictoryScreen
		| ClassId::VictoryStatus
		| ClassId::WonderSplash
		| ClassId::WondersScreen
		| ClassId::WorldSetup => Window::button_released(cx, id, a0),
		ClassId::PopupChoices => PopupChoices::button_released(cx, id, a0),
	}
}

/// `void button_pressed(int32_t)`.
pub fn button_pressed(cx: &mut UiCx<'_>, id: WindowId, a0: i32) {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::Form
		| ClassId::Advisor
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::ScienceAdvisor
		| ClassId::TechTree
		| ClassId::TradeAdvisor
		| ClassId::AdvisorsForm
		| ClassId::AerialView
		| ClassId::AudioPreferences
		| ClassId::CampaignScreen
		| ClassId::CheckBox
		| ClassId::ChoiceGrid
		| ClassId::CityForm
		| ClassId::Civilopedia
		| ClassId::ContextMenu
		| ClassId::RightClickMenu
		| ClassId::Control
		| ClassId::Button
		| ClassId::CityProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::DebugWindow
		| ClassId::Demographics
		| ClassId::DiplomacyForm
		| ClassId::EraSplash
		| ClassId::EspionageState
		| ClassId::FileWindow
		| ClassId::GamespyConnecting
		| ClassId::GamespyStaging
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::DropList
		| ClassId::TaggedListBox
		| ClassId::CityList
		| ClassId::ImprovementsList
		| ClassId::ProductionList
		| ClassId::MainGui
		| ClassId::MainScreen
		| ClassId::MpFilters
		| ClassId::MpJoining
		| ClassId::MpLobby
		| ClassId::MpSession
		| ClassId::MpWaiting
		| ClassId::PalaceView
		| ClassId::PickerField
		| ClassId::PlayerSetup
		| ClassId::Popup
		| ClassId::GamePopup
		| ClassId::GameMenu
		| ClassId::HistoryBook
		| ClassId::MpWaitingPopup
		| ClassId::NoticePopup
		| ClassId::TutorialPopup
		| ClassId::PickerPopup
		| ClassId::ProgressWindow
		| ClassId::RadioList
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::Spaceship
		| ClassId::TextField
		| ClassId::TextFieldGroup
		| ClassId::TileInfo
		| ClassId::UnusedForm
		| ClassId::VictoryScreen
		| ClassId::VictoryStatus
		| ClassId::WonderSplash
		| ClassId::WondersScreen
		| ClassId::WorldSetup => Window::button_pressed(cx, id, a0),
		ClassId::PopupChoices => PopupChoices::button_pressed(cx, id, a0),
	}
}

/// `void button_state(int32_t, int32_t)`.
pub fn button_state(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::Form
		| ClassId::Advisor
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::ScienceAdvisor
		| ClassId::TechTree
		| ClassId::TradeAdvisor
		| ClassId::AdvisorsForm
		| ClassId::AerialView
		| ClassId::AudioPreferences
		| ClassId::CampaignScreen
		| ClassId::CheckBox
		| ClassId::ChoiceGrid
		| ClassId::CityForm
		| ClassId::Civilopedia
		| ClassId::ContextMenu
		| ClassId::RightClickMenu
		| ClassId::Control
		| ClassId::Button
		| ClassId::CityProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::DebugWindow
		| ClassId::Demographics
		| ClassId::DiplomacyForm
		| ClassId::EraSplash
		| ClassId::EspionageState
		| ClassId::FileWindow
		| ClassId::GamespyConnecting
		| ClassId::GamespyStaging
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::DropList
		| ClassId::TaggedListBox
		| ClassId::CityList
		| ClassId::ImprovementsList
		| ClassId::ProductionList
		| ClassId::MainGui
		| ClassId::MainScreen
		| ClassId::MpFilters
		| ClassId::MpJoining
		| ClassId::MpLobby
		| ClassId::MpSession
		| ClassId::MpWaiting
		| ClassId::PalaceView
		| ClassId::PickerField
		| ClassId::PlayerSetup
		| ClassId::Popup
		| ClassId::GamePopup
		| ClassId::GameMenu
		| ClassId::HistoryBook
		| ClassId::MpWaitingPopup
		| ClassId::NoticePopup
		| ClassId::TutorialPopup
		| ClassId::PickerPopup
		| ClassId::ProgressWindow
		| ClassId::RadioList
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::Spaceship
		| ClassId::TextField
		| ClassId::TextFieldGroup
		| ClassId::TileInfo
		| ClassId::UnusedForm
		| ClassId::VictoryScreen
		| ClassId::VictoryStatus
		| ClassId::WonderSplash
		| ClassId::WondersScreen
		| ClassId::WorldSetup => Window::button_state(cx, id, a0, a1),
		ClassId::PopupChoices => PopupChoices::button_state(cx, id, a0, a1),
	}
}

/// `uint32_t draw_button_text(Window*, const char*, int32_t)`.
pub fn draw_button_text(
	cx: &mut UiCx<'_>,
	id: WindowId,
	a0: Option<WindowId>,
	a1: &[u8],
	a2: i32,
) -> u32 {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::Form
		| ClassId::Advisor
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::ScienceAdvisor
		| ClassId::TechTree
		| ClassId::TradeAdvisor
		| ClassId::AdvisorsForm
		| ClassId::AerialView
		| ClassId::AudioPreferences
		| ClassId::CampaignScreen
		| ClassId::CheckBox
		| ClassId::ChoiceGrid
		| ClassId::CityForm
		| ClassId::Civilopedia
		| ClassId::ContextMenu
		| ClassId::RightClickMenu
		| ClassId::Control
		| ClassId::Button
		| ClassId::CityProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::DebugWindow
		| ClassId::Demographics
		| ClassId::DiplomacyForm
		| ClassId::EraSplash
		| ClassId::EspionageState
		| ClassId::FileWindow
		| ClassId::GamespyConnecting
		| ClassId::GamespyStaging
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::DropList
		| ClassId::TaggedListBox
		| ClassId::CityList
		| ClassId::ImprovementsList
		| ClassId::ProductionList
		| ClassId::MainGui
		| ClassId::MainScreen
		| ClassId::MpFilters
		| ClassId::MpJoining
		| ClassId::MpLobby
		| ClassId::MpSession
		| ClassId::MpWaiting
		| ClassId::PalaceView
		| ClassId::PickerField
		| ClassId::PlayerSetup
		| ClassId::Popup
		| ClassId::GamePopup
		| ClassId::GameMenu
		| ClassId::HistoryBook
		| ClassId::MpWaitingPopup
		| ClassId::NoticePopup
		| ClassId::TutorialPopup
		| ClassId::PickerPopup
		| ClassId::ProgressWindow
		| ClassId::RadioList
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::Spaceship
		| ClassId::TextField
		| ClassId::TextFieldGroup
		| ClassId::TileInfo
		| ClassId::UnusedForm
		| ClassId::VictoryScreen
		| ClassId::VictoryStatus
		| ClassId::WonderSplash
		| ClassId::WondersScreen
		| ClassId::WorldSetup => Window::draw_button_text(cx, id, a0, a1, a2),
		ClassId::PopupChoices => PopupChoices::draw_button_text(cx, id, a0, a1, a2),
	}
}

/// `void menu_to_screen(int32_t*, int32_t*)` (slot 0x180).
pub fn menu_to_screen(cx: &mut UiCx<'_>, id: WindowId, a0: &mut i32, a1: &mut i32) {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::Form
		| ClassId::AdvisorsForm
		| ClassId::AerialView
		| ClassId::AudioPreferences
		| ClassId::CampaignScreen
		| ClassId::CheckBox
		| ClassId::ChoiceGrid
		| ClassId::CityForm
		| ClassId::Civilopedia
		| ClassId::ContextMenu
		| ClassId::RightClickMenu
		| ClassId::Control
		| ClassId::Button
		| ClassId::CityProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::DebugWindow
		| ClassId::Demographics
		| ClassId::DiplomacyForm
		| ClassId::EraSplash
		| ClassId::EspionageState
		| ClassId::FileWindow
		| ClassId::GamespyConnecting
		| ClassId::GamespyStaging
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::DropList
		| ClassId::TaggedListBox
		| ClassId::CityList
		| ClassId::ImprovementsList
		| ClassId::ProductionList
		| ClassId::MainGui
		| ClassId::MainScreen
		| ClassId::MpFilters
		| ClassId::MpJoining
		| ClassId::MpLobby
		| ClassId::MpSession
		| ClassId::MpWaiting
		| ClassId::PalaceView
		| ClassId::PickerField
		| ClassId::PlayerSetup
		| ClassId::ProgressWindow
		| ClassId::RadioList
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::Spaceship
		| ClassId::TextField
		| ClassId::TextFieldGroup
		| ClassId::TileInfo
		| ClassId::VictoryScreen
		| ClassId::VictoryStatus
		| ClassId::WonderSplash
		| ClassId::WondersScreen
		| ClassId::WorldSetup => Window::menu_to_screen(cx, id, a0, a1),
		ClassId::Advisor
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::ScienceAdvisor
		| ClassId::TradeAdvisor => Advisor::menu_to_screen(cx, id, a0, a1),
		ClassId::TechTree => TechTree::menu_to_screen(cx, id, a0, a1),
		ClassId::PopupChoices => PopupChoices::menu_to_screen(cx, id, a0, a1),
		ClassId::Popup
		| ClassId::GamePopup
		| ClassId::GameMenu
		| ClassId::HistoryBook
		| ClassId::MpWaitingPopup
		| ClassId::NoticePopup
		| ClassId::TutorialPopup
		| ClassId::PickerPopup => Popup::menu_to_screen(cx, id, a0, a1),
		ClassId::UnusedForm => UnusedForm::menu_to_screen(cx, id, a0, a1),
	}
}

/// `void advisor_screen_made()` (slot 0x184).
pub fn advisor_screen_made(cx: &mut UiCx<'_>, id: WindowId) {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::Form
		| ClassId::AdvisorsForm
		| ClassId::AerialView
		| ClassId::AudioPreferences
		| ClassId::CampaignScreen
		| ClassId::CheckBox
		| ClassId::ChoiceGrid
		| ClassId::CityForm
		| ClassId::Civilopedia
		| ClassId::ContextMenu
		| ClassId::RightClickMenu
		| ClassId::Control
		| ClassId::Button
		| ClassId::CityProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::DebugWindow
		| ClassId::Demographics
		| ClassId::DiplomacyForm
		| ClassId::EraSplash
		| ClassId::EspionageState
		| ClassId::FileWindow
		| ClassId::GamespyConnecting
		| ClassId::GamespyStaging
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::DropList
		| ClassId::TaggedListBox
		| ClassId::CityList
		| ClassId::ImprovementsList
		| ClassId::ProductionList
		| ClassId::MainGui
		| ClassId::MainScreen
		| ClassId::MpFilters
		| ClassId::MpJoining
		| ClassId::MpLobby
		| ClassId::MpSession
		| ClassId::MpWaiting
		| ClassId::PalaceView
		| ClassId::PickerField
		| ClassId::PlayerSetup
		| ClassId::ProgressWindow
		| ClassId::RadioList
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::Spaceship
		| ClassId::TextField
		| ClassId::TextFieldGroup
		| ClassId::TileInfo
		| ClassId::VictoryScreen
		| ClassId::VictoryStatus
		| ClassId::WonderSplash
		| ClassId::WondersScreen
		| ClassId::WorldSetup => Window::advisor_screen_made(cx, id),
		ClassId::Advisor => Advisor::advisor_screen_made(cx, id),
		ClassId::CultureAdvisor => CultureAdvisor::advisor_screen_made(cx, id),
		ClassId::DomesticAdvisor => DomesticAdvisor::advisor_screen_made(cx, id),
		ClassId::ForeignAdvisor => ForeignAdvisor::advisor_screen_made(cx, id),
		ClassId::MilitaryAdvisor => MilitaryAdvisor::advisor_screen_made(cx, id),
		ClassId::ScienceAdvisor => ScienceAdvisor::advisor_screen_made(cx, id),
		ClassId::TechTree => TechTree::advisor_screen_made(cx, id),
		ClassId::TradeAdvisor => TradeAdvisor::advisor_screen_made(cx, id),
		ClassId::PopupChoices => PopupChoices::advisor_screen_made(cx, id),
		ClassId::Popup
		| ClassId::GamePopup
		| ClassId::GameMenu
		| ClassId::HistoryBook
		| ClassId::MpWaitingPopup
		| ClassId::NoticePopup
		| ClassId::TutorialPopup
		| ClassId::PickerPopup => Popup::advisor_screen_made(cx, id),
		ClassId::UnusedForm => UnusedForm::advisor_screen_made(cx, id),
	}
}

/// `uint32_t invoke_button(int32_t)` (slot 0xd4).
pub fn invoke_button(cx: &mut UiCx<'_>, id: WindowId, a0: i32) -> u32 {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::Form
		| ClassId::Advisor
		| ClassId::CheckBox
		| ClassId::ChoiceGrid
		| ClassId::ContextMenu
		| ClassId::RightClickMenu
		| ClassId::Control
		| ClassId::Button
		| ClassId::CityProductionButton
		| ClassId::CommandButton
		| ClassId::DebugWindow
		| ClassId::DiplomacyForm
		| ClassId::Governor
		| ClassId::ListBox
		| ClassId::DropList
		| ClassId::TaggedListBox
		| ClassId::CityList
		| ClassId::ImprovementsList
		| ClassId::ProductionList
		| ClassId::MainScreen
		| ClassId::ProgressWindow
		| ClassId::RadioList
		| ClassId::RankView
		| ClassId::TextField
		| ClassId::TextFieldGroup
		| ClassId::UnusedForm
		| ClassId::VictoryScreen => Window::invoke_button(cx, id, a0),
		ClassId::CultureAdvisor => CultureAdvisor::invoke_button(cx, id, a0),
		ClassId::DomesticAdvisor => DomesticAdvisor::invoke_button(cx, id, a0),
		ClassId::ForeignAdvisor => ForeignAdvisor::invoke_button(cx, id, a0),
		ClassId::MilitaryAdvisor => MilitaryAdvisor::invoke_button(cx, id, a0),
		ClassId::ScienceAdvisor => ScienceAdvisor::invoke_button(cx, id, a0),
		ClassId::TechTree => TechTree::invoke_button(cx, id, a0),
		ClassId::TradeAdvisor => TradeAdvisor::invoke_button(cx, id, a0),
		ClassId::AdvisorsForm => AdvisorsForm::invoke_button(cx, id, a0),
		ClassId::AerialView => AerialView::invoke_button(cx, id, a0),
		ClassId::AudioPreferences => AudioPreferences::invoke_button(cx, id, a0),
		ClassId::CampaignScreen => CampaignScreen::invoke_button(cx, id, a0),
		ClassId::CityForm => CityForm::invoke_button(cx, id, a0),
		ClassId::Civilopedia => Civilopedia::invoke_button(cx, id, a0),
		ClassId::Credits => Credits::invoke_button(cx, id, a0),
		ClassId::Demographics => Demographics::invoke_button(cx, id, a0),
		ClassId::EraSplash => EraSplash::invoke_button(cx, id, a0),
		ClassId::EspionageState => EspionageState::invoke_button(cx, id, a0),
		ClassId::FileWindow => FileWindow::invoke_button(cx, id, a0),
		ClassId::GamespyConnecting => GamespyConnecting::invoke_button(cx, id, a0),
		ClassId::GamespyStaging => GamespyStaging::invoke_button(cx, id, a0),
		ClassId::HallOfFame => HallOfFame::invoke_button(cx, id, a0),
		ClassId::PopupChoices => PopupChoices::invoke_button(cx, id, a0),
		ClassId::MainGui => MainGui::invoke_button(cx, id, a0),
		ClassId::MpFilters => MpFilters::invoke_button(cx, id, a0),
		ClassId::MpJoining => MpJoining::invoke_button(cx, id, a0),
		ClassId::MpLobby => MpLobby::invoke_button(cx, id, a0),
		ClassId::MpSession => MpSession::invoke_button(cx, id, a0),
		ClassId::MpWaiting => MpWaiting::invoke_button(cx, id, a0),
		ClassId::PalaceView => PalaceView::invoke_button(cx, id, a0),
		ClassId::PickerField => PickerField::invoke_button(cx, id, a0),
		ClassId::PlayerSetup => PlayerSetup::invoke_button(cx, id, a0),
		ClassId::Popup | ClassId::PickerPopup => Popup::invoke_button(cx, id, a0),
		ClassId::GamePopup
		| ClassId::GameMenu
		| ClassId::HistoryBook
		| ClassId::MpWaitingPopup
		| ClassId::NoticePopup
		| ClassId::TutorialPopup => GamePopup::invoke_button(cx, id, a0),
		ClassId::RemasterSettingsDialog => RemasterSettingsDialog::invoke_button(cx, id, a0),
		ClassId::ReplayScreen => ReplayScreen::invoke_button(cx, id, a0),
		ClassId::ScenarioScreen => ScenarioScreen::invoke_button(cx, id, a0),
		ClassId::ScrollBar => ScrollBar::invoke_button(cx, id, a0),
		ClassId::Spaceship => Spaceship::invoke_button(cx, id, a0),
		ClassId::TileInfo => TileInfo::invoke_button(cx, id, a0),
		ClassId::VictoryStatus => VictoryStatus::invoke_button(cx, id, a0),
		ClassId::WonderSplash => WonderSplash::invoke_button(cx, id, a0),
		ClassId::WondersScreen => WondersScreen::invoke_button(cx, id, a0),
		ClassId::WorldSetup => WorldSetup::invoke_button(cx, id, a0),
	}
}

/// `void advance_focus()`.
pub fn advance_focus(cx: &mut UiCx<'_>, id: WindowId) {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::Form
		| ClassId::Advisor
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::ScienceAdvisor
		| ClassId::TechTree
		| ClassId::TradeAdvisor
		| ClassId::AdvisorsForm
		| ClassId::AerialView
		| ClassId::AudioPreferences
		| ClassId::CampaignScreen
		| ClassId::CheckBox
		| ClassId::ChoiceGrid
		| ClassId::CityForm
		| ClassId::Civilopedia
		| ClassId::ContextMenu
		| ClassId::RightClickMenu
		| ClassId::Control
		| ClassId::Button
		| ClassId::CityProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::DebugWindow
		| ClassId::Demographics
		| ClassId::DiplomacyForm
		| ClassId::EraSplash
		| ClassId::EspionageState
		| ClassId::FileWindow
		| ClassId::GamespyConnecting
		| ClassId::GamespyStaging
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::DropList
		| ClassId::TaggedListBox
		| ClassId::CityList
		| ClassId::ImprovementsList
		| ClassId::ProductionList
		| ClassId::MainGui
		| ClassId::MainScreen
		| ClassId::MpFilters
		| ClassId::MpJoining
		| ClassId::MpLobby
		| ClassId::MpSession
		| ClassId::MpWaiting
		| ClassId::PalaceView
		| ClassId::PickerField
		| ClassId::PlayerSetup
		| ClassId::Popup
		| ClassId::GamePopup
		| ClassId::GameMenu
		| ClassId::HistoryBook
		| ClassId::MpWaitingPopup
		| ClassId::NoticePopup
		| ClassId::TutorialPopup
		| ClassId::PickerPopup
		| ClassId::ProgressWindow
		| ClassId::RadioList
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::Spaceship
		| ClassId::TileInfo
		| ClassId::UnusedForm
		| ClassId::VictoryScreen
		| ClassId::VictoryStatus
		| ClassId::WonderSplash
		| ClassId::WondersScreen
		| ClassId::WorldSetup => Window::advance_focus(cx, id),
		ClassId::PopupChoices => PopupChoices::advance_focus(cx, id),
		ClassId::TextField => TextField::advance_focus(cx, id),
		ClassId::TextFieldGroup => TextFieldGroup::advance_focus(cx, id),
	}
}

/// `uint32_t region_mouse_move(uint32_t, uint32_t, UiRect*)`.
pub fn region_mouse_move(
	cx: &mut UiCx<'_>,
	id: WindowId,
	a0: u32,
	a1: u32,
	a2: &mut UiRect,
) -> u32 {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::Form
		| ClassId::Advisor
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::ScienceAdvisor
		| ClassId::TechTree
		| ClassId::TradeAdvisor
		| ClassId::AdvisorsForm
		| ClassId::AerialView
		| ClassId::AudioPreferences
		| ClassId::CampaignScreen
		| ClassId::CheckBox
		| ClassId::ChoiceGrid
		| ClassId::CityForm
		| ClassId::Civilopedia
		| ClassId::ContextMenu
		| ClassId::RightClickMenu
		| ClassId::Control
		| ClassId::Button
		| ClassId::CityProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::DebugWindow
		| ClassId::Demographics
		| ClassId::DiplomacyForm
		| ClassId::EraSplash
		| ClassId::EspionageState
		| ClassId::FileWindow
		| ClassId::GamespyConnecting
		| ClassId::GamespyStaging
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::DropList
		| ClassId::TaggedListBox
		| ClassId::CityList
		| ClassId::ImprovementsList
		| ClassId::ProductionList
		| ClassId::MainGui
		| ClassId::MainScreen
		| ClassId::MpFilters
		| ClassId::MpJoining
		| ClassId::MpLobby
		| ClassId::MpSession
		| ClassId::MpWaiting
		| ClassId::PalaceView
		| ClassId::PickerField
		| ClassId::PlayerSetup
		| ClassId::Popup
		| ClassId::GamePopup
		| ClassId::GameMenu
		| ClassId::HistoryBook
		| ClassId::MpWaitingPopup
		| ClassId::NoticePopup
		| ClassId::TutorialPopup
		| ClassId::PickerPopup
		| ClassId::ProgressWindow
		| ClassId::RadioList
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::Spaceship
		| ClassId::TextField
		| ClassId::TextFieldGroup
		| ClassId::TileInfo
		| ClassId::UnusedForm
		| ClassId::VictoryScreen
		| ClassId::VictoryStatus
		| ClassId::WonderSplash
		| ClassId::WondersScreen
		| ClassId::WorldSetup => Window::region_mouse_move(cx, id, a0, a1, a2),
		ClassId::PopupChoices => PopupChoices::region_mouse_move(cx, id, a0, a1, a2),
	}
}

/// `void mouse_move(uint32_t, uint32_t)` (slot 0x6c).
pub fn mouse_move(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: u32) {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::Form
		| ClassId::CampaignScreen
		| ClassId::DebugWindow
		| ClassId::Demographics
		| ClassId::EraSplash
		| ClassId::FileWindow
		| ClassId::GamespyConnecting
		| ClassId::MpJoining
		| ClassId::MpWaiting
		| ClassId::PickerField
		| ClassId::Popup
		| ClassId::ProgressWindow
		| ClassId::ScenarioScreen
		| ClassId::TextFieldGroup
		| ClassId::TileInfo
		| ClassId::VictoryStatus => Window::mouse_move(cx, id, a0, a1),
		ClassId::Advisor | ClassId::ScienceAdvisor => Advisor::mouse_move(cx, id, a0, a1),
		ClassId::CultureAdvisor => CultureAdvisor::mouse_move(cx, id, a0, a1),
		ClassId::DomesticAdvisor => DomesticAdvisor::mouse_move(cx, id, a0, a1),
		ClassId::ForeignAdvisor => ForeignAdvisor::mouse_move(cx, id, a0, a1),
		ClassId::MilitaryAdvisor => MilitaryAdvisor::mouse_move(cx, id, a0, a1),
		ClassId::TechTree => TechTree::mouse_move(cx, id, a0, a1),
		ClassId::TradeAdvisor => TradeAdvisor::mouse_move(cx, id, a0, a1),
		ClassId::AdvisorsForm => AdvisorsForm::mouse_move(cx, id, a0, a1),
		ClassId::AerialView => AerialView::mouse_move(cx, id, a0, a1),
		ClassId::AudioPreferences => AudioPreferences::mouse_move(cx, id, a0, a1),
		ClassId::CheckBox => CheckBox::mouse_move(cx, id, a0, a1),
		ClassId::ChoiceGrid => ChoiceGrid::mouse_move(cx, id, a0, a1),
		ClassId::CityForm => CityForm::mouse_move(cx, id, a0, a1),
		ClassId::Civilopedia => Civilopedia::mouse_move(cx, id, a0, a1),
		ClassId::ContextMenu | ClassId::RightClickMenu => ContextMenu::mouse_move(cx, id, a0, a1),
		ClassId::Control => Control::mouse_move(cx, id, a0, a1),
		ClassId::Button | ClassId::CityProductionButton | ClassId::CommandButton => {
			Button::mouse_move(cx, id, a0, a1)
		}
		ClassId::Credits => Credits::mouse_move(cx, id, a0, a1),
		ClassId::DiplomacyForm => DiplomacyForm::mouse_move(cx, id, a0, a1),
		ClassId::EspionageState => EspionageState::mouse_move(cx, id, a0, a1),
		ClassId::GamespyStaging => GamespyStaging::mouse_move(cx, id, a0, a1),
		ClassId::Governor => Governor::mouse_move(cx, id, a0, a1),
		ClassId::HallOfFame => HallOfFame::mouse_move(cx, id, a0, a1),
		ClassId::ListBox => ListBox::mouse_move(cx, id, a0, a1),
		ClassId::DropList => DropList::mouse_move(cx, id, a0, a1),
		ClassId::PopupChoices => PopupChoices::mouse_move(cx, id, a0, a1),
		ClassId::TaggedListBox
		| ClassId::CityList
		| ClassId::ImprovementsList
		| ClassId::ProductionList => TaggedListBox::mouse_move(cx, id, a0, a1),
		ClassId::MainGui => MainGui::mouse_move(cx, id, a0, a1),
		ClassId::MainScreen => MainScreen::mouse_move(cx, id, a0, a1),
		ClassId::MpFilters => MpFilters::mouse_move(cx, id, a0, a1),
		ClassId::MpLobby => MpLobby::mouse_move(cx, id, a0, a1),
		ClassId::MpSession => MpSession::mouse_move(cx, id, a0, a1),
		ClassId::PalaceView => PalaceView::mouse_move(cx, id, a0, a1),
		ClassId::PlayerSetup => PlayerSetup::mouse_move(cx, id, a0, a1),
		ClassId::GamePopup
		| ClassId::GameMenu
		| ClassId::HistoryBook
		| ClassId::MpWaitingPopup
		| ClassId::NoticePopup
		| ClassId::TutorialPopup => GamePopup::mouse_move(cx, id, a0, a1),
		ClassId::PickerPopup => PickerPopup::mouse_move(cx, id, a0, a1),
		ClassId::RadioList => RadioList::mouse_move(cx, id, a0, a1),
		ClassId::RankView => RankView::mouse_move(cx, id, a0, a1),
		ClassId::RemasterSettingsDialog => RemasterSettingsDialog::mouse_move(cx, id, a0, a1),
		ClassId::ReplayScreen => ReplayScreen::mouse_move(cx, id, a0, a1),
		ClassId::ScrollBar => ScrollBar::mouse_move(cx, id, a0, a1),
		ClassId::Spaceship => Spaceship::mouse_move(cx, id, a0, a1),
		ClassId::TextField => TextField::mouse_move(cx, id, a0, a1),
		ClassId::UnusedForm => UnusedForm::mouse_move(cx, id, a0, a1),
		ClassId::VictoryScreen => VictoryScreen::mouse_move(cx, id, a0, a1),
		ClassId::WonderSplash => WonderSplash::mouse_move(cx, id, a0, a1),
		ClassId::WondersScreen => WondersScreen::mouse_move(cx, id, a0, a1),
		ClassId::WorldSetup => WorldSetup::mouse_move(cx, id, a0, a1),
	}
}

/// `void alternate_mouse_move(uint32_t, uint32_t)`.
pub fn alternate_mouse_move(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: u32) {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::Form
		| ClassId::Advisor
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::ScienceAdvisor
		| ClassId::TechTree
		| ClassId::TradeAdvisor
		| ClassId::AdvisorsForm
		| ClassId::AerialView
		| ClassId::AudioPreferences
		| ClassId::CampaignScreen
		| ClassId::CheckBox
		| ClassId::ChoiceGrid
		| ClassId::CityForm
		| ClassId::Civilopedia
		| ClassId::ContextMenu
		| ClassId::RightClickMenu
		| ClassId::Control
		| ClassId::Button
		| ClassId::CityProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::DebugWindow
		| ClassId::Demographics
		| ClassId::DiplomacyForm
		| ClassId::EraSplash
		| ClassId::EspionageState
		| ClassId::FileWindow
		| ClassId::GamespyConnecting
		| ClassId::GamespyStaging
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::DropList
		| ClassId::TaggedListBox
		| ClassId::CityList
		| ClassId::ImprovementsList
		| ClassId::ProductionList
		| ClassId::MainGui
		| ClassId::MainScreen
		| ClassId::MpFilters
		| ClassId::MpJoining
		| ClassId::MpLobby
		| ClassId::MpSession
		| ClassId::MpWaiting
		| ClassId::PalaceView
		| ClassId::PickerField
		| ClassId::PlayerSetup
		| ClassId::Popup
		| ClassId::GamePopup
		| ClassId::GameMenu
		| ClassId::HistoryBook
		| ClassId::MpWaitingPopup
		| ClassId::NoticePopup
		| ClassId::TutorialPopup
		| ClassId::PickerPopup
		| ClassId::ProgressWindow
		| ClassId::RadioList
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::Spaceship
		| ClassId::TextField
		| ClassId::TextFieldGroup
		| ClassId::TileInfo
		| ClassId::UnusedForm
		| ClassId::VictoryScreen
		| ClassId::VictoryStatus
		| ClassId::WonderSplash
		| ClassId::WondersScreen
		| ClassId::WorldSetup => Window::alternate_mouse_move(cx, id, a0, a1),
		ClassId::PopupChoices => PopupChoices::alternate_mouse_move(cx, id, a0, a1),
	}
}

/// `uint32_t follow_number_link(uint32_t, int32_t)` (slot 0x160).
pub fn follow_number_link(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: i32) -> u32 {
	match cx.ui.windows.class(id) {
		ClassId::Window => Window::follow_number_link(cx, id, a0, a1),
		ClassId::Form
		| ClassId::Advisor
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::ScienceAdvisor
		| ClassId::TechTree
		| ClassId::TradeAdvisor
		| ClassId::AdvisorsForm
		| ClassId::AerialView
		| ClassId::AudioPreferences
		| ClassId::CampaignScreen
		| ClassId::CheckBox
		| ClassId::ChoiceGrid
		| ClassId::CityForm
		| ClassId::ContextMenu
		| ClassId::RightClickMenu
		| ClassId::Control
		| ClassId::Button
		| ClassId::CityProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::DebugWindow
		| ClassId::Demographics
		| ClassId::DiplomacyForm
		| ClassId::EraSplash
		| ClassId::EspionageState
		| ClassId::FileWindow
		| ClassId::GamespyConnecting
		| ClassId::GamespyStaging
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::DropList
		| ClassId::TaggedListBox
		| ClassId::CityList
		| ClassId::ImprovementsList
		| ClassId::ProductionList
		| ClassId::MainGui
		| ClassId::MainScreen
		| ClassId::MpFilters
		| ClassId::MpJoining
		| ClassId::MpLobby
		| ClassId::MpSession
		| ClassId::MpWaiting
		| ClassId::PalaceView
		| ClassId::PickerField
		| ClassId::PlayerSetup
		| ClassId::Popup
		| ClassId::PickerPopup
		| ClassId::ProgressWindow
		| ClassId::RadioList
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::TextField
		| ClassId::TextFieldGroup
		| ClassId::TileInfo
		| ClassId::UnusedForm
		| ClassId::VictoryScreen
		| ClassId::VictoryStatus
		| ClassId::WonderSplash
		| ClassId::WondersScreen
		| ClassId::WorldSetup => Form::follow_number_link(cx, id, a0, a1),
		ClassId::Civilopedia => Civilopedia::follow_number_link(cx, id, a0, a1),
		ClassId::PopupChoices => PopupChoices::follow_number_link(cx, id, a0, a1),
		ClassId::GamePopup
		| ClassId::GameMenu
		| ClassId::HistoryBook
		| ClassId::MpWaitingPopup
		| ClassId::NoticePopup
		| ClassId::TutorialPopup => GamePopup::follow_number_link(cx, id, a0, a1),
		ClassId::Spaceship => Spaceship::follow_number_link(cx, id, a0, a1),
	}
}

/// `uint32_t follow_name_link(uint32_t, const char*)` (slot 0x164).
pub fn follow_name_link(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: &[u8]) -> u32 {
	match cx.ui.windows.class(id) {
		ClassId::Window => Window::follow_name_link(cx, id, a0, a1),
		ClassId::Form
		| ClassId::Advisor
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::ScienceAdvisor
		| ClassId::TechTree
		| ClassId::TradeAdvisor
		| ClassId::AdvisorsForm
		| ClassId::AerialView
		| ClassId::AudioPreferences
		| ClassId::CampaignScreen
		| ClassId::CheckBox
		| ClassId::ChoiceGrid
		| ClassId::CityForm
		| ClassId::ContextMenu
		| ClassId::RightClickMenu
		| ClassId::Control
		| ClassId::Button
		| ClassId::CityProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::DebugWindow
		| ClassId::Demographics
		| ClassId::DiplomacyForm
		| ClassId::EraSplash
		| ClassId::EspionageState
		| ClassId::FileWindow
		| ClassId::GamespyConnecting
		| ClassId::GamespyStaging
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::DropList
		| ClassId::TaggedListBox
		| ClassId::CityList
		| ClassId::ImprovementsList
		| ClassId::ProductionList
		| ClassId::MainGui
		| ClassId::MainScreen
		| ClassId::MpFilters
		| ClassId::MpJoining
		| ClassId::MpLobby
		| ClassId::MpSession
		| ClassId::MpWaiting
		| ClassId::PalaceView
		| ClassId::PickerField
		| ClassId::PlayerSetup
		| ClassId::Popup
		| ClassId::PickerPopup
		| ClassId::ProgressWindow
		| ClassId::RadioList
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::TextField
		| ClassId::TextFieldGroup
		| ClassId::TileInfo
		| ClassId::UnusedForm
		| ClassId::VictoryScreen
		| ClassId::VictoryStatus
		| ClassId::WonderSplash
		| ClassId::WondersScreen
		| ClassId::WorldSetup => Form::follow_name_link(cx, id, a0, a1),
		ClassId::Civilopedia => Civilopedia::follow_name_link(cx, id, a0, a1),
		ClassId::PopupChoices => PopupChoices::follow_name_link(cx, id, a0, a1),
		ClassId::GamePopup
		| ClassId::GameMenu
		| ClassId::HistoryBook
		| ClassId::MpWaitingPopup
		| ClassId::NoticePopup
		| ClassId::TutorialPopup => GamePopup::follow_name_link(cx, id, a0, a1),
		ClassId::Spaceship => Spaceship::follow_name_link(cx, id, a0, a1),
	}
}

/// `uint32_t release_key(uint32_t)`.
pub fn release_key(cx: &mut UiCx<'_>, id: WindowId, a0: u32) -> u32 {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::Form
		| ClassId::Advisor
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::ScienceAdvisor
		| ClassId::TechTree
		| ClassId::TradeAdvisor
		| ClassId::AdvisorsForm
		| ClassId::AerialView
		| ClassId::AudioPreferences
		| ClassId::CampaignScreen
		| ClassId::CheckBox
		| ClassId::ChoiceGrid
		| ClassId::CityForm
		| ClassId::Civilopedia
		| ClassId::ContextMenu
		| ClassId::RightClickMenu
		| ClassId::Credits
		| ClassId::DebugWindow
		| ClassId::Demographics
		| ClassId::DiplomacyForm
		| ClassId::EraSplash
		| ClassId::EspionageState
		| ClassId::FileWindow
		| ClassId::GamespyConnecting
		| ClassId::GamespyStaging
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::DropList
		| ClassId::TaggedListBox
		| ClassId::CityList
		| ClassId::ImprovementsList
		| ClassId::ProductionList
		| ClassId::MainGui
		| ClassId::MainScreen
		| ClassId::MpFilters
		| ClassId::MpJoining
		| ClassId::MpLobby
		| ClassId::MpSession
		| ClassId::MpWaiting
		| ClassId::PalaceView
		| ClassId::PickerField
		| ClassId::PlayerSetup
		| ClassId::ProgressWindow
		| ClassId::RadioList
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::Spaceship
		| ClassId::TextField
		| ClassId::TextFieldGroup
		| ClassId::TileInfo
		| ClassId::UnusedForm
		| ClassId::VictoryScreen
		| ClassId::VictoryStatus
		| ClassId::WonderSplash
		| ClassId::WondersScreen
		| ClassId::WorldSetup => Window::release_key(cx, id, a0),
		ClassId::Control
		| ClassId::Button
		| ClassId::CityProductionButton
		| ClassId::CommandButton => Control::release_key(cx, id, a0),
		ClassId::PopupChoices => PopupChoices::release_key(cx, id, a0),
		ClassId::Popup
		| ClassId::GamePopup
		| ClassId::GameMenu
		| ClassId::HistoryBook
		| ClassId::MpWaitingPopup
		| ClassId::NoticePopup
		| ClassId::TutorialPopup
		| ClassId::PickerPopup => Popup::release_key(cx, id, a0),
	}
}

/// `uint32_t press_key(uint32_t)` (slot 0x90).
pub fn press_key(cx: &mut UiCx<'_>, id: WindowId, a0: u32) -> u32 {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::Form
		| ClassId::Advisor
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::ScienceAdvisor
		| ClassId::TechTree
		| ClassId::TradeAdvisor
		| ClassId::AdvisorsForm
		| ClassId::AerialView
		| ClassId::AudioPreferences
		| ClassId::CampaignScreen
		| ClassId::CityForm
		| ClassId::Civilopedia
		| ClassId::ContextMenu
		| ClassId::RightClickMenu
		| ClassId::Credits
		| ClassId::DebugWindow
		| ClassId::Demographics
		| ClassId::DiplomacyForm
		| ClassId::EraSplash
		| ClassId::EspionageState
		| ClassId::FileWindow
		| ClassId::GamespyConnecting
		| ClassId::GamespyStaging
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::MainGui
		| ClassId::MainScreen
		| ClassId::MpFilters
		| ClassId::MpJoining
		| ClassId::MpLobby
		| ClassId::MpSession
		| ClassId::MpWaiting
		| ClassId::PalaceView
		| ClassId::PickerField
		| ClassId::PlayerSetup
		| ClassId::ProgressWindow
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::Spaceship
		| ClassId::TextFieldGroup
		| ClassId::TileInfo
		| ClassId::UnusedForm
		| ClassId::VictoryScreen
		| ClassId::WonderSplash
		| ClassId::WondersScreen
		| ClassId::WorldSetup => Window::press_key(cx, id, a0),
		ClassId::CheckBox => CheckBox::press_key(cx, id, a0),
		ClassId::ChoiceGrid => ChoiceGrid::press_key(cx, id, a0),
		ClassId::Control
		| ClassId::Button
		| ClassId::CityProductionButton
		| ClassId::CommandButton => Control::press_key(cx, id, a0),
		ClassId::ListBox => ListBox::press_key(cx, id, a0),
		ClassId::DropList => DropList::press_key(cx, id, a0),
		ClassId::PopupChoices => PopupChoices::press_key(cx, id, a0),
		ClassId::TaggedListBox
		| ClassId::CityList
		| ClassId::ImprovementsList
		| ClassId::ProductionList => TaggedListBox::press_key(cx, id, a0),
		ClassId::Popup
		| ClassId::GamePopup
		| ClassId::GameMenu
		| ClassId::HistoryBook
		| ClassId::MpWaitingPopup
		| ClassId::NoticePopup
		| ClassId::TutorialPopup
		| ClassId::PickerPopup => Popup::press_key(cx, id, a0),
		ClassId::RadioList => RadioList::press_key(cx, id, a0),
		ClassId::TextField => TextField::press_key(cx, id, a0),
		ClassId::VictoryStatus => VictoryStatus::press_key(cx, id, a0),
	}
}

/// `ScrollBar* make_scroll_bar()`.
pub fn make_scroll_bar(cx: &mut UiCx<'_>, id: WindowId) -> Option<WindowId> {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::Form
		| ClassId::Advisor
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::ScienceAdvisor
		| ClassId::TechTree
		| ClassId::TradeAdvisor
		| ClassId::AdvisorsForm
		| ClassId::AerialView
		| ClassId::AudioPreferences
		| ClassId::CampaignScreen
		| ClassId::CheckBox
		| ClassId::ChoiceGrid
		| ClassId::CityForm
		| ClassId::Civilopedia
		| ClassId::ContextMenu
		| ClassId::RightClickMenu
		| ClassId::Control
		| ClassId::Button
		| ClassId::CityProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::DebugWindow
		| ClassId::Demographics
		| ClassId::DiplomacyForm
		| ClassId::EraSplash
		| ClassId::EspionageState
		| ClassId::GamespyConnecting
		| ClassId::GamespyStaging
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::DropList
		| ClassId::TaggedListBox
		| ClassId::CityList
		| ClassId::ImprovementsList
		| ClassId::ProductionList
		| ClassId::MainGui
		| ClassId::MainScreen
		| ClassId::MpFilters
		| ClassId::MpJoining
		| ClassId::MpLobby
		| ClassId::MpSession
		| ClassId::MpWaiting
		| ClassId::PalaceView
		| ClassId::PickerField
		| ClassId::PlayerSetup
		| ClassId::Popup
		| ClassId::GamePopup
		| ClassId::GameMenu
		| ClassId::HistoryBook
		| ClassId::MpWaitingPopup
		| ClassId::NoticePopup
		| ClassId::TutorialPopup
		| ClassId::PickerPopup
		| ClassId::ProgressWindow
		| ClassId::RadioList
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::Spaceship
		| ClassId::TextField
		| ClassId::TextFieldGroup
		| ClassId::TileInfo
		| ClassId::UnusedForm
		| ClassId::VictoryScreen
		| ClassId::VictoryStatus
		| ClassId::WonderSplash
		| ClassId::WondersScreen
		| ClassId::WorldSetup => Window::make_scroll_bar(cx, id),
		ClassId::FileWindow => FileWindow::make_scroll_bar(cx, id),
		ClassId::PopupChoices => PopupChoices::make_scroll_bar(cx, id),
	}
}

/// `Window* release_scroll_bar(Window*)`.
pub fn release_scroll_bar(
	cx: &mut UiCx<'_>,
	id: WindowId,
	a0: Option<WindowId>,
) -> Option<WindowId> {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::Form
		| ClassId::Advisor
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::ScienceAdvisor
		| ClassId::TechTree
		| ClassId::TradeAdvisor
		| ClassId::AdvisorsForm
		| ClassId::AerialView
		| ClassId::AudioPreferences
		| ClassId::CampaignScreen
		| ClassId::CheckBox
		| ClassId::ChoiceGrid
		| ClassId::CityForm
		| ClassId::Civilopedia
		| ClassId::ContextMenu
		| ClassId::RightClickMenu
		| ClassId::Control
		| ClassId::Button
		| ClassId::CityProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::DebugWindow
		| ClassId::Demographics
		| ClassId::DiplomacyForm
		| ClassId::EraSplash
		| ClassId::EspionageState
		| ClassId::GamespyConnecting
		| ClassId::GamespyStaging
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::DropList
		| ClassId::TaggedListBox
		| ClassId::CityList
		| ClassId::ImprovementsList
		| ClassId::ProductionList
		| ClassId::MainGui
		| ClassId::MainScreen
		| ClassId::MpFilters
		| ClassId::MpJoining
		| ClassId::MpLobby
		| ClassId::MpSession
		| ClassId::MpWaiting
		| ClassId::PalaceView
		| ClassId::PickerField
		| ClassId::PlayerSetup
		| ClassId::Popup
		| ClassId::GamePopup
		| ClassId::GameMenu
		| ClassId::HistoryBook
		| ClassId::MpWaitingPopup
		| ClassId::NoticePopup
		| ClassId::TutorialPopup
		| ClassId::PickerPopup
		| ClassId::ProgressWindow
		| ClassId::RadioList
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::Spaceship
		| ClassId::TextField
		| ClassId::TextFieldGroup
		| ClassId::TileInfo
		| ClassId::UnusedForm
		| ClassId::VictoryScreen
		| ClassId::VictoryStatus
		| ClassId::WonderSplash
		| ClassId::WondersScreen
		| ClassId::WorldSetup => Window::release_scroll_bar(cx, id, a0),
		ClassId::FileWindow => FileWindow::release_scroll_bar(cx, id, a0),
		ClassId::PopupChoices => PopupChoices::release_scroll_bar(cx, id, a0),
	}
}

/// `uint32_t draw_control_background(Window*)`.
pub fn draw_control_background(cx: &mut UiCx<'_>, id: WindowId, a0: Option<WindowId>) -> u32 {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::Form
		| ClassId::Advisor
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::ScienceAdvisor
		| ClassId::TechTree
		| ClassId::TradeAdvisor
		| ClassId::AdvisorsForm
		| ClassId::AerialView
		| ClassId::AudioPreferences
		| ClassId::CampaignScreen
		| ClassId::CheckBox
		| ClassId::ChoiceGrid
		| ClassId::CityForm
		| ClassId::Civilopedia
		| ClassId::ContextMenu
		| ClassId::RightClickMenu
		| ClassId::Control
		| ClassId::Button
		| ClassId::CityProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::DebugWindow
		| ClassId::Demographics
		| ClassId::DiplomacyForm
		| ClassId::EraSplash
		| ClassId::EspionageState
		| ClassId::FileWindow
		| ClassId::GamespyConnecting
		| ClassId::GamespyStaging
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::DropList
		| ClassId::TaggedListBox
		| ClassId::CityList
		| ClassId::ImprovementsList
		| ClassId::ProductionList
		| ClassId::MainGui
		| ClassId::MainScreen
		| ClassId::MpFilters
		| ClassId::MpJoining
		| ClassId::MpLobby
		| ClassId::MpSession
		| ClassId::MpWaiting
		| ClassId::PalaceView
		| ClassId::PickerField
		| ClassId::PlayerSetup
		| ClassId::Popup
		| ClassId::GamePopup
		| ClassId::GameMenu
		| ClassId::HistoryBook
		| ClassId::MpWaitingPopup
		| ClassId::NoticePopup
		| ClassId::TutorialPopup
		| ClassId::PickerPopup
		| ClassId::ProgressWindow
		| ClassId::RadioList
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::Spaceship
		| ClassId::TextField
		| ClassId::TextFieldGroup
		| ClassId::TileInfo
		| ClassId::UnusedForm
		| ClassId::VictoryScreen
		| ClassId::VictoryStatus
		| ClassId::WonderSplash
		| ClassId::WondersScreen
		| ClassId::WorldSetup => Window::draw_control_background(cx, id, a0),
		ClassId::PopupChoices => PopupChoices::draw_control_background(cx, id, a0),
	}
}

/// `uint32_t draw_control_row(Window*, int32_t, uint32_t, UiRect*)`.
pub fn draw_control_row(
	cx: &mut UiCx<'_>,
	id: WindowId,
	a0: Option<WindowId>,
	a1: i32,
	a2: u32,
	a3: &mut UiRect,
) -> u32 {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::Form
		| ClassId::Advisor
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::ScienceAdvisor
		| ClassId::TechTree
		| ClassId::TradeAdvisor
		| ClassId::AdvisorsForm
		| ClassId::AerialView
		| ClassId::AudioPreferences
		| ClassId::CampaignScreen
		| ClassId::CheckBox
		| ClassId::ChoiceGrid
		| ClassId::CityForm
		| ClassId::Civilopedia
		| ClassId::ContextMenu
		| ClassId::RightClickMenu
		| ClassId::Control
		| ClassId::Button
		| ClassId::CityProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::DebugWindow
		| ClassId::Demographics
		| ClassId::DiplomacyForm
		| ClassId::EraSplash
		| ClassId::EspionageState
		| ClassId::FileWindow
		| ClassId::GamespyConnecting
		| ClassId::GamespyStaging
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::DropList
		| ClassId::TaggedListBox
		| ClassId::CityList
		| ClassId::ImprovementsList
		| ClassId::ProductionList
		| ClassId::MainGui
		| ClassId::MainScreen
		| ClassId::MpFilters
		| ClassId::MpJoining
		| ClassId::MpLobby
		| ClassId::MpSession
		| ClassId::MpWaiting
		| ClassId::PalaceView
		| ClassId::PickerField
		| ClassId::PlayerSetup
		| ClassId::Popup
		| ClassId::GamePopup
		| ClassId::GameMenu
		| ClassId::HistoryBook
		| ClassId::MpWaitingPopup
		| ClassId::NoticePopup
		| ClassId::TutorialPopup
		| ClassId::PickerPopup
		| ClassId::ProgressWindow
		| ClassId::RadioList
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::Spaceship
		| ClassId::TextField
		| ClassId::TextFieldGroup
		| ClassId::TileInfo
		| ClassId::UnusedForm
		| ClassId::VictoryScreen
		| ClassId::VictoryStatus
		| ClassId::WonderSplash
		| ClassId::WondersScreen
		| ClassId::WorldSetup => Window::draw_control_row(cx, id, a0, a1, a2, a3),
		ClassId::PopupChoices => PopupChoices::draw_control_row(cx, id, a0, a1, a2, a3),
	}
}

/// `uint32_t left_button_up(int32_t, int32_t)` (slot 0x74).
pub fn left_button_up(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) -> u32 {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::Form
		| ClassId::CheckBox
		| ClassId::ContextMenu
		| ClassId::RightClickMenu
		| ClassId::DebugWindow
		| ClassId::EraSplash
		| ClassId::FileWindow
		| ClassId::GamespyConnecting
		| ClassId::MpJoining
		| ClassId::MpWaiting
		| ClassId::ProgressWindow
		| ClassId::RadioList
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ScenarioScreen
		| ClassId::Spaceship
		| ClassId::TextField
		| ClassId::TextFieldGroup
		| ClassId::TileInfo
		| ClassId::VictoryScreen => Window::left_button_up(cx, id, a0, a1),
		ClassId::Advisor => Advisor::left_button_up(cx, id, a0, a1),
		ClassId::CultureAdvisor => CultureAdvisor::left_button_up(cx, id, a0, a1),
		ClassId::DomesticAdvisor => DomesticAdvisor::left_button_up(cx, id, a0, a1),
		ClassId::ForeignAdvisor => ForeignAdvisor::left_button_up(cx, id, a0, a1),
		ClassId::MilitaryAdvisor => MilitaryAdvisor::left_button_up(cx, id, a0, a1),
		ClassId::ScienceAdvisor => ScienceAdvisor::left_button_up(cx, id, a0, a1),
		ClassId::TechTree => TechTree::left_button_up(cx, id, a0, a1),
		ClassId::TradeAdvisor => TradeAdvisor::left_button_up(cx, id, a0, a1),
		ClassId::AdvisorsForm => AdvisorsForm::left_button_up(cx, id, a0, a1),
		ClassId::AerialView => AerialView::left_button_up(cx, id, a0, a1),
		ClassId::AudioPreferences => AudioPreferences::left_button_up(cx, id, a0, a1),
		ClassId::CampaignScreen => CampaignScreen::left_button_up(cx, id, a0, a1),
		ClassId::ChoiceGrid => ChoiceGrid::left_button_up(cx, id, a0, a1),
		ClassId::CityForm => CityForm::left_button_up(cx, id, a0, a1),
		ClassId::Civilopedia => Civilopedia::left_button_up(cx, id, a0, a1),
		ClassId::Control
		| ClassId::Button
		| ClassId::CityProductionButton
		| ClassId::CommandButton => Control::left_button_up(cx, id, a0, a1),
		ClassId::Credits => Credits::left_button_up(cx, id, a0, a1),
		ClassId::Demographics => Demographics::left_button_up(cx, id, a0, a1),
		ClassId::DiplomacyForm => DiplomacyForm::left_button_up(cx, id, a0, a1),
		ClassId::EspionageState => EspionageState::left_button_up(cx, id, a0, a1),
		ClassId::GamespyStaging => GamespyStaging::left_button_up(cx, id, a0, a1),
		ClassId::Governor => Governor::left_button_up(cx, id, a0, a1),
		ClassId::HallOfFame => HallOfFame::left_button_up(cx, id, a0, a1),
		ClassId::ListBox => ListBox::left_button_up(cx, id, a0, a1),
		ClassId::DropList => DropList::left_button_up(cx, id, a0, a1),
		ClassId::PopupChoices => PopupChoices::left_button_up(cx, id, a0, a1),
		ClassId::TaggedListBox | ClassId::CityList | ClassId::ProductionList => {
			TaggedListBox::left_button_up(cx, id, a0, a1)
		}
		ClassId::ImprovementsList => ImprovementsList::left_button_up(cx, id, a0, a1),
		ClassId::MainGui => MainGui::left_button_up(cx, id, a0, a1),
		ClassId::MainScreen => MainScreen::left_button_up(cx, id, a0, a1),
		ClassId::MpFilters => MpFilters::left_button_up(cx, id, a0, a1),
		ClassId::MpLobby => MpLobby::left_button_up(cx, id, a0, a1),
		ClassId::MpSession => MpSession::left_button_up(cx, id, a0, a1),
		ClassId::PalaceView => PalaceView::left_button_up(cx, id, a0, a1),
		ClassId::PickerField => PickerField::left_button_up(cx, id, a0, a1),
		ClassId::PlayerSetup => PlayerSetup::left_button_up(cx, id, a0, a1),
		ClassId::Popup => Popup::left_button_up(cx, id, a0, a1),
		ClassId::GamePopup
		| ClassId::GameMenu
		| ClassId::HistoryBook
		| ClassId::MpWaitingPopup
		| ClassId::NoticePopup
		| ClassId::TutorialPopup => GamePopup::left_button_up(cx, id, a0, a1),
		ClassId::PickerPopup => PickerPopup::left_button_up(cx, id, a0, a1),
		ClassId::ReplayScreen => ReplayScreen::left_button_up(cx, id, a0, a1),
		ClassId::ScrollBar => ScrollBar::left_button_up(cx, id, a0, a1),
		ClassId::UnusedForm => UnusedForm::left_button_up(cx, id, a0, a1),
		ClassId::VictoryStatus => VictoryStatus::left_button_up(cx, id, a0, a1),
		ClassId::WonderSplash => WonderSplash::left_button_up(cx, id, a0, a1),
		ClassId::WondersScreen => WondersScreen::left_button_up(cx, id, a0, a1),
		ClassId::WorldSetup => WorldSetup::left_button_up(cx, id, a0, a1),
	}
}

/// `uint32_t left_button_down(int32_t, int32_t)` (slot 0x78).
pub fn left_button_down(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) -> u32 {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::Form
		| ClassId::Advisor
		| ClassId::CultureAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::ScienceAdvisor
		| ClassId::TechTree
		| ClassId::TradeAdvisor
		| ClassId::AdvisorsForm
		| ClassId::CampaignScreen
		| ClassId::CityForm
		| ClassId::Civilopedia
		| ClassId::DebugWindow
		| ClassId::Demographics
		| ClassId::DiplomacyForm
		| ClassId::EraSplash
		| ClassId::EspionageState
		| ClassId::FileWindow
		| ClassId::GamespyConnecting
		| ClassId::GamespyStaging
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::MpFilters
		| ClassId::MpJoining
		| ClassId::MpLobby
		| ClassId::MpSession
		| ClassId::MpWaiting
		| ClassId::PalaceView
		| ClassId::PickerField
		| ClassId::PlayerSetup
		| ClassId::ProgressWindow
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::TextFieldGroup
		| ClassId::UnusedForm
		| ClassId::VictoryStatus
		| ClassId::WonderSplash
		| ClassId::WondersScreen
		| ClassId::WorldSetup => Window::left_button_down(cx, id, a0, a1),
		ClassId::DomesticAdvisor => DomesticAdvisor::left_button_down(cx, id, a0, a1),
		ClassId::AerialView => AerialView::left_button_down(cx, id, a0, a1),
		ClassId::AudioPreferences => AudioPreferences::left_button_down(cx, id, a0, a1),
		ClassId::CheckBox => CheckBox::left_button_down(cx, id, a0, a1),
		ClassId::ChoiceGrid => ChoiceGrid::left_button_down(cx, id, a0, a1),
		ClassId::ContextMenu | ClassId::RightClickMenu => {
			ContextMenu::left_button_down(cx, id, a0, a1)
		}
		ClassId::Control
		| ClassId::Button
		| ClassId::CityProductionButton
		| ClassId::CommandButton => Control::left_button_down(cx, id, a0, a1),
		ClassId::Credits => Credits::left_button_down(cx, id, a0, a1),
		ClassId::ListBox => ListBox::left_button_down(cx, id, a0, a1),
		ClassId::DropList => DropList::left_button_down(cx, id, a0, a1),
		ClassId::PopupChoices => PopupChoices::left_button_down(cx, id, a0, a1),
		ClassId::TaggedListBox
		| ClassId::CityList
		| ClassId::ImprovementsList
		| ClassId::ProductionList => TaggedListBox::left_button_down(cx, id, a0, a1),
		ClassId::MainGui => MainGui::left_button_down(cx, id, a0, a1),
		ClassId::MainScreen => MainScreen::left_button_down(cx, id, a0, a1),
		ClassId::Popup
		| ClassId::GamePopup
		| ClassId::GameMenu
		| ClassId::HistoryBook
		| ClassId::MpWaitingPopup
		| ClassId::NoticePopup
		| ClassId::TutorialPopup
		| ClassId::PickerPopup => Popup::left_button_down(cx, id, a0, a1),
		ClassId::RadioList => RadioList::left_button_down(cx, id, a0, a1),
		ClassId::RankView => RankView::left_button_down(cx, id, a0, a1),
		ClassId::RemasterSettingsDialog => RemasterSettingsDialog::left_button_down(cx, id, a0, a1),
		ClassId::ScrollBar => ScrollBar::left_button_down(cx, id, a0, a1),
		ClassId::Spaceship => Spaceship::left_button_down(cx, id, a0, a1),
		ClassId::TextField => TextField::left_button_down(cx, id, a0, a1),
		ClassId::TileInfo => TileInfo::left_button_down(cx, id, a0, a1),
		ClassId::VictoryScreen => VictoryScreen::left_button_down(cx, id, a0, a1),
	}
}

/// `uint32_t left_double_click(int32_t, int32_t)` (slot 0x98).
pub fn left_double_click(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) -> u32 {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::Form
		| ClassId::Advisor
		| ClassId::DomesticAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::ScienceAdvisor
		| ClassId::TechTree
		| ClassId::AdvisorsForm
		| ClassId::AerialView
		| ClassId::AudioPreferences
		| ClassId::CampaignScreen
		| ClassId::CityForm
		| ClassId::Civilopedia
		| ClassId::ContextMenu
		| ClassId::RightClickMenu
		| ClassId::Control
		| ClassId::Button
		| ClassId::CityProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::DebugWindow
		| ClassId::Demographics
		| ClassId::DiplomacyForm
		| ClassId::EraSplash
		| ClassId::EspionageState
		| ClassId::FileWindow
		| ClassId::GamespyConnecting
		| ClassId::GamespyStaging
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::MainGui
		| ClassId::MpFilters
		| ClassId::MpJoining
		| ClassId::MpSession
		| ClassId::MpWaiting
		| ClassId::PalaceView
		| ClassId::PickerField
		| ClassId::PlayerSetup
		| ClassId::Popup
		| ClassId::GamePopup
		| ClassId::GameMenu
		| ClassId::HistoryBook
		| ClassId::MpWaitingPopup
		| ClassId::NoticePopup
		| ClassId::TutorialPopup
		| ClassId::PickerPopup
		| ClassId::ProgressWindow
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::Spaceship
		| ClassId::TextField
		| ClassId::TextFieldGroup
		| ClassId::TileInfo
		| ClassId::UnusedForm
		| ClassId::VictoryScreen
		| ClassId::VictoryStatus
		| ClassId::WonderSplash
		| ClassId::WondersScreen
		| ClassId::WorldSetup => Window::left_double_click(cx, id, a0, a1),
		ClassId::CultureAdvisor => CultureAdvisor::left_double_click(cx, id, a0, a1),
		ClassId::ForeignAdvisor => ForeignAdvisor::left_double_click(cx, id, a0, a1),
		ClassId::TradeAdvisor => TradeAdvisor::left_double_click(cx, id, a0, a1),
		ClassId::CheckBox => CheckBox::left_double_click(cx, id, a0, a1),
		ClassId::ChoiceGrid => ChoiceGrid::left_double_click(cx, id, a0, a1),
		ClassId::ListBox => ListBox::left_double_click(cx, id, a0, a1),
		ClassId::DropList => DropList::left_double_click(cx, id, a0, a1),
		ClassId::PopupChoices => PopupChoices::left_double_click(cx, id, a0, a1),
		ClassId::TaggedListBox
		| ClassId::CityList
		| ClassId::ImprovementsList
		| ClassId::ProductionList => TaggedListBox::left_double_click(cx, id, a0, a1),
		ClassId::MainScreen => MainScreen::left_double_click(cx, id, a0, a1),
		ClassId::MpLobby => MpLobby::left_double_click(cx, id, a0, a1),
		ClassId::RadioList => RadioList::left_double_click(cx, id, a0, a1),
	}
}

/// `uint32_t scroll_tracked(int32_t, int32_t)` (slot 0xe4).
pub fn scroll_tracked(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) -> u32 {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::Form
		| ClassId::Advisor
		| ClassId::ScienceAdvisor
		| ClassId::TechTree
		| ClassId::AdvisorsForm
		| ClassId::AerialView
		| ClassId::CampaignScreen
		| ClassId::CheckBox
		| ClassId::ChoiceGrid
		| ClassId::ContextMenu
		| ClassId::RightClickMenu
		| ClassId::Control
		| ClassId::Button
		| ClassId::CityProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::DebugWindow
		| ClassId::Demographics
		| ClassId::DiplomacyForm
		| ClassId::EraSplash
		| ClassId::GamespyConnecting
		| ClassId::Governor
		| ClassId::MainGui
		| ClassId::MainScreen
		| ClassId::MpFilters
		| ClassId::MpJoining
		| ClassId::MpWaiting
		| ClassId::PalaceView
		| ClassId::PickerField
		| ClassId::PlayerSetup
		| ClassId::Popup
		| ClassId::GamePopup
		| ClassId::GameMenu
		| ClassId::HistoryBook
		| ClassId::MpWaitingPopup
		| ClassId::NoticePopup
		| ClassId::TutorialPopup
		| ClassId::PickerPopup
		| ClassId::ProgressWindow
		| ClassId::RadioList
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::Spaceship
		| ClassId::TextFieldGroup
		| ClassId::TileInfo
		| ClassId::UnusedForm
		| ClassId::VictoryScreen
		| ClassId::WonderSplash
		| ClassId::WorldSetup => Window::scroll_tracked(cx, id, a0, a1),
		ClassId::CultureAdvisor => CultureAdvisor::scroll_tracked(cx, id, a0, a1),
		ClassId::DomesticAdvisor => DomesticAdvisor::scroll_tracked(cx, id, a0, a1),
		ClassId::ForeignAdvisor => ForeignAdvisor::scroll_tracked(cx, id, a0, a1),
		ClassId::MilitaryAdvisor => MilitaryAdvisor::scroll_tracked(cx, id, a0, a1),
		ClassId::TradeAdvisor => TradeAdvisor::scroll_tracked(cx, id, a0, a1),
		ClassId::AudioPreferences => AudioPreferences::scroll_tracked(cx, id, a0, a1),
		ClassId::CityForm => CityForm::scroll_tracked(cx, id, a0, a1),
		ClassId::Civilopedia => Civilopedia::scroll_tracked(cx, id, a0, a1),
		ClassId::EspionageState => EspionageState::scroll_tracked(cx, id, a0, a1),
		ClassId::FileWindow => FileWindow::scroll_tracked(cx, id, a0, a1),
		ClassId::GamespyStaging => GamespyStaging::scroll_tracked(cx, id, a0, a1),
		ClassId::HallOfFame => HallOfFame::scroll_tracked(cx, id, a0, a1),
		ClassId::ListBox => ListBox::scroll_tracked(cx, id, a0, a1),
		ClassId::DropList => DropList::scroll_tracked(cx, id, a0, a1),
		ClassId::PopupChoices => PopupChoices::scroll_tracked(cx, id, a0, a1),
		ClassId::TaggedListBox
		| ClassId::CityList
		| ClassId::ImprovementsList
		| ClassId::ProductionList => TaggedListBox::scroll_tracked(cx, id, a0, a1),
		ClassId::MpLobby => MpLobby::scroll_tracked(cx, id, a0, a1),
		ClassId::MpSession => MpSession::scroll_tracked(cx, id, a0, a1),
		ClassId::TextField => TextField::scroll_tracked(cx, id, a0, a1),
		ClassId::VictoryStatus => VictoryStatus::scroll_tracked(cx, id, a0, a1),
		ClassId::WondersScreen => WondersScreen::scroll_tracked(cx, id, a0, a1),
	}
}

/// `uint32_t scroll_moved(int32_t, int32_t)` (slot 0xe8).
pub fn scroll_moved(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) -> u32 {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::Form
		| ClassId::Advisor
		| ClassId::ScienceAdvisor
		| ClassId::TechTree
		| ClassId::AdvisorsForm
		| ClassId::AerialView
		| ClassId::CampaignScreen
		| ClassId::CheckBox
		| ClassId::ChoiceGrid
		| ClassId::ContextMenu
		| ClassId::RightClickMenu
		| ClassId::Control
		| ClassId::Button
		| ClassId::CityProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::DebugWindow
		| ClassId::Demographics
		| ClassId::DiplomacyForm
		| ClassId::EraSplash
		| ClassId::GamespyConnecting
		| ClassId::Governor
		| ClassId::MainGui
		| ClassId::MainScreen
		| ClassId::MpFilters
		| ClassId::MpJoining
		| ClassId::MpWaiting
		| ClassId::PalaceView
		| ClassId::PickerField
		| ClassId::PlayerSetup
		| ClassId::Popup
		| ClassId::GamePopup
		| ClassId::GameMenu
		| ClassId::HistoryBook
		| ClassId::MpWaitingPopup
		| ClassId::NoticePopup
		| ClassId::TutorialPopup
		| ClassId::PickerPopup
		| ClassId::ProgressWindow
		| ClassId::RadioList
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::Spaceship
		| ClassId::TextFieldGroup
		| ClassId::TileInfo
		| ClassId::UnusedForm
		| ClassId::VictoryScreen
		| ClassId::WonderSplash
		| ClassId::WorldSetup => Window::scroll_moved(cx, id, a0, a1),
		ClassId::CultureAdvisor => CultureAdvisor::scroll_moved(cx, id, a0, a1),
		ClassId::DomesticAdvisor => DomesticAdvisor::scroll_moved(cx, id, a0, a1),
		ClassId::ForeignAdvisor => ForeignAdvisor::scroll_moved(cx, id, a0, a1),
		ClassId::MilitaryAdvisor => MilitaryAdvisor::scroll_moved(cx, id, a0, a1),
		ClassId::TradeAdvisor => TradeAdvisor::scroll_moved(cx, id, a0, a1),
		ClassId::AudioPreferences => AudioPreferences::scroll_moved(cx, id, a0, a1),
		ClassId::CityForm => CityForm::scroll_moved(cx, id, a0, a1),
		ClassId::Civilopedia => Civilopedia::scroll_moved(cx, id, a0, a1),
		ClassId::EspionageState => EspionageState::scroll_moved(cx, id, a0, a1),
		ClassId::FileWindow => FileWindow::scroll_moved(cx, id, a0, a1),
		ClassId::GamespyStaging => GamespyStaging::scroll_moved(cx, id, a0, a1),
		ClassId::HallOfFame => HallOfFame::scroll_moved(cx, id, a0, a1),
		ClassId::ListBox => ListBox::scroll_moved(cx, id, a0, a1),
		ClassId::DropList => DropList::scroll_moved(cx, id, a0, a1),
		ClassId::PopupChoices => PopupChoices::scroll_moved(cx, id, a0, a1),
		ClassId::TaggedListBox
		| ClassId::CityList
		| ClassId::ImprovementsList
		| ClassId::ProductionList => TaggedListBox::scroll_moved(cx, id, a0, a1),
		ClassId::MpLobby => MpLobby::scroll_moved(cx, id, a0, a1),
		ClassId::MpSession => MpSession::scroll_moved(cx, id, a0, a1),
		ClassId::TextField => TextField::scroll_moved(cx, id, a0, a1),
		ClassId::VictoryStatus => VictoryStatus::scroll_moved(cx, id, a0, a1),
		ClassId::WondersScreen => WondersScreen::scroll_moved(cx, id, a0, a1),
	}
}

/// `void list_selection_notice(int32_t, uint32_t)`.
pub fn list_selection_notice(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: u32) {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::Form
		| ClassId::Advisor
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::ScienceAdvisor
		| ClassId::TechTree
		| ClassId::TradeAdvisor
		| ClassId::AdvisorsForm
		| ClassId::AerialView
		| ClassId::AudioPreferences
		| ClassId::CampaignScreen
		| ClassId::CheckBox
		| ClassId::ChoiceGrid
		| ClassId::CityForm
		| ClassId::Civilopedia
		| ClassId::ContextMenu
		| ClassId::RightClickMenu
		| ClassId::Control
		| ClassId::Button
		| ClassId::CityProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::DebugWindow
		| ClassId::Demographics
		| ClassId::DiplomacyForm
		| ClassId::EraSplash
		| ClassId::EspionageState
		| ClassId::FileWindow
		| ClassId::GamespyConnecting
		| ClassId::GamespyStaging
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::DropList
		| ClassId::TaggedListBox
		| ClassId::CityList
		| ClassId::ImprovementsList
		| ClassId::ProductionList
		| ClassId::MainGui
		| ClassId::MainScreen
		| ClassId::MpFilters
		| ClassId::MpJoining
		| ClassId::MpLobby
		| ClassId::MpSession
		| ClassId::MpWaiting
		| ClassId::PalaceView
		| ClassId::PickerField
		| ClassId::PlayerSetup
		| ClassId::Popup
		| ClassId::GamePopup
		| ClassId::GameMenu
		| ClassId::HistoryBook
		| ClassId::MpWaitingPopup
		| ClassId::NoticePopup
		| ClassId::TutorialPopup
		| ClassId::PickerPopup
		| ClassId::ProgressWindow
		| ClassId::RadioList
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::Spaceship
		| ClassId::TextField
		| ClassId::TextFieldGroup
		| ClassId::TileInfo
		| ClassId::UnusedForm
		| ClassId::VictoryScreen
		| ClassId::VictoryStatus
		| ClassId::WonderSplash
		| ClassId::WondersScreen
		| ClassId::WorldSetup => Window::list_selection_notice(cx, id, a0, a1),
		ClassId::PopupChoices => PopupChoices::list_selection_notice(cx, id, a0, a1),
	}
}

/// `void list_selection(int32_t)`.
pub fn list_selection(cx: &mut UiCx<'_>, id: WindowId, a0: i32) {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::Form
		| ClassId::Advisor
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::ScienceAdvisor
		| ClassId::TechTree
		| ClassId::TradeAdvisor
		| ClassId::AdvisorsForm
		| ClassId::AerialView
		| ClassId::AudioPreferences
		| ClassId::CampaignScreen
		| ClassId::CheckBox
		| ClassId::ChoiceGrid
		| ClassId::CityForm
		| ClassId::Civilopedia
		| ClassId::ContextMenu
		| ClassId::RightClickMenu
		| ClassId::Control
		| ClassId::Button
		| ClassId::CityProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::DebugWindow
		| ClassId::Demographics
		| ClassId::DiplomacyForm
		| ClassId::EraSplash
		| ClassId::EspionageState
		| ClassId::GamespyConnecting
		| ClassId::GamespyStaging
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::DropList
		| ClassId::TaggedListBox
		| ClassId::CityList
		| ClassId::ImprovementsList
		| ClassId::ProductionList
		| ClassId::MainGui
		| ClassId::MainScreen
		| ClassId::MpFilters
		| ClassId::MpJoining
		| ClassId::MpLobby
		| ClassId::MpSession
		| ClassId::MpWaiting
		| ClassId::PalaceView
		| ClassId::PickerField
		| ClassId::PlayerSetup
		| ClassId::Popup
		| ClassId::GamePopup
		| ClassId::GameMenu
		| ClassId::HistoryBook
		| ClassId::MpWaitingPopup
		| ClassId::NoticePopup
		| ClassId::TutorialPopup
		| ClassId::PickerPopup
		| ClassId::ProgressWindow
		| ClassId::RadioList
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScrollBar
		| ClassId::Spaceship
		| ClassId::TextField
		| ClassId::TextFieldGroup
		| ClassId::TileInfo
		| ClassId::UnusedForm
		| ClassId::VictoryScreen
		| ClassId::VictoryStatus
		| ClassId::WonderSplash
		| ClassId::WondersScreen
		| ClassId::WorldSetup => Window::list_selection(cx, id, a0),
		ClassId::FileWindow => FileWindow::list_selection(cx, id, a0),
		ClassId::PopupChoices => PopupChoices::list_selection(cx, id, a0),
		ClassId::ScenarioScreen => ScenarioScreen::list_selection(cx, id, a0),
	}
}

/// `void list_row_notice(int32_t, uint32_t)`.
pub fn list_row_notice(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: u32) {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::Form
		| ClassId::Advisor
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::ScienceAdvisor
		| ClassId::TechTree
		| ClassId::TradeAdvisor
		| ClassId::AdvisorsForm
		| ClassId::AerialView
		| ClassId::AudioPreferences
		| ClassId::CampaignScreen
		| ClassId::CheckBox
		| ClassId::ChoiceGrid
		| ClassId::CityForm
		| ClassId::Civilopedia
		| ClassId::ContextMenu
		| ClassId::RightClickMenu
		| ClassId::Control
		| ClassId::Button
		| ClassId::CityProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::DebugWindow
		| ClassId::Demographics
		| ClassId::DiplomacyForm
		| ClassId::EraSplash
		| ClassId::EspionageState
		| ClassId::FileWindow
		| ClassId::GamespyConnecting
		| ClassId::GamespyStaging
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::DropList
		| ClassId::TaggedListBox
		| ClassId::CityList
		| ClassId::ImprovementsList
		| ClassId::ProductionList
		| ClassId::MainGui
		| ClassId::MainScreen
		| ClassId::MpFilters
		| ClassId::MpJoining
		| ClassId::MpLobby
		| ClassId::MpSession
		| ClassId::MpWaiting
		| ClassId::PalaceView
		| ClassId::PickerField
		| ClassId::PlayerSetup
		| ClassId::Popup
		| ClassId::GamePopup
		| ClassId::GameMenu
		| ClassId::HistoryBook
		| ClassId::MpWaitingPopup
		| ClassId::NoticePopup
		| ClassId::TutorialPopup
		| ClassId::PickerPopup
		| ClassId::ProgressWindow
		| ClassId::RadioList
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::Spaceship
		| ClassId::TextField
		| ClassId::TextFieldGroup
		| ClassId::TileInfo
		| ClassId::UnusedForm
		| ClassId::VictoryScreen
		| ClassId::VictoryStatus
		| ClassId::WonderSplash
		| ClassId::WondersScreen
		| ClassId::WorldSetup => Window::list_row_notice(cx, id, a0, a1),
		ClassId::PopupChoices => PopupChoices::list_row_notice(cx, id, a0, a1),
	}
}

/// `void list_row_chosen(int32_t)`.
pub fn list_row_chosen(cx: &mut UiCx<'_>, id: WindowId, a0: i32) {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::Form
		| ClassId::Advisor
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::ScienceAdvisor
		| ClassId::TechTree
		| ClassId::TradeAdvisor
		| ClassId::AdvisorsForm
		| ClassId::AerialView
		| ClassId::AudioPreferences
		| ClassId::CheckBox
		| ClassId::ChoiceGrid
		| ClassId::CityForm
		| ClassId::Civilopedia
		| ClassId::ContextMenu
		| ClassId::RightClickMenu
		| ClassId::Control
		| ClassId::Button
		| ClassId::CityProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::DebugWindow
		| ClassId::Demographics
		| ClassId::DiplomacyForm
		| ClassId::EraSplash
		| ClassId::EspionageState
		| ClassId::GamespyConnecting
		| ClassId::GamespyStaging
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::DropList
		| ClassId::TaggedListBox
		| ClassId::CityList
		| ClassId::ImprovementsList
		| ClassId::ProductionList
		| ClassId::MainGui
		| ClassId::MainScreen
		| ClassId::MpFilters
		| ClassId::MpJoining
		| ClassId::MpLobby
		| ClassId::MpSession
		| ClassId::MpWaiting
		| ClassId::PalaceView
		| ClassId::PickerField
		| ClassId::PlayerSetup
		| ClassId::Popup
		| ClassId::GamePopup
		| ClassId::GameMenu
		| ClassId::HistoryBook
		| ClassId::MpWaitingPopup
		| ClassId::NoticePopup
		| ClassId::TutorialPopup
		| ClassId::PickerPopup
		| ClassId::ProgressWindow
		| ClassId::RadioList
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScrollBar
		| ClassId::Spaceship
		| ClassId::TextField
		| ClassId::TextFieldGroup
		| ClassId::TileInfo
		| ClassId::UnusedForm
		| ClassId::VictoryScreen
		| ClassId::VictoryStatus
		| ClassId::WonderSplash
		| ClassId::WondersScreen
		| ClassId::WorldSetup => Window::list_row_chosen(cx, id, a0),
		ClassId::CampaignScreen => CampaignScreen::list_row_chosen(cx, id, a0),
		ClassId::FileWindow => FileWindow::list_row_chosen(cx, id, a0),
		ClassId::PopupChoices => PopupChoices::list_row_chosen(cx, id, a0),
		ClassId::ScenarioScreen => ScenarioScreen::list_row_chosen(cx, id, a0),
	}
}

/// `void adjust_resize(int32_t*, int32_t*, uint32_t*)`.
pub fn adjust_resize(cx: &mut UiCx<'_>, id: WindowId, a0: &mut i32, a1: &mut i32, a2: &mut u32) {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::Form
		| ClassId::Advisor
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::ScienceAdvisor
		| ClassId::TechTree
		| ClassId::TradeAdvisor
		| ClassId::AdvisorsForm
		| ClassId::AerialView
		| ClassId::AudioPreferences
		| ClassId::CampaignScreen
		| ClassId::CheckBox
		| ClassId::ChoiceGrid
		| ClassId::CityForm
		| ClassId::Civilopedia
		| ClassId::ContextMenu
		| ClassId::RightClickMenu
		| ClassId::Control
		| ClassId::Button
		| ClassId::CityProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::DebugWindow
		| ClassId::Demographics
		| ClassId::DiplomacyForm
		| ClassId::EraSplash
		| ClassId::EspionageState
		| ClassId::FileWindow
		| ClassId::GamespyConnecting
		| ClassId::GamespyStaging
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::DropList
		| ClassId::TaggedListBox
		| ClassId::CityList
		| ClassId::ImprovementsList
		| ClassId::ProductionList
		| ClassId::MainGui
		| ClassId::MainScreen
		| ClassId::MpFilters
		| ClassId::MpJoining
		| ClassId::MpLobby
		| ClassId::MpSession
		| ClassId::MpWaiting
		| ClassId::PalaceView
		| ClassId::PickerField
		| ClassId::PlayerSetup
		| ClassId::Popup
		| ClassId::GamePopup
		| ClassId::GameMenu
		| ClassId::HistoryBook
		| ClassId::MpWaitingPopup
		| ClassId::NoticePopup
		| ClassId::TutorialPopup
		| ClassId::PickerPopup
		| ClassId::ProgressWindow
		| ClassId::RadioList
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::Spaceship
		| ClassId::TextField
		| ClassId::TextFieldGroup
		| ClassId::TileInfo
		| ClassId::UnusedForm
		| ClassId::VictoryScreen
		| ClassId::VictoryStatus
		| ClassId::WonderSplash
		| ClassId::WondersScreen
		| ClassId::WorldSetup => Window::adjust_resize(cx, id, a0, a1, a2),
		ClassId::PopupChoices => PopupChoices::adjust_resize(cx, id, a0, a1, a2),
	}
}

/// `void resized(uint32_t, uint32_t)`.
pub fn resized(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: u32) {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::Form
		| ClassId::Advisor
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::ScienceAdvisor
		| ClassId::TechTree
		| ClassId::TradeAdvisor
		| ClassId::AdvisorsForm
		| ClassId::AerialView
		| ClassId::AudioPreferences
		| ClassId::CampaignScreen
		| ClassId::CheckBox
		| ClassId::ChoiceGrid
		| ClassId::CityForm
		| ClassId::Civilopedia
		| ClassId::ContextMenu
		| ClassId::RightClickMenu
		| ClassId::Control
		| ClassId::Button
		| ClassId::CityProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::DebugWindow
		| ClassId::Demographics
		| ClassId::DiplomacyForm
		| ClassId::EraSplash
		| ClassId::EspionageState
		| ClassId::FileWindow
		| ClassId::GamespyConnecting
		| ClassId::GamespyStaging
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::DropList
		| ClassId::TaggedListBox
		| ClassId::CityList
		| ClassId::ImprovementsList
		| ClassId::ProductionList
		| ClassId::MainGui
		| ClassId::MainScreen
		| ClassId::MpFilters
		| ClassId::MpJoining
		| ClassId::MpLobby
		| ClassId::MpSession
		| ClassId::MpWaiting
		| ClassId::PalaceView
		| ClassId::PickerField
		| ClassId::PlayerSetup
		| ClassId::Popup
		| ClassId::GamePopup
		| ClassId::GameMenu
		| ClassId::HistoryBook
		| ClassId::MpWaitingPopup
		| ClassId::NoticePopup
		| ClassId::TutorialPopup
		| ClassId::PickerPopup
		| ClassId::ProgressWindow
		| ClassId::RadioList
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::Spaceship
		| ClassId::TextField
		| ClassId::TextFieldGroup
		| ClassId::TileInfo
		| ClassId::UnusedForm
		| ClassId::VictoryScreen
		| ClassId::VictoryStatus
		| ClassId::WonderSplash
		| ClassId::WondersScreen
		| ClassId::WorldSetup => Window::resized(cx, id, a0, a1),
		ClassId::PopupChoices => PopupChoices::resized(cx, id, a0, a1),
		ClassId::ScrollBar => ScrollBar::resized(cx, id, a0, a1),
	}
}

/// `bool has_drawing_surface()`.
pub fn has_drawing_surface(cx: &mut UiCx<'_>, id: WindowId) -> bool {
	match cx.ui.windows.class(id) {
		ClassId::Window => Window::has_drawing_surface(cx, id),
		ClassId::Form
		| ClassId::Advisor
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::ScienceAdvisor
		| ClassId::TechTree
		| ClassId::TradeAdvisor
		| ClassId::AdvisorsForm
		| ClassId::AerialView
		| ClassId::AudioPreferences
		| ClassId::CampaignScreen
		| ClassId::CheckBox
		| ClassId::ChoiceGrid
		| ClassId::CityForm
		| ClassId::Civilopedia
		| ClassId::ContextMenu
		| ClassId::RightClickMenu
		| ClassId::Control
		| ClassId::Button
		| ClassId::CityProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::DebugWindow
		| ClassId::Demographics
		| ClassId::DiplomacyForm
		| ClassId::EraSplash
		| ClassId::EspionageState
		| ClassId::FileWindow
		| ClassId::GamespyConnecting
		| ClassId::GamespyStaging
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::DropList
		| ClassId::TaggedListBox
		| ClassId::CityList
		| ClassId::ImprovementsList
		| ClassId::ProductionList
		| ClassId::MainGui
		| ClassId::MainScreen
		| ClassId::MpFilters
		| ClassId::MpJoining
		| ClassId::MpLobby
		| ClassId::MpSession
		| ClassId::MpWaiting
		| ClassId::PalaceView
		| ClassId::PickerField
		| ClassId::PlayerSetup
		| ClassId::Popup
		| ClassId::GamePopup
		| ClassId::GameMenu
		| ClassId::HistoryBook
		| ClassId::MpWaitingPopup
		| ClassId::NoticePopup
		| ClassId::TutorialPopup
		| ClassId::PickerPopup
		| ClassId::ProgressWindow
		| ClassId::RadioList
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::Spaceship
		| ClassId::TextField
		| ClassId::TextFieldGroup
		| ClassId::TileInfo
		| ClassId::UnusedForm
		| ClassId::VictoryScreen
		| ClassId::VictoryStatus
		| ClassId::WonderSplash
		| ClassId::WondersScreen
		| ClassId::WorldSetup => Form::has_drawing_surface(cx, id),
		ClassId::PopupChoices => PopupChoices::has_drawing_surface(cx, id),
	}
}

/// `void draw_frame()`.
pub fn draw_frame(cx: &mut UiCx<'_>, id: WindowId) {
	match cx.ui.windows.class(id) {
		ClassId::Window => Window::draw_frame(cx, id),
		ClassId::Form
		| ClassId::Advisor
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::ScienceAdvisor
		| ClassId::TechTree
		| ClassId::TradeAdvisor
		| ClassId::AdvisorsForm
		| ClassId::AerialView
		| ClassId::AudioPreferences
		| ClassId::CampaignScreen
		| ClassId::CheckBox
		| ClassId::ChoiceGrid
		| ClassId::CityForm
		| ClassId::Civilopedia
		| ClassId::ContextMenu
		| ClassId::RightClickMenu
		| ClassId::Control
		| ClassId::Button
		| ClassId::CityProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::DebugWindow
		| ClassId::Demographics
		| ClassId::DiplomacyForm
		| ClassId::EraSplash
		| ClassId::EspionageState
		| ClassId::FileWindow
		| ClassId::GamespyConnecting
		| ClassId::GamespyStaging
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::DropList
		| ClassId::TaggedListBox
		| ClassId::CityList
		| ClassId::ImprovementsList
		| ClassId::ProductionList
		| ClassId::MainGui
		| ClassId::MainScreen
		| ClassId::MpFilters
		| ClassId::MpJoining
		| ClassId::MpLobby
		| ClassId::MpSession
		| ClassId::MpWaiting
		| ClassId::PalaceView
		| ClassId::PickerField
		| ClassId::PlayerSetup
		| ClassId::Popup
		| ClassId::GamePopup
		| ClassId::GameMenu
		| ClassId::HistoryBook
		| ClassId::MpWaitingPopup
		| ClassId::NoticePopup
		| ClassId::TutorialPopup
		| ClassId::PickerPopup
		| ClassId::ProgressWindow
		| ClassId::RadioList
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::Spaceship
		| ClassId::TextField
		| ClassId::TextFieldGroup
		| ClassId::TileInfo
		| ClassId::UnusedForm
		| ClassId::VictoryScreen
		| ClassId::VictoryStatus
		| ClassId::WonderSplash
		| ClassId::WondersScreen
		| ClassId::WorldSetup => Form::draw_frame(cx, id),
		ClassId::PopupChoices => PopupChoices::draw_frame(cx, id),
	}
}

/// `void draw_frame_surfaces(int32_t)`.
pub fn draw_frame_surfaces(cx: &mut UiCx<'_>, id: WindowId, a0: i32) {
	match cx.ui.windows.class(id) {
		ClassId::Window => Window::draw_frame_surfaces(cx, id, a0),
		ClassId::Form
		| ClassId::Advisor
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::ScienceAdvisor
		| ClassId::TechTree
		| ClassId::TradeAdvisor
		| ClassId::AdvisorsForm
		| ClassId::AerialView
		| ClassId::AudioPreferences
		| ClassId::CampaignScreen
		| ClassId::CheckBox
		| ClassId::ChoiceGrid
		| ClassId::CityForm
		| ClassId::Civilopedia
		| ClassId::ContextMenu
		| ClassId::RightClickMenu
		| ClassId::Control
		| ClassId::Button
		| ClassId::CityProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::DebugWindow
		| ClassId::Demographics
		| ClassId::DiplomacyForm
		| ClassId::EraSplash
		| ClassId::EspionageState
		| ClassId::FileWindow
		| ClassId::GamespyConnecting
		| ClassId::GamespyStaging
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::DropList
		| ClassId::TaggedListBox
		| ClassId::CityList
		| ClassId::ImprovementsList
		| ClassId::ProductionList
		| ClassId::MainGui
		| ClassId::MainScreen
		| ClassId::MpFilters
		| ClassId::MpJoining
		| ClassId::MpLobby
		| ClassId::MpSession
		| ClassId::MpWaiting
		| ClassId::PalaceView
		| ClassId::PickerField
		| ClassId::PlayerSetup
		| ClassId::RadioList
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::Spaceship
		| ClassId::TextField
		| ClassId::TextFieldGroup
		| ClassId::TileInfo
		| ClassId::UnusedForm
		| ClassId::VictoryScreen
		| ClassId::VictoryStatus
		| ClassId::WonderSplash
		| ClassId::WondersScreen
		| ClassId::WorldSetup => Form::draw_frame_surfaces(cx, id, a0),
		ClassId::PopupChoices => PopupChoices::draw_frame_surfaces(cx, id, a0),
		ClassId::Popup
		| ClassId::GamePopup
		| ClassId::GameMenu
		| ClassId::HistoryBook
		| ClassId::MpWaitingPopup
		| ClassId::NoticePopup
		| ClassId::TutorialPopup
		| ClassId::PickerPopup => Popup::draw_frame_surfaces(cx, id, a0),
		ClassId::ProgressWindow => ProgressWindow::draw_frame_surfaces(cx, id, a0),
	}
}

/// `void present_frame_part(Surface*, int32_t)`.
pub fn present_frame_part(cx: &mut UiCx<'_>, id: WindowId, a0: SurfaceAt, a1: i32) {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::Form
		| ClassId::Advisor
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::ScienceAdvisor
		| ClassId::TechTree
		| ClassId::TradeAdvisor
		| ClassId::AdvisorsForm
		| ClassId::AerialView
		| ClassId::AudioPreferences
		| ClassId::CampaignScreen
		| ClassId::CheckBox
		| ClassId::ChoiceGrid
		| ClassId::CityForm
		| ClassId::Civilopedia
		| ClassId::ContextMenu
		| ClassId::RightClickMenu
		| ClassId::Control
		| ClassId::Button
		| ClassId::CityProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::DebugWindow
		| ClassId::Demographics
		| ClassId::DiplomacyForm
		| ClassId::EraSplash
		| ClassId::EspionageState
		| ClassId::FileWindow
		| ClassId::GamespyConnecting
		| ClassId::GamespyStaging
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::DropList
		| ClassId::TaggedListBox
		| ClassId::CityList
		| ClassId::ImprovementsList
		| ClassId::ProductionList
		| ClassId::MainGui
		| ClassId::MainScreen
		| ClassId::MpFilters
		| ClassId::MpJoining
		| ClassId::MpLobby
		| ClassId::MpSession
		| ClassId::MpWaiting
		| ClassId::PalaceView
		| ClassId::PickerField
		| ClassId::PlayerSetup
		| ClassId::Popup
		| ClassId::GamePopup
		| ClassId::GameMenu
		| ClassId::HistoryBook
		| ClassId::MpWaitingPopup
		| ClassId::NoticePopup
		| ClassId::TutorialPopup
		| ClassId::PickerPopup
		| ClassId::ProgressWindow
		| ClassId::RadioList
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::Spaceship
		| ClassId::TextField
		| ClassId::TextFieldGroup
		| ClassId::TileInfo
		| ClassId::UnusedForm
		| ClassId::VictoryScreen
		| ClassId::VictoryStatus
		| ClassId::WonderSplash
		| ClassId::WondersScreen
		| ClassId::WorldSetup => Window::present_frame_part(cx, id, a0, a1),
		ClassId::PopupChoices => PopupChoices::present_frame_part(cx, id, a0, a1),
	}
}

/// `void paint_surface(UiRect*)`.
pub fn paint_surface(cx: &mut UiCx<'_>, id: WindowId, a0: Option<&mut UiRect>) {
	match cx.ui.windows.class(id) {
		ClassId::Window => Window::paint_surface(cx, id, a0),
		ClassId::Form
		| ClassId::Advisor
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::ScienceAdvisor
		| ClassId::TechTree
		| ClassId::TradeAdvisor
		| ClassId::AdvisorsForm
		| ClassId::AerialView
		| ClassId::AudioPreferences
		| ClassId::CampaignScreen
		| ClassId::CheckBox
		| ClassId::ChoiceGrid
		| ClassId::CityForm
		| ClassId::Civilopedia
		| ClassId::ContextMenu
		| ClassId::RightClickMenu
		| ClassId::Control
		| ClassId::Button
		| ClassId::CityProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::DebugWindow
		| ClassId::Demographics
		| ClassId::DiplomacyForm
		| ClassId::EraSplash
		| ClassId::EspionageState
		| ClassId::FileWindow
		| ClassId::GamespyConnecting
		| ClassId::GamespyStaging
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::DropList
		| ClassId::TaggedListBox
		| ClassId::CityList
		| ClassId::ImprovementsList
		| ClassId::ProductionList
		| ClassId::MainGui
		| ClassId::MainScreen
		| ClassId::MpFilters
		| ClassId::MpJoining
		| ClassId::MpLobby
		| ClassId::MpSession
		| ClassId::MpWaiting
		| ClassId::PalaceView
		| ClassId::PickerField
		| ClassId::PlayerSetup
		| ClassId::Popup
		| ClassId::GamePopup
		| ClassId::GameMenu
		| ClassId::HistoryBook
		| ClassId::MpWaitingPopup
		| ClassId::NoticePopup
		| ClassId::TutorialPopup
		| ClassId::PickerPopup
		| ClassId::ProgressWindow
		| ClassId::RadioList
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::Spaceship
		| ClassId::TextField
		| ClassId::TextFieldGroup
		| ClassId::TileInfo
		| ClassId::UnusedForm
		| ClassId::VictoryScreen
		| ClassId::VictoryStatus
		| ClassId::WonderSplash
		| ClassId::WondersScreen
		| ClassId::WorldSetup => Form::paint_surface(cx, id, a0),
		ClassId::PopupChoices => PopupChoices::paint_surface(cx, id, a0),
	}
}

/// `void paint_frame(UiRect*, int32_t)`.
pub fn paint_frame(cx: &mut UiCx<'_>, id: WindowId, a0: Option<&mut UiRect>, a1: i32) {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::Form
		| ClassId::Advisor
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::ScienceAdvisor
		| ClassId::TechTree
		| ClassId::TradeAdvisor
		| ClassId::AdvisorsForm
		| ClassId::AerialView
		| ClassId::AudioPreferences
		| ClassId::CampaignScreen
		| ClassId::CheckBox
		| ClassId::ChoiceGrid
		| ClassId::CityForm
		| ClassId::Civilopedia
		| ClassId::ContextMenu
		| ClassId::RightClickMenu
		| ClassId::Control
		| ClassId::Button
		| ClassId::CityProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::DebugWindow
		| ClassId::Demographics
		| ClassId::DiplomacyForm
		| ClassId::EraSplash
		| ClassId::EspionageState
		| ClassId::FileWindow
		| ClassId::GamespyConnecting
		| ClassId::GamespyStaging
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::DropList
		| ClassId::TaggedListBox
		| ClassId::CityList
		| ClassId::ImprovementsList
		| ClassId::ProductionList
		| ClassId::MainGui
		| ClassId::MainScreen
		| ClassId::MpFilters
		| ClassId::MpJoining
		| ClassId::MpLobby
		| ClassId::MpSession
		| ClassId::MpWaiting
		| ClassId::PalaceView
		| ClassId::PickerField
		| ClassId::PlayerSetup
		| ClassId::Popup
		| ClassId::GamePopup
		| ClassId::GameMenu
		| ClassId::HistoryBook
		| ClassId::MpWaitingPopup
		| ClassId::NoticePopup
		| ClassId::TutorialPopup
		| ClassId::PickerPopup
		| ClassId::ProgressWindow
		| ClassId::RadioList
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::Spaceship
		| ClassId::TextField
		| ClassId::TextFieldGroup
		| ClassId::TileInfo
		| ClassId::UnusedForm
		| ClassId::VictoryScreen
		| ClassId::VictoryStatus
		| ClassId::WonderSplash
		| ClassId::WondersScreen
		| ClassId::WorldSetup => Window::paint_frame(cx, id, a0, a1),
		ClassId::PopupChoices => PopupChoices::paint_frame(cx, id, a0, a1),
	}
}

/// `uint32_t close()` (slot 0x8).
pub fn close(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::Form
		| ClassId::Advisor
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::ScienceAdvisor
		| ClassId::TechTree
		| ClassId::TradeAdvisor
		| ClassId::AerialView
		| ClassId::CampaignScreen
		| ClassId::CheckBox
		| ClassId::ChoiceGrid
		| ClassId::CityForm
		| ClassId::Civilopedia
		| ClassId::Credits
		| ClassId::DebugWindow
		| ClassId::Demographics
		| ClassId::DiplomacyForm
		| ClassId::EraSplash
		| ClassId::GamespyConnecting
		| ClassId::GamespyStaging
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::DropList
		| ClassId::TaggedListBox
		| ClassId::CityList
		| ClassId::ImprovementsList
		| ClassId::ProductionList
		| ClassId::MainGui
		| ClassId::MainScreen
		| ClassId::MpFilters
		| ClassId::MpJoining
		| ClassId::MpLobby
		| ClassId::MpSession
		| ClassId::MpWaiting
		| ClassId::PalaceView
		| ClassId::PickerField
		| ClassId::PlayerSetup
		| ClassId::Popup
		| ClassId::GamePopup
		| ClassId::GameMenu
		| ClassId::HistoryBook
		| ClassId::MpWaitingPopup
		| ClassId::NoticePopup
		| ClassId::TutorialPopup
		| ClassId::PickerPopup
		| ClassId::ProgressWindow
		| ClassId::RadioList
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::Spaceship
		| ClassId::TextField
		| ClassId::TextFieldGroup
		| ClassId::TileInfo
		| ClassId::UnusedForm
		| ClassId::VictoryScreen
		| ClassId::VictoryStatus
		| ClassId::WonderSplash
		| ClassId::WondersScreen
		| ClassId::WorldSetup => Window::close(cx, id),
		ClassId::AdvisorsForm => AdvisorsForm::close(cx, id),
		ClassId::AudioPreferences => AudioPreferences::close(cx, id),
		ClassId::ContextMenu | ClassId::RightClickMenu => ContextMenu::close(cx, id),
		ClassId::Control
		| ClassId::Button
		| ClassId::CityProductionButton
		| ClassId::CommandButton => Control::close(cx, id),
		ClassId::EspionageState => EspionageState::close(cx, id),
		ClassId::FileWindow => FileWindow::close(cx, id),
		ClassId::PopupChoices => PopupChoices::close(cx, id),
	}
}

/// `void closing()` (slot 0xf8).
pub fn closing(cx: &mut UiCx<'_>, id: WindowId) {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::Form
		| ClassId::Advisor
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::ScienceAdvisor
		| ClassId::TechTree
		| ClassId::TradeAdvisor
		| ClassId::AdvisorsForm
		| ClassId::AerialView
		| ClassId::AudioPreferences
		| ClassId::CampaignScreen
		| ClassId::CheckBox
		| ClassId::ChoiceGrid
		| ClassId::CityForm
		| ClassId::Civilopedia
		| ClassId::ContextMenu
		| ClassId::RightClickMenu
		| ClassId::Control
		| ClassId::Button
		| ClassId::CityProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::DebugWindow
		| ClassId::Demographics
		| ClassId::DiplomacyForm
		| ClassId::EraSplash
		| ClassId::EspionageState
		| ClassId::FileWindow
		| ClassId::GamespyConnecting
		| ClassId::GamespyStaging
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::DropList
		| ClassId::TaggedListBox
		| ClassId::CityList
		| ClassId::ImprovementsList
		| ClassId::ProductionList
		| ClassId::MainGui
		| ClassId::MainScreen
		| ClassId::MpFilters
		| ClassId::MpJoining
		| ClassId::MpLobby
		| ClassId::MpSession
		| ClassId::MpWaiting
		| ClassId::PalaceView
		| ClassId::PickerField
		| ClassId::PlayerSetup
		| ClassId::Popup
		| ClassId::PickerPopup
		| ClassId::ProgressWindow
		| ClassId::RadioList
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::Spaceship
		| ClassId::TextField
		| ClassId::TextFieldGroup
		| ClassId::TileInfo
		| ClassId::UnusedForm
		| ClassId::VictoryScreen
		| ClassId::VictoryStatus
		| ClassId::WonderSplash
		| ClassId::WondersScreen
		| ClassId::WorldSetup => Window::closing(cx, id),
		ClassId::PopupChoices => PopupChoices::closing(cx, id),
		ClassId::GamePopup
		| ClassId::GameMenu
		| ClassId::HistoryBook
		| ClassId::MpWaitingPopup
		| ClassId::TutorialPopup => GamePopup::closing(cx, id),
		ClassId::NoticePopup => NoticePopup::closing(cx, id),
	}
}

/// `uint32_t end_modal()` (slot 0x114).
pub fn end_modal(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::Form
		| ClassId::Advisor
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::ScienceAdvisor
		| ClassId::TechTree
		| ClassId::TradeAdvisor
		| ClassId::AdvisorsForm
		| ClassId::AerialView
		| ClassId::AudioPreferences
		| ClassId::CampaignScreen
		| ClassId::CheckBox
		| ClassId::ChoiceGrid
		| ClassId::CityForm
		| ClassId::Civilopedia
		| ClassId::ContextMenu
		| ClassId::RightClickMenu
		| ClassId::Control
		| ClassId::Button
		| ClassId::CityProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::DebugWindow
		| ClassId::Demographics
		| ClassId::DiplomacyForm
		| ClassId::EraSplash
		| ClassId::EspionageState
		| ClassId::FileWindow
		| ClassId::GamespyConnecting
		| ClassId::GamespyStaging
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::DropList
		| ClassId::TaggedListBox
		| ClassId::CityList
		| ClassId::ImprovementsList
		| ClassId::ProductionList
		| ClassId::MainGui
		| ClassId::MainScreen
		| ClassId::MpFilters
		| ClassId::MpJoining
		| ClassId::MpLobby
		| ClassId::MpSession
		| ClassId::MpWaiting
		| ClassId::PalaceView
		| ClassId::PickerField
		| ClassId::PlayerSetup
		| ClassId::Popup
		| ClassId::GamePopup
		| ClassId::GameMenu
		| ClassId::HistoryBook
		| ClassId::MpWaitingPopup
		| ClassId::NoticePopup
		| ClassId::TutorialPopup
		| ClassId::PickerPopup
		| ClassId::ProgressWindow
		| ClassId::RadioList
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::Spaceship
		| ClassId::TextField
		| ClassId::TextFieldGroup
		| ClassId::TileInfo
		| ClassId::UnusedForm
		| ClassId::VictoryScreen
		| ClassId::VictoryStatus
		| ClassId::WonderSplash
		| ClassId::WondersScreen
		| ClassId::WorldSetup => Window::end_modal(cx, id),
		ClassId::PopupChoices => PopupChoices::end_modal(cx, id),
	}
}

/// `void focus(Window*)` (slot 0x130).
pub fn focus(cx: &mut UiCx<'_>, id: WindowId, a0: Option<WindowId>) {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::Form
		| ClassId::Advisor
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::ScienceAdvisor
		| ClassId::TechTree
		| ClassId::TradeAdvisor
		| ClassId::AdvisorsForm
		| ClassId::AerialView
		| ClassId::AudioPreferences
		| ClassId::CampaignScreen
		| ClassId::CheckBox
		| ClassId::ChoiceGrid
		| ClassId::CityForm
		| ClassId::Civilopedia
		| ClassId::ContextMenu
		| ClassId::RightClickMenu
		| ClassId::Control
		| ClassId::Button
		| ClassId::CityProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::DebugWindow
		| ClassId::Demographics
		| ClassId::DiplomacyForm
		| ClassId::EraSplash
		| ClassId::EspionageState
		| ClassId::FileWindow
		| ClassId::GamespyConnecting
		| ClassId::GamespyStaging
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::DropList
		| ClassId::TaggedListBox
		| ClassId::CityList
		| ClassId::ImprovementsList
		| ClassId::ProductionList
		| ClassId::MainGui
		| ClassId::MainScreen
		| ClassId::MpFilters
		| ClassId::MpJoining
		| ClassId::MpLobby
		| ClassId::MpSession
		| ClassId::MpWaiting
		| ClassId::PalaceView
		| ClassId::PickerField
		| ClassId::PlayerSetup
		| ClassId::Popup
		| ClassId::GamePopup
		| ClassId::GameMenu
		| ClassId::HistoryBook
		| ClassId::MpWaitingPopup
		| ClassId::NoticePopup
		| ClassId::TutorialPopup
		| ClassId::PickerPopup
		| ClassId::ProgressWindow
		| ClassId::RadioList
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::Spaceship
		| ClassId::TextField
		| ClassId::TextFieldGroup
		| ClassId::TileInfo
		| ClassId::UnusedForm
		| ClassId::VictoryScreen
		| ClassId::VictoryStatus
		| ClassId::WonderSplash
		| ClassId::WondersScreen
		| ClassId::WorldSetup => Window::focus(cx, id, a0),
		ClassId::PopupChoices => PopupChoices::focus(cx, id, a0),
	}
}

/// `uint32_t key_down(uint32_t, int32_t)` (slot 0x8c).
pub fn key_down(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: i32) -> u32 {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::Form
		| ClassId::Advisor
		| ClassId::CultureAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::TradeAdvisor
		| ClassId::CheckBox
		| ClassId::ChoiceGrid
		| ClassId::DebugWindow
		| ClassId::ListBox
		| ClassId::DropList
		| ClassId::TaggedListBox
		| ClassId::CityList
		| ClassId::ImprovementsList
		| ClassId::ProductionList
		| ClassId::MainGui
		| ClassId::PickerField
		| ClassId::ProgressWindow
		| ClassId::RadioList
		| ClassId::ScenarioScreen
		| ClassId::TextFieldGroup
		| ClassId::UnusedForm => Window::key_down(cx, id, a0, a1),
		ClassId::DomesticAdvisor => DomesticAdvisor::key_down(cx, id, a0, a1),
		ClassId::ForeignAdvisor => ForeignAdvisor::key_down(cx, id, a0, a1),
		ClassId::ScienceAdvisor => ScienceAdvisor::key_down(cx, id, a0, a1),
		ClassId::TechTree => TechTree::key_down(cx, id, a0, a1),
		ClassId::AdvisorsForm => AdvisorsForm::key_down(cx, id, a0, a1),
		ClassId::AerialView => AerialView::key_down(cx, id, a0, a1),
		ClassId::AudioPreferences => AudioPreferences::key_down(cx, id, a0, a1),
		ClassId::CampaignScreen => CampaignScreen::key_down(cx, id, a0, a1),
		ClassId::CityForm => CityForm::key_down(cx, id, a0, a1),
		ClassId::Civilopedia => Civilopedia::key_down(cx, id, a0, a1),
		ClassId::ContextMenu | ClassId::RightClickMenu => ContextMenu::key_down(cx, id, a0, a1),
		ClassId::Control
		| ClassId::Button
		| ClassId::CityProductionButton
		| ClassId::CommandButton => Control::key_down(cx, id, a0, a1),
		ClassId::Credits => Credits::key_down(cx, id, a0, a1),
		ClassId::Demographics => Demographics::key_down(cx, id, a0, a1),
		ClassId::DiplomacyForm => DiplomacyForm::key_down(cx, id, a0, a1),
		ClassId::EraSplash => EraSplash::key_down(cx, id, a0, a1),
		ClassId::EspionageState => EspionageState::key_down(cx, id, a0, a1),
		ClassId::FileWindow => FileWindow::key_down(cx, id, a0, a1),
		ClassId::GamespyConnecting => GamespyConnecting::key_down(cx, id, a0, a1),
		ClassId::GamespyStaging => GamespyStaging::key_down(cx, id, a0, a1),
		ClassId::Governor => Governor::key_down(cx, id, a0, a1),
		ClassId::HallOfFame => HallOfFame::key_down(cx, id, a0, a1),
		ClassId::PopupChoices => PopupChoices::key_down(cx, id, a0, a1),
		ClassId::MainScreen => MainScreen::key_down(cx, id, a0, a1),
		ClassId::MpFilters => MpFilters::key_down(cx, id, a0, a1),
		ClassId::MpJoining => MpJoining::key_down(cx, id, a0, a1),
		ClassId::MpLobby => MpLobby::key_down(cx, id, a0, a1),
		ClassId::MpSession => MpSession::key_down(cx, id, a0, a1),
		ClassId::MpWaiting => MpWaiting::key_down(cx, id, a0, a1),
		ClassId::PalaceView => PalaceView::key_down(cx, id, a0, a1),
		ClassId::PlayerSetup => PlayerSetup::key_down(cx, id, a0, a1),
		ClassId::Popup
		| ClassId::GamePopup
		| ClassId::HistoryBook
		| ClassId::MpWaitingPopup
		| ClassId::NoticePopup
		| ClassId::TutorialPopup
		| ClassId::PickerPopup => Popup::key_down(cx, id, a0, a1),
		ClassId::GameMenu => GameMenu::key_down(cx, id, a0, a1),
		ClassId::RankView => RankView::key_down(cx, id, a0, a1),
		ClassId::RemasterSettingsDialog => RemasterSettingsDialog::key_down(cx, id, a0, a1),
		ClassId::ReplayScreen => ReplayScreen::key_down(cx, id, a0, a1),
		ClassId::ScrollBar => ScrollBar::key_down(cx, id, a0, a1),
		ClassId::Spaceship => Spaceship::key_down(cx, id, a0, a1),
		ClassId::TextField => TextField::key_down(cx, id, a0, a1),
		ClassId::TileInfo => TileInfo::key_down(cx, id, a0, a1),
		ClassId::VictoryScreen => VictoryScreen::key_down(cx, id, a0, a1),
		ClassId::VictoryStatus => VictoryStatus::key_down(cx, id, a0, a1),
		ClassId::WonderSplash => WonderSplash::key_down(cx, id, a0, a1),
		ClassId::WondersScreen => WondersScreen::key_down(cx, id, a0, a1),
		ClassId::WorldSetup => WorldSetup::key_down(cx, id, a0, a1),
	}
}

/// `uint32_t open(uint32_t)` (slot 0x4).
pub fn open(cx: &mut UiCx<'_>, id: WindowId, a0: u32) -> u32 {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::Form
		| ClassId::Advisor
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::ScienceAdvisor
		| ClassId::TechTree
		| ClassId::TradeAdvisor
		| ClassId::AdvisorsForm
		| ClassId::AerialView
		| ClassId::AudioPreferences
		| ClassId::CampaignScreen
		| ClassId::CheckBox
		| ClassId::ChoiceGrid
		| ClassId::CityForm
		| ClassId::Civilopedia
		| ClassId::ContextMenu
		| ClassId::RightClickMenu
		| ClassId::Control
		| ClassId::Button
		| ClassId::CityProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::DebugWindow
		| ClassId::Demographics
		| ClassId::EraSplash
		| ClassId::EspionageState
		| ClassId::GamespyConnecting
		| ClassId::GamespyStaging
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::DropList
		| ClassId::TaggedListBox
		| ClassId::CityList
		| ClassId::ImprovementsList
		| ClassId::ProductionList
		| ClassId::MainGui
		| ClassId::MainScreen
		| ClassId::MpFilters
		| ClassId::MpJoining
		| ClassId::MpLobby
		| ClassId::MpSession
		| ClassId::MpWaiting
		| ClassId::PalaceView
		| ClassId::PickerField
		| ClassId::PlayerSetup
		| ClassId::Popup
		| ClassId::GamePopup
		| ClassId::GameMenu
		| ClassId::HistoryBook
		| ClassId::MpWaitingPopup
		| ClassId::NoticePopup
		| ClassId::TutorialPopup
		| ClassId::PickerPopup
		| ClassId::ProgressWindow
		| ClassId::RadioList
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::Spaceship
		| ClassId::TextField
		| ClassId::TextFieldGroup
		| ClassId::TileInfo
		| ClassId::UnusedForm
		| ClassId::VictoryScreen
		| ClassId::VictoryStatus
		| ClassId::WonderSplash
		| ClassId::WondersScreen
		| ClassId::WorldSetup => Window::open(cx, id, a0),
		ClassId::DiplomacyForm => DiplomacyForm::open(cx, id, a0),
		ClassId::FileWindow => FileWindow::open(cx, id, a0),
		ClassId::PopupChoices => PopupChoices::open(cx, id, a0),
	}
}

/// `void opening()` (slot 0xfc).
pub fn opening(cx: &mut UiCx<'_>, id: WindowId) {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::Form
		| ClassId::Advisor
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::ScienceAdvisor
		| ClassId::TechTree
		| ClassId::TradeAdvisor
		| ClassId::AdvisorsForm
		| ClassId::AerialView
		| ClassId::AudioPreferences
		| ClassId::CampaignScreen
		| ClassId::CheckBox
		| ClassId::ChoiceGrid
		| ClassId::CityForm
		| ClassId::Civilopedia
		| ClassId::ContextMenu
		| ClassId::RightClickMenu
		| ClassId::Control
		| ClassId::Button
		| ClassId::CityProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::DebugWindow
		| ClassId::Demographics
		| ClassId::DiplomacyForm
		| ClassId::EraSplash
		| ClassId::EspionageState
		| ClassId::FileWindow
		| ClassId::GamespyConnecting
		| ClassId::GamespyStaging
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::DropList
		| ClassId::TaggedListBox
		| ClassId::CityList
		| ClassId::ImprovementsList
		| ClassId::ProductionList
		| ClassId::MainGui
		| ClassId::MainScreen
		| ClassId::MpFilters
		| ClassId::MpJoining
		| ClassId::MpLobby
		| ClassId::MpSession
		| ClassId::MpWaiting
		| ClassId::PalaceView
		| ClassId::PickerField
		| ClassId::PlayerSetup
		| ClassId::Popup
		| ClassId::PickerPopup
		| ClassId::ProgressWindow
		| ClassId::RadioList
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::Spaceship
		| ClassId::TextField
		| ClassId::TextFieldGroup
		| ClassId::TileInfo
		| ClassId::UnusedForm
		| ClassId::VictoryScreen
		| ClassId::VictoryStatus
		| ClassId::WonderSplash
		| ClassId::WondersScreen
		| ClassId::WorldSetup => Window::opening(cx, id),
		ClassId::PopupChoices => PopupChoices::opening(cx, id),
		ClassId::GamePopup
		| ClassId::GameMenu
		| ClassId::HistoryBook
		| ClassId::MpWaitingPopup
		| ClassId::NoticePopup
		| ClassId::TutorialPopup => GamePopup::opening(cx, id),
	}
}

/// `void paint()` (slot 0x58).
pub fn paint(cx: &mut UiCx<'_>, id: WindowId) {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::Form
		| ClassId::Control
		| ClassId::PickerField
		| ClassId::TileInfo => Window::paint(cx, id),
		ClassId::Advisor => Advisor::paint(cx, id),
		ClassId::CultureAdvisor => CultureAdvisor::paint(cx, id),
		ClassId::DomesticAdvisor => DomesticAdvisor::paint(cx, id),
		ClassId::ForeignAdvisor => ForeignAdvisor::paint(cx, id),
		ClassId::MilitaryAdvisor => MilitaryAdvisor::paint(cx, id),
		ClassId::ScienceAdvisor => ScienceAdvisor::paint(cx, id),
		ClassId::TechTree => TechTree::paint(cx, id),
		ClassId::TradeAdvisor => TradeAdvisor::paint(cx, id),
		ClassId::AdvisorsForm => AdvisorsForm::paint(cx, id),
		ClassId::AerialView => AerialView::paint(cx, id),
		ClassId::AudioPreferences => AudioPreferences::paint(cx, id),
		ClassId::CampaignScreen => CampaignScreen::paint(cx, id),
		ClassId::CheckBox => CheckBox::paint(cx, id),
		ClassId::ChoiceGrid => ChoiceGrid::paint(cx, id),
		ClassId::CityForm => CityForm::paint(cx, id),
		ClassId::Civilopedia => Civilopedia::paint(cx, id),
		ClassId::ContextMenu | ClassId::RightClickMenu => ContextMenu::paint(cx, id),
		ClassId::Button | ClassId::CommandButton => Button::paint(cx, id),
		ClassId::CityProductionButton => CityProductionButton::paint(cx, id),
		ClassId::Credits => Credits::paint(cx, id),
		ClassId::DebugWindow => DebugWindow::paint(cx, id),
		ClassId::Demographics => Demographics::paint(cx, id),
		ClassId::DiplomacyForm => DiplomacyForm::paint(cx, id),
		ClassId::EraSplash => EraSplash::paint(cx, id),
		ClassId::EspionageState => EspionageState::paint(cx, id),
		ClassId::FileWindow => FileWindow::paint(cx, id),
		ClassId::GamespyConnecting => GamespyConnecting::paint(cx, id),
		ClassId::GamespyStaging => GamespyStaging::paint(cx, id),
		ClassId::Governor => Governor::paint(cx, id),
		ClassId::HallOfFame => HallOfFame::paint(cx, id),
		ClassId::ListBox => ListBox::paint(cx, id),
		ClassId::DropList => DropList::paint(cx, id),
		ClassId::PopupChoices => PopupChoices::paint(cx, id),
		ClassId::TaggedListBox
		| ClassId::CityList
		| ClassId::ImprovementsList
		| ClassId::ProductionList => TaggedListBox::paint(cx, id),
		ClassId::MainGui => MainGui::paint(cx, id),
		ClassId::MainScreen => MainScreen::paint(cx, id),
		ClassId::MpFilters => MpFilters::paint(cx, id),
		ClassId::MpJoining => MpJoining::paint(cx, id),
		ClassId::MpLobby => MpLobby::paint(cx, id),
		ClassId::MpSession => MpSession::paint(cx, id),
		ClassId::MpWaiting => MpWaiting::paint(cx, id),
		ClassId::PalaceView => PalaceView::paint(cx, id),
		ClassId::PlayerSetup => PlayerSetup::paint(cx, id),
		ClassId::Popup
		| ClassId::GamePopup
		| ClassId::GameMenu
		| ClassId::HistoryBook
		| ClassId::MpWaitingPopup
		| ClassId::NoticePopup
		| ClassId::PickerPopup => Popup::paint(cx, id),
		ClassId::TutorialPopup => TutorialPopup::paint(cx, id),
		ClassId::ProgressWindow => ProgressWindow::paint(cx, id),
		ClassId::RadioList => RadioList::paint(cx, id),
		ClassId::RankView => RankView::paint(cx, id),
		ClassId::RemasterSettingsDialog => RemasterSettingsDialog::paint(cx, id),
		ClassId::ReplayScreen => ReplayScreen::paint(cx, id),
		ClassId::ScenarioScreen => ScenarioScreen::paint(cx, id),
		ClassId::ScrollBar => ScrollBar::paint(cx, id),
		ClassId::Spaceship => Spaceship::paint(cx, id),
		ClassId::TextField => TextField::paint(cx, id),
		ClassId::TextFieldGroup => TextFieldGroup::paint(cx, id),
		ClassId::UnusedForm => UnusedForm::paint(cx, id),
		ClassId::VictoryScreen => VictoryScreen::paint(cx, id),
		ClassId::VictoryStatus => VictoryStatus::paint(cx, id),
		ClassId::WonderSplash => WonderSplash::paint(cx, id),
		ClassId::WondersScreen => WondersScreen::paint(cx, id),
		ClassId::WorldSetup => WorldSetup::paint(cx, id),
	}
}

/// `uint32_t present()` (slot 0x128).
pub fn present(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
	match cx.ui.windows.class(id) {
		ClassId::Window => Window::present(cx, id),
		ClassId::Form
		| ClassId::Advisor
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::ScienceAdvisor
		| ClassId::TechTree
		| ClassId::TradeAdvisor
		| ClassId::AdvisorsForm
		| ClassId::AerialView
		| ClassId::AudioPreferences
		| ClassId::CampaignScreen
		| ClassId::CheckBox
		| ClassId::ChoiceGrid
		| ClassId::CityForm
		| ClassId::Civilopedia
		| ClassId::ContextMenu
		| ClassId::RightClickMenu
		| ClassId::Control
		| ClassId::Button
		| ClassId::CityProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::DebugWindow
		| ClassId::Demographics
		| ClassId::DiplomacyForm
		| ClassId::EraSplash
		| ClassId::EspionageState
		| ClassId::FileWindow
		| ClassId::GamespyConnecting
		| ClassId::GamespyStaging
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::DropList
		| ClassId::TaggedListBox
		| ClassId::CityList
		| ClassId::ImprovementsList
		| ClassId::ProductionList
		| ClassId::MainGui
		| ClassId::MainScreen
		| ClassId::MpFilters
		| ClassId::MpJoining
		| ClassId::MpLobby
		| ClassId::MpSession
		| ClassId::MpWaiting
		| ClassId::PalaceView
		| ClassId::PickerField
		| ClassId::PlayerSetup
		| ClassId::Popup
		| ClassId::GamePopup
		| ClassId::GameMenu
		| ClassId::HistoryBook
		| ClassId::MpWaitingPopup
		| ClassId::NoticePopup
		| ClassId::TutorialPopup
		| ClassId::PickerPopup
		| ClassId::ProgressWindow
		| ClassId::RadioList
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::Spaceship
		| ClassId::TextField
		| ClassId::TextFieldGroup
		| ClassId::TileInfo
		| ClassId::UnusedForm
		| ClassId::VictoryScreen
		| ClassId::VictoryStatus
		| ClassId::WonderSplash
		| ClassId::WondersScreen
		| ClassId::WorldSetup => Form::present(cx, id),
		ClassId::PopupChoices => PopupChoices::present(cx, id),
	}
}

/// `uint32_t refresh()` (slot 0x124).
pub fn refresh(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
	match cx.ui.windows.class(id) {
		ClassId::Window => Window::refresh(cx, id),
		ClassId::Form
		| ClassId::Advisor
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::ScienceAdvisor
		| ClassId::TechTree
		| ClassId::TradeAdvisor
		| ClassId::AdvisorsForm
		| ClassId::AerialView
		| ClassId::AudioPreferences
		| ClassId::CampaignScreen
		| ClassId::CheckBox
		| ClassId::ChoiceGrid
		| ClassId::CityForm
		| ClassId::Civilopedia
		| ClassId::ContextMenu
		| ClassId::RightClickMenu
		| ClassId::Control
		| ClassId::Button
		| ClassId::CityProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::DebugWindow
		| ClassId::Demographics
		| ClassId::DiplomacyForm
		| ClassId::EraSplash
		| ClassId::EspionageState
		| ClassId::FileWindow
		| ClassId::GamespyConnecting
		| ClassId::GamespyStaging
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::DropList
		| ClassId::TaggedListBox
		| ClassId::CityList
		| ClassId::ImprovementsList
		| ClassId::ProductionList
		| ClassId::MainGui
		| ClassId::MainScreen
		| ClassId::MpFilters
		| ClassId::MpJoining
		| ClassId::MpLobby
		| ClassId::MpSession
		| ClassId::MpWaiting
		| ClassId::PalaceView
		| ClassId::PickerField
		| ClassId::PlayerSetup
		| ClassId::Popup
		| ClassId::GamePopup
		| ClassId::GameMenu
		| ClassId::HistoryBook
		| ClassId::MpWaitingPopup
		| ClassId::NoticePopup
		| ClassId::TutorialPopup
		| ClassId::PickerPopup
		| ClassId::ProgressWindow
		| ClassId::RadioList
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::Spaceship
		| ClassId::TextField
		| ClassId::TextFieldGroup
		| ClassId::TileInfo
		| ClassId::UnusedForm
		| ClassId::VictoryScreen
		| ClassId::VictoryStatus
		| ClassId::WonderSplash
		| ClassId::WondersScreen
		| ClassId::WorldSetup => Form::refresh(cx, id),
		ClassId::PopupChoices => PopupChoices::refresh(cx, id),
	}
}

/// `void released()` (slot 0x10).
pub fn released(cx: &mut UiCx<'_>, id: WindowId) {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::Form
		| ClassId::Advisor
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::ScienceAdvisor
		| ClassId::TechTree
		| ClassId::TradeAdvisor
		| ClassId::AdvisorsForm
		| ClassId::AerialView
		| ClassId::AudioPreferences
		| ClassId::CampaignScreen
		| ClassId::CheckBox
		| ClassId::ChoiceGrid
		| ClassId::CityForm
		| ClassId::Civilopedia
		| ClassId::ContextMenu
		| ClassId::RightClickMenu
		| ClassId::Control
		| ClassId::Button
		| ClassId::CityProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::DebugWindow
		| ClassId::Demographics
		| ClassId::DiplomacyForm
		| ClassId::EraSplash
		| ClassId::EspionageState
		| ClassId::FileWindow
		| ClassId::GamespyConnecting
		| ClassId::GamespyStaging
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::DropList
		| ClassId::TaggedListBox
		| ClassId::CityList
		| ClassId::ImprovementsList
		| ClassId::ProductionList
		| ClassId::MainGui
		| ClassId::MainScreen
		| ClassId::MpFilters
		| ClassId::MpJoining
		| ClassId::MpLobby
		| ClassId::MpSession
		| ClassId::MpWaiting
		| ClassId::PalaceView
		| ClassId::PickerField
		| ClassId::PlayerSetup
		| ClassId::Popup
		| ClassId::GamePopup
		| ClassId::GameMenu
		| ClassId::HistoryBook
		| ClassId::MpWaitingPopup
		| ClassId::NoticePopup
		| ClassId::TutorialPopup
		| ClassId::PickerPopup
		| ClassId::ProgressWindow
		| ClassId::RadioList
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::Spaceship
		| ClassId::TextField
		| ClassId::TextFieldGroup
		| ClassId::TileInfo
		| ClassId::UnusedForm
		| ClassId::VictoryScreen
		| ClassId::VictoryStatus
		| ClassId::WonderSplash
		| ClassId::WondersScreen
		| ClassId::WorldSetup => Window::released(cx, id),
		ClassId::PopupChoices => PopupChoices::released(cx, id),
	}
}

/// `void reset()` (slot 0x170).
pub fn reset(cx: &mut UiCx<'_>, id: WindowId) {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::Form
		| ClassId::AdvisorsForm
		| ClassId::AerialView
		| ClassId::AudioPreferences
		| ClassId::CampaignScreen
		| ClassId::CheckBox
		| ClassId::ChoiceGrid
		| ClassId::CityForm
		| ClassId::Civilopedia
		| ClassId::ContextMenu
		| ClassId::RightClickMenu
		| ClassId::Credits
		| ClassId::DebugWindow
		| ClassId::Demographics
		| ClassId::EraSplash
		| ClassId::EspionageState
		| ClassId::FileWindow
		| ClassId::GamespyConnecting
		| ClassId::GamespyStaging
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::DropList
		| ClassId::TaggedListBox
		| ClassId::CityList
		| ClassId::ImprovementsList
		| ClassId::ProductionList
		| ClassId::MainGui
		| ClassId::MainScreen
		| ClassId::MpFilters
		| ClassId::MpJoining
		| ClassId::MpLobby
		| ClassId::MpSession
		| ClassId::MpWaiting
		| ClassId::PalaceView
		| ClassId::PickerField
		| ClassId::PlayerSetup
		| ClassId::ProgressWindow
		| ClassId::RadioList
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::Spaceship
		| ClassId::TextField
		| ClassId::TextFieldGroup
		| ClassId::TileInfo
		| ClassId::VictoryScreen
		| ClassId::VictoryStatus
		| ClassId::WonderSplash
		| ClassId::WondersScreen
		| ClassId::WorldSetup => Window::reset(cx, id),
		ClassId::Advisor => Advisor::reset(cx, id),
		ClassId::CultureAdvisor => CultureAdvisor::reset(cx, id),
		ClassId::DomesticAdvisor => DomesticAdvisor::reset(cx, id),
		ClassId::ForeignAdvisor => ForeignAdvisor::reset(cx, id),
		ClassId::MilitaryAdvisor => MilitaryAdvisor::reset(cx, id),
		ClassId::ScienceAdvisor => ScienceAdvisor::reset(cx, id),
		ClassId::TechTree => TechTree::reset(cx, id),
		ClassId::TradeAdvisor => TradeAdvisor::reset(cx, id),
		ClassId::Control => Control::reset(cx, id),
		ClassId::Button | ClassId::CityProductionButton | ClassId::CommandButton => {
			Button::reset(cx, id)
		}
		ClassId::DiplomacyForm => DiplomacyForm::reset(cx, id),
		ClassId::PopupChoices => PopupChoices::reset(cx, id),
		ClassId::Popup | ClassId::PickerPopup => Popup::reset(cx, id),
		ClassId::GamePopup
		| ClassId::GameMenu
		| ClassId::HistoryBook
		| ClassId::MpWaitingPopup
		| ClassId::NoticePopup
		| ClassId::TutorialPopup => GamePopup::reset(cx, id),
		ClassId::UnusedForm => UnusedForm::reset(cx, id),
	}
}

/// `uint32_t resize(int32_t, int32_t, uint32_t, uint32_t)` (slot 0xc).
pub fn resize(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32, a2: u32, a3: u32) -> u32 {
	match cx.ui.windows.class(id) {
		ClassId::Window => Window::resize(cx, id, a0, a1, a2, a3),
		ClassId::Form
		| ClassId::Advisor
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::ScienceAdvisor
		| ClassId::TechTree
		| ClassId::TradeAdvisor
		| ClassId::AdvisorsForm
		| ClassId::AerialView
		| ClassId::AudioPreferences
		| ClassId::CampaignScreen
		| ClassId::CheckBox
		| ClassId::ChoiceGrid
		| ClassId::CityForm
		| ClassId::Civilopedia
		| ClassId::ContextMenu
		| ClassId::RightClickMenu
		| ClassId::Control
		| ClassId::Button
		| ClassId::CityProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::DebugWindow
		| ClassId::Demographics
		| ClassId::DiplomacyForm
		| ClassId::EraSplash
		| ClassId::EspionageState
		| ClassId::FileWindow
		| ClassId::GamespyConnecting
		| ClassId::GamespyStaging
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::DropList
		| ClassId::TaggedListBox
		| ClassId::CityList
		| ClassId::ImprovementsList
		| ClassId::ProductionList
		| ClassId::MainGui
		| ClassId::MainScreen
		| ClassId::MpFilters
		| ClassId::MpJoining
		| ClassId::MpLobby
		| ClassId::MpSession
		| ClassId::MpWaiting
		| ClassId::PalaceView
		| ClassId::PickerField
		| ClassId::PlayerSetup
		| ClassId::Popup
		| ClassId::GamePopup
		| ClassId::GameMenu
		| ClassId::HistoryBook
		| ClassId::MpWaitingPopup
		| ClassId::NoticePopup
		| ClassId::TutorialPopup
		| ClassId::PickerPopup
		| ClassId::ProgressWindow
		| ClassId::RadioList
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::Spaceship
		| ClassId::TextField
		| ClassId::TextFieldGroup
		| ClassId::TileInfo
		| ClassId::UnusedForm
		| ClassId::VictoryScreen
		| ClassId::VictoryStatus
		| ClassId::WonderSplash
		| ClassId::WondersScreen
		| ClassId::WorldSetup => Form::resize(cx, id, a0, a1, a2, a3),
		ClassId::PopupChoices => PopupChoices::resize(cx, id, a0, a1, a2, a3),
	}
}

/// `int32_t run(uint32_t, uint32_t (*)(), Window*)` (slot 0x110).
pub fn run(
	cx: &mut UiCx<'_>,
	id: WindowId,
	a0: u32,
	a1: Option<ModalPoll>,
	a2: Option<WindowId>,
) -> i32 {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::Form
		| ClassId::Advisor
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::ScienceAdvisor
		| ClassId::TechTree
		| ClassId::TradeAdvisor
		| ClassId::AdvisorsForm
		| ClassId::AerialView
		| ClassId::AudioPreferences
		| ClassId::CampaignScreen
		| ClassId::CheckBox
		| ClassId::ChoiceGrid
		| ClassId::CityForm
		| ClassId::Civilopedia
		| ClassId::ContextMenu
		| ClassId::RightClickMenu
		| ClassId::Control
		| ClassId::Button
		| ClassId::CityProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::DebugWindow
		| ClassId::Demographics
		| ClassId::DiplomacyForm
		| ClassId::EraSplash
		| ClassId::EspionageState
		| ClassId::FileWindow
		| ClassId::GamespyConnecting
		| ClassId::GamespyStaging
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::DropList
		| ClassId::TaggedListBox
		| ClassId::CityList
		| ClassId::ImprovementsList
		| ClassId::ProductionList
		| ClassId::MainGui
		| ClassId::MainScreen
		| ClassId::MpFilters
		| ClassId::MpJoining
		| ClassId::MpLobby
		| ClassId::MpSession
		| ClassId::MpWaiting
		| ClassId::PalaceView
		| ClassId::PickerField
		| ClassId::PlayerSetup
		| ClassId::Popup
		| ClassId::GamePopup
		| ClassId::GameMenu
		| ClassId::HistoryBook
		| ClassId::MpWaitingPopup
		| ClassId::NoticePopup
		| ClassId::TutorialPopup
		| ClassId::PickerPopup
		| ClassId::ProgressWindow
		| ClassId::RadioList
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::Spaceship
		| ClassId::TextField
		| ClassId::TextFieldGroup
		| ClassId::TileInfo
		| ClassId::UnusedForm
		| ClassId::VictoryScreen
		| ClassId::VictoryStatus
		| ClassId::WonderSplash
		| ClassId::WondersScreen
		| ClassId::WorldSetup => Window::run(cx, id, a0, a1, a2),
		ClassId::PopupChoices => PopupChoices::run(cx, id, a0, a1, a2),
	}
}

/// `void set_focus(uint32_t)` (slot 0xf0).
pub fn set_focus(cx: &mut UiCx<'_>, id: WindowId, a0: u32) {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::Form
		| ClassId::Advisor
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::ScienceAdvisor
		| ClassId::TechTree
		| ClassId::TradeAdvisor
		| ClassId::AdvisorsForm
		| ClassId::AerialView
		| ClassId::AudioPreferences
		| ClassId::CampaignScreen
		| ClassId::CityForm
		| ClassId::Civilopedia
		| ClassId::ContextMenu
		| ClassId::RightClickMenu
		| ClassId::Credits
		| ClassId::DebugWindow
		| ClassId::Demographics
		| ClassId::DiplomacyForm
		| ClassId::EraSplash
		| ClassId::EspionageState
		| ClassId::FileWindow
		| ClassId::GamespyConnecting
		| ClassId::GamespyStaging
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::MainGui
		| ClassId::MainScreen
		| ClassId::MpFilters
		| ClassId::MpJoining
		| ClassId::MpLobby
		| ClassId::MpSession
		| ClassId::MpWaiting
		| ClassId::PalaceView
		| ClassId::PickerField
		| ClassId::PlayerSetup
		| ClassId::Popup
		| ClassId::GamePopup
		| ClassId::GameMenu
		| ClassId::HistoryBook
		| ClassId::MpWaitingPopup
		| ClassId::NoticePopup
		| ClassId::TutorialPopup
		| ClassId::PickerPopup
		| ClassId::ProgressWindow
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::Spaceship
		| ClassId::TileInfo
		| ClassId::UnusedForm
		| ClassId::VictoryScreen
		| ClassId::VictoryStatus
		| ClassId::WonderSplash
		| ClassId::WondersScreen
		| ClassId::WorldSetup => Window::set_focus(cx, id, a0),
		ClassId::CheckBox => CheckBox::set_focus(cx, id, a0),
		ClassId::ChoiceGrid => ChoiceGrid::set_focus(cx, id, a0),
		ClassId::Control
		| ClassId::Button
		| ClassId::CityProductionButton
		| ClassId::CommandButton => Control::set_focus(cx, id, a0),
		ClassId::ListBox => ListBox::set_focus(cx, id, a0),
		ClassId::DropList => DropList::set_focus(cx, id, a0),
		ClassId::PopupChoices => PopupChoices::set_focus(cx, id, a0),
		ClassId::TaggedListBox
		| ClassId::CityList
		| ClassId::ImprovementsList
		| ClassId::ProductionList => TaggedListBox::set_focus(cx, id, a0),
		ClassId::RadioList => RadioList::set_focus(cx, id, a0),
		ClassId::TextField => TextField::set_focus(cx, id, a0),
		ClassId::TextFieldGroup => TextFieldGroup::set_focus(cx, id, a0),
	}
}

/// `uint32_t frame_extent()` (slot 0x174).
pub fn frame_extent(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::Form
		| ClassId::AdvisorsForm
		| ClassId::AerialView
		| ClassId::AudioPreferences
		| ClassId::CampaignScreen
		| ClassId::CheckBox
		| ClassId::ChoiceGrid
		| ClassId::CityForm
		| ClassId::Civilopedia
		| ClassId::ContextMenu
		| ClassId::RightClickMenu
		| ClassId::Control
		| ClassId::Button
		| ClassId::CityProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::DebugWindow
		| ClassId::Demographics
		| ClassId::DiplomacyForm
		| ClassId::EraSplash
		| ClassId::EspionageState
		| ClassId::FileWindow
		| ClassId::GamespyConnecting
		| ClassId::GamespyStaging
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::DropList
		| ClassId::TaggedListBox
		| ClassId::CityList
		| ClassId::ImprovementsList
		| ClassId::ProductionList
		| ClassId::MainGui
		| ClassId::MainScreen
		| ClassId::MpFilters
		| ClassId::MpJoining
		| ClassId::MpLobby
		| ClassId::MpSession
		| ClassId::MpWaiting
		| ClassId::PalaceView
		| ClassId::PickerField
		| ClassId::PlayerSetup
		| ClassId::ProgressWindow
		| ClassId::RadioList
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::Spaceship
		| ClassId::TextField
		| ClassId::TextFieldGroup
		| ClassId::TileInfo
		| ClassId::VictoryScreen
		| ClassId::VictoryStatus
		| ClassId::WonderSplash
		| ClassId::WondersScreen
		| ClassId::WorldSetup => Window::frame_extent(cx, id),
		ClassId::Advisor | ClassId::ScienceAdvisor | ClassId::TechTree => {
			Advisor::frame_extent(cx, id)
		}
		ClassId::CultureAdvisor => CultureAdvisor::frame_extent(cx, id),
		ClassId::DomesticAdvisor => DomesticAdvisor::frame_extent(cx, id),
		ClassId::ForeignAdvisor => ForeignAdvisor::frame_extent(cx, id),
		ClassId::MilitaryAdvisor => MilitaryAdvisor::frame_extent(cx, id),
		ClassId::TradeAdvisor => TradeAdvisor::frame_extent(cx, id),
		ClassId::PopupChoices => PopupChoices::frame_extent(cx, id),
		ClassId::Popup | ClassId::PickerPopup => Popup::frame_extent(cx, id),
		ClassId::GamePopup
		| ClassId::GameMenu
		| ClassId::HistoryBook
		| ClassId::MpWaitingPopup
		| ClassId::NoticePopup
		| ClassId::TutorialPopup => GamePopup::frame_extent(cx, id),
		ClassId::UnusedForm => UnusedForm::frame_extent(cx, id),
	}
}

/// `uint32_t region_left_double_click(uint32_t, uint32_t, UiRect*)`.
pub fn region_left_double_click(
	cx: &mut UiCx<'_>,
	id: WindowId,
	a0: u32,
	a1: u32,
	a2: &mut UiRect,
) -> u32 {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::Form
		| ClassId::Advisor
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::ScienceAdvisor
		| ClassId::TechTree
		| ClassId::TradeAdvisor
		| ClassId::AdvisorsForm
		| ClassId::AerialView
		| ClassId::AudioPreferences
		| ClassId::CampaignScreen
		| ClassId::CheckBox
		| ClassId::ChoiceGrid
		| ClassId::CityForm
		| ClassId::Civilopedia
		| ClassId::ContextMenu
		| ClassId::RightClickMenu
		| ClassId::Control
		| ClassId::Button
		| ClassId::CityProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::DebugWindow
		| ClassId::Demographics
		| ClassId::DiplomacyForm
		| ClassId::EraSplash
		| ClassId::EspionageState
		| ClassId::FileWindow
		| ClassId::GamespyConnecting
		| ClassId::GamespyStaging
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::DropList
		| ClassId::TaggedListBox
		| ClassId::CityList
		| ClassId::ImprovementsList
		| ClassId::ProductionList
		| ClassId::MainGui
		| ClassId::MainScreen
		| ClassId::MpFilters
		| ClassId::MpJoining
		| ClassId::MpLobby
		| ClassId::MpSession
		| ClassId::MpWaiting
		| ClassId::PalaceView
		| ClassId::PickerField
		| ClassId::PlayerSetup
		| ClassId::Popup
		| ClassId::GamePopup
		| ClassId::GameMenu
		| ClassId::HistoryBook
		| ClassId::MpWaitingPopup
		| ClassId::NoticePopup
		| ClassId::TutorialPopup
		| ClassId::PickerPopup
		| ClassId::ProgressWindow
		| ClassId::RadioList
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::Spaceship
		| ClassId::TextField
		| ClassId::TextFieldGroup
		| ClassId::TileInfo
		| ClassId::UnusedForm
		| ClassId::VictoryScreen
		| ClassId::VictoryStatus
		| ClassId::WonderSplash
		| ClassId::WondersScreen
		| ClassId::WorldSetup => Window::region_left_double_click(cx, id, a0, a1, a2),
		ClassId::PopupChoices => PopupChoices::region_left_double_click(cx, id, a0, a1, a2),
	}
}

/// `void alternate_left_double_click(uint32_t, uint32_t)`.
pub fn alternate_left_double_click(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: u32) {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::Form
		| ClassId::Advisor
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::ScienceAdvisor
		| ClassId::TechTree
		| ClassId::TradeAdvisor
		| ClassId::AdvisorsForm
		| ClassId::AerialView
		| ClassId::AudioPreferences
		| ClassId::CampaignScreen
		| ClassId::CheckBox
		| ClassId::ChoiceGrid
		| ClassId::CityForm
		| ClassId::Civilopedia
		| ClassId::ContextMenu
		| ClassId::RightClickMenu
		| ClassId::Control
		| ClassId::Button
		| ClassId::CityProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::DebugWindow
		| ClassId::Demographics
		| ClassId::DiplomacyForm
		| ClassId::EraSplash
		| ClassId::EspionageState
		| ClassId::FileWindow
		| ClassId::GamespyConnecting
		| ClassId::GamespyStaging
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::DropList
		| ClassId::TaggedListBox
		| ClassId::CityList
		| ClassId::ImprovementsList
		| ClassId::ProductionList
		| ClassId::MainGui
		| ClassId::MainScreen
		| ClassId::MpFilters
		| ClassId::MpJoining
		| ClassId::MpLobby
		| ClassId::MpSession
		| ClassId::MpWaiting
		| ClassId::PalaceView
		| ClassId::PickerField
		| ClassId::PlayerSetup
		| ClassId::Popup
		| ClassId::GamePopup
		| ClassId::GameMenu
		| ClassId::HistoryBook
		| ClassId::MpWaitingPopup
		| ClassId::NoticePopup
		| ClassId::TutorialPopup
		| ClassId::PickerPopup
		| ClassId::ProgressWindow
		| ClassId::RadioList
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::Spaceship
		| ClassId::TextField
		| ClassId::TextFieldGroup
		| ClassId::TileInfo
		| ClassId::UnusedForm
		| ClassId::VictoryScreen
		| ClassId::VictoryStatus
		| ClassId::WonderSplash
		| ClassId::WondersScreen
		| ClassId::WorldSetup => Window::alternate_left_double_click(cx, id, a0, a1),
		ClassId::PopupChoices => PopupChoices::alternate_left_double_click(cx, id, a0, a1),
	}
}

/// `uint32_t region_left_up(uint32_t, uint32_t, UiRect*)`.
pub fn region_left_up(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: u32, a2: &mut UiRect) -> u32 {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::Form
		| ClassId::Advisor
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::ScienceAdvisor
		| ClassId::TechTree
		| ClassId::TradeAdvisor
		| ClassId::AdvisorsForm
		| ClassId::AerialView
		| ClassId::AudioPreferences
		| ClassId::CampaignScreen
		| ClassId::CheckBox
		| ClassId::ChoiceGrid
		| ClassId::CityForm
		| ClassId::Civilopedia
		| ClassId::ContextMenu
		| ClassId::RightClickMenu
		| ClassId::Control
		| ClassId::Button
		| ClassId::CityProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::DebugWindow
		| ClassId::Demographics
		| ClassId::DiplomacyForm
		| ClassId::EraSplash
		| ClassId::EspionageState
		| ClassId::FileWindow
		| ClassId::GamespyConnecting
		| ClassId::GamespyStaging
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::DropList
		| ClassId::TaggedListBox
		| ClassId::CityList
		| ClassId::ImprovementsList
		| ClassId::ProductionList
		| ClassId::MainGui
		| ClassId::MainScreen
		| ClassId::MpFilters
		| ClassId::MpJoining
		| ClassId::MpLobby
		| ClassId::MpSession
		| ClassId::MpWaiting
		| ClassId::PalaceView
		| ClassId::PickerField
		| ClassId::PlayerSetup
		| ClassId::Popup
		| ClassId::GamePopup
		| ClassId::GameMenu
		| ClassId::HistoryBook
		| ClassId::MpWaitingPopup
		| ClassId::NoticePopup
		| ClassId::TutorialPopup
		| ClassId::PickerPopup
		| ClassId::ProgressWindow
		| ClassId::RadioList
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::Spaceship
		| ClassId::TextField
		| ClassId::TextFieldGroup
		| ClassId::TileInfo
		| ClassId::UnusedForm
		| ClassId::VictoryScreen
		| ClassId::VictoryStatus
		| ClassId::WonderSplash
		| ClassId::WondersScreen
		| ClassId::WorldSetup => Window::region_left_up(cx, id, a0, a1, a2),
		ClassId::PopupChoices => PopupChoices::region_left_up(cx, id, a0, a1, a2),
	}
}

/// `void alternate_left_up(uint32_t, uint32_t)`.
pub fn alternate_left_up(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: u32) {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::Form
		| ClassId::Advisor
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::ScienceAdvisor
		| ClassId::TechTree
		| ClassId::TradeAdvisor
		| ClassId::AdvisorsForm
		| ClassId::AerialView
		| ClassId::AudioPreferences
		| ClassId::CampaignScreen
		| ClassId::CheckBox
		| ClassId::ChoiceGrid
		| ClassId::CityForm
		| ClassId::Civilopedia
		| ClassId::ContextMenu
		| ClassId::RightClickMenu
		| ClassId::Control
		| ClassId::Button
		| ClassId::CityProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::DebugWindow
		| ClassId::Demographics
		| ClassId::DiplomacyForm
		| ClassId::EraSplash
		| ClassId::EspionageState
		| ClassId::FileWindow
		| ClassId::GamespyConnecting
		| ClassId::GamespyStaging
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::DropList
		| ClassId::TaggedListBox
		| ClassId::CityList
		| ClassId::ImprovementsList
		| ClassId::ProductionList
		| ClassId::MainGui
		| ClassId::MainScreen
		| ClassId::MpFilters
		| ClassId::MpJoining
		| ClassId::MpLobby
		| ClassId::MpSession
		| ClassId::MpWaiting
		| ClassId::PalaceView
		| ClassId::PickerField
		| ClassId::PlayerSetup
		| ClassId::Popup
		| ClassId::GamePopup
		| ClassId::GameMenu
		| ClassId::HistoryBook
		| ClassId::MpWaitingPopup
		| ClassId::NoticePopup
		| ClassId::TutorialPopup
		| ClassId::PickerPopup
		| ClassId::ProgressWindow
		| ClassId::RadioList
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::Spaceship
		| ClassId::TextField
		| ClassId::TextFieldGroup
		| ClassId::TileInfo
		| ClassId::UnusedForm
		| ClassId::VictoryScreen
		| ClassId::VictoryStatus
		| ClassId::WonderSplash
		| ClassId::WondersScreen
		| ClassId::WorldSetup => Window::alternate_left_up(cx, id, a0, a1),
		ClassId::PopupChoices => PopupChoices::alternate_left_up(cx, id, a0, a1),
	}
}

/// `uint32_t region_left_down(uint32_t, uint32_t, UiRect*)`.
pub fn region_left_down(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: u32, a2: &mut UiRect) -> u32 {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::Form
		| ClassId::Advisor
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::ScienceAdvisor
		| ClassId::TechTree
		| ClassId::TradeAdvisor
		| ClassId::AdvisorsForm
		| ClassId::AerialView
		| ClassId::AudioPreferences
		| ClassId::CampaignScreen
		| ClassId::CheckBox
		| ClassId::ChoiceGrid
		| ClassId::CityForm
		| ClassId::Civilopedia
		| ClassId::ContextMenu
		| ClassId::RightClickMenu
		| ClassId::Control
		| ClassId::Button
		| ClassId::CityProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::DebugWindow
		| ClassId::Demographics
		| ClassId::DiplomacyForm
		| ClassId::EraSplash
		| ClassId::EspionageState
		| ClassId::FileWindow
		| ClassId::GamespyConnecting
		| ClassId::GamespyStaging
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::DropList
		| ClassId::TaggedListBox
		| ClassId::CityList
		| ClassId::ImprovementsList
		| ClassId::ProductionList
		| ClassId::MainGui
		| ClassId::MainScreen
		| ClassId::MpFilters
		| ClassId::MpJoining
		| ClassId::MpLobby
		| ClassId::MpSession
		| ClassId::MpWaiting
		| ClassId::PalaceView
		| ClassId::PickerField
		| ClassId::PlayerSetup
		| ClassId::Popup
		| ClassId::GamePopup
		| ClassId::GameMenu
		| ClassId::HistoryBook
		| ClassId::MpWaitingPopup
		| ClassId::NoticePopup
		| ClassId::TutorialPopup
		| ClassId::PickerPopup
		| ClassId::ProgressWindow
		| ClassId::RadioList
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::Spaceship
		| ClassId::TextField
		| ClassId::TextFieldGroup
		| ClassId::TileInfo
		| ClassId::UnusedForm
		| ClassId::VictoryScreen
		| ClassId::VictoryStatus
		| ClassId::WonderSplash
		| ClassId::WondersScreen
		| ClassId::WorldSetup => Window::region_left_down(cx, id, a0, a1, a2),
		ClassId::PopupChoices => PopupChoices::region_left_down(cx, id, a0, a1, a2),
	}
}

/// `void alternate_left_down(uint32_t, uint32_t)`.
pub fn alternate_left_down(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: u32) {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::Form
		| ClassId::Advisor
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::ScienceAdvisor
		| ClassId::TechTree
		| ClassId::TradeAdvisor
		| ClassId::AdvisorsForm
		| ClassId::AerialView
		| ClassId::AudioPreferences
		| ClassId::CampaignScreen
		| ClassId::CheckBox
		| ClassId::ChoiceGrid
		| ClassId::CityForm
		| ClassId::Civilopedia
		| ClassId::ContextMenu
		| ClassId::RightClickMenu
		| ClassId::Control
		| ClassId::Button
		| ClassId::CityProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::DebugWindow
		| ClassId::Demographics
		| ClassId::DiplomacyForm
		| ClassId::EraSplash
		| ClassId::EspionageState
		| ClassId::FileWindow
		| ClassId::GamespyConnecting
		| ClassId::GamespyStaging
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::DropList
		| ClassId::TaggedListBox
		| ClassId::CityList
		| ClassId::ImprovementsList
		| ClassId::ProductionList
		| ClassId::MainGui
		| ClassId::MainScreen
		| ClassId::MpFilters
		| ClassId::MpJoining
		| ClassId::MpLobby
		| ClassId::MpSession
		| ClassId::MpWaiting
		| ClassId::PalaceView
		| ClassId::PickerField
		| ClassId::PlayerSetup
		| ClassId::Popup
		| ClassId::GamePopup
		| ClassId::GameMenu
		| ClassId::HistoryBook
		| ClassId::MpWaitingPopup
		| ClassId::NoticePopup
		| ClassId::TutorialPopup
		| ClassId::PickerPopup
		| ClassId::ProgressWindow
		| ClassId::RadioList
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::Spaceship
		| ClassId::TextField
		| ClassId::TextFieldGroup
		| ClassId::TileInfo
		| ClassId::UnusedForm
		| ClassId::VictoryScreen
		| ClassId::VictoryStatus
		| ClassId::WonderSplash
		| ClassId::WondersScreen
		| ClassId::WorldSetup => Window::alternate_left_down(cx, id, a0, a1),
		ClassId::PopupChoices => PopupChoices::alternate_left_down(cx, id, a0, a1),
	}
}

/// `uint32_t region_left_released(uint32_t, uint32_t, UiRect*)`.
pub fn region_left_released(
	cx: &mut UiCx<'_>,
	id: WindowId,
	a0: u32,
	a1: u32,
	a2: &mut UiRect,
) -> u32 {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::Form
		| ClassId::Advisor
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::ScienceAdvisor
		| ClassId::TechTree
		| ClassId::TradeAdvisor
		| ClassId::AdvisorsForm
		| ClassId::AerialView
		| ClassId::AudioPreferences
		| ClassId::CampaignScreen
		| ClassId::CheckBox
		| ClassId::ChoiceGrid
		| ClassId::CityForm
		| ClassId::Civilopedia
		| ClassId::ContextMenu
		| ClassId::RightClickMenu
		| ClassId::Control
		| ClassId::Button
		| ClassId::CityProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::DebugWindow
		| ClassId::Demographics
		| ClassId::DiplomacyForm
		| ClassId::EraSplash
		| ClassId::EspionageState
		| ClassId::FileWindow
		| ClassId::GamespyConnecting
		| ClassId::GamespyStaging
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::DropList
		| ClassId::TaggedListBox
		| ClassId::CityList
		| ClassId::ImprovementsList
		| ClassId::ProductionList
		| ClassId::MainGui
		| ClassId::MainScreen
		| ClassId::MpFilters
		| ClassId::MpJoining
		| ClassId::MpLobby
		| ClassId::MpSession
		| ClassId::MpWaiting
		| ClassId::PalaceView
		| ClassId::PickerField
		| ClassId::PlayerSetup
		| ClassId::Popup
		| ClassId::GamePopup
		| ClassId::GameMenu
		| ClassId::HistoryBook
		| ClassId::MpWaitingPopup
		| ClassId::NoticePopup
		| ClassId::TutorialPopup
		| ClassId::PickerPopup
		| ClassId::ProgressWindow
		| ClassId::RadioList
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::Spaceship
		| ClassId::TextField
		| ClassId::TextFieldGroup
		| ClassId::TileInfo
		| ClassId::UnusedForm
		| ClassId::VictoryScreen
		| ClassId::VictoryStatus
		| ClassId::WonderSplash
		| ClassId::WondersScreen
		| ClassId::WorldSetup => Window::region_left_released(cx, id, a0, a1, a2),
		ClassId::PopupChoices => PopupChoices::region_left_released(cx, id, a0, a1, a2),
	}
}

/// `uint32_t left_released(int32_t, int32_t)`.
pub fn left_released(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) -> u32 {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::Form
		| ClassId::Advisor
		| ClassId::CultureAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::ScienceAdvisor
		| ClassId::TechTree
		| ClassId::TradeAdvisor
		| ClassId::AdvisorsForm
		| ClassId::AudioPreferences
		| ClassId::CampaignScreen
		| ClassId::CheckBox
		| ClassId::CityForm
		| ClassId::Civilopedia
		| ClassId::Credits
		| ClassId::DebugWindow
		| ClassId::Demographics
		| ClassId::DiplomacyForm
		| ClassId::EraSplash
		| ClassId::EspionageState
		| ClassId::FileWindow
		| ClassId::GamespyConnecting
		| ClassId::GamespyStaging
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::DropList
		| ClassId::TaggedListBox
		| ClassId::CityList
		| ClassId::ImprovementsList
		| ClassId::ProductionList
		| ClassId::MpFilters
		| ClassId::MpJoining
		| ClassId::MpLobby
		| ClassId::MpSession
		| ClassId::MpWaiting
		| ClassId::PalaceView
		| ClassId::PickerField
		| ClassId::PlayerSetup
		| ClassId::Popup
		| ClassId::GamePopup
		| ClassId::GameMenu
		| ClassId::HistoryBook
		| ClassId::MpWaitingPopup
		| ClassId::NoticePopup
		| ClassId::TutorialPopup
		| ClassId::PickerPopup
		| ClassId::ProgressWindow
		| ClassId::RadioList
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::Spaceship
		| ClassId::TextFieldGroup
		| ClassId::TileInfo
		| ClassId::UnusedForm
		| ClassId::VictoryScreen
		| ClassId::VictoryStatus
		| ClassId::WonderSplash
		| ClassId::WondersScreen
		| ClassId::WorldSetup => Window::left_released(cx, id, a0, a1),
		ClassId::DomesticAdvisor => DomesticAdvisor::left_released(cx, id, a0, a1),
		ClassId::AerialView => AerialView::left_released(cx, id, a0, a1),
		ClassId::ChoiceGrid => ChoiceGrid::left_released(cx, id, a0, a1),
		ClassId::ContextMenu | ClassId::RightClickMenu => {
			ContextMenu::left_released(cx, id, a0, a1)
		}
		ClassId::Control
		| ClassId::Button
		| ClassId::CityProductionButton
		| ClassId::CommandButton => Control::left_released(cx, id, a0, a1),
		ClassId::PopupChoices => PopupChoices::left_released(cx, id, a0, a1),
		ClassId::MainGui => MainGui::left_released(cx, id, a0, a1),
		ClassId::MainScreen => MainScreen::left_released(cx, id, a0, a1),
		ClassId::ScrollBar => ScrollBar::left_released(cx, id, a0, a1),
		ClassId::TextField => TextField::left_released(cx, id, a0, a1),
	}
}

/// `void alternate_left_released(uint32_t, uint32_t)`.
pub fn alternate_left_released(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: u32) {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::Form
		| ClassId::Advisor
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::ScienceAdvisor
		| ClassId::TechTree
		| ClassId::TradeAdvisor
		| ClassId::AdvisorsForm
		| ClassId::AerialView
		| ClassId::AudioPreferences
		| ClassId::CampaignScreen
		| ClassId::CheckBox
		| ClassId::ChoiceGrid
		| ClassId::CityForm
		| ClassId::Civilopedia
		| ClassId::ContextMenu
		| ClassId::RightClickMenu
		| ClassId::Control
		| ClassId::Button
		| ClassId::CityProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::DebugWindow
		| ClassId::Demographics
		| ClassId::DiplomacyForm
		| ClassId::EraSplash
		| ClassId::EspionageState
		| ClassId::FileWindow
		| ClassId::GamespyConnecting
		| ClassId::GamespyStaging
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::DropList
		| ClassId::TaggedListBox
		| ClassId::CityList
		| ClassId::ImprovementsList
		| ClassId::ProductionList
		| ClassId::MainGui
		| ClassId::MainScreen
		| ClassId::MpFilters
		| ClassId::MpJoining
		| ClassId::MpLobby
		| ClassId::MpSession
		| ClassId::MpWaiting
		| ClassId::PalaceView
		| ClassId::PickerField
		| ClassId::PlayerSetup
		| ClassId::Popup
		| ClassId::GamePopup
		| ClassId::GameMenu
		| ClassId::HistoryBook
		| ClassId::MpWaitingPopup
		| ClassId::NoticePopup
		| ClassId::TutorialPopup
		| ClassId::PickerPopup
		| ClassId::ProgressWindow
		| ClassId::RadioList
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::Spaceship
		| ClassId::TextField
		| ClassId::TextFieldGroup
		| ClassId::TileInfo
		| ClassId::UnusedForm
		| ClassId::VictoryScreen
		| ClassId::VictoryStatus
		| ClassId::WonderSplash
		| ClassId::WondersScreen
		| ClassId::WorldSetup => Window::alternate_left_released(cx, id, a0, a1),
		ClassId::PopupChoices => PopupChoices::alternate_left_released(cx, id, a0, a1),
	}
}

/// `uint32_t region_right_double_click(uint32_t, uint32_t, UiRect*)`.
pub fn region_right_double_click(
	cx: &mut UiCx<'_>,
	id: WindowId,
	a0: u32,
	a1: u32,
	a2: &mut UiRect,
) -> u32 {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::Form
		| ClassId::Advisor
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::ScienceAdvisor
		| ClassId::TechTree
		| ClassId::TradeAdvisor
		| ClassId::AdvisorsForm
		| ClassId::AerialView
		| ClassId::AudioPreferences
		| ClassId::CampaignScreen
		| ClassId::CheckBox
		| ClassId::ChoiceGrid
		| ClassId::CityForm
		| ClassId::Civilopedia
		| ClassId::ContextMenu
		| ClassId::RightClickMenu
		| ClassId::Control
		| ClassId::Button
		| ClassId::CityProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::DebugWindow
		| ClassId::Demographics
		| ClassId::DiplomacyForm
		| ClassId::EraSplash
		| ClassId::EspionageState
		| ClassId::FileWindow
		| ClassId::GamespyConnecting
		| ClassId::GamespyStaging
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::DropList
		| ClassId::TaggedListBox
		| ClassId::CityList
		| ClassId::ImprovementsList
		| ClassId::ProductionList
		| ClassId::MainGui
		| ClassId::MainScreen
		| ClassId::MpFilters
		| ClassId::MpJoining
		| ClassId::MpLobby
		| ClassId::MpSession
		| ClassId::MpWaiting
		| ClassId::PalaceView
		| ClassId::PickerField
		| ClassId::PlayerSetup
		| ClassId::Popup
		| ClassId::GamePopup
		| ClassId::GameMenu
		| ClassId::HistoryBook
		| ClassId::MpWaitingPopup
		| ClassId::NoticePopup
		| ClassId::TutorialPopup
		| ClassId::PickerPopup
		| ClassId::ProgressWindow
		| ClassId::RadioList
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::Spaceship
		| ClassId::TextField
		| ClassId::TextFieldGroup
		| ClassId::TileInfo
		| ClassId::UnusedForm
		| ClassId::VictoryScreen
		| ClassId::VictoryStatus
		| ClassId::WonderSplash
		| ClassId::WondersScreen
		| ClassId::WorldSetup => Window::region_right_double_click(cx, id, a0, a1, a2),
		ClassId::PopupChoices => PopupChoices::region_right_double_click(cx, id, a0, a1, a2),
	}
}

/// `void right_double_click(uint32_t, uint32_t)` (slot 0x9c).
pub fn right_double_click(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: u32) {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::Form
		| ClassId::Advisor
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::ScienceAdvisor
		| ClassId::TechTree
		| ClassId::TradeAdvisor
		| ClassId::AdvisorsForm
		| ClassId::AerialView
		| ClassId::AudioPreferences
		| ClassId::CampaignScreen
		| ClassId::CheckBox
		| ClassId::CityForm
		| ClassId::Civilopedia
		| ClassId::ContextMenu
		| ClassId::RightClickMenu
		| ClassId::Control
		| ClassId::Button
		| ClassId::CityProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::DebugWindow
		| ClassId::Demographics
		| ClassId::DiplomacyForm
		| ClassId::EraSplash
		| ClassId::EspionageState
		| ClassId::FileWindow
		| ClassId::GamespyConnecting
		| ClassId::GamespyStaging
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::MainGui
		| ClassId::MainScreen
		| ClassId::MpFilters
		| ClassId::MpJoining
		| ClassId::MpLobby
		| ClassId::MpSession
		| ClassId::MpWaiting
		| ClassId::PalaceView
		| ClassId::PickerField
		| ClassId::PlayerSetup
		| ClassId::Popup
		| ClassId::GamePopup
		| ClassId::GameMenu
		| ClassId::HistoryBook
		| ClassId::MpWaitingPopup
		| ClassId::NoticePopup
		| ClassId::TutorialPopup
		| ClassId::PickerPopup
		| ClassId::ProgressWindow
		| ClassId::RadioList
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::Spaceship
		| ClassId::TextField
		| ClassId::TextFieldGroup
		| ClassId::TileInfo
		| ClassId::UnusedForm
		| ClassId::VictoryScreen
		| ClassId::VictoryStatus
		| ClassId::WonderSplash
		| ClassId::WondersScreen
		| ClassId::WorldSetup => Window::right_double_click(cx, id, a0, a1),
		ClassId::ChoiceGrid => ChoiceGrid::right_double_click(cx, id, a0, a1),
		ClassId::ListBox => ListBox::right_double_click(cx, id, a0, a1),
		ClassId::DropList => DropList::right_double_click(cx, id, a0, a1),
		ClassId::PopupChoices => PopupChoices::right_double_click(cx, id, a0, a1),
		ClassId::TaggedListBox
		| ClassId::CityList
		| ClassId::ImprovementsList
		| ClassId::ProductionList => TaggedListBox::right_double_click(cx, id, a0, a1),
	}
}

/// `void alternate_right_double_click(uint32_t, uint32_t)`.
pub fn alternate_right_double_click(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: u32) {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::Form
		| ClassId::Advisor
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::ScienceAdvisor
		| ClassId::TechTree
		| ClassId::TradeAdvisor
		| ClassId::AdvisorsForm
		| ClassId::AerialView
		| ClassId::AudioPreferences
		| ClassId::CampaignScreen
		| ClassId::CheckBox
		| ClassId::ChoiceGrid
		| ClassId::CityForm
		| ClassId::Civilopedia
		| ClassId::ContextMenu
		| ClassId::RightClickMenu
		| ClassId::Control
		| ClassId::Button
		| ClassId::CityProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::DebugWindow
		| ClassId::Demographics
		| ClassId::DiplomacyForm
		| ClassId::EraSplash
		| ClassId::EspionageState
		| ClassId::FileWindow
		| ClassId::GamespyConnecting
		| ClassId::GamespyStaging
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::DropList
		| ClassId::TaggedListBox
		| ClassId::CityList
		| ClassId::ImprovementsList
		| ClassId::ProductionList
		| ClassId::MainGui
		| ClassId::MainScreen
		| ClassId::MpFilters
		| ClassId::MpJoining
		| ClassId::MpLobby
		| ClassId::MpSession
		| ClassId::MpWaiting
		| ClassId::PalaceView
		| ClassId::PickerField
		| ClassId::PlayerSetup
		| ClassId::Popup
		| ClassId::GamePopup
		| ClassId::GameMenu
		| ClassId::HistoryBook
		| ClassId::MpWaitingPopup
		| ClassId::NoticePopup
		| ClassId::TutorialPopup
		| ClassId::PickerPopup
		| ClassId::ProgressWindow
		| ClassId::RadioList
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::Spaceship
		| ClassId::TextField
		| ClassId::TextFieldGroup
		| ClassId::TileInfo
		| ClassId::UnusedForm
		| ClassId::VictoryScreen
		| ClassId::VictoryStatus
		| ClassId::WonderSplash
		| ClassId::WondersScreen
		| ClassId::WorldSetup => Window::alternate_right_double_click(cx, id, a0, a1),
		ClassId::PopupChoices => PopupChoices::alternate_right_double_click(cx, id, a0, a1),
	}
}

/// `uint32_t region_right_up(uint32_t, uint32_t, UiRect*)`.
pub fn region_right_up(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: u32, a2: &mut UiRect) -> u32 {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::Form
		| ClassId::Advisor
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::ScienceAdvisor
		| ClassId::TechTree
		| ClassId::TradeAdvisor
		| ClassId::AdvisorsForm
		| ClassId::AerialView
		| ClassId::AudioPreferences
		| ClassId::CampaignScreen
		| ClassId::CheckBox
		| ClassId::ChoiceGrid
		| ClassId::CityForm
		| ClassId::Civilopedia
		| ClassId::ContextMenu
		| ClassId::RightClickMenu
		| ClassId::Control
		| ClassId::Button
		| ClassId::CityProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::DebugWindow
		| ClassId::Demographics
		| ClassId::DiplomacyForm
		| ClassId::EraSplash
		| ClassId::EspionageState
		| ClassId::FileWindow
		| ClassId::GamespyConnecting
		| ClassId::GamespyStaging
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::DropList
		| ClassId::TaggedListBox
		| ClassId::CityList
		| ClassId::ImprovementsList
		| ClassId::ProductionList
		| ClassId::MainGui
		| ClassId::MainScreen
		| ClassId::MpFilters
		| ClassId::MpJoining
		| ClassId::MpLobby
		| ClassId::MpSession
		| ClassId::MpWaiting
		| ClassId::PalaceView
		| ClassId::PickerField
		| ClassId::PlayerSetup
		| ClassId::Popup
		| ClassId::GamePopup
		| ClassId::GameMenu
		| ClassId::HistoryBook
		| ClassId::MpWaitingPopup
		| ClassId::NoticePopup
		| ClassId::TutorialPopup
		| ClassId::PickerPopup
		| ClassId::ProgressWindow
		| ClassId::RadioList
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::Spaceship
		| ClassId::TextField
		| ClassId::TextFieldGroup
		| ClassId::TileInfo
		| ClassId::UnusedForm
		| ClassId::VictoryScreen
		| ClassId::VictoryStatus
		| ClassId::WonderSplash
		| ClassId::WondersScreen
		| ClassId::WorldSetup => Window::region_right_up(cx, id, a0, a1, a2),
		ClassId::PopupChoices => PopupChoices::region_right_up(cx, id, a0, a1, a2),
	}
}

/// `void right_up(uint32_t, uint32_t)`.
pub fn right_up(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: u32) {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::Form
		| ClassId::Advisor
		| ClassId::ScienceAdvisor
		| ClassId::AudioPreferences
		| ClassId::CampaignScreen
		| ClassId::CheckBox
		| ClassId::Civilopedia
		| ClassId::ContextMenu
		| ClassId::RightClickMenu
		| ClassId::Credits
		| ClassId::DebugWindow
		| ClassId::Demographics
		| ClassId::EraSplash
		| ClassId::FileWindow
		| ClassId::GamespyConnecting
		| ClassId::GamespyStaging
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::DropList
		| ClassId::TaggedListBox
		| ClassId::CityList
		| ClassId::ProductionList
		| ClassId::MpFilters
		| ClassId::MpJoining
		| ClassId::MpLobby
		| ClassId::MpWaiting
		| ClassId::PickerField
		| ClassId::Popup
		| ClassId::GamePopup
		| ClassId::GameMenu
		| ClassId::HistoryBook
		| ClassId::MpWaitingPopup
		| ClassId::NoticePopup
		| ClassId::TutorialPopup
		| ClassId::PickerPopup
		| ClassId::ProgressWindow
		| ClassId::RadioList
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::Spaceship
		| ClassId::TextField
		| ClassId::TextFieldGroup
		| ClassId::TileInfo
		| ClassId::UnusedForm
		| ClassId::VictoryScreen
		| ClassId::VictoryStatus
		| ClassId::WondersScreen
		| ClassId::WorldSetup => Window::right_up(cx, id, a0, a1),
		ClassId::CultureAdvisor => CultureAdvisor::right_up(cx, id, a0, a1),
		ClassId::DomesticAdvisor => DomesticAdvisor::right_up(cx, id, a0, a1),
		ClassId::ForeignAdvisor => ForeignAdvisor::right_up(cx, id, a0, a1),
		ClassId::MilitaryAdvisor => MilitaryAdvisor::right_up(cx, id, a0, a1),
		ClassId::TechTree => TechTree::right_up(cx, id, a0, a1),
		ClassId::TradeAdvisor => TradeAdvisor::right_up(cx, id, a0, a1),
		ClassId::AdvisorsForm => AdvisorsForm::right_up(cx, id, a0, a1),
		ClassId::AerialView => AerialView::right_up(cx, id, a0, a1),
		ClassId::ChoiceGrid => ChoiceGrid::right_up(cx, id, a0, a1),
		ClassId::CityForm => CityForm::right_up(cx, id, a0, a1),
		ClassId::Control | ClassId::Button | ClassId::CommandButton => {
			Control::right_up(cx, id, a0, a1)
		}
		ClassId::CityProductionButton => CityProductionButton::right_up(cx, id, a0, a1),
		ClassId::DiplomacyForm => DiplomacyForm::right_up(cx, id, a0, a1),
		ClassId::EspionageState => EspionageState::right_up(cx, id, a0, a1),
		ClassId::PopupChoices => PopupChoices::right_up(cx, id, a0, a1),
		ClassId::ImprovementsList => ImprovementsList::right_up(cx, id, a0, a1),
		ClassId::MainGui => MainGui::right_up(cx, id, a0, a1),
		ClassId::MainScreen => MainScreen::right_up(cx, id, a0, a1),
		ClassId::MpSession => MpSession::right_up(cx, id, a0, a1),
		ClassId::PalaceView => PalaceView::right_up(cx, id, a0, a1),
		ClassId::PlayerSetup => PlayerSetup::right_up(cx, id, a0, a1),
		ClassId::WonderSplash => WonderSplash::right_up(cx, id, a0, a1),
	}
}

/// `void alternate_right_up(uint32_t, uint32_t)`.
pub fn alternate_right_up(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: u32) {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::Form
		| ClassId::Advisor
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::ScienceAdvisor
		| ClassId::TechTree
		| ClassId::TradeAdvisor
		| ClassId::AdvisorsForm
		| ClassId::AerialView
		| ClassId::AudioPreferences
		| ClassId::CampaignScreen
		| ClassId::CheckBox
		| ClassId::ChoiceGrid
		| ClassId::CityForm
		| ClassId::Civilopedia
		| ClassId::ContextMenu
		| ClassId::RightClickMenu
		| ClassId::Control
		| ClassId::Button
		| ClassId::CityProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::DebugWindow
		| ClassId::Demographics
		| ClassId::DiplomacyForm
		| ClassId::EraSplash
		| ClassId::EspionageState
		| ClassId::FileWindow
		| ClassId::GamespyConnecting
		| ClassId::GamespyStaging
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::DropList
		| ClassId::TaggedListBox
		| ClassId::CityList
		| ClassId::ImprovementsList
		| ClassId::ProductionList
		| ClassId::MainGui
		| ClassId::MainScreen
		| ClassId::MpFilters
		| ClassId::MpJoining
		| ClassId::MpLobby
		| ClassId::MpSession
		| ClassId::MpWaiting
		| ClassId::PalaceView
		| ClassId::PickerField
		| ClassId::PlayerSetup
		| ClassId::Popup
		| ClassId::GamePopup
		| ClassId::GameMenu
		| ClassId::HistoryBook
		| ClassId::MpWaitingPopup
		| ClassId::NoticePopup
		| ClassId::TutorialPopup
		| ClassId::PickerPopup
		| ClassId::ProgressWindow
		| ClassId::RadioList
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::Spaceship
		| ClassId::TextField
		| ClassId::TextFieldGroup
		| ClassId::TileInfo
		| ClassId::UnusedForm
		| ClassId::VictoryScreen
		| ClassId::VictoryStatus
		| ClassId::WonderSplash
		| ClassId::WondersScreen
		| ClassId::WorldSetup => Window::alternate_right_up(cx, id, a0, a1),
		ClassId::PopupChoices => PopupChoices::alternate_right_up(cx, id, a0, a1),
	}
}

/// `uint32_t region_right_down(uint32_t, uint32_t, UiRect*)`.
pub fn region_right_down(
	cx: &mut UiCx<'_>,
	id: WindowId,
	a0: u32,
	a1: u32,
	a2: &mut UiRect,
) -> u32 {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::Form
		| ClassId::Advisor
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::ScienceAdvisor
		| ClassId::TechTree
		| ClassId::TradeAdvisor
		| ClassId::AdvisorsForm
		| ClassId::AerialView
		| ClassId::AudioPreferences
		| ClassId::CampaignScreen
		| ClassId::CheckBox
		| ClassId::ChoiceGrid
		| ClassId::CityForm
		| ClassId::Civilopedia
		| ClassId::ContextMenu
		| ClassId::RightClickMenu
		| ClassId::Control
		| ClassId::Button
		| ClassId::CityProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::DebugWindow
		| ClassId::Demographics
		| ClassId::DiplomacyForm
		| ClassId::EraSplash
		| ClassId::EspionageState
		| ClassId::FileWindow
		| ClassId::GamespyConnecting
		| ClassId::GamespyStaging
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::DropList
		| ClassId::TaggedListBox
		| ClassId::CityList
		| ClassId::ImprovementsList
		| ClassId::ProductionList
		| ClassId::MainGui
		| ClassId::MainScreen
		| ClassId::MpFilters
		| ClassId::MpJoining
		| ClassId::MpLobby
		| ClassId::MpSession
		| ClassId::MpWaiting
		| ClassId::PalaceView
		| ClassId::PickerField
		| ClassId::PlayerSetup
		| ClassId::Popup
		| ClassId::GamePopup
		| ClassId::GameMenu
		| ClassId::HistoryBook
		| ClassId::MpWaitingPopup
		| ClassId::NoticePopup
		| ClassId::TutorialPopup
		| ClassId::PickerPopup
		| ClassId::ProgressWindow
		| ClassId::RadioList
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::Spaceship
		| ClassId::TextField
		| ClassId::TextFieldGroup
		| ClassId::TileInfo
		| ClassId::UnusedForm
		| ClassId::VictoryScreen
		| ClassId::VictoryStatus
		| ClassId::WonderSplash
		| ClassId::WondersScreen
		| ClassId::WorldSetup => Window::region_right_down(cx, id, a0, a1, a2),
		ClassId::PopupChoices => PopupChoices::region_right_down(cx, id, a0, a1, a2),
	}
}

/// `void right_down(uint32_t, uint32_t)` (slot 0x84).
pub fn right_down(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: u32) {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::Form
		| ClassId::Advisor
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::ScienceAdvisor
		| ClassId::TechTree
		| ClassId::TradeAdvisor
		| ClassId::AdvisorsForm
		| ClassId::AerialView
		| ClassId::AudioPreferences
		| ClassId::CampaignScreen
		| ClassId::CheckBox
		| ClassId::CityForm
		| ClassId::Civilopedia
		| ClassId::Control
		| ClassId::Button
		| ClassId::CityProductionButton
		| ClassId::CommandButton
		| ClassId::DebugWindow
		| ClassId::Demographics
		| ClassId::DiplomacyForm
		| ClassId::EraSplash
		| ClassId::EspionageState
		| ClassId::FileWindow
		| ClassId::GamespyConnecting
		| ClassId::GamespyStaging
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::MainGui
		| ClassId::MpFilters
		| ClassId::MpJoining
		| ClassId::MpLobby
		| ClassId::MpSession
		| ClassId::MpWaiting
		| ClassId::PalaceView
		| ClassId::PickerField
		| ClassId::PlayerSetup
		| ClassId::Popup
		| ClassId::GamePopup
		| ClassId::GameMenu
		| ClassId::HistoryBook
		| ClassId::MpWaitingPopup
		| ClassId::NoticePopup
		| ClassId::TutorialPopup
		| ClassId::PickerPopup
		| ClassId::ProgressWindow
		| ClassId::RadioList
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::TextField
		| ClassId::TextFieldGroup
		| ClassId::UnusedForm
		| ClassId::VictoryScreen
		| ClassId::VictoryStatus
		| ClassId::WonderSplash
		| ClassId::WondersScreen
		| ClassId::WorldSetup => Window::right_down(cx, id, a0, a1),
		ClassId::ChoiceGrid => ChoiceGrid::right_down(cx, id, a0, a1),
		ClassId::ContextMenu | ClassId::RightClickMenu => ContextMenu::right_down(cx, id, a0, a1),
		ClassId::Credits => Credits::right_down(cx, id, a0, a1),
		ClassId::ListBox => ListBox::right_down(cx, id, a0, a1),
		ClassId::DropList => DropList::right_down(cx, id, a0, a1),
		ClassId::PopupChoices => PopupChoices::right_down(cx, id, a0, a1),
		ClassId::TaggedListBox => TaggedListBox::right_down(cx, id, a0, a1),
		ClassId::CityList | ClassId::ProductionList => CityList::right_down(cx, id, a0, a1),
		ClassId::ImprovementsList => ImprovementsList::right_down(cx, id, a0, a1),
		ClassId::MainScreen => MainScreen::right_down(cx, id, a0, a1),
		ClassId::Spaceship => Spaceship::right_down(cx, id, a0, a1),
		ClassId::TileInfo => TileInfo::right_down(cx, id, a0, a1),
	}
}

/// `void alternate_right_down(uint32_t, uint32_t)`.
pub fn alternate_right_down(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: u32) {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::Form
		| ClassId::Advisor
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::ScienceAdvisor
		| ClassId::TechTree
		| ClassId::TradeAdvisor
		| ClassId::AdvisorsForm
		| ClassId::AerialView
		| ClassId::AudioPreferences
		| ClassId::CampaignScreen
		| ClassId::CheckBox
		| ClassId::ChoiceGrid
		| ClassId::CityForm
		| ClassId::Civilopedia
		| ClassId::ContextMenu
		| ClassId::RightClickMenu
		| ClassId::Control
		| ClassId::Button
		| ClassId::CityProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::DebugWindow
		| ClassId::Demographics
		| ClassId::DiplomacyForm
		| ClassId::EraSplash
		| ClassId::EspionageState
		| ClassId::FileWindow
		| ClassId::GamespyConnecting
		| ClassId::GamespyStaging
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::DropList
		| ClassId::TaggedListBox
		| ClassId::CityList
		| ClassId::ImprovementsList
		| ClassId::ProductionList
		| ClassId::MainGui
		| ClassId::MainScreen
		| ClassId::MpFilters
		| ClassId::MpJoining
		| ClassId::MpLobby
		| ClassId::MpSession
		| ClassId::MpWaiting
		| ClassId::PalaceView
		| ClassId::PickerField
		| ClassId::PlayerSetup
		| ClassId::Popup
		| ClassId::GamePopup
		| ClassId::GameMenu
		| ClassId::HistoryBook
		| ClassId::MpWaitingPopup
		| ClassId::NoticePopup
		| ClassId::TutorialPopup
		| ClassId::PickerPopup
		| ClassId::ProgressWindow
		| ClassId::RadioList
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::Spaceship
		| ClassId::TextField
		| ClassId::TextFieldGroup
		| ClassId::TileInfo
		| ClassId::UnusedForm
		| ClassId::VictoryScreen
		| ClassId::VictoryStatus
		| ClassId::WonderSplash
		| ClassId::WondersScreen
		| ClassId::WorldSetup => Window::alternate_right_down(cx, id, a0, a1),
		ClassId::PopupChoices => PopupChoices::alternate_right_down(cx, id, a0, a1),
	}
}

/// `uint32_t region_right_released(uint32_t, uint32_t, UiRect*)`.
pub fn region_right_released(
	cx: &mut UiCx<'_>,
	id: WindowId,
	a0: u32,
	a1: u32,
	a2: &mut UiRect,
) -> u32 {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::Form
		| ClassId::Advisor
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::ScienceAdvisor
		| ClassId::TechTree
		| ClassId::TradeAdvisor
		| ClassId::AdvisorsForm
		| ClassId::AerialView
		| ClassId::AudioPreferences
		| ClassId::CampaignScreen
		| ClassId::CheckBox
		| ClassId::ChoiceGrid
		| ClassId::CityForm
		| ClassId::Civilopedia
		| ClassId::ContextMenu
		| ClassId::RightClickMenu
		| ClassId::Control
		| ClassId::Button
		| ClassId::CityProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::DebugWindow
		| ClassId::Demographics
		| ClassId::DiplomacyForm
		| ClassId::EraSplash
		| ClassId::EspionageState
		| ClassId::FileWindow
		| ClassId::GamespyConnecting
		| ClassId::GamespyStaging
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::DropList
		| ClassId::TaggedListBox
		| ClassId::CityList
		| ClassId::ImprovementsList
		| ClassId::ProductionList
		| ClassId::MainGui
		| ClassId::MainScreen
		| ClassId::MpFilters
		| ClassId::MpJoining
		| ClassId::MpLobby
		| ClassId::MpSession
		| ClassId::MpWaiting
		| ClassId::PalaceView
		| ClassId::PickerField
		| ClassId::PlayerSetup
		| ClassId::Popup
		| ClassId::GamePopup
		| ClassId::GameMenu
		| ClassId::HistoryBook
		| ClassId::MpWaitingPopup
		| ClassId::NoticePopup
		| ClassId::TutorialPopup
		| ClassId::PickerPopup
		| ClassId::ProgressWindow
		| ClassId::RadioList
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::Spaceship
		| ClassId::TextField
		| ClassId::TextFieldGroup
		| ClassId::TileInfo
		| ClassId::UnusedForm
		| ClassId::VictoryScreen
		| ClassId::VictoryStatus
		| ClassId::WonderSplash
		| ClassId::WondersScreen
		| ClassId::WorldSetup => Window::region_right_released(cx, id, a0, a1, a2),
		ClassId::PopupChoices => PopupChoices::region_right_released(cx, id, a0, a1, a2),
	}
}

/// `void right_released(uint32_t, uint32_t)`.
pub fn right_released(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: u32) {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::Form
		| ClassId::Advisor
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::ScienceAdvisor
		| ClassId::TechTree
		| ClassId::TradeAdvisor
		| ClassId::AdvisorsForm
		| ClassId::AerialView
		| ClassId::AudioPreferences
		| ClassId::CampaignScreen
		| ClassId::CheckBox
		| ClassId::CityForm
		| ClassId::Civilopedia
		| ClassId::Control
		| ClassId::Button
		| ClassId::CityProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::DebugWindow
		| ClassId::Demographics
		| ClassId::DiplomacyForm
		| ClassId::EraSplash
		| ClassId::EspionageState
		| ClassId::FileWindow
		| ClassId::GamespyConnecting
		| ClassId::GamespyStaging
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::DropList
		| ClassId::TaggedListBox
		| ClassId::CityList
		| ClassId::ImprovementsList
		| ClassId::ProductionList
		| ClassId::MainGui
		| ClassId::MainScreen
		| ClassId::MpFilters
		| ClassId::MpJoining
		| ClassId::MpLobby
		| ClassId::MpSession
		| ClassId::MpWaiting
		| ClassId::PalaceView
		| ClassId::PickerField
		| ClassId::PlayerSetup
		| ClassId::Popup
		| ClassId::GamePopup
		| ClassId::GameMenu
		| ClassId::HistoryBook
		| ClassId::MpWaitingPopup
		| ClassId::NoticePopup
		| ClassId::TutorialPopup
		| ClassId::PickerPopup
		| ClassId::ProgressWindow
		| ClassId::RadioList
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::Spaceship
		| ClassId::TextField
		| ClassId::TextFieldGroup
		| ClassId::TileInfo
		| ClassId::UnusedForm
		| ClassId::VictoryScreen
		| ClassId::VictoryStatus
		| ClassId::WonderSplash
		| ClassId::WondersScreen
		| ClassId::WorldSetup => Window::right_released(cx, id, a0, a1),
		ClassId::ChoiceGrid => ChoiceGrid::right_released(cx, id, a0, a1),
		ClassId::ContextMenu | ClassId::RightClickMenu => {
			ContextMenu::right_released(cx, id, a0, a1)
		}
		ClassId::PopupChoices => PopupChoices::right_released(cx, id, a0, a1),
	}
}

/// `void alternate_right_released(uint32_t, uint32_t)`.
pub fn alternate_right_released(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: u32) {
	match cx.ui.windows.class(id) {
		ClassId::Window
		| ClassId::Form
		| ClassId::Advisor
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::ScienceAdvisor
		| ClassId::TechTree
		| ClassId::TradeAdvisor
		| ClassId::AdvisorsForm
		| ClassId::AerialView
		| ClassId::AudioPreferences
		| ClassId::CampaignScreen
		| ClassId::CheckBox
		| ClassId::ChoiceGrid
		| ClassId::CityForm
		| ClassId::Civilopedia
		| ClassId::ContextMenu
		| ClassId::RightClickMenu
		| ClassId::Control
		| ClassId::Button
		| ClassId::CityProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::DebugWindow
		| ClassId::Demographics
		| ClassId::DiplomacyForm
		| ClassId::EraSplash
		| ClassId::EspionageState
		| ClassId::FileWindow
		| ClassId::GamespyConnecting
		| ClassId::GamespyStaging
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::DropList
		| ClassId::TaggedListBox
		| ClassId::CityList
		| ClassId::ImprovementsList
		| ClassId::ProductionList
		| ClassId::MainGui
		| ClassId::MainScreen
		| ClassId::MpFilters
		| ClassId::MpJoining
		| ClassId::MpLobby
		| ClassId::MpSession
		| ClassId::MpWaiting
		| ClassId::PalaceView
		| ClassId::PickerField
		| ClassId::PlayerSetup
		| ClassId::Popup
		| ClassId::GamePopup
		| ClassId::GameMenu
		| ClassId::HistoryBook
		| ClassId::MpWaitingPopup
		| ClassId::NoticePopup
		| ClassId::TutorialPopup
		| ClassId::PickerPopup
		| ClassId::ProgressWindow
		| ClassId::RadioList
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::Spaceship
		| ClassId::TextField
		| ClassId::TextFieldGroup
		| ClassId::TileInfo
		| ClassId::UnusedForm
		| ClassId::VictoryScreen
		| ClassId::VictoryStatus
		| ClassId::WonderSplash
		| ClassId::WondersScreen
		| ClassId::WorldSetup => Window::alternate_right_released(cx, id, a0, a1),
		ClassId::PopupChoices => PopupChoices::alternate_right_released(cx, id, a0, a1),
	}
}

/// `void delete_owned(uint32_t)` (slot 0xc) of a form's surface.
pub fn delete_owned(cx: &mut UiCx<'_>, id: WindowId, flags: u32) {
	match cx.ui.windows.class(id) {
		ClassId::Form | ClassId::RemasterSettingsDialog => Form::delete_owned(cx, id, flags),
		ClassId::Advisor => Advisor::delete_owned(cx, id, flags),
		ClassId::CultureAdvisor => CultureAdvisor::delete_owned(cx, id, flags),
		ClassId::DomesticAdvisor => DomesticAdvisor::delete_owned(cx, id, flags),
		ClassId::ForeignAdvisor => ForeignAdvisor::delete_owned(cx, id, flags),
		ClassId::MilitaryAdvisor => MilitaryAdvisor::delete_owned(cx, id, flags),
		ClassId::ScienceAdvisor => ScienceAdvisor::delete_owned(cx, id, flags),
		ClassId::TechTree => TechTree::delete_owned(cx, id, flags),
		ClassId::TradeAdvisor => TradeAdvisor::delete_owned(cx, id, flags),
		ClassId::AdvisorsForm => AdvisorsForm::delete_owned(cx, id, flags),
		ClassId::AerialView => AerialView::delete_owned(cx, id, flags),
		ClassId::AudioPreferences => AudioPreferences::delete_owned(cx, id, flags),
		ClassId::CampaignScreen => CampaignScreen::delete_owned(cx, id, flags),
		ClassId::CheckBox => CheckBox::delete_owned(cx, id, flags),
		ClassId::ChoiceGrid => ChoiceGrid::delete_owned(cx, id, flags),
		ClassId::CityForm => CityForm::delete_owned(cx, id, flags),
		ClassId::Civilopedia => Civilopedia::delete_owned(cx, id, flags),
		ClassId::ContextMenu => ContextMenu::delete_owned(cx, id, flags),
		ClassId::RightClickMenu => RightClickMenu::delete_owned(cx, id, flags),
		ClassId::Control => Control::delete_owned(cx, id, flags),
		ClassId::Button | ClassId::CommandButton => Button::delete_owned(cx, id, flags),
		ClassId::CityProductionButton => CityProductionButton::delete_owned(cx, id, flags),
		ClassId::Credits => Credits::delete_owned(cx, id, flags),
		ClassId::DebugWindow => DebugWindow::delete_owned(cx, id, flags),
		ClassId::Demographics => Demographics::delete_owned(cx, id, flags),
		ClassId::DiplomacyForm => DiplomacyForm::delete_owned(cx, id, flags),
		ClassId::EraSplash => EraSplash::delete_owned(cx, id, flags),
		ClassId::EspionageState => EspionageState::delete_owned(cx, id, flags),
		ClassId::FileWindow => FileWindow::delete_owned(cx, id, flags),
		ClassId::GamespyConnecting => GamespyConnecting::delete_owned(cx, id, flags),
		ClassId::GamespyStaging => GamespyStaging::delete_owned(cx, id, flags),
		ClassId::Governor => Governor::delete_owned(cx, id, flags),
		ClassId::HallOfFame => HallOfFame::delete_owned(cx, id, flags),
		ClassId::ListBox => ListBox::delete_owned(cx, id, flags),
		ClassId::DropList => DropList::delete_owned(cx, id, flags),
		ClassId::PopupChoices => PopupChoices::delete_owned(cx, id, flags),
		ClassId::TaggedListBox => TaggedListBox::delete_owned(cx, id, flags),
		ClassId::CityList | ClassId::ImprovementsList | ClassId::ProductionList => {
			CityList::delete_owned(cx, id, flags)
		}
		ClassId::MainGui => MainGui::delete_owned(cx, id, flags),
		ClassId::MainScreen => MainScreen::delete_owned(cx, id, flags),
		ClassId::MpFilters => MpFilters::delete_owned(cx, id, flags),
		ClassId::MpJoining => MpJoining::delete_owned(cx, id, flags),
		ClassId::MpLobby => MpLobby::delete_owned(cx, id, flags),
		ClassId::MpSession => MpSession::delete_owned(cx, id, flags),
		ClassId::MpWaiting => MpWaiting::delete_owned(cx, id, flags),
		ClassId::PalaceView => PalaceView::delete_owned(cx, id, flags),
		ClassId::PickerField => PickerField::delete_owned(cx, id, flags),
		ClassId::PlayerSetup => PlayerSetup::delete_owned(cx, id, flags),
		ClassId::Popup => Popup::delete_owned(cx, id, flags),
		ClassId::GamePopup => GamePopup::delete_owned(cx, id, flags),
		ClassId::GameMenu => GameMenu::delete_owned(cx, id, flags),
		ClassId::HistoryBook => HistoryBook::delete_owned(cx, id, flags),
		ClassId::MpWaitingPopup => MpWaitingPopup::delete_owned(cx, id, flags),
		ClassId::NoticePopup => NoticePopup::delete_owned(cx, id, flags),
		ClassId::TutorialPopup => TutorialPopup::delete_owned(cx, id, flags),
		ClassId::PickerPopup => PickerPopup::delete_owned(cx, id, flags),
		ClassId::ProgressWindow => ProgressWindow::delete_owned(cx, id, flags),
		ClassId::RadioList => RadioList::delete_owned(cx, id, flags),
		ClassId::RankView => RankView::delete_owned(cx, id, flags),
		ClassId::ReplayScreen => ReplayScreen::delete_owned(cx, id, flags),
		ClassId::ScenarioScreen => ScenarioScreen::delete_owned(cx, id, flags),
		ClassId::ScrollBar => ScrollBar::delete_owned(cx, id, flags),
		ClassId::Spaceship => Spaceship::delete_owned(cx, id, flags),
		ClassId::TextField => TextField::delete_owned(cx, id, flags),
		ClassId::TextFieldGroup => TextFieldGroup::delete_owned(cx, id, flags),
		ClassId::TileInfo => TileInfo::delete_owned(cx, id, flags),
		ClassId::UnusedForm => UnusedForm::delete_owned(cx, id, flags),
		ClassId::VictoryScreen => VictoryScreen::delete_owned(cx, id, flags),
		ClassId::VictoryStatus => VictoryStatus::delete_owned(cx, id, flags),
		ClassId::WonderSplash => WonderSplash::delete_owned(cx, id, flags),
		ClassId::WondersScreen => WondersScreen::delete_owned(cx, id, flags),
		ClassId::WorldSetup => WorldSetup::delete_owned(cx, id, flags),
		class => not_derived(class, "Form"),
	}
}

/// `uint32_t make(int32_t, int32_t, int32_t, uint32_t)` (slot 0x0) of a form's surface.
pub fn make(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32, a2: i32, a3: u32) -> u32 {
	match cx.ui.windows.class(id) {
		ClassId::Form
		| ClassId::Advisor
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::ScienceAdvisor
		| ClassId::TechTree
		| ClassId::TradeAdvisor
		| ClassId::AdvisorsForm
		| ClassId::AerialView
		| ClassId::AudioPreferences
		| ClassId::CampaignScreen
		| ClassId::CheckBox
		| ClassId::ChoiceGrid
		| ClassId::CityForm
		| ClassId::Civilopedia
		| ClassId::ContextMenu
		| ClassId::RightClickMenu
		| ClassId::Control
		| ClassId::Button
		| ClassId::CityProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::DebugWindow
		| ClassId::Demographics
		| ClassId::DiplomacyForm
		| ClassId::EraSplash
		| ClassId::EspionageState
		| ClassId::FileWindow
		| ClassId::GamespyConnecting
		| ClassId::GamespyStaging
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::DropList
		| ClassId::TaggedListBox
		| ClassId::CityList
		| ClassId::ImprovementsList
		| ClassId::ProductionList
		| ClassId::MainGui
		| ClassId::MainScreen
		| ClassId::MpFilters
		| ClassId::MpJoining
		| ClassId::MpLobby
		| ClassId::MpSession
		| ClassId::MpWaiting
		| ClassId::PalaceView
		| ClassId::PickerField
		| ClassId::PlayerSetup
		| ClassId::Popup
		| ClassId::GamePopup
		| ClassId::GameMenu
		| ClassId::HistoryBook
		| ClassId::MpWaitingPopup
		| ClassId::NoticePopup
		| ClassId::TutorialPopup
		| ClassId::PickerPopup
		| ClassId::ProgressWindow
		| ClassId::RadioList
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::Spaceship
		| ClassId::TextField
		| ClassId::TextFieldGroup
		| ClassId::TileInfo
		| ClassId::UnusedForm
		| ClassId::VictoryScreen
		| ClassId::VictoryStatus
		| ClassId::WonderSplash
		| ClassId::WondersScreen
		| ClassId::WorldSetup => surface_make(cx, id, a0, a1, a2, a3),
		ClassId::PopupChoices => PopupChoices::make(cx, id, a0, a1, a2, a3),
		class => not_derived(class, "Form"),
	}
}

/// `uint32_t release()` (slot 0x8) of a form's surface.
pub fn release(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
	match cx.ui.windows.class(id) {
		ClassId::Form
		| ClassId::Advisor
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::ScienceAdvisor
		| ClassId::TechTree
		| ClassId::TradeAdvisor
		| ClassId::AdvisorsForm
		| ClassId::AerialView
		| ClassId::AudioPreferences
		| ClassId::CampaignScreen
		| ClassId::CheckBox
		| ClassId::ChoiceGrid
		| ClassId::CityForm
		| ClassId::Civilopedia
		| ClassId::ContextMenu
		| ClassId::RightClickMenu
		| ClassId::Control
		| ClassId::Button
		| ClassId::CityProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::DebugWindow
		| ClassId::Demographics
		| ClassId::DiplomacyForm
		| ClassId::EraSplash
		| ClassId::EspionageState
		| ClassId::FileWindow
		| ClassId::GamespyConnecting
		| ClassId::GamespyStaging
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::DropList
		| ClassId::TaggedListBox
		| ClassId::CityList
		| ClassId::ImprovementsList
		| ClassId::ProductionList
		| ClassId::MainGui
		| ClassId::MainScreen
		| ClassId::MpFilters
		| ClassId::MpJoining
		| ClassId::MpLobby
		| ClassId::MpSession
		| ClassId::MpWaiting
		| ClassId::PalaceView
		| ClassId::PickerField
		| ClassId::PlayerSetup
		| ClassId::Popup
		| ClassId::GamePopup
		| ClassId::GameMenu
		| ClassId::HistoryBook
		| ClassId::MpWaitingPopup
		| ClassId::NoticePopup
		| ClassId::TutorialPopup
		| ClassId::PickerPopup
		| ClassId::ProgressWindow
		| ClassId::RadioList
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::Spaceship
		| ClassId::TextField
		| ClassId::TextFieldGroup
		| ClassId::TileInfo
		| ClassId::UnusedForm
		| ClassId::VictoryScreen
		| ClassId::VictoryStatus
		| ClassId::WonderSplash
		| ClassId::WondersScreen
		| ClassId::WorldSetup => surface_release(cx, id),
		ClassId::PopupChoices => PopupChoices::release(cx, id),
		class => not_derived(class, "Form"),
	}
}

/// `void draw_caption(const char*, Surface*)` of a form's surface.
pub fn draw_caption(cx: &mut UiCx<'_>, id: WindowId, a0: &[u8], a1: SurfaceAt) {
	match cx.ui.windows.class(id) {
		ClassId::Form
		| ClassId::Advisor
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::ScienceAdvisor
		| ClassId::TechTree
		| ClassId::TradeAdvisor
		| ClassId::AdvisorsForm
		| ClassId::AerialView
		| ClassId::AudioPreferences
		| ClassId::CampaignScreen
		| ClassId::CheckBox
		| ClassId::ChoiceGrid
		| ClassId::CityForm
		| ClassId::Civilopedia
		| ClassId::ContextMenu
		| ClassId::RightClickMenu
		| ClassId::Control
		| ClassId::Button
		| ClassId::CityProductionButton
		| ClassId::CommandButton
		| ClassId::Credits
		| ClassId::DebugWindow
		| ClassId::Demographics
		| ClassId::DiplomacyForm
		| ClassId::EraSplash
		| ClassId::EspionageState
		| ClassId::FileWindow
		| ClassId::GamespyConnecting
		| ClassId::GamespyStaging
		| ClassId::Governor
		| ClassId::HallOfFame
		| ClassId::ListBox
		| ClassId::DropList
		| ClassId::TaggedListBox
		| ClassId::CityList
		| ClassId::ImprovementsList
		| ClassId::ProductionList
		| ClassId::MainGui
		| ClassId::MainScreen
		| ClassId::MpFilters
		| ClassId::MpJoining
		| ClassId::MpLobby
		| ClassId::MpSession
		| ClassId::MpWaiting
		| ClassId::PalaceView
		| ClassId::PickerField
		| ClassId::PlayerSetup
		| ClassId::Popup
		| ClassId::GamePopup
		| ClassId::GameMenu
		| ClassId::HistoryBook
		| ClassId::MpWaitingPopup
		| ClassId::NoticePopup
		| ClassId::TutorialPopup
		| ClassId::PickerPopup
		| ClassId::ProgressWindow
		| ClassId::RadioList
		| ClassId::RankView
		| ClassId::RemasterSettingsDialog
		| ClassId::ReplayScreen
		| ClassId::ScenarioScreen
		| ClassId::ScrollBar
		| ClassId::Spaceship
		| ClassId::TextField
		| ClassId::TextFieldGroup
		| ClassId::TileInfo
		| ClassId::UnusedForm
		| ClassId::VictoryScreen
		| ClassId::VictoryStatus
		| ClassId::WonderSplash
		| ClassId::WondersScreen
		| ClassId::WorldSetup => Form::draw_caption(cx, id, a0, a1),
		ClassId::PopupChoices => PopupChoices::draw_caption(cx, id, a0, a1),
		class => not_derived(class, "Form"),
	}
}

/// `void free_art()` of a window derived from `Advisor`.
pub fn free_art(cx: &mut UiCx<'_>, id: WindowId) {
	match cx.ui.windows.class(id) {
		ClassId::Advisor
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::ScienceAdvisor
		| ClassId::TradeAdvisor => Advisor::free_art(cx, id),
		ClassId::TechTree => TechTree::free_art(cx, id),
		class => not_derived(class, "Advisor"),
	}
}

/// `void load_art()` of a window derived from `Advisor`.
pub fn load_art(cx: &mut UiCx<'_>, id: WindowId) {
	match cx.ui.windows.class(id) {
		ClassId::Advisor
		| ClassId::CultureAdvisor
		| ClassId::DomesticAdvisor
		| ClassId::ForeignAdvisor
		| ClassId::MilitaryAdvisor
		| ClassId::ScienceAdvisor
		| ClassId::TradeAdvisor => Advisor::load_art(cx, id),
		ClassId::TechTree => TechTree::load_art(cx, id),
		class => not_derived(class, "Advisor"),
	}
}

/// `int32_t kind()` of a window derived from `Advisor`.
pub fn kind(cx: &mut UiCx<'_>, id: WindowId) -> i32 {
	match cx.ui.windows.class(id) {
		ClassId::Advisor => Advisor::kind(cx, id),
		ClassId::CultureAdvisor => CultureAdvisor::kind(cx, id),
		ClassId::DomesticAdvisor => DomesticAdvisor::kind(cx, id),
		ClassId::ForeignAdvisor => ForeignAdvisor::kind(cx, id),
		ClassId::MilitaryAdvisor => MilitaryAdvisor::kind(cx, id),
		ClassId::ScienceAdvisor => ScienceAdvisor::kind(cx, id),
		ClassId::TechTree => TechTree::kind(cx, id),
		ClassId::TradeAdvisor => TradeAdvisor::kind(cx, id),
		class => not_derived(class, "Advisor"),
	}
}

/// `uint8_t may_close()` of a window derived from `Advisor`.
pub fn may_close(cx: &mut UiCx<'_>, id: WindowId) -> u8 {
	match cx.ui.windows.class(id) {
		ClassId::Advisor | ClassId::ScienceAdvisor => Advisor::may_close(cx, id),
		ClassId::CultureAdvisor => CultureAdvisor::may_close(cx, id),
		ClassId::DomesticAdvisor => DomesticAdvisor::may_close(cx, id),
		ClassId::ForeignAdvisor => ForeignAdvisor::may_close(cx, id),
		ClassId::MilitaryAdvisor => MilitaryAdvisor::may_close(cx, id),
		ClassId::TechTree => TechTree::may_close(cx, id),
		ClassId::TradeAdvisor => TradeAdvisor::may_close(cx, id),
		class => not_derived(class, "Advisor"),
	}
}

/// `uint8_t show_self()` of a window derived from `Advisor`.
pub fn show_self(cx: &mut UiCx<'_>, id: WindowId) -> u8 {
	match cx.ui.windows.class(id) {
		ClassId::Advisor => Advisor::show_self(cx, id),
		ClassId::CultureAdvisor => CultureAdvisor::show_self(cx, id),
		ClassId::DomesticAdvisor => DomesticAdvisor::show_self(cx, id),
		ClassId::ForeignAdvisor => ForeignAdvisor::show_self(cx, id),
		ClassId::MilitaryAdvisor => MilitaryAdvisor::show_self(cx, id),
		ClassId::ScienceAdvisor => ScienceAdvisor::show_self(cx, id),
		ClassId::TechTree => TechTree::show_self(cx, id),
		ClassId::TradeAdvisor => TradeAdvisor::show_self(cx, id),
		class => not_derived(class, "Advisor"),
	}
}

/// `void leave(uint8_t)` of a window derived from `DiplomacyForm`.
pub fn leave(cx: &mut UiCx<'_>, id: WindowId, a0: u8) {
	match cx.ui.windows.class(id) {
		ClassId::DiplomacyForm => DiplomacyForm::leave(cx, id, a0 != 0),
		class => not_derived(class, "DiplomacyForm"),
	}
}

/// `void draw_row(int32_t)` of a window derived from `ListBox`.
pub fn draw_row(cx: &mut UiCx<'_>, id: WindowId, a0: i32) {
	match cx.ui.windows.class(id) {
		ClassId::ListBox | ClassId::DropList | ClassId::PopupChoices => {
			ListBox::draw_row(cx, id, a0)
		}
		ClassId::TaggedListBox
		| ClassId::CityList
		| ClassId::ImprovementsList
		| ClassId::ProductionList => TaggedListBox::draw_row(cx, id, a0),
		class => not_derived(class, "ListBox"),
	}
}

/// `void refresh_answer()` of a window derived from `Popup`.
pub fn refresh_answer(cx: &mut UiCx<'_>, id: WindowId) {
	match cx.ui.windows.class(id) {
		ClassId::Popup | ClassId::PickerPopup => Popup::refresh_answer(cx, id),
		ClassId::GamePopup
		| ClassId::GameMenu
		| ClassId::HistoryBook
		| ClassId::MpWaitingPopup
		| ClassId::NoticePopup
		| ClassId::TutorialPopup => GamePopup::refresh_answer(cx, id),
		class => not_derived(class, "Popup"),
	}
}

/// `uint32_t prepare_to_show()` of a window derived from `Popup`.
pub fn prepare_to_show(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
	match cx.ui.windows.class(id) {
		ClassId::Popup
		| ClassId::GamePopup
		| ClassId::GameMenu
		| ClassId::HistoryBook
		| ClassId::MpWaitingPopup
		| ClassId::NoticePopup
		| ClassId::TutorialPopup
		| ClassId::PickerPopup => Popup::prepare_to_show(cx, id),
		class => not_derived(class, "Popup"),
	}
}

/// `void layout_window()` of a window derived from `Popup`.
pub fn layout_window(cx: &mut UiCx<'_>, id: WindowId) {
	match cx.ui.windows.class(id) {
		ClassId::Popup
		| ClassId::GamePopup
		| ClassId::GameMenu
		| ClassId::HistoryBook
		| ClassId::MpWaitingPopup
		| ClassId::NoticePopup
		| ClassId::TutorialPopup
		| ClassId::PickerPopup => Popup::layout_window(cx, id),
		class => not_derived(class, "Popup"),
	}
}

/// `void window_created()` of a window derived from `Popup`.
pub fn window_created(cx: &mut UiCx<'_>, id: WindowId) {
	match cx.ui.windows.class(id) {
		ClassId::Popup
		| ClassId::GamePopup
		| ClassId::GameMenu
		| ClassId::HistoryBook
		| ClassId::MpWaitingPopup
		| ClassId::NoticePopup
		| ClassId::TutorialPopup
		| ClassId::PickerPopup => Popup::window_created(cx, id),
		class => not_derived(class, "Popup"),
	}
}

/// `void position_buttons(int32_t*, int32_t*, uint32_t*)` of a window derived from `Popup`.
pub fn position_buttons(cx: &mut UiCx<'_>, id: WindowId, a0: &mut i32, a1: &mut i32, a2: &mut u32) {
	match cx.ui.windows.class(id) {
		ClassId::Popup | ClassId::PickerPopup => Popup::position_buttons(cx, id, a0, a1, a2),
		ClassId::GamePopup
		| ClassId::GameMenu
		| ClassId::HistoryBook
		| ClassId::MpWaitingPopup
		| ClassId::NoticePopup
		| ClassId::TutorialPopup => GamePopup::position_buttons(cx, id, a0, a1, a2),
		class => not_derived(class, "Popup"),
	}
}

/// `uint32_t can_show()` of a window derived from `Popup`.
pub fn can_show(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
	match cx.ui.windows.class(id) {
		ClassId::Popup | ClassId::PickerPopup => Popup::can_show(cx, id),
		ClassId::GamePopup
		| ClassId::GameMenu
		| ClassId::HistoryBook
		| ClassId::MpWaitingPopup
		| ClassId::NoticePopup
		| ClassId::TutorialPopup => GamePopup::can_show(cx, id),
		class => not_derived(class, "Popup"),
	}
}

/// `uint32_t draw_background()` of a window derived from `Popup`.
pub fn draw_background(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
	match cx.ui.windows.class(id) {
		ClassId::Popup
		| ClassId::GamePopup
		| ClassId::GameMenu
		| ClassId::HistoryBook
		| ClassId::MpWaitingPopup
		| ClassId::NoticePopup
		| ClassId::TutorialPopup
		| ClassId::PickerPopup => Popup::draw_background(cx, id),
		class => not_derived(class, "Popup"),
	}
}

/// `void layout_buttons()` of a window derived from `Popup`.
pub fn layout_buttons(cx: &mut UiCx<'_>, id: WindowId) {
	match cx.ui.windows.class(id) {
		ClassId::Popup
		| ClassId::GamePopup
		| ClassId::GameMenu
		| ClassId::HistoryBook
		| ClassId::MpWaitingPopup
		| ClassId::NoticePopup
		| ClassId::TutorialPopup
		| ClassId::PickerPopup => Popup::layout_buttons(cx, id),
		class => not_derived(class, "Popup"),
	}
}

/// `void finish_layout()` of a window derived from `Popup`.
pub fn finish_layout(cx: &mut UiCx<'_>, id: WindowId) {
	match cx.ui.windows.class(id) {
		ClassId::Popup | ClassId::PickerPopup => Popup::finish_layout(cx, id),
		ClassId::GamePopup
		| ClassId::GameMenu
		| ClassId::HistoryBook
		| ClassId::MpWaitingPopup
		| ClassId::NoticePopup
		| ClassId::TutorialPopup => GamePopup::finish_layout(cx, id),
		class => not_derived(class, "Popup"),
	}
}

/// `void reset_contents()` of a window derived from `Popup`.
pub fn reset_contents(cx: &mut UiCx<'_>, id: WindowId) {
	match cx.ui.windows.class(id) {
		ClassId::Popup | ClassId::PickerPopup => Popup::reset_contents(cx, id),
		ClassId::GamePopup | ClassId::GameMenu | ClassId::HistoryBook | ClassId::MpWaitingPopup => {
			GamePopup::reset_contents(cx, id)
		}
		ClassId::NoticePopup => NoticePopup::reset_contents(cx, id),
		ClassId::TutorialPopup => TutorialPopup::reset_contents(cx, id),
		class => not_derived(class, "Popup"),
	}
}

/// `void begin_contents()` of a window derived from `Popup`.
pub fn begin_contents(cx: &mut UiCx<'_>, id: WindowId) {
	match cx.ui.windows.class(id) {
		ClassId::Popup | ClassId::PickerPopup => Popup::begin_contents(cx, id),
		ClassId::GamePopup
		| ClassId::GameMenu
		| ClassId::HistoryBook
		| ClassId::MpWaitingPopup
		| ClassId::NoticePopup
		| ClassId::TutorialPopup => GamePopup::begin_contents(cx, id),
		class => not_derived(class, "Popup"),
	}
}

/// `uint32_t read_directive(char*)` (slot 0x1ac) of a window derived from `Popup`.
pub fn read_directive(cx: &mut UiCx<'_>, id: WindowId, a0: &[u8]) -> u32 {
	match cx.ui.windows.class(id) {
		ClassId::Popup | ClassId::PickerPopup => Popup::read_directive(cx, id, a0),
		ClassId::GamePopup
		| ClassId::GameMenu
		| ClassId::HistoryBook
		| ClassId::MpWaitingPopup
		| ClassId::NoticePopup
		| ClassId::TutorialPopup => GamePopup::read_directive(cx, id, a0),
		class => not_derived(class, "Popup"),
	}
}

/// `int32_t set_script_text(const char*, const char*, int32_t, const char*, uint32_t, Window*)` of a window derived from `Popup`.
pub fn set_script_text(
	cx: &mut UiCx<'_>,
	id: WindowId,
	a0: &[u8],
	a1: &[u8],
	a2: i32,
	a3: Option<&[u8]>,
	a4: u32,
	a5: Option<WindowId>,
) -> i32 {
	match cx.ui.windows.class(id) {
		ClassId::Popup | ClassId::PickerPopup => {
			Popup::set_script_text(cx, id, a0, a1, a2, a3, a4, a5)
		}
		ClassId::GamePopup
		| ClassId::GameMenu
		| ClassId::HistoryBook
		| ClassId::MpWaitingPopup
		| ClassId::NoticePopup
		| ClassId::TutorialPopup => GamePopup::set_script_text(cx, id, a0, a1, a2, a3, a4, a5),
		class => not_derived(class, "Popup"),
	}
}

/// `int32_t attach_to(Window*, int32_t, int32_t, uint32_t)` (slot 0x4) of a window's list part.
pub fn attach_to(
	cx: &mut UiCx<'_>,
	id: WindowId,
	a0: Option<WindowId>,
	a1: i32,
	a2: i32,
	a3: u32,
) -> i32 {
	match cx.ui.windows.class(id) {
		ClassId::CheckBox => CheckBox::attach_to(cx, id, a0, a1, a2, a3),
		ClassId::ChoiceGrid => ChoiceGrid::attach_to(cx, id, a0, a1, a2, a3),
		ClassId::ListBox => ListBox::attach_to(cx, id, a0, a1, a2, a3),
		ClassId::DropList => DropList::attach_to(cx, id, a0, a1, a2, a3),
		ClassId::PopupChoices => PopupChoices::attach_to(cx, id, a0, a1, a2, a3),
		ClassId::TaggedListBox
		| ClassId::CityList
		| ClassId::ImprovementsList
		| ClassId::ProductionList => TaggedListBox::attach_to(cx, id, a0, a1, a2, a3),
		ClassId::RadioList => RadioList::attach_to(cx, id, a0, a1, a2, a3),
		ClassId::TextFieldGroup => TextFieldGroup::attach_to(cx, id, a0, a1, a2, a3),
		class => not_derived(class, "ListBoxBase"),
	}
}

/// A form's surface's slot 0 where the class keeps the engine surface's
/// (Surface::make, `slot_init` with a kind of 0).
fn surface_make(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32, a2: i32, a3: u32) -> u32 {
	cx.with_surface(SurfaceAt::Form(id), |calls, surface| {
		Surface::make(surface, calls, a0, a1, a2, a3)
	})
}

/// A form's surface's slot 2 where the class keeps the engine surface's
/// (Surface::release).
fn surface_release(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
	let surface = &mut cx.ui.windows.part_mut::<Form>(id).surface;
	Surface::release(surface, cx.es)
}
