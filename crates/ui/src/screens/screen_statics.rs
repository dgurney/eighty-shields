//! The screens' static objects' constructors, which the application's
//! start-up runs before WinMain in the C runtime's order, among the other
//! owners', and the exit destructors they register; the constructors and
//! destructors that the file defines of the classes whose objects they
//! are; the advisors' resets for a game. The TUTR record's own part of the
//! tutorial's constructor and its destructor are the rules' crate's
//! (`civ3_game::ui::screens::screen_statics`).
//!
//! Each object is an entry of the window arena, or of the engine's arena
//! of its kind, made zero-filled with the interface's state; its
//! constructor constructs it there and registers its destructor with the
//! interface's exit destroyers (`window_statics::at_exit`).

use civ3_engine::flc::{Sprite, SpriteRef};
use civ3_engine::pcx::Buffer;
use civ3_engine::regions::WindowId;
use civ3_engine::timer::EngineTimer;
use civ3_engine::ui::name_list::NameList;
use civ3_game::tutorial::Civ3Tutorial;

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
use crate::check_box::CheckBox;
use crate::civilopedia::Civilopedia;
use crate::controls::FlatButton;
use crate::controls::button_input::set_class;
use crate::controls::list_part::name_list_construct;
use crate::credits::Credits;
use crate::diplomacy_form::DiplomacyWindow;
use crate::dispatch;
use crate::engine::form::GraphicWindow;
use crate::engine::window::window_statics::{ExitDestroyer, at_exit};
use crate::era_splash::EraSplash;
use crate::game_menu::MainMenu;
use crate::game_popup::{AdvisorMessagePopup, TutorialPopup};
use crate::hall_of_fame_screen::{CampaignRecordWindow, HallOfFame};
use crate::history_book::{GreatBooksPopup, GreatBooksPopupEntry};
use crate::list_box::ListBox;
use crate::main_screen::Console;
use crate::map_view::MiniMap;
use crate::palace_view::PalaceView;
use crate::picker::ComboBox;
use crate::popup::GamePopup;
use crate::popup::popup::popup_form;
use crate::radio_list::RadioButton;
use crate::replay_screen::ReplayScreen;
use crate::screen_statics::{Civ3PullDown, FinancesAdvisor, TileStatsWindow};
use crate::state::UiCx;
use crate::windows::Held;
use crate::wonder_splash::WonderSplash;

/// The screens' statics' exit destructors, by their original functions.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum ScreenStatic {
	CivilopediaDestroy,
	CivilopediaCoversDestroy,
	AdvisorsDestroy,
	CampaignRecordWindowDestroy,
	ConsoleDestroy,
	MenuUnitItemsDestroy,
	CreditsDestroy,
	CultureAdvisorDestroy,
	DemographicsDestroy,
	DomesticAdvisorDestroy,
	EraSplashDestroy,
	EspionageScreenDestroy,
	FinancesAdvisorDestroy,
	ForeignAdvisorDestroy,
	MainMenuDestroy,
	MilitaryAdvisorDestroy,
	PalaceViewDestroy,
	ReplayScreenDestroy,
	SorenAdvisorDestroy,
	SpaceShipViewDestroy,
	TileStatsWindowDestroy,
	TradeAdvisorDestroy,
	TutorialDestroy,
	WonderMovieDestroy,
	WonderWindowDestroy,
	PopupFormDestroy,
	UnusedGamePopupADestroy,
	UnusedGamePopupBDestroy,
	StealthTargetPopupDestroy,
	TelepadPopupDestroy,
	UnitSelectionPopupDestroy,
	/// unused_popup_sprite_<k>_destroy, of the 22 sprites.
	UnusedPopupSpriteDestroy(u8),
	ScenarioPaneMiddleDestroy,
	ScenarioBackgroundDestroy,
	ScenarioPaneBottomDestroy,
	ScenarioPaneBottomLeftDestroy,
	ScenarioPaneBottomRightDestroy,
	ScenarioPaneLeftDestroy,
	ScenarioPaneRightDestroy,
	ScenarioPaneTopDestroy,
	ScenarioPaneTopLeftDestroy,
	ScenarioPaneTopRightDestroy,
	ScenarioIconBicDestroy,
	ScenarioIconBixDestroy,
	ScenarioIconFileDestroy,
	ScenarioListBicDestroy,
	ScenarioListBixDestroy,
	ScenarioListBiqDestroy,
	Civ3PullDownDestroy,
	AdvisorMessagePopupDestroy,
	GreatBooksPopupDestroy,
	HallOfFameDestroy,
	DiplomacyWindowDestroy,
	/// Conquests!' list of scenarios' (`screens::scenario_screen`), which
	/// its search's first call registers.
	ConquestsScenarioListDestroy,
}

