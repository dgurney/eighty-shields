//! The multiplayer game's start after the setup screen's Launch: the game
//! and its map made from the setup, the players' records put to their
//! players, and the wait for the other machines; a new multiplayer game's
//! players; and the start's waiting popup's life.

use civ3_base::literals::source::{str_latest_save, str_none, str_start_loc_error};
use civ3_engine::regions::WindowId;
use civ3_game::biq::civilization::Civilization;
use civ3_game::game::clamp_int;
use civ3_game::map::Map;
use civ3_game::net::message::MessageKind;
use civ3_game::net::mp_player;
use civ3_game::net::multiplayer::{is_multiplayer, is_multiplayer_host};
use civ3_game::player::{CustomText, Player};
use civ3_game::scenario::Scenario;
use civ3_window::input;

use crate::controls::window::{window_open, window_refresh};
use crate::engine::form::{Form, Window};
use crate::game_popup::MpWaitingPopup;
use crate::main::main_screen_view::input_resume;
use crate::main_screen::{MainGui, MainScreen};
use crate::map_view::MapView;
use crate::mp::mp_setup_session::mp_sort_player_records;
use crate::mp::{human_leader, local_slot, set_vtables};
use crate::mp_setup_screen::MpSession;
use crate::popup::{GamePopup, Popup};
use crate::state::UiCx;

civ3_base::string!(str_waiting_for_session = b"WAITINGFORSESSION");

/// A map index's tile: its row, and its column of the row's half-width,
/// shifted by the row's parity, as the map's x of a diamond.
fn tile_of(cx: &UiCx<'_>, index: i32) -> (i32, i32) {
	let i = index & 0xffff;
	let half = cx.gs.scenario.map.width >> 1;
	let y = i / half;
	let x = i % half * 2 + (y & 1);
	(x, y)
}

/// Whether the player's id is among the game's players.
fn in_game(cx: &UiCx<'_>, player: i32) -> bool {
	let id = cx.gs.players[player as usize].id as u32;
	(cx.gs.game.player_bits >> (id & 31)) & 1 != 0
}

/// The scenario's leader `k`, none outside its leaders.
fn leader_at<'a>(cx: &'a UiCx<'_>, k: i32) -> Option<&'a civ3_game::biq::leader::Leader> {
	let leaders = cx.gs.scenario.leaders.as_ref()?;
	usize::try_from(k).ok().and_then(|k| leaders.get(k))
}

fn bit(k: i32) -> u32 {
	1u32 << (k as u32 & 31)
}

fn main_screen<'a>(cx: &'a mut UiCx<'_>) -> &'a mut MainScreen {
	let main = cx.ui.main_screen.id;
	cx.ui.windows.part_mut::<MainScreen>(main)
}

/// The main screen opened on the game: the turn window, the screen
/// cleared, the interface started and the map laid out.
fn open_main_screen(cx: &mut UiCx<'_>) {
	let turn = cx.ui.turn_window();
	window_open(cx, turn, 0);
	let main = cx.ui.main_screen.id;
	Form::clear(cx, main, 0x80000000);
	let gui = cx.ui.main_gui();
	MainGui::start(cx, gui);
	MapView::lay_out(cx, gui, -1, -1, 1);
	MapView::update(cx, gui);
}

