//! Checks multiplayer lobby filtering, sorting, and screen rendering on a
//! committed save against an expected line count and FNV-1a 64 digest.
//!
//! Covers lobby filtering of 48 games across 256 filter combinations, sorting
//! sparse game lists by every column ascending and descending, and pixel
//! digests of 1024x768 16-bit white-cleared surfaces (using 14-point Ahem
//! fonts and empty sprites) for the filters dialog, LAN/GameSpy lobby text,
//! game list, chat, joining/waiting/GameSpy popups, and setup screen frame,
//! rules, numbers, settings, and messages. Skipped without `CIV3_DIR`;
//! `CIV3R_MP_TEXT` optionally writes the generated text to a file.

use civ3_core::hash::{FNV_BASIS, fnv1a64};
use civ3_engine::drawing::FontFamily;
use civ3_engine::pcx::{BufferOwner, with_surface_pixels};
use civ3_engine::regions::{UiRect, WindowId};
use civ3_game::net::mp_player::{self, PlayerData};
use civ3_jgl::graphsy::JglSystem;

use crate::engine::form::SurfaceAt;
use crate::gamespy_connecting::GameSpyWindow;
use crate::main_screen::Console;
use crate::mp_filters::FiltersWindow;
use crate::mp_joining::ConnectionWindow;
use crate::mp_lobby::{MpGame, NetLobbyWindow};
use crate::mp_setup_screen::NetSetupWindow;
use crate::mp_waiting::LinkLossWindow;
use crate::net::mp_setup;
use crate::state::{InterfaceState, UiCx};

