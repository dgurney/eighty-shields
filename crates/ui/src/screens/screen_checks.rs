//! Checks front-end and end-screen rendering and state against
//! `screen_checks_front.txt` and `screen_checks_saves.txt`.
//!
//! Front-end checks: fonts, control art, labels, title art sprite sizes,
//! version string, main menu highlights and hover states (with and without the
//! world seed item, hashed with FNV-1a 64), and credits setup, logos, and
//! scrolling at three offsets.
//!
//! End-screen checks (on committed saves): Great History Book text, picture,
//! and five pages; Hall of Fame parsing and sorting of edge-case
//! `HighScores.cv3` entries; and histograph row rendering per turn and page.
//!
//! Both run in child processes in deterministic mode. Requires `CIV3_DIR` and
//! is skipped without it.

use std::fmt::Write as _;
use std::path::{Path, PathBuf};

use civ3_base::F32;
use civ3_base::text::cstr;
use civ3_engine::flc::Sprite;
use civ3_engine::pcx::{Buffer, BufferOwner};
use civ3_engine::regions::WindowId;
use civ3_engine::state::EngineState;
use civ3_game::state::GameState;
use civ3_jgl::graphsy::JglSystem;

use crate::credits::Credits;
use crate::engine::form::{GraphicWindow, SurfaceAt};
use crate::hall_of_fame_screen::{HallOfFame, HighScoreRef};
use crate::history_book::GreatBooksPopup;
use crate::main_screen::Console;
use crate::screens::hall_of_fame_screen::ListAt;
use crate::state::{InterfaceState, UiCx};
use crate::victory_status::HistographView;

/// The prefix of a child's lines of results on its output.
const RESULT_PREFIX: &str = "screens-check: ";

/// The variable that tells a child which check it runs.
const CHILD_VARIABLE: &str = "CIV3R_SCREENS_CHILD_CHECK";

struct Fnv(u64);

impl Fnv {
	fn new() -> Self {
		Self(0xcbf2_9ce4_8422_2325)
	}
	fn byte(&mut self, b: u8) {
		self.0 ^= u64::from(b);
		self.0 = self.0.wrapping_mul(0x0000_0100_0000_01b3);
	}
}

/// FNV-1a 64 of a surface's visible bytes, row by row, with its size.
fn digest(cx: &UiCx<'_>, surface: &Buffer) -> String {
	let Some(jgl) = surface.jgl_buffer else {
		return "none".into();
	};
	let s = &cx.es.jgl_state.surfaces[jgl];
	let bytes_per_pixel = s.info.bit_count as usize / 8;
	let (width, height) = (s.width as usize, s.height as usize);
	let stride = s.pitch as usize * bytes_per_pixel;
	s.with_pixels(|bytes, _| {
		let mut f = Fnv::new();
		for y in 0..height {
			for &b in &bytes[y * stride..][..width * bytes_per_pixel] {
				f.byte(b);
			}
		}
		format!("{width}x{height} {:016x}", f.0)
	})
	.unwrap_or_else(|| "none".into())
}

fn form_digest(cx: &UiCx<'_>, form: WindowId) -> String {
	digest(cx, &cx.ui.windows.part::<GraphicWindow>(form).surface)
}

fn sprite_size(cx: &UiCx<'_>, sprite: civ3_engine::flc::SpriteRef) -> String {
	let s = &cx.es.sprites[sprite];
	format!("{}x{}", s.width, s.height)
}

fn game_text(text: &[u8]) -> String {
	civ3_io::cp1252::to_utf8(cstr::view(text))
}

/// Runs the check `name` in a child of this test, in deterministic mode,
/// and compares its lines with the recorded `expected`.
fn run_in_child(test: &str, name: &str, expected: &str) {
	let output = std::process::Command::new(std::env::current_exe().unwrap())
		.args(["--exact", test, "--nocapture", "--test-threads=1"])
		.env(CHILD_VARIABLE, name)
		.env("CIV3R_DETERMINISTIC", "1")
		.env("SDL_VIDEO_DRIVER", "offscreen")
		.env("SDL_AUDIO_DRIVER", "dummy")
		.env_remove("DISPLAY")
		.env_remove("WAYLAND_DISPLAY")
		.output()
		.unwrap();
	assert!(
		output.status.success(),
		"{name}: {}",
		String::from_utf8_lossy(&output.stderr).trim_end()
	);
	let got: Vec<String> = String::from_utf8_lossy(&output.stdout)
		.lines()
		// libtest's line of the test's name runs on into the child's first
		// line.
		.filter_map(|line| {
			line.find(RESULT_PREFIX)
				.map(|at| line[at + RESULT_PREFIX.len()..].to_string())
		})
		.collect();
	civ3_game::testing::assert_lines(name, got, expected.lines());
}