/// A new game's settings from the setup: the game's limits and victory
/// conditions (0 for each of the first ones its default), and the map's
/// generation, or a scenario's map set up with the records'
/// civilizations.
fn set_up_new_game(cx: &mut UiCx<'_>) {
	cx.gs.mp_object.clock_started = 0;
	cx.gs.mp_object.clock = 0;
	cx.gs.game.human_players = 0;
	let mut humans = 0u32;
	for k in 1..=mp_player::machines {
		let r = cx.ui.net.record(k);
		if r.civ != -1 && r.kind == mp_player::remote {
			humans |= bit(r.slot);
		}
	}
	cx.gs.game.human_players = humans;
	let played = (1..=mp_player::machines)
		.filter(|&k| {
			let kind = cx.ui.net.record(k).kind;
			kind == mp_player::remote || kind == mp_player::ai
		})
		.count() as i32;
	cx.gs.scenario.map.civ_count = clamp_int(played, 1, 0x1f);
	if cx.gs.scenario.sections_loaded[1] == 0 {
		civ3_game::new_game::reset(&mut cx.rules());
		let setup = cx.ui.net.mp_setup.clone();
		let size_index = clamp_int(setup.world_size, 0, 4);
		cx.gs.scenario.map.world.world_size = size_index;
		let (width, height, distance) = {
			let size = civ3_game::state::scenario::record(&cx.gs.scenario.world_sizes, size_index);
			(size.width, size.height, size.civ_distance)
		};
		let map = &mut cx.gs.scenario.map;
		map.width = clamp_int(width, 0x10, 0x16a) & !1;
		map.height = clamp_int(height, 0x10, 0x16a) & !1;
		map.civ_distance = clamp_int(distance, 1, 0x16a);
		map.world.aridity = clamp_int(setup.aridity, 0, 3);
		map.world.chosen_barbarian_activity = clamp_int(setup.barbarians, -1, 4);
		map.world.ocean_coverage = clamp_int(setup.ocean_coverage, 0, 4);
		map.world.age = clamp_int(setup.age, 0, 3);
		map.world.landmass = clamp_int(setup.landmass, 0, 3);
		map.world.temperature = clamp_int(setup.temperature, 0, 3);
		// The records with a civilization chosen that the civilization's
		// trait 7 (seafaring) has.
		let mut chosen = 0;
		for k in 1..=mp_player::machines {
			let (kind, civ) = {
				let r = cx.ui.net.record(k);
				(r.kind, r.civ)
			};
			if kind == mp_player::open
				|| kind == mp_player::closed
				|| civ <= 0
				|| civ >= cx.gs.scenario.civilization_count
			{
				continue;
			}
			let record = civ3_game::state::scenario::civilization(cx.gs, civ);
			if record.has_trait(Civilization::seafaring as i32) as u8 != 0 {
				chosen += 1;
			}
		}
		Map::prepare_generation(&mut cx.rules());
		Map::generate_world(&mut cx.rules(), setup.seed as i32, chosen);
		return;
	}
	// A scenario's map: its start locations given to the played records'
	// civilizations, a random one as -2.
	let count = played;
	let mut civs = [-1i32; 32];
	for i in 0..count {
		let civ = cx.ui.net.record(i as u32 + 1).civ;
		civs[i as usize] = if civ >= cx.gs.scenario.civilization_count {
			-2
		} else {
			civ
		};
	}
	Map::set_up_scenario(&mut cx.rules(), count, &mut civs);
	for i in 0..count {
		let civ = civs[i as usize];
		let random = cx.gs.scenario.civilization_count;
		cx.ui.net.record_mut(i as u32 + 1).civ = if civ == -2 { random } else { civ };
	}
}

/// The new game's players set up from the records, and each host's
/// player's start seen: its units' sight and the tiles about its start.
fn start_new_game(cx: &mut UiCx<'_>, host_count: i32) {
	set_up_new_game(cx);
	let local = local_slot(cx);
	main_screen(cx).screen_player = local;
	mp_start_players(cx);
	let screen = main_screen(cx).screen_player;
	let era = cx.gs.players[screen as usize].era;
	civ3_game::audio_policy::initialize_map_music(&mut cx.rules(), screen as u32, era as u32, 1);
	for k in 1..=mp_player::machines {
		let r = cx.ui.net.record(k);
		if r.id != 0 {
			let repeat = r.repeat_unit_production;
			cx.gs.players[k as usize].repeat_unit_production = repeat;
		}
	}
	for p in 1..host_count + 1 {
		Player::refresh_unit_sight(&mut cx.rules(), p);
		if p == main_screen(cx).screen_player {
			crate::main::main_screen_view::request_redraw(cx.ui);
			let gui = cx.ui.main_gui();
			window_refresh(cx, gui);
		}
		let start = cx.gs.scenario.map.start_locations[p as usize];
		if start < 0 {
			continue;
		}
		let (x, y) = tile_of(cx, start);
		for n in 0..0x15 {
			let (mut dx, mut dy) = (0, 0);
			civ3_game::map::map::neighbor_offset(n, &mut dx, &mut dy);
			let map = &cx.gs.scenario.map;
			let (wraps, width, height) = (map.wrap_flags, map.width, map.height);
			let mut nx = dx + x;
			if wraps & Map::wraps_x != 0 {
				if nx < 0 {
					nx += width;
				} else if nx >= width {
					nx -= width;
				}
			}
			let mut ny = dy + y;
			if wraps & Map::wraps_y != 0 {
				if ny < 0 {
					ny += height;
				} else if ny >= height {
					ny -= height;
				}
			}
			// The original keeps the low 16 bits of each, so a tile off the
			// map's top or left is past its end.
			nx &= 0xffff;
			ny &= 0xffff;
			if nx < width && ny < height {
				Player::reveal_tile(&mut cx.rules(), p, nx, ny);
			}
		}
	}
	// The records' players: each machine's record its own index (and its
	// slot) in a new game of its own, else its slot for its player.
	let screen = cx.ui.mp_session.id;
	let (sends_scenario, from_save) = {
		let s = cx.ui.windows.part::<MpSession>(screen);
		(s.sends_scenario, s.from_save)
	};
	if (sends_scenario == 0 || cx.ui.net.mp_setup.game_kind == 3) && from_save == 0 {
		for k in 1..=mp_player::machines {
			let r = cx.ui.net.record_mut(k);
			if r.id == 0 {
				continue;
			}
			r.player = k as i32;
			r.slot = k as i32;
		}
	} else {
		for k in 1..=mp_player::machines {
			let r = cx.ui.net.record_mut(k);
			if r.id != 0 {
				r.player = r.slot;
			}
		}
	}
}

