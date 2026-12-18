//! The game's state as text, for an agent's queries (`civ3_window::Query`,
//! which the MCP server asks). A query reads the states through shared
//! references only, so it changes nothing. It looks the scenario's records
//! and the windows up by `get`, and asks the rules about live units and
//! cities only, as the game's own drawing does wherever the pump runs, the
//! middle of an AI's turn included. Its answer shows the whole map and every
//! player, as a debugger would, whatever the player at the screen has seen.

use std::collections::BTreeMap;
use std::fmt::Write;

use civ3_base::FixedString;
use civ3_engine::regions::WindowId;
use civ3_engine::state::EngineState;
use civ3_engine::ui::name_list::NameList;
use civ3_game::city::CityRef;
use civ3_game::map::{Civ3World, Tile};
use civ3_game::player::player::in_game;
use civ3_game::state::{GameState, find_city, find_unit};
use civ3_game::unit::{Unit, UnitRef};
use civ3_window::{Area, Query};

use crate::advisor_culture::CultureAdvisor;
use crate::advisor_demographics::Demographics;
use crate::advisor_domestic::DomesticAdvisor;
use crate::advisor_espionage::EspionageWindow;
use crate::advisor_foreign::ForeignAdvisor;
use crate::advisor_military::MilitaryAdvisor;
use crate::advisor_trade::TradeAdvisor;
use crate::advisor_tree::TechChooser;
use crate::advisor_wonders::WonderWindow;
use crate::advisors_form::AdvisorWindow;
use crate::aerial_view::CityView;
use crate::city_form::CityManagementWindow;
use crate::civilopedia::Civilopedia;
use crate::classes::{Class, ClassId};
use crate::context_menu::{MenuItem, PullDown};
use crate::controls::BaseButton;
use crate::controls::FlatButton;
use crate::engine::form::Window;
use crate::era_splash::EraSplash;
use crate::file_window::AlphaSave;
use crate::front_end::WorldSetup;
use crate::gamespy_connecting::GameSpyWindow;
use crate::hall_of_fame_screen::CampaignRecordWindow;
use crate::list_box::{ListBox, ListBoxBase};
use crate::main_screen::Console;
use crate::mp_filters::FiltersWindow;
use crate::mp_joining::ConnectionWindow;
use crate::mp_lobby::NetLobbyWindow;
use crate::mp_setup_screen::NetSetupWindow;
use crate::mp_waiting::LinkLossWindow;
use crate::palace_view::PalaceView;
use crate::player_setup::PlayerSetup;
use crate::popup::{BasePopup, Dialogs};
use crate::preferences_screen::PreferencesWindow;
use crate::replay_screen::ReplayScreen;
use crate::scenario_list::ScenarioScreen;
use crate::screen_statics::TileStatsWindow;
use crate::screens::remaster_settings::RemasterSettingsDialog;
use crate::state::InterfaceState;
use crate::text_field::EditBox;
use crate::victory_status::HistographView;
use crate::windows::Embedded;
use crate::windows::Part;
use crate::wonder_splash::WonderSplash;

/// The answer to `query`, or why there is none.
pub fn answer(
	gs: &GameState,
	es: &EngineState,
	ui: &InterfaceState,
	query: &Query,
) -> Result<String, String> {
	match *query {
		Query::Overview => Ok(overview(gs, es, ui)),
		_ if !running(gs) => Err(String::from(
			"no game is running: start or load one from the main menu",
		)),
		Query::Units { player, area } => Ok(units(gs, player, area)),
		Query::Cities { player } => Ok(cities(gs, player)),
		Query::Tiles(area) => Ok(tiles(gs, ui, area)),
	}
}

/// Whether a game is running with its map: not the front end's screens.
fn running(gs: &GameState) -> bool {
	gs.no_game_running == 0 && gs.scenario.map.tile_count != 0
}

fn text(bytes: &[u8]) -> String {
	civ3_io::cp1252::to_utf8(civ3_base::text::until_nul(bytes))
}

fn fixed<const N: usize>(name: &FixedString<N>) -> String {
	text(name.view())
}

/// Record `i`'s name, or its number where the table has none.
fn named<T>(table: &Option<Vec<T>>, i: i32, name: impl Fn(&T) -> String) -> String {
	match table
		.as_deref()
		.and_then(|records| records.get(usize::try_from(i).ok()?))
	{
		Some(record) => name(record),
		None => format!("#{i}"),
	}
}

fn unit_type_name(gs: &GameState, i: i32) -> String {
	named(&gs.scenario.unit_types, i, |t| fixed(&t.name))
}

fn building_name(gs: &GameState, i: i32) -> String {
	named(&gs.scenario.buildings, i, |b| fixed(&b.name))
}

