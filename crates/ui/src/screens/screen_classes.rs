//! The screens' classes' methods that their vtables hold, each the
//! function its slot forwards to. Their identities (`class_vtable`,
//! `surface_class`) are the fields their constructors write.

use civ3_engine::regions::WindowId;
use civ3_engine::timer::Word;

use crate::advisor_base::AdvisorChild;
use crate::advisor_culture::CultureAdvisor;
use crate::advisor_domestic::DomesticAdvisor;
use crate::advisor_foreign::ForeignAdvisor;
use crate::advisor_military::MilitaryAdvisor;
use crate::advisor_soren::SorenAdvisor;
use crate::advisor_trade::TradeAdvisor;
use crate::advisors::advisor_base::screen_no_advisor;
use crate::advisors::advisor_espionage::window_scroll_notice;
use crate::advisors::advisor_foreign::{foreign_advisor_kind, window_scroll_tracked};
use crate::controls::button_input::control_ignore;
use crate::credits::Credits;
use crate::end_screens::{RankView, VictoryScreen};
use crate::era_splash::EraSplash;
use crate::front_end::WorldSetup;
use crate::game::folded_methods::form_poll_network;
use crate::hall_of_fame_screen::{CampaignRecordWindow, HallOfFame};
use crate::palace_view::PalaceView;
use crate::player_setup::PlayerSetup;
use crate::preferences_screen::PreferencesWindow;
use crate::replay_screen::ReplayScreen;
use crate::scenario_list::ScenarioScreen;
use crate::screens::campaign_screen::screen_key_down;
use crate::state::UiCx;
use crate::victory_status::HistographView;
use crate::wonder_splash::WonderSplash;

impl CultureAdvisor {
	/// `uint32_t attach_window(Window*)`.
	pub fn attach_window(_cx: &mut UiCx<'_>, _id: WindowId) -> u32 {
		CultureAdvisor::advisor_type() as u32
	}
	/// `uint32_t on_modal()`, slot 0x118.
	pub fn on_modal(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		AdvisorChild::poll_jump(cx, id) as u32
	}
	/// `uint32_t on_mouse_wheel(int32_t, int32_t, int32_t)`, slot 0x64.
	pub fn on_mouse_wheel(cx: &mut UiCx<'_>, id: WindowId, delta: i32, x: i32) -> u32 {
		CultureAdvisor::wheel(cx, id, delta, x);
		0
	}
	/// `void on_advisor_init()`, slot 0x184.
	pub fn on_advisor_init(cx: &mut UiCx<'_>, id: WindowId) {
		CultureAdvisor::init(cx, id)
	}
	/// `uint32_t on_button_clicked(int32_t)`, slot 0xd4.
	pub fn on_button_clicked(cx: &mut UiCx<'_>, id: WindowId, button: i32) -> u32 {
		CultureAdvisor::command(cx, id, button);
		0
	}
	/// `uint32_t on_left_click(int32_t, int32_t)`, slot 0x74.
	pub fn on_left_click(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) -> u32 {
		CultureAdvisor::left_up(cx, id, x, y);
		0
	}
	/// `uint32_t on_left_double_click(int32_t, int32_t)`, slot 0x98.
	pub fn on_left_double_click(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) -> u32 {
		CultureAdvisor::double_click(cx, id, x, y);
		0
	}
	/// `uint32_t on_scrolled(int32_t, int32_t)`, slot 0xe4.
	pub fn on_scrolled(cx: &mut UiCx<'_>, id: WindowId, bar: i32, position: i32) -> u32 {
		CultureAdvisor::scrolled(cx, id, bar, position);
		0
	}
	/// `uint32_t on_scrolling(int32_t, int32_t)`, slot 0xe8.
	pub fn on_scrolling(cx: &mut UiCx<'_>, id: WindowId, bar: i32, position: i32) -> u32 {
		CultureAdvisor::scrolled(cx, id, bar, position);
		0
	}
	/// `void reset()`, slot 0x170.
	pub fn reset(_cx: &mut UiCx<'_>, _id: WindowId) {
		CultureAdvisor::advisor_type();
	}
}

