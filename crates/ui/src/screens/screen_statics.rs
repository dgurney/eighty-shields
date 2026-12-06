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
use civ3_engine::pcx::Surface;
use civ3_engine::regions::WindowId;
use civ3_engine::timer::EngineTimer;
use civ3_engine::ui::name_list::NameList;
use civ3_game::tutorial::Tutorial;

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
use crate::check_box::CheckBox;
use crate::civilopedia::Civilopedia;
use crate::controls::Button;
use crate::controls::button_input::set_class;
use crate::controls::list_part::name_list_construct;
use crate::credits::Credits;
use crate::diplomacy_form::DiplomacyForm;
use crate::dispatch;
use crate::engine::form::Form;
use crate::engine::window::window_statics::{ExitDestroyer, at_exit};
use crate::era_splash::EraSplash;
use crate::game_menu::GameMenu;
use crate::game_popup::{NoticePopup, TutorialPopup};
use crate::hall_of_fame_screen::{CampaignScreen, HallOfFame};
use crate::history_book::{HistoryBook, HistoryBookEntry};
use crate::list_box::ListBox;
use crate::main_screen::MainScreen;
use crate::map_view::MapView;
use crate::palace_view::PalaceView;
use crate::picker::Picker;
use crate::popup::GamePopup;
use crate::popup::popup::get_popup_form;
use crate::radio_list::RadioList;
use crate::replay_screen::ReplayScreen;
use crate::screen_statics::{RightClickMenu, TileInfo, UnusedForm};
use crate::state::UiCx;
use crate::windows::Held;
use crate::wonder_splash::WonderSplash;

/// The screens' statics' exit destructors, by their original functions.
#[allow(non_camel_case_types)]
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum ScreenStatic {
	civilopedia_destroy,
	civilopedia_covers_destroy,
	advisors_destroy,
	campaign_screen_destroy,
	main_screen_destroy,
	menu_unit_items_destroy,
	credits_destroy,
	culture_advisor_destroy,
	demographics_destroy,
	domestic_advisor_destroy,
	era_splash_destroy,
	espionage_screen_destroy,
	unused_form_destroy,
	foreign_advisor_destroy,
	game_menu_destroy,
	military_advisor_destroy,
	palace_view_destroy,
	replay_screen_destroy,
	science_advisor_destroy,
	spaceship_screen_destroy,
	tile_info_destroy,
	trade_advisor_destroy,
	tutorial_destroy,
	wonder_movie_destroy,
	wonders_screen_destroy,
	popup_form_destroy,
	unused_game_popup_a_destroy,
	unused_game_popup_b_destroy,
	stealth_target_popup_destroy,
	telepad_popup_destroy,
	unit_selection_popup_destroy,
	/// unused_popup_sprite_<k>_destroy, of the 22 sprites.
	unused_popup_sprite_destroy(u8),
	scenario_pane_middle_destroy,
	scenario_background_destroy,
	scenario_pane_bottom_destroy,
	scenario_pane_bottom_left_destroy,
	scenario_pane_bottom_right_destroy,
	scenario_pane_left_destroy,
	scenario_pane_right_destroy,
	scenario_pane_top_destroy,
	scenario_pane_top_left_destroy,
	scenario_pane_top_right_destroy,
	scenario_icon_bic_destroy,
	scenario_icon_bix_destroy,
	scenario_icon_file_destroy,
	scenario_list_bic_destroy,
	scenario_list_bix_destroy,
	scenario_list_biq_destroy,
	right_click_menu_destroy,
	notice_popup_destroy,
	history_book_destroy,
	hall_of_fame_destroy,
	diplomacy_form_destroy,
	/// Conquests!' list of scenarios' (`screens::scenario_screen`), which
	/// its search's first call registers.
	conquests_scenario_list_destroy,
}