impl ScreenStatic {
	pub fn destroy(self, cx: &mut UiCx<'_>) {
		use ScreenStatic as S;
		match self {
			S::CivilopediaDestroy => civilopedia_destroy(cx),
			S::CivilopediaCoversDestroy => {
				civilopedia_covers_destroy(cx);
			}
			S::AdvisorsDestroy => advisors_destroy(cx),
			S::CampaignRecordWindowDestroy => {
				campaign_screen_destroy(cx);
			}
			S::ConsoleDestroy => crate::main::main_screen_view::main_screen_destroy(cx),
			S::MenuUnitItemsDestroy => {
				crate::controls::menu_unit_items::menu_unit_items_destroy(cx);
			}
			S::CreditsDestroy => {
				credits_destroy(cx);
			}
			S::CultureAdvisorDestroy => {
				culture_advisor_destroy(cx);
			}
			S::DemographicsDestroy => {
				demographics_destroy(cx);
			}
			S::DomesticAdvisorDestroy => {
				domestic_advisor_destroy(cx);
			}
			S::EraSplashDestroy => {
				era_splash_destroy(cx);
			}
			S::EspionageScreenDestroy => {
				espionage_screen_destroy(cx);
			}
			S::FinancesAdvisorDestroy => {
				finances_advisor_destroy(cx);
			}
			S::ForeignAdvisorDestroy => {
				foreign_advisor_destroy(cx);
			}
			S::MainMenuDestroy => {
				game_menu_destroy(cx);
			}
			S::MilitaryAdvisorDestroy => {
				military_advisor_destroy(cx);
			}
			S::PalaceViewDestroy => crate::screens::palace_view::palace_view_destroy(cx),
			S::ReplayScreenDestroy => {
				replay_screen_destroy(cx);
			}
			S::SorenAdvisorDestroy => {
				soren_advisor_destroy(cx);
			}
			S::SpaceShipViewDestroy => {
				spaceship_screen_destroy(cx);
			}
			S::TileStatsWindowDestroy => {
				tile_info_destroy(cx);
			}
			S::TradeAdvisorDestroy => {
				trade_advisor_destroy(cx);
			}
			S::TutorialDestroy => {
				tutorial_destroy(cx);
			}
			S::WonderMovieDestroy => {
				wonder_movie_destroy(cx);
			}
			S::WonderWindowDestroy => {
				wonders_screen_destroy(cx);
			}
			S::PopupFormDestroy => {
				popup_form_destroy(cx);
			}
			S::UnusedGamePopupADestroy => {
				crate::main::main_screen_slots::unused_game_popup_a_destroy(cx)
			}
			S::UnusedGamePopupBDestroy => {
				crate::main::main_screen_slots::unused_game_popup_b_destroy(cx)
			}
			S::StealthTargetPopupDestroy => stealth_target_popup_destroy(cx),
			S::TelepadPopupDestroy => telepad_popup_destroy(cx),
			S::UnitSelectionPopupDestroy => unit_selection_popup_destroy(cx),
			S::UnusedPopupSpriteDestroy(k) => {
				unused_popup_sprite_destroy(cx, k as usize);
			}
			S::ScenarioPaneMiddleDestroy => {
				scenario_pane_middle_destroy(cx);
			}
			S::ScenarioBackgroundDestroy => {
				scenario_background_destroy(cx);
			}
			S::ScenarioPaneBottomDestroy => {
				scenario_pane_bottom_destroy(cx);
			}
			S::ScenarioPaneBottomLeftDestroy => {
				scenario_pane_bottom_left_destroy(cx);
			}
			S::ScenarioPaneBottomRightDestroy => {
				scenario_pane_bottom_right_destroy(cx);
			}
			S::ScenarioPaneLeftDestroy => {
				scenario_pane_left_destroy(cx);
			}
			S::ScenarioPaneRightDestroy => {
				scenario_pane_right_destroy(cx);
			}
			S::ScenarioPaneTopDestroy => {
				scenario_pane_top_destroy(cx);
			}
			S::ScenarioPaneTopLeftDestroy => {
				scenario_pane_top_left_destroy(cx);
			}
			S::ScenarioPaneTopRightDestroy => {
				scenario_pane_top_right_destroy(cx);
			}
			S::ScenarioIconBicDestroy => {
				scenario_icon_bic_destroy(cx);
			}
			S::ScenarioIconBixDestroy => {
				scenario_icon_bix_destroy(cx);
			}
			S::ScenarioIconFileDestroy => {
				scenario_icon_file_destroy(cx);
			}
			S::ScenarioListBicDestroy => {
				scenario_list_bic_destroy(cx);
			}
			S::ScenarioListBixDestroy => {
				scenario_list_bix_destroy(cx);
			}
			S::ScenarioListBiqDestroy => {
				scenario_list_biq_destroy(cx);
			}
			S::Civ3PullDownDestroy => {
				right_click_menu_destroy(cx);
			}
			S::AdvisorMessagePopupDestroy => {
				notice_popup_destroy(cx);
			}
			S::GreatBooksPopupDestroy => {
				history_book_destroy(cx);
			}
			S::HallOfFameDestroy => {
				hall_of_fame_destroy(cx);
			}
			S::DiplomacyWindowDestroy => {
				diplomacy_form_destroy(cx);
			}
			S::ConquestsScenarioListDestroy => {
				crate::screens::scenario_screen::conquests_scenario_list_destroy(cx)
			}
		}
	}
}

/// atexit(destroy) of a screen's static: its 0.
fn at_exit_screen(cx: &mut UiCx<'_>, destroy: ScreenStatic) {
	at_exit(cx, ExitDestroyer::Screen(destroy));
}

/// Guarded against re-entry when a later atexit callback triggers exit
/// again.
fn first_time(guard: &mut u8, bit: u8) -> bool {
	let done = *guard;
	if done & bit != 0 {
		return false;
	}
	*guard = done | bit;
	true
}

/// A static sprite constructed in its place.
fn sprite_construct(cx: &mut UiCx<'_>, sprite: SpriteRef) {
	cx.es.sprites[sprite] = Sprite::new();
}

/// A sprite's destructor, run in its place.
fn sprite_destruct(cx: &mut UiCx<'_>, sprite: SpriteRef) {
	let mut lent = std::mem::take(&mut cx.es.sprites[sprite]);
	lent.destruct(cx.es);
	cx.es.sprites[sprite] = lent;
}

/// Which of the guards a guarded destructor checks.
#[derive(Clone, Copy)]
enum Guard {
	Statics,
	Statics2,
	Lists,
}

fn guard<'a>(cx: &'a mut UiCx<'_>, which: Guard) -> &'a mut u8 {
	match which {
		Guard::Statics => &mut cx.ui.scenario_statics_destroyed,
		Guard::Statics2 => &mut cx.ui.scenario_statics_destroyed_2,
		Guard::Lists => &mut cx.ui.scenario_lists_destroyed,
	}
}

fn destroy_guarded_sprite(cx: &mut UiCx<'_>, which: Guard, bit: u8, sprite: SpriteRef) {
	if !first_time(guard(cx, which), bit) {
		return;
	}
	sprite_destruct(cx, sprite);
}

/// The scenario screen's lists, by the field of the interface's state each
/// is.
#[derive(Clone, Copy)]
enum ScenarioFiles {
	Bic,
	Bix,
	Biq,
}

fn files<'a>(cx: &'a mut UiCx<'_>, which: ScenarioFiles) -> &'a mut NameList {
	match which {
		ScenarioFiles::Bic => &mut cx.ui.scenario_list_bic,
		ScenarioFiles::Bix => &mut cx.ui.scenario_list_bix,
		ScenarioFiles::Biq => &mut cx.ui.scenario_list_biq,
	}
}

/// The list's destructor, its virtual base's included, which makes the
/// arena it held the one being deleted (the result's word).
fn destroy_guarded_list(cx: &mut UiCx<'_>, which: Guard, bit: u8, list: ScenarioFiles) -> u32 {
	if !first_time(guard(cx, which), bit) {
		return 0;
	}
	let mut taken = std::mem::take(files(cx, list));
	taken.destruct(cx.es);
	*files(cx, list) = taken;
	cx.es.object_arena.map_or(0, |arena| arena.index())
}

pub fn civilopedia_initialize(cx: &mut UiCx<'_>) {
	let id = cx.ui.civilopedia.id;
	Civilopedia::construct(cx, id);
	at_exit_screen(cx, ScreenStatic::CivilopediaDestroy);
}

pub fn civilopedia_destroy(cx: &mut UiCx<'_>) {
	let id = cx.ui.civilopedia.id;
	Civilopedia::destruct(cx, id);
}

/// The Civilopedia's covers, each element constructed in order (the C
/// runtime's construct_array).
pub fn civilopedia_covers_initialize(cx: &mut UiCx<'_>) {
	for sprite in cx.ui.civilopedia_covers {
		sprite_construct(cx, sprite);
	}
	at_exit_screen(cx, ScreenStatic::CivilopediaCoversDestroy);
}

/// And destroyed from the last (destroy_array).
pub fn civilopedia_covers_destroy(cx: &mut UiCx<'_>) {
	for sprite in cx.ui.civilopedia_covers.into_iter().rev() {
		sprite_destruct(cx, sprite);
	}
}

pub fn advisors_initialize(cx: &mut UiCx<'_>) {
	let id = cx.ui.advisors.id;
	AdvisorWindow::construct(cx, id);
	at_exit_screen(cx, ScreenStatic::AdvisorsDestroy);
}

pub fn advisors_destroy(cx: &mut UiCx<'_>) {
	let id = cx.ui.advisors.id;
	AdvisorWindow::destruct(cx, id);
}

pub fn campaign_screen_initialize(cx: &mut UiCx<'_>) {
	let id = cx.ui.campaign_record_window.id;
	CampaignRecordWindow::construct(cx, id);
	at_exit_screen(cx, ScreenStatic::CampaignRecordWindowDestroy);
}

