//! The screens' classes' methods that their vtables hold, each the
//! function its slot forwards to. Their identities (`class_vtable`,
//! `surface_class`) are the fields their constructors write.

use civ3_engine::audio_helpers::engine_method_zero;
use civ3_engine::game::folded_methods::{method_one, method_one_second};
use civ3_engine::regions::WindowId;
use civ3_engine::timer::Word;

use crate::advisor_base::Advisor;
use crate::advisor_culture::CultureAdvisor;
use crate::advisor_domestic::DomesticAdvisor;
use crate::advisor_foreign::ForeignAdvisor;
use crate::advisor_military::MilitaryAdvisor;
use crate::advisor_science::ScienceAdvisor;
use crate::advisor_trade::TradeAdvisor;
use crate::advisors::advisor_base::{screen_no_advisor, slot_answers_yes};
use crate::advisors::advisor_espionage::window_scroll_notice;
use crate::advisors::advisor_foreign::{foreign_advisor_kind, window_scroll_tracked};
use crate::controls::button_input::control_ignore;
use crate::controls::choice_grid_input::engine_noop_2;
use crate::credits::Credits;
use crate::end_screens::{RankView, VictoryScreen};
use crate::era_splash::EraSplash;
use crate::front_end::WorldSetup;
use crate::game::folded_methods::form_poll_network;
use crate::hall_of_fame_screen::{CampaignScreen, HallOfFame};
use crate::palace_view::PalaceView;
use crate::player_setup::PlayerSetup;
use crate::preferences_screen::AudioPreferences;
use crate::replay_screen::ReplayScreen;
use crate::scenario_list::ScenarioScreen;
use crate::screens::campaign_screen::screen_key_down;
use crate::state::UiCx;
use crate::victory_status::VictoryStatus;
use crate::wonder_splash::WonderSplash;

impl CultureAdvisor {
	/// `uint32_t attach_window(Window*)`.
	pub fn attach_window(cx: &mut UiCx<'_>, id: WindowId, a0: Option<WindowId>) -> u32 {
		CultureAdvisor::kind(cx, id) as u32
	}
	/// `uint32_t is_running_modal()`, slot 0x118.
	pub fn is_running_modal(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		Advisor::poll_jump(cx, id) as u32
	}
	/// `uint32_t input_wheel(int32_t, int32_t, int32_t)`, slot 0x64.
	pub fn input_wheel(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32, a2: i32) -> u32 {
		CultureAdvisor::wheel(cx, id, a0, a1, a2);
		0
	}
	/// `void advisor_screen_made()`, slot 0x184.
	pub fn advisor_screen_made(cx: &mut UiCx<'_>, id: WindowId) {
		CultureAdvisor::init(cx, id)
	}
	/// `uint32_t invoke_button(int32_t)`, slot 0xd4.
	pub fn invoke_button(cx: &mut UiCx<'_>, id: WindowId, a0: i32) -> u32 {
		CultureAdvisor::command(cx, id, a0);
		0
	}
	/// `uint32_t left_button_up(int32_t, int32_t)`, slot 0x74.
	pub fn left_button_up(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) -> u32 {
		CultureAdvisor::left_up(cx, id, a0, a1);
		0
	}
	/// `uint32_t left_double_click(int32_t, int32_t)`, slot 0x98.
	pub fn left_double_click(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) -> u32 {
		CultureAdvisor::double_click(cx, id, a0, a1);
		0
	}
	/// `uint32_t scroll_tracked(int32_t, int32_t)`, slot 0xe4.
	pub fn scroll_tracked(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) -> u32 {
		CultureAdvisor::scrolled(cx, id, a0, a1);
		0
	}
	/// `uint32_t scroll_moved(int32_t, int32_t)`, slot 0xe8.
	pub fn scroll_moved(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) -> u32 {
		CultureAdvisor::scrolled(cx, id, a0, a1);
		0
	}
	/// `void reset()`, slot 0x170.
	pub fn reset(cx: &mut UiCx<'_>, id: WindowId) {
		CultureAdvisor::kind(cx, id);
	}
}

