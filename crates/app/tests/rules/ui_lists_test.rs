//! The interface's lists and what they choose: the Civilopedia's resource
//! sections, the foreign advisor's capitals, the campaign screen's next
//! file, the GameSpy connecting window, the scenario screen's list, the
//! victory status's drop list, the diplomacy screen's network offers, a
//! city citizen's context menu and the city screen's improvements list.

use civ3_engine::regions::WindowId;
use civ3_game::player::{Leader, OfferList};
use civ3_game::state::labels;
use civ3_ui::city_form::CityManagementWindow;
use civ3_ui::civilopedia::civilopedia_goods::resource_pedia_section;
use civ3_ui::context_menu::PullDown;
use civ3_ui::controls::drop_list::{
	drop_list_input_wheel, drop_list_left_button_down, drop_list_left_double_click,
	drop_list_right_double_click, drop_list_right_down,
};
use civ3_ui::controls::list_box_form::{
	list_box_input_wheel, list_box_right_double_click, list_box_right_down,
};
use civ3_ui::controls::window::{window_hide, window_show};
use civ3_ui::diplomacy::diplomacy_deal::player_capitals_share_landmass;
use civ3_ui::diplomacy_form::DiplomacyWindow;
use civ3_ui::dispatch;
use civ3_ui::engine::form::{GraphicWindow, Window};
use civ3_ui::gamespy_connecting::GameSpyWindow;
use civ3_ui::hall_of_fame_screen::CampaignRecordWindow;
use civ3_ui::list_box::{ListBox, ListBoxBase};
use civ3_ui::picker::{ComboBox, ComboBoxTopBar};
use civ3_ui::scenario_list::ScenarioScreen;
use civ3_ui::state::UiCx;
use civ3_ui::victory_status::HistographView;

use crate::harness::{Harness, Record, TestEntry, UiHarness, rule_test};

/// A point's row inside a list part: the middle of shown row `k`.
fn part_row_y(list: &ListBoxBase, k: i32) -> i32 {
	list.top_margin + k * (list.row_height + list.gap) + list.row_height / 2
}

/// A point inside a list part's rows, by its margin.
fn part_row_x(list: &ListBoxBase) -> i32 {
	list.margin + 4
}

fn fixture_name(save: &str) -> &str {
	&save[6..save.len() - 4]
}

/// The Trade Advisor's resource icons open the resource's Civilopedia
/// section (callers 0x005adf13, 0x005ae2ee, 0x005ae732 and 0x005af610),
/// each with a resource of the scenario's list.
fn test_resource_sections(h: &mut Harness) {
	h.load_save("saves/iroquois_growth_limit.SAV");
	let count = h.gs.scenario.resource_count;
	h.require(count > 0, "The scenario has resources");
	for good in 0..count {
		let section = resource_pedia_section(&h.ui_cx(), good);
		h.check(
			format!("resource_{good}"),
			Record::new().add("section", section),
		);
	}
}

/// The foreign advisor's trade advice compares the two capitals'
/// landmasses (DiplomacyWindow::advisor_no_trade's call at 0x00518139), for
/// every other civilization of the game.
fn test_capital_landmass(h: &mut Harness) {
	for save in [
		"saves/iroquois_growth_limit.SAV",
		"saves/persia_before_first_city.SAV",
		"saves/rome_conquest.SAV",
		"saves/middle_ages_flags.SAV",
	] {
		h.load_save(save);
		let name = fixture_name(save);
		let me = 1;
		for other in 1..Leader::COUNT as i32 {
			if other == me || h.gs.game.active_players & (1u32 << other) == 0 {
				continue;
			}
			let shared = player_capitals_share_landmass(&h.ui_cx(), me, other);
			h.check(
				format!("{name}_player_{other}"),
				Record::new().add("shared", shared),
			);
		}
	}
}

/// Main menu item 6 shows the campaign screen; its paint looks up the next
/// campaign's file into next_path (campaign_screen_find_next), and Next
/// leads to CampaignRecordWindow::chosen (0x00550479), which opens that file.
fn test_campaign_chosen(harness: &mut Harness) {
	harness.load_save("saves/rome_multiplayer.SAV");
	// The screen, a zero-filled object of the frame.
	let screen = {
		let mut cx = harness.ui_cx();
		let screen = cx.ui.windows.make::<CampaignRecordWindow>(cx.es).id;
		CampaignRecordWindow::construct(&mut cx, screen);
		screen
	};
	civ3_game::testing::isolate_scenario_folder(b"Conquests");
	let file = br"Conquests\Rule Campaign.biq";
	assert!(civ3_game::scenario::Scenario::write_file(
		&mut harness.gs,
		file,
		[0; 5]
	));
	assert!(CampaignRecordWindow::find_next(
		&mut harness.ui_cx(),
		screen,
		b"Rule Campaign"
	));
	let present = CampaignRecordWindow::chosen(&mut harness.ui_cx(), screen);
	assert!(civ3_io::vfs::remove(file));
	let removed = CampaignRecordWindow::chosen(&mut harness.ui_cx(), screen);
	harness.check(
		"file_removed_after_lookup",
		Record::new()
			.add("present", present)
			.add("removed", removed),
	);
	let mut cx = harness.ui_cx();
	CampaignRecordWindow::destruct(&mut cx, screen);
	cx.ui.windows.free(cx.es, screen);
}