pub fn main_screen_initialize(cx: &mut UiCx<'_>) {
	let id = cx.ui.console.id;
	Console::construct(cx, id);
	at_exit_screen(cx, ScreenStatic::ConsoleDestroy);
}

pub fn menu_unit_items_initialize(cx: &mut UiCx<'_>) {
	cx.ui.menu_unit_items.construct();
	at_exit_screen(cx, ScreenStatic::MenuUnitItemsDestroy);
}

pub fn credits_initialize(cx: &mut UiCx<'_>) {
	let id = cx.ui.credits.id;
	Credits::construct(cx, id);
	at_exit_screen(cx, ScreenStatic::CreditsDestroy);
}

pub fn culture_advisor_initialize(cx: &mut UiCx<'_>) {
	let id = cx.ui.culture_advisor.id;
	CultureAdvisor::construct(cx, id);
	at_exit_screen(cx, ScreenStatic::CultureAdvisorDestroy);
}

pub fn demographics_initialize(cx: &mut UiCx<'_>) {
	let id = cx.ui.demographics.id;
	Demographics::construct(cx, id);
	at_exit_screen(cx, ScreenStatic::DemographicsDestroy);
}

pub fn domestic_advisor_initialize(cx: &mut UiCx<'_>) {
	let id = cx.ui.domestic_advisor.id;
	DomesticAdvisor::construct(cx, id);
	at_exit_screen(cx, ScreenStatic::DomesticAdvisorDestroy);
}

pub fn era_splash_initialize(cx: &mut UiCx<'_>) {
	let id = cx.ui.era_splash.id;
	EraSplash::construct(cx, id);
	at_exit_screen(cx, ScreenStatic::EraSplashDestroy);
}

pub fn espionage_screen_initialize(cx: &mut UiCx<'_>) {
	let id = cx.ui.espionage_window.id;
	EspionageWindow::construct(cx, id);
	at_exit_screen(cx, ScreenStatic::EspionageScreenDestroy);
}

pub fn finances_advisor_initialize(cx: &mut UiCx<'_>) {
	let id = cx.ui.finances_advisor.id;
	FinancesAdvisor::construct(cx, id);
	at_exit_screen(cx, ScreenStatic::FinancesAdvisorDestroy);
}

pub fn foreign_advisor_initialize(cx: &mut UiCx<'_>) {
	let id = cx.ui.foreign_advisor.id;
	ForeignAdvisor::construct(cx, id);
	at_exit_screen(cx, ScreenStatic::ForeignAdvisorDestroy);
}

pub fn game_menu_initialize(cx: &mut UiCx<'_>) {
	let id = cx.ui.main_menu.id;
	MainMenu::construct(cx, id);
	at_exit_screen(cx, ScreenStatic::MainMenuDestroy);
}

pub fn military_advisor_initialize(cx: &mut UiCx<'_>) {
	let id = cx.ui.military_advisor.id;
	MilitaryAdvisor::construct(cx, id);
	at_exit_screen(cx, ScreenStatic::MilitaryAdvisorDestroy);
}

pub fn palace_view_initialize(cx: &mut UiCx<'_>) {
	let id = cx.ui.palace_view.id;
	PalaceView::construct(cx, id);
	at_exit_screen(cx, ScreenStatic::PalaceViewDestroy);
}

pub fn replay_screen_initialize(cx: &mut UiCx<'_>) {
	let id = cx.ui.replay_screen.id;
	ReplayScreen::construct(cx, id);
	at_exit_screen(cx, ScreenStatic::ReplayScreenDestroy);
}

pub fn soren_advisor_initialize(cx: &mut UiCx<'_>) {
	let id = cx.ui.soren_advisor.id;
	SorenAdvisor::construct(cx, id);
	at_exit_screen(cx, ScreenStatic::SorenAdvisorDestroy);
}

pub fn spaceship_screen_initialize(cx: &mut UiCx<'_>) {
	let id = cx.ui.spaceship_screen.id;
	SpaceShipView::construct(cx, id);
	at_exit_screen(cx, ScreenStatic::SpaceShipViewDestroy);
}

pub fn tile_info_initialize(cx: &mut UiCx<'_>) {
	let id = cx.ui.tile_info.id;
	TileStatsWindow::construct(cx, id);
	at_exit_screen(cx, ScreenStatic::TileStatsWindowDestroy);
}

pub fn trade_advisor_initialize(cx: &mut UiCx<'_>) {
	let id = cx.ui.trade_advisor.id;
	TradeAdvisor::construct(cx, id);
	at_exit_screen(cx, ScreenStatic::TradeAdvisorDestroy);
}

pub fn tutorial_initialize(cx: &mut UiCx<'_>) {
	tutorial_construct(cx);
	at_exit_screen(cx, ScreenStatic::TutorialDestroy);
}

pub fn wonder_movie_initialize(cx: &mut UiCx<'_>) {
	let id = cx.ui.wonder_movie.id;
	WonderSplash::construct(cx, id);
	at_exit_screen(cx, ScreenStatic::WonderMovieDestroy);
}

pub fn wonders_screen_initialize(cx: &mut UiCx<'_>) {
	let id = cx.ui.wonders_screen.id;
	WonderWindow::construct(cx, id);
	at_exit_screen(cx, ScreenStatic::WonderWindowDestroy);
}

pub fn campaign_screen_destroy(cx: &mut UiCx<'_>) {
	let id = cx.ui.campaign_record_window.id;
	CampaignRecordWindow::destruct(cx, id);
}

pub fn credits_destroy(cx: &mut UiCx<'_>) {
	let id = cx.ui.credits.id;
	Credits::destruct(cx, id);
}

pub fn espionage_screen_destroy(cx: &mut UiCx<'_>) {
	let id = cx.ui.espionage_window.id;
	EspionageWindow::destruct(cx, id);
}

pub fn game_menu_destroy(cx: &mut UiCx<'_>) {
	let id = cx.ui.main_menu.id;
	MainMenu::destruct(cx, id);
}

pub fn replay_screen_destroy(cx: &mut UiCx<'_>) {
	let id = cx.ui.replay_screen.id;
	ReplayScreen::destruct(cx, id);
}

pub fn popup_form_destroy(cx: &mut UiCx<'_>) {
	let id = cx.ui.popup_form.id;
	GamePopup::destruct(cx, id);
}

pub fn notice_popup_destroy(cx: &mut UiCx<'_>) {
	let id = cx.ui.advisor_message_popup.id;
	AdvisorMessagePopup::destruct(cx, id);
}

pub fn culture_advisor_destroy(cx: &mut UiCx<'_>) {
	let id = cx.ui.culture_advisor.id;
	CultureAdvisor::destruct(cx, id);
}

pub fn demographics_destroy(cx: &mut UiCx<'_>) {
	let id = cx.ui.demographics.id;
	Demographics::destruct(cx, id);
}

pub fn domestic_advisor_destroy(cx: &mut UiCx<'_>) {
	let id = cx.ui.domestic_advisor.id;
	DomesticAdvisor::destruct(cx, id);
}

pub fn era_splash_destroy(cx: &mut UiCx<'_>) {
	let id = cx.ui.era_splash.id;
	EraSplash::destruct(cx, id);
}

pub fn finances_advisor_destroy(cx: &mut UiCx<'_>) {
	let id = cx.ui.finances_advisor.id;
	FinancesAdvisor::destruct(cx, id);
}

