//! Another player's wonder begun, as the travelers report it on the main
//! screen, and the summaries' callbacks that open an advisor.

use civ3_engine::graphics::snippets::{text_param_link, text_param_string};
use civ3_engine::regions::WindowId;
use civ3_game::biq::building::civilopedia_kind;
use civ3_game::player::Player;
use civ3_game::state::scenario;

use crate::advisors_form::AdvisorsForm;
use crate::civilopedia::Civilopedia;
use crate::dispatch;
use crate::main_screen::{MainGui, MainScreen, NoticeAction};
use crate::state::UiCx;

mod source_literals {
	pub const STR_SUMMARY_TRAVELERS_REPORT: &[u8] = b"SUMMARY_TRAVELERS_REPORT";
	pub const STR_VERBOSE_TRAVELERS_REPORT: &[u8] = b"VERBOSE_TRAVELERS_REPORT";
}

const NONE: u32 = 0xffff_ffff;
/// The game's preference of the travelers' reports (Game::preferences
/// [likely]).
const TRAVELERS_REPORTS: u32 = 0x400_0000;
/// The foreign and the culture advisor's indexes among the advisors
/// [likely].
const FOREIGN_ADVISOR: i32 = 3;
const CULTURE_ADVISOR: i32 = 4;

/// The summary's callback of a travelers' report: the culture advisor
/// opened unless the summary was closed [likely].
pub fn summary_open_culture_advisor(cx: &mut UiCx<'_>, closed: i32) {
	if closed == 0 {
		let advisors = cx.ui.advisors.id;
		AdvisorsForm::open_advisor(cx, advisors, CULTURE_ADVISOR);
	}
}

/// The same of a civilization destroyed (MainScreen::civ_destroyed's): the
/// foreign advisor.
pub fn summary_open_foreign_advisor(cx: &mut UiCx<'_>, closed: i32) {
	if closed == 0 {
		let advisors = cx.ui.advisors.id;
		AdvisorsForm::open_advisor(cx, advisors, FOREIGN_ADVISOR);
	}
}

impl MainScreen {
	/// Another `player` in contact with the screen's player begun wonder
	/// `building` (its absolute value): the travelers' report shown and
	/// summed up, where the game reports them and the screen's player's
	/// turn does not wait.
	pub fn wonder_started(cx: &mut UiCx<'_>, id: WindowId, player: i32, building: i32) {
		let b = if building < 0 {
			0u32.wrapping_sub(building as u32) as i32
		} else {
			building
		};
		if cx.gs.game.preferences & TRAVELERS_REPORTS == 0 {
			return;
		}
		let s = cx.ui.windows.part::<MainScreen>(id);
		let screen = s.screen_player;
		if player == screen || s.turn_waiting != 0 {
			return;
		}
		if cx.gs.players[screen as usize].contact[player as usize] & 1 == 0 {
			return;
		}
		let noun = Player::civ_noun(&mut cx.rules(), player);
		text_param_string(cx.es, 0, &noun, NONE as i32, NONE as i32);
		let name = scenario::building(cx.gs, b).name.view().to_vec();
		text_param_string(cx.es, 1, &name, NONE as i32, NONE as i32);
		let kind = civilopedia_kind(cx.gs, b as u32);
		let pedia = cx.ui.civilopedia.id;
		let link = Civilopedia::linked_entry(cx.ui, pedia, b, kind as i32) as u32;
		text_param_link(cx.es, 0, &name, link as i32);
		let gui = cx.ui.windows.part::<MainScreen>(id).main_gui.id;
		let notice_window = cx.ui.windows.part::<MainGui>(gui).notice_window.id;
		let script = cx.ui.script_path.view().to_vec();
		dispatch::set_script_text(
			cx,
			notice_window,
			&script,
			source_literals::STR_VERBOSE_TRAVELERS_REPORT,
			-1,
			None,
			0,
			None,
		);
		MainGui::show_notice(
			cx,
			gui,
			source_literals::STR_SUMMARY_TRAVELERS_REPORT,
			Some(NoticeAction::SummaryOpenCultureAdvisor),
		);
	}
}