impl DomesticAdvisor {
	/// `uint32_t attach_window(Window*)`.
	pub fn attach_window(cx: &mut UiCx<'_>, id: WindowId, a0: Option<WindowId>) -> u32 {
		engine_method_zero()
	}
	/// `uint32_t is_running_modal()`, slot 0x118.
	pub fn is_running_modal(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		Advisor::poll_jump(cx, id) as u32
	}
	/// `uint32_t input_wheel(int32_t, int32_t, int32_t)`, slot 0x64.
	pub fn input_wheel(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32, a2: i32) -> u32 {
		DomesticAdvisor::wheel(cx, id, a0, a1, a2);
		0
	}
	/// `void advisor_screen_made()`, slot 0x184.
	pub fn advisor_screen_made(cx: &mut UiCx<'_>, id: WindowId) {
		DomesticAdvisor::init(cx, id)
	}
	/// `uint32_t invoke_button(int32_t)`, slot 0xd4.
	pub fn invoke_button(cx: &mut UiCx<'_>, id: WindowId, a0: i32) -> u32 {
		DomesticAdvisor::command(cx, id, a0);
		0
	}
	/// `uint32_t left_button_up(int32_t, int32_t)`, slot 0x74.
	pub fn left_button_up(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) -> u32 {
		DomesticAdvisor::left_up(cx, id, a0, a1);
		0
	}
	/// `uint32_t left_button_down(int32_t, int32_t)`, slot 0x78.
	pub fn left_button_down(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) -> u32 {
		DomesticAdvisor::press(cx, id, a0, a1);
		0
	}
	/// `uint32_t scroll_tracked(int32_t, int32_t)`, slot 0xe4.
	pub fn scroll_tracked(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) -> u32 {
		DomesticAdvisor::scrolled(cx, id, a0, a1);
		0
	}
	/// `uint32_t scroll_moved(int32_t, int32_t)`, slot 0xe8.
	pub fn scroll_moved(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) -> u32 {
		DomesticAdvisor::scrolled(cx, id, a0, a1);
		0
	}
	/// `void reset()`, slot 0x170.
	pub fn reset(cx: &mut UiCx<'_>, id: WindowId) {
		engine_method_zero();
	}
	/// `uint32_t left_released(int32_t, int32_t)`.
	pub fn left_released(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) -> u32 {
		DomesticAdvisor::release_drag(cx, id, a0, a1);
		0
	}
	/// `int32_t kind()`.
	pub fn kind(cx: &mut UiCx<'_>, id: WindowId) -> i32 {
		engine_method_zero() as i32
	}
}