/// The engine's start as the rule tests' runner's, to the window's start,
/// the fonts and the controls' art.
fn start(cx: &mut UiCx<'_>) {
	let started = crate::engine::engine_start::engine_start(cx, Some(b"jgl.dll"), 0x9a87);
	assert_eq!(started, 0, "the engine's start");
	let graphics = cx.es.window_graphics().unwrap();
	assert_eq!(
		JglSystem::init_display_quick(cx, graphics, 1024, 768, 16),
		0
	);
	let static_palette = cx.es.static_palette;
	cx.es.text_palette = Some(static_palette);
	cx.es.color_key = 0x80007c1f;
	JglSystem::show_app(cx);
	crate::controls::interface_start_up::fonts_init(cx);
	crate::controls::control_art::load_icons(cx);
}

fn front(out: &mut String) {
	let install = PathBuf::from(std::env::var_os("CIV3_DIR").unwrap());
	let scratch = civ3_game::testing::load::Scratch::new("screens-front");
	std::fs::create_dir_all(scratch.path().join("Conquests")).unwrap();
	let _files = crate::testing::files(
		install,
		civ3_io::vfs::GAME_FOLDER,
		Some(scratch.path().to_path_buf()),
	);
	let mut es = Box::new(EngineState::new());
	let mut gs = GameState::new(&mut es);
	let mut ui = Box::new(InterfaceState::new(&mut es));
	civ3_engine::text::text_fields::text_reader_global_construct(&mut es);
	civ3_engine::text::text_fields::prefs_line_cursor_init(&mut es);
	let static_palette = es.static_palette;
	es.palettes[static_palette] = civ3_engine::flc::Civ3Palette::new();
	let cx = &mut UiCx::new(&mut gs, &mut es, &mut ui);
	start(cx);
	cx.gs.scenario.screen_width = 1024;
	cx.gs.scenario.screen_height = 768;
	civ3_game::scenario::Scenario::reset(&mut cx.rules());
	civ3_game::engine::text::text_fields::init_new_labels(&mut cx.rules());

	// The title's art.
	crate::screens::front_end::load_interface(cx);
	let title = cx.ui.title_background_sprite;
	let buttons = cx.ui.title_button_sprites;
	writeln!(
		out,
		"title {} buttons {} {} {} {} ok {} close {} check {}",
		sprite_size(cx, title),
		sprite_size(cx, buttons[0]),
		sprite_size(cx, buttons[1]),
		sprite_size(cx, buttons[2]),
		sprite_size(cx, buttons[3]),
		sprite_size(cx, cx.ui.ok_button_sprites[0]),
		sprite_size(cx, cx.ui.close_button_sprites[2]),
		sprite_size(cx, cx.ui.check_box_sprites[1]),
	)
	.unwrap();

	// The version's line.
	cx.ui.version_text.assign(b"1.22 ");
	cx.ui.version_remark.assign(b"A remark  ");
	let len = crate::screens::front_end::format_version_line(cx);
	writeln!(
		out,
		"version {len} {}",
		String::from_utf8_lossy(cx.ui.version_line.view())
	)
	.unwrap();

	// The main menu, on the main screen's surface of the screen's size.
	let main = cx.ui.console.id;
	cx.with_surface(SurfaceAt::Form(main), |calls, s| {
		*s = Buffer::new(calls);
		assert_eq!(s.init(calls, 1024, 768, 16, 1, 0), 0);
	});
	crate::screens::main_menu::main_menu_style(cx);
	for (seed, line, mouse) in [
		(0, 1, (0, 0)),
		(7, 0, (0, 0)),
		(7, 4, (0x400 / 2 - 0x200 + 0xbb + 10, 0x118 + 4 * 0x2a + 5)),
		(0, 10, (0xbb + 0x40, 0x118 + 10 * 0x2a + 0x26)),
		(0, 2, (0xbb + 0x3f, 0x118 + 0x2a)),
		(3, 3, (0xbb - 1, 0x118)),
	] {
		cx.gs.new_game.seed = seed;
		let screen = cx.ui.windows.part_mut::<Console>(main);
		screen.main_menu_line = line;
		screen.mouse_x = mouse.0;
		screen.mouse_y = mouse.1;
		crate::screens::main_menu::main_menu_draw(cx);
		writeln!(
			out,
			"menu seed {seed} line {line} mouse {} {}: {}",
			mouse.0,
			mouse.1,
			form_digest(cx, main)
		)
		.unwrap();
	}

	// The credits.
	let credits = cx.ui.credits.id;
	Credits::construct(cx, credits);
	Credits::init(cx, credits);
	Credits::load(cx, credits);
	let c = cx.ui.windows.part::<Credits>(credits);
	// Check the parser against the installed text without distributing the
	// credits. Keep the fingerprint so changes to the source are visible too.
	let path = civ3_io::vfs::resolve(br"Text\complete_credits.txt").unwrap();
	let source = civ3_io::cp1252::to_utf8(&std::fs::read(path).unwrap());
	let expected = source
		.lines()
		.skip_while(|line| *line != "#CREDITS")
		.skip(1)
		.take_while(|line| !line.starts_with('#'))
		.map(|line| line.trim_end_matches(' '));
	let lines = &c.stack[..c.count as usize];
	civ3_game::testing::assert_lines(
		"complete_credits.txt #CREDITS",
		lines.iter().map(|line| game_text(line.as_deref().unwrap())),
		expected,
	);
	let mut fingerprint = Fnv::new();
	for line in lines {
		for &byte in cstr::view(line.as_deref().unwrap()) {
			fingerprint.byte(byte);
		}
		fingerprint.byte(0);
	}
	writeln!(
		out,
		"credits {} lines {:016x} widest {} line {}",
		c.count, fingerprint.0, c.max_line_width, c.line_height
	)
	.unwrap();
	let mut entry = c.entries.as_deref();
	let logos = c.sprites;
	while let Some(e) = entry {
		writeln!(
			out,
			"entry {} / {} {}x{}",
			String::from_utf8_lossy(e.first_line.view()),
			String::from_utf8_lossy(e.second_line.view()),
			e.sprite.width,
			e.sprite.height
		)
		.unwrap();
		entry = e.next.as_deref();
	}
	for logo in logos {
		match logo {
			Some(sprite) => writeln!(out, "logo {}", sprite_size(cx, sprite)).unwrap(),
			None => writeln!(out, "logo none").unwrap(),
		}
	}
	for scrolled in [0x54, 0x300, 0x1234] {
		let c = cx.ui.windows.part_mut::<Credits>(credits);
		c.stage = 3;
		c.scrolled = scrolled;
		Credits::draw_credits(cx, credits);
		writeln!(
			out,
			"scroll {scrolled:#x}: {} stage {}",
			form_digest(cx, credits),
			cx.ui.windows.part::<Credits>(credits).stage
		)
		.unwrap();
	}
}

