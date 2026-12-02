use std::collections::VecDeque;
use std::ffi::CStr;
use std::path::PathBuf;
use std::sync::Mutex;

use crate::bridge::ffi::DialogFilter;
use crate::{display, rounds, sdl};
use civ3_core::log::{Level, log};
use civ3_io::{cp1252, host_bytes, host_path, vfs};

static ANSWERS: Mutex<VecDeque<Option<Vec<u8>>>> = Mutex::new(VecDeque::new());

pub fn answer(path: Option<Vec<u8>>) {
	ANSWERS.lock().unwrap().push_back(path);
}

// SDL builds no file dialog for iOS: its stub cancels every one at once.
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

fn show(save: bool, filters: &[DialogFilter], file: &[u8], folder: &[u8]) -> Option<Vec<u8>> {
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

pub fn choose(
	save: bool,
	filters: &[DialogFilter],
	file: &[u8],
	folder: &[u8],
	extension: &[u8],
) -> Option<Vec<u8>> {
	rounds::effect(c"dialog::choose");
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

pub fn message(text: &[u8], caption: &[u8], multiple: bool, icon: u8) -> u32 {
	rounds::effect(c"dialog::message");
	log(
		Level::Warn,
		format_args!(
			"MessageBox \"{}\": {}",
			String::from_utf8_lossy(caption),
			String::from_utf8_lossy(text)
		),
	);
	sdl::message_box(display::window(), text, caption, multiple, icon)
}
