//! The advisors' screens (culture, domestic, trade, military, science,
//! foreign, espionage, wonders, spaceship) driven by their mouse, wheel
//! and keys, a popup's script buttons, a button's drag and the city
//! screen's popup of strategic resources as a grid.

use civ3_engine::regions::{UiRect, WindowId};
use civ3_game::city::{City, CityRef};
use civ3_game::player::Leader;
use civ3_game::state::{find_city, find_unit, scenario};
use civ3_game::unit::Unit;
use civ3_ui::advisor_culture::CultureAdvisor;
use civ3_ui::advisor_domestic::DomesticAdvisor;
use civ3_ui::advisor_espionage::EspionageWindow;
use civ3_ui::advisor_foreign::ForeignAdvisor;
use civ3_ui::advisor_military::MilitaryAdvisor;
use civ3_ui::advisor_spaceship::SpaceShipView;
use civ3_ui::advisor_trade::TradeAdvisor;
use civ3_ui::advisor_tree::TechChooser;
use civ3_ui::advisor_wonders::WonderWindow;
use civ3_ui::advisors_form::AdvisorWindow;
use civ3_ui::check_box::CheckBoxState;
use civ3_ui::choice_grid::SpriteBoxState;
use civ3_ui::city_form::CityManagementWindow;
use civ3_ui::civilopedia::Civilopedia;
use civ3_ui::controls::window::window_show;
use civ3_ui::controls::{BaseButton, FlatButton};
use civ3_ui::diplomacy_form::DiplomacyWindow;
use civ3_ui::dispatch;
use civ3_ui::engine::form::{SurfaceAt, Window};
use civ3_ui::list_box::ListBoxBase;
use civ3_ui::main_screen::Console;
use civ3_ui::map_view::MiniMap;
use civ3_ui::popup::popup::popup_form;
use civ3_ui::popup::{BasePopup, Dialogs};
use civ3_ui::scroll_bar::ScrollBar;
use civ3_ui::state::UiCx;

use crate::harness::{Harness, Record, TestEntry, UiHarness, queue_steps, rule_test};

/// Popup::keep: the position's coordinate kept.
const POPUP_KEEP: i32 = 0x2000;

fn screen_player(h: &Harness) -> i32 {
	let main = h.ui.console.id;
	h.ui.windows.part::<Console>(main).screen_player
}

fn shown(cx: &mut UiCx<'_>, id: WindowId) -> bool {
	Window::shown(cx, id) != 0
}

/// The advisors opened on a page as AdvisorWindow::open_advisor (0x0049d070)
/// opens them before its run loop: the page chosen while the form is
/// closed, the form opened and its page refreshed, which shows it.
fn open_advisors(h: &mut Harness, page: i32) -> WindowId {
	let advisors = h.ui.advisors.id;
	h.ui.windows.part_mut::<AdvisorWindow>(advisors).current = page;
	let cx = &mut h.ui_cx();
	window_show(cx, advisors, 0);
	AdvisorWindow::refresh_shown(cx, advisors);
	advisors
}

/// A saved game loaded as the load dialog's views step
/// (`civ3_ui::game::save::save_dialogs`, views_steps) follows the load: the
/// harness lays out the main map view, and this the advisors' map view,
/// which the cultural advisor draws.
fn load(h: &mut Harness, save: &str) {
	h.load_save(save);
	let culture = h.ui.culture_advisor.id;
	let view =
		h.ui.windows
			.part::<CultureAdvisor>(culture)
			.map
			.expect("the cultural advisor's map view");
	let cx = &mut h.ui_cx();
	MiniMap::init(cx, view, 0x12c, 0x91, 1);
	MiniMap::map_update(cx, view);
}

fn mid_x(rect: &UiRect) -> i32 {
	(rect.left + rect.right) / 2
}
fn mid_y(rect: &UiRect) -> i32 {
	(rect.top + rect.bottom) / 2
}