pub fn foreign_advisor_destroy(cx: &mut UiCx<'_>) {
	let id = cx.ui.foreign_advisor.id;
	ForeignAdvisor::destruct(cx, id);
}

pub fn military_advisor_destroy(cx: &mut UiCx<'_>) {
	let id = cx.ui.military_advisor.id;
	MilitaryAdvisor::destruct(cx, id);
}

pub fn soren_advisor_destroy(cx: &mut UiCx<'_>) {
	let id = cx.ui.soren_advisor.id;
	SorenAdvisor::destruct(cx, id);
}

pub fn spaceship_screen_destroy(cx: &mut UiCx<'_>) {
	let id = cx.ui.spaceship_screen.id;
	SpaceShipView::destruct(cx, id);
}

pub fn tech_tree_static_destruct(cx: &mut UiCx<'_>) {
	let id = cx.ui.tech_chooser.id;
	TechChooser::destruct(cx, id);
}

pub fn tile_info_destroy(cx: &mut UiCx<'_>) {
	let id = cx.ui.tile_info.id;
	TileStatsWindow::destruct(cx, id);
}

pub fn trade_advisor_destroy(cx: &mut UiCx<'_>) {
	let id = cx.ui.trade_advisor.id;
	TradeAdvisor::destruct(cx, id);
}

/// The tutorial's destructor (0x005b08d0): the TUTR record's, which ends
/// with the lessons' popup's.
pub fn tutorial_destroy(cx: &mut UiCx<'_>) {
	Civ3Tutorial::destruct(&mut cx.rules());
}

pub fn wonder_movie_destroy(cx: &mut UiCx<'_>) {
	let id = cx.ui.wonder_movie.id;
	WonderSplash::destruct(cx, id);
}

pub fn wonders_screen_destroy(cx: &mut UiCx<'_>) {
	let id = cx.ui.wonders_screen.id;
	WonderWindow::destruct(cx, id);
}

pub fn popup_form_initialize(cx: &mut UiCx<'_>) {
	let id = cx.ui.popup_form.id;
	GamePopup::construct(cx, id);
	at_exit_screen(cx, ScreenStatic::PopupFormDestroy);
}

pub fn unused_game_popup_a_initialize(cx: &mut UiCx<'_>) {
	let id = cx.ui.unused_game_popup_a.id;
	GamePopup::construct(cx, id);
	at_exit_screen(cx, ScreenStatic::UnusedGamePopupADestroy);
}

pub fn unused_game_popup_b_initialize(cx: &mut UiCx<'_>) {
	let id = cx.ui.unused_game_popup_b.id;
	GamePopup::construct(cx, id);
	at_exit_screen(cx, ScreenStatic::UnusedGamePopupBDestroy);
}

pub fn stealth_target_popup_initialize(cx: &mut UiCx<'_>) {
	let id = cx.ui.stealth_target_popup.id;
	GamePopup::construct(cx, id);
	at_exit_screen(cx, ScreenStatic::StealthTargetPopupDestroy);
}

pub fn telepad_popup_initialize(cx: &mut UiCx<'_>) {
	let id = cx.ui.telepad_popup.id;
	GamePopup::construct(cx, id);
	at_exit_screen(cx, ScreenStatic::TelepadPopupDestroy);
}

pub fn unit_selection_popup_initialize(cx: &mut UiCx<'_>) {
	let id = cx.ui.popup.id;
	GamePopup::construct(cx, id);
	at_exit_screen(cx, ScreenStatic::UnitSelectionPopupDestroy);
}

pub fn stealth_target_popup_destroy(cx: &mut UiCx<'_>) {
	let id = cx.ui.stealth_target_popup.id;
	GamePopup::destruct(cx, id);
}

pub fn telepad_popup_destroy(cx: &mut UiCx<'_>) {
	let id = cx.ui.telepad_popup.id;
	GamePopup::destruct(cx, id);
}

pub fn unit_selection_popup_destroy(cx: &mut UiCx<'_>) {
	let id = cx.ui.popup.id;
	GamePopup::destruct(cx, id);
}

/// unused_popup_sprite_<k>_initialize, of the 22 sprites, the 21st's
/// first.
pub fn unused_popup_sprite_initialize(cx: &mut UiCx<'_>, k: usize) {
	let sprite = cx.ui.unused_popup_sprites[k];
	sprite_construct(cx, sprite);
	at_exit_screen(cx, ScreenStatic::UnusedPopupSpriteDestroy(k as u8));
}

/// unused_popup_sprite_<k>_destroy.
pub fn unused_popup_sprite_destroy(cx: &mut UiCx<'_>, k: usize) {
	let sprite = cx.ui.unused_popup_sprites[k];
	sprite_destruct(cx, sprite);
}

pub fn scenario_pane_middle_initialize(cx: &mut UiCx<'_>) {
	let surface = cx.ui.scenario_pane_middle;
	let made = Buffer::new(cx);
	cx.es.surfaces[surface] = made;
	at_exit_screen(cx, ScreenStatic::ScenarioPaneMiddleDestroy);
}

pub fn scenario_pane_middle_destroy(cx: &mut UiCx<'_>) {
	if !first_time(&mut cx.ui.scenario_statics_destroyed, 0x01) {
		return;
	}
	let surface = cx.ui.scenario_pane_middle;
	let mut lent = std::mem::take(&mut cx.es.surfaces[surface]);
	lent.destruct(cx);
	cx.es.surfaces[surface] = lent;
}

/// The scenario screen's sprites, each constructed in its place, its
/// guarded destructor registered.
fn scenario_sprite(cx: &mut UiCx<'_>, sprite: SpriteRef, destroy: ScreenStatic) {
	sprite_construct(cx, sprite);
	at_exit_screen(cx, destroy);
}