impl DomesticAdvisor {
	/// `uint32_t attach_window(Window*)`.
	pub fn attach_window() -> u32 {
		0
	}
	/// `uint32_t on_modal()`, slot 0x118.
	pub fn on_modal(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		AdvisorChild::poll_jump(cx, id) as u32
	}
	/// `uint32_t on_mouse_wheel(int32_t, int32_t, int32_t)`, slot 0x64.
	pub fn on_mouse_wheel(cx: &mut UiCx<'_>, id: WindowId, delta: i32) -> u32 {
		DomesticAdvisor::wheel(cx, id, delta);
		0
	}
	/// `void on_advisor_init()`, slot 0x184.
	pub fn on_advisor_init(cx: &mut UiCx<'_>, id: WindowId) {
		DomesticAdvisor::init(cx, id)
	}
	/// `uint32_t on_button_clicked(int32_t)`, slot 0xd4.
	pub fn on_button_clicked(cx: &mut UiCx<'_>, id: WindowId, button: i32) -> u32 {
		DomesticAdvisor::command(cx, id, button);
		0
	}
	/// `uint32_t on_left_click(int32_t, int32_t)`, slot 0x74.
	pub fn on_left_click(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) -> u32 {
		DomesticAdvisor::left_up(cx, id, x, y);
		0
	}
	/// `uint32_t on_left_down(int32_t, int32_t)`, slot 0x78.
	pub fn on_left_down(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) -> u32 {
		DomesticAdvisor::press(cx, id, x, y);
		0
	}
	/// `uint32_t on_scrolled(int32_t, int32_t)`, slot 0xe4.
	pub fn on_scrolled(cx: &mut UiCx<'_>, id: WindowId, position: i32) -> u32 {
		DomesticAdvisor::scrolled(cx, id, position);
		0
	}
	/// `uint32_t on_scrolling(int32_t, int32_t)`, slot 0xe8.
	pub fn on_scrolling(cx: &mut UiCx<'_>, id: WindowId, position: i32) -> u32 {
		DomesticAdvisor::scrolled(cx, id, position);
		0
	}
	/// `void reset()`, slot 0x170.
	pub fn reset() {}
	/// `uint32_t on_left_up(int32_t, int32_t)`.
	pub fn on_left_up(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		DomesticAdvisor::release_drag(cx, id);
		0
	}
	/// `int32_t advisor_type()`.
	pub fn advisor_type() -> i32 {
		0 as i32
	}
}

impl ForeignAdvisor {
	/// `uint32_t attach_window(Window*)`.
	pub fn attach_window() -> u32 {
		foreign_advisor_kind() as u32
	}
	/// `uint32_t on_modal()`, slot 0x118.
	pub fn on_modal(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		ForeignAdvisor::poll(cx, id) as u32
	}
	/// `uint32_t on_button_clicked(int32_t)`, slot 0xd4.
	pub fn on_button_clicked(cx: &mut UiCx<'_>, id: WindowId, button: i32) -> u32 {
		ForeignAdvisor::on_button(cx, id, button);
		0
	}
	/// `void on_mouse_move(uint32_t, uint32_t)`, slot 0x6c.
	pub fn on_mouse_move(cx: &mut UiCx<'_>, id: WindowId, x: u32, y: u32) {
		ForeignAdvisor::on_move(cx, id, x as i32, y as i32)
	}
	/// `uint32_t on_left_click(int32_t, int32_t)`, slot 0x74.
	pub fn on_left_click(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) -> u32 {
		ForeignAdvisor::on_left(cx, id, x, y);
		0
	}
	/// `uint32_t on_left_double_click(int32_t, int32_t)`, slot 0x98.
	pub fn on_left_double_click(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) -> u32 {
		ForeignAdvisor::on_double(cx, id, x, y);
		0
	}
	/// `uint32_t on_scrolled(int32_t, int32_t)`, slot 0xe4.
	pub fn on_scrolled(cx: &mut UiCx<'_>, id: WindowId, bar: i32, position: i32) -> u32 {
		window_scroll_tracked(cx, id, bar as u32, position as u32)
	}
	/// `uint32_t on_scrolling(int32_t, int32_t)`, slot 0xe8.
	pub fn on_scrolling(cx: &mut UiCx<'_>, id: WindowId, position: i32) -> u32 {
		ForeignAdvisor::scrolled(cx, id, position);
		0
	}
	/// `uint32_t on_key_click(uint32_t, int32_t)`, slot 0x8c.
	pub fn on_key_click(id: WindowId, _character: u32, _key: i32) -> u32 {
		control_ignore(Word::Window(id));
		0
	}
	/// `void on_redraw()`, slot 0x58.
	pub fn on_redraw(cx: &mut UiCx<'_>, id: WindowId) {
		ForeignAdvisor::draw(cx, id)
	}
	/// `void reset()`, slot 0x170.
	pub fn reset() {
		foreign_advisor_kind();
	}
	/// `void on_right_click(uint32_t, uint32_t)`.
	pub fn on_right_click(cx: &mut UiCx<'_>, id: WindowId, x: u32, y: u32) {
		ForeignAdvisor::on_right(cx, id, x as i32, y as i32)
	}
	/// `int32_t advisor_type()`.
	pub fn advisor_type() -> i32 {
		foreign_advisor_kind()
	}
	/// `uint8_t on_advisor_hide()`.
	pub fn on_advisor_hide(cx: &mut UiCx<'_>, id: WindowId) -> u8 {
		u8::from(ForeignAdvisor::can_close(cx, id))
	}
}