impl ForeignAdvisor {
	/// `uint32_t attach_window(Window*)`.
	pub fn attach_window(cx: &mut UiCx<'_>, id: WindowId, a0: Option<WindowId>) -> u32 {
		foreign_advisor_kind(cx, id) as u32
	}
	/// `uint32_t is_running_modal()`, slot 0x118.
	pub fn is_running_modal(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		ForeignAdvisor::poll(cx, id) as u32
	}
	/// `uint32_t invoke_button(int32_t)`, slot 0xd4.
	pub fn invoke_button(cx: &mut UiCx<'_>, id: WindowId, a0: i32) -> u32 {
		ForeignAdvisor::on_button(cx, id, a0);
		0
	}
	/// `void mouse_move(uint32_t, uint32_t)`, slot 0x6c.
	pub fn mouse_move(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: u32) {
		ForeignAdvisor::on_move(cx, id, a0 as i32, a1 as i32)
	}
	/// `uint32_t left_button_up(int32_t, int32_t)`, slot 0x74.
	pub fn left_button_up(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) -> u32 {
		ForeignAdvisor::on_left(cx, id, a0, a1);
		0
	}
	/// `uint32_t left_double_click(int32_t, int32_t)`, slot 0x98.
	pub fn left_double_click(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) -> u32 {
		ForeignAdvisor::on_double(cx, id, a0, a1);
		0
	}
	/// `uint32_t scroll_tracked(int32_t, int32_t)`, slot 0xe4.
	pub fn scroll_tracked(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) -> u32 {
		window_scroll_tracked(cx, id, a0 as u32, a1 as u32)
	}
	/// `uint32_t scroll_moved(int32_t, int32_t)`, slot 0xe8.
	pub fn scroll_moved(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) -> u32 {
		ForeignAdvisor::scrolled(cx, id, a0, a1);
		0
	}
	/// `uint32_t key_down(uint32_t, int32_t)`, slot 0x8c.
	pub fn key_down(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: i32) -> u32 {
		control_ignore(Word::Window(id), a0, a1 as u32)
	}
	/// `void paint()`, slot 0x58.
	pub fn paint(cx: &mut UiCx<'_>, id: WindowId) {
		ForeignAdvisor::draw(cx, id)
	}
	/// `void reset()`, slot 0x170.
	pub fn reset(cx: &mut UiCx<'_>, id: WindowId) {
		foreign_advisor_kind(cx, id);
	}
	/// `void right_up(uint32_t, uint32_t)`.
	pub fn right_up(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: u32) {
		ForeignAdvisor::on_right(cx, id, a0 as i32, a1 as i32)
	}
	/// `int32_t kind()`.
	pub fn kind(cx: &mut UiCx<'_>, id: WindowId) -> i32 {
		foreign_advisor_kind(cx, id)
	}
	/// `uint8_t may_close()`.
	pub fn may_close(cx: &mut UiCx<'_>, id: WindowId) -> u8 {
		u8::from(ForeignAdvisor::can_close(cx, id))
	}
}

impl MilitaryAdvisor {
	/// `uint32_t attach_window(Window*)`.
	pub fn attach_window(cx: &mut UiCx<'_>, id: WindowId, a0: Option<WindowId>) -> u32 {
		MilitaryAdvisor::kind(cx, id) as u32
	}
	/// `uint32_t is_running_modal()`, slot 0x118.
	pub fn is_running_modal(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		Advisor::poll_jump(cx, id) as u32
	}
	/// `uint32_t input_wheel(int32_t, int32_t, int32_t)`, slot 0x64.
	pub fn input_wheel(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32, a2: i32) -> u32 {
		MilitaryAdvisor::wheel(cx, id, a0, a1, a2);
		0
	}
	/// `uint32_t invoke_button(int32_t)`, slot 0xd4.
	pub fn invoke_button(cx: &mut UiCx<'_>, id: WindowId, a0: i32) -> u32 {
		MilitaryAdvisor::scrolled(cx, id, a0);
		0
	}
	/// `uint32_t left_button_up(int32_t, int32_t)`, slot 0x74.
	pub fn left_button_up(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) -> u32 {
		MilitaryAdvisor::left_click(cx, id, a0, a1);
		0
	}
	/// `uint32_t scroll_tracked(int32_t, int32_t)`, slot 0xe4.
	pub fn scroll_tracked(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) -> u32 {
		MilitaryAdvisor::set_scroll(cx, id, a0, a1 as u32);
		0
	}
	/// `uint32_t scroll_moved(int32_t, int32_t)`, slot 0xe8.
	pub fn scroll_moved(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) -> u32 {
		MilitaryAdvisor::track_scroll(cx, id, a0, a1 as u32);
		0
	}
	/// `void paint()`, slot 0x58.
	pub fn paint(cx: &mut UiCx<'_>, id: WindowId) {
		MilitaryAdvisor::draw(cx, id)
	}
	/// `void reset()`, slot 0x170.
	pub fn reset(cx: &mut UiCx<'_>, id: WindowId) {
		MilitaryAdvisor::kind(cx, id);
	}
	/// `void right_up(uint32_t, uint32_t)`.
	pub fn right_up(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: u32) {
		MilitaryAdvisor::right_click(cx, id, a0 as i32, a1 as i32)
	}
	/// `uint8_t may_close()`.
	pub fn may_close(cx: &mut UiCx<'_>, id: WindowId) -> u8 {
		u8::from(slot_answers_yes(cx, id))
	}
}