/// A player's people and leader: their own names where set, else their
/// civilization's.
fn people(gs: &GameState, player: usize) -> (String, String) {
	let leader = &gs.players[player];
	let civilization = gs
		.scenario
		.civilizations
		.as_deref()
		.and_then(|civs| civs.get(usize::try_from(leader.race).ok()?));
	let pick = |own: String, theirs: Option<String>| {
		if own.is_empty() {
			theirs.unwrap_or_default()
		} else {
			own
		}
	};
	(
		pick(
			fixed(&leader.custom_noun),
			civilization.map(|c| fixed(&c.noun)),
		),
		pick(
			fixed(&leader.custom_leader_name),
			civilization.map(|c| fixed(&c.leader_name)),
		),
	)
}

fn year(year: i32) -> String {
	if year < 0 {
		format!("{} BC", year.unsigned_abs())
	} else {
		format!("{year} AD")
	}
}

/// Move points as moves: whole moves and thirds (or the rules' fraction).
fn moves(points: i32, rate: i32) -> String {
	if rate <= 1 {
		return points.to_string();
	}
	let (whole, part) = (points / rate, points % rate);
	match (whole, part) {
		(_, 0) => whole.to_string(),
		(0, _) => format!("{part}/{rate}"),
		_ => format!("{whole} {part}/{rate}"),
	}
}

/// The live units, by id: those in the game's list, not those waiting for
/// their deletion.
fn live_units(gs: &GameState) -> impl Iterator<Item = (UnitRef, &Unit)> {
	(0..=gs.unit_list.last).filter_map(|id| {
		let unit = find_unit(gs, id)?;
		Some((unit, gs.units.get(unit)?))
	})
}

fn live_cities(gs: &GameState) -> impl Iterator<Item = (CityRef, &civ3_game::city::City)> {
	(0..=gs.city_list.last).filter_map(|id| {
		let city = find_city(gs, id)?;
		Some((city, gs.cities.get(city)?))
	})
}

/// Sentries share the fortify order. The status flags determine what wakes them.
fn orders(gs: &GameState, unit: &Unit) -> String {
	match unit.orders {
		Unit::NO_ORDERS => String::from("no orders"),
		Unit::FORTIFIED if unit.status & Unit::SENTRY_ENEMY_ONLY != 0 => {
			String::from("sentry (enemy only)")
		}
		Unit::FORTIFIED if unit.status & Unit::SENTRY_ANY != 0 => String::from("sentry"),
		Unit::FORTIFIED => String::from("fortified"),
		Unit::FIRST_JOB..=Unit::LAST_JOB => format!(
			"working: {}",
			named(
				&gs.scenario.worker_jobs,
				unit.orders - Unit::FIRST_JOB,
				|j| fixed(&j.name)
			)
		),
		Unit::AIR_SUPERIORITY => String::from("air superiority"),
		Unit::GO_TO => format!("going to {},{}", unit.goto_x, unit.goto_y),
		Unit::ROAD_TO => String::from("building a road to its goal"),
		Unit::RAILROAD_TO => String::from("building a railroad to its goal"),
		Unit::COLONY => String::from("building a colony"),
		Unit::IRRIGATE => String::from("irrigating to its goal"),
		Unit::BUILD_TRADE_NETWORK => String::from("connecting trade routes"),
		Unit::CLEAR_FOREST => String::from("clearing forests"),
		Unit::CLEAR_JUNGLE => String::from("clearing wetlands"),
		Unit::CLEAR_POLLUTION => String::from("clearing pollution"),
		Unit::IMPROVE_CITY => String::from("improving city tiles"),
		Unit::EXPLORE => String::from("exploring"),
		Unit::HEAL => String::from("healing"),
		Unit::FIND_SAFETY | Unit::GO_TO_NEAREST_CITY => String::from("fleeing"),
		Unit::PILLAGE_GOODS => String::from("raiding"),
		Unit::AUTO_BOMBARD => String::from("bombarding"),
		Unit::AUTO_AIR_BOMBARD => String::from("air bombarding"),
		Unit::AUTO_PRECISION_STRIKE => String::from("precision striking"),
		Unit::EXHAUSTED => String::from("no moves left"),
		_ => format!("order {}", unit.orders),
	}
}

fn overview(gs: &GameState, es: &EngineState, ui: &InterfaceState) -> String {
	let mut out = String::new();
	if running(gs) {
		let map = &gs.scenario.map;
		let wraps = match (
			map.wrap_flags & Civ3World::WRAPS_X != 0,
			map.wrap_flags & Civ3World::WRAPS_Y != 0,
		) {
			(true, true) => ", wrapping both ways",
			(true, false) => ", wrapping east-west",
			(false, true) => ", wrapping north-south",
			(false, false) => "",
		};
		let _ = writeln!(
			out,
			"game: turn {}, {}, difficulty {}, map {}x{}{wraps}",
			gs.game.turn,
			year(civ3_game::dates::current_date(gs).year),
			named(&gs.scenario.difficulties, gs.game.difficulty, |d| fixed(
				&d.name
			)),
			map.width,
			map.height,
		);
		screen_player(gs, ui, &mut out);
		for player in 0..32 {
			if in_game(gs, player as i32) {
				player_line(gs, player, &mut out);
			}
		}
		map_messages(ui, &mut out);
	} else if ui.main_menu_shown != 0 {
		out.push_str(
			"game: none running; the main menu shows (a click highlights an item and a click on the \
			 highlighted one picks it; Up and Down move the highlight, Return picks it):\n",
		);
		for (i, item) in crate::screens::main_menu::shown_items(gs, es, ui)
			.iter()
			.enumerate()
		{
			let mark = if item.highlighted {
				" (highlighted)"
			} else {
				""
			};
			let _ = writeln!(
				out,
				"  {}. {} at {},{}{mark}",
				i + 1,
				text(&item.label),
				item.x,
				item.y
			);
		}
	} else {
		out.push_str("game: none running (the screens before a game)\n");
	}
	windows(es, ui, &mut out);
	out
}