impl MilitaryAdvisor {
	/// `uint32_t attach_window(Window*)`.
	pub fn attach_window() -> u32 {
		MilitaryAdvisor::advisor_type() as u32
	}
	/// `uint32_t on_modal()`, slot 0x118.
	pub fn on_modal(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		AdvisorChild::poll_jump(cx, id) as u32
	}
	/// `uint32_t on_mouse_wheel(int32_t, int32_t, int32_t)`, slot 0x64.
	pub fn on_mouse_wheel(cx: &mut UiCx<'_>, id: WindowId, delta: i32, x: i32, y: i32) -> u32 {
		MilitaryAdvisor::wheel(cx, id, delta, x, y);
		0
	}
	/// `uint32_t on_button_clicked(int32_t)`, slot 0xd4.
	pub fn on_button_clicked(cx: &mut UiCx<'_>, id: WindowId, button: i32) -> u32 {
		MilitaryAdvisor::scrolled(cx, id, button);
		0
	}
	/// `uint32_t on_left_click(int32_t, int32_t)`, slot 0x74.
	pub fn on_left_click(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) -> u32 {
		MilitaryAdvisor::left_click(cx, id, x, y);
		0
	}
	/// `uint32_t on_scrolled(int32_t, int32_t)`, slot 0xe4.
	pub fn on_scrolled(cx: &mut UiCx<'_>, id: WindowId, bar: i32, position: i32) -> u32 {
		MilitaryAdvisor::set_scroll(cx, id, bar, position as u32);
		0
	}
	/// `uint32_t on_scrolling(int32_t, int32_t)`, slot 0xe8.
	pub fn on_scrolling(cx: &mut UiCx<'_>, id: WindowId, bar: i32, position: i32) -> u32 {
		MilitaryAdvisor::track_scroll(cx, id, bar, position as u32);
		0
	}
	/// `void on_redraw()`, slot 0x58.
	pub fn on_redraw(cx: &mut UiCx<'_>, id: WindowId) {
		MilitaryAdvisor::draw(cx, id)
	}
	/// `void reset()`, slot 0x170.
	pub fn reset() {
		MilitaryAdvisor::advisor_type();
	}
	/// `void on_right_click(uint32_t, uint32_t)`.
	pub fn on_right_click(cx: &mut UiCx<'_>, id: WindowId, x: u32, y: u32) {
		MilitaryAdvisor::right_click(cx, id, x as i32, y as i32)
	}
	/// `uint8_t on_advisor_hide()`.
	pub fn on_advisor_hide() -> u8 {
		u8::from(true)
	}
}