/// The GameSpy connecting window, set up and opened as
/// GameSpyWindow::show does before its modal run (0x0053a490),
/// then given a key (slot 0x8c) or a button press (slot 0xd4).
fn test_gamespy_connecting(harness: &mut Harness) {
	harness.load_save("saves/rome_multiplayer.SAV");
	let window = harness.ui.game_spy_window.id;
	let show = |h: &mut Harness| {
		let mut cx = h.ui_cx();
		GameSpyWindow::initialize(&mut cx, window);
		window_show(&mut cx, window, 0);
		let shown = Window::shown(&mut cx, window) != 0;
		h.require(shown, "The connecting window is shown");
	};
	let record = |h: &mut Harness| {
		let connected = h.ui.windows.part::<GameSpyWindow>(window).connected;
		let shown = Window::shown(&mut h.ui_cx(), window);
		Record::new()
			.add("connected", connected)
			.add("shown", shown)
	};
	for (name, key) in [
		("escape", 0x1b),
		("return", 0x0d),
		("letter_a", i32::from(b'a')),
	] {
		show(harness);
		let result = GameSpyWindow::on_key(&mut harness.ui_cx(), window, key);
		let player_record = record(harness).add("result", result);
		harness.check(name, player_record);
		dispatch::hide(&mut harness.ui_cx(), window);
	}
	// The window's one button is its cancel button, id 0
	// (Button::create_button in GameSpyWindow::initialize, 0x0053a2a0).
	show(harness);
	GameSpyWindow::on_button(&mut harness.ui_cx(), window, 0);
	let player_record = record(harness);
	harness.check_in(
		"gamespy_connecting_on_button",
		"0x0053a760",
		"cancel_button",
		player_record,
	);
	dispatch::hide(&mut harness.ui_cx(), window);
}

/// The scenario screen's list keeps the base ListBox table (0x006718e8;
/// constructed at 0x0059ccf2). Main menu item 5 opens it on the Scenarios
/// folders: game_start (0x0054f5d0) passes 1 as scenario_load's
/// (0x0059b030) screen argument, `scenarios`. The test fills more rows
/// than fit on screen so scrolling can reach both limits.
struct ScenarioList {
	screen: WindowId,
	list: WindowId,
}

impl ScenarioList {
	/// The screen, a zero-filled object of the frame, constructed with
	/// `scenarios` 1 and set up.
	fn new(h: &mut Harness) -> Self {
		let mut cx = h.ui_cx();
		let cx = &mut cx;
		let screen = cx.ui.windows.make::<ScenarioScreen>(cx.es).id;
		ScenarioScreen::construct(cx, screen, 1);
		ScenarioScreen::load_text(cx, screen);
		ScenarioScreen::load_art(cx);
		ScenarioScreen::load_scenarios(cx, screen);
		let (w, h) = (cx.gs.scenario.screen_width, cx.gs.scenario.screen_height);
		GraphicWindow::init(cx, screen, 0, 0, w, h, None, 0, None, None, None);
		ScenarioScreen::init_buttons(cx, screen);
		ScenarioScreen::init_list(cx, screen);
		window_show(cx, screen, 0);
		let s = cx.ui.windows.part::<ScenarioScreen>(screen);
		let (list, ok, close) = (s.list.id, s.ok_button.id, s.close_button.id);
		dispatch::show(cx, list, 0);
		dispatch::show(cx, ok, 0);
		dispatch::show(cx, close, 0);
		ScenarioList { screen, list }
	}

	/// The screen ended, then its destructor and the frame's storage.
	fn end(self, h: &mut Harness) {
		let mut cx = h.ui_cx();
		ScenarioScreen::close(&mut cx, self.screen);
		ScenarioScreen::destruct(&mut cx, self.screen);
		cx.ui.windows.free(cx.es, self.screen);
	}

