//! The AI's sacrifice of a captive, an old save's founding dates, the
//! scenario's flavours of other counts, a scroll bar's arrow held, the
//! effects' mixer channel, a popup dragged by its frame, and a travelers'
//! report's notice.

use civ3_base::crt::streams::{CrtFile, fclose, fopen, fwrite};
use civ3_engine::audio::SoundDevice;
use civ3_engine::audio::SoundDevicePlace;
use civ3_engine::graphics::snippets::text_param_string;
use civ3_engine::timer::Word;
use civ3_game::biq::building::Building;
use civ3_game::biq::flavor::GameFlavor;
use civ3_game::engine::dataio::DataIO;
use civ3_game::game::DateAt;
use civ3_game::map::map::city_at;
use civ3_game::player::Leader;
use civ3_game::state::{find_city, find_unit, scenario};
use civ3_game::unit::Unit;
use civ3_ui::controls::BaseButton;
use civ3_ui::dispatch;
use civ3_ui::engine::form::Window;
use civ3_ui::main_screen::{Console, GameInterface};
use civ3_ui::popup::BasePopup;
use civ3_ui::popup::Dialogs;
use civ3_ui::popup::popup::popup_form;
use civ3_ui::scroll_bar::ScrollBar;
use civ3_ui::victory_status::HistographView;

use crate::harness::{Harness, Record, TestEntry, UiHarness, rule_test};

const SEED: u32 = 0x2468_ace1;

fn screen_player(h: &Harness) -> i32 {
	let main = h.ui.console.id;
	h.ui.windows.part::<Console>(main).screen_player
}

/// The AI's dispatcher (0x004611f0) gives a unit it may sacrifice state
/// 0x1d through unit_take_order (0x0046126b) where no city is on its tile
/// (0x00461251). unit_ai_can_sacrifice (0x005c32f0) wants an owner other
/// than the barbarians who knows a tech of flag 0x100000 and a unit of
/// another race. In the saved Mesoamerica game the Aztecs know Ritual
/// Sacrifice, the scenario's tech of that flag, and hold a captured Mayan
/// Worker.
fn test_sacrifice_wait(harness: &mut Harness) {
	harness.load_save("saves/aztecs_captive_worker.SAV");
	let captive = (0..=harness.gs.unit_list.last)
		.filter_map(|id| find_unit(&harness.gs, id))
		.find(|&u| {
			let unit = &harness.gs.units[u];
			unit.owner != 0 && harness.gs.players[unit.owner as usize].race != unit.race
		});
	harness.require(
		captive.is_some(),
		"The saved game has a captured unit of another race",
	);
	let captive = captive.unwrap();
	let owner_id = harness.gs.units[captive].owner;
	harness.require(
		Leader::has_tech_flag(&harness.gs, owner_id, 0x100000),
		"The captive's owner knows Ritual Sacrifice",
	);

	// An AI's captive: the capture spawns the taken unit for the winner
	// with the loser's race (0x005b70b3, unit_capture_units). No AI of the
	// save knows Ritual Sacrifice yet, so the first one of another race
	// learns it as research gives it (player_unlock_technology).
	let captive_race = harness.gs.units[captive].race;
	let game = &harness.gs.game;
	let ai_id = (1..32).find(|&i| {
		let bit = 1u32 << i;
		game.active_players & bit != 0
			&& game.human_players & bit == 0
			&& harness.gs.players[i as usize].race != captive_race
	});
	harness.require(
		ai_id.is_some(),
		"The game has an AI civilization of another race",
	);
	let ai_id = ai_id.unwrap();
	let sacrifice = (0..harness.gs.scenario.tech_count)
		.find(|&t| scenario::tech(&harness.gs, t).flags & 0x100000 != 0);
	harness.require(
		sacrifice.is_some(),
		"The scenario has a tech of flag 0x100000",
	);
	let sacrifice = sacrifice.unwrap();
	harness.set_game_rng(SEED);
	harness.set_crt_rng(SEED);
	Leader::tech_achieved(&mut harness.cx(), ai_id, sacrifice, false, 1, false);
	harness.require(
		Leader::has_tech_flag(&harness.gs, ai_id, 0x100000),
		"The AI knows Ritual Sacrifice",
	);
	let beside = (0..=harness.gs.unit_list.last)
		.filter_map(|id| find_unit(&harness.gs, id))
		.find(|&u| {
			let unit = &harness.gs.units[u];
			unit.owner == ai_id && city_at(&harness.gs, unit.x, unit.y).is_none()
		});
	harness.require(beside.is_some(), "The AI has a unit outside its cities");
	let beside = beside.unwrap();
	let (x, y) = (harness.gs.units[beside].x, harness.gs.units[beside].y);
	let r#type = harness.gs.units[captive].r#type;
	let field = Leader::spawn_unit(
		&mut harness.cx(),
		ai_id,
		r#type,
		x,
		y,
		-1,
		-1,
		1,
		0,
		captive_race,
	);
	harness.require(
		field.is_some(),
		"The capture's spawn makes the AI's captive in the field",
	);
	let field = field.unwrap();
	harness.set_game_rng(SEED);
	harness.set_crt_rng(SEED);
	let id = harness.gs.units[field].id;
	let dead = Unit::ai_move(&mut harness.cx(), field);
	let after = find_unit(&harness.gs, id);
	let mut record = Record::new()
		.add("ai", ai_id)
		.add("dead", dead)
		.add("exists", after.is_some());
	if let Some(after) = after {
		let unit_data = &harness.gs.units[after];
		record = record
			.add("state", unit_data.orders)
			.add("x", unit_data.x)
			.add("y", unit_data.y);
	}
	let r = record
		.hex("rng", harness.game_rng())
		.hex("crt_rng", harness.crt_rng());
	harness.check_in(
		"unit_take_order",
		"0x00466a60",
		"captive_outside_city_waits",
		r,
	);
}