impl SorenAdvisor {
	/// `uint32_t attach_window(Window*)`.
	pub fn attach_window() -> u32 {
		screen_no_advisor() as u32
	}
	/// `uint32_t on_button_clicked(int32_t)`, slot 0xd4.
	pub fn on_button_clicked(cx: &mut UiCx<'_>, id: WindowId, button: i32) -> u32 {
		SorenAdvisor::button(cx, id, button);
		0
	}
	/// `uint32_t on_left_click(int32_t, int32_t)`, slot 0x74.
	pub fn on_left_click(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) -> u32 {
		SorenAdvisor::click(cx, id, x, y);
		0
	}
	/// `void reset()`, slot 0x170.
	pub fn reset() {
		screen_no_advisor();
	}
	/// `int32_t advisor_type()`.
	pub fn advisor_type() -> i32 {
		screen_no_advisor()
	}
}

impl TradeAdvisor {
	/// `uint32_t attach_window(Window*)`.
	pub fn attach_window() -> u32 {
		1
	}
	/// `uint32_t on_mouse_wheel(int32_t, int32_t, int32_t)`, slot 0x64.
	pub fn on_mouse_wheel(cx: &mut UiCx<'_>, id: WindowId, delta: i32, x: i32, y: i32) -> u32 {
		TradeAdvisor::wheel(cx, id, delta, x, y);
		0
	}
	/// `uint32_t on_button_clicked(int32_t)`, slot 0xd4.
	pub fn on_button_clicked(cx: &mut UiCx<'_>, id: WindowId, button: i32) -> u32 {
		TradeAdvisor::button(cx, id, button);
		0
	}
	/// `void on_mouse_move(uint32_t, uint32_t)`, slot 0x6c.
	pub fn on_mouse_move(cx: &mut UiCx<'_>, id: WindowId, x: u32, y: u32) {
		TradeAdvisor::r#move(cx, id, x as i32, y as i32)
	}
	/// `uint32_t on_left_click(int32_t, int32_t)`, slot 0x74.
	pub fn on_left_click(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) -> u32 {
		TradeAdvisor::click(cx, id, x, y);
		0
	}
	/// `uint32_t on_left_double_click(int32_t, int32_t)`, slot 0x98.
	pub fn on_left_double_click(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) -> u32 {
		TradeAdvisor::double_click(cx, id, x, y);
		0
	}
	/// `uint32_t on_scrolled(int32_t, int32_t)`, slot 0xe4.
	pub fn on_scrolled(cx: &mut UiCx<'_>, id: WindowId, bar: i32, position: i32) -> u32 {
		TradeAdvisor::scrolled(cx, id, bar, position);
		0
	}
	/// `uint32_t on_scrolling(int32_t, int32_t)`, slot 0xe8.
	pub fn on_scrolling(cx: &mut UiCx<'_>, id: WindowId, bar: i32, position: i32) -> u32 {
		TradeAdvisor::scrolled(cx, id, bar, position);
		0
	}
	/// `void reset()`, slot 0x170.
	pub fn reset() {}
	/// `void on_right_click(uint32_t, uint32_t)`.
	pub fn on_right_click(cx: &mut UiCx<'_>, id: WindowId, x: u32, y: u32) {
		TradeAdvisor::right_click(cx, id, x as i32, y as i32)
	}
	/// `int32_t advisor_type()`.
	pub fn advisor_type() -> i32 {
		1 as i32
	}
	/// `uint8_t on_advisor_hide()`.
	pub fn on_advisor_hide() -> u8 {
		u8::from(true)
	}
}

