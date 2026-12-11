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
use civ3_engine::drawing::DrawingFontTable;
use civ3_engine::pcx::{SurfaceOwner, with_surface_pixels};
use civ3_engine::regions::{UiRect, WindowId};
use civ3_game::net::mp_player::{self, Record};
use civ3_jgl::graphsy::Graphsy;

use crate::engine::form::SurfaceAt;
use crate::gamespy_connecting::GamespyConnecting;
use crate::main_screen::MainScreen;
use crate::mp_filters::MpFilters;
use crate::mp_joining::MpJoining;
use crate::mp_lobby::{MpGame, MpLobby};
use crate::mp_setup_screen::MpSession;
use crate::mp_waiting::MpWaiting;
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
	let id = cx.ui.mp_lobby.id;
	for c in 0..256i32 {
		let l = cx.ui.windows.part_mut::<MpLobby>(id);
		l.rules_filters = ((c * 37) & 0x7f) as u32;
		l.type_filters = (c & 7) as u32;
		l.state_filters = ((c >> 3) & 7) as u32;
		l.player_filters = ((c >> 6) & 3) as u32;
		l.ping_filter = c % 3;
		let mut text = format!("f {c} ");
		for g in 0..48 {
			let filtered = MpLobby::filtered(cx, id, &game(g));
			text.push(char::from(b'0' + u8::from(filtered)));
		}
		line(out, text);
	}
}