	fn part<'a>(&self, h: &'a Harness) -> &'a ListBoxBase {
		h.ui.windows.part::<ListBoxBase>(self.list)
	}

	fn row_y(&self, h: &Harness, k: i32) -> i32 {
		part_row_y(self.part(h), k)
	}

	fn row_x(&self, h: &Harness) -> i32 {
		part_row_x(self.part(h))
	}

	fn record(&self, harness: &mut Harness) -> Record {
		let p = self.part(harness);
		let (rows, selected, hovered) = (p.rows.list.count, p.selected, p.hovered_row);
		let top = harness.ui.windows.part::<ListBox>(self.list).top;
		let notice = harness.ui.list_box_notice;
		let screen = harness.ui.windows.part::<ScenarioScreen>(self.screen);
		// OK clears the preview data but keeps the file chosen by the player.
		let matches_selection =
			screen.path.view() == format!(r"Scenarios\Map {selected:02}.biq").as_bytes();
		let previewed = screen.previewed;
		let shown = Window::shown(&mut harness.ui_cx(), self.screen);
		Record::new()
			.add("rows", rows)
			.add("top", top)
			.add("selected", selected)
			.add("hovered", hovered)
			.add("notice", notice)
			.add("matches_selection", matches_selection)
			.add(
				"title",
				std::str::from_utf8(harness.gs.scenario.version.title.view()).unwrap(),
			)
			.add("previewed", previewed)
			.add("shown", shown)
	}
}

fn test_scenario_list_input(harness: &mut Harness) {
	harness.load_save("saves/rome_multiplayer.SAV");
	civ3_game::testing::isolate_scenario_folders();
	const ROWS: i32 = 24;
	for row in 0..ROWS {
		let title = format!("Map {row:02}");
		let path = format!(r"Scenarios\{title}.biq");
		civ3_game::testing::write_scenario_map(&mut harness.gs, path.as_bytes(), title.as_bytes());
	}
	{
		let s = ScenarioList::new(harness);
		let shown = harness.ui.windows.part::<ListBox>(s.list).shown;
		harness.require(
			s.part(harness).rows.list.count > shown,
			"The Scenarios folders list more files than the list shows",
		);
		let record = s.record(harness);
		harness.check("opened", record);
		let wheel = |h: &mut Harness, delta: i32| {
			let (x, y) = (s.row_x(h), s.row_y(h, 0));
			list_box_input_wheel(&mut h.ui_cx(), s.list, delta, x, y);
		};
		wheel(harness, 120);
		let record = s.record(harness);
		harness.check("wheel_up_at_top", record);
		wheel(harness, -120);
		let record = s.record(harness);
		harness.check("wheel_down", record);
		for _ in 0..=ROWS {
			wheel(harness, -120);
		}
		let record = s.record(harness);
		harness.check("wheel_down_to_end", record);
		wheel(harness, 120);
		let record = s.record(harness);
		harness.check("wheel_up", record);
		for _ in 0..=ROWS {
			wheel(harness, 120);
		}
		let record = s.record(harness);
		harness.check("wheel_up_to_top", record);
		s.end(harness);
	}
	// A right press selects the row under it, as a left one does, with
	// the notice set while it runs; the list tells its parent, whose OK
	// closes the screen (ScenarioScreen::button). The window's dispatch
	// reads no result of slot 0x84 (0x00605dfc) or 0x9c (0x006059ec).
	{
		let s = ScenarioList::new(harness);
		let (x, y) = (s.row_x(harness), s.row_y(harness, 2));
		list_box_right_down(&mut harness.ui_cx(), s.list, x, y);
		let record = s.record(harness);
		harness.check_in(
			"list_box_right_down",
			"0x00619090",
			"right_press_row_2",
			record,
		);
		s.end(harness);
	}
	{
		let s = ScenarioList::new(harness);
		let (x, y) = (s.row_x(harness), s.part(harness).top_margin - 1);
		list_box_right_down(&mut harness.ui_cx(), s.list, x, y);
		let record = s.record(harness);
		harness.check_in(
			"list_box_right_down",
			"0x00619090",
			"right_press_above_rows",
			record,
		);
		s.end(harness);
	}
	// A right double click chooses the row, as a left one does.
	{
		let s = ScenarioList::new(harness);
		let (x, y) = (s.row_x(harness), s.row_y(harness, 1));
		list_box_right_double_click(&mut harness.ui_cx(), s.list, x, y);
		let chosen = s.record(harness);
		harness.check_in(
			"list_box_right_double_click",
			"0x006190c0",
			"right_double_click_row_1",
			chosen.clone(),
		);
		harness.check_in(
			"list_box_notify_left_double_click",
			"0x006187a0",
			"list_box_right_double_click",
			chosen,
		);
		s.end(harness);
	}
}

/// The victory status screen (F8) set up and opened as the scenario
/// group's ranking case does, then its pages' picker (a drop list, the
/// ComboBoxListBox table 0x00671fa8) opened by its button (ComboBoxTopBar::toggle,
/// its field's slot 0xd4).
struct VictoryPages {
	screen: WindowId,
	picker: civ3_ui::picker::ComboBoxRef,
	drop: WindowId,
}