fn test_culture_advisor(harness: &mut Harness) {
	load(harness, "saves/benchmark_civ3complete.SAV");
	let advisors = open_advisors(harness, 0);
	let domestic = harness.ui.domestic_advisor.id;
	let culture = harness.ui.culture_advisor.id;
	let listed = harness
		.ui
		.windows
		.part::<DomesticAdvisor>(domestic)
		.city_count;
	let domestic_shown = shown(&mut harness.ui_cx(), domestic);
	harness.require(
		domestic_shown && listed > 8,
		"The domestic advisor lists more than a page of Persia's cities",
	);
	let domestic_city = |h: &Harness, row: u32| {
		let d = h.ui.windows.part::<DomesticAdvisor>(domestic);
		i32::from(d.city_ids[(d.first_city as u32 + row) as i32 as usize])
	};
	let record = |h: &mut Harness| {
		let page = h.ui.windows.part::<AdvisorWindow>(advisors).current;
		let domestic_shown = shown(&mut h.ui_cx(), domestic);
		let culture_shown = shown(&mut h.ui_cx(), culture);
		let c = h.ui.windows.part::<CultureAdvisor>(culture);
		let row = c.selected_row;
		let row_city = if row < 0 {
			-1
		} else {
			c.city_ids[row as usize]
		};
		Record::new()
			.add("page", page)
			.add("domestic_shown", domestic_shown)
			.add("culture_shown", culture_shown)
			.add("culture_listed", c.city_count)
			.add("selected_row", c.selected_row)
			.add("selected_city", row_city)
			.add("first_city", c.first_city)
	};
	// A right-click on a city's row in the domestic advisor, away from its
	// production column (0x0051fd32), selects the city in the cultural
	// advisor and turns to it.
	let row2 = harness
		.ui
		.windows
		.part::<DomesticAdvisor>(domestic)
		.row_boxes[2];
	DomesticAdvisor::on_right_click(
		&mut harness.ui_cx(),
		domestic,
		mid_x(&row2) as u32,
		mid_y(&row2) as u32,
	);
	let player_record = record(harness).add("clicked_city", domestic_city(harness, 2));
	harness.check("domestic_row_2", player_record);

	// A right-click on a city row of the cultural advisor goes back. The
	// row's start, left of the culture column whose right-click opens the
	// Civilopedia (x 0x175 to 0x1b1).
	let culture_row = harness.ui.windows.part::<CultureAdvisor>(culture).row_boxes[1];
	let (culture_x, culture_y) = (culture_row.left + 8, mid_y(&culture_row));
	CultureAdvisor::on_right_click(
		&mut harness.ui_cx(),
		culture,
		culture_x as u32,
		culture_y as u32,
	);
	let player_record = record(harness);
	harness.check_in(
		"culture_advisor_right_up",
		"0x004fb860",
		"city_row_to_domestic",
		player_record,
	);

	let row5 = harness
		.ui
		.windows
		.part::<DomesticAdvisor>(domestic)
		.row_boxes[5];
	DomesticAdvisor::on_right_click(
		&mut harness.ui_cx(),
		domestic,
		mid_x(&row5) as u32,
		mid_y(&row5) as u32,
	);
	let player_record = record(harness).add("clicked_city", domestic_city(harness, 5));
	harness.check("domestic_row_5", player_record);

	// The advisors form passes a right-up on to its page (0x0049d8bb).
	AdvisorWindow::right_click(&mut harness.ui_cx(), advisors, culture_x, culture_y);
	let player_record = record(harness);
	harness.check_in(
		"advisors_right_up",
		"0x0049d850",
		"passed_to_culture_page",
		player_record,
	);
	// F5 turns to the cultural advisor through AdvisorWindow::on_key's tabs
	// (0x0049d504), which refresh the page chosen.
	AdvisorWindow::on_key(&mut harness.ui_cx(), advisors, 0, 0x74);
	let player_record = record(harness);
	harness.check_in(
		"advisors_refresh",
		"0x0049d240",
		"f5_culture_page",
		player_record,
	);

	// Away from any region, nothing happens.
	CultureAdvisor::on_right_click(&mut harness.ui_cx(), culture, 4, 4);
	let player_record = record(harness);
	harness.check_in(
		"culture_advisor_right_up",
		"0x004fb860",
		"outside_regions",
		player_record,
	);

	// The culture meter's panel opens the Civilopedia's page on culture
	// (Civilopedia::view_entry_by_key), which the player leaves with Escape.
	let pedia = harness.ui.civilopedia.id;
	let pedia_record = |h: &mut Harness| {
		let current = h.ui.windows.part::<Civilopedia>(pedia).current;
		let pedia_shown = shown(&mut h.ui_cx(), pedia);
		record(h)
			.add("pedia_entry", current)
			.add("pedia_shown", pedia_shown)
	};
	harness.queue_input("key ESCAPE");
	CultureAdvisor::on_right_click(&mut harness.ui_cx(), culture, 0x200, 0x80);
	let r = pedia_record(harness);
	harness.check_in("culture_advisor_right_up", "0x004fb860", "culture_help", r);
	// A building of the chosen city opens its own page.
	harness.require(
		harness
			.ui
			.windows
			.part::<CultureAdvisor>(culture)
			.shown_buildings[0]
			!= -1,
		"The chosen city shows a building",
	);
	let building = harness
		.ui
		.windows
		.part::<CultureAdvisor>(culture)
		.building_boxes[0];
	harness.queue_input("key ESCAPE");
	CultureAdvisor::on_right_click(
		&mut harness.ui_cx(),
		culture,
		mid_x(&building) as u32,
		mid_y(&building) as u32,
	);
	let first_building = harness
		.ui
		.windows
		.part::<CultureAdvisor>(culture)
		.shown_buildings[0];
	let r = pedia_record(harness).add("building", first_building);
	harness.check_in("culture_advisor_right_up", "0x004fb860", "building_page", r);

	// The wheel over the cities (x below 0x2d2) and over the buildings.
	let wheel = |h: &mut Harness, delta: i32, x: i32| {
		CultureAdvisor::wheel(&mut h.ui_cx(), culture, delta, x);
		let c = h.ui.windows.part::<CultureAdvisor>(culture);
		let (first, last_city, last_building) = (
			c.first_building,
			c.previous_first_city,
			c.previous_first_building,
		);
		record(h)
			.add("first_building", first)
			.add("last_first_city", last_city)
			.add("last_first_building", last_building)
	};
	for (name, delta, x) in [
		("cities_up_at_top", 120, 0x100),
		("cities_down", -120, 0x100),
		("cities_down_again", -120, 0x100),
		("cities_up", 120, 0x100),
		("buildings_down_at_end", -120, 0x300),
		("buildings_up_at_top", 120, 0x300),
	] {
		let r = wheel(harness, delta, x);
		harness.check_in("culture_advisor_wheel", "0x004fbc50", name, r);
	}

	// A double click away from the rows leaves the page open.
	CultureAdvisor::double_click(&mut harness.ui_cx(), culture, 4, 4);
	let player_record = record(harness);
	harness.check_in(
		"culture_advisor_double_click",
		"0x004fbcf0",
		"outside_rows",
		player_record,
	);
	// On a city's row it closes the page and opens the City screen
	// (zoom_to), which closes the advisors, until the player leaves it.
	let (city_row, row_city) = {
		let c = harness.ui.windows.part::<CultureAdvisor>(culture);
		(
			c.row_boxes[2],
			c.city_ids[(c.first_city as u32 + 2) as i32 as usize],
		)
	};
	harness.queue_input("key ESCAPE");
	CultureAdvisor::double_click(
		&mut harness.ui_cx(),
		culture,
		city_row.left + 8,
		mid_y(&city_row),
	);
	let city_form = harness.ui.city_management.id;
	let form_shown = shown(&mut harness.ui_cx(), advisors);
	let city_screen_open = harness
		.ui
		.windows
		.part::<CityManagementWindow>(city_form)
		.is_open;
	let city_screen_shown = shown(&mut harness.ui_cx(), city_form);
	let player_record = record(harness)
		.add("row_city", row_city)
		.add("form_shown", form_shown)
		.add("city_screen_open", city_screen_open)
		.add("city_screen_shown", city_screen_shown);
	harness.check_in(
		"culture_advisor_double_click",
		"0x004fbcf0",
		"city_row_opens_city_screen",
		player_record,
	);
	if shown(&mut harness.ui_cx(), advisors) {
		dispatch::hide(&mut harness.ui_cx(), advisors);
	}

	// Rome has four cities: a double click on a row past them finds no city
	// and leaves the page open.
	load(harness, "saves/rome_multiplayer.SAV");
	open_advisors(harness, 4);
	harness.require(
		harness
			.ui
			.windows
			.part::<CultureAdvisor>(culture)
			.city_count
			== 4,
		"Rome lists four cities",
	);
	let empty_row = harness.ui.windows.part::<CultureAdvisor>(culture).row_boxes[6];
	CultureAdvisor::double_click(
		&mut harness.ui_cx(),
		culture,
		empty_row.left + 8,
		mid_y(&empty_row),
	);
	let player_record = record(harness);
	harness.check_in(
		"culture_advisor_double_click",
		"0x004fbcf0",
		"row_without_city",
		player_record,
	);
	dispatch::hide(&mut harness.ui_cx(), advisors);
}

/// A checksum of a surface's pixels in a box, every second pixel each way,
/// for drawing that leaves no other trace.
fn pixels(cx: &mut UiCx<'_>, at: SurfaceAt, left: i32, top: i32, right: i32, bottom: i32) -> u32 {
	cx.with_surface(at, |calls, s| {
		let es = civ3_engine::pcx::BufferOwner::es(calls);
		let mut hash = 2_166_136_261u32;
		for y in (top..bottom).step_by(2) {
			for x in (left..right).step_by(2) {
				hash ^= s.get_pixel(es, x as u32, y as u32);
				hash = hash.wrapping_mul(16_777_619);
			}
		}
		hash
	})
}

