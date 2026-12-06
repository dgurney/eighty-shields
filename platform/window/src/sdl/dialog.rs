use std::ffi::CStr;
use std::ptr;
use std::sync::mpsc::{self, Sender};

use civ3_core::log::{Level, log};
use sdl3_sys::{
	dialog::*, events::SDL_PumpEvents, messagebox::*, stdinc::SDL_free, timer::SDL_Delay, video::*,
};

use super::{Window, c_string, default_video_driver, error};

pub fn no_file_dialog() -> bool {
	// SAFETY: SDL owns the current video driver's name.
	let driver = unsafe { SDL_GetCurrentVideoDriver() };
	driver.is_null()
		|| matches!(
			unsafe { CStr::from_ptr(driver) }.to_bytes(),
			b"offscreen" | b"dummy"
		)
}

unsafe extern "C" fn chosen(
	userdata: *mut std::ffi::c_void,
	files: *const *const std::ffi::c_char,
	_: i32,
) {
	// SAFETY: the dialog owns one sender, returned by its one completion
	// callback, and SDL keeps the null-terminated list alive until it returns.
	let sender = unsafe { Box::from_raw(userdata.cast::<Sender<Option<Vec<u8>>>>()) };
	let path = if files.is_null() {
		log(Level::Warn, format_args!("file dialog: {}", error()));
		None
	} else {
		let first = unsafe { *files };
		(!first.is_null()).then(|| unsafe { CStr::from_ptr(first) }.to_bytes().to_vec())
	};
	let _ = sender.send(path);
}

pub fn choose_file(save: bool, filters: &[(String, String)], location: &[u8]) -> Option<Vec<u8>> {
	let names: Vec<_> = filters
		.iter()
		.map(|(name, _)| c_string(name.as_bytes()))
		.collect();
	let patterns: Vec<_> = filters
		.iter()
		.map(|(_, pattern)| c_string(pattern.as_bytes()))
		.collect();
	let filters: Vec<_> = names
		.iter()
		.zip(&patterns)
		.map(|(name, pattern)| SDL_DialogFileFilter {
			name: name.as_ptr(),
			pattern: pattern.as_ptr(),
			..SDL_DialogFileFilter::default()
		})
		.collect();
	let location = c_string(location);
	let (sender, receiver) = mpsc::channel::<Option<Vec<u8>>>();
	let context = Box::into_raw(Box::new(sender)).cast();
	// SAFETY: all strings and filters outlive the asynchronous call.
	unsafe {
		let mut count = 0;
		let windows = SDL_GetWindows(&mut count);
		let parent = if !windows.is_null() && count > 0 {
			*windows
		} else {
			ptr::null_mut()
		};
		SDL_free(windows.cast());
		let start = if location.as_bytes().is_empty() {
			ptr::null()
		} else {
			location.as_ptr()
		};
		let items = if filters.is_empty() {
			ptr::null()
		} else {
			filters.as_ptr()
		};
		let count = filters.len() as i32;
		if save {
			SDL_ShowSaveFileDialog(Some(chosen), context, parent, items, count, start);
		} else {
			SDL_ShowOpenFileDialog(Some(chosen), context, parent, items, count, start, false);
		}
		// Pump the system but leave the events queued for the game.
		loop {
			match receiver.try_recv() {
				Ok(path) => return path,
				Err(mpsc::TryRecvError::Disconnected) => return None,
				Err(mpsc::TryRecvError::Empty) => {}
			}
			SDL_PumpEvents();
			SDL_Delay(10);
		}
	}
}

// A warning in a box of the host's own, over no window.
pub fn warn(title: &str, text: &str) {
	default_video_driver();
	let (title, text) = (c_string(title.as_bytes()), c_string(text.as_bytes()));
	// SAFETY: SDL reads the NUL-terminated strings during the call.
	unsafe {
		SDL_ShowSimpleMessageBox(
			SDL_MESSAGEBOX_WARNING,
			title.as_ptr(),
			text.as_ptr(),
			ptr::null_mut(),
		);
	}
}

pub fn warn_file(text: &CStr) {
	default_video_driver();
	unsafe {
		SDL_ShowSimpleMessageBox(
			SDL_MESSAGEBOX_WARNING,
			c"Civilization III".as_ptr(),
			text.as_ptr(),
			ptr::null_mut(),
		)
	};
}

pub fn message_box(
	parent: Option<Window>,
	text: &[u8],
	caption: &[u8],
	multiple: bool,
	icon: u8,
) -> u32 {
	default_video_driver();
	let text = c_string(text);
	let caption = c_string(caption);
	let button = |button_id, text: &CStr| SDL_MessageBoxButtonData {
		buttonID: button_id,
		text: text.as_ptr(),
		..SDL_MessageBoxButtonData::default()
	};
	let mut buttons = if multiple {
		vec![
			button(3, c"Abort"),
			button(4, c"Retry"),
			button(5, c"Ignore"),
		]
	} else {
		vec![button(1, c"OK")]
	};
	buttons[0].flags =
		SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT | SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT;
	let fallback = buttons[0].buttonID;
	let data = SDL_MessageBoxData {
		flags: match icon {
			1 => SDL_MESSAGEBOX_ERROR,
			2 => SDL_MESSAGEBOX_WARNING,
			_ => SDL_MESSAGEBOX_INFORMATION,
		},
		window: parent.map_or(ptr::null_mut(), Window::raw),
		title: caption.as_ptr(),
		message: text.as_ptr(),
		numbuttons: buttons.len() as i32,
		buttons: buttons.as_ptr(),
		..SDL_MessageBoxData::default()
	};
	let mut id = -1;
	if !unsafe { SDL_ShowMessageBox(&data, &mut id) } {
		log(
			Level::Warn,
			format_args!(
				"cannot show the message box ({}); answering {fallback}",
				error()
			),
		);
		return fallback as u32;
	}
	if id < 0 { fallback as u32 } else { id as u32 }
}
