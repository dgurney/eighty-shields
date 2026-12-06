//! What the launcher asks of SDL before the game starts: where the
//! executable is, where an app bundle's player data goes, and SDL's video.

use std::ffi::CStr;
use std::path::PathBuf;

use sdl3_sys::filesystem::{
	SDL_FOLDER_DOCUMENTS, SDL_GetBasePath, SDL_GetPrefPath, SDL_GetUserFolder,
};
use sdl3_sys::hints::{
	SDL_HINT_PEN_MOUSE_EVENTS, SDL_HINT_PEN_TOUCH_EVENTS, SDL_HINT_TOUCH_MOUSE_EVENTS, SDL_SetHint,
};
use sdl3_sys::init::{SDL_INIT_EVENTS, SDL_INIT_VIDEO, SDL_Init, SDL_SetAppMetadata};
use sdl3_sys::stdinc::SDL_free;

use super::{c_string, default_video_driver, error};

fn path(text: *const std::ffi::c_char) -> Option<PathBuf> {
	// SAFETY: SDL returns a NUL-terminated UTF-8 path it owns, or null.
	(!text.is_null()).then(|| {
		PathBuf::from(
			unsafe { CStr::from_ptr(text) }
				.to_string_lossy()
				.into_owned(),
		)
	})
}

// The directory of the executable (inside an app bundle, its resources), or
// SDL's error.
pub fn base_path() -> Result<PathBuf, String> {
	// SAFETY: SDL keeps the string until it quits.
	path(unsafe { SDL_GetBasePath() }).ok_or_else(error)
}

// Where the user's files for `app` of `org` go (made where it is not), or
// SDL's error.
pub fn pref_path(org: &str, app: &str) -> Result<PathBuf, String> {
	let (org, app) = (c_string(org.as_bytes()), c_string(app.as_bytes()));
	// SAFETY: SDL reads the names during the call and returns a string the
	// caller frees.
	unsafe {
		let pref = SDL_GetPrefPath(org.as_ptr(), app.as_ptr());
		let made = path(pref);
		SDL_free(pref.cast());
		made.ok_or_else(error)
	}
}

// The user's Documents folder (an iOS app's own), or SDL's error.
pub fn documents() -> Result<PathBuf, String> {
	// SAFETY: SDL keeps the string until it quits.
	path(unsafe { SDL_GetUserFolder(SDL_FOLDER_DOCUMENTS) }).ok_or_else(error)
}

// SDL's video and events started for the game, with the app's metadata.
// SDL's synthetic mouse events of touches and pens are off, so that the
// window's gestures tell left and right clicks apart before the game sees
// buttons.
pub fn init_video(name: &str, version: &str, identifier: &str) -> Result<(), String> {
	let (name, version, identifier) = (
		c_string(name.as_bytes()),
		c_string(version.as_bytes()),
		c_string(identifier.as_bytes()),
	);
	default_video_driver();
	// SAFETY: SDL copies the strings during each call.
	unsafe {
		SDL_SetAppMetadata(name.as_ptr(), version.as_ptr(), identifier.as_ptr());
		SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, c"0".as_ptr());
		SDL_SetHint(SDL_HINT_PEN_MOUSE_EVENTS, c"0".as_ptr());
		SDL_SetHint(SDL_HINT_PEN_TOUCH_EVENTS, c"1".as_ptr());
		if SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS) {
			Ok(())
		} else {
			Err(error())
		}
	}
}
