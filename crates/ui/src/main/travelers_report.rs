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
	civ3_base::string!(pub str_summary_travelers_report = b"SUMMARY_TRAVELERS_REPORT");
	civ3_base::string!(pub str_verbose_travelers_report = b"VERBOSE_TRAVELERS_REPORT");
}

const none: u32 = 0xffff_ffff;
/// The game's preference of the travelers' reports (Game::preferences
/// [likely]).
const travelers_reports: u32 = 0x400_0000;
/// The foreign and the culture advisor's indexes among the advisors
/// [likely].
const foreign_advisor: i32 = 3;
const culture_advisor: i32 = 4;

/// The summary's callback of a travelers' report: the culture advisor
/// opened unless the summary was closed [likely].
pub fn summary_open_culture_advisor(cx: &mut UiCx<'_>, closed: i32) {
	if closed == 0 {
		let advisors = cx.ui.advisors.id;
		AdvisorsForm::open_advisor(cx, advisors, culture_advisor);
	}
}

/// The same of a civilization destroyed (MainScreen::civ_destroyed's): the
/// foreign advisor.
pub fn summary_open_foreign_advisor(cx: &mut UiCx<'_>, closed: i32) {
	if closed == 0 {
		let advisors = cx.ui.advisors.id;
		AdvisorsForm::open_advisor(cx, advisors, foreign_advisor);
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
		if cx.gs.game.preferences & travelers_reports == 0 {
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
		text_param_string(cx.es, 0, &noun, none as i32, none as i32);
		let name = scenario::building(cx.gs, b).name.view().to_vec();
		text_param_string(cx.es, 1, &name, none as i32, none as i32);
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
			source_literals::str_verbose_travelers_report.get(),
			-1,
			None,
			0,
			None,
		);
		MainGui::show_notice(
			cx,
			gui,
			source_literals::str_summary_travelers_report.get(),
			Some(NoticeAction::summary_open_culture_advisor),
		);
	}
}