/// The committed save `file` loaded as the rules harness loads it, in a scratch
/// overlay, then `run` on its states with the interface's.
fn with_save<T>(
	install: &std::path::Path,
	file: &str,
	run: impl FnOnce(&mut UiCx<'_>, &std::path::Path) -> T,
) -> T {
	let saves = std::path::Path::new(env!("CARGO_MANIFEST_DIR")).join("../../saves");
	let scratch = civ3_game::testing::load::Scratch::new(&format!("mp-{file}"));
	let conquests = scratch.path().join("Conquests");
	let folder = conquests.join("Saves").join("RuleTest");
	std::fs::create_dir_all(&folder).unwrap();
	std::fs::write(
		conquests.join("conquests.ini"),
		b"[Conquests]\r\nNoSound=1\r\nNoForceFeedback=1\r\nNoAIPatrol=1\r\n",
	)
	.unwrap();
	std::fs::copy(saves.join(file), folder.join("test.SAV")).unwrap();
	let _files = crate::testing::files(
		install.to_path_buf(),
		civ3_io::vfs::GAME_FOLDER,
		Some(scratch.path().to_path_buf()),
	);
	let mut session = civ3_game::testing::load::Session::start();
	assert_eq!(
		session.load(b"Saves\\RuleTest\\test.SAV"),
		civ3_game::save::load::LOADED,
		"{file}"
	);
	let (mut gs, mut es) = (session.gs, session.es);
	let mut ui = Box::new(InterfaceState::new(&mut es));
	let cx = &mut UiCx::new(&mut gs, &mut es, &mut ui);
	run(cx, &conquests)
}

/// Appends one output line followed by a newline.
fn line(out: &mut String, text: String) {
	out.push_str(&text);
	out.push('\n');
}

/// The 48 games that the filter tests, and those of the sort's list.
fn game(g: i32) -> MpGame {
	let mut game = MpGame::new();
	game.name
		.assign(format!("Game {:02}", (g * 7) % 13).as_bytes());
	game.turns = g % 6 - 1;
	game.rules = (g * 7) % 12 - 1;
	game.state = (g / 3) % 5 - 1;
	game.players = g % 9;
	game.most_players = g % 4 + 6;
	game.ping = (g * 53) % 500 - 1;
	game
}

fn filters(cx: &mut UiCx<'_>, out: &mut String) {
	let id = cx.ui.net_lobby.id;
	for c in 0..256i32 {
		let lobby = cx.ui.windows.part_mut::<NetLobbyWindow>(id);
		lobby.rules_filters = ((c * 37) & 0x7f) as u32;
		lobby.type_filters = (c & 7) as u32;
		lobby.state_filters = ((c >> 3) & 7) as u32;
		lobby.player_filters = ((c >> 6) & 3) as u32;
		lobby.ping_filter = c % 3;
		let mut text = format!("f {c} ");
		for g in 0..48 {
			let filtered = NetLobbyWindow::filtered(cx, id, &game(g));
			text.push(char::from(b'0' + u8::from(filtered)));
		}
		line(out, text);
	}
}

fn sort(cx: &mut UiCx<'_>, out: &mut String) {
	let id = cx.ui.net_lobby.id;
	for column in 0..6 {
		for ascending in 0..2 {
			let lobby = cx.ui.windows.part_mut::<NetLobbyWindow>(id);
			for game in lobby.games.iter_mut() {
				game.reset();
			}
			for k in 0..30 {
				if k % 5 != 3 {
					lobby.games[k as usize] = game(k);
				}
			}
			lobby.sort_column = column;
			lobby.ascending = ascending;
			NetLobbyWindow::sort(cx, id);
			let mut text = format!("s {column} {ascending}");
			for game in cx
				.ui
				.windows
				.part::<NetLobbyWindow>(id)
				.games
				.iter()
				.take(32)
			{
				text += &format!(
					" {}/{}",
					String::from_utf8_lossy(game.name.view()),
					game.ping
				);
			}
			line(out, text);
		}
	}
}

/// FNV-1a 64 of the form's surface's pixels, each its two bytes, row by
/// row.
fn digest(cx: &mut UiCx<'_>, id: WindowId) -> u64 {
	let jgl = SurfaceAt::Form(id)
		.get(cx)
		.jgl_buffer
		.expect("the form's surface");
	let pitch = 2 * cx.es.jgl_state.surfaces[jgl].pitch() as usize;
	with_surface_pixels(&mut cx.es.jgl_state, jgl, |pixels| {
		let mut hash = FNV_BASIS;
		for y in 0..768 {
			hash = fnv1a64(&pixels[y * pitch..y * pitch + 2 * 1024], hash);
		}
		hash
	})
	.expect("the form's surface has its pixels")
}

fn clear(cx: &mut UiCx<'_>, id: WindowId) {
	cx.with_surface(SurfaceAt::Form(id), |calls, s| {
		s.clear(calls.es(), 0x8000_7fff)
	});
}

/// Waits for the second half of the 6-second blink cycle (3000..4500 ms mod
/// 6000) so the setup screen's blinking waiting indicator renders consistently
/// before the draw completes.
fn in_drawn_half() {
	while !(3000..4500).contains(&(civ3_core::timer::tick_count() % 6000)) {
		std::thread::sleep(std::time::Duration::from_millis(10));
	}
}

fn shot(
	cx: &mut UiCx<'_>,
	out: &mut String,
	name: &str,
	id: WindowId,
	draw: impl FnOnce(&mut UiCx<'_>),
) {
	clear(cx, id);
	in_drawn_half();
	draw(cx);
	let digest = digest(cx, id);
	line(out, format!("d {name} {digest:016x}"));
}

fn record<'a>(cx: &'a mut UiCx<'_>, k: u32) -> &'a mut PlayerData {
	cx.ui.net.record_mut(k)
}

fn test_fonts(cx: &mut UiCx<'_>, conquests: &std::path::Path) -> FontFamily {
	std::fs::write(conquests.join("ahem.ttf"), font_test_data::AHEM).unwrap();
	let mut ahem = FontFamily::default();
	assert_eq!(ahem.create(cx.es, Some(b"ahem.ttf"), b"Ahem", 14, 14, 1), 0);
	ahem
}

fn draws(cx: &mut UiCx<'_>, out: &mut String, conquests: &std::path::Path) {
	civ3_engine::startup::engine_load_jgl(cx.es, Some(b"jgl.dll")).expect("the graphics object");
	JglSystem::init_font_system(&mut cx.es.jgl_state);
	let ids = [
		cx.ui.filters_window.id,
		cx.ui.net_lobby.id,
		cx.ui.connection_window.id,
		cx.ui.link_loss_window.id,
		cx.ui.game_spy_window.id,
		cx.ui.net_setup_window.id,
	];
	for id in ids {
		cx.with_surface(SurfaceAt::Form(id), |calls, s| {
			s.init(calls, 1024, 768, 0x10, 1, 0)
		});
	}
	// The fonts: Ahem of 14 points in every style, in a table of their own
	// that the interface's takes the place of while the screens draw.
	let mut ahem = test_fonts(cx, conquests);
	std::mem::swap(&mut cx.ui.font_table, &mut ahem);
	// Each surface's font the table's of 14 points, which the popups draw
	// in as they set none.
	for id in ids {
		crate::mp::set_font(cx, id, 14);
	}
	let main = cx.ui.console.id;
	cx.ui.windows.part_mut::<Console>(main).screen_player = 1;
	cx.gs.mp_peer.use_network_player_id = 0;

	// The filters.
	let [filters, lobby, joining, waiting, gamespy, session] = ids;
	let f = cx.ui.windows.part_mut::<FiltersWindow>(filters);
	for k in 0..15 {
		f.boxes[k] = UiRect {
			left: 0xf8,
			top: 0xb5 + 0x18 * k as i32,
			right: 0x1de,
			bottom: 0xb5 + 0x18 * k as i32 + 0xe,
		};
		f.checked[k] = u8::from(k % 3 == 1);
	}
	f.hovered = 4;
	shot(cx, out, "filters", filters, |cx| {
		FiltersWindow::draw_standard(cx, filters);
		FiltersWindow::draw_checkboxes(cx, filters);
	});

	// The lobby.
	let l = cx.ui.windows.part_mut::<NetLobbyWindow>(lobby);
	const SPOTS: [[i32; 4]; 14] = [
		[0x19, 0x90, 0xcd, 0xa8],
		[0x19, 0xb1, 0xcd, 0xc9],
		[0x19, 0xd2, 0xcd, 0xea],
		[0x19, 0xf3, 0xcd, 0x10b],
		[0x19, 0x114, 0xcd, 0x12c],
		[0x19, 0x135, 0xcd, 0x14d],
		[0xe4, 0x5a, 0x1a3, 0x72],
		[0x1aa, 0x5a, 0x232, 0x72],
		[0x239, 0x5a, 0x2c1, 0x72],
		[0x2c7, 0x5a, 0x31f, 0x72],
		[0x327, 0x5a, 0x37e, 0x72],
		[0x385, 0x5a, 0x3c9, 0x72],
		[0x19, 0x5a, 0xcd, 0x72],
		[0x1a, 0x48, 0x2a, 0x58],
	];
	for (k, [left, top, right, bottom]) in SPOTS.into_iter().enumerate() {
		l.spots[k] = UiRect {
			left,
			top,
			right,
			bottom,
		};
	}
	l.nick.assign(b"A_rather_long_player_nickname");
	l.hovered = 7;
	l.sort_column = 3;
	l.ascending = 0;
	l.refreshing = 0;
	l.location = 0;
	l.ping_filter = 1;
	l.player_filters = 3;
	l.state_filters = 5;
	l.type_filters = 6;
	l.rules_filters = 0x5b;
	l.password = 1;
	for game in l.games.iter_mut() {
		game.reset();
	}
	for k in 0..12 {
		if k % 4 != 2 {
			l.games[k as usize] = game(k + 5);
		}
	}
	l.games[3]
		.name
		.assign(b"A game of a very long name, longer than its column");
	l.games_scrolled = 1;
	l.selected = 2;
	l.chat_first = 0;
	l.chat_last = 3;
	l.chat_scrolled = 3;
	for k in 0..256 {
		l.chat[k].data_mut()[0] = 0;
		l.chat_lines[k] = -1;
	}
	l.chat[0].assign(b"First line of the chat.");
	l.chat[1].assign(b"A second line, long enough to wrap: words words words words words words words words words words words words words words words words words words words words words words words words words.");
	l.chat[2].assign(b"Third.");
	shot(cx, out, "lobby_texts", lobby, |cx| {
		NetLobbyWindow::draw_standard(cx, lobby)
	});
	cx.ui.windows.part_mut::<NetLobbyWindow>(lobby).location = 1;
	cx.ui.windows.part_mut::<NetLobbyWindow>(lobby).hovered = 13;
	shot(cx, out, "lobby_texts_internet", lobby, |cx| {
		NetLobbyWindow::draw_standard(cx, lobby)
	});
	shot(cx, out, "lobby_games", lobby, |cx| {
		NetLobbyWindow::draw_games(cx, lobby)
	});
	shot(cx, out, "lobby_chat", lobby, |cx| {
		NetLobbyWindow::draw_chat(cx, lobby)
	});
	shot(cx, out, "lobby_chat_again", lobby, |cx| {
		NetLobbyWindow::draw_chat(cx, lobby)
	});
	let l = cx.ui.windows.part::<NetLobbyWindow>(lobby);
	line(
		out,
		format!(
			"l {} {} {} {} {}",
			l.games_count, l.chat_lines[0], l.chat_lines[1], l.chat_lines[2], l.chat_overflowed
		),
	);

	// The popups.
	cx.ui.windows.part_mut::<ConnectionWindow>(joining).seconds = 7;
	shot(cx, out, "joining", joining, |cx| {
		ConnectionWindow::on_redraw(cx, joining)
	});
	cx.ui.windows.part_mut::<GameSpyWindow>(gamespy).seconds = 130;
	shot(cx, out, "gamespy", gamespy, |cx| {
		GameSpyWindow::on_redraw(cx, gamespy)
	});
	let w = cx.ui.windows.part_mut::<LinkLossWindow>(waiting);
	w.player = -1;
	w.seconds = 12;
	shot(cx, out, "waiting_all", waiting, |cx| {
		LinkLossWindow::on_redraw(cx, waiting)
	});
	record(cx, 2)
		.name
		.assign(b"Somebody_with_a_name_far_too_long_for_the_waiting_popup");
	cx.ui.windows.part_mut::<LinkLossWindow>(waiting).player = 2;
	shot(cx, out, "waiting_player", waiting, |cx| {
		LinkLossWindow::on_redraw(cx, waiting)
	});

	// The setup screen.
	for k in 0..=mp_player::MACHINES {
		record(cx, k).reset();
	}
	for (k, kind, civ, name, ready, id) in [
		(1, mp_player::REMOTE, 3, &b"Host"[..], 1u8, 11u32),
		(2, mp_player::REMOTE, 5, b"Second_player", 0, 12),
		(3, mp_player::AI, 7, b"", 0, 0),
		(4, mp_player::CLOSED, -1, b"", 0, 0),
		(
			5,
			mp_player::AI,
			cx.gs.scenario.civilization_count,
			b"",
			0,
			0,
		),
	] {
		let player_record = record(cx, k);
		player_record.kind = kind;
		player_record.civ = civ;
		player_record.name.assign(name);
		player_record.ready = ready;
		player_record.id = id;
		player_record.player = k as i32;
	}
	let setup = &mut cx.ui.net.mp_setup;
	setup.game_type = mp_setup::SIMULTANEOUS_MOVES;
	setup.game_kind = 0;
	setup.game_rules = 0;
	setup.turn_timer = 1;
	setup.world_size = 2;
	setup.barbarians = 1;
	setup.landmass = 1;
	setup.ocean_coverage = 2;
	setup.aridity = 0;
	setup.temperature = 3;
	setup.age = 1;
	setup.difficulty = 3;
	setup.rules = 0x1_0405;
	setup
		.session_address
		.assign(b"The session's name, rather long for its place on the screen");
	let s = cx.ui.windows.part_mut::<NetSetupWindow>(session);
	s.from_save = 0;
	s.use_random_map = 1;
	s.ready_hovered = 1;
	s.launch_hovered = 0;
	s.leader_name_hovered = 1;
	s.own_number_hovered = 1;
	s.session_name_hovered = 1;
	s.hovered_rule = 2;
	s.hovered_number_row = 2;
	s.rules_scroll = 0;
	const RECTS: [[i32; 4]; 5] = [
		[0x17d, 0x18f, 0x28f, 0x1a6],
		[0x29f, 0x18f, 0x38b, 0x1a6],
		[0x168, 0x1be, 0x3ec, 0x24e],
		[0x12, 0x25c, 0x3ec, 0x2c6],
		[0x2a, 0x74, 0x13d, 0x90],
	];
	for (k, [left, top, right, bottom]) in RECTS.into_iter().enumerate() {
		s.hit_boxes[k] = UiRect {
			left,
			top,
			right,
			bottom,
		};
	}
	for (k, spot) in s.number_spots.iter_mut().enumerate() {
		let top = 0x78 + NetSetupWindow::ROW_HEIGHT * k as i32;
		*spot = UiRect {
			left: 0x172,
			top,
			right: 0x188,
			bottom: top + 0x16,
		};
	}
	s.own_row = UiRect {
		left: 0x3c9,
		top: 0x56 + NetSetupWindow::ROW_HEIGHT,
		right: 0x3e1,
		bottom: 0x56 + NetSetupWindow::ROW_HEIGHT + 0x17,
	};
	s.joined = [0, 1, 1, 0, 0, 0, 0, 0, 0];
	s.ready = [1; 9];
	s.ready[2] = 0;
	for k in 0..256 {
		s.messages[k].data_mut()[0] = 0;
		s.message_colors[k] = 0;
		s.message_lines[k] = -1;
	}
	s.messages[0].assign(b"Host has joined the game.");
	s.messages[1].assign(b"Second_player has joined the game.");
	s.message_colors[1] = 0x8000_7c00_u32 as i32;
	s.messages[2].assign(b"Second_player:>  A message long enough that the log wraps it onto a second line, and maybe a third if the words keep coming.");
	s.first_message = 0;
	s.last_message = 3;
	s.messages_scroll = 3;
	shot(cx, out, "session_frame", session, |cx| {
		NetSetupWindow::draw_standard(cx, session)
	});
	shot(cx, out, "session_numbers", session, |cx| {
		NetSetupWindow::draw_player_numbers(cx, session)
	});
	cx.ui
		.windows
		.part_mut::<NetSetupWindow>(session)
		.rules_scroll = 3;
	shot(cx, out, "session_rules", session, |cx| {
		NetSetupWindow::draw_rules(cx, session)
	});
	shot(cx, out, "session_settings", session, |cx| {
		NetSetupWindow::draw_settings(cx, session)
	});
	shot(cx, out, "session_messages", session, |cx| {
		NetSetupWindow::draw_chat(cx, session)
	});
	shot(cx, out, "session_messages_again", session, |cx| {
		NetSetupWindow::draw_chat(cx, session)
	});
	cx.ui.net.mp_setup.game_type = mp_setup::HOTSEAT;
	shot(cx, out, "session_frame_hotseat", session, |cx| {
		NetSetupWindow::draw_standard(cx, session)
	});
	shot(cx, out, "session_settings_hotseat", session, |cx| {
		NetSetupWindow::draw_settings(cx, session)
	});
	cx.ui.windows.part_mut::<NetSetupWindow>(session).from_save = 1;
	shot(cx, out, "session_settings_hotseat_saved", session, |cx| {
		NetSetupWindow::draw_settings(cx, session)
	});
	shot(cx, out, "session_numbers_saved", session, |cx| {
		NetSetupWindow::draw_player_numbers(cx, session)
	});
	cx.ui.net.mp_setup.game_type = mp_setup::SIMULTANEOUS_MOVES;
	record(cx, 3).player = 30;
	shot(cx, out, "session_settings_saved", session, |cx| {
		NetSetupWindow::draw_settings(cx, session)
	});
	shot(cx, out, "session_frame_saved", session, |cx| {
		NetSetupWindow::draw_standard(cx, session)
	});
	let player = record(cx, 3).player;
	let s = cx.ui.windows.part_mut::<NetSetupWindow>(session);
	line(
		out,
		format!("r {player} {} {}", s.owes_record[1], s.owes_record[2]),
	);
	s.from_save = 0;
	let s = cx.ui.windows.part::<NetSetupWindow>(session);
	line(
		out,
		format!(
			"m {} {} {} {}",
			s.message_lines[0], s.message_lines[1], s.message_lines[2], s.redraw
		),
	);
	logic(cx, out, session);
	std::mem::swap(&mut cx.ui.font_table, &mut ahem);
}

fn records(cx: &mut UiCx<'_>, out: &mut String, tag: &str) {
	let mut text = tag.to_string();
	for k in 0..=mp_player::MACHINES {
		let player_record = record(cx, k);
		text += &format!(
			" {}/{}/{}/{}/{}",
			player_record.kind,
			player_record.player,
			player_record.slot,
			player_record.civ,
			String::from_utf8_lossy(player_record.name.view())
		);
	}
	line(out, text);
}

/// The setup screen's hit of its rules, its hovers, its wheel, its checks
/// that pass, the world's size fitted, the records put in order, a slot's
/// leader and the session's description.
fn logic(cx: &mut UiCx<'_>, out: &mut String, s: WindowId) {
	let scenario = &cx.gs.scenario;
	line(
		out,
		format!(
			"h {} {} {} {}",
			scenario.leader_count,
			scenario.first_human_player,
			scenario.game_setup.default_victory_conditions,
			scenario.game_setup.use_default_rules
		),
	);
	fn screen<'a>(cx: &'a mut UiCx<'_>, s: WindowId) -> &'a mut NetSetupWindow {
		cx.ui.windows.part_mut::<NetSetupWindow>(s)
	}
	for kind in [0, 3] {
		cx.ui.net.mp_setup.game_kind = kind;
		for scroll in [0, 3] {
			screen(cx, s).rules_scroll = scroll;
			let mut y = 0x1c8;
			while y < 0x250 {
				for x in [0x180, 0x200, 0x2a8, 0x390, 0x3a0] {
					screen(cx, s).hovered_rule = -1;
					screen(cx, s).redraw = 0;
					cx.ui.net.mp_setup.game_rules = -1;
					NetSetupWindow::clicked_on_rules(cx, s, x, y, 1);
					let (hovered, redraw) = (screen(cx, s).hovered_rule, screen(cx, s).redraw);
					NetSetupWindow::clicked_on_rules(cx, s, x, y, 0);
					let setup = &cx.ui.net.mp_setup;
					let (rules, game_rules) = (setup.rules, setup.game_rules);
					let hosting = screen(cx, s).hosting;
					line(
						out,
						format!(
							"rh {kind} {scroll} {x} {y} {hovered} {redraw} {rules} {game_rules} {hosting}"
						),
					);
				}
				y += 9;
			}
		}
	}
	cx.ui.net.mp_setup.game_kind = 0;
	screen(cx, s).rules_scroll = 0;
	let mut y = 0x40;
	while y < 0x2d0 {
		let mut x = 0x10;
		while x < 0x400 {
			NetSetupWindow::r#move(cx, s, x, y);
			let screen_data = screen(cx, s);
			let text = format!(
				"mv {x} {y} {}{}{}{}{} {} {} {}",
				screen_data.ready_hovered,
				screen_data.launch_hovered,
				screen_data.leader_name_hovered,
				screen_data.own_number_hovered,
				screen_data.session_name_hovered,
				screen_data.redraw,
				screen_data.hovered_rule,
				screen_data.hovered_number_row
			);
			screen_data.redraw = 0;
			line(out, text);
			x += 0x6b;
		}
		y += 0x17;
	}
	let left = NetSetupWindow::mouse_leave(cx, s);
	let hover = screen(cx, s).ready_hovered;
	line(out, format!("ml {left} {hover}"));
	for delta in [-1, 1, -1, -1, -1, -1, 1] {
		NetSetupWindow::wheel(cx, s, delta, 0x200, 0x1d0);
		NetSetupWindow::wheel(cx, s, delta, 0x200, 0x280);
		let screen_data = screen(cx, s);
		let text = format!(
			"w {} {}",
			screen_data.rules_scroll, screen_data.messages_scroll
		);
		line(out, text);
	}
	for k in 0..=mp_player::MACHINES {
		record(cx, k).reset();
	}
	let kinds = [
		mp_player::REMOTE,
		mp_player::OPEN,
		mp_player::AI,
		mp_player::CLOSED,
		mp_player::REMOTE,
		mp_player::OPEN,
		mp_player::AI,
		mp_player::PERSON,
	];
	for k in 1..=8u32 {
		let player_record = record(cx, k);
		player_record.kind = kinds[k as usize - 1];
		player_record.player = k as i32;
		player_record.slot = k as i32;
		player_record.civ = (k + 1) as i32;
		player_record.id = if player_record.kind == mp_player::REMOTE {
			100 + k
		} else {
			0
		};
		player_record.name.assign(format!("P{k}").as_bytes());
	}
	cx.ui.net.mp_setup.game_type = mp_setup::SIMULTANEOUS_MOVES;
	cx.ui.net.mp_setup.world_size = 0;
	screen(cx, s).from_save = 0;
	let checks = [
		NetSetupWindow::check_valid_player_numbers(cx, s),
		NetSetupWindow::check_valid_races(cx, s),
		NetSetupWindow::check_player_count(cx),
		NetSetupWindow::check_valid_ai(cx),
	]
	.map(u8::from);
	line(
		out,
		format!("c {} {} {} {}", checks[0], checks[1], checks[2], checks[3]),
	);
	NetSetupWindow::fit_world_size(cx, s);
	line(out, format!("ws {}", cx.ui.net.mp_setup.world_size));
	record(cx, 2).kind = mp_player::AI;
	record(cx, 4).kind = mp_player::AI;
	cx.ui.net.mp_setup.world_size = 1;
	NetSetupWindow::fit_world_size(cx, s);
	line(out, format!("ws {}", cx.ui.net.mp_setup.world_size));
	record(cx, 2).kind = mp_player::OPEN;
	record(cx, 4).kind = mp_player::OPEN;
	records(cx, out, "r0");
	crate::mp::mp_setup_session::fix_player_numbers(cx);
	records(cx, out, "r1");
	screen(cx, s).from_save = 1;
	record(cx, 1).player = 3;
	record(cx, 3).player = 1;
	record(cx, 3).id = 7;
	records(cx, out, "r2");
	crate::mp::mp_setup_session::fix_player_numbers(cx);
	records(cx, out, "r3");
	screen(cx, s).from_save = 0;
	NetSetupWindow::take_leader(cx, s, 3);
	records(cx, out, "r4");
	let limit = crate::mp::mp_setup_session::mp_session_player_limit(cx);
	line(out, format!("lim {limit}"));
	let setup = &mut cx.ui.net.mp_setup;
	setup.game_type = mp_setup::TURN_BASED;
	setup.game_rules = 5;
	setup.machine_count = 3;
	setup.version_major = 1;
	setup.version_minor = 22;
	setup.version_letter = b'a';
	setup.session_address.assign(b"My session");
	crate::mp::mp_lobby::mp_session_describe(cx);
	let reply = cx.ui.net.mp_search_reply.clone().unwrap_or_default();
	let mut text = format!("dr {}", cx.ui.net.mp_search_reply_size);
	for byte in reply.iter().take(cx.ui.net.mp_search_reply_size as usize) {
		text += &format!("{byte:02x}");
	}
	line(out, text);
}

#[test]
fn mp_screens_match_expected() {
	let Some(install) = std::env::var_os("CIV3_DIR") else {
		return;
	};
	let install = std::fs::canonicalize(install).unwrap();
	let out = with_save(&install, "hotseat_vikings_3400bc.SAV", |cx, conquests| {
		crate::mp::mp_filters::mp_filters_static_initialize(cx);
		crate::mp::mp_lobby::mp_lobby_static_initialize(cx);
		crate::mp::mp_joining::mp_joining_static_initialize(cx);
		crate::mp::mp_waiting::mp_waiting_static_initialize(cx);
		crate::mp::gamespy_connecting::gamespy_connecting_static_initialize(cx);
		crate::mp::mp_setup_session::mp_session_static_initialize(cx);
		let mut out = String::new();
		filters(cx, &mut out);
		sort(cx, &mut out);
		draws(cx, &mut out, conquests);
		out
	});
	if let Some(path) = std::env::var_os("CIV3R_MP_TEXT") {
		std::fs::write(path, &out).unwrap();
	}
	let lines = out.lines().count();
	let got = (lines, fnv1a64(out.as_bytes(), FNV_BASIS));
	assert_eq!(
		got,
		(922, 0xc895_d003_f89f_2fb2),
		"{} {:#018x}",
		got.0,
		got.1
	);
}

#[test]
fn multiplayer_world_size_picker_tracks_scenario() {
	use crate::mp_setup_screen::NetSetupComboBox;
	use civ3_game::biq::world_size::WorldSize;
	use civ3_game::scenario::Scenario;

	let Some(install) = std::env::var_os("CIV3_DIR") else {
		return;
	};
	let install = std::fs::canonicalize(install).unwrap();
	with_save(&install, "hotseat_ai_meeting.SAV", |cx, conquests| {
		crate::mp::mp_setup_session::mp_session_static_initialize(cx);
		civ3_engine::startup::engine_load_jgl(cx.es, Some(b"jgl.dll")).unwrap();
		JglSystem::init_font_system(&mut cx.es.jgl_state);
		cx.ui.font_table = test_fonts(cx, conquests);
		cx.es.default_font = cx.ui.font_table.get(14, 0);
		let id = cx.ui.net_setup_window.id;
		let slot =
			crate::mp::session(cx, id).settings[NetSetupComboBox::WORLD_SIZE as usize].picker;
		let drop = cx.ui.windows.pickers[slot].picker.list_box.id;
		let choices = |cx: &UiCx<'_>| {
			let mut ids = Vec::new();
			let list = &cx
				.ui
				.windows
				.part::<crate::list_box::ListBoxBase>(drop)
				.rows
				.list;
			let mut row = list.first;
			for _ in 0..list.count {
				let node = row.unwrap();
				ids.push(cx.es.name_nodes[node].id);
				row = cx.es.name_nodes[node].next;
			}
			ids
		};
		let file = include_bytes!("../../../../scenarios/Giant World.biq");
		std::fs::write(conquests.join("Giant World.biq"), file).unwrap();
		assert_eq!(
			Scenario::load_scenario(&mut cx.rules(), b"Giant World.biq", &[!0; 5]),
			0
		);
		cx.ui.net.mp_setup.world_size = WorldSize::RANDOM;
		NetSetupWindow::refresh_world_sizes(cx, id);
		assert_eq!(choices(cx), [0, 1, 2, 3, 4, 6, 5]);
		assert_eq!(cx.ui.windows.pickers[slot].picker.selected_id, 5);
		cx.ui.net.mp_setup.world_size = WorldSize::choice(5);
		NetSetupWindow::refresh_world_sizes(cx, id);
		assert_eq!(cx.ui.windows.pickers[slot].picker.selected_id, 6);
		assert_eq!(
			Scenario::load_scenario(&mut cx.rules(), b"conquests.biq", &[!0; 5]),
			0
		);
		NetSetupWindow::refresh_world_sizes(cx, id);
		assert_eq!(choices(cx), [0, 1, 2, 3, 4, 5]);
		assert_eq!(cx.ui.net.mp_setup.world_size, WorldSize::RANDOM);
	});
}

#[test]
fn multiplayer_random_survives_expanded_roster() {
	use civ3_game::net::multiplayer::LayerState;
	use civ3_game::scenario::Scenario;

	let Some(install) = std::env::var_os("CIV3_DIR") else {
		return;
	};
	let install = std::fs::canonicalize(install).unwrap();
	with_save(&install, "rome_multiplayer.SAV", |cx, conquests| {
		crate::mp::mp_setup_session::mp_session_static_initialize(cx);
		civ3_engine::startup::engine_load_jgl(cx.es, Some(b"jgl.dll")).unwrap();
		JglSystem::init_font_system(&mut cx.es.jgl_state);
		cx.ui.font_table = test_fonts(cx, conquests);
		cx.es.default_font = cx.ui.font_table.get(14, 0);
		let id = cx.ui.net_setup_window.id;
		let previous = cx.gs.scenario.civilization_count;
		let file = include_bytes!("../../../../scenarios/Austria.biq");
		std::fs::write(conquests.join("Austria.biq"), file).unwrap();
		assert_eq!(
			Scenario::load_scenario(&mut cx.rules(), b"Austria.biq", &[!0; 5]),
			0
		);
		cx.gs.multiplayer_state = LayerState::LayerHost;
		record(cx, 1).civ = 31;
		record(cx, 2).civ = previous;
		NetSetupWindow::change_roster(cx, id, previous);
		assert_eq!(record(cx, 1).civ, 31);
		assert_eq!(record(cx, 2).civ, 33);

		// When joining, the host may already have selected Austria.
		cx.gs.multiplayer_state = LayerState::LayerJoined;
		cx.gs.mp_peer.use_network_player_id = 1;
		cx.ui.net.mp_local_id = 2;
		record(cx, 1).id = 1;
		record(cx, 2).id = 2;
		record(cx, 1).civ = 32;
		record(cx, 2).civ = previous;
		NetSetupWindow::change_roster(cx, id, previous);
		assert_eq!(record(cx, 1).civ, 32);
		assert_eq!(record(cx, 2).civ, 33);
	});
}
