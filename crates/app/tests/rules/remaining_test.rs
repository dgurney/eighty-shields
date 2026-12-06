//! The city screen's popup of strategic resources with double clicks, a
//! city's disease and its popup, and the main screen's mode ended.

use civ3_engine::regions::WindowId;
use civ3_game::city::{City, CityRef};
use civ3_game::state::{find_city, find_unit, scenario};
use civ3_ui::choice_grid::ChoiceGridState;
use civ3_ui::city_form::CityForm;
use civ3_ui::engine::form::Window;
use civ3_ui::list_box::ListBoxBase;
use civ3_ui::main_screen::MainScreen;
use civ3_ui::popup::Popup;
use civ3_ui::popup::popup::get_popup_form;

use crate::harness::{Harness, Record, TestEntry, UiHarness, queue_steps, rule_test};

/// Popup::keep: the position's coordinate kept.
const popup_keep: i32 = 0x2000;

fn screen_player(h: &Harness) -> i32 {
	let main = h.ui.main_screen.id;
	h.ui.windows.part::<MainScreen>(main).screen_player
}

fn strategic_count(h: &mut Harness, city: CityRef) -> i32 {
	let mut n = 0;
	for g in 0..h.gs.scenario.resource_count {
		if City::has_resource(&mut h.gs, city, g) && scenario::resource(&h.gs, g).is_strategic() {
			n += 1;
		}
	}
	n
}

/// The popup's strategic resources of `city` as the city screen's button
/// fills it (CityForm::button, 0x0041b6c0), shown with `steps` queued: its
/// result, its grid's selected row and whether it is still shown.
fn run_grid(h: &mut Harness, popup: WindowId, city: CityRef, me: i32, steps: &str) -> Record {
	let mut cx = h.ui_cx();
	let cx = &mut cx;
	Popup::clear_choices(cx, popup, 0, 0);
	Popup::set_position(cx, popup, popup_keep, 0x28);
	let form = cx.ui.city_form.id;
	let title =
		cx.ui.windows.part::<CityForm>(form).section_labels[CityForm::resources_label].clone();
	Popup::set_title(cx, popup, title.as_deref());
	let choices = Popup::choices(cx, popup);
	cx.ui
		.windows
		.part_mut::<ListBoxBase>(choices)
		.most_column_rows = 10;
	// The map renderer keeps its icons by value, and the popup's pictures
	// are sprites of the engine's arena: each icon shows through a copy
	// there, as the city screen's button shows it.
	let mut copies = Vec::new();
	let mut g = cx.gs.scenario.resource_count - 1;
	while g >= 0 {
		let good = scenario::resource(cx.gs, g);
		let (strategic, icon) = (good.is_strategic(), good.icon);
		if !City::has_resource(cx.gs, city, g) || !strategic {
			g -= 1;
			continue;
		}
		let spare = cx.gs.players[me as usize]
			.spare_resources
			.as_ref()
			.expect("a player's spare resources")[g as usize];
		let mut caption = scenario::resource(cx.gs, g).name.view().to_vec();
		caption.extend_from_slice(format!(": {}", i32::from(spare) + 1).as_bytes());
		caption.push(0);
		let sprite = civ3_ui::map::map_renderer::resource_sprite(cx.gs, icon, false)
			.map(|s| s.clone())
			.map(|s| cx.es.sprites.insert(s));
		copies.extend(sprite);
		let pictures = ChoiceGridState::of(&cx.ui.windows, choices)
			.pictures
			.list
			.count;
		cx.ui.windows.part_mut::<Popup>(popup).unknown_13d8 =
			if pictures != 0 { None } else { sprite };
		civ3_ui::controls::choice_grid::popup_picture_set(cx, choices, sprite, Some(&caption), g);
		g -= 1;
	}
	queue_steps(steps);
	let result = Popup::show(cx, popup, 0, None);
	for copy in copies {
		Popup::drop_picture(cx, popup, copy);
		cx.es.sprites.remove(copy);
	}
	let selected = cx.ui.windows.part::<ListBoxBase>(choices).selected;
	let shown = Window::shown(cx, popup) != 0;
	Record::new()
		.add("result", result)
		.add("selected", selected)
		.add("shown", shown)
}

