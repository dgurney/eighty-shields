//! Another player's wonder begun, as the travelers report it on the main
//! screen, and the summaries' callbacks that open an advisor.

use civ3_engine::graphics::snippets::{text_param_link, text_param_string};
use civ3_engine::regions::WindowId;
use civ3_game::biq::building::civilopedia_kind;
use civ3_game::game::Game;
use civ3_game::player::Leader;
use civ3_game::state::scenario;

use crate::advisors_form::AdvisorWindow;
use crate::civilopedia::Civilopedia;
use crate::dispatch;
use crate::main_screen::{Console, GameInterface, NoticeAction};
use crate::state::UiCx;

mod source_literals {
	pub const STR_SUMMARY_TRAVELERS_REPORT: &[u8] = b"SUMMARY_TRAVELERS_REPORT";
	pub const STR_VERBOSE_TRAVELERS_REPORT: &[u8] = b"VERBOSE_TRAVELERS_REPORT";
}

const NONE: u32 = 0xffff_ffff;
const FOREIGN_ADVISOR: i32 = 3;
const CULTURE_ADVISOR: i32 = 4;

pub fn advisor_msg_handler_travelers_report(cx: &mut UiCx<'_>, popup_result: i32) {
	if popup_result == 0 {
		let advisors = cx.ui.advisors.id;
		AdvisorWindow::open_advisor(cx, advisors, CULTURE_ADVISOR);
	}
}

pub fn advisor_msg_handler_civ_destroyed(cx: &mut UiCx<'_>, popup_result: i32) {
	if popup_result == 0 {
		let advisors = cx.ui.advisors.id;
		AdvisorWindow::open_advisor(cx, advisors, FOREIGN_ADVISOR);
	}
}

impl Console {
	/// Another `player` in contact with the screen's player begun wonder
	/// `building` (its absolute value): the travelers' report shown and
	/// summed up, where the game reports them and the screen's player's
	/// turn does not wait.
	pub fn show_traveler_report(cx: &mut UiCx<'_>, id: WindowId, player: i32, building: i32) {
		let b = building.wrapping_abs();
		if cx.gs.game.preferences & Game::SHOW_WONDER_INITIATION == 0 {
			return;
		}
		let console = cx.ui.windows.part::<Console>(id);
		let screen = console.screen_player;
		if player == screen || console.turn_waiting != 0 {
			return;
		}
		if cx.gs.players[screen as usize].contact[player as usize] & 1 == 0 {
			return;
		}
		let noun = Leader::civ_noun(&mut cx.rules(), player);
		text_param_string(cx.es, 0, &noun, NONE as i32, NONE as i32);
		let name = scenario::building(cx.gs, b).name.view().to_vec();
		text_param_string(cx.es, 1, &name, NONE as i32, NONE as i32);
		let kind = civilopedia_kind(cx.gs, b as u32);
		let pedia = cx.ui.civilopedia.id;
		let link = Civilopedia::entry_index(cx.ui, pedia, b, kind as i32);
		text_param_link(cx.es, 0, &name, link);
		let gui = cx.ui.windows.part::<Console>(id).game_interface.id;
		let notice_window = cx.ui.windows.part::<GameInterface>(gui).notice_window.id;
		let script = cx.ui.script_path.view().to_vec();
		dispatch::start_popup(
			cx,
			notice_window,
			&script,
			source_literals::STR_VERBOSE_TRAVELERS_REPORT,
			-1,
			None,
			0,
			None,
		);
		GameInterface::show_advisor_message(
			cx,
			gui,
			source_literals::STR_SUMMARY_TRAVELERS_REPORT,
			Some(NoticeAction::TravelersReport),
		);
	}
}