impl VictoryPages {
	fn new(harness: &mut Harness) -> Self {
		let screen = harness.ui.histograph_view.id;
		let picker = harness.ui.windows.part::<HistographView>(screen).pickers[0].picker;
		let drop = harness.ui.windows.pickers[picker].picker.list_box.id;
		HistographView::init(&mut harness.ui_cx(), screen, false);
		let (first, last) = (harness.gs.history.first, harness.gs.history.last);
		harness.require(
			first.is_some() && last.is_some(),
			"The saved game has a history range",
		);
		let (from, to) = (
			harness.gs.history.turns[first.unwrap()].turn,
			harness.gs.history.turns[last.unwrap()].turn,
		);
		let v = harness.ui.windows.part_mut::<HistographView>(screen);
		v.range_from = from;
		v.range_to = to;
		let mut cx = harness.ui_cx();
		window_show(&mut cx, screen, 0);
		HistographView::on_redraw(&mut cx, screen);
		let field = cx.ui.windows.pickers[picker].picker.top_bar.id;
		ComboBoxTopBar::toggle(&mut cx, field);
		let shown = Window::shown(&mut cx, drop) != 0;
		harness.require(shown, "The pages' drop list is open");
		VictoryPages {
			screen,
			picker,
			drop,
		}
	}

	fn end(self, h: &mut Harness) {
		let mut cx = h.ui_cx();
		if cx.ui.windows.pickers[self.picker].picker.flags & ComboBox::OPEN != 0 {
			ComboBox::hide_list_box(&mut cx, self.picker);
		}
		dispatch::hide(&mut cx, self.screen);
	}

	fn part<'a>(&self, h: &'a Harness) -> &'a ListBoxBase {
		h.ui.windows.part::<ListBoxBase>(self.drop)
	}

	fn row_y(&self, h: &Harness, k: i32) -> i32 {
		part_row_y(self.part(h), k)
	}

	fn row_x(&self, h: &Harness) -> i32 {
		part_row_x(self.part(h))
	}

	fn record(&self, h: &mut Harness) -> Record {
		let p = self.part(h);
		let (rows, selected, hovered) = (p.rows.list.count, p.selected, p.hovered_row);
		let top = h.ui.windows.part::<ListBox>(self.drop).top;
		let picker = &h.ui.windows.pickers[self.picker].picker;
		let (open, chosen) = (picker.flags & ComboBox::OPEN != 0, picker.selected_id);
		let page = h.ui.windows.part::<HistographView>(self.screen).page;
		let drop_shown = Window::shown(&mut h.ui_cx(), self.drop);
		Record::new()
			.add("rows", rows)
			.add("top", top)
			.add("selected", selected)
			.add("hovered", hovered)
			.add("open", open)
			.add("chosen", chosen)
			.add("page", page)
			.add("drop_shown", drop_shown)
	}
}

fn test_drop_list_input(harness: &mut Harness) {
	harness.load_save("saves/middle_ages_histograph.SAV");
	{
		let v = VictoryPages::new(harness);
		// Its four pages fit the list, which has no scroll bar
		// (ListBox::scrolls_down unset), so the wheel moves nothing.
		let shown = harness.ui.windows.part::<ListBox>(v.drop).shown;
		harness.require(
			shown == v.part(harness).rows.list.count,
			"The pages' list shows every page",
		);
		let record = v.record(harness);
		harness.check("opened", record);
		let (x, y) = (v.row_x(harness), v.row_y(harness, 0));
		drop_list_input_wheel(&mut harness.ui_cx(), v.drop, -120, x, y);
		let record = v.record(harness);
		harness.check("wheel_down_without_scroll_bar", record);
		drop_list_input_wheel(&mut harness.ui_cx(), v.drop, 120, x, y);
		let record = v.record(harness);
		harness.check("wheel_up_without_scroll_bar", record);
		// A right press selects the row under it.
		let y = v.row_y(harness, 2);
		drop_list_right_down(&mut harness.ui_cx(), v.drop, x, y);
		let record = v.record(harness);
		harness.check_in(
			"drop_list_right_down",
			"0x006222d0",
			"right_press_row_2",
			record,
		);
		let y = v.part(harness).top_margin - 1;
		drop_list_right_down(&mut harness.ui_cx(), v.drop, x, y);
		let record = v.record(harness);
		harness.check_in(
			"drop_list_right_down",
			"0x006222d0",
			"right_press_above_rows",
			record,
		);
		v.end(harness);
	}
	// A double click on an item the press selected chooses it: the list
	// closed, then the list's choice told its parent (list_box_chosen).
	{
		let v = VictoryPages::new(harness);
		let (x, y) = (v.row_x(harness), v.row_y(harness, 3));
		drop_list_left_button_down(&mut harness.ui_cx(), v.drop, x, y);
		drop_list_left_double_click(&mut harness.ui_cx(), v.drop, x, y);
		let chosen = v.record(harness);
		harness.check_in(
			"drop_list_left_double_click",
			"0x006222f0",
			"double_click_row_3",
			chosen.clone(),
		);
		harness.check_in(
			"drop_list_chosen",
			"0x00621ea0",
			"double_click_row_3",
			chosen,
		);
		v.end(harness);
	}
	{
		let v = VictoryPages::new(harness);
		let (x, y) = (v.row_x(harness), v.row_y(harness, 1));
		drop_list_right_down(&mut harness.ui_cx(), v.drop, x, y);
		drop_list_right_double_click(&mut harness.ui_cx(), v.drop, x, y);
		let record = v.record(harness);
		harness.check_in(
			"drop_list_right_double_click",
			"0x00622300",
			"right_double_click_row_1",
			record,
		);
		v.end(harness);
	}
}