fn test_trade_advisor(harness: &mut Harness) {
	// Thirteen of the player's fourteen cities here are not connected to
	// its capital, more than the list's seven rows.
	load(harness, "saves/rome_conquest.SAV");
	let mut advisors = open_advisors(harness, 1);
	let trade = harness.ui.trade_advisor.id;
	let trade_shown = shown(&mut harness.ui_cx(), trade);
	harness.require(trade_shown, "The trade advisor is shown");
	let goods = |h: &mut Harness| {
		let mut rec = Record::new();
		for k in 0..7 {
			let advisor = h.ui.windows.part::<TradeAdvisor>(trade).city_boxes[k];
			let p = pixels(
				&mut h.ui_cx(),
				SurfaceAt::Form(trade),
				advisor.left,
				advisor.top - 4,
				advisor.right,
				advisor.bottom,
			);
			rec = rec.hex(&format!("row{k}"), p);
		}
		let skipped = h.ui.windows.part::<TradeAdvisor>(trade).offset_unconnected;
		rec.add("skipped", skipped)
	};
	// The paint (0x005ab90d) draws the unconnected cities, each with its
	// goods (0x005ac010).
	TradeAdvisor::on_redraw(&mut harness.ui_cx(), trade);
	let r = goods(harness);
	harness.check_in(
		"trade_draw_city_goods",
		"0x005ad320",
		"first_unconnected_rows",
		r,
	);
	// The wheel over the unconnected list tests the count of the connected
	// cities (0x005afd40), one here, so it does not move.
	TradeAdvisor::wheel(&mut harness.ui_cx(), trade, -120, 0x180, 0x200);
	let t = harness.ui.windows.part::<TradeAdvisor>(trade);
	let record = Record::new()
		.add("skipped", t.offset_unconnected)
		.add("connected_skipped", t.offset_connected);
	harness.check_in(
		"trade_wheel",
		"0x005afd40",
		"unconnected_list_kept_by_connected_count",
		record,
	);
	// Scrolled by its bar, the list draws the next cities' goods.
	harness
		.ui
		.windows
		.part_mut::<TradeAdvisor>(trade)
		.offset_unconnected = 3;
	TradeAdvisor::on_redraw(&mut harness.ui_cx(), trade);
	let r = goods(harness);
	harness.check_in(
		"trade_draw_city_goods",
		"0x005ad320",
		"scrolled_unconnected_rows",
		r,
	);
	// The close button tells its parent (0x0060b893), which tells the form.
	let close = harness.ui.windows.part::<TradeAdvisor>(trade).close.id;
	BaseButton::click(&mut harness.ui_cx(), close);
	let r = Record::new()
		.add("form_shown", shown(&mut harness.ui_cx(), advisors))
		.add("page_shown", shown(&mut harness.ui_cx(), trade));
	harness.check_in("trade_button", "0x005ab660", "close_button", r);

	load(harness, "saves/benchmark_civ3complete.SAV");
	advisors = open_advisors(harness, 1);
	TradeAdvisor::on_redraw(&mut harness.ui_cx(), trade);
	let offsets = |h: &Harness| {
		let t = h.ui.windows.part::<TradeAdvisor>(trade);
		Record::new()
			.add("connected", t.offset_connected)
			.add("unconnected", t.offset_unconnected)
			.add("civs", t.offset_civs)
	};
	// The connected list (x to 0xf4) holds 59 cities, the civilizations'
	// (x from 0x22c) Persia's six partners.
	for (name, delta, x, y) in [
		("connected_up_at_top", 120, 0x80, 0x200),
		("connected_down", -120, 0x80, 0x200),
		("connected_down_again", -120, 0x80, 0x200),
		("connected_up", 120, 0x80, 0x200),
		("above_lists", -120, 0x80, 0x100),
		("civs_down", -120, 0x300, 0x200),
		("civs_up", 120, 0x300, 0x200),
		("civs_up_at_top", 120, 0x300, 0x200),
		("zero_delta", 0, 0x80, 0x200),
	] {
		TradeAdvisor::wheel(&mut harness.ui_cx(), trade, delta, x, y);
		let r = offsets(harness);
		harness.check_in("trade_wheel", "0x005afd40", name, r);
	}

	// A right-click on a partner's box left of its goods (0x5a past its
	// left) shows nothing more and opens nothing. The first box holds the
	// list's heading (TradeAdvisor::draw_trading_partners, 0x005ac050), the second the
	// first partner.
	let civ_box = harness.ui.windows.part::<TradeAdvisor>(trade).civ_boxes[1];
	let hovers = |h: &Harness| {
		let t = h.ui.windows.part::<TradeAdvisor>(trade);
		let mut rec = Record::new();
		for (k, hover) in t.hover.iter().enumerate() {
			rec = rec.add(&format!("hover{k}"), *hover);
		}
		rec.add("cursor_set", t.cursor_set)
	};
	TradeAdvisor::right_click(
		&mut harness.ui_cx(),
		trade,
		civ_box.left + 4,
		mid_y(&civ_box),
	);
	let civ = harness.ui.windows.part::<TradeAdvisor>(trade).civ_ids[1];
	let r = hovers(harness).add("civ", civ);
	harness.check_in(
		"trade_right_click",
		"0x005ac7f0",
		"partner_box_left_edge",
		r,
	);
	TradeAdvisor::right_click(&mut harness.ui_cx(), trade, 2, 2);
	let r = hovers(harness);
	harness.check_in("trade_right_click", "0x005ac7f0", "outside_boxes", r);
	// On the first good a partner can sell, its page in the Civilopedia,
	// which the player leaves.
	{
		let me = screen_player(harness);
		let pedia = harness.ui.civilopedia.id;
		// The first partner's box with goods to sell, the first of them and
		// how many.
		let civ_ids = harness.ui.windows.part::<TradeAdvisor>(trade).civ_ids;
		let found = (1..8).find_map(|k| {
			let civ = civ_ids[k];
			if civ <= 0 {
				return None;
			}
			let mut goods = (0..harness.gs.scenario.resource_count).filter(|&g| {
				Leader::can_export_resource_to(&harness.gs, civ, me, g, true, true, true)
			});
			let first = goods.next()?;
			Some((k, first, 1 + goods.count() as i32))
		});
		harness.require(found.is_some(), "A partner can sell Persia a good");
		let (box_, good, total) = found.unwrap();
		let partner = harness.ui.windows.part::<TradeAdvisor>(trade).civ_boxes[box_];
		harness.queue_input("key ESCAPE");
		TradeAdvisor::right_click(
			&mut harness.ui_cx(),
			trade,
			partner.left + 0x5a + 2,
			mid_y(&partner),
		);
		let current = harness.ui.windows.part::<Civilopedia>(pedia).current;
		let pedia_shown = shown(&mut harness.ui_cx(), pedia);
		let r = hovers(harness)
			.add("box", box_ as i32)
			.add("good", good)
			.add("goods", total)
			.add("pedia_entry", current)
			.add("pedia_shown", pedia_shown);
		harness.check_in("trade_right_click", "0x005ac7f0", "partner_good_page", r);
	}

	// A double click opens diplomacy only on a box with a civilization and
	// while no diplomacy is open (0x005afbd0).
	TradeAdvisor::double_click(&mut harness.ui_cx(), trade, 2, 2);
	let busy = harness.ui.windows.part::<TradeAdvisor>(trade).busy;
	let r = Record::new()
		.add("busy", busy)
		.add("form_shown", shown(&mut harness.ui_cx(), advisors));
	harness.check_in("trade_double_click", "0x005afbd0", "outside_boxes", r);
	let last_box = harness.ui.windows.part::<TradeAdvisor>(trade).civ_boxes[7];
	harness.require(
		harness.ui.windows.part::<TradeAdvisor>(trade).civ_ids[7] == -1,
		"Persia's six partners leave the last box empty",
	);
	TradeAdvisor::double_click(
		&mut harness.ui_cx(),
		trade,
		mid_x(&last_box),
		mid_y(&last_box),
	);
	let (busy, civ) = {
		let t = harness.ui.windows.part::<TradeAdvisor>(trade);
		(t.busy, t.civ_ids[7])
	};
	let r = Record::new()
		.add("busy", busy)
		.add("civ", civ)
		.add("form_shown", shown(&mut harness.ui_cx(), advisors));
	harness.check_in("trade_double_click", "0x005afbd0", "box_without_civ", r);
	// On a partner's box: the advisors close for the diplomacy screen, which
	// the player leaves with Escape.
	{
		let partner = harness.ui.windows.part::<TradeAdvisor>(trade).civ_boxes[1];
		let diplomacy = harness.ui.diplomacy_window.id;
		harness.queue_input("key ESCAPE");
		TradeAdvisor::double_click(
			&mut harness.ui_cx(),
			trade,
			mid_x(&partner),
			mid_y(&partner),
		);
		let (busy, civ) = {
			let t = harness.ui.windows.part::<TradeAdvisor>(trade);
			(t.busy, t.civ_ids[1])
		};
		let other = harness.ui.windows.part::<DiplomacyWindow>(diplomacy).other;
		let record = Record::new()
			.add("busy", busy)
			.add("civ", civ)
			.add("other", other)
			.add("diplomacy_shown", shown(&mut harness.ui_cx(), diplomacy))
			.add("form_shown", shown(&mut harness.ui_cx(), advisors));
		harness.check_in(
			"trade_double_click",
			"0x005afbd0",
			"partner_box_diplomacy",
			record,
		);
		advisors = open_advisors(harness, 1);
	}
	// Another id than the close button's does nothing.
	TradeAdvisor::button(&mut harness.ui_cx(), trade, 0);
	let r = Record::new().add("form_shown", shown(&mut harness.ui_cx(), advisors));
	harness.check_in("trade_button", "0x005ab660", "other_id", r);
	dispatch::hide(&mut harness.ui_cx(), advisors);
}