fn sort(cx: &mut UiCx<'_>, out: &mut String) {
	let id = cx.ui.mp_lobby.id;
	for column in 0..6 {
		for ascending in 0..2 {
			let l = cx.ui.windows.part_mut::<MpLobby>(id);
			for game in l.games.iter_mut() {
				game.reset();
			}
			for k in 0..30 {
				if k % 5 != 3 {
					l.games[k as usize] = game(k);
				}
			}
			l.sort_column = column;
			l.ascending = ascending;
			MpLobby::sort(cx, id);
			let mut text = format!("s {column} {ascending}");
			for game in cx.ui.windows.part::<MpLobby>(id).games.iter().take(32) {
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
		.jgl_surface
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

fn record<'a>(cx: &'a mut UiCx<'_>, k: u32) -> &'a mut Record {
	cx.ui.net.record_mut(k)
}

fn test_fonts(cx: &mut UiCx<'_>, conquests: &std::path::Path) -> DrawingFontTable {
	std::fs::write(conquests.join("ahem.ttf"), font_test_data::AHEM).unwrap();
	let mut ahem = DrawingFontTable::default();
	assert_eq!(ahem.create(cx.es, Some(b"ahem.ttf"), b"Ahem", 14, 14, 1), 0);
	ahem
}

fn draws(cx: &mut UiCx<'_>, out: &mut String, conquests: &std::path::Path) {
	civ3_engine::startup::engine_load_jgl(cx.es, Some(b"jgl.dll")).expect("the graphics object");
	Graphsy::initialize_fonts(&mut cx.es.jgl_state);
	let ids = [
		cx.ui.mp_filters.id,
		cx.ui.mp_lobby.id,
		cx.ui.mp_connecting.id,
		cx.ui.mp_wait_dialog.id,
		cx.ui.gamespy_connecting.id,
		cx.ui.mp_session.id,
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
	let main = cx.ui.main_screen.id;
	cx.ui.windows.part_mut::<MainScreen>(main).screen_player = 1;
	cx.gs.mp_object.unknown_1c = 0;

	// The filters.
	let [filters, lobby, joining, waiting, gamespy, session] = ids;
	let f = cx.ui.windows.part_mut::<MpFilters>(filters);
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
		MpFilters::draw_headings(cx, filters);
		MpFilters::draw_boxes(cx, filters);
	});

	// The lobby.
	let l = cx.ui.windows.part_mut::<MpLobby>(lobby);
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
		MpLobby::draw_texts(cx, lobby)
	});
	cx.ui.windows.part_mut::<MpLobby>(lobby).location = 1;
	cx.ui.windows.part_mut::<MpLobby>(lobby).hovered = 13;
	shot(cx, out, "lobby_texts_internet", lobby, |cx| {
		MpLobby::draw_texts(cx, lobby)
	});
	shot(cx, out, "lobby_games", lobby, |cx| {
		MpLobby::draw_games(cx, lobby)
	});
	shot(cx, out, "lobby_chat", lobby, |cx| {
		MpLobby::draw_chat(cx, lobby)
	});
	shot(cx, out, "lobby_chat_again", lobby, |cx| {
		MpLobby::draw_chat(cx, lobby)
	});
	let l = cx.ui.windows.part::<MpLobby>(lobby);
	line(
		out,
		format!(
			"l {} {} {} {} {}",
			l.games_count, l.chat_lines[0], l.chat_lines[1], l.chat_lines[2], l.chat_overflowed
		),
	);

	// The popups.
	cx.ui.windows.part_mut::<MpJoining>(joining).seconds = 7;
	shot(cx, out, "joining", joining, |cx| {
		MpJoining::paint(cx, joining)
	});
	cx.ui.windows.part_mut::<GamespyConnecting>(gamespy).seconds = 130;
	shot(cx, out, "gamespy", gamespy, |cx| {
		GamespyConnecting::paint(cx, gamespy)
	});
	let w = cx.ui.windows.part_mut::<MpWaiting>(waiting);
	w.player = -1;
	w.seconds = 12;
	shot(cx, out, "waiting_all", waiting, |cx| {
		MpWaiting::paint(cx, waiting)
	});
	record(cx, 2)
		.name
		.assign(b"Somebody_with_a_name_far_too_long_for_the_waiting_popup");
	cx.ui.windows.part_mut::<MpWaiting>(waiting).player = 2;
	shot(cx, out, "waiting_player", waiting, |cx| {
		MpWaiting::paint(cx, waiting)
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
		let r = record(cx, k);
		r.kind = kind;
		r.civ = civ;
		r.name.assign(name);
		r.ready = ready;
		r.id = id;
		r.player = k as i32;
	}
	let setup = &mut cx.ui.net.mp_setup;
	setup.game_type = 0;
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
	let s = cx.ui.windows.part_mut::<MpSession>(session);
	s.from_save = 0;
	s.unknown_ccd = 1;
	s.unknown_62100 = 1;
	s.unknown_62101 = 0;
	s.unknown_62102 = 1;
	s.unknown_62103 = 1;
	s.unknown_6210f = 1;
	s.unknown_73f44 = 2;
	s.unknown_73f50 = 2;
	s.rules_scroll = 0;
	const RECTS: [[i32; 4]; 5] = [
		[0x17d, 0x18f, 0x28f, 0x1a6],
		[0x29f, 0x18f, 0x38b, 0x1a6],
		[0x168, 0x1be, 0x3ec, 0x24e],
		[0x12, 0x25c, 0x3ec, 0x2c6],
		[0x2a, 0x74, 0x13d, 0x90],
	];
	for (k, [left, top, right, bottom]) in RECTS.into_iter().enumerate() {
		s.unknown_rects[k] = UiRect {
			left,
			top,
			right,
			bottom,
		};
	}
	for k in 0..8 {
		let top = 0x78 + MpSession::ROW_HEIGHT * k as i32;
		s.number_spots[k] = UiRect {
			left: 0x172,
			top,
			right: 0x188,
			bottom: top + 0x16,
		};
	}
	s.own_row = UiRect {
		left: 0x3c9,
		top: 0x56 + MpSession::ROW_HEIGHT,
		right: 0x3e1,
		bottom: 0x56 + MpSession::ROW_HEIGHT + 0x17,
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
		MpSession::draw_session_frame(cx, session)
	});
	shot(cx, out, "session_numbers", session, |cx| {
		MpSession::draw_numbers(cx, session)
	});
	cx.ui.windows.part_mut::<MpSession>(session).rules_scroll = 3;
	shot(cx, out, "session_rules", session, |cx| {
		MpSession::draw_rules(cx, session)
	});
	shot(cx, out, "session_settings", session, |cx| {
		MpSession::draw_settings(cx, session)
	});
	shot(cx, out, "session_messages", session, |cx| {
		MpSession::draw_messages(cx, session)
	});
	shot(cx, out, "session_messages_again", session, |cx| {
		MpSession::draw_messages(cx, session)
	});
	cx.ui.net.mp_setup.game_type = 3;
	shot(cx, out, "session_frame_hotseat", session, |cx| {
		MpSession::draw_session_frame(cx, session)
	});
	shot(cx, out, "session_settings_hotseat", session, |cx| {
		MpSession::draw_settings(cx, session)
	});
	cx.ui.windows.part_mut::<MpSession>(session).from_save = 1;
	shot(cx, out, "session_settings_hotseat_saved", session, |cx| {
		MpSession::draw_settings(cx, session)
	});
	shot(cx, out, "session_numbers_saved", session, |cx| {
		MpSession::draw_numbers(cx, session)
	});
	cx.ui.net.mp_setup.game_type = 0;
	record(cx, 3).player = 30;
	shot(cx, out, "session_settings_saved", session, |cx| {
		MpSession::draw_settings(cx, session)
	});
	shot(cx, out, "session_frame_saved", session, |cx| {
		MpSession::draw_session_frame(cx, session)
	});
	let player = record(cx, 3).player;
	let s = cx.ui.windows.part_mut::<MpSession>(session);
	line(
		out,
		format!("r {player} {} {}", s.owes_record[1], s.owes_record[2]),
	);
	s.from_save = 0;
	let s = cx.ui.windows.part::<MpSession>(session);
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
		let r = record(cx, k);
		text += &format!(
			" {}/{}/{}/{}/{}",
			r.kind,
			r.player,
			r.slot,
			r.civ,
			String::from_utf8_lossy(r.name.view())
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
	fn screen<'a>(cx: &'a mut UiCx<'_>, s: WindowId) -> &'a mut MpSession {
		cx.ui.windows.part_mut::<MpSession>(s)
	}
	for kind in [0, 3] {
		cx.ui.net.mp_setup.game_kind = kind;
		for scroll in [0, 3] {
			screen(cx, s).rules_scroll = scroll;
			let mut y = 0x1c8;
			while y < 0x250 {
				for x in [0x180, 0x200, 0x2a8, 0x390, 0x3a0] {
					screen(cx, s).unknown_73f44 = -1;
					screen(cx, s).redraw = 0;
					cx.ui.net.mp_setup.game_rules = -1;
					MpSession::rules_hit(cx, s, x, y, 1);
					let (hovered, redraw) = (screen(cx, s).unknown_73f44, screen(cx, s).redraw);
					MpSession::rules_hit(cx, s, x, y, 0);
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
			MpSession::r#move(cx, s, x, y);
			let m = screen(cx, s);
			let text = format!(
				"mv {x} {y} {}{}{}{}{} {} {} {}",
				m.unknown_62100,
				m.unknown_62101,
				m.unknown_62102,
				m.unknown_62103,
				m.unknown_6210f,
				m.redraw,
				m.unknown_73f44,
				m.unknown_73f50
			);
			m.redraw = 0;
			line(out, text);
			x += 0x6b;
		}
		y += 0x17;
	}
	let left = MpSession::mouse_leave(cx, s);
	let hover = screen(cx, s).unknown_62100;
	line(out, format!("ml {left} {hover}"));
	for delta in [-1, 1, -1, -1, -1, -1, 1] {
		MpSession::wheel(cx, s, delta, 0x200, 0x1d0);
		MpSession::wheel(cx, s, delta, 0x200, 0x280);
		let m = screen(cx, s);
		let text = format!("w {} {}", m.rules_scroll, m.messages_scroll);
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
		let r = record(cx, k);
		r.kind = kinds[k as usize - 1];
		r.player = k as i32;
		r.slot = k as i32;
		r.civ = (k + 1) as i32;
		r.id = if r.kind == mp_player::REMOTE {
			100 + k
		} else {
			0
		};
		r.name.assign(format!("P{k}").as_bytes());
	}
	cx.ui.net.mp_setup.game_type = 0;
	cx.ui.net.mp_setup.world_size = 0;
	screen(cx, s).from_save = 0;
	let checks = [
		MpSession::check_numbers(cx, s),
		MpSession::check_races(cx, s),
		MpSession::check_player_count(cx),
		MpSession::check_turnless_ai(cx),
	]
	.map(u8::from);
	line(
		out,
		format!("c {} {} {} {}", checks[0], checks[1], checks[2], checks[3]),
	);
	MpSession::fit_world_size(cx, s);
	line(out, format!("ws {}", cx.ui.net.mp_setup.world_size));
	record(cx, 2).kind = mp_player::AI;
	record(cx, 4).kind = mp_player::AI;
	cx.ui.net.mp_setup.world_size = 1;
	MpSession::fit_world_size(cx, s);
	line(out, format!("ws {}", cx.ui.net.mp_setup.world_size));
	record(cx, 2).kind = mp_player::OPEN;
	record(cx, 4).kind = mp_player::OPEN;
	records(cx, out, "r0");
	crate::mp::mp_setup_session::mp_sort_player_records(cx);
	records(cx, out, "r1");
	screen(cx, s).from_save = 1;
	record(cx, 1).player = 3;
	record(cx, 3).player = 1;
	record(cx, 3).id = 7;
	records(cx, out, "r2");
	crate::mp::mp_setup_session::mp_sort_player_records(cx);
	records(cx, out, "r3");
	screen(cx, s).from_save = 0;
	MpSession::take_leader(cx, s, 3);
	records(cx, out, "r4");
	let limit = crate::mp::mp_setup_session::mp_session_player_limit(cx);
	line(out, format!("lim {limit}"));
	let setup = &mut cx.ui.net.mp_setup;
	setup.game_type = 1;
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
		Graphsy::initialize_fonts(&mut cx.es.jgl_state);
		cx.ui.font_table = test_fonts(cx, conquests);
		cx.es.default_font = cx.ui.font_table.get(14, 0);
		let id = cx.ui.mp_session.id;
		let previous = cx.gs.scenario.civilization_count;
		let file = include_bytes!("../../../../scenarios/Austria.biq");
		std::fs::write(conquests.join("Austria.biq"), file).unwrap();
		assert_eq!(
			Scenario::load_sequence(&mut cx.rules(), b"Austria.biq", &[!0; 5]),
			0
		);
		cx.gs.multiplayer_state = LayerState::LayerHost;
		record(cx, 1).civ = 31;
		record(cx, 2).civ = previous;
		MpSession::change_roster(cx, id, previous);
		assert_eq!(record(cx, 1).civ, 31);
		assert_eq!(record(cx, 2).civ, 33);

		// When joining, the host may already have selected Austria.
		cx.gs.multiplayer_state = LayerState::LayerJoined;
		cx.gs.mp_object.unknown_1c = 1;
		cx.ui.net.mp_local_id = 2;
		record(cx, 1).id = 1;
		record(cx, 2).id = 2;
		record(cx, 1).civ = 32;
		record(cx, 2).civ = previous;
		MpSession::change_roster(cx, id, previous);
		assert_eq!(record(cx, 1).civ, 32);
		assert_eq!(record(cx, 2).civ, 33);
	});
}