/// The City screen's strategic resources (CityForm::button, 0x0041b6c0) as
/// the ui_screens group's grid case shows them: a picture per strategic
/// resource of the player's city with the most, in a grid popup. Two
/// clicks of a button at one point within 500 ms make a double click (the
/// platform's on_button pairs presses of one button, the window class
/// having CS_DBLCLKS, jgl.dll's graphsy's 0x2b): the popup's choices get it
/// (slot 0x98 or 0x9c, popup_choices_chosen 0x0061960f and 0x0061974c),
/// which hands it to the grid's own (choice_grid_press_98/9c), each only
/// its callback (+0xd4, +0xd8), which this popup leaves unset. Each run's
/// first click follows no click of the same button, so only the second
/// pairs.
fn test_resource_grid_double_click(h: &mut Harness) {
	h.load_save("saves/benchmark_civ3complete.SAV");
	let me = screen_player(h);
	let mut city = None;
	let mut most = 0;
	for id in 0..=h.gs.city_list.last {
		let Some(at) = find_city(&h.gs, id) else {
			continue;
		};
		if u32::from(h.gs.cities[at].owner) != me as u32 {
			continue;
		}
		let n = strategic_count(h, at);
		if n > most {
			most = n;
			city = Some(at);
		}
	}
	h.require(
		most >= 2,
		"A city of the player's has two strategic resources or more",
	);
	let city = city.unwrap();
	let popup = get_popup_form(&mut h.ui_cx());
	let opened = run_grid(h, popup, city, me, "key RETURN");
	h.check_in("choice_grid_layout", "0x00614e20", "opened", opened);
	let choices = Popup::choices(&h.ui_cx(), popup);
	let second = ChoiceGridState::of(&h.ui.windows, choices)
		.regions
		.entries
		.as_ref()
		.expect("the grid's regions")[1]
		.rect;
	let (mut sx, mut sy) = (
		(second.left + second.right) / 2,
		(second.top + second.bottom) / 2,
	);
	Window::to_screen(&mut h.ui_cx(), choices, &mut sx, &mut sy);
	let at = format!("{sx} {sy}");
	let left = run_grid(
		h,
		popup,
		city,
		me,
		&format!("click {at}; click {at}; key RETURN"),
	)
	.add("at", &at);
	h.check("left_double_click_second", left);
	let right = run_grid(
		h,
		popup,
		city,
		me,
		&format!("click {at} right; click {at} right; key RETURN"),
	);
	h.check_in(
		"choice_grid_press_9c",
		"0x00615780",
		"right_double_click_second",
		right,
	);
	Popup::reset_popup(&mut h.ui_cx(), popup);
}