fn test_military_advisor(harness: &mut Harness) {
	let military = harness.ui.military_advisor.id;
	let rows = |h: &Harness| {
		let m = h.ui.windows.part::<MilitaryAdvisor>(military);
		let mut rec = Record::new()
			.add("shown_player", m.shown_player)
			.add("menu_state", m.menu_state);
		for (k, (first_type, first_city)) in
			m.first_type_row.iter().zip(&m.first_city_row).enumerate()
		{
			rec = rec
				.add(&format!("first_type{k}"), *first_type)
				.add(&format!("first_city{k}"), *first_city);
		}
		let columns: String = m
			.row_columns
			.iter()
			.flatten()
			.chain(&m.panel_columns)
			.map(|column| format!("{column},"))
			.collect();
		rec.add("columns", columns)
	};
	// The player has met no one in this game: the chooser of the right-hand
	// heading (0x00571ff6) lists nobody and opens no menu.
	load(harness, "saves/middle_ages_histograph.SAV");
	let mut advisors = open_advisors(harness, 2);
	let military_shown = shown(&mut harness.ui_cx(), military);
	harness.require(military_shown, "The military advisor is shown");
	MilitaryAdvisor::choose_player(&mut harness.ui_cx(), military);
	let r = rows(harness);
	harness.check_in(
		"military_advisor_choose_player",
		"0x00570e20",
		"nobody_met",
		r,
	);
	dispatch::hide(&mut harness.ui_cx(), advisors);

	load(harness, "saves/benchmark_civ3complete.SAV");
	advisors = open_advisors(harness, 2);
	// Persia has met six civilizations: the menu of them runs until the
	// player leaves it (Escape, no choice) or chooses with the arrows and
	// Return (PullDown::on_key_click).
	for (name, steps) in [
		("menu_left", "key ESCAPE"),
		("third_chosen", "key DOWN; key DOWN; key DOWN; key RETURN"),
		("last_chosen_round_the_top", "key UP; key RETURN"),
	] {
		harness.queue_input(steps);
		MilitaryAdvisor::choose_player(&mut harness.ui_cx(), military);
		let r = rows(harness);
		harness.check_in("military_advisor_choose_player", "0x00570e20", name, r);
	}
	let our_row = harness
		.ui
		.windows
		.part::<MilitaryAdvisor>(military)
		.our_hit_rows[0];
	for (name, delta, x, y) in [
		("left_down", -120, 0x100, 0x150),
		("left_down_again", -120, 0x100, 0x150),
		("left_up", 120, 0x100, 0x150),
		("right_list", -120, 0x300, 0x150),
		("our_first_row", -120, mid_x(&our_row), mid_y(&our_row)),
		("left_panel", -120, 0x90, 0x2a0),
	] {
		MilitaryAdvisor::wheel(&mut harness.ui_cx(), military, delta, x, y);
		let r = rows(harness);
		harness.check_in("military_advisor_wheel", "0x00575fa0", name, r);
	}
	// The close button, the only button the screen parents (0x0056e2eb),
	// closes the advisors through the form's button (0x0056f970).
	let close = harness
		.ui
		.windows
		.part::<MilitaryAdvisor>(military)
		.close_button
		.id;
	BaseButton::click(&mut harness.ui_cx(), close);
	let r = Record::new().add("form_shown", shown(&mut harness.ui_cx(), advisors));
	harness.check_in("military_advisor_scrolled", "0x0056f970", "close_button", r);
}

fn test_tech_goals(harness: &mut Harness) {
	load(harness, "saves/iroquois_democracy_research.SAV");
	let me = screen_player(harness);
	// Goals queued in the order of the tree, the second since learned some
	// other way (a trade, a hut or a theft), as the tree's chart can queue
	// them (0x005a74e7 drops the known ones only as it closes).
	let research = harness.gs.players[me as usize].research;
	let count = harness.gs.scenario.tech_count;
	let known = (0..count).find(|&tech| Leader::has_tech(&harness.gs, me, tech));
	let other_unknown =
		(0..count).find(|&tech| tech != research && !Leader::has_tech(&harness.gs, me, tech));
	harness.require(
		known.is_some() && research >= 0 && other_unknown.is_some(),
		"The Iroquois know some techs and not others",
	);
	let (known, unknown) = (known.unwrap(), [research, other_unknown.unwrap()]);
	let advisors = open_advisors(harness, 5);
	let tree = harness.ui.tech_chooser.id;
	let tree_shown = shown(&mut harness.ui_cx(), tree);
	harness.require(
		tree_shown && harness.ui.windows.part::<TechChooser>(tree).thief == -1,
		"The science advisor shows the player's tree",
	);
	let owner = harness
		.ui
		.windows
		.part::<TechChooser>(tree)
		.tech_queue
		.expect("the tree's ring of goals")
		.0 as usize;
	let goals = |h: &mut Harness| {
		let page = h.ui.windows.part::<AdvisorWindow>(advisors).current;
		let tree_shown = shown(&mut h.ui_cx(), tree);
		let ring = &h.gs.players[owner].research_goals;
		let mut list = String::new();
		for k in 0..ring.count {
			list += &format!("{},", ring.items.0[((ring.start + k) % 256) as usize]);
		}
		Record::new()
			.add("goals", list)
			.add("count", ring.count)
			.add("changed", ring.changed)
			.add("research", h.gs.players[me as usize].research)
			.add("page", page)
			.add("tree_shown", tree_shown)
	};
	{
		let ring = &mut harness.gs.players[owner].research_goals;
		ring.start = 254;
		ring.count = 3;
		ring.items.0[254] = unknown[0];
		ring.items.0[255] = known;
		ring.items.0[0] = unknown[1];
		ring.changed = 0;
	}
	// F1 leaves the tree for the domestic advisor (0x0049d487), which asks
	// the tree whether it closes (slot 0x178).
	AdvisorWindow::on_key(&mut harness.ui_cx(), advisors, 0, 0x70);
	let r = goals(harness)
		.add("known", known)
		.add("first", unknown[0])
		.add("last", unknown[1]);
	harness.check_in(
		"tech_queue_remove_cell",
		"0x005aa060",
		"known_goal_dropped_on_close",
		r,
	);
	dispatch::hide(&mut harness.ui_cx(), advisors);
}

/// The lines a drawing counts between the leaders' places (0x3654), as
/// "from>to:count" for each nonzero count.
fn line_counts(h: &Harness, foreign: WindowId) -> String {
	let counts = &h.ui.windows.part::<ForeignAdvisor>(foreign).line_counts;
	let mut list = String::new();
	for (k, &n) in counts.iter().enumerate() {
		if n != 0 {
			list += &format!("{}>{}:{n},", k / 8, k % 8);
		}
	}
	list
}

/// The first a, b and d in the game, a below b, where a holds an alliance
/// (or an embargo) with b against d, as draw_triples (0x0052f268) looks.
fn first_triple(h: &Harness, embargo: bool) -> Option<(i32, i32, i32)> {
	let in_game = h.gs.game.active_players;
	for a in 1..32u32 {
		for b in a + 1..32 {
			for d in 1..32u32 {
				if (in_game >> a) & (in_game >> b) & (in_game >> d) & 1 == 0 {
					continue;
				}
				let owner = &h.gs.players[a as usize];
				let targets = if embargo {
					owner.embargoes[d as usize]
				} else {
					owner.alliances[d as usize]
				};
				if (targets >> b) & 1 != 0 {
					return Some((a as i32, b as i32, d as i32));
				}
			}
		}
	}
	None
}