/// A saved game's start: the screen player this machine's record's, the
/// people's players, the records' names the players' leaders', the main
/// screen opened, and the players out of the game that no AI's record
/// keeps checked for their elimination.
fn start_saved_game(cx: &mut UiCx<'_>) {
	let local = local_slot(cx);
	cx.gs.game.random.state = cx.ui.net.mp_setup.seed;
	cx.gs.game.human_players = 0;
	let player = cx.ui.net.record(local as u32).player;
	main_screen(cx).screen_player = player;
	let mut humans = 0u32;
	for k in 1..=mp_player::machines {
		let r = cx.ui.net.record(k);
		if r.kind == mp_player::remote {
			humans |= bit(r.player);
		}
	}
	cx.gs.game.human_players = humans;
	for k in 1..=mp_player::machines {
		let player = cx.ui.net.record(k).player;
		if !in_game(cx, player) {
			continue;
		}
		let name = Player::leader_name(&mut cx.rules(), player);
		cx.ui
			.net
			.record_mut(k)
			.name
			.assign(civ3_base::text::cstr::view(&name));
		if k as i32 == local_slot(cx) {
			let name = cx.ui.net.record(k).name.view().to_vec();
			crate::net::layer::set_player_name(cx, &name);
		}
	}
	open_main_screen(cx);
	for i in 0..32 {
		let id = cx.gs.players[i as usize].id;
		let bits = cx.gs.game.player_bits;
		let humans = cx.gs.game.human_players;
		if (bits >> (id as u32 & 31)) & 1 == 0 || id == 0 || (humans >> (id as u32 & 31)) & 1 != 0 {
			continue;
		}
		if cx.ui.net.mp_setup.game_type != 2 {
			let kept = (1..=mp_player::machines).any(|k| {
				let r = cx.ui.net.record(k);
				r.player == i && r.kind == mp_player::ai
			});
			if kept {
				continue;
			}
		}
		Player::check_elimination(&mut cx.rules(), i, -1, 0, true);
	}
	let main = cx.ui.main_screen.id;
	MainScreen::select_unit(cx, main, None, 0);
}

