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
use civ3_game::biq::flavor::Flavors;
use civ3_game::engine::dataio::DataIO;
use civ3_game::game::DateAt;
use civ3_game::map::map::city_at;
use civ3_game::player::Player;
use civ3_game::state::{find_city, find_unit, scenario};
use civ3_game::unit::Unit;
use civ3_ui::controls::Control;
use civ3_ui::dispatch;
use civ3_ui::engine::form::Window;
use civ3_ui::main_screen::{MainGui, MainScreen};
use civ3_ui::popup::Popup;
use civ3_ui::popup::PopupChoices;
use civ3_ui::popup::popup::get_popup_form;
use civ3_ui::scroll_bar::ScrollBar;
use civ3_ui::victory_status::VictoryStatus;

use crate::harness::{Harness, Record, TestEntry, UiHarness, rule_test};

const seed: u32 = 0x2468_ace1;

fn screen_player(h: &Harness) -> i32 {
	let main = h.ui.main_screen.id;
	h.ui.windows.part::<MainScreen>(main).screen_player
}

/// The AI's dispatcher (0x004611f0) gives a unit it may sacrifice state
/// 0x1d through unit_take_order (0x0046126b) where no city is on its tile
/// (0x00461251). unit_ai_can_sacrifice (0x005c32f0) wants an owner other
/// than the barbarians who knows a tech of flag 0x100000 and a unit of
/// another race. In the saved Mesoamerica game the Aztecs know Ritual
/// Sacrifice, the scenario's tech of that flag, and hold a captured Mayan
/// Worker.
fn test_sacrifice_wait(h: &mut Harness) {
	h.load_save("saves/aztecs_captive_worker.SAV");
	let mut captive = None;
	for id in 0..=h.gs.unit_list.last {
		let Some(u) = find_unit(&h.gs, id) else {
			continue;
		};
		let unit = &h.gs.units[u];
		if unit.owner != 0 && h.gs.players[unit.owner as usize].race != unit.race {
			captive = Some(u);
			break;
		}
	}
	h.require(
		captive.is_some(),
		"The saved game has a captured unit of another race",
	);
	let captive = captive.unwrap();
	let owner_id = h.gs.units[captive].owner;
	h.require(
		Player::knows_tech_with_flags(&h.gs, owner_id, 0x100000),
		"The captive's owner knows Ritual Sacrifice",
	);

	// An AI's captive: the capture spawns the taken unit for the winner
	// with the loser's race (0x005b70b3, unit_capture_units). No AI of the
	// save knows Ritual Sacrifice yet, so the first one of another race
	// learns it as research gives it (player_unlock_technology).
	let captive_race = h.gs.units[captive].race;
	let mut ai_id = -1;
	let mut i = 1;
	while i < 32 && ai_id < 0 {
		let bit = 1u32 << i;
		let game = &h.gs.game;
		if game.player_bits & bit != 0
			&& game.human_players & bit == 0
			&& h.gs.players[i as usize].race != captive_race
		{
			ai_id = i;
		}
		i += 1;
	}
	h.require(
		ai_id >= 0,
		"The game has an AI civilization of another race",
	);
	let mut sacrifice = -1;
	let mut t = 0;
	while t < h.gs.scenario.tech_count && sacrifice < 0 {
		if scenario::tech(&h.gs, t).flags & 0x100000 != 0 {
			sacrifice = t;
		}
		t += 1;
	}
	h.require(sacrifice >= 0, "The scenario has a tech of flag 0x100000");
	h.set_game_rng(seed);
	h.set_crt_rng(seed);
	Player::unlock_technology(&mut h.cx(), ai_id, sacrifice, 0, 1, 0);
	h.require(
		Player::knows_tech_with_flags(&h.gs, ai_id, 0x100000),
		"The AI knows Ritual Sacrifice",
	);
	let mut beside = None;
	for id in 0..=h.gs.unit_list.last {
		let Some(u) = find_unit(&h.gs, id) else {
			continue;
		};
		let unit = &h.gs.units[u];
		if unit.owner == ai_id && city_at(&h.gs, unit.x, unit.y).is_none() {
			beside = Some(u);
			break;
		}
	}
	h.require(beside.is_some(), "The AI has a unit outside its cities");
	let beside = beside.unwrap();
	let (x, y) = (h.gs.units[beside].x, h.gs.units[beside].y);
	let r#type = h.gs.units[captive].r#type;
	let field = Player::spawn_unit(&mut h.cx(), ai_id, r#type, x, y, -1, -1, 1, 0, captive_race);
	h.require(
		field.is_some(),
		"The capture's spawn makes the AI's captive in the field",
	);
	let field = field.unwrap();
	h.set_game_rng(seed);
	h.set_crt_rng(seed);
	let id = h.gs.units[field].id;
	let dead = Unit::ai_dispatch(&mut h.cx(), field);
	let after = find_unit(&h.gs, id);
	let mut r = Record::new()
		.add("ai", ai_id)
		.add("dead", dead)
		.add("exists", after.is_some());
	if let Some(after) = after {
		let u = &h.gs.units[after];
		r = r.add("state", u.state).add("x", u.x).add("y", u.y);
	}
	let r = r.hex("rng", h.game_rng()).hex("crt_rng", h.crt_rng());
	h.check_in(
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
fn test_old_founding_date(h: &mut Harness) {
	h.load_save("saves/rome_multiplayer.SAV");
	let mut city = None;
	let mut id = 0;
	while id <= h.gs.city_list.last && city.is_none() {
		city = find_city(&h.gs, id);
		id += 1;
	}
	h.require(city.is_some(), "The saved game has a city");
	let city = city.unwrap();
	let minor = h.gs.save_minor;
	let start = h.gs.scenario.game_setup.start_year;
	for (name, year) in [
		("start_year", start),
		("first_part", start + 1234),
		("later_part", 1500),
		("before_start", start - 50),
	] {
		h.gs.cities[city].old_founding_year = year;
		let mut record_key = city;
		let size = record_key.record_size(&mut h.cx());
		let mut buffer = vec![0u8; size as usize + 16];
		let written = record_key.write(&mut h.cx(), &mut buffer);
		let mut date = DateAt::founded(city);
		let date_size = date.record_size(&mut h.cx());
		let mut date_buffer = vec![0u8; date_size as usize + 16];
		let date_written = date.write(&mut h.cx(), &mut date_buffer);
		h.require(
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
		h.require(once, "The city's record holds its DATE once");
		let at = found.unwrap();
		record.drain(at..at + date_record.len());
		let record_len = record.len();
		// The read's buffer, NUL-terminated as the original's string is.
		record.push(0);
		h.gs.save_minor = 3;
		let read = record_key.read(&mut h.cx(), &record);
		h.gs.save_minor = minor;
		let founded = &h.gs.cities[city].founded;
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
		h.check_in("year_to_turn", "0x005df710", name, r);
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
	let mut r = Record::new().add("count", flavors.count).add("size", size);
	for (i, f) in flavors.flavors.first.iter().enumerate() {
		let relations = (0..f.relation_count as usize)
			.map(|j| f.relations.items()[j].to_string())
			.collect::<Vec<_>>()
			.join(",");
		r = r
			.add(
				&format!("name{i}"),
				String::from_utf8_lossy(f.name.view()).as_ref(),
			)
			.add(&format!("rel{i}"), relations);
	}
	r
}

fn open_flavor_file(h: &Harness, path: &[u8], mode: &[u8]) -> CrtFile {
	let file = fopen(path, mode);
	h.require(file.is_some(), "The test overlay opens the flavour file");
	file.unwrap()
}

fn test_flavor_counts(h: &mut Harness) {
	h.load_save("saves/rome_multiplayer.SAV");
	h.require(
		h.gs.scenario
			.flavors
			.as_deref()
			.is_some_and(|f| f.count == Flavors::default_relation_count),
		"The saved rules have seven flavours",
	);
	let saved_path: &[u8] = br"C:\Civ3\Conquests\rule-flavors-saved.bin";
	let path: &[u8] = br"C:\Civ3\Conquests\rule-flavors.bin";
	// The rules' own flavours, put back after the case: a later fixture's
	// load may keep these rules.
	let mut file = open_flavor_file(h, saved_path, b"w+b");
	h.gs.scenario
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
		Flavors::read(&mut h.cx(), &mut input);
		fclose(input);
	};
	// Six flavours: the erase of the reset's seventh destroys it
	// (flavor_destruct, 0x0052dd45 in flavor_vector_erase).
	read_section(h, 6);
	let r = describe_flavors(h);
	h.check_in(
		"flavor_destruct",
		"0x0052d290",
		"read_six_destroys_seventh",
		r,
	);
	read_section(h, 3);
	let r = describe_flavors(h);
	h.check_in(
		"flavor_vector_erase",
		"0x0052dcc0",
		"read_fewer_than_seven",
		r,
	);
	read_section(h, 9);
	let r = describe_flavors(h);
	h.check_in(
		"flavor_vector_insert",
		"0x0052d900",
		"read_more_than_seven",
		r,
	);
	Flavors::reset(&mut h.cx());
	let r = describe_flavors(h);
	h.check_in("flavor_vector_erase", "0x0052dcc0", "reset_after_nine", r);

	let mut file = open_flavor_file(h, saved_path, b"rb");
	Flavors::read(&mut h.cx(), &mut file);
	fclose(file);
	let r = describe_flavors(h);
	h.check("restored", r);
}

/// A timer's first argument as the integer the original reads.
fn word_integer(word: Word) -> u32 {
	match word {
		Word::Integer(n) => n,
		other => panic!("a timer's argument that is not an integer: {other:?}"),
	}
}

/// The Histograph's ranking page shows its scroll bar (0x00545950, as in
/// the scenario group's VictoryStatus::wheel case). A press held on its
/// down arrow starts the arrow's repeat at its delay (Control::press, a
/// window timer); the first tick, event 1, restarts it at the repeat
/// interval through EngineTimer::set_method (0x0060b9ea in
/// Button::timer_event); later ticks press the arrow again (slot 0x78).
fn test_scroll_arrow_repeat(h: &mut Harness) {
	h.load_save("saves/middle_ages_histograph.SAV");
	let screen = h.ui.victory_status.id;
	h.ui.windows.part_mut::<VictoryStatus>(screen).game_over = 1;
	VictoryStatus::set_up(&mut h.ui_cx(), screen, false);
	let history = &h.gs.history;
	h.require(
		history.first.is_some() && history.last.is_some(),
		"The saved game has a history range",
	);
	let from = history.turns[history.first.unwrap()].turn;
	let to = history.turns[history.last.unwrap()].turn;
	{
		let s = h.ui.windows.part_mut::<VictoryStatus>(screen);
		s.range_from = from;
		s.range_to = to;
	}
	civ3_ui::controls::window::window_open(&mut h.ui_cx(), screen, 0);
	VictoryStatus::on_key(&mut h.ui_cx(), screen, i32::from(b's'), 0x53);
	VictoryStatus::paint(&mut h.ui_cx(), screen);
	let bar = h.ui.windows.part::<VictoryStatus>(screen).scroll_bar.id;
	let shown = Window::shown(&mut h.ui_cx(), bar) != 0;
	h.require(shown, "The ranking scrollbar is shown");
	let arrow = h.ui.windows.part::<ScrollBar>(bar).last.id;
	let record = |h: &Harness| {
		let control = h.ui.windows.part::<Control>(arrow);
		let timer = &control.repeat_timer;
		let s = h.ui.windows.part::<VictoryStatus>(screen);
		Record::new()
			.add("pressed", control.pressed)
			.add("delay", control.repeat_delay)
			.add("interval", control.repeat_interval)
			.add("timer_event", word_integer(timer.first_argument))
			.add("timer_interval", timer.interval)
			.add("thumb", h.ui.windows.part::<ScrollBar>(bar).position)
			.add("top", s.scroll)
	};
	Control::press(&mut h.ui_cx(), arrow, 0, 0);
	let r = record(h);
	h.check_in("button_press", "0x0060b400", "arrow_held", r);
	civ3_ui::controls::Button::timer_event(&mut h.ui_cx(), arrow, 1);
	let r = record(h);
	h.check_in(
		"timer_set_method",
		"0x00620600",
		"first_tick_restarts_repeat",
		r,
	);
	civ3_ui::controls::Button::timer_event(&mut h.ui_cx(), arrow, 2);
	let r = record(h);
	h.check_in(
		"button_timer_event",
		"0x0060b900",
		"repeat_tick_presses_again",
		r,
	);
	Control::button_up(&mut h.ui_cx(), arrow, 0, 0);
	let r = record(h);
	h.check_in("button_release", "0x0060b530", "arrow_released", r);

	dispatch::close(&mut h.ui_cx(), screen);
}

/// Sound Effects ticked again in a cancelled Preferences dialog
/// (AudioPreferences::close_prefs, 0x00588536) disables mixer channel 1.
/// With effects off at start-up the channel is disabled (0x005375ff);
/// ticking the box enables it. SoundDevice::mixer_disable (0x005f9480)
/// unloads each member through slot 0x14 (0x005f94d0). The animations'
/// AMBs that it would release (SoundAmb::unload) are not members here: the
/// rule runner's AMB opens do not leave one in the channel, so its members
/// are the game's waves.
fn test_effects_channel_off(h: &mut Harness) {
	h.load_save("saves/pacific_kamikaze.SAV");
	let wave = SoundDevicePlace::Wave;
	let members = |h: &Harness| {
		let mut n = 0;
		let mut at = h.es.sound_wave_manager.channels[1].first;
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
	let mut r = Record::new().add(
		"disabled_at_load",
		SoundDevice::mixer_disabled(&mut h.es, wave, 1),
	);
	SoundDevice::mixer_enable(&mut h.es, wave, 1);
	r = r
		.add(
			"disabled_ticked",
			SoundDevice::mixer_disabled(&mut h.es, wave, 1),
		)
		.add("members", members(h));
	r = r.add("result", SoundDevice::mixer_disable(&mut h.es, wave, 1));
	r = r
		.add(
			"disabled_after",
			SoundDevice::mixer_disabled(&mut h.es, wave, 1),
		)
		.add("members_after", members(h));
	h.check("effects_channel_disabled", r);
	SoundDevice::mixer_enable(&mut h.es, wave, 1);
}

/// A popup without an owner is made with window style 1 (framed,
/// `civ3_ui::popup::popup`'s popup_show), so a press on its frame hits its
/// caption: Popup::hit_test (0x00613871) asks Window::hit_frame
/// (0x00608770), which answers 2; WindowEventSink::left_down (0x0063049c)
/// starts the drag, and each move goes to Window::drag (0x0063032c) until
/// the release. Escape then cancels it.
fn test_popup_drag(h: &mut Harness) {
	h.load_save("saves/rome_multiplayer.SAV");
	let mut cx = h.ui_cx();
	let cx = &mut cx;
	let popup = get_popup_form(cx);
	let script = cx.ui.script_path.view().to_vec();
	dispatch::set_script_text(
		cx,
		popup,
		&script,
		b"EDITORUNIT",
		-1,
		None,
		Popup::cancel,
		None,
	);
	let choices = Popup::choices(cx, popup);
	PopupChoices::add_choice(cx, choices, Some(b"Warrior\0"), 0);
	Popup::set_position(cx, popup, 200, 200);
	crate::harness::queue_steps(
		"mouse down 260 201; move 300 260; move 340 300; mouse up 340 300; key ESCAPE",
	);
	let result = Popup::show(cx, popup, 0, None);
	let shown = Window::shown(cx, popup) != 0;
	let w = cx.ui.windows.window(popup);
	let r = Record::new()
		.add("result", result)
		.add("left", w.left)
		.add("top", w.top)
		.add("right", w.right)
		.add("bottom", w.bottom)
		.add("shown", shown);
	h.check_in("window_drag", "0x006094b0", "popup_frame_dragged", r);
}

/// A travelers' report (MainScreen::wonder_started, 0x004dd514) shows its
/// summary as a notice with the Culture Advisor's action (0x00585a10) and
/// saves the text parameters (MainGui::show_notice, 0x0055661d); Escape
/// ends the notice's loop. A popup between fills the parameters again. The
/// players' panel's click (0x00555cc0) restores them (text_params_restore,
/// 0x00555d52) only where the notice's advisor (MainGui+0x57c) is below 6
/// (0x00555cd8); the GUI's constructor sets 6 (0x00558b36) and the notice
/// leaves it, so the click restores nothing.
fn test_notice_restore(h: &mut Harness) {
	h.load_save("saves/benchmark_civ3complete.SAV");
	let screen = h.ui.main_screen.id;
	let gui = h.ui.main_gui();
	let me = screen_player(h);
	let mut rival = -1;
	let mut i = 1;
	while i < 32 && rival < 0 {
		if i != me
			&& h.gs.game.player_bits & (1u32 << i) != 0
			&& h.gs.players[me as usize].contact[i as usize] & 1 != 0
		{
			rival = i;
		}
		i += 1;
	}
	h.require(rival > 0, "The screen player has met a rival");
	let mut wonder = -1;
	let mut b = 0;
	while b < h.gs.scenario.building_count && wonder < 0 {
		if scenario::building(&h.gs, b).characteristics & Building::wonder != 0 {
			wonder = b;
		}
		b += 1;
	}
	h.require(wonder >= 0, "The rules have a great wonder");
	// The player's preference for travelers' reports (0x4000000).
	h.gs.game.preferences |= 0x400_0000;
	let texts = |h: &Harness, mut r: Record, prefix: &str| {
		for k in 0..2 {
			r = r.add(
				&format!("{prefix}{k}"),
				String::from_utf8_lossy(h.es.entered_text[k].view()).as_ref(),
			);
		}
		let link = &h.es.text_param_links[0];
		r.add(
			&format!("{prefix}link"),
			String::from_utf8_lossy(link.text.view()).as_ref(),
		)
		.add(&format!("{prefix}target"), link.target)
	};
	h.queue_input("key ESCAPE");
	MainScreen::wonder_started(&mut h.ui_cx(), screen, rival, wonder);
	let g = h.ui.windows.part::<MainGui>(gui);
	let shown = Record::new()
		.add("rival", rival)
		.add("wonder", wonder)
		.add("notice", g.notice.is_some())
		.add("notice_shown", g.notice_shown)
		.add("advisor", g.notice_advisor)
		.add("has_action", g.notice_action.is_some());
	let shown = texts(h, shown, "text");
	h.check_in(
		"main_gui_show_notice",
		"0x005565b0",
		"travelers_report_notice",
		shown,
	);

	// Another popup's parameters in between.
	text_param_string(&mut h.es, 0, b"Intervening", -1, -1);
	text_param_string(&mut h.es, 1, b"Intervening", -1, -1);
	MainGui::click_players_panel(&mut h.ui_cx(), gui, 2, 760);
	let g = h.ui.windows.part::<MainGui>(gui);
	let clicked = Record::new()
		.add("notice", g.notice.is_some())
		.add("notice_shown", g.notice_shown);
	let advisor = g.notice_advisor;
	let clicked = texts(h, clicked, "text").add("advisor", advisor);
	h.check_in(
		"main_gui_click_players_panel",
		"0x00555cc0",
		"no_advisor_keeps_parameters",
		clicked,
	);
}

pub const TESTS: &[TestEntry] = &[
	rule_test!(
		"engine",
		"unit_ai_dispatch",
		"0x004611f0",
		test_sacrifice_wait
	),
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