pub fn scenario_background_initialize(cx: &mut UiCx<'_>) {
	let s = cx.ui.scenario_background;
	scenario_sprite(cx, s, ScreenStatic::ScenarioBackgroundDestroy);
}
pub fn scenario_background_destroy(cx: &mut UiCx<'_>) {
	let s = cx.ui.scenario_background;
	destroy_guarded_sprite(cx, Guard::Statics, 0x02, s);
}
pub fn scenario_pane_bottom_initialize(cx: &mut UiCx<'_>) {
	let s = cx.ui.scenario_pane_bottom;
	scenario_sprite(cx, s, ScreenStatic::ScenarioPaneBottomDestroy);
}
pub fn scenario_pane_bottom_destroy(cx: &mut UiCx<'_>) {
	let s = cx.ui.scenario_pane_bottom;
	destroy_guarded_sprite(cx, Guard::Statics, 0x04, s);
}
pub fn scenario_pane_bottom_left_initialize(cx: &mut UiCx<'_>) {
	let s = cx.ui.scenario_pane_bottom_left;
	scenario_sprite(cx, s, ScreenStatic::ScenarioPaneBottomLeftDestroy);
}
pub fn scenario_pane_bottom_left_destroy(cx: &mut UiCx<'_>) {
	let s = cx.ui.scenario_pane_bottom_left;
	destroy_guarded_sprite(cx, Guard::Statics, 0x08, s);
}
pub fn scenario_pane_bottom_right_initialize(cx: &mut UiCx<'_>) {
	let s = cx.ui.scenario_pane_bottom_right;
	scenario_sprite(cx, s, ScreenStatic::ScenarioPaneBottomRightDestroy);
}
pub fn scenario_pane_bottom_right_destroy(cx: &mut UiCx<'_>) {
	let s = cx.ui.scenario_pane_bottom_right;
	destroy_guarded_sprite(cx, Guard::Statics, 0x10, s);
}
pub fn scenario_pane_left_initialize(cx: &mut UiCx<'_>) {
	let s = cx.ui.scenario_pane_left;
	scenario_sprite(cx, s, ScreenStatic::ScenarioPaneLeftDestroy);
}
pub fn scenario_pane_left_destroy(cx: &mut UiCx<'_>) {
	let s = cx.ui.scenario_pane_left;
	destroy_guarded_sprite(cx, Guard::Statics, 0x20, s);
}
pub fn scenario_pane_right_initialize(cx: &mut UiCx<'_>) {
	let s = cx.ui.scenario_pane_right;
	scenario_sprite(cx, s, ScreenStatic::ScenarioPaneRightDestroy);
}
pub fn scenario_pane_right_destroy(cx: &mut UiCx<'_>) {
	let s = cx.ui.scenario_pane_right;
	destroy_guarded_sprite(cx, Guard::Statics, 0x40, s);
}
pub fn scenario_pane_top_initialize(cx: &mut UiCx<'_>) {
	let s = cx.ui.scenario_pane_top;
	scenario_sprite(cx, s, ScreenStatic::ScenarioPaneTopDestroy);
}
pub fn scenario_pane_top_destroy(cx: &mut UiCx<'_>) {
	let s = cx.ui.scenario_pane_top;
	destroy_guarded_sprite(cx, Guard::Statics, 0x80, s);
}
pub fn scenario_pane_top_left_initialize(cx: &mut UiCx<'_>) {
	let s = cx.ui.scenario_pane_top_left;
	scenario_sprite(cx, s, ScreenStatic::ScenarioPaneTopLeftDestroy);
}
pub fn scenario_pane_top_left_destroy(cx: &mut UiCx<'_>) {
	let s = cx.ui.scenario_pane_top_left;
	destroy_guarded_sprite(cx, Guard::Statics2, 0x01, s);
}
pub fn scenario_pane_top_right_initialize(cx: &mut UiCx<'_>) {
	let s = cx.ui.scenario_pane_top_right;
	scenario_sprite(cx, s, ScreenStatic::ScenarioPaneTopRightDestroy);
}
pub fn scenario_pane_top_right_destroy(cx: &mut UiCx<'_>) {
	let s = cx.ui.scenario_pane_top_right;
	destroy_guarded_sprite(cx, Guard::Statics2, 0x02, s);
}
pub fn scenario_icon_bic_initialize(cx: &mut UiCx<'_>) {
	let s = cx.ui.scenario_icon_bic;
	scenario_sprite(cx, s, ScreenStatic::ScenarioIconBicDestroy);
}
pub fn scenario_icon_bic_destroy(cx: &mut UiCx<'_>) {
	let s = cx.ui.scenario_icon_bic;
	destroy_guarded_sprite(cx, Guard::Statics2, 0x04, s);
}
pub fn scenario_icon_bix_initialize(cx: &mut UiCx<'_>) {
	let s = cx.ui.scenario_icon_bix;
	scenario_sprite(cx, s, ScreenStatic::ScenarioIconBixDestroy);
}
pub fn scenario_icon_bix_destroy(cx: &mut UiCx<'_>) {
	let s = cx.ui.scenario_icon_bix;
	destroy_guarded_sprite(cx, Guard::Statics2, 0x08, s);
}
pub fn scenario_icon_file_initialize(cx: &mut UiCx<'_>) {
	let s = cx.ui.scenario_icon_file;
	scenario_sprite(cx, s, ScreenStatic::ScenarioIconFileDestroy);
}
pub fn scenario_icon_file_destroy(cx: &mut UiCx<'_>) {
	let s = cx.ui.scenario_icon_file;
	destroy_guarded_sprite(cx, Guard::Statics2, 0x10, s);
}

/// A list of scenario files constructed in its place (a complete name
/// list, whose virtual base takes the arena of the object being made).
fn scenario_list(cx: &mut UiCx<'_>, list: ScenarioFiles, destroy: ScreenStatic) {
	let mut made = std::mem::take(files(cx, list));
	name_list_construct(cx.es, &mut made);
	*files(cx, list) = made;
	at_exit_screen(cx, destroy);
}

pub fn scenario_list_bic_initialize(cx: &mut UiCx<'_>) {
	scenario_list(cx, ScenarioFiles::Bic, ScreenStatic::ScenarioListBicDestroy);
}
pub fn scenario_list_bic_destroy(cx: &mut UiCx<'_>) -> u32 {
	destroy_guarded_list(cx, Guard::Statics2, 0x20, ScenarioFiles::Bic)
}
pub fn scenario_list_bix_initialize(cx: &mut UiCx<'_>) {
	scenario_list(cx, ScenarioFiles::Bix, ScreenStatic::ScenarioListBixDestroy);
}
pub fn scenario_list_bix_destroy(cx: &mut UiCx<'_>) -> u32 {
	destroy_guarded_list(cx, Guard::Lists, 0x01, ScenarioFiles::Bix)
}
pub fn scenario_list_biq_initialize(cx: &mut UiCx<'_>) {
	scenario_list(cx, ScenarioFiles::Biq, ScreenStatic::ScenarioListBiqDestroy);
}
pub fn scenario_list_biq_destroy(cx: &mut UiCx<'_>) -> u32 {
	destroy_guarded_list(cx, Guard::Lists, 0x02, ScenarioFiles::Biq)
}

pub fn right_click_menu_initialize(cx: &mut UiCx<'_>) {
	let id = cx.ui.right_click_menu.id;
	Civ3PullDown::construct(cx, id);
	at_exit_screen(cx, ScreenStatic::Civ3PullDownDestroy);
}

pub fn right_click_menu_destroy(cx: &mut UiCx<'_>) {
	let id = cx.ui.right_click_menu.id;
	Civ3PullDown::destruct(cx, id);
}

pub fn notice_popup_initialize(cx: &mut UiCx<'_>) {
	let id = cx.ui.advisor_message_popup.id;
	AdvisorMessagePopup::construct(cx, id);
	at_exit_screen(cx, ScreenStatic::AdvisorMessagePopupDestroy);
}

pub fn history_book_initialize(cx: &mut UiCx<'_>) {
	let id = cx.ui.great_books_popup.id;
	GreatBooksPopup::construct(cx, id);
	at_exit_screen(cx, ScreenStatic::GreatBooksPopupDestroy);
}

pub fn history_book_destroy(cx: &mut UiCx<'_>) {
	let id = cx.ui.great_books_popup.id;
	GreatBooksPopup::destruct(cx, id);
}

pub fn hall_of_fame_initialize(cx: &mut UiCx<'_>) {
	let id = cx.ui.hall_of_fame.id;
	HallOfFame::construct(cx, id);
	at_exit_screen(cx, ScreenStatic::HallOfFameDestroy);
}

pub fn hall_of_fame_destroy(cx: &mut UiCx<'_>) {
	let id = cx.ui.hall_of_fame.id;
	HallOfFame::destruct(cx, id);
}

pub fn diplomacy_form_initialize(cx: &mut UiCx<'_>) {
	let id = cx.ui.diplomacy_window.id;
	DiplomacyWindow::construct(cx, id);
	at_exit_screen(cx, ScreenStatic::DiplomacyWindowDestroy);
}