/// The game's start after Launch (0x00494630), its two arguments unread: a
/// new game made from the setup (its rules and limits, its map, its
/// players, each host's start seen) or a saved one's players taken; then
/// the wait for the other machines under a popup, and the turns started.
/// 1 unless the game is to quit.
pub fn mp_setup_screen(cx: &mut UiCx<'_>, unused_a: i32, unused_b: i32) -> u32 {
	let screen = cx.ui.mp_session.id;
	input_resume(cx);
	let (from_save, sends_scenario) = {
		let s = cx.ui.windows.part::<MpSession>(screen);
		(s.from_save != 0, s.sends_scenario != 0)
	};
	if !from_save && !sends_scenario {
		for k in 1..=mp_player::machines {
			cx.ui.net.record_mut(k).player = k as i32;
		}
	}
	if cx.ui.net.mp_setup.game_kind == 0 {
		Scenario::load_default(&mut cx.rules(), false);
		civ3_game::new_game::reset(&mut cx.rules());
		cx.gs.scenario.map.civ_count = clamp_int(8, 1, 0x1f);
	}
	if !from_save {
		// The setup's limits and victory conditions, each of the first 0
		// for its default.
		let setup = cx.ui.net.mp_setup.clone();
		let game = &mut cx.gs.game;
		game.difficulty = setup.difficulty;
		game.flags = setup.rules;
		game.turn_limit = clamp_int(
			if setup.turn_limit == 0 {
				540
			} else {
				setup.turn_limit
			},
			1,
			1000,
		);
		game.victory_point_limit = if setup.victory_points == 0 {
			50000
		} else {
			setup.victory_points
		};
		game.time_limit = if setup.time_limit != 0 {
			(setup.time_limit as u32).wrapping_mul(60000)
		} else {
			0
		};
		let or_default = |v: i32, d: i32| if v == 0 { d } else { v };
		let victory = &mut game.unknown_340;
		victory[0] = or_default(setup.victory[0], 1);
		victory[1] = or_default(setup.victory[1], 20000);
		victory[2] = or_default(setup.victory[2], 100000);
		victory[3] = or_default(setup.victory[3], 66);
		victory[4] = or_default(setup.victory[4], 66);
		victory[5..11].copy_from_slice(&setup.victory[5..11]);
		game.gold_for_capture = setup.gold_for_capture;
		game.aggression = setup.aggression;
	}
	let host_count = cx.ui.net.mp_setup.machine_count;
	mp_sort_player_records(cx);
	cx.gs.game.random.state = cx.ui.net.mp_setup.seed;
	if from_save {
		start_saved_game(cx);
	} else {
		start_new_game(cx, host_count);
	}

	// The wait for the other machines, under the popup that says so, which
	// the original constructs inline in its frame.
	cx.gs.mp_object.unknown_1c = 0;
	let popup = cx.ui.windows.make::<MpWaitingPopup>(cx.es).id;
	MpWaitingPopup::construct(cx, popup);
	let quits = wait_for_session(cx, popup, from_save);
	MpWaitingPopup::destruct(cx, popup);
	cx.ui.windows.free(cx.es, popup);
	quits
}