impl PreferencesWindow {
	/// `uint32_t on_modal()`, slot 0x118.
	pub fn on_modal(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		PreferencesWindow::poll(cx, id)
	}
	/// `uint32_t on_button_clicked(int32_t)`, slot 0xd4.
	pub fn on_button_clicked(cx: &mut UiCx<'_>, id: WindowId, button: i32) -> u32 {
		PreferencesWindow::command(cx, id, button);
		0
	}
	/// `uint32_t on_scrolled(int32_t, int32_t)`, slot 0xe4.
	pub fn on_scrolled(cx: &mut UiCx<'_>, id: WindowId, bar: i32, position: i32) -> u32 {
		PreferencesWindow::scrolled(cx, id, bar as u32, position)
	}
	/// `uint32_t on_scrolling(int32_t, int32_t)`, slot 0xe8.
	pub fn on_scrolling(cx: &mut UiCx<'_>, id: WindowId, bar: i32, position: i32) -> u32 {
		window_scroll_notice(cx, id, bar as u32, position as u32)
	}
	/// `uint32_t hide()`, slot 0x8.
	pub fn hide(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		PreferencesWindow::close_prefs(cx, id);
		0
	}
	/// `uint32_t on_key_click(uint32_t, int32_t)`, slot 0x8c.
	pub fn on_key_click(cx: &mut UiCx<'_>, id: WindowId, key: i32) -> u32 {
		PreferencesWindow::on_key(cx, id, key as u32)
	}
	/// `void on_redraw()`, slot 0x58.
	pub fn on_redraw(cx: &mut UiCx<'_>, id: WindowId) {
		PreferencesWindow::paint_prefs(cx, id);
	}
}

impl CampaignRecordWindow {
	/// `uint32_t on_modal()`, slot 0x118.
	pub fn on_modal() -> u32 {
		1
	}
	/// `uint32_t on_button_clicked(int32_t)`, slot 0xd4.
	pub fn on_button_clicked(cx: &mut UiCx<'_>, id: WindowId, button: i32) -> u32 {
		CampaignRecordWindow::button(cx, id, button);
		0
	}
	/// `uint32_t on_left_click(int32_t, int32_t)`, slot 0x74.
	pub fn on_left_click() -> u32 {
		0
	}
	/// `void on_double_clicked(int32_t)`.
	pub fn on_double_clicked(cx: &mut UiCx<'_>, id: WindowId, _row_id: i32) {
		CampaignRecordWindow::list_chosen(cx, id);
	}
	/// `uint32_t on_key_click(uint32_t, int32_t)`, slot 0x8c.
	pub fn on_key_click(cx: &mut UiCx<'_>, id: WindowId, _character: u32, key: i32) -> u32 {
		screen_key_down(cx, id, key)
	}
}

impl Credits {
	/// `uint32_t on_modal()`, slot 0x118.
	pub fn on_modal() -> u32 {
		1
	}
	/// `void on_mouse_move(uint32_t, uint32_t)`, slot 0x6c.
	pub fn on_mouse_move() {}
	/// `uint32_t on_left_click(int32_t, int32_t)`, slot 0x74.
	pub fn on_left_click() -> u32 {
		0
	}
	/// `uint32_t on_left_down(int32_t, int32_t)`, slot 0x78.
	pub fn on_left_down() -> u32 {
		0
	}
	/// `void on_right_down(uint32_t, uint32_t)`, slot 0x84.
	pub fn on_right_down() {}
}

impl EraSplash {
	/// `uint32_t on_modal()`, slot 0x118.
	pub fn on_modal(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		EraSplash::tick(cx, id)
	}
	/// `uint32_t on_button_clicked(int32_t)`, slot 0xd4.
	pub fn on_button_clicked(cx: &mut UiCx<'_>, id: WindowId, button: i32) -> u32 {
		EraSplash::command(cx, id, button);
		0
	}
	/// `uint32_t on_key_click(uint32_t, int32_t)`, slot 0x8c.
	pub fn on_key_click(cx: &mut UiCx<'_>, id: WindowId, _character: u32, key: i32) -> u32 {
		EraSplash::on_key(cx, id, key)
	}
}