/// A list's nodes from its first: their texts and numbers in list order.
fn list_text(cx: &UiCx<'_>, first: Option<HighScoreRef>) -> String {
	let mut out = String::new();
	let mut n = 0;
	let mut node = first;
	while let Some(s) = node {
		let s = &cx.ui.high_scores[s];
		if n != 0 {
			out.push_str(" | ");
		}
		write!(
			out,
			"{} score {} race {} difficulty {} victory {} won {}",
			game_text(&s.name_text()),
			s.score,
			s.race,
			s.difficulty,
			s.victory,
			s.won
		)
		.unwrap();
		n += 1;
		node = s.next;
	}
	format!("{n}: {out}")
}

/// A HighScores.cv3 of edge cases: names with '_' and the German letters,
/// equal scores, a loss and a win, races of several civilizations, a word
/// alone, and a last line without its numbers' end.
const HIGH_SCORES: &[u8] = b"Abraham_Lincoln 2 1200 3 1 1\n\
M\xfcller 5 1200 1 2 0\n\
Zed 2 50 4 0 1\n\
\xdfa 7 1200 1 2 0\n\
Caesar 3 3000 2 5 1\n\
Odd 1 1200 0 9 2\n\
Long_name_of_a_leader_of_the_world 9 777 2 3 0\n\
Word\n\
Last 4 400 1";