/// The rest of the start, under the waiting popup `popup`.
fn wait_for_session(cx: &mut UiCx<'_>, popup: WindowId, from_save: bool) -> u32 {
	let script = cx.ui.script_path.view().to_vec();
	crate::dispatch::set_script_text(
		cx,
		popup,
		&script,
		str_waiting_for_session.get(),
		-1,
		None,
		0,
		None,
	);
	Popup::set_flags(cx, popup, 0x16040);
	Popup::show(cx, popup, 0, None);
	let main = cx.ui.main_screen.id;
	MainScreen::start_turns(cx, main);
	let advisors = cx.ui.advisors.id;
	MapView::lay_out(cx, advisors, 0x12c, 0x91, 1);
	// The view on this machine's start, or its current unit (the flag just
	// cleared, the screen player's start).
	let local = local_slot(cx);
	let start = cx.gs.scenario.map.start_locations[local as usize];
	let (x, y) = tile_of(cx, start);
	if !from_save {
		open_main_screen(cx);
	}
	let unit = main_screen(cx).current_unit_holder.current_unit;
	if let Some(unit) = unit {
		let (ux, uy) = {
			let u = &cx.gs.units[unit];
			(u.x, u.y)
		};
		MainScreen::center_on(cx, main, ux, uy, 0, 0, 0);
	} else {
		MainScreen::center_on(cx, main, x & 0xffff, y & 0xffff, 0, 0, 0);
	}
	let visible = cx.gs.scenario.game_setup.map_visible != 0;
	Map::reveal(&mut cx.rules(), visible);
	if cx.gs.scenario.sections_loaded[1] != 0 && !from_save {
		Map::place_scenario_things(&mut cx.rules());
		let gui = cx.ui.main_gui();
		let progress = cx.ui.windows.part::<MainGui>(gui).progress.id;
		let busy = cx.ui.windows.part::<MainGui>(gui).progress_open;
		if busy != 0 || Window::shown(cx, progress) != 0 {
			let cursor = cx.ui.windows.part::<MainGui>(gui).saved_cursor;
			input::set_cursor(cursor);
			cx.ui.windows.part_mut::<MainGui>(gui).progress_open = 0;
		}
		Form::reset_form(cx, progress);
	}
	let tile_count = cx.gs.scenario.map.tile_count;
	cx.gs.mp_object.battle_tiles = Some(vec![0; tile_count as u32 as usize]);
	// A client tells the host it waits; the host waits for each client's
	// go, then tells them all, and the game runs.
	let send_go = |cx: &mut UiCx<'_>, to: u32, player: i32| {
		let mut go = crate::net::setup_screen_messages::GoMessage::default();
		crate::net::message::make(cx, &mut go.head, MessageKind::go, 0x34, 0, 0);
		go.player = player;
		let body = go.player.to_le_bytes();
		crate::net::layer_state::message_send(cx, to as i32, &mut go.head, &body, 8);
	};
	if !is_multiplayer_host(cx.gs) {
		let local = local_slot(cx);
		send_go(cx, !0, local);
	}
	loop {
		let waiting = if is_multiplayer_host(cx.gs) {
			cx.ui.net.mp_players_state.gos < cx.ui.net.mp_setup.machine_count - 1
		} else {
			cx.gs.mp_object.running == 0
		};
		if !waiting {
			break;
		}
		if is_multiplayer(cx.gs) {
			crate::net::departures::departures_handle(cx);
			if is_multiplayer_host(cx.gs) {
				crate::net::poll::host_poll(cx);
			}
			crate::net::poll::game_poll(cx);
			crate::engine::window::message_pump::pump_messages_step(cx);
		}
		crate::engine::window::message_pump::pump_frame(cx);
	}
	if is_multiplayer_host(cx.gs) {
		let local = local_slot(cx);
		send_go(cx, 0, local);
		let now = civ3_core::timer::milliseconds;
		cx.ui.net.mp_players_state.started_at = now();
		crate::net::state::clear_slots(&mut cx.ui.net);
		let object = &mut cx.gs.mp_object;
		object.running = 1;
		object.go_at = now();
		object.step_began = now();
	}
	main_screen(cx).turn_waiting = 1;
	input_resume(cx);
	crate::animator_state::Animator::collect_units(cx);
	Popup::reset_popup(cx, popup);
	u32::from(cx.gs.quit_game == 0)
}