pub fn diplomacy_form_destroy(cx: &mut UiCx<'_>) {
	let id = cx.ui.diplomacy_window.id;
	DiplomacyWindow::destruct(cx, id);
}

impl Credits {
	/// Its constructor: its form, its members (a button, a sprite, a
	/// form, a surface, a button and a timer), then no lines and no
	/// pictures, its scroll at 0x54.
	pub fn construct(cx: &mut UiCx<'_>, id: WindowId) {
		GraphicWindow::construct(cx, id);
		set_class(
			cx,
			id,
			civ3_base::vtable!(CREDITS_VTABLE),
			civ3_base::vtable!(CREDITS_PART_VTABLE),
		);
		let c = cx.ui.windows.part::<Credits>(id);
		let (exit_button, sprite, form, surface, unused_button) = (
			c.exit_button.id,
			c.scroll_background,
			c.unused_form.id,
			c.unused_surface,
			c.unused_button.id,
		);
		FlatButton::construct(cx, exit_button);
		sprite_construct(cx, sprite.0);
		GraphicWindow::construct(cx, form);
		let made = Buffer::new(cx);
		cx.es.surfaces[surface.0] = made;
		FlatButton::construct(cx, unused_button);
		let c = cx.ui.windows.part_mut::<Credits>(id);
		c.timer = EngineTimer::new();
		for line in c.stack.iter_mut() {
			*line = None;
		}
		c.sprites = [None; 4];
		c.count = 0;
		c.scrolled = 0x54;
	}
}

impl ReplayScreen {
	/// Its constructor: its form, its background, its five buttons' three
	/// sprites each, its progress bar, its picker, its events, its exit
	/// button, its locate box and its map view, then the popup form it
	/// shows over.
	pub fn construct(cx: &mut UiCx<'_>, id: WindowId) {
		GraphicWindow::construct(cx, id);
		set_class(
			cx,
			id,
			civ3_base::vtable!(REPLAY_SCREEN_VTABLE),
			civ3_base::vtable!(REPLAY_SCREEN_PART_VTABLE),
		);
		let r = cx.ui.windows.part::<ReplayScreen>(id);
		let sprites: Vec<Held<Sprite>> = r.sprites().collect();
		let (picker, events, exit, locate) = (r.picker.picker, r.events.id, r.exit.id, r.locate.id);
		for sprite in sprites {
			sprite_construct(cx, sprite.0);
		}
		ComboBox::construct(cx, picker);
		cx.ui.windows.pickers[picker].picker.vtable = civ3_base::vtable!(REPLAY_COMBO_BOX_VTABLE);
		ListBox::construct(cx, events);
		FlatButton::construct(cx, exit);
		CheckBox::construct(cx, locate);
		MiniMap::construct(cx, id);
		let popup_form = popup_form(cx);
		let r = cx.ui.windows.part_mut::<ReplayScreen>(id);
		r.popup_form = Some(popup_form);
		r.popup_open = 0;
	}

	/// Its destructor: its members', the last first, and its form's.
	pub fn destruct(cx: &mut UiCx<'_>, id: WindowId) {
		set_class(
			cx,
			id,
			civ3_base::vtable!(REPLAY_SCREEN_VTABLE),
			civ3_base::vtable!(REPLAY_SCREEN_PART_VTABLE),
		);
		MiniMap::destruct(cx, id);
		let r = cx.ui.windows.part::<ReplayScreen>(id);
		let sprites: Vec<Held<Sprite>> = r.sprites().collect();
		let (picker, events, exit, locate) = (r.picker.picker, r.events.id, r.exit.id, r.locate.id);
		CheckBox::destruct(cx, locate);
		FlatButton::destruct(cx, exit);
		ListBox::destruct(cx, events);
		cx.ui.windows.pickers[picker].picker.vtable = civ3_base::vtable!(REPLAY_COMBO_BOX_VTABLE);
		ComboBox::destruct(cx, picker);
		for sprite in sprites.into_iter().rev() {
			sprite_destruct(cx, sprite.0);
		}
		GraphicWindow::destruct(cx, id);
	}
}

impl Civ3PullDown {
	/// Its constructor: the menu's, then its paging state: from the top,
	/// down.
	pub fn construct(cx: &mut UiCx<'_>, id: WindowId) {
		crate::context_menu::PullDown::construct(cx, id);
		set_class(
			cx,
			id,
			civ3_base::vtable!(CIV3_PULL_DOWN_VTABLE),
			civ3_base::vtable!(CIV3_PULL_DOWN_PART_VTABLE),
		);
		let scroll = &mut cx.ui.windows.part_mut::<Civ3PullDown>(id).scroll;
		scroll.top = 0;
		scroll.last = 0;
		scroll.first = 0;
		scroll.page = 0;
		scroll.split = 0;
		scroll.direction = 1;
	}

	/// Its destructor (0x004d7a70): the menu's.
	pub fn destruct(cx: &mut UiCx<'_>, id: WindowId) {
		set_class(
			cx,
			id,
			civ3_base::vtable!(CIV3_PULL_DOWN_VTABLE),
			civ3_base::vtable!(CIV3_PULL_DOWN_PART_VTABLE),
		);
		crate::context_menu::PullDown::destruct(cx, id);
	}
}

impl AdvisorMessagePopup {
	/// Its constructor: the game popup's, its timer's, and its flags clear.
	pub fn construct(cx: &mut UiCx<'_>, id: WindowId) {
		GamePopup::construct(cx, id);
		set_class(
			cx,
			id,
			civ3_base::vtable!(ADVISOR_MESSAGE_POPUP_VTABLE),
			civ3_base::vtable!(ADVISOR_MESSAGE_POPUP_PART_VTABLE),
		);
		let n = cx.ui.windows.part_mut::<AdvisorMessagePopup>(id);
		n.timer = EngineTimer::new();
		n.flags = 0;
	}
}

impl GreatBooksPopupEntry {
	/// Its constructor: no text, unused.
	pub fn construct(&mut self) {
		self.text = None;
		self.used = 0;
	}

	/// Its destructor (0x0053f3e0): its text freed, unused.
	pub fn destruct(&mut self) {
		if self.text.is_some() {
			self.text = None;
			self.used = 0;
		}
	}
}

impl GreatBooksPopup {
	/// The book's constructor: the game's popup, its historians and titles,
	/// and its picture, then no ranks, no year and no files read.
	pub fn construct(cx: &mut UiCx<'_>, id: WindowId) {
		GamePopup::construct(cx, id);
		set_class(
			cx,
			id,
			civ3_base::vtable!(GREAT_BOOKS_POPUP_VTABLE),
			civ3_base::vtable!(GREAT_BOOKS_POPUP_PART_VTABLE),
		);
		let book = cx.ui.windows.part_mut::<GreatBooksPopup>(id);
		for entry in book.historians.iter_mut().chain(book.titles.iter_mut()) {
			entry.construct();
		}
		let picture = book.picture;
		sprite_construct(cx, picture.0);
		let book = cx.ui.windows.part_mut::<GreatBooksPopup>(id);
		book.ranks = Default::default();
		book.started = 0;
		book.year = 0;
		book.picture_path.data_mut()[0] = 0;
		book.text_path.data_mut()[0] = 0;
	}