/// A meeting of two people in a network game: the diplomacy screen with
/// the other person, and the offers each puts on the table as the received
/// messages of kind 0x24 put them (DiplomacyWindow::net_trade_add, which the
/// directip replay records). Then a received clear or withdraw. The two
/// people are those of the hotseat save; the receivers read nothing of the
/// network but the end of deals that a withdrawn peace sends.
struct NetworkMeeting {
	form: WindowId,
	me: i32,
	other: i32,
	previous: civ3_game::net::multiplayer::LayerState,
}

impl NetworkMeeting {
	/// The network layer joined, as a joining machine's is (0x0049ac9f
	/// writes the phase).
	fn new(h: &mut Harness, with: i32) -> Self {
		let form = h.ui.diplomacy_window.id;
		let me = h.ui.screen_player();
		let previous = h.gs.multiplayer_state;
		h.gs.multiplayer_state = civ3_game::net::multiplayer::LayerState::LayerJoined;
		let f = h.ui.windows.part_mut::<DiplomacyWindow>(form);
		f.other = with;
		f.mode = 2;
		f.their_offers[with as usize].clear();
		f.our_offers[with as usize].clear();
		DiplomacyWindow::rebuild_table(&mut h.ui_cx(), form);
		NetworkMeeting {
			form,
			me,
			other: with,
			previous,
		}
	}

	fn end(self, h: &mut Harness) {
		h.gs.multiplayer_state = self.previous;
	}

	fn put(&self, h: &mut Harness, from: i32, category: i32, sub: i32, amount: i32) {
		DiplomacyWindow::net_trade_add(&mut h.ui_cx(), self.form, from, category, sub, amount);
	}

	fn f<'a>(&self, h: &'a Harness) -> &'a DiplomacyWindow {
		h.ui.windows.part::<DiplomacyWindow>(self.form)
	}

	fn record(&self, h: &Harness) -> Record {
		let f = self.f(h);
		let mut record = Record::new().add("me", self.me).add("other", self.other);
		let at = self.other as usize;
		for (name, list) in [("theirs", &f.their_offers[at]), ("ours", &f.our_offers[at])] {
			record = record
				.add(&format!("{name}_count"), list.count)
				.add(name, items(list));
		}
		for (k, (ours, theirs)) in f.our_counts.iter().zip(&f.their_counts).enumerate() {
			record = record.add(&format!("counts_{k}"), format!("{ours}/{theirs}"));
		}
		record
	}
}

/// A list's offers as `category:sub:amount`, comma separated, or `-`.
fn items(list: &OfferList) -> String {
	let mut items = Vec::new();
	let mut node = list.head;
	while let Some(n) = node {
		let item = list.nodes[n].item;
		items.push(format!("{}:{}:{}", item[0], item[1], item[2]));
		node = list.nodes[n].next;
	}
	if items.is_empty() {
		"-".to_owned()
	} else {
		items.join(",")
	}
}

const SEED: u32 = 0x1357_9bdf;

/// The two people of the hotseat save, India (1) and the Vikings (2, whose
/// screen it is), at war after India's attack.
fn meeting_other(h: &mut Harness) -> i32 {
	h.load_save("saves/hotseat_vikings_3400bc.SAV");
	h.set_game_rng(SEED);
	h.set_crt_rng(SEED);
	let me = h.ui.screen_player();
	let game = &h.gs.game;
	let other = (1..Leader::COUNT as i32).rev().find(|&p| {
		p != me && game.human_players & (1u32 << p) != 0 && game.active_players & (1u32 << p) != 0
	});
	h.require(other.is_some(), "The game has a second person");
	other.unwrap()
}

/// At peace (signed through player_make_peace): gold from both people and
/// a technology only the screen player has, then `act`. The table is set up
/// anew for each message.
fn at_peace(harness: &mut Harness, act: impl FnOnce(&mut Harness, &NetworkMeeting, i32)) {
	let other = meeting_other(harness);
	let me = harness.ui.screen_player();
	Leader::make_peace(&mut harness.cx(), me, other);
	let m = NetworkMeeting::new(harness, other);
	let techs = m.f(harness).items[DiplomacyWindow::TECHNOLOGIES as usize]
		.as_ref()
		.expect("the technologies' items");
	let tech = (0..harness.gs.scenario.tech_count).find(|&t| {
		let item = &techs[t as usize];
		item.ours_tradable != 0 && item.theirs == 0
	});
	harness.require(
		tech.is_some(),
		"The screen player has a technology to offer",
	);
	let tech = tech.unwrap();
	m.put(harness, m.me, DiplomacyWindow::GOLD, 0, 10);
	m.put(harness, m.me, DiplomacyWindow::TECHNOLOGIES, tech, 0);
	m.put(harness, other, DiplomacyWindow::GOLD, 0, 5);
	act(harness, &m, tech);
	m.end(harness);
}