impl ScienceAdvisor {
	/// `uint32_t attach_window(Window*)`.
	pub fn attach_window(cx: &mut UiCx<'_>, id: WindowId, a0: Option<WindowId>) -> u32 {
		screen_no_advisor(cx, id) as u32
	}
	/// `uint32_t invoke_button(int32_t)`, slot 0xd4.
	pub fn invoke_button(cx: &mut UiCx<'_>, id: WindowId, a0: i32) -> u32 {
		ScienceAdvisor::button(cx, id, a0);
		0
	}
	/// `uint32_t left_button_up(int32_t, int32_t)`, slot 0x74.
	pub fn left_button_up(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) -> u32 {
		ScienceAdvisor::click(cx, id, a0, a1);
		0
	}
	/// `void reset()`, slot 0x170.
	pub fn reset(cx: &mut UiCx<'_>, id: WindowId) {
		screen_no_advisor(cx, id);
	}
	/// `int32_t kind()`.
	pub fn kind(cx: &mut UiCx<'_>, id: WindowId) -> i32 {
		screen_no_advisor(cx, id)
	}
}

impl TradeAdvisor {
	/// `uint32_t attach_window(Window*)`.
	pub fn attach_window(cx: &mut UiCx<'_>, id: WindowId, a0: Option<WindowId>) -> u32 {
		method_one()
	}
	/// `uint32_t input_wheel(int32_t, int32_t, int32_t)`, slot 0x64.
	pub fn input_wheel(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32, a2: i32) -> u32 {
		TradeAdvisor::wheel(cx, id, a0, a1, a2);
		0
	}
	/// `uint32_t invoke_button(int32_t)`, slot 0xd4.
	pub fn invoke_button(cx: &mut UiCx<'_>, id: WindowId, a0: i32) -> u32 {
		TradeAdvisor::button(cx, id, a0);
		0
	}
	/// `void mouse_move(uint32_t, uint32_t)`, slot 0x6c.
	pub fn mouse_move(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: u32) {
		TradeAdvisor::r#move(cx, id, a0 as i32, a1 as i32)
	}
	/// `uint32_t left_button_up(int32_t, int32_t)`, slot 0x74.
	pub fn left_button_up(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) -> u32 {
		TradeAdvisor::click(cx, id, a0, a1);
		0
	}
	/// `uint32_t left_double_click(int32_t, int32_t)`, slot 0x98.
	pub fn left_double_click(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) -> u32 {
		TradeAdvisor::double_click(cx, id, a0, a1);
		0
	}
	/// `uint32_t scroll_tracked(int32_t, int32_t)`, slot 0xe4.
	pub fn scroll_tracked(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) -> u32 {
		TradeAdvisor::scrolled(cx, id, a0, a1);
		0
	}
	/// `uint32_t scroll_moved(int32_t, int32_t)`, slot 0xe8.
	pub fn scroll_moved(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) -> u32 {
		TradeAdvisor::scrolled(cx, id, a0, a1);
		0
	}
	/// `void reset()`, slot 0x170.
	pub fn reset(cx: &mut UiCx<'_>, id: WindowId) {
		method_one();
	}
	/// `void right_up(uint32_t, uint32_t)`.
	pub fn right_up(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: u32) {
		TradeAdvisor::right_click(cx, id, a0 as i32, a1 as i32)
	}
	/// `int32_t kind()`.
	pub fn kind(cx: &mut UiCx<'_>, id: WindowId) -> i32 {
		method_one() as i32
	}
	/// `uint8_t may_close()`.
	pub fn may_close(cx: &mut UiCx<'_>, id: WindowId) -> u8 {
		u8::from(slot_answers_yes(cx, id))
	}
}