	/// Its destructor (0x0053e200): the texts freed and the files
	/// forgotten, then its picture's, its titles' and its historians'
	/// destructors and the game popup's.
	pub fn destruct(cx: &mut UiCx<'_>, id: WindowId) {
		set_class(
			cx,
			id,
			civ3_base::vtable!(GREAT_BOOKS_POPUP_VTABLE),
			civ3_base::vtable!(GREAT_BOOKS_POPUP_PART_VTABLE),
		);
		let book = cx.ui.windows.part_mut::<GreatBooksPopup>(id);
		for entry in book.historians.iter_mut() {
			entry.text = None;
		}
		for entry in book.titles.iter_mut() {
			entry.text = None;
		}
		for rank in book.ranks.iter_mut() {
			*rank = None;
		}
		book.picture_path.data_mut()[0] = 0;
		book.text_path.data_mut()[0] = 0;
		let picture = book.picture;
		sprite_destruct(cx, picture.0);
		let book = cx.ui.windows.part_mut::<GreatBooksPopup>(id);
		for entry in book.titles.iter_mut().rev() {
			entry.destruct();
		}
		for entry in book.historians.iter_mut().rev() {
			entry.destruct();
		}
		GamePopup::destruct(cx, id);
	}

	/// `void delete_instance(uint32_t)`, slot 0x0 (0x0053e1e0).
	pub fn delete_instance(cx: &mut UiCx<'_>, id: WindowId, free: bool) {
		GreatBooksPopup::destruct(cx, id);
		if free {
			cx.ui.windows.free(cx.es, id);
		}
	}

	/// `void delete_owned(uint32_t)` (0x0053f400): the surface part's, the
	/// book's.
	pub fn delete_owned(cx: &mut UiCx<'_>, id: WindowId, free: bool) {
		GreatBooksPopup::delete_instance(cx, id, free);
	}
}

impl HallOfFame {
	/// `void delete_instance(uint32_t)`, slot 0x0: its destructor, its
	/// members' (its form, its background and its two unused sprites, its
	/// button, its lists of scores and its scroll bar).
	pub fn delete_instance(cx: &mut UiCx<'_>, id: WindowId, free: bool) {
		HallOfFame::destruct(cx, id);
		if free {
			cx.ui.windows.free(cx.es, id);
		}
	}

	/// `void delete_owned(uint32_t)`.
	pub fn delete_owned(cx: &mut UiCx<'_>, id: WindowId, free: bool) {
		HallOfFame::delete_instance(cx, id, free);
	}
}

impl FinancesAdvisor {
	/// Its constructor: its form and its sprite.
	pub fn construct(cx: &mut UiCx<'_>, id: WindowId) {
		GraphicWindow::construct(cx, id);
		set_class(
			cx,
			id,
			civ3_base::vtable!(FINANCES_ADVISOR_VTABLE),
			civ3_base::vtable!(FINANCES_ADVISOR_PART_VTABLE),
		);
		let sprite = cx.ui.windows.part::<FinancesAdvisor>(id).sprite;
		sprite_construct(cx, sprite.0);
	}

	/// Its destructor (0x0052bcf0): its sprite's and its form's.
	pub fn destruct(cx: &mut UiCx<'_>, id: WindowId) {
		set_class(
			cx,
			id,
			civ3_base::vtable!(FINANCES_ADVISOR_VTABLE),
			civ3_base::vtable!(FINANCES_ADVISOR_PART_VTABLE),
		);
		let sprite = cx.ui.windows.part::<FinancesAdvisor>(id).sprite;
		sprite_destruct(cx, sprite.0);
		GraphicWindow::destruct(cx, id);
	}

	/// `void on_redraw()`, slot 0x58: unimplemented trap, matching the other
	/// dropped advisor slots on `FinancesAdvisor` (`engine::window_classes`).
	pub fn on_redraw(cx: &mut UiCx<'_>, id: WindowId) {
		let _ = (cx, id);
		civ3_base::diagnostics::vtable_dropped_trap(
			"finances_advisor_vtable",
			0x58,
			"AdvisorChild::on_redraw",
		)
	}

	/// `void delete_instance(uint32_t)`, slot 0x0.
	pub fn delete_instance(cx: &mut UiCx<'_>, id: WindowId, free: bool) {
		FinancesAdvisor::destruct(cx, id);
		if free {
			cx.ui.windows.free(cx.es, id);
		}
	}

	/// `void delete_owned(uint32_t)`.
	pub fn delete_owned(cx: &mut UiCx<'_>, id: WindowId, free: bool) {
		FinancesAdvisor::delete_instance(cx, id, free);
	}
}

impl TileStatsWindow {
	/// Its constructor: its form, its picture and its close button.
	pub fn construct(cx: &mut UiCx<'_>, id: WindowId) {
		GraphicWindow::construct(cx, id);
		set_class(
			cx,
			id,
			civ3_base::vtable!(TILE_STATS_WINDOW_VTABLE),
			civ3_base::vtable!(TILE_STATS_WINDOW_PART_VTABLE),
		);
		let t = cx.ui.windows.part::<TileStatsWindow>(id);
		let (background, close) = (t.background, t.close_button.id);
		sprite_construct(cx, background.0);
		FlatButton::construct(cx, close);
	}

	/// Its destructor (0x005aa780): its members', the last first, and its
	/// form's.
	pub fn destruct(cx: &mut UiCx<'_>, id: WindowId) {
		set_class(
			cx,
			id,
			civ3_base::vtable!(TILE_STATS_WINDOW_VTABLE),
			civ3_base::vtable!(TILE_STATS_WINDOW_PART_VTABLE),
		);
		let t = cx.ui.windows.part::<TileStatsWindow>(id);
		let (background, close) = (t.background, t.close_button.id);
		FlatButton::destruct(cx, close);
		sprite_destruct(cx, background.0);
		GraphicWindow::destruct(cx, id);
	}

	/// `void delete_instance(uint32_t)`, slot 0x0.
	pub fn delete_instance(cx: &mut UiCx<'_>, id: WindowId, free: bool) {
		TileStatsWindow::destruct(cx, id);
		if free {
			cx.ui.windows.free(cx.es, id);
		}
	}

	/// `void delete_owned(uint32_t)`.
	pub fn delete_owned(cx: &mut UiCx<'_>, id: WindowId, free: bool) {
		TileStatsWindow::delete_instance(cx, id, free);
	}

	/// A click anywhere: its close button's command (0xa).
	pub fn click(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) {
		let _ = (x, y);
		dispatch::on_button_clicked(cx, id, 0xa);
	}

	/// Its command: 0xa closes it.
	pub fn command(cx: &mut UiCx<'_>, id: WindowId, command: i32) {
		if command == 0xa {
			GraphicWindow::close(cx, id);
		}
	}

	/// Enter and Escape close it.
	pub fn on_key(cx: &mut UiCx<'_>, id: WindowId, key: u32) -> u32 {
		if key == 0xd || key == 0x1b {
			dispatch::on_button_clicked(cx, id, 0xa);
		}
		1
	}
}