/// A new multiplayer game's players (0x005a1b20): the game reset, the
/// records' custom names, civilizations (random ones drawn), start
/// locations by the sea, colours, a scenario's alliances and embassies.
/// This machine's player is to take civ3remaster.ini's starting rates once
/// the game runs.
pub fn mp_start_players(cx: &mut UiCx<'_>) {
	let played = |kind: i32| kind == mp_player::remote || kind == mp_player::ai;
	let civ_count = |cx: &UiCx<'_>| cx.gs.scenario.civilization_count;
	let start = |cx: &UiCx<'_>, k: i32| cx.gs.scenario.map.start_locations[k as usize];
	// The busy cursor while it works.
	let old_cursor = input::cursor();
	input::set_cursor(input::cursor::WAIT);
	civ3_game::game_start::save_version_reset(cx.gs);
	let mut taken = [false; 32];
	let count = (1..=mp_player::machines)
		.filter(|&k| played(cx.ui.net.record(k).kind))
		.count() as i32;
	civ3_game::new_game::reset(&mut cx.rules());
	cx.ui.start_rates_pending = bit(cx.ui.screen_player());
	cx.gs.game.is_offline_mp = 0;
	cx.gs.game.is_pbem = 0;
	civ3_game::save::save::remove_autosaves(&mut cx.rules());
	civ3_game::prefs::write_string(cx.gs, str_latest_save.get(), str_none.get());
	for p in 0..Player::count as i32 {
		Player::start(&mut cx.rules(), p, -1);
	}
	cx.gs.game.races |= 1;
	cx.gs.game.player_bits |= 1;
	Player::start(&mut cx.rules(), 0, 0);
	// The records' custom names given to their players: the hosts' and the
	// AI's (only the hosts' in a game of type 2) with a start location; a
	// host without one is told so.
	for k in 1..=mp_player::machines as i32 {
		let r = cx.ui.net.record(k as u32).clone();
		if r.kind == mp_player::closed || r.kind == mp_player::open {
			continue;
		}
		if cx.ui.net.mp_setup.game_type == 2 && r.kind != mp_player::remote {
			continue;
		}
		if start(cx, k) < 0 {
			if r.kind == mp_player::remote {
				crate::popup::error_message::error_message(cx, str_start_loc_error.get(), 1);
			}
			continue;
		}
		let p = &mut cx.gs.players[k as usize];
		let take = |p: &mut Player, from: &[u8], into: CustomText| {
			if civ3_base::text::cstr::view(from) == str_none.get() {
				return false;
			}
			p.copy_custom_text(into, civ3_base::text::cstr::view(from));
			true
		};
		take(p, r.adjective.view(), CustomText::adjective);
		take(p, r.formal_name.view(), CustomText::formal_name);
		if take(p, r.name.view(), CustomText::leader_name) {
			p.custom_gender = r.gender;
		}
		take(p, r.noun.view(), CustomText::noun);
		take(p, r.title.view(), CustomText::leader_title);
	}
	let mut humans = cx.gs.game.human_players;
	for k in 1..=mp_player::machines as i32 {
		if cx.ui.net.record(k as u32).kind == mp_player::remote {
			humans |= bit(k);
		}
	}
	cx.gs.game.human_players = humans;
	// The civilizations chosen, then a random one for each played record of
	// random: of a culture whose players share a landmass with it where the
	// culturally linked starts are on, else any not yet in play.
	let mut races = cx.gs.game.races;
	for i in 1..=count {
		let civ = cx.ui.net.record(i as u32).civ;
		if taken[i as usize] || start(cx, i) < 0 || civ >= civ_count(cx) {
			continue;
		}
		taken[i as usize] = true;
		races |= bit(civ);
	}
	cx.gs.game.races = races;
	let random_civ = |cx: &mut UiCx<'_>, fits: &dyn Fn(&UiCx<'_>, i32) -> bool| -> i32 {
		let n = civ_count(cx);
		let from = (cx.gs.game.random.draw((n - 1) as u32) as u32 & 0xffff) as i32;
		for j in 1..civ_count(cx) {
			let civ = (j + from) % (civ_count(cx) - 1) + 1;
			if !cx.gs.scenario.game_setup.is_playable(civ) {
				continue;
			}
			if civ3_game::state::scenario::civilization(cx.gs, civ).in_play(cx.gs) != 0 {
				continue;
			}
			if fits(cx, civ) {
				return civ;
			}
		}
		-1
	};
	for i in 1..=count {
		let r = cx.ui.net.record(i as u32).clone();
		if !played(r.kind) || start(cx, i) < 0 || r.civ < civ_count(cx) {
			continue;
		}
		let mut civ = -1;
		if cx.gs.game.flags & 0x40 != 0 {
			let linked = |cx: &UiCx<'_>, candidate: i32| {
				for m in 1..=count {
					if m == i || !taken[m as usize] {
						continue;
					}
					let theirs = cx.ui.net.record(m as u32).civ;
					let group = |civ: i32| {
						civ3_game::state::scenario::civilization(cx.gs, civ).culture_group
					};
					if group(theirs) != group(candidate) {
						continue;
					}
					let map = &cx.gs.scenario.map;
					let here = map.tile(cx.gs, start(cx, i));
					let there = map.tile(cx.gs, start(cx, m));
					let theirs = cx.gs.tiles[there].get_landmass();
					if cx.gs.tiles[here].get_landmass() == theirs {
						return true;
					}
				}
				false
			};
			civ = random_civ(cx, &linked);
		}
		if civ < 0 {
			civ = random_civ(cx, &|_, _| true);
		}
		if civ >= 0 {
			cx.ui.net.record_mut(i as u32).civ = civ;
			cx.gs.game.races |= bit(civ);
			taken[i as usize] = true;
			continue;
		}
		// None left: the record has none, and a host's machine is listed
		// as left the game. (The original's trace of it, a call of an empty
		// function, is left out.)
		cx.ui.net.record_mut(i as u32).civ = -1;
		if r.kind != mp_player::remote {
			continue;
		}
		// mp_slot_add, inlined.
		crate::net::layer_state::slot_add(cx, r.name.view(), r.id, 0);
	}
	// The starts by a sea of more than 20 tiles; without the scenario's own
	// start locations, the coastal civilizations' (trait 7, seafaring)
	// hosts', then their AI's, starts moved to them.
	let mut coastal = [false; 32];
	for p in 1..32 {
		if start(cx, p) < 0 {
			continue;
		}
		let (x, y) = tile_of(cx, start(cx, p));
		let sea = Map::largest_adjacent_sea(cx.gs, x & 0xffff, y & 0xffff);
		if sea == -1 {
			continue;
		}
		let continent = cx
			.gs
			.scenario
			.map
			.continents
			.as_ref()
			.expect("the map's continents")[sea as usize];
		if cx.gs.continents[continent].tile_count > 0x14 {
			coastal[p as usize] = true;
		}
	}
	let seafaring = |cx: &UiCx<'_>, k: i32| {
		let civ = cx.ui.net.record(k as u32).civ;
		civ != 0
			&& civ != -1
			&& civ3_game::state::scenario::civilization(cx.gs, civ)
				.has_trait(Civilization::seafaring as i32) as u8
				!= 0
	};
	if cx.gs.scenario.start_location_count == 0 {
		for i in 1..=count {
			let kind = cx.ui.net.record(i as u32).kind;
			if kind == mp_player::remote
				&& seafaring(cx, i)
				&& start(cx, i) >= 0
				&& coastal[i as usize]
			{
				coastal[i as usize] = false;
			}
		}
		for i in 1..=count {
			let kind = cx.ui.net.record(i as u32).kind;
			if !played(kind) || !seafaring(cx, i) || start(cx, i) < 0 {
				continue;
			}
			if coastal[i as usize] {
				coastal[i as usize] = false;
				continue;
			}
			for m in 1..=8 {
				if !coastal[m as usize] {
					continue;
				}
				let held = start(cx, m);
				let starts = &mut cx.gs.scenario.map.start_locations;
				starts[m as usize] = starts[i as usize];
				starts[i as usize] = held;
				coastal[m as usize] = false;
				break;
			}
		}
	}
	for i in 1..=count {
		let civ = cx.ui.net.record(i as u32).civ;
		if !taken[i as usize] || start(cx, i) < 0 || civ >= civ_count(cx) {
			continue;
		}
		cx.gs.game.player_bits |= bit(i);
		Player::start(&mut cx.rules(), i, civ);
	}
	cx.gs.game.last_player = cx.gs.game.player_bits.count_ones() as i32 - 1;
	// The players' colours: a scenario's leaders' own, then each
	// civilization's default, else its unique one (or the default holder's
	// trade), else the first left.
	let (mut used, mut doubled, mut left, mut assigned) = (0u32, 0u32, 0u32, 0u32);
	fn race_of<'a>(cx: &'a UiCx<'_>, p: i32) -> &'a Civilization {
		civ3_game::state::scenario::civilization(cx.gs, cx.gs.players[p as usize].race)
	}
	if human_leader(cx) {
		for p in 1..=count {
			// A leader past the scenario's has no colour of its own.
			let Some((custom, colour)) = leader_at(cx, p - 1).map(|l| (l.custom_civ_data, l.color))
			else {
				continue;
			};
			if custom == 0 {
				continue;
			}
			if used & bit(colour) != 0 {
				continue;
			}
			cx.gs.players[p as usize].colour = colour;
			assigned |= bit(p);
			used |= bit(colour);
		}
	}
	for p in 0..=count {
		if assigned & bit(p) != 0 {
			continue;
		}
		let colour = race_of(cx, p).default_colour;
		if used & bit(colour) != 0 {
			doubled |= bit(p);
		} else {
			used |= bit(colour);
			cx.gs.players[p as usize].colour = colour;
		}
	}
	if doubled != 0 {
		for p in 0..=count {
			if doubled & bit(p) == 0 {
				continue;
			}
			let (unique, default) = {
				let civ = race_of(cx, p);
				(civ.unique_colour, civ.default_colour)
			};
			if used & bit(unique) == 0 {
				cx.gs.players[p as usize].colour = unique;
				used |= bit(unique);
				continue;
			}
			let mut q = 0;
			if p > 0 {
				while q < p {
					if doubled & bit(q) == 0 && cx.gs.players[q as usize].colour == default {
						break;
					}
					q += 1;
				}
			}
			let theirs = race_of(cx, q).unique_colour;
			if used & bit(theirs) != 0 || assigned & bit(q) != 0 {
				left |= bit(p);
				continue;
			}
			cx.gs.players[p as usize].colour = unique;
			cx.gs.players[q as usize].colour = race_of(cx, q).unique_colour;
			used |= bit(cx.gs.players[q as usize].colour);
		}
		if left != 0 {
			for p in 0..=count {
				if left & bit(p) == 0 {
					continue;
				}
				for colour in 0..32 {
					if used & bit(colour) != 0 {
						continue;
					}
					left &= !bit(p);
					cx.gs.players[p as usize].colour = colour;
					used |= bit(colour);
					break;
				}
			}
		}
	}
	// The scenario's alliances: allies in contact with a pact, alliances at
	// war at war.
	for p in 0..=count {
		if cx.gs.scenario.game_setup.playable_civ_count <= 0 {
			break;
		}
		let race = cx.gs.players[p as usize].race;
		let mine = cx.gs.scenario.game_setup.civ_alliance(race);
		if mine == 0 {
			continue;
		}
		for q in 0..=count {
			if q == p {
				continue;
			}
			let theirs_race = cx.gs.players[q as usize].race;
			let theirs = cx.gs.scenario.game_setup.civ_alliance(theirs_race);
			let wars = cx.gs.scenario.game_setup.alliance_wars[mine as usize][theirs as usize];
			let me = &mut cx.gs.players[p as usize];
			let q = q as usize;
			if mine == theirs {
				me.treaties[q] |= 4;
				me.contact[q] |= 1;
				me.contact[q] |= 2;
			} else if wars != 0 {
				me.relations[q][0] += 1;
				me.at_war[q] = 1;
				me.contact[q] |= 1;
				me.unknown_bb0[q] = 1000000;
				me.lists[q].clear();
				me.unknown_cb0[q] += 0x78;
			}
		}
	}
	// A scenario's leaders of starting embassies: each pair of them in
	// contact with embassies.
	if human_leader(cx) {
		// The barbarians' leader, the one before the first, has none, nor
		// has one past the scenario's.
		let embassies = |cx: &UiCx<'_>, k: i32| {
			let mut id = cx.gs.players[k as usize].id;
			if id >= 0 {
				id -= 1;
			}
			leader_at(cx, id).is_some_and(|l| l.start_embassies != 0)
		};
		for p in 0..=count {
			if cx.gs.scenario.game_setup.playable_civ_count <= 0 {
				break;
			}
			if !embassies(cx, p) {
				continue;
			}
			for q in 0..=count {
				if q == p || !embassies(cx, q) {
					continue;
				}
				cx.gs.players[q as usize].contact[p as usize] |= 1;
				Player::establish_embassy(&mut cx.rules(), q, p);
				Player::establish_embassy(&mut cx.rules(), p, q);
			}
		}
	}
	if cx.ui.net.mp_setup.game_kind == 1 {
		cx.gs.scenario.game_setup.unknown_1a72 = 1;
	}
	input::set_cursor(old_cursor);
}