/// CityBase::read (0x004bbed0) takes the founding date of a saved game
/// before minor 4 from old_founding_year through year_to_turn (0x004bc380),
/// where the save has no DATE record (0x004bc351). load_game (0x005920e0)
/// reads such minors from major 0x11 on (0x005921ec), and below 0x11 sets 0
/// (0x005921ff). The case writes a saved city's record, drops its DATE and
/// reads it back as minor 3.
fn test_old_founding_date(harness: &mut Harness) {
	harness.load_save("saves/rome_multiplayer.SAV");
	let city = (0..=harness.gs.city_list.last).find_map(|id| find_city(&harness.gs, id));
	harness.require(city.is_some(), "The saved game has a city");
	let city = city.unwrap();
	let minor = harness.gs.save_minor;
	let start = harness.gs.scenario.game_setup.start_year;
	for (name, year) in [
		("start_year", start),
		("first_part", start + 1234),
		("later_part", 1500),
		("before_start", start - 50),
	] {
		harness.gs.cities[city].old_founding_year = year;
		let mut record_key = city;
		let size = record_key.record_size(&mut harness.cx());
		let mut buffer = vec![0u8; size as usize + 16];
		let written = record_key.write(&mut harness.cx(), &mut buffer);
		let mut date = DateAt::Founded(city);
		let date_size = date.record_size(&mut harness.cx());
		let mut date_buffer = vec![0u8; date_size as usize + 16];
		let date_written = date.write(&mut harness.cx(), &mut date_buffer);
		harness.require(
			date_written == date_size,
			"The DATE record is written alone",
		);
		let mut record = buffer[..written as usize].to_vec();
		let date_record = &date_buffer[..date_size as usize];
		let found = record
			.windows(date_record.len())
			.position(|w| w == date_record);
		let once = found.is_some_and(|at| {
			!record[at + 1..]
				.windows(date_record.len())
				.any(|w| w == date_record)
		});
		harness.require(once, "The city's record holds its DATE once");
		let at = found.unwrap();
		record.drain(at..at + date_record.len());
		let record_len = record.len();
		// The read's buffer, NUL-terminated as the original's string is.
		record.push(0);
		harness.gs.save_minor = 3;
		let read = record_key.read(&mut harness.cx(), &record);
		harness.gs.save_minor = minor;
		let founded = &harness.gs.cities[city].founded;
		let r = Record::new()
			.add("year", year)
			.add("read_all", read as usize == record_len)
			.add("date_year", founded.year)
			.add("month", founded.month)
			.add("week", founded.week)
			.add("unit", founded.unit)
			.add(
				"text",
				String::from_utf8_lossy(founded.text.view()).as_ref(),
			);
		harness.check_in("year_to_turn", "0x005df710", name, r);
	}
}