fn screen_player(gs: &GameState, ui: &InterfaceState, out: &mut String) {
	let Some(screen) = main_screen(ui) else {
		return;
	};
	let _ = write!(out, "screen player: {}", screen.screen_player);
	match screen
		.current_unit_holder
		.current_unit
		.and_then(|unit| gs.units.get(unit))
	{
		Some(unit) => {
			let _ = writeln!(
				out,
				", selected unit {} ({} at {},{})",
				unit.id,
				unit_type_name(gs, unit.r#type),
				unit.x,
				unit.y
			);
		}
		None => out.push_str(", no unit selected\n"),
	}
}

fn player_line(gs: &GameState, player: usize, out: &mut String) {
	let player_data = &gs.players[player];
	let (people, leader) = people(gs, player);
	let leader = if leader.is_empty() {
		String::new()
	} else {
		format!(" ({leader})")
	};
	let human = gs.game.human_players & (1u32 << (player_data.id as u32 & 31)) != 0;
	let research = if player_data.research < 0 {
		String::from("nothing")
	} else {
		named(&gs.scenario.techs, player_data.research, |t| fixed(&t.name))
	};
	let _ = write!(
		out,
		"player {player}: {people}{leader}, {}; gold {}, {}, taxes {}% science {}% luxury {}%, researching {research}, {}, {} cities, {} units",
		if human { "human" } else { "AI" },
		player_data.gold_key.wrapping_add(player_data.gold_rest),
		named(&gs.scenario.governments, player_data.government, |g| fixed(
			&g.name
		)),
		player_data.tax_rate.wrapping_mul(10),
		player_data.science_rate.wrapping_mul(10),
		player_data.luxury_rate.wrapping_mul(10),
		named(&gs.scenario.eras, player_data.era, |e| fixed(&e.name)),
		player_data.city_count,
		player_data.unit_count,
	);
	let wars: Vec<String> = (0..32)
		.filter(|&other| {
			other != player && player_data.at_war[other] != 0 && in_game(gs, other as i32)
		})
		.map(|other| other.to_string())
		.collect();
	if !wars.is_empty() {
		let _ = write!(out, "; at war with {}", wars.join(", "));
	}
	out.push('\n');
}

fn main_screen(ui: &InterfaceState) -> Option<&Console> {
	ui.windows
		.get(ui.console.id)
		.and_then(|object| Console::of(&object.class))
}

/// The messages the map shows above their tiles (a city's growth, a
/// unit's promotion and the like).
fn map_messages(ui: &InterfaceState, out: &mut String) {
	let Some(screen) = main_screen(ui) else {
		return;
	};
	for message in screen.console_messages.iter().filter(|m| m.shown != 0) {
		let _ = writeln!(
			out,
			"map message at tile {},{}: {}",
			message.x,
			message.y,
			fixed(&message.text)
		);
	}
}

/// The windows shown, front first (the drawing order's), each followed by
/// its controls: its buttons that have a label, with the point to click,
/// its lists' rows and its text fields' text.
fn windows(es: &EngineState, ui: &InterfaceState, out: &mut String) {
	out.push_str("windows shown, front first (client areas: screen left,top width x height):\n");
	let count = usize::try_from(ui.num_windows)
		.unwrap_or(0)
		.min(ui.z_order.len());
	let order: Vec<WindowId> = ui.z_order[..count].iter().flatten().copied().collect();
	for &id in &order {
		if !window_line(es, ui, id, out) {
			continue;
		}
		for &control in &order {
			if owner(ui, control) == Some(id) {
				control_line(es, ui, control, out);
			}
		}
	}
}

/// The window a control is shown in: its nearest parent that is not a
/// control. None for a window that is not a control.
fn owner(ui: &InterfaceState, id: WindowId) -> Option<WindowId> {
	let mut at = ui.windows.get(id)?;
	if !control(at.class.id()) {
		return None;
	}
	loop {
		let parent = at.window.parent?;
		at = ui.windows.get(parent)?;
		if !control(at.class.id()) {
			return Some(parent);
		}
	}
}

/// A control's line: a labelled button and its centre, a list's rows, or a
/// text field's text. A popup's choices are its own lines'.
fn control_line(es: &EngineState, ui: &InterfaceState, id: WindowId, out: &mut String) {
	let Some(object) = ui.windows.get(id) else {
		return;
	};
	let window = &object.window;
	if window.style & Window::OPEN_STYLE == 0 || object.class.id() == ClassId::Dialogs {
		return;
	}
	let (x, y) = origin(ui, id);
	let (width, height) = (
		window.area_right.wrapping_sub(window.area_left),
		window.area_bottom.wrapping_sub(window.area_top),
	);
	let centre = (x.wrapping_add(width / 2), y.wrapping_add(height / 2));
	if let Some(control) = BaseButton::of(&object.class) {
		let label = |field: &Option<Vec<u8>>| {
			field
				.as_deref()
				.map(|bytes| plain(&text(bytes)))
				.filter(|l| !l.is_empty())
		};
		let (x, y) = centre;
		match (label(&control.text), label(&control.tooltip)) {
			(Some(label), _) => {
				let _ = writeln!(out, "    button {label:?} at {x},{y}");
			}
			(None, Some(tip)) => {
				let _ = writeln!(out, "    button with the tip {tip:?} at {x},{y}");
			}
			(None, None) => {
				if let Some(name) = button_name(ui, id) {
					let _ = writeln!(out, "    button {name:?} (a picture) at {x},{y}");
				}
			}
		}
		return;
	}
	if let Some(field) = EditBox::of(&object.class) {
		let typed = field.text.as_deref().map(text).unwrap_or_default();
		let _ = writeln!(
			out,
			"    text field at {},{}: {typed:?}",
			centre.0, centre.1
		);
		return;
	}
	let Some(part) = ListBoxBase::of(&object.class) else {
		return;
	};
	let rows = rows(es, &part.rows);
	if rows.is_empty() {
		return;
	}
	let _ = writeln!(out, "    list at {x},{y} {width}x{height}:");
	let list = ListBox::of(&object.class).filter(|_| part.columns == 1);
	let selected = usize::try_from(part.selected).ok();
	// A list of one column shows its rows from `top`, each as many lines
	// high as its tag (`row_at`'s walk).
	let mut below = part.top_margin;
	for (i, (row, lines)) in rows.iter().enumerate() {
		let _ = write!(out, "      {}. {}", i + 1, row_text(row));
		if selected == Some(i) {
			out.push_str(" (selected)");
		}
		if let Some(list) = list
			&& i32::try_from(i).is_ok_and(|i| i >= list.top)
		{
			let tall = part.gap.wrapping_add(part.row_height).wrapping_mul(*lines);
			let middle = below.wrapping_add(tall / 2);
			if middle < height {
				let _ = write!(out, " at {},{}", centre.0, y.wrapping_add(middle));
			}
			below = below.wrapping_add(tall);
		}
		out.push('\n');
	}
}

fn control(class: ClassId) -> bool {
	use ClassId::*;
	matches!(
		class,
		FlatButton
			| CheckBox
			| SpriteBox
			| CityWindowListBox
			| ProductionButton
			| CommandButton
			| BaseButton
			| ComboBoxListBox
			| ImprovementList
			| ListBox
			| ComboBoxTopBar
			| Dialogs
			| ProductionList
			| RadioButton
			| ScrollBar
			| ClickOnlyListBox
			| EditBox
			| EditGroup
	)
}

/// Where the window's client area starts on the screen, as
/// `Window::to_screen` finds it: its place in its parent's client area, and
/// its parent's place where it is drawn in its parent (flag 0x20).
fn origin(ui: &InterfaceState, id: WindowId) -> (i32, i32) {
	let (mut x, mut y) = (0i32, 0i32);
	let mut at = Some(id);
	while let Some(window) = at
		.and_then(|id| ui.windows.get(id))
		.map(|object| &object.window)
	{
		x = x.wrapping_add(window.left.wrapping_add(window.area_left));
		y = y.wrapping_add(window.top.wrapping_add(window.area_top));
		at = None;
		if window.flags & 0x20 != 0
			&& let Some(parent) = window.parent
		{
			if window.flags & 0x8000 != 0
				&& let Some(object) = ui.windows.get(parent)
			{
				x = x.wrapping_sub(object.window.area_left);
				y = y.wrapping_sub(object.window.area_top);
			}
			at = Some(parent);
		}
	}
	(x, y)
}

/// A window's line, with a popup's text and choices and a menu's items;
/// whether it has one (a control has none).
fn window_line(es: &EngineState, ui: &InterfaceState, id: WindowId, out: &mut String) -> bool {
	let Some(object) = ui.windows.get(id) else {
		return false;
	};
	let window = &object.window;
	if window.style & Window::OPEN_STYLE == 0 || control(object.class.id()) {
		return false;
	}
	let (x, y) = origin(ui, id);
	let _ = write!(
		out,
		"  {:?} {x},{y} {}x{}",
		object.class.id(),
		window.area_right.wrapping_sub(window.area_left),
		window.area_bottom.wrapping_sub(window.area_top)
	);
	if ui.window_system.modal_window == Some(id) {
		out.push_str(", modal");
	}
	let title = window.title.as_deref().map(text).filter(|t| !t.is_empty());
	if let Some(title) = &title {
		let _ = write!(out, ", title {title:?}");
	}
	if let Some(menu) = PullDown::of(&object.class) {
		out.push('\n');
		menu_items(menu, out);
		return true;
	}
	let Some(popup) = BasePopup::of(&object.class) else {
		out.push('\n');
		return true;
	};
	let heading = popup.title.as_deref().map(text);
	if let Some(heading) = heading.filter(|h| !h.is_empty() && Some(h) != title.as_ref()) {
		let _ = write!(out, ", heading {heading:?}");
	}
	if let Some(key) = popup.script_key.as_deref().map(text) {
		let _ = write!(out, ", popup {key}");
		if let Some(path) = popup.script_path.as_deref().map(text) {
			let _ = write!(out, " of {path}");
		}
	}
	out.push('\n');
	for (line, _) in rows(es, &popup.texts) {
		let _ = writeln!(out, "    {line}");
	}
	choices(es, ui, popup.choices_id(), out);
	true
}

/// A menu's items, numbered from 1 without its separators, with their
/// shortcuts, the chosen one marked.
fn menu_items(menu: &PullDown, out: &mut String) {
	out.push_str("    items (Up and Down move the selection, Return picks it):\n");
	let count = usize::try_from(menu.count).unwrap_or(0);
	let mut number = 0;
	for (k, item) in menu.items.iter().take(count).enumerate() {
		if item.flags & MenuItem::USED == 0 || item.flags & MenuItem::SEPARATOR != 0 {
			continue;
		}
		number += 1;
		let label = item.text.as_deref().map(text).unwrap_or_default();
		let _ = write!(out, "      {number}. {}", plain(&label.replace('&', "")));
		if let Some(shortcut) = item.after_bar.as_deref().map(text) {
			let _ = write!(out, " [{shortcut}]");
		}
		if usize::try_from(menu.chosen).ok() == Some(k) {
			out.push_str(" (selected)");
		}
		out.push('\n');
	}
}

/// A name list's lines in order with their tags (a list's row's height in
/// lines), read from its first node rather than by its cursor, which the
/// game's own walks move.
fn rows(es: &EngineState, list: &NameList) -> Vec<(String, i32)> {
	let mut lines = Vec::new();
	let mut at = list.list.first;
	for _ in 0..list.list.count.max(0) {
		let Some(node) = at.and_then(|node| es.name_nodes.get(node)) else {
			break;
		};
		if let Some(item) = node.item.and_then(|item| es.name_items.get(item))
			&& let Some(name) = item.name.as_deref()
		{
			lines.push((text(name), item.tag as i32));
		}
		at = node.next;
	}
	lines
}

/// A label or tip without the game's text markup: `^` breaks a line, and a
/// doubled bracket stands for one.
fn plain(label: &str) -> String {
	label
		.replace('^', " ")
		.replace("[[", "[")
		.replace("]]", "]")
}

/// A list's row as text: a `|` starts the part the list draws at the
/// right (a production's turns).
fn row_text(row: &str) -> String {
	plain(row).replace('|', ", ")
}

/// The name of a button whose picture is its only label, by the field of
/// one of the windows it is shown in that holds it.
fn button_name(ui: &InterfaceState, id: WindowId) -> Option<&'static str> {
	let mut at = ui.windows.get(id)?.window.parent;
	while let Some(parent) = at {
		let object = ui.windows.get(parent)?;
		if let Some((_, name)) = named_buttons(&object.class)
			.into_iter()
			.find(|&(button, _)| button == id)
		{
			return Some(name);
		}
		at = object.window.parent;
	}
	None
}