fn test_foreign_advisor(harness: &mut Harness) {
	let run = |harness: &mut Harness, save: &str, name: &str, embargo: bool| {
		load(harness, save);
		let advisors = open_advisors(harness, 3);
		let foreign = harness.ui.foreign_advisor.id;
		let foreign_shown = shown(&mut harness.ui_cx(), foreign);
		harness.require(foreign_shown, "The foreign advisor is shown");
		let triple = first_triple(harness, embargo);
		harness.require(
			triple.is_some(),
			"Two civilizations hold a pact against a third",
		);
		let (a, b, d) = triple.unwrap();
		if embargo {
			// The trade tab (0x0052f845 draws its pacts).
			let tab = harness.ui.windows.part::<ForeignAdvisor>(foreign).tab_boxes[1];
			ForeignAdvisor::on_left(&mut harness.ui_cx(), foreign, mid_x(&tab), mid_y(&tab));
		}
		// The first of the pact's leaders chosen, so that its lines show.
		for k in 0..8 {
			if harness
				.ui
				.windows
				.part::<ForeignAdvisor>(foreign)
				.record
				.compared[k]
				== a
			{
				let leader = harness
					.ui
					.windows
					.part::<ForeignAdvisor>(foreign)
					.leader_boxes[k];
				ForeignAdvisor::on_left(
					&mut harness.ui_cx(),
					foreign,
					mid_x(&leader),
					mid_y(&leader),
				);
			}
		}
		let record = &harness.ui.windows.part::<ForeignAdvisor>(foreign).record;
		let compared: String = record
			.compared
			.iter()
			.zip(&record.compared_flags)
			.map(|(player, flags)| format!("{player}/{flags},"))
			.collect();
		let knows = ForeignAdvisor::knows_triple(&mut harness.ui_cx(), a, b, d);
		let triple_record = |h: &Harness| {
			Record::new()
				.add("a", a)
				.add("b", b)
				.add("d", d)
				.add("compared", &compared)
				.add("knows", knows)
				.add(
					"mode",
					h.ui.windows.part::<ForeignAdvisor>(foreign).record.mode,
				)
		};
		let r = triple_record(harness);
		harness.check_in(
			"foreign_advisor_knows_triple",
			"0x005345a0",
			format!("{name}_triple"),
			r,
		);
		// The pacts' check box, alliances' fifth of the relations tab and
		// embargoes' third of the trade tab's, ticked by its key's Space
		// (0x0061ef0a), as the window's raw key (0x006062ce) passes it on.
		let check_box = harness
			.ui
			.windows
			.part::<ForeignAdvisor>(foreign)
			.check_boxes[if embargo { 8 } else { 4 }]
		.id;
		let marked = |h: &mut Harness| CheckBoxState::state_id(&mut h.ui_cx(), check_box, 0);
		let before = marked(harness);
		ForeignAdvisor::draw(&mut harness.ui_cx(), foreign);
		let unticked = pixels(
			&mut harness.ui_cx(),
			SurfaceAt::Form(foreign),
			0,
			0,
			0x2d0,
			0x2c0,
		);
		Window::key_down_event(&mut harness.ui_cx(), check_box, 0x20);
		let after = marked(harness);
		let cursor_row = CheckBoxState::of(&harness.ui.windows, check_box).cursor_row;
		let r = Record::new()
			.add("before", before)
			.add("after", after)
			.add("cursor_row", cursor_row);
		harness.check_in(
			"check_box_toggle",
			"0x0061e1d0",
			format!("{name}_space_ticks"),
			r,
		);
		// The paint (slot 0x58) reads the boxes, then draws the lines and
		// the dashed triangles of the pacts shown.
		ForeignAdvisor::draw(&mut harness.ui_cx(), foreign);
		let drawn = pixels(
			&mut harness.ui_cx(),
			SurfaceAt::Form(foreign),
			0,
			0,
			0x2d0,
			0x2c0,
		);
		let r = triple_record(harness)
			.add("lines", line_counts(harness, foreign))
			.hex("unticked", unticked)
			.hex("pixels", drawn);
		harness.check_in(
			"foreign_advisor_draw_triangle",
			"0x0052ed60",
			format!("{name}_lines"),
			r,
		);
		// A double click on the box (slot 0x98, which
		// Window::left_double_click_event reaches at 0x0060591c) tells
		// its choice's callback.
		dispatch::on_left_double_click(&mut harness.ui_cx(), check_box, 4, 4);
		let marked_now = marked(harness);
		let cursor_row = CheckBoxState::of(&harness.ui.windows, check_box).cursor_row;
		let r = Record::new()
			.add("marked", marked_now)
			.add("cursor_row", cursor_row);
		harness.check_in(
			"check_box_left_double_click",
			"0x0061f3f0",
			format!("{name}_double_click"),
			r,
		);
		dispatch::hide(&mut harness.ui_cx(), advisors);
	};
	run(harness, "saves/xerxes_espionage.SAV", "alliance", false);
	run(
		harness,
		"saves/celts_space_race.SAV",
		"celts_alliance",
		false,
	);
	// Embargoes whose places' triangles cross lines that count_crossing
	// (0x00534120) moves aside: places 0, 4 and 5, and 0, 3 and 6.
	run(harness, "saves/doomstacked_gog.SAV", "embargo", true);
	run(
		harness,
		"saves/trade_freeze.SAV",
		"trade_freeze_embargo",
		true,
	);
}

fn test_foreign_deals(harness: &mut Harness) {
	load(harness, "saves/celts_space_race.SAV");
	let advisors = open_advisors(harness, 3);
	let foreign = harness.ui.foreign_advisor.id;
	let bar = harness
		.ui
		.windows
		.part::<ForeignAdvisor>(foreign)
		.deals_bar
		.id;
	// The deals tab with each other leader chosen in turn, until one's
	// deals overflow the panel, whose drawing (0x0052fbd0) opens the bar.
	let tab = harness.ui.windows.part::<ForeignAdvisor>(foreign).tab_boxes[2];
	ForeignAdvisor::on_left(&mut harness.ui_cx(), foreign, mid_x(&tab), mid_y(&tab));
	let me = screen_player(harness);
	for k in 0..8 {
		if shown(&mut harness.ui_cx(), bar) {
			break;
		}
		let p = harness
			.ui
			.windows
			.part::<ForeignAdvisor>(foreign)
			.record
			.compared[k];
		if p == -1 || p == me {
			continue;
		}
		let leader = harness
			.ui
			.windows
			.part::<ForeignAdvisor>(foreign)
			.leader_boxes[k];
		ForeignAdvisor::on_left(
			&mut harness.ui_cx(),
			foreign,
			mid_x(&leader),
			mid_y(&leader),
		);
		ForeignAdvisor::draw(&mut harness.ui_cx(), foreign);
	}
	let bar_shown = shown(&mut harness.ui_cx(), bar);
	harness.require(bar_shown, "A partner's deals overflow the panel");
	let record = |h: &mut Harness| {
		let bar_shown = shown(&mut h.ui_cx(), bar);
		let f = h.ui.windows.part::<ForeignAdvisor>(foreign);
		let (mode, deals_of, scroll) = (f.record.mode, f.deals_of, f.deals_scroll);
		let b = h.ui.windows.part::<ScrollBar>(bar);
		Record::new()
			.add("mode", mode)
			.add("deals_of", deals_of)
			.add("bar_shown", bar_shown)
			.add("maximum", b.maximum)
			.add("position", b.position)
			.add("scroll", scroll)
	};
	// The bar's arrow tells its parent (slot 0xe4, window_scroll_tracked,
	// 0x005432a0), which passes it on to slot 0xe8.
	for (name, arrow) in [("arrow_down", 2), ("arrow_down_again", 2), ("arrow_up", 1)] {
		ScrollBar::arrow_click(&mut harness.ui_cx(), bar, arrow);
		let player_record = record(harness);
		harness.check(name, player_record);
	}
	dispatch::hide(&mut harness.ui_cx(), advisors);
}