fn vtables(cx: &mut UiCx<'_>, id: WindowId) {
	set_vtables(
		cx,
		id,
		civ3_base::vtable!(mp_waiting_popup_vtable),
		civ3_base::vtable!(mp_waiting_popup_part_vtable),
	);
}

impl MpWaitingPopup {
	/// Its constructor, which the start's frame runs: the game popup's,
	/// then its vtables.
	pub fn construct(cx: &mut UiCx<'_>, id: WindowId) {
		GamePopup::construct(cx, id);
		vtables(cx, id);
	}

	/// Its destructor (0x00495870): its vtables, then the game popup's, as
	/// Popup's inlines its members.
	pub fn destruct(cx: &mut UiCx<'_>, id: WindowId) {
		vtables(cx, id);
		GamePopup::destruct(cx, id);
	}
}

/// The start's waiting popup's deleting destructor (0x00495a50): the
/// destructor, and the storage freed where `flags` has 1.
pub fn mp_waiting_popup_delete(cx: &mut UiCx<'_>, id: WindowId, flags: i32) -> WindowId {
	MpWaitingPopup::destruct(cx, id);
	if flags & 1 != 0 {
		cx.ui.windows.free(cx.es, id);
	}
	id
}

/// The same from its surface part (0x00495f70, Form::surface_at into it).
pub fn mp_waiting_popup_surface_delete(cx: &mut UiCx<'_>, id: WindowId, flags: i32) -> WindowId {
	mp_waiting_popup_delete(cx, id, flags)
}