fn test_network_offers(harness: &mut Harness) {
	// At war only peace can be offered
	// (DiplomacyWindow::rebuild_table). Peace put on the table, then
	// taken back by the other person: a mutual offer withdrawn, which for
	// peace ends the two parties' deals.
	{
		let other = meeting_other(harness);
		let m = NetworkMeeting::new(harness, other);
		harness.require(
			harness.gs.players[m.me as usize].at_war[other as usize] != 0,
			"The two are at war",
		);
		m.put(harness, m.me, DiplomacyWindow::TREATIES, 0, 0);
		let record = m.record(harness);
		harness.check_in(
			"diplomacy_form_receive_put",
			"0x0051bb60",
			"peace_put",
			record,
		);
		DiplomacyWindow::net_trade_remove(
			&mut harness.ui_cx(),
			m.form,
			other,
			DiplomacyWindow::TREATIES,
			0,
			0,
		);
		let r = m
			.record(harness)
			.hex("rng", harness.game_rng())
			.hex("crt_rng", harness.crt_rng());
		harness.check_in(
			"diplomacy_form_receive_withdraw",
			"0x0051c060",
			"other_withdraws_peace",
			r.clone(),
		);
		harness.check_in(
			"diplomacy_form_withdraw_mutual",
			"0x0051b930",
			"other_withdraws_peace",
			r,
		);
		m.end(harness);
	}
	at_peace(harness, |h, m, _| {
		let record = m.record(h);
		h.check_in(
			"diplomacy_form_receive_put",
			"0x0051bb60",
			"at_peace_table",
			record,
		);
	});
	at_peace(harness, |h, m, tech| {
		DiplomacyWindow::net_trade_remove(
			&mut h.ui_cx(),
			m.form,
			m.me,
			DiplomacyWindow::TECHNOLOGIES,
			tech,
			1,
		);
		let record = m.record(h);
		h.check_in(
			"diplomacy_form_receive_withdraw",
			"0x0051c060",
			"screen_player_withdraws_tech",
			record,
		);
	});
	at_peace(harness, |h, m, _| {
		DiplomacyWindow::net_trade_remove(
			&mut h.ui_cx(),
			m.form,
			m.other,
			DiplomacyWindow::GOLD,
			0,
			0,
		);
		let record = m.record(h);
		h.check_in(
			"diplomacy_form_receive_withdraw",
			"0x0051c060",
			"other_withdraws_gold",
			record,
		);
	});
	at_peace(harness, |h, m, _| {
		DiplomacyWindow::net_trade_remove(
			&mut h.ui_cx(),
			m.form,
			m.other,
			DiplomacyWindow::GOLD,
			0,
			3,
		);
		let record = m.record(h);
		h.check_in(
			"diplomacy_form_receive_withdraw",
			"0x0051c060",
			"index_past_the_offers",
			record,
		);
	});
	at_peace(harness, |h, m, _| {
		DiplomacyWindow::net_trade_clear_all(&mut h.ui_cx(), m.form, m.me);
		let r = m
			.record(h)
			.add("first_their_offer", m.f(h).first_their_offer)
			.hex("rng", h.game_rng())
			.hex("crt_rng", h.crt_rng());
		h.check("screen_player_clears", r);
	});
	at_peace(harness, |h, m, _| {
		DiplomacyWindow::net_trade_clear_all(&mut h.ui_cx(), m.form, m.other);
		let r = m
			.record(h)
			.add("first_our_offer", m.f(h).first_our_offer)
			.hex("rng", h.game_rng())
			.hex("crt_rng", h.crt_rng());
		h.check("other_clears", r);
	});
}

/// Kind 0x5e (mp_send_end_deals, sent by DiplomacyWindow::send_new_deal at
/// 0x0051c3cf) arrives while a diplomacy screen is open with a table, in a
/// meeting or not (DiplomacyWindow::start_diplomacy's argument).
fn test_network_clear_deal(harness: &mut Harness) {
	for (name, meeting) in [("without_meeting", 0u8), ("in_meeting", 1)] {
		let other = meeting_other(harness);
		let me = harness.ui.screen_player();
		Leader::make_peace(&mut harness.cx(), me, other);
		let m = NetworkMeeting::new(harness, other);
		m.put(harness, m.me, DiplomacyWindow::GOLD, 0, 10);
		m.put(harness, other, DiplomacyWindow::GOLD, 0, 5);
		harness
			.ui
			.windows
			.part_mut::<DiplomacyWindow>(m.form)
			.meeting = meeting;
		DiplomacyWindow::clear_deal(&mut harness.ui_cx(), m.form);
		let f = m.f(harness);
		let r = m
			.record(harness)
			.add("meeting", f.meeting)
			.add("their_proposal", f.their_proposal)
			.add("first_their_offer", f.first_their_offer)
			.add("drawn", f.drawn)
			.hex("rng", harness.game_rng())
			.hex("crt_rng", harness.crt_rng());
		harness.check(name, r);
		m.end(harness);
	}
}