/// A city's disease (city_disease, 0x004b45a0) where the screen's player
/// has not been told of one (the player's flag 0x10, which the popup sets):
/// the popup of the disease (city_disease_popup, 0x004b40d0). The original
/// writes the disease's kind only as 3 with the disease (0x004b48d4) and 0
/// (recovery and founding), so a diseased city's is 3. The player's
/// largest city, diseased, loses a citizen and shows it with no terrain
/// (call 0x004b463b, the label "Terrain"), then draws its recovery.
fn test_disease_popup(h: &mut Harness) {
	let diseased = |h: &mut Harness, name: &str, steps: &str| {
		h.load_save("saves/benchmark_civ3complete.SAV");
		let me = screen_player(h);
		let mut city: Option<CityRef> = None;
		for id in 0..=h.gs.city_list.last {
			let Some(at) = find_city(&h.gs, id) else {
				continue;
			};
			if u32::from(h.gs.cities[at].owner) != me as u32 {
				continue;
			}
			if city.is_none_or(|c| h.gs.cities[at].population.size > h.gs.cities[c].population.size)
			{
				city = Some(at);
			}
		}
		h.require(
			city.is_some_and(|c| h.gs.cities[c].population.size > 1),
			"The player has a city of more than one citizen",
		);
		let city = city.unwrap();
		h.gs.cities[city].diseased = 1;
		h.gs.cities[city].disease_kind = 3;
		h.gs.players[me as usize].flags &= !0x10u32;
		h.gs.zoom_to_city = 0;
		h.set_game_rng(0x2468);
		h.set_crt_rng(0x2468);
		let size = h.gs.cities[city].population.size;
		h.queue_input(steps);
		City::disease(&mut h.cx(), city);
		let c = &h.gs.cities[city];
		let me = screen_player(h);
		let r = Record::new()
			.add("city", c.id)
			.add("seed", 0x2468u32)
			.add("size_before", size)
			.add("size", c.population.size)
			.add("diseased", c.diseased)
			.add("kind", c.disease_kind)
			.hex("flags", h.gs.players[me as usize].flags)
			.add("zoom", h.gs.zoom_to_city)
			.hex("rng", h.game_rng())
			.hex("crt_rng", h.crt_rng());
		h.check(name, r);
	};
	diseased(h, "diseased_ok", "key RETURN");
}

/// The main screen's mode ended (MainScreen::end_mode, 0x004df5d0), as a
/// network game's Space does (mp_key_down 0x0046b5eb): without a mode it
/// does nothing; from the rebase's mode (0xa, MainScreen::rebase 0x004d93f0
/// enters it through MainScreen::set_mode 0x004d8790) it clears the mode
/// and its target; from the bombardment's (0xf, MainScreen::auto_bombard
/// 0x004d9620, of a unit that bombards within a range) it also hides the
/// range and refreshes the map.
fn test_end_mode(h: &mut Harness) {
	h.load_save("saves/benchmark_civ3complete.SAV");
	let main = h.ui.main_screen.id;
	let record = |h: &Harness, result: i32| {
		let s = h.ui.windows.part::<MainScreen>(main);
		Record::new()
			.add("result", result)
			.add("mode", s.mode)
			.add("mode_5", s.mode_5)
			.add("target", s.unknown_4ed4)
			.add("range_shown", h.gs.scenario.map.renderer.range_shown)
	};
	let ended = MainScreen::end_mode(&mut h.ui_cx(), main);
	h.check("no_mode", record(h, ended));
	MainScreen::set_mode(&mut h.ui_cx(), main, 0xa, -1);
	h.check("rebase_mode_entered", record(h, 0));
	let ended = MainScreen::end_mode(&mut h.ui_cx(), main);
	h.check("rebase_mode", record(h, ended));
	let me = screen_player(h);
	let mut id = 0;
	while id <= h.gs.unit_list.last && h.ui.windows.part::<MainScreen>(main).mode != 0xf {
		if let Some(u) = find_unit(&h.gs, id) {
			let unit = &h.gs.units[u];
			if unit.owner == me && scenario::unit_type(&h.gs, unit.r#type).bombard_range > 0 {
				MainScreen::auto_bombard(&mut h.ui_cx(), main, u);
			}
		}
		id += 1;
	}
	h.require(
		h.ui.windows.part::<MainScreen>(main).mode == 0xf,
		"A unit of the player's can bombard",
	);
	h.check("bombard_mode_entered", record(h, 0));
	let ended = MainScreen::end_mode(&mut h.ui_cx(), main);
	h.check("bombard_mode", record(h, ended));
}

pub const TESTS: &[TestEntry] = &[
	rule_test!(
		"remaining",
		"choice_grid_press_98",
		"0x00615740",
		test_resource_grid_double_click
	),
	rule_test!(
		"remaining",
		"city_disease_popup",
		"0x004b40d0",
		test_disease_popup
	),
	rule_test!(
		"remaining",
		"main_screen_end_mode",
		"0x004df5d0",
		test_end_mode
	),
];