impl HallOfFame {
	/// `uint32_t on_modal()`, slot 0x118.
	pub fn on_modal(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		HallOfFame::tick(cx, id)
	}
	/// `uint32_t on_button_clicked(int32_t)`, slot 0xd4.
	pub fn on_button_clicked(cx: &mut UiCx<'_>, id: WindowId, _button: i32) -> u32 {
		HallOfFame::command(cx, id);
		0
	}
	/// `void on_mouse_move(uint32_t, uint32_t)`, slot 0x6c.
	pub fn on_mouse_move(cx: &mut UiCx<'_>, id: WindowId, x: u32, y: u32) {
		HallOfFame::r#move(cx, id, x as i32, y as i32)
	}
	/// `uint32_t on_left_click(int32_t, int32_t)`, slot 0x74.
	pub fn on_left_click(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) -> u32 {
		HallOfFame::left_down(cx, id, x, y);
		0
	}
	/// `uint32_t on_scrolled(int32_t, int32_t)`, slot 0xe4.
	pub fn on_scrolled() -> u32 {
		0
	}
	/// `uint32_t on_scrolling(int32_t, int32_t)`, slot 0xe8.
	pub fn on_scrolling() -> u32 {
		0
	}
	/// `uint32_t on_key_click(uint32_t, int32_t)`, slot 0x8c.
	pub fn on_key_click(cx: &mut UiCx<'_>, id: WindowId, _character: u32, key: i32) -> u32 {
		screen_key_down(cx, id, key)
	}
}

impl PalaceView {
	/// `uint32_t on_modal()`, slot 0x118.
	pub fn on_modal(cx: &mut UiCx<'_>) -> u32 {
		form_poll_network(cx)
	}
	/// `uint32_t on_button_clicked(int32_t)`, slot 0xd4.
	pub fn on_button_clicked(cx: &mut UiCx<'_>, id: WindowId, button: i32) -> u32 {
		PalaceView::command(cx, id, button);
		0
	}
	/// `void on_mouse_move(uint32_t, uint32_t)`, slot 0x6c.
	pub fn on_mouse_move(cx: &mut UiCx<'_>, id: WindowId, x: u32, y: u32) {
		PalaceView::hover_at(cx, id, x as i32, y as i32)
	}
	/// `uint32_t on_left_click(int32_t, int32_t)`, slot 0x74.
	pub fn on_left_click(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) -> u32 {
		PalaceView::click(cx, id, x, y);
		0
	}
	/// `uint32_t on_key_click(uint32_t, int32_t)`, slot 0x8c.
	pub fn on_key_click(cx: &mut UiCx<'_>, id: WindowId, _character: u32, key: i32) -> u32 {
		PalaceView::on_key(cx, id, key)
	}
	/// `void on_right_click(uint32_t, uint32_t)`.
	pub fn on_right_click() {}
}

impl PlayerSetup {
	/// `uint32_t on_button_clicked(int32_t)`, slot 0xd4.
	pub fn on_button_clicked(cx: &mut UiCx<'_>, id: WindowId, button: i32) -> u32 {
		PlayerSetup::command(cx, id, button);
		0
	}
	/// `void on_mouse_move(uint32_t, uint32_t)`, slot 0x6c.
	pub fn on_mouse_move(cx: &mut UiCx<'_>, id: WindowId, x: u32, y: u32) {
		PlayerSetup::r#move(cx, id, x as i32, y as i32)
	}
	/// `uint32_t on_left_click(int32_t, int32_t)`, slot 0x74.
	pub fn on_left_click(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) -> u32 {
		PlayerSetup::left_up(cx, id, x, y);
		0
	}
	/// `uint32_t on_key_click(uint32_t, int32_t)`, slot 0x8c.
	pub fn on_key_click(cx: &mut UiCx<'_>, id: WindowId, _character: u32, key: i32) -> u32 {
		PlayerSetup::on_key(cx, id, key)
	}
	/// `void on_right_click(uint32_t, uint32_t)`.
	pub fn on_right_click(cx: &mut UiCx<'_>, id: WindowId, x: u32, y: u32) {
		PlayerSetup::right_click(cx, id, x as i32, y as i32)
	}
}