fn test_espionage_screen(harness: &mut Harness) {
	load(harness, "saves/benchmark_civ3complete.SAV");
	let screen = harness.ui.espionage_window.id;
	// The screen set up and opened as EspionageWindow::open_on's reopen does
	// before its run loop (0x0052b170), on the civilization row with the
	// most cities, whose list overflows its thirteen rows.
	EspionageWindow::setup(&mut harness.ui_cx(), screen, -1);
	let civs = harness.ui.windows.part::<EspionageWindow>(screen).civ_count;
	let (mut row, mut most) = (0, -1);
	for k in 0..civs {
		EspionageWindow::setup(&mut harness.ui_cx(), screen, k);
		let count = harness
			.ui
			.windows
			.part::<EspionageWindow>(screen)
			.city_count;
		if count > most {
			most = count;
			row = k;
		}
	}
	EspionageWindow::setup(&mut harness.ui_cx(), screen, row);
	window_show(&mut harness.ui_cx(), screen, 0);
	let (left_bar, cities) = {
		let e = harness.ui.windows.part::<EspionageWindow>(screen);
		(e.bars[0].id, e.bars[1].id)
	};
	let cities_shown = shown(&mut harness.ui_cx(), cities);
	harness.require(
		most > 13 && cities_shown,
		"The chosen civilization's cities overflow the list",
	);
	let record = |h: &mut Harness| {
		let left_bar_shown = shown(&mut h.ui_cx(), left_bar);
		let position = h.ui.windows.part::<ScrollBar>(cities).position;
		let e = h.ui.windows.part::<EspionageWindow>(screen);
		Record::new()
			.add("civs", e.civ_count)
			.add("cities", e.city_count)
			.add("first_civ", e.first_shown[0])
			.add("first_city", e.first_shown[1])
			.add("bar", position)
			.add("left_bar_shown", left_bar_shown)
	};
	let wheel = |h: &mut Harness, name: &str, delta: i32, x: i32, y: i32| {
		EspionageWindow::on_wheel(&mut h.ui_cx(), screen, delta, x, y);
		let player_record = record(h);
		h.check_in(
			"espionage_screen_on_wheel",
			"0x0052b230",
			name,
			player_record,
		);
	};
	wheel(harness, "cities_down", -120, 0x300, 0x100);
	wheel(harness, "cities_down_again", -120, 0x300, 0x100);
	wheel(harness, "cities_up", 120, 0x300, 0x100);
	wheel(harness, "zero_delta", 0, 0x300, 0x100);
	wheel(harness, "civs_without_bar", -120, 0x100, 0x100);
	wheel(harness, "outside_lists", -120, 0x200, 0x300);
	// The bar's arrow tells its parent the new place (0x0060dff7).
	ScrollBar::arrow_click(&mut harness.ui_cx(), cities, 2);
	let player_record = record(harness);
	harness.check("arrow_down", player_record);
	for _ in 0..most {
		ScrollBar::arrow_click(&mut harness.ui_cx(), cities, 2);
	}
	let player_record = record(harness);
	harness.check("arrow_down_at_end", player_record);
	wheel(harness, "cities_down_at_end", -120, 0x300, 0x100);
	wheel(harness, "cities_up_from_end", 120, 0x300, 0x100);
	EspionageWindow::close_screen(&mut harness.ui_cx(), screen);
}

fn test_wonders_screen(harness: &mut Harness) {
	load(harness, "saves/benchmark_civ3complete.SAV");
	let screen = harness.ui.wonders_screen.id;
	// Set up and opened as WonderWindow::show (0x005d08a0) does before its
	// run loop. Its rows are known only by what it draws: the page's pixels
	// after each wheel's turn.
	WonderWindow::init(&mut harness.ui_cx(), screen);
	window_show(&mut harness.ui_cx(), screen, 0);
	let page = |h: &mut Harness| {
		let cx = &mut h.ui_cx();
		WonderWindow::on_redraw(cx, screen);
		pixels(cx, SurfaceAt::Form(screen), 0, 0, 0x400, 0x300)
	};
	let first = page(harness);
	let wheel = |h: &mut Harness, delta: i32| {
		WonderWindow::wheel(&mut h.ui_cx(), screen, delta, 0x200, 0x180);
		page(h)
	};
	let up_at_top = wheel(harness, 120);
	let down = wheel(harness, -120);
	let down_again = wheel(harness, -120);
	let up = wheel(harness, 120);
	let (mut last, mut steps) = (up, 0u32);
	while steps < 64 {
		let next = wheel(harness, -120);
		if next == last {
			break;
		}
		last = next;
		steps += 1;
	}
	let record = Record::new()
		.hex("first", first)
		.add("up_at_top", up_at_top == first)
		.hex("down", down)
		.hex("down_again", down_again)
		.add("up_is_down", up == down)
		.add("steps_to_end", steps)
		.hex("end", last);
	harness.check_in("wonders_screen_wheel", "0x005d1560", "pages", record);
	dispatch::hide(&mut harness.ui_cx(), screen);
}

fn test_script_buttons(harness: &mut Harness) {
	load(harness, "saves/benchmark_civ3complete.SAV");
	let popup = popup_form(&mut harness.ui_cx());
	let script = harness.ui.script_path.view().to_vec();
	// The debug key's popup of the unit to make (Console::debug_key,
	// script entry EDITORUNIT), whose #BUTTON lines (0x0061119f) give it
	// three buttons of its own.
	dispatch::start_popup(
		&mut harness.ui_cx(),
		popup,
		&script,
		b"EDITORUNIT",
		-1,
		None,
		BasePopup::CANCEL,
		None,
	);
	let choices = BasePopup::choices(&harness.ui_cx(), popup);
	Dialogs::add_choice(&mut harness.ui_cx(), choices, Some(b"Warrior"), 0);
	// The player cancels it.
	harness.queue_input("key ESCAPE");
	let result = BasePopup::exec(&mut harness.ui_cx(), popup, 0, None);
	let buttons = |h: &Harness| {
		let mut list = String::new();
		for button in h.ui.windows.part::<BasePopup>(popup).choice_buttons {
			match button {
				Some(b) => list += &h.ui.windows.part::<BaseButton>(b).id.to_string(),
				None => list += "-",
			}
			list += ",";
		}
		list
	};
	let made = buttons(harness);
	let popup_shown = shown(&mut harness.ui_cx(), popup);
	// Any later popup resets this one first, deleting its buttons through
	// their windows' slot 0 (0x0061012d).
	dispatch::start_popup(
		&mut harness.ui_cx(),
		popup,
		&script,
		b"EDITORBLDG",
		-1,
		None,
		BasePopup::CANCEL,
		None,
	);
	let labels = harness
		.ui
		.windows
		.part::<BasePopup>(popup)
		.script_button_labels
		.list
		.count;
	let record = Record::new()
		.add("result", result)
		.add("made", made)
		.add("popup_shown", popup_shown)
		.add("after_reset", buttons(harness))
		.add("labels", labels);
	harness.check_in(
		"button_delete",
		"0x00416060",
		"script_buttons_deleted_by_next_popup",
		record,
	);
	BasePopup::reset_popup(&mut harness.ui_cx(), popup);
}