impl AudioPreferences {
	/// `uint32_t is_running_modal()`, slot 0x118.
	pub fn is_running_modal(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		AudioPreferences::poll(cx, id)
	}
	/// `uint32_t invoke_button(int32_t)`, slot 0xd4.
	pub fn invoke_button(cx: &mut UiCx<'_>, id: WindowId, a0: i32) -> u32 {
		AudioPreferences::command(cx, id, a0)
	}
	/// `uint32_t scroll_tracked(int32_t, int32_t)`, slot 0xe4.
	pub fn scroll_tracked(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) -> u32 {
		AudioPreferences::scrolled(cx, id, a0 as u32, a1)
	}
	/// `uint32_t scroll_moved(int32_t, int32_t)`, slot 0xe8.
	pub fn scroll_moved(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) -> u32 {
		window_scroll_notice(cx, id, a0 as u32, a1 as u32)
	}
	/// `uint32_t close()`, slot 0x8.
	pub fn close(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		AudioPreferences::close_prefs(cx, id)
	}
	/// `uint32_t key_down(uint32_t, int32_t)`, slot 0x8c.
	pub fn key_down(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: i32) -> u32 {
		AudioPreferences::on_key(cx, id, a0, a1 as u32)
	}
	/// `void paint()`, slot 0x58.
	pub fn paint(cx: &mut UiCx<'_>, id: WindowId) {
		AudioPreferences::paint_prefs(cx, id);
	}
}

impl CampaignScreen {
	/// `uint32_t is_running_modal()`, slot 0x118.
	pub fn is_running_modal(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		method_one_second()
	}
	/// `uint32_t invoke_button(int32_t)`, slot 0xd4.
	pub fn invoke_button(cx: &mut UiCx<'_>, id: WindowId, a0: i32) -> u32 {
		CampaignScreen::button(cx, id, a0);
		0
	}
	/// `uint32_t left_button_up(int32_t, int32_t)`, slot 0x74.
	pub fn left_button_up(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) -> u32 {
		engine_noop_2(Word::Window(id), a0 as u32, a1 as u32)
	}
	/// `void list_row_chosen(int32_t)`.
	pub fn list_row_chosen(cx: &mut UiCx<'_>, id: WindowId, a0: i32) {
		CampaignScreen::list_chosen(cx, id, a0);
	}
	/// `uint32_t key_down(uint32_t, int32_t)`, slot 0x8c.
	pub fn key_down(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: i32) -> u32 {
		screen_key_down(cx, id, a0 as i32, a1)
	}
}

impl Credits {
	/// `uint32_t is_running_modal()`, slot 0x118.
	pub fn is_running_modal(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		method_one_second()
	}
	/// `void mouse_move(uint32_t, uint32_t)`, slot 0x6c.
	pub fn mouse_move(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: u32) {
		engine_noop_2(Word::Window(id), a0, a1);
	}
	/// `uint32_t left_button_up(int32_t, int32_t)`, slot 0x74.
	pub fn left_button_up(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) -> u32 {
		engine_noop_2(Word::Window(id), a0 as u32, a1 as u32)
	}
	/// `uint32_t left_button_down(int32_t, int32_t)`, slot 0x78.
	pub fn left_button_down(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) -> u32 {
		engine_noop_2(Word::Window(id), a0 as u32, a1 as u32)
	}
	/// `void right_down(uint32_t, uint32_t)`, slot 0x84.
	pub fn right_down(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: u32) {
		engine_noop_2(Word::Window(id), a0, a1);
	}
}