/// A FLAV section of the scenario file (scenario_load_file's FLAV case,
/// 0x00594ce9) whose count is not the default 7: the read erases the
/// reset's extra flavours where it is below (flavors_read, 0x0052d427);
/// above, the read inserts and the next reset erases (flavors_reset,
/// 0x0052d03d).
fn flavor_section(count: i32) -> Vec<u8> {
	let mut out = Vec::new();
	let put = |out: &mut Vec<u8>, v: i32| out.extend_from_slice(&v.to_le_bytes());
	put(&mut out, 1);
	put(&mut out, count);
	for i in 0..count {
		put(&mut out, 1);
		let mut name = format!("Rule Flavor {i}").into_bytes();
		name.resize(256, 0);
		out.extend_from_slice(&name);
		put(&mut out, count);
		for j in 0..count {
			put(&mut out, if i == j { 100 } else { 10 * ((i + j) % 9) });
		}
	}
	out
}

fn describe_flavors(h: &Harness) -> Record {
	let flavors =
		h.gs.scenario
			.flavors
			.as_deref()
			.expect("the rules' flavours");
	let size = flavors.flavors.size();
	let mut record = Record::new().add("count", flavors.count).add("size", size);
	for (i, f) in flavors.flavors.first.iter().enumerate() {
		let relations = f.relations.items()[..f.relation_count as usize]
			.iter()
			.map(ToString::to_string)
			.collect::<Vec<_>>()
			.join(",");
		record = record
			.add(
				&format!("name{i}"),
				String::from_utf8_lossy(f.name.view()).as_ref(),
			)
			.add(&format!("rel{i}"), relations);
	}
	record
}

fn open_flavor_file(h: &Harness, path: &[u8], mode: &[u8]) -> CrtFile {
	let file = fopen(path, mode);
	h.require(file.is_some(), "The test overlay opens the flavour file");
	file.unwrap()
}

fn test_flavor_counts(harness: &mut Harness) {
	harness.load_save("saves/rome_multiplayer.SAV");
	harness.require(
		harness
			.gs
			.scenario
			.flavors
			.as_deref()
			.is_some_and(|f| f.count == GameFlavor::DEFAULT_RELATION_COUNT),
		"The saved rules have seven flavours",
	);
	let saved_path: &[u8] = br"C:\Civ3\Conquests\rule-flavors-saved.bin";
	let path: &[u8] = br"C:\Civ3\Conquests\rule-flavors.bin";
	// The rules' own flavours, put back after the case: a later fixture's
	// load may keep these rules.
	let mut file = open_flavor_file(harness, saved_path, b"w+b");
	harness
		.gs
		.scenario
		.flavors
		.as_deref_mut()
		.unwrap()
		.write(&mut file);
	fclose(file);

	let read_section = |h: &mut Harness, count: i32| {
		let body = flavor_section(count);
		let mut out = open_flavor_file(h, path, b"w+b");
		fwrite(&body, 1, body.len() as u32, &mut out);
		fclose(out);
		let mut input = open_flavor_file(h, path, b"rb");
		GameFlavor::read(&mut h.cx(), &mut input);
		fclose(input);
	};
	// Six flavours: the erase of the reset's seventh destroys it
	// (flavor_destruct, 0x0052dd45 in flavor_vector_erase).
	read_section(harness, 6);
	let r = describe_flavors(harness);
	harness.check_in(
		"flavor_destruct",
		"0x0052d290",
		"read_six_destroys_seventh",
		r,
	);
	read_section(harness, 3);
	let r = describe_flavors(harness);
	harness.check_in(
		"flavor_vector_erase",
		"0x0052dcc0",
		"read_fewer_than_seven",
		r,
	);
	read_section(harness, 9);
	let r = describe_flavors(harness);
	harness.check_in(
		"flavor_vector_insert",
		"0x0052d900",
		"read_more_than_seven",
		r,
	);
	GameFlavor::reset(&mut harness.cx());
	let r = describe_flavors(harness);
	harness.check_in("flavor_vector_erase", "0x0052dcc0", "reset_after_nine", r);

	let mut file = open_flavor_file(harness, saved_path, b"rb");
	GameFlavor::read(&mut harness.cx(), &mut file);
	fclose(file);
	let r = describe_flavors(harness);
	harness.check("restored", r);
}