/// The menus' font's line, or the menu's row height where that is more.
fn menu_row(cx: &UiCx<'_>, menu: WindowId) -> i32 {
	let font = cx
		.ui
		.font_14
		.expect("the menus' font, which making a menu sets");
	let font = &cx.es.fonts[font];
	let line = if font.extra_height >= 0 {
		font.baseline_height + font.extra_height
	} else {
		font.line_height
	};
	line.max(cx.ui.windows.part::<PullDown>(menu).row_height)
}

/// A city citizen's menu (city_right_click_citizen, 0x004bf0a9, base PullDown
/// table 0x00671ac0), with its two items, Convert to Specialist and Draft
/// Citizen, laid out, placed and opened as PullDown::show_pos does before
/// its modal run: its size from its widest text, its margins, its border
/// and its rows of the menu font's line height (or the menu's row height
/// where that is more), then moved to the click.
struct CitizenMenu {
	menu: WindowId,
}

impl CitizenMenu {
	/// The menu, a zero-filled object of the frame, constructed.
	fn new(h: &mut Harness) -> Self {
		let mut cx = h.ui_cx();
		let cx = &mut cx;
		let menu = cx.ui.windows.make::<PullDown>(cx.es).id;
		PullDown::construct(cx, menu);
		PullDown::init(cx, menu, None);
		for (id, label) in [
			(6, civ3_game::labels::CONVERT_TO_SPECIALIST),
			(7, civ3_game::labels::DRAFT_CITIZEN),
		] {
			let text = labels::get(cx.gs, cx.es, label).map(<[u8]>::to_vec);
			PullDown::add_item(cx, menu, id, text.as_deref(), false, None);
		}
		let (margin, border) = (cx.ui.menu_margin, cx.ui.menu_border);
		let row = menu_row(cx, menu);
		let m = cx.ui.windows.part::<PullDown>(menu);
		let mut width = m.text_width + 2 * margin + 2 * border;
		if width > 1 && width & 1 != 0 {
			width -= 1;
		}
		let height = m.rows * row + 2 * border;
		GraphicWindow::resize(cx, menu, width, height, 0, 0);
		let m = cx.ui.windows.part_mut::<PullDown>(menu);
		m.dirty = 0;
		m.chosen = -1;
		Window::r#move(cx, menu, 300, 200);
		dispatch::show(cx, menu, 0);
		CitizenMenu { menu }
	}

	fn end(self, h: &mut Harness) {
		let mut cx = h.ui_cx();
		window_hide(&mut cx, self.menu);
		PullDown::destruct(&mut cx, self.menu);
		cx.ui.windows.free(cx.es, self.menu);
	}

	/// A point in the menu's own coordinates inside item row `k`.
	fn row_y(&self, h: &mut Harness, k: i32) -> i32 {
		let cx = h.ui_cx();
		let row = menu_row(&cx, self.menu);
		cx.ui.menu_border + k * row + row / 2
	}

	fn record(&self, h: &mut Harness) -> Record {
		let m = h.ui.windows.part::<PullDown>(self.menu);
		let (rows, chosen) = (m.rows, m.chosen);
		let shown = Window::shown(&mut h.ui_cx(), self.menu);
		Record::new()
			.add("rows", rows)
			.add("chosen", chosen)
			.add("shown", shown)
	}
}

fn test_context_menu_right_button(harness: &mut Harness) {
	harness.load_save("saves/iroquois_growth_limit.SAV");
	for (name, x, row) in [("press_on_item", 10, 0), ("press_outside", -5, 0)] {
		let m = CitizenMenu::new(harness);
		let y = m.row_y(harness, row);
		PullDown::on_right_down(&mut harness.ui_cx(), m.menu, x as u32, y as u32);
		let record = m.record(harness);
		harness.check(name, record);
		m.end(harness);
	}
	for (name, x, row) in [
		("release_on_first_item", 10, 0),
		("release_on_second_item", 10, 1),
		("release_outside", -5, 0),
		("release_below_items", 10, 5),
	] {
		let m = CitizenMenu::new(harness);
		let y = m.row_y(harness, row);
		PullDown::on_right_up(&mut harness.ui_cx(), m.menu, x as u32, y as u32);
		let record = m.record(harness);
		harness.check_in("context_menu_right_up", "0x0061aa80", name, record);
		m.end(harness);
	}
}