impl EraSplash {
	/// `uint32_t is_running_modal()`, slot 0x118.
	pub fn is_running_modal(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		EraSplash::tick(cx, id)
	}
	/// `uint32_t invoke_button(int32_t)`, slot 0xd4.
	pub fn invoke_button(cx: &mut UiCx<'_>, id: WindowId, a0: i32) -> u32 {
		EraSplash::command(cx, id, a0);
		0
	}
	/// `uint32_t key_down(uint32_t, int32_t)`, slot 0x8c.
	pub fn key_down(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: i32) -> u32 {
		EraSplash::on_key(cx, id, a0 as i32, a1)
	}
}

impl HallOfFame {
	/// `uint32_t is_running_modal()`, slot 0x118.
	pub fn is_running_modal(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		HallOfFame::tick(cx, id)
	}
	/// `uint32_t invoke_button(int32_t)`, slot 0xd4.
	pub fn invoke_button(cx: &mut UiCx<'_>, id: WindowId, a0: i32) -> u32 {
		HallOfFame::command(cx, id, a0);
		0
	}
	/// `void mouse_move(uint32_t, uint32_t)`, slot 0x6c.
	pub fn mouse_move(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: u32) {
		HallOfFame::r#move(cx, id, a0 as i32, a1 as i32)
	}
	/// `uint32_t left_button_up(int32_t, int32_t)`, slot 0x74.
	pub fn left_button_up(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) -> u32 {
		HallOfFame::left_down(cx, id, a0, a1);
		0
	}
	/// `uint32_t scroll_tracked(int32_t, int32_t)`, slot 0xe4.
	pub fn scroll_tracked(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) -> u32 {
		engine_noop_2(Word::Window(id), a0 as u32, a1 as u32)
	}
	/// `uint32_t scroll_moved(int32_t, int32_t)`, slot 0xe8.
	pub fn scroll_moved(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) -> u32 {
		engine_noop_2(Word::Window(id), a0 as u32, a1 as u32)
	}
	/// `uint32_t key_down(uint32_t, int32_t)`, slot 0x8c.
	pub fn key_down(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: i32) -> u32 {
		screen_key_down(cx, id, a0 as i32, a1)
	}
}

impl PalaceView {
	/// `uint32_t is_running_modal()`, slot 0x118.
	pub fn is_running_modal(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		form_poll_network(cx)
	}
	/// `uint32_t invoke_button(int32_t)`, slot 0xd4.
	pub fn invoke_button(cx: &mut UiCx<'_>, id: WindowId, a0: i32) -> u32 {
		PalaceView::command(cx, id, a0);
		0
	}
	/// `void mouse_move(uint32_t, uint32_t)`, slot 0x6c.
	pub fn mouse_move(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: u32) {
		PalaceView::hover_at(cx, id, a0 as i32, a1 as i32)
	}
	/// `uint32_t left_button_up(int32_t, int32_t)`, slot 0x74.
	pub fn left_button_up(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) -> u32 {
		PalaceView::click(cx, id, a0, a1);
		0
	}
	/// `uint32_t key_down(uint32_t, int32_t)`, slot 0x8c.
	pub fn key_down(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: i32) -> u32 {
		PalaceView::on_key(cx, id, a0 as i32, a1)
	}
	/// `void right_up(uint32_t, uint32_t)`.
	pub fn right_up(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: u32) {
		engine_noop_2(Word::Window(id), a0, a1);
	}
}

impl PlayerSetup {
	/// `uint32_t invoke_button(int32_t)`, slot 0xd4.
	pub fn invoke_button(cx: &mut UiCx<'_>, id: WindowId, a0: i32) -> u32 {
		PlayerSetup::command(cx, id, a0);
		0
	}
	/// `void mouse_move(uint32_t, uint32_t)`, slot 0x6c.
	pub fn mouse_move(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: u32) {
		PlayerSetup::r#move(cx, id, a0 as i32, a1 as i32)
	}
	/// `uint32_t left_button_up(int32_t, int32_t)`, slot 0x74.
	pub fn left_button_up(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) -> u32 {
		PlayerSetup::left_up(cx, id, a0, a1);
		0
	}
	/// `uint32_t key_down(uint32_t, int32_t)`, slot 0x8c.
	pub fn key_down(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: i32) -> u32 {
		PlayerSetup::on_key(cx, id, a0 as i32, a1)
	}
	/// `void right_up(uint32_t, uint32_t)`.
	pub fn right_up(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: u32) {
		PlayerSetup::right_click(cx, id, a0 as i32, a1 as i32)
	}
}

