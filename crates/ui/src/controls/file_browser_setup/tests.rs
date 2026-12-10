//! Checks file browser setter behavior on a zero-filled `FileBrowser` against
//! expected state dumps.

use civ3_engine::state::EngineState;
use civ3_game::state::GameState;
use std::fmt::Write as _;

use crate::file_browser::FileBrowser;
use crate::file_window::FileWindow;
use crate::state::{InterfaceState, UiCx};

fn text(bytes: &[u8]) -> String {
	civ3_base::text::until_nul(bytes)
		.iter()
		.map(|&b| b as char)
		.collect()
}

fn show(cx: &UiCx<'_>, window: civ3_engine::regions::WindowId, what: &str, r: i32, o: &mut String) {
	let b = &cx.ui.windows.part::<FileWindow>(window).browser;
	write!(o, "{what} {r} count {} ext", b.extension_count).unwrap();
	for byte in b.extensions.data() {
		write!(o, " {byte:02x}").unwrap();
	}
	writeln!(
		o,
		" start [{}] pad2 {:02x} file [{}]",
		text(b.start_folder.data()),
		b.pad2[0],
		text(b.file.data())
	)
	.unwrap();
}

#[test]
fn setters_match_expected() {
	let mut es = Box::new(EngineState::new());
	let mut gs = GameState::new(&mut es);
	let mut ui = Box::new(InterfaceState::new(&mut es));
	let window = ui.windows.make::<FileWindow>(&mut es).id;
	let mut cx = UiCx::new(&mut gs, &mut es, &mut ui);
	let cx = &mut cx;
	let mut o = String::new();
	for extension in [&b".SAV"[..], b".biq", b".toolong"] {
		let r = FileBrowser::add_extension(cx, window, Some(extension));
		show(cx, window, "add", r, &mut o);
	}
	let r = FileBrowser::add_extension(cx, window, None);
	show(cx, window, "add", r, &mut o);
	for name in ["game.sav", "game.SAV.bak", "noext", "x.BIQ", "dir.v\\f"] {
		let hidden = FileBrowser::hides(cx, window, name.as_bytes());
		writeln!(o, "hides {name} {}", i32::from(hidden)).unwrap();
	}
	for extension in [&b".a"[..], b".b", b".c"] {
		let r = FileBrowser::add_extension(cx, window, Some(extension));
		show(cx, window, "add", r, &mut o);
	}
	cx.ui.windows.part_mut::<FileWindow>(window).browser.pad2[0] = 0xaa;
	let r = FileBrowser::set_start_folder(cx, window, None);
	show(cx, window, "start", r, &mut o);
	let r = FileBrowser::set_start_folder(cx, window, Some(b"C:\\Games"));
	show(cx, window, "start", r, &mut o);
	let longest = vec![b'f'; 0x104];
	let longer = vec![b'f'; 0x105];
	let r = FileBrowser::set_start_folder(cx, window, Some(&longer));
	show(cx, window, "start", r, &mut o);
	cx.ui.windows.part_mut::<FileWindow>(window).browser.pad2[0] = 0xaa;
	let r = FileBrowser::set_start_folder(cx, window, Some(&longest));
	let b = &cx.ui.windows.part::<FileWindow>(window).browser;
	writeln!(
		o,
		"start {r} len {} pad2 {:02x}",
		b.start_folder.view().len(),
		b.pad2[0]
	)
	.unwrap();
	for path in [
		"C:\\Saves\\auto.SAV",
		"C:\\auto.sav",
		"auto",
		"\\leading",
		"a\\b\\c",
	] {
		let r = FileBrowser::set_file(cx, window, Some(path.as_bytes()));
		show(cx, window, path, r, &mut o);
	}
	let r = FileBrowser::set_file(cx, window, None);
	show(cx, window, "null", r, &mut o);
	let name = vec![b'n'; 0x104];
	let r = FileBrowser::set_file(cx, window, Some(&name));
	let b = &cx.ui.windows.part::<FileWindow>(window).browser;
	writeln!(
		o,
		"file {r} len {} count {} start [{}]",
		b.file.view().len(),
		b.extension_count,
		text(b.start_folder.data())
	)
	.unwrap();
	let r = FileBrowser::set_file(cx, window, Some(&longer));
	show(cx, window, "longer", r, &mut o);
	let ext = " 2e 53 41 56 00 2e 62 69 71 00 2e 61 00 00 00 2e 62 00 00 00";
	let two = " 2e 53 41 56 00 2e 62 69 71 00 00 00 00 00 00 00 00 00 00 00";
	let expected = format!(
		"add 0 count 1 ext 2e 53 41 56 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 start [] pad2 00 file []\n\
		add 0 count 2 ext{two} start [] pad2 00 file []\n\
		add 3 count 2 ext{two} start [] pad2 00 file []\n\
		add 16 count 2 ext{two} start [] pad2 00 file []\n\
		hides game.sav 0\nhides game.SAV.bak 1\nhides noext 1\nhides x.BIQ 0\nhides dir.v\\f 1\n\
		add 0 count 3 ext 2e 53 41 56 00 2e 62 69 71 00 2e 61 00 00 00 00 00 00 00 00 start [] pad2 00 file []\n\
		add 0 count 4 ext{ext} start [] pad2 00 file []\n\
		add 1 count 4 ext{ext} start [] pad2 00 file []\n\
		start 0 count 4 ext{ext} start [] pad2 aa file []\n\
		start 0 count 4 ext{ext} start [C:\\Games] pad2 aa file []\n\
		start 3 count 4 ext{ext} start [C:\\Games] pad2 aa file []\n\
		start 0 len 260 pad2 00\n\
		C:\\Saves\\auto.SAV 0 count 4 ext{ext} start [C:\\Saves\\] pad2 00 file [auto.SAV]\n\
		C:\\auto.sav 0 count 4 ext{ext} start [C:\\] pad2 00 file [auto.sav]\n\
		auto 0 count 4 ext{ext} start [] pad2 00 file [auto]\n\
		\\leading 0 count 4 ext{ext} start [] pad2 00 file [\\leading]\n\
		a\\b\\c 0 count 4 ext{ext} start [a\\b] pad2 00 file [c]\n\
		null 0 count 4 ext{ext} start [a\\b] pad2 00 file []\n\
		file 0 len 260 count 0 start []\n\
		longer 3 count 0 ext{ext} start [] pad2 00 file [{}]\n",
		"n".repeat(0x104)
	);
	assert_eq!(o, expected);
}

#[test]
fn set_file_handles_unix_paths() {
	let mut es = Box::new(EngineState::new());
	let mut gs = GameState::new(&mut es);
	let mut ui = Box::new(InterfaceState::new(&mut es));
	let window = ui.windows.make::<FileWindow>(&mut es).id;
	let mut cx = UiCx::new(&mut gs, &mut es, &mut ui);

	assert_eq!(
		FileBrowser::set_file(&mut cx, window, Some(b"/home/alice/Saves/game.SAV")),
		0
	);
	let b = &cx.ui.windows.part::<FileWindow>(window).browser;
	assert_eq!(b.start_folder.view(), b"/home/alice/Saves");
	assert_eq!(b.file.view(), b"game.SAV");

	assert_eq!(
		FileBrowser::set_file(&mut cx, window, Some(b"/root.SAV")),
		0
	);
	let b = &cx.ui.windows.part::<FileWindow>(window).browser;
	assert_eq!(b.start_folder.view(), b"/");
	assert_eq!(b.file.view(), b"root.SAV");
}