fn test_button_drag(harness: &mut Harness) {
	load(harness, "saves/benchmark_civ3complete.SAV");
	let advisors = open_advisors(harness, 1);
	let trade = harness.ui.trade_advisor.id;
	let control = harness.ui.windows.part::<TradeAdvisor>(trade).close.id;
	let control_shown = shown(&mut harness.ui_cx(), control);
	harness.require(control_shown, "The trade advisor's close button is shown");
	// The pointer over the button with the left button held, as the event
	// sink leaves them (window_system's hovered window and press).
	let hovered = harness.ui.window_system.internal_capture;
	let pressed_before = harness.ui.window_system.internal_capture_which;
	harness.ui.window_system.internal_capture = Some(control);
	harness.ui.window_system.internal_capture_which = 1;
	BaseButton::press(&mut harness.ui_cx(), control);
	let record = |h: &mut Harness| {
		let form_shown = shown(&mut h.ui_cx(), advisors);
		let c = h.ui.windows.part::<BaseButton>(control);
		Record::new()
			.add("pressed", c.pressed)
			.add("hovered", c.hovered)
			.add(
				"holds_input",
				h.ui.window_system.mouse_capture == Some(control),
			)
			.add("form_shown", form_shown)
	};
	let player_record = record(harness);
	harness.check("pressed", player_record);
	// Moves while it holds the press (Button::on_mouse_move, 0x0060ab55): out
	// of the button lets go, back in presses again.
	for (name, x, y) in [
		("dragged_out", -6, -6),
		("still_out", -8, 4),
		("dragged_back", 3, 3),
		("moved_within", 4, 4),
	] {
		FlatButton::on_mouse_move(&mut harness.ui_cx(), control, x as u32, y as u32);
		let player_record = record(harness);
		harness.check(name, player_record);
	}
	// Without the press held, a move does nothing.
	harness.ui.window_system.internal_capture_which = 0;
	FlatButton::on_mouse_move(&mut harness.ui_cx(), control, -6i32 as u32, -6i32 as u32);
	let player_record = record(harness);
	harness.check("released_elsewhere", player_record);
	harness.ui.window_system.internal_capture = hovered;
	harness.ui.window_system.internal_capture_which = pressed_before;
	harness.ui.window_system.mouse_capture = None;
	dispatch::hide(&mut harness.ui_cx(), advisors);
}

fn strategic_count(h: &mut Harness, city: CityRef) -> i32 {
	(0..h.gs.scenario.resource_count)
		.filter(|&g| {
			City::has_resource(&mut h.gs, city, g) && scenario::resource(&h.gs, g).is_strategic()
		})
		.count() as i32
}

/// The City screen's resources button (CityManagementWindow::button, 0x0041b6c0): a
/// picture per strategic resource, ten rows a column, which makes the
/// choices a grid (`civ3_ui::popup::popup`'s kind 8), shown and run with
/// `steps` until the player leaves it, made anew as each press of the
/// button does.
fn run_grid(h: &mut Harness, popup: WindowId, city: CityRef, me: i32, steps: &str) -> Record {
	let mut cx = h.ui_cx();
	let cx = &mut cx;
	BasePopup::clear_choices(cx, popup, 0, 0);
	BasePopup::set_position(cx, popup, POPUP_KEEP, 0x28);
	let form = cx.ui.city_management.id;
	let title = cx
		.ui
		.windows
		.part::<CityManagementWindow>(form)
		.section_labels[CityManagementWindow::RESOURCES_LABEL]
		.clone();
	BasePopup::set_title(cx, popup, title.as_deref());
	let choices = BasePopup::choices(cx, popup);
	cx.ui
		.windows
		.part_mut::<ListBoxBase>(choices)
		.most_column_rows = 10;
	// The map renderer keeps its icons by value, and the popup's pictures
	// are sprites of the engine's arena: each icon shows through a copy
	// there, as the city screen's button shows it.
	let mut copies = Vec::new();
	for g in (0..cx.gs.scenario.resource_count).rev() {
		let good = scenario::resource(cx.gs, g);
		let (strategic, icon) = (good.is_strategic(), good.icon);
		if !City::has_resource(cx.gs, city, g) || !strategic {
			continue;
		}
		let spare = cx.gs.players[me as usize]
			.spare_resources
			.as_ref()
			.expect("a player's spare resources")[g as usize];
		let mut caption = scenario::resource(cx.gs, g).name.view().to_vec();
		caption.extend_from_slice(format!(": {}", i32::from(spare) + 1).as_bytes());
		caption.push(0);
		let sprite = civ3_ui::map::map_renderer::good_icon(cx.gs, icon, false)
			.map(|s| s.clone())
			.map(|s| cx.es.sprites.insert(s));
		copies.extend(sprite);
		let pictures = SpriteBoxState::of(&cx.ui.windows, choices)
			.pictures
			.list
			.count;
		cx.ui.windows.part_mut::<BasePopup>(popup).inline_picture =
			if pictures != 0 { None } else { sprite };
		civ3_ui::controls::choice_grid::popup_picture_set(cx, choices, sprite, Some(&caption), g);
	}
	queue_steps(steps);
	let result = BasePopup::exec(cx, popup, 0, None);
	for copy in copies {
		BasePopup::drop_picture(cx, popup, copy);
		cx.es.sprites.remove(copy);
	}
	let grid = SpriteBoxState::of(&cx.ui.windows, choices);
	let mut boxes = String::new();
	if let Some(entries) = &grid.regions.entries {
		for e in entries.iter().take(grid.regions.count.max(0) as usize) {
			let b = &e.rect;
			boxes += &format!("{}@{},{},{},{};", e.id, b.left, b.top, b.right, b.bottom);
		}
	}
	let (pictures, cell, caption_width, line_height) = (
		grid.pictures.list.count,
		format!("{}x{}", grid.cell_width, grid.cell_height),
		grid.caption_width,
		grid.line_height,
	);
	let selected = cx.ui.windows.part::<ListBoxBase>(choices).selected;
	let popup_shown = shown(cx, popup);
	Record::new()
		.add("result", result)
		.add("pictures", pictures)
		.add("selected", selected)
		.add("cell", cell)
		.add("caption_width", caption_width)
		.add("line_height", line_height)
		.add("regions", boxes)
		.add("shown", popup_shown)
}

fn test_resource_grid(harness: &mut Harness) {
	load(harness, "saves/benchmark_civ3complete.SAV");
	let me = screen_player(harness);
	// The city of Persia's with the most strategic resources.
	let mut city = None;
	let mut most = 0;
	for id in 0..=harness.gs.city_list.last {
		let Some(at) = find_city(&harness.gs, id) else {
			continue;
		};
		if u32::from(harness.gs.cities[at].owner) != me as u32 {
			continue;
		}
		let n = strategic_count(harness, at);
		if n > most {
			most = n;
			city = Some(at);
		}
	}
	harness.require(
		most >= 2,
		"A city of Persia's has two strategic resources or more",
	);
	let city = city.unwrap();
	let popup = popup_form(&mut harness.ui_cx());
	let choices = BasePopup::choices(&harness.ui_cx(), popup);
	// Left as it opened: its layout (choice_grid_attach, 0x00614a58), its
	// paint (popup slot 0x58) and its focus as the window opens (slot 0xf0,
	// 0x006050ed).
	let opened = run_grid(harness, popup, city, me, "key RETURN");
	let (pictures, regions, caption_width) = {
		let grid = SpriteBoxState::of(&harness.ui.windows, choices);
		(
			grid.pictures.list.count,
			grid.regions.count,
			grid.caption_width,
		)
	};
	harness.require(
		pictures == most && regions == most,
		"The grid shows the city's resources",
	);
	harness.check_in(
		"choice_grid_layout",
		"0x00614e20",
		"city_resources",
		opened.clone(),
	);
	let painted = pixels(
		&mut harness.ui_cx(),
		SurfaceAt::Form(choices),
		0,
		0,
		0x30 + caption_width,
		0x118,
	);
	harness.check_in(
		"choice_grid_paint",
		"0x006157c0",
		"city_resources",
		opened.clone().hex("pixels", painted),
	);
	harness.check_in(
		"choice_grid_refresh",
		"0x00615a80",
		"focused_as_opened",
		opened,
	);
	// The second picture's middle on the screen, from the grid's window.
	let second = SpriteBoxState::of(&harness.ui.windows, choices)
		.regions
		.entries
		.as_ref()
		.expect("the grid's regions")[1]
		.rect;
	let (mut sx, mut sy) = (mid_x(&second), mid_y(&second));
	Window::to_screen(&mut harness.ui_cx(), choices, &mut sx, &mut sy);
	let at = format!("{sx} {sy}");
	harness.check("second_picture_on_screen", Record::new().add("at", &at));
	// A left click: down (slot 0x78), up (0x74, which chooses the picture
	// under it) and released (0x7c).
	let r = run_grid(harness, popup, city, me, &format!("click {at}; key RETURN"));
	harness.check_in(
		"choice_grid_select_at",
		"0x00615560",
		"click_second_picture",
		r,
	);
	// A right click: down (0x84), up (0x80) and released (0x88), which
	// choose nothing. It follows a left click, so it makes no double click
	// (the platform's on_button pairs presses of one button).
	let r = run_grid(
		harness,
		popup,
		city,
		me,
		&format!("click {at} right; key RETURN"),
	);
	harness.check_in(
		"choice_grid_right_up",
		"0x00615680",
		"right_click_second_picture",
		r,
	);
	// Off the pictures nothing is chosen; the first click follows a right
	// one, the second is elsewhere, so neither is a double click.
	let r = run_grid(
		harness,
		popup,
		city,
		me,
		&format!("click {at}; click {} {sy}; key RETURN", sx + 0x200),
	);
	harness.check_in(
		"choice_grid_select_at",
		"0x00615560",
		"click_between_pictures",
		r,
	);
	// The arrow keys move the choice (0x0061958f).
	for (name, steps) in [
		("down_down_up", "key DOWN; key DOWN; key UP; key RETURN"),
		("up_at_first", "key UP; key RETURN"),
		(
			"sideways_in_one_column",
			"key DOWN; key DOWN; key RIGHT; key LEFT; key RETURN",
		),
		(
			"down_past_last",
			"key DOWN; key DOWN; key DOWN; key DOWN; key DOWN; key DOWN; key RETURN",
		),
	] {
		let r = run_grid(harness, popup, city, me, steps);
		harness.check_in("choice_grid_key", "0x00615890", name, r);
	}
	BasePopup::reset_popup(&mut harness.ui_cx(), popup);
}

