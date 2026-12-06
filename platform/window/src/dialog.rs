//! The host's file dialogs, which the game's Save and Load screens show in
//! the place of Windows' common dialogs where conquests.ini has
//! WindowsFileBox, and its message boxes. A file dialog may choose a file
//! anywhere the game can name, and blocks until the player has chosen.

use std::collections::VecDeque;
use std::ffi::CStr;
use std::path::PathBuf;
use std::sync::Mutex;

use crate::{display, sdl};
use civ3_core::log::{Level, log};
use civ3_core::rounds;
use civ3_io::{cp1252, host_bytes, host_path, vfs};

// One of a file dialog's filters, as Windows' have them: a description, and
// its patterns ("*.SAV", or several with ';' between them), code page 1252.
#[derive(Clone, Debug, Default, PartialEq, Eq)]
pub struct Filter {
	pub description: Vec<u8>,
	pub patterns: Vec<u8>,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Kind {
	// Asks before it replaces a file that is there.
	Save,
	// Only a file that is there.
	Open,
}

#[derive(Clone, Debug, PartialEq, Eq)]
pub struct Request {
	pub kind: Kind,
	pub filters: Vec<Filter>,
	// The file selected at first, a guest path or a name in `folder`, or
	// empty; and the folder, a guest path, or empty for the current one.
	pub file: Vec<u8>,
	pub folder: Vec<u8>,
	// What a chosen name without an extension is given (without its dot).
	pub extension: Vec<u8>,
}

// A message box's buttons, the first of them the default, and its icon.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
#[repr(u8)]
pub enum Buttons {
	Ok,
	AbortRetryIgnore,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
#[repr(u8)]
pub enum Icon {
	Information,
	Error,
	Warning,
}

// The button chosen, by the id the original's MessageBoxA answers with.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
#[repr(u32)]
pub enum Response {
	Ok = 1,
	Abort = 3,
	Retry = 4,
	Ignore = 5,
}

static ANSWERS: Mutex<VecDeque<Option<Vec<u8>>>> = Mutex::new(VecDeque::new());

// For scripted sessions: what the next dialog answers in the place of the
// player, a host path (UTF-8), or none to cancel. Answers are taken in the
// order given; without one, the host's dialog is shown, or, without a
// display to show it on, the dialog is cancelled.
pub fn answer(path: Option<Vec<u8>>) {
	ANSWERS.lock().unwrap().push_back(path);
}

// Whether the host has file dialogs; without them (iOS) choose always
// cancels. SDL builds no file dialog for iOS: its stub cancels every one at
// once.
pub fn has_file_box() -> bool {
	!cfg!(target_os = "ios")
}

fn start(file: &[u8], folder: &[u8]) -> Option<PathBuf> {
	let has_folder = file.iter().any(|byte| matches!(byte, b'\\' | b':'));
	let mut guest = vfs::absolute(if has_folder { file } else { folder });
	if !has_folder && !file.is_empty() {
		guest.push(b'\\');
		guest.extend_from_slice(file);
	}
	loop {
		let host = vfs::to_host(&guest);
		if host.as_ref().is_some_and(|path| path.exists()) {
			return host;
		}
		let Some(cut) = guest.iter().rposition(|&b| b == b'\\').filter(|&n| n >= 3) else {
			return host;
		};
		guest.truncate(cut);
	}
}

fn sdl_pattern(patterns: &[u8]) -> String {
	// SDL uses extensions with no "*." prefix, and "*" for any extension.
	let pattern = patterns
		.split(|&byte| byte == b';')
		.map(|pattern| pattern.strip_prefix(b"*.").unwrap_or(pattern))
		.filter(|pattern| !pattern.is_empty())
		.map(cp1252::to_utf8)
		.collect::<Vec<_>>()
		.join(";");
	if pattern.is_empty() {
		"*".into()
	} else {
		pattern
	}
}

fn show(save: bool, filters: &[Filter], file: &[u8], folder: &[u8]) -> Option<Vec<u8>> {
	if sdl::no_file_dialog() {
		log(
			Level::Info,
			format_args!("file dialog: no display to show it on, cancelled"),
		);
		return None;
	}
	let filters = filters
		.iter()
		.map(|filter| {
			(
				cp1252::to_utf8(&filter.description),
				sdl_pattern(&filter.patterns),
			)
		})
		.collect::<Vec<_>>();
	let location = start(file, folder);
	let location = location
		.as_ref()
		.map(|path| host_bytes(path.as_os_str()))
		.unwrap_or_default();
	sdl::choose_file(save, &filters, &location)
}

// The guest path of the file the player chose, or none where they
// cancelled. A file the guest cannot name (a character that code page 1252
// lacks, or a path of MAX_PATH bytes or more) is refused with a message, and
// the dialog shown again.
pub fn choose(request: &Request) -> Option<Vec<u8>> {
	let Request {
		kind,
		filters,
		file,
		folder,
		extension,
	} = request;
	let save = *kind == Kind::Save;
	rounds::effect("dialog::choose");
	let location = start(file, folder);
	let location = location
		.as_ref()
		.map(|path| host_bytes(path.as_os_str()))
		.unwrap_or_default();
	log(
		Level::Info,
		format_args!(
			"file dialog: {}, starting at {}",
			if save { "save" } else { "open" },
			String::from_utf8_lossy(&location)
		),
	);
	loop {
		let answer = ANSWERS.lock().unwrap().pop_front();
		let scripted = answer.is_some();
		let host = match answer {
			Some(answer) => answer,
			None => show(save, filters, file, folder),
		}?;
		let mut path = host_path(&host);
		if save && !extension.is_empty() && path.extension().is_none() {
			let mut filename = path.into_os_string();
			filename.push(".");
			filename.push(cp1252::to_utf8(extension));
			path = filename.into();
		}
		let refused: &CStr = match vfs::guest_path(&path) {
			None => c"This file's name or folder cannot be used: the game takes names of the Western European (Windows-1252) characters only, of up to 259 bytes.",
			Some(_) if !save && !path.is_file() => c"The file is not there.",
			Some(guest) => {
				log(Level::Info, format_args!("file dialog: {}", String::from_utf8_lossy(&guest)));
				return Some(guest);
			}
		};
		log(
			Level::Warn,
			format_args!(
				"file dialog: {} refused: {}",
				path.display(),
				refused.to_string_lossy()
			),
		);
		if !scripted {
			sdl::warn_file(refused);
		}
	}
}

// Shows the message and waits for a button; Escape chooses the default.
pub fn message(text: &[u8], caption: &[u8], buttons: Buttons, icon: Icon) -> Response {
	rounds::effect("dialog::message");
	log(
		Level::Warn,
		format_args!(
			"MessageBox \"{}\": {}",
			String::from_utf8_lossy(caption),
			String::from_utf8_lossy(text)
		),
	);
	match sdl::message_box(
		display::window(),
		text,
		caption,
		buttons == Buttons::AbortRetryIgnore,
		icon as u8,
	) {
		3 => Response::Abort,
		4 => Response::Retry,
		5 => Response::Ignore,
		_ => Response::Ok,
	}
}