impl WonderSplash {
	/// The splash's constructor: its form, its eye's sprites, its choices
	/// and its two buttons, then the movie's place.
	pub fn construct(cx: &mut UiCx<'_>, id: WindowId) {
		GraphicWindow::construct(cx, id);
		set_class(
			cx,
			id,
			civ3_base::vtable!(WONDER_MOVIE_VTABLE),
			civ3_base::vtable!(WONDER_MOVIE_PART_VTABLE),
		);
		let w = cx.ui.windows.part::<WonderSplash>(id);
		let (eye, choices, eye_button, close) =
			(w.eye, w.choices.id, w.eye_button.id, w.close_button.id);
		for sprite in eye {
			sprite_construct(cx, sprite.0);
		}
		RadioButton::construct(cx, choices);
		FlatButton::construct(cx, eye_button);
		FlatButton::construct(cx, close);
		let rect = &mut cx.ui.windows.part_mut::<WonderSplash>(id).movie;
		rect.left = 0x15f;
		rect.top = 0x6d;
		rect.right = 0x29f;
		rect.bottom = 0x1ad;
	}

	/// Its destructor: its members', the last first, and its form's.
	pub fn destruct(cx: &mut UiCx<'_>, id: WindowId) {
		set_class(
			cx,
			id,
			civ3_base::vtable!(WONDER_MOVIE_VTABLE),
			civ3_base::vtable!(WONDER_MOVIE_PART_VTABLE),
		);
		let w = cx.ui.windows.part::<WonderSplash>(id);
		let (eye, choices, eye_button, close) =
			(w.eye, w.choices.id, w.eye_button.id, w.close_button.id);
		FlatButton::destruct(cx, close);
		FlatButton::destruct(cx, eye_button);
		RadioButton::destruct(cx, choices);
		for sprite in eye.into_iter().rev() {
			sprite_destruct(cx, sprite.0);
		}
		GraphicWindow::destruct(cx, id);
	}

	/// `void delete_instance(uint32_t)`, slot 0x0.
	pub fn delete_instance(cx: &mut UiCx<'_>, id: WindowId, free: bool) {
		WonderSplash::destruct(cx, id);
		if free {
			cx.ui.windows.free(cx.es, id);
		}
	}

	/// `void delete_owned(uint32_t)`.
	pub fn delete_owned(cx: &mut UiCx<'_>, id: WindowId, free: bool) {
		WonderSplash::delete_instance(cx, id, free);
	}
}

impl TutorialPopup {
	/// Its constructor: the game popup's, then its vtables.
	pub fn construct(cx: &mut UiCx<'_>, id: WindowId) {
		GamePopup::construct(cx, id);
		set_class(
			cx,
			id,
			civ3_base::vtable!(TUTORIAL_POPUP_VTABLE),
			civ3_base::vtable!(TUTORIAL_POPUP_PART_VTABLE),
		);
	}

	/// Its destructor, the game popup's.
	pub fn destruct(cx: &mut UiCx<'_>, id: WindowId) {
		set_class(
			cx,
			id,
			civ3_base::vtable!(TUTORIAL_POPUP_VTABLE),
			civ3_base::vtable!(TUTORIAL_POPUP_PART_VTABLE),
		);
		GamePopup::destruct(cx, id);
	}
}

/// The tutorial's constructor (Civ3Tutorial::Civ3Tutorial): its DataIO and its
/// counts (the rules' crate's part of it, `Civ3Tutorial::construct`), the
/// tutorial screen's lesson popup, and the screen's lesson state cleared
/// (one clear spans both its lesson state and its showing). The record's
/// part and the screen's are of separate objects, so the order between
/// them, the record's first here, changes nothing.
pub fn tutorial_construct(cx: &mut UiCx<'_>) {
	Civ3Tutorial::construct(cx.gs);
	let popup = cx.ui.tutorial_screen.lesson_popup.id;
	TutorialPopup::construct(cx, popup);
	let screen = &mut cx.ui.tutorial_screen;
	screen.lesson_state = [0; 0xc4 - 0x78];
	screen.showing = [0; 3];
}

/// The lesson popup's deleting destructor: its destructor is the game
/// popup's.
pub fn tutorial_popup_delete(cx: &mut UiCx<'_>, id: WindowId, free: bool) -> WindowId {
	TutorialPopup::destruct(cx, id);
	if free {
		cx.ui.windows.free(cx.es, id);
	}
	id
}

impl DomesticAdvisor {
	/// Reset for a game: from the first city, none listed.
	pub fn reset_for_game(cx: &mut UiCx<'_>, id: WindowId) {
		let a = cx.ui.windows.part_mut::<DomesticAdvisor>(id);
		a.first_city = 0;
		a.city_count = 0;
		a.city_ids.fill(-1);
	}
}

impl TradeAdvisor {
	/// Reset for a game: its lists' offsets at their tops, no
	/// civilizations listed.
	pub fn reset_for_game(cx: &mut UiCx<'_>, id: WindowId) {
		let advisor = cx.ui.windows.part_mut::<TradeAdvisor>(id);
		advisor.offset_unconnected = 0;
		advisor.offset_connected = 0;
		advisor.offset_civs = 0;
		advisor.reserved = 0;
		advisor.civ_ids.fill(-1);
	}
}

impl MilitaryAdvisor {
	/// Reset for a game: nothing under the mouse or sounded, no player
	/// shown, and each side's rows, columns and ranges cleared.
	pub fn reset_for_game(cx: &mut UiCx<'_>, id: WindowId) {
		let a = cx.ui.windows.part_mut::<MilitaryAdvisor>(id);
		a.hovered_unit = None;
		a.sounded_unit = None;
		a.hovered_city = None;
		a.sounded_city = None;
		a.shown_player = -1;
		for side in 0..2 {
			a.first_type_row[side] = 0;
			a.type_row_count[side] = 0;
			a.first_city_row[side] = 0;
			a.city_row_count[side] = 0;
			for column in 0..6 {
				a.row_columns[side][column] = 0;
				a.row_columns[side + 2][column] = 0;
				a.row_ranges[side][column] = 0;
			}
			for list in 0..2 {
				a.panel_columns[2 * side + list] = 0;
				a.capture_ranges[2 * side + list] = 0;
			}
		}
		a.panel_row_limits.fill(0);
	}
}

impl ForeignAdvisor {
	/// Reset for a game: the first mode, no best units; outside a load the
	/// two modes' boxes, the first two of each checked.
	pub fn reset_for_game(cx: &mut UiCx<'_>, id: WindowId) {
		let a = cx.ui.windows.part_mut::<ForeignAdvisor>(id);
		a.record.mode = 0;
		a.best_unit.fill(-1);
		let screen = cx.ui.console.id;
		if cx.ui.windows.part::<Console>(screen).loading != 0 {
			return;
		}
		let record = &mut cx.ui.windows.part_mut::<ForeignAdvisor>(id).record;
		for (i, b) in record.mode_0_boxes.iter_mut().enumerate() {
			*b = u8::from(i < 2);
		}
		for (i, b) in record.mode_1_boxes.iter_mut().enumerate() {
			*b = u8::from(i < 2);
		}
	}
}

impl CultureAdvisor {
	/// Reset for a game: no cities, buildings or rows shown.
	pub fn reset_for_game(cx: &mut UiCx<'_>, id: WindowId) {
		let a = cx.ui.windows.part_mut::<CultureAdvisor>(id);
		a.first_city = 0;
		a.city_count = 0;
		a.selected_row = 0;
		a.building_count = 0;
		a.first_building = 0;
		a.previous_first_city = 0;
		a.previous_first_building = 0;
		a.city_ids.fill(-1);
		a.shown_buildings.fill(-1);
	}
}