impl RankView {
	/// `void mouse_move(uint32_t, uint32_t)`, slot 0x6c.
	pub fn mouse_move(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: u32) {
		RankView::r#move(cx, id, a0 as i32, a1 as i32)
	}
	/// `uint32_t left_button_down(int32_t, int32_t)`, slot 0x78.
	pub fn left_button_down(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) -> u32 {
		RankView::click(cx, id, a0, a1);
		0
	}
	/// `uint32_t key_down(uint32_t, int32_t)`, slot 0x8c.
	pub fn key_down(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: i32) -> u32 {
		RankView::on_key(cx, id, a0, a1 as u32)
	}
}

impl ReplayScreen {
	/// `uint32_t is_running_modal()`, slot 0x118.
	pub fn is_running_modal(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		ReplayScreen::tick(cx, id)
	}
	/// `uint32_t invoke_button(int32_t)`, slot 0xd4.
	pub fn invoke_button(cx: &mut UiCx<'_>, id: WindowId, a0: i32) -> u32 {
		ReplayScreen::command(cx, id, a0);
		0
	}
	/// `void mouse_move(uint32_t, uint32_t)`, slot 0x6c.
	pub fn mouse_move(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: u32) {
		ReplayScreen::r#move(cx, id, a0 as i32, a1 as i32)
	}
	/// `uint32_t left_button_up(int32_t, int32_t)`, slot 0x74.
	pub fn left_button_up(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) -> u32 {
		ReplayScreen::left_up(cx, id, a0, a1);
		0
	}
	/// `uint32_t key_down(uint32_t, int32_t)`, slot 0x8c.
	pub fn key_down(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: i32) -> u32 {
		ReplayScreen::on_key(cx, id, a0 as i32, a1)
	}
}

impl ScenarioScreen {
	/// `uint32_t is_running_modal()`, slot 0x118.
	pub fn is_running_modal(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		method_one_second()
	}
	/// `uint32_t invoke_button(int32_t)`, slot 0xd4.
	pub fn invoke_button(cx: &mut UiCx<'_>, id: WindowId, a0: i32) -> u32 {
		ScenarioScreen::button(cx, id, a0);
		0
	}
	/// `void list_selection(int32_t)`.
	pub fn list_selection(cx: &mut UiCx<'_>, id: WindowId, a0: i32) {
		ScenarioScreen::choose(cx, id, a0)
	}
	/// `void list_row_chosen(int32_t)`.
	pub fn list_row_chosen(cx: &mut UiCx<'_>, id: WindowId, a0: i32) {
		ScenarioScreen::select_scenario(cx, id, a0 as u32)
	}
}

impl VictoryScreen {
	/// `void mouse_move(uint32_t, uint32_t)`, slot 0x6c.
	pub fn mouse_move(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: u32) {
		VictoryScreen::r#move(cx, id, a0 as i32, a1 as i32)
	}
	/// `uint32_t left_button_down(int32_t, int32_t)`, slot 0x78.
	pub fn left_button_down(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) -> u32 {
		VictoryScreen::click(cx, id, a0, a1);
		0
	}
	/// `uint32_t key_down(uint32_t, int32_t)`, slot 0x8c.
	pub fn key_down(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: i32) -> u32 {
		VictoryScreen::on_key(cx, id, a0, a1 as u32) as u32
	}
}