impl ScreenStatic {
	pub fn destroy(self, cx: &mut UiCx<'_>) {
		use ScreenStatic as S;
		match self {
			S::civilopedia_destroy => civilopedia_destroy(cx),
			S::civilopedia_covers_destroy => {
				civilopedia_covers_destroy(cx);
			}
			S::advisors_destroy => advisors_destroy(cx),
			S::campaign_screen_destroy => {
				campaign_screen_destroy(cx);
			}
			S::main_screen_destroy => crate::main::main_screen_view::main_screen_destroy(cx),
			S::menu_unit_items_destroy => {
				crate::controls::menu_unit_items::menu_unit_items_destroy(cx);
			}
			S::credits_destroy => {
				credits_destroy(cx);
			}
			S::culture_advisor_destroy => {
				culture_advisor_destroy(cx);
			}
			S::demographics_destroy => {
				demographics_destroy(cx);
			}
			S::domestic_advisor_destroy => {
				domestic_advisor_destroy(cx);
			}
			S::era_splash_destroy => {
				era_splash_destroy(cx);
			}
			S::espionage_screen_destroy => {
				espionage_screen_destroy(cx);
			}
			S::unused_form_destroy => {
				unused_form_destroy(cx);
			}
			S::foreign_advisor_destroy => {
				foreign_advisor_destroy(cx);
			}
			S::game_menu_destroy => {
				game_menu_destroy(cx);
			}
			S::military_advisor_destroy => {
				military_advisor_destroy(cx);
			}
			S::palace_view_destroy => crate::screens::palace_view::palace_view_destroy(cx),
			S::replay_screen_destroy => {
				replay_screen_destroy(cx);
			}
			S::science_advisor_destroy => {
				science_advisor_destroy(cx);
			}
			S::spaceship_screen_destroy => {
				spaceship_screen_destroy(cx);
			}
			S::tile_info_destroy => {
				tile_info_destroy(cx);
			}
			S::trade_advisor_destroy => {
				trade_advisor_destroy(cx);
			}
			S::tutorial_destroy => {
				tutorial_destroy(cx);
			}
			S::wonder_movie_destroy => {
				wonder_movie_destroy(cx);
			}
			S::wonders_screen_destroy => {
				wonders_screen_destroy(cx);
			}
			S::popup_form_destroy => {
				popup_form_destroy(cx);
			}
			S::unused_game_popup_a_destroy => {
				crate::main::main_screen_slots::unused_game_popup_a_destroy(cx)
			}
			S::unused_game_popup_b_destroy => {
				crate::main::main_screen_slots::unused_game_popup_b_destroy(cx)
			}
			S::stealth_target_popup_destroy => stealth_target_popup_destroy(cx),
			S::telepad_popup_destroy => telepad_popup_destroy(cx),
			S::unit_selection_popup_destroy => unit_selection_popup_destroy(cx),
			S::unused_popup_sprite_destroy(k) => {
				unused_popup_sprite_destroy(cx, k as usize);
			}
			S::scenario_pane_middle_destroy => {
				scenario_pane_middle_destroy(cx);
			}
			S::scenario_background_destroy => {
				scenario_background_destroy(cx);
			}
			S::scenario_pane_bottom_destroy => {
				scenario_pane_bottom_destroy(cx);
			}
			S::scenario_pane_bottom_left_destroy => {
				scenario_pane_bottom_left_destroy(cx);
			}
			S::scenario_pane_bottom_right_destroy => {
				scenario_pane_bottom_right_destroy(cx);
			}
			S::scenario_pane_left_destroy => {
				scenario_pane_left_destroy(cx);
			}
			S::scenario_pane_right_destroy => {
				scenario_pane_right_destroy(cx);
			}
			S::scenario_pane_top_destroy => {
				scenario_pane_top_destroy(cx);
			}
			S::scenario_pane_top_left_destroy => {
				scenario_pane_top_left_destroy(cx);
			}
			S::scenario_pane_top_right_destroy => {
				scenario_pane_top_right_destroy(cx);
			}
			S::scenario_icon_bic_destroy => {
				scenario_icon_bic_destroy(cx);
			}
			S::scenario_icon_bix_destroy => {
				scenario_icon_bix_destroy(cx);
			}
			S::scenario_icon_file_destroy => {
				scenario_icon_file_destroy(cx);
			}
			S::scenario_list_bic_destroy => {
				scenario_list_bic_destroy(cx);
			}
			S::scenario_list_bix_destroy => {
				scenario_list_bix_destroy(cx);
			}
			S::scenario_list_biq_destroy => {
				scenario_list_biq_destroy(cx);
			}
			S::right_click_menu_destroy => {
				right_click_menu_destroy(cx);
			}
			S::notice_popup_destroy => {
				notice_popup_destroy(cx);
			}
			S::history_book_destroy => {
				history_book_destroy(cx);
			}
			S::hall_of_fame_destroy => {
				hall_of_fame_destroy(cx);
			}
			S::diplomacy_form_destroy => {
				diplomacy_form_destroy(cx);
			}
			S::conquests_scenario_list_destroy => {
				crate::screens::scenario_screen::conquests_scenario_list_destroy(cx)
			}
		}
	}
}

/// atexit(destroy) of a screen's static: its 0.
fn at_exit_screen(cx: &mut UiCx<'_>, destroy: ScreenStatic) -> u32 {
	at_exit(cx, ExitDestroyer::screen(destroy))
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
	statics,
	statics_2,
	lists,
}

fn guard<'a>(cx: &'a mut UiCx<'_>, which: Guard) -> &'a mut u8 {
	match which {
		Guard::statics => &mut cx.ui.scenario_statics_destroyed,
		Guard::statics_2 => &mut cx.ui.scenario_statics_destroyed_2,
		Guard::lists => &mut cx.ui.scenario_lists_destroyed,
	}
}

fn destroy_guarded_sprite(cx: &mut UiCx<'_>, which: Guard, bit: u8, sprite: SpriteRef) -> u32 {
	if !first_time(guard(cx, which), bit) {
		return 0;
	}
	sprite_destruct(cx, sprite);
	0
}

/// The scenario screen's lists, by the field of the interface's state each
/// is.
#[derive(Clone, Copy)]
enum ScenarioFiles {
	bic,
	bix,
	biq,
}