impl RankView {
	/// `void on_mouse_move(uint32_t, uint32_t)`, slot 0x6c.
	pub fn on_mouse_move(cx: &mut UiCx<'_>, id: WindowId, x: u32, y: u32) {
		RankView::r#move(cx, id, x as i32, y as i32)
	}
	/// `uint32_t on_left_down(int32_t, int32_t)`, slot 0x78.
	pub fn on_left_down(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) -> u32 {
		RankView::click(cx, id, x, y);
		0
	}
	/// `uint32_t on_key_click(uint32_t, int32_t)`, slot 0x8c.
	pub fn on_key_click(cx: &mut UiCx<'_>, id: WindowId, _character: u32, key: i32) -> u32 {
		RankView::on_key(cx, id, key as u32)
	}
}

impl ReplayScreen {
	/// `uint32_t on_modal()`, slot 0x118.
	pub fn on_modal(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		ReplayScreen::tick(cx, id)
	}
	/// `uint32_t on_button_clicked(int32_t)`, slot 0xd4.
	pub fn on_button_clicked(cx: &mut UiCx<'_>, id: WindowId, button: i32) -> u32 {
		ReplayScreen::command(cx, id, button);
		0
	}
	/// `void on_mouse_move(uint32_t, uint32_t)`, slot 0x6c.
	pub fn on_mouse_move(cx: &mut UiCx<'_>, id: WindowId, x: u32, y: u32) {
		ReplayScreen::r#move(cx, id, x as i32, y as i32)
	}
	/// `uint32_t on_left_click(int32_t, int32_t)`, slot 0x74.
	pub fn on_left_click(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) -> u32 {
		ReplayScreen::left_up(cx, id, x, y);
		0
	}
	/// `uint32_t on_key_click(uint32_t, int32_t)`, slot 0x8c.
	pub fn on_key_click(cx: &mut UiCx<'_>, id: WindowId, _character: u32, key: i32) -> u32 {
		ReplayScreen::on_key(cx, id, key)
	}
}

impl ScenarioScreen {
	/// `uint32_t on_modal()`, slot 0x118.
	pub fn on_modal() -> u32 {
		1
	}
	/// `uint32_t on_button_clicked(int32_t)`, slot 0xd4.
	pub fn on_button_clicked(cx: &mut UiCx<'_>, id: WindowId, button: i32) -> u32 {
		ScenarioScreen::button(cx, id, button);
		0
	}
	/// `void on_selected(int32_t)`.
	pub fn on_selected(cx: &mut UiCx<'_>, id: WindowId, row_id: i32) {
		ScenarioScreen::choose(cx, id, row_id)
	}
	/// `void on_double_clicked(int32_t)`.
	pub fn on_double_clicked(cx: &mut UiCx<'_>, id: WindowId, row_id: i32) {
		ScenarioScreen::select_scenario(cx, id, row_id as u32)
	}
}

impl VictoryScreen {
	/// `void on_mouse_move(uint32_t, uint32_t)`, slot 0x6c.
	pub fn on_mouse_move(cx: &mut UiCx<'_>, id: WindowId, x: u32, y: u32) {
		VictoryScreen::r#move(cx, id, x as i32, y as i32)
	}
	/// `uint32_t on_left_down(int32_t, int32_t)`, slot 0x78.
	pub fn on_left_down(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) -> u32 {
		VictoryScreen::click(cx, id, x, y);
		0
	}
	/// `uint32_t on_key_click(uint32_t, int32_t)`, slot 0x8c.
	pub fn on_key_click(cx: &mut UiCx<'_>, id: WindowId, _character: u32, key: i32) -> u32 {
		VictoryScreen::on_key(cx, id, key as u32) as u32
	}
}