impl VictoryStatus {
	/// `uint32_t is_running_modal()`, slot 0x118.
	pub fn is_running_modal(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		form_poll_network(cx)
	}
	/// `uint32_t input_wheel(int32_t, int32_t, int32_t)`, slot 0x64.
	pub fn input_wheel(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32, a2: i32) -> u32 {
		VictoryStatus::wheel(cx, id, a0, a1, a2);
		0
	}
	/// `uint32_t invoke_button(int32_t)`, slot 0xd4.
	pub fn invoke_button(cx: &mut UiCx<'_>, id: WindowId, a0: i32) -> u32 {
		VictoryStatus::command(cx, id, a0);
		0
	}
	/// `uint32_t press_key(uint32_t)`, slot 0x90.
	pub fn press_key(cx: &mut UiCx<'_>, id: WindowId, a0: u32) -> u32 {
		VictoryStatus::raw_key(cx, id, a0 as i32)
	}
	/// `uint32_t left_button_up(int32_t, int32_t)`, slot 0x74.
	pub fn left_button_up(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) -> u32 {
		engine_noop_2(Word::Window(id), a0 as u32, a1 as u32)
	}
	/// `uint32_t scroll_tracked(int32_t, int32_t)`, slot 0xe4.
	pub fn scroll_tracked(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) -> u32 {
		window_scroll_tracked(cx, id, a0 as u32, a1 as u32)
	}
	/// `uint32_t scroll_moved(int32_t, int32_t)`, slot 0xe8.
	pub fn scroll_moved(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) -> u32 {
		VictoryStatus::scroll_dragged(cx, id, a0, a1);
		0
	}
	/// `uint32_t key_down(uint32_t, int32_t)`, slot 0x8c.
	pub fn key_down(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: i32) -> u32 {
		VictoryStatus::on_key(cx, id, a0 as i32, a1)
	}
}

impl WonderSplash {
	/// `uint32_t is_running_modal()`, slot 0x118.
	pub fn is_running_modal(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		WonderSplash::idle(cx, id) as u32
	}
	/// `uint32_t invoke_button(int32_t)`, slot 0xd4.
	pub fn invoke_button(cx: &mut UiCx<'_>, id: WindowId, a0: i32) -> u32 {
		WonderSplash::button(cx, id, a0);
		0
	}
	/// `void mouse_move(uint32_t, uint32_t)`, slot 0x6c.
	pub fn mouse_move(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: u32) {
		WonderSplash::r#move(cx, id, a0 as i32, a1 as i32)
	}
	/// `uint32_t left_button_up(int32_t, int32_t)`, slot 0x74.
	pub fn left_button_up(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) -> u32 {
		WonderSplash::click(cx, id, a0, a1);
		0
	}
	/// `uint32_t key_down(uint32_t, int32_t)`, slot 0x8c.
	pub fn key_down(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: i32) -> u32 {
		WonderSplash::on_key(cx, id, a0, a1) as u32
	}
	/// `void right_up(uint32_t, uint32_t)`.
	pub fn right_up(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: u32) {
		WonderSplash::click(cx, id, a0 as i32, a1 as i32)
	}
}

impl WorldSetup {
	/// `uint32_t invoke_button(int32_t)`, slot 0xd4.
	pub fn invoke_button(cx: &mut UiCx<'_>, id: WindowId, a0: i32) -> u32 {
		WorldSetup::command(cx, id, a0);
		0
	}
	/// `void mouse_move(uint32_t, uint32_t)`, slot 0x6c.
	pub fn mouse_move(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: u32) {
		WorldSetup::r#move(cx, id, a0 as i32, a1 as i32)
	}
	/// `uint32_t left_button_up(int32_t, int32_t)`, slot 0x74.
	pub fn left_button_up(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) -> u32 {
		WorldSetup::left_up(cx, id, a0, a1);
		0
	}
	/// `uint32_t key_down(uint32_t, int32_t)`, slot 0x8c.
	pub fn key_down(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: i32) -> u32 {
		WorldSetup::on_key(cx, id, a0 as i32, a1)
	}
}