/// The buttons a window's class holds in fields of their own, named as
/// the fields are: dialogs' OK and Cancel, screens' Close and the like.
fn named_buttons(class: &Class) -> Vec<(WindowId, &'static str)> {
	let mut named = Vec::new();
	let mut name = |buttons: &[(&Embedded<FlatButton>, &'static str)]| {
		named.extend(buttons.iter().map(|&(button, label)| (button.id, label)));
	};
	if let Some(w) = BasePopup::of(class) {
		name(&[(&w.ok_button, "OK"), (&w.cancel_button, "Cancel")]);
	} else if let Some(w) = AlphaSave::of(class) {
		name(&[
			(&w.browser.ok_button, "OK"),
			(&w.browser.cancel_button, "Cancel"),
		]);
	} else if let Some(w) = CityManagementWindow::of(class) {
		name(&[
			(&w.close_button, "Close"),
			(&w.city_view_button, "City view"),
			(&w.next_button, "Next city"),
			(&w.previous_button, "Previous city"),
			(&w.hurry_button, "Hurry"),
			(&w.draft_button, "Draft"),
			(&w.governor_button, "Governor"),
			(&w.resources_button, "Resources"),
		]);
	} else if let Some(w) = Civilopedia::of(class) {
		name(&[
			(&w.close_button, "Close"),
			(&w.up_button, "Up"),
			(&w.next_button, "Next"),
			(&w.back_button, "Back"),
			(&w.forward_button, "Forward"),
			(&w.backward_button, "Backward"),
			(&w.more_button, "More"),
		]);
	} else if let Some(w) = CultureAdvisor::of(class) {
		name(&[(&w.close_button, "Close"), (&w.view_button, "View")]);
	} else if let Some(w) = Demographics::of(class) {
		name(&[(&w.exit, "Exit")]);
	} else if let Some(w) = DomesticAdvisor::of(class) {
		name(&[(&w.close_button, "Close")]);
	} else if let Some(w) = EspionageWindow::of(class) {
		name(&[(&w.ok_button, "OK"), (&w.close_button, "Close")]);
	} else if let Some(w) = ForeignAdvisor::of(class) {
		name(&[
			(&w.close_button, "Close"),
			(&w.more_civs_button, "More civilizations"),
		]);
	} else if let Some(w) = MilitaryAdvisor::of(class) {
		name(&[(&w.close_button, "Close")]);
	} else if let Some(w) = AdvisorWindow::of(class) {
		name(&[(&w.dismiss_button, "Dismiss")]);
	} else if let Some(w) = TradeAdvisor::of(class) {
		name(&[(&w.close, "Close")]);
	} else if let Some(w) = TechChooser::of(class) {
		name(&[(&w.close, "Close")]);
	} else if let Some(w) = WonderWindow::of(class) {
		name(&[(&w.close_button, "Close")]);
	} else if let Some(w) = CityView::of(class) {
		name(&[(&w.close_button, "Close")]);
	} else if let Some(w) = EraSplash::of(class) {
		name(&[(&w.ok, "OK"), (&w.close_button, "Close")]);
	} else if let Some(w) = WorldSetup::of(class) {
		name(&[(&w.ok_button, "OK"), (&w.back_button, "Back")]);
	} else if let Some(w) = GameSpyWindow::of(class) {
		name(&[(&w.cancel_button, "Cancel")]);
	} else if let Some(w) = CampaignRecordWindow::of(class) {
		name(&[
			(&w.exit_button, "Exit"),
			(&w.hall_of_fame_button, "Hall of Fame"),
			(&w.next_button, "Next"),
		]);
	} else if let Some(w) = FiltersWindow::of(class) {
		name(&[(&w.ok_button, "OK"), (&w.cancel_button, "Cancel")]);
	} else if let Some(w) = ConnectionWindow::of(class) {
		name(&[(&w.cancel_button, "Cancel")]);
	} else if let Some(w) = NetLobbyWindow::of(class) {
		name(&[(&w.exit_button, "Exit"), (&w.direct_ip_button, "Direct IP")]);
	} else if let Some(w) = NetSetupWindow::of(class) {
		name(&[(&w.close_button, "Close"), (&w.limits_button, "Limits")]);
	} else if let Some(w) = LinkLossWindow::of(class) {
		name(&[(&w.drop_button, "Drop")]);
	} else if let Some(w) = PalaceView::of(class) {
		name(&[(&w.close_button, "Close")]);
	} else if let Some(w) = PlayerSetup::of(class) {
		name(&[
			(&w.ok_button, "OK"),
			(&w.back_button, "Back"),
			(&w.description_button, "Description"),
			(&w.limits_button, "Limits"),
		]);
	} else if let Some(w) = PreferencesWindow::of(class) {
		name(&[(&w.ok_button, "OK"), (&w.cancel_button, "Cancel")]);
	} else if let Some(w) = ReplayScreen::of(class) {
		name(&[(&w.exit, "Exit")]);
	} else if let Some(w) = ScenarioScreen::of(class) {
		name(&[(&w.ok_button, "OK"), (&w.close_button, "Close")]);
	} else if let Some(w) = RemasterSettingsDialog::of(class) {
		name(&[(&w.ok_button, "OK"), (&w.cancel_button, "Cancel")]);
	} else if let Some(w) = TileStatsWindow::of(class) {
		name(&[(&w.close_button, "Close")]);
	} else if let Some(w) = HistographView::of(class) {
		name(&[(&w.close_button, "Close")]);
	} else if let Some(w) = WonderSplash::of(class) {
		name(&[(&w.close_button, "Close"), (&w.eye_button, "Look")]);
	}
	named
}

/// A popup's choices, numbered from 1, the selected one marked.
fn choices(es: &EngineState, ui: &InterfaceState, id: WindowId, out: &mut String) {
	let Some(choices) = ui
		.windows
		.get(id)
		.and_then(|object| Dialogs::of(&object.class))
	else {
		return;
	};
	let rows = rows(es, &choices.list_box.part.rows);
	if rows.is_empty() {
		return;
	}
	let how = match choices.kind {
		Dialogs::RADIO_KIND | Dialogs::LIST_KIND => {
			"Up and Down move the selection, Return picks it"
		}
		Dialogs::CHECK_KIND => "check boxes",
		Dialogs::TEXT_KIND => "text fields",
		_ => "pictures",
	};
	let _ = writeln!(out, "    choices ({how}):");
	let selected = usize::try_from(choices.list_box.part.selected).ok();
	for (i, (row, _)) in rows.iter().enumerate() {
		let mark = if selected == Some(i) {
			" (selected)"
		} else {
			""
		};
		let _ = writeln!(out, "      {}. {}{mark}", i + 1, row_text(row));
	}
}

fn units(gs: &GameState, player: Option<i32>, area: Option<Area>) -> String {
	let mut out = String::new();
	let rate = gs.scenario.rules.road_movement_rate;
	for (unit, u) in live_units(gs) {
		if player.is_some_and(|p| p != u.owner) || area.is_some_and(|a| !a.contains(u.x, u.y)) {
			continue;
		}
		let max_hp = Unit::max_hit_points(gs, unit);
		let _ = write!(
			out,
			"unit {}: {}, player {}, at {},{}; hp {}/{max_hp}, moves {}/{}, {}, {}",
			u.id,
			unit_type_name(gs, u.r#type),
			u.owner,
			u.x,
			u.y,
			max_hp.wrapping_sub(u.damage).clamp(0, 9999),
			moves(Unit::moves_left(gs, unit), rate),
			moves(Unit::max_move_points(gs, unit), rate),
			named(&gs.scenario.experience, u.experience, |e| fixed(&e.name)),
			orders(gs, u),
		);
		if u.container != -1 {
			let _ = write!(out, ", in unit {}", u.container);
		}
		let name = fixed(&u.name);
		if !name.is_empty() {
			let _ = write!(out, ", named {name:?}");
		}
		out.push('\n');
	}
	if out.is_empty() {
		out.push_str("no units\n");
	}
	out
}

fn order_text(gs: &GameState, city: &civ3_game::city::City) -> String {
	match city.order.r#type {
		civ3_game::city::City::IMPROVEMENT => building_name(gs, city.order.id),
		civ3_game::city::City::UNIT => format!("{} (unit)", unit_type_name(gs, city.order.id)),
		_ => String::from("nothing"),
	}
}

fn cities(gs: &GameState, player: Option<i32>) -> String {
	let mut out = String::new();
	let buildings = gs.scenario.buildings.as_deref().map_or(0, <[_]>::len);
	for (city, c) in live_cities(gs) {
		if player.is_some_and(|p| p != i32::from(c.owner)) {
			continue;
		}
		let _ = write!(
			out,
			"city {}: {}, player {}, at {},{}; size {}, food {}, shields {}, building {}",
			c.id,
			fixed(&c.name),
			c.owner,
			c.x,
			c.y,
			civ3_game::city::City::citizen_count(gs, city),
			c.food,
			c.shields,
			order_text(gs, c),
		);
		let built: Vec<String> = (0..buildings as i32)
			.filter(|&b| c.improvements.contains(b))
			.map(|b| building_name(gs, b))
			.collect();
		if !built.is_empty() {
			let _ = write!(out, "; buildings {}", built.join(", "));
		}
		out.push('\n');
	}
	if out.is_empty() {
		out.push_str("no cities\n");
	}
	out
}

/// The overlays' names, as tiles list them.
const OVERLAYS: [(u32, &str); 13] = [
	(Tile::ROAD, "road"),
	(Tile::RAILROAD, "railroad"),
	(Tile::IRRIGATION, "irrigation"),
	(Tile::MINE, "mine"),
	(Tile::FORTRESS, "fortress"),
	(Tile::BARRICADE, "barricade"),
	(Tile::AIRFIELD, "airfield"),
	(Tile::RADAR, "radar tower"),
	(Tile::OUTPOST, "outpost"),
	(Tile::CAMP, "camp"),
	(Tile::GOODY_HUT, "goody hut"),
	(Tile::POLLUTION, "pollution"),
	(Tile::CRATERS, "craters"),
];

/// Where the main screen shows the centre of tile (x, y), if it shows the
/// map and the tile. A tile's centre is a half tile right of and below
/// its place on the map's diagonal grid, ((x + 1) half widths, (y + 1)
/// half heights), which `Console::pixel_to_tile` reads back; the map
/// may show a wrapping tile a map's width (or height) away.
fn screen_point(gs: &GameState, ui: &InterfaceState, x: i32, y: i32) -> Option<(i32, i32)> {
	let object = ui.windows.get(ui.console.id)?;
	let screen = Console::of(&object.class)?;
	if object.window.style & Window::OPEN_STYLE == 0 || !screen.tile_on_screen(gs, x, y, 0, 0) {
		return None;
	}
	let map = &gs.scenario.map;
	let (half_w, half_h) = if map.is_zoomed(gs) {
		(32, 16)
	} else {
		(64, 32)
	};
	let area = &map.renderer;
	let shifts = |wraps: bool, size: i32| {
		if wraps { vec![0, -size, size] } else { vec![0] }
	};
	for dx in shifts(map.wrap_flags & Civ3World::WRAPS_X != 0, map.width) {
		for dy in shifts(map.wrap_flags & Civ3World::WRAPS_Y != 0, map.height) {
			let sx = (x + dx + 1) * half_w - screen.scroll_x;
			let sy = (y + dy + 1) * half_h - screen.scroll_y;
			if sx >= area.area_left
				&& sx < area.area_right
				&& sy >= area.area_top
				&& sy < area.area_bottom
			{
				return Some((sx + object.window.left, sy + object.window.top));
			}
		}
	}
	None
}

fn tiles(gs: &GameState, ui: &InterfaceState, area: Area) -> String {
	let map = &gs.scenario.map;
	let mut on_tile: BTreeMap<(i32, i32), Vec<String>> = BTreeMap::new();
	for (_, u) in live_units(gs) {
		if area.contains(u.x, u.y) {
			on_tile.entry((u.x, u.y)).or_default().push(format!(
				"{} {} (player {})",
				u.id,
				unit_type_name(gs, u.r#type),
				u.owner
			));
		}
	}
	let screen_bit = main_screen(ui)
		.and_then(|screen| gs.players.get(usize::try_from(screen.screen_player).ok()?))
		.map(|p| 1u32 << (p.id as u32 & 31));
	let mut out = String::new();
	for y in area.y..area.y.saturating_add(area.height) {
		for x in area.x..area.x.saturating_add(area.width) {
			if (x ^ y) & 1 != 0 || x < 0 || y < 0 || x >= map.width || y >= map.height {
				continue;
			}
			let Some(t) = gs.tiles.get(map.tile_at(gs, x, y)) else {
				continue;
			};
			let _ = write!(
				out,
				"tile {x},{y}: {}",
				named(&gs.scenario.terrains, t.terrain_type(), |terrain| fixed(
					&terrain.name
				))
			);
			if t.rivers != 0 {
				out.push_str(", river");
			}
			let overlays = t.flags[Tile::OVERLAYS];
			for (bit, name) in OVERLAYS {
				if overlays & bit != 0 {
					let _ = write!(out, ", {name}");
				}
			}
			if t.resource >= 0 {
				let _ = write!(
					out,
					"; resource {}",
					named(&gs.scenario.resources, t.resource, |r| fixed(&r.name))
				);
			}
			if t.territory != 0 {
				let _ = write!(out, "; owner {}", t.territory);
			}
			if let Some(city) =
				find_city(gs, i32::from(t.city_index)).and_then(|c| gs.cities.get(c))
			{
				let _ = write!(out, "; city {} {}", city.id, fixed(&city.name));
			}
			if let Some(units) = on_tile.get(&(x, y)) {
				let _ = write!(out, "; units {}", units.join(", "));
			}
			if let Some(bit) = screen_bit {
				let seen = t.visible_by_recon | t.visible[0] | t.visible[1] | t.visible[2];
				out.push_str(if seen & bit != 0 {
					"; in view"
				} else if t.explored & bit != 0 {
					"; explored"
				} else {
					"; unexplored"
				});
			}
			if let Some((sx, sy)) = screen_point(gs, ui, x, y) {
				let _ = write!(out, "; screen {sx},{sy}");
			}
			out.push('\n');
		}
	}
	if out.is_empty() {
		out.push_str("no tiles there (x and y must both be even or both odd, within the map)\n");
	}
	out
}

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn orders_use_the_game_command_labels() {
		let mut es = Box::new(EngineState::new());
		let gs = GameState::new(&mut es);
		for (order, status, expected) in [
			(1, 0, "fortified"),
			(1, 0x80, "sentry"),
			(1, 0x100, "sentry (enemy only)"),
			(0x0f, 0, "air superiority"),
			(0x17, 0, "clearing wetlands"),
		] {
			let unit = Unit {
				orders: order,
				status,
				..Unit::default()
			};
			assert_eq!(orders(&gs, &unit), expected);
		}
	}

	#[test]
	fn moves_are_whole_moves_and_thirds() {
		assert_eq!(moves(0, 3), "0");
		assert_eq!(moves(3, 3), "1");
		assert_eq!(moves(2, 3), "2/3");
		assert_eq!(moves(7, 3), "2 1/3");
		assert_eq!(moves(5, 1), "5");
	}

	#[test]
	fn markup_becomes_plain_text() {
		assert_eq!(
			plain("Automate:^Clear Forest (Shift-F)"),
			"Automate: Clear Forest (Shift-F)"
		);
		assert_eq!(
			plain("Next Unit (]] or Shift-]])"),
			"Next Unit (] or Shift-])"
		);
		assert_eq!(row_text("Settler  0.0.1|1 turn"), "Settler  0.0.1, 1 turn");
	}

	#[test]
	fn years_count_down_before_christ() {
		assert_eq!(year(-4000), "4000 BC");
		assert_eq!(year(1), "1 AD");
	}
}