/// The city screen's improvements list (improvement_list_vtable,
/// installed at 0x00416615), filled as the screen's draw does
/// (CityManagementWindow::on_redraw's call of CityManagementWindow::show_city_improvements) for the capital
/// of the save's player. The city screen's slots 0x108 and 0x10c, which a
/// list's choice tells its parent, are method_noop_2 (0x004c1e80) and
/// method_noop_1 (0x00402010) (city_management_window_vtable 0x006658b0).
fn test_city_lists(harness: &mut Harness) {
	harness.load_save("saves/iroquois_wonders.SAV");
	let form = harness.ui.city_management.id;
	let capital = harness.gs.players[1].capital;
	let city = harness.gs.city_list.object(capital);
	harness.require(city.is_some(), "The player has a capital");
	// CityManagementWindow::show_city_management opens the screen's window before its first draw.
	harness
		.ui
		.windows
		.part_mut::<CityManagementWindow>(form)
		.city = city;
	dispatch::show(&mut harness.ui_cx(), form, 0);
	CityManagementWindow::show_city_improvements(&mut harness.ui_cx(), form);
	let list = harness
		.ui
		.windows
		.part::<CityManagementWindow>(form)
		.improvements_list
		.id;
	harness.require(
		harness.ui.windows.part::<ListBoxBase>(list).rows.list.count > 1,
		"The capital has several improvements",
	);
	let row_y = |h: &Harness, k: i32| part_row_y(h.ui.windows.part::<ListBoxBase>(list), k) as u32;
	let x = part_row_x(harness.ui.windows.part::<ListBoxBase>(list)) as u32;
	let record = |h: &mut Harness| {
		let list_box = h.ui.windows.part::<ListBoxBase>(list);
		let (rows, selected, hovered) = (
			list_box.rows.list.count,
			list_box.selected,
			list_box.hovered_row,
		);
		let top = h.ui.windows.part::<ListBox>(list).top;
		let notice = h.ui.list_box_notice;
		let shown = Window::shown(&mut h.ui_cx(), list);
		Record::new()
			.add("rows", rows)
			.add("top", top)
			.add("selected", selected)
			.add("hovered", hovered)
			.add("notice", notice)
			.add("shown", shown)
	};
	let player_record = record(harness);
	harness.check("filled", player_record);
	use civ3_ui::city::city_form_life::{
		improvements_list_left_button_up, improvements_list_right_down,
		tagged_list_box_left_double_click, tagged_list_box_right_double_click,
	};
	// A release of the left button over the list does nothing.
	let y1 = row_y(harness, 1);
	improvements_list_left_button_up(&mut harness.ui_cx(), list, x, y1);
	let player_record = record(harness);
	harness.check_in(
		"improvements_list_left_button_up",
		"0x00427090",
		"left_release_on_row_1",
		player_record,
	);
	// A left double click chooses the row the first press selected, a right
	// one as well with the notice set.
	improvements_list_right_down(&mut harness.ui_cx(), list, x, y1);
	tagged_list_box_left_double_click(&mut harness.ui_cx(), list, x, y1);
	let player_record = record(harness);
	harness.check_in(
		"tagged_list_box_left_double_click",
		"0x00427010",
		"left_double_click_row_1",
		player_record,
	);
	let y0 = row_y(harness, 0);
	tagged_list_box_right_double_click(&mut harness.ui_cx(), list, x, y0);
	let player_record = record(harness);
	harness.check_in(
		"tagged_list_box_right_double_click",
		"0x00427020",
		"right_double_click_row_0",
		player_record,
	);
	dispatch::hide(&mut harness.ui_cx(), list);
	dispatch::hide(&mut harness.ui_cx(), form);
	harness
		.ui
		.windows
		.part_mut::<CityManagementWindow>(form)
		.city = None;
}

pub const TESTS: &[TestEntry] = &[
	rule_test!(
		"ui_lists",
		"resource_pedia_section",
		"0x004c9820",
		test_resource_sections
	),
	rule_test!(
		"ui_lists",
		"player_capitals_share_landmass",
		"0x00501390",
		test_capital_landmass
	),
	rule_test!(
		"ui_lists",
		"campaign_chosen",
		"0x004aaa40",
		test_campaign_chosen
	),
	rule_test!(
		"ui_lists",
		"gamespy_connecting_on_key",
		"0x0053a730",
		test_gamespy_connecting
	),
	rule_test!(
		"ui_lists",
		"list_box_input_wheel",
		"0x00619040",
		test_scenario_list_input
	),
	rule_test!(
		"ui_lists",
		"drop_list_input_wheel",
		"0x00622280",
		test_drop_list_input
	),
	rule_test!(
		"ui_lists",
		"diplomacy_form_receive_clear",
		"0x0051bc80",
		test_network_offers
	),
	rule_test!(
		"ui_lists",
		"diplomacy_form_clear_deal",
		"0x0051c6b0",
		test_network_clear_deal
	),
	rule_test!(
		"ui_lists",
		"context_menu_right_down",
		"0x0061a930",
		test_context_menu_right_button
	),
	rule_test!(
		"ui_lists",
		"tagged_list_box_left_double_click",
		"0x00427010",
		test_city_lists
	),
];