fn test_spaceship_screen(harness: &mut Harness) {
	load(harness, "saves/celts_space_race.SAV");
	let screen = harness.ui.spaceship_screen.id;
	// Loaded, filled and opened as SpaceShipView::update (0x005a3910) does
	// before its own loop.
	{
		let cx = &mut harness.ui_cx();
		SpaceShipView::init(cx, screen);
		SpaceShipView::fill(cx, screen);
		SpaceShipView::refresh_mouse_buffer(cx, screen);
		window_show(cx, screen, 0);
	}
	let screen_shown = shown(&mut harness.ui_cx(), screen);
	harness.require(screen_shown, "The spaceship screen is shown");
	// A right-click away from the hot spots: the hot spot's map holds 0xff
	// there, past the buildings, so no page opens (0x005a5300).
	let pedia = harness.ui.civilopedia.id;
	let entry = harness.ui.windows.part::<Civilopedia>(pedia).current;
	SpaceShipView::right_click(&mut harness.ui_cx(), screen, 2, 2);
	let current = harness.ui.windows.part::<Civilopedia>(pedia).current;
	let r = Record::new()
		.add("pedia_shown", shown(&mut harness.ui_cx(), pedia))
		.add("pedia_entry_kept", current == entry)
		.add("screen_shown", shown(&mut harness.ui_cx(), screen));
	harness.check("away_from_spots", r);
	SpaceShipView::close_screen(&mut harness.ui_cx(), screen);
}

/// The domestic advisor's sliders before the screen player's first city
/// (its left release, 0x0051f7b0, and its drag): a click on luxury's track
/// at 60% moves nothing, nor does a drag from science's handle, whose box
/// stays where sliders were last drawn (an earlier game's, which these
/// stand for) and along its track to 20%, as the sliders' arrows refuse
/// then too. Once the capital stands, the same click moves luxury.
fn test_domestic_sliders(harness: &mut Harness) {
	load(harness, "saves/persia_before_first_city.SAV");
	let me = screen_player(harness);
	harness.require(
		harness.gs.players[me as usize].city_count == 0,
		"Persia has no city yet",
	);
	open_advisors(harness, 0);
	let domestic = harness.ui.domestic_advisor.id;
	let rates = |h: &Harness| {
		let leader = &h.gs.players[me as usize];
		Record::new()
			.add("tax", leader.tax_rate)
			.add("science", leader.science_rate)
			.add("luxury", leader.luxury_rate)
	};
	// The middle of a rate's place on a track, of `pixels` a tenth.
	let at = |rate: i32, pixels: i32| 0x23b + rate * pixels + pixels / 2;
	let (science_track, luxury_track) = {
		let d = harness.ui.windows.part::<DomesticAdvisor>(domestic);
		(d.science_track, d.luxury_track)
	};
	let click = |h: &mut Harness| {
		DomesticAdvisor::left_up(&mut h.ui_cx(), domestic, at(6, 16), mid_y(&luxury_track));
	};
	click(harness);
	harness.check("track_without_a_city", rates(harness));

	DomesticAdvisor::draw_sliders(&mut harness.ui_cx(), domestic);
	let handle = harness
		.ui
		.windows
		.part::<DomesticAdvisor>(domestic)
		.science_box;
	let cx = &mut harness.ui_cx();
	DomesticAdvisor::press(cx, domestic, mid_x(&handle), mid_y(&handle));
	let dragging = harness
		.ui
		.windows
		.part::<DomesticAdvisor>(domestic)
		.dragging[0];
	harness.require(dragging != 0, "the press takes science's handle");
	let (x, y) = (at(2, 17), mid_y(&science_track));
	DomesticAdvisor::on_mouse_move(&mut harness.ui_cx(), domestic, x as u32, y as u32);
	DomesticAdvisor::release_drag(&mut harness.ui_cx(), domestic);
	harness.check("drag_without_a_city", rates(harness));

	let settler = (0..=harness.gs.unit_list.last)
		.filter_map(|id| find_unit(&harness.gs, id))
		.find(|&u| {
			let unit = &harness.gs.units[u];
			unit.owner == me
				&& scenario::unit_type(&harness.gs, unit.r#type).name.view() == b"Settler"
		})
		.expect("Persia's settler");
	let capital = Unit::found_city(&mut harness.cx(), settler, b"", -1);
	harness.require(capital.is_some(), "the settler founds the capital");
	DomesticAdvisor::list_cities(&mut harness.ui_cx(), domestic);
	click(harness);
	harness.check("track_with_a_city", rates(harness));
}

pub const TESTS: &[TestEntry] = &[
	rule_test!(
		"ui_screens",
		"domestic_advisor_left_up",
		"0x0051f7b0",
		test_domestic_sliders
	),
	rule_test!(
		"ui_screens",
		"culture_advisor_select_city",
		"0x004fb2f0",
		test_culture_advisor
	),
	rule_test!(
		"ui_screens",
		"trade_draw_city_goods",
		"0x005ad320",
		test_trade_advisor
	),
	rule_test!(
		"ui_screens",
		"military_advisor_wheel",
		"0x00575fa0",
		test_military_advisor
	),
	rule_test!(
		"ui_screens",
		"tech_queue_remove_cell",
		"0x005aa060",
		test_tech_goals
	),
	rule_test!(
		"ui_screens",
		"foreign_advisor_count_crossing",
		"0x00534120",
		test_foreign_advisor
	),
	rule_test!(
		"ui_screens",
		"foreign_advisor_scrolled",
		"0x00535aa0",
		test_foreign_deals
	),
	rule_test!(
		"ui_screens",
		"espionage_screen_scrolled",
		"0x0052b210",
		test_espionage_screen
	),
	rule_test!(
		"ui_screens",
		"wonders_screen_wheel",
		"0x005d1560",
		test_wonders_screen
	),
	rule_test!(
		"ui_screens",
		"button_delete",
		"0x00416060",
		test_script_buttons
	),
	rule_test!("ui_screens", "button_drag", "0x0060b630", test_button_drag),
	rule_test!(
		"ui_screens",
		"choice_grid_draw_item",
		"0x00615150",
		test_resource_grid
	),
	rule_test!(
		"ui_screens",
		"spaceship_screen_right_click",
		"0x005a5300",
		test_spaceship_screen
	),
];