fn files<'a>(cx: &'a mut UiCx<'_>, which: ScenarioFiles) -> &'a mut NameList {
	match which {
		ScenarioFiles::bic => &mut cx.ui.scenario_list_bic,
		ScenarioFiles::bix => &mut cx.ui.scenario_list_bix,
		ScenarioFiles::biq => &mut cx.ui.scenario_list_biq,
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

pub fn civilopedia_initialize(cx: &mut UiCx<'_>) -> u32 {
	let id = cx.ui.civilopedia.id;
	Civilopedia::construct(cx, id);
	at_exit_screen(cx, ScreenStatic::civilopedia_destroy)
}

pub fn civilopedia_destroy(cx: &mut UiCx<'_>) {
	let id = cx.ui.civilopedia.id;
	Civilopedia::destruct(cx, id);
}

/// The Civilopedia's covers, each element constructed in order (the C
/// runtime's construct_array).
pub fn civilopedia_covers_initialize(cx: &mut UiCx<'_>) -> u32 {
	for sprite in cx.ui.civilopedia_covers {
		sprite_construct(cx, sprite);
	}
	at_exit_screen(cx, ScreenStatic::civilopedia_covers_destroy)
}

/// And destroyed from the last (destroy_array).
pub fn civilopedia_covers_destroy(cx: &mut UiCx<'_>) -> u32 {
	for sprite in cx.ui.civilopedia_covers.into_iter().rev() {
		sprite_destruct(cx, sprite);
	}
	0
}

pub fn advisors_initialize(cx: &mut UiCx<'_>) -> u32 {
	let id = cx.ui.advisors.id;
	AdvisorsForm::construct(cx, id);
	at_exit_screen(cx, ScreenStatic::advisors_destroy)
}

pub fn advisors_destroy(cx: &mut UiCx<'_>) {
	let id = cx.ui.advisors.id;
	AdvisorsForm::destruct(cx, id);
}

pub fn campaign_screen_initialize(cx: &mut UiCx<'_>) -> u32 {
	let id = cx.ui.campaign_screen.id;
	CampaignScreen::construct(cx, id);
	at_exit_screen(cx, ScreenStatic::campaign_screen_destroy)
}

pub fn main_screen_initialize(cx: &mut UiCx<'_>) -> u32 {
	let id = cx.ui.main_screen.id;
	MainScreen::construct(cx, id);
	at_exit_screen(cx, ScreenStatic::main_screen_destroy)
}

pub fn menu_unit_items_initialize(cx: &mut UiCx<'_>) -> u32 {
	cx.ui.menu_unit_items.construct();
	at_exit_screen(cx, ScreenStatic::menu_unit_items_destroy)
}

pub fn credits_initialize(cx: &mut UiCx<'_>) -> u32 {
	let id = cx.ui.credits.id;
	Credits::construct(cx, id);
	at_exit_screen(cx, ScreenStatic::credits_destroy)
}

pub fn culture_advisor_initialize(cx: &mut UiCx<'_>) -> u32 {
	let id = cx.ui.culture_advisor.id;
	CultureAdvisor::construct(cx, id);
	at_exit_screen(cx, ScreenStatic::culture_advisor_destroy)
}

pub fn demographics_initialize(cx: &mut UiCx<'_>) -> u32 {
	let id = cx.ui.demographics.id;
	Demographics::construct(cx, id);
	at_exit_screen(cx, ScreenStatic::demographics_destroy)
}

pub fn domestic_advisor_initialize(cx: &mut UiCx<'_>) -> u32 {
	let id = cx.ui.domestic_advisor.id;
	DomesticAdvisor::construct(cx, id);
	at_exit_screen(cx, ScreenStatic::domestic_advisor_destroy)
}

pub fn era_splash_initialize(cx: &mut UiCx<'_>) -> u32 {
	let id = cx.ui.era_splash.id;
	EraSplash::construct(cx, id);
	at_exit_screen(cx, ScreenStatic::era_splash_destroy)
}

pub fn espionage_screen_initialize(cx: &mut UiCx<'_>) -> u32 {
	let id = cx.ui.espionage_screen.id;
	EspionageState::construct(cx, id);
	at_exit_screen(cx, ScreenStatic::espionage_screen_destroy)
}

pub fn unused_form_initialize(cx: &mut UiCx<'_>) -> u32 {
	let id = cx.ui.unused_form.id;
	UnusedForm::construct(cx, id);
	at_exit_screen(cx, ScreenStatic::unused_form_destroy)
}

pub fn foreign_advisor_initialize(cx: &mut UiCx<'_>) -> u32 {
	let id = cx.ui.foreign_advisor.id;
	ForeignAdvisor::construct(cx, id);
	at_exit_screen(cx, ScreenStatic::foreign_advisor_destroy)
}

pub fn game_menu_initialize(cx: &mut UiCx<'_>) -> u32 {
	let id = cx.ui.game_menu.id;
	GameMenu::construct(cx, id);
	at_exit_screen(cx, ScreenStatic::game_menu_destroy)
}

pub fn military_advisor_initialize(cx: &mut UiCx<'_>) -> u32 {
	let id = cx.ui.military_advisor.id;
	MilitaryAdvisor::construct(cx, id);
	at_exit_screen(cx, ScreenStatic::military_advisor_destroy)
}

pub fn palace_view_initialize(cx: &mut UiCx<'_>) -> u32 {
	let id = cx.ui.palace_view.id;
	PalaceView::construct(cx, id);
	at_exit_screen(cx, ScreenStatic::palace_view_destroy)
}

pub fn replay_screen_initialize(cx: &mut UiCx<'_>) -> u32 {
	let id = cx.ui.replay_screen.id;
	ReplayScreen::construct(cx, id);
	at_exit_screen(cx, ScreenStatic::replay_screen_destroy)
}

pub fn science_advisor_initialize(cx: &mut UiCx<'_>) -> u32 {
	let id = cx.ui.science_advisor.id;
	ScienceAdvisor::construct(cx, id);
	at_exit_screen(cx, ScreenStatic::science_advisor_destroy)
}

pub fn spaceship_screen_initialize(cx: &mut UiCx<'_>) -> u32 {
	let id = cx.ui.spaceship_screen.id;
	Spaceship::construct(cx, id);
	at_exit_screen(cx, ScreenStatic::spaceship_screen_destroy)
}

pub fn tile_info_initialize(cx: &mut UiCx<'_>) -> u32 {
	let id = cx.ui.tile_info.id;
	TileInfo::construct(cx, id);
	at_exit_screen(cx, ScreenStatic::tile_info_destroy)
}

pub fn trade_advisor_initialize(cx: &mut UiCx<'_>) -> u32 {
	let id = cx.ui.trade_advisor.id;
	TradeAdvisor::construct(cx, id);
	at_exit_screen(cx, ScreenStatic::trade_advisor_destroy)
}

pub fn tutorial_initialize(cx: &mut UiCx<'_>) -> u32 {
	tutorial_construct(cx);
	at_exit_screen(cx, ScreenStatic::tutorial_destroy)
}

pub fn wonder_movie_initialize(cx: &mut UiCx<'_>) -> u32 {
	let id = cx.ui.wonder_movie.id;
	WonderSplash::construct(cx, id);
	at_exit_screen(cx, ScreenStatic::wonder_movie_destroy)
}

pub fn wonders_screen_initialize(cx: &mut UiCx<'_>) -> u32 {
	let id = cx.ui.wonders_screen.id;
	WondersScreen::construct(cx, id);
	at_exit_screen(cx, ScreenStatic::wonders_screen_destroy)
}

pub fn campaign_screen_destroy(cx: &mut UiCx<'_>) -> u32 {
	let id = cx.ui.campaign_screen.id;
	CampaignScreen::destruct(cx, id);
	0
}

pub fn credits_destroy(cx: &mut UiCx<'_>) -> u32 {
	let id = cx.ui.credits.id;
	Credits::destruct(cx, id);
	0
}

pub fn espionage_screen_destroy(cx: &mut UiCx<'_>) -> u32 {
	let id = cx.ui.espionage_screen.id;
	EspionageState::destruct(cx, id);
	0
}

pub fn game_menu_destroy(cx: &mut UiCx<'_>) -> u32 {
	let id = cx.ui.game_menu.id;
	GameMenu::destruct(cx, id);
	0
}

pub fn replay_screen_destroy(cx: &mut UiCx<'_>) -> u32 {
	let id = cx.ui.replay_screen.id;
	ReplayScreen::destruct(cx, id);
	0
}

pub fn popup_form_destroy(cx: &mut UiCx<'_>) -> u32 {
	let id = cx.ui.popup_form.id;
	GamePopup::destruct(cx, id);
	0
}

pub fn notice_popup_destroy(cx: &mut UiCx<'_>) -> u32 {
	let id = cx.ui.notice_popup.id;
	NoticePopup::destruct(cx, id);
	0
}

pub fn culture_advisor_destroy(cx: &mut UiCx<'_>) -> u32 {
	let id = cx.ui.culture_advisor.id;
	CultureAdvisor::destruct(cx, id);
	0
}

pub fn demographics_destroy(cx: &mut UiCx<'_>) -> u32 {
	let id = cx.ui.demographics.id;
	Demographics::destruct(cx, id);
	0
}

pub fn domestic_advisor_destroy(cx: &mut UiCx<'_>) -> u32 {
	let id = cx.ui.domestic_advisor.id;
	DomesticAdvisor::destruct(cx, id);
	0
}

pub fn era_splash_destroy(cx: &mut UiCx<'_>) -> u32 {
	let id = cx.ui.era_splash.id;
	EraSplash::destruct(cx, id);
	0
}

pub fn unused_form_destroy(cx: &mut UiCx<'_>) -> u32 {
	let id = cx.ui.unused_form.id;
	UnusedForm::destruct(cx, id);
	0
}

pub fn foreign_advisor_destroy(cx: &mut UiCx<'_>) -> u32 {
	let id = cx.ui.foreign_advisor.id;
	ForeignAdvisor::destruct(cx, id);
	0
}

pub fn military_advisor_destroy(cx: &mut UiCx<'_>) -> u32 {
	let id = cx.ui.military_advisor.id;
	MilitaryAdvisor::destruct(cx, id);
	0
}

pub fn science_advisor_destroy(cx: &mut UiCx<'_>) -> u32 {
	let id = cx.ui.science_advisor.id;
	ScienceAdvisor::destruct(cx, id);
	0
}

pub fn spaceship_screen_destroy(cx: &mut UiCx<'_>) -> u32 {
	let id = cx.ui.spaceship_screen.id;
	Spaceship::destruct(cx, id);
	0
}

pub fn tech_tree_static_destruct(cx: &mut UiCx<'_>) -> u32 {
	let id = cx.ui.tech_tree.id;
	TechTree::destruct(cx, id);
	0
}

pub fn tile_info_destroy(cx: &mut UiCx<'_>) -> u32 {
	let id = cx.ui.tile_info.id;
	TileInfo::destruct(cx, id);
	0
}

pub fn trade_advisor_destroy(cx: &mut UiCx<'_>) -> u32 {
	let id = cx.ui.trade_advisor.id;
	TradeAdvisor::destruct(cx, id);
	0
}

/// The tutorial's destructor (0x005b08d0): the TUTR record's, which ends
/// with the lessons' popup's.
pub fn tutorial_destroy(cx: &mut UiCx<'_>) -> u32 {
	Tutorial::destruct(&mut cx.rules());
	0
}

pub fn wonder_movie_destroy(cx: &mut UiCx<'_>) -> u32 {
	let id = cx.ui.wonder_movie.id;
	WonderSplash::destruct(cx, id);
	0
}

pub fn wonders_screen_destroy(cx: &mut UiCx<'_>) -> u32 {
	let id = cx.ui.wonders_screen.id;
	WondersScreen::destruct(cx, id);
	0
}

pub fn popup_form_initialize(cx: &mut UiCx<'_>) -> u32 {
	let id = cx.ui.popup_form.id;
	GamePopup::construct(cx, id);
	at_exit_screen(cx, ScreenStatic::popup_form_destroy)
}

pub fn unused_game_popup_a_initialize(cx: &mut UiCx<'_>) -> u32 {
	let id = cx.ui.unused_game_popup_a.id;
	GamePopup::construct(cx, id);
	at_exit_screen(cx, ScreenStatic::unused_game_popup_a_destroy)
}

pub fn unused_game_popup_b_initialize(cx: &mut UiCx<'_>) -> u32 {
	let id = cx.ui.unused_game_popup_b.id;
	GamePopup::construct(cx, id);
	at_exit_screen(cx, ScreenStatic::unused_game_popup_b_destroy)
}

pub fn stealth_target_popup_initialize(cx: &mut UiCx<'_>) -> u32 {
	let id = cx.ui.stealth_target_popup.id;
	GamePopup::construct(cx, id);
	at_exit_screen(cx, ScreenStatic::stealth_target_popup_destroy)
}

pub fn telepad_popup_initialize(cx: &mut UiCx<'_>) -> u32 {
	let id = cx.ui.telepad_popup.id;
	GamePopup::construct(cx, id);
	at_exit_screen(cx, ScreenStatic::telepad_popup_destroy)
}

pub fn unit_selection_popup_initialize(cx: &mut UiCx<'_>) -> u32 {
	let id = cx.ui.popup.id;
	GamePopup::construct(cx, id);
	at_exit_screen(cx, ScreenStatic::unit_selection_popup_destroy)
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
pub fn unused_popup_sprite_initialize(cx: &mut UiCx<'_>, k: usize) -> u32 {
	let sprite = cx.ui.unused_popup_sprites[k];
	sprite_construct(cx, sprite);
	at_exit_screen(cx, ScreenStatic::unused_popup_sprite_destroy(k as u8))
}

/// unused_popup_sprite_<k>_destroy.
pub fn unused_popup_sprite_destroy(cx: &mut UiCx<'_>, k: usize) -> u32 {
	let sprite = cx.ui.unused_popup_sprites[k];
	sprite_destruct(cx, sprite);
	0
}

pub fn scenario_pane_middle_initialize(cx: &mut UiCx<'_>) -> u32 {
	let surface = cx.ui.scenario_pane_middle;
	let made = Surface::new(cx);
	cx.es.surfaces[surface] = made;
	at_exit_screen(cx, ScreenStatic::scenario_pane_middle_destroy)
}

pub fn scenario_pane_middle_destroy(cx: &mut UiCx<'_>) -> u32 {
	if !first_time(&mut cx.ui.scenario_statics_destroyed, 0x01) {
		return 0;
	}
	let surface = cx.ui.scenario_pane_middle;
	let mut lent = std::mem::take(&mut cx.es.surfaces[surface]);
	lent.destruct(cx);
	cx.es.surfaces[surface] = lent;
	0
}

/// The scenario screen's sprites, each constructed in its place, its
/// guarded destructor registered.
fn scenario_sprite(cx: &mut UiCx<'_>, sprite: SpriteRef, destroy: ScreenStatic) -> u32 {
	sprite_construct(cx, sprite);
	at_exit_screen(cx, destroy)
}

pub fn scenario_background_initialize(cx: &mut UiCx<'_>) -> u32 {
	let s = cx.ui.scenario_background;
	scenario_sprite(cx, s, ScreenStatic::scenario_background_destroy)
}
pub fn scenario_background_destroy(cx: &mut UiCx<'_>) -> u32 {
	let s = cx.ui.scenario_background;
	destroy_guarded_sprite(cx, Guard::statics, 0x02, s)
}
pub fn scenario_pane_bottom_initialize(cx: &mut UiCx<'_>) -> u32 {
	let s = cx.ui.scenario_pane_bottom;
	scenario_sprite(cx, s, ScreenStatic::scenario_pane_bottom_destroy)
}
pub fn scenario_pane_bottom_destroy(cx: &mut UiCx<'_>) -> u32 {
	let s = cx.ui.scenario_pane_bottom;
	destroy_guarded_sprite(cx, Guard::statics, 0x04, s)
}
pub fn scenario_pane_bottom_left_initialize(cx: &mut UiCx<'_>) -> u32 {
	let s = cx.ui.scenario_pane_bottom_left;
	scenario_sprite(cx, s, ScreenStatic::scenario_pane_bottom_left_destroy)
}
pub fn scenario_pane_bottom_left_destroy(cx: &mut UiCx<'_>) -> u32 {
	let s = cx.ui.scenario_pane_bottom_left;
	destroy_guarded_sprite(cx, Guard::statics, 0x08, s)
}
pub fn scenario_pane_bottom_right_initialize(cx: &mut UiCx<'_>) -> u32 {
	let s = cx.ui.scenario_pane_bottom_right;
	scenario_sprite(cx, s, ScreenStatic::scenario_pane_bottom_right_destroy)
}
pub fn scenario_pane_bottom_right_destroy(cx: &mut UiCx<'_>) -> u32 {
	let s = cx.ui.scenario_pane_bottom_right;
	destroy_guarded_sprite(cx, Guard::statics, 0x10, s)
}
pub fn scenario_pane_left_initialize(cx: &mut UiCx<'_>) -> u32 {
	let s = cx.ui.scenario_pane_left;
	scenario_sprite(cx, s, ScreenStatic::scenario_pane_left_destroy)
}
pub fn scenario_pane_left_destroy(cx: &mut UiCx<'_>) -> u32 {
	let s = cx.ui.scenario_pane_left;
	destroy_guarded_sprite(cx, Guard::statics, 0x20, s)
}
pub fn scenario_pane_right_initialize(cx: &mut UiCx<'_>) -> u32 {
	let s = cx.ui.scenario_pane_right;
	scenario_sprite(cx, s, ScreenStatic::scenario_pane_right_destroy)
}
pub fn scenario_pane_right_destroy(cx: &mut UiCx<'_>) -> u32 {
	let s = cx.ui.scenario_pane_right;
	destroy_guarded_sprite(cx, Guard::statics, 0x40, s)
}
pub fn scenario_pane_top_initialize(cx: &mut UiCx<'_>) -> u32 {
	let s = cx.ui.scenario_pane_top;
	scenario_sprite(cx, s, ScreenStatic::scenario_pane_top_destroy)
}
pub fn scenario_pane_top_destroy(cx: &mut UiCx<'_>) -> u32 {
	let s = cx.ui.scenario_pane_top;
	destroy_guarded_sprite(cx, Guard::statics, 0x80, s)
}
pub fn scenario_pane_top_left_initialize(cx: &mut UiCx<'_>) -> u32 {
	let s = cx.ui.scenario_pane_top_left;
	scenario_sprite(cx, s, ScreenStatic::scenario_pane_top_left_destroy)
}
pub fn scenario_pane_top_left_destroy(cx: &mut UiCx<'_>) -> u32 {
	let s = cx.ui.scenario_pane_top_left;
	destroy_guarded_sprite(cx, Guard::statics_2, 0x01, s)
}
pub fn scenario_pane_top_right_initialize(cx: &mut UiCx<'_>) -> u32 {
	let s = cx.ui.scenario_pane_top_right;
	scenario_sprite(cx, s, ScreenStatic::scenario_pane_top_right_destroy)
}
pub fn scenario_pane_top_right_destroy(cx: &mut UiCx<'_>) -> u32 {
	let s = cx.ui.scenario_pane_top_right;
	destroy_guarded_sprite(cx, Guard::statics_2, 0x02, s)
}
pub fn scenario_icon_bic_initialize(cx: &mut UiCx<'_>) -> u32 {
	let s = cx.ui.scenario_icon_bic;
	scenario_sprite(cx, s, ScreenStatic::scenario_icon_bic_destroy)
}
pub fn scenario_icon_bic_destroy(cx: &mut UiCx<'_>) -> u32 {
	let s = cx.ui.scenario_icon_bic;
	destroy_guarded_sprite(cx, Guard::statics_2, 0x04, s)
}
pub fn scenario_icon_bix_initialize(cx: &mut UiCx<'_>) -> u32 {
	let s = cx.ui.scenario_icon_bix;
	scenario_sprite(cx, s, ScreenStatic::scenario_icon_bix_destroy)
}
pub fn scenario_icon_bix_destroy(cx: &mut UiCx<'_>) -> u32 {
	let s = cx.ui.scenario_icon_bix;
	destroy_guarded_sprite(cx, Guard::statics_2, 0x08, s)
}
pub fn scenario_icon_file_initialize(cx: &mut UiCx<'_>) -> u32 {
	let s = cx.ui.scenario_icon_file;
	scenario_sprite(cx, s, ScreenStatic::scenario_icon_file_destroy)
}
pub fn scenario_icon_file_destroy(cx: &mut UiCx<'_>) -> u32 {
	let s = cx.ui.scenario_icon_file;
	destroy_guarded_sprite(cx, Guard::statics_2, 0x10, s)
}

/// A list of scenario files constructed in its place (a complete name
/// list, whose virtual base takes the arena of the object being made).
fn scenario_list(cx: &mut UiCx<'_>, list: ScenarioFiles, destroy: ScreenStatic) -> u32 {
	let mut made = std::mem::take(files(cx, list));
	name_list_construct(cx.es, &mut made);
	*files(cx, list) = made;
	at_exit_screen(cx, destroy)
}

pub fn scenario_list_bic_initialize(cx: &mut UiCx<'_>) -> u32 {
	scenario_list(
		cx,
		ScenarioFiles::bic,
		ScreenStatic::scenario_list_bic_destroy,
	)
}
pub fn scenario_list_bic_destroy(cx: &mut UiCx<'_>) -> u32 {
	destroy_guarded_list(cx, Guard::statics_2, 0x20, ScenarioFiles::bic)
}
pub fn scenario_list_bix_initialize(cx: &mut UiCx<'_>) -> u32 {
	scenario_list(
		cx,
		ScenarioFiles::bix,
		ScreenStatic::scenario_list_bix_destroy,
	)
}
pub fn scenario_list_bix_destroy(cx: &mut UiCx<'_>) -> u32 {
	destroy_guarded_list(cx, Guard::lists, 0x01, ScenarioFiles::bix)
}
pub fn scenario_list_biq_initialize(cx: &mut UiCx<'_>) -> u32 {
	scenario_list(
		cx,
		ScenarioFiles::biq,
		ScreenStatic::scenario_list_biq_destroy,
	)
}
pub fn scenario_list_biq_destroy(cx: &mut UiCx<'_>) -> u32 {
	destroy_guarded_list(cx, Guard::lists, 0x02, ScenarioFiles::biq)
}

pub fn right_click_menu_initialize(cx: &mut UiCx<'_>) -> u32 {
	let id = cx.ui.right_click_menu.id;
	RightClickMenu::construct(cx, id);
	at_exit_screen(cx, ScreenStatic::right_click_menu_destroy)
}

pub fn right_click_menu_destroy(cx: &mut UiCx<'_>) -> u32 {
	let id = cx.ui.right_click_menu.id;
	RightClickMenu::destruct(cx, id);
	0
}

pub fn notice_popup_initialize(cx: &mut UiCx<'_>) -> u32 {
	let id = cx.ui.notice_popup.id;
	NoticePopup::construct(cx, id);
	at_exit_screen(cx, ScreenStatic::notice_popup_destroy)
}

pub fn history_book_initialize(cx: &mut UiCx<'_>) -> u32 {
	let id = cx.ui.history_book.id;
	HistoryBook::construct(cx, id);
	at_exit_screen(cx, ScreenStatic::history_book_destroy)
}

pub fn history_book_destroy(cx: &mut UiCx<'_>) -> u32 {
	let id = cx.ui.history_book.id;
	HistoryBook::destruct(cx, id);
	0
}

pub fn hall_of_fame_initialize(cx: &mut UiCx<'_>) -> u32 {
	let id = cx.ui.hall_of_fame.id;
	HallOfFame::construct(cx, id);
	at_exit_screen(cx, ScreenStatic::hall_of_fame_destroy)
}

pub fn hall_of_fame_destroy(cx: &mut UiCx<'_>) -> u32 {
	let id = cx.ui.hall_of_fame.id;
	HallOfFame::destruct(cx, id);
	0
}

pub fn diplomacy_form_initialize(cx: &mut UiCx<'_>) -> u32 {
	let id = cx.ui.diplomacy_form.id;
	DiplomacyForm::construct(cx, id);
	at_exit_screen(cx, ScreenStatic::diplomacy_form_destroy)
}

pub fn diplomacy_form_destroy(cx: &mut UiCx<'_>) -> u32 {
	let id = cx.ui.diplomacy_form.id;
	DiplomacyForm::destruct(cx, id);
	0
}

impl Credits {
	/// Its constructor: its form, its members (a button, a sprite, a
	/// form, a surface, a button and a timer), then no lines and no
	/// pictures, its scroll at 0x54.
	pub fn construct(cx: &mut UiCx<'_>, id: WindowId) {
		Form::construct(cx, id);
		set_class(
			cx,
			id,
			civ3_base::vtable!(credits_vtable),
			civ3_base::vtable!(credits_part_vtable),
		);
		let c = cx.ui.windows.part::<Credits>(id);
		let (button_59c, sprite, form, surface, button_1cf4) = (
			c.button_59c.id,
			c.sprite_1498,
			c.form_14c4.id,
			c.surface_1a3c,
			c.button_1cf4.id,
		);
		Button::construct(cx, button_59c);
		sprite_construct(cx, sprite.0);
		Form::construct(cx, form);
		let made = Surface::new(cx);
		cx.es.surfaces[surface.0] = made;
		Button::construct(cx, button_1cf4);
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
		Form::construct(cx, id);
		set_class(
			cx,
			id,
			civ3_base::vtable!(replay_screen_vtable),
			civ3_base::vtable!(replay_screen_part_vtable),
		);
		let r = cx.ui.windows.part::<ReplayScreen>(id);
		let sprites: Vec<Held<Sprite>> = r.sprites().collect();
		let (picker, events, exit, locate) = (r.picker.picker, r.events.id, r.exit.id, r.locate.id);
		for sprite in sprites {
			sprite_construct(cx, sprite.0);
		}
		Picker::construct(cx, picker);
		cx.ui.windows.pickers[picker].picker.vtable = civ3_base::vtable!(replay_picker_vtable);
		ListBox::construct(cx, events);
		Button::construct(cx, exit);
		CheckBox::construct(cx, locate);
		MapView::construct(cx, id);
		let popup_form = get_popup_form(cx);
		let r = cx.ui.windows.part_mut::<ReplayScreen>(id);
		r.popup_form = Some(popup_form);
		r.popup_open = 0;
	}

	/// Its destructor: its members', the last first, and its form's.
	pub fn destruct(cx: &mut UiCx<'_>, id: WindowId) {
		set_class(
			cx,
			id,
			civ3_base::vtable!(replay_screen_vtable),
			civ3_base::vtable!(replay_screen_part_vtable),
		);
		MapView::destruct(cx, id);
		let r = cx.ui.windows.part::<ReplayScreen>(id);
		let sprites: Vec<Held<Sprite>> = r.sprites().collect();
		let (picker, events, exit, locate) = (r.picker.picker, r.events.id, r.exit.id, r.locate.id);
		CheckBox::destruct(cx, locate);
		Button::destruct(cx, exit);
		ListBox::destruct(cx, events);
		cx.ui.windows.pickers[picker].picker.vtable = civ3_base::vtable!(replay_picker_vtable);
		Picker::destruct(cx, picker);
		for sprite in sprites.into_iter().rev() {
			sprite_destruct(cx, sprite.0);
		}
		Form::destruct(cx, id);
	}
}

impl RightClickMenu {
	/// Its constructor: the menu's, then its paging state: from the top,
	/// down.
	pub fn construct(cx: &mut UiCx<'_>, id: WindowId) {
		crate::context_menu::ContextMenu::construct(cx, id);
		set_class(
			cx,
			id,
			civ3_base::vtable!(right_click_menu_vtable),
			civ3_base::vtable!(right_click_menu_part_vtable),
		);
		let scroll = &mut cx.ui.windows.part_mut::<RightClickMenu>(id).scroll;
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
			civ3_base::vtable!(right_click_menu_vtable),
			civ3_base::vtable!(right_click_menu_part_vtable),
		);
		crate::context_menu::ContextMenu::destruct(cx, id);
	}
}

impl NoticePopup {
	/// Its constructor: the game popup's, its timer's, and its flags clear.
	pub fn construct(cx: &mut UiCx<'_>, id: WindowId) {
		GamePopup::construct(cx, id);
		set_class(
			cx,
			id,
			civ3_base::vtable!(notice_popup_vtable),
			civ3_base::vtable!(notice_popup_part_vtable),
		);
		let n = cx.ui.windows.part_mut::<NoticePopup>(id);
		n.timer = EngineTimer::new();
		n.flags = 0;
	}
}

impl HistoryBookEntry {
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

impl HistoryBook {
	/// The book's constructor: the game's popup, its historians and titles,
	/// and its picture, then no ranks, no year and no files read.
	pub fn construct(cx: &mut UiCx<'_>, id: WindowId) {
		GamePopup::construct(cx, id);
		set_class(
			cx,
			id,
			civ3_base::vtable!(history_book_vtable),
			civ3_base::vtable!(history_book_part_vtable),
		);
		let book = cx.ui.windows.part_mut::<HistoryBook>(id);
		for entry in book.historians.iter_mut().chain(book.titles.iter_mut()) {
			entry.construct();
		}
		let picture = book.picture;
		sprite_construct(cx, picture.0);
		let book = cx.ui.windows.part_mut::<HistoryBook>(id);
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
			civ3_base::vtable!(history_book_vtable),
			civ3_base::vtable!(history_book_part_vtable),
		);
		let book = cx.ui.windows.part_mut::<HistoryBook>(id);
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
		let book = cx.ui.windows.part_mut::<HistoryBook>(id);
		for entry in book.titles.iter_mut().rev() {
			entry.destruct();
		}
		for entry in book.historians.iter_mut().rev() {
			entry.destruct();
		}
		GamePopup::destruct(cx, id);
	}

	/// `void delete_instance(uint32_t)`, slot 0x0 (0x0053e1e0).
	pub fn delete_instance(cx: &mut UiCx<'_>, id: WindowId, flags: u32) {
		HistoryBook::destruct(cx, id);
		if flags & 1 != 0 {
			cx.ui.windows.free(cx.es, id);
		}
	}

	/// `void delete_owned(uint32_t)` (0x0053f400): the surface part's, the
	/// book's.
	pub fn delete_owned(cx: &mut UiCx<'_>, id: WindowId, flags: u32) {
		HistoryBook::delete_instance(cx, id, flags);
	}
}

impl HallOfFame {
	/// `void delete_instance(uint32_t)`, slot 0x0: its destructor, its
	/// members' (its form, its background and its two unused sprites, its
	/// button, its lists of scores and its scroll bar).
	pub fn delete_instance(cx: &mut UiCx<'_>, id: WindowId, flags: u32) {
		HallOfFame::destruct(cx, id);
		if flags & 1 != 0 {
			cx.ui.windows.free(cx.es, id);
		}
	}

	/// `void delete_owned(uint32_t)`.
	pub fn delete_owned(cx: &mut UiCx<'_>, id: WindowId, flags: u32) {
		HallOfFame::delete_instance(cx, id, flags);
	}
}

impl UnusedForm {
	/// Its constructor: its form and its sprite.
	pub fn construct(cx: &mut UiCx<'_>, id: WindowId) {
		Form::construct(cx, id);
		set_class(
			cx,
			id,
			civ3_base::vtable!(unused_form_vtable),
			civ3_base::vtable!(unused_form_part_vtable),
		);
		let sprite = cx.ui.windows.part::<UnusedForm>(id).sprite;
		sprite_construct(cx, sprite.0);
	}

	/// Its destructor (0x0052bcf0): its sprite's and its form's.
	pub fn destruct(cx: &mut UiCx<'_>, id: WindowId) {
		set_class(
			cx,
			id,
			civ3_base::vtable!(unused_form_vtable),
			civ3_base::vtable!(unused_form_part_vtable),
		);
		let sprite = cx.ui.windows.part::<UnusedForm>(id).sprite;
		sprite_destruct(cx, sprite.0);
		Form::destruct(cx, id);
	}

	/// `void paint()`, slot 0x58: unimplemented trap, matching the other
	/// dropped advisor slots on `UnusedForm` (`engine::window_classes`).
	pub fn paint(cx: &mut UiCx<'_>, id: WindowId) {
		let _ = (cx, id);
		civ3_base::diagnostics::vtable_dropped_trap("unused_form_vtable", 0x58, "Advisor::paint")
	}

	/// `void delete_instance(uint32_t)`, slot 0x0.
	pub fn delete_instance(cx: &mut UiCx<'_>, id: WindowId, flags: u32) {
		UnusedForm::destruct(cx, id);
		if flags & 1 != 0 {
			cx.ui.windows.free(cx.es, id);
		}
	}

	/// `void delete_owned(uint32_t)`.
	pub fn delete_owned(cx: &mut UiCx<'_>, id: WindowId, flags: u32) {
		UnusedForm::delete_instance(cx, id, flags);
	}
}

impl TileInfo {
	/// Its constructor: its form, its picture and its close button.
	pub fn construct(cx: &mut UiCx<'_>, id: WindowId) {
		Form::construct(cx, id);
		set_class(
			cx,
			id,
			civ3_base::vtable!(tile_info_vtable),
			civ3_base::vtable!(tile_info_part_vtable),
		);
		let t = cx.ui.windows.part::<TileInfo>(id);
		let (background, close) = (t.background, t.close_button.id);
		sprite_construct(cx, background.0);
		Button::construct(cx, close);
	}

	/// Its destructor (0x005aa780): its members', the last first, and its
	/// form's.
	pub fn destruct(cx: &mut UiCx<'_>, id: WindowId) {
		set_class(
			cx,
			id,
			civ3_base::vtable!(tile_info_vtable),
			civ3_base::vtable!(tile_info_part_vtable),
		);
		let t = cx.ui.windows.part::<TileInfo>(id);
		let (background, close) = (t.background, t.close_button.id);
		Button::destruct(cx, close);
		sprite_destruct(cx, background.0);
		Form::destruct(cx, id);
	}

	/// `void delete_instance(uint32_t)`, slot 0x0.
	pub fn delete_instance(cx: &mut UiCx<'_>, id: WindowId, flags: u32) {
		TileInfo::destruct(cx, id);
		if flags & 1 != 0 {
			cx.ui.windows.free(cx.es, id);
		}
	}

	/// `void delete_owned(uint32_t)`.
	pub fn delete_owned(cx: &mut UiCx<'_>, id: WindowId, flags: u32) {
		TileInfo::delete_instance(cx, id, flags);
	}

	/// A click anywhere: its close button's command (0xa).
	pub fn click(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) {
		let _ = (x, y);
		dispatch::invoke_button(cx, id, 0xa);
	}

	/// Its command: 0xa closes it.
	pub fn command(cx: &mut UiCx<'_>, id: WindowId, command: i32) -> u32 {
		if command == 0xa {
			Form::reset_form(cx, id);
		}
		0
	}

	/// Enter and Escape close it.
	pub fn on_key(cx: &mut UiCx<'_>, id: WindowId, character: u32, key: u32) -> u32 {
		let _ = character;
		if key == 0xd || key == 0x1b {
			dispatch::invoke_button(cx, id, 0xa);
		}
		1
	}
}

impl WonderSplash {
	/// The splash's constructor: its form, its eye's sprites, its choices
	/// and its two buttons, then the movie's place.
	pub fn construct(cx: &mut UiCx<'_>, id: WindowId) {
		Form::construct(cx, id);
		set_class(
			cx,
			id,
			civ3_base::vtable!(wonder_movie_vtable),
			civ3_base::vtable!(wonder_movie_part_vtable),
		);
		let w = cx.ui.windows.part::<WonderSplash>(id);
		let (eye, choices, eye_button, close) =
			(w.eye, w.choices.id, w.eye_button.id, w.close_button.id);
		for sprite in eye {
			sprite_construct(cx, sprite.0);
		}
		RadioList::construct(cx, choices);
		Button::construct(cx, eye_button);
		Button::construct(cx, close);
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
			civ3_base::vtable!(wonder_movie_vtable),
			civ3_base::vtable!(wonder_movie_part_vtable),
		);
		let w = cx.ui.windows.part::<WonderSplash>(id);
		let (eye, choices, eye_button, close) =
			(w.eye, w.choices.id, w.eye_button.id, w.close_button.id);
		Button::destruct(cx, close);
		Button::destruct(cx, eye_button);
		RadioList::destruct(cx, choices);
		for sprite in eye.into_iter().rev() {
			sprite_destruct(cx, sprite.0);
		}
		Form::destruct(cx, id);
	}

	/// `void delete_instance(uint32_t)`, slot 0x0.
	pub fn delete_instance(cx: &mut UiCx<'_>, id: WindowId, flags: u32) {
		WonderSplash::destruct(cx, id);
		if flags & 1 != 0 {
			cx.ui.windows.free(cx.es, id);
		}
	}

	/// `void delete_owned(uint32_t)`.
	pub fn delete_owned(cx: &mut UiCx<'_>, id: WindowId, flags: u32) {
		WonderSplash::delete_instance(cx, id, flags);
	}
}

impl TutorialPopup {
	/// Its constructor: the game popup's, then its vtables.
	pub fn construct(cx: &mut UiCx<'_>, id: WindowId) {
		GamePopup::construct(cx, id);
		set_class(
			cx,
			id,
			civ3_base::vtable!(tutorial_popup_vtable),
			civ3_base::vtable!(tutorial_popup_part_vtable),
		);
	}

	/// Its destructor, the game popup's.
	pub fn destruct(cx: &mut UiCx<'_>, id: WindowId) {
		set_class(
			cx,
			id,
			civ3_base::vtable!(tutorial_popup_vtable),
			civ3_base::vtable!(tutorial_popup_part_vtable),
		);
		GamePopup::destruct(cx, id);
	}
}

/// The tutorial's constructor (Tutorial::Tutorial): its DataIO and its
/// counts (the rules' crate's part of it, `Tutorial::construct`), the
/// tutorial screen's lesson popup, and the screen's lesson state cleared
/// (one clear spans both its lesson state and its showing). The record's
/// part and the screen's are of separate objects, so the order between
/// them, the record's first here, changes nothing.
pub fn tutorial_construct(cx: &mut UiCx<'_>) {
	Tutorial::construct(cx.gs);
	let popup = cx.ui.tutorial_screen.lesson_popup.id;
	TutorialPopup::construct(cx, popup);
	let screen = &mut cx.ui.tutorial_screen;
	screen.lesson_state = [0; 0xc4 - 0x78];
	screen.showing = [0; 3];
}

/// The lesson popup's deleting destructor: its destructor is the game
/// popup's.
pub fn tutorial_popup_delete(cx: &mut UiCx<'_>, id: WindowId, flags: u32) -> WindowId {
	TutorialPopup::destruct(cx, id);
	if flags & 1 != 0 {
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
		let a = cx.ui.windows.part_mut::<TradeAdvisor>(id);
		a.offset_unconnected = 0;
		a.offset_connected = 0;
		a.offset_civs = 0;
		a.unknown_22e0 = 0;
		a.civ_ids.fill(-1);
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
		let screen = cx.ui.main_screen.id;
		if cx.ui.windows.part::<MainScreen>(screen).loading != 0 {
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