/// A timer's first argument as the integer the original reads.
fn word_integer(word: Word) -> u32 {
	match word {
		Word::Integer(n) => n,
		other => panic!("a timer's argument that is not an integer: {other:?}"),
	}
}

/// The Histograph's ranking page shows its scroll bar (0x00545950, as in
/// the scenario group's HistographView::wheel case). A press held on its
/// down arrow starts the arrow's repeat at its delay (Control::press, a
/// window timer); the first tick, event 1, restarts it at the repeat
/// interval through EngineTimer::set_method (0x0060b9ea in
/// Button::timer_event); later ticks press the arrow again (slot 0x78).
fn test_scroll_arrow_repeat(harness: &mut Harness) {
	harness.load_save("saves/middle_ages_histograph.SAV");
	let screen = harness.ui.histograph_view.id;
	harness
		.ui
		.windows
		.part_mut::<HistographView>(screen)
		.game_over = 1;
	HistographView::init(&mut harness.ui_cx(), screen, false);
	let history = &harness.gs.history;
	harness.require(
		history.first.is_some() && history.last.is_some(),
		"The saved game has a history range",
	);
	let from = history.turns[history.first.unwrap()].turn;
	let to = history.turns[history.last.unwrap()].turn;
	{
		let s = harness.ui.windows.part_mut::<HistographView>(screen);
		s.range_from = from;
		s.range_to = to;
	}
	civ3_ui::controls::window::window_show(&mut harness.ui_cx(), screen, 0);
	HistographView::on_key(&mut harness.ui_cx(), screen, i32::from(b's'), 0x53);
	HistographView::on_redraw(&mut harness.ui_cx(), screen);
	let bar = harness
		.ui
		.windows
		.part::<HistographView>(screen)
		.scroll_bar
		.id;
	let shown = Window::shown(&mut harness.ui_cx(), bar) != 0;
	harness.require(shown, "The ranking scrollbar is shown");
	let arrow = harness.ui.windows.part::<ScrollBar>(bar).last.id;
	let record = |h: &Harness| {
		let control = h.ui.windows.part::<BaseButton>(arrow);
		let timer = &control.repeat_timer;
		let s = h.ui.windows.part::<HistographView>(screen);
		Record::new()
			.add("pressed", control.pressed)
			.add("delay", control.repeat_delay)
			.add("interval", control.repeat_interval)
			.add("timer_event", word_integer(timer.first_argument))
			.add("timer_interval", timer.interval)
			.add("thumb", h.ui.windows.part::<ScrollBar>(bar).position)
			.add("top", s.scroll)
	};
	BaseButton::press(&mut harness.ui_cx(), arrow);
	let player_record = record(harness);
	harness.check_in("button_press", "0x0060b400", "arrow_held", player_record);
	civ3_ui::controls::FlatButton::timer_callback(&mut harness.ui_cx(), arrow, 1);
	let player_record = record(harness);
	harness.check_in(
		"timer_set_method",
		"0x00620600",
		"first_tick_restarts_repeat",
		player_record,
	);
	civ3_ui::controls::FlatButton::timer_callback(&mut harness.ui_cx(), arrow, 2);
	let player_record = record(harness);
	harness.check_in(
		"button_timer_event",
		"0x0060b900",
		"repeat_tick_presses_again",
		player_record,
	);
	BaseButton::button_up(&mut harness.ui_cx(), arrow);
	let player_record = record(harness);
	harness.check_in(
		"button_release",
		"0x0060b530",
		"arrow_released",
		player_record,
	);

	dispatch::hide(&mut harness.ui_cx(), screen);
}