fn saves(out: &mut String) {
	let install = PathBuf::from(std::env::var_os("CIV3_DIR").unwrap());
	let repo_saves = Path::new(env!("CARGO_MANIFEST_DIR")).join("../../saves");
	for file in [
		"benchmark_civ3complete.SAV",
		"huns_fall_of_rome_battles.SAV",
		"iroquois_democracy_research.SAV",
		"celts_space_race.SAV",
	] {
		let scratch = civ3_game::testing::load::Scratch::new(&format!("screens-{file}"));
		let conquests = scratch.path().join("Conquests");
		let folder = conquests.join("Saves").join("RuleTest");
		std::fs::create_dir_all(&folder).unwrap();
		std::fs::write(
			conquests.join("conquests.ini"),
			b"[Conquests]\r\nNoSound=1\r\nNoForceFeedback=1\r\nNoAIPatrol=1\r\n",
		)
		.unwrap();
		std::fs::write(conquests.join("HighScores.cv3"), HIGH_SCORES).unwrap();
		std::fs::copy(repo_saves.join(file), folder.join("test.SAV")).unwrap();
		let _files = crate::testing::files(
			install.clone(),
			civ3_io::vfs::GAME_FOLDER,
			Some(scratch.path().to_path_buf()),
		);
		let mut session = civ3_game::testing::load::Session::start();
		assert_eq!(
			session.load(b"Saves\\RuleTest\\test.SAV"),
			civ3_game::save::load::LOADED,
			"{file}"
		);
		let me = civ3_game::interface::Interface::screen_player(&session.ui);
		let (mut gs, mut es) = (session.gs, session.es);
		let mut ui = Box::new(InterfaceState::new(&mut es));
		let cx = &mut UiCx::new(&mut gs, &mut es, &mut ui);
		civ3_engine::startup::engine_load_jgl(cx.es, Some(b"jgl.dll"))
			.expect("the graphics object");
		cx.es.color_key = 0x8000_7c1f;
		// The players' colours' palettes, as the scenario's art reads them.
		assert_eq!(crate::art::scenario_art::unit_art_load_palettes(cx), 0);
		let main = cx.ui.console.id;
		cx.ui.windows.part_mut::<Console>(main).screen_player = me;
		writeln!(out, "{file}: player {me}").unwrap();

		// The Great History Book.
		let book = cx.ui.great_books_popup.id;
		let picture = cx.ui.windows.part::<GreatBooksPopup>(book).picture.0;
		cx.es.sprites[picture] = Sprite::new();
		let r = GreatBooksPopup::load_art(cx, book);
		let b = cx.ui.windows.part::<GreatBooksPopup>(book);
		writeln!(out, "book {r} picture {}", sprite_size(cx, picture)).unwrap();
		for (index, entry) in b.historians.iter().enumerate() {
			writeln!(
				out,
				"historian {index}: {}",
				game_text(entry.text.as_deref().unwrap_or(b"<none>"))
			)
			.unwrap();
		}
		for (index, entry) in b.titles.iter().enumerate() {
			writeln!(
				out,
				"title {index}: {}",
				game_text(entry.text.as_deref().unwrap_or(b"<none>"))
			)
			.unwrap();
		}
		for (index, rank) in b.ranks.iter().enumerate() {
			writeln!(
				out,
				"rank {index}: {}",
				game_text(rank.as_deref().unwrap_or(b"<none>"))
			)
			.unwrap();
		}
		GreatBooksPopup::start(cx, book);
		let years = GreatBooksPopup::years(cx, book);
		let b = cx.ui.windows.part::<GreatBooksPopup>(book);
		writeln!(out, "start {} year {} years {years}", b.started, b.year).unwrap();
		for page in 0..5 {
			let mut lines: [Option<Vec<u8>>; 8] = Default::default();
			match page {
				0 => GreatBooksPopup::rank_wealth(cx, book, &mut lines),
				1 => GreatBooksPopup::rank_power(cx, book, &mut lines),
				2 => GreatBooksPopup::rank_techs(cx, book, &mut lines),
				3 => GreatBooksPopup::rank_happiness(cx, book, &mut lines),
				_ => GreatBooksPopup::rank_cities(cx, book, &mut lines),
			}
			let texts: Vec<String> = lines
				.iter()
				.map(|l| {
					l.as_deref()
						.map_or("<none>".into(), |l| String::from_utf8_lossy(l).into_owned())
				})
				.collect();
			writeln!(out, "page {page}: {}", texts.join(" | ")).unwrap();
		}

		// The Hall of Fame's scores.
		let hall = cx.ui.hall_of_fame.id;
		{
			let h = cx.ui.windows.part_mut::<HallOfFame>(hall);
			for (k, label) in h.labels.iter_mut().enumerate() {
				label.assign(format!("L{k}").as_bytes());
			}
			// The kinds of end of the victory column, some spelt out.
			h.labels[7].assign(b"Dom\xe4nation");
			h.labels[8].assign(b"Culture");
			h.labels[9].assign(b"Diplomatic");
		}
		HallOfFame::read_and_sort_scores(cx, hall);
		let scores = cx.ui.windows.part::<HallOfFame>(hall).scores.first;
		writeln!(out, "scores {}", list_text(cx, scores)).unwrap();
		for checked in [[0u8; 32], {
			let mut c = [0u8; 32];
			c[1] = 1;
			c[2] = 1;
			c[6] = 1;
			c
		}] {
			for column in 0..6 {
				for reversed in 0..2 {
					let h = cx.ui.windows.part_mut::<HallOfFame>(hall);
					h.shown_civilizations = checked;
					h.column = column;
					h.reversed = reversed;
					HallOfFame::fill_shown(cx, hall);
					let shown = cx.ui.windows.part::<HallOfFame>(hall).shown.first;
					writeln!(
						out,
						"shown {} column {column} reversed {reversed} {}",
						checked.iter().filter(|&&c| c != 0).count(),
						list_text(cx, shown)
					)
					.unwrap();
				}
			}
		}
		crate::hall_of_fame_screen::HighScoreList::destruct(cx, hall, ListAt::Shown);
		crate::hall_of_fame_screen::HighScoreList::destruct(cx, hall, ListAt::Scores);

		// The histograph's rows, each turn's shares with its next's, on a
		// surface of 0x100 by 0x40.
		let status = cx.ui.histograph_view.id;
		let surface = cx.es.surfaces.insert(Buffer::default());
		cx.with_surface(SurfaceAt::Engine(surface), |calls, s| {
			*s = Buffer::new(calls);
			assert_eq!(s.init(calls, 0x100, 0x40, 16, 1, 0), 0);
		});
		// The victory points' page only in a game of them, whose turns
		// alone have their points.
		let points = if cx.gs.game.flags & 0x26000 != 0 {
			4
		} else {
			2
		};
		for (page, axis, plain, over) in [
			(1, 0, true, 0u8),
			(2, 0, false, 0),
			(3, 1, false, 1),
			(points, 1, true, 0),
		] {
			let v = cx.ui.windows.part_mut::<HistographView>(status);
			v.page = page;
			v.axis = axis;
			v.game_over = over;
			cx.with_surface(SurfaceAt::Engine(surface), |calls, s| {
				s.fill(BufferOwner::es(calls), 0, 0, 0x100, 0x40, 0x8000_1234)
			});
			let mut turn = cx.gs.history.first;
			let mut y = 0;
			while let Some(t) = turn {
				let next = cx.gs.history.turns[t].next;
				let key = match next {
					Some(n) if axis == HistographView::TURNS => cx.gs.history.turns[n].turn,
					Some(n) => cx.gs.history.turns[n].year,
					None => {
						let t = &cx.gs.history.turns[t];
						if axis == HistographView::TURNS {
							t.turn
						} else {
							t.year
						}
					}
				};
				HistographView::draw_row(
					cx,
					status,
					3,
					y % 0x40,
					0xf0,
					t,
					key,
					F32::new(0.75).stored(),
					F32::new(0.25).stored(),
					SurfaceAt::Engine(surface),
					plain,
				);
				y += 1;
				turn = next;
			}
			let s = std::mem::take(&mut cx.es.surfaces[surface]);
			writeln!(
				out,
				"graph page {page} axis {axis} plain {plain} over {over}: {y} rows {}",
				digest(cx, &s)
			)
			.unwrap();
			cx.es.surfaces[surface] = s;
		}
	}
}

fn child(name: &str) {
	let mut out = String::new();
	match name {
		"front" => front(&mut out),
		"saves" => saves(&mut out),
		_ => panic!("no check {name}"),
	}
	for line in out.lines() {
		println!("{RESULT_PREFIX}{line}");
	}
}

#[test]
fn front_end_checks() {
	if std::env::var_os("CIV3_DIR").is_none() {
		return;
	}
	if let Some(name) = std::env::var_os(CHILD_VARIABLE) {
		return child(&name.to_string_lossy());
	}
	run_in_child(
		"screens::screen_checks::front_end_checks",
		"front",
		include_str!("screen_checks_front.txt"),
	);
}

#[test]
fn end_screen_checks() {
	if std::env::var_os("CIV3_DIR").is_none() {
		return;
	}
	if let Some(name) = std::env::var_os(CHILD_VARIABLE) {
		return child(&name.to_string_lossy());
	}
	run_in_child(
		"screens::screen_checks::end_screen_checks",
		"saves",
		include_str!("screen_checks_saves.txt"),
	);
}