impl HistographView {
	/// `uint32_t on_modal()`, slot 0x118.
	pub fn on_modal(cx: &mut UiCx<'_>) -> u32 {
		form_poll_network(cx)
	}
	/// `uint32_t on_mouse_wheel(int32_t, int32_t, int32_t)`, slot 0x64.
	pub fn on_mouse_wheel(cx: &mut UiCx<'_>, id: WindowId, delta: i32, x: i32, y: i32) -> u32 {
		HistographView::wheel(cx, id, delta, x, y);
		0
	}
	/// `uint32_t on_button_clicked(int32_t)`, slot 0xd4.
	pub fn on_button_clicked(cx: &mut UiCx<'_>, id: WindowId, button: i32) -> u32 {
		HistographView::command(cx, id, button);
		0
	}
	/// `uint32_t on_key_down(uint32_t)`, slot 0x90.
	pub fn on_key_down(cx: &mut UiCx<'_>, id: WindowId, key: u32) -> u32 {
		HistographView::raw_key(cx, id, key as i32)
	}
	/// `uint32_t on_left_click(int32_t, int32_t)`, slot 0x74.
	pub fn on_left_click() -> u32 {
		0
	}
	/// `uint32_t on_scrolled(int32_t, int32_t)`, slot 0xe4.
	pub fn on_scrolled(cx: &mut UiCx<'_>, id: WindowId, bar: i32, position: i32) -> u32 {
		window_scroll_tracked(cx, id, bar as u32, position as u32)
	}
	/// `uint32_t on_scrolling(int32_t, int32_t)`, slot 0xe8.
	pub fn on_scrolling(cx: &mut UiCx<'_>, id: WindowId, _bar: i32, position: i32) -> u32 {
		HistographView::scroll_dragged(cx, id, position);
		0
	}
	/// `uint32_t on_key_click(uint32_t, int32_t)`, slot 0x8c.
	pub fn on_key_click(cx: &mut UiCx<'_>, id: WindowId, character: u32, key: i32) -> u32 {
		HistographView::on_key(cx, id, character as i32, key)
	}
}

impl WonderSplash {
	/// `uint32_t on_modal()`, slot 0x118.
	pub fn on_modal(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		WonderSplash::idle(cx, id) as u32
	}
	/// `uint32_t on_button_clicked(int32_t)`, slot 0xd4.
	pub fn on_button_clicked(cx: &mut UiCx<'_>, id: WindowId, button: i32) -> u32 {
		WonderSplash::button(cx, id, button);
		0
	}
	/// `void on_mouse_move(uint32_t, uint32_t)`, slot 0x6c.
	pub fn on_mouse_move(cx: &mut UiCx<'_>, id: WindowId, x: u32, y: u32) {
		WonderSplash::r#move(cx, id, x as i32, y as i32)
	}
	/// `uint32_t on_left_click(int32_t, int32_t)`, slot 0x74.
	pub fn on_left_click(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) -> u32 {
		WonderSplash::click(cx, id, x, y);
		0
	}
	/// `uint32_t on_key_click(uint32_t, int32_t)`, slot 0x8c.
	pub fn on_key_click(cx: &mut UiCx<'_>, id: WindowId, key: i32) -> u32 {
		WonderSplash::on_key(cx, id, key) as u32
	}
	/// `void on_right_click(uint32_t, uint32_t)`.
	pub fn on_right_click(cx: &mut UiCx<'_>, id: WindowId, x: u32, y: u32) {
		WonderSplash::click(cx, id, x as i32, y as i32)
	}
}

impl WorldSetup {
	/// `uint32_t on_button_clicked(int32_t)`, slot 0xd4.
	pub fn on_button_clicked(cx: &mut UiCx<'_>, id: WindowId, button: i32) -> u32 {
		WorldSetup::command(cx, id, button);
		0
	}
	/// `void on_mouse_move(uint32_t, uint32_t)`, slot 0x6c.
	pub fn on_mouse_move(cx: &mut UiCx<'_>, id: WindowId, x: u32, y: u32) {
		WorldSetup::r#move(cx, id, x as i32, y as i32)
	}
	/// `uint32_t on_left_click(int32_t, int32_t)`, slot 0x74.
	pub fn on_left_click(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) -> u32 {
		WorldSetup::left_up(cx, id, x, y);
		0
	}
	/// `uint32_t on_key_click(uint32_t, int32_t)`, slot 0x8c.
	pub fn on_key_click(cx: &mut UiCx<'_>, id: WindowId, _character: u32, key: i32) -> u32 {
		WorldSetup::on_key(cx, id, key)
	}
}