/// Sound Effects ticked again in a cancelled Preferences dialog
/// (PreferencesWindow::close_prefs, 0x00588536) disables mixer channel 1.
/// With effects off at start-up the channel is disabled (0x005375ff);
/// ticking the box enables it. SoundDevice::mixer_disable (0x005f9480)
/// unloads each member through slot 0x14 (0x005f94d0). The animations'
/// AMBs that it would release (Ambience::unload) are not members here: the
/// rule runner's AMB opens do not leave one in the channel, so its members
/// are the game's waves.
fn test_effects_channel_off(harness: &mut Harness) {
	harness.load_save("saves/pacific_kamikaze.SAV");
	let wave = SoundDevicePlace::Wave;
	let members = |h: &Harness| {
		let mut n = 0;
		let mut at = h.es.wave_device.channels[1].first;
		while let Some(m) = at {
			let member = &h.es.sound_members[m];
			if member.sound.is_none() {
				break;
			}
			n += 1;
			at = member.next;
		}
		n
	};
	let mut record = Record::new().add(
		"disabled_at_load",
		u32::from(SoundDevice::mixer_disabled(&mut harness.es, wave, 1)),
	);
	SoundDevice::mixer_enable(&mut harness.es, wave, 1);
	record = record
		.add(
			"disabled_ticked",
			u32::from(SoundDevice::mixer_disabled(&mut harness.es, wave, 1)),
		)
		.add("members", members(harness));
	record = record.add(
		"result",
		SoundDevice::mixer_disable(&mut harness.es, wave, 1),
	);
	record = record
		.add(
			"disabled_after",
			u32::from(SoundDevice::mixer_disabled(&mut harness.es, wave, 1)),
		)
		.add("members_after", members(harness));
	harness.check("effects_channel_disabled", record);
	SoundDevice::mixer_enable(&mut harness.es, wave, 1);
}

/// A popup without an owner is made with window style 1 (framed,
/// `civ3_ui::popup::popup`'s BasePopup::exec), so a press on its frame hits its
/// caption: Popup::hit_test (0x00613871) asks Window::on_nc_hit_test
/// (0x00608770), which answers 2; WindowEventSink::left_down (0x0063049c)
/// starts the drag, and each move goes to Window::drag (0x0063032c) until
/// the release. Escape then cancels it.
fn test_popup_drag(harness: &mut Harness) {
	harness.load_save("saves/rome_multiplayer.SAV");
	let mut cx = harness.ui_cx();
	let cx = &mut cx;
	let popup = popup_form(cx);
	let script = cx.ui.script_path.view().to_vec();
	dispatch::start_popup(
		cx,
		popup,
		&script,
		b"EDITORUNIT",
		-1,
		None,
		BasePopup::CANCEL,
		None,
	);
	let choices = BasePopup::choices(cx, popup);
	Dialogs::add_choice(cx, choices, Some(b"Warrior\0"), 0);
	BasePopup::set_position(cx, popup, 200, 200);
	crate::harness::queue_steps(
		"mouse down 260 201; move 300 260; move 340 300; mouse up 340 300; key ESCAPE",
	);
	let result = BasePopup::exec(cx, popup, 0, None);
	let shown = Window::shown(cx, popup) != 0;
	let window = cx.ui.windows.window(popup);
	let record = Record::new()
		.add("result", result)
		.add("left", window.left)
		.add("top", window.top)
		.add("right", window.right)
		.add("bottom", window.bottom)
		.add("shown", shown);
	harness.check_in("window_drag", "0x006094b0", "popup_frame_dragged", record);
}

/// A travelers' report (Console::show_traveler_report, 0x004dd514) shows its
/// summary as a notice with the Culture Advisor's action (0x00585a10) and
/// saves the text parameters (GameInterface::show_advisor_message, 0x0055661d); Escape
/// ends the notice's loop. A popup between fills the parameters again. The
/// players' panel's click (0x00555cc0) restores them (text_params_restore,
/// 0x00555d52) only where the notice's advisor (GameInterface+0x57c) is below 6
/// (0x00555cd8); the GUI's constructor sets 6 (0x00558b36) and the notice
/// leaves it, so the click restores nothing.
fn test_notice_restore(harness: &mut Harness) {
	harness.load_save("saves/benchmark_civ3complete.SAV");
	let screen = harness.ui.console.id;
	let gui = harness.ui.game_interface();
	let me = screen_player(harness);
	let rival = (1..32).find(|&i| {
		i != me
			&& harness.gs.game.active_players & (1u32 << i) != 0
			&& harness.gs.players[me as usize].contact[i as usize] & 1 != 0
	});
	harness.require(rival.is_some(), "The screen player has met a rival");
	let rival = rival.unwrap();
	let wonder = (0..harness.gs.scenario.building_count)
		.find(|&b| scenario::building(&harness.gs, b).characteristics & Building::WONDER != 0);
	harness.require(wonder.is_some(), "The rules have a great wonder");
	let wonder = wonder.unwrap();
	// The player's preference for travelers' reports (0x4000000).
	harness.gs.game.preferences |= 0x400_0000;
	let texts = |h: &Harness, mut r: Record, prefix: &str| {
		for (k, text) in h.es.entered_text[..2].iter().enumerate() {
			r = r.add(
				&format!("{prefix}{k}"),
				String::from_utf8_lossy(text.view()).as_ref(),
			);
		}
		let link = &h.es.text_param_links[0];
		r.add(
			&format!("{prefix}link"),
			String::from_utf8_lossy(link.text.view()).as_ref(),
		)
		.add(&format!("{prefix}target"), link.target)
	};
	harness.queue_input("key ESCAPE");
	Console::show_traveler_report(&mut harness.ui_cx(), screen, rival, wonder);
	let interface = harness.ui.windows.part::<GameInterface>(gui);
	let shown = Record::new()
		.add("rival", rival)
		.add("wonder", wonder)
		.add("notice", interface.notice.is_some())
		.add("notice_shown", interface.notice_shown)
		.add("advisor", interface.notice_advisor)
		.add("has_action", interface.notice_action.is_some());
	let shown = texts(harness, shown, "text");
	harness.check_in(
		"main_gui_show_notice",
		"0x005565b0",
		"travelers_report_notice",
		shown,
	);

	// Another popup's parameters in between.
	text_param_string(&mut harness.es, 0, b"Intervening", -1, -1);
	text_param_string(&mut harness.es, 1, b"Intervening", -1, -1);
	GameInterface::click_players_panel(&mut harness.ui_cx(), gui, 2, 760);
	let interface = harness.ui.windows.part::<GameInterface>(gui);
	let clicked = Record::new()
		.add("notice", interface.notice.is_some())
		.add("notice_shown", interface.notice_shown);
	let advisor = interface.notice_advisor;
	let clicked = texts(harness, clicked, "text").add("advisor", advisor);
	harness.check_in(
		"main_gui_click_players_panel",
		"0x00555cc0",
		"no_advisor_keeps_parameters",
		clicked,
	);
}

pub const TESTS: &[TestEntry] = &[
	rule_test!("engine", "unit_ai_move", "0x004611f0", test_sacrifice_wait),
	rule_test!("engine", "city_read", "0x004bbed0", test_old_founding_date),
	rule_test!("engine", "flavors_read", "0x0052d2c0", test_flavor_counts),
	rule_test!(
		"engine",
		"button_timer_event",
		"0x0060b900",
		test_scroll_arrow_repeat
	),
	rule_test!(
		"engine",
		"sound_mixer_disable",
		"0x005f9480",
		test_effects_channel_off
	),
	rule_test!("engine", "window_hit_frame", "0x00608770", test_popup_drag),
	rule_test!(
		"engine",
		"main_gui_show_notice",
		"0x005565b0",
		test_notice_restore
	),
];
